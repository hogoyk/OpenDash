// Smoke entries of the social network layer (prefix net_). Output files go to OPENDASH_NET_OUT (set it to a file
// in the scratchpad); the mutating entries only reach the netlog (OPENDASH_NET_READONLY blocks them).
#include "SmokeRegistry.h"
#include "ODEnv.h"
#include "GJSocialManager.h"
#include "GJUserScore.h"
#include "GJFriendRequest.h"
#include "GameToolbox/conv.h"
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace
{
	std::string outPath()
	{
		const char* p = odGetenv("OPENDASH_NET_OUT");
		return p ? p : "net_out.txt";
	}

	void dumpUser(std::ofstream& f, const char* label, const GJUserScore* u)
	{
		if (!u) { f << label << ": null\n"; return; }
		f << label << "\n"
		  << " userName=" << u->_userName << " userID=" << u->_userID << " accountID=" << u->_accountID << "\n"
		  << " udid=" << u->_udid << "\n"
		  << " stars=" << u->_stars << " demons=" << u->_demons << " moons=" << u->_moons << " diamonds=" << u->_diamonds
		  << " ranking=" << u->_ranking << " globalRank=" << u->_globalRank << " creatorPoints=" << u->_creatorpoints << "\n"
		  << " icon=" << u->_iconID << " iconType=" << u->_iconType << " color1=" << u->_playerColor << " color2=" << u->_playerColor2
		  << " color3=" << u->_playerColor3 << " special=" << u->_special << " glow=" << u->_accGlow << "\n"
		  << " secretCoins=" << u->_secretCoins << " userCoins=" << u->_usercoins << " messageState=" << u->_messageState
		  << " friendsState=" << u->_friendsState << " friendState=" << u->_friendState << " commentHistory=" << u->_commentHistoryState << "\n"
		  << " messages=" << u->_messages << " friendRequests=" << u->_friendRequests << " newFriends=" << u->_newFriends
		  << " newFriendRequest=" << u->_newFriendRequest << " modLevel=" << u->_modlevel << "\n"
		  << " youtube=" << u->_youTube << " twitter=" << u->_twitter << " twitch=" << u->_twitch << "\n"
		  << " instagram=" << u->_instagram << " tiktok=" << u->_tiktok << " discord=" << u->_discord << " custom=" << u->_customString << "\n"
		  << " age=" << u->_age << " registered=" << u->_isRegistered << "\n"
		  << " cube=" << u->_accIcon << " ship=" << u->_accShip << " ball=" << u->_accBall << " bird=" << u->_accBird
		  << " dart=" << u->_accDart << " robot=" << u->_accRobot << " spider=" << u->_accSpider << " swing=" << u->_accSwing
		  << " jetpack=" << u->_accJetpack << " streak=" << u->_accStreak << " explosion=" << u->_accExplosion << "\n"
		  << " unk55=" << u->_demonInfo << " unk56=" << u->_starInfo << " unk57=" << u->_moonInfo << "\n"
		  << " unk62=" << u->_unk62 << " unk63=" << u->_unk63 << " unk64=" << u->_unk64 << " unk65=" << u->_unk65
		  << " unk66=" << u->_unk66 << " unk67=" << u->_followers << " unk68=" << u->_following << " unk69=" << u->_isFollowing
		  << " unk70=" << u->_unk70 << " unkMuted=" << u->_unkMuted << "\n";
	}

	void dumpFriendRequest(std::ofstream& f, const GJFriendRequest* r)
	{
		if (!r) { f << " request: null\n"; return; }
		f << " request requestID=" << r->_requestID << " accountID=" << r->_accountID << " unusedTo=" << r->_unusedToAccountID
		  << " isRead=" << r->_isRead << " isIgnored=" << r->_isIgnored << "\n"
		  << "  message=" << r->_message << "\n  uploadDate=" << r->_uploadDate << "\n";
	}

	// the user-info delegate of the smoke entry: writes the parsed object, then the stored copy
	struct SmokeUserInfoDelegate : GJSocialManager::UserInfoDelegate
	{
		int accountID = 0;
		void getUserInfoFinished(GJUserScore* user) override
		{
			std::ofstream f(outPath(), std::ios::app);
			f << "getUserInfo finished accountID=" << accountID << "\n";
			dumpUser(f, "parsed", user);
			dumpUser(f, "stored", GJSocialManager::getInstance()->getStoredUserInfo(accountID));
			if (auto fr = GJSocialManager::getInstance()->getStoredFriendRequest(accountID)) dumpFriendRequest(f, fr.get());
		}
		void getUserInfoFailed(int id) override
		{
			std::ofstream f(outPath(), std::ios::app);
			f << "getUserInfo FAILED accountID=" << id << "\n";
		}
		void userInfoChanged(GJUserScore*) override {}
	};
	SmokeUserInfoDelegate g_userInfoSmoke;

	// canned server "key:value:" strings in the exact format the parsers read (see GJUserScore::createWithResponse)
	const char* kCannedUser =
		"1:RobTop:2:71:3:1500:4:12:6:4:8:300:9:21:10:3:11:5:13:40:14:1:15:0:16:71:17:250:18:0:19:0:"
		"20:RobTopGames:44:RobTopGames:45:robtopgames:46:9:52:33:"
		"21:4:22:5:23:6:24:7:25:8:26:9:27:10:28:1:29:1:30:17:31:0:38:2:39:1:40:0:41:1:42:Adult:"
		"43:3:48:2:49:0:50:1:51:-1:53:1:54:2:58:robtop.ig:59:robtop.tt:60:RobTop#1234:61:hello:"
		"55:extra55:56:extra56:57:extra57:62:7:64:8:65:9:66:10:67:11:68:12:69:1:70:0:7:UDID-ABC123";
	const char* kCannedFriendRequests =
		"32:55:33:200:34:71:35:aGVsbG8gdGhlcmU=:37:2 days ago:36:1:1:Friend:2:201:16:201:3:800:4:20:9:2:10:3:11:1:14:0:15:0:29:1:31:0:"
		"32:56:33:201:34:71:35:Zm9v:37:1 hour ago:36:1:1:Other:2:202:16:202:3:50:4:1:9:4:10:9:11:9:14:0:15:0:29:1:31:0:"
		"#1:2:10";
	const char* kCannedUserList =
		"1:Alpha:2:10:16:110:3:5:4:0:9:1:10:0:11:0:29:0|1:Beta:2:11:16:111:3:6:4:1:9:2:10:1:11:1:29:0|1:Gamma:2:12:16:112:3:7:4:2:9:3:10:2:11:2:29:0";
}

