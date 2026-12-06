#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"
#include "GJGameLevel.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/network.h"
#include "LevelTools.h"
#include "MusicDownloadManager.h"

#include "external/base64.h"

#include <fmt/format.h>
#include <algorithm>
#include <random>

namespace
{
	// the keys of a level response (GJGameLevel::create's dictionary) and the member each one fills
	struct IntKey { std::string_view key; int GJGameLevel::* field; };
	struct BoolKey { std::string_view key; bool GJGameLevel::* field; };
	struct TextKey { std::string_view key; std::string GJGameLevel::* field; };

	const IntKey kIntKeys[] = {
		{"1", &GJGameLevel::_levelID}, {"5", &GJGameLevel::_version}, {"6", &GJGameLevel::_playerID},
		{"8", &GJGameLevel::_difficultyDenominator}, {"9", &GJGameLevel::_difficultyNumerator},
		{"10", &GJGameLevel::_downloads}, {"11", &GJGameLevel::_setCompletes}, {"12", &GJGameLevel::_officialSongID},
		{"13", &GJGameLevel::_gameVersion}, {"14", &GJGameLevel::_likes}, {"15", &GJGameLevel::_length},
		{"16", &GJGameLevel::_dislikes}, {"18", &GJGameLevel::_stars}, {"19", &GJGameLevel::_featureScore},
		{"30", &GJGameLevel::_copiedID}, {"35", &GJGameLevel::_songID}, {"37", &GJGameLevel::_coins},
		{"39", &GJGameLevel::_starsRequested}, {"41", &GJGameLevel::_dailyNumber},
		{"42", &GJGameLevel::_epic}, {"43", &GJGameLevel::_demonDifficulty}, {"45", &GJGameLevel::_objects},
		{"46", &GJGameLevel::_editorTime}, {"47", &GJGameLevel::_editorTimeTotal}, {"54", &GJGameLevel::_songSize},
		{"57", &GJGameLevel::_timestamp},
		// +0x584 (the bindings call the field m_bestTime): the daily id of a level in the safe's lists
		{"65", &GJGameLevel::_safeDailyID},
	};
	const BoolKey kBoolKeys[] = {
		{"17", &GJGameLevel::_demon}, {"25", &GJGameLevel::_auto}, {"31", &GJGameLevel::_2P},
		{"38", &GJGameLevel::_verifiedCoins}, {"40", &GJGameLevel::_LDM}, {"44", &GJGameLevel::_gauntlet},
	};
	const TextKey kTextKeys[] = {
		{"2", &GJGameLevel::_levelName}, {"3", &GJGameLevel::_description}, {"4", &GJGameLevel::_levelString},
		{"26", &GJGameLevel::_recordString}, {"28", &GJGameLevel::_uploadDate}, {"29", &GJGameLevel::_updateDate},
		{"36", &GJGameLevel::_capacityString}, {"52", &GJGameLevel::_songIDs}, {"53", &GJGameLevel::_sfxIDs},
	};
}

GJGameLevel* GJGameLevel::createWithResponse(std::string_view backendResponse)
{
	if (const auto hash = backendResponse.find('#'); hash != std::string_view::npos)
		backendResponse = backendResponse.substr(0, hash);
	// the server answers "-1" for a level it does not have
	if (backendResponse.empty() || backendResponse.front() == '-')
		return nullptr;
	auto* level = new GJGameLevel();
	//																														  -
	// response layout: "<key>:<value>:<key>:<value>..." up to the first '#' (the hashes)
	const auto tokens = GameToolbox::splitByDelimStringView(backendResponse, ':');
	// a key's value: the first non-empty one in the response (an empty value counts as absent)
	auto valueOf = [&tokens](std::string_view key) -> std::string_view {
		for (size_t i = 0; i + 1 < tokens.size(); i += 2)
			if (tokens[i] == key && !tokens[i + 1].empty())
				return tokens[i + 1];
		return {};
	};

	for (const auto& k : kIntKeys)
		if (auto v = valueOf(k.key); !v.empty()) level->*k.field = GameToolbox::stoi(v);
	for (const auto& k : kBoolKeys)
		if (auto v = valueOf(k.key); !v.empty()) level->*k.field = GameToolbox::stoi(v) != 0;
	for (const auto& k : kTextKeys)
		if (auto v = valueOf(k.key); !v.empty()) (level->*k.field).assign(v);
	// a full download response carries the level string
	level->_timestampFetched = !valueOf("4").empty();
	// 27: the copy password, base64 (URL-safe alphabet) then XOR "26364" ("0" = no copying, "1" = free copy)
	if (auto v = valueOf("27"); !v.empty())
	{
		std::string b64(v);
		std::replace(b64.begin(), b64.end(), '_', '/');
		std::replace(b64.begin(), b64.end(), '-', '+');
		level->_XORPassword = GameToolbox::xorCipher(base64_decode(b64), "26364");
	}
	return level;
}

