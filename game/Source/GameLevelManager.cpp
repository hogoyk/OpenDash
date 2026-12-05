#include "GameToolbox/scenetime.h"
#include "GameLevelManager.h"
#include "LevelNameFilter.h"
#include <filesystem>
#include <functional>
#include <unordered_map>
#include "GameToolbox/savefile.h"
#include <memory>
#include "GameToolbox/gdsave.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include "AlertLayer.h"
#include <climits>
#include <algorithm>
#include "external/base64.h"
#include "external/json.hpp"
#include "DeathTracker.h"
#include "axmol/platform/FileUtils.h"
#include <cstring>
#include <random>
#include <fmt/format.h>

#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "GJGameLevel.h"
#include "LocalLevelManager.h"
#include "GJAccountManager.h"
#include "GameManager.h"
#include "LevelTools.h"
#include "GJSearchObject.h"
#include "GJUserScore.h"
#include "GJMapPack.h"
#include "MusicDownloadManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GetGJRewards.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"

static double nowSeconds()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::vector<std::string> splitStr(std::string_view s, std::string_view sep)
{
	std::vector<std::string> out;
	size_t p = 0;
	for (;;)
	{
		size_t q = s.find(sep, p);
		out.emplace_back(s.substr(p, q == std::string_view::npos ? std::string_view::npos : q - p));
		if (q == std::string_view::npos)
			break;
		p = q + sep.size();
	}
	return out;
}

static std::map<std::string, std::string> responseToDict(std::string_view s, std::string_view sep)
{
	std::map<std::string, std::string> out;
	auto parts = splitStr(s, sep);
	for (size_t i = 0; i + 1 < parts.size(); i += 2)
		out[parts[i]] = parts[i + 1];
	return out;
}

GameLevelManager* GameLevelManager::getInstance()
{
	static GameLevelManager* inst = nullptr;
	if (!inst)
	{
		inst = new GameLevelManager();
		inst->loadLevelsFromDisk();
	}
	return inst;
}

// GameLevelManager::getOnlineLevels (:283897-284120) + writeSpecialFilters (:264015-264080)
void GameLevelManager::getOnlineLevels(GJSearchObject* s)
{
	const std::string key = s->getKey();
	if (_activeLists.contains(key))
		return;
	_activeLists.insert(key);

	if (s->_screenID == kGJSearchTypeUsers)
	{
		// getUsers (:281222-281283): "&str=%s&total=%i&page=%i&secret=%s"
		std::string post = GameToolbox::getBasePostString()
			+ fmt::format("&str={}&total={}&page={}&secret={}", ax::utils::urlEncode(s->_searchQuery), 0, s->_page, GameToolbox::kGJSecret);
		GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJUsers20.php", post, ax::network::HttpRequest::Type::POST,
			[key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				auto self = GameLevelManager::getInstance();
				self->_activeLists.erase(key);
				std::string body = "-1";
				if (auto str = GameToolbox::getResponse(response)) body = *str;
				self->handleUsersResponse(key, body);
			});
		return;
	}
	if (s->_screenID == kGJSearchTypeMapPack)
	{
		// GameLevelManager::getMapPacks (2.2081 0x14f4f0): "&page=%i&secret=%s" after the base post string
		std::string post = GameToolbox::getBasePostString() + fmt::format("&page={}&secret={}", s->_page, GameToolbox::kGJSecret);
		GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJMapPacks21.php", post, ax::network::HttpRequest::Type::POST,
			[key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				auto self = GameLevelManager::getInstance();
				self->_activeLists.erase(key);
				std::string body = "-1";
				if (auto str = GameToolbox::getResponse(response)) body = *str;
				self->handleMapPacksResponse(key, body);
			});
		return;
	}
	if (s->_searchMode == 1)
	{
		// getLevelLists (:283817-283881): "&str=%s&type=%i&page=%i&secret=%s" + writeSpecialFilters
		std::string post = GameToolbox::getBasePostString()
			+ fmt::format("&str={}&type={}&page={}&secret={}", ax::utils::urlEncode(s->_searchQuery), (int)s->_screenID, s->_page, GameToolbox::kGJSecret)
			+ specialFilters(s);
		GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJLevelLists.php", post, ax::network::HttpRequest::Type::POST,
			[key](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				auto self = GameLevelManager::getInstance();
				self->_activeLists.erase(key);
				std::string body = "-1";
				if (auto str = GameToolbox::getResponse(response)) body = *str;
				self->handleListsResponse(key, body);
			});
		return;
	}

	// the safe (2.2091 0x22ab80): types 32 / 33 / 34 = daily / weekly / event; the uncompleted filter lists the completed
	// "dstar_<id>" ids in the type's range, and sends 0 (no list) when none is completed
	const int type = (int)s->_screenID;
	const int safe = (type >= kGJSearchTypeType32 && type <= kGJSearchTypeType34) ? type - kGJSearchTypeType32 : -1;
	int uncompleted = 0;
	std::string completedLevels = "(";
	if (safe >= 0 && s->_uncompletedFilter)
	{
		const int lo = safe == 0 ? 0 : safe == 1 ? 100000 : 200000;
		const int hi = safe == 0 ? 100000 : safe == 1 ? 200000 : 0x7FFFFFFF;
		std::string ids;
		// (GD walks the dict's keys with strncmp(key, "dstar_", 6) + atoi(key + 6); OpenDash keeps them as the bools
		// "gsm_cl_<key>", here in key order - a set to the server either way)
		for (const std::string& k : GameManager::getInstance()->trueBoolKeysWithPrefix("gsm_cl_dstar_"))
		{
			const int id = std::atoi(k.c_str());
			if (id > lo && id <= hi)
			{
				if (!ids.empty()) ids += ",";
				ids += fmt::format("{}", id);
			}
		}
		completedLevels += ids + ")";
		uncompleted = ids.empty() ? 0 : 1;
	}
	// (other types: uncompleted / onlyCompleted need GameLevelManager::getCompletedLevels, not ported: sent as 0)

	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&type={}&str={}&diff={}&len={}&page={}&total={}&uncompleted={}&onlyCompleted={}&featured={}&original={}&twoPlayer={}&coins={}",
		type, ax::utils::urlEncode(s->_searchQuery), s->_difficulty, s->_length, s->_page, 0, uncompleted, 0,
		(int)s->_featuredFilter, (int)s->_originalFilter, (int)s->_twoPlayerFilter, (int)s->_coinsFilter);
	// the safe: "&active=%i" = the active daily / weekly / event id (+0x3c0 / +0x3cc / +0x3d8)
	if (safe >= 0) post += fmt::format("&active={}", _daily[safe].active);
	if (s->_epicFilter) post += "&epic=1";
	if (s->_legendaryFilter) post += "&legendary=1";
	if (s->_mythicFilter) post += "&mythic=1";
	if (s->_songFilter)
	{
		post += fmt::format("&song={}", s->_songID);
		if (s->_customSongFilter) post += "&customSong=1";
	}
	post += specialFilters(s);
	if (uncompleted) post += "&completedLevels=" + completedLevels;
	post += fmt::format("&secret={}", GameToolbox::kGJSecret);

	// OpenDash-only: the unmoderated Recent tab drops levels with NSFW names (LevelNameFilter.h)
	const bool filterNames = s->_screenID == kGJSearchTypeRecent;
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJLevels21.php", post, ax::network::HttpRequest::Type::POST,
		[key, filterNames](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeLists.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response))
				body = *str;
			self->handleLevelsResponse(key, body, filterNames);
		});
}

// writeSpecialFilters (:264015-264080): star / noStar, demonFilter (PC 0x14da8d mapping)
std::string GameLevelManager::specialFilters(GJSearchObject* s)
{
	std::string out;
	if (s->_searchMode == 1) out += fmt::format("&diff={}", s->_difficulty);
	if (s->_starFilter) out += "&star=1";
	else if (s->_noStarFilter) out += "&noStar=1";
	if (s->_demonFilter > 0)
	{
		static const int kDemon[5] = {3, 1, 2, 4, 5};
		const int v = s->_demonFilter - 6;
		out += fmt::format("&demonFilter={}", (v >= 0 && v <= 4) ? kDemon[v] : 0);
	}
	return out;
}

// onGetUsersCompleted (:274665-274730): "users#total:offset:count", users "|" separated "key:value"
void GameLevelManager::handleUsersResponse(const std::string& key, const std::string& response)
{
	auto parts = splitStr(response, "#");
	if (response == "-1" || parts.size() <= 1)
	{
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}
	StoredResult result;
	auto info = splitStr(parts[1], ":");
	if (info.size() > 2)
	{
		result.page.total = GameToolbox::stoi(info[0]);
		result.page.offset = GameToolbox::stoi(info[1]);
		result.page.count = GameToolbox::stoi(info[2]);
	}
	for (const auto& rec : splitStr(parts[0], "|"))
	{
		if (rec.empty()) continue;
		if (GJUserScore* u = GJUserScore::createWithResponse(rec))
		{
			storeUserName(u->_userID, u->_accountID, u->_userName);
			result.users.emplace_back(u);
		}
	}
	result.time = nowSeconds();
	_stored[key] = result;
	if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFinished(_stored[key], key);
}

// onGetLevelListsCompleted (:286171-286281): "lists#users#total:offset:count#hash"
void GameLevelManager::handleListsResponse(const std::string& key, const std::string& response)
{
	auto parts = splitStr(response, "#");
	if (response == "-1" || parts.size() <= 3)
	{
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}
	for (const auto& u : splitStr(parts[1], "|"))
	{
		auto f = splitStr(u, ":");
		if (f.size() > 2)
			storeUserName(GameToolbox::stoi(f[0]), GameToolbox::stoi(f[2]), f[1]);
	}
	StoredResult result;
	auto info = splitStr(parts[2], ":");
	if (info.size() > 2)
	{
		result.page.total = GameToolbox::stoi(info[0]);
		result.page.offset = GameToolbox::stoi(info[1]);
		result.page.count = GameToolbox::stoi(info[2]);
	}
	for (const auto& rec : splitStr(parts[0], "|"))
	{
		if (rec.empty()) continue;
		auto d = responseToDict(rec, ":");
		auto get = [&](const char* k) { auto it = d.find(k); return it == d.end() ? std::string() : it->second; };
		auto l = std::make_shared<GJLevelList>();
		l->listID = GameToolbox::stoi(get("1"));
		l->name = get("2");
		l->description = get("3");
		l->version = GameToolbox::stoi(get("5"));
		l->difficulty = d.contains("7") ? GameToolbox::stoi(get("7")) : -1;
		l->downloads = GameToolbox::stoi(get("10"));
		l->likes = GameToolbox::stoi(get("14"));
		l->featured = GameToolbox::stoi(get("19")) != 0;
		l->uploadDate = GameToolbox::stoi(get("28"));
		l->updateDate = GameToolbox::stoi(get("29"));
		l->accountID = GameToolbox::stoi(get("49"));
		l->userName = get("50");
		for (const auto& id : splitStr(get("51"), ","))
			if (!id.empty()) l->levels.push_back(GameToolbox::stoi(id));
		l->reward = GameToolbox::stoi(get("55"));
		l->rewardCount = GameToolbox::stoi(get("56"));
		result.lists.push_back(l);
	}
	result.time = nowSeconds();
	_stored[key] = result;
	if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFinished(_stored[key], key);
}

// GameLevelManager::onGetMapPacksCompleted (2.2081 0x14f700): "packs#users#hash" (-1 on failure). The hash is SHA-1 hex
// over each pack's first and last id char, stars and coins, then the level checksum's salt.
void GameLevelManager::handleMapPacksResponse(const std::string& key, const std::string& response)
{
	auto parts = splitStr(response, "#");
	if (response == "-1" || parts.size() <= 2)
	{
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}

	StoredResult result;
	std::string chk;
	for (const auto& rec : splitStr(parts[0], "|"))
	{
		if (rec.empty())
			continue;
		auto pack = GJMapPack::create(responseToDict(rec, ":"));
		const std::string id = std::to_string(pack->packID);
		chk += id.front();
		chk += id.back();
		chk += std::to_string(pack->stars);
		chk += std::to_string(pack->coins);
		result.packs.push_back(pack);
	}
	chk += "xI25fpAapCQg";
	const std::string hash = ax::utils::computeDigest(chk, "sha1", ax::utils::DigestPresent::Hex);
	if (hash != parts[2])
	{
		GameToolbox::netLog(fmt::format("MAP PACK CHECKSUM MISMATCH {} vs {}", hash, parts[2]));
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}

	// map packs are one unpaged list (no total:offset:count in the response)
	result.page.total = result.page.count = (int)result.packs.size();
	result.time = nowSeconds();
	_stored[key] = result;
	if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFinished(_stored[key], key);
}

