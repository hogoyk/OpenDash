#include "DailyLevelPage.h"
#include "GameToolbox/rand.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <new>
#include <string>

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ChallengesPage.h"
#include "CurrencyRewardLayer.h"
#include "DialogLayer.h"
#include "GetGJRewards.h"
#include "RewardUnlockLayer.h"
#include "GDMenu.h"
#include "GJChestSprite.h"
#include "GJGameLevel.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "LevelBrowserLayer.h"
#include "LevelCell.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/audio.h"

USING_NS_AX;

DailyLevelPage* DailyLevelPage::s_openPage = nullptr;

// The pieces the page calls into other ports (rewards, the dialog layer, the safe browser)
namespace DailyRewardHooks
{
	// GameStatsManager::hasCompletedDailyLevel (2.2091)
	bool hasCompletedDailyLevel(int dailyID);
	// dailyStatusFailed's error 3: DialogObject::create("The Mechanic", "Please <cg>update</c> your <cl>application</c> to download
	// this <cy>level</c>.", 37, 1.0, false, white) -> createDialogLayer(obj, null, 4), addToMainScene, animateIn (FUN_175a20)
	void showUpdateDialog();
	// claimLevelReward's FUN_2e69d0 (GameStatsManager): a reward item shows in a RewardUnlockLayer added to the page
	// (true); null = the daily diamonds (false: the caller shows them)
	bool claimAndShowReward(DailyLevelPage* page, GJGameLevel* level, Vec2 position);
	void openSafe(int type);
}

bool DailyRewardHooks::hasCompletedDailyLevel(int dailyID)
{
	return GameStatsManager::hasCompletedDailyLevel(dailyID);
}

// claimLevelReward (2.2091 0x172590): RewardUnlockLayer::create(item->m_rewardType, null) added to the page, then the
// item handed over (showCollectReward: rewardItem, close / wrong label hidden, rewardCollected, playRewardEffect)
bool DailyRewardHooks::claimAndShowReward(DailyLevelPage* page, GJGameLevel* level, Vec2)
{
	GJRewardItem* item = GameStatsManager::completedDailyLevel(level);
	if (!item)
		return false;
	auto layer = RewardUnlockLayer::create(item->_rewardType, nullptr);
	page->addChild(layer);
	layer->showCollectReward(item);
	return true;
}

// onTheSafe (2.2091 0x172ab0): FUN_1403eaf40's search object in a LevelBrowserLayer scene, CCTransitionFade 0.5.
// NOT PORTED: GameManager +0x2e4 = 1 (its reader is not checked)
void DailyRewardHooks::openSafe(int type)
{
	Director::getInstance()->pushScene(TransitionFade::create(0.5f,
		LevelBrowserLayer::scene(LevelBrowserLayer::safeSearchObject(type))));
}

void DailyRewardHooks::showUpdateDialog()
{
	auto d = DialogLayer::create(DialogObject::create("The Mechanic",
		"Please <cg>update</c> your <cl>application</c> to download this <cy>level</c>.", 37, 1.f, false,
		Color32(255, 255, 255, 255)), 4);
	d->addToMainScene();
	const auto win = Director::getInstance()->getCanvasSize();
	d->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	d->animateIn(1);
}

namespace
{
	// _ftime64: seconds + millitm / 1000
	double nowSeconds()
	{
		using namespace std::chrono;
		return (double)duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count() / 1000.0;
	}

	// GameToolbox::getTimeString (2.2091 0x6ff30); r8 keeps the seconds for "%imin %02dsec" (0x6ffd3)
	std::string getTimeString(int seconds, bool shortForm)
	{
		const float s = (float)seconds;
		const int d = (int)std::floor(s / 86400.f);
		float rest = s - (float)d * 86400.f;
		const int h = (int)std::floor(rest / 3600.f);
		rest -= (float)(h * 3600);
		const int m = (int)std::floor(rest / 60.f);
		const int sec = (int)(rest - (float)(m * 60));
		if (m + h + d < 1) return fmt::format("{}sec", sec);
		if (h + d < 1) return shortForm ? fmt::format("{}min", m) : fmt::format("{}min {:02d}sec", m, sec);
		if (d < 1) return fmt::format("{}h {}min", h, m);
		return fmt::format("{}days {}h", d, h);
	}

