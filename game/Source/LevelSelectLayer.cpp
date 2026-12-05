#include "jukebox/JBHooks.h"
#include "WindowLayout.h"
#include "LevelSelectLayer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "DropDownLayer.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GroundLayer.h"
#include "LevelPage.h"
#include "MenuItemSpriteExtra.h"
#include "MenuLayer.h"
#include "OnlineUI.h"
#include "SongsLayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/scene/Scene.h"

USING_NS_AX;

// getPageCount (gd-ida-decomp.cpp:338272): 22 main levels + The Tower + Coming Soon
static constexpr int kPageCount = 24;

// GroundLayer follows GJGroundLayer: its origin IS the top surface (positionGround(y) = setPosition(0, y), :382580)
static constexpr float kGroundLayerTop = 0.f;

Scene* LevelSelectLayer::scene(int page)
{
	auto scene = Scene::create();
	auto layer = LevelSelectLayer::create(page);
	scene->addChild(layer);
	// (rebuilt at the page it shows then)
	return WindowLayout::rebuildable(scene, [layer] { return LevelSelectLayer::scene(layer->currentPage()); });
}

LevelSelectLayer* LevelSelectLayer::create(int page)
{
	auto ret = new (std::nothrow) LevelSelectLayer();
	if (ret && ret->init(page))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

LevelSelectLayer::~LevelSelectLayer()
{
	if (GameManager::getInstance()->m_levelSelectLayer == this)
		GameManager::getInstance()->m_levelSelectLayer = nullptr;
	// the pages may still point at these until the children go; they never dereference them on teardown
	for (auto l : _extraLevels)
		delete l;
}

// LevelSelectLayer::init (gd-ida-decomp.cpp:339067)
bool LevelSelectLayer::init(int page)
{
	jukebox::TitleOverrideGuard titleGuard;   // Jukebox: the level select builds with the original track titles
	if (!ax::Node::init())
		return false;

	// the Master Emblem unlocks the secret door's spot (UGV "6")
	if (GameStatsManager::isItemUnlocked(12, 4))
		GameStatsManager::setUGV("6", true);
	LevelPage::s_didClick = false;
	GameManager::getInstance()->m_levelSelectLayer = this;   // GD LevelSelectLayer::init sets GameManager m_levelSelectLayer
	_masterDetectiveUnlocked = GameStatsManager::isAchievementEarned("geometry.ach.secret04");

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();

	// GJ_gradientBG: anchor (0,0), (W+10)/w x (H+10)/h at (-5,-5), z -2, colour (40,125,255)
	_backgroundSprite = Sprite::create("GJ_gradientBG.png");
	_backgroundSprite->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(_backgroundSprite, -2);
	_backgroundSprite->setScaleX((win.x + 10.f) / _backgroundSprite->getContentSize().width);
	_backgroundSprite->setScaleY((win.y + 10.f) / _backgroundSprite->getContentSize().height);
	_backgroundSprite->setPosition(-5.f, -5.f);
	_backgroundSprite->setColor(Color32(40, 125, 255, 255));

	// GJGroundLayer (GameManager +708 ground, line 1) at z 0, its top at min(H/2 - 110, 128)
	_groundLayer = GroundLayer::create(1);
	addChild(_groundLayer, 0);
	const float groundY = std::min(win.y * 0.5f - 110.f, 128.f);
	_groundLayer->setPositionY(groundY - kGroundLayerTop);

	auto topBar = Sprite::createWithSpriteFrameName("GJ_topBar_001.png");
	topBar->setAnchorPoint(Vec2(0.5f, 1.f));
	topBar->setPosition(win.x * 0.5f, sT + 1.f);
	addChild(topBar, 1);

	auto leftArt = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	leftArt->setAnchorPoint(Vec2(0.f, 0.f));
	leftArt->setPosition(sL - 1.f, sB - 1.f);
	addChild(leftArt, 1);
	auto rightArt = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	rightArt->setAnchorPoint(Vec2(1.f, 0.f));
	rightArt->setPosition(sR + 1.f, sB - 1.f);
	rightArt->setFlippedX(true);
	addChild(rightArt, 1);

	// main levels 1..22, The Tower (id -2) and Coming Soon (id -1), shown by three re-used LevelPages
	std::vector<GJGameLevel*> levels;
	for (int i = 1; i < 23; i++)
		levels.push_back(GameLevelManager::getInstance()->getMainLevel(i, true));
	std::vector<Layer*> pages;
	for (int i = 0; i < 3; i++)
		pages.push_back(LevelPage::create(nullptr));
	for (int id : {-2, -1})
	{
		auto l = GJGameLevel::create();
		l->_levelID = id;
		l->_levelName = "";
		_extraLevels.push_back(l);
		levels.push_back(l);
	}

	_scrollLayer = BoomScrollLayer::create(pages, 0, true, levels, this);
	addChild(_scrollLayer);
	_scrollLayer->setPagesIndicatorPosition(Vec2(win.x * 0.5f, sB + 15.f));
	_width = win.x;
	_scrollLayer->_extendedLayer->_delegate = this;

	if (page)
	{
		if (page == kPageCount - 1)
			_scrollLayer->instantMoveToPage(page - 1);
		_scrollLayer->instantMoveToPage(page);
	}
	else
		scrollLayerMoved(Vec2(0.f, 0.f));

	// "Download the soundtrack" (bigFont 0.5, size mult 1.1) at (W/2, bottom + 35)
	auto dlLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Download the soundtrack");
	dlLabel->setScale(0.5f);
	auto dlItem = OnlineUI::item(dlLabel, [this](Node*) { onDownload(); });
	dlItem->setSizeMult(1.1f);
	auto dlMenu = GDMenu::create();
	dlMenu->addChild(dlItem);
	addChild(dlMenu);
	dlMenu->setPosition(win.x * 0.5f, sB + 35.f);

	// prev / next arrows (navArrowBtn_001, size mult 2) 25 in from the sides, z 5
	auto arrows = GDMenu::create();
	addChild(arrows, 5);
	auto leftSpr = Sprite::createWithSpriteFrameName("navArrowBtn_001.png");
	leftSpr->setFlippedX(true);
	auto prevItem = OnlineUI::item(leftSpr, [this](Node*) { onPrev(); });
	arrows->addChild(prevItem);
	prevItem->setSizeMult(2.f);
	prevItem->setPosition(OnlineUI::toMenu(arrows, Vec2(sL + 25.f, win.y * 0.5f)));
	auto nextItem = OnlineUI::item("navArrowBtn_001.png", [this](Node*) { onNext(); });
	arrows->addChild(nextItem);
	nextItem->setSizeMult(2.f);
	nextItem->setPosition(OnlineUI::toMenu(arrows, Vec2(sR - 25.f, win.y * 0.5f)));

	// back (GJ_arrow_01_001, size mult 1.6) at (left + 25, top - 22), z 1
	auto backItem = OnlineUI::item("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	backItem->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backItem);
	addChild(backMenu, 1);
	backMenu->setPosition(sL + 25.f, sT - 22.f);

	// info (GJ_infoIcon_001, size mult 2) at (right - 20, top - 20)
	auto infoMenu = GDMenu::create();
	addChild(infoMenu);
	auto infoItem = OnlineUI::item("GJ_infoIcon_001.png", [this](Node*) { onInfo(); });
	infoItem->setSizeMult(2.f);
	infoMenu->addChild(infoItem);
	infoMenu->setPosition(sR - 20.f, sT - 20.f);

	// the scroll layer sees every press first (touch priority -138) and hands it on to these menus
	_scrollLayer->setTouchRoot(this, 1000);

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) { keyDown(e->getKeyCode()); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);
	return true;
}

// LevelSelectLayer::onDownload (:337454): SongsLayer at z 100, shown
void LevelSelectLayer::onDownload()
{
	SongsLayer::create()->showLayer(true, false);
}

// LevelSelectLayer::onNext / onPrev (:337479-337517)
void LevelSelectLayer::onNext()
{
	_scrollLayer->quickUpdate();
	_scrollLayer->moveToPage(_scrollLayer->_page + 1);
}

void LevelSelectLayer::onPrev()
{
	_scrollLayer->quickUpdate();
	_scrollLayer->moveToPage(_scrollLayer->_page - 1);
}

// LevelSelectLayer::onBack (:337519-337547): keyboard off, MenuLayer in a 0.5 s fade
void LevelSelectLayer::onBack()
{
	if (_leaving)
		return;
	_leaving = true;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, MenuLayer::scene()));
}

