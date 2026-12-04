// Practice mode checkpoints (included at the end of PlayLayer.cpp). GD: createCheckpoint (0x3b4fc0) / loadFromCheckpoint (0x3b7640).
// Stored: players / layer (LevelCheckpointGen.inc), objects that differ from their level-start state, groups, channels, actions.
#include "ColorAction.h"
#include "GroupCommandObject.h"
#include "GJRobotSprite.h"

namespace
{
template <class T>
	requires(!std::is_array_v<T>)
inline void ckCopy(T& d, const T& s)
{
	d = s;
}
template <class T, size_t N>
inline void ckCopy(T (&d)[N], const T (&s)[N])
{
	for (size_t i = 0; i < N; i++) ckCopy(d[i], s[i]);
}

// ActionInterval's run state is protected: copied through a derived type
struct CkActionTiming : ax::ActionInterval
{
	static void copy(ax::ActionInterval* d, const ax::ActionInterval* s)
	{
		auto* dd = static_cast<CkActionTiming*>(d);
		auto* ss = static_cast<const CkActionTiming*>(s);
		dd->_elapsed = ss->_elapsed;
		dd->_firstTick = ss->_firstTick;
		dd->_done = ss->_done;
	}
};

// _ftime64 seconds (PlayerObject::tryPlaceCheckpoint: (time & 0xfffff) * 1000 + ms, / 1000)
double ckWallSeconds()
{
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	return (double)((ms / 1000) & 0xfffff) + (double)(ms % 1000) / 1000.0;
}
}   // namespace

struct CheckpointAccess
{
#include "LevelCheckpointGen.inc"

	// ---- the players (PlayerCheckpoint): the generated fields + the node's own state
	struct PlayerSnap
	{
		PlayerFields f{};
		ax::Vec2 pos;
		float rotation = 0.f, scaleX = 1.f, scaleY = 1.f;
		bool visible = true;
		uint8_t opacity = 255;
	};
	static void savePlayer(PlayerSnap& s, PlayerObject* p)
	{
		save(s.f, *p);
		s.pos = p->getPosition();
		s.rotation = p->getRotation();
		s.scaleX = p->getScaleX();
		s.scaleY = p->getScaleY();
		s.visible = p->isVisible();
		s.opacity = p->getOpacity();
	}

	// PlayerObject::loadFromCheckpoint (2.2081 :415313-415318) at a platformer Checkpoint object (+0x1b0)
	static void platformerRespawn(PlayerObject* p)
	{
		p->releaseAllButtons();
		p->m_dYVel = 0.0;
		p->_platformerXVelocity = 0.0;
		p->m_bOnGround = false;
	}

	// PlayerObject::loadFromCheckpoint (0x3a21b0): the mode / size / gravity visuals first (their setters may change
	// physics fields: the copy puts every field back), then the fields
	static void loadPlayer(const PlayerSnap& s, PlayerObject* p, bool platformer)
	{
		// live input (m_holdingButtons): GD keeps the buttons as they are
		const bool holding = p->m_bIsHolding, jumpBtn = p->_holdingJumpButton, heldL = p->_heldLeft, heldR = p->_heldRight;
		if (p->_currentGamemode != s.f._currentGamemode) p->setGamemode(s.f._currentGamemode);
		p->toggleMini(s.f._mini, true);
		p->flipGravity(s.f.m_bGravityFlipped, true);
		load(s.f, *p);
		p->setPosition(s.pos);
		p->setRotation(s.rotation);
		p->stopActionByTag(PlayerObject::kMiniScaleTag);
		p->setScaleX(s.scaleX);
		p->setScaleY(s.scaleY);
		p->setVisible(s.visible);
		p->setOpacity(s.opacity);
		p->m_bIsHolding = holding;
		p->_holdingJumpButton = jumpBtn;
		p->_heldLeft = heldL;
		p->_heldRight = heldR;
		// :415310: the y velocity comes back rounded to 3 decimals of its fraction; a held button is a buffered jump; a dash
		// only goes on again while the button is held
		const double v = p->m_dYVel, iv = (double)(int)v;
		if (v != iv) p->m_dYVel = std::round((v - iv) * 1000.0) / 1000.0 + iv;
		const bool held = !platformer && (holding || jumpBtn) && !p->_controlsLocked;
		p->_jumpBuffered = held;
		if (p->m_bIsDashing && !held)
		{
			p->m_bIsDashing = false;
			p->_dashRing = nullptr;
		}
		p->updatePlayerArt();
		// :415255 resetStreak at the checkpoint; a wave re-arms its trail there, as a wave respawn does
		p->resetStreak();
		if (p->_currentGamemode == PlayerGamemodeWave && p->_waveTrail)
		{
			p->activateWaveStreak();
			p->placeStreakPoint();
		}
	}