// onGetOnlineLevelsCompleted (:270802-270960): "levels#users#songs#total:offset:count#hash"
void GameLevelManager::handleLevelsResponse(const std::string& key, const std::string& response, bool filterNames)
{
	auto parts = splitStr(response, "#");
	if (response == "-1" || parts.size() <= 4)
	{
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}

	// users: "userID:name:accountID|..." (storeUserName :261730-261770)
	for (const auto& u : splitStr(parts[1], "|"))
	{
		auto f = splitStr(u, ":");
		if (f.size() > 2)
			storeUserName(GameToolbox::stoi(f[0]), GameToolbox::stoi(f[2]), f[1]);
	}
	// songs: "~:~" separated SongInfoObjects (createSongsInfo :397762)
	if (!parts[2].empty())
		for (const auto& song : splitStr(parts[2], "~:~"))
			if (!song.empty())
				MusicDownloadManager::getInstance()->storeSongInfo(SongInfo::parse(song));

	StoredResult result;
	auto info = splitStr(parts[3], ":");
	if (info.size() > 2)
	{
		result.page.total = GameToolbox::stoi(info[0]);
		result.page.offset = GameToolbox::stoi(info[1]);
		result.page.count = GameToolbox::stoi(info[2]);
	}

	// checksum: per level the first and last digit of its id, its stars and coin verification,
	// then the salt "xI25fpAapCQg", SHA-1 hex (:270931-270991)
	std::string chk;
	if (!parts[0].empty())
	{
		for (const auto& lvlStr : splitStr(parts[0], "|"))
		{
			GJGameLevel* level = GJGameLevel::createWithResponse(lvlStr);
			if (!level)
				continue;
			const std::string id = std::to_string(level->_levelID);
			chk += id.front();
			chk += id.back();
			chk += std::to_string(level->_stars);
			chk += std::to_string((int)level->_verifiedCoins);
			level->_levelCreator = userNameForUserID(level->_playerID);
			level->_accountID = accountIDForUserID(level->_playerID);
			if (filterNames && (LevelNameFilter::isBlocked(level->_levelName) || LevelNameFilter::isBlocked(level->_levelCreator)))
			{
				delete level;   // still part of the checksum above
				continue;
			}
			result.levels.push_back(saveLevel(level));
		}
	}
	chk += "xI25fpAapCQg";
	const std::string hash = ax::utils::computeDigest(chk, "sha1", ax::utils::DigestPresent::Hex);
	if (hash != parts[4])
	{
		GameToolbox::netLog(fmt::format("CHECKSUM MISMATCH {} vs {}", hash, parts[4]));
		if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFailed(key);
		return;
	}

	result.time = nowSeconds();
	_stored[key] = result;
	if (_levelManagerDelegate) _levelManagerDelegate->loadLevelsFinished(_stored[key], key);
}

// getStoredOnlineLevels + isTimeValid(key, 3600)
const GameLevelManager::StoredResult* GameLevelManager::getStoredOnlineLevels(const std::string& key) const
{
	auto it = _stored.find(key);
	if (it == _stored.end() || nowSeconds() - it->second.time > 3600.0)
		return nullptr;
	return &it->second;
}

void GameLevelManager::resetTimerForKey(const std::string& key)
{
	_stored.erase(key);
}

GJGameLevel* GameLevelManager::getSavedLevel(int levelID) const
{
	auto it = _saved.find(levelID);
	return it == _saved.end() ? nullptr : it->second;
}

// Keep one object per level id: a newer listing refreshes the stats, the downloaded data and the
// local progress survive.
GJGameLevel* GameLevelManager::saveLevel(GJGameLevel* level)
{
	auto it = _saved.find(level->_levelID);
	if (it == _saved.end())
	{
		// saveFetchedLevels (:270774-270779): a level not saved before shows 100 % if it was completed
		if (GameStatsManager::hasCompletedLevel(level))
			level->_normalPercent = 100.f;
		_saved[level->_levelID] = level;
		return level;
	}
	GJGameLevel* old = it->second;
	if (old == level)
		return old;
	mergeSavedLevel(old, level);
	updateLevelRewards(old);   // saveFetchedLevels (:270770) on the refreshed saved level
	return old;
}

// The merge both saveLevel branches do (GameLevelManager::saveLevel 0x2209a0): the fresh copy takes the saved copy's local
// progress and settings, then replaces it in place (one object per level). `level` is deleted.
void GameLevelManager::mergeSavedLevel(GJGameLevel* old, GJGameLevel* level)
{
	std::string levelString = level->_levelString.empty() ? old->_levelString : level->_levelString;
	const float normal = std::max(old->_normalPercent, level->_normalPercent);
	const float practice = std::max(old->_practicePercent, level->_practicePercent);
	const int orbCompletion = std::max(old->_orbCompletion, level->_orbCompletion);
	const int newNormal2 = std::max(old->_newNormalPercent2, level->_newNormalPercent2);
	const int attempts = std::max(old->_attempts, level->_attempts);
	const int jumps = std::max(old->_jumps, level->_jumps);
	// (GJGameLevel::handleStatsConflict 0x16fb60: the better record of each)
	const int bestTime = old->_bestTime && level->_bestTime ? std::min(old->_bestTime, level->_bestTime)
															: std::max(old->_bestTime, level->_bestTime);
	const int bestPoints = std::max(old->_bestPoints, level->_bestPoints);
	std::string creator = level->_levelCreator.empty() || level->_levelCreator == "-" ? old->_levelCreator : level->_levelCreator;
	const int accountID = level->_accountID ? level->_accountID : old->_accountID;
	const bool favourite = old->_favourite;
	const int order = old->_levelOrder, folder = old->_folder;
	const bool ldm = old->_lowDetailModeToggled, noShake = old->_disableShake;
	// the death tracker stays with the saved copy (a fresh download only brings the server's marker value)
	GJGameLevel::DeathData deaths = old->_deathData;
	if (level->_deathData.k151 != 1000) deaths.k151 = level->_deathData.k151;
	*old = *level;
	old->_deathData = deaths;
	old->_lowDetailModeToggled = ldm;
	old->_disableShake = noShake;
	old->_favourite = favourite;
	old->_levelOrder = order;
	old->_folder = folder;
	old->_levelString = levelString;
	old->_normalPercent = normal;
	old->_practicePercent = practice;
	old->_orbCompletion = orbCompletion;
	old->_newNormalPercent2 = newNormal2;
	old->_attempts = attempts;
	old->_jumps = jumps;
	old->_bestTime = bestTime;
	old->_bestPoints = bestPoints;
	old->_levelCreator = creator;
	old->_accountID = accountID;
	delete level;
}

// GameLevelManager::updateLevelRewards (gd-ida-decomp.cpp:270691): records a completed level's completion and coins; a
// rated level pays any orbs still owed on its m_orbCompletion.
void GameLevelManager::updateLevelRewards(GJGameLevel* level)
{
	if (!level)
		return;
	bool changed = false;
	if (GameStatsManager::hasCompletedLevel(level))
	{
		level->_normalPercent = 100.f;
		if (level->_demon && !GameStatsManager::hasCompletedDemonLevel(level))
		{
			GameStatsManager::completedDemonLevel(level);
			changed = true;
		}
		if (level->_stars > 0 && !GameStatsManager::hasCompletedStarLevel(level))
		{
			GameStatsManager::completedStarLevel(level);
			changed = true;
		}
		GameStatsManager::checkCoinsForLevel(level, true);
	}
	if (level->_stars > 0 && GameStatsManager::awardCurrencyForLevel(level, false) > 0)
		changed = true;
	if (changed)
		GameStatsManager::save();
}

void GameLevelManager::storeUserName(int userID, int accountID, const std::string& name)
{
	_userNames[userID] = {accountID, name};
}

// userNameForUserID: "-" when unknown (shown in (90,255,255) by the cells)
std::string GameLevelManager::userNameForUserID(int userID) const
{
	auto it = _userNames.find(userID);
	return it == _userNames.end() ? "-" : it->second.second;
}

std::string GameLevelManager::tryGetUsername(int accountID) const
{
	if (accountID == 0)
		return "-";
	for (const auto& [userID, entry] : _userNames)
		if (entry.first == accountID)
			return entry.second;
	return "-";
}

int GameLevelManager::accountIDForUserID(int userID) const
{
	auto it = _userNames.find(userID);
	return it == _userNames.end() ? 0 : it->second.first;
}

// GameLevelManager::downloadLevel (:280157-280290): "&levelID=%i&inc=%i&secret=%s"; a first download adds "&rs=<10 random>&chk="
// base64EncodeEnc(sha1("%i%i%s%i%s%i%s" id, inc, rs, accountID, udid, uuid, "xI25fpAapCQg"), "41274")
void GameLevelManager::downloadLevel(int levelID, int dailyID)
{
	if (_downloading.contains(levelID))
		return;
	_downloading.insert(levelID);

	GJGameLevel* saved = getSavedLevel(levelID);
	const int inc = (saved && !saved->_levelString.empty()) ? 0 : 1;
	std::string base = GameToolbox::getBasePostString();
	std::string post = base + fmt::format("&levelID={}&inc={}&secret={}", levelID, inc, GameToolbox::kGJSecret);
	if (levelID > 0)
	{
		if (dailyID > 0) post += fmt::format("&dailyID={}", dailyID);
		if (dailyID > 200000) post += "&rchk=" + randomCheck();
	}
	if (inc)
	{
		static const char kChars[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
		std::random_device rd;
		std::string rs;
		for (int i = 0; i < 10; i++) rs += kChars[rd() % (sizeof(kChars) - 1)];
		const std::string udid = GameManager::getInstance()->get<std::string>("udid");
		const std::string sha = ax::utils::computeDigest(fmt::format("{}{}{}{}{}{}{}", levelID, inc, rs, std::max(0, GameToolbox::accountID()), udid, GameToolbox::accountUserID(), "xI25fpAapCQg"), "sha1",
			ax::utils::DigestPresent::Hex);
		static const char kKey[] = "41274";
		std::string x = sha;
		for (size_t i = 0; i < x.size(); i++) x[i] ^= kKey[i % 5];
		std::string chk = ax::utils::base64Encode(x.data(), x.size());
		for (char& c : chk) c = c == '+' ? '-' : c == '/' ? '_' : c;
		post += fmt::format("&rs={}&chk={}", rs, chk);
	}

	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/downloadGJLevel22.php", post, ax::network::HttpRequest::Type::POST,
		[levelID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_downloading.erase(levelID);
			auto str = GameToolbox::getResponse(response);
			GJGameLevel* level = nullptr;
			if (str)
			{
				const std::string data = str->substr(0, str->find('#'));
				level = GJGameLevel::createWithResponse(data);
				// (-1 / -2 / -3: the reply is the current daily / weekly / event level under its own id)
				if (level && ((levelID > 0 && level->_levelID != levelID) || level->_levelString.empty()))
				{
					delete level;
					level = nullptr;
				}
			}
			if (!level)
			{
				int code = -1;
				if (response)
				{
					auto buf = response->getResponseData();
					code = GameToolbox::stoi(std::string(buf->begin(), buf->end()));
				}
				if (self->_levelDownloadDelegate) self->_levelDownloadDelegate->levelDownloadFailed(code);
				return;
			}
			// processOnDownloadLevelCompleted (2.2091 0x232220): the 4th '#' section goes to storeUserNames
			// ("userID:name:accountID|..."); OpenDash's cells read the creator from the level
			{
				const auto sections = splitStr(*str, "#");
				if (sections.size() > 3)
					for (const auto& u : splitStr(sections[3], "|"))
						if (auto f = splitStr(u, ":"); f.size() > 2)
							self->storeUserName(GameToolbox::stoi(f[0]), GameToolbox::stoi(f[2]), f[1]);
				if (level->_levelCreator.empty() || level->_levelCreator == "-")
				{
					auto it = self->_userNames.find(level->_playerID);
					if (it != self->_userNames.end())
					{
						level->_levelCreator = it->second.second;
						if (!level->_accountID) level->_accountID = it->second.first;
					}
				}
			}
			// processOnDownloadLevelCompleted (2.2091 0x232220): -1 / -2 / -3 save the level in the daily levels (saveLevel's
			// dailyID branch) and raise the active daily / weekly / event id to its daily id, then levelDownloadFinished
			if (levelID >= -3 && levelID <= -1)
			{
				if (level->_LDM && GameManager::getInstance()->getGameVariable("0108")) level->_lowDetailModeToggled = true;
				int& active = self->_daily[-levelID - 1].active;
				GJGameLevel* saved = self->saveDailyLevel(level);
				if (active < saved->_dailyNumber) active = saved->_dailyNumber;
				self->saveLevelsToDisk();
				if (self->_levelDownloadDelegate) self->_levelDownloadDelegate->levelDownloadFinished(saved);
				return;
			}
			if (GJGameLevel* old = self->getSavedLevel(levelID))
			{
				// keep the listing's creator name (the download response has none)
				level->_levelCreator = old->_levelCreator;
				level->_accountID = old->_accountID;
			}
			const bool fresh = !self->getSavedLevel(levelID) || self->getSavedLevel(levelID)->_levelString.empty();
			// GameLevelManager download (IDA :271778-271784): a level with Low Detail objects (+408) gets its LDM (+409)
			// switched on when the "Enable Low Detail" option (gv 0108) is set
			if (level->_LDM && GameManager::getInstance()->getGameVariable("0108")) level->_lowDetailModeToggled = true;
			// processOnDownloadLevelCompleted (2.2091 Android 0x858d68): the response's 7th '#' section is the level's death
			// data (applyDeathBlob); its leading value goes to the level (+0x6d4) when >= 0
			{
				std::vector<std::string> parts;
				size_t a = 0;
				for (size_t b; (b = str->find('#', a)) != std::string::npos; a = b + 1) parts.push_back(str->substr(a, b - a));
				parts.push_back(str->substr(a));
				if (parts.size() > 6 && !parts[6].empty())
				{
					const int v = self->applyDeathBlob(levelID, parts[6]);
					if (v >= 0) level->_deathData.k151 = v;
				}
			}
			// saveLevel (0x2209a0): a level with a daily id is kept with the daily levels. processOnDownloadLevelCompleted: an event
			// level (daily id > 200000) with a 9th '#' section carries its chest: "data|hash" -> FUN_25fc10 -> GameStatsManager FUN_2e67b0
			if (level->_dailyNumber > 200000)
			{
				const auto sections = splitStr(*str, "#");
				if (sections.size() > 8)
					if (auto f = splitStr(sections[8], "|"); f.size() > 1)
						GameStatsManager::eventChestReceived(level->_dailyNumber, f[0], f[1]);
			}
			if (level->_dailyNumber > 0)
			{
				GJGameLevel* saved = self->saveDailyLevel(level);
				self->saveLevelsToDisk();
				if (self->_levelDownloadDelegate) self->_levelDownloadDelegate->levelDownloadFinished(saved);
				return;
			}
			GJGameLevel* saved = self->saveLevel(level);
			if (fresh && level->_LDM && GameManager::getInstance()->getGameVariable("0108")) saved->_lowDetailModeToggled = true;
			if (fresh)
			{
				int hi = 0;
				for (auto& [id, s] : self->_saved) if (s != saved) hi = std::max(hi, s->_levelOrder);
				saved->_levelOrder = hi + 1;
			}
			self->saveLevelsToDisk();
			if (self->_levelDownloadDelegate) self->_levelDownloadDelegate->levelDownloadFinished(saved);
		});
}