	// the daily diamonds (DailyLevelNode::init 0x172b80 / claimLevelReward 0x172590): stars 2..10, 10 -> 20,
	// else floor((stars + 2) * 0.5)
	int dailyDiamonds(int stars)
	{
		if ((unsigned)(stars - 2) < 9u)
			return stars == 10 ? 20 : (int)std::floor((float)(stars + 2) * 0.5f);
		return 0;
	}
}

GameLevelManager::DailyState& DailyLevelPage::state(int type)
{
	static GameLevelManager::DailyState none;
	auto glm = GameLevelManager::getInstance();
	if (type >= 0 && type <= 2) return glm->_daily[type];
	none = {};
	return none;
}

// DailyLevelNode

DailyLevelNode* DailyLevelNode::create(GJGameLevel* level, DailyLevelPage* page, bool isNew)
{
	auto ret = new (std::nothrow) DailyLevelNode();
	if (ret && ret->init(level, page, isNew))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// DailyLevelNode::init (2.2091 0x172b80)
bool DailyLevelNode::init(GJGameLevel* level, DailyLevelPage* page, bool isNew)
{
	if (!Node::init()) return false;
	_level = level;
	_page = page;
	const int type = page->_type;
	const char* crown = type == 1 ? "gj_weeklyCrown_001.png" : type == 2 ? "gj_eventCrown_001.png" : "gj_dailyCrown_001.png";
	const char* bgName = type == 1 ? "GJ_square05.png" : type == 2 ? "GJ_square04.png" : "GJ_square02.png";
	const bool completed = _level && _level->_orbCompletion >= 100;
	if (completed) bgName = "GJ_square03.png";

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString(bgName), Rect(0.f, 0.f, 80.f, 80.f));
	if (type == 1 && !completed) bg->setColor(Color32(175, 175, 175, 255));
	bg->setContentSize(Size(380.f, 116.f));
	bg->setPosition(Vec2(0.f, 0.f));
	addChild(bg, 1);

	if (!_level)
	{
		bg->setColor(Color32(0, 0, 0, 255));
		bg->setOpacity(75);
		_timeLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "00:00:00");
		_timeLabel->setScale(0.5f);
		addChild(_timeLabel);
		_needsDownloading = true;
		return true;
	}

	// LevelCell (FUN_148900: 360 x 90), +0x242 = no edge lines
	LevelCell* cell = LevelCell::create(level, 360.f, 90.f);
	cell->setNoSeparators();
	cell->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(cell, 2);
	cell->setPosition(Vec2(-180.f, -47.f));

	auto crownSpr = Sprite::createWithSpriteFrameName(crown);
	addChild(crownSpr, 2);
	crownSpr->setPosition(Vec2(0.f, 70.f));

	if (isNew)
	{
		auto newLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "New!");
		newLabel->setAnchorPoint(Vec2(1.f, 1.f));
		newLabel->setPosition(Vec2(182.f, 53.f));
		newLabel->setScale(0.6f);
		addChild(newLabel, 3);
	}

	if (completed)
	{
		auto rewardSpr = Sprite::createWithSpriteFrameName("GJ_rewardBtn_001.png");
		rewardSpr->setScale(1.f);
		auto rewardBtn = OnlineUI::item(rewardSpr, [this](Node* s) { onClaimReward(s); });
		rewardBtn->setSizeMult(1.1f);
		auto menu = GDMenu::create();
		menu->addChild(rewardBtn);
		addChild(menu, 10);
		menu->setPosition(Vec2(150.f, -2.f));
		_claimPos = menu->getPosition();
		if (auto btn = cell->_button)
		{
			if (auto img = btn->getSprite()) img->setScale(0.4f);   // getNormalImage()->setScale(0.4) (vtable +0xa0)
			btn->setPosition(btn->getPosition() + Vec2(-55.f, 0.f));
		}
	}

	{
		int n = level->_dailyNumber;
		if (n > 200000) n -= 200000;
		else if (n > 100000) n -= 100000;
		auto num = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("#{}", n));
		num->setColor(Color32(0, 0, 0, 255));   // DAT_140702f84
		num->setOpacity(150);
		num->setAnchorPoint(Vec2(1.f, 0.f));
		num->setScale(0.6f);
		addChild(num, 3);
		num->setPosition(Vec2(183.f, -51.f));
	}

	auto skipSpr = Sprite::createWithSpriteFrameName("GJ_deleteBtn_001.png");
	skipSpr->setScale(0.7f);
	auto skipBtn = OnlineUI::item(skipSpr, [this](Node* s) { onSkipLevel(s); });
	_skipButton = GDMenu::create();
	_skipButton->addChild(skipBtn);
	addChild(_skipButton, 10);
	_skipButton->setPosition(Vec2(-186.f, 54.f));
	_skipButton->setVisible(false);

	auto bonus = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Bonus:");
	addChild(bonus, 10);
	bonus->setAnchorPoint(Vec2(1.f, 0.5f));
	bonus->setScale(0.6f);
	Node* anchor;
	float xoff;
	if (type == 1 || type == 2)
	{
		auto chest = GJChestSprite::create(3);
		addChild(chest, 10);
		chest->setScale(0.3f);
		chest->setPosition(Vec2(30.f, -84.f));
		anchor = chest;
		xoff = -25.f;
	}
	else
	{
		auto diamond = Sprite::createWithSpriteFrameName("GJ_bigDiamond_001.png");
		addChild(diamond, 10);
		diamond->setScale(0.8f);
		auto count = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}x", dailyDiamonds(_level->_stars)));
		addChild(count, 10);
		count->setAnchorPoint(Vec2(1.f, 0.5f));
		count->setScale(0.6f);
		const float dw = diamond->getContentSize().width * diamond->getScale();
		const float cw = count->getContentSize().width * count->getScale();
		const float bw = bonus->getContentSize().width * bonus->getScale();
		diamond->setPosition(Vec2((bw + cw + dw + 25.f) * 0.5f - dw * 0.5f, -84.f));
		count->setPosition(diamond->getPosition() + Vec2(-20.f, 0.f));
		anchor = count;
		xoff = -cw - 5.f;
	}
	bonus->setPosition(anchor->getPosition() + Vec2(xoff, 0.f));
	return true;
}

