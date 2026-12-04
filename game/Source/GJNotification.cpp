#include "GJNotification.h"

#include "GameToolbox/conv.h"
#include "axmol/base/Utils.h"

namespace
{
	std::string base64UrlDecode(const std::string& data)
	{
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		const auto buf = ax::utils::base64Decode(b64);
		return std::string(buf.begin(), buf.end());
	}

	std::string get(const std::map<std::string, std::string>& d, const char* key)
	{
		auto it = d.find(key);
		return it == d.end() ? std::string() : it->second;
	}
	int getInt(const std::map<std::string, std::string>& d, const char* key)
	{
		return GameToolbox::stoi(get(d, key));
	}
}

bool GJNotification::create(const std::map<std::string, std::string>& dict, GJNotification& out)
{
	out = GJNotification();
	out.notificationID = getInt(dict, "1");
	out.type = getInt(dict, "2");
	out.userName = get(dict, "3");
	out.text = base64UrlDecode(get(dict, "4"));
	out.text2 = base64UrlDecode(get(dict, "5"));
	out.age = get(dict, "6");
	out.flag7 = get(dict, "7") == "1";
	out.key8 = getInt(dict, "8");
	out.key9 = getInt(dict, "9");
	out.key10 = get(dict, "10");
	out.key11 = getInt(dict, "11");
	out.key12 = getInt(dict, "12");
	out.key13 = getInt(dict, "13");
	out.key14 = getInt(dict, "14");
	out.key15 = getInt(dict, "15");
	out.key16 = get(dict, "16");
	return out.notificationID != 0;
}

// FUN_1401597f0 (2.209 0x1597f0)
const char* GJNotification::iconName(int type)
{
	switch (type)
	{
	case 2: return "royal";
	case 3: return "extremedemon";
	case 4:
	case 5:
	case 8: return "trophy";
	case 6: return "hyped";
	case 7:
	case 15: return "star";
	case 9: return "chest";
	case 10: return "cube";
	case 11: return "download";
	case 13: return "party";
	case 14: return "handshake";
	default: return "mail";
	}
}
