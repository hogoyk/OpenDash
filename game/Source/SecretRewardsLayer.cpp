#include "SecretRewardsLayer.h"
#include "GameToolbox/rand.h"
#include "WindowLayout.h"

#include <cmath>
#include <cstdlib>
#include <map>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

#include "CreatorLayer.h"
#include "GDMenu.h"
#include "GJChestSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/log.h"
#include "GetGJRewards.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "RewardUnlockLayer.h"

USING_NS_AX;

namespace
{
	const Color32 kWhite(255, 255, 255, 255);

	Label* bigLabel(std::string_view text) { return Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text); }

	// CCMenuItemSpriteExtra::create (0x48940), GD scaling (the item scales when pressed)
	MenuItemSpriteExtra* makeItem(Node* sprite, std::function<void(Node*)> cb)
	{
		auto item = MenuItemSpriteExtra::create(sprite, std::move(cb));
		item->useGDItemScale();
		return item;
	}

	// chest button: chestClick.ogg; +0x198 = 256: animation off, colour on
	void setupChestItem(MenuItemSpriteExtra* item, Node* chest, Size size, bool tierFlags)
	{
		item->_selectSound = "chestClick.ogg";
		item->setContentSize(size);
		chest->setPosition(Vec2(item->getContentSize().width * 0.5f, item->getContentSize().height * 0.5f));
		if (tierFlags)
		{
			item->_animationEnabled = false;
			item->_colorEnabled = true;
		}
	}

	// unlockSecretChest's price
	int chestCost(int id)
	{
		return id > 6000 ? 1 : id > 5000 ? 100 : id > 4000 ? 50 : id > 3000 ? 25 : id > 2000 ? 10 : id > 1000 ? 5 : 1;
	}

	// Keymaster portrait by missing keys
	int keymasterFrame(int missing) { return missing > 50 ? 18 : missing > 25 ? 17 : missing > 10 ? 4 : 2; }

	// createDialogLayer + addToMainScene, animateInRandomSide
	void showKeymaster(const std::string& text, int frame)
	{
		auto dialog = DialogLayer::createDialogLayer(DialogObject::create("The Keymaster", text, frame, 1.f, false, kWhite), {}, 2);
		if (!dialog)
			return;
		dialog->addToMainScene();
		const Size win = Director::getInstance()->getCanvasSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		dialog->animateInRandomSide();
	}

	DialogObject* line(const char* who, const std::string& text, int frame, float scale = 1.f)
	{
		return DialogObject::create(who, text, frame, scale, false, kWhite);
	}

	// scrollLayerMoved's page colours
	Color32 pageColor(int page)
	{
		switch (page)
		{
		case 1: return Color32(50, 50, 50);
		case 2: return Color32(70, 0, 120);
		case 3: return Color32(36, 27, 40);
		default: return Color32(70, 0, 75);
		}
	}
}

// SecretRewardsLayer::scene (0x567ee0)
Scene* SecretRewardsLayer::scene(bool fromShop)
{
	auto scene = Scene::create();
	if (auto layer = create(fromShop))
		scene->addChild(layer);
	return WindowLayout::rebuildable(scene, [fromShop] { return SecretRewardsLayer::scene(fromShop); });
}

