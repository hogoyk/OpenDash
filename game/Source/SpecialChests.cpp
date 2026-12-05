// GD 2.2091 GameStatsManager: treasure room and special chests.

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "axmol/base/RefPtr.h"

#include "GJStoreItem.h"
#include "GameStatsManager.h"
#include "GetGJRewards.h"

namespace
{
	struct ObjRow
	{
		int type, total, itemID, unlockType;
	};
	struct ChestRow
	{
		int id, rewardType, count;
		ObjRow objs[6];
	};
	const ChestRow kSecretChests[] = {
#include "SecretChests.gen.inc"
	};

	GJRewardItem* makeItem(int rewardType, int count, const ObjRow* rows)
	{
		ax::Vector<GJRewardObject*> objs;
		for (int i = 0; i < count; i++)
		{
			auto o = GJRewardObject::create(rows[i].type, rows[i].total, rows[i].itemID);
			o->_unlockType = rows[i].unlockType;
			objs.pushBack(o);
		}
		return GJRewardItem::createWithObjects(rewardType, objs);
	}

	// m_allTreasureRoomChests (+0x160)
	std::map<int, ax::RefPtr<GJRewardItem>>& allChests()
	{
		static std::map<int, ax::RefPtr<GJRewardItem>> m = [] {
			std::map<int, ax::RefPtr<GJRewardItem>> r;
			for (const auto& c : kSecretChests)
			{
				auto item = makeItem(c.rewardType, c.count, c.objs);
				item->_chestID = c.id;
				r[c.id] = item;
			}
			return r;
		}();
		return m;
	}

	// m_treasureRoomChests (+0x360): unlocked chests, saved as "gsm_trc_<id>"
	std::map<int, ax::RefPtr<GJRewardItem>>& unlockedChests()
	{
		static std::map<int, ax::RefPtr<GJRewardItem>> m = [] {
			std::map<int, ax::RefPtr<GJRewardItem>> r;
			auto gm = GameManager::getInstance();
			for (const auto& c : kSecretChests)
				if (auto item = GJRewardItem::fromSaveString(gm->get<std::string>("gsm_trc_" + std::to_string(c.id))))
					r[c.id] = item;
			return r;
		}();
		return m;
	}

	std::string itemKey(int a, int b) { return std::to_string(a) + "_" + std::to_string(b); }

	// m_allTreasureRoomChestItems: item key -> chest id
	const std::map<std::string, int>& chestItems()
	{
		static const std::map<std::string, int> m = [] {
			std::map<std::string, int> r;
			for (const auto& c : kSecretChests)
				for (int i = 0; i < c.count; i++)
					if (c.objs[i].type == 9)
						r[itemKey(c.objs[i].itemID, c.objs[i].unlockType)] = c.id;
			return r;
		}();
		return m;
	}

	// GameStatsManager::createStoreItems (0x2d7220): every addStoreItem (0x2d9f30) call in order
	struct StoreRow
	{
		int index, itemID, unlockType, price, shop;
	};
	const StoreRow kStoreRows[] = {
#include "StoreItemUnlocks.inc"
	};

	// m_storeItemArray (+0x208), m_storeItems (+0x158, by index) and m_allStoreItems (+0x150, by getItemKey(itemID,
	// unlockType); setObject replaces, so the last item of a key wins)
	struct StoreTables
	{
		std::vector<GJStoreItem> array;
		std::map<int, size_t> byIndex;
		std::map<std::string, size_t> byKey;
	};
	const StoreTables& storeTables()
	{
		static const StoreTables t = [] {
			StoreTables r;
			for (const auto& row : kStoreRows)
			{
				r.byIndex[row.index] = r.array.size();
				r.byKey[itemKey(row.itemID, row.unlockType)] = r.array.size();
				r.array.push_back(GJStoreItem{row.index, row.itemID, row.unlockType, row.price, row.shop});
			}
			return r;
		}();
		return t;
	}

	// m_purchasedItems (+0x2e0, GS_6): "%i" index -> the price paid
	std::string purchasedKey(int index) { return "gsm_gs6_" + std::to_string(index); }

	struct SpecialRow
	{
		const char* key;
		int rewardType, count;
		ObjRow objs[6];
	};
	const SpecialRow kSpecialChests[] = {
#define OD_SPECIAL_CHEST(key, type, n, ...) {key, type, n, __VA_ARGS__},
#include "SpecialChests.gen.inc"
#undef OD_SPECIAL_CHEST
	};
	const std::pair<const char*, const char*> kSpecialDescs[] = {
#define OD_SPECIAL_DESC(key, text) {key, text},
#include "SpecialChests.gen.inc"
#undef OD_SPECIAL_DESC
	};
	const std::pair<int, int> kWraithIcons[] = {
#define OD_WRAITH_ICON(unlockType, itemID) {unlockType, itemID},
#include "SpecialChests.gen.inc"
#undef OD_WRAITH_ICON
	};
}

namespace GameStatsManager
{
	// 0x2e98b0
	void createSpecialChestItems(std::map<std::string, ax::RefPtr<GJRewardItem>>& out)
	{
		for (const auto& c : kSpecialChests)
			out[c.key] = makeItem(c.rewardType, c.count, c.objs);
	}

	// addSpecialRewardDescription (0x2ee540)
	std::string getSpecialRewardDescription(const std::string& key)
	{
		for (const auto& [k, text] : kSpecialDescs)
			if (key == k)
				return text;
		return {};
	}

