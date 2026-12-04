#pragma once

#include <set>
#include <string>

class PlayLayer;
namespace ax { class Node; class Sprite; }

// OPENDASH_K1EXPORT=<dir>: the level's drawable geometry + colours for the K1 Max printer game (tools/k1);
// OPENDASH_SMOKE=k1ui: the menu / level-select screens (dumpUI) at the window size OPENDASH_WINSIZE.
class K1Export
{
  public:
	static void dumpLevel(PlayLayer* pl, int levelID);
	// every visible sprite + bitmap-font label under `root` in visit order, world (screen) transforms;
	// menu items get an id and their world box (the tap areas); nodes in `skip` are left out
	static std::string roleOf(ax::Sprite* s);   // which PlayerObject sprite (K1 icon swapping)
	static void dumpUI(ax::Node* root, const std::set<ax::Node*>& skip, const std::string& file);
};
