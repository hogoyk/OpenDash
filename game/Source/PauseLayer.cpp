#include "PauseLayer.h"
#include "AlertLayer.h"
#include "ChallengesPage.h"
#include "DeathMarkerSettingsPopup.h"
#include "DeathTrackerPopup.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GJKeybindManager.h"
#include "GameManager.h"
#include "GameObject.h"
#include "GameSettingsLayer.h"
#include "GameStatsManager.h"
#include "InfoLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlatformerControlsPopup.h"
#include "PlayLayer.h"
#include "Slider.h"
#include "StartPosBrowser.h"
#include "UIPOptionsLayer.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <fmt/printf.h>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

static constexpr Color32 kBlack{0, 0, 0, 255};
static constexpr Color32 kNormalBarColor{0, 255, 0, 255};     // PC 2.2091 DAT_140704508
static constexpr Color32 kPracticeBarColor{0, 255, 255, 255};
static constexpr int kToggleUITag = 0x3035;                   // the hide / show actions (stopActionByTag)

// TimeSpeedControl (PC 2.2091 create 0x66d6e0, init 0x66d790): the editor level's time panel the pause menu's slot 8 opens - a
// GJ_square01 panel, "Time", the vertical slider (0.1x .. 2.0x), the value and the music toggle (gv 0183: the song keeps
// its speed)
class TimeSpeedControl : public Node
{
public:
	static TimeSpeedControl* create(PlayLayer* layer)
	{
		auto* r = new (std::nothrow) TimeSpeedControl();
		if (r && r->init(layer))
		{
			r->autorelease();
			return r;
		}
		AX_SAFE_DELETE(r);
		return nullptr;
	}

private:
	bool init(PlayLayer* layer)
	{
		if (!Node::init()) return false;
		_layer = layer;
		auto square = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
		square->setContentSize({36.f, 148.f});
		addChild(square);
		square->setPosition(0.f, -14.f);
		auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Time");
		title->setScale(0.35f);
		addChild(title, 1);
		title->setPosition(0.f, 47.f);
		_slider = Slider::create([this](SliderThumb* t) { sliderChanged(t); }, 0.5f);
		_slider->setRotated(true);
		_slider->setBarVisibility(true);
		auto* thumb = _slider->getThumb();
		thumb->_stickyValue = 0.473684f;   // (1 - 0.1) / 1.9: sticks to 1.0x
		thumb->_stickyRange = 0.03f;
		_slider->setMaxOffset(140.f);
		_slider->_groove->setScaleX(_slider->_groove->getScaleX() * 0.7f);
		addChild(_slider, 1);
		_slider->setValue(std::clamp((layer->_editorTimeSpeed - 0.1f) / 1.9f, 0.f, 1.f));
		_value = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "1.0x");
		_value->setScale(0.3f);
		addChild(_value, 1);
		_value->setPosition(0.f, -48.f);
		_value->setString(fmt::format("{:.1f}x", layer->_editorTimeSpeed));
		auto menu = GDMenu::create();
		menu->setPosition(0.f, 0.f);
		addChild(menu, 1);
		const bool keepMusic = GameManager::getInstance()->getGameVariable("0183");
		auto onSpr = Sprite::createWithSpriteFrameName("GJ_musicOnBtn_001.png");
		auto offSpr = Sprite::createWithSpriteFrameName("GJ_musicOffBtn_001.png");
		onSpr->setScale(0.45f);
		offSpr->setScale(0.45f);
		auto toggle = MenuItemToggler::create(offSpr, onSpr, [this](MenuItemToggler*) { musicToggled(); });
		toggle->toggle(!keepMusic);
		menu->addChild(toggle);
		toggle->setPosition(0.f, _value->getPosition().y - 20.f);
		return true;
	}

	// 0x66dc50: 0.1 steps; the music follows unless gv 0183; a speed other than 1 marks the attempt (+0x39fa)
	void sliderChanged(SliderThumb* t)
	{
		const float v = std::round((t->getValue() * 1.9f + 0.1f) * 10.f) / 10.f;
		_layer->setEditorSpeeds(v, GameManager::getInstance()->getGameVariable("0183") ? 1.f : v);
		if (v != 1.f) _layer->_speedChanged = true;
		_value->setString(fmt::format("{:.1f}x", v));
	}

	// 0x66ddd0
	void musicToggled()
	{
		auto* gm = GameManager::getInstance();
		gm->toggleGameVariable("0183");
		_layer->setEditorSpeeds(_layer->_editorTimeSpeed, gm->getGameVariable("0183") ? 1.f : _layer->_editorTimeSpeed);
	}

	PlayLayer* _layer = nullptr;   // +0x140
	Slider* _slider = nullptr;     // +0x148
	Label* _value = nullptr;       // +0x150
};

