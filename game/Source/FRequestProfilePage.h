#pragma once
#include <functional>
#include <string>
#include <vector>

#include "PopupLayer.h"
#include "SocialCells.h"

namespace ax
{
	class Label;
	class Node;
	class Menu;
}

class GDTextInput;
class LoadingCircle;
class MenuItemSpriteExtra;
class MenuItemToggler;

// GD FRequestProfilePage (2.2091 init 0x20f420, loadPage 0x2122f0 "fReq"/"fReqI").
// Tabs (GD m_requestType): 0 Friend Requests, 1 Sent Requests, 2 Ignored Requests.
class FRequestProfilePage : public PopupLayer
{
public:
	static FRequestProfilePage* create(int tab);
	bool init(int tab);

	int tab() const { return _tab; }

	// Feeds the list (loadFRequestsFinished); total / offset / count = the server's page info (setupPageInfo 0x212d40).
	void setRequests(const std::vector<FriendRequestRow>& rows, int total, int offset, int count);
	// loadFRequestsFailed: "Nothing found" for an empty answer, "Something went wrong" otherwise.
	void setFailed(bool empty);

	// Asks the network for the current tab / page (loadPage). Set by the owner.
	std::function<void(FRequestProfilePage*, int tab, int page)> onRequestPage;
	// User search (FUN_14020e3b0 "userSearch"). Set by the owner.
	std::function<void(FRequestProfilePage*, const std::string& query)> onSearch;

	void reloadPage();   // asks the owner for the current page (call after the callbacks are set)
	void onClose(Node*);
	void onUpdate(Node*);
	void onPrevPage(Node*);
	void onNextPage(Node*);
	void onSwitchTab(int tab);
	void onToggleAllObjects(MenuItemToggler* t);
	void onDeleteSelected(Node*);

private:
	void loadPage(int page);
	void setupRequestsBrowser(const std::vector<FriendRequestRow>& rows);
	void setupPageInfo();
	void setupTabs();
	void untoggleAll();

	int _tab = 0;
	int _page = 0;
	int _total = 0;
	int _offset = 0;
	int _count = 0;
	std::vector<FriendRequestRow> _rows;
	std::vector<GJRequestCell*> _cells;
	ax::Label* _title = nullptr;
	ax::Label* _subtitle = nullptr;
	ax::Label* _pageInfo = nullptr;
	ax::Label* _errorMsg = nullptr;
	ax::Node* _list = nullptr;
	ax::Menu* _buttonMenu = nullptr;
	LoadingCircle* _loading = nullptr;
	GDTextInput* _search = nullptr;
	MenuItemToggler* _toggleAll = nullptr;
	MenuItemSpriteExtra* _prevBtn = nullptr;
	MenuItemSpriteExtra* _nextBtn = nullptr;
	std::vector<MenuItemSpriteExtra*> _tabButtons;
	std::vector<ax::Node*> _tabNodes;   // +0x358: the 0x6c4d0 nodes of the three tabs
};