	// ---- one level object: what a run changes and resetLevel puts back (pose, activations, breaks, trigger states); the
	// per-frame visuals start over as after a reset, as in GD. Plain data, memcmp'd against the level-start record: zeroed first.
	struct ObjSnap
	{
		ax::Vec2 startPosOffset, prevPosOffset, firstPosition, trScale, rotAcc, areaOff, areaScaleD;
		float trRot, areaRotOff, areaFade, areaFadeV, rotX, rotY, animTimeOffset;
		double spawnCarry;
		int prevPosTick, section, multiTouch0, multiTouch1, extSecX, extSecY, ringPowerStamp;
		uint16_t eagerMask;
		uint8_t unkbool, act1, act2, ringPowered, shineDone, destroyed, coinCollected, animHidden, animTriggered,
			trigActivated, visible, lazy, lazyBanned, ckActivated;
	};
	static void saveObj(ObjSnap& s, GameObject* o, EffectGameObject* e, const ObjSnap* base)
	{
		std::memset(&s, 0, sizeof(s));
		s.lazy = o->_lazy;
		s.lazyBanned = o->_lazyBanned;
		if (base && o->_lazy && !o->_lazyBanned && !o->_lazyRigid)
		{
			// (a lazy member's pose is its combination's: the record's is not read until the walk materializes it)
			s.startPosOffset = base->startPosOffset;
			s.prevPosOffset = base->prevPosOffset;
			s.prevPosTick = base->prevPosTick;
			s.firstPosition = base->firstPosition;
			s.unkbool = base->unkbool;
		}
		else
		{
			s.startPosOffset = o->_startPosOffset;
			s.prevPosOffset = o->_prevPosOffset;
			s.prevPosTick = o->_prevPosTick;
			s.firstPosition = o->_firstPosition;
			s.unkbool = o->_unkbool;
		}
		s.trScale = o->_trScale;
		s.rotAcc = o->_rotAcc;
		s.areaOff = o->_areaOff;
		s.areaScaleD = o->_areaScaleD;
		s.trRot = o->_trRot;
		s.areaRotOff = o->_areaRotOff;
		s.areaFade = o->_areaFade;
		s.areaFadeV = o->_areaFadeV;
		s.rotX = o->getRotationSkewX() - o->_enterRotOff - o->_spinAcc;
		s.rotY = o->getRotationSkewY() - o->_enterRotOff - o->_spinAcc;
		s.animTimeOffset = o->_animTimeOffset;
		s.spawnCarry = e ? e->_spawnCarry : 0.0;
		s.section = o->_section;
		s.multiTouch0 = o->_multiTouchTick[0];
		s.multiTouch1 = o->_multiTouchTick[1];
		s.extSecX = o->_extSecX;
		s.extSecY = o->_extSecY;
		s.ringPowerStamp = o->_ringPowerStamp;
		s.eagerMask = o->_eagerMask;
		s.act1 = o->_hasBeenActivatedP1;
		s.act2 = o->_hasBeenActivatedP2;
		s.ringPowered = o->_ringPoweredOn;
		s.shineDone = o->_shineDone;
		s.destroyed = o->_destroyed;
		s.coinCollected = o->coldc()._coinCollected;
		s.animHidden = o->_animHidden;
		s.animTriggered = o->_animTriggered;
		s.trigActivated = e ? e->_wasTriggerActivated : 0;
		s.visible = o->isVisible();
		s.ckActivated = o->coldc()._ckActivated;
	}
	static void loadObj(const ObjSnap& s, GameObject* o, EffectGameObject* e)
	{
		o->_startPosOffset = s.startPosOffset;
		o->_prevPosOffset = s.prevPosOffset;
		o->_firstPosition = s.firstPosition;
		o->_trScale = s.trScale;
		o->_rotAcc = s.rotAcc;
		o->_areaOff = s.areaOff;
		o->_areaScaleD = s.areaScaleD;
		o->_trRot = s.trRot;
		o->_areaRotOff = s.areaRotOff;
		o->_areaFade = s.areaFade;
		o->_areaFadeV = s.areaFadeV;
		// (the reset left the spin / enter turn at 0: the node takes the logical rotation)
		o->_spinAcc = 0.f;
		o->_enterRotOff = 0.f;
		if (o->getRotationSkewX() != s.rotX || o->getRotationSkewY() != s.rotY)
		{
			if (s.rotX == s.rotY) o->setRotation(s.rotX);
			else
			{
				o->setRotationSkewX(s.rotX);
				o->setRotationSkewY(s.rotY);
			}
		}
		o->_animTimeOffset = s.animTimeOffset;
		if (e) e->_spawnCarry = s.spawnCarry;
		o->_prevPosTick = s.prevPosTick;
		o->_section = s.section;
		o->_multiTouchTick[0] = s.multiTouch0;
		o->_multiTouchTick[1] = s.multiTouch1;
		o->_extSecX = s.extSecX;
		o->_extSecY = s.extSecY;
		o->_ringPowerStamp = s.ringPowerStamp;
		o->_eagerMask = s.eagerMask;
		o->_unkbool = s.unkbool;
		o->_hasBeenActivatedP1 = s.act1;
		o->_hasBeenActivatedP2 = s.act2;
		o->_ringPoweredOn = s.ringPowered;
		o->_shineDone = s.shineDone;
		o->_destroyed = s.destroyed;
		if ((bool)s.coinCollected != o->coldc()._coinCollected)
		{
			o->cold()._coinCollected = s.coinCollected;
			if (o->_glowSprite) o->_glowSprite->setVisible(!s.coinCollected && !o->_hasNoGlow && !o->_isHide);
			if (o->_particle && s.coinCollected) o->_particle->stopSystem();
		}
		if (o->isVisible() != (bool)s.visible) o->setVisible(s.visible);
		o->_animHidden = s.animHidden;
		o->_animTriggered = s.animTriggered;
		if (e) e->_wasTriggerActivated = s.trigActivated;
		if (o->getID() == 2063 && o->coldc()._ckActivated != (bool)s.ckActivated) o->setCheckpointActivated(s.ckActivated);
		o->_lazy = s.lazy;
		o->_lazyBanned = s.lazyBanned;
		o->_lazyLive = false;
		if (o->_cold) o->_cold->_labelValue = INT_MIN;   // (a counter label re-reads its item: updateTextLabels)
		o->markXformDirty();
		BaseGameLayer::wakeObject(o);
	}

	// ---- the groups (GroupProperties' run state) and the lazy group combinations
	struct GroupSnap
	{
		float alpha = 1.f;
		ax::Color32 color;
		GroupProperties::GroupState state = GroupProperties::NOT_CHANGING;
		float pulseProgress = 0.f;
		bool pulseUseHsv = false;
		GDHSV pulseHsv;
		std::vector<GameObject*> eager;
		size_t eagerStale = 0;
	};
	struct ComboSnap
	{
		ax::Vec2 off, prevOff, firstOff;
		int prevTick = -1;
		bool hasFirst = false;
		size_t lazyCount = 0;
		std::vector<uint8_t> lazy, sized;
		bool logged = false, turned = false;
		ax::Vec2 logBase;
		uint32_t logEnd = 0;
		double ma = 1.0, mb = 0.0, mc = 0.0, md = 1.0, tx = 0.0, ty = 0.0;
	};
	// a colour / opacity action of the layer (runEffectAction), copied at its point of the run
	struct ActionSnap
	{
		ax::RefPtr<ax::Action> action;   // a stopped copy (never run)
		bool channelHandle = false;      // the channel's exclusive colour action (SpriteColor::_colorAction)
	};
};

struct LevelCheckpoint
{
	int commandIndex = 0;                 // CheckpointObject +0x1258 m_commandIndex
	ax::RefPtr<ax::Sprite> physical;      // +0xe58 m_physicalCheckpointObject: checkpoint_01_001 (+ its glow)
	ax::RefPtr<ax::Sprite> glow;
	bool dual = false;
	// a platformer Checkpoint object's checkpoint: +0xe80 m_uniqueID / +0xe84 m_respawnID (key 448) and player 1's
	// +0x1b0 m_platformerCheckpoint
	int uniqueID = 0, respawnID = 0;
	bool platformerCheckpoint = false;
	CheckpointAccess::PlayerSnap p1, p2;
	CheckpointAccess::BaseLayerFields bgl{};
	CheckpointAccess::PlayLayerFields pl{};
	std::vector<std::pair<uint32_t, CheckpointAccess::ObjSnap>> objects;   // (index in _pObjects, state) for the changed ones
	std::vector<std::pair<int, CheckpointAccess::GroupSnap>> groups;
	std::vector<std::pair<int, SpriteColor>> colors;
	std::vector<GroupCommandObject*> commands;   // retained copies (never run)
	float xAccel = 0.f, yAccel = 0.f, camXAccel = 0.f, camYAccel = 0.f;
	std::vector<CheckpointAccess::ActionSnap> actions;
	std::vector<CheckpointAccess::ComboSnap> combos;
	std::vector<GameObject*> lazyRejoin;
	std::vector<std::pair<GameObject*, GDBeastSprite::AnimState>> beasts;
	std::vector<double> songTimes;        // (audio state: the level song's position, practice music sync)
	float songTime = -1.f;
	~LevelCheckpoint()
	{
		for (GroupCommandObject* g : commands) g->release();
	}
};

