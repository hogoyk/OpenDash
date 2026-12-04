#include "InboxCells.h"

#include <algorithm>
#include <new>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJChestSprite.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "SocialCells.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

// GJMessageCell

GJMessageCell* GJMessageCell::create(const GJUserMessage& msg, int index, float width, float height)
{
	auto ret = new (std::nothrow) GJMessageCell();
	if (ret && ret->init(msg, index, width, height))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GJMessageCell::loadFromMessage (2.209 0x15b570): a 340 x 50 cell (list type 17). The menu coordinates are menu-local
// (GD converts the cell point into the menu's space).
bool GJMessageCell::init(const GJUserMessage& msg, int index, float w, float h)
{
	if (!ui::Widget::init())
		return false;
	message = msg;
	setContentSize({w, h});
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");
	const std::string chatFont = GameToolbox::getTextureString("chatFont.fnt");

	addChild(createFriendRowEdges(index, w, h), -1);
	auto layer = Layer::create();   // GD +0x220
	addChild(layer);

	// subject: bigFont, anchor (0, 0.5), scale 1, (38, h/2 + 14), limit 180 @0.5
	const std::string subject = message.subject.empty() ? std::string(" ") : message.subject;
	auto subjectLabel = Label::createWithBMFont(bigFont, subject);
	subjectLabel->setAnchorPoint({0.f, 0.5f});
	subjectLabel->setScale(1.f);
	subjectLabel->setPosition({38.f, h * 0.5f + 14.f});
	GameToolbox::limitLabelWidth(subjectLabel, 180.f, 0.5f, 0.f);
	layer->addChild(subjectLabel);
	const float subjectX = subjectLabel->getPositionX();
	const float subjectY = subjectLabel->getPositionY();

	// View (GJ_button_01, 50 x 25, scale 0.6, size mult 1.1): the menu sits at (w - viewW/2 - 45, h/2)
	auto viewSpr = ButtonSprite::create("View", 50, 0, 0.6f, false, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
	auto viewBtn = MenuItemSpriteExtra::create(viewSpr, [this](Node*) {
		if (onView)
			onView(message);
	});
	viewBtn->setSizeMult(1.1f);
	auto menu = GDMenu::create();
	menu->addChild(viewBtn);
	layer->addChild(menu);
	const float menuX = w - viewSpr->getContentSize().width * 0.5f - 45.f;
	const float menuY = h * 0.5f;
	menu->setPosition({menuX, menuY});
	// cell-local point -> menu-local (the menu is not rotated or scaled)
	auto local = [menuX, menuY](float x, float y) { return Vec2(x - menuX, y - menuY); };

	// delete: "X" (0x735fb4) ButtonSprite (GJ_button_06, width 50, scale 0.6, height 31.25), sprite scale 0.8, label
	// nudged (1.5, -0.5), size mult 1.1, at (w - 22, h/2)
	auto delSpr = ButtonSprite::create("X", 50, 0, 0.6f, false, bigFont, GameToolbox::getTextureString("GJ_button_06.png"), 31.25f);
	delSpr->setScale(0.8f);
	auto delBtn = MenuItemSpriteExtra::create(delSpr, [this](Node*) {
		if (onDelete)
			onDelete(message);
	});
	delBtn->setSizeMult(1.1f);
	menu->addChild(delBtn);
	delBtn->setPosition(local(w - 22.f, h * 0.5f));

	// "From: name" / "To: name" (goldFont, limit 140 @0.5): a menu item, at subject + (w/2 + 1, -15)
	const std::string who = std::string(message.isSender ? "To: " : "From: ") + message.userName;
	auto whoLabel = Label::createWithBMFont(goldFont, who);
	whoLabel->setScale(1.f);
	GameToolbox::limitLabelWidth(whoLabel, 140.f, 0.5f, 0.f);
	auto whoBtn = OnlineUI::item(whoLabel, [this](Node*) {
		if (onViewProfile)
			onViewProfile(message);
	});
	menu->addChild(whoBtn);
	whoBtn->setPosition(local(subjectX + whoLabel->getContentSize().width * whoLabel->getScaleX() * 0.5f + 1.f, subjectY - 15.f));

	// selection toggler (GJ_checkOff / GJ_checkOn, scale 0.7, sub-item size mult 1.2) at (20, h/2)
	auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	on->setScale(0.7f);
	off->setScale(0.7f);
	auto toggler = MenuItemToggler::create(off, on, [this](MenuItemToggler* t) {
		selected = !t->isToggled();
		if (onToggle)
			onToggle(message, selected);
	});
	toggler->setSizeMult(1.2f);
	menu->addChild(toggler);
	toggler->setPosition(local(20.f, h * 0.5f));

	// "<age> ago" (chatFont, scale 0.5, opacity 125) at (subject.x + 3, 10), anchor left
	if (!message.age.empty())
	{
		auto age = Label::createWithBMFont(chatFont, message.age + " ago");
		age->setAnchorPoint({0.f, 0.5f});
		age->setScale(0.5f);
		age->setOpacity(125);
		age->setPosition({subjectX + 3.f, 10.f});
		layer->addChild(age, 1);
	}

	// unread mark "!" (bigFont, scale 0.5, opacity 100, z 10): unread and not sent by us
	if (!message.isRead && !message.isSender)
	{
		auto mark = Label::createWithBMFont(bigFont, "!");
		mark->setAnchorPoint({0.f, 0.5f});
		mark->setScale(0.5f);
		mark->setOpacity(100);
		mark->setPosition({subjectX + subjectLabel->getContentSize().width * subjectLabel->getScaleX() + 5.f, subjectY});
		layer->addChild(mark, 10);
	}
	return true;
}

void GJMessageCell::setSelected(bool on)
{
	selected = on;
}

// GJNotificationCell

GJNotificationCell* GJNotificationCell::create(const GJNotification& n, int index, float width, float height)
{
	auto ret = new (std::nothrow) GJNotificationCell();
	if (ret && ret->init(n, index, width, height))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GJNotificationCell::init / loadFromNotification (2.209 0x1598a0): a 340 x 40 cell (list type 0x28). TODO(decomp): second body
// branch (FUN_1401598a0 == 1, no reward), chest "unlocked" state, FUN_14015b1b0 reward click, FUN_14015ac70 mute confirm, icon fit.
bool GJNotificationCell::init(const GJNotification& n, int index, float w, float h)
{
	if (!ui::Widget::init())
		return false;
	notification = n;
	setContentSize({w, h});
	addChild(createFriendRowEdges(index, w, h), -1);
	auto layer = Layer::create();
	addChild(layer);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	layer->addChild(menu, 2);

	const bool bVar2 = n.key9 >= 1 && n.key8 != 0;
	const bool bVar3 = n.key13 > 0 || bVar2;
	const float textW = (w - 36.f) - ((bVar3 ? 70.f : 14.f) + (n.key15 > 0 ? 32.f : 0.f));

	// title: key 4 (+0x60) in bigFont, fitted to textW - 60
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), n.text);
	GameToolbox::limitLabelWidth(title, textW - 60.f, 0.5f, 0.2f);
	title->setAnchorPoint({0.f, 0.5f});
	title->setPosition({36.f, h - 12.f});
	layer->addChild(title, 1);

	// age: "%s ago" (key 6), placed after the title's displayed width
	auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), n.age + " ago");
	age->setAnchorPoint({0.f, 0.5f});
	age->setScale(0.5f);
	age->setColor(Color32(0, 0, 0));
	age->setOpacity(150);
	age->setPosition({36.f + 6.f + title->getContentSize().width * title->getScaleX(), h - 13.f});
	layer->addChild(age, 1);

	// body: key 5 (+0x80), two copies (the second one is black at opacity 100, half a pixel down-right)
	for (int i = 0; i < 2; i++)
	{
		auto body = TextArea::create(n.text2, "chatFont.fnt", 1.f, textW / 0.54f, {0.f, 1.f}, 20.f);
		body->setPosition({36.f + 0.5f * i, h - 25.f - 0.5f * i});
		if (i == 1)
		{
			for (auto* line : body->getLines())
			{
				line->setColor(Color32(0, 0, 0));
				line->setOpacity(100);
			}
		}
		layer->addChild(body);
	}

	// icon by notification type (FUN_1401597f0 names + "_001.png")
	const std::string icon = std::string(GJNotification::iconName(n.type)) + "_001.png";
	if (auto spr = Sprite::createWithSpriteFrameName(icon))
	{
		const float maxSize = std::max(spr->getContentSize().width, spr->getContentSize().height);
		spr->setScale(maxSize > 18.f ? std::min(1.22f, 18.f / maxSize) : 1.22f);
		spr->setPosition({18.f, h - 19.f});
		layer->addChild(spr, 1);
	}

	// reward ball (flag7 = key 7 at +0xc0)
	if (n.flag7)
	{
		auto ball = Sprite::createWithSpriteFrameName("d_ball_01_001.png");
		ball->setColor(Color32(0, 255, 0));
		ball->setScale(0.214f);
		ball->setPosition({6.f, h - 10.f});
		layer->addChild(ball, 10);
	}

	if (n.key13 < 1)
	{
		// "View" (claim) button: shown for bVar2 only
		if (bVar2)
		{
			auto btn = ButtonSprite::create("View", 50, 0, 0.6f, false, GameToolbox::getTextureString("goldFont.fnt"),
				GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
			auto item = MenuItemSpriteExtra::create(btn, [this](Node*) {
				if (onClaim)
					onClaim(notification);
			});
			item->setScale(0.8f);
			item->setSizeMult(1.1f);
			item->setPosition({w - 34.f, h * 0.5f});
			menu->addChild(item);
		}
	}
	else
	{
		// chest reward (key 14 = +0xfc chest id, at least 1), 23.4 x 18.72 item
		auto chest = GJChestSprite::create(n.key14 > 0 ? n.key14 : 1);
		chest->switchState(2, true);
		chest->setScale(0.234f);
		auto item = MenuItemSpriteExtra::create(chest, [this](Node*) {
			if (onClaim)
				onClaim(notification);
		});
		item->setContentSize({23.4f, 18.72f});
		item->setPosition({w - 34.f, h * 0.5f});
		menu->addChild(item);
	}
	return true;
}
