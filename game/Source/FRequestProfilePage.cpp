#include "FRequestProfilePage.h"

#include "FriendRequestPopup.h"
#include "ProfilePage.h"
#include "GJSocialManager.h"

#include <cstdio>
#include <algorithm>
#include <cstdlib>

#include "AlertLayer.h"
#include "CCSpriteGrayscale.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJUserScore.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SmokeRegistry.h"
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
	// Tab titles (FUN_14020f960): 0 Friend Requests, 1 Sent Requests, 2 Ignored Requests.
	const char* kTabTitles[] = {"Friend Requests", "Sent Requests", "Ignored Requests"};
	// Tab icons (0x211b40): inbox / sent / ignore "On" sprites of the thread buttons.
	const char* kTabSprites[] = {"threadBtn_inboxOn_001.png", "threadBtn_sentOn_001.png", "threadBtn_ignoreOn_001.png"};

	// 0x6c4d0(frame, on, colour): child 1 = the sprite, child 2 = its grey copy (opacity 215, the colour, luminance
	// 0.2415 / 0.828 / 0.0805); one of the two shows
	Node* createTabNode(const char* frame, bool on, Color32 colour)
	{
		auto onSpr = Sprite::createWithSpriteFrameName(frame);
		auto offSpr = CCSpriteGrayscale::createWithSpriteFrameName(frame);
		offSpr->setColor(colour);
		offSpr->setOpacity(215);   // (after the colour: setColor clobbers opacity here)
		CCSpriteGrayscale::setLuminance(offSpr, 0.2415f, 0.828f, 0.0805f);
		auto node = Node::create();
		const Size cs = onSpr->getContentSize();
		node->setContentSize(cs);
		onSpr->setPosition(cs * 0.5f);
		onSpr->setTag(1);
		node->addChild(onSpr);
		offSpr->setPosition(cs * 0.5f);
		offSpr->setTag(2);
		node->addChild(offSpr);
		onSpr->setVisible(on);
		offSpr->setVisible(!on);
		return node;
	}
}

FRequestProfilePage* FRequestProfilePage::create(int tab)
{
	auto ret = new FRequestProfilePage();
	if (ret && ret->init(tab))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool FRequestProfilePage::init(int tab)
{
	if (!PopupLayer::init())
		return false;
	_tab = tab;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({440.f, 290.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title (bigFont, limit 185 @0.8) at (cx, cy + 145 - 17); subtitle chatFont 0.6 at -20
	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), kTabTitles[tab]);
	_title->setPosition({cx, cy + 145.f - 17.f});
	GameToolbox::limitLabelWidth(_title, 185.f, 0.8f, 0.f);
	_mainLayer->addChild(_title, 20);

	_subtitle = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"),
		"Tap on a user to view their profile");
	_subtitle->setScale(0.6f);
	_subtitle->setPosition({cx, cy + 145.f - 17.f - 20.f});
	_mainLayer->addChild(_subtitle, 10);

	_pageInfo = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_pageInfo->setScale(0.5f);
	_pageInfo->setPosition({cx, cy - 120.f});
	_mainLayer->addChild(_pageInfo, 10);

	_errorMsg = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorMsg->setScale(0.6f);
	_errorMsg->setPosition({cx, cy});
	_errorMsg->setVisible(false);
	_mainLayer->addChild(_errorMsg, 10);

	_loading = LoadingCircle::create();
	_mainLayer->addChild(_loading, 10);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_backBtn_001.png"),
		[this](Node* s) { onClose(s); });
	backBtn->setSizeMult(1.6f);
	_buttonMenu->addChild(backBtn);
	backBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 220.f + 10.f, cy + 145.f - 10.f}));

	// delete / ignore of the selected rows (ButtonSprite "Ignore" or "Delete", GJ_button_06) and the "All" toggler
	const bool ignoredTab = tab == 2;
	auto delSpr = ButtonSprite::create(ignoredTab ? "Delete" : "Ignore", 60, 0, 0.6f, false,
		GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
	auto delBtn = MenuItemSpriteExtra::create(delSpr, [this](Node* s) { onDeleteSelected(s); });
	delBtn->setSizeMult(1.2f);
	_buttonMenu->addChild(delBtn);
	delBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 185.f, cy - 124.f}));

	auto onSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto offSpr = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	onSpr->setScale(0.7f);
	offSpr->setScale(0.7f);
	_toggleAll = MenuItemToggler::create(offSpr, onSpr, [this](MenuItemToggler* t) { onToggleAllObjects(t); });
	_buttonMenu->addChild(_toggleAll);
	_toggleAll->setPosition(_buttonMenu->convertToNodeSpace({cx - 130.f, cy - 124.f}));
	auto allLbl = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "All");
	allLbl->setScale(0.7f);
	allLbl->setPosition({cx - 110.f, cy - 124.f});
	_mainLayer->addChild(allLbl, 10);

	// update (bottom-right, sizeMult 1.5)
	auto updateBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png"),
		[this](Node* s) { onUpdate(s); });
	updateBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(updateBtn);
	updateBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 220.f - 10.f, cy - 145.f + 10.f + 1.f}));

	// page arrows (GJ_arrow_01_001 at 0.8, the next one flipped) at cx -/+ 195
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSpr->setScale(0.8f);
	_prevBtn = MenuItemSpriteExtra::create(prevSpr, [this](Node* s) { onPrevPage(s); });
	_buttonMenu->addChild(_prevBtn);
	_prevBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 195.f, cy}));
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setScale(0.8f);
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node* s) { onNextPage(s); });
	_buttonMenu->addChild(_nextBtn);
	_nextBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 195.f, cy}));

	// request tabs: thread-button icons in a column on the left edge (0x211b40)
	setupTabs();

	// user search (FUN_14020e3b0 "userSearch"): text field under the subtitle
	_search = GDTextInput::create(200.f, 24.f, "Search", "bigFont.fnt");
	_search->setMaxLabelScale(0.6f);
	_search->setLabelPlaceholderScale(0.6f);
	_search->setPosition({cx, cy + 145.f - 17.f - 40.f});
	_search->onClosed = [this](GDTextInput* in) {
		if (onSearch)
			onSearch(this, in->getString());
	};
	_mainLayer->addChild(_search, 15);

	return true;
}

