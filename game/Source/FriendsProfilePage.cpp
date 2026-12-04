#include "FriendsProfilePage.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJUserScore.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "SmokeRegistry.h"
#include "GJSocialManager.h"
#include "NewThreadPopup.h"
#include "ProfilePage.h"
#include "SocialCells.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// Tab order used by the tab row (FUN_140211560 creates Friends, Following, Muted, Blocked).
	const int kTabTypes[] = {0, 3, 4, 1};
	const char* kTabLabels[] = {"Friends", "Following", "Muted", "Blocked"};

	const char* titleForType(int type)
	{
		switch (type)
		{
			case 1: return "Blocked";
			case 3: return "Following";
			case 4: return "Muted";
			default: return "Friends";
		}
	}
}

FriendsProfilePage* FriendsProfilePage::create(int type)
{
	auto ret = new FriendsProfilePage();
	if (ret && ret->init(type))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool FriendsProfilePage::init(int type)
{
	if (!PopupLayer::init())
		return false;
	_type = type;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	// panel: GJ_square01 440 x 290 centred (FUN_140211560 / FRequestProfilePage::init)
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({440.f, 290.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title: bigFont, limit 185 @0.8, at (cx, cy + 145 - 17)
	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), titleForType(type));
	_title->setPosition({cx, cy + 145.f - 17.f});
	GameToolbox::limitLabelWidth(_title, 185.f, 0.8f, 0.f);
	_mainLayer->addChild(_title, 20);

	// subtitle (non-blocked lists only): chatFont 0.6 at title - 21
	if (type != 1)
	{
		_subtitle = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"),
			"Tap on a user to view their profile");
		_subtitle->setScale(0.6f);
		_subtitle->setPosition({cx, cy + 145.f - 17.f - 21.f});
		_mainLayer->addChild(_subtitle, 10);
	}

	// totals (goldFont 0.7), at cy - 120 (FUN_1402124e0 "Total friends: %i" / "Found: %i / %i")
	_totals = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_totals->setScale(0.7f);
	_totals->setPosition({cx, cy - 120.f});
	_mainLayer->addChild(_totals, 10);

	// "Something went wrong..." (goldFont 0.6, hidden until a failure)
	_errorMsg = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorMsg->setScale(0.6f);
	_errorMsg->setPosition({cx, cy});
	_errorMsg->setVisible(false);
	_mainLayer->addChild(_errorMsg, 10);

	// loading circle in the middle until the list arrives
	_loading = LoadingCircle::create();
	_mainLayer->addChild(_loading, 10);


	// buttons: back (top-left, sizeMult 1.6), update (bottom-right, sizeMult 1.5), blocked (top-right, Friends only)
	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_backBtn_001.png"),
		[this](Node* s) { onClose(s); });
	backBtn->setSizeMult(1.6f);
	_buttonMenu->addChild(backBtn);
	backBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 220.f + 10.f, cy + 145.f - 10.f}));

	auto updateBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png"),
		[this](Node* s) { onUpdate(s); });
	updateBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(updateBtn);
	updateBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 220.f - 10.f, cy - 145.f + 10.f + 1.f}));

	if (type == 0)
	{
		auto blockedBtn = MenuItemSpriteExtra::create(
			Sprite::createWithSpriteFrameName("accountBtn_blocked_001.png"),
			[this](Node* s) { onBlocked(s); });
		_buttonMenu->addChild(blockedBtn);
		blockedBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 220.f - 10.f, cy + 145.f - 10.f}));
	}

	setupTabs();

	// user search (FUN_140214380 "userSearch"): GDTextInput under the subtitle, Enter/close runs the search
	if (type != 1)
	{
		_search = GDTextInput::create(200.f, 24.f, "Search", "bigFont.fnt");
	_search->setMaxLabelScale(0.6f);
	_search->setLabelPlaceholderScale(0.6f);
		_search->setPosition({cx, cy + 145.f - 17.f - 40.f});
		_search->onClosed = [this](GDTextInput* in) {
			if (onSearch)
				onSearch(in->getString());
		};
		_mainLayer->addChild(_search, 15);
	}

	return true;
}

void FriendsProfilePage::setupTabs()
{
	// 4 tab buttons; the selected tab uses GJ_button_02, the others GJ_button_05
	// TODO(decomp): the tab row geometry of FUN_140211560 is approximated (unresolved CCPoint constants).
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	_tabButtons.clear();
	for (int i = 0; i < 4; i++)
	{
		const bool selected = kTabTypes[i] == _type;
		auto spr = ButtonSprite::create(kTabLabels[i], 80, 0, 0.6f, false, bigFont,
			GameToolbox::getTextureString(selected ? "GJ_button_02.png" : "GJ_button_05.png"), 24.f);
		const int tabType = kTabTypes[i];
		auto btn = MenuItemSpriteExtra::create(spr, [this, tabType](Node*) { onSwitchTab(tabType); });
		btn->setSizeMult(1.2f);
		_buttonMenu->addChild(btn);
		btn->setPosition(_buttonMenu->convertToNodeSpace({cx + (i - 1.5f) * 88.f, cy + 88.f}));
		_tabButtons.push_back(btn);
	}
}

void FriendsProfilePage::showLoading(bool on)
{
	_loading->setVisible(on);
	if (on)
		_errorMsg->setVisible(false);
}

