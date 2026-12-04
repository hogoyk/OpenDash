#pragma once

#include <memory>
#include <string>

namespace ax::ui
{
	class Widget;
}

class GJUserScore;
struct GJLevelList;

namespace OnlineCells
{
	// GJScoreCell::loadFromScore (gd-ida-decomp.cpp:135599-136033) as a user-search row (cell type 13, 60 high)
	ax::ui::Widget* createUserCell(const GJUserScore& s, float w, float h, int row);

	// LevelListCell::loadFromList (:138590-139140), cell type 27 (90 high)
	ax::ui::Widget* createListCell(const std::shared_ptr<GJLevelList>& list, float w, float h, int row);

	// GJLevelList::frameForListDifficulty (:277369-277435), mode 0
	std::string listDifficultyFrame(int difficulty);

	// GJLevelList::showListInfo (:277296-277353)
	void showListInfo(const GJLevelList& list);

	// number of the list's levels the player has beaten (GJLevelList::completedLevels)
	int completedLevels(const GJLevelList& list);
}
