#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ax::network
{
	class Downloader;
	class DownloadTask;
}

// GD 2.2 GJLinkObject (Android 2.2091 MusicDownloadManager::linkRowString 0x95fad8 / parseLinkRows 0x962350): a song or artist
// link - +0 id, +4 type (linkTypeForURL), +8 title (empty: linkTitleForType of the type), +0x20 url
struct GJLinkObject
{
	int id = 0;
	int type = 0;
	std::string title;
	std::string url;
	std::string getTitle() const;   // GJLinkObject::getTitle (0x95e3b4)
};
// GD SongInfoObject (gd-ida-decomp.cpp:397300): one "~|~" key/value record from getGJSongInfo / getGJLevels21.
struct SongInfo
{
	int songID = 0;              // 1
	std::string songName;        // 2
	int artistID = 0;            // 3
	std::string artistName;      // 4
	float fileSize = 0.f;        // 5 (MB)
	std::string youtubeVideo;    // 6
	std::string youtubeChannel;  // 7
	std::string songURL;         // 10, url-decoded; "" when the server sent "-" (length <= 1)
	int nongType = 0;            // 11
	std::string extraArtists;    // 12
	bool isNew = false;          // 13
	int newType = 0;             // 14
	bool fromSongInfo = false;   // +305: came from getGJSongInfo (authoritative URL)
	std::string songLinks;       // 17 (2.2 SongInfoObject::setSongLinks): ';'-separated link rows (parseLinkRows)
	std::string artistLinks;     // 18 (setArtistLinks)
	std::string artistNamePairs; // 15 (+0x1f8): "id,name,id,name..." for extra artists outside the library

	// music library fields (parseMusicLibrary 0x48cf00; 2.2091 SongInfoObject offsets)
	int libraryType = 0;         // +0x1b0 library field 6: 1 NCS, 2 Chompo (CustomSongWidget's "ncs" / "chompo" logo)
	int duration = 0;            // +0x1e0 field 4, seconds
	int bpm = 0;                 // +0x1e4 ("BPM: %i" in CustomSongWidget when > 0; neither the library nor getGJSongInfo sets it)
	int libraryField11 = 0;      // +0x1f0 field 11
	bool isLibrary = false;      // came from musiclibrary.dat (also sets fromSongInfo, +0x1d9)
	std::set<int> tags;          // +0x2c8 addTags 0x497150: '.'-separated ids > 0 (field 5)
	std::vector<GJLinkObject> extraLinks;   // +0x298 links added by the library (sub_1404969b0)

	// SongInfoObject::getExtraArtistCount 0x496750: the extra artist ids ('.'-separated `extraArtists`, updateArtists 0x496120),
	// less one when 10004636 is among them
	int getExtraArtistCount() const;
	// SongInfoObject::getTagsString 0x497380: the tag names (MusicDownloadManager's tag table) joined by ", "; short: the first 4
	// and " +N" for the rest
	std::string getTagsString(bool shortTags) const;
	// SongInfoObject::containsTag
	bool containsTag(int tag) const { return tags.contains(tag); }
	// lower-case name / artist (+0x318 / +0x338), what the library search compares
	std::string lowerName() const;
	std::string lowerArtist() const;

	static SongInfo parse(std::string_view str);
};

namespace gdlinks
{
// MusicDownloadManager::linkTitleForType (0x95d95c): 1 YouTube .. 14 Itch.io, else "Link"
std::string linkTitleForType(int type);
// MusicDownloadManager::linkTypeForURL (0x969e18): the host (after "://", before the first '/', lower case, "www." dropped)
int linkTypeForURL(const std::string& url);
// MusicDownloadManager::parseLinkRows (0x962350): rows split by ';', fields by ','  - id, type, url-encoded title, url-encoded
// url; rows with fewer than 4 fields or an empty url are skipped
void parseLinkRows(const std::string& str, std::vector<GJLinkObject>& out);
// SongInfoObject::getSongLinks (0x962d7c): the links, plus a Newgrounds link (type 2) for an NG id without one
std::vector<GJLinkObject> songLinks(const SongInfo& s);
// SongInfoObject::getArtistLinks (0x96358c): below the library ids the artist links as stored
std::vector<GJLinkObject> artistLinks(const SongInfo& s);
}

