#include "GameOptionsLayer.h"
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "GameLevelManager.h"
#include "GJGameLevel.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlayLayer.h"
#include "GameStatsManager.h"
#include "UIPOptionsLayer.h"
#include "Slider.h"
#include "UILayer.h"
#include "OnlineUI.h"
#include <fmt/format.h>
#include "PopupLayer.h"
#include "GameToolbox/getTextureString.h"

#include <cmath>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

GameOptionsLayer* GameOptionsLayer::create(PlayLayer* playLayer)
{
	auto ret = new (std::nothrow) GameOptionsLayer();
	if (ret && ret->init(playLayer))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

GameOptionsLayer* GameOptionsLayer::createForLevel(GJGameLevel* level)
{
	auto ret = new (std::nothrow) GameOptionsLayer();
	ret->_gameLevel = level;
	if (ret->init(nullptr))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GameOptionsLayer::init (:506483) -> GJOptionsLayer::init(2) -> SetupTriggerPopup::init (0, 0, 400, 280, 2)
bool GameOptionsLayer::init(PlayLayer* playLayer)
{
	_playLayer = playLayer;
	_rowSpacing = 40.f;
	_labelScale = 0.4f;

	// FLAlertLayer::init: black at 150, swallowing every touch (force priority -501) and the keys
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 150)))
		return false;
	auto block = PointerEventListener::create();
	block->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	block->onPointerDown = [](PointerEvent*) { return true; };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(block, this);
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		e->stopPropagation();
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onClose();   // SetupTriggerPopup::keyBackClicked -> onClose
	};
	keys->onKeyReleased = [](KeyboardEvent* e) { e->stopPropagation(); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float boxW = 400.f, boxH = 280.f;
	// SetupTriggerPopup::init: the GJ_square02 box (z -2, tag 1)
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({boxW, boxH});
	_mainLayer->addChild(bg, -2);
	bg->setPosition(win.x * 0.5f, win.y * 0.5f);
	bg->setTag(1);

	// GJOptionsLayer::init: its own button menu (z 10, default centre position)
	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	setupOptions();

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	fitItemToScaledSprite(closeBtn);
	closeBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(toMenu({(win.x * 0.5f - boxW * 0.5f) + 3.f, (boxH * 0.5f + win.y * 0.5f) - 3.f}));

	// page arrows 20 in from the screen edges (getScreenLeft / getScreenRight)
	_prevBtn = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { goToPage(_currentPage - 1); });
	_buttonMenu->addChild(_prevBtn);
	_prevBtn->setPosition(toMenu({0.f + 20.f, win.y * 0.5f}));
	_prevBtn->setSizeMult(1.5f);
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { goToPage(_currentPage + 1); });
	_buttonMenu->addChild(_nextBtn);
	_nextBtn->setPosition(toMenu({win.x - 20.f, win.y * 0.5f}));
	_nextBtn->setSizeMult(1.5f);

	goToPage(0);
	return true;
}

// FLAlertLayer::show with +464 set: straight onto the scene at z max(105, highest + 1), no transition
void GameOptionsLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

// SetupTriggerPopup::onClose (:422-434): gone at once
void GameOptionsLayer::onClose()
{
	GameManager::getInstance()->save();
	removeFromParentAndCleanup(true);
}

Vec2 GameOptionsLayer::toMenu(Vec2 layerPos)
{
	return _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(layerPos));
}

GameOptionsLayer::Page& GameOptionsLayer::pageData(int page)
{
	Page& p = _pages[page];
	if (!p.layer)   // GJOptionsLayer::layerForPage: a CCLayer in the main layer
	{
		p.layer = Layer::create();
		_mainLayer->addChild(p.layer);
	}
	return p;
}

// GJOptionsLayer::nextPosition (2.2091 Android 0xa1f900): odd slots at W/2 - 160, even at W/2 + 32, from
// (box height / 2 + H/2 - 60) + yOffset (+0x430) down one row spacing (+0x3f4) per pair
Vec2 GameOptionsLayer::nextPosition(int page)
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const int count = _pages.count(page) ? _pages[page].count : 0;
	Vec2 pos(((count + 1) & 1) ? win.x * 0.5f - 160.f : win.x * 0.5f + 32.f, ((280.f * 0.5f + win.y * 0.5f) - 60.f) + _yOffset);
	if (count + 1 > 2)
		pos.y -= (float)(int)std::floor((float)count * 0.5f) * _rowSpacing;
	return pos;
}

