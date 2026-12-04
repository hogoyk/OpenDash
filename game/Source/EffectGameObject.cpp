#include "VisualCapture.h"
#include "ODEnv.h"
#include "EffectGameObject.h"
#include "GDClassTable.h"
#include <cstring>
#include <fstream>
#include "GJRobotSprite.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "BaseGameLayer.h"
#include "ColorAction.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/log.h"
#include "PlayLayer.h"
#include "PlayerObject.h"
#include <cstdio>

USING_NS_AX;

void EffectGameObject::triggerActivated(float dt)
{
	_trigDt = dt;
	const std::vector<int>* keys = _activeRemap ? &_activeRemap->gdKeys : nullptr;
	const GDClass cls = gdClassForId(getID());
	if (gdClassDerives(cls, GDClass::RandTriggerGameObject)) triggerObjectRand(_bgl, 0, keys);
	else if (gdClassDerives(cls, GDClass::SpawnTriggerGameObject)) triggerObjectSpawn(_bgl, 0, keys);
	else triggerObject(_bgl, 0, keys);
}

void EffectGameObject::triggerObject(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys)
{
	runTriggerObject(remapKeys);
}
void EffectGameObject::triggerObjectSpawn(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys)
{
	runTriggerObject(remapKeys);
}
void EffectGameObject::triggerObjectRand(BaseGameLayer* layer, int uniqueID, const std::vector<int>* remapKeys)
{
	runTriggerObject(remapKeys);
}

// keys a caller passes that are not the chain's (a mod's own call) stand for their remap during this firing
void EffectGameObject::runTriggerObject(const std::vector<int>* remapKeys)
{
	const bool own = remapKeys && _bgl && !(_activeRemap && &_activeRemap->gdKeys == remapKeys);
	std::shared_ptr<const GDRemap> saved;
	if (own)
	{
		saved = _activeRemap;
		_activeRemap = _bgl->remapFromKeys(*remapKeys);
	}
	triggerBody(_trigDt);
	if (own) _activeRemap = saved;
}

// a channel a trigger names exists from then on, white, opacity 255, no blending (its reset value too)
void EffectGameObject::ensureChannel(int channelID)
{
	if (_bgl->_colorChannels.contains(channelID)) return;
	const SpriteColor white(Color32::white, 255, false);
	_bgl->_colorChannels.insert({channelID, white});
	_bgl->_originalColors.insert({channelID, white});
}

// the colour a copy reads at fire time: the source channel followed through at most three copy links (a link to a
// missing channel adds a default one and stops there), then the trigger's HSV
Color32 EffectGameObject::copiedChannelColor(int channelID)
{
	ensureChannel(channelID);
	auto& channels = _bgl->_colorChannels;
	SpriteColor source = channels.at(channelID);
	for (int links = 0; links < 3 && source._copyingColorID != -1; links++)
		source = channels[source._copyingColorID];
	Color32 col = source._color;
	GameToolbox::applyHSV(_hsv, &col);
	return col;
}

