#include "CharacterColorPage.h"
#include "ItemInfoPopup.h"

#include <algorithm>
#include <cmath>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/KeyboardEvent.h"
#include "axmol/ui/Scale9Sprite.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJItemIcon.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "SimplePlayer.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"

USING_NS_AX;

CharacterColorPage* CharacterColorPage::create()
{
	auto ret = new (std::nothrow) CharacterColorPage();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// CharacterColorPage::init (2.2081 0x87f80)
bool CharacterColorPage::init()
{
	if (!PopupLayer::init())
		return false;
	setOpacity(150);   // FLAlertLayer::init(150)

	auto gm = GameManager::getInstance();
	const Vec2 win = Director::getInstance()->getVisibleSize();
	_height = 300.f;
	_width = 450.f;

	// GJ_square05 (Rect 0,0,80,80) 450 x 300, opacity 255, z -1, centred
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square05.png"), Rect(0, 0, 80, 80));
	bg->setOpacity(255);
	bg->setContentSize(Size(_width, _height));
	_mainLayer->addChild(bg, -1);
	bg->setPosition(win.x * 0.5f, win.y * 0.5f);

	// close (GJ_closeBtn_001 0.8, size mult 1.6) - its menu is FLAlertLayer's m_buttonMenu, at the
	// top-left corner (+10, -10), z 10
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeItem = OnlineUI::item(closeSpr, [this](Node*) { onClose(); });
	closeItem->setSizeMult(1.6f);
	_buttonMenu = GDMenu::create();
	_buttonMenu->addChild(closeItem);
	closeItem->setPosition(0.f, 0.f);
	_buttonMenu->setPosition(win.x * 0.5f - _width * 0.5f + 10.f, _height * 0.5f + win.y * 0.5f - 10.f);
	_mainLayer->addChild(_buttonMenu, 10);

	// the icon row: square02b_001 (Rect 0,0,80,80) opacity 45, (width - 30) x 60, black, z 8, at
	// (W/2, H/2 + height/2 - 62)
	const Vec2 rowCentre(win.x * 0.5f, _height * 0.5f + win.y * 0.5f - 62.f);
	const int cubeID = std::max(1, gm->_selectedCube);
	auto rowBG = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	rowBG->setContentSize(Size(_width - 30.f, 60.f));
	_mainLayer->addChild(rowBG, 8);
	rowBG->setPosition(rowCentre);
	rowBG->setColor(Color32(0, 0, 0, 255));   // colour first: setColor(Color32) resets the opacity
	rowBG->setOpacity(45);

	// cube, ship (toggles to the jetpack), ball, ufo, wave, robot (x -6), spider (x -4), swing; 52 apart
	// from x -182, scale 1.15
	for (int i = 0; i < 8; i++)
	{
		Vec2 extra(0.f, 0.f);
		int type = i;
		if (i == 5)
			extra = Vec2(-6.f, 0.f);
		else if (i == 6)
			extra = Vec2(-4.f, 0.f);
		const int id = GJGarage::activeIconForType(type);
		const Vec2 pos = rowCentre + (Vec2((float)i * 52.f - 182.f, 0.f) + extra);

		auto player = SimplePlayer::create(cubeID);
		// GD scales the player after wrapping it; OpenDash's MenuItemSpriteExtra animates the sprite from the
		// scale it had when created, so the scale goes first (same on-screen result)
		player->setScale(1.15f);
		GJGarage::loadIcon(id, type);
		player->updatePlayerFrame(id, static_cast<IconType>(type));
		if (type == GJGarage::kShip)
		{
			auto item = MenuItemSpriteExtra::create(player, [this](Node* n) { toggleShip(static_cast<MenuItemSpriteExtra*>(n)); });
			item->setTag(1);
			item->setContentSize(Size(30.f, 30.f));
			player->setPosition(15.f, 15.f);
			_buttonMenu->addChild(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(pos)));
		}
		else
		{
			_mainLayer->addChild(player, 10);
			player->setPosition(pos);
		}
		_playerObjects.push_back(player);
	}

	// Col1 / Col2 / Glow: ButtonSprite(width 40, scale 0.4, bigFont, GJ_button_01, height 20) at 0.85, size
	// mult 1.1, tag = mode, at (W/2 + width/2 - 137 + 50 i, H/2 + height/2 - 17)
	static const char* kModeNames[3] = {"Col1", "Col2", "Glow"};
	for (int i = 0; i < 3; i++)
	{
		auto spr = ButtonSprite::create(kModeNames[i], 40, 0, 0.4f, false, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 20.f);
		spr->setScale(0.85f);
		auto item = OnlineUI::item(spr, [this](Node* n) { onMode(n->getTag()); });
		item->setSizeMult(1.1f);
		item->setTag(i);
		_buttonMenu->addChild(item);
		const Vec2 p(_width * 0.5f + win.x * 0.5f - 137.f + (float)(50 * i), _height * 0.5f + win.y * 0.5f - 17.f);
		item->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(p)));
		_modeButtons.push_back(spr);
	}

	updateIconColors();
	createColorMenu();

	// Glow check box (GJ_checkOn / GJ_checkOff 0.6, ON frame in the first slot, size mult 1.5) at (W/2 - width/2 + 26,
	// H/2 - height/2 + 23) + "Glow" (bigFont 0.45, anchor (0, 0.5), z 2) 18 to its right
	const Vec2 checkPos(win.x * 0.5f - _width * 0.5f + 26.f, win.y * 0.5f - _height * 0.5f + 23.f);
	auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	on->setScale(0.6f);
	off->setScale(0.6f);
	_glowToggler = MenuItemToggler::create(on, off, [this](MenuItemToggler*) { toggleGlow(); });
	_glowToggler->toggle(!gm->_playerGlow);
	_buttonMenu->addChild(_glowToggler);
	_glowToggler->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(checkPos)));
	_glowToggler->setSizeMult(1.5f);

	_glowLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Glow");
	_mainLayer->addChild(_glowLabel, 2);
	_glowLabel->setAnchorPoint(Vec2(0.f, 0.5f));
	_glowLabel->setScale(0.45f);
	_glowLabel->setPosition(checkPos + Vec2(18.f, 0.f));

	updateColorMode(0);
	return true;
}

