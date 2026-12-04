// GD 2.2091's trigger popups, first batch: every value from the class's init in the exe.
#include "ObjectEditPopups.h"

#include <string>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/base/Director.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// 0x609070
	class SetupStopTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 240.f, 1, 0.f)) return false;
			begin();
			addTitle("Stop Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Stops</c> triggers from being active permanently.\n<cy>TargetID</c> must be a group on the trigger(s) that you want to stop. If you only want to stop certain triggers within a group, use <cl>Control ID</c>.\nHint: Unlike Group ID, Control ID can be remapped.\nPause/Resume works on: Pulse, Col, Alpha, Move, Rotate, Scale, Spawn, Follow, FollowPY, ADVFollow", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre();
			createIDNameInput(getValue(0x217) != 0.f ? 6 : 1, 0x33, "TargetID", Vec2(c.x - 70.f, c.y + 45.f), 0.8f, 6);
			createToggleValueControl(0x217, "Use\nControl ID", Vec2(c.x + 45.f, c.y + 45.f), false);
			const Vec2 row(c.x, c.y - 20.f);
			const int mode = (int)getValue(0x244);
			createCustomToggleValueControl(0, mode == 0, true, "Stop", row + Vec2(-75.f, 0.f), true);
			createCustomToggleValueControl(1, mode == 1, true, "Pause", row, true);
			createCustomToggleValueControl(2, mode == 2, true, "Resume", row + Vec2(75.f, 0.f), true);
			end();
			return true;
		}
		void onCustomToggleTriggerValue(int tag) override { radio(0x244, tag, 3); }
		// 0x6098d0: updateTriggerControlFrame 0x664340 (the refresh picks the frame from +0x760)
		void onClose() override { SetupTriggerPopup::onClose(); }
	};

	// 0x609a80
	class SetupObjectControlPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 220.f, 1, 0.f)) return false;
			begin();
			addTitle("Object Control");
			addCloseButton("OK");
			addHelpButton("Help", "Control help", 1.f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x33, "Target ID", centre(), 0.8f, 6, 0, 1, false);
			end();
			return true;
		}
	};

	// 0x600b70
	class SetupResetTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.f, 220.f, 1, 0.f)) return false;
			begin();
			addTitle("Reset Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Resets</c> certain objects, such as collectables and checkpoints, given by <cy>Group ID</c>. These will then reappear and can be collected again.", 1.f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x33, "Group ID:", centre(), 0.8f, 6);
			end();
			return true;
		}
	};

	// 0x5b10c0
	class SetupCollisionStateTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 340.f, 200.f, 1, 0.f)) return false;
			begin();
			addTitle("Collision State");
			addCloseButton("OK");
			addHelpButton("Help", "Activates a group when the player collides with the hitbox.\n<cg>State On</c> is activated upon entering.\n<cy>State Off</c> is activated upon exiting.", 1.f);
			const Vec2 c = centre();
			const float y = (c.y + 70.f) - 60.f;
			createIDNameInput(1, 0x33, "State On", Vec2(c.x - 70.f, y), 0.7f, 6);
			createIDNameInput(1, 0x47, "State Off", Vec2(c.x + 70.f, y), 0.7f, 6);
			end();
			return true;
		}
	};

	// 0x615e20
	class SetupZoomTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 360.f, 220.f, 1, 0.f)) return false;
			begin();
			addTitle("Setup Zoom");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Zooms</c> the camera a given amount.\n<cy>Time</c> is how fast the zoom happens.\n<cl>Easing</c> changes the method used.", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre();
			vc(0x173, "Zoom:", c + Vec2(0.f, 55.f), 0.7f, false, 1, 4, false, 0.4f, 3.f, 0, 0, 0, 3);
			vc(10, "Time:", c + Vec2(-80.f, 0.f), 0.7f, false, 1, 4, false, 0.f, 10.f, 0, 0, 0, 2);
			createEasingControls(c + Vec2(80.f, 0.f), 0.7f, 0, 0);
			end();
			return true;
		}
	};

	// 0x5ff1a0
	class SetupCheckpointPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.f, 280.f, 1, 0.f)) return false;
			begin();
			addTitle("Setup Checkpoint");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Checkpoints</c> used when the game type is Platformer.\n<co>PreSpawnID</c> spawned before the checkpoint is saved.\n<cy>SpawnID</c> spawned after the checkpoint is saved.\n<cp>RespawnID</c> spawned after respawning at the checkpoint.\n<cl>TargetPos</c> lets you set a respawn location upon death after the checkpoint. Make sure this group contains one object.\n<cj>Player Pos</c> respawns where the player was when the checkpoint was touched.", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre();
			createIDNameInput(1, 0x25c, "PreSpawnID:", c + Vec2(-80.f, 60.f), 0.8f, 6);
			createIDNameInput(1, 0x33, "SpawnID:", c + Vec2(80.f, 60.f), 0.8f, 6);
			createIDNameInput(1, 0x1c0, "RespawnID:", c + Vec2(-80.f, -5.f), 0.8f, 6);
			createIDNameInput(1, 0x47, "TargetPos:", c + Vec2(80.f, -5.f), 0.8f, 6);
			createToggleValueControl(0x8a, "Player Pos", c + Vec2(80.f, -60.f), true);
			end();
			return true;
		}
	};

	// 0x5be8d0
	class SetupGravityTriggerPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 240.f, 1, 0.f)) return false;
			begin();
			addTitle("Gravity Trigger");
			addCloseButton("OK");
			addHelpButton("Help", "Changes the gameplay <cg>gravity</c>.\n<cy>P1</c> is player 1 and <cl>P2</c> is player 2.\n<cp>PT</c> targets the player that touches the trigger.", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre() + Vec2(0.f, 50.f);
			vc(0x94, "Gravity", c, 0.65f, false, 1, 6, false, 0.1f, 2.f);
			createToggleValueControl(0x8a, "P1", c + Vec2(-75.f, -60.f), false);
			createToggleValueControl(200, "P2", c + Vec2(0.f, -60.f), false);
			createToggleValueControl(0xc9, "PT", c + Vec2(75.f, -60.f), false);
			end();
			return true;
		}
	protected:
		// 0x5bed60: the three are exclusive
		void onValueChanged(int tag, float value) override
		{
			if ((tag != 0x8a && tag != 200 && tag != 0xc9) || value == 0.f) return;
			for (int t : {0x8a, 200, 0xc9})
				if (t != tag)
				{
					updateToggleItem(t, false);
					valueChanged(t, 0.f);
				}
		}
	};

	// 0x6072f0
	class SetupCameraGuidePopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 360.f, 250.f, 1, 0.f)) return false;
			begin();
			addTitle("Camera Guide");
			addCloseButton("OK");
			addHelpButton("Help", "Preview the camera bounds at specified <cg>Zoom</c> and <cy>Offset</c> values for different aspect ratios. The inner line is the guaranteed view 4:3 and the outer line is based on your window aspect ratio.", 1.f);
			const Vec2 c = centre();
			vc(0x173, "Zoom:", c + Vec2(0.f, 70.f), 0.8f, false, 1, 4, false, 0.4f, 3.f, 0, 0, 0, 3);
			vc(0x1c, "Offset X:", c + Vec2(-85.f, -5.f), 0.8f, false, 2, 10, false, -100.f, 100.f, 0, 0, 0, 0);
			vc(0x1d, "Offset Y:", c + Vec2(90.f, -5.f), 0.8f, false, 2, 10, false, -100.f, 100.f, 0, 0, 0, 0);
			vc(0x1fa, "Preview\nOpacity", Vec2((_width * 0.5f + c.x) - 72.f, (c.y - _height * 0.5f) + 40.f), 0.65f, false, 1, 5, false, 0.f, 0.f, 0, 0, 0, 2);
			end();
			return true;
		}
	};

	// 0x5af210
	class SetupCameraRotatePopup2 : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 400.f, 260.f, 1, 0.f)) return false;
			begin();
			addTitle("Setup Camera Rotation");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Rotates</c> the camera to the target value.\n<cy>Move Time</c> is how fast the rotate happens.\n<cl>Easing</c> changes the method used.\n<cg>Add</c> the rotation to the current camera rotation.\n<cp>Snap360</c> converts rotation to closest 360.", 1.f);
			createMultiTriggerItemsDefault();
			const Vec2 c = centre();
			vc(0x44, "Degrees:", c + Vec2(-100.f, 60.f), 0.8f, false, 1, 10, false, -360.f, 360.f);
			createToggleValueControl(0x46, "Add", c + Vec2(60.f, 70.f), false);
			createToggleValueControl(0x18a, "Snap360", c + Vec2(60.f, 30.f), false);
			vc(10, "Move Time:", c + Vec2(-100.f, -10.f), 0.8f, false, 1, 10, false, 0.f, 10.f);
			createEasingControls(c + Vec2(95.f, -10.f), 0.8f, 0, 0);
			end();
			return true;
		}
	};
}

bool showTriggerPopup1(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	auto run = [](auto* p, EdObj* o, const std::vector<EdObj*>& l) {
		if (!p->init(o, l))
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
	case 0x650: return run(new SetupStopTriggerPopup(), obj, objs);
	case 0xe47: return run(new SetupObjectControlPopup(), obj, objs);
	case 0xe22: return run(new SetupResetTriggerPopup(), obj, objs);
	case 0xe38: return run(new SetupCollisionStateTriggerPopup(), obj, objs);
	case 0x779: return run(new SetupZoomTriggerPopup(), obj, objs);
	case 0x812: return run(new SetupGravityTriggerPopup(), obj, objs);
	case 0x7df: return run(new SetupCameraRotatePopup2(), obj, objs);
	case 0x7e0: return run(new SetupCameraGuidePopup(), obj, objs);
	}
	return false;
}

bool showCheckpointPopup(EdObj* obj, const std::vector<EdObj*>& objs)
{
	auto* p = new SetupCheckpointPopup();
	if (!p->init(obj, objs))
	{
		delete p;
		return false;
	}
	p->autorelease();
	p->show();
	return true;
}
