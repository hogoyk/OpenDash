#include "GJThreadManager.h"
#include "GameToolbox/network.h"
#include "external/base64.h"
#include "GJUserScore.h"
#include "GameLevelManager.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

// Verbatim request/response logic of GD 2.209 threads (see GJThreadManager.h for the RVA table).
// Field separators (decomp constants checked against the parsers): '#' sections, '|' records, ':' fields.

namespace
{
	const char* kBaseURL = "https://www.boomlings.com/database/";

	// ZipUtils::base64URLEncode / base64URLDecode (cocos2d): standard base64 with '+' -> '-' and '/' -> '_'.
	// TODO(decomp): confirm padding handling of ZipUtils::base64URLEncode (kept as standard '=' padding here).
	std::string b64urlEncode(const std::string& s)
	{
		if (s.empty()) return std::string();
		std::string e = base64_encode(reinterpret_cast<const unsigned char*>(s.data()), (unsigned int)s.size());
		for (auto& c : e)
		{
			if (c == '+') c = '-';
			else if (c == '/') c = '_';
		}
		return e;
	}

	std::string b64urlDecode(const std::string& s)
	{
		if (s.empty()) return std::string();
		std::string d = s;
		for (auto& c : d)
		{
			if (c == '-') c = '+';
			else if (c == '_') c = '/';
		}
		return base64_decode(d);
	}

	// FUN_1400d19b0: explode(str, delim) (empty input -> empty list, trailing empty field kept)
	std::vector<std::string> explode(const std::string& s, char delim)
	{
		std::vector<std::string> out;
		if (s.empty()) return out;
		size_t start = 0;
		while (true)
		{
			size_t p = s.find(delim, start);
			if (p == std::string::npos)
			{
				out.push_back(s.substr(start));
				break;
			}
			out.push_back(s.substr(start, p - start));
			start = p + 1;
		}
		return out;
	}

	int toInt(const std::vector<std::string>& f, size_t i)
	{
		return i < f.size() ? std::atoi(f[i].c_str()) : 0;
	}

	int64_t toInt64(const std::vector<std::string>& f, size_t i)
	{
		return i < f.size() ? std::atoll(f[i].c_str()) : 0;
	}

	// GD: a response starting with "-1" (exactly 2 chars) or a body without a '#' is an error (FUN_140248160 et al).
	bool isErrorBody(const std::string& body)
	{
		return body.empty() || body == "-1" || body.find_first_of('#') == std::string::npos;
	}

	// base post "gameVersion=22&binaryVersion=51&udid=..&uuid=..&dvs=3" + "%c%s%s%c%c%s" secret ("Wmfd2893gb7")
	std::string basePost()
	{
		return GameToolbox::getBasePostString();
	}

	std::string secretField()
	{
		return std::string("&secret=") + GameToolbox::kGJSecret;
	}
}

GJThreadManager* GJThreadManager::shared()
{
	static GJThreadManager instance;
	return &instance;
}

