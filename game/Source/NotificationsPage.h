#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "InboxNet.h"
#include "PopupLayer.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
}

class LoadingCircle;
class MenuItemSpriteExtra;
class GJNotificationCell;

// GD NotificationsPage (2.209 0x474b00 init): paged notifications (10 a page, InboxNet::getNotifications) with
// update (5 s), filter and back to the own ProfilePage.
class NotificationsPage : public PopupLayer
{
public:
	// smoke screens show canned data: the answer to the request init fires is dropped
	bool ignoreNetwork = false;
	static NotificationsPage* create();
	bool init();
	~NotificationsPage() override;

	void loadPage(int page);
	// the list for one answered page (what the completion handler does with the parsed page)
	void showNotifications(const InboxNet::NotificationsPage& page, int requestedPage);
	void showFailed();

	void onClose(ax::Node*);
	void onUpdate(ax::Node*);
	void onPrevPage(ax::Node*);
	void onNextPage(ax::Node*);
	void onFilter(ax::Node*);
	void onKeyBack() override { onClose(nullptr); }

private:
	void setupNotifications(const std::vector<GJNotification>& items);
	void setupPageInfo(int total, int count);

	int _page = 0;
	int _total = 0;
	int _pageSize = 10;
	std::shared_ptr<bool> _alive;
	std::vector<GJNotificationCell*> _cells;

	ax::Label* _title = nullptr;
	ax::Label* _pageInfo = nullptr;
	ax::Label* _errorMsg = nullptr;
	ax::Node* _list = nullptr;
	ax::Menu* _menu = nullptr;
	LoadingCircle* _loading = nullptr;
	MenuItemSpriteExtra* _prevBtn = nullptr;
	MenuItemSpriteExtra* _nextBtn = nullptr;
	MenuItemSpriteExtra* _updateBtn = nullptr;
};

// GD NotificationFilterPopup (2.209 0x475f00): toggles set / clear their bit of InboxNet::notificationMask and hand
// the mask to the owner. TODO(decomp): exact row positions and the Public / Personal text placement.
class NotificationFilterPopup : public PopupLayer
{
public:
	static NotificationFilterPopup* create(int mask, std::function<void(int)> onMaskChanged);
	bool init(int mask, std::function<void(int)> onMaskChanged);
	int mask() const { return _mask; }

private:
	int _mask = 0;
	std::function<void(int)> _onMaskChanged;
};
