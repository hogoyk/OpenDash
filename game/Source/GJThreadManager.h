#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "GJMessageThread.h"
#include "GJUserScore.h"

// 2.209 threads (DMs / group chats), GameLevelManager's request pattern. FUN_140xxxxxx: sendGJThreadMessage 247010, adminThreadAction 245c90,
// getGJThreads 247c30, ...Messages 248d30, search 249660, ...Invites 24bf40, ...Members 24fc50, updateGJThread 250190; completions via FUN_140217690.

class GJThreadManager;

// Delegate (GD: a virtual interface with slots 0x18 / 0x20 / 0x28 used by the parsers above).
class GJThreadDelegate
{
public:
	virtual ~GJThreadDelegate() = default;
	virtual void threadSendFinished(int threadID, const std::string& error) {}
	virtual void threadsFinished(int page, const std::vector<GJMessageThread>& threads, int totalPages, const std::string& error) {}
	virtual void threadMessagesFinished(int threadID, const std::vector<GJThreadMessage>& messages, bool hasMore, const std::string& error) {}
	virtual void threadSearchFinished(int threadID, const std::vector<GJThreadMessage>& messages, bool hasMore, const std::string& error) {}
	virtual void threadInvitesFinished(const std::vector<GJMessageThread>& invites, const std::string& error) {}
	virtual void threadMembersFinished(int threadID, const std::vector<int>& accountIDs, const std::string& error) {}
	virtual void threadUpdateFinished(int threadID, int mode, const std::string& error) {}
};

class GJThreadManager
{
public:
	static GJThreadManager* shared();

	// Requests (return false when a request with the same key is already in flight, like GD's pending dictionary).
	bool sendThreadMessage(GJThreadDelegate* delegate, int threadID, int toAccountID, const std::string& subject,
		const std::string& body, uint64_t token, const std::string& targets, bool isDM, const std::string& description,
		const std::string& emote);
	bool getThreads(GJThreadDelegate* delegate, int page, int filter, const std::string& search);
	bool getThreadMessages(GJThreadDelegate* delegate, int threadID, int64_t beforeID, int64_t afterID, int mv,
		int64_t aroundID);
	bool searchThreadMessages(GJThreadDelegate* delegate, int threadID, int64_t beforeID, const std::string& query);
	bool getThreadInvites(GJThreadDelegate* delegate);
	bool getThreadMembers(GJThreadDelegate* delegate, int threadID);
	bool updateThread(GJThreadDelegate* delegate, int threadID, int mode, const std::string& value);

	// Pure response parsers (the request lambdas call these; the smoke test feeds canned bodies).
	static std::vector<GJThreadMessage> parseMessageSection(const std::string& section);
	static bool parseThreadList(const std::string& body, std::vector<GJMessageThread>& out, int& pages, int& total);
	static std::vector<GJMessageThread> parseInvites(const std::string& body);
	static std::vector<int> parseMembers(const std::string& body);

	// FUN_14024ae00 (2.209): thread user sections "A#B#C" (getGJThreadMembers, sections 1..3 of getGJThreadMessages). A = '|' GJUserScore
	// records (accountID > 0) -> +0x4b8; B = "accountID:userID:<b64 name>:icon:col1:col2:glowCol:iconType:special" -> +0x4c8; C -> +0x4c0.
	void storeThreadUsers(int threadID, const std::string& body);
	// FUN_14024ad20: the thread's member list (A); nullptr when none was stored
	const std::vector<GJUserScore>* threadMembers(int threadID) const;
	// +0x4c8 (B), read directly by the message rows (FUN_1400e0730) when a sender is not a member
	const std::vector<GJUserScore>* threadCompactUsers(int threadID) const;
	// FUN_14024be60: +0x4c0 (C)
	const std::vector<GJUserScore>* threadExtraUsers(int threadID) const;

	// Notifications (GD: CCNotificationCenter "ThreadsChangedNotification" / "ThreadSelectionChangedNotification").
	using Observer = std::function<void(const std::string& name)>;
	int addObserver(const std::string& name, Observer observer);
	void removeObserver(int handle);
	void postNotification(const std::string& name);

private:
	std::map<std::string, bool> _pending;   // in-flight request keys (GD: param_1+0x4b0 CCDictionary)
	bool _sendingNewThread = false;         // GD this+0x209: last threadSend was for a new thread (threadID 0)
	bool _sendingIsDM = false;              // GD this+0x208
	int _threadPages = 0;                   // GD this+0x224 (getThreads header field 3)
	int _threadTotal = 0;                   // GD this+0x228 (getThreads header field 4)
	std::map<int, std::pair<std::string, Observer>> _observers;
	std::map<int, std::vector<GJUserScore>> _threadMembers;   // +0x4b8
	std::map<int, std::vector<GJUserScore>> _threadCompact;   // +0x4c8
	std::map<int, std::vector<GJUserScore>> _threadExtra;     // +0x4c0
	int _nextObserver = 1;
};
