#include "filepicker.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <unordered_map>

#include "axmol/base/Director.h"
#include "axmol/platform/FileUtils.h"
#include "fmt/format.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#pragma comment(lib, "comdlg32.lib")
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#elif defined(__ANDROID__)
#include <jni.h>
#include "axmol/platform/android/jni/JniHelper.h"
#else
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
	void post(std::function<void()> fn) { ax::Director::getInstance()->postTask(std::move(fn)); }

	// callbacks waiting for the web page / Android activity, by request id (main thread only)
	template <class F>
	struct Pending
	{
		std::unordered_map<int, F> map;
		int next = 0;
		int add(F f)
		{
			map[++next] = std::move(f);
			return next;
		}
		F take(int id)
		{
			auto it = map.find(id);
			if (it == map.end()) return {};
			F f = std::move(it->second);
			map.erase(it);
			return f;
		}
	};
	using OpenDone = std::function<void(std::vector<std::string>, filepicker::Status)>;
	using CountDone = std::function<void(int)>;
	using NameDone = std::function<void(std::string)>;
	[[maybe_unused]] Pending<OpenDone>& pendingOpen() { static Pending<OpenDone> p; return p; }
	[[maybe_unused]] Pending<CountDone>& pendingCount() { static Pending<CountDone> p; return p; }
	[[maybe_unused]] Pending<NameDone>& pendingName() { static Pending<NameDone> p; return p; }

#if defined(_WIN32)
	std::wstring widen(const std::string& s)
	{
		if (s.empty()) return {};
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
		std::wstring w(n, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
		return w;
	}

	std::string narrow(const wchar_t* w)
	{
		const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
		if (n <= 1) return {};
		std::string s(n - 1, '\0');
		WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
		return s;
	}

	fs::path toPath(const std::string& utf8) { return fs::path(widen(utf8)); }

	// "<description>\0*.a;*.b\0\0"
	std::wstring filterOf(const std::string& description, const std::vector<std::string>& exts)
	{
		std::wstring f = widen(description);
		f.push_back(L'\0');
		for (size_t i = 0; i < exts.size(); i++)
		{
			if (i) f.push_back(L';');
			f += widen("*." + exts[i]);
		}
		f.push_back(L'\0');
		f.push_back(L'\0');
		return f;
	}
#else
	fs::path toPath(const std::string& utf8) { return fs::path(utf8); }
#endif

	[[maybe_unused]] bool writeFile(const std::string& path, const std::string& data)
	{
#ifdef _WIN32
		FILE* f = _wfopen(widen(path).c_str(), L"wb");
#else
		FILE* f = std::fopen(path.c_str(), "wb");
#endif
		if (!f) return false;
		const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
		return std::fclose(f) == 0 && ok;
	}

	// folder/name, or folder/name_2<ext>, _3... when taken (the level export's rule: "a.gdlvl" -> "a.gdlvl_2.gdlvl")
	[[maybe_unused]] std::string freePath(const std::string& folder, const std::string& name)
	{
		const std::string base = folder + "/" + name;
		const size_t dot = name.rfind('.');
		const std::string ext = dot == std::string::npos ? "" : name.substr(dot);
		std::error_code ec;
		std::string path = base;
		for (int n = 2; fs::exists(toPath(path), ec); n++) path = fmt::format("{}_{}{}", base, n, ext);
		return path;
	}

	[[maybe_unused]] int writeAllTo(const std::string& folder, const std::vector<filepicker::File>& files)
	{
		int written = 0;
		for (const filepicker::File& f : files)
			if (writeFile(freePath(folder, f.name), f.data)) written++;
		return written;
	}

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
	// ---- Linux: zenity / kdialog, run on a thread (the window keeps drawing) ----
	struct Run
	{
		int exit = -1;   // 127 = the program is not installed
		std::string out;
	};

	Run run(const std::vector<std::string>& args)
	{
		Run r;
		int fds[2];
		if (pipe(fds) != 0) return r;
		std::vector<char*> argv;
		for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
		argv.push_back(nullptr);
		const pid_t pid = fork();
		if (pid == 0)
		{
			dup2(fds[1], STDOUT_FILENO);
			const int null = open("/dev/null", O_WRONLY);
			if (null >= 0) dup2(null, STDERR_FILENO);
			close(fds[0]);
			close(fds[1]);
			execvp(argv[0], argv.data());
			_exit(127);
		}
		close(fds[1]);
		if (pid < 0)
		{
			close(fds[0]);
			return r;
		}
		char buf[4096];
		for (ssize_t n; (n = read(fds[0], buf, sizeof(buf))) > 0;) r.out.append(buf, (size_t)n);
		close(fds[0]);
		int status = 0;
		waitpid(pid, &status, 0);
		r.exit = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
		return r;
	}

	std::vector<std::string> lines(const std::string& text)
	{
		std::vector<std::string> out;
		size_t at = 0;
		while (at < text.size())
		{
			size_t end = text.find('\n', at);
			if (end == std::string::npos) end = text.size();
			std::string line = text.substr(at, end - at);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (!line.empty()) out.push_back(line);
			at = end + 1;
		}
		return out;
	}

	bool kdeFirst()
	{
		const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
		return desktop && std::strstr(desktop, "KDE");
	}

	std::string home()
	{
		const char* h = std::getenv("HOME");
		return h ? h : "/";
	}

	// the first installed dialog's answer: Picked with its lines, Cancelled, or Unavailable
	filepicker::Status ask(const std::vector<std::string>& zenity, const std::vector<std::string>& kdialog, std::vector<std::string>& out)
	{
		const bool kde = kdeFirst();
		for (const auto* args : { kde ? &kdialog : &zenity, kde ? &zenity : &kdialog })
		{
			const Run r = run(*args);
			if (r.exit == 127) continue;
			if (r.exit != 0) return filepicker::Status::Cancelled;
			out = lines(r.out);
			return out.empty() ? filepicker::Status::Cancelled : filepicker::Status::Picked;
		}
		return filepicker::Status::Unavailable;
	}

	std::string patterns(const std::vector<std::string>& exts)
	{
		std::string p;
		for (const std::string& e : exts) p += (p.empty() ? "*." : " *.") + e;
		return p.empty() ? "*" : p;
	}
#endif
}

