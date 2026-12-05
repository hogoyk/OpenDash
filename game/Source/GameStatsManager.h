#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

#include "axmol/base/RefPtr.h"

#include "AchievementManager.h"
#include "GJGameLevel.h"
#include "GameManager.h"

class GJRewardItem;

// GameStatsManager / UGVs / AchievementManager parts in the GameManager save: gsm_stat_ coin_ ucoin_ (+448 GS_3) pcoin_ (+452) cl_ (+444)
// mcs/ocs/gcs/tcs_ os/ts_ gds/tds_ <ck>, ugv_, ach_. Not ported: challenges / paths, +404 cache byte.
namespace GameStatsManager
{
	inline void save() { GameManager::getInstance()->save(); }
	// m_skipIncrementChallenge: on while registerRewardsFromItem pays a chest (no "14" -> "22" mirror)
	inline bool skipIncrementChallenge = false;

	inline int getStat(const std::string& key) { return GameManager::getInstance()->get<int>("gsm_stat_" + key); }

	inline void setStat(const std::string& key, int value)
	{
		GameManager::getInstance()->set<int>("gsm_stat_" + key, value);
		AchievementManager::checkStatAchievement(key);
	}

	// GameStatsManager::incrementStat (gd-ida-decomp.cpp:355252-355300; 1-arg overload :355316). "14" (orbs) is mirrored into "22" while
	// m_skipIncrementChallenge (2.2091 0x2da460) is false (true only in registerRewardsFromItem); "13" (diamonds) into "29" always.
	inline void incrementStat(const std::string& key, int amount = 1, bool doSave = true)
	{
		std::string k = key;
		int n = 0;
		do
		{
			while (true)
			{
				if (amount)
					setStat(k, getStat(k) + amount);
				else
					AchievementManager::checkStatAchievement(k);
				n = std::atoi(k.c_str());
				if (n == 14 && !skipIncrementChallenge) { k = "22"; continue; }
				break;
			}
			k = "29";
		} while (n == 13);
		if (doSave) save();
	}

	inline bool hasSecretCoin(const std::string& key) { return GameManager::getInstance()->get<bool>("gsm_coin_" + key); }

	// GameStatsManager::storeSecretCoin: returns false if it was already stored
	inline bool storeSecretCoin(const std::string& key, bool doSave = true)
	{
		if (hasSecretCoin(key))
			return false;
		GameManager::getInstance()->set<bool>("gsm_coin_" + key, true);
		if (doSave) save();
		return true;
	}

	// GameStatsManager::hasUserCoin / storeUserCoin (:342472-342650, dict +448 "GS_3") and
	// hasPendingUserCoin / storePendingUserCoin (dict +452)
	inline bool hasUserCoin(const std::string& key) { return GameManager::getInstance()->get<bool>("gsm_ucoin_" + key); }
	inline bool hasPendingUserCoin(const std::string& key) { return GameManager::getInstance()->get<bool>("gsm_pcoin_" + key); }
	inline void storeUserCoin(const std::string& key, bool doSave = true)
	{
		GameManager::getInstance()->set<bool>("gsm_ucoin_" + key, true);
		if (doSave) save();
	}
	inline void storePendingUserCoin(const std::string& key, bool doSave = true)
	{
		GameManager::getInstance()->set<bool>("gsm_pcoin_" + key, true);
		if (doSave) save();
	}
	inline void removePendingUserCoin(const std::string& key, bool doSave = true)
	{
		GameManager::getInstance()->set<bool>("gsm_pcoin_" + key, false);
		if (doSave) save();
	}

	// GameStatsManager::getCollectedCoinsForLevel (:342657): secret coins 1..3 of the level
	inline int getCollectedCoinsForLevel(GJGameLevel* l)
	{
		int n = 0;
		for (int i = 1; i <= 3; i++)
			n += hasSecretCoin(l->getCoinKey(i)) ? 1 : 0;
		return n;
	}

