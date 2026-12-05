#include "axmol/platform/FileUtils.h"
#include "GameToolbox/rand.h"
#include "ODEnv.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/base/Utils.h"
#include "GameToolbox/audio.h"
#include <fmt/printf.h>
#include "PlayerObject.h"
#include "axmol/audio/AudioEngine.h"

#include "PlayLayer.h"
#include "EffectGameObject.h"
#include "axmol/2d/ParticleSystem.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/RenderTexture.h"
#include "axmol/base/Director.h"
#include "CircleWave.h"
#include "HardStreak.h"
#include "GJRobotSprite.h"
#include "GameManager.h"
#include <chrono>
#include "GameToolbox/getTextureString.h"
#include "MotionTrail.h"
#include "GameToolbox/conv.h"
#include "axmol/2d/DrawNode.h"
#include "UTF8.h"
#include "GameToolbox/log.h"
#include "GameToolbox/math.h"
#include <cstdlib>
#include <algorithm>
#include "axmol/2d/SpriteFrameCache.h"

USING_NS_AX;

// the `_extra_001` detail child of each icon / vehicle sprite (GD m_iconSpriteWhitener / m_vehicleSpriteWhitener)
static constexpr int kIconExtraTag = 0x4578;

// PlayerObject::setYVelocity (gd-re :3118): every y-velocity write keeps the integer
// part and rounds the fraction to 3 decimals
static double gdRoundVel(double v)
{
	double whole = static_cast<double>(static_cast<int>(v));
	if (v == whole) return v;
	return whole + std::round((v - whole) * 1000.0) / 1000.0;
}