// ======================================================================================================================
#if defined(_WIN32)

void filepicker::openFiles(const std::string& title, const std::string& description, const std::vector<std::string>& exts,
						   const std::string&, bool multiple, std::function<void(std::vector<std::string>, Status)> done)
{
	std::vector<wchar_t> buf(0x10000, L'\0');
	const std::wstring filter = filterOf(description, exts);
	const std::wstring wtitle = widen(title);
	OPENFILENAMEW ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filter.c_str();
	ofn.lpstrFile = buf.data();
	ofn.nMaxFile = (DWORD)buf.size();
	ofn.lpstrTitle = wtitle.c_str();
	// FUN_140074e80's flags for the multi-select
	ofn.Flags = multiple ? 0x81208 : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER);
	std::vector<std::string> out;
	if (!GetOpenFileNameW(&ofn))
	{
		done(out, Status::Cancelled);
		return;
	}
	// one file: the path. Several: the folder, then each name, separated by NUL
	const wchar_t* p = buf.data();
	const std::string first = narrow(p);
	p += wcslen(p) + 1;
	if (!*p) out.push_back(first);
	for (; *p; p += wcslen(p) + 1) out.push_back(first + "\\" + narrow(p));
	done(out, Status::Picked);
}

void filepicker::saveFile(const std::string& title, const std::string& description, const std::string& ext,
						  const std::string& suggestedName, std::string data, std::function<void(int)> done)
{
	wchar_t path[MAX_PATH]{};
	wcsncpy_s(path, widen(suggestedName).c_str(), _TRUNCATE);
	const std::wstring filter = filterOf(description, { ext });
	const std::wstring wtitle = widen(title), wext = widen(ext);
	OPENFILENAMEW ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filter.c_str();
	ofn.lpstrFile = path;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrTitle = wtitle.c_str();
	ofn.lpstrDefExt = wext.c_str();
	ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
	if (!GetSaveFileNameW(&ofn))
	{
		done(-1);
		return;
	}
	done(writeFile(narrow(path), data) ? 1 : 0);
}

