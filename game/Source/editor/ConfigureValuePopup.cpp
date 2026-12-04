// GD 2.2091's ConfigureValuePopup (create 0x131960, init 0x131b40)
#include "ConfigureValuePopup.h"

#include <cstdio>
#include <cstdlib>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "Slider.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
	constexpr float kMixed = -9999.f;   // DAT_1408360bc

	float clamp01(float v)
	{
		float a = 1.f;
		if (v <= 1.f) a = v;
		float b = 0.f;
		if (0.f <= a) b = a;
		return b;
	}

	class ConfigureValuePopup : public PopupLayer
	{
	public:
		bool initValue(const std::string& title, float value, float minValue, float maxValue, int mode, const std::string& help, int tag,
					   std::function<void(int, float)> closed)
		{
			if (!PopupLayer::init()) return false;
			setOpacity(200);
			_mode = mode;
			_value = value;
			_min = minValue;
			_max = maxValue;
			_tag = tag;
			_closed = std::move(closed);
			_noElasticity = true;   // (+0x254 of this class: FLAlertLayer's flag)
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 c(win.width * 0.5f, win.height * 0.5f);
			auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			bg->setContentSize({260.f, 200.f});
			_mainLayer->addChild(bg, -1);
			bg->setPosition(c);
			auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title.empty() ? "No Title" : title);
			label->setPosition(Vec2(c.x, (c.y + 100.f) - 23.f));
			_mainLayer->addChild(label);
			auto* menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu);
			auto* ok = MenuItemSpriteExtra::create(ButtonSprite::create("OK", 90, 0.f, 1.f), [this](Node*) { onClose(); });
			menu->addChild(ok);
			menu->setPosition(Vec2(c.x, (c.y - 100.f) + 25.f));
			if (!help.empty())
			{
				auto* b = InfoAlertButton::create(title + " Help", help, 1.f);
				menu->addChild(b);
				b->setPosition(menu->convertToNodeSpace(Vec2((c.x + 130.f) - 18.f, (c.y + 100.f) - 18.f)));
			}
			const Vec2 boxAt(c.x, c.y + 20.f);
			auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({70.f, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(boxAt);
			_input = GDTextInput::create(60.f, 30.f, _value == kMixed ? "Mixed" : "Num", "bigFont.fnt");
			_mainLayer->addChild(_input, 0x14);
			_input->setPosition(boxAt);
			_input->setMaxLabelScale(0.6f);
			_input->setMaxLabelWidth(200.f);
			_input->setCharLimit(5);
			_input->setAllowedChars(_mode == 1 ? "0123456789" : "0123456789.");
			_input->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
			_input->setLabelPlaceholderScale(0.5f);
			_input->onTextChanged = [this](GDTextInput*) { textChanged(); };
			if (_mode == 0)
			{
				_slider = Slider::create([this](SliderThumb* t) { sliderChanged(t); }, "slidergroove.png", "sliderthumb.png", "sliderthumbsel.png", 0.8f);
				_slider->setBarVisibility(false);
				_mainLayer->addChild(_slider);
				_slider->setPosition(boxAt + Vec2(0.f, -40.f));
				float at = 0.5f;
				if (_value != kMixed) at = clamp01((_value - _min) / (_max - _min));
				_slider->setValue(at);
			}
			else
			{
				auto arrow = [&](bool flip, float dx, int t) {
					auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
					s->setFlippedX(flip);
					s->setScale(0.7f);
					auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onArrow(n->getTag()); });
					fitItemToScaledSprite(b);
					menu->addChild(b);
					b->setPosition(menu->convertToNodeSpace(boxAt + Vec2(dx, 0.f)));
					b->setSizeMult(1.4f);
					b->setTag(t);
				};
				arrow(false, -65.f, 0);
				arrow(true, 65.f, 1);
			}
			updateTextInputLabel();
			return true;
		}

		void onKeyBack() override { onClose(); }   // keyBackClicked 0x132b00

	private:
		void sliderChanged(SliderThumb* t)
		{
			_changed = true;
			_value = (_max - _min) * t->getValue() + _min;
			updateTextInputLabel();
		}
		void onArrow(int tag)
		{
			_changed = true;
			const float v = tag == 0 ? _value - 1.f : _value + 1.f;
			float a = _min;
			if (_min <= v) a = v;
			float b = _max;
			if (a <= _max) b = a;
			_value = b;
			updateTextInputLabel();
		}
		void updateTextInputLabel()
		{
			_updating = true;
			char b[32];
			if (_mode == 1) std::snprintf(b, sizeof b, "%i", (int)_value);
			else std::snprintf(b, sizeof b, "%.02f", (double)_value);
			_input->setString(b);
			_updating = false;
		}
		void textChanged()
		{
			if (_updating) return;
			_changed = true;
			float v;
			if (_mode == 1)
			{
				_value = (float)std::atoi(_input->getString().c_str());
				float a = _min;
				if (_min <= _value) a = _value;
				v = _max;
				if (a <= _max) v = a;
			}
			else
			{
				char b[64];
				std::snprintf(b, sizeof b, "%.02f", (double)(float)std::atof(_input->getString().c_str()));
				v = (float)std::atof(b);
			}
			_value = v;
			if (_slider) _slider->setValue(clamp01((v - _min) / (_max - _min)));
		}
		void onClose()
		{
			_input->detach();
			if (_changed && _closed) _closed(_tag, _value);
			close();
		}

		int _mode = 0, _tag = 0;
		float _value = 0.f, _min = 0.f, _max = 0.f;
		bool _changed = false, _updating = false;
		GDTextInput* _input = nullptr;
		Slider* _slider = nullptr;
		std::function<void(int, float)> _closed;
	};
}

void showConfigureValuePopup(const std::string& title, float value, float minValue, float maxValue, int mode, const std::string& help, int tag,
							 std::function<void(int, float)> closed)
{
	auto* p = new ConfigureValuePopup();
	if (!p->initValue(title, value, minValue, maxValue, mode, help, tag, std::move(closed)))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}