PauseLayer* PauseLayer::create(bool unfocused)
{
	auto ret = new (std::nothrow) PauseLayer();
	if (ret && ret->init(unfocused))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

PauseLayer::~PauseLayer()
{
	// ~PauseLayer: GameManager +0x3d8 (the volume delegate customSetup set) is cleared
	auto gm = GameManager::getInstance();
	if (gm->_volumeDelegate == this) gm->_volumeDelegate = nullptr;
}

// PauseLayer::init(bool) -> CCBlockLayer::init: a CCLayerColor (0,0,0,125) that takes every touch at force priority (-500,
// swallowing) plus the keypad / keyboard, then customSetup.
bool PauseLayer::init(bool unfocused)
{
	_unfocused = unfocused;
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 125)))
		return false;

	// the block: everything under the layer is untouchable; its own menus sit above it
	auto block = PointerEventListener::create();
	block->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	block->onPointerDown = [](PointerEvent*) { return true; };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(block, this);

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) { keyDown(e->getKeyCode()); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

	customSetup();
	return true;
}

// PauseLayer::customSetup (PC 2.2091 0x4d68e0, Android 0x7d8098)
void PauseLayer::customSetup()
{
	auto pl = PlayLayer::getInstance();
	auto gm = GameManager::getInstance();
	GJGameLevel* level = pl->getLevel();
	const bool editorLevel = pl->isEditorLevel();   // level +0x4c4 == 2
	const bool platformer = pl->isPlatformer();

	setColor(kBlack);
	setOpacity(75);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;
	_content = Layer::create();
	addChild(_content);

	// screen edges (CCDirector::getScreenLeft/Right/Top/Bottom) = the window
	const float boxW = (win.x - 20.f) - 0.f;
	const float boxH = (win.y - 20.f) - 0.f;
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square04_001.png"), Rect(0.f, 0.f, 80.f, 80.f));
	box->setContentSize({boxW, boxH});
	_content->addChild(box, -1);
	box->setPosition(cx, cy);
	box->setColor(kBlack);
	box->setOpacity(175);   // after setColor: setColor(Color32) overwrites the opacity

	const float halfH = boxH * 0.5f;
	auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), level->_levelName);
	name->setPosition(cx, (cy + halfH) - 20.f);
	_content->addChild(name);
	name->setVisible(true);

	// the progress: tracksPercent = !platformer || the level has a Progress (3663) trigger
	const bool tracks = pl->tracksPercent();
	if (tracks)
	{
		if (platformer || !gm->getGameVariable("0249"))   // 0249 "Legacy Progress Bars"
			setupSessionProgressBar();
		else
			setupLegacyProgressBars();
	}
	if (platformer)
		setupPlatformerLabels(tracks);

	auto menu = GDMenu::create();
	_content->addChild(menu);

	// the editor button (an editor level, or GameManager +0x428 m_secretNumber > 0 - OpenDash's GameManager has no
	// secret number): GJ_editBtn_001 scaled to the menu button's width, created after the menu button's sprite
	auto menuSpr = Sprite::createWithSpriteFrameName("GJ_menuBtn_001.png");
	if (editorLevel)
	{
		auto editSpr = Sprite::createWithSpriteFrameName("GJ_editBtn_001.png");
		editSpr->setScale(menuSpr->getContentSize().width / editSpr->getContentSize().width);
		menu->addChild(MenuItemSpriteExtra::create(editSpr, [this](Node* sender) { onTryEdit(sender); }));
	}
	if (platformer)
		menu->addChild(MenuItemSpriteExtra::create("GJ_replayFullBtn_001.png", [this](Node*) { onRestartFull(); }));
	MenuItemSpriteExtra* modeBtn;
	if (!pl->_isPracticeMode)
		modeBtn = MenuItemSpriteExtra::create("GJ_practiceBtn_001.png", [this](Node*) { onPracticeMode(); });
	else
		modeBtn = MenuItemSpriteExtra::create("GJ_normalBtn_001.png", [this](Node*) { onNormalMode(); });
	menu->addChild(modeBtn);
	auto playBtn = MenuItemSpriteExtra::create("GJ_playBtn2_001.png", [this](Node*) { onResume(); });
	menu->addChild(playBtn);
	auto quitBtn = MenuItemSpriteExtra::create(menuSpr, [this](Node*) { tryQuit(); });
	menu->addChild(quitBtn);
	menu->addChild(MenuItemSpriteExtra::create("GJ_replayBtn_001.png", [this](Node*) { onRestart(); }));
	menu->alignItemsHorizontallyWithPadding(editorLevel ? 10.f : 15.f);
	menu->setPosition(menu->getPositionX(), cy - 30.f);

	// the "try practice mode" hint until practice mode has been used once (GameManager +0x3c2)
	if (!gm->_openedPracticeMode && !editorLevel && !platformer)
	{
		auto hint = Sprite::createWithSpriteFrameName("GJ_practiceTxt_001.png");
		_content->addChild(hint);
		hint->setPosition(cx - 190.f, cy - 12.f);
	}

	// the side buttons: ten slots, tagged with the slot, in a right column (slots 0, 1, 8, 9) from the box's top-right
	// corner and a left column (2..7) from its top-left, 34 apart
	const float halfW = boxW * 0.5f;
	Vec2 right((cx + halfW) - 26.f - 0.f, (cy + halfH) - 26.f - 0.f);
	Vec2 left((cx - halfW) + 26.f + 0.f, right.y);
	const int levelType = level->_levelType;
	for (int slot = 0; slot < 10; slot++)
	{
		std::string frame;
		bool leftColumn = false;
		switch (slot)
		{
		case 0: frame = "sideBtn_options_001.png"; break;
		case 1: frame = "sideBtn_hide_001.png"; break;
		case 2:
			if (platformer) continue;
			frame = "sideBtn_death_001.png";
			leftColumn = true;
			break;
		case 3:
			frame = "sideBtn_marker_001.png";
			leftColumn = true;
			break;
		case 4:   // the level's comments: not for editor (2) or main (1) levels
			if (editorLevel || levelType == 1) continue;
			frame = "sideBtn_chat_001.png";
			leftColumn = true;
			break;
		case 5:
			if (editorLevel) continue;
			frame = "sideBtn_quests_001.png";
			leftColumn = true;
			break;
		case 6:   // Ignore Damage (gv 0173), editor levels
			if (!editorLevel) continue;
			frame = gm->getGameVariable("0173") ? "sideBtn_damageOff_001.png" : "sideBtn_damageOn_001.png";
			leftColumn = true;
			break;
		case 7:
			if (!platformer) continue;
			frame = "sideBtn_platUI_001.png";
			leftColumn = true;
			break;
		case 8:   // time speed, editor levels
			if (!editorLevel) continue;
			frame = "sideBtn_time_001.png";
			break;
		case 9:   // the practice UI editor, in practice mode
			if (!pl->_isPracticeMode) continue;
			frame = "sideBtn_practiceUI_001.png";
			break;
		}
		auto spr = Sprite::createWithSpriteFrameName(frame);
		auto btn = MenuItemSpriteExtra::create(spr, nullptr);
		btn->setCallback([this, btn](Node*) { onSideButtonPressed(btn); });
		btn->setTag(slot);
		menu->addChild(btn);
		Vec2& at = leftColumn ? left : right;
		btn->setPosition(menu->convertToNodeSpace(_content->convertToWorldSpace(at)));
		at.y += -34.f;
		if (slot == 5)
		{
			_questsSprite = spr;
			checkQuestsStatus();
		}
	}

	// the hide-UI toggle: hideBtn_001 (invisible until the UI is hidden) in a menu on the PauseLayer itself, z 100, at the
	// top-right screen corner. It is not in the content layer, so it stays when the content slides away.
	auto hideSpr = Sprite::createWithSpriteFrameName("hideBtn_001.png");
	hideSpr->setOpacity(0);
	auto hideBtn = MenuItemSpriteExtra::create(hideSpr, [this](Node*) { onToggleUI(); });
	_hideMenu = GDMenu::createWithItems({hideBtn});
	addChild(_hideMenu, 100);
	_hideMenu->setPosition((win.x - 17.f) - 0.f, win.y - 15.f);
	_hideMenu->setVisible(false);

	// music / SFX sliders (scale 0.7) 100 either side of the centre, 90 below it, with the song / SFX icons (1.2) 90 left
	const Vec2 sliderCenter(cx, cy - 90.f);
	_musicSlider = Slider::create([this](SliderThumb* t) { musicSliderChanged(t); }, 0.7f);
	_musicSlider->setBarVisibility(true);
	_content->addChild(_musicSlider);
	_musicSlider->setPosition(sliderCenter + Vec2(-100.f, 0.f));
	_musicSlider->setValue(gm->_bgVolume);
	_sfxSlider = Slider::create([this](SliderThumb* t) { sfxSliderChanged(t); }, 0.7f);
	_sfxSlider->setBarVisibility(true);
	_content->addChild(_sfxSlider);
	_sfxSlider->setPosition(sliderCenter + Vec2(100.f, 0.f));
	_sfxSlider->setValue(gm->_sfxVolume);
	gm->_volumeDelegate = this;   // GameManager +0x3d8

	auto songIcon = Sprite::createWithSpriteFrameName("gj_songIcon_001.png");
	songIcon->setScale(1.2f);
	_content->addChild(songIcon);
	songIcon->setPosition(_musicSlider->getPosition() + Vec2(-90.f, 0.f));
	auto sfxIcon = Sprite::createWithSpriteFrameName("GJ_sfxIcon_001.png");
	sfxIcon->setScale(1.2f);
	_content->addChild(sfxIcon);
	sfxIcon->setPosition(_sfxSlider->getPosition() + Vec2(-90.f, 0.f));

	// the coin row (not in practice, not for editor levels): secret coins (main levels, gjCoinUI_01) or user coins
	// (gjCoinUI_02, bronze until verified): collected ones lit, the ones picked up THIS run "on", the rest dimmed
	const int coins = level->_coins;
	if (coins > 0 && !pl->_isPracticeMode && !editorLevel)
	{
		const bool official = levelType == 1;
		const bool verified = level->_verifiedCoins;
		const Vec2 rowPos(cx, (cy - halfH) + 23.f);
		Vector<Node*> row;
		for (int i = 1; i <= coins; i++)
		{
			const bool picked = pl->hasItem(i);   // GJBaseGameLayer +0x3310 (the "%i" key)
			const std::string key = level->getCoinKey(i);
			bool has;
			if (official) has = GameStatsManager::hasSecretCoin(key);
			else if (verified) has = GameStatsManager::hasUserCoin(key);
			else has = GameStatsManager::hasPendingUserCoin(key);
			const char* frame01 = has ? "gjCoinUI_01_collected_001.png" : (picked ? "gjCoinUI_01_on_001.png" : "gjCoinUI_01_off_001.png");
			const char* frame02 = has ? "gjCoinUI_02_collected_001.png" : (picked ? "gjCoinUI_02_on_001.png" : "gjCoinUI_02_off_001.png");
			auto coin = Sprite::createWithSpriteFrameName(official ? frame01 : frame02);
			coin->setScale(1.1f);
			_content->addChild(coin, 8);
			row.pushBack(coin);
			const bool bronze = !official && !verified;
			if (bronze) coin->setColor(Color32(255, 175, 75, 255));
			if (!picked)
			{
				float f = has ? 0.5f : 0.75f;
				int opacity = has ? 125 : 191;
				if (bronze)
				{
					f *= 0.5f;
					if (has) opacity = 150;
				}
				const Color32 c = coin->getColor();
				coin->setColor(Color32((uint8_t)(int)((float)c.r * f), (uint8_t)(int)((float)c.g * f),
									   (uint8_t)(int)((float)c.b * f), 255));
				coin->setOpacity(opacity);
			}
		}
		GameToolbox::alignItemsHorizontally(row, 20.f, rowPos);
	}

	// the start-pos selector: "StartPos:" + the name between two arrows + the browser button (and the create button for
	// editor levels), 17 above the box's bottom, when the level has start positions for the current mode
	_startPosObjects = pl->getStartPosObjectsForCurrentMode();
	if (!_startPosObjects.empty() || editorLevel)
	{
		const Vec2 p(cx, (cy - halfH) + 17.f);
		_startPosIndex = 0;
		if (pl->_activeStartPos)
		{
			auto it = std::find(_startPosObjects.begin(), _startPosObjects.end(), pl->_activeStartPos);
			_startPosIndex = it == _startPosObjects.end() ? 0 : (int)(it - _startPosObjects.begin()) + 1;   // indexOfObject + 1
		}
		auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "StartPos:");
		title->setScale(0.5f);
		_content->addChild(title);
		title->setPosition(p.x - 130.f, p.y + 1.f);
		_startPosLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "StartPos");
		_content->addChild(_startPosLabel);
		_startPosLabel->setPosition(p);

		for (int dir : {-1, 1})
		{
			auto arrow = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
			if (dir == 1) arrow->setFlippedX(true);
			arrow->setScale(0.55f);
			auto btn = MenuItemSpriteExtra::create(arrow, [this, dir](Node*) { onChangeStartpos(dir); });
			menu->addChild(btn);
			btn->setPosition(menu->convertToNodeSpace(_content->convertToWorldSpace(p + Vec2(75.f * dir, 0.f))));
			btn->setSizeMult(1.4f);   // +0x174 = 1.4 (the Android build has 1.6)
			btn->setTag(dir);
		}
		const Vec2 browserPos = p + Vec2(110.f, 0.f);
		auto browserSpr = Sprite::createWithSpriteFrameName("GJ_menuBtn_001.png");
		browserSpr->setScale(0.385f);
		auto browserBtn = MenuItemSpriteExtra::create(browserSpr, [this](Node*) { onShowStartposBrowser(); });
		menu->addChild(browserBtn);
		browserBtn->setPosition(menu->convertToNodeSpace(_content->convertToWorldSpace(browserPos)));
		if (editorLevel)
		{
			auto plusSpr = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
			plusSpr->setScale(0.495f);
			auto plusBtn = MenuItemSpriteExtra::create(plusSpr, [this](Node*) { onCreateStartpos(); });
			menu->addChild(plusBtn);
			plusBtn->setPosition(menu->convertToNodeSpace(_content->convertToWorldSpace(browserPos + Vec2(30.f, 0.f))));
		}
		onChangeStartpos(0);
		_startPosChanged = false;
	}
	// (controller glyphs under the play / menu / mode buttons when a controller is connected: no controller support)
	(void)playBtn;
	(void)quitBtn;
}

