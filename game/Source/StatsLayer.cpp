#include "StatsLayer.h"

#include "GameStatsManager.h"
#include "StatsCell.h"

USING_NS_AX;

// MenuLayer::onStats (0x474de0): GJDropDownLayer::init("Stats", 220)
StatsLayer* StatsLayer::create()
{
	auto* layer = new (std::nothrow) StatsLayer();
	if (layer && layer->init(layer->_listView, "Stats", 220.f))
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// StatsLayer::customSetup (0x6692f0): one StatsObject per stat in this order ("Total orbs collected:" shows stat 22 under
// key 14; "Players destroyed:" only once it is above 0), a CustomListView of type 2 (356 x 220) in the list layer at z 6,
// and the list layer turned (191, 114, 62) at opacity 255
void StatsLayer::customSetup()
{
	std::vector<StatsObject> stats;
	auto add = [&stats](const char* key, const char* statKey) { stats.push_back({key, GameStatsManager::getStat(statKey)}); };
	add("1", "1");
	add("2", "2");
	add("6", "6");
	add("28", "28");
	add("13", "13");
	add("14", "22");
	add("3", "3");
	add("4", "4");
	add("42", "42");
	add("5", "5");
	add("15", "15");
	add("8", "8");
	add("12", "12");
	add("7", "7");
	add("40", "40");
	add("10", "10");
	add("11", "11");
	add("41", "41");
	if (GameStatsManager::getStat("9") > 0)
		add("9", "9");

	_listView->setAnchorPoint(Vec2(0.5f, 0.5f));
	_listView->setBounceEnabled(true);
	_listView->setScrollBarEnabled(false);
	for (int i = 0; i < (int)stats.size(); i++)
		_listView->pushBackCustomItem(StatsCell::create(stats[i], i));

	// the list layer (GJDropDownLayer m_listLayer) holds the list view
	if (Node* listLayer = _listView->getParent())
	{
		listLayer->setColor(Color32(191, 114, 62, 255));
		listLayer->setOpacity(255);
	}
}
