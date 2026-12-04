#include "jukebox/JBSettings.h"

#include <fstream>
#include <random>
#include <regex>
#include <system_error>

#include "GameToolbox/savefile.h"
#include "axmol/platform/FileUtils.h"
#include "jukebox/Nong.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace fs = std::filesystem;

namespace jukebox
{

Settings& Settings::get()
{
	static Settings s;
	return s;
}

Settings::Settings() = default;

fs::path Settings::saveDir()
{
	static const fs::path dir = [] {
		fs::path p = stringToPath(ax::FileUtils::getInstance()->getWritablePath()) / "jukebox";
		std::error_code ec;
		fs::create_directories(p, ec);
		return p;
	}();
	return dir;
}

void Settings::load()
{
	if (m_loaded)
		return;
	m_loaded = true;
	auto parse = [](const std::string& s) { return !s.empty() && nlohmann::json::accept(s); };
	const std::string settings = GameToolbox::readSaveFile(pathToString(saveDir() / "settings.json"), parse);
	if (!settings.empty())
		m_settings = nlohmann::json::parse(settings);
	const std::string saved = GameToolbox::readSaveFile(pathToString(saveDir() / "saved.json"), parse);
	if (!saved.empty())
		m_saved = nlohmann::json::parse(saved);
	if (!m_settings.is_object())
		m_settings = nlohmann::json::object();
	if (!m_saved.is_object())
		m_saved = nlohmann::json::object();
}

void Settings::saveSettings()
{
	GameToolbox::writeSaveFile(pathToString(saveDir() / "settings.json"), m_settings.dump(4));
}

void Settings::saveSaved()
{
	GameToolbox::writeSaveFile(pathToString(saveDir() / "saved.json"), m_saved.dump(4));
}

std::vector<index::IndexSource> Settings::indexes()
{
	load();
	std::vector<index::IndexSource> out;
	auto it = m_settings.find("indexes");
	if (it == m_settings.end() || !it->is_array())
	{
		// mod.json "indexes" default
		out.push_back({"https://raw.githubusercontent.com/FlafyDev/auto-nong-indexes/v2/auto-nong-index.min.json", false, true});
		out.push_back({"https://raw.githubusercontent.com/FlafyDev/auto-nong-indexes/v2/sfh-index.min.json", false, true});
		return out;
	}
	for (auto& e : *it)
	{
		if (!e.is_object() || !e.contains("url") || !e["url"].is_string() || !e.contains("userAdded") || !e["userAdded"].is_boolean() ||
			!e.contains("enabled") || !e["enabled"].is_boolean())
			continue;
		out.push_back({e["url"].get<std::string>(), e["userAdded"].get<bool>(), e["enabled"].get<bool>()});
	}
	return out;
}

void Settings::setIndexes(const std::vector<index::IndexSource>& v)
{
	load();
	nlohmann::json arr = nlohmann::json::array();
	for (auto& s : v)
		arr.push_back({{"url", s.m_url}, {"userAdded", s.m_userAdded}, {"enabled", s.m_enabled}});
	m_settings["indexes"] = arr;
	saveSettings();
}

static int intSetting(const nlohmann::json& j, const char* key, int def, int min)
{
	auto it = j.find(key);
	int v = it != j.end() && it->is_number_integer() ? it->get<int>() : def;
	return v < min ? min : v;
}

static bool boolSetting(const nlohmann::json& j, const char* key, bool def)
{
	auto it = j.find(key);
	return it != j.end() && it->is_boolean() ? it->get<bool>() : def;
}

int Settings::requestTimeout() { load(); return intSetting(m_settings, "request-timeout", 60, 30); }
int Settings::downloadTimeout() { load(); return intSetting(m_settings, "download-timeout", 60, 30); }
bool Settings::oldLabelDisplay() { load(); return boolSetting(m_settings, "old-label-display", false); }
bool Settings::fixEmptySize() { load(); return boolSetting(m_settings, "fix-empty-size", true); }
bool Settings::autocompleteMetadata() { load(); return boolSetting(m_settings, "autocomplete-metadata", false); }

void Settings::setInt(const std::string& key, int v)
{
	load();
	m_settings[key] = v;
	saveSettings();
}

void Settings::setBool(const std::string& key, bool v)
{
	load();
	m_settings[key] = v;
	saveSettings();
}

nlohmann::json Settings::getSaved(const std::string& key, const nlohmann::json& def)
{
	load();
	auto it = m_saved.find(key);
	return it == m_saved.end() ? def : *it;
}

void Settings::setSaved(const std::string& key, const nlohmann::json& value)
{
	load();
	m_saved[key] = value;
	saveSaved();
}

std::string random_string(size_t length)
{
	static constexpr std::string_view charset = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
	static std::mt19937_64 rng{std::random_device{}()};
	std::uniform_int_distribution<size_t> dist(0, charset.size() - 1);
	std::string out;
	out.reserve(length);
	for (size_t i = 0; i < length; i++)
		out += charset[dist(rng)];
	return out;
}

std::optional<std::string> getDomainFromUrl(const std::string& url)
{
	static const std::regex re(R"(^(?:.*?\/\/)?([^\/:]+))");
	std::smatch match;
	if (std::regex_search(url, match, re) && match.size() > 1)
		return match[1].str();
	return std::nullopt;
}

std::string pathToString(const fs::path& p)
{
	const auto u8 = p.u8string();
	return std::string(u8.begin(), u8.end());
}

fs::path stringToPath(const std::string& s)
{
	return fs::u8path(s);
}

bool pathExists(const fs::path& p)
{
	std::error_code ec;
	return !p.empty() && fs::exists(p, ec);
}

bool pathIsDir(const fs::path& p)
{
	std::error_code ec;
	return fs::is_directory(p, ec);
}

void syncFs()
{
#ifdef __EMSCRIPTEN__
	EM_ASM({ if (Module.odSyncfs) Module.odSyncfs(); else FS.syncfs(false, function() {}); });
#endif
}

bool writeString(const fs::path& p, const std::string& data, std::string* err)
{
	if (!GameToolbox::writeSaveFile(pathToString(p), data))
	{
		if (err) *err = "Unable to write file " + pathToString(p);
		return false;
	}
	return true;
}

bool writeBinary(const fs::path& p, const std::vector<uint8_t>& data, std::string* err)
{
	std::ofstream f(p, std::ios::binary | std::ios::trunc);
	if (!f)
	{
		if (err) *err = "Unable to open file " + pathToString(p);
		return false;
	}
	f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
	f.close();
	if (!f)
	{
		if (err) *err = "Unable to write file " + pathToString(p);
		return false;
	}
	syncFs();
	return true;
}

std::optional<nlohmann::json> readJson(const fs::path& p, std::string* err)
{
	std::ifstream f(p, std::ios::binary);
	if (!f)
	{
		if (err) *err = "Unable to open file";
		return std::nullopt;
	}
	std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	auto j = nlohmann::json::parse(data, nullptr, false);
	if (j.is_discarded())
	{
		if (err) *err = "Invalid JSON";
		return std::nullopt;
	}
	return j;
}

}  // namespace jukebox
