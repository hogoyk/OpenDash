#include "TextAlertPopup.h"

#include <new>

#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

TextAlertPopup* TextAlertPopup::create(const std::string& text, float delay, float scale, int alpha, const std::string& font)
{
	auto ret = new (std::nothrow) TextAlertPopup();
	if (ret && ret->init(text, delay, scale, alpha, font))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// TextAlertPopup::init (2.209 0x3a5dd0)
bool TextAlertPopup::init(const std::string& text, float delay, float scale, int alpha, const std::string& font)
{
	if (!Node::init())
		return false;
	setContentSize({0.f, 0.f});

	_label = Label::createWithBMFont(GameToolbox::getTextureString(font.empty() ? "bigFont.fnt" : font), text);
	_label->setScale(scale);
	addChild(_label, 2);
	_label->setOpacity(0);
	_label->runAction(Sequence::create(FadeTo::create(0.1f, 255), DelayTime::create(delay), FadeOut::create(0.2f),
		CallFunc::create([this] { removeFromParent(); }), nullptr));

	_width = scale * _label->getContentSize().width;
	_height = scale * _label->getContentSize().height;

	if (alpha > 0)
	{
		_bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
		_bg->setColor(Color32(0, 0, 0, 255));
		_bg->setContentSize({(_width + 20.f) + (_width + 20.f), (_height + 10.f) + (_height + 10.f)});
		_bg->setScale(0.5f);
		addChild(_bg, -1);
		_bg->setOpacity(0);
		_bg->runAction(Sequence::create(FadeTo::create(0.1f, (uint8_t)alpha), DelayTime::create(delay),
			FadeTo::create(0.2f, 0), nullptr));
	}

	const Size win = Director::getInstance()->getVisibleSize();
	setPosition({win.width * 0.5f, win.height * 0.5f});
	return true;
}

void TextAlertPopup::setLabelColor(const ax::Color32& c)
{
	if (_label) _label->setColor(ax::Color32(c.r, c.g, c.b, _label->getOpacity()));   // ccColor3B: opacity kept
}

void TextAlertPopup::setAlertPosition(const ax::Vec2& frac, const ax::Vec2& off)
{
	if (!_label) return;
	const auto win = ax::Director::getInstance()->getVisibleSize();
	setPosition({frac.x * win.width + _width * 0.5f + off.x, frac.y * win.height + _height * 0.5f + off.y});
}
