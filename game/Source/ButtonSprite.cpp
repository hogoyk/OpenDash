#include "ButtonSprite.h"

#include <algorithm>

#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Label.h"
#include "axmol/ui/Scale9Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
	// the 40x40 cap rect and the 16x16 starting size GD gives every Scale9Sprite background
	ui::Scale9Sprite* makeScale9BG(std::string_view file)
	{
		auto* bg = ui::Scale9Sprite::create(file, Rect(0, 0, 40, 40));
		bg->setContentSize(Size(16, 16));
		return bg;
	}

	// GD: when the parent is a CCMenuItemSpriteExtra (RTDynamicCast) it takes this sprite's size and the sprite
	// moves to the middle of it
	void fitParentItem(Sprite* self)
	{
		auto* item = dynamic_cast<MenuItemSpriteExtra*>(self->getParent());
		if (!item)
			return;
		const Size size = self->getContentSize();
		item->setContentSize(size);
		self->setPosition(size.width * 0.5f, size.height * 0.5f);
	}
}

// ButtonSprite::create @ 0x42be0
ButtonSprite* ButtonSprite::create(std::string_view caption, int width, int minWidth, float scale, bool absoluteWidth, std::string_view font, std::string_view texture, float height)
{
	auto* btn = new ButtonSprite();
	if (btn->initWithText(caption, width, minWidth, scale, absoluteWidth, font, texture, height))
	{
		btn->autorelease();
		return btn;
	}
	delete btn;
	return nullptr;
}

// ButtonSprite::create @ 0x428a0
ButtonSprite* ButtonSprite::create(Sprite* iconSprite, int width, int minWidth, float height, float scale, bool absoluteWidth, std::string_view texture, bool dontUseScale9)
{
	auto* btn = new ButtonSprite();
	if (btn->initWithSprite(iconSprite, width, minWidth, height, scale, absoluteWidth, texture, dontUseScale9))
	{
		btn->autorelease();
		return btn;
	}
	delete btn;
	return nullptr;
}

