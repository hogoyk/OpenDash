#pragma once

#include <string>

#include "GameLevelManager.h"
#include "PopupLayer.h"

class GDMenu;
class LoadingCircle;
class GJGameLevel;
class DailyLevelPage;
namespace ax
{
	class Label;
	class Node;
}

// GD 2.2091 DailyLevelNode (init 0x172b80): the level tile of a DailyLevelPage, 380 x 116. With no level it is the
// "00:00:00" placeholder (black, opacity 75) that waits for the next level (m_needsDownloading).
class DailyLevelNode : public ax::Node {
public:
	static DailyLevelNode* create(GJGameLevel* level, DailyLevelPage* page, bool isNew);
	bool init(GJGameLevel* level, DailyLevelPage* page, bool isNew);
	void showSkipButton();          // 0x173890
	void onClaimReward(ax::Node* sender);   // 0x1738f0
	void onSkipLevel(ax::Node* sender);     // 0x173a20 (+ FLAlert_Clicked 0x173c60)

	GJGameLevel* _level = nullptr;      // +0x148 m_level
	DailyLevelPage* _page = nullptr;    // +0x150 m_page
	ax::Label* _timeLabel = nullptr;    // +0x158 m_timeLabel
	ax::Vec2 _claimPos;                 // +0x160 m_unkPoint (the reward menu's position)
	GDMenu* _skipButton = nullptr;      // +0x168 m_skipButton (the menu holding the skip button)
	bool _claimed = false;              // +0x170 m_unkBool
	bool _needsDownloading = false;     // +0x171
};

// GD 2.2091 DailyLevelPage (create 0x16f2e0, init 0x16f430): the Daily (type 0), Weekly (1) and Event (2) popup. GameLevelManager keeps
// the state; the page is its GJDailyLevelDelegate and LevelDownloadDelegate while open.
class DailyLevelPage : public PopupLayer,
					   public GameLevelManager::LevelDownloadDelegate,
					   public GameLevelManager::GJDailyLevelDelegate {
public:
	~DailyLevelPage() override;
	static DailyLevelPage* create(int type);
	// GameManager +0x450: the open page (CreatorLayer::sceneWillResume refreshes its node)
	static DailyLevelPage* s_openPage;

	int _type = 0;                          // +0x2dc m_type
	DailyLevelNode* _dailyNode = nullptr;   // +0x2d0 m_dailyNode
	int _downloadLevelID = -1;              // +0x2e0 m_downloadLevelID (-1 / -2 / -3)

	void createDailyNode(GJGameLevel* level, bool instant, float delay, bool isNew);   // 0x1711c0
	void exitDailyNode(DailyLevelNode* node, float delay);                             // 0x1714b0
	void claimLevelReward(DailyLevelNode* node, GJGameLevel* level, ax::Vec2 position); // 0x172590
	void skipDailyLevel(DailyLevelNode* node, GJGameLevel* level);                     // 0x172870
	// the per-type GameLevelManager value (m_dailyTimeLeft / m_dailyID / m_activeDailyID and their weekly / event twins)
	static GameLevelManager::DailyState& state(int type);

private:
	bool init(int type);
	void dailyStatusFinished(int type) override;            // 0x170880
	void dailyStatusFailed(int type, int error) override;   // 0x170b90
	void levelDownloadFinished(GJGameLevel* level) override;   // 0x170e00
	void levelDownloadFailed(int response) override;           // 0x170f50
	void tryGetDailyStatus();       // 0x170f70
	void downloadAndCreateNode();   // 0x171010
	void createNodeIfLoaded();      // 0x1710c0
	std::string getDailyTimeString(int seconds);   // 0x171580
	void updateTimers(float dt);    // 0x172210
	void onTheSafe();               // 0x172ab0

	GDMenu* _buttonMenu = nullptr;          // +0x228
	ax::Label* _timeLabel = nullptr;        // +0x2b0 m_timeLabel
	LoadingCircle* _timeCircle = nullptr;   // +0x2b8 m_timeCircle (status, 0.28)
	LoadingCircle* _nodeCircle = nullptr;   // +0x2c0 m_nodeCircle (download, 0.5)
	bool _statusFailed = false;             // +0x2c8 (the "update" reply: circles stay hidden)
	bool _timerExpired = false;             // +0x2c9
	bool _gettingDailyStatus = false;       // +0x2ca m_gettingDailyStatus
	bool _downloadStarted = false;          // +0x2d8 m_downloadStarted
};
