#include "LevelTools.h"
#include "LocalLevelManager.h"
#include "axmol/platform/FileUtils.h"
#include "external/json.hpp"
#include "jukebox/JBHooks.h"
#include "jukebox/NongManager.h"
#include "GJGameLevel.h"
#include "axmol/base/base64.h"
#include "external/constants.h"
#include <cstring>
#include <iterator>
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include "GameLevelManager.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/savefile.h"
#include "GameManager.h"
#include "editor/LocalLevelExport.h"
#include "GameToolbox/filepicker.h"

// LevelTools::verifyLevelIntegrity (2.2091 0x467e80): a main level's string must have the length GD ships it with
bool LevelTools::verifyLevelIntegrity(std::string_view levelData, int id)
{
	static const size_t kLength[] = {
		0, 41941, 27194, 27485, 28387, 39306, 32534, 52577, 68387, 73863, 95360,
		96482, 91628, 119893, 162731, 207047, 238937, 290335, 370132, 635171, 739125,
	};
	if (id < 1 || id > 20) return true;
	return levelData.size() == kLength[id];
}

// LevelTools::getAudioFileName (2.2091 0x4633d0): the table is indexed by track id; every id it has no case for
// (1, -1, 40 and up) gets BackOnTrack
std::string LevelTools::getAudioFilename(int lid)
{
	static const char* const kFiles[] = {
		"StereoMadness", "BackOnTrack", "Polargeist", "DryOut", "BaseAfterBase", "CantLetGo", "Jumper", "TimeMachine",
		"Cycles", "xStep", "Clutterfunk", "TheoryOfEverything", "Electroman", "Clubstep", "Electrodynamix",
		"HexagonForce", "BlastProcessing", "TheoryOfEverything2", "GeometricalDominator", "Deadlocked", "Fingerdash",
		"Dash", "Explorers", "The7Seas", "VikingArena", "AirborneRobots", "DJRubRub", "Payload", "BeastMode",
		"Machina", "Years", "ElectroFrontlines", "SpacePirates", "Striker", "Embers", "Round1", "MonsterDanceOff",
		"PressStart", "knockemout", "PowerTrip",
	};
	const bool known = lid >= 0 && lid < static_cast<int>(std::size(kFiles));
	return std::string(kFiles[known ? lid : 1]) + ".mp3";
}

// LevelTools::getAudioTitle (2.2091 0x462870), without Jukebox: -1 is the practice track, ids past 39 are "Unknown"
static std::string originalAudioTitle(int lid)
{
	static const char* const kTitles[] = {
		"Stereo Madness", "Back On Track", "Polargeist", "Dry Out", "Base After Base", "Cant Let Go", "Jumper",
		"Time Machine", "Cycles", "xStep", "Clutterfunk", "Theory of Everything", "Electroman Adventures", "Clubstep",
		"Electrodynamix", "Hexagon Force", "Blast Processing", "Theory of Everything 2", "Geometrical Dominator",
		"Deadlocked", "Fingerdash", "Dash", "Explorers", "The Seven Seas", "Viking Arena", "Airborne Robots", "Secret",
		"Payload", "Beast Mode", "Machina", "Years", "Frontlines", "Space Pirates", "Striker", "Embers", "Round 1",
		"Monster Dance Off", "Press Start", "Nock Em", "Power Trip",
	};
	if (lid == -1) return "Practice: Stay Inside Me";
	if (lid < 0 || lid >= static_cast<int>(std::size(kTitles))) return "Unknown";
	return kTitles[lid];
}

