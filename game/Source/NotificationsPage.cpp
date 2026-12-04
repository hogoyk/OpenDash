#include "NotificationsPage.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "AlertLayer.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "InboxCells.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "InfoAlertButton.h"
#include "ProfilePage.h"
#include "SmokeRegistry.h"
#include "SocialCells.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/network.h"

USING_NS_AX;

namespace
{
	// notifications per page (FUN_140475850: pageSize defaults to 10)
	const int kPageSize = 10;
	std::string notifKey(int page)
	{
		char buf[32];
		std::snprintf(buf, sizeof(buf), "notifications_%i", page);
		return buf;
	}
}

// NotificationsPage

NotificationsPage* NotificationsPage::create()
{
	auto ret = new (std::nothrow) NotificationsPage();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

NotificationsPage::~NotificationsPage()
{
	if (_alive) *_alive = false;
}

// NotificationsPage::init (2.209 0x474b00): 440 x 290 panel, "Notifications", back, filter, update, arrows, list
bool NotificationsPage::init()
{
	if (!PopupLayer::init())
		return false;
	_alive = std::make_shared<bool>(true);
	_pageSize = kPageSize;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({440.f, 290.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Notifications");
	_title->setPosition({cx, cy + 125.f});
	GameToolbox::limitLabelWidth(_title, 185.f, 0.8f, 0.f);
	_mainLayer->addChild(_title, 20);

	// page info (goldFont 0.5, anchor (1, 0.5)) at the top right (cx + 210, cy + 125)
	_pageInfo = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_pageInfo->setScale(0.5f);
	_pageInfo->setAnchorPoint({1.f, 0.5f});
	_pageInfo->setPosition({cx + 210.f, cy + 125.f});
	_mainLayer->addChild(_pageInfo, 20);

	_errorMsg = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorMsg->setScale(0.6f);
	_errorMsg->setPosition({cx, cy});
	_errorMsg->setVisible(false);
	_mainLayer->addChild(_errorMsg, 10);

	_loading = LoadingCircle::create();
	_loading->setPosition({cx, cy});
	_mainLayer->addChild(_loading, 10);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	_mainLayer->addChild(_menu, 30);

	// back (GJ_backBtn 1.6) at (cx - 210, cy + 135): closes to the own profile (onClose 0x475500)
	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_backBtn_001.png"),
		[this](Node* s) { onClose(s); });
	backBtn->setSizeMult(1.6f);
	_menu->addChild(backBtn);
	backBtn->setPosition(_menu->convertToNodeSpace({cx - 210.f, cy + 135.f}));

	// filter (GJ_optionsBtn02_001, scale 0.8) at (cx - 210, cy - 134) (GD 0x4751d9..0x47526b)
	auto filterSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
	filterSpr->setScale(0.8f);
	auto filterBtn = MenuItemSpriteExtra::create(filterSpr, [this](Node* s) { onFilter(s); });
	_menu->addChild(filterBtn);
	filterBtn->setPosition(_menu->convertToNodeSpace({cx - 210.f, cy - 134.f}));

	// update (GJ_updateBtn 1.5) at (cx + 210, cy - 134)
	_updateBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png"),
		[this](Node* s) { onUpdate(s); });
	_updateBtn->setSizeMult(1.5f);
	_menu->addChild(_updateBtn);
	_updateBtn->setPosition(_menu->convertToNodeSpace({cx + 210.f, cy - 134.f}));

	// page arrows (GJ_arrow_01_001, 0.8; the next one flipped) at cx -/+ 195
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSpr->setScale(0.8f);
	_prevBtn = MenuItemSpriteExtra::create(prevSpr, [this](Node* s) { onPrevPage(s); });
	_menu->addChild(_prevBtn);
	_prevBtn->setPosition(_menu->convertToNodeSpace({cx - 195.f, cy}));

	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setScale(0.8f);
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node* s) { onNextPage(s); });
	_menu->addChild(_nextBtn);
	_nextBtn->setPosition(_menu->convertToNodeSpace({cx + 195.f, cy}));
	_prevBtn->setVisible(false);
	_nextBtn->setVisible(false);

	loadPage(0);
	return true;
}

// loadPage (2.209 0x4755d0): the page buttons reset, the list is cleared, "notifications_<page>" is requested
void NotificationsPage::loadPage(int page)
{
	_page = std::max(0, page);
	_errorMsg->setVisible(false);
	_loading->setVisible(true);
	_prevBtn->setVisible(false);
	_nextBtn->setVisible(false);
	const auto alive = _alive;
	const int wanted = _page;
	InboxNet::getNotifications(_page, _total, [this, alive, wanted](const std::string& key, bool ok, const InboxNet::NotificationsPage& page) {
		if (!*alive || key != notifKey(wanted) || ignoreNetwork)
			return;
		if (!ok)
			showFailed();
		else
			showNotifications(page, wanted);
	});
}

