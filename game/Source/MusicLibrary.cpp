// GD 2.2091 MusicDownloadManager: the music library and the SFX library (musiclibrary.dat / sfxlibrary.dat from the custom
// content server), SongInfoObject's library helpers and the MDLM_004..011 state.
#include "MusicDownloadManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fmt/format.h>

#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/platform/FileUtils.h"
#include "external/json.hpp"
#include "GameToolbox/conv.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/network.h"
#include "GameToolbox/savefile.h"

namespace
{
	std::string lower(std::string s)
	{
		for (char& c : s) c = (char)std::tolower((unsigned char)c);
		return s;
	}

	// ZipUtils::base64URLDecode
	std::string base64URLDecode(const std::string& data)
	{
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		while (b64.size() % 4) b64.push_back('=');
		const auto buf = ax::utils::base64Decode(b64);
		return std::string(buf.begin(), buf.end());
	}

	// GD's string split (sub_1401c5360): every field, empty ones included
	std::vector<std::string> split(const std::string& s, const std::string& sep)
	{
		std::vector<std::string> out;
		size_t p = 0;
		for (;;)
		{
			const size_t q = s.find(sep, p);
			out.push_back(s.substr(p, q == std::string::npos ? std::string::npos : q - p));
			if (q == std::string::npos) break;
			p = q + sep.size();
		}
		return out;
	}

	int toInt(const std::string& s) { return std::atoi(s.c_str()); }

	// the library files live in the songs / SFX folder: <writable> for id 0 (pathForSongFolder 0x4846e0 / pathForSFXFolder 0x484a20)
	std::string libraryPath(const char* file) { return ax::FileUtils::getInstance()->getWritablePath() + file; }

	bool writeBytes(const std::string& path, ax::network::HttpResponse* response)
	{
		FILE* f = std::fopen(path.c_str(), "wb");
		if (!f) return false;
		auto* data = response->getResponseData();
		if (!data->empty()) std::fwrite(data->data(), 1, data->size(), f);
		std::fclose(f);
		return true;
	}

	// the changelog sections of both files: base64URL, '$' entries "a,b,c:line;line..."
	void parseChangelog(const std::string& section, bool music, std::vector<LibraryChangelogEntry>& out)
	{
		out.clear();
		const std::string text = section.empty() ? section : base64URLDecode(section);
		if (text.empty()) return;
		for (const std::string& e : split(text, "$"))
		{
			if (e.empty()) continue;
			const auto parts = split(e, ":");
			const auto head = split(parts[0], ",");
			if (head.size() < 3) continue;
			LibraryChangelogEntry entry;
			entry.value0 = toInt(head[0]);
			entry.value1 = toInt(head[1]);
			entry.value2 = toInt(head[2]);
			if (parts.size() >= 2 && !parts[1].empty())
				for (const std::string& l : split(parts[1], ";"))
				{
					if (l.empty()) continue;
					const auto f = split(l, "~");
					LibraryChangelogLine line;
					if (music)
					{
						// MusicChangelogLine: f0, text, f2
						if (f.size() < 3) continue;
						line.value0 = toInt(f[0]);
						line.text = f[1];
						line.value2 = toInt(f[2]);
					}
					else
					{
						// CCURLObject(name, url)
						if (f.size() < 2) continue;
						line.text = f[0];
						line.url = f[1];
					}
					entry.lines.push_back(std::move(line));
				}
			out.push_back(std::move(entry));
		}
	}
}

// --- SongInfoObject helpers ---

int SongInfo::getExtraArtistCount() const
{
	// updateArtists 0x496120: the '.'-separated ids of the extra artists string
	std::set<int> ids;
	if (!extraArtists.empty())
		for (const std::string& s : split(extraArtists, ".")) ids.insert(toInt(s));
	const int n = (int)ids.size();
	return ids.contains(10004636) ? n - 1 : n;
}

std::string SongInfo::getTagsString(bool shortTags) const
{
	if (tags.empty()) return "";
	const auto& names = MusicDownloadManager::getInstance()->musicTags();
	std::string out;
	int shown = 0;
	for (int tag : tags)
	{
		auto it = names.find(tag);
		if (it == names.end() || it->second.empty()) continue;
		if (shown) out += ", ";
		out += it->second;
		shown++;
		if (shortTags && shown >= 4) break;
	}
	if (shortTags && (int)tags.size() - shown > 0) out += fmt::format(" +{}", (int)tags.size() - shown);
	return out;
}

