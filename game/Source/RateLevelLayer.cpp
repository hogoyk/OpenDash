#include "RateLevelLayer.h"

#include <fmt/format.h>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

RateLevelLayer* RateLevelLayer::create(int levelID)
{
	auto* layer = new RateLevelLayer();
	if (layer->init(levelID))
	{
		layer->autorelease();
		return layer;
	}
	delete layer;
	return nullptr;
}

// RateLevelLayer::init @ 0x55dc40
bool RateLevelLayer::init(int levelID)
{
	if (!PopupLayer::init())
		return false;
	_shade = 75;   // FLAlertLayer::init(75)
	m_levelID = levelID;

	const Vec2 view = Director::getInstance()->getVisibleSize();
	const float midX = view.x * 0.5f;
	const float midY = view.y * 0.5f;

	auto* panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize(Size(360, 180));
	_mainLayer->addChild(panel, -1);
	panel->setPosition(midX, midY);

	auto* title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Rate Difficulty");
	title->setPosition(midX, midY + 90.f - 20.f);
	_mainLayer->addChild(title);

	// rating 0 is the auto face, 1..6 the difficulty faces
	auto* menu = GDMenu::create();
	_buttonMenu = menu;
	_mainLayer->addChild(menu, 10);

	Vector<Node*> row;
	for (int rating = 0; rating <= 6; rating++)
	{
		const std::string frame = rating == 0 ? "difficulty_auto_btn_001.png" : fmt::format("difficulty_{:02d}_btn_001.png", rating);
		auto* face = Sprite::createWithSpriteFrameName(frame);
		m_difficulties.pushBack(face);

		auto* item = MenuItemSpriteExtra::create(face, [this](Node* sender) { selectRating(sender); });
		item->setTag(rating);
		menu->addChild(item);
		row.pushBack(item);
	}
	GameToolbox::alignItemsHorizontally(row, 16.f, menu->convertToNodeSpace(Vec2(midX, midY)));
	row.clear();

	auto* cancel = MenuItemSpriteExtra::create(ButtonSprite::create("Cancel"), [this](Node* sender) { onClose(sender); });
	menu->addChild(cancel);
	row.pushBack(cancel);

	m_submitButton = MenuItemSpriteExtra::create(ButtonSprite::create("Submit"), [this](Node* sender) { onRate(sender); });
	menu->addChild(m_submitButton);
	row.pushBack(m_submitButton);
	GameToolbox::alignItemsHorizontally(row, 15.f, menu->convertToNodeSpace(Vec2(midX, midY - 90.f + 25.f)));

	selectRating(nullptr);
	return true;
}

// RateLevelLayer::selectRating @ 0x55e160: the picked face is lit, the others and (until one is picked) Submit are greyed
void RateLevelLayer::selectRating(Node* sender)
{
	m_levelRate = sender ? sender->getTag() : -1;

	for (int i = 0; i < (int)m_difficulties.size(); i++)
		m_difficulties.at(i)->setColor(m_levelRate == i ? Color32(255, 255, 255) : Color32(125, 125, 125));

	const Color32 submitColor = m_levelRate == -1 ? Color32(166, 166, 166) : Color32(255, 255, 255);
	static_cast<ButtonSprite*>(m_submitButton->getNormalImage())->setColor(submitColor);
}

// RateLevelLayer::onRate @ 0x55e2b0: only once a face is picked
void RateLevelLayer::onRate(Node*)
{
	if (m_levelRate == -1)
		return;
	close();
	if (m_delegate)
		m_delegate->rateLevelClosed();
}

// RateLevelLayer::onClose @ 0x55e300
void RateLevelLayer::onClose(Node*)
{
	close();
	if (m_delegate)
		m_delegate->rateLevelClosed();
}

// RateLevelLayer::keyBackClicked @ 0x55e340
void RateLevelLayer::onKeyBack()
{
	onClose(nullptr);
}