// DailyLevelNode::showSkipButton (2.2091 0x173890): the skip menu shows (and is enabled, vtable +0x410) unless the
// level is completed
void DailyLevelNode::showSkipButton()
{
	if (!_skipButton || (_level && _level->_orbCompletion > 99))
		return;
	_skipButton->setVisible(true);
	_skipButton->setEnabled(true);
}

// DailyLevelNode::onClaimReward (2.2091 0x1738f0): once; the point is the node + the reward menu position; gold02.ogg
// except on the weekly page; the button hides and disables
void DailyLevelNode::onClaimReward(Node* sender)
{
	if (_claimed)
		return;
	_claimed = true;
	_page->claimLevelReward(this, _level, getPosition() + _claimPos);
	if (_page->_type != 1)
		GameToolbox::playEffect("gold02.ogg");
	sender->setVisible(false);
	if (auto item = dynamic_cast<MenuItem*>(sender)) item->setEnabled(false);
}

// DailyLevelNode::onSkipLevel (2.2091 0x173a20) + FLAlert_Clicked (0x173c60)
void DailyLevelNode::onSkipLevel(Node*)
{
	if (_claimed)
		return;
	const int type = _page->_type;
	const char* what = type == 0 ? "daily level" : type == 1 ? "weekly demon" : type == 2 ? "event level" : "NA";
	const std::string desc = fmt::format("There is a <cy>new</c> {} available.\nSkip the current level and load the next?", what);
	Object* self = this;
	self->retain();
	auto alert = AlertLayer::create("Skip level", desc, "Cancel", "Skip", 330.f,
		[self](Node*) { self->release(); },
		[this, self](Node*) {
			_claimed = true;
			if (getParent()) _page->skipDailyLevel(this, _level);
			self->release();
		});
	alert->show();
}

