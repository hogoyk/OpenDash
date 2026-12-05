#include "RewardsPage.h"

#include <chrono>
#include <cmath>

#include "GDMenu.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "MenuItemSpriteExtra.h"
#include "RewardUnlockLayer.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"

USING_NS_AX;

namespace
{
	// GameToolbox::getTimeString (2.2091 0x6ff30) with shortForm off
	std::string timeString(int seconds)
	{
		const float total = (float)seconds;
		const int days = (int)std::floor(total / 86400.f);
		float rest = total - (float)days * 86400.f;
		const int hours = (int)std::floor(rest / 3600.f);
		rest -= (float)(hours * 3600);
		const int minutes = (int)std::floor(rest / 60.f);
		const int secs = (int)(rest - (float)(minutes * 60));

		if (days + hours + minutes <= 0)
			return fmt::format("{}sec", secs);
		if (days + hours <= 0)
			return fmt::format("{}min {:02d}sec", minutes, secs);
		if (days <= 0)
			return fmt::format("{}h {}min", hours, minutes);
		return fmt::format("{}days {}h", days, hours);
	}

	// _ftime64 as a double: seconds + milliseconds / 1000
	double nowSeconds()
	{
		using namespace std::chrono;
		return (double)duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count() / 1000.0;
	}

	// the chest buttons and the free-stuff button share GD's item scaling (the item grows, not its image)
	// scaleMultiplier = +0x190 (press grow, 0 = the default 1.26), sizeMult = +0x174 (tap area, 0 = unset)
	MenuItemSpriteExtra* makeItem(Sprite* sprite, std::function<void(Node*)> callback, float scaleMultiplier, float sizeMult)
	{
		auto* item = MenuItemSpriteExtra::create(sprite, std::move(callback));
		if (scaleMultiplier > 0.f)
			item->setScaleMultiplier(scaleMultiplier);
		if (sizeMult > 0.f)
			item->setSizeMult(sizeMult);
		item->useGDItemScale();
		return item;
	}
}

RewardsPage* RewardsPage::create()
{
	auto* page = new RewardsPage();
	if (page->init())
	{
		page->autorelease();
		return page;
	}
	delete page;
	return nullptr;
}

