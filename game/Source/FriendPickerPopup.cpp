#include "FriendPickerPopup.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJUserScore.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ProfilePage.h"
#include "SocialCells.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// FUN_1400c1f40 frame (340 x 260)
	constexpr float kW = 340.f;   // FUN_1400c1f40(…, 340 wide, 260 high): xmm3 = 340, stack = 260
	constexpr float kH = 260.f;
	constexpr float kHW = kW * 0.5f;
	constexpr float kHH = kH * 0.5f;
	// FUN_1400c23f0: the table is W - 30 wide; top margin 74 (the search row is inside it), bottom margin 44 with
	// the bottom buttons or 16 without
	constexpr float kListW = 310.f;   // FUN_1400c23f0: W - 30
	constexpr float kListTop = 74.f;
	constexpr float kListBottomButtons = 44.f;
	constexpr float kListBottomNoButtons = 16.f;
	// row height 40 (FUN_1400e5c70 sets list+0x208 = 40); the row's centre is 20 up from its bottom
	constexpr float kRowH = 40.f;
	constexpr float kRowMid = 20.f;
	// the bottom row sits 24 above the frame's bottom edge
	constexpr float kBottomRow = 24.f;

	const char* kInfoText =
		"Users without a <cg>checkbox</c> are not your <cg>friend</c>, or have turned off messages or invites in their "
		"<cy>Account Settings</c>.\n<cy>Advisors</c> and <cy>Moderators</c> open to all take message requests from anyone.";

	std::string lowered(std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		return s;
	}

	bool blank(const std::string& s)
	{
		return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c == ' '; });
	}

	// the two page arrows of FUN_1400c1f40 (GJ_arrow_01_001 0.7, sizeMult 2.0, disabled at creation), at the
	// list's sides (FUN_1400c23f0 puts them at list centre x -/+ (W/2 + 24))
	void addPageArrows(Node* layer, ax::Menu* menu, float cx, float listCY)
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
		(void)layer;
	}
}

// FUN_140156960 (approximation): zebra row, icon at x 22 (0.8), goldFont name (limit 150 @0.6) at x 46
ax::ui::Widget* FriendPickerPopup::createUserRow(GJUserScore* user, int row, float width, NameTint tint, ax::Menu*& menu)
{
	auto cell = ui::Widget::create();
	cell->setContentSize({width, kRowH});
	cell->addChild(createFriendRowEdges(row, width, kRowH), -1);

	auto cellMenu = GDMenu::create();
	cellMenu->setPosition(Vec2::zero);
	cell->addChild(cellMenu);
	menu = cellMenu;

	auto icon = OnlineUI::createPlayerIcon(user->_iconType, user->_iconID, user->_playerColor, user->_playerColor2, user->_accGlow);
	icon->setScale(0.8f);
	icon->setPosition({22.f, kRowMid});
	cell->addChild(icon, 1);

	auto name = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), user->_userName);
	GameToolbox::limitLabelWidth(name, 150.f, 0.6f, 0.f);
	switch (tint)
	{
	case NameTint::Selected:
		name->setColor({0, 255, 0});
		break;
	case NameTint::Dim:
		name->setColor({175, 175, 175});
		break;
	default:
		break;
	}
	const int accountID = user->_accountID;
	auto nameBtn = OnlineUI::item(name, [accountID](Node*) {
		if (accountID > 0)
			ProfilePage::create(accountID, false)->show();
	});
	cellMenu->addChild(nameBtn);
	// cell-local: the cell menu sits at the cell origin (no world conversion)
	nameBtn->setPosition({46.f + name->getContentSize().width * name->getScale() * 0.5f, kRowMid + 9.5f});
	return cell;
}

