#pragma once
#include <functional>
#include <string>
#include "axmol/ui/Widget.h"

class GJGameLevel;

namespace ax
{
	class Layer;
	class LayerColor;
}

// GD LevelCell (loadCustomLevelCell gd-ida-decomp.cpp:130839-132039, draw :129281, updateBGColor
// :132132): one online level row, 356 x 90 (CustomListView::getCellHeight type 5).
class LevelCell : public ax::ui::Widget {
public:
	ax::LayerColor* _bgColor = nullptr;
	ax::Layer* _layer = nullptr;
	GJGameLevel* _level = nullptr;
	class MenuItemToggler* _toggler = nullptr;   // +0x248
	class MenuItemSpriteExtra* _button = nullptr;   // +0x230 m_button (the View / Get It / play button)
	ax::Node* _separators = nullptr;              // draw()'s two edge lines
	// +0x242 (DailyLevelNode::init 2.2091 0x172f5b sets it): LevelCell::draw (0x14d560) skips the edge lines
	void setNoSeparators() { if (_separators) _separators->setVisible(false); }

	// a custom song with no SongInfo yet (a level saved before the infos were kept): asked for once, the label updates
	bool _songListener = false;
	~LevelCell() override;

	void updateBGColor(int row);
	static LevelCell* create(GJGameLevel* level, float width = 356.f, float height = 90.f);
	bool init(GJGameLevel* level, float width, float height);
	// LevelCell::loadFromLevel (2.2091 0x148a80): (re)builds the row for level
	void loadFromLevel(GJGameLevel* level);
	// the list's cell delegate (GD m_tableView->m_cellDelegate->cellPerformedAction(cell, listType, action, 0)): the safe's
	// key button (tag 5) sends action 9, its chest (tag 6) action 10 (LevelBrowserLayer::cellPerformedAction 0x3eab00)
	std::function<void(LevelCell*, int action)> _cellAction;
	// FUN_140148cc0: the copy of a safe row's level that opens as a daily (+0x3e0 = the row's +0x584)
	static GJGameLevel* safeLevelCopy(GJGameLevel* level);
	// FUN_140148d30: after a key unlock the row is rebuilt and its old button bursts away
	void playUnlockEffect();
	// LevelCell::loadLocalLevelCell (2.2091 0x14c7f0): the row of a created level (levelType 2)
	void loadLocalLevelCell(ax::Node* menu);
	// LevelCell::loadFromLevel's tail (2.2091 0x148a80): the check box of a level whose browser has a selection strip,
	// 50 left of the button (+0x250). Its callback 0x148c70 flips +0x34b and posts LevelSelectionChangedNotification
	void addSelectToggle(ax::Node* menu, const ax::Vec2& buttonPos);

	// GameToolbox::intToShortString (PC 0x69150): 1.2K / 123K / 1.2M
	static std::string intToShortString(int value);
	// GameStatsManager::getBaseCurrency (PC getBaseCurrencyForLevel 0x1e0480, online levels)
	static int getBaseCurrency(int stars);
};
