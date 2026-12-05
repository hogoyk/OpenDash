#pragma once
#include "GameObject.h"
#include "Types.h"
#include "axmol/math/Vec2.h"
#include <vector>
#include <unordered_set>

class GameObject;
class MotionTrail;
class HardStreak;
class GJRobotSprite;

namespace ax 
{ 
	class Layer; 
	class Sprite;
	class ParticleSystemQuad;
	class DrawNode;
}


enum PlayerGamemode
{
	PlayerGamemodeCube = 0,
	PlayerGamemodeShip = 1,
	PlayerGamemodeBall = 2,
	PlayerGamemodeUFO = 3,
	PlayerGamemodeWave = 4,
	PlayerGamemodeRobot = 5,
	PlayerGamemodeSpider = 6,
	PlayerGamemodeSwing = 7,   // 2.2 swing (toggleSwingMode, portal type 41)
};

class PlayerObject : public GameObject
{
	friend class VisualCapture;
	friend class K1Export;   // tools/k1 printer-game export (K1Export.cpp)
	friend struct CheckpointAccess;   // practice checkpoints (LevelCheckpoint.inl)
	friend class MenuGameLayer;      // the menu bot sets +2024 itself
  private:
	void updateWaveTrail();            // per-frame trail upkeep (head point, pulse, culling)
	void activateWaveStreak();         // GD activateStreak: arm + reseed the trail
	void deactivateWaveStreak();       // GD deactivateStreak: 0.2s fade-out then stop
	void runBallRotation2();                    // IDA :143785 - the spin a ball keeps after a flip / ring
	void runNormalRotation(bool notNormalMode, float speed);   // IDA :144512
	void applyModeSwitchRotation(PlayerGamemode prev, PlayerGamemode next);
	bool _modeSwitchStartsSpin = false;
	ax::Vec2 _shipRotRef{0.f, 0.f};   // +2024: the position at the end of the last tick
	float convertToClosestRotation(float angle);               // IDA :144459
	// GD rotation state: the spin is a RATE integrated per physics tick, not an action
	float _rotSpeed = 0.f;          // m_rotationSpeed (deg/s)
	float _rotateSpeed = 1.f;       // m_rotateSpeed (ball slope multiplier)
	bool _isRotating = false, _isRotating2 = false, _isBallRotating = false;   // +1480 / +1481 / +1376

	ax::Layer* gameLayer;
	bool inPlayLayer;

	ax::Sprite* m_pMainSprite;
	ax::Sprite* m_pSecondarySprite;
	ax::Sprite* m_pShipSprite;
	ax::Sprite* m_pShipSecondarySprite;
	ax::Sprite* _ballSprite;
	ax::Sprite* _ballSecondarySprite;
	ax::Sprite* _swingSprite = nullptr;            // updatePlayerSwingFrame: swing_NN_001 (+ _2_ / _extra_)
	ax::Sprite* _swingSecondarySprite = nullptr;
	ax::Sprite* _ufoSprite;
	ax::Sprite* _ufoSecondarySprite;
	ax::Sprite* _ufoTertiarySprite;
	ax::Sprite* _waveSprite = nullptr;
	ax::Sprite* _waveSecondarySprite = nullptr;
	// GD's wave trail (HardStreak): committed corner points + live head, restroked every frame.
	// _streakActive mirrors GD's m_fadeOutStreak flag (set by activate, cleared by deactivate).
	HardStreak* _waveTrail = nullptr;
	bool _switchWaveTrailColor = false;   // gv 0096 (+0x82a)
	bool _switchSpiderTeleportColor = false;   // gv 0061 (2.2081 +0xab9): spider teleport effect in fireColor1
	bool _switchDashFireColor = false;         // gv 0062 (2.2081 +0xaba): dash fire + dash particles in fireColor1
	bool _playerHidden = false;                // GD +0x72b (toggleVisibility(false)): gates activateStreak
	bool _streakActive = false;

	ax::ParticleSystemQuad* dragEffect1 = nullptr;
	ax::ParticleSystemQuad* dragEffect2 = nullptr;
	ax::ParticleSystemQuad* dragEffect3 = nullptr;
	ax::ParticleSystemQuad* shipDragEffect;
	ax::ParticleSystemQuad* landEffect1;
	ax::ParticleSystemQuad* landEffect2;
	ax::ParticleSystemQuad* dashParticle;   // dash orb trail particles (emitted while dashing)

	
	double m_dYVel = 0;
	// Per-speed cube/robot gravity + jump start (GD updateTimeMod; set by PlayLayer::changePlayerSpeed).
	// Ship/UFO/wave/ball/spider ignore m_dGravity and use the fixed 0.9582.
	double m_dGravity = 0.9581990242004395;
	double m_dJumpHeight = 11.180031776428223;

	bool m_bOnGround;

	bool m_bIsDead;
	bool m_bIsLocked;

	bool m_bGravityFlipped;

	bool m_isRising;

