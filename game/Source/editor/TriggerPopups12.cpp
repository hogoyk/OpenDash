// GD 2.2091's trigger popups, twelfth batch: the enter effects (SetupEnterEffectPopup). As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <cmath>
#include <string>

#include "ColorSetupPopups.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// init 0x5b33f0: the custom enter effects 3017-3021 and Stop Enter Effect 3023
	class SetupEnterEffectPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			_id = id;
			const Vec2 c = centre();
			begin();
			determineEnterValues();
			addCloseButton("OK");
			createMultiTriggerItemsDefaultHorizontal();
			const Vec2 top(c.x, c.y + 95.f);
			if (id != 0xbcf)
			{
				vc(0xde, "Length", top + Vec2(-75.f, 0.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
				vc(0xdf, "+-", top + Vec2(75.f, 0.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
				vc(0xdc, "Offset", top + Vec2(-75.f, -25.f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
				vc(0xdd, "+-", top + Vec2(75.f, -25.f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			}
			switch (id)
			{
			case 0xbc9:
				addTitle("Move Enter Effect");
				addHelpButton("Help", "Creates a custom <cg>move enter effect</c>.\n<cy>Length</c> is how far from the border it is applied.\n<cl>Enter Channel</c> lets you specify specific objects.\n<cp>Effect ID</c> lets you reference this effect later.\n<cr>MoveDist</c> is the distance the objects move.\n<co>MoveAngle</c> is the angle objects move with.\n<ca>XY Mode</c> lets you set X and Y values separately.", 1.0f);
				vc(0xda, "MoveDist", top + Vec2(-75.f, -50.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 1, 1, 2, false);
				vc(0xdb, "+-", top + Vec2(75.f, -50.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 1, 1, 2, false);
				vc(0xe7, "MoveAngle", top + Vec2(-75.f, -75.f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 1, 1, 2, false);
				vc(0xe8, "+-", top + Vec2(75.f, -75.f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 1, 1, 2, false);
				createToggleValueControl(0xf1, "XY\nMode", Vec2((c.x + _width * 0.5f) - 58.0f, (c.y + _height * 0.5f) - 20.0f), false, 0, 0, 1.0f);
				vc(0xed, "MoveX", top + Vec2(-75.f, -50.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 2, 1, 2, false);
				vc(0xee, "+-", top + Vec2(75.f, -50.f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 2, 1, 2, false);
				vc(0xef, "MoveY", top + Vec2(-75.f, -75.f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 2, 1, 2, false);
				vc(0xf0, "+-", top + Vec2(75.f, -75.f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 2, 1, 2, false);
				break;
			case 0xbca:
				addTitle("Rotate Enter Effect");
				addHelpButton("Help", "Creates a custom <cg>rotate enter effect</c>.\n<cy>Length</c> is how far from the border it is applied.\n<cl>Enter Channel</c> lets you specify specific objects.\n<cp>Effect ID</c> lets you reference this effect later.\n<cr>Rotation</c> sets how many degrees to rotate. Positive values are clockwise, while negative are counterclockwise.", 1.0f);
				vc(0x10e, "Rotation", top + Vec2(-75.f, -50.f), 0.65f, false, 2, 6, false, -360.0f, 360.0f, 0, 0, 1, 2, false);
				vc(0x10f, "+-", top + Vec2(75.f, -50.f), 0.65f, false, 2, 6, false, 0.0f, 180.0f, 0, 0, 1, 2, false);
				break;
			case 0xbcb:
				addTitle("Scale Enter Effect");
				addHelpButton("Help", "Creates a custom <cg>scale enter effect</c>.\n<cy>Length</c> is how far from the border it is applied.\n<cl>Enter Channel</c> lets you specify specific objects.\n<cp>Effect ID</c> lets you reference this effect later.\n<cr>ScaleX and ScaleY</c> is the size to scale to for each axis.", 1.0f);
				vc(0xe9, "ScaleX", top + Vec2(-75.f, -50.f), 0.65f, false, 1, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
				vc(0xea, "+-", top + Vec2(75.f, -50.f), 0.65f, false, 1, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
				vc(0xeb, "ScaleY", top + Vec2(-75.f, -75.f), 0.65f, false, 1, 6, false, 0.0f, 200.0f, 0, 0, 1, 2, false);
				vc(0xec, "+-", top + Vec2(75.f, -75.f), 0.65f, false, 1, 6, false, 0.0f, 200.0f, 0, 0, 1, 2, false);
				break;
			case 0xbcc:
				addTitle("Fade Enter Effect");
				addHelpButton("Help", "Creates a custom <cg>fade enter effect</c>.\n<cy>Length</c> is how far from the border it is applied.\n<cl>Enter Channel</c> lets you specify specific objects.\n<cp>Effect ID</c> lets you reference this effect later.\n<cr>Opacity</c> is how much the objects fade near the edges of the screen.", 1.0f);
				vc(0x113, "Opacity", top + Vec2(-75.f, -50.f), 0.65f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 2, false);
				break;
			case 0xbcd:
			{
				addTitle("Tint Enter Effect");
				addHelpButton("Help", "Creates a custom <cg>tint enter effect</c>.\n<cy>Length</c> is how far from the border it is applied.\n<cl>Enter Channel</c> lets you specify specific objects.\n<cp>Effect ID</c> lets you reference this effect later.\n<cr>Color Channel</c> is the reference to tint objects with.\n<co>%</c> is how strong the tint is.\n<ca>Main and Secondary Only</c> does tinting only for base or detail colors respectively.\n<cj>HSV</c> lets you tint the original color channel. ", 1.0f);
				vc(0x104, "Color Channel:", top + Vec2(-100.f, -75.f), 0.65f, true, 3, 6, true, 0.0f, 100.0f, 0, 1, 0, 2, false);
				vc(0x109, "Tint", top + Vec2(75.f, -75.f), 0.65f, false, 1, 6, false, 0.0f, 1.0f, 0, 1, 1, 2, false);
				createToggleValueControl(0x41, "Main\nOnly", top + Vec2(150.f, -107.5f), false, 0, 0, 1.0f);
				createToggleValueControl(0x42, "Sec\nOnly", top + Vec2(150.f, -137.5f), false, 0, 0, 1.0f);
				createToggleValueControl(0x116, "HSV", top + Vec2(150.f, -167.5f), false, 0, 0, 1.0f);
				_hsvButton = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_hsvBtn_001.png"), [this](Node*) { onHSV(); });
				_buttonMenu->addChild(_hsvButton);
				_hsvButton->setPosition(_buttonMenu->convertToNodeSpace(top + Vec2(0.f, -75.f)));
				groupItems(2).push_back(_hsvButton);
				pageItems(0).push_back(_hsvButton);
				updateHSVButton();
				break;
			}
			case 0xbcf:
				addTitle("Stop Enter Effect");
				addHelpButton("Help", "<cg>Stops</c> an enter effect using its <cy>Enter Channel</c> or <cl>Effect ID</c>.", 1.0f);
				break;
			}
			if (id != 0xbcf) createCustomEasingControls("Easing", top + Vec2(-95.f, -154.f), 0.7f, 0xf2, 0xf3, 0, 0);
			createIDNameInput(8, 0x158, "Enter Channel:", top + Vec2(-100.f, -125.f), 0.7f, 6, 0, 0, false);
			vc(0xe1, "EffectID:", top + Vec2(60.f, -125.f), 0.7f, true, 3, 6, true, 0.0f, 100.0f, 1, 0, 0, 2, false);
			// 0x5b59c0: the next free effect id
			auto* plusSprite = Sprite::createWithSpriteFrameName("GJ_plus2Btn_001.png");
			plusSprite->setScale(0.8f);
			auto* plus = MenuItemSpriteExtra::create(plusSprite, [this](Node*) { updateValue(0xe1, (float)nextFreeID(5)); });
			_buttonMenu->addChild(plus);
			plus->setPosition(_buttonMenu->convertToNodeSpace(top + Vec2(105.f, -102.f)));
			const Vec2 low(c.x + 60.f, (c.y - _height * 0.5f) + 20.f);
			Label* out = nullptr;
			_enter = createToggleButton("Enter\nOnly", [this](MenuItemToggler* t) { onEnterType(t); }, _enterType == 1, _buttonMenu, low + Vec2(0.f, 30.f), _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &out);
			_exit = createToggleButton("Exit\nOnly", [this](MenuItemToggler* t) { onEnterType(t); }, _enterType == 2, _buttonMenu, low, _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &out);
			_enter->_dontToggle = true;
			_enter->setTag(1);
			_exit->_dontToggle = true;
			_exit->setTag(2);
			updateDefaultTriggerValues();
			if (id == 0xbc9)
			{
				if (hasStoredValue(0xf1)) onValueChanged(0xf1, storedValue(0xf1) != 0.f ? 1.f : 0.f);
				else
				{
					toggleGroup(1, false);
					toggleGroup(2, false);
				}
			}
			else if (id == 0xbcd)
			{
				toggleGroup(1, getValue(0x116) == 0.f);
				toggleGroup(2, getValue(0x116) != 0.f);
			}
			_disableTextDelegate = false;
			return true;
		}

	protected:
		// the vtable shares SetupAreaMoveTriggerPopup's 0x5a56c0 / 0x5a5690 / 0x5a5630 / 0x5a5660: these tags are in units of 3
		static bool thirds(int tag)
		{
			switch (tag)
			{
			case 0xda: case 0xdb: case 0xdc: case 0xdd: case 0xde: case 0xdf:
			case 0xed: case 0xee: case 0xef: case 0xf0: case 0xfc: case 0xfd:
				return true;
			}
			return false;
		}
		float inputToValue(int tag, float v) override { return thirds(tag) ? v * 3.f : v; }
		float valueToInput(int tag, float v) override { return thirds(tag) ? v / 3.f : v; }
		float sliderToValue(int tag, float v) override
		{
			const float r = Popup::sliderToValue(tag, v);
			return thirds(tag) ? std::floor(r) * 3.f : r;
		}
		float valueToSlider(int tag, float v) override { return Popup::valueToSlider(tag, thirds(tag) ? v / 3.f : v); }

		// valueDidChange 0x5b5870
		void onValueChanged(int tag, float value) override
		{
			switch (tag)
			{
			case 0x41:
				if (value != 0.f) clearValue(0x42);
				break;
			case 0x42:
				if (value != 0.f) clearValue(0x41);
				break;
			case 0xf1:
			case 0x116:
				toggleGroup(1, value == 0.f);
				toggleGroup(2, value != 0.f);
				break;
			}
		}

	private:
		struct Hsv { float h = 0.f, s = 1.f, v = 1.f; uint8_t absS = 0, absV = 0; };
		// determineStartValues 0x5b56a0: the common enter type (+0x740); for Tint the common HSV (+0x65c), h = -0.001 when they differ
		void determineEnterValues()
		{
			_enterType = -1;
			_hsv = Hsv{};
			bool first = true, mixed = _id != 0xbcd;
			for (EdObj* e : targets())
			{
				const gdobj::GDObj& g = *e->gd;
				const int t = g.f<int>(0x740);
				if (_enterType < 0) _enterType = t;
				else if (_enterType != t) _enterType = 0;
				if (mixed) continue;
				const Hsv v{g.f<float>(0x65c), g.f<float>(0x660), g.f<float>(0x664), g.f<uint8_t>(0x668), g.f<uint8_t>(0x669)};
				if (first) _hsv = v;
				else if (_hsv.h != v.h || _hsv.s != v.s || _hsv.v != v.v || _hsv.absS != v.absS || _hsv.absV != v.absV)
				{
					_hsv = Hsv{-0.001f, 0.f, 0.f, 0, 0};
					mixed = true;
				}
				first = false;
			}
		}
		// 0x5b5b40
		void onEnterType(MenuItemToggler* sender)
		{
			_enterType = sender->getTag() == _enterType ? 0 : sender->getTag();
			_enter->toggle(_enterType == 1);
			_exit->toggle(_enterType == 2);
			for (EdObj* o : targets()) o->gd->f<int>(0x740) = _enterType;
		}
		// 0x5b5c30
		void onHSV()
		{
			showHSVWidgetPopup(_hsv.h, _hsv.s, _hsv.v, _hsv.absS != 0, _hsv.absV != 0, Color32(255, 255, 255, 255), "Set HSV", [this](float h, float s, float v, bool absS, bool absV) {
				_hsv = Hsv{h, s, v, (uint8_t)absS, (uint8_t)absV};   // hsvPopupClosed 0x5b5cd0
				_hsvChanged = true;
				updateHSVButton();
			});
		}
		// 0x5b5cf0
		void updateHSVButton()
		{
			const bool plain = _hsv.h == 0.f && _hsv.s == 1.f && _hsv.v == 1.f && _hsv.absS == 0 && _hsv.absV == 0;
			if (auto* s = dynamic_cast<Sprite*>(_hsvButton->m_pSprite)) s->setSpriteFrame(plain ? "GJ_hsvBtn_001.png" : "GJ_hsv2Btn_001.png");
		}
		// 0x5b5dd0
		void onClose() override
		{
			if (_id == 0xbcd && _hsvChanged)
				for (EdObj* o : targets())
				{
					gdobj::GDObj& g = *o->gd;
					g.f<float>(0x65c) = _hsv.h;
					g.f<float>(0x660) = _hsv.s;
					g.f<float>(0x664) = _hsv.v;
					g.f<uint8_t>(0x668) = _hsv.absS;
					g.f<uint8_t>(0x669) = _hsv.absV;
				}
			Popup::onClose();
		}

		int _id = 0;                           // +0x3f0
		MenuItemToggler* _enter = nullptr;     // +0x3f8
		MenuItemToggler* _exit = nullptr;      // +0x400
		int _enterType = -1;                   // +0x408
		MenuItemSpriteExtra* _hsvButton = nullptr;   // +0x410
		Hsv _hsv;                              // +0x418
		bool _hsvChanged = false;              // +0x428
	};
}

bool showTriggerPopup12(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	if ((unsigned)(id - 0xbc9) <= 4u || id == 0xbcf)
	{
		auto* p = new SetupEnterEffectPopup();
		if (!p->init(obj, objs, id))
		{
			delete p;
			return false;
		}
		p->autorelease();
		p->show();
		return true;
	}
	return false;
}
