#include "EffectManager.h"
#include <algorithm>
#include <unordered_set>

EffectManager* EffectManager::create()
{
	auto* manager = new EffectManager();
	if (!manager->init())
	{
		delete manager;
		return nullptr;
	}
	manager->autorelease();
	return manager;
}

EffectManager::~EffectManager()
{
	recycleMoveNodes();
	for (CCMoveNode* n : _moveNodePool) n->release();
	_moveNodePool.clear();
}

void EffectManager::runMoveCommand(float duration, ax::Point offsetPos, int easeType, float easeAmt, int groupID,
								   bool followX, bool followY)
{
	GroupCommandObject* command = GroupCommandObject::create();
	command->retain();
	command->_targetGroupID = groupID;
	command->_lockToPlayerX = followX;
	command->_lockToPlayerY = followY;
	command->setupMove(duration, offsetPos, easeType, easeAmt);
	_groupActions.push_back(command);
}

void EffectManager::runRotateCommand(float duration, float totalDegrees, int easeType, float easeAmt, int groupID,
									 int centerGroupID, bool lockRotation)
{
	GroupCommandObject* command = GroupCommandObject::create();
	command->retain();
	command->_targetGroupID = groupID;
	command->setupRotate(duration, totalDegrees, easeType, easeAmt, centerGroupID, lockRotation);
	_groupActions.push_back(command);
}

void EffectManager::runFollowCommand(float duration, int groupID, int followGroupID, float scaleX, float scaleY)
{
	GroupCommandObject* command = GroupCommandObject::create();
	command->retain();
	command->_targetGroupID = groupID;
	command->setupFollow(duration, followGroupID, scaleX, scaleY);
	_groupActions.push_back(command);
}

void EffectManager::tagLastMoveCommand(float lockModX, float lockModY, bool neverEnds, bool camX, bool camY)
{
	if (_groupActions.empty()) return;
	GroupCommandObject* command = _groupActions.back();
	command->_lockToCameraX = camX;
	command->_lockToCameraY = camY;
	command->_lockModX = lockModX;
	command->_lockModY = lockModY;
	command->_neverEnds = neverEnds;
}

void EffectManager::tagLastCommandOwner(const std::vector<int>& triggerGroups)
{
	if (!_groupActions.empty()) _groupActions.back()->_ownerGroups = triggerGroups;
}

// Stop trigger (1616): the move/rotate/follow commands started by triggers that belong to `groupID` (the trigger's own
// groups, not the command's target group)
void EffectManager::stopActionsForGroup(int groupID)
{
	auto stopped = std::partition(_groupActions.begin(), _groupActions.end(), [&](GroupCommandObject* command) {
		return std::find(command->_ownerGroups.begin(), command->_ownerGroups.end(), groupID) == command->_ownerGroups.end();
	});
	for (auto it = stopped; it != _groupActions.end(); ++it) (*it)->release();
	_groupActions.resize(stopped - _groupActions.begin());
}

// Stop trigger in Pause / Resume mode (key 580 = 1 / 2): controlActionsForTrigger (0x25e3b0) sets / clears
// GroupCommandObject2 +0x71 on the commands of the triggers in the group; a resumed command keeps its time left
void EffectManager::pauseActionsForGroup(int groupID, bool pause)
{
	for (GroupCommandObject* command : _groupActions)
		if (std::find(command->_ownerGroups.begin(), command->_ownerGroups.end(), groupID) != command->_ownerGroups.end())
			command->_paused = pause;
}

CCMoveNode* EffectManager::takeMoveNode()
{
	CCMoveNode* n = nullptr;
	if (!_moveNodePool.empty())
	{
		n = _moveNodePool.back();
		_moveNodePool.pop_back();
	}
	else
	{
		n = CCMoveNode::create();
		n->retain();
	}
	n->_newPosStatic = n->_newPosOptimized = CCMoveNode::DPoint{};
	n->_cmds.clear();
	n->_oldPos = ax::Point(0.f, 0.f);
	n->_delta1 = 0.f;
	return n;
}

void EffectManager::recycleMoveNodes()
{
	for (auto& kv : _activeMoveActions)
		if (kv.second) _moveNodePool.push_back(kv.second);
	_activeMoveActions.clear();
}

// GJEffectManager::prepareMoveActions (2.2091 0x369ae0; `intermediate` = a substep that is not the frame's last): each
// unpaused command steps once. A finished command gets one more pass (+0x72) and is dropped after it.
void EffectManager::prepareMoveActions(float dt, bool intermediate)
{
	recycleMoveNodes();
	_activeRotateActions.clear();
	_activeFollowActions.clear();
	std::vector<GroupCommandObject*> done;
	for (GroupCommandObject* command : _groupActions)
	{
		if (command->_paused) continue;
		switch (command->_commandType)
		{
		case GroupCommandState::kMove:
			prepareMoveCommand(command, dt, intermediate);
			break;
		case GroupCommandState::kRotate:
			prepareRotateCommand(command, dt, intermediate);
			break;
		case GroupCommandState::kFollow:
			// the followed object's movement is measured by processMoveActions, after the moves and rotations
			if (!command->_actionDoneForNextLoop)
			{
				command->step(dt);
				_activeFollowActions.push_back({command, command->_targetGroupID});
			}
			break;
		default:
			continue;
		}
		if (command->_actionDoneForNextLoop) done.push_back(command);
		else if (command->_finished) command->_actionDoneForNextLoop = true;
	}

	if (done.empty()) return;
	const std::unordered_set<GroupCommandObject*> gone(done.begin(), done.end());
	std::erase_if(_groupActions, [&](GroupCommandObject* command) { return gone.contains(command); });
	for (GroupCommandObject* command : gone) command->release();
}