GJGameLevel* GJGameLevel::create() { return createWithMinimumData("", "", 0); }

GJGameLevel* GJGameLevel::createWithMinimumData(std::string levelName, std::string levelCreator, int levelID)
{
	auto* level = new GJGameLevel;
	level->_levelID = levelID;
	level->_levelName = std::move(levelName);
	level->_levelCreator = std::move(levelCreator);
	// a main level's official song is its id - 1 (LevelTools::getAudioFilename counts from 0); a new level's is 0
	level->_officialSongID = levelID > 0 ? levelID - 1 : 0;
	return level;
}

// ZipUtils::decompressString(str, false, 11): "" when the text is not a compressed level string
std::string GJGameLevel::decompressLvlStr(std::string compressedLvlStr)
{
	std::string plain;
	return GameToolbox::gdDecompress(compressedLvlStr, plain) ? plain : std::string();
}

// ZipUtils::compressString(levelString, false, -1, 0xb), as GJGameLevel::dataLoaded / EditorPauseLayer::saveLevel
// store k4. The level id argument is not used.
std::string GJGameLevel::compressLvlStr(std::string decompressedLvlStr, int)
{
	std::string packed;
	return GameToolbox::gdCompress(decompressedLvlStr, packed) ? packed : std::string();
}

std::string GJGameLevel::getAudioPath() const
{
	if (_songID > 0)
		return MusicDownloadManager::getInstance()->existingSongPath(_songID);
	// Jukebox (hooks/gj_game_level.cpp getAudioFileName): an official track's active NONG, when its file exists
	auto& nongManager = jukebox::NongManager::get();
	nongManager.m_currentlyPreparingNong = std::nullopt;
	if (auto res = nongManager.getNongs(-_officialSongID - 1))
	{
		jukebox::Song* active = res.value()->active();
		if (active->path() && jukebox::pathExists(active->path().value()))
		{
			nongManager.m_currentlyPreparingNong = res.value();
			return jukebox::pathToString(active->path().value());
		}
	}
	return LevelTools::getAudioFilename(_officialSongID);
}

void GJGameLevel::prefetchSong() const
{
	// (not getAudioPath: that also prepares Jukebox's NONG for the level about to play)
	GameToolbox::webPrefetch(_songID > 0 ? fmt::format("songs/{}.ogg", _songID) : LevelTools::getAudioFilename(_officialSongID));
	// and what playing reads mid-attempt (portal / coin particles, sounds, end screen), while the level page is open
	GameToolbox::webPrefetchLevel();
}

// GJGameLevel::savePercentage (gd-ida-decomp.cpp:284620). Not ported: the click count / attempt time / legit flag, the
// m_chk checksum and m_personalBests (none of them changes a percentage).
void GJGameLevel::savePercentage(int percent, bool practice)
{
	const int pct = std::max(std::min(percent, 100), 0);
	if (practice)
	{
		if ((int)_practicePercent < pct)
			_practicePercent = (float)pct;
		return;
	}
	if (getNormalPercent() < pct)
		_normalPercent = (float)pct;
	if (_newNormalPercent2 < pct)
		_newNormalPercent2 = pct;
	if (_orbCompletion < pct)
		_orbCompletion = pct;
}

bool GJGameLevel::saveNewScore(int score, bool points, bool force)
{
	if (!points)
	{
		if (score < 1 || (_bestTime <= score && _bestTime != 0 && !force)) return false;
		_bestTime = score;
		return true;
	}
	if (score == 0 || (score <= _bestPoints && _bestPoints != 0 && !force)) return false;
	_bestPoints = score;
	return true;
}