void filepicker::pickFolder(const std::string& title, std::function<void(std::string, Status)> done)
{
	wchar_t path[MAX_PATH]{};
	const std::wstring wtitle = widen(title);
	BROWSEINFOW bi{};
	bi.hwndOwner = GetActiveWindow();
	bi.lpszTitle = wtitle.c_str();
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
	if (!id)
	{
		done("", Status::Cancelled);
		return;
	}
	const bool ok = SHGetPathFromIDListW(id, path) != 0;
	CoTaskMemFree(id);
	if (ok) done(narrow(path), Status::Picked);
	else done("", Status::Cancelled);
}

void filepicker::saveFilesToFolder(const std::string& title, std::vector<File> files, std::function<void(int)> done)
{
	pickFolder(title, [files = std::move(files), done](std::string folder, Status status) {
		done(status == Status::Picked ? writeAllTo(folder, files) : -1);
	});
}

bool filepicker::openFolder(const std::string& path)
{
	return (INT_PTR)ShellExecuteW(nullptr, L"open", widen(path).c_str(), nullptr, nullptr, SW_SHOWDEFAULT) > 32;
}

void filepicker::discardPicked(const std::vector<std::string>&) {}
void filepicker::init() {}
bool filepicker::linkedFolderSupported() { return false; }
void filepicker::linkFolder(std::function<void(std::string)> done) { done(""); }
void filepicker::unlinkFolder() {}
std::string filepicker::linkedFolderName() { return {}; }
void filepicker::linkedFolderWrite(const std::string&, const std::string&) {}
void filepicker::linkedFolderRemove(const std::string&) {}
bool filepicker::openLinkedFolder() { return false; }

// ======================================================================================================================
#elif defined(__EMSCRIPTEN__)

// ids answer through these; values are UTF-8, several paths joined by char 1
extern "C" EMSCRIPTEN_KEEPALIVE void od_fp_opened(int id, const char* joined, int status)
{
	std::vector<std::string> paths;
	const std::string all = joined ? joined : "";
	for (size_t at = 0; at < all.size();)
	{
		size_t end = all.find('\x01', at);
		if (end == std::string::npos) end = all.size();
		if (end > at) paths.push_back(all.substr(at, end - at));
		at = end + 1;
	}
	post([id, paths, status] {
		if (auto done = pendingOpen().take(id)) done(paths, (filepicker::Status)status);
	});
}

extern "C" EMSCRIPTEN_KEEPALIVE void od_fp_counted(int id, int result)
{
	post([id, result] {
		if (auto done = pendingCount().take(id)) done(result);
	});
}

extern "C" EMSCRIPTEN_KEEPALIVE void od_fp_named(int id, const char* name)
{
	const std::string n = name ? name : "";
	post([id, n] {
		if (auto done = pendingName().take(id)) done(n);
	});
}