	// Dash orb state: a RAIL, not a velocity boost - vertical velocity forced to 0, velY = _dashSlope * velX each frame
	// (decomp PlayerObject_update.cpp:47-55).
	bool m_bIsDashing = false;
	float _dashSlope = 0.f;            // velY/velX rail gradient (decomp offset 0x46c)
	float _dashNodeRotation = 0.f;     // the player's rotation through a dash (-angle, +180 upside down)
	GameObject* _dashRing = nullptr;   // the active dash orb (cleared on stopDashing)
	bool _dashGravity = false;         // true once a magenta gravity-dash orb started this dash
	ax::Sprite* m_dashFireSprite = nullptr;  // the dash flame (playerDash2_%03d frames) behind the player
	int m_dashFireFrame = 0;                 // current flame frame (1..12)
	float _dashAngle = 0.f;                  // GD +1200 m_dashAngle (the clamped dash angle, degrees)
	float _streakStrokeWidth = 10.f;         // GD m_streakStrokeWidth (+1812)
	int _streakID = 1;                       // icon-kit streak 1..7 (setupStreak)
	bool _streakNeverTint = false;           // +1816: streaks 2/7 stay white
	bool _streakAlwaysOn = false;            // +1817: streaks 5/6 show in every mode
	bool _shouldTryPlacingCheckpoint = false; // GD byte 1603: jumped/propelled/flipped since landing
  public:
	// practice checkpoints (PlayerObject::tryPlaceCheckpoint 2.2081 0x3a32d0): +0x979 m_canPlaceCheckpoint, +0x898 m_onFlyCheckpointTries
	// (every 20 ticks), +0x5fd m_quickCheckpointMode (gv 0068), +0x7e9 / +0x7f0 m_checkpointTimeout / m_lastCheckpointTime
	bool _canPlaceCheckpoint = false;
	int _onFlyCheckpointTries = 0;
	bool _quickCheckpointMode = false;
	bool _checkpointTimeout = false;
	double _lastCheckpointTime = 0.0;
	bool _practiceDeathEffect = false;   // +0x82b: gv 0100 (createPlayer) - practice deaths keep the chosen effect
	void tryPlaceCheckpoint();
  private:
	bool _justPlacedStreak = false;          // GD byte 1232 (m_justPlacedStreak)
	void updateStreakColor();
	void playDefaultDeathEffect();
	// player particles (GD +438..+449) — see updateParticleActivation
	ax::ParticleSystemQuad* _ufoBurst = nullptr;   // +442 m_ufoClickParticles (burstEffect.plist)
	float _landAngle = 0.f, _landGravityY = 0.f;    // +450/+451 landing particle angle / gravity.y
	bool _landAlt = false;                          // +1788: which land emitter is next
	struct ParticleDefaults { ax::ParticleSystemQuad* ps; float startSize, startSizeVar, endSize; ax::Vec2 posVar; float speed, speedVar; };
	std::vector<ParticleDefaults> _particleDefaults;
	static constexpr int kGroundParticleOffTag = 103;   // GD tag 3 (ours is taken by the ball spin)
	static constexpr int kUfoBurstTag = 107;            // GD tag 7
	void updateParticleActivation();
	void deactivateParticle();
	void resetVehicleParticles();
	void loadScaledParticleDefaults(float scale);
	void playBurstEffect();
	float _dashElapsed = 0.f;                // real seconds on the current dash orb (for its Max Duration)

	bool _particles1Activated;
	bool _particles2Activated;
	bool _particles3Activated;

	float m_snapDifference;

	ax::Vec2 m_obLastGroundPos;
	ax::Vec2 m_prevPos;

	GameObject* m_snappedObject;

  public:

	void runRotateAction();

  double m_dXVel = 5.770002;

	GameObject* _touchedPadObject;

	bool _mini = false;
	// ---- GD 2.2 slope + solid collision state (reference names in
	// comments where ours differ). Classic only: no platformer, no sideways (rotated gameplay). ----
	bool _onSlope = false;                   // m_isOnSlope
	bool _wasOnSlope = false;                // m_wasOnSlope
	GameObject* _currentSlope = nullptr;     // m_currentSlope
	GameObject* _currentSlope2 = nullptr;    // the slope landed on (carry / exit bookkeeping)
	GameObject* _currentPotentialSlope = nullptr;
	std::vector<std::pair<int, GameObject*>> _potentialSlopeMap;   // insertion ordered, uid -> object
	bool _slopeMapArmed = false;
	int _collidingWithSlopeId = -1;          // uid (GameObject::_uniqueID + 1; 0 = none, as GD)
	float _slopeVelocity = 0.f;
	double _slopeRotation = 0.0;             // radians
	float _slopeAngleRadians = 0.f, _slopeAngle = 0.f;
	bool _slopeClampedMin = false, _slopeClampedMax = false;
	double _slopeSnapY = 0.0;
	// m_blackOrbRelated (+0x948): sideways twin of _slopeSnapY, the snap y less the slope's turn (m_rotateObjectsRelated y)
	// (collidedWithSlopeInternal 2.2081 :412617-412647 / :412694)
	double _blackOrbRelated = 0.0;
	bool _isCurrentSlopeTop = false;
	bool _slopeFlipGravityRelated = false;
	float _slopeRadiusExtra = 0.f;
	double _currentSlopeYVelocity = 0.0;
	bool _maybeUpsideDownSlope = false;
	double _slopeStartTime = 0.0, _slopeEndTime = 0.0;
	double _yVelBeforeSlope = 0.0;           // m_yVelocityBeforeSlope
	double _gameModeChangedTime = 0.0;
	// collision values / logs
	double _collidedTopMinY = 0.0, _collidedBottomMaxY = 0.0;
	double _groundYVelocity = 0.0, _prevGroundYVelocity = 0.0;
	GameObject* _lastGroundObject = nullptr;
	GameObject* _collidedObject = nullptr;
	bool _collidingBetweenSteps = false;
	// m_collisionLogTop / Bottom / Left / Right (+0x5b0 / +0x5b8 / +0x5c0 / +0x5c8, keyed by uid; updateCollide 2.2081 0x393ff0,
	// Left / Right 0x394200 / 0x3942a0); postCollision kills the player when one object is in both logs of an axis
	std::vector<int> _collisionLogTop, _collisionLogBottom, _collisionLogLeft, _collisionLogRight;
	static void logCollision(std::vector<int>& log, int uid);   // CCDictionary::setObject(dummy, uid): a set
	bool sameObjectInLogs(const std::vector<int>& a, const std::vector<int>& b) const;
	bool _ignoreDamage = false;             // m_ignoreDamage (noclip)
	bool _enable22Changes = false;   // !(+2497): GJBaseGameLayer +1547, set by resetLevelVariables
	bool _fixGravityBug = false;     // +1169 (kA32): playerIsFallingBugged uses the plain 2g test
	bool _fixRobotJump = false;      // kA34: a pad does not set touchedPad (bumpPlayer)
	bool _reverseSync = false;       // +1170 (kA42)
	bool _disablePlayerSqueeze = true;      // m_disablePlayerSqueeze (level setting kA31 off)
	// m_isOutOfBounds (+0xc38): out of bounds at the last checkCollisions - a second one in a row kills (2.2081
	// :131793 / :132008). Only the constructor clears it (:410286): it outlives a reset, as GD's does
	bool _isOutOfBounds = false;
	// 2.1 state blocks (type 40 "special", GD touchedObject): set to 2 on touch, ticked
	// down once per tick (updateStateVariables), read by the collision code while > 0.
	int _stateNoAutoJump = 0, _stateDartSlide = 0, _stateHitHead = 0, _stateFlipGravity = 0;
	// m_stateOnGround (2.2081 +0xadc): 2 on landing (hitGround 0x39bf30); m_isOnGround3 (+0x7e8): cleared by a ball flip
	// (updateJump 0x38be96) and a spider's (spiderTestJumpInternal 0x395057). Nothing in the physics reads either.
	int _stateOnGround = 0;
	bool _isOnGround3 = false;
	void touchedObject(GameObject* obj);
	// ForceBlockGameObject 2069 / 3645 (touchedObject): m_stateForce (+ the summed
	// push of this tick's blocks, at most one per force id 530), spent in update after updateJump
	int _stateForce = 0;
	ax::Vec2 _stateForceVector;
	std::vector<int> _forceIdsSeen;
	ax::Vec2 calculateForceToTarget(GameObject* o);
	void updateStateVariables()
	{
		--_stateNoAutoJump; --_stateDartSlide; --_stateFlipGravity; --_stateHitHead; --_stateOnGround;
		--_stateBoostX; --_stateBoostY; --_maybeStateForce2; --_stateScale;
		--_stateForce; _stateForceVector = ax::Vec2(0.f, 0.f); _forceIdsSeen.clear();
	}
	void hardFlipGravity();

