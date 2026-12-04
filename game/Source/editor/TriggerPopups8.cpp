// GD 2.2091's trigger popups, eighth batch: multi trigger, UI object, edit SFX / song (SetupAudioTriggerPopup). As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <cmath>
#include <string>

#include "ButtonSprite.h"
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
	// 0x5ff990: objects 200-203 and 1334 (speed portals)
	class MultiTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 200.0f, 120.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup");
			addCloseButton("OK");
			addHelpButton("Help", "<cy>Allow Multi</c> makes it so the object can be activated several times.", 1.0f);
			createToggleValueControl(0x57, "Allow Multi", Vec2(c.x - 30.0f, c.y + 10.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// 0x5ffd20
	class UIObjectSettingsPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("UI Object Settings");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Group ID</c> specify the objects to use for the UI. This is permanent from the start and cannot be edited.\n<cy>UI Target</c> is a single object used as a reference for the camera center. Camera Guide is a recommended tool.\n<cl>XRef and YRef</c> are reference points for aligning the object.\n<cp>Relative</c> makes UI positions scale with aspect ratio.", 1.0f);
			createIDNameInput(1, 0x33, "Group ID:", c + Vec2(-80.0f, 60.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "UI Target:", c + Vec2(80.0f, 60.0f), 0.8f, 6, 0, 0, false);
			Vec2 b(c.x - 25.f, c.y - 10.f);
			const int x = (int)getValue(0x181), y = (int)getValue(0x182);
			addInfoLabel("XRef:", 0.5f, b + Vec2(-125.f, 0.f), 0);
			createCustomToggleValueControl(1, x == 1 || x == 0, false, "Auto", b + Vec2(-75.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(2, x == 2, false, "Center", b + Vec2(-25.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(3, x == 3, false, "Left", b + Vec2(25.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(4, x == 4, false, "Right", b + Vec2(75.f, 0.f), true, 0, 0);
			createToggleValueControl(0x183, "Relative", b + Vec2(150.f, 0.f), true, 0, 0, 1.0f);
			b.y -= 60.f;
			addInfoLabel("YRef:", 0.5f, b + Vec2(-125.f, 0.f), 0);
			createCustomToggleValueControl(5, y == 5 || y == 0, false, "Auto", b + Vec2(-75.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(6, y == 6, false, "Center", b + Vec2(-25.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(7, y == 7, false, "Bottom", b + Vec2(25.f, 0.f), true, 0, 0);
			createCustomToggleValueControl(8, y == 8, false, "Top", b + Vec2(75.f, 0.f), true, 0, 0);
			createToggleValueControl(0x184, "Relative", b + Vec2(150.f, 0.f), true, 0, 0, 1.0f);
			end();
			return true;
		}
		// 0x6008f0
		void onCustomToggleTriggerValue(int tag) override
		{
			const bool first = tag < 5;
			updateValue(first ? 0x181 : 0x182, (float)tag);
			for (int i = first ? 1 : 5, n = i + 4; i < n; i++)
				if (auto* t = customToggle(i)) t->toggle(tag == i);
		}
	};

	// 0x5da530 .. 0x5dbae0: what the SFX, song and edit popups share
	class SetupAudioTriggerPopup : public Popup
	{
	protected:
		// 0x5da8f0
		void addProxVolControls(int page)
		{
			const Vec2 c = centre();
			const Vec2 b(c.x, c.y + 42.f);
			createIDNameInput(1, 0x33, "Group ID 1:", c + Vec2(-80.f, 80.f), 0.65f, 6, 0, page, false);
			createIDNameInput(1, 0x47, "Group ID 2:", c + Vec2(80.f, 80.f), 0.65f, 6, 9, page, false);
			vc(0x1a5, "VolNear:", b + Vec2(-91.f, -0.f), 0.65f, false, 1, 6, false, 0.f, 1.f, page, 0, 1, 2, false);
			vc(0x1a8, "MinDist:", b + Vec2(91.f, -0.f), 0.65f, false, 2, 6, false, 0.f, 100.f, page, 0, 1, 0, false);
			vc(0x1a6, "VolMed:", b + Vec2(-91.f, -30.f), 0.65f, false, 1, 6, false, 0.f, 1.f, page, 0, 1, 2, false);
			vc(0x1a9, "Dist2:", b + Vec2(91.f, -30.f), 0.65f, false, 2, 6, false, 0.f, 100.f, page, 0, 1, 0, false);
			vc(0x1a7, "VolFar:", b + Vec2(-91.f, -60.f), 0.65f, false, 1, 6, false, 0.f, 1.f, page, 0, 1, 2, false);
			vc(0x1aa, "Dist3:", b + Vec2(91.f, -60.f), 0.65f, false, 2, 6, false, 0.f, 100.f, page, 0, 1, 0, false);
			createToggleValueControl(0x8a, "P1", b + Vec2(-170.f, -95.f), false, page, 0, 1.f);
			createToggleValueControl(0xc8, "P2", b + Vec2(-110.f, -95.f), false, page, 0, 1.f);
			createToggleValueControl(0x1ac, "Cam", b + Vec2(-50.f, -95.f), false, page, 0, 1.f);
			static const struct { const char* frame; float rotation; } kModes[7] = {
				{"edit_areaModeBtn04_001.png", 0.f}, {"edit_areaModeBtn01_001.png", 0.f}, {"edit_areaModeBtn03_001.png", 180.f}, {"edit_areaModeBtn03_001.png", 0.f},
				{"edit_areaModeBtn01_001.png", 90.f}, {"edit_areaModeBtn03_001.png", 90.f}, {"edit_areaModeBtn03_001.png", -90.f}};
			const int mode = (int)getValue(0x1ca);
			for (int i = 0; i < 7; i++)
			{
				auto* top = Sprite::createWithSpriteFrameName(kModes[i].frame);
				top->setRotation(kModes[i].rotation);
				auto* sprite = ButtonSprite::create(top, 0x20, 0, 32.f, 1.f, true, GameToolbox::getTextureString(i == mode ? "GJ_button_02.png" : "GJ_button_04.png"), true);
				auto* item = MenuItemSpriteExtra::create(sprite, [this](Node* n) { onProxMode(n->getTag()); });
				item->setTag(i);
				pageItems(page).push_back(item);
				_modes.push_back({item, sprite});
				top->setScale(1.8f);
				top->setPosition(Vec2(item->getContentSize().width * 0.5f, item->getContentSize().height * 0.5f));
				item->useGDItemScale();
				item->m_fUnselectedScale = 0.6f;
				item->m_fSelectedScale = 0.6f * item->m_fScaleMult;
				item->setScale(0.6f);
				_buttonMenu->addChild(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(Vec2((float)(i % 4) * 30.0000019f + c.x + 60.f, (float)(i < 4 ? 0 : -30) + (c.y - 54.f))));
			}
			toggleGroup(0x1ac, getValue(0x1ac) != 0.f);
			updateSpecialGroup();
		}
		// 0x5dbae0
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x8a || tag == 200)
			{
				if (value != 0.f) clearValue(0x1ac);
			}
			else
			{
				if (tag != 0x1ac) return;
				toggleGroup(0x1ac, value != 0.f);
				if (value != 0.f)
				{
					clearValue(0x8a);
					clearValue(200);
				}
			}
			updateSpecialGroup();
		}

	private:
		// 0x5db980
		void onProxMode(int tag)
		{
			updateValue(0x1ca, (float)tag);
			for (auto& [item, sprite] : _modes) sprite->updateBGImage(GameToolbox::getTextureString(item->getTag() == tag ? "GJ_button_02.png" : "GJ_button_04.png"));
		}
		// 0x5dba60
		void updateSpecialGroup() { toggleGroup(9, getValue(0x8a) == 0.f && getValue(200) == 0.f && getValue(0x1ac) == 0.f); }
		std::vector<std::pair<MenuItemSpriteExtra*, ButtonSprite*>> _modes;   // +0x3e8
	};

	// 0x5dec00
	class SetupSFXEditPopup : public SetupAudioTriggerPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, bool song)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle(song ? "Edit Song Trigger" : "Edit SFX Trigger");
			addCloseButton("OK");
			addHelpButton("Help", song ? "Lets you <cg>edit</c> the properties of a song in a specified <cy>Channel</c>.\nPage 2 lets you change the volume depending on proximity.\n<cl>Group ID 1</c> is the target that volume is calculated around. Use the arrow buttons to define which direction it works in.\nBy default, the player changes the volume depending on how close they are to this group. You can also use <cp>Group ID 2</c> on an object to make this object control volume." : "Lets you <cg>edit</c> the properties of a sound effect. Use <cy>Group ID</c>, <cl>SFXGroup</c>, or <cp>Unique ID</c> to refer to the correct one.\nPage 2 lets you change the volume depending on proximity.\n<cr>Group ID 1</c> is the target that volume is calculated around. Use the arrow buttons to define which direction it works in.\nBy default, the player changes the volume depending on how close they are to this group. You can also use <co>Group ID 2</c> on an object to make this object control volume.", 1.0f);
			createMultiTriggerItemsDefault();
			if (!song)
			{
				createIDNameInput(1, 0x1c9, "Group ID:", c + Vec2(-110.0f, 80.0f), 0.65f, 6, 0, 0, false);
				vc(0x1c7, "SFXGroup:", c + Vec2(0.0f, 80.0f), 0.65f, true, 2, 0xa, true, -100.0f, 100.0f, 0, 0, 0, 0, false);
				vc(0x1a0, "Unique ID:", c + Vec2(110.0f, 80.0f), 0.65f, true, 3, 0xa, true, 0.0f, 100.0f, 0, 0, 0, 0, false);
			}
			else vc(0x1b0, "Channel:", c + Vec2(0.0f, 80.0f), 0.65f, true, 3, 0xa, true, 0.0f, 4.0f, 0, 0, 0, 2, false);
			const Vec2 b(c.x, c.y + 35.f);
			vc(0xa, "Duration:", b + Vec2(-84.5f, -0.f), 0.65f, false, 1, 6, false, 0.0f, 2.0f, 0, 0, 1, 2, false);
			vc(0x194, "Speed:", b + Vec2(-84.5f, -35.75f), 0.65f, false, 2, 6, false, -12.0f, 12.0f, 0, 0, 1, 2, false);
			vc(0x196, "Volume:", b + Vec2(-84.5f, -71.5f), 0.65f, false, 1, 6, false, 0.0f, 2.0f, 0, 0, 1, 2, false);
			createToggleValueControl(0x1a1, "Stop", b + Vec2(34.5f, -0.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x19e, "Stop\nLoop", b + Vec2(114.5f, -0.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1a3, "Change Speed", b + Vec2(34.5f, -35.75f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1a2, "Change Volume", b + Vec2(34.5f, -71.5f), false, 0, 0, 1.0f);
			addProxVolControls(1);
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			end();
			return true;
		}
	};
}

bool showTriggerPopup8(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 200: case 201: case 202: case 203: case 0x536: return run(new MultiTriggerPopup(), obj, objs);
	case 0xe1d: return run(new UIObjectSettingsPopup(), obj, objs);
	case 0xe13: case 0xe15:
	{
		auto* p = new SetupSFXEditPopup();
		if (!p->init(obj, objs, id == 0xe15))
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