	// GameStatsManager::checkCoinsForLevel (:355373-355410): once the level's coins are verified, every
	// pending coin becomes a real user coin (+ stat "12" the first time) and leaves the pending dict.
	inline void checkCoinsForLevel(GJGameLevel* l, bool doSave = true)
	{
		if (l->_coins <= 0 || !l->_verifiedCoins)
			return;
		bool changed = false;
		for (int i = 1; i <= 3; i++)
		{
			const std::string k = l->getCoinKey(i);
			if (!hasPendingUserCoin(k))
				continue;
			if (!hasUserCoin(k))
			{
				storeUserCoin(k, false);
				incrementStat("12", 1, false);
			}
			removePendingUserCoin(k, false);
			changed = true;
		}
		if (changed && doSave) save();
	}

	// GJBaseGameLayer::hasUniqueCoin (:420798-420865; PC 0x216700): "collected before", by LEVEL type: editor (levelType 2) ->
	// m_first/second/thirdCoinVerified (not ported: false); main (1) -> hasSecretCoin; else hasUserCoin || hasPendingUserCoin.
	inline bool hasUniqueCoin(GJGameLevel* l, bool editor, int coinIndex)
	{
		if (!l || editor || l->_levelType == 2)
			return false;
		const std::string k = l->getCoinKey(coinIndex);
		if (l->_levelType == 1)
			return hasSecretCoin(k);
		return hasUserCoin(k) || hasPendingUserCoin(k);
	}

	// 0x2e9470: bought, or in an unlocked chest. (12, 4) = Master Emblem
	bool isItemUnlocked(int type, int key);

	// GameStatsManager::isItemEnabled / toggleEnableItem: switch items (12/17 Practice Music Sync) in the stats dictionary (+0x378).
	// No shop here, so 12/17 counts as bought (practiceMusicSyncUnlocked)
	inline bool isItemEnabled(int type, int key) { return GameManager::getInstance()->get<bool>("gsm_enabled_" + std::to_string(type) + "_" + std::to_string(key)); }
	inline void toggleEnableItem(int type, int key, bool on)
	{
		GameManager::getInstance()->set<bool>("gsm_enabled_" + std::to_string(type) + "_" + std::to_string(key), on);
	}
	inline bool practiceMusicSyncUnlocked() { return true; }
	// item (12, 16) the Music Customizer (SongInfoLayer's Menu / Practice music toggles): no shop either - it counts as bought
	inline bool musicCustomizerUnlocked() { return true; }

	inline bool getUGV(const std::string& key) { return GameManager::getInstance()->get<bool>("ugv_" + key); }

	inline void setUGV(const std::string& key, bool value)
	{
		auto gm = GameManager::getInstance();
		gm->set<bool>("ugv_" + key, value);
		gm->save();
	}

	inline bool isAchievementEarned(const std::string& id) { return GameManager::getInstance()->get<bool>("ach_" + id); }

	inline void reportAchievement(const std::string& id)
	{
		auto gm = GameManager::getInstance();
		gm->set<bool>("ach_" + id, true);
		gm->save();
	}

	// ---- level keys (the completed-levels dict) --------------------------------------------------------
	inline bool isDaily(GJGameLevel* l) { return l->_dailyNumber > 0; }   // GJGameLevel +560 m_dailyID > 0

