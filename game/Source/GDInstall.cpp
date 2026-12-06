#include "GDInstall.h"

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace
{
#ifdef _WIN32
// (the build has char8_t off, so paths go through UTF-16 here)
fs::path toPath(const std::string& utf8)
{
	const int chars = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
	if (chars <= 1) return {};
	std::wstring wide(chars - 1, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), chars);
	return fs::path(wide);
}

std::string utf8FromWide(const wchar_t* text)
{
	const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (bytes <= 1) return {};
	std::string out(bytes - 1, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), bytes, nullptr, nullptr);
	return out;
}

std::string toUtf8(const fs::path& p)
{
	return utf8FromWide(p.generic_wstring().c_str());
}
#else
fs::path toPath(const std::string& utf8)
{
	return fs::path(utf8);
}

std::string toUtf8(const fs::path& p)
{
	return p.generic_string();
}
#endif

// every Steam library named in <root>/steamapps/libraryfolders.vdf ("path" "<folder>"), after the root itself
std::vector<fs::path> steamLibraries(const fs::path& root)
{
	std::vector<fs::path> out = { root };
	std::ifstream in(root / "steamapps" / "libraryfolders.vdf", std::ios::binary);
	if (!in) return out;
	std::stringstream buf;
	buf << in.rdbuf();
	const std::string vdf = buf.str();
	for (size_t at = vdf.find("\"path\""); at != std::string::npos; at = vdf.find("\"path\"", at))
	{
		const size_t open = vdf.find('"', at + 6);
		const size_t close = open == std::string::npos ? open : vdf.find('"', open + 1);
		if (close == std::string::npos) break;
		std::string library;
		for (size_t i = open + 1; i < close; i++)
		{
			library += vdf[i];
			if (vdf[i] == '\\' && i + 1 < close && vdf[i + 1] == '\\') i++;   // the file escapes each backslash
		}
		out.push_back(toPath(library));
		at = close;
	}
	return out;
}

#ifdef _WIN32
std::string registryPath(HKEY root, const wchar_t* key, const wchar_t* value)
{
	wchar_t buffer[MAX_PATH * 2] = {};
	DWORD size = sizeof(buffer) - sizeof(wchar_t);
	if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS) return {};
	return utf8FromWide(buffer);
}
#endif

std::vector<fs::path> steamRoots()
{
	std::vector<fs::path> roots;
#ifdef _WIN32
	for (const std::string& r : { registryPath(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
								  registryPath(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"),
								  registryPath(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"),
								  std::string("C:\\Program Files (x86)\\Steam") })
		if (!r.empty()) roots.push_back(toPath(r));
#else
	// the native client, then the Flatpak and Snap ones
	const char* home = std::getenv("HOME");
	if (!home) return roots;
	const fs::path h = home;
	const char* xdg = std::getenv("XDG_DATA_HOME");
	roots = { h / ".steam/steam", h / ".steam/root", (xdg ? fs::path(xdg) : h / ".local/share") / "Steam",
			  h / ".var/app/com.valvesoftware.Steam/.local/share/Steam", h / ".var/app/com.valvesoftware.Steam/data/Steam",
			  h / "snap/steam/common/.local/share/Steam" };
#endif
	return roots;
}

#ifndef _WIN32
// the first line a command prints (empty when it fails); `missing` = the shell did not find the program
std::string firstLineOf(const std::string& command, bool& missing)
{
	missing = true;
	FILE* pipe = popen(command.c_str(), "r");
	if (!pipe) return {};
	std::string line;
	char buf[1024];
	while (fgets(buf, sizeof(buf), pipe)) line += buf;
	const int status = pclose(pipe);
	missing = WIFEXITED(status) && WEXITSTATUS(status) == 127;
	return status == 0 ? line.substr(0, line.find_first_of("\r\n")) : std::string();
}
#endif
}

bool GDInstall::isInstall(const std::string& folder)
{
	if (folder.empty()) return false;
	std::error_code ec;
	const fs::path f = toPath(folder);
	return fs::is_regular_file(f / "GeometryDash.exe", ec) && fs::is_directory(f / "Resources" / "icons", ec);
}

std::string GDInstall::normalize(const std::string& folder)
{
	if (isInstall(folder)) return toUtf8(toPath(folder));
	const std::string parent = toUtf8(toPath(folder).parent_path());
	return isInstall(parent) ? parent : std::string();
}

std::string GDInstall::find()
{
	if (const char* forced = std::getenv("OPENDASH_GD_DIR"))
	{
		const std::string folder = normalize(forced);
		if (!folder.empty()) return folder;
	}
	for (const fs::path& root : steamRoots())
		for (const fs::path& library : steamLibraries(root))
		{
			const std::string folder = toUtf8(library / "steamapps" / "common" / "Geometry Dash");
			if (isInstall(folder)) return folder;
		}
	return {};
}

std::string GDInstall::pickFolder()
{
#ifdef _WIN32
	std::string picked;
	const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
	IFileOpenDialog* dialog = nullptr;
	if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
	{
		DWORD options = 0;
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
		dialog->SetTitle(L"Choose the folder that contains GeometryDash.exe");
		IShellItem* item = nullptr;
		if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item)))
		{
			PWSTR path = nullptr;
			if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
			{
				picked = utf8FromWide(path);
				CoTaskMemFree(path);
			}
			item->Release();
		}
		dialog->Release();
	}
	if (com) CoUninitialize();
	return picked;
#else
	const char* title = "Choose the folder that contains GeometryDash.exe";
	const std::string zenity = std::string("zenity --file-selection --directory --title='") + title + "' 2>/dev/null";
	const std::string kdialog = std::string("kdialog --getexistingdirectory \"$HOME\" --title '") + title + "' 2>/dev/null";
	const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
	const bool kde = desktop && std::string(desktop).find("KDE") != std::string::npos;
	bool missing = false;
	const std::string first = firstLineOf(kde ? kdialog : zenity, missing);
	return missing ? firstLineOf(kde ? zenity : kdialog, missing) : first;
