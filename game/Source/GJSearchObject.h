#pragma once
#include <string>
#include <string_view>

#include "axmol/base/Object.h"

enum SearchType {
	kGJSearchTypeSearch = 0,
	kGJSearchTypeDownloaded = 1,
	kGJSearchTypeLiked = 2,
	kGJSearchTypeTrending = 3,
	kGJSearchTypeRecent = 4,
	kGJSearchTypeUsersLevels = 5,
	kGJSearchTypeFeatured = 6,
	kGJSearchTypeMagic = 7,
	kGJSearchTypeSends = 8,
	kGJSearchTypeMapPack = 9,
	kGJSearchTypeMapPackOnClick = 10,
	kGJSearchTypeAwarded = 11,
	kGJSearchTypeFollowed = 12,
	kGJSearchTypeFriends = 13,
	kGJSearchTypeUsers = 14,
	kGJSearchTypeLikedGDW = 15,
	kGJSearchTypeHallOfFame = 16,
	kGJSearchTypeFeaturedGDW = 17,
	kGJSearchTypeSimilar = 18,
	// The safe (DailyLevelPage::onTheSafe -> LevelBrowserLayer, 2.2091 FUN_1403eaf40): 21-23 in "time" mode (safe mode 2), 32-34 in
	// "vault" (0) / "uncompleted" (1), by daily / weekly / event. 21-23 = the bindings' DailySafe / WeeklySafe / EventSafe; 32-34 unnamed
	kGJSearchTypeDailySafe = 21,
	kGJSearchTypeWeeklySafe = 22,
	kGJSearchTypeEventSafe = 23,
	kGJSearchTypeSent = 27,
	kGJSearchTypeType32 = 32,
	kGJSearchTypeType33 = 33,
	kGJSearchTypeType34 = 34,
	kGJSearchTypeMyLevels = 98,
	kGJSearchTypeSavedLevels = 99,
	kGJSearchTypeFavouriteLevels = 100
};

// GJSearchObject (init gd-ida-decomp.cpp:275667-275718; create(type) :276032 = query "", diff/len "-",
// everything else 0). Field comments are the IDA byte offsets.
class GJSearchObject : public ax::Object {
public:
	SearchType _screenID = kGJSearchTypeSearch;   // +264
	std::string _searchQuery;                     // +268
	std::string _difficulty = "-";                // +272 getDifficultyStr: "-", "-1" N/A, "-2" demon, "-3" auto, "1,2,..."
	std::string _length = "-";                    // +276 getLengthStr: "-" or "0,1,..."
	int _page = 0;                                // +280
	bool _starFilter = false;                     // +284
	bool _noStarFilter = false;                   // +285
	bool _uncompletedFilter = false;              // +292
	bool _completedFilter = false;                // +293
	bool _featuredFilter = false;                 // +294
	bool _originalFilter = false;                 // +295
	bool _twoPlayerFilter = false;                // +296
	bool _coinsFilter = false;                    // +297
	bool _epicFilter = false;                     // +298
	bool _mythicFilter = false;                   // +299
	bool _legendaryFilter = false;                // +300
	int _demonFilter = 0;                         // +304
	int _songID = 0;                              // +312
	bool _customSongFilter = false;               // +316
	bool _songFilter = false;                     // +317
	int _searchMode = 0;                          // +320 (0 levels, 1 lists)
	int _folder = 0;                              // 2.2091 +0x1c4 m_folder
	// GJSearchObject::isLevelSearchObject 0x2709b0
	bool isLevelSearchObject() const
	{
		switch ((int)_screenID)
		{
		case 5: case 9: case 10: case 14: case 0x65: case 0x66: return false;
		default: return _searchMode == 0;
		}
	}

	static GJSearchObject* create(SearchType type);
	static GJSearchObject* create(SearchType type, std::string_view query);
	GJSearchObject* clone() const;

	// GJSearchObject::getKey 0x270180 -> getSearchKey 0x270440: the cache key of one page of results
	std::string getKey() const;
	// GameLevelManager::getDifficultyStr / getLengthStr (:268xxx)
	static std::string getDifficultyStr(bool na, bool easy, bool normal, bool hard, bool harder, bool insane, bool demon, bool autoLvl);
	static std::string getLengthStr(bool tiny, bool shrt, bool medium, bool lng, bool xl, bool plat);
};
