#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "GJNotification.h"
#include "GJUserMessage.h"

// Legacy inbox + Notifications endpoints of GD 2.209 (GD keeps them in GameLevelManager); request = getBasePostString + fields + secret Wmfd2893gb7.
// GD: getUserMessages 0x15a400, downloadUserMessage 0x15aa80 / 0x15acc0, deleteUserMessages 0x15b4b0 / 0x15b920, getNotifications FUN_14024ccf0, claimReward FUN_14024f7d0
namespace InboxNet
{
	struct MessagesPage
	{
		std::vector<GJUserMessage> messages;
		int total = 0;     // info[0]
		int offset = 0;    // info[1]
		int count = 0;     // info[2] (page size)
	};
	struct NotificationsPage
	{
		std::vector<GJNotification> notifications;
		int total = 0, offset = 0, count = 0;
	};

	// ok = false: the server answered "-1" or the request failed (GD: the delegate's failed slot)
	using MessagesCallback = std::function<void(const std::string& key, bool ok, const MessagesPage& page)>;
	using NotificationsCallback = std::function<void(const std::string& key, bool ok, const NotificationsPage& page)>;
	using MessageCallback = std::function<void(int messageID, bool ok, const GJUserMessage& message)>;
	// delete / claim: ok plus the raw response code (GD upload action slots)
	using ActionCallback = std::function<void(bool ok, int id)>;

	// GameLevelManager::getUserMessages: false when the same key is already in flight (or no request was sent).
	// `total` is the server total the page was last shown with (the request's &total= field).
	bool getUserMessages(bool sent, int page, int total, MessagesCallback cb);
	// The cached page for a key (GameLevelManager::getStoredOnlineLevels on "messages_%i_%i"), nullptr when absent.
	const MessagesPage* storedMessages(bool sent, int page);
	// GameLevelManager::invalidateMessages (drops the cached pages of one box)
	void invalidateMessages(bool sent);
	// GameLevelManager::messageWasRemoved: drops one message from the cached pages
	void messageWasRemoved(int messageID, bool sent);
	// GameLevelManager::downloadUserMessage (body fetch for GJMessagePopup)
	bool downloadUserMessage(int messageID, bool isSender, MessageCallback cb);
	// GameLevelManager::deleteUserMessages: ids = one message (messageID=) or many (messages=a,b,c)
	bool deleteUserMessages(const std::vector<int>& ids, bool isSender, ActionCallback cb);
	// GameLevelManager::getNotifications (FUN_14024ccf0): mask = the notification filter bits
	bool getNotifications(int page, int total, NotificationsCallback cb);
	// GameManager "gv_0239" notification filter (default 0xffff), bits 0-1 cleared while 0218 / 0219 are set (FUN_14024cf20)
	int notificationMask();
	// FUN_14024f7d0: claimGJNotificationReward (chk = random(5) + base64EncodeEnc(counter, "59182"), TODO counter)
	bool claimNotificationReward(int notificationID, ActionCallback cb);

	bool isInFlight(const std::string& key);

	// Response parsers (also what the canned smoke screens feed through the real code path).
	// "-1" (or any negative answer) -> ok false. Records are "|"-separated, the info tail "#total:offset:count".
	void handleMessagesResponse(const std::string& key, const std::string& response, MessagesCallback cb);
	void handleNotificationsResponse(const std::string& key, const std::string& response, NotificationsCallback cb);
	bool parseMessages(const std::string& response, MessagesPage& out);
	bool parseNotifications(const std::string& response, NotificationsPage& out);

	// Client-side timers (GameLevelManager::makeTimeStamp / getTimeLeft): "upd_messages" / "upd_notifications"
	// update button cooldown (5 s). Returns the seconds left (0 = free to update).
	int updateTimeLeft(const std::string& key);
	void makeTimeStamp(const std::string& key);
}
