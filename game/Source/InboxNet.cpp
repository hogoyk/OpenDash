#include "InboxNet.h"

#include <chrono>
#include <cstdio>
#include <map>
#include <optional>
#include <set>

#include <fmt/format.h>

#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"

USING_NS_AX;

namespace
{
	const char* kMessagesURL = "https://www.boomlings.com/database/getGJMessages20.php";
	const char* kDownloadURL = "https://www.boomlings.com/database/downloadGJMessage20.php";
	const char* kDeleteURL = "https://www.boomlings.com/database/deleteGJMessages20.php";
	const char* kNotificationsURL = "https://www.boomlings.com/database/getGJNotifications.php";
	const char* kClaimURL = "https://www.boomlings.com/database/claimGJNotificationReward.php";

	// GameLevelManager's upd_* timers: the update button is free once 5 s have passed (getTimeLeft(key, 5.0))
	constexpr double kUpdateCooldown = 5.0;

	struct State
	{
		std::map<std::string, InboxNet::MessagesPage> stored;   // messages_<sent>_<page>
		std::set<std::string> inFlight;
		std::map<std::string, double> stamps;                    // makeTimeStamp, seconds (steady clock)
	};
	State& state()
	{
		static State s;
		return s;
	}

	double now()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::string messagesKey(bool sent, int page)
	{
		char buf[64];
		std::snprintf(buf, sizeof(buf), "messages_%i_%i", sent ? 1 : 0, page);
		return buf;
	}

	// splitByDelim keeps empty fields, like CCString splits in GD
	std::vector<std::string> split(std::string_view s, char sep)
	{
		std::vector<std::string> out;
		size_t p = 0;
		for (;;)
		{
			size_t q = s.find(sep, p);
			out.emplace_back(s.substr(p, q == std::string_view::npos ? std::string_view::npos : q - p));
			if (q == std::string_view::npos) break;
			p = q + 1;
		}
		return out;
	}

	// responseToDict: "key:value:key:value" -> map (a trailing odd key is dropped)
	std::map<std::string, std::string> responseToDict(const std::string& record)
	{
		std::map<std::string, std::string> d;
		const auto f = split(record, ':');
		for (size_t i = 0; i + 1 < f.size(); i += 2) d[f[i]] = f[i + 1];
		return d;
	}

	// The shared secret of the message endpoints: "%c%s%s%c%c%s" -> "Wmfd2893gb7" (GameToolbox::kGJSecret)
	std::string secret()
	{
		return GameToolbox::kGJSecret;
	}

	// ZipUtils::base64EncodeEnc: base64 of (data XOR key), URL-safe alphabet (same as ChallengesPage)
	std::string base64EncodeEnc(const std::string& data, const std::string& key)
	{
		std::string x = data;
		for (size_t i = 0; i < x.size(); i++) x[i] ^= key[i % key.size()];
		std::string out = ax::utils::base64Encode(x.data(), x.size());
		for (char& c : out) c = c == '+' ? '-' : c == '/' ? '_' : c;
		return out;
	}

	// GameLevelManager::isDLActive / addDLToActive around ProcessHttpRequest: one request per key at a time
	bool startRequest(const std::string& key, const char* url, const std::string& post,
		std::function<void(const std::optional<std::string>&)> done)
	{
		auto& st = state();
		if (st.inFlight.count(key)) return false;
		st.inFlight.insert(key);
		GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
			[key, done](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				state().inFlight.erase(key);
				done(GameToolbox::getResponse(response));
			});
		return true;
	}
}

namespace InboxNet
{
	bool isInFlight(const std::string& key)
	{
		return state().inFlight.count(key) != 0;
	}