void EffectGameObject::triggerBody(float)
{
	// A trigger without Multi Trigger (key 87, +0x690) fires once per attempt, however reached: 2.2081 spawnObject (0x21b030) refuses a non-multi
	// trigger that already fired; triggerActivated (0x4a8790) sets the activated flag (+0x5b4) whenever +0x690 is 0, spawn chains included.
	if (!_bgl || (_wasTriggerActivated && !_multiTriggered))
		return;

	auto pl = PlayLayer::getInstance();

	if (!_multiTriggered)
		this->_wasTriggerActivated = true;

	auto id = getID();
	VisualCapture::activityTrigger(this);   // OPENDASH_ACTIVITY (tools/activity_compare.py)

	// Touch trigger (1595): firing only REGISTERS a TouchToggleAction (runTouchTriggerCommand :485725); the group is
	// toggled later by the player's button (BaseGameLayer::playerButton).
	if (id == 1595)
	{
		_bgl->_touchActions.push_back({this, _targetGroupId, pB(81), pI(82, 0), pI(198, 0), pB(89), _activeRemap});
		return;
	}

	// Ghost-trail triggers (GD 2.206 EffectGameObject::triggerObject -> toggleGhostEffect): id 32 enables the player echo,
	// id 33 disables it
	if (id == 32 || id == 33)
	{
		bool on = (id == 32);
		if (pl)
		{
			if (pl->_player1) pl->_player1->enableGhostTrail(on);
			if (pl->_player2) pl->_player2->enableGhostTrail(on);
		}
		return;
	}

	// EffectGameObject::customObjectSetup (IDA :299833-299847): the BG / Ground / Obj / G2 colour triggers can never blend and
	// always set opacity 1 - whatever keys 17/35 say
	if (id == 29 || id == 30 || id == 105 || id == 900)
	{
		_blending = false;
		_opacity = 1.f;
	}

	// Legacy (pre-2.0) color/tint triggers imply their target channel from the object id (gdclone color.rs remap)
	if (id == 29)
		_targetColorId = 1000; // BG
	else if (id == 30)
		_targetColorId = 1001; // ground
	else if (id == 105)
		_targetColorId = 1004; // object / 3DL
	else if (id == 744)
		_targetColorId = 1003; // line
	else if (id == 221)
		_targetColorId = 1;
	else if (id == 717)
		_targetColorId = 2;
	else if (id == 718)
		_targetColorId = 3;
	else if (id == 743)
		_targetColorId = 4;

	ensureChannel(_targetColorId);

	// A trigger fired from a remapped spawn chain acts on the remapped groups (spawn key 442): its target and
	// centre group are swapped for the duration of this activation
	struct RemapGuard
	{
		// (key 395 too)
		EffectGameObject* t; int target, center, modCenter; bool on;
		RemapGuard(EffectGameObject* t) : t(t), target(t->_targetGroupId), center(t->_centerGroupID), modCenter(t->_targetModCenterID), on(t->_activeRemap && !t->_activeRemap->empty())
		{
			if (on) { t->_targetGroupId = t->rg(target); t->_centerGroupID = t->rg(center); t->_targetModCenterID = t->rg(modCenter); }
		}
		~RemapGuard() { if (on) { t->_targetGroupId = target; t->_centerGroupID = center; t->_targetModCenterID = modCenter; } }
	} remapGuard(this);

	if (activate22(id))
		return;

	switch (id)
	{
	case 30:
	case 29:
	case 105:
	case 744:
	case 221:
	case 717:
	case 718:
	case 743:
	case 899:
	case 900:   // G2 colour trigger (channel 1009)
	case 915: {   // 915 = the generic Colour trigger (EffectGameObject::triggerObject :315200 -> LABEL_130)
		auto runColor = [&](int channelId, float toOpacity, bool toBlending) {
			// a copy colour: the trigger's colour is the source's as it is now, with the trigger's HSV (the action then
			// follows the live source); only then does the channel apply an HSV
			const bool copies = _copiedColorId > -1;
			if (copies) _color = copiedChannelColor(_copiedColorId);
			auto& targetChan = _bgl->_colorChannels.at(channelId);
			targetChan._applyHsv = copies;

			// Channel exclusivity: stop any color action already animating this channel before starting a new one
			if (targetChan._colorAction)
			{
				_bgl->stopEffectAction(targetChan._colorAction);
				targetChan._colorAction = nullptr;
			}
	
			// keys 15/16: the colour is player colour 1/2 as it is now - a snapshot, not a copy (IDA :186648)
			if (_usePlayerCol && _bgl->_player1)
				_color = _usePlayerCol == 1 ? _bgl->_player1->getMainColor() : _bgl->_player1->getSecondaryColor();
			// GD's new ColorAction replaces the channel's action at creation, copy id included (+116): a plain colour trigger cuts a copy link.
			// It fades from what the channel shows without pulses: the inherited colour of a copying channel, else its base.
			const Color32 fromCol = (targetChan._copyingColorID > 0 && targetChan._activeValid) ? targetChan._inheritedColor
																							  : targetChan._color;
			if (_copiedColorId <= -1)
			{
				targetChan._copyingColorID = -1;
				targetChan._copyOpacity = false;
				targetChan._copyFadeDur = 0.f;
			}
			else
			{
				// GJBaseGameLayer::updateColor (2.2081 0x223970) links the copy (+0x78) at FIRE; the inherited-colour
				// pass then fades from what the channel showed toward the live source, HSV after the lerp
				targetChan._copyingColorID = _copiedColorId;
				targetChan._hsvModifier = _hsv;
				targetChan._applyHsv = true;
				targetChan._copyFadeFrom = fromCol;
				targetChan._copyFadeDur = _duration;
				targetChan._copyFadeElapsed = 0.f;
			}
			auto colorAct = ColorAction::create(
				_duration, &targetChan, fromCol, _color,
				targetChan._opacity, toOpacity * 255.0f, _copiedColorId, &_hsv);
			targetChan._colorAction = colorAct;
			_bgl->runEffectAction(colorAct);
			targetChan._blending = toBlending;
		};
		runColor(this->_targetColorId, this->_opacity, this->_blending);
		// a BG trigger with "Tint Ground" (key 14, +1296) runs the same colour on the ground (1001),
		// opacity 1, no blending (:315175-315189)
		if (getID() == 29 && _tintGround)
			runColor(1001, 1.f, false);
	}
	break;
	// Enter-effect triggers (updateActiveEnterEffect :467525-467620): each id maps to an effect code for both screen sides (channel 0): 22 none,
	// 23 from below, 24 above, 25 left, 26 right, 27 scale up, 28 scale down from 1.75, 55 random angle, 56/57 diagonal, 58/59 vertical by side.
	case 22: case 23: case 24: case 25: case 26: case 27: case 28:
	case 55: case 56: case 57: case 58: case 59: case 1915:
		if (pl) pl->updateActiveEnterEffect(this);
		break;
	case 901:
	{
		// GJBaseGameLayer::triggerMoveCommand (:443531). Target Mode: the offset key 395's group needs to land on key 71's
		// (or a player); Direction Mode scales it to key 396. Both clear all four lock flags.
		ax::Vec2 offset = _offset;
		const bool aim = _useMoveTarget || _directionMode;
		// (triggerMoveCommand's guards: |authored x / max(1, duration)| above 999999, or a lock mod above 99999 on a
		// locked axis (player or camera), and the trigger does nothing at all)
		if ((unsigned)((int)(_offset.x / std::max(1.f, _duration)) + 999999) > 0x1e847eu) break;
		if ((_lockToPlayerX || _lockToCameraX) && std::fabs(_lockModX) > 99999.f) break;
		if ((_lockToPlayerY || _lockToCameraY) && std::fabs(_lockModY) > 99999.f) break;
		if (_dynamicMove && aim)
		{
			_bgl->addDynamicMove(this);   // per-tick re-aim; no command, nothing else runs
			break;
		}
		bool lockX = _lockToPlayerX, lockY = _lockToPlayerY, lockCam = true;
		if (aim)
		{
			// 2.2081 triggerMoveCommand (0x21ea40): tryGetObject (main, else a random member) with 2.2 on (+0x887 = kA40), else tryGetMainObject. Key 138
			// aims at P1, 200 at P2 only in dual mode (+0x422). Missing / same object: (0,0); Direction: ccpNormalize * key 396; Target zeroes key 101's axis. Clears ALL FOUR locks.
			auto pick = [&](int g) { return _bgl->_enable22 ? _bgl->tryGetObject(g) : _bgl->tryGetMainObject(g); };
			GameObject* from = pick(_targetModCenterID > 0 ? _targetModCenterID : _targetGroupId);
			GameObject* dst = nullptr;
			PlayerObject* p = nullptr;
			if (_moveTargetP1) p = _bgl->_player1;
			else if (_moveTargetP2) p = pl && pl->_isDualMode ? _bgl->_player2 : _bgl->_player1;
			else dst = pick(_centerGroupID);
			offset = ax::Vec2(0.f, 0.f);
			if (from && (p || dst) && from != dst)
			{
				// REAL positions (start + move offsets): an off-screen / hidden object's node is not updated, so its getPosition() is
				// stale
				const ax::Vec2 to = p ? p->getPosition() : dst->getRealPosition();
				const ax::Vec2 fp = from->getRealPosition();
				offset = ax::Vec2(to.x - fp.x, to.y - fp.y);
			}
			if (_directionMode)
			{
				const float len = std::sqrt(offset.x * offset.x + offset.y * offset.y);
				offset = (len == 0.f ? ax::Vec2(1.f, 0.f) : ax::Vec2(offset.x / len, offset.y / len)) * _moveDistance;
			}
			if (_useMoveTarget)
			{
				if (_moveTargetMode == 1) offset.y = 0.f;
				else if (_moveTargetMode == 2) offset.x = 0.f;
			}
			lockX = lockY = lockCam = false;
		}
		if (_silent)
		{
			_bgl->moveObjectsSilent(_targetGroupId, offset.x, offset.y);
			break;
		}
		// (a Lock to Camera axis - keys 141/142, used when that axis has no player lock - locks the same way)
		const bool camX = lockCam && _lockToCameraX && !lockX, camY = lockCam && _lockToCameraY && !lockY;
		const bool lx = lockX || camX, ly = lockY || camY;
		// createMoveCommand (2.2081 0x25c700): an axis gets its tween (+0x190 / +0x194) only with an offset AND not locked (player or camera);
		// a locked axis's offset is dropped. A move with no tween finishes on the plain clock, `duration <= elapsed`, no first-step skip (0x257900).
		if (lx) offset.x = 0.f;
		if (ly) offset.y = 0.f;
		_bgl->runMoveCommand(_duration, offset, _easing, _easeRate, _targetGroupId, lockX, lockY);
		{
			// the command just queued: its lock modifiers, and a
			// duration -1 move that only locks to the player follows until it is stopped
			const bool xSlot = offset.x != 0.f && !lx, ySlot = offset.y != 0.f && !ly;
			_bgl->tagLastMoveCommand(_lockModX, _lockModY,
									 _duration == -1.f && !xSlot && !ySlot && (lx || ly), camX, camY);
			_bgl->tagLastCommandOwner(_groups);
		}
		break;
	}
	case 1346:  // Rotate trigger (gdclone rotate.rs / trigger.rs:740-768) - GJBaseGameLayer::triggerRotateCommand
	{           // (:443854)
		// Target Mode (100) / Direction Mode (394) replace the authored 68/69 angle with an aimed one; with Dynamic Mode (397) AND a real
		// duration NO command is created: the angle is recomputed and applied every tick (addDynamicRotate / processDynamicRotates).
		const bool aim = _useMoveTarget || _directionMode;
		if (_dynamicMove && _duration != 0.f && aim)
		{
			_bgl->addDynamicRotate(this);
			break;
		}
		float angle = _rotateTimes360 * 360.f + _rotateDegrees;
		if (aim)
		{
			GameObject *A = nullptr, *B = nullptr, *C = nullptr;
			_bgl->getRotateCommandTargets(this, &A, &B, &C);
			// all three must resolve, else GD keeps the authored angle (:443866-:443878)
			if (A && B && C)
				angle = _bgl->rotateCommandAngleDelta(this, A, B, C);
		}
		_bgl->runRotateCommand(_duration, angle, _easing, _easeRate, _targetGroupId, _centerGroupID,
							   _lockObjectRotation);
		_bgl->tagLastCommandOwner(_groups);
		break;
	}
	case 1585:  // Animate trigger -> GJBaseGameLayer::playAnimationCommand (:315513, :422978-423001)
		if (_targetGroupId > 0 && _bgl->_groups.contains(_targetGroupId))
			for (GameObject* o : _bgl->_groups[_targetGroupId]._objects)
			{
				if (o->_beast) static_cast<GDBeastSprite*>(o->_beast)->playAnimationIndex(_animationID);
				else o->triggerAnimation();   // vtable+752: EnhancedGameObject::triggerAnimation
			}
		break;
	case 1347:  // Follow trigger (gdclone follow.rs / trigger.rs:770-790)
		_bgl->runFollowCommand(_duration, _targetGroupId, _centerGroupID, _followXMod, _followYMod);
		_bgl->tagLastCommandOwner(_groups);
		break;
	case 3022:  // Teleport trigger: triggerObject -> teleportPlayer(this, nullptr) = player 1 (:314981)
		if (auto pl = PlayLayer::getInstance()) pl->teleportPlayer(this, nullptr);
		break;
	case 1520:  // Shake trigger (EffectGameObject::triggerObject :315487-315494)
		if (_duration > 0.f && _shakeStrength > 0.f)
			if (auto pl = PlayLayer::getInstance()) pl->shakeCamera(_duration, _shakeStrength, _shakeInterval);
		break;
	case 1616:  // Stop trigger (gdclone stop.rs): kill in-flight move/rotate/follow on the group
		// Event Links (TriggerControlGameObject::triggerObject 2.2081 0x4c3320 / 2.2091): by control id (key 535, +0x69c) every listener with it,
		// else (controlTriggersInGroup 2.2091 0x325e5c) each 3604 in the group's listeners; Stop erases them, Pause / Resume flag them.
		if (pB(535))
			_bgl->controlEventLink(-1, _targetGroupId, _stopMode);
		else if (auto git = _bgl->_groups.find(_targetGroupId); git != _bgl->_groups.end())
		{
			const std::vector<GameObject*> members = git->second._objects;
			for (GameObject* o : members)
				if (o && o->_isTrigger && o->getID() == 3604) _bgl->controlEventLink(o->_uniqueID, -1, _stopMode);
		}
		if (_stopMode == 1 || _stopMode == 2)   // Pause / Resume (key 580; TriggerControlGameObject::triggerObject 0x4c3320)
		{
			_bgl->pauseGroupActions(_targetGroupId, _stopMode == 1);
			break;
		}
		_bgl->stopGroupActions(_targetGroupId);
		// ... and the registered on-death actions of triggers in that group
		std::erase_if(_bgl->_deathActions, [this](GameObject* t) {
			return std::find(t->_groups.begin(), t->_groups.end(), _targetGroupId) != t->_groups.end();
		});
		break;
	case 1007: {
		// GJEffectManager::runOpacityActionOnGroup (:481464): from = the group's CURRENT opacity (a running fade included),
		// the previous action replaced, a duration <= 0 lands at once.
		auto& grp = _bgl->_groups[_targetGroupId];
		_bgl->stopEffectActionByTag(1007000 + _targetGroupId);
		if (_duration <= 0.f)
			grp.setAlpha(_opacity);
		else
		{
			auto tw = ActionTween::create(_duration, fmt::format("ga_{}", _targetGroupId), grp._alpha, _opacity);
			tw->setTag(1007000 + _targetGroupId);
			_bgl->runEffectAction(tw);
		}
		break;
	}
	case 1006: {
		// PULSE: plain RGB (keys 7/8/9) or, in HSV mode (key 48), the copied channel (key 50) through the trigger HSV - both
		// resolved per frame by the pulse's envelope. An HSV pulse's source channel is made to exist (white) when it fires.
		if (_pulseMode && _copiedColorId != -1)
			copiedChannelColor(_copiedColorId);

		if (_pulseType == 0)
		{
			// Channel pulse = runPulseEffect (:481838, args from triggerEffect :315209): a live envelope re-applied by processColors every frame,
			// never written into the channel (a colour trigger or copy source moving under it shows through).
			ensureChannel(_targetGroupId);
			BaseGameLayer::ChannelPulse p;
			p.fadeIn = _fadeIn;
			p.hold = _hold;
			p.fadeOut = _fadeOut;
			p.target = _targetGroupId;
			p.mode = _pulseMode ? 1 : 2;   // key 48 (+1416)
			p.rgb = _color;
			p.hsv = _hsv;
			p.copyId = _copiedColorId > 0 ? _copiedColorId : 0;   // key 50 (+1440)
			p.multHsv = _pulseMultHsv;                           // key 210 (+1448)
			_bgl->runChannelPulse(p, _pulseExclusive);           // key 86 (+1447)
		}
		else
		{
			// GROUP pulse = the same PulseEffectAction (runPulseEffect :481838 with isGroup, args from triggerEffect :315209) in the group's action
			// LIST; each object folds them (colorForGroupID :477436, GameObject::update). Key 65 main only (+1445 -> +56), 66 detail only (+1446 -> +57), 86 exclusive (+1447) clears the list.
			BaseGameLayer::GroupPulse p;
			p.fadeIn = _fadeIn;
			p.hold = _hold;
			p.fadeOut = _fadeOut;
			p.target = _targetGroupId;
			p.mode = _pulseMode ? 1 : 2;
			p.rgb = _color;
			p.hsv = _hsv;
			p.copyId = _copiedColorId > 0 ? _copiedColorId : 0;
			p.multHsv = _pulseMultHsv;
			p.mainOnly = _mainOnly;
			p.detailOnly = _detailOnly;
			_bgl->runGroupPulse(p, _pulseExclusive);
		}
		break;
	}
	case 1049:   // EffectGameObject::triggerObject (0x4a5f30) case 0x419: GJBaseGameLayer::toggleGroup(target, +0x675)
		_bgl->toggleGroup(_targetGroupId, _activateGroup);
		break;
	case 1812:
		_bgl->_deathActions.push_back(this);   // On Death: registered now, run by playerDied
		break;
	case 1611:
		// Count trigger (runCountTrigger): register with the item's count NOW; it acts when the count later
		// crosses the target (BaseGameLayer::setItemCount).
		_bgl->_countActions.push_back({this, _bgl->itemCount(_itemID)});
		break;
	case 1811:
	{
		// Instant count: compare now (0 ==, 1 >, 2 <) and toggle the group if it holds.
		const int have = _bgl->itemCount(_itemID);
		const bool hold = _compareOp == 1 ? have > _itemTarget : _compareOp == 2 ? have < _itemTarget : have == _itemTarget;
		if (hold)
		{
			_bgl->toggleGroup(_targetGroupId, _activateGroup);
			if (_activateGroup) _bgl->spawnGroup(_targetGroupId, 0.f, 0.0, _activeRemap);
		}
		break;
	}
	case 1268:
	{
		// on physics ticks, not the cocos scheduler
		const double carry = _spawnCarry;
		_spawnCarry = 0.0;
		// SpawnTriggerGameObject (:314465): the delay variance (key 556) comes from the game's RNG (delay + (2 * rand01 - 1) * range, at least 0);
		// the chain gets this trigger's remaps (key 442) ahead of its own, which "reset remap" (key 581) drops.
		float delay = _spawnDelay;
		if (const float range = pF(556); range != 0.f) delay = std::max(0.f, delay + (2.f * _bgl->rand01() - 1.f) * range);
		// SpawnTriggerGameObject::updateRemapKeys (2.2081 0x4b90f0): with its own table (m_remapKey >= 1) the keys are [own, the chain's unless reset
		// (key 581)], ending in -this uid when no root is left; without one they are the chain's, a reset keeping the previous keys (GD reuses m_remapKeys).
		const bool reset = pB(581);
		if (_gdRemapKey >= 1)
		{
			const std::vector<int>& incoming = _activeRemap ? _activeRemap->gdKeys : BaseGameLayer::kNoRemapKeys;
			std::vector<int> keys{_gdRemapKey};
			if (!reset) keys.insert(keys.end(), incoming.begin(), incoming.end());
			if (incoming.empty() || reset) keys.push_back(-(_uniqueID + 1));
			_gdRemap = _bgl->remapFromKeys(keys);
		}
		else if (!reset)
			_gdRemap = _activeRemap;
		_bgl->spawnGroup(_targetGroupId, delay, carry, _gdRemap, pB(441), this);
		break;
	}
	}
}