// GJGameLevel::getCoinKey (gd-ida-decomp.cpp:269911-269935): daily / weekly levels (+560 dailyID > 0)
// "%i_%i_%i" (levelID, coin, dailyID), gauntlet levels (+397) "%i_%i_g", everything else "%i_%i".
std::string GJGameLevel::getCoinKey(int coin) const
{
	if (_dailyNumber > 0)
		return fmt::format("{}_{}_{}", _levelID, coin, _dailyNumber);
	if (_gauntlet)
		return fmt::format("{}_{}_g", _levelID, coin);
	return fmt::format("{}_{}", _levelID, coin);
}

// ---- GD's level coder (CCLocalLevels.dat) ----
namespace
{
	using GameToolbox::GDNode;
	enum class CK { Int, Bool, Float, Str, Dict };
	struct CoderKey { const char* key; CK kind; };
	// GJGameLevel::encodeWithCoder (2.2091 0x2690c0): keys in GD's write order, each only when non-default (DS_Dictionary skips
	// 0 / false / "", the floats kI1-kI3 always). "k4" appears twice in GD (compressed temporary or stored string), "k50" = binary version (51).
	constexpr CoderKey kCoderOrder[] = {
		{"k1", CK::Int}, {"k35", CK::Bool}, {"k18", CK::Int}, {"k154", CK::Int}, {"k36", CK::Int}, {"k85", CK::Int},
		{"k86", CK::Int}, {"k87", CK::Int}, {"k88", CK::Str}, {"k89", CK::Bool}, {"k23", CK::Int}, {"k19", CK::Int},
		{"k71", CK::Int}, {"k90", CK::Int}, {"k20", CK::Int}, {"k25", CK::Bool}, {"k76", CK::Int}, {"k26", CK::Int},
		{"k68", CK::Bool}, {"k74", CK::Int}, {"k77", CK::Bool}, {"k78", CK::Bool}, {"k82", CK::Bool}, {"k84", CK::Int},
		{"k107", CK::Int}, {"k115", CK::Int}, {"k117", CK::Int}, {"k121", CK::Int}, {"k119", CK::Str},
		{"k108", CK::Int}, {"k116", CK::Int}, {"k118", CK::Int}, {"k122", CK::Int}, {"k120", CK::Str},
		{"k111", CK::Int}, {"k123", CK::Bool}, {"k124", CK::Bool}, {"k128", CK::Str}, {"k130", CK::Int},
		{"k132", CK::Int}, {"k131", CK::Str}, {"k129", CK::Bool}, {"k109", CK::Str}, {"k110", CK::Str},
		{"k133", CK::Int}, {"k134", CK::Str}, {"k135", CK::Str}, {"k136", CK::Str}, {"k137", CK::Str},
		{"k138", CK::Int}, {"k139", CK::Int}, {"k142", CK::Int}, {"k143", CK::Int}, {"k145", CK::Int},
		{"k146", CK::Str}, {"k140", CK::Str}, {"k141", CK::Bool}, {"k151", CK::Int}, {"k152", CK::Str},
		{"k149", CK::Str}, {"k150", CK::Int}, {"k153", CK::Bool}, {"k155", CK::Int}, {"k2", CK::Str}, {"k4", CK::Str},
		{"k3", CK::Str}, {"k5", CK::Str}, {"k147", CK::Str}, {"k148", CK::Int}, {"k95", CK::Int}, {"k98", CK::Int},
		{"k99", CK::Int}, {"k91", CK::Str}, {"k101", CK::Str}, {"k125", CK::Int}, {"k102", CK::Int},
		{"k103", CK::Int}, {"k6", CK::Int}, {"k60", CK::Int}, {"k7", CK::Int}, {"k8", CK::Int}, {"k9", CK::Int},
		{"k10", CK::Int}, {"k11", CK::Int}, {"k13", CK::Bool}, {"k14", CK::Bool}, {"k15", CK::Bool}, {"k22", CK::Int},
		{"k24", CK::Int}, {"k21", CK::Int}, {"k16", CK::Int}, {"k17", CK::Int}, {"k69", CK::Bool}, {"k93", CK::Bool},
		{"k80", CK::Int}, {"k81", CK::Int}, {"k156", CK::Str}, {"k72", CK::Bool}, {"k73", CK::Bool},
		{"k112", CK::Bool}, {"k83", CK::Int}, {"k64", CK::Int}, {"k65", CK::Bool}, {"k27", CK::Int}, {"k75", CK::Int},
		{"k33", CK::Bool}, {"k79", CK::Bool}, {"k94", CK::Bool}, {"k41", CK::Int}, {"k42", CK::Int}, {"k43", CK::Bool},
		{"k45", CK::Int}, {"k50", CK::Int}, {"k46", CK::Int}, {"k47", CK::Bool}, {"k48", CK::Int}, {"k67", CK::Str},
		{"k104", CK::Str}, {"k105", CK::Str}, {"k106", CK::Int}, {"k66", CK::Int}, {"k38", CK::Bool},
		{"k37", CK::Int}, {"kI1", CK::Float}, {"kI2", CK::Float}, {"kI3", CK::Float}, {"kI4", CK::Int},
		{"kI5", CK::Int}, {"kI7", CK::Int}, {"kI6", CK::Dict}, {"k61", CK::Bool}, {"k62", CK::Bool}, {"k63", CK::Bool},
		{"k34", CK::Str}, {"k126", CK::Str}, {"k127", CK::Int},
	};

