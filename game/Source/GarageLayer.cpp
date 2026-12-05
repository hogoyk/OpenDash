#include "GarageLayer.h"
#include "WindowLayout.h"
#include <fstream>
#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <string>
#include <fmt/format.h>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"

#include "AlertLayer.h"
#include "AltDirector.h"
#include "CharacterColorPage.h"
#include "CircleWave.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJItemIcon.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "ItemInfoPopup.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "MenuLayer.h"
#include "OnlineUI.h"
#include "SimplePlayer.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/log.h"
#include "GameToolbox/network.h"

USING_NS_AX;

using namespace GJGarage;

// 36 icons a page: ListButtonBar 12 x 3, 5 / 5 apart, 25 wide (setupPage :335244)
static constexpr int kPerPage = 36;

// the icon grid's centre: (W/2, H/2 - 5 - 60) (setupIconSelect :335620 / setupPage :335243)
static Vec2 gridCentre()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	return Vec2(win.x * 0.5f, win.y * 0.5f - 5.f - 60.f);
}

Scene* GarageLayer::scene(bool popSceneWithTransition)
{
	auto s = Scene::create();
	auto garage = GarageLayer::create();
	garage->_popSceneWithTransition = popSceneWithTransition;
	s->addChild(garage);
	return WindowLayout::rebuildable(s, [popSceneWithTransition] { return GarageLayer::scene(popSceneWithTransition); });
}

GarageLayer* GarageLayer::create()
{
	auto r = new (std::nothrow) GarageLayer();
	if (r && r->init())
	{
		r->autorelease();
		return r;
	}
	AX_SAFE_DELETE(r);
	return nullptr;
}

