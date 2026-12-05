#pragma once

#include <functional>
#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "external/json.hpp"
namespace GameToolbox { struct GDNode; }

class GJGameLevel;
class GJSearchObject;
class GJUserScore;
struct GJMapPack;

// GJComment::create(CCDictionary*) (0x270a60): keys "~" separated
struct GJComment
{
	int levelID = 0;          // 1
	std::string text;         // 2 (url-safe base64)
	int userID = 0;           // 3
	int likes = 0;            // 4
	int commentID = 0;        // 6
	bool isSpam = false;      // 7
	int accountID = 0;        // 8
	std::string age;          // 9
	int percent = 0;          // 10
	int modBadge = 0;         // 11
	bool isFriend = false;    // 13 (+0x1c4): CommentCell's friend icon
	long long uploadTime = 0; // 15 (+0x1d4): a unix time; CommentOptionsPopup shows it as the date when > 0
	// +0x1cc: the list type of the request (createAndGetCommentsFull 0x23d680: the key's type, 1 for account posts);
	// key 14 == 6 makes it 3. CommentCell / CommentOptionsPopup branch on 3, 4 and 5.
	int commentType = 0;
	unsigned char r = 255, g = 255, b = 255;   // 12 "r,g,b" (only with a badge)
	std::string userName;
	std::shared_ptr<GJUserScore> user;   // the ":"-separated user section
	bool hasLevelID = false;             // +0x1c8: key 1 != 0 (GJComment::create 0x270a60)
	bool commentDeleted = false;         // GD m_commentDeleted: set once the comment's delete was sent (CommentCell)

};

// GJLevelList::create(CCDictionary*) (gd-ida-decomp.cpp:286004-286105), getGJLevelLists.php keys
struct GJLevelList
{
	int listID = 0;              // 1
	std::string name;            // 2
	std::string description;     // 3 (base64)
	int version = 0;             // 5
	int difficulty = -1;         // 7
	int downloads = 0;           // 10
	int likes = 0;               // 14
	bool featured = false;       // 19
	int uploadDate = 0;          // 28
	int updateDate = 0;          // 29
	int accountID = 0;           // 49
	std::string userName;        // 50
	std::vector<int> levels;     // 51 (comma separated)
	int reward = 0;              // 55 (diamonds)
	int rewardCount = 0;         // 56 (levels needed)
	bool favourite = false;      // +328
	// a created list (My Lists): levelType 2 (+0x248, save key k21), kept in LLM_03. coder = every key as loaded, written back
	int listType = 0;
	int folder = 0;              // +0x170 (no save key in encodeWithCoder 0x273d70)
	bool uploaded = false;       // +0x18b k15
	std::shared_ptr<GameToolbox::GDNode> coder;

};

// The part of GD's GameLevelManager the online screens use: getOnlineLevels (gd-ida-decomp.cpp:283897) with its 3600 s
// result cache, downloadLevel, the user-name table and the saved (downloaded) levels.
namespace GameToolbox { struct GDNode; }

class GameLevelManager
{
public:
	static GameLevelManager* getInstance();

	std::map<int, std::string> _folderNames[2];

	struct PageInfo
	{
		int total = 0, offset = 0, count = 0;
	};
	struct StoredResult
	{
		std::vector<GJGameLevel*> levels;
		std::vector<std::shared_ptr<GJLevelList>> lists;    // search mode 1 (getLevelLists)
		std::vector<std::shared_ptr<GJUserScore>> users;   // search type 14 (getUsers)
		std::vector<std::shared_ptr<GJMapPack>> packs;     // search type 9 (getGJMapPacks21)
		PageInfo page;
		double time = 0.0;
	};

	// LevelManagerDelegate (one at a time, like GD's m_levelManagerDelegate)
	struct LevelManagerDelegate
	{
		virtual ~LevelManagerDelegate() = default;
		virtual void loadLevelsFinished(const StoredResult& result, const std::string& key) = 0;
		virtual void loadLevelsFailed(const std::string& key) = 0;
	};
	LevelManagerDelegate* _levelManagerDelegate = nullptr;