// per level: every object's level-start record (the stored objects are the ones that differ from it)
struct PlayLayer::CkptTest
{
	std::vector<CheckpointAccess::ObjSnap> base;
	std::vector<EffectGameObject*> effect;   // _pObjects[i] as an EffectGameObject (or null)
	// the objects a run can change at all (grouped, triggers, lazy members, anything not a plain block / hazard / deco /
	// slope); the rest always equal their record
	std::vector<uint32_t> changeable;
	std::vector<GameObject*> beasts;   // the animated objects (GD SavedSpecialObjectState)
	bool baseValid = false;
};

void PlayLayer::freeCheckpoints()
{
	removePendingCheckpoint();
	for (LevelCheckpoint* c : _checkpoints) destroyCheckpoint(c);
	_checkpoints.clear();
	for (auto& [uid, sc] : _startPosCheckpoints) destroyCheckpoint(sc.first);   // (StartPos.inl's per-start-pos cache)
	_startPosCheckpoints.clear();
	if (_ckptTest)
	{
		delete _ckptTest;
		_ckptTest = nullptr;
	}
}

void PlayLayer::destroyCheckpoint(LevelCheckpoint* c)
{
	if (!c) return;
	if (c->glow && c->glow->getParent()) c->glow->removeFromParent();
	if (c->physical && c->physical->getParent()) c->physical->removeFromParent();
	delete c;
}

// the level-start record of every object (resetLevel, before the reset-time triggers)
void PlayLayer::captureCheckpointBase()
{
	if (!_ckptTest) _ckptTest = new CkptTest();
	CkptTest& d = *_ckptTest;
	d.effect.resize(_pObjects.size());
	d.base.resize(_pObjects.size());
	d.changeable.clear();
	d.beasts.clear();
	for (size_t i = 0; i < _pObjects.size(); i++)
	{
		GameObject* o = _pObjects[i];
		d.effect[i] = o ? dynamic_cast<EffectGameObject*>(o) : nullptr;
		if (o) CheckpointAccess::saveObj(d.base[i], o, d.effect[i], nullptr);
		else std::memset(&d.base[i], 0, sizeof(d.base[i]));
		if (!o) continue;
		const auto t = o->getGameObjectType();
		const bool plain = t == kGameObjectTypeSolid || t == kGameObjectTypeHazard || t == kGameObjectTypeDecoration || t == kGameObjectTypeSlope;
		if (!o->_groups.empty() || d.effect[i] || !plain || o->_lazyCombo) d.changeable.push_back((uint32_t)i);
		if (o->_beast) d.beasts.push_back(o);
	}
	d.baseValid = true;
}

LevelCheckpoint* PlayLayer::createCheckpoint()
{
	if (!_ckptTest) _ckptTest = new CkptTest();
	CkptTest& d = *_ckptTest;
	if (d.effect.size() != _pObjects.size())
	{
		d.effect.resize(_pObjects.size());
		for (size_t i = 0; i < _pObjects.size(); i++) d.effect[i] = _pObjects[i] ? dynamic_cast<EffectGameObject*>(_pObjects[i]) : nullptr;
	}
	auto* c = new LevelCheckpoint();
	// (a rigid member's pose is not its combination's to copy: written out, then saved like any object)
	if (_lazyOn)
		for (auto& cp : _lazyCombos)
			if (cp->rigid)
				for (GameObject* m : cp->members)
					if (m->_lazy) materializeLazy(m, false);
	c->commandIndex = _commandIndex;   // +0x1258 = GJGameState +0x238
	CheckpointAccess::savePlayer(c->p1, _player1);
	c->dual = _isDualMode;
	if (_player2) CheckpointAccess::savePlayer(c->p2, _player2);
	CheckpointAccess::save(c->bgl, *this);
	CheckpointAccess::save(c->pl, *this);
	// the objects that differ from their level-start record
	if (d.baseValid && d.base.size() == _pObjects.size())
	{
		// (independent reads of every object: split over the pool, the chunks' finds appended in order)
		const size_t n = d.changeable.size(), grain = 4096;
		std::vector<std::vector<std::pair<uint32_t, CheckpointAccess::ObjSnap>>> parts((n + grain - 1) / grain);
		OdPool::get().run(n, grain, [&](size_t b, size_t e) {
			auto& out = parts[b / grain];
			CheckpointAccess::ObjSnap s;
			for (size_t k = b; k < e; k++)
			{
				const uint32_t i = d.changeable[k];
				CheckpointAccess::saveObj(s, _pObjects[i], d.effect[i], &d.base[i]);
				if (std::memcmp(&s, &d.base[i], sizeof(s)) != 0) out.push_back({i, s});
			}
		});
		size_t total = 0;
		for (const auto& p : parts) total += p.size();
		c->objects.reserve(total);
		for (const auto& p : parts) c->objects.insert(c->objects.end(), p.begin(), p.end());
	}
	else
	{
		c->objects.reserve(_pObjects.size());
		for (size_t i = 0; i < _pObjects.size(); i++)
			if (_pObjects[i])
			{
				c->objects.push_back({(uint32_t)i, {}});
				CheckpointAccess::saveObj(c->objects.back().second, _pObjects[i], d.effect[i], nullptr);
			}
	}
	for (auto& [id, g] : _groups)
	{
		CheckpointAccess::GroupSnap s;
		s.alpha = g._alpha;
		s.color = g._color;
		s.state = g.groupState;
		s.pulseProgress = g._pulseProgress;
		s.pulseUseHsv = g._pulseUseHsv;
		s.pulseHsv = g._pulseHsv;
		if (_lazyOn)
		{
			s.eager = g._eagerObjects;
			s.eagerStale = g._eagerStale;
		}
		c->groups.push_back({id, std::move(s)});
	}
	for (auto& [id, ch] : _colorChannels) c->colors.push_back({id, ch});
	for (GroupCommandObject* g : _effectManager->_groupActions) c->commands.push_back(g->cloneWithState());
	c->xAccel = _effectManager->_xAccel;
	c->yAccel = _effectManager->_yAccel;
	c->camXAccel = _effectManager->_camXAccel;
	c->camYAccel = _effectManager->_camYAccel;
	for (const auto& a : _effectActions)
	{
		if (a->getReferenceCount() == 1 || a->isDone() || a->getTarget() != this) continue;
		CheckpointAccess::ActionSnap s;
		if (auto* ca = dynamic_cast<ColorAction*>(a.get()))
		{
			s.action = ax::RefPtr<ax::Action>(ca->cloneWithState(this));
			s.channelHandle = ca->channel() && ca->channel()->_colorAction == ca;
		}
		else if (auto* ai = dynamic_cast<ax::ActionInterval*>(a.get()))
		{
			ax::ActionInterval* n = ai->clone();
			n->startWithTarget(this);
			CkActionTiming::copy(n, ai);
			n->setTag(ai->getTag());
			s.action = ax::RefPtr<ax::Action>(n);
		}
		if (s.action) c->actions.push_back(std::move(s));
	}
	if (_lazyOn)
	{
		c->combos.reserve(_lazyCombos.size());
		for (auto& cp : _lazyCombos)
		{
			CheckpointAccess::ComboSnap s;
			if (cp->rigid)
			{
				s.logged = cp->logged;
				s.turned = cp->turned;
				s.logBase = cp->logBase;
				s.logEnd = cp->logEnd();
				s.ma = cp->ma; s.mb = cp->mb; s.mc = cp->mc; s.md = cp->md; s.tx = cp->tx; s.ty = cp->ty;
			}
			s.off = cp->off;
			s.prevOff = cp->prevOff;
			s.firstOff = cp->firstOff;
			s.prevTick = cp->prevTick;
			s.hasFirst = cp->hasFirst;
			s.lazyCount = cp->lazyCount;
			s.lazy.resize(cp->info.size());
			s.sized.resize(cp->info.size());
			for (size_t k = 0; k < cp->info.size(); k++)
			{
				s.lazy[k] = cp->info[k].lazy;
				s.sized[k] = cp->info[k].sized;
			}
			c->combos.push_back(std::move(s));
		}
		c->lazyRejoin = _lazyRejoin;
	}
	for (GameObject* o : d.beasts) c->beasts.push_back({o, static_cast<GDBeastSprite*>(o->_beast)->animState()});
	if (_songAudioID != -1) c->songTime = AudioEngine::getCurrentTime(_songAudioID);
	// the checkpoint object: checkpoint_01_001 at player 1 (mid-flip: its unflipped position +0xa90)
	auto* spr = Sprite::createWithSpriteFrameName("checkpoint_01_001.png");
	if (spr)
	{
		c->physical = ax::RefPtr<ax::Sprite>(spr);
		spr->setPosition(_player1->getPosition());
		if (auto* gl = Sprite::createWithSpriteFrameName("checkpoint_01_glow_001.png"))
		{
			c->glow = ax::RefPtr<ax::Sprite>(gl);
			gl->setPosition(spr->getPosition());
			gl->setBlendFunc(ax::BlendFunc::ADDITIVE);
		}
	}
	return c;
}

