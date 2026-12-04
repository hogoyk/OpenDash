// GD 2.2091's trigger popups, fourth batch: the Area family. As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "ButtonSprite.h"
#include "ColorSetupPopups.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// SetupAreaMoveTriggerPopup's shared half: everything but the first page's own controls
	class AreaPopup : public Popup
	{
	protected:
		// FUN_1405a55d0: these are in units of 3 in the trigger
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

		// updateDefaultTriggerValues 0x5a5040
		void afterDefaultValues() override
		{
			updateEnterTargetIDState();
			toggleGroup(99, getValue(0x106) == 0.f);
		}
		// 0x5a5510
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0xf1)
			{
				toggleGroup(1, value == 0.f);
				toggleGroup(2, value != 0.f);
			}
			else if (tag == 0x105)
				toggleGroup(9, value != 0.f);
		}

		// 0x5a39c0
		void addAreaDefaultControls(int id)
		{
			const Vec2 c = centre();
			const float top = c.y + 95.f;
			vc(0xfc, "OffsetY", Vec2(c.x - 75.f, top), 0.65f, false, 2, 6, false, 0.f, 100.f, 1, 0x63, 1, 2, false);
			vc(0xfd, "+-", Vec2(c.x + 75.f, top), 0.65f, false, 2, 6, false, 0.f, 100.f, 1, 0x63, 1, 2, false);
			createIDNameInput(5, 0xe1, "EffectID:", Vec2(c.x + 85.f, top - 50.f), 0.65f, 6, 0, 1, false);
			createIDNameInput(1, 0x33, "Target Group ID:", Vec2(c.x + 85.f, top - 100.f), 0.65f, 6, 0, 1, false);
			createIDNameInput(1, 0x47, "Center Group ID:", Vec2(c.x + 85.f, top - 150.f), 0.65f, 6, 0, 1, false);
			vc(0x155, "Priority:", Vec2(c.x + 85.f, top - 200.f), 0.65f, true, 2, 6, true, 0.f, 100.f, 1, 0, 0, 2, false);
			vc(0x107, "ModFront", Vec2(c.x - 75.f, top - 25.f), 0.65f, false, 1, 6, false, 0.f, 10.f, 1, 0, 1, 2, false);
			vc(0x108, "ModBack", Vec2(c.x - 75.f, top - 50.f), 0.65f, false, 1, 6, false, 0.f, 10.f, 1, 0, 1, 2, false);
			vc(0x11a, "Deadzone", Vec2(c.x - 75.f, top - 75.f), 0.65f, false, 1, 6, false, 0.f, 1.f, 1, 0, 1, 2, false);
			const Vec2 specials = Vec2(c.x, top) + Vec2(170.f, 40.f);
			static const char* const kNames[12] = {"", "P1", "P2", "C", "BL", "CL", "TL", "BC", "TC", "BR", "CR", "TR"};
			for (int i = 1; i <= 11; i++)
			{
				Label* out = nullptr;
				auto* t = createToggleButton(kNames[i], [this](MenuItemToggler* s) { onSpecialTarget(s); }, false, _buttonMenu, specials + Vec2(0.f, (float)i * -23.f), _mainLayer,
											 0.6f, 0.35f, 110.f, Vec2(6.f, 0.f), "bigFont.fnt", false, &out);
				t->_dontToggle = true;
				t->setTag(-i);
				pageItems(1).push_back(t);
				if (out) pageItems(1).push_back(out);
				_specials.push_back(t);
			}
			const Vec2 low((c.x - _width * 0.5f) + 20.f, ((c.y - _height * 0.5f) + 20.f) + 30.f);
			createToggleValueControl(0x118, "Ignore\nGParent", low + Vec2(90.f, 0.f), false, 1, 0, 1.f);
			createToggleValueControl(0x119, "Ignore\nLinked", low, false, 1, 0, 1.f);
			createToggleValueControl(0x21b, "DE\nAP", low + Vec2(180.f, 20.f), false, 1, 0, 1.f);
			if (id == 0xbbe || id == 0xbbf || id == 0xbc0)
			{
				createCustomEasingControls("Easing", Vec2(c.x, top) + Vec2(-95.f, -150.f), 0.7f, 0xf2, 0xf3, 0, 0);
				createToggleValueControl(0x105, "Ease\nOut", Vec2(c.x + 50.f, (c.y - _height * 0.5f) + 20.f), false, 0, 0, 1.f);
				createCustomEasingControls("Easing2", Vec2(c.x, top) + Vec2(95.f, -150.f), 0.7f, 0xf8, 0xf9, 0, 9);
				toggleGroup(9, getValue(0x105) != 0.f);
			}
			const int mode = (int)getValue(0x106);
			const float inward = getValue(0x114), twoWay = getValue(0x11b);
			static const struct { const char* frame; float rotation; } kModes[10] = {
				{"edit_areaModeBtn04_001.png", 0.f}, {"edit_areaModeBtn05_001.png", 0.f}, {"edit_areaModeBtn01_001.png", 0.f}, {"edit_areaModeBtn02_001.png", 0.f},
				{"edit_areaModeBtn03_001.png", 0.f}, {"edit_areaModeBtn03b_001.png", 0.f}, {"edit_areaModeBtn01_001.png", 90.f}, {"edit_areaModeBtn02_001.png", 90.f},
				{"edit_areaModeBtn03b_001.png", -90.f}, {"edit_areaModeBtn03_001.png", -90.f}};
			for (int a = 0; a < 10; a++)
			{
				auto* top_ = Sprite::createWithSpriteFrameName(kModes[a].frame);
				top_->setRotation(kModes[a].rotation);
				const bool on = mode == modeOf(a) && (inward != 0.f) == inwardOf(a) && (twoWay != 0.f) == twoWayOf(a);
				auto* sprite = ButtonSprite::create(top_, 0x20, 0, 32.f, 1.f, true, GameToolbox::getTextureString(on ? "GJ_button_02.png" : "GJ_button_04.png"), true);
				auto* item = MenuItemSpriteExtra::create(sprite, [this](Node* n) { onMode(n->getTag()); });
				item->setTag(a);
				pageItems(1).push_back(item);
				_modes.push_back({item, sprite});
				top_->setScale(1.8f);
				top_->setPosition(Vec2(item->getContentSize().width * 0.5f, item->getContentSize().height * 0.5f));
				item->useGDItemScale();
				item->m_fUnselectedScale = 0.5f;
				item->m_fSelectedScale = 0.5f * item->m_fScaleMult;
				item->setScale(0.5f);
				_buttonMenu->addChild(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(Vec2((float)(a % 5) * 25.f + (c.x - _width * 0.5f) + 50.f, (c.y - 20.f) + (a < 5 ? 0.f : -25.f))));
			}
		}

	private:
		static int modeOf(int a) { return (unsigned)(a - 2) < 4u ? 1 : a < 2 ? 0 : 2; }
		static bool inwardOf(int a) { return a == 1 || (a < 9 && ((0x1a8u >> a) & 1)); }
		static bool twoWayOf(int a) { return (((unsigned)(a - 2)) & 0xfffffffau) == 0; }

		// 0x5a53b0
		void onMode(int tag)
		{
			const int mode = modeOf(tag);
			toggleGroup(99, mode == 0);
			valueChanged(0x106, (float)mode);
			valueChanged(0x114, inwardOf(tag) ? 1.f : 0.f);
			valueChanged(0x11b, twoWayOf(tag) ? 1.f : 0.f);
			for (auto& [item, sprite] : _modes) sprite->updateBGImage(GameToolbox::getTextureString(item->getTag() == tag ? "GJ_button_02.png" : "GJ_button_04.png"));
		}
		// 0x5a5090
		void onSpecialTarget(MenuItemToggler* sender)
		{
			const int tag = sender->getTag();
			const int v = (int)getValue(0x21a) != tag ? tag : 0;
			setStoredValue(0x21a, (float)v);
			valueChanged(0x21a, (float)v);
			updateEnterTargetIDState();
		}
		// 0x5a5130
		void updateEnterTargetIDState()
		{
			const int special = (int)getValue(0x21a);
			const int v = special == 0 ? (int)getValue(0x47) : special;
			for (MenuItemToggler* t : _specials) t->toggle(t->getTag() == v);
			static const char* const kNames[12] = {"NA", "P1", "P2", "C", "BL", "CL", "TL", "BC", "TC", "BR", "CR", "TR"};
			setInputText(0x47, v < 0 ? (-v <= 11 ? kNames[-v] : "NA") : std::to_string(v));
		}

		std::vector<MenuItemToggler*> _specials;                            // +0x3f0
		std::vector<std::pair<MenuItemSpriteExtra*, ButtonSprite*>> _modes;  // +0x3e8
	};


	// 0x5a2b20
	class SetupAreaMoveTriggerPopup : public AreaPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Area Move Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Moves objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area move depending on how close they are to the center.\n<cp>DEAP</c>: Dont Edit Area Parent.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xda, "MoveDist", Vec2(c.x - 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 1, 1, 2, false);
			vc(0xdb, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 1, 1, 2, false);
			vc(0xe7, "MoveAngle", Vec2(c.x - 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 2, 6, false, -180.0f, 180.0f, 0, 1, 1, 2, false);
			vc(0xe8, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 2, 6, false, 0.0f, 360.0f, 0, 1, 1, 2, false);
			createToggleValueControl(0xf1, "XY\nMode", Vec2(((c.x+_width * 0.5f)-58.0f), ((c.y+_height * 0.5f)-20.0f)), false, 0, 0, 1.0f);
			vc(0x120, "RFade", Vec2(c.x + 75.0f, (c.y+95.0f) - 100.0f), 0.65f, false, 1, 6, false, 0.0f, 60.0f, 0, 1, 1, 2, false);
			createToggleValueControl(0x11f, "Relative", Vec2(c.x - 91.0f, (c.y+95.0f) - 110.0f), false, 0, 1, 1.0f);
			vc(0xed, "MoveX", Vec2(c.x - 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 2, 1, 2, false);
			vc(0xee, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 2, 1, 2, false);
			vc(0xef, "MoveY", Vec2(c.x - 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 2, 1, 2, false);
			vc(0xf0, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 2, 6, false, 0.0f, 200.0f, 0, 2, 1, 2, false);
			addAreaDefaultControls(0xbbe);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			onValueChanged(0xf1, getValue(0xf1));
			return true;
		}
	};

	// 0x5a5fb0
	class SetupAreaRotateTriggerPopup : public AreaPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Area Rotate Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Rotates objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area rotate depending on how close they are to the center.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0x10e, "Rotation", Vec2(c.x - 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 1, 6, false, -360.0f, 360.0f, 0, 0, 1, 2, false);
			vc(0x10f, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 1, 6, false, 0.0f, 180.0f, 0, 0, 1, 2, false);
			addAreaDefaultControls(0xbbf);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			return true;
		}
	};

	// 0x5a56f0
	class SetupAreaTransformTriggerPopup : public AreaPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Area Transform Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Scales objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area scale depending on how close they are to the center.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xe9, "ScaleX", Vec2(c.x - 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 1, 6, false, 0.0f, 4.0f, 0, 0, 1, 2, false);
			vc(0xea, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 1, 6, false, 0.0f, 4.0f, 0, 0, 1, 2, false);
			vc(0xeb, "ScaleY", Vec2(c.x - 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 1, 6, false, 0.0f, 4.0f, 0, 0, 1, 2, false);
			vc(0xec, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 1, 6, false, 0.0f, 4.0f, 0, 0, 1, 2, false);
			addAreaDefaultControls(0xbc0);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			return true;
		}
	};

	// 0x5a6710
	class SetupAreaFadeTriggerPopup : public AreaPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Area Fade Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Fades objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area fade depending on how close they are to the center.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0x11e, "From Opacity", Vec2(c.x - 75.0f, (c.y+95.0f) - 50.0f), 0.65f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 2, false);
			vc(0x113, "To Opacity", Vec2(c.x - 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 2, false);
			addAreaDefaultControls(0xbc1);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			return true;
		}
	};

	// The HSV half of the Tint popups: +0x400 button, +0x408 value (the object's +0x65c), +0x418 changed
	class AreaHSVPopup : public AreaPopup
	{
	protected:
		struct Hsv { float h = 0.f, s = 1.f, v = 1.f; uint8_t absS = 0, absV = 0; };
		// 0x5a7b60: the common value, h = -0.001 (0xba83126f) when the objects differ
		void determineHSV()
		{
			bool first = true;
			for (EdObj* o : targets())
			{
				const gdobj::GDObj& g = *o->gd;
				const Hsv v{g.f<float>(0x65c), g.f<float>(0x660), g.f<float>(0x664), g.f<uint8_t>(0x668), g.f<uint8_t>(0x669)};
				if (first) _hsv = v;
				else if (_hsv.h != v.h || _hsv.s != v.s || _hsv.v != v.v || _hsv.absS != v.absS || _hsv.absV != v.absV)
				{
					_hsv = Hsv{-0.001f, 0.f, 0.f, 0, 0};
					return;
				}
				first = false;
			}
		}
		void addHSVButton(Vec2 pos)
		{
			_hsvButton = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_hsvBtn_001.png"), [this](Node*) { onHSV(); });
			_buttonMenu->addChild(_hsvButton);
			_hsvButton->setPosition(_buttonMenu->convertToNodeSpace(pos));
		}
		// 0x5a7cf0
		void onHSV()
		{
			showHSVWidgetPopup(_hsv.h, _hsv.s, _hsv.v, _hsv.absS != 0, _hsv.absV != 0, Color32(255, 255, 255, 255), "Set HSV", [this](float h, float s, float v, bool absS, bool absV) {
				_hsv = Hsv{h, s, v, (uint8_t)absS, (uint8_t)absV};   // 0x5a7da0
				_hsvChanged = true;
				updateHSVButton();
			});
		}
		// 0x5a7dc0
		void updateHSVButton()
		{
			const bool plain = _hsv.h == 0.f && _hsv.s == 1.f && _hsv.v == 1.f && _hsv.absS == 0 && _hsv.absV == 0;
			if (auto* s = dynamic_cast<Sprite*>(_hsvButton->m_pSprite)) s->setSpriteFrame(plain ? "GJ_hsvBtn_001.png" : "GJ_hsv2Btn_001.png");
		}
		// 0x5a7ea0
		void onClose() override
		{
			if (_hsvChanged)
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
		MenuItemSpriteExtra* _hsvButton = nullptr;
		Hsv _hsv;
		bool _hsvChanged = false;
	};

	// 0x5a6f30
	class SetupAreaTintTriggerPopup : public AreaHSVPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			determineHSV();
			addTitle("Area Tint Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Tints objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area tint depending on how close they are to the center.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0x104, "Color Channel:", Vec2(c.x - 75.0f, (c.y+95.0f) - 75.0f), 0.65f, true, 3, 6, true, 0.0f, 100.0f, 0, 1, 0, 2, false);
			vc(0x109, "Tint", Vec2(c.x + 75.0f, (c.y+95.0f) - 75.0f), 0.65f, false, 1, 6, false, 0.0f, 1.0f, 0, 1, 1, 2, false);
			addHSVButton(Vec2(c.x, (c.y+95.0f) - 75.0f));
			groupItems(2).push_back(_hsvButton);
			pageItems(0).push_back(_hsvButton);
			updateHSVButton();
			createToggleValueControl(0x41, "Main\nOnly", Vec2(c.x - 140.0f, (c.y+95.0f) - 125.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x42, "Secondary\nOnly", Vec2(c.x - 20.0f, (c.y+95.0f) - 125.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x116, "HSV", Vec2(c.x + 100.0f, (c.y+95.0f) - 125.0f), false, 0, 0, 1.0f);
			addAreaDefaultControls(0xbc2);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			toggleGroup(1, getValue(0x116) == 0.f);
			toggleGroup(2, getValue(0x116) != 0.f);
			goToPage(0, false);
			return true;
		}
		// 0x5a79a0
		void onValueChanged(int tag, float value) override
		{
			switch (tag)
			{
			case 0xf1:
				toggleGroup(1, value == 0.f);
				toggleGroup(2, value != 0.f);
				break;
			case 0x105:
				toggleGroup(9, value != 0.f);
				break;
			case 0x41:
				if (value != 0.f) clearValue(0x42);
				break;
			case 0x42:
				if (value != 0.f) clearValue(0x41);
				break;
			case 0x116:
				toggleGroup(1, value == 0.f);
				toggleGroup(2, value != 0.f);
				break;
			}
		}
	};

	// 0x5a7f50: more than one kind of Area trigger selected
	class SetupAreaTriggerPopup : public AreaPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Area Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Alters objects using <cg>Target Group ID</c> within an area around <cy>Center Group ID</c>. The area can be specified by the arrow buttons and <cl>Length</c> (for size).\nYou can specify how much the objects in the area are altered depending on how close they are to the center.\nCheck the other pages for more settings.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0xde, "Length", Vec2(c.x - 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdf, "+-", Vec2(c.x + 75.0f, (c.y+95.0f)), 0.65f, false, 2, 6, false, 0.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdc, "Offset", Vec2(c.x - 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			vc(0xdd, "+-", Vec2(c.x + 75.0f, (c.y+95.0f) - 25.0f), 0.65f, false, 2, 6, false, -100.0f, 100.0f, 0, 0, 1, 2, false);
			addAreaDefaultControls(0);
			end();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			return true;
		}
	};

	// 0x5a8500: the Edit Area triggers 0xbc3 .. 0xbc7
	class SetupAreaAnimTriggerPopup : public AreaHSVPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			begin();
			determineHSV();
			addTitle("Area Anim Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Edits the properties of an <cg>Area</c> trigger.\nUse <cy>Group ID</c> or <cl>Effect ID</c> to link to the correct one.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			const Vec2 c = centre();
			const Vec2 b(c.x, c.y + 96.f);
			anim(0xde, "Length", b + Vec2(-90.f, 0.f), 2, 0.f, 100.f, 0);
			anim(0xdf, "+-", b + Vec2(90.f, 0.f), 2, 0.f, 100.f, 0);
			anim(0xdc, "Offset", b + Vec2(-90.f, -22.f), 2, -100.f, 100.f, 0);
			anim(0xdd, "+-", b + Vec2(90.f, -22.f), 2, -100.f, 100.f, 0);
			anim(0xfc, "OffsetY", b + Vec2(-90.f, -44.f), 2, -100.f, 100.f, 0);
			anim(0xfd, "+-", b + Vec2(90.f, -44.f), 2, -100.f, 100.f, 0);
			anim(0x107, "ModFront", b + Vec2(-90.f, -66.f), 1, 0.f, 10.f, 0);
			anim(0x108, "BK", b + Vec2(90.f, -66.f), 1, 0.f, 10.f, 0);
			vc(0xa, "Duration", b + Vec2(-90.f, -88.f), 0.6f, false, 1, 6, false, 0.f, 2.f, 0, 0, 1, 2, false);
			anim(0x11a, "DeadZ", b + Vec2(90.f, -88.f), 1, 0.f, 1.f, 0);
			createCustomEasingControls("Easing", b + Vec2(-112.f, -154.f), 0.7f, 0xf2, 0xf3, 0, 0);
			if (id == 0xbc3) createIDNameInput(1, 0x33, "GroupID", b + Vec2(90.f, -176.f), 0.6f, 6, 0, 1, true);
			else createIDNameInput(1, 0x33, "GroupID", b + Vec2(110.f, -176.f), 0.6f, 6, 0, 1, false);
			createToggleValueControl(0x163, "Use\nEID", Vec2(c.x + 60.f, (c.y - _height * 0.5f) + 20.f), false, 0, 0, 1.f);
			switch (id)
			{
			case 0xbc3:
				anim(0xda, "MoveDist", b + Vec2(-90.f, -110.f), 2, 0.f, 100.f, 1);
				anim(0xdb, "+-", b + Vec2(90.f, -110.f), 2, 0.f, 100.f, 1);
				anim(0xe7, "MoveAngle", b + Vec2(-90.f, -132.f), 2, 0.f, 200.f, 1);
				anim(0xe8, "+-", b + Vec2(90.f, -132.f), 2, 0.f, 200.f, 1);
				createToggleValueControl(0xf1, "XY\nMode", Vec2((c.x + _width * 0.5f) - 58.f, (c.y + _height * 0.5f) - 20.f), false, 0, 0, 1.f);
				anim(0x120, "RFade", b + Vec2(90.f, -154.f), 1, 0.f, 60.f, 1);
				anim(0xed, "MoveX", b + Vec2(-90.f, -110.f), 2, 0.f, 100.f, 2);
				anim(0xee, "+-", b + Vec2(90.f, -110.f), 2, 0.f, 100.f, 2);
				anim(0xef, "MoveY", b + Vec2(-90.f, -132.f), 2, 0.f, 200.f, 2);
				anim(0xf0, "+-", b + Vec2(90.f, -132.f), 2, 0.f, 200.f, 2);
				break;
			case 0xbc4:
				anim(0x10e, "Rotation", b + Vec2(-90.f, -110.f), 1, -360.f, 360.f, 0);
				anim(0x10f, "+-", b + Vec2(90.f, -110.f), 1, 0.f, 180.f, 0);
				break;
			case 0xbc5:
				anim(0xe9, "ScaleX", b + Vec2(-90.f, -110.f), 1, 0.f, 100.f, 0);
				anim(0xea, "+-", b + Vec2(90.f, -110.f), 1, 0.f, 100.f, 0);
				anim(0xeb, "ScaleY", b + Vec2(-90.f, -132.f), 1, 0.f, 200.f, 0);
				anim(0xec, "+-", b + Vec2(90.f, -132.f), 1, 0.f, 200.f, 0);
				break;
			case 0xbc6:
				anim(0x113, "Opacity", b + Vec2(-90.f, -110.f), 1, 0.f, 1.f, 0);
				break;
			case 0xbc7:
				anim(0x109, "Tint %", b + Vec2(-90.f, -110.f), 1, 0.f, 1.f, 1);
				addHSVButton(b + Vec2(75.f, -120.f));
				updateHSVButton();
				createToggleValueControl(0x116, "Edit\nHSV", b + Vec2(125.f, -120.f), false, 0, 0, 1.f);
				break;
			}
			end();
			if (id == 0xbc3)
			{
				if (hasStoredValue(0xf1)) onValueChanged(0xf1, storedValue(0xf1));
				else
				{
					toggleGroup(1, false);
					toggleGroup(2, false);
				}
			}
			return true;
		}
		// 0x5aa100
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0xf1)
			{
				toggleGroup(1, value == 0.f);
				toggleGroup(2, value != 0.f);
			}
			else if (tag == 0x163) updateTargetIDLabel();
		}

	protected:
		// 0x5a9f30
		void afterDefaultValues() override
		{
			for (int tag : inputTags())
				if (getValue(tag) == -99.f) setInputText(tag, "NA");
			updateTargetIDLabel();
		}

	private:
		// 0x5a9d20: createValueControlAdvanced + the reset button at +100
		void anim(int tag, const std::string& label, Vec2 pos, int type, float mn, float mx, int group)
		{
			vc(tag, label, pos, 0.6f, false, type, 6, false, mn, mx, 0, group, 1, 2, false);
			auto* s = Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png");
			s->setScale(0.8f);
			auto* b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onDeactivateAnimValue(tag); });
			fitItemToScaledSprite(b);
			b->setTag(tag);
			_buttonMenu->addChild(b);
			b->setPosition(_buttonMenu->convertToNodeSpace(pos + Vec2(100.f, 0.f)));
			pageItems(0).push_back(b);
			if (0 < group) groupItems(group).push_back(b);
		}
		// 0x5aa090
		void onDeactivateAnimValue(int tag)
		{
			updateValue(tag, -99.f);
			setInputText(tag, "NA");
		}
		// 0x5aa010
		void updateTargetIDLabel()
		{
			if (Label* l = valueLabel(0x33)) l->setString(getValue(0x163) != 0.f ? "EffectID" : "GroupID");
		}
	};
}

bool showTriggerPopup4(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0xbbe: return run(new SetupAreaMoveTriggerPopup(), obj, objs);
	case 0xbbf: return run(new SetupAreaRotateTriggerPopup(), obj, objs);
	case 0xbc0: return run(new SetupAreaTransformTriggerPopup(), obj, objs);
	case 0xbc1: return run(new SetupAreaFadeTriggerPopup(), obj, objs);
	case 0xbc2: return run(new SetupAreaTintTriggerPopup(), obj, objs);
	case 0xbc3: case 0xbc4: case 0xbc5: case 0xbc6: case 0xbc7:
	{
		auto* p = new SetupAreaAnimTriggerPopup();
		if (!p->init(obj, objs, id))
		{
			delete p;
			return false;
		}
		p->autorelease();
		p->show();
		return true;
	}
	}
	// editObject's bVar7: every selected object is an Area trigger, of different kinds
	if (!obj && objs.size() > 1)
	{
		for (EdObj* o : objs)
			if (o->id() < 0xbbe || 0xbc2 < o->id()) return false;
		return run(new SetupAreaTriggerPopup(), obj, objs);
	}
	return false;
}
