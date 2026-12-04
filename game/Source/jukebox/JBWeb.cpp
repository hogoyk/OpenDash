#include "jukebox/JBWeb.h"

#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <memory>
#include <unordered_map>

#include "axmol/base/Director.h"
#include "jukebox/JBSettings.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include "axmol/network/Downloader.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpRequest.h"
#include "axmol/network/HttpResponse.h"
#endif

namespace jukebox::web
{

std::string getErrorFromResponse(const Response& res)
{
	if (res.ok())
		return "";
	// Code < 0 => cURL / internal error - very bad!
	if (res.code < 0)
	{
		if (!res.errorMessage.empty())
			return res.errorMessage;
		const std::string body = res.string();
		return !body.empty() ? body : fmt::format("Failed to send request: internal code {}", res.code);
	}
	if (res.code == 502 || res.code == 503 || res.code == 530)
		return "Web request failed. Service is currently unavailable or under maintenance. Please try again later.";
	if (res.badServer())
		return fmt::format("Web request failed because of a server error, status code {}", res.code);
	return fmt::format("Web request failed with status code {}", res.code);
}

#ifdef __EMSCRIPTEN__

namespace
{
struct Pending
{
	std::function<void(float)> onProgress;
	std::function<void(Response)> done;
};
std::unordered_map<int, Pending>& pending()
{
	static std::unordered_map<int, Pending> m;
	return m;
}
}  // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE void jb_fetch_progress(int id, float percent)
{
	auto it = pending().find(id);
	if (it != pending().end() && it->second.onProgress)
		it->second.onProgress(percent);
}

// headers: "name\nvalue\n..." (the ones the browser exposes), data owned by the caller of malloc - freed here
EMSCRIPTEN_KEEPALIVE void jb_fetch_done(int id, int status, uint8_t* data, int size, const char* headers, const char* error)
{
	Response r;
	r.code = status;
	if (data && size > 0)
		r.data.assign(data, data + size);
	if (data)
		free(data);
	if (headers)
	{
		std::string h(headers);
		size_t p = 0;
		while (p < h.size())
		{
			const size_t a = h.find('\n', p);
			if (a == std::string::npos) break;
			const size_t b = h.find('\n', a + 1);
			std::string name = h.substr(p, a - p);
			std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			r.headers[name] = h.substr(a + 1, (b == std::string::npos ? h.size() : b) - a - 1);
			if (b == std::string::npos) break;
			p = b + 1;
		}
	}
	if (error)
		r.errorMessage = error;
	auto it = pending().find(id);
	if (it == pending().end())
		return;
	auto done = std::move(it->second.done);
	pending().erase(it);
	if (done)
		done(std::move(r));
}
}

// fetch() straight to the host (CORS); the body is read as a stream so the progress callback sees it arrive
EM_JS(void, jb_fetch_js, (int id, const char* urlPtr, int timeoutMs, int wantProgress), {
	var url = UTF8ToString(urlPtr);
	var ctrl = typeof AbortController !== 'undefined' ? new AbortController() : null;
	var timer = 0;
	if (ctrl && timeoutMs > 0) timer = setTimeout(function() { ctrl.abort(); }, timeoutMs);
	var finish = function(status, bytes, headers, error) {
		if (timer) clearTimeout(timer);
		var ptr = 0, len = 0;
		if (bytes && bytes.length) { len = bytes.length; ptr = _malloc(len); HEAPU8.set(bytes, ptr); }
		var str = function(v) { var n = lengthBytesUTF8(v); var p = _malloc(n + 1); stringToUTF8(v, p, n + 1); return p; };
		var hp = headers ? str(headers) : 0;
		var ep = error ? str(error) : 0;
		Module._jb_fetch_done(id, status, ptr, len, hp, ep);
		if (hp) _free(hp);
		if (ep) _free(ep);
	};
	fetch(url, { signal: ctrl ? ctrl.signal : undefined, cache: 'no-cache', credentials: 'omit' }).then(function(r) {
		var total = parseInt(r.headers.get('content-length') || '0', 10) || 0;
		var hdr = '';
		var nl = String.fromCharCode(10);
		r.headers.forEach(function(v, k) { hdr += k + nl + v + nl; });
		if (!r.body || !r.body.getReader) {
			return r.arrayBuffer().then(function(b) { finish(r.status, new Uint8Array(b), hdr, null); });
		}
		var reader = r.body.getReader();
		var chunks = [], got = 0;
		var pump = function() {
			return reader.read().then(function(res) {
				if (res.done) {
					var all = new Uint8Array(got), off = 0;
					for (var i = 0; i < chunks.length; i++) { all.set(chunks[i], off); off += chunks[i].length; }
					finish(r.status, all, hdr, null);
					return;
				}
				chunks.push(res.value);
				got += res.value.length;
				if (wantProgress) Module._jb_fetch_progress(id, total > 0 ? Math.min(100, got / total * 100) : 0);
				return pump();
			});
		};
		return pump();
	}).catch(function(e) {
		var msg = (e && e.name === 'AbortError') ? 'Request timed out' : ('Failed to send request: ' + (e && e.message ? e.message : e));
		finish(-1, null, null, msg);
	});
});

