#include "ParentalOptionsLayer.h"

#include <algorithm>
#include <cmath>
#include <new>

#include "AlertLayer.h"
#include "GameManager.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "GameToolbox/getTextureString.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"
#include "PopupLayer.h"

USING_NS_AX;

// FLAlertLayer::init swallows every touch and key while the layer is up (the same as the other popups here)
static void blockParentalInput(LayerColor* layer, std::function<void()> onEscape)
{
	auto block = PointerEventListener::create();
	block->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	block->onPointerDown = [](PointerEvent*) { return true; };
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(block, layer);
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [onEscape](KeyboardEvent* e) {
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_F11)
			return;
		e->stopPropagation();
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onEscape();
	};
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, layer);
}

ParentalOptionsLayer* ParentalOptionsLayer::create()
{
	auto ret = new (std::nothrow) ParentalOptionsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// ParentalOptionsLayer::init (GD 0x4ce340): FLAlertLayer 75, GJ_square02 360 x 260, title "Parental Control"
// (bigFont 0.6 at H/2 + 114), the menu at z 10, close, the lock toggle, the cards and the page arrows
bool ParentalOptionsLayer::init()
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 75)))
		return false;
	blockParentalInput(this, [this]() { onClose(); });

	_mainLayer = Layer::create();
	addChild(_mainLayer);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;

	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0.f, 0.f, 80.f, 80.f));
	box->setContentSize({360.f, 260.f});
	_mainLayer->addChild(box, -1);
	box->setPosition(cx, cy);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Parental Control");
	title->setPosition(cx, cy + 130.f - 16.f);
	_mainLayer->addChild(title);
	title->setScale(0.6f);

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);
	// Layer-space point to the menu's space (the same conversion createToggleButton applies to its positions)
	auto menuSpace = [this](float x, float y) {
		return _buttonMenu->convertToNodeSpace(_buttonMenu->getParent()->convertToWorldSpace(Vec2(x, y)));
	};

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	auto close = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	close->setSizeMult(1.5f);
	_buttonMenu->addChild(close);
	close->setPosition(menuSpace(cx - 180.f + 5.f, cy + 130.f - 5.f));

	// The lock (off: GJ_lock_open_001, on: GJ_lock_001), 1.5 sizeMult, bottom-right; gv 0228 is the lock state
	auto lockOff = Sprite::createWithSpriteFrameName("GJ_lock_open_001.png");
	auto lockOn = Sprite::createWithSpriteFrameName("GJ_lock_001.png");
	_lockToggle = MenuItemToggler::create(lockOff, lockOn, [](MenuItemToggler*) {
		GameManager::getInstance()->toggleGameVariable("0228");   // FUN_1404cfdc0
	});
	_lockToggle->setSizeMult(1.5f);
	_buttonMenu->addChild(_lockToggle);
	_lockToggle->setPosition(menuSpace(cx + 156.f, cy - 106.f));
	_lockToggle->toggle(GameManager::getInstance()->getGameVariable("0228"));

	// The restrictions, in GD's order (FUN_1404ce970 for page 0 / FUN_1404cf140 for page 1)
	addCard("0218", "Safe Mode", "Blocks all communication.\nOnly approved online levels.",
			"<cy>Safe Mode</c> blocks comments, posts, messages, friend requests, user search and uploads. Online levels are limited to <cg>Featured</c>, <cg>Daily</c>, <cg>Weekly</c>, <cg>Events</c>, <cg>Gauntlets</c> and <cg>Map Packs</c>. Social links are hidden. Account privacy is set to block messages, friend requests and comments.");
	addCard("0219", "Offline Mode", "No online levels or profiles.\nIncludes Safe Mode.",
			"<cy>Offline Mode</c> blocks everything Safe Mode blocks, plus online levels, profiles and leaderboards.");
	addCard("0075", "Disable\nComments", nullptr, nullptr);
	addCard("0076", "Disable\nPosts", nullptr, nullptr);
	addCard("0243", "Disable\nMessaging", nullptr, nullptr);
	addCard("0077", "Only Curated\nLevels", nullptr, nullptr);

	// Two pages: page 0 holds the two described online-mode cards, page 1 the four plain toggles in two columns.
	// The arrows (GJ_arrow_03_001) sit 224 from the centre at mid height
	_pageCount = 0;
	for (const auto& c : _cards)
		_pageCount = std::max(_pageCount, c.page + 1);

	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	auto prev = MenuItemSpriteExtra::create(prevSpr, [this](Node*) { goToPage(_page - 1); });
	_buttonMenu->addChild(prev);
	prev->setPosition(menuSpace(cx - 224.f, cy));
	prev->setTag(-1);

	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	nextSpr->setFlippedX(true);
	auto next = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { goToPage(_page + 1); });
	_buttonMenu->addChild(next);
	next->setPosition(menuSpace(cx + 224.f, cy));
	next->setTag(1);
	_prevArrow = prev;
	_nextArrow = next;

	refreshOnlineToggles();
	goToPage(0);
	return true;
}

// The number of toggles already on a page (GD FUN_1404cf720 "page_%i" counter, read by MoreVideoOptionsLayer::countForPage)
int ParentalOptionsLayer::countOnPage(int page) const
{
	int n = 0;
	for (const auto& c : _cards)
		if (c.page == page)
			n++;
	return n;
}