void PlayerObject::reset()
{
	_hasEverJumped = _hasEverHitRing = false;   // resetObject
	_fxLocked = false;   // resetObject :153638 (+2074)
	_playerHidden = false;   // resetObject (2.2081 :419357) toggleVisibility(true): +0x72b cleared
	m_dYVel = gdRoundVel(0.f);
	setIsDead(false);
	flipGravity(false);
	_isSideways = false;   // resetObject: the gameplay is unturned and travel is forward again
	_isGoingLeft = false;
	_reverseSpeed = _reverseAccel = 0.0;
	m_snappedObject = nullptr;
	m_snapDifference = 0;
	_padRingRelated = false;
	m_isRising = false;
	m_bIsHolding = false;
	_touchedRingObject = nullptr;
	resetTouchedRings(true);
	resetCollisionLog(true);
	_lastFlipTime = 0.0;
	resetSlopeState();   // resetObject
	resetPlatformerState();   // resetObject's platformer fields (IDA :153588-153614)
	_ringRelatedSet.clear();
	_stateJumpBuffered = _stateRingJump2 = _touchedRingThisTick = _touchedCustomRingThisTick = false;
	_isAccelerating = false;
	_isOnGround2 = false;
	stopRotation();   // resetObject: no spin, rotation 0
	_shipRotRef = getPosition();   // resetObject: +2024 = position
	_hasRingJumped = false;
	// resetObject: being placed counts as a teleport, so the first tick after a reset skips
	// the fly band (a flying start dips one gravity step below its floor instead of being snapped back)
	_wasTeleported = true;

	// Clear dash state so a death mid-dash doesn't carry the rail into the next attempt.
	m_bIsDashing = false;
	_dashRing = nullptr;
	_dashGravity = false;
	setRotation(0.f);
	if (dashParticle) dashParticle->pauseEmissions();
	// resetStreak (:145194-145197): reset, full opacity, no fade, placed at the player's position (gd-re's (-5,0) is
	// wrong); respawning still in wave re-arms and seeds it like toggleDartMode
	if (_waveTrail)
	{
		_waveTrail->reset();
		_waveTrail->setOpacity(255);
		_waveTrail->stopAllActions();
		_waveTrail->setPosition(getPosition());
		if (_currentGamemode == PlayerGamemodeWave)
		{
			activateWaveStreak();
			placeStreakPoint();
		}
	}
	for (ax::Sprite* s : {m_pMainSprite, _ballSprite})
	{
		s->stopActionByTag(12);
		s->setRotation(0.f);
		s->setScale(1.f);
	}
	// In a ship / UFO the icon keeps the vehicle pose of toggleFlyMode / toggleBirdMode (0.55, raised 5): a respawn
	// re-enters the same mode without the toggle, and a dash ending in a ship must not pop the icon to full size
	if (_currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO) applyVehicleIconPose();
	if (m_dashFireSprite) m_dashFireSprite->setVisible(false);

	for (ax::ParticleSystemQuad* ps : {dragEffect1, dragEffect2, dragEffect3, shipDragEffect, landEffect1, landEffect2, _ufoBurst})
		if (ps) ps->stopSystem();
	stopActionByTag(kGroundParticleOffTag);
	stopActionByTag(kUfoBurstTag);

	_particles1Activated = false;
	_particles2Activated = false;
	_particles3Activated = false;

	// Clear the accumulated streak points and re-seed the start position so a death mid-air doesn't
	// draw a trail line from the death spot across to the respawn point.
	if (motionStreak)
	{
		motionStreak->reset();
		motionStreak->setStartingPositionInitialized(false);
	}
	// streak off (the wave trail was just re-armed above when respawning in wave, so only the regular
	// streak is stopped here), landing / corner flags and any player flash cleared (resetObject :153640)
	if (motionStreak) motionStreak->stopStroke();
	if (_currentGamemode != PlayerGamemodeWave) _streakActive = false;
	_shouldTryPlacingCheckpoint = false;
	_justPlacedStreak = false;
	cancelFlash();
	// resetObject (gd-re :855-863): the pending practice checkpoint goes, no timeout, no landing checkpoint
	if (inPlayLayer)
		if (auto* pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->removePendingCheckpoint();
	_checkpointTimeout = false;
	_canPlaceCheckpoint = false;

	// Clear the echo copies + interval so the trail doesn't bridge the death spot to the respawn.
	// Each attempt starts with the echo OFF; the id-32 Ghost-trail trigger re-enables it on re-pass.
	if (_ghostTrail) _ghostTrail->removeAllChildren();
	enableGhostTrail(false);
	if (_streakAlwaysOn) { resetStreak(); activateStreak(); }   // resetObject tail :153673

	// Robot / spider (GD resetObject :153559): input/boost state, the spider pop, flame and flash.
	_jumpBuffered = false;
	_stateRingJump = false;
	_robotBoostKilled = false;
	_robotBoostTime = 1.5;
	_totalTime = 0.0;
	_lastSpiderFlipTime = 0.0;
	_robotFallAnimArmed = false;
	cancelFlash();
	if (_robotFire) { _robotFire->stopAllActions(); _robotFire->setVisible(false); }
	if (_robotBurst) _robotBurst->pauseEmissions();
	for (GJRobotSprite* rs : {_robotSprite, _spiderSprite})
		if (rs) { rs->stopActionByTag(10); rs->setScale(1.f); }
	updateRobotSpiderColors();
	if (_currentGamemode == PlayerGamemodeRobot && _robotSprite) _robotSprite->runAnimation(_currentRobotAnimation);
	else if (_currentGamemode == PlayerGamemodeSpider) playDynamicSpiderRun();
	updatePlayerArt();
}

void PlayerObject::playDeathEffect()
{
	GameToolbox::stopAllEffects();   // destroyPlayer :93286-93297: the song is only PAUSED (PlayLayer), effects stop
	GameToolbox::playEffect("explode_11.ogg", 0.65f);   // PlayLayer::destroyPlayer :93296-93297
	playerDestroyed(false);
}

// playerDestroyed (2.2081 :417725-417756, 2.2091 0x4f5ff0): a dart's trail fades out over 0.2 s, the dash, particles, robot flame, ghost
// trail and swing fire stop; then the death effect (with effects, not hidden, not secondPlayer's call), else the icon is hidden. UFO burst: own 0.12 s action.
void PlayerObject::playerDestroyed(bool secondPlayer)
{
	if (_currentGamemode == PlayerGamemodeWave) fadeOutStreak2(0.2f);
	stopDashing();
	stopParticles();
	if (_robotFire) { _robotFire->stopAllActions(); _robotFire->setVisible(false); }
	toggleGhostEffect(GhostType::Disabled);
	disableSwingFire();
	if (inPlayLayer && !secondPlayer && !_playerHidden) playDefaultDeathEffect();
	else setOpacity(0);
}

// playDeathEffect, default (gd-ida-decomp.cpp:685531-685590): icon FadeTo 0.05 (tag 4); explodeEffect.plist in fireColor1 at scale s (z 100);
// CCCircleWave 10s -> 90s over 0.5 s; unless gv 0153, the ExplodeItemNode shatter (z 101). s = vehicle size, x0.9 when >= 1.
void PlayerObject::playDefaultDeathEffect()
{
	auto bgl = BaseGameLayer::getInstance();
	if (!inPlayLayer || !bgl || !bgl->objectLayer()) return;
	ax::Node* layer = bgl->objectLayer();
	const float s = _vehicleSize >= 1.f ? _vehicleSize * 0.9f : _vehicleSize;
	const Color32 c1 = fireColor1();
	const Vec2 pos = getPosition();

	// the shatter needs the icon as it looks NOW, before the fade starts
	const float texSize = s * 40.f;
	if (auto rt = ax::RenderTexture::create((int)texSize, (int)texSize))
	{
		const Vec2 saved = getPosition();
		const bool vis = isVisible();
		setVisible(true);
		Node::setPosition(Vec2(texSize * 0.5f, texSize * 0.5f));
		rt->beginWithClear(0.f, 0.f, 0.f, 0.f);
		visit(Director::getInstance()->getRenderer(), Mat4::identity, 0);
		rt->end();
		Node::setPosition(saved);
		setVisible(vis);
		if (auto node = ExplodeItemNode::create(rt->getSprite()->getTexture(), !rt->getSprite()->isFlippedY()))
		{
			BaseGameLayer::addWorldChildTo(layer, node, BaseGameLayer::kDeathFxLocalZ + 1);
			node->setPosition(pos);
			const float vx = (float)(m_dXVel * getPlayerSpeed() * 0.8999999761581421 * 0.800000011920929);
			int cx = (int)(std::round((float)(GameToolbox::crand() % 32768) / 32767.f * 2.f) + 2.f);
			int cy = (int)(std::round((float)(GameToolbox::crand() % 32768) / 32767.f * 2.f) + 2.f);
			const float r = (float)(GameToolbox::crand() % 32768) / 32767.f;
			if (r > 0.95f) cx = 1;
			else if (r > 0.9f) cy = 1;
			const ax::Color fc{c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f};
			node->createSprites(cx, cy, vx * 0.5f, vx, 6.f, 3.f, 1.4f, 0.f, fc, fc, false);
		}
	}

	auto fade = FadeTo::create(0.05f, 0);
	fade->setTag(4);
	runAction(fade);

	if (auto ps = ParticleSystemQuad::create("explodeEffect.plist"))
	{
		ps->setPositionType(ParticleSystem::PositionType::GROUPED);
		ps->setAutoRemoveOnFinish(true);
		layer->addChild(ps, BaseGameLayer::kDeathFxLocalZ);
		ps->setPosition(pos);
		ps->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		ps->setScale(s);
		ps->resetSystem();
	}
	if (auto cw = CircleWave::create(0.5f, c1, s * 10.f, s * 90.f, false, true))
	{
		cw->setPosition(pos);
		layer->addChild(cw, BaseGameLayer::kDeathFxLocalZ);
	}
}

// PlayerObject::setupStreak (2.2081 0x3887c0): the ship fire, the wave trail (HardStreak) and the regular streak, in the
// object layer (the menu icon: its own layer)
void PlayerObject::setupStreak()
{
	auto bglFx = BaseGameLayer::getInstance();
	ax::Node* fxLayer = (bglFx && bglFx->objectLayer()) ? bglFx->objectLayer() : static_cast<ax::Node*>(gameLayer);
	const bool fxPacked = fxLayer != static_cast<ax::Node*>(gameLayer);
	auto addFx = [&](ax::Node* n, int packedZ, int legacyZ) { fxLayer->addChild(n, fxPacked ? packedZ : legacyZ); };
	// Ship fire (setupStreak 2.209 0x4e3370): GameManager's ship streak (>= 7 -> 1); types 2..6 get a CCMotionStreak (minSeg 1, shipfireNN_001.png,
	// maxSeg 50, dontOpacityFade, additive, object layer z -3 under the wave trail). Only ship-mode setPosition moves it.
	{
		int t = GameManager::getInstance()->get<int>("playerShipStreak");
		if (t >= 7) t = 1;
		_shipStreakType = t;
		if (t >= 2)
		{
			float fade = 0.f, stroke = 0.f;
			switch (t)
			{
			case 2: fade = 0.0636f; stroke = 22.f; break;
			case 3: fade = 0.1278f; stroke = 28.599998f; break;
			case 4: fade = 0.105000004f; stroke = 28.599998f; break;
			case 5: fade = 0.09f; stroke = 18.7f; break;
			case 6: fade = 0.096f; stroke = 27.f; break;
			}
			_shipStreak = MotionTrail::create(fade, 1.f, stroke, {255, 255, 255}, shipFireTexture(t, 0.0));
			if (_shipStreak)
			{
				_shipStreak->_maxSeg = 50.f;
				_shipStreak->_dontOpacityFade = true;
				_shipStreak->setBlendFunc(BlendFunc::ADDITIVE);
				_shipStreak->setStartingPositionInitialized(false);
				addFx(_shipStreak, BaseGameLayer::kStreakLocalZ, -3);
				updateShipStreakParams();   // resetObject's updateTimeMod(0.9) (2.2081 :419440) sizes it for the start speed
			}
		}
	}

	_waveTrail = HardStreak::create();
	// setupStreak tail (2.2081 :421731): a black primary (colour index 15) without "Switch Wave Trail Color" makes the
	// HardStreak solid (+0x1b8, one pass) and leaves its default blend; otherwise it is additive (SRC_ALPHA, ONE)
	if (GameManager::getInstance()->_playerColor == 15 && !_switchWaveTrailColor)
		_waveTrail->_isSolid = true;
	else
		_waveTrail->setBlendFunc(GameToolbox::getBlending());   // (770, 1) on straight colour; DrawNode premultiplies -> ONE, ONE
	addFx(_waveTrail, BaseGameLayer::kStreakLocalZ, -3);

	// Regular streak (setupStreak :160675, 0x3887c0): CCMotionStreak(fade 0.3, minSeg 5, stroke 10, white,
	// "streak_01_001.png"), maxSeg 50, additive, object layer z -2; the icon-kit streak id is clamped to 1..7.
	float streakFade = 0.3f;
	{
		int id = GameManager::getInstance()->getSelectedIcon(IconType::kIconTypeSpecial);
		id = id >= 7 ? 7 : (id <= 1 ? 1 : id);
		_streakID = id;
		_streakStrokeWidth = 10.f;
		switch (id)
		{
		case 2: case 7: _streakStrokeWidth = 14.f; _streakNeverTint = true; break;
		case 3: _streakStrokeWidth = 8.5f; break;
		case 4: streakFade = 0.4f; break;
		case 5: _streakStrokeWidth = 5.f; _streakAlwaysOn = true; streakFade = 0.6f; break;
		case 6: _streakStrokeWidth = 3.f; _streakAlwaysOn = true; streakFade = 1.0f; break;
		default: break;
		}
	}
	motionStreak = MotionTrail::create(streakFade, 5.f, _streakStrokeWidth, {255, 255, 255},
									   fmt::format("streak_{:02d}_001.png", _streakID));
	if (motionStreak)
	{
		motionStreak->setBlendFunc(BlendFunc::ADDITIVE);
		motionStreak->_maxSeg = 50.f;
		motionStreak->setStartingPositionInitialized(false);
		if (_streakID == 6) motionStreak->enableRepeatMode(0.1f);   // setupStreak: CCMotionStreak::enableRepeatMode(0.1)
		addFx(motionStreak, BaseGameLayer::kRegularStreakLocalZ, -2);
	}
	deactivateStreak();   // start inactive; turned on by ship-mode / jumps via activateStreak()
}

// updateStreakBlend (0x388ca0): streak and wave trail additive (SRC_ALPHA, ONE) or plain (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), the wave trail solid
// when plain; GJGameState m_playerStreakBlend, set by the Options trigger (key 159), restored by loadFromCheckpoint.
void PlayerObject::updateStreakBlend(bool blend)
{
	applyStreakBlend(blend);
}

void PlayerObject::applyStreakBlend(bool blend)
{
	// (the streak takes straight colours; the HardStreak, a DrawNode, premultiplied ones)
	if (motionStreak) motionStreak->setBlendFunc(blend ? BlendFunc::ADDITIVE : BlendFunc::ALPHA_NON_PREMULTIPLIED);
	if (_waveTrail)
	{
		_waveTrail->_isSolid = !blend;
		_waveTrail->setBlendFunc(blend ? GameToolbox::getBlending() : BlendFunc::ALPHA_PREMULTIPLIED);
	}
}

// PlayerObject::init (2.2081 0x386770). `ship` is not read (the vehicles come from GameManager's selection); the game
// layer is GD's gameLayer, else the parent `layer` (the menu's player); playLayer = GD's m_playEffects
bool PlayerObject::init(int playerFrame, int ship, BaseGameLayer* level, Layer* layer, bool playLayer)
{
	(void)ship;
	// PlayerObject::init (:161909) / updatePlayerFrame (:146398): the cube icon is clamped to the cube count
	// (0 = player_00); the other modes use the GameManager selection (0 -> 1), sheets loaded on demand.
	auto gm = GameManager::getInstance();
	const int frame = std::clamp(playerFrame, 0, GameManager::countForType(kIconTypeCube));
	auto selected = [gm](IconType t) { return std::clamp(gm->getSelectedIcon(t), 1, GameManager::countForType(t)); };
	const int shipID = selected(kIconTypeShip), ufoID = selected(kIconTypeUfo), waveID = selected(kIconTypeWave);
	_cubeFrameID = frame;
	_ballFrameID = selected(kIconTypeBall);
	_defaultMiniIcon = gm->getGameVariable("0060");   // init :162571 (+2168)
	_switchSpiderTeleportColor = gm->getGameVariable("0061");   // init (2.209 0x4e1350): +0xab9
	_switchDashFireColor = gm->getGameVariable("0062");         // +0xaba
	_switchWaveTrailColor = gm->getGameVariable("0096");   // init (+0x82a): the wave trail takes the secondary colour
	_hasGlow = gm->_playerGlow;                       // setupStreak :160732 (+1482 = GM +656)
	gm->loadIcon(frame, kIconTypeCube);
	gm->loadIcon(shipID, kIconTypeShip);
	gm->loadIcon(_ballFrameID, kIconTypeBall);
	gm->loadIcon(ufoID, kIconTypeUfo);
	gm->loadIcon(waveID, kIconTypeWave);
	auto cache = SpriteFrameCache::getInstance();
	// "<prefix>_<id>": the selection, or sheet 01 if that frame is somehow missing
	auto iconBase = [cache](const char* prefix, int id) {
		std::string base = fmt::format("{}_{:02d}", prefix, id);
		return cache->findFrame(base + "_001.png") ? base : fmt::format("{}_01", prefix);
	};
	auto makeSprite = [](const std::string& name) {
		Sprite* s = Sprite::createWithSpriteFrameName(name);
		if (!s) s = Sprite::create();
		s->setStretchEnabled(false);
		return s;
	};
	// updatePlayerSpriteExtra (:146358) / updateShipSpriteExtra (:146777): the uncoloured `_extra_001`
	// detail, centred on the sprite, only if the frame exists
	auto addExtra = [cache](Sprite* parent, const std::string& name, int z) {
		auto e = Sprite::create();
		e->setStretchEnabled(false);
		e->setTag(kIconExtraTag);
		e->setVisible(false);
		if (auto f = cache->findFrame(name))
		{
			e->setSpriteFrame(f);
			e->setVisible(true);
		}
		e->setPosition(parent->getContentSize() / 2.f);
		parent->addChild(e, z);
	};

	const std::string cubeBase = iconBase("player", frame);
	const std::string cubeFrame = cubeBase + "_001.png";

	gameLayer = level ? static_cast<Layer*>(level) : layer;
	inPlayLayer = playLayer;
	// the death FadeTo (tag 4) and the respawn blink act on the whole icon
	setCascadeOpacityEnabled(true);

	// GD m_mainLayer (+1164): every icon / vehicle / glow / flame sprite is a child of this inner layer;
	// the PlayerObject keeps the plain vehicle-size scale and updatePlayerArt mirrors only this layer.
	_artLayer = ax::Node::create();
	_artLayer->setCascadeOpacityEnabled(true);
	addChild(_artLayer);

	setTextureRect(Rect(0, 0, 30, 30)); // player hitbox lol

	m_pMainSprite = makeSprite(cubeFrame);
	_cubeFrameName = cubeFrame;
	_cubeGlowFrame = cubeBase + "_glow_001.png";
	_shownCubeFrame = frame;
	_artLayer->addChild(m_pMainSprite, 1);

	m_pSecondarySprite = makeSprite(cubeBase + "_2_001.png");
	m_pMainSprite->addChild(m_pSecondarySprite, -1);
	m_pSecondarySprite->setPosition(m_pMainSprite->getContentSize() / 2.f);
	addExtra(m_pMainSprite, cubeBase + "_extra_001.png", 2);   // m_iconSpriteWhitener z 2

	const std::string shipBase = iconBase("ship", shipID);
	m_pShipSprite = makeSprite(shipBase + "_001.png");
	m_pShipSprite->setVisible(false);
	m_pShipSprite->setPosition({0, -5});
	_artLayer->addChild(m_pShipSprite, 2);
	_shipGlowFrame = shipBase + "_glow_001.png";

	m_pShipSecondarySprite = makeSprite(shipBase + "_2_001.png");
	m_pShipSprite->addChild(m_pShipSecondarySprite, -1);
	m_pShipSecondarySprite->setPosition(m_pShipSprite->getContentSize() / 2.f);
	addExtra(m_pShipSprite, shipBase + "_extra_001.png", 1);   // m_vehicleSpriteWhitener z 1

	const std::string ballBase = iconBase("player_ball", _ballFrameID);
	_ballSprite = makeSprite(ballBase + "_001.png");
	_ballSprite->setVisible(false);
	_artLayer->addChild(_ballSprite, 1);
	_ballGlowFrame = ballBase + "_glow_001.png";
	_shownBallFrame = _ballFrameID;

	_ballSecondarySprite = makeSprite(ballBase + "_2_001.png");
	_ballSprite->addChild(_ballSecondarySprite, -1);
	_ballSecondarySprite->setPosition(_ballSprite->getContentSize() / 2.f);
	addExtra(_ballSprite, ballBase + "_extra_001.png", 2);

	// updatePlayerSwingFrame (IDA :146587): the GameManager swing selection (GM +544-548), clamped 1..43
	{
		const int swingID = selected(kIconTypeSwing);
		gm->loadIcon(swingID, kIconTypeSwing);
		const std::string swingBase = iconBase("swing", swingID);
		_swingSprite = makeSprite(swingBase + "_001.png");
		_swingSprite->setVisible(false);
		_artLayer->addChild(_swingSprite, 1);
		_swingGlowFrame = swingBase + "_glow_001.png";
		_swingSecondarySprite = makeSprite(swingBase + "_2_001.png");
		_swingSprite->addChild(_swingSecondarySprite, -1);
		_swingSecondarySprite->setPosition(_swingSprite->getContentSize() / 2.f);
		addExtra(_swingSprite, swingBase + "_extra_001.png", 2);
	}

	const std::string ufoBase = iconBase("bird", ufoID);
	_ufoSprite = makeSprite(ufoBase + "_001.png");
	_ufoSprite->setVisible(false);
	_ufoSprite->setPositionY(-7);
	_artLayer->addChild(_ufoSprite, 1);
	_ufoGlowFrame = ufoBase + "_glow_001.png";

	_ufoSecondarySprite = makeSprite(ufoBase + "_2_001.png");
	_ufoSprite->addChild(_ufoSecondarySprite, -1);
	_ufoSecondarySprite->setPosition(_ufoSprite->getContentSize() / 2.f);

	_ufoTertiarySprite = makeSprite(ufoBase + "_3_001.png");
	_ufoSprite->addChild(_ufoTertiarySprite, -2);
	_ufoTertiarySprite->setPosition(_ufoSprite->getContentSize() / 2.f);
	addExtra(_ufoSprite, ufoBase + "_extra_001.png", 1);

	// Wave ("dart") icon + its secondary-color detail. The diagonal physics live in
	// updateJump()/update(); this is just the visual, shown by setGamemode(PlayerGamemodeWave).
	const std::string waveBase = iconBase("dart", waveID);
	_waveSprite = Sprite::createWithSpriteFrameName(waveBase + "_001.png");
	if (_waveSprite)
	{
		_waveSprite->setStretchEnabled(false);
		_waveSprite->setVisible(false);
		_artLayer->addChild(_waveSprite, 1);
		_waveGlowFrame = waveBase + "_glow_001.png";
		_waveSecondarySprite = Sprite::createWithSpriteFrameName(waveBase + "_2_001.png");
		if (_waveSecondarySprite)
		{
			_waveSecondarySprite->setStretchEnabled(false);
			_waveSprite->addChild(_waveSecondarySprite, -1);
			_waveSecondarySprite->setPosition(_waveSprite->getContentSize() / 2.f);
		}
		addExtra(_waveSprite, waveBase + "_extra_001.png", 2);
	}

	// m_vehicleGlow (`ship_%02d_glow_001`, init :162559-162565): z -3 in the dash-sprite container (m_mainLayer z -1), behind the dash flame,
	// icon and vehicle. Its frame follows the showing vehicle (ship / UFO); invisible until updatePlayerGlow shows it.
	_vehicleGlow = makeSprite(_shipGlowFrame);
	_vehicleGlow->setVisible(false);
	_vehicleGlow->setName(_shipGlowFrame);
	_artLayer->addChild(_vehicleGlow, -1);

	// Robot / spider (createRobot :141642 / createSpider :141739): a GJRobotSprite in the main layer at z 2, centred
	// like the cube icon, shown only in its mode; the garage selection (0 -> 1), its sheet loaded on demand.
	auto robotIcon = [](IconType type, const char* sheet, const char* firstFrame) {
		int id = std::max(1, GameManager::getInstance()->getSelectedIcon(type));
		auto cache = SpriteFrameCache::getInstance();
		if (!cache->getSpriteFrameByName(fmt::sprintf(firstFrame, id)))
			cache->addSpriteFramesWithFile(GameToolbox::getTextureString(fmt::sprintf(sheet, id)));
		return cache->getSpriteFrameByName(fmt::sprintf(firstFrame, id)) ? id : 1;
	};
	_robotSprite = GJRobotSprite::create(GJRobotSprite::Kind::Robot,
										 robotIcon(kIconTypeRobot, "robot_%02d.plist", "robot_%02d_01_001.png"));
	_spiderSprite = GJRobotSprite::create(GJRobotSprite::Kind::Spider,
										  robotIcon(kIconTypeSpider, "spider_%02d.plist", "spider_%02d_01_001.png"));
	for (GJRobotSprite* rs : {_robotSprite, _spiderSprite})
	{
		if (!rs) continue;
		rs->setVisible(false);
		rs->onAnimationFinished = [this](GJRobotSprite* spr, const std::string& name) { robotAnimationFinished(spr, name); };
		_artLayer->addChild(rs, 2);
	}
	// Robot boost flame (+616, PlayerFireBoostSprite::init :140534): fireBoost_001.png, anchor (0.5,1), behind the robot (z -1). GJ_GameSheetIcons
	// has no -uhd sheet: fall back to -hd and double the scale to keep the size in points.
	{
		auto cache = SpriteFrameCache::getInstance();
		// the scale of the cached flame frame (2 = the -hd frame under uhd): every player needs it
		static float s_fireFrameScale = 1.f;
		if (!cache->getSpriteFrameByName("fireBoost_001.png"))
		{
			s_fireFrameScale = 1.f;
			// Keep only the flame from GJ_GameSheetIcons: its ~1700 old icon frames would shadow the per-icon sheets in the
			// frame cache (GameManager::loadIcon would skip the real sheet).
			std::string sheet = GameToolbox::getTextureString("GJ_GameSheetIcons.plist");
			if (!FileUtils::getInstance()->isFileExist(sheet) && GameManager::getInstance()->isHigh())
			{
				sheet = "GJ_GameSheetIcons-hd.plist";
				s_fireFrameScale = 2.f;
			}
			// never register the sheet itself (axmol overwrites same-named frames and a later removal would
			// orphan the real icon sheets): build just the flame frame from its plist entry
			ValueMap dict = FileUtils::getInstance()->getValueMapFromFile(sheet);
			if (dict.count("frames") && dict["frames"].asValueMap().count("fireBoost_001.png"))
			{
				ValueMap& f = dict["frames"].asValueMap()["fireBoost_001.png"].asValueMap();
				std::string png = sheet.substr(0, sheet.rfind('.')) + ".png";
				if (dict.count("metadata") && dict["metadata"].asValueMap().count("textureFileName"))
					png = dict["metadata"].asValueMap()["textureFileName"].asString();
				if (Texture2D* tex = Director::getInstance()->getTextureCache()->addImage(png))
				{
					// exactly what axmol's PlistSpriteSheetLoader does for one format-3 frame
					const Rect r = ax::utils::parseRect(f["textureRect"].asString());
					const Vec2 size = ax::utils::parseVec2(f["spriteSize"].asString());
					const bool rotated = f.count("textureRotated") && f["textureRotated"].asBool();
					const Vec2 off = ax::utils::parseVec2(f["spriteOffset"].asString());
					const Vec2 src = ax::utils::parseVec2(f["spriteSourceSize"].asString());
					if (auto flame = SpriteFrame::createWithTexture(tex, Rect(r.origin.x, r.origin.y, size.x, size.y), rotated, off, src))
						cache->addSpriteFrame(flame, "fireBoost_001.png");
				}
			}
		}
		_robotFireScale = s_fireFrameScale;
		_robotFire = Sprite::createWithSpriteFrameName("fireBoost_001.png");
		if (_robotFire)
		{
			_robotFire->setStretchEnabled(false);
			_robotFire->setAnchorPoint({0.5f, 1.f});
			_robotFire->setVisible(false);
			_artLayer->addChild(_robotFire, -1);
		}
		// the swing's three flames (:162293-162333): middle 90 deg at (-14, 0); 45 deg at (-9.5, -10); 135 deg at
		// (-9.5, 10); added to the same node as the robot's flame at z -1, hidden
		static const float kRot[3] = {90.f, 45.f, 135.f};
		static const ax::Vec2 kPos[3] = {{-14.f, 0.f}, {-9.5f, -10.f}, {-9.5f, 10.f}};
		for (int i = 0; i < 3; ++i)
		{
			_swingFire[i] = Sprite::createWithSpriteFrameName("fireBoost_001.png");
			if (!_swingFire[i]) continue;
			_swingFire[i]->setStretchEnabled(false);
			_swingFire[i]->setAnchorPoint({0.5f, 1.f});
			_swingFire[i]->setVisible(false);
			_swingFire[i]->setRotation(kRot[i]);
			_swingFire[i]->setPosition(kPos[i]);
			_artLayer->addChild(_swingFire[i], -1);
		}
	}

	// GD parents every player effect to the object layer (createPlayer, gd-ida-decomp.cpp:417895): streaks z -3, trails 0, most particles
	// 39 (player 59), vehicle-ground / land particles 61; the packed constants reproduce those in the flat sort. The menu icon uses the game layer.
	auto bglFx = BaseGameLayer::getInstance();
	ax::Node* fxLayer = (bglFx && bglFx->objectLayer()) ? bglFx->objectLayer() : static_cast<ax::Node*>(gameLayer);
	const bool fxPacked = fxLayer != static_cast<ax::Node*>(gameLayer);
	auto addFx = [&](ax::Node* n, int packedZ, int legacyZ) { fxLayer->addChild(n, fxPacked ? packedZ : legacyZ); };

	// Wave trail: GD's HardStreak at object-layer z -3 (gd-re :3106), additive {SRC_ALPHA, ONE} (gd-re :3110)
	setupStreak();

	// PlayerObject::init (gd-ida-decomp.cpp:162364): three RELATIVE dragEffect.plist emitters, the ground drag (+438), the
	// ship/UFO fire trail (+439) and the ship's hold burst (+440).
	dragEffect1 = ParticleSystemQuad::create("dragEffect.plist");
	dragEffect1->setPositionType(ParticleSystem::PositionType::RELATIVE);
	dragEffect1->stopSystem();
	addFx(dragEffect1, BaseGameLayer::kPlayerParticleLocalZ, 1);   // GD m_playerGroundParticles, z=39

	dragEffect2 = ParticleSystemQuad::create("dragEffect.plist");
	dragEffect2->setPositionType(ParticleSystem::PositionType::RELATIVE);
	dragEffect2->stopSystem();
	dragEffect2->setPosVar(Vec2(0.f, 2.f));
	dragEffect2->setSpeed(dragEffect2->getSpeed() * 0.2f);
	dragEffect2->setSpeedVar(dragEffect2->getSpeedVar() * 0.2f);
	dragEffect2->setStartColor({1.f, 100 / 255.f, 0.f, 1.f});
	dragEffect2->setEndColor({1.f, 0.f, 0.f, 1.f});
	_trailingLife = dragEffect2->getLife();
	addFx(dragEffect2, BaseGameLayer::kPlayerParticleLocalZ, 1);

	dragEffect3 = ParticleSystemQuad::create("dragEffect.plist");
	dragEffect3->setPositionType(ParticleSystem::PositionType::RELATIVE);
	dragEffect3->stopSystem();
	dragEffect3->setPosVar(Vec2(0.f, 2.f));
	dragEffect3->setSpeed(dragEffect3->getSpeed() * 2.f);
	dragEffect3->setSpeedVar(dragEffect3->getSpeedVar() * 2.f);
	dragEffect3->setAngleVar(dragEffect3->getAngleVar() * 2.f);
	dragEffect3->setStartSize(dragEffect3->getStartSize() * 1.5f);
	dragEffect3->setStartSizeVar(dragEffect3->getStartSizeVar() * 1.5f);
	dragEffect3->setStartColor({1.f, 190 / 255.f, 0.f, 1.f});
	dragEffect3->setEndColor({1.f, 0.f, 0.f, 1.f});
	addFx(dragEffect3, BaseGameLayer::kPlayerParticleLocalZ, 1);

	// +442 m_ufoClickParticles: burstEffect.plist, RELATIVE, stopped; colours = fireColor1 (start+end)
	_ufoBurst = ParticleSystemQuad::create("burstEffect.plist");
	if (_ufoBurst)
	{
		_ufoBurst->setPositionType(ParticleSystem::PositionType::RELATIVE);
		_ufoBurst->stopSystem();
		addFx(_ufoBurst, BaseGameLayer::kPlayerParticleLocalZ, 1);
		_ufoBurst->setAngle(330.f);   // updatePlayerArt :145490: 330 * flipMod (upright at creation; flipGravity re-applies)
	}

	// other particles
	shipDragEffect = ParticleSystemQuad::create("shipDragEffect.plist");
	shipDragEffect->setPositionType(ParticleSystem::PositionType::GROUPED);
	shipDragEffect->stopSystem();

	// GD m_vehicleGroundParticles + m_landParticles0/1 draw at z=61 — in FRONT of the player (59).
	addFx(shipDragEffect, BaseGameLayer::kPlayerTopParticleLocalZ, 1);

	landEffect1 = ParticleSystemQuad::create("landEffect.plist");
	landEffect1->setPositionType(ParticleSystem::PositionType::GROUPED);
	landEffect1->stopSystem();
	// m_landParticlesAngle / m_landParticleRelatedY (+450/+451): the plist's angle and gravity.y,
	// mirrored per landing (hitGround :150087-150098)
	_landAngle = landEffect1->getAngle();
	_landGravityY = landEffect1->getGravity().y;

	addFx(landEffect1, BaseGameLayer::kPlayerTopParticleLocalZ, 1);

	landEffect2 = ParticleSystemQuad::create("landEffect.plist");
	landEffect2->setPositionType(ParticleSystem::PositionType::GROUPED);
	landEffect2->stopSystem();

	addFx(landEffect2, BaseGameLayer::kPlayerTopParticleLocalZ, 1);

	// Dash orb trail particles, resumed / positioned only while dashing
	dashParticle = ParticleSystemQuad::create("dashEffect.plist");
	dashParticle->setPositionType(ParticleSystem::PositionType::RELATIVE);   // GD init :162374
	dashParticle->pauseEmissions();
	addFx(dashParticle, BaseGameLayer::kPlayerParticleLocalZ, 1);   // GD m_dashParticles, z=39 (behind the player)

	// Robot boost burst (+443, init :162383): burstEffect2.plist, positionType RELATIVE, stopped; parent
	// layer z 39. Colours stay the plist's (red -> yellow). Driven in updateRobotFire.
	_robotBurst = ParticleSystemQuad::create("burstEffect2.plist");
	if (_robotBurst)
	{
		_robotBurst->setPositionType(ParticleSystem::PositionType::RELATIVE);
		_robotBurst->pauseEmissions();
		addFx(_robotBurst, BaseGameLayer::kPlayerParticleLocalZ, 1);
	}
	// swingBurstEffect x2 (:162467-162491): position type 2 (grouped), start colour (1, 100/255, 0), end (1, 0, 0)
	for (int i = 0; i < 2; ++i)
	{
		_swingBurst[i] = ParticleSystemQuad::create("swingBurstEffect.plist");
		if (!_swingBurst[i]) continue;
		_swingBurst[i]->setPositionType(ParticleSystem::PositionType::GROUPED);
		_swingBurst[i]->setStartColor({1.f, 0.39215687f, 0.f, 1.f});
		_swingBurst[i]->setEndColor({1.f, 0.f, 0.f, 1.f});
		_swingBurst[i]->stopSystem();
		addFx(_swingBurst[i], BaseGameLayer::kPlayerParticleLocalZ, 1);
	}

	// Dash flame: animated fire trail (playerDash2_%03d frames). A child of the player node so it
	// rotates with the dash-direction alignment; drawn behind the cube. Hidden until dashing.
	m_dashFireSprite = Sprite::createWithSpriteFrameName("playerDash2_001.png");
	if (m_dashFireSprite)
	{
		m_dashFireSprite->setStretchEnabled(false);
		m_dashFireSprite->setVisible(false);
		m_dashFireSprite->setBlendFunc(BlendFunc::ADDITIVE);   // GD init :162528-162548: (770, 1)
		_artLayer->addChild(m_dashFireSprite, -1);
		if (auto fireOutline = Sprite::createWithSpriteFrameName("playerDash2_outline_001.png"))
		{
			// outline child: z 1, opacity 150, never tinted (normal blend)
			fireOutline->setStretchEnabled(false);
			fireOutline->setPosition(m_dashFireSprite->getContentSize() / 2.f);
			fireOutline->setOpacity(150);
			m_dashFireSprite->addChild(fireOutline, 1);
		}
	}

	// GD m_iconGlow (`player_%02d_glow_001`, init :162549-162556): z 2 in the dash-sprite container, added after the
	// flame so it draws over the flame and vehicle glow, under the icon and vehicle. Hidden until updatePlayerGlow.
	_iconGlow = Sprite::createWithSpriteFrameName(_cubeGlowFrame);
	if (!_iconGlow) _iconGlow = Sprite::create();
	_iconGlow->setStretchEnabled(false);
	_iconGlow->setVisible(false);
	_iconGlow->setName(_cubeGlowFrame);
	_artLayer->addChild(_iconGlow, -1);


	for (ax::ParticleSystemQuad* ps : {dragEffect1, dragEffect2, dragEffect3, shipDragEffect, landEffect1, landEffect2,
									   _ufoBurst, _robotBurst, dashParticle})
		if (ps)
			_particleDefaults.push_back({ps, ps->getStartSize(), ps->getStartSizeVar(), ps->getEndSize(), ps->getPosVar(),
										 ps->getEmitterMode() == ParticleSystem::Mode::GRAVITY ? ps->getSpeed() : 0.f,
										 ps->getEmitterMode() == ParticleSystem::Mode::GRAVITY ? ps->getSpeedVar() : 0.f});

	// Echo / ghost trail container: GD's GhostTrailEffect at object-layer z 0 (gd-re :3730), behind the player and its
	// particles; update() spawns a fading additive copy of the icon into it every ~0.05 s.
	if (fxPacked)
	{
		_ghostTrail = ax::Node::create();
		// GD toggleGhostEffect (:147123, Windows): each copy goes to the object layer at player z - 1 = 58
		// — in front of the player particles (39), just behind the player (59).
		fxLayer->addChild(_ghostTrail, BaseGameLayer::kGhostCopyLocalZ);
	}

	// scheduleUpdate();

	// PlayerObject::setOpacity (2.2081 :420967) sets every icon sprite to the player's opacity, so the death fade takes
	// the whole icon; axmol only passes opacity through cascading nodes.
	std::function<void(Node*)> cascade = [&](Node* n) {
		n->setCascadeOpacityEnabled(true);
		for (auto c : n->getChildren())
			cascade(c);
	};
	cascade(_artLayer);

	return true;
}

namespace
{
	struct ParticleResumeAccess : ax::ParticleSystem
	{
		static void resume(ax::ParticleSystem* p)
		{
			if (!p) return;
			auto* a = static_cast<ParticleResumeAccess*>(p);
			a->_isActive = true;
			a->_elapsed = 0.f;
			a->_paused = false;
		}
	};
}

// GameToolbox::strongColor (:43436): a colour with no 255 channel is scaled up so its max channel
// reaches 255, by at most 1.5x.
Color32 PlayerObject::strongColor(Color32 c)
{
	if (c.r == 255 || c.g == 255 || c.b == 255) return c;
	int mx = std::max<int>(c.r, std::max<int>(c.g, c.b));
	float k = mx > 0 ? 255.f / (float)mx : 1.5f;
	if (k > 1.5f) k = 1.5f;
	return Color32{(uint8_t)(unsigned)(c.r * k), (uint8_t)(unsigned)(c.g * k), (uint8_t)(unsigned)(c.b * k), 255};
}

// updateGlowColor (:146113-146214): +2122 = strong(colour 1, else colour 2 if 1 is black, else white),
// +2125 = strong(colour 2, else colour 1 if 2 is black, else white). Streak/fire/dash colours.
static bool isBlackColor(Color32 c) { return c.r == 0 && c.g == 0 && c.b == 0; }
Color32 PlayerObject::fireColor1()
{
	Color32 c = !isBlackColor(_baseMain) ? _baseMain : !isBlackColor(_baseSec) ? _baseSec : Color32{255, 255, 255, 255};
	return strongColor(c);
}
Color32 PlayerObject::fireColor2()
{
	Color32 c = !isBlackColor(_baseSec) ? _baseSec : !isBlackColor(_baseMain) ? _baseMain : Color32{255, 255, 255, 255};
	return strongColor(c);
}

// Player particle colours (updateGlowColor :146176-146210): ground drag, both land particles and UFO click particles start at fireColor1
// (alpha 1; end colours stay the plists'); dash particles go from fireColor2 alpha 1 to 0.5. Axmol colours are floats 0..1.
void PlayerObject::updatePlayerParticleColors()
{
	Color32 c1 = fireColor1(), c2 = fireColor2();
	ax::Color f1{c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f};
	if (dragEffect1) dragEffect1->setStartColor(f1);
	if (landEffect1) landEffect1->setStartColor(f1);
	if (landEffect2) landEffect2->setStartColor(f1);
	if (_ufoBurst)   // updateGlowColor :146199-146200: m_ufoClickParticles (+442) start AND end = fireColor1, alpha 1
	{
		_ufoBurst->setStartColor(f1);
		_ufoBurst->setEndColor(f1);
	}
	if (dashParticle)   // updateGlowColor (2.2081 :425509): +0xaba (gv 0062) picks colour 1 instead of 2
	{
		const Color32 cd = _switchDashFireColor ? c1 : c2;
		dashParticle->setStartColor({cd.r / 255.f, cd.g / 255.f, cd.b / 255.f, 1.f});
		dashParticle->setEndColor({cd.r / 255.f, cd.g / 255.f, cd.b / 255.f, 0.5f});
	}
}

void PlayerObject::setMainColor(Color32 col)
{
	_baseMain = col;
	applyMainColor(_flashTime >= 0.f ? _flashColor : col);
	// updateGlowColor (2.2081 0x39d430): the wave trail = the main sprite's colour, the secondary one with "Switch Wave
	// Trail Color" (gv 0096 -> +0x82a)
	if (_waveTrail && !_switchWaveTrailColor) _waveTrail->setColor(col);
	updatePlayerParticleColors();
	updateStreakColor();
	updateRobotSpiderColors();
}

void PlayerObject::applyMainColor(Color32 col)
{
	this->m_pMainSprite->setColor(col);
	this->m_pShipSprite->setColor(col);
	_ballSprite->setColor(col);
	if (_swingSprite) _swingSprite->setColor(col);
	_ufoSprite->setColor(col);
	if (_waveSprite) _waveSprite->setColor(col);
	_dispMain = col;
}

void PlayerObject::setSecondaryColor(Color32 col)
{
	_baseSec = col;
	applySecondaryColor(_flashTime >= 0.f ? _flashColor : col);
	if (_waveTrail && _switchWaveTrailColor) _waveTrail->setColor(col);
	updatePlayerParticleColors();
	updateStreakColor();
	updateRobotSpiderColors();
}

void PlayerObject::applySecondaryColor(Color32 col)
{
	this->m_pSecondarySprite->setColor(col);
	this->m_pShipSecondarySprite->setColor(col);
	_ballSecondarySprite->setColor(col);
	if (_swingSecondarySprite) _swingSecondarySprite->setColor(col);
	_ufoSecondarySprite->setColor(col);
	if (_waveSecondarySprite) _waveSecondarySprite->setColor(col);
	_dispSec = col;
}

Color32 PlayerObject::getMainColor() { return _baseMain; }

Color32 PlayerObject::getSecondaryColor() { return _baseSec; }

// flashPlayer(duration, hold, c1, c2): the icon jumps to the flash colour, holds it `hold` s, then lerps back over `duration` (consumer in
// update, :160955-160990: t = totalTime - start - hold; multipliedColorValue(flash, colour, t/duration)).
void PlayerObject::flashPlayer(float duration, float hold, Color32 color)
{
	_flashTime = 0.f;
	_flashDur = duration;
	_flashHold = hold;
	_flashColor = color;
	applyMainColor(color);
	applySecondaryColor(color);
	updateRobotSpiderColors();
}

void PlayerObject::cancelFlash()
{
	if (_flashTime < 0.f) return;
	_flashTime = -1.f;
	applyMainColor(_baseMain);
	applySecondaryColor(_baseSec);
}

void PlayerObject::updateFlash(float seconds)
{
	if (_flashTime < 0.f) return;
	_flashTime += seconds;
	const float t = _flashTime - _flashHold;
	if (t <= 0.f) return;
	if (t >= _flashDur)
	{
		_flashTime = -1.f;
		applyMainColor(_baseMain);
		applySecondaryColor(_baseSec);
	}
	else
	{
		const float f = t / _flashDur;
		auto lerp = [&](Color32 c) {
			return Color32{(uint8_t)(_flashColor.r + (c.r - _flashColor.r) * f),
						   (uint8_t)(_flashColor.g + (c.g - _flashColor.g) * f),
						   (uint8_t)(_flashColor.b + (c.b - _flashColor.b) * f), 255};
		};
		applyMainColor(lerp(_baseMain));
		applySecondaryColor(lerp(_baseSec));
	}
	updateRobotSpiderColors();
}

// PlayerObject::update particle block (gd-ida-decomp.cpp:161082). The trailing fire (+439) is started by
// toggleFly/BirdMode and stopped by resetPlayerIcon.
void PlayerObject::updateParticleActivation()
{
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (!flying)
	{
		// :161118: on while m_isOnGround2 (+2044), not mid level-flip, not locked (+2074), not hidden (+1483)
		// (2.2081 update 0x3897a0: and in platformer only above 2.5 across - a cube standing or creeping raises no dust)
		if (_isOnGround2 && !m_bIsDead && !_fxLevelFlipping && !_fxLocked && isVisible() &&
			!(m_bIsPlatformer && std::fabs(_platformerXVelocity) <= 2.5))
		{
			if (!_particles1Activated) ParticleResumeAccess::resume(dragEffect1);
			_particles1Activated = true;
			stopActionByTag(kGroundParticleOffTag);
		}
		else if (_particles1Activated && !getActionByTag(kGroundParticleOffTag))
		{
			auto a = Sequence::create(DelayTime::create(0.06f), CallFunc::create([this]() { deactivateParticle(); }), nullptr);
			a->setTag(kGroundParticleOffTag);   // GD tag 3
			runAction(a);
		}
		return;
	}
	if (_currentGamemode == PlayerGamemodeShip)
	{
		const bool on = _jumpBuffered && !m_bIsDead;
		if (on && !_particles3Activated) ParticleResumeAccess::resume(dragEffect3);
		else if (!on && _particles3Activated) dragEffect3->stopSystem();
		_particles3Activated = on;
	}
	// vehicle-ground sparks (:161330-161356): not the wave, m_isOnGround2 (+2044), yVel > -1 (< 1 upside
	// down), not locked (+2074) / hidden (+1483)
	bool ground = false;
	if (_currentGamemode != PlayerGamemodeWave && _isOnGround2 && !_fxLocked && isVisible())
		ground = m_bGravityFlipped ? m_dYVel < 1.0 : m_dYVel > -1.0;
	// 2.2081 update 0x38995a: in platformer the vehicle only scrapes while a direction is held (or a slope slides it)
	if (m_bIsPlatformer && !_holdingRight && !_holdingLeft && !_platformerMovingLeft && !_platformerMovingRight) ground = false;
	if (ground) { if (!shipDragEffect->isActive()) ParticleResumeAccess::resume(shipDragEffect); }
	else if (shipDragEffect->isActive()) shipDragEffect->stopSystem();
}

// deactivateParticle (:the ground drag stops only if it was running)
void PlayerObject::deactivateParticle()
{
	if (_particles1Activated) dragEffect1->stopSystem();
	_particles1Activated = false;
}

// resetPlayerIcon's particle part (:148102): leaving ship/UFO/wave/spider stops the trailing fire,
// the click burst and the vehicle-ground sparks, and restores the fire's orange -> red.
void PlayerObject::resetVehicleParticles()
{
	dragEffect2->stopSystem();
	dragEffect3->stopSystem();
	shipDragEffect->stopSystem();
	_particles2Activated = _particles3Activated = false;
	dragEffect2->setStartColor({1.f, 100 / 255.f, 0.f, 1.f});
	dragEffect2->setEndColor({1.f, 0.f, 0.f, 1.f});
}

// CCParticleSystem::loadScaledDefaults (:846625): sizes / posVar / speeds = plist values x scale.
void PlayerObject::loadScaledParticleDefaults(float scale)
{
	for (auto& d : _particleDefaults)
	{
		d.ps->setStartSize(d.startSize * scale);
		d.ps->setStartSizeVar(d.startSizeVar * scale);
		d.ps->setEndSize(d.endSize * scale);
		d.ps->setPosVar(d.posVar * scale);
		if (d.ps->getEmitterMode() == ParticleSystem::Mode::GRAVITY)
		{
			d.ps->setSpeed(d.speed * scale);
			d.ps->setSpeedVar(d.speedVar * scale);
		}
	}
}

// playBurstEffect (:145217): the UFO's jump burst - resume +442, stop it again after 0.12s (tag 7).
void PlayerObject::playBurstEffect()
{
	if (!_ufoBurst) return;
	ParticleResumeAccess::resume(_ufoBurst);
	stopActionByTag(kUfoBurstTag);
	auto a = Sequence::create(DelayTime::create(0.12f), CallFunc::create([this]() { _ufoBurst->stopSystem(); }), nullptr);
	a->setTag(kUfoBurstTag);   // GD tag 7
	runAction(a);
}

void PlayerObject::setIsDead(bool value)
{
	m_bIsDead = value;
	if (value) disableSwingFire();   // playerDestroyed :149958
}

void PlayerObject::setIsOnGround(bool value) { m_bOnGround = value; }

void PlayerObject::update(float dt)
{
	m_prevPos = getPosition();
	// IDA :161000: the platformer x velocity is clamped to +-1000 before the dead test
	if (m_bIsPlatformer) _platformerXVelocity = std::clamp(_platformerXVelocity, -1000.0, 1000.0);
	if (this->m_bIsDead) return;
	// (the clock is advanced by PlayLayer at the top of the tick, before the buttons)

	updateParticleActivation();
	_yOffsetLast = 0.f;   // :161027

	if (!this->m_bIsLocked)
	{
		float dtSlow = dt * 0.9f;

		// Dash orb ("hold orb"): you HOLD to keep dashing, so releasing ends the dash.

		this->updateJump(dtSlow);

		if (_stateForce > 0)   // IDA :161398 (scales by the MODIFIED dt)
		{
			float modeForceScale = 1.f;
			const auto m = _currentGamemode;
			if (m == PlayerGamemodeShip) modeForceScale = 0.47f;
			else if (m == PlayerGamemodeUFO) modeForceScale = 0.58f;
			else if (m == PlayerGamemodeSwing) modeForceScale = 0.4f;
			else if (m == PlayerGamemodeBall || m == PlayerGamemodeSpider) modeForceScale = 0.6f;
			else if (m == PlayerGamemodeRobot) modeForceScale = 0.9f;
			if (_vehicleSize != 1.f)
			{
				if (m == PlayerGamemodeShip) modeForceScale = 0.5875f;
				else if (m == PlayerGamemodeUFO) modeForceScale = 0.725f;
				else if (m == PlayerGamemodeSwing) modeForceScale = 0.61538464f;
			}
			const double dy = static_cast<double>(dtSlow * _stateForceVector.y * modeForceScale);
			m_dYVel = gdRoundVel(m_dYVel + dy);   // addToYVelocity -> setYVelocity
			if (dy != 0) _isAccelerating = true;
			if ((!m_bGravityFlipped && dy > 0) || (m_bGravityFlipped && dy < 0))
				_robotBoostTime = (dy / 12.94) * 1.5 + _robotBoostTime;   // accelerationOrSpeed
			// IDA :161413 (LABEL_48): in platformer a force block pushes along x too
			if (m_bIsPlatformer)
			{
				const float fx = _stateForceVector.x;
				_platformerXVelocity = _platformerXVelocity + static_cast<float>(fx * dtSlow);
				if (fx != 0.f) _affectedByForces = true;
				if (isInNormalMode() && !_isRotating && std::fabs(fx) > 0.1f) runNormalRotation(true, 1.f);
			}
		}

		// Dash movement is a RAIL, not a boost (decomp PlayerObject_update.cpp:47-55): vertical velocity forced to 0, then velY =
		// _dashSlope * velX (the normal scroll speed), a straight diagonal.
		bool isDashing = m_bIsDashing;
		if (isDashing) m_dYVel = gdRoundVel(0);

		double velY = (double)dtSlow * m_dYVel;
		// IDA :161043: in platformer the x velocity of this tick comes from updateMove, after the
		// vertical offset has been read
		if (m_bIsPlatformer)
		{
			updateMove(dtSlow);
			isDashing = m_bIsDashing;
		}
		double velX = m_bIsPlatformer ? _platformerXVelocity * dt
									  : (double)(float)((double)dt * m_dXVel * getPlayerSpeed());
		const double reverseDecayStep = velX * 0.02;

		if (isDashing && m_bIsPlatformer)
		{
			// the platformer dash flies along its own 2D velocity
			velX = dtSlow * _dashX;
			velY = _dashY * dtSlow;
			_platformerXVelocity = _dashX;
			m_dYVel = _dashY;
		}
		else if (isDashing) velY = _dashSlope * velX;
		else if (_currentGamemode == PlayerGamemodeWave)
		{
			// Wave rail: |velY| == |velX| (45 deg), x2 for the mini wave (~63 deg); sign = hold/gravity.
			// (decomp PlayerObject::update:56-61)
			velY = std::fabs(velX) * flipMod() * (_jumpBuffered ? 1 : -1);
			if (_vehicleSize != 1.f) velY = velY + velY;
		}

		_yOffsetLast = (float)velY;   // :161081, before the reverse / sideways handling
		// a reversed player travels toward -x (+ the reverse-sync acceleration), and a
		// sideways one (Rotate Gameplay) swaps the two offsets - the travel goes along y, gravity along x
		if (_isGoingLeft && !m_bIsPlatformer) velX = -velX;
		velX += _reverseAccel;
		ax::Vec2 velocity = _isSideways ? ax::Vec2{(float)velY, (float)velX} : ax::Vec2{(float)velX, (float)velY};

		setPosition({getPositionX() + velocity.x, getPositionY() + velocity.y});

		_reverseAccel = 0.0;
		if (_reverseSpeed != 0.0)
		{
			double step = std::fabs(_reverseSpeed);
			if (reverseDecayStep <= std::fabs(_reverseSpeed)) step = reverseDecayStep;
			if (_reverseSpeed <= 0.0) step = -step;
			_reverseAccel = step;
			_reverseSpeed -= step;
		}

		// Spin + trail while dashing (decomp calls updateDashAnimation() each dash frame, line 180).
		if (m_bIsDashing) updateDashAnimation(dt);
	}

	// GD updateJumpVariables at the end of PlayerObject::update: the press state the
	// coming collision pass may use for rings.
	updateJumpVariables();
	updateStateVariables();   // right after updateJumpVariables

	// IDA :161296: in platformer a dash orb with a Max Duration (590) ends the dash on its own,
	// measured on the player clock from startDashing (+1208)
	if (m_bIsPlatformer && m_bIsDashing && _dashRing)
	{
		const float maxDur = _dashRing->coldc()._maxDashDuration;
		if (maxDur > 0.f && _totalTime - _dashStartTime > maxDur)
		{
			stopDashing();
			_jumpBuffered = false;
		}
	}

	// Robot boost flame + the spider's post-teleport white flash.
	updateRobotFire();
	updateSwingFireParticles();
	updateFlash(dt / 60.f);

	// Trail upkeep runs every frame in every mode (gd-re update: pulse/cull/glue are not gated on
	// dart) so the 0.2s exit fade keeps culling + pulsing while the player is already a ship/cube.
	updateWaveTrail();

	// PlayerObject::update tail (2.2081 :424938): the ship fire takes the frame for m_totalTime every update
	if (_shipStreak)
	{
		const std::string tex = shipFireTexture(_shipStreakType, _totalTime);
		if (auto t = Director::getInstance()->getTextureCache()->addImage(tex); t && t != _shipStreak->getTexture())
			_shipStreak->setTexture(t);
	}

	if (this->getPositionX() >= 500 && !this->inPlayLayer) { this->m_bIsHolding = true; _jumpBuffered = true; }

	_touchedPadObject = nullptr;
}

// Ship fire frame at time t (GD 2.209 0x4e0c80): frame = (int)floorf(t / interval) % frames + 1
std::string PlayerObject::shipFireTexture(int type, double time)
{
	float interval = 0.03125f;
	int frames = 1;
	switch (type)
	{
	case 2: frames = 9; break;
	case 3: frames = 10; break;
	case 4: interval = 0.0416667f; frames = 6; break;
	case 5: interval = 0.05f; frames = 16; break;
	case 6: interval = 0.0416667f; frames = 5; break;
	}
	const int frame = (int)std::floor((float)time / interval) % frames + 1;
	return fmt::format("shipfire{:02d}_{:03d}.png", type, frame);
}

// GD 2.209 0x4e0e90 -> 0x4e0790 (togglePlayerScale / updateTimeMod): the ship fire's fade and stroke by fire type, speed
// (exact compares) and size; another speed leaves both 0, as GD's zero-initialised outputs.
void PlayerObject::updateShipStreakParams()
{
	if (!_shipStreak) return;
	const float sp = m_playerSpeed;
	int k = sp == 0.7f ? 0 : sp == 0.9f ? 1 : sp == 1.1f ? 2 : sp == 1.3f ? 3 : sp == 1.6f ? 4 : -1;
	float fade = 0.f, stroke = 0.f;
	if (k >= 0)
	{
		const float s = _vehicleSize == 1.f ? 1.f : 0.5f;
		static const float kStroke[5][5] = {{14, 16, 18, 20, 22}, {12, 14, 16, 18, 22}, {12, 14, 16, 18, 22},
											{12, 14, 15, 16, 17}, {12, 14, 15, 16, 18}};
		static const float kFade[5][5] = {{0.12f, 0.115f, 0.11f, 0.108f, 0.106f}, {0.15f, 0.148f, 0.146f, 0.144f, 0.142f},
										  {0.145f, 0.152f, 0.155f, 0.151f, 0.15f}, {0.15f, 0.15f, 0.15f, 0.15f, 0.15f},
										  {0.15f, 0.151f, 0.152f, 0.155f, 0.16f}};
		static const float kStrokeMul[5] = {1.f, 1.3f, 1.3f, 1.1f, 1.5f};
		static const float kFadeMul[5] = {0.6f, 0.9f, 0.7f, 0.6f, 0.6f};
		static const float kSpeedMul[5] = {1.3f, 1.2f, 1.1f, 1.05f, 1.f};
		const int t = std::clamp(_shipStreakType, 2, 6) - 2;
		stroke = s * kStroke[t][k];
		if (t != 0) stroke *= kStrokeMul[t];
		fade = s * kFade[t][k] * kFadeMul[t];
		fade *= kSpeedMul[k];
		stroke *= kSpeedMul[k];
	}
	_shipStreak->updateFade(fade);
	_shipStreak->setStroke(stroke);
}

void PlayerObject::updateEffectPositions()
{
	if (!dragEffect2 || !dragEffect3 || !dragEffect1 || !shipDragEffect || !m_pShipSprite || !_ufoSprite) return;
	// PlayerObject::setPosition (:143842-144215). Fire point (+439) = the vehicle sprite's position + (-12*size, -4) (UFO (0, -3)) through the
	// player's transform; the click burst (+440), UFO burst (+442) and dash particles (+444) all sit on it.
	{
		auto parent = dragEffect2->getParent();
		const bool ufo = _currentGamemode == PlayerGamemodeUFO;
		ax::Sprite* veh = ufo ? _ufoSprite : m_pShipSprite;
		Vec2 local = veh->getPosition() + (ufo ? Vec2(0.f, -3.f) : Vec2(-12.f * _vehicleSize, -4.f));
		// the gravity mirror is on the art layer (non-normal modes only): mirror the local offset here so the point is
		// right in every mode
		Vec2 firePt = parent ? parent->convertToNodeSpace(convertToWorldSpace(Vec2(local.x, local.y * flipMod()))) : getPosition() + local;
		dragEffect2->setPosition(firePt);
		dragEffect3->setPosition(firePt);
		if (_ufoBurst) _ufoBurst->setPosition(firePt);
		if (dashParticle) dashParticle->setPosition(firePt);
	}
	// ground drag (+438): (base - (10, 13)) * (rev, flip) * size, base (0,-2) for the robot; only moved
	// while on the ground (slope riding uses a separate rotated offset, not ported)
	if (_isOnGround2)   // setPosition :144141: only while m_isOnGround2 (+2044)
	{
		const float dragBaseY = _currentGamemode == PlayerGamemodeRobot ? -2.f : 0.f;
		dragEffect1->setPosition(this->getPosition() + Vec2{-10.f * _vehicleSize, flipMod() * (dragBaseY - 13.f) * _vehicleSize});
	}
	// vehicle-ground sparks (+441): player + (size, -15*size*flip), angle 110 (290 upside down: IDA :144172, PC 0x39ce35),
	// gravity (-350, -300*flip)
	shipDragEffect->setPosition(this->getPosition() + Vec2{_vehicleSize, -15.f * _vehicleSize * flipMod()});
	shipDragEffect->setAngle(m_bGravityFlipped ? 290.f : 110.f);
	shipDragEffect->setGravity(Vec2{-350.f, -300.f * flipMod()});

	if (motionStreak)
	{
		// GD PlayerObject::setPosition (ship :144203, UFO :144238, others :144266). No per-frame colour: the streak colour
		// comes from updateStreakColor (+2125) and the wave switch.
		auto toLayer = [&](Vec2 local) {
			auto parent = motionStreak->getParent();
			return parent ? parent->convertToNodeSpace(_artLayer->convertToWorldSpace(local)) : getPosition() + local;
		};
		Vec2 sp;
		if (_currentGamemode == PlayerGamemodeShip)
		{
			sp = dragEffect2->getPosition() + Vec2(4.f, 0.f);
			// setPosition (2.209 0x4f7a3d-0x4f7b49): the ship fire sits at the vehicle sprite's position + the type's offset (x mirrored going
			// left) in the art layer, mapped into the streak's parent: 2 (-8,-3), 3 (-8,-3.5), 4/5 (-14,-3), 6 (-14,-2.5)
			if (_shipStreak)
			{
				Vec2 off;
				switch (_shipStreakType)
				{
				case 2: off = {-8.f, -3.f}; break;
				case 3: off = {-8.f, -3.5f}; break;
				case 4: case 5: off = {-14.f, -3.f}; break;
				case 6: off = {-14.f, -2.5f}; break;
				}
				_shipStreak->setPosition(toLayer(m_pShipSprite->getPosition() + Vec2(off.x * reverseMod(), off.y)));
			}
		}
		else if (_currentGamemode == PlayerGamemodeUFO)
			sp = toLayer(_ufoSprite->getPosition());
		else
			sp = getPosition() + Vec2(-2.f * _vehicleSize, 0.f);
		motionStreak->setPosition(sp);
	}

	// HardStreak: the live head follows while armed; the node sits on the player
	if (_waveTrail)
	{
		if (_streakActive && _currentGamemode == PlayerGamemodeWave)
			_waveTrail->_currentPoint = getPosition();
		_waveTrail->setPosition(getPosition());
	}
}

// GhostTrailEffect::trailSnapshot (:59182), on its own schedule(0.05 s) (toggleGhostEffect PC
// 0x39ef4a-0x39ef7e) - independent of physics, so it also runs during the end-portal flight.
void PlayerObject::ghostSnapshot()
{
	// every 0.05 s a fading additive copy of the current icon is left behind (0.4 s fade, ~8 copies overlap)
	if (_ghostEnabled && !m_bIsDead && _ghostTrail)
	{
		{
			if (ax::Sprite* src = currentIconSprite())
			{
				auto g = Sprite::createWithSpriteFrame(src->getSpriteFrame());
				g->setStretchEnabled(false);
				// Robot/spider ghost the HEAD frame (the hidden icon holds robot_XX_01_001), raised to
				// where the head is: (0, 7 | 2 + head.y*0.4) through the player's transform (update :161237).
				Vec2 ghostPos = getPosition();
				if (GJRobotSprite* rs = activeRobotSprite())
				{
					ax::Sprite* head = rs->part(rs->headTag());
					float oy = (_currentGamemode == PlayerGamemodeRobot ? 7.f : 2.f) + (head ? head->getPositionY() * 0.4f : 0.f);
					Vec2 w1 = _artLayer->convertToWorldSpace(Vec2(0.f, oy)), w0 = _artLayer->convertToWorldSpace(Vec2(0.f, 0.f));
					ghostPos += _ghostTrail->convertToNodeSpace(w1) - _ghostTrail->convertToNodeSpace(w0);
				}
				g->setPosition(ghostPos);
				// trailSnapshot (:59182): the player's rotation only (no icon spin), scale = icon scale x
				// vehicle size, Y negated while upside down.
				g->setRotation(getRotation());
				g->setScaleX(src->getScaleX() * _vehicleSize);
				g->setScaleY(src->getScaleY() * _vehicleSize * (m_bGravityFlipped ? -1.f : 1.f));
				g->setFlippedX(src->isFlippedX());
				g->setFlippedY(src->isFlippedY());

				Color32 c = getMainColor();
				if (c.r == 0 && c.g == 0 && c.b == 0)
					g->setColor(Color32::black);                  // black icon: plain black, normal blend
				else
				{
					g->setColor(fireColor1());                   // +2122: strong primary colour
					g->setBlendFunc(GameToolbox::getBlending());  // additive
				}
				g->setOpacity(200);                              // after setColor: overrides alpha

				_ghostTrail->addChild(g);
				g->runAction(Sequence::create(FadeTo::create(0.4f, 0), RemoveSelf::create(), nullptr));   // CCFadeTo: from 200
				// GhostTrailEffect scale factor 0.6 != 1: each copy also shrinks to x0.6 (times the
				// vehicle size AGAIN, as GD does) over the same 0.4s (trailSnapshot :59244-59339).
				g->runAction(ScaleTo::create(0.4f, g->getScaleX() * 0.6f * _vehicleSize, g->getScaleY() * 0.6f * _vehicleSize));
			}
		}
	}

}

// The visible primary icon sprite for the current gamemode — what the echo trail snapshots.
ax::Sprite* PlayerObject::currentIconSprite()
{
	switch (_currentGamemode)
	{
	case PlayerGamemodeBall: return _ballSprite;
	case PlayerGamemodeSwing: return _swingSprite;
	case PlayerGamemodeWave: return _waveSprite;   // may be null — caller guards
	case PlayerGamemodeShip:
	case PlayerGamemodeUFO:
	case PlayerGamemodeCube:
	case PlayerGamemodeRobot:
	case PlayerGamemodeSpider:                     // the hidden icon holds the head frame (toggleRobotMode)
	default:                 return m_pMainSprite; // the icon (riding the ship/ufo in those modes)
	}
}

// GD's Ghost-trail triggers toggle the echo: object id 32 enables, id 33 disables (EffectGameObject::
// triggerActivated). Disabling clears the live copies so it stops cleanly.
void PlayerObject::enableGhostTrail(bool on)
{
	toggleGhostEffect(on ? GhostType::Enabled : GhostType::Disabled);
}

void PlayerObject::toggleGhostEffect(GhostType type)
{
	// toggleGhostEffect (:147123): enable schedules the 0.05 s snapshot; disable stops it and lets the
	// live copies finish their 0.4 s fade (GhostTrailEffect::stopTrail :59356)
	const bool on = type == GhostType::Enabled;
	_ghostEnabled = on;
	if (on)
	{
		if (!isScheduled("ghost_trail")) schedule([this](float) { ghostSnapshot(); }, 0.05f, "ghost_trail");
	}
	else
		unschedule("ghost_trail");
}

static float slerp2D(float startAngle, float endAngle, float t);

// PlayerObject::updateShipRotation (2.2091 0x4eefa0), per tick: the flyer slerps toward the angle of its travel since the
// last tick's end (+2024). UFO: -0.4x the angle, clamped past +-0.1 rad; wave interp 0.25 (mini 0.4); ship 0.15.
void PlayerObject::updateShipRotation(float dt)
{
	if (_onSlope || m_bIsDashing) return;
	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isDart = _currentGamemode == PlayerGamemodeWave;
	const bool plat = m_bIsPlatformer;
	const bool v5 = isFlyingMode() && _isGoingLeft;
	float dx = getPositionX() - _shipRotRef.x;
	float dy = getPositionY() - _shipRotRef.y;
	if (_isSideways) std::swap(dx, dy);
	else dy = -dy;
	if (v5) dx = std::fabs(dx);
	// (a platformer ship / ufo turns even standing still)
	if (dt * 1.2f > dx * dx + dy * dy && (!plat || (!isShip && !isBird))) return;
	const float from = getRotation() * 0.017453292f;
	float to = std::atan2(dy, dx);
	float interp = 0.07f;
	const bool carried = _collidingBetweenSteps;   // a carried flyer levels out, 4x slower
	if (carried) to = 0.f;
	if (v5) to = -to;
	if (isBird)
	{
		const bool match = _isGoingLeft == m_bGravityFlipped;
		const float v15 = match ? -0.1f : 0.1f;
		if (match) to = std::max(to * -0.4f, v15);
		else to = std::min(to * -0.4f, v15);
		// IDA :144673: a platformer ufo levels out unless it is moving sideways in the air
		if (plat && (std::fabs(_platformerXVelocity) <= 0.5 || _isOnGround2)) to = 0.f;
	}
	else if (isDart)
		interp = _vehicleSize == 1.f ? 0.25f : 0.4f;
	else if (!plat || !isShip)
		interp = 0.15f;
	else
	{
		// IDA :144696: the platformer ship (the jetpack) tilts a fixed 30 degrees into the direction held, and on to
		// 45 once it is there; level with nothing held
		if (!_holdingLeft && !_holdingRight && !_platformerMovingLeft && !_platformerMovingRight)
		{
			interp = 0.06f;
			to = 0.f;
		}
		else
		{
			const float v14 = m_bGravityFlipped == _isSideways ? 1.f : -1.f;
			const float v17 = reverseMod() * v14;
			to = static_cast<float>(v17 * 0.5236);
			if (std::fabs(static_cast<float>(v17 * 0.5236)) - std::fabs(from) < 0.100000001)
			{
				to = static_cast<float>(v17 * 0.7854);
				interp = 0.015f;
			}
		}
	}
	if (carried) interp *= 0.25f;
	setRotation(slerp2D(from, to, std::min(dt * interp, dt)) * 57.29578f);
}

// Per-frame HardStreak upkeep (gd-re PlayerObject::update / updateEffects): feed the head point + music pulse, glue the node to the player,
// cull offscreen points. The geometry is rebuilt by HardStreak::updateStroke on the node's own scheduler.
void PlayerObject::updateWaveTrail()
{
	if (!_waveTrail) return;

	// m_pulseSize = (audioScale - 0.1) * 2.1 + 0.4 (gd-re 238 / gd-decomps update:120).
	float audioScale = 0.1f;
	if (PlayLayer* pl = dynamic_cast<PlayLayer*>(getPlayLayer())) audioScale = pl->getAudioScale();
	_waveTrail->_pulseSize = (audioScale - 0.1f) * 2.1f + 0.4f;

	// (the live head + node position are set from setPosition - updateEffectPositions)

	// Cull points that scrolled off the left screen edge (gd-re 240-244).
	if (PlayLayer* pl = dynamic_cast<PlayLayer*>(getPlayLayer()))
		_waveTrail->clearBehindXPos(pl->getCameraLeftX());
}

// Commit a trail corner at the player's position. GD gates this in placeStreakPoint (m_isDart && !m_isLocked && m_fadeOutStreak) and calls it
// from push/releaseButton, gravity flips, mini toggles, teleports and wave-portal entry: corners only, never per frame.
void PlayerObject::placeStreakPoint()
{
	if (_waveTrail && _currentGamemode == PlayerGamemodeWave && !m_bIsLocked && _streakActive)
		_waveTrail->addPoint(getPosition());
	_justPlacedStreak = false;   // :148187, whether or not a point was placed
}

// GD activateStreak (dart branch): arm the streak, reset any fade, head at the player.
void PlayerObject::activateWaveStreak()
{
	if (!_waveTrail) return;
	_streakActive = true;
	_waveTrail->_currentPoint = getPosition();
	_waveTrail->stopAllActions();
	_waveTrail->setOpacity(255);
	_waveTrail->resumeStroke();
}

// GD deactivateStreak: fade the trail out over 0.2s, then stop stroking (tag 8 = fadeOutStreak2).
void PlayerObject::deactivateWaveStreak()
{
	if (!_waveTrail) return;
	if (!_streakActive) return;
	_streakActive = false;
	fadeOutWaveTrail(0.2f);
}

// fadeOutStreak2 (:147733, PC 0x3a0190): unless a fade (tag 8) already runs, FadeOut(t) then stopStroke.
void PlayerObject::fadeOutWaveTrail(float t)
{
	fadeOutStreak2(t);
}

void PlayerObject::fadeOutStreak2(float t)
{
	if (!_waveTrail || _waveTrail->getActionByTag(8)) return;
	auto fade = Sequence::create(FadeOut::create(t), CallFunc::create([this]() { _waveTrail->stopStroke(); }), nullptr);
	fade->setTag(8);
	_waveTrail->runAction(fade);
}

// PlayerObject::createFadeOutDartStreak (:143417, PC 0x398660): a copy of the wave trail left behind,
// fading over 0.5 s, then removed.
void PlayerObject::createFadeOutDartStreak()
{
	if (!_waveTrail) return;
	if (HardStreak* dup = _waveTrail->createDuplicate())
		dup->runAction(Sequence::create(FadeTo::create(0.5f, 0), RemoveSelf::create(), nullptr));
}

// PlayerObject::lockPlayer (:159588, PC 0x39f2d0) at the end portal: a dart commits a corner and fades
// its trail over 0.4 s (the armed flag stays); the regular streak keeps stroking along the end flight.
void PlayerObject::lockPlayerStreaks()
{
	const bool wave = _currentGamemode == PlayerGamemodeWave;
	// :159592 placeStreakPoint (before +2074). OpenDash's releaseButton places the same corner when the
	// button is held, so place it here only otherwise (a duplicate vertex would be a zero-length segment).
	if (wave && !_jumpBuffered) placeStreakPoint();
	_fxLocked = true;               // lockPlayer :159595 (+2074)
	releaseButton();                // :159597 releaseButton(1)
	// deactivateParticle (:159598) + m_isOnGround2 = 0 (:159599): PlayerObject::update does not run for a locked player, so stop the click
	// burst / ground sparks here (their update gate is exactly "not locked").
	deactivateParticle();
	if (_particles3Activated && dragEffect3) dragEffect3->stopSystem();
	_particles3Activated = false;
	if (shipDragEffect && shipDragEffect->isActive()) shipDragEffect->stopSystem();
	_isOnGround2 = false;
	if (wave) fadeOutWaveTrail(0.4f);
}

// The end flights' vehicle part (2.2091 playEndAnimationToPos 0x50a527 / playPlatformerEndAnimationToPos 0x50ae17,
// inlined): the spider (+0x9c6) tweens to "fall_loop" over 0.4 s. 2.2091 tests the spider (2.206 tested the robot).
void PlayerObject::playingEndEffect()
{
	if (_currentGamemode == PlayerGamemodeSpider && _spiderSprite)
		_spiderSprite->tweenToAnimation("fall_loop", 0.4f);
}

// PlayerObject::stopParticles (2.2091 0x4e9ae0): the ground drag (+0x8c0) only when it runs (+0x7ee), then +0x8c8 / +0x8d0
// (dragEffect2 / 3), +0x8d8 (the vehicle-ground sparks) and +0x8e8 (the robot burst)
void PlayerObject::stopParticles()
{
	if (_particles1Activated && dragEffect1) dragEffect1->stopSystem();
	_particles1Activated = false;
	for (ax::ParticleSystemQuad* ps : {dragEffect2, dragEffect3, shipDragEffect, _robotBurst})
		if (ps) ps->stopSystem();
}

// PlayerObject::playCompleteEffect(noEffects, instant) (2.2091 0x4e2420), from levelComplete for both players in a
// platformer or an End-trigger ending. GD's no-op setSpeed(getSpeed()) is left out: axmol asserts on it.
void PlayerObject::playCompleteEffect(bool noEffects, bool instant)
{
	if (_currentGamemode == PlayerGamemodeWave) fadeOutStreak2(0.2f);
	stopDashing();
	stopParticles();
	if (_robotFire) { _robotFire->stopAllActions(); _robotFire->setVisible(false); }
	toggleGhostEffect(GhostType::Disabled);
	disableSwingFire();
	if (!instant)
	{
		auto fade = FadeTo::create(0.1f, 0);
		fade->setTag(4);
		runAction(fade);
	}
	else setOpacity(0);
	if (noEffects) return;

	auto bgl = BaseGameLayer::getInstance();
	ax::Node* layer = (bgl && bgl->objectLayer()) ? bgl->objectLayer() : static_cast<ax::Node*>(gameLayer);   // +0xc30
	if (!layer) return;
	const bool packed = bgl && layer == bgl->objectLayer();
	auto z = [&](int gdZ) { return packed ? BaseGameLayer::packGdZ(gdZ, 0, 0) : gdZ; };
	const Color32 c1 = fireColor1(), c2 = fireColor2();
	const Vec2 pos = getPosition();
	if (auto ps = ParticleSystemQuad::create("explodeEffectVortex.plist"))
	{
		ps->setPositionType(ParticleSystem::PositionType::GROUPED);
		layer->addChild(ps, z(99));
		ps->setAutoRemoveOnFinish(true);
		ps->setPosition(pos);
		ps->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		ps->setEndColor({0.f, 0.f, 1.f, 1.f});
		ps->setBlendAdditive(true);
		ps->setStartColorVar({0.f, 0.f, 0.f, 1.f});
		ps->setEndColorVar({0.f, 0.f, 0.f, 1.f});
		ps->setLife(ps->getLife() * 3.f);
		ps->setPosVar(ps->getPosVar() * 1.2f);
		ps->setStartSize(ps->getStartSize() * 0.8f);
		ps->setEndSize(ps->getEndSize() * 0.4f);
		ps->resetSystem();
	}
	// (the first wave goes to getParent() - the object layer for a player in a level, as the parent layer)
	ax::Node* parent = getParent() ? getParent() : layer;
	auto wave = [&](float r0, float r1, float dur, Color32 c, float opacityMod, ax::Node* into, int gdZ) {
		if (auto cw = CircleWave::create(dur, Color32{c.r, c.g, c.b, 255}, r0, r1, false, true, 2.f, true))
		{
			cw->_opacityMod = opacityMod;
			cw->setPosition(pos);
			into->addChild(cw, into == layer ? z(gdZ) : gdZ);
		}
	};
	wave(20.f, 80.f, 0.72f, c1, 1.f, parent, 99);
	wave(30.f, 50.f, 0.84f, c2, 0.8f, layer, 1000);
	wave(30.f, 20.f, 0.96f, c1, 0.8f, layer, 1000);
}

// PlayerObject::toggleVisibility (:148205). setVisible (:140444) keeps a hidden player invisible whatever tries to
// show it.
void PlayerObject::setVisible(bool visible)
{
	GameObject::setVisible(visible && !_playerHidden);
}

void PlayerObject::toggleVisibility(bool on)
{
	if (_playerHidden == !on) return;   // :148213: only a change does anything
	if (!on) stopActionByTag(kSpawnBlinkTag);   // :148210: cancels playSpawnEffect's Show + Blink (GD tag 11)
	_playerHidden = !on;   // +0x72b - set BEFORE setVisible, which reads it (setVisible :140444)
	setVisible(on);
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (on)
	{
		if (flying)
		{
			resetStreak();
			activateStreak();
			if (dragEffect2 && _currentGamemode != PlayerGamemodeWave) dragEffect2->resetSystem();
			if (_currentGamemode == PlayerGamemodeWave) placeStreakPoint();
			// 2.2081 :424108: a (non-platformer) ship shows its ship fire again
			if (_currentGamemode == PlayerGamemodeShip && !m_bIsPlatformer && _shipStreak) _shipStreak->setVisible(true);
		}
		else if (_streakAlwaysOn)
		{
			resetStreak();
			activateStreak();
		}
	}
	else
	{
		deactivateStreak(true);
		if (_shipStreak) _shipStreak->setVisible(false);   // :424082
		for (ax::ParticleSystemQuad* ps : {dragEffect1, dragEffect2, dragEffect3, shipDragEffect, landEffect1, landEffect2, _ufoBurst})
			if (ps) ps->stopSystem();
	}
}

void PlayerObject::spawnPortalCircle(ax::Color32 color, float radius)
{
	if (GameManager::getInstance()->_performanceMode) return;   // spawn*Circle (:140867/:143103/:143161/:143244/:143321): not in Low Detail
	// GD PlayerObject::spawnPortalCircle (:143166): CCCircleWave::create(radius, 5.0, 0.3, fadeInOut=1), a filled
	// circle collapsing radius -> 5, in the object layer at z 0
	CircleWave* circle = CircleWave::create(0.3f, color, radius, 5.f, true, true);
	if (!circle) return;
	circle->setPosition(getPortalP());
	if (getPortalObject()) circle->followNode(getPortalObject());   // followObject(portal +2116)

	auto bgl = BaseGameLayer::getInstance();
	if (bgl && bgl->objectLayer())
		bgl->objectLayer()->addChild(circle, BaseGameLayer::kTrailLocalZ);
	else
		BaseGameLayer::addWorldChildTo(gameLayer, circle, 0);
}

// resetStreak (:145170-145200): unless the level is flipping, the regular streak is reset at the player + (-5, 0), the wave HardStreak
// at the player at full opacity (any fade killed).
void PlayerObject::resetStreak()
{
	if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer()); pl && pl->isFlipping()) return;
	if (motionStreak)
	{
		motionStreak->reset();
		motionStreak->setPosition(getPosition() + ax::Vec2(-5.f, 0.f));
	}
	if (_waveTrail)
	{
		_waveTrail->reset();
		_waveTrail->setOpacity(255);
		_waveTrail->stopAllActions();
		_waveTrail->setPosition(getPosition());
	}
}

