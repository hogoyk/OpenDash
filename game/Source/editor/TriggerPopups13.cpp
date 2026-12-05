// GD 2.2091's trigger popups, thirteenth batch: collision block, progress, gradient (Edit Special), and the portals' camera mode.
#include "ObjectEditPopups.h"

#include <string>
#include <vector>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// CollisionBlockPopup, init 0xa4cf0 (create 0xa4be0): object 1816
	class CollisionBlockPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 200.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Collision Block Setup");
			addCloseButton("OK");
			addHelpButton("Help", "Used for Collision and Instant Collision triggers.\nEnable <cg>Dynamic Block</c> if you want it to collide with another. Dynamic Blocks check for collisions with other nearby collision blocks.", 1.0f);
			createIDNameInput(3, 0x50, "Block ID", Vec2(c.x, c.y + 10.0f), 1.0f, 6, 0, 0, false);
			setValueLimits(0x50, 0.f, 9999.f);
			_limitValues[0x50] = true;
			createToggleValueControl(0x5e, "Dynamic\nBlock", Vec2((c.x - _width * 0.5f) + 20.0f, (c.y - _height * 0.5f) + 25.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}

	protected:
		// 0xa5170
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x50 || tag == 0x5e) updateEditorLabel();
		}
	};

	// SetupProgressPopup, init 0x609e80 (create 0x609d70): object 3663
	class SetupProgressPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Progress");
			addCloseButton("OK");
			addHelpButton("Help", "Sets the player's Platformer progress to the selected value.\nLower values are ignored.\n<cy>Add</c> increases the current progress by that amount.\n<cy>Input</c> takes the value from an itemID instead.\nProgress is saved on death, like Classic percent, and awards orbs in rated levels.\n<cl>Target ItemID</c>: Progress is also written to this itemID.", 1.0f);
			createMultiTriggerItemsDefault();
			createToggleValueControl(0x25d, "Input", c + Vec2(-80.0f, 50.0f), true, 0, 0, 1.0f);
			vc(0x25a, "Percent:", c + Vec2(50.0f, 65.0f), 0.8f, false, 2, 3, false, 0.0f, 99.0f, 0, 0x25a, 0, 0, false);
			_limitValues[0x25a] = true;
			createIDNameInput(2, 0x5f, "ItemID:", c + Vec2(50.0f, 50.0f), 0.8f, 6, 0x25d, 0, false);
			createToggleValueControl(0x25b, "Add", c + Vec2(-80.0f, -20.0f), true, 0, 0, 1.0f);
			createIDNameInput(2, 0x50, "Target ItemID:", c + Vec2(50.0f, -20.0f), 0.8f, 6, 0, 0, false);
			onValueChanged(0x25d, getValue(0x25d));
			end();
			return true;
		}

	protected:
		// 0x60a510
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0x25d) return;
			toggleGroup(0x25d, value != 0.f);
			toggleGroup(0x25a, value == 0.f);
		}
	};

	// SetupGradientPopup, init 0x5b5f80: object 2903 (Edit Special)
	class SetupGradientPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 290.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			determineGradientValues();
			addTitle("Setup Gradient Effect");
			addHelpButton("Help", "Creates a <cg>gradient</c> with set colors in a given area.\n<cy>U, D, L, and R</c> must be set to a group at each side of the area.\nUse <cl>Vertex Mode</c> to set corners of the area instead.\n<cp>Blending</c> changes the gradient method.\nUse <cr>ID</c> to give a gradient a unique identifier that can be used to disable it with another of these triggers.", 1.0f);
			addCloseButton("OK");
			const Vec2 row(c.x, c.y + 85.f);
			createIDNameInput(1, 0xcb, "", row + Vec2(-153.f, 0.f), 0.58f, 6, 0, 0, true);
			createIDNameInput(1, 0xcc, "", row + Vec2(-51.f, 0.f), 0.58f, 6, 0, 0, true);
			createIDNameInput(1, 0xcd, "", row + Vec2(51.f, 0.f), 0.58f, 6, 0, 0, true);
			createIDNameInput(1, 0xce, "", row + Vec2(153.f, 0.f), 0.58f, 6, 0, 0, true);
			for (int i = 0; i < 4; i++)
			{
				auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
				l->setAnchorPoint(Vec2(0.5f, 0.5f));
				_mainLayer->addChild(l);
				l->setScale(0.5f);
				l->setPosition(row + Vec2(((float)i - 1.5f) * 102.f, 19.f));
				_gradientLabels.push_back(l);
			}
			updateGradientLabels(false);
			createToggleValueControl(0xcf, "Vertex\nMode", Vec2((c.x + _width * 0.5f) - 72.0f, (c.y + _height * 0.5f) - 20.0f), false, 0, 0, 1.0f);
			const Vec2 dis(c.x + 145.f, c.y + 40.f);
			createToggleValueControl(0xd0, "Disable", dis, false, 0, 0, 0.8f);
			createToggleValueControl(0x1fc, "Disable\nAll", dis + Vec2(0.f, -25.f), false, 0, 0, 0.8f);
			vc(0x1c8, "Preview\nOpacity", Vec2((c.x + _width * 0.5f) - 72.0f, (c.y - _height * 0.5f) + 40.0f), 0.65f, false, 1, 5, false, 0.f, 0.f, 0, 0, 0, 2, false);
			const Vec2 mid(c.x - 20.f, c.y + 60.f);
			createIDNameInput(7, 0xd1, "Gradient ID", mid + Vec2(75.f, -25.f), 0.7f, 6, 0, 0, false);
			auto* blending = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Blending");
			blending->setPosition(mid + Vec2(-85.f, 0.f));
			_mainLayer->addChild(blending);
			blending->setScale(0.6f);
			_blendingLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
			_mainLayer->addChild(_blendingLabel);
			_blendingLabel->setPosition(blending->getPosition() + Vec2(0.f, -25.f));
			_blendingLabel->setScale(0.5f);
			updateBlendingLabel();
			auto arrow = [&](bool flip, float dx, int tag) {
				auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
				s->setFlippedX(flip);
				s->setScale(0.6f);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onBlending(n->getTag()); });
				_buttonMenu->addChild(b);
				b->setPosition(_buttonMenu->convertToNodeSpace(_blendingLabel->getPosition() + Vec2(dx, 0.f)));
				b->setSizeMult(1.4f);
				b->setTag(tag);
			};
			arrow(true, 75.f, 1);
			arrow(false, -75.f, 0);
			createMultiTriggerItemsCorner();
			std::vector<Node*> row1, row2;
			for (int i = 1; i <= 15; i++)
			{
				auto* s = ButtonSprite::create(zLayerName(i), 0xdc, 0, 0.3f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
				_layerButtons.push_back(s);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onZLayer(n->getTag()); });
				item->setTag(i);
				s->setTag(i);
				_buttonMenu->addChild(item);
				(i <= 7 ? row1 : row2).push_back(item);
			}
			updateZLayerButtons();
			OnlineUI::alignItemsHorisontally(row1, 8.f, _buttonMenu->convertToNodeSpace(Vec2(c.x - 20.f, c.y - 10.f)));
			OnlineUI::alignItemsHorisontally(row2, 8.f, _buttonMenu->convertToNodeSpace(Vec2(c.x - 20.f, c.y - 50.f)));
			end();
			return true;
		}

	protected:
		// 0x5b7230
		void updateToggleItem(int tag, bool on) override
		{
			Popup::updateToggleItem(tag, on);
			if (tag == 0xcf) updateGradientLabels(on);
		}
		// valueDidChange 0x5b7650: the ID stays within 0..999
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0xd1) return;
			if (value >= 0.f && value <= 999.f) updateEditorLabel();
			else updateValue(0xd1, value < 0.f ? 0.f : 999.f);
		}

	private:
		// SetupShaderEffectPopup::zLayerToString 0x5e04c0
		static const char* zLayerName(int layer)
		{
			static const char* const k[16] = {"", "BG", "MG", "B5", "B4", "B3", "B2", "B1", "P", "T1", "T2", "T3", "T4", "G", "UI", "Max"};
			return (layer < 1 || layer > 15) ? "" : k[layer];
		}
		// determineStartValues 0x5b7120: the common blending (+0x744) and layer (+0x740); a mixed one keeps the constructor's 0
		void determineGradientValues()
		{
			int mode = -99999, layer = -99999;
			for (EdObj* e : targets())
			{
				const int m = e->gd->f<int>(0x744), l = e->gd->f<int>(0x740);
				mode = mode == -99999 ? m : (mode != m ? -9991 : mode);
				layer = layer == -99999 ? l : (layer != l ? -9991 : layer);
			}
			if (mode != -9991) _blendingMode = mode;
			if (layer != -9991) _blendingLayer = layer;
		}
		// 0x5b72d0
		void updateGradientLabels(bool vertex)
		{
			static const char* const kSides[4] = {"U:", "D:", "L:", "R:"};
			static const char* const kCorners[4] = {"BL:", "BR:", "TL:", "TR:"};
			for (size_t i = 0; i < _gradientLabels.size() && i < 4; i++) _gradientLabels[i]->setString(vertex ? kCorners[i] : kSides[i]);
		}
		// 0x5b73e0
		void onZLayer(int tag)
		{
			_blendingLayer = tag;
			for (EdObj* e : targets()) e->gd->f<int>(0x740) = tag;
			updateZLayerButtons();
		}
		// 0x5b7470
		void updateZLayerButtons()
		{
			for (ButtonSprite* s : _layerButtons) s->updateBGImage(GameToolbox::getTextureString(s->getTag() == _blendingLayer ? "GJ_button_02.png" : "GJ_button_04.png"));
		}
		// 0x5b7500
		void onBlending(int tag)
		{
			int mode = _blendingMode + (tag == 1 ? 1 : -1);
			if (mode < 0) mode = 0;
			else if (mode > 3) mode = 3;
			_blendingMode = mode;
			for (EdObj* e : targets()) e->gd->f<int>(0x744) = mode;
			updateBlendingLabel();
		}
		// 0x5b75c0
		void updateBlendingLabel()
		{
			const char* text = "Mixed";
			if (_blendingMode != -99999) text = _blendingMode == 1 ? "Additive" : _blendingMode == 2 ? "Multiply" : _blendingMode == 3 ? "Invert" : "Normal";
			_blendingLabel->setString(text);
			GameToolbox::limitLabelWidth(_blendingLabel, 150.f, 0.7f, 0.f);
		}

		Label* _blendingLabel = nullptr;           // +0x3e8
		int _blendingMode = 0;                     // m_blendingMode
		int _blendingLayer = 0;                    // m_blendingLayer
		std::vector<Label*> _gradientLabels;       // +0x408
		std::vector<ButtonSprite*> _layerButtons;  // m_layerButtons
	};
}

bool showSpecialPopup3(SpecialPopup kind, EdObj* obj, const std::vector<EdObj*>& objs)
{
	if (kind == SpecialPopup::Gradient) return run(new SetupGradientPopup(), obj, objs);
	return false;
}

bool showTriggerPopup13(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0x718: return run(new CollisionBlockPopup(), obj, objs);
	case 0xe4f: return run(new SetupProgressPopup(), obj, objs);
	}
	// editObject 0x1bb3e0: one selected game mode / dual portal opens SetupCameraModePopup (the class is in TriggerPopups9.cpp)
	if (obj)
		switch (id)
		{
		case 12: case 13: case 47: case 111: case 286: case 287: case 660: case 745: case 1331: case 1933:
			return showTriggerPopup9(obj, objs, 0xb6d);
		}
	return false;
}
