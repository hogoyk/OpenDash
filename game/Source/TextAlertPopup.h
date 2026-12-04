#pragma once

#include <string>

#include "axmol/scene/Node.h"

namespace ax
{
	class Label;
	namespace ui { class Scale9Sprite; }
}

// GD TextAlertPopup (2.209 create 0x3a5ca0, init 0x3a5dd0): a short centred toast that fades in 0.1 s, holds `delay` s,
// fades out 0.2 s and removes itself; `alpha` > 0 adds a black box behind it.
class TextAlertPopup : public ax::Node
{
public:
	static TextAlertPopup* create(const std::string& text, float delay, float scale, int alpha, const std::string& font = "");
	bool init(const std::string& text, float delay, float scale, int alpha, const std::string& font);
	// TextAlertPopup::setLabelColor (Android 2.2091 0xa206a4)
	void setLabelColor(const ax::Color32& c);
	// TextAlertPopup::setAlertPosition (0xa206d0): at (frac.x * W + width / 2 + off.x, frac.y * H + height / 2 + off.y)
	void setAlertPosition(const ax::Vec2& frac, const ax::Vec2& off);

private:
	ax::Label* _label = nullptr;               // +0x148
	ax::ui::Scale9Sprite* _bg = nullptr;       // +0x150
	float _width = 0.f, _height = 0.f;         // +0x140 / +0x144: scaled label size
};