// the shared helpers: replies, downloads, the linked folder kept in IndexedDB (permission asked again on the first
// click or key of a visit when the browser forgot it)
EM_JS(void, od_fp_setup, (), {
	if (Module.odFp) return;
	var fp = Module.odFp = {};
	fp.str = function(s) {
		var n = lengthBytesUTF8(s);
		var p = _malloc(n + 1);
		stringToUTF8(s, p, n + 1);
		return p;
	};
	fp.opened = function(id, paths, status) {
		var p = fp.str(paths.join(String.fromCharCode(1)));
		Module._od_fp_opened(id, p, status);
		_free(p);
	};
	fp.counted = function(id, n) { Module._od_fp_counted(id, n); };
	fp.named = function(id, name) {
		var p = fp.str(name);
		Module._od_fp_named(id, p);
		_free(p);
	};
	fp.clean = function(name) { return name.split("/").join("_").split(String.fromCharCode(92)).join("_").split(String.fromCharCode(1)).join("_"); };
	fp.download = function(name, bytes) {
		var url = URL.createObjectURL(new Blob([bytes], { type: "application/octet-stream" }));
		var a = document.createElement("a");
		a.href = url;
		a.download = name;
		a.style.display = "none";
		document.body.appendChild(a);
		a.click();
		document.body.removeChild(a);
		setTimeout(function() { URL.revokeObjectURL(url); }, 60000);
	};
	fp.exists = function(dir, name) {
		return dir.getFileHandle(name).then(function() { return true; }, function() { return false; });
	};
	fp.freeName = function(dir, name, n) {
		var dot = name.lastIndexOf(".");
		var ext = dot < 0 ? "" : name.substring(dot);
		var tryName = n < 2 ? name : name + "_" + n + ext;
		return fp.exists(dir, tryName).then(function(taken) { return taken ? fp.freeName(dir, name, n < 2 ? 2 : n + 1) : tryName; });
	};
	fp.write = function(dir, name, bytes) {
		return dir.getFileHandle(name, { create: true }).then(function(h) { return h.createWritable(); }).then(function(w) {
			return w.write(bytes).then(function() { return w.close(); });
		});
	};
	fp.db = function() {
		return new Promise(function(resolve, reject) {
			var req = indexedDB.open("opendash-folders", 1);
			req.onupgradeneeded = function() { req.result.createObjectStore("folders"); };
			req.onsuccess = function() { resolve(req.result); };
			req.onerror = function() { reject(req.error); };
		});
	};
	fp.dbDo = function(mode, fn) {
		return fp.db().then(function(db) {
			return new Promise(function(resolve, reject) {
				var tx = db.transaction("folders", mode);
				var req = fn(tx.objectStore("folders"));
				tx.oncomplete = function() { resolve(req ? req.result : undefined); };
				tx.onerror = function() { reject(tx.error); };
			});
		});
	};
	fp.linked = null;
	fp.granted = false;
	fp.queue = new Map();
	fp.flush = function() {
		if (!fp.linked || !fp.granted) return;
		var jobs = Array.from(fp.queue.entries());
		fp.queue.clear();
		jobs.forEach(function(job) {
			var p = job[1] === null ? fp.linked.removeEntry(job[0]) : fp.write(fp.linked, job[0], job[1]);
			p.catch(function() {});
		});
	};
	fp.askOnGesture = function() {
		var ask = function() {
			document.removeEventListener("pointerdown", ask, true);
			document.removeEventListener("keydown", ask, true);
			if (!fp.linked) return;
			fp.linked.requestPermission({ mode: "readwrite" }).then(function(state) {
				fp.granted = state === "granted";
				fp.flush();
			}, function() {});
		};
		document.addEventListener("pointerdown", ask, true);
		document.addEventListener("keydown", ask, true);
	};
	fp.setLinked = function(handle) {
		fp.linked = handle;
		fp.granted = false;
		if (!handle) return;
		handle.queryPermission({ mode: "readwrite" }).then(function(state) {
			if (fp.linked !== handle) return;
			fp.granted = state === "granted";
			if (fp.granted) fp.flush();
			else fp.askOnGesture();
		}, function() {});
	};
	if (window.showDirectoryPicker && window.indexedDB) {
		fp.dbDo("readonly", function(store) { return store.get("backups"); }).then(function(handle) {
			if (handle && !fp.linked) fp.setLinked(handle);
		}, function() {});
	}
});

EM_JS(void, od_fp_open_js, (int id, const char* acceptPtr, int multiple), {
	var fp = Module.odFp;
	var input = document.createElement("input");
	input.type = "file";
	input.multiple = !!multiple;
	var ios = /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
	var accept = UTF8ToString(acceptPtr);
	if (!ios && accept) input.accept = accept;
	input.style.display = "none";
	document.body.appendChild(input);
	var finished = false;
	var finish = function(paths, status) {
		if (finished) return;
		finished = true;
		if (input.parentNode) input.parentNode.removeChild(input);
		fp.opened(id, paths, status);
	};
	input.addEventListener("cancel", function() { finish([], 1); });
	input.addEventListener("change", function() {
		var files = input.files ? Array.prototype.slice.call(input.files) : [];
		if (!files.length) { finish([], 1); return; }
		Promise.all(files.map(function(f) { return f.arrayBuffer(); })).then(function(bufs) {
			try { FS.mkdir("/odpick"); } catch (e) {}
			var dir = "/odpick/" + id;
			try { FS.mkdir(dir); } catch (e) {}
			var paths = [];
			for (var i = 0; i < bufs.length; i++) {
				var path = dir + "/" + i + "_" + fp.clean(files[i].name);
				FS.writeFile(path, new Uint8Array(bufs[i]));
				paths.push(path);
			}
			finish(paths, 0);
		}).catch(function() { finish([], 1); });
	});
	input.click();
});

