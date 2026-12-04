#pragma once

// Jukebox's data model (jukebox/nong/nong.hpp, index.hpp, nong_serialize.hpp, index_serialize.hpp): per GD song ID the default song + stored
// local / YouTube / hosted NONGs (one active) + index songs. Manifest files (<save>/manifest/<id>.json) use the mod's exact JSON format.

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "external/json.hpp"

namespace jukebox
{

template <class T = void>
struct Result;

// Result, reduced to what Jukebox uses: a value or an error message
template <class T>
struct Result
{
	std::optional<T> value;
	std::string error;
	static Result ok(T v) { Result r; r.value.emplace(std::move(v)); return r; }
	static Result err(std::string e) { Result r; r.error = std::move(e); return r; }
	bool isOk() const { return value.has_value(); }
	bool isErr() const { return !value.has_value(); }
	T& unwrap() { return *value; }
	const std::string& unwrapErr() const { return error; }
};

template <>
struct Result<void>
{
	bool good = true;
	std::string error;
	static Result ok() { return {}; }
	static Result err(std::string e) { Result r; r.good = false; r.error = std::move(e); return r; }
	bool isOk() const { return good; }
	bool isErr() const { return !good; }
	const std::string& unwrapErr() const { return error; }
};

inline Result<void> Ok() { return Result<void>::ok(); }
inline Result<void> Err(std::string e) { return Result<void>::err(std::move(e)); }

namespace index
{

struct IndexSongMetadata;

struct IndexSource
{
	std::string m_url;
	bool m_userAdded = false;
	bool m_enabled = true;
	bool operator==(const IndexSource& o) const { return m_url == o.m_url && m_userAdded == o.m_userAdded && m_enabled == o.m_enabled; }
};

struct IndexMetadata
{
	struct Links
	{
		std::optional<std::string> m_discord;
	};
	struct Features
	{
		struct RequestParams
		{
			std::string m_url;
			bool m_params = false;
		};
		enum class SupportedSongType { LOCAL, YOUTUBE, HOSTED };
		struct Submit
		{
			std::optional<RequestParams> m_requestParams;
			std::optional<std::string> m_preSubmitMessage;
			std::unordered_map<SupportedSongType, bool> m_supportedSongTypes = {
				{SupportedSongType::LOCAL, false},
				{SupportedSongType::YOUTUBE, false},
				{SupportedSongType::HOSTED, false},
			};
		};
		struct Report
		{
			std::optional<RequestParams> m_requestParams;
		};
		std::optional<Submit> m_submit;
		std::optional<Report> m_report;
	};
	struct Songs
	{
		std::vector<std::unique_ptr<IndexSongMetadata>> m_youtube;
		std::vector<std::unique_ptr<IndexSongMetadata>> m_hosted;
	};

	int m_manifest = 0;
	std::string m_url;
	std::string m_id;
	std::string m_name;
	std::optional<std::string> m_description;
	std::optional<int> m_lastUpdate;
	Links m_links;
	Features m_features;
	Songs m_songs;

	// matjson::Serialize<IndexMetadata>::fromJson
	static Result<std::unique_ptr<IndexMetadata>> fromJson(const nlohmann::json& value);
};

struct IndexSongMetadata
{
	std::string uniqueID;
	std::string name;
	std::string artist;
	std::optional<std::string> url;
	std::optional<std::string> ytId;
	std::vector<int> songIDs;
	std::vector<int> verifiedLevelIDs;
	int startOffset = 0;
	IndexMetadata* parentID = nullptr;

	// matjson::Serialize<IndexSongMetadata>::fromJson
	static Result<IndexSongMetadata> fromJson(const nlohmann::json& value);
};

}  // namespace index

struct SongMetadata
{
	int gdID = 0;
	std::string uniqueID;
	std::string name;
	std::string artist;
	std::optional<std::string> level;
	int startOffset = 0;

	SongMetadata(int gdID, std::string uniqueID, std::string name, std::string artist, std::optional<std::string> level = std::nullopt,
				 int offset = 0)
		: gdID(gdID), uniqueID(std::move(uniqueID)), name(std::move(name)), artist(std::move(artist)), level(std::move(level)), startOffset(offset)
	{
	}
	bool operator==(const SongMetadata& o) const
	{
		return gdID == o.gdID && uniqueID == o.uniqueID && name == o.name && artist == o.artist && level == o.level &&
			   startOffset == o.startOffset;
	}
};

enum class NongType { LOCAL, YOUTUBE, HOSTED };

class Song
{
public:
	virtual ~Song() = default;
	virtual NongType type() const = 0;
	SongMetadata* metadata() const { return m_metadata.get(); }
	virtual std::optional<std::string> indexID() const { return m_indexID; }
	virtual void setIndexID(const std::string& id) { m_indexID = id; }
	// For local songs, this will always have a value, otherwise do check
	std::optional<std::filesystem::path> path() const { return m_path; }
	void setPath(std::filesystem::path p) { m_path = std::move(p); }

protected:
	Song(SongMetadata&& metadata, std::optional<std::string> indexID, std::optional<std::filesystem::path> path)
		: m_metadata(std::make_unique<SongMetadata>(std::move(metadata))), m_indexID(std::move(indexID)), m_path(std::move(path))
	{
	}
	Song(const Song& o) : m_metadata(std::make_unique<SongMetadata>(*o.m_metadata)), m_indexID(o.m_indexID), m_path(o.m_path) {}
	std::unique_ptr<SongMetadata> m_metadata;
	std::optional<std::string> m_indexID;
	std::optional<std::filesystem::path> m_path;
};

class LocalSong final : public Song
{
public:
	LocalSong(SongMetadata&& metadata, const std::filesystem::path& path) : Song(std::move(metadata), std::nullopt, path) {}
	LocalSong(const LocalSong& o) : Song(o) {}
	NongType type() const override { return NongType::LOCAL; }
	std::optional<std::string> indexID() const override { return std::nullopt; }
	void setIndexID(const std::string&) override {}