// PauseLayer::setupSessionProgressBar (PC 0x4d9d60, Android 0x7d5afc): one bar holding the best (dark grey) and this run's
// percentage (green, cyan in practice), the run's "%i%%" on it, the mode above it and "Best: %i%%" over that
void PauseLayer::setupSessionProgressBar()
{
	auto pl = PlayLayer::getInstance();
	GJGameLevel* level = pl->getLevel();
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const bool practice = pl->_isPracticeMode;
	const int best = practice ? (int)level->_practicePercent : level->getNormalPercent();
	const int current = (int)std::floor(pl->getCurrentPercent());
	const bool platformer = pl->isPlatformer();
	const bool points = platformer && pl->_hasPoints;
	const float offset = platformer ? (points ? 28.f : 17.f) : 0.f;

	auto bar = GameToolbox::createProgressBar(1.f, best, Color32(40, 40, 40, 255));
	_content->addChild(bar, 3);
	bar->setPosition(win.x * 0.5f, (win.y * 0.5f + 55.f) - offset);
	GameToolbox::addProgressBarFill(bar, current, practice ? kPracticeBarColor : kNormalBarColor, 2);

	auto pct = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::sprintf("%i%%", current));
	_content->addChild(pct, 4);
	pct->setPosition(bar->getPosition() + Vec2(0.f, 1.f));
	pct->setScale(0.5f);

	const Vec2 above = bar->getPosition() + Vec2(0.f, 21.f);
	if (!platformer)
	{
		auto mode = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), practice ? "Practice Mode" : "Normal Mode");
		_content->addChild(mode, 4);
		mode->setPosition(above);
		mode->setScale(0.5f);
	}
	if (best > 0)
	{
		auto b = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::sprintf("Best: %i%%", best));
		_content->addChild(b, 4);
		b->setScale(0.48f);
		b->setPosition(above + Vec2(0.f, platformer ? 0.f : 18.f));
	}
}

