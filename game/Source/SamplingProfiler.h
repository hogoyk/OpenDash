#pragma once
#include "ODEnv.h"
// Debug sampling profiler (Windows): env OPENDASH_PROFILE=<file>. A thread suspends the main thread about every ms and records its stack
// (StackWalk64); dump() resolves them through the PDB and writes the hottest functions to <file>. No cost when unset.
#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#pragma comment(lib, "dbghelp.lib")
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace SamplingProfiler
{
	struct State
	{
		std::atomic<bool> running{false};
		std::atomic<bool> paused{false};   // (OPENDASH_PROFILE_FROM: samples only from that replay tick on)
		std::thread worker;
		HANDLE target = nullptr;
		std::mutex mtx;
		std::vector<uint64_t> frames;   // stacks, each terminated by 0
		size_t samples = 0;
	};
	inline State& st() { static State s; return s; }
	inline const char* path() { static const char* p = odGetenv("OPENDASH_PROFILE"); return p; }

	inline void setPaused(bool p) { st().paused = p; }
	// call from the main thread (idempotent)
	inline void start()
	{
		if (!path() || st().running) return;
		State& s = st();
		HANDLE src = GetCurrentThread();
		DuplicateHandle(GetCurrentProcess(), src, GetCurrentProcess(), &s.target,
						THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
		SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
		SymInitialize(GetCurrentProcess(), nullptr, TRUE);
		s.running = true;
		s.worker = std::thread([] {
			State& s = st();
			timeBeginPeriod(1);
			std::vector<uint64_t> local;
			local.reserve(1 << 16);
			while (s.running)
			{
				Sleep(1);
				if (s.paused) continue;
				if (SuspendThread(s.target) == (DWORD)-1) continue;
				CONTEXT ctx{};
				ctx.ContextFlags = CONTEXT_FULL;
				if (GetThreadContext(s.target, &ctx))
				{
					// (unwind tables by hand, not StackWalk64: dbghelp allocates and loads modules, which deadlocks while the target
					// is suspended inside the heap or loader lock)
					for (int d = 0; d < 48 && ctx.Rip; d++)
					{
						local.push_back(ctx.Rip);
						DWORD64 base = 0;
						PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &base, nullptr);
						if (!fn)
						{
							// leaf function: the return address is at [rsp]
							ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
							ctx.Rsp += 8;
							continue;
						}
						void* handlerData = nullptr;
						DWORD64 establisher = 0;
						RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &handlerData, &establisher, nullptr);
					}
					local.push_back(0);
				}
				ResumeThread(s.target);
				if (local.size() > (1 << 15))
				{
					std::lock_guard<std::mutex> lk(s.mtx);
					s.frames.insert(s.frames.end(), local.begin(), local.end());
					local.clear();
				}
			}
			std::lock_guard<std::mutex> lk(s.mtx);
			s.frames.insert(s.frames.end(), local.begin(), local.end());
			timeEndPeriod(1);
		});
	}

	inline void dump(const std::string& tag)
	{
		if (!path() || !st().running) return;
		State& s = st();
		s.running = false;
		if (s.worker.joinable()) s.worker.join();
		std::unordered_map<uint64_t, std::string> names;
		auto name = [&](uint64_t a) -> const std::string& {
			auto it = names.find(a);
			if (it != names.end()) return it->second;
			char buf[sizeof(SYMBOL_INFO) + 512]{};
			auto* si = reinterpret_cast<SYMBOL_INFO*>(buf);
			si->SizeOfStruct = sizeof(SYMBOL_INFO);
			si->MaxNameLen = 511;
			DWORD64 disp = 0;
			std::string n = SymFromAddr(GetCurrentProcess(), a, &disp, si) ? std::string(si->Name, si->NameLen) : "?";
			return names.emplace(a, n).first->second;
		};
		std::map<std::string, size_t> excl, incl, serIncl;   // (serIncl: samples outside any OdPool::run - the serial part)
		size_t total = 0;
		std::vector<std::string> stackNames;
		bool top = true;
		for (uint64_t a : s.frames)
		{
			if (a == 0)
			{
				std::sort(stackNames.begin(), stackNames.end());
				stackNames.erase(std::unique(stackNames.begin(), stackNames.end()), stackNames.end());
				bool inRun = false;
				for (auto& n : stackNames) inRun = inRun || n.rfind("OdPool::run", 0) == 0;
				for (auto& n : stackNames)
				{
					incl[n]++;
					if (!inRun) serIncl[n]++;
				}
				stackNames.clear();
				top = true;
				total++;
				continue;
			}
			const std::string& n = name(a);
			if (top) { excl[n]++; top = false; }
			stackNames.push_back(n);
		}
		// <path>.raw: every stack on a line, frames in OpenDash.exe as "+<rva>" (symbolised off the machine with the PDB -
		// a remote box without it gets only the exports), others by name
		if (FILE* r = fopen((std::string(path()) + ".raw").c_str(), "a"))
		{
			const uint64_t exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(exeBase + reinterpret_cast<const IMAGE_DOS_HEADER*>(exeBase)->e_lfanew);
			const uint64_t exeEnd = exeBase + nt->OptionalHeader.SizeOfImage;
			fprintf(r, "==== %s\n", tag.c_str());
			for (uint64_t a : s.frames)
			{
				if (a == 0) { fputc('\n', r); continue; }
				if (a >= exeBase && a < exeEnd) fprintf(r, "+%llx;", (unsigned long long)(a - exeBase));
				else fprintf(r, "%s;", name(a).c_str());
			}
			fclose(r);
		}
		FILE* f = fopen(path(), "a");
		if (!f) return;
		fprintf(f, "==== %s: %zu samples ====\n", tag.c_str(), total);
		auto out = [&](const char* title, std::map<std::string, size_t>& m, int n) {
			std::vector<std::pair<size_t, std::string>> v;
			for (auto& [k, c] : m) v.push_back({c, k});
			std::sort(v.rbegin(), v.rend());
			fprintf(f, "-- %s --\n", title);
			for (int i = 0; i < (int)v.size() && i < n; i++)
				fprintf(f, "%6.2f%%  %s\n", total ? 100.0 * v[i].first / total : 0.0, v[i].second.c_str());
		};
		out("exclusive", excl, 60);
		{
			// the hottest source lines (exclusive): which statement inside the hot functions
			std::map<std::string, size_t> lines;
			bool topl = true;
			for (uint64_t a : s.frames)
			{
				if (a == 0) { topl = true; continue; }
				if (!topl) continue;
				topl = false;
				IMAGEHLP_LINE64 ln{};
				ln.SizeOfStruct = sizeof(ln);
				DWORD d = 0;
				std::string key = name(a);
				if (SymGetLineFromAddr64(GetCurrentProcess(), a, &d, &ln))
				{
					std::string fn = ln.FileName ? ln.FileName : "?";
					const size_t sl = fn.find_last_of("\\/");
					if (sl != std::string::npos) fn = fn.substr(sl + 1);
					key = fn + ":" + std::to_string(ln.LineNumber) + "  " + key;
				}
				lines[key]++;
			}
			out("hot lines", lines, 60);
		}
		out("inclusive", incl, 120);
		out("serial inclusive (outside OdPool::run)", serIncl, 150);
		fclose(f);
		s.frames.clear();
	}
}
#elif defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)   // (glibc backtrace + x86-64 REG_RIP: not on Android)
// Linux: a worker sends SIGPROF to the main thread every 250 us; the handler stores its glibc backtrace in a preallocated buffer.
// dump() writes <file>.raw, one stack per line: executable frames "+<offset>" (tools/linux_prof.py), others "?<address>".
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <csignal>
#include <setjmp.h>
#include <execinfo.h>
#include <ucontext.h>
#include <link.h>
#include <pthread.h>
#include <time.h>

