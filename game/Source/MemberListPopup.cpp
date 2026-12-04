#include "MemberListPopup.h"

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "FriendPickerPopup.h"
#include "GDMenu.h"
#include "GJUserScore.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextAlertPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// FUN_1400c1f40: 340 x 260 frame
	constexpr float kW = 340.f;   // FUN_1400c1f40(…, 340 wide, 260 high): xmm3 = 340, stack = 260
	constexpr float kH = 260.f;
	constexpr float kHW = kW * 0.5f;
	constexpr float kHH = kH * 0.5f;
	// FUN_1400c23f0: the table is W - 30 wide, top margin 48, bottom margin 44
	constexpr float kListW = 310.f;   // FUN_1400c23f0: W - 30
	constexpr float kListTopMargin = 48.f;
	constexpr float kListBottomMargin = 44.f;
	// FUN_1400eab00 / FUN_1400eb5f0: rows are 40 high, the row centre is 20 up from the row bottom
	constexpr float kRowMid = 20.f;
	// the bottom row sits 24 above the frame's bottom edge
	constexpr float kBottomRow = 24.f;
	// GD member cap (FUN_1400eb5f0 "%i/%i" limit and the Add Member check thread+200 < 10)
	constexpr int kMemberLimit = 10;

	// the two page arrows of FUN_1400c1f40 (GJ_arrow_01_001 0.7, sizeMult 2.0, disabled at creation), at the table
	// sides (FUN_1400c23f0: x = centre -/+ (W/2 + 24), y = the table centre)
	void addPageArrows(ax::Menu* menu, float cx, float listCY)
	{
		for (int side = 0; side < 2; side++)
		{
			auto spr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
			if (side == 1)
				spr->setFlippedX(true);
			spr->setScale(0.7f);
			auto arrow = OnlineUI::item(spr, [](Node*) {});
			arrow->setSizeMult(2.f);
			arrow->setEnabled(false);
			menu->addChild(arrow);
			arrow->setPosition(OnlineUI::toMenu(menu, {cx + (side ? kHW + 24.f : -kHW - 24.f), listCY}));
		}
	}
}

MemberListPopup* MemberListPopup::create(const std::vector<Member>& members, const std::vector<GJUserScore*>& friends,
										 int ownerAccountID, bool viewerIsOwner, bool readOnly, bool addsOwnerOnly,
										 Callbacks callbacks)
{
	auto ret = new (std::nothrow) MemberListPopup();
	if (ret && ret->init() &&
		ret->initLayer(members, friends, ownerAccountID, viewerIsOwner, readOnly, addsOwnerOnly, std::move(callbacks)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

MemberListPopup::~MemberListPopup()
{
	if (_alive)
		*_alive = false;
}

// FUN_1400eab00 (2.209 RVA 0xeab00): the popup body
bool MemberListPopup::initLayer(const std::vector<Member>& members, const std::vector<GJUserScore*>& friends, int ownerAccountID,
								bool viewerIsOwner, bool readOnly, bool addsOwnerOnly, Callbacks callbacks)
{
	_members = members;
	_friends = friends;
	_ownerID = ownerAccountID;
	_viewerIsOwner = viewerIsOwner;
	_readOnly = readOnly;
	_addsOwnerOnly = addsOwnerOnly;
	_cb = std::move(callbacks);
	_alive = std::make_shared<bool>(true);

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float top = cy + kHH, bottom = cy - kHH;
	_bottom = bottom;

	// FUN_1400c1d10 + FUN_1400c1f40: GJ_square01 (z -2), goldFont title "Members" (0.7, top - 18), the menu (z 10),
	// GJ_closeBtn_001 (0.72, sizeMult 1.5) at (left + 4, top - 8)
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({kW, kH});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Members");
	title->setScale(0.7f);
	title->setPosition({cx, top - 18.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	_menu = menu;

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.72f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 4.f, top - 8.f}));

	// FUN_1400c23f0 table: W - 30 wide between top - 48 and bottom + 44 (square02_small, black at opacity 80, z -1)
	const float listTop = top - kListTopMargin;
	const float listBottom = bottom + kListBottomMargin;
	const float listH = listTop - listBottom;
	const float listCY = (listTop + listBottom) * 0.5f;
	_listCY = listCY;
	auto listBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0, 0, 40, 40));
	listBg->setColor({0, 0, 0});
	listBg->setOpacity(80);
	listBg->setContentSize({kListW, listH});
	_mainLayer->addChild(listBg, -1);
	listBg->setPosition({cx, listCY});

	auto list = ui::ListView::create();
	list->setDirection(ui::ScrollView::Direction::VERTICAL);
	list->setBounceEnabled(true);
	list->setScrollBarEnabled(false);
	list->setClippingEnabled(true);
	list->setClippingType(ui::Layout::ClippingType::SCISSOR);
	list->setContentSize({kListW, listH});
	list->setAnchorPoint({0.f, 0.f});
	list->setPosition({cx - kListW * 0.5f, listBottom});
	_mainLayer->addChild(list, 6);
	_list = list;

	addPageArrows(menu, cx, listCY);

	// the "%i/10" count (goldFont 0.5, anchor (0, 0.5), x = left + 14, y = bottom + 24)
	auto count = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	count->setScale(0.5f);
	count->setAnchorPoint({0.f, 0.5f});
	count->setPosition({cx - kHW + 14.f, bottom + kBottomRow});
	_mainLayer->addChild(count, 5);
	_count = count;

	// the bottom buttons (FUN_1400eab00 / FUN_1400eb270), only when not read-only
	if (!_readOnly)
	{
		buildAddButton();
		if (_viewerIsOwner)
			buildAddsButton();
	}

	rebuildList();
	return true;
}

