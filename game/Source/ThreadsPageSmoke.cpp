// Smoke entry for MessageThreadsPage (thr_list): a canned getGJThreads body parsed by the real
// GJThreadManager::parseThreadList, shown without any network call.
#include "SmokeRegistry.h"
#include "GJThreadManager.h"
#include "MessageThreadsPage.h"
#include "external/base64.h"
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

	std::string joinFields(const std::vector<std::string>& f)
	{
		std::string out;
		for (size_t i = 0; i < f.size(); ++i)
		{
			if (i) out += ':';
			out += f[i];
		}
		return out;
	}
}

OD_SMOKE_UI(thr_list)
{
	// getGJThreads record (FUN_140248160): 0 id, 1 partner accountID, 2 name b64, 3 group title b64, 4 unread (+0x80), 5 int (+0x84), 7 members (+0xc8),
	// 10 muted, 12 isDM, 13 pending, 14 pinned, 15..20 partner icon, 21 group desc b64, 22 emote, 25 request state (2 pending, 8 removed)
	std::string body =
		joinFields({"501", "1234", b64u("Sakura"), "", "3", "0", "5 minutes", "2", "", "1760000000", "0", "0", "1", "0", "1",
			"12", "9", "3", "12", "0", "2", "", "", "0", "0", "0"}) + "|" +
		joinFields({"502", "0", "", b64u("Level Makers"), "0", "0", "2 hours", "7", "", "1759999000", "1", "0", "0", "0", "0",
			"0", "0", "0", "0", "0", "0", b64u("Weekly collab chat. Be nice!"), "hyped", "0", "0", "0"}) + "|" +
		joinFields({"503", "9", b64u("bob"), "", "1", "0", "1 day", "2", "", "1759000000", "0", "0", "1", "1", "0",
			"4", "14", "11", "0", "0", "0", "", "", "0", "0", "2"}) + "|" +
		joinFields({"504", "0", "", b64u("mods"), "12", "0", "3 days", "4", "", "1758000000", "0", "0", "0", "0", "0",
			"0", "0", "0", "0", "0", "0", "", "", "0", "0", "8"}) +
		"#0#0#0#1#4";

	std::vector<GJMessageThread> threads;
	int pages = 0, total = 0;
	GJThreadManager::parseThreadList(body, threads, pages, total);

	auto page = MessageThreadsPage::create();
	if (page)
	{
		page->ignoreNetwork = true;
		page->showThreads(threads, pages);
		page->show();
	}
}