// loadNotifications finished (2.209 0x475850): the list and "%i to %i of %i" or "No notifications yet"
void NotificationsPage::showNotifications(const InboxNet::NotificationsPage& page, int requestedPage)
{
	_page = requestedPage;
	_total = page.total;
	_loading->setVisible(false);
	setupNotifications(page.notifications);
	setupPageInfo(page.total, static_cast<int>(page.notifications.size()));
	if (page.notifications.empty())
	{
		_errorMsg->setString("No notifications yet");
		_errorMsg->setVisible(true);
	}
}

// FUN_1404759e0 (2.209 0x4759e0): "Something went wrong" and the list is cleared
void NotificationsPage::showFailed()
{
	_loading->setVisible(false);
	_errorMsg->setString("Something went wrong");
	_errorMsg->setVisible(true);
}

// setupPageInfo (2.209 0x475850): "%i to %i of %i" = (page*size + 1, page*size + count, total)
void NotificationsPage::setupPageInfo(int total, int count)
{
	if (total <= 0 || count <= 0)
	{
		_pageInfo->setString("");
	}
	else
	{
		const int first = _page * _pageSize;
		char buf[64];
		std::snprintf(buf, sizeof(buf), "%i to %i of %i", first + 1, first + count, total);
		_pageInfo->setString(buf);
	}
	_prevBtn->setVisible(_page > 0);
	_nextBtn->setVisible(total > (_page + 1) * _pageSize);
}

void NotificationsPage::setupNotifications(const std::vector<GJNotification>& items)
{
	if (_list)
		_list->removeFromParent();
	_list = nullptr;
	_cells.clear();
	if (items.empty())
		return;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	auto view = ui::ListView::create();
	view->setDirection(ui::ScrollView::Direction::VERTICAL);
	view->setBounceEnabled(items.size() * 60.f > 196.f);
	view->setScrollBarEnabled(false);
	view->setClippingEnabled(true);
	view->setClippingType(ui::Layout::ClippingType::SCISSOR);
	view->setContentSize({340.f, 196.f});
	int index = 0;
	for (const auto& n : items)
	{
		auto cell = GJNotificationCell::create(n, index++, 340.f, 40.f);
		_cells.push_back(cell);
		view->pushBackCustomItem(cell);
	}
	_list = createSocialListFrame(view, 340.f, 196.f);
	_mainLayer->addChild(_list, 5);
	_list->setPosition({cx - 170.f, cy - 103.f});
}

// onUpdate (2.209 0x475430): "upd_notifications", once per 5 s: stamp, then the current page again
void NotificationsPage::onUpdate(Node*)
{
	if (InboxNet::updateTimeLeft("upd_notifications") != 0)
		return;
	InboxNet::makeTimeStamp("upd_notifications");
	loadPage(_page);
}

void NotificationsPage::onPrevPage(Node*)
{
	loadPage(_page - 1);
}

void NotificationsPage::onNextPage(Node*)
{
	loadPage(_page + 1);
}

// onClose (2.209 0x475500): the own profile. TODO(decomp): 2.209 passes (accountID - userID); accountID is used here.
void NotificationsPage::onClose(Node*)
{
	auto profile = ProfilePage::create(GameToolbox::accountID(), true);
	if (profile)
		profile->show();
	close();
}

// FUN_1404752f0 (2.209 0x4752f0): the filter popup, remembered mask (+0x3f0) and the page reset on change
void NotificationsPage::onFilter(Node*)
{
	const int mask = InboxNet::notificationMask();
	const auto alive = _alive;
	auto popup = NotificationFilterPopup::create(mask, [this, alive](int) {
		if (!*alive)
			return;
		// NotificationFilterPopup::onClose (0x476c40): a changed mask reloads the list from page 0
		loadPage(0);
	});
	popup->show();
}

// NotificationFilterPopup