// LevelTools::getLevel (gd-ida-decomp.cpp:120696). The level string stays empty: PlayLayer reads it from
// Custom/mainLevels.json when the level is played.
GJGameLevel* LevelTools::getLevel(int levelID, bool dontGetLevelString)
{
	(void)dontGetLevelString;
	struct Entry { int id; int track; int difficulty; int stars; int requiredCoins; bool demon; const char* name; };
	static const Entry kLevels[] = {
		{1, 0, 1, 1, 0, false, nullptr},
		{2, 1, 1, 2, 0, false, nullptr},
		{3, 2, 2, 3, 0, false, nullptr},
		{4, 3, 2, 4, 0, false, nullptr},
		{5, 4, 3, 5, 0, false, nullptr},
		{6, 5, 3, 6, 0, false, nullptr},
		{7, 6, 4, 7, 0, false, nullptr},
		{8, 7, 4, 8, 0, false, nullptr},
		{9, 8, 4, 9, 0, false, nullptr},
		{10, 9, 5, 10, 0, false, nullptr},
		{11, 10, 5, 11, 0, false, nullptr},
		{12, 11, 5, 12, 0, false, nullptr},
		{13, 12, 5, 10, 0, false, nullptr},
		{14, 13, 6, 14, 10, true, nullptr},
		{15, 14, 5, 12, 0, false, nullptr},
		{16, 15, 5, 12, 0, false, nullptr},
		{17, 16, 4, 10, 0, false, nullptr},
		{18, 17, 6, 14, 20, true, nullptr},
		{19, 18, 4, 10, 0, false, nullptr},
		{20, 19, 6, 15, 30, true, nullptr},
		{21, 20, 5, 12, 0, false, nullptr},
		{22, 21, 5, 12, 0, false, nullptr},
		{3001, 26, 3, 3, 0, false, "The Challenge"},
		{5001, 0, 2, 5, 0, false, "The Tower"},
		{5002, 0, 3, 6, 0, false, "The Sewers"},
		{5003, 0, 4, 7, 0, false, "The Cellar"},
		{5004, 0, 4, 7, 0, false, "The Secret Hollow"},
	};
	const Entry* e = &kLevels[0];
	for (const auto& k : kLevels)
		if (k.id == levelID) { e = &k; break; }

	GJGameLevel* level = GJGameLevel::create();
	level->_levelID = e->id;
	level->_levelName = e->name ? std::string(e->name) : getAudioTitle(e->track);
	level->_officialSongID = e->track;
	level->_difficulty = e->difficulty;
	level->_stars = e->stars;
	level->_requiredCoins = e->requiredCoins;
	level->_demon = e->demon;
	level->_levelType = 1;
	if (e->id == 22) level->_timestamp = 21940;   // LevelTools::getLevel (IDA :121074)
	level->_coins = e->id != 3001 ? 3 : 0;
	level->_levelCreator = "RobTop";
	// getLevel 0x45ffe0, tower levels: library songs, length 5 = platformer
	switch (e->id)
	{
	case 5001: level->_songID = 10003039; break;
	case 5002: level->_songID = 10003129; break;
	case 5003: level->_songID = 10002875; break;
	case 5004: level->_songID = 10006086; break;
	default: break;
	}
	if (e->id >= 5001 && e->id <= 5004) level->_length = 5;
	return level;
}

// LevelTools::artistForAudio (2.2091 0x463f70)
int LevelTools::getArtistForAudio(int lid)
{
	switch (lid)
	{
		case -1: return 2;
		case 0: return 3;
		case 2: return 4;
		case 6: case 7: case 10: case 12: case 15: case 16: case 18: case 32: case 33: return 1;
		case 11: case 13: case 14: case 17: return 5;
		case 19: case 23: case 24: case 25: case 36: return 6;
		case 20: case 21: case 37: return 7;
		case 22: return 11;
		case 27: case 28: case 29: case 30: case 31: case 34: case 35: return 8;
		case 38: return 10;
		case 39: return 9;
		default: return 0;
	}
}