// CharacterColorPage::show (PC 0x867f0): the main layer drops in from x = -160 (MoveTo 0.5 s,
// EaseElasticOut 0.6), the dim fades 0 -> its opacity in 0.14 s, at the running scene's top z (>= 105)
void CharacterColorPage::show(Transitions)
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);

	const Vec2 p = _mainLayer->getPosition();
	_mainLayer->setPosition(-160.f, p.y);
	_mainLayer->runAction(EaseElasticOut::create(MoveTo::create(0.5f, p), 0.6f));

	const uint8_t opacity = getOpacity();
	setOpacity(0);
	runAction(FadeTo::create(0.14f, opacity));
	setVisible(true);

	GameToolbox::onKeyDown(true, this, [this](KeyboardEvent::KeyCode code, Event*) {
		if (code == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onClose();
	});
}

// CharacterColorPage::onClose (:679325): delegate->playerColorChanged(), then gone
void CharacterColorPage::onClose()
{
	close();
}

void CharacterColorPage::close()
{
	if (_closing)
		return;
	_closing = true;
	GameManager::getInstance()->save();
	if (_onColorChanged)
		_onColorChanged();
	PopupLayer::close();
}

// CharacterColorPage::toggleShip (:679490): ship <-> jetpack preview (tag 1 -> jetpack at 1.05, tag 8 ->
// ship at 1.15)
void CharacterColorPage::toggleShip(MenuItemSpriteExtra* item)
{
	auto player = static_cast<SimplePlayer*>(item->getSprite());
	int type;
	float scale;
	if (item->getTag() == 1)
	{
		type = GJGarage::kJetpack;
		scale = 1.05f;
	}
	else
	{
		type = GJGarage::kShip;
		scale = 1.15f;
	}
	const int id = GJGarage::activeIconForType(type);
	GJGarage::loadIcon(id, type);
	player->updatePlayerFrame(id, static_cast<IconType>(type));
	item->setScale(scale);   // OpenDash: the sprite's scale and its press-animation base
	item->setTag(type);
}

// CharacterColorPage::activeColorForMode (:679716)
int CharacterColorPage::activeColorForMode(int mode)
{
	auto gm = GameManager::getInstance();
	switch (mode)
	{
	case 0: return gm->_playerColor;
	case 1: return gm->_playerColor2;
	case 2: return gm->_playerGlowColor;
	default: return 0;
	}
}

// CharacterColorPage::toggleGlowItems (:679695)
void CharacterColorPage::toggleGlowItems(bool visible)
{
	_glowToggler->setEnabled(visible);
	_glowToggler->setVisible(visible);
	_glowLabel->setVisible(visible);
}

