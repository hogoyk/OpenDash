#pragma once

#include "axmol/math/Vec2.h"

// A page node that takes touches the way a cocos2d targeted touch delegate below the menus would
// (LevelPage::ccTouchBegan, priority 0). Returning true claims the touch.
class BoomScrollTouchTarget
{
public:
	virtual ~BoomScrollTouchTarget() = default;
	virtual bool scrollTouchBegan(ax::Vec2 location) = 0;
};
