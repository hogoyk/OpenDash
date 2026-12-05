// Social network + data layer (GD 2.209 GameLevelManager / GJAccountManager social half).
// Each function is a port of its 2.209 body; the RVA is in the comment above it.
#include "GJSocialManager.h"
#include "GJUserScore.h"
#include "GJFriendRequest.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "AlertLayer.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include <chrono>
#include <cstdlib>
#include <fmt/format.h>

namespace
{
	// "#" / "|" / "," splits of the server responses (GD FUN_1400d19b0 with the DAT separators)
	std::vector<std::string> splitStr(std::string_view s, std::string_view sep)
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			size_t pos = s.find(sep, start);
			if (pos == std::string_view::npos)
			{
				out.emplace_back(s.substr(start));
				break;
			}
			out.emplace_back(s.substr(start, pos - start));
			start = pos + sep.size();
		}
		return out;
	}

	// GD getSplitIntFromKey: the n-th "_" field of an in-flight key as an int ("friendReq_5" -> 5)
	int keyInt(const std::string& key, size_t n)
	{
		auto parts = splitStr(key, "_");
		return n < parts.size() ? std::atoi(parts[n].c_str()) : 0;
	}

	double nowSeconds()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}

	// ZipUtils::base64URLEncode: base64 with '+' -> '-' and '/' -> '_'
	std::string base64UrlEncode(const std::string& raw)
	{
		std::string s = ax::utils::base64Encode((const unsigned char*)raw.data(), (unsigned int)raw.size());
		for (char& c : s) c = c == '+' ? '-' : c == '/' ? '_' : c;
		return s;
	}

	// "%c%s%s%c%c%s" = 'W' "mfd" "2893" 'g' 'b' '7' (GameToolbox::kGJSecret), the secret of the GLM social POSTs
	constexpr const char* kSecret = GameToolbox::kGJSecret;
	// "%c%s%s%c%c%s" = 'W' "mfv" "3899" 'g' 'c' '9': the secret of the GJAccountManager POSTs (acc_sett)
	constexpr const char* kAccountSecret = "Wmfv3899gc9";

	// the response of a request: the body, or "-1" when the transport failed (GD ProcessHttpRequest)
	std::string bodyOr1(ax::network::HttpResponse* response)
	{
		if (auto str = GameToolbox::getResponse(response)) return *str;
		return "-1";
	}

	// does the server "key:value:..." string contain the key (GD responseToDict + objectForKey != null)
	bool hasKey(std::string_view body, std::string_view key)
	{
		auto parts = GameToolbox::splitByDelimStringView(body, ':');
		for (size_t i = 0; i + 1 < parts.size(); i += 2)
			if (parts[i] == key) return true;
		return false;
	}

	// GD list type -> GLM dictionary key (+0x480): 0 get_friends, 3 get_following, 4 get_muted, else get_blocked
	const char* listKey(int type)
	{
		if (type == 0) return "get_friends";
		if (type == 3) return "get_following";
		if (type == 4) return "get_muted";
		return "get_blocked";
	}
}

GJSocialManager* GJSocialManager::getInstance()
{
	static GJSocialManager* instance = new GJSocialManager();
	return instance;
}

// ---------------------------------------------------------------------------------------------------------------
// user info