// CharacterColorPage::updateColorMode (:679759; PC 0x89840). Lock (tag 100) per colour by the mode's unlock type (Col1 -> 2, else 3),
// white when unlocked or obtainable, else (0,255,0). Active cursor white z 11, others (50,50,50) z 1; buttons GJ_button_01 / _04.
void CharacterColorPage::updateColorMode(int mode)
{
	_colorMode = mode;
	const int a0 = activeColorForMode(0);
	const int a1 = activeColorForMode(1);
	const int a2 = activeColorForMode(2);
	const int unlockType = _colorMode ? 3 : 2;

	for (auto& [id, item] : _colorButtons)
	{
		const Vec2 p = _mainLayer->convertToNodeSpace(_buttonMenu->convertToWorldSpace(item->getPosition()));
		if (id == a0)
			_cursors[0]->setPosition(p);
		if (id == a1)
			_cursors[1]->setPosition(p);
		if (id == a2)
			_cursors[2]->setPosition(p);

		const bool unlocked = GJGarage::isColorUnlocked(id, unlockType);
		if (auto lock = item->getSprite()->getChildByTag(100))
		{
			lock->setVisible(!unlocked);
			const uint8_t o = lock->getOpacity();
			if (unlocked || GJGarage::getItemUnlockState(id, unlockType))
				lock->setColor(Color32(255, 255, 255, 255));
			else
				lock->setColor(Color32(0, 255, 0, 255));
			lock->setOpacity(o);
		}
	}

	for (int i = 0; i < 3; i++)
	{
		auto cursor = _cursors[i];
		auto button = _modeButtons[i];
		if (i == _colorMode)
		{
			cursor->setColor(Color32(255, 255, 255, 255));
			cursor->getParent()->reorderChild(cursor, 11);
			button->updateBGImage(GameToolbox::getTextureString("GJ_button_01.png"));
		}
		else
		{
			cursor->setColor(Color32(50, 50, 50, 255));
			cursor->getParent()->reorderChild(cursor, 1);
			button->updateBGImage(GameToolbox::getTextureString("GJ_button_04.png"));
		}
	}
	toggleGlowItems(_colorMode == 2);
}

// CharacterColorPage::onMode (:679922): Glow needs trail 2 unlocked (the Shopkeeper dialog is not ported;
// locked things stay selectable, see GJGarage::kLockedSelectable)
void CharacterColorPage::onMode(int mode)
{
	if (mode == 2 && !GJGarage::isIconUnlocked(2, GJGarage::kSpecial) && !GJGarage::kLockedSelectable)
		return;
	updateColorMode(mode);
}

// CharacterColorPage::checkColor (:679974): a locked colour asks the delegate for the unlock popup
// (ItemInfoPopup, opened from onPlayerColor)
bool CharacterColorPage::checkColor(int id, int unlockType)
{
	return GJGarage::isColorUnlocked(id, unlockType);
}

// CharacterColorPage::colorForIndex (PC 0x8a0a0 jump table): grid cell ->
// colour id, -1 = empty cell; indices above 142 are empty
int CharacterColorPage::colorForIndex(int index)
{
	static const int kTable[143] = {
		51, 19, 48, 9, 62, 63, 10, 29, -1, 70, 42, 11, 27, 72, 73, 0, 1, -1,
		37, 53, 54, 55, 26, 59, 60, 61, -1, 71, 14, 31, 45, 105, 28, 32, 20, -1,
		25, 56, 57, 58, 30, 64, 65, 66, -1, 46, 67, 68, 69, 2, 38, 79, 80, -1,
		74, 75, 44, 3, 83, 16, 4, 5, -1, 52, 41, 6, 35, 98, 8, 36, 103, -1,
		40, 76, 77, 78, 22, 39, 84, 50, -1, 47, 23, 92, 93, 7, 13, 24, 104, -1,
		33, 21, 81, 82, 34, 85, 86, 87, -1, 49, 95, 96, 97, 43, 99, 100, 101, -1,
		-1, -1, -1, -1, 106, 88, 89, 90, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 12, 91, 17, 102, 18, 94, 15};
	if (index < 0 || index > 0x8E)
		return -1;
	return kTable[index];
}

// CharacterColorPage::offsetForIndex (:680027, inlined on PC): x 1 for the cells right of the two column
// gaps (i % 18 in 4..7 and 13..16, and 136..142), y -0.8 for 54..135 and 0.4 above 135 (x 12 px each)
Vec2 CharacterColorPage::offsetForIndex(int a3)
{
	float y;
	if ((unsigned)(a3 - 54) <= 0x51)
		y = -0.8f;
	else if (a3 > 135)
		y = 0.4f;
	else
		y = 0.f;

	bool one;
	auto range = [](int v) { return (unsigned)v <= 3; };
	if (a3 > 61)
	{
		if (a3 > 97)
		{
			if (a3 > 115)
				one = (unsigned)(a3 - 136) <= 6;
			else if (a3 < 112)
				one = range(a3 - 103);
			else
				one = true;
		}
		else if (a3 < 94)
		{
			if (a3 > 79)
				one = range(a3 - 85);
			else if (a3 < 76)
				one = range(a3 - 67);
			else
				one = true;
		}
		else
			one = true;
	}
	else if (a3 < 58)
	{
		if (a3 > 25)
		{
			if (a3 > 43)
				one = range(a3 - 49);
			else if (a3 < 40)
				one = range(a3 - 31);
			else
				one = true;
		}
		else if (a3 < 22)
		{
			if (a3 < 4)
				one = false;
			else if (a3 > 7)
				one = range(a3 - 13);
			else
				one = true;
		}
		else
			one = true;
	}
	else
		one = true;
	return Vec2(one ? 1.f : 0.f, y);
}