// the artists 0..11 of LevelTools::nameForArtist / ngURLForArtist / ytURLForArtist / fbURLForArtist (2.2091
// 0x464040, 0x4655c0, 0x465a40, 0x465f90); an artist past 11 has no name (a space) and no links
namespace {
struct ArtistLinks { const char* name; const char* ng; const char* yt; const char* fb; };
const ArtistLinks* artistLinks(int artistId)
{
	static const ArtistLinks kArtists[] = {
		{"DJVI", "https://djvi.newgrounds.com/", "https://www.youtube.com/user/DJVITechno", "https://www.facebook.com/DJVITechno"},
		{"Waterflame", "https://waterflame.newgrounds.com/", "https://www.youtube.com/user/waterflame89",
			"https://www.facebook.com/pages/Waterflame/210371073165"},
		{"OcularNebula", "https://ocularnebula.newgrounds.com/", "https://www.youtube.com/user/OcularNebula", ""},
		{"ForeverBound", "https://foreverbound.newgrounds.com/", "https://www.youtube.com/user/ForeverBoundOfficial",
			"https://www.instagram.com/foreverbound95"},
		{"Step", "https://step.newgrounds.com/", "https://www.youtube.com/user/NGStep", "https://www.facebook.com/StephanWellsMusic"},
		{"DJ-Nate", "https://dj-nate.newgrounds.com/", "https://www.youtube.com/c/NateIngalls",
			"https://www.facebook.com/pages/Dj-Nate/280339788656689"},
		{"F-777", "https://f-777.newgrounds.com/", "https://www.youtube.com/user/JesseValentineMusic",
			"https://www.facebook.com/pages/F-777/286884484660892"},
		{"MDK", "", "https://www.youtube.com/user/MDKOfficialYT", "https://www.facebook.com/MDKOfficial"},
		{"Dex Arson", "https://dexarson.newgrounds.com/", "https://www.youtube.com/user/MrDexarson", "https://www.facebook.com/dexarsonoffical"},
		{"Boom Kitty", "https://boomkitty.newgrounds.com/", "https://www.youtube.com/user/BoomKittyMusic", "https://www.facebook.com/BoomKittyMusic"},
		{"Bossfight", "https://bossfightofficial.newgrounds.com/", "https://www.youtube.com/c/Bossfightmusic", "https://www.facebook.com/Bossfightswe"},
		{"Hinkik", "https://hinkik.newgrounds.com/", "https://www.youtube.com/user/HinkikProductions", "https://www.facebook.com/hinkik"},
	};
	static const ArtistLinks kNone = {" ", "", "", ""};
	return artistId >= 0 && artistId < static_cast<int>(std::size(kArtists)) ? &kArtists[artistId] : &kNone;
}
}

std::string LevelTools::getNameForArtist(int artistId) { return artistLinks(artistId)->name; }
std::string LevelTools::getNgURLForArtist(int artistId) { return artistLinks(artistId)->ng; }
std::string LevelTools::getYtURLForArtist(int artistId) { return artistLinks(artistId)->yt; }
std::string LevelTools::getFbURLForArtist(int artistId) { return artistLinks(artistId)->fb; }