std::string SongInfo::lowerName() const { return lower(songName); }
std::string SongInfo::lowerArtist() const { return lower(artistName); }
std::string SFXInfo::lowerName() const { return lower(name); }

const MusicArtist* MusicDownloadManager::getArtist(int artistID) const
{
	auto it = _artists.find(artistID);
	return it == _artists.end() ? nullptr : &it->second;
}

const SFXInfo* MusicDownloadManager::getSFXObject(int id) const
{
	auto it = _sfxLibrary.find(id);
	return it == _sfxLibrary.end() ? nullptr : &it->second;
}

// --- delegates ---

void MusicDownloadManager::musicActionFinished(int action)
{
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.musicActionFinished) l.musicActionFinished(action);
}

void MusicDownloadManager::musicActionFailed(int action)
{
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.musicActionFailed) l.musicActionFailed(action);
}

void MusicDownloadManager::songStateChanged()
{
	for (auto& [_, l] : std::map<void*, Listener>(_listeners))
		if (l.songStateChanged) l.songStateChanged();
}

// --- music library ---

void MusicDownloadManager::tryUpdateMusicLibrary()
{
	if (_customContentURL.empty() || _gettingLibraryVersion)
		return;
	_updatingLibrary = true;
	_gettingLibraryVersion = true;
	GameToolbox::executeHttpRequest(generateCustomContentURL("/music/musiclibrary_version_02.txt"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// onTryUpdateMusicLibraryCompleted 0x48c950
			auto self = MusicDownloadManager::getInstance();
			self->_gettingLibraryVersion = false;
			if (!response || !response->isSucceed())
			{
				self->musicActionFailed(5);
				return;
			}
			const std::string body = GameToolbox::getResponse(response).value_or("-1");
			if (std::atoi(body.c_str()) <= self->_musicLibraryVersion)
				self->musicActionFailed(6);
			else
				self->downloadMusicLibrary();
		});
}

void MusicDownloadManager::downloadMusicLibrary()
{
	if (_customContentURL.empty() || _gettingLibrary)
		return;
	_updatingLibrary = true;
	_gettingLibrary = true;
	GameToolbox::executeHttpRequest(generateCustomContentURL("/music/musiclibrary_02.dat"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// onDownloadMusicLibraryCompleted 0x48cd40
			auto self = MusicDownloadManager::getInstance();
			self->_gettingLibrary = false;
			if (!response || !response->isSucceed())
			{
				self->musicActionFailed(7);
				return;
			}
			if (writeBytes(libraryPath("musiclibrary.dat"), response))
			{
				self->parseMusicLibrary();
				if (self->_musicLibraryLoaded && !self->_library.empty())
				{
					self->musicActionFinished(7);
					return;
				}
			}
			self->musicActionFailed(7);
		});
}

