#pragma once
#include <map>
#include <string>

// GD GJUserMessage (2.209 create 0x26c1b0; 2.2081 @ 0x173390 has the same key table), from a "key:value:..." record of getGJMessages20 / downloadGJMessage20:
// 1 messageID +0x140, 2 accountID +0x144, 3 userID +0x148, 4 subject (URL-safe b64) +0x150, 5 body (b64 XOR "14251") +0x170, 6 name +0x190, 7 age +0x1b0, 8 isRead +0x1d0, 9 isSender +0x1d1
struct GJUserMessage
{
	int messageID = 0;
	int accountID = 0;
	int userID = 0;
	std::string subject;
	std::string body;
	std::string userName;
	std::string age;
	bool isRead = false;
	bool isSender = false;

	// dict: the record's key -> raw value map (GD's responseToDict result, values not yet decoded)
	static bool create(const std::map<std::string, std::string>& dict, GJUserMessage& out);
};