	struct LevelDownloadDelegate
	{
		virtual ~LevelDownloadDelegate() = default;
		virtual void levelDownloadFinished(GJGameLevel* level) = 0;
		virtual void levelDownloadFailed(int response) = 0;
	};
	LevelDownloadDelegate* _levelDownloadDelegate = nullptr;

	struct CommentResult
	{
		std::vector<GJComment> comments;
		PageInfo page;
		double time = 0.0;
	};
	struct CommentDelegate
	{
		virtual ~CommentDelegate() = default;
		virtual void loadCommentsFinished(const CommentResult& result, const std::string& key) = 0;
		virtual void loadCommentsFailed(const std::string& key) = 0;
	};
	CommentDelegate* _commentDelegate = nullptr;
	// getCommentKey (:265434): "comment_%i_%i_%i_%i" (id, page, mode, type)
	static std::string getCommentKey(int id, int page, int mode, int type);
	// getLevelComments (:281731): getGJComments21.php (type 1: getGJCommentHistory.php)
	void getLevelComments(int id, int page, int total, int mode, int type, bool smallMode);
	const CommentResult* getStoredLevelComments(const std::string& key) const;
	void resetCommentTimersForLevelID(int id, int type);
	// getAccountComments (2.209 0x23ac00; getGJAccountComments20.php, "&accountID=%i&page=%i&total=%i&secret="): profile posts,
	// stored under "a_%i_%i" (accountID, page) and delivered to _commentDelegate like getLevelComments.
	void getAccountComments(int accountID, int page, int total);
	static std::string getAccountCommentKey(int accountID, int page);   // "a_%i_%i"
	void resetCommentTimersForAccountID(int accountID);                // GD 0x23de00: drops a_%i_* pages

	// CommentUploadDelegate (GD CommentUploadDelegate: vtable slot 0 finished, slot 1 failed, slot 2 deleteFailed).
	// id = levelID for a level comment, accountID for an account post (GD passes the same value to both).
	enum class CommentError { Failed = 0, Banned = 1 };   // "-1" / "-10" or "temp_..." (onUploadCommentCompleted 0x23ed90)
	struct CommentUploadDelegate
	{
		virtual ~CommentUploadDelegate() = default;
		virtual void commentUploadFinished(int id) = 0;
		virtual void commentUploadFailed(int id, CommentError error) = 0;
		virtual void commentDeleteFailed(int id, int commentID) = 0;   // 0x2407f0: id = own accountID for cType 1
	};
	CommentUploadDelegate* _commentUploadDelegate = nullptr;

	// uploadComment (2.209 0x23c070): a level comment or an account post (request details in the .cpp).
	// Returns false when that key is already in flight ("c_%i" / "acc_comment").
	bool uploadLevelComment(int levelID, const std::string& text, int percent);
	bool uploadAccountComment(const std::string& text);
	static std::string getPostCommentKey(int levelID);   // "c_%i"
	static constexpr const char* kAccountPostKey = "acc_comment";

	// makeTimeStamp / getTimeLeft (GD client cooldown): seconds left before the key may be used again (0 = free).
	void makeTimeStamp(const std::string& key);
	int getTimeLeft(const std::string& key, float seconds) const;
	bool isUploadInFlight(const std::string& key) const;

	// deleteComment (0x240290): cType 0 -> deleteGJComment20.php "&levelID=<levelID>", cType 1 -> deleteGJAccComment20.php
	// "&cType=1&targetAccountID=<levelID>" (accountID). Key "delcomment_<levelID>_<commentID>_<cType>"; "-1" -> commentDeleteFailed.
	void deleteComment(int commentID, int cType, int levelID);
	void deleteLevelComment(int levelID, int commentID) { deleteComment(commentID, 0, levelID); }
	void deleteAccountComment(int accountID, int commentID) { deleteComment(commentID, 1, accountID); }