// net_userinfo:<accountID> - getGJUserInfo for a public account (71 = RobTop); dumps the parse to OPENDASH_NET_OUT
OD_SMOKE_UI(net_userinfo)
{
	const int id = std::atoi(arg.c_str());
	g_userInfoSmoke.accountID = id;
	GJSocialManager::getInstance()->_userInfoDelegate = &g_userInfoSmoke;
	GJSocialManager::getInstance()->getGJUserInfo(id);
}

// net_canned: the login-only parsers fed with canned responses (no network); dumps everything
OD_SMOKE_UI(net_canned)
{
	std::ofstream f(outPath(), std::ios::trunc);
	f << "== canned user info (GJUserScore::createWithResponse)\n";
	std::unique_ptr<GJUserScore> u(GJUserScore::createWithResponse(kCannedUser));
	dumpUser(f, "user", u.get());
	f << "== canned friend request page (records '|' separated, '#' page info)\n";
	std::string page = kCannedFriendRequests;
	auto hash = page.find('#');
	f << "pageInfo=" << page.substr(hash + 1) << "\n";
	std::string records = page.substr(0, hash);
	size_t start = 0;
	while (start <= records.size())
	{
		size_t end = records.find("32:", start + 1);
		std::string rec = records.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (!rec.empty())
		{
			std::unique_ptr<GJFriendRequest> r(GJFriendRequest::createWithResponse(rec));
			std::unique_ptr<GJUserScore> s(GJUserScore::createWithResponse(rec));
			dumpFriendRequest(f, r.get());
			dumpUser(f, " sender", s.get());
		}
		if (end == std::string::npos) break;
		start = end;
	}
	f << "== canned user list (get_blocked-like, '|' separated)\n";
	std::string list = kCannedUserList;
	for (const auto& rec : GameToolbox::splitByDelimStringView(list, '|'))
	{
		std::unique_ptr<GJUserScore> s(GJUserScore::createWithResponse(rec));
		dumpUser(f, "listEntry", s.get());
	}
	f << "== the -1 transport error gives null\n";
	std::unique_ptr<GJUserScore> none(GJUserScore::createWithResponse("-1"));
	dumpUser(f, "minus1", none.get());
}

// net_mut: every mutating social POST once (the READONLY guard blocks them: check the BLOCKED lines in the netlog)
OD_SMOKE_UI(net_mut)
{
	auto* s = GJSocialManager::getInstance();
	s->uploadFriendRequest(71, "hello from the net smoke");
	s->deleteFriendRequests({71}, false);
	s->deleteFriendRequests({71, 72, 73}, true);
	s->acceptFriendRequest(71, 555);
	s->readFriendRequest(555);
	s->removeFriend(71);
	s->blockUser(71);
	s->unblockUser(71);
	s->followUser(71, true);
	s->followUser(71, false);
	s->muteUser(71, true);
	s->updateAccountSettings(0, 0, 0, 0, 0, "yt", "tw", "twitch", "insta", "tiktok", "discord", "custom");
}

// net_lists: the read-only list endpoints (getUserList type 0 / 3 / 4 / 1) and the friend request pages
OD_SMOKE_UI(net_lists)
{
	auto* s = GJSocialManager::getInstance();
	s->getUserList(0);
	s->getUserList(3);
	s->getUserList(4);
	s->getUserList(1);
	s->getFriendRequests(0, 0, 10);
	s->getFriendRequests(1, 0, 10, std::string(), false);
}
