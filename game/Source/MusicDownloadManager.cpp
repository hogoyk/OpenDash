#include "MusicDownloadManager.h"

#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fmt/format.h>

#include "axmol/base/Utils.h"
#include "axmol/network/Downloader.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/platform/FileUtils.h"
#include "GameManager.h"
#include "GDInstall.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/network.h"
#include "GameToolbox/savefile.h"
#include "axmol/base/Director.h"
#include "external/json.hpp"
#include "jukebox/JBEvents.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"

// Splits "k~|~v~|~k~|~v" (SongInfoObject keys come as alternating key/value tokens).
static std::map<std::string, std::string> splitKV(std::string_view s, std::string_view sep)
{
	std::map<std::string, std::string> out;
	std::vector<std::string_view> tok;
	size_t p = 0;
	for (;;)
	{
		size_t q = s.find(sep, p);
		tok.push_back(s.substr(p, q == std::string_view::npos ? std::string_view::npos : q - p));
		if (q == std::string_view::npos)
			break;
		p = q + sep.size();
	}
	for (size_t i = 0; i + 1 < tok.size(); i += 2)
		out[std::string(tok[i])] = std::string(tok[i + 1]);
	return out;
}

SongInfo SongInfo::parse(std::string_view str)
{
	auto d = splitKV(str, "~|~");
	auto get = [&](const char* k) -> std::string { auto it = d.find(k); return it == d.end() ? "" : it->second; };
	SongInfo s;
	s.songID = GameToolbox::stoi(get("1"));
	s.songName = get("2");
	s.artistID = GameToolbox::stoi(get("3"));
	s.artistName = get("4");
	s.fileSize = GameToolbox::stof(get("5"));
	s.youtubeVideo = get("6");
	s.youtubeChannel = get("7");
	// :397381-397390 a URL of length <= 1 ("-") is dropped, anything else is url-decoded
	std::string url = get("10");
	s.songURL = url.size() > 1 ? ax::utils::urlDecode(url) : "";
	s.nongType = GameToolbox::stoi(get("11"));
	s.extraArtists = get("12");
	s.isNew = GameToolbox::stoi(get("13")) != 0;
	s.newType = GameToolbox::stoi(get("14"));
	s.songLinks = get("17");
	s.artistLinks = get("18");
	return s;
}

std::string GJLinkObject::getTitle() const
{
	return title.empty() ? gdlinks::linkTitleForType(type) : title;
}

std::string gdlinks::linkTitleForType(int type)
{
	static const char* const kTitles[] = {"YouTube", "Newgrounds", "SoundCloud", "Spotify", "Bandcamp", "NCS", "Website",
										  "Instagram", "Twitter", "Facebook", "Twitch", "Discord", "TikTok", "Itch.io"};
	return type >= 1 && type <= 14 ? kTitles[type - 1] : "Link";
}

int gdlinks::linkTypeForURL(const std::string& url)
{
	std::string host = url;
	if (const size_t p = host.find("://"); host.size() > 2 && p != std::string::npos) host = host.substr(p + 3);
	if (const size_t p = host.find('/'); p != std::string::npos) host = host.substr(0, p);
	for (char& c : host) c = (char)std::tolower((unsigned char)c);
	if (host.compare(0, 4, "www.") == 0) host = host.substr(4);
	// (the host is the domain or a subdomain of it)
	auto is = [&](const char* d) {
		const size_t n = std::strlen(d);
		return host == d || (host.size() > n && host.compare(host.size() - n, n, d) == 0 && host[host.size() - n - 1] == '.');
	};
	if (is("youtube.com") || is("youtu.be")) return 1;
	if (is("newgrounds.com")) return 2;
	if (is("soundcloud.com")) return 3;
	if (is("spotify.com") || is("spotify.link")) return 4;
	if (is("bandcamp.com")) return 5;
	if (is("ncs.io") || is("ncs.lnk.to")) return 6;
	if (is("instagram.com")) return 8;
	if (is("twitter.com") || is("x.com")) return 9;
	if (is("facebook.com")) return 10;
	if (is("twitch.tv")) return 11;
	if (is("discord.gg") || is("discord.com")) return 12;
	if (is("tiktok.com")) return 13;
	if (is("itch.io")) return 14;
	return 7;
}

