// Smoke test for the GD 2.209 thread response parsers (GJThreadManager::parse*): canned server bodies are parsed and
// every field written to OPENDASH_THR_OUT ("key=value" lines). Entry: thr_parse:0 with OPENDASH_THR_OUT=out.txt
#include "SmokeRegistry.h"
#include "ODEnv.h"
#include "GJThreadManager.h"
#include "external/base64.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
	// base64URL as the client sends it (ZipUtils::base64URLEncode: '+' -> '-', '/' -> '_', '=' padding kept).
	std::string b64u(const std::string& s)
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

	std::string join(const std::vector<std::string>& f)
	{
		std::string out;
		for (size_t i = 0; i < f.size(); ++i)
		{
			if (i) out += ':';
			out += f[i];
		}
		return out;
	}

	FILE* openOut()
	{
		const char* path = odGetenv("OPENDASH_THR_OUT");
		if (!path || !*path) return nullptr;
		return std::fopen(path, "w");
	}

	void line(FILE* out, const std::string& k, const std::string& v)
	{
		if (out) std::fprintf(out, "%s=%s\n", k.c_str(), v.c_str());
	}
}

OD_SMOKE_UI(thr_parse)
{
	FILE* out = openOut();
	if (!out) return;

	// getGJThreadMessages / search section 0: "<id>:<sender>:<b64 text>:<date>:<isDeleted>" records split by '|'.
	std::string messages = join({"1001", "17", b64u("hey, are you on?"), "1760000000", "0"}) + "|" +
		join({"1002", "42", b64u("Group chat created by Sakura"), "1760000100", "1"}) + "|" +
		join({"1003", "88", b64u("yes!"), "1760000200", "0"});
	auto msgs = GJThreadManager::parseMessageSection(messages);
	line(out, "messages.count", std::to_string(msgs.size()));
	for (size_t i = 0; i < msgs.size(); ++i)
	{
		std::string p = "messages[" + std::to_string(i) + "].";
		line(out, p + "messageID", std::to_string(msgs[i].messageID));
		line(out, p + "senderID", std::to_string(msgs[i].senderID));
		line(out, p + "text", msgs[i].text);
		line(out, p + "date", std::to_string(msgs[i].date));
		line(out, p + "isDeleted", msgs[i].isDeleted ? "1" : "0");
	}

	// Search response "<messages>#<hasMore>": result is REVERSED relative to the server order, hasMore = section 1.
	std::string searchBody = messages + "#1";
	auto sections = std::vector<std::string>();
	{
		size_t start = 0;
		while (true)
		{
			size_t p = searchBody.find('#', start);
			if (p == std::string::npos) { sections.push_back(searchBody.substr(start)); break; }
			sections.push_back(searchBody.substr(start, p - start));
			start = p + 1;
		}
	}
	auto searchMsgs = GJThreadManager::parseMessageSection(sections[0]);
	std::reverse(searchMsgs.begin(), searchMsgs.end());
	line(out, "search.hasMore", sections.size() > 1 && std::atoi(sections[1].c_str()) != 0 ? "1" : "0");
	line(out, "search.first.messageID", searchMsgs.empty() ? "none" : std::to_string(searchMsgs.front().messageID));

	// getGJThreads: records '|' fields ':' (23 fields), header "#0#0#0#<pages>#<total>".
	auto threadRec = [](const std::vector<std::string>& head, const std::string& icon, const std::string& iconName) {
		std::vector<std::string> f = head;   // the 21 fields 0..20 (extras 15..20 included)
		f.push_back(icon);
		f.push_back(iconName);
		return join(f);
	};
	std::string threads =
		threadRec({"501", "17", "", b64u("see you tonight"), "2", "1", "sakura", "88", "", "1760000000", "0", "0", "1", "0", "0", "0", "0", "0", "0", "0", "0"}, "", "") + "|" +
		threadRec({"502", "42", b64u("Level Makers"), b64u("Sakura: new level up?"), "7", "0", "sakura", "88", b64u("testing"), "1759999000", "1", "0", "0", "0", "1", "3", "1", "0", "0", "0", "0"},
			b64u("icon-cube"), "GJ_square01.png") + "|" +
		threadRec({"503", "9", b64u("mods"), b64u("hi"), "3", "4", "bob", "3", "", "1759000000", "0", "1", "0", "0", "0", "0", "0", "0", "0", "0", "0"}, "", "") +
		"#0#0#0#2#7";
	std::vector<GJMessageThread> threadList;
	int pages = 0, total = 0;
	bool ok = GJThreadManager::parseThreadList(threads, threadList, pages, total);
	line(out, "threads.ok", ok ? "1" : "0");
	line(out, "threads.pages", std::to_string(pages));
	line(out, "threads.total", std::to_string(total));
	line(out, "threads.count", std::to_string(threadList.size()));
	for (size_t i = 0; i < threadList.size(); ++i)
	{
		const auto& t = threadList[i];
		std::string p = "threads[" + std::to_string(i) + "].";
		line(out, p + "threadID", std::to_string(t.threadID));
		line(out, p + "ownerID", std::to_string(t.ownerID));
		line(out, p + "name", t.name);
		line(out, p + "title", t.title);
		line(out, p + "memberCount", std::to_string(t.memberCount));
		line(out, p + "unreadCount", std::to_string(t.unreadCount));
		line(out, p + "lastSenderName", t.lastSenderName);
		line(out, p + "count84", std::to_string(t.count84));
		line(out, p + "description", t.description);
		line(out, p + "lastMessageTime", std::to_string(t.lastMessageTime));
		line(out, p + "isMuted", t.isMuted ? "1" : "0");
		line(out, p + "status", std::to_string(t.status));
		line(out, p + "isDM", t.isDM ? "1" : "0");
		line(out, p + "isPending", t.isPending ? "1" : "0");
		line(out, p + "isPinned", t.isPinned ? "1" : "0");
		line(out, p + "hasExtra", t.hasExtra ? "1" : "0");
		line(out, p + "groupDescription", t.groupDescription);
		line(out, p + "groupEmote", t.groupEmote);
	}

	// getGJThreadInvites: records of 18 fields (iconName at 17); invite 2 is short (6 fields) and is still listed.
	std::string invites =
		join({"701", "5", b64u("Board of Mods"), b64u("welcome"), "8", "ryan", "invite text", b64u("Ryan"), b64u("icon-star"), "0", "1", "0", "0", "0", "0", "0", "0", "GJ_star01.png"}) + "|" +
		join({"702", "6", b64u("Quiet Room"), "", "0", ""});
	auto inv = GJThreadManager::parseInvites(invites);
	line(out, "invites.count", std::to_string(inv.size()));
	for (size_t i = 0; i < inv.size(); ++i)
	{
		const auto& t = inv[i];
		std::string p = "invites[" + std::to_string(i) + "].";
		line(out, p + "threadID", std::to_string(t.threadID));
		line(out, p + "ownerID", std::to_string(t.ownerID));
		line(out, p + "name", t.name);
		line(out, p + "title", t.title);
		line(out, p + "count84", std::to_string(t.count84));
		line(out, p + "lastSenderName", t.lastSenderName);
		line(out, p + "description", t.description);
		line(out, p + "invitedName", t.invitedName);
		line(out, p + "groupDescription", t.groupDescription);
		line(out, p + "isDM", t.isDM ? "1" : "0");
		line(out, p + "inviteFlagB", t.inviteFlagB ? "1" : "0");
		line(out, p + "hasExtra", t.hasExtra ? "1" : "0");
		line(out, p + "groupEmote", t.groupEmote);
		line(out, p + "extra160", std::to_string(t.extra160));
	}

	// getGJThreadMembers: '|' records of GJUserScore key:value pairs (1 name, 2 userID, 16 accountID).
	std::string members = join({"1", "sakura", "2", "9001", "16", "88"}) + "|" + join({"1", "bob", "2", "9002", "16", "3"}) + "|" +
		join({"1", "ghost", "2", "0", "16", "0"});
	auto accounts = GJThreadManager::parseMembers(members);
	line(out, "members.count", std::to_string(accounts.size()));
	for (size_t i = 0; i < accounts.size(); ++i) line(out, "members[" + std::to_string(i) + "]", std::to_string(accounts[i]));

	std::fclose(out);
}
