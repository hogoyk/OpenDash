// GD 2.2091's colour popups (see ColorSetupPopups.h). The wheel is libExtensions.dll's CCControlColourPicker (init 0x7600),
// CCControlHuePicker (0x80d0), CCControlSaturationBrightnessPicker (0x9470): shifts (14, 8 / 33, 28), hit ring 50..85, panel flipped, moved -1.75, grey hue 0.
#include "ColorSetupPopups.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "BaseGameLayer.h"
#include "ButtonSprite.h"
#include "CommentCell.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "LevelSettingsLayer.h"
#include "TextAlertPopup.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetIDPopup.h"
#include "SetupTriggerPopup.h"
#include "Slider.h"
#include "GameToolbox/getTextureString.h"
#include "fmt/format.h"

using namespace ax;
using gdobj::GDColorAction;
using gdobj::GDLevelSettings;

namespace
{
	std::string font(const char* name) { return GameToolbox::getTextureString(name); }

	struct Hsv { double h = 0.0, s = 0.0, v = 0.0; };
	struct Rgb { double r = 0.0, g = 0.0, b = 0.0; };

	// CCControlUtils::HSVfromRGB 0xcf50 (delta 0 with r the maximum = hue 0)
	Hsv hsvFromRgb(const Rgb& c)
	{
		Hsv out;
		const double hi = std::max(std::max(c.r, c.g), c.b);
		const double lo = std::min(std::min(c.r, c.g), c.b);
		out.v = hi;
		const double delta = hi - lo;
		if (hi <= 0.0)
		{
			out.h = -1.0;
			out.s = 0.0;
			return out;
		}
		out.s = delta / hi;
		if (c.r >= hi) out.h = delta == 0.0 ? 0.0 : (c.g - c.b) / delta;
		else if (c.g >= hi) out.h = (c.b - c.r) / delta + 2.0;
		else out.h = (c.r - c.g) / delta + 4.0;
		out.h *= 60.0;
		if (out.h < 0.0) out.h += 360.0;
		return out;
	}

	// CCControlUtils::RGBfromHSV 0xd050 (s <= 0: grey v; a NaN hue: black)
	Rgb rgbFromHsv(const Hsv& c)
	{
		Rgb out;
		if (c.s <= 0.0)
		{
			if (std::isnan(c.h)) return out;
			out.r = out.g = out.b = c.v;
			return out;
		}
		double hh = c.h >= 360.0 ? 0.0 : c.h;
		hh /= 60.0;
		const int i = (int)hh;
		const double ff = hh - i;
		const double p = c.v * (1.0 - c.s);
		const double q = c.v * (1.0 - c.s * ff);
		const double t = c.v * (1.0 - c.s * (1.0 - ff));
		switch (i)
		{
		case 0: out = {c.v, t, p}; break;
		case 1: out = {q, c.v, p}; break;
		case 2: out = {p, c.v, t}; break;
		case 3: out = {p, q, c.v}; break;
		case 4: out = {t, p, c.v}; break;
		default: out = {c.v, p, q}; break;
		}
		return out;
	}

	Color32 toColor(const Rgb& c)
	{
		return Color32((uint8_t)(int)(c.r * 255.0), (uint8_t)(int)(c.g * 255.0), (uint8_t)(int)(c.b * 255.0), 255);
	}

	Rgb fromColor(Color32 c) { return {(float)c.r / 255.f, (float)c.g / 255.f, (float)c.b / 255.f}; }

	Color32 actionColor(const GDColorAction& a)
	{
		const unsigned char* rgb = reinterpret_cast<const unsigned char*>(&a.f<char>(0x48));
		return Color32(rgb[0], rgb[1], rgb[2], 255);
	}

	void setActionColor(GDColorAction& a, Color32 c)
	{
		unsigned char* rgb = reinterpret_cast<unsigned char*>(&a.f<char>(0x48));
		rgb[0] = c.r;
		rgb[1] = c.g;
		rgb[2] = c.b;
	}

	// the channel is the level's: GD's ColorAction is the live channel, OpenDash's game layer keeps its own copy
	void syncChannel(GDLevelSettings* settings, int channel)
	{
		auto* editor = dynamic_cast<LevelEditorLayer*>(BaseGameLayer::getInstance());
		if (editor && settings == editor->_gdSettings.get()) editor->syncColorChannel(channel);
	}

	// GameManager +0x3e0: the colour Copy keeps
	Color32 s_copiedColor(255, 255, 255, 255);

	// colorToHex 0x12b670
	std::string colorToHex(Color32 c) { return fmt::format("{:02X}{:02X}{:02X}", c.r, c.g, c.b); }

	int hexDigit(char c)
	{
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return 0;
	}

	// hexToColor 0x12aa40
	Color32 hexToColor(const std::string& s)
	{
		return Color32((uint8_t)(hexDigit(s[0]) * 16 + hexDigit(s[1])), (uint8_t)(hexDigit(s[2]) * 16 + hexDigit(s[3])),
					   (uint8_t)(hexDigit(s[4]) * 16 + hexDigit(s[5])), 255);
	}

	// ------------------------------------------------------------------------ CCControlColourPicker
	class ColourPicker : public Node
	{
	public:
		std::function<void()> onChanged;   // ColorPickerDelegate::colorValueChanged

		static ColourPicker* create()
		{
			auto* r = new ColourPicker();
			if (r->init())
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		bool init() override
		{
			if (!Node::init()) return false;
			setIgnoreAnchorPointForPosition(true);
			_panel = Sprite::createWithSpriteFrameName("menuColourPanelBackground.png");
			addChild(_panel);
			_panel->setPosition(Vec2::zero);
			_panel->setFlippedX(true);
			const Size size = _panel->getContentSize();
			const Vec2 zero = -Vec2(size.width * 0.5f, size.height * 0.5f);
			_panel->setPosition(Vec2(-1.75f, 0.f));
			// 0x78ee: the control's size is the panel's (a layer: scaled around its centre, its position stays the corner)
			setContentSize(size);
			setAnchorPoint(Vec2(0.5f, 0.5f));

			_hueStart = zero + Vec2(14.f, 8.f);
			_hueBack = Sprite::createWithSpriteFrameName("huePickerBackground.png");
			_hueBack->setAnchorPoint(Vec2::zero);
			_hueBack->setPosition(_hueStart);
			addChild(_hueBack);
			_hueThumb = Sprite::createWithSpriteFrameName("colourPicker.png");
			addChild(_hueThumb);
			_hueThumb->setPosition(Vec2(_hueStart.x, _hueStart.y + _hueBack->getContentSize().height * 0.5f));

			_sbStart = zero + Vec2(33.f, 28.f);
			auto sb = [&](const char* frame) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				s->setAnchorPoint(Vec2::zero);
				s->setPosition(_sbStart);
				addChild(s);
				return s;
			};
			_sbBack = sb("colourPickerBackground.png");
			sb("colourPickerOverlay.png");
			sb("colourPickerShadow.png");
			_sbThumb = Sprite::createWithSpriteFrameName("colourPicker.png");
			addChild(_sbThumb);
			_sbThumb->setPosition(_sbStart);
			_boxPos = 35;
			_boxSize = (int)(_sbBack->getContentSize().width * 0.5f);
			updatePickers();
			setContentSize(size);

			auto listener = PointerEventListener::create();
			listener->onPointerHitTest = [this](PointerEvent* e, const Camera*, Vec3*) { return touchTarget(local(e)) != 0; };
			listener->onPointerDown = [this](PointerEvent* e) {
				if (!isVisibleInTree()) return false;
				const Vec2 at = local(e);
				_drag = touchTarget(at);
				if (_drag == 1) moveHue(at);
				else if (_drag == 2) moveSb(at);
				return _drag != 0;
			};
			listener->onPointerMove = [this](PointerEvent* e) {
				if (_drag == 1) moveHue(local(e));
				else if (_drag == 2) moveSb(local(e));
			};
			listener->onPointerUp = [this](PointerEvent*) { _drag = 0; };
			_eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
			return true;
		}

		Color32 color() const { return _color; }

		// setColorValue 0x7970
		void setColorValue(Color32 c)
		{
			_color = Color32(c.r, c.g, c.b, 255);
			_hsv = hsvFromRgb(fromColor(_color));
			updatePickers();
			if (onChanged) onChanged();
		}

	private:
		bool isVisibleInTree() const
		{
			for (const Node* n = this; n; n = n->getParent())
				if (!n->isVisible()) return false;
			return true;
		}

		Vec2 local(PointerEvent* e) { return convertToNodeSpace(GDMenu::pointerToWorld(e)); }

		// checkSliderPosition 0x8590 (no hold) / 0x9b80: 1 = the hue ring, 2 = the colour circle
		int touchTarget(Vec2 at) const
		{
			if (!isVisibleInTree()) return 0;
			const float dist = std::sqrt(std::pow(at.x + 10.f, 2.f) + std::pow(at.y, 2.f));
			if (dist < 85.f && dist > 50.f) return 1;
			const float w = _sbBack->getBoundingBox().size.width, h = _sbBack->getBoundingBox().size.height;
			const float dx = at.x - (_sbStart.x + w * 0.5f), dy = at.y - (_sbStart.y + h * 0.5f);
			if (std::sqrt(dx * dx + dy * dy) <= w * 0.5f) return 2;
			return 0;
		}

		// setHuePercentage 0x8370
		void placeHue(float hue)
		{
			const float percent = hue / 360.f;
			_huePercent = percent;
			const Size box = _hueBack->getBoundingBox().size;
			const float cx = _hueStart.x + box.width * 0.5f, cy = _hueStart.y + box.height * 0.5f;
			const float limit = box.width * 0.5f - 15.f;
			const float angle = (percent * 360.f - 180.f) * 0.0174533f;
			_hueThumb->setPosition(Vec2(cx + limit * std::cos(angle), cy + limit * std::sin(angle)));
		}

		// updateHueAndControlPicker 0x7ad0
		void updatePickers()
		{
			placeHue((float)_hsv.h);
			tintSb();
			const float x = _sbStart.x + _boxPos + _boxSize * (1.f - (float)_hsv.s);
			const float y = _sbStart.y + _boxPos + _boxSize * (float)_hsv.v;
			placeSb(Vec2(x, y));
		}

		void tintSb()   // updateWithHSV 0x97e0
		{
			Hsv full;
			full.h = _hsv.h;
			full.s = 1.0;
			full.v = 1.0;
			_sbBack->setColor(toColor(rgbFromHsv(full)));
		}

		// updateSliderPosition 0x9900
		void placeSb(Vec2 at)
		{
			const Size box = _sbBack->getBoundingBox().size;
			const float cx = _sbStart.x + box.width * 0.5f, cy = _sbStart.y + box.height * 0.5f;
			const float dx = at.x - cx, dy = at.y - cy;
			const float angle = std::atan2(dy, dx);
			const float limit = box.width * 0.5f;
			if (std::sqrt(dx * dx + dy * dy) > limit)
			{
				at.x = cx + limit * std::cos(angle);
				at.y = cy + limit * std::sin(angle);
			}
			_sbThumb->setPosition(at);
			const float loX = _sbStart.x + _boxPos, loY = _sbStart.y + _boxPos;
			if (at.x < loX) at.x = loX;
			else if (at.x > loX + _boxSize - 1.f) at.x = loX + _boxSize - 1.f;
			if (at.y < loY) at.y = loY;
			else if (at.y > loY + _boxSize) at.y = loY + _boxSize;
			_saturation = 1.f - std::fabs((loX - at.x) / (float)_boxSize);
			_brightness = std::fabs((loY - at.y) / (float)_boxSize);
		}

		// updateSliderPosition 0x84f0 + hueSliderValueChanged 0x7b60
		void moveHue(Vec2 at)
		{
			const Size box = _hueBack->getBoundingBox().size;
			const float cx = _hueStart.x + box.width * 0.5f, cy = _hueStart.y + box.height * 0.5f;
			const float hue = std::atan2(at.y - cy, at.x - cx) * 57.2958f + 180.f;
			placeHue(hue);
			_hsv.h = (double)hue;
			_color = toColor(rgbFromHsv(_hsv));
			placeHue((float)_hsv.h);
			tintSb();
			if (onChanged) onChanged();
		}

		// colourSliderValueChanged 0x7c90
		void moveSb(Vec2 at)
		{
			placeSb(at);
			_hsv.s = (double)_saturation;
			_hsv.v = (double)_brightness;
			_color = toColor(rgbFromHsv(_hsv));
			if (onChanged) onChanged();
		}

		Sprite* _panel = nullptr;
		Sprite* _hueBack = nullptr;
		Sprite* _hueThumb = nullptr;
		Sprite* _sbBack = nullptr;
		Sprite* _sbThumb = nullptr;
		Vec2 _hueStart, _sbStart;
		int _boxPos = 35, _boxSize = 55, _drag = 0;
		float _huePercent = 0.f, _saturation = 0.f, _brightness = 0.f;
		Hsv _hsv;
		Color32 _color = Color32(0, 0, 0, 255);
	};

	// ------------------------------------------------------------------------ ConfigureHSVWidget 0x12fbb0
	// ColorSelectPopup's: no text inputs (create's third argument, +0x198, is 0 there)
	class HsvWidget : public Node
	{
	public:
		struct Value
		{
			float h = 0.f, s = 1.f, v = 1.f;
			bool absS = false, absV = false;
		};