	// bulk delete (0x240b30; deleteGJComments.php "&cType=%i&items=<commentID,levelID>;..."). The items are
	// {cType, commentID, levelID} rows (the caller 0x3d3e60 passes the first row's cType as cType).
	struct CommentDeleteItem { int cType = 0; int commentID = 0; int levelID = 0; };
	void deleteComments(int cType, const std::vector<CommentDeleteItem>& items, std::function<void(bool ok)> done);

	// likeItem (:283182), rateStars (:280366), rateDemon (:280664), reportLevel: fire-and-forget, each
	// remembered locally so a repeat is silently ignored (hasLikedItemFullCheck / hasRatedLevelStars ...)
	void likeItem(int type, int itemID, bool like, int special);
	bool hasLikedItem(int type, int itemID, int special) const;
	bool rateStars(int levelID, int stars);
	bool rateDemon(int levelID, int rating, bool mod);
	void reportLevel(int levelID);
	bool hasReportedLevel(int levelID) const;

	// rs (gen_random 10) and chk = base64EncodeEnc(sha1_hex(raw), key)
	static std::string genRandom(int n);
	static std::string makeChk(const std::string& raw, const char* xorKey);

	void getOnlineLevels(GJSearchObject* search);
	const StoredResult* getStoredOnlineLevels(const std::string& key) const;
	void resetTimerForKey(const std::string& key);

	// downloadLevel (2.2091 0x231c00): "&dailyID=%i" added for a positive id with dailyID > 0; ids -1 / -2 / -3 = current daily / weekly /
	// event level, saved by processOnDownloadLevelCompleted (0x232220), whose daily id raises the active id.
	void downloadLevel(int levelID, int dailyID = 0);
	bool isDownloading(int levelID) const { return _downloading.contains(levelID); }

	// ---- daily / weekly / event (2.2091 GameLevelManager +0x3b8..+0x404, GLM_10/11/17/23..28)
	// type 0 daily, 1 weekly, 2 event. timeLeft = the unix second the next level appears (now + the reply's seconds).
	struct DailyState { int timeLeft = 0; int id = 0; int active = 0; };   // +0x3b8/+0x3bc/+0x3c0 (+0xc per type)
	DailyState _daily[3];
	// getGJContentStatus.php (0x2313d0 / reply 0x2316e0): newest daily, weekly, event, gauntlet ids (+0x3dc..+0x3e8) and a fifth (+0x3ec);
	// seen ids (+0x3f4..+0x400, GLM_24..27) light CreatorLayer's badges while lower. +0x404 (GLM_28): seen ids seeded; +0x3f0: reply arrived.
	int _contentStatus[5] = {0, 0, 0, 0, 0};
	int _contentSeen[4] = {0, 0, 0, 0};
	bool _contentSeenSeeded = false;
	bool _contentStatusLoaded = false;
	// GJDailyLevelDelegate (+0x370): slot 0 dailyStatusFinished(type), slot 1 dailyStatusFailed(type, error) - error 3 = "-2"
	struct GJDailyLevelDelegate
	{
		virtual ~GJDailyLevelDelegate() = default;
		virtual void dailyStatusFinished(int type) = 0;
		virtual void dailyStatusFailed(int type, int error) = 0;
	};
	GJDailyLevelDelegate* _dailyDelegate = nullptr;
	std::function<void()> _contentStatusDelegate;   // +0x620 (CreatorLayer +0x1a8, vtable slot 0)
	// getGJDailyLevelState (0x25f690): POST getGJDailyLevel.php "&secret=..&type=%i&chk=<rand 5><b64enc(check value,59182)>",
	// one request per type at a time ("daily_state" / "weekly_state" / "event_state")
	bool getGJDailyLevelState(int type);
	void getContentStatus();                       // 0x2313d0: getGJContentStatus.php "&secret=..&special=1"
	GJGameLevel* getSavedDailyLevel(int dailyID) const;   // 0x2207e0: GLM_10["%i"]
	GJGameLevel* saveDailyLevel(GJGameLevel* level);      // saveLevel (0x2209a0), the dailyID > 0 branch
	void cleanupDailyLevels();                    // 0x224050 (on save)
	const std::map<int, GJGameLevel*>& getDailyLevels() const { return _dailyLevels; }
	// GameManager +0x3a0 - +0x3a4 (GameManager::init 0x2764a2): (int)(rand() / 32767 * 1e6 + floorf(userID / 10000)),
	// sent with the daily / reward requests and echoed by the server
	static int sessionCheckValue();
	// FUN_25fa30: genRandom(5) + ZipUtils::base64EncodeEnc("%i" sessionCheckValue, "59182") - the daily "chk" / "rchk"
	static std::string randomCheck();