	void preCollision();
	// PlayerObject::postCollision (2.2081 0x38d580): betweenSteps = the layer's m_isHalfTick (a Click Between Steps half)
	void postCollision(float dt, bool betweenSteps);
	bool _enableImpulseFix = false;   // m_enableImpulseFix (+0xc46): the level's kA48 (resetLevelVariables 0x23b444)
	// GD's CACHED player rect: m_width/m_height are frozen into it by setPosition. getObjectRect()
	// pays an owed rebuild, the walk's edge copy (gdPeekRect) does not.
	float _rectW = 30.f, _rectH = 30.f, _rectScale = 1.f;
	bool _rectScaleDirty = false, _rectDirty = false, _rectPayAtList = false;
	float gdWidth() const { return _currentGamemode == PlayerGamemodeWave ? 10.f : _currentGamemode == PlayerGamemodeSpider ? 27.f : 30.f; }
	void noteRectPos() { _rectScaleDirty = false; _rectScale = _vehicleSize; noteRectSize(); }
	// m_width / m_height into the cached rect: gdWidth(), or getObjectRect(1, 1)'s size while it is hooked
	void noteRectSize()
	{
		_rectW = _rectH = gdWidth();
		if (s_objectRectHooked) [[unlikely]]
		{
			const ax::Rect r = getObjectRect(1.f, 1.f);
			_rectW = r.size.width;
			_rectH = r.size.height;
		}
	}
	OBB2D* getOrientedBox();   // PlayerObject::getOrientedBox (0x3a0650): updateOrientedBox, then the box
	void refreshCachedRect() { _rectDirty = true; }
	void dirtyRectScale();
	ax::Rect gdRect();                             // getObjectRect(): body box in GD coordinates
	ax::Rect gdPeekRect() const;
	ax::Rect gdRect(float wScale, float hScale) const;
	using GameObject::setPosition;
	void setPosition(float x, float y) override;
	bool collidedWithObjectInternal(float dt, GameObject* obj, ax::Rect rect, bool skipCheck);
	bool preSlopeCollision(float dt, GameObject* slope);
	void collidedWithSlopeInternal(float dt, GameObject* slope, bool forced);
	void storeCollision(int dir, int uid);
	void updateCollide(int dir, GameObject* obj);
	void updateCollideTop(float y, GameObject* obj);
	void updateCollideBottom(float y, GameObject* obj);
	void boostPlayer(float yVelocity);
	bool isBoostValid(float yVelocity) const;
	float getModifiedSlopeYVel() const;
	void updateSlopeRotation(float dt);
	bool testForMoving(float dt, GameObject* obj);
	bool isSafeFlip(double t) const { return _lastFlipTime != 0.0 && _totalTime - _lastFlipTime < t; }
	bool isSafeMode(double t) const { return _gameModeChangedTime != 0.0 && _totalTime - _gameModeChangedTime < t; }
	void resetSlopeState();
	bool m_bIsHolding;
	bool _hasJustHeld;

	// GD m_padRingRelated: current airtime came from an orb/pad (cleared on a fresh press); gates checkSnapJumpToObject
	// on landing.
	bool _padRingRelated = false;

	MotionTrail* motionStreak = nullptr;
	// GD 2.2 m_shipStreak (+0x7a8): the icon-kit "ship fire" (shipfire02..06), drawn behind the ship while in ship
	// mode. Type 1 (the default, "none") = no streak (setupStreak 0x3887c0).
	MotionTrail* _shipStreak = nullptr;
	int _shipStreakType = 1;                 // GD +0x92c (m_shipStreakType)
	void updateShipStreakParams();           // GD 2.209 0x4e0e90: fade + stroke from type x speed x size
	static std::string shipFireTexture(int type, double time);   // GD 2.209 0x4e0c80

	// Ghost trail (GD's GhostTrailEffect): fading additive copies of the icon, held in a container in _objectLayer.
	// Off by default; toggled by the Ghost-trail triggers (id 32 = enable, 33 = disable).
	bool      _ghostEnabled = false;
	float     _ghostTimer   = 0.f;
	ax::Node* _ghostTrail   = nullptr;

