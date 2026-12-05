#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "axmol/math/Vec2.h"

#include "GameToolbox/enums.h"

class GJGameLevel;
class PlayLayer;
class LevelEditorLayer;
class BaseGameLayer;
class LevelSelectLayer;
class MenuLayer;

// GD VolumeChangeDelegate: told when the music / SFX volume changed outside its own sliders (PauseLayer, OptionsLayer)
class VolumeChangeDelegate
{
public:
	virtual ~VolumeChangeDelegate() = default;
	virtual void volumeChanged() {}
};

class GameManager
{
public:
	// GD's GameManager m_playLayer / m_levelEditorLayer / ...: the live layers, set on init and cleared when they leave
	// (OpenDash's editor is a PlayLayer: PlayLayer::setInstance fills m_levelEditorLayer for it)
	PlayLayer* m_playLayer = nullptr;
	LevelEditorLayer* m_levelEditorLayer = nullptr;
	BaseGameLayer* m_gameLayer = nullptr;
	LevelSelectLayer* m_levelSelectLayer = nullptr;
	MenuLayer* m_menuLayer = nullptr;
	// GameManager +0x2ba: set by LevelEditorLayer::init, copied into GameObject::_editorObject (no glow, no audio scale
	// boost, no ring power-on circle)
	bool m_editorEnabled = false;
	VolumeChangeDelegate* _volumeDelegate = nullptr;   // GameManager +0x3d8 (2.2091 PC; PauseLayer::customSetup sets it)
	bool _mediumQuality = false;
	bool _openedGarage = false, _openedCreator = false, _openedPracticeMode = false;   // first-open flags (menu hints)
	// GD m_playerGlow ("playerGlow", GameManager+656): the icon-kit glow toggle, OFF by default.
	bool _playerGlow = false;
	// FMODAudioEngine m_musicVolume / m_sfxVolume, 0..1, multiplying OpenDash's per-sound base gains
	float _bgVolume = 1.f;
	float _sfxVolume = 1.f;
	float _editorSfxVolume = 1.f;   // CursorManager +0x108 (the Editor SFX slider)
	// GameManager m_showProgressBar (+668, "showProgressBar"); OpenDash default ON (GD's firstLoad: OFF)
	bool _showProgressBar = true;
	// GameManager +669 m_performanceMode: SupportLayer's Low Detail toggle; +678: the "Low Detail Mode" alert was shown
	bool _performanceMode = false;
	// GameManager +670 (PlayLayer::init, IDA :106909): the level's LDM AND "Enable Extra LDM" (gv 0136), else the global
	// Low Detail (+669). GameObject::addGlow adds no glow while it is set.
	bool _lowDetailEffective = false;
	bool _showedLowDetailDialog = false;
	// FMODAudioEngine +420 m_musicOffset: "Music Offset (MS)" (stored only, not applied yet)
	int _musicOffset = 0;
	// GameManager +0x474: "Scroll Sensitivity" (GD range 0.5..3.0); OpenDash's own save key
	float _scrollSensitivity = 1.f;
	// GameManager +0x408 "texQuality" (0 Auto, 1 Low, 2 Medium, 3 High), +0x404 the windowed resolution key
	// (-1 = none), +0x470 m_customFPSTarget
	int _texQuality = 0;
	int _resolutionKey = -1;
	float _customFPS = 60.f;
	// GameManager +0x168 m_mainFramesForAnimation: every animated object id's frame base (-142 / -1329 = the coins'
	// collected-before frames); filled on first use (GameObject.cpp)
	std::unordered_map<int, std::string> _mainFramesForAnimation;
	const std::string* mainFramesForAnimation(int key);

	// the icon kit's selection per type (0 = never chosen; readers take max(1, id))
	int _selectedCube = 0, _selectedShip = 0, _selectedBall = 0, _selectedUfo = 0, _selectedWave = 0;
	int _selectedRobot = 0, _selectedSpider = 0, _selectedSpecial = 0, _selectedDeathEffect = 0;
	// GD m_playerColor / m_playerColor2 / m_playerGlowColor (colorForIdx indices; defaults 0 / 3, glow -1 = automatic)
	// and the 2.2 swing / jetpack selections (default 1).
	int _playerColor = 0;
	int _playerColor2 = 3;
	int _playerGlowColor = -1;
	int _selectedSwing = 1;
	int _selectedJetpack = 1;
	int _localMode = 0x62;   // +0x510: My Levels (0x62) or My Lists (0x66), LevelBrowserLayer::onLocalMode 0x3e8220
	IconType _mainSelectedMode = kIconTypeCube;   // the icon kit tab shown first
	std::string _filepath;   // GameManager.opendash in the writable folder

private:
	bool init();
	void load();
	void storeMembers();     // the members into the save maps (save() runs it)
	void restoreMembers();   // the save maps into the members, with the one-time migrations of older saves

public:
	static GameManager* getInstance();
	
