#pragma once
#include <functional>

#include "PopupLayer.h"
#include "SocialCells.h"

namespace ax
{
	class Label;
	class Node;
	class Menu;
}

class LoadingCircle;

// GD FriendRequestPopup (2.209 init FUN_39ec20): a 340 x 190 panel with the sender, message, age and action buttons.
class FriendRequestPopup : public PopupLayer
{
public:
	// `sent` = Sent Request (only Cancel); otherwise the received request (Accept / Ignore / Block).
	static FriendRequestPopup* create(const FriendRequestRow& row, bool sent);
	bool init(const FriendRequestRow& row, bool sent);

	FriendRequestRow row;
	bool sent = false;

private:
	void onClose(ax::Node*);
	void onAcceptClicked(ax::Node*);
	void onIgnoreClicked(ax::Node*);
	void onRemoveClicked(ax::Node*);
	void onBlockClicked(ax::Node*);
	ax::Menu* _buttonMenu = nullptr;
};
