#include "GameToolbox/enums.h"
#include "ODEnv.h"
#include "EditLevelLayer.h"
#include "GameManager.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "GameToolbox/savefile.h"
#include "external/hps/hps.h"
#include "ResourcesLoadingLayer.h"
#include "LoadingLayer.h"
#include "MenuLayer.h"
#include "LevelSelectLayer.h"
#include "LevelAreaInnerLayer.h"
#include "SecretLayer2.h"
#include "AltDirector.h"
#include "GJGameLevel.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Transition.h"
#include "axmol/scene/Scene.h"
#include "AppDelegate.h"
#include "GameToolbox/log.h"
#include <axmol/platform/FileUtils.h>
#include <axmol/base/Director.h>
#include "axmol/platform/RenderView.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/audio.h"
#include "GJKeybindManager.h"
#include "MusicDownloadManager.h"
#include <fmt/format.h>


namespace {

// The save file is hps's encoding of this struct: the int, bool and string maps, in that order. Kept in this
// translation unit so the header does not pull hps in.
struct SaveData
{
	std::map<std::string, int> ints;
	std::map<std::string, bool> bools;
	std::map<std::string, std::string> strings;

	template <class Out>
	void serialize(Out& out) const { out << ints << bools << strings; }

	template <class In>
	void parse(In& in) { in >> ints >> bools >> strings; }
};

SaveData g_save;

template <class Map, class V>
V valueOr(const Map& m, const std::string& key, V fallback)
{
	const auto it = m.find(key);
	return it == m.end() ? fallback : it->second;
}

// members written to / read from the save under their own name
struct BoolSlot { const char* key; bool GameManager::* field; };
struct IntSlot { const char* key; int GameManager::* field; bool optional; };   // optional: absent in old saves, keep the default

const BoolSlot kBoolSlots[] = {
	{"_openedGarage", &GameManager::_openedGarage},
	{"_openedCreator", &GameManager::_openedCreator},
	{"_openedPracticeMode", &GameManager::_openedPracticeMode},
	{"_mediumQuality", &GameManager::_mediumQuality},
	{"_playerGlow", &GameManager::_playerGlow},
	{"_showProgressBar", &GameManager::_showProgressBar},
	{"_performanceMode", &GameManager::_performanceMode},
	{"_showedLowDetailDialog", &GameManager::_showedLowDetailDialog},
};

const IntSlot kIntSlots[] = {
	{"_selectedCube", &GameManager::_selectedCube, false},
	{"_selectedShip", &GameManager::_selectedShip, false},
	{"_selectedBall", &GameManager::_selectedBall, false},
	{"_selectedUfo", &GameManager::_selectedUfo, false},
	{"_selectedWave", &GameManager::_selectedWave, false},
	{"_selectedRobot", &GameManager::_selectedRobot, false},
	{"_selectedSpider", &GameManager::_selectedSpider, false},
	{"_selectedSpecial", &GameManager::_selectedSpecial, false},
	{"_selectedDeathEffect", &GameManager::_selectedDeathEffect, false},
	{"_playerColor", &GameManager::_playerColor, true},
	{"_playerColor2", &GameManager::_playerColor2, true},
	{"_playerGlowColor", &GameManager::_playerGlowColor, true},
	{"_selectedSwing", &GameManager::_selectedSwing, true},
	{"_selectedJetpack", &GameManager::_selectedJetpack, true},
};

// float members are stored as decimal strings (keys as written by earlier versions)
struct FloatSlot { const char* key; float GameManager::* field; };
const FloatSlot kFloatSlots[] = {
	{"practicePosX", &GameManager::_practicePosX},
	{"practicePosY", &GameManager::_practicePosY},
	{"practiceOpacity", &GameManager::_practiceOpacity},
	{"_scrollSensitivity", &GameManager::_scrollSensitivity},
	{"_customFPS", &GameManager::_customFPS},
	{"_bgVolume", &GameManager::_bgVolume},
	{"_sfxVolume", &GameManager::_sfxVolume},
};

// int members stored only when present in the file
struct OptionalIntSlot { const char* key; int GameManager::* field; };
const OptionalIntSlot kOptionalIntSlots[] = {
	{"_practiceSongID", &GameManager::_practiceSongID},
	{"_menuSongID", &GameManager::_menuSongID},
	{"_resolutionKey", &GameManager::_resolutionKey},
	{"_musicOffset", &GameManager::_musicOffset},
};

}   // namespace