// GJGarageLayer::init (gd-ida-decomp.cpp:335859-336651; PC 0x273050, same constants)
bool GarageLayer::init()
{
	if (!ax::Node::init())
		return false;

	auto gm = GameManager::getInstance();
	gm->_openedGarage = true;   // +384

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();
	const float lineY = win.y * 0.5f + 50.f;

	// GJ_gradientBG: anchor (0,0), z -2, (W+10)/w x (H+10)/h at (-5,-5), colour (150,150,150)
	auto bg = Sprite::create("GJ_gradientBG.png");
	bg->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(bg, -2);
	bg->setScaleX((win.x + 10.f) / bg->getContentSize().width);
	bg->setScaleY((win.y + 10.f) / bg->getContentSize().height);
	bg->setPosition(-5.f, -5.f);
	bg->setColor(Color32(150, 150, 150, 255));

	// side art: top-left (anchor (0,1), flipped Y, z -1), bottom-left (anchor (0,0), z 1), bottom-right
	// (anchor (1,0), flipped X, z 1); 1 px past the screen edges
	auto topLeft = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	topLeft->setAnchorPoint(Vec2(0.f, 1.f));
	topLeft->setPosition(sL - 1.f, sT + 1.f);
	topLeft->setFlippedY(true);
	addChild(topLeft, -1);
	auto bottomLeft = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	bottomLeft->setAnchorPoint(Vec2(0.f, 0.f));
	bottomLeft->setPosition(sL - 1.f, sB - 1.f);
	addChild(bottomLeft, 1);
	auto bottomRight = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	bottomRight->setAnchorPoint(Vec2(1.f, 0.f));
	bottomRight->setPosition(sR + 1.f, sB - 1.f);
	bottomRight->setFlippedX(true);
	addChild(bottomRight, 1);

	// the name: CCTextInputNode 180 x 50, placeholder "Player", bigFont (goldFont when logged in), z 20
	// at (W/2, top - 34); 15 characters, alphanumerics only, placeholder colour (120,170,240) at 0.7
	const std::string accountName = GameToolbox::accountName();
	const Vec2 namePos(win.x * 0.5f, sT - 34.f);
	if (accountName.empty())
	{
		_usernameInput = GDTextInput::create(180.f, 50.f, "Player", "bigFont.fnt");
		addChild(_usernameInput, 20);
		_usernameInput->setPosition(namePos);
		_usernameInput->setCharLimit(15);
		_usernameInput->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
		_usernameInput->setLabelPlaceholderScale(0.7f);
		_usernameInput->setAllowedChars("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
		_usernameInput->onClosed = [this](GDTextInput*) { textInputClosed(); };
		const std::string playerName = gm->get<std::string>("playerName");   // GameManager +400
		if (!playerName.empty())
			_usernameInput->setString(playerName);
		// "tap to edit" hint until the field was clicked once (GameManager +673)
		if (!gm->get<bool>("clickedName"))
		{
			auto hint = Sprite::createWithSpriteFrameName("GJ_nameTxt_001.png");
			addChild(hint);
			hint->setPosition(namePos + Vec2(115.f, 10.f));
		}
	}
	else
	{
		// logged in: account name in goldFont with GJ_lockGray_001 (0.6, z 2) at (label width / 2 + 8, 10). GDTextInput cannot be
		// disabled, so a plain label with the CCTextInputNode scale rule min(1, 180 / width) stands in.
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), accountName);
		addChild(label, 20);
		label->setPosition(namePos);
		const float w = label->getContentSize().width;
		label->setScale(w > 0.f ? std::min(1.f, 180.f / w) : 1.f);
		auto lock = Sprite::createWithSpriteFrameName("GJ_lockGray_001.png");
		addChild(lock, 2);
		lock->setPosition(namePos + Vec2(w * 0.5f + 8.f, 10.f));
		lock->setScale(0.6f);
	}

	// floorLine_001 at (W/2, H/2 + 50), additive (GL_SRC_ALPHA, GL_ONE)
	auto line = Sprite::createWithSpriteFrameName("floorLine_001.png");
	addChild(line, 0);
	line->setPosition(win.x * 0.5f, lineY);
	line->setBlendFunc(BlendFunc::ADDITIVE);

	// the preview: SimplePlayer(cube) z 0, scale 1.5 for the jetpack else 1.6, standing on the line
	// (line + (0, scale * 30 / 2 + 1)), coloured, then switched to the selected mode (+660)
	_playerObject = SimplePlayer::create(std::max(1, gm->_selectedCube));
	addChild(_playerObject, 0);
	const int mode = (int)gm->_mainSelectedMode;
	_playerObject->setScale(mode == kJetpack ? 1.5f : 1.6f);
	_playerObject->setPosition(line->getPosition() + Vec2(0.f, _playerObject->getScale() * 30.f * 0.5f + 1.f));
	updatePlayerColors();
	if (mode >= 1 && mode <= 8)
	{
		const int id = activeIconForType(mode);
		loadIcon(id, mode);
		_playerObject->updatePlayerFrame(id, static_cast<IconType>(mode));
	}

	setupIconSelect();

	// back (GJ_arrow_03_001, size mult 1.6) at (left + 24, top - 23); the other buttons share its menu (z 1)
	auto menu = GDMenu::create();
	addChild(menu, 1);
	menu->setPosition(sL + 24.f, sT - 23.f);
	auto backItem = OnlineUI::item("GJ_arrow_03_001.png", [this](Node*) { onBack(); });
	backItem->setSizeMult(1.6f);
	menu->addChild(backItem);
	backItem->setPosition(0.f, 0.f);

	// shop rope: the move animation (0, -15), 0.3 s both ways, at (W/2 - 135, H - 25)
	auto shopItem = OnlineUI::item("shopRope_001.png", [this](Node*) { onShop(); });
	shopItem->setDestination(Vec2(0.f, -15.f));
	shopItem->m_fAnimDuration = 0.3f;
	menu->addChild(shopItem);
	shopItem->setPosition(menu->convertToNodeSpace(Vec2(win.x * 0.5f - 135.f, win.y - 25.f)));

	auto shardsItem = OnlineUI::item("GJ_shardsBtn_001.png", [this](Node*) { onShards(); });
	menu->addChild(shardsItem);
	shardsItem->setPosition(menu->convertToNodeSpace(Vec2(30.f, win.y - 80.f)));

	auto paintItem = OnlineUI::item("GJ_paintBtn_001.png", [this](Node*) { onPaint(); });
	menu->addChild(paintItem);
	paintItem->setPosition(menu->convertToNodeSpace(Vec2(30.f, win.y - 120.f)));

	// the stats column: stars at (right - 18, top - 12), each next icon 15 below the previous; "%i"
	// bigFont 0.34 anchor (1, 0.5) at icon + (-12, 0.5)
	struct Stat { const char* frame; float scale; const char* key; };
	static const Stat kStats[] = {
		{"GJ_starsIcon_001.png", 0.54f, "6"},       {"GJ_moonsIcon_001.png", 0.54f, "28"},
		{"GJ_coinsIcon_001.png", 0.51f, "8"},       {"GJ_coinsIcon2_001.png", 0.51f, "12"},
		{"currencyOrbIcon_001.png", 0.54f, "14"},   {"GJ_diamondsIcon_001.png", 0.6f, "13"},
		{"currencyDiamondIcon_001.png", 0.54f, "29"}};
	Vec2 statPos(sR - 18.f, sT - 12.f);
	for (const Stat& s : kStats)
	{
		auto icon = Sprite::createWithSpriteFrameName(s.frame);
		icon->setScale(s.scale);
		addChild(icon);
		icon->setPosition(statPos);
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"),
											 fmt::format("{}", GameStatsManager::getStat(s.key)));
		addChild(label);
		label->setAnchorPoint(Vec2(1.f, 0.5f));
		label->setPosition(statPos + Vec2(-12.f, 0.5f));
		label->setScale(0.34f);
		statPos += Vec2(0.f, -15.f);
	}

	// info (only with a user ID): GJ_infoIcon_001 0.8, size mult 2, at (right - 15, top - 15)
	if (GameToolbox::accountUserID() != 0)
	{
		auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		infoSpr->setScale(0.8f);
		auto infoItem = OnlineUI::item(infoSpr, [this](Node*) { onInfo(); });
		infoItem->setSizeMult(2.f);
		menu->addChild(infoItem);
		infoItem->setPosition(menu->convertToNodeSpace(Vec2(sR - 15.f, sT - 15.f)));
	}

	// keyBackClicked -> onBack (popups and the name field take the key first)
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (e->getKeyCode() != KeyboardEvent::KeyCode::KEY_ESCAPE || OnlineUI::isPopupOpen())
			return;
		if (_usernameInput && _usernameInput->isAttached())
			return;
		onBack();
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

	scheduleUpdate();
	return true;
}

