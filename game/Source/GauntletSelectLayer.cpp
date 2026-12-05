#include "GauntletSelectLayer.h"
#include "WindowLayout.h"

#include <algorithm>
#include <fmt/format.h>
#include <map>

#include "AlertLayer.h"
#include "BoomScrollLayer.h"
#include "CreatorDestinations.h"
#include "GDMenu.h"
#include "GameLevelManager.h"
#include "GameStatsManager.h"
#include "GauntletLayer.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/scene/Scene.h"
#include "axmol/2d/Transition.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// GameLevelManager's gauntlet list (getGauntlets, 2.209 0x22ea10, GD's +0x4a0 dictionary) kept between visits
	std::vector<GauntletPack> s_gauntlets;
	bool s_gauntletsLoaded = false;
	bool s_gauntletsActive = false;

	// GameManager +0x45c: the gauntlet last opened (onPlay sets it, onBack sets 1 = "back in the creator")
	int s_lastGauntlet = 0;
	// GameLevelManager +0xc5 (flag, cleared by setupGauntlets) and +0x3ec: the unlock page request
	bool s_unlockPageFlag = false;
	int s_unlockPageID = 0;

	// the gauntlet 7 gate: GameManager::getUGV(&"19") = the "ugv_19" key
	bool gauntletSevenUnlocked()
	{
		return GameStatsManager::getUGV("19");
	}

	// the info text (GauntletSelectLayer::onInfo 2.209 0x2fbc80)
	const char* kInfoText =
		"<cg>Gauntlets</c> are themed collections of 5 rated levels that give a special <cy>reward</c> once beaten. "
		"They are made by RobTop based on which levels fit the theme or through official <cl>creator contests</c>. "
		"Follow RobTop on social media to be notified about future contests!";

	// GameLevelManager's gauntlet list entry for an id (the dictionary lookup in onPlay / setupGauntlets)
	const GauntletPack* findPack(int id)
	{
		for (const auto& pack : s_gauntlets)
			if (pack.id == id)
				return &pack;
		return nullptr;
	}

	// GameStatsManager::isSpecialChestUnlocked(getGauntletRewardKey(id)); nothing records an opened chest yet
	bool specialChestUnlocked(int id)
	{
		return GameStatsManager::isSpecialChestUnlocked(GameStatsManager::gauntletRewardKey(id));
	}

	// GauntletSelectLayer::parsePack: getGJGauntlets21.php "&secret=%s&special=1&vkey=%i" (vkey 51) answers '|' separated
	// "key:value:..." records (GJMapPack::create 0x268940)
	GauntletPack parsePack(std::string_view rec)
	{
		std::map<int, std::string> d;
		auto parts = GameToolbox::splitByDelimStringView(rec, ':');
		for (size_t i = 0; i + 1 < parts.size(); i += 2)
			d[GameToolbox::stoi(std::string(parts[i]))] = std::string(parts[i + 1]);

		GauntletPack pack;
		auto get = [&](int key) { return d.contains(key) ? d[key] : std::string(); };
		pack.id = GameToolbox::stoi(get(1));              // GJMapPack +0x148
		pack.name = get(2);
		pack.colors = get(3);
		pack.key4 = GameToolbox::stoi(get(4));
		pack.key5 = GameToolbox::stoi(get(5));
		pack.key6 = GameToolbox::stoi(get(6));            // GJMapPack +0x14c
		for (auto lvl : GameToolbox::splitByDelimStringView(get(7), ','))
			if (!lvl.empty())
				pack.levels.push_back(GameToolbox::stoi(std::string(lvl)));
		return pack;
	}
}

ax::Scene* CreatorDestinations::gauntlets()
{
	return GauntletSelectLayer::scene();
}

ax::Scene* GauntletSelectLayer::scene()
{
	auto scene = ax::Scene::create();
	scene->addChild(GauntletSelectLayer::create());
	return WindowLayout::rebuildable(scene, [] { return GauntletSelectLayer::scene(); });
}

GauntletSelectLayer* GauntletSelectLayer::create()
{
	auto ret = new (std::nothrow) GauntletSelectLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void GauntletSelectLayer::setLastGauntlet(int gauntletID)
{
	s_lastGauntlet = gauntletID;
}

void GauntletSelectLayer::requestUnlockPage(int gauntletID)
{
	s_unlockPageFlag = true;
	s_unlockPageID = gauntletID;
}

GauntletSelectLayer::~GauntletSelectLayer()
{
	*_alive = false;
	// GauntletSelectLayer::onExit (0x2fff60) removes the sheet only when backing out (m_exiting): a gauntlet opened from
	// here still builds its islands from it. Kept until destruction so the tiles still draw when a pushed layer pops.
	if (_exiting)
		SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString("GauntletSheet.plist"));
}