	PlayerGamemode _currentGamemode;

	GameObject* _touchedRingObject;
	
	bool _hasRingJumped;
	// Orb input buffer (frames). A press arms it so a click made slightly BEFORE reaching
	// an orb still fires it (GD-style forgiveness). Consumed on any jump/ring activation.
	int _jumpBuffer = 0;
	void tickJumpBuffer() { if (_jumpBuffer > 0) --_jumpBuffer; }

	// Robot / spider. GD m_jumpBuffered: set by a press, cleared by release /
	// a robot jump / a spider teleport; unlike m_bIsHolding it does not stay set for a held button once consumed.
	bool _jumpBuffered = false;
	// GD m_stateRingJump: the robot only jumps on a FRESH press (cleared by its jump, :1344).
	bool _stateRingJump = false;
	// GD m_touchedPad (+1932): kills the robot hold-boost (release, pads; reset by a robot jump).
	bool _robotBoostKilled = false;
	// GD m_accelerationOrSpeed: robot boost timer, += dt*0.1 per held step, boost while < 1.5.
	// Entering robot (or walking off a ledge) leaves it at 1.5 = no boost until a real jump.
	double _robotBoostTime = 1.5;
	// updateDashArt (IDA :148697) starts the icon's 288 deg / 0.3 s spin; a mode change (:145572) or rotate
	// gameplay (:152549) mid-dash redraws the art and restarts it. stopDashing hands the spun angle to the player.
	double _dashArtTime = 0.0;
	double _totalTime = 0.0;             // seconds alive (GD m_totalTime) — for the spider-flip grace
	double _lastSpiderFlipTime = 0.0;    // GD m_lastSpiderFlipTime
	bool isSafeSpiderFlip(double t) const
	{
		return _lastSpiderFlipTime != 0.0 && _totalTime - _lastSpiderFlipTime < t;
	}
	// Half the collision box edge in the current mode (spider 27, else 30; x0.6 mini). The wave's
	// 10x10 body is handled separately where its bounds are set.
	float collisionHalfSize() const
	{
		return (_currentGamemode == PlayerGamemodeSpider ? 13.5f : 15.f) * (_mini ? 0.6f : 1.f);
	}
	ax::Vec2 prevPos() const { return m_prevPos; }   // GameObject::getLastPosition (the position before this tick)
	bool isCubeLikeMode() const   // GD isInBasicMode for camera/floor purposes: cube + robot
	{
		return _currentGamemode == PlayerGamemodeCube || _currentGamemode == PlayerGamemodeRobot;
	}
	void spiderTestJump(bool dynamic);        // PlayerObject::spiderTestJump: the teleport + event 18 + the cube's snap
	void spiderTestJumpInternal(bool dynamic);   // GD spiderTestJumpInternal: flip + teleport to a surface
	void updateGroundRotation(float dt);      // GD PlayerObject::updateRotation(float) per physics tick
	void updateRotationTo(float dt, float angleDeg);   // GD PlayerObject::updateRotation(float, float)

	// Robot / spider art (GD createRobot/createSpider + the animation calls in updateJump/hitGround/
	// propellPlayer/ringJump; IDA line refs at each call site).
	GJRobotSprite* _robotSprite = nullptr;
	GJRobotSprite* _spiderSprite = nullptr;
	ax::ParticleSystemQuad* _robotBurst = nullptr;
	// swing fire (PlayerObject::init :162293-162333, :162467-162491): three PlayerFireBoostSprites - [0] +1528 the
	// middle one, [1] +1532 / [2] +1536 the two side flames - and two swingBurstEffect particles (+1780 / +1784)
	ax::Sprite* _swingFire[3] = {nullptr, nullptr, nullptr};
	float _swingFireScale[3] = {0.96f, 0.72f, 0.72f};   // PlayerFireBoostSprite +508
	ax::ParticleSystemQuad* _swingBurst[2] = {nullptr, nullptr};
	void swingFireLoop(int i);
	void swingFireIn(int i);
	void swingFireOut(int i);
	void updateSwingFire();
	void disableSwingFire();
	void updateSwingFireParticles();   // GD +443 burstEffect2 (robot boost)
	std::string _cubeFrameName;               // the icon frame to restore when leaving robot/spider
	ax::Sprite* _robotFire = nullptr;         // GD +616 PlayerFireBoostSprite (fireBoost_001, anchor 0.5,1)
	float _robotFireScale = 1.f;              // 2 when the frame came from the -hd sheet under uhd
	std::string _currentRobotAnimation = "run";   // m_currentRobotAnimation (run/run2/run3 by speed)
	bool _robotFallAnimArmed = false;         // ledge walk-off: tween fall_loop once per airtime
	// flashPlayer state (GD +1640 start / +1648 duration / +1652 hold / flash colours).
	float _flashTime = -1.f, _flashDur = 0.f, _flashHold = 0.f;
	ax::Color32 _flashColor{255, 255, 255, 255};
	// The player's OWN colours (GD m_playerColor1/2) vs what the sprites currently show (flash lerp).
	ax::Color32 _baseMain{125, 255, 0, 255}, _baseSec{0, 255, 255, 255};
	ax::Color32 _dispMain{125, 255, 0, 255}, _dispSec{0, 255, 255, 255};
	void applyMainColor(ax::Color32 col);
	void applySecondaryColor(ax::Color32 col);
	void updateFlash(float seconds);
	void cancelFlash();
	void updatePlayerParticleColors();
public:
	void flashPlayer(float duration, float hold, ax::Color32 color);
	void placeStreakPoint();           // commit a trail corner (input/gravity/scale changes)
	static ax::Color32 strongColor(ax::Color32 c);
	ax::Color32 fireColor1();   // GD +2122
	ax::Color32 fireColor2();   // GD +2125
	ax::Color32 dashFireColor() { return _switchDashFireColor ? fireColor1() : fireColor2(); }   // startDashing +0xaba
	bool trailDisabled();       // GD 2.209 0x4fad40: gv 0197 (Disable Wave Trail) as a dart, else 0196 (Disable Player Trail)
	void applyTrailDisable();   // GD 2.209 0x4fadf0 (PlayLayer::resume): stop the streaks if the option was turned on
	GJRobotSprite* activeRobotSprite();
	void playDynamicSpiderRun();              // IDA :148856
	void updateRobotAnimationSpeed();         // IDA :150248
	void robotAnimationFinished(GJRobotSprite* s, const std::string& name);   // IDA :141079
	void updateRobotFire();                   // PlayerObject::update ~:161170 + setPosition ~:144033
	void playSpiderDashEffect(ax::Vec2 from, ax::Vec2 to);   // IDA :145700
	void playSpiderDashArt(ax::Vec2 from, ax::Vec2 to);      // its effect part (m_playEffects, not hidden)
	void updateRobotSpiderColors();