// TextInputDelegate::textInputOpened has no GDTextInput hook: watch the attach state instead
void GarageLayer::update(float)
{
	if (!_usernameInput)
		return;
	const bool attached = _usernameInput->isAttached();
	if (attached && !_inputWasAttached)
		textInputOpened();
	_inputWasAttached = attached;
}

// GJGarageLayer::textInputOpened (:331122): remember the click (+673); a "Player" name starts empty
void GarageLayer::textInputOpened()
{
	GameManager::getInstance()->set<bool>("clickedName", true);
	if (_usernameInput->getString() == "Player")
		_usernameInput->setString("");
}

// GJGarageLayer::textInputClosed (:331183): empty -> "Player"; stored as the player name (+400)
void GarageLayer::textInputClosed()
{
	std::string name = _usernameInput->getString();
	if (name.empty())
		name = "Player";
	auto gm = GameManager::getInstance();
	gm->set<std::string>("playerName", name);
	_usernameInput->setString(name);
	gm->save();
}

// GJGarageLayer::updatePlayerColors (:331912): glow outline = m_playerGlow, colours 1 / 2, the custom
// glow colour unless m_playerGlowColor < 0
void GarageLayer::updatePlayerColors()
{
	auto gm = GameManager::getInstance();
	_playerObject->m_hasGlowOutline = gm->_playerGlow;
	_playerObject->setColors(GameToolbox::colorForIdx(gm->_playerColor), GameToolbox::colorForIdx(gm->_playerColor2));
	if (gm->_playerGlowColor < 0)
		_playerObject->disableCustomGlowColor();
	else
		_playerObject->enableCustomGlowColor(GameToolbox::colorForIdx(gm->_playerGlowColor));
	_playerObject->updateColors();
}

