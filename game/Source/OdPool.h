#pragma once
// OdPool: a fork-join pool for the per-tick object kernels. run(n, grain, fn) calls fn(begin, end) over [0, n) on the caller and the workers
// (items must be independent). OPENDASH_THREADS=<n> = total threads (1 = inline); a web build always runs inline.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>
#include "ODEnv.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <immintrin.h>
#define OD_PAUSE() _mm_pause()
#elif defined(__x86_64__) || defined(__i386__)
// (without the pause the workers' spin lasts a few us instead of ~50, so they would sleep between a frame's runs)
#define OD_PAUSE() __builtin_ia32_pause()
#elif defined(__aarch64__) || defined(__arm__)
#define OD_PAUSE() __asm__ __volatile__("yield")
#else
#define OD_PAUSE() ((void)0)
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <pthread.h>
#include <sched.h>
#include <cstdio>
#include <string>
#endif
#if defined(__ANDROID__) || defined(__linux__)
#include <climits>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#ifdef __EMSCRIPTEN__
#include <climits>
#include <cmath>
#include <emscripten/threading.h>
#endif

class OdPool
{
public:
	static OdPool& get()
	{
		static OdPool p;
		return p;
	}
	unsigned threads() const { return (unsigned)_workers.size() + 1; }

	template <class F>
	void run(size_t n, size_t grain, F&& fn)
	{
		if (grain == 0) grain = 1;
		runImpl(n, grain, fn);
	}
private:
	template <class F>
	void runImpl(size_t n, size_t grain, F& fn)
	{
		if (_workers.empty() || n <= grain)
		{
			if (n) fn((size_t)0, n);
			return;
		}
		s_runs++;
		using Fn = std::remove_reference_t<F>;
		_call = [](void* ctx, size_t b, size_t e) { (*static_cast<Fn*>(ctx))(b, e); };
		_ctx = (void*)&fn;
		_n = n;
		_grain = grain;
		_next.store(0, std::memory_order_relaxed);
		_doneItems.store(0, std::memory_order_relaxed);
		_park.store(false, std::memory_order_relaxed);
		_open.store(true, std::memory_order_seq_cst);
		_gen.fetch_add(1, std::memory_order_seq_cst);
		if (_sleepers.load(std::memory_order_seq_cst) > 0) notifyGen();
		if (_wideCount && (n + grain - 1) / grain >= kWideChunks)
		{
			_genWide.fetch_add(1, std::memory_order_seq_cst);
			if (_wideSleepers.load(std::memory_order_seq_cst) > 0) notifyWide();
		}
		const size_t mine = work();
		s_mainItems += mine;
		s_items += n;
		while (_doneItems.load(std::memory_order_acquire) < n) OD_PAUSE();
		_open.store(false, std::memory_order_seq_cst);
		while (_busy.load(std::memory_order_seq_cst) != 0) OD_PAUSE();
	}
public:

	// the frame's parallel work is over (PlayLayer::visit): the workers stop spinning and sleep until the next run
	void park() { _park.store(true, std::memory_order_relaxed); }
	// ... and the next frame's parallel phases start (PlayLayer::update): sleeping workers get up and spin
	void wake()
	{
		if (_workers.empty()) return;
		_park.store(false, std::memory_order_relaxed);
		if (_sleepers.load(std::memory_order_seq_cst) > 0)
		{
			_gen.fetch_add(1, std::memory_order_seq_cst);   // (no job open: a woken worker only goes back to spinning)
			notifyGen();
		}
	}

	~OdPool()
	{
		_quit.store(true);
		_gen.fetch_add(1);
		notifyGen();
		_genWide.fetch_add(1);
		notifyWide();
		for (auto& t : _workers) t.join();
	}

private:
	OdPool()
	{
		// (web: from the pre-spawned wasm worker pool; a worker not started yet only means the caller does its items)
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
		unsigned want = 8;
		const unsigned hw = std::thread::hardware_concurrency();
		if (hw && hw / 2 < want) want = hw / 2 < 1 ? 1 : hw / 2;
#if defined(__linux__) && !defined(__ANDROID__)
		// (Linux desktop, 24+ logical CPUs: 12 - Peaceful Hold's toggle / blend-flip frames scale past 8)
		if (hw >= 24) want = 12;
#endif
		if (const char* e = odGetenv("OPENDASH_THREADS")) want = (unsigned)std::max(1, std::atoi(e));
		std::vector<unsigned long long> masks = coreMasks();
		for (unsigned i = 1; i < want; i++)
		{
			// (physical cores 3.. : 0 is the OS's favourite, 1 the game thread, 2 the present worker - AppDelegate odPinThreads)
			const unsigned long long m = (i + 2 < masks.size()) ? masks[i + 2] : 0ull;
			_workers.emplace_back([this, m] { workerMain(m, false); });
		}
		// wide workers: with 16+ fast cores, up to 4 more that join only jobs of at least kWideChunks chunks, waiting on their
		// own generation. OPENDASH_WIDE_THREADS=<n> overrides.
		unsigned wide = 0;
		if (!odGetenv("OPENDASH_THREADS"))
			wide = masks.size() >= 16 ? 4u : 0u;
#if defined(__linux__) && !defined(__ANDROID__)
		if (!odGetenv("OPENDASH_THREADS") && hw >= 24) wide = 4;   // (no core masks on Linux: by the logical CPU count)
#endif
		if (const char* e = odGetenv("OPENDASH_WIDE_THREADS")) wide = (unsigned)std::max(0, std::atoi(e));
		for (unsigned i = 0; i < wide; i++)
		{
			const size_t at = (size_t)want + 2 + i;
			const unsigned long long m = at < masks.size() ? masks[at] : 0ull;
			_workers.emplace_back([this, m] { workerMain(m, true); });
		}
		_wideCount = wide;
#endif
	}
	static constexpr size_t kWideChunks = 32;
	unsigned _wideCount = 0;