	// raw save entries by key (bool, int or string); a missing key reads as false / 0 / ""
	template<typename T>
	T get(const std::string& key);

	template<typename T>
	void set(const std::string& key, const T& val);
	// the keys of the true bools that start with prefix, prefix cut off, in key order (GD dictionaries kept as
	// "<dict>_<key>" bools)
	std::vector<std::string> trueBoolKeysWithPrefix(const std::string& prefix);
	
	void save();
	bool isMedium();
	bool isHigh();
	// false when the install has no -uhd textures: High then uses -hd
	static void setUhdAvailable(bool available);
	bool isLow();
	float contentScaleForQuality();   // Low 1 (SD), Medium 2 (-hd), High/Auto 4 (-uhd)
	// GameManager::resolutionForKey (gd-ida-decomp.cpp:113224): keys 1-27, else the display size
	ax::Size resolutionForKey(int key);
	void updateCustomFPS();           // GameManager::updateCustomFPS (PC 0x18ac40)
	// GameManager::reloadAll (PC 2.2081 0x18a410): an empty scene, then frame by frame the caches go, the window takes the
	// new mode and LoadingLayer loads everything again. (`fix` / `unused`: GD's extra arguments)
	void reloadAll(bool switchingModes, bool toFullscreen, bool borderless, bool fix, bool unused);
	bool _reloading = false;   // +0x194 m_reloading
	// GameManager::activeIconForType (0x27cea0) and the matching setter: the id chosen in the icon kit for a type
	int getSelectedIcon(IconType type);
	void setSelectedIcon(IconType type, int id);
	// GameManager::loadIcon (:119365): the icon's sheet is added to the frame cache on first use and kept (no unloadIcon
	// refcounting); a purged frame cache is detected by probing the first frame.
	void loadIcon(int id, int iconType);
	// GameManager::countForType (PC 2.2081 0x181c00): the highest icon id of each type
	static int countForType(int iconType);

	// GD game variables ("0026" = auto-retry, ...) keyed by their 4-digit id; unset = gameVariableDefault (firstLoad)
	bool getGameVariable(const char* key);
	void setGameVariable(const char* key, bool value);
	bool toggleGameVariable(const char* key);   // returns the new value
	// GameManager::get/setIntGameVariable: int game variables under the same "gv_" key as the booleans; unset = 0
	int getIntGameVariable(const char* key);
	void setIntGameVariable(const char* key, int value);

	// GameManager::playMenuMusic (:113958): gv 0122 stops the music, else plays getMenuMusicFile unless already playing
	void playMenuMusic();
	// 0x276a30: play `file` looped unless it already plays (GD's 1 s fade-in not ported)
	void fadeInMusic(const std::string& file);
	// GameManager m_sceneEnum (+0x2bc): where returnToLastScene goes when a level is left
	int _sceneEnum = 0;
	// GameManager::returnToLastScene (2.2081 0x189fb0, PlayLayer::onQuit's last call)
	void returnToLastScene(GJGameLevel* level);
	std::string getMenuMusicFile();
	void restartMenuMusic();   // (the menu song changed: SongInfoLayer::onMenuMusic)
	int _menuMusicID = -1;
	std::string _menuMusicFile;
	// +0x474 customMenuSongID (save key customMenuSongID in GD): SongInfoLayer's Menu toggle, 0 = menuLoop.mp3
	int _menuSongID = 0;
	// +0x478 customPracticeSongID: the custom practice song (SongInfoLayer::onPracticeMusic), 0 = StayInsideMe (togglePracticeMode)
	int _practiceSongID = 0;
	// +0x658 m_practicePos / +0x660 m_practiceOpacity: the practice buttons' place and opacity; (0, 0) = default place
	float _practicePosX = 0.f, _practicePosY = 0.f, _practiceOpacity = 1.f;

	// the editor's custom objects: GD's +0x1d0 CCDictionary, saved as "customObjectDict", key "%i" (-1, -2, ...) -> the
	// objects' copy string
	void addNewCustomObject(const std::string& str);   // 0x27ef00: key = min(0, lowest key) - 1
	std::string stringForCustomObject(int key);         // 0x27f090 ("" when absent)
	void removeCustomObject(int key);                    // (the dictionary's removeObjectForKey, EditorUI 0x1f5fa0)
	int reorderKey(int key, bool up);                    // 0x27f1f0: swaps with the previous (up) / next key, returns the new key
	void switchCustomObjects(int key1, int key2);        // 0x27f2f0
	std::vector<int> customObjectKeys();                 // allKeys sorted by intValue (qsort 0x2760b0, ascending)

};
