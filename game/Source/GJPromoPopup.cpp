#include "GJPromoPopup.h"

#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"

#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

GJPromoPopup* GJPromoPopup::create(std::string_view filename)
{
	auto ret = new (std::nothrow) GJPromoPopup();
	if (ret && ret->init(filename))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GJPromoPopup::init (2.2091 0x3aabf0). FLAlertLayer::init is not called, so m_noElasticity stays false: show() always
// animates.
bool GJPromoPopup::init(std::string_view filename)
{
	_promoFrame = GameToolbox::getTextureString(std::string(filename));
	Director::getInstance()->getTextureCache()->addImage(_promoFrame);
	if (!PopupLayer::init())
		return false;
	_shade = 175;
	setOpacity(175);
	_noElasticity = false;

	const Size win = Director::getInstance()->getCanvasSize();
	auto sprite = Sprite::create(_promoFrame);
	if (!sprite)
		return false;
	_mainLayer->addChild(sprite, -1);
	sprite->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));

	// GJPromoPopup::onClose (0x393120): unregisterForcePrio, stop, unschedule, keypad off, removed
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); });
	closeBtn->setSizeMult(1.6f);   // +0x174 = 0x3fcccccd
	_buttonMenu = GDMenu::createWithItems({closeBtn});
	const Size s = sprite->getContentSize();
	const float scale = sprite->getScale();
	_buttonMenu->setPosition(Vec2(win.width * 0.5f - scale * s.width * 0.5f + 12.f, win.height * 0.5f + scale * s.height * 0.5f - 12.f));
	_mainLayer->addChild(_buttonMenu, 10);
	return true;
}

// GJPromoPopup::onExit (0x3aaed0): CCLayer::onExit, then the picture's texture leaves the cache
void GJPromoPopup::onExit()
{
	PopupLayer::onExit();
	Director::getInstance()->getTextureCache()->removeTextureForKey(_promoFrame);
}
