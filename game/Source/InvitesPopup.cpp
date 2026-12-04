#include "InvitesPopup.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "SmokeRegistry.h"

USING_NS_AX;

namespace
{
// The GD list row pitch (CustomListView cell height, FUN_1400f6a40 uses 54 everywhere).
constexpr float kRowH = 54.f;
}

InvitesPopup* InvitesPopup::create(const std::vector<InviteEntry>& entries, std::function<void(const InviteEntry&)> onIgnore,
								   std::function<void(const InviteEntry&)> onAccept)
{
	auto ret = new (std::nothrow) InvitesPopup();
	if (ret && ret->init() && ret->initLayer(entries))
	{
		ret->_onIgnore = std::move(onIgnore);
		ret->_onAccept = std::move(onAccept);
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GD InvitesPopup::init (2.209 RVA 0xf5b70): frame FUN_1400c1f40(340 x 260), title "Pending", tab / info / search
// buttons, list frame FUN_1400c23f0(margins 64 top / 16 bottom). Rows: rebuildRows.
bool InvitesPopup::initLayer(const std::vector<InviteEntry>& entries)
{
	_entries = entries;

	const float w = 340.f, h = 260.f;
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f;
	const float cy = win.height * 0.5f;
	const float top = cy + h * 0.5f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({w, h});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	_title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Pending");
	_title->setScale(0.7f);
	_mainLayer->addChild(_title);
	_title->setPosition({cx, top - 18.f});

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.72f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - w * 0.5f + 4.f, top - 8.f}));

	// Info button (InfoAlertButton "Invites", scale 0.5). FUN_1400f62b0: placed left of the title text at
	// (titleX - titleW * titleScale * 0.5 - 14, titleY).
	{
		const std::string desc =
			"Message requests and group invites wait here.\n"
			"Accepting a request opens the conversation, while accepting an invite joins the group chat.\n"
			"<cy>Ignore</c> moves it to the Ignored view. The sender is not told.\n"
			"Ignored requests and invites can still be accepted later.\n"
			"Requests and invites expire <cg>14 days</c> after they are sent and are then removed from both views.";
		auto info = InfoAlertButton::create("Invites", desc, 0.5f);
		menu->addChild(info);
		const float tw = _title->getContentSize().width * _title->getScaleX();
		info->setPosition(OnlineUI::toMenu(menu, {cx - tw * 0.5f - 14.f, top - 18.f}));
	}

	// Tab button: ButtonSprite("Ignored", 56, minWidth 0, scale 0.4, absolute, bigFont, GJ_button_04, height 22),
	// sprite scale 0.8, press 1.2, at (cx + w/2 - 36, cy + h/2 - 17). The caption is the OTHER view.
	auto tabSpr = ButtonSprite::create("Ignored", 56, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_04.png"), 22.f);
	tabSpr->setScale(0.8f);
	_tabSpr = tabSpr;
	_tabBtn = OnlineUI::item(tabSpr, [this](Node*) { showTab(!_ignoredTab); });
	static_cast<MenuItemSpriteExtra*>(_tabBtn)->setSizeMult(1.2f);
	menu->addChild(_tabBtn);
	_tabBtn->setPosition(OnlineUI::toMenu(menu, {cx + w * 0.5f - 36.f, cy + h * 0.5f - 17.f}));

	// Search: GJ_longBtn07_001 scaled to height 20.8, x0 = cx - (Sw + 4) / 2, y0 = cy + 85 (h/2 - 45).
	auto searchBtnSpr = Sprite::createWithSpriteFrameName("GJ_longBtn07_001.png");
	searchBtnSpr->setScale(20.8f / searchBtnSpr->getContentSize().height);
	const float searchW = searchBtnSpr->getContentSize().width * searchBtnSpr->getScaleX();
	const float x0 = cx - (searchW + 4.f) * 0.5f;
	const float y0 = cy + h * 0.5f - 45.f;

	// square02b_small 200 x 24, colour (93, 52, 31) (FUN_1400f5b70: 0x345d / 0x1f), opacity 255
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	box->setContentSize({200.f, 24.f});
	box->setColor({93, 52, 31});
	_mainLayer->addChild(box, -1);
	box->setPosition({x0, y0});

	_search = OnlineUI::textField(188.f, 24.f, "Search", 20);
	_mainLayer->addChild(_search, 20);
	_search->setPosition({x0, y0});
	_search->setMaxLabelScale(0.6f);

	// Search button (GJ_longBtn07_001, press 1.2) at x0 + 100 + 4 + Sw / 2, y0 - 1.
	// TODO(decomp): the search action (CollisionBlockPopup::updateTextInputLabel, FUN_1400f6500) is not ported.
	auto searchBtn = OnlineUI::item(searchBtnSpr, [](Node*) {});
	static_cast<MenuItemSpriteExtra*>(searchBtn)->setSizeMult(1.2f);
	menu->addChild(searchBtn);
	searchBtn->setPosition(OnlineUI::toMenu(menu, {x0 + 104.f + searchW * 0.5f, y0 - 1.f}));

	// List frame FUN_1400c23f0(top margin 64, bottom margin 16): width w - 30, top cy + h/2 - 64, bottom cy - h/2 + 16,
	// square02_small black at opacity 80, z -1.
	const float listTop = cy + h * 0.5f - 64.f;
	const float listBottom = cy - h * 0.5f + 16.f;
	const float listW = w - 30.f;
	auto listBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0, 0, 40, 40));
	listBg->setColor({0, 0, 0});
	listBg->setOpacity(80);
	listBg->setContentSize({listW, listTop - listBottom});
	_mainLayer->addChild(listBg, -1);
	listBg->setPosition({cx, (listTop + listBottom) * 0.5f});

	// Row container: the list's top-left corner; rows use the GD list-local coordinates (x from the left edge,
	// y = -(54 i + 27) from the top of the first row).
	_rows = Node::create();
	_rows->setPosition({cx - listW * 0.5f, listTop});
	_mainLayer->addChild(_rows, 5);
	showTab(false);
	return true;
}