// MusicArtistObject (sub_140498e50): an artist of the music library (+0x1c8 dictionary)
struct MusicArtist
{
	int id = 0;
	std::string name;
	std::vector<GJLinkObject> links;   // (+0x48) url / YouTube channel (old format) or section 6 rows
};

// MusicChangelogEntry / MusicChangelogLine (parseMusicLibrary section 4, base64URL, '$'-separated): "a,b,c:line;line" with
// line = "f0~text~f2" (music) - the SFX changelog (SFXChangelogEntry, section 2 of sfxlibrary.dat) has "name~url" lines
struct LibraryChangelogLine
{
	int value0 = 0;     // MusicChangelogLine +0x38 (field 0) / unused for SFX
	std::string text;   // MusicChangelogLine +0x40 (field 1) / CCURLObject first field (SFX)
	int value2 = 0;     // MusicChangelogLine +0x3c (field 2)
	std::string url;    // CCURLObject second field (SFX)
};
struct LibraryChangelogEntry
{
	int value0 = 0, value1 = 0, value2 = 0;   // +0x38 / +0x3c / +0x40: the three ints of "a,b,c"
	std::vector<LibraryChangelogLine> lines;  // +0x48
};

// SFXInfoObject / SFXFolderObject (parseSFXLibrary 0x48fc30): one entry of sfxlibrary.dat
struct SFXInfo
{
	int id = 0;            // +0x38
	int folderID = 0;      // +0x3c (the parent folder)
	int size = 0;          // +0x40 bytes
	int duration = 0;      // +0x44
	bool folder = false;   // +0x48
	std::string name;      // +0x50 (the root folder, id 1, is renamed "Root")
	std::vector<int> children;   // SFXFolderObject's array: the entries whose parent is this folder, in file order
	std::string lowerName() const;   // SFXInfoObject::getLowerCaseName
};

// GD 2.209 news (MusicDownloadManager +0x3a8 vector, parsed by FUN_14048ef80 @0x48ef80 from <writable>/news/news.dat):
// one record per news page (0x60 bytes) holding its items (0x78 bytes each)
struct GJNewsItem
{
	int type = 0;          // +0x00: 0 text, 1 image, 2 link button
	std::string text;      // +0x08: text (0) / button label (2), base64URL-decoded
	std::string file;      // +0x28: image file name (1), downloaded to <writable>/news/<file>
	int width = 0;         // +0x48: image size (1)
	int height = 0;        // +0x4c
	bool youtube = false;  // +0x50: the image is a video (play button, "Open YouTube")
	std::string url;       // +0x58: link of an image (1) or a button (2), decoded
};
struct GJNewsEntry
{
	int id = 0;                     // +0x00: key 1
	std::string date;               // +0x08: key 2, decoded
	std::string title;              // +0x28: key 3, decoded
	std::vector<GJNewsItem> items;  // +0x48: key 4, '~' separated, at most 10
};

// GD MusicDownloadManager: song info cache, getGJSongInfo.php, song downloads (Newgrounds, or library ids > 10000000
// from the custom content CDN with a BunnyCDN token, :392659), pathForSong (:394118).
class MusicDownloadManager
{
public:
	static MusicDownloadManager* getInstance();