// PlayLayer::storeCheckpoint (0x3b74a0): appended and added to the level (addToSection); more than 50 drop the oldest
void PlayLayer::storeCheckpoint(LevelCheckpoint* c)
{
	if (!c) return;
	_checkpoints.push_back(c);
	if (c->physical && _objectLayer && !c->physical->getParent())
	{
		// (GameSheet02's B1 batch: the object's default z layer)
		_objectLayer->addChild(c->physical.get(), packGdZ(gdBatchZ(3, false, 1), 0, 0));
		if (c->glow) _objectLayer->addChild(c->glow.get(), packGdZ(gdBatchZ(3, true, 5), 0, 0));
	}
	if (_checkpoints.size() > 50) removeCheckpoint(true);
}

// PlayLayer::markCheckpoint (0x3b7570): never while player 1 is dead; in a platformer level only the newest one shows
LevelCheckpoint* PlayLayer::markCheckpoint()
{
	if (_player1->isDead()) return nullptr;
	LevelCheckpoint* c = createCheckpoint();
	storeCheckpoint(c);
	if (isPlatformer() && _isPracticeMode && _checkpoints.size() > 1)
	{
		LevelCheckpoint* prev = _checkpoints[_checkpoints.size() - 2];
		if (prev->physical) prev->physical->setVisible(false);
		if (prev->glow) prev->glow->setVisible(false);
	}
	_tryPlaceCheckpoint = false;
	return c;
}

// PlayLayer::removeCheckpoint (0x3b7f00): the newest or the oldest; in a platformer level the one before shows again
// and its spacing clock restarts
void PlayLayer::removeCheckpoint(bool first)
{
	if (_checkpoints.empty()) return;
	LevelCheckpoint* c = first ? _checkpoints.front() : _checkpoints.back();
	if (first) _checkpoints.erase(_checkpoints.begin());
	else _checkpoints.pop_back();
	destroyCheckpoint(c);
	if (!first && isPlatformer() && _isPracticeMode && !_checkpoints.empty())
	{
		LevelCheckpoint* last = _checkpoints.back();
		if (last->physical) last->physical->setVisible(true);
		if (last->glow) last->glow->setVisible(true);
		last->commandIndex = _commandIndex;
	}
}

void PlayLayer::removeAllCheckpoints()
{
	while (!_checkpoints.empty()) removeCheckpoint(false);
}

void PlayLayer::removePendingCheckpoint()
{
	if (!_pendingCheckpoint) return;
	destroyCheckpoint(_pendingCheckpoint);
	_pendingCheckpoint = nullptr;
}

