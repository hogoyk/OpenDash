#include "network.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "../ODEnv.h"
#include <cctype>
#include "axmol/network/HttpResponse.h"
#include "axmol/network/HttpClient.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "GameManager.h"
#include "MenuLayer.h"
#include <random>
#include "axmol/base/Utils.h"
#include <fmt/format.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// GameToolbox::getResponse (2.2091 0x6cb00) gives "-1" for no response, a failed request, an empty body and a body of
// "-1"; here that is nullopt. A body "-<digit>..." (the server's error codes) also counts as failed: callers rely on it.
std::optional<std::string> GameToolbox::getResponse(ax::network::HttpResponse* response)
{
	if (!response) return std::nullopt;

	auto* data = response->getResponseData();
	const std::string body(data->begin(), data->end());
	const int status = response->getResponseCode();
	netLog(fmt::format("RESP {} {} {}", response->getHttpRequest() ? response->getHttpRequest()->getUrl() : "", status, body.substr(0, 600)));

	const bool serverError = body.size() > 1 && body[0] == '-' && std::isdigit((unsigned char)body[1]);
	if (status != 200 || body.empty() || serverError) return std::nullopt;
	return body;
}



std::string GameToolbox::getBasePostString()
{
	auto gm = GameManager::getInstance();
	std::string udid = gm->get<std::string>("udid");
	if (udid.empty())
	{
		// GD PC: "S" + a random number (GameManager::getDeviceID / m_playerUDID)
		std::random_device rd;
		udid = fmt::format("S{}", std::uniform_int_distribution<long long>(1000000000LL, 9999999999LL)(rd));
		gm->set<std::string>("udid", udid);
		gm->save();
	}
	std::string out = fmt::format("gameVersion=22&binaryVersion=51&udid={}&uuid={}&dvs=3", udid, accountUserID());
	if (accountID() > 0)
		out += fmt::format("&accountID={}&gjp2={}", accountID(), accountGJP2());
	return out;
}

int GameToolbox::accountID() { return kAccountsEnabled ? GameManager::getInstance()->get<int>("acc_id") : 0; }
int GameToolbox::accountUserID() { return kAccountsEnabled ? GameManager::getInstance()->get<int>("acc_user") : 0; }
std::string GameToolbox::accountName() { return kAccountsEnabled ? GameManager::getInstance()->get<std::string>("acc_name") : std::string(); }
std::string GameToolbox::accountGJP2() { return kAccountsEnabled ? GameManager::getInstance()->get<std::string>("acc_gjp2") : std::string(); }

void GameToolbox::setAccount(int accountID, int userID, const std::string& name, const std::string& gjp2)
{
	if (!kAccountsEnabled) return;
	auto gm = GameManager::getInstance();
	gm->set<int>("acc_id", accountID);
	gm->set<int>("acc_user", userID);
	gm->set<std::string>("acc_name", name);
	gm->set<std::string>("acc_gjp2", gjp2);
	gm->save();
	// GJAccountManager::linkToAccount / unlink: refresh the live main menu's profile button
	if (MenuLayer::s_current)
		MenuLayer::s_current->updateUserProfileButton();
}

std::string GameToolbox::makeGJP2(const std::string& password)
{
	return ax::utils::computeDigest(password + "mI29fmAnxgTs", "sha1", ax::utils::DigestPresent::Hex);
}

void GameToolbox::netLog(const std::string& line)
{
	static const char* path = odGetenv("OPENDASH_NETLOG");
	if (!path)
		return;
	if (FILE* f = std::fopen(path, "ab"))
	{
		std::fwrite(line.data(), 1, line.size(), f);
		std::fputc('\n', f);
		std::fclose(f);
	}
}

void GameToolbox::webPrefetch(const std::string& path)
{
#ifdef __EMSCRIPTEN__
	EM_ASM({ if (Module.odPrefetch) Module.odPrefetch(UTF8ToString($0)); }, path.c_str());
#endif
}

void GameToolbox::webPrefetchLevel()
{
#ifdef __EMSCRIPTEN__
	EM_ASM({ if (Module.odPrefetchLevel) Module.odPrefetchLevel(); });
#endif
}