// One restriction card: page 0 = FUN_1404ce970 (panel, description, info icon), page 1 = FUN_1404cf140 (two checkbox
// columns).
void ParentalOptionsLayer::addCard(const char* key, const char* label, const char* description, const char* info)
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;
	const int page = description ? 0 : 1;
	const int count = countOnPage(page);

	if ((int)_pageLayers.size() <= page)
	{
		auto layer = Layer::create();
		_mainLayer->addChild(layer);
		layer->setVisible(false);
		_pageLayers.push_back(layer);
	}
	ax::Layer* pageLayer = _pageLayers[page];

	Card card;
	card.key = key;
	card.label = label;
	card.info = info ? info : "";
	card.page = page;
	const size_t i = _cards.size();

	if (page == 0)
	{
		const Vec2 cardPos(cx - 120.f, cy + 50.f - 80.f * count);

		auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square05.png"), Rect(0.f, 0.f, 80.f, 80.f));
		panel->setContentSize({340.f, 60.f});
		pageLayer->addChild(panel, -1);
		panel->setPosition(cx, cardPos.y);

		card.toggle = createToggleButton(
			label, [this, i](MenuItemToggler*) { onCardToggled(i); },
			GameManager::getInstance()->getGameVariable(key), _buttonMenu,
			cardPos, pageLayer, 0.9f, 0.55f, 120.f, {8.f, 0.f}, "bigFont.fnt", false);
		card.toggle->setSizeMult(1.2f);
		// FUN_1404ce970 (2.209 0x4ce970) sets pCVar11[0x189] = 1 on these: the click does NOT flip the box, its state comes
		// from the refresh after the variable changed (FUN_1404d04c0)
		card.toggle->_dontToggle = true;

		// The description: chatFont 0.6, anchored left-middle at the checkbox + (155, 0), no wrap width (GD -1)
		auto desc = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), description);
		desc->setScale(0.6f);
		desc->setAnchorPoint({0.f, 0.5f});
		desc->setPosition(cardPos + Vec2(155.f, 0.f));
		pageLayer->addChild(desc);

		if (info)
		{
			auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
			icon->setScale(0.6f);
			auto infoBtn = MenuItemSpriteExtra::create(icon, [this, i](Node*) {
				AlertLayer::create("Info", _cards[i].info, "OK", nullptr)->show();   // layerForPage: title "Info", button "OK"
			});
			infoBtn->setSizeMult(2.f);
			_buttonMenu->addChild(infoBtn);
			infoBtn->setPosition(card.toggle->getPosition() + Vec2(-27.f, 16.f));
			card.infoIcon = infoBtn;
		}
	}
	else
	{
		// Two columns; a new row every second toggle from the third on
		Vec2 pos(count % 2 == 0 ? cx - 135.f : cx + 35.f, cy + 50.f);
		if (count >= 2)
			pos.y -= std::floor(count * 0.5f) * 48.f;

		card.toggle = createToggleButton(
			label, [this, i](MenuItemToggler*) { onCardToggled(i); },
			GameManager::getInstance()->getGameVariable(key), _buttonMenu,
			pos, pageLayer, 0.8f, 0.5f, 110.f, {8.f, 0.f}, "bigFont.fnt", false);
		card.toggle->setSizeMult(1.f);
	}
	_cards.push_back(std::move(card));
}

// ParentalOptionsLayer::onToggle (GD 0x4cfe10 path): the card's variable is flipped, the layer is marked changed, and the
// Safe / Offline checkboxes are brought in line: Safe Mode shows as on while either mode is on (FUN_1404d04c0)
void ParentalOptionsLayer::onCardToggled(size_t index)
{
	GameManager::getInstance()->toggleGameVariable(_cards[index].key.c_str());
	_dirty = true;
	refreshOnlineToggles();
}

void ParentalOptionsLayer::refreshOnlineToggles()
{
	auto gm = GameManager::getInstance();
	const bool safe = gm->getGameVariable("0218") || gm->getGameVariable("0219");
	const bool offline = gm->getGameVariable("0219");
	for (auto& c : _cards)
	{
		if (c.key == "0218" && c.toggle)
			c.toggle->toggle(safe);
		else if (c.key == "0219" && c.toggle)
			c.toggle->toggle(offline);
	}
}

// FUN_1404cf860: the page is clamped, its cards are shown and the arrows follow the page
void ParentalOptionsLayer::goToPage(int page)
{
	if (page < 0)
		page = 0;
	if (page > _pageCount - 1)
		page = _pageCount - 1;
	_page = page;

	for (auto& c : _cards)
	{
		const bool shown = c.page == _page;
		if (c.toggle)
			c.toggle->setVisible(shown);
		if (c.infoIcon)
			c.infoIcon->setVisible(shown);
	}
	for (int p = 0; p < (int)_pageLayers.size(); p++)
		_pageLayers[p]->setVisible(p == _page);

	if (_prevArrow)
		_prevArrow->setVisible(_page > 0);
	if (_nextArrow)
		_nextArrow->setVisible(_page < _pageCount - 1);
}

void ParentalOptionsLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

// Leaving the layer saves the variables that were changed here
void ParentalOptionsLayer::onClose()
{
	if (_dirty)
		GameManager::getInstance()->save();
	removeFromParentAndCleanup(true);
}
