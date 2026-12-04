#pragma once
// Crash-safe save files (OpenDash's own; never GD's): writeSaveFile writes <path>.tmp, keeps the old file as
// <path>.bak and renames over it; readSaveFile falls back to the .bak and keeps a rejected file as <path>.corrupt.
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <system_error>
#include "scenetime.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace GameToolbox
{
	namespace savefile_detail
	{
		inline std::filesystem::path u8(const std::string& s)
		{
			return std::filesystem::u8path(s);   // UTF-8 paths (axmol's writable path) on every platform
		}
		inline bool readAll(const std::filesystem::path& p, std::string& out)
		{
			std::ifstream f(p, std::ios::binary);
			if (!f) return false;
			out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
			return true;
		}
	}

	inline bool writeSaveFile(const std::string& path, const std::string& data)
	{
		namespace fs = std::filesystem;
		using namespace savefile_detail;
		std::error_code ec;
		const fs::path p = u8(path), tmp = u8(path + ".tmp"), bak = u8(path + ".bak");
		{
			scenetime::Scope _st("  write tmp " + path);
			std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
			if (!f) return false;
			f.write(data.data(), static_cast<std::streamsize>(data.size()));
			f.flush();
			if (!f) { f.close(); fs::remove(tmp, ec); return false; }
		}
		if (fs::file_size(tmp, ec) != data.size() || ec) { fs::remove(tmp, ec); return false; }
		if (fs::exists(p, ec) && fs::file_size(p, ec) > 0)
		{ scenetime::Scope _st("  copy to .bak"); fs::copy_file(p, bak, fs::copy_options::overwrite_existing, ec); }
		ec.clear();
		{ scenetime::Scope _st("  rename"); fs::rename(tmp, p, ec); }
		if (ec) { std::error_code e2; fs::remove(tmp, e2); return false; }
#ifdef __EMSCRIPTEN__
		// the web build: persist the save folder (IndexedDB) now - one sync at a time (shell_opendash.html Module.odSyncfs)
		EM_ASM({ if (Module.odSyncfs) Module.odSyncfs(); else FS.syncfs(false, function() {}); });
#endif
		return true;
	}

	inline std::string readSaveFile(const std::string& path, const std::function<bool(const std::string&)>& valid)
	{
		namespace fs = std::filesystem;
		using namespace savefile_detail;
		std::error_code ec;
		const fs::path p = u8(path), bak = u8(path + ".bak"), bad = u8(path + ".corrupt");
		std::string main, backup;
		const bool hasMain = fs::exists(p, ec) && readAll(p, main);
		if (hasMain && valid(main)) return main;
		const bool hasBak = fs::exists(bak, ec) && readAll(bak, backup) && valid(backup);
		if (hasMain)   // damaged: keep it for manual recovery, never let a later save overwrite it silently
			fs::copy_file(p, bad, fs::copy_options::overwrite_existing, ec);
		if (hasBak)
		{
			fs::copy_file(bak, p, fs::copy_options::overwrite_existing, ec);
			return backup;
		}
		return "";
	}
}
