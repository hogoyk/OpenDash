#include <chrono>
#include "OdPool.h"
#include <mutex>
#include "ODPrefetch.h"
#include "BaseGameLayer.h"
#include "ODEnv.h"
#include "GDShaderLayer.h"
#include <optional>
#include "EffectGameObject.h"
#include "GDObjectSetup.h"
#include "PlayLayer.h"
#include "OBB2D.h"
#include "GJGameLevel.h"
#include "GameToolbox/conv.h"
#include <cmath>
#include "GameToolbox/log.h"
#include "external/benchmark.h"
#include "external/json.hpp"
#include <functional>
#include <algorithm>

#include "GameToolbox/getTextureString.h"
#include "axmol/platform/FileUtils.h"
#include <axmol/2d/SpriteBatchNode.h>
#include <fmt/format.h>

USING_NS_AX;

// #define USE_MULTITHREADING
// std::mutex mylock;

BaseGameLayer* BaseGameLayer::_instance = nullptr;

// before an object's first move: where it stood (start position + offset so far), kept for the checkpoints
static inline void keepFirstPosition(GameObject* o)
{
	if (o->_unkbool) return;
	o->_firstPosition = o->_startPosition + o->_startPosOffset;
	o->_unkbool = true;
}

void BaseGameLayer::update(float dt)
{
	updateGame(dt);
}

bool BaseGameLayer::init()
{
	return ax::Node::init();
}

void BaseGameLayer::initBatchNodes()
{
	// One container for ALL object sprites: children sort by a packed-int localZOrder (packLocalZ, gdclone's flat global sort); sprites are
	// premultiplied, additive via the alpha-0 trick in GameObject::update. A glow sits one childZ step behind its owner.
	_objectLayer = GDRangeNode::create();   // (GDShaderLayer.h: z-range filtered passes for the ShaderLayer)
	if (GDRangeNode::batchTypes().empty())   // the classes Sprite::draw draws alone (no visit / draw override): batched
		GDRangeNode::batchTypes() = {&typeid(ax::Sprite), &typeid(GameObject), &typeid(EffectGameObject),
									 &GameObject::vertexModSpriteType()};   // (the rock-slope tiles' cut quads: a plain quad draw)
	_objectLayer->setName("_objectLayer");
	this->addWorldChild(_objectLayer, 0);
	_uiObjectLayer = ax::Node::create();
	_uiObjectLayer->setName("_uiObjectLayer");
	this->addWorldChild(_uiObjectLayer, 101);   // GD z 50 in the game layer: above the ground (OpenDash cameraFollow, 100)

	// Resolve the sheet paths (getTextureString may add a -uhd/-hd suffix)
	_mainBatchNodeTexture = GameToolbox::getTextureString(_mainBatchNodeTexture);
	_main2BatchNodeTexture = GameToolbox::getTextureString(_main2BatchNodeTexture);
}

ax::Node* BaseGameLayer::layerFor(const GameObject* o) const
{
	return o && o->_isUIObject && _uiObjectLayer ? _uiObjectLayer : _objectLayer;
}

int BaseGameLayer::gdBatchZ(int zl, bool blend, int mode)
{
	// parentForZLayer (a5 = 0) -> the setupLayers batch and its z order (addChild(m_objectLayer, batch, z)). Rows: B5 (<-4), B4 (<-2),
	// B3 (<0), B2 (<=1), B1 (<=3), layer 4 (one-up layer of a B1 sprite, blending only), T1 (5), T2 (<=7), T3 (<=9), T4 (10-11 / >11 blending).
	auto pick = [zl](int b5, int b4, int b3, int b2, int b1, int l4, int t1, int t2, int t3, int t4, int t4hi) {
		if (zl < -4) return b5;
		if (zl < -2) return b4;
		if (zl < 0) return b3;
		if (zl <= 1) return b2;
		if (zl <= 3) return b1;
		if (zl == 4) return l4;
		if (zl == 5) return t1;
		if (zl <= 7) return t2;
		if (zl <= 9) return t3;
		return zl > 11 ? t4hi : t4;
	};
	if (mode == 5)   // the glow batch of the layer (GJ_GameSheetGlow, blending)
	{
		if (zl < -4) return -1480;
		if (zl < -2) return -1180;
		if (zl < 0) return -880;
		if (zl <= 4) return zl <= 1 ? -580 : -280;
		if (zl == 5) return 120;
		if (zl <= 7) return 410;
		if (zl <= 9) return 710;
		return 1010;
	}
	// +0x11a8 (updateLayerCapacity): FireSheet and text sprites all go to their sheet's B1 batch (2.2091 parentForZLayer
	// 0x31582e / 0x315912 / 0x315cdf / 0x315d9b -> +0xbb8 z -120, +0xbc0 -140, +0xba8 -100, +0xbb0 -80)
	if ((mode == 2 || mode == 3) && _instance && _instance->_layerCapacityB1)
		return mode == 3 ? (blend ? -140 : -120) : (blend ? -80 : -100);
	if (mode == 2)   // text: GJBaseGameLayer::createTextLayers (2.2091 0x314df0) makes a normal + a blending batch per layer
		return blend ? pick(-1280, -980, -680, -380, -80, 300, 300, 600, 900, 1280, 1280)
					 : pick(-1300, -1000, -700, -400, -100, 280, 280, 580, 880, 1260, 1260);
	if (mode == 4)   // unbatched: the layer's CCNodeContainer
		return pick(-1260, -960, -660, -360, -60, 320, 320, 620, 920, 1300, 1300);
	if (blend)
	{
		switch (mode)
		{
		case 1: return pick(-1380, -1080, -780, -480, -180, -150, 200, 500, 800, 1140, 1180);   // GameSheet02
		case 3: return pick(-1340, -1040, -740, -440, -140, -110, 240, 540, 840, 1200, 1240);   // FireSheet
		case 6: return pick(-1420, -1120, -820, -520, -220, -190, 160, 460, 760, 1080, 1120);   // PixelSheet
		// ParticleSheet. Layer 4: 2.2091 returns +0xb78, which nothing creates (null). Unreachable: it needs a colour sprite, which no
		// ParticleSheet object has; the slot repeats the B1 batch (-226).
		case 8: return pick(-1432, -1132, -832, -532, -226, -226, 150, 450, 750, 1066, 1074);
		default: return pick(-1240, -940, -640, -340, -40, -10, 340, 640, 940, 1320, 1360);    // GJ_GameSheet
		}
	}
	// non-blending: no layer-4 batch (4 and 5 share T1's); T4 one batch
	switch (mode)
	{
	case 1: return zl == 4 ? -5 : pick(-1360, -1060, -760, -460, -160, 220, 220, 520, 820, 1160, 1160);
	case 3: return pick(-1320, -1020, -720, -420, -120, 260, 260, 560, 860, 1220, 1220);
	case 6: return pick(-1400, -1100, -800, -500, -200, 180, 180, 480, 780, 1100, 1100);
	case 8: return pick(-1430, -1130, -830, -530, -224, 154, 154, 454, 754, 1070, 1070);
	default: return pick(-1220, -920, -620, -320, -20, 360, 360, 660, 960, 1340, 1340);
	}
}

void BaseGameLayer::updateLayerCapacity(std::string_view s)
{
	// 2.2091 0x312df0: an empty string, or the "index,count,..." format (any ','), never touches +0x11a8
	if (s.empty() || s.find(',') != std::string_view::npos) return;
	// split on '_' (0xd2840): every token, empty ones included, except an empty one at the very end
	size_t count = 0;
	for (size_t start = 0;;)
	{
		const size_t pos = s.find('_', start);
		const size_t len = (pos == std::string_view::npos ? s.size() : pos) - start;
		if (len != 0 || start != s.size()) count++;
		if (pos == std::string_view::npos) break;
		start = pos + 1;
	}
	if (count < 16) return;   // < 4: nothing; 4-15: capacities only
	_layerCapacityB1 = true;   // 0x313135
	if (count >= 55) _layerCapacityB1 = false;   // 0x313453 cmp 0x37 -> 0x31345c
}

void BaseGameLayer::fillColorChannel(std::span<std::string_view> colorString, int id)
{
	// ColorAction::setupFromMap (IDA :480405-480499): 1/2/3 RGB, 4 player colour, 5 blending, 7 opacity
	// (applied only with key 8 > 0), 9 copy colour id
	SpriteColor col(ax::Color32(0, 0, 0, 255), 255.f, false);
	float opacity = 1.f;
	bool hasOpacity = false;
	for (size_t j = 0; j + 1 < colorString.size(); j += 2)
	{
		const std::string_view v = colorString[j + 1];
		switch (GameToolbox::stoi(colorString[j]))
		{
		case 1: col._color.r = static_cast<uint8_t>(GameToolbox::stof(v)); break;
		case 2: col._color.g = static_cast<uint8_t>(GameToolbox::stof(v)); break;
		case 3: col._color.b = static_cast<uint8_t>(GameToolbox::stof(v)); break;
		case 4: col._playerColor = GameToolbox::stoi(v); break;
		case 5: col._blending = GameToolbox::stof(v) != 0.f; break;
		case 7: opacity = GameToolbox::stof(v); break;
		case 8: hasOpacity = GameToolbox::stoi(v) > 0; break;
		case 9: col._copyingColorID = GameToolbox::stoi(v); break;
		case 17: col._copyOpacity = GameToolbox::stoi(v) != 0; break;
		default: break;
		}
	}
	if (hasOpacity) col._opacity = opacity * 255.f;
	col._nonPulsedColor = col._color;
	_colorChannels[id] = col;
}

const std::vector<int> BaseGameLayer::kNoRemapKeys;

void BaseGameLayer::generateSpawnRemap()
{
	_remapTables.assign(1, nullptr);
	for (GameObject* o : levelObjects())
	{
		if (!o || o->getID() != 1268) continue;
		auto* t = dynamic_cast<EffectGameObject*>(o);
		if (!t) continue;
		if (t->_remap.empty())
		{
			t->_gdRemapKey = 0;
			continue;
		}
		_remapTables.push_back(&t->_remap);
		t->_gdRemapKey = static_cast<int>(_remapTables.size()) - 1;
	}
}

BaseGameLayer::RemapPtr BaseGameLayer::remapFromKeys(const std::vector<int>& keys)
{
	if (keys.empty()) return nullptr;
	auto r = std::make_shared<Remap>();
	for (int k : keys)
		if (k > 0 && static_cast<size_t>(k) < _remapTables.size() && _remapTables[k]) r->maps.push_back(*_remapTables[k]);
	r->key = keys.back() < 0 ? -keys.back() : 0;
	r->gdKeys = keys;
	return r;
}

BaseGameLayer::RemapPtr BaseGameLayer::takeCarrier(const std::vector<int>& keys)
{
	RemapPtr r = std::move(_spawnCarrier);
	_spawnCarrier = nullptr;
	if (r && &r->gdKeys == &keys) return r;
	return remapFromKeys(keys);
}

// a GD uniqueID's object (OpenDash's _uniqueID + 1 = its index in the level's object list + 1)
GameObject* BaseGameLayer::objectByUid(int gdUid)
{
	const auto& objs = levelObjects();
	const size_t i = static_cast<size_t>(gdUid - 1);
	if (gdUid < 1 || i >= objs.size() || !objs[i] || objs[i]->_uniqueID != gdUid - 1) return nullptr;
	return objs[i];
}

void BaseGameLayer::spawnOne(GameObject* gameObj, double carry, const RemapPtr& remap)
{
	_spawnCarrier = remap;
	spawnObject(gameObj, carry, remap ? remap->gdKeys : kNoRemapKeys);
}

// GJBaseGameLayer::spawnObject (2.2081 0x21b030): delay = the overshoot the spawned trigger takes off its own delay
void BaseGameLayer::spawnObject(GameObject* gameObj, double carry, const std::vector<int>& remapKeys)
{
	const RemapPtr remap = takeCarrier(remapKeys);
	if (!gameObj) return;
	// GJBaseGameLayer::spawnObject (:456038): an object that is not an EffectGameObject (+1076 != 1) is ANIMATED by
	// the spawn (vfunc 752, triggerAnimation) - animate-on-trigger particle objects (2065) and animations fire so
	if (!gameObj->_isTrigger || gameObj->getID() == 2065)
	{
		if (gameObj->_toggledOn) gameObj->triggerAnimation();
		return;
	}
	auto* trigger = static_cast<EffectGameObject*>(gameObj);
	if (!trigger->_spawnTriggered) return;
	if (!trigger->_toggledOn) return;   // spawnObject skips an object whose group is off (:456038)
	trigger->_spawnCarry = carry;
	trigger->_activeRemap = remap;
	trigger->triggerActivated(0.f);
	trigger->_activeRemap = nullptr;
	trigger->_spawnCarry = 0.0;
}

void BaseGameLayer::spawnGroupNow(int group, double carry, RemapPtr remap, bool ordered, GameObject* src)
{
	if (!_groups.contains(group)) return;
	// GJBaseGameLayer::spawnGroup (IDA :443163): a group spawns at most once per (remap, player, group) until the spawned
	// set is cleared (:469484/:469486), so a zero-delay spawn loop stops. Remap key = the negated last remap element.
	const int remapKey = remap && !remap->empty() ? remap->key : 0;
	// (2.2081 0x21ab80: with the 2.2 changes on, the key also holds the spawning trigger's uniqueID, so two Spawn triggers
	// queueing the same group both fire it in one tick)
	const int trigKey = _enable22 && src ? src->_uniqueID + 1 : 0;
	if (!_spawnedGroups.insert({remapKey, group, trigKey}).second) return;
	// copy: a spawned trigger may itself change the group (toggles)
	const std::vector<GameObject*> objs = _groups[group]._objects;
	if (!ordered)
	{
		for (GameObject* gameObj : objs) spawnOne(gameObj, carry, remap);
		return;
	}
	// spawnObjectsInOrder (IDA :421726): sorted by TRUNCATED x (sortGroups :453213), the first spawnable
	// trigger at once, later ones queued (x - x0) / 311.580109 s after it, minus the overshoot that got here
	std::vector<GameObject*> order;
	for (GameObject* o : objs)
		if (o && o->_isTrigger && static_cast<EffectGameObject*>(o)->_spawnTriggered) order.push_back(o);
	std::stable_sort(order.begin(), order.end(), [](GameObject* a, GameObject* b) {
		return (int)a->getStartPositionX() < (int)b->getStartPositionX();
	});
	if (order.empty()) return;
	const float x0 = order.front()->getStartPositionX();
	bool first = true;
	for (GameObject* o : order)
	{
		const float secs = static_cast<float>(static_cast<double>((o->getStartPositionX() - x0) / 311.580109f) - carry);
		if (!first && secs > 0.f)
			_pendingSpawns.push_back({group, static_cast<double>(secs), 0.0, remap, o, false, src});
		else
			spawnOne(o, 0.0, remap);
		first = false;
	}
}

void BaseGameLayer::spawnGroup(int group, float delay, double carry, RemapPtr remap, bool ordered, GameObject* src)
{
	const float effDelay = delay - static_cast<float>(carry);
	const auto* trig = src && src->_isTrigger ? static_cast<EffectGameObject*>(src) : nullptr;
	_spawnCarrier = remap;
	_spawnCarrierSrc = src;
	spawnGroup(group, ordered, static_cast<double>(effDelay), remap ? remap->gdKeys : kNoRemapKeys,
			   src ? src->_uniqueID + 1 : 0, trig ? trig->pI(534) : 0);
}

// spawnGroup (2.2081 0x21ab80): a delay that is not positive spawns at once (overshoot -delay handed on), else it is queued
// (GJEffectManager::spawnGroup) with triggerID = the trigger's uid (Stop / Pause find spawns through it), controlID = m_controlID (key 534).
void BaseGameLayer::spawnGroup(int group, bool ordered, double delay, const std::vector<int>& remapKeys, int triggerID, int controlID)
{
	(void)controlID;
	const RemapPtr remap = takeCarrier(remapKeys);
	GameObject* src = _spawnCarrierSrc;
	_spawnCarrierSrc = nullptr;
	if (!src || src->_uniqueID + 1 != triggerID) src = objectByUid(triggerID);
	if (!(delay > 0.0))
	{
		spawnGroupNow(group, -delay, remap, ordered, src);
		return;
	}
	_pendingSpawns.push_back({group, delay, 0.0, remap, nullptr, ordered, src});
}

void BaseGameLayer::processPendingSpawns(double dtOverride)
{
	_spawnedGroups.clear();   // GJBaseGameLayer::update :469484, before updateSpawnTriggers...
	++_tickCount;
	// the tick's dt: 1/240 s, times a time warp below 1 (the substep covers warp/240 s)
	const double tickDt = dtOverride >= 0.0 ? dtOverride : static_cast<double>((1.f / 240.f) * (_timeWarp < 1.f ? _timeWarp : 1.f));
	if (!_pendingSpawns.empty())
	{
		struct Due { PendingSpawn p; double carry; };
		std::vector<Due> due;
		for (auto it = _pendingSpawns.begin(); it != _pendingSpawns.end();)
		{
			if (it->paused) { ++it; continue; }   // updateSpawnTriggers (0x261da0): a paused entry's timer stands
			it->elapsed += tickDt;
			if (!(it->elapsed < it->delay))
			{
				due.push_back({*it, it->elapsed - it->delay});
				it = _pendingSpawns.erase(it);
			}
			else
				++it;
		}
		for (const auto& d : due)
		{
			if (d.p.only) spawnOne(d.p.only, d.carry, d.p.remap);   // one member of an ordered spawn
			else spawnGroupNow(d.p.group, d.carry, d.p.remap, d.p.ordered, d.p.src);
		}
	}
	_spawnedGroups.clear();   // ...and after it (:469486)
	// GJEffectManager::updateTimers (IDA :482625), right after the spawn queue and before prepareMoveActions
	// (:469492): the tick's (time-warped) dt
	updateTimers(tickDt);
}

// Toggle trigger (1049). GJBaseGameLayer::toggleGroup (2.2081 0x223bc0): only a CHANGE of the group's enabled bit acts;
// each member counts it (+0x4c0: -1 per disabled group) and is disabled (+0x28e) while ANY of its groups is off.
void BaseGameLayer::toggleGroup(int group, bool on)
{
	group = std::clamp(group, 0, 9999);
	if (groupEnabled(group) == on) return;
	if (on) _disabledGroups.erase(group);
	else _disabledGroups.insert(group);
	auto it = _groups.find(group);
	if (it == _groups.end()) return;
	// (a group switched off leaves the layers in one pass per layer at the scope's end, not one memmove per member)
	std::optional<GDRangeNode::BulkRemove> bulk;
	if (!on) bulk.emplace();
	for (GameObject* o : it->second._objects)
	{
		o->_groupDisableCount += on ? 1 : -1;
		o->_toggledOn = o->_groupDisableCount >= 0;
		wakeObject(o);
		if (!o->_toggledOn) o->removeFromGameLayer();
	}
}

// GJEffectManager::playerButton (:482526): skipped if disabled (+0), dual and player 1's button (+28), or tied to
// the other player (+16); a release only reaches hold actions (+8). Hold 1 = on while held, 2 = on while released, 0 = flip; tap 0 = flip, 1 = on, 2 = off.
void BaseGameLayer::playerButton(bool down, bool player1)
{
	if (_touchActions.empty()) return;
	const auto actions = _touchActions;   // a spawned chain may register more touch actions
	for (const TouchAct& a : actions)
	{
		if (a.dual && player1) continue;
		if (a.control == 1 && !player1) continue;
		if (a.control == 2 && player1) continue;
		if (!down && !a.hold) continue;
		bool state;
		if (a.hold) state = a.type == 1 ? down : a.type == 2 ? !down : !groupEnabled(a.group);
		else state = a.type == 0 ? !groupEnabled(a.group) : a.type == 1;
		toggleGroup(a.group, state);
		if (state) spawnGroup(a.group, 0.f, 0.0, a.remap);
	}
}

// addCountToItem + updateCounters (collectedObject :459006): store the count, then run the item's count actions; a 1611 fires when the
// count CROSSES its target from the side it registered on; one-shot ones drop. Firing toggles/spawns the group.
void BaseGameLayer::setItemCount(int item, int count)
{
	// GJEffectManager::updateCountForItem (:487384): mirrored into the persistent map for a persistent item
	_itemCounts[item] = count;
	if (_persistentItems.contains(item)) _persistentItems[item] = count;
	for (size_t k = 0; k < _countActions.size();)
	{
		CountAct& a = _countActions[k];
		auto* t = static_cast<EffectGameObject*>(a.trigger);
		if (t->_itemID != item || a.last == count) { ++k; continue; }
		const int last = a.last, target = t->_itemTarget;
		a.last = count;
		const bool fire = last < target ? count >= target : (last > target && count <= target);
		if (!fire) { ++k; continue; }
		if (!t->_multiActivate) _countActions.erase(_countActions.begin() + k);
		else ++k;
		toggleGroup(t->_targetGroupId, t->_activateGroup);
		if (t->_activateGroup) spawnGroup(t->_targetGroupId, 0.f, 0.0);
	}
}

int BaseGameLayer::sectionForPos(float x)
{
	// GJBaseGameLayer's section index is int(x * 0.01f) with the FLOAT 0.01 (= 0.0099999998), so an exact multiple of 100
	// lands one section LOWER (11700 -> 116). It sets the slope walk order: keep it.
	if (!(x > 0.f)) return 0;
	const double s = static_cast<double>(x) * static_cast<double>(0.01f);
	return s >= 1.0e9 ? 1000000000 : static_cast<int>(s);
}

void BaseGameLayer::addObject(GameObject* obj)
{
}

uint64_t g_odMovedObjects = 0, g_odSectionMoves = 0;   // (perf log)
uint64_t g_odDbg[8] = {};
double g_odMoveMs[8] = {};
uint64_t g_odBreak[8] = {};   // (perf log: why a parallel batch ended - same group, co-group, centre moved; same group: mm, rm, mr, rr)
static inline double odMsNow() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
// (perf log, processMoveActions phases: keyframe prepare, transforms, keyframes, follows, area effects, final refile)
double g_odMvMs[16] = {};
// (perf log counts: transformGroup calls / members / pooled calls, area fx run / list entries / in window / reset moved /
// reset turned / unit members)
uint64_t g_odMvN[48] = {};
static const bool s_mvPerf = odGetenv("OPENDASH_PERFLOG") != nullptr;
struct MvLap
{
	double* acc;
	double t;
	explicit MvLap(double* a) : acc(s_mvPerf ? a : nullptr), t(s_mvPerf ? odMsNow() : 0.0) {}
	~MvLap() { if (acc) *acc += odMsNow() - t; }
};

// A move loop's iterations are independent and each one is a cache miss on the object's hot block and its sleep record
// (_hot[_hotIdx]): fetch both a few objects ahead (no effect on the result - just the memory latency hidden).
static inline void prefetchMoveAhead(const std::vector<GameObject*>& objs, size_t i, const std::vector<HotObj>& hot)
{
	constexpr size_t kFar = 16, kNear = 6;
	if (i + kFar < objs.size() && objs[i + kFar])   // (a list may hold null entries: skipped)
	{
		const char* p = reinterpret_cast<const char*>(&objs[i + kFar]->_hotIdx);
		OD_PREFETCH(p);
		OD_PREFETCH(p + 64);
		OD_PREFETCH(p + 128);
	}
	if (i + kNear < objs.size() && objs[i + kNear])
	{
		const uint32_t h = objs[i + kNear]->_hotIdx;   // (its block was fetched kFar - kNear iterations ago)
		if (h < hot.size()) OD_PREFETCH(&hot[h]);
	}
}

// (a parallel transformGroup: gdMoveObject's shared lists - the deferred refile list, noteMovedActive, the move count - go
// into the pool thread's sink, merged in member order afterwards)
namespace
{
	struct MoveSink
	{
		std::vector<GameObject*> pend, noted;
		uint64_t moved = 0;
	};
	thread_local MoveSink* t_moveSink = nullptr;
	// (BaseGameLayer::runPoseChunks: one chunk's deferred side effects, merged in chunk order)
	struct PoseChunk
	{
		MoveSink sink;
		std::vector<std::pair<ax::Node*, int>> notices;
		std::vector<GameObject*> xform;
		std::vector<GameObject*> areaMoved, areaTurned;   // (processAreaMoves' list pushes)
		std::vector<size_t> areaMovedSer, areaTurnedSer;   // (their entries to reset on the main thread, chunk-relative)
		std::vector<GameObject*> extMoved;                 // (extendedResection's moves to the back of _extendedObjects)
		bool areaBad = false;                              // (a pushed object makes the next area reset serial)
	};
	thread_local PoseChunk* t_poseChunk = nullptr;
}

void BaseGameLayer::gdMoveObject(GameObject* obj, float x, float y)
{
	MoveSink* sink = t_moveSink;
	if (sink) sink->moved++;
	else
	{
		g_odMovedObjects++;
		if (obj->getParent()) g_odDbg[3]++;
		if (obj->_lazyCombo) g_odDbg[4]++;
	}
	if (!_inFollowY) obj->_frozenSecY = -1;   // moveObjects' updateObjectSection files it where it is now
	// (lazy combinations: only the group-move path may move a member; anything else makes it an ordinary object for good)
	if (obj->_lazyCombo && !obj->_lazyBanned)
	{
		if (!_inGroupMove || obj->_lazy) banLazy(obj);
		else _lazyStats[1]++;
	}
	if (obj->_hotIdx < _hot.size())   // (wakeMoved, inline)
	{
		HotObj& h = _hot[obj->_hotIdx];
		if (h.o == obj) { h.flags |= HOT_MOVED; odwake::touch(4); }
	}
	if (obj->_prevPosTick != GameObject::s_physTick)   // GD m_lastPosition: the pose before this tick's first move
	{
		obj->_prevPosOffset = obj->_startPosOffset;
		obj->_prevPosTick = GameObject::s_physTick;
	}
	keepFirstPosition(obj);

	obj->addPosOffset(x, y);   // (GD: the double position, +0x3b8 / +0x3c0)
	if (x != 0)
	{

		// A 3613 UI object is in no section (_section == -1) and GD never re-files it: a MOVE trigger still shifts it (the delta lands in
		// _startPosOffset) but the re-bucketing below would index _sectionObjects[-1].
		if (obj->_isUIObject)
			return;

		if (_deferRefile && !obj->getParent())
		{
			// (out of the layer: no noteMovedActive to feed, so the section is worked out once, from where it ends -
			// flushDeferredRefile; the moves in between need none of it)
			if (!obj->_sectPending)
			{
				obj->_sectPending = true;
				obj->_pendSection = obj->_section;
				(sink ? sink->pend : _deferredRefile).push_back(obj);
			}
			if (obj->_inExtendedList) extendedResection(obj);
			return;
		}
		auto section = BaseGameLayer::sectionForPos(obj->gdSectionXFast());
		section = section - 1 < 0 ? 0 : section - 1;
		if (_deferRefile)
		{
			if ((obj->_sectPending ? obj->_pendSection : obj->_section) != section)
			{
				if (!sink) g_odSectionMoves++;
				if (!obj->_sectPending)
				{
					obj->_sectPending = true;
					(sink ? sink->pend : _deferredRefile).push_back(obj);
				}
				obj->_pendSection = section;
				if (sink) sink->noted.push_back(obj);
				else noteMovedActive(obj);   // (refileSection notes it on every change, also one undone later in the tick)
			}
		}
		else if (obj->_section != section)
		{
			g_odSectionMoves++;
			refileSection(obj, section);
		}
	}
	if (obj->_inExtendedList) extendedResection(obj);   // moveObjects 0x22dd50: updateObjectSection after each object's move
}

void BaseGameLayer::runPoseChunks(size_t n, size_t grain, const std::function<void(size_t, size_t)>& fn, const std::vector<size_t>* serialAt)
{
	if (n == 0) return;
	// the items in order: runs of up to `grain` on the pool, and the items at serialAt (ascending) one by one on this thread when the merge
	// reaches them; every side effect still lands in item order
	struct Ent { size_t b, e; bool serial; };
	static std::vector<Ent> ents;
	static std::vector<size_t> parIdx;
	ents.clear();
	parIdx.clear();
	size_t si = 0;
	for (size_t i = 0; i < n;)
	{
		while (serialAt && si < serialAt->size() && (*serialAt)[si] < i) si++;
		if (serialAt && si < serialAt->size() && (*serialAt)[si] == i)
		{
			ents.push_back({i, i + 1, true});
			i++;
			continue;
		}
		size_t j = std::min(n, i + grain);
		if (serialAt && si < serialAt->size() && (*serialAt)[si] < j) j = (*serialAt)[si];
		parIdx.push_back(ents.size());
		ents.push_back({i, j, false});
		i = j;
	}
	static std::vector<PoseChunk> chunks;
	if (chunks.size() < ents.size()) chunks.resize(ents.size());
	OdPool::get().run(parIdx.size(), 1, [&](size_t c0, size_t c1) {
		odwake::PoseScope pose_;   // (thread-local: a pool thread's wakes are pose-only too)
		for (size_t pi = c0; pi < c1; pi++)
		{
			const size_t ei = parIdx[pi];
			PoseChunk& ch = chunks[ei];
			t_moveSink = &ch.sink;
			OdNotifyDefer::tl = &ch.notices;
			GameObject::s_xformSink = &ch.xform;
			t_poseChunk = &ch;
			fn(ents[ei].b, ents[ei].e);
			t_moveSink = nullptr;
			OdNotifyDefer::tl = nullptr;
			GameObject::s_xformSink = nullptr;
			t_poseChunk = nullptr;
		}
	});
	for (size_t ei = 0; ei < ents.size(); ei++)
	{
		if (ents[ei].serial)
		{
			g_odMvN[39]++;
			fn(ents[ei].b, ents[ei].e);   // (direct: no sinks)
			continue;
		}
		PoseChunk& ch = chunks[ei];
		g_odMovedObjects += ch.sink.moved;
		ch.sink.moved = 0;
		_deferredRefile.insert(_deferredRefile.end(), ch.sink.pend.begin(), ch.sink.pend.end());
		ch.sink.pend.clear();
		for (GameObject* o : ch.sink.noted) noteMovedActive(o);
		ch.sink.noted.clear();
		if (OdNotifyDefer::replay) OdNotifyDefer::replay(ch.notices);
		else
		{
			for (auto& [node, kind] : ch.notices) node->odNotify(kind);
			ch.notices.clear();
		}
		GameObject::takeXformSink(ch.xform);
		for (GameObject* o : ch.extMoved) extendedToBack(o);
		ch.extMoved.clear();
		const size_t bm = _areaMoved.size(), bt = _areaTurned.size();
		_areaMoved.insert(_areaMoved.end(), ch.areaMoved.begin(), ch.areaMoved.end());
		ch.areaMoved.clear();
		_areaTurned.insert(_areaTurned.end(), ch.areaTurned.begin(), ch.areaTurned.end());
		ch.areaTurned.clear();
		for (size_t k : ch.areaMovedSer) _areaMovedSer.push_back(bm + k);
		ch.areaMovedSer.clear();
		for (size_t k : ch.areaTurnedSer) _areaTurnedSer.push_back(bt + k);
		ch.areaTurnedSer.clear();
		if (ch.areaBad) _areaListsOk = false;
		ch.areaBad = false;
	}
}

void BaseGameLayer::flushDeferredRefile()
{
	_deferRefile = false;
	static std::vector<GameObject*> refile;
	refile.clear();
	auto finalSection = [](GameObject* o) {
		int section = BaseGameLayer::sectionForPos(o->gdSectionXFast());
		o->_pendSection = section - 1 < 0 ? 0 : section - 1;
	};
	if (_deferredRefile.size() >= 512 && OdPool::get().threads() > 1)
		OdPool::get().run(_deferredRefile.size(), 256, [&](size_t b0, size_t e0) { for (size_t i = b0; i < e0; i++) finalSection(_deferredRefile[i]); });
	else
		for (GameObject* o : _deferredRefile) finalSection(o);
	for (GameObject* o : _deferredRefile)
	{
		if (o->_pendSection != o->_section) refile.push_back(o);
		else o->_sectPending = false;
	}
	_deferredRefile.clear();
	if (refile.size() < 8)
		for (GameObject* o : refile)
		{
			o->_sectPending = false;
			refileSection(o, o->_pendSection);
		}
	else
		refileBatch(refile);
}

void BaseGameLayer::refileSection(GameObject* obj, int section)
{
	{
		{
			// GD walks a section in uniqueID order, moved objects included (reorderObjectSection): a STABLE removal, and the
			// object goes in at its uid's place, not at the end.
			const int src = obj->_section;
			auto vec = &this->_sectionObjects[src];
			// object sleeping: the section's compact index (_sectionHot) gets the same erase / insert while it is in step
			auto hotInStep = [&](int i) {
				return i >= 0 && (size_t)i < _sectionHot.size() && (size_t)i < _sectionHotDirty.size() && !_sectionHotDirty[i] &&
					   _sectionHot[i].size() == _sectionObjects[i].size();
			};
			bool srcHot = hotInStep(src);
			// (a section is kept in uid order, so find the object by binary search; the linear remove stays as the
			// fallback should a list ever be out of order)
			auto it = std::lower_bound(vec->begin(), vec->end(), obj,
									   [](GameObject* a, GameObject* b) { return a->_uniqueID < b->_uniqueID; });
			while (it != vec->end() && *it != obj && (*it)->_uniqueID == obj->_uniqueID) ++it;
			if (it != vec->end() && *it == obj)
			{
				if (srcHot) _sectionHot[src].erase(_sectionHot[src].begin() + (it - vec->begin()));
				vec->erase(it);
			}
			else
			{
				vec->erase(std::remove(vec->begin(), vec->end(), obj), vec->end());
				srcHot = false;
			}
			if (!srcHot) sectionChanged(src);
			if (section >= static_cast<int>(_sectionObjects.size())) _sectionObjects.resize(section + 1);
			auto& dst = this->_sectionObjects[section];
			const bool dstHot = hotInStep(section);
			auto at = std::lower_bound(dst.begin(), dst.end(), obj,
									   [](GameObject* a, GameObject* b) { return a->_uniqueID < b->_uniqueID; });
			const size_t ai = at - dst.begin();
			dst.insert(at, obj);
			if (dstHot) _sectionHot[section].insert(_sectionHot[section].begin() + ai, ensureHot(obj));
			else sectionChanged(section);
			obj->_section = section;
			noteMovedActive(obj);
		}
	}
}

void BaseGameLayer::noteMovedActive(GameObject* o)
{
	if (o->_inMovedActive || !o->getParent()) return;
	o->_inMovedActive = true;
	_movedActive.push_back(o);
}

