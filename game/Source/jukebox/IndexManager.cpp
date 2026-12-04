#include "jukebox/IndexManager.h"

#include <fmt/format.h>

#include <fstream>
#include <functional>
#include <system_error>

#include "MusicDownloadManager.h"
#include "axmol/base/Director.h"
#include "jukebox/JBEvents.h"
#include "jukebox/JBSettings.h"
#include "jukebox/JBWeb.h"
#include "jukebox/NongManager.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace jukebox
{

namespace
{
// an index parsed off the main thread: metadata with its hosted songs, per-song parse errors and the text to cache
struct Prepared
{
	std::unique_ptr<index::IndexMetadata> index;
	std::vector<std::string> songErrors;
	std::string cacheText;
};

// IndexManager::loadIndex's parsing half (the YouTube songs stay disabled, as in Jukebox 3.8.0)
Result<std::shared_ptr<Prepared>> buildIndex(json&& jsonObj, bool wantCacheText)
{
	using R = Result<std::shared_ptr<Prepared>>;
	auto meta = index::IndexMetadata::fromJson(jsonObj);
	if (meta.isErr())
		return R::err(meta.unwrapErr());
	auto p = std::make_shared<Prepared>();
	p->index = std::move(meta.unwrap());
	if (jsonObj.contains("nongs") && jsonObj["nongs"].is_object() && jsonObj["nongs"].contains("hosted") &&
		jsonObj["nongs"]["hosted"].is_object())
	{
		for (auto& [key, hostedNong] : jsonObj["nongs"]["hosted"].items())
		{
			auto r = index::IndexSongMetadata::fromJson(hostedNong);
			if (r.isErr())
			{
				p->songErrors.push_back(fmt::format("Failed to parse index song: {}", r.unwrapErr()));
				continue;
			}
			auto song = std::make_unique<index::IndexSongMetadata>(std::move(r.unwrap()));
			song->uniqueID = key;
			song->parentID = p->index.get();
			p->index->m_songs.m_hosted.push_back(std::move(song));
		}
	}
	if (wantCacheText)
		p->cacheText = jsonObj.dump();
	return R::ok(std::move(p));
}

// indexes whose id was already loaded (m_loadedIndexes.emplace keeps the first): kept alive, their songs stay registered
std::vector<std::unique_ptr<index::IndexMetadata>> s_shadowedIndexes;
}  // namespace

bool IndexManager::init()
{
	if (m_initialized)
		return true;
	std::error_code ec;
	if (const fs::path path = baseIndexesPath(); !pathExists(path))
		fs::create_directories(path, ec);

	fetchIndexes();

	event::StartDownload::listen([this](int gdId, const std::string& uniqueID) {
		auto res = downloadSong(gdId, uniqueID);
		if (res.isErr())
			event::SongDownloadFailed::send(gdId, uniqueID, res.unwrapErr());
	}).leak();

	event::FileDownloadProgress::listen([this](const std::string& url, float progress) {
		if (auto it = m_urlToIDs.find(url); it != m_urlToIDs.end())
		{
			const int gdId = std::get<int>(it->second);
			const std::string uniqueID = std::get<std::string>(it->second);
			event::SongDownloadProgress::send(gdId, uniqueID, progress);
		}
	}).leak();

	m_initialized = true;
	return true;
}

std::vector<index::IndexSource> IndexManager::getIndexes()
{
	return Settings::get().indexes();
}

fs::path IndexManager::baseIndexesPath()
{
	static fs::path path = Settings::get().saveDir() / "indexes-cache";
	return path;
}

Result<> IndexManager::loadIndex(json&& jsonObj)
{
	auto built = buildIndex(std::move(jsonObj), false);
	if (built.isErr())
		return Err(built.unwrapErr());
	registerPrepared(built.unwrap());
	return Ok();
}

void IndexManager::fetchIndexes()
{
	m_fetchingIndexes = true;
	auto indexes = std::make_shared<std::vector<index::IndexSource>>(getIndexes());
	fetchNext(indexes, 0);
}

void IndexManager::fetchNext(std::shared_ptr<std::vector<index::IndexSource>> indexes, size_t i)
{
	while (i < indexes->size())
	{
		const index::IndexSource& index = (*indexes)[i];
		if (!index.m_enabled || index.m_url.size() < 3)
		{
			fprintf(stderr, index.m_userAdded ? "[jukebox] Skipping index %s, as it is disabled\n"
											  : "[jukebox] Skipping default index %s provided by Jukebox, as it is disabled\n",
					index.m_url.c_str());
			i++;
			continue;
		}
		break;
	}
	if (i >= indexes->size())
	{
		m_fetchingIndexes = false;
		ax::Director::getInstance()->postTask([] { event::IndexesLoaded::send(); });
		return;
	}
	const index::IndexSource index = (*indexes)[i];
	auto next = [this, indexes, i] { fetchNext(indexes, i + 1); };

	// the cached copy, parsed on a worker
	auto fromCache = [this, index](std::function<void(Result<std::shared_ptr<Prepared>>)> done) {
		auto cached = std::make_shared<Result<json>>(fetchIndexFromCache(index));
		if (cached->isErr())
		{
			done(Result<std::shared_ptr<Prepared>>::err(cached->unwrapErr()));
			return;
		}
		auto out = std::make_shared<Result<std::shared_ptr<Prepared>>>();
		ax::Director::getInstance()->runAsync([cached, out] { *out = buildIndex(std::move(cached->unwrap()), false); },
											  [out, done] { done(std::move(*out)); });
	};

	fetchIndex(index, false, [this, index, next, fromCache](Result<std::optional<std::shared_ptr<json>>> fetched) {
		if (fetched.isErr())
		{
			fprintf(stderr, "[jukebox] Failed to fetch index %s: %s\n", index.m_url.c_str(), fetched.unwrapErr().c_str());
			fromCache([this, index, next](Result<std::shared_ptr<Prepared>> cached) {
				if (cached.isErr())
					fprintf(stderr, "[jukebox] Failed to fetch index %s from cache: %s\n", index.m_url.c_str(), cached.unwrapErr().c_str());
				else
					registerPrepared(cached.unwrap());
				next();
			});
			return;
		}
		if (fetched.unwrap().has_value())
		{
			onIndexFetched(index.m_url, *fetched.unwrap(), true, next);
			return;
		}
		// 304: the cached copy is current
		fromCache([this, index, next](Result<std::shared_ptr<Prepared>> cached) {
			if (cached.isErr())
			{
				fprintf(stderr, "[jukebox] Cached index %s is unavailable: %s. Forcing a fresh fetch\n", index.m_url.c_str(),
						cached.unwrapErr().c_str());
				fetchIndex(index, true, [this, index, next](Result<std::optional<std::shared_ptr<json>>> refetched) {
					if (refetched.isErr())
					{
						fprintf(stderr, "[jukebox] Failed to fetch index %s: %s\n", index.m_url.c_str(), refetched.unwrapErr().c_str());
						next();
					}
					else if (refetched.unwrap().has_value())
						onIndexFetched(index.m_url, *refetched.unwrap(), true, next);
					else
						next();
				});
				return;
			}
			registerPrepared(cached.unwrap());
			next();
		});
	});
}

// fetchIndex: the index JSON (with "url" set to the source URL and validated) or nullopt when the server says 304
void IndexManager::fetchIndex(const index::IndexSource& index, bool forceFresh,
							  std::function<void(Result<std::optional<std::shared_ptr<json>>>)> done)
{
	using R = Result<std::optional<std::shared_ptr<json>>>;
	web::Request req;
	req.url = index.m_url;
	req.timeoutSeconds = Settings::get().requestTimeout();
#ifndef __EMSCRIPTEN__
	if (!forceFresh)
	{
		if (auto etag = etagForIndex(index.m_url))
			req.headers.emplace_back("If-None-Match", *etag);
		if (auto lastModified = lastModifiedForIndex(index.m_url))
			req.headers.emplace_back("If-Modified-Since", *lastModified);
	}
#endif
	const std::string url = index.m_url;
	web::get(std::move(req), [this, url, done](web::Response response) {
		if (response.code == 304)
		{
			fprintf(stderr, "[jukebox] Index %s not modified\n", url.c_str());
			done(R::ok(std::nullopt));
			return;
		}
		if (!response.ok())
		{
			done(R::err(web::getErrorFromResponse(response)));
			return;
		}
		std::optional<std::string> lastModified, etag;
		if (auto h = response.header("last-modified")) lastModified = *h;
		if (auto h = response.header("etag")) etag = *h;
		auto data = std::make_shared<std::vector<uint8_t>>(std::move(response.data));
		auto out = std::make_shared<R>();
		ax::Director::getInstance()->runAsync(
			[data, url, out] {
				auto j = std::make_shared<json>(json::parse(reinterpret_cast<const char*>(data->data()), reinterpret_cast<const char*>(data->data()) + data->size(), nullptr, false));
				if (j->is_discarded() || !j->is_object())
				{
					*out = R::err("Invalid JSON response");
					return;
				}
				(*j)["url"] = url;
				auto meta = index::IndexMetadata::fromJson(*j);
				if (meta.isErr())
				{
					*out = R::err(meta.unwrapErr());
					return;
				}
				*out = R::ok(std::optional<std::shared_ptr<json>>(j));
			},
			[this, url, out, done, lastModified, etag] {
				if (out->isOk())
				{
					setLastModifiedForIndex(url, lastModified);
					setEtagForIndex(url, etag);
				}
				done(std::move(*out));
			});
	});
}

Result<json> IndexManager::fetchIndexFromCache(const index::IndexSource& index)
{
	const fs::path filepath = pathToCachedIndex(index.m_url);
	if (!pathExists(filepath))
		return Result<json>::err("No cached entry for index");
	std::string err;
	auto j = readJson(filepath, &err);
	if (!j)
		return Result<json>::err(fmt::format("Failed to read JSON: {}", err));
	return Result<json>::ok(std::move(*j));
}

// onIndexFetched: cache the fetched index, then load it - the parse and the cache text are made on a worker
void IndexManager::onIndexFetched(const std::string& url, std::shared_ptr<json> j, bool cache, std::function<void()> then)
{
	fprintf(stderr, "[jukebox] Fetched index: %s\n", url.c_str());
	auto prepared = std::make_shared<Result<std::shared_ptr<Prepared>>>();
	ax::Director::getInstance()->runAsync([j, cache, prepared] { *prepared = buildIndex(std::move(*j), cache); },
										  [this, url, cache, prepared, then] {
											  if (prepared->isErr())
												  fprintf(stderr, "[jukebox] Failed to load index %s: %s\n", url.c_str(), prepared->unwrapErr().c_str());
											  else
											  {
												  auto p = prepared->unwrap();
												  if (cache)
												  {
													  std::string err;
													  if (!writeString(pathToCachedIndex(url), p->cacheText, &err))
														  fprintf(stderr, "[jukebox] Failed to cache index: %s\n", err.c_str());
													  p->cacheText.clear();
												  }
												  registerPrepared(p);
											  }
											  if (then)
												  then();
										  });
}

// loadIndex's main-thread half: the index name, the song errors, the songs registered per GD song ID
void IndexManager::registerPrepared(std::shared_ptr<void> preparedPtr)
{
	auto p = std::static_pointer_cast<Prepared>(preparedPtr);
	cacheIndexName(p->index->m_id, p->index->m_name);
	for (auto& e : p->songErrors)
		event::SongError::send(false, e);
	for (auto& song : p->index->m_songs.m_hosted)
		for (int id : song->songIDs)
		{
			m_nongsForId[id].push_back(song.get());
			auto opt = NongManager::get().getNongs(id);
			if (!opt.has_value())
				continue;
			if (auto r = opt.value()->registerIndexSong(song.get()); r.isErr())
				event::SongError::send(false, fmt::format("Failed to register index song: {}", r.unwrapErr()));
		}
	const std::string id = p->index->m_id;
	if (m_loadedIndexes.contains(id))
		s_shadowedIndexes.push_back(std::move(p->index));
	else
		m_loadedIndexes.emplace(id, std::move(p->index));
}

std::optional<std::string> IndexManager::getIndexName(const std::string& indexID)
{
	json names = Settings::get().getSaved("cached-index-names", json::object());
	if (!names.is_object() || !names.contains(indexID) || !names[indexID].is_string())
		return std::nullopt;
	return names[indexID].get<std::string>();
}

void IndexManager::cacheIndexName(const std::string& indexId, const std::string& indexName)
{
	json names = Settings::get().getSaved("cached-index-names", json::object());
	if (!names.is_object())
		names = json::object();
	if (names.contains(indexId) && names[indexId] == indexName)
		return;
	names[indexId] = indexName;
	Settings::get().setSaved("cached-index-names", names);
}

void IndexManager::startHostedDownload(const std::string& url, std::function<void(Result<std::vector<uint8_t>>)> done)
{
	web::Request req;
	req.url = url;
	req.timeoutSeconds = std::max(30, Settings::get().downloadTimeout());
	req.onProgress = [url](float progress) { event::FileDownloadProgress::send(url, progress); };
	web::get(std::move(req), [done](web::Response response) {
		if (!response.ok())
		{
			std::string err = web::getErrorFromResponse(response);
			fprintf(stderr, "[jukebox] File download failed. Error: %s\n", err.c_str());
			done(Result<std::vector<uint8_t>>::err(std::move(err)));
			return;
		}
		done(Result<std::vector<uint8_t>>::ok(std::move(response.data)));
	});
}

Result<> IndexManager::downloadSong(int gdSongID, std::string_view uniqueIDView)
{
	const std::string uniqueID(uniqueIDView);
	Nongs* nongs = nullptr;
	if (!NongManager::get().hasSongID(gdSongID))
	{
		const SongInfo* obj = MusicDownloadManager::getInstance()->getSongInfoObject(gdSongID);
		auto res = NongManager::get().initSongID(obj, gdSongID, false);
		if (res.isErr())
			return Err(fmt::format("Failed to initialize song ID {}: {}", gdSongID, res.unwrapErr()));
		nongs = res.unwrap();
	}
	else
		nongs = NongManager::get().getNongs(gdSongID).value();

	bool found = false;
	// Try starting download from local reference first
	for (auto& song : nongs->youtube())
		if (song->metadata()->uniqueID == uniqueID)
			return Err("YouTube song downloads will be enabled in a future release!");

	for (auto& song : nongs->hosted())
	{
		if (song->metadata()->uniqueID != uniqueID)
			continue;
		if (song->path().has_value() && pathExists(song->path().value()))
			return Err("Song is already downloaded");
		HostedSong* s = song.get();
		// (OpenDash: a song already downloading starts nothing, so fast clicks don't start one download each)
		if (m_urlToIDs.contains(s->url()))
			return Ok();
		m_urlToIDs[s->url()] = {s->metadata()->gdID, uniqueID};
		startHostedDownload(s->url(), [this, s, nongs, uniqueID](Result<std::vector<uint8_t>> data) {
			m_urlToIDs.erase(s->url());
			if (data.isErr())
			{
				event::SongDownloadFailed::send(nongs->songID(), uniqueID, data.unwrapErr());
				return;
			}
			onDownloadFinish(static_cast<Song*>(s), nongs, std::move(data.unwrap()));
		});
		found = true;
		break;
	}

	// If not uniqueID not found in local songs, search in indexes
	if (!found)
	{
		if (!m_nongsForId.contains(gdSongID))
			return Err(fmt::format("Can't download nong for id {}. No local or index songs found.", gdSongID));
		for (index::IndexSongMetadata* s : m_nongsForId[gdSongID])
		{
			if (s->uniqueID != uniqueID)
				continue;
			if (s->ytId.has_value())
				return Err("YouTube song downloads will be enabled in a future release!");
			if (s->url.has_value())
			{
				if (m_urlToIDs.contains(s->url.value()))   // (already downloading: see the hosted case above)
					return Ok();
				m_urlToIDs[s->url.value()] = {nongs->songID(), uniqueID};
				startHostedDownload(s->url.value(), [this, s, nongs, uniqueID](Result<std::vector<uint8_t>> data) {
					m_urlToIDs.erase(s->url.value());
					if (data.isErr())
					{
						event::SongDownloadFailed::send(nongs->songID(), uniqueID, data.unwrapErr());
						return;
					}
					onDownloadFinish(s, nongs, std::move(data.unwrap()));
				});
				found = true;
				break;
			}
		}
	}
	if (!found)
		return Err("Couldn't download song. Reference not found");
	return Ok();
}

void IndexManager::onDownloadFinish(std::variant<index::IndexSongMetadata*, Song*>&& source, Nongs* destination, std::vector<uint8_t>&& data)
{
	std::string uniqueId = std::holds_alternative<index::IndexSongMetadata*>(source) ? std::get<index::IndexSongMetadata*>(source)->uniqueID
																					  : std::get<Song*>(source)->metadata()->uniqueID;
	if (data.empty())
	{
		const std::string err = "Failed to store downloaded file. ByteVector empty.";
		event::SongDownloadFailed::send(destination->songID(), uniqueId, err);
		return;
	}
	fs::path path;
	if (std::holds_alternative<index::IndexSongMetadata*>(source))
	{
		auto s = std::get<index::IndexSongMetadata*>(source);
		path = NongManager::get().baseNongsPath() / fmt::format("{}-{}.mp3", s->parentID->m_id, s->uniqueID);
	}
	else
	{
		auto song = std::get<Song*>(source);
		const std::string name = song->indexID().has_value() ? fmt::format("{}-{}.mp3", song->indexID().value(), song->metadata()->uniqueID)
															 : fmt::format("{}.mp3", song->metadata()->uniqueID);
		path = NongManager::get().baseNongsPath() / name;
	}
	std::string writeErr;
	if (!writeBinary(path, data, &writeErr))
	{
		event::SongDownloadFailed::send(destination->songID(), uniqueId, fmt::format("Failed to store downloaded file. {}", writeErr));
		return;
	}

	if (std::holds_alternative<Song*>(source))
	{
		auto localSong = std::get<Song*>(source);
		localSong->setPath(path);
		event::SongDownloadFinished::send(std::nullopt, localSong);
		return;
	}

	auto metadata = std::get<index::IndexSongMetadata*>(source);
	auto orElse = [destination, uniqueId, path](const std::string& err) {
		const std::string print = fmt::format("Couldn't store index song. {}", err);
		event::SongDownloadFailed::send(destination->songID(), uniqueId, print);
		std::error_code ec;
		fs::remove(path, ec);
		syncFs();
	};
	Song* insertedSong = nullptr;
	if (metadata->url.has_value())
	{
		auto r = destination->add(HostedSong(SongMetadata(destination->songID(), metadata->uniqueID, metadata->name, metadata->artist, std::nullopt,
														  metadata->startOffset),
											 metadata->url.value(), metadata->parentID->m_id, path));
		if (r.isErr())
		{
			orElse(r.unwrapErr());
			return;
		}
		insertedSong = r.unwrap();
	}
	else if (metadata->ytId.has_value())
	{
		auto r = destination->add(YTSong(SongMetadata(destination->songID(), metadata->uniqueID, metadata->name, metadata->artist, std::nullopt,
													  metadata->startOffset),
										 metadata->ytId.value(), metadata->parentID->m_id, path));
		if (r.isErr())
		{
			orElse(r.unwrapErr());
			return;
		}
		insertedSong = r.unwrap();
	}
	else
	{
		orElse("No url or YouTube ID on song");
		return;
	}
	if (auto commitRes = destination->commit(); commitRes.isErr())
	{
		event::SongDownloadFailed::send(destination->songID(), uniqueId,
										fmt::format("Couldn't commit downloaded song metadata. {}", commitRes.unwrapErr()));
		return;
	}
	event::SongDownloadFinished::send(std::optional(metadata), insertedSong);
}

void IndexManager::registerIndexNongs(Nongs* destination)
{
	auto it = m_nongsForId.find(destination->songID());
	if (it == m_nongsForId.end())
		return;
	destination->indexSongs().clear();
	for (index::IndexSongMetadata* s : it->second)
		destination->indexSongs().push_back(s);
}

fs::path IndexManager::pathToCachedIndex(std::string_view url)
{
	static constexpr std::hash<std::string_view> hasher;
	return baseIndexesPath() / fmt::format("{0:x}.json", hasher(url));
}

std::optional<std::string> IndexManager::lastModifiedForIndex(std::string_view url)
{
	json j = Settings::get().getSaved("cached-index-last-modified", json::object());
	const std::string key(url);
	if (!j.is_object() || !j.contains(key) || !j[key].is_string())
		return std::nullopt;
	return j[key].get<std::string>();
}

void IndexManager::setLastModifiedForIndex(std::string_view url, std::optional<std::string> value)
{
	json j = Settings::get().getSaved("cached-index-last-modified", json::object());
	if (!j.is_object())
		j = json::object();
	if (value.has_value())
		j[std::string(url)] = *value;
	else
		j.erase(std::string(url));
	Settings::get().setSaved("cached-index-last-modified", j);
}

std::optional<std::string> IndexManager::etagForIndex(std::string_view url)
{
	json j = Settings::get().getSaved("cached-index-etag", json::object());
	const std::string key(url);
	if (!j.is_object() || !j.contains(key) || !j[key].is_string())
		return std::nullopt;
	return j[key].get<std::string>();
}

void IndexManager::setEtagForIndex(std::string_view url, std::optional<std::string> value)
{
	json j = Settings::get().getSaved("cached-index-etag", json::object());
	if (!j.is_object())
		j = json::object();
	if (value.has_value())
		j[std::string(url)] = *value;
	else
		j.erase(std::string(url));
	Settings::get().setSaved("cached-index-etag", j);
}

void IndexManager::clearCaches()
{
	std::error_code ec;
	std::vector<fs::path> files;
	for (auto it = fs::directory_iterator(baseIndexesPath(), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		files.push_back(it->path());
	for (auto& f : files)
	{
		std::error_code rec;
		fs::remove(f, rec);
		if (rec)
			fprintf(stderr, "[jukebox] Failed to remove cached index: %s\n", rec.message().c_str());
	}
	syncFs();
	Settings::get().setSaved("cached-index-etag", json::object());
	Settings::get().setSaved("cached-index-last-modified", json::object());
}

}  // namespace jukebox
