#pragma once
#include <memory>

struct GJMapPack;

namespace ax::ui
{
	class Widget;
}

// MapPackCell (2.2081 MapPackCell::loadFromMapPack @ 0xb1c60): one 356 x 100 row of the map pack browser.
namespace MapPackCell
{
	ax::ui::Widget* create(const std::shared_ptr<GJMapPack>& pack, float w, float h, int row);
}
