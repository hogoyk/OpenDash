// GD 2.2091's trigger popups, ninth batch: the hand-built ones (LegacyPopup).
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	const char kFloatChars[] = "0123456789.";   // DAT_1407341b8

	// SetupShakePopup 0x5ea5d0
	class SetupShakePopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 285.f, 1, 0.f)) return false;
			// determineStartValues 0x5eb340: a mixed value stays at the member's 0
			_duration = commonFloat(0x5bc, 0.f);
			_shake = commonFloat(0x5d4, 0.f);
			_interval = commonFloat(0x5d8, 0.f);
			_disableTextDelegate = true;
			determineStartValues();
			title("Setup Shake", "bigFont.fnt", 0.5f, 14.f);
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Shakes</c> the screen for a set duration.\n<cy>Strength</c> is how intense the shake is.\n<cl>Interval</c> is how often the screen shakes. Leaving this at 0 means that every frame shakes.\nAvoid overusing this effect as it can cause bad gameplay.", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre();
			const Vec2 at(c.x, c.y + 95.f);
			_shakeRow = row(6, "Strength: ", at, _shake == kMixed, 4, kFloatChars, [this](float v) {   // sliderChanged 0x5eb510
				_shake = v * 5.f;
				setAll<float>(0x5d4, _shake);
				setNumber(_shakeRow.input, _shake, true);
			});
			_shakeRow.slider->setValue(std::clamp(_shake / 5.f, 0.f, 1.f));
			_intervalRow = row(8, "Interval: ", at + Vec2(0.f, -60.f), _interval == kMixed, 4, kFloatChars, [this](float v) {
				_interval = v * 0.1f;
				setAll<float>(0x5d8, _interval);
				setNumber(_intervalRow.input, _interval, true);
			});
			_intervalRow.slider->setValue(std::clamp(_interval / 0.1f, 0.f, 1.f));
			_durationRow = row(5, "Duration: ", at + Vec2(0.f, -120.f), _duration == kMixed, 4, kFloatChars, [this](float v) {
				_duration = v + v;
				setAll<float>(0x5bc, _duration);
				setNumber(_durationRow.input, _duration, true);
			});
			_durationRow.slider->setValue(std::clamp(_duration * 0.5f, 0.f, 1.f));
			setNumber(_shakeRow.input, _shake, false);
			setNumber(_durationRow.input, _duration, false);
			setNumber(_intervalRow.input, _interval, false);
			_disableTextDelegate = false;
			return true;
		}
		// 0x5eb9d0
		bool onOwnText(int tag, GDTextInput* i) override
		{
			const float v = textFloat(i);
			if (tag == 5)
			{
				_duration = std::clamp(v, 0.f, 10.f);
				setAll<float>(0x5bc, _duration);
				_durationRow.slider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			}
			else if (tag == 8)
			{
				_interval = std::clamp(v, 0.f, 0.2f);
				setAll<float>(0x5d8, _interval);
				_intervalRow.slider->setValue(std::clamp(_duration / 0.1f, 0.f, 1.f));   // (+0x3f8, the duration: as the exe)
			}
			else
			{
				_shake = std::clamp(v, 0.f, 100.f);
				setAll<float>(0x5d4, _shake);
				_shakeRow.slider->setValue(std::clamp(_shake / 5.f, 0.f, 1.f));
			}
			return true;
		}

	private:
		float _duration = 0.f, _shake = 0.f, _interval = 0.f;   // +0x3f8, +0x410, +0x428
		Row _shakeRow, _intervalRow, _durationRow;
	};

	// SetupTimeWarpPopup 0x5f95c0
	class SetupTimeWarpPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.f, 200.f, 1, 0.f)) return false;
			// determineStartValues 0x5f9a70
			float v = -1.f;
			for (EdObj* o : targets())
			{
				const float x = o->gd->f<float>(0x6f4);
				if (v != -1.f && v != x) v = -2.f;
				else v = x;
			}
			if (0.f < v) _value = v;
			determineStartValues();
			title("Setup TimeWarp Effect", "goldFont.fnt", 0.7f, 18.f);
			addCloseButton("OK");
			addHelpButton("Help", "Lets you <cg>warp</c> all time a given amount.\nI need to add more options\nbefore you can do Za Warudo...", 1.f);
			const Vec2 c = centre();
			_label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
			_mainLayer->addChild(_label);
			_label->setPosition(Vec2(c.x, c.y + 20.f));
			_label->setScale(0.8f);
			_slider = Slider::create([this](SliderThumb* t) {   // sliderChanged 0x5f9b80
				_value = std::round((t->getValue() * 1.9f + 0.1f) * 100.f) / 100.f;
				setAll<float>(0x6f4, _value);
				updateLabel();
			}, 1.f);
			_mainLayer->addChild(_slider);
			_slider->setPosition(_label->getPosition() + Vec2(0.f, -23.f));
			updateLabel();
			_slider->setValue((_value - 0.1f) / 1.9f);
			createMultiTriggerItemsDefaultVertical();
			return true;
		}

	private:
		void updateLabel()
		{
			char b[64];
			std::snprintf(b, sizeof b, "TimeMod: %.02f", (double)_value);
			_label->setString(b);
		}
		float _value = 1.f;   // +0x3f8
		Label* _label = nullptr;
		Slider* _slider = nullptr;
	};

	// SetupRandTriggerPopup 0x5d4ed0
	class SetupRandTriggerPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 360.f, 280.f, 1, 0.f)) return false;
			_group1 = common<int>(0x5c8);   // determineStartValues 0x5d59c0
			_group2 = common<int>(0x5cc);
			_chance = common<float>(0x5bc, -1.f);
			_disableTextDelegate = true;
			determineStartValues();
			title("Random Trigger", "goldFont.fnt", 0.7f, 18.f);
			addCloseButton("OK");
			addHelpButton("Help", "Triggers one of two groups <cg>randomly</c>.\n<cy>Chance</c> is how likely it is that the first group is triggered.\nFor example, setting this to 80% means that there is 80% chance that <cl>Group ID 1</c> is triggered and 20% chance that <cp>Group ID 2</c> is triggered.", 1.f);
			const Vec2 c = centre();
			_input1 = createIDNameInput(1, 3, "Group ID 1", Vec2(c.x, c.y + 50.f) + Vec2(-90.f, 0.f), 1.f, 6);
			_input2 = createIDNameInput(1, 5, "Group ID 2", Vec2(c.x, c.y + 50.f) + Vec2(90.f, 0.f), 1.f, 6);
			setInt(_input1, _group1);
			setInt(_input2, _group2);
			_disableTextDelegate = true;
			_chanceRow = row(4, "Chance %: ", Vec2(c.x, c.y - 10.f), _chance == kMixed, 7, kFloatChars, [this](float v) {   // sliderChanged 0x5d5b10
				_chance = std::round(v * 100.f);
				setAll<float>(0x5bc, _chance);
				updateChance();
			});
			{
				const float v = _chance / 100.f;
				_chanceRow.slider->setValue(std::max(v <= 100.f ? v : 100.f, 0.f));
			}
			updateChance();
			const Vec2 a((c.x - _width * 0.5f) + 20.f, (c.y - _height * 0.5f) + 20.f);
			createMultiTriggerItems(a + Vec2(0.f, 30.f), a, Vec2((_width * 0.5f + c.x) - 80.f, a.y + 30.f));
			_disableTextDelegate = false;
			return true;
		}
		// 0x5d5c20
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 3) setGroup(_group1, 0x5c8, i);
			else if (tag == 5) setGroup(_group2, 0x5cc, i);
			else if (tag == 4)
			{
				_chance = textFloat(i, "%.04f");
				setAll<float>(0x5bc, _chance);
			}
			return true;
		}

	private:
		void updateChance() { setNumber(_chanceRow.input, _chance, false, "%.04f"); }   // 0x5d5b50
		int _group1 = 0, _group2 = 0;   // +0x410, +0x414
		float _chance = 0.f;            // +0x3f8
		GDTextInput* _input1 = nullptr;
		GDTextInput* _input2 = nullptr;
		Row _chanceRow;
	};

	// SetupInstantCountPopup 0x5b78a0
	class SetupInstantCountPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.f, 280.f, 1, 0.f)) return false;
			// determineStartValues 0x5b85a0
			_activate = allOn(0x675);
			_item = common<int>(0x6a0);
			_target = common<int>(0x5c8);
			_mode = common<int>(0x744);
			_count = common<int>(0x740, 99999);
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Instant Count Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Disables objects using <cg>Target ID</c> when an <cy>Item ID</c> reaches a certain <cl>Target Count</c>. The condition is only checked once when the trigger is activated.\n<cp>Equals, Larger, or Smaller</c> specify which condition to use.\n<cr>Activate Group</c> makes the trigger enable and spawn the group instead.", 1.f);
			const Vec2 c = centre();
			const Vec2 at(c.x, c.y + 25.f);
			_itemInput = createIDNameInput(2, 0, "Item ID", at + Vec2(-90.f, 40.f), 1.f, 6);
			_targetInput = createIDNameInput(1, 2, "Target ID", at + Vec2(90.f, 40.f), 1.f, 6);
			const Vec2 p = at + Vec2(-90.f, -25.f);
			auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Target Count");
			_mainLayer->addChild(l);
			l->setScale(0.65f);
			l->setPosition(p + Vec2(0.f, 30.f));
			auto* box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setColor(Color32(0, 0, 0, 255));
			box->setOpacity(100);   // (GD: opacity first, its setColor leaves it alone)
			box->setContentSize({50.f, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(p);
			_countInput = input(1, p, false, 6, "0123456789-", 50.f, 40.f);
			const Vec2 pad = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(p));
			auto arrow = [&](const char* frame, float dx, int delta) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.1f);
				auto* b = MenuItemSpriteExtra::create(s, [this, delta](Node*) {   // onTargetID2Arrow 0x5b87a0
					_count += delta;
					setAll<int>(0x740, _count);
					setInt(_countInput, _count);
				});
				_buttonMenu->addChild(b);
				b->setPosition(pad + Vec2(dx, 0.f));
				b->setSizeMult(2.f);
			};
			arrow("edit_leftBtn_001.png", -50.f, -1);
			arrow("edit_rightBtn_001.png", 50.f, 1);
			setInt(_itemInput, _item);
			setInt(_targetInput, _target);
			setInt(_countInput, _count);
			_disableTextDelegate = true;
			createMultiTriggerItemsDefault();
			toggleButton("Activate\nGroup", [this](MenuItemToggler*) {   // 0x5b8710
				_activate = !_activate;
				setAll<uint8_t>(0x675, _activate);
			}, _activate, at + Vec2(50.f, -20.f));
			const Vec2 q(c.x - 28.f, c.y - 42.f);
			for (int i = 0; i < 3; i++)
			{
				static const char* const kText[3] = {"Equals", "Larger", "Smaller"};
				_modes[i] = toggleButton(kText[i], [this, i](MenuItemToggler*) { onCountType(i); }, _mode == i, q + Vec2(-90.f + (float)i * 90.f, 0.f));
				_modes[i]->setTag(i);
				_modes[i]->_dontToggle = true;
			}
			_disableTextDelegate = false;
			return true;
		}
		// 0x5b87e0
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 0)
			{
				_item = std::clamp(std::atoi(i->getString().c_str()), 0, 9999);
				setAll<int>(0x6a0, _item);
				updateEditorLabel();
			}
			else if (tag == 1)
			{
				_count = std::atoi(i->getString().c_str());
				setAll<int>(0x740, _count);
			}
			else setGroup(_target, 0x5c8, i);
			return true;
		}

	private:
		void onCountType(int tag)   // 0x5b8ca0
		{
			_mode = tag;
			for (int i = 0; i < 3; i++) _modes[i]->toggle(_mode == i);
			setAll<int>(0x744, _mode);
		}
		bool _activate = false;                     // +0x40c
		int _item = 0, _target = 0, _count = 0, _mode = 0;   // +0x400, +0x404, +0x408, +0x410
		GDTextInput* _itemInput = nullptr;
		GDTextInput* _targetInput = nullptr;
		GDTextInput* _countInput = nullptr;
		MenuItemToggler* _modes[3] = {};
	};

	// SetupCameraEdgePopup 0x5aa400
	class SetupCameraEdgePopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 240.f, 1, 0.f)) return false;
			_target = common<int>(0x5c8);   // determineStartValues 0x5aae40
			_edge = common<int>(0x748);
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Setup Camera Edge");
			addCloseButton("OK");
			addHelpButton("Help", "Makes one of the camera's <cg>edges</c> a specified target object.\nUse another trigger with <cy>Unlock</c> (Target ID 0) to reset.", 1.f);
			const Vec2 c = centre();
			_input = createIDNameInput(1, 0x33, "Target ID", Vec2(c.x - 30.f, c.y - 20.f), 1.f, 6);
			setInt(_input, _target);
			_disableTextDelegate = true;
			static const char* const kText[4] = {"Left", "Right", "Up", "Down"};
			static const float kX[4] = {-75.f, -25.f, 25.f, 75.f};
			const Vec2 at(c.x, c.y + 50.f);
			for (int i = 0; i < 4; i++)
			{
				_edges[i] = createToggleButton(kText[i], [this, i](MenuItemToggler*) { onCameraEdge(i + 1); }, _edge == i + 1, _buttonMenu, at + Vec2(kX[i], 0.f), _mainLayer,
											   0.6f, 0.35f, 0.f, Vec2(0.f, 2.f), "bigFont.fnt", true);
				_edges[i]->setTag(i + 1);
				_edges[i]->_dontToggle = true;
			}
			auto* sprite = ButtonSprite::create("Unlock", 0x23, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_05.png"), 30.f);
			auto* unlock = MenuItemSpriteExtra::create(sprite, [this](Node*) {   // onUnlockEdge 0x5ab070
				_target = 0;
				setAll<int>(0x5c8, 0);
				setInt(_input, _target);
				updateEditorLabel();
			});
			_buttonMenu->addChild(unlock);
			unlock->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(Vec2(c.x + 100.f, c.y - 20.f))));
			createMultiTriggerItemsDefault();
			_disableTextDelegate = false;
			return true;
		}
		bool onOwnText(int, GDTextInput* i) override   // 0x5ab0a0
		{
			setGroup(_target, 0x5c8, i);
			return true;
		}

	private:
		void onCameraEdge(int tag)   // 0x5aaf40
		{
			_edge = tag;
			for (int i = 0; i < 4; i++) _edges[i]->toggle(_edge == i + 1);
			setAll<int>(0x748, _edge);
		}
		int _target = 0, _edge = 0;   // +0x3f0, +0x3f4
		GDTextInput* _input = nullptr;
		MenuItemToggler* _edges[4] = {};
	};

	// SetupEndPopup 0x5b2030
	class SetupEndPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 240.f, 1, 0.f)) return false;
			_reversed = allOn(0x6f1);   // determineStartValues 0x5b27b0
			_lockY = allOn(0x5f1);
			_group = common<int>(0x5c8);
			_disableTextDelegate = true;
			determineStartValues();
			title("End Trigger", "goldFont.fnt", 0.7f, 18.f);
			addCloseButton("OK");
			addHelpButton("Help", "Sets a specific object given by <cg>Group ID</c> to be the <cy>end</c> of the level when the game type is Classic. This essentially spawns the endwall at a set location.\nUse <cl>Reversed</c> if gameplay is reverse at the end.\n<cp>Lock Y</c> locks the endwall to the ground instead of the group's Y position.", 1.f);
			const Vec2 c = centre();
			_input = createIDNameInput(1, 0x33, "Group ID", Vec2(c.x, c.y + 30.f), 1.f, 6);
			setInt(_input, _group);
			_disableTextDelegate = true;
			const Vec2 a((c.x - _width * 0.5f) + 20.f, (c.y - _height * 0.5f) + 60.f);
			if (!obj || obj->objectType() != 0x24) createMultiTriggerItemsDefault();
			else
				toggleButton("Multi\nActivate", [this, obj](MenuItemToggler*) {   // 0x5b28c0
					_multi = !_multi;
					obj->gd->f<uint8_t>(0x5b2) = _multi;
				}, _multi, a + Vec2(0.f, -35.f));
			toggleButton("Reversed", [this](MenuItemToggler*) {   // 0x5b28f0
				_reversed = !_reversed;
				setAll<uint8_t>(0x6f1, _reversed);
			}, _reversed, Vec2(c.x - 50.f, c.y - 20.f));
			toggleButton("Lock Y", [this](MenuItemToggler*) {     // 0x5b2980
				_lockY = !_lockY;
				setAll<uint8_t>(0x5f1, _lockY);
			}, _lockY, Vec2(c.x + 50.f, c.y - 20.f));
			_disableTextDelegate = false;
			return true;
		}
		bool onOwnText(int, GDTextInput* i) override   // 0x5b2a10
		{
			setGroup(_group, 0x5c8, i);
			return true;
		}

	private:
		bool _reversed = false, _lockY = false, _multi = false;   // +0x3f0, +0x3f1, +0x3f8
		int _group = 0;                                            // +0x3f4
		GDTextInput* _input = nullptr;
	};

	// SetupTouchTogglePopup 0x5f9ee0
	class SetupTouchTogglePopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 260.f, 1, 0.f)) return false;
			// determineStartValues 0x5fa8a0
			_hold = allOn(0x676);
			_dual = allOn(0x680);
			_group = common<int>(0x5c8);
			_touch = common<int>(0x678);
			_control = common<int>(0x67c);
			_disableTextDelegate = true;
			determineStartValues();
			title("Touch Toggle", "bigFont.fnt", 0.5f, 16.f);
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Toggles</c> a group of objects when the player clicks.\nIt also functions as a Spawn trigger.\nAlternates between toggling on and off for each click by default. Use <cy>Toggle On or Off</c> to limit to either.\n<cl>Hold Mode</c> toggles on and off for holding and releasing instead of clicking.\n<cp>Dual Mode</c> blocks player 2's clicks.", 1.f);
			const Vec2 c = centre();
			_input = createIDNameInput(1, 3, "Group ID", Vec2(c.x - 50.f, c.y + 45.f), 1.f, 6);
			setInt(_input, _group);
			_disableTextDelegate = true;
			createMultiTriggerItemsDefaultVertical();
			toggleButton("Hold Mode", [this](MenuItemToggler*) {   // 0x5faa00
				_hold = !_hold;
				setAll<uint8_t>(0x676, _hold);
			}, _hold, Vec2(c.x + 50.f, c.y + 45.f));
			const Vec2 at((_width * 0.5f + c.x) - 70.f, (c.y - _height * 0.5f) + 60.f);
			auto mode = [this](const char* text, int tag, Vec2 pos, int value, void (SetupTouchTogglePopup::*fn)(int)) {
				auto* t = toggleButton(text, [this, tag, fn](MenuItemToggler*) { (this->*fn)(tag); }, value == tag, pos);
				t->_dontToggle = true;
				t->setTag(tag);
				return t;
			};
			_on = mode("Toggle\nOn", 1, at, _touch, &SetupTouchTogglePopup::onTouchMode);
			_off = mode("Toggle\nOff", 2, at + Vec2(0.f, -35.f), _touch, &SetupTouchTogglePopup::onTouchMode);
			toggleButton("Dual\nMode", [this](MenuItemToggler*) {   // 0x5faa90
				_dual = !_dual;
				setAll<uint8_t>(0x680, _dual);
			}, _dual, Vec2((_width * 0.5f + c.x) - 60.f, (_height * 0.5f + c.y) - 20.f));
			const Vec2 p(c.x - 50.f, c.y - 20.f);
			_p1 = mode("P1\nOnly", 1, p, _control, &SetupTouchTogglePopup::onControlMode);
			_p2 = mode("P2\nOnly", 2, p + Vec2(100.f, 0.f), _control, &SetupTouchTogglePopup::onControlMode);
			_disableTextDelegate = false;
			return true;
		}
		bool onOwnText(int tag, GDTextInput* i) override   // 0x5facb0
		{
			if (tag == 3) setGroup(_group, 0x5c8, i);
			return true;
		}

	private:
		void onTouchMode(int tag)   // 0x5fab20
		{
			const int v = tag != 1 ? 2 : 1;
			_touch = _touch == v ? 0 : v;
			setAll<int>(0x678, _touch);
			_on->toggle(_touch == 1);
			_off->toggle(_touch == 2);
		}
		void onControlMode(int tag)   // 0x5fabf0
		{
			_control = _control == tag ? 0 : tag;
			setAll<int>(0x67c, _control);
			_p1->toggle(_control == 1);
			_p2->toggle(_control == 2);
		}
		bool _hold = false, _dual = false;                 // +0x3f4, +0x410
		int _group = 0, _touch = 0, _control = 0;          // +0x3f0, +0x3f8, +0x3fc
		GDTextInput* _input = nullptr;
		MenuItemToggler* _on = nullptr;
		MenuItemToggler* _off = nullptr;
		MenuItemToggler* _p1 = nullptr;
		MenuItemToggler* _p2 = nullptr;
	};

	// SetupOpacityPopup 0x5bfce0
	class SetupOpacityPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 360.f, 290.f, 1, 0.f)) return false;
			// determineStartValues 0x5c07b0
			_group = common<int>(0x5c8, -99999);
			float d = -1.f, o = -1.f;
			for (EdObj* e : targets())
			{
				const float x = e->gd->f<float>(0x5bc), y = e->gd->f<float>(0x5c0);
				d = (d != -1.f && d != x) ? -2.f : x;
				o = (o != -1.f && o != y) ? -2.f : y;
			}
			if (0.f <= d) _duration = d;
			if (0.f <= o) _opacity = o;
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Setup Opacity Effect");
			addCloseButton("OK");
			addHelpButton("Help", "Changes the <cg>opacity</c> of a group. If any objects in the group have a color channel with opacity, the values are multiplied.", 1.f);
			const Vec2 c = centre();
			_input = createIDNameInput(1, 3, "Group ID", Vec2(c.x, c.y + 65.f), 1.f, 6);
			setInt(_input, _group);
			_disableTextDelegate = true;
			_row = row(4, "Fade Time: ", Vec2(c.x, c.y + 20.f), _duration == kMixed, 4, kFloatChars, [this](float v) {   // sliderChanged 0x5c0940, tag 1
				_duration = round2(v * 10.f);
				setAll<float>(0x5bc, _duration);
				setNumber(_row.input, _duration, true);
			});
			_row.slider->setBarVisibility(true);   // (the only row that keeps its bar)
			_row.slider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			setNumber(_row.input, _duration, false);   // updateDurLabel 0x5c0e50
			_disableTextDelegate = true;
			_label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
			_mainLayer->addChild(_label);
			_label->setPosition(Vec2(c.x, c.y - 40.f));
			_label->setScale(0.8f);
			_slider = Slider::create([this](SliderThumb* t) {   // sliderChanged, tag 2
				float v = round2(t->getValue());
				if (v <= 0.02f) v = 0.f;
				else if (0.98f <= v) v = 1.f;
				_opacity = v;
				setAll<float>(0x5c0, _opacity);
				updateLabel();
			}, 1.f);
			_mainLayer->addChild(_slider);
			_slider->setPosition(_label->getPosition() + Vec2(0.f, -23.f));
			updateLabel();
			_slider->setValue(_opacity);
			createMultiTriggerItemsDefault();
			_disableTextDelegate = false;
			return true;
		}
		// 0x5c0b50
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 3) setGroup(_group, 0x5c8, i);
			else if (tag == 4)
			{
				_duration = textFloat(i);
				setAll<float>(0x5bc, _duration);
				_row.slider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			}
			return true;
		}

	private:
		static float round2(float v)   // "%.02f" + CCString::floatValue
		{
			char b[64];
			std::snprintf(b, sizeof b, "%.02f", (double)v);
			return (float)std::atof(b);
		}
		void updateLabel()   // 0x5c0f20
		{
			char b[64];
			std::snprintf(b, sizeof b, "Opacity: %.02f", (double)_opacity);
			_label->setString(b);
		}
		int _group = 0;                        // +0x418
		float _duration = 0.f, _opacity = 1.f; // +0x414, +0x410
		GDTextInput* _input = nullptr;
		Row _row;
		Label* _label = nullptr;
		Slider* _slider = nullptr;
	};

	// SetupAnimationPopup 0x5a0510
	class SetupAnimationPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 240.f, 1, 0.f)) return false;
			_group = common<int>(0x5c8);   // determineStartValues 0x5a1260
			_animation = common<int>(0x684);
			_disableTextDelegate = true;
			determineStartValues();
			title("Setup Animation", "goldFont.fnt", 0.7f, 18.f);
			addCloseButton("OK");
			addHelpButton("Help", helpText(), 1.f);
			const Vec2 c = centre();
			_groupInput = createIDNameInput(1, 0, "Group ID", Vec2(c.x, c.y + 40.f), 1.f, 6);
			const Vec2 p(c.x, c.y - 25.f);
			auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Animation ID");
			_mainLayer->addChild(l);
			l->setScale(0.65f);
			l->setPosition(p + Vec2(0.f, 30.f));
			auto* box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setColor(Color32(0, 0, 0, 255));
			box->setOpacity(100);
			box->setContentSize({50.f, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(p);
			_animationInput = input(1, p, false, 6, "0123456789");
			const Vec2 pad = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(p));
			auto arrow = [&](const char* frame, float dx, int delta) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.1f);
				auto* b = MenuItemSpriteExtra::create(s, [this, delta](Node*) {   // onAnimationIDArrow 0x5a1360
					_animation += delta;
					updateAnimationID();
					setInt(_animationInput, _animation);
				});
				_buttonMenu->addChild(b);
				b->setPosition(pad + Vec2(dx, 0.f));
				b->setSizeMult(2.f);
			};
			arrow("edit_leftBtn_001.png", -50.f, -1);
			arrow("edit_rightBtn_001.png", 50.f, 1);
			setInt(_groupInput, _group);
			setInt(_animationInput, _animation);
			_disableTextDelegate = true;
			createMultiTriggerItemsDefault();
			_disableTextDelegate = false;
			return true;
		}
		// 0x5a13a0
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 0) setGroup(_group, 0x5c8, i);
			else
			{
				_animation = std::atoi(i->getString().c_str());
				updateAnimationID();
			}
			return true;
		}

	private:
		void updateAnimationID()   // 0x5a16a0
		{
			_animation = std::clamp(_animation, 0, 999);
			setAll<int>(0x684, _animation);
		}
		// init 0x5a0700..0x5a0af0: the text + animationForID 0x647150 for 918, 1584 and 2012
		static std::string helpText()
		{
			static const char* const kBeast[] = {"bite", "attack01", "attack01_end", "idle01"};
			static const char* const kBat[] = {"idle01", "idle02", "idle03", "attack01", "attack02", "attack02_end", "sleep", "sleep_loop", "sleep_end", "attack02_loop"};
			static const char* const kBall[] = {"idle01", "idle02", "toAttack01", "attack01", "attack02", "toAttack03", "attack03", "idle03", "fromAttack03"};
			std::string s = "<cg>Animates</c> certain objects. Can also be used to activate animate on trigger objects.\nThe <cy>Animation ID</c> specifies the animation:";
			auto list = [&s](const char* const* names, int count) {
				for (int i = 0; i < count; i++)
				{
					if (i != 0) s += ", ";
					s += "<cy>" + std::to_string(i) + ":</c> " + names[i];
				}
			};
			s += "\n<cg>Big Beast: </c>";
			list(kBeast, 4);
			s += "\n\n<cg>Bat: </c>";
			list(kBat, 10);
			s += "\n\n<cg>Spikeball: </c>";
			list(kBall, 9);
			return s;
		}
		int _group = 0, _animation = 0;   // +0x3f8, +0x3fc
		GDTextInput* _groupInput = nullptr;
		GDTextInput* _animationInput = nullptr;
	};

	// SetupCameraModePopup 0x5ab580
	class SetupCameraModePopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.f, 280.f, 1, 0.f)) return false;
			// determineStartValues 0x5ac040
			_unbound = allOn(0x6e4);
			_edit = allOn(0x6e5);
			_mode2925 = true;
			float e = kMixed, p = kMixed;
			bool mixedE = false, mixedP = false;
			for (EdObj* o : targets())
			{
				const float x = o->gd->f<float>(0x6e8), y = o->gd->f<float>(0x6ec);
				if (!mixedE)
				{
					if (e != kMixed && e != x) { mixedE = true; e = kMixed; }
					else e = x;
				}
				if (!mixedP)
				{
					if (p != kMixed && p != y) { mixedP = true; p = kMixed; }
					else p = y;
				}
				if (o->id() != 0xb6d) _mode2925 = false;
			}
			if (e != kMixed) _easing = (int)e;
			if (p != kMixed) _padding = p;
			if (!_edit)
			{
				_easing = 10;
				_padding = 0.5f;
			}
			_disableTextDelegate = true;
			determineStartValues();
			title("Camera Mode", "goldFont.fnt", 0.7f, 18.f);
			addCloseButton("OK");
			addHelpButton("Help", "Toggles <cg>Free Mode</c>. This removes the borders for certain game modes.\n<cy>Edit Camera Settings</c> allows you to edit camera movement in Free Mode. <cl>Padding</c> is how close the player has to be to the top or bottom for the camera to follow.\n<cp>Disable GridSnap</c> removes default snapping to nearest grid space for the camera center.", 1.f);
			const Vec2 c = centre();
			const Vec2 at(c.x - 120.f, c.y + 70.f);
			createToggleButton("Free Mode", [this](MenuItemToggler*) {   // onUnboundMode 0x5ac200
				_unbound = !_unbound;
				setAll<uint8_t>(0x6e4, _unbound);
				updateItemVisibility();
			}, _unbound, _buttonMenu, at, _mainLayer, 0.8f, 0.45f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			Label* editLabel = nullptr;
			auto* edit = createToggleButton("Edit Camera\nSettings", [this](MenuItemToggler*) {   // onEditCameraSettings 0x5ac2a0
				_edit = !_edit;
				setAll<uint8_t>(0x6e5, _edit);
				if (_edit)
				{
					setAll<float>(0x6e8, (float)_easing);
					setAll<float>(0x6ec, _padding);
				}
				updateItemVisibility();
			}, _edit, _buttonMenu, at + Vec2(150.f, 0.f), _mainLayer, 0.8f, 0.45f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &editLabel);
			_freeItems = {edit, editLabel};
			createToggleValueControl(0x172, "Disable\nGridSnap", Vec2((c.x + _width * 0.5f) - 90.f, (c.y + _height * 0.5f) - 20.f), false, 0, 1, 1.f);
			_easingLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
			_mainLayer->addChild(_easingLabel);
			_easingLabel->setPosition(Vec2(c.x, c.y + 20.f));
			_easingLabel->setScale(0.8f);
			_easingSlider = Slider::create([this](SliderThumb* t) {   // updateCameraEasingLabel 0x5ac420, tag 0
				_easing = (int)(std::round(t->getValue() * 39.f) + 1.f);
				setAll<float>(0x6e8, (float)_easing);
				updateEasingLabel();
			}, 1.f);
			_mainLayer->addChild(_easingSlider);
			_easingSlider->setPosition(_easingLabel->getPosition() + Vec2(0.f, -30.f));
			updateEasingLabel();
			_easingSlider->setValue(((float)_easing - 1.f) / 39.f);
			_paddingLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
			_mainLayer->addChild(_paddingLabel);
			_paddingLabel->setPosition(_easingLabel->getPosition() + Vec2(0.f, -60.f));
			_paddingLabel->setScale(0.8f);
			_paddingSlider = Slider::create([this](SliderThumb* t) {   // tag 1
				_padding = t->getValue();
				setAll<float>(0x6ec, _padding);
				updatePaddingLabel();
			}, 1.f);
			_mainLayer->addChild(_paddingSlider);
			_paddingSlider->setPosition(_paddingLabel->getPosition() + Vec2(0.f, -30.f));
			updatePaddingLabel();
			_paddingSlider->setValue(_padding);
			_editItems = {_easingLabel, _easingSlider, _paddingLabel, _paddingSlider};
			updateItemVisibility();
			updateDefaultTriggerValues();
			if (_mode2925) createMultiTriggerItemsDefaultVertical();
			_disableTextDelegate = false;
			return true;
		}

	private:
		void updateEasingLabel()
		{
			char b[64];
			std::snprintf(b, sizeof b, "Easing: %i", _easing);
			_easingLabel->setString(b);
		}
		void updatePaddingLabel()   // 0x5ac5a0
		{
			char b[64];
			std::snprintf(b, sizeof b, "Padding: %.02f", (double)_padding);
			_paddingLabel->setString(b);
		}
		void updateItemVisibility()   // 0x5ac350
		{
			for (Node* n : _freeItems) n->setVisible(_unbound);
			for (Node* n : _editItems) n->setVisible(_edit);
		}
		bool _unbound = false, _edit = false, _mode2925 = false;   // +0x424, +0x425, +0x426
		int _easing = 0;      // +0x408
		float _padding = 0.f; // +0x420
		std::vector<Node*> _freeItems, _editItems;                 // +0x3e8, +0x3f0
		Label* _easingLabel = nullptr;
		Label* _paddingLabel = nullptr;
		Slider* _easingSlider = nullptr;
		Slider* _paddingSlider = nullptr;
	};

	// what SetupCameraOffsetTrigger 0x5ac890 and SetupMGTrigger 0x5bc890 share (0x5ade70 .. 0x5aefe0): the move time, the easing
	class MoveOffsetPopup : public LegacyPopup
	{
	protected:
		void top(const char* text, const char* help, bool helpRight)
		{
			auto* l = title(text, "bigFont.fnt", 0.6f, 15.f);
			(void)l;
			auto* sprite = ButtonSprite::create("OK", 0, 0, 1.f, false, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
			_buttonMenu->addChild(MenuItemSpriteExtra::create(sprite, [this](Node*) { onClose(); }));
			auto* b = InfoAlertButton::create("Help", help, 1.f);
			_buttonMenu->addChild(b);
			const Vec2 c = centre();
			const float x = helpRight ? (_width * 0.5f + c.x) - 18.f : (c.x - _width * 0.5f) + 18.f;
			b->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(Vec2(x, (c.y + _height * 0.5f) - 18.f))));
		}
		// the determineStartValues half both share
		void startValues()
		{
			_duration = commonFloat(0x5bc, -99999.f);
		}
		void moveRows()
		{
			const Vec2 c = centre();
			_row = row(3, "Move Time: ", Vec2(c.x, c.y - 60.f), _duration == kMixed, 4, kFloatChars, [this](float v) {   // 0x5ae5b0
				_duration = v * 10.f;
				setAll<float>(0x5bc, _duration);
				setNumber(_row.input, _duration, true);
			});
			_row.slider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			setNumber(_row.input, _duration, false);
			_disableTextDelegate = true;
			createEasingControls(Vec2(c.x, c.y + 10.f), 1.f, 0, 0, false);
			if (_easing == -99998)
			{
				_easing = -99999;
				updateEaseLabel();
			}
			if (_easingRate == -99998.f)
			{
				_easingRate = -99999.f;
				updateEaseRateLabel();
			}
		}
		bool durationText(GDTextInput* i)
		{
			_duration = textFloat(i);
			setAll<float>(0x5bc, _duration);
			_row.slider->setValue(std::clamp(_duration / 10.f, 0.f, 1.f));
			return true;
		}
		// a row of the offsets: the value is 3 x the number shown, the slider -100 .. 100
		Row offsetRow(int tag, const char* label, Vec2 at, int maxChars, std::function<void(int)> changed)
		{
			Row r = row(tag, label, at, false, maxChars, "0123456789-", [changed](float v) { changed((int)(std::floor((v - 0.5f) * 200.f) * 3.f)); });
			return r;
		}
		void setOffsetText(GDTextInput* i, int v)
		{
			if (v == -99999) setText(i, "");
			else setInt(i, (int)std::floor((float)v / 3.f));
		}
		static float offsetSlider(int v)
		{
			if (v == -99999) return 0.5f;
			return std::clamp(std::floor((float)v / 3.f) / 200.f + 0.5f, 0.f, 1.f);
		}
		static int intCommon(const std::vector<EdObj*>& list, std::function<int(EdObj*)> get)
		{
			int v = -99999;
			for (EdObj* o : list)
			{
				const int x = get(o);
				if (v != -99999 && v != x) return -99999;
				v = x;
			}
			return v;
		}
		float _duration = 0.f;   // +0x3f8
		Row _row;
	};

	class SetupCameraOffsetTrigger : public MoveOffsetPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 430.f, 310.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			top("Setup camera offset", "Lets you change the camera by a given value in X and Y direction. <cg>Offset X and Offset Y</c> specify how much respectively.", false);
			// determineStartValues 0x5adb30
			startValues();
			_x = intCommon(targets(), [](EdObj* o) { return (int)o->gd->f<Vec2>(0x5e0).x; });
			_y = intCommon(targets(), [](EdObj* o) { return (int)o->gd->f<Vec2>(0x5e0).y; });
			{
				const int m = intCommon(targets(), [](EdObj* o) { return o->gd->f<int>(0x5f8); });
				if (m != -99999) _mode = m;
			}
			determineStartValues();
			moveRows();
			const Vec2 c = centre();
			const Vec2 left(c.x - 105.f, c.y + 95.f), right(c.x + 105.f, c.y + 95.f);
			_rowX = offsetRow(0, "Offset X:", left, 5, [this](int v) {   // sliderXChanged 0x5ae740
				_x = v;
				setOffsetText(_rowX.input, _x);
				setX();
			});
			_rowX.slider->setValue(offsetSlider(_x));
			_only[0] = modeButton("X Only", 1, left + Vec2(-60.f, -60.f));
			_rowY = offsetRow(1, "Offset Y:", right, 5, [this](int v) {   // sliderYChanged 0x5ae790
				_y = v;
				setOffsetText(_rowY.input, _y);
				setY();
			});
			_rowY.slider->setValue(offsetSlider(_y));
			_only[1] = modeButton("Y Only", 2, right + Vec2(-60.f, -60.f));
			createMultiTriggerItemsDefault();
			setOffsetText(_rowX.input, _x);
			setOffsetText(_rowY.input, _y);
			_disableTextDelegate = false;
			return true;
		}
		// 0x5aea20
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 0)
			{
				_x = (int)((float)std::atoi(i->getString().c_str()) * 3.f);
				setX();
				_rowX.slider->setValue(offsetSlider(_x));
			}
			else if (tag == 1)
			{
				_y = (int)((float)std::atoi(i->getString().c_str()) * 3.f);
				setY();
				_rowY.slider->setValue(offsetSlider(_y));
			}
			else if (tag == 3) durationText(i);
			return true;
		}

	private:
		MenuItemToggler* modeButton(const char* text, int tag, Vec2 pos)
		{
			auto* t = createToggleButton(text, [this, tag](MenuItemToggler*) {   // onTargetMode 0x5ae940
				_mode = _mode == tag ? 0 : tag;
				setAll<int>(0x5f8, _mode);
				_only[0]->toggle(_mode == 1);
				_only[1]->toggle(_mode == 2);
			}, _mode == tag, _buttonMenu, pos, _mainLayer, 0.6f, 0.4f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			t->setTag(tag);
			t->_dontToggle = true;
			return t;
		}
		void setX()   // updateMoveCommandPosX 0x5aee00
		{
			for (EdObj* o : targets()) o->gd->f<Vec2>(0x5e0).x = (float)_x;
		}
		void setY()   // 0x5aeef0
		{
			for (EdObj* o : targets()) o->gd->f<Vec2>(0x5e0).y = (float)_y;
		}
		int _x = -99999, _y = -99999, _mode = 0;   // +0x440, +0x444, +0x448
		Row _rowX, _rowY;
		MenuItemToggler* _only[2] = {};
	};

	class SetupMGTrigger : public MoveOffsetPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 430.f, 310.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			top("Setup MG", "Lets you change the Y position of the <cg>middle ground</c>.", true);
			startValues();   // determineStartValues 0x5bd880
			_y = intCommon(targets(), [](EdObj* o) { return (int)o->gd->f<Vec2>(0x5e0).y; });
			determineStartValues();
			moveRows();
			const Vec2 c = centre();
			_rowY = offsetRow(1, "Offset Y:", Vec2(c.x, c.y + 95.f), 5, [this](int v) {   // sliderYChanged 0x5bdae0
				_y = v;
				setOffsetText(_rowY.input, _y);
				setY();
			});
			_rowY.slider->setValue(offsetSlider(_y));
			createMultiTriggerItemsDefault();
			setOffsetText(_rowY.input, _y);
			_disableTextDelegate = false;
			return true;
		}
		// 0x5bdbe0
		bool onOwnText(int tag, GDTextInput* i) override
		{
			if (tag == 1)
			{
				_y = (int)((float)std::atoi(i->getString().c_str()) * 3.f);
				setY();
				_rowY.slider->setValue(offsetSlider(_y));
			}
			else if (tag == 3) durationText(i);
			return true;
		}

	private:
		void setY()   // 0x5bdea0
		{
			for (EdObj* o : targets()) o->gd->f<Vec2>(0x5e0).y = (float)_y;
		}
		int _y = -99999;   // +0x430
		Row _rowY;
	};

	// GJFollowCommandLayer init 0x37ab80
	class SetupFollowPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 430.f, 310.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Follow Command");
			addCloseButton("OK");
			addHelpButton("Help", "Make a group of objects <cg>follow</c> a target object.\n<cy>Target Group ID</c> is the group of objects that follow the object using <cl>Follow Group ID</c>. Make sure that this group only contains one object or has a group ID parent.", 1.f);
			createMultiTriggerItemsCorner();
			vc(10, "Move Time:", c + Vec2(-110.f, 90.f), 0.8f, false, 1, 10, false, 0.f, 10.f);
			vc(0x48, "X Mod:", c + Vec2(-110.f, 30.f), 0.8f, false, 1, 10, false, -1.f, 1.f);
			vc(0x49, "Y Mod:", c + Vec2(-110.f, -30.f), 0.8f, false, 1, 10, false, -1.f, 1.f);
			createIDNameInput(1, 0x33, "Target Group ID", c + Vec2(100.f, 60.f), 0.8f, 6);
			createIDNameInput(1, 0x47, "Follow Group ID", c + Vec2(100.f, -10.f), 0.8f, 6);
			end();
			return true;
		}
		void onValueChanged(int tag, float) override   // 0x37b280
		{
			if (tag == 0x33) updateEditorLabel();
		}
	};

	// SetupRandAdvTriggerPopup 0x5d2a80
	class SetupRandAdvTriggerPopup : public LegacyPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.f, 300.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Advanced Random Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Triggers one of several groups <cg>randomly</c>. <cy>Chance</c> is how likely it is that the group is triggered. This value is then divided by the sum of the chances to calculate the chance in percentage for each group.", 1.f);
			const Vec2 c = centre();
			const float y = c.y + 65.f;
			_groupInput = createIDNameInput(1, 1, "GroupID", Vec2((c.x - 50.f) - 50.f, y), 1.f, 6);
			const Vec2 at(((c.x + 50.f) - 50.f) + 35.f, y);
			auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Chance");
			l->setScale(0.7f);
			l->setAnchorPoint(Vec2(0.5f, 0.f));
			l->setPosition(at + Vec2(0.f, 25.f));
			_mainLayer->addChild(l);
			auto* box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({70.f, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(at);
			_chanceInput = input(2, at, false, 5, "0123456789", 50.f, 40.f);
			setInt(_chanceInput, 10);
			auto* sprite = ButtonSprite::create("Add", 0x32, 0, 0.7f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
			auto* add = MenuItemSpriteExtra::create(sprite, [this](Node*) { onAddChance(); });
			_buttonMenu->addChild(add);
			add->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(at)) + Vec2(95.f, 0.f));
			auto* panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setOpacity(0x32);
			panel->setContentSize({350.f, 90.f});
			_mainLayer->addChild(panel, -1);
			panel->setPosition(Vec2(c.x, c.y - 10.f));
			const Vec2 side = _buttonMenu->convertToNodeSpace(Vec2(c.x - 175.f, c.y - 10.f));
			auto arrow = [&](bool flipped, float dy, int delta) {
				auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
				s->setRotation(90.f);
				s->setFlippedY(flipped);
				s->setScale(0.5f);
				auto* b = MenuItemSpriteExtra::create(s, [this, delta](Node*) {   // 0x5d43b0 / 0x5d43d0
					_page = std::max(0, _page + delta);
					updateGroupIDButtons();
				});
				_buttonMenu->addChild(b);
				b->setPosition(side + Vec2(0.f, dy));
				b->setSizeMult(1.5f);
				return b;
			};
			_up = arrow(true, 20.f, -1);
			_down = arrow(false, -20.f, 1);
			const Vec2 a((c.x - _width * 0.5f) + 20.f, (c.y - _height * 0.5f) + 20.f);
			createMultiTriggerItems(a + Vec2(0.f, 30.f), a, Vec2((_width * 0.5f + c.x) - 76.f, a.y + 30.f));
			updateGroupIDButtons();
			_disableTextDelegate = false;
			return true;
		}
		bool onOwnText(int, GDTextInput*) override { return true; }   // (read when Add is pressed)

	private:
		struct Entry
		{
			int id = 0, chance = 0, count = 0;
		};
		std::vector<Entry> entries(bool& percent, int& total)
		{
			std::vector<Entry> r;
			percent = true;
			total = 0;
			if (_gameObject)
			{
				const auto& l = _gameObject->gd->intList;
				for (size_t i = 0; i + 3 < l.size(); i += 4)
				{
					r.push_back({l[i], l[i + 2], 1});
					total += l[i + 2];
				}
				return r;
			}
			for (EdObj* o : _gameObjects)
			{
				const auto& l = o->gd->intList;
				for (size_t i = 0; i + 3 < l.size(); i += 4)
				{
					total += l[i + 2];
					auto it = std::find_if(r.begin(), r.end(), [&](const Entry& e) { return e.id == l[i]; });
					if (it == r.end())
					{
						r.push_back({l[i], l[i + 2], 0});
						it = r.end() - 1;
					}
					if (it->chance != l[i + 2])
					{
						it->chance = -1;
						percent = false;
					}
					it->count++;
				}
			}
			for (const Entry& e : r)
				if (e.count < (int)_gameObjects.size()) percent = false;
			return r;
		}
		// 0x5d3830
		void updateGroupIDButtons()
		{
			for (MenuItemSpriteExtra* b : _buttons) b->removeFromParent();
			_buttons.clear();
			bool percent = true;
			int total = 0;
			const std::vector<Entry> list = entries(percent, total);
			const int count = (int)list.size();
			const int pages = (int)std::ceil((float)count / 5.f);
			const int last = std::max(pages - 2, 0);
			if (last < _page) _page = last;
			_up->setVisible(2 < pages);
			_down->setVisible(2 < pages);
			const int from = _page * 5, to = std::min(from + 10, count);
			const Vec2 c = centre();
			const Vec2 base = _buttonMenu->convertToNodeSpace(Vec2(c.x - 132.f, c.y + 10.f));
			for (int i = from; i < to; i++)
			{
				const Entry& e = list[i];
				const bool everywhere = _gameObject || (int)_gameObjects.size() <= e.count;
				const int pct = total ? (int)std::round(((float)e.chance / (float)total) * 100.f) : 0;
				char b[64];
				if (percent)
				{
					if (e.chance < 1) std::snprintf(b, sizeof b, "%i - ?\n?%%", e.id);
					else std::snprintf(b, sizeof b, "%i - %i\n%i%%", e.id, e.chance, pct);
				}
				else if (e.chance < 1) std::snprintf(b, sizeof b, "%i - ?", e.id);
				else std::snprintf(b, sizeof b, "%i - %i", e.id, e.chance);
				auto* s = ButtonSprite::create(b, 0x28, 0, 0.35f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString(everywhere ? "GJ_button_04.png" : "GJ_button_05.png"), 30.f);
				if (e.chance < 1) s->getLabel()->setColor(Color32(255, 150, 0, 255));
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onRemoveFromGroup(n->getTag()); });
				item->setTag(e.id);
				_buttonMenu->addChild(item);
				const int k = i - from;
				item->setPosition(base + Vec2((float)(k % 5) * 66.f, (float)((k / 5) * -38)));
				_buttons.push_back(item);
			}
		}
		// onRemoveFromGroup 0x5d4550 + callRemoveFromGroup 0x5d43e0 (the frame after)
		void onRemoveFromGroup(int tag)
		{
			if (_removing) return;
			for (MenuItemSpriteExtra* b : _buttons) b->setEnabled(false);
			_removing = true;
			_removeID = tag;
			scheduleOnce([this](float) {
				_removing = false;
				for (EdObj* o : targets())
				{
					auto& l = o->gd->intList;
					for (size_t i = 0; i + 3 < l.size(); i += 4)
						if (l[i] == _removeID)
						{
							l.erase(l.begin() + i, l.begin() + i + 4);
							gdobj::pairListSync(*o->gd);
							break;
						}
				}
				updateGroupIDButtons();
				_removeID = 0;
			}, 0.f, "randadv remove");
		}
		// onAddChance 0x5d4630
		void onAddChance()
		{
			const int id = std::clamp(std::atoi(_groupInput->getString().c_str()), 0, 9999);
			const int chance = std::atoi(_chanceInput->getString().c_str());
			if (id == 0 || chance <= 0) return;
			for (EdObj* o : targets())
			{
				auto& l = o->gd->intList;
				bool found = false;
				for (size_t i = 0; i + 3 < l.size(); i += 4)
					if (l[i] == id)
					{
						l[i + 2] += chance;
						found = true;
						break;
					}
				if (!found)
				{
					l.insert(l.end(), {id, id, chance, 0});
					gdobj::pairListSync(*o->gd);
				}
			}
			updateGroupIDButtons();
		}
		GDTextInput* _groupInput = nullptr;
		GDTextInput* _chanceInput = nullptr;
		MenuItemSpriteExtra* _up = nullptr;
		MenuItemSpriteExtra* _down = nullptr;
		std::vector<MenuItemSpriteExtra*> _buttons;
		int _page = 0, _removeID = 0;   // +0x420, +0x408
		bool _removing = false;         // +0x40c
	};

	// SetupSequenceTriggerPopup 0x5d8590
	class SetupSequenceTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.f, 300.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			auto* t = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Sequence Trigger");
			_mainLayer->addChild(t);
			t->setScale(0.7f);
			t->setPosition(Vec2(c.x, (_height * 0.5f + c.y) - 18.f));
			addCloseButton("OK");
			addHelpButton("Help", "Activates a <cg>sequence</c> of triggers. Every time it is called, the sequence is advanced one step.\n<cy>GroupID</c> is called the amount of times given by <cl>Count</c>.\n<cp>MinInt</c> is the minimum interval between each step.\n<cr>Mode Stop</c> stops the sequence at the end.\n<co>Mode Loop</c> restarts the sequence after ending.\n<ca>Mode Last</c> calls last group after the end.\n<cj>Reset Full and Reset Step</c> go back in the sequence if activation does not happen in a set time.", 1.f);
			const Vec2 at(c.x - 65.f, c.y + 82.f);
			createIDNameInput(1, -1, "GroupID:", at + Vec2(-60.f, 0.f), 0.7f, 6);
			vc(-2, "Count:", at + Vec2(60.f, 0.f), 0.7f, true, 2, 6, true, 0.f, 100.f);
			const Vec2 pad = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(at + Vec2(138.f, 0.f)));
			static const char* const kFrame[4] = {"edit_addCBtn_001.png", "edit_delCBtn_001.png", "edit_upBtn_001.png", "edit_upBtn_001.png"};
			static const char* const kBg[4] = {"GJ_button_01.png", "GJ_button_06.png", "GJ_button_05.png", "GJ_button_05.png"};
			for (int i = 0; i < 4; i++)
			{
				auto* s = Sprite::createWithSpriteFrameName(kFrame[i]);
				if (i == 2) s->setRotation(-90.f);
				else if (i == 3) s->setRotation(90.f);
				auto* bs = ButtonSprite::create(s, 32, 0, 32.f, 1.f, true, GameToolbox::getTextureString(kBg[i]), true);
				auto* item = MenuItemSpriteExtra::create(bs, [this, i](Node*) {
					if (i == 0) onAddChance();
					else if (i == 1) onDeleteSelected();
					else onChangeOrder(i);
				});
				item->useGDItemScale();
				item->setScale(0.6f);
				item->m_fUnselectedScale = 0.6f;
				_buttonMenu->addChild(item);
				item->setPosition(pad + Vec2((float)i * 32.f, 0.f));
				item->setTag(i);
			}
			auto* panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setOpacity(0x32);
			panel->setContentSize({370.f, 90.f});
			_mainLayer->addChild(panel, -1);
			panel->setPosition(Vec2(c.x, c.y + 14.f));
			const Vec2 b(c.x, c.y - 50.f);
			vc(0x1b5, "MinInt:", b + Vec2(-91.f, 0.f), 0.65f, false, 1, 6, false, 0.f, 0.f, 0, 0, 1, 2, false);
			vc(0x1b6, "Reset:", b + Vec2(91.f, 0.f), 0.65f, false, 1, 6, false, 0.f, 0.f, 0, 0, 1, 2, false);
			const int mode = (int)getValue(0x1b4);
			const int reset = (int)getValue(0x1b7);
			const Vec2 row = b + Vec2(-25.f, -34.f);
			createCustomToggleValueControl(0, mode == 0, false, "Mode\nStop", row + Vec2(-158.f, 0.f), false);
			createCustomToggleValueControl(1, mode == 1, false, "Mode\nLoop", row + Vec2(-79.f, 0.f), false);
			createCustomToggleValueControl(2, mode == 2, false, "Mode\nLast", row + Vec2(0.f, 0.f), false);
			createCustomToggleValueControl(100, reset != 1, false, "Reset\nFull", row + Vec2(79.f, 0.f), false);
			createCustomToggleValueControl(0x65, reset == 1, false, "Reset\nStep", row + Vec2(158.f, 0.f), false);
			createToggleValueControl(0x1f9, "Unique\nRemap", Vec2(c.x + 55.f, (c.y - _height * 0.5f) + 20.f), false);
			createMultiTriggerItemsDefaultHorizontal();
			updateGroupIDButtons();
			end();
			if (!hasStoredValue(-2) || storedValue(-2) == 0.f)
			{
				updateValueControls(-2, 1.f);
				valueChanged(-2, 1.f);
			}
			return true;
		}
		// 0x5d98e0
		void onCustomToggleTriggerValue(int tag) override
		{
			if (tag < 100)
			{
				for (int i = 0; i < 3; i++) customToggle(i)->toggle(tag == i);
				updateValue(0x1b4, (float)tag);
			}
			else
			{
				customToggle(100)->toggle(tag == 100);
				customToggle(0x65)->toggle(tag == 0x65);
				updateValue(0x1b7, (float)(tag - 100));
			}
		}

	private:
		// 0x5d99d0
		void updateGroupIDButtons()
		{
			const int selected = _selected ? _selected->getTag() : -1;
			_selected = nullptr;
			for (MenuItemSpriteExtra* b : _buttons) b->removeFromParent();
			_buttons.clear();
			if (!_gameObject) return;
			const auto& l = _gameObject->gd->intList;
			const size_t count = l.size() / 4;
			const bool big = 10 < count;
			const int perRow = big ? 10 : 5, step = big ? 0x23 : 0x42, width = big ? 0xf : 0x28;
			const float half = big ? 4.5f : 2.f;
			const Vec2 c = centre();
			const Vec2 base = _buttonMenu->convertToNodeSpace(Vec2(c.x - (float)step * half, c.y + 38.f));
			for (int i = 0; i < (int)count && i < 0x14; i++)
			{
				char b[64];
				std::snprintf(b, sizeof b, big ? "%i\n%i" : "%i-%i", l[i * 4], l[i * 4 + 2]);
				auto* s = ButtonSprite::create(b, width, 0, 0.35f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString(i == selected ? "GJ_button_03.png" : "GJ_button_04.png"), 30.f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onSelect(static_cast<MenuItemSpriteExtra*>(n)); });
				item->setTag(i);
				_buttonMenu->addChild(item);
				item->setPosition(base + Vec2((float)(i % perRow) * (float)step, std::floor((float)(i / perRow)) * -38.f));
				if (i == selected) _selected = item;
				_buttons.push_back(item);
			}
		}
		// 0x5d9e90
		void onSelect(MenuItemSpriteExtra* item)
		{
			if (_selected) static_cast<ButtonSprite*>(_selected->m_pSprite)->updateBGImage(GameToolbox::getTextureString("GJ_button_04.png"));
			if (_selected == item)
			{
				_selected = nullptr;
				return;
			}
			_selected = item;
			static_cast<ButtonSprite*>(item->m_pSprite)->updateBGImage(GameToolbox::getTextureString("GJ_button_03.png"));
		}
		// 0x5d9f10
		void onAddChance()
		{
			if (!_gameObject) return;
			const int group = (int)getValue(-1);
			int count = (int)getValue(-2);
			gdobj::GDObj& g = *_gameObject->gd;
			if (!_selected)
			{
				if (group < 1 || count < 1) return;
				g.intList.insert(g.intList.end(), {group, group, count, 0});
				gdobj::pairListSync(g);
				g.f<int>(0x7e8) = -1;
			}
			else
			{
				if (count == 0) return;
				const int i = _selected->getTag();
				if (i < 0 || (size_t)i * 4 + 3 >= g.intList.size()) return;
				g.intList[i * 4 + 2] = std::max(g.intList[i * 4 + 2] + count, 1);
				g.f<int>(0x7e8) = -1;
			}
			updateGroupIDButtons();
		}
		// 0x5da010
		void onChangeOrder(int tag)
		{
			if (!_selected || !_gameObject) return;
			auto& l = _gameObject->gd->intList;
			const int i = _selected->getTag(), n = (int)(l.size() / 4);
			if (n <= i || (i == n - 1 && tag == 3) || (i == 0 && tag != 3)) return;
			const int j = tag == 3 ? i + 1 : i - 1;
			for (int k = 0; k < 4; k++) std::swap(l[i * 4 + k], l[j * 4 + k]);
			_selected->setTag(j);
			updateGroupIDButtons();
		}
		// 0x5da100
		void onDeleteSelected()
		{
			if (!_gameObject) return;
			gdobj::GDObj& g = *_gameObject->gd;
			const int i = _selected ? _selected->getTag() : 0;
			if (0 <= i && (size_t)i * 4 + 3 < g.intList.size())
			{
				g.intList.erase(g.intList.begin() + i * 4, g.intList.begin() + i * 4 + 4);
				gdobj::pairListSync(g);
				g.f<int>(0x7e8) = -1;
			}
			_selected = nullptr;
			updateGroupIDButtons();
		}
		MenuItemSpriteExtra* _selected = nullptr;   // +0x3e8
		std::vector<MenuItemSpriteExtra*> _buttons;
	};
}

bool showTriggerPopup9(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0x5f0: return run(new SetupShakePopup(), obj, objs);
	case 0x78f: return run(new SetupTimeWarpPopup(), obj, objs);
	case 0x778: return run(new SetupRandTriggerPopup(), obj, objs);
	case 0x713: return run(new SetupInstantCountPopup(), obj, objs);
	case 0x80e: return run(new SetupCameraEdgePopup(), obj, objs);
	case 0x78b: return run(new SetupEndPopup(), obj, objs);
	case 0x63b: return run(new SetupTouchTogglePopup(), obj, objs);
	case 0x3ef: return run(new SetupOpacityPopup(), obj, objs);
	case 0x631: return run(new SetupAnimationPopup(), obj, objs);
	case 0xb6d: return run(new SetupCameraModePopup(), obj, objs);
	case 0x77c: return run(new SetupCameraOffsetTrigger(), obj, objs);
	case 2999: return run(new SetupMGTrigger(), obj, objs);
	case 0x543: return run(new SetupFollowPopup(), obj, objs);
	case 0x814: return run(new SetupRandAdvTriggerPopup(), obj, objs);
	case 0xe17: return run(new SetupSequenceTriggerPopup(), obj, objs);
	}
	return false;
}
