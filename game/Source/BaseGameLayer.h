#pragma once
#include <set>
#include "OdPose.h"
#include <tuple>
#include <map>
#include <memory>
#include <cstdint>

#include <vector>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <span>

#include "PlayerObject.h"
#include "SpriteColor.h"
#include "GDRemap.h"
#include "GDKeyframe.h"
#include "GDHSV.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/ActionTween.h"
#include "axmol/2d/ActionManager.h"
#include "axmol/base/RefPtr.h"
#include "EffectManager.h"
#include "GameToolbox/conv.h"

class GameObject;
// BaseGameLayer::packGdZ (the object layer's sort key: GD z order | object z order). The object z gets 19 bits (+-262144) for 3D levels.
// The child z is not in this key (a flattened child carries it in its order of arrival, GameObject::applyFlatKey); childZAccum is ignored.
constexpr int gdPackKey(int gdZ, int zOrder, int childZAccum)
{
	(void)childZAccum;
	const int G = gdZ + 2048 < 0 ? 0 : (gdZ + 2048 > 4095 ? 4095 : gdZ + 2048);
	const int Z = zOrder + 262144 < 0 ? 0 : (zOrder + 262144 > 524287 ? 524287 : zOrder + 262144);
	return (G << 19) | Z;
}

class BaseGameLayer;
class GJGameLevel;

namespace ax 
{ 
	class SpriteBatchNode;
}

// layout: private members, public members, private functions, public functions

struct LevelSettings
{
	// GD keeps the level's and every start position's settings in one class (LevelSettingsObject); OpenDash in this and
	// StartPosSettings (GameObject.h). The first byte tells them apart for GD's LevelSettingsObject view
	uint8_t gdKind = 0;   // 0: LevelSettings, 1: StartPosSettings
	PlayerGamemode gamemode;
	bool mini, dual, twoPlayer, flipGravity;
	int speed;
	float songOffset;
	bool fadeIn = false, fadeOut = false;   // kA15 / kA16: music fades in at the level start / out on completion
	bool playerSqueeze = false;   // kA31 "Enable Player Squeeze" (on by default only for 2.2 levels)
	bool platformer = false;      // kA22 (+281)
	bool dynamicHeight = false;   // kA37 (+361) - with kA22, LevelSettingsObject::shouldUseYSection
	int spawnGroup = 0;           // kA36 (+352): GJBaseGameLayer::resetPlayer (:425029) spawns the player on this group's object
	int fontId = 0;   // kA18 level font (GameManager+716 -> getFontFile)
	int _groundID = 1, _bgID = 1;
	// LevelSettingsObject +340 (kA23) forces / +341 (kA24) disables the camera's x >= 15 clamp
	// (objectFromDict :196188-196195, GJBaseGameLayer::updateCamera :449614)
	bool camClampForce = false, camClampOff = false;
	// 2.2 compatibility switches (resetLevelVariables :462935): kA32 fix gravity bug, kA34 fix robot jump, kA39 fix radius
	// collision, kA40 enable 2.2 changes (forced for platformer and official level 22), kA42 reverse sync
	bool fixGravityBug = false, fixRobotJump = false, fixRadiusCollision = false, enable22Changes = false, freeRotation = false,
		 reverseSync = false;
	// kA45 (+367) "Decrease Boost Slide": resetPlayer (IDA :425077) writes player +2072 = it ^ 1 (platformer updateMove)
	bool decreaseBoostSlide = false;
	// kA27 m_allowMultiRotation (2.2091 LevelSettingsObject +0x1c8): off (every 2.1 level) -> only the newest rotate
	// command per target group turns it
	bool allowMultiRotation = false;
	// LevelSettingsObject::objectFromDict: kA63 m_mirrorMode (+0x152), kA29 m_rotateGameplay (+0x153), kA48
	// m_enableImpulseFix - read for GD's view; OpenDash's level start does not apply the first two yet
	bool mirror = false, rotateGameplay = false, enableImpulseFix = false;
};

struct GroupProperties
{
	enum GroupState { NOT_CHANGING, MAIN_DETAIL, MAIN_ONLY, DETAIL_ONLY };
	std::vector<GameObject*> _objects;
	// (lazy group combinations, see LazyCombo) the members a move node walks: _objects without the lazy ones. An entry
	// whose object went lazy since is skipped and dropped by the next compaction (_eagerStale counts them).
	std::vector<GameObject*> _eagerObjects;
	size_t _eagerStale = 0;
	float _alpha = 1.f;
	ax::Color32 _color;
	GroupState groupState = NOT_CHANGING;
	// Group pulse, gdclone-style (pulse.rs + color.rs apply_color_mods): every object lerps its live channel color toward _color by _pulseProgress
	// each frame; HSV pulses with no copied channel (_pulseUseHsv) shift each object's live color by _pulseHsv instead.
	float _pulseProgress = 0.f;
	bool _pulseUseHsv = false;
	GDHSV _pulseHsv;
	// object sleeping (PlayLayer::updateVisibility): bumped once a frame when _alpha changed or a pulse runs on the group
	uint32_t _odVer = 1;
	float _odAlpha = 1.f;
	uint64_t _odPulseSig = 0;   // (what its running pulses give the objects - scanSleepInputs bumps _odVer only when it changes)
	uint32_t _odPulseVer = 1;   // (bumped with _odVer for its pulses only, not its alpha - GameObject::gcolInputSig)
	// parallel move kernel (BaseGameLayer::runMoveOps): list versions (bumped by every change of _objects /
	// _eagerObjects), whether each list names an object twice, and the groups that share an object with this one
	uint32_t _objVer = 1, _eagerVer = 1;
	uint32_t _staticFor = 0;   // (groupHasStatic's answer, for this _objVer)
	bool _staticKnown = false, _hasStatic = false;
	uint32_t _dupObjFor = 0, _dupEagerFor = 0;
	std::vector<GameObject*> _extMembers;   // the members on the extended-collision list, in member order (for _objVer _extFor)
	uint32_t _extFor = ~0u;
	bool _dupObj = false, _dupEager = false;
	bool _hasLazyMember = false;   // a lazy-combination member is in it (buildLazyCombos)
	uint32_t _coFor = 0;
	std::vector<int> _coGroups;   // sorted
	void setAlpha(float a)
	{
		if (a != _alpha) { _odVer++; odwake::touch(8); }
		_alpha = a;
	}
};

// Object sleeping (PlayLayer::updateVisibility): a visible object whose per-frame processing would change nothing is
// skipped, decided from a compact record (HotObj) trusted only while not HOT_DIRTY; every outside change wakes it.
struct GroupCombo   // the objects that share one group list read the same group alphas / pulses
{
	std::vector<GroupProperties*> groups;
	uint32_t sig = 0;
	unsigned int frame = ~0u;
};
enum : uint32_t
{
	HOT_DIRTY = 1u << 0,     // woken: re-read everything from the object
	HOT_ASLEEP = 1u << 1,    // last processed as quiescent (sig / epoch below)
	HOT_GLOBALCH = 1u << 2,  // reads 1005-1007 / 1010 / the light BG (black parts, 1012, custom glow)
	HOT_TRIGGER = 1u << 3,
	HOT_STREAMED = 1u << 4,  // in the object layer (has a parent) at the last refresh
	HOT_UI = 1u << 5,        // a 3613 UI object (tested against the screen box, never skipped)
	HOT_MOVED = 1u << 6,     // only translated (gdMoveObject) since the last refresh: a sleeper just takes the new position
	HOT_ANIM = 1u << 7,      // a sleeper that still spins (auto-rotation) / plays a frame animation every frame
	HOT_FADE = 1u << 8,      // a sleeper whose only per-frame change is the default (-2) edge fade / enter latch: band light path
	HOT_FADE_RECT0 = 1u << 9,   // (its fade margin is 0: updateEdgeFade's rectFromObject ids)
	HOT_UIOFF = 1u << 10,    // a UI object out of the layer, outside the screen box: skipped until woken / moved
	HOT_UIHID = 1u << 11,    // a group-toggled-off UI object out of the layer: skipped until woken (a toggle)
	HOT_FADE_SETTLED = 1u << 12,   // a HOT_FADE sleeper with nothing latched, unscaled, fully faded in (inside: a plain sleeper)
	HOT_ENTER = 1u << 14,    // a sleeper inside an enter ramp with a coded enter effect: edge fade + pose re-assert + effect only
	HOT_TURNED = 1u << 13,   // (with HOT_MOVED) turned by the parallel move kernel: a sleeper also re-reads its rect size and
							 // sends the turn's node notifications (GameObject::flushRotation)
	HOT_POSEONLY = 1u << 15,   // (with HOT_DIRTY) every wake since the record was last clean came from a pose scope (odwake::
							   // PoseScope: a transform / area scale / turn / move - position, rotation, scale only): an asleep
							   // in-layer sleeper takes the pose light path (update() on the pool) instead of a full processing
	HOT_NOEDGE = 1u << 16,   // Don't Enter + Don't Fade (+890 / +891), nothing latched, not enter-scaled: the edge fade is 1 and the
							 // enter effect re-sets the real position wherever the camera is - "inside the edge ramps" holds anywhere
	HOT_REUPDATE = 1u << 17,   // a sleeper in the layer whose recolour left a sprite in black state 1 (GameObject::update: black the
							   // first time = 1, the next update() makes it 2): its next walk re-runs the recolour light path
							   // (update() alone) as if its colours had changed, instead of a full processing
};
// a direct "process it fully next time" (not through wakeObject): clears the pose-only mark
inline void hotDirtySelf(uint32_t& flags) { flags = (flags | HOT_DIRTY) & ~HOT_POSEONLY; }
struct HotObj
{
	GameObject* o = nullptr;
	float px = 0.f, py = 0.f, w = 0.f, h = 0.f;   // getRealPosition + gdObjectRectSize (inCameraRect)
	uint32_t flags = HOT_DIRTY;
	uint32_t epoch = 0;
	uint32_t chanSig = 0, comboSig = 0;
	SpriteColor* mainCh = nullptr;
	SpriteColor* secCh = nullptr;
	GroupCombo* combo = nullptr;
};