// GameManager::sharedState (2.2091 0x2762c0)
GameManager* GameManager::getInstance()
{
	static GameManager* s_shared = nullptr;
	if (!s_shared)
	{
		s_shared = new GameManager();
		s_shared->init();
	}
	return s_shared;
}

// GameManager::init (2.2091 0x276310): the save file is found, then read
bool GameManager::init()
{
	auto files = ax::FileUtils::getInstance();
	// OPENDASH_WRITABLE=<dir> runs on a COPY of the save folder (set here: the GameManager touches the saves first)
	if (const char* w = odGetenv("OPENDASH_WRITABLE"))
		files->setWritablePath(std::string(w) + "/");
	_filepath = files->getWritablePath() + "GameManager.opendash";
	// a save written under the file's earlier name
	const std::string oldPath = files->getWritablePath() + "GameManager.opengd";
	if (!files->isFileExist(_filepath) && files->isFileExist(oldPath))
		files->renameFile(oldPath, _filepath);

	if (files->isFileExist(_filepath))
		load();
	return true;
}

void GameManager::load()
{
	// a damaged file falls back to the .bak and is kept as .corrupt, never parsed blindly or overwritten
	const std::string raw = GameToolbox::readSaveFile(_filepath, [](const std::string& s) {
		if (s.empty()) return false;
		try { (void)hps::from_string<SaveData>(s); return true; } catch (...) { return false; }
	});
	if (raw.empty())
	{
		GameToolbox::log("gamemanager load: no valid save, starting fresh (damaged file kept as .corrupt)");
		return;
	}
	g_save = hps::from_string<SaveData>(raw);
	restoreMembers();
}

void GameManager::save()
{
	storeMembers();
	if (!GameToolbox::writeSaveFile(_filepath, hps::to_string(g_save)))
		GameToolbox::log("gamemanager save FAILED - the previous save is untouched");
}

template<>
bool GameManager::get<bool>(const std::string& key) { return valueOr(g_save.bools, key, false); }

template<>
int GameManager::get<int>(const std::string& key) { return valueOr(g_save.ints, key, 0); }

template<>
std::string GameManager::get<std::string>(const std::string& key) { return valueOr(g_save.strings, key, std::string()); }

template<>
void GameManager::set<bool>(const std::string& key, const bool& val) { g_save.bools[key] = val; }

template<>
void GameManager::set<int>(const std::string& key, const int& val) { g_save.ints[key] = val; }

template<>
void GameManager::set<std::string>(const std::string& key, const std::string& val) { g_save.strings[key] = val; }

std::vector<std::string> GameManager::trueBoolKeysWithPrefix(const std::string& prefix)
{
	std::vector<std::string> out;
	// the map is ordered: every key with this prefix follows lower_bound(prefix) directly
	for (auto it = g_save.bools.lower_bound(prefix); it != g_save.bools.end() && it->first.rfind(prefix, 0) == 0; ++it)
		if (it->second)
			out.push_back(it->first.substr(prefix.size()));
	return out;
}

// the custom objects (GD's "customObjectDict"), kept as "customObjectDict_<key>" strings
static const std::string kCustomObjectPrefix = "customObjectDict_";

std::vector<int> GameManager::customObjectKeys()
{
	std::vector<int> keys;
	for (auto it = g_save.strings.lower_bound(kCustomObjectPrefix); it != g_save.strings.end() && it->first.rfind(kCustomObjectPrefix, 0) == 0; ++it)
		keys.push_back(std::atoi(it->first.c_str() + kCustomObjectPrefix.size()));
	std::sort(keys.begin(), keys.end());
	return keys;
}

void GameManager::addNewCustomObject(const std::string& str)
{
	int low = 0;
	for (int k : customObjectKeys())
		if (k < low) low = k;
	g_save.strings[kCustomObjectPrefix + std::to_string(low - 1)] = str;
}

std::string GameManager::stringForCustomObject(int key) { return valueOr(g_save.strings, kCustomObjectPrefix + std::to_string(key), std::string()); }