// GJGarageLayer::playerColorChanged (:331984): the grid comes back, the preview takes the new colours
void GarageLayer::playerColorChanged()
{
	if (_iconSelection)
		_iconSelection->setVisible(true);
	updatePlayerColors();
}

// GJGarageLayer::setupIconSelect (:335480-335820; PC 0x275210)
void GarageLayer::setupIconSelect()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float v2 = win.y * 0.5f - 5.f;

	// square02_001 (Rect 0,0,80,80) opacity 75, 385 x 100, z -1 at (W/2, H/2 - 65)
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_001.png"), Rect(0, 0, 80, 80));
	box->setOpacity(75);
	box->setContentSize(Size(385.f, 100.f));
	addChild(box, -1);
	box->setPosition(win.x * 0.5f, v2 - 60.f);

	// "unlock" title 12 above the box
	auto title = Sprite::createWithSpriteFrameName("GJ_unlockTxt_001.png");
	addChild(title);
	title->setAnchorPoint(Vec2(0.5f, 0.5f));
	title->setPosition(box->getPosition() + Vec2(0.f, box->getContentSize().height * 0.5f + 12.f));

	// the tabs (CCMenuItemToggler off / on, size mult 1.2, tag = icon type, both frames at 0.9), z 100,
	// aligned with padding 2 at (W/2, H/2 + 30)
	auto tabMenu = GDMenu::create();
	addChild(tabMenu, 100);
	struct Tab { const char* name; int type; };
	static const Tab kTabs[] = {{"icon", kCube},   {"ship", kShip},     {"ball", kBall},   {"bird", kUfo},
								{"dart", kWave},   {"robot", kRobot},   {"spider", kSpider}, {"swing", kSwing},
								{"jetpack", kJetpack}, {"streak", kSpecial}, {"explosion", kDeathEffect}};
	for (const Tab& t : kTabs)
	{
		auto off = Sprite::createWithSpriteFrameName(fmt::format("gj_{}Btn_off_001.png", t.name));
		auto on = Sprite::createWithSpriteFrameName(fmt::format("gj_{}Btn_on_001.png", t.name));
		auto toggler = MenuItemToggler::create(off, on, [this](MenuItemToggler* item) { selectTab(item->getTag()); });
		// GD's toggler toggles to the pressed button's state AFTER the callback; OpenDash's re-reads the
		// active button after it and would undo selectTab's toggle - selectTab sets the states itself
		toggler->_dontToggle = true;
		toggler->setSizeMult(1.2f);
		tabMenu->addChild(toggler);
		toggler->setTag(t.type);
		_tabButtons.push_back(toggler);
	}
	for (auto toggler : _tabButtons)
	{
		toggler->_offButton->setScale(0.9f);
		toggler->_onButton->setScale(0.9f);
		_iconPages[toggler->getTag()] = -1;
	}
	tabMenu->alignItemsHorizontallyWithPadding(2.f);
	tabMenu->setPosition(win.x * 0.5f, win.y * 0.5f + 30.f);

	// the two GJ_select_001 cursors (0.85, z 1, under the icons)
	_cursor1 = Sprite::createWithSpriteFrameName("GJ_select_001.png");
	_cursor1->setScale(0.85f);
	addChild(_cursor1, 1);
	_cursor2 = Sprite::createWithSpriteFrameName("GJ_select_001.png");
	_cursor2->setScale(0.85f);
	addChild(_cursor2, 1);

	// page arrows (GJ_arrow_01_001 0.8; size mult 1.5 on PC 2.2081, 2.2 on Android) 220 left / right of the
	// box, in the tab menu; the right one is flipped and tagged 1
	auto leftSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	leftSpr->setScale(0.8f);
	_leftArrow = OnlineUI::item(leftSpr, [this](Node*) { onArrow(false); });
	tabMenu->addChild(_leftArrow);
	_leftArrow->setSizeMult(1.5f);
	_leftArrow->setPosition(tabMenu->convertToNodeSpace(box->getPosition() + Vec2(-220.f, 0.f)));
	auto rightSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	rightSpr->setScale(0.8f);
	rightSpr->setFlippedX(true);
	_rightArrow = OnlineUI::item(rightSpr, [this](Node*) { onArrow(true); });
	tabMenu->addChild(_rightArrow);
	_rightArrow->setTag(1);
	_rightArrow->setPosition(tabMenu->convertToNodeSpace(box->getPosition() + Vec2(220.f, 0.f)));
	_rightArrow->setSizeMult(1.5f);

	// the page dots' menu at (W/2, 25)
	_navDotMenu = GDMenu::create();
	addChild(_navDotMenu);
	_navDotMenu->setPosition(win.x * 0.5f, 25.f);

	selectTab(kCube);
}

