#include "SocialCells.h"

#include <cstdio>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SimplePlayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"

USING_NS_AX;

namespace
{
	// Row colours of the friend lists (2.209 FUN_1402126b0: even 0xff2c58a1 = (161,88,44), odd 0xff3e72c2 = (194,114,62)).
	Color32 rowColor(int row)
	{
		return (row & 1) == 0 ? Color32(161, 88, 44, 255) : Color32(194, 114, 62, 255);
	}

	// The row's SimplePlayer icon (GJUserCell::loadFromScore: SimplePlayer::create(1), scale 1, colours from the
	// score's player colours, frame from its icon id and icon type).
	SimplePlayer* createRowIcon(const GJUserScore& user)
	{
		auto icon = SimplePlayer::create(1);
		icon->setScale(1.f);
		icon->setColor(GameToolbox::colorForIdx(user._playerColor));
		icon->setSecondColor(GameToolbox::colorForIdx(user._playerColor2));
		icon->tryEnableCustomGlowColor(user._playerColor3);
		icon->updatePlayerFrame(user._iconID, static_cast<IconType>(user._iconType));
		icon->updateColors();
		return icon;
	}
}

LayerColor* createFriendRowEdges(int row, float width, float height)
{
	return LayerColor::create(rowColor(row), width, height);
}

Node* createSocialListFrame(Node* list, float w, float h)
{
	auto layer = LayerColor::create(Color32(191, 114, 62, 255), w, h);
	auto bottom = Sprite::createWithSpriteFrameName("GJ_commentTop_001.png");
	bottom->setFlippedY(true);
	bottom->setPosition({w * 0.5f, 4.f});
	layer->addChild(bottom, 10);
	auto top = Sprite::createWithSpriteFrameName("GJ_commentTop_001.png");
	top->setPosition({w * 0.5f, h - 4.f});
	layer->addChild(top, 10);
	auto left = Sprite::createWithSpriteFrameName("GJ_commentSide_001.png");
	left->setAnchorPoint({0.f, 0.f});
	left->setPosition({-7.f, 0.f});
	left->setScaleY((h - 5.f) / left->getContentSize().height);
	layer->addChild(left, 9);
	auto right = Sprite::createWithSpriteFrameName("GJ_commentSide_001.png");
	right->setAnchorPoint({1.f, 0.f});
	right->setPosition({w + 7.f, 0.f});
	right->setScaleY(left->getScaleY());
	right->setFlippedX(true);
	layer->addChild(right, 9);
	if (list)
		layer->addChild(list, 6);
	return layer;
}

std::string compactUserCellText(bool following, const std::string& date, const std::string& ago)
{
	char buf[512];
	std::snprintf(buf, sizeof(buf), "%s since <cy>%s</c>\n(%s)", following ? "Following" : "Friends", date.c_str(),
		ago.c_str());
	return buf;
}

// GJUserCell

