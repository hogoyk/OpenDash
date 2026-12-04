#pragma once

// What the mod loader gives Jukebox (settings, saved values, save directory), kept in <writable>/jukebox/ (= the mod's fleym.nongd save folder):
// settings.json, saved.json, manifest/, nongs/, indexes-cache/. Nothing here touches Geometry Dash's files.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "external/json.hpp"

namespace jukebox
{

namespace index
{
struct IndexSource;
}

class Settings
{
public:
	static Settings& get();

	std::filesystem::path saveDir();

	// mod.json "settings" (defaults from Jukebox 3.8.0's mod.json)
	std::vector<index::IndexSource> indexes();
	void setIndexes(const std::vector<index::IndexSource>& v);
	int requestTimeout();        // "request-timeout", default 60, min 30
	int downloadTimeout();       // "download-timeout", default 60, min 30
	bool oldLabelDisplay();      // "old-label-display", default false
	bool fixEmptySize();         // "fix-empty-size", default true
	bool autocompleteMetadata(); // "autocomplete-metadata", default false (unavailable in 3.8.0)
	void setInt(const std::string& key, int v);
	void setBool(const std::string& key, bool v);

	// Mod::getSavedValue / setSavedValue
	nlohmann::json getSaved(const std::string& key, const nlohmann::json& def = nullptr);
	void setSaved(const std::string& key, const nlohmann::json& value);

private:
	Settings();
	void load();
	void saveSettings();
	void saveSaved();
	nlohmann::json m_settings = nlohmann::json::object();
	nlohmann::json m_saved = nlohmann::json::object();
	bool m_loaded = false;
};

// utils/random_string.cpp (a random string over 0-9A-Za-z)
std::string random_string(size_t length);
// utils/get_domain_from_url.cpp
std::optional<std::string> getDomainFromUrl(const std::string& url);
// the path as UTF-8 / a UTF-8 string as a path
std::string pathToString(const std::filesystem::path& p);
std::filesystem::path stringToPath(const std::string& s);
bool pathExists(const std::filesystem::path& p);
bool pathIsDir(const std::filesystem::path& p);
// the web build keeps the writable folder in IndexedDB: persist it after a write
void syncFs();
// writeString / writeBinary / readJson
bool writeString(const std::filesystem::path& p, const std::string& data, std::string* err = nullptr);
bool writeBinary(const std::filesystem::path& p, const std::vector<uint8_t>& data, std::string* err = nullptr);
std::optional<nlohmann::json> readJson(const std::filesystem::path& p, std::string* err = nullptr);

}  // namespace jukebox
