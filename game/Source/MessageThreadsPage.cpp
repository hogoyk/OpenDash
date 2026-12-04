#include "MessageThreadsPage.h"
#include <algorithm>
#include <new>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameLevelManager.h"
#include "InvitesPopup.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MessagesProfilePage.h"
#include "NewThreadPopup.h"
#include "ThreadCells.h"
#include "ThreadViewPopup.h"
#include "GDTextInput.h"
#include "OnlineUI.h"
#include "InfoAlertButton.h"
#include "CommentCell.h"
#include "FriendPickerPopup.h"
#include <fmt/format.h>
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
	const char* kObserverThreads = "ThreadsChangedNotification";           // GD 0xd1cb0 / FUN_1400d5030
	const char* kObserverSelection = "ThreadSelectionChangedNotification"; // GD FUN_1400d54c0
	const char* kRefreshKey = "threadInboxUpdate";                         // GD FUN_1400d7240
	const float kRefreshCooldown = 5.0f;                                   // GD FUN_1400d7240 (DAT_140830e38)
}

// Delegate for the getThreads response (GD: the GJThreadDelegate subobject of the page, +0x2a0 in GD).
class ThreadsPageDelegate : public GJThreadDelegate
{
public:
	MessageThreadsPage* page = nullptr;
	std::shared_ptr<bool> alive;
	void threadsFinished(int pageIndex, const std::vector<GJMessageThread>& threads, int totalPages,
		const std::string& error) override
	{
		if (!alive || !*alive || !page)
			return;
		page->onThreadsLoaded(pageIndex, threads, totalPages, error);
	}
};

MessageThreadsPage* MessageThreadsPage::create()
{
	auto ret = new (std::nothrow) MessageThreadsPage();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

MessageThreadsPage::~MessageThreadsPage()
{
	if (_alive) *_alive = false;
	for (int h : _observerHandles)
		GJThreadManager::shared()->removeObserver(h);
	delete _delegate;
}

// GD FUN_1400d3660 (RVA 0xd3660), the ported layout. Coordinates are window-centre relative as in GD.
bool MessageThreadsPage::init()
{
	if (!PopupLayer::init())
		return false;
	_alive = std::make_shared<bool>(true);
	_delegate = new ThreadsPageDelegate();
	_delegate->page = this;
	_delegate->alive = _alive;

	buildFrame();
	buildButtons();
	buildTabs();

	// observers (GD 0xd1cb0 addObserver calls)
	auto alive = _alive;
	_observerHandles.push_back(GJThreadManager::shared()->addObserver(kObserverThreads, [this, alive](const std::string&) {
		if (*alive) onThreadsChanged();
	}));
	_observerHandles.push_back(GJThreadManager::shared()->addObserver(kObserverSelection, [this, alive](const std::string&) {
		if (*alive) onSelectionChanged();
	}));

	// GD FUN_1400d4e00(this, 0, 0): the first page of the All tab
	_tab = 0;
	updateTabs();
	loadPage(0);
	return true;
}

// Frame, title, the empty / error / loading labels (GD init 0xd3660 up to the menu).
void MessageThreadsPage::buildFrame()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	_content = Node::create();
	_mainLayer->addChild(_content);

	// 440 x 300 GJ_square01 (GD: CCScale9Sprite rect (0,0,80,80)) centred on (cx, cy)
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({440.f, 300.f});
	bg->setPosition({cx, cy});
	_content->addChild(bg, -2);

	// title "Messages", bigFont, scale 0.5, at (cx, cy + 135)
	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Messages");
	_title->setScale(0.5f);
	_title->setPosition({cx, cy + 135.f});
	_content->addChild(_title);


	_loading = LoadingCircle::create();
	_content->addChild(_loading, 10);
	_loading->setVisible(false);

	// error label (goldFont, scale 0.6, hidden) at (cx, cy); empty label (chatFont, black, opacity 150) at (cx, cy-137)
	_errorLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorLabel->setScale(0.6f);
	_errorLabel->setPosition({cx, cy});
	_errorLabel->setVisible(false);
	_content->addChild(_errorLabel, 10);

	_emptyLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), " ");
	_emptyLabel->setColor(Color32(0, 0, 0));
	_emptyLabel->setOpacity(150);
	_emptyLabel->setPosition({cx, cy - 137.f});
	_emptyLabel->setVisible(false);
	_content->addChild(_emptyLabel, 0);

	// search box (init 0xd3cbe): square02b_small 150 x 24 and the text input (FUN_140070750, "Search name or title")
	const float boxL = cx - 170.f, boxR = cx - 20.f;
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	box->setContentSize({boxR - boxL, 24.f});
	box->setColor(Color32(0, 0, 0, 255));
	box->setOpacity(100);
	box->setPosition({(boxR + boxL) * 0.5f, (cy + 145.f) - 39.f});
	_content->addChild(box, 1);
	_searchInput = OnlineUI::textField((boxR - boxL) - 12.f, 24.f, "Search name or title", 30);
	_searchInput->setPosition({(boxR + boxL) * 0.5f, (cy + 145.f) - 39.f});
	_content->addChild(_searchInput, 2);

	// page label (chatFont 0.5) at (cx, cy-145+8)
	_pageLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
	_pageLabel->setScale(0.5f);
	_pageLabel->setPosition({cx, (cy - 145.f) + 8.f});
	_content->addChild(_pageLabel, 5);
}