	// --- icon art (GD PlayerObject::init :161909-162565, updatePlayer*Frame :146398-147007). OpenDash keeps one
	// sprite per mode instead of GD's frame swaps; the glow sprites copy the transform of whichever one is showing.
	ax::Sprite* _iconGlow = nullptr;      // GD m_iconGlow (container z -1, z 2): above the dash flame
	ax::Sprite* _vehicleGlow = nullptr;   // GD m_vehicleGlow (container z -1, z -3): below the dash flame
	std::string _swingGlowFrame;
	std::string _cubeGlowFrame, _ballGlowFrame, _waveGlowFrame, _shipGlowFrame, _ufoGlowFrame;
	int _cubeFrameID = 1, _ballFrameID = 1;   // the GameManager selection (restored after mini default icon)
	int _shownCubeFrame = -1, _shownBallFrame = -1;
	bool _defaultMiniIcon = false;        // gv 0060 "Default Mini Icon" (+2168, read in init)
	bool _hasGlow = false;                // +1482: GameManager m_playerGlow (setupStreak :160732)
	bool _hasCustomGlowColor = false;     // +1904 / +1905 enableCustomGlowColor
	ax::Color32 _customGlowColor{255, 255, 255, 255};
	void setCubeFrame(int id);            // updatePlayerFrame :146398 (icon, secondary, glow, extra)
	// updatePlayerShipFrame (:146816) / updatePlayerJetpackFrame (:146912): the vehicle sprite takes the selected ship,
	// or in platformer the selected jetpack (clamped to the sheets there are)
	void setShipVehicleFrames(bool jetpack);
	// the icon's pose inside a ship / UFO (toggleFlyMode :152831-152851, toggleBirdMode): 0.55 at (0, 5); the jetpack
	// carries it 0.6 at (6, 4)
	void applyVehicleIconPose();
	void setBallFrame(int id);            // updatePlayerRollFrame :146495
	void updateMiniIconFrames();          // togglePlayerScale: gv 0060 -> frame 0 while mini
	void updatePlayerGlow();              // per frame: glow visibility + transform
	void updateGlowColor();               // glow colour = custom, else fireColor2 (+2125)
	void enableCustomGlowColor(ax::Color32 c) { _hasCustomGlowColor = true; _customGlowColor = c; updateGlowColor(); }
	void setHasGlow(bool glow) { _hasGlow = glow; }
	// GJBaseGameLayer::createPlayer (:417850): the GameManager icons + colours (player 2 swapped),
	// custom glow colour when GameManager m_playerGlowColor >= 0
	void applyGameManagerIcons(bool player2);
	// syncs the glow to the icon / vehicle right before drawing (after update, actions and the
	// end-portal tweens), so it never lags the sprite spin
	using GameObject::visit;
	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;

	void reset();

	bool m_bIsPlatformer;   // m_isPlatformer (+2336): togglePlatformerMode at createPlayer, from the level's kA22
	float _vehicleSize = 1.f;