// 0x211b40: built once (colour (240, 240, 240), size mult 1.2, tag = tab, at (cx - 220 + 26, cy + 68 - 37 i)); later
// calls only flip the on / off children
void FRequestProfilePage::setupTabs()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	for (int i = 0; i < 3; i++)
	{
		if (i < (int)_tabNodes.size() && _tabNodes[i])
		{
			if (auto on = _tabNodes[i]->getChildByTag(1)) on->setVisible(i == _tab);
			if (auto off = _tabNodes[i]->getChildByTag(2)) off->setVisible(i != _tab);
			continue;
		}
		Node* node = createTabNode(kTabSprites[i], i == _tab, Color32(240, 240, 240));
		_tabNodes.push_back(node);
		auto btn = MenuItemSpriteExtra::create(node, [this, i](Node*) { onSwitchTab(i); });
		btn->setTag(i);
		btn->setSizeMult(1.2f);
		_buttonMenu->addChild(btn);
		btn->setPosition(_buttonMenu->convertToNodeSpace({(cx - 220.f) + 26.f, (cy + 68.f) - (float)(37 * i)}));
		_tabButtons.push_back(btn);
	}
}

void FRequestProfilePage::untoggleAll()
{
	if (_toggleAll && _toggleAll->isToggled())
		_toggleAll->toggle(false);
	for (auto* c : _cells)
		c->setSelected(false);
}

void FRequestProfilePage::setRequests(const std::vector<FriendRequestRow>& rows, int total, int offset, int count)
{
	_loading->setVisible(false);
	_errorMsg->setVisible(false);
	_rows = rows;
	_total = total;
	_offset = offset;
	_count = count;
	setupRequestsBrowser(rows);
	setupPageInfo();
	if (rows.empty())
		setFailed(true);
}

void FRequestProfilePage::setFailed(bool empty)
{
	_loading->setVisible(false);
	// loadFRequestsFailed 0x212c60: code -2 -> "Nothing found", else "Something went wrong"
	_errorMsg->setString(empty ? "Nothing found" : "Something went wrong");
	_errorMsg->setVisible(true);
}

void FRequestProfilePage::setupRequestsBrowser(const std::vector<FriendRequestRow>& rows)
{
	if (_list)
		_list->removeFromParent();
	_list = nullptr;
	_cells.clear();
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	if (rows.empty())
		return;

	auto view = ui::ListView::create();
	view->setDirection(ui::ScrollView::Direction::VERTICAL);
	view->setBounceEnabled(true);
	view->setScrollBarEnabled(false);
	view->setClippingEnabled(true);
	view->setClippingType(ui::Layout::ClippingType::SCISSOR);
	view->setContentSize({340.f, 180.f});
	const bool selectable = _tab != 1;   // Sent Requests has no checkboxes
	int index = 0;
	for (const auto& r : rows)
	{
		auto cell = GJRequestCell::create(r, selectable, index++, 340.f, 60.f);
		cell->onToggle = [this](const FriendRequestRow&, bool) {};
		cell->onViewRequest = [this](const FriendRequestRow& r) { FriendRequestPopup::create(r, _tab == 1, _tab == 2)->show(); };
		cell->onViewProfile = [](const FriendRequestRow& r) { ProfilePage::create(r.user._accountID, false)->show(); };
		_cells.push_back(cell);
		view->pushBackCustomItem(cell);
	}
	if (rows.size() * 60.f <= 180.f)
		view->setBounceEnabled(false);

	_list = createSocialListFrame(view, 340.f, 180.f);
	_mainLayer->addChild(_list, 5);
	// setupCommentsBrowser 0x212a40: at ((winW - 340) / 2, winH / 2 - 100)
	_list->setPosition({cx - 170.f, cy - 100.f});
}

