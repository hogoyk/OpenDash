#pragma once
#include <functional>
#include <string>
#include <vector>

#include "GJUserScore.h"
#include "axmol/ui/Widget.h"

namespace ax
{
	class Node;
	class LayerColor;
}

// Friend-request row model (GD GJFriendRequest, the 2.209 getGJFriendRequests20 fields).
struct FriendRequestRow
{
	GJUserScore user;        // the other account (name, accountID, icon data)
	int requestID = 0;
	std::string comment;     // decoded message (may be empty)
	std::string timeAgo;     // "3 days ago" text as sent by the server
	bool isNew = false;
};

// GD FriendRowEdges (2.209 0x210f60): the zebra row background, even rows (161,88,44), odd rows (194,114,62).
ax::LayerColor* createFriendRowEdges(int row, float width, float height);

// The dark comment-style frame (GJCommentListLayer) around every friend / request list; `list` may be null.
ax::Node* createSocialListFrame(ax::Node* list, float width, float height);

// GJUserCell (2.209 FUN_1401582a0): a Friends / Following / Muted / Blocked row - icon at x 30, bigFont name, buttons
// on the right edge.
class GJUserCell : public ax::ui::Widget
{
public:
	enum class Mode
	{
		Friend,   // friendState 1: messages + remove friend
		Blocked,  // friendState 2: Unblock button
		Sent,     // friendState 4: Cancel request button
		Plain,    // following / muted rows: name + profile only (TODO(decomp): 2.209 buttons)
	};

	std::function<void(const GJUserScore&)> onViewProfile;
	std::function<void(const GJUserScore&)> onSendMessage;
	std::function<void(const GJUserScore&)> onRemoveFriend;
	std::function<void(const GJUserScore&)> onUnblock;
	std::function<void(const GJUserScore&)> onCancel;

	GJUserScore user;
	Mode mode = Mode::Friend;

	static GJUserCell* create(const GJUserScore& score, Mode mode, int row, float width = 356.f, float height = 60.f);
	bool init(const GJUserScore& score, Mode mode, int row, float width, float height);
};

// GJRequestCell (2.209 FUN_140157810 family): a Friend / Sent / Ignored Requests row - selection checkbox, sender icon
// and name, message and age, view / message buttons.
class GJRequestCell : public ax::ui::Widget
{
public:
	std::function<void(const FriendRequestRow&)> onViewProfile;
	std::function<void(const FriendRequestRow&)> onViewRequest;
	std::function<void(const FriendRequestRow&, bool selected)> onToggle;

	FriendRequestRow row;
	bool selectable = true;   // false on Sent Requests (no checkbox there)
	bool selected = false;

	static GJRequestCell* create(const FriendRequestRow& row, bool selectable, int index, float width = 356.f,
		float height = 60.f);
	bool init(const FriendRequestRow& row, bool selectable, int index, float width, float height);
	void setSelected(bool on);
};

// GJCompactUserCell text (2.209 FUN_140156960): "%s since <cy>%s</c>\n(%s)" with "Friends" / "Following" and the
// "%b %d, %Y" date. TODO(decomp): the third %s is not resolved; `ago` is passed through.
std::string compactUserCellText(bool following, const std::string& date, const std::string& ago);