void GameManager::removeCustomObject(int key) { g_save.strings.erase(kCustomObjectPrefix + std::to_string(key)); }

void GameManager::switchCustomObjects(int key1, int key2)
{
	const std::string a = stringForCustomObject(key1), b = stringForCustomObject(key2);
	g_save.strings[kCustomObjectPrefix + std::to_string(key1)] = b;
	g_save.strings[kCustomObjectPrefix + std::to_string(key2)] = a;
}

int GameManager::reorderKey(int key, bool up)
{
	const std::vector<int> keys = customObjectKeys();
	int other = 0;
	size_t i = 0;
	for (; i < keys.size(); i++)
	{
		if (keys[i] == key) break;
		other = keys[i];
	}
	if (i == keys.size()) return key;
	if (!up)
	{
		if (i + 1 >= keys.size()) return key;
		other = keys[i + 1];
	}
	if (other == 0) return key;
	switchCustomObjects(key, other);
	return other;
}

void GameManager::storeMembers()
{
	for (const auto& s : kBoolSlots) g_save.bools[s.key] = this->*s.field;
	for (const auto& s : kIntSlots) g_save.ints[s.key] = this->*s.field;
	for (const auto& s : kOptionalIntSlots) g_save.ints[s.key] = this->*s.field;
	for (const auto& s : kFloatSlots) g_save.strings[s.key] = std::to_string(this->*s.field);
	g_save.ints["_mainSelectedMode"] = static_cast<int>(_mainSelectedMode);
	g_save.ints["_texQuality"] = _texQuality;
	g_save.bools["_hudDefaultsOn"] = true;   // see restoreMembers
	g_save.bools["_gvDefaults2091"] = true;  // see restoreMembers
	g_save.strings["GJKB_Binds"] = GJKeybindManager::sharedState()->serialize();   // GJKeybindManager::serialize
}

void GameManager::restoreMembers()
{
	for (const auto& s : kBoolSlots) this->*s.field = valueOr(g_save.bools, s.key, false);
	for (const auto& s : kIntSlots)
		if (!s.optional || g_save.ints.count(s.key)) this->*s.field = valueOr(g_save.ints, s.key, 0);
	for (const auto& s : kOptionalIntSlots)
		if (g_save.ints.count(s.key)) this->*s.field = g_save.ints[s.key];
	for (const auto& s : kFloatSlots)
	{
		const std::string& text = valueOr(g_save.strings, s.key, std::string());
		if (!text.empty()) this->*s.field = std::stof(text);
	}
	_mainSelectedMode = static_cast<IconType>(get<int>("_mainSelectedMode"));
	// texture quality: older saves only had the medium/high switch
	_texQuality = g_save.ints.count("_texQuality") ? g_save.ints["_texQuality"] : (_mediumQuality ? 2 : 0);
	if (_scrollSensitivity <= 0.f) _scrollSensitivity = 1.f;   // GameManager load (2.209 0x28104f): <= 0 -> 1.0
	// once: turn the progress bar and percentage on
	if (!g_save.bools.count("_hudDefaultsOn"))
	{
		_showProgressBar = true;
		g_save.bools.erase("gv_0040");
		g_save.bools["_hudDefaultsOn"] = true;
	}
	// once: drop old saves' View bar toggles (wrong default) and move Buttons Per Row / Button Rows to their gv_ keys
	if (!g_save.bools.count("_gvDefaults2091"))
	{
		for (const char* k : {"gv_0036", "gv_0121", "gv_0158"}) g_save.bools.erase(k);
		for (const char* k : {"0049", "0050"})
		{
			const auto old = g_save.ints.find(k);
			if (old == g_save.ints.end()) continue;
			if (old->second != 0) g_save.ints[std::string("gv_") + k] = old->second;
			g_save.ints.erase(old);
		}
		g_save.bools["_gvDefaults2091"] = true;
	}
	// absent = never customised: the GD defaults stay (a saved empty string = every bind removed)
	if (g_save.strings.count("GJKB_Binds"))
		GJKeybindManager::sharedState()->deserialize(g_save.strings["GJKB_Binds"]);
}

