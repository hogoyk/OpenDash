// GD 2.2091's trigger popups, third batch: as TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <string>

#include <fmt/format.h>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "LevelSettingsLayer.h"
#include "MenuItemSpriteExtra.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// 0x39a3a0
	class SetupEnterTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 330.0f, 200.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			// determineStartValues 0x39a980: +0x740 of the objects, 0 when they differ
			for (EdObj* e : targets())
			{
				const int v = e->gd->f<int>(0x740);
				if (_enterType < 0) _enterType = v;
				else if (_enterType != v) _enterType = 0;
			}
			addTitle("Enter Effect Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Target Enter Channel</c> lets you target only objects with a set Enter Channel.\n<cy>Enter and Exit Only</c> makes the effect only apply upon entering or exiting respectively.", 1.0f);
			createMultiTriggerItemsDefault();
			Label* out = nullptr;
			const Vec2 row(c.x, c.y - 25.f);
			_enter = createToggleButton("Enter\nOnly", [this](MenuItemToggler* t) { onEnterType(t); }, _enterType == 1, _buttonMenu, row + Vec2(-50.f, 0.f), _mainLayer, 0.7f, 0.35f, 110.f, Vec2(6.f, 0.f), "bigFont.fnt", false, &out);
			_exit = createToggleButton("Exit\nOnly", [this](MenuItemToggler* t) { onEnterType(t); }, _enterType == 2, _buttonMenu, row + Vec2(50.f, 0.f), _mainLayer, 0.7f, 0.35f, 110.f, Vec2(6.f, 0.f), "bigFont.fnt", false, &out);
			_enter->_dontToggle = true;
			_enter->setTag(1);
			_exit->_dontToggle = true;
			_exit->setTag(2);
			createIDNameInput(8, 0x158, "Target Enter Channel:", Vec2(c.x, (c.y-25.0f) + 50.0f), 0.7f, 6, 0, 0, false);
			end();
			return true;
		}

	private:
		// 0x39aa50
		void onEnterType(MenuItemToggler* sender)
		{
			_enterType = sender->getTag() == _enterType ? 0 : sender->getTag();
			_enter->toggle(_enterType == 1);
			_exit->toggle(_enterType == 2);
			for (EdObj* e : targets()) e->gd->f<int>(0x740) = _enterType;
		}

		int _enterType = -1;                 // m_enterType
		MenuItemToggler* _enter = nullptr;   // +0x3e8
		MenuItemToggler* _exit = nullptr;    // +0x3f0
	};

	// 0x5fb030
	class SetupTransformPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Scale Command");
			addCloseButton("OK");
			createMultiTriggerItemsCorner();
			addHelpButton("Help", "<cg>Scales</c> a specific <cy>Target Group ID</c>.\n<cl>Center Group ID</c> specifies a target object to use as the center. If none is set, all objects use their own center.\n<cp>Duration</c> specifies how long the scaling lasts.\n<cr>Div by Value X/Y</c> divides the current scale by the values.\n<co>Only Move</c> makes the objects move as if they were scaled.\n<ca>Relative Rotation</c> rotates the X- and Y-axis too.\n<cj>Relative Scale</c> bases scaling on the reference object.", 1.0f);
			createToggleValueControl(0x85, "Only\nMove", Vec2(c.x+(110.0f-_width * 0.5f), c.y+(50.0f-_height * 0.5f)), false, 0, 0, 1.0f);
			vc(0x96, "ScaleX:", c + Vec2(-100.0f, 105.0f), 0.9f, false, 1, 0xa, false, 0.5f, 2.0f, 0, 0, 0, 3, false);
			vc(0x97, "ScaleY:", c + Vec2(105.0f, 105.0f), 0.9f, false, 1, 0xa, false, 0.5f, 2.0f, 0, 0, 0, 3, false);
			createToggleValueControl(0x99, "Div by Value X", c + Vec2(-150.0f, 50.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x9a, "Div by Value Y", c + Vec2(55.0f, 50.0f), false, 0, 0, 1.0f);
			Vec2 b = Vec2((110.0f-c.x), (50.0f-c.y));
			createEasingControls(c + Vec2(-100.f, 20.f), 0.8f, 0, 0);  // check: -100.0,0.8,(?*0.5)
			vc(0xa, "Duration:", c + Vec2(-100.0f, -45.0f), 0.9f, false, 1, 0xa, false, 0.0f, 10.0f, 0, 0, 0, 2, false);
			createIDNameInput(1, 0x47, "Center Group ID:", c + Vec2(115.0f, -20.0f), 0.9f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "Target Group ID:", c + Vec2(115.0f, -90.0f), 0.9f, 6, 0, 0, false);
			createToggleValueControl(0x241, "Relative\nScale", Vec2(c.x + 50.0f, c.y+(20.0f-_height * 0.5f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x1c4, "Relative\nRotation", Vec2(c.x+(_width * 0.5f-85.0f), c.y+(20.0f-_height * 0.5f)), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// 0x606940
	class SetupAudioLineGuidePopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.0f, 250.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("BPM Guide");
			addCloseButton("OK");
			addHelpButton("Help", "Creates lines in the editor to help <cg>synchronize</c> to music.\n<cy>BPM</c> is beats per minute. The position is based on speed.\n<cl>BPB</c> is beats per bar. This adds more lines to each beat.", 1.0f);
			vc(0x1f2, "BPM", c + Vec2(-80.0f, 60.0f), 0.8f, false, 3, 0xa, false, 1.0f, 200.0f, 0, 0, 0, 0, false);
			vc(0x1f5, "BPB", c + Vec2(80.0f, 60.0f), 0.8f, false, 3, 0xa, false, 1.0f, 10.0f, 0, 0, 0, 0, false);
			vc(0xa, "Duration", c + Vec2(0.0f, -10.0f), 0.8f, false, 3, 0xa, false, 1.0f, 120.0f, 0, 0, 0, 0, false);
			createToggleValueControl(0x1f4, "Disable", Vec2(((c.x+_width * 0.5f)-35.0f), ((c.y-_height * 0.5f)+25.0f)), true, 0, 0, 1.0f);
			// 0x606e60..: Speed, the picker's icon below it
			const Vec2 at((c.x - _width * 0.5f) + 40.f, (c.y - _height * 0.5f) + 70.f);
			auto* label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Speed:");
			label->setScale(0.5f);
			label->setPosition(at);
			_mainLayer->addChild(label);
			_speedSprite = Sprite::createWithSpriteFrameName(selectSettingFrame(2, speedItem((int)getValue(0x1f3))));
			_speedSprite->setScale(0.6f);
			auto* item = MenuItemSpriteExtra::create(_speedSprite, [this](Node*) { onSpeed(); });
			fitItemToScaledSprite(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(at + Vec2(0.f, -34.f)));
			_buttonMenu->addChild(item);
			end();
			return true;
		}

	private:
		// frame order: 0 and 1 swapped against the speed (selectSettingClosed 0x6070e0)
		static int speedItem(int speed) { return speed == 0 ? 1 : speed == 1 ? 0 : speed; }
		// 0x607080
		void onSpeed()
		{
			showSelectSetting(2, (int)getValue(0x1f3), [this](int item) {
				_speedSprite->setSpriteFrame(selectSettingFrame(2, item));
				updateValue(0x1f3, (float)speedItem(item));
			});
		}
		Sprite* _speedSprite = nullptr;
	};

	// 0x608420
	class SetupArtSwitchPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id)
		{
			if (!initTrigger(obj, objs, 300.0f, 200.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			_type = id == 0xbd5 ? 0 : id == 0xbd6 ? 1 : 2;
			addTitle(_type == 0 ? "Change Background" : _type == 1 ? "Change Ground" : "Change Middleground");
			addCloseButton("OK");
			addHelpButton("Help", "Seems pretty obvious what this does.\n<cl>Why are you here?</c>", 1.0f);
			createMultiTriggerItemsDefault();
			const char* text = _type == 0 ? "BG:" : _type == 1 ? "G:" : "MG:";
			auto* label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
			label->setScale(0.6f);
			_mainLayer->addChild(label);
			label->setPosition(c + Vec2(0.f, 40.f));
			_sprite = Sprite::createWithSpriteFrameName(frame((int)getValue(0x215), _type));
			auto* item = MenuItemSpriteExtra::create(_sprite, [this](Node*) {
				showSelectArt(_type, (int)getValue(0x215), [this](int v) {
					updateValue(0x215, (float)v);
					_sprite->setSpriteFrame(frame(v, _type));
				});
			});
			fitItemToScaledSprite(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(c));
			_buttonMenu->addChild(item);
			end();
			return true;
		}

	private:
		// 0x6082a0
		static std::string frame(int v, int type)
		{
			if (type == 0) return fmt::format("bgIcon_{:02d}_001.png", std::clamp(v, 1, 0x3b));
			if (type == 1) return fmt::format("gIcon_{:02d}_001.png", std::clamp(v, 1, 0x16));
			if (type == 2) return fmt::format("mgIcon_{:02d}_001.png", std::clamp(v, 0, 3));
			return "mgIcon_00_001.png";
		}
		int _type = 0;               // +0x3f0
		Sprite* _sprite = nullptr;   // +0x3f8
	};

	// 0x59e890
	class SetupAdvFollowEditPhysicsPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addCloseButton("OK");
			createMultiTriggerItemsDefaultHorizontal();
			addTitle("Edit AdvFollow Object");
			addHelpButton("Help", "Lets you change the attributes of an active <cg>Advanced Follow</c> trigger.\n<cy>Target GID</c> is the objects that follow.\n<cl>X and Y Only</c> limit change to one axis.\n<cp>Mod X and Y</c> modify movement on their axis.\n<cr>Speed</c> modifies the speed.\n<co>Dir</c> modifies the direction.\nView the editor guide for more details.", 1.0f);
			createIDNameInput(getValue(0x217) != 0.f ? 6 : 1, 0x33, "Target GID:", Vec2(c.x - 88.0f, (c.y+110.0f) - 30.0f), 0.8f, 6, 0, 0, false);
			createToggleValueControl(0x132, "X\nOnly", Vec2(c.x + 15.0f, (c.y+110.0f) - 30.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x133, "Y\nOnly", Vec2(c.x + 100.0f, (c.y+110.0f) - 30.0f), false, 0, 0, 1.0f);
			vc(0x236, "Mod X:", Vec2(c.x - 122.0f, (c.y+110.0f) - 70.200005f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x237, "+-", Vec2(c.x + 22.0f, (c.y+110.0f) - 70.200005f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x238, "Mod Y:", Vec2(c.x - 122.0f, (c.y+110.0f) - 98.600006f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x239, "+-", Vec2(c.x + 22.0f, (c.y+110.0f) - 98.600006f), 0.6f, false, 1, 6, false, -1.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x12c, "Speed:", Vec2(c.x - 122.0f, (c.y+110.0f) - 127.000008f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x12d, "+-", Vec2(c.x + 22.0f, (c.y+110.0f) - 127.000008f), 0.6f, false, 1, 6, false, 0.0f, 1.0f, 1, 0, 1, 2, false);
			createIDNameInput(1, 0x230, "", Vec2(c.x + 172.0f, (c.y+110.0f) - 127.000008f), 0.6f, 6, 0, 1, true);
			vc(0x233, "Dir:", Vec2(c.x - 122.0f, (c.y+110.0f) - 155.400009f), 0.6f, false, 2, 6, false, -180.0f, 180.0f, 1, 0, 1, 2, false);
			vc(0x234, "+-", Vec2(c.x + 22.0f, (c.y+110.0f) - 155.400009f), 0.6f, false, 2, 6, false, 0.0f, 360.0f, 1, 0, 1, 2, false);
			createIDNameInput(1, 0x235, "", Vec2(c.x + 172.0f, (c.y+110.0f) - 155.400009f), 0.6f, 6, 0, 1, true);
			createToggleValueControl(0x217, "Target\nControl ID", Vec2(c.x - 140.0f, (c.y+110.0f) - 183.800018f), false, 2, 0, 1.0f);
			createToggleValueControl(0x23a, "Redirect\nDir", Vec2(c.x + 10.0f, (c.y+110.0f) - 183.800018f), false, 2, 0, 1.0f);
			end();
			return true;
		}

	protected:
		// 0x59f6f0
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x132)
			{
				if (value != 0.f) clearValue(0x133);
			}
			else if (tag == 0x133)
			{
				if (value != 0.f) clearValue(0x132);
			}
			else if (tag == 0x217)
				setIDInputType(0x33, value != 0.f ? 6 : 1);
		}
	};

	// 0x59f930
	class SetupAdvFollowRetargetPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addCloseButton("OK");
			createMultiTriggerItemsDefault();
			addTitle("Re-Target AdvFollow Trigger");
			addHelpButton("Help", "Lets you change the target of an active <cg>Advanced Follow</c> trigger.\n<cy>Target GID</c> is the objects that follow <cl>Follow GID</c>.\nYou can also follow the player using <cp>P1 and P2</c> or the center of the screen using <cr>C</c>.\nView the editor guide for more details. ", 1.0f);
			createIDNameInput(getValue(0x217) != 0.f ? 6 : 1, 0x33, "Target GID:", Vec2(c.x - 88.0f, (c.y+30.0f)), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "Follow GID:", Vec2(c.x + 88.0f, (c.y+30.0f)), 0.8f, 6, 0, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2(c.x + 18.0f, (c.y+30.0f) - 56.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x + 78.0f, (c.y+30.0f) - 56.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc9, "C", Vec2(c.x + 138.0f, (c.y+30.0f) - 56.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x217, "Target\nControl ID", Vec2(c.x - 120.0f, (c.y+30.0f) - 56.0f), false, 2, 0, 1.0f);
			end();
			return true;
		}

	protected:
		// updateDefaultTriggerValues 0x59cb00
		void afterDefaultValues() override
		{
			if (!inputNode(0x47)) return;
			if (getValue(0x8a) != 0.f) setInputText(0x47, "P1");
			else if (getValue(200) != 0.f) setInputText(0x47, "P2");
			else if (getValue(0xc9) != 0.f) setInputText(0x47, "C");
		}
		// 0x5a0040
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0x8a && tag != 200 && tag != 0xc9)
			{
				if (tag == 0x217) setIDInputType(0x33, value == 0.f ? 1 : 6);
				return;
			}
			valueChanged(0x47, 0.f);
			std::string text = "0";
			if (value != 0.f)
			{
				if (tag != 0x8a) clearValue(0x8a);
				if (tag != 200) clearValue(200);
				if (tag != 0xc9) clearValue(0xc9);
				text = tag == 0x8a ? "P1" : tag == 200 ? "P2" : "C";
			}
			setInputText(0x47, text);
		}
	};

	// 0x5b9c70
	class SetupKeyframeAnimPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Keyframe Anim");
			addCloseButton("OK");
			addHelpButton("Help", "Sets up a <cg>keyframe animation</c> using <cy>Animation Group ID</c>.\nUse <cl>Target ID</c> to specify a different target than the one set in the Keyframe trigger.\nThe animation itself is made in the Keyframe trigger.\nBy default, objects choose their own center for scaling and rotation, but you can set one using <cp>Parent ID</c>.\nOn page 2, you can put modifiers for the keyframe sequence.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x4c, "Animation Group ID", Vec2(c.x, (c.y+60.0f)), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "Target ID", Vec2(c.x - 85.0f, (c.y+60.0f) - 70.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "Parent ID", Vec2(c.x + 85.0f, (c.y+60.0f) - 70.0f), 0.8f, 6, 0, 0, false);
			vc(0x208, "Time Mod:", Vec2(c.x, (c.y+60.0f)), 0.7f, false, 1, 6, false, 0.0f, 1.0f, 1, 0, 1, 2, false);
			vc(0x209, "Position X Mod:", Vec2(c.x, (c.y+60.0f) - 30.0f), 0.7f, false, 1, 6, false, -2.0f, 2.0f, 1, 0, 1, 2, false);
			vc(0x221, "Position Y Mod:", Vec2(c.x, (c.y+60.0f) - 60.0f), 0.7f, false, 1, 6, false, -2.0f, 2.0f, 1, 0, 1, 2, false);
			vc(0x20a, "Rotation mod:", Vec2(c.x, (c.y+60.0f) - 90.0f), 0.7f, false, 1, 6, false, -2.0f, 2.0f, 1, 0, 1, 2, false);
			vc(0x20b, "Scale X Mod:", Vec2(c.x, (c.y+60.0f) - 120.0f), 0.7f, false, 1, 6, false, -2.0f, 2.0f, 1, 0, 1, 2, false);
			vc(0x222, "Scale Y Mod:", Vec2(c.x, (c.y+60.0f) - 150.0f), 0.7f, false, 1, 6, false, -2.0f, 2.0f, 1, 0, 1, 2, false);
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			end();
			return true;
		}
	};
}

bool showTriggerPopup3(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0x16: case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
	case 0x37: case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x77b:
		return run(new SetupEnterTriggerPopup(), obj, objs);
	case 0x813: return run(new SetupTransformPopup(), obj, objs);
	case 0xe3a: return run(new SetupAudioLineGuidePopup(), obj, objs);
	case 0xe4c: return run(new SetupAdvFollowEditPhysicsPopup(), obj, objs);
	case 0xe4d: return run(new SetupAdvFollowRetargetPopup(), obj, objs);
	case 0xbd9: return run(new SetupKeyframeAnimPopup(), obj, objs);
	case 0xbd5:
	case 0xbd6:
	case 0xbd7:
	{
		auto* p = new SetupArtSwitchPopup();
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
	return false;
}