// FUN_140247010: threadSend. Preconditions in order (GD `goto LAB_1402470ca` skips the middle three): threadID < 0 -> no; empty body ->
// needs threadID 0 and !isDM; if !(body && threadID != 0): (toAccountID < 1 && no targets) -> no; (!isDM && no subject) -> no.
bool GJThreadManager::sendThreadMessage(GJThreadDelegate* delegate, int threadID, int toAccountID, const std::string& subject,
	const std::string& body, uint64_t token, const std::string& targets, bool isDM, const std::string& description,
	const std::string& emote)
{
	if (threadID < 0) return false;
	if (body.empty())
	{
		if (threadID != 0) return false;
		if (isDM) return false;
	}
	if (body.empty() || threadID == 0)
	{
		if (toAccountID < 1 && targets.empty()) return false;
		if (!isDM && subject.empty()) return false;
	}
	if (_pending.count("threadSend")) return false;
	_pending["threadSend"] = true;
	_sendingNewThread = threadID == 0;
	_sendingIsDM = _sendingNewThread && isDM;

	std::string post = basePost() + "&threadID=" + std::to_string(threadID) + secretField();
	if (threadID == 0)
	{
		if (isDM) post += "&isDM=1";
		post += "&toAccountID=" + std::to_string(toAccountID) + "&subject=" + b64urlEncode(subject);
		// targets / description / emote: new threads only (inside GD's threadID == 0 block)
		if (!targets.empty()) post += "&targets=" + b64urlEncode(targets);
		if (!description.empty()) post += "&description=" + b64urlEncode(description);
		if (!emote.empty()) post += "&emote=" + b64urlEncode(emote);
	}
	if (token != 0) post += "&token=" + std::to_string(token);
	post += "&body=" + b64urlEncode(body);

	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "sendGJThreadMessage.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, threadID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase("threadSend");
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			// FUN_140247890: "<code>:<id>:..." ; code 0 = success (ThreadsChangedNotification)
			auto f = explode(body, ':');
			int code = toInt(f, 0);
			std::string error;
			if (body == "-1" || body.empty()) error = "-1";
			if (error.empty() && code == 0)
			{
				postNotification("ThreadsChangedNotification");
			}
			if (delegate) delegate->threadSendFinished(threadID, error);
		});
	return true;
}

// ---- Pure response parsers (public static: the request lambdas call these; the smoke test feeds canned bodies) ----

// Message record (FUN_140249210): f0 atoll messageID, f1 intValue senderID, f2 base64URL text, f3 atoll date,
// f4 intValue isDeleted (!= 0); records with <= 3 fields are skipped. Input = one '#' section (records split by '|').
std::vector<GJThreadMessage> GJThreadManager::parseMessageSection(const std::string& section)
{
	std::vector<GJThreadMessage> messages;
	for (auto& rec : explode(section, '|'))
	{
		auto f = explode(rec, ':');
		if (f.size() <= 3) continue;
		GJThreadMessage m;
		m.messageID = (uint64_t)toInt64(f, 0);
		m.senderID = toInt(f, 1);
		m.text = b64urlDecode(f[2]);
		m.date = (uint64_t)toInt64(f, 3);
		m.isDeleted = f.size() > 4 && toInt(f, 4) != 0;
		messages.push_back(std::move(m));
	}
	return messages;
}

// getGJThreads (FUN_140248160, dispatch 0x5c). Response "<records>#<h0>#<h1>#<h2>#<h3>#<h4>": records '|' fields ':'.
// Header: h3 = page count, h4 = total. A record needs > 6 fields. Returns false on the error body (no '#', or "-1").
bool GJThreadManager::parseThreadList(const std::string& body, std::vector<GJMessageThread>& out, int& pages, int& total)
{
	out.clear();
	if (isErrorBody(body)) return false;
	size_t hash = body.find('#');
	auto records = explode(body.substr(0, hash), '|');
	auto header = explode(body.substr(hash + 1), '#');
	pages = toInt(header, 3);
	total = toInt(header, 4);
	for (auto& rec : records)
	{
		auto f = explode(rec, ':');
		if (f.size() <= 6) continue;
		GJMessageThread t;
		t.threadID = toInt(f, 0);
		t.ownerID = toInt(f, 1);
		t.name = b64urlDecode(f[2]);
		t.title = b64urlDecode(f[3]);
		t.unreadCount = toInt(f, 4);   // +0x80
		t.count84 = toInt(f, 5);       // +0x84
		t.lastSenderName = f[6];
		// FUN_140248160 reads 7 (+0xc8) and 8 (+0xd0) only when the record has more than 9 fields
		if (f.size() > 9)
		{
			t.memberCount = toInt(f, 7);
			t.description = b64urlDecode(f[8]);
		}
		t.lastMessageTime = toInt(f, 9);
		t.isMuted = toInt(f, 10) != 0;
		t.status = toInt(f, 11);
		if (f.size() > 21) t.groupDescription = b64urlDecode(f[21]);
		if (f.size() > 22) t.groupEmote = f[22];
		if (f.size() > 23) t.extra150 = std::atoll(f[23].c_str());   // +0x150
		if (f.size() > 24) t.extra158 = toInt(f, 24);               // +0x158
		t.isDM = toInt(f, 12) != 0;
		t.isPending = toInt(f, 13) != 0;
		// FUN_140248160: field 25 = request state (+0x144) and pending = (state == 2); without it pending -> 2
		if (f.size() >= 26) { t.requestState = toInt(f, 25); t.isPending = t.requestState == 2; }
		else if (t.isPending) t.requestState = 2;
		t.isPinned = toInt(f, 14) != 0;
		if (f.size() > 0x14)
		{
			t.hasExtra = true;
			for (int i = 0; i < 6; ++i) t.extra[i] = toInt(f, 15 + i);
		}
		out.push_back(std::move(t));
	}
	return true;
}

