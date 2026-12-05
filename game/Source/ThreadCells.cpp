#include "ThreadCells.h"

#include <algorithm>
#include <fmt/format.h>
#include <new>

#include "EmoteSprite.h"
#include "GDMenu.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "ProfilePage.h"
#include "SimplePlayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/enums.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

GJThreadCell* GJThreadCell::create(const GJMessageThread& t, float width, float height, int row)
{
	auto ret = new (std::nothrow) GJThreadCell();
	if (ret && ret->init(t, width, height, row))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// FUN_1401582a0 (2.209): see the header for every value
bool GJThreadCell::init(const GJMessageThread& t, float w, float h, int row)
{
	if (!ui::Widget::init())
		return false;
	thread = t;
	setContentSize({w, h});

	// list row background (CustomListView zebra)
	auto bg = LayerColor::create((row & 1) ? Color32(161, 88, 44, 255) : Color32(194, 114, 62, 255), w, h);
	addChild(bg, -1);

	auto layer = Node::create();   // GD +0x220: the cell's layer
	addChild(layer, 0);
	auto menu = GDMenu::create();  // GD +0x218 menu at the layer origin
	menu->setPosition(Vec2::zero);
	addChild(menu, 1);

	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");
	const std::string chatFont = GameToolbox::getTextureString("chatFont.fnt");

	if (t.isPinned)
	{
		auto star = Sprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
		star->setScale(0.35f);
		star->setPosition({7.f, h - 7.f});
		layer->addChild(star);
	}

	// icon at (22, h/2), z 1
	if (!t.isDM)
	{
		// group icon = the emote named by +0x120 (default "na"), fitted to 1.0 * 13.5 * 1.2 (FUN_14007f090)
		EmoteSprite* emote = EmoteSprite::createByName(t.groupEmote.empty() ? "na" : t.groupEmote);
		if (!emote) emote = EmoteSprite::createByName("na");
		if (emote)
		{
			const float target = 1.0f * 13.5f * 1.2f;
			const Size cs = emote->getContentSize();
			if (cs.height > 0.f)
				emote->setScale(target / cs.height * (emote->getInfo() ? emote->getInfo()->factor : 1.f));
			emote->setPosition({22.f, h * 0.5f});
			layer->addChild(emote, 1);
		}
	}
	else if (t.hasExtra && t.ownerID > 0)
	{
		// DM partner icon: SimplePlayer(1) 0.5, colours (+0x170 / +0x174), glow colour +0x178, glow +0x180 == 2,
		// frame +0x16c (>= 1) of type +0x17c
		auto icon = SimplePlayer::create(1);
		icon->setScale(0.5f);
		icon->setColor(GameToolbox::colorForIdx(t.extra[1]));
		icon->setSecondColor(GameToolbox::colorForIdx(t.extra[2]));
		icon->tryEnableCustomGlowColor(t.extra[3]);
		icon->m_hasGlowOutline = t.extra[5] == 2;
		icon->updatePlayerFrame(std::max(1, t.extra[0]), static_cast<IconType>(t.extra[4]));
		icon->updateColors();
		icon->setPosition({22.f, h * 0.5f});
		layer->addChild(icon, 1);
	}

	// name: DM +0x40 goldFont / group +0x60 bigFont, limitLabelWidth((DM 150 : 120) - 26, 0.5, 0.2), anchor (0,0.5) at (38, h/2)
	auto name = Label::createWithBMFont(t.isDM ? goldFont : bigFont, t.isDM ? t.name : t.title);
	GameToolbox::limitLabelWidth(name, (t.isDM ? 150.f : 120.f) - 26.f, 0.5f, 0.2f);
	name->setAnchorPoint({0.f, 0.5f});
	const float nameW = name->getContentSize().width * name->getScale();
	float x = 38.f;
	if (!t.isDM || t.ownerID < 1)
	{
		name->setPosition({x, h * 0.5f});
		layer->addChild(name);
	}
	else
	{
		// the partner's name opens their profile (size mult 1.4); the item sits at the label's centre
		const int accountID = t.ownerID;
		name->setAnchorPoint({0.5f, 0.5f});
		auto item = MenuItemSpriteExtra::create(name, [accountID](Node*) { ProfilePage::create(accountID, false)->show(); });
		item->setSizeMult(1.4f);
		menu->addChild(item);
		item->setPosition({x + nameW * 0.5f, h * 0.5f});
	}
	x += nameW + 6.f;

	// group: the description (i) button (InfoAlertButton(+0x60, +0x100 or "No description", 0.4), size mult 1.5)
	if (!t.isDM)
	{
		auto info = InfoAlertButton::create(t.title, t.groupDescription.empty() ? std::string("No description") : t.groupDescription, 0.4f);
		info->setSizeMult(1.5f);
		menu->addChild(info);
		info->setPosition({x + 7.f, h * 0.5f});
		x += 20.f;
	}

	// "pending" (255,200,80) / "removed" (255,90,90) chatFont 0.45, anchor (0,0.5), z 10
	const bool removed = !t.isDM && t.requestState == 8;
	if (t.isPending || removed)
	{
		auto tag = Label::createWithBMFont(chatFont, removed ? "removed" : "pending");
		tag->setAnchorPoint({0.f, 0.5f});
		tag->setScale(0.45f);
		tag->setColor(removed ? Color32(255, 90, 90, 255) : Color32(255, 200, 80, 255));
		tag->setPosition({x, h * 0.5f});
		layer->addChild(tag, 10);
		x += tag->getContentSize().width * tag->getScale() + 6.f;
	}

	// "%s ago" (+0xa8): chatFont 0.5, black, opacity 150, anchor (0,0.5), z 1
	auto age = Label::createWithBMFont(chatFont, fmt::format("{} ago", t.lastSenderName));
	age->setAnchorPoint({0.f, 0.5f});
	age->setScale(0.5f);
	age->setColor(Color32(0, 0, 0, 255));
	age->setOpacity(150);
	age->setPosition({x, h * 0.5f});
	layer->addChild(age, 1);

	// unread (+0x80): d_ball_01 0.32 tinted (0,255,0) at (33, h/2+12); the count (capped "99") in chatFont, scale 1.575
	// (2 under 10), drawn twice: a black shadow (opacity 125) one unit right-down, then white
	if (t.unreadCount > 0)
	{
		auto ball = Sprite::createWithSpriteFrameName("d_ball_01_001.png");
		ball->setColor(Color32(0, 255, 0, 255));
		ball->setScale(0.32f);
		ball->setPosition({33.f, h * 0.5f + 12.f});
		layer->addChild(ball, 2);
		const std::string text = std::to_string(std::min(t.unreadCount, 99));
		const float s = t.unreadCount < 10 ? 2.f : 1.575f;
		for (int pass = 0; pass < 2; ++pass)
		{
			const float off = pass == 0 ? 1.f : 0.f;
			auto count = Label::createWithBMFont(chatFont, text);
			count->setScale(s);
			if (pass == 0)
			{
				count->setColor(Color32(0, 0, 0, 255));
				count->setOpacity(125);
			}
			count->setPosition({ball->getContentSize().width * 0.5f + off, ball->getContentSize().height * 0.5f + 2.f - off});
			ball->addChild(count, pass);
		}
	}

	// group, not removed: "%i member%s" goldFont limit 70 @ 0.4 (min 0.2), a button (size mult 1.4) right-aligned on w-62
	if (!t.isDM && !removed)
	{
		auto members = Label::createWithBMFont(goldFont, fmt::format("{} member{}", t.memberCount, t.memberCount == 1 ? "" : "s"));
		GameToolbox::limitLabelWidth(members, 70.f, 0.4f, 0.2f);
		const float mw = members->getContentSize().width * members->getScale();
		auto item = MenuItemSpriteExtra::create(members, [this](Node*) { if (onMembers) onMembers(thread); });
		item->setSizeMult(1.4f);
		menu->addChild(item);
		item->setPosition({w - 62.f - mw * 0.5f, h * 0.5f});
	}

	if (t.isMuted)
	{
		auto muted = Sprite::createWithSpriteFrameName("GJ_musicOffBtn_001.png");
		muted->setScale(0.32f);
		muted->setPosition({w - 46.f, h * 0.5f + 10.f});
		layer->addChild(muted, 2);
	}

	// selection toggler (GJ_checkOn / Off 0.63) at (w-22, h/2) -> ThreadSelectionChangedNotification (owner callback)
	auto offSpr = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	auto onSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	offSpr->setScale(0.63f);
	onSpr->setScale(0.63f);
	_toggler = MenuItemToggler::create(offSpr, onSpr, [this](MenuItemToggler* tg) {
		if (onSelect) onSelect(thread, !tg->isToggled());
	});
	menu->addChild(_toggler);
	_toggler->setPosition({w - 22.f, h * 0.5f});

	// "..." bigFont 0.45 (item content 36 x 34) at (w-46, h/2+2) -> the thread's options
	auto dots = Label::createWithBMFont(bigFont, "...");
	dots->setScale(0.45f);
	auto opts = MenuItemSpriteExtra::create(dots, [this](Node*) { if (onOptions) onOptions(thread); });
	opts->setContentSize({36.f, 34.f});
	opts->setSizeMult(1.0f);   // +0x174
	dots->setPosition({18.f, 17.f});
	menu->addChild(opts);
	opts->setPosition({w - 46.f, h * 0.5f + 2.f});

	// tap area: whiteSquare60 scaled to (w-44) x h, invisible, over the row's left part -> open the thread
	auto square = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
	square->setScale((w - 44.f) / 60.f);
	square->setScaleY(h / 60.f);
	square->setOpacity(0);
	auto open = MenuItemSpriteExtra::create(square, [this](Node*) { if (onOpen) onOpen(thread); });
	open->setSizeMult(1.0f);   // +0x174
	open->_animationEnabled = false;   // +0x198
	menu->addChild(open, -1);
	open->setPosition({(w - 44.f) * 0.5f, h * 0.5f});
	return true;
}

void GJThreadCell::setSelected(bool on)
{
	if (_toggler) _toggler->toggle(on);
}