// PlayerObject::playerTeleported (:148807): off the ground (+2044), the +2076 point cleared, and a
// streak corner.
void PlayerObject::playerTeleported()
{
	_isOnGround2 = false;
	placeStreakPoint();
}

// PlayerObject::updatePlayerForce (:147384): sets (or adds to) the y velocity and marks the player
// accelerating (+1858); in platformer (+2336) the x half sets the x velocity (+2216) and +2372.
void PlayerObject::updatePlayerForce(ax::Vec2 force, bool additive)
{
	_isAccelerating = true;
	m_dYVel = additive ? m_dYVel + force.y : (double)force.y;
	if (m_bIsPlatformer)   // IDA :147391
	{
		_platformerXVelocity = additive ? _platformerXVelocity + force.x : (double)force.x;
		_affectedByForces = true;
	}
}

// PlayerObject::updateStaticForce (:147416): the velocity becomes `force`
// along the exit angle; force 0 without "additive" just stops the player.
void PlayerObject::updateStaticForce(float angleDeg, float force, bool additive)
{
	if (force == 0.f && !additive)
	{
		_isAccelerating = false;
		m_dYVel = 0.0;
		if (m_bIsPlatformer) { _platformerXVelocity = 0.0; _affectedByForces = false; }   // IDA :147449
		return;
	}
	const float a = angleDeg * 0.017453f;
	ax::Vec2 v{std::cos(a), std::sin(a)};
	const float len = std::sqrt(v.x * v.x + v.y * v.y);
	if (len <= 0.f) return;
	v.x *= force / len;
	v.y *= force / len;
	if (_isSideways) std::swap(v.x, v.y);   // IDA :147436 (+1971)
	updatePlayerForce(v, additive);
}

// redirectPlayerForce (:147472): the velocity is turned onto the exit angle by the shortest rotation (convertToClosestDirection :428041),
// scaled by `mod` and clamped to [min, max] (min with a zero velocity = min along the angle).
void PlayerObject::redirectPlayerForce(float angleDeg, float mod, float minV, float maxV)
{
	const float target = angleDeg * 0.017453f;
	float x = (float)_platformerXVelocity, y = (float)m_dYVel;   // IDA :147494: (+2216, +1936)
	float d = target - std::atan2(y, x);
	const float pi = 3.1416f;
	if (d < -pi) d = d + std::ceil(std::floor(std::fabs(d) / pi) * 0.5f) * (pi + pi);
	else if (d > pi) d = d - std::ceil(std::floor(std::fabs(d) / pi) * 0.5f) * (pi + pi);
	if (d != 0.f)
	{
		const float c = std::cos(d), sn = std::sin(d);
		const float nx = x * c - y * sn, ny = x * sn + y * c;
		x = nx; y = ny;
	}
	x *= mod; y *= mod;
	const float len = std::sqrt(x * x + y * y);
	if (maxV > 0.f && len > maxV) { x *= maxV / len; y *= maxV / len; }
	else if (minV > 0.f && len < minV)
	{
		if (len == 0.f) { x = minV * std::cos(target); y = minV * std::sin(target); }
		else { x *= minV / len; y *= minV / len; }
	}
	if (_isSideways) std::swap(x, y);   // IDA :147530 (+1971)
	updatePlayerForce(ax::Vec2(x, y), false);
}

// GD PlayerObject::playBumpEffect (gd-ida-decomp.cpp:147258). Non-spider pads are gated by key 116 (:147693), the
// spider pad (bumpPlayer :157064) is not.
void PlayerObject::playBumpEffect(int padType, GameObject* pad)
{
	if (GameManager::getInstance()->_performanceMode) return;   // playBumpEffect (:147276): not in Low Detail
	ax::Color32 c;
	switch (padType)
	{
	case kGameObjectTypeGravityPad:  c = {0, 255, 255, 255};  break;
	case kGameObjectTypeSpiderPad:   c = {255, 50, 255, 255}; break;
	case kGameObjectTypePinkJumpPad: c = {255, 0, 255, 255};  break;
	default:                         c = {255, 200, 0, 255};  break;   // yellow + red
	}
	const float r0 = _vehicleSize != 1.f ? 10.f : (padType == kGameObjectTypeRedJumpPad ? 12.f : 10.f);
	CircleWave* cw = CircleWave::create(0.25f, c, r0, 40.f, false, true);
	if (!cw) return;
	cw->setPosition(pad ? pad->getPosition() : getPortalP());
	if (pad) cw->followNode(pad);
	auto bgl = BaseGameLayer::getInstance();
	if (bgl && bgl->objectLayer())
		bgl->objectLayer()->addChild(cw, BaseGameLayer::kTrailLocalZ);
	else if (gameLayer)
		BaseGameLayer::addWorldChildTo(gameLayer, cw, 0);
}

// deactivateStreak (:147767): stops the regular streak and fades the wave trail (one shared m_fadeOutStreak flag).
// activateStreak (:147620, 0x3a0090): resumes the regular streak and, as a dart, re-arms the wave trail.
void PlayerObject::deactivateStreak(bool force)
{
	if (motionStreak && (!_streakAlwaysOn || force)) motionStreak->stopStroke();   // +1817 always-on streaks
	deactivateWaveStreak();
}

// GD 2.209 0x4fad40: "Disable Wave Trail" (gv 0197) as a dart, "Disable Player Trail" (gv 0196) otherwise - the
// latter covers every mode but the wave, orb and pad streaks included
bool PlayerObject::trailDisabled()
{
	return GameManager::getInstance()->getGameVariable(_currentGamemode == PlayerGamemodeWave ? "0197" : "0196");
}

// GD 2.209 0x4fadf0, run for both players by PlayLayer::resume: an option turned on in the pause menu stops the
// regular streak and fades the armed one out (0.2 s with effects, as deactivateStreak)
void PlayerObject::applyTrailDisable()
{
	if (!trailDisabled()) return;
	if (motionStreak) motionStreak->stopStroke();
	deactivateWaveStreak();
	_streakActive = false;
}

void PlayerObject::activateStreak()
{
	// 2.209 0x4fab40 gates: not while the level flips, not while hidden (+0x733, toggleVisibility(false))
	if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer()); pl && pl->isFlipping()) return;
	if (_playerHidden) return;
	// then the 2.209 trail options: the regular streak stops and the armed flag fades it out instead
	if (trailDisabled())
	{
		if (motionStreak) motionStreak->stopStroke();
		deactivateWaveStreak();
		_streakActive = false;
		return;
	}
	if (motionStreak) motionStreak->resumeStroke();
	if (_currentGamemode == PlayerGamemodeWave) activateWaveStreak();
	else _streakActive = true;
}

// The regular streak's colour = +2125 (strong colour 2, updateGlowColor :146113-146214 /
// resetPlayerIcon); the wave sets white (black for a black primary) while it is active.
void PlayerObject::updateStreakColor()
{
	if (!motionStreak) return;
	if (_currentGamemode == PlayerGamemodeWave)
		motionStreak->setColor(isBlackColor(_baseMain) ? Color32{0, 0, 0, 255} : Color32{255, 255, 255, 255});
	else
		motionStreak->setColor(_streakNeverTint ? Color32{255, 255, 255, 255} : fireColor2());   // +1816
}

void PlayerObject::propellPlayer(double force)
{
	// GD propellPlayer: boosted, off the ground, vy = flip*mod*16*size
	// (0.6x for ball/spider, applied directly).
	m_isRising = true;
	_shouldTryPlacingCheckpoint = true;   // :147686
	m_bOnGround = false;
	_isOnGround2 = false;
	_onSlope = false;
	_wasOnSlope = false;
	m_dYVel = gdRoundVel(static_cast<double>(flipMod() * static_cast<float>(force) * 16.f * (_vehicleSize == 1.f ? 1.f : 0.8f)));
	if (_currentGamemode == PlayerGamemodeBall || _currentGamemode == PlayerGamemodeSpider || _currentGamemode == PlayerGamemodeSwing)
		m_dYVel *= 0.6;
	// GD bumpPlayer: a pad sets touchedPad (unless the level's Fix Robot Jump), ending the robot boost.
	if (m_bIsPlatformer || !_fixRobotJump) _robotBoostKilled = true;
	if (_currentGamemode == PlayerGamemodeRobot && _robotSprite) _robotSprite->runAnimation("jump_start");
	else if (_currentGamemode == PlayerGamemodeSpider && _spiderSprite) _spiderSprite->runAnimation("fall_loop");
	_robotFallAnimArmed = false;

	runRotateAction();
	setLastGroundPos(getPosition());

	activateStreak();
}

void PlayerObject::setTouchedRing(GameObject* obj) { _touchedRingObject = obj; }

void PlayerObject::startDashing(GameObject* ring, bool gravityRing)
{
	// GD startDashing returns at once while already dashing (IDA :148504):
	// a dash orb passed mid-dash changes nothing (angle, ring, Max Duration window all stay).
	if (m_bIsDashing) return;
	const bool wasDashing = false;
	m_bIsDashing = true;
	_dashRing = ring;
	_dashArtTime = _totalTime;
	_dashElapsed = 0.f;  // restart the per-orb Max Duration timer (each orb = a fresh window)
	_lastLandTime = 0.0;   // +2048 (IDA :148513)
	_dashStartTime = _totalTime;   // +1208 (IDA :148536)
	if (m_bIsPlatformer && isInNormalMode()) stopPlatformerJumpAnimation();   // IDA :148587

	// Dash burst (startDashing :148717-148775): no ring circle wave but a one-shot additive "playerDash2_boom2" at the orb, scale 1.2, rotated to the
	// dash angle, 9 frames @ 0.05 s, Delay 0.2 + FadeOut 0.3, tinted over 0.3 s green (magenta: gravity orb). Needs the ring and !key 116.
	const bool dashFx = !wasDashing && ring && !ring->_noEffects;
	// The dash angle v6 (2.2081 startDashing 0x395910): ring rotation (+180 flip-X), negated, wrapped to (-180,180],
	// mirrored past +-90 and clamped to +-70 (upside-down frame when flipped). The boom is rotated to -v6 (:148731).
	float dashAngle = 0.f;
	if (m_bIsPlatformer && ring)
	{
		// 2.2081 startDashing platformer branch (0x395c28): along the ring's own angle at dashSpeed * 5.77, wrapped into
		// (-180, 180] (+180 for a flip-X ring, and again when its rotationX / rotationY differ by more than 179).
		float v9 = ring->gdRotation();
		if (ring->getScaleX() < 0.f) v9 = v9 + 180.f;
		if (std::fabs(ring->getRotationSkewX() - ring->getRotationSkewY()) > 179.f) v9 = v9 + 180.f;
		float a = std::fmod(-v9, 360.f);
		if (a > 180.f) a += -360.f;
		else if (a < -180.f) a += 360.f;
		const float r = a * 0.01745329238f;
		float vx = std::cos(r) * (ring->coldc()._dashSpeed * 5.77f), vy = std::sin(r) * (ring->coldc()._dashSpeed * 5.77f);
		if (_isSideways) std::swap(vx, vy);
		_dashX = vx;
		_dashY = vy;
		if (vx < 0.f) doReversePlayer(true);
		else if (vx > 0.f) doReversePlayer(false);
		dashAngle = a;
		stopRotation();
		_dashNodeRotation = static_cast<float>(static_cast<double>(_isSideways ? 90 : 0) - static_cast<double>(a)) + (_isGoingLeft ? 180.f : 0.f);
		setRotation(_dashNodeRotation);
	}
	else
	{
		auto norm = [](float v) { if (v > 180.f) v += -360.f; else if (v < -180.f) v += 360.f; return v; };
		// the ring's authored rotation (its visual spin is not physics). 2.2091 startDashing 0x4f3c71-0x4f3e00: the frame
		// offset is -90 sideways (+0x9cb), +180 going left (+0x9ca), not upside down (+0x9c7)
		float v9 = ring->gdRotation() + (ring->getScaleX() < 0.f ? 180.f : 0.f);
		if (std::fabs(ring->getRotationSkewX() - ring->getRotationSkewY()) > 179.f) v9 = v9 + 180.f;
		float a = norm(std::fmod(-v9, 360.f));
		float off = _isSideways ? -90.f : 0.f;
		if (_isGoingLeft) off = off + 180.f;
		if (off != 0.f) a = norm(a + off);
		if (std::fabs(a) > 90.f) a = norm((a > 0.f ? 180.f : -180.f) - a);
		if (a > 70.f || a < -70.f)
		{
			if (a > 0.f) a = a < 180.f ? 70.f : -70.f;
			else a = a > -180.f ? -70.f : 70.f;
		}
		if (off != 0.f) a = norm(a - off);
		dashAngle = a;
		// the dash stops the spin; updateDashArt (2.2091 0x4f442a-0x4f4470, from startDashing) turns the player to (sideways ? 90 : 0) - angle
		// in double, +180 going left in float; updateRotation returns while dashing, so it holds
		stopRotation();
		_dashNodeRotation = static_cast<float>(static_cast<double>(_isSideways ? 90 : 0) - static_cast<double>(a)) + (_isGoingLeft ? 180.f : 0.f);
		setRotation(_dashNodeRotation);
	}
	if (!wasDashing) _dashAngle = dashAngle;
	if (auto boom = dashFx ? Sprite::createWithSpriteFrameName("playerDash2_boom2_001.png") : nullptr)
	{
		boom->setBlendFunc(BlendFunc::ADDITIVE);
		boom->setScale(1.2f);
		boom->setRotation(-dashAngle);
		boom->setPosition(ring->getPosition());

		auto cache = SpriteFrameCache::getInstance();
		Vector<SpriteFrame*> frames;
		for (int i = 1; i <= 9; i++)
			if (auto f = cache->getSpriteFrameByName(fmt::format("playerDash2_boom2_{:03d}.png", i)))
				frames.pushBack(f);

		// GD runs three concurrent actions (startDashing :148755-148775): the animate (removes the node at its end),
		// Delay(0.2) + FadeOut(0.3), and the tint
		if (auto anim = Animation::createWithSpriteFrames(frames, 0.05f))
			boom->runAction(Sequence::create(Animate::create(anim), RemoveSelf::create(), nullptr));
		boom->runAction(Sequence::create(DelayTime::create(0.2f), FadeOut::create(0.3f), nullptr));

		Color32 tint = gravityRing ? Color32{255, 0, 255} : Color32{0, 255, 0};
		boom->runAction(TintTo::create(0.3f, tint.r, tint.g, tint.b));

		// GD parents the boom to the object layer at z 40 (:148723-148726): above the player particles, behind the player
		auto bglBoom = BaseGameLayer::getInstance();
		if (bglBoom && bglBoom->objectLayer())
			bglBoom->objectLayer()->addChild(boom, BaseGameLayer::kPlayerFx40LocalZ);
		else
			BaseGameLayer::addWorldChildTo(gameLayer, boom, 40);
	}

	// Rail gradient (2.2091 startDashing 0x4f3e40-0x4f3f12): ccpForAngle(angle * 0.01745329238f), swapped when sideways, then y / fabs(x)
	// in float; velY = dashSlope * velX. The platformer dash has its own 2D velocity.
	if (!m_bIsPlatformer)
	{
		const float r = dashAngle * 0.01745329238f;
		float vx = std::cos(r), vy = std::sin(r);
		if (_isSideways) std::swap(vx, vy);
		_dashSlope = vy / std::fabs(vx);
	}
	_dashGravity = gravityRing;

	// Rail RELATIVE to the player's current position — do NOT teleport the player onto the orb.
	m_dYVel = gdRoundVel(0);
	m_isRising = false;
	setIsOnGround(false);

	// Kill any in-flight rotation action (jump rotate tag 0, 90-degree snap tag 1, ball spin tag 3) so it can't
	// override the dash-angle alignment
	stopActionByTag(0);
	stopActionByTag(1);
	stopActionByTag(3);

	if (!wasDashing)
	{
		// startDashing :148588-148589: the streak is turned OFF for a dash (except the wave's).
		if (_currentGamemode != PlayerGamemodeWave) deactivateStreak();

		// startDashing (2.2081 0x395910): the fire is shown, then updateDashArt places it for the mode and starts the
		// cube/ball icon spin; the pop-in below scales from the placement it left
		if (m_dashFireSprite) m_dashFireSprite->setVisible(true);
		updateDashArt();

		if (m_dashFireSprite)
		{
			// startDashing (:148697-148716) pops the fire in: scale (0.3, 0.2) -> EaseInOut(2) ScaleTo(0.1, 1.1sx*0.9, 1.2sy*1.2) ->
			// EaseInOut(2) ScaleTo(0.1, 1.1sx, 1.2sy); settled = 1.1 x / 1.2 x the updateDashArt scale.
			m_dashFireSprite->stopAllActions();
			const float tx = m_dashFireSprite->getScaleX() * 1.1f, ty = m_dashFireSprite->getScaleY() * 1.2f;
			m_dashFireSprite->setScaleX(0.3f);
			m_dashFireSprite->setScaleY(0.2f);
			m_dashFireSprite->runAction(Sequence::create(
				EaseInOut::create(ScaleTo::create(0.1f, tx * 0.9f, ty * 1.2f), 2.f),
				EaseInOut::create(ScaleTo::create(0.1f, tx, ty), 2.f), nullptr));
			// colour = fireColor2 (+2125, updateGlowColor); on an effects-on dash it flashes WHITE
			// and tints back over 0.2s after 0.1s (:148779-148784). The outline is never tinted.
			const Color32 fc = dashFireColor();   // +0xaba (gv 0062) ? +0xa8a : +0xa8d
			if (dashFx)
			{
				m_dashFireSprite->setColor(Color32{255, 255, 255, 255});
				m_dashFireSprite->runAction(Sequence::create(DelayTime::create(0.1f),
					TintTo::create(0.2f, fc.r, fc.g, fc.b), nullptr));
			}
			else
				m_dashFireSprite->setColor(fc);
		}
		m_dashFireFrame = 0;

		if (dashParticle)
		{
			// resumeSystem (:148716); colours from updatePlayerParticleColors (fireColor2, end a 0.5)
			ParticleResumeAccess::resume(dashParticle);
		}
		// flashPlayer(0.2, 0.1, white, white) on an effects-on dash (:148777)
		if (dashFx) flashPlayer(0.2f, 0.1f, Color32{255, 255, 255, 255});
	}
}

// PlayerObject::updateDashArt (2.2081 0x3961c0): only a cube or a ball spins, so a dash into a ship portal stops the
// spin. The platformer speed factor is not ported (OpenDash has no platformer dash).
void PlayerObject::updateDashArt()
{
	if (!m_bIsDashing) return;
	for (ax::Sprite* s : {m_pMainSprite, _ballSprite})
		if (s)
		{
			s->stopActionByTag(12);
			s->setRotation(0.f);
		}
	setRotation(_dashNodeRotation);

	const auto m = _currentGamemode;
	ax::Vec2 firePos{0.f, 0.f};
	float fireSX = 0.9f, fireSY = 0.8f;
	switch (m)
	{
	case PlayerGamemodeShip:   firePos = {0.f, -2.f}; fireSX = 1.0f;  fireSY = 0.85f; break;
	case PlayerGamemodeUFO:    fireSX = 0.95f; fireSY = 0.9f; break;
	case PlayerGamemodeRobot:  firePos = {1.f, 0.f}; fireSX = 0.9f;  fireSY = 0.85f; break;
	case PlayerGamemodeSpider: firePos = {1.f, 0.f}; fireSX = 0.95f; fireSY = 0.8f;  break;
	default: break;
	}
	if (m_dashFireSprite)
	{
		m_dashFireSprite->stopAllActions();
		m_dashFireSprite->setPosition(firePos);
		m_dashFireSprite->setScaleX(fireSX);
		m_dashFireSprite->setScaleY(fireSY);
	}
	if (m == PlayerGamemodeRobot || m == PlayerGamemodeSpider)
		if (GJRobotSprite* rs = activeRobotSprite()) rs->runAnimation("fall_loop");

	ax::Sprite* spinSprite = m == PlayerGamemodeCube ? m_pMainSprite : m == PlayerGamemodeBall ? _ballSprite : nullptr;
	if (!spinSprite) return;
	spinSprite->setScale(0.9f);
	const float dir = (_isSideways != isGravityFlipped()) ? -1.f : 1.f;
	auto spin = RepeatForever::create(RotateBy::create(0.3f, dir * 288.f * _gravityMod));
	spin->setTag(12);
	spinSprite->runAction(spin);
	// the icon starts again from 0 (setRotation(0) above + a new RotateBy): the angle stopDashing hands the player counts
	// from here, also for a redraw that changes no mode
	_dashArtTime = _totalTime;
}

void PlayerObject::stopDashing()
{
	if (!m_bIsDashing)
		return;

	// GD's stopDashing (IDA :149747) never touches the y velocity: the dash holds it at 0, so the player falls from rest

	m_bIsDashing = false;
	_lastLandTime = 0.0;   // +2048 (IDA :149757)
	// IDA :149800: a platformer dash hands its velocity on, scaled by the ring's end boost; a ring with
	// "stop slide" (589) drops the push flags straight away
	if (m_bIsPlatformer && _dashRing)
	{
		const float b = _dashRing->coldc()._dashEndBoost;
		updatePlayerForce(Vec2{static_cast<float>(b * _dashX), static_cast<float>(b * _dashY)}, false);
		if (_dashRing->coldc()._dashStopSlide)
		{
			_isAccelerating = false;
			_affectedByForces = false;
		}
	}
	_dashRing = nullptr;
	_dashGravity = false;

	// Stop the icon spin and restore whichever icon sprite was spinning (cube or ball).
	for (ax::Sprite* s : {m_pMainSprite, _ballSprite})
	{
		s->stopActionByTag(12);
		s->setRotation(0.f);
		s->setScale(1.f);
	}
	// in a ship / UFO the icon keeps the vehicle pose (see reset())
	if (_currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO) applyVehicleIconPose();
	// stopDashing (:149772-149846): the fire hides and, in the play layer, leaves a fading copy (playerDash2_001 + outline, additive, object layer z 40,
	// the fire's scale x vehicle size, rotation -dashAngle): ScaleTo(0.2, x0.2) + remove, MoveBy(0.2, (-20, 0)), FadeTo(0.2, 0). The streak is untouched.
	if (m_dashFireSprite)
	{
		m_dashFireSprite->setVisible(false);
		auto bgl = BaseGameLayer::getInstance();
		if (inPlayLayer && !m_bIsLocked && bgl && bgl->objectLayer())   // +0x7e4 playEffects && !+0x7e1 locked
			if (auto copy = Sprite::createWithSpriteFrameName("playerDash2_001.png"))
			{
				copy->setBlendFunc(BlendFunc::ADDITIVE);
				bgl->objectLayer()->addChild(copy, BaseGameLayer::kPlayerFx40LocalZ);
				Sprite* outline = Sprite::createWithSpriteFrameName("playerDash2_outline_001.png");
				if (outline)
				{
					copy->addChild(outline, 1);
					outline->setPosition(copy->getContentSize() * 0.5f);
					outline->setOpacity(150);
				}
				copy->setPosition(getPosition() + m_dashFireSprite->getPosition());
				copy->setScaleX(m_dashFireSprite->getScaleX() * _vehicleSize);
				copy->setScaleY(m_dashFireSprite->getScaleY() * _vehicleSize);
				copy->setColor(m_dashFireSprite->getColor());
				copy->setRotation(-_dashAngle);
				copy->runAction(Sequence::create(
					ScaleTo::create(0.2f, copy->getScaleX() * 0.2f, copy->getScaleY() * 0.2f), RemoveSelf::create(), nullptr));
				copy->runAction(MoveBy::create(0.2f, Vec2(-20.f, 0.f)));
				copy->runAction(FadeTo::create(0.2f, 0));
				if (outline) outline->runAction(FadeTo::create(0.2f, 0));
			}
	}

	stopRotation();
	// stopDashing (IDA :149747): every mode but flying / robot / spider takes the icon's rotation (spun by
	// updateDashArt at 288 deg / 0.3 s x gravity mod, negated sideways and upside down); the icon goes back to 0.
	{
		const auto m = _currentGamemode;
		const bool flying = m == PlayerGamemodeShip || m == PlayerGamemodeUFO || m == PlayerGamemodeWave || m == PlayerGamemodeSwing;
		if (!flying && m != PlayerGamemodeRobot && m != PlayerGamemodeSpider)
		{
			const double rate = 288.0 / 0.3 * static_cast<double>(_gravityMod) * (_isSideways ? -1.0 : 1.0) * (isGravityFlipped() ? -1.0 : 1.0);
			// the RotateBy's first step is its firstTick (elapsed 0), so the icon is one frame behind the level time. A recorded solution replay takes
			// the level-time angle (the replay bot pins the icon before stopDashing; the cube's OBB uses it); normal play and captures keep the lag.
			static const bool pin = (odGetenv("OPENDASH_REPLAY_QUEUE") || odGetenv("OPENDASH_REPLAY")) && !odGetenv("OPENDASH_CAPTURE_DIR");
			// OPENDASH_NODASHPIN=<fps>: a plain fast replay with the frame lag of an unpinned game at that frame rate, to compare
			// against a gdcapture trace (it does not pin) without the capture harness
			static const double unpinFps = odGetenv("OPENDASH_NODASHPIN") ? std::atof(odGetenv("OPENDASH_NODASHPIN")) : 0.0;
			const double spun = unpinFps > 0.0 ? std::max(0.0, (_totalTime - _dashArtTime) - 1.0 / unpinFps)
							  : pin ? (_totalTime - _dashArtTime)
									: std::max(0.0, (_totalTime - _dashArtTime) - static_cast<double>(Director::getInstance()->getDeltaTime()));
			setRotation(static_cast<float>(std::fmod(rate * spun, 360.0)));
			refreshCachedRect();   // setRotation rebuilds the cached rect
			if (m_bIsPlatformer)
			{
				// IDA :149892 : and spins on with the dash's speed
				const float len = std::sqrt(static_cast<float>(_dashX) * static_cast<float>(_dashX) +
											static_cast<float>(_dashY) * static_cast<float>(_dashY));
				const float speed = len > 17.31f ? 2.0f : (len / 17.31f) * 1.5f + 0.5f;
				runNormalRotation(true, speed);
			}
		}
		if (m == PlayerGamemodeBall) runBallRotation(1.f);   // IDA :149747 tail: the roll restarts
	}
	if (dashParticle) dashParticle->stopSystem();
	// stopDashing :149907: back to the run cycle if grounded
	if (isOnGround())
	{
		if (_currentGamemode == PlayerGamemodeRobot && _robotSprite) _robotSprite->runAnimation(_currentRobotAnimation);
		else if (_currentGamemode == PlayerGamemodeSpider) playDynamicSpiderRun();
	}
}

void PlayerObject::updateDashAnimation(float dt)
{
	// While dashing GD's rotation functions return early: the icon holds the dash-angle rotation set by startDashing
	constexpr float kRadToDeg = 57.29577951f;
	setRotation(_dashNodeRotation);   // set once by startDashing (GD's updateRotation returns while dashing)
	(void)kRadToDeg;
	_dashElapsed += dt / 60.0f;  // real seconds on this dash orb (dt is the 60-scaled physics step)

	// Flame frames (decomp updateDashAnimation): 12 frames on a speed-scaled timer. The fire's own rotation is ~0, so the |rot|/70 term
	// drops out: speedScale = 0.04 / playerSpeed.
	if (m_dashFireSprite)
	{
		// frames index off m_totalTime (:142955-142957), not a per-dash timer
		float speedScale = 0.04f / getPlayerSpeed();
		int frame = (int)std::floor(_totalTime / speedScale) % 12 + 1;
		if (frame != m_dashFireFrame)
		{
			m_dashFireFrame = frame;
			auto cache = ax::SpriteFrameCache::getInstance();
			if (auto f = cache->getSpriteFrameByName(fmt::format("playerDash2_{:03d}.png", frame)))
				m_dashFireSprite->setSpriteFrame(f);
			if (!m_dashFireSprite->getChildren().empty())
			{
				auto outline = dynamic_cast<ax::Sprite*>(m_dashFireSprite->getChildren().at(0));
				if (outline)
					if (auto of = cache->getSpriteFrameByName(fmt::format("playerDash2_outline_{:03d}.png", frame)))
						outline->setSpriteFrame(of);
			}
		}
	}

}

// PlayerObject::updatePlayerScale (:147988): GJActionManager::stopInternalAction(6) (the mini tween), then the
// node's scaleX/scaleY = m_vehicleSize - always positive.
void PlayerObject::updatePlayerScale()
{
	stopActionByTag(kMiniScaleTag);
	setScaleX(_vehicleSize);
	setScaleY(_vehicleSize);
}

// PlayerObject::updatePlayerArt (:145404): ONLY the ship, UFO, wave, robot and spider are drawn upside down (scaleY =
// flipMod); the cube and ball never are.
void PlayerObject::updatePlayerArt()
{
	// 2.2091 updatePlayerArt (0x4f6bb0): +0x558 m_mainLayer (_artLayer), +0x9ca going left, +0x9cb sideways, +0x9c7 upside down.
	// Rotated gameplay turns the main layer -90 and mirrors a vehicle's art once more; every (x, y) below trades places.
	if (!_artLayer) return;
	const bool up = isGravityFlipped(), side = _isSideways;
	const auto swapIf = [side](ax::Vec2 v) { return side ? ax::Vec2{v.y, v.x} : v; };
	_artLayer->setScaleX(_isGoingLeft ? -1.f : 1.f);
	// (swing and ball never mirror; the vehicle modes do, the cube - no mode flag - does not)
	const PlayerGamemode m = _currentGamemode;
	const bool vehicle = m == PlayerGamemodeShip || m == PlayerGamemodeUFO || m == PlayerGamemodeWave ||
						 m == PlayerGamemodeRobot || m == PlayerGamemodeSpider;
	_artLayer->setScaleY(vehicle ? (side ? -1.f : 1.f) * (up ? -1.f : 1.f) : 1.f);
	_artLayer->setRotation(side ? -90.f : 0.f);
	// the ground / trailing / ship-click drag particles: angle, gravity (0, -+300), posVar (0, 2) for the last two
	const float dragAngle = side ? (up ? 180.f : 0.f) : (up ? -90.f : 90.f);
	const ax::Vec2 dragGravity = swapIf({0.f, up ? 300.f : -300.f});
	for (ax::ParticleSystemQuad* p : {dragEffect1, dragEffect2, dragEffect3})
		if (p)
		{
			p->setAngle(dragAngle);
			p->setGravity(dragGravity);
		}
	for (ax::ParticleSystemQuad* p : {dragEffect2, dragEffect3})
		if (p) p->setPosVar(swapIf({0.f, 2.f}));
	// the UFO click and robot boost bursts: angle 330 (-330 upside down; 240 / 60 sideways), posVar (5, 1)
	const float burstAngle = side ? (up ? 60.f : 240.f) : (up ? -330.f : 330.f);
	for (ax::ParticleSystemQuad* p : {_ufoBurst, _robotBurst})
		if (p)
		{
			p->setAngle(burstAngle);
			p->setPosVar(swapIf({5.f, 1.f}));
		}
	// the ground drag's spread: (15, 0) under a robot / spider, else (5, 1)
	if (dragEffect1)
		dragEffect1->setPosVar(swapIf(m == PlayerGamemodeRobot || m == PlayerGamemodeSpider ? ax::Vec2{15.f, 0.f} : ax::Vec2{5.f, 1.f}));
}

void PlayerObject::flipGravity(bool gravity, bool noEffects)
{
	if (m_bGravityFlipped != gravity)
	{
		// GD flipGravity commits a wave-trail corner BEFORE flipping (gd-re 1585-1594), so the
		// trail bends exactly at the flip position instead of cutting across the corner.
		placeStreakPoint();

		m_bGravityFlipped = gravity;
		_lastFlipTime = _totalTime;
		resetCollisionLog(true);
		_collidedBottomMaxY = 0.0;		_collidedTopMinY = 0.0;
		if (_wasOnSlope || _onSlope) _slopeFlipGravityRelated = !_slopeFlipGravityRelated;
		m_dYVel *= 0.5;   // GD multiplies directly here (no setYVelocity rounding)
		m_bOnGround = false;

		// Gravity-portal flash (gd-re 1607-1614): orange when inverting, blue when restoring.
		if (!noEffects)
			spawnPortalCircle(gravity ? ax::Color32{255, 200, 0} : ax::Color32{0, 150, 255}, 45.f);

		// updatePlayerScale (:147988) + updatePlayerArt (:145404), flipGravity :151178: the node keeps the plain
		// vehicle size (the mini tween is stopped and snapped), the mirror goes on the art layer
		updatePlayerScale();
		updatePlayerArt();

		if (_currentGamemode != PlayerGamemodeBall && _currentGamemode != PlayerGamemodeWave)
		{
			_shouldTryPlacingCheckpoint = true;
			activateStreak();
		}

		// (the drag particles' angle / gravity: absolute, in updatePlayerArt above - 2.2091 flipGravity 0x4f8440 turns
		// no particle itself; the vehicle-ground sparks are re-aimed every frame in update)

		if (_currentGamemode == PlayerGamemodeBall)   // IDA flipGravity :151196
		{
			stopRotation();
			runBallRotation2();
		}
		else if (_currentGamemode == PlayerGamemodeSwing)
			updateSwingFire();   // :151201
	}
}

// doReversePlayer (physics subset): the ball restarts its roll the other way
void PlayerObject::doReversePlayer(bool reverse)
{
	const bool changed = _isGoingLeft != reverse;
	if (changed) _reverseRelated = 2;   // +1976 (IDA :148325), read in platformer only
	_isGoingLeft = reverse;
	// 2.2081 doReversePlayer (0x398510): the wave's fade-out streak on a turn, the drag particles mirrored (shipDragEffect
	// scaleX = sideways x reverse), the glow and the art follow
	if (changed && _currentGamemode == PlayerGamemodeWave) createFadeOutDartStreak();
	if (shipDragEffect) shipDragEffect->setScaleX((_isSideways ? -1.f : 1.f) * (reverse ? -1.f : 1.f));
	updatePlayerGlow();
	updatePlayerArt();
	if (_currentGamemode == PlayerGamemodeBall) runRotateAction();
}