// GameManager::firstLoad (2.2091 0x284d80) game variables that start ON (checked by tools/gv_defaults_check.py)
static bool gameVariableDefault(const std::string& key)
{
	// OpenDash also turns on "0023" (smooth fix), "0025" (windowed), "0040" (Show Percentage), "9004" (Clicky Cursor);
	// it leaves off "0018", "0030", "0200", "0202", which firstLoad sets.
	static const char* kOn[] = {"0001", "0002", "0013", "0023", "0025", "0026", "0027", "0036", "0037", "0038", "0040", "0043", "0044",
								"0046", "0117", "0118", "0121", "0158", "0184", "9004"};
	for (const char* k : kOn)
		if (key == k) return true;
	return false;
}

bool GameManager::getGameVariable(const char* key)
{
	const std::string k = std::string("gv_") + key;
	const auto it = g_save.bools.find(k);
	return it != g_save.bools.end() ? it->second : gameVariableDefault(key);
}

void GameManager::setGameVariable(const char* key, bool value)
{
	g_save.bools[std::string("gv_") + key] = value;
}

int GameManager::getIntGameVariable(const char* key)
{
	const std::string k = std::string("gv_") + key;
	// firstLoad 0x285593 / 0x28567b: "0050" 2, "0049" 6
	if (!g_save.ints.count(k))
	{
		if (!std::strcmp(key, "0049")) return 6;
		if (!std::strcmp(key, "0050")) return 2;
	}
	return get<int>(k);
}

void GameManager::setIntGameVariable(const char* key, int value)
{
	set<int>(std::string("gv_") + key, value);
}

bool GameManager::toggleGameVariable(const char* key)
{
	const bool v = !getGameVariable(key);
	setGameVariable(key, v);
	return v;
}

#ifdef __EMSCRIPTEN__
// the web build downloads ONE texture pack (shell_opendash.html Module.odQuality): the quality IS what was loaded
static int webQuality()
{
	static const int q = EM_ASM_INT({ return (typeof Module !== 'undefined' && Module.odQuality) ? Module.odQuality : 2; });
	return q;
}
bool GameManager::isMedium() { return webQuality() == 2; }
bool GameManager::isLow() { return webQuality() == 1; }
#else
// (Geometry Dash for Android has no -uhd files: High is -hd there)
static bool s_uhdAvailable = true;
void GameManager::setUhdAvailable(bool available) { s_uhdAvailable = available; }
bool GameManager::isMedium() { return _texQuality == 2 || (!s_uhdAvailable && _texQuality != 1); }
bool GameManager::isLow() { return _texQuality == 1; }
#endif
// "Auto" picks by screen size in GD (CCDirector::updateContentScale); OpenDash uses -uhd.
#ifdef __EMSCRIPTEN__
bool GameManager::isHigh() { return webQuality() == 3; }
#else
bool GameManager::isHigh() { return s_uhdAvailable && (_texQuality == 0 || _texQuality == 3); }
#endif
float GameManager::contentScaleForQuality() { return isLow() ? 1.f : (isMedium() ? 2.f : 4.f); }

ax::Size GameManager::resolutionForKey(int key)
{
	static const int kRes[27][2] = {
		{640, 480},   {720, 480},   {720, 576},   {800, 600},   {1024, 768},  {1152, 864},  {1176, 664},
		{1280, 720},  {1280, 768},  {1280, 800},  {1280, 960},  {1280, 1024}, {1360, 768},  {1366, 768},
		{1440, 900},  {1600, 900},  {1600, 1024}, {1600, 1200}, {1680, 1050}, {1768, 992},  {1920, 1080},
		{1920, 1200}, {1920, 1440}, {2048, 1536}, {2560, 1440}, {2560, 1600}, {3840, 2160}};
	if (key >= 1 && key <= 27)
		return ax::Size((float)kRes[key - 1][0], (float)kRes[key - 1][1]);
#if defined(AX_PLATFORM_PC) && !defined(__EMSCRIPTEN__)
	const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor());   // PlatformToolbox::getDisplaySize
	return mode ? ax::Size((float)mode->width, (float)mode->height) : ax::Size(1280.f, 720.f);
#else
	return ax::Director::getInstance()->getCanvasSizeInPixels();
#endif
}

