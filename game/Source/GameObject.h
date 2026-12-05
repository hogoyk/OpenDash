#pragma once

#include <string_view>
#include <vector>
#include <unordered_map>
#include <map>

#include "axmol/2d/Sprite.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/ActionTween.h"
#include "axmol/math/Rect.h"
#include "axmol/math/Vec2.h"
#include "SpriteColor.h"
#include "external/json.hpp"
#include "GDHSV.h"
#include "GameToolbox/conv.h"

class PlayerObject;
namespace gdf { struct GameObject; }
struct GdfDeleter { void operator()(gdf::GameObject* f) const; };   // (GDObjectSetup.cpp: the type is complete there)
#include "GDParticleSystem.h"   // GD 2.2 CCParticleSystemQuad port (GameObject::_particle)
#include "GameToolbox/enums.h"
#include "OBB2D.h"
#include "axmol/base/RefPtr.h"
namespace ax
{
	class ParticleSystemQuad;
	class SpriteBatchNode;
}

// GameObjectType: GameToolbox/enums.h

struct Hitbox
{
	float h, w, x, y;
};

// StartPosObject's LevelSettingsObject (+0x730): the start position's kA keys (LevelSettingsObject::objectFromDict).
struct StartPosSettings
{
	uint8_t gdKind = 1;            // (LevelSettings::gdKind: which of the two GD's LevelSettingsObject view is reading)
	int gamemode = 0;              // kA2 +0x148
	int speed = 0;                 // kA4 +0x14c
	bool mini = false;             // kA3 +0x150
	bool dual = false;             // kA8 +0x151
	bool mirror = false;           // kA63 +0x152 (setupLevelStart: toggleFlipped)
	bool rotateGameplay = false;   // kA29 +0x153
	bool platformer = false;       // kA22 +0x155
	bool flipGravity = false;      // kA11 +0x171
	bool reverse = false;          // kA20 +0x172
	int targetOrder = 0;           // kA19 +0x174 (loadUpToPosition)
	int targetChannel = 0;         // kA26 +0x178
	bool resetCamera = false;      // kA35 +0x1b8
	bool kA49 = false;             // kA49 +0x1cf (setupLevelStart: layer +0x311)
	bool disabled = false;         // kA21 +0x1d0 "Disable"
	bool allowInPractice = false;  // kA50 +0x1d1 (2.2091): listed in practice outside the editor
	int dualGroup = 0;             // kA51 +0x1d4: player 2 starts on this group's object
	int spawnGroup = 0;            // kA54 +0x1d8: spawned by setupLevelStart
	float yVelocity = 0.f;         // kA52 +0x1dc
	std::string name;              // kA53 +0x1e0 (base64, StartPosObject::getDisplayName)
};

class GameObject : public ax::Sprite
{
	friend struct CheckpointAccess;   // practice checkpoints (LevelCheckpoint.inl)
  private:
	ax::Rect _pOuterBounds;
	ax::Rect _pInnerBounds;

	int m_pId;

	bool m_bActive;

	GameObjectType _pObjectType;

  public:
	// ---- hot block: the fields a move trigger and the visibility walk touch per object, kept together
	uint32_t _hotIdx = 0xFFFFFFFFu;   // BaseGameLayer::_hot record (object sleeping)
	int _section = -1;
	int _prevPosTick = -1;
	bool _unkbool;
	bool _isUIObject = false;
	bool _isTrigger;
	bool _toggledOn = true;
	bool _hasGdRect = false;
	bool _canRotateFree = true;     // GameObject::canRotateFree (:168950): types 0/21/25 only with key 121
	// editor selection (GameObject::selectObject 2.2081 0x1a0e40, +0x475): update() draws the object in _edSelectColor
	bool _edSelected = false;
	short _edIconOpacity = -1;   // the editor: ParticleGameObject::updateParticlePreviewArtOpacity (0x642880), -1 = none
	ax::Color32 _edSelectColor{0, 255, 0, 255};
	// CCSprite +0x1c4 m_obUnflippedOffsetPositionFromCenter (the frame's trim offset; LevelEditorLayer::getObjectRect)
	ax::Vec2 unflippedOffsetFromCenter() const { return _unflippedOffsetPositionFromCenter; }
	ax::Vec2 _startPosition, _firstPosition, _startPosOffset;
	// the double position (syncOffD below) and the per-member transform state the area effects read
	double _offDX = 0.0, _offDY = 0.0;
	ax::Vec2 _offSync{0.f, 0.f};
	ax::Vec2 _startScale = {1.f, 1.f};
	float _spinAcc = 0.f;
	float _startRotation = 0.f;
	ax::Vec2 _rotSkew{0.f, 0.f};
	float _areaRotOff = 0.f;
	float _areaRotOffY = 0.f;
	ax::Vec2 _areaScaleD{0.f, 0.f};
	bool _hasRotSkew = false;
	bool _trScaleWorld = false;
	// the area pass that last pushed it on _areaMoved / _areaTurned (BaseGameLayer::processAreaMoves)
	uint32_t _areaStampM = 0, _areaStampT = 0;
	ax::Vec2 _prevPosOffset;
	ax::Vec2 _gdRectOrigin;
	ax::Vec2 _trScale{1.f, 1.f};
	ax::Vec2 _uiPinPos{0.f, 0.f};
	float _trRot = 0.f;
	// GD +0x2b0: rotation Y's trigger-turn accumulator (_trRot = X's +0x2a8); differs after an unequal X / Y decomposition
	float _trRotY = 0.f;
	float _loadRot = 0.f;           // rotation the load-time hitbox was built at
	float _gdW = 0.f, _gdH = 0.f;
	float _radius = -1;
	// dx, dy: the turn's translation (PlayerObject::rotateGameplayObject 2.2081 0x3913f0)
	struct GdRotOverlay { bool on = false; ax::Vec2 pos; ax::Rect rect; float rotation = 0.f; bool uphill = false; int dir = 0;
		double dx = 0.0, dy = 0.0; };
	GdRotOverlay _rotOv;
	// parallel move kernel (BaseGameLayer::runMoveOps): a turn held in _mirX / _mirY until flushRotation writes the node
	bool _rotPending = false;
	// (a lazy member a settled cluster caught up on its combination's log while skipping - BaseGameLayer::catchUpLazy: the
	// replay's side effects that wait for its next materializeLazy - the _rotPendingList entry, the wake)
	bool _catchOwed = false, _turnOwed = false;
	bool _sectPending = false;
	bool _gpuDetached = false;   // (GPU pose: drawn at _gpuTarget / the mirrored rotation, the node left where it was)
	float _mirX = 0.f, _mirY = 0.f;
	// GPU translation (GDRangeNode / gd_offset_vs): the vertex shader draws the object at _gpuTarget, node left in place
	bool _gpuMoveOk = false;
	bool _odColorOnly = false;   // (update(): the colours only - a GPU-posed object's recolour keeps its pose, PlayLayer recolour light path)
	ax::Vec2 _gpuTarget{0.f, 0.f};
	void settleGpuMove()
	{
		if (!_gpuDetached) return;
		flushRotation();
		if (_gpuDetached) setPosition(_gpuTarget);
	}
	int _pendSection = -1;
	uint32_t _dupStamp = 0;
	bool _staticMove = false;
	// +0x2c8 GameObject::shouldLockX (2.2091 0x293fb0), cleared in a platformer level: moves add only the y;
	// rotate / transform / keyframe moves do not check it
	bool _lockX = false;
	static bool gdShouldLockX(int id)   // the 90 ids 0x293fb0 returns true for (emulated over ids 0..5999)
	{
		return (id >= 22 && id <= 34) || (id >= 55 && id <= 59) || id == 105 || (id >= 200 && id <= 203) || id == 744 ||
			(id >= 899 && id <= 901) || id == 915 || id == 1006 || id == 1007 || id == 1049 || id == 1268 || id == 1334 ||
			id == 1346 || id == 1347 || id == 1616 || id == 1812 || id == 1814 || id == 1815 || (id >= 1912 && id <= 1917) ||
			id == 1934 || id == 1935 || id == 2015 || id == 2062 || id == 2067 || id == 2068 || id == 2900 || id == 2901 ||
			id == 2925 || id == 2999 || (id >= 3006 && id <= 3021) || id == 3023 || id == 3024 || (id >= 3029 && id <= 3031) ||
			(id >= 3602 && id <= 3609) || id == 3612 || id == 3613 || id == 3640 || (id >= 3660 && id <= 3662);
	}
	bool _lazy = false, _lazyBanned = false, _lazyLive = false, _lazyRigid = false;
	int _lazyCl = -1;   // (its BaseGameLayer::LazyCluster)
	bool _lazySkip = false;   // (one of the cluster's members a settled cluster skips)
	bool _hasParticle;
	void* _lazyCombo = nullptr;
	ax::Vec2 _rotAcc{0.f, 0.f};
	ax::Vec2 _areaOff;
	// ---- end of the hot block