// getThreadInvites (FUN_14024c250, dispatch 0x62). Records '|', fields ':', a record needs > 5 fields; struct offsets run
// +0x38 (threadID) .. +0x180 (extra ints 11..16, hasExtra when > 16 fields); memberCount +0xc8, groupEmote +0x120, extra160 +0x160.
std::vector<GJMessageThread> GJThreadManager::parseInvites(const std::string& body)
{
	std::vector<GJMessageThread> invites;
	if (body.empty()) return invites;
	for (auto& rec : explode(body, '|'))
	{
		auto f = explode(rec, ':');
		if (f.size() <= 5) continue;
		GJMessageThread t;
		t.threadID = toInt(f, 0);
		t.ownerID = toInt(f, 1);
		t.name = b64urlDecode(f[2]);
		t.title = b64urlDecode(f[3]);
		t.memberCount = toInt(f, 4);   // +0xc8
		t.lastSenderName = f[5];
		if (f.size() > 6) t.description = f[6];
		if (f.size() > 7) t.invitedName = b64urlDecode(f[7]);
		if (f.size() > 8) t.groupDescription = b64urlDecode(f[8]);
		t.isDM = f.size() > 9 && toInt(f, 9) != 0;
		t.inviteFlagB = f.size() > 10 && toInt(f, 10) != 0;
		if (f.size() > 16)
		{
			t.hasExtra = true;
			for (int i = 0; i < 6; ++i) t.extra[i] = toInt(f, 11 + i);
		}
		if (f.size() > 17) t.groupEmote = f[17];
		if (f.size() > 18) t.extra160 = toInt64(f, 18);
		invites.push_back(std::move(t));
	}
	return invites;
}

