#pragma once
#include "DropDownLayer.h"
#include "axmol/ui/ListView.h"

// GD SongsLayer (a GJDropDownLayer, create 0x6368e0): the "Soundtrack" list of every official song
class SongsLayer : public DropDownLayer
{
	ax::ui::ListView* m_listView = ax::ui::ListView::create();

public:
	static SongsLayer* create();
	void customSetup() override;
};
