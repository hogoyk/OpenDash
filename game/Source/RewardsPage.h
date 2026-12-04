#pragma once

#include "PopupLayer.h"

class RewardUnlockLayer;   // (forward only: its header pulls GJChestSprite.h)
class MenuItemSpriteExtra;

namespace ax
{
	class Node;
	class Label;
	namespace network
	{
		class HttpClient;
		class HttpResponse;
	}
}

// GD 2.2091 RewardsPage (FLAlertLayer subclass, init 0x561c90): the daily chest window. The getGJRewards request
// and its reply belong to GameLevelManager in GD; here they live in the page and report like its delegate.
class RewardsPage : public PopupLayer
{
	ax::Label* m_leftLabel = nullptr;               // the timer under the left chest
	ax::Label* m_rightLabel = nullptr;
	MenuItemSpriteExtra* m_leftChest = nullptr;     // tag 1
	MenuItemSpriteExtra* m_rightChest = nullptr;    // tag 2
	bool m_leftOpen = false;                        // +0x2c8
	bool m_rightOpen = false;                       // +0x2c9
	bool m_requesting = false;                      // GameLevelManager's "rew_stat" download marker

public:
	// m_openLayer: the chest being opened (RewardUnlockLayer::onClose clears it)
	RewardUnlockLayer* _openLayer = nullptr;

	static RewardsPage* create();
	bool init();

	void onReward(ax::Node* sender);
	void onFreeStuff(ax::Node* sender);
	// rewardsStatusFinished (0x562d20): the stored chest of `type` goes to the open layer when it is that chest's and
	// not collected yet; then the timers refresh and tick again from now
	void rewardsStatusFinished(int type);
	void rewardsStatusFailed();   // 0x562f80: retry in a second while no chest is stored
	void tryGetRewards();         // 0x563040
	void updateTimers();          // 0x563090

	// GameLevelManager::getGJRewards (2.2091 0x25ce00): rewardType 0 = the timers only, 1 / 2 = open that chest
	void getGJRewards(int rewardType);
	void onGetGJRewards(ax::network::HttpResponse* response);
};