// DailyLevelPage

DailyLevelPage* DailyLevelPage::create(int type)
{
	auto ret = new (std::nothrow) DailyLevelPage();
	if (ret && ret->init(type))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// the destructor (2.2091 0x16f0a0): GameManager +0x450 and GameLevelManager's two delegates let go of the page
DailyLevelPage::~DailyLevelPage()
{
	if (s_openPage == this) s_openPage = nullptr;
	auto glm = GameLevelManager::getInstance();
	if (glm->_dailyDelegate == this) glm->_dailyDelegate = nullptr;
	if (glm->_levelDownloadDelegate == this) glm->_levelDownloadDelegate = nullptr;
}

// DailyLevelPage::init (2.2091 0x16f430)
bool DailyLevelPage::init(int type)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);   // CCLayerColor (0, 0, 0, 150)
	_type = type;
	const char* labelName = type == 1 ? "weeklyLevelLabel_001.png" : type == 2 ? "eventLevelLabel_001.png" : "dailyLevelLabel_001.png";
	const char* cornerName = type == 1 ? "gauntletCorner_001.png" : "dailyLevelCorner_001.png";
	const char* bgName = type == 0 ? "GJ_square01.png" : "GJ_square05.png";
	_downloadLevelID = type == 1 ? -2 : type == 2 ? -3 : -1;
	s_openPage = this;

	const Vec2 winV = Director::getInstance()->getVisibleSize(); const Size win(winV.x, winV.y);
	const float w = win.width, h = win.height;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString(bgName), Rect(0, 0, 80, 80));
	panel->setOpacity(255);
	panel->setContentSize(Size(420.f, 280.f));
	_mainLayer->addChild(panel, -1);
	panel->setPosition(w * 0.5f, h * 0.5f);
	if (type == 2)
	{
		panel->setColor(Color32(190, 47, 242, 255));   // (0xbe, 0x2f, 0xf2)
		panel->setOpacity(255);
	}

	auto label = Sprite::createWithSpriteFrameName(labelName);
	_mainLayer->addChild(label, 20);
	label->setPosition(w * 0.5f, h * 0.5f + 140.f - 29.f);

	for (int i = 0; i < 4; i++)
	{
		auto corner = Sprite::createWithSpriteFrameName(cornerName);
		_mainLayer->addChild(corner, 8);
		if (type == 1)
		{
			auto square = Sprite::createWithSpriteFrameName("whiteSquare20_001.png");
			square->setScaleX(0.3f);
			square->setScaleY(0.8f);
			square->setColor(Color32(0, 0, 0, 255));
			square->setRotation(-45.f);
			square->setPosition(2.f, 2.f);
			corner->addChild(square, 1);
			corner->setScale(0.63f);
		}
		float px = 185.f, py = 115.f;
		if (i == 0) px = -185.f, py = -115.f;
		else if (i == 1)
		{
			px = -185.f;
			corner->setScaleY(corner->getScaleY() * -1.f);
		}
		else if (i == 2)
		{
			corner->setScaleX(corner->getScaleX() * -1.f);
			corner->setScaleY(corner->getScaleY() * -1.f);
			corner->setVisible(false);
		}
		else
		{
			py = -115.f;
			corner->setScaleX(corner->getScaleX() * -1.f);
		}
		corner->setPosition(w * 0.5f + px, h * 0.5f + py);
	}

	auto closeItem = OnlineUI::item(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); });
	closeItem->setSizeMult(1.6f);
	_buttonMenu = GDMenu::create();
	_buttonMenu->addChild(closeItem);
	_buttonMenu->setPosition(w * 0.5f - 210.f + 10.f, h * 0.5f + 140.f - 10.f);
	_mainLayer->addChild(_buttonMenu, 10);

	auto safeItem = OnlineUI::item(Sprite::createWithSpriteFrameName("GJ_safeBtn_001.png"), [this](Node*) { onTheSafe(); });
	safeItem->setSizeMult(1.6f);
	_buttonMenu->addChild(safeItem);
	safeItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2(w * 0.5f + 210.f - 30.f, h * 0.5f + 140.f - 30.f)));

	_timeLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), getDailyTimeString(0));
	_mainLayer->addChild(_timeLabel, 20);
	_timeLabel->setScale(type == 2 ? 0.4f : 0.5f);
	_timeLabel->setAnchorPoint(Vec2(0.f, 0.5f));
	_timeLabel->setPosition(w * 0.5f - _timeLabel->getScale() * _timeLabel->getContentSize().width * 0.5f, h * 0.5f - 140.f + 15.f);

	schedule([this](float dt) { updateTimers(dt); }, 1.f, "updateTimers");

	// LoadingCircle::show with m_parentLayer = the main layer (z 105), m_fade off
	_timeCircle = LoadingCircle::create();
	_mainLayer->addChild(_timeCircle, 105);
	_timeCircle->getCircle()->setPosition(w * 0.5f, h * 0.5f - 140.f + 17.f);
	_timeCircle->getCircle()->setScale(0.28f);
	_timeCircle->setVisible(false);
	_nodeCircle = LoadingCircle::create();
	_mainLayer->addChild(_nodeCircle, 105);
	_nodeCircle->getCircle()->setPosition(w * 0.5f, h * 0.5f);
	_nodeCircle->getCircle()->setScale(0.5f);
	_nodeCircle->setVisible(false);

	auto glm = GameLevelManager::getInstance();
	auto& st = state(type);
	if ((double)st.timeLeft < nowSeconds())
	{
		st.timeLeft = 0;
		st.id = 0;
	}
	if (st.active > 0)
	{
		GJGameLevel* level = DailyRewardHooks::hasCompletedDailyLevel(st.active) ? nullptr : glm->getSavedDailyLevel(st.active);
		createDailyNode(level, true, 0.f, false);
	}
	if (st.timeLeft > 0)
		dailyStatusFinished(type);
	else
	{
		if (type != 2)
		{
			_timeLabel->setVisible(false);
			_timeCircle->setVisible(true);
		}
		glm->getGJDailyLevelState(type);
		if (!_dailyNode) _nodeCircle->setVisible(true);
	}
	glm->_dailyDelegate = this;
	glm->_levelDownloadDelegate = this;
	return true;
}