// PlayLayer::loadFromCheckpoint (0x3b7640), after resetLevel's reset of the level: the checkpoint's state back on top
void PlayLayer::loadFromCheckpoint(LevelCheckpoint* c)
{
	if (!c) return;
	_areaListsOk = false;   // (the area lists come back from the checkpoint: their next reset stays serial)
	CkptTest& d = *_ckptTest;

	// --- the effect manager / layer actions (GJEffectManager::loadFromState) before the channels take their handles
	_effectManager->reset();
	for (GroupCommandObject* g : c->commands) _effectManager->_groupActions.push_back(g->cloneWithState());
	_effectManager->_xAccel = c->xAccel;
	_effectManager->_yAccel = c->yAccel;
	_effectManager->_camXAccel = c->camXAccel;
	_effectManager->_camYAccel = c->camYAccel;
	_effectActions.clear();

	// --- colour channels (addresses kept: objects cache pointers into the map) and groups
	{
		std::unordered_set<int> seen;
		for (const auto& [id, ch] : c->colors)
		{
			SpriteColor& dst = _colorChannels[id];
			const uint32_t ver = dst._odVer;
			const bool ob = dst._odBlending;   // (a blending the load flips moves objects between batches: reparentBlendFlips)
			dst = ch;
			dst._colorAction = nullptr;
			dst._odVer = ver + 1;
			dst._odBlending = ob;
			seen.insert(id);
		}
		for (auto& [id, ch] : _colorChannels)
			if (!seen.contains(id))
			{
				const uint32_t ver = ch._odVer;
				const bool ob = ch._odBlending;
				ch = SpriteColor();
				ch._odVer = ver + 1;
				ch._odBlending = ob;
			}
		_globalChanVer++;
	}
	for (const auto& s : c->actions)
	{
		ax::Action* n = nullptr;
		if (auto* ca = dynamic_cast<ColorAction*>(s.action.get()))
		{
			ColorAction* cl = ca->cloneWithState(this);
			if (s.channelHandle && cl->channel()) cl->channel()->_colorAction = cl;
			n = cl;
		}
		else if (auto* ai = dynamic_cast<ax::ActionInterval*>(s.action.get()))
		{
			ax::ActionInterval* cl = ai->clone();
			cl->setTag(ai->getTag());
			n = cl;
		}
		if (!n) continue;
		addEffectAction(n);   // (it starts the copy: the run state is put back after that)
		if (auto* ni = dynamic_cast<ax::ActionInterval*>(n))
			if (auto* si = dynamic_cast<ax::ActionInterval*>(s.action.get())) CkActionTiming::copy(ni, si);
		_effectActions.push_back(ax::RefPtr<ax::Action>(n));
	}
	for (const auto& [id, s] : c->groups)
	{
		GroupProperties& g = _groups[id];
		g.setAlpha(s.alpha);
		g._color = s.color;
		g.groupState = s.state;
		g._pulseProgress = s.pulseProgress;
		g._pulseUseHsv = s.pulseUseHsv;
		g._pulseHsv = s.pulseHsv;
		g._odVer++;
	}

	// --- the players: the visuals first (their setters may change physics fields), then the fields
	if (c->dual && !_isDualMode)
	{
		_cameraInstant = true;
		toggleDualMode(true, nullptr, _player1, true);   // loadFromCheckpoint: toggleDualMode(0, 1, 0, 1)
		_cameraInstant = false;
	}
	const bool platformer = isPlatformer();
	CheckpointAccess::loadPlayer(c->p1, _player1, platformer);
	if (c->platformerCheckpoint)
	{
		// at a platformer Checkpoint object: buttons let go, the player still and airborne
		CheckpointAccess::platformerRespawn(_player1);
	}
	if (_player2 && (c->dual || _levelSettings.twoPlayer)) CheckpointAccess::loadPlayer(c->p2, _player2, platformer);

	// --- the layer's members (GJGameState and the rest)
	CheckpointAccess::load(c->bgl, *this);
	CheckpointAccess::load(c->pl, *this);
	// PlayLayer::loadFromCheckpoint (:401880): the streak blend of the loaded state
	if (_player1) _player1->updateStreakBlend(_playerStreakBlend);
	if (_player2) _player2->updateStreakBlend(_playerStreakBlend);

	// --- the objects: every one back to its level-start record or the checkpoint's (and the lazy combinations)
	if (_lazyOn)
	{
		for (size_t k = 0; k < _lazyCombos.size() && k < c->combos.size(); k++)
		{
			auto& cp = *_lazyCombos[k];
			const auto& s = c->combos[k];
			cp.off = s.off;
			cp.prevOff = s.prevOff;
			cp.firstOff = s.firstOff;
			cp.prevTick = s.prevTick;
			cp.hasFirst = s.hasFirst;
			cp.lazyCount = s.lazyCount;
			if (cp.rigid)
			{
				// (every member took the log up to the checkpoint - createCheckpoint; what came after it never happened)
				cp.logged = s.logged;
				cp.turned = s.turned;
				cp.logBase = s.logBase;
				if (s.logEnd <= cp.logStart)
				{
					cp.log.clear();
					cp.logStart = s.logEnd;
				}
				else cp.log.resize(s.logEnd - cp.logStart);
				for (auto& mi : cp.info) mi.logAt = s.logEnd;
				cp.ma = s.ma; cp.mb = s.mb; cp.mc = s.mc; cp.md = s.md; cp.tx = s.tx; cp.ty = s.ty;
			}
			for (size_t m = 0; m < cp.info.size() && m < s.lazy.size(); m++)
			{
				cp.info[m].lazy = s.lazy[m];
				cp.info[m].sized = s.sized[m];
				cp.info[m].live = 0;
			}
		}
		_lazyLive.clear();
		_lazyRejoin = c->lazyRejoin;
		for (auto& cl : _lazyClusters)
		{
			cl.settled = false;
			cl.interior = cl.away = false;
			cl.sm.clear();
			cl.skipWalk = 0;
		}
		for (auto& cp : _lazyCombos)
		{
			for (auto& mi : cp->info) mi.skip = 0;
			for (GameObject* m : cp->members) m->_lazySkip = false;
		}
	}
	{
		std::vector<uint8_t> stored(_pObjects.size(), 0);
		for (const auto& [i, s] : c->objects)
			if (i < _pObjects.size() && _pObjects[i])
			{
				CheckpointAccess::loadObj(s, _pObjects[i], d.effect[i]);
				stored[i] = 1;
			}
		if (d.baseValid && d.base.size() == _pObjects.size())
			for (uint32_t i : d.changeable)
				if (!stored[i]) CheckpointAccess::loadObj(d.base[i], _pObjects[i], d.effect[i]);
	}
	// the toggles: every object of every group the checkpoint had off counts it once per membership (:401995)
	for (int gid : _disabledGroups)
	{
		auto it = _groups.find(gid);
		if (it == _groups.end()) continue;
		for (GameObject* o : it->second._objects)
		{
			o->_groupDisableCount -= 1;
			o->_toggledOn = o->_groupDisableCount >= 0;
		}
	}
	if (_lazyOn)
		for (const auto& [id, s] : c->groups)
		{
			GroupProperties& g = _groups[id];
			g._eagerObjects = s.eager;
			g._eagerStale = s.eagerStale;
			g._eagerVer++;
		}
	for (auto& [id, g] : _groups) g._objVer++;
	// sections: each object back in the one it was filed in, in uid order (the sections' own order)
	for (auto& sec : _sectionObjects) sec.clear();
	for (GameObject* o : _pObjects)
	{
		if (!o || o->_isUIObject || o->_lazy || o->_section < 0) continue;
		while ((int)_sectionObjects.size() <= o->_section) _sectionObjects.push_back({});
		_sectionObjects[o->_section].push_back(o);
	}
	for (auto& sec : _sectionObjects)
		std::stable_sort(sec.begin(), sec.end(), [](GameObject* a, GameObject* b) { return a->_uniqueID < b->_uniqueID; });
	_sectionHotDirty.assign(_sectionObjects.size(), 1);
	for (GameObject* o : _movedActive) if (o) o->_inMovedActive = false;   // (nothing is in the layer after the reset)
	_movedActive.clear();
	wakeAll();
	for (const auto& [o, st] : c->beasts) static_cast<GDBeastSprite*>(o->_beast)->setAnimState(st);

	// --- what the restored state shows: ground / art / glitter / gradients / shaders / labels
	setGroundHidden(!_groundShown);
	toggleGlitter(_glitterEnabled);
	updateGradientLayers();
	updateShaderLayer(0.f);
	// resetLevel (:404071, :404236): the camera snaps onto the restored state, then the checkpoint's camera velocity
	// (_cf[92..93]) and last camera (_cf[257..258]) go back
	const float v0 = _cf[92], v1 = _cf[93], l0 = _cf[257], l1 = _cf[258];
	const ax::Vec2 lockDelta = _camLockDelta, centrePrev = _camCentrePrev;
	const bool centreHave = _camCentreHave;
	stepCamera(0.f);
	_cf[92] = v0;
	_cf[93] = v1;
	_cf[257] = l0;
	_cf[258] = l1;
	_camLockDelta = lockDelta;
	_camCentrePrev = centrePrev;
	_camCentreHave = centreHave;
}