class BaseGameLayer : public ax::Layer, public ax::ActionTweenDelegate {
	friend struct CheckpointAccess;   // practice checkpoints (LevelCheckpoint.inl)
public:
	// A node of the level's moving world (GD's m_objectLayer and other camera-moved children): this whole layer moves as the camera, so its
	// children go in through here. A plain addChild on a PlayLayer is GD's: screen space (PlayLayer::addChild).
	void addWorldChild(ax::Node* child) { addWorldChild(child, child->getLocalZOrder()); }
	void addWorldChild(ax::Node* child, int localZOrder)
	{
		_addingWorld = true;
		addChild(child, localZOrder);
		_addingWorld = false;
	}
	bool _addingWorld = false;
	// GJGameState +0x184 m_playerStreakBlend (on at construction and every reset): the players' streaks additive
	// (PlayerObject::updateStreakBlend; the Options trigger's key 159 switches it)
	bool _playerStreakBlend = true;
	// GJBaseGameLayer::updateVisibility(float dt) (2.2081, virtual; PlayLayer's)
	virtual void updateVisibility(float dt) {}
	// the same for a node that adds to "its layer" without knowing which (PlayerObject's game layer, ...)
	static void addWorldChildTo(ax::Node* parent, ax::Node* child, int localZOrder)
	{
		if (auto layer = dynamic_cast<BaseGameLayer*>(parent)) layer->addWorldChild(child, localZOrder);
		else parent->addChild(child, localZOrder);
	}
	// order-of-arrival counter of objects joining _objectLayer (GameObject::_flatSeq)
	uint32_t _flatArrivalSeq = 0;
	// GD steps colour / pulse effects in GJEffectManager::updateEffects with the frame's modified delta AFTER the physics loop
	// (GJBaseGameLayer::update :470054); the effect actions live on their own action manager, stepped there (stepEffectActions)
	float _effectFrameDt = 0.f;
	// updateEffects' own delta (colour / pulse / opacity effects): _effectFrameDt once the game runs, the RAW (warped) frame
	// delta before it starts - GJBaseGameLayer::update (:469725-469733) still steps the effects through the start delay
	float _effectsDt = 0.f;
	std::vector<ax::RefPtr<ax::Action>> _effectActions;   // every action runEffectAction started (see there)
	ax::ActionManager* _effectAM = nullptr;               // (retains this layer while it holds actions: emptied on exit)
	void addEffectAction(ax::Action* a)
	{
		if (!_effectAM) _effectAM = new ax::ActionManager();
		_effectAM->addAction(a, this, false);
	}
	void runEffectAction(ax::Action* a)
	{
		// (practice checkpoints copy the running colour / opacity actions: GD's EffectManagerState CAState /
		// OpacityEffectAction lists. An entry only this list still holds has finished or been stopped.)
		if (_effectActions.size() >= 64)
			std::erase_if(_effectActions, [](const ax::RefPtr<ax::Action>& r) { return r->getReferenceCount() == 1; });
		_effectActions.push_back(ax::RefPtr<ax::Action>(a));
		addEffectAction(a);
		a->step(0.f);
	}
	void stepEffectActions(float dt) { if (_effectAM) _effectAM->update(dt); }
	void stopEffectAction(ax::Action* a) { if (_effectAM && a) _effectAM->removeAction(a); }
	void stopEffectActionByTag(int tag) { if (_effectAM) _effectAM->removeActionByTag(tag, this); }
	void stopAllEffectActions() { if (_effectAM) _effectAM->removeAllActionsFromTarget(this); }
	void cleanup() override
	{
		stopAllEffectActions();
		ax::Layer::cleanup();
	}
	~BaseGameLayer() override { AX_SAFE_RELEASE_NULL(_effectAM); }

	// PulseEffectAction (72 bytes, :472676-472760): a channel pulse is a live envelope that processColors re-applies on top of the base colours
	// every frame (a colour trigger / copy source moving under it shows through), not an action writing the channel.
	struct ChannelPulse
	{
		float fadeIn = 0.f, hold = 0.f, fadeOut = 0.f; // +4/+8/+12
		float elapsed = 0.f, value = 0.f;              // +16 (+68 offset is 0 for triggers), +24
		int target = 0;                                // +20 channel id
		int mode = 2;                                  // +32: 1 = HSV (key 48 set), 2 = RGB
		ax::Color32 rgb;                               // +28
		GDHSV hsv;                                     // +36..+49
		int copyId = 0;                                // +52 (key 50): HSV source channel; 0 = the target
		bool multHsv = false;                          // +58 (key 210): getMultipliedHSV while partial
	};
	std::vector<ChannelPulse> _channelPulses;
	static inline uint32_t _pulseEpoch = 1;   // (global: never reused by another level) (colorForPulseEffect's memo: bumped by processColors and by every new pulse)
	// GJEffectManager::runPulseEffect (:481838) for a channel target: key 86 (exclusive) erases the
	// target's running pulses; the new one is stepped by 0 at once.
	void runChannelPulse(const ChannelPulse& p, bool exclusive);
	// GROUP pulses: GJEffectManager +288 unordered_map<group, vector<PulseEffectAction>> - every pulse on a group runs at
	// once. +56 main only (key 65), +57 detail only (key 66).
	struct GroupPulse : ChannelPulse
	{
		bool mainOnly = false, detailOnly = false;
	};
	std::unordered_map<int, std::vector<GroupPulse>> _groupPulses;
	void runGroupPulse(const GroupPulse& p, bool exclusive);
	// GJEffectManager::colorForGroupID (:477436) folded over the object's groups in order (updateMainColor /
	// updateSecondaryColor :189258 / :189339): isMain = the main-colour pass of an object that has a main sprite.
	ax::Color32 colorForGroups(ax::Color32 col, const std::vector<int>& groups, bool isMain);
	// colorForGroups with the groups' pulse lists already looked up (GameObject::update: once per object, not per sprite)
	ax::Color32 colorForPulseLists(ax::Color32 col, const std::vector<GroupPulse>* const* lists, int n, bool isMain);
	bool anyGroupPulse(const std::vector<int>& groups) const;
	// GJEffectManager::updatePulseEffects (frame delta, after physics) + processColors (:478423, top of
	// updateVisibility): every channel's _active colour for this frame.
	void processColors(bool stepPulses);
	ax::Color32 activeColorForIndex(int id);
	ax::Color32 colorForPulseEffect(ax::Color32 base, const ChannelPulse& p);
protected:

	static AX_DLL BaseGameLayer* _instance;

	std::string _mainBatchNodeTexture = "GJ_GameSheet.png";
	std::string _main2BatchNodeTexture = "GJ_GameSheet02.png";

	// One SpriteBatchNode per gdclone "adjusted z-layer" bucket K in [kZLayerMin..kZLayerMax], per sheet (S1 = GJ_GameSheet at scene-z K*10, S2 = GJ_GameSheet02
	// at K*10+2); adjusted = base - ((blending ^ (base even)) ? 1 : 0) (gdclone src/render/object.rs:470-475). Index by (K - kZLayerMin).
	static constexpr int kZLayerMin = -4;
	static constexpr int kZLayerMax = 9;
	static constexpr int kZLayerCount = kZLayerMax - kZLayerMin + 1;  // 14 buckets (B4 blend .. T3 main)