// EffectGameObject::init (2.2091 0x647650): the frame init and commonSetup GameObject::init does; the trigger keeps the
// layer it fires into. (`new T()` zero-fills the fields without an initialiser.)
EffectGameObject* EffectGameObject::create(std::string_view frame)
{
	auto* trigger = new EffectGameObject();
	if (!trigger->init(frame))
	{
		delete trigger;
		return nullptr;
	}
	trigger->_bgl = BaseGameLayer::getInstance();
	trigger->autorelease();
	return trigger;
}

// ============================================ GD 2.2 triggers ============================================
// Keys from IDA's customObjectSetup per class; runtime from EffectGameObject::triggerObject / GJBaseGameLayer / GJEffectManager.

void EffectGameObject::setProp(int key, std::string_view v)
{
	_props[key] = std::string(v);
	auto it = std::lower_bound(_propNum.begin(), _propNum.end(), key, [](const PropNum& p, int k) { return p.key < k; });
	const PropNum n{key, GameToolbox::stoi(v), GameToolbox::stof(v)};
	if (it != _propNum.end() && it->key == key) *it = n;
	else _propNum.insert(it, n);
}
int EffectGameObject::pI(int key, int def) const
{
	const PropNum* p = propNum(key);
	return p ? p->i : def;
}
float EffectGameObject::pF(int key, float def) const
{
	const PropNum* p = propNum(key);
	return p ? p->f : def;
}
double EffectGameObject::pD(int key, double def) const
{
	auto it = _props.find(key);
	return it == _props.end() ? def : std::atof(it->second.c_str());
}
bool EffectGameObject::pB(int key, bool def) const
{
	const PropNum* p = propNum(key);
	return p ? p->i != 0 : def;
}
const std::string* EffectGameObject::pS(int key) const
{
	auto it = _props.find(key);
	return it == _props.end() ? nullptr : &it->second;
}