SecretRewardsLayer* SecretRewardsLayer::create(bool fromShop)
{
	auto ret = new (std::nothrow) SecretRewardsLayer();
	if (ret && ret->init(fromShop))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// SecretRewardsLayer::init (0x568040)
bool SecretRewardsLayer::init(bool fromShop)
{
	if (!Layer::init())
		return false;
	_inMainLayer = true;
	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("TreasureRoomSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("TreasureRoomSheet.plist"));
	// keyBackClicked (0x56d8e0) = onBack
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (_keypadEnabled && (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK))
			onBack();
	});

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight(), sT = OnlineUI::screenTop(),
				sB = OnlineUI::screenBottom();

	if (GameStatsManager::getUGV("10"))
		_scratchDialogIndex = 4;
	if (GameStatsManager::getUGV("21"))
		_potborDialogIndex = 3;
	GameManager::getInstance()->fadeInMusic("secretLoop.mp3");

	_mainLayer = Layer::create();
	addChild(_mainLayer, 0);

	_backgroundSprite = Sprite::create(GameToolbox::getTextureString("GJ_gradientBG.png"));
	_backgroundSprite->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(_backgroundSprite, -3);
	_backgroundSprite->setScaleX((W + 10.f) / _backgroundSprite->getTextureRect().size.width);
	_backgroundSprite->setScaleY((H + 10.f) / _backgroundSprite->getTextureRect().size.height);
	_backgroundSprite->setPosition(Vec2(-5.f, -5.f));
	_backgroundSprite->setColor(Color32(70, 0, 75));

	// spider webs
	auto web1 = Sprite::createWithSpriteFrameName("treasureRoomSpiderweb_001.png");
	web1->setAnchorPoint(Vec2(1.f, 1.f));
	web1->setPosition(Vec2(W + 5.f, H + 5.f));
	web1->setColor(Color32(0, 0, 0));
	web1->setOpacity(63);
	addChild(web1, -1);
	web1->setScale(1.1f);
	auto web2 = Sprite::createWithSpriteFrameName("treasureRoomSpiderweb_001.png");
	web2->setAnchorPoint(Vec2(0.f, 1.f));
	web2->setPosition(Vec2(-5.f, H + 5.f));
	web2->setFlippedX(true);
	web2->setColor(Color32(0, 0, 0));
	web2->setOpacity(63);
	addChild(web2, -1);
	web2->setScale(1.1f);

	// back button (controller back hint not ported)
	_backSprite = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	auto backItem = makeItem(_backSprite, [this](Node*) { onBack(); });
	backItem->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backItem);
	addChild(backMenu, 1);
	backMenu->setPosition(Vec2(sL + 24.f, sT - 23.f));

	// keys and gold keys (gold hidden at start)
	_keysLabel = bigLabel(std::to_string(GameStatsManager::getStat("21")));
	_keysLabel->setPosition(Vec2(W - 55.f, H - 18.f));
	_keysLabel->setAnchorPoint(Vec2(1.f, 0.5f));
	_keysLabel->setScale(0.6f);
	addChild(_keysLabel);
	_keySprite = Sprite::createWithSpriteFrameName("GJ_bigKey_001.png");
	addChild(_keySprite, 3);
	_keySprite->setPosition(_keysLabel->getPosition() + Vec2(25.f, -0.5f));
	_goldKeysLabel = bigLabel(std::to_string(GameStatsManager::getStat("43")));
	_goldKeysLabel->setPosition(_keysLabel->getPosition());
	_goldKeysLabel->setAnchorPoint(Vec2(1.f, 0.5f));
	_goldKeysLabel->setScale(0.6f);
	addChild(_goldKeysLabel);
	_goldKeySprite = Sprite::createWithSpriteFrameName("GJ_bigGoldKey_001.png");
	addChild(_goldKeySprite, 3);
	_goldKeySprite->setPosition(_goldKeysLabel->getPosition() + Vec2(25.f, -0.5f));
	_goldKeysLabel->setVisible(false);
	_goldKeySprite->setVisible(false);

	auto title = Sprite::createWithSpriteFrameName("treasureRoomLabel_001.png");
	_mainLayer->addChild(title, 2);
	title->setPosition(Vec2(W * 0.5f, H - 42.f));

	// the ground, additive
	auto ground = Sprite::createWithSpriteFrameName("treasureRoomGround_001.png");
	addChild(ground, 2);
	ground->setAnchorPoint(Vec2(0.f, 1.f));
	ground->setPosition(Vec2(-10.f, 35.f));
	ground->setBlendFunc(BlendFunc::ADDITIVE);
	ground->setScale((W + 20.f) / ground->getTextureRect().size.width);
	ground->setOpacity(150);

	// pages 0-2: tiers 3-5, tiers 6-8, bonus chests "0004"-"0006"
	std::vector<Layer*> pages;
	std::vector<Menu*> menus;
	for (int i = 0; i < 9; i++)
	{
		const int pageIdx = (int)std::floor((float)i / 3.f);
		if ((int)pages.size() < pageIdx + 1)
		{
			auto layer = Layer::create();
			auto menu = GDMenu::create();
			layer->addChild(menu);
			pages.push_back(layer);
			menus.push_back(menu);
		}
		Layer* page = pages[pageIdx];
		Menu* menu = menus[pageIdx];
		const int col = i % 3;
		if (i == 3 * (i / 3) && i < 6)
		{
			auto tier = Sprite::createWithSpriteFrameName(fmt::format("tier{}label_001.png", (int)((float)pageIdx + 1.f)));
			page->addChild(tier);
			tier->setPosition(Vec2(W * 0.5f, H * 0.5f + 70.f));
			tier->setScale(0.8f);
		}
		const Vec2 pos((float)(col - 1) * 100.f + W * 0.5f, H * 0.5f + 10.f);
		const int type = i >= 6 ? 2 : i + 3;
		std::string price = fmt::format("chest_0{}_price_001.png", type);
		float priceScale = 0.8f;
		bool specialUnlocked = false;
		Color32 platformColor;
		if (i < 3)
			platformColor = Color32(110, 56, 130);
		else if (i < 6)
			platformColor = Color32(100, 100, 100);
		else
		{
			platformColor = Color32(100, 0, 180);
			price = fmt::format("chestSpecial_0{}_price_001.png", col + 1);
			priceScale = 1.f;
			specialUnlocked = GameStatsManager::isSpecialChestUnlocked(col == 0 ? "0004" : col == 1 ? "0005" : "0006");
		}

		auto chest = GJChestSprite::create(type);
		chest->setScale(0.6f);
		auto item = MenuItemSpriteExtra::create(chest, [this](Node* s) { onChestType(s); });
		item->useGDItemScale();
		setupChestItem(item, chest, Size(60.000004f, 48.f), true);
		menu->addChild(item);
		item->setPosition(menu->convertToNodeSpace(pos));
		item->setTag(i);
		if (specialUnlocked)
			switchToOpenedState(item);

		auto platform = Sprite::createWithSpriteFrameName("chestPlatform_01_001.png");
		page->addChild(platform);
		platform->setPosition(pos + Vec2(0.f, -34.f));
		platform->setColor(platformColor);
		platform->setOpacity(200);
		auto priceSprite = Sprite::createWithSpriteFrameName(price);
		page->addChild(priceSprite);
		priceSprite->setPosition(platform->getPosition() + Vec2(0.f, -20.f));
		priceSprite->setScale(priceScale);

		if (i >= 6)
		{
			if (i == 6)
			{
				// every chest's count
				const Vec2 lp(W * 0.5f + 10.f, H * 0.5f + 72.f);
				_chestLabel = bigLabel(" ");
				_chestLabel->setPosition(lp);
				_chestLabel->setAnchorPoint(Vec2(1.f, 0.5f));
				_chestLabel->setScale(0.5f);
				page->addChild(_chestLabel);
				auto small = Sprite::createWithSpriteFrameName("chest03_small_001.png");
				page->addChild(small);
				small->setPosition(lp + Vec2(22.f, 0.f));
				updateUnlockedLabel();
			}
		}
		else
		{
			// unlocked / all of the type
			const int have = GameStatsManager::countSecretChests(type, true);
			const int all = GameStatsManager::countSecretChests(type, false);
			auto counter = bigLabel(fmt::format("{} / {}", have, all));
			page->addChild(counter);
			counter->setScale(0.4f);
			counter->setPosition(priceSprite->getPosition() + Vec2(0.f, -35.f));
			counter->setColor(have < all ? Color32(187, 122, 107) : Color32(0, 255, 0));
			_chestCounters.insert(type, counter);
		}
	}

	// page 3: gold chest
	{
		const Vec2 center(W * 0.5f, H * 0.5f + 12.f);
		auto page = Layer::create();
		pages.push_back(page);
		auto menu = GDMenu::create();
		page->addChild(menu);
		auto chest = GJChestSprite::create(9);
		chest->setScale(0.72f);
		auto item = MenuItemSpriteExtra::create(chest, [this](Node* s) { onGoldChest(s); });
		item->useGDItemScale();
		setupChestItem(item, chest, Size(chest->getScale() * 100.f, chest->getScale() * 80.f), true);
		menu->addChild(item);
		item->setPosition(menu->convertToNodeSpace(center));
		bool allOpen = true;
		for (int id = 6001; id < 6031; id++)
			if (!GameStatsManager::isSecretChestUnlocked(id))
			{
				allOpen = false;
				break;
			}
		if (allOpen)
			switchToOpenedState(item);
		auto platform = Sprite::createWithSpriteFrameName("chestPlatform_01_001.png");
		page->addChild(platform, 2);
		platform->setPosition(center + Vec2(0.f, -40.800003f));
		platform->setColor(Color32(92, 80, 103));
		platform->setOpacity(200);
		platform->setScale(1.2f);
		auto priceSprite = Sprite::createWithSpriteFrameName("chest_09_price_001.png");
		page->addChild(priceSprite, 2);
		priceSprite->setPosition(platform->getPosition() + Vec2(0.f, -24.f));
		priceSprite->setScale(0.96000004f);
		_goldPriceSprite = bigLabel(" ");
		_goldPriceSprite->setPosition(Vec2(W * 0.5f, H * 0.5f + 72.f));
		_goldPriceSprite->setAnchorPoint(Vec2(0.5f, 0.5f));
		_goldPriceSprite->setScale(0.5f);
		page->addChild(_goldPriceSprite);
		updateUnlockedGoldLabel();
	}

	// page 4: shop ropes
	{
		auto page = Layer::create();
		pages.push_back(page);
		auto menu = GDMenu::create();
		page->addChild(menu);
		for (int k = 1; k <= 4; k++)
		{
			auto rope = Sprite::createWithSpriteFrameName(fmt::format("shopRope{}_001.png", k + 1));
			auto item = makeItem(rope, [this](Node* s) { onShop(s); });
			item->setTag(k);
			menu->addChild(item);
			item->setSizeMult(1.5f);
			item->setPosition(menu->convertToNodeSpace(Vec2(W * 0.5f + ((float)(k - 1) * 70.f - 105.f), H - 100.f)));
			item->setDestination(Vec2(0.f, -15.f));   // m_startPosition, m_animationType 1, m_offset
			item->m_fAnimDuration = 0.3f;             // m_duration / m_unselectedDuration
			Vec2 base(25.f, 76.f);
			if (k == 2)
				base.x += -2.25f;
			else if (k == 3)
				base.x += -3.5f;
			else if (k == 4)
				base.x += 0.f;
			for (int j = 0; j < 6; j++)
			{
				auto link = Sprite::createWithSpriteFrameName(fmt::format("shopRope{}_2_001.png", k + 1));
				rope->addChild(link);
				link->setPosition(base + Vec2(0.f, (float)j * 20.5f));
			}
		}
	}

	// GD's clip rect is the whole window: no clip
	_mainScrollLayer = BoomScrollLayer::create(pages, 0, true);
	_mainLayer->addChild(_mainScrollLayer);
	_mainScrollLayer->setPagesIndicatorPosition(Vec2(W * 0.5f, sB + 10.f));
	_mainScrollLayer->_durationScale = 0.9f;
	_mainScrollLayer->_extendedLayer->_delegate = this;

	// page arrows; GD's touch priority -129 = the menu above the scroll layer
	auto arrows = GDMenu::create();
	const float ay = H * 0.5f - 30.f;
	_leftButton = makeItem(Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png"), [this](Node* s) { onSwitchPage(s); });
	arrows->addChild(_leftButton);
	_leftButton->setPosition(arrows->convertToNodeSpace(Vec2(sL + 24.f, ay)));
	_leftButton->setTag(0);
	_leftButton->setSizeMult(2.f);
	auto rightSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	rightSpr->setFlippedX(true);
	_rightButton = makeItem(rightSpr, [this](Node* s) { onSwitchPage(s); });
	arrows->addChild(_rightButton);
	_rightButton->setPosition(arrows->convertToNodeSpace(Vec2(sR - 24.f, ay)));
	_rightButton->setTag(1);
	_rightButton->setSizeMult(2.f);
	addChild(arrows, 10);

	if (fromShop)
	{
		const int n = _mainScrollLayer->getTotalPages();
		_mainScrollLayer->instantMoveToPage(n - 2);
		_mainScrollLayer->instantMoveToPage(n - 1);
	}
	return true;
}

