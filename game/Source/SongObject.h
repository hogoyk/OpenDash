#pragma once

#include "axmol/scene/Node.h"

// A row of the songs list: just the id of the song it stands for (-1 = the list's extra last row).
class SongObject : public ax::Node
{
public:
	int _songID = 0;

	static SongObject* create(int id);
};
