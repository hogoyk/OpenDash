// GD 2.2091's trigger popups, second batch.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "AlertLayer.h"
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
	void showSelectEventLayer(EdObj* obj, const std::vector<EdObj*>& objs);

	// 0x5b15d0
	class SetupCountTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Count Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Disable objects using <cg>Target ID</c> when an <cy>Item ID</c> reaches a certain <cl>Target Count</c>. The condition is checked constantly.\n<cp>Activate Group</c> makes the trigger enable and spawn the group instead.\n<cr>Multi Activate</c> allows the trigger to activate more than once.", 1.0f);
			createIDNameInput(2, 0x50, "Item ID", Vec2((c.x-90.0f), (c.y+40.0f)), 1.0f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "Target ID", Vec2((c.x+90.0f), (c.y+40.0f)), 1.0f, 6, 0, 0, false);
			vc(0x4d, "Target Count", Vec2((c.x-90.0f), (c.y-25.0f)), 0.8f, true, 2, 6, true, 0.0f, 100.0f, 1, 0, 0, 2, false);
			createMultiTriggerItemsDefault();
			createToggleValueControl(0x38, "Activate\nGroup", Vec2((c.x+50.0f), (c.y-10.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x68, "Multi\nActivate", Vec2((c.x+50.0f), (c.y-45.0f)), false, 0, 0, 1.0f);
			end();
			return true;
		}

	protected:
		// 0x5b1d30
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x50 || tag == 0x33) updateEditorLabel();
		}
	};

	// 0x5f7e40
	class SetupTimerTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Time Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "These function as an in-game <cg>timer</c> using <cy>ItemID</c>.\n<cl>TargetID</c> is spawned when <cp>StopTime</c> is hit.\n<co>TimeMod</c> modifies the timer with multiplication (Can be negative).\n<ca>StartPaused</c> pauses at starting time until activated by another Time trigger.", 1.0f);
			createMultiTriggerItemsDefault();
			vc(0x1d3, "StartTime", Vec2(c.x - 85.0f, (c.y+85.0f)), 0.8f, false, 1, 0xa, false, 0.0f, 100.0f, 0, 0, 0, 2, false);
			vc(0x1d9, "StopTime", Vec2(c.x + 85.0f, (c.y+85.0f)), 0.8f, false, 1, 0xa, false, 0.0f, 100.0f, 0, 0, 0, 2, false);
			createToggleValueControl(0x1da, "", Vec2(c.x + 175.0f, (c.y+85.0f)), false, 0, 0, 1.0f);
			createIDNameInput(4, 0x50, "TimerID", Vec2(c.x - 85.0f, (c.y+85.0f) - 75.0f), 0.8f, 6, 0, 0, false);
			vc(0x1d6, "TimeMod", Vec2(c.x + 85.0f, (c.y+85.0f) - 60.0f), 0.8f, false, 1, 0xa, false, 0.01f, 2.0f, 0, 0, 0, 2, false);
			createIDNameInput(1, 0x33, "TargetID", Vec2(c.x - 85.0f, (c.y+85.0f) - 135.0f), 0.8f, 6, 0, 0, false);
			createToggleValueControl(0x1d5, "Ignore\nTimeWarp", Vec2(c.x + 10.0f, (c.y+85.0f) - 128.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1d7, "Start\nPaused", Vec2(c.x + 120.0f, (c.y+85.0f) - 128.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1d4, "Dont\nOverride", Vec2(c.x + 120.0f, (c.y+85.0f) - 163.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// 0x5f8840
	class SetupTimerEventTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Time Event Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Activates objects using <cg>TargetID</c> when a specific <cy>TargetTime</c> is reached for a timer given by <cl>ItemID</c>.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(4, 0x50, "TimerID", Vec2(c.x - 85.0f, (c.y+85.0f) - 15.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "TargetID", Vec2(c.x + 85.0f, (c.y+85.0f) - 15.0f), 0.8f, 6, 0, 0, false);
			vc(0x1d9, "TargetTime", Vec2(c.x - 85.0f, (c.y+85.0f) - 60.0f), 0.8f, false, 1, 0xa, false, 0.0f, 100.0f, 0, 0, 0, 2, false);
			createToggleValueControl(0x1db, "Multi\nActivate", Vec2(c.x + 85.0f, (c.y+85.0f) - 60.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// 0x5f8f10
	class SetupTimerControlTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Time Control Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Starts or stops a timer given by ItemID.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(4, 0x50, "TimerID", c + Vec2(0.0f, 50.0f), 0.8f, 6, 0, 0, false);
			const int v = (int)getValue(0x1d8);
			createCustomToggleValueControl(0, v == 0, false, "Start", c + Vec2(-60.0f, -20.0f), true, 0, 0);
			createCustomToggleValueControl(1, v == 1, false, "Stop", c + Vec2(60.0f, -20.0f), true, 0, 0);
			end();
			return true;
		}

	protected:
		void onCustomToggleTriggerValue(int tag) override { radio(0x1d8, tag, 2); }   // 0x5f9350
	};

	// 0x5be120
	class SetupBGSpeedTrigger : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, int id)
		{
			if (!initTrigger(obj, objs, 300.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle(id == 0xe1c ? "Change MG Speed" : "Change BG Speed");
			addCloseButton("OK");
			addHelpButton("Help", id == 0xe1c ? "Lets you change the speed of the <cg>middle ground</c> during gameplay movement. Default X: 0.3, Y: 0.5" : "Lets you change the speed of the <cg>background</c> during gameplay movement. Default X: 0.1, Y: 0.1", 1.f);
			vc(0x8f, "Mod X:", c + Vec2(0.0f, 60.0f), 0.8f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 0, 2, false);
			vc(0x90, "Mod Y:", c + Vec2(0.0f, -10.0f), 0.8f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 0, 2, false);
			createMultiTriggerItemsDefault();
			end();
			return true;
		}
	};

	// 0x6062c0
	class SetupPersistentItemTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 230.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Persistent Item Setup");
			addCloseButton("OK");
			addHelpButton("Help", "Lets you set <cg>ItemID</c> to be <cy>Persistent</c>. This means it does not reset upon player death, but only on level exit.\n<cl>TargetAll</c> targets all persistent Item IDs.\n<cp>Reset</c> resets the target item(s) to 0.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(getValue(0x1ee) != 0.f ? 4 : 2, 0x50, "Item ID", c + Vec2(-40.0f, 40.0f), 0.8f, 6, 0, 0, false);
			createToggleValueControl(0x1ee, "Timer", c + Vec2(80.0f, 40.0f), true, 0, 0, 1.0f);
			createToggleValueControl(0x1eb, "Persistent", Vec2(c.x - 80.0f, (c.y-23.0f)), true, 0, 0, 1.0f);
			createToggleValueControl(0x1ec, "TargetAll", Vec2(c.x, (c.y-23.0f)), true, 0, 0, 1.0f);
			createToggleValueControl(0x1ed, "Reset", Vec2(c.x + 80.0f, (c.y-23.0f)), true, 0, 0, 1.0f);
			end();
			return true;
		}

	protected:
		// 0x6068e0: Timer picks the input's type
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0x1ee) setIDInputType(0x50, value == 0.f ? 2 : 4);
		}
	};

	// 0x6079d0
	class SetupForceBlockPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 270.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Force Block");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Force</c> is how much force is applied upon player collision.\nBlocks with the same <cy>Force ID</c> do not stack.\n<cl>Relative</c> makes force direction based on angle between player and object center.\n<cp>UseRange</c> lets you set a range to apply force from based on player position. Range calculation is based on block radius.", 1.0f);
			vc(0x95, "Force:", Vec2(c.x, (c.y+80.0f)), 0.8f, false, 1, 4, false, 0.0f, 5.0f, 0, 0x95, 0, 3, false);
			vc(0x20e, "MinForce:", Vec2((c.x-80.0f), (c.y+80.0f)), 0.8f, false, 1, 4, false, 0.0f, 5.0f, 0, 0x211, 0, 3, false);
			vc(0x20f, "MaxForce:", Vec2((c.x+80.0f), (c.y+80.0f)), 0.8f, false, 1, 4, false, 0.0f, 5.0f, 0, 0x211, 0, 3, false);
			createToggleValueControl(0x210, "Relative", Vec2((c.x-80.0f), (c.y+15.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x211, "Range", Vec2((c.x+50.0f), (c.y+15.0f)), false, 0, 0, 1.0f);
			vc(0x212, "ForceID", Vec2(c.x, (c.y-55.0f)), 0.8f, true, 2, 0xa, true, 0.0f, 9999.0f, 0, 0, 0, 0, false);
			const bool second = getValue(0x211) != 0.f;
			toggleGroup(0x211, second);
			toggleGroup(0x95, !second);
			end();
			return true;
		}

	protected:
		// 0x6080f0
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0x211) return;
			toggleGroup(0x211, value != 0.f);
			toggleGroup(0x95, value == 0.f);
		}
	};

	// 0x5fdf40
	class SetupPlayerControlPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.0f, 220.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Player Control");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Controls</c> player <cy>P1 or P2</c> behavior with a specified setting.\n<cl>Stop Slide</c> can be used to stop the player from sliding after a force has been applied.", 1.0f);
			createMultiTriggerItemsDefault();
			createToggleValueControl(0x8a, "P1", c + Vec2(-60.0f, 60.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", c + Vec2(20.0f, 60.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x21c, "Stop\nJump", c + Vec2(-100.0f, 20.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x21d, "Stop\nMove", c + Vec2(-20.0f, 20.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x21e, "Stop\nRot", c + Vec2(60.0f, 20.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x21f, "Stop\nSlide", c + Vec2(-100.0f, -20.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// 0x5cc410
	class SetupPickupTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 250.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Pickup Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Changes the value of an <cg>Item ID</c> by adding <cy>Count</c> to the previous value.\nUse <cl>Multiply or Divide</c> to modify in another way than addition.\n<cp>Override</c> specifies the exact value to change to instead of modifying the previous value.", 1.0f);
			createIDNameInput(2, 0x50, "ItemID", c + Vec2(-50.0f, 50.0f), 0.8f, 6, 0, 0, false);
			const int mode = (int)getValue(0x58);
			createCustomToggleValueControl(1, mode == 1, false, "Multiply", c + Vec2(50.0f, 70.0f), false, 0, 0);
			createCustomToggleValueControl(2, mode == 2, false, "Divide", c + Vec2(50.0f, 30.0f), false, 0, 0);
			vc(0x4d, "Count", c + Vec2(-50.0f, -20.0f), 0.8f, true, 2, 6, true, 0.0f, 100.0f, 0, 1, 0, 2, false);
			createToggleValueControl(0x8b, "Override", c + Vec2(50.0f, -20.0f), false, 0, 1, 1.0f);
			vc(0x1c1, "Modifier:", c + Vec2(0.0f, -20.0f), 0.8f, false, 1, 6, false, 0.0f, 10.0f, 0, 2, 0, 3, false);
			createMultiTriggerItemsDefault();
			updateState();
			end();
			return true;
		}

	protected:
		// 0x5ccb70
		void onCustomToggleTriggerValue(int tag) override
		{
			const int v = (int)getValue(0x58) != tag ? tag : 0;
			if (auto* t = customToggle(1)) t->toggle(v == 1);
			if (auto* t = customToggle(2)) t->toggle(v == 2);
			updateValue(0x58, (float)v);
			updateState();
		}

	private:
		// 0x5ccb00
		void updateState()
		{
			const float v = getValue(0x58);
			toggleGroup(1, v == 0.f);
			toggleGroup(2, v != 0.f);
		}
	};

	// 0x5af910
	class SetupCollisionTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Collision Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Disables <cg>Target ID</c> when Collision Blocks using <cy>BlockA ID and BlockB ID</c> collide. This condition is checked constantly. Make sure that one of the blocks have Dynamic Block enabled.\nUse <cl>Activate Group</c> to activate and spawn instead.\n<cp>P1 and P2</c> makes collision trigger upon the respective player touching BlockB ID.\n<cr>PP</c> triggers when both players collide.\n<co>Trigger On Exit</c> makes it activate after collision between the blocks ends and not when it starts. ", 1.0f);
			createIDNameInput(3, 0x50, "BlockA ID", Vec2((c.x-70.0f), (c.y+10.0f)), 0.7f, 6, 0, 0, false);
			createIDNameInput(3, 0x5f, "BlockB ID", Vec2((c.x+70.0f), (c.y+10.0f)), 0.7f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "Target ID", Vec2((c.x-70.0f), (c.y-55.0f)), 0.7f, 6, 0, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2((c.x-70.0f), (c.y+70.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2(c.x, (c.y+70.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0xc9, "PP", Vec2((c.x+70.0f), (c.y+70.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x38, "Activate\nGroup", Vec2((c.x+70.0f), ((c.y-55.0f)+15.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x5d, "Trigger\nOn Exit", Vec2((c.x+70.0f), ((c.y-55.0f)-30.0f)), false, 0, 0, 1.0f);
			createMultiTriggerItemsDefault();
			end();
			return true;
		}

	protected:
		void afterDefaultValues() override { updateInputs(); }   // 0x5b04d0
		// 0x5b0260
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x33) updateEditorLabel();
			else if (tag == 0x8a || tag == 200 || tag == 0xc9) updateInputs();
		}

	private:
		// textChanged 0x5b0280: BlockA and BlockB read as the players that replace them, and take no touches then
		void updateInputs()
		{
			const bool pp = getValue(0xc9) != 0.f, p1 = getValue(0x8a) != 0.f, p2 = getValue(200) != 0.f;
			setInputTouch(0x50, !(p1 || p2 || pp));
			setInputText(0x50, pp ? "P1" : p1 ? (p2 ? "P" : "P1") : p2 ? "P2" : std::to_string((int)getValue(0x50)));
			setInputTouch(0x5f, !pp);
			setInputText(0x5f, pp ? "P2" : std::to_string((int)getValue(0x5f)));
		}
	};

	// 0x5b0580
	class SetupInstantCollisionTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Instant Collision");
			addCloseButton("OK");
			addHelpButton("Help", "Activates a group when Collision Blocks using <cg>BlockA ID and BlockB ID</c> collide or do not collide. The condition is only checked when it is hit and never again. Make sure that one of the blocks have Dynamic Block enabled.\n<cy>True ID</c> is activated if they collide. <cl>False ID</c> is activated if they do not collide.\n<cp>P1 and P2</c> makes collision trigger upon the respective player touching BlockB ID.\n<cr>PP</c> triggers when both players collide.", 1.0f);
			createIDNameInput(3, 0x50, "BlockA ID", Vec2((c.x-70.0f), (c.y+70.0f)), 0.7f, 6, 0, 0, false);
			createIDNameInput(3, 0x5f, "BlockB ID", Vec2((c.x+70.0f), (c.y+70.0f)), 0.7f, 6, 0, 0, false);
			createIDNameInput(1, 0x33, "True ID", Vec2((c.x-70.0f), ((c.y+70.0f)-60.0f)), 0.7f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "False ID", Vec2((c.x+70.0f), ((c.y+70.0f)-60.0f)), 0.7f, 6, 0, 0, false);
			createToggleValueControl(0x8a, "P1", Vec2((c.x-75.0f), (((c.y+70.0f)-120.0f)+10.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0xc8, "P2", Vec2((c.x-0.0f), (((c.y+70.0f)-120.0f)+10.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0xc9, "PP", Vec2((c.x+75.0f), (((c.y+70.0f)-120.0f)+10.0f)), false, 0, 0, 1.0f);
			createMultiTriggerItemsDefault();
			end();
			return true;
		}

	protected:
		void afterDefaultValues() override { updateSpecialNodes(); }   // 0x5b0f90
		// 0x5b0d60
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x8a || tag == 200 || tag == 0xc9) updateSpecialNodes();
		}

	private:
		// 0x5b0d80
		void updateSpecialNodes()
		{
			const bool pp = getValue(0xc9) != 0.f, p1 = getValue(0x8a) != 0.f, p2 = getValue(200) != 0.f;
			setInputText(0x50, pp ? "P1" : p1 ? (p2 ? "P" : "P1") : p2 ? "P2" : std::to_string((int)getValue(0x50)));
			setInputText(0x5f, pp ? "P2" : std::to_string((int)getValue(0x5f)));
		}
	};

	// 0x5fe600
	class SetupSpawnParticlePopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Spawn Particles");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Spawns particles</c> given by <cy>Particle Group</c> at a target location given by <cl>Position Group</c>.\nIt can be more than one particle object at once.\n<cp>Offset X and Y</c> offsets the target position.\n<cr>OffVarX and Y</c> set an area the particles can randomly spawn in.\n<co>Match Rot</c> makes the rotation of several particles match.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x33, "Particle Group", Vec2(c.x - 95.0f, (c.y+80.0f)), 0.6f, 6, 0, 1, false);
			createIDNameInput(1, 0x47, "Position Group", Vec2(c.x + 65.0f, (c.y+80.0f)), 0.6f, 6, 0, 1, false);
			vc(0x223, "Offset X:", Vec2(c.x - 80.0f, (c.y+80.0f) - 33.0f), 0.6f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0, 1, 0, false);
			vc(0x224, "Y:", Vec2(c.x + 80.0f, (c.y+80.0f) - 33.0f), 0.6f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0, 1, 0, false);
			vc(0x225, "OffVar X:", Vec2(c.x - 80.0f, (c.y+80.0f) - 66.0f), 0.6f, false, 2, 0xa, false, 0.0f, 100.0f, 0, 0, 1, 0, false);
			vc(0x226, "Y:", Vec2(c.x + 80.0f, (c.y+80.0f) - 66.0f), 0.6f, false, 2, 0xa, false, 0.0f, 100.0f, 0, 0, 1, 0, false);
			vc(0x228, "Rotation:", Vec2(c.x - 80.0f, (c.y+80.0f) - 99.0f), 0.6f, false, 1, 0xa, false, -180.0f, 180.0f, 0, 0, 1, 0, false);
			vc(0x229, "+-", Vec2(c.x + 80.0f, (c.y+80.0f) - 99.0f), 0.6f, false, 1, 0xa, false, 0.0f, 180.0f, 0, 0, 1, 0, false);
			vc(0x22a, "Scale:", Vec2(c.x - 80.0f, (c.y+80.0f) - 132.0f), 0.6f, false, 1, 0xa, false, -2.0f, 2.0f, 0, 0, 1, 2, false);
			vc(0x22b, "+-", Vec2(c.x + 80.0f, (c.y+80.0f) - 132.0f), 0.6f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 1, 2, false);
			createToggleValueControl(0x227, "Match\nRot", Vec2(((c.x+_width * 0.5f)-72.0f), ((c.y-_height * 0.5f)+50.0f)), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};

	// SelectEventLayer 0x5fc7e0 (onSelectEvent 0x5fc540 copies the first object's ids). The toggles flip nothing themselves: the set does.
	class SelectEventLayer : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(nullptr, {}, 380.f, 280.f, 2, 0.f)) return false;
			_owner = obj;
			_owners = objs;
			if (EdObj* first = obj ? obj : (objs.empty() ? nullptr : objs[0]))
				for (int v : gdobj::eventLinkIds(*first->gd)) _ids.insert(v);
			begin();
			addTitle("Select Event");
			addCloseButton("OK");
			static const char* const kInfo[7] = {
				"", "Triggered on very small distances. Like walking down small stairs.", "Triggered on landing with very low velocity.",
				"Triggered on landing with low velocity.", "Triggered on landing with normal velocity.", "Triggered on landing with high velocity.",
				"Triggered when the player head collides with a block."};
			for (int i = 1; i <= 0x3f; i++) addToggle(i, i < 7 ? kInfo[i] : "");
			for (int i = 0x41; i <= 0x4b; i++) addToggle(i, "");
			addToggle(0x40, "");
			for (int i = 0x4c; i <= 0x4e; i++) addToggle(i, "");
			createPageButtons(_width * 0.5f + 15.f);
			syncToggles();
			goToPage(0, false);
			end();
			return true;
		}

		// 0x5fd810
		void onClose() override
		{
			if (_changed)
			{
				const std::vector<int> ids(_ids.begin(), _ids.end());
				const std::vector<EdObj*> list = _owner ? std::vector<EdObj*>{_owner} : _owners;
				for (EdObj* o : list) gdobj::setEventLinkIds(*o->gd, ids);
			}
			Popup::onClose();
		}

	protected:
		// 0x5fd6c0
		void onCustomToggleTriggerValue(int tag) override
		{
			_changed = true;
			if (!_ids.erase(tag)) _ids.insert(tag);
			syncToggles();
		}

	private:
		void syncToggles()
		{
			for (int tag : _toggleIds)
				if (auto* t = customToggle(tag)) t->toggle(_ids.count(tag) != 0);
		}

		// 0x5fd8d0: 12 a page, two columns of six
		void addToggle(int id, const std::string& info)
		{
			const int n = _count++;
			const int page = std::max((int)std::floor((float)(n / 12)), 0);
			_maxPage = std::max(_maxPage, page);
			const Vec2 c = centre();
			const int i = (_count - 1) % 12;
			Vec2 pos = i + 1 > 6 ? Vec2(c.x + 40.f, c.y + 90.f) : Vec2(c.x - 140.f, c.y + 90.f);
			pos.y -= (float)((i % 6) * 0x22);
			_toggleIds.push_back(id);
			createCustomToggleValueControl(id, _ids.count(id) != 0, false, kEvents[id], pos, false, page, 0);
			auto* label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), std::to_string(id));
			label->setScale(0.6f);
			label->setAnchorPoint({0.5f, 0.5f});
			_mainLayer->addChild(label, 10);
			label->setColor(Color32(0, 0, 0, 255));
			label->setOpacity(0x96);
			label->setPosition(pos);
			pageItems(page).push_back(label);
			if (!info.empty())
			{
				auto* s = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
				s->setScale(0.5f);
				auto* item = MenuItemSpriteExtra::create(s, [info](Node*) {
					if (auto* a = AlertLayer::create("Info", info, "OK", 380.f, nullptr)) a->show();
				});
				fitItemToScaledSprite(item);
				item->setSizeMult(2.f);
				item->setTag(id);
				item->setPosition(_buttonMenu->convertToNodeSpace(pos + Vec2(-26.f, 0.f)));
				_buttonMenu->addChild(item);
				pageItems(page).push_back(item);
			}
		}

		// GJBaseGameLayer::gameEventToString 0x33b3d0
		static constexpr const char* kEvents[0x4f] = {
			"None", "Tiny Landing", "Feather Landing", "Soft Landing", "Normal Landing", "Hard Landing",
			"Hit Head", "Orb Touched", "Orb Activated", "Pad Activated", "Gravity Inverted", "Gravity Restored",
			"Normal Jump", "Robot Boost Start", "Robot Boost Stop", "UFO Jump", "Ship Boost Start", "Ship Boost End",
			"Spider Teleport", "Ball Switch", "Swing Switch", "Wave Push", "Wave Release", "Dash Start",
			"Dash Stop", "Teleported", "Portal: Normal", "Portal: Ship", "Portal: Ball", "Portal: UFO",
			"Portal: Wave", "Portal: Robot", "Portal: Spider", "Portal: Swing", "Yellow Orb", "Pink Orb",
			"Red Orb", "Gravity Orb", "Green Orb", "Drop Orb", "Custom Orb", "Dash Orb",
			"Gravity Dash Orb", "Spider Orb", "Teleport Orb", "Yellow Pad", "Pink Pad", "Red Pad",
			"Gravity Pad", "Spider Pad", "Portal: Gravity Flip", "Portal: Gravity Normal", "Portal: Gravity Invert", "Portal: Flip",
			"Portal: UnFlip", "Portal: Normal Scale", "Portal: Mini Scale", "Portal: Dual On", "Portal: Dual Off", "Portal: Teleport",
			"Checkpoint", "Destroy Block", "User Coin", "Pickup Item", "Checkpoint Respawn", "Fall Low",
			"Fall Med", "Fall High", "Fall VHigh", "Jump Push", "Jump Release", "Left Push",
			"Left Release", "Right Push", "Right Release", "Player Reversed", "Fall Speed Low", "Fall Speed Med",
			"Fall Speed High",
		};

		EdObj* _owner = nullptr;              // +0x3e8
		std::vector<EdObj*> _owners;
		bool _changed = false;                // +0x3f0
		int _count = 0;                       // m_toggleCount
		int _maxPage = 0;
		std::vector<int> _toggleIds;
		std::set<int> _ids;                   // m_eventIDs
	};

	void showSelectEventLayer(EdObj* obj, const std::vector<EdObj*>& objs) { run(new SelectEventLayer(), obj, objs); }

	// 0x5fbf80
	class SetupEventLinkPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Event Link");
			addCloseButton("OK");
			addHelpButton("Help", "Activates <cg>Group ID</c> upon a specified player action. Select one or multiple from the top right menu.\n<cy>Extra ID</c> makes the action only apply if the player interacts with a corresponding object, for example if Material ID matches.\n<cy>Extra ID2:</c> 0 = All, 1 = P1, 2 = P2", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x33, "Group ID:", c + Vec2(-80.0f, 40.0f), 0.8f, 6, 0, 0, false);
			vc(0x1bf, "Extra ID:", c + Vec2(80.0f, 40.0f), 0.8f, true, 2, 0xa, true, 0.0f, 9999.0f, 0, 0, 0, 0, false);
			vc(0x20d, "Extra ID2:", c + Vec2(80.0f, -40.0f), 0.8f, true, 2, 0xa, true, 0.0f, 9999.0f, 0, 0, 0, 0, false);
			auto* s = Sprite::createWithSpriteFrameName("GJ_menuBtn_001.png");
			s->setScale(0.55f);
			auto* item = MenuItemSpriteExtra::create(s, [this](Node*) { showSelectEventLayer(_gameObject, _gameObjects); });
			fitItemToScaledSprite(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(c + Vec2(_width * 0.5f - 22.f, _height * 0.5f - 22.f)));
			_buttonMenu->addChild(item);
			end();
			return true;
		}
	};
}

bool showTriggerPopup2(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0x64b: return run(new SetupCountTriggerPopup(), obj, objs);
	case 0xe1e: return run(new SetupTimerTriggerPopup(), obj, objs);
	case 0xe1f: return run(new SetupTimerEventTriggerPopup(), obj, objs);
	case 0xe21: return run(new SetupTimerControlTriggerPopup(), obj, objs);
	case 0xe39: return run(new SetupPersistentItemTriggerPopup(), obj, objs);
	case 0x815:
	case 0xe3d: return run(new SetupForceBlockPopup(), obj, objs);
	case 0xe14: return run(new SetupEventLinkPopup(), obj, objs);
	case 0x78c: return run(new SetupPlayerControlPopup(), obj, objs);
	case 0x719: return run(new SetupPickupTriggerPopup(), obj, objs);
	case 0x717: return run(new SetupCollisionTriggerPopup(), obj, objs);
	case 0xe19: return run(new SetupInstantCollisionTriggerPopup(), obj, objs);
	case 0xe18: return run(new SetupSpawnParticlePopup(), obj, objs);
	case 0xe16:
	case 0xe1c:
	{
		auto* p = new SetupBGSpeedTrigger();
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