void MusicDownloadManager::parseMusicLibrary()
{
	_musicLibraryParsed = true;
	const std::string raw = ax::FileUtils::getInstance()->getStringFromFile(libraryPath("musiclibrary.dat"));
	std::string text;
	if (raw.empty() || !GameToolbox::gdDecompress(raw, text) || text.empty())
		return;
	const auto sections = split(text, "|");
	if (sections.size() < 4)
		return;
	_library.clear();
	_artists.clear();
	_musicTags.clear();
	_musicLibraryLoaded = true;
	_musicSongCount = 0;
	_musicNCSCount = 0;
	_musicLibraryVersion = toInt(sections[0]);
	const size_t nSections = sections.size();

	// artists: id, name[, url, YouTube channel id]
	for (const std::string& row : split(sections[1], ";"))
	{
		const auto f = split(row, ",");
		if (f.size() < 4) continue;
		MusicArtist a;
		a.id = toInt(f[0]);
		a.name = f[1];
		if (nSections < 7)
		{
			if (f[2].size() > 1)
			{
				GJLinkObject l;
				l.id = a.id;
				l.url = ax::utils::urlDecode(f[2]);
				l.type = gdlinks::linkTypeForURL(l.url);
				a.links.push_back(std::move(l));
			}
			if (f[3].size() > 1)
			{
				GJLinkObject l;
				l.id = a.id;
				l.type = 1;
				l.url = "https://www.youtube.com/channel/" + ax::utils::urlDecode(f[3]);
				a.links.push_back(std::move(l));
			}
		}
		_artists[a.id] = std::move(a);
	}

	// songs: id, name, artist id, bytes, seconds, tags[, type, extra artists, link, new, new type, field 11]
	for (const std::string& row : split(sections[2], ";"))
	{
		const auto f = split(row, ",");
		if (f.size() < 6) continue;
		SongInfo s;
		s.songID = toInt(f[0]);
		s.songName = f[1];
		s.artistID = toInt(f[2]);
		s.fileSize = (float)toInt(f[3]) * 0.00000095367432f;
		s.duration = toInt(f[4]);
		s.libraryType = f.size() >= 7 ? toInt(f[6]) : 0;
		s.extraArtists = f.size() >= 8 ? f[7] : "";
		const std::string link = f.size() >= 9 ? f[8] : "";
		s.isNew = f.size() >= 10 && toInt(f[9]) != 0;
		s.newType = f.size() >= 11 ? toInt(f[10]) : 0;
		s.libraryField11 = f.size() >= 12 ? toInt(f[11]) : 0;
		s.artistName = "NA";
		if (auto it = _artists.find(s.artistID); it != _artists.end()) s.artistName = it->second.name;
		if (nSections < 7 && link.size() > 1)
		{
			GJLinkObject l;
			l.id = s.songID;
			l.url = ax::utils::urlDecode(link);
			l.type = gdlinks::linkTypeForURL(l.url);
			s.extraLinks.push_back(std::move(l));
		}
		s.fromSongInfo = true;   // +0x1d9
		s.isLibrary = true;
		// addTags 0x497150: "." alone or nothing adds none
		if (!f[5].empty() && f[5] != ".")
			for (const std::string& t : split(f[5], "."))
				if (const int tag = toInt(t); tag > 0) s.tags.insert(tag);
		_musicSongCount++;
		if (s.libraryType == 1) _musicNCSCount++;
		_library[s.songID] = std::move(s);
	}

	// tags: id, name (first letter upper case)
	for (const std::string& row : split(sections[3], ";"))
	{
		const auto f = split(row, ",");
		if (f.size() < 2) continue;
		std::string name = f[1];
		if (!name.empty()) name[0] = (char)std::toupper((unsigned char)name[0]);
		_musicTags[toInt(f[0])] = name;
	}

	_musicChangelog.clear();
	if (nSections >= 5 && !sections[4].empty())
		parseChangelog(sections[4], true, _musicChangelog);

	// song links / artist links (parseLinkRows rows)
	if (nSections >= 7)
	{
		std::vector<GJLinkObject> links;
		gdlinks::parseLinkRows(sections[5], links);
		for (auto& l : links)
			if (auto it = _library.find(l.id); it != _library.end()) it->second.extraLinks.push_back(l);
		links.clear();
		gdlinks::parseLinkRows(sections[6], links);
		for (auto& l : links)
			if (auto it = _artists.find(l.id); it != _artists.end()) it->second.links.push_back(l);
	}
}

// --- SFX library ---

void MusicDownloadManager::tryUpdateSFXLibrary()
{
	if (_customContentURL.empty() || _gettingSFXVersion)
		return;
	_updatingSFXLibrary = true;
	_gettingSFXVersion = true;
	GameToolbox::executeHttpRequest(generateCustomContentURL("/sfx/sfxlibrary_version.txt"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// onTryUpdateSFXLibraryCompleted 0x48f6d0
			auto self = MusicDownloadManager::getInstance();
			self->_gettingSFXVersion = false;
			if (!response || !response->isSucceed())
			{
				self->musicActionFailed(3);
				return;
			}
			const std::string body = GameToolbox::getResponse(response).value_or("-1");
			if (std::atoi(body.c_str()) <= self->_sfxLibraryVersion)
				self->musicActionFailed(4);
			else
				self->downloadSFXLibrary();
		});
}

void MusicDownloadManager::downloadSFXLibrary()
{
	if (_customContentURL.empty() || _gettingSFXLibrary)
		return;
	_updatingSFXLibrary = true;
	_gettingSFXLibrary = true;
	GameToolbox::executeHttpRequest(generateCustomContentURL("/sfx/sfxlibrary.dat"), "", ax::network::HttpRequest::Type::GET,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// onDownloadSFXLibraryCompleted 0x48fa90: written, parsed, finished whatever the parse found
			auto self = MusicDownloadManager::getInstance();
			self->_gettingSFXLibrary = false;
			if (!response || !response->isSucceed() || !writeBytes(libraryPath("sfxlibrary.dat"), response))
			{
				self->musicActionFailed(1);
				return;
			}
			self->parseSFXLibrary();
			self->musicActionFinished(1);
		});
}