int PlayLayer::checkpointCommandIndex(const LevelCheckpoint* c) { return c ? c->commandIndex : 0; }

// PlayLayer::toggleMusicInPractice (0x3b2900): the level's song plays in practice with Practice Music Sync, or in an
// editor level with gv 0125
void PlayLayer::toggleMusicInPractice()
{
	bool sync = GameStatsManager::practiceMusicSyncUnlocked() && GameStatsManager::isItemEnabled(12, 17);
	if (!sync) sync = GameManager::getInstance()->getGameVariable("0125") && _level && _level->_levelType == 2;
	_practiceMusicSync = sync;
}

// togglePracticeMode (0x3b9e50): StayInsideMe.mp3 (or the downloaded practice song, GameManager +0x43c) looped
void PlayLayer::startPracticeMusic()
{
	stopPracticeMusic();
	if (_songAudioID != -1)
	{
		AudioEngine::stop(_songAudioID);
		_songAudioID = -1;
	}
	_musicRunning = false;
	_songResumePending = false;
	std::string path = "StayInsideMe.mp3";
	if (const int id = GameManager::getInstance()->_practiceSongID; id > 0)
	{
		if (MusicDownloadManager::getInstance()->isSongDownloaded(id)) path = MusicDownloadManager::getInstance()->existingSongPath(id);
		else GameManager::getInstance()->_practiceSongID = 0;
	}
	_practiceMusicID = GameToolbox::playMusic(path, true, kLevelMusicGain, 0.f);
	if (_practiceMusicID == AudioEngine::INVALID_AUDIO_ID) _practiceMusicID = -1;
}

void PlayLayer::stopPracticeMusic()
{
	if (_practiceMusicID != -1) AudioEngine::stop(_practiceMusicID);
	_practiceMusicID = -1;
}

// PlayLayer::togglePracticeMode (0x3b9e50): leaving practice drops the start position (outside editor levels); the
// live death markers follow the mode
void PlayLayer::togglePracticeMode(bool practice)
{
	if (_isPracticeMode == practice) return;
	_isPracticeMode = practice;
	toggleDebugDraw();
	if (m_pHudLayer) m_pHudLayer->toggleCheckpointsMenu(practice);
	if (!practice)
	{
		if (!isEditorLevel() && _activeStartPos) _activeStartPos = nullptr;   // setActiveStartPosObject(nullptr)
		resetLevelFromStart();
	}
	else if (!_practiceMusicSync)
		startPracticeMusic();
	dtLiveMarkersChanged();
}

// PlayLayer::processCheckpoints (0x3b4910), at the end of every update
void PlayLayer::processCheckpoints()
{
	if (_tryPlaceCheckpoint)
	{
		_tryPlaceCheckpoint = false;
		markCheckpoint();
	}
	// a platformer Checkpoint object touched this update (+0x3a68): with gv 0146 "Disable Checkpoints" none is placed
	GameObject* obj = _activatedCheckpoint;
	if (!obj) return;
	LevelCheckpoint* c = GameManager::getInstance()->getGameVariable("0146") ? nullptr : markCheckpoint();
	if (c)
	{
		// the respawn point: the object (vfunc +0x4a8), the player with key 138, or key 71's group's main object
		ax::Vec2 pos = obj->getPosition();
		if (obj->coldc()._ckPlayerPos) pos = _player1->getPosition();
		else if (obj->coldc()._ckTargetGroup > 0)
			if (GameObject* m = tryGetMainObject(obj->coldc()._ckTargetGroup)) pos = m->getPosition();
		if (c->physical)
		{
			c->physical->setPosition(pos);
			c->physical->setOpacity(0);   // (+0x306 / +0x3ef, setOpacity(0): the practice marker is not shown)
		}
		if (c->glow) c->glow->setVisible(false);
		c->p1.pos = pos;
		c->platformerCheckpoint = true;
		c->uniqueID = obj->_uniqueID;
		c->respawnID = obj->coldc()._ckRespawnGroup;
	}
	// key 51: the spawn group (with the object's id as the source, as a spawn trigger's)
	if (obj->coldc()._ckSpawnGroup > 0) spawnGroup(obj->coldc()._ckSpawnGroup, 0.f, 0.0, nullptr, false, obj);
	gameEvent(60);
	_activatedCheckpoint = nullptr;
}

// resetLevel (:404092) onto a platformer Checkpoint object's checkpoint: its respawn group (key 448), the object as source
void PlayLayer::spawnCheckpointRespawn(LevelCheckpoint* c)
{
	if (!c || c->respawnID <= 0) return;
	GameObject* src = nullptr;
	for (GameObject* o : _pObjects)
		if (o && o->_uniqueID == c->uniqueID) { src = o; break; }
	spawnGroup(c->respawnID, 0.f, 0.0, nullptr, false, src);
}

// PlayLayer::checkpointActivated (0x3b4fa0) + GJBaseGameLayer::checkpointActivated (0x246ac0): unless key 116 or LDM, a
// CCLightning (width 5, 0.5 s) from x in [x - 50, x + 100], y = camera y + (H + 50) / zoom, in the colour sprite's colour
void PlayLayer::checkpointActivated(GameObject* obj)
{
	if (isPlatformer()) _activatedCheckpoint = obj;
	if (obj->_noEffects) return;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const ax::Vec2 to = obj->getPosition();
	const float r = (float)GameToolbox::randomInt(0, 0x7fff) / 32767.f;
	const ax::Vec2 from{r * ((to.x + 100.f) - (to.x - 50.f)) + (to.x - 50.f), (winSize.height + 50.f) / cameraZoom() + m_obCamPos.y};
	ax::Color32 col = ax::Color32::white;
	for (size_t i = 0; i < obj->_childSprites.size(); i++)
		if (obj->_childFrameNames[i] == "checkpoint_d_01_001.png" && i + 1 < obj->_childSpritesChannel.size() && obj->_childSpritesChannel[i + 1] == 1)
		{
			col = obj->_childSprites[i]->getColor();
			break;
		}
	lightningFlash(from, to, col, 5.f, 0.5f, 0, false, 1.f);
}