// SecretRewardsLayer::onSwitchPage (0x56a710)
void SecretRewardsLayer::onSwitchPage(Node* sender)
{
	BoomScrollLayer* scroll = _inMainLayer ? _mainScrollLayer : _secondaryScrollLayer;
	if (!scroll)
		return;
	scroll->moveToPage(scroll->_page + (sender->getTag() == 1 ? 1 : -1));
}

// SecretRewardsLayer::scrollLayerMoved (0x56a7d0): gold keys replace keys on page 3
void SecretRewardsLayer::scrollLayerMoved(Vec2 position)
{
	if (!_inMainLayer || !_mainScrollLayer)
		return;
	const float winW = Director::getInstance()->getCanvasSize().width;
	const int n = _mainScrollLayer->getTotalPages();
	if (n <= 0)
		return;
	float i = -position.x / winW;
	while (i < 0.f)
		i += (float)n;
	const float fl = std::floor(i);
	const int cur = (int)fl % n;
	const int next = cur + 1 == n ? 0 : cur + 1;
	const Color32 a = pageColor(cur), b = pageColor(next);
	float t = std::fmin(1.f, (i - (float)(int)fl) / 0.66666669f - 0.2f);
	if (t < 0.f)
		t = 0.f;
	t = std::fmin(1.f, t);
	Color32 c;
	if (t <= 0.f)
		c = a;
	else if (t == 1.f)
		c = b;
	else
	{
		c.r = (uint8_t)(int)((float)(b.r - a.r) * t + (float)a.r);
		c.g = (uint8_t)(int)((float)(b.g - a.g) * t + (float)a.g);
		c.b = (uint8_t)(int)((float)(b.b - a.b) * t + (float)a.b);
	}
	_backgroundSprite->setColor(c);
	const bool gold = _inMainLayer && (int)std::round(i) % n == 3;
	_keysLabel->setVisible(!gold);
	_keySprite->setVisible(!gold);
	_goldKeysLabel->setVisible(gold);
	_goldKeySprite->setVisible(gold);
}