int EffectGameObject::rg(int group) const
{
	return _activeRemap ? _activeRemap->apply(group) : group;
}

// (The trigger-id predicate lives in GameObject::isTrigger - a verbatim port of GD's GameObject::isTrigger :173416 - plus
// GameObject::isTriggerObject for the ids the sprite table cannot render; there is deliberately no 2.2 id list here.)

namespace
{
	std::vector<int> splitInts(const std::string* s)
	{
		std::vector<int> out;
		if (!s) return out;
		int v = 0;
		bool in = false, neg = false;
		for (char c : *s)
		{
			if (c == '-' && !in) { neg = true; continue; }
			if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); in = true; }
			else if (in || neg) { out.push_back(neg ? -v : v); v = 0; in = false; neg = false; }
		}
		if (in) out.push_back(neg ? -v : v);
		return out;
	}
	// GJBaseGameLayer::performMathOperation (:429227) / performMathRounding (:429269) / performMathSign (:429300)
	double mathOp(double a, double b, int op)
	{
		switch (op)
		{
		case 1: return a + b;
		case 2: return a - b;
		case 3: return a * b;
		case 4: return b == 0.0 ? 0.0 : a / b;
		default: return 0.0;
		}
	}
	double mathRound(double v, int mode)
	{
		switch (mode)
		{
		case 1: return std::round(v);
		case 2: return std::floor(v);
		case 3: return std::ceil(v);
		default: return v;
		}
	}
	double mathSign(double v, int mode) { return mode == 1 ? std::fabs(v) : mode == 2 ? -std::fabs(v) : v; }
	double q1000(float v) { return (double)(std::roundf(v * 1000.f) / 1000.f); }
	// tryGetMainObject (:423396): the key-274 parent, else the single-object group, else nothing. A lowest-uniqueID scan is only right for
	// triggers whose own rule says so (follow 1347, adv-follow 3016).
	GameObject* groupMain(BaseGameLayer* bgl, int group) { return bgl->tryGetMainObject(group); }
}