// CharacterColorPage::createColorMenu (:680129; PC 0x88ea0): three GJ_select_001 cursors (0.7, z 11), then 144 cells (18 per row):
// ColorChannelSprite (GJ_colorBtn_001 0.65, GJ_lockGray_001 0.8 tag 100) at (W/2, H/2 - 59) + ((i % 18) * 24 - 204 + 18, 96 - row * 24 + 12)
void CharacterColorPage::createColorMenu()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const Vec2 base(win.x * 0.5f, win.y * 0.5f - 59.f);
	for (int i = 0; i < 3; i++)
	{
		auto cursor = Sprite::createWithSpriteFrameName("GJ_select_001.png");
		cursor->setScale(0.7f);
		_mainLayer->addChild(cursor, 11);
		_cursors.push_back(cursor);
	}

	for (int i = 0; i < 144; i++)
	{
		const int row = (int)std::floor((float)(i / 18));
		const int color = colorForIndex(i);
		if (color < 0)
			continue;
		auto spr = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
		spr->setScale(0.65f);
		auto lock = Sprite::createWithSpriteFrameName("GJ_lockGray_001.png");
		lock->setScale(0.8f);
		lock->setTag(100);
		spr->addChild(lock);
		lock->setPosition(spr->getContentSize().width * 0.5f, spr->getContentSize().height * 0.5f);
		spr->setColor(GameToolbox::colorForIdx(color));

		auto item = OnlineUI::item(spr, [this](Node* n) { onPlayerColor(static_cast<MenuItemSpriteExtra*>(n)); });
		item->setTag(color);
		_buttonMenu->addChild(item);
		const Vec2 off = offsetForIndex(i) * 12.f;
		const Vec2 p = base + Vec2((float)(i % 18) * 24.f - 204.f + off.x + 6.f, 96.f - (float)row * 24.f + off.y);
		item->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(p)));
		_colorButtons[color] = item;
	}
}

// CharacterColorPage::updateIconColors (:680252; PC 0x8a590): every preview gets colour 1 / colour 2, the
// glow outline flag and the custom glow colour (none while m_playerGlowColor < 0)
void CharacterColorPage::updateIconColors()
{
	auto gm = GameManager::getInstance();
	const Color32 c1 = GameToolbox::colorForIdx(gm->_playerColor);
	const Color32 c2 = GameToolbox::colorForIdx(gm->_playerColor2);
	const int glow = gm->_playerGlowColor;
	for (auto player : _playerObjects)
	{
		player->setColors(c1, c2);
		player->m_hasGlowOutline = gm->_playerGlow;
		if (glow < 0)
			player->disableCustomGlowColor();
		else
			player->enableCustomGlowColor(GameToolbox::colorForIdx(glow));
		player->updateColors();
	}
}

// CharacterColorPage::toggleGlow (PC 0x88df0)
void CharacterColorPage::toggleGlow()
{
	auto gm = GameManager::getInstance();
	gm->_playerGlow = !gm->_playerGlow;
	updateIconColors();
}

// CharacterColorPage::onPlayerColor (:680358; PC 0x89db0): a locked colour -> checkColor's popup (here: still selectable); the
// active one again -> the delegate's unlock popup (ItemInfoPopup); else store it, move the cursor, recolour the previews
void CharacterColorPage::onPlayerColor(MenuItemSpriteExtra* item)
{
	const int unlockType = _colorMode ? 3 : 2;
	const int id = item->getTag();
	// (0xa2680) locked or already active: the delegate's showUnlockPopup (ItemInfoPopup for colours)
	if ((!checkColor(id, unlockType) && !GJGarage::kLockedSelectable) || activeColorForMode(_colorMode) == id)
	{
		if (auto popup = ItemInfoPopup::create(id, unlockType))
			popup->show();
		return;
	}

	auto gm = GameManager::getInstance();
	switch (_colorMode)
	{
	case 0: gm->_playerColor = id; break;
	case 1: gm->_playerColor2 = id; break;
	case 2: gm->_playerGlowColor = id; break;
	default: break;
	}
	_cursors[_colorMode]->setPosition(_mainLayer->convertToNodeSpace(_buttonMenu->convertToWorldSpace(item->getPosition())));
	updateIconColors();
}
