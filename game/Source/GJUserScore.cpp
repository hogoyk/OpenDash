#include "GJUserScore.h"
#include "GameManager.h"
#include "GameToolbox/network.h"
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>

#include "external/base64.h"
#include "GameToolbox/conv.h"

// GD keys of GJUserScore::create (2.209 RVA 0x2699d0). A CCDictionary lookup of a missing key yields "" in GD,
// so every value here is GD's valueForKey -> CCString::intValue / getCString / boolValue of that string.
namespace
{
	using Dict = std::map<std::string, std::string, std::less<>>;

	int intOf(const Dict& d, const char* key)
	{
		auto it = d.find(key);
		return it == d.end() ? 0 : std::atoi(it->second.c_str());   // CCString::intValue
	}
	std::string strOf(const Dict& d, const char* key)
	{
		auto it = d.find(key);
		return it == d.end() ? std::string() : it->second;           // CCString::getCString
	}
	bool boolOf(const Dict& d, const char* key)
	{
		// CCString::boolValue: "true" (case-insensitive) or a non-zero atoi
		auto it = d.find(key);
		if (it == d.end() || it->second.empty()) return false;
		const std::string& v = it->second;   // (portable case-insensitive "true": _stricmp is MSVC-only)
		if (v.size() == 4 && std::tolower((unsigned char)v[0]) == 't' && std::tolower((unsigned char)v[1]) == 'r' &&
			std::tolower((unsigned char)v[2]) == 'u' && std::tolower((unsigned char)v[3]) == 'e')
			return true;
		return std::atoi(it->second.c_str()) != 0;
	}
}

// GJUserScore::init (GD 2.209 RVA 0x26b8f0): the defaults the parse starts from
static void applyInitDefaults(GJUserScore* s)
{
	s->_userName.clear();
	s->_iconID = 1;        // *(u64*)(this+0x1ac) = 1
	s->_iconType = 0;      // this+0x1c0 = 0
	s->_accountID = 0;     // this+0x188 = 0
	s->_playerColor2 = 3;  // this+0x1b4 = 3 (color2)
	s->_playerColor = 0;   // this+0x1b0
	s->_playerColor3 = 0;  // this+0x1b8
}

