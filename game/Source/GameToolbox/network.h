#pragma once
#include "axmol/network/HttpRequest.h"
#include <optional>
#include <string>


namespace GameToolbox
{
	std::optional<std::string> getResponse(ax::network::HttpResponse* response);
	// GameLevelManager::getBasePostString: "gameVersion=22&binaryVersion=51&udid=%s&uuid=%i&dvs=3" (2.209 / 2.2091: 0x16, 0x33)
	// (+ "&accountID=%i&gjp2=%s" when logged in, not ported). The udid is generated once and saved.
	std::string getBasePostString();

	// GJAccountManager: the logged-in GD account (0 / "" when logged out), kept in the GameManager save. gjp2 = sha1(password +
	// "mI29fmAnxgTs") (getGJP2). Accounts are off in the web build: always logged out, setAccount stores nothing.
#ifdef __EMSCRIPTEN__
	constexpr bool kAccountsEnabled = false;
#else
	constexpr bool kAccountsEnabled = true;
#endif
	int accountID();
	int accountUserID();
	std::string accountName();
	std::string accountGJP2();
	void setAccount(int accountID, int userID, const std::string& name, const std::string& gjp2);
	std::string makeGJP2(const std::string& password);
	// "Wmfd2893gb7" (built piecewise in GD: "%c%s%s%c%c%s")
	constexpr const char* kGJSecret = "Wmfd2893gb7";
	// Debug probe: OPENDASH_NETLOG=<file> appends every request/response (truncated) to that file.
	void netLog(const std::string& line);
	void executeHttpRequest(const std::string& url, const std::string& postData, ax::network::HttpRequest::Type type, const ax::network::ccHttpRequestCallback& callback);
	// web build: GD's servers have no CORS headers, so "https://host/path" goes through the page's server as "/odproxy/host/path"
	// (tools/serve_web.py, allow-listed hosts). Elsewhere the URL is returned unchanged.
	std::string webUrl(const std::string& url);
	// web build: files are fetched when first read (asset store in shell_opendash.html); this starts fetching one in the background.
	// Unknown paths are ignored. Main thread. Elsewhere it does nothing.
	void webPrefetch(const std::string& path);
	// web: fetch (or read back from the browser's kept copies) the small files playing reads mid-attempt
	// (shell_opendash.html Module.odPrefetchLevel); elsewhere nothing
	void webPrefetchLevel();
};