void get(Request request, std::function<void(Response)> done)
{
	static int nextId = 0;
	const int id = ++nextId;
	const bool wantProgress = (bool)request.onProgress;
	pending()[id] = Pending{std::move(request.onProgress), std::move(done)};
	jb_fetch_js(id, request.url.c_str(), request.timeoutSeconds * 1000, wantProgress ? 1 : 0);
}

#else

void get(Request request, std::function<void(Response)> done)
{
	auto finished = std::make_shared<std::function<void(Response)>>(std::move(done));
	if (!request.onProgress)
	{
		auto req = new ax::network::HttpRequest();
		req->setUrl(request.url);
		req->setRequestType(ax::network::HttpRequest::Type::GET);
		std::vector<std::string> headers;
		for (auto& [k, v] : request.headers)
			headers.push_back(k + ": " + v);
		req->setHeaders(headers);
		req->setCompleteCallback([finished](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			Response r;
			if (!response)
			{
				r.code = -1;
				r.errorMessage = "Failed to send request";
			}
			else
			{
				r.code = response->getResponseCode();
				if (r.code <= 0)
				{
					r.code = -1;
					r.errorMessage = fmt::format("Failed to send request: internal code {}", response->getInternalCode());
				}
				auto buf = response->getResponseData();
				r.data.assign(buf->begin(), buf->end());
				for (auto& [k, v] : response->getResponseHeaders())
				{
					std::string name = k;
					std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
					std::string value = v;
					while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(value.begin());
					while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ')) value.pop_back();
					r.headers[name] = value;
				}
			}
			(*finished)(std::move(r));
		});
		ax::network::HttpClient::getInstance()->send(req);
		req->release();
		return;
	}

	// a download with progress: axmol's Downloader (curl), into a temp file so the TLS certificate is verified (its
	// in-memory task has no CA option)
	struct DL
	{
		std::unique_ptr<ax::network::Downloader> downloader;
		std::unordered_map<std::string, std::pair<std::function<void(float)>, std::shared_ptr<std::function<void(Response)>>>> tasks;
	};
	static std::unordered_map<int, std::unique_ptr<DL>> s_downloaders;
	const int timeout = std::max(1, request.timeoutSeconds);
	auto& slot = s_downloaders[timeout];
	if (!slot)
	{
		slot = std::make_unique<DL>();
		ax::network::DownloaderHints hints{6, (uint32_t)timeout, ".part"};
		slot->downloader = std::make_unique<ax::network::Downloader>(hints);
		DL* dl = slot.get();
		dl->downloader->onTaskProgress = [dl](const ax::network::DownloadTask& t) {
			auto it = dl->tasks.find(t.identifier);
			if (it == dl->tasks.end() || !it->second.first)
				return;
			const float p = t.progressInfo.totalBytesExpected > 0
								? (float)t.progressInfo.totalBytesReceived / (float)t.progressInfo.totalBytesExpected * 100.f
								: 0.f;
			it->second.first(p);
		};
		dl->downloader->onFileTaskSuccess = [dl](const ax::network::DownloadTask& t) {
			auto it = dl->tasks.find(t.identifier);
			if (it == dl->tasks.end())
				return;
			auto cb = it->second.second;
			dl->tasks.erase(it);
			Response r;
			r.code = 200;
			{
				std::ifstream f(stringToPath(t.storagePath), std::ios::binary);
				r.data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
			}
			std::error_code ec;
			std::filesystem::remove(stringToPath(t.storagePath), ec);
			(*cb)(std::move(r));
		};
		dl->downloader->onTaskError = [dl](const ax::network::DownloadTask& t, int code, int internal, std::string_view err) {
			auto it = dl->tasks.find(t.identifier);
			if (it == dl->tasks.end())
				return;
			auto cb = it->second.second;
			dl->tasks.erase(it);
			Response r;
			// an HTTP error status comes back as the internal code
			r.code = internal >= 100 && internal < 600 ? internal : -1;
			r.errorMessage = r.code < 0 ? (err.empty() ? fmt::format("Failed to send request: internal code {}", internal) : std::string(err)) : "";
			std::error_code ec;
			std::filesystem::remove(stringToPath(t.storagePath), ec);
			(*cb)(std::move(r));
		};
	}
	const auto tmpDir = Settings::get().saveDir() / "tmp";
	std::error_code ec;
	std::filesystem::create_directories(tmpDir, ec);
	const std::string ident = random_string(16);
	const std::string tmp = pathToString(tmpDir / (ident + ".bin"));
	slot->tasks[ident] = {std::move(request.onProgress), finished};
	const std::string ca{ax::network::HttpClient::getInstance()->getSSLVerification()};
	slot->downloader->createDownloadFileTask(request.url, tmp, ident, "", false, ca);
}

#endif

}  // namespace jukebox::web