void BaseGameLayer::moveLazyCombos(int groupID, GroupProperties& group, float x, float y, float sx, float sy)
{
	if (!_lazyOn) return;
	// the lazy members: one set of adds per combination, in the same order and the same float expressions as
	// gdMoveObject (m_lastPosition before the tick's first move, the first position, y then x)
	if (auto cit = _groupLazyCombos.find(groupID); cit != _groupLazyCombos.end())
		for (const auto& [c, filings] : cit->second)
		{
			const float dx = c->optimized ? x : sx, dy = c->optimized ? y : sy;
			if (dx == 0 && dy == 0) continue;
			for (int k = 0; k < filings; k++)
			{
				if (c->prevTick != GameObject::s_physTick)
				{
					c->prevOff = c->off;
					c->prevTick = GameObject::s_physTick;
				}
				if (!c->hasFirst)
				{
					c->firstOff = c->off;
					c->hasFirst = true;
				}
				if (dy != 0) c->off.y += dy;
				if (dx != 0) c->off.x += dx;
				c->poseVer++;
				if (c->turned)
				{
					c->tx += (double)dx;
					c->ty += (double)dy;
				}
				if (c->logged)
				{
					c->log.push_back({0.f, 0.f, 0.f, 0.f, 0.f, dx, dy, GameObject::s_physTick, 4});
					if (c->log.size() >= 1u << 17) trimRigidLog(*c);
				}
				_lazyStats[0]++;
			}
		}
	if (group._eagerStale > 64 && group._eagerStale * 4 > group._eagerObjects.size()) compactEager(group);
}

// a follow's step for the lazy members of its target: per combination, as many adds as each member has entries in the list
// (gdMoveObject's expressions, the same order as for a move)
void BaseGameLayer::followLazyCombos(int groupID, GroupProperties& group, float dx, float dy)
{
	if (!_lazyOn) return;
	if (auto cit = _groupLazyFollow.find(groupID); cit != _groupLazyFollow.end())
		for (const auto& [c, entries] : cit->second)
			for (int k = 0; k < entries; k++)
			{
				if (c->prevTick != GameObject::s_physTick)
				{
					c->prevOff = c->off;
					c->prevTick = GameObject::s_physTick;
				}
				if (!c->hasFirst)
				{
					c->firstOff = c->off;
					c->hasFirst = true;
				}
				if (dy != 0) c->off.y += dy;
				if (dx != 0) c->off.x += dx;
				c->poseVer++;
				if (c->turned)
				{
					c->tx += (double)dx;
					c->ty += (double)dy;
				}
				if (c->logged)
				{
					c->log.push_back({0.f, 0.f, 0.f, 0.f, 0.f, dx, dy, GameObject::s_physTick, 4});
					if (c->log.size() >= 1u << 17) trimRigidLog(*c);
				}
				_lazyStats[0]++;
			}
	if (group._eagerStale > 64 && group._eagerStale * 4 > group._eagerObjects.size()) compactEager(group);
}

// processFollowActions (2.2081 0x230580): a follow adds (followed position - its position at the last step) * mod to every target entry.
// Followed = tryGetMainObject (group PARENT key 274, else the single object, else skipped); the delta is taken when queued (runMoveOps).
void BaseGameLayer::stepFollowTriggers()
{
	const auto& acts = _effectManager->_activeFollowActions;
	if (acts.empty()) return;
	auto nextStamp = [&] {
		if (++_followPendStamp == 0)
		{
			std::fill(_followPend.begin(), _followPend.end(), 0u);
			_followPendStamp = 1;
		}
	};
	auto flush = [&] {
		if (_moveOps.empty()) return;
		runMoveOps();
		_moveOps.clear();
		nextStamp();
	};
	_moveOps.clear();
	nextStamp();
	for (const auto& fol : acts)
	{
		GroupCommandObject* gco = fol.gco;
		auto tit = _groups.find(fol.groupID);
		if (tit == _groups.end()) continue;
		const int fgid = gco->_followGroupID;
		auto fit = _groups.find(fgid);
		if (fit == _groups.end() || fgid <= 0) continue;
		// (tryGetMainObject, with the group already found)
		GameObject* followed = groupParent(fgid);
		if (!followed && fit->second._objects.size() == 1) followed = fit->second._objects.front();
		if (!followed) continue;
		if (!_moveOps.empty())
			for (int g : followed->_groups)
				if (g > 0 && (size_t)g < _followPend.size() && _followPend[g] == _followPendStamp)
				{
					flush();
					break;
				}
		const ax::Vec2 cur = followed->_startPosition + followed->_startPosOffset;
		if (!gco->_followInit)
		{
			gco->_followLastPos = cur;
			gco->_followInit = true;
			continue;
		}
		const float dx = (cur.x - gco->_followLastPos.x) * gco->_followScaleX;
		const float dy = (cur.y - gco->_followLastPos.y) * gco->_followScaleY;
		gco->_followLastPos = cur;
		if (dx == 0.f && dy == 0.f) continue;
		MoveOp op;
		op.group = &tit->second;
		op.groupID = fol.groupID;
		op.follow = true;
		// (lazy combinations: the target's lazy members take the move through their combinations, the rest one by one - an
		// eager member of a combination in the group-move path, as for a move)
		op.lazyFollow = _lazyOn && _groupLazyFollow.count(fol.groupID) != 0;
		op.x = dx;
		op.y = dy;
		_moveOps.push_back(op);
		if (fol.groupID > 0)
		{
			if ((size_t)fol.groupID >= _followPend.size()) _followPend.resize((size_t)fol.groupID + 1, 0u);
			_followPend[fol.groupID] = _followPendStamp;
		}
	}
	flush();
}

// one follow's step, one member after the other (the serial path of a follow op)
void BaseGameLayer::runFollowOpSerial(const MoveOp& op)
{
	GroupProperties& fg = *op.group;
	if (op.lazyFollow) followLazyCombos(op.groupID, fg, op.x, op.y);
	const auto& fobjs = _lazyOn ? fg._eagerObjects : fg._objects;
	const bool igm = _inGroupMove;
	_inGroupMove = op.lazyFollow;
	for (size_t oi = 0; oi < fobjs.size(); oi++)
	{
		prefetchMoveAhead(fobjs, oi, _hot);
		if (fobjs[oi]->_lazy) continue;   // (a stale entry: it went lazy since)
		gdMoveObject(fobjs[oi], fobjs[oi]->_lockX ? 0.f : op.x, op.y);   // (processFollowActions: +0x2c8)
	}
	_inGroupMove = igm;
}

// one turn of a group's rigid combinations: rotateGroupDelta's step for a member about `cpos` (the centre's position minus
// its area offset; none: in place), p' = cpos + R (p - cpos) with odTurnDelta's R, and its spin
void BaseGameLayer::rotateLazyCombos(int groupID, GameObject* centre, const ax::Vec2& cpos, float c, float s, float deg, bool lock, float cmx, float cmy)
{
	// (c / s = cosf / sinf of the node transform's -r, deg the spin, (cmx, cmy) the claimed move: the log entry is
	// processRotationActions' write, replayed through rotateGdTurnPos)
	if (!_lazyOn) return;
	auto cit = _groupLazyCombos.find(groupID);
	if (cit == _groupLazyCombos.end()) return;
	for (const auto& [cb, filings] : cit->second)
	{
		if (!cb->rigid) continue;
		if (cb->prevTick != GameObject::s_physTick)
		{
			cb->prevOff = cb->off;
			cb->prevTick = GameObject::s_physTick;
		}
		if (!cb->hasFirst)
		{
			cb->firstOff = cb->off;
			cb->hasFirst = true;
		}
		const bool spin = !lock && cb->spins;
		if (!centre && !spin) continue;
		if (!cb->logged)
		{
			cb->logged = true;
			cb->logBase = cb->off;
		}
		cb->log.push_back({c, s, cpos.x, cpos.y, deg, centre ? cmx : 0.f, centre ? cmy : 0.f, GameObject::s_physTick, (uint8_t)((centre ? 1 : 0) | (spin ? 2 : 0))});
		if (cb->log.size() >= 1u << 17) trimRigidLog(*cb);
		if (centre)
		{
			if (!cb->turned)
			{
				cb->turned = true;
				cb->tx = cb->off.x;
				cb->ty = cb->off.y;
			}
			// (the rough rigid estimate: x' = C x + S y, y' = -S x + C y about the centre, S = sin(r) = -s, then the claim)
			const double C = c, S = -(double)s, cx = cpos.x, cy = cpos.y;
			const double a = C * cb->ma + S * cb->mc, b = C * cb->mb + S * cb->md;
			const double d = -S * cb->ma + C * cb->mc, e = -S * cb->mb + C * cb->md;
			cb->ma = a; cb->mb = b; cb->mc = d; cb->md = e;
			const double px = cb->tx - cx, py = cb->ty - cy;
			cb->tx = cx + (C * px + S * py) + (double)cmx;
			cb->ty = cy + (-S * px + C * py) + (double)cmy;
		}
		if (spin) cb->deg += (double)deg;
		cb->poseVer++;
		_lazyStats[0]++;
	}
}

// (a long rotation nothing looked at: the log is bounded - every member takes it, it starts over)
void BaseGameLayer::trimRigidLog(LazyCombo& c)
{
	for (GameObject* m : c.members)
		if (m->_lazy) materializeLazy(m, false);
	c.logStart = c.logEnd();
	c.log.clear();
}

// processMoveActions (0x22d5b0): moveObjects over the static array with m_newPosStatic, then the optimized array with m_newPosOptimized.
// An object sits in them once per key-57 entry (a repeated group moves it twice), except a decoration optimizeMoveGroups promoted (_staticMove).
void BaseGameLayer::moveGroupMembers(int groupID, GroupProperties& group, float x, float y, float sx, float sy)
{
	const unsigned int stamp = ++_moveStamp;
	moveLazyCombos(groupID, group, x, y, sx, sy);
	const auto& objs = _lazyOn ? group._eagerObjects : group._objects;
	_inGroupMove = true;
	for (size_t oi = 0; oi < objs.size(); oi++)
	{
		prefetchMoveAhead(objs, oi, _hot);
		GameObject* obj = objs[oi];
		if (obj->_lazy) continue;   // (a stale entry: it went lazy since)
		if (obj->_staticMove)
		{
			if (obj->_moveStamp == stamp) continue;
			obj->_moveStamp = stamp;
			if (sx != 0 || sy != 0) gdMoveObject(obj, obj->_lockX ? 0.f : sx, sy);
		}
		else if (obj->getGameObjectType() == kGameObjectTypeDecoration)
		{
			if (x != 0 || y != 0) gdMoveObject(obj, obj->_lockX ? 0.f : x, y);
		}
		else if (sx != 0 || sy != 0)
			gdMoveObject(obj, obj->_lockX ? 0.f : sx, sy);   // (moveObjects 0x22dd50: x only when +0x2c8 is clear)
	}
	_inGroupMove = false;
}

// GD m_staticGroups[g] is non-empty: a member that is not a decoration, or a decoration optimizeMoveGroups promoted
// (moveGroupMembers' / processTransformActions' static test). Cached per list version.
bool BaseGameLayer::groupHasStatic(GroupProperties& g)
{
	if (g._staticFor == g._objVer && g._staticKnown) return g._hasStatic;
	bool any = false;
	for (GameObject* o : g._objects)
		if (o && (o->_staticMove || o->getGameObjectType() != kGameObjectTypeDecoration)) { any = true; break; }
	g._hasStatic = any;
	g._staticFor = g._objVer;
	g._staticKnown = true;
	return any;
}

void BaseGameLayer::processMoveActions(float dt)
{
	// 2.2081 processMoveActionsStep (0x22b5d0): transform -> rotation -> move. A transform with a centre CLAIMS its target's move node and the
	// (target, centre) rotations (0x22c680); a centred rotation claims its group's move node if free (claimMoveAction 0x22dbe0), added unturned.
	static const bool s_noDeferAll = odGetenv("OPENDASH_NODEFERREFILE") != nullptr;
	struct DeferAll
	{
		BaseGameLayer* b;
		~DeferAll() { if (b && b->_deferRefile) b->flushDeferredRefile(); }
	} deferAll_{s_noDeferAll || _deferRefile ? nullptr : this};
	if (deferAll_.b) _deferRefile = true;
	auto& claimedMoves = _claimedMoves;
	// Rotate commands seen by processRotationActions (2.2091). Without kA27 (+0x820 set) prepareMoveActions empties em+0x680[target] before adding
	// a command (0x369eb5-0x369ee8, 0x36a8ca-0x36a8fd; stamped +0x204, 0x3344fd); Dynamic Mode does not (0x336fb2-0x336ff3); registerRotationCommand 0x369920 empties em+0x7f8.
	{
		auto& rots = _effectManager->_activeRotateActions;
		if (!_levelSettings.allowMultiRotation && rots.size() > 1)
		{
			static std::unordered_map<int, uint32_t> lastOfTarget;
			static std::unordered_map<uint64_t, uint32_t> lastOfKey;
			lastOfTarget.clear();
			lastOfKey.clear();
			for (uint32_t i = 0; i < rots.size(); i++)
			{
				if (rots[i].kind != 2) lastOfTarget[rots[i].groupID] = i;
				lastOfKey[((uint64_t)(uint32_t)rots[i].groupID << 32) | (uint32_t)rots[i].centerGroupID] = i;
			}
			for (uint32_t i = 0; i < rots.size(); i++)
			{
				auto& r = rots[i];
				r.stamped = r.kind == 2 || lastOfTarget[r.groupID] == i;
				r.inBucket = lastOfKey[((uint64_t)(uint32_t)r.groupID << 32) | (uint32_t)r.centerGroupID] == i;
			}
		}
	}
	// processTransformActions runs before the rotations and moves (processMoveActionsStep :470085)
	{ MvLap l_(&g_odMvMs[1]); processScaleActions(dt); }
	{ MvLap l_(&g_odMvMs[2]); processKeyframes(dt); }   // the keyframe commands' temp transforms

	// The ops, in GD's order (see MoveOp): each rotation (with the move it claims), then the unclaimed moves.
	// processRotationActions (2.2091 0x334450); same-(target, centre) commands fold in via claimRotationAction (0x336530).
	_moveOps.clear();
	{
		auto& rots = this->_effectManager->_activeRotateActions;
		// (claimRotationAction's buckets: (target, centre) -> the commands in registration order)
		std::unordered_map<uint64_t, std::vector<uint32_t>> buckets;
		auto bkey = [](int t, int c) { return ((uint64_t)(uint32_t)t << 32) | (uint32_t)c; };
		for (uint32_t i = 0; i < rots.size(); i++)
			if (!rots[i].claimed && rots[i].inBucket) buckets[bkey(rots[i].groupID, rots[i].centerGroupID)].push_back(i);
		for (uint32_t i = 0; i < rots.size(); i++)
		{
			auto& rot = rots[i];
			if (rot.claimed || !rot.stamped) continue;   // (0x3345b0: +0x204 == m_commandIndex && !+0x1a8)
			auto git = this->_groups.find(rot.groupID);
			GroupProperties* gp = git != this->_groups.end() ? &git->second : nullptr;
			const bool ign = !gp || !groupHasStatic(*gp);   // (0x3345ed: count(m_staticGroups[target]) == 0)
			float turn = ign ? rot.deltaOpt : rot.deltaDeg;
			if (turn == 0.f && !rot.forced) continue;
			rot.claimed = true;
			float spin = rot.lockRotation ? 0.f : turn;
			if (auto bit = buckets.find(bkey(rot.groupID, rot.centerGroupID)); bit != buckets.end())
			{
				for (uint32_t j : bit->second)
				{
					auto& o = rots[j];
					if (o.claimed) continue;
					const float d = ign ? o.deltaOpt : o.deltaDeg;
					o.claimed = true;
					turn = d + turn;
					if (!o.lockRotation) spin = d + spin;
				}
				buckets.erase(bit);
			}
			GameObject* centre = rot.centerGroupID > 0 ? tryGetMainObject(rot.centerGroupID) : nullptr;
			MoveOp op;
			op.group = gp;
			op.groupID = rot.groupID;
			op.deg = spin;
			op.lock = spin == 0.f;
			if (centre)
			{
				// claimMoveAction: the node unless claimed (+0xd0) or holding a turned key move (+0xd1)
				if (!claimedMoves.contains(rot.groupID) && !_blockedMoves.contains(rot.groupID))
					if (auto mit = this->_effectManager->_activeMoveActions.find(rot.groupID);
						mit != this->_effectManager->_activeMoveActions.end() && mit->second)
					{
						claimedMoves.insert(rot.groupID);
						const CCMoveNode* node = mit->second;
						op.cmx = ign ? (float)node->_newPosOptimized.x : (float)node->_newPosStatic.x;
						op.cmy = ign ? (float)node->_newPosOptimized.y : (float)node->_newPosStatic.y;
						// (every member took the static delta: the commands' pending optimized deltas go - 0x336780)
						if (!ign)
							for (GroupCommandObject* mc : node->_cmds) mc->_optPendX = mc->_optPendY = 0.0;
					}
				op.centre = centre;
				op.turnDeg = turn;
				op.gdTurn = true;
				op.rot = true;   // (every member is written, a zero turn included: the claimed move, the float snap)
			}
			else
				op.rot = spin != 0.f;
			if (gp && op.rot) _moveOps.push_back(op);
		}
	}
	// processDynamicObjectActions(0): the dynamic moves, after the rotations (their positions as turned; a claimed node's
	// share is dropped with it). Their ops run first when there are any - ops of one run see the same snapshot rules.
	if (!_dynMoves.empty())
	{
		runMoveOps();
		_moveOps.clear();
		processDynamicMoves(dt);
	}

	for (auto dictObject : this->_effectManager->_activeMoveActions)
	{
		if (claimedMoves.contains(dictObject.first)) continue;
		GroupProperties* currentGroup = &_groups[dictObject.first];   // (an empty group when it has no objects)
		// GJBaseGameLayer::processMoveActions (IDA :427790): STATIC objects take m_newPosStatic, OPTIMIZED ones (type 7)
		// m_newPosOptimized, which only receives its delta on the tick's last substep.
		MoveOp op;
		op.group = currentGroup;
		op.groupID = dictObject.first;
		op.x = (float)dictObject.second->_newPosOptimized.x;
		op.y = (float)dictObject.second->_newPosOptimized.y;
		op.sx = (float)dictObject.second->_newPosStatic.x;
		op.sy = (float)dictObject.second->_newPosStatic.y;
		op.move = op.x != 0 || op.y != 0 || op.sx != 0 || op.sy != 0;
		if (op.move) _moveOps.push_back(op);
	}
	runMoveOps();
	applyKeyframeLocalMoves();

	// processPlayerFollowActions, then processAdvancedFollowActions, before processFollowActions
	// (processMoveActionsStep :470093)
	{   // (perf log lap: the follows)
	MvLap followLap_(&g_odMvMs[3]);
	processFollowPlayerY();
	processAdvancedFollows();

	// Follow triggers, AFTER the moves and rotations (processFollowActions)
	stepFollowTriggers();
	}

	// processAreaActions runs after the follows (processMoveActionsStep :470095)
	{ MvLap l_(&g_odMvMs[4]); processAreaMoves(dt); }
	{ MvLap l_(&g_odMvMs[5]); if (deferAll_.b && _deferRefile) flushDeferredRefile(); }
}

// ======================================== GD 2.2 area move (3006 / 3011) ========================================
namespace
{
	// EnterEffectInstance field number (setValue :716939) <- the trigger's property key (customObjectSetup :299879), the fields an area MOVE reads. (15-18 scale X / var / Y / var, 19-20 rotate, 21-22 tint, 23-24 fade edge / centre)
	constexpr std::pair<int, int> kAreaMoveKeys[] = {
		{0, 222}, {1, 223}, {2, 220}, {3, 221}, {4, 263}, {5, 264}, {6, 282}, {7, 218}, {8, 219}, {9, 231},
		{10, 232}, {11, 237}, {12, 238}, {13, 239}, {14, 240}, {15, 233}, {16, 234}, {17, 235}, {18, 236},
		{19, 270}, {20, 271}, {21, 265}, {22, 285}, {23, 275}, {24, 286}, {25, 252}, {26, 253}, {27, 288}};

	// GJBaseGameLayer::getEnterEasingValue (:419172): straight, the curve itself (3 / 7 / 8 / 9), or GD's 1/100 table
	// of it read with linear interpolation
	float enterEase(int type, float rate, float v)
	{
		if (type == 0) return v;
		if (type == 3 || type == 7 || type == 8 || type == 9) return PlayLayer::gdEasedValue(v, type, rate);
		const int k = std::clamp(static_cast<int>(v * 100.f), 0, 100);
		const float t0 = PlayLayer::gdEasedValue(static_cast<float>(k) / 100.f, type, rate);
		const float t1 = k < 100 ? PlayLayer::gdEasedValue(static_cast<float>(k + 1) / 100.f, type, rate) : t0;
		return t0 + (t1 - t0) * (v - static_cast<float>(k) * 0.01f) * 100.f;
	}
}

namespace
{
	// A deferred action (area effect, advanced follow, follow player Y) runs after triggerActivated returned, when _activeRemap is gone:
	// re-apply the remap captured at activation (GD copies the remapped target/centre ids into the action at creation).
	struct RemapScope
	{
		EffectGameObject* t;
		std::shared_ptr<const GDRemap> old;
		RemapScope(GameObject* g, const std::shared_ptr<const GDRemap>& r)
			: t(static_cast<EffectGameObject*>(g)), old(t->_activeRemap) { t->_activeRemap = r; }
		~RemapScope() { t->_activeRemap = old; }
	};
}

void BaseGameLayer::addAreaEffect(GameObject* trigObj)
{
	auto* t = static_cast<EffectGameObject*>(trigObj);
	// loadValuesFromObject (:717794): the trigger's own values, every transition dropped
	const int targetID = t->rg(t->_targetGroupId), centerID = t->rg(t->_centerGroupID), controlID = t->pI(534);
	auto load = [&](AreaFx& fx) {
		fx = AreaFx{};
		fx.trig = trigObj;
		fx.remap = t->_activeRemap;
		fx.targetID = targetID;
		fx.centerID = centerID;
		fx.controlID = controlID;
		for (auto [k, key] : kAreaMoveKeys) fx.f[k] = t->pF(key, 0.f);
	};
	// addAreaEffect (:467746, 2.2081 0x227480): the instance of the same trigger with the same target / centre / control
	// ID reloads its values
	for (auto& fx : _areaFx)
		if (fx.trig == trigObj && fx.targetID == targetID && fx.centerID == centerID && fx.controlID == controlID)
		{
			load(fx);
			return;
		}
	// an effect ID replaces the instance of the same kind that has it (each kind has its own list)
	if (const int eid = t->pI(225); eid > 0)
		for (auto it = _areaFx.begin(); it != _areaFx.end(); ++it)
			if (it->trig->getID() == trigObj->getID() && static_cast<EffectGameObject*>(it->trig)->pI(225) == eid)
			{
				_areaFx.erase(it);
				break;
			}
	_areaFx.emplace_back();
	load(_areaFx.back());
	// processAreaEffects sorts the instances by priority (compEnterEffectSort), highest first
	auto byPrio = [](const AreaFx& a, const AreaFx& b) {
		return static_cast<EffectGameObject*>(a.trig)->pI(341) > static_cast<EffectGameObject*>(b.trig)->pI(341);
	};
	// (the list before the new instance is sorted, so the stable sort only moves the new last instance behind every one of
	// the same or higher priority: a rotate, not a full sort per insert. A list found unsorted still takes the sort.)
	if (std::is_sorted(_areaFx.begin(), _areaFx.end() - 1, byPrio))
	{
		const auto at = std::upper_bound(_areaFx.begin(), _areaFx.end() - 1, _areaFx.back(), byPrio);
		std::rotate(at, _areaFx.end() - 1, _areaFx.end());
	}
	else
		std::stable_sort(_areaFx.begin(), _areaFx.end(), byPrio);
}

void BaseGameLayer::triggerAreaEdit(GameObject* trigObj)
{
	// triggerAreaEffectAnimation (:426494): the area triggers IN the target group (with "use effect ID" 355: those with that effect ID);
	// each field that is not -99 tweens from its current value (loadTransitions :717409 / animateValue :717228) over the duration.
	auto* e = static_cast<EffectGameObject*>(trigObj);
	const int target = e->rg(e->_targetGroupId);
	const bool byEffectID = e->pB(355);
	const float dur = e->pF(10, 0.f);
	const int type = e->pI(242);
	const float rate = e->pF(243, 2.f);
	// (3011-3015 share this code; the edit's own id is never tested - every kind's instances are candidates)
	bool kindHit[5] = {};
	for (auto& fx : _areaFx)
	{
		auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
		const int kind = t->getID() - 3006;
		if (kind < 0 || kind > 4) continue;
		const bool aims = byEffectID ? t->pI(225) == target
									 : std::find(t->_groups.begin(), t->_groups.end(), target) != t->_groups.end();
		if (!aims) continue;
		if (byEffectID && target > 0)
		{
			if (kindHit[kind]) continue;   // :426521-426570 `if (target > 0) break`
			kindHit[kind] = true;
		}
		for (auto [k, key] : kAreaMoveKeys)
		{
			if (!e->pS(key)) continue;
			const float v = e->pF(key, -99.f);
			if (v == -99.f) continue;
			auto& tr = fx.tr[k];
			if (dur <= 0.f) { fx.f[k] = v; tr.on = false; }
			else tr = AreaFx::Tr{fx.f[k], v, dur, 0.f, type, rate, true};
		}
	}
}

void BaseGameLayer::resetAreaMoves()
{
	_areaFx.clear();
	_areaListsOk = false;
	_areaMovedSer.clear();
	_areaTurnedSer.clear();
	for (GameObject* o : _areaMoved) o->_areaOff = ax::Vec2(0.f, 0.f);
	_areaMoved.clear();
	for (GameObject* o : _areaTurned) { o->_areaRotOff = 0.f; o->_areaRotOffY = 0.f; o->_areaScaleD = ax::Vec2(0.f, 0.f); }
	_areaTurned.clear();
	for (GameObject* o : _areaFaded) { o->_areaFade = 1.f; o->_areaFadeV = 2.f; wakeObject(o); }
	_areaFaded.clear();
}

// GJBaseGameLayer::controlAreaEffectWithID (:467943) with action 0 (erase), from the area stop trigger 3024: in each
// kind's list the instance(s) whose effect ID (key 225) is effectID - the first one only when effectID > 0
void BaseGameLayer::stopAreaEffect(int effectID)
{
	bool kindHit[5] = {};
	std::erase_if(_areaFx, [&](const AreaFx& fx) {
		auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
		const int kind = t->getID() - 3006;
		if (kind < 0 || kind > 4 || t->pI(225) != effectID) return false;
		if (effectID > 0)
		{
			if (kindHit[kind]) return false;
			kindHit[kind] = true;
		}
		return true;
	});
}

void BaseGameLayer::seedVariance()
{
	if (_varianceSeeded) return;
	// GJBaseGameLayer::init (:462057): 2000 values (x / 32767) * 2 - 1 off the variance LCG
	_varianceSeeded = true;
	for (float& v : _varianceValues)
	{
		_varRng = _varRng * 0x343FDu + 0x269EC3u;
		const float r = static_cast<float>((_varRng >> 16) & 0x7fff) / 32767.f;
		v = (r + r) - 1.f;
	}
}

int BaseGameLayer::varianceIndex(GameObject* o)
{
	if (o->_varianceIndex < 0)
	{
		// GameObject setup (:166724): (x / 32767) * 1900 off the object LCG
		_objVarRng = _objVarRng * 0x343FDu + 0x269EC3u;
		o->_varianceIndex = static_cast<short>(static_cast<int>(static_cast<float>((_objVarRng >> 16) & 0x7fff) / 32767.f * 1900.f));
	}
	return o->_varianceIndex;
}

bool BaseGameLayer::areaContext(AreaFx& fx, float dt, AreaCtx& a)
{
	if (fx.paused) return false;   // (processAreaEffects 2.2081 :145274: no transitions, no effect)
	auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
	// EnterEffectInstance::updateTransitions (:717056)
	for (int k = 0; k < 28; ++k)
	{
		auto& tr = fx.tr[k];
		if (!tr.on) continue;
		tr.el += dt;
		if (tr.el >= tr.dur) { fx.f[k] = tr.to; tr.on = false; }
		else fx.f[k] = tr.from + (tr.to - tr.from) * enterEase(tr.type, tr.rate, tr.el / tr.dur);
	}
	const float* f = fx.f;
	a.length = f[0]; a.lengthVar = f[1]; a.offset = f[2]; a.offsetVar = f[3]; a.deadzone = f[6];
	a.dirType = t->pI(262);
	a.inbound = t->pB(276);
	a.twoDir = t->pB(283);
	// processAreaEffects: with a direction type the y offset is the x one (instance +40/+44 = +32/+36)
	a.offsetY = a.dirType != 0 ? a.offset : f[25];
	a.offsetYVar = f[26];
	// "two directions": the front half mirrors the back one (modFront = -|modFront|)
	a.modFront = a.twoDir ? -std::fabs(f[4]) : f[4];
	a.modBack = f[5];
	fx.stamp += 2;

	// The reference point: player 1 / 2 (538 = -1 / -2, the NODE position, i.e. where the last tick ended), or
	// the main object of the centre group (getRealPosition)
	const int special = t->pI(538);
	if (special == -1 || special == -2)
	{
		auto* pl = PlayLayer::getInstance();
		PlayerObject* p = (special == -2 && pl && pl->_isDualMode && _player2) ? _player2 : _player1;
		if (!p) return false;
		a.c = p->getPosition();
	}
	else if (special < -2)
		return false;   // camera-relative references (-3..-11): not ported (no level checked uses one)
	else
	{
		// tryGetMainObject (:468842 processAreaEffects), strictly the main object: with none the reference point stays at the origin and
		// the instance still runs (the IDA skips only the "if (MainObject)" body, so a.centre is default-constructed)
		if (GameObject* mo = tryGetMainObject(t->rg(t->_centerGroupID))) a.c = mo->getRealPosition();
	}
	a.c.x += a.offset;
	a.c.y += a.offsetY;

	// the section window processAreaEffects restricts the walk to (sections of 100)
	const float reach = static_cast<float>(static_cast<int>(a.length + a.lengthVar + a.offset + a.offsetVar));
	const float half = reach * (1.f / std::min(std::fabs(a.modFront), std::fabs(a.modBack)));
	constexpr int kInf = 1 << 30;
	auto sec = [](float v) { return v <= 0.f ? 0 : static_cast<int>(v * 0.01f); };
	a.x0 = 0; a.x1 = kInf; a.y0 = 0; a.y1 = kInf;
	const int sx0 = sec(a.c.x - half), sx1 = sec(a.c.x + half), sy0 = sec(a.c.y - half), sy1 = sec(a.c.y + half);
	if (a.dirType == 1)
	{
		if (a.inbound) { if (!a.twoDir) a.x0 = sx0; }
		else { a.x1 = sx1; if (a.twoDir) a.x0 = sx0; }
	}
	else if (a.dirType == 2)
	{
		if (a.inbound) { if (!a.twoDir) a.y0 = sy0; }
		else { a.y1 = sy1; if (a.twoDir) a.y0 = sy0; }
	}
	else if (!a.inbound) { a.x0 = sx0; a.x1 = sx1; a.y0 = sy0; a.y1 = sy1; }
	return true;
}

bool BaseGameLayer::areaInWindow(const AreaCtx& a, ax::Vec2 p)
{
	auto sec = [](float v) { return v <= 0.f ? 0 : static_cast<int>(v * 0.01f); };
	const int sx = sec(p.x), sy = sec(p.y);
	return sx >= a.x0 && sx <= a.x1 && sy >= a.y0 && sy <= a.y1;
}

float BaseGameLayer::areaObjectValue(const AreaCtx& a, ax::Vec2 p, int vi, bool& flag)
{
	// GJBaseGameLayer::getAreaObjectValue (:426694)
	float dist = 0.f;
	if (a.dirType == 1 || a.dirType == 2)
	{
		const float ov = a.offsetVar != 0.f ? a.offsetVar * varianceAt(vi, 1) : 0.f;
		const float pc = a.dirType == 1 ? p.x : p.y, cc = a.dirType == 1 ? a.c.x : a.c.y;
		const float d = (pc - cc) + ov;
		dist = d * (d >= 0.f ? a.modBack : a.modFront);
		flag = cc <= pc;
	}
	else
	{
		const float ovx = a.offsetVar != 0.f ? a.offsetVar * varianceAt(vi, 1) : 0.f;
		const float ovy = a.offsetYVar != 0.f ? a.offsetYVar * varianceAt(vi, 2) : 0.f;
		const float ex = p.x - (a.c.x + ovx), ey = p.y - (a.c.y + ovy);
		dist = std::sqrt(ex * ex + ey * ey);
		flag = a.c.x == p.y || !(a.c.x >= p.y);   // (the decomp compares these two)
	}
	const float len = static_cast<float>(static_cast<int>(a.length + (a.lengthVar != 0.f ? a.lengthVar * varianceAt(vi, 0) : 0.f)));
	const float ratio = dist / len;
	float v;
	if (a.deadzone == 0.f) v = ratio > 0.f ? ratio : 0.f;
	else { const float r2 = (ratio - a.deadzone) / (1.f - a.deadzone); v = r2 > 0.f ? r2 : 0.f; }
	if (!(v < 1.f)) v = 1.f;
	if (a.inbound) v = 1.f - v;
	return v;
}