		static HsvWidget* create(Value value, bool mixed, bool addInputs = false)
		{
			auto* r = new HsvWidget();
			r->_addInputs = addInputs;
			if (r->initWidget(value, mixed))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		const Value& value() const { return _value; }
		bool mixed() const { return _mixed; }
		void detachInputs()
		{
			for (GDTextInput* i : _inputs)
				if (i)
				{
					i->detach();
					i->onTextChanged = nullptr;
				}
		}

		// FUN_140131600: two whiteSquare60 side by side at the right, both the colour through the HSV
		void setPreview(Color32 color)
		{
			_previewColor = color;
			_hasPreview = true;
			if (!_preview)
			{
				_preview = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
				_preview->setScale(0.7f);
				const float h = _preview->getContentSize().height * _preview->getScale();
				addChild(_preview);
				_preview->setPosition(Vec2(155.f, (h * 1.5f - 80.f) + 4.f));
				_preview2 = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
				_preview2->setScale(0.7f);
				addChild(_preview2);
				_preview2->setPosition(_preview->getPosition() + Vec2(0.f, -h));
			}
			const Color32 c = GameToolbox::transformColor(_previewColor, _value.h, _value.s, _value.v, _value.absS, _value.absV);
			_preview->setColor(c);
			_preview2->setColor(c);
		}

	private:
		bool initWidget(Value value, bool mixed)
		{
			if (!Node::init()) return false;
			setIgnoreAnchorPointForPosition(true);
			_init = true;
			_value = value;
			auto box = ui::Scale9Sprite::create(font("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			box->setOpacity(75);
			box->setContentSize({270.f, 160.f});
			addChild(box, -1);

			auto row = [&](const char* text, float y, Label*& label, Slider*& slider, int tag, float inputX) {
				label = Label::createWithBMFont(font("bigFont.fnt"), text);
				addChild(label);
				label->setScale(0.5f);
				label->setPosition(Vec2(0.f, y));
				if (_addInputs) createTextInputNode(label->getPosition() + Vec2(inputX, 0.f), tag);
				slider = Slider::create([this, tag](SliderThumb* t) { sliderChanged(tag, t->getValue()); });
				slider->setBarVisibility(false);
				addChild(slider);
				slider->setPosition(label->getPosition() + Vec2(0.f, -25.f));
			};
			row("Hue:", 66.f, _hue, _hueSlider, 1, -10.f);
			row("Saturation:", 16.f, _sat, _satSlider, 2, 22.f);
			row("Brightness:", -34.f, _bri, _briSlider, 3, 22.f);

			auto menu = GDMenu::create();
			menu->setPosition(Vec2::zero);
			addChild(menu);
			createToggleButton(" ", [this](MenuItemToggler*) {   // onToggleSConst 0x130ce0
				_value.absS = !_value.absS;
				_satSlider->setValue(0.5f);
				_value.s = _value.absS ? 0.f : 1.f;
				updateLabels();
			}, _value.absS, menu, _sat->getPosition() + Vec2(-95.f, 0.f), this, 0.6f, 0.4f, 150.f, Vec2(0.f, 1.f), "bigFont.fnt", true);
			createToggleButton(" ", [this](MenuItemToggler*) {   // onToggleVConst 0x130d60
				_value.absV = !_value.absV;
				_briSlider->setValue(0.5f);
				_value.v = _value.absV ? 0.f : 1.f;
				updateLabels();
			}, _value.absV, menu, _bri->getPosition() + Vec2(-95.f, 0.f), this, 0.6f, 0.4f, 150.f, Vec2(0.f, 1.f), "bigFont.fnt", true);

			if (mixed)
			{
				onReset();
				if (!_addInputs)
				{
					_hue->setString("Hue: Mixed");
					_sat->setString("Saturation: Mixed");
					_bri->setString("Brightness: Mixed");
				}
				_mixed = true;
			}
			else updateLabels();

			auto reset = Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png");
			auto item = MenuItemSpriteExtra::create(reset, [this](Node*) { onReset(); });
			menu->addChild(item);
			item->setPosition(Vec2(119.f, 64.f));
			updateSliders();
			_init = false;
			return true;
		}

		// 0x1304a0
		void createTextInputNode(Vec2 at, int tag)
		{
			auto box = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({60.f, 30.f});
			addChild(box, -1);
			box->setPosition(at + Vec2(50.f, 0.f));
			box->setScale(0.6f);
			auto* input = GDTextInput::create(30.000002f, 24.f, "Num", "bigFont.fnt");
			addChild(input, 0x14);
			input->setPosition(box->getPosition());
			input->setMaxLabelScale(0.36f);
			input->setMaxLabelWidth(60.f);
			input->setCharLimit(5);
			input->setAllowedChars("0123456789.-");
			input->setTag(tag);
			input->onTextChanged = [this, tag](GDTextInput* t) { textChanged(tag, t); };
			_inputs[tag] = input;
		}

		// 0x1307e0
		void textChanged(int tag, GDTextInput* t)
		{
			if (_updating) return;
			const std::string s = t->getString();
			if (tag == 1) _value.h = (float)std::clamp(std::atoi(s.c_str()), -360, 360);
			else
			{
				char b[32];
				std::snprintf(b, sizeof b, "%.2f", std::atof(s.c_str()));
				(tag == 2 ? _value.s : _value.v) = (float)std::atof(b);
			}
			updateSliders();
		}

		// updateSliders 0x130ae0
		void updateSliders()
		{
			_hueSlider->setValue(std::clamp((_value.h + 180.f) / 360.f, 0.f, 1.f));
			float s = _value.s;
			if (_value.absS) s += 1.f;
			_satSlider->setValue(std::clamp(s * 0.5f, 0.f, 1.f));
			float v = _value.v;
			if (_value.absV) v += 1.f;
			_briSlider->setValue(std::clamp(v * 0.5f, 0.f, 1.f));
		}

		// sliderChanged 0x130bc0
		void sliderChanged(int tag, float value)
		{
			if (_init) return;
			auto twoDecimals = [](float v) {
				char text[32];
				std::snprintf(text, sizeof(text), "%0.2f", (double)v);
				return (float)std::atof(text);
			};
			if (tag == 1) _value.h = (float)(int)(value * 360.f - 180.f);
			else if (tag == 2)
			{
				float v = twoDecimals(value);
				v += v;
				if (_value.absS) v -= 1.f;
				_value.s = v;
			}
			else
			{
				float v = twoDecimals(value);
				v += v;
				if (_value.absV) v -= 1.f;
				_value.v = v;
			}
			updateLabels();
		}

		// onResetHSV 0x130de0 (ccHSVValue default: 0, 1, 1, false, false)
		void onReset()
		{
			_value = Value();
			_hueSlider->setValue(0.5f);
			_satSlider->setValue(0.5f);
			_briSlider->setValue(0.5f);
			updateLabels();
		}

		// updateLabels 0x130e70 (no inputs)
		void updateLabels()
		{
			if (_addInputs)
			{
				_updating = true;
				char b[32];
				std::snprintf(b, sizeof b, "%.0f", (double)_value.h);
				_inputs[1]->setString(b);
				std::snprintf(b, sizeof b, "%.2f", (double)_value.s);
				_inputs[2]->setString(b);
				std::snprintf(b, sizeof b, "%.2f", (double)_value.v);
				_inputs[3]->setString(b);
				_updating = false;
				_mixed = false;
				return;
			}
			std::string text = "Hue: ";
			if (_value.h > 0.f) text += "+";
			text += std::to_string((int)_value.h);
			_hue->setString(text);
			auto part = [](const char* name, float v, bool absolute) {
				std::string t = name;
				if (!absolute) t += "x";
				else if (v > 0.f) t += "+";
				return t + fmt::format("{:.2f}", v);
			};
			_sat->setString(part("Saturation: ", _value.s, _value.absS));
			_bri->setString(part("Brightness: ", _value.v, _value.absV));
			_mixed = false;
		}

		bool _addInputs = false;            // +0x198
		bool _updating = false;             // +0x199
		GDTextInput* _inputs[4] = {nullptr, nullptr, nullptr, nullptr};
		bool _hasPreview = false;           // +0x1c0
		Color32 _previewColor = Color32(255, 255, 255, 255);   // +0x1a8
		Sprite* _preview = nullptr;         // +0x1b8
		Sprite* _preview2 = nullptr;        // +0x1b0
		Label* _hue = nullptr;
		Label* _sat = nullptr;
		Label* _bri = nullptr;
		Slider* _hueSlider = nullptr;
		Slider* _satSlider = nullptr;
		Slider* _briSlider = nullptr;
		Value _value;
		bool _mixed = false, _init = false;
	};

	// ------------------------------------------------------------------------ GJSpecialColorSelect 0x3be470
	class SpecialColorSelect : public PopupLayer
	{
	public:
		static SpecialColorSelect* create(int current, std::function<void(int)> closed, int mode)
		{
			auto* r = new SpecialColorSelect();
			if (r->initLayer(current, std::move(closed), mode))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void onKeyBack() override { onClose(); }

	private:
		bool initLayer(int current, std::function<void(int)> closed, int mode)
		{
			if (!PopupLayer::init()) return false;
			_shade = 200;
			_noElasticity = true;
			_closed = std::move(closed);
			_selected = current;
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 centre(win.width * 0.5f, win.height * 0.5f);
			auto square = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({360.f, 250.f});
			_mainLayer->addChild(square, -1);
			square->setPosition(centre);
			auto title = Label::createWithBMFont(font("goldFont.fnt"), "Special Color Select");
			title->setPosition(centre + Vec2(0.f, 125.f - 25.f));
			_mainLayer->addChild(title);

			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			_mainLayer->setPosition(Vec2(0.f, -15.f));
			menu->setPosition(centre + Vec2(0.f, -125.f + 25.f));
			auto okSprite = ButtonSprite::create("OK", 0, 0, 1.f, false, font("goldFont.fnt"), font("GJ_button_01.png"), 0.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			menu->addChild(ok);

			auto help = InfoAlertButton::create("Help", "Select a special color channel as the target color ID.", 1.f);
			menu->addChild(help);
			help->setPosition(menu->convertToNodeSpace(_mainLayer->convertToWorldSpace(centre + Vec2(180.f - 18.f, 125.f - 18.f))));

			std::vector<int> ids;
			int columns = 4;
			if (mode == 1) ids = {1000, 1001, 1009, 1002, 1004, 1003, 1013, 1014};
			else if (mode == 2)
			{
				columns = 3;
				ids = {1004, 1012, 1003, 1005, 1006};
			}
			else ids = {1000, 1001, 1009, 1002, 1004, 1003, 1013, 1014, 1005, 1006};
			const Vec2 origin = menu->convertToNodeSpace(centre + Vec2(0.f, 35.f));
			const float half = (float)(columns - 1) * 0.5f * 70.f;
			for (int i = 0; i < (int)ids.size(); i++)
			{
				const int id = ids[i];
				const std::string text = id == 1002 ? "Line" : specialColorName(id);
				auto sprite = ButtonSprite::create(text, 40, 0, 0.4f, true, font("bigFont.fnt"), font("GJ_button_04.png"), 30.f);
				auto item = MenuItemSpriteExtra::create(sprite, [this, id, sprite](Node*) { onSelect(id, sprite); });
				item->setTag(id);
				sprite->setTag(id);
				menu->addChild(item);
				_sprites.push_back(sprite);
				item->setPosition(origin + Vec2((float)(i % columns) * 70.f - half, (float)(i / columns) * -50.f));
			}
			return true;
		}

		// onSelectColor 0x3bf6a0
		void onSelect(int id, ButtonSprite* sprite)
		{
			_selected = id;
			for (ButtonSprite* s : _sprites)
				s->updateBGImage(font(s->getTag() == 0x3f0 ? "GJ_button_05.png" : "GJ_button_04.png"));
			if (sprite) sprite->updateBGImage(font("GJ_button_02.png"));
		}

		void onClose()   // 0x3bf780
		{
			auto closed = _closed;
			const int id = _selected;
			close();
			if (closed) closed(id);
		}

		std::function<void(int)> _closed;
		std::vector<ButtonSprite*> _sprites;
		int _selected = 0;
	};

	// ------------------------------------------------------------------------ ColorSelectPopup 0x126b40
	class ColorSelectPopup : public SetupTriggerPopup
	{
	public:
		static ColorSelectPopup* create(GDLevelSettings* settings, int channel, std::function<void()> closed)
		{
			auto* r = new ColorSelectPopup();
			if (r->initLayer(settings, channel, std::move(closed)))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}
		// create(m_gameObject, m_gameObjects, 0): the Color trigger and the legacy colour triggers
		static ColorSelectPopup* create(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			auto* r = new ColorSelectPopup();
			if (r->initLayer(nullptr, 0, {}, obj, objs))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void onClose() override { closeColorSelect(); }

	private:
		bool initLayer(GDLevelSettings* settings, int channel, std::function<void()> closed, EdObj* obj = nullptr, const std::vector<EdObj*>& objs = {})
		{
			_object = settings == nullptr;
			if (_object ? !initTrigger(obj, objs, 450.f, 300.f, 1, 0.f) : !initPopup(450.f, 300.f, 1)) return false;
			_settings = settings;
			_channel = channel;
			if (!_object) _action = &settings->colorAction(channel);
			_closed = std::move(closed);
			_disableColor = true;
			_disableTextDelegate = true;
			if (_object) objectStartValues();
			else determineStartValues();
			_shade = 200;
			const Size win = Director::getInstance()->getVisibleSize();
			const float W = win.width, H = win.height;
			const Vec2 centre(W * 0.5f, H * 0.5f);

			_picker = ColourPicker::create();
			_picker->onChanged = [this] { colorValueChanged(); };
			_mainLayer->addChild(_picker, 10);
			_picker->setPosition(centre + Vec2(0.f, _object ? 36.f : 20.f));
			_colorItems.push_back(_picker);

			auto title = Label::createWithBMFont(font("goldFont.fnt"), "Select Color");
			title->setScale(0.9f);
			_mainLayer->addChild(title);
			title->setPosition(centre + Vec2(0.f, 135.f));

			auto okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { closeColorSelect(); });
			_buttonMenu->addChild(ok);

			if (_object && !_noChannel)   // the Fade Time row
			{
				const Vec2 at(centre.x + (_colorId ? -10.f : 0.f), centre.y - 68.f);
				auto* l = Label::createWithBMFont(font("goldFont.fnt"), "Fade Time: ");
				l->setScale(0.7f);
				l->setPosition(at);
				l->setAnchorPoint(Vec2(1.f, 0.5f));
				_mainLayer->addChild(l);
				auto* box = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setOpacity(100);
				box->setContentSize({70.f, 30.f});
				_mainLayer->addChild(box, -1);
				box->setPosition(at + Vec2(45.f, 0.f));
				_durationInput = makeInput(50.f, 40.f, 0.6f, 200.f, 5, "0123456789.", 0.5f, 5);
				_durationInput->setPosition(box->getPosition());
				_durationSlider = Slider::create([this](SliderThumb* t) {   // sliderChanged, tag 1
					_duration = t->getValue() * 10.f;
					updateDuration();
					updateDurLabel(true);
				}, 0.8f);
				_durationSlider->setBarVisibility(false);
				_mainLayer->addChild(_durationSlider);
				_durationSlider->setPosition(at + Vec2(0.f, -28.f));
				_durationSlider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
				updateDurLabel(false);
			}
			_picker->setColorValue(_rgb);

			if (_opacityOn && !_noChannel)
			{
				_opacityLabel = Label::createWithBMFont(font("goldFont.fnt"), " ");
				_mainLayer->addChild(_opacityLabel);
				_opacityLabel->setScale(0.65f);
				_opacityLabel->setPosition(centre + Vec2(150.f, -15.f));
				_opacitySlider = Slider::create([this](SliderThumb* t) { sliderChanged(t->getValue()); }, 0.55f);
				_opacitySlider->setBarVisibility(false);
				_mainLayer->addChild(_opacitySlider);
				_opacitySlider->setPosition(_opacityLabel->getPosition() + Vec2(0.f, -20.f));
				updateOpacityLabel();
				_opacitySlider->setValue(_opacity);
			}

			auto smallButton = [&](const char* text, std::function<void()> fn) {
				auto s = ButtonSprite::create(text, 40, 0, 0.6f, true, font("goldFont.fnt"), font("GJ_button_04.png"), 30.f);
				auto item = MenuItemSpriteExtra::create(s, [fn](Node*) { fn(); });
				_buttonMenu->addChild(item);
				_colorItems.push_back(item);
				return item;
			};
			auto copy = smallButton("Copy", [this] { s_copiedColor = _picker->color(); });
			auto paste = smallButton("Paste", [this] { _picker->setColorValue(s_copiedColor); });
			auto defaults = smallButton("Default", [this] { onDefault(); });
			copy->setPosition(_buttonMenu->convertToNodeSpace(centre + Vec2(190.f, 130.f)));
			paste->setPosition(copy->getPosition() + Vec2(0.f, -40.f));
			defaults->setPosition(paste->getPosition() + Vec2(0.f, -40.f));

			const Vec2 column = centre + Vec2(-205.f, -90.f);
			if (!_noChannel)
			{
				auto toggle = [&](const char* text, std::function<void()> fn, bool on, Vec2 pos) {
					return createToggleButton(text, [fn](MenuItemToggler*) { fn(); }, on, _buttonMenu, pos, _mainLayer, 0.7f, 0.35f,
											  110.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
				};
				_player1 = toggle("Player\nColor 1", [this] { onPlayerColor(1); }, _player == 1, column + Vec2(0.f, -40.f));
				_player2 = toggle("Player\nColor 2", [this] { onPlayerColor(2); }, _player == 2, centre + Vec2(-108.f, -130.f));
				Vec2 at = column + Vec2(0.f, -9.f);
				if (_opacityOn)
				{
					if (_tintGroundShown)
						toggle("Tint\nGround", [this] {   // onTintGround 0x129910
							_tintGround = !_tintGround;
							setObjects<uint8_t>(0x5dc, _tintGround);
						}, _tintGround, centre + Vec2(64.f + 90.f, -130.f + 40.f));
					toggle("Blending", [this] { onToggleTintMode(); }, _blending == 1, at);
					at += Vec2(0.f, 30.f);
				}
				toggle("Copy Color", [this] { onToggleHSVMode(); }, _copyId != 0, at);
				if (_object)
				{
					at += Vec2(0.f, 30.f);
					const Vec2 touch = centre + Vec2(64.f, -130.f);
					createMultiTriggerItems(touch, touch + Vec2(90.f, 0.f), at);
				}

				// the Copy Opacity check: CCMenuItemToggler::create(on, off), toggled while it is off
				const Vec2 opacityAt = centre + Vec2(110.f, 18.f);
				auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
				auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
				on->setScale(0.7f);
				off->setScale(0.7f);
				auto copyOpacity = MenuItemToggler::create(on, off, [this](MenuItemToggler*) {   // onCopyOpacity 0x129ba0
					_copyOpacity = !_copyOpacity;
					if (_action)
					{
						_action->f<bool>(0x7d) = _copyOpacity;
						syncChannel(_settings, _channel);
					}
					else setObjects<uint8_t>(0x670, _copyOpacity);
				});
				copyOpacity->toggle(!_copyOpacity);
				_buttonMenu->addChild(copyOpacity);
				copyOpacity->setPosition(_buttonMenu->convertToNodeSpace(opacityAt));
				copyOpacity->setSizeMult(1.5f);
				_copyItems.push_back(copyOpacity);
				auto opacityLabel = Label::createWithBMFont(font("bigFont.fnt"), "Copy Opacity");
				addChild(opacityLabel);
				opacityLabel->setAnchorPoint(Vec2(0.f, 0.5f));
				opacityLabel->setPosition(opacityAt + Vec2(on->getContentSize().width * 0.5f * 0.7f + 8.f, 0.f));
				opacityLabel->setScale(std::min(110.f / opacityLabel->getContentSize().width, 0.35f));
				_copyItems.push_back(opacityLabel);

				Label* legacyLabel = nullptr;
				auto legacy = createToggleButton("Legacy\nHSV", [this](MenuItemToggler*) {   // onHSVLegacyMode 0x129a60
					_legacy = !_legacy;
					setObjects<uint8_t>(0x674, _legacy);
				}, !_legacy, _buttonMenu,
												 opacityAt + Vec2(0.f, 100.f), _mainLayer, 0.7f, 0.3f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt",
												 false, &legacyLabel);
				_copyItems.push_back(legacy);
				if (legacyLabel) _copyItems.push_back(legacyLabel);
			}

			_preview = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_mainLayer->addChild(_preview, 5);
			_preview->setPosition(centre + Vec2(-200.f, 125.f));
			_previous = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_previous->setScaleY(0.5f);
			_mainLayer->addChild(_previous, 5);
			const float side = _preview->getContentSize().height;
			_previous->setPosition(_preview->getPosition() + Vec2(0.f, -side * 0.5f - (double)(side * 0.5f) * 0.5));
			_preview->setColor(_rgb);
			_previous->setColor(_startRgb);
			_colorItems.push_back(_preview);
			_colorItems.push_back(_previous);

			if (_colorId)   // the Color ID input (tag 3), the special colours (tag 6)
			{
				const Vec2 at = centre + Vec2(150.f, -90.f);
				auto* l = Label::createWithBMFont(font("goldFont.fnt"), "Color ID");
				l->setScale(0.7f);
				_mainLayer->addChild(l);
				l->setPosition(at + Vec2(0.f, 30.f));
				auto* box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setColor(Color32(0, 0, 0, 255));
				box->setOpacity(100);
				box->setContentSize({50.f, 30.f});
				_mainLayer->addChild(box, -1);
				box->setPosition(at);
				_channelInput = makeInput(50.f, 40.f, 0.6f, 200.f, 4, "0123456789", 0.5f, 3);
				_channelInput->setPosition(at);
				const Vec2 pad = _buttonMenu->convertToNodeSpace(at);
				auto* plus = Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png");
				auto* plusItem = MenuItemSpriteExtra::create(plus, [this](Node*) {   // onSelectSpecialColor 0x12c470, tag 6
					SpecialColorSelect::create(_copyId, [this](int id) { channelSelected(id); }, 1)->show();
				});
				_buttonMenu->addChild(plusItem);
				plusItem->setPosition(pad + Vec2(54.f, 28.5f));
				auto arrow = [&](const char* frame, int tag, float dx) {
					auto* s = Sprite::createWithSpriteFrameName(frame);
					s->setScale(1.1f);
					auto* item = MenuItemSpriteExtra::create(s, [this, tag](Node*) {   // onUpdateCustomColor 0x12bbe0
						if (_channelId > 999) _channelId = 0;
						_channelId = std::clamp(_channelId + (tag == 1 ? 1 : -1), 0, 999);
						updateCustomColorIdx();
						updateEditorLabel();
						updateTextInputLabel();
					});
					fitItemToScaledSprite(item);
					_buttonMenu->addChild(item);
					item->setPosition(pad + Vec2(dx, 0.f));
					item->setSizeMult(2.f);
				};
				arrow("edit_leftBtn_001.png", 2, -50.f);
				arrow("edit_rightBtn_001.png", 1, 50.f);
				updateTextInputLabel();
			}

			HsvWidget::Value hsv;
			if (_action)
			{
				hsv.h = _action->f<float>(0x68);
				hsv.s = _action->f<float>(0x6c);
				hsv.v = _action->f<float>(0x70);
				hsv.absS = _action->f<bool>(0x74);
				hsv.absV = _action->f<bool>(0x75);
			}
			else hsv = _startHsv;
			_hsv = HsvWidget::create(hsv, hsv.h == -0.001f);
			addChild(_hsv);
			_hsv->setPosition(centre + Vec2(-75.f, 45.f));
			_hsv->setScale(0.85f);
			_copyItems.push_back(_hsv);

			const Vec2 idAt = centre + Vec2(150.f, 90.f);
			auto idTitle = Label::createWithBMFont(font("goldFont.fnt"), "Channel ID");
			addChild(idTitle);
			idTitle->setScale(0.7f);
			idTitle->setPosition(idAt);
			_copyItems.push_back(idTitle);
			const Vec2 boxAt = idAt + Vec2(0.f, -30.f);
			auto idBox = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			idBox->setOpacity(100);
			idBox->setColor(Color32(0, 0, 0, 255));
			idBox->setOpacity(100);
			idBox->setContentSize({50.f, 30.f});
			_mainLayer->addChild(idBox, -1);
			idBox->setPosition(boxAt);
			_copyItems.push_back(idBox);
			_copyInput = makeInput(50.f, 40.f, 0.6f, 200.f, 6, "0123456789", 0.5f, 4);
			_copyInput->setPosition(boxAt);
			_copyItems.push_back(_copyInput);

			auto arrow = [&](const char* frame, int tag, float dx) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.1f);
				auto item = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onUpdateCopyColor(tag); });
				fitItemToScaledSprite(item);
				_buttonMenu->addChild(item);
				item->setTag(tag);
				item->setPosition(_buttonMenu->convertToNodeSpace(boxAt) + Vec2(dx, 0.f));
				item->setSizeMult(2.f);
				_copyItems.push_back(item);
			};
			arrow("edit_leftBtn_001.png", 1, -50.f);
			arrow("edit_rightBtn_001.png", 2, 50.f);
			auto plus = Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png");
			auto plusItem = MenuItemSpriteExtra::create(plus, [this](Node*) {   // onSelectSpecialColor 0x12c470
				SpecialColorSelect::create(_copyId, [this](int id) { colorSelectClosed(id); }, 1)->show();
			});
			_buttonMenu->addChild(plusItem);
			plusItem->setTag(7);
			plusItem->setPosition(_buttonMenu->convertToNodeSpace(idAt) + Vec2(50.f, 25.f));
			_copyItems.push_back(plusItem);

			auto help = InfoAlertButton::create("Help",
				"Change the attributes of a <cg>color channel</c>. Each color channel is separated by a <cy>Color ID</c>, which goes up to "
				"999.\nThis color channel can then be set in specific objects.\n<cl>Copy Color</c> inherits color from another channel.",
				1.f);
			_buttonMenu->addChild(help);
			help->setPosition(_buttonMenu->convertToNodeSpace(centre + Vec2(-100.f, _height * 0.5f - 18.f)));

			// the R, G, B and HEX fields
			const Vec2 fields = centre + Vec2(-154.f, 30.f);
			for (int i = 0; i < 4; i++)
			{
				Vec2 at = fields + Vec2(((float)i - 1.f) * 42.f, 22.f);
				if (i == 3) at = fields + Vec2(0.f, -22.f);
				const char* text = i == 3 ? "HEX:" : i == 2 ? "B:" : i == 0 ? "R:" : "G:";
				auto label = Label::createWithBMFont(font("goldFont.fnt"), text);
				label->setScale(0.5f);
				_mainLayer->addChild(label);
				label->setPosition(at + Vec2(0.f, 20.f));
				_colorItems.push_back(label);
				auto box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setColor(Color32(0, 0, 0, 255));
				box->setOpacity(100);
				box->setContentSize({i == 3 ? 100.f : 50.f, 30.f});
				box->setScale(0.6f);
				_mainLayer->addChild(box, -1);
				box->setPosition(at);
				_colorItems.push_back(box);
				auto input = makeInput(i < 3 ? 40.f : 80.f, 20.f, 0.4f, 50.f, i < 3 ? 4 : 7,
									   i < 3 ? "0123456789" : "0123456789ABCDEFabcdef", 0.4f, 8 + i);
				input->setPosition(at);
				_colorItems.push_back(input);
				_fields[i] = input;
			}
			updateColorLabels();
			updateHSVMode();
			updateCopyColorTextInputLabel();
			_disableTextDelegate = false;
			_disableColor = false;
			return true;
		}

		GDTextInput* makeInput(float w, float h, float maxScale, float maxWidth, int limit, const char* chars, float placeholderScale, int tag)
		{
			auto input = GDTextInput::create(w, h, "Num", "bigFont.fnt");
			_mainLayer->addChild(input, 20);
			input->setMaxLabelScale(maxScale);
			input->setMaxLabelWidth(maxWidth);
			input->setCharLimit(limit);
			input->setAllowedChars(chars);
			input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
			input->setLabelPlaceholderScale(placeholderScale);
			input->onTextChanged = [this, tag, input](GDTextInput*) { textChanged(tag, input); };
			return input;
		}

		// determineStartValues 0x1275f0, ColorAction path
		void determineStartValues()
		{
			_player = _action->f<int>(0x58);
			_blending = _action->f<bool>(0x54) ? 1 : 0;
			_opacity = _action->f<float>(0x60);
			_noChannel = _action->f<int>(0x5c) == 0;
			_rgb = actionColor(*_action);
			_startRgb = _rgb;
			_copyId = _action->f<int>(0x78);
			_copyOpacity = _action->f<bool>(0x7d);
			_copyMode = _copyId != 0;
			_opacityOn = true;   // always, at the function's end
		}

		// determineStartValues 0x129380, the objects
		void objectStartValues()
		{
			SetupTriggerPopup::determineStartValues();
			const auto list = targets();
			_tintGroundShown = true;
			_tintGround = true;
			_legacy = true;
			_copyOpacity = true;
			_blending = 1;
			_opacity = 1.f;
			_rgb = Color32(255, 255, 255, 255);   // DAT_140702f44
			int player = -1;
			bool playerMixed = false, colorMixed = false, hsvMixed = false, first = true;
			_channelId = -1;
			_copyId = -1;
			float duration = -1.f, opacity = -1.f;
			_startHsv = HsvWidget::Value();
			for (EdObj* o : list)
			{
				const gdobj::GDObj& g = *o->gd;
				if (!g.f<uint8_t>(0x670)) _copyOpacity = false;
				if (!g.f<uint8_t>(0x674)) _legacy = false;
				const bool p1 = g.f<uint8_t>(0x5dd) != 0, p2 = g.f<uint8_t>(0x5de) != 0;
				if (!playerMixed)
				{
					if (player == -1) player = p1 ? 1 : p2 ? 2 : 0;
					else if ((p1 && player != 1) || (p2 && player != 2) || (!p1 && !p2 && player != 0))
					{
						playerMixed = true;
						player = 0;
					}
				}
				if (g.id() == 0x1d)
				{
					if (_tintGround) _tintGround = g.f<uint8_t>(0x5dc) != 0;
				}
				else _tintGroundShown = false;
				if (_blending == 1) _blending = g.f<uint8_t>(0x5df);
				if (!_colorId) _colorId = g.id() == 899;
				const float d = g.f<float>(0x5bc), a = g.f<float>(0x5c0);
				duration = (duration != -1.f && duration != d) ? -2.f : d;
				opacity = (opacity != -1.f && opacity != a) ? -2.f : a;
				const Color32 c(g.f<uint8_t>(0x5b9), g.f<uint8_t>(0x5ba), g.f<uint8_t>(0x5bb), 255);
				if (!colorMixed)
				{
					if (first) _rgb = c;
					else if (_rgb.r != c.r || _rgb.g != c.g || _rgb.b != c.b)
					{
						_rgb = Color32(255, 255, 255, 255);
						colorMixed = true;
					}
				}
				HsvWidget::Value h;
				h.h = g.f<float>(0x65c);
				h.s = g.f<float>(0x660);
				h.v = g.f<float>(0x664);
				h.absS = g.f<uint8_t>(0x668) != 0;
				h.absV = g.f<uint8_t>(0x669) != 0;
				if (!hsvMixed)
				{
					if (first) _startHsv = h;
					else if (_startHsv.h != h.h || _startHsv.s != h.s || _startHsv.v != h.v || _startHsv.absS != h.absS || _startHsv.absV != h.absV)
					{
						hsvMixed = true;
						_startHsv = HsvWidget::Value();
						_startHsv.h = -0.001f;
						_startHsv.s = 0.f;
						_startHsv.v = 0.f;
						_startHsv.absS = false;
						_startHsv.absV = false;
					}
				}
				if (_channelId == -1) _channelId = g.f<int>(0x408);
				else if (_channelId != g.f<int>(0x408)) _channelId = 0;
				if (_copyId == -1) _copyId = g.f<int>(0x66c);
				else if (_copyId != g.f<int>(0x66c)) _copyId = 0;
				first = false;
			}
			_player = player;
			if (0.f <= duration) _duration = duration;
			if (0.f <= opacity) _opacity = opacity;
			_startRgb = _rgb;
			_copyMode = _copyId != 0;
			_opacityOn = true;
		}

		template <class T>
		void setObjects(int off, T v)
		{
			for (EdObj* o : targets()) o->gd->template f<T>(off) = v;
		}

		// updateDurLabel 0x12a350
		void updateDurLabel(bool decimals)
		{
			if (!_durationInput) return;
			char b[64];
			if (_duration == -99999.f) std::snprintf(b, sizeof b, "Mixed");
			else if (!decimals && _duration - (float)(int)_duration == 0.f) std::snprintf(b, sizeof b, "%i", (int)_duration);
			else std::snprintf(b, sizeof b, "%.02f", (double)_duration);
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_durationInput->setString(b);
			_disableTextDelegate = old;
		}
		void updateDuration() { setObjects<float>(0x5bc, _duration); }   // 0x12a210
		void updateOpacity() { setObjects<float>(0x5c0, _opacity); }     // 0x12a2a0

		// updateCustomColorIdx 0x12c250
		void updateCustomColorIdx()
		{
			if (_channelId < 1) _channelId = 1;
			setObjects<int>(0x408, _channelId);
		}
		// updateTextInputLabel 0x12c2f0
		void updateTextInputLabel()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_channelInput->setString(_channelId < 1000 ? std::to_string(_channelId) : std::string("0"));
			if (_channelId > 999) _channelInput->getTextLabel()->setString(specialColorName(_channelId));
			_disableTextDelegate = old;
		}
		// colorSelectClosed 0x12c670, tag 6
		void channelSelected(int id)
		{
			if (id <= 999) return;
			_channelId = id;
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_channelInput->setString("0");
			_channelInput->getTextLabel()->setString(specialColorName(id));
			_disableTextDelegate = old;
			updateCustomColorIdx();
			updateEditorLabel();
		}

		// onToggleTintMode 0x1299a0
		void onToggleTintMode()
		{
			_blending = _blending != 1 ? 1 : 0;
			if (_action)
			{
				_action->f<bool>(0x54) = _blending != 0;
				syncChannel(_settings, _channel);
			}
			else setObjects<uint8_t>(0x5df, _blending != 0);
		}

		// onDefault 0x129e50: only a trigger's popup does anything
		void onDefault()
		{
			if (!_object) return;
			auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			if (!ed) return;
			if (_gameObject)
			{
				GDColorAction& a = ed->_gdSettings->colorAction(_gameObject->gd->f<int>(0x408));
				_picker->setColorValue(actionColor(a));
				if (_blending != (a.f<bool>(0x54) ? 1 : 0)) onToggleTintMode();   // (the toggler keeps showing the old state)
				_opacity = a.f<float>(0x60);
				updateOpacity();
				updateOpacityLabel();
				if (_opacitySlider) _opacitySlider->setValue(_opacity);
				return;
			}
			if (_gameObjects.empty()) return;
			for (EdObj* o : _gameObjects)
			{
				GDColorAction& a = ed->_gdSettings->colorAction(o->gd->f<int>(0x408));
				const Color32 c = actionColor(a);
				o->gd->f<uint8_t>(0x5b9) = c.r;
				o->gd->f<uint8_t>(0x5ba) = c.g;
				o->gd->f<uint8_t>(0x5bb) = c.b;
				o->gd->f<uint8_t>(0x5df) = a.f<bool>(0x54);
				o->gd->f<float>(0x5c0) = a.f<float>(0x60);
				_opacity = a.f<float>(0x60);
			}
			addChild(TextAlertPopup::create("Defaults Loaded", 0.5f, 0.6f, 150), 100);
		}

		// colorValueChanged 0x12a730
		void colorValueChanged()
		{
			if (!_preview) return;
			_rgb = _picker->color();
			_preview->setColor(_rgb);
			_previous->setColor(_startRgb);
			if (_disableColor) return;
			if (_action)
			{
				setActionColor(*_action, _rgb);
				syncChannel(_settings, _channel);
			}
			else
			{
				setObjects<uint8_t>(0x5b9, _rgb.r);
				setObjects<uint8_t>(0x5ba, _rgb.g);
				setObjects<uint8_t>(0x5bb, _rgb.b);
			}
			updateColorLabels();
		}

		// updateColorLabels 0x12a860
		void updateColorLabels()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_fields[0]->setString(std::to_string(_rgb.r));
			_fields[1]->setString(std::to_string(_rgb.g));
			_fields[2]->setString(std::to_string(_rgb.b));
			_fields[3]->setString(colorToHex(_rgb));
			_disableTextDelegate = old;
		}

