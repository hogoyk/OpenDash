#pragma once
#include <vector>

#include "axmol/base/Object.h"
#include "axmol/math/Vec2.h"

// GroupCommandObject2's fields (2.2091, reset 0x361bb0): kept apart so a practice checkpoint copies a command whole
struct GroupCommandState
{
	// m_commandType (+0xd0): 0 move, 1 rotate, 2 follow
	enum Type { kMove = 0, kRotate = 1, kFollow = 2 };
	// m_actionType1 / 2 (+0x190 / +0x194): what updateAction's eased value drives
	enum Action { kActionNone = 0, kActionX = 1, kActionY = 2, kActionRotate = 3 };

	int _commandType = kMove;
	int _targetGroupID = 0;   // m_targetGroupID (+0x28)
	float _duration = 0.f;    // m_duration
	int _easingType = 0;      // (an id outside 1..18 eases linearly, as getEasedValue's switch does)
	float _easingRate = 2.f;
	// m_deltaTime (+0x20) is a DOUBLE fed with the float tick dt: summing 1/240 in float reaches 15.0 one tick late
	double _deltaTime = 0.0;
	// the eased clock (+0x1ac, float); +0x1b0 (set by reset) skips the first step's dt, so that step moves nothing and
	// even a duration-0 move lands on its second step
	float _easedClock = 0.f;
	bool _alreadyUpdated = true;
	int _actionType1 = kActionNone, _actionType2 = kActionNone;
	float _actionValue1 = 0.f, _actionValue2 = 0.f;   // m_actionValue1 / 2: the offset or angle the ease runs to
	bool _finished = false;                 // m_finished (+0x70)
	bool _actionDoneForNextLoop = false;    // +0x72: the next prepareMoveActions pass is its last
	// +0x71: paused by a Stop trigger in Pause mode (580 = 1) until one in Resume mode (580 = 2); prepareMoveActions
	// (0x25f3f0) skips a paused command entirely: no step, no lock-to-player/camera delta
	bool _paused = false;
	// the groups of the trigger that started it: a Stop trigger (1616) halts the commands of the triggers IN its target
	// group, not the commands that move that group
	std::vector<int> _ownerGroups;

	// Move: the eased offset reached so far (m_currentXOffset / YOffset) and this substep's part of it, which
	// prepareMoveActions takes (a float difference here; GD sums it in double)
	ax::Vec2 _currentOffset{0.f, 0.f};
	ax::Vec2 _stepDelta{0.f, 0.f};
	bool _lockToPlayerX = false, _lockToPlayerY = false;   // +0x73 / +0x74
	bool _lockToCameraX = false, _lockToCameraY = false;   // +0x75 / +0x76 (move keys 141/142, used when the player lock is off)
	float _lockModX = 1.f, _lockModY = 1.f;                // m_moveModX / Y (+0x80 / +0x88, keys 143/144)
	bool _neverEnds = false;   // a duration -1 lock-only move: follows until stopped
	// the optimized delta not yet handed out (+0x160 / +0x168): updateAction adds each step, prepareMoveActions pays it
	// on the frame's last substep
	double _optPendX = 0.0, _optPendY = 0.0;

	// Rotate (2.2091 double accumulators, reset 0x361c04): updateAction(3) keeps the eased angle (+0x90) and its unpaid
	// part (+0x98); processRotationActions turns by (float)(+0xa0 - +0x110), or with no static objects (float)(+0xa8 - +0x118)
	double _rot90 = 0.0, _rot98 = 0.0, _rotA0 = 0.0, _rotA8 = 0.0, _rot110 = 0.0, _rot118 = 0.0;
	int _centerGroupID = 0;   // +0x2c
	bool _lockRotation = false;

	// Follow: for _duration the target group copies the per-step translation of _followGroupID's main object, scaled
	// (m_followXMod / YMod); BaseGameLayer::stepFollowTriggers measures it
	int _followGroupID = 0;
	float _followScaleX = 1.f, _followScaleY = 1.f;
	ax::Vec2 _followLastPos{0.f, 0.f};
	bool _followInit = false;
};

// GroupCommandObject2: one Move / Rotate / Follow command of GJEffectManager
class GroupCommandObject : public ax::Object, public GroupCommandState
{
  public:
	static GroupCommandObject* create();

	// GJEffectManager::createMoveCommand / createRotateCommand / createFollowCommand (2.2091 0x3669e0 / 0x366c70 / 0x366da0)
	void setupMove(float duration, ax::Vec2 offset, int easingType, float easingRate);
	void setupRotate(float duration, float degrees, int easingType, float easingRate, int centerGroupID, bool lockRotation);
	void setupFollow(float duration, int followGroupID, float xMod, float yMod);

	void step(float dt);                       // GroupCommandObject2::step (0x361db0)
	void updateAction(int type, float value);  // GroupCommandObject2::updateAction (0x361e80)

	// practice checkpoints (GD EffectManagerState m_vectorGroupCommandObject2): a retained copy at the same point of its run
	GroupCommandObject* cloneWithState() const;
};