	std::vector<ax::Sprite*> _childSprites;
	std::vector<int16_t> _childSpritesChannel;
	// authored sprite opacity, parallel to _childSpritesChannel (0 = root): object.json "opacity"
	std::vector<float> _spriteOpacity;
	// each sprite's opacity before the edge and area fades as the last update() computed it (applyFadeOnly reuses it)
	std::vector<float> _fadeBase;
	bool applyFadeOnly(float effectOpacity);
	// (the alpha light path, PlayLayer: what the last colour pass read - channel / global / pulse versions, the fades - and
	// whether its group alpha went to the GPU owner)
	uint32_t _gcolInSig = 0;
	float _gcolEff = -1.f, _gcolArea = -1.f;
	bool _gcolGpuA = false;
	uint32_t gcolInputSig() const;
	// flat-sort keys: _zOrder = key 25 / default z; _childSpritesZAccum[i] = accumulated authored z of _childSprites[i]
	int _zOrder = 0;
	std::vector<int> _childSpritesZAccum;
	// "no_base_sprite" objects (e.g. saw 186): the root quad is collapsed so it does not double-draw
	bool _suppressBaseDraw = false;
	void setAnimSpriteFrame(ax::Sprite* s, ax::SpriteFrame* f);   // (keeps a suppressed root undrawn)
	ax::Size _rootTexSize;   // the root frame's rect size: _suppressBaseDraw zeroes the rect, GD's root keeps it
	// CCSprite +0x1b0 / +0x1bc as GD has them (the editor measures objects with these)
	ax::Size gdTextureSize() const { return _suppressBaseDraw ? _rootTexSize : getTextureRect().size; }
	ax::Vec2 gdOffsetPosition() const
	{
		if (!_suppressBaseDraw) return getOffsetPosition();
		const ax::Size c = getContentSize();
		return unflippedOffsetFromCenter() + ax::Vec2((c.width - _rootTexSize.width) * 0.5f, (c.height - _rootTexSize.height) * 0.5f);
	}
	// Per-sprite flattening: a multi-part object's children become top-level children of the batch node (prepareForBatch)
	std::vector<ax::Sprite*> _flatChildren;
	// each flattened child's child-local -> object-local matrix, captured at detach
	std::vector<ax::Mat4> _flatChildLocal;
	// per flattened child: its colour kind (0 base / 1 detail / 2 black / 404 none), for batch routing
	std::vector<int16_t> _flatChildKind;
	std::vector<int> _flatChildZAccum;  // accumulated authored z per flattened child (parallel to _flatChildren)
	bool _streamInit = false;  // one-time z-scale + child flatten has run
	unsigned int _lastInViewFrame = 0;   // (PlayLayer's visibility walk: the last _sleepFrame it was in view - the linger grace)
	// the object's activation number (BaseGameLayer::_flatArrivalSeq): GD draws by (z, arrival), so one object's
	// flattened sprites stay contiguous (arrival = seq << 9 | child z + 256)
	uint32_t _flatSeq = 0;
	void applyFlatKey(ax::Node* n, int localZ, int childZAccum);
	// GD's addMainSpriteToParent(0) + addColorSpriteToParent(0) for an object in the layer whose channel's blending flipped:
	// each sprite whose batch key changed moves (arrival seq), the rest stay. True if anything moved.
	bool reparentForBlend(uint32_t seq);
	// reparentForBlend in two steps: plan = its reads only (the keys it would set - safe on the pool), apply = its writes with
	// the plan's keys. plan false: more parts than a plan holds (reparentForBlend itself then).
	struct BlendPlan
	{
		static constexpr int kMax = 12;
		int mainKey = 0;
		bool mainMoves = false, any = false;
		uint8_t n = 0;
		int key[kMax];
		bool moves[kMax];
	};
	bool planBlendReparent(BlendPlan& p);
	// (fast flips: GDRangeNode::logicalZ - a pinned sprite's node keeps its home key, its z is its live key's; set by
	// PlayLayer, null otherwise: the node's own z)
	static inline int (*s_logicalZ)(const ax::Sprite*) = nullptr;
	void applyBlendReparent(const BlendPlan& p, uint32_t seq);

	// blending of a sub-sprite of this colour kind (base->primary, detail->secondary, black->base-else-detail)
	bool kindBlending(int kind);
	// glow colour source: 0 main colour, 1 light BG, 2 channel 1007, 3 locked (fixed colour in `locked`)
	int glowColorMode(ax::Color32& locked);
	static bool channelBlends(const SpriteColor* col);


	// GD "UI object" (GJBaseGameLayer +1157, addUIObject): claimed by a 3613 UI Settings trigger, never culled or faded;
	// _uiPinPos is its screen position, set once per session by positionUIObjects