void gdlinks::parseLinkRows(const std::string& str, std::vector<GJLinkObject>& out)
{
	if (str.empty()) return;
	size_t a = 0;
	while (a <= str.size())
	{
		size_t b = str.find(';', a);
		if (b == std::string::npos) b = str.size();
		const std::string row = str.substr(a, b - a);
		std::vector<std::string> f;
		size_t c = 0;
		for (size_t e; (e = row.find(',', c)) != std::string::npos; c = e + 1) f.push_back(row.substr(c, e - c));
		f.push_back(row.substr(c));
		if (f.size() > 3)
		{
			GJLinkObject l;
			l.id = std::atoi(f[0].c_str());
			l.type = std::atoi(f[1].c_str());
			l.title = ax::utils::urlDecode(f[2]);
			l.url = ax::utils::urlDecode(f[3]);
			if (!l.url.empty()) out.push_back(std::move(l));
		}
		a = b + 1;
	}
}

std::vector<GJLinkObject> gdlinks::songLinks(const SongInfo& s)
{
	std::vector<GJLinkObject> v;
	parseLinkRows(s.songLinks, v);
	v.insert(v.end(), s.extraLinks.begin(), s.extraLinks.end());
	if ((unsigned)(s.songID - 1) < 9999999u && std::none_of(v.begin(), v.end(), [](const GJLinkObject& l) { return l.type == 2; }))
	{
		GJLinkObject l;
		l.id = s.songID;
		l.type = 2;
		l.url = fmt::format("https://www.newgrounds.com/audio/listen/{}", s.songID);
		v.push_back(std::move(l));
	}
	return v;
}

std::vector<GJLinkObject> gdlinks::artistLinks(const SongInfo& s)
{
	std::vector<GJLinkObject> v;
	parseLinkRows(s.artistLinks, v);
	return v;
}

MusicDownloadManager* MusicDownloadManager::getInstance()
{
	static MusicDownloadManager* inst = nullptr;
	if (!inst)
	{
		inst = new MusicDownloadManager();
		inst->loadSongInfos();
		ax::network::DownloaderHints hints{4, 120, ".tmp"};   // CCHttpRequest timeout 120 (:395880)
		inst->_downloader = std::make_unique<ax::network::Downloader>(hints);
		inst->_downloader->onTaskProgress = [](const ax::network::DownloadTask& t) {
			if (t.identifier.rfind("sfx", 0) == 0 || t.identifier.rfind("news_", 0) == 0) return;   // (no song progress)
			auto self = MusicDownloadManager::getInstance();
			int id = GameToolbox::stoi(t.identifier);
			float p = t.progressInfo.totalBytesExpected > 0
				? (float)t.progressInfo.totalBytesReceived / (float)t.progressInfo.totalBytesExpected : 0.f;
			self->_activeDownloads[id] = p;
			for (auto& [_, l] : self->_listeners)
				if (l.progress) l.progress(id, p);
		};
		inst->_downloader->onFileTaskSuccess = [](const ax::network::DownloadTask& t) {
			// FUN_1404906f0 (@0x4906f0): "news_<file>" leaves the active list, the file is written, every delegate hears of it
			if (t.identifier.rfind("news_", 0) == 0)
			{
				auto self = MusicDownloadManager::getInstance();
				self->_newsImageDownloads.erase(t.identifier);
				const std::string file = t.identifier.substr(5);
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.newsImageFinished) l.newsImageFinished(file);
				return;
			}
			if (t.identifier.rfind("sfx", 0) == 0)
			{
				GameToolbox::netLog(fmt::format("SFX OK {}", t.storagePath));
				const int sfxID = GameToolbox::stoi(t.identifier.substr(3));
				auto self = MusicDownloadManager::getInstance();
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.sfxFinished) l.sfxFinished(sfxID);
				return;
			}
			auto self = MusicDownloadManager::getInstance();
			int id = GameToolbox::stoi(t.identifier);
			self->_activeDownloads.erase(id);
			self->_tasks.erase(id);
			GameToolbox::netLog(fmt::format("SONG OK {} -> {}", id, t.storagePath));
			auto listeners = self->_listeners;
			for (auto& [_, l] : listeners)
				if (l.downloadFinished) l.downloadFinished(id);
		};
		inst->_downloader->onTaskError = [](const ax::network::DownloadTask& t, int code, int internal, std::string_view err) {
			// FUN_1404906f0 failure path -> FUN_140490f40 (NewsPopup FUN_14049d320 marks the image failed)
			if (t.identifier.rfind("news_", 0) == 0)
			{
				GameToolbox::netLog(fmt::format("NEWS IMAGE FAIL {} {} {}", t.requestURL, code, err));
				auto self = MusicDownloadManager::getInstance();
				self->_newsImageDownloads.erase(t.identifier);
				const std::string file = t.identifier.substr(5);
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.newsImageFailed) l.newsImageFailed(file);
				return;
			}
			if (t.identifier.rfind("sfx", 0) == 0)
			{
				GameToolbox::netLog(fmt::format("SFX FAIL {} {} {}", t.requestURL, code, err));
				const int sfxID = GameToolbox::stoi(t.identifier.substr(3));
				auto self = MusicDownloadManager::getInstance();
				self->_sfxRequested.erase(sfxID);
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.sfxFailed) l.sfxFailed(sfxID);
				return;
			}
			auto self = MusicDownloadManager::getInstance();
			int id = GameToolbox::stoi(t.identifier);
			if (!self->_tasks.contains(id))
				return;   // canceled: stopDownload already reported it
			self->_activeDownloads.erase(id);
			self->_tasks.erase(id);
			GameToolbox::netLog(fmt::format("SONG FAIL {} {} {} {} {}", id, t.requestURL, code, internal, err));
			auto listeners = self->_listeners;
			for (auto& [_, l] : listeners)
				if (l.downloadFailed) l.downloadFailed(id, 0);
		};
	}
	return inst;
}