void GauntletSelectLayer::onExit()
{
	*_alive = false;
	Layer::onExit();
}

// GauntletSelectLayer::init (2.209 0x2fb0f0)
bool GauntletSelectLayer::init()
{
	if (!ax::Node::init())
		return false;
	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();

	// GauntletSheet.png + GauntletSheet.plist (addImage + addSpriteFramesWithFile): the title and the island art
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("GauntletSheet.plist"));

	// GJ_gradientBG in dark grey (0x333333) at (-5,-5) scaled to (W+10, H+10), z -2 (plain file name, as in the decomp)
	if (auto bg = Sprite::create("GJ_gradientBG.png"))
	{
		bg->setAnchorPoint({0.f, 0.f});
		const Size rect = bg->getTextureRect().size;
		bg->setScaleX((W + 10.f) / rect.width);
		bg->setScaleY((H + 10.f) / rect.height);
		bg->setPosition({-5.f, -5.f});
		bg->setColor({0x33, 0x33, 0x33});
		addChild(bg, -2);
	}

	// "The Lost Gauntlets" title at (W/2, sT-28)
	if (auto title = Sprite::createWithSpriteFrameName("theLostGauntletsLabel_001.png"))
	{
		addChild(title);
		title->setPosition({W * 0.5f, sT - 28.f});
	}

	// gauntletCorner_001 in the four corners (flipped toward the centre), colour 0x4c4c4c, z 1
	struct Corner { float x, y, ax, ay; bool flipX, flipY; };
	const Corner corners[4] = {
		{sL - 1.f, sB - 1.f, 0.f, 0.f, false, false},
		{sR + 1.f, sB - 1.f, 1.f, 0.f, true, false},
		{sL - 1.f, sT + 1.f, 0.f, 1.f, false, true},
		{sR + 1.f, sT + 1.f, 1.f, 1.f, true, true},
	};
	for (const auto& c : corners)
	{
		auto spr = Sprite::createWithSpriteFrameName("gauntletCorner_001.png");
		if (!spr)
			continue;
		spr->setAnchorPoint({c.ax, c.ay});
		spr->setPosition({c.x, c.y});
		spr->setFlippedX(c.flipX);
		spr->setFlippedY(c.flipY);
		spr->setColor({0x4c, 0x4c, 0x4c});
		addChild(spr, 1);
	}

	// navigation (z 5): both arrows 0.8 scale, 2.0 hit size, hidden until the pages exist
	auto navMenu = GDMenu::create();
	addChild(navMenu, 5);
	auto left = Sprite::createWithSpriteFrameName("navArrowBtn_001.png");
	left->setScale(0.8f);
	left->setFlippedX(true);
	_prevBtn = OnlineUI::item(left, [this](Node*) { onPrev(); });
	_prevBtn->setSizeMult(2.f);
	navMenu->addChild(_prevBtn);
	_prevBtn->setPosition(OnlineUI::toMenu(navMenu, {sL + 25.f, H * 0.5f}));
	_prevBtn->setVisible(false);

	auto right = Sprite::createWithSpriteFrameName("navArrowBtn_001.png");
	right->setScale(0.8f);
	_nextBtn = OnlineUI::item(right, [this](Node*) { onNext(); });
	_nextBtn->setSizeMult(2.f);
	navMenu->addChild(_nextBtn);
	_nextBtn->setPosition(OnlineUI::toMenu(navMenu, {sR - 25.f, H * 0.5f}));
	_nextBtn->setVisible(false);

	// refresh (GJ_updateBtn 0.75) bottom-right, hidden until a load finishes
	auto refreshSpr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	refreshSpr->setScale(0.75f);
	_refreshBtn = OnlineUI::item(refreshSpr, [this](Node*) { onRefresh(); });
	navMenu->addChild(_refreshBtn);
	_refreshBtn->setPosition(OnlineUI::toMenu(navMenu, {sR - 25.f, 25.f}));
	_refreshBtn->setVisible(false);

	// back (GJ_arrow_01 1.6) at (sL+25, sT-22) with the info button (2.0) at (sL+30, sB+30)
	auto backBtn = OnlineUI::item("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backBtn);
	addChild(backMenu, 1);
	backMenu->setPosition({sL + 25.f, sT - 22.f});
	auto info = OnlineUI::item("GJ_infoIcon_001.png", [this](Node*) { onInfo(); });
	info->setSizeMult(2.f);
	backMenu->addChild(info);
	info->setPosition(OnlineUI::toMenu(backMenu, {sL + 30.f, sB + 30.f}));

	// loading circle (colour 0x646464, hidden) and the failure text (600 wide, 0.6 scale, at (W/2, H/2+10), z 10)
	_loading = LoadingCircle::create();
	addChild(_loading, 105);
	_loading->getCircle()->setColor({100, 100, 100});
	_loading->setVisible(false);
	_error = TextArea::create("Something went wrong\nplease try again later", "bigFont.fnt", 1.f, 600.f, {0.5f, 1.f}, 30.f);
	_error->setPosition({W * 0.5f, H * 0.5f + 10.f});
	_error->setScale(0.6f);
	addChild(_error, 10);
	_error->setVisible(false);

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (OnlineUI::isPopupOpen())
			return;
		switch (e->getKeyCode())
		{
		case KeyboardEvent::KeyCode::KEY_ESCAPE: onBack(); break;
		case KeyboardEvent::KeyCode::KEY_LEFT_ARROW: onPrev(); break;
		case KeyboardEvent::KeyCode::KEY_RIGHT_ARROW: onNext(); break;
		default: break;
		}
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

	if (s_gauntletsLoaded)
		setupGauntlets();
	else
		requestGauntlets();
	return true;
}