// LevelSelectLayer::onInfo (:340755): the current page's LevelPage::onInfo
void LevelSelectLayer::onInfo()
{
	if (auto p = dynamic_cast<LevelPage*>(_scrollLayer->getPage(_scrollLayer->_page)))
		p->onInfo(nullptr);
}

// LevelSelectLayer::onPlay (:338544-338570)
void LevelSelectLayer::onPlay()
{
	if (LevelPage::s_didClick)
		return;
	if (auto p = dynamic_cast<LevelPage*>(_scrollLayer->getPage(_scrollLayer->_page)))
		p->onPlay(nullptr);
}

// LevelSelectLayer::keyDown (:338572): Right / Left / Space-Enter (or the controller's); Escape -> onBack
void LevelSelectLayer::keyDown(KeyboardEvent::KeyCode key)
{
	if (OnlineUI::isPopupOpen())
		return;
	if (auto scene = Director::getInstance()->getRunningScene())
		for (auto c : scene->getChildren())
			if (dynamic_cast<DropDownLayer*>(c))
				return;
	using K = KeyboardEvent::KeyCode;
	switch (key)
	{
	case K::KEY_RIGHT_ARROW: onNext(); break;
	case K::KEY_LEFT_ARROW: onPrev(); break;
	case K::KEY_SPACE:
	case K::KEY_ENTER:
	case K::KEY_KP_ENTER: onPlay(); break;
	case K::KEY_ESCAPE: onBack(); break;
	default: break;
	}
}