	// gdclone flat global sort: one plain container Node holds every object sub-sprite, sorted by a packed int localZOrder =
	// packLocalZ(adjusted_z_layer, z_order, accumulated childZ); Axmol auto-batches consecutive same-sheet sprites.
	ax::Node* _objectLayer = nullptr;
	// GD's UI-object node (GJBaseGameLayer +0x3558, setupLayers): the 3613 UI trigger's objects at screen positions, not
	// moved by the camera. Here: a child of PlayLayer given the inverse camera transform, z just above the ground.
	ax::Node* _uiObjectLayer = nullptr;

	LevelSettings _levelSettings;
	// GameObject +0x36c (loadLevelSettings 0x23ad00): whether rotate triggers turn the object itself - types 0/21/25 only
	// with key 121, every object when kA41 is on. Positions orbit the centre either way.
	bool triggerSpins(const GameObject* o) const;
	int _prevSection, _nextSection;

	EffectManager* _effectManager;

public:

    std::vector<GameObject*> _allObjects;
	std::vector<std::vector<GameObject*>> _sectionObjects;

	// ---- Lazy group combinations (positions bit-identical to moving every object). An out-of-layer decoration whose groups only take
	// plain move deltas keeps its offset in the combination, outside sections and move lists; the visibility walk materializes it (materializeLazy).
	struct LazyCombo
	{
		std::vector<GameObject*> members;   // sorted by k0
		std::vector<float> k0;              // the member's section x at a zero offset (search key only)
		// per member (same order): sectionXAt's inputs (mode 0: a + off, 1: (a + off) + b, 2: ((a + off) - 15) + b), start position, whether lazy,
		// and for a fixed-size member the size its sleep record last held (the visibility pre-pass decides "off screen" from this alone)
		struct MInfo
		{
			float a = 0.f, b = 0.f, sx = 0.f, sy = 0.f, rw = 0.f, rh = 0.f;
			float rd = 0.f;      // (rigid: a side no rotation of its record's size exceeds)
			uint8_t mode = 0, lazy = 0, sized = 0, fixedSize = 0, live = 0;
			uint32_t seen = 0;   // (the last walk it was a candidate of)
			uint32_t logAt = 0;     // (rigid: the entries of the combination's log it has taken, absolute)
			int32_t cl = -1;        // (its LazyCluster)
			uint8_t skip = 0;       // (the cluster's last settle took it)
		};
		std::vector<MInfo> info;
		ax::Vec2 off{0.f, 0.f}, prevOff{0.f, 0.f}, firstOff{0.f, 0.f};
		// Rigid combinations (a group of the list is a plain Rotate trigger's target): a tick's turns and moves are log entries, replayed per
		// member on demand (replayRigid). The rigid estimate (real = M * start + t, kRigidSlack to spare) only answers "can it be near the view".
		struct LogOp { float c, s, cx, cy, deg, dx, dy; int tick; uint8_t flags; };   // 1 orbit, 2 spin, 4 move
		static constexpr float kRigidSlack = 8.f;
		static constexpr float kCellSlack = 1.f;   // (a cluster's "well inside the view": the rigid estimate's error is far below it)
		bool rigid = false, spins = false, logged = false, turned = false;
		std::vector<LogOp> log;
		uint32_t logStart = 0;   // (the absolute index of log[0])
		ax::Vec2 logBase{0.f, 0.f};
		double ma = 1.0, mb = 0.0, mc = 0.0, md = 1.0, tx = 0.0, ty = 0.0, deg = 0.0;
		uint32_t poseVer = 0;    // (bumped by every move / turn)
		uint32_t clBegin = 0, clEnd = 0;   // (its LazyClusters)
		void offAt(const MInfo& mi, float& ox, float& oy) const
		{
			if (!turned) { ox = off.x; oy = off.y; return; }
			const double X = mi.sx, Y = mi.sy;
			ox = (float)(ma * X + mb * Y + tx - X);
			oy = (float)(mc * X + md * Y + ty - Y);
		}
		uint32_t logEnd() const { return logStart + (uint32_t)log.size(); }
		int prevTick = -1;
		bool hasFirst = false;
		bool optimized = false;   // takes m_newPosOptimized (a decoration not promoted by optimizeMoveGroups)
		size_t lazyCount = 0;
	};
	std::vector<std::unique_ptr<LazyCombo>> _lazyCombos;
	// A spatial cell of a combination: while well inside the view (past both edge ramps), its members only take the rigid
	// estimate's pose; any wake, colour / group change or step towards the edge ends it.
	struct LazyCluster
	{
		struct SkipM { GameObject* o; float sx, sy, nx, ny, c0, s0; };   // start, node position, the turn it is drawn with at degAt
		LazyCombo* c = nullptr;
		float cx = 0.f, cy = 0.f, r = 0.f, mx = 0.f;   // the members' start positions: middle, radius; the largest |filing x - x|
		uint32_t first = 0, n = 0;                     // (_lazyClMembers[first .. first + n): members' indices in the combination)
		bool anim = false;                             // (animated members: never settled)
		bool noRamp = false;                           // (every member Don't Enter + Don't Fade: no edge ramp touches it - see PlayLayer's hold)
		volatile bool settled = false;
		bool interior = false, away = false;
		uint32_t skipWalk = 0, retryWalk = 0, epoch = 0, sig = 0, poseVer = 0, nSkip = 0;
		uint32_t caughtAt = 0;   // (the log end its skipped members last took - catchUpLazy)
		uint32_t settledWalk = 0;   // (the walk of its last successful settle)
		double degAt = 0.0;
		std::vector<SkipM> sm;
		std::vector<SpriteColor*> ch;
		GroupCombo* combo = nullptr;
		bool global = false;
	};
	std::vector<LazyCluster> _lazyClusters;
	std::vector<uint32_t> _lazyClMembers;
	uint32_t lazyClusterSig(const LazyCluster& cl) const;
	void poseLazyCluster(LazyCluster& cl);
	void trySettleLazyCluster(LazyCluster& cl);
	std::unordered_map<int, std::vector<std::pair<LazyCombo*, int>>> _groupLazyCombos;   // group -> (combination, filings)
	std::unordered_map<int, std::vector<std::pair<LazyCombo*, int>>> _groupLazyFollow;   // follow target -> (combination, entries)
	void followLazyCombos(int groupID, GroupProperties& group, float dx, float dy);
	bool _lazyOn = false, _lazyBuilt = false, _inGroupMove = false;
	bool _inFollowY = false;   // processFollowPlayerY's moves: no y-section re-file (GameObject::_frozenSecY)
	std::vector<GameObject*> _lazyRejoin;   // deactivated eager members: back to lazy after the walk
	// lazy members in the layer: they stay lazy - no per-tick moves, the walk
	// materializes them from the combination - and the walk deactivates them once they leave the walked sections
	std::vector<std::pair<LazyCombo*, uint32_t>> _lazyLive;
	uint32_t _lazyWalk = 0;
	// (the walk's full processing of a lazy member that it put in the layer)
	void markLazyLive(GameObject* m)
	{
		if (!m->_lazy || m->_lazyLive || !(m->getParent() || m->isActive())) return;
		auto* c = static_cast<LazyCombo*>(m->_lazyCombo);
		m->_lazyLive = true;
		c->info[m->_lazyIdx].live = 1;
		_lazyLive.push_back({c, m->_lazyIdx});
	}
	std::string _lazyNote = "lazy combos: not built";
	uint64_t _lazyStats[6] = {};            // combo moves, eager member moves, materializations, eagerizes, rejoins, bans
	void buildLazyCombos();
	void resetLazyCombos();               // resetLevel: every member lazy at offset 0 (they are all out of the layer)
	void materializeLazy(GameObject* o, bool count = true, bool wake = true);  // the exact pose (_startPosOffset & co) from its combination
	// (wake = false: the visibility pre-pass - the member is a candidate of this very walk, which consumes the HOT_MOVED; a wake
	// here would cost the next frame its no-change fast walk)
	void materializeAllLazy();
	void eagerizeLazy(GameObject* o);     // back into its section and the move lists
	void tryRejoinLazy(GameObject* o);
	void banLazy(GameObject* o);          // something else moved it: eager for good
	void fileInSection(GameObject* o);
	void unfileFromSection(GameObject* o);
	void compactEager(GroupProperties& g);
	// object sleeping: the hot records, each section's record indices (rebuilt when the section's list changed -
	// sectionChanged), the sleep epoch (a bump wakes everything), the frame's channel versions summary
	std::vector<HotObj> _hot;
	std::vector<std::vector<uint32_t>> _sectionHot;
	std::vector<uint8_t> _sectionHotDirty;
	uint32_t _sleepEpoch = 1;
	uint32_t _globalChanVer = 1;
	std::map<std::vector<GroupProperties*>, std::unique_ptr<GroupCombo>> _groupCombos;
	void sectionChanged(int i)
	{
		if (i < 0) return;
		if ((size_t)i >= _sectionHotDirty.size()) _sectionHotDirty.resize(i + 1, 1);
		_sectionHotDirty[i] = 1;
	}
	void wakeAll() { _sleepEpoch++; odwake::touch(9); }
	static void wakeObject(GameObject* o);   // (GameObject.cpp: o->_hotIdx)
	static void wakeMoved(GameObject* o);    // gdMoveObject: translated only
	uint32_t ensureHot(GameObject* o);
	// GD UI objects: this+2821 (filled by addUIObject) = _uiObjects. _groupParents = the parent-group dict at +611
	// (GJBaseGameLayer::getGroupParent :423296), fed by object key 274.
	std::vector<GameObject*> _uiObjects;
	std::map<int, GameObject*> _groupParents;
	std::unordered_map<int, SpriteColor, my_string_hash> _colorChannels, _originalColors;
	std::unordered_map<int, GroupProperties, my_string_hash> _groups;