// LevelTools::urlForAudio (2.2091 0x464340): a page per track id, -1..39; the Secret track (26) and any other id has none
std::string LevelTools::getURLForAudio(int lid)
{
	static const char* const kUrls[] = {
		"https://www.youtube.com/watch?v=5Epc1Beme90", "https://www.youtube.com/watch?v=JhKyKEDxo8Q",
		"https://www.youtube.com/watch?v=N9vDTYZpqXM", "https://www.youtube.com/watch?v=4W28wWWxKuQ",
		"https://www.youtube.com/watch?v=FnXabH2q2A0", "https://www.youtube.com/watch?v=TZULkgQPHt0",
		"https://www.youtube.com/watch?v=fLnF-QnR1Zw", "https://www.youtube.com/watch?v=ZXHO4AN_49Q",
		"https://www.youtube.com/watch?v=zZ1L9JD6l0g", "https://www.youtube.com/watch?v=KDdvGZn6Gfs",
		"https://www.youtube.com/watch?v=PSvYfVGyQfw", "https://www.youtube.com/watch?v=D5uJOpItgNg",
		"https://www.newgrounds.com/audio/listen/354826", "https://www.youtube.com/watch?v=Pb6KyewC_Vg",
		"https://www.newgrounds.com/audio/listen/396093", "https://www.newgrounds.com/audio/listen/368392",
		"https://www.youtube.com/watch?v=afwK743PL2Y", "https://www.youtube.com/watch?v=Z5RufkDHsdM",
		"https://www.youtube.com/watch?v=fn98711CEoI", "https://www.robtopgames.com/geometricaldominator",
		"https://www.youtube.com/watch?v=QRGkFkf2r0U", "https://www.youtube.com/watch?v=BuPmq7yjDnI",
		"https://www.robtopgames.com/dash", "https://www.youtube.com/watch?v=fc1tg9qkGyI",
		"https://www.youtube.com/watch?v=38fPQ5JKQ_Q", "https://www.youtube.com/watch?v=RaJ6Vf2w9hY",
		"https://www.youtube.com/watch?v=guBpnPY32s0", "",
		"https://www.youtube.com/watch?v=2SFOjJxEL7g", "https://www.newgrounds.com/audio/listen/589874",
		"https://www.youtube.com/watch?v=EWjZOxs87yg", "https://www.youtube.com/watch?v=0MZvDD_sy-w",
		"https://www.youtube.com/watch?v=f3wAripOdag", "https://www.youtube.com/watch?v=Cu7HaeRHMhM",
		"https://www.youtube.com/watch?v=MU9wRCGt9h8", "https://www.youtube.com/watch?v=nMDMlIvdqlA",
		"https://www.youtube.com/watch?v=NvQoY4gTIGU", "https://www.youtube.com/watch?v=B8YkwDbGBr8",
		"https://www.youtube.com/watch?v=XoLouT7TqZY", "https://www.youtube.com/watch?v=ePv2X_CCaGg",
		"https://www.youtube.com/watch?v=l6OsF7RlQb4",
	};
	const int index = lid + 1;
	return index >= 0 && index < static_cast<int>(std::size(kUrls)) ? kUrls[index] : "";
}

// Jukebox: an official track whose song ID has an active NONG is titled after it, except while the main menu / level
// select build themselves (g_disableTitleOverride)
std::string LevelTools::getAudioTitle(int lid)
{
	if (jukebox::g_disableTitleOverride || !jukebox::NongManager::get().initialized())
		return originalAudioTitle(lid);
	if (auto res = jukebox::NongManager::get().getNongs(-lid - 1))
		return res.value()->active()->metadata()->name;
	return originalAudioTitle(lid);
}

LocalLevelManager* LocalLevelManager::sharedState()
{
	static LocalLevelManager s_instance;
	return &s_instance;
}

std::string LocalLevelManager::getMainLevelString(int levelID)
{
	// Geometry Dash's own file first (Resources/levels/<id>.txt), then OpenDash's JSON
	auto* fu = ax::FileUtils::getInstance();
	const std::string gdFile = "levels/" + std::to_string(levelID) + ".txt";
	if (fu->isFileExist(gdFile))
	{
		std::string level = fu->getStringFromFile(gdFile);
		while (!level.empty() && static_cast<unsigned char>(level.back()) <= ' ') level.pop_back();
		if (!level.empty()) return level;
	}
	const std::string text = ax::FileUtils::getInstance()->getStringFromFile("Custom/mainLevels.json");
	auto file = nlohmann::json::parse(text.empty() ? std::string("{}") : text, nullptr, false);
	const std::string key = std::to_string(levelID);
	if (file.is_discarded() || !file.is_object() || !file.contains(key) || !file[key].is_string()) return {};
	const std::string stored = file[key].get<std::string>();
	return stored.rfind("H4sI", 0) == 0 ? stored : "H4sIAAAAAAAAA" + stored;
}

// ---- the created levels (CCLocalLevels.dat in OpenDash's writable folder) ----
static std::string localLevelsPath()
{
	return ax::FileUtils::getInstance()->getWritablePath() + "CCLocalLevels.dat";
}

// GJLevelList::dataLoaded 0x273a50: the keys OpenDash shows; every key stays in `coder` for the save
static std::shared_ptr<GJLevelList> listFromCoder(const GameToolbox::GDNode& d)
{
	auto list = std::make_shared<GJLevelList>();
	auto str = [&](const char* k) { const auto* n = d.get(k); return n ? n->text : std::string(); };
	auto num = [&](const char* k, int def = 0) { const auto* n = d.get(k); return n ? n->asInt(def) : def; };
	list->listID = num("k1");
	list->name = str("k2");
	list->description = str("k3");
	list->userName = str("k5");
	list->difficulty = num("k7", -1);
	list->listType = 2;
	list->uploaded = num("k15") != 0;
	std::stringstream ss(str("k96"));
	for (std::string id; std::getline(ss, id, ',');)
		if (!id.empty()) list->levels.push_back(std::atoi(id.c_str()));
	list->coder = std::make_shared<GameToolbox::GDNode>(d);
	return list;
}