	// GD GJOnlineRewardDelegate
	struct GJOnlineRewardDelegate
	{
		virtual ~GJOnlineRewardDelegate() = default;
		virtual void onlineRewardStatusFinished(std::string key) = 0;
		virtual void onlineRewardStatusFailed() = 0;
	};
	GJOnlineRewardDelegate* _onlineRewardDelegate = nullptr;
	// 0x25be60; false while one is in flight
	bool getGJSecretReward(const std::string& rewardKey);

	// Saved levels (GameLevelManager m_onlineLevels): the latest copy of every level seen online,
	// merged with the downloaded level string and the local progress.
	GJGameLevel* getSavedLevel(int levelID) const;
	GJGameLevel* saveLevel(GJGameLevel* level);

	// persistence of the saved levels (OnlineLevels.json) and their local management
	void loadLevelsFromDisk();
	void saveLevelsToDisk();
	std::vector<GJGameLevel*> getSavedLevels(bool favouritesOnly, int folder) const;
	// getFolderName 0x224660 / SetFolderPopup::setTextPopupClosed: the names of the saved (+0x3a0) and created (+0x3a8)
	// level folders. Kept in OpenDash's saved levels file
	std::string getFolderName(int folder, bool created) const;
	void setFolderName(int folder, bool created, const std::string& name);
	// the k3 description: URL-safe base64 (ZipUtils::base64URLEncode / base64URLDecode)
	static std::string decodeDescription(std::string b64);
	static std::string encodeDescription(const std::string& raw);
	// GameLevelManager::createNewLevel (2.2091 0x21bff0): levelType 2, editable, creator = player name, first free "Unnamed %i" (0..999,
	// LocalLevelManager::getAllLevelsInDict), fresh k126 key, inserted at the front of LocalLevelManager's levels
	GJGameLevel* createNewLevel();
	// GD createNewLevelList 0x21cb30: a local list, the first free "Unnamed %i", at the front of LLM_03
	std::shared_ptr<GJLevelList> createNewLocalList();
	class GJSearchObject* _lastBrowserSearch = nullptr;   // +0x4f8 (GD keeps its key), retained
	bool _newLevelBack = false;                           // +0x540: the next back goes to a plain My Levels
	// GameLevelManager::deleteLevel (0x21c870), levelType 2: removed from LocalLevelManager's levels
	void deleteLevel(GJGameLevel* level);
	void deleteSavedLevel(int levelID);
	void moveSavedLevel(int levelID, bool toTop);
	// PlayLayer: a new best / completion of a saved online level or of a main level
	void onLevelProgress(GJGameLevel* level);

	// GameLevelManager::getMainLevel (gd-ida-decomp.cpp:261918): cached per id; a cache hit refreshes the static data from
	// LevelTools::getLevel and keeps the progress (persisted in MainLevels.json).
	GJGameLevel* getMainLevel(int levelID, bool dontGetLevelString);
	void saveMainLevelsToDisk();

	// account Load (GJAccountManager::onSyncAccountCompleted): GameLevelManager::dataLoaded's GLM_01 (main) and
	// GLM_03 (saved) merges, then GameManager::recountUserStats (stars "6", moons "28", demons "5")
	void loadCloudLevels(const GameToolbox::GDNode& root);
	void recountUserStats(const std::string& starsList, const GameToolbox::GDNode& root);
	// GameLevelManager::updateLevelRewards (:270691): completion / star / demon bookkeeping, pending -> real
	// user coins (checkCoinsForLevel) and owed orbs for a refreshed saved level
	void updateLevelRewards(GJGameLevel* level);