// ------------------------------------------------------------------------------------------------
// daily / weekly / event levels (GD 2.2091)

// GameManager::init (2.2091 0x276489-0x27650b): ebx = m_playerUserID (+0x2b4 - +0x2b8);
// +0x3a0 - +0x3a4 = (int)((float)rand() / 32767 * 1000000 + floorf((float)userID / 10000)), set once per run
int GameLevelManager::sessionCheckValue()
{
	static const int value = [] {
		const float user = std::floor((float)GameToolbox::accountUserID() / 10000.f);
		std::random_device rd;
		const int r = (int)(rd() % 32768u);   // (rand(): 0..32767)
		return (int)((float)r / 32767.f * 1000000.f + user);
	}();
	return value;
}

std::string GameLevelManager::randomCheck()
{
	// ZipUtils::base64EncodeEnc: base64 of (data XOR key), URL-safe alphabet
	static const char kKey[] = "59182";
	std::string x = std::to_string(sessionCheckValue());
	for (size_t i = 0; i < x.size(); i++) x[i] ^= kKey[i % 5];
	std::string enc = ax::utils::base64Encode(x.data(), x.size());
	for (char& c : enc) c = c == '+' ? '-' : c == '/' ? '_' : c;
	return genRandom(5) + enc;
}

// getGJDailyLevelState (2.2091 0x25f690): false while that type's request is in flight (isDLActive)
bool GameLevelManager::getGJDailyLevelState(int type)
{
	if (_dailyStateActive.contains(type))
		return false;
	_dailyStateActive.insert(type);
	const std::string post = GameToolbox::getBasePostString() + fmt::format("&secret={}&type={}&chk={}", GameToolbox::kGJSecret, type, randomCheck());
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJDailyLevel.php", post, ax::network::HttpRequest::Type::POST,
		[type](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// the reply handler (0x2602d0)
			auto self = GameLevelManager::getInstance();
			self->_dailyStateActive.erase(type);
			const std::string str = GameToolbox::getResponse(response).value_or("-1");
			auto fail = [&](int error) { if (self->_dailyDelegate) self->_dailyDelegate->dailyStatusFailed(type, error); };
			if (str == "-1") return fail(-1);
			if (str == "-2") return fail(3);
			std::vector<std::string> f;
			size_t a = 0;
			for (size_t b; (b = str.find('|', a)) != std::string::npos; a = b + 1) f.push_back(str.substr(a, b - a));
			f.push_back(str.substr(a));
			if (f.size() < (type == 2 ? 4u : 2u)) return fail(-1);
			const int id = GameToolbox::stoi(f[0]);
			const int secs = GameToolbox::stoi(f[1]);
			if (type == 0 || type == 1 || type == 2)
			{
				// _ftime64: seconds + millitm / 1000 + the reply's seconds, truncated
				const auto now = std::chrono::system_clock::now().time_since_epoch();
				const double t = (double)std::chrono::duration_cast<std::chrono::milliseconds>(now).count() / 1000.0;
				self->_daily[type].timeLeft = (int)(t + (double)secs);
				self->_daily[type].id = id;
				if (id > self->_contentStatus[type]) self->_contentStatus[type] = id;
				if (id > self->_contentSeen[type]) self->_contentSeen[type] = id;
			}
			if (type == 2)
			{
				// the event chest: FUN_25fc10(f[2], f[3]) decodes it, null = failed; GSM FUN_2e67b0(id, item) stores it
				if (!GameStatsManager::eventChestReceived(id, f[2], f[3]))
					return fail(-1);
			}
			if (self->_dailyDelegate) self->_dailyDelegate->dailyStatusFinished(type);
		});
	return true;
}

// getGJSecretReward (0x25be60): the Wraith's code is the rewardKey; the server checks it.
bool GameLevelManager::getGJSecretReward(const std::string& rewardKey)
{
	if (_secretRewardActive)
		return false;
	_secretRewardActive = true;
	const std::string post = GameToolbox::getBasePostString() +
		fmt::format("&rewardKey={}&secret={}&chk={}", rewardKey, GameToolbox::kGJSecret, randomCheck());
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJSecretReward.php", post, ax::network::HttpRequest::Type::POST,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// 0x25c1f0
			auto self = GameLevelManager::getInstance();
			self->_secretRewardActive = false;
			const std::string str = GameToolbox::getResponse(response).value_or("-1");
			// 0x25c620: "data|hash", decoded like the event chest
			GJRewardItem* item = nullptr;
			if (str != "-1")
			{
				std::vector<std::string> f;
				size_t a = 0;
				for (size_t b; (b = str.find('|', a)) != std::string::npos; a = b + 1) f.push_back(str.substr(a, b - a));
				f.push_back(str.substr(a));
				if (f.size() >= 2)
					item = GameStatsManager::decodeEventChest(f[0], f[1]);
			}
			if (!item)
			{
				if (self->_onlineRewardDelegate) self->_onlineRewardDelegate->onlineRewardStatusFailed();
				return;
			}
			const std::string key = fmt::format("o_secret_{}", (unsigned)item->_chestID);
			GameStatsManager::setSpecialChestForKey(key, item);
			if (self->_onlineRewardDelegate) self->_onlineRewardDelegate->onlineRewardStatusFinished(key);
		});
	return true;
}

// getGJContentStatus (2.2091 0x2313d0, reply 0x2316e0)
void GameLevelManager::getContentStatus()
{
	if (_contentStatusActive)
		return;
	_contentStatusActive = true;
	const std::string post = GameToolbox::getBasePostString() + fmt::format("&secret={}&special=1", GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJContentStatus.php", post, ax::network::HttpRequest::Type::POST,
		[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_contentStatusActive = false;
			self->_contentStatusLoaded = true;   // +0x3f0
			const std::string str = GameToolbox::getResponse(response).value_or("-1");
			if (str == "-1")
				return;   // (no delegate call)
			std::vector<std::string> f;
			size_t a = 0;
			for (size_t b; (b = str.find(',', a)) != std::string::npos; a = b + 1) f.push_back(str.substr(a, b - a));
			f.push_back(str.substr(a));
			for (size_t i = 0; i < 5 && i < f.size(); i++) self->_contentStatus[i] = GameToolbox::stoi(f[i]);
			if (!self->_contentSeenSeeded && f.size() >= 4)
			{
				for (int i = 0; i < 4; i++) self->_contentSeen[i] = self->_contentStatus[i];
				self->_contentSeenSeeded = true;
			}
			if (self->_contentStatusDelegate) self->_contentStatusDelegate();
		});
}

GJGameLevel* GameLevelManager::getSavedDailyLevel(int dailyID) const
{
	auto it = _dailyLevels.find(dailyID);
	return it == _dailyLevels.end() ? nullptr : it->second;
}

// saveLevel (2.2091 0x2209a0), dailyID > 0: a saved copy of the same level id hands its local progress to the new one,
// which takes its place in m_dailyLevels (OpenDash keeps the saved object and refreshes it in place)
GJGameLevel* GameLevelManager::saveDailyLevel(GJGameLevel* level)
{
	if (level->_dailyNumber < 1)
		return saveLevel(level);
	auto it = _dailyLevels.find(level->_dailyNumber);
	if (it == _dailyLevels.end())
	{
		_dailyLevels[level->_dailyNumber] = level;
		return level;
	}
	GJGameLevel* old = it->second;
	if (old == level)
		return old;
	if (old->_levelID != level->_levelID)
	{
		// (GD releases it; a DailyLevelNode may still hold the object here, which OpenDash does not refcount: kept)
		it->second = level;
		return level;
	}
	mergeSavedLevel(old, level);
	return old;
}

// cleanupDailyLevels (2.2091 0x224050), from encodeDataTo: keys newest-first; a lower level of a group is dropped when unplayed
// (orb completion < 1 and no k128 data). Only daily ids <= 0 can fall below a group's maximum, so in practice nothing goes.
void GameLevelManager::cleanupDailyLevels()
{
	int maxDaily = 0, maxWeekly = 0, maxEvent = 0;
	std::vector<int> keys;
	for (auto& [k, l] : _dailyLevels) keys.push_back(k);
	for (auto k = keys.rbegin(); k != keys.rend(); ++k)
	{
		GJGameLevel* l = _dailyLevels[*k];
		const int d = l->_dailyNumber;
		bool drop = false;
		if (d < 1)
		{
			drop = d < maxDaily;
			maxDaily = std::max(maxDaily, d);
		}
		else
		{
			const int type = d > 200000 ? 2 : d > 100000 ? 1 : 0;
			if (d != _daily[type].active)
				continue;
			int& m = type == 0 ? maxDaily : type == 1 ? maxWeekly : maxEvent;
			drop = d < m;
			m = std::max(m, d);
		}
		if (drop && l->_orbCompletion < 1)
			_dailyLevels.erase(*k);   // (the object is not deleted: a page may still show it - GD refcounts it)
	}
}

// ------------------------------------------------------------------------------------------------
// comments, likes, ratings, reports

static int accountIDOrZero() { return std::max(0, GameToolbox::accountID()); }


static std::string base64UrlDecode(std::string s)
{
	for (char& c : s) c = c == '-' ? '+' : c == '_' ? '/' : c;
	auto bytes = ax::utils::base64Decode(s);
	return std::string((const char*)bytes.data(), bytes.size());
}