EM_JS(void, od_fp_save_js, (int id, const char* namePtr, const char* data, int len, const char* descPtr, const char* extPtr), {
	var fp = Module.odFp;
	var name = UTF8ToString(namePtr);
	var bytes = HEAPU8.slice(data, data + len);
	if (!window.showSaveFilePicker) {
		fp.download(name, bytes);
		fp.counted(id, 1);
		return;
	}
	var ext = "." + UTF8ToString(extPtr);
	window.showSaveFilePicker({ suggestedName: name, types: [{ description: UTF8ToString(descPtr), accept: { "application/octet-stream": [ext] } }] })
		.then(function(handle) { return handle.createWritable(); })
		.then(function(w) { return w.write(bytes).then(function() { return w.close(); }); })
		.then(function() { fp.counted(id, 1); }, function(e) {
			if (e && e.name === "AbortError") { fp.counted(id, -1); return; }
			fp.download(name, bytes);
			fp.counted(id, 1);
		});
});

// the files staged in /odsave/<id>/<index>, their names joined by char 1
EM_JS(void, od_fp_save_folder_js, (int id, const char* namesPtr), {
	var fp = Module.odFp;
	var names = UTF8ToString(namesPtr).split(String.fromCharCode(1));
	var dir = "/odsave/" + id;
	var files = names.map(function(name, i) {
		var bytes = FS.readFile(dir + "/" + i);
		try { FS.unlink(dir + "/" + i); } catch (e) {}
		return { name: name, bytes: bytes };
	});
	try { FS.rmdir(dir); } catch (e) {}
	var downloadAll = function() {
		files.forEach(function(f) { fp.download(f.name, f.bytes); });
		fp.counted(id, files.length);
	};
	if (!window.showDirectoryPicker) { downloadAll(); return; }
	window.showDirectoryPicker({ id: "opendash-export", mode: "readwrite" }).then(function(handle) {
		var written = 0;
		var next = function(i) {
			if (i >= files.length) return Promise.resolve();
			return fp.freeName(handle, files[i].name, 0)
				.then(function(free) { return fp.write(handle, free, files[i].bytes); })
				.then(function() { written++; }, function() {})
				.then(function() { return next(i + 1); });
		};
		return next(0).then(function() { fp.counted(id, written); });
	}, function(e) {
		if (e && e.name === "AbortError") fp.counted(id, -1);
		else downloadAll();
	});
});

EM_JS(int, od_fp_link_supported, (), { return window.showDirectoryPicker && window.indexedDB ? 1 : 0; });

EM_JS(void, od_fp_link_js, (int id), {
	var fp = Module.odFp;
	window.showDirectoryPicker({ id: "opendash-backups", mode: "readwrite" }).then(function(handle) {
		return fp.dbDo("readwrite", function(store) { return store.put(handle, "backups"); }).then(function() {
			fp.setLinked(handle);
			fp.granted = true;
			fp.named(id, handle.name);
		});
	}).catch(function() { fp.named(id, ""); });
});

EM_JS(void, od_fp_unlink_js, (), {
	var fp = Module.odFp;
	fp.setLinked(null);
	fp.queue.clear();
	fp.dbDo("readwrite", function(store) { return store.delete("backups"); }).catch(function() {});
});

EM_JS(char*, od_fp_linked_name_js, (), {
	var fp = Module.odFp;
	return fp.str(fp.linked ? fp.linked.name : "");
});

// data = null: remove the file
EM_JS(void, od_fp_linked_write_js, (const char* namePtr, const char* data, int len), {
	var fp = Module.odFp;
	if (!fp.linked) return;
	fp.queue.set(UTF8ToString(namePtr), data ? HEAPU8.slice(data, data + len) : null);
	fp.flush();
});

namespace
{
	void setup()
	{
		static bool done = false;
		if (!done)
		{
			done = true;
			od_fp_setup();
		}
	}
}

void filepicker::openFiles(const std::string&, const std::string&, const std::vector<std::string>& exts, const std::string&,
						   bool multiple, std::function<void(std::vector<std::string>, Status)> done)
{
	setup();
	std::string accept;
	for (const std::string& e : exts) accept += (accept.empty() ? "." : ",.") + e;
	od_fp_open_js(pendingOpen().add(std::move(done)), accept.c_str(), multiple ? 1 : 0);
}