	float _effectOpacityMultipler = 1.f;
	// GD invisible blocks (byte +928): PlayLayer::updateInvisibleBlock (IDA :91356) drives opacity, glow and colour
	bool _invisibleBlock = false;
	// GD +740 / +742 black state of the main / detail sprite (setObjectColor :165316): 1 black, 2 stays black, 0 otherwise
	uint16_t _blackState[2] = {0, 0};
	// GD +704 (getObjectTextureRect :165095): edge-fade margin, written only when the rect width is > 30 and never cleared
	float _fadeMargin = 0.f;
	// GD +929: the glow keeps its own colour and opacity (GameObject / EnhancedGameObject::customSetup)
	static bool glowIgnoresBlack(int id)
	{
		switch (id)
		{
		case 177: case 178: case 179: case 1701: case 1702: case 1703:
		case 88: case 89: case 98: case 183: case 184: case 185: case 186: case 187: case 188: case 397: case 398:
		case 399: case 675: case 676: case 677: case 1619: case 1620: case 1705: case 1706: case 1707: case 1708:
		case 1709: case 1710: case 1734: case 1735: case 1736:
			return true;
		default:
			return false;
		}
	}
	// GD m_isInvisibleBlock (+928): the ids customSetup sets it for
	static bool isInvisibleBlockId(int id)
	{
		return (id >= 144 && id <= 147) || (id >= 204 && id <= 206) || id == 459 || id == 673 || id == 674 ||
			   (id >= 740 && id <= 742) || (id >= 1340 && id <= 1345);
	}
	bool _invisActive = false;
	float _invisGlowOpacity = 1.f;   // 0..1
	ax::Color32 _invisColor{255, 255, 255, 255};


	std::vector<int> _groups;
	// GD's colour / opacity group lists (PlayLayer::optimizeColorGroups 0x3aebd0 / optimizeOpacityGroups): each group once,
	// sorted - a key-57 repeat moves twice but fades / pulses once
	std::vector<int> _effectGroups;
	// GD's static move arrays (optimizeMoveGroups 0x230a20 / moveObjectToStaticGroup): a decoration moved there takes
	// each of its groups once
	unsigned int _moveStamp = 0;
	// lazy group combinations (BaseGameLayer::LazyCombo); _eagerMask bit i = entry for _groups[i] in _eagerObjects
	uint32_t _lazyIdx = 0;   // (its index in its combination's members / info)
	uint16_t _eagerMask = 0xFFFF;
	std::vector<struct GroupProperties*> _groupProps;   // &layer->_groups[g] per entry of _effectGroups (filled by update(); the map never erases)
	size_t _groupPropsFor = SIZE_MAX;                   // _groups.size() the two above were built from (_groups only grows / is reset)
	bool groupPropsValid() const { return _groupPropsFor == _groups.size(); }

	virtual void setPosition(const ax::Vec2& pos) override;
	virtual void setRotation(float rotation) override;
	virtual void setRotationSkewX(float rotationX) override;
	virtual void setRotationSkewY(float rotationY) override;
	// GameObject::addRotation: X and Y each turn by `a`, so a skewed object (keys 131/132 differ) keeps its skew
	void addRotation(float a);
	void onRotationChanged();
	// addRotation without its notifications (parallel move kernel); flushRotation sends them
	void addRotationRaw(float a);
	void syncRotFields();   // the mirror into the node's rotation fields (no notifications but the batch slot's)
	void flushRotation()
	{
		if (!_rotPending) return;
		syncRotFields();
		odNotify(0);
		onRotationChanged();
		if (_gpuDetached) setPosition(_gpuTarget);   // (its GPU pose had the turn: the node takes the whole pose)
	}
	float getRotation() const override { return _rotPending ? _mirX : Sprite::getRotation(); }
	float getRotationSkewX() const override { return _rotPending ? _mirX : Sprite::getRotationSkewX(); }
	float getRotationSkewY() const override { return _rotPending ? _mirY : Sprite::getRotationSkewY(); }
	virtual void setScaleX(float scalex) override;
	virtual void setScaleY(float scaley) override;
	virtual void setOpacity(uint8_t opacity) override;
	

	void setStartPosition(ax::Vec2 pos) { _startPosition = pos; }

	ax::Vec2 getStartPosition() { return _startPosition; }
	// GD getRealPosition (2.2081 0x197b20): the level position plus move offsets, without the enter effect. GD keeps it as
	// doubles (+0x3b8 / +0x3c0); _offD is that double sum, resynced when _startPosOffset is written alone (_offSync)
	void syncOffD()
	{
		if (_startPosOffset.x != _offSync.x || _startPosOffset.y != _offSync.y)
		{
			_offDX = _startPosOffset.x;
			_offDY = _startPosOffset.y;
			_offSync = _startPosOffset;
		}
	}
	// a move (moveObjects / moveAreaObject ...): the double position and the float mirror
	void addPosOffset(float x, float y)
	{
		syncOffD();
		if (y != 0) { _offDY += static_cast<double>(y); _startPosOffset.y += y; }
		if (x != 0) { _offDX += static_cast<double>(x); _startPosOffset.x += x; }
		_offSync = _startPosOffset;
	}
	double gdPosXD() { syncOffD(); return static_cast<double>(_startPosition.x) + _offDX; }   // GD +0x3b8
	double gdPosYD() { syncOffD(); return static_cast<double>(_startPosition.y) + _offDY; }   // GD +0x3c0
	ax::Vec2 gdPosD()
	{
		syncOffD();
		return ax::Vec2(static_cast<float>(static_cast<double>(_startPosition.x) + _offDX),
						static_cast<float>(static_cast<double>(_startPosition.y) + _offDY));
	}
	ax::Vec2 getRealPosition() { return _rotOv.on ? _rotOv.pos : (_isUIObject ? _uiPinPos + _startPosOffset : gdPosD()); }
	// a rect cached at the start position, moved to the live position as GD's (float) node position would
	ax::Vec2 movedOrigin(ax::Vec2 o)
	{
		if (_isUIObject || (_startPosOffset.x == 0.f && _startPosOffset.y == 0.f && _offDX == 0.0 && _offDY == 0.0)) return o + _startPosOffset;
		return gdPosD() + (o - _startPosition);
	}

	float getStartPositionX() { return _startPosition.x; }

	float getStartPositionY() { return _startPosition.y; }

	// (_startScale: in the hot block above)

	void setStartScaleX(float x) { _startScale.x = x; }

	void setStartScaleY(float y) { _startScale.y = y; }

	ax::Vec2 getStartScale() { return _startScale; }
	// GD m_scaleX / m_scaleY (signed), what the physics reads - not the node's scale, which an enter effect animates
	float gdScaleX() const { return _startScale.x * _trScale.x; }   // GD m_scaleX: authored x scale-trigger factor
	float gdScaleY() const { return _startScale.y * _trScale.y; }

	float getStartScaleX() { return _startScale.x; }

	float getStartScaleY() { return _startScale.y; }

