#pragma once

#include <functional>
#include <string>

#include "PopupLayer.h"

// The thread fields ThreadOptionsPopup::init (2.209 RVA 0xf3350) reads from GJMessageThread: +0x40 name, +0x140 direct,
// +0x141 request, +0x144 state, +0x148 locked, +0x14a pinned, +0xf4 muted, +0xf0/+0xf8 member id/role, +0xc8 count.
struct ThreadOptionsData
{
	std::string name;        // title (+0x40)
	std::string otherName;   // %s of the direct-message texts (+0x40)
	std::string created;     // formatted creation date; empty hides the "Created:" line (+0x150)
	bool isDirect = false;   // +0x140: a direct message thread (group chat when false)
	bool isRequest = false;  // +0x141: a pending message request
	bool isLocked = false;   // +0x148
	bool isMuted = false;    // +0xf4
	bool isPinned = false;   // +0x14a
	bool isOwner = false;    // group chat: I own it (the Rename button)
	bool selfMember = false; // +0xf0 == my member slot (the leave text)
	int memberRole = 0;      // +0xf8 (1 = owner)
	int memberCount = 0;     // +0xc8
	int state = 0;           // +0x144 (8 = removed group chat: Report / Remove only)
	bool canLeave = false;   // popup+0x40c: DM can be left (else only cleared)
	int accountID = 0;       // View Profile target
};

// One button of the popup; the destructive ones confirm first with GD's text.
enum class ThreadAction
{
	ViewProfile,
	Members,
	Rename,
	Mute,
	Pin,
	Report,
	Remove,
	Leave,
	Clear,
	CancelRequest,
	ToggleLock,
};

class ThreadOptionsPopup : public PopupLayer
{
public:
	// `compact` = the 4th ctor argument (popup+0x410): the single Lock / Unlock button only.
	static ThreadOptionsPopup* create(const ThreadOptionsData& data, bool compact, std::function<void(ThreadAction)> onAction);

private:
	bool initLayer(const ThreadOptionsData& data, bool compact);
	void confirm(ThreadAction action, const char* title, const std::string& desc, const char* button, float width);

	ThreadOptionsData _data;
	std::function<void(ThreadAction)> _onAction;
};