		// sliderChanged 0x12a120, tag 2
		void sliderChanged(float value)
		{
			char text[32];
			std::snprintf(text, sizeof(text), "%.02f", (double)value);
			float v = (float)std::atof(text);
			if (v <= 0.02f) v = 0.f;   // DAT_140834db0
			else if (v >= 0.98f) v = 1.f;   // DAT_140835068
			_opacity = v;
			if (_action)
			{
				_action->f<float>(0x60) = v;
				syncChannel(_settings, _channel);
			}
			else updateOpacity();
			updateOpacityLabel();
		}

		void updateOpacityLabel()
		{
			if (_opacityLabel) _opacityLabel->setString(fmt::format("Opacity: {:.2f}", _opacity));
		}

		// onPlayerColor1 0x129bf0 / onPlayerColor2 0x129c90
		void onPlayerColor(int which)
		{
			(which == 1 ? _player2 : _player1)->toggle(false);
			_player = _player != which ? which : 0;
			if (_action)
			{
				_action->f<int>(0x58) = _player;
				syncChannel(_settings, _channel);
			}
			else
			{
				setObjects<uint8_t>(0x5dd, _player == 1);
				setObjects<uint8_t>(0x5de, _player == 2);
			}
		}

		// onToggleHSVMode 0x12c4e0
		void onToggleHSVMode()
		{
			_copyId = 0;
			_copyMode = !_copyMode;
			updateCopyColorTextInputLabel();
			updateCopyColor();
			updateHSVMode();
		}