void filepicker::discardPicked(const std::vector<std::string>& paths)
{
	auto fu = ax::FileUtils::getInstance();
	for (const std::string& p : paths) fu->removeFile(p);
	if (!paths.empty()) fu->removeDirectory(paths[0].substr(0, paths[0].rfind('/') + 1));
}

void filepicker::saveFile(const std::string&, const std::string& description, const std::string& ext, const std::string& suggestedName,
						  std::string data, std::function<void(int)> done)
{
	setup();
	od_fp_save_js(pendingCount().add(std::move(done)), suggestedName.c_str(), data.data(), (int)data.size(), description.c_str(), ext.c_str());
}

void filepicker::saveFilesToFolder(const std::string&, std::vector<File> files, std::function<void(int)> done)
{
	setup();
	const int id = pendingCount().add(std::move(done));
	const std::string dir = fmt::format("/odsave/{}", id);
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::string names;
	for (size_t i = 0; i < files.size(); i++)
	{
		writeFile(fmt::format("{}/{}", dir, i), files[i].data);
		if (i) names += '\x01';
		names += files[i].name;
	}
	od_fp_save_folder_js(id, names.c_str());
}

void filepicker::pickFolder(const std::string&, std::function<void(std::string, Status)> done) { done("", Status::Unavailable); }
bool filepicker::openFolder(const std::string&) { return false; }

void filepicker::init() { setup(); }
bool filepicker::linkedFolderSupported() { return od_fp_link_supported() != 0; }

void filepicker::linkFolder(std::function<void(std::string)> done)
{
	setup();
	if (!linkedFolderSupported())
	{
		done("");
		return;
	}
	od_fp_link_js(pendingName().add(std::move(done)));
}

void filepicker::unlinkFolder()
{
	setup();
	od_fp_unlink_js();
}

std::string filepicker::linkedFolderName()
{
	setup();
	char* p = od_fp_linked_name_js();
	std::string name = p ? p : "";
	free(p);
	return name;
}

void filepicker::linkedFolderWrite(const std::string& name, const std::string& data)
{
	setup();
	od_fp_linked_write_js(name.c_str(), data.data(), (int)data.size());
}

void filepicker::linkedFolderRemove(const std::string& name)
{
	setup();
	od_fp_linked_write_js(name.c_str(), nullptr, 0);
}

bool filepicker::openLinkedFolder() { return false; }

// ======================================================================================================================
#elif defined(__ANDROID__)

namespace
{
	const char* const kJava = "org/axmol/cpp/ODFiles";

	jbyteArray bytes(JNIEnv* env, const std::string& data)
	{
		jbyteArray a = env->NewByteArray((jsize)data.size());
		env->SetByteArrayRegion(a, 0, (jsize)data.size(), reinterpret_cast<const jbyte*>(data.data()));
		return a;
	}

	void clearException(JNIEnv* env)
	{
		if (env->ExceptionCheck()) env->ExceptionClear();
	}
}

extern "C" JNIEXPORT void JNICALL Java_org_axmol_cpp_ODFiles_nativeOpened(JNIEnv* env, jclass, jint id, jobjectArray paths, jint status)
{
	std::vector<std::string> out;
	const jsize n = paths ? env->GetArrayLength(paths) : 0;
	for (jsize i = 0; i < n; i++)
	{
		auto s = (jstring)env->GetObjectArrayElement(paths, i);
		out.push_back(ax::JniHelper::jstring2string(s));
		env->DeleteLocalRef(s);
	}
	post([id, out, status] {
		if (auto done = pendingOpen().take(id)) done(out, (filepicker::Status)status);
	});
}

extern "C" JNIEXPORT void JNICALL Java_org_axmol_cpp_ODFiles_nativeCounted(JNIEnv*, jclass, jint id, jint result)
{
	post([id, result] {
		if (auto done = pendingCount().take(id)) done(result);
	});
}

extern "C" JNIEXPORT void JNICALL Java_org_axmol_cpp_ODFiles_nativeNamed(JNIEnv*, jclass, jint id, jstring name)
{
	const std::string n = ax::JniHelper::jstring2string(name);
	post([id, n] {
		if (auto done = pendingName().take(id)) done(n);
	});
}

