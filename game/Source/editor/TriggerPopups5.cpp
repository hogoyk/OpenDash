// GD 2.2091's trigger popups, fifth batch: coin, teleport, gameplay rotate / offset, options, target id. As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <algorithm>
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
	// 0x605de0
	class SetupCoinLayer : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 220.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Coin");
			addCloseButton("OK");
			addHelpButton("Help", "Target ID will be spawn triggered when collected.", 1.0f);
			createIDNameInput(1, 0x33, "Target ID:", c + Vec2(0.0f, 30.0f), 0.8f, 6, 0, 0, false);
			vc(0xc, "Unique ID:", c + Vec2(0.0f, -30.0f), 0.8f, true, 2, 0xa, true, 0.0f, 9999.0f, 0, 0, 0, 0, false);
			end();
			return true;
		}
	};

	// 0x598dd0: Stop Area (0xbd0) and Visibility Link (0xe4e)
	class SetTargetIDLayer : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, const std::string& title, const std::string& label, int id)
		{
			if (!initTrigger(obj, objs, 300.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			_max = 9999;
			begin();
			addTitle(title);
			addCloseButton("OK");
			addHelpButton("Help", id == 0xe4e ? "Ensures <cg>visibility</c> of every object in <cy>Group ID</c>. If one object in the group is visible, all object will be visible even if offscreen.\nProcessed at level load and cannot be disabled after." : "<cg>Stops</c> an Area trigger using <cy>Effect ID</c>.", 1.0f);
			createIDNameInput(id == 0xbd0 ? 5 : 1, 0x33, label, c, 1.0f, 6, 0, 0, false);
			if (id != 0xe4e) createMultiTriggerItemsDefault();
			end();
			return true;
		}
		// 0x5992e0
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0x33) return;
			if (value < 0.f) updateValue(0x33, 0.f);
			else if ((float)_max < value) updateValue(0x33, (float)_max);
			else updateEditorLabel();
		}

	private:
		int _max = 9999;   // +0x3f0 (+0x3ec = 0)
	};

	// 0x5d65a0
	class SetupRotateGameplayPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Rotate Gameplay");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>VelMod</c> modifies the velocity after switching rotation.\n<cy>Override Velocity</c> sets the velocity instead of multiplying.\n<cl>Change Channel</c> allows you to specify which channel to switch to after rotating. Triggers in a given channel will only be activated when the player is in that channel. You can use <cp>Channel Only</c> to exclude gameplay rotation.\nThe <cr>Rotate Gameplay</c> trigger direction determines how the channel's triggers are sorted. Upwards means smaller Y values are triggered first, right means smaller X values are triggered first, and so on.\n<co>Instant Offset</c> makes the camera update instantly when switching gameplay to the opposite direction.", 0.9f);
			const Vec2 a(c.x - 25.f, c.y + 85.f), b(c.x, c.y + 85.f);
			createToggleValueControl(0xa9, "Edit\nVelocity", a + Vec2(-60.f, 0.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x248, "Override\nVelocity", a + Vec2(60.f, 0.f), false, 0, 0xa9, 1.0f);
			vc(0x246, "VelModX:", b + Vec2(-80.f, -42.f), 0.7f, false, 1, 6, false, -1.0f, 1.0f, 0, 0xa9, 1, 2, false);
			vc(0x247, "Y:", b + Vec2(80.f, -42.f), 0.7f, false, 1, 6, false, -1.0f, 1.0f, 0, 0xa9, 1, 2, false);
			createToggleValueControl(0xab, "Change\nChannel", a + Vec2(-60.f, -84.f), false, 0, 0, 1.0f);
			createToggleValueControl(0xac, "Channel\nOnly", a + Vec2(60.f, -84.f), false, 0, 0xab, 1.0f);
			const Vec2 d = b + Vec2(0.f, -146.f);
			vc(0xad, "Target Channel:", d, 0.8f, true, 3, 6, true, 0.0f, 9999.0f, 0, 0xab, 0, 2, false);
			createPlusButton(0xad, d + Vec2(75.f, 0.f), 0.8f, "", 0, 0xab);
			toggleGroup(0xab, getValue(0xab) != 0.f);
			toggleGroup(0xa9, getValue(0xa9) != 0.f);
			createToggleValueControl(0x170, "Instant\nOffset", Vec2((c.x + _width * 0.5f) - 72.f, (c.y - _height * 0.5f) + 50.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x249, "Dont\nSlide", Vec2((c.x + _width * 0.5f) - 72.f, ((c.y - _height * 0.5f) + 50.f) + 30.f), false, 0, 0, 1.0f);
			createMultiTriggerItemsDefault();
			end();
			return true;
		}
		// 0x5d6f70: the level's next free channel
		void onPlusButton(int) override
		{
			auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			if (ed) updateValue(0xad, (float)ed->nextFreeOrderChannel());
		}
		// 0x5d70f0
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0xab) toggleGroup(0xab, value != 0.f);
			else if (tag == 0xa9) toggleGroup(0xa9, value != 0.f);
		}
	};

	// 0x5d7160
	class SetupGameplayOffsetPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Gameplay Offset");
			addCloseButton("OK");
			addHelpButton("Help", "Change the offset between the player and the camera center. 0 = player will be placed in the center of the camera.", 1.0f);
			createMultiTriggerItemsDefault();
			const Vec2 b(c.x - 80.f, c.y + 55.f);
			vc(0x1c, "Offset X:", b, 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0x1c, 0, 2, false);
			vc(0x1d, "Offset Y:", b + Vec2(0.f, -60.f), 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0x1d, 0, 2, false);
			const int only = (int)getValue(0x65);
			createCustomToggleValueControl(1, only == 1, false, "X\nOnly", b + Vec2(105.f, -8.f), false, 0, 0);
			createCustomToggleValueControl(2, only == 2, false, "Y\nOnly", b + Vec2(105.f, -68.f), false, 0, 0);
			createToggleValueControl(0x3a, "Dont\nZoom", b + Vec2(180.f, -8.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x3b, "Dont\nZoom", b + Vec2(180.f, -68.f), false, 0, 0, 1.0f);
			auto* s = ButtonSprite::create("Default", 0x5a, 0, 0.4f, false, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
			auto* item = MenuItemSpriteExtra::create(s, [this](Node*) { onDefaultValues(); });
			_buttonMenu->addChild(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(Vec2((_width * 0.5f + c.x) - 40.f, (_height * 0.5f + c.y) - 25.f)));
			end();
			return true;
		}
		// 0x5d7960
		void onCustomToggleTriggerValue(int tag) override
		{
			const int v = (int)getValue(0x65) != tag ? tag : 0;
			if (auto* t = customToggle(1)) t->toggle(v == 1);
			if (auto* t = customToggle(2)) t->toggle(v == 2);
			updateValue(0x65, (float)v);
		}
		float inputToValue(int tag, float v) override { return (tag == 0x1c || tag == 0x1d) ? v * 3.f : v; }     // 0x5d7a80
		float valueToInput(int tag, float v) override { return (tag == 0x1c || tag == 0x1d) ? v / 3.f : v; }     // 0x5d7a60
		float sliderToValue(int tag, float v) override                                                           // 0x5d7a10
		{
			const float r = Popup::sliderToValue(tag, v);
			return (tag == 0x1c || tag == 0x1d) ? std::floor(r) * 3.f : r;
		}
		float valueToSlider(int tag, float v) override { return Popup::valueToSlider(tag, (tag == 0x1c || tag == 0x1d) ? v / 3.f : v); }   // 0x5d7a40

	private:
		// 0x5d78b0
		void onDefaultValues()
		{
			forceValue(0x1c, 75.f);
			forceValue(0x1d, 75.f);
		}
	};

	// 0x5cb7d0
	class SetupOptionsTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 300.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Options Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Lets you change various <cg>options</c>.\n<cy>Streak Additive</c> toggles blending of player trail and particles.\n<cl>Unlink Dual Gravity</c> allows dual players to switch gravity independently. By default they switch together.\n<cp>Disable P1 and P2 Controls</c> allows you to toggle controls for a specific player.\n<cg>Audio on Death</c> continues to play music and SFX after the player dies.\n<co>Boost Slide</c> increases sliding after a force is applied.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			const Vec2 top(c.x - 30.f, c.y + 100.f);
			_next = top;
			_page = 0;
			addOption(0x9f, "Streak\nAdditive");
			addOption(0xa1, "Hide Ground");
			addOption(0xc3, "Hide MG");
			addOption(0xa2, "Hide P1");
			addOption(0xa3, "Hide P2");
			addOption(0xa5, "Disable P1\nControls");
			addOption(0xc7, "Disable P2\nControls");
			_next = top;
			_page++;
			addOption(0xa0, "Unlink Dual\nGravity");
			addOption(0x214, "Hide\nAttempts");
			addOption(0x23f, "Audio on\nDeath");
			addOption(0x240, "No Death\nSFX");
			addOption(0x23d, "Edit Respawn\nTime");
			addOption(0x251, "Boost Slide");
			vc(0x23e, "Respawn Time", Vec2(c.x, _next.y - 5.f), 0.8f, false, 1, 0xa, false, 1.0f, 10.0f, 1, 0, 1, 1, false);
			_next.y -= 30.f;
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			end();
			return true;
		}
		// 0x5cc230
		void onCustomToggleTriggerValue(int tag) override
		{
			const int key = tag < 0 ? -tag : tag;
			const int sign = 0 < tag ? 1 : -1;
			const int v = (int)getValue(key) != sign ? sign : 0;
			updateValue(key, (float)v);
			if (auto* t = customToggle(key)) t->toggle(v == 1);
			if (auto* t = customToggle(-key)) t->toggle(v == -1);
		}

	private:
		// 0x5cbfc0
		void addOption(int tag, const std::string& text)
		{
			const int v = (int)getValue(tag);
			auto* label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
			label->setScale(0.3f);
			label->setAnchorPoint(Vec2(0.f, 0.5f));
			_mainLayer->addChild(label);
			label->setPosition(_next + Vec2(-100.f, 0.f));
			pageItems(_page).push_back(label);
			createCustomToggleValueControl(tag, v == 1, false, "On", _next + Vec2(40.f, 0.f), false, _page, 0);
			createCustomToggleValueControl(-tag, v == -1, false, "Off", _next + Vec2(100.f, 0.f), false, _page, 0);
			_next.y -= 30.f;
		}
		Vec2 _next;     // +0x3e8
		int _page = 0;  // +0x3f0
	};

	// 0x5f6820
	class SetupTeleportPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id, bool platformer)
		{
			if (!initTrigger(obj, objs, 420.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Teleport");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Teleports</c> to an object using <cy>Target GroupID</c>.\n<cl>Smooth Ease</c> makes the camera move slower.\n<cp>Static Force</c> lets you specify an exit force.\n<cr>Redirect Force</c> exits based on input force.\n<co>Save Offset</c> keeps the offset from entering when exiting.\n<cg>Redirect Dash</c> will rotate the dash to the exit rotation in platformer mode.", 1.0f);
			const Vec2 b(c.x, c.y + 75.f);
			createIDNameInput(1, 0x33, "Target GroupID:", b, 0.7f, 6, 0, 0, false);
			const Vec2 side = b + Vec2(130.f, 42.f);
			createToggleValueControl(0x37, "Smooth\nEase", side, false, 0, 0, 0.78f);
			createToggleValueControl(0x15f, "Save\nOffset", side + Vec2(0.f, -24.f), false, 0, 0, 0.78f);
			createToggleValueControl(0x160, "Ignore X", side + Vec2(0.f, -48.f), false, 0, 0, 0.78f);
			createToggleValueControl(0x161, "Ignore Y", side + Vec2(0.f, -72.f), false, 0, 0, 0.78f);
			createToggleValueControl(0x1d0, "Instant\nCamera", side + Vec2(0.f, -96.f), false, 0, 0, 0.78f);
			createToggleValueControl(0x1fe, "Snap\nGround", side + Vec2(0.f, -120.f), false, 0, 0, 0.78f);
			createToggleValueControl(0x24f, "Redirect\nDash", side + Vec2(0.f, -144.f), false, 0, 0, 0.78f);
			if (id != 0xbce)
			{
				const Vec2 p(c.x + 120.f, (c.y - _height * 0.5f) + 24.f);
				if (platformer) createToggleValueControl(0x1bc, "NO Multi\nActivate", p, false, 0, 0, 1.0f);
				else createToggleValueControl(99, "Multi\nActivate", p, false, 0, 0, 1.0f);
			}
			const Vec2 g(c.x - 140.f, (_height * 0.5f + c.y) - 20.f);
			auto* gravity = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Gravity");
			gravity->setScale(0.5f);
			_mainLayer->addChild(gravity);
			gravity->setPosition(g);
			static const char* const kGravity[3] = {"Normal", "Flipped", "Toggle"};
			for (int i = 1; i < 4; i++)
			{
				auto* t = createToggleButton(kGravity[i - 1], [this](MenuItemToggler* s) { onTeleportGravity(s); }, false, _buttonMenu, g + Vec2(-25.f, (float)(i * -25)), _mainLayer,
											 0.6f, 0.35f, 60.f, Vec2(6.f, 0.f), "bigFont.fnt", false, nullptr);
				t->_dontToggle = true;
				t->setTag(i);
				_gravity.push_back(t);
			}
			const Vec2 f = b + Vec2(-25.f, -60.f);
			auto* force = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Rotate Force");
			force->setScale(0.5f);
			_mainLayer->addChild(force);
			force->setPosition(f);
			createToggleValueControl(0x159, "Static\nForce", f + Vec2(-80.f, -30.f), false, 0, 0, 1.0f);
			createToggleValueControl(0x15b, "Redirect\nForce", f + Vec2(20.f, -30.f), false, 0, 0, 1.0f);
			const Vec2 low(c.x, c.y - 60.f);
			vc(0x15a, "Force:", low + Vec2(-50.f, 0.f), 0.6f, false, 1, 6, false, 0.f, 30.f, 0, 1, 0, 2, false);
			createToggleValueControl(0x1bb, "Additive", low + Vec2(50.f, 0.f), false, 0, 1, 1.0f);
			vc(0x15c, "Min:", low + Vec2(-120.f, 0.f), 0.6f, false, 1, 6, false, 0.f, 10.f, 0, 2, 0, 2, false);
			vc(0x15d, "Max:", low, 0.6f, false, 1, 6, false, 0.f, 30.f, 0, 2, 0, 2, false);
			vc(0x15e, "Mod:", low + Vec2(120.f, 0.f), 0.6f, false, 1, 6, false, 0.f, 2.f, 0, 2, 0, 2, false);
			createMultiTriggerItemsDefaultHorizontal();
			end();
			toggleGroup(1, getValue(0x159) != 0.f);
			toggleGroup(2, getValue(0x15b) != 0.f);
			return true;
		}
		// 0x5f7b00
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x159)
			{
				if (value != 0.f) clearValue(0x15b);
				toggleGroup(1, value != 0.f);
			}
			else if (tag == 0x15b)
			{
				if (value != 0.f) clearValue(0x159);
				toggleGroup(2, value != 0.f);
			}
		}

	protected:
		void afterDefaultValues() override { updateTeleportGravityState((int)getValue(0x162)); }   // 0x5f7ad0

	private:
		// 0x5f7c00
		void onTeleportGravity(MenuItemToggler* sender)
		{
			const int state = (int)getValue(0x162) != sender->getTag() ? sender->getTag() : 0;
			setStoredValue(0x162, (float)state);
			valueChanged(0x162, (float)state);
			updateTeleportGravityState(state);
		}
		// 0x5f7ca0
		void updateTeleportGravityState(int state)
		{
			for (MenuItemToggler* t : _gravity) t->toggle(t->getTag() == state);
		}
		std::vector<MenuItemToggler*> _gravity;   // +0x3e8
	};
}