int MemberListPopup::acceptedCount() const
{
	int n = 0;
	for (const Member& m : _members)
		if (m.user && m.state != 2)
			n++;
	return n;
}

bool MemberListPopup::anyPending() const
{
	return _pendKick > 0 || _pendTransfer > 0 || _pendTakeBack > 0;
}

// the Add Member button (ButtonSprite 90 wide, GJ_button_01, scale 0.5, h 26, press 1.1). It sits at x = cx, or
// cx - 57 for the owner (the Adds toggle is beside it), at (cx, bottom + 24)
void MemberListPopup::buildAddButton()
{
	auto menu = _menu;
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f;
	if (_addItem)
	{
		_addItem->removeFromParent();
		_addItem = nullptr;
	}
	auto addSpr = ButtonSprite::create("Add Member", 90, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
	auto add = OnlineUI::item(addSpr, [this](Node*) { openFriendPicker(); });
	add->setSizeMult(1.1f);
	menu->addChild(add);
	add->setPosition(OnlineUI::toMenu(menu, {cx - (_viewerIsOwner ? 57.f : 0.f), _bottom + kBottomRow}));
	_addItem = add;
	refreshAddEnabled();
}

// FUN_1400eb5f0 enable rule of the Add button: fewer than 10 members, and the owner or "Anyone can add"
void MemberListPopup::refreshAddEnabled()
{
	if (!_addItem)
		return;
	const bool enabled = acceptedCount() < kMemberLimit && (_viewerIsOwner || !_addsOwnerOnly);
	_addItem->setEnabled(enabled);
}

// FUN_1400eb270 (RVA 0xeb270): the owner's Adds toggle (ButtonSprite 90 wide, GJ_button_04, scale 0.4, h 26, press 1.1)
// at (cx + 83, bottom + 24). The caption follows the thread's setting: "Adds: Anyone" / "Adds: Owner Only".
void MemberListPopup::buildAddsButton()
{
	auto menu = _menu;
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f;
	if (_addsItem)
	{
		_addsItem->removeFromParent();
		_addsItem = nullptr;
	}
	const char* caption = _addsOwnerOnly ? "Adds: Owner Only" : "Adds: Anyone";
	auto addsSpr = ButtonSprite::create(caption, 90, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_04.png"), 26.f);
	auto adds = OnlineUI::item(addsSpr, [this](Node*) {
		// FUN_1400eb410: only with no action pending; the setting changes when the server answers (applyAddsSetting)
		if (anyPending())
			return;
		if (_cb.onToggleAdds)
			_cb.onToggleAdds(!_addsOwnerOnly);
	});
	adds->setSizeMult(1.1f);
	menu->addChild(adds);
	adds->setPosition(OnlineUI::toMenu(menu, {cx + 83.f, _bottom + kBottomRow}));
	_addsItem = adds;
}

void MemberListPopup::applyAddsSetting(bool ownerOnly)
{
	_addsOwnerOnly = ownerOnly;
	if (_viewerIsOwner && !_readOnly)
		buildAddsButton();
	refreshAddEnabled();
	showNotice(ownerOnly ? "Only the owner can add" : "Anyone can add");
}

void MemberListPopup::setMembers(const std::vector<Member>& members)
{
	_members = members;
	rebuildList();
}

// FUN_1400eb5f0 (RVA 0xeb5f0): the rows. Accepted members first (FUN_14024ad20 cache), then the invited users
// (FUN_14024be60) after them; the owner gets "Owner", the owner's actions are shown on every other member row.
void MemberListPopup::rebuildList()
{
	auto list = _list;
	list->removeAllItems();
	setFooter(nullptr);

	std::vector<const Member*> accepted, invited;
	for (const Member& m : _members)
		if (m.user)
			(m.state == 2 ? invited : accepted).push_back(&m);

	// bVar4 of FUN_1400eb5f0: the viewer owns the thread and is not read-only (owner actions)
	const bool manage = _viewerIsOwner && !_readOnly;

	if (accepted.empty())
	{
		// no cached members: GD shows "Failed to load members" (FUN_1400c2980) and no rows at all
		setFooter("Failed to load members");
	}
	else
	{
		int row = 0;
		for (const Member* m : accepted)
		{
			GJUserScore* u = m->user;
			ax::Menu* cellMenu = nullptr;
			auto cell = FriendPickerPopup::createUserRow(u, row++, kListW, FriendPickerPopup::NameTint::Normal, cellMenu);

			const bool isOwner = u->_accountID == _ownerID;
			if (isOwner)
			{
				// "Owner" (chatFont, anchor (1, 0.5), opacity 150) at (W - 12, centre)
				auto owner = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Owner");
				owner->setAnchorPoint({1.f, 0.5f});
				owner->setOpacity(150);
				owner->setPosition({kListW - 12.f, kRowMid});
				cell->addChild(owner, 1);
			}

			// owner actions on every other member: kick (GJ_deleteIcon_001 0.7, sizeMult 1.5, at W - 18) and
			// transfer ownership (particle_313_001 1.2, sizeMult 1.5, at W - 47)
			if (manage && !isOwner)
			{
				auto del = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
				del->setScale(0.7f);
				auto delBtn = OnlineUI::item(del, [this, u](Node*) {
					confirm(&_pendKick, u, "Kick Member", fmt::format("Kick <cy>{}</c> from this group chat?", u->_userName),
							"Kick", _cb.onKick);
				});
				delBtn->setSizeMult(1.5f);
				cellMenu->addChild(delBtn);
				delBtn->setPosition({kListW - 18.f, kRowMid});

				auto star = Sprite::createWithSpriteFrameName("particle_313_001.png");
				star->setScale(1.2f);
				auto starBtn = OnlineUI::item(star, [this, u](Node*) {
					confirm(&_pendTransfer, u, "Transfer Ownership",
							fmt::format("Make <cy>{}</c> the owner of this group chat?\n<cy>Only the owner can kick members.</c>",
										u->_userName),
							"Transfer", _cb.onTransfer);
				});
				starBtn->setSizeMult(1.5f);
				cellMenu->addChild(starBtn);
				starBtn->setPosition({kListW - 47.f, kRowMid});
			}
			list->pushBackCustomItem(cell);
		}

		// invited users: "Invited" (chatFont, opacity 150) at W - 40 when the viewer may take the invite back, else W - 12
		for (const Member* m : invited)
		{
			GJUserScore* u = m->user;
			ax::Menu* cellMenu = nullptr;
			auto cell = FriendPickerPopup::createUserRow(u, row++, kListW, FriendPickerPopup::NameTint::Dim, cellMenu);

			// bVar3 of FUN_1400ebe70 family: the viewer manages the thread (the "invited by me" test is not ported)
			const bool canTakeBack = manage;
			auto inv = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Invited");
			inv->setAnchorPoint({1.f, 0.5f});
			inv->setOpacity(150);
			inv->setPosition({kListW - (canTakeBack ? 40.f : 12.f), kRowMid});
			cell->addChild(inv, 1);

			if (canTakeBack)
			{
				auto del = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
				del->setScale(0.7f);
				auto delBtn = OnlineUI::item(del, [this, u](Node*) {
					confirm(&_pendTakeBack, u, "Cancel Invite",
							fmt::format("Take back the invite for <cy>{}</c>?", u->_userName), "Take Back", _cb.onTakeBack);
				});
				delBtn->setSizeMult(1.5f);
				cellMenu->addChild(delBtn);
				delBtn->setPosition({kListW - 18.f, kRowMid});
			}
			list->pushBackCustomItem(cell);
		}
	}
	refreshCount();
	refreshAddEnabled();
}

// the empty / failure text of FUN_1400c2980: chatFont 0.6 centred on the table (nullptr removes it)
void MemberListPopup::setFooter(const char* text)
{
	if (_footer)
	{
		_footer->removeFromParent();
		_footer = nullptr;
	}
	if (!text)
		return;
	const Size win = Director::getInstance()->getCanvasSize();
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), text);
	label->setScale(0.6f);
	label->setPosition({win.width * 0.5f, _listCY});
	_mainLayer->addChild(label, 7);
	_footer = label;
}