std::string GameLevelManager::genRandom(int n)
{
	static const char kChars[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
	std::random_device rd;
	std::string rs;
	for (int i = 0; i < n; i++) rs += kChars[rd() % (sizeof(kChars) - 1)];
	return rs;
}

std::string GameLevelManager::makeChk(const std::string& raw, const char* xorKey)
{
	std::string x = ax::utils::computeDigest(raw, "sha1", ax::utils::DigestPresent::Hex);
	const size_t kl = std::strlen(xorKey);
	for (size_t i = 0; i < x.size(); i++) x[i] ^= xorKey[i % kl];
	std::string chk = ax::utils::base64Encode(x.data(), x.size());
	for (char& c : chk) c = c == '+' ? '-' : c == '/' ? '_' : c;
	return chk;
}

std::string GameLevelManager::getCommentKey(int id, int page, int mode, int type)
{
	return fmt::format("comment_{}_{}_{}_{}", id, page, mode, type);
}

const GameLevelManager::CommentResult* GameLevelManager::getStoredLevelComments(const std::string& key) const
{
	auto it = _storedComments.find(key);
	if (it == _storedComments.end() || nowSeconds() - it->second.time > 3600.0)
		return nullptr;
	return &it->second;
}

void GameLevelManager::resetCommentTimersForLevelID(int id, int type)
{
	const std::string prefix = fmt::format("comment_{}_", id);
	const std::string suffix = fmt::format("_{}", type);
	for (auto it = _storedComments.begin(); it != _storedComments.end();)
	{
		const std::string& k = it->first;
		if (k.rfind(prefix, 0) == 0 && k.size() >= suffix.size() && k.compare(k.size() - suffix.size(), suffix.size(), suffix) == 0)
			it = _storedComments.erase(it);
		else
			++it;
	}
}

// getLevelComments (:281731-281838) + onGetLevelCommentsCompleted (:276767-276835)
void GameLevelManager::getLevelComments(int id, int page, int total, int mode, int type, bool smallMode)
{
	const std::string key = getCommentKey(id, page, mode, type);
	if (_activeComments.contains(key))
		return;
	_activeComments.insert(key);
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&page={}&total={}&secret={}&mode={}", page, total, GameToolbox::kGJSecret, mode);
	post += type == 1 ? fmt::format("&userID={}", id) : fmt::format("&levelID={}", id);
	// 2.209 getLevelComments (0x23a254..0x23a2f6): 20 with gv 0088 (compact comments) else 10, doubled with gv 0094
	// "More Comments"; "&count=%i" only when above 10
	int count = smallMode ? 20 : 10;
	if (GameManager::getInstance()->getGameVariable("0094")) count += count;
	if (count > 10) post += fmt::format("&count={}", count);
	const char* url = type == 1 ? "https://www.boomlings.com/database/getGJCommentHistory.php"
								: "https://www.boomlings.com/database/getGJComments21.php";
	GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
		[key, id, type](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeComments.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			auto parts = splitStr(body, "#");
			if (body == "-1" || parts.size() <= 1)
			{
				if (self->_commentDelegate) self->_commentDelegate->loadCommentsFailed(key);
				return;
			}
			CommentResult result = self->parseCommentResponse(body, id, false, type);
			result.time = nowSeconds();
			self->_storedComments[key] = result;
			if (self->_commentDelegate) self->_commentDelegate->loadCommentsFinished(self->_storedComments[key], key);
		});
}

// onGetLevelCommentsCompleted (0x23c890) / onGetAccountCommentsCompleted (0x23d100) parse: "<comment>|..#total:offset:count".
// id = the level of a level comment (GD levelIDFromCommentKey) or the profile's accountID for account posts; commentType =
// the key's type (account posts 1).
GameLevelManager::CommentResult GameLevelManager::parseCommentResponse(const std::string& body, int id, bool accountPosts, int commentType)
{
	auto parts = splitStr(body, "#");
	CommentResult result;
	auto info = splitStr(parts[1], ":");
	if (info.size() > 2)
	{
		result.page.total = GameToolbox::stoi(info[0]);
		result.page.offset = GameToolbox::stoi(info[1]);
		result.page.count = GameToolbox::stoi(info[2]);
	}
	if (!parts[0].empty())
	{
		for (const auto& chunk : splitStr(parts[0], "|"))
		{
			auto pieces = splitStr(chunk, ":");
			auto d = responseToDict(pieces[0], "~");
			auto get = [&](const char* k) { auto it = d.find(k); return it == d.end() ? std::string() : it->second; };
			GJComment c;
			c.levelID = GameToolbox::stoi(get("1"));
			c.text = base64UrlDecode(get("2"));
			c.userID = GameToolbox::stoi(get("3"));
			c.likes = GameToolbox::stoi(get("4"));
			c.commentID = GameToolbox::stoi(get("6"));
			c.isSpam = GameToolbox::stoi(get("7")) != 0;
			c.accountID = GameToolbox::stoi(get("8"));
			c.age = get("9");
			c.percent = GameToolbox::stoi(get("10"));
			c.modBadge = GameToolbox::stoi(get("11"));
			c.isFriend = GameToolbox::stoi(get("13")) != 0;
			c.uploadTime = GameToolbox::stoi(get("15"));
			c.hasLevelID = c.levelID != 0;   // GJComment::create (0x270a60): +0x1c8 from key 1
			c.commentType = GameToolbox::stoi(get("14")) == 6 ? 3 : commentType;
			if (c.modBadge > 0)
			{
				auto rgb = splitStr(get("12"), ",");
				if (rgb.size() == 3)
				{
					c.r = (unsigned char)GameToolbox::stoi(rgb[0]);
					c.g = (unsigned char)GameToolbox::stoi(rgb[1]);
					c.b = (unsigned char)GameToolbox::stoi(rgb[2]);
				}
			}
			if (pieces.size() > 1)
			{
				auto u = responseToDict(pieces[1], "~");
				std::string flat;
				for (auto& [k, v] : u) flat += (flat.empty() ? "" : ":") + k + ":" + v;
				if (GJUserScore* score = GJUserScore::createWithResponse(flat))
				{
					c.user.reset(score);
					c.userName = score->_userName;
					if (c.accountID == 0) c.accountID = score->_accountID;
					storeUserName(c.userID, score->_accountID, score->_userName);
				}
			}
			// createAndGetCommentsFull (0x23d680): an account post takes the profile's accountID, a comment without level the id
			if (accountPosts) c.accountID = id;
			else if (c.levelID == 0) c.levelID = id;
			result.comments.push_back(std::move(c));
		}
	}
	return result;
}

// ------------------------------------------------------------------------------------------------
// account posts, comment upload / delete / timers (2.209 0x23ac00 .. 0x23fce0; IDA 2.206 :281922 .. :266368)

// GameToolbox::getTimeString (ChallengesPage.cpp port; 2.209 0x6fdc0, shortForm = 0)
static std::string commentBanTimeString(int seconds)
{
	const float s = (float)seconds;
	const int d = (int)std::floor(s / 86400.f);
	const float afterDays = s - (float)d * 86400.f;
	const int h = (int)std::floor(afterDays / 3600.f);
	const float afterHours = afterDays - (float)(h * 3600);
	const int m = (int)std::floor(afterHours / 60.f);
	const int sec = (int)(afterHours - (float)(m * 60));
	if (d + h + m < 1) return std::to_string(sec) + "sec";
	if (d + h < 1)
	{
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%dmin %02dsec", m, sec);
		return buf;
	}
	if (d < 1) return std::to_string(h) + "h " + std::to_string(m) + "min";
	return std::to_string(d) + "days " + std::to_string(h) + "h";
}

// the raw body of a request: "-1" when the transport failed or the status is not 200 (GD ProcessHttpRequest)
static std::string rawCommentBody(ax::network::HttpResponse* response)
{
	if (!response || response->getResponseCode() != 200) return "-1";
	auto buffer = response->getResponseData();
	return std::string{buffer->begin(), buffer->end()};
}

// base64 url encode (ZipUtils::base64URLEncode / LevelTools::base64EncodeString of the comment text)
static std::string base64UrlEncode(const std::string& raw)
{
	std::string s = ax::utils::base64Encode((const unsigned char*)raw.data(), (unsigned int)raw.size());
	for (char& c : s) c = c == '+' ? '-' : c == '/' ? '_' : c;
	return s;
}

std::string GameLevelManager::getAccountCommentKey(int accountID, int page)
{
	return fmt::format("a_{}_{}", accountID, page);
}

std::string GameLevelManager::getPostCommentKey(int levelID)
{
	return fmt::format("c_{}", levelID);
}

// getAccountComments (2.209 0x23ac00): isDLActive / addDLToActive on "a_%i_%i", then the GD base post +
// "&accountID=%i&page=%i&total=%i&secret=Wmfd2893gb7" to getGJAccountComments20.php.
void GameLevelManager::getAccountComments(int accountID, int page, int total)
{
	const std::string key = getAccountCommentKey(accountID, page);
	if (_activeComments.contains(key))
		return;
	_activeComments.insert(key);
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&accountID={}&page={}&total={}&secret={}", accountID, page, total, GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJAccountComments20.php", post,
		ax::network::HttpRequest::Type::POST,
		[key, accountID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeComments.erase(key);
			std::string body = "-1";
			if (auto str = GameToolbox::getResponse(response)) body = *str;
			// onGetAccountCommentsCompleted (2.209 0x23ae20): "-1" or no "#" part -> loadCommentsFailed
			if (body == "-1" || splitStr(body, "#").size() <= 1)
			{
				if (self->_commentDelegate) self->_commentDelegate->loadCommentsFailed(key);
				return;
			}
			CommentResult result = self->parseCommentResponse(body, accountID, true, 1);
			result.time = nowSeconds();
			self->_storedComments[key] = result;
			if (self->_commentDelegate) self->_commentDelegate->loadCommentsFinished(self->_storedComments[key], key);
		});
}

// resetCommentTimersForAccountID (2.209 0x23de00): every a_<accountID>_<page> entry (pages 0..100)
void GameLevelManager::resetCommentTimersForAccountID(int accountID)
{
	for (int page = 0; page <= 100; page++)
		resetCommentKey(getAccountCommentKey(accountID, page));
}

// GameLevelManager::resetTimerForKey for the comment keys: the stored comments and the client timer go
void GameLevelManager::resetCommentKey(const std::string& key)
{
	_storedComments.erase(key);
	_timeStamps.erase(key);
}

// makeTimeStamp / getTimeLeft (the client cooldown; same shape as InboxNet's timer)
void GameLevelManager::makeTimeStamp(const std::string& key)
{
	_timeStamps[key] = nowSeconds();
}

int GameLevelManager::getTimeLeft(const std::string& key, float seconds) const
{
	auto it = _timeStamps.find(key);
	if (it == _timeStamps.end()) return 0;
	const double left = (double)seconds - (nowSeconds() - it->second);
	return left <= 0.0 ? 0 : static_cast<int>(left + 0.999);
}

bool GameLevelManager::isUploadInFlight(const std::string& key) const
{
	return _activeUploads.contains(key);
}

