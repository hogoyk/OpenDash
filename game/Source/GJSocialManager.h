#pragma once
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class GJUserScore;
class GJFriendRequest;

// GameLevelManager::onGetFriendRequestsCompleted result (GD storeCommentsResult + the CCArray of user scores)
struct FriendRequestResult
{
	std::vector<std::shared_ptr<GJUserScore>> users;   // the page, in server order
	std::string pageInfo;                                // "total:offset:count" of the page (setupPageInfo)
	double time = 0.0;
};

// The social half of GD's GameLevelManager / GJAccountManager (2.209). Each delegate is ONE raw pointer like GD's (a later
// screen replaces the earlier one); a screen clears it in its destructor if it is still the delegate.
namespace GJSocialAction
{
	// Upload-action type codes passed to UploadActionDelegate::uploadAction{Finished,Failed}(id, type) (GD 2.209 on...Completed):
	// the response "-1" -> failed, anything else -> finished. id = accountID, except AcceptFriendRequest (requestID).
	enum : int
	{
		UploadFriendRequest  = 0x23,   // GameLevelManager::onUploadFriendRequestCompleted (RVA 0x2528e0)
		DeleteFriendRequests = 0x24,   // GameLevelManager::onDeleteFriendRequestCompleted (RVA 0x252ed0)
		AcceptFriendRequest  = 0x25,   // GameLevelManager::onAcceptFriendRequestCompleted (RVA 0x253440), id = requestID
		RemoveFriend         = 0x27,   // GameLevelManager::onRemoveFriendCompleted (RVA 0x253cf0)
		BlockUser            = 0x28,   // GameLevelManager::onBlockUserCompleted (RVA 0x254330)
		UnblockUser          = 0x29,   // GameLevelManager::onUnblockUserCompleted (RVA 0x2549b0)
		// TODO(decomp): mute (0x24d0e0) and follow (0x24e790) have no upload-type code; they use their own delegates.
	};
}

class GJSocialManager
{
public:
	static GJSocialManager* getInstance();

	// ---- delegates (see the note above) ----
	struct UploadActionDelegate
	{
		virtual ~UploadActionDelegate() = default;
		virtual void uploadActionFinished(int id, int type) = 0;   // GD slot +0
		virtual void uploadActionFailed(int id, int type) = 0;     // GD slot +8
	};
	UploadActionDelegate* _uploadActionDelegate = nullptr;   // GD +0x5d0

	struct UserInfoDelegate
	{
		virtual ~UserInfoDelegate() = default;
		virtual void getUserInfoFinished(GJUserScore* user) = 0;   // GD slot +0
		virtual void getUserInfoFailed(int accountID) = 0;         // GD slot +8
		virtual void userInfoChanged(GJUserScore* user) = 0;       // GD slot +0x10
	};
	UserInfoDelegate* _userInfoDelegate = nullptr;           // GD +0x5c8

	struct FriendRequestDelegate
	{
		virtual ~FriendRequestDelegate() = default;
		// GD onGetFriendRequestsCompleted (+0x5e0): slot 0 = finished(array, key), slot +8 = failed(key, code),
		// slot +0x10 = setupPageInfo(info, key) (called before the records are parsed)
		virtual void loadFRequestsFinished(const FriendRequestResult& result, const std::string& key) = 0;
		virtual void loadFRequestsFailed(const std::string& key, int code) = 0;
		virtual void setupPageInfo(const std::string& info, const std::string& key) = 0;
	};
	FriendRequestDelegate* _friendRequestDelegate = nullptr; // GD +0x5e0

	// GD +0x5d8: the user lists (friends / following / muted / blocked, type codes below)
	struct UserListDelegate
	{
		virtual ~UserListDelegate() = default;
		// GD onGetUserListCompleted: slot 0 = finished(list, type), slot +8 = failed(type, code)
		virtual void getUserListFinished(const std::vector<std::shared_ptr<GJUserScore>>& list, int type) = 0;
		virtual void getUserListFailed(int type, int code) = 0;
		// GD slot +0x10 (removeUserFromList) and +0x18 (forceReloadList, called after follow / mute / block)
		virtual void userListChanged(const std::vector<std::shared_ptr<GJUserScore>>& list, int type) = 0;
		virtual void forceReloadList(int type) = 0;
	};
	UserListDelegate* _userListDelegate = nullptr;

	// GD +0x218: follow completion, slot +0 success / slot +8 failure, both (accountID, follow) (0x250db0's completion)
	struct FollowDelegate
	{
		virtual ~FollowDelegate() = default;
		virtual void followFinished(int accountID, bool follow) {}
		virtual void followFailed(int accountID, bool follow) = 0;
	};
	FollowDelegate* _followDelegate = nullptr;

	// GD +0x210: mute completion failure (slot +0x28, only when the mute flag is set)
	struct MuteDelegate
	{
		virtual ~MuteDelegate() = default;
		virtual void muteFailed(int accountID) = 0;
	};
	MuteDelegate* _muteDelegate = nullptr;

	// GD GJAccountManager +0x1c0: updateAccountSettings completion (no arguments)
	struct UpdateAccountSettingsDelegate
	{
		virtual ~UpdateAccountSettingsDelegate() = default;
		virtual void updateSettingsFinished() = 0;
		virtual void updateSettingsFailed() = 0;
	};
	UpdateAccountSettingsDelegate* _accountSettingsDelegate = nullptr;

	// User info (GameLevelManager::getGJUserInfo 0x238350 / onGetGJUserInfoCompleted 0x238570); dedupes in-flight requests ("account_%i"),
	// result via _userInfoDelegate.
	void getGJUserInfo(int accountID);
	// Stored user infos (the GD +0x4d0 dictionary keyed by accountID). nullptr when not cached.
	GJUserScore* getStoredUserInfo(int accountID) const;
	// Replaces the stored copy of user->_accountID with a copy of *user (GD keeps the object itself)
	void userInfoChanged(GJUserScore* user);