// GJGarageLayer::selectTab (:335441): only the chosen tab is on (and not clickable)
void GarageLayer::selectTab(int type)
{
	for (auto toggler : _tabButtons)
	{
		const int tag = toggler->getTag();
		toggler->toggle(type == tag);
		toggler->setEnabled(type != tag);
	}
	setupPage(_iconPages[type], type);
}

void GarageLayer::placeCursor(Sprite* cursor, MenuItemSpriteExtra* item)
{
	if (item)
	{
		cursor->setPosition(convertToNodeSpace(item->getParent()->convertToWorldSpace(item->getPosition())));
		cursor->setVisible(true);
	}
	else
		cursor->setVisible(false);
}

// ListButtonBar::create (:62355) + ListButtonPage::init (:62054) for the garage's single page (<= 36 items,
// so no BoomScrollLayer paging / arrows): 12 columns x 3 rows, 5 apart, 25 wide, centred on pos
Node* GarageLayer::createListButtonBar(const std::vector<MenuItemSpriteExtra*>& items, Vec2 pos)
{
	constexpr int cols = 12, rows = 3;
	constexpr float colOff = 5.f, rowOff = 5.f, size = 25.f;
	auto bar = Node::create();
	auto menu = GDMenu::create();
	bar->addChild(menu);
	menu->setPosition(0.f, 0.f);
	const float y0 = pos.y + (float)(rows - 1) * 0.5f * (size + rowOff);
	const float x0 = pos.x - (float)cols * 0.5f * size - (float)(cols - 1) * 0.5f * colOff;
	for (size_t k = 0; k < items.size(); k++)
	{
		const int col = (int)k % cols;
		const int row = (int)std::floor((float)k / (float)cols);
		menu->addChild(items[k]);
		items[k]->setPosition(x0 + size * 0.5f + (float)col * (size + colOff), y0 - (float)row * (size + rowOff));
	}
	return bar;
}

// GJGarageLayer::getItems (:334858; PC 0x2767f0): GJItemIcon browser items at scaleForType in playerSquare-sized buttons tagged
// with the id; the active one becomes m_currentIcon; locked ones get changeToLockedState(1 / scale)
std::vector<MenuItemSpriteExtra*> GarageLayer::getItems(int count, int page, int type, int current)
{
	_iconPages[type] = page;
	const int last = std::min(count, kPerPage * page + kPerPage);
	const int unlockType = iconTypeToUnlockType(type);
	auto square = Sprite::createWithSpriteFrameName("playerSquare_001.png");
	const Size squareSize = square ? square->getContentSize() : Size(30.f, 30.f);
	_currentIcon = nullptr;

	std::vector<MenuItemSpriteExtra*> items;
	for (int id = kPerPage * page + 1; id <= last; id++)
	{
		const bool unlocked = isIconUnlocked(id, type);
		auto icon = GJItemIcon::createBrowserItem(unlockType, id);
		if (!icon)
			continue;
		const float scale = GJItemIcon::scaleForType(unlockType);
		icon->setScale(scale);
		auto item = MenuItemSpriteExtra::create(icon, [this, type](Node* n) { onSelect(static_cast<MenuItemSpriteExtra*>(n), type); });
		item->setContentSize(squareSize);
		icon->setPosition(squareSize.width * 0.5f, squareSize.height * 0.5f);
		item->setTag(id);
		items.push_back(item);
		if (id == current)
			_currentIcon = item;
		if (!unlocked)
			icon->changeToLockedState(1.f / scale);
	}
	return items;
}