	struct Listener
	{
		std::function<void(const SongInfo&)> infoLoaded;
		std::function<void(int songID, int error)> infoFailed;
		std::function<void(int songID, float progress)> progress;
		std::function<void(int songID)> downloadFinished;
		std::function<void(int songID, int error)> downloadFailed;
		// a sound effect downloadSFX started finished / failed (downloadSFXFinished / downloadSFXFailed)
		std::function<void(int sfxID)> sfxFinished;
		std::function<void(int sfxID)> sfxFailed;
		// GD MusicDownloadDelegate::musicActionFinished(11) after news.dat was downloaded and parsed (FUN_14048eb90)
		std::function<void()> newsLoaded;
		// musicActionFailed: 9 news_version.txt failed, 10 no newer news, 11 news.dat failed
		std::function<void(int code)> newsFailed;
		// a news image finished / failed (FUN_1404906f0 -> delegate slots 0x50 / FUN_140490f40)
		std::function<void(const std::string& file)> newsImageFinished;
		std::function<void(const std::string& file)> newsImageFailed;
		// MusicDownloadDelegate::musicActionFinished / musicActionFailed (GJMusicAction): 1 SFX library downloaded, 2 custom
		// content URL, 3 / 4 SFX library version check failed / not newer, 5 / 6 music library version check failed / not
		// newer, 7 music library downloaded (9..11 are the news codes above)
		std::function<void(int action)> musicActionFinished;
		std::function<void(int action)> musicActionFailed;
		// MusicDownloadDelegate::songStateChanged (MusicDownloadManager::songStateChanged 0x4828f0): playback / selection changed
		std::function<void()> songStateChanged;
	};
	void addListener(void* owner, Listener l);
	void removeListener(void* owner);

	void storeSongInfo(const SongInfo& info);
	// With Jukebox (hooks/music_download_manager.cpp getSongInfoObject): the stored object takes the name / artist of the
	// song ID's active NONG, except while getGJSongInfo's answer is handed out (overrideSongInfo)
	const SongInfo* getSongInfoObject(int songID) const;
	// MusicDownloadManager::clearSong: forget the stored info (Jukebox's "fix default" refetches it)
	void clearSong(int songID) { _songs.erase(songID); _displaySongs.erase(songID); saveSongInfosSoon(); }

	// getSongInfo(id, force): uses the cache unless force and the cached object didn't come from
	// getGJSongInfo; otherwise POSTs getGJSongInfo.php.
	void getSongInfo(int songID, bool force);
	void downloadSong(int songID);
	bool isDownloadingSong(int songID) const { return _activeDownloads.contains(songID); }
	// 0..100 while downloading, -1 when no download runs (getDownloadProgress)
	float getDownloadProgress(int songID) const;
	// stopDownload: aborts it and reports error 3 ("Download canceled.")
	void stopDownload(int songID);
	void deleteSong(int songID);

	static bool isLibrarySong(int songID) { return songID > 10000000; }
	std::string pathForSong(int songID) const;
	// MusicDownloadManager::pathForSFX (:33f530): <writable>/sfx/s<id>.ogg (shipped ones in Resources/sfx)
	std::string pathForSFX(int sfxID) const;
	// The SFX file, or "" when this build does not have it (GD downloads it, then plays).
	std::string existingSFXPath(int sfxID) const;
	// The downloaded file, or "" when missing; also reuses real GD's copy (%LOCALAPPDATA%/GeometryDash/<id>.mp3).
	std::string existingSongPath(int songID) const;
	bool isSongDownloaded(int songID) const { return !existingSongPath(songID).empty(); }
	bool isSFXDownloaded(int sfxID) const { return !existingSFXPath(sfxID).empty(); }
	// Downloads a missing sound effect ("/sfx/s<id>.ogg" on the custom content server); no-op if present or pending.
	void downloadSFX(int sfxID);

	// GD 2.209 news. FUN_14048e530 (@0x48e530): unless Offline (gv 0219): load news.dat once, then (once per session) GET
	// "/news/news_version.txt" from the custom content server, fetching its URL first when unknown (+0x3ca)
	void checkNews();
	// FUN_14048ef80 (@0x48ef80): parses <writable>/news/news.dat into getNews()
	void loadNews();
	const std::vector<GJNewsEntry>& getNews() const { return _news; }
	int newsVersion() const { return _newsVersion; }     // +0x3c0: header field 0
	int latestNewsID() const { return _latestNewsID; }   // +0x3c4: header field 1
	// +0x3c9: news.dat was read from disk this session; +0x3c8: news_version.txt was requested this session
	bool newsLoadedFromDisk() const { return _newsLoaded; }
	void markNewsLoadedFromDisk() { _newsLoaded = true; }
	void resetNewsChecked() { _newsChecked = false; }
	// FUN_140490240 (@0x490240): <writable>/news/<file>; FUN_140490320: that file exists
	std::string pathForNewsImage(const std::string& file) const;
	bool isNewsImageDownloaded(const std::string& file) const;
	// FUN_140490460 (@0x490460): GET "/news/<file>" into pathForNewsImage unless "news_<file>" is already active
	void downloadNewsImage(const std::string& file);

