#include "AchievementManager.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "AchievementNotifier.h"
#include "GJGameLevel.h"
#include "GJItemIcon.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "fmt/format.h"

namespace
{
	using AchievementManager::Achievement;

	struct Row
	{
		const char* id;
		const char* title;
		const char* achieved;
		const char* unachieved;
		const char* icon;
		int limits;
	};
	const Row kRows[] = {
#include "AchievementUnlocks.inc"
	};

	const std::unordered_map<std::string, size_t>& indexByID()
	{
		static const std::unordered_map<std::string, size_t> map = [] {
			std::unordered_map<std::string, size_t> m;
			const auto& all = AchievementManager::allAchievements();
			for (size_t i = 0; i < all.size(); i++)
				m[all[i].identifier] = i;
			return m;
		}();
		return map;
	}

	// storeAchievementUnlocks (0x3c630): "icon" -> achievement id, over the dictionary's keys in insertion order (the
	// call order), so of two achievements with one unlock the later one is kept
	const std::unordered_map<std::string, std::string>& achievementUnlocks()
	{
		static const std::unordered_map<std::string, std::string> map = [] {
			std::unordered_map<std::string, std::string> m;
			for (const auto& a : AchievementManager::allAchievements())
				if (a.icon[0])
					m[a.icon] = a.identifier;
			return m;
		}();
		return map;
	}

	// the "<type>_<id>" icon names are split at every '_' (the cell's and the unlock's sub_1400959D0)
	std::vector<std::string> splitIcon(const std::string& s)
	{
		std::vector<std::string> parts;
		size_t start = 0;
		while (true)
		{
			const size_t at = s.find('_', start);
			std::string piece = s.substr(start, at == std::string::npos ? std::string::npos : at - start);
			if (at == std::string::npos)
			{
				if (!piece.empty())
					parts.push_back(std::move(piece));
				break;
			}
			parts.push_back(std::move(piece));
			start = at + 1;
		}
		return parts;
	}
}

namespace AchievementManager
{
	const std::vector<Achievement>& allAchievements()
	{
		static const std::vector<Achievement> all = [] {
			std::vector<Achievement> v;
			int order = 0;
			for (const Row& r : kRows)
				v.push_back({r.id, r.title, r.achieved, r.unachieved, r.icon, r.limits, ++order});
			return v;
		}();
		return all;
	}

	const Achievement* getAchievementsWithID(const std::string& id)
	{
		auto it = indexByID().find(id);
		return it == indexByID().end() ? nullptr : &allAchievements()[it->second];
	}

	// getAllAchievementsSorted(true) (0x3c320): addAchievement sets "un" for limits 2..4 ((unsigned)(limits - 2) <= 2);
	// CompareFunction (0x9e60) sorts by "order"
	const std::vector<const Achievement*>& allAchievementsSorted()
	{
		static const std::vector<const Achievement*> sorted = [] {
			std::vector<const Achievement*> v;
			for (const auto& a : allAchievements())
				if ((unsigned)(a.limits - 2) > 2)
					v.push_back(&a);
			std::stable_sort(v.begin(), v.end(), [](const Achievement* a, const Achievement* b) { return a->order < b->order; });
			return v;
		}();
		return sorted;
	}

	int percentForAchievement(const std::string& id)
	{
		if (GameStatsManager::isAchievementEarned(id))
			return 100;
		return GameManager::getInstance()->get<int>("achp_" + id);
	}

	bool isAchievementEarned(const std::string& id)
	{
		return percentForAchievement(id) >= 100;
	}

	// 0x3cff0 (the Steam achievement call at 100 is left out)
	void reportAchievementWithID(const std::string& id, int percent)
	{
		const int current = percentForAchievement(id);
		if (current >= 100)
			return;
		if (percent <= current)
		{
			if (percent < 100)
				return;
			notifyAchievementWithID(id);
			return;
		}
		const int stored = std::min(percent, 100);
		auto gm = GameManager::getInstance();
		if (stored >= 100)
		{
			GameStatsManager::reportAchievement(id);   // "ach_<id>" + save
			notifyAchievementWithID(id);
		}
		else
		{
			gm->set<int>("achp_" + id, stored);
		}
	}