// PauseLayer::setupLegacyProgressBars (PC 0x4da1e0, Android 0x7d5edc; gv 0249 "Legacy Progress Bars"): the pre-2.209
// pair - normal (green) at 80 above the centre and practice (cyan) 50 under it, each with its "%i%%" and title
void PauseLayer::setupLegacyProgressBars()
{
	auto pl = PlayLayer::getInstance();
	GJGameLevel* level = pl->getLevel();
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const int normal = level->getNormalPercent();
	const int practice = (int)level->_practicePercent;

	auto normalBar = GameToolbox::createProgressBar(1.f, normal, kNormalBarColor);
	_content->addChild(normalBar, 3);
	normalBar->setPosition(win.x * 0.5f, (win.y * 0.5f + 80.f) + 0.f);
	auto practiceBar = GameToolbox::createProgressBar(1.f, practice, kPracticeBarColor);
	_content->addChild(practiceBar, 3);
	practiceBar->setPosition(normalBar->getPosition() + Vec2(0.f, -50.f));

	auto addLabel = [this](const std::string& text, Vec2 pos) {
		auto l = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
		_content->addChild(l, 4);
		l->setPosition(pos);
		l->setScale(0.5f);
	};
	addLabel(fmt::sprintf("%i%%", normal), normalBar->getPosition());
	addLabel(fmt::sprintf("%i%%", practice), practiceBar->getPosition());
	addLabel("Normal Mode", normalBar->getPosition() + Vec2(0.f, 20.f));
	addLabel("Practice Mode", practiceBar->getPosition() + Vec2(0.f, 20.f));
}