	GDNode& slot(GDNode& d, const char* key, GDNode::Kind kind)
	{
		GDNode& n = d.dict[key];
		n.kind = kind;
		n.dict.clear();
		return n;
	}
	void putInt(GDNode& d, const char* key, int v) { slot(d, key, GDNode::Kind::Int).text = std::to_string(v); }
	void putBool(GDNode& d, const char* key, bool v) { slot(d, key, v ? GDNode::Kind::True : GDNode::Kind::False).text.clear(); }
	void putStr(GDNode& d, const char* key, const std::string& v) { slot(d, key, GDNode::Kind::String).text = v; }

	int getInt(const GDNode& d, const char* key, int def = 0) { auto n = d.get(key); return n ? n->asInt(def) : def; }
	bool getBool(const GDNode& d, const char* key) { auto n = d.get(key); return n && n->asBool(); }
	std::string getStr(const GDNode& d, const char* key) { auto n = d.get(key); return n ? n->text : std::string(); }

	std::string randomLevelKey()
	{
		static const char kChars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
		static std::mt19937 rng{std::random_device{}()};
		std::uniform_int_distribution<int> pick(0, 61);
		std::string out(16, '0');
		for (char& c : out) c = kChars[pick(rng)];
		return out;
	}

}

void GJGameLevel::setCoderInt(const char* key, int v)
{
	if (!_coderKeys) { _coderKeys = std::make_shared<GDNode>(); _coderKeys->kind = GDNode::Kind::Dict; }
	putInt(*_coderKeys, key, v);
}
void GJGameLevel::setCoderBool(const char* key, bool v)
{
	if (!_coderKeys) { _coderKeys = std::make_shared<GDNode>(); _coderKeys->kind = GDNode::Kind::Dict; }
	putBool(*_coderKeys, key, v);
}
void GJGameLevel::setCoderFloat(const char* key, float v)
{
	if (!_coderKeys) { _coderKeys = std::make_shared<GDNode>(); _coderKeys->kind = GDNode::Kind::Dict; }
	// DS_Dictionary::setFloatForKey: "%g" (fmt default), the <r> tag
	char b[64];
	std::snprintf(b, sizeof b, "%g", v);
	slot(*_coderKeys, key, GDNode::Kind::Real).text = b;
}
void GJGameLevel::setCoderStr(const char* key, const std::string& v)
{
	if (!_coderKeys) { _coderKeys = std::make_shared<GDNode>(); _coderKeys->kind = GDNode::Kind::Dict; }
	putStr(*_coderKeys, key, v);
}
int GJGameLevel::coderInt(const char* key, int def) const { return _coderKeys ? getInt(*_coderKeys, key, def) : def; }
bool GJGameLevel::coderBool(const char* key) const { return _coderKeys && getBool(*_coderKeys, key); }
float GJGameLevel::coderFloat(const char* key, float def) const
{
	if (!_coderKeys) return def;
	auto n = _coderKeys->get(key);
	return n && !n->text.empty() ? (float)std::atof(n->text.c_str()) : def;
}
std::string GJGameLevel::coderStr(const char* key) const { return _coderKeys ? getStr(*_coderKeys, key) : std::string(); }

