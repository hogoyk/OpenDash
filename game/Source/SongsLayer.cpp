#include "SongsLayer.h"
#include "SongObject.h"
#include "SongCell.h"

// SongsLayer::create @ 0x6368e0: GJDropDownLayer::init("Soundtrack", 220)
SongsLayer* SongsLayer::create()
{
	auto* layer = new SongsLayer();
	if (layer->init(layer->m_listView, "Soundtrack", 220.f))
	{
		layer->autorelease();
		return layer;
	}
	delete layer;
	return nullptr;
}

// SongsLayer::customSetup @ 0x6369b0: songs 0..21, then -1 (the practice track)
void SongsLayer::customSetup()
{
	m_listView->setAnchorPoint(ax::Vec2(0.5f, 0.5f));
	m_listView->setBounceEnabled(true);
	m_listView->setScrollBarEnabled(false);

	const int lastSong = 21;
	for (int id = 0; id <= lastSong + 1; id++)
	{
		const int songID = id <= lastSong ? id : -1;
		auto* cell = SongCell::create(SongObject::create(songID));
		cell->updateBGColor(songID);
		m_listView->pushBackCustomItem(cell);
	}
}