	PlayerObject* _player1, *_player2;

	// Spawn triggers on PHYSICS ticks (spawnGroupTriggered :421704): a positive delay is queued and comes due at the top of a tick (dt summed in a
	// double from the tick AFTER queueing); the overshoot is carried. Remap (SpawnTriggerGameObject key 442): old group -> new group for the triggers it fires.
	using Remap = GDRemap;
	using RemapPtr = std::shared_ptr<const Remap>;
	// src = the Spawn trigger (1268) that queued it: GJEffectManager::spawnGroup stores the trigger's uniqueID with the
	// action, and a Stop of a group holding that trigger erases it (controlActionsForTrigger 0x25e3b0, case 0x4f4)
	struct PendingSpawn { int group; double delay; double elapsed; RemapPtr remap; GameObject* only = nullptr; bool ordered = false; GameObject* src = nullptr; bool paused = false; };
	std::vector<PendingSpawn> _pendingSpawns;
	// GJBaseGameLayer +2604: (remap key, group, trigger) spawned since the last clear. The trigger part is the spawning
	// trigger's uniqueID only while the level's "2.2 changes" are on (spawnGroup 0x21ab80 reads layer +0x887 = kA40)
	std::set<std::tuple<int, int, int>> _spawnedGroups;
	bool _enable22 = false;   // layer +0x887: kA40, forced on for platformer levels / official level 22 (resetLevelVariables)
	bool _platformerLevel = false;   // copy of _levelSettings.platformer for GameObject (canMultiActivate)
	void spawnGroup(int group, float delay, double carry, RemapPtr remap = nullptr, bool ordered = false, GameObject* src = nullptr);
	void spawnGroupNow(int group, double carry, RemapPtr remap = nullptr, bool ordered = false, GameObject* src = nullptr);
	void spawnOne(GameObject* trigger, double carry, const RemapPtr& remap);
	// spawnGroup / spawnObject (2.2081 0x21ab80 / 0x21b030, virtual as GD's): every spawn goes through them. remapKeys = GD's m_remapKeys;
	// our own callers hand their remap along (_spawnCarrier: the keys are that remap's gdKeys).
	virtual void spawnGroup(int group, bool ordered, double delay, const std::vector<int>& remapKeys, int triggerID, int controlID);
	virtual void spawnObject(GameObject* object, double delay, const std::vector<int>& remapKeys);
	RemapPtr _spawnCarrier;
	GameObject* _spawnCarrierSrc = nullptr;
	RemapPtr takeCarrier(const std::vector<int>& keys);
	GameObject* objectByUid(int gdUid);
	static const std::vector<int> kNoRemapKeys;
	// GJBaseGameLayer::generateSpawnRemap (2.2081 0x21dfb0): the remap tables - [0] none, then every Spawn trigger with
	// remaps in m_objects order (its m_remapKey = its table's index)
	std::vector<const std::vector<std::pair<int, int>>*> _remapTables;
	void generateSpawnRemap();
	// the remap a key vector stands for (applyRemap 0x21b1c0: the tables of the positive keys, in order; the last
	// element, -uid of the chain's root, is the spawn dedup key)
	RemapPtr remapFromKeys(const std::vector<int>& keys);
	void processPendingSpawns(double dtOverride = -1.0);   // (dtOverride: loadUpToPosition's 1/60 s steps)