	ax::Sprite* _glowSprite = nullptr;   // GD m_glowSprite
	void createGlow(ax::SpriteFrame* frame);

	int _enterEffectID = 0;
	// enter effects (GameObject +864/+866 latched codes per side, +856 angle, byte872, byte890/891)
	short _enterLatchRight = -1, _enterLatchLeft = -1;
	float _enterAngle = 0.f;
	bool _enterScaled = false;
	// the Enter Rotate (3018) turn applyCustomEnterEffect has added (reset per attempt)
	float _enterRotOff = 0.f;
	bool _enterCustomScaled = false;   // 3019 scaled the node last frame (restore 1 when it ends)
	bool _ignoreEnter = false, _ignoreFade = false;
	short _enterChannel = 0;   // key 343 (+868): which channel's enter effect applies
	// GD setChildColor (vfuncs 784 / 788) on top of this frame's colours: f(colour) per main / detail sprite, opacity kept
	template <class F>
	void recolorKinds(F&& f, bool main, bool detail)
	{
		auto one = [&](ax::Sprite* s, int kind) {
			if (!s || !((kind == 0 && main) || (kind == 1 && detail))) return;
			ax::Color32 c = f(s->getColor());
			c.a = s->getOpacity();
			s->setColor(c);
		};
		one(this, _childSpritesChannel.empty() ? 0 : _childSpritesChannel[0]);
		for (size_t i = 0; i < _childSprites.size(); ++i)
			one(_childSprites[i], i + 1 < _childSpritesChannel.size() ? _childSpritesChannel[i + 1] : 0);
	}

	int getEnterEffectID() { return _enterEffectID; }

	bool _hasBeenActivatedP1, _hasBeenActivatedP2;
	// key 99 (EnhancedGameObject +0x5b2): in a classic level the pad / orb / portal is refused only while touched in the
	// previous update (canBeActivatedByPlayer 0x2178c0)
	bool _multiActivate99 = false;
	// key 444 (+1253 m_isNoMultiActivate): a platformer level refires every pad / orb / portal unless set
	bool _noMultiActivate444 = false;
	bool canMultiActivate(bool platformer) const { return platformer ? !_noMultiActivate444 : _multiActivate99; }
	int _multiTouchTick[2] = {-100, -100};

	// while the orb's scale-pop (EffectGameObject::playTriggerEffect) runs, update() leaves the scale to the action
	bool _ringTriggerScaling = false;
	// GD byte +825 (key 372 "No Audio Scale"): no music breathe, and the pop-down target is 1.0x start instead of 0.4x
	bool _noAudioScale = false;
	int _mainColorChannel = -1, _secColorChannel = -1;

	SpriteColor* _mainColor = nullptr, * _secColor = nullptr;

	bool _hasGlow;
	// the glow sprite exists only while the object is in the layer: _glowFrame is what materializeGlow builds it from,
	// _glowOpacity what GD's setOpacity last gave it
	ax::SpriteFrame* _glowFrame = nullptr;
	uint8_t _glowOpacity = 255;
	void materializeGlow();
	void evictGlow();   // (a big level: the sprite goes when the object leaves the layer; its retain is the one a culled glow holds)
	static inline bool s_evictGlow = false;
	// key 116 "no effects" (pad-hit circle / gravity effect) and key 507 "no particle"
	bool _noEffects = false;
	bool _isPassable = false;   // key 134 (+1105) m_isPassable: a solid the player passes through
	// key 511 (+0x280 m_hasExtendedCollision): filed in the extended list, walked after the sections
	bool _extendedCollision = false;
	bool _inMovedActive = false;      // in BaseGameLayer::_movedActive (GD +0x3ee)
	bool _inExtendedList = false;     // filed in BaseGameLayer::_extendedObjects (not type 7, not 1816)
	int _extSecX = 0, _extSecY = 0;   // the section the extended list last filed it under (updateObjectSection 0x227f50)
	bool _ringActivateGroup = false;   // key 56 on a toggle orb (RingObject +1449): toggle the target group on, not off
	bool _ringSpawnOnly = false;       // key 504 (RingObject +1636 m_isSpawnOnly): the orb SPAWNS its target group
	bool _isHide = false;                   // key 135 (+1106): no portal back
	bool _isNoTouch = false;                // key 121 (2.2081 m_isNoTouch +0x4c6; also what canRotateFree reads)
	short _objectMaterial = 0;              // key 446 (2.2081 m_objectMaterial +0x3fe): the ground type a landing reports
	bool _destroyed = false;                // +826 GameObject::destroyObject (breakable blocks): no collision, opacity 0
	bool _hasCustomZOrder = false;          // key 25 seen
	void updateParticleOpacity(uint8_t opacity);

	int _groupDisableCount = 0;   // GD +0x4c0: -(number of this object's groups that are toggled off)

	bool _isOnlyDetail = false;
	// object.json "color_top" (GD +909, the object dump's colorTop): a blending colour sprite goes one z layer up
	bool _colorTop = false;
	// GameObject::addMainSpriteToParent / addColorSpriteToParent (:169272): the z layer a sprite of this kind (0 main,
	// 1 colour, 2 black) is batched in
	int gdSpriteZLayer(int kind);
	// GameObject::getParentMode (:168337): the texture sheet batch an object id is drawn in (BaseGameLayer::gdBatchZ)
	static int gdParentModeForId(int id);
	int gdParentMode() { if (_gdParentMode < 0) _gdParentMode = gdParentModeForId(getID()); return _gdParentMode; }
	int _gdParentMode = -1;

	bool _mainHSVEnabled, _secondaryHSVEnabled;
	GDHSV _mainHSV, _secondaryHSV;

	int _zLayer = 0, _editorLayer = -1;

	int _uniqueID = -1;
	// GJBaseGameLayer::generateVisibilityGroups (:457154) class id: a Visibility Link (3662) class shows together; 0 = none
	int _visibilityGroupID = 0;

