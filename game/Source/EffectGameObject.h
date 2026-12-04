#pragma once
#include <algorithm>
#include <string_view>
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>

#include "GameObject.h"
#include "axmol/base/Types.h"
#include "axmol/math/Vec2.h"

#include "GDRemap.h"


class BaseGameLayer;

class EffectGameObject : public GameObject
{
private:
	BaseGameLayer* _bgl;

public:
	// key 10 (+1264). GD's setup writes 0.0 when the key is absent (its key->field array is zero-initialized): an absent key
	// means duration 0
	float _duration = 0.f;
	bool _tintGround = false;   // key 14 (+1296): a BG colour trigger also tints the ground
	float _shakeStrength = 0.f, _shakeInterval = 0.f;   // shake trigger 1520 (keys 75 / 84)
	ax::Color32 _color;
	GDHSV _hsv;
	float _opacity = 1.0f;
	int _targetColorId = 1, _targetGroupId = -1;
	int _animationID = 0;   // key 76 (Animate trigger 1585, +1464)
	bool _wasTriggerActivated = false;
	int _copiedColorId = -1;

	float _fadeIn = 0.f, _hold = 0.f, _fadeOut = 0.f;
	int _pulseMode = 0, _pulseType = 0;
	bool _mainOnly = false, _detailOnly = false;
	bool _pulseExclusive = false;   // key 86 (+1447): erase the target's running pulses
	bool _pulseMultHsv = false;     // key 210 (+1448): partial HSV pulses scale the HSV (getMultipliedHSV)
	bool _blending = false;
	int _usePlayerCol = 0;   // keys 15/16: the colour is player colour 1/2 at trigger time
	bool _activateGroup = false;
	bool _spawnTriggered = false;
	bool _touchTriggered = false;   // key 11: fired by the player touching its rect, not by x
	bool _multiTriggered = false;
	float _spawnDelay = 0.f;
	double _spawnCarry = 0.0;   // the overshoot of the queued spawn that fired this trigger

	ax::Vec2 _offset;

	int _easing = 0;   // key 30 (+1308); 0 = the linear/no-ease default GD's zeroed key array gives
	// GD's default ease rate when key 85 is absent is 2.0 (gdclone easing.rs: rate.unwrap_or(2.)); key 85 overrides it
	float _easeRate = 2.0f;

	bool _lockToPlayerX = false, _lockToPlayerY = false;
	// keys 141 / 142: Lock to Camera X/Y (2.2081 EffectGameObject m_lockToCameraX/Y; absent from the 2.206 IDA)
	bool _lockToCameraX = false, _lockToCameraY = false;
	// key 580: Stop trigger (1616) mode, TriggerControlGameObject +0x760 (customObjectSetup 0x4c3230): 0 stop, 1 pause,
	// 2 resume - GJEffectManager::controlActionsForTrigger (0x25e3b0) sets an action's stop / pause flag per mode
	int _stopMode = 0;
	// keys 143 / 144: the lock's multiplier on the player's motion (EffectGameObject m_moveModX/Y; 0 reads as 1)
	float _lockModX = 1.f, _lockModY = 1.f;

	// MOVE trigger (901) Target Mode: key 395's group (0 = the moved group) lands on key 71's group (or a player, 138/200),
	// the offset captured WHEN THE TRIGGER FIRES, not re-aimed.
	bool _useMoveTarget = false;    // key 100: Target Mode
	int _moveTargetMode = 0;        // key 101: 1 X only, 2 Y only (also the static camera's axis mask)
	int _targetModCenterID = 0;     // key 395: the group the move measures from
	bool _moveTargetP1 = false;     // key 138: aim at player 1
	bool _moveTargetP2 = false;     // key 200: aim at player 2
	bool _dynamicMove = false;      // key 397: Dynamic Mode (keeps the captured offset)
	// 2.2 "Dynamic Mode" (397) is a per-TICK re-aim (triggerDynamicMoveCommand :443330, BaseGameLayer::_dynMoves), only
	// together with Target Mode (100) or Direction Mode (394).
	bool _directionMode = false;    // key 394: aim at the target and carry a FIXED distance, not close the gap
	float _moveDistance = 0.f;      // key 396 "Distance": the length travelled along the target direction
	bool _silent = false;           // key 544: the group JUMPS by the offset in one go - no command, no easing

