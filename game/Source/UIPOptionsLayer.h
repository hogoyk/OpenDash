#pragma once

#include "PopupLayer.h"

namespace ax
{
	class Sprite;
	class Label;
	class PointerEvent;
}
class Slider;
class SliderThumb;

// GD UIPOptionsLayer (2.2081 init 0x2a5830): drag the practice checkpoint buttons and set their opacity; OK keeps the
// place in GameManager +0x658, Reset puts them at (W/2, bottom + 40). Implemented in GameOptionsLayer.cpp.
class UIPOptionsLayer : public PopupLayer
{
public:
	static UIPOptionsLayer* create();
	void show(Transitions = kNone) override;

private:
	bool initLayer();
	void onClose();
	void onReset();
	void valueDidChange(float value);   // -29: GameManager +0x660, both buttons' opacity
	void updateValueLabel();
	bool touchBegan(ax::PointerEvent* e);
	void touchMoved(ax::PointerEvent* e);
	void touchEnded(ax::PointerEvent* e);

	ax::Node* _preview = nullptr;            // +0x3b0: the two buttons
	ax::Sprite* _check = nullptr;
	ax::Sprite* _remove = nullptr;
	Slider* _slider = nullptr;
	ax::Label* _valueLabel = nullptr;
	intptr_t _touchID = -1;                  // +0x268
	ax::Vec2 _touchStart, _touchOffset;      // +0x278 / +0x280
};