	// GameObject::objectFromVector (IDA :184098): the physics flags +1107..+1114; classic code reads only key 134
	bool _isNonStickX = false;    // key 136 (+1107)
	bool _isNonStickY = false;    // key 289 (+1108)
	bool _isIceBlock = false;     // key 137 (+1109)
	bool _isGripSlope = false;    // key 193 (+1110)
	bool _isScaleStick = false;   // key 356 (+1111)
	bool _isExtraSticky = false;  // key 495 (+1112)
	bool _isDontBoostY = false;   // key 496 (+1113)
	bool _isDontBoostX = false;   // key 509 (+1114)
	bool _isSlope = false;         // triangular slope tile (block***_slope_0N) — not a full-cube solid
	// GD slope data (GameObject::determineSlopeDirection :168707)
	bool _slopeUphill = false;     // m_slopeUphill (+936)
	int _slopeDirection = 0;       // m_slopeDirection (+940)
	bool _slopeIsHazard = false;   // m_slopeIsHazard: the spike slopes 363/364/366/367/1717/1718/1723/1724
	void determineSlopeDirection();
	void determineSlopeDirection(float rotation);   // with the rotation given (the turned overlay's)
	// the id's hitbox from GD's own setup (gdHitbox), set by customSetup
	bool _hasGdHitbox = false;
	Hitbox _gdHitbox{};
	// GameObject::updateOrientedBox (IDA :170865): rotated off the 90-degree grid, the object also collides through an OBB
	// of w*|scaleX| x h*|scaleY| at -rotation; the AABB stays the broad phase
	bool _obbRotated = false;
	float _obbW = 0.f, _obbH = 0.f, _obbAngle = 0.f;
	// GD m_lastPosition: gdMoveDelta() = this tick's move of the object, zero when nothing moved it
	static AX_DLL int s_physTick;
	ax::Vec2 gdMoveDelta() const { return _prevPosTick == s_physTick ? _startPosOffset - _prevPosOffset : ax::Vec2(0.f, 0.f); }
	// area fade 3009 (setAreaOpacity :167548): this frame's factor and the area value that set it (smallest wins)
	float _areaFade = 1.f;
	float _areaFadeV = 2.f;
	bool _groupParent = false;   // key 34 "group parent" (GJBaseGameLayer::setGroupParent :425254)
	bool _areaParent = false;    // key 279 "area parent" (PC +0x487; generateTargetGroups prefers it as a unit's rep)
	int _linkedGroup = 0;        // key 108 editor link id (PC +0x370; GJBaseGameLayer +0xfc0 = linked id -> its objects)
	std::vector<int> _parentGroups;   // key 274 as written (PC +0x49a flag, +0xf68 uid -> parent groups)
	// the physics rotation (_loadRot + rotate-trigger / keyframe turns); the visual auto-spin never enters it
	float physRotation() const { return _loadRot + _trRot; }
	bool physOriented() const;
	ax::Rect physRect(ax::Rect r) const;   // trigger scale, then trigger turn, about the box's centre
	short _varianceIndex = -1;
	int gdSectionY() const;   // the y section (objSectionIndex of the rect centre y), for shouldUseYSection levels
	// the y section GD keeps the object filed under while Follow Player Y moves it (processPlayerFollowActions 2.2091
	// 0x336a50 skips updateObjectSection); -1 = filed where it is
	int _frozenSecY = -1;
	float gdSectionX() { const ax::Rect r = gdObjectRect(); return r.size.width > 0.f ? r.origin.x + r.size.width * 0.5f : getRealPosition().x; }
	// gdSectionX without physRect when it is the identity (no trigger scale / turn, no overlay)
	float gdRectWidth() const { return _pOuterBounds.size.width; }   // (the section x expression's width)
	float outerBoundsOriginX() const { return _pOuterBounds.origin.x; }
	// gdSectionX at a move offset of offX (lazy group combinations; same float expressions)
	float sectionXAt(float offX) const
	{
		const float w = _pOuterBounds.size.width;
		if (!(w > 0.f)) return _startPosition.x + offX;
		if (_hasGdRect) return (_gdRectOrigin.x + offX) + w * 0.5f;
		return ((_pOuterBounds.origin.x + offX) - 15.f) + w * 0.5f;
	}
	float gdSectionXFast()
	{
		// physRect is the identity here unless the object is oriented
		if (_rotOv.on || !_hasGdRect || _trScale.x != 1.f || _trScale.y != 1.f ||
			(_trRot != 0.f && !(_pObjectType == kGameObjectTypeDecoration || _gdW <= 0.f || _gdH <= 0.f || _radius > 0.f || !_canRotateFree)))
			return gdSectionX();
		const float ox = _gdRectOrigin.x + _startPosOffset.x, w = _pOuterBounds.size.width;
		return w > 0.f ? ox + w * 0.5f : getRealPosition().x;
	}
	ax::Rect gdObjectRect()
	{
		if (_rotOv.on) return _rotOv.rect;
		if (_hasGdRect) return physRect(ax::Rect(movedOrigin(_gdRectOrigin), _pOuterBounds.size));
		ax::Rect r = getOuterBounds();
		r.origin -= ax::Vec2(15.f, 15.f);
		return r;
	}

	// auto-rotation (saws, gears, spinning decorations): random 90..180 deg/s, random direction; key 97 = speed, 98 = off
	bool _hasRotateAnim = false;
	bool _hasNoGlow = false;      // GD m_hasNoGlow (key 96 "Disable Glow"): glow hidden (setVisible :164699)
	bool _ringPoweredOn = false;  // RingObject byte 644 (powered by a touch this tick)
	int _ringPowerStamp = -1;     // RingObject +1160: tick of the last powerOnObject
	void ringPowerOn(int tick);
	bool _shineDone = false;
	// item family: 80 item id, 77 count, 78 subtract, 79 pickup mode, 88 compare op (0 ==, 1 >, 2 <), 104 multi activate
	int _itemID = 0, _itemTarget = 0, _compareOp = 0;
	bool _pickupItem = false, _subtractCount = false, _multiActivate = false;
	// 2.2 collectibles (EffectGameObject::triggerObject IDA :314857): key 382 toggles the key-51 group, key 383 adds points
	bool _collectToggle = false;
	int _collectPoints = 0;
	// EffectGameObject::updateInteractiveHover (2.2081 0x4a8630): a collectible's art child rides the layer's hover bob;
	// key 463 turns it off, the small coin 1614 never hovers
	static bool hasHoverChild(int id)
	{
		return id == 1275 || id == 1587 || id == 1589 || id == 1598 || id == 3601 || (id >= 4401 && id <= 4539);
	}
	void updateInteractiveHover(float y);
	// CheckpointGameObject 2063 (2.2081 0x4b9d90): parts tagged 1125-1127 = checkpoint_d_01..03 (off), 1128 = on
	void setCheckpointActivated(bool on);   // resetCheckpoint / triggerActivated's sprite swap
	void updateCheckpointAnimation(double t);   // CheckpointGameObject::updateSyncedAnimation (0x4ba870)
	// EnhancedGameObject::updateUserCoin (:181626): the idle particle only for a coin not collected before, the "_b" frames
	// for one that was
	void updateUserCoin(bool hasUniqueCoin);
	static constexpr int kCoinIdleAnimTag = 0x0C011D1E;
	void playShineEffect();   // GD GameObject::playShineEffect (portal activation flash)
	bool isRingObject();
	bool hasAudioScale();
	bool _inSpinUpdate = false;   // the per-frame auto-spin rotates sprite+glow, never the particle (:182804)
	float _rotationSpeed = 0.f;   // deg/sec, CW-positive (cocos/Axmol setRotation convention)
	// the authored base rotation (or skew), restored on respawn
	void restoreStartRotation()
	{
		if (_hasRotSkew) { setRotationSkewX(_rotSkew.x); setRotationSkewY(_rotSkew.y); }
		else setRotation(_startRotation);
		_trRotY -= _areaRotOff + _areaRotOffY;
		_trRot -= _areaRotOff;   // (an absolute write drops the area turn; the next pre-clear must not take it off again)
		_areaRotOff = 0.f;
		_areaRotOffY = 0.f;
		_spinAcc = 0.f;
	}   // authored base rotation, restored on respawn (resetLevel)