	// Rotate trigger 1346 (keys 68/69/70) + Follow trigger 1347 (keys 71/72/73). Key 71 is the
	// center group for Rotate and the followed group for Follow — same slot in GD.
	float _rotateDegrees = 0.f;   // key 68, GD-sign (positive = clockwise)
	int _rotateTimes360 = 0;      // key 69
	bool _lockObjectRotation = false;  // key 70
	int _centerGroupID = 0;       // key 71
	// Rotate trigger 1346 Target / Direction Mode: GD DISCARDS the authored 68/69 angle for getRotateCommandAngleDelta
	// (:428078). Keys 100/138/200/394/397 SHARE their slots with the Move trigger: those reuse the *_move* fields above.
	int _rotateTargetGroupID = 0;     // key 401: the "aim" group whose object C points at
	float _rotateAngleOffset = 0.f;   // key 402: degrees added to the aimed angle
	int _rotateDivisor = 0;           // key 403: Dynamic Mode applies (aimed angle / max(1, this)) every tick
	int _rotateLimitMinX = 0, _rotateLimitMinY = 0, _rotateLimitMaxX = 0, _rotateLimitMaxY = 0;   // keys 516-519
	float _followXMod = 1.f;      // key 72
	float _followYMod = 1.f;      // key 73

	// ---- GD 2.2 triggers (EffectGameObject.cpp "2.2 triggers"; key tables from IDA customObjectSetup) ----
	// Every key/value of a 2.2 trigger id, raw: the 2.2 classes read dozens of keys each, typed on use.
	std::unordered_map<int, std::string> _props;
	// _props parsed once as it is written (setProp): pI / pF / pB = a binary search, no hash + string parse per read
	// (GameToolbox::stoi / stof are pure, so the stored results are the values every read parsed before)
	struct PropNum { int key; int i; float f; };
	std::vector<PropNum> _propNum;   // sorted by key
	void setProp(int key, std::string_view v);
	const PropNum* propNum(int key) const
	{
		auto it = std::lower_bound(_propNum.begin(), _propNum.end(), key, [](const PropNum& p, int k) { return p.key < k; });
		return it != _propNum.end() && it->key == key ? &*it : nullptr;
	}
	int pI(int key, int def = 0) const;
	float pF(int key, float def = 0.f) const;
	double pD(int key, double def = 0.0) const;
	bool pB(int key, bool def = false) const;
	const std::string* pS(int key) const;
	// Spawn remap (SpawnTriggerGameObject key 442, "old.new.old.new"): the pairs active while this trigger
	// fires from a remapped spawn chain (spawnGroup's remap vector); rg() maps a group id through them.
	std::vector<std::pair<int, int>> _remap;     // this spawn trigger's OWN list (key 442)
	std::shared_ptr<const GDRemap> _activeRemap;   // the chain's, during triggerActivated
	int _gdRemapKey = 0;   // SpawnTriggerGameObject::m_remapKey (+0x758): its table's index (generateSpawnRemap), 0 = none
	std::shared_ptr<const GDRemap> _gdRemap;   // m_remapKeys (+0x760, updateRemapKeys) as the remap they stand for
	int rg(int group) const;
	// (the trigger-id predicate is GameObject::isTrigger / isTriggerObject - GD's own rule; see GameObject.h)
	bool activate22(int id);                    // true when the id was handled

	// a trigger fires (spawned, reached, touched): dispatched by the object's GD class to that class's triggerObject
	void triggerActivated(float dt);
	// GD's triggerObject(layer, uniqueID, remapKeys) of EffectGameObject / SpawnTriggerGameObject / RandTriggerGameObject (spawnObject passes
	// (layer, 0, the chain's keys), checkSpawnObjects (layer, 0, null)); all three run the trigger's body (triggerBody)
	void triggerObject(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys);
	void triggerObjectSpawn(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys);
	void triggerObjectRand(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys);
	void runTriggerObject(const std::vector<int>* remapKeys);
	void triggerBody(float dt);
	float _trigDt = 0.f;   // (triggerActivated's dt, for the body)
	void ensureChannel(int channelID);
	ax::Color32 copiedChannelColor(int channelID);
	static EffectGameObject* create(std::string_view frame);
};