// a move sums its substep delta into its target group's node: the static part now, the optimized part (groups with no
// static objects) held back on an intermediate substep (2.2091 0x369d27-0x369e17)
void EffectManager::prepareMoveCommand(GroupCommandObject* command, float dt, bool intermediate)
{
	auto [slot, fresh] = _activeMoveActions.try_emplace(command->_targetGroupID, nullptr);
	if (fresh) slot->second = takeMoveNode();
	CCMoveNode* node = slot->second;

	if (!command->_actionDoneForNextLoop)
	{
		command->step(dt);
		ax::Vec2 delta = command->_stepDelta;
		command->_stepDelta = ax::Vec2(0.f, 0.f);

		// a locked axis moves by the player's translation this substep (m_playerVelocity), else by the camera centre's
		// (+0x75 / +0x76), times its modifier (2.2081 0x25f64b-0x25f718)
		const bool lockX = command->_lockToPlayerX || command->_lockToCameraX;
		const bool lockY = command->_lockToPlayerY || command->_lockToCameraY;
		if (lockX) delta.x = (command->_lockToPlayerX ? _xAccel : _camXAccel) * command->_lockModX;
		if (lockY) delta.y = (command->_lockToPlayerY ? _yAccel : _camYAccel) * command->_lockModY;

		node->_newPosStatic.x += delta.x;
		node->_newPosStatic.y += delta.y;
		double optX = intermediate ? 0.0 : command->_optPendX;
		double optY = intermediate ? 0.0 : command->_optPendY;
		if (lockX)
		{
			if (intermediate) command->_optPendX = command->_optPendX + static_cast<double>(delta.x);
			else optX = optX + static_cast<double>(delta.x);
		}
		if (lockY)
		{
			if (intermediate) command->_optPendY = command->_optPendY + static_cast<double>(delta.y);
			else optY = optY + static_cast<double>(delta.y);
		}
		node->_newPosOptimized.x += optX;
		node->_newPosOptimized.y += optY;
	}
	else
	{
		// GD 2.2 has no settle: the last step's eased value is the end (getEasedValue(1) is 0.99951 for Exponential In-Out),
		// so the move stops that much short. The +0x72 pass (0x369e67) pays the pending optimized delta on any substep
		node->_newPosOptimized.x += command->_optPendX;
		node->_newPosOptimized.y += command->_optPendY;
	}
	node->_cmds.push_back(command);
	// (loop end 0x36acd0: the pending deltas are paid out on a last substep or the +0x72 pass)
	if (!intermediate || command->_actionDoneForNextLoop)
	{
		command->_optPendX = 0.0;
		command->_optPendY = 0.0;
	}
}

// 2.2091 prepareMoveActions case 1 (0x369f44-0x369f9c): every rotate command is registered with its two deltas in double
// (processRotationActions skips a zero turn unless +0x72)
void EffectManager::prepareRotateCommand(GroupCommandObject* command, float dt, bool intermediate)
{
	command->_rot110 = command->_rotA0;
	command->_rot118 = command->_rotA8;
	if (!command->_actionDoneForNextLoop)
	{
		command->step(dt);   // (updateAction(3): +0x98 / +0x90)
		command->_rotA0 = command->_rotA0 + command->_rot98;
		if (!intermediate) command->_rotA8 = command->_rotA0;
	}
	else
		command->_rotA8 = command->_rotA0;   // (no step: +0xa8 takes +0xa0 whatever the substep)
	command->_rot98 = 0.0;   // (0x36acc4)
	// (registered whatever its delta, 0x369eb5-0x369f33: a command with no turn this substep still supersedes the older
	// ones of its target when the level does not allow multi rotation - see BaseGameLayer::processMoveActions)
	RotateFrameAction turn{command->_targetGroupID, static_cast<float>(command->_rotA0 - command->_rot110), command->_centerGroupID,
						   command->_lockRotation, false, command->_actionDoneForNextLoop};
	turn.deltaOpt = static_cast<float>(command->_rotA8 - command->_rot118);
	_activeRotateActions.push_back(turn);
}

void EffectManager::reset()
{
	for (GroupCommandObject* command : _groupActions) command->release();
	_groupActions.clear();
	_activeRotateActions.clear();
	_activeFollowActions.clear();   // (their commands were in _groupActions)
	recycleMoveNodes();
	_xAccel = 0.f;
	_yAccel = 0.f;
}