	// GameStatsManager::getLevelKey (:353581 / :353640): "d_" daily, "g_" gauntlet, "c_" (levelType != 1),
	// "n_" (main) + the LEVEL id (also for a daily - only the star / demon keys use the daily id)
	inline std::string getLevelKey(GJGameLevel* l)
	{
		const char* p = isDaily(l) ? "d_" : l->_gauntlet ? "g_" : l->_levelType != 1 ? "c_" : "n_";
		return p + std::to_string(l->_levelID);
	}
	// GameStatsManager::getStarLevelKey (:342167): "dstar_<dailyID>" / "gstar_<id>" / "star_<id>"
	inline std::string getStarLevelKey(GJGameLevel* l)
	{
		if (isDaily(l)) return "dstar_" + std::to_string(l->_dailyNumber);
		return std::string(l->_gauntlet ? "gstar_" : "star_") + std::to_string(l->_levelID);
	}
	// GameStatsManager::getDemonLevelKey (:342124): "ddemon_<dailyID>" / "gdemon_<id>" / "demon_<id>"
	inline std::string getDemonLevelKey(GJGameLevel* l)
	{
		if (isDaily(l)) return "ddemon_" + std::to_string(l->_dailyNumber);
		return std::string(l->_gauntlet ? "gdemon_" : "demon_") + std::to_string(l->_levelID);
	}
	inline bool hasCompletedKey(const std::string& k) { return GameManager::getInstance()->get<bool>("gsm_cl_" + k); }
	inline void setCompletedKey(const std::string& k) { GameManager::getInstance()->set<bool>("gsm_cl_" + k, true); }
	// GameStatsManager::hasCompletedLevel (:353700)
	inline bool hasCompletedLevel(GJGameLevel* l) { return l && hasCompletedKey(getLevelKey(l)); }
	// GameStatsManager::hasCompletedMainLevel (:353794) / hasCompletedOnlineLevel (:353825) /
	// hasCompletedGauntletLevel (:353858): getLevelKey(id, ...) (:353581) = "n_" / "c_" / "g_" + the id.
	inline bool hasCompletedMainLevelID(int id) { return hasCompletedKey("n_" + std::to_string(id)); }
	inline bool hasCompletedOnlineLevelID(int id) { return hasCompletedKey("c_" + std::to_string(id)); }
	inline bool hasCompletedGauntletLevelID(int id) { return hasCompletedKey("g_" + std::to_string(id)); }
	// GameStatsManager::getGauntletRewardKey (:353958): "g_" + the pack id
	inline std::string gauntletRewardKey(int id) { return "g_" + std::to_string(id); }
	// GameStatsManager::isSpecialChestUnlocked (2.2091 0x2ee780): the key is in m_miscChests (GS_21). Written by
	// unlockSpecialChest.
	inline bool isSpecialChestUnlocked(const std::string& key) { return GameManager::getInstance()->get<bool>("gsm_sc_" + key); }

	// Chests / daily rewards (2.2091; GetGJRewards.cpp). Save keys: GS_11 "gsm_dchest_<type>_<chestID>", GS_14/25/31 "gsm_gs<N>_d<id>",
	// GS_30 "gsm_gs30_<key>", GS_33 "gsm_gs33_<id>", GS_21 "gsm_sc_<key>" + "gsm_scdata_<key>", "gsm_scitem_<itemID>_<unlockType>"
	GJRewardItem* completedDailyLevel(GJGameLevel* level);   // 0x2e69d0 (2.2081 name)
	bool hasCompletedDailyLevel(int dailyID);                  // 0x2e68b0
	bool hasCompletedDailyStarKey(int dailyID);                // FUN_1402e7190: "dstar_%i" completed
	bool isInGS33(int dailyID);                                // FUN_1402e7080
	void storeEventChest(int dailyID, GJRewardItem* item);     // FUN_1402e67b0
	GJRewardItem* decodeEventChest(const std::string& data, const std::string& hash);   // FUN_14025fc10
	// decodeEventChest + storeEventChest; false when the decode fails (GameLevelManager::_eventChestReceived)
	bool eventChestReceived(int eventID, const std::string& data, const std::string& hash);
	GJRewardItem* createReward(int rewardType, int chestID, const std::string& str);     // 0x2e5050
	void preProcessReward(GJRewardItem* item);                 // 0x2e54b0
	void registerRewardsFromItem(GJRewardItem* item);          // 0x2f60d0
	GJRewardItem* unlockSpecialChest(const std::string& key);  // 0x2ee890
	GJRewardItem* unlockOnlineChest(const std::string& key);   // 0x2eeb30
	GJRewardItem* specialChestForKey(const std::string& key);  // m_allSpecialChests->objectForKey
	void setSpecialChestForKey(const std::string& key, GJRewardItem* item);   // m_allSpecialChests->setObject
	void linkSpecialChestUnlocks(GJRewardItem* item, const std::string& key);   // 0x2ee220
	std::string getItemKey(int a, int b);                      // 0x2e5360 "%i_%i"
	void storeRewardState(int rewardType, int chestID, int timeRemaining, const std::string& rewardStr);   // 0x2e5290
	GJRewardItem* getStoredReward(int rewardType);             // m_rewardItems[type]
	bool hasRewardBeenCollected(int rewardType, int chestID);  // 0x2e5450
	void storeCollectedReward(int rewardType, GJRewardItem* item);   // m_dailyChests[getItemKey(type, chestID)] = item
	int lastCollectedChestID(int rewardType);                  // getGJRewards' r1 / r2