void MusicDownloadManager::addListener(void* owner, Listener l) { _listeners[owner] = std::move(l); }
void MusicDownloadManager::removeListener(void* owner) { _listeners.erase(owner); }

void MusicDownloadManager::storeSongInfo(const SongInfo& info)
{
	if (info.songID <= 0)
		return;
	auto it = _songs.find(info.songID);
	// a getGJSongInfo object is authoritative; a level-list entry never replaces it
	if (it != _songs.end() && it->second.fromSongInfo && !info.fromSongInfo)
		return;
	_songs[info.songID] = info;
	saveSongInfosSoon();
}

// real GD's save folder, read only (its downloaded songs and effects): next to OpenDash's on Windows, in Steam's Proton
// prefix on Linux
static std::string gdSaveFolder()
{
#if defined(_WIN32)
	return ax::FileUtils::getInstance()->getWritablePath() + "../GeometryDash/";
#elif defined(__EMSCRIPTEN__) || defined(__ANDROID__)
	return {};
#else
	static const std::string folder = GDInstall::protonSaveFolder();
	return folder;
#endif
}

static std::string songInfoPath()
{
	return ax::FileUtils::getInstance()->getWritablePath() + "SongInfo.json";
}

void MusicDownloadManager::loadSongInfos()
{
	const std::string text = GameToolbox::readSaveFile(songInfoPath(), [](const std::string& d) { return nlohmann::json::accept(d); });
	if (text.empty())
		return;
	const auto j = nlohmann::json::parse(text, nullptr, false);
	if (!j.is_array())
		return;
	for (const auto& e : j)
	{
		if (!e.is_object())
			continue;
		SongInfo s;
		s.songID = e.value("id", 0);
		if (s.songID <= 0)
			continue;
		s.songName = e.value("name", std::string());
		s.artistID = e.value("artistID", 0);
		s.artistName = e.value("artist", std::string());
		s.fileSize = e.value("size", 0.f);
		s.youtubeVideo = e.value("ytVideo", std::string());
		s.youtubeChannel = e.value("ytChannel", std::string());
		s.songURL = e.value("url", std::string());
		s.nongType = e.value("nongType", 0);
		s.extraArtists = e.value("extraArtists", std::string());
		s.isNew = e.value("isNew", false);
		s.newType = e.value("newType", 0);
		s.fromSongInfo = e.value("fromSongInfo", false);
		s.songLinks = e.value("songLinks", std::string());
		s.artistLinks = e.value("artistLinks", std::string());
		_songs[s.songID] = s;
	}
}

