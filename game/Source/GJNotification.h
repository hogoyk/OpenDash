#pragma once
#include <map>
#include <string>

// GD GJNotification (2.209, vtable 0x757548; parse inline in FUN_14024d4f0 = getGJNotifications completion). Keys -> offsets: 1 +0x38 id,
// 2 +0x3c type, 3 +0x40 name, 4 +0x60 b64 text, 5 +0x80 b64 text 2, 6 +0xa0 age, 7..10 +0xc0/c4/c8/d0, 11..15 +0xf0..0x100, 16 +0x108. TODO(decomp): keys 5, 7..16 (FUN_140159ba0)
struct GJNotification
{
	int notificationID = 0;      // 1
	int type = 0;                // 2
	std::string userName;        // 3
	std::string text;            // 4 (decoded)
	std::string text2;           // 5 (decoded)
	std::string age;             // 6
	bool flag7 = false;          // 7
	int key8 = 0;                // 8
	int key9 = 0;                // 9
	std::string key10;           // 10
	int key11 = 0, key12 = 0, key13 = 0, key14 = 0, key15 = 0;
	std::string key16;           // 16

	// GJNotification parse (FUN_14024d4f0 inner loop); false when the record has no id
	static bool create(const std::map<std::string, std::string>& dict, GJNotification& out);

	// FUN_1401597f0: the icon name of a notification type (default "mail")
	static const char* iconName(int type);
};