void filepicker::openFiles(const std::string&, const std::string&, const std::vector<std::string>&, const std::string& mime, bool multiple,
						   std::function<void(std::vector<std::string>, Status)> done)
{
	const int id = pendingOpen().add(std::move(done));
	ax::JniHelper::callStaticVoidMethod(kJava, "openFiles", id, mime, multiple);
}

void filepicker::discardPicked(const std::vector<std::string>& paths)
{
	std::error_code ec;
	for (const std::string& p : paths) fs::remove(p, ec);
	if (!paths.empty()) fs::remove(fs::path(paths[0]).parent_path(), ec);
}

void filepicker::saveFile(const std::string&, const std::string&, const std::string&, const std::string& suggestedName, std::string data,
						  std::function<void(int)> done)
{
	const int id = pendingCount().add(std::move(done));
	ax::JniMethodInfo m;
	if (!ax::JniHelper::getStaticMethodInfo(m, kJava, "saveFile", "(ILjava/lang/String;[B)V"))
	{
		Java_org_axmol_cpp_ODFiles_nativeCounted(nullptr, nullptr, id, -2);
		return;
	}
	jstring name = m.env->NewStringUTF(suggestedName.c_str());
	jbyteArray b = bytes(m.env, data);
	m.env->CallStaticVoidMethod(m.classID, m.methodID, (jint)id, name, b);
	clearException(m.env);
	m.env->DeleteLocalRef(name);
	m.env->DeleteLocalRef(b);
	m.env->DeleteLocalRef(m.classID);
}

void filepicker::saveFilesToFolder(const std::string&, std::vector<File> files, std::function<void(int)> done)
{
	const int id = pendingCount().add(std::move(done));
	ax::JniMethodInfo m;
	if (!ax::JniHelper::getStaticMethodInfo(m, kJava, "saveFilesToFolder", "(I[Ljava/lang/String;[[B)V"))
	{
		Java_org_axmol_cpp_ODFiles_nativeCounted(nullptr, nullptr, id, -2);
		return;
	}
	JNIEnv* env = m.env;
	jclass stringClass = env->FindClass("java/lang/String");
	jclass bytesClass = env->FindClass("[B");
	jobjectArray names = env->NewObjectArray((jsize)files.size(), stringClass, nullptr);
	jobjectArray datas = env->NewObjectArray((jsize)files.size(), bytesClass, nullptr);
	for (size_t i = 0; i < files.size(); i++)
	{
		jstring s = env->NewStringUTF(files[i].name.c_str());
		jbyteArray b = bytes(env, files[i].data);
		env->SetObjectArrayElement(names, (jsize)i, s);
		env->SetObjectArrayElement(datas, (jsize)i, b);
		env->DeleteLocalRef(s);
		env->DeleteLocalRef(b);
	}
	env->CallStaticVoidMethod(m.classID, m.methodID, (jint)id, names, datas);
	clearException(env);
	env->DeleteLocalRef(names);
	env->DeleteLocalRef(datas);
	env->DeleteLocalRef(stringClass);
	env->DeleteLocalRef(bytesClass);
	env->DeleteLocalRef(m.classID);
}

void filepicker::pickFolder(const std::string&, std::function<void(std::string, Status)> done) { done("", Status::Unavailable); }
bool filepicker::openFolder(const std::string&) { return false; }

void filepicker::init() {}
bool filepicker::linkedFolderSupported() { return true; }

void filepicker::linkFolder(std::function<void(std::string)> done)
{
	const int id = pendingName().add(std::move(done));
	ax::JniHelper::callStaticVoidMethod(kJava, "linkFolder", id);
}

void filepicker::unlinkFolder() { ax::JniHelper::callStaticVoidMethod(kJava, "unlinkFolder"); }

std::string filepicker::linkedFolderName() { return ax::JniHelper::callStaticStringMethod(kJava, "linkedFolderName"); }

void filepicker::linkedFolderWrite(const std::string& name, const std::string& data)
{
	ax::JniMethodInfo m;
	if (!ax::JniHelper::getStaticMethodInfo(m, kJava, "linkedFolderWrite", "(Ljava/lang/String;[B)V")) return;
	jstring n = m.env->NewStringUTF(name.c_str());
	jbyteArray b = bytes(m.env, data);
	m.env->CallStaticVoidMethod(m.classID, m.methodID, n, b);
	clearException(m.env);
	m.env->DeleteLocalRef(n);
	m.env->DeleteLocalRef(b);
	m.env->DeleteLocalRef(m.classID);
}

