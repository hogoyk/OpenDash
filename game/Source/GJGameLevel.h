#pragma once
#include <memory>
#include <string>
#include <string_view>

class GJGameLevel;
namespace GameToolbox { struct GDNode; class DSWriter; }

class GJGameLevel { 
public:

	// Every member starts at zero / empty. Online keys are GJGameLevel::create's response keys, kNN the save keys of
	// encodeWithCoder.

	// identity (online keys 1, 5, 6, 30; k1, k16, k6, k60, k42) and the owner
	int _levelID = 0, _version = 0, _playerID = 0, _accountID = 0, _copiedID = 0;
	// stats of the level page: keys 10, 14, 16, 11 and the length 15
	int _downloads = 0, _likes = 0, _dislikes = 0, _setCompletes = 0, _length = 0;
	// keys 18, 19, 42, 43, 41, 39
	int _stars = 0, _featureScore = 0, _epic = 0, _demonDifficulty = 0, _dailyNumber = 0, _starsRequested = 0;
	int _difficultyDenominator = 0, _difficultyNumerator = 0;   // keys 8 / 9
	int _gameVersion = 0, _coins = 0, _objects = 0;             // keys 13, 37, 45
	int _editorTime = 0, _editorTimeTotal = 0;                  // keys 46, 47
	int _musicID = 0;                                           // the official track in use
	int _songID = 0, _officialSongID = 0;                       // keys 35, 12 (k45, k8)
	int _safeDailyID = 0;   // +0x584 (online key 65): the daily / weekly / event id of a safe list's level
	// +784 m_timestamp: the level's play length in ticks (online key 57; Dash 21940 - LevelTools::getLevel :121074).
	// PlayLayer::getCurrentPercent uses it when > 0
	int _timestamp = 0;
	// OpenDash-only: the metadata came from a download response parsed with key 57 (the timestamp)
	bool _timestampFetched = false;
	bool _favourite = false;    // k82 (onFavorite)
	int _levelOrder = 0;        // k83 (move to top / bottom; saved levels sort descending)
	int _folder = 0;            // k84 (SetFolderPopup)

	// best progress: the shown percentages, then +504 m_orbCompletion (IDA setter "setNewNormalPercent"): best
	// normal-mode % orbs are paid on (GameStatsManager::awardCurrencyForLevel); +516 m_newNormalPercent2 the
	// personal-best companion. Both only grow (savePercentage).
	float _normalPercent = 0.f, _practicePercent = 0.f;
	int _orbCompletion = 0, _newNormalPercent2 = 0;

	// Main-level fields (LevelTools::getLevel, gd-ida-decomp.cpp:120696): +348 m_difficulty (GJDifficulty 1 easy .. 6 demon), +728 m_requiredCoins,
	// +760 m_levelType (1 = local / main level), stats LevelPage::onInfo shows (+436 m_attempts, +448 m_jumps).
	int _difficulty = 0, _requiredCoins = 0, _levelType = 0, _attempts = 0, _jumps = 0;

	// flags (keys 25, 17, 38, 44, 31)
	bool _auto = false, _demon = false, _verifiedCoins = false, _gauntlet = false, _2P = false;
	bool _LDM = false;                     // +408 (k72 / download key 40): the level has Low Detail (key 103) objects
	bool _lowDetailModeToggled = false;    // +409 (k73): Low Detail Mode on for this level (GameLevelOptionsLayer)
	bool _disableShake = false;            // +410 (k112): Disable Shake (GameLevelOptionsLayer)

	// text: keys 2 (name), 3 (description), 4 (level string), 28 / 29 (upload / update age), 26 (record string)
	std::string _levelName{}, _description{}, _levelString{}, _uploadDate{}, _updateDate{}, _recordString{};
	std::string _levelCreator{};
	std::string _XORPassword{};   // key 27 decoded: the copy password ("0" no copying, "1" free copy)
	// m_capacityString (2.2091 +0x4f0): server key 36 (GJGameLevel::create 0x261d00 -> 0x2183b0), save key k67 (written
	// with k4, encodeWithCoder 0x2690c0). PlayLayer::setupHasCompleted hands it to GJBaseGameLayer::updateLayerCapacity.
	std::string _capacityString{};
	// GD 2.2 multi-asset levels (+0x4d0 m_songIDs / +0x4f0 m_sfxIDs / +0x510 m_songSize; online keys 52 / 53 / 54, GJGameLevel::create
	// @ 0x16ae30; save keys k104 / k105 / k106): comma-separated ids; the size goes to CustomSongWidget::updateWithMultiAssets.
	std::string _songIDs{};
	// ---- 2.2091 Death Tracker (GJGameLevel +0x600..+0x6f0, Android build; save keys k133-k146, k151, k152 in
	// GJGameLevel::encodeWithCoder 0x8560d0 / dataLoaded 0x83d08c). DeathTracker.cpp holds the functions.
	struct DeathData
	{
		int version = 0;             // +0x600 k133 (recordDeath / a marker cell bump sets 2; 0 = nothing saved)
		std::string buckets;         // +0x608 k134 "pct,count,..." normal-mode deaths per percent (dtBumpBucket)
		std::string runs;            // +0x620 k135 "from,to,count,..." start-pos runs (dtBumpRun)
		std::string sessionOrder;    // +0x638 k136 this session's normal deaths in order, "p" / "pxN" (dtAppendOrder)
		std::string sessionRuns;     // +0x650 k137 this session's start-pos runs "from,to,..."
		int sessionStart = 0;        // +0x668 k138 (time(0) the session began)
		int sessionLast = 0;         // +0x66c k139 (time(0) of the last activity)
		int sessionPlaytime = 0;     // +0x670 k142 (seconds, addPlaytime)
		int totalPlaytime = 0;       // +0x674 k143
		int k145 = 0;                // +0x678 k145
		std::string sessionLog;      // +0x680 the earlier sessions, "start:order:runs:playtime:best|..." (newest first)
		std::string sessionLogZ;     // +0x698 k146 the log compressed (ZipUtils) - what is saved
		bool sessionLogDirty = false;// +0x6b0 (encodeWithCoder recompresses)
		std::string markerCells;     // +0x6b8 k140 the death-marker cells "x,y,count,pct,..." (dtSetCells)
		bool dirty = false;          // +0x6d0 k141
		int k151 = 1000;             // +0x6d4 (saved as 1000 - it)
		// k152 "version,count,<compressed blob>": the server's death data for the level (GameLevelManager::getDeathData)
		int globalVersion = 0;       // +0x6d8
		int globalCount = 0;         // +0x6dc
		std::string globalBlob;      // +0x6e0
	} _deathData;
	std::string _sfxIDs{};
	int _songSize = 0;