// DailyLevelPage::dailyStatusFinished (2.2091 0x170880)
void DailyLevelPage::dailyStatusFinished(int)
{
	updateTimers(0.f);
	_timeLabel->setVisible(true);
	updateTimers(0.f);
	unschedule("updateTimers");
	schedule([this](float dt) { updateTimers(dt); }, 1.f, "updateTimers");
	_timeCircle->setVisible(false);
	auto& st = state(_type);
	if (DailyRewardHooks::hasCompletedDailyLevel(st.id) || st.active >= st.id)
		return;
	if (!_dailyNode)
	{
		_nodeCircle->setVisible(true);
		GameLevelManager::getInstance()->downloadLevel(_downloadLevelID);
	}
	else if (!_dailyNode->_needsDownloading)
		_dailyNode->showSkipButton();
	else
	{
		if (_dailyNode->_timeLabel) _dailyNode->_timeLabel->setString("00:00:00");
		exitDailyNode(_dailyNode, 0.f);
		downloadAndCreateNode();
	}
}

// DailyLevelPage::dailyStatusFailed (2.2091 0x170b90): error 3 (the "-2" reply) = The Mechanic asks for an update;
// otherwise a retry in 5 s while the quests have no expiry (GameStatsManager +0x238 m_challengeTime <= 0)
void DailyLevelPage::dailyStatusFailed(int, int error)
{
	if (error == 3)
	{
		_statusFailed = true;
		DailyRewardHooks::showUpdateDialog();
	}
	else if (ChallengesPage::challengeTime() <= 0.0)
	{
		runAction(Sequence::create(DelayTime::create(5.f), CallFunc::create([this] { tryGetDailyStatus(); }), nullptr));
	}
	if (_statusFailed)
	{
		_timeCircle->setVisible(false);
		_nodeCircle->setVisible(false);
	}
}

