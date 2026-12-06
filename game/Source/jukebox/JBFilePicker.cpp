#include "jukebox/JBFilePicker.h"

#include "axmol/audio/AudioDecoder.h"
#include "axmol/audio/AudioDecoderManager.h"
#include "axmol/base/Director.h"
#include "jukebox/JBSettings.h"

#if defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <unordered_map>
#else
#include "GameToolbox/filepicker.h"
#endif

namespace jukebox
{

bool isPathValidSong(const std::string& path)
{
	ax::AudioDecoder* decoder = ax::AudioDecoderManager::createDecoder(path);
	if (!decoder)
		return false;
	const bool ok = decoder->open(path) && decoder->getTotalFrames() > 0;
	ax::AudioDecoderManager::destroyDecoder(decoder);
	return ok;
}

#if defined(_WIN32)

static std::wstring widen(const std::string& s)
{
	if (s.empty())
		return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
	return w;
}

static std::string narrow(const std::wstring& w)
{
	if (w.empty())
		return {};
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
	return s;
}

void pickFile(const std::string& description, const std::vector<std::string>& patterns,
			  std::function<void(std::optional<std::string>, std::optional<std::string>)> done)
{
	std::wstring filter = widen(description);
	filter.push_back(L'\0');
	for (size_t i = 0; i < patterns.size(); i++)
	{
		if (i)
			filter.push_back(L';');
		filter += widen(patterns[i]);
	}
	filter.push_back(L'\0');
	filter.push_back(L'\0');
	wchar_t file[MAX_PATH * 4] = {};
	OPENFILENAMEW ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetActiveWindow();
	ofn.lpstrFilter = filter.c_str();
	ofn.lpstrFile = file;
	ofn.nMaxFile = (DWORD)(sizeof(file) / sizeof(file[0]));
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
	std::optional<std::string> path;
	std::optional<std::string> error;
	if (GetOpenFileNameW(&ofn))
		path = narrow(file);
	else if (const DWORD e = CommDlgExtendedError(); e != 0)
		error = "Unable to open file dialog (error " + std::to_string(e) + ")";
	ax::Director::getInstance()->postTask([done, error, path] { done(error, path); });
}

#elif defined(__EMSCRIPTEN__)

namespace
{
std::unordered_map<int, std::function<void(std::optional<std::string>, std::optional<std::string>)>>& pendingPicks()
{
	static std::unordered_map<int, std::function<void(std::optional<std::string>, std::optional<std::string>)>> m;
	return m;
}
}  // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void jb_pick_done(int id, const char* path)
{
	auto it = pendingPicks().find(id);
	if (it == pendingPicks().end())
		return;
	auto done = std::move(it->second);
	pendingPicks().erase(it);
	std::optional<std::string> p;
	if (path && *path)
		p = std::string(path);
	if (done)
		done(std::nullopt, p);
}

EM_JS(void, jb_pick_js, (int id, const char* acceptPtr), {
	var accept = UTF8ToString(acceptPtr);
	var input = document.createElement('input');
	input.type = 'file';
	input.accept = accept;
	input.style.display = 'none';
	document.body.appendChild(input);
	var finished = false;
	var finish = function(path) {
		if (finished) return;
		finished = true;
		if (input.parentNode) input.parentNode.removeChild(input);
		var n = lengthBytesUTF8(path);
		var p = _malloc(n + 1);
		stringToUTF8(path, p, n + 1);
		Module._jb_pick_done(id, p);
		_free(p);
	};
	input.addEventListener('cancel', function() { finish(''); });
	input.addEventListener('change', function() {
		var f = input.files && input.files[0];
		if (!f) { finish(''); return; }
		f.arrayBuffer().then(function(buf) {
			try { FS.mkdir('/jbpick'); } catch (e) {}
			var dir = '/jbpick/' + id;
			try { FS.mkdir(dir); } catch (e) {}
			var path = dir + '/' + f.name.split('/').join('_').split(String.fromCharCode(92)).join('_');
			FS.writeFile(path, new Uint8Array(buf));
			finish(path);
		}).catch(function() { finish(''); });
	});
	input.click();
});

void pickFile(const std::string&, const std::vector<std::string>& patterns,
			  std::function<void(std::optional<std::string>, std::optional<std::string>)> done)
{
	static int nextId = 0;
	const int id = ++nextId;
	std::string accept;
	for (auto& p : patterns)
	{
		if (!accept.empty())
			accept += ",";
		accept += p.rfind("*", 0) == 0 ? p.substr(1) : p;   // "*.mp3" -> ".mp3"
	}
	pendingPicks()[id] = std::move(done);
	jb_pick_js(id, accept.c_str());
}

#else

void pickFile(const std::string& description, const std::vector<std::string>& patterns,
			  std::function<void(std::optional<std::string>, std::optional<std::string>)> done)
{
	std::vector<std::string> exts;
	for (const std::string& p : patterns) exts.push_back(p.rfind("*.", 0) == 0 ? p.substr(2) : p);
	filepicker::openFiles("Select a song", description, exts, "*/*", false, [done](std::vector<std::string> paths, filepicker::Status status) {
		if (status == filepicker::Status::Unavailable) done(std::string("No file dialog was found. Install zenity or kdialog."), std::nullopt);
		else if (status == filepicker::Status::Picked && !paths.empty()) done(std::nullopt, paths[0]);
		else done(std::nullopt, std::nullopt);
	});
}

#endif

}  // namespace jukebox