void FriendsProfilePage::setUsers(const std::vector<GJUserScore>& users, int total)
{
	showLoading(false);
	_users = users;
	_totals->setString(users.empty() ? "Nothing found" : (std::string(titleForType(_type)) + ": " + std::to_string(total)));
	setupUsersBrowser(users);
}

void FriendsProfilePage::setFailed()
{
	showLoading(false);
	_errorMsg->setVisible(true);
}

void FriendsProfilePage::setupUsersBrowser(const std::vector<GJUserScore>& users)
{
	if (_list)
		_list->removeFromParent();
	_list = nullptr;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	if (users.empty())
		return;

	auto view = ui::ListView::create();
	view->setDirection(ui::ScrollView::Direction::VERTICAL);
	view->setBounceEnabled(true);
	view->setScrollBarEnabled(false);
	view->setClippingEnabled(true);
	view->setClippingType(ui::Layout::ClippingType::SCISSOR);
	view->setContentSize({340.f, 180.f});
	int row = 0;
	for (const auto& u : users)
	{
		auto cell = GJUserCell::create(u,
			_type == 1 ? GJUserCell::Mode::Blocked : (_type == 0 ? GJUserCell::Mode::Friend : GJUserCell::Mode::Plain),
			row++, 340.f, 60.f);
		cell->onViewProfile = [](const GJUserScore& s) { ProfilePage::create(s._accountID, false)->show(); };
		cell->onSendMessage = [](const GJUserScore& s) { NewThreadPopup::openDirectMessage(s._accountID, s._userName); };
		cell->onRemoveFriend = [this](const GJUserScore& s) {
			// GD confirm: "Are you sure you want to <cl>remove</c> <cy>%s</c>?" (TODO(decomp): exact text)
			auto alert = AlertLayer::create("Remove Friend", "Are you sure you want to remove this friend?",
				"Cancel", "Remove", [](Node*) {}, [s](Node*) { GJSocialManager::getInstance()->removeFriend(s._accountID); });
			alert->show();
		};
		cell->onUnblock = [this](const GJUserScore& s) {
			auto desc = std::string("Are you sure you want to <cl>unblock</c> <cy>") + s._userName + "</c>?";
			auto alert = AlertLayer::create("Unblock user", desc, "Cancel", "Unblock",
				[](Node*) {}, [s](Node*) { GJSocialManager::getInstance()->unblockUser(s._accountID); });
			alert->show();
		};
		view->pushBackCustomItem(cell);
	}
	if (users.size() * 60.f <= 180.f)
		view->setBounceEnabled(false);

	_list = createSocialListFrame(view, 340.f, 180.f);
	_mainLayer->addChild(_list, 5);
	// TODO(decomp): list frame position (GJCommentListLayer at -170,-22.5 relative to the centre in ProfilePage) - approximated.
	_list->setPosition({cx - 170.f, cy - 110.f});
}

void FriendsProfilePage::reloadList()
{
	showLoading(true);
	GJSocialManager::getInstance()->getUserList(_type);
}

void FriendsProfilePage::onClose(Node*)
{
	close();
}

void FriendsProfilePage::onUpdate(Node*)
{
	// upd_friends (FriendsProfilePage::onUpdate): reload the current tab
	showLoading(true);
	GJSocialManager::getInstance()->getUserList(_type);
}

void FriendsProfilePage::onBlocked(Node*)
{
	// FriendsProfilePage::onBlocked opens the Blocked tab of a new page
	close();
	// TODO: FriendsProfilePage::create(1)->show() once the caller provides the parent scene
}

void FriendsProfilePage::onSwitchTab(int type)
{
	if (type == _type)
		return;
	// The page is rebuilt for the new tab (the GD code swaps the list in place; the content is the same).
	_type = type;
	showLoading(true);
	if (_list)
	{
		_list->removeFromParent();
		_list = nullptr;
	}
	_users.clear();
	GJSocialManager::getInstance()->getUserList(_type);
}

// Smoke entries: fr_list:<type> shows a canned friends list.

namespace
{
	// One user row in the getGJUserList20 key:value format (keys as GJUserScore::createWithResponse reads them).
	std::string cannedUser(const char* name, int accountID, int icon, int c1, int c2, int iconType)
	{
		char buf[256];
		std::snprintf(buf, sizeof(buf), "1:%s:2:%d:9:%d:10:%d:11:%d:14:%d:16:%d", name, accountID + 500, icon, c1, c2,
			iconType, accountID);
		return buf;
	}

	std::vector<GJUserScore> cannedUsers(int type)
	{
		static const char* names[] = {"NeonFox", "pixel_wizard", "Solar_Kite", "Nightjar", "CubeMaster9", "blue_orbit"};
		std::vector<GJUserScore> out;
		for (int i = 0; i < 6; i++)
		{
			const std::string resp = cannedUser(names[i], 90100 + type * 10 + i, 3 + i, 1 + i, 4 + i, 0);
			if (auto s = GJUserScore::createWithResponse(resp))
			{
				out.push_back(*s);
				delete s;
			}
		}
		return out;
	}
}

OD_SMOKE_UI(fr_list)
{
	const int type = arg.empty() ? 0 : std::atoi(arg.c_str());
	auto page = FriendsProfilePage::create(type);
	page->setUsers(cannedUsers(type), 6);
	page->show();
}