// FUN_1400eb5f0 count: "%i/%i" = accepted members / 10
void MemberListPopup::refreshCount()
{
	if (_count)
		_count->setString(fmt::format("{}/{}", acceptedCount(), kMemberLimit));
}

// FUN_1400ebe70 / FUN_1400ec080 / FUN_1400ec2b0: the pending-account guard, then the FLAlertLayer (width 380)
void MemberListPopup::confirm(int* pending, GJUserScore* user, const std::string& title, const std::string& desc,
							  const std::string& btn2, std::function<void(GJUserScore*)> action)
{
	if (anyPending() || !user)
		return;
	*pending = user->_accountID;
	auto alive = _alive;
	AlertLayer::create(title, desc, "Back", btn2, 380.f,
					   [alive, pending](Node*) {
						   if (!*alive)
							   return;
						   *pending = 0;
					   },
					   [alive, pending, user, action](Node*) {
						   if (!*alive)
							   return;
						   *pending = 0;
						   if (action)
							   action(user);
					   })
		->show();
}

void MemberListPopup::openFriendPicker()
{
	// FUN_1400ec920: the friend picker in add mode (selectable, Clear, "Add"; the "%i/10" count includes the
	// accepted members already in the chat)
	FriendPickerPopup::Options opts;
	opts.selectable = true;
	opts.clearable = true;
	opts.addCaption = true;
	opts.existingMembers = acceptedCount();
	auto alive = _alive;
	std::vector<GJUserScore*> friends = _friends;
	FriendPickerPopup::create(
		friends, opts,
		[alive, this](const std::vector<GJUserScore*>& selected) {
			if (!*alive)
				return;
			if (_cb.onAdd)
				_cb.onAdd(selected);
		},
		[this](int accountID) {
			for (const Member& m : _members)
				if (m.user && m.user->_accountID == accountID)
					return m.state;
			return 0;
		})
		->show();
}