// Menu buttons: back, Legacy, New, Invites, refresh, the collapse arrow and the page arrows (GD init 0xd3660).
void MessageThreadsPage::buildButtons()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	_content->addChild(_menu, 10);

	// back GJ_backBtn_001 scale 0.8, press 1.5, at (cx - 215, cy + 140)
	auto backSpr = Sprite::createWithSpriteFrameName("GJ_backBtn_001.png");
	backSpr->setScale(0.8f);
	auto back = MenuItemSpriteExtra::create(backSpr, [this](Node* s) { onClose(s); });
	back->setSizeMult(1.5f);
	_menu->addChild(back);
	back->setPosition(_menu->convertToNodeSpace({cx - 215.f, cy + 140.f}));

	// "Messaging Rules" InfoAlertButton (scale 0.5) left of the title: (title.x - title width * 0.5 - 14, title.y)
	auto rules = InfoAlertButton::create("Messaging Rules", "1. <cr>Do not</c> harass, threaten, or bully other players.\n2. <cr>Do not</c> share personal info such as your address, passwords, or contact details.\n3. <cr>Do not</c> spam, scam, or send inappropriate content.\n4. <cr>Do not</c> try to bypass filters or safety systems.\n<cy>Messages are filtered automatically and may be reviewed when reported or flagged for safety.</c>\n<cl>Report or Block users who break these rules.</c>", 0.5f);
	_menu->addChild(rules);
	rules->setPosition(_menu->convertToNodeSpace(_title->getPosition() - Vec2(_title->getContentSize().width * _title->getScale() * 0.5f + 14.f, 0.f)));

	// Legacy ButtonSprite (width 48, height 22, GJ_button_04, scale 0.8), press 1.2, at (cx + 188, cy + 133)
	auto legacySpr = ButtonSprite::create("Legacy", 48, 0, 0.4f, false, bigFont, GameToolbox::getTextureString("GJ_button_04.png"), 22.f);
	legacySpr->setScale(0.8f);
	auto legacy = MenuItemSpriteExtra::create(legacySpr, [this](Node* s) { onLegacy(s); });
	legacy->setSizeMult(1.2f);
	_menu->addChild(legacy);
	legacy->setPosition(_menu->convertToNodeSpace({cx + 188.f, cy + 133.f}));

	// New ButtonSprite (width 72, height 26, GJ_button_01), scale 0.8, press 1.1. x = (cx + 169) - w * 0.8 * 0.5, y = cy + 105
	auto newSpr = ButtonSprite::create("New", 72, 0, 0.4f, false, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
	newSpr->setScale(0.8f);
	auto newBtn = MenuItemSpriteExtra::create(newSpr, [this](Node* s) { onNew(s); });
	newBtn->setSizeMult(1.1f);
	_menu->addChild(newBtn);
	const float newW = newSpr->getContentSize().width;
	newBtn->setPosition(_menu->convertToNodeSpace({cx + 169.f - newW * 0.8f * 0.5f, cy + 105.f}));

	// search / clear / user-filter buttons (init 0xd3f3d): GJ_longBtn06 / 07 / 05 scaled to the New button's height,
	// size mult 1.2, at y = cy+145-39-1
	const float longH = Sprite::createWithSpriteFrameName("GJ_longBtn06_001.png")->getContentSize().height;
	const float longScale = newSpr->getContentSize().height * 0.8f / longH;
	const float longW = Sprite::createWithSpriteFrameName("GJ_longBtn06_001.png")->getContentSize().width * longScale;
	auto mkLong = [&](const char* frame, std::function<void(Node*)> cb) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		spr->setScale(longScale);
		auto item = MenuItemSpriteExtra::create(spr, std::move(cb));
		item->setSizeMult(1.2f);
		_menu->addChild(item);
		return item;
	};
	const float rowY = ((cy + 145.f) - 39.f) - 1.f;
	const float searchX = (cx - 20.f) + 4.f + longW * 0.5f;
	mkLong("GJ_longBtn06_001.png", [this](Node*) { onSearch(); })->setPosition(_menu->convertToNodeSpace({searchX, rowY}));
	mkLong("GJ_longBtn07_001.png", [this](Node*) { onClearSearch(); })->setPosition(_menu->convertToNodeSpace({searchX + longW + 4.f, rowY}));
	// FUN_1400d6920: FriendPickerPopup (filter the list by users). TODO(decomp): the picked users are not sent yet.
	auto users = mkLong("GJ_longBtn05_001.png", [](Node*) {});
	users->setPosition(_menu->convertToNodeSpace({longW * 1.5f + searchX + 4.f + 28.f, rowY}));
	_userFilterCount = Label::createWithBMFont(bigFont, "");
	_userFilterCount->setScale(0.6f);
	_userFilterCount->setPosition({longW / longScale - 8.f, 10.f});
	users->addChild(_userFilterCount, 1);

	// Invites accountBtn_invites at (cx + 194, cy + 68), "Invites" label under it, red count badge on its top-right corner
	auto invSpr = Sprite::createWithSpriteFrameName("accountBtn_invites_001.png");
	_invitesBtn = MenuItemSpriteExtra::create(invSpr, [this](Node* s) { onInvites(s); });
	_invitesBtn->setSizeMult(1.2f);
	_menu->addChild(_invitesBtn);
	_invitesBtn->setPosition(_menu->convertToNodeSpace({cx + 194.f, cy + 68.f}));
	auto invLabel = Label::createWithBMFont(bigFont, "Invites");
	invLabel->setScale(0.25f);
	invLabel->setOpacity(140);
	invLabel->setPosition({cx + 194.f, cy + 45.5f});
	_content->addChild(invLabel, 5);
	auto ball = Sprite::createWithSpriteFrameName("d_ball_01_001.png");
	ball->setScale(0.6f);
	ball->setColor(Color32(255, 0, 0));
	ball->setPosition({invSpr->getContentSize().width - 4.f, invSpr->getContentSize().height - 4.f});
	invSpr->addChild(ball, 1);
	_inviteCount = Label::createWithBMFont(bigFont, "");
	_inviteCount->setPosition({ball->getContentSize().width * 0.5f, ball->getContentSize().height * 0.5f});
	ball->addChild(_inviteCount);
	ball->setVisible(false);   // GD shows the badge only while invites are pending (count > 0)

	// selection bar (FUN_1403a6340 at (cx-220+21, cy-145+16)): select-all, the "(%i)" count at +31, mark-read at +63,
	// delete at +99
	const Vec2 bar{(cx - 220.f) + 21.f, ((cy - 145.f) + 13.f) + 3.f};
	auto selectAll = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("threadBtn_selectAll_001.png"), [this](Node*) {
		// select / unselect every listed thread
		const bool all = _selected.size() < _threads.size();
		_selected.clear();
		if (all)
			for (const auto& t : _threads) _selected.push_back(t.threadID);
		if (_list)
			for (auto* item : _list->getItems())
				static_cast<GJThreadCell*>(item)->setSelected(all);
		onSelectionChanged();
	});
	selectAll->setSizeMult(1.4f);
	_menu->addChild(selectAll);
	selectAll->setPosition(_menu->convertToNodeSpace(bar));
	_selectCount = Label::createWithBMFont(bigFont, "(0)");
	_selectCount->setScale(0.4f);
	_selectCount->setPosition(bar + Vec2(31.f, 0.f));
	_content->addChild(_selectCount, 5);
	auto markRead = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("threadBtn_markRead_001.png"), [this](Node*) {
		// FUN_1400d6210: updateThread(thread 0, mode 3, the selected thread ids joined by ',') -> "Marked as read"
		std::string ids;
		for (int id : _selected) ids += (ids.empty() ? "" : ",") + std::to_string(id);
		if (!ids.empty()) GJThreadManager::shared()->updateThread(nullptr, 0, 3, ids);
	});
	markRead->setSizeMult(1.4f);
	_menu->addChild(markRead);
	markRead->setPosition(_menu->convertToNodeSpace(bar + Vec2(63.f, 0.f)));
	auto del = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("threadBtn_delete_001.png"), [](Node*) {
		// TODO(decomp): FUN_1400d5810 leave / delete confirm for the selection
	});
	del->setSizeMult(1.2f);
	_menu->addChild(del);
	del->setPosition(_menu->convertToNodeSpace(bar + Vec2(99.f, 0.f)));

	// refresh GJ_updateBtn scale 0.8, press 1.2, at (cx + 196, cy - 124), hidden
	auto refreshSpr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	refreshSpr->setScale(0.8f);
	_refreshBtn = MenuItemSpriteExtra::create(refreshSpr, [this](Node* s) { onRefresh(s); });
	_refreshBtn->setSizeMult(1.2f);
	_menu->addChild(_refreshBtn);
	_refreshBtn->setPosition(_menu->convertToNodeSpace({cx + 196.f, cy - 124.f}));
	_refreshBtn->setVisible(false);

	// downArrowBtn flipped Y, press 1.5, at (cx, cy + 70), hidden
	auto collapseSpr = Sprite::createWithSpriteFrameName("downArrowBtn_001.png");
	collapseSpr->setFlippedY(true);
	_collapseBtn = MenuItemSpriteExtra::create(collapseSpr, [](Node*) {});   // TODO(decomp): FUN_1400d8120 action
	_collapseBtn->setSizeMult(1.5f);
	_menu->addChild(_collapseBtn);
	_collapseBtn->setPosition(_menu->convertToNodeSpace({cx, cy + 70.f}));
	_collapseBtn->setVisible(false);

	// page arrows GJ_arrow_01 scale 0.8 (next one flipped X), press 2.0, at (cx -/+ 195, cy - 59), hidden
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSpr->setScale(0.8f);
	_prevBtn = MenuItemSpriteExtra::create(prevSpr, [this](Node*) { loadPage(_page - 1); });   // FUN_1400d7090
	_prevBtn->setSizeMult(2.0f);
	_menu->addChild(_prevBtn);
	_prevBtn->setPosition(_menu->convertToNodeSpace({cx - 195.f, cy - 59.f}));
	_prevBtn->setVisible(false);

	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setScale(0.8f);
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { loadPage(_page + 1); });   // FUN_1400d70a0
	_nextBtn->setSizeMult(2.0f);
	_menu->addChild(_nextBtn);
	_nextBtn->setPosition(_menu->convertToNodeSpace({cx + 195.f, cy - 59.f}));
	_nextBtn->setVisible(false);

}

