#pragma once

// jukebox/managers/index_manager: fetches the enabled indexes (ETag / Last-Modified, 304 or failure = the cached copy),
// registers their hosted songs per GD song ID and downloads songs into <save>/nongs. Index JSON parses on a worker.

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <variant>
#include <vector>

#include "jukebox/Nong.h"

namespace jukebox
{

class IndexManager
{
public:
	static IndexManager& get()
	{
		static IndexManager instance;
		return instance;
	}
	IndexManager(const IndexManager&) = delete;
	IndexManager& operator=(const IndexManager&) = delete;

	bool init();
	bool initialized() const { return m_initialized; }
	bool fetchingIndexes() const { return m_fetchingIndexes; }

	std::unordered_map<std::string, std::unique_ptr<index::IndexMetadata>> m_loadedIndexes;

	void fetchIndexes();
	Result<> loadIndex(nlohmann::json&& jsonObj);
	std::vector<index::IndexSource> getIndexes();
	std::optional<std::string> getIndexName(const std::string& indexID);
	void cacheIndexName(const std::string& indexId, const std::string& indexName);
	std::filesystem::path baseIndexesPath();
	Result<> downloadSong(int gdSongID, std::string_view uniqueID);
	void registerIndexNongs(Nongs* destination);
	void clearCaches();

private:
	IndexManager() = default;

	void fetchNext(std::shared_ptr<std::vector<index::IndexSource>> indexes, size_t i);
	void fetchIndex(const index::IndexSource& index, bool forceFresh,
					std::function<void(Result<std::optional<std::shared_ptr<nlohmann::json>>>)> done);
	Result<nlohmann::json> fetchIndexFromCache(const index::IndexSource& index);
	void onIndexFetched(const std::string& url, std::shared_ptr<nlohmann::json> json, bool cache, std::function<void()> then);
	void registerPrepared(std::shared_ptr<void> prepared);
	void onDownloadFinish(std::variant<index::IndexSongMetadata*, Song*>&& source, Nongs* destination, std::vector<uint8_t>&& data);
	void startHostedDownload(const std::string& url, std::function<void(Result<std::vector<uint8_t>>)> done);

	std::optional<std::string> lastModifiedForIndex(std::string_view url);
	void setLastModifiedForIndex(std::string_view url, std::optional<std::string> value);
	std::optional<std::string> etagForIndex(std::string_view url);
	void setEtagForIndex(std::string_view url, std::optional<std::string> value);
	std::filesystem::path pathToCachedIndex(std::string_view url);

	bool m_initialized = false;
	bool m_fetchingIndexes = false;
	std::unordered_map<int, std::vector<index::IndexSongMetadata*>> m_nongsForId;
	std::unordered_map<std::string, std::tuple<int, std::string>> m_urlToIDs;
};

}  // namespace jukebox