// one comment POST (GameLevelManager::uploadComment 2.209 0x23c070); false when the key is pending. GD builds stripped
// copies of the name and text but sends the raw name and the encoded text (IDA :281922).
bool GameLevelManager::postComment(bool accountPost, int levelID, int percent, const std::string& text)
{
	auto self = GameLevelManager::getInstance();
	const std::string key = accountPost ? GameLevelManager::kAccountPostKey : GameLevelManager::getPostCommentKey(levelID);
	if (self->isUploadInFlight(key))
		return false;
	self->_activeUploads.insert(key);
	self->makeTimeStamp(key);

	const std::string userName = GameToolbox::accountName();
	const std::string encoded = base64UrlEncode(text);
	const int cType = accountPost ? 1 : 0;
	const int chkLevel = accountPost ? 0 : levelID;
	const int chkPercent = accountPost ? 0 : percent;
	const std::string raw = fmt::format("{}{}{}{}{}", userName, encoded, chkLevel, chkPercent, cType) + "xPT6iUrtws0J";
	const std::string chk = GameLevelManager::makeChk(raw, "29481");

	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&userName={}&comment={}&secret={}", userName, encoded, GameToolbox::kGJSecret);
	if (accountPost)
		post += fmt::format("&cType={}", cType);
	else
	{
		post += fmt::format("&levelID={}", levelID);
		if (percent > 0) post += fmt::format("&percent={}", percent);
	}
	post += "&chk=" + chk;
	const char* url = accountPost ? "https://www.boomlings.com/database/uploadGJAccComment20.php"
								  : "https://www.boomlings.com/database/uploadGJComment21.php";
	const int id = accountPost ? GameToolbox::accountID() : levelID;
	GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
		[key, id, accountPost](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeUploads.erase(key);
			const std::string body = rawCommentBody(response);
			// onUploadCommentCompleted (0x23ed90): a negative code fails; "-10" (permanent ban) keeps the key's timer
			const int code = GameToolbox::stoi(body);
			if (code < 0)
			{
				// the delegate gets GD's raw code; CommentError carries -1 and -10 only
				if (self->_commentUploadDelegate && (code == -1 || code == -10))
					self->_commentUploadDelegate->commentUploadFailed(id, code == -10 ? GameLevelManager::CommentError::Banned
																						: GameLevelManager::CommentError::Failed);
				if (code == -10)
				{
					AlertLayer::create("Banned", "You have been <cg>permanently banned</c> from making comments.", "OK", 250.f, nullptr)->show();
					return;
				}
				self->resetCommentKey(key);
				return;
			}
			if (body.find("temp") != std::string::npos)
			{
				auto parts = splitStr(body, "_");
				const int seconds = parts.size() > 1 ? GameToolbox::stoi(parts[1]) : 0;
				if (self->_commentUploadDelegate) self->_commentUploadDelegate->commentUploadFailed(id, GameLevelManager::CommentError::Banned);
				std::string msg = "You have been <cg>banned</c> from making comments for: <cy>" + commentBanTimeString(seconds) + "</c>";
				if (parts.size() > 2) msg += ".\n\n<cl>Reason: " + parts[2] + "</c>";
				AlertLayer::create("Banned", msg, "OK", 380.f, nullptr)->show();
				self->resetCommentKey(key);
				return;
			}
			// success (0x23ed90): the account's first page, a list's type 2 pages, or a level's types 0, 3, 4, 5 (modes 0 and 1)
			if (accountPost)
				self->resetCommentKey(GameLevelManager::getAccountCommentKey(id, 0));
			else if (id < 0)
			{
				self->resetCommentKey(GameLevelManager::getCommentKey(id, 0, 0, 2));
				self->resetCommentKey(GameLevelManager::getCommentKey(id, 0, 1, 2));
			}
			else
			{
				for (int type : {0, 3, 4, 5})
				{
					self->resetCommentKey(GameLevelManager::getCommentKey(id, 0, 0, type));
					self->resetCommentKey(GameLevelManager::getCommentKey(id, 0, 1, type));
				}
			}
			if (self->_commentUploadDelegate) self->_commentUploadDelegate->commentUploadFinished(id);
		});
	return true;
}

bool GameLevelManager::uploadLevelComment(int levelID, const std::string& text, int percent)
{
	return postComment(false, levelID, percent, text);
}

bool GameLevelManager::uploadAccountComment(const std::string& text)
{
	return postComment(true, 0, 0, text);
}

// deleteComment (0x240290). Key "delcomment_<levelID>_<commentID>_<cType>" in flight.
void GameLevelManager::deleteComment(int commentID, int cType, int levelID)
{
	const std::string key = fmt::format("delcomment_{}_{}_{}", levelID, commentID, cType);
	if (isUploadInFlight(key))
		return;
	_activeUploads.insert(key);
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&commentID={}&secret={}", commentID, GameToolbox::kGJSecret);
	if (cType)
		post += fmt::format("&cType={}&targetAccountID={}", cType, levelID);
	else
		post += fmt::format("&levelID={}", levelID);
	const char* url = cType ? "https://www.boomlings.com/database/deleteGJAccComment20.php"
							: "https://www.boomlings.com/database/deleteGJComment20.php";
	GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
		[key, levelID, commentID, cType](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeUploads.erase(key);
			// onDeleteCommentCompleted (0x2407f0): only "-1" reports, with (cType 1 ? own accountID : levelID, commentID)
			if (rawCommentBody(response) == "-1" && self->_commentUploadDelegate)
				self->_commentUploadDelegate->commentDeleteFailed(cType == 1 ? GameToolbox::accountID() : levelID, commentID);
		});
}

// deleteComments (0x240b30; deleteGJComments.php): "&secret=..&cType=%i&items=<item>;<item>..", item = "%i,%i" {commentID, levelID};
// only cTypes 0, 1, 6 and 7 are sent.
void GameLevelManager::deleteComments(int cType, const std::vector<CommentDeleteItem>& items, std::function<void(bool ok)> done)
{
	if (items.empty() || !(cType <= 1 || cType == 6 || cType == 7) || isUploadInFlight("bulkDeleteComments"))
		return;
	_activeUploads.insert("bulkDeleteComments");
	std::string list;
	for (const auto& it : items)
	{
		if (!list.empty()) list += ";";
		list += fmt::format("{},{}", it.commentID, it.levelID);
	}
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&secret={}&cType={}&items={}", GameToolbox::kGJSecret, cType, list);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/deleteGJComments.php", post,
		ax::network::HttpRequest::Type::POST,
		[done](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			auto self = GameLevelManager::getInstance();
			self->_activeUploads.erase("bulkDeleteComments");
			const std::string body = rawCommentBody(response);
			if (done) done(body != "-1");
		});
}

bool GameLevelManager::hasLikedItem(int type, int itemID, int special) const
{
	auto gm = GameManager::getInstance();
	return gm->get<int>(fmt::format("like_{}_{}_{}_1", type, itemID, special)) != 0
		|| gm->get<int>(fmt::format("like_{}_{}_{}_0", type, itemID, special)) != 0;
}

// likeItem (:283182-283306): likeGJItem211.php, chk = sha1 of (special, itemID, like, type, rs, accountID,
// udid, uuid, "ysg6pUrtjn0J") xor "58281"
void GameLevelManager::likeItem(int type, int itemID, bool like, int special)
{
	if (hasLikedItem(type, itemID, special))
		return;
	auto gm = GameManager::getInstance();
	gm->set<int>(fmt::format("like_{}_{}_{}_{}", type, itemID, special, like ? 1 : 0), 1);
	gm->save();
	if (type == 1)
		if (GJGameLevel* l = getSavedLevel(itemID)) l->_likes += like ? 1 : -1;
	const std::string rs = genRandom(10);
	const std::string udid = gm->get<std::string>("udid");
	const std::string chk = makeChk(fmt::format("{}{}{}{}{}{}{}{}{}", special, itemID, like ? 1 : 0, type, rs, accountIDOrZero(), udid, GameToolbox::accountUserID(), "ysg6pUrtjn0J"), "58281");
	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&itemID={}&like={}&type={}&secret={}&special={}&rs={}&chk={}", itemID, like ? 1 : 0, type, GameToolbox::kGJSecret, special, rs, chk);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/likeGJItem211.php", post, ax::network::HttpRequest::Type::POST,
		[](ax::network::HttpClient*, ax::network::HttpResponse*) {});
}

// rateStars (:280366-280487): rateGJStars211.php, chk over (levelID, stars, rs, accountID, udid, uuid, salt)
bool GameLevelManager::rateStars(int levelID, int stars)
{
	auto gm = GameManager::getInstance();
	const std::string mark = fmt::format("rated_stars_{}", levelID);
	if (gm->get<int>(mark))
		return false;
	gm->set<int>(mark, 1);
	gm->save();
	const std::string rs = genRandom(10);
	const std::string udid = gm->get<std::string>("udid");
	const std::string chk = makeChk(fmt::format("{}{}{}{}{}{}{}", levelID, stars, rs, accountIDOrZero(), udid, GameToolbox::accountUserID(), "ysg6pUrtjn0J"), "58281");
	std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&levelID={}&stars={}&secret={}&rs={}&chk={}", levelID, stars, GameToolbox::kGJSecret, rs, chk);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/rateGJStars211.php", post, ax::network::HttpRequest::Type::POST,
		[levelID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!GameToolbox::getResponse(response))
			{
				// "-1": forget the mark so the player can retry (onRateStarsCompleted :264709)
				GameManager::getInstance()->set<int>(fmt::format("rated_stars_{}", levelID), 0);
				GameManager::getInstance()->save();
			}
		});
	return true;
}

// rateDemon (:280664-280736): rateGJDemon21.php with the mod secret, no rs/chk
bool GameLevelManager::rateDemon(int levelID, int rating, bool mod)
{
	auto gm = GameManager::getInstance();
	const std::string mark = fmt::format("rated_demon_{}", levelID);
	if (!mod)
	{
		if (gm->get<int>(mark))
			return false;
		gm->set<int>(mark, 1);
		gm->save();
	}
	std::string post = GameToolbox::getBasePostString() + fmt::format("&levelID={}&rating={}&secret={}", levelID, rating, "Wmfp3879gc3");
	if (mod) post += "&mode=1";
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/rateGJDemon21.php", post, ax::network::HttpRequest::Type::POST,
		[levelID, mod](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!GameToolbox::getResponse(response) && !mod)
			{
				GameManager::getInstance()->set<int>(fmt::format("rated_demon_{}", levelID), 0);
				GameManager::getInstance()->save();
			}
		});
	return true;
}

bool GameLevelManager::hasReportedLevel(int levelID) const
{
	return GameManager::getInstance()->get<int>(fmt::format("reported_{}", levelID)) != 0;
}

// reportLevel: reportGJLevel.php (levelID, secret)
void GameLevelManager::reportLevel(int levelID)
{
	if (hasReportedLevel(levelID))
		return;
	auto gm = GameManager::getInstance();
	gm->set<int>(fmt::format("reported_{}", levelID), 1);
	gm->save();
	std::string post = GameToolbox::getBasePostString() + fmt::format("&levelID={}&secret={}", levelID, GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/reportGJLevel.php", post, ax::network::HttpRequest::Type::POST,
		[](ax::network::HttpClient*, ax::network::HttpResponse*) {});
}

// ------------------------------------------------------------------------------------------------
// saved online levels (GameLevelManager m_onlineLevels): persisted to <writable>/OnlineLevels.json
static std::string savedLevelsPath()
{
	return ax::FileUtils::getInstance()->getWritablePath() + "OnlineLevels.json";
}

// Each downloaded level's data lives in its own file, <writable>/OnlineLevels/<id>.dat, written only when it changes
// (OnlineLevels.json keeps only the listing / progress). s_dataWritten: the size + hash of what each file holds.
static std::string savedLevelDataPath(const GJGameLevel* l)
{
	return ax::FileUtils::getInstance()->getWritablePath() + fmt::format("OnlineLevels/{}.dat", l->_levelID);
}
static std::string dailyLevelDataPath(const GJGameLevel* l)
{
	return ax::FileUtils::getInstance()->getWritablePath() + fmt::format("OnlineLevels/d{}.dat", l->_dailyNumber);
}
static std::unordered_map<std::string, std::pair<size_t, size_t>> s_dataWritten;   // by data file path
static std::pair<size_t, size_t> levelDataKey(const std::string& data)
{
	return {data.size(), std::hash<std::string>{}(data)};
}

namespace
{
	// Platformer controls of a level (GJGameLevel dataLoaded / encodeWithCoder): k147 creator controls, k149 custom controls text,
	// k150 source (1 = custom), k153 from-creator flag, k155 kept classes; saved as "cc", "cb", "cs", "cf", "ck" unless default.
	void controlsToJson(const GJGameLevel* l, nlohmann::json& e)
	{
		if (!l->_creatorControls.empty()) e["cc"] = l->_creatorControls;
		if (!l->_controlsB64.empty()) e["cb"] = l->_controlsB64;
		if (l->_controlsSource) e["cs"] = l->_controlsSource;
		if (l->_controlsFromCreator) e["cf"] = true;
		if (l->_controlsClasses) e["ck"] = l->_controlsClasses;
	}
	void controlsFromJson(GJGameLevel* l, const nlohmann::json& e)
	{
		if (!e.is_object()) return;
		l->_creatorControls = e.value("cc", std::string());
		l->_controlsB64 = e.value("cb", std::string());
		l->_controlsSource = e.value("cs", 0);
		l->_controlsFromCreator = e.value("cf", false);
		l->_controlsClasses = e.value("ck", 0);
	}

}