// GJGarageLayer::getItems(IconType) (:334951): page 0 of everything
std::vector<MenuItemSpriteExtra*> GarageLayer::getItems(int type)
{
	return getItems(countForType(type), 0, type, activeIconForType(type));
}

// GJGarageLayer::setupPage (:335161-335356; PC 0x276090)
void GarageLayer::setupPage(int page, int type)
{
	_iconType = type;
	_cursor2->setVisible(type == kSpecial);
	// the trail tab is its own page; the arrows and dots keep the previous tab's state (GD returns here)
	if (_iconType == kSpecial)
	{
		setupSpecialPage();
		return;
	}

	const int active = activeIconForType(type);
	const int count = countForType(type);
	if (page == -1)
	{
		const float v14 = std::floor((float)((active - 1) / kPerPage));
		page = std::max((int)v14, 0);
	}
	_iconPages[type] = page;

	auto items = getItems(count, page, type, active);
	if (_iconSelection)
	{
		_iconSelection->removeFromParent();
		_iconSelection = nullptr;
	}
	_iconSelection = createListButtonBar(items, gridCentre());
	addChild(_iconSelection, 100);
	placeCursor(_cursor1, _currentIcon);

	const bool paged = count > kPerPage;
	_leftArrow->setEnabled(paged);
	_leftArrow->setVisible(paged);
	_rightArrow->setEnabled(paged);
	_rightArrow->setVisible(paged);
	_navDotMenu->setEnabled(paged);
	if (!paged)
		_navDotMenu->setVisible(false);
	else
	{
		_navDotMenu->setVisible(true);
		_navDotMenu->removeAllChildren();
		const int dots = (int)(std::floor((float)(count / kPerPage)) + 1.f);
		// gj_navDotBtn (0.9, size mult 1.1, tag = page) created on demand and kept
		while (dots > (int)_pageButtons.size())
		{
			auto spr = Sprite::createWithSpriteFrameName("gj_navDotBtn_on_001.png");
			spr->setScale(0.9f);
			auto dot = OnlineUI::item(spr, [this](Node* n) { onNavigate(n->getTag()); });
			dot->setTag((int)_pageButtons.size());
			_pageButtons.pushBack(dot);
			dot->setSizeMult(1.1f);
		}
		for (int i = 0; i < dots; i++)
		{
			auto dot = _pageButtons.at(i);
			_navDotMenu->addChild(dot);
			dot->setSpriteFrame(i == page ? "gj_navDotBtn_on_001.png" : "gj_navDotBtn_off_001.png");
		}
		_navDotMenu->alignItemsHorizontallyWithPadding(6.f);
	}

	// death effects: the "Explode" check box (gv 0153 off = on), goldFont label 0.5 max 80 wide, (8, 0)
	// from a 0.6 box at (W/2 - 165, grid centre - 30), in a menu inside the bar
	if (type == kDeathEffect)
	{
		const Vec2 win = Director::getInstance()->getVisibleSize();
		auto menu = GDMenu::create();
		_iconSelection->addChild(menu, 1);
		menu->setPosition(0.f, 0.f);
		const bool explode = !GameManager::getInstance()->getGameVariable("0153");
		createToggleButton("Explode", [](MenuItemToggler*) { GameManager::getInstance()->toggleGameVariable("0153"); },
						   explode, menu, Vec2(win.x * 0.5f - 165.f, gridCentre().y - 30.f), _iconSelection, 0.6f, 0.5f,
						   80.f, Vec2(8.f, 0.f), "goldFont.fnt", false);
	}
}