// GameLevelManager::getGJUserInfo (2.209 RVA 0x238350): "account_%i" dedupe; getGJUserInfo20.php with
// "&targetAccountID=%i&notifMask=%i&secret=%s"; notifMask = intValue(valueKeeper "gv_0239") (FUN_14024cf20 0x24cf20).
void GJSocialManager::getGJUserInfo(int accountID)
{
	const std::string key = fmt::format("account_{}", accountID);
	if (_inFlight.contains(key)) return;
	_inFlight.insert(key);

	const int notifMask = GameManager::getInstance()->get<int>("gv_0239");
	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&notifMask={}&secret={}", accountID, notifMask, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJUserInfo20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key, accountID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onGetGJUserInfoCompleted (2.209 RVA 0x238570)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_userInfoDelegate) _userInfoDelegate->getUserInfoFailed(accountID);   // slot +8
				return;
			}
			auto user = std::shared_ptr<GJUserScore>(GJUserScore::createWithResponse(body));
			if (!user)
			{
				if (_userInfoDelegate) _userInfoDelegate->getUserInfoFailed(accountID);
				return;
			}
			if (user->_accountID > 0) _userInfos[user->_accountID] = user;

			// friendState 4 (sent) with a requestID ("32") in the dictionary, or 3 (received): a friend request too
			const bool sentWithRequest = user->_friendState == 4 && hasKey(body, "32");
			if (user->_friendState == 3 || sentWithRequest)
			{
				auto fr = std::shared_ptr<GJFriendRequest>(GJFriendRequest::createWithResponse(body));
				if (fr)
				{
					fr->_accountID = accountID;
					if (accountID > 0) _friendRequests[accountID] = fr;
				}
			}
			if (_userInfoDelegate) _userInfoDelegate->getUserInfoFinished(user.get());   // slot +0
		});
}

// GameLevelManager +0x4d0 lookup (the stored user infos)
GJUserScore* GJSocialManager::getStoredUserInfo(int accountID) const
{
	auto it = _userInfos.find(accountID);
	return it == _userInfos.end() ? nullptr : it->second.get();
}

// userInfoChanged: the stored copy of the account becomes a copy of `user` (GD keeps the object itself)
void GJSocialManager::userInfoChanged(GJUserScore* user)
{
	if (!user || user->_accountID <= 0) return;
	auto it = _userInfos.find(user->_accountID);
	if (it != _userInfos.end() && it->second.get() == user) return;
	_userInfos[user->_accountID] = std::make_shared<GJUserScore>(*user);
}

// ---------------------------------------------------------------------------------------------------------------
// friend requests

const FriendRequestResult* GJSocialManager::getStoredFriendRequests(const std::string& key) const
{
	auto it = _friendRequestResults.find(key);
	return it == _friendRequestResults.end() ? nullptr : &it->second;
}

std::shared_ptr<GJFriendRequest> GJSocialManager::getStoredFriendRequest(int accountID) const
{
	auto it = _friendRequests.find(accountID);
	return it == _friendRequests.end() ? nullptr : it->second;
}

// GameLevelManager::getFriendRequests (2.209 RVA 0x251a50): getGJFriendRequests20.php.
// key: "fReq_<getSent>_<page>" ("fReqI_..." for the ignored list) or "fReqS_<getSent>_<page>_<search>" with a search.
void GJSocialManager::getFriendRequests(int getSent, int page, int total, const std::string& search, bool ignored)
{
	const char* prefix = ignored ? "fReqI" : "fReq";
	const std::string key = search.empty()
		? fmt::format("{}_{}_{}", prefix, getSent, page)
		: fmt::format("{}S_{}_{}_{}", prefix, getSent, page, search);
	if (_inFlight.contains(key)) return;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&page={}&total={}&secret={}", page, total, kSecret);
	if (ignored) post += "&getSent=2";
	else if (getSent != 0) post += "&getSent=1";
	if (!search.empty()) post += "&search=" + base64UrlEncode(search);

	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJFriendRequests20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key, getSent, ignored](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onGetFriendRequestsCompleted (2.209 RVA 0x251de0)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_friendRequestDelegate) _friendRequestDelegate->loadFRequestsFailed(key, -1);   // slot +8
				return;
			}
			// "<records>#<total>:<offset>:<count>": the page info goes to setupPageInfo before the records are read
			auto parts = splitStr(body, "#");
			FriendRequestResult result;
			result.time = nowSeconds();
			if (parts.size() > 1)
			{
				result.pageInfo = parts[1];
				if (_friendRequestDelegate) _friendRequestDelegate->setupPageInfo(parts[1], key);   // slot +0x10
				for (const auto& rec : splitStr(parts[0], "|"))
				{
					if (rec.empty()) continue;
					auto user = std::shared_ptr<GJUserScore>(GJUserScore::createWithResponse(rec));
					if (!user) continue;
					auto fr = std::shared_ptr<GJFriendRequest>(GJFriendRequest::createWithResponse(rec));
					if (!fr) continue;
					user->_friendState = getSent != 0 ? 4 : 3;     // (sent flag != 0) + 3
					fr->_isRead = user->_newFriendRequest == 0;    // m_isRead = !newFriendRequest of the user
					fr->_isIgnored = ignored;                      // +0x191 = (key == "fReqI")
					fr->_accountID = user->_accountID;
					if (user->_accountID > 0) _friendRequests[user->_accountID] = fr;
					result.users.push_back(user);
					GameLevelManager::getInstance()->storeUserName(user->_userID, user->_accountID, user->_userName);
				}
			}
			_friendRequestResults[key] = result;
			if (_friendRequestDelegate) _friendRequestDelegate->loadFRequestsFinished(_friendRequestResults[key], key);   // slot 0
		});
}

