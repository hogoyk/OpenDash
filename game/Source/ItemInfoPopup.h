#pragma once

#include <string>

#include "PopupLayer.h"

// GD ItemInfoPopup (2.2091 create 0x3841e0, init 0x3842f0): one icon / colour / item with its title, GJItemIcon, how it
// is unlocked (achievement, shop, chest, special chest, default, "update 2.21"), the OK button and the "By <creator>" credit.
class ItemInfoPopup : public PopupLayer
{
public:
	static ItemInfoPopup* create(int itemID, int unlockType);

	// ItemInfoPopup::nameForUnlockType (0x3863b0); unlock type 12 (item) is named by the item id
	static std::string nameForUnlockType(int itemID, int unlockType);
	// AchievementManager::achievementForUnlock (0x3ca10): the achievement that unlocks the item, "" if none
	static std::string achievementForUnlock(int itemID, int unlockType);
	// the achievement's "limits" field (0 for an unknown id)
	static int limitForAchievement(const std::string& achievementID);
	// GameStatsManager::getItemUnlockState (0x2e9730): 0 nothing, 1 achievement, 2 secret chest, 3 special chest / wraith,
	// 4 shop, 5 secret shop, 6 community shop, 7 mechanic, 8 diamond shop
	static int getItemUnlockState(int itemID, int unlockType);
	// GameStatsManager::getSpecialUnlockDescription (0x2ee5d0): the description of the special chest holding the item
	static std::string getSpecialUnlockDescription(int itemID, int unlockType);
	// GameStatsManager m_accountIDForIcon / m_usernameForAccountID (setupIconCredits 0x2c9b90): 0 / "" if none
	static int accountIDForIcon(int itemID, int unlockType);
	static std::string usernameForAccountID(int accountID);

	int _itemID = 0;      // m_itemID
	int _unlockType = 0;  // m_unlockType
	int _accountID = 0;   // m_accountID (the credited creator)

	bool init(int itemID, int unlockType);

private:
	void onClose(ax::Node* sender);
	void onCredit(ax::Node* sender);
};
