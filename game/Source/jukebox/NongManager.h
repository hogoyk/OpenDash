#pragma once

// jukebox/managers/nong_manager.hpp/.cpp: the manifest of every song ID with Jukebox data, read from <save>/manifest at
// start (failed files renamed to <name>.bak), saved per ID, plus the v2 nong_data.json migration (compat/v2.cpp).

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "jukebox/Nong.h"

struct SongInfo;

namespace jukebox
{

class NongManager
{
public:
	static NongManager& get()
	{
		static NongManager instance;
		return instance;
	}
	NongManager(const NongManager&) = delete;
	NongManager& operator=(const NongManager&) = delete;

	// Set by the song path lookups when the song about to play is an active NONG (MusicDownloadManager::pathForSong /
	// GJGameLevel::getAudioFileName hooks); its start offset is added when the music starts / seeks (FMODAudioEngine hook)
	std::optional<Nongs*> m_currentlyPreparingNong;

	bool init();
	bool initialized() const { return m_initialized; }

	std::filesystem::path baseManifestPath();
	std::filesystem::path baseNongsPath();

	bool hasSongID(int id) const;
	// obj: the song's info (name / artist), nullptr = unknown
	Result<Nongs*> initSongID(const SongInfo* obj, int id, bool robtop);
	// Adjusts a song ID with respect to RobTop songs (official track n -> -(n + 1))
	int adjustSongID(int id, bool robtop);
	int getCurrentManifestVersion() const { return m_manifest.m_version; }
	int getStoredIDCount() const { return (int)m_manifest.m_nongs.size(); }
	std::optional<Nongs*> getNongs(int songID);
	std::vector<std::string> getVerifiedNongsForLevel(int levelID, std::vector<int> songIDs);
	bool isNongVerifiedForLevelSong(int levelID, int songID, std::string_view uniqueID);
	// x.xxMB of a file (1024-based), "N/A" when it cannot be read
	std::string getFormattedSize(const std::filesystem::path& path);
	// the total size of a level's songs and SFX as x.xxMB (1000-based), delivered on the main thread later
	void getMultiAssetSizes(std::string songs, std::string sfx, std::function<void(std::string)> done);
	void refetchDefault(int songID);
	Result<> addNongs(Nongs&& nongs);
	Result<> setActiveSong(int gdSongID, std::string uniqueID);
	Result<> deleteSong(int gdSongID, std::string uniqueID);
	Result<> deleteSongAudio(int gdSongID, std::string uniqueID);
	Result<> deleteAllSongs(int gdSongID);
	std::filesystem::path generateSongFilePath(const std::string& extension, std::optional<std::string> filename = std::nullopt);

	// OpenDash: the start offset (ms) of the NONG whose file is `path`, when that is the active song of its ID
	int startOffsetForPath(const std::string& path);

private:
	NongManager() = default;
	Result<> saveNongs(std::optional<int> saveID = std::nullopt);
	Result<std::unique_ptr<Nongs>> loadNongsFromPath(const std::filesystem::path& path);
	Result<> migrateV2();

	Manifest m_manifest;
	bool m_initialized = false;
};

}  // namespace jukebox