	static std::vector<unsigned long long> coreMasks()
	{
		std::vector<unsigned long long> out;
#ifdef _WIN32
		for (unsigned long long m : placement().cores) out.push_back(m & (~m + 1));   // one logical processor of each fast core
#endif
		return out;
	}
#if defined(__linux__) && !defined(__ANDROID__)
	// Linux: the workers avoid the physical cores in OPENDASH_POOL_AVOID (core_id numbers, both SMT siblings), default "1,7,15". Empty = no affinity.
	static const cpu_set_t* avoidMask()
	{
		static cpu_set_t set;
		static const bool have = [] {
			const char* e = odGetenv("OPENDASH_POOL_AVOID");
			std::string spec = e ? e : "1,7,15";
			std::vector<int> avoid;
			for (size_t i = 0; i < spec.size();)
			{
				size_t j = spec.find(',', i);
				if (j == std::string::npos) j = spec.size();
				if (j > i) avoid.push_back(std::atoi(spec.substr(i, j - i).c_str()));
				i = j + 1;
			}
			if (avoid.empty()) return false;
			CPU_ZERO(&set);
			if (sched_getaffinity(0, sizeof(set), &set) != 0) return false;
			int left = 0;
			for (int c = 0; c < CPU_SETSIZE; c++)
			{
				if (!CPU_ISSET(c, &set)) continue;
				char path[96];
				std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/topology/core_id", c);
				int core = -1;
				if (std::FILE* f = std::fopen(path, "r")) { if (std::fscanf(f, "%d", &core) != 1) core = -1; std::fclose(f); }
				bool drop = false;
				for (int a : avoid) drop |= core == a;
				if (drop) CPU_CLR(c, &set);
				else left++;
			}
			return left >= 2;
		}();
		return have ? &set : nullptr;
	}
#endif
public:
#ifdef _WIN32
	// Thread placement (odPinThreads) is SOFT: an ideal processor plus an affinity of many cores, since a hard one-core affinity stalls when that
	// core is held. cores = fast physical cores in order, all = their union, home = those sharing an L3 with cores[1]. Empty below 4 fast cores.
	struct Placement { std::vector<unsigned long long> cores; unsigned long long all = 0, home = 0; };
	static const Placement& placement()
	{
		static const Placement p = [] {
			Placement r;
			auto query = [](LOGICAL_PROCESSOR_RELATIONSHIP rel, std::vector<unsigned char>& buf) {
				DWORD len = 0;
				GetLogicalProcessorInformationEx(rel, nullptr, &len);
				buf.resize(len);
				if (!len || !GetLogicalProcessorInformationEx(rel, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
					buf.clear();
			};
			std::vector<unsigned char> buf;
			query(RelationProcessorCore, buf);
			int best = 0;
			std::vector<std::pair<unsigned long long, int>> cores;
			for (DWORD off = 0; off < buf.size();)
			{
				auto* e = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + off);
				if (e->Relationship == RelationProcessorCore && e->Processor.GroupCount >= 1 && e->Processor.GroupMask[0].Group == 0)
				{
					cores.push_back({(unsigned long long)e->Processor.GroupMask[0].Mask, (int)e->Processor.EfficiencyClass});
					best = std::max(best, (int)e->Processor.EfficiencyClass);
				}
				off += e->Size;
			}
			for (auto& [m, cls] : cores)
				if (cls == best) { r.cores.push_back(m); r.all |= m; }
			if (r.cores.size() < 4) return Placement{};
			r.home = r.all;
			query(RelationCache, buf);
			for (DWORD off = 0; off < buf.size();)
			{
				auto* e = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + off);
				if (e->Relationship == RelationCache && e->Cache.Level == 3 && e->Cache.GroupMask.Group == 0 &&
					(e->Cache.GroupMask.Mask & r.cores[1]) && (e->Cache.GroupMask.Mask & r.all & ~r.cores[1]))
					r.home = e->Cache.GroupMask.Mask & r.all;   // (another fast core shares it: room to move)
				off += e->Size;
			}
			return r;
		}();
		return p;
	}
	static unsigned long processorOf(unsigned long long mask)   // (the core's first logical processor)
	{
		unsigned long i = 0;
		_BitScanForward64(&i, mask);
		return i;
	}
#endif
private:

