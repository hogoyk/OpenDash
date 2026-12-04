#include "jukebox/Nong.h"

#include <fmt/format.h>

#include <algorithm>
#include <system_error>

#include "MusicDownloadManager.h"
#include "jukebox/JBEvents.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace jukebox
{

// ---------------------------------------------------------------------------------------------------------------------
// json helpers: matjson's value["key"].asString() etc. (a missing key reads as null)

static const json& at(const json& v, const char* key)
{
	static const json null;
	if (!v.is_object())
		return null;
	auto it = v.find(key);
	return it == v.end() ? null : *it;
}

static std::optional<std::string> optString(const json& v, const char* key)
{
	const json& j = at(v, key);
	return j.is_string() ? std::optional(j.get<std::string>()) : std::nullopt;
}

static std::optional<long long> optInt(const json& v, const char* key)
{
	const json& j = at(v, key);
	return j.is_number_integer() ? std::optional(j.get<long long>()) : std::nullopt;
}

// matjson::Serialize<SongMetadata>::fromJson
static Result<SongMetadata> metadataFromJson(const json& value, int songID)
{
	if (!at(value, "name").is_string())
		return Result<SongMetadata>::err("Invalid JSON key name");
	if (!at(value, "artist").is_string())
		return Result<SongMetadata>::err("Invalid JSON key artist");
	if (!at(value, "unique_id").is_string())
		return Result<SongMetadata>::err("Invalid JSON key artist");
	return Result<SongMetadata>::ok(SongMetadata{songID, at(value, "unique_id").get<std::string>(), at(value, "name").get<std::string>(),
												 at(value, "artist").get<std::string>(), optString(value, "level"),
												 static_cast<int>(optInt(value, "offset").value_or(0))});
}

// ---------------------------------------------------------------------------------------------------------------------
// songs

LocalSong LocalSong::createUnknown(int songID)
{
	return LocalSong{SongMetadata{songID, random_string(16), "Unknown", ""}, stringToPath(MusicDownloadManager::getInstance()->pathForSong(songID))};
}

Result<LocalSong> LocalSong::fromJson(const json& value, int songID)
{
	auto meta = metadataFromJson(value, songID);
	if (meta.isErr())
		return Result<LocalSong>::err(fmt::format("Local Song {} is invalid. Reason: {}", value.dump(), meta.unwrapErr()));
	if (at(value, "filename").is_string())
	{
		const fs::path path = NongManager::get().baseNongsPath() / stringToPath(at(value, "filename").get<std::string>());
		return Result<LocalSong>::ok(LocalSong{std::move(meta.unwrap()), path});
	}
	if (!at(value, "path").is_string())
		return Result<LocalSong>::err(fmt::format("Local Song {} is invalid. Reason: invalid path", value.dump()));
	return Result<LocalSong>::ok(LocalSong{std::move(meta.unwrap()), stringToPath(at(value, "path").get<std::string>())});
}

json LocalSong::toJson() const
{
	json ret = {
		{"name", metadata()->name},
		{"unique_id", metadata()->uniqueID},
		{"artist", metadata()->artist},
		{"filename", pathToString(path()->filename())},
		{"path", pathToString(path().value())},
		{"offset", metadata()->startOffset},
	};
	if (metadata()->level.has_value())
		ret["level"] = metadata()->level.value();
	return ret;
}

Result<YTSong> YTSong::fromJson(const json& value, int songID)
{
	auto meta = metadataFromJson(value, songID);
	if (meta.isErr())
		return Result<YTSong>::err(fmt::format("YouTube song {} is invalid. Reason: {}", value.dump(), meta.unwrapErr()));
	if (!at(value, "path").is_string())
		return Result<YTSong>::err(fmt::format("YouTube song {} is invalid. Reason: invalid path", value.dump()));
	if (!at(value, "youtube_id").is_string())
		return Result<YTSong>::err(fmt::format("YouTube song {} is invalid. Reason: invalid youtube ID", value.dump()));
	return Result<YTSong>::ok(YTSong{std::move(meta.unwrap()), at(value, "youtube_id").get<std::string>(), optString(value, "index_id"),
									 stringToPath(at(value, "path").get<std::string>())});
}

json YTSong::toJson() const
{
	json ret = {{"name", metadata()->name},
				{"unique_id", metadata()->uniqueID},
				{"artist", metadata()->artist},
				{"path", pathToString(path().value())},
				{"offset", metadata()->startOffset},
				{"youtube_id", youtubeID()}};
	if (indexID().has_value())
		ret["index_id"] = indexID().value();
	if (metadata()->level.has_value())
		ret["level"] = metadata()->level.value();
	return ret;
}

Result<HostedSong> HostedSong::fromJson(const json& value, int songID)
{
	auto meta = metadataFromJson(value, songID);
	if (meta.isErr())
		return Result<HostedSong>::err(fmt::format("Hosted song {} is invalid. Reason: {}", value.dump(), meta.unwrapErr()));
	if (!at(value, "url").is_string())
		return Result<HostedSong>::err(fmt::format("Hosted song {} is invalid. Reason: invalid url", value.dump()));
	const std::string url = at(value, "url").get<std::string>();
	const std::optional<std::string> indexId = optString(value, "index_id");
	if (at(value, "filename").is_string())
	{
		const fs::path path = NongManager::get().baseNongsPath() / stringToPath(at(value, "filename").get<std::string>());
		return Result<HostedSong>::ok(HostedSong{std::move(meta.unwrap()), url, indexId, path});
	}
	if (!at(value, "path").is_string())
		return Result<HostedSong>::err(fmt::format("Hosted song {} is invalid. Reason: invalid path", value.dump()));
	return Result<HostedSong>::ok(HostedSong{std::move(meta.unwrap()), url, indexId, stringToPath(at(value, "path").get<std::string>())});
}

json HostedSong::toJson() const
{
	json ret = {{"name", metadata()->name},
				{"unique_id", metadata()->uniqueID},
				{"artist", metadata()->artist},
				{"path", pathToString(path().value())},
				{"filename", pathToString(path()->filename())},
				{"offset", metadata()->startOffset},
				{"url", url()}};
	if (indexID().has_value())
		ret["index_id"] = indexID().value();
	if (metadata()->level.has_value())
		ret["level"] = metadata()->level.value();
	return ret;
}

// ---------------------------------------------------------------------------------------------------------------------
// Nongs

Nongs::Nongs(int songID, LocalSong&& defaultSong)
	: m_songID(songID), m_default(std::make_unique<LocalSong>(defaultSong))
{
	m_active = m_default.get();
}

Nongs::Nongs(int songID) : Nongs(songID, LocalSong::createUnknown(songID)) {}

bool Nongs::isDefaultActive() const
{
	return m_active->metadata()->uniqueID == m_default->metadata()->uniqueID;
}

void Nongs::deletePath(const std::optional<fs::path>& path)
{
	if (path.has_value() && pathExists(path.value()))
	{
		std::error_code ec;
		fs::remove(path.value(), ec);
		if (ec)
			fprintf(stderr, "[jukebox] Couldn't delete NONG: %s\n", ec.message().c_str());
		syncFs();
	}
}

Result<> Nongs::commit()
{
	const fs::path path = NongManager::get().baseManifestPath() / fmt::format("{}.json", m_songID);
	// Don't save manifest for songs with no nongs
	if (m_locals.empty() && m_youtube.empty() && m_hosted.empty())
	{
		if (pathExists(path))
		{
			std::error_code ec;
			fs::remove(path, ec);
			if (ec)
				return Err(fmt::format("Failed to remove file: {}", ec.message()));
			syncFs();
		}
		return Ok();
	}
	std::string err;
	if (!writeString(path, toJson().dump(), &err))
		return Err(fmt::format("Couldn't write manifest: {}", err));
	return Ok();
}

Result<> Nongs::canSetActive(const std::string& uniqueID, const fs::path& path) const
{
	if (uniqueID == m_default->metadata()->uniqueID)
		return Ok();
	if (!pathExists(path))
		return Err("Song doesn't exist on disk");
	return Ok();
}

Result<> Nongs::setActive(const std::string& uniqueID)
{
	if (auto song = getLocalFromID(uniqueID))
	{
		auto res = canSetActive(uniqueID, song.value()->path().value());
		if (res.isErr())
			return res;
		m_active = song.value();
		if (NongManager::get().initialized())
			event::SongStateChanged::send(this);
		return Ok();
	}
	if (auto song = getYTFromID(uniqueID))
	{
		if (!song.value()->path())
			return Err("Song is not downloaded");
		auto res = canSetActive(uniqueID, song.value()->path().value());
		if (res.isErr())
			return res;
		m_active = song.value();
		if (NongManager::get().initialized())
			event::SongStateChanged::send(this);
		return Ok();
	}
	if (auto song = getHostedFromID(uniqueID))
	{
		if (!song.value()->path())
			return Err("Song is not downloaded");
		auto res = canSetActive(uniqueID, song.value()->path().value());
		if (res.isErr())
			return res;
		m_active = song.value();
		if (NongManager::get().initialized())
			event::SongStateChanged::send(this);
		return Ok();
	}
	return Err("No song found with given path for song ID");
}

Result<> Nongs::merge(Nongs&& other)
{
	if (other.songID() != m_songID)
		return Err("Merging with NONGs of a different song ID");
	for (auto& i : other.locals())
	{
		if (i->path() == other.defaultSong()->path())
			continue;
		m_locals.emplace_back(std::make_unique<LocalSong>(*i));
	}
	for (auto& i : other.youtube())
		m_youtube.emplace_back(std::make_unique<YTSong>(*i));
	for (auto& i : other.hosted())
		m_hosted.emplace_back(std::make_unique<HostedSong>(*i));
	return Ok();
}

Result<> Nongs::deleteAllSongs()
{
	for (auto& local : m_locals)
		deletePath(local->path());
	m_locals.clear();
	for (auto& yt : m_youtube)
		deletePath(yt->path());
	m_youtube.clear();
	for (auto& hosted : m_hosted)
		deletePath(hosted->path());
	m_hosted.clear();
	m_active = m_default.get();
	event::SongStateChanged::send(this);
	return Ok();
}

Result<> Nongs::deleteSong(const std::string& uniqueID, bool audio)
{
	if (m_default->metadata()->uniqueID == uniqueID)
		return Err("Cannot delete default song");
	if (m_active->metadata()->uniqueID == uniqueID)
	{
		auto res = setActive(m_default->metadata()->uniqueID);
		if (res.isErr())
			return Err(fmt::format("Failed to reset active song: {}", res.unwrapErr()));
	}
	auto eraseFrom = [&](auto& list) -> bool {
		for (auto i = list.begin(); i != list.end(); ++i)
		{
			if ((*i)->metadata()->uniqueID != uniqueID)
				continue;
			if (audio)
				deletePath((*i)->path());
			list.erase(i);
			if (NongManager::get().initialized())
				event::NongDeleted::send(m_songID, uniqueID);
			return true;
		}
		return false;
	};
	if (eraseFrom(m_locals) || eraseFrom(m_youtube) || eraseFrom(m_hosted))
		return Ok();
	return Err("No song found with given path for song ID");
}

Result<> Nongs::deleteSongAudio(const std::string& uniqueID)
{
	if (m_default->metadata()->uniqueID == uniqueID)
		return Err("Cannot delete audio of the default song");
	if (m_active->metadata()->uniqueID == uniqueID)
		m_active = m_default.get();
	for (auto& l : m_locals)
		if (l->metadata()->uniqueID == uniqueID)
			return Err("Cannot delete audio of local songs");
	for (auto& i : m_youtube)
		if (i->metadata()->uniqueID == uniqueID)
		{
			deletePath(i->path());
			return Ok();
		}
	for (auto& i : m_hosted)
		if (i->metadata()->uniqueID == uniqueID)
		{
			deletePath(i->path());
			return Ok();
		}
	return Err("No song found with given path for song ID");
}

std::optional<LocalSong*> Nongs::getLocalFromID(const std::string& uniqueID) const
{
	if (m_default->metadata()->uniqueID == uniqueID)
		return m_default.get();
	for (auto& i : m_locals)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	return std::nullopt;
}

std::optional<YTSong*> Nongs::getYTFromID(const std::string& uniqueID) const
{
	for (auto& i : m_youtube)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	return std::nullopt;
}

std::optional<HostedSong*> Nongs::getHostedFromID(const std::string& uniqueID) const
{
	for (auto& i : m_hosted)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	return std::nullopt;
}

std::optional<Song*> Nongs::findSong(const std::string& uniqueID) const
{
	if (m_default->metadata()->uniqueID == uniqueID)
		return m_default.get();
	for (auto& i : m_locals)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	for (auto& i : m_youtube)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	for (auto& i : m_hosted)
		if (i->metadata()->uniqueID == uniqueID)
			return i.get();
	return std::nullopt;
}

template <class S>
Result<> Nongs::replaceSongImpl(const std::string& id, S&& song)
{
	const bool isActive = m_active->metadata()->uniqueID == id;
	auto opt = findSong(id);
	if (!opt)
		return Err(fmt::format("NONG ID {} not found", id));
	const auto prevPath = opt.value()->path();
	const bool deleteAudio = prevPath != song.path();
	if (auto res = deleteSong(id, deleteAudio); res.isErr())
		fprintf(stderr, "[jukebox] Failed to delete song: %s\n", res.unwrapErr().c_str());
	auto added = add(std::move(song));
	if (added.isErr())
		return Err(added.unwrapErr());
	// LocalSong: always re-activated; YouTube / hosted only when downloaded
	bool reactivate = isActive;
	if constexpr (!std::is_same_v<std::decay_t<S>, LocalSong>)
		reactivate = isActive && added.unwrap()->path().has_value();
	if (reactivate)
		if (auto res = setActive(id); res.isErr())
			fprintf(stderr, "[jukebox] Failed to set song as active: %s\n", res.unwrapErr().c_str());
	return Ok();
}

Result<> Nongs::replaceSong(const std::string& id, LocalSong&& song) { return replaceSongImpl(id, std::move(song)); }
Result<> Nongs::replaceSong(const std::string& id, YTSong&& song) { return replaceSongImpl(id, std::move(song)); }
Result<> Nongs::replaceSong(const std::string& id, HostedSong&& song) { return replaceSongImpl(id, std::move(song)); }

Result<LocalSong*> Nongs::add(LocalSong&& song)
{
	for (auto& i : m_locals)
		if (i->metadata() == song.metadata() && i->path() == song.path())
			return Result<LocalSong*>::err(fmt::format("Attempted to add a duplicate song for id {}", song.metadata()->gdID));
	auto ptr = std::make_unique<LocalSong>(song);
	LocalSong* ret = ptr.get();
	m_locals.push_back(std::move(ptr));
	return Result<LocalSong*>::ok(ret);
}

Result<YTSong*> Nongs::add(YTSong&& song)
{
	auto s = std::make_unique<YTSong>(song);
	YTSong* ret = s.get();
	m_youtube.push_back(std::move(s));
	return Result<YTSong*>::ok(ret);
}

Result<HostedSong*> Nongs::add(HostedSong&& song)
{
	for (auto& i : m_hosted)
		if (i->url() == song.url() && i->metadata() == song.metadata())
			return Result<HostedSong*>::err(fmt::format("Attempted to add a duplicate song for id {}", song.metadata()->gdID));
	auto s = std::make_unique<HostedSong>(song);
	HostedSong* ret = s.get();
	m_hosted.push_back(std::move(s));
	return Result<HostedSong*>::ok(ret);
}

Result<> Nongs::registerIndexSong(index::IndexSongMetadata* song)
{
	bool hasSongID = false;
	for (int id : song->songIDs)
		if (id == m_songID)
			hasSongID = true;
	if (!hasSongID)
		return Err(fmt::format("Index song {} doesn't apply for ID {}", song->uniqueID, m_songID));
	for (auto* i : m_indexSongs)
		if (i == song)
			return Err(fmt::format("Song {} already registered for ID {}", song->uniqueID, m_songID));
	m_indexSongs.push_back(song);
	return Ok();
}

// matjson::Serialize<Nongs>::toJson
json Nongs::toJson()
{
	json ret = json::object();
	ret["default"] = m_default->toJson();
	ret["active"] = m_active->metadata()->uniqueID;
	json locals = json::array();
	for (auto& l : m_locals)
		locals.push_back(l->toJson());
	ret["locals"] = locals;
	json youtubes = json::array();
	for (auto& y : m_youtube)
		if (y->path().has_value())
			youtubes.push_back(y->toJson());
	ret["youtube"] = youtubes;
	json hosteds = json::array();
	for (auto& h : m_hosted)
		if (h->path().has_value())
			hosteds.push_back(h->toJson());
	ret["hosted"] = hosteds;
	return ret;
}

// matjson::Serialize<Nongs>::fromJson
Result<std::unique_ptr<Nongs>> Nongs::fromJson(const json& value, int songID)
{
	using R = Result<std::unique_ptr<Nongs>>;
	if (!at(value, "default").is_object())
		return R::err(fmt::format("Invalid nongs object for id {}", songID));
	auto def = LocalSong::fromJson(at(value, "default"), songID);
	if (def.isErr())
		return R::err(fmt::format("Failed to parse default song for ID {}", songID));
	auto nongs = std::make_unique<Nongs>(songID, std::move(def.unwrap()));
	if (at(value, "locals").is_array())
		for (auto& local : at(value, "locals"))
		{
			auto res = LocalSong::fromJson(local, songID);
			if (res.isErr())
			{
				fprintf(stderr, "[jukebox] Failed to load local song: %s\n", res.unwrapErr().c_str());
				continue;
			}
			nongs->locals().push_back(std::make_unique<LocalSong>(res.unwrap()));
		}
	if (at(value, "youtube").is_array())
		for (auto& yt : at(value, "youtube"))
		{
			auto res = YTSong::fromJson(yt, songID);
			if (res.isErr())
			{
				fprintf(stderr, "[jukebox] Failed to load YouTube song: %s\n", res.unwrapErr().c_str());
				continue;
			}
			nongs->youtube().push_back(std::make_unique<YTSong>(res.unwrap()));
		}
	if (at(value, "hosted").is_array())
		for (auto& hosted : at(value, "hosted"))
		{
			auto res = HostedSong::fromJson(hosted, songID);
			if (res.isErr())
			{
				fprintf(stderr, "[jukebox] Failed to load hosted song: %s\n", res.unwrapErr().c_str());
				continue;
			}
			nongs->hosted().push_back(std::make_unique<HostedSong>(res.unwrap()));
		}
	if (!at(value, "active").is_string())
	{
		auto res = nongs->setActive(nongs->defaultSong()->metadata()->uniqueID);
		if (res.isErr())
			return R::err(fmt::format("Failed to set default active song while loading JSON: {}", res.unwrapErr()));
	}
	else
	{
		auto res = nongs->setActive(at(value, "active").get<std::string>());
		if (res.isErr())
		{
			auto fallback = nongs->setActive(nongs->defaultSong()->metadata()->uniqueID);
			if (fallback.isErr())
				return R::err(fmt::format("Failed to set active song from JSON ({}) and failed fallback to default ({})", res.unwrapErr(),
										  fallback.unwrapErr()));
		}
	}
	return R::ok(std::move(nongs));
}

// ---------------------------------------------------------------------------------------------------------------------
// index serialization (index_serialize.hpp)

namespace index
{

static Result<IndexMetadata::Features::RequestParams> requestParamsFromJson(const json& value)
{
	using R = Result<IndexMetadata::Features::RequestParams>;
	if (!at(value, "url").is_string())
		return R::err("not a string");
	if (!at(value, "params").is_boolean())
		return R::err("not a boolean");
	return R::ok({at(value, "url").get<std::string>(), at(value, "params").get<bool>()});
}

static Result<IndexMetadata::Features> featuresFromJson(const json& value)
{
	using R = Result<IndexMetadata::Features>;
	IndexMetadata::Features features;
	if (value.is_object() && value.contains("submit"))
	{
		const json& submitObj = value["submit"];
		IndexMetadata::Features::Submit submit;
		if (submitObj.is_object() && submitObj.contains("preSubmitMessage"))
		{
			if (!submitObj["preSubmitMessage"].is_string())
				return R::err("not a string");
			submit.m_preSubmitMessage = submitObj["preSubmitMessage"].get<std::string>();
		}
		if (submitObj.is_object() && submitObj.contains("supportedSongTypes"))
		{
			for (auto& songType : submitObj["supportedSongTypes"])
			{
				if (!songType.is_string())
					return R::err("not a string");
				const std::string str = songType.get<std::string>();
				if (str == "local") submit.m_supportedSongTypes[IndexMetadata::Features::SupportedSongType::LOCAL] = true;
				else if (str == "youtube") submit.m_supportedSongTypes[IndexMetadata::Features::SupportedSongType::YOUTUBE] = true;
				else if (str == "hosted") submit.m_supportedSongTypes[IndexMetadata::Features::SupportedSongType::HOSTED] = true;
				else return R::err("Invalid supported song type: " + str);
			}
		}
		if (submitObj.is_object() && submitObj.contains("requestParams"))
		{
			auto rp = requestParamsFromJson(submitObj["requestParams"]);
			if (rp.isErr())
				return R::err(rp.unwrapErr());
			submit.m_requestParams = rp.unwrap();
		}
		features.m_submit = std::move(submit);
	}
	if (value.is_object() && value.contains("report"))
	{
		const json& searchObj = value["report"];
		IndexMetadata::Features::Report report;
		if (searchObj.is_object() && searchObj.contains("requestParams"))
		{
			auto rp = requestParamsFromJson(searchObj["requestParams"]);
			if (rp.isErr())
				return R::err(rp.unwrapErr());
			report.m_requestParams = rp.unwrap();
		}
		features.m_report = std::move(report);
	}
	return R::ok(std::move(features));
}

Result<std::unique_ptr<IndexMetadata>> IndexMetadata::fromJson(const json& value)
{
	using R = Result<std::unique_ptr<IndexMetadata>>;
	if (!at(value, "manifest").is_number_integer())
		return R::err("not a number");
	const int manifestVersion = at(value, "manifest").get<int>();
	if (manifestVersion != 1)
		return R::err(fmt::format("Invalid manifest version: {}", manifestVersion));
	auto index = std::make_unique<IndexMetadata>();
	if (value.contains("links") && at(value, "links").is_object() && value["links"].contains("discord"))
	{
		if (!value["links"]["discord"].is_string())
			return R::err("not a string");
		index->m_links.m_discord = value["links"]["discord"].get<std::string>();
	}
	if (value.contains("features"))
	{
		auto f = featuresFromJson(value["features"]);
		if (f.isErr())
			return R::err(f.unwrapErr());
		index->m_features = std::move(f.unwrap());
	}
	for (const char* key : {"name", "id", "url", "description"})
		if (!at(value, key).is_string())
			return R::err("not a string");
	index->m_manifest = manifestVersion;
	index->m_url = value["url"].get<std::string>();
	index->m_id = value["id"].get<std::string>();
	index->m_name = value["name"].get<std::string>();
	index->m_description = optString(value, "description");
	if (auto lu = optInt(value, "lastUpdate"))
		index->m_lastUpdate = static_cast<int>(*lu);
	return R::ok(std::move(index));
}

Result<IndexSongMetadata> IndexSongMetadata::fromJson(const json& value)
{
	using R = Result<IndexSongMetadata>;
	if (!at(value, "name").is_string() || !at(value, "artist").is_string())
		return R::err("not a string");
	if (value.contains("verifiedLevelIDs") && !value["verifiedLevelIDs"].is_array())
		return R::err("Invalid \"verifiedLevelIDs\" key");
	IndexSongMetadata s;
	s.name = value["name"].get<std::string>();
	s.artist = value["artist"].get<std::string>();
	if (at(value, "songs").is_array())
		for (auto& i : value["songs"])
			if (i.is_number_integer())
				s.songIDs.push_back(i.get<int>());
	if (at(value, "verifiedLevelIDs").is_array())
		for (auto& i : value["verifiedLevelIDs"])
			if (i.is_number_integer())
				s.verifiedLevelIDs.push_back(i.get<int>());
	s.url = optString(value, "url");
	s.ytId = optString(value, "ytID");
	s.startOffset = static_cast<int>(optInt(value, "startOffset").value_or(0));
	return R::ok(std::move(s));
}

}  // namespace index

}  // namespace jukebox