	// Treasure room chests (SpecialChests.cpp)
	void createSpecialChestItems(std::map<std::string, ax::RefPtr<GJRewardItem>>& out);   // 0x2e98b0
	std::string getSpecialRewardDescription(const std::string& key);   // addSpecialRewardDescription's table
	bool isWraithIcon(int unlockType, int itemID);             // m_wraithIcons
	GJRewardItem* treasureRoomChest(int id);                   // m_allTreasureRoomChests->objectForKey(id)
	GJRewardItem* unlockedTreasureRoomChest(int id);           // m_treasureRoomChests->objectForKey("%i")
	bool isSecretChestUnlocked(int id);                        // 0x2eec60
	GJRewardItem* unlockSecretChest(int id);                   // 0x2eed40
	void storeSecretChest(int id, GJRewardItem* item);         // m_treasureRoomChests->setObject(item, "%i")
	void saveSecretChest(int id);                              // re-save after a change
	int countSecretChests(int rewardType, bool unlockedOnly);  // rewardType 0 = all
	int secretChestForItem(int itemID, int unlockType);        // m_allTreasureRoomChestItems
	std::string specialChestForItem(int itemID, int unlockType);   // m_allSpecialChestItems
	// GameStatsManager::hasCompletedStarLevel (:342247): "star_%i" in the completed-levels dict (set the first time a
	// rated level is completed in normal mode). Saves without the key are not back-filled.
	inline bool hasCompletedStarLevel(GJGameLevel* l) { return l && hasCompletedKey(getStarLevelKey(l)); }
	inline bool hasCompletedDemonLevel(GJGameLevel* l) { return l && hasCompletedKey(getDemonLevelKey(l)); }

	// GameStatsManager::completedDemonLevel (:355335): first time -> the key; stars > 9 -> stat "5"
	inline void completedDemonLevel(GJGameLevel* l)
	{
		if (hasCompletedDemonLevel(l) || !l->_demon)
			return;
		setCompletedKey(getDemonLevelKey(l));
		if (l->_stars > 9)
			incrementStat("5", 1, false);
	}
	// GameStatsManager::completedStarLevel (:356114): first time -> the key; the stars (0 for an online level
	// rated above 10) into "28" (moons: levelLength 5 = platformer) or "6"
	inline void completedStarLevel(GJGameLevel* l)
	{
		if (hasCompletedStarLevel(l) || l->_stars <= 0)
			return;
		setCompletedKey(getStarLevelKey(l));
		int s = l->_stars;
		if (s > 10 && l->_levelType != 1)
			s = 0;
		incrementStat(l->_length == 5 ? "28" : "6", s, false);
	}
	// GameStatsManager::completedLevel (:356160; PC 0x1de3b0). The daily test is the PC 2.2081 one:
	// (unsigned)(dailyID - 1) <= 99998 -> "15" (Android: dailyID > 0); weekly / event levels fall through.
	inline void completedLevel(GJGameLevel* l, bool doSave = true)
	{
		if (!hasCompletedLevel(l))
		{
			setCompletedKey(getLevelKey(l));
			const bool daily = (unsigned)(l->_dailyNumber - 1) <= 99998u;
			incrementStat(daily ? "15" : l->_levelType == 1 ? "3" : "4", 1, false);
		}
		if (l->_demon)
			completedDemonLevel(l);
		if (l->_stars > 0)
			completedStarLevel(l);
		if (doSave) save();
	}