// GameLevelManager::uploadFriendRequest (2.209 RVA 0x2524b0): "friendReq_%i" dedupe, uploadFriendRequest20.php
// "&toAccountID=%i&comment=%s&secret=%s"; comment = base64URL if non-empty (GD encodes the caller's string in place, FUN_140059ad0).
bool GJSocialManager::uploadFriendRequest(int toAccountID, const std::string& comment)
{
	const std::string key = fmt::format("friendReq_{}", toAccountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	const std::string encoded = comment.empty() ? std::string() : base64UrlEncode(comment);
	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&toAccountID={}&comment={}&secret={}", toAccountID, encoded, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/uploadFriendRequest20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key, toAccountID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onUploadFriendRequestCompleted (2.209 RVA 0x2528e0)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				GameLevelManager::getInstance()->resetTimerForKey(key);
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(toAccountID, GJSocialAction::UploadFriendRequest);
				return;
			}
			auto it = _userInfos.find(toAccountID);
			if (it != _userInfos.end())
			{
				it->second->_friendState = 4;   // the request is sent
				if (_userInfoDelegate) _userInfoDelegate->userInfoChanged(it->second.get());   // slot +0x10
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(toAccountID, GJSocialAction::UploadFriendRequest);
		});
	return true;
}

// GameLevelManager::friendRequestWasRemoved (2.209 RVA 0x256090): the stored request lists of isSender are dropped
// so the next open reloads them. TODO(decomp): the notify branch calls FriendRequestDelegate slot +0x18 (no slot in OpenDash yet).
void GJSocialManager::friendRequestWasRemoved(bool isSender, bool)
{
	const std::string prefix = fmt::format("fReq_{}_", isSender ? 1 : 0);
	for (auto it = _friendRequestResults.begin(); it != _friendRequestResults.end();)
	{
		if (it->first.compare(0, prefix.size(), prefix) == 0) it = _friendRequestResults.erase(it);
		else ++it;
	}
}

// GameLevelManager::removeFriendRequest helper (FUN_140255b10, 2.209 RVA 0x255b10): drops the request of accountID
// from the stored lists of isSender (the reply lists of "fReq_<sent>_*"), TODO(decomp): exact page key of the list.
void GJSocialManager::removeFromRequestLists(int accountID, bool isSender)
{
	const std::string prefix = fmt::format("fReq_{}_", isSender ? 1 : 0);
	for (auto& [key, result] : _friendRequestResults)
	{
		if (key.compare(0, prefix.size(), prefix) != 0) continue;
		auto& users = result.users;
		for (auto u = users.begin(); u != users.end(); ++u)
		{
			if ((*u)->_accountID == accountID)
			{
				users.erase(u);
				break;
			}
		}
	}
	_friendRequests.erase(accountID);
}