// GJGarageLayer::setupSpecialPage (:334979-335145; PC 0x276ac0): trails on the first row, ship fires on
// the second (their own bar, cursor 2), the three toggle items (gjItem 18-20) on the third
void GarageLayer::setupSpecialPage()
{
	if (_iconSelection)
	{
		_iconSelection->removeFromParent();
		_iconSelection = nullptr;
	}
	const Vec2 centre = gridCentre();

	auto trails = getItems(kSpecial);
	_iconSelection = createListButtonBar(trails, centre);
	addChild(_iconSelection, 100);
	placeCursor(_cursor1, _currentIcon);

	auto fires = getItems(kShipFire);
	auto fireBar = createListButtonBar(fires, centre + Vec2(0.f, -30.f));
	_iconSelection->addChild(fireBar, 100);
	placeCursor(_cursor2, _currentIcon);

	auto menu = GDMenu::create();
	_iconSelection->addChild(menu, 1000);
	menu->setPosition(0.f, 0.f);
	const Vec2 base = menu->convertToNodeSpace(_iconSelection->convertToWorldSpace(
		Vec2(centre.x - 137.5f - 27.5f, centre.y - 30.f)));
	auto square = Sprite::createWithSpriteFrameName("playerSquare_001.png");
	const Size squareSize = square ? square->getContentSize() : Size(30.f, 30.f);
	int k = 0;
	for (int id = 18; id != 21; id++)
	{
		const bool unlocked = isIconUnlocked(id, kItem);
		const int unlockState = getItemUnlockState(id, 12);
		auto icon = GJItemIcon::createBrowserItem(12, id);
		if (!icon)
			continue;
		if (unlocked)
			icon->toggleEnabledState(isItemEnabled(12, id));
		const float scale = GJItemIcon::scaleForType(12);
		icon->setScale(scale);
		auto item = MenuItemSpriteExtra::create(icon, [this](Node* n) { onToggleItem(static_cast<MenuItemSpriteExtra*>(n)); });
		item->setContentSize(squareSize);
		icon->setPosition(squareSize.width * 0.5f, squareSize.height * 0.5f);
		item->setTag(id);
		menu->addChild(item);
		item->setPosition(base + Vec2((float)(30 * k++), 0.f));
		if (!unlocked)
		{
			if (unlockState)
				icon->changeToLockedState(1.f / scale);
			else
				icon->darkenStoreItem(5);
		}
	}
}

// GJGarageLayer::onSelect (:332429-332670; PC 0x277170)
void GarageLayer::onSelect(MenuItemSpriteExtra* item, int type)
{
	const int id = item->getTag();
	// GD (0x37fb60): a locked icon opens showUnlockPopup instead; OpenDash keeps it selectable (kLockedSelectable)
	if (!isIconUnlocked(id, type) && !kLockedSelectable)
	{
		showUnlockPopup(id, iconTypeToUnlockType(type));
		return;
	}

	auto gm = GameManager::getInstance();
	setActiveIcon(type, id);
	if (type == kSpecial && id == 2)
		playRainbowEffect();
	placeCursor(type == kShipFire ? _cursor2 : _cursor1, item);

	if ((unsigned)type <= 8u)
	{
		loadIcon(id, _iconType);
		_playerObject->updatePlayerFrame(id, static_cast<IconType>(_iconType));
		gm->_mainSelectedMode = static_cast<IconType>(_iconType);   // +660
		_playerObject->setScale(_iconType == kJetpack ? 1.5f : 1.6f);
	}
	// the selected icon tapped again: showUnlockPopup
	if (_iconID == id && _selectedIconType == type)
		showUnlockPopup(id, iconTypeToUnlockType(type));
	_iconID = id;
	_selectedIconType = type;
	gm->save();
}

// GJGarageLayer::onToggleItem (0x380210): locked -> showUnlockPopup; else flip the item
void GarageLayer::onToggleItem(MenuItemSpriteExtra* item)
{
	const int id = item->getTag();
	if (!isIconUnlocked(id, kItem))
	{
		showUnlockPopup(id, iconTypeToUnlockType(kItem));
		return;
	}
	const bool enabled = !isItemEnabled(12, id);
	setItemEnabled(12, id, enabled);
	static_cast<GJItemIcon*>(item->getSprite())->toggleEnabledState(enabled);
	GameManager::getInstance()->save();
}

// GJGarageLayer::showUnlockPopup (0x380600): ItemInfoPopup; cube 13 (the "Supporter" icon) is Scratch's dialog in GD
// whose dialogClosed (0x380fe0) awards geometry.ach.rate with a CurrencyRewardLayer burst: not ported (shows the popup)
void GarageLayer::showUnlockPopup(int itemID, int unlockType)
{
	if (auto popup = ItemInfoPopup::create(itemID, unlockType))
		popup->show();
}