void GJThreadManager::storeThreadUsers(int threadID, const std::string& body)
{
	// split "A#B#C" at the first two '#'
	std::string a = body, b, c;
	const size_t h1 = body.find('#');
	if (h1 != std::string::npos)
	{
		a = body.substr(0, h1);
		const std::string rest = body.substr(h1 + 1);
		const size_t h2 = rest.find('#');
		b = h2 == std::string::npos ? rest : rest.substr(0, h2);
		if (h2 != std::string::npos) c = rest.substr(h2 + 1);
	}
	auto glm = GameLevelManager::getInstance();

	std::vector<GJUserScore> members;
	if (!a.empty())
		for (auto& rec : explode(a, '|'))
		{
			if (rec.empty()) continue;
			if (GJUserScore* u = GJUserScore::createWithResponse(rec))
			{
				if (u->_accountID > 0)
				{
					glm->storeUserName(u->_userID, u->_accountID, u->_userName);
					members.push_back(*u);
				}
				delete u;
			}
		}
	_threadMembers[threadID] = std::move(members);

	std::vector<GJUserScore> compact;
	if (!b.empty())
		for (auto& rec : explode(b, '|'))
		{
			auto f = explode(rec, ':');
			if (f.size() < 9) continue;
			GJUserScore u;
			u._accountID = toInt(f, 0);
			u._userID = toInt(f, 1);
			u._userName = b64urlDecode(f[2]);
			if (u._accountID > 0) glm->storeUserName(u._userID, u._accountID, u._userName);
			u._iconID = toInt(f, 3);
			u._playerColor = toInt(f, 4);
			u._playerColor2 = toInt(f, 5);
			u._playerColor3 = toInt(f, 6);
			u._iconType = toInt(f, 7);
			u._special = toInt(f, 8);
			compact.push_back(std::move(u));
		}
	_threadCompact[threadID] = std::move(compact);

	std::vector<GJUserScore> extra;
	if (!c.empty())
		for (auto& rec : explode(c, '|'))
		{
			auto f = explode(rec, ':');
			if (f.size() < 4) continue;
			GJUserScore u;
			u._accountID = toInt(f, 0);
			u._userID = toInt(f, 1);
			u._userName = b64urlDecode(f[2]);
			u._ranking = toInt(f, 3);   // +0x19c
			if (f.size() > 16)
			{
				u._iconID = toInt(f, 4);
				u._playerColor = toInt(f, 5);
				u._playerColor2 = toInt(f, 6);
				u._playerColor3 = toInt(f, 7);
				u._iconType = toInt(f, 8);
				u._special = toInt(f, 9);
				u._stars = toInt(f, 10);
				u._moons = toInt(f, 11);
				u._demons = toInt(f, 12);
				u._secretCoins = toInt(f, 13);
				u._usercoins = toInt(f, 14);
				u._diamonds = toInt(f, 15);
			}
			extra.push_back(std::move(u));
		}
	_threadExtra[threadID] = std::move(extra);
}

const std::vector<GJUserScore>* GJThreadManager::threadMembers(int threadID) const
{
	auto it = _threadMembers.find(threadID);
	return it == _threadMembers.end() ? nullptr : &it->second;
}

const std::vector<GJUserScore>* GJThreadManager::threadCompactUsers(int threadID) const
{
	auto it = _threadCompact.find(threadID);
	return it == _threadCompact.end() ? nullptr : &it->second;
}

const std::vector<GJUserScore>* GJThreadManager::threadExtraUsers(int threadID) const
{
	auto it = _threadExtra.find(threadID);
	return it == _threadExtra.end() ? nullptr : &it->second;
}

// getThreadMembers (FUN_14024ff90 -> FUN_14024ae00): '|' records of GJUserScore key:value pairs; users with accountID > 0
// are stored (storeUserName). Returns the accountIDs in order (GD keeps the GJUserScore objects in a per-thread cache).
std::vector<int> GJThreadManager::parseMembers(const std::string& body)
{
	std::vector<int> accounts;
	for (auto& rec : explode(body, '|'))
	{
		if (rec.empty()) continue;
		if (GJUserScore* u = GJUserScore::createWithResponse(rec))   // plain object, owned here
		{
			if (u->_accountID > 0)
			{
				GameLevelManager::getInstance()->storeUserName(u->_userID, u->_accountID, u->_userName);
				accounts.push_back(u->_accountID);
			}
			delete u;
		}
	}
	return accounts;
}

// FUN_140247c30: getThreads. Key "getThreads". Search only when non-empty (base64URL).
bool GJThreadManager::getThreads(GJThreadDelegate* delegate, int page, int filter, const std::string& search)
{
	if (_pending.count("getThreads")) return false;
	_pending["getThreads"] = true;
	std::string post = basePost() + "&page=" + std::to_string(page) + "&filter=" + std::to_string(filter) + "&removed=1" + secretField();
	if (!search.empty()) post += "&search=" + b64urlEncode(search);

	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "getGJThreads.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, page](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase("getThreads");
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			std::vector<GJMessageThread> threads;
			int pages = 0, total = 0;
			if (!parseThreadList(body, threads, pages, total))
			{
				if (delegate) delegate->threadsFinished(page, threads, 0, "-1");
				return;
			}
			_threadPages = pages;
			_threadTotal = total;
			if (delegate) delegate->threadsFinished(page, threads, _threadPages, std::string());
		});
	return true;
}