// GameLevelManager::deleteFriendRequests (2.209 RVA 0x252ac0): delFriendReq_%i_%i dedupe; deleteGJFriendRequests20.php
// "&targetAccountID=%i&isSender=%i&secret=%s" + "&accounts=a,b,c" for a list (GD's single / list forms).
bool GJSocialManager::deleteFriendRequests(const std::vector<int>& accountIDs, bool isSender)
{
	if (accountIDs.empty()) return false;
	const int targetAccountID = accountIDs.size() == 1 ? accountIDs[0] : 0;
	std::string accounts;
	if (accountIDs.size() > 1)
	{
		for (size_t i = 0; i < accountIDs.size(); i++)
		{
			if (i) accounts += ",";
			accounts += std::to_string(accountIDs[i]);
		}
	}

	const std::string key = fmt::format("delFriendReq_{}_{}", targetAccountID, isSender ? 1 : 0);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&isSender={}&secret={}", targetAccountID, isSender ? 1 : 0, kSecret);
	if (!accounts.empty()) post += "&accounts=" + accounts;
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/deleteGJFriendRequests20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onDeleteFriendRequestCompleted (2.209 RVA 0x252ed0)
			_inFlight.erase(key);
			const int acc = keyInt(key, 1);
			const bool sent = keyInt(key, 2) != 0;
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(acc, GJSocialAction::DeleteFriendRequests);
				return;
			}
			if (auto it = _userInfos.find(acc); it != _userInfos.end())
			{
				it->second->_friendState = 0;
				if (_userInfoDelegate) _userInfoDelegate->userInfoChanged(it->second.get());   // slot +0x10
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(acc, GJSocialAction::DeleteFriendRequests);
			if (acc == -1) friendRequestWasRemoved(sent, true);   // GD: iVar3 == -1 (the list form)
			else removeFromRequestLists(acc, sent);               // FUN_140255b10
		});
	return true;
}

// GameLevelManager::acceptFriendRequest (2.209 RVA 0x2530f0): accFriendReq_%i_%i dedupe; acceptGJFriendRequest20.php
// "&targetAccountID=%i&requestID=%i&secret=%s"
bool GJSocialManager::acceptFriendRequest(int targetAccountID, int requestID)
{
	const std::string key = fmt::format("accFriendReq_{}_{}", targetAccountID, requestID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&requestID={}&secret={}", targetAccountID, requestID, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/acceptGJFriendRequest20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onAcceptFriendRequestCompleted (2.209 RVA 0x253440): the id is the requestID
			_inFlight.erase(key);
			const int acc = keyInt(key, 1);
			const int reqID = keyInt(key, 2);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(reqID, GJSocialAction::AcceptFriendRequest);
				return;
			}
			if (auto it = _userInfos.find(acc); it != _userInfos.end())
			{
				it->second->_friendState = 1;   // friends
				if (_userInfoDelegate) _userInfoDelegate->userInfoChanged(it->second.get());
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(reqID, GJSocialAction::AcceptFriendRequest);
			removeFromRequestLists(acc, false);
			resetUserList(0);   // FUN_140255840(this, 0): the friends list is reloaded
		});
	return true;
}

// GameLevelManager::readFriendRequest (2.209 RVA 0x253650): readFriendReq_%i dedupe; readGJFriendRequest20.php
// "&requestID=%s&secret=%s". TODO(decomp): the completion has no handler body in this port (GD ignores the reply).
bool GJSocialManager::readFriendRequest(int requestID)
{
	const std::string key = fmt::format("readFriendReq_{}", requestID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&requestID={}&secret={}", requestID, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/readGJFriendRequest20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse*) {
			_inFlight.erase(key);
		});
	return true;
}

