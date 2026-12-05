#include "AchievementCell.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
#include <fmt/format.h>

#include "AchievementManager.h"
#include "GJItemIcon.h"
#include "TextArea.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/RenderView.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

AchievementCell* AchievementCell::create(const AchievementManager::Achievement& achievement, int row, float width,
										 float height)
{
	auto cell = new (std::nothrow) AchievementCell();
	if (cell && cell->init(achievement, row, width, height))
	{
		cell->autorelease();
		return cell;
	}
	AX_SAFE_DELETE(cell);
	return nullptr;
}

// the icon names split at '_' (CCString componentsSeparatedByString)
static std::vector<std::string> splitIcon(const std::string& s)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (true)
	{
		const size_t at = s.find('_', start);
		if (at == std::string::npos)
		{
			if (start < s.size())
				parts.push_back(s.substr(start));
			break;
		}
		parts.push_back(s.substr(start, at - start));
		start = at + 1;
	}
	return parts;
}

bool AchievementCell::init(const AchievementManager::Achievement& a, int row, float w, float h)
{
	if (!ui::Widget::init())
		return false;
	setContentSize({w, h});

	// CustomListView row colours (type 3): (161,88,44) / (194,114,62)
	const Color32 bg = (row & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255);
	addChild(LayerColor::create(bg, w, h), -1);

	auto layer = Node::create();   // TableViewCell m_mainLayer
	addChild(layer);

	const int percent = AchievementManager::percentForAchievement(a.identifier);
	Node* icon = nullptr;
	float yOffset = 0.f;
	if (percent < 100)
	{
		auto square = Sprite::createWithSpriteFrameName("playerSquare_001.png");
		auto lock = Sprite::createWithSpriteFrameName("GJ_lock_001.png");
		square->addChild(lock);
		lock->setPosition(square->getTextureRect().size.width * 0.5f, square->getTextureRect().size.height * 0.5f);
		square->setColor(Color32(175, 175, 175, 255));
		icon = square;
	}
	else
	{
		const auto parts = splitIcon(a.icon);
		if (parts.size() >= 2)
		{
			const std::string& t = parts[0];
			const int id = std::atoi(parts[1].c_str());
			int type = 1;
			if (t == "ship") type = 4;
			else if (t == "ball") type = 5;
			else if (t == "bird") type = 6, yOffset = -5.f;
			else if (t == "dart") type = 7;
			else if (t == "robot") type = 8;
			else if (t == "spider") type = 9;
			else if (t == "death") type = 11;
			else if (t == "special") type = 10;
			else if (t == "swing") type = 13;
			else if (t == "jetpack") type = 14;
			else if (t == "shipstreak") type = 15;
			else if (t == "color") type = 2;
			else if (t == "color2") type = 3;
			icon = GJItemIcon::create(type, id, Color32(175, 175, 175, 255), Color32(255, 255, 255, 255), false, false, false);
			if (icon)
				icon->setAnchorPoint({0.5f, 0.5f});   // (GD's GJItemIcon is a CCSprite: centred)
		}
	}
	if (!icon)
		icon = Sprite::createWithSpriteFrameName("GJ_achImage_001.png");
	icon->setPosition(35.f, h * 0.5f + yOffset);
	layer->addChild(icon);
	icon->setScale(1.f);

	auto textNode = Node::create();
	layer->addChild(textNode);
	textNode->setPosition(icon->getPositionX() + 32.f, h * 0.5f);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), a.title);
	textNode->addChild(title);
	title->setAnchorPoint({0.f, 0.5f});
	title->setScale(0.7f);
	if (title->getContentSize().width > 200.f)
		title->setScale(200.f / title->getContentSize().width);
	title->setScale(std::fmin(0.7f, title->getScale()));

	// TextArea(" ", chatFont, 1, 209, (0,1), 20), m_height = 16, then setString: laid out at 16 a line
	const char* desc = percent < 100 ? a.unachievedDescription : a.achievedDescription;
	auto text = TextArea::create(desc, "chatFont.fnt", 1.f, 209.f, {0.f, 1.f}, 16.f);
	textNode->addChild(text);
	text->setAnchorPoint({0.f, 0.5f});
	text->setPosition(0.f, 5.f);

	const float titleH = title->getContentSize().height;
	const float textH = text->getContentSize().height + 17.f;
	const float mid = (textH + titleH) * 0.5f;
	title->setPosition(0.f, (mid - titleH * 0.5f) + 3.f + 2.f);
	text->setPosition(0.f, (16.f - (mid - textH * 0.5f)) - 2.f);

	if (percent > 0 && percent < 100)
	{
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::format("{}%", percent));
		layer->addChild(label, 10);
		label->setScale(0.6f);
		label->setPosition(icon->getPosition() + Vec2(0.f, -25.f));
	}
	else if (percent >= 100)
	{
		auto done = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
		done->setAnchorPoint({0.f, 0.5f});
		layer->addChild(done);
		done->setScale(0.8f);
		done->setPosition(w - 40.f, h * 0.5f);
	}

	// draw (0x1487a0): 2 px black (alpha 75) lines along the top and bottom edges
	auto lines = DrawNode::create();
	const Color lineColor(Color32(0, 0, 0, 75));
	float px = 1.f;   // one framebuffer pixel in points (glLineWidth is in pixels)
	if (auto view = Director::getInstance()->getRenderView())
		px = 1.f / std::max(0.01f, view->getScaleY());
	lines->drawLine({1.f, h}, {w - 1.f, h}, lineColor, px, DrawNode::EndType::Butt, DrawNode::EndType::Butt);
	lines->drawLine({1.f, 0.f}, {w - 1.f, 0.f}, lineColor, px, DrawNode::EndType::Butt, DrawNode::EndType::Butt);
	addChild(lines, 5);
	return true;
}