GJUserCell* GJUserCell::create(const GJUserScore& score, Mode mode, int row, float width, float height)
{
	auto ret = new GJUserCell();
	if (ret && ret->init(score, mode, row, width, height))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GJUserCell::init(const GJUserScore& score, Mode m, int row, float w, float h)
{
	if (!Widget::init())
		return false;
	user = score;
	mode = m;
	setContentSize({w, h});
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	addChild(createFriendRowEdges(row, w, h), -1);
	auto layer = Layer::create();
	addChild(layer);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	layer->addChild(menu, 3);

	// icon at (30, h/2)
	auto icon = createRowIcon(user);
	icon->setPosition({30.f, h * 0.5f});
	layer->addChild(icon, 2);

	// name (menu item = profile button): x = icon.x + 35 + labelWidth / 2
	auto nameLabel = Label::createWithBMFont(bigFont, user._userName);
	GameToolbox::limitLabelWidth(nameLabel, 150.f, 0.8f, 0.f);
	const float nameW = nameLabel->getContentSize().width * nameLabel->getScale();
	auto nameBtn = MenuItemSpriteExtra::create(nameLabel, [this](Node*) {
		if (onViewProfile)
			onViewProfile(user);
	});
	nameBtn->setPosition({30.f + 35.f + nameW * 0.5f, h * 0.5f});
	menu->addChild(nameBtn);

	auto addBtn = [&](Node* sprite, Vec2 pos, float sizeMult, std::function<void()> cb) {
		auto btn = MenuItemSpriteExtra::create(sprite, [cb](Node*) {
			if (cb)
				cb();
		});
		btn->setSizeMult(sizeMult);
		menu->addChild(btn);
		btn->setPosition(pos);
		return btn;
	};

	switch (mode)
	{
		case Mode::Friend:
		{
			auto msg = Sprite::createWithSpriteFrameName("accountBtn_messages_001.png");
			msg->setScale(0.7f);
			addBtn(msg, {w - 60.f, h * 0.5f}, 1.2f, [this] {
				if (onSendMessage)
					onSendMessage(user);
			});
			auto rem = Sprite::createWithSpriteFrameName("accountBtn_removeFriend_001.png");
			rem->setScale(0.7f);
			addBtn(rem, {w - 24.f, h * 0.5f}, 1.2f, [this] {
				if (onRemoveFriend)
					onRemoveFriend(user);
			});
			break;
		}
		case Mode::Blocked:
		case Mode::Sent:
		{
			const bool blocked = mode == Mode::Blocked;
			const char* caption = blocked ? "Unblock" : "Cancel";
			auto btnSprite = ButtonSprite::create(caption, 50, 0, 0.6f, false, bigFont,
				GameToolbox::getTextureString("GJ_button_05.png"), 28.f);
			auto btn = MenuItemSpriteExtra::create(btnSprite, [this, blocked](Node*) {
				if (blocked)
				{
					if (onUnblock)
						onUnblock(user);
				}
				else if (onCancel)
					onCancel(user);
			});
			btn->setSizeMult(1.5f);
			menu->addChild(btn);
			// TODO(decomp): GD places it at (cellW - btnW/2) - 9 using the measured button width; 50 is assumed here.
			btn->setPosition({w - 25.f - 9.f, h * 0.5f});
			break;
		}
		case Mode::Plain:
			break;
	}
	return true;
}

// GJRequestCell

GJRequestCell* GJRequestCell::create(const FriendRequestRow& row, bool selectable, int index, float width,
	float height)
{
	auto ret = new GJRequestCell();
	if (ret && ret->init(row, selectable, index, width, height))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GJRequestCell::init(const FriendRequestRow& r, bool sel, int index, float w, float h)
{
	if (!Widget::init())
		return false;
	row = r;
	selectable = sel;
	setContentSize({w, h});
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	addChild(createFriendRowEdges(index, w, h), -1);
	auto layer = Layer::create();
	addChild(layer);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	layer->addChild(menu, 3);

	float x = 30.f;
	if (selectable)
	{
		// GJ_checkOff / GJ_checkOn toggler at the left edge (GJRequestCell::onToggle)
		// TODO(decomp): toggler position and scale are not verified yet (FUN_140157810).
		auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
		auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
		on->setScale(0.7f);
		off->setScale(0.7f);
		auto toggler = MenuItemToggler::create(off, on, [this](MenuItemToggler* t) {
			selected = !t->isToggled();
			if (onToggle)
				onToggle(row, selected);
		});
		toggler->setPosition({12.f, h * 0.5f});
		menu->addChild(toggler);
		x = 42.f;
	}

	auto icon = createRowIcon(row.user);
	icon->setPosition({x, h * 0.5f});
	layer->addChild(icon, 2);

	auto nameLabel = Label::createWithBMFont(bigFont, row.user._userName);
	GameToolbox::limitLabelWidth(nameLabel, 150.f, 0.8f, 0.f);
	const float nameW = nameLabel->getContentSize().width * nameLabel->getScale();
	auto nameBtn = MenuItemSpriteExtra::create(nameLabel, [this](Node*) {
		if (onViewProfile)
			onViewProfile(row);
	});
	nameBtn->setPosition({x + 35.f + nameW * 0.5f, h * 0.5f + 8.f});
	menu->addChild(nameBtn);

	// request message (chatFont, scale 0.5) and its age (top right)
	if (!row.comment.empty())
	{
		auto msg = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), row.comment);
		msg->setScale(0.5f);
		msg->setAnchorPoint({0.f, 0.5f});
		msg->setPosition({x + 35.f, h * 0.5f - 8.f});
		layer->addChild(msg, 2);
	}
	if (!row.timeAgo.empty())
	{
		auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), row.timeAgo);
		age->setScale(0.5f);
		age->setAnchorPoint({1.f, 0.5f});
		age->setPosition({w - 10.f, h - 8.f});
		layer->addChild(age, 2);
	}

	// view-request button (accountBtn_requests) on the right edge
	// TODO(decomp): exact right-edge positions of the request buttons are not verified yet.
	auto viewSpr = Sprite::createWithSpriteFrameName("accountBtn_requests_001.png");
	viewSpr->setScale(0.7f);
	auto viewBtn = MenuItemSpriteExtra::create(viewSpr, [this](Node*) {
		if (onViewRequest)
			onViewRequest(row);
	});
	viewBtn->setSizeMult(1.2f);
	menu->addChild(viewBtn);
	viewBtn->setPosition({w - 24.f, h * 0.5f});

	if (row.isNew)
	{
		auto newLbl = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "New!");
		newLbl->setScale(0.5f);
		newLbl->setPosition({nameBtn->getPosition().x + nameW * 0.5f + 10.f, h * 0.5f + 8.f});
		layer->addChild(newLbl, 4);
	}
	return true;
}

void GJRequestCell::setSelected(bool on)
{
	selected = on;
}
