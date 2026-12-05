#pragma once
#include <string>
#include <vector>

#include "GJUserScore.h"
#include "PopupLayer.h"

namespace ax
{
	class Label;
	class Node;
	class Layer;
	class Menu;
}

class GDTextInput;
class LoadingCircle;
class MenuItemSpriteExtra;

// GD FriendsProfilePage (2.2091 init 0x213620). Type (GD m_type, the tab index): 0 Friends, 1 Blocked,
// 3 Following, 4 Muted.
class FriendsProfilePage : public PopupLayer
{
public:
	static FriendsProfilePage* create(int type);
	bool init(int type);

	int type() const { return _type; }

	// Feeds the list (getUserListFinished): `total` is the server count shown in the totals label.
	void setUsers(const std::vector<GJUserScore>& users, int total);
	// getUserListFailed: shows "Something went wrong..." and hides the loading circle.
	void setFailed();
	// Asks the server for the current tab (GJSocialManager::getUserList); the result comes back through the delegate.
	void reloadList();

	void onClose(Node*);
	void onUpdate(Node*);
	void onBlocked(Node*);
	void onSwitchTab(int type);

	// Row actions: the page shows the GD confirm, then calls the matching hook (the network layer is wired later).
	std::function<void(const GJUserScore&)> onUnfollow;
	std::function<void(const GJUserScore&)> onUnmute;
	std::function<void(const GJUserScore&)> onUnblock;
	std::function<void(const GJUserScore&)> onRemoveFriend;
	std::function<void(const GJUserScore&)> onSendMessage;
	std::function<void(const std::string&)> onSearch;

private:
	void setupUsersBrowser(const std::vector<GJUserScore>& users);
	void setupTabs();
	void showLoading(bool on);

	int _type = 0;
	std::vector<GJUserScore> _users;
	ax::Label* _title = nullptr;
	ax::Label* _subtitle = nullptr;
	ax::Label* _totals = nullptr;
	ax::Label* _errorMsg = nullptr;
	ax::Node* _list = nullptr;
	ax::Menu* _buttonMenu = nullptr;
	LoadingCircle* _loading = nullptr;
	GDTextInput* _search = nullptr;
	std::vector<MenuItemSpriteExtra*> _tabButtons;
	std::vector<ax::Node*> _tabNodes;   // the 0x6c4d0 nodes, in kTabTypes order
};