	// ---- platformer (names after the bindings, offsets the 2.206
	// Android dump's). Every field stays 0 in a classic level. updateMove (IDA :148936) reads most of them. ----
	using Button = ::PlayerButton;   // GD's PlayerButton (GameToolbox/enums.h)
	double _platformerXVelocity = 0.0;          // +2216 m_platformerXVelocity
	bool _holdingLeft = false, _holdingRight = false, _leftPressedFirst = false;   // +2225 / +2224 / +2226 (physics)
	bool _heldLeft = false, _heldRight = false;   // m_holdingButtons[2] / [3]: what enablePlayerControls re-presses
	float _platformerVelocityRelated = 0.f;      // +2056: deceleration ramp while no direction is held
	float _xVelocityRelated2 = 0.f;              // +2000: last x velocity off ice (the ball's roll on ice)
	double _scaleXRelated = 0.0;                 // +2232: x the ground object carried the player last
	bool _maybeHasStopped = false;               // +2240: a sideways launch is still bleeding off
	float _xVelocityRelated = 0.f;               // +2244: the launch speed that bleeds off
	bool _maybeGoingCorrectSlopeDirection = false;   // +2248: set by performSlideCheck
	double _maybeSlopeForce = 0.0;               // +2256: extra top speed built up sliding down a slope
	double _physDeltaRelated = 0.0;              // +2272: seconds the ground has been carrying the player sideways
	int _maybeSlidingTime = 0;                   // +2284: jumps since the last slide (the wall-jump decay)
	double _maybeSlidingStartTime = 0.0;         // +2288
	double _changedDirectionsTime = 0.0;         // +2296
	bool _isMoving = false;                      // +2312: carried by a push (dash end, launch) - slow friction
	bool _platformerMovingLeft = false;          // +2313: sliding down a steep (> 40 degree) slope to the left
	bool _platformerMovingRight = false;         // +2314
	bool _isSlidingRight = false;                // +2315
	double _maybeChangedDirectionAngle = 0.0;    // +2320: the slope angle performSlideCheck saw (degrees)
	double _scaleXRelated2 = 0.0;                // +1320: the ground object's x movement this tick
	double _scaleXRelated3 = 0.0;                // +1344: the same, kept for 2 ticks (the launch reads it)
	double _scaleXRelated4 = 0.0;                // +1352: the x speed of the solid pushing the player sideways
	double _scaleXRelated5 = 0.0;                // +1360: the same, last tick
	double _scaleXRelatedTime = 0.0;             // +2064: when the ground last carried the player sideways
	int _reverseRelated = 0;                     // +1976: 2 when the facing changes, -1 per postCollision
	bool _isSliding = false;                     // +2249 m_isSliding
	bool _isOnIce = false;                       // +2264 m_isOnIce
	bool _affectedByForces = false;              // +2372
	bool _decreaseBoostSlide = false;            // +2072 = level kA45 ^ 1 (resetLevelVariables :425077)
	bool _isOnGround4 = false;                   // m_isOnGround4: last tick's m_isOnGround2 (preCollision)
	double _lastLandTime = 0.0;                  // +2048 m_lastLandTime
	bool _slopeSlidingMaybeRotated = false;
	bool _maybeTouchedBreakableBlock = false;    // +1918
	double _collidedLeftMaxX = 0.0, _collidedRightMinX = 0.0;
	GameObject* _collidingWithLeft = nullptr;
	GameObject* _collidingWithRight = nullptr;
	int _lastCollisionLeft = -1, _lastCollisionRight = -1;
	GameObject* _preLastGroundObject = nullptr;
	int _stateBoostX = 0, _stateBoostY = 0, _maybeStateForce2 = 0, _stateScale = 0;
	double _dashX = 0.0, _dashY = 0.0;           // +1184 / +1192: the platformer dash velocity
	double _dashStartTime = 0.0;                 // +1208
	float _idleTime = 0.f, _idleDelay = 0.f;     // +2400 / +2404: the robot / spider's next idle02 fidget (updateMove)
	double getCurrentXVelocity() const { return m_bIsPlatformer ? _platformerXVelocity : (double)(float)(m_dXVel * m_playerSpeed); }
	bool isFlyingMode() const
	{
		return _currentGamemode == PlayerGamemodeShip || _currentGamemode == PlayerGamemodeUFO ||
			   _currentGamemode == PlayerGamemodeWave || _currentGamemode == PlayerGamemodeSwing;
	}
	bool isInNormalMode() const   // PlayerObject::isInNormalMode: the cube
	{
		return !isFlyingMode() && _currentGamemode != PlayerGamemodeBall && _currentGamemode != PlayerGamemodeRobot &&
			   _currentGamemode != PlayerGamemodeSpider;
	}
	bool playerIsMovingUp() const { return m_bGravityFlipped ? m_dYVel < 0.0 : m_dYVel > 0.0; }
	void updateMove(float dt);                   // IDA :148936
	float platformerIceRoll(float dt, bool left, bool right);   // IDA :149591-149723
	void performSlideCheck();                    // IDA :142631
	void switchedDirTo(Button b);                // IDA :159423
	void pushDirection(Button b);                // pushButton(2/3)
	void releaseDirection(Button b);             // releaseButton(2/3)
	void updateCollideLeft(float x, GameObject* obj);    // IDA :142864
	void updateCollideRight(float x, GameObject* obj);   // IDA :142903
	void updateLastGroundObject(GameObject* obj);        // gd-re :4665
	void platformerSideCollision(float dt, GameObject* objIn, GameObject* object, const ax::Rect& playerRct,
								 const ax::Rect& objRect, float floatT, double origSnapUpThres, bool objPassable);   // IDA :152219
	bool platformerSqueezeEscape(bool alongX);   // IDA :158593 / :158745
	void resetPlatformerState();                 // resetObject's platformer fields
	bool isPlayerLocked() const { return m_bIsLocked; }
	static constexpr int kPlatformerJumpTag = 113;       // GD tag 13 on the icon
	static constexpr int kPlatformerJumpExitTag = 114;   // GD tag 14
	void animatePlatformerJump(float a);   // IDA :145286
	void exitPlatformerAnimateJump();      // IDA :142268
	void stopPlatformerJumpAnimation();    // IDA :142312
	// bumpPlayer (2.209 0x4fa2d1) / ringJump (2.2081 :420050): in platformer, unless the cube is already spinning
	void platformerBumpAnim(float a) { if (m_bIsPlatformer && !_isRotating) animatePlatformerJump(a); }   // m_isLocked (lockPlayer): pushButton's first gate

	static PlayerObject* create(int, ax::Layer*);
	// PlayerObject::init (2.2081 0x386770). `ship` is not read: the vehicle comes from GameManager's selection.
	bool init(int playerFrame, int ship, BaseGameLayer* gameLayer, ax::Layer* layer, bool playLayer);

	void setMainColor(ax::Color32 col);
	void setSecondaryColor(ax::Color32 col);

	ax::Color32 getMainColor();
	ax::Color32 getSecondaryColor();

	void collidedWithObject(float dt, GameObject* obj);
	bool collidedWithObject(float dt, GameObject* obj, ax::Rect rect, bool skipCheck);
	void collidedWithSlope(float dt, GameObject* slope, bool forced = false);
	// sideways collision: objects turned about the player for one call
	std::vector<GameObject*> _rotatedObjs;
	void rotateGameplayObject(GameObject* o);
	void unrotateGameplayObjects();
	bool handleRotatedCollisionInternal(float dt, GameObject* o, ax::Rect rect, bool skipCheck, bool skipPre, bool slope);
	void checkSnapJumpToObject(GameObject* obj);