	size_t work()
	{
		size_t done = 0;
		for (;;)
		{
			const size_t b = _next.fetch_add(_grain, std::memory_order_relaxed);
			if (b >= _n) return done;
			const size_t e = b + _grain < _n ? b + _grain : _n;
			_call(_ctx, b, e);
			done += e - b;
			_doneItems.fetch_add(e - b, std::memory_order_release);
		}
	}
public:
	static inline uint64_t s_items = 0, s_mainItems = 0, s_runs = 0;   // (perf log: the caller's share of the parallel work)
private:

	void workerMain(unsigned long long mask, bool wide)
	{
		// (a wide worker waits on _genWide - bumped by wide jobs only - and joins whatever job is open then)
		std::atomic<uint32_t>& gen = wide ? _genWide : _gen;
		std::atomic<int>& sleepers = wide ? _wideSleepers : _sleepers;
#ifdef _WIN32
		if (mask)   // (an ideal core of its own, free to move across the fast cores - placement())
		{
			SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)placement().all);
			SetThreadIdealProcessor(GetCurrentThread(), processorOf(mask));
		}
#elif defined(__linux__) && !defined(__ANDROID__)
		(void)mask;
		if (const cpu_set_t* m = avoidMask()) pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), m);
#endif
		uint32_t seen = gen.load();
		for (;;)
		{
			// spin ~50 us for the next job (or until park), then sleep until one is published
			uint32_t g = gen.load(std::memory_order_acquire);
			constexpr int spin = 20000;
			for (int i = 0; g == seen && i < spin && !_park.load(std::memory_order_relaxed); i++)
			{
				OD_PAUSE();
				g = gen.load(std::memory_order_acquire);
			}
			if (g == seen)
			{
				sleepers.fetch_add(1, std::memory_order_seq_cst);
				g = gen.load(std::memory_order_seq_cst);
				if (g == seen) waitOn(gen, seen);
				sleepers.fetch_sub(1, std::memory_order_seq_cst);
				continue;
			}
			seen = g;
			if (_quit.load()) return;
			_busy.fetch_add(1, std::memory_order_seq_cst);
			if (_open.load(std::memory_order_seq_cst)) work();
			_busy.fetch_sub(1, std::memory_order_seq_cst);
		}
	}

	// the sleep on _gen: libc++'s atomic wait polls on the web and spins before its futex on Android, so use the futex
	// (Atomics.wait / notify on the web) directly.
	static void waitOn(std::atomic<uint32_t>& a, uint32_t seen)
	{
#ifdef __EMSCRIPTEN__
		emscripten_futex_wait(reinterpret_cast<volatile void*>(&a), seen, INFINITY);
#elif defined(__ANDROID__) || defined(__linux__)
		syscall(SYS_futex, reinterpret_cast<uint32_t*>(&a), FUTEX_WAIT_PRIVATE, seen, nullptr, nullptr, 0);
#else
		a.wait(seen, std::memory_order_seq_cst);
#endif
	}
	static void notifyOn(std::atomic<uint32_t>& a)
	{
#ifdef __EMSCRIPTEN__
		emscripten_futex_wake(reinterpret_cast<volatile void*>(&a), INT_MAX);
#elif defined(__ANDROID__) || defined(__linux__)
		syscall(SYS_futex, reinterpret_cast<uint32_t*>(&a), FUTEX_WAKE_PRIVATE, INT_MAX, nullptr, nullptr, 0);
#else
		a.notify_all();
#endif
	}
	void notifyGen() { notifyOn(_gen); }
	void notifyWide() { notifyOn(_genWide); }

	std::vector<std::thread> _workers;
	void (*_call)(void*, size_t, size_t) = nullptr;
	void* _ctx = nullptr;
	size_t _n = 0, _grain = 1;
	alignas(64) std::atomic<size_t> _next{0};
	alignas(64) std::atomic<size_t> _doneItems{0};
	alignas(64) std::atomic<uint32_t> _gen{0};
	alignas(64) std::atomic<uint32_t> _genWide{0};
	std::atomic<int> _wideSleepers{0};
	alignas(64) std::atomic<int> _busy{0};
	std::atomic<int> _sleepers{0};
	std::atomic<bool> _open{false};
	std::atomic<bool> _quit{false};
	alignas(64) std::atomic<bool> _park{false};
};