void GJSocialManager::invalidateRequests()
{
	// GD GameLevelManager::invalidateRequests: the stored request lists are dropped (the next open reloads them)
	for (auto it = _friendRequestResults.begin(); it != _friendRequestResults.end();)
	{
		if (it->first.compare(0, 4, "fReq") == 0) it = _friendRequestResults.erase(it);
		else ++it;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// friends / blocking

// GameLevelManager::removeFriend (2.209 RVA 0x2539b0): removeFriend_%i dedupe; removeGJFriend20.php "&targetAccountID=%i&secret=%s"
bool GJSocialManager::removeFriend(int targetAccountID)
{
	const std::string key = fmt::format("removeFriend_{}", targetAccountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&secret={}", targetAccountID, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/removeGJFriend20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onRemoveFriendCompleted (2.209 RVA 0x253cf0)
			_inFlight.erase(key);
			const int acc = keyInt(key, 1);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(acc, GJSocialAction::RemoveFriend);
				return;
			}
			if (auto it = _userInfos.find(acc); it != _userInfos.end())
			{
				it->second->_friendState = 0;
				if (_userInfoDelegate) _userInfoDelegate->userInfoChanged(it->second.get());
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(acc, GJSocialAction::RemoveFriend);
			removeUserFromList(acc, 0);   // FUN_140255550 / the friends list
		});
	return true;
}

// GameLevelManager::blockUser (2.209 RVA 0x254000): blockUser_%i dedupe; blockGJUser20.php "&targetAccountID=%i&secret=%s"
bool GJSocialManager::blockUser(int targetAccountID)
{
	const std::string key = fmt::format("blockUser_{}", targetAccountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&secret={}", targetAccountID, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/blockGJUser20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onBlockUserCompleted (2.209 RVA 0x254330)
			_inFlight.erase(key);
			const int acc = keyInt(key, 1);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(acc, GJSocialAction::BlockUser);
				return;
			}
			if (auto it = _userInfos.find(acc); it != _userInfos.end())
			{
				it->second->_friendState = 2;   // blocked
				if (_userInfoDelegate) _userInfoDelegate->userInfoChanged(it->second.get());
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(acc, GJSocialAction::BlockUser);
			removeFromRequestLists(acc, false);   // FUN_140255b10(this, acc, 0)
			resetUserList(0);                     // FUN_140255840(this, 0)
			// TODO(decomp): FUN_140239ec0 invalidates the inbox (messages_%i_%i), then FUN_1402222c0 / FUN_140254b70 follow
			removeUserFromList(acc, 0);
			if (_following.erase(acc)) saveFollowing();          // GD: isFollowingUser(acc) removes the follow locally
		});
	return true;
}

// GameLevelManager::unblockUser (2.209 RVA 0x254670): unblock_%i dedupe; unblockGJUser20.php "&targetAccountID=%i&secret=%s"
bool GJSocialManager::unblockUser(int targetAccountID)
{
	const std::string key = fmt::format("unblock_{}", targetAccountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&secret={}", targetAccountID, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/unblockGJUser20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onUnblockUserCompleted (2.209 RVA 0x2549b0)
			_inFlight.erase(key);
			const int acc = keyInt(key, 1);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFailed(acc, GJSocialAction::UnblockUser);
				return;
			}
			if (_uploadActionDelegate) _uploadActionDelegate->uploadActionFinished(acc, GJSocialAction::UnblockUser);
			removeUserFromList(acc, 1);   // the blocked list (FUN_140254b70 with the blocked list)
		});
	return true;
}

// GameLevelManager::removeUserFromList (2.209 RVA 0x254b70 / FUN_140255550 + the erase + slot +0x10 of 0x5d8)
void GJSocialManager::removeUserFromList(int accountID, int type)
{
	auto it = _userLists.find(type);
	if (it == _userLists.end()) return;
	auto& list = it->second;
	for (auto u = list.begin(); u != list.end(); ++u)
	{
		if ((*u)->_accountID == accountID)
		{
			list.erase(u);
			if (_userListDelegate) _userListDelegate->userListChanged(list, type);   // slot +0x10
			return;
		}
	}
}

void GJSocialManager::resetUserList(int type)
{
	_userLists.erase(type);
}

const std::vector<std::shared_ptr<GJUserScore>>* GJSocialManager::getStoredUserList(int type) const
{
	auto it = _userLists.find(type);
	return it == _userLists.end() ? nullptr : &it->second;
}

