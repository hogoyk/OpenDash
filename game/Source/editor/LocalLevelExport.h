// LocalLevelManager's .gdlvl export (2.2091 0x46e780) and the native file dialogs it uses (0x74d10 save, 0x75450 folder)
#pragma once
#include <string>
#include <vector>

class GJGameLevel;

// the count written, 0 on failure, -1 if the dialog was cancelled
int exportLevels(const std::vector<GJGameLevel*>& levels);
// FUN_14046e340: the level's name as a safe file name, + ".gdlvl"
std::string safeLevelFileName(const std::string& name);
// FUN_140075450: a folder picker; false when cancelled or the platform has none
bool pickFolder(const char* title, std::string& out);
// FUN_140074e80: the files picked (GetOpenFileNameA, flags 0x81208 multi-select, buffer 0x10000); false when cancelled
bool pickOpenFiles(const char* title, const char* filter, const char* ext, std::vector<std::string>& out);
// FUN_140074d10
bool pickSaveFile(const char* title, const char* filter, const char* ext, std::string& inOut);