// FUN_140248d30: getThreadMessages. Preconditions: threadID > 0, beforeID/afterID/aroundID >= 0, mv >= -1 (mv < 0 = omitted).
// Key "threadMsgs_<threadID>_<beforeID>_<afterID>_<aroundID>_<mv>"; "&mv=%i" when mv >= 0, "&aroundID=%lli" when > 0.
bool GJThreadManager::getThreadMessages(GJThreadDelegate* delegate, int threadID, int64_t beforeID, int64_t afterID, int mv,
	int64_t aroundID)
{
	if (threadID <= 0 || beforeID < 0 || afterID < 0 || aroundID < 0) return false;
	std::string key = "threadMsgs_" + std::to_string(threadID) + "_" + std::to_string(beforeID) + "_" + std::to_string(afterID) +
		"_" + std::to_string(aroundID) + "_" + std::to_string(mv);
	if (_pending.count(key)) return false;
	_pending[key] = true;

	std::string post = basePost() + "&threadID=" + std::to_string(threadID) + "&beforeID=" + std::to_string(beforeID) +
		"&afterID=" + std::to_string(afterID) + secretField();
	if (mv >= 0) post += "&mv=" + std::to_string(mv);
	if (aroundID > 0)
		post += "&aroundID=" + std::to_string(aroundID);

	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "getGJThreadMessages.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, key, threadID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			// FUN_140249e00 (dispatch 0x5d). Success calls slot 0x10 (threadID only). Section 0 is parsed as messages
			// here (TODO(decomp): GD's success path does not visibly call the message-record parser; verify in the view).
			std::vector<GJThreadMessage> messages;
			if (body == "-1")
			{
				if (delegate) delegate->threadMessagesFinished(threadID, messages, false, "-1");
				return;
			}
			// FUN_140249e00: section 0 = the messages; sections 1..3 = the thread users, joined "s1#s2#s3" and stored by
			// FUN_14024ae00 when the body has more than 3 sections and s1 or s2 is not empty
			auto sections = explode(body, '#');
			if (!sections.empty()) messages = parseMessageSection(sections[0]);
			if (sections.size() > 3 && (!sections[1].empty() || !sections[2].empty()))
				storeThreadUsers(threadID, sections[1] + "#" + sections[2] + "#" + sections[3]);
			if (delegate) delegate->threadMessagesFinished(threadID, messages, false, std::string());
		});
	return true;
}

// searchThreadMessages: key "threadSearch_<threadID>_<beforeID>", body "&threadID=%i&beforeID=%lli&secret=%s&query=<b64url>".
// FUN_140249ac0 (dispatch 0x5e): "<messages>#<hasMore>", messages (FUN_140249210) REVERSED vs server order; hasMore = intValue(section 1) != 0.
bool GJThreadManager::searchThreadMessages(GJThreadDelegate* delegate, int threadID, int64_t beforeID, const std::string& query)
{
	std::string key = "threadSearch_" + std::to_string(threadID) + "_" + std::to_string(beforeID);
	if (_pending.count(key)) return false;
	_pending[key] = true;
	std::string post = basePost() + "&threadID=" + std::to_string(threadID) + "&beforeID=" + std::to_string(beforeID) +
		secretField() + "&query=" + b64urlEncode(query);

	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "searchGJThreadMessages.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, key, threadID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			std::vector<GJThreadMessage> messages;
			bool hasMore = false;
			if (body == "-1")
			{
				if (delegate) delegate->threadSearchFinished(threadID, messages, false, "-1");
				return;
			}
			auto sections = explode(body, '#');
			if (!sections.empty()) messages = parseMessageSection(sections[0]);
			if (sections.size() > 1) hasMore = toInt(sections, 1) != 0;
			std::reverse(messages.begin(), messages.end());
			if (delegate) delegate->threadSearchFinished(threadID, messages, hasMore, std::string());
		});
	return true;
}