// GJUserScore::create(CCDictionary*) (GD 2.209 RVA 0x2699d0): fills s from the parsed key/value dictionary.
// Keys are read in GD's order; the registered gate (key 29) decides whether the account block is read.
static void fillUserScore(GJUserScore* s, const Dict& d)
{
	s->_userName = strOf(d, "1");                 // +0x140
	s->_udid = strOf(d, "7");                     // +0x160 (string; isCurrentUser compares it)
	s->_userID = intOf(d, "2");                   // +0x184
	s->_stars = intOf(d, "3");                    // +0x18c
	s->_demons = intOf(d, "4");                   // +0x198
	s->_ranking = intOf(d, "6");                  // +0x19c
	s->_creatorpoints = intOf(d, "8");            // +0x1a0
	s->_secretCoins = intOf(d, "13");             // +0x1a4
	s->_usercoins = intOf(d, "17");               // +0x1a8
	s->_diamonds = intOf(d, "46");                // +0x194
	s->_moons = intOf(d, "52");                   // +0x190
	s->_iconID = intOf(d, "9");                   // +0x1ac
	s->_playerColor = intOf(d, "10");             // +0x1b0
	s->_playerColor2 = intOf(d, "11");            // +0x1b4
	s->_playerColor3 = intOf(d, "51");            // +0x1b8
	s->_iconType = intOf(d, "14");                // +0x1c0
	s->_special = intOf(d, "15");                 // +0x1bc
	s->_accountID = intOf(d, "16");               // +0x188
	s->_messageState = intOf(d, "18");            // +0x1c4
	s->_newFriendRequest = boolOf(d, "41") ? 1 : 0;  // +0x31b (bool in 2.209)

	// key 62 / 63 (default 2 when empty) / 64: +0x1d0 / +0x1d4 / +0x1d8
	s->_unk62 = intOf(d, "62");
	{
		auto it = d.find("63");
		s->_unk63 = (it == d.end() || it->second.empty()) ? 2 : std::atoi(it->second.c_str());
	}
	s->_unk64 = intOf(d, "64");
	s->_age = strOf(d, "42");                     // +0x320

	// registered gate (key 29, boolValue): the account block below is only read for registered accounts
	const bool registered = boolOf(d, "29");
	s->_isRegistered = registered ? 1 : 0;
	if (!registered) return;

	s->_friendsState = intOf(d, "19");            // +0x1c8
	s->_commentHistoryState = intOf(d, "50");     // +0x1cc
	s->_youTube = strOf(d, "20");                 // +0x1e0
	s->_twitter = strOf(d, "44");                 // +0x200
	s->_twitch = strOf(d, "45");                  // +0x220
	s->_accIcon = intOf(d, "21");                 // +0x2c0
	s->_accShip = intOf(d, "22");                 // +0x2c4
	s->_accBall = intOf(d, "23");                 // +0x2c8
	s->_accBird = intOf(d, "24");                 // +0x2cc
	s->_accDart = intOf(d, "25");                 // +0x2d0
	s->_accRobot = intOf(d, "26");                // +0x2d4
	s->_accStreak = intOf(d, "27");               // +0x2e4
	s->_accGlow = boolOf(d, "28");                // +0x2e8 (bool)
	s->_globalRank = intOf(d, "30");              // +0x2f4
	s->_friendState = intOf(d, "31");             // +0x2f8
	s->_messages = intOf(d, "38");                // +0x2fc
	s->_friendRequests = intOf(d, "39");          // +0x300
	s->_newFriends = intOf(d, "40");              // +0x304
	s->_accSpider = intOf(d, "43");               // +0x2d8
	s->_accSwing = intOf(d, "53");                // +0x2dc
	s->_accJetpack = intOf(d, "54");              // +0x2e0
	s->_accExplosion = intOf(d, "48");            // +0x2ec
	s->_modlevel = intOf(d, "49");                // +0x2f0
	s->_demonInfo = strOf(d, "55");                // +0x348
	s->_starInfo = strOf(d, "56");                // +0x368
	s->_moonInfo = strOf(d, "57");                // +0x388
	s->_unk65 = intOf(d, "65");                   // +0x308
	s->_unk66 = intOf(d, "66");                   // +0x30c
	s->_followers = intOf(d, "67");                   // +0x310
	s->_following = intOf(d, "68");                   // +0x314
	s->_isFollowing = boolOf(d, "69");                  // +0x318 (bool)
	s->_unk70 = boolOf(d, "70");                  // +0x319 (bool)
	s->_discord = strOf(d, "58");                 // +0x240 (ProfilePage::onInfo "Discord: @%s")
	s->_instagram = strOf(d, "59");               // +0x260 (4th social icon, gj_instaIcon_001)
	s->_tiktok = strOf(d, "60");                  // +0x280 (5th social icon, gj_tiktokIcon_001)
	s->_customString = strOf(d, "61");            // +0x2a0
}

// the server's "-1" is an error reply, not a user
GJUserScore* GJUserScore::createWithResponse(std::string_view backendResponse)
{
	if (backendResponse == "-1") return nullptr;

	// responseToDict: "key:value:key:value:...", a trailing key without a value is dropped; a missing key reads as ""
	const auto fields = GameToolbox::splitByDelimStringView(backendResponse, ':');
	Dict pairs;
	for (size_t i = 0; i + 1 < fields.size(); i += 2)
		pairs[std::string(fields[i])] = std::string(fields[i + 1]);

	auto user = new GJUserScore();
	applyInitDefaults(user);
	fillUserScore(user, pairs);
	return user;
}

GJUserScore* GJUserScore::create()
{
	auto user = new GJUserScore();
	applyInitDefaults(user);
	return user;
}

// GJUserScore::isCurrentUser (GD 2.209 RVA 0x26b940): with a session, the accountID decides; without one the
// udid (key 7) must match the local udid (GameManager "udid").
bool GJUserScore::isCurrentUser() const
{
	const int account = GameToolbox::accountID();
	if (account != 0 && account == _accountID)
		return true;
	return _udid == GameManager::getInstance()->get<std::string>("udid");
}
