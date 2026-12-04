#pragma once

#include "axmol/scene/Node.h"

class CCMoveNode : public ax::Node
{
  public:
	// GD's node sums the commands' tick deltas in DOUBLE (+0x38 / +0x40 static, +0x90 / +0x98 optimized,
	// prepareMoveActions 0x25f3f0); processMoveActions / the claims hand out (float) of them
	struct DPoint { double x = 0.0, y = 0.0; };
	DPoint _newPosStatic, _newPosOptimized;
	// the move commands that fed the node this substep (GD node +0xd8..+0xe0): claimMoveAction zeroes their pending
	// optimized deltas (+0x160 / +0x168) when it hands the static delta to every member
	std::vector<class GroupCommandObject*> _cmds;
	ax::Point _oldPos;
	float _delta1 = 0.f;

	CREATE_FUNC(CCMoveNode);
};