// PlayerObject::rotateGameplay (IDA :152445): `move` 1..4 (key 166) is the direction of travel, `ground` 1..4 (167) the
// floor's. When the sideways flag CHANGES the velocity components change places.
void PlayerObject::rotateGameplay(int move, int ground, bool editVelocity, float velModX, float velModY,
								  bool overrideVelocity, bool dontSlide)
{
	(void)dontSlide;   // handlePlayerCommand(543): nothing the physics reads
	if (m_bIsDashing) _dashArtTime = _totalTime;   // :152549: the dash art is redrawn (the icon spin restarts)
	struct DashArtOnExit { PlayerObject* p; ~DashArtOnExit() { p->updateDashArt(); } } dashArt{this};   // 2.2081 :420450 (every exit)
	const double yVel = m_dYVel;
	const double xVel = m_bIsPlatformer ? _platformerXVelocity : (double)(float)(m_dXVel * getPlayerSpeed());   // getCurrentXVelocity
	const bool wasSideways = _isSideways;
	const bool sideways = move == 3 || move == 4;
	_isSideways = sideways;
	flipGravity(move == 1 || move == 4, true);
	doReversePlayer(m_bIsPlatformer ? _isGoingLeft : (ground == 2 || ground == 3));
	if (sideways == wasSideways) return;

	resetCollisionLog(true);
	float fx = static_cast<float>(yVel), fy = static_cast<float>(xVel);
	if (editVelocity)
	{
		if (overrideVelocity) { fx = velModX; fy = velModY; }
		else { fx = static_cast<float>(yVel * velModX); fy = static_cast<float>(xVel * velModY); }
	}
	updatePlayerForce({fx, fy}, false);
	m_isRising = true;      // +2060 maybeIsBoosted
	_wasTeleported = true;  // playerTeleported
	if (_currentGamemode == PlayerGamemodeCube) runRotateAction();   // isInNormalMode
}

// ---- GD updateJump (IDA :155299-156020); y writes via gdRoundVel. Reference names -> here: maybeIsBoosted=m_isRising,
// isOnGround=m_bOnGround, touchedPad=_robotBoostKilled, accelerationOrSpeed=_robotBoostTime, yStart=m_dJumpHeight, gravity=m_dGravity, speedMultiplier=m_dXVel
void PlayerObject::updateJump(float dt)
{
	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isDart = _currentGamemode == PlayerGamemodeWave;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool isRobot = _currentGamemode == PlayerGamemodeRobot;
	const bool isSpider = _currentGamemode == PlayerGamemodeSpider;
	const bool isSwing = _currentGamemode == PlayerGamemodeSwing;
	const bool flying = isShip || isBird || isDart || isSwing;
	const bool plat = m_bIsPlatformer;

	// the direction in effect when both are held (the one pressed last)
	bool rightBtn = _holdingRight, leftBtn = _holdingLeft;
	if (_holdingRight && _holdingLeft)
	{
		rightBtn = !_leftPressedFirst;
		leftBtn = _leftPressedFirst;
	}
	// IDA :155320: in platformer a slope steeper than 80 degrees (40 on ice) holds nobody up
	if (plat && _onSlope && _currentSlope &&
		std::fabs(_slopeAngleRadians * 57.296f) >= (_currentSlope->_isIceBlock ? 40.0f : 80.0f))
		m_bOnGround = false;

	const bool jumpBufferedAndRingJump = _jumpBuffered && (_stateRingJump || !isRobot);

	const float usedGravity = static_cast<float>((isBall || flying || isSpider) ? 0.9582 : m_dGravity);
	float float_c = usedGravity * _gravityMod;   // m_gravityMod, Gravity trigger 2066
	float v16 = (_vehicleSize != 1.0f) ? 0.8f : 1.0f;
	auto setYV = [this](double v) { m_dYVel = gdRoundVel(v); };

	if (flying)
	{
		float vehicleSize = _vehicleSize;
		float v30, v33;
		if (vehicleSize == 1.0f) { v30 = 8.0f / v16; v33 = -6.4f / v16; }
		else { v33 = -7.5294f; v30 = 9.4118f; v16 = 0.85f; }

		double yv = m_dYVel;
		if (m_bGravityFlipped)
		{
			if (yv <= 0.0 && yv > -v30) _isAccelerating = false;
			if (yv >= 0.0 && yv < -v33) _isAccelerating = false;
		}
		else
		{
			if (yv >= 0.0 && yv < v30) _isAccelerating = false;
			if (yv <= 0.0 && yv > v33) _isAccelerating = false;
		}

		float v42;
		if (isSwing)   // IDA updateJump swing branch: a fresh press flips gravity, keeping 0.8 of the speed
		{
			if (_stateRingJump && _jumpBuffered)
			{
				const double v66 = m_dYVel;
				_stateRingJump = false;
				flipGravity(!m_bGravityFlipped, true);
				setYV(static_cast<float>(v66 * 0.8));
				vehicleSize = _vehicleSize;
			}
			const float v67 = (vehicleSize == 1.0f) ? 0.4f : 0.6f;
			setYV(m_dYVel + static_cast<float>(-(((float_c * dt) * (float)flipMod()) * v67)));
			v42 = 1.0f;
			v16 = 1.0f;
			if (_jumpBuffered) _isOnGround2 = false;
		}
		else if (isDart)
		{
			float v90 = (float)flipMod() * 8.0f;
			float v91 = _jumpBuffered ? 1.0f : -1.0f;
			setYV(static_cast<float>(v90 * v91));
			double v93 = (double)m_playerSpeed * m_dXVel * (double)flipMod();
			setYV(v93 * (_jumpBuffered ? 1.0 : -1.0));
			v42 = 0.8f;
		}
		else if (isBird)
		{
			if (_stateRingJump && _jumpBuffered)
			{
				_stateRingJump = false;
				float v34 = (vehicleSize == 1.0f) ? 7.0f : 8.0f;
				double v37 = flipMod() * v34 * v16;
				if (m_bGravityFlipped ? v37 < m_dYVel : v37 > m_dYVel)
				{
					setYV(v37);
					// a UFO ring-jumping off a slope adds half its slope velocity, capped at 1.4x
					if (_wasOnSlope || _onSlope)
					{
						const float slopeVelocity = _slopeVelocity;
						if (slopeVelocity > 0.0f)
						{
							const float v39 = static_cast<float>(m_dYVel * 1.39999998);
							setYV(m_dYVel + slopeVelocity * 0.5f);
							double v40 = v39;
							if (m_dYVel <= v39) v40 = m_dYVel;
							setYV(v40);
						}
					}
					playBurstEffect();   // :155699
				}
			}
			v42 = 0.8f;
			float v41 = playerIsFallingBugged() ? 0.8f : 1.2f;
			setYV(m_dYVel + (-float_c * dt * flipMod() * v41 * 0.5f / v16));
			if (_jumpBuffered) _isOnGround2 = false;
		}
		else   // ship (IDA :155493)
		{
			v42 = 0.8f;
			float v51;
			if (_jumpBuffered && !_isAccelerating)
				v51 = -1.0f;
			else
			{
				v51 = 0.8f;
				if (_isAccelerating && (m_bGravityFlipped ? m_dYVel > 0.0 : m_dYVel < 0.0)) v51 = -1.0f;
				if (!_jumpBuffered && !playerIsFallingBugged()) v51 = 1.2f;
			}
			if (plat) float_c = float_c * 0.8f;   // (the jetpack)
			if (v51 < 0.0f) float_c = usedGravity;
			float v52 = (_jumpBuffered && playerIsFallingBugged()) ? 0.5f : 0.4f;
			setYV(m_dYVel + (-v51 * float_c * dt * flipMod() * v52 / v16));
			if (_jumpBuffered) _isOnGround2 = false;
		}

		if (!_isAccelerating && !isDart)
		{
			double v44 = m_dYVel;
			if (m_bGravityFlipped)
			{
				double v86 = (float)(-8.0f / v16);
				if (v44 >= v86) v86 = m_dYVel;
				setYV(v86);
				double v87 = (float)((float)(v42 * 8.0f) / v16);
				if (m_dYVel <= v87) v87 = m_dYVel;
				setYV(v87);
			}
			else
			{
				double v45 = (float)((float)(v42 * -8.0f) / v16);
				if (v44 >= v45) v45 = m_dYVel;
				setYV(v45);
				double v46 = (float)(8.0f / v16);
				if (m_dYVel <= v46) v46 = m_dYVel;
				setYV(v46);
			}
		}
		if (playerIsFallingBugged()) m_isRising = false;
		return;
	}

	float float_b = (isBall || isSpider) ? 0.6f : isRobot ? 0.9f : 1.0f;

	// IDA :155741: sliding down a steep slope in platformer without holding the way it slides is a "wall slide" (v22);
	// a jump off it is allowed twice (v19 = maybeSlidingTime <= 1) until a proper landing, each weaker than the last.
	bool v22 = false;
	bool v19 = true;
	{
		const bool v21 = _platformerMovingLeft;
		bool slide = false;
		if (v21 && !leftBtn) slide = true;
		else if (_platformerMovingRight && !rightBtn) slide = true;
		if (slide)
		{
			if (_isSlidingRight != v21 && !_slopeSlidingMaybeRotated) _maybeSlidingTime = 0;
			v22 = true;
			v19 = _maybeSlidingTime <= 1;
		}
	}

	if (m_bOnGround && jumpBufferedAndRingJump && !m_bIsDashing && (!plat || v19))
	{
		if (isSpider)
		{
			spiderTestJump(false);
		}
		else
		{
			_isOnGround2 = false;
			m_isRising = true;
			m_bOnGround = false;
			_stateRingJump = false;
			_robotBoostKilled = false;
			_robotBoostTime = 0.0;
			if (!_platformerMovingLeft && !_platformerMovingRight && _maybeSlidingTime > 0)
			{
				_maybeSlidingTime = 0;   // IDA :155781
				_maybeSlidingStartTime = _totalTime;
			}
			if (plat && v22)
			{
				// IDA :155797: the slide jump, in double as the dump computes it
				double v26 = m_dJumpHeight;
				if (isRobot) v26 = v26 * 0.5;
				const double maxSpeed = m_playerSpeed * m_dXVel;
				const double xv = std::fabs(_platformerXVelocity);
				if (_isMoving && xv > maxSpeed) v26 = v26 + xv / maxSpeed;
				else if (_maybeSlidingTime > 0)
					v26 = v26 * static_cast<float>(1.0 - static_cast<float>(static_cast<float>(_maybeSlidingTime) * 0.3));
				_maybeSlidingTime = _maybeSlidingTime + 1;
				setYV(static_cast<float>(static_cast<float>(v26 * static_cast<float>(flipMod())) * v16));
			}
			else
			{
				float yStart = static_cast<float>(m_dJumpHeight);
				if (isRobot) yStart = yStart * 0.5f;
				setYV(flipMod() * yStart * v16);
			}
			// IDA :155820: jumping off a slope adds a quarter of its launch velocity
			// (the ball the raw slope velocity), capped at 1.4x the jump - in platformer only above 4 across
			if (_wasOnSlope || _onSlope)
			{
				const float slopeVelocity = _slopeVelocity;
				if ((float)(slopeVelocity * (float)flipMod()) > 0.0f && (!plat || std::fabs(_platformerXVelocity) > 4.0))
				{
					const float velMult = static_cast<float>(m_dYVel * 1.39999998);
					float modified = getModifiedSlopeYVel();
					if (isBall) modified = _slopeVelocity;
					setYV(m_dYVel + (float)(modified * 0.25f));
					double velMult_d = velMult;
					const double yv = m_dYVel;
					if (m_bGravityFlipped)
					{
						if (yv >= velMult) velMult_d = m_dYVel;
					}
					else if (yv <= velMult)
						velMult_d = m_dYVel;
					setYV(velMult_d);
				}
			}
			_shouldTryPlacingCheckpoint = true;   // updateJump :155852 (byte 1603)
			incrementJumps();
			if (isRobot)
			{
				if (_robotSprite) _robotSprite->tweenToAnimation("jump_loop", 0.1f);   // IDA ~155868
				_robotFallAnimArmed = true;
			}
			if (isBall)
			{
				flipGravity(!m_bGravityFlipped, true);
				double yvb = m_dYVel;
				_jumpBuffered = false;
				m_dYVel = yvb * 0.600000024;
				_isOnGround3 = false;   // 2.2081 updateJump 0x38be96
			}
			else if (!isRobot)
			{
				runRotateAction();   // IDA :155865 runRotateAction(this, 1, 11)
			}
			if (plat) animatePlatformerJump(1.f);   // 2.209 updateJump 0x4e6b8f-0x4e6ba3
		}
	}
	else if (m_isRising)
	{
		float float_d = flipMod() * float_c * dt * float_b;
		// Robot hold-boost: +float_d then -float_d = gravity cancelled while held (IDA :155906-155950)
		if (isRobot && _jumpBuffered && !_robotBoostKilled && _robotBoostTime < 1.5)
		{
			_robotBoostTime += dt / 10.0;
			setYV(m_dYVel + float_d);
		}
		setYV(m_dYVel - float_d);
		// IDA :155950: `falling || (platformer && !movingUp)`
		if (playerIsFallingBugged() || (plat && !playerIsMovingUp()))
		{
			m_isRising = false;
			_isOnGround2 = false;
			if (GJRobotSprite* rs = activeRobotSprite()) rs->tweenToAnimation("fall_loop", 0.1f);   // IDA ~155961
			_robotFallAnimArmed = false;
		}
	}
	else
	{
		// in platformer the ground holds for 0.05 s after a landing (unless the slide jumps are spent)
		if (playerIsFallingBugged() && (!plat || _totalTime - _lastLandTime >= 0.0500000045 || !v19)) m_bOnGround = false;
		setYV(m_dYVel + (-float_c * dt * flipMod() * float_b));
		if (m_bGravityFlipped) setYV(std::min(m_dYVel, 15.0));
		else setYV(std::max(m_dYVel, -15.0));
		// IDA :156011: in platformer the spin waits for +1368 and +2044 to be clear as well
		const bool platformerQuiet = plat ? (!_collidingBetweenSteps && !_isOnGround2) : true;
		if (playerIsFalling(-0.25f) && !isBall && !isSpider && !isRobot && !_isRotating && !_onSlope && platformerQuiet)
			runRotateAction();   // IDA :156020
		if (playerIsFallingBugged() && flipMod() * m_dYVel < -4.0)
		{
			_isOnGround2 = false;
			// walked off an edge: robot/spider fall pose (IDA ~156031)
			if (_robotFallAnimArmed)
			{
				if (GJRobotSprite* rs = activeRobotSprite()) rs->tweenToAnimation("fall_loop", 0.1f);
				_robotFallAnimArmed = false;
			}
		}
	}
}

// PlayerObject::playerIsFalling (IDA :144307)
bool PlayerObject::playerIsFalling(float a)
{
	return m_bGravityFlipped ? (m_dYVel > (double)(-a)) : (m_dYVel < (double)a);
}

// PlayerObject::playerIsFallingBugged (IDA :144334). The upside-down branch really compares against +2g (GD's bug, kept).
bool PlayerObject::playerIsFallingBugged()
{
	double g = m_dGravity;
	// swing, platformer or the level's Fix Gravity Bug (+1169, kA32) take the plain playerIsFalling(2g)
	if (_currentGamemode == PlayerGamemodeSwing || _fixGravityBug || m_bIsPlatformer)
		return playerIsFalling(static_cast<float>(g + g));
	// In dual a right-way-up player's threshold is negated
	PlayLayer* pl = PlayLayer::getInstance();
	if (pl && pl->_isDualMode && !m_bGravityFlipped) return m_dYVel < (float)(-g - g);
	return m_bGravityFlipped ? (m_dYVel > g + g) : (m_dYVel < (float)(g + g));
}

bool PlayerObject::playerIsFalling() { return playerIsFallingBugged(); }

// ---- GD 2.2 solid + slope collision (collidedWithObjectInternal, preSlopeCollision,
// collidedWithSlopeInternal, pre/postCollision). GD coordinates: centre = getPosition(), object rect = gdObjectRect().
namespace {
enum { kColTop = 0, kColBottom = 1 };

// cocos CCRect::intersectsRect: touching edges intersect
bool gdIntersects(const Rect& a, const Rect& b)
{
	return !(a.getMaxX() < b.getMinX() || b.getMaxX() < a.getMinX() || a.getMaxY() < b.getMinY() || b.getMaxY() < a.getMinY());
}

void slopeMapPut(std::vector<std::pair<int, GameObject*>>& m, int uid, GameObject* o)
{
	for (auto& kv : m)
		if (kv.first == uid) { kv.second = o; return; }
	m.emplace_back(uid, o);
}

int gdUid(GameObject* o) { return o ? o->_uniqueID + 1 : 0; }   // GD uniqueIDs start at 1; 0 = none
}   // namespace

float PlayerObject::playerEdge() const
{
	float e = _currentGamemode == PlayerGamemodeWave ? 10.f : _currentGamemode == PlayerGamemodeSpider ? 27.f : 30.f;
	return e * _vehicleSize;
}

// GameObject::setPosition rebuilds the cached rect from the CURRENT m_width/m_height
void PlayerObject::setPosition(float x, float y)
{
	ax::Sprite::setPosition(x, y);
	noteRectPos();
	updateEffectPositions();
}

// A mode toggle's setRotation(0) dirties the whole rect - only when the angle really changes
// (GameObject::setRotation :164465).
void PlayerObject::dirtyRectScale()
{
	if (getRotation() == 0.f) return;
	refreshCachedRect();
	_rectScaleDirty = true;
}

// getObjectRect(): pays an owed rebuild, then rectW x rectH times the rect's scale, on the centre.
Rect PlayerObject::gdRect()
{
	if (_rectScaleDirty)
	{
		_rectScale = _vehicleSize;
		_rectScaleDirty = false;
	}
	if (_rectDirty)
	{
		_rectPayAtList = false;
		noteRectSize();
		_rectScale = _vehicleSize;
		_rectDirty = false;
	}
	const float w = _rectW * _rectScale, h = _rectH * _rectScale;
	return Rect(getPositionX() - w * 0.5f, getPositionY() - h * 0.5f, w, h);
}

// The cached rect AS IT IS (collisionCheckObjects' edge copy reads the fields)
Rect PlayerObject::gdPeekRect() const
{
	const float w = _rectW * _rectScale, h = _rectH * _rectScale;
	return Rect(getPositionX() - w * 0.5f, getPositionY() - h * 0.5f, w, h);
}

// getObjectRect(w, h) (IDA :170812): m_width x m_height times (w, h); the node scale is NOT
// applied, so a mini player's 0.3 death box is as big as a normal one's
Rect PlayerObject::gdRect(float wScale, float hScale) const
{
	const float e = _currentGamemode == PlayerGamemodeWave ? 10.f : _currentGamemode == PlayerGamemodeSpider ? 27.f : 30.f;
	const float w = e * wScale, h = e * hScale;
	return Rect(getPositionX() - w * 0.5f, getPositionY() - h * 0.5f, w, h);
}

void PlayerObject::resetCollisionLog(bool full)
{
	// GJBaseGameLayer::update (2.2081 :156803) / flipGravity (:413651) / rotateGameplay (:420359) empty all four
	_collisionLogTop.clear();
	_collisionLogBottom.clear();
	_collisionLogLeft.clear();
	_collisionLogRight.clear();
	if (full) { _prevCollisionBottom = -1; _prevCollisionTop = -1; }
	else { _prevCollisionBottom = _lastCollisionBottom; _prevCollisionTop = _lastCollisionTop; }
	_lastCollisionBottom = -1;
	_lastCollisionTop = -1;
	_lastCollisionLeft = -1;
	_lastCollisionRight = -1;
}

void PlayerObject::storeCollision(int dir, int uid)
{
	if (dir == kColTop) { if (_lastCollisionTop != uid) { _lastCollisionTop = uid; logCollision(_collisionLogTop, uid); } }
	else if (_lastCollisionBottom != uid) { _lastCollisionBottom = uid; logCollision(_collisionLogBottom, uid); }
}

void PlayerObject::logCollision(std::vector<int>& log, int uid)
{
	if (std::find(log.begin(), log.end(), uid) == log.end()) log.push_back(uid);
}

// postCollision (2.2081 :418011 / :418275): allKeys of the first log, objectForKey in the second
bool PlayerObject::sameObjectInLogs(const std::vector<int>& a, const std::vector<int>& b) const
{
	if (a.empty() || b.empty()) return false;
	for (int uid : a)
		if (std::find(b.begin(), b.end(), uid) != b.end()) return true;
	return false;
}

// IDA :143641 updateCollide: the player's edge on that side, in its own frame.
void PlayerObject::updateCollide(int dir, GameObject* obj)
{
	const float half = gdRect().size.height * 0.5f;
	if (dir == kColTop) updateCollideTop(getPositionY() + half * flipMod(), obj);
	else updateCollideBottom(getPositionY() - half * flipMod(), obj);
}

// verbatim (both keep the new y whichever way the comparison goes)
void PlayerObject::updateCollideBottom(float y, GameObject* obj)
{
	const int id = gdUid(obj);
	double bestY = y;
	if (_collidedBottomMaxY != 0.0)
	{
		if (!m_bGravityFlipped) { if (y < _collidedBottomMaxY) bestY = y; }
		else { if (_collidedBottomMaxY < y) bestY = y; }
	}
	_collidedBottomMaxY = bestY;
	if (id != 0) storeCollision(kColBottom, id);
}

void PlayerObject::updateCollideTop(float y, GameObject* obj)
{
	const int id = gdUid(obj);
	double bestY = y;
	if (_collidedTopMinY != 0.0)
	{
		if (!m_bGravityFlipped) { if (_collidedTopMinY < y) bestY = y; }
		else { if (y < _collidedTopMinY) bestY = y; }
	}
	_collidedTopMinY = bestY;
	if (id != 0) storeCollision(kColTop, id);
}

void PlayerObject::hitGroundNoJump(bool reverseGravity)
{
	const bool og = m_bOnGround, og2 = _isOnGround2;
	const double llt = _lastLandTime;
	hitGround(nullptr, reverseGravity);
	m_bOnGround = og;
	_isOnGround2 = og2;
	_lastLandTime = llt;   // IDA :150215
}

void PlayerObject::collidedWithObject(float dt, GameObject* obj)
{
	if (!obj || obj->_isTrigger) return;
	collidedWithObject(dt, obj, Rect(), false);
}

// PlayerObject::collidedWithObject (IDA :158125) branches on m_isSideways
bool PlayerObject::collidedWithObject(float dt, GameObject* obj, Rect rect, bool skipCheck)
{
	if (_isSideways) return handleRotatedCollisionInternal(dt, obj, rect, skipCheck, false, false);
	return collidedWithObjectInternal(dt, obj, rect, skipCheck);
}

// PlayerObject::rotateGameplayObject (IDA :154381): turn the object a quarter turn about the
// player - position, rect (w/h swapped about the turned centre), rotation - 90, a slope's direction redone
void PlayerObject::rotateGameplayObject(GameObject* o)
{
	if (!o || o->_rotOv.on) return;
	const Vec2 pp = getPosition();
	// GD turns with sinf / cosf(1.5707964f) (2.2081 0x3913f0): the cosine is -4.371139e-08, not 0
	static const float kSin = std::sin(1.5707964f), kCos = std::cos(1.5707964f);
	auto turn = [&](Vec2 v) {
		const float fx = v.x - pp.x, fy = v.y - pp.y;
		return Vec2{(kCos * fx - kSin * fy) + pp.x, kCos * fy + kSin * fx + pp.y};
	};
	const Vec2 base = o->getRealPosition();
	const Rect br = o->gdObjectRect();
	const Vec2 c = turn(Vec2{br.origin.x + br.size.width * 0.5f, br.origin.y + br.size.height * 0.5f});
	GameObject::GdRotOverlay ov;
	ov.pos = turn(base);
	ov.dx = static_cast<double>(ov.pos.x - base.x);
	ov.dy = static_cast<double>(ov.pos.y - base.y);
	ov.rect = Rect(c.x - br.size.height * 0.5f, c.y - br.size.width * 0.5f, br.size.height, br.size.width);
	ov.rotation = o->getRotation() - 90.f;
	ov.uphill = o->_slopeUphill;
	ov.dir = o->_slopeDirection;
	o->_rotOv = ov;
	o->_rotOv.on = true;
	if (o->_isSlope) o->determineSlopeDirection(ov.rotation);
	_rotatedObjs.push_back(o);
}

void PlayerObject::unrotateGameplayObjects()
{
	for (GameObject* o : _rotatedObjs)
	{
		o->_rotOv.on = false;
		o->_slopeUphill = o->_rotOv.uphill;   // the unturned direction, saved at the turn
		o->_slopeDirection = o->_rotOv.dir;
	}
	_rotatedObjs.clear();
}

// Turn the object (and every slope of the potential map) into the player's frame, run the
// ordinary collision, turn the displacement it produced back, unturn
bool PlayerObject::handleRotatedCollisionInternal(float dt, GameObject* o, Rect rect, bool skipCheck, bool skipPre, bool slope)
{
	const Vec2 orig = getPosition();
	rotateGameplayObject(o);
	for (auto& kv : _potentialSlopeMap) rotateGameplayObject(kv.second);
	bool collided = false;
	if (slope) collidedWithSlopeInternal(dt, o, skipPre);
	else collided = collidedWithObjectInternal(dt, o, rect, skipCheck);
	const Vec2 p = getPosition();
	setPosition({orig.x + (p.y - orig.y), orig.y - (p.x - orig.x)});
	unrotateGameplayObjects();
	return collided;
}

// IDA :151284. `objIn` is the object the collision belongs to; a non-empty `paramRect` (a slope's edge strip) replaces
// its rect, and then no object is "hit" (no uid stored, breakable or snap-jump) but its movement still counts.
bool PlayerObject::collidedWithObjectInternal(float param_f, GameObject* objIn, Rect paramRect, bool param_b)
{
	const bool plat = m_bIsPlatformer;
	const int gravityMult = m_bGravityFlipped ? -1 : 1;
	const bool flipped = m_bGravityFlipped;
	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isDart = _currentGamemode == PlayerGamemodeWave;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool isSpider = _currentGamemode == PlayerGamemodeSpider;
	const bool isFly = isShip || isBird || isDart || _currentGamemode == PlayerGamemodeSwing;   // isFlying()
	const bool isCube = _currentGamemode == PlayerGamemodeCube;

	const bool rectGiven = !(paramRect.size.width == 0.f && paramRect.size.height == 0.f && paramRect.origin.x == 0.f &&
							 paramRect.origin.y == 0.f);
	GameObject* object = rectGiven ? nullptr : objIn;
	const int uuid = gdUid(object);
	auto* pl = static_cast<PlayLayer*>(getPlayLayer());
	const Rect playerRct = gdRect();
	const Rect objRect = object ? object->gdObjectRect() : paramRect;

	// 15 just after an un-mini in platformer (+stateScale), 5 for a platformer player off slopes
	double snapUpThreshold = 10.0;
	if (_stateScale >= 1) snapUpThreshold = 15.0;
	else if (plat && !_wasOnSlope && !_onSlope) snapUpThreshold = 5.0;
	const double origSnapUpThres = snapUpThreshold;
	if (isFly && !plat) snapUpThreshold = gravityMult * 6.0;
	else snapUpThreshold *= gravityMult;
	if (_wasOnSlope) snapUpThreshold += _slopeRadiusExtra * gravityMult;

	bool boolH = false, boolL = false, boolD = false;
	double newGroundVel = 0.0;
	bool objPassable = object ? object->_isPassable : false;

	// Moving geometry (gdp lines 61-76): an object that rose since the last tick lifts the player with it
	// (boolD + m_groundYVelocity); one that sank is only a head-bump case (boolH).
	if (param_f > 0.0f && objIn)
	{
		const Vec2 d = objIn->gdMoveDelta();
		if (d.x != 0.f || d.y != 0.f)
		{
			// sideways: the x of the turned position and of the last position (the turn only
			// translates the last position, so its offset to the position is the world move)
			const Vec2 curP = objIn->getRealPosition();
			const double adjustedObjY = _isSideways ? curP.x : curP.y;
			const double expectedY = static_cast<double>(_isSideways ? curP.x - d.x : curP.y - d.y);
			if (flipped ? expectedY > adjustedObjY : expectedY < adjustedObjY)
			{
				boolD = true;
				newGroundVel = (adjustedObjY - expectedY) / param_f;
				boolL = std::fabs(newGroundVel) > 5.0;   // IDA :151608
				snapUpThreshold += std::fabs(newGroundVel) * gravityMult;
				if (!plat) _groundYVelocity = newGroundVel;
			}
			else if (adjustedObjY != expectedY)
				boolH = true;
		}
	}

	float floatT = plat ? 5.0f : 0.0f;
	const bool boolB = !objPassable && (_stateHitHead >= 1 || plat || _stateFlipGravity >= 1);
	// IDA :151639: a sideways player measures this tick's motion on x - its y motion in the turned frame
	const float adjustedYDelta = _isSideways ? getPositionX() - m_prevPos.x : getPositionY() - m_prevPos.y;
	const float playerHeight = playerRct.size.height;
	float floatC = objRect.getMaxY();
	bool boolJ = adjustedYDelta * gravityMult > 0.0f;
	bool canSnap = false;
	const bool isBreakable = object && object->getGameObjectType() == kGameObjectTypeBreakable;
	auto breakIt = [&]() { if (object) pl->destroyObject(object); };

	if (isDart && _stateDartSlide < 1)   // a wave on a dart-slide block (1755) lands like a cube
	{
		boolJ = true;
	}
	else
	{
		const float playerBottom = getPositionY() + -playerRct.size.height / 2 * gravityMult;
		// Slope shield (IDA :151690): boolE/boolM = a potential-map slope overlaps this solid and the player; boolG = it
		// reaches the solid's TOP. `boolE && boolG` skips the landing, `!boolE || !boolM` gates the ceiling push-out; a clear slope sets boolE.
		bool boolE = false, boolM = false, boolG = false;
		if (_onSlope || _wasOnSlope || !_potentialSlopeMap.empty())
		{
			for (auto& kv : _potentialSlopeMap)
			{
				GameObject* some = kv.second;
				bool consider = true;
				if (!_onSlope && !_wasOnSlope && object && some != _currentSlope)
				{
					const Rect someRect = some->gdObjectRect();
					const float nodeX = object->getRealPosition().x;
					if (someRect.getMinX() >= nodeX || someRect.getMaxX() <= nodeX) consider = false;
				}
				if (consider)
				{
					// IDA :151716/:151721: the inflated slope has to reach the solid AND the player
					const Rect someInflated = some->gdObjectRectScaled(1.2f, 1.1f);
					if (!gdIntersects(objRect, someInflated) || !gdIntersects(playerRct, someInflated)) consider = false;
				}
				if (consider)
				{
					const float slopeY = some->gdSlopeYPos(objRect);
					const bool sft = some->gdSlopeFloorTop();
					if (slopeY + 2.0f >= objRect.getMaxY() && (!sft || _currentSlope == some)) boolG = true;
					if (slopeY - 2.0f > objRect.getMinY() || (!sft && _currentSlope != some))
					{
						boolE = true;
						if (boolG && boolM) break;
						continue;
					}
					boolE = true;
					boolM = true;
					if (boolG) break;
					continue;
				}
				if (boolG && boolM) break;
			}
		}
		const float maxSnapY = static_cast<float>(snapUpThreshold + playerBottom);
		const float floatG = maxSnapY - adjustedYDelta;
		bool boolC = ((isFly || isBall) && !objPassable) || !flipped;
		bool shouldBreakBlock = false;
		if (flipped ? (maxSnapY >= objRect.getMaxY() || floatG >= objRect.getMaxY())
					: (maxSnapY <= objRect.getMinY() || floatG <= objRect.getMinY()))
		{
			canSnap = true;
			// a platformer player breaks a breakable block it lands on from the right side
			shouldBreakBlock = !_maybeTouchedBreakableBlock && plat && isBreakable && boolJ;
		}
		auto breakSnapped = [&]() {
			_maybeTouchedBreakableBlock = true;
			breakIt();
		};

		// in platformer a solid that does not reach the body (the rect less 2.5 each side) is not landed on
		// or bumped at all - only the side collision below may push the player
		Rect someRect = playerRct;
		someRect.origin.x += floatT / 2;
		someRect.size.width -= floatT;
		if (plat && !param_b && !gdIntersects(someRect, objRect))
		{
			boolJ = true;
		}
		else
		{
			if (plat)
			{
				if ((_onSlope || _wasOnSlope) && _maybeUpsideDownSlope != canSnap) boolE = false;
				if (!param_b) boolJ = false;
			}
			const float playerTop = getPositionY() + playerHeight / 2 * gravityMult;
			double minSnapY = playerTop - snapUpThreshold;
			float floatL = static_cast<float>(minSnapY - adjustedYDelta);
			if (!boolC && !boolB)
			{
				boolJ = true;
			}
			else
			{
				const float floatH = flipped ? static_cast<float>(minSnapY) : maxSnapY;
				const float floatU = flipped ? floatL : floatG;
				if (floatH < objRect.getMaxY() && floatU < objRect.getMaxY())
				{
					boolJ = true;
				}
				else if (flipped && isBird && isBreakable && !plat)
				{
					boolJ = gdIntersects(objRect, gdRect(0.3f, 0.3f));
					if (boolJ) { breakIt(); return true; }
				}
				else if ((m_dYVel > 0.0 && !_wasOnSlope && !boolL) || (boolE && boolG))
				{
					boolJ = false;
					if (canSnap || !boolD || flipped)
					{
						if (flipped && boolH && canSnap)
						{
							const double savedVy = m_dYVel;
							setPositionY(objRect.getMaxY() + playerRct.size.height * 0.5f);
							const bool tmp1 = m_bOnGround, tmp2 = _isOnGround2;
							const double tmp3 = _lastLandTime;
							hitGround(nullptr, isFly);
							m_bOnGround = tmp1;
							_isOnGround2 = tmp2;
							_lastLandTime = tmp3;
							if (!isBreakable && !objPassable) updateCollideTop(objRect.getMaxY(), object);
							setYVelocityRounded(savedVy);
							setYVelocityRounded(std::max(m_dYVel, _groundYVelocity + 1.0));
							if (_stateFlipGravity > 0)
							{
								hardFlipGravity();   // stateFlipGravity block (2866)
								m_isRising = true;
								_isOnGround2 = false;
								if (_stateNoAutoJump > 0)
								{
									m_bOnGround = false;
									_jumpBuffered = false;
									_stateRingJump = false;
								}
							}
							if (shouldBreakBlock) breakSnapped();
						}
					}
					else
					{
						const double savedVy = m_dYVel;   // IDA v184, restored after hitGround
						setPositionY(objRect.getMaxY() + playerRct.size.height * 0.5f);
						hitGround(object, isFly && flipped);
						if (_collidedBottomMaxY == 0 || (flipped ? objRect.getMaxY() < _collidedBottomMaxY : objRect.getMaxY() > _collidedBottomMaxY))
							_collidedBottomMaxY = objRect.getMaxY();
						if (uuid) storeCollision(kColBottom, uuid);
						updateLastGroundObject(objIn);
						_groundYVelocity = newGroundVel;
						setYVelocityRounded(savedVy);
						setYVelocityRounded(std::max(m_dYVel, _groundYVelocity));
					}
				}
				else
				{
					// land on the object's top (IDA LABEL_156 seat)
					setPositionY(objRect.getMaxY() + playerRct.size.height * 0.5f);
					if (isCube) checkSnapJumpToObject(object);
					if (!boolB || boolC)
					{
						if (canSnap) hitGroundNoJump(flipped && isFly);
						else hitGround(object, flipped && isFly);
					}
					else
						m_dYVel = 0.0;
					objPassable = !canSnap || isBreakable || objPassable;
					if (flipped)
					{
						floatT = floatC;
						if (objPassable) floatC = objRect.getMinY();
					}
					if (objPassable && !canSnap)
						updateCollideBottom(floatC, object);
					else if (!objPassable)
					{
						if (_collidedTopMinY == 0 || (flipped ? minSnapY > _collidedTopMinY : minSnapY < _collidedTopMinY))
							_collidedTopMinY = floatT;
						if (uuid) storeCollision(kColTop, uuid);
					}
					if (!canSnap)
					{
						updateLastGroundObject(objIn);
						_groundYVelocity = newGroundVel;
					}
					if (isCube && _stateNoAutoJump > 0 && _padRingRelated) _jumpBuffered = false;   // +1600 ring/pad flag
					if (canSnap)
					{
						if (_stateFlipGravity > 0)
						{
							hardFlipGravity();   // stateFlipGravity block (2866)
							m_isRising = true;
							_isOnGround2 = false;
							if (_stateNoAutoJump > 0)
							{
								m_bOnGround = false;
								_jumpBuffered = false;
								_stateRingJump = false;
							}
						}
						else if (isFly && boolD)
							setYVelocityRounded(_groundYVelocity);
					}
					if (plat) exitPlatformerAnimateJump();   // 2.2081 collidedWithObjectInternal :411588 / :411794
					if (shouldBreakBlock) breakSnapped();
					return true;
				}
			}
			boolC = flipped || ((isFly || isBall) && !objPassable);
			if (boolJ && (boolC || boolB))
			{
				// IDA :152033 (LABEL_150): upside down the pair becomes (maxSnapY, floatG)
				if (flipped)
				{
					minSnapY = maxSnapY;
					floatL = floatG;
				}
				const int prevId = flipped ? _prevCollisionBottom : _prevCollisionTop;
				if (objRect.getMinY() < minSnapY && floatL > objRect.getMinY() && uuid != prevId)
				{
					boolJ = true;
				}
				else if (isBird && isBreakable && !plat && !flipped)
				{
					if (gdIntersects(objRect, gdRect(0.3f, 0.3f))) { breakIt(); return true; }
					boolJ = false;
				}
				// IDA :152060 reads +1336 in the platformer term: LAST tick's ground velocity
				else if ((m_dYVel >= 0.0 || _wasOnSlope || boolL || (plat && _prevGroundYVelocity > 0.0)) && (!boolE || !boolM))
				{
					// land on (upside down) / bump the object's underside
					setPositionY(objRect.getMinY() - playerRct.size.height * 0.5f);
					if (isCube) checkSnapJumpToObject(object);
					if (!boolB || boolC)
					{
						if (canSnap) hitGroundNoJump(flipped && isFly);
						else hitGround(object, flipped && isFly);
					}
					else
						m_dYVel = 0.0;
					if (flipped) floatC = objRect.getMinY();
					if (canSnap && !isBreakable && !objPassable)
					{
						if (flipped)
						{
							if (objRect.getMaxY() >= _collidedTopMinY) _collidedTopMinY = objRect.getMaxY();
							if (uuid) storeCollision(kColTop, uuid);
						}
						else
							updateCollideTop(objRect.getMinY(), object);
					}
					else if (!canSnap)
					{
						if (_collidedBottomMaxY == 0 || (flipped ? floatC < _collidedBottomMaxY : floatC > _collidedBottomMaxY))
							_collidedBottomMaxY = floatC;
						if (uuid) storeCollision(kColBottom, uuid);
					}
					if (!canSnap)
					{
						updateLastGroundObject(objIn);
						_groundYVelocity = newGroundVel;
					}
					if (isCube && _stateNoAutoJump > 0 && _padRingRelated) _jumpBuffered = false;   // +1600 ring/pad flag
					if (canSnap)
					{
						if (_stateFlipGravity > 0)
						{
							hardFlipGravity();   // stateFlipGravity block (2866)
							m_isRising = true;
							_isOnGround2 = false;
							if (_stateNoAutoJump > 0)
							{
								m_bOnGround = false;
								_jumpBuffered = false;
								_stateRingJump = false;
							}
						}
						else if (isFly && boolD)
							setYVelocityRounded(_groundYVelocity);
					}
					if (plat) exitPlatformerAnimateJump();   // 2.2081 collidedWithObjectInternal :411588 / :411794
					if (shouldBreakBlock) breakSnapped();
					return true;
				}
				else
				{
					// IDA goto LABEL_258: the 0.3 death box is never tested on these
					boolJ = false;
					if (canSnap || !boolD || !flipped)
					{
						if (!flipped && boolH && canSnap)
						{
							const double savedVy = m_dYVel;
							setPositionY(objRect.getMinY() - playerRct.size.height * 0.5f);
							const bool tmp1 = m_bOnGround, tmp2 = _isOnGround2;
							const double tmp3 = _lastLandTime;
							hitGround(nullptr, isFly);
							m_bOnGround = tmp1;
							_isOnGround2 = tmp2;
							_lastLandTime = tmp3;
							if (!isBreakable && !objPassable) updateCollideTop(objRect.getMinY(), object);
							setYVelocityRounded(savedVy);
							// IDA :152106 is MIN (the published decomp's max is wrong)
							setYVelocityRounded(std::min(m_dYVel, _groundYVelocity - 1.0));
							if (_stateFlipGravity > 0)
							{
								hardFlipGravity();   // stateFlipGravity block (2866)
								m_isRising = true;
								_isOnGround2 = false;
								if (_stateNoAutoJump > 0)
								{
									m_bOnGround = false;
									_jumpBuffered = false;
									_stateRingJump = false;
								}
							}
							if (shouldBreakBlock) breakSnapped();
						}
					}
					else
					{
						// IDA :152062: upside down, meeting the underside of an object rising away from it
						const double savedVy = m_dYVel;
						setPositionY(objRect.getMinY() - playerRct.size.height * 0.5f);
						hitGround(object, flipped && isFly);
						updateCollideBottom(objRect.getMinY(), object);
						updateLastGroundObject(objIn);
						_groundYVelocity = newGroundVel;
						setYVelocityRounded(savedVy);
						setYVelocityRounded(std::min(m_dYVel, _groundYVelocity));
					}
				}
			}
		}
	}

	// LABEL_156: in platformer a solid met from the side stops the player instead of killing it
	if (plat) platformerSideCollision(param_f, objIn, object, playerRct, objRect, 5.f, origSnapUpThres, objPassable);

	if (!boolJ || plat || objPassable) return false;
	const Rect smallHitbox = gdRect(0.3f, 0.3f);
	if (!gdIntersects(objRect, smallHitbox)) return false;
	if (canSnap && _lastFlipTime != 0.0 && _totalTime - _lastFlipTime < 0.1)
	{
		if (flipped) setPositionY(floatC + playerRct.size.height * 0.5f);
		else setPositionY(objRect.getMinY() - playerRct.size.height * 0.5f);
		hitGround(object, true);
		_isOnGround2 = false;
		return true;
	}
	if (isSpider && objRect.getMaxX() < smallHitbox.getMaxX() && isSafeSpiderFlip(0.04)) return true;
	if (isBreakable) { breakIt(); return true; }   // IDA :152402
	pl->playerCrashed(this, objIn);
	return true;
}

