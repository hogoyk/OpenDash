#include "GetGJRewards.h"
#include "GameToolbox/rand.h"

#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

#include "axmol/base/Utils.h"
#include "axmol/base/RefPtr.h"

#include "GameLevelManager.h"
#include "GameStatsManager.h"

namespace
{
	std::vector<std::string> split(const std::string& s, char sep)
	{
		std::vector<std::string> parts;
		std::string cur;
		for (char c : s)
		{
			if (c == sep)
			{
				parts.push_back(cur);
				cur.clear();
			}
			else
				cur += c;
		}
		parts.push_back(cur);
		return parts;
	}

	// ZipUtils::base64DecodeEnc: URL-safe base64 decode, then XOR with the key
	std::string base64DecodeEnc(const std::string& data, const std::string& key)
	{
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		const auto buf = ax::utils::base64Decode(b64);
		std::string out(buf.begin(), buf.end());
		for (size_t i = 0; i < out.size(); i++) out[i] ^= key[i % key.size()];
		return out;
	}

	// GameStatsManager m_allSpecialChests (in memory only in GD too: createSpecialChestItems / completedDailyLevel fill it)
	std::map<std::string, ax::RefPtr<GJRewardItem>>& allSpecialChests()
	{
		static std::map<std::string, ax::RefPtr<GJRewardItem>> m = [] {
			std::map<std::string, ax::RefPtr<GJRewardItem>> r;
			GameStatsManager::createSpecialChestItems(r);
			return r;
		}();
		return m;
	}
	// GameStatsManager m_rewardItems (in memory: storeRewardState, keyed by the chest type)
	std::map<int, ax::RefPtr<GJRewardItem>>& rewardItems()
	{
		static std::map<int, ax::RefPtr<GJRewardItem>> m;
		return m;
	}

	std::string dKey(int id) { return "d" + std::to_string(id); }   // the "d%i" keys
	GameManager* gm() { return GameManager::getInstance(); }
}

// ---- GJRewardObject ----------------------------------------------------------------------------------------

GJRewardObject* GJRewardObject::create(int type, int total, int itemID)
{
	auto o = new GJRewardObject();
	o->_specialRewardItem = type;
	o->_itemID = itemID;
	o->_total = total;
	o->autorelease();
	return o;
}

GJRewardObject* GJRewardObject::createItemUnlock(int unlockType, int itemID)
{
	auto o = new GJRewardObject();
	o->_specialRewardItem = 9;
	o->_itemID = itemID;
	o->_total = 1;
	o->_unlockType = unlockType;
	o->autorelease();
	return o;
}

// ---- GJRewardItem ------------------------------------------------------------------------------------------

