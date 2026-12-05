#pragma once
#include <functional>

#include "PopupLayer.h"
#include "SocialCells.h"

namespace ax
{
	class Node;
}

// GD FriendRequestPopup (2.2091 init 0x3a16e0, loadFromGJFriendRequest 0x3a1ed0): a 340 x 190 panel with the sender,
// the message, its age and the action buttons.
class FriendRequestPopup : public PopupLayer
{
public:
	// `sent` = Sent Request (only Cancel); otherwise the received request (Accept / Ignore / Block). `ignored` = the request
	// sits in the Ignored list (GJFriendRequest +0x191, from the "fReqI" key): no Ignore button, Accept / Block 50 apart.
	static FriendRequestPopup* create(const FriendRequestRow& row, bool sent, bool ignored = false);
	bool init(const FriendRequestRow& row, bool sent, bool ignored);

	FriendRequestRow row;
	bool sent = false;
	bool ignored = false;

private:
	void onClose(ax::Node*);
	void onAcceptClicked(ax::Node*);   // onAccept 0x3a2a30
	void onIgnoreClicked(ax::Node*);   // 0x3a2720
	void onRemoveClicked(ax::Node*);   // onRemove 0x3a2b30
	void onBlockClicked(ax::Node*);    // onBlock 0x3a2c60
	void onReportClicked(ax::Node*);   // 0x3a2ed0
};