// gd-re :4298 touchedObject: the 2.1 state blocks
void PlayerObject::touchedObject(GameObject* obj)
{
	if (!obj) return;
	switch (obj->getID())
	{
	case 1755: _stateDartSlide = 2; break;
	case 1813: _stateNoAutoJump = 2; break;
	case 1829:   // only stops a dash (IDA :159708 breaks - no fall-through to 1859)
		if (m_bIsDashing)
		{
			stopDashing();
			_jumpBuffered = false;
		}
		break;
	case 1859: _stateHitHead = 2; break;
	case 2866: _stateFlipGravity = 2; break;
	case 2069:
	case 3645:   // force block / force circle (IDA :159675)
	{
		_stateForce = 2;
		auto* fo = dynamic_cast<EffectGameObject*>(obj);
		const int fid = fo ? fo->pI(530) : 0;
		if (fid > 0)
		{
			if (std::find(_forceIdsSeen.begin(), _forceIdsSeen.end(), fid) != _forceIdsSeen.end()) break;
			_forceIdsSeen.push_back(fid);
		}
		const Vec2 f = calculateForceToTarget(obj);
		_stateForceVector += f;
		const float mag = _stateForceVector.length();
		if (mag > 9999.f) _stateForceVector *= 9999.f / mag;
		break;
	}
	default: break;
	}
}

// ForceBlockGameObject::calculateForceToTarget (IDA :312994): along the block's facing (90 - rotation, +180 flipped Y) or at
// the player (528 relative); 529 fades min (526) .. max (527) by how far into the radius the player is, else the constant 149.
Vec2 PlayerObject::calculateForceToTarget(GameObject* o)
{
	auto* fo = dynamic_cast<EffectGameObject*>(o);
	if (!fo) return Vec2(0.f, 0.f);
	float force = fo->pF(149);
	const bool relative = fo->pB(528), range = fo->pB(529);
	float radius;
	if (o->_radius <= 0.f)
	{
		const Rect r = o->gdObjectRect();
		radius = std::max(r.size.width, r.size.height) * 0.5f;
	}
	else
	{
		radius = o->_radius;
		const float sx = std::fabs(o->gdScaleX()), sy = std::fabs(o->gdScaleY());
		if (sx != 1.f || sy != 1.f) radius *= std::max(sx, sy);
	}
	const Vec2 op = o->getRealPosition();
	const Vec2 d{op.x - getPositionX(), op.y - getPositionY()};
	const bool flipY = o->gdScaleY() < 0.f;
	float angle, t;
	if (relative)
	{
		angle = std::atan2(d.y, d.x) + (flipY ? 0.f : 3.14159265f);
		t = 0.f;
	}
	else
	{
		angle = (90.f - o->getRotation() + (flipY ? 180.f : 0.f)) * (m_bIsPlatformer ? 0.0174532925f : 0.017453f);
		t = 180.f;
	}
	if (range)
	{
		if (relative)
		{
			const float dist = std::sqrt(d.x * d.x + d.y * d.y);
			t = dist >= radius ? 0.f : 1.f - dist / radius;
		}
		else
		{
			const float dx = std::cos(angle), dy = std::sin(angle);
			t = ((d.y * dy + d.x * dx) + radius) / radius * 0.5f;
		}
		const float c = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
		force = fo->pF(526) + (fo->pF(527) - fo->pF(526)) * c;
	}
	return Vec2{std::cos(angle) * force, std::sin(angle) * force};
}

// hardFlipGravity: the -2 is scaled by flipMod AFTER the flip
void PlayerObject::hardFlipGravity()
{
	flipGravity(!m_bGravityFlipped, true);
	setYVelocityRounded(flipMod() * -2.0);
}

// testForMoving: the player stands on an object moving away from it - remember it so
// postCollision can carry the player back onto it.
bool PlayerObject::testForMoving(float dt, GameObject* obj)
{
	if (!obj) return false;
	const Vec2 d = obj->gdMoveDelta();
	if (d.x == 0.f)
	{
		if (d.y == 0.f) return false;
		if (m_bGravityFlipped) { if (d.y < 0.f) return false; }
		else if (d.y > 0.f) return false;
	}
	Rect r = obj->gdObjectRect();
	r.size.height += dt * 5.f;
	if (m_bGravityFlipped) r.origin.y -= dt * 5.f;
	if (gdIntersects(gdRect(), r))
	{
		_collidedObject = obj;
		return true;
	}
	return false;
}

// preCollision (IDA :154018)
void PlayerObject::preCollision()
{
	_groundYVelocity = 0.0;
	_collidedTopMinY = 0.0;   // resetCollisionValues
	_collidedBottomMaxY = 0.0;
	_collidedLeftMaxX = 0.0;   // resetCollisionValues
	_collidedRightMinX = 0.0;
	_wasOnSlope = _onSlope;
	_onSlope = false;
	_isOnGround4 = _isOnGround2;
	// IDA :154031: back on the ground and not sliding, the wall-jump decay starts over (platformer only -
	// the counter never leaves 0 in a classic level)
	if (_isOnGround2 && !_platformerMovingLeft && !_platformerMovingRight && _maybeSlidingTime > 0)
	{
		_maybeSlidingTime = 0;
		_maybeSlidingStartTime = _totalTime;
	}
	if (!_slopeMapArmed) _slopeMapArmed = true;
	else _currentPotentialSlope = nullptr;
	_potentialSlopeMap.clear();
	// the current slope goes in FIRST so the shield walk reaches it before any potential slope
	if (_currentSlope) slopeMapPut(_potentialSlopeMap, gdUid(_currentSlope), _currentSlope);
	if (_currentPotentialSlope) slopeMapPut(_potentialSlopeMap, gdUid(_currentPotentialSlope), _currentPotentialSlope);
}

// postCollision (IDA :158221), classic subset: slope exit, the vertical squeeze, the
// moving-platform / moving-slope carry and the decelerating-platform launch.
void PlayerObject::postCollision(float dt, bool betweenSteps)
{
	// the moving-ground hand-over thresholds below are half of this (Ghidra :~50 of postCollision): the step itself
	// (dt x 4, 1 a whole 60-scaled step) with the impulse fix, else 1, or 0.5 for half a step
	const float stepFactor = _enableImpulseFix ? dt * 4.f : (betweenSteps ? 0.5f : 1.f);
	auto* pl = static_cast<PlayLayer*>(getPlayLayer());
	const bool plat = m_bIsPlatformer;
	const bool flipped = m_bGravityFlipped;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	bool leftBtn = _holdingLeft, rightBtn = _holdingRight;   // IDA :158400 v3 / v4
	if (leftBtn && rightBtn)
	{
		if (_leftPressedFirst) rightBtn = false;
		else leftBtn = false;
	}
	if (_lastGroundObject && !_lastGroundObject->_toggledOn) _lastGroundObject = nullptr;
	if (_currentSlope2 && !_currentSlope2->_toggledOn) _currentSlope2 = nullptr;
	if (_lastGroundObject) _isOnIce = _lastGroundObject->_isIceBlock;
	// IDA :158429 skips the slope's ice for +1960 (m_maybeUpsideDownSlope); m_isOnIce is read by platformer code only
	if (_onSlope && _currentSlope && !_maybeUpsideDownSlope) _isOnIce = _currentSlope->_isIceBlock;

	if (_wasOnSlope != _onSlope && !_onSlope)
	{
		const float slopeVel = _slopeVelocity;
		_slopeEndTime = _totalTime;
		// IDA :158450 reads m_isCurrentSlopeTop (+1859)
		bool v15;
		if (slopeVel < 0.0f && m_dYVel > slopeVel && _isCurrentSlopeTop) v15 = true;
		else if (slopeVel <= 0.0f || m_dYVel >= slopeVel) v15 = false;
		else v15 = !_isCurrentSlopeTop;

		if ((!m_isRising || flying || isBall) && v15)
		{
			float yv = getModifiedSlopeYVel();
			bool allowed = true;
			if (plat)
			{
				// IDA :158466: in platformer the launch comes from how fast the player runs along the
				// slope, and only while a direction is held at speed
				const double v21 = std::fabs(std::tan(_slopeAngle) * _platformerXVelocity) * 1.10000002;
				yv = static_cast<float>(v21 * (yv >= 0.0f ? 1.0 : -1.0));
				allowed = (leftBtn || rightBtn) &&
						  std::fabs(_platformerXVelocity) >= static_cast<float>(static_cast<float>(std::cos(_slopeAngle) * 5.0) - 1.0);
			}
			if (isBoostValid(yv) && allowed) boostPlayer(yv);
		}
		else
		{
			const bool skip = flipped ? (slopeVel <= 0.0f) : (slopeVel >= 0.0f);
			if (!skip && !m_isRising && !_jumpBuffered && !_stateRingJump && _isCurrentSlopeTop == flipped)
			{
				m_bOnGround = false;
				setYVelocityRounded(-_currentSlopeYVelocity * (double)flipMod());
				_isOnGround2 = false;
				if (plat) runRotateAction();   // IDA :158503 (the classic port leaves it out)
			}
		}
		// IDA :158507 (LABEL_45): leaving the slope ends a slide unless the player is still holding the way it was
		// sliding; it then keeps its speed as a push
		if (_maybeSlopeForce > 0.0)
		{
			const bool reset = leftBtn ? (_isSlidingRight || rightBtn) : (rightBtn && !_isSlidingRight);
			if (reset)
			{
				_isSliding = false;
				_maybeSlopeForce = 0.0;
				_isMoving = true;
			}
		}
		_currentSlopeYVelocity = 0.0;
		_slopeVelocity = 0.f;
		_slopeRotation = 0.0;
		_currentSlope = nullptr;
	}

	// The vertical squeeze (IDA :158529; factor 0.8 in platformer, else 0.7), also skipped when the ceiling it was seated by
	// is on the far side of where it was. Only the slope push and the escape walk are platformer-only.
	if (_collidedTopMinY != 0.0 && _collidedBottomMaxY != 0.0 && !_disablePlayerSqueeze)
	{
		const float factor = plat ? 0.8f : 0.7f;
		const Rect pr = gdRect();
		const float gap = std::fabs(static_cast<float>(_collidedTopMinY - _collidedBottomMaxY));
		bool notSqueezed = false;
		if (gap == 0.0f) notSqueezed = true;
		else if (flipped) { if (_collidedTopMinY > getPositionY()) notSqueezed = _collidedTopMinY > m_prevPos.y; }
		else if (_collidedTopMinY < getPositionY()) notSqueezed = _collidedTopMinY < m_prevPos.y;
		bool slopePush = false;
		if (plat && _currentSlope && gap >= pr.size.height * factor && gap <= pr.size.height)
		{
			GameObject* sl = _currentSlope;
			if (gdIntersects(pr, sl->gdObjectRect()))
			{
				const bool ft = sl->gdSlopeFloorTop();
				const float sgn = ((sl->_slopeUphill && !ft) || (!sl->_slopeUphill && ft)) ? -1.f : 1.f;
				_platformerXVelocity = 0.0;
				setPositionX(m_prevPos.x + sgn * dt);
				slopePush = true;
			}
		}
		if (!slopePush && !notSqueezed && gap < factor * pr.size.height && !(plat && platformerSqueezeEscape(true)) && !_ignoreDamage)
		{
			pl->destroyPlayer(this, nullptr);
			return;
		}
	}
	// One object in both the top and the bottom log (2.2081 :418011, after the squeeze test whichever way it went; IDA
	// :158685): the player is inside it
	if (sameObjectInLogs(_collisionLogTop, _collisionLogBottom))
		{
			setPosition(m_prevPos);   // setPosition(m_lastPosition) (vtable +0xb8)
			if (!_ignoreDamage)       // (else GD sets m_maybeIsColliding: only the editor's damage flash reads it)
			{
				pl->playerCrashed(this, nullptr);
			}
			return;
		}

	// Platformer (IDA :158530 - :158922): the horizontal squeeze and then the ground carrying the player sideways.
	bool carriedX = false;   // v91
	if (plat)
	{
		// horizontal squeeze (IDA :158716)
		if (_collidedLeftMaxX != 0.0 && _collidedRightMinX != 0.0)
		{
			const Rect pr = gdRect();
			const float gap = std::fabs(static_cast<float>(_collidedRightMinX - _collidedLeftMaxX));
			if (gap != 0.0f)
			{
				bool skip;
				if (_platformerXVelocity < 0.0) skip = _collidedLeftMaxX > getPositionX() && _collidedLeftMaxX > m_prevPos.x;
				else skip = _collidedRightMinX < getPositionX() && _collidedRightMinX < m_prevPos.x;
				if (!skip && gap < pr.size.width - _vehicleSize * 5.f && !platformerSqueezeEscape(false) && !_ignoreDamage)
				{
					pl->destroyPlayer(this, nullptr);
					return;
				}
			}
		}
		// one object in both the left and the right log (2.2081 :418275, LAB_14038e40c: platformer only, after the
		// horizontal squeeze test)
		if (sameObjectInLogs(_collisionLogLeft, _collisionLogRight))
			{
				setPosition(m_prevPos);   // setPosition(m_lastPosition) (vtable +0xb8)
				if (!_ignoreDamage)       // (else GD sets m_maybeIsColliding: only the editor's damage flash reads it)
				{
					pl->playerCrashed(this, nullptr);
				}
				return;
			}

		// the ground carries the player sideways (IDA :158849)
		if (_currentSlope2) _preLastGroundObject = _currentSlope2;
		GameObject* carrier = _preLastGroundObject;
		if ((_lastGroundObject && _isOnGround2) || carrier)
		{
			if (!carrier) carrier = _lastGroundObject;
			if (!carrier->_isNonStickX)
			{
				// (+ the scale delta of a scale-stick object, which OpenDash's moves do not carry separately)
				const Vec2 d = carrier->gdMoveDelta();
				const float dx = _isSideways ? d.y : d.x;
				_scaleXRelated = dx;
				_scaleXRelated2 = dx;
				const float off = static_cast<float>(_scaleXRelated);
				if (_isSideways) setPositionY(getPositionY() + off);
				else setPositionX(getPositionX() + off);
				carriedX = true;
				_physDeltaRelated = _physDeltaRelated + static_cast<float>(dt / 60.0);
			}
		}
		performSlideCheck();
		if (!_isOnGround2) _preLastGroundObject = nullptr;
	}

	// Moving platform carry: a ground object that sank this tick is followed down while the gap stays under dt * 5
	// (10 in platformer, 20 for an extra-sticky one)
	{
		bool movedDown = false;
		// IDA :158932 tests +1108 (m_isNonStickY) - the classic port reads m_isPassable
		if (_lastGroundObject && !_currentSlope2 && !(plat ? _lastGroundObject->_isNonStickY : _lastGroundObject->_isPassable))
		{
			// (sideways: the move along x, the gravity axis)
			const Vec2 d = _lastGroundObject->gdMoveDelta();
			const float da = _isSideways ? d.x : d.y;
			if (d.x != 0.f || d.y != 0.f) movedDown = flipped ? (da > 0.f) : (da < 0.f);
		}
		if (_collisionLogBottom.empty() || movedDown)
		{
			GameObject* obj = _lastGroundObject;
			_collidingBetweenSteps = false;
			_lastGroundObject = nullptr;
			if (obj && movedDown)
			{
				float tol = plat ? 10.f : 5.f;
				if (plat && obj->_isExtraSticky) tol = 20.f;   // IDA :158976 (+1112)
				const float reach = dt * tol;
				const Rect objRect = obj->gdObjectRect();
				const Rect pr = gdRect();
				Rect ext = objRect;
				if (_isSideways) ext.size.width += reach; else ext.size.height += reach;
				bool close;
				if (flipped)
				{
					close = (objRect.getMinY() - pr.getMaxY()) < reach;
					if (_isSideways) ext.origin.x -= reach; else ext.origin.y -= reach;
				}
				else
					close = (pr.getMinY() - objRect.getMaxY()) < reach;
				const bool useCollided = !gdIntersects(pr, ext) && _collidedObject;
				const bool doCarry = (gdIntersects(pr, ext) || _collidedObject) && close;
				if (doCarry && useCollided) obj = _collidedObject;
				if (doCarry)
				{
					_collidingBetweenSteps = true;
					collidedWithObject(0.f, obj, Rect(), true);   // the sideways-aware entry
					if (isDead()) return;
				}
			}
		}
	}

	// ...and the slope the player stands on; also clears _currentSlope2 once there is no bottom collision
	// any more.
	{
		bool movedDown = false;
		if (_currentSlope2 && !(plat ? _currentSlope2->_isNonStickY : _currentSlope2->_isPassable))
		{
			const Vec2 d = _currentSlope2->gdMoveDelta();
			const float da = _isSideways ? d.x : d.y;
			if (d.x != 0.f || d.y != 0.f) movedDown = flipped ? (da > 0.f) : (da < 0.f);
		}
		if (_collisionLogBottom.empty() || movedDown)
		{
			GameObject* obj = _currentSlope2;
			_collidingBetweenSteps = false;
			_currentSlope2 = nullptr;
			if (movedDown && obj)
			{
				_collidingBetweenSteps = true;
				collidedWithSlope(0.f, obj, true);   // the sideways-aware entry
				if (isDead()) return;
			}
		}
	}

	// A platform that decelerates throws the player (IDA :159072) - unless its ground object said
	// "don't boost" (+stateBoostX, updateLastGroundObject).
	{
		const double prev = _prevGroundYVelocity;
		if (prev != 0.0 && _stateBoostX <= 0)
		{
			const double cur = _groundYVelocity;
			if (stepFactor * 0.5f < static_cast<float>(std::fabs(prev - cur)))
			{
				const bool go = flipped ? (prev < -5.0 && cur > prev) : (prev > 5.0 && cur < prev);
				if (go)
				{
					double v = prev;
					if (v > 20.0) v = 20.0;
					else if (v < -20.0) v = -20.0;
					_prevGroundYVelocity = v;
					const bool already = flipped ? (m_dYVel < v) : (m_dYVel > v);
					if (!already) boostPlayer(static_cast<float>(v));
					_currentSlope2 = nullptr;
					_lastGroundObject = nullptr;
				}
			}
		}
	}

	if (plat)
	{
		// IDA :159119. Stepping off ground that was carrying the player sideways throws it with that speed (after 0.05 s
		// carried); a wall that was pushing the player at more than 5 and slows down hands its speed over.
		const double carry = _scaleXRelated3;
		if (carry != 0.0 && !_isOnGround2 && _stateBoostY <= 0 && !carriedX && _physDeltaRelated > 0.0500000007)
		{
			if (stepFactor * 0.5f < static_cast<float>(std::fabs(carry - _scaleXRelated2)))
			{
				const double v132 = carry * 0.899999976 / dt;
				_platformerXVelocity = v132 + _platformerXVelocity;
				if (std::fabs(static_cast<float>(v132)) >= 2.0f)
				{
					_maybeHasStopped = true;
					_xVelocityRelated = static_cast<float>(_platformerXVelocity);
				}
				_scaleXRelatedTime = 0.0;
			}
		}
		double v135 = _scaleXRelated5;
		if (v135 != 0.0 && _maybeStateForce2 <= 0)
		{
			const double v136 = _scaleXRelated4;
			const bool fromLeft = _collidingWithLeft && v135 > 5.0 && v136 < v135;
			const bool fromRight = _collidingWithRight && v135 < -5.0 && v136 > v135;
			if (stepFactor * 0.5f < static_cast<float>(std::fabs(v135 - v136)) && (fromLeft || fromRight))
			{
				if (v135 > 50.0) v135 = 50.0;
				else if (v135 < -50.0) v135 = -50.0;
				_scaleXRelated5 = v135;
				if ((_collidingWithLeft && _platformerXVelocity <= v135) || (_collidingWithRight && _platformerXVelocity >= v135))
				{
					_platformerXVelocity = v135;
					_affectedByForces = true;
					_isAccelerating = true;   // +1858
				}
				_collidingWithLeft = nullptr;
				_collidingWithRight = nullptr;
			}
		}
		// the left/right collision logs are "this tick's" (reset by resetCollisionLog)
		if (_lastCollisionLeft < 0) _collidingWithLeft = nullptr;
		if (_lastCollisionRight < 0) _collidingWithRight = nullptr;
		// IDA :159176: the bookkeeping of the carry
		const double x2 = _scaleXRelated2;
		if (x2 != 0.0) _scaleXRelatedTime = _totalTime;
		if (_scaleXRelated3 == 0.0 || x2 != 0.0) _scaleXRelated3 = x2;
		else if (_totalTime - _scaleXRelatedTime >= 0.0333333351) _scaleXRelated3 = 0.0;
		_scaleXRelated2 = 0.0;
		_scaleXRelated5 = _scaleXRelated4;
		_scaleXRelated4 = 0.0;
		if (!carriedX) _physDeltaRelated = 0.0;
		if (_isOnGround2) _maybeHasStopped = false;
		// IDA :159209: off every slope, the "slope I am colliding with" is forgotten
		if (!_onSlope && !_wasOnSlope) _collidingWithSlopeId = 0;
		--_reverseRelated;
	}

	_collidedObject = nullptr;   // IDA :159177
	_prevGroundYVelocity = _groundYVelocity;   // IDA :159186
	_groundYVelocity = 0.0;
}

// gd-re :1046 boostPlayer + IDA :147558 (a boosted cube spins backwards at 180 / 0.86667 deg/s)
void PlayerObject::boostPlayer(float yVelocity)
{
	m_isRising = true;
	_isOnGround2 = false;
	m_bOnGround = false;
	_shouldTryPlacingCheckpoint = true;
	_isAccelerating = true;
	setYVelocityRounded(yVelocity);
	// (isFlying includes the swing)
	if (!m_bIsDashing && _currentGamemode != PlayerGamemodeShip && _currentGamemode != PlayerGamemodeUFO &&
		_currentGamemode != PlayerGamemodeWave && _currentGamemode != PlayerGamemodeSwing && _currentGamemode != PlayerGamemodeBall &&
		_currentGamemode != PlayerGamemodeRobot && _currentGamemode != PlayerGamemodeSpider)
	{
		stopRotation();
		const float v3 = _vehicleSize == 1.f ? 0.86667f : 0.66667f;
		_rotSpeed = -180.f * flipMod() / v3;
		_isRotating = true;
	}
	setLastGroundPos(getPosition());
}

// gd-re :1793 isBoostValid
bool PlayerObject::isBoostValid(float yVelocity) const
{
	if (m_bGravityFlipped)
	{
		if (!_isCurrentSlopeTop && _slopeFlipGravityRelated) return yVelocity > m_dYVel;
		return yVelocity < m_dYVel;
	}
	if (!_isCurrentSlopeTop || !_slopeFlipGravityRelated) return yVelocity > m_dYVel;
	return yVelocity < m_dYVel;
}

// IDA :142596: the launch scales with the time on the slope - full after 0.1 s, else max(t * 10, 0.4)
float PlayerObject::getModifiedSlopeYVel() const
{
	const double diff = _totalTime - _slopeStartTime;
	double mult = 1.0;
	if (diff < 0.1) mult = std::max(diff * 10.0, 0.4);
	return static_cast<float>(_slopeVelocity * mult);
}

// IDA :144811 updateSlopeRotation
void PlayerObject::updateSlopeRotation(float dt)
{
	const float v4 = static_cast<float>(_slopeRotation * 57.2957802);
	float target = convertToClosestRotation(v4);
	// IDA :144818: sliding down a slope steeper than 80 degrees the player stays upright
	if (m_bIsPlatformer && _maybeChangedDirectionAngle > 80.0 && (_platformerMovingLeft || _platformerMovingRight)) target = 0.f;
	updateRotationTo(dt, target);
}

void PlayerObject::resetSlopeState()
{
	_onSlope = _wasOnSlope = false;
	_currentSlope = _currentSlope2 = _currentPotentialSlope = nullptr;
	_potentialSlopeMap.clear();
	_slopeMapArmed = false;
	_collidingWithSlopeId = -1;
	_slopeVelocity = 0.f;
	_slopeRotation = 0.0;
	_slopeAngleRadians = _slopeAngle = 0.f;
	_slopeClampedMin = _slopeClampedMax = false;
	_slopeSnapY = 0.0;
	_isCurrentSlopeTop = false;
	_slopeFlipGravityRelated = false;
	_slopeRadiusExtra = 0.f;
	_currentSlopeYVelocity = 0.0;
	_maybeUpsideDownSlope = false;
	_slopeStartTime = _slopeEndTime = 0.0;
	_yVelBeforeSlope = 0.0;
	_gameModeChangedTime = 0.0;
	_collidedTopMinY = _collidedBottomMaxY = 0.0;
	_groundYVelocity = _prevGroundYVelocity = 0.0;
	_lastGroundObject = _collidedObject = nullptr;
	_collidingBetweenSteps = false;
	_collisionLogTop.clear(); _collisionLogBottom.clear(); _collisionLogLeft.clear(); _collisionLogRight.clear();
	_stateNoAutoJump = _stateDartSlide = _stateHitHead = _stateFlipGravity = 0;   // resetStateVariables
	_stateOnGround = 0;   // resetObject (2.2081 :419362, the qword at +0xadc)
	_stateForce = 0; _stateForceVector = Vec2(0.f, 0.f); _forceIdsSeen.clear();
}

// gd-re :2250 preSlopeCollision / IDA :154084: a slope's vertical wall and flat top/bottom face are solid 1-unit strips met through
// collidedWithObjectInternal; a slope met nowhere else becomes a potential slope (shield map). True = the ramp itself is not collided.
bool PlayerObject::preSlopeCollision(float dt, GameObject* object)
{
	const int uid = gdUid(object);
	if (uid == _collidingWithSlopeId) return false;
	Rect slopeRect = object->gdObjectRect();
	const Rect pr = gdRect();
	const bool checksLeftEdge = object->gdSlopeWallLeft();
	const bool checksTopEdge = object->gdSlopeFloorTop();
	const bool plat = m_bIsPlatformer;
	const float slopeInset = (plat && (_onSlope || _wasOnSlope)) ? 5.f : 0.f;
	// the slope's own move this tick (IDA :154084; the y component for a sideways player)
	const float movementAlongSlope = _isSideways ? object->gdMoveDelta().y : object->gdMoveDelta().x;
	const float frameMove = static_cast<float>(m_playerSpeed * m_dXVel * dt);
	bool handled = false;
	float edgeInset = 0.f;
	if (checksLeftEdge)
	{
		// a reversed player (+1970) checks the left edge only while the slope outruns it
		const bool canCheckLeft = !_isGoingLeft || plat || movementAlongSlope < frameMove;
		if (canCheckLeft && getPositionX() <= slopeRect.origin.x && getPositionX() != slopeRect.origin.x)
		{
			edgeInset = (_isGoingLeft && !plat) ? 1.f : 0.f;
			const float yInset = slopeInset + edgeInset;
			const Rect edgeRect(slopeRect.origin.x, slopeRect.origin.y + yInset, 1.f, slopeRect.size.height - (yInset * 2.f));
			handled = true;
			if (gdIntersects(pr, edgeRect)) collidedWithObjectInternal(dt, object, edgeRect, false);
		}
	}
	else
	{
		const bool canCheckRight = _isGoingLeft || plat || frameMove < movementAlongSlope;
		if (canCheckRight && slopeRect.getMaxX() < getPositionX())
		{
			edgeInset = (!_isGoingLeft && !plat) ? 1.f : 0.f;
			const float x = slopeRect.origin.x + slopeRect.size.width - 1.f;
			const float yInset = slopeInset + edgeInset;
			const Rect edgeRect(x, slopeRect.origin.y + yInset, 1.f, slopeRect.size.height - (yInset * 2.f));
			handled = true;
			if (gdIntersects(pr, edgeRect)) collidedWithObjectInternal(dt, object, edgeRect, false);
		}
	}
	slopeRect.size.width -= edgeInset * 2.f;
	if (checksTopEdge)
	{
		const Rect r(slopeRect.origin.x + edgeInset, slopeRect.origin.y + slopeRect.size.height - 1.f, slopeRect.size.width, 1.f);
		if (r.origin.y + r.size.height <= getPositionY())
		{
			handled = true;
			if (gdIntersects(pr, r)) collidedWithObjectInternal(dt, object, r, false);
		}
	}
	else
	{
		const Rect r(slopeRect.origin.x + edgeInset, slopeRect.origin.y, slopeRect.size.width, 1.f);
		if (getPositionY() <= r.origin.y + r.size.height)
		{
			handled = true;
			if (gdIntersects(pr, r)) collidedWithObjectInternal(dt, object, r, false);
		}
	}
	// IDA :154234 (LABEL_36): `+1377 = 0` comes BEFORE the isOnSlope test (platformer only until a
	// classic sweep has run it)
	if (!handled && _onSlope && plat) _slopeMapArmed = false;
	if (!handled && !_onSlope)
	{
		_slopeMapArmed = false;
		slopeMapPut(_potentialSlopeMap, uid, object);
		GameObject* cur = _currentPotentialSlope;
		if (cur)
		{
			const bool checksTopEdgeCurrent = cur->gdSlopeFloorTop();
			const bool currentIsPreferred = (!cur->_slopeUphill || checksTopEdgeCurrent);
			const bool objectIsPreferred = (!object->_slopeUphill || checksTopEdge);
			if (currentIsPreferred && objectIsPreferred)
			{
				// IDA :154245: the LEFTMOST of two preferred slopes stays the potential one
				if (cur->getRealPosition().x > object->getRealPosition().x) _currentPotentialSlope = object;
			}
			else if (cur->_slopeUphill && !checksTopEdgeCurrent && object->getRealPosition().x > cur->getRealPosition().x)
				_currentPotentialSlope = object;
		}
		else
			_currentPotentialSlope = object;
	}
	if (!gdIntersects(slopeRect, pr)) handled = true;
	return handled;
}

// gdp collidedWithSlopeInternal / IDA :157104
void PlayerObject::collidedWithSlope(float dt, GameObject* slope, bool forced)
{
	if (!slope || slope->_isTrigger) return;
	if (_isSideways) { handleRotatedCollisionInternal(dt, slope, Rect(), false, forced, true); return; }
	collidedWithSlopeInternal(dt, slope, forced);
}