static GJGameLevel* levelFromJson(const nlohmann::json& e, std::string (*dataPath)(const GJGameLevel*))
{
	{
		auto l = new GJGameLevel();
		l->_levelID = e.value("id", 0);
		if (l->_levelID == 0) { delete l; return nullptr; }
		l->_dailyNumber = e.value("daily", 0);   // (first: the daily levels' data file is named by it)
		l->_levelName = e.value("name", std::string());
		l->_description = e.value("desc", std::string());
		l->_levelString = e.value("data", std::string());   // (the old format: the data inline - moved out at the next save)
		if (e.value("dataFile", false))
		{
			l->_levelString = GameToolbox::readSaveFile(dataPath(l), [](const std::string& d) { return !d.empty(); });
			if (!l->_levelString.empty()) s_dataWritten[dataPath(l)] = levelDataKey(l->_levelString);
		}
		l->_levelCreator = e.value("creator", std::string());
		l->_playerID = e.value("user", 0);
		l->_accountID = e.value("account", 0);
		l->_version = e.value("version", 0);
		l->_gameVersion = e.value("gameVersion", 0);
		l->_difficultyDenominator = e.value("ratings", 0);
		l->_difficultyNumerator = e.value("ratingsSum", 0);
		l->_downloads = e.value("downloads", 0);
		l->_likes = e.value("likes", 0);
		l->_length = e.value("length", 0);
		l->_stars = e.value("stars", 0);
		l->_featureScore = e.value("featured", 0);
		l->_epic = e.value("epic", 0);
		l->_demon = e.value("demon", false);
		l->_demonDifficulty = e.value("demonDiff", 0);
		l->_auto = e.value("auto", false);
		l->_coins = e.value("coins", 0);
		l->_verifiedCoins = e.value("verifiedCoins", false);
		l->_objects = e.value("objects", 0);
		l->_timestamp = e.value("timestamp", 0);
		l->_timestampFetched = e.value("tsFetched", false);
		l->_copiedID = e.value("original", 0);
		l->_songID = e.value("song", 0);
		l->_songIDs = e.value("songIDs", std::string());
		l->_capacityString = e.value("capacity", std::string());
		l->_sfxIDs = e.value("sfxIDs", std::string());
		l->_songSize = e.value("songSize", 0);
		l->_officialSongID = e.value("track", 0);
		l->_musicID = l->_officialSongID;
		l->_dailyNumber = e.value("daily", 0);
		l->_starsRequested = e.value("requested", 0);
		l->_uploadDate = e.value("uploaded", std::string());
		l->_updateDate = e.value("updated", std::string());
		l->_XORPassword = e.value("password", std::string());
		l->_normalPercent = e.value("normal", 0.f);
		l->_practicePercent = e.value("practice", 0.f);
		l->_orbCompletion = e.value("orb", 0);
		l->_newNormalPercent2 = e.value("np2", 0);
		l->_attempts = e.value("attempts", 0);
		l->_jumps = e.value("jumps", 0);
		l->_bestTime = e.value("bestTime", 0);
		l->_bestPoints = e.value("bestPoints", 0);
		l->_platformerSeed = e.value("platformerSeed", 0);
		l->_favourite = e.value("favourite", false);
		l->_isVerified = e.value("verified", false);
		l->_levelOrder = e.value("order", 0);
		l->_folder = e.value("folder", 0);
		l->_LDM = e.value("ldmObjects", false);
		l->_lowDetailModeToggled = e.value("ldm", false);
		l->_disableShake = e.value("noShake", false);
		if (e.contains("dt")) DeathTracker::fromJson(l, e["dt"]);   // the 2.2091 death tracker (GD keys k133-k152)
		controlsFromJson(l, e);   // the platformer controls (k147 / k149 / k150 / k153 / k155)
		return l;
	}
}

void GameLevelManager::loadLevelsFromDisk()
{
	auto fu = ax::FileUtils::getInstance();
	const std::string path = savedLevelsPath();
	if (!fu->isFileExist(path))
		return;
	const std::string text = GameToolbox::readSaveFile(path, [](const std::string& s) {
		auto v = nlohmann::json::parse(s, nullptr, false);
		return !v.is_discarded() && v.is_object();
	});
	if (text.empty())
		return;
	auto j = nlohmann::json::parse(text, nullptr, false);
	if (j.contains("users") && j["users"].is_array())
		for (auto& u : j["users"])
			_userNames[u.value("u", 0)] = {u.value("a", 0), u.value("n", std::string())};
	for (int i = 0; i < 2; i++)
		if (const char* key = i ? "createdFolderNames" : "folderNames"; j.contains(key) && j[key].is_object())
			for (auto& [k, v] : j[key].items())
				if (v.is_string()) _folderNames[i][std::atoi(k.c_str())] = v.get<std::string>();
	if (j.contains("levels") && j["levels"].is_array())
	for (auto& e : j["levels"])
		if (GJGameLevel* l = levelFromJson(e, savedLevelDataPath)) _saved[l->_levelID] = l;
	// GLM_10 (the daily levels, data in OnlineLevels/d<daily id>.dat), GLM_11/17/23 (the active ids), GLM_24-27 (the seen
	// content ids), GLM_28 (seen ids seeded)
	if (j.contains("dailyLevels") && j["dailyLevels"].is_array())
		for (auto& e : j["dailyLevels"])
			if (GJGameLevel* l = levelFromJson(e, dailyLevelDataPath))
			{
				if (l->_dailyNumber > 0 && !_dailyLevels.contains(l->_dailyNumber)) _dailyLevels[l->_dailyNumber] = l;
				else delete l;
			}
	if (j.contains("daily") && j["daily"].is_object())
	{
		auto& d = j["daily"];
		for (int i = 0; i < 3; i++)
			if (d.contains("active") && d["active"].is_array() && d["active"].size() > (size_t)i) _daily[i].active = d["active"][i].get<int>();
		for (int i = 0; i < 4; i++)
			if (d.contains("seen") && d["seen"].is_array() && d["seen"].size() > (size_t)i) _contentSeen[i] = d["seen"][i].get<int>();
		_contentSeenSeeded = d.value("seeded", false);
	}
}

static nlohmann::json levelToJson(GJGameLevel* l, std::string (*dataPath)(const GJGameLevel*))
{
	{
		nlohmann::json e;
		e["id"] = l->_levelID;
		e["name"] = l->_levelName;
		e["desc"] = l->_description;
		if (!l->_levelString.empty())
		{
			const auto key = levelDataKey(l->_levelString);
			auto w = s_dataWritten.find(dataPath(l));
			if (w == s_dataWritten.end() || w->second != key)
			{
				if (GameToolbox::writeSaveFile(dataPath(l), l->_levelString))
					s_dataWritten[dataPath(l)] = key;
				else
					e["data"] = l->_levelString;   // (could not write the file: keep the data inline)
			}
			if (!e.contains("data")) e["dataFile"] = true;
		}
		else if (s_dataWritten.erase(dataPath(l)))
		{
			std::error_code ec;
			std::filesystem::remove(std::filesystem::u8path(dataPath(l)), ec);
		}
		e["creator"] = l->_levelCreator;
		e["user"] = l->_playerID;
		e["account"] = l->_accountID;
		e["version"] = l->_version;
		e["gameVersion"] = l->_gameVersion;
		e["ratings"] = l->_difficultyDenominator;
		e["ratingsSum"] = l->_difficultyNumerator;
		e["downloads"] = l->_downloads;
		e["likes"] = l->_likes;
		e["length"] = l->_length;
		e["stars"] = l->_stars;
		e["featured"] = l->_featureScore;
		e["epic"] = l->_epic;
		e["demon"] = l->_demon;
		e["demonDiff"] = l->_demonDifficulty;
		e["auto"] = l->_auto;
		e["coins"] = l->_coins;
		e["verifiedCoins"] = l->_verifiedCoins;
		e["objects"] = l->_objects;
		e["timestamp"] = l->_timestamp;
		e["tsFetched"] = l->_timestampFetched;
		e["original"] = l->_copiedID;
		e["song"] = l->_songID;
		if (!l->_songIDs.empty()) e["songIDs"] = l->_songIDs;
		if (!l->_capacityString.empty()) e["capacity"] = l->_capacityString;
		if (!l->_sfxIDs.empty()) e["sfxIDs"] = l->_sfxIDs;
		if (l->_songSize) e["songSize"] = l->_songSize;
		e["track"] = l->_officialSongID;
		e["daily"] = l->_dailyNumber;
		e["requested"] = l->_starsRequested;
		e["uploaded"] = l->_uploadDate;
		e["updated"] = l->_updateDate;
		e["password"] = l->_XORPassword;
		e["normal"] = l->_normalPercent;
		e["practice"] = l->_practicePercent;
		e["orb"] = l->_orbCompletion;
		e["np2"] = l->_newNormalPercent2;
		e["attempts"] = l->_attempts;
		e["jumps"] = l->_jumps;
		if (l->_bestTime) e["bestTime"] = l->_bestTime;
		if (l->_bestPoints) e["bestPoints"] = l->_bestPoints;
		if (l->_platformerSeed) e["platformerSeed"] = l->_platformerSeed;
		e["favourite"] = l->_favourite;
		if (l->_isVerified) e["verified"] = true;
		e["order"] = l->_levelOrder;
		e["folder"] = l->_folder;
		e["ldmObjects"] = l->_LDM;
		e["ldm"] = l->_lowDetailModeToggled;
		e["noShake"] = l->_disableShake;
		if (!DeathTracker::isEmpty(l)) e["dt"] = DeathTracker::toJson(l);
		controlsToJson(l, e);
		return e;
	}
}

void GameLevelManager::saveLevelsToDisk()
{
	{
		std::error_code ec;
		std::filesystem::create_directories(std::filesystem::u8path(ax::FileUtils::getInstance()->getWritablePath() + "OnlineLevels"), ec);
	}
	nlohmann::json levels = nlohmann::json::array();
	for (auto& [id, l] : _saved)
	{
		// only what the player kept: downloaded, played or marked levels (purgeUnusedLevels :~)
		if (l->_levelString.empty() && l->_normalPercent <= 0.f && !l->_favourite && DeathTracker::isEmpty(l))
			continue;
		levels.push_back(levelToJson(l, savedLevelDataPath));
	}
	cleanupDailyLevels();
	nlohmann::json dailyLevels = nlohmann::json::array();
	for (auto& [id, l] : _dailyLevels)
		dailyLevels.push_back(levelToJson(l, dailyLevelDataPath));
	nlohmann::json users = nlohmann::json::array();
	for (auto& [u, v] : _userNames)
		users.push_back({{"u", u}, {"a", v.first}, {"n", v.second}});
	nlohmann::json root;
	root["levels"] = std::move(levels);
	root["users"] = std::move(users);
	root["dailyLevels"] = std::move(dailyLevels);
	root["daily"] = {{"active", {_daily[0].active, _daily[1].active, _daily[2].active}},
					 {"seen", {_contentSeen[0], _contentSeen[1], _contentSeen[2], _contentSeen[3]}},
					 {"seeded", _contentSeenSeeded}};
	for (int i = 0; i < 2; i++)
	{
		nlohmann::json names = nlohmann::json::object();
		for (auto& [k, v] : _folderNames[i])
			if (!v.empty()) names[std::to_string(k)] = v;
		root[i ? "createdFolderNames" : "folderNames"] = std::move(names);
	}
	GameToolbox::writeSaveFile(savedLevelsPath(), root.dump());
}

std::string GameLevelManager::getFolderName(int folder, bool created) const
{
	auto it = _folderNames[created].find(folder);
	return it == _folderNames[created].end() ? std::string() : it->second;
}

void GameLevelManager::setFolderName(int folder, bool created, const std::string& name)
{
	_folderNames[created][folder] = name;
	saveLevelsToDisk();
}

std::string GameLevelManager::decodeDescription(std::string b64)
{
	std::replace(b64.begin(), b64.end(), '_', '/');
	std::replace(b64.begin(), b64.end(), '-', '+');
	return base64_decode(b64);
}

std::string GameLevelManager::encodeDescription(const std::string& raw)
{
	std::string s = ax::utils::base64Encode((const unsigned char*)raw.data(), (unsigned int)raw.size());
	for (char& c : s) c = c == '+' ? '-' : c == '/' ? '_' : c;
	return s;
}

// GameLevelManager::getSavedLevels: downloaded online levels, highest level order first
std::vector<GJGameLevel*> GameLevelManager::getSavedLevels(bool favouritesOnly, int folder) const
{
	std::vector<GJGameLevel*> out;
	for (auto& [id, l] : _saved)
	{
		if (l->_levelString.empty()) continue;
		if (favouritesOnly && !l->_favourite) continue;
		if (folder > 0 && l->_folder != folder) continue;
		out.push_back(l);
	}
	std::sort(out.begin(), out.end(), [](GJGameLevel* a, GJGameLevel* b) { return a->_levelOrder > b->_levelOrder; });
	return out;
}