// 1 / target FPS when "Unlock FPS" (gv 0116) is on and the target is at least 60, else 1/60
void GameManager::updateCustomFPS()
{
	auto dir = ax::Director::getInstance();
	if (getGameVariable("0116") && _customFPS >= 60.f)
		dir->setAnimationInterval(1.f / _customFPS);
	else
		dir->setAnimationInterval(1.0 / 60.0);
}


void GameManager::reloadAll(bool switchingModes, bool toFullscreen, bool borderless, bool fix, bool unused)
{
	(void)fix;
	(void)unused;
	_reloading = true;
	auto director = ax::Director::getInstance();
	director->popToRootScene();
	director->replaceScene(ax::Scene::create());
	// each step one frame after the last (GD: CCDelayTime 0 + CCCallFunc on GameManager's action manager)
	auto scheduler = director->getScheduler();
	scheduler->schedule([this, scheduler, switchingModes, toFullscreen, borderless](float) {
		// step 2: the texture / frame / font caches are dropped by LoadingLayer::init (as GD's reloadAllStep2 does)
		scheduler->schedule([this, scheduler, switchingModes, toFullscreen, borderless](float) {
			// step 3: the new window mode
			if (switchingModes)
			{
				setGameVariable("0025", !toFullscreen);   // (gv 0025 = windowed)
				setGameVariable("0170", borderless);
				AppDelegate::applyWindowSettings();
			}
			scheduler->schedule([this, scheduler](float) {
				// step 4 (shaders: Axmol keeps its programs across the reload), step 5: everything loads again
				scheduler->schedule([this](float) {
					ax::Director::getInstance()->replaceScene(_reloading ? LoadingLayer::scene() : MenuLayer::scene());
				}, this, 0.f, 0, 0.f, false, "reloadAllStep5");
			}, this, 0.f, 0, 0.f, false, "reloadAllStep4");
		}, this, 0.f, 0, 0.f, false, "reloadAllStep3");
	}, this, 0.f, 0, 0.f, false, "reloadAllStep2");
}

// the field holding the selected id of an icon type (activeIconForType's cases 0-8, 98, 99), or null
static int GameManager::* selectedIconSlot(IconType type)
{
	static int GameManager::* const kByType[] = {
		&GameManager::_selectedCube, &GameManager::_selectedShip, &GameManager::_selectedBall,
		&GameManager::_selectedUfo, &GameManager::_selectedWave, &GameManager::_selectedRobot,
		&GameManager::_selectedSpider, &GameManager::_selectedSwing, &GameManager::_selectedJetpack};
	if (type >= kIconTypeCube && type <= kIconTypeJetpack) return kByType[type];
	if (type == kIconTypeDeathEffect) return &GameManager::_selectedDeathEffect;
	if (type == kIconTypeSpecial) return &GameManager::_selectedSpecial;
	return nullptr;
}

// GameManager::activeIconForType (2.2091 0x27cea0)
int GameManager::getSelectedIcon(IconType type)
{
	auto slot = selectedIconSlot(type);
	return slot ? this->*slot : 0;
}

void GameManager::setSelectedIcon(IconType type, int id)
{
	if (auto slot = selectedIconSlot(type))
		this->*slot = id;
}

// GameManager::countForType (2.2091 0x27d010)
int GameManager::countForType(int iconType)
{
	static const int kCounts[] = {485, 169, 118, 149, 96, 68, 69, 43, 8};
	if (iconType >= 0 && iconType < 9) return kCounts[iconType];
	if (iconType == kIconTypeDeathEffect) return 20;
	if (iconType == kIconTypeSpecial) return 7;
	return 0;
}

void GameManager::loadIcon(int id, int iconType)
{
	const char* prefix = nullptr;
	switch (iconType)   // sheetNameForIcon :119177
	{
		case 0: prefix = "player"; break;
		case 1: prefix = "ship"; break;
		case 2: prefix = "player_ball"; break;
		case 3: prefix = "bird"; break;
		case 4: prefix = "dart"; break;
		case 5: prefix = "robot"; break;
		case 6: prefix = "spider"; break;
		case 7: prefix = "swing"; break;
		case 8: prefix = "jetpack"; break;
		default: return;
	}
	if (id < 0) return;
	auto cache = ax::SpriteFrameCache::getInstance();
	// robot / spider sheets hold parts ("robot_05_01_001.png"), the others the icon itself
	const bool parts = iconType == 5 || iconType == 6;
	const std::string probe = parts ? fmt::format("{}_{:02d}_01_001.png", prefix, id) : fmt::format("{}_{:02d}_001.png", prefix, id);
	if (cache->findFrame(probe)) return;
	cache->addSpriteFramesWithFile(GameToolbox::getTextureString(fmt::format("{}_{:02d}.plist", prefix, id)));
}