		// updateHSVMode 0x12c520 (+0x398: the inputs stop taking touches with their controls hidden)
		void updateHSVMode()
		{
			for (Node* n : _colorItems) n->setVisible(!_copyMode);
			for (Node* n : _copyItems) n->setVisible(_copyMode);
		}

		// onUpdateCopyColor 0x12c400
		void onUpdateCopyColor(int tag)
		{
			if (_copyId > 999) _copyId = 0;
			_copyId = std::clamp(_copyId + (tag == 1 ? -1 : 1), 0, 999);
			updateCopyColor();
			updateCopyColorTextInputLabel();
		}

		// colorSelectClosed 0x12c670, tag 7
		void colorSelectClosed(int id)
		{
			if (id <= 999) return;
			_copyId = id;
			updateCopyColorTextInputLabel();
			updateCopyColor();
		}

		// updateCopyColor 0x12c810
		void updateCopyColor()
		{
			if (_action)
			{
				_action->f<int>(0x78) = _action->f<int>(0x5c) != _copyId ? _copyId : 0;
				syncChannel(_settings, _channel);
				return;
			}
			for (EdObj* o : targets())
			{
				int ch = o->gd->f<int>(0x408);
				switch (o->gd->id())
				{
				case 0x2e8: ch = 0x3eb; break;
				case 0x1d: ch = 1000; break;
				case 0x1e: ch = 0x3e9; break;
				case 0x69: ch = 0x3ec; break;
				case 900: ch = 0x3f1; break;
				case 0x393: ch = 0x3ea; break;
				}
				o->gd->f<int>(0x66c) = ch != _copyId ? _copyId : 0;
			}
		}