// encodeWithCoder 0x273d70: the loaded keys with the shown ones updated. kCEK 12, k21 = the list type
static GameToolbox::GDNode listToCoder(const GJLevelList& list)
{
	using Node = GameToolbox::GDNode;
	Node d;
	if (list.coder) d = *list.coder;
	d.kind = Node::Kind::Dict;
	auto put = [&](const char* k, Node::Kind kind, const std::string& text) {
		Node& n = d.dict[k];
		n.kind = kind;
		n.text = text;
	};
	put("kCEK", Node::Kind::Int, "12");
	put("k21", Node::Kind::Int, "2");
	put("k2", Node::Kind::String, list.name);
	put("k3", Node::Kind::String, list.description);
	put("k5", Node::Kind::String, list.userName);
	std::string levels;
	for (int id : list.levels) levels += (levels.empty() ? "" : ",") + std::to_string(id);
	put("k96", Node::Kind::String, levels);
	return d;
}

// a decoded save's LLM_01 levels (GJGameLevel::createWithCoder each) and LLM_03
static bool decodeLocalLevels(const std::string& data, std::vector<GJGameLevel*>& levels,
	std::vector<std::shared_ptr<GJLevelList>>* lists)
{
	std::string xml;
	GameToolbox::GDNode root;
	if (!GameToolbox::gdDecodeSaveFile(data, xml) || !GameToolbox::gdParsePlist(xml, root)) return false;
	for (const GameToolbox::GDNode* n : GameToolbox::gdArrayItems(root.get("LLM_01")))
		if (n->kind == GameToolbox::GDNode::Kind::Dict)
			if (GJGameLevel* l = GJGameLevel::createWithCoder(*n)) levels.push_back(l);
	if (lists)
		for (const GameToolbox::GDNode* n : GameToolbox::gdArrayItems(root.get("LLM_03")))
			if (n->kind == GameToolbox::GDNode::Kind::Dict) lists->push_back(listFromCoder(*n));
	return true;
}

// GManager::loadDataFromFile -> LocalLevelManager::dataLoaded (2.2091 0x46bb90): the first load keeps LLM_01 as is
void LocalLevelManager::load()
{
	_loaded = true;
	const std::string data = GameToolbox::readSaveFile(localLevelsPath(), [](const std::string& d) {
		std::string xml;
		GameToolbox::GDNode root;
		return GameToolbox::gdDecodeSaveFile(d, xml) && GameToolbox::gdParsePlist(xml, root);
	});
	if (!data.empty()) decodeLocalLevels(data, _localLevels, &_localLists);
}

std::vector<std::shared_ptr<GJLevelList>>& LocalLevelManager::localLists()
{
	if (!_loaded) load();
	return _localLists;
}

std::vector<GJGameLevel*>& LocalLevelManager::localLevels()
{
	if (!_loaded) load();
	return _localLevels;
}

GJGameLevel* LocalLevelManager::levelNamed(const std::string& name)
{
	for (GJGameLevel* l : localLevels())
		if (l->_levelName == name) return l;
	return nullptr;
}

void LocalLevelManager::updateLevelOrder()
{
	auto& v = localLevels();
	for (size_t i = 0; i < v.size(); i++) v[v.size() - 1 - i]->_levelOrder = static_cast<int>(i);
}