// several songs arrive at once (a page of levels): one write on the next frame
void MusicDownloadManager::saveSongInfosSoon()
{
	if (_songInfoSavePending)
		return;
	_songInfoSavePending = true;
	ax::Director::getInstance()->postTask([this] {
		_songInfoSavePending = false;
		nlohmann::json arr = nlohmann::json::array();
		for (const auto& [id, s] : _songs)
			arr.push_back({{"id", s.songID}, {"name", s.songName}, {"artistID", s.artistID}, {"artist", s.artistName}, {"size", s.fileSize},
						   {"ytVideo", s.youtubeVideo}, {"ytChannel", s.youtubeChannel}, {"url", s.songURL}, {"nongType", s.nongType},
						   {"extraArtists", s.extraArtists}, {"isNew", s.isNew}, {"newType", s.newType}, {"fromSongInfo", s.fromSongInfo},
						   {"songLinks", s.songLinks}, {"artistLinks", s.artistLinks}});
		GameToolbox::writeSaveFile(songInfoPath(), arr.dump());
	});
}

const SongInfo* MusicDownloadManager::getSongInfoObject(int songID) const
{
	// 0x484480: the stored object, else (ids above 10000000) the music library's
	auto it = _songs.find(songID);
	if (it == _songs.end())
	{
		if (songID <= 10000000)
			return nullptr;
		it = _library.find(songID);
		if (it == _library.end())
			return nullptr;
	}
	SongInfo& shown = _displaySongs[songID];
	shown = it->second;
	// JBMusicDownloadManager::getSongInfoObject
	if (!_overrideSongInfo)
		if (auto nongs = jukebox::NongManager::get().getNongs(songID))
		{
			jukebox::Song* active = nongs.value()->active();
			shown.songName = active->metadata()->name;
			shown.artistName = active->metadata()->artist;
		}
	return &shown;
}

float MusicDownloadManager::getDownloadProgress(int songID) const
{
	auto it = _activeDownloads.find(songID);
	return it == _activeDownloads.end() ? -1.f : it->second * 100.f;
}

void MusicDownloadManager::stopDownload(int songID)
{
	auto it = _tasks.find(songID);
	if (it != _tasks.end())
	{
		auto task = it->second;
		_tasks.erase(it);
		task->cancel();
	}
	_activeDownloads.erase(songID);
	_pendingLibrary.erase(songID);
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.downloadFailed) l.downloadFailed(songID, 3);
}

void MusicDownloadManager::deleteSong(int songID)
{
	std::remove(pathForSong(songID).c_str());
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.downloadFailed) l.downloadFailed(songID, -1);   // listeners just refresh
}

// MusicDownloadManager::getSongInfo (:395030)
void MusicDownloadManager::getSongInfo(int songID, bool force)
{
	if (auto obj = getSongInfoObject(songID); obj && (obj->fromSongInfo || !force))
	{
		for (auto& [_, l] : std::map<void*, Listener>(_listeners))
			if (l.infoLoaded) l.infoLoaded(*obj);
		return;
	}
	if (_activeInfo.contains(songID))
		return;
	_activeInfo.insert(songID);
	std::string post = fmt::format("{}&songID={}&secret={}", GameToolbox::getBasePostString(), songID, GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJSongInfo.php", post,
		ax::network::HttpRequest::Type::POST, [songID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = MusicDownloadManager::getInstance();
			self->_activeInfo.erase(songID);
			auto str = GameToolbox::getResponse(response);
			int error = 0;
			if (response && response->getResponseCode() == 200)
			{
				auto buf = response->getResponseData();
				std::string raw(buf->begin(), buf->end());
				if (raw == "-2") error = 2;   // song not allowed for use
			}
			if (str && str->find("~|~") != std::string::npos)
			{
				SongInfo info = SongInfo::parse(*str);
				info.fromSongInfo = true;
				if (info.songID == 0) info.songID = songID;
				// JBMusicDownloadManager::onGetSongInfoCompleted: listeners see the server's names, then the GetSongInfo event
				self->_overrideSongInfo = true;
				self->storeSongInfo(info);
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.infoLoaded) l.infoLoaded(info);
				const SongInfo* obj = self->getSongInfoObject(info.songID);
				self->_overrideSongInfo = false;
				if (obj)
				{
					const SongInfo copy = *obj;
					jukebox::event::GetSongInfo::send(copy.songID, copy.songName, copy.artistName);
				}
				return;
			}
			for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
				if (l.infoFailed) l.infoFailed(songID, error);
		});
}

