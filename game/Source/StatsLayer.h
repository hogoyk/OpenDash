#pragma once
#include "DropDownLayer.h"
#include "axmol/ui/ListView.h"

// GD StatsLayer (a GJDropDownLayer "Stats", 220 tall; customSetup 0x6692f0): the GameStatsManager stats as StatsCell rows.
// MenuLayer::onStats (0x474de0) adds it at z 100 and shows it with showLayer(false).
class StatsLayer : public DropDownLayer
{
	ax::ui::ListView* _listView = ax::ui::ListView::create();

public:
	static StatsLayer* create();
	void customSetup() override;
};
