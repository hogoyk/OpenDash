#pragma once

// jukebox/ui/list/song_cell.hpp/.cpp: a song of a multi-song level in the NONG list (active name, artist, #id, arrow).

#include <functional>

#include "axmol/scene/Node.h"
#include "jukebox/Nong.h"

namespace jukebox
{

class SongCell : public ax::Node
{
public:
	static SongCell* create(int id, SongMetadata* songInfo, const ax::Vec2& size, std::function<void()> selectCallback);

protected:
	bool init(int id, SongMetadata* songInfo, const ax::Vec2& size, std::function<void()> selectCallback);
	SongMetadata* m_active = nullptr;
	int m_songID = 0;
	std::function<void()> m_callback;
};

}  // namespace jukebox