// CheckpointGameObject::triggerActivated (0x4b9e30): the lit piece pops from (1.4, 1.1) to 1 (ScaleTo 0.5 in
// EaseElasticOut 0.3), off pieces hide, a checkpoint_01_shine_001 child fades out (Delay 0.1, FadeOut 0.5)
void PlayLayer::checkpointObjectTouched(GameObject* obj)
{
	if (!obj->coldc()._ckActivated)
	{
		obj->setCheckpointActivated(true);
		obj->cold()._ckPopStart = _animClock;
		for (size_t i = 0; i < obj->_flatChildren.size() && i < obj->coldc()._ckPart.size(); i++)
		{
			if (obj->coldc()._ckPart[i] != 3 || (i < obj->_flatChildKind.size() && obj->_flatChildKind[i] != 0)) continue;
			if (auto* shine = ax::Sprite::createWithSpriteFrameName("checkpoint_01_shine_001.png"))
			{
				shine->setStretchEnabled(false);
				shine->setPosition(obj->_flatChildren[i]->getContentSize() * 0.5f);
				obj->_flatChildren[i]->addChild(shine, 1);
				shine->runAction(ax::Sequence::create(ax::DelayTime::create(0.1f), ax::FadeOut::create(0.5f), ax::RemoveSelf::create(), nullptr));
			}
			break;
		}
	}
	obj->_hasBeenActivatedP1 = obj->_hasBeenActivatedP2 = true;
}

bool PlayLayer::ckptBaseValid() const { return _ckptTest && _ckptTest->baseValid; }

// updateDebugDraw (0x210800): loaded, active, non-decoration objects: hazards red, solids (0, 0.25, 1) or (0, 1, 1) passable, slopes as
// triangles, m_greenDebugDraw green; then the players' boxes yellow (gv 0171 / 0179 rules), half alpha after a death.
static bool gdGreenDebugDraw(int id)
{
	switch (id)
	{
	case 10: case 11: case 12: case 13: case 35: case 36: case 45: case 46: case 47: case 67: case 84: case 99: case 101:
	case 111: case 140: case 141: case 200: case 201: case 202: case 203: case 286: case 287: case 660: case 745: case 747:
	case 1022: case 1330: case 1331: case 1332: case 1333: case 1334: case 1594: case 1704: case 1751: case 1933: case 2063:
	case 2902: case 2926: case 3004: case 3005: case 3027:
		return true;
	default:
		return false;
	}
}

void PlayLayer::updateDebugDraw()
{
	if (!_debugDraw)
	{
		_debugDraw = ax::DrawNode::create();
		_objectLayer->addChild(_debugDraw, kDeathFxLocalZ + 1000);
		_debugDraw->setVisible(_gdDebugDraw);
		// PlayLayer::init (2.209 :357285-357290): the trail's node is a child of the debug node
		_trailDraw = ax::DrawNode::create();
		_debugDraw->addChild(_trailDraw);
	}
	_debugDraw->clear();
	const ax::Color blue(0.f, 0.25f, 1.f, 1.f), red(1.f, 0.f, 0.f, 1.f), green(0.f, 1.f, 0.f, 1.f), cyan(0.f, 1.f, 1.f, 1.f),
		magenta(1.f, 0.f, 1.f, 1.f), yellow(1.f, 1.f, 0.f, 1.f), yellowHalf(1.f, 1.f, 0.f, 0.5f);
	auto drawRect = [&](const ax::Rect& r, const ax::Color& c) {
		_debugDraw->drawRect({r.getMinX(), r.getMinY()}, {r.getMaxX(), r.getMaxY()}, c);
	};
	auto drawBox = [&](float cx, float cy, float w, float h, float angle, const ax::Color& c) {
		const GdOBB b = gdMakeOBB(cx, cy, w, h, angle);
		_debugDraw->drawPoly(b.corner, 4, true, c);
	};
	// the loaded sections: the view and one section either side
	const ax::Rect view = visibleWorldRect();
	const bool hitboxes = debugDrawEnabled();
	const int first = std::max(0, sectionForPos(view.getMinX()) - 2);
	const int last = hitboxes ? std::min((int)_sectionObjects.size() - 1, sectionForPos(view.getMaxX()) + 1) : first - 1;
	for (int s = first; s <= last; s++)
		for (GameObject* o : _sectionObjects[s])
		{
			if (!o || !(o->isActive() || o->getParent())) continue;
			const auto type = o->getGameObjectType();
			if (type == kGameObjectTypeDecoration || !o->_toggledOn || o->_destroyed) continue;
			if (o->_radius > 0.f)
			{
				if (type != kGameObjectTypeHazard) continue;
				const float sc = std::max(std::fabs(o->gdScaleX()), std::fabs(o->gdScaleY()));
				const float r = o->_radius * sc;
				const ax::Rect rr = o->gdObjectRect();
				_debugDraw->drawCircle({rr.getMidX(), rr.getMidY()}, r, 0.f, (unsigned int)std::max(8.f, r), false, red);
				continue;
			}
			const ax::Rect r = o->gdObjectRect();
			if (type == kGameObjectTypeSlope)
			{
				ax::Vec2 p[3] = {{r.getMinX(), r.getMinY()}, {r.getMinX(), r.getMaxY()}, {r.getMaxX(), r.getMinY()}};
				const ax::Vec2 p3(r.getMaxX(), r.getMaxY());
				switch (o->_slopeDirection)
				{
				case 0: case 7: p[1] = p3; break;
				case 1: case 5: p[0] = p3; break;
				case 3: case 6: p[2] = p3; break;
				default: break;
				}
				_debugDraw->drawPoly(p, 3, true, o->_isGripSlope ? magenta : blue);
				continue;
			}
			ax::Color c = blue;
			if (type == kGameObjectTypeHazard) c = red;
			else if (type != kGameObjectTypeSolid)
			{
				if (!gdGreenDebugDraw(o->getID())) continue;
				c = green;
			}
			else if (o->_isPassable)
				c = cyan;
			if (o->physOriented())
				drawBox(r.getMidX(), r.getMidY(), o->_gdW * std::fabs(o->gdScaleX()), o->_gdH * std::fabs(o->gdScaleY()),
						-o->physRotation() * 0.017453292f, c);
			else
				drawRect(r, c);
		}
	auto gm = GameManager::getInstance();
	const bool dead = _player1->isDead();
	const bool onDeath = gm->getGameVariable("0179") && dead;
	// the players (:142415): with gv 0171 only after a death with gv 0179, and after a death not while the trail shows
	bool players = hitboxes;
	if (players)
	{
		if (!gm->getGameVariable("0171")) players = !dead || !hitboxTrailEnabled();
		else players = onDeath && !hitboxTrailEnabled();
	}
	if (players)
		for (PlayerObject* p : {_player1, _player2})
		{
			if (p == _player2 && !_isDualMode) continue;
			const ax::Rect r = p->gdPeekRect();
			if (p->_currentGamemode == PlayerGamemodeBall) drawRect(r, yellow);
			else drawBox(r.getMidX(), r.getMidY(), r.size.width, r.size.height, -p->getRotation() * 0.017453292f, yellow);
			if (onDeath) drawRect(r, yellowHalf);
		}
	// the hitbox trail (:142500-142517): redrawn only when an entry was added or the view / highlight / death changed
	if (!hitboxTrailEnabled())
	{
		if (_trailDrawn)
		{
			_trailDraw->clear();
			_trailDirty = true;
			_trailDrawn = false;
		}
	}
	else
	{
		const bool highlight = gm->getGameVariable("0217");
		if (_trailDirty || !view.equals(_trailView) || _trailHighlightDrawn != highlight || _trailDeadDrawn != dead)
		{
			_trailDraw->clear();
			drawHitboxTrail(0, view);
			drawHitboxTrail(1, view);
			_trailDirty = false;
			_trailDrawn = true;
			_trailView = view;
			_trailHighlightDrawn = highlight;
			_trailDeadDrawn = dead;
		}
	}
}