// the get_gauntlets request (getGauntlets, 2.209 0x22ea10)
void GauntletSelectLayer::requestGauntlets()
{
	_loading->setVisible(true);
	_refreshBtn->setVisible(false);
	if (s_gauntletsActive)
		return;
	s_gauntletsActive = true;
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&secret={}&special=1&vkey=51", GameToolbox::kGJSecret);
	auto alive = _alive;
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJGauntlets21.php", post, ax::network::HttpRequest::Type::POST,
		[alive, this](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			s_gauntletsActive = false;
			if (!*alive)
				return;
			auto str = GameToolbox::getResponse(response);
			if (!str || *str == "-1")
			{
				loadLevelsFailed();
				return;
			}
			std::vector<GauntletPack> packs;
			for (auto rec : GameToolbox::splitByDelimStringView(*str, '|'))
				if (!rec.empty())
					packs.push_back(parsePack(rec));
			loadLevelsFinished(packs);
		});
}

// loadLevelsFinished (2.209 0x2fbef0): the packs become the pages
void GauntletSelectLayer::loadLevelsFinished(const std::vector<GauntletPack>& packs)
{
	s_gauntlets = packs;
	s_gauntletsLoaded = true;
	_loading->setVisible(false);
	_refreshBtn->setVisible(true);
	_error->setVisible(false);
	setupGauntlets();
}

// loadLevelsFailed (2.209 0x2fc0c0)
void GauntletSelectLayer::loadLevelsFailed()
{
	_loading->setVisible(false);
	_refreshBtn->setVisible(true);
	_error->setVisible(true);
}

// setupGauntlets (2.209 0x2fc260): three 110 x 234 tiles per page (size mult 1.05, tag = id), gauntlet 7 only with its
// UGV. Tile widths are CCSizeZero in the decomp, so tile j of n sits at -56 * (n - 1) + 112 * j from (W/2, H/2 - 11).
void GauntletSelectLayer::setupGauntlets()
{
	if (_scroll)
		_scroll->removeFromParent();
	_scroll = nullptr;
	if (s_gauntlets.empty())
		return;

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sB = OnlineUI::screenBottom();
	const Vec2 rowCentre = {W * 0.5f, H * 0.5f - 11.f};

	// the flags are read and cleared here, as GD does
	const bool unlockPage = s_unlockPageFlag;
	s_unlockPageFlag = false;
	const int lastGauntlet = s_lastGauntlet;

	// the packs that are shown (gauntlet 7 hidden without its UGV), three to a page
	std::vector<const GauntletPack*> shown;
	for (const auto& pack : s_gauntlets)
		if (pack.id != 7 || gauntletSevenUnlocked())
			shown.push_back(&pack);

	std::vector<ax::Layer*> pages;
	std::vector<std::vector<MenuItemSpriteExtra*>> tiles;
	int startPage = 0;
	for (size_t k = 0; k < shown.size(); k++)
	{
		const GauntletPack& pack = *shown[k];
		const size_t pageIndex = k / 3;
		if (pageIndex == pages.size())
		{
			auto page = Layer::create();
			auto menu = GDMenu::create();
			page->addChild(menu);
			pages.push_back(page);
			tiles.push_back({});
		}
		if (unlockPage ? (s_unlockPageID > 0 && pack.id == s_unlockPageID) : (lastGauntlet > 1 && pack.id == lastGauntlet))
			startPage = (int)pageIndex;
		// the decomp keeps the page as the running index: the tile goes to the page layer's menu
		auto node = GauntletNode::create(pack);
		if (!node)
			continue;
		auto container = Node::create();
		container->setContentSize({110.f, 234.f});
		container->addChild(node);
		node->setPosition({55.f, 117.f});
		const int id = pack.id;
		auto item = OnlineUI::item(container, [this, id](Node*) { onPlay(id); });
		item->setScaleMultiplier(1.05f);
		item->setTag(id);
		tiles[pageIndex].push_back(item);
	}

	// place each page's tiles: the menu is the page's first child
	for (size_t p = 0; p < pages.size(); p++)
	{
		auto menu = static_cast<GDMenu*>(pages[p]->getChildren().at(0));
		const auto& row = tiles[p];
		const int count = (int)row.size();
		const float rowStart = -56.f * (float)(count - 1);
		for (int j = 0; j < count; j++)
		{
			menu->addChild(row[j]);
			row[j]->setPosition(OnlineUI::toMenu(menu, rowCentre) + Vec2(rowStart + 112.f * (float)j, 0.f));
		}
	}

	_pageCount = (int)pages.size();
	_scroll = BoomScrollLayer::create(pages, 0, false);
	addChild(_scroll);
	_scroll->setPagesIndicatorPosition(Vec2(W * 0.5f, sB + 15.f));
	_scroll->updateDots(0.f);
	// the arrows show once the pages exist (GD: setVisible(scroll != 0) after setupGauntlets)
	_prevBtn->setVisible(true);
	_nextBtn->setVisible(true);
	if (startPage > 0)
	{
		goToPage(startPage, true);
	}
}