namespace SamplingProfiler
{
	struct State
	{
		std::atomic<bool> running{false};
		std::atomic<bool> paused{false};
		std::thread worker;
		pthread_t target{};
		std::vector<uint64_t> buf;            // stacks, each terminated by 0
		std::atomic<size_t> used{0};
		std::atomic<bool> busy{false};
	};
	inline State& st() { static State s; return s; }
	inline const char* path() { static const char* p = odGetenv("OPENDASH_PROFILE"); return p; }
	inline void setPaused(bool p) { st().paused = p; }
	// (each sample is tagged with this: the director's frame number, PlayLayer::updateGame - tools/linux_prof.py --frames)
	inline std::atomic<uint64_t> g_frame{0};
	constexpr uint64_t kFrameTag = 0xF000000000000000ull;
	// (the unwinder can fault in a library without unwind tables at that pc - RADV: the sample is dropped, via this jump)
	inline thread_local sigjmp_buf t_jmp;
	inline thread_local volatile int t_inSample = 0;
	inline void onFault(int sig, siginfo_t*, void*)
	{
		if (t_inSample) siglongjmp(t_jmp, 1);
		signal(sig, SIG_DFL);
		raise(sig);
	}
	inline void onSignal(int, siginfo_t*, void* ctx)
	{
		State& s = st();
		if (s.busy.exchange(true)) return;
		void* frames[96];
		t_inSample = 1;
		if (sigsetjmp(t_jmp, 1))
		{
			t_inSample = 0;
			s.busy = false;
			return;
		}
		const int n = backtrace(frames, 96);
		t_inSample = 0;
		const uint64_t pc = (uint64_t)static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_RIP];
		// (frames: this handler, the kernel's signal trampoline, then the interrupted code - its exact pc from the context,
		// then its callers' return addresses)
		int from = 0;
		while (from < n && (uint64_t)frames[from] != pc) from++;
		if (from == n) from = 2;
		const size_t at = s.used.load(std::memory_order_relaxed);
		if (from < n && at + (n - from) + 2 < s.buf.size())
		{
			size_t k = at;
			s.buf[k++] = kFrameTag | (g_frame.load(std::memory_order_relaxed) & 0x0FFFFFFFFFFFFFFFull);
			for (int i = from; i < n; i++) s.buf[k++] = (uint64_t)frames[i];
			s.buf[k++] = 0;
			s.used.store(k, std::memory_order_release);
		}
		s.busy = false;
	}
	inline void start()
	{
		if (!path() || st().running) return;
		State& s = st();
		s.buf.assign(size_t(1) << 26, 0);   // (512 MB of address slots: hours of samples)
		s.target = pthread_self();
		void* warm[4];
		backtrace(warm, 4);   // (loads libgcc_s outside the signal handler)
		struct sigaction sa{};
		sa.sa_sigaction = &onSignal;
		sa.sa_flags = SA_RESTART | SA_SIGINFO;
		sigemptyset(&sa.sa_mask);
		sigaction(SIGPROF, &sa, nullptr);
		struct sigaction sf{};
		sf.sa_sigaction = &onFault;
		sf.sa_flags = SA_SIGINFO | SA_NODEFER;
		sigemptyset(&sf.sa_mask);
		sigaction(SIGSEGV, &sf, nullptr);
		sigaction(SIGBUS, &sf, nullptr);
		s.running = true;
		constexpr long period = 250;
		s.worker = std::thread([] {
			State& s = st();
			while (s.running)
			{
				timespec ts{0, period * 1000};
				nanosleep(&ts, nullptr);
				if (s.paused) continue;
				pthread_kill(s.target, SIGPROF);
			}
		});
	}
	inline void dump(const std::string& tag)
	{
		if (!path() || !st().running) return;
		State& s = st();
		s.running = false;
		if (s.worker.joinable()) s.worker.join();
		uint64_t be[2] = {0, 0};
		dl_iterate_phdr([](dl_phdr_info* info, size_t, void* d) -> int {
			auto* r = static_cast<uint64_t*>(d);
			if (r[0]) return 0;
			r[0] = info->dlpi_addr;   // (the executable comes first)
			for (int i = 0; i < info->dlpi_phnum; i++)
				if (info->dlpi_phdr[i].p_type == PT_LOAD)
					r[1] = std::max<uint64_t>(r[1], info->dlpi_addr + info->dlpi_phdr[i].p_vaddr + info->dlpi_phdr[i].p_memsz);
			return 1;
		}, (void*)be);
		const uint64_t base = be[0], end = be[1];
		if (FILE* r = fopen((std::string(path()) + ".raw").c_str(), "a"))
		{
			fprintf(r, "==== %s\n", tag.c_str());
			const size_t n = s.used.load();
			for (size_t i = 0; i < n; i++)
			{
				const uint64_t a = s.buf[i];
				if (a == 0) { fputc('\n', r); continue; }
				if ((a & 0xF000000000000000ull) == kFrameTag) { fprintf(r, "#%llu;", (unsigned long long)(a & ~kFrameTag)); continue; }
				if (a >= base && a < end) fprintf(r, "+%llx;", (unsigned long long)(a - base));
				else fprintf(r, "?%llx;", (unsigned long long)a);
			}
			fclose(r);
		}
		s.used = 0;
		// (the libraries' load addresses: tools/linux_prof.py resolves the "?<address>" frames with them)
		if (FILE* in = fopen("/proc/self/maps", "r"))
		{
			if (FILE* out = fopen((std::string(path()) + ".maps").c_str(), "w"))
			{
				char line[1024];
				while (fgets(line, sizeof line, in)) fputs(line, out);
				fclose(out);
			}
			fclose(in);
		}
	}
}
#else
namespace SamplingProfiler { inline void start() {} inline void dump(const std::string&) {} inline void setPaused(bool) {} }
#endif