	// ---- currency ------------------------------------------------------------------------------------
	inline int getDictInt(const char* dict, const std::string& k) { return GameManager::getInstance()->get<int>(std::string(dict) + k); }
	inline void setDictInt(const char* dict, const std::string& k, int v) { GameManager::getInstance()->set<int>(std::string(dict) + k, v); }

	// GameStatsManager::getCurrencyKey (:342917): "%i" of the daily id if > 0, else the level id
	inline std::string getCurrencyKey(GJGameLevel* l) { return std::to_string(isDaily(l) ? l->_dailyNumber : l->_levelID); }
	// the paid-% dict of awardCurrencyForLevel / getAwardedCurrencyForLevel (:356292-356307)
	inline const char* currencyDict(GJGameLevel* l)
	{
		return isDaily(l) ? "gsm_tcs_" : l->_levelType == 1 ? "gsm_mcs_" : l->_gauntlet ? "gsm_gcs_" : "gsm_ocs_";
	}
	inline const char* starsDict(GJGameLevel* l) { return isDaily(l) ? "gsm_ts_" : "gsm_os_"; }
	inline const char* diamondDict(GJGameLevel* l) { return isDaily(l) ? "gsm_tds_" : "gsm_gds_"; }

	// GameStatsManager::getBaseCurrency (:342949-342984). Main levels: 400 for levels 14, 18, 20 (the
	// mask 0x51 over id - 14), else 20 * stars + 20; online levels the PC table (0x1e0480) for 2..10 stars.
	inline int getBaseCurrency(int stars, bool mainLevel, int levelID)
	{
		if (mainLevel)
		{
			const unsigned v = (unsigned)(levelID - 14);
			if (v <= 6 && ((1u << v) & 0x51u) != 0)
				return 400;
			return 20 * stars + 20;
		}
		static const int kTable[9] = {40, 60, 100, 140, 180, 220, 280, 340, 400};
		const unsigned v = (unsigned)(stars - 2);
		return v > 8 ? 0 : kTable[v];
	}

	// GameStatsManager::getBaseCurrencyForLevel (:342986-343032): a non-main level pays on the highest star
	// rating it was ever paid for (m_onlineStars / m_timelyStars)
	inline int getBaseCurrencyForLevel(GJGameLevel* level)
	{
		int stars = level->_stars;
		const bool main = level->_levelType == 1;
		if (!main)
			stars = std::max(stars, getDictInt(starsDict(level), getCurrencyKey(level)));
		return getBaseCurrency(stars, main, level->_levelID);
	}

	// GameStatsManager::getAwardedCurrencyForLevel (:343034-343080): from the paid-% dict
	inline int getAwardedCurrencyForLevel(GJGameLevel* level)
	{
		const int v8 = getDictInt(currencyDict(level), getCurrencyKey(level));
		const int base = getBaseCurrencyForLevel(level);
		const float v10 = (float)base;
		if (v8 > 99)
			return (int)(v10 * 0.25f) + base;
		return (int)std::floor(v10 * ((float)v8 / 100.f));
	}