	// --- music library (musiclibrary.dat on the custom content server) ---
	// tryUpdateMusicLibrary 0x48c6b0: GET "/music/musiclibrary_version_02.txt"; a version above musicLibraryVersion() downloads
	// the library (downloadMusicLibrary 0x48ca90: "/music/musiclibrary_02.dat" saved as <songs folder>/musiclibrary.dat), else
	// action 6 fails; 5 = the request failed, 7 = downloaded (finished when the parse found songs)
	void tryUpdateMusicLibrary();
	void downloadMusicLibrary();
	// sub_14048cf00: parses <songs folder>/musiclibrary.dat (ZipUtils::decompressString2, '|' sections: version, artists, songs,
	// tags, changelog, song links, artist links)
	void parseMusicLibrary();
	bool isMusicLibraryLoaded() const { return _musicLibraryLoaded; }   // +0x1c0 dictionary exists
	const std::map<int, SongInfo>& musicLibrary() const { return _library; }             // +0x1c0
	const std::map<int, MusicArtist>& musicArtists() const { return _artists; }          // +0x1c8
	const std::map<int, std::string>& musicTags() const { return _musicTags; }           // +0x1d8 (first letter upper case)
	const std::vector<LibraryChangelogEntry>& musicChangelog() const { return _musicChangelog; }   // +0x1d0
	int musicLibraryVersion() const { return _musicLibraryVersion; }   // +0x1f8
	int musicLibrarySongCount() const { return _musicSongCount; }      // +0x1fc
	int musicLibraryNCSCount() const { return _musicNCSCount; }        // +0x200: songs with library type 1
	bool isUpdatingLibrary() const { return _updatingLibrary; }        // +0x204 (set by both library requests)
	const MusicArtist* getArtist(int artistID) const;

	// --- SFX library (sfxlibrary.dat) ---
	// tryUpdateSFXLibrary 0x48f410 / downloadSFXLibrary 0x48f820: "/sfx/sfxlibrary_version.txt", "/sfx/sfxlibrary.dat" saved as
	// <sfx folder>/sfxlibrary.dat; actions 3 (failed) / 4 (not newer) / 1 (downloaded)
	void tryUpdateSFXLibrary();
	void downloadSFXLibrary();
	void parseSFXLibrary();   // 0x48fc30
	bool isSFXLibraryLoaded() const { return _sfxLibraryLoaded; }      // +0x198 dictionary exists
	const std::map<int, SFXInfo>& sfxLibrary() const { return _sfxLibrary; }   // +0x198 (folders and files by id)
	const SFXInfo* getSFXObject(int id) const;
	// +0x1a0: the credits (CCURLObject name, url)
	const std::vector<std::pair<std::string, std::string>>& sfxCredits() const { return _sfxCredits; }
	const std::vector<LibraryChangelogEntry>& sfxChangelog() const { return _sfxChangelog; }   // +0x1a8
	int sfxLibraryVersion() const { return _sfxLibraryVersion; }   // +0x1b0: the name of entry 1
	int sfxLibraryCount() const { return _sfxCount; }              // +0x1b4
	bool isUpdatingSFXLibrary() const { return _updatingSFXLibrary; }   // +0x1b8

	// getCustomContentURL 0x48b630 (action 2 when it arrives); +0x170 the URL ("" until known)
	void getCustomContentURL() { requestCustomContentURL(); }
	bool hasCustomContentURL() const { return !_customContentURL.empty(); }
	// isRunningActionForSongID 0x482870: a download ("d_<id>") of the song is active
	bool isRunningActionForSongID(int songID) const { return isDownloadingSong(songID); }
	// MusicDownloadManager::songStateChanged 0x4828f0: every delegate's songStateChanged
	void songStateChanged();

