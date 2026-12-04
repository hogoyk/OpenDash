#pragma once
// Account "Load" (GD's sync), as GJAccountManager::onSyncAccountCompleted (gd-ida-decomp.cpp:406945). Download-only; nothing changes
// unless the data decodes and parses completely; the save files are copied to *.before-load first.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>
#include "GameToolbox/gdsave.h"
#include "GameToolbox/network.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "axmol/platform/FileUtils.h"

namespace GameToolbox
{
	namespace cloudsave_detail
	{
		// DS_Dictionary::getIntegerForKey: only an <i> sibling counts (strtol), else 0
		inline int dsInt(const GDNode& d, const char* key)
		{
			const GDNode* n = d.get(key);
			return (n && n->kind == GDNode::Kind::Int) ? static_cast<int>(std::strtol(n->text.c_str(), nullptr, 10)) : 0;
		}
		// getBoolForKey: <t/> only
		inline bool dsBool(const GDNode& d, const char* key)
		{
			const GDNode* n = d.get(key);
			return n && n->kind == GDNode::Kind::True;
		}
		// getStringForKey: <s> text, else ""
		inline std::string dsString(const GDNode& d, const char* key)
		{
			const GDNode* n = d.get(key);
			return (n && n->kind == GDNode::Kind::String) ? n->text : std::string();
		}
		// a getDictForKey value: CCString ("1" for <t/>), intValue = atoi
		inline int dictValueInt(const GDNode& v)
		{
			if (v.kind == GDNode::Kind::True) return 1;
			return std::atoi(v.text.c_str());
		}
		// GameStatsManager::isSecretCoinValid (:349210) for the "unique_<level>_<n>" form
		inline bool isSecretCoinValid(const std::string& key)
		{
			if (key.rfind("unique_", 0) != 0) return false;
			const std::string rest = key.substr(7);
			const size_t us = rest.find('_');
			if (us == std::string::npos || rest.find('_', us + 1) != std::string::npos) return false;
			const int lvl = std::atoi(rest.substr(0, us).c_str()), n = std::atoi(rest.substr(us + 1).c_str());
			return ((lvl >= 1 && lvl <= 22) || (lvl >= 5001 && lvl <= 5004)) && n >= 1 && n <= 3;
		}
		// copies of OpenDash's save files before anything is applied (never removed automatically)
		inline void backupBeforeLoad()
		{
			namespace fs = std::filesystem;
			const std::string wp = ax::FileUtils::getInstance()->getWritablePath();
			for (const char* f : {"GameManager.opendash", "MainLevels.json", "OnlineLevels.json"})
			{
				std::error_code ec;
				const fs::path src = fs::u8path(wp + f);
				if (fs::exists(src, ec))
					fs::copy_file(src, fs::u8path(wp + f + ".before-load"), fs::copy_options::overwrite_existing, ec);
			}
		}
	}