// GJGameLevel::encodeWithCoder (2.2091 0x2690c0): kCEK 4 (the GJGameLevel class key), then kCoderOrder
void GJGameLevel::encodeWithCoder(GameToolbox::DSWriter& w)
{
	if (!_coderKeys) _coderKeys = std::make_shared<GDNode>();
	GDNode& d = *_coderKeys;
	d.kind = GDNode::Kind::Dict;
	// the members OpenDash models (dataLoaded's targets, 2.209 offsets: k1 m_levelID 0x148, k2 m_levelName 0x158, ...)
	putInt(d, "k1", _levelID);
	putStr(d, "k2", _levelName);
	putStr(d, "k3", _description);
	putStr(d, "k4", _levelString);
	putStr(d, "k67", _capacityString);   // GD writes k67 whenever it writes k4 (encodeWithCoder 2.2091 0x2690c0)
	putStr(d, "k5", _levelCreator);
	putInt(d, "k6", _playerID);
	putInt(d, "k60", _accountID);
	putInt(d, "k8", _officialSongID);
	putInt(d, "k45", _songID);
	putInt(d, "k11", _downloads);
	putBool(d, "k14", _isVerified);
	putInt(d, "k16", _version);
	putInt(d, "k17", _gameVersion);
	putInt(d, "k18", _attempts);
	putInt(d, "k36", _jumps);
	putInt(d, "k19", static_cast<int>(_normalPercent));
	putInt(d, "k20", static_cast<int>(_practicePercent));
	putInt(d, "k21", _levelType);
	putInt(d, "k22", _likes);
	putInt(d, "k23", _length);
	putInt(d, "k24", _dislikes);
	putBool(d, "k25", _demon);
	putInt(d, "k26", _stars);
	putInt(d, "k27", _featureScore);
	putBool(d, "k33", _auto);
	putStr(d, "k34", _recordString);
	putInt(d, "k37", _requiredCoins);
	putInt(d, "k42", _copiedID);
	putBool(d, "k43", _2P);
	putInt(d, "k48", _objects);
	putInt(d, "k50", 51);
	putBool(d, "k61", _coinVerified[0]);
	putBool(d, "k62", _coinVerified[1]);
	putBool(d, "k63", _coinVerified[2]);
	putInt(d, "k64", _coins);
	putBool(d, "k65", _verifiedCoins);
	putInt(d, "k66", _starsRequested);
	putInt(d, "k71", _orbCompletion);
	putBool(d, "k72", _LDM);
	putBool(d, "k73", _lowDetailModeToggled);
	putInt(d, "k74", _dailyNumber);
	putInt(d, "k75", _epic);
	putInt(d, "k76", _demonDifficulty);
	putBool(d, "k77", _gauntlet);
	putInt(d, "k80", _editorTime);
	putInt(d, "k81", _editorTimeTotal);
	putBool(d, "k82", _favourite);
	putInt(d, "k83", _levelOrder);
	putInt(d, "k84", _folder);
	putInt(d, "k87", _chk);
	putBool(d, "k89", _isChkValid);
	putInt(d, "k90", _newNormalPercent2);
	putInt(d, "k95", _timestamp);
	putStr(d, "k104", _songIDs);
	putStr(d, "k105", _sfxIDs);
	putInt(d, "k106", _songSize);
	putInt(d, "k107", _bestTime);
	putInt(d, "k108", _bestPoints);
	putInt(d, "k111", _platformerSeed);
	putBool(d, "k112", _disableShake);
	putStr(d, "k147", _creatorControls);
	putStr(d, "k149", _controlsB64);
	putInt(d, "k150", _controlsSource);
	putBool(d, "k153", _controlsFromCreator);
	putInt(d, "k155", _controlsClasses);

	// k126 (+0x638): the level's 16-character id, made on first encode / in createNewLevel (0x70980: mt19937 seeded
	// by random_device over "0-9A-Za-z")
	if (getStr(d, "k126").empty()) putStr(d, "k126", randomLevelKey());

	w.setIntegerForKey("kCEK", 4);
	for (const auto& ck : kCoderOrder)
	{
		const GDNode* n = d.get(ck.key);
		switch (ck.kind)
		{
		case CK::Int: if (n) w.setIntegerForKey(ck.key, n->asInt()); break;
		case CK::Bool: if (n) w.setBoolForKey(ck.key, n->asBool()); break;
		case CK::Float: w.setFloatForKey(ck.key, n ? n->asFloat() : 0.f); break;
		case CK::Str: if (n) w.setStringForKey(ck.key, n->text); break;
		case CK::Dict:
			if (n && n->kind == GDNode::Kind::Dict) { w.setSubDictForKey(ck.key); GameToolbox::gdWriteDict(w, *n); w.stepOutOfSubDict(); }
			break;
		}
	}
}