	// GameStatsManager::awardCurrencyForLevel (:356267-356373; PC 0x1e0960): pays the orbs between the
	// already-paid % and the level's m_orbCompletion (+504), +25 % of the base at 100 %; stat "14" (+ "22")
	inline int awardCurrencyForLevel(GJGameLevel* level, bool doSave = true)
	{
		int pct = level->_orbCompletion;
		const int stars = level->_stars;
		const bool main = level->_levelType == 1;
		const char* dict = currencyDict(level);
		if (stars <= 0 || pct <= 0)
			return 0;
		pct = pct > 99 ? 100 : std::max(pct, 0);
		const std::string key = getCurrencyKey(level);
		const int paid = getDictInt(dict, key);
		if (paid >= pct)
			return 0;
		const float base = (float)getBaseCurrencyForLevel(level);
		const int oldV = (int)std::floor(base * ((float)paid / 100.f));
		int newV = (int)std::floor(base * ((float)pct / 100.f));
		if (pct == 100)
			newV = (int)((float)newV + base * 0.25f);
		const int award = newV - oldV;
		if (award <= 0)
			return 0;
		setDictInt(dict, key, pct);
		if (!main && getDictInt(starsDict(level), key) < stars)
			setDictInt(starsDict(level), key, stars);
		incrementStat("14", award, false);
		if (doSave) save();
		return award;
	}

	// GameStatsManager::getBaseDiamonds (:343098) / getBonusDiamonds (:343120)
	inline int getBaseDiamonds(int stars) { return (unsigned)(stars - 2) > 8u ? 0 : stars + 2; }
	inline int getBonusDiamonds(int stars)
	{
		if ((unsigned)(stars - 2) > 8u) return 0;
		if (stars == 10) return 20;
		return (int)std::floor((float)getBaseDiamonds(stars) * 0.5f);
	}
	// GameStatsManager::getAwardedDiamondsForLevel (:343146)
	inline int getAwardedDiamondsForLevel(GJGameLevel* level)
	{
		if (!isDaily(level) && !level->_gauntlet)
			return 0;
		const int paid = getDictInt(diamondDict(level), getCurrencyKey(level));
		return (int)std::floor((float)getBaseDiamonds(level->_stars) * ((float)paid / 100.f));
	}
	// GameStatsManager::awardDiamondsForLevel (:356389-356471): daily / gauntlet levels only, no 25 % bonus;
	// stat "13" (+ "29")
	inline int awardDiamondsForLevel(GJGameLevel* level, bool doSave = true)
	{
		if (!isDaily(level) && !level->_gauntlet)
			return 0;
		const int stars = level->_stars;
		const int baseD = getBaseDiamonds(stars);
		if (baseD <= 0)
			return 0;
		int pct = level->_orbCompletion;
		if (pct <= 0)
			return 0;
		pct = pct > 99 ? 100 : pct;
		const std::string key = getCurrencyKey(level);
		const char* dict = diamondDict(level);
		const int paid = getDictInt(dict, key);
		if (paid >= pct)
			return 0;
		const float base = (float)baseD;
		const int award = (int)std::floor(base * ((float)pct / 100.f)) - (int)std::floor(base * ((float)paid / 100.f));
		if (award <= 0)
			return 0;
		setDictInt(dict, key, pct);
		if (getDictInt(starsDict(level), key) < stars)
			setDictInt(starsDict(level), key, stars);
		incrementStat("13", award, false);
		if (doSave) save();
		return award;
	}

	// GameStatsManager::shouldAwardSecretKey (:352722): one demon key per 500 total orbs (stat "22")
	inline bool shouldAwardSecretKey()
	{
		const int bonusKeys = GameManager::getInstance()->get<int>("gsm_bonusKeys");
		return (float)bonusKeys < std::floor((float)getStat("22") / 500.f);
	}
	// GameStatsManager::awardSecretKey (:355430): setAwardedBonusKeys(+1) + stat "21"
	inline bool awardSecretKey(bool doSave = true)
	{
		const bool should = shouldAwardSecretKey();
		if (should)
		{
			auto gm = GameManager::getInstance();
			gm->set<int>("gsm_bonusKeys", gm->get<int>("gsm_bonusKeys") + 1);
			incrementStat("21", 1, false);
			if (doSave) save();
		}
		return should;
	}
}