void BaseGameLayer::processAreaMoves(float dt)
{
	static const bool s_noDefer = odGetenv("OPENDASH_NODEFERREFILE") != nullptr;
	struct DeferGuard
	{
		BaseGameLayer* b;
		~DeferGuard() { if (b) b->flushDeferredRefile(); }
	} deferGuard_{s_noDefer || _deferRefile ? nullptr : this};
	if (!s_noDefer) _deferRefile = true;
	odwake::PoseScope pose_;   // (area scale / turn / move and their reset: position / rotation / scale only - pose-only wakes)
	g_odMvN[6] += _areaMoved.size();
	g_odMvN[7] += _areaTurned.size();
	const double resetT0_ = s_mvPerf ? odMsNow() : 0.0;   // (perf log: the reset's share of the area time)
	// resetAreaObjectValues (:436707): last tick's area offsets come off before anything is measured
	// (prefetchMoveAhead: memory latency only)
	auto resetMoved = [&](GameObject* o) {
		if (o->_areaOff.x != 0.f || o->_areaOff.y != 0.f) gdMoveObject(o, -o->_areaOff.x, -o->_areaOff.y);
		o->_areaOff = ax::Vec2(0.f, 0.f);
	};
	auto resetTurned = [&](GameObject* o) {
		o->_trRotY -= o->_areaRotOff + o->_areaRotOffY;   // (resetAreaObjectValues: +0x2b0 -= +0x2b4)
		if (o->_areaRotOff != 0.f)
		{
			o->addRotation(-o->_areaRotOff);
			o->_trRot -= o->_areaRotOff;
		}
		if (o->_areaRotOffY != 0.f)
		{
			o->syncRotFields();
			o->setRotationSkewY(o->getRotationSkewY() - o->_areaRotOffY);
			o->_areaRotOffY = 0.f;
		}
		o->_trScale -= o->_areaScaleD;
		wakeObject(o);
		o->_areaRotOff = 0.f;
		o->_areaScaleD = ax::Vec2(0.f, 0.f);
	};
	// (on the pool when the filling pass pushed no object twice (pushMoved / pushTurned); an object whose reset touches something
	// shared - particle node, lazy combination, UI pin - is reset on this thread in order (_areaMovedSer / _areaTurnedSer))
	const bool areaPar = _deferRefile && OdPool::get().threads() > 1;
	if (areaPar && _areaListsOk && _areaMoved.size() + _areaTurned.size() >= 256)
	{
		g_odMvN[15]++;
		runPoseChunks(_areaMoved.size(), 64, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) resetMoved(_areaMoved[i]); }, &_areaMovedSer);
		_areaMoved.clear();
		runPoseChunks(_areaTurned.size(), 64, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) resetTurned(_areaTurned[i]); }, &_areaTurnedSer);
		_areaTurned.clear();
	}
	else
	{
		for (size_t i = 0; i < _areaMoved.size(); i++)
		{
			prefetchMoveAhead(_areaMoved, i, _hot);
			resetMoved(_areaMoved[i]);
		}
		_areaMoved.clear();
		for (size_t i = 0; i < _areaTurned.size(); i++)
		{
			prefetchMoveAhead(_areaTurned, i, _hot);
			resetTurned(_areaTurned[i]);
		}
		_areaTurned.clear();
	}
	_areaMovedSer.clear();
	_areaTurnedSer.clear();
	// (this pass's pushes are checked against a new stamp)
	if (++_areaGen == 0) _areaGen = 1;
	_areaListsOk = true;
	if (s_mvPerf) g_odMvMs[8] += odMsNow() - resetT0_;
	if (_areaFx.empty()) return;
	seedVariance();
	auto areaUnsafe = [](const GameObject* o) {
		return o->_hasParticle || o->_particle || o->_lazyCombo || o->_lazy || o->_isUIObject;
	};
	// (a list push: the pool chunk's own list while on the pool, merged in order. A repeat keeps the next reset serial; an
	// object whose reset touches something shared is noted to be reset on the main thread)
	auto pushMoved = [&](GameObject* m) {
		PoseChunk* ch = t_poseChunk;
		auto& list = ch ? ch->areaMoved : _areaMoved;
		const bool dup = m->_areaStampM == _areaGen;
		if (dup || areaUnsafe(m))
		{
			g_odMvN[dup ? 17 : 18]++;
			g_odMvN[dup ? 30 : m->_inExtendedList ? 25 : m->_hasParticle ? 26 : m->_particle ? 27 : (m->_lazyCombo || m->_lazy) ? 28 : 29]++;
			if (dup)
			{
				if (ch) ch->areaBad = true;
				else _areaListsOk = false;
			}
			else (ch ? ch->areaMovedSer : _areaMovedSer).push_back(list.size());
		}
		m->_areaStampM = _areaGen;
		list.push_back(m);
	};
	auto pushTurned = [&](GameObject* m) {
		PoseChunk* ch = t_poseChunk;
		auto& list = ch ? ch->areaTurned : _areaTurned;
		const bool dup = m->_areaStampT == _areaGen;
		if (dup || areaUnsafe(m))
		{
			g_odMvN[dup ? 19 : 20]++;
			if (dup)
			{
				if (ch) ch->areaBad = true;
				else _areaListsOk = false;
			}
			else (ch ? ch->areaTurnedSer : _areaTurnedSer).push_back(list.size());
		}
		m->_areaStampT = _areaGen;
		list.push_back(m);
	};

	// getEasedAreaValue (:426878): with "ease out" (261) the side the object is on picks ease in / out, and inside
	// 0.01..0.99 it keeps the side it had last tick
	auto easedArea = [](AreaFx& fx, EffectGameObject* t, GameObject* o, float v, bool flag) {
		bool in = true;
		if (t->pB(261))
		{
			in = flag;
			if (v > 0.01f && v < 0.99f)
			{
				int& s = fx.easeSide[o];
				if (s == fx.stamp - 2) in = false;
				else if (s == fx.stamp - 1) in = true;
				s = fx.stamp + (in ? 1 : 0);
			}
		}
		return in ? enterEase(t->pI(242), t->pF(243, 2.f), v) : enterEase(t->pI(248), t->pF(249, 2.f), v);
	};
	auto touched = [&](GameObject* o) {
		if (o->_areaRotOff == 0.f && o->_areaRotOffY == 0.f && o->_areaScaleD.x == 0.f && o->_areaScaleD.y == 0.f) pushTurned(o);
	};

	// processAreaActions (:469289-469292): SCALE (processAreaTransformGroupAction :437065), then ROTATE
	// (processAreaRotateGroupAction :437353), then MOVE. Objects in the section window or active; v < 1 only.
	for (int pass = 0; pass < 2; ++pass)
		for (auto& fx : _areaFx)
		{
			auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
			if (t->getID() != (pass == 0 ? 3008 : 3007)) continue;
			AreaCtx a;
			if (!areaContext(fx, dt, a)) continue;
			auto git = _groups.find(t->rg(t->_targetGroupId));
			if (git == _groups.end()) continue;
			const float* f = fx.f;
			// processAreaActions (2.2081 0x228c50 / :145523): a target group with units (addAreaEffect key (281 + (280 + 10) * 10) * 1e6 + group
			// -> +0xc0) runs its action twice: lone objects, then each unit's rep (processAreaTransformGroupAction). Ported for scale (3008) only.
			const TargetUnits* units = pass == 0 ? &targetUnits(git->first, t->pB(280), t->pB(281)) : nullptr;
			const bool unitMode = units && units->any;
			const std::vector<GameObject*>& objList = unitMode ? units->single : git->second._objects;
			g_odMvN[3]++;
			g_odMvN[4] += objList.size();
			for (GameObject* o : objList)
			{
				if (!o || o == fx.trig) continue;
				const ax::Vec2 p = o->getRealPosition();
				if (!o->isActive() && !areaInWindow(a, p)) continue;
				g_odMvN[5]++;
				const int vi = varianceIndex(o);
				bool flag = false;
				const float v = areaObjectValue(a, p, vi, flag);
				if (v >= 1.f) continue;
				if (pass == 0)
				{
					// :437152-437202: k = (s - 1)(1 - e) + 1 per axis, delta = live scale * (k - 1) - instances multiply
					const float sx = f[15] + (f[16] != 0.f ? f[16] * varianceAt(vi, 12) : 0.f);
					const float sy = f[17] + (f[18] != 0.f ? f[18] * varianceAt(vi, 13) : 0.f);
					if (sx == 0.f && sy == 0.f) continue;
					const float e = easedArea(fx, t, o, v, flag);
					const float kx = (sx - 1.f) * (1.f - e) + 1.f, ky = (sy - 1.f) * (1.f - e) + 1.f;
					const ax::Vec2 d(o->_trScale.x * (kx - 1.f), o->_trScale.y * (ky - 1.f));
					if (d.x == 0.f && d.y == 0.f) continue;
					touched(o);
					o->_trScale += d;
					wakeObject(o);
					o->_areaScaleD += d;
				}
				else
				{
					// :437436-437455: degrees (1 - e) * (270 + 271 * variance), about the object's own centre
					const float amt = f[19] + (f[20] != 0.f ? f[20] * varianceAt(vi, 18) : 0.f);
					if (amt == 0.f) continue;
					const float d = amt * (1.f - easedArea(fx, t, o, v, flag));
					if (d == 0.f) continue;
					touched(o);
					if (!triggerSpins(o)) continue;
					o->addRotation(d);
					o->_trRot += d;
					o->_trRotY += d;
					o->_areaRotOff += d;
				}
			}
			if (!unitMode) continue;
			// processAreaTransformGroupAction's parent branch: transformAreaObjects (2.2091 0x332360) scales the whole unit
			// about its group parent via a node concat. Key 539 ("don't edit area parent") skips the rep.
			auto unitMember = [&](GameObject* m, const ax::Vec2& C, float kx, float ky) {
				const ax::Vec2 Q = m->getRealPosition();
				const ax::Vec2 dq = Q - C;
				const float rX = m->getRotationSkewX() - m->_spinAcc, rY = m->getRotationSkewY() - m->_spinAcc;
				const float sX = std::fabs(m->_startScale.x * m->_trScale.x), sY = std::fabs(m->_startScale.y * m->_trScale.y);
				// CCNode::nodeToParentTransform (anchor 0): (cy*sX, sy*sX, -sx*sY, cx*sY, x, y), radians = -deg * 0.01745329252f
				float cxr = 1.f, sxr = 0.f, cyr = 1.f, syr = 0.f;
				if (rX != 0.f || rY != 0.f)
				{
					const float radX = -(rX * 0.01745329252f), radY = -(rY * 0.01745329252f);
					cxr = cosf(radX); sxr = sinf(radX); cyr = cosf(radY); syr = sinf(radY);
				}
				const float ca = cyr * sX, cb = syr * sX, cc = -sxr * sY, cd = cxr * sY;
				// CCAffineTransformConcat(child, parent (kx, 0, 0, ky, C))
				const float a2 = ca * kx + cb * 0.f, b2 = ca * 0.f + cb * ky;
				const float c2 = cc * kx + cd * 0.f, d2 = cc * 0.f + cd * ky;
				const float tx = dq.x * kx + dq.y * 0.f + C.x, ty = dq.x * 0.f + dq.y * ky + C.y;
				const float mx = m->_lockX ? 0.f : tx - Q.x, my = ty - Q.y;   // (moveAreaObject: x only when +0x2c8 is clear)
				if (mx != 0.f || my != 0.f)
				{
					gdMoveObject(m, mx, my);   // moveAreaObject
					if (m->_areaOff.x == 0.f && m->_areaOff.y == 0.f) pushMoved(m);
					m->_areaOff.x += mx;
					m->_areaOff.y += my;
				}
				const float nsx = sqrtf(a2 * a2 + b2 * b2), nsy = sqrtf(d2 * d2 + c2 * c2);
				const float drx = -(atan2f(d2, c2) * 57.29578f - 90.f) - rX;
				const float dry = -(atan2f(b2, a2) * 57.29578f) - rY;
				if (drx != 0.f || dry != 0.f)
				{
					touched(m);
					m->syncRotFields();
					if (drx == dry) m->addRotation(drx);
					else
					{
						m->setRotationSkewX(m->getRotationSkewX() + drx);
						m->setRotationSkewY(m->getRotationSkewY() + dry);
					}
					m->_trRot += drx;
					m->_trRotY += dry;
					m->_areaRotOff += drx;
					m->_areaRotOffY += dry - drx;
				}
				const float dsx = nsx - sX, dsy = nsy - sY;
				if (dsx != 0.f || dsy != 0.f)
				{
					const float ax_ = std::fabs(m->_startScale.x), ay_ = std::fabs(m->_startScale.y);
					const ax::Vec2 d(ax_ != 0.f ? dsx / ax_ : 0.f, ay_ != 0.f ? dsy / ay_ : 0.f);
					if (d.x != 0.f || d.y != 0.f)
					{
						touched(m);
						m->_trScale += d;
						m->_areaScaleD += d;
						wakeObject(m);
					}
				}
			};
			struct URep { const std::vector<GameObject*>* members; GameObject* rep; ax::Vec2 C; float kx, ky; size_t r; };
			// a rep's measurement: false = its unit is not touched this tick
			auto measure = [&](size_t r, URep& u) -> bool {
				GameObject* rep = units->reps[r];
				if (!rep || rep == fx.trig) return false;
				const ax::Vec2 p = rep->getRealPosition();
				if (!rep->isActive() && !areaInWindow(a, p)) return false;
				const int vi = varianceIndex(rep);
				bool flag = false;
				const float v = areaObjectValue(a, p, vi, flag);
				if (v >= 1.f) return false;
				const float sx = f[15] + (f[16] != 0.f ? f[16] * varianceAt(vi, 12) : 0.f);
				const float sy = f[17] + (f[18] != 0.f ? f[18] * varianceAt(vi, 13) : 0.f);
				float kx = 1.f, ky = 1.f;
				if (sx != 0.f || sy != 0.f)
				{
					const float e = easedArea(fx, t, rep, v, flag);
					kx = (sx - 1.f) * (1.f - e) + 1.f;
					ky = (sy - 1.f) * (1.f - e) + 1.f;
				}
				GameObject* centre = units->repGroupParent[r];
				const std::vector<GameObject*>* members = unitMembers(units->repUnit[r]);
				if (!centre || !members) return false;
				u = URep{members, rep, centre->getRealPosition(), kx, ky, r};
				return true;
			};
			const bool skipRep = t->pB(539);
			// (on the pool: every rep measured first, then all members; only when no object is in two units and no rep / group parent is
			// a member of another unit, so the order reads what the serial one reads. Checked once per version: unitsPar)
			const UnitsPar* up = areaPar ? &unitsPar(*units) : nullptr;
			g_odMvN[up && up->ok && up->total >= 128 ? 21 : 22]++;
			if (up && up->ok && up->total >= 128)
			{
				static std::vector<URep> ureps;
				static std::vector<size_t> uoff, user;
				ureps.clear();
				uoff.clear();
				user.clear();
				size_t n = 0;
				for (size_t r = 0; r < units->reps.size(); ++r)
				{
					URep u;
					if (!measure(r, u)) continue;
					ureps.push_back(u);
					uoff.push_back(n);
					for (size_t k : up->serialIdx[r]) user.push_back(n + k);
					n += up->effN[r];
				}
				runPoseChunks(n, 64, [&](size_t b, size_t e) {
					size_t ui = (size_t)(std::upper_bound(uoff.begin(), uoff.end(), b) - uoff.begin()) - 1;
					size_t mi = b - uoff[ui];
					for (size_t i = b; i < e; i++)
					{
						while (mi >= up->effN[ureps[ui].r]) { ui++; mi = 0; }
						const URep& u = ureps[ui];
						GameObject* m = (*u.members)[mi++];
						if (skipRep && m == u.rep) continue;
						unitMember(m, u.C, u.kx, u.ky);
					}
				}, &user);
			}
			else
				for (size_t r = 0; r < units->reps.size(); ++r)
				{
					URep u;
					if (!measure(r, u)) continue;
					for (size_t mi = 0; mi < u.members->size(); mi++)
					{
						prefetchMoveAhead(*u.members, mi, _hot);
						GameObject* m = (*u.members)[mi];
						if (!m) break;
						if (skipRep && m == u.rep) continue;
						unitMember(m, u.C, u.kx, u.ky);
					}
				}
		}

	for (auto& fx : _areaFx)
	{
		auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
		if (t->getID() != 3006) continue;   // (area fade / tint run per frame: processAreaFades / processAreaTints)
		AreaCtx a;
		if (!areaContext(fx, dt, a)) continue;
		const float* f = fx.f;
		const float moveDist = f[7], moveDistVar = f[8], moveAngle = f[9], moveAngleVar = f[10];
		const float moveX = f[11], moveXVar = f[12], moveY = f[13], moveYVar = f[14], relativeFade = f[27];
		const bool relative = t->pB(287), xyMode = t->pB(241), easeOutOn = t->pB(261);
		const int inType = t->pI(242), outType = t->pI(248);
		const float inRate = t->pF(243, 2.f), outRate = t->pF(249, 2.f);

		auto git = _groups.find(t->rg(t->_targetGroupId));
		if (git == _groups.end()) continue;
		// processAreaMoveGroupAction (2.2081 0x22a4d0): with units (+0xc0 > 0) the lone objects first, then each unit's rep measured like a lone
		// object and its (dx, dy) moved onto every member (moveAreaObject); the rep is skipped on "don't edit area parent" (539, +0x7f5 -> +0x520)
		const TargetUnits& units = targetUnits(git->first, t->pB(280), t->pB(281));
		const bool skipRep = t->pB(539);
		for (int upass = 0; upass < (units.any ? 2 : 1); ++upass)
		{
		const std::vector<GameObject*>& objList = !units.any ? git->second._objects : upass == 0 ? units.single : units.reps;
		g_odMvN[8]++;
		g_odMvN[9] += objList.size();
		for (size_t oi = 0; oi < objList.size(); ++oi)
		{
			GameObject* o = objList[oi];
			if (!o) break;
			if (o == fx.trig) continue;
			const ax::Vec2 p = o->getRealPosition();
			if (!o->isActive() && !areaInWindow(a, p)) continue;
			g_odMvN[10]++;
			const int vi = varianceIndex(o);
			bool flag = false;
			const float v = areaObjectValue(a, p, vi, flag);
			if (v >= 1.f)
			{
				if (easeOutOn) fx.easeSide.erase(o);
				continue;
			}
			// getEasedAreaValue (:426878): with "ease out" on, the side the object is on picks ease in / out, and
			// inside 0.01..0.99 it keeps the side it had last tick
			bool in = true;
			if (easeOutOn)
			{
				in = flag;
				if (v > 0.01f && v < 0.99f)
				{
					int& s = fx.easeSide[o];
					if (s == fx.stamp - 2) in = false;
					else if (s == fx.stamp - 1) in = true;
					s = fx.stamp + (in ? 1 : 0);
				}
			}
			const float k = 1.f - enterEase(in ? inType : outType, in ? inRate : outRate, v);
			float dx = 0.f, dy = 0.f;
			if (xyMode)
			{
				dx = (moveX + (moveXVar != 0.f ? moveXVar * varianceAt(vi, 8) : 0.f)) * k;
				dy = (moveY + (moveYVar != 0.f ? moveYVar * varianceAt(vi, 9) : 0.f)) * k;
			}
			else
			{
				float md = moveDist + (moveDistVar != 0.f ? moveDistVar * varianceAt(vi, 10) : 0.f);
				if (md == 0.f) continue;
				float ux = 0.f, uy = 0.f;
				if (relative)
				{
					const float vx = p.x - a.c.x, vy = p.y - a.c.y;
					const float L = std::sqrt(vx * vx + vy * vy);
					const float fade = relativeFade > 0.f ? relativeFade : 0.f;
					if (L < fade) md *= L * (1.f / fade);
					if (L > 0.f) { ux = vx / L; uy = vy / L; }
				}
				else
				{
					const float ang = moveAngle + (moveAngleVar != 0.f ? moveAngleVar * varianceAt(vi, 11) : 0.f);
					const float rad = (ang - 90.f) * 0.017453292f;   // (GD's float 0x3c8efa35, processAreaMoveGroupAction)
					ux = std::cos(rad);
					uy = std::sin(rad);
				}
				dx = md * k * ux;
				dy = md * k * uy;
			}
			if (dx == 0.f && dy == 0.f) continue;
			// moveAreaObject: onto the position and the area offset (+142 / +143) resetAreaObjectValues takes off
			auto moveOne = [&](GameObject* m) {
				const float mx = m->_lockX ? 0.f : dx;   // (moveAreaObject 0x33378a: x only when +0x2c8 is clear)
				if (mx == 0.f && dy == 0.f) return;
				gdMoveObject(m, mx, dy);
				if (m->_areaOff.x == 0.f && m->_areaOff.y == 0.f) pushMoved(m);
				m->_areaOff.x += mx;
				m->_areaOff.y += dy;
			};
			if (upass == 0) { moveOne(o); continue; }
			const std::vector<GameObject*>* members = unitMembers(units.repUnit[oi]);
			if (!members) continue;
			for (GameObject* m : *members)
			{
				if (!m) break;
				if (skipRep && m == o) continue;
				moveOne(m);
			}
		}
		}
	}
}

// ======================================== GD 2.2 advanced follow (3016) ========================================
namespace
{
	inline float cLen(float x, float y) { return std::sqrt(x * x + y * y); }
	inline float cAngle(float x, float y) { return std::atan2(y, x); }
	// GJBaseGameLayer::convertToClosestDirection (:428041): wrap into [-half, half]
	inline float closestDirection(float v, float half)
	{
		if (v < -half) v += std::ceil(std::floor(std::fabs(v) / half) * 0.5f) * (half + half);
		else if (v > half) v -= std::ceil(std::floor(std::fabs(v) / half) * 0.5f) * (half + half);
		return v;
	}
}

ax::Vec2 BaseGameLayer::getFollowSpeedVal(GameObject* object, int speedRef, int dirRef, float dir, float speed)
{
	float ang = (90.f - dir) * 0.017453292f;
	ax::Vec2 ref(0.f, 0.f);
	GameObject* o = speedRef > 0 ? tryGetObject(speedRef) : nullptr;
	if (o)
		ref = -o->gdMoveDelta();   // m_lastPosition (+0x4d0) - getRealPosition (vtable +0x4a8)
	else if (GameObject* d = dirRef > 0 ? tryGetObject(dirRef) : nullptr)
		ref = object->getRealPosition() - d->getRealPosition();
	if (ref.x != 0.f || ref.y != 0.f)
		ang += static_cast<float>(static_cast<double>(std::atan2f(ref.y, ref.x)) + 1.5707963267948966);
	return ax::Vec2(std::cos(ang), std::sin(ang)) * speed;
}

void BaseGameLayer::triggerAdvancedFollowEditCommand(GameObject* trig)
{
	auto* t = static_cast<EffectGameObject*>(trig);
	const int target = t->rg(t->_targetGroupId);
	const bool byControlID = t->pB(535);   // m_targetControlID (+0x69c)
	if (t->getID() == 3660)
	{
		if (!byControlID)
		{
			static const std::vector<GameObject*> none;
			auto git = _groups.find(target);
			modifyGroupPhysics(trig, git == _groups.end() ? none : git->second._objects);
			return;
		}
		// the instances with that control ID: through their target group's split (the lone objects, then the unit
		// representatives) when it has one, else their group
		for (const AdvFollowInst& inst : std::vector<AdvFollowInst>(_advFollows))
		{
			if (inst.controlId != target) continue;
			auto* f = static_cast<EffectGameObject*>(inst.trig);
			const TargetUnits& u = targetUnits(inst.group, f->pB(280), f->pB(281));
			if (u.any)
			{
				modifyGroupPhysics(trig, u.single);
				modifyGroupPhysics(trig, u.reps);
			}
			else if (auto git = _groups.find(inst.group); git != _groups.end())
				modifyGroupPhysics(trig, git->second._objects);
		}
		return;
	}
	// 3661: the new target - player 1 / player 2 / the camera (keys 138 / 200 / 201, +0x6a4..+0x6a6), else the centre
	// group (none: nothing changes); every instance of the group's 3016s, or with that control ID
	const int key = t->pB(138) ? -1 : t->pB(200) ? -2 : t->pB(201) ? -3 : t->rg(t->_centerGroupID);
	if (key == 0) return;
	if (!byControlID)
	{
		auto git = _groups.find(target);
		if (git == _groups.end()) return;
		for (GameObject* o : git->second._objects)
		{
			if (!o) break;
			if (o->getID() != 3016) continue;
			for (AdvFollowInst& inst : _advFollows)
				if (inst.trig == o) inst.objectKey = key;
		}
		return;
	}
	for (AdvFollowInst& inst : _advFollows)
		if (inst.controlId == target) inst.objectKey = key;
}

void BaseGameLayer::modifyGroupPhysics(GameObject* edit, const std::vector<GameObject*>& group)
{
	// the edit's fields as AdvancedFollowEditObject::customObjectSetup (0x49eb50) leaves them (GDObjectSetup.gen.inc)
	const auto* e = dynamic_cast<const gdf::AdvancedFollowEditObject*>(edit ? edit->gdFields() : nullptr);
	if (!e) return;
	for (GameObject* o : std::vector<GameObject*>(group))
	{
		if (!o) break;   // (GD's walk stops at a null entry)
		auto it = _advPhys.find(o);
		if (it == _advPhys.end()) continue;
		AdvPhys& ph = it->second;
		// m_modX / m_modY with their variances, then the start speed: three fast_rand draws for every follower
		const float mx = rand01() * e->m_modXVariance + e->m_modX;
		const float my = rand01() * e->m_modYVariance + e->m_modY;
		ph.vx *= mx;
		ph.vy *= my;
		// a start speed pushes it in the start direction (a fourth draw) through the references
		const float speed = rand01() * e->m_startSpeedVariance + e->m_startSpeed;
		if (speed != 0.f)
		{
			const float dir = rand01() * e->m_startDirectionVariance + e->m_startDirection;
			const ax::Vec2 v = getFollowSpeedVal(o, e->m_startSpeedReference, e->m_startDirectionReference, dir, speed);
			if (!e->m_xOnly) ph.vy += v.y;
			if (!e->m_yOnly) ph.vx += v.x;
		}
	}
}

void BaseGameLayer::addAdvancedFollow(GameObject* trig)
{
	// a firing while the instance runs changes nothing (the instance is the first start since a stop)
	for (const auto& f : _advFollows)
		if (f.trig == trig) return;
	auto* t = static_cast<EffectGameObject*>(trig);
	AdvFollowInst inst;
	inst.trig = trig;
	inst.remap = t->_activeRemap;
	{
		RemapScope rs_(trig, inst.remap);
		inst.group = t->rg(t->_targetGroupId);
		inst.objectKey = t->pB(138) ? -1 : t->pB(200) ? -2 : t->pB(201) ? -3 : t->rg(t->_centerGroupID);
	}
	inst.controlId = t->pI(534);
	_advFollows.push_back(std::move(inst));
}

// spawnParticleTrigger (:431433-431495 outer / :431315-431417 inner; dispatched :315049). Keys: 51 group of id-2065 objects to fire, 71 uniqueID to sit on,
// 547/548 position base, 549/550 spread, 551 add its rotation, 552/553 rotation, 554/555 scale. GD shares one [-1,1) draw; fxRand01 spares the physics RNG.
void BaseGameLayer::spawnParticleTrigger(GameObject* trig)
{
	auto* t = static_cast<EffectGameObject*>(trig);
	const int group = t->_targetGroupId;
	if (group <= 0) return;
	const float r01 = fxRand01() * 2.f - 1.f;
	float rot = t->pF(552) + r01 * t->pF(553);
	const float sc = t->pF(554) + r01 * t->pF(555);

	ax::Vec2 pos = t->getRealPosition();   // (real positions: an off-screen node is stale)
	if (const int tgt = t->pI(71); tgt > 0)
		for (GameObject* o : _allObjects)
			if (o && o->_uniqueID == tgt)
			{
				pos = o->getRealPosition();
				if (t->pB(551)) rot += o->getRotation();
				break;
			}
	pos.x += t->pF(547) + r01 * t->pF(549);
	pos.y += t->pF(548) + r01 * t->pF(550);

	const float s = sc == 0.f ? 1.f : sc;
	auto git = _groups.find(group);
	if (git == _groups.end()) return;
	GameObject* mo = tryGetMainObject(group);
	const ax::Vec2 moPos = mo ? mo->getRealPosition() : ax::Vec2(0.f, 0.f);
	for (GameObject* o : git->second._objects)
	{
		if (!o || o->getID() != 2065 || !o->_particle) continue;
		ax::Vec2 p = pos;
		if (mo)   // the particle sits at its own offset from the group pivot, turned by -rot and scaled
		{
			const ax::Vec2 d = o->getRealPosition() - moPos;
			const float a = -rot * 0.017453292f;
			const float c = std::cos(a), sn = std::sin(a);
			p = ax::Vec2((d.x * c - d.y * sn) * s, (d.x * sn + d.y * c) * s) + pos;
		}
		o->_particle->setPosition(p);
		o->updateParticleObjectTransform();              // GD applyParticleSettings (:306162)
		if (o->_particle->getDuration() < 0.f) o->_particle->setDuration(0.f);
		o->_particle->setRotation(o->getRotation() + rot);
		o->_particle->setScaleX(o->getScaleX() * s);
		o->_particle->setScaleY(o->getScaleY() * s);
		o->_particle->resetSystem();                     // GD resumeSystem after createParticle's stopSystem
	}
}

// generateTargetGroups (2.2081 0x224f60). Unless ignoreParent (280): a member P with parent groups (274) claims every object of each parent group g it lists
// (only g == group itself if it has a parent and P is it) for unit -g; rep = first group/area parent or P. ignoreLinked (281): linked member with a parent = rep. No rep: all alone.
const BaseGameLayer::TargetUnits& BaseGameLayer::targetUnits(int group, bool ignoreParent, bool ignoreLinked)
{
	const int key = ((ignoreLinked ? 1 : 0) + ((ignoreParent ? 1 : 0) + 10) * 10) * 1000000 + group;
	TargetUnits& u = _targetUnits[key];
	auto git = _groups.find(group);
	const uint32_t ver = git == _groups.end() ? 1u : git->second._objVer + 1u;
	if (u.ver == ver) return u;
	u = TargetUnits{};
	u.ver = ver;
	if (git == _groups.end()) return u;
	const auto& objs = git->second._objects;
	std::unordered_map<GameObject*, int> unitOf;
	unitOf.reserve(objs.size());
	for (GameObject* o : objs)
		if (o) unitOf[o] = o->_linkedGroup;
	std::unordered_map<int, GameObject*> rep;   // GD's dict268 (area parent preferred)
	std::unordered_map<int, GameObject*> repGP;   // GD's dict260 (group parent preferred)
	if (!ignoreParent)
	{
		GameObject* parentOfGroup = groupParent(group);
		for (GameObject* p : objs)
		{
			if (!p || p->_parentGroups.empty()) continue;
			for (int g : p->_parentGroups)
			{
				if (parentOfGroup && !(p == parentOfGroup && g == group)) continue;
				auto pit = _groups.find(g);
				if (pit != _groups.end())
					for (GameObject* q : pit->second._objects)
					{
						if (!q) continue;
						unitOf.erase(q);
						if (q->_groupParent || q->_areaParent || q == p)
						{
							GameObject*& r = rep[-g];
							if (!r || ((!r->_areaParent || q == p) && q->_areaParent)) r = q;
							GameObject*& r2 = repGP[-g];
							if (!r2 || ((!r2->_groupParent || q == p) && q->_groupParent)) r2 = q;
						}
					}
				if (auto rit = rep.find(-g); rit != rep.end()) unitOf[rit->second] = -g;
			}
		}
	}
	if (!ignoreLinked)
		for (GameObject* q : objs)
		{
			auto it = q ? unitOf.find(q) : unitOf.end();
			if (it == unitOf.end() || it->second <= 0 || !(q->_groupParent || q->_areaParent)) continue;
			GameObject*& r = rep[it->second];
			if (!r || (!r->_areaParent && q->_areaParent)) r = q;
			GameObject*& r2 = repGP[it->second];
			if (!r2 || (!r2->_groupParent && q->_groupParent)) r2 = q;
		}
	if (rep.empty()) return u;
	u.any = true;
	for (GameObject* q : objs)
	{
		auto it = q ? unitOf.find(q) : unitOf.end();
		if (it == unitOf.end()) continue;
		const int v = it->second;
		auto rit = v == 0 ? rep.end() : rep.find(v);
		if (rit == rep.end()) u.single.push_back(q);
		else if (rit->second == q) { u.reps.push_back(q); u.repUnit.push_back(v); u.repGroupParent.push_back(repGP[v]); }
	}
	return u;
}

// a unit's members: parent group -v's objects, or every object linked as v (GD +0xfc0)
const std::vector<GameObject*>* BaseGameLayer::unitMembers(int v)
{
	if (v < 0)
	{
		auto it = _groups.find(-v);
		return it == _groups.end() ? nullptr : &it->second._objects;
	}
	auto it = _linkedGroups.find(v);
	return it == _linkedGroups.end() ? nullptr : &it->second;
}

const BaseGameLayer::UnitsPar& BaseGameLayer::unitsPar(const TargetUnits& u)
{
	UnitsPar& p = _unitsPar[&u];
	// (signature: the units' version and every unit's rep, group parent and member list - its storage, size and group version)
	size_t sig = 1469598103934665603ull ^ u.ver;
	auto mix = [&](size_t v) { sig = (sig ^ v) * 1099511628211ull; };
	for (size_t r = 0; r < u.reps.size(); r++)
	{
		const std::vector<GameObject*>* m = unitMembers(u.repUnit[r]);
		mix((size_t)u.reps[r]);
		mix((size_t)u.repGroupParent[r]);
		mix((size_t)u.repUnit[r]);
		mix((size_t)(m ? m->data() : nullptr));
		mix(m ? m->size() : 0);
		if (u.repUnit[r] < 0)
			if (auto it = _groups.find(-u.repUnit[r]); it != _groups.end()) mix(it->second._objVer);
	}
	if (p.sig == sig && sig != 0) return p;
	p.sig = sig;
	p.ok = true;
	p.total = 0;
	p.effN.assign(u.reps.size(), 0);
	p.serialIdx.assign(u.reps.size(), {});
	std::vector<std::pair<const GameObject*, size_t>> all;   // (member, its unit)
	for (size_t r = 0; r < u.reps.size(); r++)
	{
		const std::vector<GameObject*>* m = unitMembers(u.repUnit[r]);
		if (!m) continue;
		size_t k = 0;
		while (k < m->size() && (*m)[k]) k++;   // (the serial loop stops at the first null)
		p.effN[r] = k;
		p.total += k;
		for (size_t i = 0; i < k; i++)
		{
			const GameObject* o = (*m)[i];
			// (a member whose pose touches something shared: posed on the main thread at its place - runPoseChunks' serialAt)
			if (o->_hasParticle || o->_particle || o->_lazyCombo || o->_lazy || o->_isUIObject)
			{
				p.serialIdx[r].push_back(i);
			}
			all.push_back({o, r});
		}
	}
	std::sort(all.begin(), all.end());
	for (size_t i = 1; p.ok && i < all.size(); i++)
		if (all[i].first == all[i - 1].first) p.ok = false;   // (in two units, or twice in one)
	auto unitOf = [&](const GameObject* o) -> long long {
		auto it = std::lower_bound(all.begin(), all.end(), std::make_pair(o, (size_t)0));
		return it != all.end() && it->first == o ? (long long)it->second : -1;
	};
	for (size_t r = 0; p.ok && r < u.reps.size(); r++)
	{
		const long long a = unitOf(u.reps[r]), b = unitOf(u.repGroupParent[r]);
		if ((a >= 0 && a != (long long)r) || (b >= 0 && b != (long long)r)) p.ok = false;
	}
	return p;
}