	void notifyAchievementWithID(const std::string& id)
	{
		const Achievement* a = getAchievementsWithID(id);
		if (!a)
			return;
		AchievementNotifier::sharedState()->notifyAchievement(a->title, a->achievedDescription, a->icon, false);
	}

	std::string achievementForUnlock(int itemID, int unlockType)
	{
		const char* prefix;
		switch (unlockType)
		{
		case 1: prefix = "icon_"; break;
		case 2: prefix = "color_"; break;
		case 3: prefix = "color2_"; break;
		case 4: prefix = "ship_"; break;
		case 5: prefix = "ball_"; break;
		case 6: prefix = "bird_"; break;
		case 7: prefix = "dart_"; break;
		case 8: prefix = "robot_"; break;
		case 9: prefix = "spider_"; break;
		case 10: prefix = "special_"; break;
		case 11: prefix = "death_"; break;
		case 12: prefix = "item_"; break;
		case 13: prefix = "swing_"; break;
		case 14: prefix = "jetpack_"; break;
		case 15: prefix = "shipstreak_"; break;
		default: prefix = " _"; break;
		}
		std::string key = prefix;
		if (itemID < 10)
			key += "0";
		key += std::to_string(itemID);
		auto it = achievementUnlocks().find(key);
		return it == achievementUnlocks().end() ? std::string() : it->second;
	}

	void getUnlockForAchievement(const std::string& id, int& itemID, int& unlockType)
	{
		itemID = 0;
		unlockType = 0;
		const Achievement* a = getAchievementsWithID(id);
		if (!a)
			return;
		const auto parts = splitIcon(a->icon);
		if (parts.size() < 2)
			return;
		const std::string& t = parts[0];
		itemID = std::atoi(parts[1].c_str());
		if (t == "icon") unlockType = 1;
		else if (t == "ship") unlockType = 4;
		else if (t == "ball") unlockType = 5;
		else if (t == "bird") unlockType = 6;
		else if (t == "dart") unlockType = 7;
		else if (t == "special") unlockType = 10;
		else if (t == "robot") unlockType = 8;
		else if (t == "spider") unlockType = 9;
		else if (t == "death") unlockType = 11;
		else if (t == "item") unlockType = 12;
		else if (t == "swing") unlockType = 13;
		else if (t == "jetpack") unlockType = 14;
		else if (t == "shipstreak") unlockType = 15;
		else if (t == "color") unlockType = 2;
		else if (t == "color2") unlockType = 3;
	}

	// GameManager::colorKey (0x277680) "c<type == 2>_<id>" / iconKey (0x2771b0) of unlockTypeToIconType, in the unlock dict
	void completedAchievement(const std::string& id)
	{
		int itemID = 0, unlockType = 0;
		getUnlockForAchievement(id, itemID, unlockType);
		if (!unlockType)
			return;
		std::string key;
		if ((unsigned)(unlockType - 2) <= 1)
		{
			key = fmt::format("c{}_{}", unlockType == 2 ? 1 : 0, itemID);
		}
		else
		{
			const char* p = "i_";
			switch (GJGarage::unlockTypeToIconType(unlockType))
			{
			case GJGarage::kShip: p = "ship_"; break;
			case GJGarage::kBall: p = "ball_"; break;
			case GJGarage::kUfo: p = "bird_"; break;
			case GJGarage::kWave: p = "dart_"; break;
			case GJGarage::kRobot: p = "robot_"; break;
			case GJGarage::kSpider: p = "spider_"; break;
			case GJGarage::kSwing: p = "swing_"; break;
			case GJGarage::kJetpack: p = "jetpack_"; break;
			case GJGarage::kDeathEffect: p = "death_"; break;
			case GJGarage::kSpecial: p = "special_"; break;
			case GJGarage::kItem: p = "item_"; break;
			case GJGarage::kShipFire: p = "shipstreak_"; break;
			default: break;
			}
			key = p + std::to_string(itemID);
		}
		GameManager::getInstance()->set<bool>("gm_unlock_" + key, true);
	}

	void reportAchievement(const std::string& id, int percent)
	{
		if (percentForAchievement(id) >= 100)
			return;
		if (percent >= 100)
			completedAchievement(id);
		reportAchievementWithID(id, percent);
	}