// PlayLayer vtable +0x488 (0x502240): practice with gv 0166, or after a death with gv 0179
bool PlayLayer::debugDrawEnabled()
{
	auto gm = GameManager::getInstance();
	return (gm->getGameVariable("0166") && _isPracticeMode) || (gm->getGameVariable("0179") && _player1 && _player1->isDead());
}

// vtable +0x490 (0x502270): practice with gv 0213, or after a death with gv 0214
bool PlayLayer::hitboxTrailEnabled()
{
	auto gm = GameManager::getInstance();
	return (gm->getGameVariable("0213") && _isPracticeMode) || (gm->getGameVariable("0214") && _player1 && _player1->isDead());
}

// vtable +0x498 (0x5022a0): the entries are recorded whenever either trail option is on
bool PlayLayer::hitboxTrailRecording()
{
	auto gm = GameManager::getInstance();
	return gm->getGameVariable("0213") || gm->getGameVariable("0214");
}

// GJBaseGameLayer::update (:139484): every update while alive, until the end animation (+0x36b0)
void PlayLayer::recordHitboxTrails()
{
	if (_levelCompleted || !hitboxTrailRecording()) return;
	recordHitboxTrail(_player1, 0);
	if (_isDualMode) recordHitboxTrail(_player2, 1);
}

// 0x314d40: a ring buffer of at most 480 entries (the editor's 72000); an entry equal to the newest is not added
void PlayLayer::recordHitboxTrail(PlayerObject* p, int which)
{
	const ax::Rect r = p->gdPeekRect();
	const HitboxTrailEntry e{{r.getMidX(), r.getMidY()}, r.size.width, p->getRotation(), p->isDashing()};
	constexpr int kMax = 0x1e0;
	auto& v = _hitboxTrail[which];
	int& idx = _hitboxTrailIdx[which];
	const int n = (int)v.size();
	if (n > 0)
	{
		const HitboxTrailEntry& last = v[n < kMax ? n - 1 : (idx - 1 + kMax) % kMax];
		if (last.pos.equals(e.pos) && last.rotation == e.rotation && last.size == e.size && last.dashing == e.dashing) return;
	}
	if (n < kMax)
		v.push_back(e);
	else
	{
		v[idx] = e;
		idx = (idx + 1) % kMax;
	}
	_trailDirty = true;
}

// 0x314f50: a box when the dash state changes, for the newest, or 3.5 units (2 with gv 0217) from the last drawn; yellow fading in over the
// oldest 70% (alpha * 0.85 + 0.01), highlighted red 0.9; turned boxes add a (0.6, 0.6, 0) outline; dash start / end = filled / outlined orange 4x4.
void PlayLayer::drawHitboxTrail(int which, const ax::Rect& view)
{
	const auto& v = _hitboxTrail[which];
	const int n = (int)v.size();
	if (n == 0) return;
	constexpr int kMax = 0x1e0;
	const bool highlight = GameManager::getInstance()->getGameVariable("0217");
	const bool dead = _player1->isDead();
	auto entry = [&](int i) -> const HitboxTrailEntry& { return v[n < kMax ? i : (_hitboxTrailIdx[which] + i) % kMax]; };
	auto boxOf = [](const HitboxTrailEntry& e) { return ax::Rect(e.pos.x - e.size * 0.5f, e.pos.y - e.size * 0.5f, e.size, e.size); };
	int visible = 0;
	if (!highlight)
		for (int i = 0; i < n; i++)
			if (boxOf(entry(i)).intersectsRect(view)) visible++;
	ax::Vec2 lastDrawn(-100000.f, -100000.f);
	const float skip = highlight ? 2.f : 3.5f;
	int seen = 0;
	for (int i = 0; i < n; i++)
	{
		const HitboxTrailEntry& e = entry(i);
		const ax::Rect box = boxOf(e);
		const bool inView = box.intersectsRect(view);
		if (inView) seen++;
		const bool prevDash = i > 0 ? entry(i - 1).dashing : e.dashing;
		const bool newest = i == n - 1;
		if (!(e.dashing != prevDash || newest || std::fabs(e.pos.x - lastDrawn.x) >= skip ||
			  std::fabs(e.pos.y - lastDrawn.y) >= skip))
			continue;
		lastDrawn = e.pos;
		if (!inView) continue;
		const float frac = visible < 1 ? (float)(i + 1) / (float)n : (float)seen / (float)visible;
		float alpha = 1.f;
		if (!newest) alpha = std::min(frac / 0.7f, 1.f) * 0.85f + 0.01f;
		float g = 1.f, a = alpha;
		if (highlight)
		{
			g = 0.f;
			a = newest ? 1.f : 0.9f;
		}
		const ax::Color fill = newest && dead ? ax::Color(1.f, g, 0.f, 0.25f) : ax::Color(0.f, 0.f, 0.f, 0.f);
		const ax::Vec2 lo(box.getMinX(), box.getMinY()), hi(box.getMaxX(), box.getMaxY());
		if (fill.a > 0.f) _trailDraw->drawSolidRect(lo, hi, fill);
		_trailDraw->drawRect(lo, hi, ax::Color(1.f, g, 0.f, a));
		const float turned = std::fmod(std::fabs(e.rotation), 90.f);
		if (0.01f < turned && turned < 89.99f)
		{
			const float rad = -e.rotation * 0.017453292f;
			const float s = std::sin(rad), c = std::cos(rad), h = e.size * 0.5f;
			const ax::Vec2 ux(c * h, s * h), uy(-s * h, c * h);
			const ax::Vec2 corners[4] = {e.pos - ux - uy, e.pos + ux - uy, e.pos + ux + uy, e.pos - ux + uy};
			ax::Color c2(0.6f, 0.6f, 0.f, newest ? alpha : alpha * 0.7f);
			if (highlight) c2 = ax::Color(0.6f, 0.f, 0.f, newest ? 0.9f : 0.6f);
			_trailDraw->drawPoly(corners, 4, true, c2);
		}
		if (e.dashing != prevDash)
		{
			const ax::Color orange(1.f, 0.5f, 0.f, 1.f);
			const ax::Vec2 m0(e.pos.x - 2.f, e.pos.y - 2.f), m1(e.pos.x + 2.f, e.pos.y + 2.f);
			if (e.dashing) _trailDraw->drawSolidRect(m0, m1, orange);
			else _trailDraw->drawRect(m0, m1, orange);
		}
	}
}
