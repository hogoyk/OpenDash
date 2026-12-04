#pragma once
#include <string>
#include <string_view>

class GJUserScore;

class GJUserScore { 
public:
	std::string _userName;
	int _userID = 0;
	int _stars = 0;
	int _demons = 0;
	int _ranking = 0;
	int _accountHighlight = 0;
	int _creatorpoints = 0;
	int _iconID = 0;
	int _playerColor = 0;
	int _playerColor2 = 0;
	int _secretCoins = 0;
	int _iconType = 0;
	int _special = 0;
	int _accountID = 0;
	int _usercoins = 0;
	int _messageState = 0;
	int _friendsState = 0;
	int _accIcon = 0;
	int _accShip = 0;
	int _accBall = 0;
	int _accBird = 0;
	int _accDart = 0;
	int _accRobot = 0;
	int _accStreak = 0;
	int _isRegistered = 0;
	int _globalRank = 0;
	int _friendState = 0;
	int _messages = 0;
	int _friendRequests = 0;
	int _newFriends = 0;
	int _newFriendRequest = 0;
	int _accSpider = 0;
	int _accSwing = 0;     // 53
	int _accJetpack = 0;   // 54
	int _playerColor3 = 0;    // 51: the glow colour index (GJUserScore::create 0x2699d0: intValue, absent = 0)
	int _diamonds = 0;
	int _moons = 0;   // 52
	int _accExplosion = 0;
	int _modlevel = 0;
	int _commentHistoryState = 0;

	bool _accGlow = 0;
	
	std::string _youTube;
	std::string _age;
	std::string _twitter;
	std::string _twitch;

	// more GD 2.209 GJUserScore::create (RVA 0x2699d0) keys. Key 7 is the account UDID (isCurrentUser compares it with the
	// local udid when logged out).
	std::string _udid;
	// key 58 / 59 / 60 / 61: the social links of the account settings (acc_sett: instagram, tiktok, discord, custom)
	std::string _instagram;
	std::string _tiktok;
	std::string _discord;
	std::string _customString;
	// keys 55 / 56 / 57 (strings) and 62-70 (ints / bools): read by GD 2.209 but not yet named in the decomp
	// (ProfilePage::onStatInfo 0x552000: tag 3 -> DemonInfoPopup(+0x348), tag 1 -> StarInfoPopup(+0x368), tag 2 -> moons +0x388)
	std::string _demonInfo;
	std::string _starInfo;
	std::string _moonInfo;
	int _unk62 = 0;
	int _unk63 = 2;   // GD default 2 when the key is absent or empty (create :: 0x1d4 = 2)
	int _unk64 = 0;
	int _unk65 = 0;
	int _unk66 = 0;
	int _followers = 0;
	int _following = 0;
	bool _isFollowing = false;
	bool _unk70 = false;
	bool _unkMuted = false;   // GD +0x31a: set on the entries of the muted list (getUserList type 4)

	// GJUserScore::create(CCDictionary*) (GD 2.209 RVA 0x2699d0): GD's defaults (init 0x26b8f0: icon 1, color2 3, rest 0).
	// createWithResponse parses "key:value:..." (empty values absent, as a missing key = "" in GD); nullptr for "-1".
	static GJUserScore *createWithResponse(std::string_view backendResponse);
	static GJUserScore *create();
	// GJUserScore::isCurrentUser (RVA 0x26b940): logged in with this accountID, or logged out with this udid.
	bool isCurrentUser() const;
};