	// Frame animation (GameManager::setupGameAnimations :622973; EnhancedGameObject::updateSyncedAnimation :620492)
	short _animFrames = 0;            // +1196
	float _animDelay = 0.f;           // frameTimeForAnimation
	float _animFrameTime = 0.f;       // +1192 = delay / speed
	float _animSpeed = 1.f;           // +1184 (per-id 0.8..1.2 jitter for most decorations)
	float _animTimeOffset = 0.f;      // +1164
	float _animUserSpeed = 0.f;       // key 107 (+1224)
	bool _animUseSpeed = false;       // key 122 (+1228): speed from key 107, negative = reverse
	bool _animOnTrigger = false;      // key 123 (+1229): waits for an Animate trigger
	bool _animNoDelayedLoop = false;  // key 126 (+1230): no freeze pause between cycles
	bool _animRandomStart = false;    // key 106 / per-id default (+1220)
	bool _animNoRandom = false;       // +1180 (30% of jittered objects start in sync)
	int _animStartFrame = 0;          // key 462 (+1232)
	bool _animOffsetStart = false;    // key 592 (+1236)
	bool _animFreeze = false;         // +1188: usesFreezeAnimation && !key 126
	bool _animNoHideFreeze = false;   // +1189 (1855)
	float _animFreezeDelay = 0.f, _animFreezeStart = 0.f, _animFreezeAcc = 0.f;   // +1168 / +1172 / +1176
	int _animLastFrame = 0;           // +1244
	int _lavaTrack = -1;              // +1240: lava tops 1591 / 1593 - the playing track 1..3, 0 = pick a new one
	void updateLavaAnimation(double t);
	bool _animHidden = false;         // +658 while frozen (makeInvisible)
	bool _animTriggered = false;      // +1237 (animate-on-trigger, key 123)
	// ParticleGameObject 2065 one-shot timing (updateSyncedAnimation :301779): next fire time, first fire, tokens 61 / 62
	float _pNext = -1.f;
	bool _pFirst = true;
	float _pDelay = 0.f, _pDelayVar = 0.f;
	void updateParticleSync(double t);
	void triggerAnimation();          // EnhancedGameObject::triggerAnimation (:620430)
	ax::Node* _beast = nullptr;
	// GD caches the texture rect (+684): an animated object keeps the size of the frame it was first measured with
	ax::Size _gdRectCache{0.f, 0.f};   // PlayLayer::gdObjectRectSize for (_gdRectRot, _gdRectScale) once the texture rect is final
	float _gdRectRot = 0.f;
	ax::Vec2 _gdRectScale;
	bool _gdRectValid = false;
	ax::Size _gdTexRectSize{-1.f, -1.f};       // GDBeastSprite for AnimatedGameObject ids (owned by the object layer)
	// PlayLayer::screenFlipObject state, applied in update() BEFORE the flattened children are posed
	bool _screenFlipActive = false;   // level mid-flip (+864 strictly between 0 and 1)
	float _screenFlipShiftX = 0.f;    // (W - 2(x - camX)) * g
	bool _screenFlipSprite = false;   // past the midpoint: sprite flipped (X, or Y at 90/270)
	bool _screenFlipWasActive = false;
	const char* _animBase = nullptr;
	// GameManager m_mainFramesForAnimation key (the id; -id for a coin collected before), 0 = none
	int _animKey = 0;
	const char* animBase() const;
	const char* _animColorBase = nullptr;
	std::string_view _rootFrameName;   // (the per-id setup's string)
	std::vector<std::string> _childFrameNames;   // parallel to _childSprites
	struct AnimSprite { ax::Sprite* spr; int kind; };   // 0 base, 1 colour, 2 = 1855's "gj_drops05_2" child, 3 = 1614's highlight
	// the fields only some kinds of object use, made on the first write (cold()); coldc() returns defaults without one
	struct Cold
	{
		GameObject* _orangePortal = nullptr;
		int _teleportTargetGroup = 0;           // key 51 (+1276)
		float _teleportYOffset = 0.f;           // key 54 (+1648): orange y - blue y, a load-time constant
		bool _teleportCamFlag = false;          // key 55 (+1652): the after-teleport camera margin 180 vs 60
		bool _staticForce = false, _staticForceAdditive = false;   // keys 345 / 443
		float _staticForceValue = 0.f;          // key 346
		bool _redirectForce = false;            // key 347
		float _redirectMod = 0.f, _redirectMin = 0.f, _redirectMax = 0.f;   // keys 350 / 348 / 349
		bool _tpSaveOffset = false, _tpIgnoreX = false, _tpIgnoreY = false;  // keys 351 / 352 / 353
		int _tpGravityMode = 0;                 // key 354: 1 down, 2 up, 3 toggle
		bool _tpSnapCamera = false;             // key 464 (+1685): camera snaps in x and y
		int _particleGDZ = 0;
		std::string _particleKey;   // GJBaseGameLayer::getParticleKey: the pool this object's idle particle comes from
		ax::Vec2 _particleOffset{0.f, 0.f};   // GameObject +672 m_particleOffset
		float _maxDashDuration = 0.f;  // dash orb (1704/1751) Max Duration in seconds; 0 = infinite (object key 590)
		float _dashSpeed = 0.f, _dashEndBoost = 0.f;
		bool _dashAllowCollide = false, _dashStopSlide = false;
		bool _camFreeMode = false;        // +1556 (key 111)
		bool _camEditSettings = false;    // +1557 (key 112)
		float _camEasing = 0.f;           // +1560 (key 113)
		float _camPadding = 0.f;          // +1564 (key 114)
		bool _camNoGridSnap = false;      // +1568 (key 370)
		bool _hoverOff = false;
		float _hoverY = 0.f;
		std::vector<ax::Mat4> _hoverBaseLocal;
		int _ckSpawnGroup = 0, _ckTargetGroup = 0, _ckRespawnGroup = 0;
		bool _ckPlayerPos = false, _ckActivated = false;
		double _ckPopStart = -1.0;   // the layer animation clock when activated (the lit piece's elastic pop)
		std::vector<ax::Mat4> _ckBaseLocal;
		std::vector<int8_t> _ckPart;   // per flattened part: 0..3 = tag 1125..1128, -1 = not a checkpoint piece
		std::string _text;                // TextGameObject 914 key 31 (base64-decoded)
		StartPosSettings* _startPos = nullptr;   // StartPosObject (id 31) settings, owned by PlayLayer::_startPosSettings
		int _textKerning = 0;   // 914 key 488: CCLabelBMFont::createBatched's extra kerning (font pixels per character)
		ax::Label* _textLabel = nullptr;   // 914 text / 1615 counter: a BMFont label following the object
		int _labelValue = -1;
		int _labelSpecial = 0;
		bool _labelSecondsOnly = false;
		int _labelAlign = 0;   // key 391 (+1652): 1 left, 2 right, else centred
		bool _labelTimer = false;   // key 466 (+1664): shows the timer item key 80
		std::string _specialText;   // the last text GJBaseGameLayer::updateSpecialLabels gave it
		bool _coinCollected = false;   // secret/user coin picked up this attempt (GJBaseGameLayer::destroyObject)
		int _coinIndex = 0;
		bool _hasUniqueCoin = false;
		bool _lockMainColor = false;
		ax::Color32 _lockedMainColor{255, 255, 255, 255};
		std::vector<AnimSprite> _animSprites;
		std::vector<ax::Mat4> _ringBaseLocal;   // each flattened quarter's local transform at scale 1
		bool _particleNoRotate = false;    // +920: the claimed particle keeps rotation 0
		bool _particleUnitScale = false;   // +680: the claimed particle keeps scale 1
		ax::Color32 _particleTint{255, 255, 255, 255};   // the main colour the system last saw (claim or setObjectColor)
		std::string _particleString;
		bool _particleUniformColor = false;   // (key 146: GD's "Use Obj Color", +0x331)
		bool _particleUniformObjColor = false;
		bool _particleQuickStart = false;   // key 211 (+1544): ParticleGameObject::particleWasActivated pre-runs the system
		// every key of an object GD makes an EffectGameObject subclass (orbs, pads, portals, collectibles); read by gdRawKey
		std::unordered_map<int, std::string> _gdKeys;
		std::unique_ptr<gdf::GameObject, GdfDeleter> _gdFields;   // gdFields(), made on first use
		bool _gdFieldsDone = false;
		ax::RefPtr<OBB2D> _orientedBox;   // +0x2e0 m_orientedBox (updateOrientedBox)
	};
	std::unique_ptr<Cold> _cold;
	Cold& cold() { if (!_cold) _cold = std::make_unique<Cold>(); return *_cold; }
	const Cold& coldc() const { static const Cold s_none{}; return _cold ? *_cold : s_none; }
	// the save-string value of `key` as loaded (a trigger's _props, else Cold::_gdKeys), or null
	const std::string* gdRawKey(int key) const;
	int gdKeyInt(int key) const;
	float gdKeyFloat(int key) const;
	bool gdKeyBool(int key) const { return gdKeyInt(key) != 0; }
	bool gdHasKey(int key) const { return gdRawKey(key) != nullptr; }
	// GD's fields of the object's GD class as customObjectSetup makes them; null for a plain GameObject
	const gdf::GameObject* gdFields() const;
	static bool gdHasCustomRotation(int id);   // EnhancedGameObject::m_hasCustomRotation (customSetup's rotating ids)
	bool gdHasCustomAnimation() const { return _animFrames > 0; }   // m_hasCustomAnimation: customSetup gave it frames
	// the oriented box the collisions test (GD getOrientedBox): centre, size and angle (radians); false = none
	bool gdOrientedBoxParams(ax::Vec2& center, float& w, float& h, float& angle);
	// GameObject::updateOrientedBox (2.2081 0x1a1570) / getOrientedBox: null for an object that is not oriented
	void updateOrientedBox();
	OBB2D* getOrientedBox();
	// GameObject::getObjectRect(w, h) (2.2081 0x1976c0): the hitbox scaled by (w, h) about its centre; used only while
	// s_objectRectHooked is set
	ax::Rect getObjectRect(float w, float h);
	// GameObject::playDestroyObjectAnim (2.2081 0x1aa4a0): coin pickup animation, breakable block glass
	void playDestroyObjectAnim(class BaseGameLayer* layer);
	static bool s_objectRectHooked;
	void setupAnimationDefaults();    // customSetup: table + per-id defaults
	void finishAnimationSetup();      // after the keys: setupAnimationVariables + saveActiveColors
	void updateSyncedAnimation(double t);
	void updateSmallCoinFrame(int frame);
	// scale-fade rings 1839-1842 (EnhancedGameObject::updateSyncedAnimation 2.2081 0x1a7db0, case 0x72f-0x732)
	static bool isScaleFadeRing(int id) { return id >= 1839 && id <= 1842; }
	void updateScaleFadeRing(double t);

