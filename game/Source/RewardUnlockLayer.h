#pragma once

#include "PopupLayer.h"
#include "GetGJRewards.h"
#include "GJChestSprite.h"

class RewardsPage;
class MenuItemSpriteExtra;
class CurrencyRewardLayer;

namespace ax
{
	class Label;
	class Menu;
}

// GD 2.2091 RewardUnlockLayer (init 0x5636c0): the chest falls in, shakes and opens; the reward plays once both the
// opening (step3) and the reward (showCollectReward) are there. Callers addChild it, then call showCollectReward.
class RewardUnlockLayer : public PopupLayer
{
public:
	static RewardUnlockLayer* create(int type, RewardsPage* page);
	bool init(int type, RewardsPage* page);
	~RewardUnlockLayer() override;

	// sets m_rewardItem; for an item that is not a RewardsPage chest or is of this chest's type: hides the close button
	// and error label, m_rewardCollected = true and, once the chest has opened, playRewardEffect. False for null.
	bool showCollectReward(GJRewardItem* item);
	void connectionTimeout();
	void playDropSound();
	void step2();
	void step3();
	void playRewardEffect();
	void showCloseButton();
	void playLabelEffect(int count, int type, ax::Node* sprite, ax::Vec2 position, float delay);
	void currencyWillExit(CurrencyRewardLayer* layer);
	void onClose();

	void onKeyBack() override {}   // keyBackClicked: empty (inline in 2.2091; the 2.206 body is empty)

	ax::Vector<ax::Node*> _backgroundObjects;   // m_backgroundObjects
	RewardsPage* _rewardsPage = nullptr;        // m_rewardsPage (retained)
	GJChestSprite* _chestSprite = nullptr;      // m_chestSprite
	int _chestType = 0;                         // m_chestType (+0x2b8)
	bool _rewardCollected = false;              // m_rewardCollected (+0x2bc)
	bool _animationPlayed = false;              // m_animationPlayed (+0x2bd)
	GJRewardItem* _rewardItem = nullptr;        // m_rewardItem (+0x2c0, retained)
	ax::Label* _wrongLabel = nullptr;           // m_wrongLabel "Something went wrong..."
	MenuItemSpriteExtra* _closeBtn = nullptr;   // m_closeBtn
	MenuItemSpriteExtra* _rewardBtn = nullptr;  // m_rewardBtn
	ax::Menu* _menu = nullptr;                  // +0x228
	float _unkFloat = 0.f;                      // m_unkFloat (+0x2e0): the CurrencyRewardLayer y offset
};
