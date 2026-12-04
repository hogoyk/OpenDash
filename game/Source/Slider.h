#pragma once

#include <functional>
#include <string_view>

#include "axmol/2d/MenuItem.h"
#include "GDMenu.h"

namespace ax
{
	class Sprite;
}

class Slider;

// GD's Slider widget (gd-ida-decomp.cpp:53234-54740): getValue = (x + L/2) / L with L = maxOffset (200) * the thumb's scale;
// the callback fires on every drag step and once more on release.
class SliderThumb : public ax::MenuItemImage
{
public:
	static SliderThumb* create(std::function<void(SliderThumb*)> callback, std::string_view normal, std::string_view selected);
	float getValue();
	void setValue(float value);

	float _maxOffset = 200.f;   // +312
	bool _rotated = false;      // +316
	// 2.2091 SliderThumb::getValue (Android 0x6b53c0): a sticky value (+0x198, within +0x19c of it) and a snap step (+0x1a0:
	// the raw value rounded to a multiple of it, clamped 0..1)
	float _stickyValue = -1.f, _stickyRange = 0.f, _snapStep = 0.f;
	float getRawValue();

};

// SliderTouchLogic: a menu holding the thumb; dragging moves the thumb along x, clamped to +-L/2.
class SliderTouchLogic : public GDMenu
{
public:
	static SliderTouchLogic* create(std::function<void(SliderThumb*)> callback, std::string_view normal,
									std::string_view selected, float scale);

	bool onPointerDown(ax::PointerEvent* event) override;
	void onPointerMove(ax::PointerEvent* event) override;
	void onPointerUp(ax::PointerEvent* event) override;

	float _length = 0.f;            // +344: 200 * scale
	SliderThumb* _thumb = nullptr;  // +348
	Slider* _slider = nullptr;      // +352
	bool _activateThumb = false;    // +356: live dragging (thumb callback every move)
	ax::Vec2 _position;             // +360: touch offset from the thumb at touch began
	bool _rotated = false;          // +368

};

class Slider : public ax::Node
{
public:
	// Slider::create(target, selector, scale): sliderBar / slidergroove / sliderthumb / sliderthumbsel
	static Slider* create(std::function<void(SliderThumb*)> callback, float scale = 1.f);
	// Slider::create(target, selector, groove, thumb, thumbSel, scale): the overload with its own groove / thumb frames
	// (the editor's position slider: slidergroove_02 / GJ_moveBtn / GJ_moveSBtn)
	static Slider* create(std::function<void(SliderThumb*)> callback, std::string_view groove, std::string_view thumb,
						  std::string_view thumbSel, float scale);

	SliderThumb* getThumb();
	float getValue();
	void setValue(float value);
	void updateBar();
	void setBarVisibility(bool visible);
	// Slider::setMaxOffset: the thumb travels +-offset/2 (the groove and its bar scaled to match)
	void setMaxOffset(float offset);
	void setRotated(bool rotated);   // 0x84b30
	void setSnapStep(float step) { getThumb()->_snapStep = step; }   // Slider::setSnapStep (Android 0x6b5e3c)

	SliderTouchLogic* _touchLogic = nullptr;   // +316
	ax::Sprite* _sliderBar = nullptr;          // +320
	ax::Sprite* _groove = nullptr;             // +324
	float _width = 0.f;                        // +328: groove width - 4
	float _height = 8.f;                       // +332

private:
	bool init(std::function<void(SliderThumb*)> callback, std::string_view bar, std::string_view groove,
			  std::string_view thumb, std::string_view thumbSel, float scale);

};
