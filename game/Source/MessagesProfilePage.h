#pragma once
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

class GJMessageCell;

// GD MessagesProfilePage (2.209 create 0x4725a0, init 0x472750): the "Old Messages" legacy inbox (sent = false) or the
// "Old Sent Messages" box, read-only. Pages come from InboxNet::getUserMessages.
class MessagesProfilePage : public PopupLayer
{
public:
	static MessagesProfilePage* create(bool sent);
	bool init(bool sent);
	~MessagesProfilePage() override;

	bool isSent() const { return _sent; }
	void loadPage(int page);
	void reloadPage();   // the current page, fetched again (onUpdate / after a delete)

	void onClose(Node*);
	void onUpdate(Node*);
	void onPrevPage(Node*);
	void onNextPage(Node*);
	void onSentMessages(Node*);
	void onDeleteSelected(Node*);
	void onSelectAll(Node*);
	void onKeyBack() override { onClose(nullptr); }

private:
	void setupMessagesBrowser(const std::vector<GJUserMessage>& msgs);
	void showMessages(const InboxNet::MessagesPage& page, int requestedPage);
	void showFailed(bool empty);
	void setupPageInfo(const InboxNet::MessagesPage& page);
	void untoggleAll();
	void updateSelectionCount();
	void deleteSelected(const std::vector<int>& ids);

	bool _sent = false;
	int _page = 0;
	int _total = 0;
	std::vector<GJUserMessage> _messages;
	std::vector<GJMessageCell*> _cells;
	std::shared_ptr<bool> _alive;

	ax::Label* _title = nullptr;
	ax::Label* _pageInfo = nullptr;
	ax::Label* _errorMsg = nullptr;
	ax::Label* _selectionCount = nullptr;
	ax::Node* _list = nullptr;
	ax::Menu* _buttonMenu = nullptr;
	LoadingCircle* _loading = nullptr;
	MenuItemSpriteExtra* _selectAllBtn = nullptr;
	MenuItemSpriteExtra* _deleteBtn = nullptr;
	MenuItemSpriteExtra* _prevBtn = nullptr;
	MenuItemSpriteExtra* _nextBtn = nullptr;
	MenuItemSpriteExtra* _updateBtn = nullptr;
};