	static LocalSong createUnknown(int songID);

	static Result<LocalSong> fromJson(const nlohmann::json& value, int songID);
	nlohmann::json toJson() const;
};

class YTSong final : public Song
{
public:
	YTSong(SongMetadata&& metadata, std::string youtubeID, std::optional<std::string> indexID,
		   std::optional<std::filesystem::path> path = std::nullopt)
		: Song(std::move(metadata), std::move(indexID), std::move(path)), m_youtubeID(std::move(youtubeID))
	{
	}
	YTSong(const YTSong& o) : Song(o), m_youtubeID(o.m_youtubeID) {}
	NongType type() const override { return NongType::YOUTUBE; }
	std::string youtubeID() const { return m_youtubeID; }

	static Result<YTSong> fromJson(const nlohmann::json& value, int songID);
	nlohmann::json toJson() const;

private:
	std::string m_youtubeID;
};

class HostedSong final : public Song
{
public:
	HostedSong(SongMetadata&& metadata, std::string url, std::optional<std::string> indexID,
			   std::optional<std::filesystem::path> path = std::nullopt)
		: Song(std::move(metadata), std::move(indexID), std::move(path)), m_url(std::move(url))
	{
	}
	HostedSong(const HostedSong& o) : Song(o), m_url(o.m_url) {}
	NongType type() const override { return NongType::HOSTED; }
	std::string url() const { return m_url; }

	static Result<HostedSong> fromJson(const nlohmann::json& value, int songID);
	nlohmann::json toJson() const;

private:
	std::string m_url;
};

class Nongs final
{
public:
	Nongs(int songID, LocalSong&& defaultSong);
	explicit Nongs(int songID);
	Nongs(const Nongs&) = delete;
	Nongs& operator=(const Nongs&) = delete;

	int songID() const { return m_songID; }
	LocalSong* defaultSong() const { return m_default.get(); }
	Song* active() const { return m_active; }
	bool isDefaultActive() const;

	Result<> commit();
	// Err if there is no NONG with the given unique id for the song ID
	Result<> setActive(const std::string& uniqueID);
	Result<> merge(Nongs&& other);
	// Remove all custom nongs and set the default song as active
	Result<> deleteAllSongs();
	Result<> deleteSong(const std::string& uniqueID, bool audio = true);
	Result<> deleteSongAudio(const std::string& uniqueID);
	std::optional<Song*> findSong(const std::string& uniqueID) const;

	std::vector<std::unique_ptr<LocalSong>>& locals() { return m_locals; }
	std::vector<std::unique_ptr<YTSong>>& youtube() { return m_youtube; }
	std::vector<std::unique_ptr<HostedSong>>& hosted() { return m_hosted; }
	std::vector<index::IndexSongMetadata*>& indexSongs() { return m_indexSongs; }

	Result<LocalSong*> add(LocalSong&& song);
	Result<YTSong*> add(YTSong&& song);
	Result<HostedSong*> add(HostedSong&& song);
	Result<> replaceSong(const std::string& id, LocalSong&& song);
	Result<> replaceSong(const std::string& id, YTSong&& song);
	Result<> replaceSong(const std::string& id, HostedSong&& song);

	Result<> registerIndexSong(index::IndexSongMetadata* song);

	nlohmann::json toJson();
	static Result<std::unique_ptr<Nongs>> fromJson(const nlohmann::json& value, int songID);

private:
	Result<> canSetActive(const std::string& uniqueID, const std::filesystem::path& path) const;
	std::optional<LocalSong*> getLocalFromID(const std::string& uniqueID) const;
	std::optional<YTSong*> getYTFromID(const std::string& uniqueID) const;
	std::optional<HostedSong*> getHostedFromID(const std::string& uniqueID) const;
	void deletePath(const std::optional<std::filesystem::path>& path);
	template <class S>
	Result<> replaceSongImpl(const std::string& id, S&& song);

	int m_songID = 0;
	Song* m_active = nullptr;
	std::unique_ptr<LocalSong> m_default;
	std::vector<std::unique_ptr<LocalSong>> m_locals;
	std::vector<std::unique_ptr<YTSong>> m_youtube;
	std::vector<std::unique_ptr<HostedSong>> m_hosted;
	std::vector<index::IndexSongMetadata*> m_indexSongs;
};

struct Manifest
{
	static constexpr int s_latestVersion = 4;
	int m_version = s_latestVersion;
	std::unordered_map<int, std::unique_ptr<Nongs>> m_nongs;
};

}  // namespace jukebox