// DailyLevelPage::levelDownloadFinished (2.2091 0x170e00): a daily level of this page's newest or active id
void DailyLevelPage::levelDownloadFinished(GJGameLevel* level)
{
	if (!level || level->_dailyNumber < 1)
		return;
	const auto& st = state(_type);
	if (level->_dailyNumber != st.id && level->_dailyNumber != st.active)
		return;
	_nodeCircle->setVisible(false);
	if (!_downloadStarted)
		createDailyNode(level, false, 0.f, true);
}

// DailyLevelPage::levelDownloadFailed (2.2091 0x170f50)
void DailyLevelPage::levelDownloadFailed(int response)
{
	if (response == -1)
		_nodeCircle->setVisible(false);
}

// DailyLevelPage::tryGetDailyStatus (2.2091 0x170f70)
void DailyLevelPage::tryGetDailyStatus()
{
	if (_gettingDailyStatus)
	{
		_timeCircle->setVisible(false);
		_nodeCircle->setVisible(false);
		return;
	}
	_gettingDailyStatus = true;
	GameLevelManager::getInstance()->getGJDailyLevelState(_type);
}

// DailyLevelPage::downloadAndCreateNode (2.2091 0x171010)
void DailyLevelPage::downloadAndCreateNode()
{
	_downloadStarted = true;
	GameLevelManager::getInstance()->downloadLevel(_downloadLevelID);
	runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([this] { createNodeIfLoaded(); }), nullptr));
}

// DailyLevelPage::createNodeIfLoaded (2.2091 0x1710c0)
void DailyLevelPage::createNodeIfLoaded()
{
	_downloadStarted = false;
	const int id = state(_type).id;
	if (id < 1)
		return;
	GJGameLevel* level = GameLevelManager::getInstance()->getSavedDailyLevel(id);
	if (!level)
	{
		_nodeCircle->setVisible(true);
		return;
	}
	createDailyNode(level, false, 0.f, true);
}

// DailyLevelPage::createDailyNode (2.2091 0x1711c0)
void DailyLevelPage::createDailyNode(GJGameLevel* level, bool instant, float delay, bool isNew)
{
	if (_dailyNode)
		return;
	const Vec2 winV = Director::getInstance()->getVisibleSize(); const Size win(winV.x, winV.y);
	auto node = DailyLevelNode::create(level, this, isNew);
	_mainLayer->addChild(node);
	node->setPosition(win.width * 0.5f, win.height * 0.5f - 8.f);
	if (level && level->_dailyNumber < state(_type).id && node->_skipButton
		&& (!node->_level || node->_level->_orbCompletion < 100))
	{
		node->_skipButton->setVisible(true);
		node->_skipButton->setEnabled(true);
	}
	if (!instant)
	{
		node->setVisible(false);
		const Vec2 pos = node->getPosition();
		node->setPosition(OnlineUI::screenRight() + 180.f, pos.y);
		node->runAction(Sequence::create(DelayTime::create(delay), Show::create(),
										 EaseElasticOut::create(MoveTo::create(0.5f, pos), 0.6f), nullptr));
	}
	_dailyNode = node;
}

// DailyLevelPage::exitDailyNode (2.2091 0x1714b0)
void DailyLevelPage::exitDailyNode(DailyLevelNode* node, float delay)
{
	if (!node)
		return;
	if (node == _dailyNode)
		_dailyNode = nullptr;
	node->runAction(Sequence::create(DelayTime::create(delay),
									 EaseElasticIn::create(MoveTo::create(0.5f, Vec2(-160.f, node->getPosition().y)), 1.2f),
									 RemoveSelf::create(), nullptr));
}

