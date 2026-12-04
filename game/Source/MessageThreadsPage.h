#pragma once
#include <memory>
#include <string>
#include <vector>

#include "GJMessageThread.h"
#include "GJThreadManager.h"
#include "PopupLayer.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
	namespace ui
	{
		class ListView;
	}
}
class LoadingCircle;
class MenuItemSpriteExtra;
class GJThreadCell;
class ThreadsPageDelegate;

// GD MessageThreadsPage (2.209 RVA 0xd3660 init): the DM / group chat inbox, laid out relative to the window centre as
// GD does. Items still to port are marked TODO(decomp) in the .cpp.
class GDTextInput;

class MessageThreadsPage : public PopupLayer
{
public:
	// smoke screens show canned data: the answer to the request init fires is dropped
	bool ignoreNetwork = false;
	// GD FUN_1400d3440 (RVA 0xd3440): allocate, init (FUN_1400d3660), return autoreleased (nullptr on failure).
	static MessageThreadsPage* create();
	bool init();
	~MessageThreadsPage() override;

	// GD FUN_1400d8170: FLAlertLayer::show, then the once-only "Messaging Rules" alert (FUN_1400f2fe0)
	void show(Transitions t = kScaleUp) override;
	// shows a given thread list without a network call (the smoke entry)
	void showThreads(const std::vector<GJMessageThread>& threads, int totalPages);
	// getThreads response (ThreadsPageDelegate forwards here).
	void onThreadsLoaded(int page, const std::vector<GJMessageThread>& threads, int totalPages, const std::string& error);

	void onClose(ax::Node*);
	void onKeyBack() override { onClose(nullptr); }
	void onTab(int tab);            // GD FUN_1400d6fc0: tab 0 = all, 1 = DM, 2 = group chat
	void onRefresh(ax::Node*);      // GD FUN_1400d7240 (threadInboxUpdate cooldown)
	void onLegacy(ax::Node*);       // GD FUN_1400d7400 -> MessagesProfilePage::create(false)
	void onNew(ax::Node*);          // GD FUN_1400d74a0 -> NewThreadPopup::create(0, "")
	void onInvites(ax::Node*);      // GD FUN_1400d5690 -> InvitesPopup
	void onThreadsChanged();        // GD FUN_1400d5030 (ThreadsChangedNotification)
	void onSelectionChanged();      // GD FUN_1400d54c0 (ThreadSelectionChangedNotification)

	// Loads a page of the current tab through GJThreadManager::getThreads (GD FUN_1400d4e00).
	void loadPage(int page);

	int currentTab() const { return _tab; }

private:
	void buildFrame();
	void buildTabs();
	void buildButtons();
	void updateTabs();
	void setList(const std::vector<GJMessageThread>& threads);
	void showFailed(bool empty);

	void onSearch();                        // GD FUN_1400d68e0 (GJ_longBtn06): close the keyboard, search, page 0
	void onClearSearch();                   // GD FUN_1400d7010 (GJ_longBtn07): empty search, page 0
	void updatePageLabel();                 // GD FUN_1400d75e0 ("%i to %i of %i")

	int _tab = -1;                          // GD +0x358 (current tab); -1 until init selects 0
	std::string _search;                    // GD +0x328 (the search string sent with getThreads)
	GDTextInput* _searchInput = nullptr;    // GD +0x310
	ax::Label* _pageLabel = nullptr;        // GD chatFont page label (cy-145+8)
	ax::Label* _userFilterCount = nullptr;  // GD +0x3a8 (users picked in the filter)
	int _page = 0;                          // GD +0x348
	int _totalPages = 0;
	std::vector<GJMessageThread> _threads;
	std::vector<int> _selected;             // GD +0x378 (selected thread ids)

	ax::Node* _content = nullptr;           // GD +0x248
	ax::Menu* _menu = nullptr;              // GD +0x228
	ax::ui::ListView* _list = nullptr;      // TODO(decomp): GD CustomListView +0x2b0 geometry
	ax::Label* _title = nullptr;
	ax::Label* _emptyLabel = nullptr;       // GD +0x318 (chatFont, black 150 opacity)
	ax::Label* _errorLabel = nullptr;       // GD +0x2c0 ("Something went wrong...")
	ax::Label* _inviteCount = nullptr;      // GD +0x308 (badge count)
	ax::Label* _selectCount = nullptr;      // GD +0x3a8
	LoadingCircle* _loading = nullptr;      // GD +0x2b8
	MenuItemSpriteExtra* _tabBtns[3] = {nullptr, nullptr, nullptr};   // GD +0x360..+0x370
	MenuItemSpriteExtra* _invitesBtn = nullptr;   // GD +0x2f8
	MenuItemSpriteExtra* _prevBtn = nullptr;      // GD +0x2c8
	MenuItemSpriteExtra* _nextBtn = nullptr;      // GD +0x2d0
	MenuItemSpriteExtra* _refreshBtn = nullptr;   // GD +0x2d8
	MenuItemSpriteExtra* _collapseBtn = nullptr;  // GD +0x2e0
	std::shared_ptr<bool> _alive;
	ThreadsPageDelegate* _delegate = nullptr;
	std::vector<int> _observerHandles;
};
