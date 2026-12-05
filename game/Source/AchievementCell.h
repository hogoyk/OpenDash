#pragma once

#include "axmol/ui/Widget.h"

namespace AchievementManager
{
	struct Achievement;
}

// GD AchievementCell (loadFromDict 0x1470f0, draw 0x1487a0): one AchievementsLayer row, 356 x 80 (CustomListView type 3).
// Locked: a grey player square with a lock; earned: the unlock's GJItemIcon (or GJ_achImage) and the completed tick.
class AchievementCell : public ax::ui::Widget
{
public:
	static AchievementCell* create(const AchievementManager::Achievement& achievement, int row, float width = 356.f,
								   float height = 80.f);

private:
	bool init(const AchievementManager::Achievement& achievement, int row, float width, float height);
};