FriendPickerPopup* FriendPickerPopup::create(const std::vector<GJUserScore*>& friends, Options options, DoneFn onDone,
											 MemberStateFn memberState)
{
	auto ret = new (std::nothrow) FriendPickerPopup();
	if (ret && ret->init() && ret->initLayer(friends, options, std::move(onDone), std::move(memberState)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

FriendPickerPopup::~FriendPickerPopup()
{
	if (_alive)
		*_alive = false;
}

// FUN_1400e5c70 (2.209 RVA 0xe5c70): the popup body
bool FriendPickerPopup::initLayer(const std::vector<GJUserScore*>& friends, Options options, DoneFn onDone,
								  MemberStateFn memberState)
{
	_opts = options;
	_onDone = std::move(onDone);
	_memberState = std::move(memberState);
	_friends = friends;
	_alive = std::make_shared<bool>(true);

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float top = cy + kHH, bottom = cy - kHH;

	// FUN_1400c1d10 + FUN_1400c1f40: GJ_square01 at the centre (z -2), the goldFont title (0.7, top - 18),
	// the menu (z 10), GJ_closeBtn_001 (0.72, sizeMult 1.5) at (left + 4, top - 8)
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({kW, kH});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Select Users");
	title->setScale(0.7f);
	title->setPosition({cx, top - 18.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.72f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 4.f, top - 8.f}));

	// the info button: InfoAlertButton "Select Users" (0.8) at (right - 18, top - 18)
	{
		auto info = InfoAlertButton::create("Select Users", kInfoText, 0.8f);
		menu->addChild(info);
		info->setPosition(OnlineUI::toMenu(menu, {cx + kHW - 18.f, top - 18.f}));
	}

	const bool buttons = _opts.selectable || _opts.pickOnTap;
	const float listBottom = bottom + (buttons ? kListBottomButtons : kListBottomNoButtons);
	const float listH = (top - kListTop) - listBottom;
	const float listCY = ((top - kListTop) + listBottom) * 0.5f;

	// FUN_1400e5c70 buttons row (y = bottom + 24)
	if (buttons)
	{
		// Done / Add: x = cx, or cx - 36 when Clear is shown (ButtonSprite 50 wide, scale 0.5, GJ_button_01, h 25)
		const char* caption = _opts.addCaption ? "Add" : "Done";
		auto doneSpr = ButtonSprite::create(caption, 50, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
											GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
		auto done = OnlineUI::item(doneSpr, [this](Node*) { finish(true); });
		done->setSizeMult(1.2f);
		menu->addChild(done);
		done->setPosition(OnlineUI::toMenu(menu, {cx - (_opts.clearable ? 36.f : 0.f), bottom + kBottomRow}));

		if (_opts.clearable)
		{
			auto clearSpr = ButtonSprite::create("Clear", 50, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
												 GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
			auto clear = OnlineUI::item(clearSpr, [this](Node*) {
				_selectAllOn = false;
				selectAll(false);
				if (_selectAllCheck)
					_selectAllCheck->setOpacity(140);
				rebuildList();
			});
			clear->setSizeMult(1.2f);
			menu->addChild(clear);
			clear->setPosition(OnlineUI::toMenu(menu, {cx + 36.f, bottom + kBottomRow}));
		}
	}

	// FUN_1400c23f0: the table frame, square02_small W - 30 wide, black at opacity 80 (z -1)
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

	// FUN_1400c1f40 page arrows (left / right of the table)
	addPageArrows(_mainLayer, menu, cx, listCY);

	// FUN_1400c2980 empty text: chatFont 0.6 at the table centre (created on demand; hidden here)
	auto empty = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
	empty->setScale(0.6f);
	empty->setPosition({cx, listCY});
	empty->setVisible(false);
	_mainLayer->addChild(empty, 7);
	_emptyLabel = empty;

	// the search row (FUN_1400e5c70): square02b_small 200 x 24 coloured (93, 52, 31), the input 188 x 24
	// (placeholder "Search", 20 chars, max label scale 0.6), gj_findBtn_001 (0.6, press 1.3) at +122
	const float searchY = top - 52.f;
	auto searchBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	searchBg->setContentSize({200.f, 24.f});
	searchBg->setColor({93, 52, 31});
	_mainLayer->addChild(searchBg, 0);
	searchBg->setPosition({cx, searchY});

	_input = OnlineUI::textField(188.f, 24.f, "Search", 20);
	_mainLayer->addChild(_input, 5);
	_input->setPosition({cx, searchY});
	_input->setCharLimit(20);
	_input->setMaxLabelScale(0.6f);

	auto findSpr = Sprite::createWithSpriteFrameName("gj_findBtn_001.png");
	findSpr->setScale(0.6f);
	auto find = OnlineUI::item(findSpr, [this](Node*) { runSearch(); });
	find->setSizeMult(1.3f);
	menu->addChild(find);
	find->setPosition(OnlineUI::toMenu(menu, {cx + 122.f, searchY}));

	// selectable: the "%i/%i" count (goldFont 0.5, anchor (0, 0.5), x = left + 40) and the select-all checkmark
	// (GJ_checkOn_001 0.7, opacity 140 while off, x = left + 22); both at bottom + 24
	if (_opts.selectable)
	{
		auto count = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
		count->setScale(0.5f);
		count->setAnchorPoint({0.f, 0.5f});
		count->setPosition({cx - kHW + 40.f, bottom + kBottomRow});
		_mainLayer->addChild(count, 5);
		_countLabel = count;

		auto checkSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
		checkSpr->setScale(0.7f);
		checkSpr->setOpacity(140);
		_selectAllCheck = checkSpr;
		auto selectAllBtn = OnlineUI::item(checkSpr, [this](Node*) {
			_selectAllOn = !_selectAllOn;
			_selectAllCheck->setOpacity(_selectAllOn ? 255 : 140);
			selectAll(_selectAllOn);
			rebuildList();
		});
		selectAllBtn->setSizeMult(1.3f);
		menu->addChild(selectAllBtn);
		selectAllBtn->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 22.f, bottom + kBottomRow}));
	}

	rebuildList();
	return true;
}

// FUN_1400e7130 (RVA 0xe7130): the visible rows, then the empty text (FUN_1400c2980) and the count (FUN_1400e79a0)
void FriendPickerPopup::rebuildList()
{
	auto list = _list;
	list->removeAllItems();
	_shown.clear();

	// source: the search results while searching (GD +0x328), else the friends (GD +0x320)
	std::vector<GJUserScore*> source;
	if (_searching)
		for (auto& u : _found)
			source.push_back(u.get());
	else
		source = _friends;

	// the name filter applies to the friend list only (GD: +0x338 == 0 and a query present)
	const bool filtering = !_searching && !_query.empty();
	const std::string needle = lowered(_query);
	for (GJUserScore* u : source)
	{
		if (filtering && lowered(u->_userName).find(needle) == std::string::npos)
			continue;
		_shown.push_back(u);
	}

	// empty texts of FUN_1400e7130
	const char* emptyText = nullptr;
	if (source.empty())
	{
		if (_selectAllOn)
			emptyText = "No users selected";
		else if (_searching)
			emptyText = "No users found";
		else
			emptyText = "No friends yet. Use the search to find users.";
	}
	else if (_shown.empty())
	{
		emptyText = (_searching || _query.empty()) ? "Nothing found" : "No friends match\nTap search to check all users";
	}

	// a row per user (FUN_1400e7480), in the list's order
	const bool pickable = _opts.selectable || _opts.pickOnTap;
	int row = 0;
	for (GJUserScore* u : _shown)
	{
		const int state = _memberState ? _memberState(u->_accountID) : 0;
		const bool on = std::find(_selected.begin(), _selected.end(), u) != _selected.end();
		// name tint: selected rows are green; rows that cannot be picked (no checkbox, no member state) are grey
		NameTint tint = NameTint::Normal;
		if (pickable && on)
			tint = NameTint::Selected;
		else if (!pickable && state == 0)
			tint = NameTint::Dim;

		ax::Menu* cellMenu = nullptr;
		auto cell = createUserRow(u, row++, kListW, tint, cellMenu);

		if (state != 0)
		{
			// "Member" / "Invited" (chatFont, anchor (1, 0.5), scale 0.5, opacity 130) at (W - 12, centre)
			auto st = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), state == 1 ? "Member" : "Invited");
			st->setAnchorPoint({1.f, 0.5f});
			st->setScale(0.5f);
			st->setOpacity(130);
			st->setPosition({kListW - 12.f, kRowMid});
			cell->addChild(st, 1);
		}
		else if (pickable)
		{
			// the checkbox (GJ_checkOn / GJ_checkOff 0.6, sizeMult 1.4) at (W - 24, centre); tap toggles the user
			auto check = Sprite::createWithSpriteFrameName(on ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png");
			check->setScale(0.6f);
			auto checkBtn = OnlineUI::item(check, [this, u](Node*) { toggleUser(u); });
			checkBtn->setSizeMult(1.4f);
			cellMenu->addChild(checkBtn);
			checkBtn->setPosition({kListW - 24.f, kRowMid});
		}
		list->pushBackCustomItem(cell);
	}

	setEmptyText(emptyText);
	refreshCount();
}