void PlayerObject::collidedWithSlopeInternal(float dt, GameObject* object, bool forced)
{
	if (!forced && preSlopeCollision(dt, object)) return;
	if (isDead()) return;
	auto* pl = static_cast<PlayLayer*>(getPlayLayer());
	const bool flipped = m_bGravityFlipped;
	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isDart = _currentGamemode == PlayerGamemodeWave;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool isFlying = isShip || isBird || isDart || _currentGamemode == PlayerGamemodeSwing;   // PlayerObject::isFlying
	const int uid = gdUid(object);

	const Rect pr = gdRect();
	const Rect objRect = object->gdObjectRect();
	const float playerRadius = pr.size.height / 2.0f;
	// the slope's move this tick, (x, y) swapped for a sideways player (IDA :157104)
	Vec2 slopeMoveSpeed = object->gdMoveDelta();
	if (_isSideways) std::swap(slopeMoveSpeed.x, slopeMoveSpeed.y);
	const bool slopeOutpaces = slopeMoveSpeed.x > m_playerSpeed * m_dXVel * dt;
	const bool sFloorTop = object->gdSlopeFloorTop();
	const bool plat = m_bIsPlatformer;
	const bool goingLeft = plat ? _platformerXVelocity < 0.0 : _isGoingLeft;
	const bool slopeUphill = object->_slopeUphill ^ !goingLeft;
	const bool playerUphill = slopeUphill ^ (flipped != _isSideways) ^ slopeOutpaces;
	const int fm = flipped ? -1 : 1;
	const int upsideMod = flipped ? -1 : 1;
	const float slopeYVelocity = (objRect.size.height * m_playerSpeed * static_cast<float>(m_dXVel)) / objRect.size.width;
	float float_g = playerUphill ? (_wasOnSlope ? 4.0f : 1.0f) : 0.0f;
	const bool slopeTopRelated = playerUphill && _isCurrentSlopeTop == sFloorTop && flipped == sFloorTop;
	if (_wasOnSlope && _slopeVelocity * fm > 0.0f && (slopeTopRelated || _currentSlopeYVelocity > slopeYVelocity))
	{
		return;
	}
	const bool slopeMoveDown = upsideMod * slopeMoveSpeed.y < 0;
	if (slopeMoveDown || forced) float_g += std::min(std::fabs(slopeMoveSpeed.y), dt * (plat ? 10.f : 5.f));
	const float sAngle = object->gdSlopeAngle();
	const float playerRadOnSlope = playerRadius / std::cos(sAngle);
	const float playerRadOnPrevSlope = playerRadius / std::cos(static_cast<float>(_slopeRotation));
	const float onSlopeThreshold = getPositionY() - upsideMod * (playerRadOnPrevSlope + float_g);
	if (_wasOnSlope)
	{
		// IDA :157377: the "above the slope" test belongs to the not-upside-down branch
		if (flipped)
		{
			if (onSlopeThreshold < objRect.origin.y) { return; }
		}
		else if (onSlopeThreshold > objRect.getMaxY())
		{
			return;
		}
	}
	else
	{
		Rect exitRect = objRect;
		exitRect.origin.y += 1.0f;
		exitRect.size.height -= 2.0f;
		if (!gdIntersects(pr, exitRect)) { return; }
	}
	const Vec2 playerPos = getPosition();
	const float minY = objRect.getMinY(), maxY = objRect.getMaxY();
	const bool isNewSlope = _wasOnSlope && _collidingWithSlopeId != uid && _isCurrentSlopeTop != sFloorTop;
	const float newSlopeScalar = (isNewSlope && !plat) ? _vehicleSize * 20.f : 0.f;
	const float sy = object->gdSlopeYPos(playerPos.x);
	float newPlayerY = sy + (playerRadOnSlope - newSlopeScalar) * (sFloorTop ? -1.f : 1.f);
	bool bool_e, bool_f;
	if (sFloorTop)
	{
		const float temp = minY - playerRadius + newSlopeScalar;
		newPlayerY = std::max(newPlayerY, temp);
		bool_f = (newPlayerY == temp);
		newPlayerY = std::min(newPlayerY, maxY);
		bool_e = (newPlayerY == maxY);
	}
	else
	{
		const float temp = maxY + playerRadius - newSlopeScalar;
		newPlayerY = std::min(newPlayerY, temp);
		bool_f = (newPlayerY == temp);
		newPlayerY = std::max(newPlayerY, minY);
		bool_e = (newPlayerY == minY);
	}
	bool collidedSlope, bool_i;
	const bool slopeUpsideDown = flipped != sFloorTop;
	const bool bool_b = !slopeUpsideDown && _jumpBuffered && isFlying && (!playerUphill || plat);
	auto killedBySlope = [&]() {
		pl->destroyPlayer(this, object);
	};
	if (slopeUpsideDown)
	{
		// IDA :157625: p goes AFTER the sign flip; the flying override only applies when not uphill
		float float_p = playerUphill ? 0.f : float_g;
		if (!playerUphill && isFlying && _jumpBuffered) float_p = _wasOnSlope ? 2.0f : 1.0f;
		collidedSlope = !_onSlope && !isNewSlope && (!isFlying || plat || !playerUphill) &&
						upsideMod * playerPos.y > upsideMod * newPlayerY - float_p;
		if (upsideMod * playerPos.y > upsideMod * newPlayerY) collidedSlope = true;
		bool_i = (isFlying || isBall) && !_jumpBuffered && playerUphill && _wasOnSlope && !plat;
		// IDA :157640: pushed out only in a safe state; otherwise dies if more than 2 units inside
		if (collidedSlope && !isFlying && !isBall && !plat && _stateHitHead <= 0)
		{
			if (isSafeMode(0.1f) || isSafeFlip(0.1f))
			{
				setPositionY(newPlayerY);
				const double newVel = flipped ? std::max(m_dYVel, 2.0) : std::min(m_dYVel, -2.0);
				setYVelocityRounded(newVel);
			}
			else
			{
				const bool deepInside = flipped ? ((playerPos.y + 2.f) < newPlayerY) : ((playerPos.y - 2.f) > newPlayerY);
				if (deepInside && !_ignoreDamage) killedBySlope();
			}
			m_bOnGround = false;
			_isOnGround2 = false;
			return;
		}
	}
	else
	{
		const bool bool_h = playerUphill ? (!isNewSlope && !_onSlope && (!m_isRising || isFlying) && (!isShip || !_jumpBuffered))
										 : (forced || slopeMoveDown);
		collidedSlope = true;
		if (upsideMod * playerPos.y >= upsideMod * newPlayerY)
		{
			collidedSlope = false;
			// IDA :157505: float_g is added AFTER the sign flip
			if (bool_h && upsideMod * playerPos.y < upsideMod * newPlayerY + float_g)
				collidedSlope = isBird ? (upsideMod * m_dYVel <= 0.0) : true;
		}
		bool_i = bool_b && (plat ? !isNewSlope : true);   // IDA :157640 (LABEL_120): v116 = 1 outside platformer, !v45 in it
	}
	if (collidedSlope && !_ignoreDamage &&
		(object->_slopeIsHazard || (!plat && _stateHitHead <= 0 && (isNewSlope || (isDart && _stateDartSlide <= 0)))))
	{
		killedBySlope();
		return;
	}
	// fVar31 (2.2081 :412617): the snap y in the unturned frame while gameplay is sideways
	float snapUnturned = newPlayerY;
	if (_isSideways && object->_rotOv.on) snapUnturned = static_cast<float>(static_cast<double>(newPlayerY) - object->_rotOv.dy);
	if (_wasOnSlope)
	{
		if ((_slopeSnapY == newPlayerY || (_isSideways && _blackOrbRelated == snapUnturned)) &&
			(!plat || std::fabs(_platformerXVelocity) >= 0.1f))   // (0.10000000149, 2.2081 :412649)
		{
			return;
		}
		if (slopeMoveSpeed.y != 0.0f && ((bool_f && _slopeClampedMin) || (bool_e && _slopeClampedMax)))
		{
			if (!m_bIsDashing && (!plat || std::fabs(_platformerXVelocity) > 0.1f)) return;
		}
	}
	// IDA :157953 (LABEL_223, platformer only): a landing still has to TOUCH the slope - its rect against
	// the player's grown by 2 sideways and 10 vertically
	if (plat && collidedSlope)
	{
		const Rect grown(pr.origin.x - 2.f, pr.origin.y - 10.f, pr.size.width + 4.f, pr.size.height + 20.f);
		collidedSlope = gdIntersects(objRect, grown);
	}
	if (!collidedSlope || (playerUphill && isDart && _jumpBuffered && flipped == sFloorTop)) return;

	_currentSlope = object;
	// IDA :157735: +345 = +346 - the slope landed on stays in the next tick's potential map (platformer
	// only until a classic sweep has run it)
	if (plat) _currentPotentialSlope = _currentSlope;
	_slopeAngleRadians = sAngle;
	slopeMapPut(_potentialSlopeMap, uid, object);
	_slopeClampedMin = bool_f;
	_slopeClampedMax = bool_e;
	_slopeSnapY = newPlayerY;
	_blackOrbRelated = snapUnturned;
	_isCurrentSlopeTop = sFloorTop;
	_collidingWithSlopeId = uid;
	_slopeFlipGravityRelated = playerUphill;
	_slopeRadiusExtra = playerRadOnSlope - playerRadius;
	const int someMod = fm * (!playerUphill ? -1 : 1) * (slopeOutpaces ? -1 : 1) * (goingLeft ? -1 : 1) * (_isSideways ? -1 : 1);
	const float oldSlopeRotation = static_cast<float>(_slopeRotation);
	_slopeRotation = _slopeAngleRadians * someMod;
	setPositionY(newPlayerY);
	_onSlope = true;
	if (!_wasOnSlope)
	{
		_slopeStartTime = _totalTime;
		_yVelBeforeSlope = m_dYVel;
	}
	_maybeUpsideDownSlope = slopeUpsideDown;
	if (!bool_i)
	{
		if (slopeUpsideDown)
		{
			setYVelocityRounded(upsideMod * m_dYVel > 0 ? 0 : m_dYVel);
			m_bOnGround = false;
			_isOnGround2 = false;
			updateCollide(kColTop, object);
		}
		else
		{
			const double oldVelocity = m_dYVel;
			hitGround(object, false);
			// IDA :157820: the pre-landing velocity survives only when moving at > 5 TOWARDS the slope
			if (upsideMod * oldVelocity > 5.0) setYVelocityRounded(oldVelocity);
			// IDA :157827 (LABEL_239): in platformer a hard landing on a slope steeper than 40 degrees halves a
			// rightward x velocity
			if (plat && std::fabs(_slopeAngleRadians * 57.296f) > 40.f && oldVelocity < -5.0 && _platformerXVelocity > 0.0)
				_platformerXVelocity = _platformerXVelocity * 0.5;
			updateCollide(kColBottom, object);
			_currentSlope2 = object;
			_slopeAngle = sAngle;
			_slopeSlidingMaybeRotated = object->_slopeUphill ^ _isSideways;
			// IDA :157850: landing on a slope that faces the player up past 1 rad spends the slide jumps
			if (plat && _slopeSlidingMaybeRotated && _slopeAngle >= 1.0f) _maybeSlidingTime = 3;
		}
	}
	// IDA :157868 and LABEL_269: two velocity floors, the sense picked by isUpsideDown
	if (slopeUpsideDown && isFlying && playerUphill && !_jumpBuffered && (flipped ? m_dYVel < 2.0 : m_dYVel > -2.0))
		setYVelocityRounded(fm * -2.0);
	if (bool_b && (flipped ? m_dYVel > -2.0 : m_dYVel < 2.0)) setYVelocityRounded(fm * 2.0);
	_currentSlopeYVelocity = slopeYVelocity;
	// IDA :157922: min(0.8/angle, 1.1) * 1.4 * slopeYVelocity, negated uphill (unless outpacing), * flipMod
	float v100 = 0.8f / sAngle;
	if (v100 >= 1.1f) v100 = 1.1f;
	float sv = (slopeYVelocity * 1.4f) * v100;
	if (playerUphill && !(slopeOutpaces && flipped != slopeUphill)) sv = -sv;
	sv = sv * static_cast<float>(fm);
	_slopeVelocity = sv;
	if (slopeUpsideDown && plat && isBird) _jumpBuffered = false;
	if (isFlying || isBall)
	{
		_slopeVelocity *= 0.75f;
		// a ball on a slope spins faster, by 1/cos(slope angle) (IDA :157927)
		if (isBall && oldSlopeRotation != static_cast<float>(_slopeRotation))
		{
			float ballRot = 1.0f / std::cos(static_cast<float>(_slopeRotation));
			if (ballRot > 2.0f) ballRot = (ballRot - 1.0f) * 0.7f + 1.0f;
			stopRotation();
			runBallRotation(ballRot);
		}
	}
	// IDA :157921: the collision ends in updateSlopeRotation for every non-ball, so the slope slerp runs
	// twice per tick (here and in updateRotation).
	if (!isBall) updateSlopeRotation(dt);
}

// GD switchedToMode: the old mode's toggle(false), then the new mode's toggle(true). Leaving
// ship/UFO/wave/spider STARTS the cube spin; the ball keeps its angle on entry.
void PlayerObject::applyModeSwitchRotation(PlayerGamemode prev, PlayerGamemode next)
{
	_modeSwitchStartsSpin = false;
	if (prev == next) return;
	switch (prev)
	{
	case PlayerGamemodeShip: case PlayerGamemodeUFO: case PlayerGamemodeWave: case PlayerGamemodeSpider:
		stopRotation();
		setRotation(0.f);
		_modeSwitchStartsSpin = true;
		break;
	case PlayerGamemodeBall:
		setRotation(m_bGravityFlipped ? 180.f : 0.f);
		stopRotation();
		break;
	case PlayerGamemodeSwing:
		// toggleSwingMode(false) (IDA :152569): stopRotation, rotation 0, then resetPlayerIcon and
		// rotation 180 upside down (+1967); the cube spin then runs (_modeSwitchStartsSpin)
		stopRotation();
		setRotation(m_bGravityFlipped ? 180.f : 0.f);
		_modeSwitchStartsSpin = true;
		break;
	case PlayerGamemodeRobot:
		stopRotation();
		setRotation(0.f);
		break;
	default: break;
	}
	switch (next)
	{
	case PlayerGamemodeShip: case PlayerGamemodeUFO: case PlayerGamemodeWave: case PlayerGamemodeRobot:
	case PlayerGamemodeSpider: case PlayerGamemodeSwing:
		stopRotation();
		setRotation(0.f);
		_modeSwitchStartsSpin = false;
		break;
	case PlayerGamemodeBall:
		stopRotation();
		_modeSwitchStartsSpin = false;
		break;
	default: break;
	}
}

// the mode a portal type switches to (GD's switchedToMode / toggle*Mode pairs: 5 ship, 0x10 ball, 0x13 UFO, 0x1a wave,
// 0x1b robot, 0x21 spider, 0x29 swing; anything else - the cube portal 6 - leaves every vehicle)
static PlayerGamemode gamemodeForPortal(GameObjectType type)
{
	switch (type)
	{
	case kGameObjectTypeShipPortal: return PlayerGamemodeShip;
	case kGameObjectTypeBallPortal: return PlayerGamemodeBall;
	case kGameObjectTypeUfoPortal: return PlayerGamemodeUFO;
	case kGameObjectTypeWavePortal: return PlayerGamemodeWave;
	case kGameObjectTypeRobotPortal: return PlayerGamemodeRobot;
	case kGameObjectTypeSpiderPortal: return PlayerGamemodeSpider;
	case kGameObjectTypeSwingPortal: return PlayerGamemodeSwing;
	default: return PlayerGamemodeCube;
	}
}

static GameObjectType portalForGamemode(PlayerGamemode mode)
{
	switch (mode)
	{
	case PlayerGamemodeShip: return kGameObjectTypeShipPortal;
	case PlayerGamemodeBall: return kGameObjectTypeBallPortal;
	case PlayerGamemodeUFO: return kGameObjectTypeUfoPortal;
	case PlayerGamemodeWave: return kGameObjectTypeWavePortal;
	case PlayerGamemodeRobot: return kGameObjectTypeRobotPortal;
	case PlayerGamemodeSpider: return kGameObjectTypeSpiderPortal;
	case PlayerGamemodeSwing: return kGameObjectTypeSwingPortal;
	default: return kGameObjectTypeCubePortal;
	}
}

void PlayerObject::setGamemode(PlayerGamemode mode)
{
	if (_currentGamemode != mode) switchedToMode(portalForGamemode(mode));
}

// PlayerObject::switchedToMode (2.2081 0x39be30, decomp :423061): every toggle*Mode(true) calls it to turn the other
// modes off; here the whole toggle chain (old mode off, new one on) is this one function, entered for every mode change
void PlayerObject::switchedToMode(GameObjectType type)
{
	const PlayerGamemode mode = gamemodeForPortal(type);
	if (_currentGamemode != mode)
	{
		// the first toggle of switchedToMode's chain dirties the cached rect if the angle changes (toggle*Mode -> dirtyRectScale);
		// leaving the WAVE always rebuilds it, at the next section list, or at the solid pass into a flying mode
		dirtyRectScale();
		if (_currentGamemode == PlayerGamemodeWave)
		{
			refreshCachedRect();
			if (mode != PlayerGamemodeShip && mode != PlayerGamemodeUFO) _rectPayAtList = true;
		}
		stopPlatformerJumpAnimation();   // toggleFlyMode / toggleBirdMode / resetPlayerIcon (IDA :148111, :152827)
		applyModeSwitchRotation(_currentGamemode, mode);
		_gameModeChangedTime = _totalTime;   // every toggle*Mode
		if (m_bIsDashing) _dashArtTime = _totalTime;   // modeDidChange (:145572): the dash art is redrawn
		_ufoSprite->setVisible(false);
		m_pShipSprite->setVisible(false);
		m_pMainSprite->setVisible(false);
		_ballSprite->setVisible(false);
		if (_swingSprite) _swingSprite->setVisible(false);
		if (_currentGamemode == PlayerGamemodeSwing) disableSwingFire();   // toggleSwingMode(false) :152634
		if (_waveSprite) _waveSprite->setVisible(false);
		// Leaving robot/spider (toggleRobotMode/toggleSpiderMode off): the batch node goes, the
		// animations stop, the flame hides; the spider's teleport pop/flash are cut.
		for (GJRobotSprite* rs : {_robotSprite, _spiderSprite})
			if (rs) { rs->setVisible(false); rs->stopAnimations(); rs->stopActionByTag(10); rs->setScale(1.f); }
		if (_robotFire) { _robotFire->stopAllActions(); _robotFire->setVisible(false); }
		if (_robotBurst) _robotBurst->pauseEmissions();
		cancelFlash();
		const PlayerGamemode prevMode = _currentGamemode;
		if ((prevMode == PlayerGamemodeRobot || prevMode == PlayerGamemodeSpider) && !_cubeFrameName.empty())
			if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(_cubeFrameName))
				m_pMainSprite->setSpriteFrame(f);
		// (the ground drag's posVar - (15, 0) under a robot / spider - is set by the updatePlayerArt this ends in)
		// toggleFlyMode / toggleBirdMode / toggleDartMode halve yVel (no rounding) when their mode starts AND ends, and drop both ground flags.
		{
			auto halves = [](PlayerGamemode m) {
				return m == PlayerGamemodeShip || m == PlayerGamemodeUFO || m == PlayerGamemodeWave || m == PlayerGamemodeSwing;
			};
			if (halves(_currentGamemode)) m_dYVel *= 0.5;
			if (halves(mode)) m_dYVel *= 0.5;
			if (halves(_currentGamemode) || halves(mode)) { m_bOnGround = false; _isOnGround2 = false; }
		}
		// switchedToMode (:152656): the OLD mode is turned off first; entering or leaving a flying mode drops the landing flag.
		{
			const auto prev = _currentGamemode;
			const bool prevFly = prev == PlayerGamemodeShip || prev == PlayerGamemodeUFO || prev == PlayerGamemodeWave ||
								 prev == PlayerGamemodeSwing;
			const bool nextFly = mode == PlayerGamemodeShip || mode == PlayerGamemodeUFO || mode == PlayerGamemodeWave ||
								 mode == PlayerGamemodeSwing;
			if (prevFly || prev == PlayerGamemodeSpider)
			{
				if (motionStreak)
				{
					motionStreak->setColor(fireColor2());
					if (prev == PlayerGamemodeWave) motionStreak->setStroke(_streakStrokeWidth * _vehicleSize);
				}
				deactivateStreak();
				if (_shipStreak) _shipStreak->setVisible(false);   // resetPlayerIcon (2.2081 :419525)
				updatePlayerScale();   // resetPlayerIcon ends in updatePlayerScale (:148142): stops a running mini tween
			}
			if (prevFly || nextFly)
			{
				_shouldTryPlacingCheckpoint = false;
				// toggleFlyMode / toggleBirdMode / toggleDartMode / toggleSwingMode (both edges): removePendingCheckpoint
				if (inPlayLayer)
					if (auto* pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->removePendingCheckpoint();
			}
		}
		stopActionByTag(3);
		stopActionByTag(2);
		stopActionByTag(1);
		stopActionByTag(0);
		// particles (toggleFlyMode :152862-152868, toggleBirdMode :152955-152968, resetPlayerIcon :148102)
		{
			const auto prev = _currentGamemode;
			if (prev == PlayerGamemodeShip || prev == PlayerGamemodeUFO || prev == PlayerGamemodeWave || prev == PlayerGamemodeSpider ||
				prev == PlayerGamemodeSwing)
				resetVehicleParticles();
			// (a hidden player - +1483, Hide Player 1612 - gets no fire: toggleFlyMode :152862 / toggleBirdMode :152965
			// only restart the systems while it is shown)
			if (mode == PlayerGamemodeShip)
			{
				if (!_playerHidden)
				{
					dragEffect2->resetSystem();
					dragEffect3->resetSystem();
				}
				dragEffect3->stopSystem();
				_particles3Activated = false;
				deactivateParticle();
			}
			else if (mode == PlayerGamemodeUFO)
			{
				const Color32 c2 = fireColor2();
				dragEffect2->setStartColor({c2.r / 255.f, c2.g / 255.f, c2.b / 255.f, 1.f});
				dragEffect2->setEndColor({c2.r / 255.f, c2.g / 255.f, c2.b / 255.f, 1.f});
				if (!_playerHidden) dragEffect2->resetSystem();
				deactivateParticle();
			}
			else if (mode == PlayerGamemodeWave || mode == PlayerGamemodeSwing)
				deactivateParticle();   // toggleSwingMode(true) :152609
		}
		switch (mode)
		{
		case PlayerGamemodeCube:
			setIsOnGround(false);
			m_pMainSprite->setVisible(true);
			m_pMainSprite->setScale(1.f);
			m_pMainSprite->setPosition(Vec2(0.f, 0.f));   // resetPlayerIcon (the jetpack moved it to (6, 4))
			// toggleSpiderMode(false) ends with runRotateAction; leaving the
			// robot does not.
			if (_modeSwitchStartsSpin)
			{
				_currentGamemode = mode;
				runRotateAction();   // resetPlayerIcon / toggle*Mode(false) -> runRotateAction(0, 5)
			}
			break;
		case PlayerGamemodeRobot:
		case PlayerGamemodeSpider:
		{
			// toggleRobotMode / toggleSpiderMode (IDA :153191 / :152689): icon hidden, stopRotation + rotation 0, boost locked
			// (accelerationOrSpeed = 1.5) until a real jump. Neither halves yVel (only leaving ship/ufo/wave does).
			setRotation(0.f);
			// The icon sprite takes the head frame (robot_XX_01_001 / spider_XX_01_001) and is hidden —
			// that frame is what the echo trail ghosts (toggleRobotMode :153234 / toggleSpiderMode :152713).
			{
				GJRobotSprite* src = mode == PlayerGamemodeRobot ? _robotSprite : _spiderSprite;
				if (src && src->part(src->headTag()))
					m_pMainSprite->setSpriteFrame(src->part(src->headTag())->getSpriteFrame());
				m_pMainSprite->setScale(1.f);
				m_pMainSprite->setPosition(Vec2(0.f, 0.f));
				m_pMainSprite->setVisible(false);
			}
			_robotBoostTime = 1.5;
			_robotFallAnimArmed = false;
			_currentGamemode = mode;
			GJRobotSprite* rs = mode == PlayerGamemodeRobot ? _robotSprite : _spiderSprite;
			if (rs)
			{
				rs->setVisible(true);
				updateRobotSpiderColors();
				updateRobotAnimationSpeed();
				if (mode == PlayerGamemodeRobot) rs->runAnimation(_currentRobotAnimation);
				else playDynamicSpiderRun();
			}
			break;
		}
		case PlayerGamemodeShip:
			// toggleFlyMode(true) (IDA :152827-152852): the ship, or in platformer the jetpack
			setShipVehicleFrames(m_bIsPlatformer);
			m_pShipSprite->setPosition(m_bIsPlatformer ? Vec2(0.f, 0.f) : Vec2(0.f, -5.f));
			m_pShipSprite->setVisible(true);
			m_pMainSprite->setVisible(true);
			_currentGamemode = mode;   // (applyVehicleIconPose reads the mode)
			applyVehicleIconPose();
			setRotation(0.f);
			setIsOnGround(false);
			activateStreak();
			// toggleFlyMode(true) (2.2081 :423354): the ship fire shows unless platformer or hidden
			if (_shipStreak && !m_bIsPlatformer && !_playerHidden) _shipStreak->setVisible(true);
			// no runRotateAction() here: toggleFlyMode only stops the rotation and sets 0; updateShipRotation drives the tilt
			break;
		case PlayerGamemodeBall:
			_ballSprite->setVisible(true);   // toggleRollMode(true): the cube's angle is kept, spin stopped
			break;
		case PlayerGamemodeSwing:
			// toggleSwingMode(true) (IDA :152569): swing frame, rotation 0, both ground flags off, activateStreak; the middle flame loops,
			// the side flames start at 0.01, both bursts reset and stop, then updateSwingFire lights the one gravity points at.
			if (_swingSprite) _swingSprite->setVisible(true);
			setRotation(0.f);
			setIsOnGround(false);
			_currentGamemode = mode;
			activateStreak();
			if (_swingFire[0]) { _swingFire[0]->setVisible(true); swingFireLoop(0); }
			for (int k = 1; k < 3; ++k)
				if (_swingFire[k]) { _swingFire[k]->setScale(0.01f); _swingFire[k]->setVisible(true); }
			for (ax::ParticleSystemQuad* p : _swingBurst)
				if (p) { p->resetSystem(); p->stopSystem(); }
			updateSwingFire();
			break;
		case PlayerGamemodeUFO:
			m_pMainSprite->setVisible(true);
			m_pMainSprite->setScale(0.55f);
			m_pMainSprite->setPositionY(5);
			_ufoSprite->setVisible(true);
			activateStreak();   // toggleBirdMode(true)
			break;
		case PlayerGamemodeWave:
			if (_waveSprite) _waveSprite->setVisible(true);
			setRotation(0.f);
			setIsOnGround(false);
			// toggleDartMode(true) (Windows 0x39b0e3): _currentGamemode must be set for the activate/seed gates, so it is set here.
			_currentGamemode = mode;
			activateStreak();
			updateStreakColor();
			if (_waveTrail) _waveTrail->reset();
			placeStreakPoint();
			if (motionStreak) motionStreak->setStroke(_streakStrokeWidth * _vehicleSize * 0.8f);
			break;
		default:
			break;
		}

		// toggleFly/Bird/Dart/Robot/SpiderMode(true) call updatePlayerScale (:152876 :152976 :153055 :153263
		// :152759): a size portal's elastic tween is cut and the node snaps to the vehicle size
		if (mode == PlayerGamemodeShip || mode == PlayerGamemodeUFO || mode == PlayerGamemodeWave ||
			mode == PlayerGamemodeRobot || mode == PlayerGamemodeSpider)   // (toggleSwingMode does not)
			updatePlayerScale();
		_currentGamemode = mode;
		updatePlayerArt();   // every toggle*Mode ends in updatePlayerArt: the mirror follows the new mode
		// toggle*Mode(true) and the cube portal end in updateDashArt (2.2081 :423163/:423265/:423362/... and collisionCheckObjects :133172):
		// mid-dash the fire moves to the new mode's spot and the spin stops, restarting only for a cube or a ball.
		if (m_bIsDashing) updateDashArt();
	}
}

// checkSnapJumpToObject (gd-ida-decomp.cpp:143506-143625): after an orb/pad jump, if this landing object sits one of GD's three "stair" gaps
// from the previous one (+30 / +60 up, -30 down, x-gap per speed), X is nudged (clamped to a tolerance). gd-re and gdp disagree with the binary.
void PlayerObject::checkSnapJumpToObject(GameObject* obj)
{
	if (!obj)
		return;

	// Snap applies only when the previous landing object exists, is a different object, and is a
	// plain solid (decomp 143538: previous type must be 0 = Solid).
	if (m_snappedObject && m_snappedObject->_uniqueID != obj->_uniqueID &&
		m_snappedObject->getGameObjectType() == GameObjectType::kGameObjectTypeSolid)
	{
		// GD matches on getRealPosition (enter-effect animation must not move physics)
		Vec2 prev = m_snappedObject->getRealPosition();
		Vec2 cur = obj->getRealPosition();

		// Per-speed rows (decomp 143550-143621): tolerance, x-gap for +30 / +60 step-up, x-gap for -30 step-down. Mini shortens the
		// +30 gap to 90 on the 0.9/1.1/1.3 rows only. Speeds not listed (incl. 1.6) use the fallback row.
		float tol = 1.f, upOne = 120.f, upTwo = 90.f, downOne = 150.f;
		if (m_playerSpeed == 0.9f)
		{
			if (_vehicleSize != 1.f) upOne = 90.f;
		}
		else if (m_playerSpeed == 0.7f)
		{
			upTwo = 60.f; downOne = 120.f; upOne = 90.f;
		}
		else if (m_playerSpeed == 1.1f)
		{
			tol = 2.f; upTwo = 120.f; downOne = 195.f;
			upOne = (_vehicleSize != 1.f) ? 90.f : 150.f;
		}
		else if (m_playerSpeed == 1.3f)
		{
			tol = 2.f; upTwo = 135.f; downOne = 225.f;
			upOne = (_vehicleSize != 1.f) ? 90.f : 180.f;
		}

		const float f = flipMod();
		bool match =
			(std::fabs(cur.x - (prev.x + upOne))   <= tol && std::fabs(cur.y - (prev.y + f * 30.f))  <= tol) ||
			(std::fabs(cur.x - (prev.x + downOne)) <= tol && std::fabs(cur.y - (prev.y + f * -30.f)) <= tol) ||
			(std::fabs(cur.x - (prev.x + upTwo))   <= tol && std::fabs(cur.y - (prev.y + f * 60.f))  <= tol);

		if (match)
		{
			// Re-apply the previous landing's relative offset, moving at most `tol` px this frame.
			float newX = cur.x + m_snapDifference;
			float px = getPositionX();
			if (std::fabs(newX - px) > tol)
				newX = (newX <= px) ? px - tol : px + tol;
			setPositionX(newX);
		}
	}

	m_snappedObject = obj;
	m_snapDifference = getPositionX() - obj->getRealPosition().x;
}

// PlayerObject::hitGround (2.2081 0x39bf30): object = the ground landed on (null: the floor / ceiling band, a ledge
// walk-off, ...); notFlipped as GD's
void PlayerObject::hitGround(GameObject* object, bool reverseGravity)
{
	// the landing game events: Hard / Normal / Soft / Tiny / Feather by fall speed, keyed by the
	// ground object's material (Event Link extra ID = material * 10000); not as a wave
	if (_currentGamemode != PlayerGamemodeWave)
	{
		int ev = 0;
		if (playerIsFalling(-14.f)) ev = 5;
		else if (playerIsFalling(-8.f)) ev = 4;
		else if (playerIsFalling(-4.f)) ev = 3;
		else if (playerIsFalling(-1.f)) ev = _isOnGround2 ? 1 : 2;
		if (ev)
			if (auto bgl = BaseGameLayer::getInstance()) bgl->gameEvent(ev, object ? object->_objectMaterial : 0);
	}
	_isOnIce = false;   // (IDA hitGround; read by platformer code only)
	const double landVel = m_dYVel * (double)flipMod();
	m_dYVel = gdRoundVel(0.0f);
	_isSliding = false;   // IDA :150095 (+2249 m_isSliding)

	// hitGround :150078: the landing puff only on touch-down, gated on m_isOnGround2 (+2044, still clear on the landing
	// tick), not isOnGround (+1969, cleared by updateJump every tick); not while the level flips or the player is hidden
	if (!_isOnGround2 && !reverseGravity && !_fxLevelFlipping && isVisible())
	{
		ax::ParticleSystemQuad* land = _landAlt ? landEffect1 : landEffect2;
		_landAlt = !_landAlt;
		if (land->getParticleCount() <= 2)
		{
			land->setAngle(_landAngle * flipMod());
			land->setGravity(Vec2(land->getGravity().x, _landGravityY * flipMod()));
			land->setPosition(getPosition() + Vec2{0.f, -15.f * flipMod() * _vehicleSize});
			land->resetSystem();
		}
	}

	// one wave-trail corner per ground contact (:150145-150149), gated by m_justPlacedStreak
	if (!_justPlacedStreak)
	{
		placeStreakPoint();
		_justPlacedStreak = true;
	}

	if (!isOnGround() && !m_bIsDashing)
	{
		if (_currentGamemode == PlayerGamemodeRobot && _robotSprite) _robotSprite->runAnimation(_currentRobotAnimation);
		else if (_currentGamemode == PlayerGamemodeSpider) playDynamicSpiderRun();
	}
	// re-arm the ledge-fall pose for the next time the ground disappears from under the player
	_robotFallAnimArmed = true;

	// IDA :150164: isOnGround2 always; isOnGround (the jump gate) only at <= 5.
	_isOnGround2 = true;
	if (landVel <= 5.0)
	{
		setIsOnGround(true);
		_lastLandTime = _totalTime;   // +2048 (IDA :150164)
	}
	_isOnGround3 = true;   // 2.2081 hitGround 0x39c43f
	_stateOnGround = 2;    // :413998

	{
		// hitGround rotation rules (IDA :150170-150190)
		const bool isBall = _currentGamemode == PlayerGamemodeBall;
		const bool flyingNow = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
							   _currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
		if (!isBall && (_isRotating || _wasOnSlope)) stopRotation();
		if (isBall && _isBallRotating && !_onSlope) stopRotation();
		if (isBall && _isRotating2) stopRotation();
		if (isBall && !_isRotating) runRotateAction();
		if (!isBall && !flyingNow && !_onSlope && !_wasOnSlope && ((int)getRotation() % 90) != 0) stopRotation();
	}

	m_obLastGroundPos = getPosition();

	// :150191-150197: only a NON-flying player that jumped / was propelled / flipped since the last
	// landing (byte 1603) turns the streak off; an orb launch alone keeps it on through the landing.
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (!flying && _shouldTryPlacingCheckpoint)
	{
		deactivateStreak();
		_canPlaceCheckpoint = true;   // hitGround 2.2081 :414051: GJBaseGameLayer::update tries a practice checkpoint
	}
	_shouldTryPlacingCheckpoint = false;
}

float PlayerObject::flipMod() { return this->m_bGravityFlipped ? -1.0f : 1.0f; }

bool PlayerObject::isGravityFlipped() { return this->m_bGravityFlipped; }

bool PlayerObject::isDead() { return this->m_bIsDead; }

bool PlayerObject::isOnGround() { return this->m_bOnGround; }

ax::Vec2 PlayerObject::getLastGroundPos() { return this->m_obLastGroundPos; }

// ---- GD rotation (IDA :142347 / :144459-144811 / :143785) ----
// The spin is a rate (deg/s) integrated per tick in updateGroundRotation; the landing "snap" is the on-ground slerp to the closest 90.

// IDA :142347 stopRotation: clears m_isRotating (+1480), +1481, m_isBallRotating (+1376), the rate
void PlayerObject::stopRotation()
{
	_isRotating = _isRotating2 = _isBallRotating = false;
	_rotSpeed = 0.f;
}

// IDA :144512 runNormalRotation
void PlayerObject::runNormalRotation(bool notNormalMode, float speed)
{
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	// IDA :144524: a platformer cube only spins while a direction is held (or a slope slides it)
	const bool canRotate = notNormalMode || (!flying && _currentGamemode != PlayerGamemodeRobot &&
											 _currentGamemode != PlayerGamemodeSpider && !m_bIsDashing &&
											 (!m_bIsPlatformer || _holdingLeft || _holdingRight || _platformerMovingLeft || _platformerMovingRight));
	if (!canRotate) return;
	const float sizeScale = _vehicleSize == 1.f ? 0.43333f : 0.33333f;
	// reverse x flip x (sideways: -1) x m_gravityMod (+2356)
	const float r = reverseMod() * 180.f * flipMod() * (_isSideways ? -1.f : 1.f);
	_rotSpeed = ((r * _gravityMod) * speed) / sizeScale;
	_isRotating = true;
}

// IDA :144577 runRotateAction
void PlayerObject::runRotateAction()
{
	if (m_bIsDead || m_bIsDashing) return;
	stopRotation();
	if (_currentGamemode == PlayerGamemodeBall) runBallRotation(1.f);
	else runNormalRotation(false, 1.f);
}

// IDA runBallRotation (gdp PlayerObject_runBallRotation): the rolling rate
void PlayerObject::runBallRotation(float speed)
{
	if (m_bIsDashing || m_bIsPlatformer) return;
	_rotateSpeed = speed;
	_isBallRotating = speed != 1.f;
	float v5 = _vehicleSize != 1.f ? 0.16f : 0.2f;
	switch ((int)(m_playerSpeed * 10.f))
	{
	case 7: v5 *= 1.2405638f; break;
	case 11: v5 *= 0.80424345f; break;
	case 13: v5 *= 0.6657693f; break;
	case 16: v5 *= 0.5409375f; break;
	default: break;
	}
	_rotSpeed = (120.f * flipMod() * reverseMod() * (_isSideways ? -1.f : 1.f)) / v5;
	_isRotating = true;
}

// IDA :143785 runBallRotation2: the spin a ball keeps after a gravity flip or a ring jump
void PlayerObject::runBallRotation2()
{
	if (m_bIsDashing) return;
	// 2.2091 0x4eb730-0x4eb81e: the speed factors are the exact floats of runBallRotation; the spin is scaled by m_gravityMod (+0xb8c),
	// (int)(+-340 * +-1) * gravityMod in float, then / (size * 0.8 * factor) in double.
	const float sizeDiv = _vehicleSize == 1.f ? 1.f : 0.8f;
	float speedFactor = 1.f;
	if (m_playerSpeed == 0.7f) speedFactor = 1.2405638f;
	else if (m_playerSpeed == 1.1f) speedFactor = 0.80424345f;
	else if (m_playerSpeed == 1.3f) speedFactor = 0.6657693f;
	else if (m_playerSpeed == 1.6f) speedFactor = 0.5409375f;
	const int base = static_cast<int>(reverseMod() * flipMod()) * -340;   // (OpenDash's sign convention of _rotSpeed)
	_rotSpeed = static_cast<float>(static_cast<double>(static_cast<float>(base) * _gravityMod) /
								   (static_cast<double>(sizeDiv) * 0.8 * static_cast<double>(speedFactor)));
	_isRotating2 = true;
}

// IDA :144459 convertToClosestRotation: the nearer of the two 90-steps of `angle` bracketing the rotation
float PlayerObject::convertToClosestRotation(float angle)
{
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (flying || _currentGamemode == PlayerGamemodeRobot || _currentGamemode == PlayerGamemodeSpider || m_bIsDashing)
		return angle;
	const float rot = getRotation();
	if (!std::isfinite(angle) || !std::isfinite(rot) || std::fabs(angle) > 1e6f || std::fabs(rot) > 1e6f)
		return std::isfinite(rot) ? rot : 0.f;
	const float v5 = (float)((int)rot % 360);
	float a = angle, i = angle;
	if (a <= v5)
	{
		if (a < v5)
		{
			while (true)
			{
				a += 90.f;
				if (a >= v5) break;
				i = a;
			}
		}
	}
	else
	{
		while (true)
		{
			a -= 90.f;
			if (a <= v5) break;
			i = a;
		}
	}
	return std::fabs(v5 - a) >= std::fabs(v5 - i) ? i : a;   // ties keep i
}

void PlayerObject::toggleMini(bool active, bool noEffects)
{
	// GD togglePlayerScale commits a trail corner at the size change, and updatePlayerScale
	// feeds the new vehicle size into the trail width (m_waveSize = m_vehicleSize).
	if (_mini == active) return;   // togglePlayerScale returns when the size is unchanged (:150368-150385)
	if (!active && m_bIsPlatformer) _stateScale = 2;   // (the bigger snap threshold of collidedWithObjectInternal)
	placeStreakPoint();
	_mini = active;
	_vehicleSize = active ? 0.6f : 1.f;
	updateMiniIconFrames();   // visual only: gv 0060 default mini icon (togglePlayerScale :150386-150404)
	// togglePlayerScale tail (IDA :150498): a ball that is already spinning restarts its rotation with
	// the new size; a cube/ship keeps whatever it had
	if (_currentGamemode == PlayerGamemodeBall && _isRotating) runRotateAction();
	loadScaledParticleDefaults(_vehicleSize);   // :150406-150416
	if (_waveTrail) _waveTrail->_waveSize = _vehicleSize;
	if (_shipStreak) updateShipStreakParams();   // togglePlayerScale (2.2081 :423566)
	if (motionStreak)   // updatePlayerScale :150455
		motionStreak->setStroke(_streakStrokeWidth * _vehicleSize * (_currentGamemode == PlayerGamemodeWave ? 0.8f : 1.f));
	updateRobotAnimationSpeed();
	// :150423-150452: ScaleTo(0.5) in an EaseElasticOut (period 0.3); unless the portal has key 116: lightning bolt + colour flash,
	// spawnPortalCircle(colour, 45) and the scale circle. Colour (0,255,150) back to normal, (255,0,150) to mini.
	stopActionByTag(kMiniScaleTag);
	auto ac = EaseElasticOut::create(ScaleTo::create(0.5f, active ? 0.6f : 1.f), 0.3f);
	ac->setTag(kMiniScaleTag);
	this->runAction(ac);
	if (!noEffects && inPlayLayer)
	{
		const Color32 c = active ? Color32{255, 0, 150, 255} : Color32{0, 255, 150, 255};
		if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->lightningFlash(getPortalP(), c);
		spawnPortalCircle(c, 45.f);
		spawnScaleCircle();
	}
}

void PlayerObject::setYVelocityRounded(double v) { m_dYVel = gdRoundVel(v); }

void PlayerObject::copyAttributesFrom(PlayerObject* o)
{
	_totalTime = o->_totalTime;
	setPosition(o->getPosition());
	_shipRotRef = o->_shipRotRef;   // copyAttributes
	m_prevPos = o->getPosition();
	flipGravity(o->m_bGravityFlipped, true);
	if (_currentGamemode != o->_currentGamemode) setGamemode(o->_currentGamemode);
	m_dXVel = o->m_dXVel;
	setPlayerSpeed(o->getPlayerSpeed());
	setSpeedPhysics(o->m_dGravity, o->m_dJumpHeight);
	// copyAttributes calls updateTimeMod, whose tail (IDA :150570) restarts a ball's rotate action at
	// the gravity just copied, before the size (togglePlayerScale comes after)
	if (_currentGamemode == PlayerGamemodeBall) runRotateAction();
	toggleMini(o->_mini, true);
	m_dYVel = gdRoundVel(o->m_dYVel);
	_jumpBuffered = o->_jumpBuffered;
	_stateRingJump = o->_stateRingJump;
}

// PlayerObject::spawnDualCircle (gd-ida-decomp.cpp:143297-143325): a FILLED circle 50 -> 2 over 0.25s with
// the fade-in-out envelope in fire colour 1, following the player, object layer z 0.
void PlayerObject::spawnDualCircle()
{
	if (GameManager::getInstance()->_performanceMode) return;   // spawn*Circle (:140867/:143103/:143161/:143244/:143321): not in Low Detail
	auto cw = CircleWave::create(0.25f, fireColor1(), 50.f, 2.f, true, true);
	if (!cw) return;
	cw->setPosition(getPosition());
	cw->followNode(this);
	auto bgl = BaseGameLayer::getInstance();
	if (bgl && bgl->objectLayer()) bgl->objectLayer()->addChild(cw, BaseGameLayer::kTrailLocalZ);
}

// PlayerObject::levelWillFlip (:147801)
void PlayerObject::levelWillFlip()
{
	_fxLevelFlipping = true;
	dragEffect2->setLife(_trailingLife * 0.3f);
	deactivateStreak(true);   // :147806 force
}

// levelFlipFinished (:148275): life restored; a flying player re-arms the streak (a wave also re-seeds
// its trail with a corner).
void PlayerObject::levelFlipFinished()
{
	_fxLevelFlipping = false;
	dragEffect2->setLife(_trailingLife);
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (flying)
	{
		resetStreak();   // :148286 - the full resetStreak, regular streak included
		activateStreak();
		if (_currentGamemode == PlayerGamemodeWave) placeStreakPoint();
	}
	else if (_streakAlwaysOn)
	{
		resetStreak();
		activateStreak();
	}
}

// PlayerObject::playSpawnEffect (:143028)
void PlayerObject::playSpawnEffect()
{
	stopActionByTag(kSpawnBlinkTag);
	auto blink = Sequence::create(Blink::create(0.4f, 4), Show::create(), nullptr);
	blink->setTag(kSpawnBlinkTag);
	runAction(blink);
	for (int i = 0; i < 4; i++)
		runAction(Sequence::create(DelayTime::create(i * 0.1f), CallFunc::create([this]() { spawnCircle(); }), nullptr));
}