NotificationFilterPopup* NotificationFilterPopup::create(int mask, std::function<void(int)> onMaskChanged)
{
	auto ret = new (std::nothrow) NotificationFilterPopup();
	if (ret && ret->init(mask, std::move(onMaskChanged)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// NotificationFilterPopup (2.209 0x475f00): SetupTriggerPopup 360 x 240, seven toggles (bits from FUN_140476870, gv "0240"
// inverse toggle FUN_140476b90). TODO(decomp): addTitle position and which label goes with which bit.
bool NotificationFilterPopup::init(int mask, std::function<void(int)> onMaskChanged)
{
	if (!PopupLayer::init())
		return false;
	_mask = mask;
	_onMaskChanged = std::move(onMaskChanged);
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({360.f, 240.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title (SetupTriggerPopup::addTitle): TODO(decomp) exact position; cy + 100 keeps it clear of the headers
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Notifications");
	title->setPosition({cx, cy + 100.f});
	GameToolbox::limitLabelWidth(title, 185.f, 0.8f, 0.f);
	_mainLayer->addChild(title, 10);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// close (GJ_closeBtn 0.8, a plain item)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto close_ = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { close(); });
	menu->addChild(close_);
	close_->setPosition(menu->convertToNodeSpace({cx - 172.f, cy + 108.f}));

	// info button: Public / Personal explanation (InfoAlertButton 0.7)
	auto info = InfoAlertButton::create("Notifications",
		"<cy>Public:</c> what friends and creators you follow do.\n<cg>Personal:</c> milestones for your own levels and profile.\n",
		0.7f);
	menu->addChild(info);
	info->setPosition(menu->convertToNodeSpace({cx + 162.f, cy + 102.f}));

	// column headers (goldFont 0.6)
	auto publicLbl = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Public");
	publicLbl->setScale(0.6f);
	publicLbl->setPosition({cx - 83.f, cy + 68.f});
	_mainLayer->addChild(publicLbl, 10);
	auto personalLbl = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Personal");
	personalLbl->setScale(0.6f);
	personalLbl->setPosition({cx + 75.f, cy + 68.f});
	_mainLayer->addChild(personalLbl, 10);

	// the toggles: bit or game variable, position, label (TODO(decomp): label to bit mapping)
	struct Row
	{
		const char* label;
		int bit;      // -1 = the game variable "0240" row
		float x, y;
	};
	const Row rows[] = {
		{"Friend Uploads", 0, cx - 140.f, cy + 40.f},
		{"Followed Uploads", 1, cx - 140.f, cy + 4.f},
		{"Downloads", 2, cx + 25.f, cy + 40.f},
		{"Followers", 4, cx + 25.f, cy + 4.f},
		{"Friend Rates", 6, cx - 140.f, cy - 32.f},
		{"", 5, cx + 25.f, cy - 32.f},
		{"", -1, cx - 140.f, cy - 68.f},
	};
	for (const auto& row : rows)
	{
		const int bit = row.bit;
		const bool toggled = bit >= 0 ? (_mask & (1 << bit)) != 0 : GameManager::getInstance()->getGameVariable("0240") == false;
		auto cb = [this, bit](MenuItemToggler* t) {
			if (bit < 0)
			{
				// FUN_140476b90: the inverse of the variable "0240"
				GameManager::getInstance()->setGameVariable("0240", !GameManager::getInstance()->getGameVariable("0240"));
				return;
			}
			// ON = the bit is set (FUN_140476870 reads the toggles from the same mask); the mask is the gv_0239 value
			if (t->isToggled())
				_mask |= 1 << bit;
			else
				_mask &= ~(1 << bit);
			GameManager::getInstance()->set<int>("gv_0239", _mask);
			if (_onMaskChanged)
				_onMaskChanged(_mask);
		};
		createToggleButton(row.label, cb, toggled, menu, {row.x, row.y}, _mainLayer, 0.7f, 0.5f, 100.f, {0.f, 0.f},
			"goldFont.fnt", false);
	}
	return true;
}

// Smoke entries: ui:inbox_notif (canned notifications through the real parser), ui:inbox_filter.
namespace
{
	// "<record>|...#<total>:<offset>:<count>"; record = 1:id:2:type:3:name:4:b64url(text):5:b64url(text2):6:age:7:flag
	std::string cannedNotifications()
	{
		const char* texts[] = {"U29tZW9uZSBsaWtlZCB5b3VyIGxldmVs", "WW91IHJlYWNoZWQgYSBtaWxlc3RvbmU", "TmV3IGZvbGxvd2Vy",
							   "UXVlc3QgY29tcGxldGU"};
		const char* names[] = {"NeonFox", "pixel_wizard", "Solar_Kite", "Nightjar"};
		const char* ages[] = {"2 days", "5 hours", "1 week", "3 days"};
		std::string out;
		for (int i = 0; i < 4; i++)
		{
			if (i) out += "|";
			out += "1:" + std::to_string(4000 + i) + ":2:" + std::to_string(2 + i * 2) + ":3:" + names[i] + ":4:" + texts[i] +
				   ":5:" + "" + ":6:" + ages[i] + ":7:" + (i % 2 ? "1" : "0") + ":8:" + std::to_string(700 + i) +
				   ":9:" + std::to_string(5 + i);
		}
		out += "#4:0:4";
		return out;
	}
}

OD_SMOKE_UI(inbox_notif)
{
	auto page = NotificationsPage::create();
	page->ignoreNetwork = true;
	page->show();
	InboxNet::NotificationsPage parsed;
	if (InboxNet::parseNotifications(cannedNotifications(), parsed))
		page->showNotifications(parsed, 0);
}

OD_SMOKE_UI(inbox_filter)
{
	const int mask = arg.empty() ? 0xffff : std::atoi(arg.c_str());
	NotificationFilterPopup::create(mask, [](int) {})->show();
}