std::string GameToolbox::webUrl(const std::string& url)
{
#ifdef __EMSCRIPTEN__
	for (const char* scheme : {"https://", "http://"})
		if (url.rfind(scheme, 0) == 0) return "/odproxy/" + url.substr(std::strlen(scheme));
#endif
	return url;
}

// a request with its url and callback set; the caller owns the one reference
static ax::network::HttpRequest* makeRequest(const std::string& url, const ax::network::ccHttpRequestCallback& callback)
{
	auto* request = new ax::network::HttpRequest();
	request->setUrl(url);
	request->setCompleteCallback(callback);
	return request;
}

void GameToolbox::executeHttpRequest(const std::string& url, const std::string& postData, ax::network::HttpRequest::Type type, const ax::network::ccHttpRequestCallback& callback)
{
	// (debug log, OPENDASH_NETLOG only) never write the account credential (gjp2) out in full
	std::string logged = postData;
	for (const char* key : {"gjp2=", "gjp=", "password="})
		for (size_t at = logged.find(key); at != std::string::npos; at = logged.find(key, at + 1))
		{
			const size_t v = at + std::strlen(key), end = logged.find('&', v);
			logged.replace(v, (end == std::string::npos ? logged.size() : end) - v, "<hidden>");
		}
	// Test guard: OPENDASH_NET_READONLY=1 lets only endpoints that change nothing on the server
	// through; everything else is logged with its body and answered with a failed response.
	static const bool readOnly = [] { const char* e = odGetenv("OPENDASH_NET_READONLY"); return e && *e && *e != '0'; }();
	if (readOnly)
	{
		static const char* allowed[] = {"getGJUserInfo20.php", "getGJAccountComments20.php", "getGJComments21.php",
			"getGJCommentHistory.php", "getGJUsers20.php", "getGJLevels21.php", "getGJScores20.php", "getGJUserList20.php",
			"getGJMessages20.php", "getGJFriendRequests20.php", "getGJThreads.php", "getGJThreadMessages.php",
			"getGJThreadMembers.php", "getGJThreadInvites.php", "searchGJThreadMessages.php", "getGJFollowing.php",
			"getGJLevelLists.php", "getGJSongInfo.php", "getCustomContentURL.php", "getGJMapPacks21.php",
			"getGJGauntlets21.php", "getGJDailyLevel.php", "getGJChallenges.php", "getGJLevelScores211.php",
			"getGJLevelScoresPlat.php", "getGJTopArtists.php", "getGJContentStatus.php", "downloadGJLevel22.php",
			"getAccountURL.php", "getGJSongUsage.php", "getGJAudioFilesize.php", "getGJEditorSounds.php"};
		std::string_view path = std::string_view(url).substr(url.rfind('/') + 1);
		path = path.substr(0, path.find('?'));   // (custom content server files carry a token query)
		bool ok = path == "news_version.txt" || path == "news.dat" || path == "musiclibrary_version_02.txt" || path == "musiclibrary_02.dat" ||
				  path == "sfxlibrary_version.txt" || path == "sfxlibrary.dat";
		for (const char* a : allowed) ok |= path == a;
		if (!ok)
		{
			netLog(fmt::format("BLOCKED (OPENDASH_NET_READONLY) {} {}", url, logged));
			ax::network::HttpRequest* request = makeRequest(url, callback);
			// answered on the next frame (like a real response, never inside the caller)
			ax::Director::getInstance()->getScheduler()->schedule([request](float) {
				ax::network::HttpResponse response(request);
				if (auto& cb = request->getCompleteCallback()) cb(nullptr, &response);
				request->release();
			}, request, 0.f, 0, 0.f, false, "od_net_readonly");
			return;
		}
	}
	netLog(fmt::format("REQ {} {}", url, logged));
	ax::network::HttpRequest* request = makeRequest(webUrl(url), callback);
	request->setRequestType(type);
#ifndef __EMSCRIPTEN__
	const std::vector<std::string> headers{"User-Agent: "};   // (a browser forbids it: the web proxy sends it)
#else
	const std::vector<std::string> headers{"Content-Type: application/x-www-form-urlencoded"};
#endif
	request->setHeaders(headers);
	request->setRequestData(postData.data(), postData.size());
	ax::network::HttpClient::getInstance()->send(request);
	request->release();   // the client keeps its own reference
}