// SecretRewardsLayer::onChestType (0x56aa80): tags 0-5 open a tier, 6-8 are bonus chests
void SecretRewardsLayer::onChestType(Node* sender)
{
	const int tag = sender->getTag();
	if (tag >= 6)
	{
		onSpecialItem(sender);
		return;
	}
	if (!_inMainLayer)
		return;
	const int type = tag + 3;
	_inMainLayer = false;
	_rewardType = type;
	const Size win = Director::getInstance()->getCanvasSize();
	_mainScrollLayer->setTouchEnabled(false);
	_mainLayer->runAction(EaseBounceOut::create(MoveTo::create(0.5f, Vec2(0.f, -win.height - 100.f))));
	createSecondaryLayer(type);
	_secondaryLayer->setPosition(Vec2(0.f, win.height));
	_secondaryLayer->runAction(EaseBounceOut::create(MoveTo::create(0.5f, Vec2(0.f, 0.f))));
	updateBackButton();
}

// SecretRewardsLayer::updateBackButton (0x56abd0)
void SecretRewardsLayer::updateBackButton()
{
	_backSprite->stopAllActions();
	_backSprite->setSpriteFrame(_inMainLayer ? "GJ_arrow_03_001.png" : "GJ_closeBtn_001.png");
	_backSprite->setScale(_inMainLayer ? 1.f : 0.8f);
	if (!_inMainLayer)
	{
		const float s = _backSprite->getScale();
		_backSprite->runAction(Sequence::create(EaseBackOut::create(ScaleTo::create(0.2f, s + 0.1f)),
												EaseInOut::create(ScaleTo::create(0.2f, s), 2.f), nullptr));
	}
}

// SecretRewardsLayer::createSecondaryLayer (0x56ad10)
void SecretRewardsLayer::createSecondaryLayer(int chestType)
{
	if (_secondaryLayer)
	{
		_secondaryScrollLayer = nullptr;
		_chestCounter = nullptr;
		_secondaryLayer->removeFromParent();
		_secondaryLayer = nullptr;
	}
	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	_secondaryLayer = Layer::create();
	addChild(_secondaryLayer);

	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square05.png"), Rect(0.f, 0.f, 80.f, 80.f));
	box->setContentSize(Size(370.f, 255.f));
	_secondaryLayer->addChild(box, -1);
	box->setPosition(Vec2(W * 0.5f, H * 0.5f));
	box->setColor(_backgroundSprite->getColor());
	box->setOpacity(75);
	// chains
	for (int i = 0; i < 2; i++)
	{
		auto chain = Sprite::createWithSpriteFrameName("chain_01_001.png");
		_secondaryLayer->addChild(chain, -1);
		chain->setAnchorPoint(Vec2(0.5f, 0.f));
		chain->setPosition(Vec2((float)i * 100.f + (float)i * 100.f + (W * 0.5f - 100.f), 255.f * 0.5f + H * 0.5f - 2.f));
		chain->setColor(Color32(0, 0, 0));
		chain->setOpacity(75);
	}
	_chestCounter = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_secondaryLayer->addChild(_chestCounter);
	_chestCounter->setScale(0.6f);
	_chestCounter->setPosition(Vec2(W * 0.5f, 255.f * 0.5f + H * 0.5f + 17.f));
	updateUnlockedLabel();

	// tier chests, looped for the 1-10 key tiers
	_secondaryScrollLayer = BoomScrollLayer::create(generateChestItems(chestType), 0, chestType <= 5);
	_secondaryLayer->addChild(_secondaryScrollLayer);
	_secondaryScrollLayer->setPagesIndicatorPosition(Vec2(W * 0.5f, OnlineUI::screenBottom() + 10.f));
	_secondaryScrollLayer->_durationScale = 0.9f;
}

