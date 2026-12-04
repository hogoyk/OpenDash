#pragma once

#include <utility>
#include <vector>

// A spawn chain's remap (SpawnTriggerGameObject key 442): old group -> new group. GD keeps a vector of remap-table indices ending in
// -uid of the root Spawn trigger (updateRemapKeys 0x4b90f0); applyRemap (0x21b1c0) runs the maps IN ORDER, each on the previous result (own first)
struct GDRemap
{
	std::vector<std::vector<std::pair<int, int>>> maps;
	int key = 0;   // the root Spawn trigger's uniqueID + 1 (spawnGroup's dedup key part, -last element)
	std::vector<int> gdKeys;   // GD's own form: the tables' indices (GJBaseGameLayer::generateSpawnRemap), then -root uid
	bool empty() const { return maps.empty(); }
	int apply(int group) const
	{
		if (group <= 0) return group;
		for (const auto& m : maps)
			for (const auto& [from, to] : m)
				if (from == group) { group = to; break; }
		return group;
	}
};
