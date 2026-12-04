#pragma once

#include "axmol/ui/Widget.h"

class SongObject;

namespace ax
{
	class Layer;
	class LayerColor;
}

// SongCell (2.2091): one row of the Soundtracks list, the title, its artist and a View button for the song's info.
class SongCell : public ax::ui::Widget
{
public:
	static SongCell* create(SongObject* song);
	// CustomListView's row colour: brown (161, 88, 44), the odd rows lighter (194, 114, 62)
	void updateBGColor(int index);

private:
	bool init(SongObject* song);
	void loadFromObject(SongObject* song);   // 0x14fde0
	void onClick();                          // 0x150200

	ax::LayerColor* _bgColor = nullptr;      // TableViewCell m_backgroundLayer
	ax::Layer* _layer = nullptr;             // TableViewCell m_mainLayer
	int _audioID = 0;   // SongObject m_audioID (the object itself is autoreleased)
};
