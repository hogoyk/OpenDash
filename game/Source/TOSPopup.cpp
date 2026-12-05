#include "TOSPopup.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/ui/Scale9Sprite.h"

#include "ButtonSprite.h"
#include "GameStatsManager.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "TextArea.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

TOSPopup* TOSPopup::create()
{
	auto ret = new (std::nothrow) TOSPopup();
	if (ret && ret->init() && ret->initPopup())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// TOSPopup::init (0x3a9290): FLAlertLayer::init(150) without the scale-in (m_noElasticity on); a 350 x 200 GJ_square01
// with a black (opacity 60) 320 x 100 panel 6 above the middle, "Notice" (goldFont, 0.8) 84 above it, the text (bigFont at
// 0.5, anchored at its top) 15 above, OK 75 below; invisible 4 x 1.2 whiteSquare60 buttons over "Terms of Use" (-80, +6) and
// "Privacy Policy" (+80, -14) open the pages
bool TOSPopup::initPopup()
{
	_shade = 150;
	_noElasticity = true;

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({350.f, 200.f});
	_mainLayer->addChild(bg, -2);
	bg->setPosition({cx, cy});

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setColor(Color32(0, 0, 0, 255));
	panel->setOpacity(60);
	panel->setContentSize({320.f, 100.f});
	_mainLayer->addChild(panel, -1);
	panel->setPosition({cx, cy + 6.f});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Notice");
	title->setPosition({cx, (cy + 100.f) - 16.f});
	_mainLayer->addChild(title);
	title->setScale(0.8f);

	auto text = TextArea::create("By tapping \"OK\", you accept the\n<cl>Terms of Use</c> and confirm that\nyou have read the <cl>Privacy Policy</c>.",
	                             "bigFont.fnt", 1.f, 1000.f, {0.5f, 1.f}, 42.f, false);
	_mainLayer->addChild(text, 10);
	text->setPosition({cx, cy + 15.f});
	text->setScale(0.5f);

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	auto okSprite = ButtonSprite::create("OK", 0, 0, 1.f, false, GameToolbox::getTextureString("goldFont.fnt"),
	                                     GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
	auto okBtn = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
	_buttonMenu->addChild(okBtn);
	_buttonMenu->setPosition({cx, (cy - 100.f) + 25.f});

	// TOSPopup::onTOS (0x3a9930) / onPrivacy (0x3a9900)
	struct Link { const char* url; Vec2 at; };
	const Link links[2] = {
		{"https://www.robtopgames.com/tos", {cx - 80.f, cy + 6.f}},
		{"https://www.robtopgames.com/privacy", {cx + 80.f, cy - 14.f}},
	};
	for (const Link& link : links)
	{
		auto square = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		square->setOpacity(0);
		square->setScaleX(4.f);
		square->setScaleY(1.2f);
		const std::string url = link.url;
		auto btn = MenuItemSpriteExtra::create(square, [url](Node*) { Application::getInstance()->openURL(url); });
		_buttonMenu->addChild(btn);
		btn->_animationEnabled = false;
		btn->setPosition(_buttonMenu->convertToNodeSpace(link.at));
	}
	return true;
}

// TOSPopup::onClose (0x3a9960): UGV "30" set, then keypad off and removed
void TOSPopup::onClose()
{
	GameStatsManager::setUGV("30", true);
	close();
}