		// updateCopyColorTextInputLabel 0x12ca80
		void updateCopyColorTextInputLabel()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_copyInput->setString(_copyId < 1000 ? std::to_string(_copyId) : std::string("0"));
			if (_copyId > 999) _copyInput->getTextLabel()->setString(specialColorName(_copyId));
			_disableTextDelegate = old;
		}

		// textChanged 0x12bc60
		void textChanged(int tag, GDTextInput* input)
		{
			if (_disableTextDelegate) return;
			const std::string& text = input->getString();
			if (tag == 3)
			{
				_channelId = std::clamp(std::atoi(text.c_str()), 0, 999);
				updateCustomColorIdx();
				updateEditorLabel();
			}
			else if (tag == 4)
			{
				_copyId = std::clamp(std::atoi(text.c_str()), 0, 999);
				updateCopyColor();
			}
			else if (tag == 5)
			{
				char b[64];
				std::snprintf(b, sizeof b, "%.02f", (double)(float)std::atof(text.c_str()));
				_duration = (float)std::atof(b);
				updateDuration();
				if (_durationSlider) _durationSlider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			}
			else if (tag >= 8 && tag <= 10)
			{
				const int value = std::min(std::max(std::atoi(text.c_str()), 0), 255);
				Color32 c = _rgb;
				if (tag == 8) c.r = (uint8_t)value;
				else if (tag == 9) c.g = (uint8_t)value;
				else c.b = (uint8_t)value;
				_rgb = c;
				_picker->setColorValue(c);
			}
			else if (tag == 11 && text.size() == 6)
			{
				_rgb = hexToColor(text);
				_picker->setColorValue(_rgb);
			}
		}

		// closeColorSelect 0x12a480
		void closeColorSelect()
		{
			if (!_hsv->mixed())
			{
				const auto& v = _hsv->value();
				if (_action)
				{
					_action->f<float>(0x68) = v.h;
					_action->f<float>(0x6c) = v.s;
					_action->f<float>(0x70) = v.v;
					_action->f<bool>(0x74) = v.absS;
					_action->f<bool>(0x75) = v.absV;
					syncChannel(_settings, _channel);
				}
				else
				{
					setObjects<float>(0x65c, v.h);
					setObjects<float>(0x660, v.s);
					setObjects<float>(0x664, v.v);
					setObjects<uint8_t>(0x668, v.absS);
					setObjects<uint8_t>(0x669, v.absV);
				}
			}
			for (GDTextInput* i : {_channelInput, _durationInput, _copyInput, _fields[0], _fields[1], _fields[2], _fields[3]})
				if (i) i->detach();
			if (_object)
			{
				SetupTriggerPopup::onClose();
				return;
			}
			auto closed = _closed;
			close();
			if (closed) closed();
		}