// LocalLevelManager::encodeDataTo (2.2091 0x46b790); the file is gzip level 1, base64, XOR 11
bool LocalLevelManager::save()
{
	auto& v = localLevels();
	GameToolbox::DSWriter w;
	w.setArrayForKey("LLM_01", v.size(), [&v](GameToolbox::DSWriter& dw, size_t i) { v[i]->encodeWithCoder(dw); });
	w.setIntegerForKey("LLM_02", 51);
	w.setArrayForKey("LLM_03", _localLists.size(), [this](GameToolbox::DSWriter& dw, size_t i) {
		GameToolbox::gdWriteDict(dw, listToCoder(*_localLists[i]));
	});
	std::string out;
	if (!GameToolbox::gdEncodeSaveFile(w.saveRootSubDictToString(), out)) return false;
	return GameToolbox::writeSaveFile(localLevelsPath(), out);
}

void LocalLevelManager::removeLevel(GJGameLevel* level)
{
	auto& v = localLevels();
	auto it = std::find(v.begin(), v.end(), level);
	if (it == v.end()) return;
	v.erase(it);
	_removed.push_back(level);
}

// 0x46ecf0: decompressString(data, false, 11) -> GJGameLevel::createWithString; a level with no string is skipped, the
// rest become unverified local levels (levelType 2, id 0) by the player
void LocalLevelManager::importLevels(int folder, std::function<void(int)> done)
{
	filepicker::openFiles("Import Levels", "GD Level Files (*.gdlvl)", {"gdlvl"}, "*/*", true,
						  [this, folder, done](std::vector<std::string> files, filepicker::Status status) {
							  if (status != filepicker::Status::Picked)
							  {
								  if (status == filepicker::Status::Unavailable) showNoFileDialog();
								  done(-1);
								  return;
							  }
							  const int n = importLevelFiles(files, folder);
							  filepicker::discardPicked(files);
							  done(n);
						  });
}

int LocalLevelManager::importLevelFiles(const std::vector<std::string>& files, int folder)
{
	auto& v = localLevels();
	int count = 0;
	for (const std::string& path : files)
	{
		const std::string data = ax::FileUtils::getInstance()->getStringFromFile(path);
		std::string xml;
		GameToolbox::GDNode root;
		if (data.empty() || !GameToolbox::gdDecompress(data, xml) || !GameToolbox::gdParsePlist(xml, root)) continue;
		GJGameLevel* l = GJGameLevel::createWithCoder(root);
		if (!l || l->_levelString.empty()) continue;
		l->setCoderStr("k126", "");
		l->_levelType = 2;
		l->_levelCreator = GameManager::getInstance()->get<std::string>("playerName");
		l->_levelID = 0;
		l->setCoderBool("k14", false);
		l->_isVerified = false;
		l->setCoderBool("k15", false);
		l->setCoderInt("k16", 1);
		l->_coinVerified[0] = l->_coinVerified[1] = l->_coinVerified[2] = false;
		l->_folder = folder;
		v.insert(v.begin(), l);
		count++;
	}
	if (count > 0)
	{
		updateLevelOrder();
		save();
	}
	return count;
}

int LocalLevelManager::importFromGD()
{
#ifdef _WIN32
	const char* lad = std::getenv("LOCALAPPDATA");
	if (!lad) return 0;
	// read only: the file is opened for reading and never written, renamed or locked
	const std::string data = ax::FileUtils::getInstance()->getStringFromFile(std::string(lad) + "/GeometryDash/CCLocalLevels.dat");
	if (data.empty()) return 0;
	std::vector<GJGameLevel*> gd;
	if (!decodeLocalLevels(data, gd, nullptr)) return 0;
	auto& v = localLevels();
	auto key = [](GJGameLevel* l) {
		const GameToolbox::GDNode* n = l->_coderKeys ? l->_coderKeys->get("k126") : nullptr;
		return n ? n->text : std::string();
	};
	int added = 0;
	for (GJGameLevel* l : gd)
	{
		const std::string k = key(l);
		const bool have = std::any_of(v.begin(), v.end(), [&](GJGameLevel* o) {
			return (!k.empty() && key(o) == k) || (o->_levelName == l->_levelName && o->_levelString == l->_levelString);
		});
		if (have) { delete l; continue; }
		v.push_back(l);
		added++;
	}
	if (added) { updateLevelOrder(); save(); }
	return added;
#else
	return 0;
#endif
}