// GameLevelManager::getUserList (2.209 RVA 0x254c20): isDLActive(key) dedupe; getGJUserList20.php "&type=%i&secret=%s"
void GJSocialManager::getUserList(int type)
{
	const std::string key = listKey(type);
	if (_inFlight.contains(key)) return;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&type={}&secret={}", type, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJUserList20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key, type](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onGetUserListCompleted (2.209 RVA 0x254e50)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_userListDelegate) _userListDelegate->getUserListFailed(type, -1);   // slot +8
				return;
			}
			const int code = std::atoi(body.c_str());
			if (code < 0)
			{
				if (_userListDelegate) _userListDelegate->getUserListFailed(type, -2);
				return;
			}
			std::vector<std::shared_ptr<GJUserScore>> list;
			for (const auto& rec : splitStr(body, "|"))
			{
				auto user = std::shared_ptr<GJUserScore>(GJUserScore::createWithResponse(rec));
				if (!user) continue;
				// the list flags of GD (0x31b / 0x318 / 0x31a): following 3 -> 0x318, muted 4 -> 0x31a, friends 0 -> state 1
				if (type == 0) user->_friendState = 1;
				else if (type == 3) user->_isFollowing = true;
				else if (type == 4) user->_unkMuted = true;
				else user->_friendState = 2;   // blocked (GD: iVar15 == 1 -> friendState 2)
				if (user->_accountID > 0 && user->_userID > 0)
				{
					list.push_back(user);
					GameLevelManager::getInstance()->storeUserName(user->_userID, user->_accountID, user->_userName);
				}
			}
			if (list.empty())
			{
				if (_userListDelegate) _userListDelegate->getUserListFailed(type, code);   // slot +8, empty page
				return;
			}
			_userLists[type] = list;
			if (_userListDelegate) _userListDelegate->getUserListFinished(_userLists[type], type);   // slot 0
		});
}

// ---------------------------------------------------------------------------------------------------------------
// follow / mute

void GJSocialManager::setFollowingLocal(int accountID, bool following)
{
	const bool changed = following ? _following.insert(accountID).second : _following.erase(accountID) > 0;
	if (changed) saveFollowing();
}

// GameLevelManager::isFollowingUser (2.209 RVA 0x2222c0): the following set (GD +0x368 dictionary)
bool GJSocialManager::isFollowingUser(int accountID) const
{
	return _following.contains(accountID);
}

// GameLevelManager::follow / unfollow (2.209 RVA 0x24e790): follow_%i dedupe; followGJUser.php / unfollowGJUser.php,
// "&targetAccountID=%i&secret=%s". Completion (FUN_14024e990) updates the following set, resets list type 3 and forceReloadList(3).
bool GJSocialManager::followUser(int accountID, bool follow)
{
	const std::string key = fmt::format("follow_{}", accountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&secret={}", accountID, kSecret);
	const char* url = follow ? "https://www.boomlings.com/database/followGJUser.php"
		: "https://www.boomlings.com/database/unfollowGJUser.php";
	GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
		[this, key, accountID, follow](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onFollowCompleted (2.209 RVA 0x24e990)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (std::atoi(body.c_str()) < 0)
			{
				if (_followDelegate) _followDelegate->followFailed(accountID, follow);   // slot +8
				return;
			}
			if (follow) _following.insert(accountID);
			else _following.erase(accountID);
			saveFollowing();
			resetUserList(3);
			if (_userListDelegate) _userListDelegate->forceReloadList(3);   // slot +0x18
			if (_followDelegate) _followDelegate->followFinished(accountID, follow);   // slot +0
		});
	return true;
}

// GameLevelManager::getFollowing (2.209 RVA 0x24ebf0): following_%i ... getGJFollowing.php "&ack=1&secret=%s".
// TODO(decomp): the completion FUN_14024d4f0 (the "-2" / "<0" / list branches) is not ported; the list is not parsed yet.
void GJSocialManager::getFollowing()
{
	const std::string key = "following";
	if (_inFlight.contains(key)) return;
	_inFlight.insert(key);
	std::string post = GameToolbox::getBasePostString() + fmt::format("&ack=1&secret={}", kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJFollowing.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse*) {
			_inFlight.erase(key);
		});
}

// GameLevelManager::syncFollowing (2.209 RVA 0x24ef00): syncGJFollowing.php "&follows=%s&ack=1&secret=%s" where follows is
// the comma separated following set. TODO(decomp): the completion is not ported (same parse as getFollowing).
void GJSocialManager::syncFollowing()
{
	const std::string key = "following";
	if (_inFlight.contains(key)) return;
	_inFlight.insert(key);
	std::string follows;
	for (int id : _following)
	{
		if (!follows.empty()) follows += ",";
		follows += std::to_string(id);
	}
	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&follows={}&ack=1&secret={}", follows, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/syncGJFollowing.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse*) {
			_inFlight.erase(key);
		});
}

