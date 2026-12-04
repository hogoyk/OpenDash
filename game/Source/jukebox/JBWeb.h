#pragma once

// Jukebox's web requests over axmol's HttpClient / Downloader, or on the web the browser's fetch() (every Jukebox host sends
// ACAO *; conditional headers are left to the browser cache, they are not CORS-safelisted). Callbacks run on the main thread.

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace jukebox::web
{

struct Response
{
	int code = 0;                                // HTTP status; < 0 = no response (network / internal error)
	std::vector<uint8_t> data;
	std::map<std::string, std::string> headers;  // lower-case names
	std::string errorMessage;

	bool ok() const { return code >= 200 && code < 300; }
	bool badServer() const { return code >= 500 && code < 600; }
	std::string string() const { return std::string(data.begin(), data.end()); }
	const std::string* header(const std::string& lowerName) const
	{
		auto it = headers.find(lowerName);
		return it == headers.end() ? nullptr : &it->second;
	}
};

struct Request
{
	std::string url;
	std::vector<std::pair<std::string, std::string>> headers;
	int timeoutSeconds = 0;
	std::function<void(float)> onProgress;   // 0..100 (WebProgress::downloadProgress)
};

void get(Request request, std::function<void(Response)> done);

// utils/web.cpp getErrorFromResponse
std::string getErrorFromResponse(const Response& res);

}  // namespace jukebox::web