	ax::Mat4 _parentMatrix = ax::Mat4::identity;

	GDParticleSystem* _particle;

	static GameObject* create(std::string_view frame, std::string_view glowFrame = "");
	// EditorUI::getCreateBtn (2.2091 0x1f1390): the object as the editor's create button shows it; null if none
	static GameObject* createEditorIcon(int id);
	bool init(std::string_view frame, std::string_view glowFrame = "");
	static GameObject* createFast(ax::SpriteFrame* frame, ax::SpriteFrame* glowFrame);   // (frames already looked up: the level load)
	bool initTail(ax::SpriteFrame* glowFrame);

	// GameObject::customSetup (2.2081 0x190e20; virtual as in GD)
	virtual void customSetup();
	// GD m_editorEnabled (+0x28d, commonSetup 2.2081 0x18dcf0): made in the editor - trigger icon shown, no glow,
	// no audio scale, no ring power-on circle
	bool _editorEnabled = false;
	// GameObject::setupPixelScale (2.2081 0x1c3300, GDPixelScale.inc): m_pixelScaleX / m_pixelScaleY of a pixel-art id
	ax::Vec2 gdPixelScale() const;
	void addCustomSprites(const nlohmann::json& j, ax::Sprite* parent, int parentZAccum = 0);
	static const std::type_info& vertexModSpriteType();   // (the vmod part sprite class, for the retained batcher)
	ax::Color32 applyColorChannel(ax::Sprite* sprite, float opacityMultiplier, SpriteColor *col, const SpriteColor* blendCol = nullptr);
	static ax::Color32 getChannelColor(SpriteColor* colorChannel, int depth = 0);

	void setOuterBounds(const ax::Rect& value) { _pOuterBounds = value; }

	// the live collision rect: _pOuterBounds shifted by the move offset
	ax::Rect getOuterBounds() { return physRect(ax::Rect(movedOrigin(_pOuterBounds.origin), _pOuterBounds.size)); }
	// Scale trigger 2067 (processTransformActions :440085): the box grows about its centre, along the world axes with a
	// centre object, else the object's own axes
	ax::Rect trScaledRect(ax::Rect r) const
	{
		if (_trScale.x == 1.f && _trScale.y == 1.f) return r;
		float fx = std::fabs(_trScale.x), fy = std::fabs(_trScale.y);
		if (!_trScaleWorld)
		{
			const float rot = std::fmod(std::fabs(_startRotation), 180.f);
			if (rot == 90.f) std::swap(fx, fy);
		}
		const ax::Vec2 c(r.origin.x + r.size.width * 0.5f, r.origin.y + r.size.height * 0.5f);
		r.size.width *= fx;
		r.size.height *= fy;
		r.origin = ax::Vec2(c.x - r.size.width * 0.5f, c.y - r.size.height * 0.5f);
		return r;
	}