// GJOptionsLayer::addToggleInternal (:499105-499244)
void GameOptionsLayer::addToggle(const char* label, int tag, bool toggled, const char* info)
{
	const int idx = _toggleCount++;
	const float f = std::floor((float)(idx / _perPage));
	const int page = f > 0.f ? (int)f : 0;
	_maxPage = std::max(_maxPage, page);
	const Vec2 pos = nextPosition(page);
	Page& p = pageData(page);

	auto toggler = createToggleButton(label, [this](MenuItemToggler* t) { onToggle(t); }, toggled, _buttonMenu, pos,
									  p.layer, 0.8f, _labelScale, _labelWidth, {8.f, 0.f}, "bigFont.fnt", false);
	toggler->setTag(tag);
	toggler->setSizeMult(1.f);
	p.count++;
	p.objects.push_back(toggler);
	toggler->setVisible(false);
	p.layer->setVisible(false);

	if (info && *info)
	{
		_info[tag] = info;
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.5f);
		auto infoBtn = MenuItemSpriteExtra::create(icon, [this, tag](Node*) { onInfo(tag); });
		fitItemToScaledSprite(infoBtn);
		infoBtn->setSizeMult(2.f);
		infoBtn->setTag(tag);
		_buttonMenu->addChild(infoBtn);
		infoBtn->setPosition(toggler->getPosition() + Vec2(-18.f, 16.f));
		p.objects.push_back(infoBtn);
		infoBtn->setVisible(false);
	}
}

// GameOptionsLayer::setupOptions (2.2091 Android 0xa35d00)
void GameOptionsLayer::setupOptions()
{
	// GameLevelOptionsLayer::setupOptions (:499603-499620): the level's two flags
	if (_gameLevel)
	{
		addToggle("Low Detail Mode", 1, _gameLevel->_lowDetailModeToggled, "");
		addToggle("Disable Shake", 2, _gameLevel->_disableShake, "");
		return;
	}
	auto gm = GameManager::getInstance();
	const Vec2 win = Director::getInstance()->getVisibleSize();
	_perPage = 12;       // +0x3fc
	_yOffset = 32.f;     // +0x430
	_rowSpacing = 37.f;  // +0x3f4
	addToggle("Auto-Retry", 1, gm->getGameVariable("0026"), "");
	addToggle("Auto-Checkpoints", 2, gm->getGameVariable("0027"), "");
	addToggle("Show Progress Bar", 3, gm->_showProgressBar, "");
	addToggle("Show Percentage", 4, gm->getGameVariable("0040"), "");
	addToggle("Show Time", 7, gm->getGameVariable("0145"), "");
	addToggle("Audio Visualizer", 5, gm->getGameVariable("0144"), "");
	addToggle("Show Info Label", 6, gm->getGameVariable("0109"), "");
	addToggle("Disable Checkpoints", 8, gm->getGameVariable("0146"), "");
	addToggle("Show Hitboxes", 9, gm->getGameVariable("0166"), "Shows hitboxes while in practice mode.");
	addToggle("Hitbox On Death", 11, gm->getGameVariable("0179"), "Shows hitboxes upon death in both normal and practice mode.");
	// (editor levels - level type 2 - add "Ignore Damage", gv 0173, tag 10, as a page-0 slot; OpenDash plays none)

	// "Platformer UI" / "Practice UI" (scale 0.7) 80 either side of centre: UIOptionsLayer (not ported) / UIPOptionsLayer
	const Vec2 base = toMenu({win.x * 0.5f, (win.y * 0.5f - 280.f * 0.5f) + 26.f});
	auto platSpr = ButtonSprite::create("Platformer UI");
	platSpr->setScale(0.7f);
	auto platBtn = MenuItemSpriteExtra::create(platSpr, [](Node*) {});
	fitItemToScaledSprite(platBtn);
	_buttonMenu->addChild(platBtn);
	platBtn->setPosition(base + Vec2(-80.f, 0.f));
	auto pracSpr = ButtonSprite::create("Practice UI");
	pracSpr->setScale(0.7f);
	// GameOptionsLayer::onUIPOptions (2.2081 0x2a0410): the practice buttons' layout editor
	auto pracBtn = MenuItemSpriteExtra::create(pracSpr, [](Node*) { UIPOptionsLayer::create()->show(); });
	fitItemToScaledSprite(pracBtn);
	_buttonMenu->addChild(pracBtn);
	pracBtn->setPosition(base + Vec2(80.f, 0.f));

	// Practice Music Sync (onPracticeMusicSync 2.2081 0x2a0270): item (12, 17), greyed with the unlock info while locked;
	// counts as bought (OpenDash has no shop)
	Label* syncLabel = nullptr;
	const bool syncUnlocked = GameStatsManager::practiceMusicSyncUnlocked();
	auto sync = createToggleButton("Practice Music Sync", [this, syncUnlocked](MenuItemToggler*) {
		if (!syncUnlocked) return;
		GameStatsManager::toggleEnableItem(12, 17, !GameStatsManager::isItemEnabled(12, 17));
		if (_playLayer) _playLayer->toggleMusicInPractice();
	}, syncUnlocked && GameStatsManager::isItemEnabled(12, 17), _buttonMenu,
								   nextPosition(0), _mainLayer, 0.8f,
								   _labelScale, _labelWidth, {8.f, 0.f}, "bigFont.fnt", false, &syncLabel);
	if (!syncUnlocked)
	{
		sync->_dontToggle = true;
		const Color32 grey(150, 150, 150, 255);
		sync->activeItem()->getSprite()->setColor(grey);
		syncLabel->setColor(grey);
	}
}

