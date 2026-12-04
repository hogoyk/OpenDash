#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "PopupLayer.h"

class ChallengesPage;
class CurrencyRewardLayer;
class LoadingCircle;
class MenuItemSpriteExtra;

namespace ax
{
	class Label;
}

// GJChallengeItem (2.209 create 0x2f6fc0, createFromString 0x2f6d50, encodeWithCoder 0x2f7140). Offsets: type +0x38, progress +0x3c/+0x40
// (cur/start), reward +0x48/+0x4c, goal +0x54/+0x58, id +0x60, completed +0x64 ("claimable"), slot +0x68, name +0x70; value = cur - start.
struct GJChallengeItem
{
	int type = 0;
	int progressCur = 0, progressStart = 0;
	int rewardCur = 0, rewardStart = 0;
	int goalCur = 0, goalStart = 0;
	int id = 0;
	bool completed = false;
	int slot = 0;
	std::string name;

	// GJChallengeItem::create (0x2f6fc0): goal / reward are the server values, the start offsets are random
	static std::shared_ptr<GJChallengeItem> create(int type, int goal, int reward, int id, const std::string& name);
	// GJChallengeItem::createFromString (0x2f6d50): "id,type,goal,reward,name" split on ','
	static std::shared_ptr<GJChallengeItem> createFromString(const std::string& str);

};
using ChallengeItemPtr = std::shared_ptr<GJChallengeItem>;

// ChallengeNode (2.209 init 0x9f2c0, onClaimReward 0xa03d0): one quest row (panel 300x70, name, collect text,
// reward icon, progress bar, "%i / %i" and the reward) or an empty placeholder with the timer.
class ChallengeNode : public ax::Node
{
public:
	static ChallengeNode* create(ChallengeItemPtr item, ChallengesPage* page, bool isNew);

	ChallengeItemPtr getItem() const { return _item; }
	bool isPlaceholder() const { return _placeholder; }
	// ChallengeNode +0x150: the claim button's position inside the node (menu position from init)
	ax::Vec2 getClaimPosition() const { return _claimPos; }

private:
	friend class ChallengesPage;

	bool init(ChallengeItemPtr item, ChallengesPage* page, bool isNew);
	void onClaimReward(MenuItemSpriteExtra* sender);

	ChallengeItemPtr _item;
	ChallengesPage* _page = nullptr;   // +0x140
	ax::Vec2 _claimPos;                // +0x150
	ax::Label* _timerLabel = nullptr;  // +0x158 (placeholder "00:00:00")
	bool _placeholder = false;         // +0x160

};

// ChallengesPage (2.209 init 0x9d7f0): the "Quests" popup: three quest slots, the dots for queued quests and the refresh
// timer. The quests come from getGJChallenges (server) and are kept in a file-local store.
class ChallengesPage : public PopupLayer
{
public:
	static ChallengesPage* create();
	~ChallengesPage() override;

	void show(Transitions = kScaleUp) override;
	void onKeyBack() override;

	// ChallengesPage::hasNewChallenge (2.209 0x9e210): slot 1..3 has a challenge whose claimable flag is set
	static bool hasNewChallenge();
	// GameStatsManager +0x238 m_challengeTime (the quests' expiry, seconds since the epoch; 0 = none):
	// DailyLevelPage::dailyStatusFailed (2.2091 0x170b90) retries only while it is <= 0
	static double challengeTime();

	// GD's virtual init / non-virtual createChallengeNode (2.2081 0x85350 / 0x860e0)
	bool init();
	ChallengeNode* createChallengeNode(int slot, bool animate, float delay, bool isNew);

private:
	friend class ChallengeNode;

	void onClose();
	void updateTimers(float = 0.f);
	void updateDots();
	void tryGetChallenges();
	void challengeStatusFinished();
	void challengeStatusFailed();
	void exitNodeAtSlot(int slot, float delay);
	void claimItem(ChallengeItemPtr item, ax::Vec2 point);
	void requestChallenges();
	void onChallengesResponse(const std::string& response);

	ax::Node* _buttonMenu = nullptr;             // +0x228
	CurrencyRewardLayer* _rewardLayer = nullptr; // +0x2d0 (created by the first claim, then reused)
	ax::Label* _timerLabel = nullptr;            // +0x2b8 "New quests in: ..."
	LoadingCircle* _loading = nullptr;           // +0x2c0
	std::vector<ax::Label*> _dots;               // +0x2b0 (chatFont "..." per slot)
	std::map<int, ChallengeNode*> _nodes;        // +0x2d8 (slot -> ChallengeNode)
	bool _requestDisabled = false;               // +0x2c8
	bool _timerDisabled = false;                 // +0x2c9
	std::shared_ptr<bool> _alive = std::make_shared<bool>(true);

};