// Three tabs (All / DM / Group) at (cx - 194, cy + 68 - 37 * i), press 1.2 (GD init loop 0xd3660).
void MessageThreadsPage::buildTabs()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const char* textures[3] = {"threadBtn_allOn_001.png", "threadBtn_dm_001.png", "threadBtn_groupOn_001.png"};
	for (int i = 0; i < 3; ++i)
	{
		// TODO(decomp): GD FUN_14006c360 builds the tinted sprite (colour 240) and the tag-1 / tag-2 on/off children.
		auto spr = Sprite::createWithSpriteFrameName(textures[i]);
		auto item = MenuItemSpriteExtra::create(spr, [this, i](Node*) { onTab(i); });
		item->setSizeMult(1.2f);
		_menu->addChild(item);
		item->setPosition(_menu->convertToNodeSpace({cx - 194.f, cy + 68.f - 37.f * i}));
		_tabBtns[i] = item;
	}
}

// GD FUN_1400d6e30 (on / off child visibility per tab). TODO(decomp): the on/off children are not built yet.
void MessageThreadsPage::updateTabs()
{
}

// GD FUN_1400d6fc0: a tab click that changes the tab resets the page to 0 and reloads (FUN_1400d4e00).
void MessageThreadsPage::onTab(int tab)
{
	if (tab == _tab)
		return;
	_tab = tab;
	updateTabs();
	loadPage(0);
}

