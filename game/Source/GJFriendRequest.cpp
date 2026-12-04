#include "GJFriendRequest.h"
#include "GameToolbox/conv.h"
#include "axmol/base/Utils.h"
#include <cstdlib>
#include <map>

// GJFriendRequest::create(dict) (GD 2.209 RVA 0x26ba20): keys 32..37 with CCString intValue / getCString.
// ZipUtils::base64URLDecode (message: key 35 is decoded when non-empty, like the upload encodes it).
static std::string base64UrlDecodeFR(std::string s)
{
	for (char& c : s) c = c == '-' ? '+' : c == '_' ? '/' : c;
	auto bytes = ax::utils::base64Decode(s);
	return std::string((const char*)bytes.data(), bytes.size());
}

GJFriendRequest* GJFriendRequest::createWithResponse(std::string_view backendResponse)
{
	if (backendResponse == "-1") return nullptr;

	std::map<std::string, std::string, std::less<>> d;
	auto stuff = GameToolbox::splitByDelimStringView(backendResponse, ':');
	for (size_t i = 0; i + 1 < stuff.size(); i += 2)
		d[std::string(stuff[i])] = std::string(stuff[i + 1]);

	auto intOf = [&](const char* k) { auto it = d.find(k); return it == d.end() ? 0 : std::atoi(it->second.c_str()); };
	auto strOf = [&](const char* k) { auto it = d.find(k); return it == d.end() ? std::string() : it->second; };

	GJFriendRequest* r = new GJFriendRequest();
	r->_requestID = intOf("32");
	r->_accountID = intOf("33");
	r->_unusedToAccountID = intOf("34");
	{
		std::string msg = strOf("35");
		r->_message = msg.empty() ? msg : base64UrlDecodeFR(msg);
	}
	r->_uploadDate = strOf("37");
	// GD: m_isRead = (valueForKey("36") string pointer != NULL), which is always true (CCString::getCString never
	// returns null); the list parse overwrites it with !newFriendRequest of the user info.
	r->_isRead = true;
	return r;
}

GJFriendRequest* GJFriendRequest::create()
{
	return new GJFriendRequest();
}
