#pragma once
#include <string>

#include "PopupLayer.h"

namespace ax
{
	class Sprite;
}

// GJPathsLayer (2.2081 create 0x284b00, init 0x284c00, onPath 0x2851b0, nameForPath 0x284890): the ring of the
// ten paths opened from CreatorLayer's Paths button. Loads GJ_PathSheet.plist while open.
class GJPathsLayer : public PopupLayer
{
public:
	static GJPathsLayer* create();
	bool init();
	void onExit() override;

	// GJPathsLayer::nameForPath (:284890): 1 Fire, 2 Ice, 3 Poison, 4 Shadow, 5 Lava, 6 Earth, 7 Blood, 8 Metal,
	// 9 Light, 10 Souls; anything else "NA"
	static std::string nameForPath(int pathID);

private:
	void onPath(int pathID);
};

// GJPathPage (2.2081 init 0x2855e0): PARTIAL - title, path icon and close; not the progress bar, activation or the
// unlock animation.
class GJPathPage : public PopupLayer
{
public:
	static GJPathPage* create(int pathID);
	bool init(int pathID);

private:
	int _pathID = 0;
};

// GJPathSprite (2.2081 create 0x289050, updateState 0x289220): "pathIcon_%02d_001.png" with the level number
// (stat pathID + 29, floor(stat / 100)) once unlocked. The locked art (CCSpriteGrayscale) is not ported.
namespace GJPathSprite
{
	ax::Sprite* create(int pathID);
}
