#pragma once

#include "axmol/2d/Layer.h"

// GauntletSprite (2.209 toggleLockedSprite 0x2face0): the 60x60 node of one gauntlet level: the island icon (GauntletNode::frameForType),
// greyed out with gauntletLock_001.png on top when locked. GauntletLayer adds the info children on the same node.
class GauntletLevelButton : public ax::Node
{
public:
	static GauntletLevelButton* create(int gauntletID);

	// GauntletSprite::toggleLockedSprite: swaps the icon child for the locked (grey + lock) or unlocked island
	void toggleLockedSprite(bool locked);

	int gauntletID() const { return _gauntletID; }

private:
	bool init(int gauntletID);
	// GauntletSprite::addLockedSprite
	void addLockedSprite();

	int _gauntletID = 0;
	ax::Node* _icon = nullptr;
};