// RewardsPage::init @ 0x561c90
bool RewardsPage::init()
{
	if (!PopupLayer::init())
		return false;

	const Vec2 view = Director::getInstance()->getVisibleSize();
	const float midX = view.x * 0.5f;
	const float midY = view.y * 0.5f;

	auto* panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0, 0, 80, 80));
	panel->setContentSize(Size(340, 220));
	_mainLayer->addChild(panel, -1);
	panel->setPosition(midX, midY);

	auto* title = Sprite::createWithSpriteFrameName("rewardsLabel_001.png");
	_mainLayer->addChild(title, 20);
	title->setPosition(midX, midY + 110.f - 32.f);

	// the four corners: i = 0 bottom left, 1 top left (flipped Y), 2 top right (both flips), 3 bottom right (flipped X)
	for (int i = 0; i < 4; i++)
	{
		auto* corner = Sprite::createWithSpriteFrameName("rewardCorner_001.png");
		_mainLayer->addChild(corner, 8);
		float dx = 145.f;
		float dy = 85.f;
		if (i == 0)
		{
			dx = -145.f;
			dy = -85.f;
		}
		else if (i == 1)
		{
			dx = -145.f;
			corner->setFlippedY(true);
		}
		else if (i == 2)
		{
			corner->setFlippedX(true);
			corner->setFlippedY(true);
		}
		else
		{
			dy = -85.f;
			corner->setFlippedX(true);
		}
		corner->setPosition(midX + dx, midY + dy);
	}

	// close button (size multiplier 1.6) in the page's button menu
	auto* closeBtn = makeItem(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); }, 0.f, 1.6f);
	auto* menu = GDMenu::createWithItems({closeBtn});
	_buttonMenu = menu;
	closeBtn->setPosition(menu->convertToNodeSpace(Vec2(midX - 170.f + 10.f, midY + 110.f - 10.f)));

	// the free stuff button: hidden once the follow rewards are taken (0218 / 0219) or every follow chest is open
	static const char* const kFollowChests[] = {"0007", "0008", "0009", "0010", "0011", "0024", "0025"};
	bool allFollowChests = true;
	for (const char* key : kFollowChests)
		allFollowChests = allFollowChests && GameStatsManager::isSpecialChestUnlocked(key);
	auto* gm = GameManager::getInstance();
	if (!gm->getGameVariable("0218") && !gm->getGameVariable("0219") && !allFollowChests)
	{
		auto* freeSprite = Sprite::createWithSpriteFrameName("GJ_freeChestBtn_001.png");
		auto* freeBtn = makeItem(freeSprite, [this](Node* sender) { onFreeStuff(sender); }, 0.f, 1.6f);
		menu->addChild(freeBtn);
		freeBtn->setPosition(menu->convertToNodeSpace(Vec2(midX + 170.f - 10.f, midY + 110.f - 10.f)));
		freeSprite->runAction(RepeatForever::create(Sequence::create(
			EaseInOut::create(ScaleTo::create(0.5f, 1.1f), 2.f),
			EaseInOut::create(ScaleTo::create(0.5f, 1.f), 2.f), nullptr)));
	}
	_mainLayer->addChild(menu, 10);

	// timers under the chests
	const Vec2 base(midX, midY - 24.f);
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	m_leftLabel = Label::createWithBMFont(bigFont, "00:00:00");
	_mainLayer->addChild(m_leftLabel, 20);
	m_leftLabel->setScale(0.5f);
	m_leftLabel->setPosition(base + Vec2(-70.f, -50.f));
	m_rightLabel = Label::createWithBMFont(bigFont, "00:00:00");
	_mainLayer->addChild(m_rightLabel, 20);
	m_rightLabel->setScale(0.5f);
	m_rightLabel->setPosition(base + Vec2(70.f, -50.f));

	// right chest (type 2), then the left one (type 1) lifted by a tenth of the right chest's height
	auto* rightSprite = Sprite::createWithSpriteFrameName("chest_02_01_001.png");
	m_rightChest = makeItem(rightSprite, [this](Node* sender) { onReward(sender); }, 1.08f, 0.f);
	m_rightChest->_selectSound = "chestClick.ogg";
	m_rightChest->setTag(2);
	menu->addChild(m_rightChest);
	m_rightChest->setPosition(menu->convertToNodeSpace(base + Vec2(70.f, 14.f)));

	const float liftedBy = rightSprite->getContentSize().height * 0.19999999f;
	auto* leftSprite = Sprite::createWithSpriteFrameName("chest_01_01_001.png");
	m_leftChest = makeItem(leftSprite, [this](Node* sender) { onReward(sender); }, 1.08f, 0.f);
	m_leftChest->setTag(1);
	m_leftChest->_selectSound = "chestClick.ogg";
	menu->addChild(m_leftChest);
	m_leftChest->setPosition(menu->convertToNodeSpace(base + Vec2(-70.f, 14.f - liftedBy * 0.5f)));

	// chests already fetched this session show at once, otherwise ask the server
	if (GameStatsManager::getStoredReward(1))
	{
		updateTimers();
	}
	else
	{
		m_leftLabel->setVisible(false);
		m_rightLabel->setVisible(false);
		getGJRewards(0);
	}
	schedule([this](float) { updateTimers(); }, 1.f, "updateTimers");
	return true;
}

// RewardsPage::onReward @ 0x562be0 (the chest's tag is its type)
void RewardsPage::onReward(Node* sender)
{
	const int type = sender->getTag();

	// a closed chest flashes its timer red and fades it back to white
	Label* closedTimer = nullptr;
	if (type == 1 && !m_leftOpen)
		closedTimer = m_leftLabel;
	else if (type == 2 && !m_rightOpen)
		closedTimer = m_rightLabel;
	if (closedTimer)
	{
		closedTimer->stopAllActions();
		closedTimer->setColor(Color32(255, 75, 0));
		closedTimer->runAction(TintTo::create(1.f, 255, 255, 255));
		return;
	}

	if (!_openLayer)
	{
		_openLayer = RewardUnlockLayer::create(type, this);
		addChild(_openLayer);
		getGJRewards(sender->getTag());
	}
}

// RewardsPage::onFreeStuff @ 0x563550: FollowRewardPage::create()->show() with this page as its alert protocol.
// FollowRewardPage is not ported yet, so the button does nothing.
void RewardsPage::onFreeStuff(Node*)
{
}

// RewardsPage::rewardsStatusFinished @ 0x562d20
void RewardsPage::rewardsStatusFinished(int type)
{
	if (_openLayer && (unsigned)(type - 1) <= 1u)
	{
		auto* item = GameStatsManager::getStoredReward(type);
		if (item && !GameStatsManager::hasRewardBeenCollected(type, item->_chestID) && item->_rewardType == _openLayer->_chestType)
		{
			GameStatsManager::preProcessReward(item);
			if (_openLayer->showCollectReward(item) && !GameStatsManager::hasRewardBeenCollected(type, item->_chestID))
			{
				GameStatsManager::registerRewardsFromItem(item);
				GameStatsManager::storeCollectedReward(type, item);
				GameStatsManager::save();
			}
		}
	}

	updateTimers();
	m_leftLabel->setVisible(true);
	m_rightLabel->setVisible(true);
	unschedule("updateTimers");
	schedule([this](float) { updateTimers(); }, 1.f, "updateTimers");
}