		GDLevelSettings* _settings = nullptr;
		GDColorAction* _action = nullptr;        // +0x468
		int _channel = 0;
		std::function<void()> _closed;           // +0x450
		ColourPicker* _picker = nullptr;         // +0x3f8
		HsvWidget* _hsv = nullptr;               // +0x490
		Sprite* _preview = nullptr;              // +0x438
		Sprite* _previous = nullptr;             // +0x440
		Label* _opacityLabel = nullptr;          // +0x408
		Slider* _opacitySlider = nullptr;        // +0x418
		MenuItemToggler* _player1 = nullptr;     // +0x420
		MenuItemToggler* _player2 = nullptr;     // +0x428
		GDTextInput* _copyInput = nullptr;       // +0x4b8
		GDTextInput* _fields[4] = {};            // +0x4e0..+0x4f8
		std::vector<Node*> _colorItems;          // +0x4a8
		std::vector<Node*> _copyItems;           // +0x4b0
		Color32 _rgb, _startRgb;                 // +0x448, +0x430
		int _player = 0, _blending = 0, _copyId = 0;   // +0x45c, +0x460, +0x488
		float _opacity = 1.f;                    // +0x464
		float _duration = 0.f;                   // +0x458
		int _channelId = 0;                      // +0x480
		bool _object = false, _colorId = false, _tintGroundShown = false, _tintGround = false;   // action == null, +0x47d, +0x478, +0x479
		HsvWidget::Value _startHsv;              // +0x498
		GDTextInput* _channelInput = nullptr;    // +0x470
		GDTextInput* _durationInput = nullptr;   // +0x4c0
		Slider* _durationSlider = nullptr;       // +0x410
		bool _noChannel = false, _opacityOn = false, _copyMode = false, _copyOpacity = false, _legacy = false, _disableColor = false;
	};


	// ------------------------------------------------------------------------ SetupPulsePopup 0x5ccf20
	class SetupPulsePopup : public SetupTriggerPopup
	{
	public:
		static SetupPulsePopup* create(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			auto* r = new SetupPulsePopup();
			if (r->init(obj, objs))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void onClose() override   // 0x5d16e0
		{
			for (GDTextInput* i : {_copyInput, _rows[0], _rows[1], _rows[2], _fields[0], _fields[1], _fields[2], _fields[3]})
				if (i) i->detach();
			if (!_hsv->mixed())
			{
				const auto& v = _hsv->value();
				setAll<float>(0x65c, v.h);
				setAll<float>(0x660, v.s);
				setAll<float>(0x664, v.v);
				setAll<uint8_t>(0x668, v.absS);
				setAll<uint8_t>(0x669, v.absV);
			}
			SetupTriggerPopup::onClose();
		}
		bool onOwnText(int tag, GDTextInput* input) override
		{
			if (tag == 0x33) textChanged(tag, input);
			return true;
		}

	private:
		template <class T>
		void setAll(int off, T v)
		{
			for (EdObj* o : targets()) o->gd->template f<T>(off) = v;
		}
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 450.f, 310.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			_starting = true;
			_disableColor = true;
			startValues();
			if (Label* t = addTitle("Setup Pulse Effect")) t->setPosition(t->getPosition() + Vec2(-65.f, 0.f));
			addCloseButton("OK");
			addHelpButton("Help", "Applies a temporary <cg>color effect</c> to a group or channel. Set which using <cy>Target Type</c>.\nIf set to group, you can toggle between main and detail colors.\n<cl>Color Mode</c> tints the target to the selected color.\n<cp>HSV Mode</c> modifies the base color's hue, saturation, and brightness values.\n<cr>Exclusive</c> disables all other pulses using the same ID when activated (not visible in editor).", 1.f);
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 centre(win.width * 0.5f, win.height * 0.5f);

			// Fade In, Hold, Fade Out
			static const char* const kRow[3] = {"Fade In: ", "Hold: ", "Fade Out: "};
			Vec2 at(centre.x - 29.f, centre.y - 44.f);
			for (int i = 0; i < 3; i++)
			{
				auto* l = Label::createWithBMFont(font("goldFont.fnt"), kRow[i]);
				l->setScale(0.5f);
				l->setPosition(at + Vec2(-10.f, 12.f));
				l->setAnchorPoint(Vec2(1.f, 0.5f));
				_mainLayer->addChild(l, 10);
				auto* box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setColor(Color32(0x6c, 0x3c, 0x24, 255));
				box->setContentSize({60.f, 20.f});
				_mainLayer->addChild(box, -1);
				box->setPosition(at + Vec2(40.f, 0.f));
				_rows[i] = makeInput(50.f, 20.f, 0.6f, 200.f, 4, "0123456789.", 0.4f, 8 + i);
				_rows[i]->setPosition(box->getPosition());
				auto* s = Slider::create([this, i](SliderThumb* t) { sliderChanged(i, t->getValue()); }, 0.8f);
				s->setBarVisibility(true);
				_mainLayer->addChild(s);
				s->setPosition(at + Vec2(-96.f, -1.5f));
				s->setValue(std::clamp(_times[i] / 10.f, 0.f, 1.f));
				_sliders[i] = s;
				updateRow(i, false);
				at += Vec2(0.f, -27.f);
			}

			// Target Type
			const Vec2 b(centre.x + 145.f, centre.y - 60.f);
			const Vec2 pad = _buttonMenu->convertToNodeSpace(b);
			auto* target = Label::createWithBMFont(font("goldFont.fnt"), "Target Type");
			_mainLayer->addChild(target);
			target->setPosition(b + Vec2(0.f, 25.f));
			target->setScale(0.5f);
			auto modeButton = [&](const char* text, int tag, Vec2 pos, std::function<void(Node*)> cb, ButtonSprite** out) {
				auto* s = ButtonSprite::create(text, 0x2d, 0, 0.45f, true, font("bigFont.fnt"), font("GJ_button_04.png"), 25.f);
				auto* item = MenuItemSpriteExtra::create(s, std::move(cb));
				_buttonMenu->addChild(item);
				item->setTag(tag);
				item->setPosition(pos);
				*out = s;
			};
			modeButton("Channel", 0, pad + Vec2(-35.f, 0.f), [this](Node* n) { onSelectTargetMode(n->getTag()); }, &_targetBtn[0]);
			modeButton("Group", 1, pad + Vec2(35.f, 0.f), [this](Node* n) { onSelectTargetMode(n->getTag()); }, &_targetBtn[1]);
			_idLabel = Label::createWithBMFont(font("goldFont.fnt"), "Channel ID");
			_mainLayer->addChild(_idLabel);
			_idLabel->setScale(0.5f);
			_idLabel->setPosition(b + Vec2(0.f, -35.f));
			_targetInput = createIDNameInput(_targetMode == 1 ? 1 : 0, 0x33, "", b + Vec2(0.f, -65.f), 0.8f, 6);
			nudgeIDArrows(0x33, 2.f);
			auto* plus = Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png");
			plus->setScale(0.8f);
			_targetPlus = MenuItemSpriteExtra::create(plus, [this](Node*) {   // onSelectSpecialTargetID 0x5d1100
				SpecialColorSelect::create(_target, [this](int id) { targetSelected(id); }, 0)->show();
			});
			fitItemToScaledSprite(_targetPlus);
			_buttonMenu->addChild(_targetPlus);
			_targetPlus->setPosition(_buttonMenu->convertToNodeSpace(b + Vec2(0.f, -65.f)) + Vec2(50.f, 30.f));
			_targetPlus->setVisible(false);

			// Pulse Mode
			auto* mode = Label::createWithBMFont(font("goldFont.fnt"), "Pulse Mode");
			_mainLayer->addChild(mode);
			mode->setPosition(b + Vec2(0.f, 75.f));
			mode->setScale(0.5f);
			const Vec2 pad2 = _buttonMenu->convertToNodeSpace(mode->getPosition() + Vec2(0.f, -25.f));
			modeButton("Color", 0, pad2 + Vec2(-35.f, 0.f), [this](Node* n) { onSelectPulseMode(n->getTag()); }, &_modeBtn[0]);
			modeButton("HSV", 1, pad2 + Vec2(35.f, 0.f), [this](Node* n) { onSelectPulseMode(n->getTag()); }, &_modeBtn[1]);

			// the toggles
			const Vec2 touch(centre.x - 200.f, centre.y - 130.f);
			_touchToggle = createToggleButton("Touch\nTriggered", [this](MenuItemToggler*) { onTouchTriggered(); }, _touchTriggered, _buttonMenu, touch, _mainLayer, 0.7f, 0.3f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			_spawnToggle = createToggleButton("Spawn\nTriggered", [this](MenuItemToggler*) { onSpawnedByTrigger(); }, _spawnTriggered, _buttonMenu, touch + Vec2(90.f, 0.f), _mainLayer, 0.7f, 0.3f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			Label* multiLabel = nullptr;
			auto* multi = createToggleButton("Multi\nTrigger", [this](MenuItemToggler*) { onMultiTrigger(); }, _multiTrigger, _buttonMenu, Vec2(centre.x + 60.f, centre.y - 82.f), _mainLayer, 0.6f, 0.25f, 0.f, Vec2(2.f, -39.f), "bigFont.fnt", true, &multiLabel);
			_multiItems.push_back(multi);
			if (multiLabel) _multiItems.push_back(multiLabel);
			updateMultiTriggerBtn();
			createToggleButton("Exclusive", [this](MenuItemToggler*) {   // onExclusive 0x5d0db0
				_exclusive = !_exclusive;
				setAll<uint8_t>(0x673, _exclusive);
			}, _exclusive, _buttonMenu, Vec2(centre.x + 60.f, centre.y - 130.f), _mainLayer, 0.7f, 0.3f, 0.f, Vec2(0.f, -32.f), "bigFont.fnt", true);
			const Vec2 only(centre.x + 95.f, centre.y + 130.f);
			_main = createToggleButton("Main\nOnly", [this](MenuItemToggler*) {   // onGroupMainOnly 0x5d0e40
				const bool was = _mainOnly;
				_mainOnly = !was;
				if (!was && _detailOnly)
				{
					_detailOnly = false;
					setAll<uint8_t>(0x672, false);
					_detail->toggle(false);
				}
				setAll<uint8_t>(0x671, _mainOnly);
			}, _mainOnly, _buttonMenu, only, _mainLayer, 0.7f, 0.3f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &_mainLabel);
			_detail = createToggleButton("Detail\nOnly", [this](MenuItemToggler*) {   // onGroupSecondaryOnly 0x5d0f30
				const bool was = _detailOnly;
				_detailOnly = !was;
				if (!was && _mainOnly)
				{
					_mainOnly = false;
					setAll<uint8_t>(0x671, false);
					_main->toggle(false);
				}
				setAll<uint8_t>(0x672, _detailOnly);
			}, _detailOnly, _buttonMenu, only + Vec2(0.f, -30.f), _mainLayer, 0.7f, 0.3f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &_detailLabel);
			Label* staticLabel = nullptr;
			auto* staticHsv = createToggleButton("Static\nHSV", [this](MenuItemToggler*) {   // onHSVLegacyMode 0x5d0f90
				_legacy = !_legacy;
				setAll<uint8_t>(0x674, _legacy);
			}, _legacy == false, _buttonMenu, only + Vec2(0.f, -30.f) + Vec2(68.f, 0.f), _mainLayer, 0.7f, 0.3f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &staticLabel);
			_hsvItems.push_back(staticHsv);
			if (staticLabel) _hsvItems.push_back(staticLabel);

			// the Color mode
			auto* panel = ui::Scale9Sprite::create(font("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setOpacity(0x4b);
			panel->setContentSize({260.f, 145.f});
			_mainLayer->addChild(panel, -1);
			panel->setPosition(Vec2(centre.x - 65.f, centre.y + 52.f));
			_colorItems.push_back(panel);
			_picker = ColourPicker::create();
			_picker->onChanged = [this] { colorValueChanged(); };
			_mainLayer->addChild(_picker, 2);
			_picker->setPosition(Vec2(centre.x - 25.f, centre.y + 35.f));
			_picker->setScale(0.8f);
			_colorItems.push_back(_picker);
			auto small = [&](const char* text, std::function<void()> fn) {
				auto* s = ButtonSprite::create(text, 40, 0, 0.6f, true, font("goldFont.fnt"), font("GJ_button_04.png"), 30.f);
				auto* item = MenuItemSpriteExtra::create(s, [fn](Node*) { fn(); });
				_buttonMenu->addChild(item);
				_colorItems.push_back(item);
				return item;
			};
			auto* copy = small("Copy", [this] { s_copiedColor = _picker->color(); });
			auto* paste = small("Paste", [this] { _picker->setColorValue(s_copiedColor); });
			copy->setPosition(_buttonMenu->convertToNodeSpace(centre + Vec2(190.f, 130.f)));
			paste->setPosition(copy->getPosition() + Vec2(0.f, -40.f));
			_preview = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_preview->setScale(0.8f);
			_mainLayer->addChild(_preview, 5);
			_preview->setPosition(Vec2((centre.x - 135.f) - 35.f, centre.y + 60.f + 40.f));
			const float side = _preview->getContentSize().height;
			_previous = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_previous->setScaleX(0.8f);
			_previous->setScaleY(0.4f);
			_mainLayer->addChild(_previous, 5);
			_previous->setPosition(_preview->getPosition() + Vec2(0.f, -side * 0.8f * 0.5f - side * 0.4f * 0.5f));
			_preview->setColor(_rgb);
			_previous->setColor(_startRgb);
			_colorItems.push_back(_preview);
			_colorItems.push_back(_previous);
			const Vec2 fields(centre.x - 120.f, centre.y + 50.f);
			for (int i = 0; i < 4; i++)
			{
				const Vec2 p = fields + Vec2(i < 3 ? 15.f : 0.f, (1.5f - (float)i) * 28.f);
				auto* l = Label::createWithBMFont(font("goldFont.fnt"), i == 0 ? "R:" : i == 1 ? "G:" : i == 2 ? "B:" : "HEX:");
				l->setScale(0.5f);
				_mainLayer->addChild(l);
				l->setAnchorPoint(Vec2(1.f, 0.5f));
				l->setPosition(p + Vec2(i == 3 ? -32.f : -17.f, 0.f));
				_colorItems.push_back(l);
				auto* box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setColor(Color32(0, 0, 0, 255));
				box->setOpacity(100);
				box->setContentSize({i == 3 ? 100.f : 50.f, 30.f});
				box->setScale(0.6f);
				_mainLayer->addChild(box, -1);
				box->setPosition(p);
				_colorItems.push_back(box);
				auto* input = makeInput(i < 3 ? 40.f : 80.f, 20.f, 0.4f, 50.f, i < 3 ? 4 : 7, i < 3 ? "0123456789" : "0123456789ABCDEFabcdef", 0.4f, 0xb + i);
				input->setPosition(p);
				_colorItems.push_back(input);
				_fields[i] = input;
			}
			_picker->setColorValue(_rgb);

			// the HSV mode
			_hsv = HsvWidget::create(_startHsv, _startHsv.h == -0.001f);
			addChild(_hsv);
			_hsv->setPosition(Vec2(centre.x - 75.f, centre.y + 45.f));
			_hsv->setScale(0.85f);
			_hsvItems.push_back(_hsv);
			const Vec2 idAt(centre.x + 142.f, centre.y + 76.f);
			auto* idTitle = Label::createWithBMFont(font("goldFont.fnt"), "Color ID");
			addChild(idTitle);
			idTitle->setScale(0.7f);
			idTitle->setPosition(idAt);
			_hsvItems.push_back(idTitle);
			const Vec2 boxAt = idAt + Vec2(0.f, -30.f);
			auto* idBox = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			idBox->setColor(Color32(0, 0, 0, 255));
			idBox->setOpacity(100);
			idBox->setContentSize({50.f, 30.f});
			_mainLayer->addChild(idBox, -1);
			idBox->setPosition(boxAt);
			_hsvItems.push_back(idBox);
			_copyInput = makeInput(50.f, 40.f, 0.6f, 200.f, 6, "0123456789", 0.5f, 5);
			_copyInput->setPosition(boxAt);
			_hsvItems.push_back(_copyInput);
			const Vec2 pad3 = _buttonMenu->convertToNodeSpace(boxAt);
			auto arrow = [&](const char* frame, int tag, float dx) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.1f);
				auto* item = MenuItemSpriteExtra::create(s, [this, tag](Node*) {   // onUpdateCopyColor 0x5d1a40
					if (_copyId > 999) _copyId = 0;
					_copyId = std::clamp(_copyId + (tag == 1 ? -1 : 1), 0, 999);
					updateCopyColor();
					updateCopyColorTextInputLabel();
				});
				fitItemToScaledSprite(item);
				_buttonMenu->addChild(item);
				item->setTag(tag);
				item->setPosition(pad3 + Vec2(dx, 0.f));
				item->setSizeMult(2.f);
				_hsvItems.push_back(item);
			};
			arrow("edit_leftBtn_001.png", 1, -50.f);
			arrow("edit_rightBtn_001.png", 2, 50.f);
			auto* copyPlus = Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png");
			auto* copyPlusItem = MenuItemSpriteExtra::create(copyPlus, [this](Node*) {   // onSelectSpecialColor 0x5d10b0
				SpecialColorSelect::create(_copyId, [this](int id) { copySelected(id); }, 0)->show();
			});
			_buttonMenu->addChild(copyPlusItem);
			copyPlusItem->setPosition(pad3 + Vec2(50.f, 40.f));
			_hsvItems.push_back(copyPlusItem);

			onSelectPulseMode(_pulseMode);
			onSelectTargetMode(_targetMode);
			updateTextInputLabel();
			updateCopyColorTextInputLabel();
			updateColorLabels();
			_disableColor = false;
			_starting = false;
			_disableTextDelegate = false;
			return true;
		}

		GDTextInput* makeInput(float w, float h, float maxScale, float maxWidth, int limit, const char* chars, float placeholderScale, int tag)
		{
			auto* input = GDTextInput::create(w, h, "Num", "bigFont.fnt");
			_mainLayer->addChild(input, 20);
			input->setMaxLabelScale(maxScale);
			input->setMaxLabelWidth(maxWidth);
			input->setCharLimit(limit);
			input->setAllowedChars(chars);
			input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
			input->setLabelPlaceholderScale(placeholderScale);
			input->setClearZeroOnFocus(true);
			input->onTextChanged = [this, tag, input](GDTextInput*) { textChanged(tag, input); };
			return input;
		}

		// determineStartValues 0x5d0920
		void startValues()
		{
			SetupTriggerPopup::determineStartValues();
			_rgb = Color32(255, 255, 255, 255);   // DAT_140704698
			_mainOnly = _detailOnly = _exclusive = _legacy = true;
			_target = -1;
			_copyId = -1;
			float t[3] = {-1.f, -1.f, -1.f};
			int mode = -1, kind = -1;
			bool colorMixed = false, hsvMixed = false, first = true;
			for (EdObj* o : targets())
			{
				const gdobj::GDObj& g = *o->gd;
				if (!g.f<uint8_t>(0x671)) _mainOnly = false;
				if (!g.f<uint8_t>(0x672)) _detailOnly = false;
				if (!g.f<uint8_t>(0x673)) _exclusive = false;
				if (!g.f<uint8_t>(0x674)) _legacy = false;
				for (int i = 0; i < 3; i++)
				{
					const float v = g.f<float>(0x648 + i * 4);
					t[i] = (t[i] != -1.f && t[i] != v) ? -2.f : v;
				}
				const int m = g.f<int>(0x654), k = g.f<int>(0x658);
				mode = (mode != -1 && mode != m) ? -2 : m;
				kind = (kind != -1 && kind != k) ? -2 : k;
				const Color32 c(g.f<uint8_t>(0x5b9), g.f<uint8_t>(0x5ba), g.f<uint8_t>(0x5bb), 255);
				if (!colorMixed)
				{
					if (first) _rgb = c;
					else if (_rgb.r != c.r || _rgb.g != c.g || _rgb.b != c.b)
					{
						_rgb = Color32(255, 255, 255, 255);
						colorMixed = true;
					}
				}
				HsvWidget::Value h;
				h.h = g.f<float>(0x65c);
				h.s = g.f<float>(0x660);
				h.v = g.f<float>(0x664);
				h.absS = g.f<uint8_t>(0x668) != 0;
				h.absV = g.f<uint8_t>(0x669) != 0;
				if (!hsvMixed)
				{
					if (first) _startHsv = h;
					else if (_startHsv.h != h.h || _startHsv.s != h.s || _startHsv.v != h.v || _startHsv.absS != h.absS || _startHsv.absV != h.absV)
					{
						hsvMixed = true;
						_startHsv = HsvWidget::Value();
						_startHsv.h = -0.001f;
						_startHsv.s = 0.f;
						_startHsv.v = 0.f;
					}
				}
				if (_target == -1) _target = g.f<int>(0x5c8);
				else if (_target != g.f<int>(0x5c8)) _target = 0;
				if (_copyId == -1) _copyId = g.f<int>(0x66c);
				else if (_copyId != g.f<int>(0x66c)) _copyId = 0;
				first = false;
			}
			for (int i = 0; i < 3; i++) _times[i] = t[i] < 0.f ? -0.1f : t[i];
			_pulseMode = mode < 0 ? -1 : mode;
			_targetMode = kind < 0 ? -1 : kind;
			_startRgb = _rgb;
		}

		// updateFadeInLabel 0x5d0230 / updateHoldLabel / updateFadeOutLabel
		void updateRow(int i, bool decimals)
		{
			char b[64];
			const float v = _times[i];
			if (v == -0.1f) std::snprintf(b, sizeof b, "Mixed");
			else if (!decimals && v - (float)(int)v == 0.f) std::snprintf(b, sizeof b, "%i", (int)v);
			else std::snprintf(b, sizeof b, "%.02f", (double)v);
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_rows[i]->setString(b);
			_disableTextDelegate = old;
		}
		// sliderChanged 0x5d12f0: "%.01f"
		void sliderChanged(int i, float value)
		{
			char b[64];
			std::snprintf(b, sizeof b, "%.01f", (double)(value * 10.f));
			_times[i] = (float)std::atof(b);
			setAll<float>(0x648 + i * 4, _times[i]);
			updateRow(i, true);
		}
		// onSelectPulseMode 0x5d04a0
		void onSelectPulseMode(int tag)
		{
			_modeBtn[0]->updateBGImage(font(tag == 0 ? "GJ_button_02.png" : "GJ_button_04.png"));
			_modeBtn[1]->updateBGImage(font(tag == 1 ? "GJ_button_02.png" : "GJ_button_04.png"));
			for (Node* n : _colorItems) n->setVisible(tag == 0);
			for (Node* n : _hsvItems) n->setVisible(tag == 1);
			_copyInput->setTouchEnabled(tag == 1);
			for (GDTextInput* i : _fields) i->setTouchEnabled(tag == 0);
			_pulseMode = tag;
			if (!_starting) setAll<int>(0x654, tag);
		}
		// onSelectTargetMode 0x5d06d0
		void onSelectTargetMode(int tag)
		{
			_targetBtn[0]->updateBGImage(font(tag == 0 ? "GJ_button_02.png" : "GJ_button_04.png"));
			_targetBtn[1]->updateBGImage(font(tag == 1 ? "GJ_button_02.png" : "GJ_button_04.png"));
			_idLabel->setString(tag == 0 ? "Channel ID" : tag == 1 ? "Group ID" : "ID");
			_targetPlus->setVisible(tag == 0);
			_targetPlus->setEnabled(tag == 0);
			const bool group = tag == 1;
			_main->setVisible(group);
			_main->setEnabled(group);
			if (_mainLabel) _mainLabel->setVisible(group);
			_detail->setVisible(group);
			_detail->setEnabled(group);
			if (_detailLabel) _detailLabel->setVisible(group);
			_targetMode = tag;
			setIDInputType(0x33, group ? 1 : 0);
			if (!_starting)
			{
				_target = 0;
				updateTargetID();
				updateTextInputLabel();
				setAll<int>(0x658, _targetMode);
			}
		}
		void updateTargetID() { setAll<int>(0x5c8, std::clamp(_target, 0, 9999)); }   // 0x5d24a0
		void updateCopyColor() { setAll<int>(0x66c, _copyId); }                       // 0x5d2560
		// 0x5d25f0
		void updateTextInputLabel()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			if (999 < _target && _targetMode != 1)
			{
				_targetInput->setString("0");
				_targetInput->getTextLabel()->setString(specialColorName(_target));
			}
			else _targetInput->setString(std::to_string(_target));
			_disableTextDelegate = old;
		}
		// 0x5d2710
		void updateCopyColorTextInputLabel()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_copyInput->setString(_copyId < 1000 ? std::to_string(_copyId) : std::string("0"));
			if (_copyId > 999) _copyInput->getTextLabel()->setString(specialColorName(_copyId));
			_disableTextDelegate = old;
		}
		// colorSelectClosed 0x5d1150, tags 7 / 6
		void copySelected(int id)
		{
			if (id <= 999) return;
			_copyId = id;
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_copyInput->getTextLabel()->setString(specialColorName(id));
			_disableTextDelegate = old;
			updateCopyColor();
		}
		void targetSelected(int id)
		{
			if (id <= 999) return;
			_target = id;
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_targetInput->getTextLabel()->setString(specialColorName(id));
			_disableTextDelegate = old;
			updateTargetID();
			updateEditorLabel();
		}
		// colorValueChanged 0x5d18c0
		void colorValueChanged()
		{
			if (!_preview) return;
			_rgb = _picker->color();
			_preview->setColor(_rgb);
			_previous->setColor(_startRgb);
			if (_disableColor) return;
			setAll<uint8_t>(0x5b9, _rgb.r);
			setAll<uint8_t>(0x5ba, _rgb.g);
			setAll<uint8_t>(0x5bb, _rgb.b);
			updateColorLabels();
		}
		// updateColorLabels 0x5d22c0
		void updateColorLabels()
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			_fields[0]->setString(std::to_string(_rgb.r));
			_fields[1]->setString(std::to_string(_rgb.g));
			_fields[2]->setString(std::to_string(_rgb.b));
			_fields[3]->setString(colorToHex(_rgb));
			_disableTextDelegate = old;
		}
		// textChanged 0x5d1ab0
		void textChanged(int tag, GDTextInput* input)
		{
			if (_disableTextDelegate) return;
			const std::string& text = input->getString();
			if (tag == 5)
			{
				_copyId = std::clamp(std::atoi(text.c_str()), 0, 999);
				updateCopyColor();
			}
			else if (tag >= 8 && tag <= 10)
			{
				const int i = tag - 8;
				char b[64];
				std::snprintf(b, sizeof b, "%.02f", (double)(float)std::atof(text.c_str()));
				_times[i] = (float)std::atof(b);
				setAll<float>(0x648 + i * 4, _times[i]);
				_sliders[i]->setValue(std::clamp(_times[i] / 10.f, 0.f, 1.f));
			}
			else if (tag >= 0xb && tag <= 0xd)
			{
				const int value = std::min(std::max(std::atoi(text.c_str()), 0), 255);
				Color32 c = _rgb;
				if (tag == 0xb) c.r = (uint8_t)value;
				else if (tag == 0xc) c.g = (uint8_t)value;
				else c.b = (uint8_t)value;
				_rgb = c;
				_picker->setColorValue(c);
			}
			else if (tag == 0xe && text.size() == 6)
			{
				_rgb = hexToColor(text);
				_picker->setColorValue(_rgb);
			}
			else if (tag == 0x33)
			{
				_target = std::atoi(text.c_str());
				updateTargetID();
				updateEditorLabel();
			}
		}

		ColourPicker* _picker = nullptr;
		HsvWidget* _hsv = nullptr;
		Sprite* _preview = nullptr;
		Sprite* _previous = nullptr;
		Label* _idLabel = nullptr;
		Label* _mainLabel = nullptr;
		Label* _detailLabel = nullptr;
		ButtonSprite* _targetBtn[2] = {};
		ButtonSprite* _modeBtn[2] = {};
		MenuItemSpriteExtra* _targetPlus = nullptr;
		MenuItemToggler* _main = nullptr;
		MenuItemToggler* _detail = nullptr;
		GDTextInput* _rows[3] = {};
		Slider* _sliders[3] = {};
		GDTextInput* _fields[4] = {};
		GDTextInput* _targetInput = nullptr;
		GDTextInput* _copyInput = nullptr;
		std::vector<Node*> _colorItems, _hsvItems;   // +0x408, +0x410
		Color32 _rgb, _startRgb;
		HsvWidget::Value _startHsv;
		float _times[3] = {0.f, 0.f, 0.f};           // +0x4f0, +0x4f4, +0x4f8
		int _target = 0, _copyId = 0, _pulseMode = 0, _targetMode = 0;   // +0x4e4, +0x4e8, +0x4fc, +0x500
		bool _mainOnly = false, _detailOnly = false, _legacy = false, _exclusive = false, _starting = false, _disableColor = false;
	};

	// ------------------------------------------------------------------------ GJColorSetupLayer 0x35eb60
	class ColorSetupLayer : public PopupLayer
	{
	public:
		static ColorSetupLayer* create(GDLevelSettings* settings, std::function<void()> closed)
		{
			auto* r = new ColorSetupLayer();
			if (r->initLayer(settings, std::move(closed)))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void onKeyBack() override { onClose(); }

	private:
		static constexpr int kPerPage = 24, kPages = 42;

		bool initLayer(GDLevelSettings* settings, std::function<void()> closed)
		{
			if (!PopupLayer::init()) return false;
			setOpacity(150);
			_noElasticity = true;
			_settings = settings;
			_closed = std::move(closed);
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 centre(win.width * 0.5f, win.height * 0.5f);
			auto square = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setOpacity(255);
			square->setContentSize({450.f, 300.f});
			_mainLayer->addChild(square, -2);
			square->setPosition(centre);
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			auto title = Label::createWithBMFont(font("goldFont.fnt"), "Select Custom Color:");
			title->setScale(0.8f);
			_mainLayer->addChild(title);
			title->setPosition(centre + Vec2(0.f, 130.f));

			const Vec2 origin(centre.x - 132.5f, centre.y + 100.f);
			for (int i = 1; i <= kPerPage; i++)
			{
				auto label = Label::createWithBMFont(font("bigFont.fnt"), " ");
				label->setScale(0.3f);
				_mainLayer->addChild(label);
				_labels.push_back(label);
				const int index = i - 1;
				const Vec2 at = origin + Vec2((float)(index % 6) * 53.f, (float)-(index / 6) * 53.f);
				label->setPosition(at);
				auto sprite = createColorChannelSprite();
				sprite->setScale(0.8f);
				sprite->setColor(Color32(255, 255, 255, 255));
				_sprites.push_back(sprite);
				auto item = MenuItemSpriteExtra::create(sprite, [this, i](Node*) { onColor(i); });
				fitItemToScaledSprite(item);
				menu->addChild(item);
				_items.push_back(item);
				item->setPosition(menu->convertToNodeSpace(label->getPosition() + Vec2(0.f, -22.f)));
				item->setTag(i);
			}
			_page = settings->f<int>(0x1ac);
			updateSpriteColors();

			const Vec2 middle = menu->convertToNodeSpace(centre);
			auto arrow = [&](bool flip, float dx, int tag) {
				auto s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
				s->setFlippedX(flip);
				auto item = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onPage(tag); });
				menu->addChild(item);
				item->setPosition(middle + Vec2(dx, 0.f));
				item->setSizeMult(2.f);
				item->setTag(tag);
				return item;
			};
			_prev = arrow(false, -190.f, 1);
			_next = arrow(true, 190.f, 0);
			auto okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			menu->addChild(ok);
			ok->setPosition(menu->convertToNodeSpace(centre + Vec2(0.f, -126.f)));
			showPage();
			return true;
		}

		// updateSpriteColors 0x35f3e0
		void updateSpriteColors()
		{
			for (int i = 0; i < kPerPage; i++)
			{
				const int channel = kPerPage * _page + 1 + i;
				const bool used = channel < 1000;
				_items[i]->setEnabled(used);
				_sprites[i]->setVisible(used);
				_labels[i]->setVisible(used);
				if (!used) continue;
				_labels[i]->setString(fmt::format("Col {}", channel));   // updateSpriteColor 0x35f500
				updateColorChannelSprite(_sprites[i], *_settings, channel);
			}
		}

		void showPage()   // 0x35f7a0
		{
			_prev->setVisible(_page != 0);
			_next->setVisible(_page != kPages - 1);
			_settings->f<int>(0x1ac) = _page;
			updateSpriteColors();
		}

		void onPage(int tag)   // 0x35f670
		{
			_page = std::clamp(_page + (tag != 0 ? -1 : 1), 0, kPages - 1);
			showPage();
		}

		void onColor(int tag)   // 0x35f6c0
		{
			const int channel = kPerPage * _page + tag;
			if (_picked)   // (+0x2f0)
			{
				auto picked = _picked;
				close();
				if (0 < channel) picked(channel);
				return;
			}
			ColorSelectPopup::create(_settings, channel, [this] { updateSpriteColors(); })->show();
		}
	public:
		std::function<void(int)> _picked;
	private:

		void onClose()   // 0x35f800
		{
			auto closed = _closed;
			close();
			if (closed) closed();
		}

		GDLevelSettings* _settings = nullptr;
		std::function<void()> _closed;
		std::vector<Label*> _labels;
		std::vector<ColorChannelSprite*> _sprites;
		std::vector<MenuItemSpriteExtra*> _items;
		MenuItemSpriteExtra* _prev = nullptr;
		MenuItemSpriteExtra* _next = nullptr;
		int _page = 0;
	};

	// ------------------------------------------------------------------------ ColorSelectLiveOverlay 0x124e20
	// EditorUI's: one channel (the second one and its tabs are the Base / Detail object path, not ported yet)
	class LiveOverlay : public PopupLayer
	{
	public:
		static LiveOverlay* create(LevelEditorLayer* editor, GDColorAction* action)
		{
			auto* r = new LiveOverlay();
			if (r->initLayer(editor, action))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void closeOverlay()   // closeColorSelect 0x126100 / keyBackClicked 0x1262a0
		{
			if (_editor && _editor->_editorUI) _editor->_editorUI->liveColorClosed(this);
			close();
		}

		void onKeyBack() override {}   // setKeypadEnabled(false)

	private:
		bool initLayer(LevelEditorLayer* editor, GDColorAction* action)
		{
			if (!PopupLayer::init()) return false;
			_shade = 0;    // FLAlertLayer::init(0)
			_noElasticity = true;
			_blockListener->setEnabled(false);   // setTouchEnabled(false)
			_editor = editor;
			_action = action;
			_disable = true;
			_color = actionColor(*action);
			_start = _color;
			_opacity = action->f<float>(0x60);

			auto bar = [&](const char* frame) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				_mainLayer->addChild(s);
				_controls.push_back(s);
				return s;
			};
			auto top = [&](Sprite* parent, Color32 color) {
				auto s = Sprite::createWithSpriteFrameName("saturationBarTop.png");
				s->setColor(color);
				parent->addChild(s, 1);
				const Size c = parent->getContentSize();
				s->setPosition(Vec2(c.width * 0.5f, c.height * 0.5f));
			};
			auto hue = bar("hueBar.png");
			_satBar = bar("saturationBarBottom.png");
			top(_satBar, Color32(255, 255, 255, 255));
			_briBar = bar("saturationBarBottom.png");
			top(_briBar, Color32(0, 0, 0, 255));
			_opaBar = bar("saturationBarTop.png");
			auto size = [](Sprite* s, float flip) {
				s->setScaleX(14.f / s->getContentSize().width);
				s->setScaleY(flip * 110.f / s->getContentSize().height);
			};
			size(hue, 1.f);
			size(_satBar, 1.f);
			size(_briBar, 1.f);
			size(_opaBar, -1.f);
			const Vec2 first(90.f, 180.f);
			hue->setPosition(first);
			_satBar->setPosition(first + Vec2(34.f, 0.f));
			_briBar->setPosition(first + Vec2(68.f, 0.f));
			_opaBar->setPosition(first + Vec2(102.f, 0.f));

			auto slider = [&](Sprite* at, int tag) {
				auto s = Slider::create([this, tag](SliderThumb* t) { sliderChanged(tag, t->getValue()); }, "slidergroove_02.png",
										"GJ_colorThumbBtn.png", "GJ_colorThumbSBtn.png", 1.f);
				s->setBarVisibility(false);
				_mainLayer->addChild(s);
				s->setPosition(at->getPosition());
				s->setRotated(true);
				s->setMaxOffset(110.f);
				s->_groove->setVisible(false);
				_controls.push_back(s);
				return s;
			};
			_hue = slider(hue, 1);
			_sat = slider(_satBar, 2);
			_bri = slider(_briBar, 3);
			_opa = slider(_opaBar, 4);

			auto box = ui::Scale9Sprite::create(font("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			box->setContentSize({130.f, 130.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(_sat->getPosition() + Vec2(17.f, 0.f));
			box->setOpacity(125);

			_current = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_current->setScale(0.5f);
			_mainLayer->addChild(_current, 5);
			_current->setPosition(first + Vec2(130.f, -40.f));
			_controls.push_back(_current);
			_old = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
			_old->setScale(0.5f);
			_mainLayer->addChild(_old, 5);
			_old->setPosition(_current->getPosition() + Vec2(0.f, -15.f));
			_controls.push_back(_old);
			_current->setColor(_color);
			_old->setColor(_color);

			_label = Label::createWithBMFont(font("goldFont.fnt"), "label");
			_label->setScale(0.5f);
			_mainLayer->addChild(_label);
			_label->setPosition(box->getPosition() + Vec2(0.f, 75.f));

			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.5f);
			auto item = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { closeOverlay(); });
			fitItemToScaledSprite(item);
			auto menu = GDMenu::create();
			menu->addChild(item);
			item->setPosition(Vec2::zero);
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(box->getPosition() + Vec2(-74.f, 65.f));

			selectColor(_color);
			updateColorLabel();
			_disable = false;
			return true;
		}

		// selectColor 0x126340
		void selectColor(Color32 c)
		{
			_color = c;
			_current->setColor(c);
			_hsv = hsvFromRgb(fromColor(c));
			if (_hsv.s == 0.0) _hsv.h = 360.0;
			_hue->setValue((float)(_hsv.h / 360.0));
			_sat->setValue((float)_hsv.s);
			_bri->setValue((float)_hsv.v);
			_opa->setValue(_opacity);
			tintBars();
		}

		void tintBars()
		{
			Hsv full = _hsv;
			full.s = 1.0;
			full.v = 1.0;
			_satBar->setColor(toColor(rgbFromHsv(full)));
			Hsv bright = _hsv;
			bright.v = 1.0;
			const Color32 c = toColor(rgbFromHsv(bright));
			_briBar->setColor(c);
			_opaBar->setColor(c);
		}

		// sliderChanged 0x125e00
		void sliderChanged(int tag, float value)
		{
			if (_disable) return;
			if (tag == 1) _hsv.h = (double)(value * 360.f);
			else if (tag == 2) _hsv.s = (double)value;
			else if (tag == 3) _hsv.v = (double)value;
			else
			{
				_opacity = value;
				_action->f<float>(0x60) = value;
			}
			_color = toColor(rgbFromHsv(_hsv));
			_current->setColor(_color);
			tintBars();
			setActionColor(*_action, _color);
			_editor->syncColorChannel(_action->channel());
		}

		// updateColorLabel 0x1265e0
		void updateColorLabel()
		{
			const int id = _action->channel();
			_label->setString(id < 1 ? " " : id < 1000 ? std::to_string(id) : specialColorName(id));
			const bool controls = id > 0 && (id < 1005 || id == 1009 || id == 1013 || id == 1014);
			for (Node* n : _controls) n->setVisible(controls);   // toggleControls 0x126790
		}

		LevelEditorLayer* _editor = nullptr;
		GDColorAction* _action = nullptr;
		Sprite* _satBar = nullptr;
		Sprite* _briBar = nullptr;
		Sprite* _opaBar = nullptr;
		Sprite* _current = nullptr;
		Sprite* _old = nullptr;
		Slider* _hue = nullptr;
		Slider* _sat = nullptr;
		Slider* _bri = nullptr;
		Slider* _opa = nullptr;
		Label* _label = nullptr;
		std::vector<Node*> _controls;
		Color32 _color, _start;
		Hsv _hsv;
		float _opacity = 1.f;
		bool _disable = false;
	};

	// ------------------------------------------------------------------------ SelectFontLayer2 0x58de50
	class SelectFontLayer2 : public PopupLayer
	{
	public:
		static SelectFontLayer2* create(LevelEditorLayer* editor)
		{
			auto* r = new SelectFontLayer2();
			if (r->initLayer(editor))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		static constexpr float kW = 340.f, kH = 200.f, kRow = 28.f;   // CustomListView::getCellHeight(0x21)
		static constexpr int kRows = 60;

		bool initLayer(LevelEditorLayer* editor)
		{
			if (!PopupLayer::init()) return false;
			setOpacity(150);
			_noElasticity = true;
			_editor = editor;
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 centre(win.width * 0.5f, win.height * 0.5f);
			auto square = ui::Scale9Sprite::create(font("GJ_square02.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({370.f, 270.f});
			_mainLayer->addChild(square, -2);
			square->setPosition(centre);
			auto title = Label::createWithBMFont(font("goldFont.fnt"), "Select Font");
			_mainLayer->addChild(title);
			title->setScale(0.8f);
			title->setPosition(centre + Vec2(0.f, 135.f - 16.f));
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { close(); });
			menu->addChild(closeItem);
			closeItem->setSizeMult(1.6f);
			closeItem->setPosition(menu->convertToNodeSpace(centre + Vec2(-185.f + 10.f, 135.f - 10.f)));

			SpriteFrameCache::getInstance()->addSpriteFramesWithFile(font("GJ_FontSheet.plist"));
			const int selected = editor->_gdSettings->f<int>(0x168);

			auto view = ui::ListView::create();
			view->setDirection(ui::ScrollView::Direction::VERTICAL);
			view->setBounceEnabled(true);
			view->setScrollBarEnabled(false);
			view->setClippingEnabled(true);
			view->setClippingType(ui::Layout::ClippingType::SCISSOR);
			view->setContentSize({kW, kH});
			for (int i = 0; i < kRows; i++) view->pushBackCustomItem(makeCell(i, selected));
			auto list = CommentCell::createListLayer(view, Color32(50, 50, 50, 255), kW, kH, true);
			_mainLayer->addChild(list, 10);
			list->setPosition(Vec2((win.width - kW) * 0.5f, (win.height - kH) * 0.5f - 10.f));

			// CustomListView::setupList 0x146240, type 0x21: the selected row is centred
			view->forceDoLayout();
			const float lowest = kH - (float)kRows * kRow;
			float y = lowest;
			if (selected > 0 && (float)selected * kRow > kH * 0.5f)
				y += (float)(selected + 1) * kRow - kH * 0.5f - kRow * 0.5f;
			view->setInnerContainerPosition(Vec2(0.f, std::clamp(y, lowest, 0.f)));
			return true;
		}

		// FUN_14058d9c0
		ui::Widget* makeCell(int index, int selected)
		{
			auto cell = ui::Widget::create();
			cell->setContentSize({kW, kRow});
			auto back = LayerColor::create((index & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255), kW, kRow);
			cell->addChild(back, -1);
			Node* art;
			auto* frame = SpriteFrameCache::getInstance()->findFrame(fmt::format("font{:02d}Preview.png", index));
			if (!frame)
			{
				auto label = Label::createWithBMFont(font("bigFont.fnt"), fmt::format("Font {}", index + 1));
				label->setAnchorPoint(Vec2(0.f, 0.5f));
				label->setPosition(Vec2(8.f, kRow * 0.5f));
				label->setScale(0.5f);
				art = label;
			}
			else
			{
				auto sprite = Sprite::createWithSpriteFrame(frame);
				sprite->setAnchorPoint(Vec2(0.f, 0.5f));
				sprite->setPosition(Vec2(8.f, kRow * 0.5f));
				const float limit = kRow - 4.f;
				if (limit < sprite->getContentSize().height) sprite->setScale(limit / sprite->getContentSize().height);
				if (index == selected) sprite->setColor(Color32(0, 255, 150, 255));
				art = sprite;
			}
			cell->addChild(art);
			auto select = Sprite::createWithSpriteFrameName(index == selected ? "GJ_selectSongOnBtn_001.png" : "GJ_selectSongBtn_001.png");
			select->setScale(0.65f);
			auto item = MenuItemSpriteExtra::create(select, [this, index](Node*) {   // FUN_14058e2d0
				_editor->updateLevelFont(index);
				close();
			});
			fitItemToScaledSprite(item);
			item->setSizeMult(1.1f);
			if (index == selected) item->setEnabled(false);
			auto menu = GDMenu::create();
			menu->setPosition(Vec2::zero);
			cell->addChild(menu, 3);
			menu->addChild(item);
			item->setPosition(Vec2(kW - 18.f, kRow * 0.5f));
			return cell;
		}

		LevelEditorLayer* _editor = nullptr;
	};
}

void showPulsePopup(EdObj* obj, const std::vector<EdObj*>& objs)
{
	if (auto* p = SetupPulsePopup::create(obj, objs)) p->show();
}

void showColorTriggerPopup(EdObj* obj, const std::vector<EdObj*>& objs)
{
	if (auto* p = ColorSelectPopup::create(obj, objs)) p->show();
}

void showColorSelectPopup(GDLevelSettings* settings, int channel, std::function<void()> closed)
{
	ColorSelectPopup::create(settings, channel, std::move(closed))->show();
}

void showColorSetupLayer(GDLevelSettings* settings, std::function<void()> closed)
{
	ColorSetupLayer::create(settings, std::move(closed))->show();
}

void showColorSetupPicker(GDLevelSettings* settings, std::function<void(int)> picked)
{
	auto* l = ColorSetupLayer::create(settings, nullptr);
	l->_picked = std::move(picked);
	l->show();
}

namespace
{
	// HSVWidgetPopup 0x12f670
	class HSVWidgetPopup : public PopupLayer
	{
	public:
		bool initLayer(float h, float s, float v, bool absS, bool absV, Color32 color, const std::string& title,
					   std::function<void(float, float, float, bool, bool)> closed)
		{
			if (!PopupLayer::init()) return false;
			_shade = 200;
			_noElasticity = true;
			_closed = std::move(closed);
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			auto square = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({360.f, 250.f});
			_mainLayer->addChild(square, -1);
			square->setPosition(Vec2(cx, cy));
			auto* label = Label::createWithBMFont(font("goldFont.fnt"), title.empty() ? "Setup HSV" : title);
			label->setPosition(Vec2(cx, (cy + 125.f) - 23.f));
			_mainLayer->addChild(label);
			auto* menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu);
			auto* ok = MenuItemSpriteExtra::create(ButtonSprite::create("OK", 0x5a, 0, 1.f), [this](Node*) { onClose(); });
			menu->addChild(ok);
			menu->setPosition(Vec2(cx, (cy - 125.f) + 25.f));
			HsvWidget::Value value;
			value.h = h;
			value.s = s;
			value.v = v;
			value.absS = absS;
			value.absV = absV;
			_widget = HsvWidget::create(value, h == -0.001f, true);
			_mainLayer->addChild(_widget, 1);
			_widget->setPosition(Vec2(cx, cy));
			_widget->setPreview(color);
			return true;
		}
		void onKeyBack() override { onClose(); }

	private:
		// 0x12f9e0
		void onClose()
		{
			_widget->detachInputs();
			auto closed = _closed;
			const auto v = _widget->value();
			const bool mixed = _widget->mixed();
			close();
			if (!mixed && closed) closed(v.h, v.s, v.v, v.absS, v.absV);
		}
		HsvWidget* _widget = nullptr;
		std::function<void(float, float, float, bool, bool)> _closed;
	};
}