	// m_wraithIcons
	bool isWraithIcon(int unlockType, int itemID)
	{
		return std::find(std::begin(kWraithIcons), std::end(kWraithIcons), std::pair<int, int>(unlockType, itemID)) != std::end(kWraithIcons);
	}

	GJRewardItem* treasureRoomChest(int id)
	{
		auto it = allChests().find(id);
		return it == allChests().end() ? nullptr : it->second.get();
	}

	GJRewardItem* unlockedTreasureRoomChest(int id)
	{
		auto it = unlockedChests().find(id);
		return it == unlockedChests().end() ? nullptr : it->second.get();
	}

	// 0x2eec60
	bool isSecretChestUnlocked(int id) { return unlockedChests().count(id) != 0; }

	void storeSecretChest(int id, GJRewardItem* item)
	{
		unlockedChests()[id] = item;
		GameManager::getInstance()->set<std::string>("gsm_trc_" + std::to_string(id), item->toSaveString());
	}

	// re-save after SecretRewardsLayer moves m_chestID to its slot
	void saveSecretChest(int id)
	{
		if (auto item = unlockedTreasureRoomChest(id))
			GameManager::getInstance()->set<std::string>("gsm_trc_" + std::to_string(id), item->toSaveString());
	}

	// 0x2eed40: null when already unlocked or short of keys
	GJRewardItem* unlockSecretChest(int id)
	{
		if (isSecretChestUnlocked(id))
			return nullptr;
		GJRewardItem* item = treasureRoomChest(id);
		if (!item)
			return nullptr;
		const int keys = getStat("21");
		const int c = item->_chestID;
		const int cost = c > 6000 ? 1 : c > 5000 ? 100 : c > 4000 ? 50 : c > 3000 ? 25 : c > 2000 ? 10 : c > 1000 ? 5 : 1;
		if (keys < cost)
			return nullptr;
		setStat("21", keys - cost);
		preProcessReward(item);
		registerRewardsFromItem(item);
		storeSecretChest(id, item);
		return item;
	}

	// rewardType 0 = all
	int countSecretChests(int rewardType, bool unlockedOnly)
	{
		const auto& m = unlockedOnly ? unlockedChests() : allChests();
		if (!rewardType)
			return (int)m.size();
		int n = 0;
		for (const auto& [id, item] : m)
			if (item->_rewardType == rewardType)
				n++;
		return n;
	}

	// m_allSpecialChestItems (+0x178); online chests' links are saved as "gsm_scitem_". An item in two chests may link to
	// a different one than in GD (table order).
	std::string specialChestForItem(int itemID, int unlockType)
	{
		static const std::map<std::string, std::string> linked = [] {
			std::map<std::string, std::string> r;
			for (const auto& c : kSpecialChests)
				for (int i = 0; i < c.count; i++)
					if (c.objs[i].type == 9)
						r[itemKey(c.objs[i].itemID, c.objs[i].unlockType)] = c.key;
			return r;
		}();
		const std::string k = itemKey(itemID, unlockType);
		std::string online = GameManager::getInstance()->get<std::string>("gsm_scitem_" + k);
		if (!online.empty())
			return online;
		auto it = linked.find(k);
		return it == linked.end() ? std::string() : it->second;
	}

	const std::vector<GJStoreItem>& storeItemArray() { return storeTables().array; }

	const GJStoreItem* storeItemForIndex(int index)
	{
		const auto& t = storeTables();
		auto it = t.byIndex.find(index);
		return it == t.byIndex.end() ? nullptr : &t.array[it->second];
	}

	const GJStoreItem* storeItemForKey(int itemID, int unlockType)
	{
		const auto& t = storeTables();
		auto it = t.byKey.find(itemKey(itemID, unlockType));
		return it == t.byKey.end() ? nullptr : &t.array[it->second];
	}

	// 0x2da140
	bool isStoreItemUnlocked(int index) { return GameManager::getInstance()->get<int>(purchasedKey(index)) != 0; }

	// 0x2da220: the price is stored as the purchased value
	bool purchaseItem(int index)
	{
		if (index <= 0 || isStoreItemUnlocked(index))
			return false;
		const GJStoreItem* item = storeItemForIndex(index);
		if (!item)
			return false;
		const char* key = item->currencyKey();
		const int have = getStat(key);
		if (have < item->price)
			return false;
		setStat(key, have - item->price);
		GameManager::getInstance()->set<int>(purchasedKey(index), item->price);
		return true;
	}

	// 0x2e9470: bought in a shop (m_allStoreItems -> isStoreItemUnlocked), in an unlocked treasure room chest, or in an
	// unlocked special chest
	bool isItemUnlocked(int type, int key)
	{
		if (const GJStoreItem* item = storeItemForKey(key, type); item && isStoreItemUnlocked(item->index))
			return true;
		const int chest = secretChestForItem(key, type);
		if (chest > 0 && isSecretChestUnlocked(chest))
			return true;
		const std::string special = specialChestForItem(key, type);
		return !special.empty() && isSpecialChestUnlocked(special);
	}

	// 0 if none
	int secretChestForItem(int itemID, int unlockType)
	{
		auto it = chestItems().find(itemKey(itemID, unlockType));
		return it == chestItems().end() ? 0 : it->second;
	}
}