// PauseLayer::setupPlatformerLabels (PC 0x4da5d0, Android 0x7d7b54): the play time and, once the level touched its points,
// "Points: " under it; higher and smaller when the progress bar is shown too
void PauseLayer::setupPlatformerLabels(bool tracksPercent)
{
	auto pl = PlayLayer::getInstance();
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const bool points = pl->_hasPoints;   // +0x868
	float y = 85.f, dy = 35.f, scale = 0.8f;
	if (tracksPercent)
	{
		if (points)
		{
			dy = 27.f;
			scale = 0.64000005f;   // (exe 0x4da680: flt 0x3f23d70b, one ulp above 0.64f)
		}
		y = points ? 100.f : 92.f;
	}
	const Vec2 p(win.x * 0.5f, win.y * 0.5f + y);
	const Vec2 p2 = p + Vec2(0.f, -dy);

	const int ms = (int)(pl->_playTimer * 1000.0);   // +0x3660 * 1000
	const int secs = ms / 1000;
	const int m = secs / 60 % 60, s = secs % 60, h = secs / 3600;
	std::string time;
	if (h == 0)
		time = m == 0 ? fmt::sprintf("%i.%03d", s, ms % 1000) : fmt::sprintf("%02d:%02d.%03d", m, s, ms % 1000);
	else
		time = fmt::sprintf("%02d:%02d:%02d.%03d", h, m, s, ms % 1000);
	auto timeLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::sprintf("Time: %s", time));
	_content->addChild(timeLabel, 3);
	timeLabel->setPosition(p);
	GameToolbox::limitLabelWidth(timeLabel, 150.f, scale, 0.f);
	if (points)
	{
		auto pts = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
										   "Points: " + PlayLayer::pointsToString(pl->_points));
		_content->addChild(pts, 3);
		pts->setPosition(p2);
		GameToolbox::limitLabelWidth(pts, 150.f, scale, 0.f);
	}
}

// PauseLayer::checkQuestsStatus (Android 0x7d57f8): the quests button gets an exMark_001 (0.3, at (6, 22), tag 99) while
// a quest can be collected (ChallengesPage::canCollectQuests)
void PauseLayer::checkQuestsStatus()
{
	if (!_questsSprite) return;
	_questsSprite->removeChildByTag(99);
	if (ChallengesPage::hasNewChallenge())
	{
		auto mark = Sprite::createWithSpriteFrameName("exMark_001.png");
		_questsSprite->addChild(mark, 10, 99);
		mark->setScale(0.3f);
		mark->setPosition(6.f, 22.f);
	}
}