// GJGarageLayer::onArrow (:335372): tag 1 = next; below 0 wraps to count / 36, past it to 0
void GarageLayer::onArrow(bool right)
{
	const int count = countForType(_iconType);
	const int page = _iconPages[_iconType];
	const int next = right ? page + 1 : page - 1;
	int target = count / kPerPage;
	if (next >= 0)
		target = next > count / kPerPage ? 0 : next;
	setupPage(target, _iconType);
}

// GJGarageLayer::onNavigate (:335419)
void GarageLayer::onNavigate(int page)
{
	setupPage(page, _iconType);
}

// GJGarageLayer::playRainbowEffect (:331484; PC 0x278b10): three non-fading, eased CCCircleWaves at the preview (z -1, 0.5 s,
// additive, line width 4): red 4 -> 64 at 0.8, green 1 -> 60 at 0.8, blue 20 -> 60 at 1.0 (its line-width flag is off: draws with the 4 left in GL).
void GarageLayer::playRainbowEffect()
{
	struct Wave { float r0, r1; Color32 c; };
	const Wave waves[3] = {{4.f, 64.f, Color32(255, 0, 0, 204)},
						   {1.f, 60.f, Color32(0, 255, 0, 204)},
						   {20.f, 60.f, Color32(0, 0, 255, 255)}};
	for (const Wave& w : waves)
	{
		auto wave = CircleWave::create(0.5f, w.c, w.r0, w.r1, false, false, 4.f, true);
		wave->setPosition(_playerObject->getPosition());
		addChild(wave, -1);
	}
}

// GJGarageLayer::onBack (:330785; PC 0x279030). Opened from a level page (GameManager +788): pop back and slide this layer up
// (MoveTo(0.3, (0, H)) EaseIn 2, then removed); else MenuLayer in a 0.5 s fade.
void GarageLayer::onBack()
{
	if (_hasClosed)
		return;
	GameManager::getInstance()->save();
	_hasClosed = true;
	if (_popSceneWithTransition)
	{
		_popSceneWithTransition = false;
		auto dir = AltDirector::getInstance();
		retain();
		removeFromParentAndCleanup(false);
		dir->popScene();
		auto stack = dir->getScenesStack();
		if (!stack.empty())
		{
			stack.back()->addChild(this, 1000);
			const float h = Director::getInstance()->getVisibleSize().height;
			runAction(Sequence::create(
				CallFunc::create([this]() { _eventDispatcher->pauseEventListenersForTarget(this, true); }),
				EaseIn::create(MoveTo::create(0.3f, Vec2(0.f, h)), 2.f), RemoveSelf::create(), nullptr));
		}
		release();
		return;
	}
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, MenuLayer::scene()));
}

// GJGarageLayer::onShop (:330754): GJShopLayer in a CCTransitionMoveInT - the shop is not ported
void GarageLayer::onShop()
{
	GameToolbox::log("GarageLayer: GJShopLayer is not ported");
}

// GJGarageLayer::onShards (:330482): ShardsPage - not ported
void GarageLayer::onShards()
{
	GameToolbox::log("GarageLayer: ShardsPage is not ported");
}

// GJGarageLayer::onPaint (:330507): CharacterColorPage (delegate = this), the grid hidden while it is up
void GarageLayer::onPaint()
{
	auto page = CharacterColorPage::create();
	if (!page)
		return;
	page->_onColorChanged = [this]() { playerColorChanged(); };
	page->show();
	if (_iconSelection)
		_iconSelection->setVisible(false);
}

// GJGarageLayer::onInfo (:330223): FLAlertLayer "User Info" / "<cy>UserID:</c> %i", OK, width 300
void GarageLayer::onInfo()
{
	auto alert = AlertLayer::create("User Info", fmt::format("<cy>UserID:</c> {}", GameToolbox::accountUserID()), "OK", 300.f, nullptr);
	if (alert)
		alert->show();
}