// GameLevelManager::muteUser (2.209 RVA 0x24d0e0): mute_%i dedupe; muteGJUser.php "&targetAccountID=%i&mute=%i&secret=%s".
// The completion (FUN_14024d300): "-1" -> the mute delegate (only for mute); else the muted list is reset and reloaded.
bool GJSocialManager::muteUser(int targetAccountID, bool mute)
{
	const std::string key = fmt::format("mute_{}", targetAccountID);
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&targetAccountID={}&mute={}&secret={}", targetAccountID, mute ? 1 : 0, kSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/muteGJUser.php", post, ax::network::HttpRequest::Type::POST,
		[this, key, targetAccountID, mute](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onMuteUserCompleted (2.209 RVA 0x24d300)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (mute && _muteDelegate) _muteDelegate->muteFailed(targetAccountID);   // slot +0x28
				return;
			}
			resetUserList(4);                                 // FUN_140255840(this, 4): the muted list
			if (_userListDelegate) _userListDelegate->forceReloadList(4);   // slot +0x18
		});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// account settings

// GJAccountManager::updateAccountSettings (2.209 RVA 0x307170): acc_sett dedupe; updateGJAccSettings20.php with
// "accountID=%i&gjp2=%s&mS=%i&frS=%i&cS=%i&gF=%i&gO=%i&yt=%s&twitter=%s&twitch=%s&instagram=%s&tiktok=%s&discord=%s&custom=%s&secret=%s", secret "Wmfv3899gc9".
bool GJSocialManager::updateAccountSettings(int mS, int frS, int cS, int gF, int gO, const std::string& yt, const std::string& twitter,
	const std::string& twitch, const std::string& instagram, const std::string& tiktok, const std::string& discord,
	const std::string& custom)
{
	const std::string key = "acc_sett";
	if (_inFlight.contains(key)) return false;
	_inFlight.insert(key);

	std::string post = fmt::format(
		"accountID={}&gjp2={}&mS={}&frS={}&cS={}&gF={}&gO={}&yt={}&twitter={}&twitch={}&instagram={}&tiktok={}&discord={}&custom={}&secret={}",
		GameToolbox::accountID(), GameToolbox::accountGJP2(), mS, frS, cS, gF, gO, yt, twitter, twitch, instagram, tiktok, discord,
		custom, kAccountSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/updateGJAccSettings20.php", post, ax::network::HttpRequest::Type::POST,
		[this, key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GJAccountManager::onUpdateAccountSettingsCompleted (2.209 RVA 0x307600)
			_inFlight.erase(key);
			const std::string body = bodyOr1(response);
			if (body == "-1")
			{
				if (_accountSettingsDelegate) _accountSettingsDelegate->updateSettingsFailed();
				return;
			}
			if (_accountSettingsDelegate) _accountSettingsDelegate->updateSettingsFinished();
		});
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// helpers

bool GJSocialManager::isKeyInFlight(const std::string& key) const
{
	return _inFlight.contains(key);
}

// FUN_140306ee0 (2.209 RVA 0x306ee0): FLAlertLayer::create(0, "Account Needed", text, "Close", 0, 380, ...)
void GJSocialManager::showAccountRequiredAlert(const std::string& action)
{
	const std::string text = fmt::format("You need an <cl>account</c> to {}.\nYou can create one for free in the <cy>main menu</c>.", action);
	auto alert = AlertLayer::create("Account Needed", text, "Close", 380.f, nullptr);
	if (alert) alert->show();
}

// The followed set (GD +0x368) round-trips through GameManager as "social_following" (comma separated ids).
void GJSocialManager::loadFollowing()
{
	_followingLoaded = true;
	_following.clear();
	const std::string saved = GameManager::getInstance()->get<std::string>("social_following");
	for (const auto& id : splitStr(saved, ","))
		if (!id.empty()) _following.insert(std::atoi(id.c_str()));
}

void GJSocialManager::saveFollowing()
{
	std::string csv;
	for (int id : _following)
	{
		if (!csv.empty()) csv += ",";
		csv += std::to_string(id);
	}
	GameManager::getInstance()->set<std::string>("social_following", csv);
}