// GD FUN_1400d4e00: request the page through getThreads (the response goes to ThreadsPageDelegate).
void MessageThreadsPage::loadPage(int page)
{
	_page = std::max(0, page);
	_errorLabel->setVisible(false);
	_emptyLabel->setVisible(false);
	_loading->setVisible(true);
	GJThreadManager::shared()->getThreads(_delegate, _page, _tab, _search);
}

void MessageThreadsPage::onThreadsLoaded(int page, const std::vector<GJMessageThread>& threads, int totalPages,
	const std::string& error)
{
	if (ignoreNetwork)
		return;
	_loading->setVisible(false);
	if (!error.empty())
	{
		showFailed(false);
		return;
	}
	_page = page;
	showThreads(threads, totalPages);
}

// Shows a thread list (rows are GJThreadCell). GD: list builder + empty state (FUN_1400d7880).
void MessageThreadsPage::showThreads(const std::vector<GJMessageThread>& threads, int totalPages)
{
	_totalPages = totalPages;
	_threads = threads;
	_loading->setVisible(false);
	setList(threads);
	updatePageLabel();
	if (threads.empty())
		showFailed(true);
}

// FUN_1400d7e10: CustomListView (type 36 = 40 px rows) 340 x 196 in a GJCommentListLayer at (cx-170, cy-98-12)
void MessageThreadsPage::setList(const std::vector<GJMessageThread>& threads)
{
	if (_list)
	{
		_list->getParent()->removeFromParent();
		_list = nullptr;
	}
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	_list = ui::ListView::create();
	_list->setDirection(ui::ScrollView::Direction::VERTICAL);
	_list->setContentSize({340.f, 196.f});
	_list->setBounceEnabled(threads.size() * 40.f > 196.f);
	_list->setScrollBarEnabled(false);
	_list->setClippingEnabled(true);
	_list->setClippingType(ui::Layout::ClippingType::SCISSOR);
	int row = 0;
	for (const auto& t : threads)
	{
		auto cell = GJThreadCell::create(t, 340.f, 40.f, row++);
		cell->onOpen = [](const GJMessageThread& th) {
			auto copy = new GJMessageThread(th);   // the popup keeps a pointer for its lifetime
			if (auto popup = ThreadViewPopup::create(copy)) popup->show();
		};
		cell->onSelect = [this](const GJMessageThread& th, bool on) {
			auto it = std::find(_selected.begin(), _selected.end(), th.threadID);
			if (on && it == _selected.end()) _selected.push_back(th.threadID);
			if (!on && it != _selected.end()) _selected.erase(it);
			onSelectionChanged();
		};
		_list->pushBackCustomItem(cell);
	}
	auto frame = CommentCell::createListLayer(_list, {191, 114, 62, 255}, 340.f, 196.f);
	frame->setPosition({cx - 170.f, (cy - 98.f) - 12.f});
	_content->addChild(frame, 5);
}

