#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

// GJMapPack (2.2081 GJMapPack::create @ 0x170120): one '|'-separated record of getGJMapPacks21.php, ':'-separated
// key:value pairs; decomp field offsets in the comments.
struct GJMapPack
{
	int packID = 0;                              // key 1 (+0x148)
	std::string name;                            // key 2 (+0x158)
	std::string levelsStr;                       // key 3 (+0x178): the level ids, sent as str of getGJLevels21 type 10
	std::vector<int> levels;                     // key 3 split on ',' (+0x140)
	int difficulty = 0;                          // key 6 (+0x14c)
	int stars = 0;                               // key 4 (+0x150)
	int coins = 0;                               // key 5 (+0x154)
	unsigned char barColor[3] = {255, 255, 255}; // key 7 "r,g,b" (+0x198): progress fill
	unsigned char nameColor[3] = {255, 255, 255}; // key 8 "r,g,b" (+0x19b): name label

	// GJMapPack::create(CCDictionary*) (:170120) over one parsed record
	static std::shared_ptr<GJMapPack> create(const std::map<std::string, std::string>& dict);
};