// RewardsPage::rewardsStatusFailed @ 0x562f80
void RewardsPage::rewardsStatusFailed()
{
	if (GameStatsManager::getStoredReward(1))
		return;
	runAction(Sequence::create(DelayTime::create(1.f), CallFunc::create([this]() { tryGetRewards(); }), nullptr));
}

// RewardsPage::tryGetRewards @ 0x563040
void RewardsPage::tryGetRewards()
{
	getGJRewards(0);
}

// RewardsPage::updateTimers @ 0x563090: a chest is closed while its timer runs after it was collected
void RewardsPage::updateTimers()
{
	auto* left = GameStatsManager::getStoredReward(1);
	auto* right = GameStatsManager::getStoredReward(2);
	if (!left || !right)
		return;

	const double now = nowSeconds();
	const int leftSeconds = (int)((double)left->_timeRemaining - now);
	const int rightSeconds = (int)((double)right->_timeRemaining - now);
	const bool leftOpen = leftSeconds <= 0 || !GameStatsManager::hasRewardBeenCollected(1, left->_chestID);
	const bool rightOpen = rightSeconds <= 0 || !GameStatsManager::hasRewardBeenCollected(2, right->_chestID);

	m_leftLabel->setString(leftOpen ? std::string("Open") : timeString(leftSeconds));
	m_rightLabel->setString(rightOpen ? std::string("Open") : timeString(rightSeconds));

	if (leftOpen != m_leftOpen)
	{
		m_leftOpen = leftOpen;
		static_cast<Sprite*>(m_leftChest->getNormalImage())->setSpriteFrame(fmt::format("chest_{:02d}_{:02d}_001.png", 1, leftOpen + 1));
	}
	if (rightOpen != m_rightOpen)
	{
		m_rightOpen = rightOpen;
		static_cast<Sprite*>(m_rightChest->getNormalImage())->setSpriteFrame(fmt::format("chest_{:02d}_{:02d}_001.png", 2, rightOpen + 1));
	}
}

// GameLevelManager::getGJRewards @ 0x25ce00: base + "&rewardType=%i&secret=%s&chk=%s&r1=%i&r2=%i"
void RewardsPage::getGJRewards(int rewardType)
{
	if (m_requesting)
		return;
	m_requesting = true;

	const std::string post = fmt::format("{}&rewardType={}&secret={}&chk={}&r1={}&r2={}", GameToolbox::getBasePostString(), rewardType,
										 GameToolbox::kGJSecret, GameLevelManager::randomCheck(),
										 GameStatsManager::lastCollectedChestID(1), GameStatsManager::lastCollectedChestID(2));
	retain();
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJRewards.php", post, network::HttpRequest::Type::POST,
									[this](network::HttpClient*, network::HttpResponse* response) {
										m_requesting = false;
										onGetGJRewards(response);
										release();
									});
}

// Reply "<5 chars><base64 of the XOR 59182 payload>|<hash>"; ':' fields: [2] check value, [5] / [8] seconds left,
// [6] / [9] rewards, [7] / [10] chest IDs of chests 1 / 2, [11] the requested type. The hash and [3] / [4]: not ported.
void RewardsPage::onGetGJRewards(network::HttpResponse* response)
{
	auto reply = GameToolbox::getResponse(response);
	if (!reply)
		return rewardsStatusFailed();

	const std::string body = reply->substr(0, reply->find('|'));
	if (body.size() < 6)
		return rewardsStatusFailed();

	std::string encoded = body.substr(5);
	for (char& c : encoded)
		c = c == '-' ? '+' : c == '_' ? '/' : c;
	const auto raw = utils::base64Decode(encoded);
	std::string payload(raw.begin(), raw.end());
	for (size_t i = 0; i < payload.size(); i++)
		payload[i] ^= "59182"[i % 5];

	const auto fields = GameToolbox::splitByDelim(payload, ':');
	if (fields.size() < 12 || GameToolbox::stoi(fields[2]) != GameLevelManager::sessionCheckValue())
		return rewardsStatusFailed();

	GameStatsManager::storeRewardState(1, GameToolbox::stoi(fields[7]), GameToolbox::stoi(fields[5]), fields[6]);
	GameStatsManager::storeRewardState(2, GameToolbox::stoi(fields[10]), GameToolbox::stoi(fields[8]), fields[9]);
	rewardsStatusFinished(GameToolbox::stoi(fields[11]));
}