// FUN_1400f6210 (Pending / Ignored tab flip): the title shows the current view, the tab button the other one,
// then the rows are rebuilt (FUN_1400f6a40). GD does not move the title: only its string changes.
void InvitesPopup::showTab(bool ignoredTab)
{
	_ignoredTab = ignoredTab;
	const char* current = ignoredTab ? "Ignored" : "Pending";
	const char* other = ignoredTab ? "Pending" : "Ignored";
	if (_title)
		_title->setString(current);
	if (_tabSpr)
		_tabSpr->setString(other);
	rebuildRows();
}

// FUN_1400f6a40 (2.209 0xf6a40): row i at y0 = -(54 i + 27): separator (0,0,0,50) (listW - 16, 1) at (8, -54 i), name limit (listW - 115, 0.45, 0.2),
// age 0.5 at (56 + nameW + 4, y0 - 9.5), Accept (GJ_button_01) / Ignore (_05) 44 wide at (listW - 37, y0 +- 11). TODO(decomp): offsets, group icon, search
void InvitesPopup::rebuildRows()
{
	_rows->removeAllChildren();
	const float listW = 340.f - 30.f; // list width = panel width - 30 (FUN_1400c23f0)
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_rows->addChild(menu, 2);

	int row = 0;
	for (const auto& e : _entries)
	{
		if (e.ignored != _ignoredTab)
			continue;
		const float y0 = -(kRowH * row + 27.f);

		// separator (CCLayerColor at the cell's top edge)
		auto sep = LayerColor::create(Color32(0, 0, 0, 50), listW - 16.f, 1.f);
		sep->setPosition({8.f, -kRowH * row});
		_rows->addChild(sep);

		auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), e.name);
		name->setScale(0.45f);
		GameToolbox::limitLabelWidth(name, listW - 115.f, 0.45f, 0.2f);
		name->setAnchorPoint({0.f, 0.5f});
		name->setPosition({22.f, y0});
		_rows->addChild(name);
		const float nameW = name->getContentSize().width * name->getScaleX();

		if (e.isGroup)
		{
			std::string members = std::to_string(e.memberCount) + " member" + (e.memberCount == 1 ? "" : "s");
			auto mem = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), members);
			mem->setScale(0.45f);
			GameToolbox::limitLabelWidth(mem, listW - 115.f, 0.45f, 0.2f);
			mem->setAnchorPoint({0.f, 0.5f});
			mem->setPosition({22.f + nameW + 6.f, y0 + 10.f});
			_rows->addChild(mem);
		}

		auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"),
										   e.isGroup ? "invited you " + e.ago + " ago" : "Message Request - " + e.ago + " ago");
		age->setScale(0.5f);
		GameToolbox::limitLabelWidth(age, listW - 115.f - (56.f + nameW + 4.f - 40.f), 0.5f, 0.32f);
		age->setAnchorPoint({0.f, 0.5f});
		age->setPosition({56.f + nameW + 4.f, y0 - 9.5f});
		_rows->addChild(age);

		// Accept (both tabs)
		{
			auto spr = ButtonSprite::create("Accept", 44, 0, 0.35f, true, GameToolbox::getTextureString("bigFont.fnt"),
											GameToolbox::getTextureString("GJ_button_01.png"), 20.f);
			InviteEntry copy = e;
			auto item = OnlineUI::item(spr, [this, copy](Node*) {
				if (_onAccept)
					_onAccept(copy);
			});
			menu->addChild(item);
			item->setPosition({listW - 37.f, y0 + 11.f}); // inside the list: local coordinates (toMenu is screen space)
		}
		// Ignore (Pending tab only; TODO(decomp): the branch that hides it on the Ignored tab is not verified)
		if (!_ignoredTab)
		{
			auto spr = ButtonSprite::create("Ignore", 44, 0, 0.35f, true, GameToolbox::getTextureString("bigFont.fnt"),
											GameToolbox::getTextureString("GJ_button_05.png"), 20.f);
			InviteEntry copy = e;
			auto item = OnlineUI::item(spr, [this, copy](Node*) {
				if (_onIgnore)
					_onIgnore(copy);
			});
			menu->addChild(item);
			item->setPosition({listW - 37.f, y0 - 11.f});
		}
		++row;
	}
}

// Canned invites (two pending, one ignored) for screenshots: OPENDASH_SMOKE=ui:thx_invites
OD_SMOKE_UI(thx_invites)
{
	std::vector<InviteEntry> e = {
		{1, "Night Owls", 4, true, "3 days", false},
		{2, "Player", 0, false, "2 hours", false},
		{3, "ProBot", 0, false, "5 days", true},
	};
	InvitesPopup::create(e, [](const InviteEntry&) {}, [](const InviteEntry&) {})->show();
}