void showHSVWidgetPopup(float h, float s, float v, bool absS, bool absV, Color32 color, const std::string& title,
						std::function<void(float, float, float, bool, bool)> closed)
{
	auto* p = new HSVWidgetPopup();
	if (!p->initLayer(h, s, v, absS, absV, color, title, std::move(closed)))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}

PopupLayer* showLiveColorSelect(LevelEditorLayer* editor, int channel)
{
	auto* overlay = LiveOverlay::create(editor, &editor->_gdSettings->colorAction(channel));
	overlay->show();
	return overlay;
}

void closeLiveColorSelect(PopupLayer* overlay)
{
	static_cast<LiveOverlay*>(overlay)->closeOverlay();
}

void showSelectFontLayer(LevelEditorLayer* editor) { SelectFontLayer2::create(editor)->show(); }

// GJSpecialColorSelect::textForColorIdx 0x3bf820
std::string specialColorName(int channel)
{
	switch (channel)
	{
	case 1000: return "BG";
	case 1001: return "G1";
	case 1002: return "L";
	case 1003: return "3DL";
	case 1004: return "Obj";
	case 1005: return "P1";
	case 1006: return "P2";
	case 1007: return "LBG";
	case 1009: return "G2";
	case 1010: return "Black";
	case 1011: return "White";
	case 1012: return "Lighter";
	case 1013: return "MG";
	case 1014: return "MG2";
	default: return "NA";
	}
}