// FUN_1400d75e0: "%i to %i of %i" (first, last, total) of the current page
void MessageThreadsPage::updatePageLabel()
{
	const int count = (int)_threads.size();
	const int perPage = 10;
	const int first = _page * perPage + (count > 0 ? 1 : 0);
	const int last = _page * perPage + count;
	const int total = std::max(last, _totalPages * perPage);
	_pageLabel->setString(count > 0 ? fmt::format("{} to {} of {}", first, last, total) : std::string());
	_prevBtn->setVisible(_page > 0);
	_nextBtn->setVisible(_page + 1 < _totalPages);
}

void MessageThreadsPage::onSearch()
{
	_search = _searchInput ? _searchInput->getString() : std::string();
	loadPage(0);
}

void MessageThreadsPage::onClearSearch()
{
	if (_searchInput) _searchInput->setString("");
	_search.clear();
	loadPage(0);
}

void MessageThreadsPage::showFailed(bool empty)
{
	_loading->setVisible(false);
	if (empty)
	{
		// FUN_1400d7880: a search that finds nothing -> "Nothing found"; otherwise the start text
		const bool searching = !_search.empty();
		_emptyLabel->setString(searching ? "Nothing found" : "No messages yet\nOld messages are in Legacy\nPress New to start one");
		_emptyLabel->setVisible(true);
	}
	else
	{
		_errorLabel->setVisible(true);
	}
}