std::string MusicDownloadManager::pathForSong(int songID) const
{
	return fmt::format("{}{}{}", ax::FileUtils::getInstance()->getWritablePath(), songID, isLibrarySong(songID) ? ".ogg" : ".mp3");
}

std::string MusicDownloadManager::existingSongPath(int songID) const
{
	// JBMusicDownloadManager::pathForSong: the active NONG's file when it exists (m_currentlyPreparingNong offset applies)
	auto& nongManager = jukebox::NongManager::get();
	nongManager.m_currentlyPreparingNong = std::nullopt;
	if (auto nongs = nongManager.getNongs(songID); nongs && !nongs.value()->isDefaultActive())
	{
		jukebox::Song* active = nongs.value()->active();
		if (active->path() && jukebox::pathExists(active->path().value()))
		{
			nongManager.m_currentlyPreparingNong = nongs.value();
			return jukebox::pathToString(active->path().value());
		}
	}
	if (songID <= 0)
		return "";
	auto fu = ax::FileUtils::getInstance();
	std::string own = pathForSong(songID);
	if (fu->isFileExist(own))
		return own;
	// isResourceSong (:394036): GD ships some library songs in Resources/songs (desktop only)
	const std::string bundled = fmt::format("songs/{}.ogg", songID);
	if (isLibrarySong(songID) && fu->isFileExist(bundled))
		return fu->fullPathForFilename(bundled);
	if (const std::string gdSave = gdSaveFolder(); !gdSave.empty())
	{
		std::string gd = fmt::format("{}{}{}", gdSave, songID, isLibrarySong(songID) ? ".ogg" : ".mp3");
		if (fu->isFileExist(gd))
			return gd;
	}
	return "";
}

// MusicDownloadManager::pathForSFX (win 0x33f530): <writable>/sfx/s<id>.ogg
std::string MusicDownloadManager::pathForSFX(int sfxID) const
{
	return fmt::format("{}sfx/s{}.ogg", ax::FileUtils::getInstance()->getWritablePath(), sfxID);
}

std::string MusicDownloadManager::existingSFXPath(int sfxID) const
{
	if (sfxID <= 0)
		return "";
	auto fu = ax::FileUtils::getInstance();
	const std::string own = pathForSFX(sfxID);   // a downloaded (or user-copied) effect
	if (fu->isFileExist(own))
		return own;
	const std::string bundled = fmt::format("sfx/s{}.ogg", sfxID);   // the shipped library
	if (fu->isFileExist(bundled))
		return fu->fullPathForFilename(bundled);
	if (const std::string gdSave = gdSaveFolder(); !gdSave.empty())
	{
		// real GD's own copy of the library, read-only
		const std::string gd = fmt::format("{}Resources/sfx/s{}.ogg", gdSave, sfxID);
		if (fu->isFileExist(gd))
			return gd;
		// ...and the ones real GD downloaded on demand, in its save folder root
		const std::string gdDl = fmt::format("{}s{}.ogg", gdSave, sfxID);
		if (fu->isFileExist(gdDl))
			return gdDl;
	}
	return "";
}