	bool parseMessages(const std::string& response, MessagesPage& out)
	{
		out = MessagesPage();
		const auto parts = split(response, '#');
		if (parts.size() < 2) return false;   // count > 1 in GD's onGetUserMessagesCompleted
		for (const auto& rec : split(parts[0], '|'))
		{
			if (rec.empty()) continue;
			GJUserMessage m;
			if (GJUserMessage::create(responseToDict(rec), m)) out.messages.push_back(std::move(m));
		}
		const auto info = split(parts[1], ':');
		auto num = [&](size_t i) { return i < info.size() ? GameToolbox::stoi(info[i]) : 0; };
		out.total = num(0);
		out.offset = num(1);
		out.count = num(2);
		return true;
	}

	bool parseNotifications(const std::string& response, NotificationsPage& out)
	{
		out = NotificationsPage();
		const auto parts = split(response, '#');
		if (parts.size() < 2) return false;
		for (const auto& rec : split(parts[0], '|'))
		{
			if (rec.empty()) continue;
			GJNotification n;
			if (GJNotification::create(responseToDict(rec), n)) out.notifications.push_back(std::move(n));
		}
		const auto info = split(parts[1], ':');
		auto num = [&](size_t i) { return i < info.size() ? GameToolbox::stoi(info[i]) : 0; };
		out.total = num(0);
		out.offset = num(1);
		out.count = num(2);
		return true;
	}

	void handleMessagesResponse(const std::string& key, const std::string& response, MessagesCallback cb)
	{
		MessagesPage page;
		// "-1": GD's error answer (the failed slot); anything unparsable is a failure too
		const bool ok = response != "-1" && parseMessages(response, page);
		if (ok)
			state().stored[key] = page;   // GameLevelManager::getStoredOnlineLevels cache
		if (cb) cb(key, ok, page);
	}

	void handleNotificationsResponse(const std::string& key, const std::string& response, NotificationsCallback cb)
	{
		NotificationsPage page;
		// "-2": no notifications at all (empty success); "-1" / negative: failure
		if (response == "-2")
		{
			if (cb) cb(key, true, page);
			return;
		}
		const bool ok = !response.empty() && response[0] != '-' && parseNotifications(response, page);
		if (cb) cb(key, ok, page);
	}

	bool getUserMessages(bool sent, int page, int total, MessagesCallback cb)
	{
		const std::string key = messagesKey(sent, page);
		// POST: base + "&page=%i&total=%i&secret=%s" [+ "&getSent=1"] (2.209 0x2387e0)
		std::string post = GameToolbox::getBasePostString();
		post += fmt::format("&page={}&total={}&secret={}", page, total, secret());
		if (sent) post += "&getSent=1";
		return startRequest(key, kMessagesURL, post, [key, cb](const std::optional<std::string>& r) {
			if (!r) { if (cb) cb(key, false, MessagesPage()); return; }
			handleMessagesResponse(key, *r, cb);
		});
	}

	const MessagesPage* storedMessages(bool sent, int page)
	{
		auto it = state().stored.find(messagesKey(sent, page));
		return it == state().stored.end() ? nullptr : &it->second;
	}

	void invalidateMessages(bool sent)
	{
		// GameLevelManager::invalidateMessages: drops the cached pages of one box
		auto& st = state();
		for (int p = 0; p < 1000; p++)
		{
			if (st.stored.erase(messagesKey(sent, p)) == 0) break;
		}
	}

	void messageWasRemoved(int messageID, bool sent)
	{
		// GameLevelManager::messageWasRemoved: removes the id from the cached pages of that box
		auto& st = state();
		for (int p = 0; p < 1000; p++)
		{
			auto it = st.stored.find(messagesKey(sent, p));
			if (it == st.stored.end()) break;
			auto& v = it->second.messages;
			for (size_t i = 0; i < v.size(); i++)
			{
				if (v[i].messageID == messageID)
				{
					v.erase(v.begin() + static_cast<std::ptrdiff_t>(i));
					break;
				}
			}
		}
	}

