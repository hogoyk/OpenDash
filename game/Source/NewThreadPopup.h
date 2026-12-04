#pragma once

#include <string>
#include <vector>

#include "GJThreadManager.h"
#include "PopupLayer.h"
#include "EmotePickerPopup.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
}
class GDTextInput;
class MenuItemSpriteExtra;

// GD NewThreadPopup ("New Message", 2.209 init FUN_1400edfe0 @0xedfe0, create FUN_1400eddb0 @0xeddb0).
// The popup is also the GJThreadDelegate of its send request (the delegate subobject is +0x298 in GD).
class NewThreadPopup : public PopupLayer, public GJThreadDelegate, public EmotePickerDelegate
{
public:
	// GD FUN_1400f2e50 (2.209 RVA 0xf2e50): the Direct Message entry point; a parental gv shows the "Restricted" alert
	// instead. GD passes an empty name: `userName` is only a fallback for an empty user-name cache.
	static void openDirectMessage(int accountID, const std::string& userName);

	// GD FUN_1400eddb0 (RVA 0xeddb0): create + prefill with one user and autorelease.
	static NewThreadPopup* create(int accountID, const std::string& userName);

	// GD FUN_1400f2fe0 (RVA 0xf2fe0): the "Messaging Rules" alert, shown once (gv 0246 is set before it opens).
	static void showMessagingRules();

	// GD FUN_1400ef710 (RVA 0xef710): the DM / group toggle callbacks. `dm` is the mode the clicked toggle selects.
	void onModeClicked(bool dm);

	// GD FUN_1400efad0 (RVA 0xefad0): title, mode visibility, message box position / placeholder / limit.
	void setMode(bool dm);

	// GD FUN_1400f0ab0 (RVA 0xf0ab0): the "Select user(s)" picker label (names joined with ", ", " +N" beyond two).
	void updatePicker();

	// GD FUN_1400f1030 (RVA 0xf1030): the send button. Validates, then GJThreadManager::sendThreadMessage.
	void onSend();

	// GJThreadDelegate::threadSendFinished = GD FUN_1400f23f0 (RVA 0xf23f0).
	void threadSendFinished(int threadID, const std::string& error) override;

	// EmotePickerDelegate: the group-icon picker (no text target) hands back the picked emote (+0x328)
	void emotePicked(EmotePickerPopup* picker, const EmoteInfo* info) override;
	void emotePickerClosed(EmotePickerPopup* picker) override;
	~NewThreadPopup() override;

private:
	bool initLayer(int accountID, const std::string& userName);
	void rebuildMessageInput(const char* placeholder, int limit);

	ax::Node* _layer = nullptr;          // GD +0x248 content layer
	ax::Menu* _menu = nullptr;           // GD +0x228 buttons
	int _accountID = 0;                  // GD +0x2b8
	std::string _userName;               // GD +0x2c0 (prefill name; empty = use the cache)
	bool _busy = false;                  // GD +0x2e8: a send is in flight (blocks every control)
	bool _isDM = true;                   // GD +0x2e9: direct message (default) vs group chat

	std::vector<int> _selectedIDs;           // GD +0x2e0 CCArray of picked users (accountIDs)
	std::vector<std::string> _selectedNames; // their names, same order

	ax::Label* _title = nullptr;         // GD +0x300 "New Message" / "New Direct Message" / "New Group Chat"
	ax::Label* _pickLabel = nullptr;     // GD +0x368 "Select user(s)" (only when no account is preset)
	MenuItemSpriteExtra* _dmItem = nullptr;     // GD +0x308 DM toggle
	MenuItemSpriteExtra* _groupItem = nullptr;  // GD +0x310 group toggle
	MenuItemSpriteExtra* _emoteItem = nullptr;  // GD +0x340 emote picker (group only)
	MenuItemSpriteExtra* _plusItem = nullptr;   // GD +0x348 add user (DM only, as GD's setVisible(2e9))
	MenuItemSpriteExtra* _sendItem = nullptr;   // GD +0x2f0 send
	ax::Node* _groupBg = nullptr;        // GD +0x350 group name box
	ax::Label* _groupCounter = nullptr;  // GD +0x370 "64" (group name length)
	GDTextInput* _groupName = nullptr;   // GD +0x380 "Group name"
	ax::Node* _msgBg = nullptr;          // GD +0x358 message box
	float _msgY = 0.f;                   // GD +0x364 message box home y
	GDTextInput* _message = nullptr;     // GD +0x388 "Message" / "Description"
	ax::Label* _counter = nullptr;       // GD +0x378 message length "500" / "300"
	EmotePickerPopup* _picker = nullptr; // GD +0x2f8 the open emote picker (group icon or emoji)
	std::string _groupEmote;             // GD +0x328 picked group emote name (empty = "na")
	ax::Node* _groupIconBox = nullptr;   // GD +0x338 the 29 x 29 box the group emote sits in
	void onGroupIcon(ax::Node* sender);  // GD FUN_1400ef790
	void onEmoji(ax::Node* sender);      // GD FUN_1400ef5b0
	void refreshGroupIcon();             // GD FUN_1400ef8e0
};