// CCBlockLayer::exitLayer -> the layer goes away (vtable +0x210)
void PauseLayer::exitLayer()
{
	removeFromParentAndCleanup(true);
}

// PauseLayer::getQueuedStartPos (PC 0x4d8f90): the selected start pos once the selector was touched
GameObject* PauseLayer::getQueuedStartPos() const
{
	if (_startPosChanged && _startPosIndex > 0 && _startPosIndex <= (int)_startPosObjects.size())
		return _startPosObjects[_startPosIndex - 1];
	return nullptr;
}

// PauseLayer::onResume (PC 0x4dac50): resume, and if the selector picked another start pos switch to it
// (PlayLayer::switchToStartPosObject)
void PauseLayer::resumeToQueuedStartPos()
{
	if (_quitting) return;
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	GameObject* queued = getQueuedStartPos();
	const bool change = _startPosChanged && queued != pl->_activeStartPos;
	pl->resume();
	exitLayer();
	if (change) pl->switchToStartPosObject(queued);
}

void PauseLayer::onResume(ax::Object*)
{
	resumeToQueuedStartPos();
}

// PauseLayer::onNormalMode (PC 0x4dab90): practice off; outside editor levels the start-pos choice is dropped
void PauseLayer::onNormalMode(ax::Object*)
{
	if (_quitting) return;
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	pl->togglePracticeMode(false);
	if (!pl->isEditorLevel()) _startPosChanged = false;
	resumeToQueuedStartPos();
}

// PauseLayer::onPracticeMode (PC 0x4daac0): marks practice mode as used (hides the hint), practice on
void PauseLayer::onPracticeMode(ax::Object*)
{
	if (_quitting) return;
	GameManager::getInstance()->_openedPracticeMode = true;
	if (auto pl = PlayLayer::getInstance()) pl->togglePracticeMode(true);
	resumeToQueuedStartPos();
}

// PauseLayer::onRestart / onRestartFull (PC 0x4dae30 / 0x4daf60): a changed start pos switches instead of restarting
void PauseLayer::onRestart(ax::Object*)
{
	if (_quitting) return;
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	if (_startPosChanged && getQueuedStartPos() != pl->_activeStartPos)
	{
		resumeToQueuedStartPos();
		return;
	}
	pl->resumeAndRestart(false);
	exitLayer();
}

void PauseLayer::onRestartFull(ax::Object*)
{
	if (_quitting) return;
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	if (_startPosChanged && getQueuedStartPos() != pl->_activeStartPos)
	{
		resumeToQueuedStartPos();
		return;
	}
	pl->resumeAndRestart(true);
	exitLayer();
}

// PauseLayer::onTryEdit (2.2081 0x37e550): outside editor levels a confirmation first (the read-only editor; its alert
// answer goes to onEdit), else straight to onEdit
void PauseLayer::onTryEdit(ax::Object* sender)
{
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	if (!pl->isEditorLevel())
	{
		auto alert = AlertLayer::create("Edit Level", "Are you sure you want to <cg>open</c> the editor?\n<cr>(Read-Only)</c>",
										"Cancel", "Open", 380.f, nullptr, [this](Node*) { onEdit(nullptr); });
		alert->show();
		return;
	}
	onEdit(sender);
}

// PauseLayer::onEdit (2.2081 0x37e700): for an editor level (or m_secretNumber > 0): scheduler time scale 1, the level's
// actions (tag 31 first) and selectors stopped, the audio reset, then goEdit on the next frame
void PauseLayer::onEdit(ax::Object*)
{
	auto pl = PlayLayer::getInstance();
	if (!pl || !pl->isEditorLevel() || _quitting) return;
	Director::getInstance()->getScheduler()->setTimeScale(1.f);
	pl->stopActionByTag(31);
	pl->stopAllActions();
	pl->unscheduleAllCallbacks();
	AudioEngine::stopAll();   // GJBaseGameLayer::resetAudio (FMODAudioEngine::clearAllAudio)
	runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this] { goEdit(); }), nullptr));
}

// PauseLayer::goEdit (2.2081 0x37e8f0): the level's editor (GJGameLoadingLayer::transitionToLoadingLayer(level, true) -
// OpenDash's PlayLayer exit goes to its LevelEditorLayer instead of the last scene)
void PauseLayer::goEdit()
{
	if (_quitting) return;
	_quitting = true;
	if (auto pl = PlayLayer::getInstance()) pl->exitToEditor();
}