	void updateShipRotation(float dt);   // 0x4eefa0: the flying modes' tilt, per physics tick (from updateGroundRotation)
	bool isDead();
	bool isOnGround();
	bool isGravityFlipped();
	void stopRotation();
	void toggleMini(bool active, bool noEffects = true);
	void runBallRotation(float speed = 1.f);   // IDA runBallRotation
	void spawnScaleCircle();
	void playSpawnEffect();
	void levelWillFlip();
	// Player::copyAttributes: time, position, gravity, mode, speed, size, y
	// velocity and the press flags - not the object (rotation stays the copy's own).
	void copyAttributesFrom(PlayerObject* o);
	void spawnDualCircle();               // PlayerObject::spawnDualCircle :143297
	void setYVelocityRounded(double v);   // GD setYVelocity (3-decimal rounding)
	void levelFlipFinished();
	float _trailingLife = 0.f;   // +396: the trailing particle's plist life
	void spawnCircle();
	static constexpr int kSpawnBlinkTag = 111;   // GD tag 11
	static constexpr int kMiniScaleTag = 106;   // GD internal action 6
	float flipMod();
	// GD m_mainLayer (+1164): inner art layer of every icon / vehicle / glow / flame sprite. updatePlayerArt (:145404) mirrors
	// THIS layer in Y for the non-normal modes while gravity is flipped (the PlayerObject's own scale is the always-positive size).
	ax::Node* _artLayer = nullptr;
	void updatePlayerArt();
	void updatePlayerScale();   // :147988 - stop the mini tween, snap the node scale to the vehicle size

	bool playerIsFalling();           // = playerIsFallingBugged (old call sites)
	bool playerIsFalling(float a);       // IDA :144307
	bool playerIsFallingBugged();        // IDA :144334

	double getYVel()
	{
		return m_dYVel;
	}
	void setYVel(double yVel)
	{
		m_dYVel = yVel;
	}

	void setIsDead(bool);
	void setIsOnGround(bool);
	void setGamemode(PlayerGamemode mode);
	void switchedToMode(GameObjectType type);   // GD's: what setGamemode runs

	ax::Layer* getPlayLayer()
	{
		return gameLayer;
	}
	ax::Layer* getGameLayer() const { return gameLayer; }
	bool isInPlayLayer() const { return inPlayLayer; }   // GD m_playEffects: the player plays a level (not the menu's)

	void playDeathEffect();   // PlayLayer::destroyPlayer's sounds + playerDestroyed(false)
	// GD's PlayerObject::playerDestroyed
	void playerDestroyed(bool secondPlayer);

	void hitGround(GameObject* object, bool reverseGravity);   // GD's (object, notFlipped)

	// noEffects=false (gravity PORTALS only) spawns the flip flash: orange {255,200,0} circle when inverting, blue {0,150,255}
	// when restoring, radius 45 (gd-re flipGravity 1607-1614).
	void flipGravity(bool gravity, bool noEffects = true);
	// 2.2 Rotate Gameplay (trigger 2900, PlayerObject::rotateGameplay IDA :152445):
	// m_isSideways (+1971) travels along y, m_isGoingLeft (+1970) travels toward -axis
	float _yOffsetLast = 0.f;   // +2164: this update's own y offset (PlayerObject::update :161027/:161081)
	bool _isSideways = false;
	bool _isGoingLeft = false;
	double _reverseSpeed = 0.0, _reverseAccel = 0.0;   // maybeReverseSpeed / maybeReverseAcceleration (reverseSync)
	float reverseMod() const { return _isGoingLeft ? -1.f : 1.f; }
	void doReversePlayer(bool reverse);
	void rotateGameplay(int move, int ground, bool editVelocity, float velModX, float velModY, bool overrideVelocity,
						bool dontSlide);

	bool noclip;

	ax::Vec2 getLastGroundPos();
	void setLastGroundPos(ax::Vec2 pos)
	{
		m_obLastGroundPos = pos;
	}
	void update(float dt);

	float m_playerSpeed = 0.9f;   // GD m_playerSpeed (updateTimeMod); public: GD's field of the same name
	void updateTimeMod(float speed, bool noEffects);   // (PlayLayer.cpp)
	void setupStreak();
	void updateStreakBlend(bool blend);
	void applyStreakBlend(bool blend);   // (updateStreakBlend's body: resetLevelVariables inlines it)
	float getPlayerSpeed()
	{
		return m_playerSpeed;
	}
	void setPlayerSpeed(float v)
	{
		m_playerSpeed = v;
		if (_shipStreak) updateShipStreakParams();   // updateTimeMod (2.2081 0x3a0d50) re-sizes the ship fire
	}
	void setSpeedPhysics(double gravity, double yStart)
	{
		m_dGravity = gravity;
		m_dJumpHeight = yStart;
	}

	void propellPlayer(double force);