	// GameManager 0x279180 (after a 100% report of level 1-3 / Clubstep): the two Steam bonus achievements
	static void checkSteamAchievementUnlock()
	{
		if (percentForAchievement("geometry.ach.level01b") >= 100 && percentForAchievement("geometry.ach.level02b") >= 100 &&
			percentForAchievement("geometry.ach.level03b") >= 100 && percentForAchievement("geometry.ach.steam01") < 100)
		{
			completedAchievement("geometry.ach.steam01");
			reportAchievementWithID("geometry.ach.steam01", 100);
		}
		if (percentForAchievement("geometry.ach.level14b") >= 100 && percentForAchievement("geometry.ach.steam02") < 100)
		{
			completedAchievement("geometry.ach.steam02");
			reportAchievementWithID("geometry.ach.steam02", 100);
		}
	}

	void reportPercentageForLevel(int levelID, int percent, bool practice)
	{
		std::string id;
		if (practice)
		{
			if (levelID >= 1 && levelID <= 22)
				id = fmt::format("geometry.ach.level{:02}a", levelID);
			else if (levelID >= 2001 && levelID <= 2010)
				id = fmt::format("geometry.ach.world.level{:03}a", levelID - 2000);
			else
				return;
		}
		else
		{
			// 95..99 in normal mode: "So close"
			if ((unsigned)(percent - 95) <= 4 && percentForAchievement("geometry.ach.special01") < 100)
			{
				completedAchievement("geometry.ach.special01");
				reportAchievementWithID("geometry.ach.special01", 100);
			}
			if (levelID >= 1 && levelID <= 22)
				id = fmt::format("geometry.ach.level{:02}b", levelID);
			else if (levelID == 1001)
				id = "geometry.ach.mdlevel01b";
			else if (levelID == 1002)
				id = "geometry.ach.mdlevel02b";
			else if (levelID == 1003)
				id = "geometry.ach.mdlevel03b";
			else if (levelID >= 2001 && levelID <= 2010)
				id = fmt::format("geometry.ach.world.level{:03}b", levelID - 2000);
			else if (levelID == 4001)
				id = "geometry.ach.subzero.level001";
			else if (levelID == 4002)
				id = "geometry.ach.subzero.level002";
			else if (levelID == 4003)
				id = "geometry.ach.subzero.level003";
			else if (levelID == 5001)
				id = "geometry.ach.tower01";
			else if (levelID == 5002)
				id = "geometry.ach.tower02";
			else if (levelID == 5003)
				id = "geometry.ach.tower03";
			else if (levelID == 5004)
				id = "geometry.ach.tower04";
			else
				return;
		}
		reportAchievement(id, percent);
		if (percent >= 100 && (id == "geometry.ach.level01b" || id == "geometry.ach.level02b" || id == "geometry.ach.level03b" ||
							   id == "geometry.ach.level14b"))
			checkSteamAchievementUnlock();
	}

	// 0x2e0880: coins = GameStatsManager 0x2e1470 (the level's collected secret coins); the main levels clamp the
	// percent with fminf(100, ...), the Tower ones do not (the report clamps it anyway)
	void checkCoinAchievement(GJGameLevel* level)
	{
		if (!level || level->_levelType != 1)
			return;
		const char* id;
		bool clamp = false;
		switch (level->_levelID)
		{
		case 14: id = "geometry.ach.demoncoin01"; clamp = true; break;
		case 18: id = "geometry.ach.demoncoin02"; clamp = true; break;
		case 20: id = "geometry.ach.demoncoin03"; clamp = true; break;
		case 5001: id = "geometry.ach.tower01Coin"; break;
		case 5002: id = "geometry.ach.tower02Coin"; break;
		case 5003: id = "geometry.ach.tower03Coin"; break;
		case 5004: id = "geometry.ach.tower04Coin"; break;
		default: return;
		}
		const int coins = GameStatsManager::getCollectedCoinsForLevel(level);
		float pct = std::floor(((float)coins / 3.0f) * 100.0f);
		if (clamp)
			pct = std::fmin(100.0f, pct);
		reportAchievement(id, (int)pct);
	}
}
