#pragma once

#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

// One gauntlet as the server lists it (getGJGauntlets21.php, GJMapPack::create 2.209 0x268940): key 1 id, 2 name,
// 3 colour string, 4/5/6 ints, 7 the "," separated level ids
struct GauntletPack
{
	int id = 0;                 // key 1 (GJMapPack +0x148)
	std::string name;           // key 2
	std::string colors;         // key 3 (GJMapPack::parsePackColors input)
	int key4 = 0, key5 = 0, key6 = 0;   // keys 4/5/6 (+0x14c is key 6)
	std::vector<int> levels;    // key 7 (GJMapPack +0x140 string array)
};

// GauntletNode (2.209 0x2fe940 generateNode): one 110 x 234 carousel tile of the gauntlet select screen, origin at
// the centre
class GauntletNode : public ax::Node
{
public:
	static GauntletNode* create(const GauntletPack& pack);

	// GauntletNode::nameForType (2.209 0x301970); "Unknown" for ids GD has no name for
	static std::string nameForType(int type);
	// GauntletNode::frameForType (2.209 0x3005f0): the island sprite-frame name, default island_fire_001.png
	static std::string frameForType(int type);
	// GJMapPack::completedMaps (2.209 0x2698a0): the pack's levels that are completed (key "c_<id>")
	static int completedMaps(const GauntletPack& pack);

	// the lock state (GauntletNode +0x160)
	void setLocked(bool locked);
	bool isLocked() const { return _locked; }

	int gauntletID() const { return _pack.id; }

private:
	bool init(const GauntletPack& pack);
	void generateNode();

	GauntletPack _pack;
	bool _locked = false;   // +0x160
};