// FUN_1400ed180 (RVA 0xed180): the add result. Only members: toast "Member added" / "%i members added"; otherwise the "Add Members" alert:
// "<cg>Added:</c>", "<cy>Invited:</c>", "<cr>Unavailable:</c>" names (joined by "\n") + "Invited users join when they accept."
void MemberListPopup::showAddResult(const std::vector<std::string>& added, const std::vector<std::string>& invited,
									const std::vector<std::string>& unavailable)
{
	auto join = [](const std::vector<std::string>& names) {
		// TODO(decomp): FUN_1400ed080 (name list) separator; ", " is used here
		std::string out;
		for (size_t i = 0; i < names.size(); i++)
			out += (i ? ", " : "") + names[i];
		return out;
	};
	if (invited.empty() && unavailable.empty())
	{
		showNotice(added.size() == 1 ? "Member added" : fmt::format("{} members added", added.size()));
		return;
	}
	std::string desc;
	if (!added.empty())
		desc += "<cg>Added:</c> " + join(added);
	if (!invited.empty())
		desc += (desc.empty() ? "" : "\n") + std::string("<cy>Invited:</c> ") + join(invited);
	if (!unavailable.empty())
		desc += (desc.empty() ? "" : "\n") + std::string("<cr>Unavailable:</c> ") + join(unavailable);
	desc += "\nInvited users join when they accept.";
	AlertLayer::create("Add Members", desc, "OK", nullptr)->show();
}