// SecretRewardsLayer::generateChestItems (0x56b170): pages of 12; unlocked chests keep their slot, locked ones fill
// the rest in random order
std::vector<Layer*> SecretRewardsLayer::generateChestItems(int chestType)
{
	const Size win = Director::getInstance()->getCanvasSize();
	const Vec2 origin(win.width * 0.5f, win.height * 0.5f + 80.f);
	const float colOffset = std::floor(2.f) - 0.5f;
	int count = 0, base = 0;
	switch (chestType)
	{
	case 3: count = 400; base = 0; break;
	case 4: count = 100; base = 1000; break;
	case 5: count = 60; base = 2000; break;
	case 6: count = 24; base = 3000; break;
	case 7: count = 12; base = 4000; break;
	case 8: count = 8; base = 5000; break;
	default: break;
	}

	std::map<int, int> slots;   // slot -> chest id
	std::vector<int> locked;
	for (int id = base + 1; id <= base + count; id++)
	{
		GJRewardItem* item = GameStatsManager::unlockedTreasureRoomChest(id);
		if (!item)
		{
			locked.push_back(id);
			continue;
		}
		int slot = item->_chestID;
		if (slot > count || slot < 0)
		{
			item->_chestID = 1;
			slot = 1;
		}
		if (slots.count(slot))
		{
			for (int s = 1; s <= count; s++)
				if (!slots.count(s))
				{
					item->_chestID = s;
					break;
				}
		}
		slots[item->_chestID] = id;
		GameStatsManager::saveSecretChest(id);
	}

	std::vector<Layer*> pages;
	std::vector<Menu*> menus;
	for (int idx = 0; base + 1 + idx <= base + count; idx++)
	{
		const int pageIdx = (int)std::floor((float)idx / 12.f);
		if ((int)pages.size() <= pageIdx)
		{
			auto layer = Layer::create();
			auto menu = GDMenu::create();
			layer->addChild(menu);
			pages.push_back(layer);
			menus.push_back(menu);
		}
		Menu* menu = menus[pageIdx];
		const int slot = idx + 1;
		int id = 0;
		auto it = slots.find(slot);
		if (it != slots.end())
			id = it->second;
		else if (!locked.empty())
		{
			// MSVC RAND_MAX
			const float r = (float)(GameToolbox::crand() % 32768) / 32767.f;
			size_t pick = (size_t)(int)std::floor(r * (float)(int)locked.size());
			if (pick > locked.size() - 1)
				pick = locked.size() - 1;
			id = locked[pick];
			locked.erase(locked.begin() + (ptrdiff_t)pick);
		}
		const bool unlocked = GameStatsManager::isSecretChestUnlocked(id);

		auto chest = GJChestSprite::create(chestType);
		chest->switchToState(2, false);
		chest->setScale(0.55f);
		auto item = MenuItemSpriteExtra::create(chest, [this](Node* s) { onSelectItem(s); });
		item->useGDItemScale();
		setupChestItem(item, chest, Size(55.f, 44.f), false);
		menu->addChild(item);
		item->setTag(id);
		chest->setTag(slot);
		const int local = idx - 12 * pageIdx;
		const float row = std::floor((float)(local / 4));
		const float x = ((float)(local % 4) - colOffset) * 90.f;
		item->setPosition(Vec2(x, -(float)(int)row * 80.f) + menu->convertToNodeSpace(origin));
		if (unlocked)
			switchToOpenedState(item);
	}
	return pages;
}

void SecretRewardsLayer::showRewardLayer(GJRewardItem* item)
{
	auto layer = RewardUnlockLayer::create(item->_rewardType, nullptr);
	if (!layer)
		return;
	addChild(layer, 100);
	layer->showCollectReward(item);
}

// SecretRewardsLayer::onSelectItem (0x56bb80)
void SecretRewardsLayer::onSelectItem(Node* sender)
{
	const int keys = GameStatsManager::getStat("21");
	const int id = sender->getTag();
	auto btn = static_cast<MenuItemSpriteExtra*>(sender);
	const int slot = btn->getNormalImage()->getTag();
	const int cost = chestCost(id);
	if (keys >= cost)
	{
		GJRewardItem* item = GameStatsManager::unlockSecretChest(id);
		if (!item)
			return;
		item->_chestID = slot;
		GameStatsManager::saveSecretChest(id);
		GameStatsManager::save();
		switchToOpenedState(btn);
		showRewardLayer(item);
		_keysLabel->setString(std::to_string(GameStatsManager::getStat("21")));
		updateUnlockedLabel();
		return;
	}
	const int missing = cost - keys;
	const std::string text = cost == 1 ? "You need a <cy>key</c> to unlock this <cg>chest</c>."
									   : fmt::format("You need <cl>{}</c> more <cy>keys</c> to unlock this <cg>chest</c>", missing);
	showKeymaster(text, keymasterFrame(missing));
}

// GJShopLayer not ported
void SecretRewardsLayer::openShop(int shopType)
{
	GameToolbox::log("SecretRewardsLayer: GJShopLayer::scene({}) is not ported", shopType);
}

// SecretRewardsLayer::onShop (0x56c130): the keeper's dialog until the shop's UGV is set
void SecretRewardsLayer::onShop(Node* sender)
{
	const int tag = sender->getTag();
	switch (tag)
	{
	case 1:
		if (!GameStatsManager::getUGV("11")) { showDialog01(); return; }
		break;
	case 2:
		if (!GameStatsManager::getUGV("20")) { showDialog03(); return; }
		break;
	case 3:
		if (!GameStatsManager::getUGV("35")) { showDialogMechanic(); return; }
		break;
	case 4:
		if (!GameStatsManager::getUGV("34")) { showDialogDiamond(); return; }
		break;
	default:
		return;
	}
	openShop(tag);
}

// SecretRewardsLayer::dialogClosed (0x56c350)
void SecretRewardsLayer::dialogClosed(DialogLayer* dialog)
{
	int shop = 0;
	switch (dialog->getTag())
	{
	case 2: GameStatsManager::setUGV("20", true); shop = 2; break;
	case 1: GameStatsManager::setUGV("11", true); shop = 1; break;
	case 3: GameStatsManager::setUGV("34", true); shop = 4; break;
	case 4: GameStatsManager::setUGV("35", true); shop = 3; break;
	default: return;
	}
	openShop(shop);
}