// GJOptionsLayer::goToPage (:498754-498841)
void GameOptionsLayer::goToPage(int page)
{
	int p = page > _maxPage ? 0 : (page < 0 ? _maxPage : page);
	if (p == _currentPage)
		return;
	if (_pages.count(_currentPage))
	{
		for (Node* n : _pages[_currentPage].objects) n->setVisible(false);
		_pages[_currentPage].layer->setVisible(false);
	}
	if (_pages.count(p))
	{
		for (Node* n : _pages[p].objects) n->setVisible(true);
		_pages[p].layer->setVisible(true);
	}
	_currentPage = p;
	_prevBtn->setVisible(p > 0);
	_nextBtn->setVisible(_currentPage < _maxPage);
}

// GJOptionsLayer::onToggle (:494652) -> didToggle, before the toggler flips, as in GD
void GameOptionsLayer::onToggle(MenuItemToggler* sender)
{
	didToggle(sender->getTag());
}

// GameOptionsLayer::didToggle (:496805-496900)
void GameOptionsLayer::didToggle(int tag)
{
	// GameLevelOptionsLayer::didToggle (:497827-497838): 1 flips the level's LDM (+409), 2 its Disable Shake (+410)
	if (_gameLevel)
	{
		if (tag == 1) _gameLevel->_lowDetailModeToggled = !_gameLevel->_lowDetailModeToggled;
		else if (tag == 2) _gameLevel->_disableShake = !_gameLevel->_disableShake;
		GameLevelManager::getInstance()->saveLevelsToDisk();
		return;
	}
	auto gm = GameManager::getInstance();
	switch (tag)
	{
	case 1: gm->toggleGameVariable("0026"); break;
	case 2: gm->toggleGameVariable("0027"); break;
	case 3:
		gm->_showProgressBar = !gm->_showProgressBar;
		if (_playLayer) _playLayer->toggleProgressbar();
		break;
	case 4:
		gm->toggleGameVariable("0040");
		if (_playLayer) _playLayer->toggleProgressbar();
		break;
	case 5:
		// GJBaseGameLayer::toggleAudioVisualizer: no FMOD bus metering here, so the setting is kept but nothing is drawn
		gm->toggleGameVariable("0144");
		break;
	case 6:
		gm->toggleGameVariable("0109");
		if (_playLayer) _playLayer->toggleInfoLabel();
		break;
	case 7:
		gm->toggleGameVariable("0145");
		if (_playLayer) _playLayer->toggleProgressbar();
		break;
	case 8: gm->toggleGameVariable("0146"); break;   // practice: Checkpoint objects (2063) place no checkpoint
	case 9:
		gm->toggleGameVariable("0166");   // PlayLayer::toggleDebugDraw: practice-mode hitboxes
		if (_playLayer) _playLayer->toggleDebugDraw();
		break;
	case 11:
		gm->toggleGameVariable("0179");   // (2.2091 didToggle 0xa1e278) hitboxes after a death
		if (_playLayer) _playLayer->toggleDebugDraw();
		break;
	default: break;
	}
}