void MusicDownloadManager::parseSFXLibrary()
{
	_sfxLibraryParsed = true;
	const std::string raw = ax::FileUtils::getInstance()->getStringFromFile(libraryPath("sfxlibrary.dat"));
	std::string text;
	if (raw.empty() || !GameToolbox::gdDecompress(raw, text) || text.empty())
		return;
	const auto sections = split(text, "|");
	if (sections.size() < 2)
		return;
	const auto rows = split(sections[0], ";");
	if (!rows.empty())
	{
		_sfxLibrary.clear();
		_sfxCredits.clear();
		_sfxLibraryLoaded = true;
		_sfxCount = 0;
	}
	// id, name, folder, parent, bytes, duration; entry 1 is the root folder, its name the library version
	for (const std::string& row : rows)
	{
		const auto f = split(row, ",");
		if (f.size() < 6) continue;
		SFXInfo s;
		s.id = toInt(f[0]);
		s.name = f[1];
		s.folder = toInt(f[2]) != 0;
		s.folderID = toInt(f[3]);
		if (s.id == 1)
		{
			_sfxLibraryVersion = toInt(s.name);
			s.name = "Root";
		}
		if (!s.folder)
		{
			s.size = toInt(f[4]);
			s.duration = toInt(f[5]);
			_sfxCount++;
		}
		const int id = s.id, parent = s.folderID;
		_sfxLibrary[id] = std::move(s);
		if (parent > 0)
			if (auto it = _sfxLibrary.find(parent); it != _sfxLibrary.end() && it->second.folder) it->second.children.push_back(id);
	}
	// credits: name, url
	for (const std::string& row : split(sections[1], ";"))
	{
		const auto f = split(row, ",");
		if (f.size() < 2) continue;
		_sfxCredits.emplace_back(f[0], f[1]);
	}
	_sfxChangelog.clear();
	if (sections.size() >= 3 && !sections[2].empty())
		parseChangelog(sections[2], false, _sfxChangelog);
}

// --- MDLM state ---

static std::string statePath()
{
	return ax::FileUtils::getInstance()->getWritablePath() + "MusicState.json";
}

void MusicDownloadManager::loadState()
{
	if (_stateLoaded)
		return;
	_stateLoaded = true;
	const std::string text = GameToolbox::readSaveFile(statePath(), [](const std::string& d) { return nlohmann::json::accept(d); });
	if (text.empty())
		return;
	const auto j = nlohmann::json::parse(text, nullptr, false);
	if (!j.is_object())
		return;
	if (auto sets = j.find("sets"); sets != j.end() && sets->is_object())
		for (auto& [key, v] : sets->items())
			if (v.is_array())
				for (auto& n : v)
					if (n.is_number_integer()) _savedSets[key].insert(n.get<int>());
	if (auto lists = j.find("lists"); lists != j.end() && lists->is_object())
		for (auto& [key, v] : lists->items())
			if (v.is_array())
				for (auto& n : v)
					if (n.is_number_integer()) _savedLists[key].push_back(n.get<int>());
}

std::set<int>& MusicDownloadManager::savedSet(const std::string& key)
{
	loadState();
	return _savedSets[key];
}

std::vector<int>& MusicDownloadManager::savedList(const std::string& key)
{
	loadState();
	return _savedLists[key];
}

void MusicDownloadManager::saveStateSoon()
{
	loadState();
	if (_stateSavePending)
		return;
	_stateSavePending = true;
	ax::Director::getInstance()->postTask([this] {
		_stateSavePending = false;
		nlohmann::json sets = nlohmann::json::object(), lists = nlohmann::json::object();
		for (const auto& [key, v] : _savedSets) sets[key] = std::vector<int>(v.begin(), v.end());
		for (const auto& [key, v] : _savedLists) lists[key] = v;
		GameToolbox::writeSaveFile(statePath(), nlohmann::json{{"sets", sets}, {"lists", lists}}.dump());
	});
}
