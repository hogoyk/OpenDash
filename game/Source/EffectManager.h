#pragma once

#include <unordered_map>
#include <vector>
#include "GroupCommandObject.h"
#include "MoveNode.h"
#include "axmol/scene/Node.h"
#include "GameToolbox/conv.h"

// GJEffectManager's move / rotate / follow commands (GroupCommandObject2) and the per-substep work prepareMoveActions
// leaves for BaseGameLayer::processMoveActions
class EffectManager : public ax::Node
{
	public:
		static EffectManager* create();
		~EffectManager() override;

		// the live commands in creation order (GJEffectManager +0x560), each retained
		std::vector<GroupCommandObject*> _groupActions;
		// this substep's move node per target group (getMoveCommandNode 0x3697c0); the map's iteration order is the order
		// processMoveActions applies the groups in, so the hash stays the identity
		std::unordered_map<int, CCMoveNode*, my_string_hash> _activeMoveActions;
		// the move nodes of earlier substeps, reused (getMoveCommandObject 0x3696c0 pops GJEffectManager +0x548)
		std::vector<CCMoveNode*> _moveNodePool;
		CCMoveNode* takeMoveNode();
		void recycleMoveNodes();

		// This frame's rotate/follow work: prepareMoveActions to BaseGameLayer::processMoveActions (rotations after moves, follows last).
		// claimed = command +0x1a8 (claimRotationAction: a transform of the same target + centre took it this tick)
		struct RotateFrameAction { int groupID; float deltaDeg; int centerGroupID; bool lockRotation; bool claimed = false; bool forced = false; float deltaOpt = 0.f;
			uint8_t kind = 0;        // 0 a Rotate trigger's command, 1 a keyframe's temp turn, 2 a Dynamic Mode rotate's
			bool stamped = true;     // in em+0x680 this substep (processRotationActions runs only those: cmd+0x204 == m_commandIndex)
			bool inBucket = true;    // in claimRotationAction's (target, centre) bucket (em+0x7f8)
		};
		// deltaOpt = (float)(+0xa8 - +0x118): the turn for a group with no static objects (processRotationActions' optimized list), moved
		// only on the last substep; keyframe / dynamic commands: deltaOpt = deltaDeg. forced = +0x72: runs with a zero turn, still claims the move
		struct FollowFrameAction { GroupCommandObject* gco; int groupID; };
		std::vector<RotateFrameAction> _activeRotateActions;
		std::vector<FollowFrameAction> _activeFollowActions;

		// GJEffectManager::m_playerVelocity: the player's translation this substep, which lock-to-player moves follow
		float _xAccel = 0.f, _yAccel = 0.f;
		void setPlayerAccel(float x, float y) { _xAccel = x; _yAccel = y; }
		// GJEffectManager +0x808/+0x80c (2.2081 GJBaseGameLayer::update win 0x238296): this tick's movement of the
		// zoom-corrected camera centre, read by Lock to Camera moves (prepareMoveActions win 0x25f65c)
		float _camXAccel = 0.f, _camYAccel = 0.f;
		void setCameraAccel(float x, float y) { _camXAccel = x; _camYAccel = y; }

		// createMoveCommand / createRotateCommand / createFollowCommand
		void runMoveCommand(float duration, ax::Point offsetPos, int easeType, float easeAmt, int groupID,
							bool followX = false, bool followY = false);
		void runRotateCommand(float duration, float totalDegrees, int easeType, float easeAmt, int groupID,
							  int centerGroupID, bool lockRotation);
		void runFollowCommand(float duration, int groupID, int followGroupID, float scaleX, float scaleY);
		// the newest command's lock settings and the groups of the trigger that made it
		void tagLastMoveCommand(float lockModX, float lockModY, bool neverEnds, bool camX = false, bool camY = false);
		void tagLastCommandOwner(const std::vector<int>& triggerGroups);
		// Stop trigger (1616): stop / pause / resume the commands of the triggers in a group
		void stopActionsForGroup(int groupID);
		void pauseActionsForGroup(int groupID, bool pause);

		void prepareMoveActions(float dt, bool intermediate);

		// every command and this substep's work dropped (level reset / death: each attempt replays the same)
		void reset();

	private:
		void prepareMoveCommand(GroupCommandObject* command, float dt, bool intermediate);
		void prepareRotateCommand(GroupCommandObject* command, float dt, bool intermediate);
};