#endif
}

std::string GDInstall::protonSaveFolder()
{
#ifdef _WIN32
	return {};
#else
	for (const fs::path& root : steamRoots())
		for (const fs::path& library : steamLibraries(root))
		{
			const fs::path dir = library / "steamapps/compatdata/322170/pfx/drive_c/users/steamuser/AppData/Local/GeometryDash";
			std::error_code ec;
			if (fs::is_directory(dir, ec)) return toUtf8(dir) + "/";
		}
	return {};
#endif
}

std::string GDInstall::runningFolder()
{
#ifdef _WIN32
	return {};
#else
	// a Wine process's command line holds the Windows path of its .exe ("Z:\\...\\GeometryDash.exe", or another drive
	// that the prefix's dosdevices maps); its working folder is usually the game's folder too
	std::error_code ec;
	for (const auto& entry : fs::directory_iterator("/proc", ec))
	{
		const std::string pid = entry.path().filename().string();
		if (pid.empty() || pid.find_first_not_of("0123456789") != std::string::npos) continue;
		std::ifstream in(entry.path() / "cmdline", std::ios::binary);
		std::string cmdline((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		std::string exe;
		for (size_t at = 0; at < cmdline.size();)
		{
			size_t end = cmdline.find('\0', at);
			if (end == std::string::npos) end = cmdline.size();
			const std::string arg = cmdline.substr(at, end - at);
			const size_t slash = arg.find_last_of("\\/");
			std::string name = arg.substr(slash == std::string::npos ? 0 : slash + 1);
			for (char& c : name) c = (char)std::tolower((unsigned char)c);
			if (name == "geometrydash.exe")
			{
				exe = arg;
				break;
			}
			at = end + 1;
		}
		if (exe.empty()) continue;
		std::error_code e2;
		const fs::path cwd = fs::read_symlink(entry.path() / "cwd", e2);
		if (!e2 && isInstall(toUtf8(cwd))) return toUtf8(cwd);
		if (exe.size() < 3 || exe[1] != ':') continue;
		std::string rest = exe.substr(2);
		for (char& c : rest)
			if (c == '\\') c = '/';
		const fs::path folder = fs::path(rest).parent_path();
		if (std::tolower((unsigned char)exe[0]) == 'z' && isInstall(folder.string())) return folder.string();
		// another drive: <prefix>/dosdevices/<drive>: (WINEPREFIX, or Proton's STEAM_COMPAT_DATA_PATH/pfx)
		std::ifstream envIn(entry.path() / "environ", std::ios::binary);
		std::string env((std::istreambuf_iterator<char>(envIn)), std::istreambuf_iterator<char>());
		auto var = [&](const std::string& key) {
			const std::string k = key + "=";
			for (size_t at = 0; at < env.size();)
			{
				size_t end = env.find('\0', at);
				if (end == std::string::npos) end = env.size();
				if (env.compare(at, k.size(), k) == 0) return env.substr(at + k.size(), end - at - k.size());
				at = end + 1;
			}
			return std::string();
		};
		std::string prefix = var("WINEPREFIX");
		if (prefix.empty() && !var("STEAM_COMPAT_DATA_PATH").empty()) prefix = var("STEAM_COMPAT_DATA_PATH") + "/pfx";
		if (prefix.empty())
			if (const char* home = std::getenv("HOME")) prefix = std::string(home) + "/.wine";
		const std::string drive(1, (char)std::tolower((unsigned char)exe[0]));
		const fs::path mapped = fs::path(prefix) / "dosdevices" / (drive + ":") / fs::path(rest).relative_path().parent_path();
		if (isInstall(mapped.string())) return mapped.string();
	}
	return {};
#endif
}

#else

bool GDInstall::isInstall(const std::string&) { return false; }
std::string GDInstall::normalize(const std::string&) { return {}; }
std::string GDInstall::find() { return {}; }
std::string GDInstall::pickFolder() { return {}; }
std::string GDInstall::protonSaveFolder() { return {}; }
std::string GDInstall::runningFolder() { return {}; }

#endif

#ifdef __ANDROID__

#include "axmol/platform/android/FileUtils-android.h"
#include "axmol/platform/android/jni/JniHelper.h"

namespace
{
const char* const kJava = "org/axmol/cpp/GDAssets";
}

bool GDInstall::attachInstalledApp()
{
	ax::JniMethodInfo method;
	if (!ax::JniHelper::getStaticMethodInfo(method, kJava, "installed", "()Landroid/content/res/AssetManager;")) return false;
	jobject assets = method.env->CallStaticObjectMethod(method.classID, method.methodID);
	if (method.env->ExceptionCheck()) method.env->ExceptionClear();
	if (!assets) return false;
	ax::FileUtilsAndroid::setExtraAssetManagerFromJava(assets);
	method.env->DeleteLocalRef(assets);
	return ax::FileUtilsAndroid::getExtraAssetManager() != nullptr;
}

std::string GDInstall::copiedAssets()
{
	return ax::JniHelper::callStaticStringMethod(kJava, "copied");
}

void GDInstall::pickApk()
{
	ax::JniHelper::callStaticVoidMethod(kJava, "pick");
}

GDInstall::Copy GDInstall::copyState()
{
	return static_cast<Copy>(ax::JniHelper::callStaticIntMethod(kJava, "state"));
}

int GDInstall::copiedFiles()
{
	return ax::JniHelper::callStaticIntMethod(kJava, "files");
}

#endif