// FUN_1400c2980 / the empty label: chatFont, centred on the table; nullptr hides it
void FriendPickerPopup::setEmptyText(const char* text)
{
	auto label = _emptyLabel;
	if (!text)
	{
		label->setVisible(false);
		return;
	}
	label->setString(text);
	label->setVisible(true);
}

// FUN_1400e79a0 (RVA 0xe79a0): "%i/%i" = selected (+ the users already in the chat in add mode) / 10 (add) or 9
void FriendPickerPopup::refreshCount()
{
	if (!_countLabel)
		return;
	const int selected = (int)_selected.size();
	if (_opts.addCaption)
		_countLabel->setString(fmt::format("{}/10", selected + _opts.existingMembers));
	else
		_countLabel->setString(fmt::format("{}/9", selected));
}

void FriendPickerPopup::toggleUser(GJUserScore* user)
{
	// single-pick mode (a DM recipient): the tapped user is the pick and the picker closes with it
	if (_opts.pickOnTap && !_opts.selectable)
	{
		_selected = {user};
		finish(true);
		return;
	}
	auto it = std::find(_selected.begin(), _selected.end(), user);
	if (it != _selected.end())
		_selected.erase(it);
	else
		_selected.push_back(user);
	_touched = true;
	rebuildList();
}

void FriendPickerPopup::selectAll(bool on)
{
	_touched = true;
	_selected.clear();
	if (on)
		_selected = _shown;
}