// GJGameLevel::createWithCoder -> dataLoaded (2.2091 0x267a10): the keys into the members OpenDash models; every key
// is kept in _coderKeys for re-encoding
GJGameLevel* GJGameLevel::createWithCoder(const GameToolbox::GDNode& d)
{
	GJGameLevel* l = GJGameLevel::create();
	if (!l) return nullptr;
	l->_coderKeys = std::make_shared<GDNode>(d);
	l->_levelID = getInt(d, "k1");
	l->_levelName = getStr(d, "k2");
	l->_description = getStr(d, "k3");
	l->_levelString = getStr(d, "k4");
	l->_levelCreator = getStr(d, "k5");
	l->_playerID = getInt(d, "k6");
	l->_accountID = getInt(d, "k60");
	l->_officialSongID = getInt(d, "k8");
	l->_songID = getInt(d, "k45");
	l->_downloads = getInt(d, "k11");
	l->_isVerified = getBool(d, "k14");
	l->_version = getInt(d, "k16");
	l->_gameVersion = getInt(d, "k17");
	l->_attempts = getInt(d, "k18");
	l->_jumps = getInt(d, "k36");
	l->_normalPercent = static_cast<float>(getInt(d, "k19"));
	l->_practicePercent = static_cast<float>(getInt(d, "k20"));
	l->_levelType = getInt(d, "k21");
	l->_likes = getInt(d, "k22");
	l->_length = getInt(d, "k23");
	l->_dislikes = getInt(d, "k24");
	l->_demon = getBool(d, "k25");
	l->_stars = getInt(d, "k26");
	l->_featureScore = getInt(d, "k27");
	l->_auto = getBool(d, "k33");
	l->_recordString = getStr(d, "k34");
	l->_requiredCoins = getInt(d, "k37");
	l->_copiedID = getInt(d, "k42");
	l->_2P = getBool(d, "k43");
	l->_objects = getInt(d, "k48");
	l->_coinVerified[0] = getBool(d, "k61");
	l->_coinVerified[1] = getBool(d, "k62");
	l->_coinVerified[2] = getBool(d, "k63");
	l->_coins = getInt(d, "k64");
	l->_verifiedCoins = getBool(d, "k65");
	l->_starsRequested = getInt(d, "k66");
	l->_orbCompletion = getInt(d, "k71");
	l->_LDM = getBool(d, "k72");
	l->_lowDetailModeToggled = getBool(d, "k73");
	l->_dailyNumber = getInt(d, "k74");
	l->_epic = getInt(d, "k75");
	l->_demonDifficulty = getInt(d, "k76");
	l->_gauntlet = getBool(d, "k77");
	l->_editorTime = getInt(d, "k80");
	l->_editorTimeTotal = getInt(d, "k81");
	l->_favourite = getBool(d, "k82");
	l->_levelOrder = getInt(d, "k83");
	l->_folder = getInt(d, "k84");
	l->_chk = getInt(d, "k87");
	l->_isChkValid = getBool(d, "k89");
	l->_newNormalPercent2 = getInt(d, "k90");
	l->_timestamp = getInt(d, "k95");
	l->_songIDs = getStr(d, "k104");
	l->_capacityString = getStr(d, "k67");   // dataLoaded (2.2091): k67 -> +0x4f0
	l->_sfxIDs = getStr(d, "k105");
	l->_songSize = getInt(d, "k106");
	l->_bestTime = getInt(d, "k107");
	l->_bestPoints = getInt(d, "k108");
	l->_platformerSeed = getInt(d, "k111");
	l->_disableShake = getBool(d, "k112");
	l->_creatorControls = getStr(d, "k147");
	l->_controlsB64 = getStr(d, "k149");
	l->_controlsSource = getInt(d, "k150");
	l->_controlsFromCreator = getBool(d, "k153");
	l->_controlsClasses = getInt(d, "k155");
	return l;
}

std::string GJGameLevel::getUnpackedLevelString() const
{
	if (_levelString.empty()) return "";
	// an editor level's k4 is compressed by dataLoaded (levelType 2); a plain "kS38,..." string is returned as is
	if (_levelString.rfind("H4sI", 0) != 0 && _levelString.find(';') != std::string::npos) return _levelString;
	return decompressLvlStr(_levelString);
}