	void setInnerBounds(const ax::Rect& value) { _pInnerBounds = value; }

	// a slope's solid region is a right triangle (half the box); see PlayerObject::collidedWithSlope
	bool isSlope() { return _isSlope; }
	// GameObject::getObjectRotation (2.2091 0x29e3f0): start + trigger turn; the auto-spin never enters it
	float gdRotation() { return (_hasRotateAnim || isRingObject()) ? _startRotation + _trRot : getRotation(); }
	// GameObject::isFacingDown (IDA :170986); flip Y is a negative scale here, not the sprite flag
	bool isFacingDown()
	{
		int rot = static_cast<int>(gdRotation());
		bool result;
		if (rot % 90 != 0)
			result = (unsigned)(rot - 91) <= 0xB2u || (unsigned)(rot + 269) <= 0xB2u;
		else
			result = (rot < 0 ? -rot : rot) == 180;
		return getScaleY() < 0.f ? !result : result;
	}
	// the level transform applied to a canonical slope (surface rising to +x, solid below); a level flip is a negative scale
	void slopeTriangle(ax::Vec2& a, ax::Vec2& b, ax::Vec2& c);  // a,b = surface ends (a=left); c = solid corner
	bool slopeSolidBelow();          // true = solid is below the surface (a FLOOR slope you stand on)
	// GD's own slope geometry (IDA :170491), on the GD rect:
	bool gdSlopeWallLeft() const { return (_slopeDirection >= 2 && _slopeDirection <= 4) || _slopeDirection == 6; }
	bool gdSlopeFloorTop() const { return _slopeDirection == 1 || _slopeDirection == 3 || _slopeDirection == 5 || _slopeDirection == 6; }
	float gdSlopeYPos(float x);              // GameObject::slopeYPos(float)
	float gdSlopeYPos(const ax::Rect& r);    // GameObject::slopeYPos(CCRect)
	float gdSlopeAngle();                    // GameObject::getSlopeAngle (radians)
	ax::Rect gdObjectRectScaled(float wScale, float hScale);   // GameObject::getObjectRect(w, h)
	float getSlopeAngle();           // signed radians of the surface (a -> b)

	GameObjectType getGameObjectType() { return _pObjectType; }
	const void* odTypeAddr() const { return &_pObjectType; }   // (prefetch: the hot-block line the type sits in)

	void setGameObjectType(GameObjectType value) { _pObjectType = value; }

	int getID() { return m_pId; }

	void setID(int id) { m_pId = id; }

	void setActive(bool active) { m_bActive = active; }

	bool isActive() { return m_bActive; }

	void triggerActivated(PlayerObject* player);
	void gdActivatedByPlayer(PlayerObject* player);   // EnhancedGameObject::activatedByPlayer
	void playRingScaleEffect();   // GD EffectGameObject::playTriggerEffect — the orb-sprite scale pop
	bool hasBeenActivatedByPlayer(PlayerObject* player);

	void update();
	void updateColors();   // (update()'s colour pass alone)

	void createAndAddParticle(const char* particle, int a3, int posType = 2);   // posType: 0 FREE, 1 RELATIVE, 2 GROUPED
	void applyClaimParticleColors();   // GameObject::claimParticle colour rules (:169146-169225)
	// +669 (m_particleUseObjectColor): setObjectColor re-tints the system on every main-colour change
	static bool particleUsesObjectColor(int id) { return id == 1583 || id == 1586 || id == 1700 || id == 1594 || id == 3027; }
	ax::Color32 finalMainColor();      // main channel colour + main HSV
	// ParticleGameObject 2065 (customObjectSetup :305981): key 145 particle string, 146 uniform colour, 211 quick start
	// (not ported); key 147 without 146: main / detail colours feed the system's uniform start / end colours
	void setupCustomParticle();
	void updateParticleObjectTransform();   // ParticleGameObject::applyParticleSettings / updateParticleAngle

	void removeFromGameLayer();
	
	static std::string getGlowFrame(int objectID);
	// Custom/object.json (parsed once)
	static const nlohmann::json& objectJson();
	// ObjectToolbox::intKeyToFrame (2.2091, GDObjectHitboxes.gen.inc): the frame GD creates the id with, ".png"
	// included; nullptr: createWithKey makes no object
	static const char* gdFrameForKey(int id);
	// the ids up to 1911 (2.1's objects): created with GD's frame before object.json's texture_name
	static bool hasClassicFrame(int id) { return id <= 1911 && gdFrameForKey(id); }
	// the frame (no ".png") an id is created with: GD's for a classic id, else object.json's texture_name, "" if unknown
	static std::string frameForId(int objectID);
	// GD's getObjectRect() hitbox of an id from m_width / m_height (customSetup's, or the frame's texture rect at the loaded quality),
	// m_spriteWidthScale / m_spriteHeightScale and m_customBoxOffset; radius = m_objectRadius (0: a box). false: no GD object for the id.
	static bool gdHitbox(int id, Hitbox& box, float& radius);

	// GameObject::isTrigger (IDA :173416): GD's rule for whether an id is a trigger (+1080)
	static bool isTrigger(int id);
	// isTrigger(id), or one of the objects GD's customSetup makes m_isInvisible in play (collision blocks, state
	// blocks, camera guide, keyframes) and 34 / 2065: created as invisible EffectGameObjects
	static bool isTriggerObject(int id);

	// per-sprite flattening (_flatChildren): prepareForBatch runs once at the first stream-in; reattach / detach follow it
	void prepareForBatch();
	void syncFlatChildren();
	// lazy transform: moves only mark the object; the matrices are rebuilt at the end of update() or by flushAllXform()
	bool _xformDirty = false;
	// (the parts were not re-glued while the object and every part were out of any layer: done when they are re-attached -
	// GameObject::flushXform / reattachFlatChildren)
	bool _partsStale = false;
	void markXformDirty();
	// (a parallel walk: each pool thread queues its objects here; GameObject::takeXformSink moves them to the frame's list)
	static inline thread_local std::vector<GameObject*>* s_xformSink = nullptr;
	static void takeXformSink(std::vector<GameObject*>& v);
	static void prewarmFrameChannels(class BaseGameLayer* bgl);
	// (queued for flushAllXform)
	void markOrFlushXform() { markXformDirty(); }
	void flushXform();
	static void flushAllXform();
	~GameObject() override;
	void reattachFlatChildren();            // (re)route+add each flattened child to its own per-sprite node
	void detachFlatChildrenFromNode();
};