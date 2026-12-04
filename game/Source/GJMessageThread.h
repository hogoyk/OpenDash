#pragma once
#include <cstdint>
#include <string>

// GD 2.209 messaging threads (DMs + group chats), layouts from the parsers: GJMessageThread (FUN_1400ab0f0, 0x188, filled by FUN_140248160 from
// getGJThreads; invites FUN_14024c250 use other fields), GJThreadMessage (FUN_140249210, 0x78). Records '|', fields ':'; b64 = base64URL, decoded when non-empty.
class GJMessageThread
{
public:
	// fields 0..1 (+0x38, +0x3c): record ids (int)
	int threadID = 0;          // field 0, FUN_140248160 +0x38
	int ownerID = 0;           // field 1, FUN_140248160 +0x3c (owner / creator account id)
	std::string name;          // field 2, +0x40 (b64)
	std::string title;         // field 3, +0x60 (b64): group chat title
	int unreadCount = 0;       // field 4, +0x80 (GJThreadCell FUN_1401582a0: the green d_ball count, capped 99)
	int count84 = 0;           // field 5, +0x84 (no reader found yet)
	std::string lastSenderName;// field 6, +0xa8 (plain)
	int memberCount = 0;       // field 7, +0xc8 (GJThreadCell "%i member%s"; invites: field 4)
	std::string description;   // field 8, +0xd0 (b64)
	int lastMessageTime = 0;   // field 9, +0xf0
	bool isMuted = false;      // field 10, +0xf4 (GJThreadCell: GJ_musicOffBtn_001 icon)
	int status = 0;            // field 11, +0xf8
	std::string groupDescription; // field 21, +0x100 (b64): group description (invites: field 8)
	std::string groupEmote;    // field 22, +0x120 (plain): group emote name, "na" when unset
	bool isDM = false;         // field 12, +0x140 (GJThreadCell: SimplePlayer + goldFont name, no member count)
	bool isPending = false;    // field 13, +0x141 (requestState == 2: "pending")
	bool isPinned = false;     // field 14, +0x14a (GJThreadCell: GJ_starsIcon_001 at (7, h-7))
	bool inviteFlagB = false;  // invites field 10, +0x149 (FUN_14024c250; threads never set it)
	std::string invitedName;   // invites field 7, +0x88 (b64). Name UNCONFIRMED: value read by no parser checked yet
	int64_t extra160 = 0;      // invites field 18, +0x160 (atoll). Meaning UNCONFIRMED
	bool hasExtra = false;     // +0x169: set when the record has more than 0x14 fields
	int64_t extra150 = 0;      // field 23, +0x150 (atoll)
	int extra158 = 0;          // field 24, +0x158
	bool isLocked = false;     // +0x148: sending blocked ("Locked"); not filled by getGJThreads (TODO(decomp): its writer)
	int requestState = 0;      // field 25, +0x144 (absent: 2 when pending); GJThreadCell "removed" when !isDM && == 8
	int extra[6] = {0, 0, 0, 0, 0, 0}; // fields 15..20 at +0x16c..+0x180
};

class GJThreadMessage
{
public:
	uint64_t messageID = 0;    // field 0, FUN_140249210 +0x38 (atoll)
	int senderID = 0;          // field 1, +0x40 (intValue)
	std::string text;          // field 2, +0x48 (b64 decoded)
	uint64_t date = 0;         // field 3, +0x68 (atoll)
	bool isDeleted = false;    // field 4, +0x70 (!= 0): FUN_1400e0730 greys the text and adds "deleted". System
	                           // messages are the ones with senderID 0 (FUN_1400dfc30 / FUN_1400df170)
};