	// parts = the ';'-split sync response (onSyncAccountCompleted). Returns false (and changes nothing) when the
	// GameManager data does not decode / parse.
	inline bool loadCloudGameManager(const std::vector<std::string>& parts)
	{
		using namespace cloudsave_detail;
		if (parts.size() <= 5) return false;
		std::string xml;
		if (!gdDecompress(parts[0], xml)) return false;
		GDNode root;
		if (!gdParsePlist(xml, root) || root.kind != GDNode::Kind::Dict) return false;
		xml.clear();
		xml.shrink_to_fit();

		// response part 4: "levelID,stars,..." (substr(20, len - 40), decompressString) for recountUserStats
		std::string starsList;
		if (parts[4].size() > 40)
		{
			std::string inner;
			if (gdDecompress(parts[4].substr(20, parts[4].size() - 40), inner)) starsList = inner;
		}

		backupBeforeLoad();
		auto gm = GameManager::getInstance();

		// ---- GameManager::dataLoaded (:118632-118907) ----
		if (const GDNode* u = root.get("playerUDID"); u)   // getStringForKey -> +396
			gm->set<std::string>("udid", dsString(root, "playerUDID"));
		gm->_selectedCube = dsInt(root, "playerFrame");               // setPlayerFrame (no clamp)
		gm->_playerColor = dsInt(root, "playerColor");
		gm->_playerColor2 = dsInt(root, "playerColor2");
		gm->_playerGlowColor = dsInt(root, "playerColor3");
		auto atLeast1 = [&](const char* k) { const int v = dsInt(root, k); return v <= 1 ? 1 : v; };
		gm->_selectedShip = atLeast1("playerShip");
		gm->_selectedBall = atLeast1("playerBall");
		gm->_selectedUfo = atLeast1("playerBird");
		gm->_selectedWave = atLeast1("playerDart");
		gm->_selectedRobot = atLeast1("playerRobot");
		gm->_selectedSpider = atLeast1("playerSpider");
		gm->_selectedSwing = atLeast1("playerSwing");
		gm->_selectedJetpack = atLeast1("playerJetpack");
		gm->_selectedSpecial = atLeast1("playerStreak");
		gm->set<int>("playerShipStreak", atLeast1("playerShipStreak"));
		gm->_selectedDeathEffect = atLeast1("playerDeathEffect");
		gm->_playerGlow = dsBool(root, "playerGlow");
		gm->_mainSelectedMode = static_cast<IconType>(dsInt(root, "playerIconType"));
		gm->_showProgressBar = dsBool(root, "showProgressBar");
		gm->_openedCreator = dsBool(root, "clickedEditor");
		gm->_openedGarage = dsBool(root, "clickedGarage");
		gm->set<bool>("clickedName", dsBool(root, "clickedName"));
		gm->_openedPracticeMode = dsBool(root, "clickedPractice");
		// +400 playerName, then the linked account's name (onSyncAccountCompleted :407158)
		gm->set<std::string>("playerName", accountID() > 0 ? accountName() : dsString(root, "playerName"));

		// unlockValueKeeper: mergeDictsSaveLargestInt
		if (const GDNode* uv = root.get("unlockValueKeeper"); uv && uv->kind == GDNode::Kind::Dict)
			for (auto& [k, v] : uv->dict)
				if (dictValueInt(v) > (gm->get<bool>(k) ? 1 : 0))
					gm->set<bool>(k, true);
		// AchievementManager: reportedAchievements, the larger
		if (const GDNode* ra = root.get("reportedAchievements"); ra && ra->kind == GDNode::Kind::Dict)
			for (auto& [k, v] : ra->dict)
				if (dictValueInt(v) > 0 && !gm->get<bool>("ach_" + k))
					gm->set<bool>("ach_" + k, true);

		// ---- GameStatsManager::dataLoaded (:355457-356095) ----
		const int binaryVersion = dsInt(root, "binaryVersion");
		if (const GDNode* gv = root.get("GS_value"); gv && gv->kind == GDNode::Kind::Dict)
		{
			for (auto& [k, v] : gv->dict)
			{
				if (k.rfind("unique_", 0) == 0)
				{
					// secret coins: only if missing and valid, + stat "8"
					const std::string coin = k.substr(7);
					if (!GameStatsManager::hasSecretCoin(coin) && isSecretCoinValid(k))
					{
						GameStatsManager::storeSecretCoin(coin, false);
						GameStatsManager::incrementStat("8", 1, false);
					}
					continue;
				}
				char* end = nullptr;
				const long n = std::strtol(k.c_str(), &end, 10);
				if (!end || *end) continue;
				const bool merged = n <= 2 || n == 9 || n == 10 || n == 11 || n == 22 || n >= 42 ||
									(n >= 30 && n <= 39 && binaryVersion != 38);
				if (!merged) continue;   // the local value stays
				const int remote = dictValueInt(v);
				if (remote > GameStatsManager::getStat(k)) GameStatsManager::setStat(k, remote);
			}
		}
		// GS_3 verified user coins: union + stat "12"
		if (const GDNode* uc = root.get("GS_3"); uc && uc->kind == GDNode::Kind::Dict)
			for (auto& [k, v] : uc->dict)
				if (!GameStatsManager::hasUserCoin(k))
				{
					GameStatsManager::storeUserCoin(k, false);
					GameStatsManager::incrementStat("12", 1, false);
				}
		// currency / stars / diamond dicts: mergeDictsSaveLargestInt (dict members by awardCurrencyForLevel
		// :356292-356312 / getAwardedDiamondsForLevel :343146)
		for (auto [gsKey, odDict] : {std::pair<const char*, const char*>{"GS_10", "gsm_mcs_"}, {"GS_7", "gsm_ocs_"},
				{"GS_23", "gsm_gcs_"}, {"GS_9", "gsm_os_"}, {"GS_17", "gsm_ts_"}, {"GS_18", "gsm_gds_"}, {"GS_24", "gsm_tds_"}})
		{
			const GDNode* d = root.get(gsKey);
			if (!d || d->kind != GDNode::Kind::Dict) continue;
			for (auto& [k, v] : d->dict)
			{
				const int remote = dictValueInt(v);
				if (remote > GameStatsManager::getDictInt(odDict, k)) GameStatsManager::setDictInt(odDict, k, remote);
			}
		}
		// GS_20: if (remote > awardedBonusKeys) setAwardedBonusKeys(remote) (:356090-356092)
		if (const int bk = dsInt(root, "GS_20"); bk > gm->get<int>("gsm_bonusKeys"))
			gm->set<int>("gsm_bonusKeys", bk);

		// ---- GameLevelManager::dataLoaded + recountUserStats ----
		auto glm = GameLevelManager::getInstance();
		glm->loadCloudLevels(root);
		glm->recountUserStats(starsList, root);

		gm->save();
		glm->saveMainLevelsToDisk();
		glm->saveLevelsToDisk();
		return true;
	}
}
