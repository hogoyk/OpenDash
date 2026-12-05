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
	namespace
	{
		struct Goal { const char* id; float div; };   // div 0 = "stat >= 1" (100)
		struct StatGoals { int stat; std::vector<Goal> goals; };

		// (int)floorf((float)stat / div * 100); the shard stats 16-20 divide as ints first
		int goalPercent(int stat, float div, bool intDiv)
		{
			if (div == 0.f) return 100;
			const float q = intDiv ? (float)(stat / (int)div) : (float)stat / div;
			return (int)std::floor(q * 100.f);
		}

		void reportGoals(int stat, const std::vector<Goal>& goals, bool intDiv)
		{
			for (const Goal& g : goals)
				if (g.div != 0.f || stat >= 1) reportAchievement(g.id, goalPercent(stat, g.div, intDiv));
		}

		const std::vector<StatGoals>& statGoals()
		{
			static std::vector<std::vector<std::string>> ids;
			static const std::vector<StatGoals> table = [] {
				std::vector<StatGoals> t;
				// (stat, ids in order, divisors; 0 = reached at 1)
				auto add = [&](int stat, std::vector<std::string> names, std::vector<float> divs) {
					ids.push_back(std::move(names));
					StatGoals sg{stat, {}};
					for (size_t i = 0; i < divs.size(); i++) sg.goals.push_back({ids.back()[i].c_str(), divs[i]});
					t.push_back(std::move(sg));
				};
				auto num = [](const char* p, int from, int to) {
					std::vector<std::string> v;
					for (int i = from; i <= to; i++) v.push_back(fmt::format("geometry.ach.{}{:02}", p, i));
					return v;
				};
				auto plain = [](std::vector<std::string> v) {
					for (auto& s : v) s = "geometry.ach." + s;
					return v;
				};
				add(1, num("jump", 1, 11), {1000, 10000, 20000, 50000, 100000, 200000, 300000, 400000, 500000, 750000, 1000000});
				add(2, num("attempt", 1, 14), {100, 500, 2000, 10000, 20000, 30000, 40000, 60000, 80000, 100000, 135000, 185000, 250000, 300000});
				add(4, num("custom", 1, 14), {0, 10, 50, 100, 200, 300, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000});
				add(5, num("demon", 1, 27), {0, 2, 3, 4, 5, 10, 15, 20, 30, 40, 50, 60, 70, 80, 90, 100, 120, 140, 160, 180, 200, 225, 250, 300, 350, 400, 500});
				add(6, num("stars", 1, 33), {100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1500, 2000, 2500, 3000, 3500, 4000, 4500, 5000, 5500, 6000,
											 6500, 7000, 7500, 8000, 9000, 10000, 12000, 14000, 16000, 18000, 20000, 22500, 25000});
				add(7, num("mappacks", 1, 10), {0, 5, 10, 15, 20, 25, 30, 35, 40, 45});
				add(8, num("coins", 1, 28), {5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 115, 120, 130, 140, 150, 160});
				add(9, plain({"secret01", "secret02", "secret02b", "secret03", "secret03b", "secret18"}), {0, 50, 100, 200, 500, 750});
				add(10, plain({"like02", "like02b", "like03", "like04", "like05", "like06"}), {100, 500, 1000, 2000, 3000, 4000});
				add(11, plain({"rateDiff02", "rateDiff02b", "rateDiff03", "rateDiff04"}), {100, 500, 1000, 2000});
				add(12, num("usercoins", 1, 40), {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160, 170, 180, 190, 200, 225, 250, 300,
												  350, 425, 500, 600, 700, 800, 900, 1000, 1200, 1400, 1600, 1800, 2000, 2300, 2600, 3000});
				add(13, num("diamonds", 1, 18), {100, 250, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 6000, 7000, 9000, 11000, 14000, 17000, 20000, 25000});
				add(15, num("daily", 1, 7), {0, 25, 50, 100, 150, 250, 365});
				const char* shards[] = {"Shadow", "Poison", "Fire", "Ice", "Lava", "Earth", "Blood", "Metal", "Light", "Soul"};
				const int shardStats[] = {16, 17, 18, 19, 20, 23, 24, 25, 26, 27};
				for (int i = 0; i < 10; i++) add(shardStats[i], num(fmt::format("shard{}", shards[i]).c_str(), 1, 5), {5, 15, 35, 65, 100});
				add(28, num("moons", 1, 26), {100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1500, 2000, 2500, 3000, 3500, 4000, 4500, 5000, 5500, 6000,
											  6500, 7000, 7500, 8000, 9000, 10000});
				add(40, num("gauntlets", 1, 4), {0, 5, 10, 15});
				add(41, num("lists", 1, 7), {0, 10, 25, 50, 100, 150, 200});
				add(42, num("insane", 1, 10), {5, 10, 25, 50, 75, 100, 200, 300, 400, 500});
				add(44, num("hyped", 1, 1), {0});
				// the shard bonuses: the lowest of the five shards
				add(-1, num("shardBonus", 1, 5), {5, 15, 35, 65, 100});
				add(-2, num("shardBonusB", 1, 5), {5, 15, 35, 65, 100});
				return t;
			}();
			return table;
		}

		const StatGoals* goalsFor(int stat)
		{
			for (const auto& g : statGoals())
				if (g.stat == stat) return &g;
			return nullptr;
		}

		int lowestStat(std::initializer_list<const char*> keys)
		{
			int m = GameStatsManager::getStat(*keys.begin());
			for (const char* k : keys) m = std::min(m, GameStatsManager::getStat(k));
			return m;
		}
	}

	// GameStatsManager::checkAchievement (2.2091 0x2db410): the stat's goals; the shard stats 16-20 also the bonus of the
	// lowest of 16-20 (int division), 23-27 that of 23-27; 30-39 the paths
	void checkStatAchievement(const std::string& key)
	{
		const int k = std::atoi(key.c_str());
		if (k >= 30 && k <= 39)
		{
			const float stat = (float)GameStatsManager::getStat(key);
			for (int i = 100, n = 1; i <= 1000; i += 100, n++)
				reportAchievement(fmt::format("geometry.ach.path{:02}.{:02}", k - 29, n), (int)std::floor(stat / (float)i * 100.f));
			return;
		}
		const StatGoals* g = goalsFor(k);
		if (!g) return;
		const bool intDiv = k >= 16 && k <= 20;
		reportGoals(GameStatsManager::getStat(key), g->goals, intDiv);
		if (intDiv)
			reportGoals(lowestStat({"18", "19", "17", "16", "20"}), goalsFor(-1)->goals, true);
		else if (k >= 23 && k <= 27)
			reportGoals(lowestStat({"23", "24", "25", "26", "27"}), goalsFor(-2)->goals, false);
	}
}