	// ---- GD 2.2 trigger state (EffectGameObject.cpp "2.2 triggers") ----
	// GJEffectManager timers (startTimer :486742, updateTimers :482625) + their time events (runTimerTrigger :488084)
	struct TimerEvent { double target; int group; bool multi; RemapPtr remap; };
	struct TimerItem
	{
		double time = 0.0, target = 0.0;
		bool stopEnabled = false, running = false;
		float timeMod = 1.f;
		int group = 0;
		RemapPtr remap;
		std::vector<TimerEvent> events;
		double prev = 0.0;
	};
	std::unordered_map<int, TimerItem> _timers;
	std::unordered_map<int, int> _persistentItems;     // toggleItemPersistent (:479657)
	std::unordered_map<int, double> _persistentTimers;
	int _points = 0;                                   // GJBaseGameLayer +379 (points total)
	// 2.2091 GJBaseGameLayer +0x868 (Android +0x780): the level touched its points - set by addPoints and an Item Edit of the
	// points (activateItemEditTrigger), cleared in resetLevelVariables. The pause menu shows "Points: " only with it.
	bool _hasPoints = false;
	double timerValue(int item) const { auto it = _timers.find(item); return it == _timers.end() ? 0.0 : it->second.time; }
	void setTimerValue(int item, double v);
	void updateTimers(double dt);
	double getItemValue(int mode, int id);             // GJBaseGameLayer::getItemValue (:429183)
	// Event Link 3604 registry: (event, extraKey) -> listeners; fired at most once per tick per key (:462225). +0x588 entries (0x28 bytes,
	// activateEventTrigger 2.2081 0x232110): group, the 3604's uid (+0x39c) and control id (+0x698, key 534), +0xc paused (Pause trigger), the remap.
	struct EventListener { int group; RemapPtr remap; int uid = 0; int controlID = 0; bool paused = false; };
	// GJBaseGameLayer::controlEventLink (2.2091 0x33b030): every listener registered by trigger `uid` (controlID == -1) or with
	// control id `controlID`: mode 0 (Stop) erases it, 1 (Pause) pauses it, 2 (Resume) resumes it
	void controlEventLink(int uid, int controlID, int mode);
	std::map<std::pair<int, int>, std::vector<EventListener>> _eventListeners;
	std::map<std::pair<int, int>, int> _eventFiredTick;
	void gameEvent(int event, int extra1 = 0, int extra2 = 0);
	static int objectTypeToGameEvent(int type);   // GJBaseGameLayer::objectTypeToGameEvent (win 0x232560)
	// Collision blocks 1816 (block id = key 80; 10000/10001 = the players) + Collision triggers 1815
	std::unordered_map<int, std::vector<GameObject*>> _collisionBlocks;
	// +0x35e0: the extended-collision list (key 511 objects), walked after the sections. A section change swaps the LAST entry into its slot and
	// re-appends (updateObjectSection 0x227f50 -> removeObjectFromSection 0x226d60 + addToSection); refreshExtendedOrder replays it per tick.
	std::vector<GameObject*> _extendedObjects;
	// updateObjectSection 0x227f50: an object in the layer whose section changed is noted (+0x1030, +0x3ee); the next
	// preUpdateVisibility 0x236200 deactivates it when its new section is outside the walked range
	std::vector<GameObject*> _movedActive;
	void noteMovedActive(GameObject* o);
	// While _deferRefile is set gdMoveObject only notes the section an object ends in; flushDeferredRefile files each once
	// (processAreaMoves takes every area offset off and back each tick; nothing in between reads the section lists).
	bool _deferRefile = false;
	std::vector<GameObject*> _deferredRefile;
	void flushDeferredRefile();
	void refreshExtendedOrder(bool init = false);   // init: record the load-time sections, no reordering
	void extendedResection(GameObject* o);          // updateObjectSection for one extended object (moveObjects 0x22dd50)
	void extendedToBack(GameObject* o);             // (its re-filing: the list entry moved to the back)
	struct CollisionAct { int a, b; bool onExit, activate, multi; int group; bool was; RemapPtr remap; };
	std::vector<CollisionAct> _collisionActions;
	bool checkBlockCollision(int a, int b);
	// 2.2081 tick order: updateCollisionBlocks (0x2187d0 -> checkCollisionBlocks) measures every pair after the moves and BEFORE the player
	// update, firing ENTER edges; pairs it did not refresh are EXIT edges, fired by postCollisionCheck (0x25c2e0) after checkSpawnObjects.
	void measureCollisionActions();   // before the player update: measure + enter edges, exits queued
	void updateCollisionActions();    // after the position triggers: the queued exit edges
	std::vector<CollisionAct> _pendingCollisionExits;
	// Collision State Block 3640 (registerStateObject :442591 / processStateObjects :421383)
	struct StateObj { GameObject* obj; int lastTick; RemapPtr remap; };
	std::vector<StateObj> _stateObjects;
	void touchStateObject(GameObject* obj, const RemapPtr& remap);
	void processStateObjects();
	// Sequence 3607 per-(trigger, remap) state: step, last time
	std::map<std::pair<GameObject*, int>, std::pair<int, double>> _sequenceState;
	// GD's global LCG (fast_rand: state * 0x343FD + 0x269EC3, (state >> 16) & 0x7fff)
	uint32_t _rngState = 0;
	float rand01() { _rngState = _rngState * 0x343FDu + 0x269EC3u; return (float)((_rngState >> 16) & 0x7fff) / 32767.f; }
	// A separate generator for purely visual randomness (spawn-particle 3608): GD uses its own rand() there, so 3608 must not
	// touch _rngState (the fast_rand LCG of advanced-random 2068)
	uint32_t _fxRng = 0x2545F491u;
	float fxRand01() { _fxRng = _fxRng * 1664525u + 1013904223u; return (float)((_fxRng >> 8) & 0xFFFFFFu) / 16777216.f; }
	float _timeWarp = 1.f;                             // GJBaseGameLayer +720 (updateTimeWarp :415280)
	// +724, GJBaseGameLayer::applyTimeWarp (:416307): the warp GD put on the CCScheduler's time scale - every scheduled
	// update (actions, particles, this layer's frame delta) runs on warped time; physics un-warps it (updatePerfless)
	float _appliedWarp = 1.f;
	double _warpE = 0.0;   // m_warpE: the extra-update accumulator of a warp above 1 (PlayLayer::updateFrame)
	int _tickCount = 0;                                // physics ticks this attempt (event/state-block frame stamps)
	virtual double levelTime() const { return 0.0; }   // getItemValue mode 4 (PlayLayer: the play timer)
	virtual const std::vector<GameObject*>& levelObjects() { return _allObjects; }   // every level object, load order
	// Keyframe animations (3032 keys played by 3033, playKeyframeAnimation :451933): one command per keyframe group,
	// stepped every physics tick (updateEffects case 5 = gdkf::evalKfCommand); the pose DELTA goes to the target group.
	struct KfAct
	{
		std::shared_ptr<const gdkf::KfCommand> cmd;
		double elapsed = 0.0;
		float px = 0.f, py = 0.f;
		double prot = 0.0, psx = 1.0, psy = 1.0;
		int target = 0;
		std::vector<char> fired;
		RemapPtr remap;                          // the activation remap (the key spawns spawn the remapped groups)
		std::vector<int> owner;                  // the 3033's groups (Stop trigger)
		int doneStage = 0;                       // 1: ran out (one finishing pass), 2: erase
		bool stopped = false;                    // a Stop trigger hit it: one more step, then erase (+0x72)
		GameObject* moveRef = nullptr;           // command +0x1d8: tryGetMainObject(3033 key 71) at creation (the key-move frame)
	};
	std::vector<KfAct> _kfActs;
	std::map<int, std::vector<GameObject*>> _kfGroups;   // raw key 373 -> 3032 keys sorted by key 374 (load order ties)
	bool _kfBuilt = false;
	void addKeyframeAnimation(class EffectGameObject* t);
	void processKeyframes(float dt);
	// prepareMoveActions case 5 per keyframe command, before the transforms: the key turn becomes a temp rotation (target, target) in
	// _activeRotateActions, the key move goes into the target's move node (a turned one: _kfLocal, node +0xd1 = _blockedMoves), a scale change queues _kfXforms.
	void prepareKeyframes(float dt);
	void applyKeyframeLocalMoves();
	struct KfXform { size_t act; double sx, sy; };
	struct KfLocal { int target; GameObject* ref; float mx, my; };
	std::vector<KfXform> _kfXforms;
	std::vector<KfLocal> _kfLocal;
	std::unordered_set<int> _blockedMoves;   // move nodes holding a turned key move (+0xd1): never claimed
	struct MoveOp;
	// (the move ops' serial rotation: rotateGroupDelta with the parallel kernel's light sleep marks - see the .cpp)
	void rotateGroupDeltaLight(const std::vector<GameObject*>& objs, const MoveOp& op);
	// processRotationActions' write of one member (2.2091 0x334a25-0x334a6e): its new double position; the float delta
	// from the old one comes back in dx / dy (the bookkeeping moves it by that; the double is set after)
	static void rotateGdTurnPos(GameObject* o, float cx, float sx, float cenX, float cenY, float cmx, float cmy, double& nx,
								double& ny, float& dx, float& dy);
	static void setTurnedPosD(GameObject* o, double nx, double ny);
	// tryGetMainObject (:423396): group <= 0 -> null; else the parent-group dict entry (key 274, last claim wins in play), else the group's
	// single object when it holds exactly one, else null.
	GameObject* groupParent(int group);        // GJBaseGameLayer::getGroupParent   :423296
	GameObject* singleGroupObject(int group);  // GJBaseGameLayer::getSingleGroupObject :423244
	GameObject* tryGetMainObject(int group);   // GJBaseGameLayer::tryGetMainObject :423396
	// GJBaseGameLayer::optimizeMoveGroups (2.2081 0x230a20), once at level start: which decorations leave the
	// "optimized" move arrays for the static ones (GameObject::_staticMove)
	void optimizeMoveGroups(const std::vector<GameObject*>& objects);
	// GJBaseGameLayer::addRemapTargets (IDA :addRemapTargets): every group a spawn remap links to one in the set
	void addRemapTargets(std::set<int>& groups, const std::vector<GameObject*>& objects);
	unsigned int _moveStamp = 0;   // one per applied move node (the static arrays hold a promoted object once)
	// the follow triggers' target (1347 / 3016): tryGetMainObject, else the lowest-uniqueID member
	GameObject* groupAnchorObject(int group);
	// GJBaseGameLayer::tryGetObject (0x224590): the main object, else a RANDOM member of the group (fast_rand:
	// index (int)(count * r), r == 1 -> 0) - it draws from the same LCG as the random triggers
	GameObject* tryGetObject(int group);
	virtual int attemptCount() const { return 0; }     // getItemValue mode 5
	void resetTriggers22();                            // resetLevel
	// GD 2.2 area move (3006): one EnterEffectInstance per trigger (addAreaEffect :467746), processed every tick in
	// priority order; edit area move (3011) tweens its fields. f[] uses GD's field numbers (EnterEffectInstance::setValue).
	struct AreaFx
	{
		GameObject* trig = nullptr;
		std::shared_ptr<const GDRemap> remap;   // the spawn chain's remap at activation
		float f[28] = {};
		struct Tr { float from = 0.f, to = 0.f, dur = 0.f, el = 0.f; int type = 0; float rate = 0.f; bool on = false; } tr[28];
		int stamp = 0;                                  // +184, += 2 a tick (getEasedAreaValue's ease-side memory)
		std::unordered_map<GameObject*, int> easeSide;  // +196
		// m_paused / m_paused2 (+0xbc / +0xbd): a Trigger Control pause of the area trigger's group (controlAreaEffect
		// 2.2081 0x2279f0 command 1, resume 2 clears both); processAreaEffects skips a paused instance (:145274)
		bool paused = false, paused2 = false;
		// m_targetID / m_centerID / m_controlID (+0xac / +0xb0 / +0xe0): groups and control ID (key 534) as remapped at activation;
		// addAreaEffect (2.2081 0x227480) reloads the instance with the same trigger and these three, so two remaps run two instances.
		int targetID = 0, centerID = 0, controlID = 0;
	};
	std::vector<AreaFx> _areaFx;
	std::vector<GameObject*> _areaMoved;               // objects carrying an area offset from the last pass
	std::vector<GameObject*> _areaTurned;              // ... an area rotate / scale delta
	// (the reset of both lists runs on the pool when the pass that filled them saw no duplicate entry and no object whose
	// move / turn is order-sensitive or shared - GameObject::_areaStampM / _areaStampT = _areaGen at its push)
	uint32_t _areaGen = 1;
	bool _areaListsOk = false;
	std::vector<size_t> _areaMovedSer, _areaTurnedSer;   // (their entries reset on this thread: particle / lazy / UI objects)
	std::vector<GameObject*> _areaFaded;               // ... an area fade factor (per frame)
	float _varianceValues[2000] = {};                  // GJBaseGameLayer +2632: uniform [-1, 1] (init :462057)
	uint32_t _varRng = 0;                              // the variance tables' LCGs (qword_A9C810 / dword_A9BC28)
	uint32_t _objVarRng = 0;
	bool _varianceSeeded = false;
	void addAreaEffect(GameObject* trig);
	void triggerAreaEdit(GameObject* trig);
	void processAreaMoves(float dt);
	void processAreaFades(float frameDt);
	void stopAreaEffect(int effectID);   // controlAreaEffectWithID (:467943), area stop 3024
	// GD 2.2 advanced follow (3016; processAdvancedFollowActions :453627): the velocity lives on the OBJECT and outlasts
	// the trigger. GD's AdvancedFollowInstance layout; objectKey: -1 / -2 player 1 / 2, -3 the camera, else the centre group
	struct AdvFollowInst
	{
		GameObject* trig = nullptr;
		int group = 0, objectKey = 0, controlId = 0, otherObjectKey = 0, gameStateCounter = 0;
		bool finished = false, doStart = false, started = false, processed = false;
		std::shared_ptr<const GDRemap> remap;
	};
	void processAdvancedFollowAction(AdvFollowInst& instance, bool started, float dt);   // 2.2081 0x22f300
	// The position history a delayed Advanced Follow reads (getSavedPosition 2.2091 0x320820), saved at each step's end
	// once the clock passed the last save by 1000. The camera target (-3) is NOT ported: no delay there.
	uint32_t _savClock = 0, _savLast = 0;
	int _savCount = 0;
	static constexpr int kSavLen = 4096;   // GD sizes each ring from the delays; any length > the delay in ticks + 1 reads the same
	std::unordered_map<int, std::vector<ax::Vec2>> _savHist;
	void savePositionsAdvance(bool half);   // processCommands' clock step
	void savePositionsStep();               // the end-of-step save
	void savePositionsReset();
	void savePositionsPrepare();
	ax::Vec2 savedPositionAt(int id, float delay);   // GJBaseGameLayer::getSavedPosition
	// getFollowSpeedVal (2.2081 0x22e950): a start speed + direction (degrees clockwise from up), turned by a reference: the speed
	// reference group's object's travel, else the direction from the direction reference's object to the follower.
	ax::Vec2 getFollowSpeedVal(GameObject* object, int speedRef, int dirRef, float dir, float speed);
	// GJBaseGameLayer::triggerAdvancedFollowEditCommand (2.2081 0x22eac0): 3660 edits running Advanced Follows' physics,
	// 3661 re-targets them
	void triggerAdvancedFollowEditCommand(GameObject* trig);
	// GJBaseGameLayer::modifyGroupPhysics (2.2081 0x22ee00): the followers of the group that have a physics entry get
	// their velocity scaled (and pushed) by the edit (group = OpenDash's list, not GD's CCArray)
	void modifyGroupPhysics(GameObject* edit, const std::vector<GameObject*>& group);
	std::vector<AdvFollowInst> _advFollows;
	// GJBaseGameLayer::generateTargetGroups (2.2081 0x224f60): lone objects plus unit reps whose step moves their unit.
	// repUnit v < 0 = parent group -v, v > 0 = linked group v. Keyed like GD: (ignoreLinked + (ignoreParent+10)*10)*1e6 + group.
	struct TargetUnits { uint32_t ver = 0; bool any = false; std::vector<GameObject*> single, reps; std::vector<int> repUnit; std::vector<GameObject*> repGroupParent; };
	std::unordered_map<int, TargetUnits> _targetUnits;
	std::unordered_map<int, std::vector<GameObject*>> _linkedGroups;   // key 108 -> its objects (GD +0xfc0)
	const TargetUnits& targetUnits(int group, bool ignoreParent, bool ignoreLinked);
	const std::vector<GameObject*>* unitMembers(int v);
	// (processAreaMoves' pooled unit pass: whether a TargetUnits' units can be posed in parallel - no object in two units, no rep / group
	// parent in another unit, nothing order-sensitive or shared; re-checked when the lists' signature changes)
	struct UnitsPar { size_t sig = 0; bool ok = false; size_t total = 0; std::vector<size_t> effN; std::vector<std::vector<size_t>> serialIdx; };
	std::unordered_map<const TargetUnits*, UnitsPar> _unitsPar;
	const UnitsPar& unitsPar(const TargetUnits& u);
	// GD 2.2 "Dynamic Mode" move (397): source / dest resolved ONCE, everything else read off the trigger every tick.
	// Fields mirror the record (layer+1344, 60 bytes).
	struct DynMove
	{
		GameObject* trig = nullptr;   // the 901 trigger (duration / easing / easeRate / distance / target+centre groups)
		GameObject* src = nullptr;    // key 395's object, else the first object of key 51's group
		GameObject* dst = nullptr;    // key 71's object (null when aimed at a player)
		int dstPlayer = 0;            // key 138 -> 1, key 200 -> 2
		float elapsed = 0.f;          // record+32
		float prevEased = 0.f;        // record+36
		float lastEase = 0.f;         // record+40
		bool first = true;            // record+44: the firing tick takes no step and does not accumulate
		// controlDynamicCommand (IDA :421877) from a Stop trigger: +45 stopped (dropped on the next step), +46/+47 paused (Pause sets both: the next
		// step takes the inactive branch once and clears +47, later steps skip the record until Resume clears them)
		bool killed = false, paused = false, pauseEdge = false;
	};
	std::vector<DynMove> _dynMoves;
	void processDynamicMoves(float dt);
	// GD 2.2 "Dynamic Mode" ROTATE (triggerDynamicRotateCommand :443660): objects resolved once, the group re-aimed about
	// the key-71 centre EVERY tick (getRotateCommandAngleDelta / max(1, key 403)).
	struct DynRotate
	{
		GameObject* trig = nullptr;   // the 1346 trigger (duration / divisor / easing / target+centre groups)
		GameObject* a = nullptr;      // getRotateCommandTargets' A: the key-71 centre group's object, else key 51's
		GameObject* b = nullptr;      // ... B: the key-51 target group's object (the direction A->B)
		GameObject* c = nullptr;      // ... C: P1 (138) / P2 (200) / the key-401 group's object (A->C is the aim)
		GameObject* lim[4] = {nullptr, nullptr, nullptr, nullptr};   // keys 516-519: min x/y, max x/y (515-519)
		float elapsed = 0.f;          // record+32
		bool first = true;            // record+44: the firing tick takes no step
		bool killed = false, paused = false, pauseEdge = false;   // +45 / +46 / +47 (see DynMove)
		// record +0x54 / +0x58: the target and centre group ids as the trigger fired - after spawnObject's applyRemap
		// (2.2091 0x327166-0x32717e), read each tick (0x336f6a); the trigger's own ids are back to unremapped by then
		int target = 0, centre = 0;
	};
	std::vector<DynRotate> _dynRotates;
	void processDynamicRotates(float dt);
	struct AdvPhys { float vx = 0.f, vy = 0.f, dirX = 0.f, dirY = 0.f, steer = 0.f, angle = 0.f; int lastTick = 0, lockTick = -1; };
	std::unordered_map<GameObject*, AdvPhys> _advPhys;
	void addAdvancedFollow(GameObject* trig);
	// GD 2.2 "Spawn Particle" (3608): GJBaseGameLayer::spawnParticleTrigger (:431433 outer, :431315 inner)
	void spawnParticleTrigger(GameObject* trig);
	// Scale trigger 2067 (triggerTransformCommand :423422): about the centre group's main object, else each object in place; sx / sy = resolved
	// factors. el = GroupCommandObject2's eased clock (+0x1ac); skipFirst = +0x1b0 (the first step does not advance it).
	struct ScaleAct { GameObject* trig = nullptr; float el = 0.f; double pe = 0.0, kx = 1.0, ky = 1.0, sx = 1.0, sy = 1.0; bool onlyMove = false; bool centreFrame = false; bool skipFirst = true; int target = 0, centre = 0;
		bool lastPass = false; };   // lastPass: the +0x72 pass (finished or stopped)
	std::vector<ScaleAct> _scaleActs;
	void addScaleAction(GameObject* trig);
	void processScaleActions(float dt);
	void processAdvancedFollows();
	// Follow Player Y (1814): createPlayerFollowCommand appends a command per firing, live from the next tick for key 10 seconds (-1: for good);
	// processPlayerFollowActions (:427914) eases the group toward player 1's height `delay` ago + offset.
	struct FollowYCmd { GameObject* trig = nullptr; int startTick = 0; std::shared_ptr<const GDRemap> remap; };
	std::vector<FollowYCmd> _followYs;
	// PlayerObject::updateSpecial (:142088): player 1's y every 0.01 s of level time in a 200-entry ring
	float _yHist[200] = {};
	int _yHistCount = 0;
	float _yHistAcc = 0.f;
	void addFollowPlayerY(GameObject* trig);
	void processFollowPlayerY();
	void recordYHistory(float realDt);
	float playerOldY(float delay) const;
	// one instance's parameters this tick (transitions stepped by dt), its reference point and section window
	struct AreaCtx
	{
		float length, lengthVar, offset, offsetVar, offsetY, offsetYVar, modFront, modBack, deadzone;
		int dirType;
		bool inbound, twoDir;
		ax::Vec2 c;
		int x0, x1, y0, y1;
	};
	bool areaContext(AreaFx& fx, float dt, AreaCtx& out);
	static bool areaInWindow(const AreaCtx& a, ax::Vec2 p);
	float areaObjectValue(const AreaCtx& a, ax::Vec2 p, int varianceIndex, bool& flag);   // getAreaObjectValue
	void seedVariance();
	int varianceIndex(GameObject* o);
	float varianceAt(int vi, int j) const { const int k = vi + j; return k >= 0 && k < 2000 ? _varianceValues[k] : 0.f; }
	void resetAreaMoves();
	void gdMoveObject(GameObject* obj, float x, float y);   // GJBaseGameLayer::moveObject: offset + section re-file
	bool groupHasStatic(GroupProperties& g);   // GD m_staticGroups[g] non-empty (cached per list version)
	void refileSection(GameObject* obj, int section);       // (gdMoveObject's section change)
	void refileBatch(std::vector<GameObject*>& objs);       // many objects' pending section changes at once (same end state)
	// ---- the per-tick rotations and moves as one op list in GD's order (processMoveActions), run by runMoveOps: a run
	// of ops with distinct members runs on the OdPool with the serial float expressions.
	struct MoveOp
	{
		GroupProperties* group = nullptr;
		int groupID = 0;
		bool rot = false, move = false, lock = false;
		// a follow (processFollowActions): every entry of the list takes (x, y), whatever its type; lazyFollow = its lazy
		// members take it through _groupLazyFollow (and an eager member is in the group-move path)
		bool follow = false, lazyFollow = false;
		GameObject* centre = nullptr;
		ax::Vec2 cpos;            // the centre's position minus its area offset, (float) of the double (0x334759), taken once
		float deg = 0.f, c = 1.f, s = 0.f;   // deg = the spin; c / s = cosf / sinf of -(turnDeg in radians): the node transform
		float x = 0.f, y = 0.f, sx = 0.f, sy = 0.f;
		// processRotationActions with a centre (gdTurn): every member through rotateGdTurn - the turn (turnDeg, the merged
		// commands' sum, unlocked) about cpos, plus the claimed move (cmx, cmy) in the same write
		bool gdTurn = false;
		float turnDeg = 0.f, cmx = 0.f, cmy = 0.f;
	};
	std::vector<MoveOp> _moveOps;
	// processFollowActions: the follows go through runMoveOps as a run of ops; _followPend[g] == _followPendStamp = an op
	// not yet run moves group g (a follow whose followed object is in such a group runs them first - it reads its position)
	std::vector<uint32_t> _followPend;
	uint32_t _followPendStamp = 0;
	void stepFollowTriggers();   // GJBaseGameLayer::processFollowActions
	void runFollowOpSerial(const MoveOp& op);
	std::vector<GameObject*> _rotPendingList;   // turned by the kernel since the last flush (GameObject::_rotPending)
	void moveGroupMembers(int groupID, GroupProperties& group, float x, float y, float sx, float sy);
	void moveLazyCombos(int groupID, GroupProperties& group, float x, float y, float sx, float sy);
	void rotateLazyCombos(int groupID, GameObject* centre, const ax::Vec2& cpos, float c, float s, float deg, bool lock, float cmx = 0.f, float cmy = 0.f);
	void replayRigid(GameObject* o, LazyCombo& c, LazyCombo::MInfo& mi, bool defer = false);
	// a skipping cluster's member, the log so far: materializeLazy's own steps, its turn-list entry and wake left for the next one
	void catchUpLazy(GameObject* o, LazyCombo& c, LazyCombo::MInfo& mi);
	void trimRigidLog(LazyCombo& c);
	// (a walk on the pool: the members a materialization turned wait here, per thread, for _rotPendingList)
	static inline thread_local std::vector<GameObject*>* s_turnSink = nullptr;
	void runMoveOps();
	bool moveOpParallel(const MoveOp& op);
	const std::vector<GameObject*>& moveOpList(const MoveOp& op) const;
	const std::vector<int>& coGroups(GroupProperties& g);
	void flushPendingRotations();   // before a frame is drawn: the in-layer turned objects' notifications
	struct MoveCtx;
	void runMoveOpSerial(const MoveOp& op);
	void runMoveBatch(const std::vector<size_t>& batch);
	void moveObjectPar(GameObject* obj, float x, float y, MoveCtx& ctx);
	void turnObjectPar(const MoveOp& op, GameObject* obj, MoveCtx& ctx);
	void moveMemberPar(const MoveOp& op, GameObject* obj, MoveCtx& ctx);
	// Item counts (GJEffectManager::addCountToItem / countForItem) and the count actions (runCountTrigger: a 1611 acts
	// when the count later CROSSES its target). Reset per attempt.
	struct CountAct { GameObject* trigger; int last; };
	std::unordered_map<int, int> _itemCounts;
	std::vector<CountAct> _countActions;
	// On-death triggers (1812) registered this attempt; GJEffectManager::playerDied (:482265) runs each one not
	// stopped by a Stop trigger on its group: toggle (and, activating, spawn) its target group
	std::vector<GameObject*> _deathActions;
	int itemCount(int item) { auto it = _itemCounts.find(item); return it == _itemCounts.end() ? 0 : it->second; }
	// GJEffectManager +0x3f0 m_platformerProgress: the Progress trigger's (3663) value, 0..99; zeroed by resetEffects,
	// kept by checkpoints. PlayLayer::getCurrentPercent returns it for a platformer level.
	int _platformerProgress = 0;
	// GJBaseGameLayer +0x518: the Options trigger's respawn time (key 573 = 1 -> key 574 clamped to 1..10 s, -1 -> 0), the
	// least time destroyPlayer waits before the respawn. Never reset by a respawn
	float _respawnTime = 0.f;
	void setItemCount(int item, int count);
	// processTransformActions: the group's scale (nx, ny) <- (ox, oy). centreGroup >= 0 claims that (target, centre)
	// rotation and move node (-1 = no claim); kfRot / kfMove = a keyframe's own turn and move. Returns whether it claimed.
	bool transformGroup(int target, GameObject* centre, double nx, double ny, double ox, double oy, bool centreFrame, bool onlyMove,
						int centreGroup = -1, float kfRot = 0.f, ax::Vec2 kfMove = ax::Vec2(0.f, 0.f), bool moveBlocked = false,
						bool* kfMoveTaken = nullptr);
	// one transform command's member pose (processTransformActions' per-member part). processScaleActions batches the
	// tick's non-conflicting commands (_poseBatching) and poses them on the pool in command / member order (flushPoseJobs)
	struct PoseJob
	{
		const std::vector<GameObject*>* members = nullptr;
		float W[6] = {};
		float cx = 0.f, cy = 0.f, claimMoveX = 0.f, claimMoveY = 0.f, claimRotY = 0.f;
		bool onlyMove = false;
		const void* group = nullptr;
		uint32_t ver = 0;
		const GameObject* centre = nullptr;
		const std::vector<const GameObject*>* sorted = nullptr;   // (the members, pointer-sorted: the conflict test)
		const std::vector<size_t>* serialIdx = nullptr;           // (members posed on the main thread: runPoseChunks' serialAt)
	};
	void poseMember(GameObject* o, const PoseJob& j);
	std::vector<PoseJob> _poseJobs;
	bool _poseBatching = false;
	void flushPoseJobs();
	void admitPoseJob(const void* group, uint32_t ver, const GameObject* centre, size_t n, const std::vector<const GameObject*>* sorted);
	void pushPoseJob(const PoseJob& job);
	// (the batch's per-tick decision cache: kind 0 = a queued command - *flush = whether the queue goes first - 1 = a command
	// posed at once)
	void posePlanStep(const void* group, uint32_t ver, const void* centre, size_t n, int kind,
					  const std::vector<const GameObject*>* sorted = nullptr, bool* flush = nullptr);
	static inline uint32_t s_poseSerialGen = 0;
	uint32_t _poseSerial = ++s_poseSerialGen;   // (this layer's id for the pose caches: a new level's groups may reuse addresses)
	// a pose / area pass on the pool: fn(begin, end) over [0, n) in chunks, side effects merged in item order.
	// serialAt (ascending): items posed on this thread instead (they touch something shared)
	void runPoseChunks(size_t n, size_t grain, const std::function<void(size_t, size_t)>& fn, const std::vector<size_t>* serialAt = nullptr);
	// processMoveActions' tick: the move nodes claimed (node +0xd0) by a transform or a rotation with a centre
	std::unordered_set<int> _claimedMoves;
	void toggleGroup(int group, bool on);
	// GJEffectManager's group-enabled bitset (+644, isGroupEnabled :474852): every group starts enabled and
	// only toggleGroup writes it. Kept as the set of DISABLED groups. Reset per attempt.
	std::unordered_set<int> _disabledGroups;
	bool groupEnabled(int group) const { return !_disabledGroups.contains(group); }
	// Touch trigger 1595 only REGISTERS a TouchToggleAction; the toggle happens on the player's button (GJEffectManager::playerButton :482526).
	// Keys: 51 group, 81 hold mode, 82 type (0 toggle, 1 on, 2 off), 198 control (0 either, 1 P1, 2 P2), 89 dual mode.
	struct TouchAct { GameObject* trig; int group; bool hold; int type; int control; bool dual; RemapPtr remap; };
	std::vector<TouchAct> _touchActions;
	void playerButton(bool down, bool player1);
	// GD's light-BG glow colour (PlayLayer+11040): transformColor(ch1000, 0, S-0.2, V+0.2), refreshed
	// every frame (IDA :95845-95849); custom-glow objects (orbs 1330/1594, ice spikes, blades) use it.
	ax::Color32 _glowLightBG{255, 255, 255};

protected:
    virtual void initBatchNodes();
    virtual void addObject(GameObject* obj);
	virtual void fillColorChannel(std::span<std::string_view> colorString, int id);
public:
    AX_SYNTHESIZE(GJGameLevel*, _level, Level);