void BaseGameLayer::savePositionsReset()
{
	// resetLevelVariables (2.2081 :149782-149783): the save count and both clocks; the rings keep their old samples (a lookup
	// further back than this attempt's saves returns (0, 0) before reaching them)
	_savClock = _savLast = 0;
	_savCount = 0;
}

void BaseGameLayer::savePositionsPrepare()
{
	_savHist.clear();
	auto add = [&](int id) { _savHist.try_emplace(id, std::vector<ax::Vec2>(kSavLen, ax::Vec2(0.f, 0.f))); };
	add(-1);
	add(-2);
	for (GameObject* o : levelObjects())
	{
		if (!o || o->getID() != 3016) continue;
		auto* t = static_cast<EffectGameObject*>(o);
		if (t->pF(292) == 0.f && t->pF(293) == 0.f) continue;
		const int key = t->pB(138) ? -1 : t->pB(200) ? -2 : t->pB(201) ? -3 : t->_centerGroupID;
		if (key > 0) add(key);
	}
	savePositionsReset();
}

void BaseGameLayer::savePositionsAdvance(bool half)
{
	// processCommands (2.2081 0x239c60 :146489-146498): + roundf(m_timeWarp * 1000) a step, half of it (through float) on a
	// half step
	const float r = std::roundf(_timeWarp * 1000.f);
	if (!half) _savClock = _savClock + static_cast<uint32_t>(static_cast<int>(r));
	else _savClock = static_cast<uint32_t>(static_cast<long long>(static_cast<float>(static_cast<int>(r)) * 0.5f + static_cast<float>(_savClock)));
}

void BaseGameLayer::savePositionsStep()
{
	// GJBaseGameLayer::update (2.2091 0x34146e-0x34156e)
	if (_savLast != 0 && _savLast + 1000u > _savClock) return;
	_savLast = _savClock;
	++_savCount;
	for (auto& [id, ring] : _savHist)
	{
		ax::Vec2 v(0.f, 0.f);
		if (id == -1) { if (_player1) v = _player1->prevPos(); }
		else if (id == -2) { if (_player2) v = _player2->prevPos(); }
		else if (GameObject* o = tryGetMainObject(id)) v = o->_startPosition + o->_prevPosOffset;   // (+0x4d0)
		ring[static_cast<size_t>(_savCount % kSavLen)] = v;
	}
}

ax::Vec2 BaseGameLayer::savedPositionAt(int id, float delay)
{
	// 2.2091 0x3208b4-0x320b2e: ticks back = ceil(max(0, delay / dt - (clock - last save) / 1000)), the sample there and
	// the next, mixed by (ticks - that); not saved yet (or not tracked) -> (0, 0)
	const float since = static_cast<float>(static_cast<uint32_t>(_savClock - _savLast)) / 1000.f;
	const double raw = static_cast<double>(delay) / 0.004166666666666667 - static_cast<double>(since);
	const float f = static_cast<float>(0.0 > raw ? 0.0 : raw);
	const int ticks = static_cast<int>(std::ceilf(f));
	if (ticks >= _savCount) return ax::Vec2(0.f, 0.f);
	if (id > 0 && !tryGetMainObject(id)) return ax::Vec2(0.f, 0.f);
	auto it = _savHist.find(id);
	if (it == _savHist.end()) return ax::Vec2(0.f, 0.f);
	const auto& ring = it->second;
	int idx = _savCount % kSavLen - ticks;
	if (idx < 0) idx += kSavLen;
	const ax::Vec2 a = ring[static_cast<size_t>(idx)];
	const ax::Vec2 b = ring[static_cast<size_t>(idx + 1 < kSavLen ? idx + 1 : 0)];
	const ax::Vec2 d = b - a;
	return a + d * (static_cast<float>(ticks) - f);
}

// GD processAdvancedFollowAction (:453627); the delay (292, 293) reads the
// position history (getSavedPosition). processAdvancedFollowActions (2.2081 0x22f0e0): every instance in turn, dt x 240 (the time warp's factor).
void BaseGameLayer::processAdvancedFollows()
{
	if (_advFollows.empty()) return;
	for (auto& inst : _advFollows) processAdvancedFollowAction(inst, inst.started, _timeWarp);
}

// GJBaseGameLayer::processAdvancedFollowAction (2.2081 0x22f300): one instance's step (started: its start speed and
// direction are drawn already)
void BaseGameLayer::processAdvancedFollowAction(AdvFollowInst& inst, bool started, float dt)
{
	const int tick = GameObject::s_physTick;
	const float a4 = dt;
	auto* pl = PlayLayer::getInstance();
	auto* t = static_cast<EffectGameObject*>(inst.trig);
	RemapScope rs_(inst.trig, inst.remap);
	auto git = _groups.find(inst.group);
	if (git == _groups.end() || git->second._objects.empty()) return;

	// getSavedPosition (:453472) with no delay, of the instance's target (m_objectKey: set at the start, changed by a
	// re-target 3661): the player's node position (where the last tick ended), or the target group's main object
	ax::Vec2 tpLive(0.f, 0.f);
	if (inst.objectKey == -1) tpLive = _player1 ? _player1->getPosition() : tpLive;
	else if (inst.objectKey == -2) tpLive = (pl && pl->_isDualMode && _player2) ? _player2->getPosition() : (_player1 ? _player1->getPosition() : tpLive);
	else if (inst.objectKey == -3)
	{
		// getSavedPosition (2.2081 0x2192a0) target id -3 = the game state's camera position (layer +0x410, the corner
		// updateCamera writes): read in the move step, i.e. where the camera ended the last tick
		if (!pl) return;
		tpLive = pl->cameraPosition();
	}
	else
	{
		// the marker = tryGetMainObject(centre group), else the group's lowest-uid object (a 3016's
		// followed object resolves exactly like a 1347's)
		GameObject* mo = groupAnchorObject(inst.objectKey);
		if (!mo) return;
		tpLive = mo->getRealPosition();
	}

	const int mode = t->pI(367);
	const bool xOnly = t->pB(306), yOnly = t->pB(307), exclusive = t->pB(571), ignoreDisabled = t->pB(336);
	const bool targetDirection = t->pB(305);
	const float maxRange = t->pF(308), maxSpeed = t->pF(298);
	// (the trigger's fields, read once per step: each pF / pI / pB is a map lookup and a string parse; _props only change at
	// load)
	const float kSpeedVar = t->pF(301), kSpeed = t->pF(300), kDir = t->pF(563), kDirVar = t->pF(564);
	const int kSpeedRef = t->pI(560), kDirRef = t->pI(565), kStartMode = t->pI(572);
	const float kAccel = t->pF(334);
	const float kSteer = t->pF(316), kSpeedLow = t->pF(322), kSpeedHigh = t->pF(324), kSteerLow = t->pF(318), kSteerHigh = t->pF(320);
	const bool kUseLow = t->pB(337), kUseHigh = t->pB(338);
	const float kBrake = t->pF(326), kBrakeAngle = t->pF(328), kBrakeSpeed = t->pF(332), kBrakeSteer = t->pF(330);
	const float kFriction = t->pF(558), kNearDist = t->pF(359), kNearAccel = t->pF(357), kNearFriction = t->pF(561);
	const float kEasing = t->pF(361), kRotOffset = t->pF(364), kRotEasing = t->pF(363);
	// processAdvancedFollowAction (2.2081 0x22f300): with units, pass 0 steers the lone objects and pass 1 the
	// reps, each rep's step moving its whole unit (moveObjects on the unit's members); without, the group itself
	const TargetUnits& units = targetUnits(git->first, t->pB(280), t->pB(281));
	const int passes = units.any ? 2 : 1;
	for (int pass = 0; pass < passes; pass++)
	{
	const std::vector<GameObject*>& list = !units.any ? git->second._objects : pass == 0 ? units.single : units.reps;
	for (size_t li = 0; li < list.size(); li++)
	{
		GameObject* o = list[li];
		if (!o || o == inst.trig) continue;
		AdvPhys& ph = _advPhys[o];
		if (ph.lockTick >= tick) continue;   // an exclusive follow has it this tick
		if (ignoreDisabled && !o->_toggledOn) continue;
		// getSavedPosition(target, 292 + 293 x the object's variance 0) per object (2.2091 0x3380db-0x338118): a delay reads
		// the position history; the game skips a target at the origin
		ax::Vec2 tp = tpLive;
		{
			const float dv = t->pF(293);
			const float delay = (dv == 0.f ? 0.f : dv * varianceAt(varianceIndex(o), 0)) + t->pF(292);
			if (0.f < delay && inst.objectKey != -3) tp = savedPositionAt(inst.objectKey, delay);
		}
		if (tp.x == 0.f && tp.y == 0.f) continue;
		const ax::Vec2 op = o->getRealPosition();
		float dx = tp.x - op.x, dy = tp.y - op.y;
		const float dist = cLen(dx, dy);
		if (xOnly) dy = 0.f;
		else if (yOnly) dx = 0.f;
		if (maxRange != 0.f && dist > maxRange) continue;

		if (!started)
		{
			// start speed and direction come off the game's RNG once per instance, on its first object (2.2081
			// processAdvancedFollowAction +0x4c5/+0x546): speed always drawn, direction only if speed != 0; getFollowSpeedVal (:428158)
			float speed = rand01() * kSpeedVar + kSpeed;
			float sdir = kDir;
			if (speed != 0.f) sdir = rand01() * kDirVar + kDir;
			if (speed != 0.f)
			{
				const ax::Vec2 sv = getFollowSpeedVal(o, kSpeedRef, kDirRef, sdir, speed);
				const float sx = sv.x, sy = sv.y;
				const int startMode = kStartMode;
				if (ph.lastTick != 0 && startMode != 1)
				{
					if (startMode == 2)
					{
						if (!xOnly) ph.vy += sy;
						if (!yOnly) ph.vx += sx;
					}
				}
				else
				{
					if (!xOnly) ph.vy = sy;
					if (!yOnly) ph.vx = sx;
				}
			}
			inst.started = true;
		}
		ph.lastTick = tick;
		if (exclusive) ph.lockTick = tick;
		float accel = kAccel * 0.01f;

		if (mode == 2)
		{
			// steering: turn the velocity toward the target at an eased rate, brake when the turn is too sharp
			float nx = 1.f, ny = 0.f;
			if (const float l = cLen(dx, dy); l != 0.f) { nx = dx / l; ny = dy / l; }
			if (ph.dirX == 0.f && ph.dirY == 0.f) { ph.dirX = nx; ph.dirY = ny; }
			float steer = kSteer * 0.01f;
			const float speed = std::fabs(cLen(ph.vx, ph.vy));
			const float speedLow = kSpeedLow, speedHigh = kSpeedHigh;
			if (kUseLow && speed <= speedLow) steer = kSteerLow * 0.01f;
			else if (kUseHigh && speed >= speedHigh && speedHigh > 0.f) steer = kSteerHigh * 0.01f;
			const float brake = kBrake * 0.01f;
			const float brakeAng = kBrakeAngle * 0.017453292f;   // (GD's float 0x3c8efa35, 2.2081 0x22fb07)
			const float want = closestDirection(cAngle(nx, ny) - cAngle(ph.dirX, ph.dirY), 3.1416f);
			if (brake > 0.f && std::fabs(want) > brakeAng && speed > kBrakeSpeed) steer = kBrakeSteer * 0.01f;
			float turn = ph.steer + (steer - ph.steer) / 10.f;
			ph.steer = turn;
			if (want < 0.f) { turn = -turn; if (turn < want) turn = want; }
			else if (turn > want) turn = want;
			if (turn != 0.f)
			{
				const float c = std::cos(turn * a4), s = std::sin(turn * a4);
				const float vx = ph.vx, vy = ph.vy;
				if (!xOnly) ph.vy = vx * s + vy * c;
				if (!yOnly) ph.vx = vx * c - vy * s;
				const float na = cAngle(ph.dirX, ph.dirY) + turn * a4;
				ph.dirX = std::cos(na);
				ph.dirY = std::sin(na);
			}
			if (brake > 0.f && std::fabs(want - turn) - brakeAng > 0.f)
			{
				auto toward0 = [&](float v, float d) {   // v minus at most |brake*d*a4|, never past 0
					float m = std::fabs(brake * d * a4);
					if (v < 0.f) { m = -m; if (v >= m) m = v; }
					else if (v <= m) m = v;
					return v - m;
				};
				const float vx = ph.vx, vy = ph.vy;
				if (!xOnly) ph.vy = toward0(vy, ph.dirY);
				if (!yOnly) ph.vx = toward0(vx, ph.dirX);
				accel = 0.f;
			}
			const float px = targetDirection ? nx : ph.dirX, py = targetDirection ? ny : ph.dirY;
			if (!xOnly) ph.vy += accel * py * a4;
			if (!yOnly) ph.vx += accel * px * a4;
		}
		else
		{
			if (mode == 1)
			{
				// accelerate toward the target against a friction, both eased toward their "near" values
				float fr = kFriction * 0.01f;
				float nx = 1.f, ny = 0.f;
				if (const float l = cLen(dx, dy); l != 0.f) { nx = dx / l; ny = dy / l; }
				const float nearDist = kNearDist;
				if (nearDist > 0.f && dist < nearDist)
				{
					const float k = 1.f - dist / nearDist;
					accel = accel + k * (kNearAccel * 0.01f - accel);
					fr = fr + k * (kNearFriction * 0.01f - fr);
				}
				if (fr != 0.f)
				{
					const float vx = ph.vx - ph.vx * (fr * a4), vy = ph.vy - ph.vy * (fr * a4);
					if (!xOnly) ph.vy = vy;
					if (!yOnly) ph.vx = vx;
				}
				const float vx = ph.vx + nx * (accel * a4), vy = ph.vy + ny * (accel * a4);
				if (!xOnly) ph.vy = vy;
				if (!yOnly) ph.vx = vx;
			}
			else
			{
				// mode 0: close 1/easing of the gap every tick (all of it at easing <= 1)
				const float easing = kEasing;
				const float div = easing <= 1.f ? 1.f : easing;
				if (!xOnly) ph.vy = dy * (1.f / div);
				if (!yOnly) ph.vx = dx * (1.f / div);
			}
			// the heading eases toward the direction of motion
			if (dist >= kRotOffset) ph.angle = cAngle(ph.vx, ph.vy);
			const float re = kRotEasing <= 1.f ? 1.f : kRotEasing;
			const float cur = cAngle(ph.dirX, ph.dirY);
			const float na = cur + closestDirection(ph.angle - cur, 3.1416f) / re;
			ph.dirX = std::cos(na);
			ph.dirY = std::sin(na);
		}
		// max speed, then the move itself
		float sp = cLen(ph.vx, ph.vy);
		if (xOnly) sp = std::fabs(ph.vx);
		else if (yOnly) sp = std::fabs(ph.vy);
		if (maxSpeed > 0.f && sp > maxSpeed)
		{
			const float k = maxSpeed / sp;
			if (xOnly) ph.vx *= k;
			else if (yOnly) ph.vy *= k;
			else { ph.vx *= k; ph.vy *= k; }
		}
		float mx = ph.vx * a4, my = ph.vy * a4;
		if (xOnly) my = 0.f;
		else if (yOnly) mx = 0.f;
		if (mx == 0.f && my == 0.f) continue;
		if (pass == 1)
		{
			if (const auto* members = unitMembers(units.repUnit[li]))
				for (GameObject* m : *members)
					if (m) gdMoveObject(m, m->_lockX ? 0.f : mx, my);   // (moveObjects: +0x2c8)
		}
		else gdMoveObject(o, o->_lockX ? 0.f : mx, my);
	}
	}
}


// ======================================== GD 2.2 scale trigger (2067) ========================================
void BaseGameLayer::addScaleAction(GameObject* trig)
{
	// (GD's transform command copies its target / centre group at creation, triggerTransformCommand :423422)
	auto* t = static_cast<EffectGameObject*>(trig);
	ScaleAct a;
	a.trig = trig;
	// (triggerActivated's RemapGuard has already put the remapped ids into _targetGroupId / _centerGroupID)
	a.target = t->_targetGroupId;
	a.centre = t->_centerGroupID > 0 ? t->_centerGroupID : 0;
	// triggerTransformCommand (:423422): authored factors (0 -> 1), then key 153/154's reciprocals, then key 577's division by the centre
	// object's accumulated factor (GD m_scaleX / authored scale = _trScale); stored as doubles (+0xf0 / +0xf8). Key 133 = "only move" (+288 branch).
	a.sx = t->pF(150, 1.f);
	a.sy = t->pF(151, 1.f);
	if (a.sx == 0.0) a.sx = 1.0;
	if (a.sy == 0.0) a.sy = 1.0;
	if (t->pB(153)) a.sx = 1.0 / a.sx;
	if (t->pB(154)) a.sy = 1.0 / a.sy;
	if (t->pB(577) && a.centre > 0)
		if (GameObject* m = tryGetMainObject(a.centre))
		{
			const double mx = m->_trScale.x, my = m->_trScale.y;
			if (mx != 0.0) a.sx = (a.sx - 1.0) / mx + 1.0;
			if (my != 0.0) a.sy = (a.sy - 1.0) / my + 1.0;
		}
	a.onlyMove = t->pB(133);
	// key 452: TransformTriggerGameObject::customObjectSetup (0x5531xx) +0x753 -> triggerTransformCommand copies it to the
	// command's +0x122, which processTransformActions (0x22c680) reads: scale in the centre object's rotated frame
	a.centreFrame = t->pB(452);
	_scaleActs.push_back(a);
}

// processTransformActions (:440085): members are posed through GD's FLOAT cocos2d node chain (layer +0x8c8..+0x8e8)
// and decomposed back. Float CRT cosf / sinf / atan2f on purpose: GD's rounding residue is visible in levels, keep it.
#if defined(__clang__)
#pragma clang fp contract(off)   // (GD's x64 SSE code has no fused multiply-adds; arm64 clang would contract)
#endif
namespace
{
	struct GDAff { float a, b, c, d, tx, ty; };

	// CCAffineTransformConcat(t1, t2): t1 then t2
	GDAff gdConcat(const GDAff& t1, const GDAff& t2)
	{
		return {t1.a * t2.a + t1.b * t2.c, t1.a * t2.b + t1.b * t2.d, t1.c * t2.a + t1.d * t2.c, t1.c * t2.b + t1.d * t2.d,
				t1.tx * t2.a + t1.ty * t2.c + t2.tx, t1.tx * t2.b + t1.ty * t2.d + t2.ty};
	}

	// CCNode::nodeToParentTransform for a plain node (anchor 0, no skew): rotation X / Y, scale X / Y, position
	GDAff gdNodeTransform(float x, float y, float rotX, float rotY, float scX, float scY)
	{
		float cx = 1.f, sx = 0.f, cy = 1.f, sy = 0.f;
		if (rotX != 0.f || rotY != 0.f)
		{
			const float radX = -(rotX * 0.01745329252f);
			cx = std::cos(radX);
			sx = std::sin(radX);
			if (rotX == rotY) { cy = cx; sy = sx; }
			else
			{
				const float radY = -(rotY * 0.01745329252f);
				cy = std::cos(radY);
				sy = std::sin(radY);
			}
		}
		return {cy * scX, sy * scX, -sx * scY, cx * scY, x, y};
	}
}

namespace
{
	// (a group's members fit for the pool - no repeat, nothing order-sensitive or shared - and pointer-sorted, per list version)
	struct PoseSafe
	{
		uint32_t serial = 0, ver = 0;
		const void* data = nullptr;
		size_t n = 0;
		bool ok = false;
		int why = 0;   // (perf log: unfit because 1 extended, 2 has a particle, 3 particle, 4 lazy, 5 UI, 6 repeated)
		std::vector<const GameObject*> sorted;
		std::vector<size_t> serialIdx;   // (members posed on the main thread, runPoseChunks' serialAt)
	};
	std::unordered_map<const GroupProperties*, PoseSafe> s_poseSafe;
	// (processScaleActions' batch decisions, by position in the tick, and the queue's sorted members)
	struct PosePlanEnt
	{
		const void* group;
		uint32_t ver;
		const void* centre;
		size_t n;
		int kind;
		bool flush;
	};
	std::vector<PosePlanEnt> s_posePlan;
	size_t s_posePlanPos = 0;
	bool s_posePlanLive = false;
	uint32_t s_posePlanSerial = 0;
	std::vector<const GameObject*> s_poseBatch;
	bool s_poseBatchValid = true;
	bool s_poseAdmitWasLive = false;   // (admitPoseJob -> pushPoseJob: the plan was being followed)
}

// processTransformActions (2.2081 0x22c680), one member under the command's chain W: the position change, then the
// decomposed scale / rotation (transformGroup's pose; also flushPoseJobs' batched commands, on the pool)
void BaseGameLayer::poseMember(GameObject* o, const PoseJob& j)
{
	const GDAff W{j.W[0], j.W[1], j.W[2], j.W[3], j.W[4], j.W[5]};
	const ax::Vec2 c(j.cx, j.cy);
	const ax::Vec2 claimMove(j.claimMoveX, j.claimMoveY);
	const float claimRotY = j.claimRotY;
	const bool onlyMove = j.onlyMove;
	constexpr float kDeg = 57.29578f;
	const ax::Vec2 ad = o->_areaScaleD;
	// processTransformActions (2.2081 0x22c680): the member's DOUBLE position (+0x3b8 / +0x3c0) less its (float) area offset, posed at
	// (float)(that - centre); new double = (float)(tx + claimed move) - that + position, so the position snaps to float every step.
	const ax::Vec2 p = o->getRealPosition();
	const double xd = o->_isUIObject ? (double)p.x : o->gdPosXD(), yd = o->_isUIObject ? (double)p.y : o->gdPosYD();
	const double px = xd - (double)o->_areaOff.x, py = yd - (double)o->_areaOff.y;
	// the logical rotation: fVar23 = (+0x3d4 + +0x2a8) - +0x2ac, fVar27 = (+0x3d8 + +0x2b0) - +0x2b4 (no area turn, no auto-spin).
	// A node angle disagreeing with start + accumulator by more than float noise is read from the node.
	const float st0x = o->_hasRotSkew ? o->_rotSkew.x : o->_startRotation, st0y = o->_hasRotSkew ? o->_rotSkew.y : o->_startRotation;
	const float nodeRx = o->getRotationSkewX() - o->_areaRotOff - o->_spinAcc, nodeRy = o->getRotationSkewY() - o->_areaRotOff - o->_areaRotOffY - o->_spinAcc;
	const float accRx = (st0x + o->_trRot) - o->_areaRotOff, accRy = (st0y + o->_trRotY) - (o->_areaRotOff + o->_areaRotOffY);
	// (|a - b| < 0.01: fmod leaves it as it is and the answer is yes - the common case, without the fmod)
	auto angClose = [](float a, float b) {
		const float ad = std::fabs(a - b);
		if (ad < 0.01f) return true;
		float d = std::fmod(ad, 360.f);
		return std::min(d, 360.f - d) < 0.01f;
	};
	const bool accOk = angClose(accRx, nodeRx) && angClose(accRy, nodeRy);
	const float rx = accOk ? accRx : nodeRx, ry = accOk ? accRy : nodeRy;
	// the node is posed at the scale WITHOUT this tick's area-scale delta (+0x488 - +0x2c0), and the delta is added back
	// onto the decomposed result ((new - live) + area), so a group scale never multiplies the area inflation
	const float ssx = std::fabs(o->_startScale.x), ssy = std::fabs(o->_startScale.y);
	const float scX = ssx * o->_trScale.x - ssx * ad.x, scY = ssy * o->_trScale.y - ssy * ad.y;
	const GDAff M = gdConcat(gdNodeTransform((float)(px - (double)c.x), (float)(py - (double)c.y), rx, ry, scX, scY), W);
	const double nxd = ((double)(M.tx + claimMove.x) - px) + xd, nyd = ((double)(M.ty + claimMove.y) - py) + yd;
	const float dx = (float)(nxd - xd), dy = (float)(nyd - yd);
	if (dx != 0.f || dy != 0.f)
	{
		gdMoveObject(o, dx, dy);
		o->_rotAcc += ax::Vec2(dx, dy);
		wakeObject(o);
	}
	if (!o->_isUIObject)
	{
		o->syncOffD();
		o->_offDX = nxd - (double)o->_startPosition.x;
		o->_offDY = nyd - (double)o->_startPosition.y;
	}
	if (onlyMove)
	{
		// (+0x120: the claimed turn without Lock Object Rotation, added as is - X, Y and addRotation)
		if (claimRotY != 0.f)
		{
			wakeObject(o);
			o->addRotation(claimRotY);
			o->_trRot += claimRotY;
			o->_trRotY += claimRotY;
		}
		return;
	}
	const float sx = std::sqrt(M.b * M.b + M.a * M.a), sy = std::sqrt(M.c * M.c + M.d * M.d);
	const float nrx = -(std::atan2(M.d, M.c) * kDeg - 90.f), nry = -(std::atan2(M.b, M.a) * kDeg);
	const float drx = nrx - rx, dry = nry - ry;
	wakeObject(o);
	if (ssx != 0.f) o->_trScale.x = sx / ssx + ad.x;
	if (ssy != 0.f) o->_trScale.y = sy / ssy + ad.y;
	o->_trScaleWorld = true;
	// +0x2a8 += nrx - fVar23, +0x2b0 += nry - fVar27, then setRRotation(0) (2.2081 0x197d70, vtable +0x520): X = +0x3d4 +
	// +0x2a8, Y = +0x3d8 + +0x2b0, setRotation(X) when equal, else setRotationX / setRotationY
	if (drx != 0.f || dry != 0.f)
	{
		o->_trRot += drx;   // the physics turn follows rotation X (calculateOrientedBox after the rotation write)
		o->_trRotY += dry;
		if (accOk)
		{
			o->syncRotFields();
			const float X = st0x + o->_trRot, Y = st0y + o->_trRotY;
			// (OpenDash's auto-spin rides on the node angle: kept on top)
			const float nx2 = o->_spinAcc != 0.f ? X + o->_spinAcc : X, ny2 = o->_spinAcc != 0.f ? Y + o->_spinAcc : Y;
			if (X == Y) o->setRotation(nx2);
			else
			{
				o->setRotationSkewX(nx2);
				o->setRotationSkewY(ny2);
			}
		}
		else if (drx == dry)
			o->addRotation(drx);
		else
		{
			o->setRotationSkewX(o->getRotationSkewX() + drx);
			o->setRotationSkewY(o->getRotationSkewY() + dry);
		}
	}
}

// GJBaseGameLayer::processTransformActions (2.2081 0x22c680), one command's tick: scale (ox, oy) -> (nx, ny). Used by
// the scale trigger 2067 and by keyframe scale (always in the main object's rotated frame).
bool BaseGameLayer::transformGroup(int target, GameObject* centre, double nx, double ny, double ox, double oy, bool centreFrame, bool onlyMove,
								   int centreGroup, float kfRot, ax::Vec2 kfMove, bool moveBlocked, bool* kfMoveTaken)
{
	if (kfMoveTaken) *kfMoveTaken = false;
	auto git = _groups.find(target);
	if (git == _groups.end()) return false;
	// no centre: each object's OWN scale (+0x488/+0x48c, area delta included) += (float)(s * new/old - s) - no position
	// change, no rotation decomposition, so a flip stays a negative scale
	if (!centre)
	{
		if (onlyMove) return false;
		if (_poseBatching)
		{
			posePlanStep(&git->second, git->second._objVer, nullptr, git->second._objects.size(), 1);   // (posed here and now)
			flushPoseJobs();
		}
		const double rx = nx / ox, ry = ny / oy;
		for (GameObject* o : git->second._objects)
		{
			if (!o) continue;
			wakeObject(o);
			const float ssx = std::fabs(o->_startScale.x), ssy = std::fabs(o->_startScale.y);
			// (a zero delta leaves +0x488 as it is - OpenDash's ratio round trip would not)
			if (ssx != 0.f)
			{
				const float s = ssx * o->_trScale.x, d = (float)((double)s * rx - (double)s);
				if (d != 0.f) o->_trScale.x = (s + d) / ssx;
			}
			if (ssy != 0.f)
			{
				const float s = ssy * o->_trScale.y, d = (float)((double)s * ry - (double)s);
				if (d != 0.f) o->_trScale.y = (s + d) / ssy;
			}
			o->_trScaleWorld = false;
		}
		return false;
	}
	// (on the pool: each member's pose touches only that member and shared effects are merged in member order. Only inside
	// processMoveActions' deferred refile window, for a group with no repeated entry and no order-sensitive, shared or UI member)
	const std::vector<GameObject*>& members = git->second._objects;
	g_odMvN[0]++;
	g_odMvN[1] += members.size();
	static const size_t minPar = 256;
	const bool poolable = _deferRefile && OdPool::get().threads() > 1;
	PoseSafe* sf = nullptr;
	if (poolable && (_poseBatching || members.size() >= minPar))
	{
		PoseSafe& s = s_poseSafe[&git->second];
		if (s.serial != _poseSerial || s.ver != git->second._objVer || s.data != members.data() || s.n != members.size())
		{
			bool ok = true;
			s.why = 0;
			s.sorted.clear();
			s.sorted.reserve(members.size());
			s.serialIdx.clear();
			for (size_t i = 0; i < members.size(); i++)
			{
				GameObject* o = members[i];
				if (!o) continue;
				// (a member whose pose touches something shared - its particle node, a lazy combination, a UI pin, the extended
				// list without its deferral: posed on this thread in member order, runPoseChunks' serialAt)
				if (o->_hasParticle || o->_particle || o->_lazyCombo || o->_lazy || o->_isUIObject)
				{
					if (s.why == 0) s.why = o->_inExtendedList ? 1 : o->_hasParticle ? 2 : o->_particle ? 3 : (o->_lazyCombo || o->_lazy) ? 4 : 5;
					s.serialIdx.push_back(i);
				}
				s.sorted.push_back(o);
			}
			if (ok)
			{
				std::sort(s.sorted.begin(), s.sorted.end());
				ok = std::adjacent_find(s.sorted.begin(), s.sorted.end()) == s.sorted.end();
				if (!ok) s.why = 6;
			}
			if (!ok) s.sorted.clear();
			s.serial = _poseSerial;
			s.ver = git->second._objVer;
			s.data = members.data();
			s.n = members.size();
			s.ok = ok;
		}
		sf = &s;
	}
	// (the batch decision comes BEFORE the claims and the centre read below - admitPoseJob: a queued command that poses the
	// centre is posed first)
	const bool batchIt = _poseBatching && sf && sf->ok;
	if (batchIt) admitPoseJob(&git->second, git->second._objVer, centre, members.size(), &sf->sorted);
	else if (_poseBatching)
	{
		g_odMvN[sf ? 23 : 24] += members.size();
		if (sf) g_odMvN[32 + sf->why] += members.size();   // (perf log: why the group is unfit)
		posePlanStep(&git->second, git->second._objVer, centre, members.size(), 1);   // (a command posed here and now)
		flushPoseJobs();
	}
	// processTransformActions with a centre object: claimRotationAction (2.2081 0x22d9a0) and claimMoveAction (0x22dbe0)
	// take the group's unclaimed rotations and move node, posed in this same write.
	float claimRotX = 0.f, claimRotY = 0.f;
	ax::Vec2 claimMove(0.f, 0.f);
	const bool claiming = centreGroup >= 0 && centre && _effectManager;
	// (ign, 2.2091 0x3354f9-0x335569: the group has no static object - the rotations' optimized deltas, +0xa8 - +0x118,
	// and the node's optimized move)
	const bool claimIgn = claiming && !groupHasStatic(git->second);
	if (claiming)
	{
		g_odMvN[12] += _effectManager->_activeRotateActions.size();
		for (auto& rot : _effectManager->_activeRotateActions)
			if (rot.groupID == target && rot.centerGroupID == centreGroup && !rot.claimed && rot.inBucket)   // (claimRotationAction: the bucket)
			{
				rot.claimed = true;
				const float d = claimIgn ? rot.deltaOpt : rot.deltaDeg;
				claimRotX = d + claimRotX;
				if (!rot.lockRotation) claimRotY = d + claimRotY;
			}
		// (the key's temp rotation command, registered after the triggers' ones; a temp command never has +0xb8 set)
		if (kfRot != 0.f)
		{
			claimRotX = kfRot + claimRotX;
			claimRotY = kfRot + claimRotY;
		}
		auto mit = _effectManager->_activeMoveActions.find(target);
		CCMoveNode* node = mit != _effectManager->_activeMoveActions.end() ? mit->second : nullptr;
		// (getMoveCommandNode creates the node for a non-zero key move)
		if (!moveBlocked && !_blockedMoves.contains(target) && !_claimedMoves.contains(target) && (node || kfMove.x != 0.f || kfMove.y != 0.f))
		{
			_claimedMoves.insert(target);
			// (moveGroupMembers' static test: a promoted decoration or a non-decoration is in the static list)
			const bool anyStatic = !claimIgn;
			const CCMoveNode::DPoint nd = node ? (anyStatic ? node->_newPosStatic : node->_newPosOptimized) : CCMoveNode::DPoint{};
			if (node && anyStatic)
				for (GroupCommandObject* mc : node->_cmds) mc->_optPendX = mc->_optPendY = 0.0;   // (claimMoveAction 0x336780)
			// (the node sums in double: +0x38 += (double)key move; the claim hands out (float) of it)
			claimMove = ax::Vec2((float)(nd.x + (double)kfMove.x), (float)(nd.y + (double)kfMove.y));
			if (kfMoveTaken) *kfMoveTaken = true;
		}
	}
	// the chain: cr = the centre object's rotation X when command +0x122 is set (scale key 452; always for keyframes).
	// The claimed rotation (X sum) is posed in 0x119: R(claimed + cr).
	const ax::Vec2 cp = centre->getRealPosition();
	const double cxd = centre->_isUIObject ? (double)cp.x : centre->gdPosXD(), cyd = centre->_isUIObject ? (double)cp.y : centre->gdPosYD();
	const ax::Vec2 c((float)(cxd - (double)centre->_areaOff.x), (float)(cyd - (double)centre->_areaOff.y));   // local_168
	const float cr = centreFrame ? centre->getRotationSkewX() + 0.f : 0.f;
	const GDAff t119 = gdNodeTransform(c.x, c.y, claimRotX + cr, claimRotX + cr, (float)nx, (float)ny);
	const GDAff t11b = gdNodeTransform(0.f, 0.f, 0.f, 0.f, (float)(1.0 / ox), (float)(1.0 / oy));
	const GDAff t11c = gdNodeTransform(0.f, 0.f, -cr, -cr, 1.f, 1.f);
	// nodeToWorldTransform(0x11c): 0x11c, then 0x11b, 0x11a (no skew: identity), 0x119, the layer (identity)
	const GDAff W = gdConcat(gdConcat(t11c, t11b), t119);
	PoseJob job;
	job.W[0] = W.a; job.W[1] = W.b; job.W[2] = W.c; job.W[3] = W.d; job.W[4] = W.tx; job.W[5] = W.ty;
	job.cx = c.x;
	job.cy = c.y;
	job.claimMoveX = claimMove.x;
	job.claimMoveY = claimMove.y;
	job.claimRotY = claimRotY;
	job.onlyMove = onlyMove;
	job.members = &members;
	if (batchIt)
	{
		job.group = &git->second;
		job.ver = git->second._objVer;
		job.centre = centre;
		job.sorted = &sf->sorted;
		job.serialIdx = &sf->serialIdx;
		pushPoseJob(job);
		return claiming;
	}
	if (!(sf && sf->ok && members.size() >= minPar))
	{
		MvLap l_(&g_odMvMs[6]);
		for (size_t i = 0; i < members.size(); i++)
		{
			prefetchMoveAhead(members, i, _hot);   // (memory latency only: no effect on the result)
			if (GameObject* o = members[i]) poseMember(o, job);
		}
		return claiming;
	}
	g_odMvN[2]++;
	g_odMvN[11] += members.size();
	MvLap parLap_(&g_odMvMs[7]);
	runPoseChunks(members.size(), 64, [&](size_t b, size_t e) {
		for (size_t i = b; i < e; i++)
			if (GameObject* o = members[i]) poseMember(o, job);
	}, &sf->serialIdx);
	return claiming;
}