// PauseLayer::onToggleUI (PC 0x4d9bc0): the content slides up off screen (MoveTo 0.5 EaseInOut 2) and the black fades out,
// leaving only the hide toggle in the corner (its art fading in to 125); a second press brings everything back
void PauseLayer::onToggleUI()
{
	_uiHidden = !_uiHidden;
	stopActionByTag(kToggleUITag);
	_content->stopActionByTag(kToggleUITag);
	const Vec2 win = Director::getInstance()->getVisibleSize();
	auto move = EaseInOut::create(MoveTo::create(0.5f, Vec2(0.f, _uiHidden ? win.y : 0.f)), 2.f);
	move->setTag(kToggleUITag);
	_content->runAction(move);
	auto fade = FadeTo::create(0.5f, _uiHidden ? 0 : 75);
	fade->setTag(kToggleUITag);
	runAction(fade);
	if (_hideMenu)
	{
		if (_uiHidden)
		{
			_hideMenu->setVisible(true);
			if (auto item = dynamic_cast<MenuItemSpriteExtra*>(_hideMenu->getChildren().at(0)))
			{
				Node* img = item->getSprite();
				img->setOpacity(0);
				img->runAction(FadeTo::create(0.5f, 125));
			}
		}
		else
			_hideMenu->setVisible(false);
	}
}

// PauseLayer::onSideButtonPressed (PC 0x4d9520): by the button's tag (its slot)
void PauseLayer::onSideButtonPressed(MenuItemSpriteExtra* item)
{
	if (_quitting) return;
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	GJGameLevel* level = pl->getLevel();
	switch (item->getTag())
	{
	case 0:   // GameSettingsLayer::create(playLayer, false)->show()
		GameSettingsLayer::create()->show();
		break;
	case 1:
		onToggleUI();
		break;
	case 2:
		if (level) DeathTrackerPopup::create(level)->show();
		break;
	case 3:
		if (level) DeathMarkerSettingsPopup::create(level)->show();
		break;
	case 4:   // InfoLayer::create(level, nullptr, nullptr, nullptr): the level's comments
		InfoLayer::create(level)->show();
		break;
	case 5:   // the "!" goes; ChallengesPage::create()->show()
		if (auto spr = item->getSprite()) spr->removeChildByTag(99);
		ChallengesPage::create()->show();
		break;
	case 6: {   // Ignore Damage: gv 0173 + PlayLayer::toggleIgnoreDamage, the button art follows
		const bool on = GameManager::getInstance()->toggleGameVariable("0173");
		pl->toggleIgnoreDamage(on);
		if (auto spr = dynamic_cast<Sprite*>(item->getSprite()))
			spr->setSpriteFrame(SpriteFrameCache::getInstance()->getSpriteFrameByName(on ? "sideBtn_damageOff_001.png"
																					   : "sideBtn_damageOn_001.png"));
		break;
	}
	case 7:
		if (level) PlatformerControlsPopup::create(level, false)->show();
		break;
	case 8:
		// the TimeSpeedControl: created on the first press 80 under the button (z 4 in the content layer), then toggled
		if (_timeControl)
			_timeControl->setVisible(!_timeControl->isVisible());
		else
		{
			const Vec2 p = convertToNodeSpace(item->getParent()->convertToWorldSpace(item->getPosition()));
			_timeControl = TimeSpeedControl::create(pl);
			_content->addChild(_timeControl, 4);
			_timeControl->setPosition(p.x, p.y - 80.f);
		}
		break;
	case 9:
		UIPOptionsLayer::create()->show();
		break;
	default:
		break;
	}
}

// PauseLayer::onChangeStartpos (PC 0x4d93c0): the arrows step the selection (wrapping through "None"); the label shows
// "<index>: <name>" or "None", limited to 150 wide at 0.5, and the selection now counts as changed
void PauseLayer::onChangeStartpos(int dir)
{
	const int count = (int)_startPosObjects.size();
	if (dir == -1) _startPosIndex--;
	else if (dir == 1) _startPosIndex++;
	if (_startPosIndex < 0) _startPosIndex = count;
	else if (_startPosIndex > count) _startPosIndex = 0;
	if (_startPosIndex == 0)
		_startPosLabel->setString("None");
	else if (GameObject* sp = _startPosObjects[_startPosIndex - 1])
		_startPosLabel->setString(fmt::sprintf("%i: %s", _startPosIndex, PlayLayer::startPosDisplayName(sp)));
	GameToolbox::limitLabelWidth(_startPosLabel, 150.f, 0.5f, 0.f);
	_startPosChanged = true;
}

// PauseLayer::onShowStartposBrowser (PC 0x4d9150): StartPosBrowser::create(objects, index), delegate = this
void PauseLayer::onShowStartposBrowser()
{
	if (_quitting) return;
	StartPosBrowser::create(_startPosObjects, _startPosIndex, [this](int index) { startPosSelected(index); })->show();
}

// PauseLayer::onCreateStartpos (PC 0x4d8ff0): CreateStartPosPopup (editor levels only - unreachable in OpenDash)
void PauseLayer::onCreateStartpos()
{
}

// PauseLayer::startPosSelected (PC 0x4d92c0)
void PauseLayer::startPosSelected(int index)
{
	_startPosIndex = index;
	onChangeStartpos(0);
}

