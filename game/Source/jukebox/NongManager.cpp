#include "jukebox/NongManager.h"

#include <fmt/format.h>

#include <algorithm>
#include <system_error>
#include <unordered_map>

#include "LevelTools.h"
#include "MusicDownloadManager.h"
#include "axmol/base/Director.h"
#include "axmol/platform/FileUtils.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBEvents.h"
#include "jukebox/JBSettings.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace jukebox
{

fs::path NongManager::baseManifestPath()
{
	static fs::path path = Settings::get().saveDir() / "manifest";
	return path;
}

fs::path NongManager::baseNongsPath()
{
	static fs::path path = Settings::get().saveDir() / "nongs";
	return path;
}

std::optional<Nongs*> NongManager::getNongs(int songID)
{
	auto it = m_manifest.m_nongs.find(songID);
	if (it == m_manifest.m_nongs.end())
		return std::nullopt;
	return it->second.get();
}

std::vector<std::string> NongManager::getVerifiedNongsForLevel(int levelID, std::vector<int> songIDs)
{
	std::vector<std::string> verifiedNongs;
	for (const int songID : songIDs)
	{
		auto nongs = getNongs(songID);
		if (!nongs.has_value())
			continue;
		// For each indexSong, check if it contains the given levelID in its verifiedLevelIDs field.
		for (auto* indexSong : nongs.value()->indexSongs())
		{
			auto& ids = indexSong->verifiedLevelIDs;
			if (std::find(ids.begin(), ids.end(), levelID) != ids.end())
				verifiedNongs.push_back(indexSong->uniqueID);
		}
	}
	return verifiedNongs;
}

int NongManager::adjustSongID(int id, bool robtop) { return robtop ? (id < 0 ? id : -id - 1) : id; }

bool NongManager::hasSongID(int id) const { return m_manifest.m_nongs.contains(id); }

Result<Nongs*> NongManager::initSongID(const SongInfo* obj, int id, bool robtop)
{
	using R = Result<Nongs*>;
	const int adjusted = adjustSongID(id, robtop);
	if (hasSongID(adjusted))
		return R::err("Song already exists");
	if (!obj && robtop)
		return R::err("Critical. No song object for RobTop song");

	if (obj && robtop)
	{
		const std::string filename = LevelTools::getAudioFilename(id);
		const fs::path path = stringToPath(ax::FileUtils::getInstance()->fullPathForFilename(filename));
		auto nongs = std::make_unique<Nongs>(adjusted, LocalSong{SongMetadata{adjusted, random_string(16), obj->songName, obj->artistName}, path});
		Nongs* n = nongs.get();
		m_manifest.m_nongs.insert({adjusted, std::move(nongs)});
		IndexManager::get().registerIndexNongs(n);
		return R::ok(n);
	}

	auto mdm = MusicDownloadManager::getInstance();
	if (!obj)
		// See if we already have it stored in the savefile
		obj = mdm->getSongInfoObject(id);
	if (!obj)
	{
		// Try fetch song info from servers
		mdm->getSongInfo(id, true);
		auto nongs = std::make_unique<Nongs>(id, LocalSong::createUnknown(id));
		Nongs* n = nongs.get();
		m_manifest.m_nongs.insert({adjusted, std::move(nongs)});
		IndexManager::get().registerIndexNongs(n);
		return R::ok(n);
	}

	// Finally, if obj exists just insert normally
	auto nongs = std::make_unique<Nongs>(
		adjusted, LocalSong{SongMetadata{adjusted, random_string(16), obj->songName, obj->artistName}, stringToPath(mdm->pathForSong(id))});
	Nongs* n = nongs.get();
	m_manifest.m_nongs.insert({adjusted, std::move(nongs)});
	IndexManager::get().registerIndexNongs(n);
	return R::ok(n);
}

bool NongManager::init()
{
	if (m_initialized)
		return true;

	event::SongError::listen([](bool, const std::string& error) { fprintf(stderr, "[jukebox] %s\n", error.c_str()); }).leak();

	event::GetSongInfo::listen([this](int gdId, const std::string& songName, const std::string& artistName) {
		auto nongs = getNongs(gdId);
		if (!nongs.has_value())
			return ListenerResult::Stop;
		SongMetadata* defaultSongMetadata = nongs.value()->defaultSong()->metadata();
		if (songName == defaultSongMetadata->name && artistName == defaultSongMetadata->artist)
			return ListenerResult::Stop;
		defaultSongMetadata->name = songName;
		defaultSongMetadata->artist = artistName;
		if (auto saveRes = saveNongs(gdId); saveRes.isErr())
			fprintf(stderr, "[jukebox] Failed to save song %d metadata update: %s\n", gdId, saveRes.unwrapErr().c_str());
		return ListenerResult::Propagate;
	}).leak();

	event::SongDownloadFinished::listen([this](std::optional<index::IndexSongMetadata*>, Song* destination) {
		auto nongsOpt = getNongs(destination->metadata()->gdID);
		if (!nongsOpt)
			return;
		if (auto res = nongsOpt.value()->setActive(destination->metadata()->uniqueID); res.isErr())
			fprintf(stderr, "[jukebox] Failed to set newly downloaded song %s as active: %s\n", destination->metadata()->uniqueID.c_str(),
					res.unwrapErr().c_str());
	}).leak();

	const fs::path path = baseManifestPath();
	std::error_code ec;
	if (!pathExists(path))
		fs::create_directories(path, ec);
	if (const fs::path nongsPath = baseNongsPath(); !pathExists(nongsPath))
		fs::create_directories(nongsPath, ec);

	std::vector<fs::path> files;
	for (auto it = fs::directory_iterator(path, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		files.push_back(it->path());
	if (ec)
	{
		fprintf(stderr, "[jukebox] Failed to iterate directory %s: %s\n", pathToString(path).c_str(), ec.message().c_str());
		return false;
	}
	for (const auto& entry : files)
	{
		if (entry.extension() != ".json")
			continue;
		auto res = loadNongsFromPath(entry);
		if (res.isErr())
		{
			fprintf(stderr, "[jukebox] Failed to read file %s: %s\n", pathToString(entry.filename()).c_str(), res.unwrapErr().c_str());
			std::error_code rec;
			fs::rename(entry, path / fmt::format("{}.bak", pathToString(entry.filename())), rec);
			continue;
		}
		std::unique_ptr<Nongs> ptr = std::move(res.unwrap());
		const int id = ptr->songID();
		m_manifest.m_nongs.insert({id, std::move(ptr)});
	}

	if (auto res = migrateV2(); res.isErr())
		fprintf(stderr, "[jukebox] %s\n", res.unwrapErr().c_str());

	m_initialized = true;
	return true;
}

// compat/v2.cpp: <save>/nong_data.json (Jukebox 2.x) -> manifest, then moved to .v2-compat-backup
namespace
{
struct CompatManifest
{
	int id;
	LocalSong defaultSong;
	LocalSong active;
	std::vector<LocalSong> songs;
};

fs::path v2ManifestPath() { return Settings::get().saveDir() / "nong_data.json"; }

bool isSongValid(const json& s)
{
	return s.is_object() && s.contains("songName") && s["songName"].is_string() && s.contains("authorName") && s["authorName"].is_string() &&
		   s.contains("path") && s["path"].is_string();
}

int startOffsetOf(const json& s)
{
	return s.contains("startOffset") && s["startOffset"].is_number_integer() ? s["startOffset"].get<int>() : 0;
}

Result<std::unordered_map<int, CompatManifest>> parseV2Manifest()
{
	using R = Result<std::unordered_map<int, CompatManifest>>;
	auto jsonOpt = readJson(v2ManifestPath());
	if (!jsonOpt)
		return R::err("Couldn't parse JSON from file");
	const json& j = *jsonOpt;
	if (!j.contains("version") || !j["version"].is_number())
		return R::err("Invalid JSON");
	const int version = j["version"].get<int>();
	if (version < 1 || version > 3)
		return R::err("Invalid JSON");
	if (!j.contains("nongs") || !j["nongs"].is_object())
		return R::err("Invalid JSON");
	std::unordered_map<int, CompatManifest> ret;
	for (auto& [key, data] : j["nongs"].items())
	{
		int id = 0;
		try
		{
			id = std::stoi(key);
		}
		catch (...)
		{
			return R::err("Invalid key " + key);
		}
		if (!data.contains("defaultPath") || !data["defaultPath"].is_string() || !data.contains("active") || !data["active"].is_string() ||
			!data.contains("songs") || !data["songs"].is_array())
			continue;
		const fs::path defaultPath = stringToPath(data["defaultPath"].get<std::string>());
		const fs::path activePath = stringToPath(data["active"].get<std::string>());
		const json& songs = data["songs"];
		std::optional<LocalSong> def, act;
		for (auto& i : songs)
			if (isSongValid(i) && stringToPath(i["path"].get<std::string>()) == defaultPath)
			{
				def.emplace(SongMetadata(id, random_string(16), i["songName"].get<std::string>(), i["authorName"].get<std::string>(), std::nullopt,
										 startOffsetOf(i)),
							defaultPath);
				break;
			}
		if (!def)
			continue;
		for (auto& i : songs)
			if (isSongValid(i) && stringToPath(i["path"].get<std::string>()) == activePath)
			{
				act.emplace(SongMetadata(id, random_string(16), i["songName"].get<std::string>(), i["authorName"].get<std::string>(), std::nullopt,
										 startOffsetOf(i)),
							activePath);
				break;
			}
		if (!act)
			continue;
		std::vector<LocalSong> manifestSongs;
		for (auto& i : songs)
		{
			if (!isSongValid(i))
				continue;
			const fs::path p = stringToPath(i["path"].get<std::string>());
			std::string unique = p == defaultPath ? def->metadata()->uniqueID : p == activePath ? act->metadata()->uniqueID : random_string(16);
			manifestSongs.emplace_back(
				SongMetadata(id, unique, i["songName"].get<std::string>(), i["authorName"].get<std::string>(), std::nullopt, startOffsetOf(i)), p);
		}
		ret.insert({id, CompatManifest{id, *def, *act, std::move(manifestSongs)}});
	}
	return R::ok(std::move(ret));
}

Result<> backupV2Manifest(bool deleteOrig)
{
	if (!pathExists(v2ManifestPath()))
		return Ok();
	const fs::path backupDir = Settings::get().saveDir() / ".v2-compat-backup";
	std::error_code ec;
	if (pathExists(backupDir) && !pathIsDir(backupDir))
		fs::remove(backupDir, ec);
	fs::create_directories(backupDir, ec);
	const fs::path filepath = backupDir / "nong_data.json";
	fs::copy_file(v2ManifestPath(), filepath, fs::copy_options::overwrite_existing, ec);
	if (ec)
		return Err(fmt::format("Failed to write backup file {}: {}", pathToString(filepath), ec.message()));
	if (deleteOrig)
	{
		fs::remove(v2ManifestPath(), ec);
		if (ec)
			return Err(fmt::format("Failed to delete original v2 manifest {}: {}", pathToString(v2ManifestPath()), ec.message()));
	}
	syncFs();
	return Ok();
}
}  // namespace

Result<> NongManager::migrateV2()
{
	if (!pathExists(v2ManifestPath()))
		return Ok();
	auto parsed = parseV2Manifest();
	if (parsed.isErr())
		return Err(parsed.unwrapErr());
	for (auto& [id, compat] : parsed.unwrap())
	{
		if (!m_manifest.m_nongs.contains(id))
		{
			LocalSong defaultSong = compat.defaultSong;
			m_manifest.m_nongs.insert({id, std::make_unique<Nongs>(id, std::move(defaultSong))});
			IndexManager::get().registerIndexNongs(m_manifest.m_nongs[id].get());
		}
		Nongs* nongs = m_manifest.m_nongs[id].get();
		for (const LocalSong& song : compat.songs)
		{
			if (song.path().value() == compat.defaultSong.path().value())
				continue;
			bool found = false;
			for (auto& stored : nongs->locals())
				if (stored->metadata()->name == song.metadata()->name && stored->metadata()->artist == song.metadata()->artist)
					found = true;
			if (found)
				continue;
			LocalSong cp = song;
			if (auto res = nongs->add(std::move(cp)); res.isErr())
				fprintf(stderr, "[jukebox] Failed to add migrated song to manifest: %s\n", res.unwrapErr().c_str());
		}
		if (auto res = nongs->setActive(compat.active.metadata()->uniqueID); res.isErr())
			fprintf(stderr, "[jukebox] Failed to set migrated active song for id %d: %s\n", id, res.unwrapErr().c_str());
		if (auto res = nongs->commit(); res.isErr())
			fprintf(stderr, "[jukebox] Failed to commit migrated songs for id %d: %s\n", id, res.unwrapErr().c_str());
	}
	return backupV2Manifest(true);
}

Result<> NongManager::saveNongs(std::optional<int> saveID)
{
	const fs::path path = baseManifestPath();
	std::error_code ec;
	if (!pathExists(path))
	{
		fs::create_directories(path, ec);
		if (ec)
			return Err(fmt::format("Failed to create the manifest directory: {}", ec.message()));
	}
	for (auto& [id, nongs] : m_manifest.m_nongs)
	{
		if (saveID.has_value() && saveID.value() != id)
			continue;
		if (auto res = nongs->commit(); res.isErr())
			return res;
	}
	return Ok();
}

Result<std::unique_ptr<Nongs>> NongManager::loadNongsFromPath(const fs::path& path)
{
	using R = Result<std::unique_ptr<Nongs>>;
	int id = 0;
	try
	{
		size_t used = 0;
		const std::string stem = pathToString(path.stem());
		id = std::stoi(stem, &used);
		if (used != stem.size())
			return R::err("Invalid number");
	}
	catch (...)
	{
		return R::err("Invalid number");
	}
	if (id == 0)
		return R::err(fmt::format("Invalid filename {}", pathToString(path.filename())));
	std::string err;
	auto j = readJson(path, &err);
	if (!j)
		return R::err(fmt::format("Couldn't parse JSON from file: {}", err));
	auto nongs = Nongs::fromJson(*j, id);
	if (nongs.isErr())
		return R::err(fmt::format("Failed to parse JSON: {}", nongs.unwrapErr()));
	return R::ok(std::move(nongs.unwrap()));
}

bool NongManager::isNongVerifiedForLevelSong(int levelID, int songID, std::string_view uniqueID)
{
	auto verifiedNongs = getVerifiedNongsForLevel(levelID, {songID});
	return std::find(verifiedNongs.begin(), verifiedNongs.end(), uniqueID) != verifiedNongs.end();
}

std::string NongManager::getFormattedSize(const fs::path& path)
{
	std::error_code code;
	const auto size = fs::file_size(path, code);
	if (code)
		return "N/A";
	const double toMegabytes = static_cast<double>(size) / 1024.f / 1024.f;
	return fmt::format("{:.2f}MB", toMegabytes);
}

void NongManager::getMultiAssetSizes(std::string songs, std::string sfx, std::function<void(std::string)> done)
{
	uintmax_t sum = 0;
	std::error_code ec;
	auto split = [](const std::string& s) {
		std::vector<std::string> out;
		size_t p = 0;
		while (true)
		{
			const size_t q = s.find(',', p);
			out.push_back(s.substr(p, q == std::string::npos ? std::string::npos : q - p));
			if (q == std::string::npos)
				break;
			p = q + 1;
		}
		return out;
	};
	auto mdm = MusicDownloadManager::getInstance();
	for (const std::string& s : split(songs))
	{
		int id = 0;
		try
		{
			size_t used = 0;
			id = std::stoi(s, &used);
			if (used != s.size())
				continue;
		}
		catch (...)
		{
			continue;
		}
		auto result = getNongs(id);
		if (!result.has_value())
			continue;
		Nongs* nongs = result.value();
		if (nongs->isDefaultActive())
		{
			const SongInfo* songObj = mdm->getSongInfoObject(id);
			if (songObj && songObj->fileSize > 0.f)
			{
				const double filesizeMB = songObj->fileSize;
				sum += static_cast<uintmax_t>(filesizeMB * 1000000.f);
				continue;
			}
		}
		fs::path path = nongs->active()->path().value();
		// a default song that is not in the writable folder: wherever OpenDash finds it (GD's own copy, bundled songs/)
		if (nongs->isDefaultActive() && !pathExists(path))
			path = stringToPath(mdm->existingSongPath(id));
		if (pathExists(path))
			sum += fs::file_size(path, ec);
	}
	for (const std::string& s : split(sfx))
	{
		int id = 0;
		try
		{
			id = std::stoi(s);
		}
		catch (...)
		{
			continue;
		}
		const fs::path path = stringToPath(mdm->existingSFXPath(id));
		if (pathExists(path))
			sum += fs::file_size(path, ec);
	}
	const double toMegabytes = static_cast<double>(sum) / 1000000.f;
	std::string result = fmt::format("{:.2f}MB", toMegabytes);
	ax::Director::getInstance()->postTask([done = std::move(done), result] { done(result); });
}

void NongManager::refetchDefault(int songID)
{
	auto mdm = MusicDownloadManager::getInstance();
	mdm->clearSong(songID);
	mdm->getSongInfo(songID, true);
}

Result<> NongManager::addNongs(Nongs&& nongs)
{
	auto it = m_manifest.m_nongs.find(nongs.songID());
	if (it == m_manifest.m_nongs.end())
		return Err("Song not initialized in manifest");
	if (auto res = it->second->merge(std::move(nongs)); res.isErr())
		return res;
	return saveNongs(it->second->songID());
}

Result<> NongManager::setActiveSong(int gdSongID, std::string uniqueID)
{
	auto nongs = getNongs(gdSongID);
	if (!nongs.has_value())
		return Err("Song not initialized in manifest");
	if (auto res = nongs.value()->setActive(uniqueID); res.isErr())
		return res;
	return saveNongs(gdSongID);
}

Result<> NongManager::deleteSong(int gdSongID, std::string uniqueID)
{
	auto nongs = getNongs(gdSongID);
	if (!nongs.has_value())
		return Err("Song not initialized in manifest");
	if (auto res = nongs.value()->deleteSong(uniqueID); res.isErr())
		return Err(fmt::format("Couldn't delete Nong: {}", res.unwrapErr()));
	return nongs.value()->commit();
}

Result<> NongManager::deleteSongAudio(int gdSongID, std::string uniqueID)
{
	auto nongs = getNongs(gdSongID);
	if (!nongs.has_value())
		return Err("Song not initialized in manifest");
	if (auto res = nongs.value()->deleteSongAudio(uniqueID); res.isErr())
		return Err(fmt::format("Couldn't delete Nong: {}", res.unwrapErr()));
	return saveNongs(gdSongID);
}

Result<> NongManager::deleteAllSongs(int gdSongID)
{
	auto nongs = getNongs(gdSongID);
	if (!nongs.has_value())
		return Err("Song not initialized in manifest");
	if (auto res = m_manifest.m_nongs.at(gdSongID)->deleteAllSongs(); res.isErr())
		return res;
	return saveNongs(gdSongID);
}

fs::path NongManager::generateSongFilePath(const std::string& extension, std::optional<std::string> filename)
{
	std::string unique = filename.value_or(random_string(16));
	fs::path destination = Settings::get().saveDir() / "nongs";
	std::error_code ec;
	if (!pathExists(destination))
		fs::create_directories(destination, ec);
	unique += extension;
	return destination / unique;
}

int NongManager::startOffsetForPath(const std::string& path)
{
	if (!m_currentlyPreparingNong || path.empty())
		return 0;
	Nongs* nongs = m_currentlyPreparingNong.value();
	auto active = nongs->active()->path();
	if (!active || pathToString(active.value()) != path)
		return 0;
	return nongs->active()->metadata()->startOffset;
}

}  // namespace jukebox