// processScaleActions' batch (_poseBatching): a command joins the queue unless a queued command poses one of its members or its centre;
// then the queue is posed first, before the command reads its centre (admitPoseJob). Decisions are kept per tick position while the sequence matches.
void BaseGameLayer::posePlanStep(const void* group, uint32_t ver, const void* centre, size_t n, int kind,
								 const std::vector<const GameObject*>* sorted, bool* flush)
{
	PosePlanEnt key{group, ver, centre, n, kind, false};
	auto same = [&](const PosePlanEnt& p) { return p.group == key.group && p.ver == key.ver && p.centre == key.centre && p.n == key.n && p.kind == key.kind; };
	if (s_posePlanLive && s_posePlanSerial == _poseSerial && s_posePlanPos < s_posePlan.size() && same(s_posePlan[s_posePlanPos]))
	{
		if (flush) *flush = s_posePlan[s_posePlanPos].flush;
		s_posePlanPos++;
		return;
	}
	s_posePlanLive = false;
	s_posePlanSerial = _poseSerial;
	s_posePlan.resize(std::min(s_posePlan.size(), s_posePlanPos));
	if (sorted && flush)
	{
		// the queue's members, pointer-sorted (rebuilt when the cached plan was followed up to here)
		if (!s_poseBatchValid)
		{
			s_poseBatch.clear();
			for (const PoseJob& q : _poseJobs) s_poseBatch.insert(s_poseBatch.end(), q.sorted->begin(), q.sorted->end());
			std::sort(s_poseBatch.begin(), s_poseBatch.end());
			s_poseBatchValid = true;
		}
		bool conflict = std::binary_search(s_poseBatch.begin(), s_poseBatch.end(), static_cast<const GameObject*>(centre));
		const auto& js = *sorted;
		for (size_t a = 0, b = 0; !conflict && a < js.size() && b < s_poseBatch.size();)
		{
			if (js[a] < s_poseBatch[b]) a++;
			else if (s_poseBatch[b] < js[a]) b++;
			else conflict = true;
		}
		*flush = conflict;
		key.flush = conflict;
	}
	s_posePlan.push_back(key);
	s_posePlanPos++;
}

// (before the command reads anything: the queue posed first when it conflicts)
void BaseGameLayer::admitPoseJob(const void* group, uint32_t ver, const GameObject* centre, size_t n, const std::vector<const GameObject*>* sorted)
{
	bool flush = false;
	s_poseAdmitWasLive = s_posePlanLive;
	posePlanStep(group, ver, centre, n, 0, sorted, &flush);
	if (flush) flushPoseJobs();
}

// (after the command's chain: queued)
void BaseGameLayer::pushPoseJob(const PoseJob& job)
{
	const bool wasLive = s_poseAdmitWasLive;
	_poseJobs.push_back(job);
	// (the queue's sorted members: kept up to date only once decisions are being computed again)
	if (wasLive && s_posePlanLive) s_poseBatchValid = false;
	else if (s_poseBatchValid)
	{
		const size_t m = s_poseBatch.size();
		s_poseBatch.insert(s_poseBatch.end(), job.sorted->begin(), job.sorted->end());
		std::inplace_merge(s_poseBatch.begin(), s_poseBatch.begin() + m, s_poseBatch.end());
	}
}

void BaseGameLayer::flushPoseJobs()
{
	s_poseBatch.clear();
	s_poseBatchValid = true;
	if (_poseJobs.empty()) return;
	static std::vector<size_t> off, ser;
	off.clear();
	ser.clear();
	size_t n = 0;
	for (const PoseJob& j : _poseJobs)
	{
		off.push_back(n);
		if (j.serialIdx)
			for (size_t k : *j.serialIdx) ser.push_back(n + k);
		n += j.members->size();
	}
	g_odMvN[13]++;
	g_odMvN[14] += n;
	MvLap lap_(&g_odMvMs[9]);
	runPoseChunks(n, 64, [&](size_t b, size_t e) {
		size_t ji = (size_t)(std::upper_bound(off.begin(), off.end(), b) - off.begin()) - 1;
		size_t mi = b - off[ji];
		for (size_t i = b; i < e; i++)
		{
			while (mi >= _poseJobs[ji].members->size()) { ji++; mi = 0; }
			if (GameObject* o = (*_poseJobs[ji].members)[mi]) poseMember(o, _poseJobs[ji]);
			mi++;
		}
	}, &ser);
	_poseJobs.clear();
}

void BaseGameLayer::processScaleActions(float dt)
{
	odwake::PoseScope pose_;   // (a transform changes its members' position / rotation / scale only: pose-only wakes)
	// the tick's commands batched on the pool (transformGroup queues, flushPoseJobs poses)
	struct BatchGuard
	{
		BaseGameLayer* b;
		~BatchGuard() { if (b) { b->flushPoseJobs(); b->_poseBatching = false; } }
	} batchGuard_{nullptr};
	if (_deferRefile && OdPool::get().threads() > 1)
	{
		_poseBatching = true;
		batchGuard_.b = this;
		s_posePlanPos = 0;
		s_posePlanLive = true;
		s_poseBatch.clear();
		s_poseBatchValid = true;
	}
	for (size_t i = 0; i < _scaleActs.size();)
	{
		ScaleAct& a = _scaleActs[i];
		// the +0x72 pass (prepareMoveActions 0x25f3f0: a done (+0x70) command gets +0x72, one set already gets +0x1b1 = dropped; a Stop sets
		// +0x72, controlActionsForTrigger 0x25e3b0): no step, previous = current; processTransformActions runs it anyway (local_188 = +0x72).
		if (a.lastPass)
		{
			transformGroup(a.target, a.centre > 0 ? tryGetMainObject(a.centre) : nullptr, a.kx, a.ky, a.kx, a.ky, a.centreFrame, a.onlyMove, a.centre);
			_scaleActs.erase(_scaleActs.begin() + i);
			continue;
		}
		auto* t = static_cast<EffectGameObject*>(a.trig);
		const double sx = a.sx, sy = a.sy;   // resolved once at activation (addScaleAction)
		const float dur = t->pF(10, 0.f);
		// GroupCommandObject2 (type 4, triggerTransformCommand 0x21f4c0), step 0x257900: the eased clock skips the FIRST step (+0x1b0); progress =
		// clamp(clock / max(duration, 1.19e-7)) (updateAction 0x2579d0); done once 0 < clock && duration <= clock (a tween runs a tick late).
		if (a.skipFirst) a.skipFirst = false;
		else a.el += dt;
		const double prog = static_cast<double>(a.el) / std::max(static_cast<double>(dur), 1.1920928955078125e-07);
		const float tt = static_cast<float>(std::clamp(prog, 0.0, 1.0));
		const bool finished = 0.f < a.el && static_cast<double>(dur) <= static_cast<double>(a.el);
		const double e = PlayLayer::gdEasedValue(tt, t->pI(30), t->pF(85, 2.f));
		// (processTransformActions: (s - 1) * eased + 1 per axis for this tick and the last, |v| < 0.01 -> +-0.01)
		auto clampSmall = [](double v) { return std::fabs(v) < 0.01 ? (v < 0.0 ? -0.01 : 0.01) : v; };
		const double kx = clampSmall((sx - 1.0) * e + 1.0);
		const double ky = clampSmall((sy - 1.0) * e + 1.0);
		// (processTransformActions runs a command whose eased value moved, +0xa0 != +0x110, a factor of 1 included, so it still
		// claims the target's move and rotation; the tick it finishes is already a +0x72 pass: forced)
		if (e != a.pe || finished)
			transformGroup(a.target, a.centre > 0 ? tryGetMainObject(a.centre) : nullptr, kx, ky, a.kx, a.ky, a.centreFrame, a.onlyMove, a.centre);
		a.kx = kx;
		a.ky = ky;
		a.pe = e;
		if (finished) a.lastPass = true;
		++i;
	}
}

// MOVE 901 "Dynamic Mode" (key 397; Target 100 or Direction 394): triggerDynamicMoveCommand (:443330). Source (key 395, else the moved
// group) and destination (P1/P2 via 138/200, else key 71) are resolved once here; without both nothing happens (no authored-offset fallback).
void BaseGameLayer::addDynamicMove(GameObject* trigger)
{
	auto* t = dynamic_cast<EffectGameObject*>(trigger);
	if (!t)
		return;
	DynMove d;
	d.trig = trigger;
	// (triggerMoveCommand 0x21ea40, dynamic branch: both ends are tryGetObject, `from` first; key 200 = P2 only in
	// dual mode)
	d.src = tryGetObject(t->_targetModCenterID > 0 ? t->_targetModCenterID : t->_targetGroupId);
	auto* pl = PlayLayer::getInstance();
	if (t->_moveTargetP1) d.dstPlayer = 1;
	else if (t->_moveTargetP2) d.dstPlayer = pl && pl->_isDualMode ? 2 : 1;
	else d.dst = tryGetObject(t->_centerGroupID);
	if (!d.src || (!d.dst && d.dstPlayer == 0))
		return;
	_dynMoves.push_back(d);
}

// moveObjectsSilent (:427859) - Silent Mode (key 544): every object of the group jumps by (dx, dy), no command or easing.
// GD skips X for objects whose GameObject::shouldLockX (+0x2c8, _lockX) is set.
void BaseGameLayer::moveObjectsSilent(int groupID, float dx, float dy)
{
	auto it = _groups.find(groupID);
	if (it != _groups.end())
		for (GameObject* o : it->second._objects)
			gdMoveObject(o, o->_lockX ? 0.f : dx, dy);   // (triggerMoveCommand's silent branch: x only when +0x2c8 is clear)
	// GD also records the jump in the completed-move map (saveCompletedMove :479248, EffectManager+804) so a
	// later move measures from here; that map has no reader in GD's runtime move path either.
}

// processDynamicObjectActions(..., 0, dt) move branch (:445455-:445520): step every dynamic move record and add this tick's delta
// to the target group's move node (static and optimized accumulators, +56/+64 and +144/+152). After prepareMoveActions, before processMoveActions.
void BaseGameLayer::processDynamicMoves(float dt)
{
	if (_dynMoves.empty())
		return;
	for (size_t i = 0; i < _dynMoves.size();)
	{
		DynMove& d = _dynMoves[i];
		if (d.paused && !d.pauseEdge) { ++i; continue; }   // (:445398: a paused record is skipped)
		if (!d.src) { ++i; continue; }
		// -[the two positions] = the re-aimed delta (GD: dest->getPosition() - source->getPosition())
		const ax::Vec2 src = d.src->getRealPosition();
		ax::Vec2 dst(0.f, 0.f);
		if (d.dstPlayer == 1)
		{
			if (!_player1) { ++i; continue; }
			dst = _player1->getPosition();
		}
		else if (d.dstPlayer == 2)
		{
			if (!_player2) { ++i; continue; }
			dst = _player2->getPosition();
		}
		else
		{
			if (!d.dst) { ++i; continue; }
			dst = d.dst->getRealPosition();
		}
		auto* t = static_cast<EffectGameObject*>(d.trig);
		const float duration = t->_duration;
		const float remaining = duration - d.elapsed;   // v33, measured BEFORE this tick's accumulation
		if (!(remaining > 0.f || duration == -1.f || d.first) || d.killed || d.paused)
		{
			// the duration ran out or a Stop trigger stopped it: GD's non-active branch drops the record from the list;
			// a paused one stays (its pause edge is used up)
			if (d.paused) { d.pauseEdge = false; ++i; continue; }
			_dynMoves.erase(_dynMoves.begin() + i);
			continue;
		}
		if (d.first)
			d.first = false;   // the firing tick takes no step
		else if (duration != -1.f)
			d.elapsed += (remaining > dt ? dt : remaining);

		float eased = PlayLayer::gdEasedValue(d.elapsed / duration, t->_easing, t->_easeRate);
		// an easing curve that has already reached 1 while time is left gets nudged off it, so the next tick
		// still moves (the sign depends on which way the last tick landed)
		if (eased == 1.f && remaining > dt)
			eased += (d.lastEase >= 1.f ? -0.0001f : 0.0001f);
		d.lastEase = eased;
		const float prev = d.prevEased;      // v37 = record+36
		const float gap = duration - prev;   // v39
		d.prevEased = eased * duration;
		float frac;                          // v33 (reused): the fraction of the CURRENT gap to apply
		if (gap == 0.f)
			frac = 0.f;
		else
			frac = (d.prevEased - prev) / gap;
		if (duration <= 0.f)
			frac = 1.f;

		ax::Vec2 delta;
		if (t->_directionMode)
		{
			// direction mode carries a fixed DISTANCE along the target direction, not the gap itself
			const float sc = duration > 0.f ? gap / duration : 1.f;   // v41
			ax::Vec2 dir = dst - src;
			const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
			delta = len > 0.f ? dir / len * (sc * t->_moveDistance) : ax::Vec2(0.f, 0.f);
		}
		else
			delta = (dst - src) * frac;

		// the accumulator node for the target group (created on demand, exactly like prepareMoveActions)
		CCMoveNode* node = nullptr;
		if (!_effectManager->_activeMoveActions.contains(t->_targetGroupId))
		{
			node = _effectManager->takeMoveNode();
			_effectManager->_activeMoveActions[t->_targetGroupId] = node;
		}
		node = _effectManager->_activeMoveActions[t->_targetGroupId];
		node->_newPosStatic.x += delta.x;
		node->_newPosStatic.y += delta.y;
		node->_newPosOptimized.x += delta.x;
		node->_newPosOptimized.y += delta.y;
		++i;
	}
}

// ---- Rotate trigger 1346 Target / Dynamic Mode --------------------------------------------------

namespace
{
	// the A->B / A->C ray angle in getRotateCommandAngleDelta's frame: 90 - atan2(y, x) degrees, i.e.
	// up = 0, right = 90, clockwise-positive - the same sign a GD rotation delta carries (rotateGroupDelta).
	float rotateRayAngle(const ax::Vec2& from, const ax::Vec2& to)
	{
		return 90.f - std::atan2(to.y - from.y, to.x - from.x) * 57.2957795f;
	}

	// GJBaseGameLayer::convertToClosestDirection (:428041): fold v into [-a, a] by whole 2a steps.
	float convertToClosestDirection(float v, float a)
	{
		const float steps = std::ceil(std::floor(std::fabs(v) / a) * 0.5f) * (a + a);
		if (v >= -a)
		{
			if (v > a)
				v -= steps;
		}
		else
			v += steps;
		return v;
	}
}

// applyPositionLimits (:421809): clamp a COPY of a position against the key-516..519 objects - 516 is the
// minimum x, 517 the minimum y, 518 the maximum x, 519 the maximum y (each only when its group resolved).
static void applyPositionLimits(ax::Vec2& pos, GameObject* const* lim)
{
	if (lim[0]) pos.x = std::max(pos.x, lim[0]->getRealPosition().x);
	if (lim[1]) pos.y = std::max(pos.y, lim[1]->getRealPosition().y);
	if (lim[2]) pos.x = std::min(pos.x, lim[2]->getRealPosition().x);
	if (lim[3]) pos.y = std::min(pos.y, lim[3]->getRealPosition().y);
}

// GJBaseGameLayer::getRotateCommandTargets (:425164) - see the header for what A/B/C are.
void BaseGameLayer::getRotateCommandTargets(EffectGameObject* t, GameObject** a, GameObject** b, GameObject** c)
{
	// all of A / B / C and the 516-519 limits are tryGetObject (main object, else a RANDOM member - 2.2081
	// triggerDynamicRotateCommand decomp :155265-155289), in this order (each draw advances fast_rand)
	*a = tryGetObject(t->_centerGroupID != 0 ? t->_centerGroupID : t->_targetGroupId);
	*b = tryGetObject(t->_targetGroupId);
	// key 200 only reaches player 2 in a TWO-PLAYER level (GD `if (layer+870)`), else it aims at player 1
	if (t->_moveTargetP1) *c = _player1;
	else if (t->_moveTargetP2) *c = _levelSettings.twoPlayer ? _player2 : _player1;
	else *c = tryGetObject(t->_rotateTargetGroupID);
}

// getRotateCommandAngleDelta (:428078). v14 = A->B ray angle (B's rotation if A is B or they coincide); v15 = A->C ray angle with C
// clamped by the 516-519 objects (Target Mode), or C's rotation, or 0 if A IS C. Result: A->B onto A->C plus key 402, within +-180.
static float rotateAngleDelta(EffectGameObject* t, GameObject* a, GameObject* b, GameObject* c,
							  GameObject* const* lim)
{
	const ax::Vec2 pa = a->getRealPosition();
	float v14;
	if (a == b)
		v14 = a->getRotation();
	else
	{
		const ax::Vec2 pb = b->getRealPosition();
		v14 = (pb - pa).getLength() >= 0.01f ? rotateRayAngle(pa, pb) : b->getRotation();
	}
	float v15;
	if (a == c)
		v15 = 0.f;
	else if (!t->_useMoveTarget)
		v15 = c->getRotation();
	else
	{
		ax::Vec2 pc = c->getRealPosition();
		applyPositionLimits(pc, lim);
		v15 = (pc - pa).getLength() < 0.01f ? 0.f : rotateRayAngle(pa, pc);
	}
	return convertToClosestDirection(v15 - v14 + t->_rotateAngleOffset, 180.f);
}

float BaseGameLayer::rotateCommandAngleDelta(EffectGameObject* t, GameObject* a, GameObject* b, GameObject* c)
{
	GameObject* lim[4] = {tryGetObject(t->_rotateLimitMinX), tryGetObject(t->_rotateLimitMinY),
						  tryGetObject(t->_rotateLimitMaxX), tryGetObject(t->_rotateLimitMaxY)};
	return rotateAngleDelta(t, a, b, c, lim);
}

// GJBaseGameLayer::triggerDynamicRotateCommand (:443660): the record is only pushed when A, B AND C all
// resolve (GD `if (v47 && v46 && v48)`), together with the four key-516..519 limit objects.
void BaseGameLayer::addDynamicRotate(GameObject* trigger)
{
	auto* t = dynamic_cast<EffectGameObject*>(trigger);
	if (!t)
		return;
	DynRotate d;
	d.trig = trigger;
	d.target = t->_targetGroupId;   // (remapped now, while the trigger fires)
	d.centre = t->_centerGroupID;
	this->getRotateCommandTargets(t, &d.a, &d.b, &d.c);
	if (!d.a || !d.b || !d.c)
		return;
	d.lim[0] = tryGetObject(t->_rotateLimitMinX);
	d.lim[1] = tryGetObject(t->_rotateLimitMinY);
	d.lim[2] = tryGetObject(t->_rotateLimitMaxX);
	d.lim[3] = tryGetObject(t->_rotateLimitMaxY);
	_dynRotates.push_back(d);
}

// processDynamicObjectActions(..., 1, dt) rotate branch (:445482-:445505): the per-tick servo. The aimed angle (key 402 included) / max(1, key 403)
// is applied to the target group ABOUT the key-71 centre (GD: a pooled GroupCommandObject2's +152, stepped with dt 0). No key 70: it turns and orbits.
void BaseGameLayer::processDynamicRotates(float dt)
{
	if (_dynRotates.empty())
		return;
	for (size_t i = 0; i < _dynRotates.size();)
	{
		DynRotate& d = _dynRotates[i];
		if (d.paused && !d.pauseEdge) { ++i; continue; }
		if (!d.a || !d.b || !d.c) { ++i; continue; }
		auto* t = static_cast<EffectGameObject*>(d.trig);
		const float duration = t->_duration;
		const float remaining = duration - d.elapsed;
		if (!(remaining > 0.f || duration == -1.f || d.first) || d.killed || d.paused)
		{
			// duration ran out or a Stop trigger: GD's inactive branch drops the record (a paused one stays). Its command takes one
			// more pass (2.2091 0x3372df: +0x72 = 1, a zero turn), still claiming the group's move node.
			_effectManager->_activeRotateActions.push_back({d.target, 0.f, d.centre, false, false, true, 0.f, 2});
			if (d.paused) { d.pauseEdge = false; ++i; continue; }
			_dynRotates.erase(_dynRotates.begin() + i);
			continue;
		}
		if (d.first)
			d.first = false;   // the firing tick takes no step
		else if (duration != -1.f)
			d.elapsed += (remaining > dt ? dt : remaining);

		int divisor = t->_rotateDivisor;
		if (divisor < 1) divisor = 1;
		const float angle = rotateAngleDelta(t, d.a, d.b, d.c, d.lim) / (float)divisor;
		// this frame's rotation work, consumed by processMoveActions right after this call (rotateGroupDelta)
		// ((float)(a8 - 118) == (float)(a0 - 110) for a dynamic command: both = this angle, every substep - 2.2091 0x3372bd)
		_effectManager->_activeRotateActions.push_back({d.target, angle, d.centre, false, false, false, angle, 2});
		++i;
	}
}

void BaseGameLayer::tagLastMoveCommand(float lockModX, float lockModY, bool neverEnds, bool camX, bool camY)
{
	_effectManager->tagLastMoveCommand(lockModX, lockModY, neverEnds, camX, camY);
}

void BaseGameLayer::tagLastCommandOwner(const std::vector<int>& triggerGroups)
{
	_effectManager->tagLastCommandOwner(triggerGroups);
}

void BaseGameLayer::runMoveCommand(float duration, ax::Point offsetPos, int easeType, float easeAmt, int groupID,
								   bool followX, bool followY)
{
	this->_effectManager->runMoveCommand(duration, offsetPos, easeType, easeAmt, groupID, followX, followY);
}

void BaseGameLayer::runRotateCommand(float duration, float totalDegrees, int easeType, float easeAmt, int groupID,
									 int centerGroupID, bool lockRotation)
{
	this->_effectManager->runRotateCommand(duration, totalDegrees, easeType, easeAmt, groupID, centerGroupID,
										   lockRotation);
}

void BaseGameLayer::runFollowCommand(float duration, int groupID, int followGroupID, float scaleX, float scaleY)
{
	this->_effectManager->runFollowCommand(duration, groupID, followGroupID, scaleX, scaleY);
	// processFollowActions (IDA :428300) adds (mainPos - mainPos at the START of the tick) * mod: the reference is the followed
	// object's position NOW (triggers fire after the tick's move step).
	if (GroupCommandObject* gco = _effectManager->_groupActions.empty() ? nullptr : _effectManager->_groupActions.back())
		if (GameObject* followed = tryGetMainObject(followGroupID))
		{
			gco->_followLastPos = followed->_startPosition + followed->_startPosOffset;
			gco->_followInit = true;
		}
}

// a dynamic Move / Rotate record whose trigger is in the group (controlTriggersInGroup -> controlDynamicMove/RotateCommand
// for a 901 / 1346 with Dynamic Mode, IDA :468326-468333)
template <class T> static bool dynInGroup(const T& d, int groupID)
{
	return d.trig && std::find(d.trig->_groups.begin(), d.trig->_groups.end(), groupID) != d.trig->_groups.end();
}

void BaseGameLayer::pauseGroupActions(int groupID, bool pause)
{
	_effectManager->pauseActionsForGroup(groupID, pause);
	// controlDynamicCommand (IDA :421877) GJActionCommand 1 (pause): +46 = +47 = 1; 2 (resume): both 0
	for (auto& d : _dynMoves) if (dynInGroup(d, groupID)) d.paused = d.pauseEdge = pause;
	for (auto& d : _dynRotates) if (dynInGroup(d, groupID)) d.paused = d.pauseEdge = pause;
	// controlTriggersInGroup (2.2081 0x21e190) 3006-3010 -> controlAreaEffect (0x2279f0): the instances of the group's
	// area triggers, command 1 sets m_paused + m_paused2, 2 clears both
	for (auto& fx : _areaFx)
		if (fx.trig && std::find(fx.trig->_groups.begin(), fx.trig->_groups.end(), groupID) != fx.trig->_groups.end())
			fx.paused = fx.paused2 = pause;
	// controlActionsForTrigger case 0x4f4: the queued spawns of the group's Spawn triggers (entry +1)
	for (auto& p : _pendingSpawns)
		if (p.src && p.src->getID() == 1268 &&
			std::find(p.src->_groups.begin(), p.src->_groups.end(), groupID) != p.src->_groups.end())
			p.paused = pause;
}

void BaseGameLayer::stopGroupActions(int groupID)
{
	this->_effectManager->stopActionsForGroup(groupID);
	// controlDynamicCommand GJActionCommand 0 (stop): +45 = 1 - the next processDynamicObjectActions drops the record
	for (auto& d : _dynMoves) if (dynInGroup(d, groupID)) d.killed = true;
	for (auto& d : _dynRotates) if (dynInGroup(d, groupID)) d.killed = true;
	// ... and the advanced follows its triggers started (the trigger's own groups)
	std::erase_if(_advFollows, [groupID](const AdvFollowInst& f) {
		return std::find(f.trig->_groups.begin(), f.trig->_groups.end(), groupID) != f.trig->_groups.end();
	});
	// controlTriggersInGroup (2.2081 0x21e190) 3006-3010 -> controlAreaEffect (0x2279f0) command 0: the group's area
	// triggers' instances are erased
	std::erase_if(_areaFx, [groupID](const AreaFx& fx) {
		return fx.trig && std::find(fx.trig->_groups.begin(), fx.trig->_groups.end(), groupID) != fx.trig->_groups.end();
	});
	// (a transform command only gets +0x72, controlActionsForTrigger 0x25e3b0: one more forced factor-1 pass, then dropped)
	for (ScaleAct& a : _scaleActs)
		if (std::find(a.trig->_groups.begin(), a.trig->_groups.end(), groupID) != a.trig->_groups.end()) a.lastPass = true;
	std::erase_if(_followYs, [groupID](const FollowYCmd& c) {
		return std::find(c.trig->_groups.begin(), c.trig->_groups.end(), groupID) != c.trig->_groups.end();
	});
	// a keyframe command only gets the stop flag (+0x72, controlActionsForTrigger 0x25e3b0): prepareMoveActions case 5
	// still advances its clock and applies the new pose once more, then marks it for removal (+0x1b1)
	for (KfAct& a : _kfActs)
		if (std::find(a.owner.begin(), a.owner.end(), groupID) != a.owner.end()) a.stopped = true;
	// GJEffectManager::controlActionsForTrigger (:484606) case 1595: the touch actions a stopped trigger registered
	std::erase_if(_touchActions, [groupID](const TouchAct& a) {
		return std::find(a.trig->_groups.begin(), a.trig->_groups.end(), groupID) != a.trig->_groups.end();
	});
	// controlActionsForTrigger (2.2081 0x25e3b0) case 0x4f4: the queued spawns of the group's Spawn triggers (matched by
	// the trigger's uniqueID)
	std::erase_if(_pendingSpawns, [groupID](const PendingSpawn& p) {
		return p.src && p.src->getID() == 1268 &&
			   std::find(p.src->_groups.begin(), p.src->_groups.end(), groupID) != p.src->_groups.end();
	});
}

// Group-pulse progress: key "gp_<groupID>", value = pulse progress 0..1 (gdclone pulse.rs pushes
// (progress, mod) per frame; GameObject::update lerps each object's live color by this).
void BaseGameLayer::updateTweenAction(float value, std::string_view key)
{
	if (key.size() > 3 && key.substr(0, 3) == "gp_")
	{
		int groupID = GameToolbox::stoi(key.substr(3));
		if (_groups.contains(groupID))
			_groups[groupID]._pulseProgress = value;
	}
	else if (key.size() > 3 && key.substr(0, 3) == "ga_")   // alpha trigger 1007 (EffectGameObject)
	{
		int groupID = GameToolbox::stoi(key.substr(3));
		_groups[groupID].setAlpha(value);
	}
}

void BaseGameLayer::processMoveActionsStep(float dt)
{
	// processMoveActionsStep (2.2091 0x334220): dynamic rotates, processTransformActions, processRotationActions, dynamic moves (a node a
	// centred rotation claimed drops their delta), processMoveActions, follows, areas. Keyframe commands are registered before the rotates' (0x36a93c).
	_claimedMoves.clear();
	_blockedMoves.clear();
	{ MvLap l_(&g_odMvMs[0]); prepareKeyframes(dt); }   // prepareMoveActions case 5: the keyframe commands' moves / turns / transforms
	this->processDynamicRotates(dt);
	this->processMoveActions(dt);   // (runs processDynamicMoves between the rotations and the moves)
}

// ---- GD colour pipeline (GJEffectManager) -------------------------------------------------------

namespace
{
	// GameToolbox::multipliedColorValue: (unsigned)(a + (b - a) * t) per component, b once t >= 1.
	ax::Color32 multipliedColorValue(ax::Color32 a, ax::Color32 b, float t)
	{
		if (t >= 1.f) return {b.r, b.g, b.b, 255};
		if (t <= 0.f) return {a.r, a.g, a.b, 255};
		auto l = [t](uint8_t x, uint8_t y) {
			return static_cast<uint8_t>(static_cast<unsigned>(static_cast<float>(x) + static_cast<float>(y - x) * t));
		};
		return {l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), 255};
	}

	// GameToolbox::getMultipliedHSV (:43304): h * t; s/v = t * x when absolute (sChecked/vChecked), else
	// (1 - t) + t * x.
	GDHSV getMultipliedHSV(const GDHSV& hsv, float t)
	{
		GDHSV r = hsv;
		r.h = hsv.h * t;
		r.s = hsv.sChecked ? t * hsv.s : (1.f - t) + t * hsv.s;
		r.v = hsv.vChecked ? t * hsv.v : (1.f - t) + t * hsv.v;
		return r;
	}

	// PulseEffectAction::valueForDelta (:472676)
	float pulseValue(float t, float fadeIn, float hold, float fadeOut)
	{
		if (t < fadeIn) return t / fadeIn;
		if (t <= fadeIn + hold) return 1.f;
		if (fadeOut <= 0.f) return 0.f;
		return 1.f - (t - fadeIn - hold) / fadeOut;
	}
}

void BaseGameLayer::runChannelPulse(const ChannelPulse& p, bool exclusive)
{
	if (exclusive)
		std::erase_if(_channelPulses, [&](const ChannelPulse& o) { return o.target == p.target; });
	_pulseEpoch++;
	ChannelPulse n = p;
	n.elapsed = 0.f;
	n.value = pulseValue(0.f, n.fadeIn, n.hold, n.fadeOut); // PulseEffectAction::step(0)
	_channelPulses.push_back(n);
}

void BaseGameLayer::runGroupPulse(const GroupPulse& p, bool exclusive)
{
	// runPulseEffect (:481926-481987): exclusive drops the group's whole action list first; group ids clamp to 0..9999
	const int g = std::clamp(p.target, 0, 9999);
	auto& list = _groupPulses[g];
	if (exclusive) list.clear();
	_pulseEpoch++;
	GroupPulse n = p;
	n.target = g;
	n.elapsed = 0.f;
	n.value = pulseValue(0.f, n.fadeIn, n.hold, n.fadeOut);   // PulseEffectAction::step(0)
	list.push_back(n);
}

ax::Color32 BaseGameLayer::colorForGroups(ax::Color32 col, const std::vector<int>& groups, bool isMain)
{
	if (_groupPulses.empty()) return col;
	const uint8_t a = col.a;
	for (int g : groups)
	{
		auto it = _groupPulses.find(std::clamp(g, 0, 9999));
		if (it == _groupPulses.end()) continue;
		for (const auto& p : it->second)
		{
			// colorForGroupID (:477477-477492): main only -> the main pass (or, with detail only too, the detail
			// pass); neither -> both; detail only -> the detail pass
			const bool apply = p.mainOnly ? (isMain || p.detailOnly) : (!p.detailOnly || !isMain);
			if (apply) col = colorForPulseEffect(col, p);
		}
	}
	col.a = a;
	return col;
}

ax::Color32 BaseGameLayer::colorForPulseLists(ax::Color32 col, const std::vector<GroupPulse>* const* lists, int n, bool isMain)
{
	const uint8_t a = col.a;
	for (int i = 0; i < n; i++)
		for (const auto& p : *lists[i])
		{
			const bool apply = p.mainOnly ? (isMain || p.detailOnly) : (!p.detailOnly || !isMain);   // (as colorForGroups)
			if (apply) col = colorForPulseEffect(col, p);
		}
	col.a = a;
	return col;
}

bool BaseGameLayer::anyGroupPulse(const std::vector<int>& groups) const
{
	if (_groupPulses.empty()) return false;
	for (int g : groups)
		if (auto it = _groupPulses.find(std::clamp(g, 0, 9999)); it != _groupPulses.end() && !it->second.empty())
			return true;
	return false;
}

// GJEffectManager::activeColorForIndex: 1010 black, 0/1011 (and a missing channel) white.
ax::Color32 BaseGameLayer::activeColorForIndex(int id)
{
	if (id == 1010) return {0, 0, 0, 255};
	if (id == 0 || id == 1011) return ax::Color32::white;
	auto it = _colorChannels.find(id);
	if (it == _colorChannels.end()) return ax::Color32::white;
	const SpriteColor& c = it->second;
	return c._activeValid ? c._active : c._color;
}

