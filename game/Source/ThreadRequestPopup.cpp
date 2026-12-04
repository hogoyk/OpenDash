#include "ThreadRequestPopup.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "SmokeRegistry.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

ThreadRequestPopup* ThreadRequestPopup::create(bool groupInvite)
{
	GJMessageThread thread;
	thread.isDM = !groupInvite;
	thread.name = "Player";
	thread.title = "Night Owls";
	thread.memberCount = 4;
	return create(thread);
}

ThreadRequestPopup* ThreadRequestPopup::create(const GJMessageThread& thread)
{
	auto ret = new (std::nothrow) ThreadRequestPopup();
	if (ret && ret->init() && ret->initLayer(thread))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void ThreadRequestPopup::setCallbacks(std::function<void()> onAccept, std::function<void()> onIgnore)
{
	_onAccept = std::move(onAccept);
	_onIgnore = std::move(onIgnore);
}

// FUN_1400fd8a0 (2.209 RVA 0xfd8a0). Constants: cx/cy = window centre, 115 = panel half height. isDM = thread +0x140
// (DM request: "Message Request"); group invite otherwise. Every node below is annotated with its GD formula.
bool ThreadRequestPopup::initLayer(const GJMessageThread& thread)
{
	_thread = thread;
	const bool isDM = thread.isDM;

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float halfH = 115.f;

	// Panel: CCScale9Sprite("GJ_square02.png", rect 0,0,80,80), size 360 x 230, at the centre, added at z -1
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({360.f, 230.f});
	panel->setPosition({cx, cy});
	_mainLayer->addChild(panel, -1);

	// CCMenu at (0,0), default z
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// Title: bigFont, "Message Request" scale 0.6 / "Group Invite" scale 0.48, at (cx, cy + 115 - 16 / 12)
	{
		auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"),
											 isDM ? "Message Request" : "Group Invite");
		title->setScale(isDM ? 0.6f : 0.48f);
		title->setPosition({cx, cy + halfH - (isDM ? 16.f : 12.f)});
		_mainLayer->addChild(title);
	}

	// Group only: the group name (bigFont, thread +0x60) at (cx + 12, cy + 79), limitLabelWidth(230, 0.5, 0.25)
	// TODO(decomp): not drawn yet: the group icon left of the name (FUN_14007ee30 lookup on thread +0x120, 16 px wide, at (cx - w * 0.5 - 4, cy + 78)).
	if (!isDM)
	{
		auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), thread.title);
		GameToolbox::limitLabelWidth(name, 230.f, 0.5f, 0.25f);
		name->setPosition({cx + 12.f, cy + halfH - 36.f});
		_mainLayer->addChild(name);
	}

	// Row y (iVar6 = 0x27 DM / 0x3b group): DM at cy + 115 - 39 = cy + 76, group at cy + 115 - 59 = cy + 56
	const float rowY = cy + halfH - (isDM ? 39.f : 59.f);

	// "From: " + sender name (goldFont), limitLabelWidth(220 / 140, 0.6 / 0.5, 0.3), as a menu item (no callback)
	auto from = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "From: " + thread.name);
	GameToolbox::limitLabelWidth(from, isDM ? 220.f : 140.f, isDM ? 0.6f : 0.5f, 0.3f);
	auto fromItem = OnlineUI::item(from, [](Node*) {});
	menu->addChild(fromItem);
	fromItem->setPosition(OnlineUI::toMenu(menu, {cx, rowY}));

	// Group only: "%i member%s" (goldFont, scale 0.5). The member count is thread +0xc8 in the decomp.
	// The row is centred: half = (F.w * F.scale + 20 + M.w * 0.5) * 0.5, F at cx - half + F.w / 2, M at cx + half - M.w / 4
	if (!isDM)
	{
		const float fW = from->getContentSize().width * from->getScaleX();
		auto members = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
											   std::string(std::to_string(thread.memberCount)) + " member" +
												   (thread.memberCount == 1 ? "" : "s"));
		members->setScale(0.5f);
		const float mW = members->getContentSize().width;
		const float half = (fW + 20.f + mW * 0.5f) * 0.5f;
		const float fx = cx - half + fW * 0.5f;
		const float mx = cx + half - mW * 0.25f;
		fromItem->setPosition(OnlineUI::toMenu(menu, {fx, rowY}));
		auto memberItem = OnlineUI::item(members, [](Node*) {});
		menu->addChild(memberItem);
		memberItem->setPosition(OnlineUI::toMenu(menu, {mx, rowY}));
	}

	// Body box: square02b_001 310 x (DM 110 / group 92), black at opacity 75, centre (cx, cy + 2 / cy - 7)
	const float bodyY = cy + (isDM ? 2.f : -7.f);
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	box->setContentSize({310.f, isDM ? 110.f : 92.f});
	box->setColor({0, 0, 0});
	box->setOpacity(75);
	box->setPosition({cx, bodyY});
	_mainLayer->addChild(box);

	// Body text: TextArea(chatFont, 1, width 290, anchor 0.5, line height 20). DM: thread +0x88 ("Message removed!" when empty); group:
	// +0x100 ("no description" when empty). TODO(decomp): the Sent: label (thread +0x160 > 0) is not drawn yet.
	{
		std::string body;
		if (isDM)
			body = thread.invitedName.empty() ? "Message removed!" : thread.invitedName;
		else
			body = thread.groupDescription.empty() ? "no description" : thread.groupDescription;
		auto text = TextArea::create(body, "chatFont.fnt", 1.f, 290.f, {0.5f, 0.5f}, 20.f);
		text->setPosition({cx, bodyY});
		_mainLayer->addChild(text);
	}

	// Accept / Ignore at (cx -/+ iVar6, cy - 93); iVar6 = 50, or 0 (Accept alone, centred) when thread +0x149 is set.
	// ButtonSprite("Accept", width 65, minWidth 0, scale 0.55, absolute, bigFont, GJ_button_01, height 26)
	const float btnY = cy - 93.f;
	const float btnOff = thread.inviteFlagB ? 0.f : 50.f;
	{
		auto spr = ButtonSprite::create("Accept", 65, 0, 0.55f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
		auto item = OnlineUI::item(spr, [this](Node*) {
			close();
			if (_onAccept)
				_onAccept();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - btnOff, btnY}));
	}
	if (!thread.inviteFlagB)
	{
		auto spr = ButtonSprite::create("Ignore", 65, 0, 0.55f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
		auto item = OnlineUI::item(spr, [this](Node*) {
			close();
			if (_onIgnore)
				_onIgnore();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + btnOff, btnY}));
	}

	// Report: GJ_reportBtn_001 scale 0.6, press 1.2, at (cx - 180 + 5, cy - 115 + 8). TODO(decomp): FUN_1400feb80
	// (FUN_1400bf740 report flow) is not ported; the button is placed but does nothing yet.
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_reportBtn_001.png");
		spr->setScale(0.6f);
		auto item = OnlineUI::item(spr, [](Node*) {});
		item->setSizeMult(1.2f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - 180.f + 5.f, cy - halfH + 8.f}));
	}

	// Close: GJ_closeBtn_001 scale 0.8, press 1.5, at (cx - 180 + 8, cy + 115 - 8)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.8f);
		auto item = OnlineUI::item(spr, [this](Node*) { close(); });
		item->setSizeMult(1.5f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - 180.f + 8.f, cy + halfH - 8.f}));
	}
	return true;
}

void ThreadRequestPopup::close()
{
	if (_closed)
		return;
	_closed = true;
	PopupLayer::close();
}

OD_SMOKE_UI(thx_req)
{
	(void)arg;
	GJMessageThread thread;
	thread.isDM = true;
	thread.name = "Player";
	thread.invitedName = "hey, want to play some levels together tonight?";
	ThreadRequestPopup::create(thread)->show();
}

OD_SMOKE_UI(thx_group)
{
	(void)arg;
	GJMessageThread thread;
	thread.isDM = false;
	thread.title = "Night Owls";
	thread.name = "NeonFox";
	thread.memberCount = 4;
	thread.groupDescription = "Weekly levels, daily chat and the occasional demon hunt.";
	ThreadRequestPopup::create(thread)->show();
}