GJRewardItem* GJRewardItem::create(int chestID, int timeRemaining, const std::string& rewardStr)
{
	auto r = new GJRewardItem();
	if (r->init(chestID, timeRemaining, rewardStr))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

bool GJRewardItem::init(int chestID, int timeRemaining, const std::string& rewardStr)
{
	_chestID = chestID;
	_timeRemaining = timeRemaining;
	if (rewardStr.empty())
		return true;
	const auto f = split(rewardStr, ',');
	if (f.size() < 4)
		return true;
	const int orbs = std::atoi(f[0].c_str());
	const int diamonds = std::atoi(f[1].c_str());
	const int item1 = std::atoi(f[2].c_str());
	const int item2 = std::atoi(f[3].c_str());
	const int extra = item1 != item2 ? item2 : 0;
	ax::Vector<GJRewardObject*> objs;
	if (orbs > 0)
		objs.pushBack(GJRewardObject::create(7, orbs, 0));
	if (diamonds > 0)
		objs.pushBack(GJRewardObject::create(8, diamonds, 0));
	if (item1 != 0)
		objs.pushBack(GJRewardObject::create(item1, (item1 == item2) + 1, 0));
	if (extra != 0)
		objs.pushBack(GJRewardObject::create(extra, 1, 0));
	if (!objs.empty())
		_rewardObjects = objs;
	return true;
}

GJRewardItem* GJRewardItem::createWithObject(int rewardType, GJRewardObject* obj)
{
	auto r = create(0, 0, "");
	r->_rewardType = rewardType;
	r->_rewardObjects.clear();
	r->_rewardObjects.pushBack(obj);
	return r;
}

GJRewardItem* GJRewardItem::createWithObjects(int rewardType, const ax::Vector<GJRewardObject*>& objs)
{
	auto r = create(0, 0, "");
	r->_rewardType = rewardType;
	r->_rewardObjects = objs;
	return r;
}

std::string GJRewardItem::rewardItemToStat(int type)
{
	switch (type)
	{
	case 1: return "18";
	case 2: return "19";
	case 3: return "17";
	case 4: return "16";
	case 5: return "20";
	case 6: return "21";
	case 10: return "23";
	case 11: return "24";
	case 12: return "25";
	case 13: return "26";
	case 14: return "27";
	case 15: return "43";
	default: return "";
	}
}

int GJRewardItem::getNextShardType()
{
	// (int)(floor((double)((float)rand() / 32767.f) * 10.0) + 1.0): 1..10 -> 1..5, 10..14; anything else (rand() ==
	// RAND_MAX gives 11) -> 1
	const double r = std::floor((double)((float)GameToolbox::crand() / 32767.f) * 10.0);
	static const int kFirst[10] = {1, 2, 3, 4, 5, 10, 11, 12, 13, 14};
	const int k = (int)(r + 1.0);
	int t = (k >= 1 && k <= 10) ? kFirst[k - 1] : 1;
	for (int i = 0; i < 10; i++)
	{
		if (GameStatsManager::getStat(rewardItemToStat(t)) < 100)
			return t;
		switch (t)
		{
		case 1: t = 2; break;
		case 2: t = 3; break;
		case 3: t = 4; break;
		case 4: t = 5; break;
		case 5: t = 10; break;
		case 10: t = 11; break;
		case 11: t = 12; break;
		case 12: t = 13; break;
		case 13: t = 14; break;
		case 14: t = 1; break;
		default: t = 0; break;
		}
	}
	return 0;
}

std::string GJRewardItem::toSaveString() const
{
	std::string s = std::to_string(_chestID) + "," + std::to_string(_rewardType) + "," + std::to_string(_timeRemaining) + ","
		+ (_unk ? "1" : "0");
	for (auto o : _rewardObjects)
		s += ";" + std::to_string(o->_specialRewardItem) + "," + std::to_string(o->_itemID) + "," + std::to_string(o->_total) + ","
			+ std::to_string(o->_unlockType);
	return s;
}

GJRewardItem* GJRewardItem::fromSaveString(const std::string& s)
{
	if (s.empty())
		return nullptr;
	const auto parts = split(s, ';');
	const auto head = split(parts[0], ',');
	if (head.size() < 4)
		return nullptr;
	auto r = create(0, 0, "");
	r->_chestID = std::atoi(head[0].c_str());
	r->_rewardType = std::atoi(head[1].c_str());
	r->_timeRemaining = std::atoi(head[2].c_str());
	r->_unk = head[3] == "1";
	for (size_t i = 1; i < parts.size(); i++)
	{
		const auto f = split(parts[i], ',');
		if (f.size() < 4)
			continue;
		auto o = GJRewardObject::create(std::atoi(f[0].c_str()), std::atoi(f[2].c_str()), std::atoi(f[1].c_str()));
		o->_unlockType = std::atoi(f[3].c_str());
		r->_rewardObjects.pushBack(o);
	}
	return r;
}

// ---- GameStatsManager: rewards -------------------------------------------------------------------------------

namespace GameStatsManager
{
	// registerRewardsFromItem (0x2f60d0): m_skipIncrementChallenge on while totals go into stats ("14" not mirrored into "22");
	// type -> stat: 1 "18", 2 "19", 3 "17", 4 "16", 5 "20", 6 "21", 7 "14", 8 "13", 10 "23", 11 "24", 12 "25", 13 "26", 14 "27", 15 "43"; 9 none
	void registerRewardsFromItem(GJRewardItem* item)
	{
		const bool old = skipIncrementChallenge;
		skipIncrementChallenge = true;
		if (item)
		{
			for (auto o : item->_rewardObjects)
			{
				const char* key = nullptr;
				switch (o->_specialRewardItem)
				{
				case 1: key = "18"; break;
				case 2: key = "19"; break;
				case 3: key = "17"; break;
				case 4: key = "16"; break;
				case 5: key = "20"; break;
				case 6: key = "21"; break;
				case 7: key = "14"; break;
				case 8: key = "13"; break;
				case 10: key = "23"; break;
				case 11: key = "24"; break;
				case 12: key = "25"; break;
				case 13: key = "26"; break;
				case 14: key = "27"; break;
				case 15: key = "43"; break;
				default: break;
				}
				if (key)
					incrementStat(key, o->_total, false);
			}
		}
		skipIncrementChallenge = old;
	}

	// preProcessReward (0x2e54b0): a shard past 100 in its stat is cut to what fits (removed at 0); the overflow is
	// paid as 100 orbs each, added to the item's orbs object (one is created when there is none)
	void preProcessReward(GJRewardItem* item)
	{
		if (!item)
			return;
		int overflow = 0;
		auto& objs = item->_rewardObjects;
		for (ssize_t i = 0; i < objs.size();)
		{
			auto o = objs.at(i);
			const int t = o->_specialRewardItem;
			const bool shard = (t >= 1 && t <= 5) || (t >= 10 && t <= 14);
			if (!shard)
			{
				i++;
				continue;
			}
			int have = getStat(GJRewardItem::rewardItemToStat(t));
			if (have >= 101)
				have = 100;
			const int sum = o->_total + have;
			if (sum < 100)
			{
				i++;
				continue;
			}
			const int over = sum - 100;
			overflow += over;
			o->_total -= over;
			if (o->_total > 0)
			{
				i++;
				continue;
			}
			objs.erase(i);
		}
		if (overflow <= 0)
			return;
		GJRewardObject* orbs = nullptr;
		for (auto o : objs)
			if (o->_specialRewardItem == 7)
			{
				orbs = o;
				break;
			}
		if (!orbs)
		{
			orbs = GJRewardObject::create(7, 0, 0);
			objs.pushBack(orbs);
		}
		orbs->_total = (int)((float)overflow * 100.f + (float)orbs->_total);
	}

	// getItemKey (0x2e5360): "%i_%i"
	std::string getItemKey(int a, int b) { return std::to_string(a) + "_" + std::to_string(b); }

	// storeRewardState (0x2e5290): the RewardsPage chest of getGJRewards (m_unk on, time = now + seconds when > 0)
	void storeRewardState(int rewardType, int chestID, int timeRemaining, const std::string& rewardStr)
	{
		int t = 0;
		if (timeRemaining > 0)
			t = (int)std::time(nullptr) + timeRemaining;
		auto item = GJRewardItem::create(chestID, t, rewardStr);
		item->_unk = true;
		item->_rewardType = rewardType;
		rewardItems()[rewardType] = item;
	}

	GJRewardItem* getStoredReward(int rewardType)
	{
		auto it = rewardItems().find(rewardType);
		return it == rewardItems().end() ? nullptr : it->second.get();
	}

	// hasRewardBeenCollected (0x2e5450): getItemKey(type, chestID) in m_dailyChests (GS_11)
	bool hasRewardBeenCollected(int rewardType, int chestID)
	{
		return !gm()->get<std::string>("gsm_dchest_" + getItemKey(rewardType, chestID)).empty();
	}
	void storeCollectedReward(int rewardType, GJRewardItem* item)
	{
		gm()->set<std::string>("gsm_dchest_" + getItemKey(rewardType, item->_chestID), item->toSaveString());
		if (item->_chestID >= lastCollectedChestID(rewardType))
			gm()->set<int>("gsm_dchest_max_" + std::to_string(rewardType), item->_chestID);
	}
	// getGJRewards' r1 / r2: the highest chestID among the m_dailyChests keys "<type>_<chestID>" of that type (GD walks
	// the dictionary's keys; OpenDash keeps the maximum, as its GameManager keys cannot be listed)
	int lastCollectedChestID(int rewardType) { return gm()->get<int>("gsm_dchest_max_" + std::to_string(rewardType)); }

	// linkSpecialChestUnlocks (0x2ee220): every item object (type 9) maps getRewardKey(itemID, unlockType) to the chest
	// key in m_allSpecialChestItems (+0x178)
	void linkSpecialChestUnlocks(GJRewardItem* item, const std::string& key)
	{
		if (!item)
			return;
		for (auto o : item->_rewardObjects)
			if (o->_specialRewardItem == 9)
				gm()->set<std::string>("gsm_scitem_" + getItemKey(o->_itemID, o->_unlockType), key);
	}

	// unlockSpecialChest (0x2ee890): not unlocked yet and in m_allSpecialChests -> preProcessReward,
	// registerRewardsFromItem, m_miscChests[key] = item; returns that item (null when already unlocked / unknown)
	GJRewardItem* unlockSpecialChest(const std::string& key)
	{
		if (isSpecialChestUnlocked(key))
			return nullptr;
		auto it = allSpecialChests().find(key);
		if (it == allSpecialChests().end() || !it->second)
			return nullptr;
		GJRewardItem* item = it->second.get();
		preProcessReward(item);
		registerRewardsFromItem(item);
		gm()->set<bool>("gsm_sc_" + key, true);
		gm()->set<std::string>("gsm_scdata_" + key, item->toSaveString());
		return item;
	}

	// unlockOnlineChest (0x2eeb30): unlockSpecialChest, then m_wraithChests (GS_30)[key] = "1" + linkSpecialChestUnlocks
	GJRewardItem* unlockOnlineChest(const std::string& key)
	{
		auto item = unlockSpecialChest(key);
		if (item)
		{
			gm()->set<std::string>("gsm_gs30_" + key, "1");
			linkSpecialChestUnlocks(item, key);
		}
		return item;
	}

	// m_allSpecialChests->objectForKey / setObject
	GJRewardItem* specialChestForKey(const std::string& key)
	{
		auto it = allSpecialChests().find(key);
		return it == allSpecialChests().end() ? nullptr : it->second.get();
	}
	void setSpecialChestForKey(const std::string& key, GJRewardItem* item) { allSpecialChests()[key] = item; }

	// hasCompletedDailyLevel (0x2e68b0): "d%i" in GS_14 (< 100000) / GS_25 (< 200000) / GS_30
	bool hasCompletedDailyLevel(int dailyID)
	{
		const std::string k = dKey(dailyID);
		const char* dict = dailyID < 100000 ? "gsm_gs14_" : dailyID < 200000 ? "gsm_gs25_" : "gsm_gs30_";
		return !gm()->get<std::string>(dict + k).empty();
	}

	// FUN_1402e7080: "%i" in the dict at +0x358 (GS_33). Nothing in OpenDash writes it yet (GD's writer is not ported)
	bool isInGS33(int dailyID)
	{
		if (dailyID <= 0)
			return false;
		return !gm()->get<std::string>("gsm_gs33_" + std::to_string(dailyID)).empty();
	}

	// FUN_1402e7190: "dstar_%i" in the completed-levels dict
	bool hasCompletedDailyStarKey(int dailyID) { return hasCompletedKey("dstar_" + std::to_string(dailyID)); }

	// FUN_1402e67b0: the event chest of the event level dailyID -> m_eventChest (GS_31)["d%i"]
	void storeEventChest(int dailyID, GJRewardItem* item)
	{
		if (!item)
			return;
		gm()->set<std::string>("gsm_gs31_" + dKey(dailyID), item->toSaveString());
	}

	// createReward (0x2e5050): "type,value,type,value,..." -> objects (type 1..15 except 9: (type, total value);
	// type > 1000: an item, unlockType type - 1000, itemID value); null when no object came out
	GJRewardItem* createReward(int rewardType, int chestID, const std::string& str)
	{
		const auto f = split(str, ',');
		ax::Vector<GJRewardObject*> objs;
		if (f.size() != 1)
		{
			for (size_t i = 0; i + 1 < f.size(); i += 2)
			{
				const int type = std::atoi(f[i].c_str());
				const int value = std::atoi(f[i + 1].c_str());
				if (type < 1001)
				{
					if ((unsigned)(type - 1) < 15u && type != 9)
						objs.pushBack(GJRewardObject::create(type, value, 0));
				}
				else
					objs.pushBack(GJRewardObject::createItemUnlock(type - 1000, value));
			}
		}
		if (objs.empty())
			return nullptr;
		auto item = GJRewardItem::create(0, 0, "");
		item->_rewardType = rewardType;
		item->_rewardObjects = objs;
		item->_chestID = chestID;
		return item;
	}

	// FUN_14025fc10: the event chest of getGJDailyLevel's reply. data longer than 5; sha1(data[5:] + "pC26fpYaQCtg") must equal hash;
	// base64DecodeEnc(data[5:], "59182") split on ':' (>= 5 fields): [1] session check, [2] chestID, [3] rewardType, [4] reward string
	GJRewardItem* decodeEventChest(const std::string& data, const std::string& hash)
	{
		if (data.size() < 6)
			return nullptr;
		const std::string body = data.substr(5);
		const std::string digest = ax::utils::computeDigest(body + "pC26fpYaQCtg", "sha1", ax::utils::DigestPresent::Hex);
		if (digest != hash)
			return nullptr;
		const auto f = split(base64DecodeEnc(body, "59182"), ':');
		if (f.size() < 5)
			return nullptr;
		if (std::atoi(f[1].c_str()) != GameLevelManager::sessionCheckValue())
			return nullptr;
		const int chestID = std::atoi(f[2].c_str());
		const int rewardType = std::atoi(f[3].c_str());
		return createReward(rewardType, chestID, f[4]);
	}

	bool eventChestReceived(int eventID, const std::string& data, const std::string& hash)
	{
		auto item = decodeEventChest(data, hash);
		if (!item)
			return false;
		storeEventChest(eventID, item);
		return true;
	}

	// completedDailyLevel (0x2e69d0; 2.2081 name): amount = stars == 10 ? 20 : floorf((stars + 2) * 0.5), stars 2..10 else 0. Daily (< 100000):
	// GS_14["d%i"], stat "13". Weekly (< 200000): type 3 [(8, amount), (7, 500), (6, 1)] + shard (getNextShardType; 2 while stat < 99), GS_25. Event: GS_31, unlockOnlineChest
	GJRewardItem* completedDailyLevel(GJGameLevel* level)
	{
		if (!level)
			return nullptr;
		const int id = level->_dailyNumber;
		const int stars = level->_stars;
		if (id <= 0 || stars <= 0 || hasCompletedDailyLevel(id))
			return nullptr;
		if (level->_orbCompletion < 100 && !hasCompletedDailyStarKey(id))
			return nullptr;
		if (id <= 100000 && isInGS33(id))
			return nullptr;
		int amount = 0;
		if ((unsigned)(stars - 2) <= 8u)
			amount = stars == 10 ? 20 : (int)std::floor((float)(stars + 2) * 0.5f);
		const std::string k = dKey(id);
		if (id < 100000)
		{
			gm()->set<std::string>("gsm_gs14_" + k, std::to_string(amount));
			incrementStat("13", amount, false);
			save();
			return nullptr;
		}
		if (id < 200000)
		{
			ax::Vector<GJRewardObject*> objs;
			objs.pushBack(GJRewardObject::create(8, amount, 0));
			objs.pushBack(GJRewardObject::create(7, 500, 0));
			objs.pushBack(GJRewardObject::create(6, 1, 0));
			const int shard = GJRewardItem::getNextShardType();
			if (shard != 0)
			{
				const int have = getStat(GJRewardItem::rewardItemToStat(shard));
				objs.pushBack(GJRewardObject::create(shard, (have < 99) + 1, 0));
			}
			auto item = GJRewardItem::create(0, 0, "");
			item->_rewardType = 3;
			item->_rewardObjects = objs;
			if (gm()->get<std::string>("gsm_gs25_" + k).empty())
			{
				registerRewardsFromItem(item);
				gm()->set<std::string>("gsm_gs25_" + k, item->toSaveString());
				save();
			}
			return item;
		}
		auto stored = GJRewardItem::fromSaveString(gm()->get<std::string>("gsm_gs31_" + k));
		if (!stored)
			return nullptr;
		allSpecialChests()[k] = stored;
		auto item = unlockOnlineChest(k);
		save();
		return item;
	}
}