// GJEffectManager::colorForPulseEffect (:474297)
ax::Color32 BaseGameLayer::colorForPulseEffect(ax::Color32 base, const ChannelPulse& p)
{
	const float v = p.value;
	base.a = 255;
	if (v <= 0.f) return base;
	if (p.mode == 1)
	{
		// (an HSV pulse is a pure function of the pulse, the base and - copyId - this frame's colours: memoized per thread, keyed by
		// the pulse's address + every field it reads + the colour epoch, bumped by processColors and every new pulse)
		struct Memo { const void* p = nullptr; uint32_t epoch = 0; ax::Color32 base, out; float v = 0.f; GDHSV hsv; int copyId = 0; bool mult = false; };
		static thread_local Memo memo[512];
		uint32_t rgba;
		std::memcpy(&rgba, &base, 4);
		const size_t slot = ((reinterpret_cast<uintptr_t>(&p) >> 4) * 0x9E3779B97F4A7C15ull ^ (uint64_t)rgba * 0xC2B2AE3D27D4EB4Full) >> 55;
		Memo& m = memo[slot & 511];
		if (m.p == &p && m.epoch == _pulseEpoch && m.base == base && m.v == v && m.copyId == p.copyId && m.mult == p.multHsv &&
			m.hsv.h == p.hsv.h && m.hsv.s == p.hsv.s && m.hsv.v == p.hsv.v && m.hsv.sChecked == p.hsv.sChecked && m.hsv.vChecked == p.hsv.vChecked)
			return m.out;
		const ax::Color32 out = [&] {
		const ax::Color32 src = p.copyId ? activeColorForIndex(p.copyId) : base;
		if (v == 1.f)
			return GameToolbox::transformColor(src, p.hsv.h, p.hsv.s, p.hsv.v, p.hsv.sChecked, p.hsv.vChecked);
		const GDHSV h = p.multHsv ? getMultipliedHSV(p.hsv, v) : p.hsv;
		return multipliedColorValue(base, GameToolbox::transformColor(src, h.h, h.s, h.v, h.sChecked, h.vChecked), v);
		}();
		m.p = &p; m.epoch = _pulseEpoch; m.base = base; m.v = v; m.copyId = p.copyId; m.mult = p.multHsv; m.hsv = p.hsv; m.out = out;
		return out;
	}
	if (p.mode == 2)
		return v == 1.f ? ax::Color32{p.rgb.r, p.rgb.g, p.rgb.b, 255} : multipliedColorValue(base, p.rgb, v);
	return base;
}

void BaseGameLayer::processColors(bool stepPulses)
{
	_pulseEpoch++;
	// updatePulseEffects (:475333): step by the frame delta, drop finished ones (elapsed >= fadeIn + hold + fadeOut), never drawn
	// on the tick they end. Only the updateVisibility call steps; the pre-physics refresh in update must not.
	for (auto it = _channelPulses.begin(); stepPulses && it != _channelPulses.end();)
	{
		it->elapsed += _effectsDt;
		it->value = pulseValue(it->elapsed, it->fadeIn, it->hold, it->fadeOut);
		if (it->elapsed >= it->fadeIn + it->hold + it->fadeOut)
			it = _channelPulses.erase(it);
		else
			++it;
	}
	// (updatePulseEffects :475363-475394: the group lists the same way)
	for (auto git = _groupPulses.begin(); stepPulses && git != _groupPulses.end();)
	{
		auto& list = git->second;
		for (auto it = list.begin(); it != list.end();)
		{
			it->elapsed += _effectsDt;
			it->value = pulseValue(it->elapsed, it->fadeIn, it->hold, it->fadeOut);
			if (it->elapsed >= it->fadeIn + it->hold + it->fadeOut)
				it = list.erase(it);
			else
				++it;
		}
		if (list.empty())
		{
			// (the objects asleep under this pulse take its end: their group's version moves once more - scanSleepInputs
			// bumps only the groups still pulsing)
			if (auto gi = _groups.find(git->first); gi != _groups.end()) { gi->second._odVer++; gi->second._odPulseVer++; gi->second._odPulseSig = 0; odwake::touch(17); }
			git = _groupPulses.erase(git);
		}
		else
			git = std::next(git);
	}

	auto copying = [](const SpriteColor& c) { return c._copyingColorID > 0; };

	// calculateBaseActiveColors (:473421): active = the channel's base colour.
	for (auto& [id, c] : _colorChannels)
	{
		c._active = c._color;
		c._active.a = 255;
		c._activeOpacity = c._opacity;
		c._activeValid = true;
		c._inheritDone = false;
		// (the copy fade is the ColorAction's time: stepped once per frame like the pulses, not in the pre-physics refresh)
		if (stepPulses && c._copyFadeDur > 0.f && c._copyFadeElapsed < c._copyFadeDur) c._copyFadeElapsed += _effectsDt;
	}

	// processPulseActions (:474450): plain pulses on channels that do not copy another one.
	// (targets resolved once, sorted stably by channel, for the copying channels' lookups below)
	static std::vector<std::pair<SpriteColor*, uint32_t>> plainByTarget;
	plainByTarget.clear();
	for (uint32_t i = 0; i < (uint32_t)_channelPulses.size(); i++)
	{
		const auto& p = _channelPulses[i];
		if (p.copyId) continue;
		auto it = _colorChannels.find(p.target);
		if (it == _colorChannels.end()) continue;
		plainByTarget.push_back({&it->second, i});
		if (copying(it->second)) continue;
		it->second._active = colorForPulseEffect(it->second._active, p);
	}
	std::stable_sort(plainByTarget.begin(), plainByTarget.end(), [](const auto& x, const auto& y) { return std::less<SpriteColor*>()(x.first, y.first); });

	// processInheritedColors / calculateInheritedColor (:474493-474760): a copying channel = its source's
	// ACTIVE colour (pulses included), then its HSV, then the plain pulses that target it. Sources first.
	std::function<void(SpriteColor&, int)> inherit = [&](SpriteColor& c, int depth) {
		if (c._inheritDone || !copying(c)) return;
		c._inheritDone = true;
		ax::Color32 col = ax::Color32::white;
		const int src = c._copyingColorID;
		auto it = _colorChannels.find(src);
		if (it != _colorChannels.end() && &it->second != &c && depth < 16)
		{
			inherit(it->second, depth + 1);
			col = it->second._active;
			if (c._copyOpacity)
				c._activeOpacity = c._opacity / 255.f * it->second._activeOpacity;
		}
		else if (it != _colorChannels.end())
			col = c._color;
		else
			col = activeColorForIndex(src);
		// a copy trigger's fade (calculateInheritedColor 0x25b840): t = elapsed / duration, from + (src - from) * t per
		// component (truncated), the live source once t reaches 1 - BEFORE the HSV
		if (c._copyFadeDur > 0.f && c._copyFadeElapsed < c._copyFadeDur)
		{
			const float t = std::clamp(c._copyFadeElapsed / c._copyFadeDur, 0.f, 1.f);
			auto lerp = [t](uint8_t f, uint8_t to) {
				return static_cast<uint8_t>(static_cast<int>(static_cast<float>(static_cast<int>(to) - static_cast<int>(f)) * t + static_cast<float>(f)));
			};
			if (t > 0.f)
				col = ax::Color32(lerp(c._copyFadeFrom.r, col.r), lerp(c._copyFadeFrom.g, col.g), lerp(c._copyFadeFrom.b, col.b), 255);
			else
				col = ax::Color32(c._copyFadeFrom.r, c._copyFadeFrom.g, c._copyFadeFrom.b, 255);
		}
		if (c._applyHsv)
		{
			const GDHSV& h = c._hsvModifier;
			const GDHSV& m = c._odHsvFor;
			if (c._odHsvMemo && col == c._odHsvIn && h.h == m.h && h.s == m.s && h.v == m.v && h.sChecked == m.sChecked &&
				h.vChecked == m.vChecked)
				col = c._odHsvOut;
			else
			{
				c._odHsvIn = col;
				c._odHsvFor = h;
				GameToolbox::applyHSV(h, &col);
				c._odHsvOut = col;
				c._odHsvMemo = true;
			}
		}
		auto r = std::lower_bound(plainByTarget.begin(), plainByTarget.end(), &c,
								  [](const auto& x, SpriteColor* k) { return std::less<SpriteColor*>()(x.first, k); });
		for (; r != plainByTarget.end() && r->first == &c; ++r) col = colorForPulseEffect(col, _channelPulses[r->second]);
		col.a = 255;
		c._active = col;
	};
	for (auto& [id, c] : _colorChannels)
	{
		inherit(c, 0);
		c._inheritedColor = c._active;
	}

	// processCopyColorPulseActions (:478309): pulses with a copy channel (HSV of another channel), all
	// computed from this phase's starting actives, then committed (the last one on a target wins).
	std::vector<std::pair<SpriteColor*, ax::Color32>> pending;
	for (const auto& p : _channelPulses)
	{
		if (!p.copyId) continue;
		auto it = _colorChannels.find(p.target);
		if (it == _colorChannels.end()) continue;
		pending.push_back({&it->second, colorForPulseEffect(activeColorForIndex(p.target), p)});
	}
	for (auto& [c, col] : pending)
		c->_active = col;
}

// ======================================== GD 2.2 trigger runtime ========================================
// Key tables: IDA customObjectSetup / GJEffectManager (citations inline). Triggers: EffectGameObject.cpp (activate22).

void BaseGameLayer::setTimerValue(int item, double v)
{
	// GJEffectManager::updateTimer (:486873): id clamped to [0, 9999], value to +-9999999
	item = std::clamp(item, 0, 9999);
	auto& t = _timers[item];
	t.time = std::clamp(v, -9999999.0, 9999999.0);
	if (_persistentTimers.contains(item)) _persistentTimers[item] = t.time;
}

void BaseGameLayer::updateTimers(double dt)
{
	// GJEffectManager::updateTimers (:482625-482830): advances by dt * timeMod; a stop time halts it ON the target and spawns its
	// group; every time event fires when the value crosses its target in the running direction (one-shot unless multi).
	for (auto& [id, t] : _timers)
	{
		if (!t.running) continue;
		const double prev = t.time;
		double now = prev + static_cast<float>(dt * t.timeMod);
		bool stopped = false;
		if (t.stopEnabled && ((prev < t.target && now >= t.target) || (prev > t.target && now <= t.target)))
		{
			now = t.target;
			t.running = false;
			stopped = true;
		}
		t.time = now;
		if (_persistentTimers.contains(id)) _persistentTimers[id] = now;
		if (stopped && t.group > 0) spawnGroup(t.group, 0.f, 0.0, t.remap);
		for (size_t k = 0; k < t.events.size();)
		{
			const TimerEvent e = t.events[k];
			const bool fire = (prev < e.target && now >= e.target && t.timeMod > 0.f) || (prev > e.target && now <= e.target && t.timeMod < 0.f);
			if (!fire) { ++k; continue; }
			if (!e.multi) t.events.erase(t.events.begin() + k);
			else ++k;
			if (e.group > 0) spawnGroup(e.group, 0.f, 0.0, e.remap);
		}
	}
}

double BaseGameLayer::getItemValue(int mode, int id)
{
	// GJBaseGameLayer::getItemValue (:429183): 1 item count, 2 timer, 3 points, 4 level time, 5 attempts
	switch (mode)
	{
	case 1: return (double)itemCount(std::clamp(id, 0, 9999));
	case 2: return timerValue(std::clamp(id, 0, 9999));
	case 3: return (double)_points;
	case 4: return levelTime();
	case 5: return (double)attemptCount();
	default: return 0.0;
	}
}

void BaseGameLayer::gameEvent(int event, int extra1, int extra2)
{
	// GJBaseGameLayer::gameEventTriggered (:462225): the listeners of (event, extra2 + 10000 * extra1) fire at
	// most once per tick per key, each spawning its group; with an extra2 the lookup repeats with extra2 = 0
	for (int pass = 0; pass < 2; pass++)
	{
		const std::pair<int, int> key{event, extra2 + 10000 * extra1};
		auto it = _eventListeners.find(key);
		if (it != _eventListeners.end())
		{
			auto& fired = _eventFiredTick[key];
			if (fired != _tickCount + 1)
			{
				fired = _tickCount + 1;
				const auto listeners = it->second;   // a spawned 3604 may edit the registry
				for (const auto& l : listeners)
					if (!l.paused) spawnGroup(l.group, 0.f, 0.0, l.remap);   // (entry +0xc: a paused listener is skipped)
			}
		}
		if (extra2 == 0) break;
		extra2 = 0;
	}
}

void BaseGameLayer::controlEventLink(int uid, int controlID, int mode)
{
	for (auto& [key, v] : _eventListeners)
	{
		(void)key;
		for (size_t i = 0; i < v.size();)
		{
			const bool hit = controlID == -1 ? v[i].uid == uid : v[i].controlID == controlID;
			if (hit && mode == 0) { v.erase(v.begin() + static_cast<std::ptrdiff_t>(i)); continue; }
			if (hit && mode == 1) v[i].paused = true;
			else if (hit && mode == 2) v[i].paused = false;
			++i;
		}
	}
}

static ax::Rect blockRectOf(GameObject* o)
{
	ax::Rect r = o->getOuterBounds();
	if (r.size.width <= 0.f || r.size.height <= 0.f)
	{
		const float w = 30.f * std::fabs(o->getScaleX()), h = 30.f * std::fabs(o->getScaleY());
		const ax::Vec2 c = o->getRealPosition() + ax::Vec2(15.f, 15.f);
		r = ax::Rect(c.x - w * 0.5f, c.y - h * 0.5f, w, h);
	}
	return r;
}

bool BaseGameLayer::checkBlockCollision(int a, int b)
{
	// GJBaseGameLayer::checkCollision (:421675): ids 10000 / 10001 are the players' own blocks; a first id above
	// 10001 never collides; any block with id a overlapping any block with id b
	if (a > 10001) return false;
	auto rectsFor = [&](int id, std::vector<ax::Rect>& out) {
		if (id == 10000 || id == 10001)
		{
			PlayerObject* p = id == 10000 ? _player1 : _player2;
			if (p && p->isVisible() && !p->isDead()) out.push_back(p->getOuterBounds());
			return;
		}
		auto it = _collisionBlocks.find(id);
		if (it == _collisionBlocks.end()) return;
		for (GameObject* o : it->second)
			if (o && o->_toggledOn) out.push_back(blockRectOf(o));
	};
	// A player's block (updatePlayerCollisionBlocks 2.2081 0x2185a0): the player's pose and size copied onto an always oriented block
	// (+0x2e8 = 1), so checkCollisionBlocks (0x218ec0) tests the player's own rect (mini: 18 x 18) and then the OBBs both ways.
	if (a == 10000 || a == 10001)
	{
		PlayerObject* p = a == 10000 ? _player1 : _player2;
		if (!p || !p->isVisible() || p->isDead()) return false;
		// the player's block is oriented, so its rect is the oriented box's bounding rect (getObjectRect of an oriented
		// object): a turned cube's corners reach past its 30 x 30 rect
		OBB2D* pb = p->getOrientedBox();
		const ax::Rect pg = pb ? pb->getBoundingRect() : p->gdRect();
		const ax::Rect pr(pg.origin + ax::Vec2(15.f, 15.f), pg.size);
		static OBB2D* s_blockBox = [] { OBB2D* o = OBB2D::create(ax::Vec2(0.f, 0.f), 0.f, 0.f, 0.f); o->retain(); return o; }();
		auto test = [&](GameObject* o, const ax::Rect& br) {
			if (!pr.intersectsRect(br)) return false;
			OBB2D* ob = o ? o->getOrientedBox() : nullptr;
			if (!ob)
			{
				s_blockBox->calculateWithCenter(ax::Vec2(br.getMidX() - 15.f, br.getMidY() - 15.f), br.size.width, br.size.height, 0.f);
				ob = s_blockBox;
			}
			return !pb || (pb->overlaps1Way(ob) && ob->overlaps1Way(pb));
		};
		if (b == 10000 || b == 10001)
		{
			PlayerObject* q = b == 10000 ? _player1 : _player2;
			return q && q != p && q->isVisible() && !q->isDead() && pr.intersectsRect(q->getOuterBounds());
		}
		auto it = _collisionBlocks.find(b);
		if (it == _collisionBlocks.end()) return false;
		for (GameObject* o : it->second)
		{
			if (!o || !o->_toggledOn) continue;
			const ax::Rect br = blockRectOf(o);
			if (!test(o, br)) continue;
			return true;
		}
		return false;
	}
	std::vector<ax::Rect> ra, rb;
	rectsFor(a, ra);
	if (ra.empty()) return false;
	rectsFor(b, rb);
	for (const auto& x : ra)
		for (size_t k = 0; k < rb.size(); ++k)
			if (x.intersectsRect(rb[k]))
			{
				return true;
			}
	return false;
}

// updateObjectSection 0x227f50 for the extended list: section = (int)((double)0.01f * pos) on x, and on y only when +0x36a4 = 0.01f
// (iff platformer || kA37). A change moves the LAST entry into the slot (removeObjectFromSection 0x226d60) and appends (addToSection 0x226500).
void BaseGameLayer::refreshExtendedOrder(bool init)
{
	const double yf = (_levelSettings.platformer || _levelSettings.dynamicHeight) ? (double)0.01f : 0.0;
	auto secOf = [](double v, double f) {
		if (!(v > 0.0)) return 0;
		return (int)(v < 10000000.0 ? f * v : (double)((float)f * 1e7f));
	};
	for (size_t k = 0; k < _extendedObjects.size(); ++k)
	{
		GameObject* o = _extendedObjects[k];
		const ax::Vec2 p = o->getRealPosition();
		const int sx = secOf(p.x, (double)0.01f), sy = yf > 0.0 ? secOf(p.y, yf) : 0;
		if (sx == o->_extSecX && sy == o->_extSecY) continue;
		o->_extSecX = sx;
		o->_extSecY = sy;
		if (init || k + 1 == _extendedObjects.size()) continue;   // already last: remove + append keeps the order
		_extendedObjects[k] = _extendedObjects.back();
		_extendedObjects.back() = o;
		--k;   // the entry swapped into this slot is examined next
	}
}

void BaseGameLayer::extendedResection(GameObject* o)
{
	const double yf = (_levelSettings.platformer || _levelSettings.dynamicHeight) ? (double)0.01f : 0.0;
	auto secOf = [](double v, double f) {
		if (!(v > 0.0)) return 0;
		return (int)(v < 10000000.0 ? f * v : (double)((float)f * 1e7f));
	};
	const ax::Vec2 p = o->getRealPosition();
	const int sx = secOf(p.x, (double)0.01f), sy = yf > 0.0 ? secOf(p.y, yf) : 0;
	if (sx == o->_extSecX && sy == o->_extSecY) return;
	o->_extSecX = sx;
	o->_extSecY = sy;
	// (a pose chunk on the pool: the list's reorder waits in the chunk, replayed in member order by runPoseChunks - the same
	// sequence of moves to the back as the serial order)
	if (PoseChunk* ch = t_poseChunk)
	{
		ch->extMoved.push_back(o);
		return;
	}
	extendedToBack(o);
}

void BaseGameLayer::extendedToBack(GameObject* o)
{
	auto it = std::find(_extendedObjects.begin(), _extendedObjects.end(), o);
	if (it == _extendedObjects.end()) return;
	*it = _extendedObjects.back();   // removeObjectFromSection: the last entry takes its slot
	_extendedObjects.back() = o;     // addToSection: appended
}

void BaseGameLayer::measureCollisionActions()
{
	// Collision trigger 1815 (handleObjectCollision :482313): each pair acts on an EDGE (enter, or exit with "trigger on
	// exit"). Measured HERE, after the moves and before the player update, as GD's updateCollisionBlocks (0x2187d0).
	_pendingCollisionExits.clear();
	for (size_t k = 0; k < _collisionActions.size(); ++k)
	{
		auto& c = _collisionActions[k];
		const bool now = checkBlockCollision(c.a, c.b);
		const bool was = c.was;
		c.was = now;
		const bool edge = c.onExit ? (was && !now) : (!was && now);
		if (!edge) continue;
		const CollisionAct act = c;
		if (act.onExit) { _pendingCollisionExits.push_back(act); continue; }   // postCollisionCheck, end of the tick
		toggleGroup(act.group, act.activate);
		if (act.activate) spawnGroup(act.group, 0.f, 0.0, act.remap);
	}
}

void BaseGameLayer::updateCollisionActions()
{
	// GJEffectManager::postCollisionCheck (0x25c2e0): the exit edges measured at the top of the tick
	const std::vector<CollisionAct> exits = std::move(_pendingCollisionExits);
	_pendingCollisionExits.clear();
	for (const CollisionAct& act : exits)
	{
		toggleGroup(act.group, act.activate);
		if (act.activate) spawnGroup(act.group, 0.f, 0.0, act.remap);
	}
}

void BaseGameLayer::touchStateObject(GameObject* obj, const RemapPtr& remap)
{
	// Collision State Block 3640 (:315040-315060 + registerStateObject :442591): the touch that registers it
	// spawns group 51; it stays registered while touched
	for (auto& s : _stateObjects)
		if (s.obj == obj) { s.lastTick = _tickCount; return; }
	_stateObjects.push_back({obj, _tickCount, remap});
	auto* t = static_cast<EffectGameObject*>(obj);
	const int g = t->rg(t->_targetGroupId);
	if (g > 0) spawnGroup(g, 0.f, 0.0, remap);
}

void BaseGameLayer::processStateObjects()
{
	// processStateObjects (:421383): a state block not touched this tick is dropped and spawns group 71
	for (size_t k = 0; k < _stateObjects.size();)
	{
		if (_stateObjects[k].lastTick == _tickCount) { ++k; continue; }
		const StateObj s = _stateObjects[k];
		_stateObjects.erase(_stateObjects.begin() + k);
		auto* t = static_cast<EffectGameObject*>(s.obj);
		const int g = t->rg(t->_centerGroupID);
		if (g > 0) spawnGroup(g, 0.f, 0.0, s.remap);
	}
}

void BaseGameLayer::resetTriggers22()
{
	_platformerProgress = 0;   // GJEffectManager::resetEffects
	_timers.clear();
	for (auto& [id, v] : _persistentTimers) _timers[id].time = v;   // transferPersistentItems
	for (auto& [id, v] : _persistentItems) _itemCounts[id] = v;
	_points = 0;
	_hasPoints = false;
	_eventListeners.clear();
	_eventFiredTick.clear();
	_collisionActions.clear();
	_pendingCollisionExits.clear();
	_touchActions.clear();
	_disabledGroups.clear();
	_stateObjects.clear();
	_sequenceState.clear();
	resetAreaMoves();
	_advFollows.clear();
	_advPhys.clear();
	_dynMoves.clear();   // 901 Dynamic Mode (397): like the advanced follows, nothing survives a death
	_dynRotates.clear();   // 1346 Dynamic Mode (397)
	_scaleActs.clear();
	_kfActs.clear();
	_followYs.clear();
	std::fill(std::begin(_yHist), std::end(_yHist), 0.f);
	_yHistCount = 0;
	_yHistAcc = 0.f;
	_timeWarp = 1.f;
	_warpE = 0.0;
	_tickCount = 0;
	if (_player1) _player1->_gravityMod = 1.f;
	if (_player2) _player2->_gravityMod = 1.f;
}

int BaseGameLayer::objectTypeToGameEvent(int type)
{
	switch (type)
	{
	case 3: return 50; case 4: return 51; case 5: return 27; case 6: return 26;
	case 8: return 45; case 9: return 46; case 10: return 48; case 11: return 34;
	case 12: return 35; case 13: return 37; case 14: return 53; case 15: return 54;
	case 16: return 28; case 17: return 55; case 18: return 56; case 19: return 29;
	case 21: return 61; case 22: return 62; case 23: return 57; case 24: return 58;
	case 26: return 30; case 27: return 31; case 28: return 59; case 29: return 38;
	case 30: return 63; case 31: return 62; case 32: return 39; case 33: return 32;
	case 34: return 47; case 35: return 36; case 36: return 40; case 37: return 41;
	case 38: return 42; case 41: return 33; case 42: return 52; case 43: return 43;
	case 44: return 49; case 46: return 44;
	default: return 0;
	}
}

// ---- keyframe animations (3032 keys / 3033 trigger) --------------------------------------------------------------

// playKeyframeAnimation (IDA :451933); groups by refreshKeyframeAnims :428962 (3032s by raw key 373, ordered by key 374). One command per
// key-373 value among the animation group's (76) 3032s; target = trigger's 51, else the key's 51. 3033 mods default 0 (545 / 546 -> 521 / 523).
void BaseGameLayer::addKeyframeAnimation(EffectGameObject* t)
{
	if (!_kfBuilt)
	{
		_kfBuilt = true;
		for (GameObject* o : levelObjects())
			if (o && o->getID() == 3032)
				_kfGroups[static_cast<EffectGameObject*>(o)->pI(373)].push_back(o);
		for (auto& [g, v] : _kfGroups)
			std::stable_sort(v.begin(), v.end(), [](GameObject* a, GameObject* b) {
				return static_cast<EffectGameObject*>(a)->pI(374) < static_cast<EffectGameObject*>(b)->pI(374);
			});
	}
	auto git = _groups.find(t->rg(t->pI(76)));
	if (git == _groups.end()) return;
	const float tm = t->pF(520), pxm = t->pF(521), rm = t->pF(522), sxm = t->pF(523);
	float pym = t->pF(545), sym = t->pF(546);
	if (pym == 0.f) pym = pxm;
	if (sym == 0.f) sym = sxm;
	std::set<int> seen;
	const std::vector<GameObject*> members = git->second._objects;
	for (GameObject* m : members)
	{
		if (!m || m->getID() != 3032) continue;
		auto* km = static_cast<EffectGameObject*>(m);
		const int kg = km->pI(373);
		if (!seen.insert(kg).second) continue;
		auto kit = _kfGroups.find(kg);
		if (kit == _kfGroups.end() || kit->second.empty()) continue;
		gdkf::KfAnim anim;
		anim.keyGroup = kg;
		for (GameObject* ko : kit->second)
		{
			auto* k = static_cast<EffectGameObject*>(ko);
			gdkf::KfKey key;
			const ax::Vec2 p = k->getRealPosition();
			key.x = p.x;
			key.y = p.y;
			key.scaleX = k->getScaleX();
			key.scaleY = k->getScaleY();
			key.rotX = k->_hasRotSkew ? k->_rotSkew.x : k->getRotation();
			key.rotY = k->_hasRotSkew ? k->_rotSkew.y : k->getRotation();
			key.duration = k->pF(10);
			key.easing = k->pI(30);
			key.easingRate = k->pF(85, 2.f);
			if (key.easingRate <= 0.f) key.easingRate = 2.f;   // :300690
			key.referenceOnly = k->pB(375);
			key.closeLoop = k->pB(376);
			key.proximity = k->pB(377);
			key.curve = k->pB(378);
			key.timeMode = k->pI(379);
			key.spawnGroup = k->pI(71);
			key.spawnDelay = k->pF(557);
			if (k->pF(63) != 0.f) key.spawnDelay = k->pF(63);   // :300711-300724
			key.direction = k->pI(536);
			key.revolutions = k->pI(537);
			key.targetGroup = k->pI(51);
			key.uid = k->_uniqueID;
			anim.keys.push_back(key);
		}
		// (an absent key 51 leaves _targetGroupId at -1, not 0: hence > 0, not != 0)
		const int kTarget = km->_targetGroupId > 0 ? km->_targetGroupId : km->pI(51);
		const int target = t->_targetGroupId > 0 ? t->_targetGroupId : kTarget;
		if (target <= 0) continue;
		auto cmd = std::make_shared<gdkf::KfCommand>(gdkf::buildKfCommand(anim, pxm, pym, rm, sxm, sym, tm));
		if (!cmd->valid) continue;
		KfAct a;
		a.cmd = cmd;
		a.target = target;
		a.fired.assign(cmd->keys.size(), 0);
		a.remap = t->_activeRemap;
		a.owner = t->_groups;
		// playKeyframeAnimation (2.2091 0x31f407): createKeyframeCommand's object = tryGetMainObject(trigger +0x5cc = key 71,
		// the centre group - remapped by the activation), looked up ONCE here; prepareMoveActions reads it as +0x1d8
		a.moveRef = tryGetMainObject(t->_centerGroupID);
		_kfActs.push_back(std::move(a));
	}
}

// GJEffectManager::updateEffects case 5 (IDA :486386-486722), by index (a zero-delay key spawn can add commands that
// run this same pass). elapsed += dt BEFORE the evaluation. Key spawns fire when eased progress passes 0.95.
void BaseGameLayer::prepareKeyframes(float dt)
{
	// prepareMoveActions case 5 (2.2081 0x25f3f0): every key command steps before processTransformActions, whose
	// transforms then CLAIM the key turns and move node.
	_kfXforms.clear();
	_kfLocal.clear();
	auto mainScaleDelta = [](GameObject* m) {
		const float ssx = std::fabs(m->_startScale.x), ssy = std::fabs(m->_startScale.y);
		return ax::Vec2(ssx * m->_trScale.x - ssx, ssy * m->_trScale.y - ssy);
	};
	for (size_t i = 0; i < _kfActs.size();)
	{
		if (_kfActs[i].doneStage == 2) { _kfActs.erase(_kfActs.begin() + i); continue; }
		KfAct& a = _kfActs[i];
		const bool finishing = a.doneStage == 1;
		if (!finishing) a.elapsed += dt;
		const gdkf::KfCommand& cmd = *a.cmd;
		const gdkf::KfPose pose = gdkf::evalKfCommand(cmd, a.elapsed);
		auto git = _groups.find(a.target);
		if (git != _groups.end() && !git->second._objects.empty())
		{
			// a main object with a trigger turn or scale delta queues the key move in the +0x7d8 list. Tested on the
			// COMMAND's object (2.2091 0x36a2d8: taken at creation), not the group's main object now
			GameObject* ref = a.moveRef;
			const bool localMove = ref && (ref->_trRot - ref->_areaRotOff != 0.f || mainScaleDelta(ref) != ax::Vec2(0.f, 0.f));
			const float mx = pose.dx - a.px, my = pose.dy - a.py;
			// the +0x72 pass (ran out, or stopped): every part runs even with a zero delta
			const bool forced = finishing || a.stopped;
			if (mx != 0.f || my != 0.f || forced)
			{
				if (localMove)
				{
					_blockedMoves.insert(a.target);
					_kfLocal.push_back({a.target, ref, mx, my});
				}
				else
				{
					CCMoveNode*& node = _effectManager->_activeMoveActions[a.target];
					if (!node) node = _effectManager->takeMoveNode();
					node->_newPosStatic.x = (double)mx + node->_newPosStatic.x;
					node->_newPosStatic.y = (double)my + node->_newPosStatic.y;
					node->_newPosOptimized.x = (double)mx + node->_newPosOptimized.x;
					node->_newPosOptimized.y = (double)my + node->_newPosOptimized.y;
				}
			}
			// the turn: a temp rotation command about the group's main object (+0x28 = +0x2c = the target, no lock)
			const float dr = (float)(pose.rot - a.prot);
			// (the temp command's +0xa0 and +0xa8 both take the delta: the optimized list turns by it too - 2.2091 0x36a8b3)
			if (dr != 0.f || forced) _effectManager->_activeRotateActions.push_back({a.target, dr, a.target, false, false, forced, dr, 1});
			// the scale: a temp transform command (+0x122 = 1, old scale in +0x128 / +0x130), skipped below 0.01
			if (forced || (std::fabs(pose.scaleX) >= 0.01 && std::fabs(pose.scaleY) >= 0.01 && (pose.scaleX != a.psx || pose.scaleY != a.psy)))
				_kfXforms.push_back({i, pose.scaleX, pose.scaleY});
		}
		a.prot = pose.rot;
		a.px = pose.dx;
		a.py = pose.dy;
		// key spawns: entry j carries key j+1's spawn, due once the eased timeline passes the key
		std::vector<std::pair<int, float>> due;
		const size_t n = cmd.keys.size();
		if (n >= 2)
		{
			const double tl = gdkf::kfTimelinePos(cmd, a.elapsed);
			double cum = 0.0;
			for (size_t j = 0; j + 1 < n; ++j)
			{
				const gdkf::KfObj& k = cmd.keys[j];
				const double start = cum;
				cum += k.duration;
				if (a.fired[j]) continue;
				const bool last = j + 2 == n;
				bool reached = tl >= cum && (!last || a.elapsed >= cmd.total);
				if (!reached && k.proximity && k.duration > 0.0 && tl > start)
				{
					float e = (float)((tl - start) / k.duration);
					if (k.easing > 0 && !k.refOnly && k.segTotal <= 0.0) e = PlayLayer::gdEasedValue(e, k.easing, k.easingRate);
					reached = e > 0.95f;
				}
				if (reached)
				{
					a.fired[j] = 1;
					if (k.spawnGroup > 0) due.push_back({k.spawnGroup, k.spawnDelay});
				}
			}
		}
		if (a.stopped) a.doneStage = 2;
		else if (!finishing && a.elapsed >= cmd.total) a.doneStage = 1;
		else if (finishing) a.doneStage = 2;
		const RemapPtr remap = a.remap;   // spawnGroup may grow _kfActs: `a` is not used after this
		for (const auto& [g, d] : due) spawnGroup(g, d, 0.0, remap);
		++i;
	}
}

// Keyframe commands' temp transforms (processTransformActions, after the 2067 commands): target = centre = the group (command
// +0x28 = +0x2c, createKeyframeCommand 0x25cd10), +0x122 = 1; each claims the (target, target) turns and the group's move node.
void BaseGameLayer::processKeyframes(float dt)
{
	(void)dt;
	for (const KfXform& x : _kfXforms)
	{
		if (x.act >= _kfActs.size()) continue;
		KfAct& a = _kfActs[x.act];
		transformGroup(a.target, tryGetMainObject(a.target), x.sx, x.sy, a.psx, a.psy, true, false, a.target);
		a.psx = x.sx;
		a.psy = x.sy;
	}
	_kfXforms.clear();
}

// processMoveActions (2.2081 0x22d5b0), the +0x7d8 list: the key move turned by -(main +0x2a8) and stretched per axis by
// (1 + main +0x2b8 / +0x2bc), read after this tick's transforms and turns. GD adds it into the node's double sum; here it is applied after.
void BaseGameLayer::applyKeyframeLocalMoves()
{
	for (const KfLocal& l : _kfLocal)
	{
		auto git = _groups.find(l.target);
		if (git == _groups.end()) continue;
		GameObject* ref = l.ref;
		const float r = -(ref->_trRot - ref->_areaRotOff) * 0.017453292f;
		const float c = std::cos(r), s = std::sin(r);
		const float vx = c * l.mx - s * l.my, vy = s * l.mx + c * l.my;
		const float ssx = std::fabs(ref->_startScale.x), ssy = std::fabs(ref->_startScale.y);
		const ax::Vec2 sd(ssx * ref->_trScale.x - ssx, ssy * ref->_trScale.y - ssy);
		const float mx = (sd.x + 1.f) * vx, my = (sd.y + 1.f) * vy;
		if (mx != 0.f || my != 0.f)
			for (GameObject* o : git->second._objects)
				if (o) gdMoveObject(o, mx, my);
	}
	_kfLocal.clear();
}