	// GameLevelManager::getFriendRequests (2.209 RVA 0x251a50): getGJFriendRequests20.php. getSent 0 = received, nonzero = sent
	// (&getSent=1); ignored = the ignored list (fReqI, &getSent=2).
	void getFriendRequests(int getSent, int page, int total, const std::string& search = std::string(), bool ignored = false);
	const FriendRequestResult* getStoredFriendRequests(const std::string& key) const;
	std::shared_ptr<GJFriendRequest> getStoredFriendRequest(int accountID) const;
	// GameLevelManager::uploadFriendRequest (0x2524b0): friendReq_%i dedupe; returns false if one is in flight.
	bool uploadFriendRequest(int toAccountID, const std::string& comment);
	// GameLevelManager::deleteFriendRequests (0x252ac0): accountIDs.size()==1 -> targetAccountID, more -> &accounts=
	// (comma separated); isSender = the sent tab. Returns false for an empty list or an in-flight request.
	bool deleteFriendRequests(const std::vector<int>& accountIDs, bool isSender);
	// GameLevelManager::acceptFriendRequest (0x2530f0): accFriendReq_%i_%i
	bool acceptFriendRequest(int targetAccountID, int requestID);
	// GameLevelManager::readFriendRequest (0x253650): readFriendReq_%i
	bool readFriendRequest(int requestID);
	// GameLevelManager::friendRequestWasRemoved (0x256090): removes the request from the stored lists of isSender
	void friendRequestWasRemoved(bool isSender, bool notify);
	void invalidateRequests();

	// ---- friends / blocking ----
	// GameLevelManager::removeFriend (0x2539b0), blockUser (0x254000), unblockUser (0x254670)
	bool removeFriend(int targetAccountID);
	bool blockUser(int targetAccountID);
	bool unblockUser(int targetAccountID);
	// GameLevelManager::removeUserFromList (0x254b70): drops accountID from the stored list of `type`
	void removeUserFromList(int accountID, int type);
	// GameLevelManager::getUserList (0x254c20): type 0 friends, 3 following, 4 muted, anything else blocked
	// (key get_friends / get_following / get_muted / get_blocked, getGJUserList20.php "&type=%i")
	void getUserList(int type);
	// the stored list of a type (GD +0x480 dictionary); nullptr when it has not been loaded
	const std::vector<std::shared_ptr<GJUserScore>>* getStoredUserList(int type) const;

	// ---- follow / mute ----
	// GameLevelManager::isFollowingUser (0x2222c0): the local following set (GD +0x368)
	bool isFollowingUser(int accountID) const;
	int followingCount() const { return (int)_following.size(); }   // CCDictionary::count(m_followedCreators)
	// GameLevelManager::follow / unfollow (0x24e790): followGJUser.php / unfollowGJUser.php, key follow_%i
	bool followUser(int accountID, bool follow);
	bool unfollowUser(int accountID) { return followUser(accountID, false); }
	// GameLevelManager::getFollowing (0x24ebf0, getGJFollowing.php "&ack=1") / syncFollowing (0x24ef00, syncGJFollowing.php)
	void getFollowing();
	void syncFollowing();
	// FUN_140222140 (add) / 0x2222c0 (remove; misported as "isFollowingUser"): change the local following set only,
	// no request (ProfilePage::loadPageFromUserInfo syncs it to the server's GJUserScore +0x318 under gv 0241)
	void setFollowingLocal(int accountID, bool following);
	// GameLevelManager::muteUser (0x24d0e0): mute_%i, muteGJUser.php "&targetAccountID=%i&mute=%i"
	bool muteUser(int targetAccountID, bool mute);

	// GJAccountManager::updateAccountSettings 0x307170 / onUpdateAccountSettingsCompleted 0x307600: the "acc_sett" POST, mS = message
	// state, frS = friend requests, cS = comment history, gF / gO (2.209 extra flags). False when a request is in flight.
	bool updateAccountSettings(int mS, int frS, int cS, int gF, int gO, const std::string& yt, const std::string& twitter,
		const std::string& twitch, const std::string& instagram, const std::string& tiktok, const std::string& discord,
		const std::string& custom);

	// ---- helpers ----
	bool isKeyInFlight(const std::string& key) const;

	// Account-needed alert (FUN_140306ee0): "You need an <cl>account</c> to %s.\nYou can create one for free in the
	// <cy>main menu</c>." with the "Account Needed" title and a "Close" button. `action` is the %s text.
	static void showAccountRequiredAlert(const std::string& action);

	// The followed set is stored in GameManager ("social_following"), never in a save file of ours.
	void loadFollowing();
	void saveFollowing();

private:
	GJSocialManager() = default;
	void removeFromRequestLists(int accountID, bool isSender);
	void resetUserList(int type);

	std::map<int, std::shared_ptr<GJUserScore>> _userInfos;          // GD +0x4d0 (stored user infos keyed by accountID)
	std::map<int, std::shared_ptr<GJFriendRequest>> _friendRequests; // GD +0x4d8 (keyed by accountID)
	std::map<std::string, FriendRequestResult> _friendRequestResults; // GD storeCommentsResult per key
	std::map<int, std::vector<std::shared_ptr<GJUserScore>>> _userLists; // GD +0x480 (by list type)
	std::set<std::string> _inFlight;                                 // GD +0x4b0 / +0x140 (in-flight keys)
	std::set<int> _following;                                        // GD +0x368 (followed accountIDs)
	bool _followingLoaded = false;
};