// SecretRewardsLayer::onSpecialItem (0x56c540): need 50 / 100 / 200 unlocked chests
void SecretRewardsLayer::onSpecialItem(Node* sender)
{
	const char* key = nullptr;
	int need = 0;
	switch (sender->getTag())
	{
	case 6: key = "0004"; need = 50; break;
	case 7: key = "0005"; need = 100; break;
	case 8: key = "0006"; need = 200; break;
	default: return;
	}
	const int have = GameStatsManager::countSecretChests(0, true);
	if (have >= need)
	{
		if (GJRewardItem* item = GameStatsManager::unlockSpecialChest(key))
		{
			GameStatsManager::save();
			switchToOpenedState(static_cast<MenuItemSpriteExtra*>(sender));
			showRewardLayer(item);
		}
		return;
	}
	const int left = need - have;
	Vector<DialogObject*> lines;
	lines.pushBack(line("The Keymaster",
						fmt::format("Unlock <cy>{}</c> more <cg>{}</c>, and you can collect this bonus.", left, left == 1 ? "Chest" : "Chests"),
						2));
	auto dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	if (!dialog)
		return;
	addChild(dialog, 100);
	const Size win = Director::getInstance()->getCanvasSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// SecretRewardsLayer::switchToOpenedState (0x56c960)
void SecretRewardsLayer::switchToOpenedState(MenuItemSpriteExtra* button)
{
	auto chest = static_cast<GJChestSprite*>(button->getNormalImage());
	chest->switchToState(4, true);
	for (auto child : chest->getChildren())
	{
		if (!child)
			break;
		child->setOpacity(100);
		child->setColor(Color32(150, 150, 150, child->getOpacity()));
	}
	button->setEnabled(false);
}

// SecretRewardsLayer::updateUnlockedLabel (0x56ca40)
void SecretRewardsLayer::updateUnlockedLabel()
{
	if (_chestLabel)
		_chestLabel->setString(fmt::format("{}/{}", GameStatsManager::countSecretChests(0, true), GameStatsManager::countSecretChests(0, false)));
	if (_inMainLayer)
		return;
	const int have = GameStatsManager::countSecretChests(_rewardType, true);
	const int all = GameStatsManager::countSecretChests(_rewardType, false);
	const std::string text = fmt::format("{}/{}", have, all);
	if (_chestCounter)
		_chestCounter->setString(text);
	Label* counter = _chestCounters.at(_rewardType);
	if (counter)
		counter->setString(text);
	if (have >= all)
	{
		if (_chestCounter)
			_chestCounter->setColor(Color32(0, 255, 255));
		if (counter)
			counter->setColor(Color32(50, 255, 50));
	}
}

// SecretRewardsLayer::onGoldChest (0x56ce20)
void SecretRewardsLayer::onGoldChest(Node*)
{
	const int goldKeys = GameStatsManager::getStat("43");
	int id = 6001;
	while (GameStatsManager::isSecretChestUnlocked(id))
		if (++id - 6001 >= 30)
		{
			id = 0;
			break;
		}
	if (goldKeys >= 1 && id)
	{
		if (GameStatsManager::isSecretChestUnlocked(id))
			return;
		GJRewardItem* item = GameStatsManager::treasureRoomChest(id);
		if (!item)
			return;
		const int n = GameStatsManager::getStat("43");
		if (n < 1)
			return;
		GameStatsManager::setStat("43", n - 1);
		GameStatsManager::preProcessReward(item);
		GameStatsManager::registerRewardsFromItem(item);
		GameStatsManager::storeSecretChest(id, item);
		GameStatsManager::save();
		showRewardLayer(item);
		_goldKeysLabel->setString(std::to_string(GameStatsManager::getStat("43")));
		updateUnlockedGoldLabel();
		GameToolbox::fadeMusic(1.f, 1.f, 0.2f);
		runAction(Sequence::create(DelayTime::create(3.2f), CallFunc::create([this] { fadeInOutMusic(); }), nullptr));
		return;
	}
	const std::string text = id ? "You need a <cy>Gold Key</c> to unlock this <cg>chest</c>."
								: "All out of <cy>Gold Chests</c> right now. Come back later.";
	showKeymaster(text, keymasterFrame(1 - goldKeys));
}

// SecretRewardsLayer::fadeInOutMusic (0x56d520)
void SecretRewardsLayer::fadeInOutMusic() { GameToolbox::fadeMusic(2.f, 0.2f, 1.f); }

// SecretRewardsLayer::updateUnlockedGoldLabel (0x56d590)
void SecretRewardsLayer::updateUnlockedGoldLabel()
{
	const int have = GameStatsManager::countSecretChests(9, true);
	const int all = GameStatsManager::countSecretChests(9, false);
	_goldPriceSprite->setString(fmt::format("{} / {}", have, all));
	_goldPriceSprite->setColor(have < all ? Color32(100, 87, 112) : Color32(50, 255, 50));
}

// SecretRewardsLayer::onBack (0x56d700)
void SecretRewardsLayer::onBack()
{
	if (_inMainLayer)
	{
		GameManager::getInstance()->playMenuMusic();   // GameManager::fadeInMenuMusic
		_keypadEnabled = false;
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, CreatorLayer::scene()));
		return;
	}
	_inMainLayer = true;
	const Size win = Director::getInstance()->getCanvasSize();
	_mainScrollLayer->setTouchEnabled(true);
	_mainLayer->runAction(EaseInOut::create(MoveTo::create(0.4f, Vec2(0.f, 0.f)), 2.f));
	if (_secondaryLayer)
	{
		_secondaryScrollLayer->setTouchEnabled(false);
		_secondaryScrollLayer = nullptr;
		_chestCounter = nullptr;
		_secondaryLayer->runAction(Sequence::create(EaseInOut::create(MoveTo::create(0.4f, Vec2(0.f, win.height + 50.f)), 2.f),
													RemoveSelf::create(), nullptr));
		_secondaryLayer = nullptr;
	}
	updateBackButton();
}

// SecretRewardsLayer::onExit (0x56d8f0)
void SecretRewardsLayer::onExit()
{
	Layer::onExit();
	SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString("TreasureRoomSheet.plist"));
	Director::getInstance()->getTextureCache()->removeTextureForKey(GameToolbox::getTextureString("TreasureRoomSheet.png"));
}

// ---- shopkeepers ----