	// GD's MDLM_004..MDLM_011 save keys (sub_14048a970 / sub_14048af10). OpenDash keeps them in <writable>/MusicState.json as int
	// lists. MDLM_005 (+0x308) is the set of favourite library songs (CustomSongWidget's heart).
	std::set<int>& savedSet(const std::string& key);
	std::vector<int>& savedList(const std::string& key);
	void saveStateSoon();
	bool isFavoriteSong(int songID) { return savedSet("MDLM_005").contains(songID); }

private:
	void musicActionFinished(int action);   // 0x494030
	void musicActionFailed(int action);     // 0x4940b0
	void loadState();
	void downloadNews();   // FUN_14048e950 (@0x48e950): GET "/news/news.dat"
	void onNewsDownloaded(const std::string& data);   // FUN_14048eb90 (@0x48eb90)
	void newsFailed(int code);
	// getCustomContentURL.php (MusicDownloadManager::getCustomContentURL); onGetCustomContentURLCompleted (0x4886d0)
	// resumes the waiting library songs, sound effects and (+0x3ca) the news check
	void requestCustomContentURL();
	std::string newsDir() const;   // FUN_1404901c0 (@0x4901c0): <writable>/news/, created
	void startDownload(int songID, const std::string& url);
	void downloadCustomSong(int songID);
	std::string generateCustomContentURL(const std::string& path) const;

	std::map<int, SongInfo> _songs;
	// what getSongInfoObject hands out: the stored object with Jukebox's active NONG names
	mutable std::map<int, SongInfo> _displaySongs;
	// GD saves song objects in "MDLM_001"; OpenDash keeps them in <writable>/SongInfo.json
	void loadSongInfos();
	void saveSongInfosSoon();
	bool _songInfoSavePending = false;
	bool _overrideSongInfo = false;   // Jukebox: JBMusicDownloadManager m_fields->overrideSongInfo
	std::map<void*, Listener> _listeners;
	std::set<int> _activeInfo;
	std::map<int, float> _activeDownloads;
	std::set<int> _pendingLibrary;
	std::set<int> _pendingSFX;   // waiting for the custom content URL
	std::set<int> _sfxRequested; // downloads started this session (each id once)
	std::string _customContentURL;
	bool _gettingContentURL = false;
	std::vector<GJNewsEntry> _news;   // +0x3a8
	int _newsVersion = 0;             // +0x3c0
	int _latestNewsID = 0;            // +0x3c4
	bool _newsChecked = false;        // +0x3c8
	bool _newsLoaded = false;         // +0x3c9
	bool _checkNewsOnURL = false;     // +0x3ca
	bool _gettingNewsVersion = false; // the "v_news" request is active (+0x148 dictionary)
	bool _gettingNews = false;        // "dl_news"
	std::set<std::string> _newsImageDownloads;   // "news_<file>" (addDLToActive)
	// music / SFX library
	std::map<int, SongInfo> _library;
	std::map<int, MusicArtist> _artists;
	std::map<int, std::string> _musicTags;
	std::vector<LibraryChangelogEntry> _musicChangelog;
	int _musicLibraryVersion = 0, _musicSongCount = 0, _musicNCSCount = 0;
	bool _musicLibraryLoaded = false, _musicLibraryParsed = false, _updatingLibrary = false;
	bool _gettingLibraryVersion = false, _gettingLibrary = false;   // "v_music_library" / "dl_music_library" active
	std::map<int, SFXInfo> _sfxLibrary;
	std::vector<std::pair<std::string, std::string>> _sfxCredits;
	std::vector<LibraryChangelogEntry> _sfxChangelog;
	int _sfxLibraryVersion = 0, _sfxCount = 0;
	bool _sfxLibraryLoaded = false, _sfxLibraryParsed = false, _updatingSFXLibrary = false;
	bool _gettingSFXVersion = false, _gettingSFXLibrary = false;    // "v_sfx_l" / "dl_sfx_l"
	std::map<std::string, std::set<int>> _savedSets;
	std::map<std::string, std::vector<int>> _savedLists;
	bool _stateLoaded = false, _stateSavePending = false;
	std::unique_ptr<ax::network::Downloader> _downloader;
	std::map<int, std::shared_ptr<ax::network::DownloadTask>> _tasks;
};