// MusicDownloadManager::downloadSong (:395833): library ids -> downloadCustomSong; else the info URL or
// newgrounds.com/audio/download/%i, saved as "%i.mp3"
void MusicDownloadManager::downloadSong(int songID)
{
	if (isLibrarySong(songID))
	{
		downloadCustomSong(songID);
		return;
	}
	if (_activeDownloads.contains(songID))
		return;
	std::string url;
	if (auto obj = getSongInfoObject(songID))
		url = obj->songURL;
	if (url.empty())
		url = fmt::format("https://www.newgrounds.com/audio/download/{}", songID);
	startDownload(songID, url);
}

void MusicDownloadManager::startDownload(int songID, const std::string& url)
{
	_activeDownloads[songID] = 0.f;
	GameToolbox::netLog(fmt::format("SONG GET {} {}", songID, url));
	// verified TLS (AppDelegate::setupTLSVerification's bundle): axmol's curl downloader skips checks without a CA file
	const std::string ca{ax::network::HttpClient::getInstance()->getSSLVerification()};
	_tasks[songID] = _downloader->createDownloadFileTask(GameToolbox::webUrl(url), pathForSong(songID), std::to_string(songID), "", false, ca);
}

// generateCustomContentURL (:392659): url-safe base64 md5(key + path + expires), no '=' / '\n'; key =
// base64DecodeEnc("DQIHAV8M...", "57709"), expires = now + 3600 s.
std::string MusicDownloadManager::generateCustomContentURL(const std::string& path) const
{
	static const std::string kKey = "8501f9c2-75ba-4230-8188-51037c4da102";
	const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	const std::string expires = std::to_string(now + 3600);
	std::string token = ax::utils::computeDigest(kKey + path + expires, "md5", ax::utils::DigestPresent::Base64);
	std::string clean;
	for (char c : token)
	{
		if (c == '=' || c == '\n') continue;
		clean += c == '+' ? '-' : c == '/' ? '_' : c;
	}
	return fmt::format("{}{}?token={}&expires={}", _customContentURL, path, clean, expires);
}

// downloadCustomSong (:394495): needs the custom content base URL (getCustomContentURL.php, :395114)
void MusicDownloadManager::downloadCustomSong(int songID)
{
	if (_activeDownloads.contains(songID))
		return;
	if (_customContentURL.empty())
	{
		_pendingLibrary.insert(songID);
		_activeDownloads[songID] = 0.f;
		requestCustomContentURL();
		return;
	}
	startDownload(songID, generateCustomContentURL(fmt::format("/music/{}.ogg", songID)));
}

void MusicDownloadManager::requestCustomContentURL()
{
	if (_gettingContentURL)
		return;
	_gettingContentURL = true;
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getCustomContentURL.php", GameToolbox::getBasePostString(),
		ax::network::HttpRequest::Type::POST, [](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = MusicDownloadManager::getInstance();
			self->_gettingContentURL = false;
			auto pending = self->_pendingLibrary;
			self->_pendingLibrary.clear();
			auto pendingSFX = self->_pendingSFX;
			self->_pendingSFX.clear();
			for (int id : pending) self->_activeDownloads.erase(id);
			auto str = GameToolbox::getResponse(response);
			if (str && str->rfind("http", 0) == 0)
			{
				self->_customContentURL = *str;
				self->musicActionFinished(2);   // onGetCustomContentURLCompleted 0x48b8c0
				for (int id : pending) self->downloadCustomSong(id);
				for (int id : pendingSFX) { self->_sfxRequested.erase(id); self->downloadSFX(id); }
				// onGetCustomContentURLCompleted (0x4886d0): a news check that waited for the URL runs now
				if (self->_checkNewsOnURL)
				{
					self->_checkNewsOnURL = false;
					self->checkNews();
				}
				return;
			}
			self->musicActionFailed(2);
			for (int id : pending)
				for (auto& [_, l] : std::map<void*, Listener>(self->_listeners))
					if (l.downloadFailed) l.downloadFailed(id, 0);
		});
}

