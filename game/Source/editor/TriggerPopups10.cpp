// GD 2.2091's SetupShaderEffectPopup 0x5df9d0: the shader triggers 2904-2924, one setup method per id (generated from the exe by
// tools/gd_popup_gen.py --rva, the rest by hand from out/editor/SetupShaderEffectPopup.cpp).
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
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
	class SetupShaderEffectPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id)
		{
			if (!initTrigger(obj, objs, 430.f, 285.f, 1, 0.f)) return false;
			_id = id;
			begin();
			addCloseButton("OK");
			createMultiTriggerItemsDefaultHorizontal();
			switch (id)
			{
			case 0xb58: setupShaderTrigger(); end(); return true;
			case 0xb59: setupShockWave(); break;
			case 0xb5b: setupShockLine(); break;
			case 0xb5d: setupGlitch(); break;
			case 0xb5e: setupChromatic(); break;
			case 0xb5f: setupChromaticGlitch(); break;
			case 0xb60: setupPixelate(); break;
			case 0xb61: setupLensCircle(); break;
			case 0xb62: setupRadialBlur(); break;
			case 0xb63: setupMotionBlur(); break;
			case 0xb64: setupBulge(); break;
			case 0xb65: setupPinch(); break;
			case 0xb67: setupGrayscale(); break;
			case 0xb68: setupSepia(); break;
			case 0xb69: setupInvertColor(); break;
			case 0xb6a: setupHueShift(); break;
			case 0xb6b: setupColorChange(); break;
			case 0xb6c: setupSplitScreen(); break;
			}
			const Vec2 c = centre();
			createToggleValueControl(0x213, " ", Vec2((c.x + _width * 0.5f) - 15.f, (c.y + _height * 0.5f) - 15.f), false, 0, 0, 0.6f);
			end();
			return true;
		}

	protected:
		void afterDefaultValues() override   // updateDefaultTriggerValues 0x5dfcc0
		{
			if (!inputNode(0x33)) return;
			if (getValue(0x8a) != 0.f) setInputText(0x33, "P1");
			else if (getValue(200) != 0.f) setInputText(0x33, "P2");
			else if (getValue(0xc9) != 0.f) setInputText(0x33, "C");
			applyGroups();
		}
		// valueDidChange 0x5e9e60
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x201)
			{
				toggleDisableButtons(value != 0.f);
				if (value == 0.f)
					for (int t : inputTags())
						if (getValue(t) == -909190.f) forceValue(t, 0.f);
				groupVisible(0x67, value != 0.f);
			}
			const unsigned k = (unsigned)_id - 0xb5b;
			if (_id == 0xb59 || (k < 0xb && ((0x681u >> (k & 0x1f)) & 1u) != 0))
			{
				if (tag == 0xbc)
				{
					groupVisible(0x64, value != 0.f);
					groupVisible(0x65, value == 0.f);
				}
				else if (tag == 0xb8) groupVisible(0x66, value != 0.f);
			}
			if (_id != 0xb59 && _id != 0xb5b && 4u < (unsigned)_id - 0xb61u) return;
			if (tag != 0x8a && 1u < (unsigned)tag - 200u) return;
			valueChanged(0x33, 0.f);
			const char* text = "0";
			if (value != 0.f)
			{
				if (tag != 0x8a) forceValue(0x8a, 0.f);
				if (tag != 200) forceValue(200, 0.f);
				if (tag != 0xc9) forceValue(0xc9, 0.f);
				text = tag == 0x8a ? "P1" : tag == 200 ? "P2" : "C";
			}
			setInputText(0x33, text);
		}

	private:
		// toggleGroup 0x5ea290: the inputs follow, the disable buttons are looked at again
		void groupVisible(int group, bool on)
		{
			toggleGroup(group, on);
			for (Node* n : groupItems(group))
				if (GDTextInput* i = inputNode(n->getTag())) i->setTouchEnabled(i->isVisible());
			toggleDisableButtons(getValue(0x201) != 0.f);
		}
		// what the setup functions end with
		void applyGroups()
		{
			const bool target = getValue(0xbc) != 0.f;
			groupVisible(0x64, target);
			groupVisible(0x65, !target);
			groupVisible(0x66, getValue(0xb8) != 0.f);
			groupVisible(0x67, getValue(0x201) != 0.f);
			toggleDisableButtons(getValue(0x201) != 0.f);
		}
		// zLayerToString 0x5e04c0
		static const char* zLayerName(int layer)
		{
			static const char* const k[16] = {"", "BG", "MG", "B5", "B4", "B3", "B2", "B1", "P", "T1", "T2", "T3", "T4", "G", "UI", "Max"};
			return (layer < 1 || layer > 15) ? "" : k[layer];
		}
		// setupShaderTrigger 0x5dfdb0
		void setupShaderTrigger()
		{
			const Vec2 c = centre();
			addTitle("Setup Shader Trigger");
			addHelpButton("Help", "Edits how other <cg>shader effects</c> work. They can be limited to certain layers or disabled entirely.\n<cy>Disable All</c> disables all other shader effects.", 1.f);
			createToggleValueControl(0xc0, "Disable All", Vec2(c.x, c.y + 90.f), false);
			createToggleValueControl(0xbc, "No Player\nParticles", Vec2(c.x, c.y + 50.f), false);
			std::vector<Node*> row1, row2;
			for (int i = 1; i < 16; i++)
			{
				auto* s = ButtonSprite::create(zLayerName(i), 0xdc, 0, 0.3f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onZLayer(n->getTag()); });
				item->setTag(i);
				s->setTag(i);
				_buttonMenu->addChild(item);
				(i < 8 ? row1 : row2).push_back(item);
				_zButtons.push_back(s);
			}
			const Vec2 a = _buttonMenu->convertToNodeSpace(Vec2(c.x, c.y));
			const Vec2 b = _buttonMenu->convertToNodeSpace(Vec2(c.x, c.y - 40.f));
			OnlineUI::alignItemsHorisontally(row1, 8.f, a);
			OnlineUI::alignItemsHorisontally(row2, 8.f, b);
			_zMin = (int)getValue(0xc4);
			_zMax = (int)getValue(0xc5);
			if (_zMin < 1) _zMin = 1;
			if (_zMax < 1) _zMax = 0xf;
			updateZLayerButtons();
		}
		// onZLayer 0x5e07b0
		void onZLayer(int tag)
		{
			bool both = false, setMax = false;
			if (_zMax < tag) { setMax = true; _zNext = true; }
			else if (tag < _zMin) { _zMin = tag; _zNext = false; }
			else if (tag != _zMin && _zMax != tag)
			{
				if (_zNext) { _zMin = tag; _zNext = false; }
				else { setMax = true; _zNext = true; }
			}
			else
			{
				_zMin = tag;
				_zNext = false;
				both = true;
				setMax = true;
			}
			if (setMax)
			{
				_zMax = tag;
				valueChanged(0xc5, (float)_zMax);
			}
			if (!_zNext || both) valueChanged(0xc4, (float)_zMin);
			updateZLayerButtons();
		}
		// 0x5e0880
		void updateZLayerButtons()
		{
			for (ButtonSprite* s : _zButtons)
			{
				const int t = s->getTag();
				s->updateBGImage(GameToolbox::getTextureString(t == _zMin || t == _zMax ? "GJ_button_02.png" : (_zMin < t && t < _zMax) ? "GJ_button_01.png" : "GJ_button_04.png"));
			}
		}
		// onResetColors 0x5e97c0
		void onResetColors()
		{
			for (int t : {0xb0, 0xbf, 0xaf, 0xb3, 0xb4, 0xbd}) forceValue(t, 1.f);
		}
		void setupShockWave()   // 0x5e0930
		{
			const Vec2 c = centre();
			{ Label* t = addTitle("Setup ShockWave"); t->setScale(0.4f); t->setPosition(t->getPosition() + Vec2(0.f, 2.f)); }
			addHelpButton("Help", "<cg>Speed</c> defines how fast the shockwave effect happens.\n<cy>Strength</c> sets how distorted objects get within the waves.\n<cl>Thickness</c> is how big each wave is.\n<cp>MaxSize</c> modifies the maximum size of the wave.\n<cr>TimeOff</c> is offset in seconds before the effect begins.\n<co>Target</c> lets you set a specific object to do the effect around.\n<ca>Relative</c> makes the effect follow screen movement.\n<cj>Invert</c> makes the effect go towards the center.", 1.0f);
			vc(0xaf, "Speed:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f)), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb0, "Strength:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f)), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 3, true);
			vc(0xb4, "Thickness:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 25.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb3, "WaveW:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 25.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb5, "FadeIn:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb6, "FadeOut:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb1, "TimeOff:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 75.0f), 0.6f, false, 1, 6, false, -10.0f, 10.0f, 0, 0, 1, 3, true);
			vc(0x200, "MaxSize:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 75.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 3, true);
			createToggleValueControl(0xb8, "Invert", Vec2((c.x-35.0f) - 100.0f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0xbc, "Target", Vec2((c.x-35.0f), ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0x202, "Relative", Vec2((c.x-35.0f) + 100.0f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0x201, "Animate", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			vc(0x122, "Screen\nOffX:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 125.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 1, 3, true);
			vc(0x123, "Screen\nOffY:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 125.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 1, 3, true);
			createIDNameInput(1, 0x33, "CenterID", Vec2((c.x-20.0f) - 100.0f, ((c.y+110.0f)-125.0f)), 0.6f, 6, 0x64, 0, true);
			createToggleValueControl(0x8a, "P1", Vec2((c.x-20.0f) + 20.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			createToggleValueControl(0xc8, "P2", Vec2((c.x-20.0f) + 80.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			createToggleValueControl(0xbe, "Follow", Vec2((c.x-20.0f) + 140.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			vc(0xb7, "Inner:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 150.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0x66, 1, 3, true);
			vc(0xbf, "Outer:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 150.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0x66, 1, 3, true);
			vc(0xa, "FadeTime:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 185.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0x67, 1, 2, false);
			Vec2 b = Vec2((c.x-20.0f), ((c.y+110.0f)-125.0f));
			createEasingControls(b + Vec2(100.0f, -170.0f), 0.65f, 0, 0x67);
		}

		void setupShockLine()   // 0x5e1c50
		{
			const Vec2 c = centre();
			{ Label* t = addTitle("Setup ShockLine"); t->setScale(0.4f); t->setPosition(t->getPosition() + Vec2(0.f, 2.f)); }
			addHelpButton("Help", "<cg>Speed</c> defines how fast the shockline effect happens.\n<cy>Strength</c> sets how distorted objects get within the waves.\n<cl>Thickness</c> is how big each wave is.\n<cp>MaxSize</c> modifies the maximum size of the wave.\n<cr>WaveW</c> is line width.\n<co>TimeOff</c> is offset in seconds before the effect begins.\n<ca>Target</c> lets you set a specific object to do the effect around.\n<cj>Flip and Rotate</c> change the direction of the effect.", 1.0f);
			vc(0xaf, "Speed:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f)), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb0, "Strength:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f)), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 3, true);
			vc(0xb4, "Thickness:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 25.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb3, "WaveW:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 25.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb5, "FadeIn:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb6, "FadeOut:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f, 0, 0, 1, 3, true);
			vc(0xb1, "TimeOff:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 75.0f), 0.6f, false, 1, 6, false, -10.0f, 10.0f, 0, 0, 1, 3, true);
			vc(0x200, "MaxSize:", Vec2((c.x-10.0f) + 100.0f, (c.y+110.0f) - 75.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 1, 3, true);
			createToggleValueControl(0xb8, "Invert", Vec2((c.x-25.0f) - 162.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0xb9, "Flip", Vec2((c.x-25.0f) - 97.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0xba, "Rotate", Vec2((c.x-25.0f) - 32.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0xbb, "Dual", Vec2((c.x-25.0f) + 32.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0xbc, "Target", Vec2((c.x-25.0f) + 97.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0x202, "Relative", Vec2((c.x-25.0f) + 162.5f, ((c.y+110.0f)-100.0f)), false, 0, 0, 0.8f);
			createToggleValueControl(0x201, "Animate", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			vc(0x122, "ScreenOff:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 125.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 1, 3, true);
			createIDNameInput(1, 0x33, "CenterID", Vec2((c.x-20.0f) - 100.0f, ((c.y+110.0f)-125.0f)), 0.6f, 6, 0x64, 0, true);
			createToggleValueControl(0x8a, "P1", Vec2((c.x-20.0f) + 20.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			createToggleValueControl(0xc8, "P2", Vec2((c.x-20.0f) + 80.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			createToggleValueControl(0xbe, "Follow", Vec2((c.x-20.0f) + 140.0f, ((c.y+110.0f)-125.0f)), false, 0, 0x64, 0.8f);
			vc(0xa, "FadeTime:", Vec2((c.x-10.0f) - 100.0f, (c.y+110.0f) - 185.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0x67, 1, 2, false);
			Vec2 b = Vec2((c.x-20.0f), ((c.y+110.0f)-125.0f));
			createEasingControls(b + Vec2(100.0f, -170.0f), 0.65f, 0, 0x67);
		}

		void setupGlitch()   // 0x5e2e60
		{
			const Vec2 c = centre();
			addTitle("Setup Glitch");
			addHelpButton("Help", "<cg>Speed</c> defines how fast the glitch effect happens.\n<cy>SliceHeight</c> is how high up objects get sliced.\n<cl>MaxSliceXOff</c> sets how much objects get sliced.\n<cp>MaxColXOff and MaxColYOff</c> is the max offset for the color effect on each axis.\n<cr>Relative</c> makes the effect follow screen movement.", 1.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+98.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb0, "Strength:", Vec2(c.x + 100.0f, (c.y+98.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xaf, "Speed:", Vec2(c.x - 100.0f, (c.y+98.0f) - 50.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xbf, "MaxSliceXOff:", Vec2(c.x + 100.0f, (c.y+98.0f) - 100.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb3, "SliceHeight:", Vec2(c.x - 100.0f, (c.y+98.0f) - 100.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb5, "MaxColXOff:", Vec2(c.x - 100.0f, (c.y+98.0f) - 150.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb6, "MaxColYOff:", Vec2(c.x + 100.0f, (c.y+98.0f) - 150.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
		}

		void setupChromatic()   // 0x5e34e0
		{
			const Vec2 c = centre();
			addTitle("Setup Chromatic");
			addHelpButton("Help", "Applies <cg>chromatic aberration</c>.\n<cy>Use X and Y</c> sets which axis is affected.\n<cl>TargetX and TargetY</c> define how strong the effect is.\n<cp>FadeTime</c> is time until final state is reached.", 1.0f);
			vc(0xb4, "TargetX:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xbd, "TargetY:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+85.0f) - 50.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "Use X", Vec2(c.x + 45.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, "Use Y", Vec2(c.x + 130.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createEasingControls(Vec2(c.x, c.y - 15.f), 1.0f, 0, 0);
		}

		void setupChromaticGlitch()   // 0x5e3a60
		{
			const Vec2 c = centre();
			addTitle("Setup Chroma Glitch");
			addHelpButton("Help", "Applies <cg>chromatic aberration</c> in waves alongside glitch lines.\n<cy>Speed</c> is how fast the wave effect happens.\n<cl>Strength</c> is how big the waves are.\n<cp>LineThickness</c> is how big the lines are.\n<cr>LineStrength</c> is the opacity of the lines.\n<co>RGBOff</c> sets color offset.\n<ca>FadeTime</c> is time until final state is reached.\n<cj>RelativePos</c> changes the shape of the effect based on position.", 1.0f);
			vc(0xaf, "Speed:", Vec2(c.x - 100.0f, (c.y+100.0f)), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xb4, "RGBOff:", Vec2(c.x + 100.0f, (c.y+100.0f)), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xb0, "Strength:", Vec2(c.x - 100.0f, (c.y+100.0f) - 40.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xa, "FadeTime:", Vec2(c.x + 100.0f, (c.y+100.0f) - 40.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xb3, "LineThickness:", Vec2(c.x - 100.0f, (c.y+100.0f) - 80.0f), 0.6f, false, 1, 6, false, 0.0f, 2.0f);
			vc(0xbd, "SegmentH:", Vec2(c.x + 100.0f, (c.y+100.0f) - 80.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xbf, "LineStrength:", Vec2(c.x - 100.0f, (c.y+100.0f) - 120.0f), 0.6f, false, 1, 6, false, 0.0f, 2.0f);
			createToggleValueControl(0xc0, "Disable", Vec2(c.x + 110.0f, (c.y+100.0f) - 125.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc2, "Relative\nPos", Vec2(c.x + 110.0f, (c.y+100.0f) - 155.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createEasingControls(Vec2(c.x, c.y - 60.f), 0.8f, 0, 0);
		}

		void setupPixelate()   // 0x5e4310
		{
			const Vec2 c = centre();
			addTitle("Setup Pixelate");
			addHelpButton("Help", "<cg>Pixelates</c> the screen.\n<cy>TargetX and TargetY</c> define how strong the effect is.\n<cl>FadeTime</c> is time until final state is reached.\n<cp>Snap Grid</c> makes the pixels align with the game camera.", 1.0f);
			vc(0xb4, "TargetX:", Vec2(c.x - 100.0f, (c.y+95.0f)), 0.6f, false, 1, 6, false, 0.0f, 10.0f);
			vc(0xbd, "TargetY:", Vec2(c.x + 100.0f, (c.y+95.0f)), 0.6f, false, 1, 6, false, 0.0f, 10.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+95.0f) - 40.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "Use X", Vec2(c.x + 45.0f, (c.y+95.0f) - 45.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, "Use Y", Vec2(c.x + 130.0f, (c.y+95.0f) - 45.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc2, "Snap Grid", Vec2(c.x - 155.0f, (c.y+95.0f) - 85.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x203, "Hard Edges", Vec2(c.x + 45.0f, (c.y+95.0f) - 85.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createEasingControls(Vec2(c.x, c.y - 25.f), 1.0f, 0, 0);
		}

		void setupLensCircle()   // 0x5e49b0
		{
			const Vec2 c = centre();
			addTitle("Setup Lens Circle");
			addHelpButton("Help", "Creates a <cg>lens circle</c>.\n<cy>Size</c> defines how big the circle is.\n<cl>Strength</c> is the opacity of the circle.\n<cp>Fade</c> sets how much the circle fades out at the edges.\n<cr>Screen OffX and OffY</c> offsets the center of the effect.\n<co>CenterID</c> lets you set a specific target object as the center.\n<ca>FadeTime</c> is time until final state is reached.\n<cj>Tint Channel</c> lets you set a color channel to use for the circle.", 1.0f);
			vc(0xb3, "Size:", Vec2(c.x - 100.0f, (c.y+100.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb5, "Fade:", Vec2(c.x + 100.0f, (c.y+100.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+100.0f) - 45.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb0, "Strength:", Vec2(c.x + 100.0f, (c.y+100.0f) - 45.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0x122, "Screen\nOffX:", Vec2(c.x - 100.0f, (c.y+100.0f) - 90.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			vc(0x123, "Screen\nOffY:", Vec2(c.x + 100.0f, (c.y+100.0f) - 90.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			createIDNameInput(1, 0x33, "CenterID:", Vec2(c.x - 73.0f, (c.y+100.0f) - 135.0f), 0.6f, 6, 0, 0, false);
			nudgeIDTitle(0x33, Vec2(-80.f, -19.f));
			createToggleValueControl(0x8a, "P1", Vec2(c.x - 140.0f, (c.y+100.0f) - 170.0f), false, 1, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x - 70.0f, (c.y+100.0f) - 170.0f), false, 1, 0, 1.0f);
			vc(0x47, "Tint\nChannel:", Vec2(c.x + 100.0f, (c.y+100.0f) - 135.0f), 0.6f, true, 2, 6, false, 0.0f, 0.0f, 0, 0, 0, 2, false);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createEasingControls(Vec2(c.x + 100.f, c.y - 65.f), 0.6f, 0, 0);
		}

		void setupRadialBlur()   // 0x5e5390
		{
			const Vec2 c = centre();
			addTitle("Setup Radial Blur");
			addHelpButton("Help", "Applies <cg>radial blur</c>.\n<cy>Size</c> is how much blur to apply around the center.\n<cl>FadeTime</c> is time until final state is reached.\n<cp>Intensity</c> is opacity of the blur.\n<cr>RefChannel</c> uses a color channel to reference the effect.\n<co>Fade</c> sets how much blur fades out at the edges.\n<ca>Screen OffX and OffY</c> offsets the center of the effect.\n<cj>Target</c> lets you set a specific target object as the center.", 1.0f);
			vc(0xb3, "Size:", Vec2(c.x - 130.0f, (c.y+85.0f)), 0.6f, false, 1, 6, false, 0.0f, 2.0f);
			vc(0xa, "FadeTime:", Vec2(c.x, (c.y+85.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb0, "Intensity:", Vec2(c.x - 130.0f, (c.y+85.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0x47, "Ref\nChannel:", Vec2(c.x, (c.y+85.0f) - 55.0f), 0.6f, true, 2, 6, false, 0.0f, 0.0f, 0, 0, 0, 2, false);
			vc(0xb5, "Fade:", Vec2(c.x - 130.0f, (c.y+85.0f) - 100.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f);
			createToggleValueControl(0xbc, "Target", Vec2(((c.x-_width * 0.5f)+20.0f), (((c.y-_height * 0.5f)+20.0f)+30.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x203, "EmptyOnly", Vec2(((c.x-_width * 0.5f)+20.0f) + 90.0f, (((c.y-_height * 0.5f)+20.0f)+30.0f)), false, 0, 0, 1.0f);
			vc(0x122, "Screen\nOffX:", Vec2(c.x + 130.0f, (c.y+85.0f)), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			vc(0x123, "Screen\nOffY:", Vec2(c.x + 130.0f, (c.y+85.0f) - 50.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			createIDNameInput(1, 0x33, "CenterID:", Vec2(c.x + 130.0f, (c.y+85.0f)), 0.6f, 6, 0x64, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2(c.x + 90.0f, (c.y+85.0f) - 40.0f), false, 0, 0x64, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x + 160.0f, (c.y+85.0f) - 40.0f), false, 0, 0x64, 1.0f);
			createEasingControls(Vec2(c.x + 65.f, c.y - 15.f), 0.8f, 0, 0);
		}

		void setupMotionBlur()   // 0x5e5e30
		{
			const Vec2 c = centre();
			addTitle("Setup Motion Blur");
			addHelpButton("Help", "Applies <cg>motion blur</c>.\n<cy>TargetX and TargetY</c> is how much blur to apply to each axis.\n<cl>FadeTime</c> is time until final state is reached.\n<cp>Fade</c> sets how much blur fades out at the edges.\n<cr>DualDir</c> blurs in both directions instead of the default.\n<co>Target</c> lets you set a specific target object as the reference.\nYou can also reference the player using <ca>P1 and P2</c> or the center of the screen using <cj>C</c>.", 1.0f);
			vc(0xb4, "TargetX:", Vec2(c.x - 130.0f, (c.y+95.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xbd, "TargetY:", Vec2(c.x, (c.y+95.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 130.0f, (c.y+95.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "Use\nX", Vec2(c.x - 45.0f, (c.y+95.0f) - 105.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, "Use\nY", Vec2(c.x + 20.0f, (c.y+95.0f) - 105.0f), false, 0, 0, 1.0f);
			vc(0xb0, "Intensity:", Vec2(c.x - 130.0f, (c.y+95.0f) - 100.0f), 0.6f, false, 1, 6, false, 0.0f, 5.0f);
			vc(0xb5, "Fade:", Vec2(c.x, (c.y+95.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f);
			vc(0x47, "Ref\nChannel:", Vec2(c.x + 130.0f, (c.y+95.0f)), 0.6f, true, 2, 6, false, 0.0f, 0.0f, 0, 0, 0, 2, false);
			vc(0xbf, "Follow\nEase:", Vec2(c.x + 130.0f, (c.y+95.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 10.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createIDNameInput(1, 0x33, "TargetID:", Vec2(c.x + 130.0f, (c.y+95.0f) - 115.0f), 0.6f, 6, 0, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2(c.x + 100.0f, (c.y+95.0f) - 150.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x + 160.0f, (c.y+95.0f) - 150.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc9, "C", Vec2(c.x + 130.0f, (c.y+95.0f) - 180.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc2, "DualDir", Vec2(c.x, (c.y+95.0f) - 140.0f), false, 0, 0, 0.9f);
			createToggleValueControl(0x203, "EmptyOnly", Vec2(c.x, (c.y+95.0f) - 170.0f), false, 0, 0, 0.9f);
			createEasingControls(Vec2(c.x - 110.f, c.y - 48.f), 0.7f, 0, 0);
		}

		void setupBulge()   // 0x5e69f0
		{
			const Vec2 c = centre();
			addTitle("Setup Bulge");
			addHelpButton("Help", "<cg>Bulges</c> the screen.\n<cy>Bulge</c> defines how strong the effect is.\n<cl>Radius</c> is how large the effect is.\n<cp>Screen OffX and OffY</c> offsets the center of the effect.\n<cr>FadeTime</c> is time until final state is reached.\n<co>Target</c> lets you set a specific target object as the center.", 1.0f);
			vc(0xb0, "Bulge:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 1.0f);
			vc(0xb4, "Radius:", Vec2(c.x - 100.0f, (c.y+85.0f) - 50.0f), 0.7f, false, 1, 6, false, 0.0f, 1.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+85.0f) - 100.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0xbc, "Target", Vec2((c.x-140.0f), (c.y-70.0f)), false, 0, 0, 1.0f);
			vc(0x122, "Screen\nOffX:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			vc(0x123, "Screen\nOffY:", Vec2(c.x + 100.0f, (c.y+85.0f) - 50.0f), 0.7f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			createIDNameInput(1, 0x33, "CenterID:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, 6, 0x64, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2(c.x + 60.0f, (c.y+85.0f) - 40.0f), false, 0, 0x64, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x + 130.0f, (c.y+85.0f) - 40.0f), false, 0, 0x64, 1.0f);
			createEasingControls(Vec2(c.x + 100.f, c.y - 15.f), 0.8f, 0, 0);
		}

		void setupPinch()   // 0x5e7320
		{
			const Vec2 c = centre();
			addTitle("Setup Pinch");
			addHelpButton("Help", "<cg>Pinches</c> the screen.\n<cy>TargetX and TargetY</c> is how much pinch to apply to each axis.\n<cl>Radius</c> is how large the effect is.\n<cp>Screen OffX and OffY</c> offsets the center of the effect.\n<cr>FadeTime</c> is time until final state is reached.\n<co>Modifier</c> multiplies all values.", 1.0f);
			vc(0xb4, "TargetX:", Vec2(c.x - 100.0f, (c.y+90.0f)), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xbd, "TargetY:", Vec2(c.x - 100.0f, (c.y+90.0f) - 45.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+90.0f) - 135.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbe, "Use X", Vec2(c.x, (c.y+90.0f) - 10.0f), true, 0, 0, 1.0f);
			createToggleValueControl(0xc2, "Use Y", Vec2(c.x, (c.y+90.0f) - 58.0f), true, 0, 0, 1.0f);
			vc(0xb3, "Modifier:", Vec2(c.x + 100.0f, (c.y+90.0f) - 90.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 0, 3, false);
			vc(0x200, "Radius:", Vec2(c.x - 100.0f, (c.y+90.0f) - 90.0f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 0, 0, 0, 3, false);
			createToggleValueControl(0xbc, "Target", Vec2(((c.x-_width * 0.5f)+20.0f), (((c.y-_height * 0.5f)+20.0f)+30.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x202, "Relative", Vec2((((c.x+_width * 0.5f)-72.0f)-90.0f), ((c.y-_height * 0.5f)+20.0f)), false, 0, 0, 1.0f);
			vc(0x122, "Screen\nOffX:", Vec2(c.x + 100.0f, (c.y+90.0f)), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			vc(0x123, "Screen\nOffY:", Vec2(c.x + 100.0f, (c.y+90.0f) - 45.0f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 0, 0x65, 0, 2, false);
			createIDNameInput(1, 0x33, "CenterID:", Vec2(c.x + 100.0f, (c.y+90.0f) - 10.0f), 0.6f, 6, 0x64, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2(c.x + 60.0f, (c.y+90.0f) - 50.0f), false, 0, 0x64, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x + 130.0f, (c.y+90.0f) - 50.0f), false, 0, 0x64, 1.0f);
			createEasingControls(Vec2(c.x + 100.f, c.y - 45.f), 0.8f, 0, 0);
		}

		void setupGrayscale()   // 0x5e7f00
		{
			const Vec2 c = centre();
			addTitle("Setup Grayscale");
			addHelpButton("Help", "Applies a <cg>grayscale</c> filter to the screen.\n<cy>Target</c> is how much of the filter to apply.\n<cl>FadeTime</c> is time until final state is reached.\n<cp>Tint Channel</c> lets you set a color channel to tint towards.\n<cr>UseLum</c> uses a different conversion to grayscale.", 1.0f);
			vc(0xb0, "Target:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "UseLum", Vec2(c.x + 55.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, " ", Vec2(c.x - 24.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			vc(0x33, "Tint\nChannel:", Vec2(c.x - 100.0f, (c.y+85.0f) - 55.0f), 0.7f, true, 2, 6, false, 0.0f, 0.0f, 0, 0, 0, 2, false);
			Vec2 b = Vec2(c.x, (c.y+85.0f));
			createEasingControls(b + Vec2(0.0f, -100.0f), 1.0f, 0, 0);
		}

		void setupSepia()   // 0x5e8400
		{
			const Vec2 c = centre();
			addTitle("Setup Sepia");
			addHelpButton("Help", "Applies a <cg>sepia</c> filter to the screen.\n<cy>Target</c> is how much of the filter to apply.\n<cl>FadeTime</c> is time until final state is reached.", 1.0f);
			vc(0xb0, "Target:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			Vec2 b = Vec2(c.x, (c.y+85.0f));
			createEasingControls(b + Vec2(0.0f, -100.0f), 1.0f, 0, 0);
		}

		void setupInvertColor()   // 0x5e8730
		{
			const Vec2 c = centre();
			addTitle("Setup Invert Color");
			addHelpButton("Help", "<cg>Inverts colors</c> on the screen.\n<cy>Target</c> is how much of the filter to apply.\n<cl>FadeTime</c> is time until final state is reached.\n<cp>R, G, and B</c> let you customize the filter color.\n<cr>EditRGB</c> allows editing the above values.\n<co>TweenRGB</c> makes transitions smoother.\n<ca>ClampRGB</c> limits these values to 1.\n<cy>Tip:</c> Use ClampRGB and set an R, G or B value\nover 1 to avoid the middle grey effect.", 1.0f);
			vc(0xb0, "Target:", Vec2(c.x - 100.0f, (c.y+90.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xa, "FadeTime:", Vec2(c.x + 100.0f, (c.y+90.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb3, "R:", Vec2(c.x - 130.0f, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb4, "G:", Vec2(c.x, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xbd, "B:", Vec2(c.x + 130.0f, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "EditRGB", Vec2(c.x - 130.0f, (c.y+90.0f) - 105.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, "TweenRGB", Vec2(c.x - 30.0f, (c.y+90.0f) - 105.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc2, "ClampRGB", Vec2(c.x + 70.0f, (c.y+90.0f) - 105.0f), false, 0, 0, 1.0f);
			Vec2 b = Vec2(c.x, (c.y+90.0f));
			createEasingControls(b + Vec2(0.0f, -140.0f), 0.8f, 0, 0);
		}

		void setupHueShift()   // 0x5e8d90
		{
			const Vec2 c = centre();
			addTitle("Setup Hue Shift");
			addHelpButton("Help", "Changes the <cg>hue</c> of the screen.\n<cy>Degrees</c> is how much the colors should shift.\n<cl>FadeTime</c> is time until final state is reached.", 1.0f);
			vc(0xb0, "Degrees:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 2, 6, false, -180.0f, 180.0f, 0, 0, 0, 2, false);
			vc(0xa, "FadeTime:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			Vec2 b = Vec2(c.x, (c.y+85.0f));
			createEasingControls(b + Vec2(0.0f, -100.0f), 1.0f, 0, 0);
		}

		void setupColorChange()   // 0x5e90e0
		{
			const Vec2 c = centre();
			auto* reset = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png"), [this](Node*) { onResetColors(); });
			_buttonMenu->addChild(reset);
			reset->setPosition(_buttonMenu->convertToNodeSpace(Vec2((_width * 0.5f + c.x) - 50.f, (_height * 0.5f + c.y) - 20.f)));
			addTitle("Setup Brightness Contrast");
			addHelpButton("Help", "<cg>Edits colors</c> on the screen.\n<cy>CR, CG, and CB</c> define how much red, green, and blue to tint with respectively.\n<cl>BR, BG, and BB</c> define the brightness of red, green, and blue.", 1.0f);
			vc(0xa, "FadeTime:", Vec2(c.x, (c.y+90.0f)), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			vc(0xb0, "CR:", Vec2(c.x - 130.0f, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			vc(0xbf, "CG:", Vec2(c.x, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			vc(0xaf, "CB:", Vec2(c.x + 130.0f, (c.y+90.0f) - 50.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			vc(0xb3, "BR:", Vec2(c.x - 130.0f, (c.y+90.0f) - 100.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			vc(0xb4, "BG:", Vec2(c.x, (c.y+90.0f) - 100.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			vc(0xbd, "BB:", Vec2(c.x + 130.0f, (c.y+90.0f) - 100.0f), 0.6f, false, 1, 6, false, -2.0f, 2.0f);
			Vec2 b = Vec2(c.x, (c.y+90.0f));
			createEasingControls(b + Vec2(0.0f, -145.0f), 0.7f, 0, 0);
		}

		void setupSplitScreen()   // 0x5e9980
		{
			const Vec2 c = centre();
			addTitle("Setup Split Screen");
			addHelpButton("Help", "<cg>Splits the screen</c> in several sections.\n<cy>Use X and Y</c> set which direction to split in.\n<cl>TargetX and TargetY</c> set how many sections to add.\n<cp>FadeTime</c> is time until final state is reached.", 1.0f);
			vc(0xb4, "TargetX:", Vec2(c.x - 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, -4.0f, 3.0f);
			vc(0xbd, "TargetY:", Vec2(c.x + 100.0f, (c.y+85.0f)), 0.7f, false, 1, 6, false, -4.0f, 3.0f);
			vc(0xa, "FadeTime:", Vec2(c.x - 100.0f, (c.y+85.0f) - 50.0f), 0.7f, false, 1, 6, false, 0.0f, 0.0f);
			createToggleValueControl(0xbc, "Use X", Vec2(c.x + 45.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xbe, "Use Y", Vec2(c.x + 130.0f, (c.y+85.0f) - 55.0f), false, 0, 0, 1.0f);
			Vec2 b = Vec2(c.x, (c.y+85.0f));
			createEasingControls(b + Vec2(0.0f, -100.0f), 1.0f, 0, 0);
		}

		int _id = 0, _zMin = 0, _zMax = 0;   // +0x3fc, +0x3f0, +0x3f4
		bool _zNext = false;                 // +0x3f8
		std::vector<ButtonSprite*> _zButtons;
	};
}

bool showShaderPopup(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	if (id < 0xb58 || id > 0xb6c) return false;
	auto* p = new SetupShaderEffectPopup();
	if (!p->init(obj, objs, id))
	{
		delete p;
		return false;
	}
	p->autorelease();
	p->show();
	return true;
}
