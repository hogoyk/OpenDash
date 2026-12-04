// LocalLevelManager's .gdlvl export (2.2091 0x46e780): see LocalLevelExport.h
#include "LocalLevelExport.h"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "GJGameLevel.h"
#include "GameToolbox/gdsave.h"
#include "fmt/format.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#pragma comment(lib, "comdlg32.lib")
#endif

// FUN_14046e340: "level" when empty; \ and the characters of mask 0xd400840400000000 (" * / : < > ?) and | become _; the upper
// case form's trailing spaces are checked against the reserved DOS names (CON PRN AUX NUL COMn LPTn): those get "_" in front
std::string safeLevelFileName(const std::string& name)
{
	std::string s = name.empty() ? "level" : name;
	for (char& ch : s)
	{
		const unsigned char c = (unsigned char)ch;
		if (c == 0x5c || c == 0x7c || (c < 0x40 && ((0xd400840400000000ULL >> c) & 1))) ch = '_';
	}
	std::string up = s;
	for (char& c : up) c = (char)std::toupper((unsigned char)c);
	while (!up.empty() && up.back() == ' ') up.pop_back();
	const bool reserved = up == "CON" || up == "PRN" || up == "AUX" || up == "NUL" ||
		(up.size() == 4 && (up.compare(0, 3, "COM") == 0 || up.compare(0, 3, "LPT") == 0) && std::isdigit((unsigned char)up[3]));
	if (reserved) s.insert(0, "_");
	return s + ".gdlvl";
}

bool pickSaveFile(const char* title, const char* filter, const char* ext, std::string& inOut)
{
#ifdef _WIN32
	char path[MAX_PATH]{};
	strncpy_s(path, inOut.c_str(), _TRUNCATE);
	std::string f = filter;
	f.push_back('\0');
	f += fmt::format("*.{}", ext);
	f.push_back('\0');
	OPENFILENAMEA ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.lpstrFilter = f.c_str();
	ofn.lpstrFile = path;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrTitle = title;
	ofn.lpstrDefExt = ext;
	ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
	if (!GetSaveFileNameA(&ofn)) return false;
	inOut = path;
	return true;
#else
	return false;
#endif
}

bool pickOpenFiles(const char* title, const char* filter, const char* ext, std::vector<std::string>& out)
{
#ifdef _WIN32
	std::string buf(0x10000, '\0');
	std::string f = filter;
	f.push_back('\0');
	f += fmt::format("*.{}", ext);
	f.push_back('\0');
	OPENFILENAMEA ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.lpstrFilter = f.c_str();
	ofn.lpstrFile = buf.data();
	ofn.nMaxFile = 0x10000;
	ofn.lpstrTitle = title;
	ofn.Flags = 0x81208;
	if (!GetOpenFileNameA(&ofn)) return false;
	// one file: the path. Several: the folder, then each name, separated by NUL
	const char* p = buf.c_str();
	const std::string first = p;
	p += first.size() + 1;
	if (!*p)
	{
		out.push_back(first);
		return true;
	}
	for (; *p; p += std::strlen(p) + 1) out.push_back(first + "\\" + p);
	return true;
#else
	return false;
#endif
}

bool pickFolder(const char* title, std::string& out)
{
#ifdef _WIN32
	char path[MAX_PATH]{};
	BROWSEINFOA bi{};
	bi.lpszTitle = title;
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	PIDLIST_ABSOLUTE id = SHBrowseForFolderA(&bi);
	if (!id) return false;
	const bool ok = SHGetPathFromIDListA(id, path) != 0;
	CoTaskMemFree(id);
	if (ok) out = path;
	return ok;
#else
	return false;
#endif
}

int exportLevels(const std::vector<GJGameLevel*>& levels)
{
	// the 88 keys of 0x8fe090 removed from each level's dict
	static const char* const kStrip[] = {"k1", "k5", "k6", "k60", "k15", "k16", "k98", "k99", "k41", "k42", "k47", "k67", "k14", "k65", "k61",
		"k62", "k63", "k9", "k10", "k11", "k22", "k24", "k27", "k75", "k7", "k26", "k25", "k76", "k74", "k77", "k78", "k82", "k84", "k83", "k18",
		"k154", "k36", "k85", "k86", "k87", "k88", "k89", "k19", "k71", "k90", "k20", "k68", "k107", "k115", "k117", "k121", "k119", "k108",
		"k116", "k118", "k122", "k120", "k111", "k123", "k124", "k128", "k130", "k132", "k131", "k129", "k109", "k110", "k133", "k134", "k135",
		"k136", "k137", "k138", "k139", "k142", "k143", "k145", "k146", "k140", "k141", "k151", "k152", "k69", "k93", "k73", "k112", "k126",
		"k127"};
	if (levels.empty()) return 0;
	const bool single = levels.size() == 1;
	std::string file, folder;
	if (single)
	{
		file = safeLevelFileName(levels[0]->_levelName);
		if (!pickSaveFile("Export Level", "GD Level Files (*.gdlvl)", "gdlvl", file)) return -1;
	}
	else if (!pickFolder("Select Export Folder", folder))
		return -1;
	int written = 0;
	for (size_t i = 0; i < levels.size(); i++)
	{
		GameToolbox::DSWriter w;
		levels[i]->encodeWithCoder(w);
		for (const char* key : kStrip) w.removeKey(key);
		std::string out;
		if (!GameToolbox::gdCompress(w.saveRootSubDictToString(), out)) continue;
		std::string path = file;
		if (!single)
		{
			const std::string name = levels[i]->_levelName.empty() ? fmt::format("level_{}", i) : levels[i]->_levelName;
			const std::string base = folder + "/" + safeLevelFileName(name);
			path = base;
			for (int n = 2;; n++)
			{
				FILE* f = fopen(path.c_str(), "r");
				if (!f) break;
				fclose(f);
				path = fmt::format("{}_{}.gdlvl", base, n);
			}
		}
		if (FILE* f = fopen(path.c_str(), "wb"))
		{
			fwrite(out.data(), 1, out.size(), f);
			fclose(f);
			written++;
		}
	}
	return written;
}