// GJOptionsLayer::onInfo (:733-752): an "Info" FLAlertLayer, width 300
void GameOptionsLayer::onInfo(int tag)
{
	auto alert = AlertLayer::create("Info", _info[tag], "OK", 300.f, nullptr);
	alert->show();
}

// ================================ UIPOptionsLayer (see UIPOptionsLayer.h) ================================

UIPOptionsLayer* UIPOptionsLayer::create()
{
	auto ret = new (std::nothrow) UIPOptionsLayer();
	if (ret && ret->init() && ret->initLayer())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool UIPOptionsLayer::initLayer()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	auto gm = GameManager::getInstance();
	// the popup layer's colour (0x33, 0x44, 0x99) at full opacity, no transition (+0x24c)
	setColor(Color32(0x33, 0x44, 0x99, 255));
	setOpacity(255);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2(0.f, 0.f));
	_mainLayer->addChild(menu, 10);
	// ButtonSprite("OK" / "Reset", width 40, goldFont, GJ_button_01 / 05, height 30, scale 0.8) at (W/2 - 40, H - 30) / +80
	auto okSpr = ButtonSprite::create("OK", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
									  GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto ok = MenuItemSpriteExtra::create(okSpr, [this](Node*) { onClose(); });
	menu->addChild(ok);
	ok->setPosition(win.x * 0.5f - 40.f, win.y - 30.f);
	auto resetSpr = ButtonSprite::create("Reset", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
										 GameToolbox::getTextureString("GJ_button_05.png"), 30.f);
	auto reset = MenuItemSpriteExtra::create(resetSpr, [this](Node*) { onReset(); });
	menu->addChild(reset);
	reset->setPosition(ok->getPosition() + Vec2(80.f, 0.f));

	// "Opacity:" - SetupTriggerPopup::createValueControlAdvanced (0x475fd0) style 1, scale 0.8: label, value box, slider
	const Vec2 at(win.x * 0.5f - 0.8f * 70.f, win.y - 70.f - 75.f);
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Opacity:");
	label->setScale(0.8f);
	label->setAnchorPoint({1.f, 0.5f});
	label->setPosition(at);
	_mainLayer->addChild(label);
	if (auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f)))
	{
		box->setContentSize({70.f, 30.f});
		box->setOpacity(100);
		box->setScale(0.8f);
		box->setPosition(at + Vec2(0.8f * 45.f, 0.f));
		_mainLayer->addChild(box, -1);
	}
	_valueLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "");
	_valueLabel->setScale(0.8f * 0.6f);
	_valueLabel->setPosition(at + Vec2(0.8f * 45.f, 0.f));
	_mainLayer->addChild(_valueLabel, 20);
	_slider = Slider::create([this](SliderThumb* t) { valueDidChange(t->getValue()); }, 1.f);
	_slider->setMaxOffset(100.f);
	_slider->_groove->setScaleX(0.5f);
	_slider->setPosition(at + Vec2(0.8f * 145.f, 0.f));
	_mainLayer->addChild(_slider);
	_slider->setValue(gm->_practiceOpacity);

	// the buttons at the practice place / opacity, 10 apart (z 9)
	_preview = Node::create();
	_mainLayer->addChild(_preview, 9);
	_check = Sprite::createWithSpriteFrameName("GJ_checkpointBtn_001.png");
	_remove = Sprite::createWithSpriteFrameName("GJ_removeCheckBtn_001.png");
	for (Sprite* s : {_check, _remove})
	{
		s->setOpacity((uint8_t)(int)(gm->_practiceOpacity * 255.f));
		_preview->addChild(s);
	}
	Vec2 pos(gm->_practicePosX, gm->_practicePosY);
	if (pos.x == 0.f && pos.y == 0.f) pos = Vec2(win.x * 0.5f, 40.f);
	_preview->setPosition(pos);
	OnlineUI::alignItemsHorisontally({_check, _remove}, 10.f, Vec2(0.f, 0.f));
	updateValueLabel();

	auto listener = PointerEventListener::create();
	listener->onPointerHitTest = [](ax::PointerEvent*, const ax::Camera*, ax::Vec3*) -> bool { return true; };
	listener->onPointerDown = [this](PointerEvent* e) { return touchBegan(e); };
	listener->onPointerMove = [this](PointerEvent* e) { touchMoved(e); };
	listener->onPointerUp = [this](PointerEvent* e) { touchEnded(e); };
	listener->onPointerCancel = [this](PointerEvent* e) { touchEnded(e); };
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, _preview);
	return true;
}