// GameManager::playMenuMusic (:113958-113985). Gain 0.2 = the menu gain PlayLayer::exit uses.
void GameManager::playMenuMusic()
{
	using ax::AudioEngine;
	if (getGameVariable("0122"))
	{
		AudioEngine::stopAll();   // FMODAudioEngine::stopAllMusic
		_menuMusicID = -1;
		return;
	}
	fadeInMusic(getMenuMusicFile());
}

// GameManager::fadeInMusic 0x276a30
void GameManager::fadeInMusic(const std::string& file)
{
	using ax::AudioEngine;
	if (file.empty()) return;
	// already playing this file: don't restart
	if (_menuMusicID != -1 && _menuMusicFile == file)
	{
		const auto st = AudioEngine::getState(_menuMusicID);
		if (st == AudioEngine::AudioState::INITIALIZING || st == AudioEngine::AudioState::PLAYING)
			return;
		if (st == AudioEngine::AudioState::PAUSED)
		{
			AudioEngine::resume(_menuMusicID);
			return;
		}
	}
	AudioEngine::stopAll();   // another music (e.g. PlayLayer::exit's untracked menuLoop) must not double up
	_menuMusicFile = file;
	_menuMusicID = GameToolbox::playMusic(_menuMusicFile, true, 0.2f);
}

// GameManager::getMenuMusicFile (Android 2.2091 0x718cf8): the custom menu song while downloaded (else the id resets
// to 0), or menuLoop.mp3
std::string GameManager::getMenuMusicFile()
{
	if (_menuSongID > 0)
	{
		auto mdm = MusicDownloadManager::getInstance();
		if (mdm->isSongDownloaded(_menuSongID)) return mdm->existingSongPath(_menuSongID);
		_menuSongID = 0;
	}
	return "menuLoop.mp3";
}

// SongInfoLayer::onMenuMusic (0x903fc4): gv 0122 stops the music, else fadeInMusic(getMenuMusicFile())
void GameManager::restartMenuMusic()
{
	using ax::AudioEngine;
	if (!getGameVariable("0122") && _menuMusicID != -1 && getMenuMusicFile() != _menuMusicFile)
	{
		AudioEngine::stop(_menuMusicID);
		_menuMusicID = -1;
	}
	playMenuMusic();
}

// GameManager::returnToLastScene (2.2081 0x189fb0): 0.5 s fade to m_sceneEnum's scene: 9 the main level select on the
// level's page, 3 back to the level's page (OpenDash pops to it), anything else the main menu.
void GameManager::returnToLastScene(GJGameLevel* level)
{
	using namespace ax;
	switch (_sceneEnum)
	{
	case 9:
		Director::getInstance()->replaceScene(
			TransitionFade::create(0.5f, LevelSelectLayer::scene(std::max(level ? level->_levelID - 1 : 0, 0))));
		return;
	case 3:
		// a created level (levelType 2) goes back to its EditLevelLayer (2.2081 returnToLastScene case 3)
		if (level && level->_levelType == 2)
		{
			Director::getInstance()->replaceScene(TransitionFade::create(0.5f, EditLevelLayer::scene(level)));
			return;
		}
		if (AltDirector::getInstance()->getScenesStack().size() > 1)
		{
			GameToolbox::popSceneWithTransition(0.5f);
			return;
		}
		break;
	case 12:
		// 0x2872f0 case 12: back into the Vault of Secrets (SecretLayer2::onSecretLevel)
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, SecretLayer2::scene()));
		return;
	case 15:
		// 0x2872f0 case 15: back into the tower room
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelAreaInnerLayer::scene(true)));
		return;
	default:
		break;
	}
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, MenuLayer::scene()));
}