// PlayerObject::spawnCircle (:140849): an OUTLINE CCCircleWave 70 -> 2 over 0.3s with the fade-in-out
// envelope, in fireColor1, following the player, object layer z 0.
void PlayerObject::spawnCircle()
{
	if (GameManager::getInstance()->_performanceMode) return;   // spawn*Circle (:140867/:143103/:143161/:143244/:143321): not in Low Detail
	auto cw = CircleWave::create(0.3f, fireColor1(), 70.f, 2.f, true, false);
	if (!cw) return;
	cw->setPosition(getPosition());
	cw->followNode(this);
	auto bgl = BaseGameLayer::getInstance();
	if (bgl && bgl->objectLayer()) bgl->objectLayer()->addChild(cw, BaseGameLayer::kTrailLocalZ);
	else if (gameLayer) BaseGameLayer::addWorldChildTo(gameLayer, cw, 0);
}

// PlayerObject::spawnScaleCircle (:143210)
void PlayerObject::spawnScaleCircle()
{
	if (GameManager::getInstance()->_performanceMode) return;   // spawn*Circle (:140867/:143103/:143161/:143244/:143321): not in Low Detail
	const bool mini = _vehicleSize != 1.f;
	CircleWave* cw = mini ? CircleWave::create(0.25f, Color32{255, 0, 150, 255}, 50.f, 2.f, true, true)
						   : CircleWave::create(0.3f, Color32{0, 255, 150, 255}, 10.f, 40.f, false, true);
	if (!cw) return;
	cw->setPosition(getPosition());
	cw->followNode(this);
	auto bgl = BaseGameLayer::getInstance();
	if (bgl && bgl->objectLayer()) bgl->objectLayer()->addChild(cw, BaseGameLayer::kTrailLocalZ);
	else if (gameLayer) BaseGameLayer::addWorldChildTo(gameLayer, cw, 0);
}

// ---- GD orb system (ringJump, playerTouchedRing) ----
// ringJump only fires with an unconsumed press from BEFORE this tick's collision pass, once per ring per press.

void PlayerObject::updateJumpVariables()
{
	_stateJumpBuffered = _jumpBuffered;
	_stateRingJump2 = _stateRingJump;
	_touchedRingThisTick = false;
	_touchedCustomRingThisTick = false;
	_touchedTeleportThisTick = false;
}

void PlayerObject::resetTouchedRings(bool removeAll)
{
	if (removeAll)
	{
		_touchingRings.clear();
		_touchedRingsPass.clear();
		return;
	}
	_touchingRings.erase(std::remove_if(_touchingRings.begin(), _touchingRings.end(),
										[this](GameObject* o) { return !_touchedRingsPass.count(o); }),
						 _touchingRings.end());
	_touchedRingsPass.clear();
}

void PlayerObject::touchRing(GameObject* obj)
{
	if (std::find(_touchingRings.begin(), _touchingRings.end(), obj) == _touchingRings.end())
	{
		_touchingRings.push_back(obj);
	}
	_touchedRingsPass.insert(obj);
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (!flying) ringJump(obj);
}

// PlayerObject::incrementJumps (2.2081 0x38cba0): with m_playEffects (+0x7e4, a player of a PlayLayer) the layer's
// jump counters (PlayLayer::incrementJumps, inlined there) and m_hasEverJumped (+0xa88)
void PlayerObject::incrementJumps()
{
	if (!inPlayLayer) return;
	static_cast<PlayLayer*>(gameLayer)->incrementJumps();
	_hasEverJumped = true;
}

void PlayerObject::ringJump(GameObject* obj)
{
	if (m_bIsDead || !obj) return;
	if (_ringRelatedSet.count(obj)) return;
	const auto t = obj->getGameObjectType();
	const bool isCustom = t == kGameObjectTypeCustomRing;
	const bool isTeleport = t == kGameObjectTypeTeleportOrb;
	// ringJump (2.2091 0x4f7076-0x4f70ca): one once-per-tick gate per kind of orb: m_touchedRing +0x993 (normal),
	// m_touchedCustomRing +0x994 (type 0x24), m_touchedGravityPortal +0x995 (type 0x2e). A jump orb never blocks a stacked toggle orb.
	const bool allowed = _stateRingJump2 && !m_bIsDashing && _stateJumpBuffered &&
						 (isTeleport ? !_touchedTeleportThisTick : isCustom ? !_touchedCustomRingThisTick : !_touchedRingThisTick);
	if (!allowed) return;

	_ringRelatedSet.insert(obj);
	if (isTeleport) _touchedTeleportThisTick = true;
	else if (isCustom) _touchedCustomRingThisTick = true;
	else _touchedRingThisTick = true;
	_touchingRings.erase(std::remove(_touchingRings.begin(), _touchingRings.end(), obj), _touchingRings.end());
	if (!isCustom && !isTeleport) _padRingRelated = true;   // +1600 padRingTouched
	_hasRingJumped = true;

	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool isRobot = _currentGamemode == PlayerGamemodeRobot;
	const bool isSpider = _currentGamemode == PlayerGamemodeSpider;
	const bool isSwing = _currentGamemode == PlayerGamemodeSwing;
	const bool flying = isShip || isBird || _currentGamemode == PlayerGamemodeWave || isSwing;
	auto setYV = [this](double v) { m_dYVel = gdRoundVel(v); };

	if (isCustom)
	{
		// toggle orb: no velocity. ringJump (IDA :159946) uses the press up (+1910) only while +2497 is set,
		// i.e. WITHOUT the 2.2 changes (with them a swing still flips on the same press)
		if (!_enable22Changes) _stateRingJump = false;
		// GJBaseGameLayer::activateCustomRing (IDA :439064): spawn the target group (key 51) with key 504 set, else
		// toggleGroupTriggered (2.2081 0x223b50) by key 56, and when activating also spawnGroup (its spawn-triggered members fire)
		if (auto bgl = BaseGameLayer::getInstance(); bgl && obj->coldc()._teleportTargetGroup > 0)
		{
			if (obj->_ringSpawnOnly) bgl->spawnGroup(obj->coldc()._teleportTargetGroup, 0.f, 0.0);
			else
			{
				bgl->toggleGroup(obj->coldc()._teleportTargetGroup, obj->_ringActivateGroup);
				if (obj->_ringActivateGroup) bgl->spawnGroup(obj->coldc()._teleportTargetGroup, 0.f, 0.0);
			}
		}
	}
	else if (isTeleport)
	{
		// ringJump type 46 (:160071): teleportPlayer(orb, this), then the press is used up (+1910)
		if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->teleportPlayer(obj, this);
		_stateRingJump = false;
	}
	else if (t == kGameObjectTypeSpiderOrb)
	{
		if (m_bGravityFlipped != obj->isFacingDown()) flipGravity(!m_bGravityFlipped, true);
		spiderTestJump(false);
	}
	else if (t == kGameObjectTypeDashRing)
	{
		startDashing(obj, false);
	}
	else if (t == kGameObjectTypeGravityDashRing)
	{
		// ringJump type 38 (:160103-160116): flip first (no portal circle),
		// the gravity sweep (no key-116 gate), then the dash - whose angle sees the NEW gravity.
		if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->flipGravityShared(this, !m_bGravityFlipped, true);
		else flipGravity(!m_bGravityFlipped, true);
		if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->playGravityEffect(m_bGravityFlipped);
		startDashing(obj, true);
	}
	else if (t != kGameObjectTypeDropRing)
	{
		m_bOnGround = false;
		_isOnGround2 = false;
		_stateRingJump = false;
		m_isRising = true;
		float v22 = (_vehicleSize == 1.0f) ? 1.0f : 0.8f;
		double v23 = m_dJumpHeight;
		if (t == kGameObjectTypeGravityRing)
			v23 = v23 * 0.8;
		else if (t == kGameObjectTypeGreenRing)
		{
			if (isShip) v23 = v23 * 0.7;
		}
		else if (t == kGameObjectTypePinkJumpRing)
		{
			double v24 = isShip ? 0.37 : isBird ? 0.42 : isBall ? 0.77 : 0.72;
			v23 = v23 * v24;
		}
		else if (t == kGameObjectTypeRedJumpRing)
		{
			double v24 = 1.0;
			bool apply = true;
			if (isShip) { if (_vehicleSize == 1.0f) apply = false; else v24 = 1.4; }
			else if (isBird) v24 = (_vehicleSize == 1.0f) ? 1.02 : 1.36;
			else if (!isBall) v24 = isRobot ? 1.28 : (!isSpider ? 1.38 : 1.34);
			else v24 = 1.34;
			if (apply) v23 = v23 * v24;
		}
		else if (isRobot)
			v23 = v23 * 0.9;
		if (t == kGameObjectTypeGreenRing)
		{
			// GJBaseGameLayer::flipGravity (shared: the other dual player flips too)
			if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->flipGravityShared(this, !m_bGravityFlipped, true);
			else flipGravity(!m_bGravityFlipped, true);
			// ringJump type 29 (:160229-160240): the gravity sweep for the NEW gravity, unless key 116.
			if (!obj->_noEffects)
				if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->playGravityEffect(m_bGravityFlipped);
		}
		setYV((float)((float)(v23 * (float)flipMod()) * v22));
		if (isBall) runBallRotation2(); else runRotateAction();
		platformerBumpAnim(1.f);   // 2.2081 ringJump :420050
		setLastGroundPos(getPosition());
		if (isBall || isSpider)
		{
			m_dYVel = m_dYVel * 0.699999988;
			_jumpBuffered = false;
		}
		else if (isSwing)
		{
			m_dYVel = m_dYVel * 0.600000024;
			_jumpBuffered = false;
		}
		if (t == kGameObjectTypeGravityRing)
		{
			if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->flipGravityShared(this, !m_bGravityFlipped, true);
			else flipGravity(!m_bGravityFlipped, true);
			// ringJump type 13 (:160293-160304): gravity sweep, unless key 116.
			if (!obj->_noEffects)
				if (auto pl = dynamic_cast<PlayLayer*>(getPlayLayer())) pl->playGravityEffect(m_bGravityFlipped);
		}
		if (t == kGameObjectTypeRedJumpRing) _isAccelerating = true;

		if (isRobot && _robotSprite) _robotSprite->runAnimation("jump_start");
		else if (isSpider && _spiderSprite)
		{
			_spiderSprite->stopTween();
			_spiderSprite->stopAnimations();
			_spiderSprite->tweenToAnimation("jump", 0.06f);
		}
		_robotFallAnimArmed = false;
		_hasEverHitRing = true;
		activateStreak();
	}
	else   // drop ring
	{
		_stateRingJump = false;
		float v41;
		if (flying)
		{
			v41 = (float)flipMod() * -14.0f;
			if (isBird) v41 = v41 * 0.8f;
		}
		else
		{
			v41 = (float)flipMod() * -15.0f;
			if (!isRobot && isSpider) v41 = v41 * 1.1f;
		}
		setYV(v41);
		if (isBall) runBallRotation2(); else runRotateAction();
		_isAccelerating = true;
		_hasEverHitRing = true;
		if (isBall || isSwing) _jumpBuffered = false;
		activateStreak();
	}

	incrementJumps();   // ringJump tail (:159960)
	obj->triggerActivated(this);   // GameObject::playerTouched — the orb's visuals, marks it used
}

void PlayerObject::pushButton()
{
	if (!this->inPlayLayer) return;
	// GJBaseGameLayer::handleButton: the input raises JumpPush (69) for the Event Link triggers (3604), and a
	// player locked by an Options trigger (2899 keys 165/199, toggleLockPlayer) ignores the press
	if (auto bgl = BaseGameLayer::getInstance()) bgl->gameEvent(69);
	pushButton(PlayerButton::Jump);
}

bool PlayerObject::pushButton(PlayerButton button)
{
	// (0x397f40 decides the result before the button acts: `!locked && !controls disabled`, also on a ring jump's early
	// return)
	const bool acts = !m_bIsLocked && !_controlsLocked;
	if (button == PlayerButton::Jump) pressJump();
	else pushDirection(button);
	return acts;
}

bool PlayerObject::releaseButton(PlayerButton button)
{
	const bool acts = !_controlsLocked;
	if (button == PlayerButton::Jump) releaseJump();
	else releaseDirection(button);
	return acts;
}

void PlayerObject::pressJump()
{
	if (!this->inPlayLayer) return;
	_holdingJumpButton = true;   // m_holdingButtons[1] = 1 before the lock test (pushButton 0x397f40)
	if (_controlsLocked) return;
	// Fresh press = a wave-trail corner (gd-re pushButton: placeStreakPoint when !m_jumpBuffered).
	if (!_jumpBuffered) placeStreakPoint();
	m_bIsHolding = true;
	_hasJustHeld = true;
	// GD pushButton: buffer the press, forget which rings this press already used,
	// then either jump right away (grounded, no ring touched) or try every touched ring now.
	_jumpBuffered = true;
	_stateRingJump = true;
	_padRingRelated = false;
	_ringRelatedSet.clear();
	updateJumpVariables();

	if (_touchingRings.empty())
	{
		const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
							_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
		if (m_bOnGround && (_currentGamemode == PlayerGamemodeBall || (!flying && _jumpBuffered)))
			updateJump(0.f);
	}
	else
	{
		std::vector<GameObject*> rings = _touchingRings, custom, other;
		for (GameObject* o : rings)
			(o->getGameObjectType() == kGameObjectTypeCustomRing ? custom : other).push_back(o);
		for (GameObject* o : custom) ringJump(o);
		for (GameObject* o : other) ringJump(o);
	}
}

void PlayerObject::releaseButton()
{
	if (!this->inPlayLayer) return;
	if (auto bgl = BaseGameLayer::getInstance()) bgl->gameEvent(70);   // JumpRelease (handleButton)
	releaseButton(PlayerButton::Jump);
}

void PlayerObject::releaseJump()
{
	if (!this->inPlayLayer) return;
	// releaseButton (2.2081 0x3981d0): m_holdingButtons[1] = 0, then nothing else while controls are disabled (+0xa2b)
	_holdingJumpButton = false;
	if (_controlsLocked) return;
	// Release edge = the matching wave-trail corner (gd-re releaseButton).
	if (_jumpBuffered) placeStreakPoint();
	_hasJustHeld = false;
	m_bIsHolding = false;
	// GD releaseButton: clear the buffer, end a robot boost and any dash.
	_jumpBuffered = false;
	_stateRingJump = false;
	_robotBoostKilled = true;
	if (m_bIsDashing) stopDashing();
}

// disablePlayerControls (2.2081 0x39f3b0): the buffered jump is dropped like a release (+0x985/+0x986 = 0, +0x99c = 1, stopDashing, a streak
// corner), buttons 2/3 are released, +0xa2b is set. The held-button map is NOT cleared: a jump held through the lock is still down after.
void PlayerObject::disablePlayerControls()
{
	if (_jumpBuffered) placeStreakPoint();
	_hasJustHeld = false;
	m_bIsHolding = false;
	_jumpBuffered = false;
	_stateRingJump = false;
	_robotBoostKilled = true;
	if (m_bIsDashing) stopDashing();
	// buttons 2 / 3 with the held map kept (+0xbc8 = 1): holding left (+0xb01) / right (+0xb00) end, and a push in that
	// direction stops (+0xb58) - a direction held through the lock no longer walks once it is let go of under the lock
	_holdingLeft = false;
	if (_platformerXVelocity < 0.0) _isMoving = false;
	_holdingRight = false;
	if (_platformerXVelocity > 0.0) _isMoving = false;
	_controlsLocked = true;
}

// releaseAllButtons (2.2081 0x39f100): buttons 1-3 let go of without events: held map cleared (+0xbc8 never set here) and, while controls are
// not disabled, the jump-release (+0x985/+0x986 = 0, +0x99c = 1, stopDashing, a streak corner) and direction releases (+0xb01 / +0xb00, +0xb58).
void PlayerObject::releaseAllButtons()
{
	_holdingJumpButton = false;
	_heldLeft = _heldRight = false;
	if (_controlsLocked) return;
	if (_jumpBuffered) placeStreakPoint();
	_hasJustHeld = false;
	m_bIsHolding = false;
	_jumpBuffered = false;
	_stateRingJump = false;
	_robotBoostKilled = true;
	if (m_bIsDashing) stopDashing();
	_holdingLeft = false;
	if (_platformerXVelocity < 0.0) _isMoving = false;
	_holdingRight = false;
	if (_platformerXVelocity > 0.0) _isMoving = false;
}

// PlayerObject::enablePlayerControls (2.2081 0x39f500): +0xa2b = 0, then `if (m_holdingButtons[1]) pushButton(1)` - the
// player's own pushButton, no JumpPush event
void PlayerObject::enablePlayerControls()
{
	_controlsLocked = false;
	// 0x39f51b-0x39f666: the direction still held takes over again - left first (held map 2), else right (3)
	if (_heldLeft) switchedDirTo(Button::Left);
	else if (_heldRight) switchedDirTo(Button::Right);
	if (_holdingJumpButton) pressJump();
}

// PlayerObject::create: GD's args are the garage's cube and ship (GJBaseGameLayer::createPlayer :417850); `layer` is the
// parent, and the game layer when it is one; the effects play in a PlayLayer
PlayerObject* PlayerObject::create(int playerFrame, Layer* layer)
{
	auto* player = new (std::nothrow) PlayerObject();
	const int ship = GameManager::getInstance()->getSelectedIcon(IconType::kIconTypeShip);
	if (!player || !player->init(playerFrame, ship, dynamic_cast<BaseGameLayer*>(layer), layer,
								 dynamic_cast<PlayLayer*>(layer) != nullptr))
	{
		delete player;
		return nullptr;
	}
	player->autorelease();
	return player;
}
// ---------------------------------------------------------------- robot / spider

// GD slerp2D: quaternion-style slerp on half angles, radians in/out.
static float slerp2D(float startAngle, float endAngle, float t)
{
	float halfStart = startAngle * 0.5f, halfEnd = endAngle * 0.5f;
	float cosStart = std::cos(halfStart), sinStart = std::sin(halfStart);
	float cosEnd = std::cos(halfEnd), sinEnd = std::sin(halfEnd);
	float dot = cosStart * cosEnd + sinStart * sinEnd;
	if (dot < 0.f) { dot = -dot; sinEnd = -sinEnd; cosEnd = -cosEnd; }
	float wStart, wEnd;
	if (1.f - dot > 0.0001f)
	{
		float theta = std::acos(dot);
		float sinTheta = std::sin(theta);
		wStart = std::sin(theta * (1.f - t)) / sinTheta;
		wEnd = std::sin(theta * t) / sinTheta;
	}
	else
	{
		wStart = 1.f - t;
		wEnd = t;
	}
	double out = std::atan2(sinStart * wStart + sinEnd * wEnd, cosStart * wStart + cosEnd * wEnd);
	return static_cast<float>(out + out);
}

// IDA :144749 PlayerObject::updateRotation(float dt, float angle).
void PlayerObject::updateRotationTo(float dt, float angleDeg)
{
	if (m_bIsDashing) return;
	float from = getRotation() * 0.017453f;
	float mult = m_playerSpeed * 0.175f;
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	// IDA :144772 (reads m_isOnGround2): ship half rate; a grounded non-ball
	// non-flyer off slopes levels out 3x faster
	if (_currentGamemode == PlayerGamemodeShip) mult *= 0.5f;
	else if (!flying && _currentGamemode != PlayerGamemodeBall && _isOnGround2 && !_onSlope && !_wasOnSlope) mult *= 3.f;
	float t = std::min(dt, dt * mult);
	float r = slerp2D(from, angleDeg * 0.017453f, t) * 57.296f;
	// IDA :144787: a platformer ship/ufo that turned round on a slope within the last two ticks snaps
	// straight to the target instead of easing
	if (m_bIsPlatformer && flying && _onSlope && _reverseRelated > 0) r = angleDeg;
	setRotation(r);
}

// GD updateRotation(float) for the robot and spider, run per substep with the
// 60-scaled dt: tilt to the exact slope angle while riding, ease upright otherwise (half rate in the air).
void PlayerObject::updateGroundRotation(float dt)
{
	// IDA 2.2 PlayerObject::updateRotation(float); the ship / UFO / wave tilt is updateShipRotation
	if (m_bIsDead || m_bIsDashing)
	{
		_shipRotRef = getPosition();   // (+2024 is set by the caller even while dashing)
		return;
	}
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	const bool robotLike = _currentGamemode == PlayerGamemodeRobot || _currentGamemode == PlayerGamemodeSpider;
	if (_currentGamemode != PlayerGamemodeBall)
	{
		if (_onSlope)
			updateSlopeRotation(dt);
		else if (flying)
			updateShipRotation(dt);
		else
		{
			bool handled = false;
			// IDA :144876 gates on m_isOnGround2 (+2044); playerIsFalling(-0.25) ends it
			if (_isOnGround2 && !playerIsFalling(-0.25f) && !_onSlope && !_wasOnSlope)
			{
				if (!(m_bIsPlatformer && _isRotating))   // a running platformer cube keeps its spin
				{
					stopRotation();
					updateRotationTo(dt, convertToClosestRotation(0.f));
				}
				handled = true;
			}
			if (!handled && robotLike && !_onSlope && !_wasOnSlope)
				updateRotationTo(dt * 0.5f, 0.f);
		}
	}
	if (_rotSpeed != 0.f)
	{
		const float v4 = (_isBallRotating && _currentGamemode == PlayerGamemodeBall) ? _rotateSpeed : 1.f;
		setRotation(getRotation() + (dt / 60.f) * _rotSpeed * v4);
	}
	_shipRotRef = getPosition();   // GJBaseGameLayer::update tail: +2024 = position
}

// spiderTestJump (2.2081 0x394340): spiderTestJumpInternal(false) (GD's wrapper drops its argument), then the SpiderTeleport event (18, extra ID =
// player uid) and, for a cube or robot an orb / pad sent, rotation snapped to the floor: 0 / 180 by gravity, 270 / 90 sideways (+0x9c3).
void PlayerObject::spiderTestJump(bool dynamic)
{
	(void)dynamic;
	spiderTestJumpInternal(false);
	if (auto bgl = BaseGameLayer::getInstance()) bgl->gameEvent(18, 0, _uniqueID + 1);
	if (isCubeLikeMode())
	{
		stopRotation();
		const bool up = isGravityFlipped();
		setRotation(_isSideways ? (up ? 90.f : 270.f) : (up ? 180.f : 0.f));
	}
}

// spiderTestJumpInternal (2.2081 0x3943f0; IDA :155203-155216) + playSpiderDashEffect. dynamic (GD: search over
// staticObjectsInRect, not the section objects) is false on every GD path (spiderTestJump passes false); the search here is the section one.
void PlayerObject::spiderTestJumpInternal(bool dynamic)
{
	(void)dynamic;
	auto pl = dynamic_cast<PlayLayer*>(getPlayLayer());
	if (!pl) return;
	const bool up = isGravityFlipped();
	const Vec2 from = getPosition();
	const float target = pl->spiderTeleportY(this);

	// along the travel axis: x when the gameplay is rotated
	if (_isSideways) { setPositionX(target); m_prevPos.x = target; }
	else { setPositionY(target); m_prevPos.y = target; }   // the teleport is not movement (lastPosition follows)
	flipGravity(!up, true);        // halves yVel, overwritten below
	_lastSpiderFlipTime = _totalTime;
	m_dYVel = gdRoundVel(-flipMod());          // one unit toward the new floor
	_isOnGround3 = false;   // 2.2081 spiderTestJumpInternal 0x395057 (after setYVelocity)
	_jumpBuffered = false;
	_stateRingJump = false;
	resetCollisionLog(true);
	// classic mode only (not in the IDA tail); in platformer the landing's own collision sets the ground
	if (!m_bIsPlatformer) setIsOnGround(true);
	m_isRising = false;            // maybeIsBoosted = false

	playSpiderDashEffect(from, getPosition());

	// spiderTestJumpInternal tail (:155225-155229): sideways, platformer or isInBasicMode (cube/robot) -> the
	// teleport camera check with margin 60
	if (_isSideways || pl->isPlatformer() || isCubeLikeMode())
		pl->checkCameraLimitAfterTeleport(this, 60.f);
}

// IDA :145700 PlayerObject::playSpiderDashEffect.
void PlayerObject::playSpiderDashEffect(Vec2 from, Vec2 to)
{
	// (2.2081 :417557: the effect only for a player with effects (+0x7e4 m_playEffects = inPlayLayer), not hidden)
	if (inPlayLayer && !_playerHidden)
		playSpiderDashArt(from, to);
	// :417712: the ground particles restart at the new surface, unless hidden or a platformer spider
	if (!_playerHidden && (_currentGamemode != PlayerGamemodeSpider || !m_bIsPlatformer))
		dragEffect1->resetSystem();
}

void PlayerObject::playSpiderDashArt(Vec2 from, Vec2 to)
{
	from.x += 7.5f * reverseMod();   // (m_isGoingLeft ? -1 : 1) * 7.5
	to.x += 7.5f * reverseMod();
	to.x += 6.f;      // GameManager +669 unset: the circles get an extra x nudge

	auto bgl = BaseGameLayer::getInstance();
	ax::Node* fxLayer = (bgl && bgl->objectLayer()) ? bgl->objectLayer() : static_cast<ax::Node*>(gameLayer);
	const bool packed = fxLayer != static_cast<ax::Node*>(gameLayer);
	const Color32 glow = _switchSpiderTeleportColor ? fireColor1() : fireColor2();   // +0xab9 (gv 0061) ? +0xa8a : +0xa8d
	const float size = _vehicleSize;

	// three CCCircleWaves: a collapsing disc at the start (opacity mod 0.42), a bigger one at the
	// landing spot (0.84), and an expanding outline ring at the landing spot.
	auto addCircle = [&](Vec2 at, float r0, float r1, float dur, bool filled, float mod) {
		if (GameManager::getInstance()->_performanceMode) return;   // playSpiderDashEffect (:145790): no circles in Low Detail
		// all three are created with easingOut = 0 (:145789-145858): LINEAR radius + opacity; the 0.42 / 0.84 are
		// the wave's +300 opacity MOD (:145820 / :145845), not its tweened opacity
		if (auto c = CircleWave::create(dur, Color32{glow.r, glow.g, glow.b, 255}, r0, r1, false, filled, 2.f, false))
		{
			c->_opacityMod = mod;
			c->setPosition(at);
			fxLayer->addChild(c, packed ? BaseGameLayer::kTrailLocalZ : 0);
		}
	};
	addCircle(from, 13.f * size, 1.f, 0.15f, true, 0.42f);
	addCircle(to, 26.f * size, 2.f, 0.25f, true, 0.84f);
	addCircle(to, 10.f * size, 45.f * size, 0.25f, false, 1.f);

	// flashPlayer(0.3, 0.05, white, white): the spider flashes white and fades back
	flashPlayer(0.3f, 0.05f, Color32{255, 255, 255, 255});

	// spider pop: setScale(0.4) then EaseElasticOut(ScaleTo(0.45, 1), period 0.35), tag 10
	if (_spiderSprite)
	{
		_spiderSprite->stopActionByTag(10);
		_spiderSprite->setScale(0.4f);
		auto pop = EaseElasticOut::create(ScaleTo::create(0.45f, 1.f), 0.35f);
		pop->setTag(10);
		_spiderSprite->runAction(pop);
	}

	// the dash streak: spiderDash_001..008 @ 0.04s, additive, z 40 in the object layer, stretched
	// between the two positions. Vertical teleport: rotation -90 (90 when now upside down).
	if (auto streak = Sprite::createWithSpriteFrameName("spiderDash_002.png"))
	{
		streak->setStretchEnabled(false);
		streak->setBlendFunc(BlendFunc::ADDITIVE);
		streak->setRotation(isGravityFlipped() ? 90.f : -90.f);
		streak->setScaleX((std::fabs(from.y - to.y) + 30.f) / streak->getContentSize().width);
		streak->setPosition({from.x, from.y + (to.y - from.y) * 0.5f});
		streak->setColor(glow);
		auto cache = SpriteFrameCache::getInstance();
		Vector<SpriteFrame*> frames;
		for (int i = 1; i <= 8; i++)
			if (auto f = cache->getSpriteFrameByName(fmt::format("spiderDash_{:03d}.png", i))) frames.pushBack(f);
		if (auto anim = Animation::createWithSpriteFrames(frames, 0.04f))
			streak->runAction(Sequence::create(Animate::create(anim), RemoveSelf::create(), nullptr));
		fxLayer->addChild(streak, packed ? BaseGameLayer::kPlayerFx40LocalZ : 40);
	}
}

GJRobotSprite* PlayerObject::activeRobotSprite()
{
	if (_currentGamemode == PlayerGamemodeRobot) return _robotSprite;
	if (_currentGamemode == PlayerGamemodeSpider) return _spiderSprite;
	return nullptr;
}

// IDA :148856 (the gd-re version is wrong): walk at <=0.9, run at <=1.1, else run (run2 needs a
// shop item). Leaving `walk` steps the new animation 0.1s forward.
void PlayerObject::playDynamicSpiderRun()
{
	if (!_spiderSprite || m_bIsDashing) return;
	std::string next = m_playerSpeed <= 0.9f ? "walk" : "run";
	const bool fromWalk = _spiderSprite->currentAnimation() == "walk";
	_spiderSprite->runAnimation(next);
	if (fromWalk && next != "walk") _spiderSprite->offsetCurrentAnimation(0.1f);
}

// IDA :150248 updateRobotAnimationSpeed.
void PlayerObject::updateRobotAnimationSpeed()
{
	float speedFactor = 1.f;
	if (m_playerSpeed == 0.7f) speedFactor = 0.9f;
	else if (m_playerSpeed == 0.9f) speedFactor = 1.f;
	else if (m_playerSpeed == 1.1f) speedFactor = 1.15f;
	else if (m_playerSpeed == 1.3f) speedFactor = 1.3f;
	else if (m_playerSpeed == 1.6f) speedFactor = 1.5f;
	const float m = _vehicleSize < 1.f ? 0.85f : 1.f;
	if (_robotSprite) _robotSprite->setAnimationSpeed(speedFactor / m);
	if (_spiderSprite) _spiderSprite->setAnimationSpeed(speedFactor / (m_playerSpeed >= 1.1f ? m * 1.1f : m));
	if (_currentGamemode == PlayerGamemodeSpider && _spiderSprite &&
		(_spiderSprite->currentAnimation() == "walk" || _spiderSprite->currentAnimation() == "run"))
		playDynamicSpiderRun();
}

// IDA :141079 PlayerObject::animationFinished (gd-re :922 uses the wrong names).
void PlayerObject::robotAnimationFinished(GJRobotSprite* s, const std::string& name)
{
	if (name == "jump_start") { if (s == _robotSprite) s->runAnimation("jump_loop"); }
	else if (name == "fall_start") s->runAnimation("fall_loop");
	else if (name == "idle02") s->runAnimation("idle01");
}

void PlayerObject::updateRobotSpiderColors()
{
	if (!m_pMainSprite || !m_pSecondarySprite) return;
	Color32 main = getMainColor(), sec = getSecondaryColor();

	// Glow (updateGlowColor :146102-146282 / updatePlayerGlow :148030): shown when the garage glow is on
	// OR forced by a black primary colour; colour from the table below, then GameToolbox::strongColor.
	{
		auto isBlack = [](Color32 c) { return c.r == 0 && c.g == 0 && c.b == 0; };
		Color32 glowCol;
		bool forced = false;
		if (!isBlack(main)) glowCol = isBlack(sec) ? main : sec;
		else { forced = true; glowCol = isBlack(sec) ? Color32{255, 255, 255} : sec; }
		auto strong = [](Color32 c) {   // GameToolbox::strongColor :43436
			if (c.r == 255 || c.g == 255 || c.b == 255) return c;
			int mx = std::max<int>(c.r, std::max<int>(c.g, c.b));
			float k = mx > 0 ? 255.f / (float)mx : 1.5f;
			if (k > 1.5f) k = 1.5f;
			return Color32{(uint8_t)(unsigned)(c.r * k), (uint8_t)(unsigned)(c.g * k), (uint8_t)(unsigned)(c.b * k)};
		};
		glowCol = strong(glowCol);
		if (_hasCustomGlowColor) glowCol = _customGlowColor;   // +1904: the custom glow colour, as is
		const bool glowOn = forced || _hasGlow;                 // +1482 (GameManager m_playerGlow)
		for (GJRobotSprite* rs : {_robotSprite, _spiderSprite})
		{
			if (!rs) continue;
			rs->setGlowColor(glowCol);
			if (glowOn && rs->isVisible()) rs->showGlow(); else rs->hideGlow();
		}
	}
	// the robot/spider parts show the DISPLAYED colours (a flashPlayer lerp included)
	if (_robotSprite) _robotSprite->setColors(_dispMain, _dispSec);
	if (_spiderSprite) _spiderSprite->setColors(_dispMain, _dispSec);
	updateGlowColor();
}

// PlayerObject::updateGlowColor (:146240-146262): m_iconGlow and m_vehicleGlow take the custom glow colour (+1904) if enabled, else
// +2125 (fireColor2 = strong(colour 2 / colour 1 / white)). The parts' opacity is kept.
void PlayerObject::updateGlowColor()
{
	const Color32 c = _hasCustomGlowColor ? _customGlowColor : fireColor2();
	for (Sprite* g : {_iconGlow, _vehicleGlow})
	{
		if (!g) continue;
		g->setColor(Color32(c.r, c.g, c.b, g->getOpacity()));
		g->updateDisplayedOpacity(getDisplayedOpacity());
	}
}

// PlayerObject::updatePlayerGlow (:148009) + updateGlowColor's visibility (:146222). GD rotates the whole player;
// OpenDash spins the icon SPRITE, so the glow also copies the sprite rotation and flips.
void PlayerObject::updatePlayerGlow()
{
	if (!_iconGlow || !_vehicleGlow) return;
	const bool legged = _currentGamemode == PlayerGamemodeRobot || _currentGamemode == PlayerGamemodeSpider;
	const bool on = (isBlackColor(_baseMain) || _hasGlow) && !legged;
	auto follow = [](Sprite* glow, Sprite* src, const std::string& frameName, bool show) {
		if (!show || !src || !src->isVisible() || frameName.empty())
		{
			glow->setVisible(false);
			return;
		}
		if (glow->getName() != frameName)
		{
			SpriteFrame* f = SpriteFrameCache::getInstance()->findFrame(frameName);
			if (!f)
			{
				glow->setVisible(false);
				return;
			}
			glow->setSpriteFrame(f);
			glow->setName(frameName);
		}
		glow->setPosition(src->getPosition());
		glow->setScaleX(src->getScaleX());
		glow->setScaleY(src->getScaleY());
		glow->setRotationSkewX(src->getRotationSkewX());
		glow->setRotationSkewY(src->getRotationSkewY());
		glow->setFlippedX(src->isFlippedX());
		glow->setFlippedY(src->isFlippedY());
		glow->setVisible(true);
	};
	switch (_currentGamemode)
	{
	case PlayerGamemodeBall: follow(_iconGlow, _ballSprite, _ballGlowFrame, on); break;
	case PlayerGamemodeSwing: follow(_iconGlow, _swingSprite, _swingGlowFrame, on); break;
	case PlayerGamemodeWave: follow(_iconGlow, _waveSprite, _waveGlowFrame, on); break;
	default: follow(_iconGlow, m_pMainSprite, _cubeGlowFrame, on); break;
	}
	switch (_currentGamemode)
	{
	case PlayerGamemodeShip: follow(_vehicleGlow, m_pShipSprite, _shipGlowFrame, on); break;
	case PlayerGamemodeUFO: follow(_vehicleGlow, _ufoSprite, _ufoGlowFrame, on); break;
	default: _vehicleGlow->setVisible(false); break;
	}
}

void PlayerObject::visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags)
{
	updatePlayerGlow();
	GameObject::visit(renderer, parentTransform, parentFlags);
}

// updatePlayerFrame (:146398-146493): the icon, secondary, glow and whitener (`_extra_001`) frames of
// cube `id` on the icon sprite (kept as the frame to restore while the icon holds a robot head)
void PlayerObject::setCubeFrame(int id)
{
	auto cache = SpriteFrameCache::getInstance();
	GameManager::getInstance()->loadIcon(id, kIconTypeCube);
	std::string base = fmt::format("player_{:02d}", id);
	SpriteFrame* main = cache->findFrame(base + "_001.png");
	if (!main)
	{
		base = "player_01";
		main = cache->findFrame(base + "_001.png");
	}
	_shownCubeFrame = id;
	if (!main || !m_pMainSprite) return;
	_cubeFrameName = base + "_001.png";
	_cubeGlowFrame = base + "_glow_001.png";
	if (_currentGamemode != PlayerGamemodeRobot && _currentGamemode != PlayerGamemodeSpider)
		m_pMainSprite->setSpriteFrame(main);
	const Vec2 centre = main->getOriginalSize() / 2.f;
	if (auto f = cache->findFrame(base + "_2_001.png")) m_pSecondarySprite->setSpriteFrame(f);
	m_pSecondarySprite->setPosition(centre);
	if (auto e = dynamic_cast<Sprite*>(m_pMainSprite->getChildByTag(kIconExtraTag)))
	{
		SpriteFrame* f = cache->findFrame(base + "_extra_001.png");
		if (f) e->setSpriteFrame(f);
		e->setPosition(centre);
		e->setVisible(f != nullptr);
	}
}

// updatePlayerRollFrame (:146495-146585): the same on the ball sprite (`player_ball_%02d`, 0..118)
void PlayerObject::setBallFrame(int id)
{
	auto cache = SpriteFrameCache::getInstance();
	GameManager::getInstance()->loadIcon(id, kIconTypeBall);
	std::string base = fmt::format("player_ball_{:02d}", id);
	SpriteFrame* main = cache->findFrame(base + "_001.png");
	if (!main)
	{
		base = "player_ball_01";
		main = cache->findFrame(base + "_001.png");
	}
	_shownBallFrame = id;
	if (!main || !_ballSprite) return;
	_ballGlowFrame = base + "_glow_001.png";
	_ballSprite->setSpriteFrame(main);
	const Vec2 centre = main->getOriginalSize() / 2.f;
	if (auto f = cache->findFrame(base + "_2_001.png")) _ballSecondarySprite->setSpriteFrame(f);
	_ballSecondarySprite->setPosition(centre);
	if (auto e = dynamic_cast<Sprite*>(_ballSprite->getChildByTag(kIconExtraTag)))
	{
		SpriteFrame* f = cache->findFrame(base + "_extra_001.png");
		if (f) e->setSpriteFrame(f);
		e->setPosition(centre);
		e->setVisible(f != nullptr);
	}
}

// togglePlayerScale (gd-re :3737-3770, IDA :150368): with gv 0060 "Default Mini Icon" the mini cube / ball use frame 0
// (player_00 / player_ball_00) and get the selection back at normal size. Per-mode sprites are kept current here.
void PlayerObject::updateMiniIconFrames()
{
	const bool defaultIcon = _defaultMiniIcon && _vehicleSize != 1.f;
	const int cube = defaultIcon ? 0 : _cubeFrameID;
	const int ball = defaultIcon ? 0 : _ballFrameID;
	if (cube != _shownCubeFrame) setCubeFrame(cube);
	if (ball != _shownBallFrame) setBallFrame(ball);
}

