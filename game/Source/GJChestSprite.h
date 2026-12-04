#pragma once

#include "axmol/2d/Sprite.h"
#include "axmol/base/Types.h"

// GD 2.2091 GJChestSprite (create 0x566f50, switchToState 0x567150): an empty CCSprite holding the current state's
// chest art as children. States: 2 closed, 3 opening, 4 open. Type 1 is drawn at 0.8.
class GJChestSprite : public ax::Sprite
{
public:
	static GJChestSprite* create(int chestType);

	void switchToState(int state, bool instant);
	// alias used by InboxCells
	bool switchState(int state, bool instant) { switchToState(state, instant); return true; }

	// the colour / opacity go to the first child too; m_dark scales the colour by 0.4
	void setColor(const ax::Color32& color) override;
	void setOpacity(uint8_t opacity) override;

	int _chestType = 0;     // m_chestType
	int _spriteState = 0;   // m_spriteState
	bool _dark = false;     // m_dark
};