void MusicDownloadManager::downloadSFX(int sfxID)
{
	if (sfxID <= 0 || !existingSFXPath(sfxID).empty() || _sfxRequested.contains(sfxID))
		return;
	_sfxRequested.insert(sfxID);
	if (_customContentURL.empty())
	{
		_pendingSFX.insert(sfxID);
		requestCustomContentURL();
		return;
	}
	auto fu = ax::FileUtils::getInstance();
	fu->createDirectories(fu->getWritablePath() + "sfx");
	const std::string ca{ax::network::HttpClient::getInstance()->getSSLVerification()};
	GameToolbox::netLog(fmt::format("SFX GET {}", sfxID));
	_downloader->createDownloadFileTask(GameToolbox::webUrl(generateCustomContentURL(fmt::format("/sfx/s{}.ogg", sfxID))),
										pathForSFX(sfxID), fmt::format("sfx{}", sfxID), "", false, ca);
}

// ---------------------------------------------------------------------------------------------------------------------
// GD 2.209 news (2.209 exe: FUN_14048e530..FUN_14048ef80, FUN_1404901c0..FUN_1404906f0)

namespace
{
	// ZipUtils::base64URLDecode: '-' '_' alphabet, padding optional
	std::string newsDecode(const std::string& data)
	{
		if (data.empty())
			return data;
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		const auto buf = ax::utils::base64Decode(b64);
		return std::string(buf.begin(), buf.end());
	}

	// FUN_14048ef80's image name check: no ".." and only [-.0-9A-Z_a-z] (mask 0x43ffffff01ffb from '-')
	bool newsFileNameOk(const std::string& f)
	{
		if (f.size() >= 2 && f.find("..") != std::string::npos)
			return false;
		for (unsigned char c : f)
			if (!(c == '-' || c == '.' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 'a' && c <= 'z')))
				return false;
		return true;
	}
}

std::string MusicDownloadManager::newsDir() const
{
	auto fu = ax::FileUtils::getInstance();
	const std::string dir = fu->getWritablePath() + "news/";
	fu->createDirectories(dir);
	return dir;
}

std::string MusicDownloadManager::pathForNewsImage(const std::string& file) const
{
	return newsDir() + file;
}

bool MusicDownloadManager::isNewsImageDownloaded(const std::string& file) const
{
	return ax::FileUtils::getInstance()->isFileExist(pathForNewsImage(file));
}

void MusicDownloadManager::checkNews()
{
	if (GameManager::getInstance()->getGameVariable("0219"))
		return;
	if (!_newsLoaded)
	{
		_newsLoaded = true;
		if (_news.empty())
			loadNews();
	}
	if (_customContentURL.empty())
	{
		_checkNewsOnURL = true;
		requestCustomContentURL();
		return;
	}
	if (_newsChecked || _gettingNewsVersion)
		return;
	_newsChecked = true;
	_gettingNewsVersion = true;
	// FUN_14048e810 (@0x48e810): a version above the stored one downloads news.dat, otherwise failure 10
	GameToolbox::executeHttpRequest(generateCustomContentURL("/news/news_version.txt"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = MusicDownloadManager::getInstance();
			self->_gettingNewsVersion = false;
			auto str = GameToolbox::getResponse(response);
			if (!str)
			{
				self->newsFailed(9);
				return;
			}
			if (self->_newsVersion < std::atoi(str->c_str()))
				self->downloadNews();
			else
				self->newsFailed(10);
		});
}

void MusicDownloadManager::downloadNews()
{
	if (_customContentURL.empty() || _gettingNews)
		return;
	_gettingNews = true;
	GameToolbox::executeHttpRequest(generateCustomContentURL("/news/news.dat"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = MusicDownloadManager::getInstance();
			self->_gettingNews = false;
			auto str = GameToolbox::getResponse(response);
			if (!str)
			{
				self->newsFailed(11);
				return;
			}
			self->onNewsDownloaded(*str);
		});
}

void MusicDownloadManager::onNewsDownloaded(const std::string& data)
{
	if (!ax::FileUtils::getInstance()->writeStringToFile(data, newsDir() + "news.dat"))
	{
		newsFailed(11);
		return;
	}
	// the old news' images the new news no longer uses are deleted
	std::set<std::string> stale;
	for (const auto& entry : _news)
		for (const auto& item : entry.items)
			if (!item.file.empty())
				stale.insert(item.file);
	loadNews();
	for (const auto& entry : _news)
		for (const auto& item : entry.items)
			stale.erase(item.file);
	for (const auto& file : stale)
		std::remove(pathForNewsImage(file).c_str());
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.newsLoaded) l.newsLoaded();
}

