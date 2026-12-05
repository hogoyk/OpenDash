#pragma once

#include <string>
#include <vector>

// GD 2.2091 GJStoreItem (GameStatsManager::addStoreItem 0x2d9f30 builds them): one item of a shop. GD keeps each field as a
// SeedValueRSV (value + random seed); the plain values are kept here.
struct GJStoreItem
{
	int index = 0;        // +0x140 m_index: the key of m_storeItems and of the purchased dict
	int typeID = 0;       // +0x14c m_typeID: the item's id
	int unlockType = 0;   // +0x158 m_unlockType
	int price = 0;        // +0x164 m_price
	int shopType = 0;     // +0x170 m_shopType: 0 shop, 1 secret, 2 community, 3 mechanic, 4 diamond, 5 paths

	// GJStoreItem::getCurrencyKey: stat "29" (diamonds) for the diamond shop, else "14" (orbs)
	const char* currencyKey() const { return shopType == 4 ? "29" : "14"; }
};

// GameStatsManager's store (2.2091; SpecialChests.cpp). The table is createStoreItems (0x2d7220), StoreItemUnlocks.inc.
// Bought items: m_purchasedItems (GS_6) "%i" index -> price, saved as "gsm_gs6_<index>".
namespace GameStatsManager
{
	// m_storeItemArray (+0x208): every item in addStoreItem order
	const std::vector<GJStoreItem>& storeItemArray();
	// m_storeItems (+0x158) objectForKey(index); nullptr if none
	const GJStoreItem* storeItemForIndex(int index);
	// m_allStoreItems (+0x150) objectForKey(getItemKey(itemID, unlockType)) (the last item added for a key wins)
	const GJStoreItem* storeItemForKey(int itemID, int unlockType);
	// 0x2da140: "%i" index in m_purchasedItems
	bool isStoreItemUnlocked(int index);
	// 0x2da220: unbought, known and affordable -> the price comes off the currency stat ("14" / "29") and the item is bought
	bool purchaseItem(int index);
}