// GD FUN_1400d5030 (ThreadsChangedNotification): reload the current page.
void MessageThreadsPage::onThreadsChanged()
{
	loadPage(_page);
}

// GD FUN_1400d54c0 (ThreadSelectionChangedNotification). TODO(decomp): selection bar update (FUN_1400d5330 / FUN_1403a66e0).
void MessageThreadsPage::onSelectionChanged()
{
	if (_selectCount) _selectCount->setString("(" + std::to_string(_selected.size()) + ")");
}

// GD FUN_1400d7240 (threadInboxUpdate): a 5 s client cooldown, then the page is fetched again.
// TODO(decomp): the "Already up to date" TextAlertPopup when the cooldown is running.
void MessageThreadsPage::onRefresh(Node*)
{
	auto glm = GameLevelManager::getInstance();
	if (glm->getTimeLeft(kRefreshKey, kRefreshCooldown) > 0)
		return;
	glm->makeTimeStamp(kRefreshKey);
	loadPage(_page);
}

// GD FUN_1400d7400: Legacy opens the old inbox; this page closes.
void MessageThreadsPage::onLegacy(Node*)
{
	auto legacy = MessagesProfilePage::create(false);
	if (legacy)
		legacy->show();
	close();
}

void MessageThreadsPage::show(Transitions t)
{
	PopupLayer::show(t);
	if (!ignoreNetwork)
		NewThreadPopup::showMessagingRules();
}

// GD FUN_1400d74a0: New = NewThreadPopup with no preset user.
void MessageThreadsPage::onNew(Node*)
{
	auto popup = NewThreadPopup::create(0, std::string());
	if (popup)
		popup->show();
}

// GD FUN_1400d5690: the Invites popup. TODO(decomp): the invites feed and accept / ignore are not wired (opens empty).
void MessageThreadsPage::onInvites(Node*)
{
	auto popup = InvitesPopup::create({}, [](const InviteEntry&) {}, [](const InviteEntry&) {});
	if (popup)
		popup->show();
}

void MessageThreadsPage::onClose(Node*)
{
	close();
}