// LevelInfoLayer::onDelete (:247710) -> GameLevelManager::deleteLevel: the downloaded copy goes
void GameLevelManager::deleteSavedLevel(int levelID)
{
	if (GJGameLevel* l = getSavedLevel(levelID))
	{
		l->_levelString.clear();
		l->_favourite = false;
		l->_folder = 0;
	}
	saveLevelsToDisk();
}

// FLAlert_Clicked tags 11 / 12 (:247839-247911): order = highest + 1 / lowest - 1
void GameLevelManager::moveSavedLevel(int levelID, bool toTop)
{
	GJGameLevel* l = getSavedLevel(levelID);
	if (!l)
		return;
	int hi = INT_MIN, lo = INT_MAX;
	for (auto& [id, s] : _saved)
	{
		if (s == l) continue;
		hi = std::max(hi, s->_levelOrder);
		lo = std::min(lo, s->_levelOrder);
	}
	if (hi == INT_MIN) hi = lo = l->_levelOrder;
	l->_levelOrder = toTop ? hi + 1 : lo - 1;
	saveLevelsToDisk();
}

void GameLevelManager::onLevelProgress(GJGameLevel* level)
{
	if (!level)
		return;
	if (getSavedLevel(level->_levelID) == level || (level->_dailyNumber > 0 && getSavedDailyLevel(level->_dailyNumber) == level))
	{ scenetime::Scope _st("saveLevelsToDisk"); saveLevelsToDisk(); }
	auto it = _mainLevels.find(level->_levelID);
	if (it != _mainLevels.end() && it->second == level)
	{ scenetime::Scope _st("saveMainLevelsToDisk"); saveMainLevelsToDisk(); }
}

static std::string mainLevelsPath()
{
	return ax::FileUtils::getInstance()->getWritablePath() + "MainLevels.json";
}

GJGameLevel* GameLevelManager::getMainLevel(int levelID, bool dontGetLevelString)
{
	if (!_mainLevelsLoaded)
	{
		_mainLevelsLoaded = true;
		auto fu = ax::FileUtils::getInstance();
		const std::string path = mainLevelsPath();
		if (fu->isFileExist(path))
		{
			const std::string text = GameToolbox::readSaveFile(path, [](const std::string& s) {
				auto v = nlohmann::json::parse(s, nullptr, false);
				return !v.is_discarded() && v.is_object();
			});
			auto root = nlohmann::json::parse(text, nullptr, false);
			if (root.is_object() && root.contains("levels") && root["levels"].is_array())
				for (auto& e : root["levels"])
				{
					MainProgress p;
					p.normal = e.value("normal", 0.f);
					p.practice = e.value("practice", 0.f);
					p.attempts = e.value("attempts", 0);
					p.jumps = e.value("jumps", 0);
					p.orb = e.value("orb", 0);
					p.np2 = e.value("np2", 0);
					if (e.contains("dt")) p.dt = e["dt"];
					if (e.contains("controls")) p.controls = e["controls"];
					_mainProgress[e.value("id", 0)] = p;
				}
		}
	}

	GJGameLevel* fresh = LevelTools::getLevel(levelID, dontGetLevelString);
	auto it = _mainLevels.find(levelID);
	if (it != _mainLevels.end())
	{
		// cache hit: copy the static fields over, keep the progress
		GJGameLevel* l = it->second;
		l->_stars = fresh->_stars;
		l->_coins = fresh->_coins;
		l->_requiredCoins = fresh->_requiredCoins;
		l->_levelName = fresh->_levelName;
		l->_musicID = fresh->_musicID;
		l->_officialSongID = fresh->_officialSongID;
		l->_demon = fresh->_demon;
		l->_difficulty = fresh->_difficulty;
		l->_timestamp = fresh->_timestamp;
		l->_songID = fresh->_songID;
		l->_length = fresh->_length;
		l->_levelID = levelID;
		l->_levelType = fresh->_levelType;
		delete fresh;
		return l;
	}
	auto p = _mainProgress.find(levelID);
	if (p != _mainProgress.end())
	{
		fresh->_normalPercent = p->second.normal;
		fresh->_practicePercent = p->second.practice;
		fresh->_attempts = p->second.attempts;
		fresh->_jumps = p->second.jumps;
		fresh->_orbCompletion = p->second.orb;
		fresh->_newNormalPercent2 = p->second.np2;
		DeathTracker::fromJson(fresh, p->second.dt);
		controlsFromJson(fresh, p->second.controls);
	}
	_mainLevels[levelID] = fresh;
	return fresh;
}

void GameLevelManager::saveMainLevelsToDisk()
{
	for (auto& [id, l] : _mainLevels)
	{
		nlohmann::json controls = nlohmann::json::object();
		controlsToJson(l, controls);
		_mainProgress[id] = MainProgress{l->_normalPercent, l->_practicePercent, l->_attempts, l->_jumps, l->_orbCompletion, l->_newNormalPercent2,
										 DeathTracker::isEmpty(l) ? nlohmann::json() : DeathTracker::toJson(l), controls};
	}
	nlohmann::json levels = nlohmann::json::array();
	for (auto& [id, p] : _mainProgress)
	{
		nlohmann::json e = {{"id", id}, {"normal", p.normal}, {"practice", p.practice}, {"attempts", p.attempts}, {"jumps", p.jumps},
							{"orb", p.orb}, {"np2", p.np2}};
		if (p.dt.is_object()) e["dt"] = p.dt;
		if (!p.controls.empty()) e["controls"] = p.controls;
		levels.push_back(std::move(e));
	}
	nlohmann::json root;
	root["levels"] = std::move(levels);
	std::string text;
	{ scenetime::Scope _st("main levels json dump"); text = root.dump(); }
	scenetime::Scope _st("main levels writeSaveFile");
	GameToolbox::writeSaveFile(mainLevelsPath(), text);
}

// ---- account Load (GD sync) ---------------------------------------------------------------------------------

namespace
{
	using GameToolbox::GDNode;
	// DS_Dictionary getters as GJGameLevel::dataLoaded (:272474) uses them: <i> ints, <s> strings, <t/> bools
	int lvInt(const GDNode& d, const char* k)
	{
		const GDNode* n = d.get(k);
		return (n && n->kind == GDNode::Kind::Int) ? static_cast<int>(std::strtol(n->text.c_str(), nullptr, 10)) : 0;
	}
	bool lvBool(const GDNode& d, const char* k)
	{
		const GDNode* n = d.get(k);
		return n && n->kind == GDNode::Kind::True;
	}
	std::string lvStr(const GDNode& d, const char* k)
	{
		const GDNode* n = d.get(k);
		return (n && n->kind == GDNode::Kind::String) ? n->text : std::string();
	}

	// GJGameLevel fields from its encodeWithCoder keys (:272172-272472) - the ones OpenDash stores
	void decodeLevel(const GDNode& d, GJGameLevel* l)
	{
		l->_levelID = lvInt(d, "k1");
		l->_levelName = lvStr(d, "k2");
		l->_description = lvStr(d, "k3");      // base64 as the server sent it
		l->_levelString = lvStr(d, "k4");      // as the server sent it
		l->_levelCreator = lvStr(d, "k5");
		l->_playerID = lvInt(d, "k6");
		l->_accountID = lvInt(d, "k60");
		l->_version = lvInt(d, "k16");
		l->_gameVersion = lvInt(d, "k17");
		l->_difficultyDenominator = lvInt(d, "k9");
		l->_difficultyNumerator = lvInt(d, "k10");
		l->_downloads = lvInt(d, "k11");
		l->_likes = lvInt(d, "k22");
		l->_length = lvInt(d, "k23");
		l->_stars = lvInt(d, "k26");
		l->_featureScore = lvInt(d, "k27");
		l->_epic = lvInt(d, "k75");
		l->_demon = lvBool(d, "k25");
		l->_demonDifficulty = lvInt(d, "k76");
		l->_auto = lvBool(d, "k33");
		l->_coins = lvInt(d, "k64");
		l->_verifiedCoins = lvBool(d, "k65");
		l->_objects = lvInt(d, "k48");
		l->_copiedID = lvInt(d, "k42");
		l->_songID = lvInt(d, "k45");
		l->_songIDs = lvStr(d, "k104");
		l->_capacityString = lvStr(d, "k67");
		l->_sfxIDs = lvStr(d, "k105");
		l->_songSize = lvInt(d, "k106");
		// platformer controls (dataLoaded: k147 +0x6f8, k149 +0x718, k150 +0x730, k153 +0x734, k155 +0x738)
		l->_creatorControls = lvStr(d, "k147");
		l->_controlsB64 = lvStr(d, "k149");
		l->_controlsSource = lvInt(d, "k150");
		l->_controlsFromCreator = lvBool(d, "k153");
		l->_controlsClasses = lvInt(d, "k155");
		l->_officialSongID = lvInt(d, "k8");
		l->_dailyNumber = lvInt(d, "k74");
		l->_starsRequested = lvInt(d, "k66");
		l->_XORPassword = std::to_string(lvInt(d, "k41"));
		l->_levelType = lvInt(d, "k21");
		l->_attempts = lvInt(d, "k18");
		l->_jumps = lvInt(d, "k36");
		l->_normalPercent = static_cast<float>(lvInt(d, "k19"));
		l->_practicePercent = static_cast<float>(lvInt(d, "k20"));
		l->_orbCompletion = lvInt(d, "k71");
		l->_newNormalPercent2 = lvInt(d, "k90");
		l->_bestTime = lvInt(d, "k107");
		l->_bestPoints = lvInt(d, "k108");
		l->_platformerSeed = lvInt(d, "k111");
		l->_favourite = lvBool(d, "k82");
		l->_isVerified = lvBool(d, "k14");
		l->_levelOrder = lvInt(d, "k83");
		l->_folder = lvInt(d, "k84");
		// GJGameLevel::dataLoaded (2.2091 Android 0x83d08c): the death tracker keys k133-k146 (k133 gates them), k151,
		// and k152 "version,count,<compressed blob>" (the server's death data last fetched)
		nlohmann::json dt = {{"k133", lvInt(d, "k133")}, {"k134", lvStr(d, "k134")}, {"k135", lvStr(d, "k135")},
							 {"k136", lvStr(d, "k136")}, {"k137", lvStr(d, "k137")}, {"k138", lvInt(d, "k138")},
							 {"k139", lvInt(d, "k139")}, {"k142", lvInt(d, "k142")}, {"k143", lvInt(d, "k143")},
							 {"k145", lvInt(d, "k145")}, {"k146", lvStr(d, "k146")}, {"k140", lvStr(d, "k140")},
							 {"k141", lvBool(d, "k141")}, {"k151", lvInt(d, "k151")}};
		const std::string k152 = lvStr(d, "k152");
		if (const size_t c1 = k152.find(','); c1 != std::string::npos)
			if (const size_t c2 = k152.find(',', c1 + 1); c2 != std::string::npos)
			{
				dt["gv"] = std::atoi(k152.c_str());
				dt["gc"] = std::atoi(k152.c_str() + c1 + 1);
				dt["gb"] = GJGameLevel::decompressLvlStr(k152.substr(c2 + 1));
			}
		DeathTracker::fromJson(l, dt);
	}

	// GameLevelManager::handleStatsConflict (:287616): the winner keeps the larger progress; np2 from the loser when
	// the loser's is higher
	void handleStatsConflict(GJGameLevel* winner, const GJGameLevel* loser)
	{
		winner->_attempts = std::max(winner->_attempts, loser->_attempts);
		winner->_jumps = std::max(winner->_jumps, loser->_jumps);
		winner->_normalPercent = std::max(winner->_normalPercent, loser->_normalPercent);
		winner->_practicePercent = std::max(winner->_practicePercent, loser->_practicePercent);
		winner->_levelOrder = std::max(winner->_levelOrder, loser->_levelOrder);
		winner->_orbCompletion = std::max(winner->_orbCompletion, loser->_orbCompletion);
		if (loser->_newNormalPercent2 > winner->_newNormalPercent2)
			winner->_newNormalPercent2 = loser->_newNormalPercent2;
	}

	// main levels OpenDash has no LevelTools data for (spin-offs, tower): GD's local object carries the same static
	// values the account copy does
	struct CloudMainInfo { int stars = 0, length = 0, levelType = 0; bool demon = false; };
	std::map<int, CloudMainInfo> s_cloudMain;
	// daily / weekly lists (GLM_10 / GLM_16): OpenDash keeps none locally, so GD's merge = the account's levels
	std::vector<std::unique_ptr<GJGameLevel>> s_cloudTimely;
}