// DailyLevelPage::getDailyTimeString (2.2091 0x171580)
std::string DailyLevelPage::getDailyTimeString(int seconds)
{
	if (_type == 2)
	{
		if (std::roundf((float)GameToolbox::crand() / 32767.f * 1000.f) == 187.f)
			return "This message is extremely rare.";
		static const char* const kText[] = {
			"New event level in ... ?", "Events are pretty random", "Next event in random hours from now",
			"When is the next event?", "NEW EVENT! .... soon", "Why did I program this...", "I believe in you",
			"You can do it", "Next one is a banger", "This is fun", "I can't find anything", "Why is this a thing?",
			"Do or do not. There is no try", "The cake is a lie", "Challenge accepted", "I wonder what's next",
			"Welcome to the event", "Jump cube, jump", "No event for you", "This looks interesting",
			"Something epic is coming...", "Unlocking something... or not", "This could be legendary",
			"I wonder if it's a demon?", "A wild event appears!", "Let me cook", "Please wait, cooking.",
			"I don't think it's coming", "Geometry Dashn't", "Uber gamer moment",
		};
		const int i = (int)std::roundf((float)GameToolbox::crand() / 32767.f * 30.f);
		return i >= 0 && i < 30 ? kText[i] : "Free event is free";
	}
	const char* name = _type == 0 ? "Daily Level" : _type == 1 ? "Weekly Demon" : "NA";
	return fmt::format("New {} in: {}", name, getTimeString(seconds, false));
}

// DailyLevelPage::updateTimers (2.2091 0x172210)
void DailyLevelPage::updateTimers(float)
{
	auto& st = state(_type);
	if (st.timeLeft <= 0)
		return;
	int left = (int)((double)st.timeLeft - nowSeconds());
	if (left < 0) left = 0;
	const std::string text = getDailyTimeString(left);
	if (_type != 2)
	{
		_timeLabel->setString(text);
		if (_dailyNode && _dailyNode->_timeLabel) _dailyNode->_timeLabel->setString(text);
	}
	if (left < 1 && !_timerExpired)
	{
		_timerExpired = true;
		if (_type != 2)
		{
			_timeCircle->setVisible(true);
			_timeLabel->setVisible(false);
		}
		st.timeLeft = 0;
		st.id = 0;
		tryGetDailyStatus();
		_gettingDailyStatus = false;
	}
}

// DailyLevelPage::claimLevelReward (2.2091 0x172590)
void DailyLevelPage::claimLevelReward(DailyLevelNode* node, GJGameLevel* level, Vec2 position)
{
	if (!DailyRewardHooks::claimAndShowReward(this, level, position))
		addChild(CurrencyRewardLayer::create(0, 0, 0, dailyDiamonds(level->_stars), 0, 0, 0, 0, position, 0, 0.f, 1.f));
	exitDailyNode(node, 0.f);
	if (level->_dailyNumber < state(_type).id)
		downloadAndCreateNode();
	else
		createDailyNode(nullptr, false, 0.5f, false);
}

// DailyLevelPage::skipDailyLevel (2.2091 0x172870)
void DailyLevelPage::skipDailyLevel(DailyLevelNode* node, GJGameLevel* level)
{
	if (node != _dailyNode)
		return;
	const auto& st = state(_type);
	if (level->_dailyNumber != st.active || st.active >= st.id)
		return;
	exitDailyNode(node, 0.f);
	_downloadStarted = true;
	GameLevelManager::getInstance()->downloadLevel(_downloadLevelID);
	runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([this] { createNodeIfLoaded(); }), nullptr));
}

// DailyLevelPage::onTheSafe (2.2091 0x172ab0): the vault browser of this type, CCTransitionFade 0.5; GameManager
// +0x2e4 = 1
void DailyLevelPage::onTheSafe()
{
	DailyRewardHooks::openSafe(_type);
}