// FUN_1400ed890 (RVA 0xed890): TextAlertPopup(text, 0.5, 0.6, 150) added to the running scene at z 1000
void MemberListPopup::showNotice(const std::string& text)
{
	auto toast = TextAlertPopup::create(text, 0.5f, 0.6f, 150);
	if (auto scene = Director::getInstance()->getRunningScene())
		scene->addChild(toast, 1000);
}

void MemberListPopup::close()
{
	PopupLayer::close();
}

// Smoke: thx_members[:readonly|nonowner] shows the list on canned members (getGJUserList20 rows); no request is sent.
#include "SmokeRegistry.h"

namespace
{
	std::vector<GJUserScore*> thxCannedMembers()
	{
		static std::vector<GJUserScore*> users;
		if (!users.empty())
			return users;
		struct Row { const char* name; int id; int icon; int c1; int c2; int type; };
		static const Row rows[] = {
			{"NeonFox", 90201, 3, 1, 4, 0}, {"pixel_wizard", 90202, 4, 2, 5, 0}, {"Solar_Kite", 90203, 5, 3, 6, 0},
			{"Nightjar", 90204, 6, 4, 7, 0}, {"blue_orbit", 90205, 8, 6, 9, 0},
		};
		for (const Row& r : rows)
		{
			char buf[256];
			std::snprintf(buf, sizeof(buf), "1:%s:2:%d:9:%d:10:%d:11:%d:14:%d:16:%d", r.name, r.id + 500, r.icon, r.c1, r.c2,
						  r.type, r.id);
			if (auto u = GJUserScore::createWithResponse(buf))
				users.push_back(u);
		}
		return users;
	}
}

OD_SMOKE_UI(thx_members)
{
	const std::vector<GJUserScore*> users = thxCannedMembers();
	std::vector<MemberListPopup::Member> members;
	for (size_t i = 0; i < users.size(); i++)
	{
		MemberListPopup::Member m;
		m.user = users[i];
		m.state = (i == 3) ? 2 : 1;   // Nightjar is an invited user
		members.push_back(m);
	}
	const bool nonOwner = arg == "nonowner";
	const bool readOnly = arg == "readonly";
	// the owner is account 90201 ("NeonFox"); the viewer is the owner unless the arg says otherwise
	MemberListPopup::create(members, users, 90201, !nonOwner, readOnly, false, MemberListPopup::Callbacks{})->show();
}
