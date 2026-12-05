#pragma once
#include "axmol/2d/Layer.h"
#include "axmol/base/Map.h"
#include "axmol/math/Vec2.h"
#include "BoomScrollLayer.h"
#include "DialogLayer.h"

namespace ax
{
	class Label;
	class Node;
	class Scene;
	class Sprite;
}
class MenuItemSpriteExtra;
class GJRewardItem;

// GD 2.2091 SecretRewardsLayer (0x568040): the treasure room.
class SecretRewardsLayer : public ax::Layer, public DialogDelegate, public BoomScrollLayerDelegate
{
public:
	// 0x567ee0; fromShop = start on the shops page
	static ax::Scene* scene(bool fromShop);
	static SecretRewardsLayer* create(bool fromShop);
	bool init(bool fromShop);
	void onExit() override;   // 0x56d8f0

	void dialogClosed(DialogLayer* dialog) override;   // 0x56c350
	void scrollLayerMoved(ax::Vec2 position) override;  // 0x56a7d0

private:
	void onBack();                                   // 0x56d700
	void onSwitchPage(ax::Node* sender);             // 0x56a710
	void onChestType(ax::Node* sender);              // 0x56aa80
	void updateBackButton();                         // 0x56abd0
	void createSecondaryLayer(int chestType);        // 0x56ad10
	std::vector<ax::Layer*> generateChestItems(int chestType);   // 0x56b170
	void onSelectItem(ax::Node* sender);             // 0x56bb80
	void onShop(ax::Node* sender);                   // 0x56c130
	void onSpecialItem(ax::Node* sender);            // 0x56c540
	void switchToOpenedState(MenuItemSpriteExtra* button);   // 0x56c960
	void updateUnlockedLabel();                      // 0x56ca40
	void onGoldChest(ax::Node* sender);              // 0x56ce20
	void fadeInOutMusic();                           // 0x56d520
	void updateUnlockedGoldLabel();                  // 0x56d590
	void showDialog01();                             // 0x56d930 Scratch
	void showDialog03();                             // 0x56f230 Potbor
	void showDialogMechanic();                       // 0x5704d0
	void showDialogDiamond();                        // 0x571740
	void showShopDialog(const ax::Vector<DialogObject*>& lines, int background, int tag, bool canEnter);
	void openShop(int shopType);
	void showRewardLayer(GJRewardItem* item);

	ax::Layer* _mainLayer = nullptr;                 // m_mainLayer
	ax::Sprite* _backgroundSprite = nullptr;         // m_backgroundSprite
	ax::Sprite* _backSprite = nullptr;               // m_backSprite
	ax::Label* _keysLabel = nullptr;                 // m_keysLabel
	ax::Sprite* _keySprite = nullptr;                // m_keySprite
	ax::Label* _goldKeysLabel = nullptr;             // m_goldKeysLabel
	ax::Sprite* _goldKeySprite = nullptr;            // m_goldKeySprite
	ax::Label* _chestLabel = nullptr;                // m_chestLabel
	ax::Label* _goldPriceSprite = nullptr;           // m_goldPriceSprite
	ax::Map<int, ax::Label*> _chestCounters;         // m_chestCounters
	BoomScrollLayer* _mainScrollLayer = nullptr;     // m_mainScrollLayer
	ax::Layer* _secondaryLayer = nullptr;            // m_secondaryLayer
	BoomScrollLayer* _secondaryScrollLayer = nullptr;// m_secondaryScrollLayer
	ax::Label* _chestCounter = nullptr;              // m_chestCounter
	MenuItemSpriteExtra* _leftButton = nullptr;      // m_leftButton
	MenuItemSpriteExtra* _rightButton = nullptr;     // m_rightButton
	bool _inMainLayer = false;                       // m_inMainLayer
	bool _keypadEnabled = true;                      // CCLayer::setKeypadEnabled
	int _rewardType = 0;                             // m_rewardType
	int _scratchDialogIndex = 0;                     // m_scratchDialogIndex
	int _potborDialogIndex = 0;                      // m_potborDialogIndex
	int _mechanicDialogIndex = 0;                    // m_mechanicDialogIndex
	int _diamondDialogIndex = 0;                     // m_diamondDialogIndex
};