// getThreadInvites: key "threadInvites", body = base + secret.
bool GJThreadManager::getThreadInvites(GJThreadDelegate* delegate)
{
	if (_pending.count("threadInvites")) return false;
	_pending["threadInvites"] = true;
	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "getGJThreadInvites.php"), basePost() + secretField(),
		ax::network::HttpRequest::Type::POST,
		[this, delegate](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase("threadInvites");
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			if (body == "-1")
			{
				if (delegate) delegate->threadInvitesFinished({}, "-1");
				return;
			}
			auto invites = parseInvites(body);
			if (delegate) delegate->threadInvitesFinished(invites, std::string());
		});
	return true;
}

// getThreadMembers: key "threadMembers_%i", body "&threadID=%i&secret=%s". Error body "-1" -> error slot (FUN_14024ff90).
bool GJThreadManager::getThreadMembers(GJThreadDelegate* delegate, int threadID)
{
	std::string key = "threadMembers_" + std::to_string(threadID);
	if (_pending.count(key)) return false;
	_pending[key] = true;
	std::string post = basePost() + "&threadID=" + std::to_string(threadID) + secretField();
	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "getGJThreadMembers.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, key, threadID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			if (body == "-1")
			{
				if (delegate) delegate->threadMembersFinished(threadID, {}, "-1");
				return;
			}
			storeThreadUsers(threadID, body);   // FUN_14024ae00
			auto accounts = parseMembers(body.substr(0, body.find('#')));
			if (delegate) delegate->threadMembersFinished(threadID, accounts, std::string());
		});
	return true;
}

// FUN_140250190: updateThread, key "threadUpd_%i_%i", body "&threadID=%i&mode=%i&secret=%s" + "&value=" (b64URL).
// Preconditions: threadID >= 0, mode > 0, and (threadID != 0 or mode == 3) or (mode == 1 and value non-empty).
bool GJThreadManager::updateThread(GJThreadDelegate* delegate, int threadID, int mode, const std::string& value)
{
	if (threadID < 0 || mode <= 0) return false;
	if (!(threadID != 0 || mode == 3) && !(mode == 1 && !value.empty())) return false;
	std::string key = "threadUpd_" + std::to_string(threadID) + "_" + std::to_string(mode);
	if (_pending.count(key)) return false;
	_pending[key] = true;

	std::string post = basePost() + "&threadID=" + std::to_string(threadID) + "&mode=" + std::to_string(mode) + secretField();
	if (!value.empty()) post += "&value=" + b64urlEncode(value);

	GameToolbox::executeHttpRequest(GameToolbox::webUrl(std::string(kBaseURL) + "updateGJThread.php"), post,
		ax::network::HttpRequest::Type::POST,
		[this, delegate, key, threadID, mode](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			_pending.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			// FUN_1402509c0: success posts ThreadsChangedNotification
			std::string error = (body == "-1" || body.empty()) ? std::string("-1") : std::string();
			if (error.empty()) postNotification("ThreadsChangedNotification");
			if (delegate) delegate->threadUpdateFinished(threadID, mode, error);
		});
	return true;
}

int GJThreadManager::addObserver(const std::string& name, Observer observer)
{
	int handle = _nextObserver++;
	_observers[handle] = {name, std::move(observer)};
	return handle;
}

void GJThreadManager::removeObserver(int handle)
{
	_observers.erase(handle);
}

void GJThreadManager::postNotification(const std::string& name)
{
	// copy first: an observer may add or remove observers while being notified
	auto copy = _observers;
	for (auto& [handle, entry] : copy)
		if (entry.first == name && _observers.count(handle) && entry.second)
			entry.second(name);
}