	// GJBaseGameLayer::init (2.2081 0x206f30, virtual): the game layer's own init, from PlayLayer::init (OpenDash sets the
	// layer up in PlayLayer::init itself: here the node's)
	bool init() override;
	// GJBaseGameLayer::update (2.2081 0x237850): the scheduled game update - GD's own class does the work (PlayLayer
	// does not override it), so OpenDash's layers implement updateGame and this stays the one entry
	void update(float dt) override;
	virtual void updateGame(float dt) {}
	bool _useReplay = false;   // m_useReplay (2.2081 +0x3190, PlayLayer::init's useReplay): GD's replay playback
	static int sectionForPos(float x);
	static BaseGameLayer* getInstance() {return _instance;}
	// Resolved sheet paths (getTextureString may add a -uhd/-hd suffix), so non-subclasses (GameObject)
	// can tell S1 from S2 by texture identity.
	const std::string& mainSheetPath() const { return _mainBatchNodeTexture; }
	const std::string& secondSheetPath() const { return _main2BatchNodeTexture; }

	// The single container every object sub-sprite is added to (flat global sort by packed localZOrder).
	ax::Node* objectLayer() const { return _objectLayer; }
	// the node an object's sprites go into: the UI node for a UI object (GD parentForZLayer(.., uiObject = 1))
	ax::Node* layerFor(const GameObject* o) const;