// processRotationActions (2.2091 0x334450), centred: T = {cosf(-r), sinf(-r), -sinf(-r), cosf(-r), cen}, r = turn * 0.0174532924f (libcocos2d 0x3880).
// Member: w = (float)((pos - (double)area) - (double)cen), p = __CCPointApplyAffineTransform(w, T) (0x66e0), pos = (((double)(float)(claim + p) - pos) + (double)area) + pos.
void BaseGameLayer::rotateGdTurnPos(GameObject* o, float cx, float sx, float cenX, float cenY, float cmx, float cmy, double& nx,
									double& ny, float& dx, float& dy)
{
	const ax::Vec2 rp = o->getRealPosition();
	const double xd = o->_isUIObject ? (double)rp.x : o->gdPosXD(), yd = o->_isUIObject ? (double)rp.y : o->gdPosYD();
	const double ax_ = (double)o->_areaOff.x, ay_ = (double)o->_areaOff.y;
	const float wx = (float)((xd - ax_) - (double)cenX), wy = (float)((yd - ay_) - (double)cenY);
	const float ta = cx, tb = sx, tc = -sx, td = cx;   // (cy * scaleX, sy * scaleX, -sx * scaleY, cx * scaleY; scale 1)
	const float px = (float)(((double)tc * (double)wy + (double)ta * (double)wx) + (double)cenX);
	const float py = (float)(((double)tb * (double)wx + (double)td * (double)wy) + (double)cenY);
	nx = (((double)(cmx + px) - xd) + ax_) + xd;
	ny = (((double)(cmy + py) - yd) + ay_) + yd;
	dx = (float)(nx - xd);
	dy = (float)(ny - yd);
}

// after the bookkeeping move by (dx, dy): the double position GD wrote (poseMember does the same)
void BaseGameLayer::setTurnedPosD(GameObject* o, double nx, double ny)
{
	if (o->_isUIObject) return;
	o->syncOffD();
	o->_offDX = nx - (double)o->_startPosition.x;
	o->_offDY = ny - (double)o->_startPosition.y;
}

// the centre's position for processRotationActions: (float)(its double position - (double)its area offset)
static inline ax::Vec2 odTurnCentre(GameObject* c)
{
	const ax::Vec2 p = c->getRealPosition();
	const double x = c->_isUIObject ? (double)p.x : c->gdPosXD(), y = c->_isUIObject ? (double)p.y : c->gdPosYD();
	return ax::Vec2((float)(x - (double)c->_areaOff.x), (float)(y - (double)c->_areaOff.y));
}

// libcocos2d CCNode::nodeToParentTransform's angle (0x3880): cosf / sinf of -(deg * 0.0174532924f)
static inline void odTurnCS(float deg, float& c, float& s)
{
	c = 1.f;
	s = 0.f;
	if (deg != 0.f)
	{
		const float r = -(deg * 0.01745329252f);
		c = std::cos(r);
		s = std::sin(r);
	}
}

// ------------------------------------------------------------------ the parallel move kernel (see MoveOp)

// one pool thread's share of a run's deferred work: section filings, turned objects, stats
struct BaseGameLayer::MoveCtx
{
	std::vector<GameObject*> sect, turned, particles;
	uint64_t moved = 0, sectMoves = 0, eagerMoves = 0, turnAll = 0, turnNear = 0;
};
uint64_t g_odTurnStat[4] = {};   // (perf log: turned objects; of them in the sections the last walk visited, +-2; in the layer)
namespace
{
	std::mutex s_moveCtxMutex;
	std::vector<BaseGameLayer::MoveCtx*> s_moveCtxs;
	BaseGameLayer::MoveCtx& moveCtx()
	{
		thread_local BaseGameLayer::MoveCtx* c = nullptr;
		if (!c)
		{
			c = new BaseGameLayer::MoveCtx();
			std::lock_guard<std::mutex> l(s_moveCtxMutex);
			s_moveCtxs.push_back(c);
		}
		return *c;
	}
}

const std::vector<GameObject*>& BaseGameLayer::moveOpList(const MoveOp& op) const
{
	// (a rotation of a group with lazy members turns those through their rigid combinations)
	return !_lazyOn ? op.group->_objects : op.group->_eagerObjects;
}

const std::vector<int>& BaseGameLayer::coGroups(GroupProperties& g)
{
	if (g._coFor != g._objVer)
	{
		g._coGroups.clear();
		for (GameObject* o : g._objects)
			if (o) g._coGroups.insert(g._coGroups.end(), o->_groups.begin(), o->_groups.end());
		std::sort(g._coGroups.begin(), g._coGroups.end());
		g._coGroups.erase(std::unique(g._coGroups.begin(), g._coGroups.end()), g._coGroups.end());
		g._coFor = g._objVer;
	}
	return g._coGroups;
}

bool BaseGameLayer::moveOpParallel(const MoveOp& op)
{
	const bool eager = _lazyOn;
	const auto& L = moveOpList(op);
	// (a short list joins the run around it instead of splitting it; a run under 256 entries still runs
	// serially)
	static const size_t minList = 1;
	if (L.size() < minList) return false;
	GroupProperties& g = *op.group;
	// (a follow outside the lazy-follow path makes a lazy-combination member it moves ordinary for good - banLazy: serial)
	if (op.follow && !op.lazyFollow && g._hasLazyMember) return false;
	// (an eager list is the full list minus lazy members plus re-eagerized ones, each once per group slot (_eagerMask): it
	// names an object twice only where the full list does - its verdict is the full list's)
	const auto& D = g._objects;
	uint32_t& checkedFor = g._dupObjFor;
	bool& dup = g._dupObj;
	const uint32_t ver = g._objVer;
	(void)eager;
	(void)L;
	if (checkedFor != ver)
	{
		// a list naming an object twice (a key-57 repeat) moves it twice in a row: serial
		static uint32_t s_stamp = 0;
		const uint32_t st = ++s_stamp;
		dup = false;
		for (GameObject* o : D)
		{
			if (!o) continue;
			if (o->_dupStamp == st) { dup = true; break; }
			o->_dupStamp = st;
		}
		checkedFor = ver;
	}
	return !dup;
}

void BaseGameLayer::runMoveOpSerial(const MoveOp& op)
{
	g_odDbg[2] += moveOpList(op).size();
	struct SerMs { double t; ~SerMs() { g_odMoveMs[4] += odMsNow() - t; } } serMs{odMsNow()};
	if (op.follow)
	{
		runFollowOpSerial(op);
		return;
	}
	if (op.rot)
	{
		// (the rigid combinations take the same node transform and centre the members do - rotateGroupDelta's)
		float c = 1.f, sn = 0.f;
		ax::Vec2 cpos(0.f, 0.f);
		if (op.gdTurn)
		{
			odTurnCS(op.turnDeg, c, sn);
			cpos = odTurnCentre(op.centre);
		}
		rotateLazyCombos(op.groupID, op.gdTurn ? op.centre : nullptr, cpos, c, sn, op.deg, op.lock, op.cmx, op.cmy);
		// (a banned / eager member of a rigid combination moved by a turn is still the group-move path)
		const bool igm = _inGroupMove;
		_inGroupMove = true;
		// (the light path walks the eager list - the parallel kernel's moveOpList - instead of skipping each lazy member)
		rotateGroupDeltaLight(moveOpList(op), op);
		_inGroupMove = igm;
	}
	if (op.move) moveGroupMembers(op.groupID, *op.group, op.x, op.y, op.sx, op.sy);
}

// rotateGroupDelta for a move op that runs serially: the same float expressions, but the sleep records take the parallel
// kernel's marks (turnObjectPar: HOT_MOVED | HOT_TURNED) instead of a full wake.
void BaseGameLayer::rotateGroupDeltaLight(const std::vector<GameObject*>& objs, const MoveOp& op)
{
	float c = 1.f, s = 0.f;
	ax::Vec2 cen(0.f, 0.f);
	if (op.gdTurn)
	{
		odTurnCS(op.turnDeg, c, s);
		cen = odTurnCentre(op.centre);
	}
	for (GameObject* obj : objs)
	{
		if (!obj || obj->_lazy) continue;   // (a rigid combination's member: rotateLazyCombos)
		g_odDbg[0]++;
		if (obj->getParent()) g_odDbg[1]++;
		auto mark = [&] {
			if (obj->_hotIdx < _hot.size())
				if (HotObj& h = _hot[obj->_hotIdx]; h.o == obj) h.flags |= HOT_MOVED | HOT_TURNED;
		};
		if (op.gdTurn)
		{
			double nx, ny;
			float dx, dy;
			rotateGdTurnPos(obj, c, s, cen.x, cen.y, op.cmx, op.cmy, nx, ny, dx, dy);
			if (dx != 0.f || dy != 0.f)
			{
				obj->_rotAcc += ax::Vec2(dx, dy);
				mark();
				gdMoveObject(obj, dx, dy);
			}
			setTurnedPosD(obj, nx, ny);
		}
		if (op.deg != 0.f && triggerSpins(obj))
		{
			mark();
			const bool was = obj->_rotPending;
			obj->addRotationRaw(op.deg);
			if (obj->_hasParticle) obj->flushRotation();   // (a particle's emission follows the turn at once)
			else if (!was) _rotPendingList.push_back(obj);
			obj->_trRot += op.deg;
			obj->_trRotY += op.deg;
		}
	}
	odwake::touch(5);
}

// gdMoveObject for a member of a parallel run: the same fields and float expressions; the section change waits for the
// run's end (refileSection with the section of the last x move)
void BaseGameLayer::moveObjectPar(GameObject* obj, float x, float y, MoveCtx& ctx)
{
	ctx.moved++;
	obj->_frozenSecY = -1;   // (as gdMoveObject: a move re-files the y section)
	if (obj->_lazyCombo && !obj->_lazyBanned) ctx.eagerMoves++;   // (an eager member, in the group-move path)
	if (obj->_hotIdx < _hot.size())
	{
		HotObj& h = _hot[obj->_hotIdx];
		if (h.o == obj) h.flags |= HOT_MOVED;   // (odwake: once per batch, runMoveOps)
	}
	if (obj->_prevPosTick != GameObject::s_physTick)
	{
		obj->_prevPosOffset = obj->_startPosOffset;
		obj->_prevPosTick = GameObject::s_physTick;
	}
	keepFirstPosition(obj);
	obj->addPosOffset(x, y);
	if (x != 0)
	{
		if (obj->_isUIObject) return;
		int section = BaseGameLayer::sectionForPos(obj->gdSectionXFast());
		section = section - 1 < 0 ? 0 : section - 1;
		const int cur = obj->_sectPending ? obj->_pendSection : obj->_section;
		if (cur != section)
		{
			ctx.sectMoves++;
			if (!obj->_sectPending)
			{
				obj->_sectPending = true;
				ctx.sect.push_back(obj);
			}
			obj->_pendSection = section;
		}
	}
}

// rotateGroupDelta's body for one member (the centre's position snapshot taken when the run started)
void BaseGameLayer::turnObjectPar(const MoveOp& op, GameObject* obj, MoveCtx& ctx)
{
	if (obj->_lazy) return;   // (a stale entry: rotateLazyCombos turned it)
	ctx.turnAll++;
	if (obj->_section >= _prevSection - 2 && obj->_section < _nextSection + 2) ctx.turnNear++;
	auto wake = [&] {
		if (obj->_hotIdx < _hot.size())
		{
			HotObj& h = _hot[obj->_hotIdx];
			if (h.o == obj) h.flags |= HOT_MOVED | HOT_TURNED;
		}
	};
	if (op.gdTurn)
	{
		double nx, ny;
		float dx, dy;
		rotateGdTurnPos(obj, op.c, op.s, op.cpos.x, op.cpos.y, op.cmx, op.cmy, nx, ny, dx, dy);
		if (dx != 0.f || dy != 0.f)
		{
			obj->_rotAcc += ax::Vec2(dx, dy);
			wake();
			moveObjectPar(obj, dx, dy, ctx);
		}
		setTurnedPosD(obj, nx, ny);
	}
	if (op.deg != 0.f && triggerSpins(obj))
	{
		wake();
		const bool was = obj->_rotPending;
		obj->addRotationRaw(op.deg);
		if (!was) (obj->_hasParticle ? ctx.particles : ctx.turned).push_back(obj);
		obj->_trRot += op.deg;
		obj->_trRotY += op.deg;
	}
}

// moveGroupMembers' body for one member of a list that names it once
void BaseGameLayer::moveMemberPar(const MoveOp& op, GameObject* obj, MoveCtx& ctx)
{
	if (obj->_lazy) return;   // (a stale entry: it went lazy since)
	if (obj->_staticMove)
	{
		if (op.sx != 0 || op.sy != 0) moveObjectPar(obj, obj->_lockX ? 0.f : op.sx, op.sy, ctx);
	}
	else if (obj->getGameObjectType() == kGameObjectTypeDecoration)
	{
		if (op.x != 0 || op.y != 0) moveObjectPar(obj, obj->_lockX ? 0.f : op.x, op.y, ctx);
	}
	else if (op.sx != 0 || op.sy != 0)
		moveObjectPar(obj, obj->_lockX ? 0.f : op.sx, op.sy, ctx);   // (moveObjects: +0x2c8)
}

void BaseGameLayer::runMoveBatch(const std::vector<size_t>& batch)
{
	const double tb0 = odMsNow();
	// the serial parts first, in op order: the lazy combinations' adds (and an eager list's compaction), the turn constants,
	// the centres' positions (no earlier op of the run moves a centre)
	for (size_t k : batch)
	{
		MoveOp& op = _moveOps[k];
		if (op.follow)
		{
			if (op.lazyFollow) followLazyCombos(op.groupID, *op.group, op.x, op.y);
			continue;
		}
		if (op.move)
		{
			++_moveStamp;
		}
		// (an op turns, then moves - runMoveBatch's kernel order)
		if (op.rot)
		{
			// (processRotationActions' node transform and centre, once per op: turnObjectPar's rotateGdTurnPos)
			op.c = 1.f;
			op.s = 0.f;
			op.cpos = ax::Vec2(0.f, 0.f);
			if (op.gdTurn)
			{
				odTurnCS(op.turnDeg, op.c, op.s);
				op.cpos = odTurnCentre(op.centre);
			}
			rotateLazyCombos(op.groupID, op.gdTurn ? op.centre : nullptr, op.cpos, op.c, op.s, op.deg, op.lock, op.cmx, op.cmy);
		}
		if (op.move) moveLazyCombos(op.groupID, *op.group, op.x, op.y, op.sx, op.sy);
	}
	const double tb1 = odMsNow();
	g_odMoveMs[0] += tb1 - tb0;
	struct Task { uint32_t op, b, e; };
	static std::vector<Task> tasks;
	tasks.clear();
	// (objects per pool task. Each object's move / turn touches only that object - the size only changes
	// how the work is shared out)
	static const size_t kChunk = 256;
	for (size_t k : batch)
	{
		const size_t n = moveOpList(_moveOps[k]).size();
		for (size_t b = 0; b < n; b += kChunk) tasks.push_back({(uint32_t)k, (uint32_t)b, (uint32_t)std::min(n, b + kChunk)});
	}
	OdPool::get().run(tasks.size(), 1, [this](size_t tb, size_t te) {
		MoveCtx& ctx = moveCtx();
		for (size_t t = tb; t < te; t++)
		{
			const Task& T = tasks[t];
			const MoveOp& op = _moveOps[T.op];
			const auto& L = moveOpList(op);
			for (size_t i = T.b; i < T.e; i++)
			{
				// (the object's whole hot block - private head to _areaOff, ~4 lines - well ahead, then its sleep record once
				// _hotIdx is in cache)
				if (i + 16 < T.e)
					if (GameObject* p = L[i + 16])
					{
						const char* hb = reinterpret_cast<const char*>(&p->_hotIdx);
						OD_PREFETCH(hb - 64); OD_PREFETCH(hb); OD_PREFETCH(hb + 64); OD_PREFETCH(hb + 128); OD_PREFETCH(hb + 192);
					}
				if (i + 6 < T.e)
					if (GameObject* p = L[i + 6]; p && p->_hotIdx < _hot.size()) OD_PREFETCH(&_hot[p->_hotIdx]);
				GameObject* obj = L[i];
				if (!obj) continue;
				if (op.follow)
				{
					if (!obj->_lazy) moveObjectPar(obj, obj->_lockX ? 0.f : op.x, op.y, ctx);   // (stale entry: went lazy; +0x2c8 processFollowActions)
					continue;
				}
				if (op.rot) turnObjectPar(op, obj, ctx);
				if (op.move) moveMemberPar(op, obj, ctx);
			}
		}
	});
	const double tb2 = odMsNow();
	g_odMoveMs[1] += tb2 - tb1;
	struct PostMs { double t; ~PostMs() { g_odMoveMs[2] += odMsNow() - t; } } postMs{tb2};
	std::lock_guard<std::mutex> l(s_moveCtxMutex);
	static std::vector<GameObject*> refile;
	refile.clear();
	for (MoveCtx* c : s_moveCtxs)
		for (GameObject* o : c->sect)
		{
			if (o->_pendSection != o->_section) refile.push_back(o);
			else o->_sectPending = false;
		}
	// the extended-collision list's re-filing, in GD's order: op by op, each group's members in list order
	if (!_extendedObjects.empty())
		for (size_t k : batch)
		{
			GroupProperties& g = *_moveOps[k].group;
			if (g._extFor != g._objVer)
			{
				g._extMembers.clear();
				for (GameObject* o : g._objects)
					if (o && o->_inExtendedList) g._extMembers.push_back(o);
				g._extFor = g._objVer;
			}
			for (GameObject* o : g._extMembers) extendedResection(o);
		}
	for (GameObject* o : refile) noteMovedActive(o);
	if (refile.size() < 8)
		for (GameObject* o : refile)
		{
			o->_sectPending = false;
			refileSection(o, o->_pendSection);
		}
	else
		refileBatch(refile);
	for (MoveCtx* c : s_moveCtxs)
	{
		for (GameObject* o : c->particles) o->flushRotation();   // (a particle's emission follows the turn at once)
		_rotPendingList.insert(_rotPendingList.end(), c->turned.begin(), c->turned.end());
		g_odMovedObjects += c->moved;
		g_odTurnStat[0] += c->turnAll;
		g_odTurnStat[1] += c->turnNear;
		c->turnAll = c->turnNear = 0;
		g_odSectionMoves += c->sectMoves;
		_lazyStats[1] += c->eagerMoves;
		c->sect.clear();
		c->particles.clear();
		c->turned.clear();
		c->moved = c->sectMoves = c->eagerMoves = 0;
	}
}

// The end state of refileSection for each object (_section -> _pendSection, all flagged _sectPending): each section stays in uid
// order, minus the leavers, plus the arrivals (before an equal uid, as lower_bound inserts); _sectionHot is kept in step.
void BaseGameLayer::refileBatch(std::vector<GameObject*>& objs)
{
	auto inStep = [&](int i) {
		return i >= 0 && (size_t)i < _sectionHot.size() && (size_t)i < _sectionHotDirty.size() && !_sectionHotDirty[i] &&
			   _sectionHot[i].size() == _sectionObjects[i].size();
	};
	auto byUid = [](GameObject* x, GameObject* y) { return x->_uniqueID < y->_uniqueID; };
	// (each section is one task: its leavers out, then - once every section's leavers are out - its arrivals in; the
	// shared containers are grown first, so the tasks only touch their own section's lists and flags)
	int maxSec = -1;
	for (GameObject* o : objs) maxSec = std::max(maxSec, std::max(o->_section, o->_pendSection));
	while (maxSec >= (int)_sectionObjects.size()) _sectionObjects.push_back({});
	if (maxSec >= 0 && (size_t)maxSec >= _sectionHotDirty.size()) _sectionHotDirty.resize(maxSec + 1, 1);
	auto runTasks = [&](size_t n, auto&& fn) {
		if (n < 4) { for (size_t t = 0; t < n; t++) fn(t); }
		else OdPool::get().run(n, 1, [&](size_t b0, size_t e0) { for (size_t t = b0; t < e0; t++) fn(t); });
	};
	struct Range { size_t i, j; };
	static std::vector<Range> ranges;
	// leavers, by source section: found by uid (binary search, as refileSection), then one compaction of the pointer list
	std::sort(objs.begin(), objs.end(), [](GameObject* a, GameObject* b) {
		return a->_section != b->_section ? a->_section < b->_section : a->_uniqueID < b->_uniqueID;
	});
	ranges.clear();
	for (size_t i = 0; i < objs.size();)
	{
		size_t j = i;
		while (j < objs.size() && objs[j]->_section == objs[i]->_section) j++;
		ranges.push_back({i, j});
		i = j;
	}
	runTasks(ranges.size(), [&](size_t t) {
		const size_t i = ranges[t].i, j = ranges[t].j;
		const int src = objs[i]->_section;
		if (src < 0 || src >= (int)_sectionObjects.size()) return;
		thread_local std::vector<size_t> pos;
		auto& vec = _sectionObjects[src];
		const bool hot = inStep(src);
		bool found = true;
		pos.clear();
		for (size_t k = i; k < j; k++)
		{
			GameObject* o = objs[k];
			auto it = std::lower_bound(vec.begin(), vec.end(), o, byUid);
			while (it != vec.end() && *it != o && (*it)->_uniqueID == o->_uniqueID) ++it;
			if (it != vec.end() && *it == o) pos.push_back((size_t)(it - vec.begin()));
			else found = false;
		}
		std::sort(pos.begin(), pos.end());
		pos.erase(std::unique(pos.begin(), pos.end()), pos.end());
		if (!pos.empty())
		{
			std::vector<uint32_t>* sh = hot ? &_sectionHot[src] : nullptr;
			size_t w = pos[0], p = 0;
			for (size_t r = pos[0]; r < vec.size(); r++)
			{
				if (p < pos.size() && pos[p] == r) { p++; continue; }
				vec[w] = vec[r];
				if (sh) (*sh)[w] = (*sh)[r];
				w++;
			}
			vec.resize(w);
			if (sh) sh->resize(w);
		}
		if (!found)
			for (size_t k = i; k < j; k++) vec.erase(std::remove(vec.begin(), vec.end(), objs[k]), vec.end());   // (refileSection's fallback)
		if (!hot || !found) _sectionHotDirty[src] = 1;   // (sectionChanged)
	});
	// arrivals, by destination section in uid order: insertion places by binary search on the old list (an arrival before
	// an equal uid, as lower_bound inserts), then one merge of the pointer lists
	std::sort(objs.begin(), objs.end(), [](GameObject* a, GameObject* b) {
		return a->_pendSection != b->_pendSection ? a->_pendSection < b->_pendSection : a->_uniqueID < b->_uniqueID;
	});
	ranges.clear();
	for (size_t i = 0; i < objs.size();)
	{
		size_t j = i;
		while (j < objs.size() && objs[j]->_pendSection == objs[i]->_pendSection) j++;
		ranges.push_back({i, j});
		// (a sleep record for every arrival into a section whose index is in step: ensureHot grows _hot - not in a task)
		if (inStep(objs[i]->_pendSection))
			for (size_t k = i; k < j; k++) ensureHot(objs[k]);
		i = j;
	}
	runTasks(ranges.size(), [&](size_t t) {
		const size_t i = ranges[t].i, j = ranges[t].j;
		const int dst = objs[i]->_pendSection;
		thread_local std::vector<size_t> pos;
		thread_local std::vector<GameObject*> mergedObjs;
		thread_local std::vector<uint32_t> mergedHot;
		auto& vec = _sectionObjects[dst];
		const bool hot = inStep(dst);
		pos.clear();
		for (size_t k = i; k < j; k++) pos.push_back((size_t)(std::lower_bound(vec.begin(), vec.end(), objs[k], byUid) - vec.begin()));
		mergedObjs.clear();
		mergedHot.clear();
		size_t from = 0;
		for (size_t k = i; k < j; k++)
		{
			const size_t at = pos[k - i];
			mergedObjs.insert(mergedObjs.end(), vec.begin() + from, vec.begin() + at);
			if (hot) mergedHot.insert(mergedHot.end(), _sectionHot[dst].begin() + from, _sectionHot[dst].begin() + at);
			from = at;
			mergedObjs.push_back(objs[k]);
			if (hot) mergedHot.push_back(objs[k]->_hotIdx);   // (ensureHot ran above)
		}
		mergedObjs.insert(mergedObjs.end(), vec.begin() + from, vec.end());
		if (hot) mergedHot.insert(mergedHot.end(), _sectionHot[dst].begin() + from, _sectionHot[dst].end());
		vec.swap(mergedObjs);
		if (hot) _sectionHot[dst].swap(mergedHot);
		else _sectionHotDirty[dst] = 1;   // (sectionChanged)
		for (size_t k = i; k < j; k++)
		{
			objs[k]->_section = dst;
			objs[k]->_sectPending = false;
		}
	});
}

void BaseGameLayer::runMoveOps()
{
	const bool par = OdPool::get().threads() > 1;
	static const size_t kMinParallel = 256;
	static std::vector<size_t> batch;
	size_t i = 0;
	g_odDbg[7] += _moveOps.size();
	struct TotMs { double t; ~TotMs() { g_odMoveMs[3] += odMsNow() - t; } } totMs{odMsNow()};
	if (!_moveOps.empty()) odwake::touch(5);   // (the kernel's HOT_MOVED / HOT_TURNED wakes)
	while (i < _moveOps.size())
	{
		if (!par || !moveOpParallel(_moveOps[i]))
		{
			runMoveOpSerial(_moveOps[i]);
			i++;
			continue;
		}
		batch.clear();
		// (b conflicts with the batch when some a in it has b's group, has b's group among its members' groups (coGroups), or is
		// a group b's centre is in; long lists (> 64) are binary-searched per candidate)
		static std::vector<uint32_t> coStamp, idStamp;
		static std::vector<uint8_t> idRot;
		static std::vector<const std::vector<int>*> bigCo;
		static uint32_t stamp = 0;
		if (++stamp == 0) { std::fill(coStamp.begin(), coStamp.end(), 0u); std::fill(idStamp.begin(), idStamp.end(), 0u); stamp = 1; }
		bigCo.clear();
		auto marked = [&](const std::vector<uint32_t>& v, int id) { return id >= 0 && (size_t)id < v.size() && v[id] == stamp; };
		auto addToBatch = [&](size_t k) {
			batch.push_back(k);
			const MoveOp& a = _moveOps[k];
			if (a.groupID >= 0)
			{
				if ((size_t)a.groupID >= idStamp.size()) { idStamp.resize((size_t)a.groupID + 1, 0u); idRot.resize(idStamp.size(), 0); }
				idStamp[a.groupID] = stamp;
				idRot[a.groupID] = a.rot ? 1 : 0;
			}
			const auto& ca = coGroups(*a.group);
			if (ca.size() > 64) { bigCo.push_back(&ca); return; }
			for (int g : ca)
			{
				if (g < 0) continue;
				if ((size_t)g >= coStamp.size()) coStamp.resize((size_t)g + 1, 0u);
				coStamp[g] = stamp;
			}
		};
		addToBatch(i);
		size_t total = moveOpList(_moveOps[i]).size();
		size_t j = i + 1;
		for (; j < _moveOps.size(); j++)
		{
			const MoveOp& b = _moveOps[j];
			if (!moveOpParallel(b)) break;
			bool ok = true;
			{
				int why = -1;
				if (marked(idStamp, b.groupID))
				{
					why = 0;
					g_odBreak[3 + (idRot[b.groupID] ? 1 : 0) + (b.rot ? 2 : 0)]++;
				}
				else if (marked(coStamp, b.groupID)) why = 1;
				else
					for (const auto* ca : bigCo)
						if (std::binary_search(ca->begin(), ca->end(), b.groupID)) { why = 1; break; }
				if (why < 0 && b.centre)
					for (int g : b.centre->_groups)
						if (marked(idStamp, g)) { why = 2; break; }
				if (why >= 0)
				{
					g_odBreak[why]++;
					ok = false;
				}
			}
			if (!ok) break;
			addToBatch(j);
			total += moveOpList(b).size();
		}
		if (total < kMinParallel)
			for (size_t k : batch) runMoveOpSerial(_moveOps[k]);
		else
		{
			g_odDbg[5] += total;
			g_odDbg[6]++;
			runMoveBatch(batch);
		}
		i = j;
	}
}

void BaseGameLayer::flushPendingRotations()
{
	for (GameObject* o : _rotPendingList)
		if (o->_rotPending && o->getParent() && !o->_gpuDetached) o->flushRotation();   // (out of the layer: when the walk streams it in;
																								   // GPU-posed: drawn turned already)
	_rotPendingList.clear();
}

bool BaseGameLayer::triggerSpins(const GameObject* o) const
{
	return _levelSettings.freeRotation || o->_canRotateFree;
}

// GJBaseGameLayer::getGroupParent (:423296): the parent-group dict (this+611), fed by object key 274.
GameObject* BaseGameLayer::groupParent(int group)
{
	if (group <= 0) return nullptr;
	auto it = _groupParents.find(group);
	return it == _groupParents.end() ? nullptr : it->second;
}

// GJBaseGameLayer::getSingleGroupObject (:423244): the group's object when it holds exactly one.
GameObject* BaseGameLayer::singleGroupObject(int group)
{
	if (group <= 0) return nullptr;
	auto git = _groups.find(group);
	if (git == _groups.end() || git->second._objects.size() != 1) return nullptr;
	return git->second._objects.front();
}

// GJBaseGameLayer::tryGetMainObject (:423396): parent first, then a single-object group, else nothing.
GameObject* BaseGameLayer::tryGetMainObject(int group)
{
	if (group <= 0) return nullptr;
	if (GameObject* p = groupParent(group)) return p;
	return singleGroupObject(group);
}

void BaseGameLayer::addRemapTargets(std::set<int>& groups, const std::vector<GameObject*>& objects)
{
	// GJBaseGameLayer::addRemapTargets: the spawn remaps' pairs as an undirected graph (a <-> b), then every group
	// reachable from one in the set joins it (the walk runs over the growing list)
	std::unordered_map<int, std::unordered_set<int>> links;
	for (GameObject* o : objects)
	{
		if (!o || !o->_isTrigger || o->getID() != 1268) continue;
		for (const auto& [a, b] : static_cast<EffectGameObject*>(o)->_remap)
		{
			links[a].insert(b);
			links[b].insert(a);
		}
	}
	if (links.empty()) return;
	std::vector<int> walk(groups.begin(), groups.end());
	for (size_t i = 0; i < walk.size(); i++)
		if (auto it = links.find(walk[i]); it != links.end())
			for (int g : it->second)
				if (groups.insert(g).second) walk.push_back(g);
}

void BaseGameLayer::optimizeMoveGroups(const std::vector<GameObject*>& objects)
{
	// optimizeMoveGroups (2.2081 0x230a20; 2.206 IDA :452260), first in updateSpecialGroupData: `mains` = groups whose main object is
	// promoted, `wholes` = groups whose every member is (rotate / scale targets). Key offsets: +0x5c8 51, +0x5cc 71, +0x608 395, +0x624 401, +0x614 538.
	std::set<int> mains, wholes;
	for (GameObject* o : objects)
	{
		if (!o || !o->_isTrigger) continue;
		const auto* e = static_cast<EffectGameObject*>(o);
		switch (o->getID())
		{
		case 901: mains.insert(e->pI(71)); mains.insert(e->pI(395)); break;
		case 1346: wholes.insert(e->pI(51)); mains.insert(e->pI(71)); mains.insert(e->pI(401)); break;
		case 2067: mains.insert(e->pI(71)); wholes.insert(e->pI(51)); break;
		case 1347: case 3016: case 3661: mains.insert(e->pI(71)); break;
		case 2915: mains.insert(e->pI(51)); break;
		case 3006: case 3007: case 3008:
		{
			const int g = e->pI(538) != 0 ? e->pI(538) : e->pI(71);
			if (g > 0) mains.insert(g);
			break;
		}
		default: break;
		}
	}
	addRemapTargets(mains, objects);
	addRemapTargets(wholes, objects);
	// moveObjectToStaticGroup (0x231410) acts only on an object still in the optimized arrays (+0x512: decorations)
	auto promote = [](GameObject* o) {
		if (o && o->getGameObjectType() == kGameObjectTypeDecoration) o->_staticMove = true;
	};
	for (int g : mains)
		if (g > 0) promote(tryGetMainObject(g));
	for (int g : wholes)
		if (auto it = _groups.find(std::clamp(g, 0, 9999)); it != _groups.end())
			for (GameObject* o : it->second._objects) promote(o);
	for (auto& [g, gp] : _groups) gp._staticKnown = false;   // (groupHasStatic: a promotion changes the answer)
}

// ------------------------------------------------------------------ lazy group combinations (see LazyCombo)