	void storeUserName(int userID, int accountID, const std::string& name);
	std::string userNameForUserID(int userID) const;
	// tryGetUsername (2.2081 0x146070): accountID -> userID (the 0x210 dictionary) -> name; "-" when unknown or 0
	std::string tryGetUsername(int accountID) const;
	int accountIDForUserID(int userID) const;

	// ---- 2.2091 death tracker: the server's death data per level (read-only - OpenDash never uploads)
	// GameLevelManager::getDeathData (Android 0x8360cc): POST getGJDeathData.php "&levelID&levelVersion[&refresh=1]"
	void getDeathData(int levelID, int levelVersion, bool refresh);
	void forceDeathDataRefetch(int levelID, int levelVersion);       // 0x84fa98
	void evictDeathDataCache(int levelID);                           // 0x84f688
	bool isDeathDataFetched(int levelID) const { return _deathFetched.contains(levelID); }   // 0x8354f0
	std::string getDeathDisplayData(int levelID) const;              // 0x81316c
	int getDeathDataVersion(int levelID) const;                      // 0x813b34
	// applyDeathBlob (0x85841c): "<a>;<b>;<compressed blob>" -> the blob (kept when it holds '|') and b as its version;
	// returns a (GJGameLevel +0x6d4)
	int applyDeathBlob(int levelID, const std::string& response);
	// clearDeathDataInstances (0x8135f4): every loaded copy of the level (saved / online / local) - tracker or markers
	void clearDeathDataInstances(GJGameLevel* level, bool markers);

private:
	std::map<int, std::string> _deathDisplay;   // +0x140
	std::map<int, int> _deathVersions;          // +0x168
	std::set<int> _deathFetched;                // +0x190
	std::set<int> _deathRequests;               // the active "GetDeathData_%i" downloads
	void handleLevelsResponse(const std::string& key, const std::string& response, bool filterNames = false);
	void handleUsersResponse(const std::string& key, const std::string& response);
	void handleListsResponse(const std::string& key, const std::string& response);
	void handleMapPacksResponse(const std::string& key, const std::string& response);
	static std::string specialFilters(GJSearchObject* s);

	std::map<std::string, StoredResult> _stored;
	std::set<std::string> _activeLists;
	std::set<int> _downloading;
	std::map<int, GJGameLevel*> _saved;
	std::map<int, GJGameLevel*> _dailyLevels;   // GLM_10 m_dailyLevels, keyed by the daily id
	std::set<int> _dailyStateActive;           // the "*_state" downloads in flight
	bool _contentStatusActive = false;          // "content_status" in flight
	bool _secretRewardActive = false;
	void mergeSavedLevel(GJGameLevel* old, GJGameLevel* level);
	std::map<int, GJGameLevel*> _mainLevels;
	bool _mainLevelsLoaded = false;
	// orb / np2 = GJGameLevel m_orbCompletion / m_newNormalPercent2 (savePercentage)
	struct MainProgress { float normal = 0.f, practice = 0.f; int attempts = 0, jumps = 0, orb = 0, np2 = 0; nlohmann::json dt; nlohmann::json controls; };
	std::map<int, MainProgress> _mainProgress;   // read from MainLevels.json before the level is created
	std::map<int, std::pair<int, std::string>> _userNames;
	std::map<std::string, CommentResult> _storedComments;
	std::set<std::string> _activeComments;
	std::set<std::string> _activeUploads;               // pending uploads (GD dict entry keyed by the post key)
	std::map<std::string, double> _timeStamps;          // makeTimeStamp / getTimeLeft (GD client timers)
	void resetCommentKey(const std::string& key);       // GD resetTimerForKey for comment keys
	CommentResult parseCommentResponse(const std::string& body, int id, bool accountPosts, int commentType);
	bool postComment(bool accountPost, int levelID, int percent, const std::string& text);

};