// SetColorIDPopup::init 0x3a6350: SetIDPopup(value, 0, 1101, "Color Filter", "OK", reset, 0, 0, numberInput) + GJ_plus2Btn at the
// input + (75, 0) -> GJSpecialColorSelect(mode 2); colorSelectClosed 0x3a65a0 (ids from 1000 only): value, string "0", label name, valueChanged.
void showSetColorIDPopup(int value, std::function<void(int)> closed)
{
	auto* p = SetIDPopup::create(value, 0, 1101, "Color Filter", "OK", true, 0, 0.f, std::move(closed));
	if (!p) return;
	auto* menu = p->getMenu();
	auto* btn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png"), [p](Node*) {
		SpecialColorSelect::create(p->getValue(), [p](int id) {
			if (999 < id)
			{
				p->setValueQuiet(id);
				p->input()->setString("0");
				p->input()->setDisplayText(specialColorName(id));
				if (p->onValueChanged) p->onValueChanged(id);
			}
		}, 2)->show();
	});
	menu->addChild(btn);
	btn->setPosition(menu->convertToNodeSpace(p->input()->getParent()->convertToWorldSpace(p->input()->getPosition()) + Vec2(75.f, 0.f)));
	if (999 < value) p->input()->setDisplayText(specialColorName(value));
	p->show();
}