void UIPOptionsLayer::show(Transitions)
{
	PopupLayer::show(kNone);
	stopAllActions();
	setOpacity(255);
}

void UIPOptionsLayer::updateValueLabel()
{
	if (_valueLabel) _valueLabel->setString(fmt::format("{:.2f}", GameManager::getInstance()->_practiceOpacity));
}

// UIPOptionsLayer::valueDidChange (0x2a6040), control -29
void UIPOptionsLayer::valueDidChange(float value)
{
	GameManager::getInstance()->_practiceOpacity = value;
	for (Sprite* s : {_check, _remove})
		if (s) s->setOpacity((uint8_t)(int)(value * 255.f));
	updateValueLabel();
}

// ccTouchBegan (0x2a61a0): a touch inside the 140 x 50 box about the buttons starts a drag
bool UIPOptionsLayer::touchBegan(PointerEvent* e)
{
	if (_touchID >= 0) return false;
	const Vec2 p = _mainLayer->convertToNodeSpace(e->getLocation());
	const Vec2 c = _preview->getPosition();
	if (!Rect(c.x - 70.f, c.y - 25.f, 140.f, 50.f).containsPoint(p)) return false;
	_touchID = e->getPointerId();
	_touchStart = p;
	_touchOffset = p - c;
	return true;
}

// ccTouchMoved (0x2a62b0): the buttons follow (a point or less from the start does nothing)
void UIPOptionsLayer::touchMoved(PointerEvent* e)
{
	if (_touchID != (intptr_t)e->getPointerId()) return;
	Vec2 p = _mainLayer->convertToNodeSpace(e->getLocation());
	if (p.distance(_touchStart) <= 1.f) p = _touchStart;
	_preview->setPosition(p - _touchOffset);
}

void UIPOptionsLayer::touchEnded(PointerEvent* e)
{
	if (_touchID == (intptr_t)e->getPointerId()) _touchID = -1;
}

// onClose (0x2a5e40): the place is kept and the running level's buttons move there
void UIPOptionsLayer::onClose()
{
	auto gm = GameManager::getInstance();
	gm->_practicePosX = _preview->getPositionX();
	gm->_practicePosY = _preview->getPositionY();
	if (auto pl = PlayLayer::getInstance(); pl && pl->m_pHudLayer) pl->m_pHudLayer->updateCheckState();
	gm->save();
	close();
}

// onReset (0x2a5f20): (W/2, screen bottom + 40), opacity 1
void UIPOptionsLayer::onReset()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	auto gm = GameManager::getInstance();
	gm->_practicePosX = win.x * 0.5f;
	gm->_practicePosY = 40.f;
	_preview->setPosition(gm->_practicePosX, gm->_practicePosY);
	_slider->setValue(1.f);
	valueDidChange(1.f);
}

#include "SmokeRegistry.h"
// OPENDASH_SMOKE=ui:gameoptions (screenshot check): the pause menu's options popup without a level
OD_SMOKE_UI(gameoptions) { GameOptionsLayer::create(nullptr)->show(); }