bool showTeleportPopup(EdObj* obj, const std::vector<EdObj*>& objs, int id, bool platformer)
{
	auto* p = new SetupTeleportPopup();
	if (!p->init(obj, objs, id, platformer))
	{
		delete p;
		return false;
	}
	p->autorelease();
	p->show();
	return true;
}

bool showTriggerPopup5(EdObj* obj, const std::vector<EdObj*>& objs, int id, bool platformer)
{
	auto target = [&](const char* title, const char* label) {
		auto* p = new SetTargetIDLayer();
		if (!p->init(obj, objs, title, label, id))
		{
			delete p;
			return false;
		}
		p->autorelease();
		p->show();
		return true;
	};
	switch (id)
	{
	case 0x8e: return obj && run(new SetupCoinLayer(), obj, objs);
	case 0xb53: return run(new SetupOptionsTriggerPopup(), obj, objs);
	case 0xb54: return run(new SetupRotateGameplayPopup(), obj, objs);
	case 0xb55: return run(new SetupGameplayOffsetPopup(), obj, objs);
	case 0xbce: return showTeleportPopup(obj, objs, id, platformer);
	case 0xbd0: return target("Stop Area Trigger", "EffectID:");
	case 0xe4e: return target("Visibility Link", "GroupID:");
	}
	return false;
}