// GD's inline create(caption, width, minWidth, scale): goldFont on GJ_button_01, not absolute, height 0
ButtonSprite* ButtonSprite::create(std::string_view caption, int width, float minWidth, float scale)
{
	return create(caption, width, (int)minWidth, scale, false,
		GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
}

ButtonSprite* ButtonSprite::create(std::string_view caption)
{
	return create(caption, 0, 0.f, 1.f);
}

// ButtonSprite::init @ 0x42cb0
bool ButtonSprite::initWithText(std::string_view caption, int width, int minWidth, float scale, bool absoluteWidth, std::string_view font, std::string_view texture, float height)
{
	if (!Sprite::init())
		return false;

	m_mode = 1;
	m_width = (float)width;
	m_minWidth = (float)minWidth;
	m_scale = scale;
	m_absolute = absoluteWidth;
	m_height = height;

	// bigFont labels sit one pixel to the left
	const bool bigFont = font == "bigFont.fnt" || font == GameToolbox::getTextureString("bigFont.fnt");
	m_textOffset = Vec2(bigFont ? -1.f : 0.f, 2.f);

	m_label = Label::createWithBMFont(font, "");
	addChild(m_label, 1);

	m_BGSprite = makeScale9BG(texture);
	addChild(m_BGSprite, 0);

	setString(caption);
	return true;
}

// ButtonSprite::init @ 0x42960 (it drops the minWidth and absolute arguments: the width is always the given one)
bool ButtonSprite::initWithSprite(Sprite* iconSprite, int width, int minWidth, float height, float scale, bool absoluteWidth, std::string_view texture, bool dontUseScale9)
{
	if (!Sprite::init())
		return false;

	m_mode = 0;
	m_minWidth = 0.f;
	m_absolute = true;
	m_width = (float)width;
	m_scale = scale;
	m_height = 0.f;
	m_subSprite = iconSprite;
	addChild(m_subSprite, 1);

	if (dontUseScale9)
	{
		m_subBGSprite = Sprite::create(texture);
		addChild(m_subBGSprite, 0);
	}
	else
	{
		m_BGSprite = makeScale9BG(texture);
		addChild(m_BGSprite, 0);
	}

	// fit the top sprite into width x height, then cap it at the requested scale
	const Size topSize = m_subSprite->getContentSize();
	if (m_width > 0.f && topSize.width > m_width)
		m_subSprite->setScale(m_width / topSize.width);
	if (height > 0.f && topSize.height > height)
	{
		const float fit = height / topSize.height;
		if (m_subSprite->getScale() > fit)
			m_subSprite->setScale(fit);
	}
	m_subSprite->setScale(std::min(m_subSprite->getScale(), m_scale));

	updateSpriteBGSize();
	return true;
}

// ButtonSprite::updateBGImage @ 0x42fc0
void ButtonSprite::updateBGImage(std::string_view file)
{
	if (m_BGSprite)
	{
		m_BGSprite->removeFromParent();
		m_BGSprite = makeScale9BG(file);
		addChild(m_BGSprite, 0);

		if (m_mode == 1)
			setString(std::string(m_caption));
		else
			updateSpriteBGSize();
	}
	else if (m_subBGSprite)
	{
		m_subBGSprite->setTexture(Director::getInstance()->getTextureCache()->addImage(file));
	}
}

// ButtonSprite::setString @ 0x43550 (text buttons only)
void ButtonSprite::setString(std::string_view str)
{
	if (m_mode != 1)
		return;

	m_label->setScale(1.f);
	m_label->setString(str);
	m_caption = str;

	const float textWidth = m_label->getContentSize().width;
	if (m_width > 0.f && textWidth > m_width)
		m_label->setScale(m_width / textWidth);
	m_label->setScale(std::min(m_label->getScale(), m_scale));

	// background: 16 wider than the locked width, or than the label when that is wider than the minimum
	const float bodyWidth = m_absolute ? m_width : std::max(m_minWidth, textWidth * m_label->getScale());
	const float bodyHeight = m_height != 0.f ? m_height : m_label->getContentSize().height + 4.f;
	m_BGSprite->setContentSize(Size(bodyWidth + 16.f, bodyHeight));
	setContentSize(m_BGSprite->getContentSize());

	const Size size = getContentSize();
	m_label->setPosition(size.width * 0.5f + m_textOffset.x, size.height * 0.5f + m_textOffset.y);
	m_BGSprite->setPosition(size.width * 0.5f, size.height * 0.5f);
	fitParentItem(this);

	m_label->setScale(m_label->getScale() * m_labelScaleMult);
}

// GD inlines the colour change at its call sites (2.206 ButtonSprite::setColor): label, top sprite, then the
// scale9 background or else the plain one
void ButtonSprite::setColor(Color32 color)
{
	if (m_label)
		m_label->setColor(color);
	if (m_subSprite)
		m_subSprite->setColor(color);
	if (m_BGSprite)
		m_BGSprite->setColor(color);
	else if (m_subBGSprite)
		m_subBGSprite->setColor(color);
}

// ButtonSprite::updateSpriteBGSize @ 0x430e0
void ButtonSprite::updateSpriteBGSize()
{
	Size size;
	if (m_BGSprite)
	{
		const float topScale = m_subSprite->getScale();
		const Size topSize = m_subSprite->getContentSize();
		const float bodyWidth = m_absolute ? m_width : std::max(m_minWidth, topSize.width * topScale);
		float bodyHeight = std::max(40.f, topSize.height * topScale + 8.f);
		if (m_height != 0.f)
			bodyHeight = m_height;
		m_BGSprite->setContentSize(Size(bodyWidth + 8.f, bodyHeight));
		size = m_BGSprite->getContentSize();
	}
	else if (m_subBGSprite)
	{
		size = m_subBGSprite->getContentSize();
	}
	setContentSize(size);

	// the top sprite sits 2 above the middle, plus its own offset
	m_subSprite->setPosition(size.width * 0.5f + m_spritePosition.x, size.height * 0.5f + 2.f + m_spritePosition.y);

	if (m_BGSprite)
		m_BGSprite->setPosition(size.width * 0.5f, size.height * 0.5f);
	else if (m_subBGSprite)
		m_subBGSprite->setPosition(size.width * 0.5f, size.height * 0.5f);

	fitParentItem(this);
}

void ButtonSprite::setBackgroundColor(Color32 c)
{
	if (m_subBGSprite)
		m_subBGSprite->setColor(c);
	else if (m_BGSprite)
		m_BGSprite->setColor(c);
}