// GJBaseGameLayer::createPlayer (:417850-417940): colours colorForIdx(GM colour 1 / 2) - player 2 the
// other way round - and the custom glow colour when GameManager m_playerGlowColor >= 0
void PlayerObject::applyGameManagerIcons(bool player2)
{
	auto gm = GameManager::getInstance();
	const Color32 c1 = GameToolbox::colorForIdx(gm->_playerColor);
	const Color32 c2 = GameToolbox::colorForIdx(gm->_playerColor2);
	setMainColor(player2 ? c2 : c1);
	setSecondaryColor(player2 ? c1 : c2);
	if (gm->_playerGlowColor >= 0)
	{
		_hasCustomGlowColor = true;
		_customGlowColor = GameToolbox::colorForIdx(gm->_playerGlowColor);
	}
	else
		_hasCustomGlowColor = false;
	updateRobotSpiderColors();   // -> updateGlowColor
}

// PlayerFireBoostSprite::loopFireAnimation (:140700)
void PlayerObject::swingFireLoop(int i)
{
	ax::Sprite* f = _swingFire[i];
	if (!f) return;
	const float s = _swingFireScale[i] * _robotFireScale;   // (the -hd flame frame under uhd: x2, as the robot's)
	f->stopAllActions();
	f->runAction(ax::RepeatForever::create(ax::Sequence::create(ax::ScaleTo::create(0.06f, s * 1.2f, s),
																	ax::ScaleTo::create(0.06f, s * 0.6f, s * 1.5f), nullptr)));
}
// animateFireIn (:151019): ScaleTo(0.06, s*0.6, s*1.5) then the loop
void PlayerObject::swingFireIn(int i)
{
	ax::Sprite* f = _swingFire[i];
	if (!f) return;
	const float s = _swingFireScale[i] * _robotFireScale;   // (the -hd flame frame under uhd: x2, as the robot's)
	f->stopAllActions();
	f->runAction(ax::Sequence::create(ax::ScaleTo::create(0.06f, s * 0.6f, s * 1.5f),
									  ax::CallFunc::create([this, i]() { swingFireLoop(i); }), nullptr));
}
// animateFireOut (:151051): ScaleTo(0.4, 0.01)
void PlayerObject::swingFireOut(int i)
{
	ax::Sprite* f = _swingFire[i];
	if (!f) return;
	f->stopAllActions();
	f->runAction(ax::ScaleTo::create(0.4f, 0.01f, 0.01f));
}
// PlayerObject::updateSwingFire (:151075): the flame on the side gravity pushes toward burns, the other goes out;
// sideways (+1971) != upside down (+1967) swaps the pair
void PlayerObject::updateSwingFire()
{
	int in = 2, out = 1;   // v6 = +1536, v5 = +1532
	ax::ParticleSystemQuad* on = _swingBurst[1];
	ax::ParticleSystemQuad* off = _swingBurst[0];
	if (_isSideways != m_bGravityFlipped) { std::swap(in, out); std::swap(on, off); }
	swingFireIn(in);
	if (on) on->resumeSystem();   // CCParticleSystem::resumeSystem (:151102); resumeEmissions does not restart a stopped system
	swingFireOut(out);
	if (off) off->stopSystem();
}
// PlayerObject::disableSwingFire (:145116)
void PlayerObject::disableSwingFire()
{
	for (ax::Sprite* f : _swingFire)
		if (f) { f->setVisible(false); f->stopAllActions(); }
	for (ax::ParticleSystemQuad* p : _swingBurst)
		if (p) p->stopSystem();
}
// PlayerObject::setPosition (:144059-144080): an active burst sits on its flame; update (:161262-161276) aims them
void PlayerObject::updateSwingFireParticles()
{
	if (_currentGamemode != PlayerGamemodeSwing) return;
	const float rot = getRotation();
	if (_swingBurst[0]) _swingBurst[0]->setAngle(((45.f - rot) - 180.f) + (_isGoingLeft ? 90.f : 0.f));
	if (_swingBurst[1]) _swingBurst[1]->setAngle(((-rot - 45.f) - 180.f) + (_isGoingLeft ? -90.f : 0.f));
	for (int k = 0; k < 2; ++k)
	{
		ax::ParticleSystemQuad* p = _swingBurst[k];
		ax::Sprite* f = _swingFire[k + 1];
		if (p && f && p->isActive() && p->getParent())
			p->setPosition(p->getParent()->convertToNodeSpace(_artLayer->convertToWorldSpace(f->getPosition())));
	}
}

// The robot boost flame (PlayerObject::update ~:161170, setPosition ~:144033)
void PlayerObject::updateRobotFire()
{
	if (!_robotFire) return;
	const bool boosting = _currentGamemode == PlayerGamemodeRobot && _jumpBuffered && !_robotBoostKilled &&
						  m_isRising && _robotBoostTime > 0.270000011 && _robotBoostTime < 1.5;
	const float k = _robotFireScale;
	if (boosting)
	{
		if (!_robotFire->isVisible())
		{
			_robotFire->stopAllActions();
			_robotFire->setScale(0.1f * k);
			_robotFire->setVisible(true);
			_robotFire->runAction(Sequence::create(ScaleTo::create(0.05f, 1.44f * k, 0.9f * k),
												   ScaleTo::create(0.05f, 0.72f * k, 1.35f * k),
												   ScaleTo::create(0.05f, 1.8f * k, 0.9f * k),
												   ScaleTo::create(0.05f, 0.9f * k, 1.35f * k),
												   ScaleTo::create(0.05f, 1.8f * k, 0.9f * k), nullptr));
		}
	}
	else if (_robotFire->isVisible() && !_robotFire->getActionByTag(9))
	{
		_robotFire->stopAllActions();
		auto out = Sequence::create(ScaleTo::create(0.15f, 0.05f * k, 0.1f * k), Hide::create(), nullptr);
		out->setTag(9);
		_robotFire->runAction(out);
	}
	if (_currentGamemode == PlayerGamemodeRobot && _robotSprite)
	{
		if (ax::Sprite* foot = _robotSprite->part(6))
		{
			Vec2 world = foot->convertToWorldSpace({foot->getContentSize().width * 0.5f, 2.5f});
			_robotFire->setPosition(_artLayer->convertToNodeSpace(world));
			_robotFire->setRotation(foot->getRotation() * _robotSprite->getScaleX() + _robotSprite->getRotation());
		}
	}

	// The boost burst (update :161217-161232): emits while the boost is between 0.1 and 1.5, at the flame's world
	// position. Mini: GD uses loadScaledDefaults(vehicleSize); approximated here by scaling the emitter node.
	if (_robotBurst)
	{
		const bool burst = _currentGamemode == PlayerGamemodeRobot && _jumpBuffered && !_robotBoostKilled &&
						   m_isRising && _robotBoostTime > 0.1 && _robotBoostTime < 1.5 && !m_bIsDead;
		if (burst && !_robotBurst->isActive()) _robotBurst->resumeEmissions();
		else if (!burst && _robotBurst->isActive()) _robotBurst->pauseEmissions();
		_robotBurst->setScale(_vehicleSize);   // (angle / posVar: updatePlayerArt - GD's update never sets them)
		if (_robotBurst->getParent())
			_robotBurst->setPosition(_robotBurst->getParent()->convertToNodeSpace(_artLayer->convertToWorldSpace(_robotFire->getPosition())));
	}
}

// ---------------------------------------------------------------- platformer: horizontal motion
// Port of the IDA 2.206 dump, transliterated with its gotos; keep the branch structure.

// The ball's roll in platformer on ice (the tail of updateMove, IDA :149591-149723): the rotation follows a smoothed copy
// of the x velocity (+2000) that chases the real one at 0.1-0.3 a tick.
float PlayerObject::platformerIceRoll(float dt, bool left, bool right)
{
	const double v66 = _platformerXVelocity;
	float& x2 = _xVelocityRelated2;
	float v71 = 0.f, v72 = 0.f, v73 = 0.f;
	if (v66 >= 0.0 || (v71 = x2, x2 <= 0.f))
	{
		if (v66 <= 0.0) goto LABEL_250;
	}
	else
	{
		if (left) goto LABEL_258;
		if (v66 <= 0.0) goto LABEL_251;
	}
	if (x2 < 0.f && right) goto LABEL_258;
LABEL_250:
	v71 = x2;
	if (x2 <= 0.f)
	{
		if (x2 >= 0.f) { v72 = 0.1f; goto LABEL_259; }
		goto LABEL_255;
	}
LABEL_251:
	if (v66 <= v71)
	{
		if (v71 >= 0.f)
		{
			v72 = 0.1f;
			goto LABEL_260;
		}
		goto LABEL_255;
	}
LABEL_258:
	v72 = 0.2f;
	goto LABEL_259;
LABEL_255:
	v72 = 0.1f;
	if (v66 < v71) v72 = 0.2f;
LABEL_259:
	v71 = x2;
	if (x2 <= 0.f) goto LABEL_262;
LABEL_260:
	if (v66 > v71 && right)
	{
		if (!left) { v72 = 0.3f; goto LABEL_275; }
		goto LABEL_271;
	}
LABEL_262:
	if (v71 >= 0.f || v66 >= v71)
	{
		if (left) goto LABEL_272;
		goto LABEL_267;
	}
	if (!left) goto LABEL_267;
LABEL_271:
	v72 = 0.3f;
LABEL_272:
	v73 = v71 - dt * v72;
	goto LABEL_284;
LABEL_267:
	if (!right)
	{
		if (!_platformerMovingLeft && v66 >= v71)
		{
			if (_platformerMovingRight || v66 > v71) goto LABEL_275;
			if (v71 <= 0.f)
			{
				if (v71 >= 0.f) goto LABEL_285;
				float v75 = (dt * v72) * 0.5f;
				if (-v71 <= v75) v75 = -v71;
				v73 = v71 + v75;
			}
			else
			{
				float v74 = (dt * v72) * 0.5f;
				if (v71 <= v74) v74 = v71;
				v73 = v71 - v74;
			}
			goto LABEL_284;
		}
		goto LABEL_272;
	}
LABEL_275:
	v73 = v71 + dt * v72;
LABEL_284:
	x2 = v73;
LABEL_285:
	x2 = std::clamp(x2, -5.f, 5.f);
	return x2;
}

// PlayerObject::updateMove (IDA :148936), from update() in platformer only: the x velocity.
void PlayerObject::updateMove(float dt)
{
	const bool isShip = _currentGamemode == PlayerGamemodeShip;
	const bool isBird = _currentGamemode == PlayerGamemodeUFO;
	const bool isBall = _currentGamemode == PlayerGamemodeBall;
	const bool isRobot = _currentGamemode == PlayerGamemodeRobot;
	const bool isSpider = _currentGamemode == PlayerGamemodeSpider;
	const bool onSlope = _onSlope;                                                  // v3
	double maxSpeed = m_playerSpeed * m_dXVel;                                       // v5
	if (_onSlope && !_slopeFlipGravityRelated && !_maybeUpsideDownSlope) maxSpeed = maxSpeed * std::cos(_slopeAngle);
	const double xv0 = _platformerXVelocity;                                         // v9
	float accel = _isOnIce ? 0.2f : 1.0f;                                            // v10
	const bool anyDir = _holdingLeft || _holdingRight || _platformerMovingLeft || _platformerMovingRight;   // v87
	bool decelerate = _isOnGround2;                                                  // v12
	const bool groundedAtStart = _isOnGround2;
	// the direction in effect (v7 left, v8 right): the one pressed last wins when both are held
	bool left, right;
	int sign;                                                                        // v13
	if (!_holdingLeft || (_holdingRight && !_leftPressedFirst))
	{
		left = false;
		right = _holdingRight;
		if (!_isOnIce && !_isOnGround2 && _isSlidingRight)
		{
			if (_maybeSlidingTime > 0) accel = 0.2f;
			else
			{
				const double t = _totalTime - _maybeSlidingStartTime;
				if (t < 0.5) accel = static_cast<float>((t + t) * 0.800000012 + 0.200000003);
			}
		}
		sign = 1;
	}
	else
	{
		left = true;
		right = false;
		if (!_isOnIce && !_isOnGround2 && !_isSlidingRight)
		{
			if (_maybeSlidingTime > 0) accel = 0.2f;
			else
			{
				const double t = _totalTime - _maybeSlidingStartTime;
				if (t < 0.5) accel = static_cast<float>((t + t) * 0.800000012 + 0.200000003);
			}
		}
		sign = -1;
	}
	const double dtd = dt;                                                           // v14
	const double half = dt * 0.5;                                                    // v15
	double step = half * accel;                                                      // v16

	bool slideBoost = false;                                                         // v17
	if ((_platformerMovingLeft && left) || (_platformerMovingRight && right))
	{
		if (std::fabs(xv0) < maxSpeed * 0.949999988) slideBoost = false;
		else slideBoost = onSlope ? !_maybeUpsideDownSlope : false;
	}
	if (_isSliding || slideBoost)
	{
		double m = 1.0;
		if (_yVelBeforeSlope < 0.0) m = _yVelBeforeSlope / -15.0 * 0.300000012 + 1.0;
		if (slideBoost) _maybeSlopeForce = _maybeSlopeForce + static_cast<float>(dt * 0.25) * m;
		_isSliding = true;
		maxSpeed = maxSpeed + _maybeSlopeForce;
	}
	if (left ? xv0 > 0.0 : (right && xv0 < 0.0)) step = step * 1.5;   // turning round

	double decel;                                                                    // v23
	if (!left && !right)
	{
		// LABEL_58 (:149131-149175): standing on the ground the robot / spider eases into idle01 unless it is already
		// idling (0.2 s tween)
		if (groundedAtStart)
			if (GJRobotSprite* rs = activeRobotSprite())
				if (rs->currentAnimation() != "idle01" && rs->currentAnimation() != "idle02") rs->tweenToAnimation("idle01", 0.2f);
		if (_isOnIce)
			decel = static_cast<double>(0.2f);
		else
		{
			float v28 = 0.2f;
			const float v29 = _platformerVelocityRelated;
			float v30 = v29 + 0.2f;
			if (v30 >= 1.0f) v30 = 1.0f;
			decel = v30;
			if (!_isOnGround2)
			{
				if (isShip || isBall || isBird) v28 = 0.02f;
				else if (isRobot) v28 = 0.1f;
				else v28 = isSpider ? 0.1f : 0.05f;
			}
			_platformerVelocityRelated = v29 + dt * v28;
		}
		decelerate = true;
	}
	else
	{
		// LABEL_46
		_platformerVelocityRelated = 0.f;
		if ((left && xv0 > -maxSpeed) || (right && xv0 < maxSpeed)) _platformerXVelocity = xv0 + step * static_cast<double>(sign);
		// :149227-149246: on the ground the robot runs its run cycle, the spider its dynamic run
		if (groundedAtStart)
		{
			if (_currentGamemode == PlayerGamemodeRobot && _robotSprite) _robotSprite->runAnimation(_currentRobotAnimation);
			else if (_currentGamemode == PlayerGamemodeSpider) playDynamicSpiderRun();
		}
		decel = static_cast<double>(0.05f);
		decelerate = false;
	}

	// LABEL_88
	const double xv1 = _platformerXVelocity;                                         // v31
	if (std::fabs(xv1) < 0.5) _affectedByForces = false;
	if (_affectedByForces || _isMoving) decelerate = true;
	const bool slopeDir = _maybeGoingCorrectSlopeDirection;                          // v32
	if ((_maybeHasStopped || _affectedByForces || _isMoving) && !_isOnIce)
	{
		if (_decreaseBoostSlide) decel = static_cast<double>(0.05f);
		else decel = anyDir ? static_cast<double>(0.05f) : static_cast<double>(0.2f);
	}
	else if (_maybeGoingCorrectSlopeDirection && !_isOnIce)
		decel = static_cast<double>(0.1f);

	// sliding down a steep slope (performSlideCheck): the slope pushes the player along it
	const bool movL = _platformerMovingLeft;                                         // v33
	if (_platformerMovingLeft || _platformerMovingRight)
	{
		_isSlidingRight = movL;
		float pushSign = 1.f;                                                         // v34
		bool push = false, checkSlope = false;
		if (movL)
		{
			pushSign = -1.f;
			if (!left) { push = true; checkSlope = true; }
			else if (_platformerMovingRight && !right) push = true;
		}
		else if (!right)
			push = true;
		if (push)
		{
			// off the slope the push still runs for the tick the "moving" flag outlives it, with the 40-degree floor
			double angle;                                                             // v35
			if ((checkSlope && !_currentSlope) || !_onSlope)
				angle = 40.0;
			else
			{
				angle = std::fabs(_slopeAngleRadians * 57.296f);
				if (angle > 80.0) angle = 80.0;
				else if (angle <= 40.0) angle = 40.0;
			}
			const double t = (angle - 40.0) / 40.0;                                  // v36
			double v37 = half * (t * 0.5 + 0.5) * 0.400000006;
			if (isShip) v37 = v37 * 0.699999988;
			const bool against = (movL && xv1 > 0.0) || (_platformerMovingRight && xv1 < 0.0);
			if (against)
			{
				// LABEL_128
				double v38 = t * 0.699999988 + 1.35000002;
				if (isShip) v38 -= 0.25;
				else if (isBall) v38 -= 0.280000001;
				else if (isSpider) v38 -= 0.200000003;
				if (_isOnIce) v38 = v38 * 4.0;
				if ((movL && !right) || (_platformerMovingRight && !left)) v38 = v38 * 0.800000012;
				const double v40 = step * v38;
				if (std::fabs(v40) > std::fabs(v37)) v37 = v40;
			}
			else
			{
				bool addStep;
				if (_platformerMovingRight) addStep = !((!movL || !right) && !left);
				else addStep = !(!movL || !right);
				if (addStep) v37 = v37 + step;
			}
			// LABEL_147
			if (_onSlope && !_isOnGround4 && _maybeSlidingTime > 0 && !_maybeUpsideDownSlope) _platformerXVelocity = xv1 * 0.800000012;
			decelerate = false;
			_platformerXVelocity = _platformerXVelocity + v37 * pushSign;
		}
	}

	// LABEL_153: friction (every path through LABEL_162..175 comes down to the one `decelerate` flag; the only other thing
	// it does is drop the "going the slope's way" flag once the player is no longer going that way)
	{
		if (slopeDir && !_isOnIce && !_platformerMovingLeft && !_platformerMovingRight)
		{
			const double xv = _platformerXVelocity;
			const bool sameWay = _isSlidingRight ? xv <= 0.0 : xv >= 0.0;
			if (!sameWay) _maybeGoingCorrectSlopeDirection = false;
		}
		bool stopAll = false;
		bool doDecel = decelerate;
		if (!doDecel)
		{
			// LABEL_165: only over the top speed does friction bring it back down
			const double v43 = _platformerXVelocity, v44 = std::fabs(v43);
			if (v44 > maxSpeed) doDecel = true;
			else if (v44 < 0.00999999978 || (xv0 > 0.0 && v43 < 0.0) || (xv0 < 0.0 && v43 > 0.0)) stopAll = true;
		}
		if (doDecel)
		{
			const double v41 = _platformerXVelocity;
			const double v42 = -(decel * v41) * dtd;
			const double v45 = (_isOnIce || _isMoving) ? 0.150000006 : 1.0;
			const double v46 = v41 + v42 * v45;
			_platformerXVelocity = v46;
			if (std::fabs(v46) < 0.00999999978 || (xv0 > 0.0 && v46 < 0.0) || (xv0 < 0.0 && v46 > 0.0))
			{
				_platformerXVelocity = 0.0;
				stopAll = true;
			}
		}
		if (stopAll)
		{
			_maybeHasStopped = false;
			_affectedByForces = false;
			_maybeGoingCorrectSlopeDirection = false;
			_isMoving = false;
		}
	}
	// LABEL_189: a launch bleeding off
	if (_maybeHasStopped)
	{
		const double v47 = _xVelocityRelated;
		const double v48 = -(decel * v47) * dtd;
		const double v49 = _isOnIce ? 0.150000006 : (_isMoving ? 0.150000006 : 1.0);
		const float v50 = static_cast<float>(v47 + v48 * v49);
		_xVelocityRelated = v50;
		if (std::fabs(v50) < 1.0f) _maybeHasStopped = false;
	}
	if (m_bIsDashing)
		_platformerXVelocity = maxSpeed;
	else
	{
		// facing
		const bool wasLeft = _isGoingLeft;
		if (left) { if (!_isGoingLeft) doReversePlayer(true); }
		else if (right && _isGoingLeft) doReversePlayer(false);
		if (_isGoingLeft != wasLeft)
		{
			exitPlatformerAnimateJump();   // 2.2081 updateMove :426771
			if (!isInNormalMode() || _isRotating)
			{
				if (isShip || isBird) setRotation(-getRotation());
			}
			else
			{
				float v55 = getRotation();
				if (_onSlope) v55 = static_cast<float>(v55 - _slopeRotation * 57.2957802);
				const float v56 = std::fabs(v55);
				if ((v56 > 45.f && v56 < 135.f) || (v56 > 225.f && v56 < 315.f)) setRotation(getRotation() + 180.f);
			}
		}
	}
	// LABEL_213: the cube's spin while running and jumping
	{
		const bool normal = isInNormalMode();
		if (!normal || _platformerXVelocity == 0.0 || _isRotating || !anyDir || std::fabs(m_dYVel) <= 1.0)
		{
			if (!_onSlope && !_wasOnSlope && normal && !anyDir && !_isOnGround2 && !_isRotating)
			{
				const int r = static_cast<int>(getRotation());
				if (r % 90) updateRotationTo(dt, convertToClosestRotation(0.f));
			}
		}
		else
		{
			runRotateAction();
			exitPlatformerAnimateJump();   // 2.2081 updateMove :426828
		}
	}
	// :149560-149590: standing still on the ground for 5..15 s (a random wait, C rand) the robot / spider fidgets (idle02)
	if (left || right || !_isOnGround2)
		_idleTime = static_cast<float>(_totalTime);
	else if (_totalTime - _idleTime > _idleDelay)
	{
		_idleDelay = static_cast<float>(GameToolbox::crand()) / (static_cast<float>(32767) + 1.f) * 10.f + 5.f;
		_idleTime = static_cast<float>(_totalTime);
		if (GJRobotSprite* rs = activeRobotSprite()) rs->runAnimation("idle02");
	}
	// LABEL_237: the ball rolls with its x velocity
	if (isBall && !_isRotating2)
	{
		const float v68 = _isSideways ? -1.f : 1.f;
		const float v69 = _isOnIce ? platformerIceRoll(dt, left, right) : static_cast<float>(_platformerXVelocity);
		double v76 = static_cast<float>(static_cast<double>(((v69 * dt) * static_cast<float>(flipMod())) * v68) * 2.8);
		if (_onSlope) v76 = v76 / std::cos(static_cast<float>(_slopeRotation));
		setRotation(static_cast<float>(getRotation() + v76));
	}
	if (!_isOnIce) _xVelocityRelated2 = static_cast<float>(_platformerXVelocity);
}

// PlayerObject::performSlideCheck (IDA :142631), from postCollision in platformer: standing on a slope
// steeper than 40 degrees that is not a grip slope makes the player slide down it.
void PlayerObject::performSlideCheck()
{
	GameObject* slope = _currentSlope2;
	const float angle = std::fabs(_slopeAngle * 57.296f);
	if (slope && (_onSlope || _wasOnSlope) && !_maybeUpsideDownSlope && !slope->_isGripSlope && angle > 40.f)
	{
		const bool oldL = _platformerMovingLeft, oldR = _platformerMovingRight;
		const bool movL = _slopeSlidingMaybeRotated != m_bGravityFlipped;
		_platformerMovingLeft = movL;
		_platformerMovingRight = !movL;
		if (oldL != _platformerMovingLeft || oldR != _platformerMovingRight) _changedDirectionsTime = _totalTime;
		_maybeChangedDirectionAngle = angle;
		_maybeGoingCorrectSlopeDirection = true;
	}
	else
	{
		_platformerMovingLeft = false;
		_platformerMovingRight = false;
	}
}

// PlayerObject::switchedDirTo (IDA :159423). m_holdingButtons only holds ONE direction; the physics flags (+2224 right,
// +2225 left) are cleared only by the release, so both can be down and +2226 says which came last.
void PlayerObject::switchedDirTo(Button b)
{
	_heldRight = b == Button::Right;
	_heldLeft = b == Button::Left;
	if (_controlsLocked) return;
	if (b == Button::Right)
	{
		_holdingRight = true;
		_leftPressedFirst = false;
		if (_isSliding && _isSlidingRight) { _isSliding = false; _maybeSlopeForce = 0.0; }
		if (_platformerXVelocity >= 0.0) return;
	}
	else
	{
		_holdingLeft = true;
		_leftPressedFirst = true;
		if (_isSliding && !_isSlidingRight) { _isSliding = false; _maybeSlopeForce = 0.0; }
		if (_platformerXVelocity <= 0.0) return;
	}
	_isMoving = false;
}

// pushButton(2 / 3): the held map, then switchedDirTo
void PlayerObject::pushDirection(Button b)
{
	if (b == Button::Left) _heldLeft = true;
	else if (b == Button::Right) _heldRight = true;
	if (m_bIsLocked || _controlsLocked) return;
	switchedDirTo(b);
}

// releaseButton(2 / 3) (IDA :159527): letting go of the direction the player is still moving in also
// ends a push
void PlayerObject::releaseDirection(Button b)
{
	if (b == Button::Left) _heldLeft = false;
	else if (b == Button::Right) _heldRight = false;
	if (_controlsLocked) return;
	if (b == Button::Left)
	{
		_holdingLeft = false;
		if (_platformerXVelocity < 0.0) _isMoving = false;
	}
	else if (b == Button::Right)
	{
		_holdingRight = false;
		if (_platformerXVelocity > 0.0) _isMoving = false;
	}
}

// resetObject (IDA :153559-153614): the platformer fields it clears. (The held directions are NOT cleared: a key held
// through a death still drives the respawned player, as in GD.)
void PlayerObject::resetPlatformerState()
{
	_platformerXVelocity = 0.0;          // +2216
	_maybeHasStopped = false;            // +2240
	_maybeGoingCorrectSlopeDirection = false;   // +2248
	_affectedByForces = false;           // +2372
	_isOnIce = false;                    // +2264
	_scaleXRelated = 0.0;                // +2232
	_platformerMovingLeft = _platformerMovingRight = false;   // +2313 / +2314
	_maybeSlidingTime = 0;               // +2284
	_maybeSlidingStartTime = 0.0;        // +2288
	_changedDirectionsTime = 0.0;        // +2296
	_lastLandTime = 0.0;                 // +2048
	_scaleXRelatedTime = 0.0;            // +2064
	_dashStartTime = 0.0;                // +1208
	_platformerVelocityRelated = 0.f;    // +2056
	_scaleXRelated2 = _scaleXRelated3 = _scaleXRelated4 = _scaleXRelated5 = 0.0;   // +1320..+1360
	_collidedLeftMaxX = _collidedRightMinX = 0.0;   // resetCollisionValues
	_collidingWithLeft = _collidingWithRight = nullptr;
	_lastCollisionLeft = _lastCollisionRight = -1;
	_preLastGroundObject = nullptr;
	_stateBoostX = _stateBoostY = _maybeStateForce2 = _stateScale = 0;   // resetStateVariables
	_maybeTouchedBreakableBlock = false;
	if (m_bIsPlatformer) _isOnGround2 = true;   // +2044 = 1 (the classic port keeps its measured false)
}

// ---------------------------------------------------------------- platformer: side collision

// IDA :142864 / :142903. Only the platformer side collision calls these, and the squeeze test in postCollision reads what
// they keep: the RIGHTMOST wall on the left and the LEFTMOST wall on the right.
void PlayerObject::updateCollideLeft(float x, GameObject* obj)
{
	const int id = gdUid(obj);
	double bestX = x;
	if (_collidedLeftMaxX != 0.0 && _collidedLeftMaxX >= bestX) bestX = _collidedLeftMaxX;
	_collidedLeftMaxX = bestX;
	if (id != 0)
	{
		if (_lastCollisionLeft != id) { _lastCollisionLeft = id; logCollision(_collisionLogLeft, id); }
		_collidingWithLeft = obj;
		_collidingWithRight = nullptr;
	}
}

void PlayerObject::updateCollideRight(float x, GameObject* obj)
{
	const int id = gdUid(obj);
	double bestX = x;
	if (_collidedRightMinX != 0.0 && _collidedRightMinX <= bestX) bestX = _collidedRightMinX;
	_collidedRightMinX = bestX;
	if (id != 0)
	{
		if (_lastCollisionRight != id) { _lastCollisionRight = id; logCollision(_collisionLogRight, id); }
		_collidingWithRight = obj;
		_collidingWithLeft = nullptr;
	}
}

// gd-re :4665 updateLastGroundObject: the ground object, and its don't-boost flags as state counters
void PlayerObject::updateLastGroundObject(GameObject* obj)
{
	if (!obj) return;
	_lastGroundObject = obj;
	if (obj->_isDontBoostY) _stateBoostX = 2;
	if (obj->_isDontBoostX) _stateBoostY = 2;
}

// The platformer side collision, LABEL_156 of collidedWithObjectInternal (IDA :152219): the body (2.5 off
// top and bottom, `floatT`) is pushed out to the solid's side when the solid spans one of two probe heights.
void PlayerObject::platformerSideCollision(float dt, GameObject* objIn, GameObject* object, const Rect& playerRct,
										   const Rect& objRect, float floatT, double origSnapUpThres, bool objPassable)
{
	bool leftBtn = _holdingLeft, rightBtn = _holdingRight;          // v179 / v180
	if (leftBtn && rightBtn)
	{
		leftBtn = _leftPressedFirst;
		rightBtn = !_leftPressedFirst;
	}
	// the object's own sideways motion this tick (v78 moving left, v79 moving right, v81 speed)
	bool objLeft = false, objRight = false;
	float objXVel = 0.f;
	if (objIn && dt > 0.f)
	{
		const Vec2 d = objIn->gdMoveDelta();
		const float mv = _isSideways ? d.y : d.x;
		objLeft = mv < 0.f;
		objRight = mv > 0.f;
		objXVel = mv / dt;
	}
	const float y = getPositionY(), h = playerRct.size.height;
	double probeA, probeB;                                              // v82 / v83
	if (_onSlope || _wasOnSlope || _totalTime - _slopeEndTime < 0.200000003)
	{
		probeA = y + (h * 0.5f) * flipMod();
		probeB = y;
	}
	else
	{
		probeA = static_cast<float>(y + h * 0.5f) - origSnapUpThres;
		probeB = static_cast<float>(y - h * 0.5f) + origSnapUpThres;
	}
	const bool againstLeft = objIn && objIn == _collidingWithLeft;     // v87
	const bool againstRight = objIn && objIn == _collidingWithRight;   // v88
	const Rect body(playerRct.origin.x, playerRct.origin.y + floatT * 0.5f, playerRct.size.width, playerRct.size.height - floatT);
	const double maxY = objRect.getMaxY(), minY = objRect.getMinY();
	if (objPassable) return;
	if (!(gdIntersects(body, objRect) || againstLeft || againstRight)) return;
	if (!((probeA < maxY && probeA > minY) || (probeB < maxY && probeB > minY))) return;
	_scaleXRelated4 = objXVel;
	bool slide;
	if (againstLeft || (getPositionX() > objRect.origin.x + objRect.size.width * 0.5f && !againstRight))
	{
		// the solid is on the player's left
		updateCollideLeft(objRect.getMaxX(), object);
		setPositionX(objRect.getMaxX() + playerRct.size.width * 0.5f);
		if (_platformerXVelocity < 0.0 && (!leftBtn || !objLeft)) _platformerXVelocity = 0.0;
		slide = _platformerMovingLeft;
	}
	else
	{
		updateCollideRight(objRect.getMinX(), object);
		setPositionX(objRect.getMinX() - playerRct.size.width * 0.5f);
		if (_platformerXVelocity > 0.0 && (!rightBtn || !objRight)) _platformerXVelocity = 0.0;
		slide = _platformerMovingRight;
	}
	if (m_bIsDashing && (!_dashRing || !_dashRing->coldc()._dashAllowCollide))
	{
		stopDashing();
		_jumpBuffered = false;
	}
	if (slide) _maybeSlidingTime = 0;
}

// postCollision's platformer squeeze escape (IDA :158593 vertical, :158745 horizontal). For the horizontal
// case the dump compares the first object's x but every later one's Y against the player's x - kept.
bool PlayerObject::platformerSqueezeEscape(bool alongX)
{
	auto* pl = dynamic_cast<PlayLayer*>(getPlayLayer());
	if (!pl) return false;
	Rect base = gdRect();
	if (alongX) { base.origin.x += 1.f; base.origin.y -= 1.f; base.size.width -= 2.f; base.size.height += 2.f; }
	else        { base.origin.x -= 1.f; base.origin.y += 1.f; base.size.width += 2.f; base.size.height -= 2.f; }
	const float ref = alongX ? getPositionY() : getPositionX();
	std::vector<GameObject*> objs;
	for (int k = 1; k <= 8; ++k)
	{
		float off = std::ceil(static_cast<float>(k) * 0.5f) * 3.f;
		if ((k & 1) == 0) off = -off;
		Rect r = base;
		if (alongX) r.origin.x += off;
		else r.origin.y += off;
		pl->staticSolidsInRect(r, objs);
		bool below = false, above = false, blocked = false;
		for (GameObject* o : objs)
		{
			const Vec2 p = o->getRealPosition();
			const float first = alongX ? p.y : p.x;
			if (first < ref)
			{
				if (above) { blocked = true; break; }
				below = true;
			}
			else
			{
				if (p.y <= ref || below) { blocked = true; break; }
				above = true;
			}
		}
		if (blocked || (above && below)) continue;
		if (alongX) setPositionX(getPositionX() + off);
		else setPositionY(getPositionY() + off);
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- platformer: the cube's jump squash
// PlayerObject::animatePlatformerJump (2.209 0x4e7860): x / y swapped while the cube is turned on its side.
void PlayerObject::animatePlatformerJump(float a)
{
	if (_holdingLeft || _holdingRight || _platformerMovingLeft || _platformerMovingRight || !isInNormalMode()) return;
	const float big = a * 1.35f;
	const int r = (int)std::fabs(getRotation());
	float x1, y1, x2, y2;
	if ((unsigned)(r - 46) <= 88u || (unsigned)(r - 226) <= 88u)
	{
		x1 = big; y1 = 0.8f;
		x2 = 0.9f; y2 = 1.1f;
	}
	else
	{
		x1 = 0.8f; y1 = big;
		x2 = 1.1f; y2 = 0.9f;
	}
	const float gm = _gravityMod;
	auto seq = Sequence::create(EaseInOut::create(ScaleTo::create(0.1f / gm, x1, y1), 2.f),
								EaseInOut::create(ScaleTo::create(0.25f / gm, x2, y2), 2.f),
								EaseInOut::create(ScaleTo::create(0.15f / gm, 1.f, 1.f), 2.f), nullptr);
	seq->setTag(kPlatformerJumpTag);
	m_pMainSprite->runAction(seq);   // (GD runs a copy on the icon's glow too; OpenDash's glow copies the icon's transform)
}

// PlayerObject::exitPlatformerAnimateJump (IDA :142268): a running squash eases back to 1 in 0.1 s (tag 14) - on landing,
// on a turn and once the run spin starts
void PlayerObject::exitPlatformerAnimateJump()
{
	if (!m_pMainSprite->getActionByTag(kPlatformerJumpTag)) return;
	m_pMainSprite->stopActionByTag(kPlatformerJumpTag);
	m_pMainSprite->stopActionByTag(kPlatformerJumpExitTag);
	auto a = EaseInOut::create(ScaleTo::create(0.1f, 1.f, 1.f), 2.f);
	a->setTag(kPlatformerJumpExitTag);
	m_pMainSprite->runAction(a);
}

// PlayerObject::stopPlatformerJumpAnimation (IDA :142312): cut at once, scale 1 (resetPlayerIcon, startDashing, the
// ship / ufo toggles)
void PlayerObject::stopPlatformerJumpAnimation()
{
	if (!m_bIsPlatformer) return;
	m_pMainSprite->stopActionByTag(kPlatformerJumpTag);
	m_pMainSprite->stopActionByTag(kPlatformerJumpExitTag);
	m_pMainSprite->setScale(1.f);
}

void PlayerObject::setShipVehicleFrames(bool jetpack)
{
	auto cache = SpriteFrameCache::getInstance();
	auto gm = GameManager::getInstance();
	const IconType t = jetpack ? kIconTypeJetpack : kIconTypeShip;
	const int id = std::clamp(gm->getSelectedIcon(t), 1, GameManager::countForType(t));
	gm->loadIcon(id, t);
	const char* prefix = jetpack ? "jetpack" : "ship";
	std::string base = fmt::format("{}_{:02d}", prefix, id);
	SpriteFrame* main = cache->findFrame(base + "_001.png");
	if (!main)
	{
		base = fmt::format("{}_01", prefix);
		main = cache->findFrame(base + "_001.png");
	}
	if (!main || !m_pShipSprite) return;
	m_pShipSprite->setSpriteFrame(main);
	_shipGlowFrame = base + "_glow_001.png";
	const Vec2 centre = main->getOriginalSize() / 2.f;
	if (auto f = cache->findFrame(base + "_2_001.png")) m_pShipSecondarySprite->setSpriteFrame(f);
	m_pShipSecondarySprite->setPosition(centre);   // (:146999: the secondary at the main frame's centre)
	if (auto e = dynamic_cast<Sprite*>(m_pShipSprite->getChildByTag(kIconExtraTag)))   // updateShipSpriteExtra
	{
		SpriteFrame* f = cache->findFrame(base + "_extra_001.png");
		if (f) e->setSpriteFrame(f);
		e->setPosition(centre);
		e->setVisible(f != nullptr);
	}
}

void PlayerObject::applyVehicleIconPose()
{
	if (_currentGamemode == PlayerGamemodeShip && m_bIsPlatformer)
	{
		m_pMainSprite->setScale(0.6f);
		m_pMainSprite->setPosition(Vec2(6.f, 4.f));
	}
	else
	{
		m_pMainSprite->setScale(0.55f);
		m_pMainSprite->setPosition(Vec2(0.f, 5.f));
	}
}

// PlayerObject::tryPlaceCheckpoint (2.2081 0x3a32d0): an automatic practice checkpoint (gv 0027), player 1 only, spaced
// 500 (100 with Quick-Checkpoints) by m_currentProgress from the last one.
void PlayerObject::tryPlaceCheckpoint()
{
	auto* pl = dynamic_cast<PlayLayer*>(getPlayLayer());
	if (!pl || !pl->_isPracticeMode) return;
	if (!GameManager::getInstance()->getGameVariable("0027")) return;
	if (this != pl->_player1) return;
	const int limit = _quickCheckpointMode ? 100 : 500;
	LevelCheckpoint* last = pl->lastCheckpoint();
	auto since = [&](LevelCheckpoint* c) { return pl->_currentProgress - pl->checkpointCommandIndex(c); };
	const bool flying = _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
						_currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	if (!flying)
	{
		if (!_shouldTryPlacingCheckpoint && !_canPlaceCheckpoint) return;
		_shouldTryPlacingCheckpoint = false;
		if (last && since(last) <= limit) return;
	}
	else if (!m_bIsPlatformer)
	{
		if (!pl->_pendingCheckpoint && (!last || since(last) > limit)) pl->_pendingCheckpoint = pl->createCheckpoint();
		if (!pl->_pendingCheckpoint || since(pl->_pendingCheckpoint) <= limit) return;
		pl->storeCheckpoint(pl->_pendingCheckpoint);
		pl->_pendingCheckpoint = nullptr;
		return;
	}
	else if (last && since(last) < 501)
		return;
	_checkpointTimeout = true;
	{
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		_lastCheckpointTime = (double)((ms / 1000) & 0xfffff) + (double)(ms % 1000) / 1000.0;
	}
	pl->markCheckpoint();
}
