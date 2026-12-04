// The helpers shared by the trigger popups (TriggerPopups*.cpp): the argument order of createValueControlAdvanced as the exe passes it.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "GDTextInput.h"
#include "LevelEditorLayer.h"
#include "GameToolbox/getTextureString.h"
#include "GDObjectCode.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "Slider.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

namespace trigpopup
{
	using namespace ax;
	inline Vec2 centre()
	{
		const Size w = Director::getInstance()->getVisibleSize();
		return Vec2(w.width * 0.5f, w.height * 0.5f);
	}

	// createValueControlAdvanced's argument order, as the exe passes it
	class Popup : public SetupTriggerPopup
	{
	protected:
		std::vector<Node*> vc(int tag, const std::string& label, Vec2 pos, float scale, bool noSlider, int type, int maxChars, bool arrows, float mn, float mx,
							  int page = 0, int group = 0, int mode = 0, int decimals = 2, bool reset = false)
		{
			ValueControl c;
			c.tag = tag;
			c.label = label;
			c.position = pos;
			c.scale = scale;
			c.noSlider = noSlider;
			c.type = type;
			c.maxChars = maxChars;
			c.arrows = arrows;
			c.minValue = mn;
			c.maxValue = mx;
			c.page = page;
			c.group = group;
			c.mode = mode;
			c.decimals = decimals;
			c.reset = reset;
			return createValueControl(c);
		}
		// the three radio togglers (+0x308) of Stop and friends: updateValue, then the pressed one on
		void radio(int valueTag, int tag, int count)
		{
			updateValue(valueTag, (float)tag);
			for (int i = 0; i < count; i++)
				if (auto* t = customToggle(i)) t->toggle(tag == i);
		}
		void begin()
		{
			_disableTextDelegate = true;
			determineStartValues();
		}
		void end()
		{
			updateDefaultTriggerValues();
			afterDefaultValues();
			_disableTextDelegate = false;
		}
		// the overrides of updateDefaultTriggerValues (vtable +0x470): what they do after the base's
		virtual void afterDefaultValues() {}
		// CCTextInputNode::setString on an input that shows something else than its value (P1, P2 ...)
		void setInputText(int tag, const std::string& text)
		{
			const bool old = _disableTextDelegate;
			_disableTextDelegate = true;
			if (GDTextInput* i = inputNode(tag)) i->setString(text);
			_disableTextDelegate = old;
		}
		void setInputTouch(int tag, bool on)
		{
			if (GDTextInput* i = inputNode(tag)) i->setTouchEnabled(on);
		}
	};

