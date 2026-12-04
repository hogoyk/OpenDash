#pragma once

#include <functional>
#include <string>
#include <vector>

#include "PopupLayer.h"
#include "axmol/2d/Label.h"

class ButtonSprite;
class GDTextInput;

// One pending message request / group invite (GD 2.209 InvitesPopup rows, FUN_1400f6a40 RVA 0xf6a40).
struct InviteEntry
{
	int threadID = 0;
	std::string name;        // the group / sender name (goldFont)
	int memberCount = 0;     // "%i Member%s" for group chats
	bool isGroup = false;
	std::string ago;         // "invited you %s ago" text (already formatted, e.g. "3 days")
	bool ignored = false;    // shown under the Ignored tab
};

class InvitesPopup : public PopupLayer
{
public:
	// onIgnore / onAccept receive the entry; the caller runs the request (GD FUN_1400f8490 / FUN_1400f87d0).
	static InvitesPopup* create(const std::vector<InviteEntry>& entries, std::function<void(const InviteEntry&)> onIgnore,
								std::function<void(const InviteEntry&)> onAccept);

private:
	bool initLayer(const std::vector<InviteEntry>& entries);
	void showTab(bool ignoredTab);
	void rebuildRows();

	std::vector<InviteEntry> _entries;
	std::function<void(const InviteEntry&)> _onIgnore;
	std::function<void(const InviteEntry&)> _onAccept;
	ax::Node* _rows = nullptr;
	ax::Label* _title = nullptr;
	ax::Node* _tabBtn = nullptr;
	ButtonSprite* _tabSpr = nullptr;
	GDTextInput* _search = nullptr;
	bool _ignoredTab = false;
};