// 0xe79e0: userSearch of the search text (blank text just shows the friends again)
void FriendPickerPopup::runSearch()
{
	const std::string text = _input ? _input->getString() : std::string();
	if (blank(text))
	{
		_searching = false;
		_query.clear();
		rebuildList();
		return;
	}
	_query = text;
	_searching = true;
	_found.clear();

	// 0xe79e0: &str= ZipUtils::base64URLEncode of the text ('+' -> '-', '/' -> '_', padding kept)
	std::string str = ax::utils::base64Encode((const unsigned char*)text.data(), (unsigned int)text.size());
	for (char& c : str) c = c == '+' ? '-' : c == '/' ? '_' : c;
	const std::string post = GameToolbox::getBasePostString() + "&secret=" + GameToolbox::kGJSecret + "&str=" + str;
	auto alive = _alive;
	GameToolbox::executeHttpRequest(
		"https://www.boomlings.com/database/getGJUserSearch.php", post, ax::network::HttpRequest::Type::POST,
		[this, alive](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!*alive)
				return;
			auto body = GameToolbox::getResponse(response);
			std::vector<GJUserScore*> found;
			if (body)
			{
				if (auto u = GJUserScore::createWithResponse(*body))
					found.push_back(u);
			}
			finishSearch(found, body.has_value());
		});
	rebuildList();
}

void FriendPickerPopup::finishSearch(const std::vector<GJUserScore*>& results, bool ok)
{
	(void)ok;
	_found.clear();
	for (GJUserScore* u : results)
		_found.emplace_back(u);
	rebuildList();
}

// Done / Add 0xe8a40: in add mode with picks the delegate's add (+0x40) runs after the popup goes; otherwise it is the
// close (vtbl +0x448 = 0xe8b20, delegate +0x28). GD's picks live in the delegate (+0x0 toggle, +0x8 isSelected), so
// outside add mode a close keeps them too: here a close after any toggle hands them over like Done.
void FriendPickerPopup::finish(bool submit)
{
	if (_done)
		return;
	const bool deliver = _opts.addCaption ? (submit && !_selected.empty()) : (submit || _touched);
	if (deliver && _onDone)
		_onDone(_selected);
	_done = true;
	if (_input)
		_input->detach();
	PopupLayer::close();
}

void FriendPickerPopup::close()
{
	finish(false);
}

// Smoke: thx_pick[:select|pick|empty] shows the picker on canned friends (no request is sent).
#include "SmokeRegistry.h"

namespace
{
	std::vector<GJUserScore*> thxCannedFriends()
	{
		static std::vector<GJUserScore*> friends;
		if (!friends.empty())
			return friends;
		struct Row { const char* name; int id; int icon; int c1; int c2; int type; };
		static const Row rows[] = {
			{"NeonFox", 90101, 3, 1, 4, 0}, {"pixel_wizard", 90102, 4, 2, 5, 0}, {"Solar_Kite", 90103, 5, 3, 6, 0},
			{"Nightjar", 90104, 6, 4, 7, 0}, {"CubeMaster9", 90105, 7, 5, 8, 0}, {"blue_orbit", 90106, 8, 6, 9, 0},
		};
		for (const Row& r : rows)
		{
			char buf[256];
			std::snprintf(buf, sizeof(buf), "1:%s:2:%d:9:%d:10:%d:11:%d:14:%d:16:%d", r.name, r.id + 500, r.icon, r.c1, r.c2,
						  r.type, r.id);
			if (auto u = GJUserScore::createWithResponse(buf))
				friends.push_back(u);
		}
		return friends;
	}
}

OD_SMOKE_UI(thx_pick)
{
	FriendPickerPopup::Options opts;
	if (arg.empty() || arg == "select")
	{
		opts.selectable = true;
		opts.clearable = true;
		opts.addCaption = true;
		opts.existingMembers = 2;
	}
	else if (arg == "pick")
		opts.pickOnTap = true;
	const std::vector<GJUserScore*> friends = arg == "empty" ? std::vector<GJUserScore*>() : thxCannedFriends();
	FriendPickerPopup::create(friends, opts, nullptr, [](int accountID) { return accountID == 90102 ? 1 : (accountID == 90104 ? 2 : 0); })
		->show();
}