void MusicDownloadManager::newsFailed(int code)
{
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.newsFailed) l.newsFailed(code);
}

// news.dat = ZipUtils::decompressString2: "<version>,<latest id>|<entry>|..."; entry ';'-separated "key:value" (1 id, 2 date, 3 title,
// 4 items, 5 min game version, kept below 52); items '~'-separated: "0,<text>", "1,<file>,<w>,<h>,<youtube>[,<url>]", "2,<label>,<url>"
void MusicDownloadManager::loadNews()
{
	std::string raw = ax::FileUtils::getInstance()->getStringFromFile(newsDir() + "news.dat");
	std::string text;
	if (raw.empty() || !GameToolbox::gdDecompress(raw, text) || text.empty())
		return;
	const auto parts = GameToolbox::splitByDelim(text, '|');
	if (parts.size() < 2)
		return;
	const auto header = GameToolbox::splitByDelim(parts[0], ',');
	if (header.size() < 2)
		return;
	_news.clear();
	_newsVersion = std::atoi(header[0].c_str());
	_latestNewsID = std::atoi(header[1].c_str());
	for (size_t p = 1; p < parts.size(); p++)
	{
		GJNewsEntry entry;
		std::string items;
		int minVersion = 0;
		for (const auto& kv : GameToolbox::splitByDelim(parts[p], ';'))
		{
			const size_t colon = kv.find(':');
			if (kv.empty() || colon == std::string::npos)
				continue;
			const int key = std::atoi(kv.c_str());
			const std::string value = kv.substr(colon + 1);
			if (key == 1) entry.id = std::atoi(value.c_str());
			else if (key == 2) entry.date = newsDecode(value);
			else if (key == 3) entry.title = newsDecode(value);
			else if (key == 4) items = value;
			else if (key == 5) minVersion = std::atoi(value.c_str());
		}
		if (entry.id < 1 || minVersion >= 52)
			continue;
		for (const auto& itemStr : GameToolbox::splitByDelim(items, '~'))
		{
			if (entry.items.size() > 9)
				break;
			const auto f = GameToolbox::splitByDelim(itemStr, ',');
			if (f.size() < 2)
				continue;
			GJNewsItem item;
			item.type = std::atoi(f[0].c_str());
			if (item.type == 0)
			{
				item.text = newsDecode(f[1]);
				if (!item.text.empty())
					entry.items.push_back(item);
			}
			else if (item.type == 1 && f.size() > 4)
			{
				item.file = f[1];
				item.width = std::atoi(f[2].c_str());
				item.height = std::atoi(f[3].c_str());
				item.youtube = std::atoi(f[4].c_str()) != 0;
				if (f.size() > 5)
					item.url = newsDecode(f[5]);
				if (!item.file.empty() && newsFileNameOk(item.file) && item.width > 0 && item.height > 0)
					entry.items.push_back(item);
			}
			else if (item.type == 2 && f.size() > 2)
			{
				item.text = newsDecode(f[1]);
				item.url = newsDecode(f[2]);
				if (!item.text.empty() && !item.url.empty())
					entry.items.push_back(item);
			}
		}
		if (!entry.items.empty())
			_news.push_back(std::move(entry));
	}
}

void MusicDownloadManager::downloadNewsImage(const std::string& file)
{
	if (_customContentURL.empty() || file.empty())
		return;
	const std::string key = "news_" + file;
	if (_newsImageDownloads.contains(key))
		return;
	_newsImageDownloads.insert(key);
	const std::string ca{ax::network::HttpClient::getInstance()->getSSLVerification()};
	GameToolbox::netLog(fmt::format("NEWS IMAGE GET {}", file));
	_downloader->createDownloadFileTask(GameToolbox::webUrl(generateCustomContentURL("/news/" + file)), pathForNewsImage(file), key,
										"", false, ca);
}
