#pragma once

#include <string>
#include <vector>

class GJGameLevel;

// GD AchievementManager (2.2091 init 0xa0c0) and the GameManager / GameStatsManager achievement helpers that sit on it.
// The achievement list is AchievementUnlocks.inc (AchievementManager::addManualAchievements 0xa6d0, generated).
// Save: an earned achievement is the bool "ach_<id>" (GameStatsManager::isAchievementEarned); a partial percent
// (m_reportedAchievements below 100) is the int "achp_<id>".
namespace AchievementManager
{
	// one addAchievement (0xa150) dictionary
	struct Achievement
	{
		const char* identifier;
		const char* title;
		const char* achievedDescription;
		const char* unachievedDescription;
		const char* icon;    // the unlock: "icon_05", "ship_12" ... ("" = none)
		int limits;          // 0 = none; 2..4 also mark it "un" (left out of the sorted list)
		int order;           // 1-based addAchievement call order
	};

	// every achievement, in order
	const std::vector<Achievement>& allAchievements();
	// getAchievementsWithID (0x3c560): nullptr when unknown
	const Achievement* getAchievementsWithID(const std::string& id);
	// m_allAchievementsSorted = getAllAchievementsSorted(true) (0x3c320): the ones without "un", by "order"
	const std::vector<const Achievement*>& allAchievementsSorted();

	// percentForAchievement (0x3c250) / isAchievementEarned (0x3c230)
	int percentForAchievement(const std::string& id);
	bool isAchievementEarned(const std::string& id);
	// AchievementManager::reportAchievementWithID (0x3cff0): stores min(percent, 100) when higher; at 100 notifies
	void reportAchievementWithID(const std::string& id, int percent);
	// notifyAchievementWithID (0x3ccb0): the AchievementNotifier bar (title, achievedDescription, icon)
	void notifyAchievementWithID(const std::string& id);
	// achievementForUnlock (0x3ca10): the achievement whose "icon" is the item ("" when none)
	std::string achievementForUnlock(int itemID, int unlockType);

	// GameManager::getUnlockForAchievement (0x277870): the achievement's "icon" as (itemID, unlockType); 0 / 0 if none
	void getUnlockForAchievement(const std::string& id, int& itemID, int& unlockType);
	// GameManager::completedAchievement (0x278140): unlocks the achievement's item (the GameManager unlock dict)
	void completedAchievement(const std::string& id);
	// GameManager::reportAchievementWithID (0x2790e0): completedAchievement at 100, then the AchievementManager report
	void reportAchievement(const std::string& id, int percent);
	// GameManager::reportPercentageForLevel (0x278580): the main / tower / world level achievements
	void reportPercentageForLevel(int levelID, int percent, bool practice);
	// GameStatsManager 0x2e0880 (checkCoinAchievement): the "all 3 secret coins" achievements of levels 14 / 18 / 20
	// and Tower levels 5001-5004
	void checkCoinAchievement(GJGameLevel* level);
	// GameStatsManager::checkAchievement (0x2db410): the achievements of a stat, run whenever it is set
	void checkStatAchievement(const std::string& key);
}