// PauseLayer::createStartPosPopupClosed (PC 0x4d92e0): the list is rebuilt (a start pos was added) keeping the selection
void PauseLayer::createStartPosPopupClosed()
{
	auto pl = PlayLayer::getInstance();
	if (!pl) return;
	GameObject* selected = getQueuedStartPos();
	if (!selected && _startPosIndex > 0 && _startPosIndex <= (int)_startPosObjects.size())
		selected = _startPosObjects[_startPosIndex - 1];
	_startPosObjects = pl->getStartPosObjectsForCurrentMode();
	_startPosIndex = 0;
	if (selected)
	{
		auto it = std::find(_startPosObjects.begin(), _startPosObjects.end(), selected);
		if (it != _startPosObjects.end()) _startPosIndex = (int)(it - _startPosObjects.begin()) + 1;
	}
	const bool changed = _startPosChanged;
	onChangeStartpos(0);
	_startPosChanged = changed;
}

// PauseLayer::musicSliderChanged (Android 0x7d4fb0): below 0.03 is silence; FMODAudioEngine music volume, live on the song
void PauseLayer::musicSliderChanged(SliderThumb* thumb)
{
	float v = thumb->getValue();
	if (v < 0.03f) v = 0.f;
	if (_quitting) return;
	if (auto pl = PlayLayer::getInstance()) pl->setMusicVolume(v);
}

// PauseLayer::sfxSliderChanged (Android 0x7d4fe8)
void PauseLayer::sfxSliderChanged(SliderThumb* thumb)
{
	float v = thumb->getValue();
	if (v < 0.03f) v = 0.f;
	GameManager::getInstance()->_sfxVolume = v;
	GameToolbox::applyEffectsVolume();   // (FMODAudioEngine::setEffectsVolume: playing effects follow)
}

// PauseLayer::volumeChanged (Android 0x7d47b8): the sliders follow a volume changed elsewhere (the volume keybinds)
void PauseLayer::volumeChanged()
{
	auto gm = GameManager::getInstance();
	if (_musicSlider) _musicSlider->setValue(gm->_bgVolume);
	if (_sfxSlider) _sfxSlider->setValue(gm->_sfxVolume);
}

// PauseLayer::tryQuit (PC 0x4db520): with the UI hidden it only brings it back; an open time-speed control closes first;
// with gv 0167 "Confirm Exit" an "Exit Level" alert asks first
void PauseLayer::tryQuit()
{
	if (_uiHidden)
	{
		_keyBackLatch = false;
		onToggleUI();
		return;
	}
	if (_timeControl && _timeControl->isVisible())
	{
		// (the keyBackClicked latch stays set here, as in GD)
		_timeControl->setVisible(false);
		return;
	}
	if (GameManager::getInstance()->getGameVariable("0167"))
	{
		// FLAlert_Clicked (PC 0x4db6f0): "Exit" quits; either button clears the keyBackClicked latch
		AlertLayer::create("Exit Level", "Are you sure you want to <cr>exit</c>?", "Cancel", "Exit", 300.f,
						   [this](Node*) { _keyBackLatch = false; },
						   [this](Node*) {
							   _keyBackLatch = false;
							   onQuit();
						   })
			->show();
		return;
	}
	onQuit();
}

// PauseLayer::onQuit (PC 0x4db760)
void PauseLayer::onQuit(ax::Object*)
{
	// once: the menu is still up while the exit runs, and a second press would reach PlayLayer::getInstance() after exit()
	// cleared it
	if (_quitting) return;
	_quitting = true;
	unscheduleAllCallbacks();
	GameManager::getInstance()->save();   // keep the slider volumes
	if (auto pl = PlayLayer::getInstance()) pl->onQuit();
	GameToolbox::playEffect("quitSound_01.ogg", 0.7f);
}

// PauseLayer::keyBackClicked (PC 0x4dba00): once (the alert's buttons clear the latch)
void PauseLayer::keyBackClicked()
{
	if (_keyBackLatch) return;
	_keyBackLatch = true;
	tryQuit();
}

// PauseLayer::handleAction (PC 0x4db8b0): the Pause keybind (0x2719) resumes, or brings the hidden UI back
bool PauseLayer::handleAction(int action, bool down)
{
	if (action != 0x2719) return false;
	if (!down) return true;
	if (_uiHidden)
		onToggleUI();
	else
		onResume();
	return true;
}

// PauseLayer::keyDown (PC 0x4db900): UI hidden: Space shows it again; otherwise Escape quits (through keyBackClicked's latch - GD gets Escape
// as a key and as "back"), Space resumes; the key's keybind actions go to handleAction. No controller support.
void PauseLayer::keyDown(KeyboardEvent::KeyCode key)
{
	const int vk = GameToolbox::vkForKeyCode(key);
	if (vk)
	{
		bool ctrl = false, alt = false, shift = false;
		GameToolbox::modifiersDown(ctrl, alt, shift);
		for (int action : GJKeybindManager::sharedState()->actionsForKey(GJKeybindManager::keyWithModifiers(vk, ctrl, alt, shift)))
			if (handleAction(action, true)) return;
	}
	if (_uiHidden && key == KeyboardEvent::KeyCode::KEY_SPACE)
	{
		onToggleUI();
		return;
	}
	if (key == KeyboardEvent::KeyCode::KEY_ESCAPE)
		keyBackClicked();
	else if (key == KeyboardEvent::KeyCode::KEY_SPACE)
		onResume();
}