	// GD 2.2091 platformer controls (dataLoaded / encodeWithCoder): k149 shipped LevelControlConfig (+0x718, URL-safe base64), k150 source
	// (+0x730, 1 = custom), k153 (+0x734) creator-controls flag, k155 (+0x738) kept classes, k147 (+0x6f8) creator string ("Apply Creator Controls").
	std::string _controlsB64{};
	int _controlsSource = 0;
	bool _controlsFromCreator = false;
	int _controlsClasses = 0;
	std::string _creatorControls{};

	// Expects RobTop like string. If it not, nullptr gets returned.
	static GJGameLevel* createWithResponse(std::string_view backendResponse);   // GJGameLevel::create(dict, download)
	static GJGameLevel* createWithMinimumData(std::string levelName, std::string levelCreator, int levelID);
	static GJGameLevel* create();

	// ZipUtils::decompressString / compressString on a level string (compress ignores the id)
	static std::string decompressLvlStr(std::string compressedLvlStr);
	static std::string compressLvlStr(std::string decompressedLvlStr, int levelID);

	// The level's music file: the custom song (MusicDownloadManager::pathForSong) when the level uses
	// one, "" if that song isn't downloaded (GD then plays the level silently), else the official track.
	std::string getAudioPath() const;
	// the web build: fetch the song this level ships with while its page is on screen, so Play does not wait for it
	void prefetchSong() const;

	// GJGameLevel::getNormalPercent (:270993)
	int getNormalPercent() const { return (int)_normalPercent; }
	// GJGameLevel::savePercentage (:284620-284704)
	void savePercentage(int percent, bool practice);
	// GD 2.2 platformer records (2.2081 +0x514 m_bestTime, +0x548 m_bestPoints, +0x578 m_platformerSeed; save keys k107 /
	// k108 / k111, GJGameLevel::dataLoaded 0x16dec0) and the stats checksum (+0x320 m_chk, +0x324 m_isChkValid)
	int _bestTime = 0;          // ms
	int _bestPoints = 0;
	int _platformerSeed = 0;
	int _chk = 0;
	bool _isChkValid = false;
	// +0x2dc m_isVerified (save key k14; an editor level beaten in normal mode with its coins verified: levelComplete
	// :401300) and +0x3c4 / +0x3d0 / +0x3dc m_first/second/thirdCoinVerified (a user coin picked up on that run)
	bool _isVerified = false;
	// +0x34b the level's check box in a browser, +0x34c the browser has a selection strip (loadLevelsFinished 0x3e6010
	// sets both for the levels of a page). Not saved.
	bool _selected = false;
	bool _selectable = false;
	bool _coinVerified[3] = {};
	// GJGameLevel::areCoinsVerified (2.2081 0x16d7c0): every user coin of the level verified (none = verified)
	bool areCoinsVerified() const { return _coins <= 0 || (int)_coinVerified[0] + (int)_coinVerified[1] + (int)_coinVerified[2] >= _coins; }
	// GJGameLevel::saveNewScore (2.2081 0x16d230): a finished platformer run's time (ms, points = false) or points becomes
	// the record when it beats the old one (a lower time / more points; 0 = none yet) or `force`; true when it did
	bool saveNewScore(int score, bool points, bool force = false);
	// GJGameLevel::getCoinKey (:269911): "%i_%i" (levelID, coin 1..3) for main / local levels
	std::string getCoinKey(int coin) const;

	// GD's level coder: GJGameLevel::encodeWithCoder (2.2091 0x2690c0) / dataLoaded (0x267a10). _coderKeys keeps every key
	// the level was decoded with; the modelled members are copied in before encoding, so it re-encodes as GD would.
	std::shared_ptr<GameToolbox::GDNode> _coderKeys;
	void encodeWithCoder(GameToolbox::DSWriter& w);
	// a coder key OpenDash has no member for (the editor's save writes them: k47, k15, kI1..kI3, k91 ...): set / read in
	// _coderKeys, the kind as encodeWithCoder writes it
	void setCoderInt(const char* key, int v);
	void setCoderBool(const char* key, bool v);
	void setCoderFloat(const char* key, float v);
	void setCoderStr(const char* key, const std::string& v);
	int coderInt(const char* key, int def = 0) const;
	bool coderBool(const char* key) const;
	float coderFloat(const char* key, float def = 0.f) const;
	std::string coderStr(const char* key) const;
	static GJGameLevel* createWithCoder(const GameToolbox::GDNode& dict);
	// GJGameLevel::getLengthKey / the editor's level string: the decompressed level string ("" if none)
	std::string getUnpackedLevelString() const;
	// GJGameLevel::copyLevelInfo (2.2091 0x267010): a clone's copy of `from` (EditLevelLayer.cpp, next to its users)
	void copyLevelInfo(GJGameLevel* from);

};
