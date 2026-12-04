#include "GJUserMessage.h"

#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"

#include "axmol/base/Utils.h"

namespace
{
	// ZipUtils::base64URLDecode: '-' '_' alphabet, padding optional
	std::string base64UrlDecode(const std::string& data)
	{
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		const auto buf = ax::utils::base64Decode(b64);
		return std::string(buf.begin(), buf.end());
	}

	// ZipUtils::base64DecodeEnc: base64 decode, then XOR with the key (bytes cycled)
	std::string base64DecodeEnc(const std::string& data, const std::string& key)
	{
		std::string out = base64UrlDecode(data);
		for (size_t i = 0; i < out.size(); i++) out[i] ^= key[i % key.size()];
		return out;
	}

	std::string get(const std::map<std::string, std::string>& d, const char* key)
	{
		auto it = d.find(key);
		return it == d.end() ? std::string() : it->second;
	}
}

// GJUserMessage::create (2.209 0x26c1b0). A missing key reads as "" / 0, like CCDictionary::valueForKey on nil.
bool GJUserMessage::create(const std::map<std::string, std::string>& dict, GJUserMessage& out)
{
	out = GJUserMessage();
	out.messageID = GameToolbox::stoi(get(dict, "1"));
	out.accountID = GameToolbox::stoi(get(dict, "2"));
	out.userID = GameToolbox::stoi(get(dict, "3"));
	out.subject = base64UrlDecode(get(dict, "4"));
	out.body = base64DecodeEnc(get(dict, "5"), "14251");   // local_f0 = 0x3135323431 -> "14251"
	out.userName = get(dict, "6");
	out.age = get(dict, "7");
	out.isRead = get(dict, "8") == "1";                     // CCString::boolValue
	out.isSender = get(dict, "9") == "1";
	return out.messageID != 0;
}