bool EffectGameObject::activate22(int id)
{
	if (!GameObject::isTriggerObject(id) || id == 1268) return false;
	auto* bgl = _bgl;
	auto* pl = PlayLayer::getInstance();
	const auto remap = _activeRemap;
	auto spawn = [&](int group) { if (group > 0) bgl->spawnGroup(group, 0.f, 0.0, remap); };

	switch (id)
	{
	// ---------------------------------------------------------------- music / sfx (SongTriggerGameObject)
	case 1934:   // Song: activateSongTrigger (:446501) - key 392 song id, 406 volume, 408 start ms,
	{            // 410 end ms, 409 fade in ms, 411 fade out ms, 399 keep the running song, 400 queue
		if (!pl) return true;
		pl->songTrigger(this);
		return true;
	}
	case 3605:   // Song Edit: activateSongEditTrigger (:447107) -> applySFXEditTrigger(music channel)
		if (pl)
		{
			// applySFXEditTrigger: 417/414 stop the channel, 418 sets the volume (406), the rest leaves it alone
			pl->songEditTrigger(this);
			// key 51 (> 0) is GD's proximity volume group - not modelled
		}
		return true;
	case 3602:   // SFX: activateSFXTrigger - key 392 sound id (0 = none), 406 volume
		if (pl) pl->playSFX(this);
		return true;
	case 3603:   // SFX Edit: activateSFXEditTrigger (0x241e50) - the channels of group 457's SFX triggers / 455 / 416
		if (pl) pl->sfxEditTrigger(this);
		return true;
	case 2999:   // MG offset: updateMGOffsetY(29 offset, 10 duration, 30/85 easing) (:449303) - tween 20
		if (pl)
		{
			const float to = pF(29), dur = pF(10);
			if (dur <= 0.f)
			{
				pl->gdStopTween(20);
				pl->_cf[151] = to;
			}
			else
				pl->gdTweenValue(pl->_cf[151], to, 20, dur, pI(30), pF(85));
		}
		return true;
	case 3029:   // Change BG (533 = the id): swapBackground
		if (pl && pI(533) > 0) pl->swapBackground(pI(533));
		return true;
	case 3031:   // Change MG (533): swapMiddleground (:418904)
		if (pl) pl->createMiddleground(pI(533));
		return true;
	case 3030:   // Change Ground (533): swapGround (:418154). ArtTriggerGameObject::triggerObject :302592.
		if (pl) pl->swapGround(pI(533));
		return true;
	case 3606:   // BG speed (updateBGArtSpeed :430921): |v| > 999 -> 0.1
		if (pl)
		{
			const float x = pF(143, 0.f), y = pF(144, 0.f);
			pl->_cf[173] = std::fabs(x) > 999.f ? 0.1f : x;
			pl->_cf[174] = std::fabs(y) > 999.f ? 0.1f : y;
		}
		return true;
	case 3612:   // MG speed (updateMGArtSpeed :430959): |x| > 999 -> 0.3, |y| > 999 -> 0.5
		if (pl)
		{
			const float x = pF(143, 0.f), y = pF(144, 0.f);
			pl->_cf[175] = std::fabs(x) > 999.f ? 0.3f : x;
			pl->_cf[176] = std::fabs(y) > 999.f ? 0.5f : y;
		}
		return true;
	case 3006:   // Area move: GJBaseGameLayer::triggerAreaEffect (:467887) -> addAreaEffect
	case 3007: case 3008: case 3009:   // area rotate / scale / fade: their own kind lists, same instance machinery
	case 3010:   // Area tint: the same instance list kind (processAreaVisualActions :470151 reads it per frame)
		bgl->addAreaEffect(this);
		return true;
	case 3017: case 3018: case 3019: case 3020: case 3021:   // Enter move / rotate / scale / fade / tint
		if (pl) pl->updateActiveEnterEffect(this);
		return true;
	case 3023:   // Stop Custom Enter Effect (:467641): remove the channel's custom effect(s) (see PlayLayer)
		if (pl) pl->stopCustomEnterEffect(this);
		return true;
	case 3016:   // Advanced follow: an instance stepped every tick (processAdvancedFollowActions :453627)
		bgl->addAdvancedFollow(this);
		return true;
	case 3660:   // Edit / Re-Target Advanced Follow (GJBaseGameLayer::triggerAdvancedFollowEditCommand 0x22eac0)
	case 3661:
		bgl->triggerAdvancedFollowEditCommand(this);
		return true;
	case 3608:   // Spawn Particle: re-fire the target group's 2065 particle objects (:315049)
		bgl->spawnParticleTrigger(this);
		return true;
	case 1814:   // Follow player Y: createPlayerFollowCommand (processPlayerFollowActions :427914)
		bgl->addFollowPlayerY(this);
		return true;
	case 2067:   // Scale: triggerTransformCommand (:423422) - the factors it bakes are resolved in
		bgl->addScaleAction(this);   // addScaleAction: 150/151 (0 -> 1), 153/154 reciprocals, 133 only-move,
		return true;                 // 577 relative to the centre's accumulated scale; 452 = scale in the centre's rotated frame
	case 3032:   // a keyframe is data for 3033, never activated itself
		return true;
	case 3613:   // UI settings: its layout ran once at level load (positionUIObjects) - activating it does nothing
		return true;
	case 3033:   // Keyframe animation: playKeyframeAnimation (:451933)
		bgl->addKeyframeAnimation(this);
		return true;
	case 3024:   // Area stop (:314976): controlAreaEffectWithID(target = key 51, or 226 when set)
		bgl->stopAreaEffect(pI(226) != 0 ? pI(226) : _targetGroupId);
		return true;
	case 3011:   // Edit area move: triggerAreaEffectAnimation (:426494)
	case 3012: case 3013: case 3014: case 3015:   // (the same code; the id only picks the editor's keys)
		bgl->triggerAreaEdit(this);
		return true;
	case 2903:   // Gradient: GJBaseGameLayer::triggerGradientCommand (:436326)
		if (pl) pl->triggerGradientCommand(this);
		return true;
	// ---------------------------------------------------------------- shaders (GJBaseGameLayer::triggerShaderCommand)
	case 2904: case 2905: case 2907: case 2909: case 2910: case 2911: case 2912: case 2913: case 2914:
	case 2915: case 2916: case 2917: case 2919: case 2920: case 2921: case 2922: case 2923: case 2924:
		if (pl) pl->triggerShaderCommand(this);
		return true;
	// ---------------------------------------------------------------- items
	case 3619:   // Item Edit: GJBaseGameLayer::activateItemEditTrigger (:459103-459243)
	{
		int tmode = pI(478), tid = _targetGroupId;
		const int id1 = pI(80), id2 = pI(95), m1 = pI(476), m2 = pI(477);
		if (tmode <= 0) { if (tid <= 0) return true; tmode = 1; }
		else if (tid <= 0 && tmode != 3) return true;
		bool v1 = m1 != 0 && (id1 > 0 || m1 == 3 || m1 == 4);
		const bool v2 = m2 != 0 && (id2 > 0 || m2 == 3 || m2 == 4);
		int mode1 = m1, item1 = id1;
		bool use2 = false;
		if (v2) { if (v1) use2 = true; else { mode1 = m2; item1 = id2; v1 = true; } }
		double v = v1 ? bgl->getItemValue(mode1, item1) : 0.0;
		if (use2) v = mathOp(v, bgl->getItemValue(m2, id2), std::max(1, pI(481)));
		const double mod1 = q1000(pF(479));
		double r = v1 ? mathOp(v, mod1, std::max(3, pI(482))) : mod1;
		r = mathSign(mathRound(r, pI(485)), pI(578));
		if (const int op = pI(480); op != 0) r = mathOp(bgl->getItemValue(tmode, tid), r, op);
		r = mathSign(mathRound(r, pI(486)), pI(579));
		if (tmode == 1) bgl->setItemCount(std::clamp(tid, 0, 9999), (int)r);
		else if (tmode == 2) bgl->setTimerValue(tid, r);
		else if (tmode == 3)
		{
			bgl->_points = (int)r;
			bgl->_hasPoints = true;
		}
		return true;
	}
	case 3620:   // Item Compare: activateItemCompareTrigger (:429330-429490)
	{
		const int id1 = pI(80), id2 = pI(95), m1 = pI(476), m2 = pI(477);
		double left = mathOp(bgl->getItemValue(std::max(m1, 1), id1), q1000(pF(479)), pI(480) <= 0 ? 3 : pI(480));
		left = mathSign(mathRound(left, pI(485)), pI(578));
		const bool real2 = m2 != 0 && (id2 > 0 || m2 == 3 || m2 == 4);
		const double mod2 = q1000(pF(483));
		double right = real2 ? mathOp(bgl->getItemValue(m2, id2), mod2, pI(481) <= 0 ? 3 : pI(481)) : mod2;
		right = mathSign(mathRound(right, pI(486)), pI(579));
		const double tol = q1000(pF(484));
		bool ok = false;
		switch (pI(482))
		{
		case 0: ok = std::fabs(left - right) <= tol; break;
		case 1: ok = left + tol > right; break;
		case 2: ok = left + tol >= right; break;
		case 3: ok = left - tol < right; break;
		case 4: ok = left - tol <= right; break;
		case 5: ok = std::fabs(left - right) > tol; break;
		default: break;
		}
		spawn(ok ? _targetGroupId : _centerGroupID);
		return true;
	}
	case 3663:   // Progress (2.209): GJBaseGameLayer::activateProgressTrigger (Android 0x9ec880), platformer levels only -
	{            // the value (key 602) or item 95's count (605), clamped 0..99, raises the progress (or adds to it with 603);
				 // ProgressGameObject::customObjectSetup (0x894f4c) keys 602 / 603 / 605 / 80 / 95
		if (!bgl->_platformerLevel) return true;
		const int cur = bgl->_platformerProgress;
		int v = pB(605) ? bgl->itemCount(pI(95)) : pI(602);
		v = std::clamp(v, 0, 99);
		v = pB(603) ? v + cur : std::max(v, cur);
		bgl->_platformerProgress = std::clamp(v, 0, 99);   // setPlatformerProgress
		if (pI(80) > 0) bgl->setItemCount(pI(80), bgl->_platformerProgress);   // updateCountForItem + the counters
		return true;
	}
	case 3641:   // Persistent Item: activatePersistentItemTrigger (:459244-459350)
	{
		const int item = std::clamp(pI(80), 0, 9999);
		const bool persist = pB(491), all = pB(492), reset = pB(493), timer = pB(494);
		if (!timer)
		{
			if (!all)
			{
				if (persist) bgl->_persistentItems[item] = bgl->itemCount(item);
				else bgl->_persistentItems.erase(item);
				if (reset) bgl->setItemCount(item, 0);
			}
			else
			{
				if (reset)
				{
					std::vector<int> ids;
					for (auto& [k, v] : bgl->_itemCounts) ids.push_back(k);
					for (int k : ids) bgl->setItemCount(k, 0);
				}
				if (!persist) bgl->_persistentItems.clear();
			}
		}
		else
		{
			if (!all)
			{
				if (persist) bgl->_persistentTimers[item] = bgl->timerValue(item);
				else bgl->_persistentTimers.erase(item);
				if (reset && bgl->_timers.contains(item)) bgl->setTimerValue(item, 0.0);
			}
			else
			{
				if (reset)
				{
					std::vector<int> ids;
					for (auto& [k, t] : bgl->_timers) ids.push_back(k);
					for (int k : ids) bgl->setTimerValue(k, 0.0);
				}
				if (!persist) bgl->_persistentTimers.clear();
			}
		}
		return true;
	}
	case 1817:   // Pickup: addPickupTrigger (:459042; modes 1/2 use the float multiplier key 449, asm-confirmed)
	{
		const int item = std::clamp(_itemID, 0, 9999);
		const int count = bgl->itemCount(item);
		const int mode = pI(88);
		const float mult = pF(449);
		if (mode == 1) bgl->setItemCount(item, (int)std::lroundf((float)count * mult));
		else if (mode == 2) { if (mult != 0.f) bgl->setItemCount(item, (int)std::lroundf((float)count / mult)); }
		else bgl->setItemCount(item, pB(139) ? pI(77) : count + pI(77));
		return true;
	}
	// ---------------------------------------------------------------- time
	case 3614:   // Time: GJEffectManager::startTimer (:486742)
	{
		const int item = std::clamp(pI(80), 0, 9999);
		const bool existed = bgl->_timers.contains(item);
		auto& t = bgl->_timers[item];
		t.target = pD(473);
		t.stopEnabled = pB(474);
		t.timeMod = pF(470);
		t.group = _targetGroupId;
		t.remap = remap;
		t.running = !pB(471);
		if (!existed || !pB(468)) bgl->setTimerValue(item, pD(467));
		return true;
	}
	case 3615:   // Time Event: runTimerTrigger (:488084) - a crossing of the target time spawns the group
		bgl->_timers[std::clamp(pI(80), 0, 9999)].events.push_back({pD(473), _targetGroupId, pB(475), remap});
		return true;
	case 3617:   // Time Control: 0 resume, 1 pause (:429511, resumeTimer :479898 / pauseTimer :479931)
	{
		const int item = std::clamp(pI(80), 0, 9999);
		if (auto it = bgl->_timers.find(item); it != bgl->_timers.end())
		{
			if (pI(472) == 0) it->second.running = true;
			else if (pI(472) == 1) it->second.running = false;
		}
		return true;
	}
	// ---------------------------------------------------------------- events + collisions
	case 3604:   // Event Link: activateEventTrigger (:464167) - (un)register listeners
	{
		const int key = pI(525) + 10000 * pI(447);
		for (int ev : splitInts(pS(430)))
		{
			auto& v = bgl->_eventListeners[{ev, key}];
			if (pB(431)) std::erase_if(v, [&](const BaseGameLayer::EventListener& l) { return l.group == _targetGroupId; });
			else v.push_back({_targetGroupId, remap, _uniqueID, pI(534), false});   // (+0x5c8, +0x39c, +0x698, +0xc = 0)
		}
		return true;
	}
	case 1815:   // Collision trigger: registerCollisionTrigger (:485517)
	case 3609:   // Instant Collision (:315057-315100)
	{
		const bool p1 = pB(138), p2 = pB(200), pp = pB(201);
		const int a = pp ? 10000 : p1 ? 10000 : p2 ? 10001 : _itemID;
		const int b = pp ? 10001 : pI(95);
		if (id == 3609)
		{
			bool hit = bgl->checkBlockCollision(a, b);
			if (!hit && p1 && p2 && !pp) hit = bgl->checkBlockCollision(10001, b);
			spawn(hit ? _targetGroupId : _centerGroupID);
		}
		else
		{
			bgl->_collisionActions.push_back({a, b, pB(93), _activateGroup, _multiTriggered, _targetGroupId, false, remap});
			if (p1 && p2 && !pp)
				bgl->_collisionActions.push_back({10001, b, pB(93), _activateGroup, _multiTriggered, _targetGroupId, false, remap});
		}
		return true;
	}
	case 3640:   // Collision State Block: touched -> registered (spawns 51); untouched -> spawns 71
		bgl->touchStateObject(this, remap);
		return true;
	case 3643:   // Toggle Block (a RingObject the player touches): the toggle-orb effect on group 51
		bgl->toggleGroup(_targetGroupId, _activateGroup);
		return true;
	// ---------------------------------------------------------------- random / sequence / reset
	case 1912:   // Random: v = rand01 * 100; group 71 when v > chance, else 51 (:315393-315410)
		spawn(bgl->rand01() * 100.f > _duration ? _centerGroupID : _targetGroupId);
		return true;
	case 2068:   // Advanced Random: getRandomGroupID (:311477) over the (group, chance) list in key 152
	{
		const auto list = splitInts(pS(152));
		int total = 0;
		for (size_t k = 1; k < list.size(); k += 2) total += list[k];
		const int pick = (int)std::lroundf(bgl->rand01() * (float)total);
		int run = 0, group = 0;
		for (size_t k = 0; k + 1 < list.size(); k += 2)
		{
			run += list[k + 1];
			if (run >= pick) { group = list[k]; break; }
		}
		spawn(rg(group));
		return true;
	}
	case 3607:   // Sequence (:315973-316130): (group, count) steps in key 435
	{
		const auto list = splitInts(pS(435));
		int totalCount = 0;
		for (size_t k = 1; k < list.size(); k += 2) totalCount += list[k];
		const int uid = pB(505) && remap && !remap->empty() ? remap->key : 0;
		auto& st = bgl->_sequenceState.try_emplace({this, uid}, 0, -1.0).first->second;
		int& step = st.first;
		double& last = st.second;
		const double now = bgl->levelTime(), dt = now - last;
		const float minInt = pF(437), resetT = pF(438);
		if (!(minInt <= 0.f || last < 0.0 || dt >= minInt)) return true;
		if (step > 0 && resetT > 0.f && last >= 0.0 && dt > resetT)
			step = pI(439) ? std::max(0, step - (int)std::floor(dt / resetT)) : 0;
		last = now;
		int next = step + 1;
		if (next > totalCount)
		{
			const int mode = pI(436);
			if (mode == 0) return true;
			next = mode == 1 ? 1 : totalCount;
		}
		int run = 0, group = 0;
		for (size_t k = 0; k + 1 < list.size(); k += 2)
		{
			run += list[k + 1];
			if (run >= next) { group = list[k]; break; }
		}
		step = next;
		spawn(rg(group));
		return true;
	}
	case 3618:   // Reset Group: activateResetTrigger (:429060) - collectibles / checkpoints may fire again
		if (auto it = bgl->_groups.find(_targetGroupId); it != bgl->_groups.end())
			for (GameObject* o : it->second._objects)
				if (o && !o->_isTrigger) { o->_hasBeenActivatedP1 = false; o->_hasBeenActivatedP2 = false; }
		return true;
	// ---------------------------------------------------------------- gameplay
	case 2066:   // Gravity: triggerGravityChange (:422792) - an instant m_gravityMod in [0.1, 2]
	{
		const float g = std::clamp(pF(148), 0.1f, 2.0f);
		const bool p1only = pB(138), p2only = pB(200);
		if (pB(201) || pB(284)) { if (bgl->_player1) bgl->_player1->_gravityMod = g; }   // single-player touch: the toucher (P1)
		else
		{
			if (!p2only && bgl->_player1) bgl->_player1->_gravityMod = g;
			if (!p1only && bgl->_player2) bgl->_player2->_gravityMod = g;
		}
		return true;
	}
	case 2900:   // Rotate Gameplay (RotateGameplayGameObject): 166 move, 167 ground, 169 edit
	{            // velocity (582/583 x/y mod, 584 override), 585 don't slide; 171 change channel to 173, 172 channel only
		if (!pB(172))
		{
			if (bgl->_player1)
				bgl->_player1->rotateGameplay(pI(166), pI(167), pB(169), pF(582), pF(583), pB(584), pB(585));
			if (pl && pl->_isDualMode && bgl->_player2)
				bgl->_player2->rotateGameplay(pI(166), pI(167), pB(169), pF(582), pF(583), pB(584), pB(585));
		}
		if (pB(171) && pl) pl->_liveChannel = std::max(0, pI(173));
		return true;
	}
	case 2899:   // Options: processOptionsTrigger (:429800-429895). GameOptionsTrigger::customObjectSetup
	{            // maps 159 +1636, 160 +1640, 161 +1644, 162 +1648, 163 +1652, 165 +1656, 199 +1660,
		// 195 +1664, 532 +1668, 573 +1672, 574 +1676, 575 +1680, 576 +1684, 593 +1688; processOptions runs them in that order,
		// `v == 1` = on, every other value (0 = absent, -1 = the editor's "off") left alone / off.
		auto opt = [&](int key, const std::function<void(bool)>& fn) { if (const int v = pI(key); v != 0) fn(v == 1); };
		opt(162, [&](bool on) { if (bgl->_player1) bgl->_player1->setVisible(!on); });
		opt(163, [&](bool on) { if (bgl->_player2) bgl->_player2->setVisible(!on); });
		// processOptionsTrigger (2.2081 0x223d50): 165/199 = 1 -> PlayerObject::disablePlayerControls (drops the
		// buffered jump, keeps the held-button map), -1 -> enablePlayerControls (re-presses a jump still held)
		opt(165, [&](bool on) {
			if (bgl->_player1)
			{
				if (on) bgl->_player1->disablePlayerControls();
				else bgl->_player1->enablePlayerControls();
			}
			if (const char* f = odGetenv("OPENDASH_SMOKE_OUT"))
			{
				std::ofstream os(f, std::ios::app);
				os << "options165 " << on << " uid " << _uniqueID << " x " << getPositionX() << " y " << getPositionY() << " touch " << _touchTriggered
				   << " spawn " << _spawnTriggered << std::endl;
			}
		});
		opt(199, [&](bool on) {
			if (bgl->_player2)
			{
				if (on) bgl->_player2->disablePlayerControls();
				else bgl->_player2->enablePlayerControls();
			}
		});
		if (pl) opt(160, [&](bool on) { pl->_unlinkDualGravity = on; });   // +0x744 -> layer +0x860
		if (pl) opt(161, [&](bool on) { pl->setGroundHidden(on); });
		// 2.2081 processOptionsTrigger (0x223d50, customObjectSetup 0x49f450 maps 195 -> +0x75c, 532 -> +0x760): 195 -> toggleMGVisibility(key != 1),
		// 532 -> toggleHideAttempts(key == 1). The flag lives on the MG layer (GJMGLayer +0x1c1), so a new MG from 3029-style swaps starts visible.
		if (pl) opt(195, [&](bool on) {
			if (pl->_mg) pl->_mg->setVisible(!on);
		});
		if (pl) opt(532, [&](bool on) { pl->toggleHideAttempts(on); });
		// 573 / 574 (2.2091 GameOptionsTrigger::customObjectSetup 0x88fab4: 573 -> +0x754, 574 float clamped +-1e9 -> +0x758):
		// the respawn time, 1 -> clamp(574, 1, 10), -1 -> 0 (processOptionsTrigger 0x9a83d8)
		opt(573, [&](bool on) { bgl->_respawnTime = on ? std::clamp(std::clamp(pF(574), -1e9f, 1e9f), 1.f, 10.f) : 0.f; });
		// 593 (+1688, IDA processOptionsTrigger): both players' +2072 (updateMove's boost-slide brake, = kA45 ^ 1 at reset)
		opt(593, [&](bool on) {
			if (bgl->_player1) bgl->_player1->_decreaseBoostSlide = on;
			if (bgl->_player2) bgl->_player2->_decreaseBoostSlide = on;
		});
		// 159 (+0x740, processOptionsTrigger 2.2081 :147283): 1 additive / 2 plain streaks - m_playerStreakBlend, both
		// players' updateStreakBlend when it changes
		opt(159, [&](bool on) {
			if (on == bgl->_playerStreakBlend) return;
			bgl->_playerStreakBlend = on;
			if (bgl->_player1) bgl->_player1->updateStreakBlend(on);
			if (bgl->_player2) bgl->_player2->updateStreakBlend(on);
		});
		// NOT modelled yet (each needs a GD field OpenDash does not have): 575 -> layer +1038 (2.2091 +0x4be), 576 -> layer
		// +1044 (+0x4c4)
		return true;
	}
	case 3600:   // End trigger: spawns 51 and ends the level at group 71's main object (or the trigger)
		// EndTriggerGameObject::triggerObject (2.2091 0x65dc20) calls vtable +0x468 = activatePlatformerEndTrigger (0x50abd0) in EVERY level,
		// classic too (never the end-portal's playEndAnimationToPos). Nothing once player 1 is dead or the end started (+0x3670).
		if (pl)
		{
			if (!pl->canActivatePlatformerEnd()) return true;
			spawn(_targetGroupId);
			pl->activatePlatformerEndTrigger(this, remap ? remap->gdKeys : std::vector<int>{});
		}
		return true;
	case 1932:   // Player Control: activatePlayerControlTrigger (:421196) - neither player flag = both
	{
		const bool p1 = pB(138), p2 = pB(200);
		for (int k = 0; k < 2; k++)
		{
			PlayerObject* p = k == 0 ? bgl->_player1 : bgl->_player2;
			if (!p || (k == 0 && !p1 && p2) || (k == 1 && p1 && !p2)) continue;
			if (pB(540)) { p->_jumpBuffered = false; p->m_bIsHolding = false; }   // releaseButton(1), no input event
		}
		return true;
	}
	// ---------------------------------------------------------------- camera (CameraTriggerGameObject::triggerObject :315585)
	case 1913:   // Zoom (customObjectSetup :299032-299078): key 371, else the legacy key 109 (<-3 -> 1.6667, else
	{            // 300 / (min(v, 8) * 30 + 300))
		if (!pl) return true;
		float zoom = pF(371);
		if (zoom <= 0.f)
		{
			const int legacy = pI(109);
			zoom = legacy < -3 ? 1.6667f : 300.f / ((float)std::min(legacy, 8) * 30.f + 300.f);
		}
		pl->gdUpdateZoom(zoom, _duration, _easing, _easeRate);
		return true;
	}
	case 1914:   // Static camera: exit (key 110) or move to group 71's main object; key 101 0 both / 1 x / 2 y
	{
		if (!pl) return true;
		const int mode = pI(101);
		if (pB(110))
			pl->gdExitStaticCamera(mode != 2, mode != 1, _duration, _easing, _easeRate, pB(453), pF(454), pB(465));
		else
			pl->gdUpdateStaticCameraPosToGroup(_centerGroupID, mode != 2, mode != 1, pB(212), pF(213), _duration, _easing,
												_easeRate, pB(453), pF(454));
		return true;
	}
	case 1916:   // Camera offset: the move offset (keys 28/29), key 101 2 skips X / 1 skips Y
		if (!pl) return true;
		if (pI(101) != 2) pl->gdUpdateCameraOffsetX(_offset.x, _duration, _easing, _easeRate);
		if (pI(101) != 1) pl->gdUpdateCameraOffsetY(_offset.y, _duration, _easing, _easeRate);
		return true;
	case 2015:   // Camera rotate: updateScreenRotation(degrees 68, add 70, snap 394, duration, easing, rate)
		if (pl) pl->gdUpdateScreenRotation(_rotateDegrees, _lockObjectRotation, pB(394), _duration, _easing, _easeRate);
		return true;
	case 2062:   // Camera edge: updateCameraEdge(direction 164, group 51)
		if (pl) pl->gdUpdateCameraEdge(pI(164), _targetGroupId);
		return true;
	case 2925:   // Camera mode: updateCameraMode(obj, 1)
		if (pl) pl->updateCameraMode(this);
		return true;
	// ------------------------------------------------- player / BG effect toggles (EffectGameObject::triggerObject)
	case 1612:   // Hide Player (:315224 -> GJBaseGameLayer::togglePlayerVisibility(layer, 0))
		if (pl) pl->gdTogglePlayerVisibility(false);
		return true;
	case 1613:   // Show Player (:315281 -> GJBaseGameLayer::togglePlayerVisibility(layer, 1))
		if (pl) pl->gdTogglePlayerVisibility(true);
		return true;
	case 1818:   // BG Effect On (:315241 -> PlayLayer::toggleBGEffectVisibility(pl, 1))
		if (pl) pl->gdToggleBGEffectVisibility(true);
		return true;
	case 1819:   // BG Effect Off (:315424 -> PlayLayer::toggleBGEffectVisibility(pl, 0))
		if (pl) pl->gdToggleBGEffectVisibility(false);
		return true;
	case 1935:   // Time Warp: updateTimeWarp (:415280); physics per substep (PlayLayer), frame time via the scheduler scale
		bgl->_timeWarp = std::clamp(pF(120), 0.1f, 2.0f);
		if (pl) pl->applyTimeWarp(bgl->_timeWarp);   // updateTimeWarp -> applyTimeWarp: the scheduler slows NOW
		return true;
	default:
		return false;
	}
}
