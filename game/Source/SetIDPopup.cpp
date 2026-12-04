#include "SetIDPopup.h"

#include <fmt/format.h>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

SetIDPopup* SetIDPopup::create(int value, int min, int max, const std::string& title, const std::string& button, bool reset,
							   int defaultValue, float yOffset, std::function<void(int)> onClosed)
{
	auto ret = new (std::nothrow) SetIDPopup();
	// the number-only input and the unrotated arrows of this port (see init)
	if (ret && ret->init(value, min, max, title, button, reset, defaultValue, yOffset, true, false))
	{
		ret->_onClosed = onClosed;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GD SetIDPopup::init (2.2081 0x29b340). GD's arrows flag (rotated arrow sprites) is not ported: nothing sets it.
bool SetIDPopup::init(int value, int min, int max, std::string title, std::string button, bool reset, int defaultValue,
					  float yOffset, bool /*numberInput*/, bool /*arrows*/)
{
	if (!PopupLayer::init()) return false;
	return initLayer(value, min, max, title, button, reset, defaultValue, yOffset);
}

bool SetIDPopup::initLayer(int value, int min, int max, const std::string& title, const std::string& button, bool reset,
						   int defaultValue, float yOffset)
{
	_value = value;
	_min = min;
	_max = max;
	_default = defaultValue;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({220.f, 150.f});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({hw, hh + yOffset});

	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	_mainLayer->addChild(titleLabel);
	titleLabel->setScale(0.7f);
	titleLabel->setPosition({hw, hh + 75.f - 18.f + yOffset});

	auto goSpr = ButtonSprite::create(button, 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
									  GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto go = OnlineUI::item(goSpr, [this](Node*) { finish(false); });
	auto menu = GDMenu::create();
	_buttonMenu = menu;
	menu->addChild(go);
	go->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	menu->setPosition({hw, hh - 75.f + 24.f + yOffset});

	auto inputBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	inputBg->setColor({0, 0, 0});
	inputBg->setOpacity(100);
	inputBg->setContentSize({50.f, 30.f});
	_mainLayer->addChild(inputBg, -1);
	inputBg->setPosition({hw, hh + 5.f + yOffset});

	_input = GDTextInput::create(50.f, 40.f, "Num", "bigFont.fnt");
	_mainLayer->addChild(_input, 20);
	_input->setPosition({hw, hh + 5.f + yOffset});
	_input->setMaxLabelScale(0.6f);
	_input->setMaxLabelWidth(200.f);
	_input->setCharLimit(8);
	_input->setAllowedChars("0123456789");
	_input->setLabelPlaceholderColor({120, 170, 240, 255});
	_input->setLabelPlaceholderScale(0.5f);
	_input->onTextChanged = [this](GDTextInput* in) {
		if (_updating)
			return;
		_value = std::max(_min, std::min(_max, GameToolbox::stoi(in->getString())));
		if (onValueChanged) onValueChanged(_value);
	};

	if (reset)
	{
		auto resetBtn = OnlineUI::item("GJ_resetBtn_001.png", [this](Node*) {
			_value = _default;
			updateTextInputLabel();
		});
		resetBtn->setSizeMult(1.1f);
		menu->addChild(resetBtn);
		resetBtn->setPosition(OnlineUI::toMenu(menu, {hw + 110.f - 20.f, hh + 75.f - 20.f + yOffset}));
	}

	// onItemIDArrow (:505096-505117)
	auto arrow = [&](const char* frame, int dir, float dx) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		spr->setScale(1.1f);
		auto item = OnlineUI::item(spr, [this, dir](Node*) {
			_value = std::max(_min, std::min(_max, _value + dir));
			updateTextInputLabel();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {hw, hh + 5.f + yOffset}) + Vec2(dx, 0.f));
		item->setSizeMult(2.f);
	};
	arrow("edit_leftBtn_001.png", -1, -50.f);
	arrow("edit_rightBtn_001.png", 1, 50.f);

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { finish(true); });
	closeBtn->setSizeMult(1.6f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {hw - 110.f + 10.f, hh + 75.f - 10.f + yOffset}));

	updateTextInputLabel();
	return true;
}

// updateTextInputLabel (:504701-504728)
void SetIDPopup::updateTextInputLabel()
{
	_updating = true;
	_value = std::max(_min, std::min(_max, _value));
	_input->setString(fmt::format("{}", _value));
	_updating = false;
	if (onValueChanged) onValueChanged(_value);
}

// onClose (:492174-492192): the delegate hears the clamped value unless X cancelled
void SetIDPopup::finish(bool cancelled)
{
	if (_done)
		return;
	_done = true;
	_input->detach();
	_value = std::max(_min, std::min(_max, _value));
	if (!cancelled && _onClosed)
		_onClosed(_value);
	PopupLayer::close();
}

void SetIDPopup::close()
{
	finish(false);
}
