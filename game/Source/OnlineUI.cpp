#include "OnlineUI.h"

#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "GameManager.h"
#include "PopupLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "GDTextInput.h"
#include "SimplePlayer.h"
#include "GJRobotSprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/SpriteFrameCache.h"
#include <fmt/format.h>
#include "axmol/scene/Scene.h"

USING_NS_AX;

float OnlineUI::screenLeft() { return Director::getInstance()->getVisibleOrigin().x; }
float OnlineUI::screenBottom() { return Director::getInstance()->getVisibleOrigin().y; }
float OnlineUI::screenRight() { return screenLeft() + Director::getInstance()->getVisibleSize().width; }
float OnlineUI::screenTop() { return screenBottom() + Director::getInstance()->getVisibleSize().height; }

Sprite* OnlineUI::addBackground(Node* parent, int gradientZ)
{
	const auto win = Director::getInstance()->getCanvasSize();
	auto bg = Sprite::create("GJ_gradientBG.png");
	bg->setStretchEnabled(false);
	bg->setAnchorPoint({0.f, 0.f});
	parent->addChild(bg, gradientZ);
	bg->setScaleX((win.width + 10.f) / bg->getContentSize().width);
	bg->setScaleY((win.height + 10.f) / bg->getContentSize().height);
	bg->setPosition({-5.f, -5.f});
	bg->setColor({0, 102, 255});

	auto left = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	left->setAnchorPoint({0.f, 0.f});
	left->setPosition({screenLeft() - 1.f, screenBottom() - 1.f});
	parent->addChild(left, 1);

	auto right = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	right->setAnchorPoint({1.f, 0.f});
	right->setPosition({screenRight() + 1.f, screenBottom() - 1.f});
	right->setFlippedX(true);
	parent->addChild(right, 1);
	return bg;
}

MenuItemSpriteExtra* OnlineUI::item(Node* sprite, std::function<void(Node*)> callback)
{
	auto it = MenuItemSpriteExtra::create(sprite, callback);
	fitItemToScaledSprite(it);
	return it;
}

MenuItemSpriteExtra* OnlineUI::item(std::string_view frame, std::function<void(Node*)> callback)
{
	return item(Sprite::createWithSpriteFrameName(frame), callback);
}

Node* OnlineUI::createPlayerIcon(int iconType, int iconID, int color1, int color2, bool glow)
{
	// GD's cells (CommentCell :135164, ...) build a SimplePlayer: updatePlayerFrame(icon, iconType), setColors,
	// m_hasGlowOutline = glow, updateColors; centred on the icon (contentSize 0).
	auto player = SimplePlayer::create(1);
	player->updatePlayerFrame(iconID, static_cast<IconType>(iconType));
	player->setColors(GameToolbox::colorForIdx(color1), GameToolbox::colorForIdx(color2));
	player->m_hasGlowOutline = glow;
	player->updateColors();
	return player;
}

Vec2 OnlineUI::toMenu(Menu* menu, Vec2 world)
{
	return menu->convertToNodeSpace(world);
}

void OnlineUI::alignItemsHorisontally(const std::vector<Node*>& items, float padding, Vec2 origin)
{
	if (items.empty())
		return;
	float total = (items.size() - 1) * padding;
	for (auto n : items)
		total += n->getContentSize().width * n->getScaleX();
	float x = -total * 0.5f;
	for (auto n : items)
	{
		const float w = n->getContentSize().width * n->getScaleX();
		n->setPosition(origin + Vec2(x + w * 0.5f, 0.f));
		x += w + padding;
	}
}

bool OnlineUI::isPopupOpen()
{
	auto scene = Director::getInstance()->getRunningScene();
	if (!scene)
		return false;
	for (auto c : scene->getChildren())
		if (dynamic_cast<PopupLayer*>(c))
			return true;
	return false;
}

bool OnlineUI::getBoolForKey(const std::string& key) { return GameManager::getInstance()->get<int>("glm_" + key) != 0; }
int OnlineUI::getIntForKey(const std::string& key) { return GameManager::getInstance()->get<int>("glm_" + key); }

void OnlineUI::setBoolForKey(bool value, const std::string& key) { setIntForKey(value ? 1 : 0, key); }

void OnlineUI::setIntForKey(int value, const std::string& key)
{
	auto gm = GameManager::getInstance();
	if (gm->get<int>("glm_" + key) == value)
		return;
	gm->set<int>("glm_" + key, value);
	gm->save();
}

GDTextInput* OnlineUI::textField(float width, float height, std::string_view placeholder, int charLimit)
{
	auto input = GDTextInput::create(width, height, placeholder, "chatFont.fnt");
	input->setMaxLabelScale(0.7f);
	input->setMaxLabelWidth(width - 8.f);
	input->setCharLimit(charLimit);
	input->setLabelPlaceholderColor(ax::Color32(195, 108, 65, 255));
	input->setLabelPlaceholderScale(0.7f);
	return input;
}