	void setTouchedRing(GameObject* obj);
	// GD orb bookkeeping (see PlayerObject.cpp "GD orb system")
	void touchRing(GameObject* obj);          // GJBaseGameLayer::playerTouchedRing
	void resetTouchedRings(bool removeAll);   // per tick, before the collision pass
	void updateJumpVariables();
	std::vector<GameObject*> _touchingRings;
	std::unordered_set<GameObject*> _touchedRingsPass, _ringRelatedSet;
	bool _stateJumpBuffered = false, _stateRingJump2 = false, _touchedRingThisTick = false, _touchedCustomRingThisTick = false;
	bool _isAccelerating = false;   // GD isAccelerating (red pad/orb, drop orb): lifts the fly clamps
	bool _isOnGround2 = false;      // GD m_isOnGround2 (+2044)
	bool _fxLevelFlipping = false;  // levelWillFlip .. levelFlipFinished (PlayerObject::levelFlipping)
	bool _fxLocked = false;         // GD +2074, set by lockPlayer (end portal), cleared by resetObject
	// GD collision log (storeCollision / resetCollisionLog): the uniqueIDs the player landed on /
	// bumped this tick and last tick; the "already resting on it" test in collidedWithObject.
	int _lastCollisionBottom = -1, _lastCollisionTop = -1, _prevCollisionBottom = -1, _prevCollisionTop = -1;
	double _lastFlipTime = 0.0;     // GD m_lastFlipTime: a head bump within 0.1s of a flip is forgiven
	void resetCollisionLog(bool full);
	void hitGroundNoJump(bool reverseGravity);
	float playerEdge() const;       // GD m_width * vehicleSize (cube 30, spider 27, wave 10)
	// GD groundBoxHeight (+2160): 30, wave 20, spider 27; the floor/band seat uses half of it,
	// shifted by the mini adjustment baseH*(1-scale)/2 (checkCollisions :464582).
	bool isRising() const { return m_isRising; }   // GD maybeIsBoosted
	float groundBoxHalf() const { return (_currentGamemode == PlayerGamemodeWave ? 20.f : _currentGamemode == PlayerGamemodeSpider ? 27.f : 30.f) * 0.5f; }
	float _gravityMod = 1.f;   // m_gravityMod (+2356): Gravity trigger 2066 (GJBaseGameLayer::triggerGravityChange :422792)
	bool _controlsLocked = false;   // Options trigger 2899 keys 165/199 (toggleLockPlayer): presses are ignored
	// m_holdingButtons[1] (+0xbb8 map): JUMP is physically down. pushButton / releaseButton (2.2081 0x397f40 / 0x3981d0) write it
	// BEFORE the controls-disabled test (+0xa2b), so enablePlayerControls (0x39f500) re-presses a jump still held.
	bool _holdingJumpButton = false;
	void disablePlayerControls();   // 2899 key 165/199 = 1 (processOptionsTrigger 0x223d50)
	void enablePlayerControls();    // 2899 key 165/199 = -1
	float groundMiniAdj() const { return _vehicleSize == 1.f ? 0.f : groundBoxHalf() * 2.f * (1.f - _vehicleSize) * 0.5f; }
	void ringJump(GameObject* obj);
	void incrementJumps();   // PlayerObject::incrementJumps (2.2081 0x38cba0)
	void updateJump(float dt);   // PlayerObject::updateJump (2.2081 0x38b900)

	// Dash orb. startDashing locks the player onto a diagonal rail derived from the orb's angle;
	// stopDashing restores normal physics; updateDashAnimation drives the per-frame spin + trail.
	void startDashing(GameObject* ring, bool gravityRing);
	void stopDashing();
	void updateDashAnimation(float dt);
	void updateDashArt();   // GD 0x3961c0: fire placement per mode + the cube/ball icon spin, re-run on every mode switch
	bool isDashing() { return m_bIsDashing; }

	void activateStreak();
	void deactivateStreak(bool force = false);
	void playingEndEffect();           // the spider tweens to fall_loop (0.4 s) for the end flight (2.2091 0x50a527)
	// PlayerObject::playCompleteEffect (2.2091 0x4e2420), from levelComplete when the level ends through an End trigger
	// or is a platformer: the icon fades out (or is hidden when instant) and, unless noEffects, the vortex + three waves
	void playCompleteEffect(bool noEffects, bool instant);
	void stopParticles();              // PlayerObject::stopParticles (2.2091 0x4e9ae0)
	void lockPlayerStreaks();          // lockPlayer :159588 (end portal): wave -> corner + 0.4 s fade
	void toggleVisibility(bool on);    // :148205 streak/particle part (dual spawn / removal)
	void setVisible(bool visible) override;   // :140444: forced off while hidden (+1483)
	bool isPlayerHidden() const { return _playerHidden; }   // +1483 (Hide Player 1612)
	void updateEffectPositions();      // setPosition :143842 - fire point, drags, streak, wave head
	void ghostSnapshot();              // GhostTrailEffect::trailSnapshot (0.05 s schedule)
	void fadeOutWaveTrail(float t);    // fadeOutStreak2 (:147733)
	void fadeOutStreak2(float t);   // GD's name
	void createFadeOutDartStreak();    // :143417
	ax::Sprite* currentIconSprite();   // the visible primary icon sprite for the current gamemode
	void enableGhostTrail(bool on);    // GD Ghost-trail triggers: id 32 enables, id 33 disables
	void toggleGhostEffect(GhostType type);   // GD's: what enableGhostTrail calls

	void pushButton();
	void pressJump();   // PlayerObject::pushButton itself (pushButton() = GJBaseGameLayer::handleButton's call + JumpPush event)
	void releaseButton();
	void releaseJump();   // PlayerObject::releaseButton(1) itself
	// PlayerObject::pushButton / releaseButton (2.2081 0x397f40 / 0x3981d0): push acts unless locked (+0xa2a) or controls
	// are disabled (+0xa2b); release returns false only while controls are disabled.
	bool pushButton(PlayerButton button);
	bool releaseButton(PlayerButton button);
	void releaseAllButtons();   // 2.2081 0x39f100 (a platformer checkpoint respawn)

	ax::Vec2 _portalP;

	ax::Vec2 getPortalP()
	{
		return _portalP;
	}
	void setPortalP(ax::Vec2 portalP)
	{
		_portalP = portalP;
	}

	GameObject* _portalObject;

	GameObject* getPortalObject()
	{
		return _portalObject;
	}
	void setPortalObject(GameObject* portal)
	{
		_portalObject = portal;
	}

	void spawnPortalCircle(ax::Color32 color, float radius);
	// teleports (GJBaseGameLayer::teleportPlayer :462274)
	bool _wasTeleported = false;       // +1168: the fly band skips its clamp on the teleport tick
	bool _hasEverJumped = false;       // +2120 (incrementJumps): gates the level-1 death hint
	bool _hasEverHitRing = false;      // +2121 (ringJump): gates the level-3 death hint
	bool _touchedTeleportThisTick = false;   // touchedGravityPortal: a teleport orb's own per-tick gate
	void resetStreak();                // :145170
	void playerTeleported();           // :148807
	void updatePlayerForce(ax::Vec2 force, bool additive);                    // :147384
	void updateStaticForce(float angleDeg, float force, bool additive);       // :147416
	void redirectPlayerForce(float angleDeg, float mod, float minV, float maxV);   // :147472
	void playBumpEffect(int padType, GameObject* pad);

};