// LevelSelectLayer::colorForPage (gd-ida-decomp.cpp:338333): page 0 = colour 5, 1..8 = 7, 8, 9, 10, 11, 1, 3, 4,
// multiples of 22 (The Tower) = (37,44,52), others repeat every 9 pages
Color32 LevelSelectLayer::colorForPage(int page)
{
	if (!page)
		return GameToolbox::colorForIdx(5);
	if (page % 22 == 0)
		return Color32(37, 44, 52, 255);
	switch (page)
	{
	case 1: return GameToolbox::colorForIdx(7);
	case 2: return GameToolbox::colorForIdx(8);
	case 3: return GameToolbox::colorForIdx(9);
	case 4: return GameToolbox::colorForIdx(10);
	case 5: return GameToolbox::colorForIdx(11);
	case 6: return GameToolbox::colorForIdx(1);
	case 7: return GameToolbox::colorForIdx(3);
	case 8: return GameToolbox::colorForIdx(4);
	default: return colorForPage(page % 9);
	}
}

// LevelSelectLayer::getColorValue (:338415): t = clamp(progress / (2/3) - 0.2, 0, 1); m = 0 (t <= 0.2), 1 (t >= 0.8),
// else (t - 0.2) / 0.6 (double); channel = (int)(c1 * (1 - m) + c2 * m) in float
Color32 LevelSelectLayer::getColorValue(int page1, int page2, float progress)
{
	float v6 = progress / 0.6666667f - 0.2f;
	v6 = std::min(v6, 1.f);
	if (v6 <= 0.f)
		v6 = 0.f;
	const Color32 a = colorForPage(page1);
	const Color32 b = colorForPage(page2);
	const double d = (double)v6;
	double mv;
	if (d <= 0.2)
		mv = 0.0;
	else if (d >= 0.8)
		mv = 1.0;
	else
		mv = (d - 0.2) / 0.6;
	const float m = (float)mv;
	const float inv = 1.f - m;
	auto ch = [&](uint8_t c1, uint8_t c2) { return (uint8_t)(int)((float)c1 * inv + (float)c2 * m); };
	return Color32(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), 255);
}

int LevelSelectLayer::currentPage() const
{
	const int p = _scrollLayer ? _scrollLayer->_page % kPageCount : 0;
	return p < 0 ? p + kPageCount : p;
}

// LevelSelectLayer::scrollLayerMoved (:338460): page = -x / W (wrapped by 24), m_scrolls = floor(page); background =
// blend of this page and the next, ground x0.8 (01) / x0.9 (02), truncated
void LevelSelectLayer::scrollLayerMoved(Vec2 position)
{
	float v3 = -position.x / _width;
	while (v3 < 0.f)
		v3 += (float)kPageCount;
	const float v6 = std::floor(v3);
	_scrolls = (int)v6;
	const float frac = v3 - (float)(int)v6;
	const int v8 = (int)v6 % kPageCount;
	int v9 = v8 + 1;
	if (v9 == kPageCount)
		v9 = 0;
	const Color32 c = getColorValue(v8, v9, frac);
	_backgroundSprite->setColor(c);
	_backgroundSprite->setOpacity(255);

	const Color32 g1((uint8_t)(int)((float)c.r * 0.8f), (uint8_t)(int)((float)c.g * 0.8f), (uint8_t)(int)((float)c.b * 0.8f), 255);
	const Color32 g2((uint8_t)(int)((float)c.r * 0.9f), (uint8_t)(int)((float)c.g * 0.9f), (uint8_t)(int)((float)c.b * 0.9f), 255);
	// GJGroundLayer::updateGround01Color / updateGround02Color (:381902)
	for (auto s : _groundLayer->m_groundTiles)
		s->setColor(g1);
	for (auto s : _groundLayer->m_grassTiles)
		s->setColor(g2);
}

// LevelSelectLayer::updatePageWithObject (:340608): the first Coming Soon page after more than 60 scrolls without
// secret04 gets the secret coin
void LevelSelectLayer::updatePageWithObject(Node* page, GJGameLevel* object)
{
	auto levelPage = dynamic_cast<LevelPage*>(page);
	if (!levelPage || !object)
		return;
	levelPage->updateDynamicPage(object);
	if (!_masterDetectiveUnlocked)
	{
		const float v7 = (float)_scrolls;
		if (v7 > (float)kPageCount * 2.5f && object->_levelID == -1)
		{
			_masterDetectiveUnlocked = true;
			levelPage->addSecretCoin();
		}
	}
}