	// The object layer's sort key = GD's draw order (batch node z from parentForZLayer :168600, then object z, then
	// arrival): GD z order + 2048 (12 bits) | object z order + 262144 (19 bits).
	static constexpr int packGdZ(int gdZ, int zOrder, int childZAccum) { return gdPackKey(gdZ, zOrder, childZAccum); }
	static constexpr int gdZOfKey(int key) { return (key >> 19) - 2048; }
	// z order of GD's batch node for (z layer, blending, parent mode): parentForZLayer's table over setupLayers' batches. Mode
	// (GameObject::getParentMode :168337): 0 GJ_GameSheet, 1 GameSheet02, 2 text, 3 FireSheet, 4 no batch, 5 glow, 6 PixelSheet, 8 ParticleSheet.
	static int gdBatchZ(int zLayer, bool blending, int mode = 0);
	// GJBaseGameLayer +0x11a8 (2.2091; constructor 0): set by updateLayerCapacity for a mid-era capacity string; while set,
	// parentForZLayer (0x3152d0) puts every FireSheet and text sprite into the B1 batch of that sheet, whatever its layer
	bool _layerCapacityB1 = false;
	// GJBaseGameLayer::updateLayerCapacity (2.2091 0x312df0; PlayLayer::setupHasCompleted only): the +0x11a8 part. The
	// increaseAtlasCapacity calls are batch preallocation (no draw-order effect; OpenDash has no batch nodes).
	void updateLayerCapacity(std::string_view capacityString);
	// packGdZ from a (z layer, blending) pair: the GJ_GameSheet batch (mode 0) unless given
	static int packLocalZ(int baseZLayer, bool blending, int zOrder, int childZAccum, int mode = 0)
	{
		return packGdZ(gdBatchZ(baseZLayer, blending, mode), zOrder, childZAccum);
	}

