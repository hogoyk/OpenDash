#pragma once

#include "PopupLayer.h"
#include "GameLevelManager.h"

namespace ax
{
	class Menu;
}

// GD 2.209 CommentOptionsPopup (vtable 0x71f3c8, dtor FUN_1400bd7e0). init FUN_1400c1130(popup, comment, bool):
// title "Comment", copy (threadBtn_copy_001.png), Report, and Delete for the owner.
class CommentOptionsPopup : public PopupLayer
{
public:
	// `isOwn` = the comment belongs to the logged-in account (param_3 of FUN_1400c1130).
	static CommentOptionsPopup* create(const GJComment& comment, bool isOwn);
	bool init(const GJComment& comment, bool isOwn);

	GJComment comment;   // a copy
	bool isOwn = false;

private:
	void onClose(ax::Node* sender);
	void onCopy(ax::Node* sender);
	void onReport(ax::Node* sender);
	ax::Menu* _buttonMenu = nullptr;
};