	bool downloadUserMessage(int messageID, bool isSender, MessageCallback cb)
	{
		const std::string key = fmt::format("message_{}", messageID);
		// POST: base + "&messageID=%i&secret=%s" [+ "&isSender=1"] (2.209 0x2390c0)
		std::string post = GameToolbox::getBasePostString();
		post += fmt::format("&messageID={}&secret={}", messageID, secret());
		if (isSender) post += "&isSender=1";
		return startRequest(key, kDownloadURL, post, [messageID, cb](const std::optional<std::string>& r) {
			GJUserMessage m;
			const bool ok = r && *r != "-1" && GJUserMessage::create(responseToDict(*r), m);
			if (cb) cb(messageID, ok, m);
		});
	}

	bool deleteUserMessages(const std::vector<int>& ids, bool isSender, ActionCallback cb)
	{
		// key "delMsg_<id|-1>_<sent>" (2.209 0x2396c0)
		const int first = ids.size() == 1 ? ids[0] : -1;
		const std::string key = fmt::format("delMsg_{}_{}", first, isSender ? 1 : 0);
		// POST: base + "&secret=%s" [+ "&isSender=1"] + ("&messageID=%i" | "&messages=" + ids joined by ',')
		std::string post = GameToolbox::getBasePostString();
		post += fmt::format("&secret={}", secret());
		if (isSender) post += "&isSender=1";
		if (ids.size() == 1)
		{
			post += fmt::format("&messageID={}", ids[0]);
		}
		else
		{
			post += "&messages=";
			for (size_t i = 0; i < ids.size(); i++)
				post += (i ? "," : "") + std::to_string(ids[i]);
		}
		return startRequest(key, kDeleteURL, post, [first, cb](const std::optional<std::string>& r) {
			const bool ok = r && *r != "-1";
			if (cb) cb(ok, first);
		});
	}

	int notificationMask()
	{
		// FUN_14024cf20: gv_0239 (default 0xffff), bits 0-1 cleared while gv 0218 or 0219 is set
		GameManager* gm = GameManager::getInstance();
		int mask = gm->get<int>("gv_0239");
		if (mask == 0) mask = 0xffff;
		if (gm->getGameVariable("0218") || gm->getGameVariable("0219"))
			mask &= ~3;
		return mask;
	}

	bool getNotifications(int page, int total, NotificationsCallback cb)
	{
		const std::string key = fmt::format("notifications_{}", page);
		// POST: base + "&page=%i&total=%i&mask=%i&secret=%s" (2.209 0x24ccf0)
		std::string post = GameToolbox::getBasePostString();
		post += fmt::format("&page={}&total={}&mask={}&secret={}", page, total, notificationMask(), secret());
		return startRequest(key, kNotificationsURL, post, [key, cb](const std::optional<std::string>& r) {
			if (!r) { if (cb) cb(key, false, NotificationsPage()); return; }
			handleNotificationsResponse(key, *r, cb);
		});
	}

	bool claimNotificationReward(int notificationID, ActionCallback cb)
	{
		const std::string key = fmt::format("notifReward_{}", notificationID);
		// chk (2.209 FUN_14025d400 = 2.2091 FUN_25fa30): random(5) + base64EncodeEnc("%i" GameManager +0x3a0 - +0x3a4, "59182")
		const std::string chk = GameLevelManager::randomCheck();
		// POST: base + "&notificationID=%i&secret=%s&chk=%s" (2.209 0x24f7d0)
		std::string post = GameToolbox::getBasePostString();
		post += fmt::format("&notificationID={}&secret={}&chk={}", notificationID, secret(), chk);
		return startRequest(key, kClaimURL, post, [notificationID, cb](const std::optional<std::string>& r) {
			// TODO(decomp): the success body of FUN_14024f4f0 (reward type / amount) is not parsed yet
			const bool ok = r && *r != "-1";
			if (cb) cb(ok, notificationID);
		});
	}

	int updateTimeLeft(const std::string& key)
	{
		auto& st = state();
		auto it = st.stamps.find(key);
		if (it == st.stamps.end()) return 0;
		const double left = kUpdateCooldown - (now() - it->second);
		return left <= 0.0 ? 0 : static_cast<int>(left + 0.999);
	}

	void makeTimeStamp(const std::string& key)
	{
		state().stamps[key] = now();
	}
}
