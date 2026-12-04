#pragma once

// GD 2.2091 GJRewardObject / GJRewardItem. The GameStatsManager reward functions that use them are declared in
// GameStatsManager.h and defined in GetGJRewards.cpp.

#include <string>

#include "axmol/base/Object.h"
#include "axmol/base/Vector.h"

// GJRewardObject (0x48 bytes): +0x38 m_specialRewardItem (type), +0x3c m_unlockType, +0x40 m_itemID, +0x44 m_total. Types: 1-5 / 10-14 shards,
// 6 demon key, 7 orbs, 8 diamonds, 9 item unlock, 15 gold key. encodeWithCoder (0x2f8a90): kCEK 9, "1" type, "2" itemID, "3" total, "4" unlockType.
class GJRewardObject : public ax::Object
{
public:
	int _specialRewardItem = 0;   // +0x38
	int _unlockType = 0;          // +0x3c
	int _itemID = 0;              // +0x40
	int _total = 0;               // +0x44

	// GJRewardObject::create (0x2f8a20): (type, total, itemID)
	static GJRewardObject* create(int type, int total, int itemID);
	// GJRewardObject::createItemUnlock (0x2f89b0): type 9, total 1
	static GJRewardObject* createItemUnlock(int unlockType, int itemID);
};

// GJRewardItem (0x58 bytes): +0x38 m_chestID, +0x3c m_timeRemaining, +0x40 m_rewardType, +0x48 m_rewardObjects, +0x50 m_unk (true for
// storeRewardState's chests). encodeWithCoder (0x2f9620): kCEK 8, "1" chestID, "2" rewardType, "3" objects.
class GJRewardItem : public ax::Object
{
public:
	int _chestID = 0;
	int _timeRemaining = 0;
	int _rewardType = 0;
	ax::Vector<GJRewardObject*> _rewardObjects;
	bool _unk = false;

	// GJRewardItem::create (0x2f8e60) + init (0x2f8f30): "orbs,diamonds,item1,item2" (>= 4 fields) -> objects (7, orbs) / (8, diamonds) /
	// (item1, total 2 if item1 == item2 else 1) / (item2 if it differs, total 1); array set only when not empty
	static GJRewardItem* create(int chestID = 0, int timeRemaining = 0, const std::string& rewardStr = "");
	bool init(int chestID, int timeRemaining, const std::string& rewardStr);
	// GJRewardItem::createWithObject (0x2f8b60) / createWithObjects (0x2f8bf0)
	static GJRewardItem* createWithObject(int rewardType, GJRewardObject* obj);
	static GJRewardItem* createWithObjects(int rewardType, const ax::Vector<GJRewardObject*>& objs);

	// GJRewardItem::rewardItemToStat (0x2f9190): the GameStatsManager stat of a shard / key type
	// (1 "18", 2 "19", 3 "17", 4 "16", 5 "20", 6 "21", 10 "23", 11 "24", 12 "25", 13 "26", 14 "27", 15 "43", else "")
	static std::string rewardItemToStat(int type);
	// FUN_1402f93f0 (2.2091; the weekly chest's shard): a random shard type in {1..5, 10..14} whose stat is below 100,
	// walking 1 -> 2 -> 3 -> 4 -> 5 -> 10 -> ... -> 14 -> 1 from a random start for at most 10 steps; 0 when none
	static int getNextShardType();

	// OpenDash persistence (GD writes kCEK 8 / 9 dictionaries into CCGameStats.dat): one string in the GameManager save,
	// "chestID,rewardType,timeRemaining,unk;type,itemID,total,unlockType;..."
	std::string toSaveString() const;
	static GJRewardItem* fromSaveString(const std::string& s);
};