	// Real-GD player stack INSIDE the object layer (GJBaseGameLayer::createPlayer :417931 and the particle / streak
	// setup): the GD z orders below. B batches end at -5, T1 starts at 120.
	static constexpr int kStreakLocalZ            = gdPackKey(-3, 0, 0);
	static constexpr int kRegularStreakLocalZ     = gdPackKey(-2, 0, 0);
	static constexpr int kTrailLocalZ             = gdPackKey(0, 0, 0);
	static constexpr int kObjParticleLocalZ       = gdPackKey(4, 0, 0);
	static constexpr int kShineBackLocalZ         = gdPackKey(5, 0, 0);
	static constexpr int kPlayerParticleLocalZ    = gdPackKey(39, 0, 0);
	static constexpr int kPlayerFx40LocalZ        = gdPackKey(40, 0, 0);
	static constexpr int kGhostCopyLocalZ         = gdPackKey(58, 0, 0);
	static constexpr int kPlayerLocalZ            = gdPackKey(59, 0, 0);
	static constexpr int kPlayerTopParticleLocalZ = gdPackKey(61, 0, 0);
	static constexpr int kDeathFxLocalZ           = gdPackKey(100, 0, 0);

	// Group-pulse progress driver: pulse tweens run on THIS layer (always running — trigger nodes
	// can stream out mid-pulse and their actions would pause) with key "gp_<groupID>".
	virtual void updateTweenAction(float value, std::string_view key) override;

	void processMoveActions(float dt);
	void tagLastMoveCommand(float lockModX, float lockModY, bool neverEnds, bool camX = false, bool camY = false);
	void tagLastCommandOwner(const std::vector<int>& triggerGroups);
	void runMoveCommand(float duration, ax::Point offsetPos, int easeType, float easeAmt, int groupID,
						bool followX = false, bool followY = false);
	void runRotateCommand(float duration, float totalDegrees, int easeType, float easeAmt, int groupID,
						  int centerGroupID, bool lockRotation);
	void runFollowCommand(float duration, int groupID, int followGroupID, float scaleX, float scaleY);
	void stopGroupActions(int groupID);
	void pauseGroupActions(int groupID, bool pause);   // Stop trigger 580 = 1 / 2
	void processMoveActionsStep(float dt);

	// MOVE trigger 901 "Dynamic Mode" (397, with Target 100 / Direction 394): no command - the group is re-aimed EVERY
	// tick (triggerDynamicMoveCommand :443330)
	void addDynamicMove(GameObject* trigger);
	// Silent move (key 544): GJBaseGameLayer::moveObjectsSilent (:427859) - the whole group JUMPS by (dx, dy),
	// no eased command, no per-tick node.
	void moveObjectsSilent(int groupID, float dx, float dy);

	// ROTATE trigger 1346 Target / Direction Mode: getRotateCommandTargets (:425164). A = key-71 centre object (else key
	// 51's), B = key 51's, C = P1 (138) / P2 (200, two-player only, else P1) / key 401's. Any may come back null.
	void getRotateCommandTargets(EffectGameObject* t, GameObject** a, GameObject** b, GameObject** c);
	// GJBaseGameLayer::getRotateCommandAngleDelta (:428078): turns the A->B ray onto A->C, plus key 402, in [-180, 180].
	// 0 when A/B/C do not all resolve (GD then keeps the authored 68/69 angle, which the caller must supply itself).
	float rotateCommandAngleDelta(EffectGameObject* t, GameObject* a, GameObject* b, GameObject* c);
	// Dynamic Mode (397 + 100|394, real duration): no command is created - the trigger is filed here and the
	// group is re-aimed EVERY tick (triggerDynamicRotateCommand :443660 -> processDynamicObjectActions(...,1,dt)).
	void addDynamicRotate(GameObject* trigger);
};
