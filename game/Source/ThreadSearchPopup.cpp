#include "ThreadSearchPopup.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "SmokeRegistry.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
	// the 2.209 standard allowed-character set (DAT_14071fec0), as the other CCTextInputNode fields
}

ThreadSearchPopup* ThreadSearchPopup::create(std::function<void(ThreadSearchPopup*, const std::string&)> onSearch)
{
	auto ret = new (std::nothrow) ThreadSearchPopup();
	if (ret && ret->init() && ret->initLayer())
	{
		ret->_onSearch = onSearch;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// FUN_1400f9f00 (RVA 0xf9f00), the parts ported so far
bool ThreadSearchPopup::initLayer()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float w = 320.f, h = 160.f;

	// SetupTriggerPopup::init (GJ_square01, z -2) + addTitle (bigFont 0.5, (cx, cy + h/2 - 14))
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({w, h});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});
	panel->setTag(1);

	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Search Conversation");
	_mainLayer->addChild(titleLabel);
	titleLabel->setScale(0.5f);
	titleLabel->setPosition({cx, cy + h * 0.5f - 14.f});

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	menu->setPosition({cx, cy - h * 0.5f + 24.f});

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - w * 0.5f + 8.f, cy + h * 0.5f - 12.f}));

	// the backdrop 180 x 26 at (cx - 38, cy + 16) and the field (168 wide, 64 characters)
	const Vec2 fieldAt{cx - 38.f, cy + 16.f};
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	bg->setContentSize({180.f, 26.f});
	bg->setColor(Color32(0x5d, 0x34, 0x1f, 255));
	bg->setPosition(fieldAt);
	_mainLayer->addChild(bg, 0);

	_input = OnlineUI::textField(168.f, 26.f, "Search term", 64);   // FUN_140070750 (0xfa20d)
	_mainLayer->addChild(_input, 5);
	_input->setPosition(fieldAt);
	_input->setCharLimit(64);
	_input->setAllowedChars("");   // FUN_1400f9f00: FUN_140054d30(input, "") - any character

	// the Search button: ButtonSprite("Search", 70, absolute, scale 0.55, bigFont, GJ_button_01, height 28) at (cx + 108, cy + 16)
	auto searchSpr = ButtonSprite::create("Search", 70, 0, 0.55f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
	auto searchBtn = OnlineUI::item(searchSpr, [this](Node*) { search(); });
	menu->addChild(searchBtn);
	searchBtn->setPosition(OnlineUI::toMenu(menu, {cx + 108.f, cy + 16.f}));
	return true;
}

// FUN_1400faea0 (threadSearch) belongs to the thread manager: the owner gets the text
void ThreadSearchPopup::search()
{
	if (_closed || !_input)
		return;
	if (_onSearch)
		_onSearch(this, _input->getString());
}

void ThreadSearchPopup::close()
{
	if (_closed)
		return;
	_closed = true;
	if (_input)
		_input->detach();
	PopupLayer::close();
}

OD_SMOKE_UI(thx_search)
{
	(void)arg;
	ThreadSearchPopup::create([](ThreadSearchPopup*, const std::string&) {})->show();
}