void FRequestProfilePage::setupPageInfo()
{
	// setupPageInfo 0x212d40: the server's "total:offset:count" -> "%i to %i of %i" (offset + 1, min(offset + count,
	// total), total); prev while offset != 0, next while offset + count < total
	const int last = _offset + _count >= _total ? _total : _offset + _count;
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%i to %i of %i", _offset + 1, last, _total);
	_pageInfo->setString(buf);
	_prevBtn->setVisible(_offset != 0);
	_nextBtn->setVisible(_offset + _count < _total);
}

void FRequestProfilePage::reloadPage()
{
	loadPage(_page);
}

void FRequestProfilePage::loadPage(int page)
{
	_page = std::max(0, page);
	_loading->setVisible(true);
	_errorMsg->setVisible(false);
	if (onRequestPage)
		onRequestPage(this, _tab, _page);
}

void FRequestProfilePage::onClose(Node*)
{
	close();
}

void FRequestProfilePage::onUpdate(Node*)
{
	// upd_requests: reload the current page of the current tab
	loadPage(_page);
}

void FRequestProfilePage::onPrevPage(Node*)
{
	if (_page > 0)
		loadPage(_page - 1);
}

void FRequestProfilePage::onNextPage(Node*)
{
	loadPage(_page + 1);
}

void FRequestProfilePage::onSwitchTab(int tab)
{
	if (tab == _tab)
		return;
	_tab = tab;
	_title->setString(kTabTitles[tab]);
	GameToolbox::limitLabelWidth(_title, 185.f, 0.8f, 0.f);
	setupTabs();
	untoggleAll();
	_page = 0;
	loadPage(0);
}

void FRequestProfilePage::onToggleAllObjects(MenuItemToggler* t)
{
	for (auto* c : _cells)
		c->setSelected(t->isToggled());
}

void FRequestProfilePage::onDeleteSelected(Node*)
{
	std::vector<int> ids;
	for (auto* c : _cells)
		if (c->selected)
			ids.push_back(c->row.user._accountID);
	// 0x210fe0: nothing selected -> "Nothing here..." (OK, 250)
	if (ids.empty())
	{
		AlertLayer::create("Nothing here...", "No requests selected.", "OK", 250.f, nullptr)->show();
		return;
	}
	// the Sent tab deletes, the other two ignore (Back / <action> on GJ_button_06, 380); the confirm (0x211400) sends
	// deleteFriendRequests(ids, isSender = the Sent tab)
	const bool sentTab = _tab == 1;
	auto alert = AlertLayer::create(sentTab ? "Delete" : "Ignore",
		sentTab ? "Are you sure you want to <cr>delete</c> the selected <cg>requests</c>?"
				: "Ignore the selected <cg>requests</c>?\n<cy>They won't be notified.\nChange your mind under Ignored.</c>",
		"Back", sentTab ? "Delete" : "Ignore", 380.f, [](Node*) {},
		[ids, sentTab](Node*) { GJSocialManager::getInstance()->deleteFriendRequests(ids, sentTab); });
	if (alert->button2())
		if (auto* bs = dynamic_cast<ButtonSprite*>(alert->button2()->getNormalImage()))
			bs->updateBGImage(GameToolbox::getTextureString("GJ_button_06.png"));
	alert->show();
}

// Smoke entries: fr_req:<tab> shows canned friend requests (sender data in the GJUserScore key:value format).

namespace
{
	std::vector<FriendRequestRow> cannedRequests(int tab)
	{
		static const char* names[] = {"NeonFox", "pixel_wizard", "Solar_Kite", "Nightjar"};
		static const char* comments[] = {"hey, love your levels!", "", "want to play together?", ""};
		static const char* ages[] = {"2 days ago", "5 hours ago", "1 week ago", "3 days ago"};
		std::vector<FriendRequestRow> out;
		for (int i = 0; i < 4; i++)
		{
			char buf[256];
			std::snprintf(buf, sizeof(buf), "1:%s:2:%d:9:%d:10:%d:11:%d:14:0:16:%d", names[i], 700 + i, 5 + i, 2 + i,
				6 + i, 9000 + tab * 10 + i);
			auto s = GJUserScore::createWithResponse(buf);
			if (!s)
				continue;
			FriendRequestRow r;
			r.user = *s;
			delete s;
			r.requestID = 300 + tab * 10 + i;
			r.comment = comments[i];
			r.timeAgo = ages[i];
			r.isNew = i == 0 && tab == 0;
			out.push_back(r);
		}
		return out;
	}
}

OD_SMOKE_UI(fr_req)
{
	const int tab = arg.empty() ? 0 : std::atoi(arg.c_str());
	auto page = FRequestProfilePage::create(tab);
	page->onRequestPage = [](FRequestProfilePage* p, int t, int) { p->setRequests(cannedRequests(t), 4, 0, 4); };
	page->show();
	page->reloadPage();
}
