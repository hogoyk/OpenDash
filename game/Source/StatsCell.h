#pragma once

#include <string>

#include "axmol/ui/Widget.h"

namespace ax
{
	class Layer;
	class LayerColor;
}

// GD StatsObject (create 0x14e7a0): a GameStatsManager stat key and the value shown for it
struct StatsObject
{
	std::string key;
	int value = 0;
};

// GD StatsCell: one row of the Stats list (CustomListView type 2: 356 x 40), the stat's title on the left and its value on
// the right, both goldFont.
class StatsCell : public ax::ui::Widget
{
public:
	static StatsCell* create(const StatsObject& object, int index);
	// StatsCell::getTitleFromKey (0x14eb90): the row title of a stat key, the key itself when it has none
	static std::string getTitleFromKey(const std::string& key);

private:
	bool init(const StatsObject& object, int index);
	void loadFromObject(const StatsObject& object);   // 0x14e920

	ax::LayerColor* _bgColor = nullptr;   // TableViewCell m_backgroundLayer
	ax::Layer* _layer = nullptr;          // TableViewCell m_mainLayer
};