void BaseGameLayer::buildLazyCombos()
{
	_lazyBuilt = true;
	_lazyOn = false;
	const auto& objects = levelObjects();
	// groups something other than a plain move trigger reads positions of / moves another way
	std::set<int> bad, moved, turned, follows;
	auto ref = [&](int g) { if (g > 0) bad.insert(g); };
	_groupLazyFollow.clear();
	std::set<int> unknown;
	for (GameObject* o : objects)
	{
		if (!o) continue;
		const int id = o->getID();
		if (!o->_isTrigger)
		{
			// (a teleport portal / orb lands on its key-51 group's object; a pickup item's or a toggle orb's 51 only toggles)
			const auto t = o->getGameObjectType();
			if (t == kGameObjectTypeTeleportPortal || t == kGameObjectTypeTeleportOrb) ref(o->coldc()._teleportTargetGroup);
			continue;
		}
		const auto* e = static_cast<EffectGameObject*>(o);
		switch (id)
		{
		// colour / alpha / pulse / toggle / spawn / count / item / random / camera-only / player / audio / enter-effect
		// triggers: no group position is read
		case 22: case 23: case 24: case 25: case 26: case 27: case 28: case 29: case 30: case 55: case 56: case 57: case 58:
		case 59: case 104: case 105: case 221: case 717: case 718: case 743: case 744: case 899: case 900: case 915:
		case 1006: case 1007: case 1049: case 1268: case 1520: case 1585: case 1595: case 1611: case 1616: case 1811:
		case 1812: case 1817: case 1912: case 1913: case 1915: case 1916: case 1917: case 1932: case 1934: case 1935:
		case 2015: case 2066: case 2899: case 32: case 33: case 1612: case 1613:
			break;
		case 901:
			ref(e->pI(71));
			ref(e->pI(395));
			if (e->_useMoveTarget || e->_directionMode || e->_dynamicMove || e->pB(544)) ref(e->_targetGroupId);
			else if (e->_targetGroupId > 0) moved.insert(e->_targetGroupId);
			break;
		case 1346:
			// a plain rotation reads no position of its target group (aim / direction modes - getRotateCommandTargets - do): the
			// target's members can be a rigid combination; the centre stays an ordinary object
			if (!e->_useMoveTarget && !e->_directionMode && !e->_dynamicMove)
			{
				if (e->_targetGroupId > 0) turned.insert(e->_targetGroupId);
				for (int k : {71, 395, 401, 538, 203, 204, 205, 206}) ref(e->pI(k));
				break;
			}
			[[fallthrough]];
		case 1347:
			// a plain follow (processFollowActions) only adds the followed delta to each target entry, like a move, so the target's
			// members can be a combination; the followed group (key 71) stays ordinary since its position is read.
			{
				if (e->_targetGroupId > 0) follows.insert(e->_targetGroupId);
				for (int k : {71, 395, 401, 538, 203, 204, 205, 206}) ref(e->pI(k));
				break;
			}
		case 1814: case 2067: case 3016: case 3033: case 3006: case 3007: case 3008: case 3009:
		case 3010: case 3011: case 2062: case 1914: case 3022: case 3608: case 3660: case 3661: case 2903:
		// (every group these name is read or acted on: shaders 2905-2917 read the centre object of 51 / 71 (triggerShaderCommand);
		// 1815, 3640, 3604, 3620 spawn 51 / 71; 3012 / 3013 triggerAreaEdit; 3613 UI lays out 51 by 71 at load; 3662 ties 51's visibility)
		case 2905: case 2907: case 2913: case 2914: case 2915: case 2916: case 2917: case 1815: case 3640: case 3604:
		case 3620: case 3012: case 3013: case 3613: case 3662: case 3032:
			ref(e->_targetGroupId);
			for (int k : {51, 71, 395, 401, 538, 203, 204, 205, 206}) ref(e->pI(k));
			break;
		default:
		{
			// an id not audited above matters only if it names a group at all
			bool names = false;
			for (int k : {51, 71, 395, 401, 538, 203, 204, 205, 206}) names |= e->pI(k) != 0;
			if (names) unknown.insert(id);
			break;
		}
		}
	}
	if (!unknown.empty())
	{
		std::string s;
		for (int id : unknown) s += fmt::format(" {}", id);
		_lazyNote = (fmt::format("lazy combos: off (trigger ids not audited:{})", s));
		return;
	}
	addRemapTargets(bad, objects);
	addRemapTargets(moved, objects);   // (a remapped move reaches those too)
	addRemapTargets(turned, objects);
	addRemapTargets(follows, objects);
	std::map<std::pair<std::vector<int>, int>, LazyCombo*> byKey;
	size_t why[6] = {};   // not decoration, particle/beast, no GD rect / turned / zero width, a bad group, never moved
	for (GameObject* o : objects)
	{
		if (!o || o->_isTrigger || o->_isUIObject || o->_groups.empty()) continue;
		if (o->getGameObjectType() != kGameObjectTypeDecoration) { why[0]++; continue; }
		if (o->_particle || o->_beast) { why[1]++; continue; }
		if (o->_rotOv.on || o->_trScale.x != 1.f || o->_trScale.y != 1.f || o->_trRot != 0.f) { why[2]++; continue; }
		bool ok = true, any = false, turns = false;
		for (int g : o->_groups)
		{
			if (bad.count(g)) { ok = false; break; }
			any |= moved.count(g) != 0 || follows.count(g) != 0;
			turns |= turned.count(g) != 0;
		}
		if (!ok) { why[3]++; continue; }
		if (!any && !turns) { why[4]++; continue; }
		std::vector<int> key = o->_groups;
		std::sort(key.begin(), key.end());
		// (rigid: each member once per turn - no key-57 repeat - and no particle following its turn at once)
		if (turns && (o->_hasParticle || std::adjacent_find(key.begin(), key.end()) != key.end())) { why[3]++; continue; }
		const bool optimized = !o->_staticMove;   // (every candidate is a decoration)
		const bool spins = turns && triggerSpins(o);
		LazyCombo*& c = byKey[{key, (optimized ? 1 : 0) | (turns ? 2 : 0) | (spins ? 4 : 0)}];
		if (!c)
		{
			_lazyCombos.push_back(std::make_unique<LazyCombo>());
			c = _lazyCombos.back().get();
			c->optimized = optimized;
			c->rigid = turns;
			c->spins = spins;
			// a promoted decoration sits once in each group's static array; an optimized one once per key-57 entry
			std::map<int, int> mult;
			for (int g : key) mult[g] = optimized ? mult[g] + 1 : 1;
			for (const auto& [g, n] : mult) _groupLazyCombos[g].push_back({c, n});
			// a follow moves every entry of its target's list (_objects names the member once per key-57 entry, promoted or not)
			std::map<int, int> entries;
			for (int g : key) entries[g]++;
			for (const auto& [g, n] : entries)
				if (follows.count(g)) _groupLazyFollow[g].push_back({c, n});
		}
		c->members.push_back(o);
		o->_lazyCombo = c;
		o->_lazyRigid = turns;
		for (int g : o->_groups) _groups[g]._hasLazyMember = true;
	}
	for (auto& c : _lazyCombos)
	{
		auto kx = [](GameObject* m) { return m->sectionXAt(0.f); };
		std::sort(c->members.begin(), c->members.end(), [&](GameObject* a, GameObject* b) { return kx(a) < kx(b); });
		c->k0.clear();
		for (GameObject* m : c->members) c->k0.push_back(kx(m));
		c->info.assign(c->members.size(), {});
		for (size_t i = 0; i < c->members.size(); i++)
		{
			GameObject* m = c->members[i];
			m->_lazyIdx = (uint32_t)i;
			LazyCombo::MInfo& mi = c->info[i];
			mi.sx = m->_startPosition.x;
			mi.sy = m->_startPosition.y;
			const float w = m->gdRectWidth();
			if (!(w > 0.f)) { mi.mode = 0; mi.a = m->_startPosition.x; }
			else if (m->_hasGdRect) { mi.mode = 1; mi.a = m->_gdRectOrigin.x; mi.b = w * 0.5f; }
			else { mi.mode = 2; mi.a = m->outerBoundsOriginX(); mi.b = w * 0.5f; }
			mi.fixedSize = m->_animFrames <= 1 && !m->_hasRotateAnim ? 1 : 0;
		}
	}
	// the clusters: 40-unit cells of each combination (a cluster settles only inside the view's ~430 x 320 units: the larger
	// the cell, the less of it - 96: 17% of the view)
	_lazyClusters.clear();
	_lazyClMembers.clear();
	for (auto& cp : _lazyCombos)
	{
		LazyCombo& c = *cp;
		c.clBegin = (uint32_t)_lazyClusters.size();
		std::map<std::tuple<int, int, int>, std::vector<uint32_t>> cells;
		for (size_t i = 0; i < c.members.size(); i++)
		{
			const LazyCombo::MInfo& mi = c.info[i];
			cells[{(int)std::floor(mi.sx / 40.f), (int)std::floor(mi.sy / 40.f), mi.fixedSize ? 0 : 1}].push_back((uint32_t)i);
		}
		for (auto& [key, idx] : cells)
		{
			LazyCluster cl;
			cl.c = &c;
			cl.first = (uint32_t)_lazyClMembers.size();
			cl.n = (uint32_t)idx.size();
			cl.anim = std::get<2>(key) != 0;
			cl.noRamp = !cl.anim;
			for (uint32_t i : idx)
				if (!c.members[i]->_ignoreEnter || !c.members[i]->_ignoreFade) cl.noRamp = false;
			float x0 = FLT_MAX, x1 = -FLT_MAX, y0 = FLT_MAX, y1 = -FLT_MAX;
			for (uint32_t i : idx)
			{
				x0 = std::min(x0, c.info[i].sx); x1 = std::max(x1, c.info[i].sx);
				y0 = std::min(y0, c.info[i].sy); y1 = std::max(y1, c.info[i].sy);
			}
			cl.cx = (x0 + x1) * 0.5f;
			cl.cy = (y0 + y1) * 0.5f;
			for (uint32_t i : idx)
			{
				const float dx = c.info[i].sx - cl.cx, dy = c.info[i].sy - cl.cy;
				cl.r = std::max(cl.r, std::sqrt(dx * dx + dy * dy));
				cl.mx = std::max(cl.mx, std::fabs(c.k0[i] - c.info[i].sx));
				c.info[i].cl = (int32_t)_lazyClusters.size();
				c.members[i]->_lazyCl = (int)_lazyClusters.size();
				_lazyClMembers.push_back(i);
			}
			_lazyClusters.push_back(std::move(cl));
		}
		c.clEnd = (uint32_t)_lazyClusters.size();
	}
	_lazyOn = !_lazyCombos.empty();
	size_t n = 0;
	for (auto& c : _lazyCombos) n += c->members.size();
	_lazyNote = (fmt::format("lazy combos: {} combinations, {} objects (not: type {} particle {} rect {} bad group {} unmoved {})",
							 _lazyCombos.size(), n, why[0], why[1], why[2], why[3], why[4]));
}

void BaseGameLayer::resetLazyCombos()
{
	if (!_lazyBuilt) buildLazyCombos();
	if (!_lazyOn) return;
	_lazyRejoin.clear();
	for (const auto& [cp, mk] : _lazyLive) cp->members[mk]->_lazyLive = false;
	_lazyLive.clear();
	for (auto& c : _lazyCombos)
	{
		c->off = c->prevOff = c->firstOff = ax::Vec2(0.f, 0.f);
		c->prevTick = -1;
		c->hasFirst = false;
		c->lazyCount = 0;
		c->logged = c->turned = false;
		c->deg = 0.0;
		c->log.clear();
		c->logStart = 0;
		c->logBase = ax::Vec2(0.f, 0.f);
		c->ma = c->md = 1.0;
		c->mb = c->mc = c->tx = c->ty = 0.0;
		for (auto& mi : c->info) mi.logAt = 0;
		for (GameObject* m : c->members)
		{
			// (resetLevel took every object out of the layer and zeroed the offsets)
			m->_lazy = !m->_lazyBanned && m->_startPosOffset.x == 0.f && m->_startPosOffset.y == 0.f && !m->getParent();
			c->info[m->_lazyIdx].lazy = m->_lazy ? 1 : 0;
			c->info[m->_lazyIdx].sized = 0;
			c->info[m->_lazyIdx].live = 0;
			if (m->_lazy) { c->lazyCount++; m->_section = -1; }
			m->_catchOwed = m->_turnOwed = false;
		}
	}
	for (auto& [gid, g] : _groups)
	{
		g._eagerObjects.clear();
		g._eagerVer++;
		g._eagerStale = 0;
		for (GameObject* o : g._objects)
			if (o && !o->_lazy) g._eagerObjects.push_back(o);
	}
	for (auto& c : _lazyCombos)
		for (GameObject* m : c->members) m->_eagerMask = m->_lazy ? 0 : 0xFFFF;
	for (auto& cl : _lazyClusters)
	{
		cl.settled = false;
		cl.interior = cl.away = false;
		cl.retryWalk = 0;
		cl.settledWalk = 0;
		cl.sm.clear();
		cl.skipWalk = 0;
	}
	for (auto& c : _lazyCombos)
	{
		for (auto& mi : c->info) mi.skip = 0;
		for (GameObject* m : c->members) m->_lazySkip = false;
	}
}

// (a sum of increasing versions: changes whenever any of them was bumped)
std::atomic<uint64_t> g_odCl[16];   // (perf log: cluster skip - skipped members, settles, why a settle failed, why a skip ended)
uint32_t BaseGameLayer::lazyClusterSig(const LazyCluster& cl) const
{
	uint32_t s = cl.global ? _globalChanVer * 13u : 0u;
	for (const SpriteColor* ch : cl.ch) s += ch->_odVer;
	if (cl.combo)
	{
		uint32_t k = 1;
		for (const GroupProperties* g : cl.combo->groups) s += g->_odVer * k++;
	}
	return s;
}

// the walk's GPU pose expressions (PlayLayer::updateVisibility) from the combination's rigid pose
void BaseGameLayer::poseLazyCluster(LazyCluster& cl)
{
	const LazyCombo& c = *cl.c;
	const double dr = -(c.deg - cl.degAt) * 0.017453292519943295;
	const double cd = std::cos(dr), sd = std::sin(dr);
	for (const LazyCluster::SkipM& m : cl.sm)
	{
		ax::Vec2 pT;
		if (c.turned)
		{
			const double X = m.sx, Y = m.sy;
			pT = ax::Vec2((float)(c.ma * X + c.mb * Y + c.tx), (float)(c.mc * X + c.md * Y + c.ty));
		}
		else
			pT = ax::Vec2(m.sx + c.off.x, m.sy + c.off.y);
		const float cs = (float)(m.c0 * cd - m.s0 * sd), sn = (float)(m.s0 * cd + m.c0 * sd);
		GameObject* o = m.o;
		o->_gpuTarget = pT;
		o->_odAff[0] = cs; o->_odAff[1] = sn; o->_odAff[2] = -sn; o->_odAff[3] = cs;
		o->_odDelta = ax::Vec2(pT.x - (cs * m.nx - sn * m.ny), pT.y - (sn * m.nx + cs * m.ny));
	}
}

// (after a walk) the members asleep in the layer, in the GPU pose, nothing pending: the next ticks skip them; the others of the
// cluster (a sprite the GPU pose cannot draw, a group-hidden one, ...) stay on the exact path
void BaseGameLayer::trySettleLazyCluster(LazyCluster& cl)
{
	LazyCombo& c = *cl.c;
	cl.retryWalk = _lazyWalk + 32;
	cl.sm.clear();
	cl.nSkip = 0;
	cl.ch.clear();
	cl.global = false;
	cl.combo = nullptr;
	const uint32_t want = HOT_ASLEEP | HOT_STREAMED;
	const uint32_t never = HOT_DIRTY | HOT_MOVED | HOT_TURNED | HOT_TRIGGER | HOT_UI | HOT_ANIM | HOT_ENTER | HOT_UIOFF | HOT_UIHID | HOT_REUPDATE;
	for (uint32_t k = 0; k < cl.n; k++)
	{
		const uint32_t mk = _lazyClMembers[cl.first + k];
		LazyCombo::MInfo& mi = c.info[mk];
		GameObject* m = c.members[mk];
		mi.skip = 0;
		m->_lazySkip = false;
		// (group-hidden, out of the layer, asleep: nothing to do at all - no pose - until a toggle wakes it)
		if (mi.lazy && !m->getParent() && !m->_toggledOn && m->_hotIdx < _hot.size())
		{
			const HotObj& H = _hot[m->_hotIdx];
			if (H.o == m && H.epoch == _sleepEpoch && (H.flags & HOT_ASLEEP) && !(H.flags & (never | HOT_STREAMED)) && (!c.logged || mi.logAt == c.logEnd()))
			{
				mi.skip = 1;
				m->_lazySkip = true;
				cl.nSkip++;
				if (H.mainCh && std::find(cl.ch.begin(), cl.ch.end(), H.mainCh) == cl.ch.end()) cl.ch.push_back(H.mainCh);
				if (H.secCh && std::find(cl.ch.begin(), cl.ch.end(), H.secCh) == cl.ch.end()) cl.ch.push_back(H.secCh);
				cl.global |= (H.flags & HOT_GLOBALCH) != 0;
				cl.combo = H.combo;
				continue;
			}
		}
		if (!mi.lazy || !mi.live || m->_hotIdx >= _hot.size() || !m->_gpuMoveOk || !m->getParent() || m->_rotOv.on)
		{
			g_odCl[!mi.lazy ? 2 : !mi.live ? 3 : !m->_gpuMoveOk ? 4 : 5].fetch_add(1, std::memory_order_relaxed);
			continue;
		}
		const HotObj& H = _hot[m->_hotIdx];
		if (H.o != m || H.epoch != _sleepEpoch || (H.flags & want) != want || (H.flags & never) || ((H.flags & HOT_FADE) && !(H.flags & HOT_FADE_SETTLED)) ||
			(c.logged && mi.logAt != c.logEnd()))
		{
			g_odCl[H.o != m ? 6 : H.epoch != _sleepEpoch ? 7 : (H.flags & want) != want ? 8 : (H.flags & (HOT_ANIM | HOT_ENTER)) ? 9 : (H.flags & (HOT_DIRTY | HOT_MOVED | HOT_TURNED)) ? 10 : (H.flags & HOT_FADE) ? 11 : 12].fetch_add(1, std::memory_order_relaxed);
			continue;
		}
		const float thN = m->Sprite::getRotationSkewX();
		if (thN != m->Sprite::getRotationSkewY() || (m->_rotPending && m->_mirX != m->_mirY)) { g_odCl[13].fetch_add(1, std::memory_order_relaxed); continue; }
		const float thT = m->_rotPending ? m->_mirX : thN;
		const double da = -(double)(thT - thN) * 0.017453292519943295;
		const ax::Vec2 pN = m->getPosition();
		cl.sm.push_back({m, m->_startPosition.x, m->_startPosition.y, pN.x, pN.y, (float)std::cos(da), (float)std::sin(da)});
		mi.skip = 1;
		m->_lazySkip = true;
		cl.nSkip++;
		if (H.mainCh && std::find(cl.ch.begin(), cl.ch.end(), H.mainCh) == cl.ch.end()) cl.ch.push_back(H.mainCh);
		if (H.secCh && std::find(cl.ch.begin(), cl.ch.end(), H.secCh) == cl.ch.end()) cl.ch.push_back(H.secCh);
		cl.global |= (H.flags & HOT_GLOBALCH) != 0;
		cl.combo = H.combo;
	}
	if (!cl.nSkip) return;
	for (const LazyCluster::SkipM& m : cl.sm) m.o->_gpuDetached = true;
	cl.degAt = c.deg;
	cl.poseVer = c.poseVer - 1;   // (the first pass writes the poses)
	cl.sig = lazyClusterSig(cl);
	cl.epoch = _sleepEpoch;
	cl.caughtAt = c.logEnd();
	cl.settledWalk = _lazyWalk;   // (read by the re-settle after a long skip - PlayLayer's cluster pass)
	cl.settled = true;
	g_odCl[1].fetch_add(1, std::memory_order_relaxed);
}

void BaseGameLayer::materializeLazy(GameObject* o, bool count, bool wake)
{
	auto* c = static_cast<LazyCombo*>(o->_lazyCombo);
	const ax::Vec2 base = c->logged ? c->logBase : c->off;
	LazyCombo::MInfo* mi = c->rigid ? &c->info[o->_lazyIdx] : nullptr;
	// (a member past the log's start has its own offset)
	if ((!mi || mi->logAt == 0) && (o->_startPosOffset.x != base.x || o->_startPosOffset.y != base.y))
	{
		o->_startPosOffset = base;
		if (o->_hotIdx < _hot.size() && _hot[o->_hotIdx].o == o) { _hot[o->_hotIdx].flags |= HOT_MOVED; if (wake) odwake::touch(7); }
	}
	if (c->prevTick >= 0 && !c->logged)
	{
		o->_prevPosOffset = c->prevOff;
		o->_prevPosTick = c->prevTick;
	}
	if (c->hasFirst && !o->_unkbool)
	{
		o->_firstPosition.x = o->_startPosition.x + c->firstOff.x;
		o->_firstPosition.y = o->_startPosition.y + c->firstOff.y;
		o->_unkbool = true;
	}
	// (a catch-up's replay counts as this one's: replayRigid's flags, its turn-list entry and the wake happen here, as the one
	// replay would have done them)
	if (mi && c->logged && (mi->logAt != c->logEnd() || o->_catchOwed))
	{
		o->_catchOwed = false;
		replayRigid(o, *c, *mi);
		if (o->_turnOwed)
		{
			o->_turnOwed = false;
			(s_turnSink ? *s_turnSink : _rotPendingList).push_back(o);
		}
		if (wake) odwake::touch(7);
	}
	if (o->_gpuDetached) o->_gpuTarget = o->getRealPosition();
	if (count) _lazyStats[2]++;
}

// the log entries a member has not taken: rotateGroupDelta's and gdMoveObject's expressions, in their order (the section
// filing is left out - a lazy member is in none)
void BaseGameLayer::replayRigid(GameObject* o, LazyCombo& c, LazyCombo::MInfo& mi, bool defer)
{
	const size_t n = c.log.size();
	bool spun = false;
	for (size_t i = mi.logAt - c.logStart; i < n; i++)
	{
		const LazyCombo::LogOp& e = c.log[i];
		float dx = e.dx, dy = e.dy;
		double nx = 0.0, ny = 0.0;
		if (e.flags & 1)
		{
			// (processRotationActions' write: e.dx / e.dy are the claimed move here)
			rotateGdTurnPos(o, e.c, e.s, e.cx, e.cy, e.dx, e.dy, nx, ny, dx, dy);
			o->_rotAcc += ax::Vec2(dx, dy);
		}
		if (e.flags & 5)
		{
			if (o->_prevPosTick != e.tick)
			{
				o->_prevPosOffset = o->_startPosOffset;
				o->_prevPosTick = e.tick;
			}
			keepFirstPosition(o);
			if (!(e.flags & 1) || dx != 0.f || dy != 0.f) o->addPosOffset(dx, dy);
			if (e.flags & 1) setTurnedPosD(o, nx, ny);
		}
		if (e.flags & 2)
		{
			const bool was = o->_rotPending;
			o->addRotationRaw(e.deg);
			o->_trRot += e.deg;
			o->_trRotY += e.deg;
			if (!was && !o->_turnOwed)
			{
				if (defer) o->_turnOwed = true;
				else (s_turnSink ? *s_turnSink : _rotPendingList).push_back(o);
			}
			spun = true;
		}
	}
	mi.logAt = c.logEnd();
	if (o->_hotIdx < _hot.size() && _hot[o->_hotIdx].o == o) _hot[o->_hotIdx].flags |= spun ? HOT_MOVED | HOT_TURNED : HOT_MOVED;
}

// A settled cluster's member is drawn from the combination's rigid pose while its log grows; the log is caught up in parts, same
// entries and order as the full replay. Its turn-list entry and wake wait for the next materializeLazy (_catchOwed / _turnOwed).
void BaseGameLayer::catchUpLazy(GameObject* o, LazyCombo& c, LazyCombo::MInfo& mi)
{
	if (!c.logged || mi.logAt == c.logEnd()) return;
	if (mi.logAt == 0 && (o->_startPosOffset.x != c.logBase.x || o->_startPosOffset.y != c.logBase.y))
	{
		o->_startPosOffset = c.logBase;
		if (o->_hotIdx < _hot.size() && _hot[o->_hotIdx].o == o) _hot[o->_hotIdx].flags |= HOT_MOVED;
	}
	if (c.hasFirst && !o->_unkbool)
	{
		o->_firstPosition.x = o->_startPosition.x + c.firstOff.x;
		o->_firstPosition.y = o->_startPosition.y + c.firstOff.y;
		o->_unkbool = true;
	}
	replayRigid(o, c, mi, true);
	o->_catchOwed = true;
}

void BaseGameLayer::materializeAllLazy()
{
	if (!_lazyOn) return;
	for (auto& c : _lazyCombos)
		for (GameObject* m : c->members)
			if (m->_lazy) materializeLazy(m);
}

void BaseGameLayer::fileInSection(GameObject* o)
{
	int section = sectionForPos(o->gdSectionXFast());
	section = section - 1 < 0 ? 0 : section - 1;
	while (section >= (int)_sectionObjects.size()) _sectionObjects.push_back({});
	auto& dst = _sectionObjects[section];
	// (the section's compact sleep index takes the same insert while it is in step, as in gdMoveObject)
	const bool hot = (size_t)section < _sectionHot.size() && (size_t)section < _sectionHotDirty.size() && !_sectionHotDirty[section] &&
					 _sectionHot[section].size() == dst.size();
	auto at = std::lower_bound(dst.begin(), dst.end(), o, [](GameObject* a, GameObject* b) { return a->_uniqueID < b->_uniqueID; });
	const size_t ai = at - dst.begin();
	dst.insert(at, o);
	if (hot) _sectionHot[section].insert(_sectionHot[section].begin() + ai, ensureHot(o));
	else sectionChanged(section);
	o->_section = section;
}

void BaseGameLayer::unfileFromSection(GameObject* o)
{
	const int s = o->_section;
	if (s < 0 || s >= (int)_sectionObjects.size()) return;
	auto& vec = _sectionObjects[s];
	const bool hot = (size_t)s < _sectionHot.size() && (size_t)s < _sectionHotDirty.size() && !_sectionHotDirty[s] &&
					 _sectionHot[s].size() == vec.size();
	auto it = std::lower_bound(vec.begin(), vec.end(), o, [](GameObject* a, GameObject* b) { return a->_uniqueID < b->_uniqueID; });
	while (it != vec.end() && *it != o && (*it)->_uniqueID == o->_uniqueID) ++it;
	if (it != vec.end() && *it == o)
	{
		if (hot) _sectionHot[s].erase(_sectionHot[s].begin() + (it - vec.begin()));
		else sectionChanged(s);
		vec.erase(it);
	}
	else
	{
		vec.erase(std::remove(vec.begin(), vec.end(), o), vec.end());
		sectionChanged(s);
	}
	o->_section = -1;
}

void BaseGameLayer::eagerizeLazy(GameObject* o)
{
	if (!o->_lazy) return;
	materializeLazy(o);
	o->_lazy = false;
	if (o->_lazyCl >= 0) _lazyClusters[o->_lazyCl].settled = false;
	static_cast<LazyCombo*>(o->_lazyCombo)->info[o->_lazyIdx].lazy = 0;
	static_cast<LazyCombo*>(o->_lazyCombo)->lazyCount--;
	fileInSection(o);
	for (size_t i = 0; i < o->_groups.size() && i < 16; i++)
		if (!(o->_eagerMask & (1u << i)))
		{
			_groups[o->_groups[i]]._eagerObjects.push_back(o);
			_groups[o->_groups[i]]._eagerVer++;
			o->_eagerMask |= (uint16_t)(1u << i);
		}
	_lazyStats[3]++;
}

void BaseGameLayer::tryRejoinLazy(GameObject* o)
{
	if (!o->_lazyCombo || o->_lazy || o->_lazyBanned || o->getParent() || o->isActive()) return;
	auto* c = static_cast<LazyCombo*>(o->_lazyCombo);
	// (rigid: it took the turns one by one while it was eager - its rounding is its own now)
	if (o->_startPosOffset.x != c->off.x || o->_startPosOffset.y != c->off.y || c->logged)
	{
		banLazy(o);   // (cannot happen while only group moves reach it - kept as a guard)
		return;
	}
	unfileFromSection(o);
	o->_lazy = true;
	{
		LazyCombo::MInfo& mi = c->info[o->_lazyIdx];
		mi.lazy = 1;
		mi.sized = 0;   // (its drawn size is re-read from its record the first time)
	}
	c->lazyCount++;
	for (size_t i = 0; i < o->_groups.size() && i < 16; i++)
		if (o->_eagerMask & (1u << i)) _groups[o->_groups[i]]._eagerStale++;
	_lazyStats[4]++;
}

void BaseGameLayer::banLazy(GameObject* o)
{
	if (o->_lazyBanned) return;
	eagerizeLazy(o);
	o->_lazyBanned = true;
	_lazyStats[5]++;
}

void BaseGameLayer::compactEager(GroupProperties& g)
{
	auto& v = g._eagerObjects;
	size_t w = 0;
	for (size_t r = 0; r < v.size(); r++)
	{
		GameObject* o = v[r];
		if (o && o->_lazy)
		{
			// (its entry for this group is gone: clear the bit of every slot naming the group)
			for (size_t i = 0; i < o->_groups.size() && i < 16; i++)
				if (&_groups[o->_groups[i]] == &g) o->_eagerMask &= (uint16_t)~(1u << i);
			continue;
		}
		v[w++] = o;
	}
	v.resize(w);
	g._eagerVer++;
	g._eagerStale = 0;
}

GameObject* BaseGameLayer::tryGetObject(int group)
{
	if (group <= 0) return nullptr;
	if (GameObject* main = tryGetMainObject(group)) return main;
	auto it = _groups.find(group);
	if (it == _groups.end() || it->second._objects.empty()) return nullptr;
	float r = rand01();
	if (r == 1.f) r = 0.f;
	const auto& objs = it->second._objects;
	return objs[std::min(objs.size() - 1, (size_t)(int)((float)objs.size() * r))];
}

// Follow target rule: the main object, else the member with the LOWEST uniqueID.
// Unlike a rotate/scale centre a follow never falls back to "no target".
GameObject* BaseGameLayer::groupAnchorObject(int group)
{
	if (group <= 0) return nullptr;
	if (GameObject* main = tryGetMainObject(group)) return main;
	auto it = _groups.find(group);
	if (it == _groups.end()) return nullptr;
	GameObject* best = nullptr;
	for (GameObject* o : it->second._objects)
		if (o && (!best || o->_uniqueID < best->_uniqueID)) best = o;
	return best;
}

// ======================================== Follow Player Y (1814) ========================================
void BaseGameLayer::addFollowPlayerY(GameObject* trig)
{
	// a zero speed ends the command as it starts (GroupCommandObject2::runPlayerFollowCommand :716296)
	if (static_cast<EffectGameObject*>(trig)->pF(90) <= 0.f) return;
	_followYs.push_back({trig, GameObject::s_physTick, static_cast<EffectGameObject*>(trig)->_activeRemap});
}

// PlayerObject::updateSpecial (:142088), the height history part
void BaseGameLayer::recordYHistory(float realDt)
{
	_yHistAcc = realDt + _yHistAcc;
	if (static_cast<double>(_yHistAcc) >= 0.01)
	{
		++_yHistCount;
		_yHistAcc = static_cast<float>(static_cast<double>(_yHistAcc) - 0.01);
	}
	if (_player1) _yHist[_yHistCount % 200] = _player1->getPositionY();
}

// PlayerObject::getOldPosition (:142151): no delay reads the position now; the ring starts zeroed ("no position")
float BaseGameLayer::playerOldY(float delay) const
{
	if (delay <= 0.f) return _player1 ? _player1->getPositionY() : 0.f;
	int idx = static_cast<int>(std::floor(static_cast<float>(static_cast<double>(delay) / 0.01)));
	if (idx >= 199) idx = 199;
	int v = _yHistCount % 200;
	if (idx >= 0) v -= idx;
	if (v < 0) v += 200;
	return _yHist[v];
}

// processPlayerFollowActions (:427914): gap = (oldY + offset - objY) * clamp(speed * dt60, 0, 1),
// clamped to +-maxSpeed * dt60 (0: none). Keys 90 speed / 91 delay / 92 offset / 105 max speed.
void BaseGameLayer::processFollowPlayerY()
{
	if (_followYs.empty()) return;
	const int tick = GameObject::s_physTick;
	std::erase_if(_followYs, [&](const FollowYCmd& c) {
		auto* t = static_cast<EffectGameObject*>(c.trig);
		const float dur = t->pF(10, 0.5f);
		if (dur == -1.f) return false;
		// (double: levels write 1e+09 for "forever", which overflows an int tick count)
		const double durTicks = dur > 0.f ? std::ceil(static_cast<double>(dur) * 240.0 / _timeWarp) : 0.0;
		return static_cast<double>(tick - c.startTick) > durTicks;
	});
	const double dt60 = 0.25 * static_cast<double>(_timeWarp);
	for (const FollowYCmd& c : _followYs)
	{
		if (tick <= c.startTick) continue;   // live from the tick after it fired
		auto* t = static_cast<EffectGameObject*>(c.trig);
		RemapScope rs_(c.trig, c.remap);
		auto git = _groups.find(t->rg(t->_targetGroupId));
		if (git == _groups.end()) continue;
		const double v11 = dt60 * static_cast<double>(t->pF(90));
		const float fac = v11 >= 1.0 ? 1.f : (v11 > 0.0 ? static_cast<float>(v11) : 0.f);
		const float cap = static_cast<float>(static_cast<double>(t->pF(105)) * dt60);
		const float oldY = playerOldY(t->pF(91));
		if (oldY == 0.f) continue;
		const float target = oldY + t->pF(92);
		for (GameObject* o : git->second._objects)
		{
			if (!o) continue;
			float d = (target - o->getRealPosition().y) * fac;
			if (d == 0.f) continue;
			if (cap > 0.f) d = std::clamp(d, -cap, cap);
			// processPlayerFollowActions (2.2091 0x336a50): +0x3c0 += d and the dirty flags (+0x351), no updateObjectSection -
			// the object stays filed in the y section it had
			if (o->_frozenSecY < 0) o->_frozenSecY = o->gdSectionY();
			_inFollowY = true;
			gdMoveObject(o, 0.f, d);
			_inFollowY = false;
		}
	}
}

// processAreaFadeGroupAction (:426960) -> GameObject::setAreaOpacity (:167548), per frame from processAreaVisualActions (:470151):
// factor f = 286 + (275 - 286) * v - 286 for every active object of the group (no easing); the smallest v of several instances wins.
void BaseGameLayer::processAreaFades(float frameDt)
{
	for (GameObject* o : _areaFaded) { o->_areaFade = 1.f; o->_areaFadeV = 2.f; wakeObject(o); }
	_areaFaded.clear();
	if (_areaFx.empty()) return;
	seedVariance();
	for (auto& fx : _areaFx)
	{
		auto* t = static_cast<EffectGameObject*>(fx.trig);
		RemapScope rs_(fx.trig, fx.remap);
		if (t->getID() != 3009) continue;
		AreaCtx a;
		if (!areaContext(fx, frameDt, a)) continue;
		auto git = _groups.find(t->rg(t->_targetGroupId));
		if (git == _groups.end()) continue;
		for (GameObject* o : git->second._objects)
		{
			if (!o || !o->isActive() || o == fx.trig) continue;
			bool flag = false;
			const float v = areaObjectValue(a, o->getRealPosition(), varianceIndex(o), flag);
			if (!(v < o->_areaFadeV)) continue;
			if (o->_areaFadeV > 1.5f) _areaFaded.push_back(o);
			o->_areaFadeV = v;
			o->_areaFade = std::clamp(fx.f[24] + (fx.f[23] - fx.f[24]) * v, 0.f, 1.f);
			wakeObject(o);
		}
	}
}