	// The popups older than createValueControl (Shake, Pulse, Opacity, Random ...): each keeps its own inputs, sliders and members
	// and overrides textChanged. Their shared idioms, as the exe repeats them inline.
	class LegacyPopup : public Popup
	{
	protected:
		static constexpr float kMixed = -99999.f;   // DAT_1408360cc
		struct Row
		{
			GDTextInput* input = nullptr;
			Slider* slider = nullptr;
		};
		// the label at pos (anchor 1, 0.5, 0.7), the box 70 x 30 at pos + (45, 0), the input 50 x 40 on it, the slider at pos + (0, -32)
		Row row(int tag, const std::string& label, Vec2 pos, bool mixed, int maxChars, const char* chars, std::function<void(float)> onSlider)
		{
			auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), label);
			l->setScale(0.7f);
			l->setPosition(pos);
			l->setAnchorPoint(Vec2(1.f, 0.5f));
			_mainLayer->addChild(l);
			auto* box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({70.f, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(pos + Vec2(45.f, 0.f));
			Row r;
			r.input = input(tag, box->getPosition(), mixed, maxChars, chars);
			if (onSlider)
			{
				Slider* s = Slider::create([onSlider](SliderThumb* t) { onSlider(t->getValue()); }, 0.8f);
				s->setBarVisibility(false);
				_mainLayer->addChild(s);
				s->setPosition(pos + Vec2(0.f, -32.f));
				r.slider = s;
			}
			return r;
		}
		// the input of a row: 0.6 / 200, the field hidden, +0x1a8 set
		GDTextInput* input(int tag, Vec2 pos, bool mixed, int maxChars, const char* chars, float width = 50.f, float height = 40.f)
		{
			auto* i = GDTextInput::create(width, height, mixed ? "Mixed" : "Num", "bigFont.fnt");
			_mainLayer->addChild(i, 0x14);
			i->setPosition(pos);
			i->setMaxLabelScale(0.6f);
			i->setMaxLabelWidth(200.f);
			i->setCharLimit(maxChars);
			i->setAllowedChars(chars);
			i->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
			i->setLabelPlaceholderScale(0.5f);
			i->setClearZeroOnFocus(true);
			i->setTag(tag);
			i->onClosed = [this, tag](GDTextInput*) { onOwnTextTag(tag); };
			i->onTextChanged = [this, tag](GDTextInput*) { onOwnTextTag(tag); };
			keepInput(tag, i);
			return i;
		}
		void onOwnTextTag(int tag)
		{
			if (_disableTextDelegate) return;
			if (GDTextInput* i = inputNode(tag)) onOwnText(tag, i);
		}
		void setText(GDTextInput* i, const std::string& text)
		{
			_disableTextDelegate = true;
			i->setString(text);
			_disableTextDelegate = false;
		}
		// updateDurLabel and friends: "Mixed", else %i for a whole number unless `decimals`, else %.02f
		void setNumber(GDTextInput* i, float v, bool decimals, const char* format = "%.02f")
		{
			char b[64];
			if (v == kMixed) std::snprintf(b, sizeof b, "Mixed");
			else if (!decimals && v - (float)(int)v == 0.f) std::snprintf(b, sizeof b, "%i", (int)v);
			else std::snprintf(b, sizeof b, format, (double)v);
			setText(i, b);
		}
		void setInt(GDTextInput* i, int v)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%i", v);
			setText(i, b);
		}
		// atof + the %.02f round trip of CCString::floatValue
		static float textFloat(GDTextInput* i, const char* format = "%.02f")
		{
			char b[64];
			std::snprintf(b, sizeof b, format, (double)(float)std::atof(i->getString().c_str()));
			return (float)std::atof(b);
		}
		template <class T>
		void setAll(int off, T v)
		{
			for (EdObj* o : targets()) o->gd->template f<T>(off) = v;
		}
		// determineStartValues: the first object's value, 0 as soon as two differ
		template <class T>
		T common(int off, T unset = (T)-1)
		{
			T v = unset;
			for (EdObj* o : targets())
			{
				const T x = o->gd->template f<T>(off);
				if (v == unset) v = x;
				else if (v != x) v = (T)0;
			}
			return v;
		}
		// the bool variant: true while every object has it
		bool allOn(int off)
		{
			bool on = true;
			for (EdObj* o : targets())
				if (!o->gd->template f<uint8_t>(off)) on = false;
			return on;
		}
		// the float variant of Shake / Opacity ...: the value unless two differ, then `fallback`
		float commonFloat(int off, float fallback)
		{
			float v = kMixed;
			for (EdObj* o : targets())
			{
				const float x = o->gd->template f<float>(off);
				if (v != kMixed && v != x) return fallback;
				v = x;
			}
			return v == kMixed ? fallback : v;
		}
		void setGroup(int& value, int off, GDTextInput* i)   // the group inputs: clamped to 0..9999, then the label
		{
			value = std::clamp(std::atoi(i->getString().c_str()), 0, 9999);
			setAll<int>(off, value);
			updateEditorLabel();
		}
		// SetupTriggerPopup::createToggleButton 0x60bfd0
		MenuItemToggler* toggleButton(const std::string& text, std::function<void(MenuItemToggler*)> cb, bool on, Vec2 pos)
		{
			return createToggleButton(text, std::move(cb), on, _buttonMenu, pos, _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
		}
		// a title that is not addTitle's
		Label* title(const char* text, const char* font, float scale, float top)
		{
			auto* l = Label::createWithBMFont(GameToolbox::getTextureString(font), text);
			_mainLayer->addChild(l);
			l->setScale(scale);
			const Vec2 c = centre();
			l->setPosition(Vec2(c.x, (_height * 0.5f + c.y) - top));
			return l;
		}
	};

	template <class T>
	bool run(T* p, EdObj* obj, const std::vector<EdObj*>& objs)
	{
		if (!p->init(obj, objs))
		{
			delete p;
			return false;
		}
		p->autorelease();
		p->show();
		return true;
	}
}
