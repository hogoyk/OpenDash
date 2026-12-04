#include "GroupCommandObject.h"
#include "PlayLayer.h"

GroupCommandObject* GroupCommandObject::create()
{
	auto* command = new GroupCommandObject();
	command->autorelease();
	return command;
}

// createMoveCommand: an axis with an offset gets an action (x first, then y in the free slot). GD also skips a locked
// axis; EffectGameObject drops a locked axis's offset before it gets here
void GroupCommandObject::setupMove(float duration, ax::Vec2 offset, int easingType, float easingRate)
{
	_commandType = kMove;
	_duration = duration;
	_easingType = (easingType <= 0 || easingType > 18) ? 0 : easingType;
	_easingRate = easingRate;
	if (offset.x != 0.f)
	{
		_actionType1 = kActionX;
		_actionValue1 = offset.x;
	}
	if (offset.y != 0.f)
	{
		int& type = _actionType1 != kActionNone ? _actionType2 : _actionType1;
		float& value = _actionType1 != kActionNone ? _actionValue2 : _actionValue1;
		type = kActionY;
		value = offset.y;
	}
}

// createRotateCommand: a 0 degree command is finished at once (+0x70 and +0x72), its first pass the last
void GroupCommandObject::setupRotate(float duration, float degrees, int easingType, float easingRate, int centerGroupID,
									 bool lockRotation)
{
	_commandType = kRotate;
	_duration = duration;
	_easingType = (easingType <= 0 || easingType > 18) ? 0 : easingType;
	_easingRate = easingRate;
	_centerGroupID = centerGroupID;
	_lockRotation = lockRotation;
	if (degrees == 0.f)
	{
		_finished = true;
		_actionDoneForNextLoop = true;
		return;
	}
	_actionType1 = kActionRotate;
	_actionValue1 = degrees;
}

// createFollowCommand: no action of its own, the command only runs out its duration
void GroupCommandObject::setupFollow(float duration, int followGroupID, float xMod, float yMod)
{
	_commandType = kFollow;
	_duration = duration;
	_followGroupID = followGroupID;
	_followScaleX = xMod;
	_followScaleY = yMod;
}

void GroupCommandObject::step(float dt)
{
	_deltaTime += static_cast<double>(dt);
	if (_finished) return;
	if (_alreadyUpdated) _alreadyUpdated = false;
	else _easedClock += dt;
	if (_actionType1 == kActionNone)
	{
		// (a lock-only move, a follow, or a move whose actions are spent; a duration -1 lock move never ends)
		if (static_cast<double>(_duration) <= _deltaTime && !_neverEnds) _finished = true;
		return;
	}
	updateAction(_actionType1, _actionValue1);
	if (_actionType2 != kActionNone) updateAction(_actionType2, _actionValue2);
	if (0.f < _easedClock && _duration <= _easedClock)
	{
		// the actions are spent; a never-ending lock move keeps locking on the plain clock
		_actionType1 = _actionType2 = kActionNone;
		if (!_neverEnds) _finished = true;
	}
}

// the progress is DOUBLE: clock / max(duration, 2^-23), clamped to [0, 1], eased as a float. The eased value is
// value - (1 - eased) * value; each type takes the difference from the value it reached last
void GroupCommandObject::updateAction(int type, float value)
{
	double duration = static_cast<double>(_duration);
	if (duration <= 1.1920928955078125e-07) duration = 1.1920928955078125e-07;
	const double p = static_cast<double>(_easedClock) / duration;
	const double progress = 1.0 < p ? 1.0 : (0.0 <= p ? p : 0.0);
	const float eased = PlayLayer::gdEasedValue(static_cast<float>(progress), _easingType, _easingRate);
	const float v = value - value * (1 - eased);
	switch (type)
	{
	case kActionX:
	{
		const float last = _currentOffset.x;
		if (!_lockToPlayerX && !_lockToCameraX) _optPendX = _optPendX + (static_cast<double>(v) - static_cast<double>(last));
		_stepDelta.x += v - last;
		_currentOffset.x = v;
		break;
	}
	case kActionY:
	{
		const float last = _currentOffset.y;
		if (!_lockToPlayerY && !_lockToCameraY) _optPendY = _optPendY + (static_cast<double>(v) - static_cast<double>(last));
		_stepDelta.y += v - last;
		_currentOffset.y = v;
		break;
	}
	case kActionRotate:
	{
		const double angle = static_cast<double>(v);
		_rot98 = _rot98 + (angle - _rot90);
		_rot90 = angle;
		break;
	}
	default:
		break;
	}
}

GroupCommandObject* GroupCommandObject::cloneWithState() const
{
	GroupCommandObject* c = GroupCommandObject::create();
	c->retain();
	static_cast<GroupCommandState&>(*c) = static_cast<const GroupCommandState&>(*this);
	return c;
}