// goToPage (2.209 0x2fcab0): play is blocked for 0.3 s (the tag 1001 action unblocks it)
void GauntletSelectLayer::goToPage(int page, bool instant)
{
	_page = page;
	if (_scroll)
	{
		if (instant)
			_scroll->instantMoveToPage(page);
		else
			_scroll->moveToPage(page);
	}
	_prevBtn->setVisible(_scroll != nullptr);
	_nextBtn->setVisible(_scroll != nullptr);

	_blockPlay = true;
	stopActionByTag(1001);
	auto alive = _alive;
	auto unblock = CallFunc::create([this, alive]() {
		if (*alive)
			_blockPlay = false;
	});
	auto wait = DelayTime::create(0.3f);
	auto seq = Sequence::create(wait, unblock, nullptr);
	seq->setTag(1001);
	runAction(seq);
}

// onPlay (2.209 0x2fcd30): blocked while a page moves or a gauntlet opens; a complete gauntlet with an unclaimed chest
// does nothing (claim not ported); else GameManager +0x45c = the gauntlet and its GauntletLayer replaces the scene.
void GauntletSelectLayer::onPlay(int gauntletID)
{
	if (_blockPlay || _busy)
		return;

	// the gauntlet 8 gate: GameStatsManager::isItemUnlocked(12, 5), with GD's dialog chain (DialogLayer is not ported)
	if (gauntletID == 8 && !GameStatsManager::isItemUnlocked(12, 5))
		return;

	if (const GauntletPack* pack = findPack(gauntletID))
	{
		if (!pack->levels.empty() && GauntletNode::completedMaps(*pack) >= (int)pack->levels.size() && !specialChestUnlocked(gauntletID))
			return;
	}

	_busy = true;
	setLastGauntlet(gauntletID);
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, GauntletLayer::scene(gauntletID)));
}

void GauntletSelectLayer::onPrev()
{
	if (_scroll && _page > 0)
		goToPage(_page - 1, false);
}

void GauntletSelectLayer::onNext()
{
	if (_scroll && _page + 1 < _pageCount)
		goToPage(_page + 1, false);
}

// onRefresh (2.209 0x2fbdc0): the list is fetched again; the pages, arrows and refresh button go away while it loads
void GauntletSelectLayer::onRefresh()
{
	_refreshBtn->setVisible(false);
	if (_scroll)
		_scroll->removeFromParent();
	_scroll = nullptr;
	_prevBtn->setVisible(false);
	_nextBtn->setVisible(false);
	_error->setVisible(false);
	s_gauntlets.clear();
	s_gauntletsLoaded = false;
	requestGauntlets();
}

// onInfo (2.209 0x2fbc80): the gauntlet explanation, an FLAlertLayer 380 wide with an OK button
void GauntletSelectLayer::onInfo()
{
	AlertLayer::create("Gauntlets", kInfoText, "OK", 380.f, [](Node*) {})->show();
}

// onBack (2.209 0x2fcc60): back to the creator; GameManager +0x45c = 1 as GD leaves it
void GauntletSelectLayer::onBack()
{
	if (_busy)
		return;
	setLastGauntlet(1);
	_exiting = true;
	GameToolbox::popSceneWithTransition(0.5f);
}
