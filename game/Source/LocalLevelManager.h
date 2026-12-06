#pragma once
// GD's LocalLevelManager on OpenDash's data (LevelTools.cpp): main level strings from GD's Resources/levels/<id>.txt, else Custom/mainLevels.json; created (editor) levels in
// <writable>/CCLocalLevels.dat in GD's format (LLM_01 / LLM_02 / LLM_03) - OpenDash's folder only, never GD's file.
#include <functional>
#include <memory>
#include <string>
#include <vector>

class GJGameLevel;
namespace GameToolbox { struct GDNode; }

class LocalLevelManager
{
public:
	static LocalLevelManager* sharedState();
	// LocalLevelManager::getMainLevelString: gzip+base64 level string of main level levelID ("" if none). JSON entries keep it minus
	// GD's common gzip header "H4sIAAAAAAAAA" (one already starting with "H4sI" is complete: Dash, 22 - its header ends in C)
	std::string getMainLevelString(int levelID);

	// +0x170 m_localLevels (LLM_01): the created levels, newest first (createNewLevel inserts at 0). Loaded on first use.
	std::vector<GJGameLevel*>& localLevels();
	// +0x178 m_localLists (LLM_03), the newest first
	std::vector<std::shared_ptr<struct GJLevelList>>& localLists();
	// LocalLevelManager::getAllLevelsInDict (2.2091 0x46b180): the local levels by name (createNewLevel's "Unnamed %i")
	GJGameLevel* levelNamed(const std::string& name);
	// LocalLevelManager::updateLevelOrder (0x46b690): m_levelIndex (k83) = position counted from the end
	void updateLevelOrder();
	// GManager::save -> encodeDataTo (0x46b790): LLM_01 levels, LLM_02 = 51, LLM_03 the level lists (kept as loaded),
	// saveRootSubDictToCompressedFile (gzip level 1 + XOR 11) through GameToolbox::writeSaveFile (atomic, .bak)
	bool save();
	// remove a local level (GameLevelManager::deleteLevel, levelType 2: removeObject from m_localLevels)
	void removeLevel(GJGameLevel* level);
	// OpenDash's one-way import: the levels of real GD's %LOCALAPPDATA%/GeometryDash/CCLocalLevels.dat (read only,
	// never written) that are not here yet (k126 key / name + string) are appended; returns how many. Windows only.
	int importFromGD();
	// importLevels 0x46ecf0: the .gdlvl files picked in the dialog become local levels in `folder`, the newest first; the
	// count, -1 when the dialog was cancelled, given to done on the main thread (after the call returns, except on Windows)
	void importLevels(int folder, std::function<void(int)> done);
	// the loop of importLevels and of AutoBackupPopup's restore 0xcb880
	int importLevelFiles(const std::vector<std::string>& files, int folder);

private:
	void load();
	bool _loaded = false;
	std::vector<GJGameLevel*> _localLevels;
	std::vector<GJGameLevel*> _removed;   // deleted levels stay alive (screens may still point at them)
	std::vector<std::shared_ptr<struct GJLevelList>> _localLists;

};