// delegate only for the dialog that lets the player in
void SecretRewardsLayer::showShopDialog(const Vector<DialogObject*>& lines, int background, int tag, bool canEnter)
{
	auto dialog = DialogLayer::createDialogLayer(nullptr, lines, background);
	if (!dialog)
		return;
	addChild(dialog, 100);
	dialog->setTag(tag);
	if (canEnter)
		dialog->_delegate = this;
	const Size win = Director::getInstance()->getCanvasSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// SecretRewardsLayer::showDialog01 (0x56d930): Scratch
void SecretRewardsLayer::showDialog01()
{
	const char* S = "Scratch";
	const std::string dots = "<d010>.<d010>.<d010>.";
	Vector<DialogObject*> l;
	bool canEnter = false;
	if (GameStatsManager::getStat("13") >= 500 && GameStatsManager::getUGV("10"))
	{
		canEnter = true;
		l.pushBack(line(S, "Oh,<d020> the <cl>diamonds</c>.<d030>\nYou found them.", 10));
		l.pushBack(line(S, "Alright come in, <d010>quickly before someone sees you.", 13));
		l.pushBack(line(S, "You never know who might be watching.", 8));
		l.pushBack(line(S, dots, 9));
	}
	else
	{
		switch (_scratchDialogIndex)
		{
		case 0:
			l.pushBack(line(S, "Uhm,<d030> there is no rope.", 8));
			l.pushBack(line(S, "Just<d010>.<d010>.<d010>. Pretend this never happened.", 9));
			l.pushBack(line(S, dots, 8));
			break;
		case 1:
			l.pushBack(line(S, "I'm gonna need you to stop doing that.", 13));
			l.pushBack(line(S, "If RubRub sees this I am in <cr>BIG</c> trouble.", 8));
			l.pushBack(line(S, "I hate that guy<d010>.<d010>.<d010>.", 12));
			break;
		case 2:
			l.pushBack(line(S, "Finally,<d020> I thought you wou<d010>.<d010>.<d010>.<d030>", 10));
			l.pushBack(line(S, "Wait,<d020> You're not the delivery guy.", 11));
			l.pushBack(line(S, "How am I supposed to run a shop if I don't have any merchandise?", 12));
			l.pushBack(line(S, "I mean, <d040>what shop?", 13));
			l.pushBack(line(S, dots, 8));
			break;
		case 3:
			l.pushBack(line(S, "Look,<d030> I can't let you in.\n<d040>Not without the<d010>.<d010>.<d010>. <cl>stuff</c>.", 8));
			l.pushBack(line(S, "I'm not even supposed to be here.\nI'm just a glitch in the code.", 13));
			l.pushBack(line(S, "Did you hear something?", 8));
			l.pushBack(line(S, dots, 9));
			break;
		case 4:
			l.pushBack(line(S, fmt::format("Alright, alright.<d010> If you collect\n<cy>{}</c> <cl>Diamonds</c> I will let you in.", 500), 10));
			l.pushBack(line(S, fmt::format("Usually the limit is {}, but you look a bit scary.", 1000), 13));
			l.pushBack(line(S, "Just, <d030>get out of here before someone sees you.", 11));
			l.pushBack(line(S, "Do you smell burning chicken?", 8));
			l.pushBack(line(S, dots, 9));
			GameStatsManager::setUGV("10", true);
			break;
		case 5:
			l.pushBack(line(S, fmt::format("Collect <cy>{}</c> <cl>Diamonds</c> and I will let you in.", 500), 10, 0.80000001f));
			l.pushBack(line(S, "Now go away, RubRub might be watching.", 8));
			l.pushBack(line(S, dots, 9));
			break;
		default:
			break;
		}
		if (++_scratchDialogIndex > 5)
			_scratchDialogIndex = 0;
	}
	showShopDialog(l, 2, 1, canEnter);
}

// SecretRewardsLayer::showDialog03 (0x56f230): Potbor
void SecretRewardsLayer::showDialog03()
{
	const char* P = "Potbor";
	const std::string dots = "<d010>.<d010>.<d010>.";
	Vector<DialogObject*> l;
	bool canEnter = false;
	if (GameStatsManager::getStat("13") >= 200 && GameStatsManager::getUGV("21"))
	{
		canEnter = true;
		l.pushBack(line(P, "You found all the <cl>diamonds</c>!?", 21));
		l.pushBack(line(P, "Just need to check: \n<d050> <cl>1</c>, <d050><cl>2</c>, <d050><cl>3</c>, <d050><cy>200</c>. <d050>Yup, all there!", 22));
		l.pushBack(line(P, "My first customer, how exciting!", 20));
		l.pushBack(line(P, dots, 19));
	}
	else
	{
		switch (_potborDialogIndex)
		{
		case 0:
			l.pushBack(line(P, "Oh,<d030> a customer!", 21));
			l.pushBack(line(P, "I never had a customer before.", 22));
			l.pushBack(line(P, "<d010>.<d010>.<d010>.<d050> Not sure what to do.", 19));
			break;
		case 1:
			l.pushBack(line(P, "Let me check the manual.", 24));
			l.pushBack(line(P, "<cg>The Shopkeepers handbook</c>: \n<d030><cy>You give stuff, they pay money.</c>", 22));
			l.pushBack(line(P, "<d010>.<d010>.<d010>.<d050> Sounds simple enough.", 23));
			break;
		case 2:
			l.pushBack(line(P, "<cg>Page 2</c>: Refund policy\n<d030><cy>No refunds!</c>", 25));
			l.pushBack(line(P, "<cg>Page 3</c>: Shopkeeper etiquette\n<cy><d010>.<d010>.<d010>. Probably not important.</c>", 20));
			l.pushBack(line(P, "<cg>Page 4</c>: Self destruct mechanism\n<d030><cy>The page is missing...</c>", 22));
			l.pushBack(line(P, "Not sure if I should be worried about this.", 23));
			break;
		case 3:
			l.pushBack(line(P, fmt::format("<cg>Page 394</c>: Customer must have <cy>{}</c> diamonds.", 200), 24));
			l.pushBack(line(P, "What's a diamond?", 22));
			l.pushBack(line(P, dots, 20));
			GameStatsManager::setUGV("21", true);
			break;
		case 4:
			l.pushBack(line(P, fmt::format("You must collect <cy>{}</c> <cl>Diamonds</c> before I can let you in the <cg>Shop</c>!", 200), 25, 0.80000001f));
			l.pushBack(line(P, "It says so in the handbook<d010>.<d010>.<d010>.", 23));
			l.pushBack(line(P, dots, 20));
			break;
		default:
			break;
		}
		if (++_potborDialogIndex > 4)
			_potborDialogIndex = 0;
	}
	showShopDialog(l, 2, 2, canEnter);
}

// SecretRewardsLayer::showDialogMechanic (0x5704d0)
void SecretRewardsLayer::showDialogMechanic()
{
	const char* M = "The Mechanic";
	Vector<DialogObject*> l;
	bool canEnter = false;
	const int diamonds = GameStatsManager::getStat("13");
	if (diamonds >= 2000 && GameStatsManager::getUGV("36"))
	{
		canEnter = true;
		l.pushBack(line(M, "Now that's an impressive collection of <cl>Diamonds</c>!", 39));
		l.pushBack(line(M, "If anyone asks I didn't let you in.", 37));
		l.pushBack(line(M, "Scratch keeps trying to sneak past my security<d010>.<d010>.<d010>.", 50));
		l.pushBack(line(M, "<i050><s260><co>I CAN'T SEE!?</c></s></i>", 44));
		l.pushBack(line(M, "Ah sorry, <d020>my <cg>goggles</c> were off.\n<co>Come in</c>.", 51));
	}
	else
	{
		switch (_mechanicDialogIndex)
		{
		case 0:
			l.pushBack(line(M, "I'm in the middle of a job.\nCome back later.", 38));
			l.pushBack(line(M, "<cl>Can never get any peace and quiet in this game...</c>", 37));
			break;
		case 1:
			l.pushBack(line(M, "<co>You again!? What now!?</c>", 46));
			l.pushBack(line(M, "I'm busy go bother someone else.", 51));
			l.pushBack(line(M, "<cl>You take one job then all of a sudden you're bugfixing the whole game.</c>", 37));
			break;
		case 2:
			l.pushBack(line(M, "<cl>Hmm so if I push here<d010>.<d010>.<d010>.<d040> maybe...</c>", 45));
			l.pushBack(line(M, "<cl>No, still broken...</c>", 49));
			break;
		case 3:
			l.pushBack(line(M, "I have enough work as it is, can't go around helping everyone.", 51));
			l.pushBack(line(M, fmt::format("Collect <cy>{}</c> <cl>Diamonds</c> so I know you're legit, then we can talk.", 2000), 37));
			l.pushBack(line(M, "<cl>Who ordered this thing it doesn't even fit...</c>", 49));
			GameStatsManager::setUGV("36", true);
			break;
		case 4:
			l.pushBack(line(M, "<cg>Scanning user<d010>.<d010>.<d010>.</c>", 49));
			l.pushBack(line(M, fmt::format("<cg>Scan complete.</c>\nDiamonds: <cc>{}</c>, Required: <cy>{}</c>", diamonds, 2000), 45));
			l.pushBack(line(M, "<co>Hey who are you trying to fool?!</c>", 46));
			l.pushBack(line(M, "<cg>Come back</c> when you have\n<cy>collected</c> more <cl>Diamonds</c><d010>.<d010>.<d010>.", 50));
			break;
		default:
			break;
		}
		if (++_mechanicDialogIndex > 4)
			_mechanicDialogIndex = 0;
	}
	showShopDialog(l, 4, 4, canEnter);
}

// SecretRewardsLayer::showDialogDiamond (0x571740)
void SecretRewardsLayer::showDialogDiamond()
{
	const char* D = "Diamond Shopkeeper";
	Vector<DialogObject*> l;
	bool canEnter = false;
	if (GameStatsManager::getStat("13") >= 1000 && GameStatsManager::getUGV("37"))
	{
		canEnter = true;
		l.pushBack(line(D, "<cl>ShINe! <d040>sHiMmer!</c>", 43));
		l.pushBack(line(D, "<cy>YOU!<d040> ShiNy!<d040> sParKLe!</c>", 41));
		l.pushBack(line(D, "<cl><d010>.<d010>.<d010>.</c>", 48));
	}
	else
	{
		const std::string bring = "<cy><i050><s260>bRinG</s> <d040><s260>ShiNy!</c></s></i>";
		switch (_diamondDialogIndex)
		{
		case 0:
			l.pushBack(line(D, "<cl>gLiTz sCraPe sParKLe TwiNkLe<d010>.<d010>.<d010>.</c>", 42));
			l.pushBack(line(D, "<cl>.<d010>.<d010>.<d010>.</c>", 40));
			l.pushBack(line(D, bring, 40));
			break;
		case 1:
			l.pushBack(line(D, "<cl>gRasP sHinEe tWinKleR<d010>.<d010>.<d010>. <d050>cLiNk!</c>", 43));
			l.pushBack(line(D, bring, 41));
			break;
		case 2:
			l.pushBack(line(D, "<cl>sHimMeR glOrP<d010>.<d010>.<d010>. cRyStAl sHine!</c>", 42));
			l.pushBack(line(D, fmt::format("<cg>{}</c><d010>.<d010>.<d010>. <cy><i050><s260>bRinG</s> <d040><s260>ShiNy!</c></s></i>", 1000), 41));
			GameStatsManager::setUGV("37", true);
			break;
		case 3:
			l.pushBack(line(D, fmt::format("<cy>{}</c><cl><d010>.<d010>.<d010>. gLiSten gLoRp sPaRkle?</c>", 1000), 47, 0.80000001f));
			l.pushBack(line(D, "<cl>.<d010>.<d010>.<d020>.<d030>.<d050></c> <cy>sHiNY</c><cl>?</c>", 48));
			break;
		default:
			break;
		}
		if (++_diamondDialogIndex > 3)
			_diamondDialogIndex = 0;
	}
	showShopDialog(l, 4, 3, canEnter);
}