void filepicker::linkedFolderRemove(const std::string& name) { ax::JniHelper::callStaticVoidMethod(kJava, "linkedFolderRemove", name); }

bool filepicker::openLinkedFolder() { return ax::JniHelper::callStaticBooleanMethod(kJava, "openLinkedFolder"); }

// ======================================================================================================================
#else   // Linux

void filepicker::openFiles(const std::string& title, const std::string& description, const std::vector<std::string>& exts,
						   const std::string&, bool multiple, std::function<void(std::vector<std::string>, Status)> done)
{
	const std::string pattern = patterns(exts);
	std::vector<std::string> zenity = { "zenity", "--file-selection", "--title=" + title, "--file-filter=" + description + " | " + pattern,
										"--file-filter=All files | *" };
	std::vector<std::string> kdialog = { "kdialog", "--title", title, "--getopenfilename", home(), description + " (" + pattern + ")" };
	if (multiple)
	{
		zenity.insert(zenity.end(), { "--multiple", "--separator=\n" });
		kdialog.insert(kdialog.end(), { "--multiple", "--separate-output" });
	}
	std::thread([zenity, kdialog, done] {
		std::vector<std::string> out;
		const Status status = ask(zenity, kdialog, out);
		post([out, status, done] { done(out, status); });
	}).detach();
}

void filepicker::discardPicked(const std::vector<std::string>&) {}

void filepicker::saveFile(const std::string& title, const std::string& description, const std::string& ext, const std::string& suggestedName,
						  std::string data, std::function<void(int)> done)
{
	const std::string pattern = patterns({ ext });
	const std::vector<std::string> zenity = { "zenity", "--file-selection", "--save", "--confirm-overwrite", "--title=" + title,
											  "--filename=" + home() + "/" + suggestedName, "--file-filter=" + description + " | " + pattern };
	const std::vector<std::string> kdialog = { "kdialog", "--title", title, "--getsavefilename", home() + "/" + suggestedName,
											   description + " (" + pattern + ")" };
	std::thread([zenity, kdialog, ext, data = std::move(data), done] {
		std::vector<std::string> out;
		const Status status = ask(zenity, kdialog, out);
		int result = status == Status::Unavailable ? -2 : -1;
		if (status == Status::Picked)
		{
			std::string path = out[0];
			if (toPath(path).extension().empty()) path += "." + ext;
			result = writeFile(path, data) ? 1 : 0;
		}
		post([result, done] { done(result); });
	}).detach();
}

void filepicker::pickFolder(const std::string& title, std::function<void(std::string, Status)> done)
{
	const std::vector<std::string> zenity = { "zenity", "--file-selection", "--directory", "--title=" + title };
	const std::vector<std::string> kdialog = { "kdialog", "--title", title, "--getexistingdirectory", home() };
	std::thread([zenity, kdialog, done] {
		std::vector<std::string> out;
		const Status status = ask(zenity, kdialog, out);
		const std::string path = status == Status::Picked ? out[0] : "";
		post([path, status, done] { done(path, status); });
	}).detach();
}

void filepicker::saveFilesToFolder(const std::string& title, std::vector<File> files, std::function<void(int)> done)
{
	auto shared = std::make_shared<std::vector<File>>(std::move(files));
	pickFolder(title, [shared, done](std::string folder, Status status) {
		done(status == Status::Picked ? writeAllTo(folder, *shared) : status == Status::Unavailable ? -2 : -1);
	});
}

bool filepicker::openFolder(const std::string& path)
{
	std::error_code ec;
	if (!fs::is_directory(path, ec)) return false;
	std::thread([path] { run({ "xdg-open", path }); }).detach();
	return true;
}

void filepicker::init() {}
bool filepicker::linkedFolderSupported() { return false; }
void filepicker::linkFolder(std::function<void(std::string)> done) { done(""); }
void filepicker::unlinkFolder() {}
std::string filepicker::linkedFolderName() { return {}; }
void filepicker::linkedFolderWrite(const std::string&, const std::string&) {}
void filepicker::linkedFolderRemove(const std::string&) {}
bool filepicker::openLinkedFolder() { return false; }

#endif
