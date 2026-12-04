// GD 2.2091's Edit Special popups: Dash Orb, Counter Label, Rotate, Pickup, Animation Settings. As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <string>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// SetupDashRingPopup
	class SetupDashRingPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 240.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Dash Orb");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Speed</c> changes the speed of the dash.\n<cy>End Boost</c> is the force applied when the dash stops.\n<cl>Max Duration</c> will end the dash automatically after this time.\n<co>Allow Collide</c> makes the dash not end on collision.\n<cp>Stop Slide</c> will limit the end momentum.", 1.f);
			vc(0x24a, "Speed", Vec2(c.x, c.y + 70.f), 0.8f, false, 1, 6, false, 0.f, 2.f, 0, 0, 1, 2, false);
			vc(0x24c, "End Boost", Vec2(c.x, (c.y + 70.f) - 40.f), 0.8f, false, 1, 6, false, 0.f, 2.f, 0, 0, 1, 2, false);
			vc(0x24e, "Max Duration", Vec2(c.x, (c.y + 70.f) - 80.f), 0.8f, false, 1, 6, false, 0.f, 2.f, 0, 0, 1, 2, false);
			createToggleValueControl(0x24b, "Allow\nCollide", Vec2(c.x - 80.f, (c.y + 70.f) - 120.f), false);
			createToggleValueControl(0x24d, "Stop\nSlide", Vec2(c.x + 20.f, (c.y + 70.f) - 120.f), false);
			createToggleValueControl(0x1bc, "NO Multi\nActivate", Vec2((c.x - _width * 0.5f) + 20.f, (c.y - _height * 0.5f) + 25.f), false);
			end();
			return true;
		}
	};

	// SetItemIDLayer 0x597fb0
	class SetItemIDLayer : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 260.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Counter Label");
			addCloseButton("OK");
			addHelpButton("Help", "Displays a set <cg>counter</c> value depending on the setting. By default it displays <cy>Item ID</c>.\nUse <cl>Time Counter</c> to make it function as a timer.\n<cp>MainTime</c> shows the exact game time.\nUse <cr>Points</c> to show linked collectables.\n<co>Attempts</c> displays the current attempt.\n<ca>Left and Right Align</c> changes the alignment of the display.", 1.f);
			createIDNameInput(getValue(0x1d2) != 0.f ? 4 : 2, 0x50, "ItemID", c + Vec2(-60.f, 50.f), 0.8f, 6);
			createToggleValueControl(0x1d2, "Time\nCounter", c + Vec2(-60.f, 0.f), false);
			createToggleValueControl(0x185, "Seconds\nOnly", c + Vec2(60.f, 0.f), false);
			const int align = (int)getValue(0x187);
			createCustomToggleValueControl(1, align == 1, false, "Left\nAlign", c + Vec2(60.f, 80.f), false);
			createCustomToggleValueControl(2, align == 2, false, "Right\nAlign", c + Vec2(60.f, 40.f), false);
			const int special = (int)getValue(0x186);
			createCustomToggleValueControl(-1, special == -1, false, "MainTime", c + Vec2(-90.f, -60.f), true);
			createCustomToggleValueControl(-2, special == -2, false, "Points", c + Vec2(-15.f, -60.f), true);
			createCustomToggleValueControl(-3, special == -3, false, "Attempts", c + Vec2(60.f, -60.f), true);
			end();
			return true;
		}
		// 0x598770
		void onCustomToggleTriggerValue(int tag) override
		{
			if (1u < (unsigned)tag - 1u)
			{
				int v = tag;
				if (v == (int)getValue(0x186)) v = 0;
				updateValue(0x186, (float)v);
				for (int t : {-1, -2, -3})
					if (auto* b = customToggle(t)) b->toggle(v == t);
				forceValue(0x50, 0.f);
				return;
			}
			int v = tag;
			if (v == (int)getValue(0x187)) v = 0;
			updateValue(0x187, (float)v);
			for (int t : {1, 2})
				if (auto* b = customToggle(t)) b->toggle(v == t);
		}
		// 0x598910
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x186) toggleGroup(0x186, value == -1.f);
			else if (tag == 0x1d2 && inputNode(0x50)) setIDInputType(0x50, value != 0.f ? 4 : 2);
		}
	};

	// SetupRotatePopup
	class SetupRotatePopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 240.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Edit Rotate Action");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Default</c> uses the default rotation values.\n<cy>Custom</c> lets you specify degrees per second.\n<cl>Disable</c> stops rotation completely.", 1.f);
			const int mode = getValue(0x62) != 0.f ? 1 : getValue(0x61) != 0.f ? 2 : 0;
			createCustomToggleValueControl(0, mode == 0, false, "Default", Vec2(c.x - 70.f, c.y + 50.f), true);
			createCustomToggleValueControl(2, mode == 2, false, "Custom", Vec2(c.x, c.y + 50.f), true);
			createCustomToggleValueControl(1, mode == 1, false, "Disable", Vec2(c.x + 70.f, c.y + 50.f), true);
			vc(0x61, "Degrees/s:", Vec2(c.x, (c.y + 50.f) - 60.f), 0.8f, false, 2, 4, false, -360.f, 360.f, 0, 2, 0, 3, false);
			toggleGroup(2, mode == 2);
			end();
			return true;
		}
		// 0x5d81c0
		void onCustomToggleTriggerValue(int tag) override
		{
			forceValue(0x61, 0.f);
			if (tag == 0 || tag == 2) forceValue(0x62, 0.f);
			else if (tag == 1) forceValue(0x62, 1.f);
			toggleGroup(2, tag == 2);
			for (int t : {0, 2, 1})
				if (auto* b = customToggle(t)) b->toggle(tag == t);
		}
	};

	// SetupInteractObjectPopup
	class SetupInteractObjectPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.f, 280.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Edit Pickup");
			addCloseButton("OK");
			addHelpButton("Help", "Sets the object to be a <cg>pickup</c> collectable for <cy>ItemID</c>.\n<cl>Points</c> is how much it increases the count of that ItemID.\n<cp>Toggle Trigger</c> lets you toggle or spawn a specific group when collected.\n<cr>Particle</c> lets you refer to a custom particles to spawn when collected.\n<co>No Anim</c> disables the animation upon collection.", 1.f);
			createToggleValueControl(0x17d, "Pickup\nItem", Vec2(c.x - 130.f, c.y + 70.f), false);
			createIDNameInput(2, 0x50, "ItemID", Vec2(c.x, c.y + 70.f), 0.7f, 6, 1);
			createToggleValueControl(0x4e, "Sub\nCount", Vec2(c.x + 85.f, c.y + 70.f), false, 0, 1);
			createToggleValueControl(0x17e, "Toggle\nTrigger", Vec2(c.x - 130.f, (c.y + 70.f) - 60.f), false);
			createIDNameInput(1, 0x33, "Group ID", Vec2(c.x, (c.y + 70.f) - 60.f), 0.7f, 6, 2);
			createToggleValueControl(0x38, "Enable\nGroup", Vec2(c.x + 85.f, (c.y + 70.f) - 60.f), false, 0, 2);
			vc(0x1b8, "Particle", Vec2(c.x - 100.f, ((c.y + 70.f) - 120.f) - 5.f), 0.7f, true, 3, 6, true, 0.f, 100.f);
			vc(0x17f, "Points", Vec2(c.x + 100.f, ((c.y + 70.f) - 120.f) - 5.f), 0.7f, true, 2, 8, true, 0.f, 100.f);
			createToggleValueControl(0x1cf, "No\nAnim", Vec2(c.x - 130.f, (c.y + 70.f) - 180.f), false);
			end();
			updateItems();
			return true;
		}
		// 0x5b98f0
		void onValueChanged(int tag, float value) override
		{
			if ((unsigned)tag - 0x17du < 2u) updateItems();
			if (tag == 0x1cf) updateValue(0x1ce, value);
		}

	private:
		void updateItems()   // 0x5b9870
		{
			toggleGroup(1, getValue(0x17d) != 0.f);
			toggleGroup(2, getValue(0x17e) != 0.f);
		}
	};

	// SetupAnimSettingsPopup
	class SetupAnimSettingsPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.f, 240.f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Edit Animation Settings");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Disable Anim Shine</c> removes the white flash at the start of the animation for some animated objects.\n<cy>Use Speed</c> lets you set a custom animation speed.\nUse <cl>Animate On Trigger</c> to toggle on with Animate trigger.\n<cp>Only If Active</c> only does this if the object is active.\n<cr>Single Frame</c> lets you select a specific frame of the animation.\n<co>Offset Anim</c> will offset the animation the value of <cr>single frame</c>.", 1.f);
			createToggleValueControl(0x6a, "Randomize\nStart", c + Vec2(-165.f, 60.f), false);
			createToggleValueControl(0x7a, "Use\nSpeed", c + Vec2(-40.f, 60.f), false);
			createToggleValueControl(0x7b, "Animate\non Trigger", c + Vec2(85.f, 60.f), false);
			createToggleValueControl(0x7e, "Disable\ndelayed\nloop", c + Vec2(-165.f, 20.f), false);
			createToggleValueControl(0x7f, "Disable\nAnimShine", c + Vec2(-40.f, 20.f), false);
			createToggleValueControl(0xd6, "Only if\nactive", c + Vec2(85.f, 20.f), false);
			vc(0x6b, "Speed:", c + Vec2(-100.f, -30.f), 0.8f, false, 1, 6, false, -2.f, 2.f);
			vc(0x1ce, "Single Frame:", c + Vec2(100.f, -45.f), 0.8f, true, 3, 3, true, 0.f, 20.f);
			createToggleValueControl(0x250, "Offset\nAnim", c + Vec2(85.f, -95.f), false);
			end();
			return true;
		}
	};
}

bool showSpecialPopup2(SpecialPopup kind, EdObj* obj, const std::vector<EdObj*>& objs)
{
	switch (kind)
	{
	case SpecialPopup::DashRing: return run(new SetupDashRingPopup(), obj, objs);
	case SpecialPopup::ItemID: return run(new SetItemIDLayer(), obj, objs);
	case SpecialPopup::Rotate: return run(new SetupRotatePopup(), obj, objs);
	case SpecialPopup::Interact: return run(new SetupInteractObjectPopup(), obj, objs);
	case SpecialPopup::AnimSettings: return run(new SetupAnimSettingsPopup(), obj, objs);
	default: return false;
	}
}