void GameLevelManager::loadCloudLevels(const GameToolbox::GDNode& root)
{
	s_cloudMain.clear();
	s_cloudTimely.clear();

	// GLM_01 main levels (:287737-287900): merge into the local level, completedLevel when > 99 %
	if (const GDNode* g = root.get("GLM_01"); g && g->kind == GDNode::Kind::Dict)
		for (auto& [key, node] : g->dict)
		{
			if (node.kind != GDNode::Kind::Dict) continue;
			GJGameLevel remote;
			decodeLevel(node, &remote);
			if (remote._levelID <= 0) continue;
			s_cloudMain[remote._levelID] = {remote._stars, remote._length, remote._levelType, remote._demon};
			GJGameLevel* local = getMainLevel(remote._levelID, true);
			if (!local) continue;
			handleStatsConflict(local, &remote);
			if (local->_levelName.empty())   // not in OpenDash's LevelTools: the account copy's static values
			{
				local->_stars = remote._stars;
				local->_demon = remote._demon;
				local->_length = remote._length;
				if (remote._levelType) local->_levelType = remote._levelType;
			}
			if (local->_normalPercent > 99.f)
				GameStatsManager::completedLevel(local, false);
		}

	// GLM_03 saved online levels (:287915-287948): the higher version (k16) is the base, a tie goes to the account
	// copy; handleStatsConflict(winner, loser); stored back; completedLevel when > 99 %
	if (const GDNode* g = root.get("GLM_03"); g && g->kind == GDNode::Kind::Dict)
		for (auto& [key, node] : g->dict)
		{
			if (node.kind != GDNode::Kind::Dict) continue;
			auto remote = std::make_unique<GJGameLevel>();
			decodeLevel(node, remote.get());
			if (remote->_levelID <= 0) continue;
			GJGameLevel* local = getSavedLevel(remote->_levelID);
			GJGameLevel* winner = nullptr;
			if (local && local->_version > remote->_version)
			{
				handleStatsConflict(local, remote.get());
				winner = local;
			}
			else
			{
				if (local)
				{
					handleStatsConflict(remote.get(), local);
					// the account copy replaces the local one (kept as the same object: UI may hold it)
					decodeLevel(node, local);
					local->_attempts = remote->_attempts;
					local->_jumps = remote->_jumps;
					local->_normalPercent = remote->_normalPercent;
					local->_practicePercent = remote->_practicePercent;
					local->_levelOrder = remote->_levelOrder;
					local->_orbCompletion = remote->_orbCompletion;
					local->_newNormalPercent2 = remote->_newNormalPercent2;
					winner = local;
				}
				else
				{
					winner = remote.release();
					_saved[winner->_levelID] = winner;
				}
			}
			if (winner->_normalPercent > 99.f)
				GameStatsManager::completedLevel(winner, false);
		}

	// GLM_10 daily / GLM_16 weekly: same algorithm, completedLevel on orbCompletion > 99
	for (const char* list : {"GLM_10", "GLM_16"})
		if (const GDNode* g = root.get(list); g && g->kind == GDNode::Kind::Dict)
			for (auto& [key, node] : g->dict)
			{
				if (node.kind != GDNode::Kind::Dict) continue;
				auto l = std::make_unique<GJGameLevel>();
				decodeLevel(node, l.get());
				if (l->_levelID <= 0) continue;
				if (l->_orbCompletion > 99)
					GameStatsManager::completedLevel(l.get(), false);
				s_cloudTimely.push_back(std::move(l));
			}
}

// GameManager::recountUserStats (:118214-118630)
void GameLevelManager::recountUserStats(const std::string& starsList, const GameToolbox::GDNode& root)
{
	// the account's "levelID,stars,levelID,stars,..." - stars 1..10 only
	std::map<int, int> listStars;
	{
		std::vector<std::string> v;
		for (size_t s = 0;;)
		{
			const size_t c = starsList.find(',', s);
			v.push_back(starsList.substr(s, c == std::string::npos ? std::string::npos : c - s));
			if (c == std::string::npos) break;
			s = c + 1;
		}
		if (!starsList.empty())
			for (size_t i = 1; i < v.size(); i += 2)
			{
				const int id = std::atoi(v[i - 1].c_str()), st = std::atoi(v[i].c_str());
				if ((unsigned)(st - 1) <= 9u) listStars[id] = st;
			}
	}

	int stars = 0, moons = 0, demons = 0;
	// LevelTools::getLevelList (PC 2.2081 0x324f00, the table at 0x623f70)
	static const int kMainLevels[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 3001,
									  1001, 1002, 1003, 2001, 2002, 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010,
									  4001, 4002, 4003, 5001, 5002, 5003, 5004};
	for (int id : kMainLevels)
	{
		GJGameLevel* l = getMainLevel(id, true);
		if (!l) continue;
		int st = l->_stars, length = l->_length;
		bool demon = l->_demon;
		if (l->_levelName.empty())
			if (auto it = s_cloudMain.find(id); it != s_cloudMain.end())
				st = it->second.stars, length = it->second.length, demon = it->second.demon;
		if (!GameStatsManager::hasCompletedLevel(l)) continue;
		const int s = std::min(std::max(st, 0), 20);
		(length == 5 ? moons : stars) += s;
		if (demon) demons++;
	}

	// saved, daily and weekly lists: unrated levels take the account list's stars (10 = demon); completed rated
	// levels are marked completed + claimed and count min(stars, 10)
	auto countList = [&](GJGameLevel* l) {
		if (l->_stars <= 0)
			if (auto it = listStars.find(l->_levelID); it != listStars.end())
			{
				l->_stars = it->second;
				if (it->second == 10) l->_demon = true;
			}
		if (!GameStatsManager::hasCompletedLevel(l) || l->_stars <= 0) return;
		// GameStatsManager::markLevelAsCompletedAndClaimed (:353708)
		GameStatsManager::setCompletedKey(GameStatsManager::getLevelKey(l));
		GameStatsManager::setCompletedKey(GameStatsManager::getStarLevelKey(l));
		if (l->_demon) GameStatsManager::setCompletedKey(GameStatsManager::getDemonLevelKey(l));
		const int s = std::min(l->_stars, 10);
		(l->_length == 5 ? moons : stars) += s;
		if (l->_demon) demons++;
	};
	for (auto& [id, l] : _saved) countList(l);
	for (auto& l : s_cloudTimely) countList(l.get());
	// (map packs: OpenDash has none - GD counts only packs in the LOCAL completed dict, which a sync never fills
	// from the account)

	GameStatsManager::setStat("6", stars);
	GameStatsManager::setStat("28", moons);
	GameStatsManager::setStat("5", demons);
	s_cloudMain.clear();
	s_cloudTimely.clear();
}

// ---- 2.2091 death tracker server data (read-only) ------------------------------------------------------------------

std::string GameLevelManager::getDeathDisplayData(int levelID) const
{
	auto it = _deathDisplay.find(levelID);
	return it == _deathDisplay.end() ? std::string() : it->second;
}

int GameLevelManager::getDeathDataVersion(int levelID) const
{
	auto it = _deathVersions.find(levelID);
	return it == _deathVersions.end() ? 0 : it->second;
}

void GameLevelManager::evictDeathDataCache(int levelID)
{
	_deathFetched.erase(levelID);
	_deathDisplay.erase(levelID);
	_deathVersions.erase(levelID);
}

void GameLevelManager::forceDeathDataRefetch(int levelID, int levelVersion)
{
	if (levelID <= 0) return;
	evictDeathDataCache(levelID);
	getDeathData(levelID, levelVersion, true);
}

void GameLevelManager::getDeathData(int levelID, int levelVersion, bool refresh)
{
	if (levelID <= 0 || _deathFetched.contains(levelID) || _deathDisplay.contains(levelID)) return;
	if (!_deathRequests.insert(levelID).second) return;   // isDLActive("GetDeathData_%i")
	std::string post = GameToolbox::getBasePostString() + fmt::format("&levelID={}&levelVersion={}", levelID, levelVersion);
	if (refresh && GameToolbox::accountID() > 0) post += "&refresh=1";
	post += fmt::format("&secret={}", GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJDeathData.php", post, ax::network::HttpRequest::Type::POST,
		[levelID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			// GameLevelManager::onGetDeathDataCompleted (0x858b48): "-1" is a failure; the value before the first ';'
			// goes to every loaded copy of the level (+0x6d4)
			auto self = GameLevelManager::getInstance();
			self->_deathRequests.erase(levelID);
			auto str = GameToolbox::getResponse(response);
			if (!str || str->empty() || *str == "-1") return;
			const int v = self->applyDeathBlob(levelID, *str);
			if (GJGameLevel* l = self->getSavedLevel(levelID)) l->_deathData.k151 = v;
			auto it = self->_mainLevels.find(levelID);
			if (it != self->_mainLevels.end() && it->second) it->second->_deathData.k151 = v;
		});
}

int GameLevelManager::applyDeathBlob(int levelID, const std::string& response)
{
	const size_t s1 = response.find(';');
	const int head = std::atoi(response.c_str());
	int version = 0;
	std::string blob;
	if (s1 != std::string::npos)
	{
		const size_t s2 = response.find(';', s1 + 1);
		if (s2 == std::string::npos)
			blob = response.substr(s1 + 1);
		else
		{
			version = std::atoi(response.c_str() + s1 + 1);
			blob = response.substr(s2 + 1);
		}
	}
	std::string data = blob.empty() ? std::string() : GJGameLevel::decompressLvlStr(blob);   // ZipUtils::decompressString
	if (data.find('|') == std::string::npos)
	{
		_deathDisplay.erase(levelID);
		_deathVersions.erase(levelID);
	}
	else if (!data.empty())
	{
		_deathDisplay[levelID] = data;
		_deathVersions[levelID] = version;
	}
	_deathFetched.insert(levelID);
	return head;
}

void GameLevelManager::clearDeathDataInstances(GJGameLevel* level, bool markers)
{
	if (!level) return;
	std::vector<GJGameLevel*> all{level};
	if (level->_levelID > 0)
	{
		if (GJGameLevel* s = getSavedLevel(level->_levelID); s && s != level) all.push_back(s);
		auto it = _mainLevels.find(level->_levelID);
		if (it != _mainLevels.end() && it->second && it->second != level) all.push_back(it->second);
	}
	for (GJGameLevel* l : all)
	{
		if (markers) DeathTracker::clearMarkerData(l);
		else DeathTracker::clearTrackerData(l);
	}
}

GJGameLevel* GameLevelManager::createNewLevel()
{
	GJGameLevel* level = GJGameLevel::create();
	level->_levelType = 2;                // +0x4c4
	level->_coderKeys = std::make_shared<GameToolbox::GDNode>();
	level->_coderKeys->kind = GameToolbox::GDNode::Kind::Dict;
	level->_coderKeys->dict["k13"].kind = GameToolbox::GDNode::Kind::True;   // +0x2d0 m_isEditable
	level->_levelCreator = GameManager::getInstance()->get<std::string>("playerName");   // GameManager +0x290
	auto llm = LocalLevelManager::sharedState();
	for (int i = 0;; i++)
	{
		std::string name = fmt::format("Unnamed {}", i);
		// +0x4d0 m_tempName; encodeWithCoder stores it as k2 while the name is empty
		if (!llm->levelNamed(name) || i > 998)
		{
			level->_levelName = name;
			break;
		}
	}
	auto& v = llm->localLevels();
	v.insert(v.begin(), level);
	return level;
}

std::shared_ptr<GJLevelList> GameLevelManager::createNewLocalList()
{
	auto list = std::make_shared<GJLevelList>();
	list->listType = 2;
	list->userName = GameManager::getInstance()->get<std::string>("playerName");
	list->accountID = GJAccountManager::sharedState()->getAccountID();
	auto& lists = LocalLevelManager::sharedState()->localLists();
	for (int i = 0;; i++)
	{
		const std::string name = fmt::format("Unnamed {}", i);
		const bool taken = std::any_of(lists.begin(), lists.end(), [&](const auto& l) { return l->name == name; });
		if (!taken || i >= 0x3e7)
		{
			list->name = name;
			break;
		}
	}
	lists.insert(lists.begin(), list);
	return list;
}

void GameLevelManager::deleteLevel(GJGameLevel* level)
{
	if (level && level->_levelType == 2) LocalLevelManager::sharedState()->removeLevel(level);
}
