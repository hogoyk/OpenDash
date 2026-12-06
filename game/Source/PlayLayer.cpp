#include <optional>
#include "AchievementManager.h"
#include "AlertLayer.h"
#include "jukebox/JBHooks.h"
#include "OdPool.h"
#include "OdSlot.h"
#include "OdNotifyDefer.h"
#include "ODPrefetch.h"
#include <mutex>
#include "GameToolbox/scenetime.h"
#include "ODEnv.h"
#include <cfloat>
#include <cstring>
#include <set>
#include "GameToolbox/audio.h"
#include <fmt/printf.h>
#include <cstdlib>
#include <chrono>
#include <ctime>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <atomic>
#include <functional>
#include <unordered_set>
#include <deque>
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif
#include "OdPose.h"
#include "PlayLayer.h"
extern std::atomic<uint64_t> g_odCl[16];
// (perf log "cluster members in view": [0] interior members, [1] skipping, [2] sig changed, [3] waiting the retry, [4] unsettled,
// [5] epoch, [6] overlapping the view but not interior, [7] skip off; walks; scanSleepInputs bumps: channels, global, pulsed groups)
static std::atomic<uint64_t> s_clIn[8];
static uint64_t s_clInteriorSum = 0;   // (perf log: clusters the pre-walk pass found interior, summed over frames)
static uint64_t s_clWorkSum = 0;   // (perf log: clusters the pre-walk pass looked at, summed over frames)
static std::mutex s_clIntMx;   // (the pre-walk cluster pass: per pool thread, the clusters it found interior)
static std::vector<std::vector<uint32_t>*> s_clIntBufs;
static std::atomic<uint64_t> s_clOut[4];   // (overlapping, not interior: ramp only / across left-right / across top-bottom / animated)
static uint64_t s_clWalks = 0, s_bumpCh = 0, s_bumpGlob = 0, s_bumpGrp = 0;
#include "GDClassTable.h"
#include "AppDelegate.h"
#include "GDParticleSystem.h"
#include "MenuLayer.h"
#include "ResourcesLoadingLayer.h"
#include "LoadingLayer.h"
#include "AltDirector.h"
#include "VisualCapture.h"
#include "K1Export.h"
#include "axmol/base/LatencyProbe.h"
#include "GameLevelManager.h"
#include "DeathMarkerLayer.h"
#include "DeathTracker.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/CustomEventListener.h"
#include "axmol/2d/FontAtlasCache.h"
#include "axmol/platform/RenderViewCore.h"
#include "axmol/audio/AudioDecoder.h"
#include "axmol/audio/AudioDecoderManager.h"
#include "CreatorLayer.h"
#include "EffectGameObject.h"
#include "EndLevelLayer.h"

#include "LevelInfoLayer.h"
#include "LevelPage.h"
#include "LevelSelectLayer.h"
#include "LocalLevelManager.h"
#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"

#include "ImGui/ImGuiPresenter.h"
#include "ImGui/imgui.h"

#include "external/json.hpp"
#include "external/base64.h"
#include "external/constants.h"

#include "UILayer.h"
#include "PauseLayer.h"
#include "axmol/platform/RenderView.h"
#include "GameManager.h"
#include "LevelEditorLayer.h"
#include "VideoOptionsLayer.h"
#include "GJGameLevel.h"
#include "MusicDownloadManager.h"
#include "GroundLayer.h"
#include "SimplePlayer.h"
#include "CircleWave.h"
#include "GameStatsManager.h"
#include "CurrencyRewardLayer.h"
#include "HardStreak.h"
#include "GJRobotSprite.h"
#include "GameToolbox/log.h"
#include "GameToolbox/network.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/rand.h"
#include "GameToolbox/math.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/keyboard.h"
#include "GJKeybindManager.h"


USING_NS_AX;
USING_NS_AX_EXT;
namespace { bool isSpeedObjectId(int id); }   // StartPosSpawn.inl

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(void, od_gameplay_cursor_js, (int lock, int hide), {
	var c = Module.canvas || document.getElementById('canvas');
	Module.odHideCursor = hide ? 1 : 0;
	Module.odWantLock = lock ? 1 : 0;
	if (!c) return;
	var tryLock = function() {
		if (!Module.odWantLock || document.pointerLockElement === c || !c.requestPointerLock) return;
		try { var p = c.requestPointerLock(); if (p && p.catch) p.catch(function() {}); } catch (e) {}
	};
	if (!Module.odLockHooked) {
		Module.odLockHooked = 1;
		c.addEventListener('mousedown', tryLock);
	}
	if (hide) c.style.cursor = 'none';
	else if (c.style.cursor === 'none') c.style.cursor = 'default';
	if (lock) tryLock();
	else if (document.pointerLockElement === c && document.exitPointerLock) document.exitPointerLock();
});
#endif

// The cursor as 2.2081 PlayLayer drives it (init :400726): locked with "Lock Cursor In-Game" (gv 0128), else hidden
// unless "Show Cursor In-Game" (gv 0024); pauseGame, showEndLayer, showRetryLayer, onQuit and ~PlayLayer show it again.
void PlayLayer::setGameplayCursor(bool playing)
{
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32 || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX || AX_TARGET_PLATFORM == AX_PLATFORM_MAC
	auto view = static_cast<RenderView*>(Director::getInstance()->getRenderView());
	if (!view || !view->getWindow())
		return;
	int mode = GLFW_CURSOR_NORMAL;
	if (playing)
	{
		auto gm = GameManager::getInstance();
		if (gm->getGameVariable("0128"))
			mode = GLFW_CURSOR_DISABLED;   // toggleLockCursor(true): hidden + held in the window
		else if (!gm->getGameVariable("0024"))
			mode = GLFW_CURSOR_HIDDEN;
	}
	glfwSetInputMode(view->getWindow(), GLFW_CURSOR, mode);
#elif defined(__EMSCRIPTEN__)
	// Web: "Lock Cursor In-Game" (gv 0128) = Pointer Lock on the canvas (granted only inside user input: a mousedown
	// hook retries it), else the cursor hides unless "Show Cursor In-Game" (gv 0024); released off gameplay.
	bool lock = false, hide = false;
	if (playing)
	{
		auto gm = GameManager::getInstance();
		lock = gm->getGameVariable("0128");
		hide = lock || !gm->getGameVariable("0024");
	}
	od_gameplay_cursor_js(lock ? 1 : 0, hide ? 1 : 0);
#else
	(void)playing;
#endif
}

// the debug switches (the debug window, the OPENDASH_VIEW / PARK / LATTEST probes): draw the hitboxes, never die
bool showDn = false, noclip = false;
extern bool _showDebugImgui;   // (GameToolbox/conv.cpp) the debug window is open: F toggles it

static PlayLayer* s_current = nullptr;   // getInstance: the layer being played

// solution replay queue (OPENDASH_REPLAY_QUEUE="1,2,3"): every level in one process, toggles from
// OPENDASH_REPLAY_DIR/<id>-solution.txt (<id>-raw.txt there with OPENDASH_REPLAY_RAW=1), trace OPENDASH_REPLAY_TRACE
static std::vector<int>& replayQueue()
{
	static std::vector<int> q;
	static bool init = false;
	if (!init)
	{
		init = true;
		if (const char* e = odGetenv("OPENDASH_REPLAY_QUEUE"))
		{
			std::string str = e;
			int v = 0;
			bool in = false;
			for (char c : str)
			{
				if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); in = true; }
				else if (in) { q.push_back(v); v = 0; in = false; }
			}
			if (in) q.push_back(v);
		}
	}
	return q;
}
static size_t s_replayQueueIdx = 0;

// GJBaseGameLayer::objectIntersectsCircle (:419666): centre in the player rect or a corner strictly within radius x
// max(|scaleX|, |scaleY|) (NOT closest-point); radiusFix (kA39) = playerIntersectsCircle (centre distance <= r + w/2)
static bool gdCircleHit(const ax::Rect& r, GameObject* o, bool radiusFix = false)
{
	const ax::Vec2 c = o->getRealPosition() + ax::Vec2(15, 15);
	float rad = o->_radius;
	const float sx = std::fabs(o->gdScaleX()), sy = std::fabs(o->gdScaleY());
	if (sx != 1.f || sy != 1.f) rad *= std::max(sx, sy);
	if (radiusFix)
	{
		const float dx = r.getMidX() - c.x, dy = r.getMidY() - c.y;
		return std::sqrt(dx * dx + dy * dy) <= rad + r.size.width * 0.5f;
	}
	if (r.containsPoint(c)) return true;
	auto d = [&](float x, float y) { return std::sqrt((x - c.x) * (x - c.x) + (y - c.y) * (y - c.y)); };
	return d(r.getMaxX(), r.getMaxY()) < rad || d(r.getMaxX(), r.getMinY()) < rad || d(r.getMinX(), r.getMinY()) < rad ||
		d(r.getMinX(), r.getMaxY()) < rad;
}

// OBB2D (calculateWithCenter + computeAxes): axis = edge * float(1.0 / |edge|^2), origin = corner0 . axis kept in a double;
// overlaps1Way compares `tMin > origin + 1.0` in double. Keep the rounding: it decides exact ties at large x.
struct GdOBB
{
	ax::Vec2 corner[4];
	ax::Vec2 axis[2];
	double origin[2] = {0.0, 0.0};
};

static GdOBB gdMakeOBB(float cx, float cy, float w, float h, float a)
{
	const float ca = std::cos(a), sa = std::sin(a);
	const float hx = w * 0.5f, hy = h * 0.5f;
	const ax::Vec2 X{ca * hx, sa * hx}, Y{-sa * hy, ca * hy};
	GdOBB b;
	b.corner[0] = {cx - X.x - Y.x, cy - X.y - Y.y};
	b.corner[1] = {cx + X.x - Y.x, cy + X.y - Y.y};
	b.corner[2] = {cx + X.x + Y.x, cy + X.y + Y.y};
	b.corner[3] = {cx - X.x + Y.x, cy - X.y + Y.y};
	for (int k = 0; k < 2; ++k)
	{
		const int c = k == 0 ? 1 : 3;
		float ex = b.corner[c].x - b.corner[0].x, ey = b.corner[c].y - b.corner[0].y;
		const float len2 = ey * ey + ex * ex;
		if (len2 > 0.f)
		{
			const float inv = static_cast<float>(1.0 / static_cast<double>(len2));
			ex *= inv;
			ey *= inv;
		}
		b.axis[k] = {ex, ey};
		b.origin[k] = static_cast<double>(b.corner[0].y * ey + b.corner[0].x * ex);
	}
	return b;
}

static bool gdOBBOverlaps1Way(const GdOBB& self, const GdOBB& other)
{
	for (int k = 0; k < 2; ++k)
	{
		float t = other.corner[0].y * self.axis[k].y + other.corner[0].x * self.axis[k].x;
		float tMin = t, tMax = t;
		for (int c = 1; c < 4; ++c)
		{
			t = other.corner[c].y * self.axis[k].y + other.corner[c].x * self.axis[k].x;
			if (t < tMin) tMin = t;
			else if (t > tMax) tMax = t;
		}
		if (static_cast<double>(tMin) > self.origin[k] + 1.0 || static_cast<double>(tMax) < self.origin[k]) return false;
	}
	return true;
}

// GJBaseGameLayer::getBumpMod: a pad's strength by the player's mode/size
static float gdBumpMod(PlayerObject* p, int type)
{
	const auto m = p->_currentGamemode;
	if (type == kGameObjectTypePinkJumpPad)
	{
		if (m == PlayerGamemodeShip) return 0.35f;
		if (m == PlayerGamemodeUFO) return 0.4f;
		if (m == PlayerGamemodeBall) return 0.7f;
		if (m == PlayerGamemodeSpider) return 0.7f;
		return 0.65f;
	}
	if (type == kGameObjectTypeRedJumpPad)
	{
		if (m == PlayerGamemodeShip) return p->_vehicleSize < 1.0f ? 0.95f : 0.63f;
		if (m == PlayerGamemodeUFO) return p->_vehicleSize < 1.0f ? 0.98f : 0.6f;
		return 1.25f;
	}
	return 1.0f;
}

// GD's OBB2D (OBB2D.h) on GdOBB's arithmetic: calculateWithCenter = gdMakeOBB (+ orderCorners), overlaps1Way =
// gdOBBOverlaps1Way
OBB2D* OBB2D::create(ax::Vec2 center, float width, float height, float rotationAngle)
{
	auto ret = new OBB2D();
	if (ret->init(center, width, height, rotationAngle))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool OBB2D::init(ax::Vec2 center, float width, float height, float rotationAngle)
{
	if (!Node::init()) return false;
	calculateWithCenter(center, width, height, rotationAngle);
	return true;
}

void OBB2D::calculateWithCenter(ax::Vec2 center, float width, float height, float rotationAngle)
{
	m_center = center;
	const GdOBB b = gdMakeOBB(center.x, center.y, width, height, rotationAngle);
	for (int i = 0; i < 4; i++) m_corners[i] = b.corner[i];
	for (int k = 0; k < 2; k++)
	{
		m_edges[k] = b.axis[k];
		m_projections[k] = b.origin[k];
	}
	orderCorners();
}

// (inlined into calculateWithCenter on Windows) edges 1-0 and 3-0, each over its squared length, and corner 0's projection
void OBB2D::computeAxes()
{
	for (int k = 0; k < 2; ++k)
	{
		const int c = k == 0 ? 1 : 3;
		float ex = m_corners[c].x - m_corners[0].x, ey = m_corners[c].y - m_corners[0].y;
		const float len2 = ey * ey + ex * ex;
		if (len2 > 0.f)
		{
			const float inv = static_cast<float>(1.0 / static_cast<double>(len2));
			ex *= inv;
			ey *= inv;
		}
		m_edges[k] = ax::Vec2(ex, ey);
		m_projections[k] = static_cast<double>(m_corners[0].y * ey + m_corners[0].x * ex);
	}
}

// m_positions: the two highest corners (left one first), then the two lowest (right one first); a tie in y keeps the one
// with the smaller x on top / the larger x at the bottom
void OBB2D::orderCorners()
{
	ax::Vec2 b = m_corners[0], a = m_corners[0];   // highest, second highest
	for (int i = 0; i < 4; ++i)
	{
		const ax::Vec2& c = m_corners[i];
		if (c.y <= b.y)
		{
			if (a.y < c.y || (c.y == a.y && c.x < a.x)) a = c;
		}
		else
		{
			a = b;
			b = c;
		}
	}
	if (b.x <= a.x) { m_positions[0] = b; m_positions[1] = a; }
	else { m_positions[0] = a; m_positions[1] = b; }
	ax::Vec2 d = m_corners[0], e = m_corners[0];   // lowest, second lowest
	for (int i = 0; i < 4; ++i)
	{
		const ax::Vec2& c = m_corners[i];
		if (d.y <= c.y)
		{
			if (c.y < e.y || (c.y == e.y && e.x < c.x)) e = c;
		}
		else
		{
			e = d;
			d = c;
		}
	}
	if (d.x <= e.x) { m_positions[2] = e; m_positions[3] = d; }
	else { m_positions[2] = d; m_positions[3] = e; }
}

// the corners' bounding box; 0 is "unset" for the minimum (GD's own quirk: a corner at exactly 0 never lowers it)
ax::Rect OBB2D::getBoundingRect()
{
	float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
	for (int i = 0; i < 4; ++i)
	{
		const ax::Vec2 p = m_corners[i];
		if (p.x > maxX) maxX = p.x;
		if (p.x < minX || minX == 0.f) minX = p.x;
		if (p.y > maxY) maxY = p.y;
		if (p.y < minY || minY == 0.f) minY = p.y;
	}
	return ax::Rect(minX, minY, maxX - minX, maxY - minY);
}

bool OBB2D::overlaps1Way(OBB2D* other)
{
	for (int k = 0; k < 2; ++k)
	{
		float t = other->m_corners[0].y * m_edges[k].y + other->m_corners[0].x * m_edges[k].x;
		float tMin = t, tMax = t;
		for (int c = 1; c < 4; ++c)
		{
			t = other->m_corners[c].y * m_edges[k].y + other->m_corners[c].x * m_edges[k].x;
			if (t < tMin) tMin = t;
			else if (t > tMax) tMax = t;
		}
		if (static_cast<double>(tMin) > m_projections[k] + 1.0 || static_cast<double>(tMax) < m_projections[k]) return false;
	}
	return true;
}

// the box GameObject::updateOrientedBox computes (false: not oriented, GD tests no box). Centres are moved back to GD
// coordinates from our boxes' +15 so the float rounding is the game's.
bool GameObject::gdOrientedBoxParams(ax::Vec2& center, float& w, float& h, float& angle)
{
	if (auto player = dynamic_cast<PlayerObject*>(this))
	{
		// playerOBB reads the cached rect through getObjectRect (it pays an owed rebuild)
		const ax::Rect gr = player->gdRect();
		const ax::Rect pr(gr.origin + ax::Vec2(15.f, 15.f), gr.size);
		center = ax::Vec2(pr.getMidX() - 15.f, pr.getMidY() - 15.f);
		w = pr.size.width;
		h = pr.size.height;
		angle = -player->getRotation() * 0.017453292f;
		return true;
	}
	w = _obbW, h = _obbH, angle = _obbAngle;
	if (_trRot != 0.f)
	{
		// turned by rotate triggers / keyframes: updateIsOriented at the physics angle (load angle + turns)
		if (!physOriented()) return false;
		w = _gdW * std::fabs(gdScaleX());
		h = _gdH * std::fabs(gdScaleY());
		angle = -physRotation() * 0.017453292f;
	}
	else if (!_obbRotated)
		return false;
	const ax::Rect orect = getOuterBounds();
	center = ax::Vec2(orect.getMidX() - 15.f, orect.getMidY() - 15.f);
	return true;
}

// GameObject::updateOrientedBox (2.2081 0x1a1570; also the player's): created on first use, else recomputed (GD only
// when dirty; same box)
void GameObject::updateOrientedBox()
{
	ax::Vec2 c;
	float w = 0.f, h = 0.f, a = 0.f;
	if (!gdOrientedBoxParams(c, w, h, a)) return;
	auto& box = cold()._orientedBox;
	if (!box) box = OBB2D::create(c, w, h, a);
	else box->calculateWithCenter(c, w, h, a);
}

// GameObject::getOrientedBox (0x1a1510) / PlayerObject::getOrientedBox: the box as updateOrientedBox leaves it (null for an
// object that is not oriented)
OBB2D* GameObject::getOrientedBox()
{
	if (!(_trRot != 0.f ? physOriented() : _obbRotated)) return nullptr;
	updateOrientedBox();
	return coldc()._orientedBox.get();
}

OBB2D* PlayerObject::getOrientedBox()
{
	updateOrientedBox();
	return coldc()._orientedBox.get();
}

// an object's collision rect in bounds space (getOuterBounds), or GameObject::getObjectRect(1, 1) when a hook of it
// changed it (GameObject::s_objectRectHooked: GD rebuilds the cached rect through that call)
static ax::Rect gdCollisionBounds(GameObject* o)
{
	ax::Rect r = o->getOuterBounds();
	if (GameObject::s_objectRectHooked) [[unlikely]]
	{
		const ax::Rect h = o->getObjectRect(1.f, 1.f);
		if (!h.equals(o->gdObjectRectScaled(1.f, 1.f))) r = ax::Rect(h.origin + ax::Vec2(15.f, 15.f), h.size);
	}
	return r;
}

// GD's narrow phase after the AABB/circle test (checkCollisions :465042): an object rotated off the 90-degree grid must
// also overlap the player's box. Unrotated objects: true.
static bool gdRotatedOverlap(PlayerObject* player, GameObject* o)
{
	if (o->_trRot != 0.f)
	{
		if (!o->physOriented()) return true;
	}
	else if (!o->_obbRotated)
		return true;
	OBB2D* ob = o->getOrientedBox();
	OBB2D* pb = player->getOrientedBox();
	const bool hit = ob->overlaps1Way(pb) && pb->overlaps1Way(ob);
	return hit;
}
int PlayLayer::replayQueueFirst() { return replayQueue().empty() ? 0 : replayQueue()[0]; }
static std::string replayPath(const char* env, int id, const char* suffix)
{
	if (const char* d = odGetenv(env)) return fmt::format("{}/{}{}", d, id, suffix);
	return "";
}

static bool syncLoadRequested();

// a level entered from the menus: built over the entry frames, unless a harness needs it at once (syncLoadRequested)
Scene* PlayLayer::scene(GJGameLevel* level)
{
	return scene(level, false, !syncLoadRequested());
}

// PlayLayer::scene (2.2091 0x503930): a new scene holding a new PlayLayer, init(level, useReplay, dontCreateObjects)
Scene* PlayLayer::scene(GJGameLevel* level, bool useReplay, bool dontCreateObjects)
{
	Scene* scene = Scene::create();
	PlayLayer* layer = new (std::nothrow) PlayLayer();
	if (layer && !layer->init(level, useReplay, dontCreateObjects))
	{
		delete layer;
		layer = nullptr;
	}
	if (layer)
	{
		layer->autorelease();
		scene->addChild(layer);
	}
	return scene;
}

// GJBaseGameLayer::toggleFlipped (:449092): visual only. The streak stops, a portal circle r50, both players'
// levelWillFlip, and the flip value tweens to 1 / 0 over 0.4 s (EaseInOut 1.2), from just off the end when idle.
void PlayLayer::toggleFlipped(bool on, bool instant)
{
	if (_flipped == on) return;
	_flipped = on;
	_player1->deactivateStreak();
	const float to = on ? 1.f : 0.f;
	if (instant)   // :449113-449130: no circle, no tween - the value jumps
	{
		_flipTweening = false;
		_flipValue = to;
		return;
	}
	_player1->spawnPortalCircle(on ? ax::Color32{255, 150, 0, 255} : ax::Color32{0, 255, 255, 255}, 50.f);
	if (!isFlipping())
		_flipValue = to == 1.f ? 0.0001f : 0.99999f;
	_player1->levelWillFlip();
	if (_isDualMode) _player2->levelWillFlip();
	_flipFrom = _flipValue;
	_flipTo = to;
	_flipTime = 0.f;
	_flipTweening = true;
}

// GJBaseGameLayer::update (:470016) + flipObjects: while the level flips, each player is DRAWN at its mirrored screen x and,
// past the midpoint, mirrored; restorePlayerScreenFlip puts the physics state back before the next tick.
void PlayLayer::applyPlayerScreenFlip()
{
	if (!isFlipping()) return;
	const float W = Director::getInstance()->getVisibleSize().width;
	const float g = _flipDir == -1.f ? 1.f - _flipValue : _flipValue;
	const bool past = _flipDir == 1.f ? _flipValue >= 0.5f : _flipValue <= 0.5f;
	PlayerObject* ps[2] = {_player1, _isDualMode ? _player2 : nullptr};
	for (int i = 0; i < 2; i++)
	{
		PlayerObject* p = ps[i];
		if (!p) continue;
		_flipSaved[i] = {true, p->getPosition(), p->getScaleX(), p->getRotation(), past};
		p->ax::Sprite::setPosition(p->getPosition() + Vec2((W - 2.f * (p->getPositionX() - m_obCamPos.x)) * g, 0.f));
		if (past)
		{
			p->ax::Sprite::setScaleX(-p->getScaleX());
			p->ax::Sprite::setRotation(-p->getRotation());
		}
	}
}

void PlayLayer::restorePlayerScreenFlip()
{
	PlayerObject* ps[2] = {_player1, _player2};
	for (int i = 0; i < 2; i++)
	{
		if (!_flipSaved[i].active) continue;
		_flipSaved[i].active = false;
		ps[i]->ax::Sprite::setPosition(_flipSaved[i].pos);
		if (_flipSaved[i].mirrored)
		{
			ps[i]->ax::Sprite::setScaleX(_flipSaved[i].scaleX);
			ps[i]->ax::Sprite::setRotation(_flipSaved[i].rotation);
		}
	}
}

void PlayLayer::updateFlip(float dt)
{
	if (_flipTweening)
	{
		_flipTime += dt;
		float t = std::min(_flipTime / 0.4f, 1.f);
		// CCEaseInOut(rate 1.2)
		float u = t * 2.f;
		const float e = u < 1.f ? 0.5f * std::pow(u, 1.2f) : 1.f - 0.5f * std::pow(2.f - u, 1.2f);
		_flipValue = _flipFrom + (_flipTo - _flipFrom) * e;
		if (t >= 1.f)
		{
			_flipValue = _flipTo;
			_flipTweening = false;
			// flipFinished (:433152)
			_player1->levelFlipFinished();
			if (_isDualMode) _player2->levelFlipFinished();
		}
	}
	// updateCamera (:450596-450608): at the ends the layer settles mirrored (-1) or normal (1)
	if (_flipValue == 1.f)
	{
		if (_flipDir != -1.f) _flipRestore = true;
		_flipDir = -1.f;
	}
	else if (_flipValue == 0.f)
	{
		if (_flipDir != 1.f) _flipRestore = true;
		_flipDir = 1.f;
	}
}

// PlayLayer::screenFlipObject: each object slides to its mirrored screen position, x' = x + (W - 2(x - camX)) * g (g = value, or 1 - value
// when already mirrored), and its sprite flips (X, or Y for 90/270 rotations; rotation negated off the 90 grid) past the midpoint.
void PlayLayer::screenFlipObject(GameObject* obj)
{
	const float W = Director::getInstance()->getVisibleSize().width;
	const float g = _flipDir == -1.f ? 1.f - _flipValue : _flipValue;
	const Vec2 p = obj->getPosition();
	obj->setPosition(Vec2(p.x + (W - 2.f * (p.x - m_obCamPos.x)) * g, p.y));
	const bool past = _flipDir == 1.f ? _flipValue >= 0.5f : _flipValue <= 0.5f;
	if (!past) return;
	const float rot = std::fabs(std::fmod(obj->getRotation(), 360.f));
	const bool sideways = rot == 90.f || rot == 270.f;
	if (sideways) obj->setScaleY(-obj->getScaleY());
	else obj->setScaleX(-obj->getScaleX());
	if (std::fmod(rot, 90.f) != 0.f && !obj->_hasRotateAnim)
		obj->setRotation(-obj->_startRotation);
}

// GJBaseGameLayer::getGroundHeight (:420553): ship/ufo/wave 300, ball 240, everything else 270; in dual a 240 band
// widens to 270 and takes the OTHER player's mode height if larger.
float PlayLayer::groundHeightFor(PlayerGamemode m, PlayerObject* player) const
{
	auto base = [](PlayerGamemode g) {
		if (g == PlayerGamemodeShip || g == PlayerGamemodeUFO || g == PlayerGamemodeWave || g == PlayerGamemodeSwing) return 300.f;
		if (g == PlayerGamemodeBall) return 240.f;
		return 270.f;
	};
	float h = base(m);
	if (!_isDualMode) return h;
	if (h == 240.f) h = 270.f;
	PlayerObject* other = player == _player1 ? _player2 : _player1;
	const auto om = other->_currentGamemode;
	const PlayerGamemode otherKind = (om == PlayerGamemodeShip || om == PlayerGamemodeUFO || om == PlayerGamemodeWave ||
									  om == PlayerGamemodeSwing)
		? PlayerGamemodeShip : (om == PlayerGamemodeBall ? PlayerGamemodeBall : PlayerGamemodeCube);
	return std::max(h, base(otherKind));
}

// GJBaseGameLayer::updateDualGround (:451158): the band is measured from the dual portal while dual mode has one, else
// from the camera portal (+844); outside dual a cube/robot has no band. bottom = floor((y - h/2)/30)*30, at least 90.
void PlayLayer::updateDualGround(PlayerGamemode m, bool modePortal, Vec2 portalPos, PlayerObject* player)
{
	const float h = modePortal ? groundHeightFor(m, player) : groundHeightFor(PlayerGamemodeCube, player);
	// :451168: a free camera (+689, the portal's Free Mode) animates the ground out whatever the mode is
	if (_freeCameraMode || (h == 270.f && m != PlayerGamemodeSpider && !_isDualMode))
	{
		endBandCamera(_cameraInstant);
		return;
	}
	if (_isDualMode && _hasDualPortal) portalPos = _dualPortalPos;
	else if (_hasCameraPortal) portalPos = _cameraPortalPos;
	// animateInDualGroundNew :451068: snapped down to 30 unless +690 (Disable Grid Snap)
	float bottom = portalPos.y - h * 0.5f;
	if (!_camNoGridSnap) bottom = std::floor(bottom / 30.f) * 30.f;
	if (bottom <= 90.f) bottom = 90.f;
	_bandBottom = bottom;
	_pendingBandHeight = h;
	m_fCameraYCenter = bottom + h * 0.5f;
	_spiderBandBottom = bottom;
	startBandCamera(bottom + h * 0.5f, h, _cameraInstant);
}

// GJBaseGameLayer::flipGravity (:420149): in dual (one-player levels) the OTHER player is flipped to the opposite gravity
// too, when both are in the same vehicle.
void PlayLayer::flipGravityShared(PlayerObject* player, bool flip, bool noEffects)
{
	if (player->isGravityFlipped() == flip) return;
	player->flipGravity(flip, noEffects);
	// 2.2081 0x212b00: only while the gravities are linked (+0x860), in dual, on a one-player level (settings +0x154)
	if (!_isDualMode || _unlinkDualGravity || _levelSettings.twoPlayer) return;
	if (_player1->_currentGamemode != _player2->_currentGamemode)
	{
		auto kind = [](PlayerGamemode g) { return (g == PlayerGamemodeCube || g == PlayerGamemodeWave) ? -1 : (int)g; };
		// the vehicle flags compared are ship/ball/ufo/spider/robot/swing: cube vs wave counts as "same"
		if (kind(_player1->_currentGamemode) != kind(_player2->_currentGamemode)) return;
	}
	PlayerObject* other = player == _player1 ? _player2 : _player1;
	other->flipGravity(!flip, noEffects);
}

// GJBaseGameLayer::checkRepellPlayer (:430362): two dual balls with the same gravity closer than r1 + r2 + 5 vertically:
// the one NOT resting is thrown (hardFlipGravity: flip + vy = flip * -2).
void PlayLayer::checkRepellPlayer()
{
	if (!_isDualMode) return;
	PlayerObject* a = _player1;
	PlayerObject* b = _player2;
	if (a->_currentGamemode != PlayerGamemodeBall || b->_currentGamemode != PlayerGamemodeBall) return;
	if (a->isGravityFlipped() != b->isGravityFlipped()) return;
	const float ra = a->_vehicleSize * 30.f * 0.5f, rb = b->_vehicleSize * 30.f * 0.5f;
	if (std::fabs(a->getPositionY() - b->getPositionY()) >= (ra + rb) + 5.f) return;
	PlayerObject* target = a->_isOnGround2 ? b : (b->_isOnGround2 ? a : nullptr);
	if (!target) return;
	target->flipGravity(!target->isGravityFlipped(), true);
	target->setYVelocityRounded(target->flipMod() * -2.0);
}

// GJBaseGameLayer::toggleDualMode (:462616-462705)
void PlayLayer::toggleDualMode(bool on, GameObject* portal, PlayerObject* player, bool noEffects)
{
	if (_isDualMode == on) return;
	// the touch controls go two-player in a two-player level (:462645)
	if (m_pHudLayer) m_pHudLayer->updateDualMode(on && _levelSettings.twoPlayer);
	if (on)
	{
		_isDualMode = true;
		if (portal)
		{
			_dualPortalPos = portal->getStartPosition();
			_hasDualPortal = true;
		}
		PlayerObject* src = player;
		PlayerObject* dst = player == _player1 ? _player2 : _player1;
		dst->setVisible(true);
		dst->setOpacity(255);
		dst->setActive(true);
		dst->copyAttributesFrom(src);
		// one-player level: player 2 copies player 1's button too (only a two-player level releases it, :462654), so a button
		// held through the portal keeps holding player 2
		dst->m_bIsHolding = src->m_bIsHolding;
		// toggleDualMode 0x2168d0: linked (+0x860 clear) -> opposite gravity and negated y velocity; with Unlink Dual
		// Gravity the copy keeps the source's gravity and velocity
		if (_unlinkDualGravity)
		{
			dst->flipGravity(src->isGravityFlipped(), true);
			dst->setYVelocityRounded(src->getYVel());
		}
		else
		{
			dst->flipGravity(!src->isGravityFlipped(), true);
			dst->setYVelocityRounded(-src->getYVel());
		}
		dst->setIsOnGround(false);
		dst->_isOnGround2 = false;
		src->setIsOnGround(false);
		src->_isOnGround2 = false;
		dst->stopRotation();
		dst->setRotation(0.f);
		dst->toggleVisibility(!src->isPlayerHidden());   // spawnFromPlayer :153374: toggleVisibility(src +1483 ^ 1) - a hidden player's twin is hidden too
		if (!noEffects)
		{
			_player1->spawnDualCircle();
			_player2->spawnDualCircle();
		}
		// playerWillSwitchMode(portal) (:462520-462527): the portal's camera settings, then the band from
		// the dual portal
		if (portal) updateCameraMode(portal);
		updateDualGround(src->_currentGamemode, false, portal ? portal->getStartPosition() : src->getPosition(), src);
	}
	else
	{
		const bool leftByP2 = player == _player2;
		if (!noEffects) playExitDualEffect(leftByP2 ? _player1 : _player2);
		if (leftByP2)
		{
			const bool bothWave = _player1->_currentGamemode == PlayerGamemodeWave && _player2->_currentGamemode == PlayerGamemodeWave;
			// createFadeOutDartStreak (:462666, :143417): player 1's old wave trail is left behind as a
			// copy fading over 0.5 s, and player 1 starts a fresh trail where player 2 was (:462699-462701)
			const bool p1Wave = _player1->_currentGamemode == PlayerGamemodeWave;
			if (p1Wave) _player1->createFadeOutDartStreak();
			_player1->copyAttributesFrom(_player2);
			if (bothWave) _player1->setRotation(_player2->getRotation());
			if (p1Wave)
			{
				_player1->resetStreak();
				_player1->placeStreakPoint();
			}
		}
		// removePlayer2 (:420913): hidden (opacity 0), buttons released, particles off, streak off
		_player2->releaseButton();
		_player2->toggleVisibility(false);   // removePlayer2 :420922: streaks forced off, particles off
		_player2->setVisible(false);
		_player2->setOpacity(0);
		_player2->setActive(false);
		if (!noEffects) _player1->spawnPortalCircle(ax::Color32{0, 255, 100, 255}, 50.f);
		// :462693: the solo portal hands over its camera settings before the band update
		if (portal) updateCameraMode(portal);
		// the band update still sees dual + the dual portal
		updateDualGround(_player1->_currentGamemode, true, player->getPosition(), _player1);
		_hasDualPortal = false;
		_isDualMode = false;
		// ...but a cube/robot leaving dual drops the ground: 2.2081 toggleDualMode clears the dual flag before updateDualGround
		// (0x2168f4), so a 270 mode takes animateOutGroundNew and the static camera is released
		const auto m1 = _player1->_currentGamemode;
		if (m1 == PlayerGamemodeCube || m1 == PlayerGamemodeRobot) endBandCamera(_cameraInstant);
	}
}

// GJBaseGameLayer::updateCameraMode(portal, false) (:451188-451234), reached from playerWillSwitchMode
// (:462524) and toggleDualMode's solo branch (:462693) for every portal (EffectGameObject class type 1).
void PlayLayer::updateCameraMode(GameObject* portal)
{
	_freeCameraMode = portal->coldc()._camFreeMode;   // +689 <- +1556
	_camNoGridSnap = portal->coldc()._camNoGridSnap;  // +690 <- +1568
	if (portal->coldc()._camEditSettings)              // +1557: easing clamped to [1, 40], padding to [0, 1]
	{
		_camEasing = std::clamp(portal->coldc()._camEasing, 1.f, 40.f);
		_camPadding = std::clamp(portal->coldc()._camPadding, 0.f, 1.f);
	}
}

// GJBaseGameLayer::playExitDualEffect (:420976-421190): a ghost of the vanishing player's icon (screen space, z 100) fades out over 0.4s
// moving 124.63 back, shrinking to 0.1 and turning 180, with an outline circle 10 -> 30 (0.4s) in its fire colour 1 following it.
void PlayLayer::playExitDualEffect(PlayerObject* p)
{
	// a SimplePlayer in the vanishing player's mode (GM's icon), its scale + colours (glow for a black primary)
	auto gm = GameManager::getInstance();
	IconType type = kIconTypeCube;
	switch (p->_currentGamemode)
	{
	case PlayerGamemodeShip: type = kIconTypeShip; break;
	case PlayerGamemodeBall: type = kIconTypeBall; break;
	case PlayerGamemodeUFO: type = kIconTypeUfo; break;
	case PlayerGamemodeWave: type = kIconTypeWave; break;
	case PlayerGamemodeRobot: type = kIconTypeRobot; break;
	case PlayerGamemodeSpider: type = kIconTypeSpider; break;
	default: break;
	}
	auto ghost = SimplePlayer::create(gm->getSelectedIcon(kIconTypeCube));
	if (!ghost) return;
	if (type != kIconTypeCube) ghost->updatePlayerFrame(gm->getSelectedIcon(type), type);
	ghost->setScaleX(p->getScaleX());
	ghost->setScaleY(p->getScaleY());
	ghost->setColor(p->getMainColor());
	ghost->setSecondColor(p->getSecondaryColor());   // setSecondColor + updateColors
	ghost->setRotation(p->getRotation());
	ghost->setPosition(p->getPosition() - m_obCamPos);
	cameraFollow->addChild(ghost, 5);
	const float sx = ghost->getScaleX() > 0.f ? 0.1f : -0.1f, sy = ghost->getScaleY() > 0.f ? 0.1f : -0.1f;
	ghost->runAction(FadeOut::create(0.4f));
	ghost->runAction(MoveTo::create(0.4f, ghost->getPosition() + Vec2(-124.63f, 0.f)));
	ghost->runAction(Sequence::create(ScaleTo::create(0.4f, sx, sy), RemoveSelf::create(), nullptr));
	ghost->runAction(RotateBy::create(0.4f, 180.f));
	if (auto cw = CircleWave::create(0.4f, p->fireColor1(), 10.f, 30.f, false, false))
	{
		cw->setPosition(ghost->getPosition());
		cw->followNode(ghost);
		cameraFollow->addChild(cw, 4);
	}
}

void PlayLayer::createEndPortal()
{
	auto ws = Director::getInstance()->getVisibleSize();
	const float x = std::max(m_lastObjXPos + 340.f, ws.width + 300.f);
	_endPortal = ax::Node::create();
	_objectLayer->addChild(_endPortal, BaseGameLayer::kObjParticleLocalZ);
	_endPortal->setPosition(x, 225.f);
	_endPortal->setVisible(false);
	const int n = (int)std::round(ws.height * 1.5f / 30.f);
	for (int i = 0; i < n; i++)
		if (auto sq = Sprite::createWithSpriteFrameName("square_02_001.png"))
		{
			sq->setRotation(-90.f);
			sq->setPosition(0.f, (float)(n / 2) * 30.f - (float)i * 30.f);
			_endPortal->addChild(sq, 1);
		}
	const ax::Color32 c1 = _player1->fireColor1();
	_endPortalBar = Sprite::createWithSpriteFrameName("gradientBar.png");
	if (_endPortalBar)
	{
		_endPortalBar->setBlendFunc(BlendFunc::ADDITIVE);
		_endPortalBar->setScaleY(ws.height * 1.5f / _endPortalBar->getContentSize().height);
		_endPortalBar->setColor(c1);
		_endPortalBar->setPosition(-14.f - 15.f, 0.f);
		_endPortal->addChild(_endPortalBar, 0);
	}
	_endPortalParticle = ParticleSystemQuad::create("endEffectPortal.plist");
	if (_endPortalParticle)
	{
		_endPortalParticle->setPositionType(ParticleSystem::PositionType::GROUPED);
		_endPortalParticle->setStartRadius(ws.height * 0.5f);
		_endPortalParticle->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		_endPortalParticle->setEndColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		_endPortalParticle->setPosition(-15.f, 0.f);
		_endPortal->addChild(_endPortalParticle, 2);
	}
}

void PlayLayer::updateEndPortal()
{
	if (!_endPortal || _endPortalPlaced) return;
	auto ws = Director::getInstance()->getVisibleSize();
	if (_endPortal->getPositionX() - 100.f > m_obCamPos.x + ws.width) return;   // streams in
	const float centre = m_obCamPos.y + ws.height * 0.5f;
	const float y = (_player1->_currentGamemode == PlayerGamemodeShip || centre > 225.f) ? centre : 225.f;
	_endPortal->setPositionY(y);
	_endPortal->setVisible(true);
	if (_endPortalParticle)
	{
		_endPortalParticle->resetSystem();
		_endPortalParticle->update(1.f);   // EndPortalObject::setVisible(true) -> updateEndPos(1) -> particle->update(1.0) (:326283)
	}
	_endPortalPlaced = true;
}

ax::Vec2 PlayLayer::getEndPosition() const
{
	// (+0x3cd8 is set by activatePlatformerEndTrigger and never cleared - 2.2091 resetLevel leaves it - so a replay of a
	// level that ended through its End trigger keeps the trigger's end position)
	if (isPlatformer() || _platformerEndTrigger) return _platformerEndPos;   // +0x3ccc, the end circles' centre
	return endPortalPosition();
}

ax::Vec2 PlayLayer::endPortalPosition() const
{
	return _endPortal ? _endPortal->getPosition() : ax::Vec2(m_lastObjXPos + 340.f, 225.f);
}

bool PlayLayer::canActivatePlatformerEnd() const
{
	return _player1 && !_player1->isDead() && !_levelCompleted;   // :93042 (+1968 of player 1, +11304)
}

void PlayLayer::activatePlatformerEndTrigger(EffectGameObject* trigger, const std::vector<int>& remapKeys)
{
	(void)remapKeys;
	if (!canActivatePlatformerEnd() || !trigger) return;
	// the end: the trigger, or the main object of its key-71 group (tryGetMainObject)
	ax::Vec2 pos = trigger->getRealPosition();
	if (trigger->_centerGroupID > 0)
		if (GameObject* m = tryGetMainObject(trigger->_centerGroupID)) pos = m->getRealPosition();
	_platformerEndTrigger = trigger;
	// the level is complete on the tick the End trigger fires
	if (_replay.active) replayFinish("COMPLETE", _player1);
	_levelCompleted = true;            // +11304
	m_pHudLayer->disableMenu();
	playPlatformerEndAnimationToPos(pos, trigger && trigger->pB(487));
}

void PlayLayer::playPlatformerEndAnimationToPos(ax::Vec2 pos, bool instant)
{
	const bool noEffects = _platformerEndTrigger && _platformerEndTrigger->pB(460);   // +1635
	_platformerEndPos = pos;
	// updateTimeWarp(1.0) (vtable +704)
	_timeWarp = 1.f;
	applyTimeWarp(1.f);
	// updateCameraOffsetX / Y to the current offset with no duration: the offset tweens (15 / 16) stop where they are
	gdUpdateCameraOffsetX(_cf[84], 0.f, 0, 0.f);
	gdUpdateCameraOffsetY(_cf[85], 0.f, 0, 0.f);
	m_bEndAnimation = true;
	_playerLocked = true;
	_lockedPrevPos = _player1->getPosition();
	const int n = _isDualMode ? 2 : 1;
	for (int i = 0; i < n; i++)
	{
		PlayerObject* p = i ? _player2 : _player1;
		p->lockPlayerStreaks();   // lockPlayer
		p->playingEndEffect();    // the spider -> fall_loop (0.4 s)
		if (!noEffects) p->enableGhostTrail(true);   // toggleGhostEffect(1)
		if (instant) continue;
		ax::BezierConfig bz;
		bz.controlPoint_1 = p->getPosition();
		bz.controlPoint_2 = p->getPosition() + (pos - p->getPosition()) * 0.5f;
		bz.endPosition = pos;
		auto flight = EaseIn::create(BezierTo::create(1.f, bz), 1.8f);
		if (i == 0)
			p->runAction(Sequence::create(flight, CallFunc::create([this]() { levelComplete(); }), nullptr));
		else
			p->runAction(flight);
		p->runAction(EaseIn::create(RotateBy::create(1.f, 360.f), 1.8f));
	}
	if (instant) levelComplete();
}

// PlayLayer::playEndAnimationToPos (:89666-89760): the locked player flies into the portal: 1.0s BezierTo (EaseIn 1.2) via (player) and
// (player.x + 40, portal.y + 150) to portal + (50, -20), RotateBy(1.0, 360) (EaseIn 1.5), ghost trail on; then levelComplete.
void PlayLayer::playEndAnimationToPos(ax::Vec2 pos)
{
	// EndPortalObject::triggerObject (:326150-326160): the level counts as complete (+11304, no
	// more pausing, the play timer stops) and the pause button is disabled from here on
	_levelCompleted = true;
	m_pHudLayer->disableMenu();
	_playerLocked = true;
	_lockedPrevPos = _player1->getPosition();
	// updateStaticCameraPos(pos, staticX false, staticY true, 1.2 s, EaseInOut 1.8) (:89676): with a static Y camera already
	// active (the fly band) pos.y is the current camera centre, i.e. the tween is a no-op
	{
		const float H = Director::getInstance()->getVisibleSize().height;
		const bool staticY = _bandActive;   // the ground's static camera, whatever the mode (see stepCamera)
		if (!staticY)
		{
			_endCamStatic = true;
			_endCamTweening = true;
			_endCamFrom = m_obCamPos.y + H * 0.5f;
			_endCamTo = pos.y;
			_endCamElapsed = 0.f;
		}
	}
	// dual: both players run the same block (:89719); only player 1 carries the levelComplete callback
	const int n = _isDualMode ? 2 : 1;
	for (int i = 0; i < n; i++)
	{
		PlayerObject* p = i ? _player2 : _player1;
		p->lockPlayerStreaks();   // lockPlayer :159588: wave corner + 0.4 s fade; the regular streak keeps going
		p->playingEndEffect();    // 2.2091 0x50a527: the spider -> fall_loop
		p->enableGhostTrail(true);
		ax::BezierConfig bz;
		bz.controlPoint_1 = p->getPosition();
		bz.controlPoint_2 = ax::Vec2(p->getPositionX() + 40.f, pos.y + 150.f);
		bz.endPosition = ax::Vec2(pos.x + 50.f, pos.y - 20.f);
		auto flight = EaseIn::create(BezierTo::create(1.f, bz), 1.2f);
		if (i == 0)
			p->runAction(Sequence::create(flight, CallFunc::create([this]() { levelComplete(); }), nullptr));
		else
			p->runAction(flight);
		p->runAction(EaseIn::create(RotateBy::create(1.f, 360.f), 1.5f));
	}
}

void PlayLayer::writeRecording(const char* how, PlayerObject* p)
{
	if (_replay.active || !_level || _recToggles.empty() && _recTick == 0) return;
	namespace fs = std::filesystem;
	std::error_code ec;
	const fs::path dir = fs::path(FileUtils::getInstance()->getWritablePath()) / "recordings" / std::to_string(_level->_levelID);
	fs::create_directories(dir, ec);
	const std::string base = fmt::format("attempt-{}", _attempts);
	{
		std::ofstream f(dir / (base + ".txt"), std::ios::trunc);
		for (size_t i = 0; i < _recToggles.size(); i++) f << (i ? "," : "") << _recToggles[i];
	}
	std::ofstream f(dir / (base + ".info"), std::ios::trunc);
	f << fmt::format("{} tick {} pos {:.3f} {:.3f} percent {:.2f} attempt {} toggles {}\n", how, _recTick, p ? p->getPositionX() : 0.f,
					 p ? p->getPositionY() : 0.f, getCurrentPercent(), _attempts, _recToggles.size());
}

void PlayLayer::levelComplete()
{
	writeRecording("COMPLETE", _player1);
	_levelCompleted = true;   // +11304 (canPauseGame is false from here on)
	// levelComplete (:92580): nothing is saved from a start position or after Ignore Damage / noclip. Not ported: the <
	// 10 s "cheated" rule for rated online levels, platformer best points, the leaderboard entry, achievements.
	const bool ignoreDamage = noclip || _usedIgnoreDamage;
	if (_level && !_replay.active && !ignoreDamage && !_isTestMode)
	{
		_level->savePercentage(100, _isPracticeMode);                     // :92779
		// GameManager::reportPercentageForLevel (0x278580): main / tower level achievements
		if (_level->_levelType == 1) AchievementManager::reportPercentageForLevel(_level->_levelID, 100, _isPracticeMode);
		// a platformer run's time becomes the level's record (2.2081 :401420)
		if (m_platformerMode && !_isPracticeMode) _level->saveNewScore(getPlayTimerMilli(), false);
		// (:401262) the user coins picked up on a normal-mode run are verified; an editor level whose coins are all verified is
		// verified (it can be uploaded)
		if (!_isPracticeMode)
		{
			for (const auto& [idx, o] : _pickedUpItems)
				if (o && o->getID() == 1329 && idx >= 1 && idx <= 3) _level->_coinVerified[idx - 1] = true;
			if (_level->_levelType == 2 && _level->areCoinsVerified()) _level->_isVerified = true;
		}
		if (!_isPracticeMode && !isEditorLevel())                          // :92815-92818
		{
			if (_level->_stars > 0)
			{
				if (!GameStatsManager::hasCompletedStarLevel(_level))
					_isNewStarLevel = true;                                       // :92823-92827
				_orbsAwarded = GameStatsManager::awardCurrencyForLevel(_level, false);   // :92829
				if (GameStatsManager::isDaily(_level) || _level->_gauntlet)
					_diamondsAwarded = GameStatsManager::awardDiamondsForLevel(_level, false);   // :92835
				if (_orbsAwarded > 0)
					_keyAwarded = GameStatsManager::awardSecretKey(false);       // :92838-92841
			}
			processItems();                                                    // :92844 (coins)
			GameStatsManager::completedLevel(_level, false);                   // :92846 (stats 3/4/15, 5, 6/28)
			AchievementManager::checkCoinAchievement(_level);                  // GameStatsManager 0x2e0880
		}
		// 2.2091 levelComplete (0x703730): the Death Tracker counts the completion and ends the session order with 100
		if (!_isPracticeMode && !isEditor() && !dtSpeedChanged())
		{
			DeathTracker::recordCompletion(_level);
			if (tracksPercent())
			{
				DeathTracker::appendOrder(_level->_deathData.sessionOrder, 100, true);
				_dtSessionBest = 100;
			}
		}
	}
	// the attempt's playtime and the marker cells are committed; live markers go
	dtCommitPlaytime();
	dtFlushCells();
	if (_dtLiveMarkers) dtRemoveMarkerLayers();
	commitJumps();                                                             // :92858
	if (_level && !_replay.active)
	{
		GameStatsManager::save();
		GameLevelManager::getInstance()->onLevelProgress(_level);
	}
	// GD never hides the player at a portal end (the BezierTo ends off-screen). A platformer level or End trigger runs both
	// players' playCompleteEffect (2.2091 0x5061f9: player 2 too, dual or not); No Effects skips the end circles.
	const bool endNoEffects = _platformerEndTrigger && _platformerEndTrigger->pB(460);   // +0x740
	const bool endInstant = _platformerEndTrigger && _platformerEndTrigger->pB(487);     // +0x742
	if (isPlatformer() || _platformerEndTrigger)
		for (PlayerObject* p : {_player1, _player2})
			if (p) p->playCompleteEffect(endNoEffects, endInstant);
	if (!endNoEffects)
	{
		for (int i = 0; i < 5; i++)
			runAction(Sequence::create(DelayTime::create(i * 0.05f), CallFunc::create([this]() { spawnEndCircle(); }), nullptr));
		if (auto cw = CircleWave::create(0.5f, _player1->fireColor1(), 10.f, 250.f, false, true, 4.f))
		{
			cw->setPosition(getEndPosition());
			_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
		}
	}
	showCompleteEffect();
	// :88966-88973: setLoopCount(0) on the song, and kA16 "Fade Out" -> fadeOutMusic(2.0)
	if (_levelSettings.fadeOut && _songAudioID != -1)
		startMusicFade(-1);
	if (_practiceMusicID != -1) AudioEngine::setLoop(_practiceMusicID, false);   // (the music channel holds the practice music)
}

// PlayLayer::spawnCircle (:88783): an OUTLINE circle 10 -> screen right over 0.5s with the fade-in-out
// envelope, width 4, fire colour 1, at the end position.
void PlayLayer::spawnEndCircle()
{
	auto ws = Director::getInstance()->getVisibleSize();
	if (auto cw = CircleWave::create(0.5f, _player1->fireColor1(), 10.f, ws.width, true, false, 4.f))
	{
		cw->setPosition(getEndPosition());
		_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
	}
}

// PlayLayer::showCompleteEffect (2.2091 0x507800): endStart_02.ogg, 8 CCLightFlash beams fanning -90 +- 45 from end + (30, 0), shake (1.95 s, 3),
// showCompleteText 1.95 s later; platformer / End trigger: 16 beams, half timings. 461 no sound, 460 no beams / shake, text (count + 2) * 0.195 * timing later (460+461+487: at once).
void PlayLayer::showCompleteEffect()
{
	const EffectGameObject* t = _platformerEndTrigger;
	const bool noEffects = t && t->pB(460), noSfx = t && t->pB(461);
	const bool textNow = noEffects && noSfx && t && t->pB(487);
	if (!noSfx) GameToolbox::playEffect("endStart_02.ogg", 1.f);
	float count = 8.f, offX = 30.f, angle = -90.f, spread = 45.f, ts = 1.f;
	if (isPlatformer() || t)
	{
		offX = 0.f;
		angle = 0.f;
		spread = 180.f;
		count = 16.f;
		ts = 0.5f;
	}
	if (!noEffects)
	{
		auto ws = Director::getInstance()->getVisibleSize();
		const float diag = std::sqrt((ws.height * 0.5f) * (ws.height * 0.5f) + ws.width * ws.width);
		if (auto flash = LightFlash::create())
		{
			_objectLayer->addChild(flash, BaseGameLayer::kTrailLocalZ);
			flash->playEffect(getEndPosition() + ax::Vec2(offX, 0.f), _player1->fireColor1(), 1.f, 0.f, 30.f, 20.f,
							  diag + offX + 10.f, 0.18f * ts, 0.04f * ts, 0.195f * ts, 0.04f * ts, 0.04f * ts, angle, spread,
							  155.f, 100.f, (int)count, 0.4f);
		}
		count += 2.f;
		const float shake = count * 0.195f * ts;
		if (shake > 0.f) shakeCamera(shake, 3.f, 0.f);
	}
	else count += 2.f;
	if (textNow) showCompleteText();
	else runAction(Sequence::create(DelayTime::create(count * 0.195f * ts), CallFunc::create([this]() { showCompleteText(); }), nullptr));
}

// PlayLayer::showCompleteText (2.2091 0x5071d0), screen parts on the HUD: text (practice: GJ_practiceComplete_001, elastic to 1.0 not 1.1),
// two levelComplete01 bursts, two circle waves, five end circles, ten fireworks at i*0.15 +- 0.08 s (last three not in practice / No Effects), end screen 1.5 s later.
void PlayLayer::showCompleteText()
{
	m_bEndAnimation = true;
	auto size = Director::getInstance()->getVisibleSize();
	const ax::Color32 c1 = _player1->fireColor1();
	const ax::Vec2 textPos{size.width / 2, size.height / 2 + 35};
	const bool practice = _isPracticeMode;
	const bool noEffects = _platformerEndTrigger && _platformerEndTrigger->pB(460);

	auto sprite = Sprite::createWithSpriteFrameName(practice ? "GJ_practiceComplete_001.png" : "GJ_levelComplete_001.png");
	sprite->setPosition(textPos);
	sprite->setScale(0.01f);
	m_pHudLayer->addChild(sprite, 15);
	sprite->runAction(Sequence::create(EaseElasticOut::create(ScaleTo::create(0.66f, practice ? 1.f : 1.1f), 0.6f),
									   DelayTime::create(0.88f), EaseIn::create(ScaleTo::create(0.22f, 0.01f), 2.0f), Hide::create(),
									   RemoveSelf::create(), nullptr));

	auto par1 = ParticleSystemQuad::create("levelComplete01.plist");
	par1->setAutoRemoveOnFinish(true);
	m_pHudLayer->addChild(par1, 13);
	par1->setPosition(textPos);
	par1->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
	par1->setEndColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
	auto par2 = ParticleSystemQuad::create("levelComplete01.plist");
	par2->setAutoRemoveOnFinish(true);
	m_pHudLayer->addChild(par2, 13);
	par2->setPosition(textPos);

	if (!practice && !noEffects)
	{
		if (auto cw = CircleWave::create(0.8f, c1, 10.f, size.width, false, true, 4.f))
		{
			cw->setPosition(getEndPosition());
			_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
		}
		if (auto cw = CircleWave::create(0.8f, c1, 10.f, 250.f, false, true, 4.f))
		{
			cw->setPosition(textPos);
			m_pHudLayer->addChild(cw, 9);
		}
		for (int i = 0; i < 5; i++)
			runAction(Sequence::create(DelayTime::create(i * 0.05f), CallFunc::create([this]() { spawnEndCircle(); }), nullptr));
		for (int i = 0; i < 10; i++)
		{
			const float r = (float)GameToolbox::crand() / 32767.f;
			const float d = std::max(0.f, (r + r - 1.f) * 0.08f + i * 0.15f);
			runAction(Sequence::create(DelayTime::create(d), CallFunc::create([this]() { spawnFirework(); }), nullptr));
		}
	}
	runAction(Sequence::create(DelayTime::create(1.5f), CallFunc::create([this]() { showEndLayer(); }), nullptr));
}

// PlayLayer::spawnFirework (:87191-87240): at a random screen point (50..W, 50..H), a FILLED circle 10 -> 35 + 15r over 0.5s with the
// fade-in-out envelope in fire colour 2 (z 10), and firework.plist (auto-remove, z 13) in fire colour 1.
void PlayLayer::spawnFirework()
{
	auto ws = Director::getInstance()->getVisibleSize();
	const float rx = (float)GameToolbox::crand() / 32767.f, ry = (float)GameToolbox::crand() / 32767.f;
	const ax::Vec2 p{(ws.width - 50.f) * rx + 50.f, (ws.height - 50.f) * ry + 50.f};
	const float rr = (float)GameToolbox::crand() / 32767.f;
	if (auto cw = CircleWave::create(0.5f, _player1->fireColor2(), 10.f, rr * 15.f + 35.f, true, true, 4.f))
	{
		cw->setPosition(p);
		m_pHudLayer->addChild(cw, 10);
	}
	const ax::Color32 c1 = _player1->fireColor1();
	if (auto ps = ParticleSystemQuad::create("firework.plist"))
	{
		ps->setAutoRemoveOnFinish(true);
		m_pHudLayer->addChild(ps, 13);
		ps->setPosition(p);
		ps->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		ps->setEndColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
	}
}

// PlayLayer::showEndLayer (2.2091 0x50b000): the cursor is back, the HUD menu hides and the EndLevelLayer comes in (it reads
// this layer's numbers: m_jumps +11916 from incrementJumps, the attempts, the time)
void PlayLayer::showEndLayer()
{
	setGameplayCursor(false);
	m_pHudLayer->toggleMenuVisibility(false);
	// addChild(EndLevelLayer, 1001) then showLayer(false)
	if (auto* end = EndLevelLayer::create(this))
	{
		m_pHudLayer->addChild(end, 1001);
		end->showLayer(false);
	}
}

int PlayLayer::sectionForPos(float x)
{
	// GD's section index is int(x * 0.01f) with the FLOAT 0.01, so an exact multiple of 100 lands one section LOWER
	// (11700 -> 116). Keep it: it sets the walk order.
	if (!(x > 0.f)) return 0;
	const double s = static_cast<double>(x) * static_cast<double>(0.01f);
	return s >= 1.0e9 ? 1000000000 : static_cast<int>(s);
}

// An id made by the plain path of loadObjectString (no trigger, no editor-only frame), with its frames: the name work of that
// path, once per id (per level: the sheets are the level's)
namespace {
struct PlainId { bool fast = false; ax::SpriteFrame* frame = nullptr; ax::SpriteFrame* glow = nullptr; };
std::unordered_map<int, PlainId> s_plainIds;
const PlainId& plainId(int id)
{
	auto it = s_plainIds.find(id);
	if (it != s_plainIds.end()) return it->second;
	PlainId& p = s_plainIds[id];
	if (GameObject::isTriggerObject(id)) return p;
	const std::string frame = GameObject::frameForId(id);
	if (frame.empty() || frame.rfind("edit_", 0) == 0 || frame.find("player") != std::string::npos) return p;
	auto* cache = SpriteFrameCache::getInstance();
	p.frame = cache->getSpriteFrameByName(fmt::format("{}.png", frame));
	if (!p.frame) return p;
	const std::string glow = GameObject::getGlowFrame(id);
	if (!glow.empty()) p.glow = cache->getSpriteFrameByName(fmt::format("{}.png", glow));
	p.fast = true;
	return p;
}
}   // namespace

// loadLevel = GD's prepareCreateObjectsFromSetup + processCreateObjectsFromSetup (all chunks) +
// createObjectsFromSetupFinished in one call (the replay harness, tests); a normal level entry spreads them over frames.
void PlayLayer::loadLevel(std::string_view levelStr)
{
	loadLevelBegin(levelStr);
	loadLevelObjects(_loadObjData.size());
	loadLevelEnd();
}

// the level header (colours, settings) and the object strings (views into levelStr, which must outlive the load)
void PlayLayer::loadLevelBegin(std::string_view levelStr)
{
	// the string's first ';' part is the level settings, every later one an object; an empty string (a created level
	// never saved from the editor) has no parts: an empty header, so the level loads with the default settings like GD's
	_loadObjData = GameToolbox::splitByDelimStringView(levelStr, ';');
	const std::string_view header = _loadObjData.empty() ? std::string_view() : _loadObjData.front();
	if (!_loadObjData.empty()) _loadObjData.erase(_loadObjData.begin());
	_pObjects.reserve(_pObjects.size() + _loadObjData.size());
	s_plainIds.clear();

	// LevelSettingsObject::objectFromString: GameToolbox::stringSetupToDict(header, ","), a repeated key keeping its last
	// value; objectFromDict (2.2091 0x410b20) then reads every key it knows, a missing one as "" (0 / false)
	std::unordered_map<std::string_view, std::string_view> settings;
	const auto pairs = GameToolbox::splitByDelimStringView(header, ',');
	for (size_t i = 0; i + 1 < pairs.size(); i += 2)
		settings[pairs[i]] = pairs[i + 1];
	auto has = [&](std::string_view key) { return settings.find(key) != settings.end(); };
	auto value = [&](std::string_view key) {
		const auto it = settings.find(key);
		return it == settings.end() ? std::string_view() : it->second;
	};
	auto intValue = [&](std::string_view key) { return GameToolbox::stoi(value(key)); };
	auto boolValue = [&](std::string_view key) {   // CCString::boolValue: false for "", "0" and "false"
		const std::string_view v = value(key);
		return !v.empty() && v != "0" && v != "false";
	};

	_levelSettings.songOffset = GameToolbox::stof(value("kA13"));   // +344
	_levelSettings.fadeIn = boolValue("kA15");                      // +348
	_levelSettings.fadeOut = boolValue("kA16");                     // +349
	_levelSettings.gamemode = static_cast<PlayerGamemode>(intValue("kA2"));   // +328
	_levelSettings.mini = boolValue("kA3");                         // +336
	_levelSettings.dual = boolValue("kA8");                         // +337
	_levelSettings.twoPlayer = boolValue("kA10");                   // +340
	_levelSettings.platformer = boolValue("kA22");                  // +341
	_levelSettings.flipGravity = boolValue("kA11");                 // +369
	_levelSettings.camClampForce = boolValue("kA23");               // +436
	_levelSettings.camClampOff = boolValue("kA24");                 // +437
	_levelSettings.speed = intValue("kA4");                         // +332
	// kA6 / kA7 background and ground (+352 / +356), kA25 middleground (+364), kA17 line (+432, clamped by the ground layer)
	_bgID = intValue("kA6");
	if (_bgID == 0) _bgID = 1;
	_mgID = intValue("kA25");
	_groundID = intValue("kA7");
	if (_groundID == 0) _groundID = 1;
	_lineType = intValue("kA17");
	_levelSettings.fontId = intValue("kA18");                       // +360
	_levelSettings.allowMultiRotation = boolValue("kA27");          // +456
	_levelSettings.enable22Changes = boolValue("kA40");             // +464
	_levelSettings.enableImpulseFix = boolValue("kA48");            // +470
	_levelSettings.freeRotation = boolValue("kA41");                // +467
	_levelSettings.reverseSync = boolValue("kA42");                 // +468
	_levelSettings.mirror = boolValue("kA63");                      // +338
	_levelSettings.rotateGameplay = boolValue("kA29");              // +339
	_levelSettings.playerSqueeze = boolValue("kA31");               // +457
	_levelSettings.fixGravityBug = boolValue("kA32");               // +458
	_levelSettings.fixRobotJump = boolValue("kA34");                // +460
	_levelSettings.dynamicHeight = boolValue("kA37");               // +461
	_levelSettings.fixRadiusCollision = boolValue("kA39");          // +463
	_levelSettings.spawnGroup = intValue("kA36");                   // +452
	_levelSettings.decreaseBoostSlide = boolValue("kA45");          // +469

	// the colours, unless kA9 (+368) is set: kS38 when the header has it, else the 1.9 channel strings kS29-kS37 when it
	// has kS29, else the plain RGB keys (setupColorsFromLegacyMode) when it has kS1
	if (!boolValue("kA9"))
	{
		if (has("kS38"))
		{
			// GJEffectManager::setupFromString (0x36e470): one ColorAction string per channel, '|' separated, each read by
			// ColorAction::setupFromString -> setupFromMap (0x363da0) and stored on its key-6 channel when that is <= 1101
			for (std::string_view action : GameToolbox::splitByDelimStringView(value("kS38"), '|'))
			{
				auto parts = GameToolbox::splitByDelimStringView(action, '_');
				std::unordered_map<std::string_view, std::string_view> map;   // GameToolbox::stringSetupToMap(action, "_")
				for (size_t j = 0; j + 1 < parts.size(); j += 2)
					map[parts[j]] = parts[j + 1];
				auto key = [&](std::string_view k) {
					const auto it = map.find(k);
					return it == map.end() ? std::string_view() : it->second;
				};
				// (a string without a channel id is dropped)
				if (key("6").empty()) continue;
				const int channel = GameToolbox::stoi(key("6"));
				if (channel > 1101) continue;
				SpriteColor col;
				col._color.r = static_cast<uint8_t>(GameToolbox::stoi(key("1")));
				col._color.g = static_cast<uint8_t>(GameToolbox::stoi(key("2")));
				col._color.b = static_cast<uint8_t>(GameToolbox::stoi(key("3")));
				// 4: the player colour the channel takes (1 / 2), resolved once the players exist (below)
				col._playerColor = GameToolbox::stoi(key("4"));
				col._blending = GameToolbox::stof(key("5")) != 0.f;
				col._copyOpacity = GameToolbox::stoi(key("17")) != 0;
				// m_fromOpacity: 1, or key 7 when key 8 is >= 1
				col._opacity = GameToolbox::stoi(key("8")) >= 1 ? GameToolbox::stof(key("7")) * 255.f : 255.f;
				if (!key("9").empty()) col._copyingColorID = GameToolbox::stoi(key("9"));   // (none: -1)
				// 10: "h a s a v a sChecked a vChecked", the HSV of the copied colour (no copy: not applied)
				auto hsv = GameToolbox::splitByDelimStringView(key("10"), 'a');
				if (hsv.size() >= 5 && col._copyingColorID > 0)
				{
					col._hsvModifier.h = GameToolbox::stof(hsv[0]);
					col._hsvModifier.s = GameToolbox::stof(hsv[1]);
					col._hsvModifier.v = GameToolbox::stof(hsv[2]);
					col._hsvModifier.sChecked = GameToolbox::stoi(hsv[3]) != 0;
					col._hsvModifier.vChecked = GameToolbox::stoi(hsv[4]) != 0;
					col._applyHsv = true;
				}
				_colorChannels[channel] = col;   // setColorAction: a later string for the channel replaces it
			}
		}
		else if (has("kS29"))
		{
			// kS29 BG, kS30 ground, kS31 line (always additive), kS32 object, kS33-kS36 colours 1-4, kS37 3DL; each is read
			// whether the header has it or not
			static constexpr std::pair<const char*, int> kChannelStrings[] = {
				{"kS29", 1000}, {"kS30", 1001}, {"kS31", 1002}, {"kS32", 1004}, {"kS33", 1},
				{"kS34", 2},    {"kS35", 3},    {"kS36", 4},    {"kS37", 1003}};
			for (const auto& [k, channel] : kChannelStrings)
			{
				auto parts = GameToolbox::splitByDelimStringView(value(k), '_');
				fillColorChannel(parts, channel);
			}
			_colorChannels[1002]._blending = true;
		}
		else if (has("kS1"))
		{
			// LevelSettingsObject::setupColorsFromLegacyMode (0x412c60): kS1-kS3 BG, kS4-kS6 ground; with kS7 also kS7-kS9 line,
			// kS10-kS12 object, kS13-kS15 / kS21-kS23 / kS24-kS26 colours 1-3, else those are white; colour 4 is white
			auto rgb = [&](const char* r, const char* g, const char* b) {
				return ax::Color32(static_cast<uint8_t>(intValue(r)), static_cast<uint8_t>(intValue(g)),
								   static_cast<uint8_t>(intValue(b)));
			};
			const bool full = has("kS7");
			auto legacy = [&](int channel, ax::Color32 color, int playerColor, bool blending) {
				SpriteColor col(color, 255.f, blending);
				col._playerColor = playerColor;
				_colorChannels[channel] = col;
			};
			// kS16-kS20 / kS28: the player colour of BG, ground, line, object, colour 1, colour 2; kA5 / kA12: colour 1 / 3 additive
			legacy(1000, rgb("kS1", "kS2", "kS3"), intValue("kS16"), false);
			legacy(1001, rgb("kS4", "kS5", "kS6"), intValue("kS17"), false);
			legacy(1002, full ? rgb("kS7", "kS8", "kS9") : ax::Color32::white, intValue("kS18"), true);
			legacy(1004, full ? rgb("kS10", "kS11", "kS12") : ax::Color32::white, intValue("kS19"), false);
			legacy(1, full ? rgb("kS13", "kS14", "kS15") : ax::Color32::white, intValue("kS20"), boolValue("kA5"));
			legacy(2, full ? rgb("kS21", "kS22", "kS23") : ax::Color32::white, intValue("kS28"), false);
			legacy(3, full ? rgb("kS24", "kS25", "kS26") : ax::Color32::white, 0, boolValue("kA12"));
			legacy(4, ax::Color32::white, 0, false);
		}
	}
	loadLevelSettings();

	// LevelSettingsObject::init (0x40ea10) defaults for the channels the level leaves undefined; the object channel is white
	if (!_colorChannels.contains(1004)) _colorChannels[1004] = {ax::Color32::white, 255, false};
	if (!_colorChannels.contains(1000)) _colorChannels[1000] = {ax::Color32(40, 125, 255, 255), 255, false};
	if (!_colorChannels.contains(1001)) _colorChannels[1001] = {ax::Color32(0, 102, 255, 255), 255, false};
	if (!_colorChannels.contains(1009)) _colorChannels[1009] = {ax::Color32(0, 102, 255, 255), 255, false};
	if (!_colorChannels.contains(1002)) _colorChannels[1002] = {ax::Color32::white, 255, true};   // line: white, additive (:205278)
	// middleground 1 / 2 (:205284-205294)
	if (!_colorChannels.contains(1013)) _colorChannels[1013] = {ax::Color32(40, 125, 255, 255), 255, false};
	if (!_colorChannels.contains(1014)) _colorChannels[1014] = {ax::Color32(40, 125, 255, 255), 255, false};

	// PlayLayer::init (2.2091 0x5039e0): the P1 / P2 channels are player 1's main and secondary colour, always additive
	for (const auto& [channel, color] : {std::pair{1005, _player1->getMainColor()}, std::pair{1006, _player1->getSecondaryColor()}})
	{
		SpriteColor& ch = _colorChannels[channel];
		ch._color = color;
		ch._blending = true;
	}
	// 1010 is black; 1007 (light BG) follows the BG and is not forced additive
	_colorChannels[1010]._color = ax::Color32::black;
	_colorChannels[1007]._color = getLightBG();
	// player-colour channels take the icon colour once, here (ColorAction::updateCustomColor :473080)
	for (auto& [cid, ch] : _colorChannels)
	{
		if (ch._playerColor == 1) ch._color = _player1->getMainColor();
		else if (ch._playerColor == 2) ch._color = _player1->getSecondaryColor();
		if (ch._playerColor) ch._nonPulsedColor = ch._color;
	}

	_originalColors = _colorChannels;

	_loadUserCoins = 0;   // processCreateObjectsFromSetup's user-coin array (+11672), level-string order
	_loadNext = 0;
}

uint64_t odAvailableMemory();   // (AppDelegate.cpp)

// Would this level run out of memory? (not in GD, which would crash) Estimated from the level string: every object plus
// what the view holds.
bool PlayLayer::loadWouldRunOut(std::string& why)
{
	const size_t n = _loadObjData.size();
	if (n < 200000 || _isEditor) return false;
	// the most objects a view can hold: the fullest 7 sections (a 16:9 view + the sections around it)
	std::vector<uint32_t> cells(1, 0);
	for (const std::string_view s : _loadObjData)
	{
		const size_t k = s.rfind("2,", 0) == 0 ? 0 : s.find(",2,");
		if (k == std::string_view::npos) continue;
		const float x = GameToolbox::stof(s.substr(k == 0 ? 2 : k + 3, 12));
		const size_t c = x <= 0.f ? 0 : (size_t)(std::min(x, 1e7f) / 100.f);
		if (c >= cells.size()) cells.resize(c + 1, 0);
		cells[c]++;
	}
	uint64_t window = 0, view = 0;
	for (size_t c = 0; c < cells.size(); c++)
	{
		window += cells[c];
		if (c >= 7) window -= cells[c - 7];
		view = std::max(view, window);
	}
	const uint64_t need = (uint64_t)n * 2600 + view * 7000 + (512ull << 20);
	uint64_t have = odAvailableMemory();
	scenetime::mark(fmt::format("memory check: {} objects, {} in the view, needs {:.1f} GB, {:.1f} GB free", n, view, need / 1073741824.0, have / 1073741824.0));
	if (need <= have) return false;
	why = fmt::format("This level has <cy>{}</c> objects and needs about <cr>{:.1f} GB</c> of memory, but only <cg>{:.1f} GB</c> is free on this device.",
					  n, need / 1073741824.0, have / 1073741824.0);
	return true;
}

// A level that cannot be built: everything made so far goes, the layer finishes its setup as an empty level (the scene needs
// its ground, HUD and players to leave properly) and goes back to the level page, where the player is told why
void PlayLayer::abandonLoad(const std::string& why)
{
	scenetime::mark("load abandoned");
	_loadObjData.clear();
	_loadNext = 0;
	for (GameObject* o : _pObjects)
		if (o) o->release();
	_pObjects.clear();
	_pObjects.shrink_to_fit();
	_loadAbandoned = true;
	_loadAbandonedWhy = why;
}


// GD PlayLayer::processCreateObjectsFromSetup (2.2081 0x3ad0f0): creates the next `count` objects of the level
void PlayLayer::loadLevelObjects(size_t count)
{
	auto& objData = _loadObjData;
	int userCoinCount = _loadUserCoins;
	const bool ldmOn = _level && _level->_lowDetailModeToggled;
	// the level's sprites share their ProgramStates (ax::Sprite::s_odShareScope): one per texture instead of one each
	struct ShareScope
	{
		ShareScope() { ax::Sprite::s_odShareScope = true; }
		~ShareScope() { ax::Sprite::s_odShareScope = false; }
	} shareScope;
	{
		const size_t loadEnd = std::min(objData.size(), _loadNext + count);
		while (_loadNext < loadEnd)
		{
			std::string_view data = objData[_loadNext++];
			const size_t firstNode = _pObjects.size();
			GameObject* made = loadObjectString(data, ldmOn, userCoinCount);
			if (_onObjectLoaded) _onObjectLoaded(_loadNext - 1, made, firstNode);
		}
	}
	_loadUserCoins = userCoinCount;
}

// One level-string object (processCreateObjectsFromSetup's per-object step: GameObject::objectFromVector + addObject); nullptr when
// none is made (unknown id, a High Detail object with Low Detail Mode on). The level editor creates its objects through this too.
GameObject* PlayLayer::loadObjectString(std::string_view data, bool ldmOn, int& userCoinCount)
{
	static std::vector<std::string_view> d;   // (reused: not re-entered)
	GameToolbox::splitByDelimStringView(data, ',', d);

	GameObject* obj = nullptr;

	// GameObject::objectFromVector (IDA :183874-183884): with the level's Low Detail Mode on (+409, k73) an object
	// marked High Detail (key 103) is not created at all
	if (ldmOn)
	{
		bool high = false;
		for (size_t i = 0; i + 1 < d.size(); i += 2)
			if (d[i] == "103") { high = GameToolbox::stoi(d[i + 1]) != 0; break; }
		if (high) return nullptr;
	}

	Hitbox hb = {0, 0, 0, 0};
	bool legacyLine = false;   // a 1.x Line trigger (104) loaded as a Colour trigger on 1002
	int legacyColTarget = 0;   // a 1.x Col1-4 trigger (221/717/718/743) loaded as 899 on channel 1-4
	int legacyColorType = 0;   // 1.x per-object key 19
	// scale/flip keys, applied after the loop in objectFromVector's order (IDA :184078-184110, :184204)
	bool flipX = false, flipY = false;
	float customScaleX = 0.f, customScaleY = 0.f, customScale = 0.f;
	float rot131 = 0.f, rot132 = 0.f;   // 2.2 per-axis rotation (objectFromVector :184207)
	bool freeRotate = false;   // key 121 (+1042)

	for (size_t i = 0; i + 1 < d.size(); i += 2)   // (an empty object string ";;" splits to nothing)
	{
		// StartPosObject (31): its LevelSettingsObject rides in the object string as kA pairs
		if (obj && obj->getID() == 31 && !d[i].empty() && d[i][0] == 'k')
		{
			parseStartPosKey(obj, d[i], d[i + 1]);
			continue;
		}
		int key = GameToolbox::stoi(d[i]);

		if (key != 1 && obj == nullptr)
			break;
		// (the speed objects' keys for the start-position timeline - StartPosSpawn.inl)
		if (key != 1 && isSpeedObjectId(obj->getID())) captureSpeedKey(obj, key, d[i + 1]);
		// CheckpointGameObject::customObjectSetup (2.2081 0x4bae90): 51 spawn group (+0x5c8) and 71 target position
		// group (+0x5cc), both clamped to 0..9999; 448 respawn group (+0x744); 138 use player position (+0x6a4)
		if (key != 1 && obj->getID() == 2063)
		{
			if (key == 51) obj->cold()._ckSpawnGroup = std::clamp(GameToolbox::stoi(d[i + 1]), 0, 9999);
			else if (key == 71) obj->cold()._ckTargetGroup = std::clamp(GameToolbox::stoi(d[i + 1]), 0, 9999);
			else if (key == 448) obj->cold()._ckRespawnGroup = GameToolbox::stoi(d[i + 1]);
			else if (key == 138) obj->cold()._ckPlayerPos = GameToolbox::stoi(d[i + 1]) != 0;
		}
		// (key 170, the spawn channel, is kept for every trigger - the position gate reads it)
		// (and the force blocks' 149 / 526-530 - ForceBlockGameObject::customObjectSetup :301266)
		if (key != 1 && obj->_isTrigger &&
			(key == 170 || key == 217 || key == 344 || GameObject::isTriggerObject(obj->getID()) || obj->getID() == 2069 || obj->getID() == 3645))
			static_cast<EffectGameObject*>(obj)->setProp(key, d[i + 1]);
		// an object GD makes an EffectGameObject (an orb, pad, portal, collectible ...) keeps its keys too: GD's
		// fields of its class come from them (GameObject::gdRawKey)
		else if (key != 1 && !obj->_isTrigger && gdClassDerives(gdClassForId(obj->getID()), GDClass::EffectGameObject))
			obj->cold()._gdKeys[key] = std::string(d[i + 1]);

		switch (key)
		{
		case 1:
		{
			int id = GameToolbox::stoi(d[i + 1]);
			// GameObject::objectFromVector (:183900) remaps legacy ids before createWithKey: saws 675/676/677 -> 1734/1735/1736,
			// 104 -> 915 with blending, 221/717/718/743 -> 899 on channel 1/2/3/4
			if (id == 675) id = 1734;
			else if (id == 676) id = 1735;
			else if (id == 677) id = 1736;
			else if (id == 104) { id = 915; legacyLine = true; }
			else if (id == 221 || id == 717 || id == 718 || id == 743)
			{
				legacyColTarget = id == 221 ? 1 : id == 717 ? 2 : id == 718 ? 3 : 4;
				id = 899;
			}

			if (const PlainId& plain = plainId(id); plain.fast)
			{
				// (PlayLayer::processCreateObjectsFromSetup's user coin rule, as below)
				if (id == 1329 && ++userCoinCount > 3)
					continue;
				obj = GameObject::createFast(plain.frame, plain.glow);
			}
			else
			{
			// a GD 2.2 trigger the sprite table does not know (3604, 3619, 3620, ...)
			const bool t22 = GameObject::isTriggerObject(id);
			const bool classic = GameObject::hasClassicFrame(id);
			const std::string frameName = GameObject::frameForId(id);   // GD's frame, else object.json's (2.2 ids)
			if (frameName.empty() && !t22)
				continue;
			// PlayLayer::processCreateObjectsFromSetup (:106720-106726): every user coin (type 31) joins the
			// coin array; once it holds 3, a further user coin is not added to the level at all
			if (id == 1329 && ++userCoinCount > 3)
				continue;

			std::string_view frame = !frameName.empty() ? std::string_view(frameName) : std::string_view("edit_eTintCol01Btn_001");

			// an editor-only id from the real-GD dump (edit_* frame: an unported trigger, a camera guide 2016...) is an invisible
			// trigger object - never drawn, never solid, but its groups exist
			bool editorOnly = !classic && frameName.rfind("edit_", 0) == 0;
			// ...except an editor-looking object GD collides: the 2.2 damage square / circle 3610/3611 are hazards (object type 2,
			// 3611 radius 15) drawn only in the editor
			bool editorHazard = false;
			if (editorOnly)
			{
				const auto& oj = GameObject::objectJson();
				const auto jt = oj.find(std::to_string(id));
				if (jt != oj.end() && jt->is_object() && jt->value("object_type", -1) == 2)
				{
					editorOnly = false;
					editorHazard = true;
				}
			}
			if (t22 || editorOnly)
			{
				// a trigger's sprite is an editor icon and never drawn: a frame missing from the loaded sheets (744 edit_eTint3DLBtn,
				// 900 edit_eTintG2Btn) falls back to another
				std::string fallback;
				if (!SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}.png", frame)))
				{
					fallback = "edit_eTintCol01Btn_001";   // the frame 29 / 899 / 915 already use
					frame = fallback;
				}
				obj = EffectGameObject::create(frame);
				if (obj)
				{
					obj->_isTrigger = true;
					// triggers are invisible during play (editor-only icons); the editor shows them
					obj->setVisible(isEditor());
				}
			}
			else if (editorHazard)
			{
				// editor icon frame (not in the play sheets) -> any loaded frame; the quad is never drawn
				if (!SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}.png", frame)))
					frame = "square_01_001";
				obj = GameObject::create(frame, "");   // object.json dont_draw_root: never drawn, still collides
			}
			else
				obj = GameObject::create(frame, GameObject::getGlowFrame(id));
			}

			if (obj == nullptr)
				break;

			AX_SAFE_RETAIN(obj);

			obj->setStretchEnabled(false);
			obj->setActive(true);
			obj->setID(id);
			obj->customSetup();
			// default target channels: 915 (Line) -> 1002 (IDA :302448), 900 (G2) -> 1009 (:302332-302337)
			if (id == 915) static_cast<EffectGameObject*>(obj)->_targetColorId = 1002;
			else if (id == 900) static_cast<EffectGameObject*>(obj)->_targetColorId = 1009;

			if (obj->_hasGdHitbox)
				hb = obj->_gdHitbox;

			obj->_uniqueID = _pObjects.size();

			_pObjects.push_back(obj);
			obj->_lockX = !_levelSettings.platformer && GameObject::gdShouldLockX(id);   // (customSetup + addObject 0x50ca06)
			// PlayLayer::addObject (Android 0x6f4170): a StartPosObject joins m_startPosObjects; a Progress object
			// (3663) sets +0x3b80 (tracksPercent)
			if (id == 31) registerStartPos(obj);
			else if (id == 3663) _hasProgressObject = true;
		}
		break;
		case 2:
			obj->setPositionX(GameToolbox::stof(d[i + 1]));
			break;
		case 3:
			obj->setPositionY(GameToolbox::stof(d[i + 1]) + 90.0f);
			break;
		case 4:
			flipX = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 5:
			flipY = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 6:
			obj->setRotation(GameToolbox::stof(d[i + 1]));
			break;
		case 7:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_color.r = GameToolbox::stof(d[i + 1]);
			break;
		case 8:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_color.g = GameToolbox::stof(d[i + 1]);
			break;
		case 9:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_color.b = GameToolbox::stof(d[i + 1]);
			break;
		case 10:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_duration = GameToolbox::stof(d[i + 1]);
			break;
		case 12:   // coin index (+1600) of a secret / user coin (EffectGameObject::customObjectSetup
			       // :299550-299560, :299715-299718); a user coin's is replaced by its x-rank in setupCoins
			if (obj->getID() == 142 || obj->getID() == 1329)
				obj->cold()._coinIndex = GameToolbox::stoi(d[i + 1]);
			break;
		case 19:   // 1.x colour type (applied after the loop - it overrides 21/22)
			legacyColorType = GameToolbox::stoi(d[i + 1]);
			break;
		// keys 21/22 (objectFromVector :184351-184380): > 1100 -> 1101, <= 0 keeps the default mode
		// (GJSpriteColor::getColorMode falls back to the default while the id is 0)
		case 21: {
			const int c = GameToolbox::stoi(d[i + 1]);
			if (c > 0) obj->_mainColorChannel = c > 1100 ? 1101 : c;
			break;
		}
		case 22: {
			const int c = GameToolbox::stoi(d[i + 1]);
			if (c > 0) obj->_secColorChannel = c > 1100 ? 1101 : c;
			break;
		}
		case 28:
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_offset.x = GameToolbox::stof(d[i + 1]);
			break;
		case 29:
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_offset.y = GameToolbox::stof(d[i + 1]);
			break;
		case 30:
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_easing = GameToolbox::stoi(d[i + 1]);
			break;
		case 85:
			if (obj->_isTrigger)
			{
				// "Ease Rate" (+1312): the Move (901) and Rotate (1346) setups clamp it, `if (v <= 0) v = 2.0` (:299427)
				float rate = GameToolbox::stof(d[i + 1]);
				const int id = obj->getID();
				if ((id == 901 || id == 1346) && rate <= 0.f)
					rate = 2.f;
				dynamic_cast<EffectGameObject*>(obj)->_easeRate = rate;
			}
			break;
		case 41:
			obj->_mainHSVEnabled = GameToolbox::stoi(d[i + 1]);
			break;
		case 42:
			obj->_secondaryHSVEnabled = GameToolbox::stoi(d[i + 1]);
			break;
		case 43: {
			auto hsv = GameToolbox::splitByDelimStringView(d[i + 1], 'a');
			if (hsv.size() >= 5) {
				obj->_mainHSV.h = GameToolbox::stof(hsv[0]);
				obj->_mainHSV.s = GameToolbox::stof(hsv[1]);
				obj->_mainHSV.v = GameToolbox::stof(hsv[2]);
				obj->_mainHSV.sChecked = GameToolbox::stoi(hsv[3]);
				obj->_mainHSV.vChecked = GameToolbox::stoi(hsv[4]);
			}
			break;
		}
		case 44: {
			auto hsv = GameToolbox::splitByDelimStringView(d[i + 1], 'a');
			if (hsv.size() >= 5) {
				obj->_secondaryHSV.h = GameToolbox::stof(hsv[0]);
				obj->_secondaryHSV.s = GameToolbox::stof(hsv[1]);
				obj->_secondaryHSV.v = GameToolbox::stof(hsv[2]);
				obj->_secondaryHSV.sChecked = GameToolbox::stoi(hsv[3]);
				obj->_secondaryHSV.vChecked = GameToolbox::stoi(hsv[4]);
			}
			break;
		}
		case 23:   // target colour channel - only a value > 1 overrides the id's default (IDA :299797)
			if (obj->_isTrigger && GameToolbox::stoi(d[i + 1]) > 1)
				dynamic_cast<EffectGameObject*>(obj)->_targetColorId = GameToolbox::stoi(d[i + 1]);
			break;
		case 15:   // colour trigger "Player Color 1": a one-shot snapshot of player colour 1 (IDA :186648)
			if (obj->_isTrigger && GameToolbox::stoi(d[i + 1])) dynamic_cast<EffectGameObject*>(obj)->_usePlayerCol = 1;
			break;
		case 16:   // "Player Color 2"
			if (obj->_isTrigger && GameToolbox::stoi(d[i + 1])) dynamic_cast<EffectGameObject*>(obj)->_usePlayerCol = 2;
			break;
		case 24:
			obj->_zLayer = GameToolbox::stoi(d[i + 1]);
			break;
		case 25:
			obj->_zOrder = GameToolbox::stoi(d[i + 1]);  // feeds the packed-key z_order field (set on stream-in)
			obj->_hasCustomZOrder = true;
			break;
		case 31:   // TextGameObject::customObjectSetup (:184510): base64 (URL-safe) text
			if (obj->getID() == 914)
			{
				std::string t(d[i + 1]);
				for (char& c : t) c = c == '-' ? '+' : c == '_' ? '/' : c;
				obj->cold()._text = base64_decode(t);
			}
			break;
		case 488:   // TextGameObject::customObjectSetup (2.2081 0x1a7940): kerning -> updateTextKerning (+0x570)
			if (obj->getID() == 914) obj->cold()._textKerning = GameToolbox::stoi(d[i + 1]);
			break;
		case 77: obj->_itemTarget = GameToolbox::stoi(d[i + 1]); break;
		case 78: obj->_subtractCount = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 79: obj->_pickupItem = GameToolbox::stoi(d[i + 1]) == 1; break;   // 2.0 pickup mode 1
		case 381: obj->_pickupItem = GameToolbox::stoi(d[i + 1]) != 0; break;  // 2.2 m_collectibleIsPickupItem
		case 382: obj->_collectToggle = GameToolbox::stoi(d[i + 1]) != 0; break;   // +1501 toggle trigger
		case 383: obj->_collectPoints = GameToolbox::stoi(d[i + 1]); break;        // +1508 points
		case 463: obj->cold()._hoverOff = GameToolbox::stoi(d[i + 1]) != 0; break;         // +0x6b4 no hover
		case 80: obj->_itemID = GameToolbox::stoi(d[i + 1]); break;
		case 389: obj->cold()._labelSecondsOnly = GameToolbox::stoi(d[i + 1]) != 0; break;   // LabelGameObject +1656
		case 390: obj->cold()._labelSpecial = GameToolbox::stoi(d[i + 1]); break;             // LabelGameObject +1660
		case 391: obj->cold()._labelAlign = GameToolbox::stoi(d[i + 1]); break;               // LabelGameObject +1652
		case 466: obj->cold()._labelTimer = GameToolbox::stoi(d[i + 1]) != 0; break;         // LabelGameObject +1664
		case 88: obj->_compareOp = GameToolbox::stoi(d[i + 1]); break;
		case 104: obj->_multiActivate = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 99: obj->_multiActivate99 = GameToolbox::stoi(d[i + 1]) != 0; break;   // multi activate (pads/orbs/portals)
		case 444: obj->_noMultiActivate444 = GameToolbox::stoi(d[i + 1]) != 0; break;   // platformer: single use
		case 446:   // GameObject::objectFromVector: m_objectMaterial (2.2081 +0x3fe, short) - what a landing event reports
			obj->_objectMaterial = static_cast<short>(GameToolbox::stoi(d[i + 1]));
			break;
		case 32:   // 2.1 uniform scale (only used when 128 and 129 are both 0)
			customScale = GameToolbox::stof(d[i + 1]);
			break;
		case 121:
			freeRotate = GameToolbox::stoi(d[i + 1]) != 0;
			obj->_isNoTouch = freeRotate;   // GameObject::objectFromVector: m_isNoTouch (2.2081 +0x4c6)
			break;
		case 131: rot131 = GameToolbox::stof(d[i + 1]); break;   // rotation X
		case 132: rot132 = GameToolbox::stof(d[i + 1]); break;   // rotation Y
		case 128:  // 2.2 scale X
			customScaleX = GameToolbox::stof(d[i + 1]);
			break;
		case 129:  // 2.2 scale Y
			customScaleY = GameToolbox::stof(d[i + 1]);
			break;
		case 35:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_opacity = GameToolbox::stof(d[i + 1]);
			break;
		case 45:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_fadeIn = GameToolbox::stof(d[i + 1]);
			break;
		case 46:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_hold = GameToolbox::stof(d[i + 1]);
			break;
		case 47:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_fadeOut = GameToolbox::stof(d[i + 1]);
			break;
		case 48:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_pulseMode = GameToolbox::stoi(d[i + 1]);
			break;
		case 49: {
			auto trigger = dynamic_cast<EffectGameObject*>(obj);
			auto hsv = GameToolbox::splitByDelimStringView(d[i + 1], 'a');
			if (trigger && hsv.size() >= 5) {
				trigger->_hsv.h = GameToolbox::stof(hsv[0]);
				trigger->_hsv.s = GameToolbox::stof(hsv[1]);
				trigger->_hsv.v = GameToolbox::stof(hsv[2]);
				trigger->_hsv.sChecked = GameToolbox::stof(hsv[3]);
				trigger->_hsv.vChecked = GameToolbox::stof(hsv[4]);
			}
		}
		break;
		case 50:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_copiedColorId = GameToolbox::stoi(d[i + 1]);
			break;
		case 52:
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_pulseType = GameToolbox::stoi(d[i + 1]);
			break;
		case 86:   // pulse Exclusive (+1447, :299366)
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_pulseExclusive = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 210:  // pulse multiplied HSV (+1448, :299370)
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_pulseMultHsv = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 51:
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_targetGroupId = GameToolbox::stoi(d[i + 1]);
			obj->cold()._teleportTargetGroup = GameToolbox::stoi(d[i + 1]);   // teleport target group (+1276)
			break;
		// TeleportPortalObject keys (customObjectSetup :303064-303190; 747/2902/3022/3027 only).
		case 54:  obj->cold()._teleportYOffset = GameToolbox::stof(d[i + 1]); break;
		case 55:  obj->cold()._teleportCamFlag = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 345: obj->cold()._staticForce = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 346: obj->cold()._staticForceValue = GameToolbox::stof(d[i + 1]); break;
		case 443: obj->cold()._staticForceAdditive = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 347: obj->cold()._redirectForce = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 348: obj->cold()._redirectMin = GameToolbox::stof(d[i + 1]); break;
		case 349: obj->cold()._redirectMax = GameToolbox::stof(d[i + 1]); break;
		case 350: obj->cold()._redirectMod = GameToolbox::stof(d[i + 1]); break;
		case 351: obj->cold()._tpSaveOffset = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 352: obj->cold()._tpIgnoreX = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 353: obj->cold()._tpIgnoreY = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 354: obj->cold()._tpGravityMode = GameToolbox::stoi(d[i + 1]); break;
		case 464: obj->cold()._tpSnapCamera = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 135: obj->_isHide = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 134: obj->_isPassable = GameToolbox::stoi(d[i + 1]) != 0; break;   // objectFromVector :184139
		// objectFromVector :184143-184179, the platformer physics flags (+1107..+1114)
		case 136: obj->_isNonStickX = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 289: obj->_isNonStickY = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 137: obj->_isIceBlock = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 193: obj->_isGripSlope = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 356: obj->_isScaleStick = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 495: obj->_isExtraSticky = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 496: obj->_isDontBoostY = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 509: obj->_isDontBoostX = GameToolbox::stoi(d[i + 1]) != 0; break;
		// DashRingObject::customObjectSetup (dash orbs 1704 / 1751; platformer dash only)
		case 586: obj->cold()._dashSpeed = GameToolbox::stof(d[i + 1]); break;
		case 588: obj->cold()._dashEndBoost = GameToolbox::stof(d[i + 1]); break;
		case 587: obj->cold()._dashAllowCollide = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 589: obj->cold()._dashStopSlide = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 511: obj->_extendedCollision = GameToolbox::stoi(d[i + 1]) != 0; break;   // m_hasExtendedCollision (+0x280)
		case 76:  if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_animationID = GameToolbox::stoi(d[i + 1]); break;
		// animation settings (EnhancedGameObject::customSetup :181801-181844)
		case 106: if (GameToolbox::stoi(d[i + 1])) obj->_animRandomStart = true; break;
		case 107: obj->_animUserSpeed = GameToolbox::stof(d[i + 1]); break;
		case 122: obj->_animUseSpeed = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 123: obj->_animOnTrigger = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 126: obj->_animNoDelayedLoop = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 462: obj->_animStartFrame = GameToolbox::stoi(d[i + 1]); break;
		case 592: obj->_animOffsetStart = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 145: obj->cold()._particleString = std::string(d[i + 1]); break;   // ParticleGameObject (key 145, +1260)
		case 146: obj->cold()._particleUniformColor = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 147: obj->cold()._particleUniformObjColor = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 211: obj->cold()._particleQuickStart = GameToolbox::stoi(d[i + 1]) != 0; break;   // +1544 (:309931)
		// trigger keys (gameplay objects are parsed here, not in GameObject::createFromString)
		case 17:  // color trigger: set target channel to blending (additive)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_blending = GameToolbox::stoi(d[i + 1]);
			break;
		case 56:  // toggle trigger: Activate Group (on) vs deactivate (off)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_activateGroup = GameToolbox::stoi(d[i + 1]);
			obj->_ringActivateGroup = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 504: obj->_ringSpawnOnly = GameToolbox::stoi(d[i + 1]) != 0; break;
		case 11:  // Touch Triggered: fired when the player's box touches the trigger (collision walk)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_touchTriggered = GameToolbox::stoi(d[i + 1]);
			break;
		case 62:  // Spawn Triggered: fired by a Spawn trigger, not by player position
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_spawnTriggered = GameToolbox::stoi(d[i + 1]);
			break;
		case 63:  // spawn trigger: delay (seconds) before firing the target group
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_spawnDelay = GameToolbox::stof(d[i + 1]);
			break;
		case 65:  // pulse trigger: Main Only
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_mainOnly = GameToolbox::stoi(d[i + 1]);
			break;
		case 66:  // pulse trigger: Detail Only
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_detailOnly = GameToolbox::stoi(d[i + 1]);
			break;
		case 87:  // Multi Trigger: may activate more than once
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_multiTriggered = GameToolbox::stoi(d[i + 1]);
			break;
		case 580:  // Stop trigger mode: 0 stop, 1 pause, 2 resume (TriggerControlGameObject::customObjectSetup 0x4c3230)
			if (obj->_isTrigger && obj->getID() == 1616)
				dynamic_cast<EffectGameObject*>(obj)->_stopMode = GameToolbox::stoi(d[i + 1]);
			break;
		case 58:  // MOVE trigger "Lock to Player X" (follow the player's horizontal motion)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_lockToPlayerX = (bool)GameToolbox::stoi(d[i + 1]);
			break;
		case 59:  // MOVE trigger "Lock to Player Y" (follow the player's vertical motion)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_lockToPlayerY = (bool)GameToolbox::stoi(d[i + 1]);
			break;
		case 141:  // MOVE trigger "Lock to Camera X/Y" (2.2081 m_lockToCameraX/Y; parallax layers)
		case 142:
			if (obj->_isTrigger)
				(key == 141 ? dynamic_cast<EffectGameObject*>(obj)->_lockToCameraX : dynamic_cast<EffectGameObject*>(obj)->_lockToCameraY) =
					GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 143:
		case 144:
			if (obj->_isTrigger)
			{
				const float m = GameToolbox::stof(d[i + 1]);
				(key == 143 ? dynamic_cast<EffectGameObject*>(obj)->_lockModX : dynamic_cast<EffectGameObject*>(obj)->_lockModY) =
					m == 0.f ? 1.f : m;
			}
			break;
		// MOVE "Move to" mode (SetupMoveCommandPopup::init :512063): 395 center group, 71 target pos group, 100 target mode, 101 X/Y only,
		// 138/200 P1/P2, 397 dynamic mode. ROTATE shares 100/138/200/394/397, adds 401-403, 516-519. 393 and 61 are not parsed: GD never reads them.
		case 100:
		case 101:
		case 138:
		case 200:
		case 394:
		case 395:
		case 396:
		case 397:
		case 401:
		case 402:
		case 403:
		case 516:
		case 517:
		case 518:
		case 519:
		case 544:
			if (obj->_isTrigger && (obj->getID() == 901 || obj->getID() == 1346))
			{
				auto* t = dynamic_cast<EffectGameObject*>(obj);
				if (key == 100) t->_useMoveTarget = GameToolbox::stoi(d[i + 1]) != 0;
				else if (key == 101) t->_moveTargetMode = GameToolbox::stoi(d[i + 1]);
				else if (key == 138) t->_moveTargetP1 = GameToolbox::stoi(d[i + 1]) != 0;
				else if (key == 200) t->_moveTargetP2 = GameToolbox::stoi(d[i + 1]) != 0;
				else if (key == 394) t->_directionMode = GameToolbox::stoi(d[i + 1]) != 0;
				else if (key == 395) t->_targetModCenterID = GameToolbox::stoi(d[i + 1]);
				else if (key == 396) t->_moveDistance = GameToolbox::stof(d[i + 1]);
				else if (key == 401) t->_rotateTargetGroupID = GameToolbox::stoi(d[i + 1]);
				else if (key == 402) t->_rotateAngleOffset = GameToolbox::stof(d[i + 1]);
				else if (key == 403) t->_rotateDivisor = GameToolbox::stoi(d[i + 1]);
				else if (key == 516) t->_rotateLimitMinX = GameToolbox::stoi(d[i + 1]);
				else if (key == 517) t->_rotateLimitMinY = GameToolbox::stoi(d[i + 1]);
				else if (key == 518) t->_rotateLimitMaxX = GameToolbox::stoi(d[i + 1]);
				else if (key == 519) t->_rotateLimitMaxY = GameToolbox::stoi(d[i + 1]);
				else if (key == 544) t->_silent = GameToolbox::stoi(d[i + 1]) != 0;
				else t->_dynamicMove = GameToolbox::stoi(d[i + 1]) != 0;
			}
			break;
		case 68:  // ROTATE trigger degrees (GD-sign: positive = clockwise)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_rotateDegrees = GameToolbox::stof(d[i + 1]);
			break;
		case 69:  // ROTATE trigger Times 360
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_rotateTimes360 = GameToolbox::stoi(d[i + 1]);
			break;
		case 70:  // ROTATE trigger Lock Object Rotation (orbit without spinning)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_lockObjectRotation = (bool)GameToolbox::stoi(d[i + 1]);
			break;
		case 71:  // ROTATE center group / FOLLOW followed group (same key in GD)
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_centerGroupID = GameToolbox::stoi(d[i + 1]);
			break;
		case 72:  // FOLLOW trigger X mod
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_followXMod = GameToolbox::stof(d[i + 1]);
			break;
		case 73:  // FOLLOW trigger Y mod
			if (obj->_isTrigger)
				dynamic_cast<EffectGameObject*>(obj)->_followYMod = GameToolbox::stof(d[i + 1]);
			break;
		case 34:   // group parent
			obj->_groupParent = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 279:   // area parent
			obj->_areaParent = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 108:   // linked group (editor link)
			if (const int lg = GameToolbox::stoi(d[i + 1]); lg > 0 && obj)
			{
				obj->_linkedGroup = lg;
				_linkedGroups[lg].push_back(obj);
			}
			break;
		case 57: {
			auto groups = GameToolbox::splitByDelimStringView(d[i + 1], '.');
			for (auto group : groups)
			{
				// A level object's groups come from GameObject::loadGroupsFromString (2.2081 0x19cad0), NOT addToGroup: a repeated id
				// is stored again, so the object is filed (and moved) once per entry.
				int g = GameToolbox::stoi(group);
				if (g < 1 || g > 9999)
					continue;
				obj->_groups.push_back(g);   // (filed in the groups by addObject -> addToGroups)
			}
			break;
		}
		case 274: {   // "parent groups" (GJBaseGameLayer::loadGroupParentsFromString :425442): setGroupParent
			// per group; in PLAY the LAST claim on a group wins (the editor keeps the first)
			auto groups = GameToolbox::splitByDelimStringView(d[i + 1], '.');
			for (auto group : groups)
			{
				const int g = GameToolbox::stoi(group);
				if (g > 0 && obj) { _groupParents[g] = obj; obj->_parentGroups.push_back(g); }
			}
			break;
		}
		case 67: // Don't Enter (byte898 -> byte890 ignoreEnter, GameObject::saveActiveColors :173305)
			if (GameToolbox::stoi(d[i + 1]) != 0) obj->_ignoreEnter = true;   // (only ever SETS it: customSetup may have)
			break;
		case 343: // enter channel (+868; customObjectSetup)
			obj->_enterChannel = (short)std::clamp(GameToolbox::stoi(d[i + 1]), 0, 100);
			break;
		case 64: // Don't Fade (byte899 -> byte891 ignoreFade)
			if (GameToolbox::stoi(d[i + 1]) != 0) obj->_ignoreFade = true;
			break;
		case 590:  // dash orb (1704/1751) Max Duration in seconds; 0 = infinite (object property 590)
			obj->cold()._maxDashDuration = GameToolbox::stof(d[i + 1]);
			break;
		// Portal camera settings (:299714; the mode portals and the dual/solo portals 286/287): 111 Free Mode, 112 Edit Camera
		// Settings, 113 Easing, 114 Padding, 370 Disable Grid Snap
		case 111: case 112: case 113: case 114: case 370:
		{
			bool camPortal = false;
			switch (obj->getID())
			{
			case 12: case 13: case 47: case 111: case 286: case 287: case 660: case 745: case 1331: case 1933: case 2925:
				camPortal = true;
				break;
			default: break;
			}
			if (!camPortal) break;
			if (key == 111) obj->cold()._camFreeMode = GameToolbox::stoi(d[i + 1]) != 0;
			else if (key == 112) obj->cold()._camEditSettings = GameToolbox::stoi(d[i + 1]) != 0;
			else if (key == 113) obj->cold()._camEasing = GameToolbox::stof(d[i + 1]);
			else if (key == 114) obj->cold()._camPadding = GameToolbox::stof(d[i + 1]);
			else obj->cold()._camNoGridSnap = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		}
		case 372:  // "No Audio Scale" (editor byte@825, IDA :96000, :308663): gates the ring
			// music breathe AND remaps the pop-down target from 0.4x to 1.0x startScale.
			obj->_noAudioScale = GameToolbox::stoi(d[i + 1]);
			break;
		case 97:  // Custom Rotation Speed (deg/s): only overrides an already-rotating object's speed
			// createRotateAction (:181704): used RAW with direction +1 (clockwise)
			if (obj->_hasRotateAnim)
				obj->_rotationSpeed = GameToolbox::stof(d[i + 1]);
			break;
		case 14:  // Tint Ground (colour trigger +1296, :299773-299777)
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_tintGround = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 75:  // Shake strength (ShakeTrigger +1288, :299266)
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_shakeStrength = GameToolbox::stof(d[i + 1]);
			break;
		case 84:  // Shake interval (+1292)
			if (obj->_isTrigger) dynamic_cast<EffectGameObject*>(obj)->_shakeInterval = GameToolbox::stof(d[i + 1]);
			break;
		case 116: // No Effects (pad bump circle / gravity effect off; propellPlayer :147693)
			obj->_noEffects = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 507: // No Particle (:167749/:184123): the customSetup particle is dropped.
			if (GameToolbox::stoi(d[i + 1]) && obj->_particle)
			{
				AX_SAFE_RELEASE_NULL(obj->_particle);
				obj->_hasParticle = false;
			}
			break;
		case 96:  // Disable Glow (GD m_hasNoGlow, byte 876, parsed :184210): glow stays hidden.
			obj->_hasNoGlow = GameToolbox::stoi(d[i + 1]) != 0;
			break;
		case 98:  // Disable Rotation: cancels the auto-rotation (the random default or a key-97 override)
			if (GameToolbox::stoi(d[i + 1]))
				obj->_hasRotateAnim = false;
			break;
		}
	}
	if (obj)
	{
		// GD 2.2 triggers: the per-id defaults of EffectGameObject::customSetup (:302316-302440) and the
		// spawn trigger's remap list (key 442, "old.new..." pairs, addRemap skips old == new :314497-314520)
		if (obj->_isTrigger && GameObject::isTriggerObject(obj->getID()))
		{
			auto* e = static_cast<EffectGameObject*>(obj);
			const int tid = obj->getID();
			// 3640 / 3643 are touch-triggered (key 11 only written when unset), 3640 multi-activate; 1912's chance
			// (key 10) defaults to 50. 1595 is NOT special: it fires like any trigger + registers a button action
			if (tid == 3640 || tid == 3643) { e->_touchTriggered = true; e->_spawnTriggered = false; }
			if (tid == 3640 && !e->_props.contains(87)) e->_multiTriggered = true;
			if (tid == 1912 && !e->_props.contains(10)) e->_duration = 50.f;
			if (tid == 1268)
				if (const std::string* rm = e->pS(442))
				{
					std::vector<int> v;
					for (auto part : GameToolbox::splitByDelimStringView(*rm, '.')) v.push_back(GameToolbox::stoi(part));
					// GJBaseGameLayer::generateSpawnRemap (2.2081 0x21dfb0): the pairs fill a map in order
					// (table[old] = new), so a repeated old group takes its LAST new one; an identity pair stays
					for (size_t k = 0; k + 1 < v.size(); k += 2)
					{
						auto it = std::find_if(e->_remap.begin(), e->_remap.end(), [&](auto& p) { return p.first == v[k]; });
						if (it != e->_remap.end()) it->second = v[k + 1];
						else e->_remap.push_back({v[k], v[k + 1]});
					}
				}
		}
		// objectFromVector (:184078): keys 128/129 -> updateCustomScaleX/Y (lroundf(v * 1000) / 1000); key 32 only when both
		// are 0. setFlipX/Y negate the scale: node scale = (flip ? -1 : 1) * customScale.
		if (customScaleX == 0.f && customScaleY == 0.f)
			customScaleX = customScaleY = customScale;
		auto roundScale = [](float v) { return v == 0.f ? 1.f : (float)std::lroundf(v * 1000.f) / 1000.f; };
		obj->setScaleX((flipX ? -1.f : 1.f) * roundScale(customScaleX));
		obj->setScaleY((flipY ? -1.f : 1.f) * roundScale(customScaleY));
		// :184214: an object that cannot rotate freely (canRotateFree: types 0/21/25 without key 121) loses
		// a rotation that is not a multiple of 90 ((int) truncation)
		{
			const int t = (int)obj->getGameObjectType();
			if ((t == 0 || t == 21 || t == 25) && !freeRotate && (int)obj->getRotation() % 90)
				obj->setRotation(0.f);
			// :184207-184220: keys 131/132 that differ -> setRotationX / setRotationY (cocos 2.2's per-axis
			// rotation = axmol's rotation skew), only for an object that can rotate freely
			const bool canRotateFree = !((t == 0 || t == 21 || t == 25) && !freeRotate);
			obj->_canRotateFree = canRotateFree;
			if (rot131 != rot132 && canRotateFree)
			{
				obj->setRotationSkewX(rot131);
				obj->setRotationSkewY(rot132);
				obj->_hasRotSkew = true;
				obj->_rotSkew = ax::Vec2(rot131, rot132);
			}
		}
		// key 121 is the same byte (+1042) as the editor's "No Touch": GameObject::saveActiveColors
		// (IDA :173309, run on every object at level setup) makes such an object a decoration (type 7)
		if (freeRotate && !obj->_isTrigger)
			obj->setGameObjectType(kGameObjectTypeDecoration);
		// legacy key 19 (objectFromVector :184333): colour type 1..8 = P1, P2, Col1, Col2, LBG, Col3, Col4, 3DL, on the DETAIL
		// channel when the object has one, else the base (order from GD 1.x's docs: the id table is not in the dump)
		if (legacyColorType >= 1 && legacyColorType <= 8)
		{
			static const int kLegacyChannels[8] = {1005, 1006, 1, 2, 1007, 3, 4, 1003};
			const int ch = kLegacyChannels[legacyColorType - 1];
			if (obj->_secColorChannel != -1) obj->_secColorChannel = ch;
			else obj->_mainColorChannel = ch;
		}
		if (obj->_isTrigger)
		{
			auto* e = static_cast<EffectGameObject*>(obj);
			if (legacyLine) e->_blending = true;   // :184267
			if (legacyColTarget) e->_targetColorId = legacyColTarget;
		}
		ax::Mat4 tr;
		ax::Rect rec = {hb.x, hb.y, hb.w, hb.h};
		switch (obj->getGameObjectType())
		{
		default:

			// a SKEWED node (keys 131/132) has no Z turn in its quaternion; GD's box turns by the X angle
			if (obj->getRotationSkewX() != obj->getRotationSkewY()) tr.rotateZ(-AX_DEGREES_TO_RADIANS(obj->getRotationSkewX()));
			else tr.rotate(obj->getRotationQuat());

			tr.scale(obj->getScaleX() * (obj->isFlippedX() ? -1.f : 1.f),
					obj->getScaleY() * (obj->isFlippedY() ? -1.f : 1.f), 1);

			rec = RectApplyTransform(rec, tr);

			obj->setOuterBounds(Rect(obj->getPosition() + Vec2(rec.origin.x, rec.origin.y) + Vec2(15, 15),
									{rec.size.width, rec.size.height}));
			obj->_gdW = hb.w;
			obj->_gdH = hb.h;
			{
				// getObjectRect (:170812): hitbox x the SIGNED custom scale (128/129, no abs in play), negative -> 0;
				// w/h swap ONLY at exactly +-90/+-270 (else unturned: the OBB does the rest); centre + getBoxOffset
				{
					const float rot = obj->getRotation();
					const bool swap = rot == 90.f || rot == -90.f || rot == 270.f || rot == -270.f;
					const float csx = roundScale(customScaleX), csy = roundScale(customScaleY);
					const float w = hb.w * (csx < 0.f ? csx : std::fabs(obj->getScaleX()));
					const float h = hb.h * (csy < 0.f ? csy : std::fabs(obj->getScaleY()));
					const float W = swap ? h : w, H = swap ? w : h;
					const bool centred = hb.x == -hb.w * 0.5f && hb.y == -hb.h * 0.5f;
					const Vec2 ctr = centred ? obj->getPosition()
											 : obj->getPosition() + Vec2(rec.origin.x + rec.size.width * 0.5f,
																		 rec.origin.y + rec.size.height * 0.5f);
					// An ORIENTED object's rect is its oriented box's bounding rect (getOuterObjectRect :170926), and GD counts it oriented
					// by the TRUNCATED angle ((int)90.04 % 90 == 0)
					const bool orientedRect = static_cast<int>(rot) % 90 != 0;
					if (hb.w > 0 && hb.h > 0 && !orientedRect)
					{
						obj->_gdRectOrigin = ctr - Vec2(W * 0.5f, H * 0.5f);
						obj->setOuterBounds(Rect(obj->_gdRectOrigin + Vec2(15, 15), {std::max(W, 0.f), std::max(H, 0.f)}));
					}
					else
						obj->_gdRectOrigin = obj->getPosition() + Vec2(rec.origin.x, rec.origin.y);
				}
				obj->_hasGdRect = true;
			}
			obj->_loadRot = obj->getRotation();
			if (hb.w > 0 && hb.h > 0 && std::fmod(obj->getRotation(), 90.f) != 0.f)
			{
				obj->_obbRotated = true;
				obj->_obbW = hb.w * std::fabs(obj->getScaleX());
				obj->_obbH = hb.h * std::fabs(obj->getScaleY());
				obj->_obbAngle = -obj->getRotation() * 0.017453292f;
			}
			break;
		case kGameObjectTypeDecoration:   // (type 40 "special" blocks DO collide: touchedObject)
			break;
		}
		obj->setStartPosition(obj->getPosition());
		obj->setStartScaleX(obj->getScaleX());
		obj->setStartScaleY(obj->getScaleY());
		obj->_startRotation = obj->getRotation();  // restored on respawn (resetLevel)
		// a trigger turned off the 90-degree grid is oriented too (+0x2e8): collisionCheckObjects (2.2081 0x214a30) runs the
		// OBB test before its type switch, so a rotated touch trigger fires on its turned box, not its bounding rect
		if (obj->_isTrigger && !obj->_obbRotated && std::fmod(obj->getRotation(), 90.f) != 0.f)
		{
			obj->_obbRotated = true;
			obj->_obbW = 30.f * std::fabs(obj->getScaleX());
			obj->_obbH = 30.f * std::fabs(obj->getScaleY());
			obj->_obbAngle = -obj->getRotation() * 0.017453292f;
		}
		obj->_invisibleBlock = GameObject::isInvisibleBlockId(obj->getID());
		// GJEffectManager holds a ColorAction for every channel 1-999 (white, opacity 1), so an undefined channel colours its
		// objects white: give the object's channels that default (in _originalColors too: the snapshot is taken already)
		for (const int c : {obj->_mainColorChannel, obj->_secColorChannel})
			if (c > 0 && c < 1000 && !_colorChannels.contains(c))
			{
				_colorChannels.insert({c, SpriteColor(Color32::white, 255, 0)});
				_originalColors.insert({c, SpriteColor(Color32::white, 255, 0)});
			}
		PlayLayer::addObject(obj);
		obj->finishAnimationSetup();
		if (obj->getID() == 2065) obj->setupCustomParticle();
	}
	return obj;
}

// GD PlayLayer::createObjectsFromSetupFinished: what needs every object
void PlayLayer::loadLevelEnd()
{
	scenetime::mark("loadLevelEnd");
	_loadObjData.clear();
	_loadObjData.shrink_to_fit();
	_giantLevel = _pObjects.size() >= 1000000;
	GameObject::s_evictGlow = _giantLevel;   // (only objects in the view keep a glow sprite)
	GDRangeNode::s_noMesh = _giantLevel;
	for (GameObject* o : _pObjects)
		if (o->getID() == 914 || o->getID() == 1615) _textObjects.push_back(o);
	savePositionsPrepare();   // (prepareSavePositionObjects: the delayed Advanced Follows' targets)
	setupCoins();
	scenetime::mark("setupCoins done");
	// setupHasCompleted -> GJBaseGameLayer::processStartPosObjects (Android 0x99da90): sort; an editor level then starts
	// from the last one that is not disabled (kA21)
	sortStartPosObjects();
	if (isEditorLevel())
		for (auto it = _startPosObjects.rbegin(); it != _startPosObjects.rend(); ++it)
			if (!(*it)->coldc()._startPos->disabled)
			{
				_activeStartPos = *it;
				_isTestMode = true;   // PlayLayer::addObject (2.2081 0x3ae522): m_isTestMode with the start position
				break;
			}
	buildSpeedObjects();   // PlayLayer::addObject's speed objects + LevelTools::sortSpeedObjects (start positions' timeline)
	scenetime::mark("buildSpeedObjects done");
	dtSetupLevel();   // setupHasCompleted (2.2091 0x707868): the death data + marker cells, live markers
	// OPENDASH_GROUPDUMP=<file with {id}>: one "M <group> <objectID> <x> <y>" line per group (our tryGetMainObject's
	// answer), for tools/gdlvl_maincheck.py
	if (const char* gd = odGetenv("OPENDASH_GROUPDUMP"))
	{
		std::string path(gd);
		if (auto k = path.find("{id}"); k != std::string::npos && _level) path.replace(k, 4, std::to_string(_level->_levelID));
		std::ofstream f(path, std::ios::trunc);
		auto emit = [&](int g) {
			GameObject* m = tryGetMainObject(g);
			if (m) f << fmt::format("M {} {} {} {}\n", g, m->getID(), m->getPositionX(), m->getPositionY());
			else f << fmt::format("M {} -1 0 0\n", g);
		};
		for (auto& [g, gp] : _groups) if (g > 0 && !gp._objects.empty()) emit(g);
		for (auto& [g, o] : _groupParents) if (!_groups.contains(g)) emit(g);
	}
	// OPENDASH_OBJDUMP=<file with {id}>: every object's id, position, type and collision rect in GD
	// coordinates (bounds - 15), for tools/objdata_check.py against the reference .gdlvl dumps.
	if (const char* od = odGetenv("OPENDASH_OBJDUMP"))
	{
		std::string path(od);
		if (auto k = path.find("{id}"); k != std::string::npos && _level) path.replace(k, 4, std::to_string(_level->_levelID));
		std::ofstream f(path, std::ios::trunc);
		for (GameObject* o : _pObjects)
		{
			if (!o) continue;
			const Rect r = o->getOuterBounds();
			f << fmt::format("{} {:.3f} {:.3f} {} {:.3f} {:.3f} {:.3f} {:.3f} {:.3f} {:.3f} {:.2f} {} {} {}\n", o->getID(), o->getPositionX(), o->getPositionY(),
							 (int)o->getGameObjectType(), r.origin.x - 15.f, r.origin.y - 15.f, r.size.width, r.size.height,
							 o->getScaleX(), o->getScaleY(), o->getRotation(), (int)o->_slopeUphill, o->_slopeDirection, (int)o->_slopeIsHazard);
		}
	}
}

// GJBaseGameLayer::createPlayer (2.2081 0x20b310): both players, in the object layer
void PlayLayer::createPlayer()
{
	// GJBaseGameLayer::createPlayer (:417850): PlayerObject::create(GM m_playerFrame, GM m_playerShip) -
	// the garage selection (0 = never chosen -> 1), not a random cube
	this->_player1 = PlayerObject::create(std::max(1, GameManager::getInstance()->_selectedCube), this);
	this->_player1->setPosition({-20, 105});
	// GD adds BOTH players to the OBJECT layer at z 59, between the B bands and T1 (createPlayer :417931); kPlayerLocalZ is
	// that slot in the packed flat sort
	_objectLayer->addChild(this->_player1, BaseGameLayer::kPlayerLocalZ);
	this->_player1->setAnchorPoint({0, 0});

	// colorForIdx(GM colour 1 / 2) + the custom glow colour (createPlayer :417860-417891)
	_player1->applyGameManagerIcons(false);

	this->_player2 = PlayerObject::create(std::max(1, GameManager::getInstance()->_selectedCube), this);
	this->_player2->setPosition({-20, 105});
	_objectLayer->addChild(this->_player2, BaseGameLayer::kPlayerLocalZ);
	this->_player2->setAnchorPoint({0, 0});

	// GJBaseGameLayer::createPlayer: player 2 swaps the colours (main = colour 2, secondary = colour 1)
	_player2->applyGameManagerIcons(true);
	// practice: createPlayer (IDA :417941) m_quickCheckpointMode = gv 0068 "Quick-Checkpoints"; PlayerObject::init (:162178)
	// +1675 m_practiceDeathEffect = gv 0100 "Death Effect"
	for (PlayerObject* p : {_player1, _player2})
	{
		p->_quickCheckpointMode = GameManager::getInstance()->getGameVariable("0068");
		p->_practiceDeathEffect = GameManager::getInstance()->getGameVariable("0100");
	}
}

void PlayLayer::addObject(GameObject* obj)
{
	if (!obj) return;
	addToGroups(obj, true);
	addPortalExtras(obj);
	if (obj->_isSlope) obj->determineSlopeDirection();
}

// GJBaseGameLayer::addToGroups (2.2081 0x223f40): the object joins each of its groups - every id of key 57 as written, a
// repeat included (GameObject::loadGroupsFromString keeps them; moveObjects then moves it once per entry)
void PlayLayer::addToGroups(GameObject* obj, bool duplicateTrigger)
{
	(void)duplicateTrigger;   // (GD: a trigger copied in the editor keeps its spawn state; nothing in a level)
	if (!obj) return;
	for (int g : obj->_groups)
	{
		_groups[g]._objects.push_back(obj);
		_groups[g]._objVer++;
	}
}

// GJBaseGameLayer::addToSection (0x226500): files the object in the section of its x (m_outerSectionIndex); OpenDash does it for
// every level object once the level length is known (setupHasCompleted), nothing before that or when already filed.
void PlayLayer::addToSection(GameObject* obj)
{
	if (!obj || obj->_section >= 0 || _sectionObjects.empty() || _loadingObjects) return;
	const int section = sectionForPos(obj->gdSectionX());
	obj->_section = section - 1 < 0 ? 0 : section - 1;
	if ((size_t)obj->_section >= _sectionObjects.size()) _sectionObjects.resize(obj->_section + 1);
	_sectionObjects[obj->_section].push_back(obj);
}

// A linked object PlayLayer::addObject creates beside a level object (orange partner, portal back):
// built like loadLevel's key-1 path and registered in _pObjects + the source's groups.
GameObject* PlayLayer::spawnLinkedObject(GameObject* src, int id, const char* frame)
{
	GameObject* o = GameObject::create(frame, GameObject::getGlowFrame(id));
	if (!o) return nullptr;
	AX_SAFE_RETAIN(o);
	o->setStretchEnabled(false);
	o->setActive(true);
	o->setID(id);
	o->customSetup();
	for (int g : src->_groups)
	{
		_groups[g]._objects.push_back(o);
		_groups[g]._objVer++;
		o->_groups.push_back(g);
	}
	o->_mainColorChannel = src->_mainColorChannel;
	o->_secColorChannel = src->_secColorChannel;
	o->_ignoreEnter = src->_ignoreEnter;
	o->_ignoreFade = src->_ignoreFade;
	o->_enterChannel = src->_enterChannel;
	o->_noEffects = src->_noEffects;
	o->_uniqueID = _pObjects.size();
	_pObjects.push_back(o);
	return o;
}

// GJBaseGameLayer::addGuideArt (:432889) unless key 135: portal guide (not gv 0129) "front" -> "extra" (z 100) at centre + (17, 0)
// ((19, 0) for 10/11/2926), "extra_2" (z 101) 2 (1.5) left of it; orb guide (gv 0130) "_extra_001" at the centre, z 100. updateGuideArt not ported.
int PlayLayer::addGuideArt(GameObject* obj)
{
	if (obj->_isHide) return 0;
	const int id = obj->getID();
	const char* base = nullptr;   // ObjectToolbox::intKeyToFrame without "_001.png"
	switch (id)
	{
	case 10: base = "portal_01_front"; break;
	case 11: base = "portal_02_front"; break;
	case 12: base = "portal_03_front"; break;
	case 13: base = "portal_04_front"; break;
	case 47: base = "portal_07_front"; break;
	case 111: base = "portal_10_front"; break;
	case 660: base = "portal_13_front"; break;
	case 745: base = "portal_14_front"; break;
	case 1331: base = "portal_17_front"; break;
	case 1933: base = "portal_18_front"; break;
	case 2926: base = "portal_19_front"; break;
	case 84: base = "gravring_01"; break;
	case 1022: base = "gravJumpRing_01"; break;
	case 1330: base = "dropRing_01"; break;
	case 1333: base = "ring_02"; break;
	default: return 0;
	}
	// GD places the guide at (m_obRect.size * 0.5 + offset): the TEXTURE RECT size, not the content size, so a trimmed
	// frame's guide sits off the content centre by (rect - content) / 2 (addCustomSprites' dx/dy are from the content centre)
	const ax::Size rect = obj->getTextureRect().size, cs = obj->getContentSize();
	const float rdx = (rect.width - cs.width) * 0.5f, rdy = (rect.height - cs.height) * 0.5f;
	auto child = [&](const std::string& frame, float dx, int z, bool upright, int tag = -1) {
		if (!SpriteFrameCache::getInstance()->getSpriteFrameByName(frame)) return;
		nlohmann::json c = {{"texture_name", frame}, {"anchor_x", 0.5}, {"anchor_y", 0.5}, {"flip_x", false},
							{"flip_y", false}, {"dx", dx + rdx}, {"dy", rdy}, {"z", z}, {"rot", upright ? -obj->getRotation() : 0.f},
							{"scale_x", 1.0}, {"scale_y", 1.0}};
		obj->addCustomSprites(nlohmann::json::array({c}), obj, 0);
		if (tag >= 0 && !obj->getChildren().empty()) obj->getChildren().back()->setTag(tag);
	};
	auto gm = GameManager::getInstance();
	std::string b = base;
	const bool orb = id == 84 || id == 1022 || id == 1330 || id == 1333;
	if (orb)
	{
		if (!gm->getGameVariable("0130")) return 0;
		child(b + "_extra_001.png", 0.f, 100, true);
		return 1;
	}
	if (gm->getGameVariable("0129")) return 0;
	const bool grav = id == 10 || id == 11 || id == 2926;
	const float off = grav ? 19.f : 17.f;
	const std::string stem = b.substr(0, b.size() - 5);   // "portal_04_"
	child(stem + "extra_001.png", off, 100, false, 91);   // setTag(91): playShineEffect's portal_extra_shine host
	child(stem + "extra_2_001.png", off - (grav ? 1.5f : 2.f), 101, true);
	return 1;
}

// PlayLayer::addObject (:89924, :90064): a blue teleport portal (747) creates its orange partner 749; every portal unless
// hidden (key 135) gets its BACK half, a decoration (id 38) at z layer 4 (B1, behind the players), z order portal - 100.
void PlayLayer::addPortalExtras(GameObject* obj)
{
	const int id = obj->getID();
	// (PlayLayer::addObject 2.2081 0x3add70: LevelEditorLayer's objects never go through it: no back half, no guide art, no
	// rod split. The orange teleport half below is the exception: the editor shows it too.)
	if (_isEditor && id != 747) return;
	// addObject :90319: a rod (15/16/17) gets its ball, object 37 ("rod_ball_%02d", 1..3 random per PlayLayer) at
	// (w/2, h + 10) with the rod's groups but NOT its scale; music pulse (+824, audioScale - ringMusicFactor)
	if (id >= 15 && id <= 17)
	{
		if (!_ballFrame) _ballFrame = (int)(std::round((float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f * 2.f) + 1.f);
		const std::string frame = fmt::format("rod_ball_{:02d}_001", std::clamp(_ballFrame, 1, 3));
		if (GameObject* b = spawnLinkedObject(obj, 37, frame.c_str()))
		{
			const ax::Size cs = obj->getTextureRect().size;   // texture rect size (CCSprite +0x1b0), not the content size
			const ax::Vec2 p = PointApplyTransform(ax::Vec2(cs.width * 0.5f, cs.height + 10.f), obj->getNodeToParentTransform());
			b->setGameObjectType(kGameObjectTypeDecoration);
			b->setPosition(p);
			// GameObject::customSetup id 37 (:180262): default main colour 1005, z layer 3, z order 10; addObject hands it the
			// rod's channel only when that is not the default 1004 (:90327)
			b->_mainColorChannel = (obj->_mainColorChannel != 1004 && obj->_mainColorChannel != 0) ? obj->_mainColorChannel : 1005;   // 0 = "default" in key 21
			b->_zLayer = 3;
			b->_zOrder = 10;
			b->setStartPosition(p);
			b->setStartScaleX(1.f);
			b->setStartScaleY(1.f);
			b->_startRotation = 0.f;
		}
		// then setDefaultMainColorMode(rod, 0) (:90330; :171218 zeroes m_colorID too): the rod itself is
		// always colour mode 0 = white, whatever its key 21 - its channel went to the ball
		obj->_mainColorChannel = 0;
		obj->_mainColor = nullptr;
		return;
	}
	if (id == 747)
	{
		const float rot = AX_DEGREES_TO_RADIANS(obj->getRotation());
		const float xOff = -std::fabs(-10.f * obj->getScaleX() * std::cos(rot));
		if (GameObject* o = spawnLinkedObject(obj, 749, "portal_16_front_001"))
		{
			o->setPosition(obj->getPosition() + ax::Vec2(xOff, obj->coldc()._teleportYOffset));
			// PlayLayer::addObject (2.2081 :398713) copies the blue's scale, but only objectFromVector saves the start scale that
			// resetObject restores, so the orange is 1 x 1 from the level start; only the flip survives (setFlipX(!blue.isFlipX))
			o->setScaleX(obj->getScaleX() < 0.f ? 1.f : -1.f);
			o->setScaleY(1.f);
			o->setRotation(obj->getRotation());
			o->_zOrder = obj->_hasCustomZOrder ? obj->_zOrder : o->_zOrder;
			o->_hasCustomZOrder = obj->_hasCustomZOrder;
			o->_zLayer = obj->_zLayer;
			o->_isHide = obj->_isHide;
			o->setStartPosition(o->getPosition());
			o->setStartScaleX(o->getScaleX());
			o->setStartScaleY(o->getScaleY());
			o->_startRotation = o->getRotation();
			obj->cold()._orangePortal = o;
			addPortalExtras(o);
		}
	}
	const int guide = addGuideArt(obj);
	const char* back = nullptr;
	switch (id)
	{
	case 10: back = "portal_01_back_001"; break;
	case 11: back = "portal_02_back_001"; break;
	case 12: back = "portal_03_back_001"; break;
	case 13: back = "portal_04_back_001"; break;
	case 45: back = "portal_05_back_001"; break;
	case 46: back = "portal_06_back_001"; break;
	case 47: back = "portal_07_back_001"; break;
	case 99: back = "portal_08_back_001"; break;
	case 101: back = "portal_09_back_001"; break;
	case 111: back = "portal_10_back_001"; break;
	case 286: back = "portal_11_back_001"; break;
	case 287: back = "portal_12_back_001"; break;
	case 660: back = "portal_13_back_001"; break;
	case 745: back = "portal_14_back_001"; break;
	case 747: case 2902: back = "portal_15_back_001"; break;
	case 749: case 2064: back = "portal_16_back_001"; break;
	case 1331: back = "portal_17_back_001"; break;
	case 1933: back = "portal_18_back_001"; break;
	case 2926: back = "portal_19_back_001"; break;
	default: return;
	}
	if (obj->_isHide) return;
	if (GameObject* b = spawnLinkedObject(obj, 38, back))
	{
		b->setGameObjectType(kGameObjectTypeDecoration);
		b->setPosition(obj->getPosition());
		b->setScaleX(obj->getScaleX());
		b->setScaleY(obj->getScaleY());
		b->setRotation(obj->getRotation());
		b->_zLayer = 4;
		b->_zOrder = obj->_zOrder - 100 + guide;   // getObjectZOrder(portal) - 100 + addGuideArt's result (:90150)
		// +908 on the back AND the portal (:90144) -> getParentMode 1: GameSheet02's batches (the back's layer 4 = the z -5
		// batch, behind the players)
		b->_gdParentMode = 1;
		obj->_gdParentMode = 1;
		b->setStartPosition(b->getPosition());
		b->setStartScaleX(b->getScaleX());
		b->setStartScaleY(b->getScaleY());
		b->_startRotation = b->getRotation();
	}
	if (!obj->_hasCustomZOrder) obj->_zOrder = 12 + guide;   // :90176
}

void PlayLayer::clearInstance()
{
	if (s_current == this) s_current = nullptr;
	if (_instance == this) _instance = nullptr;
	auto gm = GameManager::getInstance();
	if (gm->m_gameLayer == this) gm->m_gameLayer = nullptr;
}

// this layer is the one being played or edited: GD's GameManager m_gameLayer and m_playLayer / m_levelEditorLayer (the
// editor is a PlayLayer here), plus OpenDash's own getInstance / BaseGameLayer::_instance
void PlayLayer::setInstance()
{
	s_current = this;
	_instance = this;
	auto gm = GameManager::getInstance();
	gm->m_gameLayer = this;
	if (auto editor = dynamic_cast<LevelEditorLayer*>(this))
		gm->m_levelEditorLayer = editor;
	else
		gm->m_playLayer = this;
}

void PlayLayer::clearGameManagerLayers() {
	auto gm = GameManager::getInstance();
	if (gm->m_playLayer == this) gm->m_playLayer = nullptr;
	if (static_cast<void*>(gm->m_levelEditorLayer) == static_cast<void*>(this)) gm->m_levelEditorLayer = nullptr;
	if (gm->m_gameLayer == this) gm->m_gameLayer = nullptr;
}

// The replay harness, captures and benches build the level at once (their timing starts at init); a player's entry
// builds it over frames like GD (PlayLayer::init's dontCreateObjects)
static bool syncLoadRequested()
{
	static const bool s_syncLoad = odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE") ||
		odGetenv("OPENDASH_CAPTURE_DIR") || odGetenv("OPENDASH_LEVEL") || odGetenv("OPENDASH_K1EXPORT");
	return s_syncLoad;
}

// PlayLayer::init (2.2081 0x3a5b00): useReplay = GD's own replay playback (false from every OpenDash caller);
// dontCreateObjects: the objects are created over the next frames (processCreateObjectsFromSetup), not inside init
bool PlayLayer::init(GJGameLevel* level, bool useReplay, bool dontCreateObjects)
{
	_useReplay = useReplay;
	// GameManager +0x2ba: only LevelEditorLayer::init sets it (before this); a level's objects are not editor objects
	if (!_isEditor) GameManager::getInstance()->m_editorEnabled = false;
	scenetime::installFrameHook();
	scenetime::Scope _sceneTime("PlayLayer::init");
	if (!BaseGameLayer::init())
		return false;
	resetEnterCodes();
	
	// the replay harness builds a bare level: give a main level (1-22) the fields LevelTools::getLevel sets -
	// level type 1 (the forced 2.2 changes of level 22) and the timestamp the percentage is measured by
	if (level && level->_levelName == "Replay" && level->_levelID >= 1 && level->_levelID <= 22)
		if (GJGameLevel* m = LevelTools::getLevel(level->_levelID, true))
		{
			level->_levelType = m->_levelType;
			level->_timestamp = m->_timestamp;
		}
	setLevel(level);
	gdResetCamera();   // the GD camera slots (zoom 1, gameplay offset 75, ...) before anything steps the camera
	// PlayLayer::init (IDA :106909-106917): GameManager +670 = (level LDM && Extra LDM gv 0136) || Low Detail (+669),
	// before the objects are created (their glow reads it)
	{
		auto gm = GameManager::getInstance();
		gm->_lowDetailEffective = (level && level->_lowDetailModeToggled && gm->getGameVariable("0136")) || gm->_performanceMode;
	}
	// GD seeds its fast_rand from the clock (random / advanced random / spawn variance); a replay is fixed
	_rngState = (odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE")) ? 1u : (uint32_t)std::time(nullptr);
	// replaying a recorded solution: the game's fast_rand state at the level start, from its dump ("RNG <seed>" in
	// <OPENDASH_REPLAY_DIR>/<id>.gdlvl), so random / advanced random triggers roll as they did live
	if (const char* dir = odGetenv("OPENDASH_REPLAY_DIR"); dir && level && (odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE")))
	{
		std::ifstream gl(fmt::format("{}/{}.gdlvl", dir, level->_levelID));
		std::string line;
		while (gl && std::getline(gl, line))
			if (line.rfind("RNG ", 0) == 0) { _rngState = (uint32_t)std::stoul(line.substr(4)); break; }
	}
	_rngFixed = odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE");
	// the visual-only particle generator restarts per level under the harness: frames before the level (loading, scene
	// entry, an earlier queued level) must not shift its sequence
	if (odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE"))
	{
		GDParticleSystem::seedRandom(1ull);
		GameToolbox::reseedRandom(1u);
		GameToolbox::csrand(1u);   // (the per-thread CRT rand(): visual-only rolls - shader time, animation picks)
	}
	// tools/visual_compare.py: the reset seed real GD drew for the captured attempt (<OPENDASH_CAPTURE_DIR>/<id>/rng.txt);
	// GD's resetLevel seeds fast_rand with it (2.2081 :403896), so every reset of the replay reseeds with it
	if (const char* cd = odGetenv("OPENDASH_CAPTURE_DIR"); cd && level)
	{
		std::ifstream rf(fmt::format("{}/{}/rng.txt", cd, level->_levelID));
		unsigned long long seed = 0;
		if (rf >> seed) { _resetSeed = (uint32_t)seed; _resetSeedKnown = true; }
	}
	if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << "PlayLayer::init id " << (level ? level->_levelID : -1) << '\n'; }

	// PlayLayer::init -> prepareMusic (:93587) loads the song during init, so GD never starts a level before its song can
	// play. axmol loads it asynchronously: preload it now; stepStartDelay holds the start until it is ready (not under the harness).
	if (level && !_replay.active && !odGetenv("OPENDASH_CAPTURE_DIR"))
	{
		const std::string song = level->getAudioPath();
		if (!song.empty())
		{
			auto loaded = std::make_shared<bool>(false);
			_songLoaded = loaded;
			scenetime::mark("song preload {");
			AudioEngine::preload(song, [loaded](bool ok) { *loaded = true; scenetime::mark(fmt::format("}} song preload done ({})", ok)); });
		}
	}

	_effectManager = EffectManager::create();
	this->addWorldChild(_effectManager);

	setInstance();

	// the hitbox overlay (debug window "Hitboxes"): the outer bounds it draws carry a +15 offset, which its position takes off
	dn = ax::DrawNode::create();
	dn->setPosition({-15, -15});
	addWorldChild(dn, 99999);

	initBatchNodes();
	// GJBaseGameLayer::setupLayers (:434835): the pixel-art sheet is sampled NEAREST (setAliasTexParameters); looked up
	// through a frame since the plist registered the sheet under its resolved -uhd path
	if (auto* f = SpriteFrameCache::getInstance()->getSpriteFrameByName("pixelitem_001_001.png"))
		if (auto* px = f->getTexture()) px->setAliasTexParameters();

	createPlayer();
	toggleMusicInPractice();

	// glitterEffect.plist: RELATIVE, object layer z 0, posVar (W/1.8, H/2), stopped; start colour =
	// player 1's fireColor1, end (0,0,0,1) (resetLevel colour setup :106251-106262)
	_hoverNode = Node::create();
	_hoverNode->setVisible(false);
	addWorldChild(_hoverNode);
	_hoverNode->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(0.6f, Vec2(0.f, -3.f)), 1.5f),
																 EaseInOut::create(MoveBy::create(0.6f, Vec2(0.f, 3.f)), 1.5f), nullptr)));
	_glitter = ParticleSystemQuad::create("glitterEffect.plist");
	if (_glitter)
	{
		auto ws = Director::getInstance()->getVisibleSize();
		_glitter->setPositionType(ParticleSystem::PositionType::RELATIVE);
		_objectLayer->addChild(_glitter, BaseGameLayer::kTrailLocalZ);
		_glitter->setPosVar(Vec2(ws.width / 1.8f, ws.height * 0.5f));
		_glitter->stopSystem();
		const ax::Color32 c1 = _player1->fireColor1();
		_glitter->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		_glitter->setEndColor({0.f, 0.f, 0.f, 1.f});
	}
	// "Attempt 1" label: bigFont, object layer z 1400 (above every level layer). PlayLayer::setupHasCompleted only - a
	// LevelEditorLayer (edit view or playtest) has none
	if (!_isEditor) _attemptLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Attempt 1");
	_doNot = GameManager::getInstance()->getGameVariable("0095");
	if (_doNot && _attemptLabel) _attemptLabel->setScaleY(-1.f);   // setupHasCompleted :106301-106302
	// (PlayLayer init :106300: object layer z 1400 - inside shader layer 15's range, so GD's shaders reach it)
	if (_attemptLabel) _objectLayer->addChild(_attemptLabel, BaseGameLayer::packGdZ(1400, 0, 0));

	std::string levelStr = level->_levelString;
	bool deferLoad = false;   // the objects are created over the next frames (see below)

	// diagnostic: load a raw (already-decompressed) level string from a file
	if (const char* lf = odGetenv("OPENDASH_LEVELFILE"))
	{
		std::string fromFile = FileUtils::getInstance()->getStringFromFile(lf);
		if (!fromFile.empty()) levelStr = fromFile;
	}
	if (!replayQueue().empty() && odGetenv("OPENDASH_REPLAY_RAW"))
	{
		std::string raw = replayPath("OPENDASH_REPLAY_DIR", level->_levelID, "-raw.txt");
		std::string fromFile = FileUtils::getInstance()->isFileExist(raw) ? FileUtils::getInstance()->getStringFromFile(raw) : "";
		if (!fromFile.empty()) levelStr = fromFile;
	}

	if (levelStr.empty())
	{
		if (const char* so = odGetenv("OPENDASH_SMOKE_OUT"))
		{
			const std::string mainLevels = FileUtils::getInstance()->getStringFromFile("Custom/mainLevels.json");
			std::ofstream os(so, std::ios::app);
			os << "mainLevels.json " << mainLevels.size() << " bytes at '" << FileUtils::getInstance()->fullPathForFilename("Custom/mainLevels.json")
			   << "' default root '" << FileUtils::getInstance()->getDefaultResourceRootPath() << "'" << std::endl;
			for (const auto& sp : FileUtils::getInstance()->getSearchPaths()) os << "  search path '" << sp << "'" << std::endl;
		}
		levelStr = LocalLevelManager::sharedState()->getMainLevelString(level->_levelID);
	}

	{
		scenetime::Scope _st("load level");
		if (!levelStr.empty()) {
			// GD's own main-level strings start with padding ("    H4sI..."): trimmed before decompressing
			const size_t first = levelStr.find_first_not_of(" \t\r\n");
			const size_t last = levelStr.find_last_not_of(" \t\r\n");
			levelStr = first == std::string::npos ? std::string() : levelStr.substr(first, last - first + 1);
			if (!levelStr.empty() && levelStr.at(0) != 'k') levelStr = GJGameLevel::decompressLvlStr(levelStr);
			_loadStr = std::move(levelStr);
			{ scenetime::Scope _st("loadLevelBegin"); loadLevelBegin(_loadStr); }
			if (std::string why; loadWouldRunOut(why)) abandonLoad(why);
			if (!dontCreateObjects || _loadAbandoned)
			{
				scenetime::Scope _st("loadLevelObjects (all)");
				try { loadLevelObjects(_loadObjData.size()); }
				catch (const std::bad_alloc&) { abandonLoad("This level needs more memory than this device has free."); }
				loadLevelEnd();
			}
			else
				deferLoad = true;
		}
	}

	if (deferLoad)
	{
		// processCreateObjectsFromSetup (2.2081 0x3ad0f0): objects created over the entry fade, ceil(N / min(100,
		// round(N / 1000) + 10)) a frame, then createObjectsFromSetupFinished; the layer stays hidden until done.
		_loadingObjects = true;
		setVisible(false);
		const size_t n = _loadObjData.size();
		const float div = std::min(100.f, std::round(static_cast<float>(n / 1000)) + 10.f);
		const size_t chunk = std::max<size_t>(1, static_cast<size_t>(std::ceil(static_cast<float>(n) / div)));
		schedule([this, chunk](float) {
			{
				scenetime::Scope _st(fmt::format("loadLevelObjects chunk {} at {}", chunk, _loadNext));
				try { loadLevelObjects(chunk); }
				catch (const std::bad_alloc&) { abandonLoad("This level needs more memory than this device has free."); }
			}
			if (_loadNext < _loadObjData.size())
				return;
			unschedule("od_load_objects");
			scenetime::Scope _st("loadLevelEnd + finishInit");
			loadLevelEnd();
			_loadStr.clear();
			_loadStr.shrink_to_fit();
			finishInit();
			_loadingObjects = false;
			setVisible(true);
		}, "od_load_objects");
		return true;
	}
	finishInit();
	return true;
}

// the rest of PlayLayer::init, once every object exists (GD: createObjectsFromSetupFinished -> setupHasCompleted)
void PlayLayer::finishInit()
{
	scenetime::mark("finishInit");
	flushLevelTeardown();   // (a quit level still being freed: done before this one runs)
	GJGameLevel* level = getLevel();
	// setupHasCompleted (2.2091 0x504a40-0x504a5e): updateLayerCapacity(m_level->m_capacityString), before any object
	// joins a batch (objects stream into _objectLayer from updateVisibility)
	if (level) updateLayerCapacity(level->_capacityString);
	preloadArtTextures();
	// (object sleeping: room for a record per level object up front)
	_hot.reserve(levelObjects().size() + levelObjects().size() / 8 + 4096);
	const auto winSize = Director::getInstance()->getVisibleSize();
	// the grounds' node (z 100, above the object layer), moved with the camera shake by updateCamera
	cameraFollow = ax::Node::create();
	addWorldChild(cameraFollow, 100);
	createGroundLayer(_groundID, _lineType);
	_gradScreenBelow = ax::Node::create();
	this->addWorldChild(_gradScreenBelow, -50);
	_gravityFxLayer = ax::Node::create();
	this->addWorldChild(_gravityFxLayer, 1);   // (above _objectLayer at 0, below cameraFollow's ground at 100)
	_levelMgID = _mgID;
	_levelGroundID = _groundID;   // the 3030 Change Ground trigger resets to this on respawn (resetArtState)
	createMiddleground(_mgID);

	// GJBaseGameLayer::createBackground (2.2091 0x3119b0): game_bg_NN_001, the id clamped to 1..59
	const int bgId = std::clamp(_bgID, 1, 59);
	m_pBG = Sprite::create(GameToolbox::getTextureString(fmt::format("game_bg_{:02}_001.png", bgId)));
	m_pBG->setStretchEnabled(false);
	_levelBgID = bgId;
	swapBackground(bgId);
	m_pBG->setScale(bgScale());
	m_pBG->setPosition(1024.f * 5 * 0.5f * bgScale(), 0.f);   // GD position (0, 0) (see _bgScreenPos)
	addWorldChild(m_pBG, -100);
	if (auto bg = _colorChannels.find(1000); bg != _colorChannels.end())
		m_pBG->setColor(bg->second.shown());
	m_pBG->setOpacity(255);
	_bottomGround->update(0.f);

	scenetime::mark("finishInit: scene pieces done");
	if (_pObjects.size() != 0)
	{
		// PlayLayer::addObject (2.2091 0x50c690): m_realLevelLength (+10672, 0 from init) is the furthest start x of the
		// added objects; the rod balls (id 37) addObject spawns are not level objects and do not count
		m_lastObjXPos = 0.f;
		for (GameObject* object : _pObjects)
			if (object->getID() != 37)
				m_lastObjXPos = std::max(m_lastObjXPos, object->getPositionX());
		createEndPortal();

		// updateMaxGameplayY (:430608): ceiling 2790, or with shouldUseYSection (kA22 || kA37) the highest object's
		// y (floor 1200) + 90 + 300 (which object array GD scans is not pinned down: every level object here)
		_maxGameplayY = 2790.f;
		if (_levelSettings.platformer || _levelSettings.dynamicHeight)
		{
			float top = 1200.f;
			for (GameObject* o : _pObjects)
				if (o && o->getPositionY() > top) top = o->getPositionY();
			_maxGameplayY = top + 90.f + 300.f;
		}

		// a section list for every 100 units up to the level's end (an object past it grows the list below)
		_sectionObjects.resize(_sectionObjects.size() + static_cast<size_t>(sectionForPos(m_lastObjXPos)));

		_collisionBlocks.clear();
		_channelAxis.clear();
		for (GameObject* object : _pObjects)
			if (object->getID() == 2900)
				if (auto* rg = dynamic_cast<EffectGameObject*>(object); rg && rg->pB(171))
				{
					const int c = rg->pI(173);
					if (c < 0 || c > 9999) continue;
					if ((size_t)c >= _channelAxis.size()) _channelAxis.resize(c + 1, {false, false});
					const int mv = rg->pI(166), gr = rg->pI(167);
					_channelAxis[c] = {mv == 3 || mv == 4, gr == 2 || gr == 3};
				}
		scenetime::mark("sections sized");
		buildChannelTriggers();
		generateSpawnRemap();   // (GD: updateSpecialGroupData 0x20df30, at load)
		_extendedObjects.clear();
		auto additiveChannel = [&](int channel) {
			const auto it = _colorChannels.find(channel);
			return it != _colorChannels.end() && it->second._blending;
		};
		for (GameObject* object : _pObjects)
		{
			if (object->getID() == 1816) _collisionBlocks[object->_itemID].push_back(object);   // collision blocks by id (key 80)
			// addToSection 0x226500: a key-511 object that is neither a collision block (1816, own lists) nor of type 7
			// goes to the extended list, in load order
			object->_inExtendedList = object->_extendedCollision && object->getID() != 1816 &&
									  object->getGameObjectType() != kGameObjectTypeDecoration;
			if (object->_inExtendedList)
				_extendedObjects.push_back(object);
			int section = sectionForPos(object->gdSectionX());
			object->_section = section - 1 < 0 ? 0 : section - 1;  // needed so MOVE re-bucketing doesn't index _sectionObjects[-1]
			// a rod ball (excluded from the level length) can sit past the last section
			if ((size_t)object->_section >= _sectionObjects.size()) _sectionObjects.resize(object->_section + 1);
			_sectionObjects[object->_section].push_back(object);

			// an additive channel draws with {SRC_ALPHA, ONE} (:434866+): the main colour on the object's own sprite, the
			// detail colour on its child sprites
			if (additiveChannel(object->_mainColorChannel)) object->setBlendFunc(ax::BlendFunc::ADDITIVE);
			if (additiveChannel(object->_secColorChannel))
				for (ax::Sprite* child : object->_childSprites) child->setBlendFunc(ax::BlendFunc::ADDITIVE);
			object->setCascadeOpacityEnabled(false);   // (each part takes its own opacity)
			object->update();
		}
		scenetime::mark("objects filed + update()");
		refreshExtendedOrder(true);
		scenetime::mark("refreshExtendedOrder done");

		// updateSpecialGroupData (2.2081 0x20df30) opens with optimizeMoveGroups
		optimizeMoveGroups(_pObjects);
		scenetime::mark("optimizeMoveGroups done");
		// setupHasCompleted -> updateSpecialGroupData (:467060) -> positionUIObjects (:444377), ONCE per level session: 3613 UI
		// Settings triggers lay their target groups out in screen space and those objects leave the section walk for good.
		positionUIObjects();
		// updateSpecialGroupData :467060-467063: positionUIObjects then generateVisibilityGroups (the 3662 links)
		generateVisibilityGroups();
		scenetime::mark("visibility groups done");
	}

	m_pHudLayer = UILayer::create();
	_musicMuted = GameManager::getInstance()->_bgVolume <= 0.f;   // setupHasCompleted :106283
	// the level's sound effects (SFX triggers 3602, key 392) that this install does not have: fetch them now, during the
	// start delay, as GD downloads a level's SFX before playing it (MusicDownloadManager::downloadSFX)
	{
		std::set<int> sfx;
		for (GameObject* o : _pObjects)
			if (o && o->getID() == 3602)
				if (auto* t = dynamic_cast<EffectGameObject*>(o); t && t->pI(392) > 0) sfx.insert(t->pI(392));
		for (int id : sfx) MusicDownloadManager::getInstance()->downloadSFX(id);
#ifdef __EMSCRIPTEN__
		// anything of the level set (portal / coin particles, sounds, end screen) still missing, e.g. a level opened
		// from the editor: Module.odPrefetchLevel
		GameToolbox::webPrefetchLevel();
		// the web build fetches files when first read, and a read in the middle of an attempt is a visible stall: what
		// the triggers will load is fetched now, during the same delay (playSFX, swapBackground 3029, swapGround 3030)
		for (int id : sfx) GameToolbox::webPrefetch(fmt::format("sfx/s{}.ogg", id));
		for (GameObject* o : _pObjects)
		{
			if (!o || (o->getID() != 3029 && o->getID() != 3030)) continue;
			auto* t = dynamic_cast<EffectGameObject*>(o);
			if (!t || t->pI(533) <= 0) continue;
			if (o->getID() == 3029)
				GameToolbox::webPrefetch(GameToolbox::getTextureString(fmt::format("game_bg_{:02}_001.png", std::min(t->pI(533), 59))));
			else
			{
				GameToolbox::webPrefetch(GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_001.png", t->pI(533))));
				GameToolbox::webPrefetch(GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_2_001.png", t->pI(533))));
			}
		}
#endif
	}
	// setupHasCompleted :106269 (PC 0x3a6bec): metering for a custom song or audio track >= 20, else the AudioEffectsLayer
	// timetable of the track. FMOD meter state starts at 0.1 / 0 here only.
	_useMetering = getLevel()->_songID != 0 || getLevel()->_officialSongID >= 20;
	_meterOut = 0.1f; _meterPeak = 0.f; _meterCount = 0; _meterAcc = 0.f;
	if (!_useMetering) loadAudioEffectsTimeline();
	else if (const std::string song = getLevel()->getAudioPath(); !song.empty())
	{
		// decode during the 1 s start delay; joined before the first attempt's music starts
		const std::string full = FileUtils::getInstance()->fullPathForFilename(song);
		_audioEnvThread = OdThread([this, full] { decodeAudioEnvelope(full); });
	}

	// setupHasCompleted :106319-106340: slidergroove2 (z 10) at (W/2, H - 8), REPEAT-wrapped sliderBar2 in player colour 1 at (2, 4),
	// percentage label (bigFont 0.5, z 15) anchored left at (W/2 + 110, H - 8). Screen space -> the HUD.
	_progressGroove = Sprite::create(GameToolbox::getTextureString("slidergroove2.png"));
	m_pHudLayer->addChild(_progressGroove, 10);
	_progressFill = Sprite::create(GameToolbox::getTextureString("sliderBar2.png"));
	_progressWidth = _progressGroove->getContentSize().width - 4.f;
	_progressHeight = 8.f;
	_progressFill->getTexture()->setTexParameters({.minFilter = ax::rhi::SamplerFilter::LINEAR,
												   .magFilter = ax::rhi::SamplerFilter::LINEAR,
												   .sAddressMode = ax::rhi::SamplerAddressMode::REPEAT,
												   .tAddressMode = ax::rhi::SamplerAddressMode::REPEAT});
	_progressFill->setColor(_player1->getMainColor());
	_progressGroove->addChild(_progressFill, -1);
	_progressFill->setAnchorPoint({0.f, 0.f});
	_progressFill->setPosition({2.f, 4.f});
	_progressGroove->setPosition({winSize.width * 0.5f, winSize.height - 8.f});

	m_pPercentage = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "100%");
	m_pPercentage->setScale(0.5f);
	m_pHudLayer->addChild(m_pPercentage, 15);
	m_pPercentage->setPosition({winSize.width * 0.5f + 110.f, winSize.height - 8.f});
	m_pPercentage->setAnchorPoint({0.f, 0.5f});
	_decimalPercent = GameManager::getInstance()->getGameVariable("0126");
	updateProgressbar();
	toggleProgressbar();

	// the info label: chatFont, z 1000, anchored top-left at (5, H - 10), opacity 150, scale 0.5
	_infoLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
	m_pHudLayer->addChild(_infoLabel, 1000);
	_infoLabel->setAnchorPoint({0.f, 1.f});
	_infoLabel->setPosition({5.f, winSize.height - 10.f});
	_infoLabel->setOpacity(150);
	_infoLabel->setScale(0.5f);
	toggleInfoLabel();

	this->addWorldChild(m_pHudLayer, 1000);

	// ShaderLayer::init (:661569) + PC setupShader (0x481da0): the GL frame, a clock starting at 10000-10100 s
	{
		auto* view = Director::getInstance()->getRenderView();
		const ax::Size frame = view ? view->getFrameSize() : winSize;
		_shader.setupShader(frame, winSize);
		_shader.init((float)((float)GameToolbox::crand() / ((float)32767 + 1.f) * 100.f) + 10000.f);
		_shaderRender.init(frame, winSize);
	}

	scenetime::mark("HUD done");
	// (resetLevel below takes every object out of the layer again: on a giant level filling the view for it costs seconds and
	// gigabytes; the first frame fills it)
	if (!_giantLevel)
	{
		updateVisibility();
		scenetime::mark("first updateVisibility done");
		updateVisibility();
		scenetime::mark("second updateVisibility done");
	}

	// setupHasCompleted (:106470): startGame runs from a 1 s action, BEFORE that frame's update. Stepped at the top of
	// update(): an action would be wiped by resetLevel's removeAllActions, a scheduler timer fires after the update.
	_startDelayActive = true;
	_startDelayFirst = true;
	_startDelayElapsed = 0.f;

	// solution replay harness: OPENDASH_REPLAY = toggle list ("305,306,..." or @file / a file path;
	// anything after '/' or '|' — player 2 / platformer directions — is ignored).
	std::string queueToggles, queueTrace;
	if (!replayQueue().empty())
	{
		queueToggles = "@" + replayPath("OPENDASH_REPLAY_DIR", level->_levelID, "-solution.txt");
		if (const char* tf = odGetenv("OPENDASH_REPLAY_TRACE"))
		{
			queueTrace = tf;
			size_t at = queueTrace.find("{id}");
			if (at != std::string::npos) queueTrace.replace(at, 4, std::to_string(level->_levelID));
		}
	}
	const char* rp = !queueToggles.empty() ? queueToggles.c_str() : odGetenv("OPENDASH_REPLAY");
	if (rp)
	{
		std::string src = rp;
		if (!src.empty() && src[0] == '@') src = src.substr(1);
		if (src.find(',') == std::string::npos && FileUtils::getInstance()->isFileExist(src))
			src = FileUtils::getInstance()->getStringFromFile(src);
		// the directions after the bars (sim::parseToggles): `|f:d,...` player 1's, a second `|...` player 2's
		{
			const size_t bar = src.find('|');
			if (bar != std::string::npos)
			{
				std::vector<ReplayState::DirChange>* dst = &_replay.dirs;
				long long value = -1, frameOfPair = -1;
				for (size_t i = bar + 1; i <= src.size(); ++i)
				{
					const char c = i < src.size() ? src[i] : ',';
					if (c >= '0' && c <= '9') { value = (value < 0 ? 0 : value * 10) + (c - '0'); continue; }
					if (c == ':') { frameOfPair = value; value = -1; continue; }
					if (value >= 0 && frameOfPair >= 0) dst->push_back({(int)frameOfPair, (int)value});
					value = -1;
					frameOfPair = -1;
					if (c == '|') dst = &_replay.dirs2;
				}
			}
		}
		src = src.substr(0, src.find_first_of("/|"));
		int v = 0;
		bool inNum = false;
		for (char c : src)
		{
			if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); inNum = true; }
			else if (inNum) { _replay.toggles.push_back(v); v = 0; inNum = false; }
		}
		if (inNum) _replay.toggles.push_back(v);
		_replay.active = true;
		if (const char* sp = odGetenv("OPENDASH_REPLAY_SPEED")) _replay.speed = std::max(1, atoi(sp));
		if (!queueTrace.empty()) _replay.tracePath = queueTrace;
		else if (const char* tf = odGetenv("OPENDASH_REPLAY_TRACE")) _replay.tracePath = tf;
		if (!_replay.tracePath.empty()) _replay.trace = new std::ofstream(_replay.tracePath, std::ios::trunc);
		{
			const std::string ap = replayPath("OPENDASH_REPLAY_DIR", level->_levelID, "-attempt.txt");
			if (!ap.empty() && FileUtils::getInstance()->isFileExist(ap))
				_replay.attempt = std::max(1, atoi(FileUtils::getInstance()->getStringFromFile(ap).c_str()));
		}
		// OPENDASH_REPLAY_ATTEMPTS="<id>:<n>,...": each solution's attempt (its dump's "AT" line); wins over
		// <id>-attempt.txt, which in the solution folder is the replay bot's playback-death counter
		if (const char* at = odGetenv("OPENDASH_REPLAY_ATTEMPTS"))
			for (const char* q = at; *q;)
			{
				const int id = atoi(q);
				const char* c = std::strchr(q, ':');
				if (!c) break;
				const int n = atoi(c + 1);
				if (id == level->_levelID && n > 0) _replay.attempt = n;
				const char* nx = std::strchr(c, ',');
				if (!nx) break;
				q = nx + 1;
			}
		noclip = odGetenv("OPENDASH_REPLAY_NOCLIP") != nullptr;   // crash sweeps: run every level end to end
		VisualCapture::beginLevel(this, level->_levelID);
	}

	// setupHasCompleted (:106073): updateCamera(0) + resetLevel at setup, before the start delay (startGame only
	// enables physics + music); last in init so the replay harness is set up (its runs never write the save)
	scenetime::mark("resetLevel");
	resetLevel();
	scenetime::mark("resetLevel done");
	K1Export::dumpLevel(this, level ? level->_levelID : 0);   // OPENDASH_K1EXPORT only

	setGameplayCursor(true);
	_clickBetweenSteps = GameManager::getInstance()->getGameVariable("0177");
	_clickOnSteps = GameManager::getInstance()->getGameVariable("0176");
	// OPENDASH_LATTEST (tools/latency_test.py): injected presses, noclip; OPENDASH_LATTEST_CBF=0/1 forces Click Between Steps
	if (odGetenv("OPENDASH_LATTEST"))
	{
		if (const char* c = odGetenv("OPENDASH_LATTEST_CBF")) _clickBetweenSteps = c[0] == '1';
		noclip = true;
		if (const char* f = odGetenv("OPENDASH_LATTEST_FPS")) Director::getInstance()->setAnimationInterval(1.0f / std::max(1.f, (float)atof(f)));
		ax::latprobe::note(fmt::format("cbf {} vsync {} interval {:.6f}", (int)_clickBetweenSteps, (int)Application::getContextAttrs().vsync,
									   Director::getInstance()->getAnimationInterval()).c_str());
		GameToolbox::startLatencyTest(Director::getInstance()->getRenderView()->getNativeWindow());
	}
	if (_clickBetweenSteps || _clickOnSteps)
		GameToolbox::startInputTimestamps();
	// setupHasCompleted (2.2091 0x505b0d) leaves a level whose sections hold too many objects at once. Not here: such levels
	// stay playable.
	scenetime::mark("finishInit done");
	if (_loadAbandoned)
	{
		// (past the entry's 0.5 s fade: a pop during that transition leaves this scene on screen; the alert over the level page)
		scheduleOnce([this](float) {
			const std::string text = _loadAbandonedWhy;
			Director::getInstance()->getScheduler()->schedule([text](float) {
				AlertLayer::create("Level Too Big", text, "OK", 380.f, nullptr)->show();
			}, Director::getInstance(), 0.f, 0, 0.7f, false, "odLoadAbandoned");
			onQuit();
		}, 0.7f, "odExitAbandonedLevel");
	}
}

// the end screen's "Time" (EndLevelLayer reads _secondsSinceStart): whole seconds since startGame, from a one-second timer
// that stops with the layer. Not GD's: its EndLevelLayer shows (int) of the time summed every substep (GJBaseGameLayer +0x3D8)
void PlayLayer::incrementTime()
{
	schedule([this](float) { ++_secondsSinceStart; }, 1.f, "playlayer_stopwatch");
}

namespace {
	bool   g_benchInit    = false;
	bool   g_parkActive   = false;   // (OPENDASH_PARK: the player is re-parked before the camera follows it - a static camera)
	float  g_parkX = 0.f, g_parkY = 0.f;
	int    g_benchFrames  = 0;
	double g_benchWarmup  = 2.0;   // seconds skipped before measuring (let it scroll into dense content)
	double g_benchElapsed = 0.0;   // measured wall-clock seconds
	std::chrono::steady_clock::time_point g_benchLast;
}

// PlayLayer::startGame (:105444), fired by the setupHasCompleted delay (stepStartDelay).
void PlayLayer::startGame()
{
	{
		incrementTime();
		// replays only: a reset at start (the reference timing is measured from it); GD's startGame (:105444) resets nothing
		if (_replay.active)
		{
			const size_t fxIdx = _audioFxIdx;
			const float fxTime = _audioFxTime;
			// still GD's first attempt: a fresh start (camera x >= 15 clamp, no spawn blink)
			_resetFromStart = true;
			const Vec2 labelPos = _attemptLabel ? _attemptLabel->getPosition() : Vec2(0.f, 0.f);
			--_attempts;   // the same first attempt: its reset-time triggers read 0, as GD's only reset does
			const float preFx = _preStartFxTime;
			resetLevel();
			// re-run the reset-time triggers' effects over the start delay, as GD's update (:469725) steps them before startGame
			if (preFx > 0.f)
			{
				const float savedFx = _effectsDt;
				_effectsDt = preFx;
				stepEffectActions(preFx);
				processColors(true);
				_effectsDt = savedFx;
			}
			_preStartFxTime = 0.f;
			// the attempt-1 label stays where setupHasCompleted (:106455) placed it at the setup reset
			if (_attemptLabel && _attempts == 1)
			{
				_attemptLabel->setString(fmt::format("Attempt {}", _attempts));
				_attemptLabel->setPosition(labelPos);
			}
			_audioFxIdx = fxIdx;
			_audioFxTime = fxTime;
		}
		// PlayLayer::startGame (:105444): setNextDeltaTimeZero (the first physics frame must not
		// inherit the load / song decode time), +10992 = 1, startMusic
		Director::getInstance()->setNextDeltaTimeZero(true);
		_gameStarted = true;
		scenetime::mark(fmt::format("startGame (song wait {:.2f} s)", _songLoadWait));
		startMusic();
		// debug: OPENDASH_GV=0213=1,0166=1 sets game variables for the run
		if (const char* gv = odGetenv("OPENDASH_GV"))
		{
			std::stringstream ss(gv);
			std::string kv;
			while (std::getline(ss, kv, ','))
				if (kv.size() > 5 && kv[4] == '=')
					GameManager::getInstance()->setGameVariable(kv.substr(0, 4).c_str(), kv[5] == '1');
			toggleDebugDraw();
		}
	}
}

namespace ax { extern bool g_axLatencyDrainRequest; extern bool g_axDrawDivideActive; extern bool g_axFrameWillDraw; }   // (axmol Director.cpp)

void PlayLayer::stepStartDelay(float dt)
{
	if (!_startDelayActive) return;
	if (_startDelayFirst) _startDelayFirst = false;
	else
	{
		// (half way through the still start delay - the level's first frames, their texture uploads, are past: the display
		// queue may run empty there unseen; vsync input latency then starts at its minimum)
		if (_startDelayElapsed < 0.5f && _startDelayElapsed + dt >= 0.5f) ax::g_axLatencyDrainRequest = true;
		_startDelayElapsed += dt;
	}
	if (_startDelayElapsed < 1.f) return;
	// (the song is still loading - see init; never more than 15 s)
	_waitingForSong = _songLoaded && !*_songLoaded && _songLoadWait < 15.f;
	if (_waitingForSong)
	{
		_songLoadWait += dt;
		return;
	}
	_startDelayActive = false;
	startGame();
}

// OPENDASH_PERFLOG=<file>: per-frame wall time, level-update time and object-layer child count, plus a summary at the replay result.
extern std::size_t g_axUniformPeak;
extern unsigned long long g_axUniformOverflows;
extern double g_axGpuMsSum, g_axFenceWaitMsSum, g_axPresentMsSum, g_axDrainMsSum, g_axSubmitMsSum, g_axAcquireMsSum, g_axWorkerFenceMsSum;   // axmol rhi/vulkan (AX_VK_GPUTIME=1)
extern unsigned long long g_axGpuFrames, g_axScreenPasses, g_axOffscreenPasses, g_axMergedPasses;
namespace ax { extern int (*g_axOdTickProbe)(); void odFrameTlDump(); }
namespace ax { extern double g_axPhaseMs[4]; extern double g_axPhaseMs2[4]; extern bool g_axPhaseTiming; extern double g_axRenderQueueMs; }   // axmol Director::drawScene phases
namespace ax { extern double g_axRtJoinWaitMs; extern uint64_t g_axRtJoins, g_axRtDeepJobs, g_axRtShallowJobs, g_axRtFallbacks; }   // (axmol Director: the render thread's joins)
using ax::g_axPhaseMs;
using ax::g_axPhaseTiming;
extern uint64_t g_odMovedObjects, g_odSectionMoves, g_odDbg[8], g_odTurnStat[4];
extern double g_odMoveMs[8];
extern double g_odMvMs[16];
extern uint64_t g_odMvN[48];
extern uint64_t g_odBreak[8];   // BaseGameLayer::gdMoveObject
static uint64_t s_trigWhy[16] = {};   // (perf log: a trigger's first failing sleep condition, t-codes)
std::atomic<uint64_t> g_odCpuMoveWhy[8] = {};   // (perf log: moved-only sleepers the GPU pose did not take, by reason)
namespace perf
{
	struct Frame { double total, logic; int children; float x; double tick = 0, vis = 0, visit = 0, wpar = 0, wser = 0, vpre = 0, gpu = 0, pd = 0, bld = 0, iss = 0, nb = 0, rq = 0; unsigned dirFrame = 0; double bf = 0, rend = 0, endf = 0, poll = 0, sched = 0, stick = 0, pres = 0, drain = 0, acq = 0;
		// (the object layer's change counters over the frame: structure notices, child ops, quads patched, segments / whole passes
		// rebuilt, whole-layer epoch rebuilds - what made it rebuild, per frame, so frames without a tick can be told apart)
		uint64_t notices = 0, childOps = 0, patched = 0, segB = 0, passB = 0, epochB = 0;
		// (this frame's walk: recolour / pose light paths, GPU moves, skips, full processings, lazy materializations)
		uint64_t recol = 0, pose = 0, gmov = 0, skips = 0, fulls = 0, mats = 0; uint64_t mk[6] = {}; };
	static std::vector<Frame> s_frames;
	static std::chrono::steady_clock::time_point s_last;
	static bool s_have = false;
	static uint64_t s_visCand = 0, s_visIn = 0, s_visFrames = 0;
	// physics ticks (main loop): count, whole-step time, the move-actions step, the player collisions (perf log)
	static uint64_t s_ticks = 0, s_offFull = 0, s_offFullStale = 0, s_offFullDirty = 0, s_offFullStreamed = 0, s_offFullTrig = 0;
	static double s_tickMs = 0, s_tickMoveMs = 0, s_tickCollMs = 0;
	static double s_visPreMs = 0, s_visWalkMs = 0, s_visPostMs = 0, s_frameLogicRestMs = 0;   // updateVisibility phases
	static double s_visPreSub[8] = {};
	static double s_gatherSub[6] = {};
	static double s_visParMs = 0, s_visSerMs = 0;   // the walk's parallel light-path pass / serial full processings
	static uint64_t s_fastWalks = 0, s_fastWalkSet = 0;   // (no-change fast path frames, candidates they ran)
	static uint64_t s_visDeferred = 0;
	static std::atomic<uint64_t> s_fullWhy[16];   // (walk split) full processings by reason ([8..13] the signature wakes' detail)
	struct ScopeMs
	{
		double* acc;
		std::chrono::steady_clock::time_point t0;
		explicit ScopeMs(double* a) : acc(odGetenv("OPENDASH_PERFLOG") ? a : nullptr) { if (acc) t0 = std::chrono::steady_clock::now(); }
		~ScopeMs() { if (acc) *acc += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
	};   // updateVisibility: candidates walked / in view
	static uint64_t s_drawBatches = 0, s_drawFrames = 0;   // renderer draw calls (the previous frame's, read in update)
	static int s_focusChecks = 0, s_focusYes = 0;   // OPENDASH_BENCH_FULLSCREEN: window in front at the checks (every 60 frames)
	static void focusCheck()
	{
		static const bool fs = odGetenv("OPENDASH_BENCH_FULLSCREEN") != nullptr;
		static unsigned n = 0;
		if (!fs || (n++ % 60) != 0) return;
		s_focusChecks++;
		if (AppDelegate::benchEnsureForeground()) s_focusYes++;
	}
	static std::string focusText()
	{
		return s_focusChecks ? fmt::format(" | focused {}/{} checks", s_focusYes, s_focusChecks) : std::string();
	}
	static const char* path()
	{
		static const char* p = [] { const char* e = odGetenv("OPENDASH_PERFLOG"); if (e) g_axPhaseTiming = true; return e; }();
		return p;
	}
	// per-frame phase split by frame kind (no physics tick / ticks): the phase accumulators' deltas between two frame
	// boundaries (PlayLayer::update) belong to one frame - its logic, its render and what lies between
	struct SplitSrc { const char* name; const double* v; };
	static const std::vector<SplitSrc>& splitSrcs()
	{
		static const std::vector<SplitSrc> v = {
			{"tick", &s_tickMs}, {"vis colours", &s_visPreSub[0]}, {"vis linger/area", &s_visPreSub[1]}, {"vis sleep inputs", &s_visPreSub[2]},
			{"vis lazy gather", &s_visPreSub[6]}, {"vis lazy", &s_visPreSub[3]}, {"vis sections", &s_visPreSub[4]}, {"vis pre rest", &s_visPreSub[5]},
			{"vis walk", &s_visWalkMs}, {"  walk parallel", &s_visParMs}, {"  walk serial", &s_visSerMs}, {"vis post", &s_visPostMs},
			{"render visit", &g_axPhaseMs[1]}, {"  processDirty", &GDRangeNode::s_phaseMs[0]}, {"  segment builds", &GDRangeNode::s_phaseMs[1]},
			{"  occluded issue", &GDRangeNode::s_phaseMs[2]}, {"  uploads", &GDRangeNode::s_phaseMs[8]}, {"  replays", &GDRangeNode::s_phaseMs[10]},
			{"renderer", &g_axPhaseMs[2]}, {"end frame", &g_axPhaseMs[3]}, {"render queue", &ax::g_axRenderQueueMs}};
		return v;
	}
	static double s_splitLast[32] = {}, s_split[2][33] = {};
	static uint64_t s_splitTicks = 0, s_splitN[2] = {};
	static bool s_splitHave = false;
	static void splitFrame(double totalMs, uint64_t ticks)
	{
		const auto& src = splitSrcs();
		if (s_splitHave)
		{
			const int k = ticks != s_splitTicks ? 1 : 0;
			s_splitN[k]++;
			for (size_t i = 0; i < src.size(); i++) s_split[k][i] += *src[i].v - s_splitLast[i];
			s_split[k][32] += totalMs;
		}
		for (size_t i = 0; i < src.size(); i++) s_splitLast[i] = *src[i].v;
		s_splitTicks = ticks;
		s_splitHave = true;
	}
	static void dump(int levelID)
	{
		VisualCapture::profilerDump(fmt::format("level {}", levelID));
		if (!path() || s_frames.size() < 10) { s_frames.clear(); s_have = false; return; }
		std::vector<double> t, l;
		double sumT = 0, sumL = 0, maxC = 0;
		for (size_t i = 5; i < s_frames.size(); i++)   // skip the first frames (scene entry)
		{
			t.push_back(s_frames[i].total); l.push_back(s_frames[i].logic);
			sumT += s_frames[i].total; sumL += s_frames[i].logic; maxC = std::max(maxC, (double)s_frames[i].children);
		}
		auto pct = [](std::vector<double> v, double q) { std::sort(v.begin(), v.end()); return v[std::min(v.size() - 1, (size_t)(q * v.size()))]; };
		const double n = (double)t.size();
		std::ofstream f(path(), std::ios::app);
		f << fmt::format("level {} frames {} avg {:.3f} ms ({:.0f} fps) p50 {:.3f} p95 {:.3f} p99 {:.3f} max {:.3f} | logic avg {:.3f} p99 {:.3f} | render avg {:.3f} | max children {}{}\n",
						 levelID, (int)n, sumT / n, 1000.0 / (sumT / n), pct(t, 0.5), pct(t, 0.95), pct(t, 0.99), pct(t, 1.0), sumL / n, pct(l, 0.99),
						 (sumT - sumL) / n, (int)maxC, focusText());
		s_focusChecks = s_focusYes = 0;
		if (s_visFrames)
			f << fmt::format("  visibility: {:.0f} candidates / frame, {:.0f} in view\n", (double)s_visCand / s_visFrames,
							 (double)s_visIn / s_visFrames);
		if (s_drawFrames) f << fmt::format("  draw calls: {:.1f} / frame\n", (double)s_drawBatches / s_drawFrames);
		if (s_drawFrames)
			f << fmt::format("  buffer uploads: {:.1f} calls, {:.1f} KB / frame\n", (double)ax::rhi::g_odUpCalls.exchange(0) / s_drawFrames,
							 (double)ax::rhi::g_odUpBytes.exchange(0) / 1024.0 / s_drawFrames);
		if (g_axGpuFrames)
			f << fmt::format("  gpu: {:.3f} ms / frame, cpu fence wait {:.3f}, present (worker) {:.3f}, present drain wait {:.3f}, submit {:.3f}, acquire {:.3f} (of which the next slot's fence {:.3f}) ms / frame\n",
							 g_axGpuMsSum / g_axGpuFrames, g_axFenceWaitMsSum / n, g_axPresentMsSum / n, g_axDrainMsSum / n, g_axSubmitMsSum / n, g_axAcquireMsSum / n, g_axWorkerFenceMsSum / n);
		g_axGpuMsSum = g_axFenceWaitMsSum = g_axPresentMsSum = g_axDrainMsSum = g_axSubmitMsSum = g_axAcquireMsSum = g_axWorkerFenceMsSum = 0.0;
		g_axGpuFrames = 0;
		s_drawBatches = s_drawFrames = 0;
		f << fmt::format("  object layer: {} passes rebuilt, {} replayed; {} quads patched; rebuild causes: {} structure notices, {} child ops, {} band changes\n",
						 GDRangeNode::s_builds, GDRangeNode::s_replays, GDRangeNode::s_dirtyQuads, GDRangeNode::s_notices1, GDRangeNode::s_childOps,
						 GDRangeNode::s_bandChanges);
		f << "  rebuild fast-path children: " << GDRangeNode::s_fastChildren << std::endl;
		f << "  segments rebuilt in replayed passes: " << GDRangeNode::s_segBuilds << std::endl;
		f << fmt::format("  run breaks at build (parallel path): texture {} blend {} batch id {} z {} gpu flag {} owners {}\n", GDRangeNode::s_brkWhy[0],
						 GDRangeNode::s_brkWhy[1], GDRangeNode::s_brkWhy[2], GDRangeNode::s_brkWhy[3], GDRangeNode::s_brkWhy[4], GDRangeNode::s_brkWhy[5]);
		for (auto& w : GDRangeNode::s_brkWhy) w = 0;
		{
			f << "  uniform ring: peak " << g_axUniformPeak << " bytes / frame, overflows " << g_axUniformOverflows << std::endl;
		}
		f << "  whole-pass rebuilds: filter " << GDRangeNode::s_fullWhy[0] << " resplit " << GDRangeNode::s_fullWhy[1] << " nolayout " << GDRangeNode::s_fullWhy[2] << " new " << GDRangeNode::s_fullWhy[3] << " epoch " << GDRangeNode::s_fullWhy[4] << " layout " << GDRangeNode::s_fullWhy[5] << " | in-place splits " << GDRangeNode::s_localSplits << " | ghosts made " << GDRangeNode::s_ghostMade << " revived " << GDRangeNode::s_ghostRevived << " refused"; for (uint64_t w : GDRangeNode::s_ghostWhy) f << " " << w; f << " | revive failed"; for (uint64_t w : GDRangeNode::s_reviveWhy) f << " " << w; f << std::endl;
		// (fast flips: GDRangeNode::s_ffWhy - see there for each count's meaning)
		if (GDRangeNode::fastFlipOn())
		{
			const uint64_t* w = GDRangeNode::s_ffWhy;
			f << "  fast flips: toggled " << w[0] << " pinned " << w[1] << " unchanged " << w[2] << " | re-keyed: no pins this frame " << w[3] << " no slot " << w[4]
			  << " no place " << w[5] << " added/unsorted " << w[6] << " blend " << w[7] << " ghost " << w[8] << " | third key " << w[9] << " | dissolved "
			  << w[10] << " left pinned " << w[11] << " re-keyed outside " << w[12] << " | away built live " << w[13] << " dead " << w[14] << " refused "
			  << w[15] << std::endl;
		}
		GDRangeNode::s_localSplits = 0;
		for (auto& w : GDRangeNode::s_fullWhy) w = 0;
		GDRangeNode::s_segBuilds = 0;
		f << "  pool: " << OdPool::get().threads() << " threads, caller did " << (OdPool::s_items ? 100.0 * OdPool::s_mainItems / OdPool::s_items : 0.0) << "% of " << OdPool::s_items << " items" << std::endl;
		OdPool::s_items = OdPool::s_mainItems = 0;
		GDRangeNode::s_fastChildren = 0;
		f << "  null quads (all-zero colour, dropped): " << GDRangeNode::s_nullQuadsA.load() << std::endl;
		f << fmt::format("  occlusion pre-pass: {:.1f} draws, {:.0f} occluder quads / frame; depth-tested draws {} into the screen, {} elsewhere\n",
						 (double)GDRangeNode::s_occDraws / n, (double)GDRangeNode::s_occQuads / n, GDRangeNode::s_depthScreen, GDRangeNode::s_depthOther);
		f << fmt::format("  render thread: {} joins, main waited {:.3f} ms / frame; jobs deep {} shallow {}, deep fallbacks {}\n", ax::g_axRtJoins,
						 ax::g_axRtJoinWaitMs / n, ax::g_axRtDeepJobs, ax::g_axRtShallowJobs, ax::g_axRtFallbacks);
		ax::g_axRtJoinWaitMs = 0.0;
		ax::g_axRtJoins = ax::g_axRtDeepJobs = ax::g_axRtShallowJobs = ax::g_axRtFallbacks = 0;
		f << fmt::format("  colour-pass runs: {:.1f} draws, {:.0f} quads / frame; vertex uploads {:.0f} KB / frame\n", (double)GDRangeNode::s_runDraws / n, (double)GDRangeNode::s_runQuads / n, GDRangeNode::s_upBytes.exchange(0) / 1024.0 / n);
		GDRangeNode::s_runDraws = GDRangeNode::s_runQuads = 0;
		GDRangeNode::s_occDraws = GDRangeNode::s_occQuads = 0;
		f << fmt::format("  CPU moves of moved-only sleepers / frame: gpu move off {:.1f}, not eligible {:.1f}, no parent {:.1f}, enter {:.1f}, mirror {:.1f}, skewed rotation {:.1f}\n",
						 g_odCpuMoveWhy[0].exchange(0) / n, g_odCpuMoveWhy[1].exchange(0) / n, g_odCpuMoveWhy[2].exchange(0) / n, g_odCpuMoveWhy[3].exchange(0) / n,
						 g_odCpuMoveWhy[4].exchange(0) / n, g_odCpuMoveWhy[5].exchange(0) / n);
		f << fmt::format("  buildParallel: records {:.1f} ms, run formation {:.1f} ms, quad writes {:.1f} ms (total over the run), non-fast children {:.0f}\n", GDRangeNode::s_phaseMs[4], GDRangeNode::s_phaseMs[5], GDRangeNode::s_phaseMs[6], GDRangeNode::s_phaseMs[7]);
		f << "  uploads " << GDRangeNode::s_phaseMs[8] << " ms, pre-pass issue " << GDRangeNode::s_phaseMs[9] << " ms, replays " << GDRangeNode::s_phaseMs[10] << " ms (total over the run)" << std::endl;
		f << "  render passes / frame: screen " << (double)g_axScreenPasses / n << ", offscreen " << (double)g_axOffscreenPasses / n << " (merged into an open pass: "
		  << (double)g_axMergedPasses / n << ")" << std::endl;
		g_axScreenPasses = g_axOffscreenPasses = g_axMergedPasses = 0;
		GDRangeNode::s_nullQuadsA = 0;
		if (auto* pl = PlayLayer::getInstance())
		{
			std::string why;
			for (int r = 0; r < 16; r++) if (pl->_sleepWhy[r]) why += fmt::format(" r{}={}", r, pl->_sleepWhy[r]);
			f << fmt::format("  sleeping: {} skips ({} moved only - {} by the GPU -, {} animation only, {} enter-ramp light, {} recolour light, {} pose light), {} full processings ({} woken by a change of what they read), not eligible:{}\n",
							 pl->_sleepSkips, pl->_sleepMovedOnly, pl->_sleepGpuMoves, pl->_sleepAnimOnly, pl->_sleepEnterOnly, pl->_sleepRecolor, pl->_sleepPose, pl->_sleepWakes, pl->_sleepSigWakes, why);
			std::string bw;
			for (int r = 0; r < 16; r++) if (pl->_bandWhy[r]) bw += fmt::format(" b{}={}", r, pl->_bandWhy[r]);
			for (auto& w : pl->_bandWhy) w = 0;
			std::string ew;
			for (int r = 0; r < 16; r++) if (pl->_enterWhy[r]) ew += fmt::format(" e{}={}", r, pl->_enterWhy[r]);
			for (auto& w : pl->_enterWhy) w = 0;
			f << fmt::format("  edge-band light path: {} object frames | refresh verdicts:{} | enter light verdicts:{}\n", pl->_sleepFadeOnly, bw, ew);
			f << fmt::format("  {} | combo moves {}, eager member moves {}, materializations {}, eagerized {}, rejoined {}, banned {}\n",
							 pl->_lazyNote, pl->_lazyStats[0], pl->_lazyStats[1], pl->_lazyStats[2], pl->_lazyStats[3], pl->_lazyStats[4],
							 pl->_lazyStats[5]);
			for (auto& v : pl->_lazyStats) v = 0;
			pl->_sleepGpuMoves = 0;
			pl->_sleepEnterOnly = 0;
			pl->_sleepRecolor = 0;
		pl->_sleepPose = 0;
			pl->_sleepSkips = pl->_sleepWakes = pl->_sleepSigWakes = pl->_sleepMovedOnly = pl->_sleepAnimOnly = pl->_sleepFadeOnly = 0;
			for (auto& w : pl->_sleepWhy) w = 0;
			{ std::string tw; for (int r = 0; r < 16; r++) if (s_trigWhy[r]) tw += fmt::format(" t{}={}", r, s_trigWhy[r]); if (!tw.empty()) f << "  trigger not eligible:" << tw << std::endl; for (auto& w : s_trigWhy) w = 0; }
		}
		GDRangeNode::s_builds = GDRangeNode::s_replays = GDRangeNode::s_dirtyQuads = GDRangeNode::s_notices1 = GDRangeNode::s_childOps = GDRangeNode::s_bandChanges = 0;
		s_visCand = s_visIn = s_visFrames = 0;
		for (int k = 0; k < 2; k++)
			if (s_splitN[k])
			{
				f << fmt::format("  frames {} ({}, {:.1f}%): total {:.3f} ms;", k ? "with ticks" : "without a tick", s_splitN[k], 100.0 * s_splitN[k] / (s_splitN[0] + s_splitN[1]), s_split[k][32] / s_splitN[k]);
				for (size_t i = 0; i < splitSrcs().size(); i++) f << fmt::format(" {} {:.3f}", splitSrcs()[i].name, s_split[k][i] / s_splitN[k]) << (i + 1 < splitSrcs().size() ? "," : "");
				f << std::endl;
			}
		std::memset(s_split, 0, sizeof(s_split));
		s_splitN[0] = s_splitN[1] = 0;
		s_splitHave = false;
		f << fmt::format("  render phases: begin frame {:.3f}, visit {:.3f}, renderer {:.3f}, end frame {:.3f} ms / frame\n", g_axPhaseMs[0] / n, g_axPhaseMs[1] / n, g_axPhaseMs[2] / n, g_axPhaseMs[3] / n);
		for (double& v : g_axPhaseMs) v = 0;
		if (auto* pl = PlayLayer::getInstance())
			f << fmt::format("  off-screen full visits: {:.1f} / frame (stale epoch {:.1f}, dirty {:.1f}, streamed {:.1f}); epoch {}\n", s_offFull / n, s_offFullStale / n, s_offFullDirty / n, s_offFullStreamed / n, pl->_sleepEpoch);
		s_offFull = s_offFullStale = s_offFullDirty = s_offFullStreamed = 0;
		const double n_tf = std::max<double>(1.0, (double)std::count_if(s_frames.begin(), s_frames.end(), [](const Frame& fr) { return fr.tick > 0; }));
		f << fmt::format("  lazy gather (ms total): clusters {:.1f}, chunk list {:.1f}, chunk run {:.1f}, merge {:.1f}, sort {:.1f} (clusters' list {:.1f})\n", perf::s_gatherSub[0], perf::s_gatherSub[1], perf::s_gatherSub[2], perf::s_gatherSub[3], perf::s_gatherSub[4], perf::s_gatherSub[5]);
		for (auto& v : perf::s_gatherSub) v = 0;
		f << fmt::format("  visibility phases: pre {:.3f} (colours {:.3f} linger/area {:.3f} sleep inputs {:.3f} lazy {:.3f} sections {:.3f} rest {:.3f}; lazy gather {:.3f}, {:.0f} candidates), walk {:.3f}, post {:.3f} ms / frame\n",
						 s_visPreMs / n, s_visPreSub[0] / n, s_visPreSub[1] / n, s_visPreSub[2] / n, s_visPreSub[3] / n, s_visPreSub[4] / n, s_visPreSub[5] / n,
						 s_visPreSub[6] / n, s_visPreSub[7] / n,
						 s_visWalkMs / n, s_visPostMs / n);
		for (double& d : s_visPreSub) d = 0;
		f << fmt::format("  walk split: parallel pass {:.3f}, serial full processings {:.3f} ms / frame ({:.0f} / frame)\n", s_visParMs / n, s_visSerMs / n, s_visDeferred / n);
		f << fmt::format("  no-change fast walks: {:.1f}% of frames, {:.0f} candidates run each\n", 100.0 * s_fastWalks / n,
						 s_fastWalks ? (double)s_fastWalkSet / s_fastWalks : 0.0);
		s_fastWalks = s_fastWalkSet = 0;
		{
			std::string w;
			for (int i = 0; i < 32; i++)
				if (odwake::g_firstSite[i]) w += fmt::format(" s{}={}", i, odwake::g_firstSite[i]);
			f << "  first wake site per frame:" << w << "\n";
			for (auto& v : odwake::g_firstSite) v = 0;
		}
		{
			std::string w = fmt::format("  cluster skip: {:.0f} members / frame ({:.0f} clusters), settles {}; failed settle: not lazy {} not live {} no gpu {} other {} rec {} epoch {} not asleep-in-layer {} anim/enter {} dirty/moved {} fade {} log {} skew {}; ended: edge {}",
								  (double)g_odCl[0].load() / n, (double)g_odCl[14].load() / n, g_odCl[1].load(), g_odCl[2].load(), g_odCl[3].load(), g_odCl[4].load(),
								  g_odCl[5].load(), g_odCl[6].load(), g_odCl[7].load(), g_odCl[8].load(), g_odCl[9].load(), g_odCl[10].load(), g_odCl[11].load(),
								  g_odCl[12].load(), g_odCl[13].load(), g_odCl[15].load()) +
							fmt::format(" | {} clusters in all, {:.0f} looked at, {:.0f} interior / frame", PlayLayer::getInstance() ? PlayLayer::getInstance()->_lazyClusters.size() : (size_t)0, (double)s_clWorkSum / n, (double)s_clInteriorSum / n);
			s_clInteriorSum = s_clWorkSum = 0;
			f << w << std::endl;
			for (auto& v : g_odCl) v.store(0);
			const double wk = s_clWalks ? (double)s_clWalks : 1.0;
			f << fmt::format("  cluster members in view / lazy walk ({} walks): interior {:.0f} = skipping {:.0f} + sig changed {:.0f} + waiting retry {:.0f} + unsettled {:.0f} + epoch {:.0f} + skip off {:.0f}; overlapping, not interior {:.0f} (ramp only {:.0f}, across left/right {:.0f}, across top/bottom {:.0f}, animated {:.0f}) | bumps / frame: channels {:.2f} global {:.3f} pulsed groups {:.2f}",
							 s_clWalks, s_clIn[0].load() / wk, s_clIn[1].load() / wk, s_clIn[2].load() / wk, s_clIn[3].load() / wk, s_clIn[4].load() / wk, s_clIn[5].load() / wk,
							 s_clIn[7].load() / wk, s_clIn[6].load() / wk, s_clOut[0].load() / wk, s_clOut[1].load() / wk, s_clOut[2].load() / wk, s_clOut[3].load() / wk, (double)s_bumpCh / n, (double)s_bumpGlob / n, (double)s_bumpGrp / n) << std::endl;
			for (auto& v : s_clIn) v.store(0);
			for (auto& v : s_clOut) v.store(0);
			s_clWalks = s_bumpCh = s_bumpGlob = s_bumpGrp = 0;
		}
		f << fmt::format("  full processing reasons / frame: trigger {:.0f}, stale epoch {:.0f}, woken {:.0f} (pose-only {:.0f}, of them asleep in layer {:.0f}), not asleep in layer {:.0f}, not asleep out {:.0f}, signatures changed {:.0f} (enter {:.0f} anim {:.0f} out of view {:.0f} edge {:.0f} not in layer {:.0f} other {:.0f}), asleep out of view / edge {:.0f}\n",
						 s_fullWhy[1] / n, s_fullWhy[2] / n, s_fullWhy[3] / n, s_fullWhy[14] / n, s_fullWhy[15] / n, s_fullWhy[4] / n, s_fullWhy[5] / n, s_fullWhy[6] / n,
						 s_fullWhy[8] / n, s_fullWhy[9] / n, s_fullWhy[10] / n, s_fullWhy[11] / n, s_fullWhy[12] / n, s_fullWhy[13] / n, s_fullWhy[7] / n);
		for (auto& w : s_fullWhy) w = 0;
		s_visParMs = s_visSerMs = 0;
		s_visDeferred = 0;
		s_visPreMs = s_visWalkMs = s_visPostMs = 0;
		if (s_ticks)
			f << fmt::format("  ticks: {} ({:.2f} / frame), {:.3f} ms / tick: moves {:.3f}, player collisions {:.3f}; {:.0f} object moves / tick ({:.1f} section changes)\n", s_ticks, s_ticks / n, s_tickMs / s_ticks, s_tickMoveMs / s_ticks, s_tickCollMs / s_ticks, (double)g_odMovedObjects / s_ticks, (double)g_odSectionMoves / s_ticks);
			f << "  turned objects / tick: " << (uint64_t)(g_odTurnStat[0] / std::max<uint64_t>(1, s_ticks)) << ", of them near the walked sections " << (uint64_t)(g_odTurnStat[1] / std::max<uint64_t>(1, s_ticks)) << std::endl;
			g_odTurnStat[0] = g_odTurnStat[1] = 0;

		if (s_ticks) f << fmt::format("  dbg / tick: serial op entries {:.0f}, parallel entries {:.0f} in {:.2f} runs, ops {:.1f}\n", (double)g_odDbg[2] / s_ticks, (double)g_odDbg[5] / s_ticks, (double)g_odDbg[6] / s_ticks, (double)g_odDbg[7] / s_ticks);
		if (s_ticks) f << fmt::format("  move ms / tick: batch pre {:.3f}, kernel {:.3f}, post+refile {:.3f}, serial ops {:.3f}, runMoveOps total {:.3f}; pool runs / tick {:.1f}\n", g_odMoveMs[0] / s_ticks, g_odMoveMs[1] / s_ticks, g_odMoveMs[2] / s_ticks, g_odMoveMs[4] / s_ticks, g_odMoveMs[3] / s_ticks, (double)OdPool::s_runs / s_ticks);
		if (s_ticks) f << "  batch breaks / tick: same group " << (double)g_odBreak[0] / s_ticks << " (move-move " << (double)g_odBreak[3] / s_ticks << ", rot-move " << (double)g_odBreak[4] / s_ticks << ", move-rot " << (double)g_odBreak[5] / s_ticks << ", rot-rot " << (double)g_odBreak[6] / s_ticks << "), co-group " << (double)g_odBreak[1] / s_ticks << ", centre " << (double)g_odBreak[2] / s_ticks << std::endl;
		if (s_ticks)
		{
			const double T = (double)s_ticks;
			f << fmt::format("  move phases ms / tick: kf prepare {:.3f}, transforms {:.3f}, kf temp {:.3f}, follows {:.3f}, area {:.3f}, refile {:.3f}\n",
							 g_odMvMs[0] / T, g_odMvMs[1] / T, g_odMvMs[2] / T, g_odMvMs[3] / T, g_odMvMs[4] / T, g_odMvMs[5] / T);
			f << fmt::format("  transforms / tick: {:.1f} calls, {:.0f} members, {:.2f} pooled | area / tick: scale+rotate {:.1f} fx {:.0f} entries {:.0f} in window, move {:.1f} fx {:.0f} entries {:.0f} in window, reset moved {:.0f} turned {:.0f}\n",
							 g_odMvN[0] / T, g_odMvN[1] / T, g_odMvN[2] / T, g_odMvN[3] / T, g_odMvN[4] / T, g_odMvN[5] / T, g_odMvN[8] / T, g_odMvN[9] / T,
							 g_odMvN[10] / T, g_odMvN[6] / T, g_odMvN[7] / T);
			f << fmt::format("  transform members: serial {:.3f} ms, pooled {:.3f} ms ({:.0f} members) / tick; rotate actions scanned by claims {:.0f} / tick; area reset {:.3f} ms / tick ({:.2f} pooled)\n",
							 g_odMvMs[6] / T, g_odMvMs[7] / T, g_odMvN[11] / T, g_odMvN[12] / T, g_odMvMs[8] / T, g_odMvN[15] / T);
			f << fmt::format("  transform batches / tick: {:.2f} flushes, {:.0f} members, {:.3f} ms; not batched: {:.0f} members unfit, {:.0f} not poolable | area list flags: moved dup {:.1f} unfit {:.1f}, turned dup {:.1f} unfit {:.1f}; unit passes pooled {:.2f} serial {:.2f} | moved-list flags: ext {:.1f} hasParticle {:.1f} particle {:.1f} lazy {:.1f} ui {:.1f} dup {:.1f}\n", g_odMvN[13] / T, g_odMvN[14] / T, g_odMvMs[9] / T, g_odMvN[23] / T, g_odMvN[24] / T, g_odMvN[17] / T, g_odMvN[18] / T, g_odMvN[19] / T, g_odMvN[20] / T, g_odMvN[21] / T, g_odMvN[22] / T, g_odMvN[25] / T, g_odMvN[26] / T, g_odMvN[27] / T, g_odMvN[28] / T, g_odMvN[29] / T, g_odMvN[30] / T);
			f << fmt::format("  unfit transform members / tick: extended {:.0f} hasParticle {:.0f} particle {:.0f} lazy {:.0f} ui {:.0f} repeat {:.0f}; pose items on the main thread (serialAt) {:.1f}\n", g_odMvN[33] / T, g_odMvN[34] / T, g_odMvN[35] / T, g_odMvN[36] / T, g_odMvN[37] / T, g_odMvN[38] / T, g_odMvN[39] / T);
		}
		for (auto& v : g_odMvMs) v = 0;
		for (auto& v : g_odMvN) v = 0;
		for (auto& v : g_odBreak) v = 0;
		for (auto& v : g_odMoveMs) v = 0;
		OdPool::s_runs = 0;
		for (auto& v : g_odDbg) v = 0;
		g_odMovedObjects = g_odSectionMoves = 0;
		s_ticks = 0;
		s_tickMs = s_tickMoveMs = s_tickCollMs = 0;
		if (const char* csv = odGetenv("OPENDASH_PERFCSV"))
		{
			std::string p = csv;
			size_t at = p.find("{id}");
			if (at != std::string::npos) p.replace(at, 4, std::to_string(levelID));
			std::ofstream c(p, std::ios::trunc);
			c << "total_ms,logic_ms,children,x,tick_ms,vis_ms,visit_ms,wpar_ms,wser_ms,vpre_ms,gpu_ms,overdraw,pd_ms,build_ms,issue_ms,rebuilt,rq_ms,frame,begin_ms,renderer_ms,endframe_ms,poll_ms,sched_ms,scenetick_ms,present_ms,drain_ms,acquire_ms,notices,childops,patched,segbuilds,passbuilds,epochbuilds,recol,pose,gmov,skips,fulls,mats,mk_rm,mk_rekey,mk_add,mk_notice,mk_patch,mk_other\n";
			for (auto& fr : s_frames)
				c << fmt::format("{:.4f},{:.4f},{},{:.1f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},0.000,{:.4f},{:.4f},{:.4f},{:.0f},{:.4f},{},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", fr.total, fr.logic, fr.children, fr.x, fr.tick, fr.vis,
								 fr.visit, fr.wpar, fr.wser, fr.vpre, fr.gpu, fr.pd, fr.bld, fr.iss, fr.nb, fr.rq, fr.dirFrame, fr.bf, fr.rend, fr.endf, fr.poll, fr.sched, fr.stick, fr.pres, fr.drain, fr.acq,
								 fr.notices, fr.childOps, fr.patched, fr.segB, fr.passB, fr.epochB, fr.recol, fr.pose, fr.gmov, fr.skips, fr.fulls, fr.mats, fr.mk[0], fr.mk[1], fr.mk[2], fr.mk[3], fr.mk[4], fr.mk[5]);
		}
		ax::odFrameTlDump();
		s_frames.clear();
		s_have = false;
	}
}

void PlayLayer::updateGame(float dt)
{
	if (s_current != this) setInstance();   // (the layer being played: nothing else may keep the singleton)
	if (_loadingObjects) return;   // still creating the objects (finishInit not run yet)
	OdPool::get().wake();   // (the frame's parallel phases start: workers parked by the last visit spin again - OdPool::park)
	if (!ax::g_axOdTickProbe) ax::g_axOdTickProbe = [] { return (int)GameObject::s_physTick; };   // (OPENDASH_FRAMETL)
#ifdef __EMSCRIPTEN__
	// web stutter probe (OPENDASH_WEB_FRAMELOG=1, tools/web_stutter.py): the camera x the previous frame drew, its frame
	// delta and the time, per rendered frame (Module.odFrameLog) and as Module.odCamX for a per-refresh observer
	if (static const bool s_frameLog = odGetenv("OPENDASH_WEB_FRAMELOG") != nullptr; s_frameLog)
		EM_ASM({ Module['odCamX'] = $0; if (Module['odFrameLog']) Module['odFrameLog'].push(performance.now(), $0, $1);
				 if (Module['odMarks']) performance.mark('odf'); }, m_obCamPos.x, dt);   // (odf: tools/web_latency.py)
#endif
	VisualCapture::profilerStart();   // (no-op unless OPENDASH_PROFILE is set)
	VisualCapture::profilerFrame(Director::getInstance()->getTotalFrames());
	if (static const int from = odGetenv("OPENDASH_PROFILE_FROM") ? std::atoi(odGetenv("OPENDASH_PROFILE_FROM")) : -1; from >= 0)
		VisualCapture::profilerPause(_replay.tick < from);
	// debug: OPENDASH_DBG_QUITAT=<replay tick> quits the level there (the Pause > Quit path) and ends the process 4 s later
	static const int s_quitAt = odGetenv("OPENDASH_DBG_QUITAT") ? std::atoi(odGetenv("OPENDASH_DBG_QUITAT")) : -1;
	if (s_quitAt >= 0 && _replay.active && _replay.tick >= s_quitAt)
	{
		static bool once = false;
		if (!once)
		{
			once = true;
			// OPENDASH_DBG_QUITEXIT=<s>: stay that long after the quit (frame times after leaving: OPENDASH_DBG_SCENETIME)
			static const float s_quitExit = odGetenv("OPENDASH_DBG_QUITEXIT") ? (float)std::atof(odGetenv("OPENDASH_DBG_QUITEXIT")) : 4.f;
			scenetime::installFrameHook();
			scenetime::mark("=== QUIT");
			Director::getInstance()->getScheduler()->schedule([](float) { scenetime::mark("=== exit"); VisualCapture::profilerDump("quit"); std::_Exit(0); }, Director::getInstance(), 0.f, 0, s_quitExit,
															   false, "opendash_dbg_quitexit");
			perf::dump(_level ? _level->_levelID : 0);
			VisualCapture::profilerStart();   // (perf::dump ended the profile: sample the quit too)
			onQuit();
			return;
		}
	}
	if (perf::path())
	{
		const auto now = std::chrono::steady_clock::now();
		const double total = perf::s_have ? std::chrono::duration<double, std::milli>(now - perf::s_last).count() : 0.0;
		if (_gameStarted) perf::splitFrame(total, perf::s_ticks);
		perf::s_last = now;
		const bool had = perf::s_have;
		perf::s_have = true;
		updatePerfless(dt);
		const double logic = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count();
		if (had && _gameStarted)
		{
			// (per-frame phase deltas: this update's ticks and visibility, the previous frame's render visit)
			static double lt = 0, lv = 0, lr = 0, lp = 0, ls = 0, lpre = 0, lg = 0, lph[4] = {}, lrq = 0, lx[9] = {};
			const double vt = perf::s_visPreMs + perf::s_visWalkMs + perf::s_visPostMs;
			perf::s_frames.push_back({total, logic, (int)_objectLayer->getChildrenCount(), _player1 ? _player1->getPositionX() : 0.f,
									  perf::s_tickMs - lt, vt - lv, g_axPhaseMs[1] - lr, perf::s_visParMs - lp, perf::s_visSerMs - ls,
									  perf::s_visPreMs - lpre, g_axGpuMsSum - lg, GDRangeNode::s_phaseMs[0] - lph[0], GDRangeNode::s_phaseMs[1] - lph[1], GDRangeNode::s_phaseMs[2] - lph[2], GDRangeNode::s_phaseMs[3] - lph[3], ax::g_axRenderQueueMs - lrq, Director::getInstance()->getTotalFrames(),
									  ax::g_axPhaseMs[0] - lx[0], ax::g_axPhaseMs[2] - lx[1], ax::g_axPhaseMs[3] - lx[2], ax::g_axPhaseMs2[0] - lx[3],
									  ax::g_axPhaseMs2[1] - lx[4], ax::g_axPhaseMs2[2] - lx[5], ax::g_axPhaseMs2[3] - lx[6], g_axDrainMsSum - lx[7],
									  g_axAcquireMsSum - lx[8]});
			{
				// (the object layer's change counters since the last sample; a counter the perf dump reset starts again from 0)
				static uint64_t lc[6] = {};
				const uint64_t cc[6] = {GDRangeNode::s_notices1, GDRangeNode::s_childOps, GDRangeNode::s_dirtyQuads, GDRangeNode::s_segBuilds,
										GDRangeNode::s_builds, GDRangeNode::s_fullWhy[4]};
				uint64_t d[6];
				for (int q = 0; q < 6; q++) { d[q] = cc[q] >= lc[q] ? cc[q] - lc[q] : cc[q]; lc[q] = cc[q]; }
				auto& b = perf::s_frames.back();
				b.notices = d[0]; b.childOps = d[1]; b.patched = d[2]; b.segB = d[3]; b.passB = d[4]; b.epochB = d[5];
				static uint64_t lw[6] = {};
				const uint64_t cw[6] = {_sleepRecolor, _sleepPose, _sleepGpuMoves, _sleepSkips, _sleepWakes, _lazyStats[2]};
				uint64_t e[6];
				for (int q = 0; q < 6; q++) { e[q] = cw[q] >= lw[q] ? cw[q] - lw[q] : cw[q]; lw[q] = cw[q]; }
				b.recol = e[0]; b.pose = e[1]; b.gmov = e[2]; b.skips = e[3]; b.fulls = e[4]; b.mats = e[5];
				for (int q = 0; q < 6; q++) { b.mk[q] = GDRangeNode::s_mkWhy[q]; GDRangeNode::s_mkWhy[q] = 0; }
			}
			{
				const double cur[9] = {ax::g_axPhaseMs[0], ax::g_axPhaseMs[2], ax::g_axPhaseMs[3], ax::g_axPhaseMs2[0], ax::g_axPhaseMs2[1],
									   ax::g_axPhaseMs2[2], ax::g_axPhaseMs2[3], g_axDrainMsSum, g_axAcquireMsSum};
				for (int q = 0; q < 9; q++) lx[q] = cur[q];
			}
			lrq = ax::g_axRenderQueueMs;
			for (int k = 0; k < 4; k++) lph[k] = GDRangeNode::s_phaseMs[k];
			lg = g_axGpuMsSum;
			lt = perf::s_tickMs; lv = vt; lr = g_axPhaseMs[1]; lp = perf::s_visParMs; ls = perf::s_visSerMs; lpre = perf::s_visPreMs;
		}
		perf::focusCheck();
		perf::s_drawBatches += (uint64_t)Director::getInstance()->getRenderer()->getDrawnBatches();
		perf::s_drawFrames++;
		return;
	}
	updatePerfless(dt);
}

void PlayLayer::updatePerfless(float dt)
{
	// update (:469712): applyTimeWarp(+720) each frame once started -> scheduler time scale (this frame's delta has
	// the previous one); physics runs on real time (a tick per 1/240 s = warp/240), frame systems on the warped delta
	_frameWarp = _appliedWarp;   // the scale this frame's delta was computed with
	if (_gameStarted) applyTimeWarp(_timeWarp);
	if (_frameWarp > 0.f) dt /= _frameWarp;
	stepStartDelay(dt);
	if (_replay.active)
	{
		VisualCapture::muteIfRequested();
		// visual_compare: one fixed capture-clock frame (g_axFixedDelta) per rendered frame; a zero-delta frame (startGame) advances nothing, as in GD.
		// OPENDASH_REPLAY_FFTO=<tick>: fixed virtual frames, 64 per rendered frame, up to that tick.
		static const int ffTo = odGetenv("OPENDASH_REPLAY_FFTO") ? atoi(odGetenv("OPENDASH_REPLAY_FFTO")) : 0;
		auto fastForward = [&] {
			for (int k = 0; k < 64 && !_replay.finished && _replay.tick < ffTo; k++)
			{
				if (k > 0) Director::getInstance()->getActionManager()->update(1.f / 60.f * _appliedWarp);
				_visSkip = k + 1 < 64;
				updateFrame(1.f / 60.f);
			}
			if (_visSkip) { _visSkip = false; updateVisibility(); }
		};
		if (VisualCapture::enabled())
		{
			if (VisualCapture::busy(this) || dt < 1e-5f || _replay.finished) return;
			// (captures fast-forward too: before, the capture branch returned first and always played from tick 0)
			if (_replay.tick < ffTo) { fastForward(); return; }
			updateFrame(dt);
			VisualCapture::activitySample(this);
			VisualCapture::afterFrame(this);
			return;
		}
		// fixed virtual frames: 4 x 0.25 substeps per 1/60 s whatever the render rate, cocos actions stepped by the
		// same time. OPENDASH_REPLAY_PAUSE_AT=<tick>: freeze the replay there (rendering continues)
		static const int pauseAt = odGetenv("OPENDASH_REPLAY_PAUSE_AT") ? atoi(odGetenv("OPENDASH_REPLAY_PAUSE_AT")) : 0;
		// OPENDASH_REPLAY_REALDT: step by the real frame time like normal play (not deterministic)
		static const bool realDt = odGetenv("OPENDASH_REPLAY_REALDT") != nullptr;
		// (benchmarks: perf frames are not recorded before the fast-forward tick)
		if (_replay.tick < ffTo)
		{
			fastForward();
			return;
		}
		// (the fast-forward's perf stats are dumped as their own section, the benchmark's start clean)
		if (static bool ffDumped = false; ffTo > 0 && !ffDumped && perf::path())
		{
			ffDumped = true;
			perf::dump(_level ? _level->_levelID : 0);
		}
		if (realDt)
		{
			if (!_replay.finished) updateFrame(dt);
			return;
		}
		for (int k = 0; k < _replay.speed && !_replay.finished && !(pauseAt > 0 && _replay.tick >= pauseAt); k++)
		{
			if (k > 0) Director::getInstance()->getActionManager()->update(1.f / 60.f * _appliedWarp);
			_visSkip = k + 1 < _replay.speed;
			updateFrame(1.f / 60.f);
		}
		// (a loop cut short - finished / paused - drawing a skipped frame: its walk now)
		if (_visSkip && !_loadingObjects) { _visSkip = false; updateVisibility(); }
		_visSkip = false;
		return;
	}
	// Draw Divide: an undrawn loop skips updateVisibility's walk (_visSkip: the next drawn walk covers the summed
	// delta); a drawn frame whose update did not walk catches up in visit.
	_visSkip = ax::g_axDrawDivideActive && !ax::g_axFrameWillDraw;
	updateFrame(dt);
	_visSkip = false;
}

void PlayLayer::replayBeginTick()
{
	_replay.tick++;
	// (a parked benchmark: parked at every tick - the camera follows the player per substep)
	if (g_parkActive)
	{
		if (_player1) { _player1->setPositionX(g_parkX); _player1->setPositionY(g_parkY); }
		if (_player2) { _player2->setPositionX(g_parkX); _player2->setPositionY(g_parkY); }
	}
	// Platformer: player 1's direction, before the jump - the order the replay bot injects them in. A change lets go of the old direction first, as a player lifting one key and pressing the other would.
	if (isPlatformer())
	{
		auto stepDir = [&](std::vector<ReplayState::DirChange>& list, size_t& next, int& cur, bool p1) {
			int dir = cur;
			while (next < list.size() && list[next].frame <= _replay.tick) dir = list[next++].dir;
			if (dir < 0 || dir > 2) dir = 0;
			if (!p1 && !_isDualMode) dir = 0;
			if (dir == cur) return;
			const int old = cur;
			cur = dir;
			if (old != 0) applyDirection(false, old == 1 ? 2 : 3, p1);
			if (dir != 0) applyDirection(true, dir == 1 ? 2 : 3, p1);
		};
		stepDir(_replay.dirs, _replay.dirNext, _replay.dir, true);
		if (_levelSettings.twoPlayer) stepDir(_replay.dirs2, _replay.dir2Next, _replay.dir2, false);
	}
	while (_replay.next < _replay.toggles.size() && _replay.toggles[_replay.next] <= _replay.tick)
	{
		if (_replay.toggles[_replay.next] == _replay.tick)
		{
			// one button drives both players in dual. A toggle flips the BUTTON: a
			// control-locked player (2899 key 165) stays not-holding, so m_bIsHolding cannot tell press from release.
			const bool down = _replay.held = !_replay.held;
			if (down) _player1->pushButton();
			else _player1->releaseButton();
			if (_isDualMode)
			{
				// (unguarded, like GD handleButton: player 2 is spawned with player 1's
				// buffered jump but not its held button, so its release must reach it whatever it thinks it holds)
				if (down) _player2->pushButton();
				else _player2->releaseButton();
			}
			buttonEdge(down);
		}
		_replay.next++;
	}
}

void PlayLayer::applyButton(bool down)
{
	if (_loadingObjects) return;
	if (down)
	{
		_taps++;
		// (guarded by the held-button map, GD m_holdingButtons: m_bIsHolding stays false while controls are locked, so a
		// release made during a lock would be lost and the unlock would re-press a button that is up)
		if (!_player1->_holdingJumpButton)
			_player1->pushButton();
		if (_isDualMode)   // unguarded (see replayBeginTick)
			_player2->pushButton();
	}
	else
	{
		if (_player1->_holdingJumpButton)
			_player1->releaseButton();
		if (_isDualMode)
			_player2->releaseButton();
	}
	buttonEdge(down);
}

bool PlayLayer::queueButton(bool down, bool mouse, int vk, int button, bool player1)
{
	if (_replay.active || _isPaused)
		return false;
	if (!(_clickBetweenSteps || _clickOnSteps))
	{
		// (applied at once unless resetLevel's held-jump entry still waits - then behind it, in order - or player 1 is dead:
		// GD's processCommands (2.2091 0x342912) skips processQueuedButtons while the player is dead (+0x334a))
		if (_player1 && _player1->isDead())
		{
			_queuedButtons.push_back({down, 0.0, button, player1});
			return true;
		}
		if (_queuedButtons.empty()) return false;
		_queuedButtons.push_back({down, 0.0, button, player1});
		return true;
	}
	_queuedButtons.push_back({down, GameToolbox::takeInputTimestamp(mouse, vk, down), button, player1});
	return true;
}

void PlayLayer::applyDirection(bool down, int button, bool player1)
{
	if (_loadingObjects || !_player1 || !isPlatformer()) return;
	const auto b = button == 2 ? PlayerObject::Button::Left : PlayerObject::Button::Right;
	const bool two = _levelSettings.twoPlayer;
	bool acted = false, p2 = false;
	auto act = [&](PlayerObject* p) {
		// pushButton returns false while locked or controls-disabled, releaseButton only while controls-disabled; the
		// event follows the LAST press made (handleButton keeps player 2's result over player 1's)
		acted = down ? !(p->isPlayerLocked() || p->_controlsLocked) : !p->_controlsLocked;
		if (down) p->pushButton(b);
		else p->releaseButton(b);
	};
	if (player1 || !two) act(_player1);
	if (_isDualMode && !_p2ButtonBlocked && (!player1 || !two))
	{
		p2 = true;
		act(_player2);
	}
	// handleButton (0x233a4f): JumpPush 69 / LeftPush 71 / RightPush 73, the releases one up - extra ID 2 for player 2's
	// press in a two-player level, else 1 (gameEventTriggered(event, 0, n))
	if (acted) gameEvent(down ? (button == 2 ? 71 : 73) : (button == 2 ? 72 : 74), 0, (two && p2) ? 2 : 1);
	// ...then every button reaches the touch triggers while player 1 is alive (0x233ac2)
	if (!_player1->isDead()) playerButton(down, player1);
	if (down) _taps++;   // +0x3080 counts every press
}

void PlayLayer::uiButton(int button, bool down, bool player1)
{
	if (button == 0 || _loadingObjects) return;   // GJBaseGameLayer::queueButton drops button 0
	if (queueButton(down, true, 0, button, player1)) return;
	if (button == 1) _latPending = down && ax::latprobe::on();
	handleButton(down, button, player1);
}

// GJBaseGameLayer::handleButton (2.2081 0x2338e0): gv 0010 flips the players outside platformer and GD's replays; a press latches
// m_dualTouchTrigger while a dual-mode Touch trigger is live, then player 2's button only reaches touch triggers and the click count.
void PlayLayer::handleButton(bool down, int button, bool isPlayer1)
{
	if (_loadingObjects || !_player1) return;
	if (down && _isEditor) recordClick();   // (LevelEditorLayer 0x3fe3f0.. +0x3b10: gv 0149 "Show Clicks" draws them)
	if (!m_platformerMode && !_useReplay && GameManager::getInstance()->getGameVariable("0010")) isPlayer1 = !isPlayer1;
	bool dualTouch = false;
	for (const TouchAct& a : _touchActions)
		if (a.dual)
		{
			dualTouch = true;
			break;
		}
	if (down) _dualTouchTrigger = dualTouch;
	else if (!_dualTouchTrigger) dualTouch = false;
	if (!isPlayer1 && dualTouch)
	{
		if (!_player1->isDead()) playerButton(down, isPlayer1);
		if (down) _taps++;   // m_clicks (+0x3080)
		return;
	}
	_p2ButtonBlocked = _dualTouchTrigger;
	applyAnyButton(button, down, isPlayer1);
	_p2ButtonBlocked = false;
}

void PlayLayer::applyAnyButton(int button, bool down, bool player1)
{
	if (button == 1)
	{
		// handleButton(1)'s routing in every mode (classic included: a two-player level's player-2 button is player 2's)
		handleJumpButton(down, player1);
		return;
	}
	if (button == 2 || button == 3)
	{
		applyDirection(down, button, player1);
		return;
	}
	if (button != 5 || !_player1 || !isPlatformer()) return;
	// handleButton(5): pushButton(5) only marks the held map; releaseButton(5) releases 2 and 3 (no game event), then the
	// touch triggers see the button
	const bool two = _levelSettings.twoPlayer;
	auto act = [&](PlayerObject* p) {
		if (!down)
		{
			p->releaseButton(PlayerButton::Left);
			p->releaseButton(PlayerButton::Right);
		}
	};
	if (player1 || !two) act(_player1);
	if (_isDualMode && !_p2ButtonBlocked && (!player1 || !two)) act(_player2);
	if (!_player1->isDead()) playerButton(down, player1);
	if (down) _taps++;
}

// GJBaseGameLayer::handleButton(down, 1, isPlayer1) (2.2081 0x2338e0): player 1 unless it is player 2's button in a
// two-player level, player 2 while dual unless it is player 1's in one
void PlayLayer::handleJumpButton(bool down, bool player1)
{
	const bool two = _levelSettings.twoPlayer;
	if (down) _taps++;
	if (down) _jumping = true;   // handleButton (2.2081 :138939): a jump press
	if (player1 || !two)
	{
		if (down) { if (!_player1->_holdingJumpButton) _player1->pushButton(); }
		else if (_player1->_holdingJumpButton) _player1->releaseButton();
	}
	if (_isDualMode && !_p2ButtonBlocked && (!player1 || !two))
	{
		if (down) _player2->pushButton();
		else _player2->releaseButton();
	}
	if (player1) buttonEdge(down);
	else if (!_player1->isDead()) playerButton(down, false);
}

void PlayLayer::releaseAllDirections()
{
	for (PlayerObject* p : {_player1, _player2})
	{
		if (!p || (p == _player2 && !_isDualMode)) continue;
		p->releaseButton(PlayerButton::Left);
		p->releaseButton(PlayerButton::Right);
	}
}

void PlayLayer::processQueuedButtons(float dt, bool clearInputQueue)
{
	(void)dt;
	if (_cmdQueuedInput)
	{
		_latStepStart = _inputTimeBase;
		processQueuedButtonsUntil(_inputTimeBase + _cmdStepSec, clearInputQueue);
	}
	else if (!_queuedButtons.empty() && !_replay.active)
		processQueuedButtonsUntil(0.0, true);   // (only resetLevel's held-jump entry: presses are applied at once)
	else if (_latPending)
	{
		// (OPENDASH_LATLOG: the press its callback pushed is taken by this step - the frame's first, covering
		// real time from the previous update's start)
		_latPending = false;
		ax::latprobe::record('A', ax::latprobe::g_frame.load(), ax::latprobe::now(), _inputTimeBase);
	}
}

// GJBaseGameLayer::processQueuedButtons (2.2081 :147527): in order, every press due before the step's end (all of them
// when forced).
void PlayLayer::processQueuedButtonsUntil(double stepEnd, bool force)
{
	size_t n = 0;
	_inQueuedButton = true;
	for (; n < _queuedButtons.size(); n++)
	{
		if (!force && stepEnd <= _queuedButtons[n].t)
			break;
		if (_queuedButtons[n].down && ax::latprobe::on())
			ax::latprobe::record('A', ax::latprobe::g_frame.load(), ax::latprobe::now(), _latStepStart);
		handleButton(_queuedButtons[n].down, _queuedButtons[n].button, _queuedButtons[n].player1);
	}
	_inQueuedButton = false;
	_queuedButtons.erase(_queuedButtons.begin(), _queuedButtons.begin() + n);
}

bool PlayLayer::physicalJumpHeld() const
{
	if (!_jumpPointersHeld.empty() || !_jumpKeysHeld.empty()) return true;
	return m_pHudLayer && (m_pHudLayer->_jumpTouch[0] != -1 || m_pHudLayer->_jumpTouch[1] != -1);
}

// GJBaseGameLayer::removeReleasedButtons (2.2081 0x231ba0): a press with a later release of the same button is dropped
// together with that release; a press still held stays queued
void PlayLayer::removeReleasedButtons()
{
	for (size_t i = 0; i < _queuedButtons.size();)
	{
		bool removed = false;
		if (_queuedButtons[i].down)
			for (size_t j = i + 1; j < _queuedButtons.size(); j++)
				if (_queuedButtons[j].button == _queuedButtons[i].button && !_queuedButtons[j].down)
				{
					_queuedButtons.erase(_queuedButtons.begin() + j);
					_queuedButtons.erase(_queuedButtons.begin() + i);
					removed = true;
					break;
				}
		if (!removed) i++;
	}
}

void PlayLayer::buttonEdge(bool down)
{
	if (down == _buttonHeld) return;
	_buttonHeld = down;
	// a press between ticks lands in the next physics tick = the harness's toggle at that tick (applied at its start)
	if (!_replay.active) _recToggles.push_back(_inQueuedButton ? _recTick : _recTick + 1);
	if (_player1 && !_player1->isDead()) playerButton(down, true);
}

void PlayLayer::replayEndTick()
{
	if (!_replay.trace) return;
	PlayerObject* p = _player1;
	char buf[256];
	std::snprintf(buf, sizeof(buf), "%6d %9.3f %9.3f %9.4f g%d h%d m%d r%.1f s%.1f\n", _replay.tick, p->getPositionX(),
				  p->getPositionY(), p->getYVel(), (int)p->isOnGround(), (int)p->m_bIsHolding, (int)p->_currentGamemode,
				  p->getRotation(), p->_vehicleSize);
	(*_replay.trace) << buf;
	// ground / slope state (the gdcapture trace's "| og os ws sv st csy" columns)
	std::snprintf(buf, sizeof(buf), "  slope og%d os%d ws%d sv%.3f st%d csy%.3f\n", (int)p->isOnGround(), (int)p->_onSlope, (int)p->_wasOnSlope,
				  p->_slopeVelocity, (int)p->_isCurrentSlopeTop, p->_currentSlopeYVelocity);
	(*_replay.trace) << buf;
	// camera (bottom-left), the band edges in use and the gravity flag (tools/camera_check.py)
	std::snprintf(buf, sizeof(buf), "  cam %.3f %.3f band %.1f %.1f up %d z%.4f a%.3f\n", m_obCamPos.x, m_obCamPos.y,
				  _bandActive ? _bandBottom : 90.f, _bandActive ? _bandBottom + _bandHeight : 90.f, (int)p->isGravityFlipped(),
				  cameraZoom(), cameraAngle());   // (zoom / angle: tools/camera_compare.py)
	(*_replay.trace) << buf;
	if (_isDualMode)   // player 2 while dual (indented: the compare parser only reads tick lines)
	{
		PlayerObject* q = _player2;
		std::snprintf(buf, sizeof(buf), "  p2 %9.3f %9.3f %9.4f g%d h%d m%d up %d sy %.2f\n", q->getPositionX(), q->getPositionY(),
					  q->getYVel(), (int)q->isOnGround(), (int)q->m_bIsHolding, (int)q->_currentGamemode,
					  (int)q->isGravityFlipped(), q->getScaleY());
		(*_replay.trace) << buf;
	}
}

void PlayLayer::replayFinish(const char* what, PlayerObject* p)
{
	if (_replay.finished) return;
	_replay.finished = true;
	perf::dump(_level ? _level->_levelID : 0);
	VisualCapture::endLevel(this, what);
	if (_replay.trace)
	{
		char buf[256];
		std::snprintf(buf, sizeof(buf), "result: %s at frame %d pos (%.2f, %.2f) yVel %.4f\n", what, _replay.tick,
					  p->getPositionX(), p->getPositionY(), p->getYVel());
		(*_replay.trace) << buf;
		_replay.trace->flush();
		delete _replay.trace;
		_replay.trace = nullptr;
	}
	// The queue swaps scenes directly (no exit(), which is what stops the song in normal play), so the
	// level's song and effects must be stopped here or every level's song keeps playing on top.
	AudioEngine::stopAll();
	_songAudioID = -1;
	_musicRunning = false;
	_songResumePending = false;
	GameToolbox::effectIds().clear();
	auto& q = replayQueue();
	if (!q.empty() && s_replayQueueIdx + 1 < q.size())
	{
		const int next = q[++s_replayQueueIdx];
		// Switch one frame later: a replaceScene runs before this frame's render, which still draws the old scene's
		// sprites (the death shatter's RenderTexture snapshot)
		scheduleOnce([next](float) {
			auto lvl = GJGameLevel::createWithMinimumData("Replay", "RobTop", next);
			Director::getInstance()->replaceScene(PlayLayer::scene(lvl));
		}, 0.f, "replay_next_level");
		return;
	}
	Director::getInstance()->end();
}

void PlayLayer::updateFrame(float dt)
{
	// (a giant level's tick can take longer than the 1/240 s it simulates: it runs slower than real time instead)
	if (_giantLevel) dt = std::min(dt, 1.f / 30.f);
	const double frameStartTime = GameToolbox::inputClockNow();   // GJBaseGameLayer::update's QPC time (+0x3790 at the end)
	restorePlayerScreenFlip();   // the drawn-only mirror of the last frame (applyPlayerScreenFlip)
	if (odGetenv("OPENDASH_VIEW")) {  // verification aid: noclip + draw hitboxes; natural camera
		noclip = true;
		showDn = true;
	}
	// OPENDASH_FREEZE_AT_X=<x>: auto-run with noclip and freeze when the player reaches x (the colour triggers on the way
	// fire)
	if (const char* fx = odGetenv("OPENDASH_FREEZE_AT_X")) {
		noclip = true;
		if (_player1 && _player1->getPositionX() >= (float)atof(fx))
			m_freezePlayer = true;
	}
	// OPENDASH_AUTOHOLD: keep the button held (testing aid for hold/dash orbs).
	if (odGetenv("OPENDASH_AUTOHOLD") && _player1 && !_player1->m_bIsHolding)
		_player1->pushButton();
	// OPENDASH_AUTOCLICK: tap the button rhythmically (6 frames held / 6 released) — produces the
	// fresh presses orbs need, unlike AUTOHOLD whose single press the first ground jump consumes.
	if (odGetenv("OPENDASH_AUTOCLICK") && _player1)
	{
		static int s_clickN = 0;
		int phase = (s_clickN++ / 6) % 2;
		if (phase == 0 && !_player1->m_bIsHolding) _player1->pushButton();
		else if (phase == 1 && _player1->m_bIsHolding) _player1->releaseButton();
	}
	// OPENDASH_XLOG: print player/camera X every 30 frames (progress probe for crash hunting).
	if (odGetenv("OPENDASH_XLOG") && _player1) {
		static int s_xlogN = 0;
		static const int s_xlogEvery = 6;
		if ((s_xlogN++ % s_xlogEvery) == 0) {
			if (const char* xf = odGetenv("OPENDASH_XLOG_FILE")) {
				std::ofstream xfs(xf, std::ios::app);
				xfs << "f=" << s_xlogN << " gm=" << (int)_player1->_currentGamemode << " hold=" << (int)_player1->m_bIsHolding << " X=" << _player1->getPositionX() << " Y=" << _player1->getPositionY() << " aud=" << getAudioScale() << " dash=" << (int)_player1->isDashing() << " rot=" << _player1->getRotation()
					<< " vy=" << _player1->getYVel() << " gnd=" << (int)_player1->isOnGround() << " flip=" << (int)_player1->isGravityFlipped()
					<< " boost=" << _player1->_robotBoostTime << " anim=" << (_player1->activeRobotSprite() ? _player1->activeRobotSprite()->currentAnimation() : std::string("-")) << "\n";
			}
		}
	}
	// OPENDASH_PARK=<label>: a parked camera + timing on whatever level is loaded (the replay queue's real level)
	if (const char* benchLabel = odGetenv("OPENDASH_PARK"))
	{
		noclip = true;  // never die
		// park the player (and camera) every frame, without m_freezePlayer (it skips section activation and rendering);
		// OPENDASH_BENCH_X: where
		static const float benchX = odGetenv("OPENDASH_BENCH_X") ? (float)atof(odGetenv("OPENDASH_BENCH_X")) : 285.f;
		static const float benchY = 150.f;
		static const double benchSecs = 6.0;
		if (_player1) { _player1->setPositionX(benchX); _player1->setPositionY(benchY); }
		if (_player2) { _player2->setPositionX(benchX); _player2->setPositionY(benchY); }
		g_parkActive = true;
		g_parkX = benchX;
		g_parkY = benchY;
		perf::focusCheck();
		auto now = std::chrono::steady_clock::now();
		if (!g_benchInit) { g_benchInit = true; g_benchLast = now; }
		double frameSec = std::chrono::duration<double>(now - g_benchLast).count();
		g_benchLast = now;
		if (g_benchWarmup > 0.0) { g_benchWarmup -= frameSec; }
		else
		{
			g_benchElapsed += frameSec;
			g_benchFrames++;
			if (g_benchElapsed >= benchSecs)
			{
				double fps = g_benchFrames / g_benchElapsed;
				double ms  = 1000.0 * g_benchElapsed / g_benchFrames;
				std::ofstream f("bench_results.txt", std::ios::app);
				{
					const ax::Rect vr = visibleWorldRect();
					f << "# view " << vr.getMinX() << " " << vr.getMinY() << " " << vr.getMaxX() << " " << vr.getMaxY() << " cam " << m_obCamPos.x
					  << " " << m_obCamPos.y << "\n";
				}
				f << benchLabel << "\t" << fps << " fps\t" << ms << " ms/frame\t"
				  << g_benchFrames << " frames/" << g_benchElapsed << "s\tdup=20" << perf::focusText() << "\n";
				f.close();
				perf::dump(_level ? _level->_levelID : 0);   // (the perf log's per-frame summary + counters too)
				VisualCapture::profilerDump(benchLabel);
				std::_Exit(0);
			}
		}
	}

	// GJBaseGameLayer::getModifiedDelta (:430213): the physics delta is zero for the frames counted by preResumeGame (2)
	// after a resume; tryResumeAudio (:430193) restarts the paused audio only once the count has run out
	bool resumeFrozen = false;
	if (_resumeTimer > 0)
	{
		resumeFrozen = true;
		_resumeTimer--;
	}
	if (m_freezePlayer)
	{
		AudioEngine::pauseAll();
		_resumeAudioPending = true;   // un-freezing resumes it
		return;
	}
	else if (_resumeTimer <= 0 && (_resumeAudioPending || _songResumePending))
	{
		// tryResumeAudio (:430193): once the zero-delta frames have run out
		if (_resumeAudioPending) AudioEngine::resumeAll();
		if (_songAudioID != -1 && _player1->isDead()) AudioEngine::pause(_songAudioID);   // dead: the song stays paused
		else if (_songResumePending && _songAudioID != -1)
		{
			AudioEngine::resume(_songAudioID);
			_musicRunning = true;
		}
		_resumeAudioPending = false;
		_songResumePending = false;
	}
	stepMusicFade(dt);
	stepSongSegment(dt);   // a Song trigger's segment (key 410) ends the channel
	stepAudioVoices(dt);   // SFX / extra music channels: segments, fades, Edit tweens

	_lastFrameDt = dt;
	_animClock += dt;   // GJBaseGameLayer +792 (not reset on respawn)
	// beat pulse in GD's order: audioScale tween (real dt), FMOD's meter, updateVisibility's sample, then postUpdate
	// pops the timetable with getModifiedDelta's dt (:430223-430245: 1/240-quantized with carry, 0 on resume frames)
	stepAudioTween(dt);
	if (_useMetering) stepMetering(resumeFrozen ? 0.f : dt);
	_audioScaleFrame = sampleAudioScale();  // one sample per frame for all consumers (rings, trail)
	// getModifiedDelta (:430213-430245): frame delta + carry rounded to whole 1/240 s ticks, 0 on resume-freeze frames,
	// carry cleared until the game starts; the SAME delta drives the physics ticks and the beat timetable
	float modDt = 0.f;
	if (!_gameStarted)
		_modDtCarry = 0.0;
	else if (!resumeFrozen)
	{
		const double total = dt + _modDtCarry;
		const double q = (double)std::lround(total / 0.00416666688) * 0.00416666688;
		_modDtCarry = total - q;
		modDt = (float)q;
	}
	// before startGame, update skips getModifiedDelta and runs postUpdate on the RAW delta (:469717-469735);
	// updateEffects gets the modified delta of the warped frame delta (quantised by warp/240 below 1: modDt * warp)
	_effectFrameDt = modDt * _frameWarp;
	_effectsDt = _gameStarted ? _effectFrameDt : dt * _frameWarp;
	// (the song-load wait is not GD's start delay: the beat clock and the pre-start effects time stop there)
	if (!_gameStarted && !_waitingForSong) _preStartFxTime += _effectsDt;
	if (!_useMetering && !_waitingForSong)
		audioStep(_gameStarted ? modDt * _frameWarp : dt);

	// GD runs physics on a fixed ~240 Hz substep: the substep COUNT scales with the frame time (4 at >= 60 fps, more below)
	const float delta60 = dt * 60.0f;

	_player1->m_bIsPlatformer = m_platformerMode;
	_player2->m_bIsPlatformer = m_platformerMode;
	const bool nc = noclip;
	_player1->noclip = nc;
	_player2->noclip = nc;

	// the player colour channels hold player 1's colours (PlayLayer::init sets them once; OpenDash re-copies them before
	// and after the steps); before the steps only channels that exist are written
	auto syncPlayerChannels = [this](bool create) {
		const std::pair<int, ax::Color32> chans[] = {{1005, _player1->getMainColor()}, {1006, _player1->getSecondaryColor()}};
		for (const auto& [id, colour] : chans)
			if (create) _colorChannels[id]._color = colour;
			else if (auto it = _colorChannels.find(id); it != _colorChannels.end()) it->second._color = colour;
	};
	syncPlayerChannels(false);

	updateLightBGColors();

	if (resumeFrozen || !_gameStarted)
	{
		// zero modified delta: no physics tick this frame (resume freeze, or not started yet: GD's
		// GJBaseGameLayer::update returns before the physics while +10992 is 0)
	}
	else if (!m_freezePlayer && this->_player1->isDead())
	{
		// GD keeps the level running after a death: spawns, commands and moves still tick (2.2081 GJBaseGameLayer::update
		// :156787); the dead flag (+0x324a) skips the player and zeroes the player / camera deltas the lock moves read
		_lockDelta = Vec2(0.f, 0.f);
		_lockRawY = 0.f;
		_lockEndPos = _player1->getPosition();
		_camLockDelta = Vec2(0.f, 0.f);
		_effectManager->setPlayerAccel(0.f, 0.f);
		_effectManager->setCameraAccel(0.f, 0.f);
		// the ticks still run: play timer + pause-count leak (GJBaseGameLayer::update / processCommands)
		if (!_levelCompleted)
		{
			_playTimer += dt;
			_attemptTime += dt;   // PlayLayer::updateAttemptTime (Android 0x6f4e98), with the level clock
		}
		const int ticks = std::min((int)std::lround((double)modDt * 240.0), 240);
		const float moveDt = 1.f / 240.f * (_timeWarp < 1.f ? _timeWarp : 1.f);
		for (int i = 0; i < ticks; i++)
		{
			++GameObject::s_physTick;
			processPendingSpawns();
			_commandIndex += 2;   // processCommands (2.2081 :146485): m_commandIndex, not m_currentProgress while dead
			_effectManager->prepareMoveActions(moveDt, i != ticks - 1);
			this->processMoveActionsStep(moveDt);
			tickPauseCount();
		}
	}
	else if (!m_freezePlayer && _playerLocked)
	{
		// End flight (update :469894-469932): a locked player only skips checkCollisions, the world keeps simulating;
		// the flying player's physics step is skipped too (its BezierTo drives it)
		int subStepCount = (int)std::lround((double)modDt * 240.0);
		subStepCount = std::min(subStepCount, 240);
		const float step = 0.25f;
		const float moveDt = 1.f / 240.f;
		for (int i = 0; i < subStepCount; i++)
		{
			const bool isLastSubStep = (i == subStepCount - 1);
			// lock-to-player moves track the Bezier displacement (position - lastPosition, :469864-469873)
			_lockDelta = _player1->getPosition() - _lockedPrevPos;
			_lockedPrevPos = _player1->getPosition();
			_effectManager->setPlayerAccel(_lockDelta.x, _lockDelta.y);
			_effectManager->setCameraAccel(_camLockDelta.x, _camLockDelta.y);
			++GameObject::s_physTick;
			processPendingSpawns();
			_effectManager->prepareMoveActions(moveDt, !isLastSubStep);
			this->processMoveActionsStep(moveDt);
			tickPauseCount();
			stepCamera(step);
		}
	}
	else if (!m_freezePlayer && !_playerLocked)
	{
		// GD: one physics tick per whole 1/240 s of the modified delta, each exactly 0.25 in the 60-scaled units
		int subStepCount = (int)std::lround((double)modDt * 240.0);
		subStepCount = std::min(subStepCount, 240);   // a 1 s hitch at most
		const float baseStep = 0.25f;
		bool firstSub = true;   // the update that opens a frame (tick counter, buttons, level clock, due spawns)
		// Click Between Steps / Click On Steps: the queued presses are applied inside the steps by their time
		const bool queuedInput = (_clickBetweenSteps || _clickOnSteps) && !_replay.active;
		// update's tail (2.2081 :157108-157128): practice mode tries an automatic checkpoint (after a landing, every 20
		// updates in a flying mode), lets a ground checkpoint's 0.1 s timeout run out, then processCheckpoints
		auto practiceUpdateEnd = [&]() {
			if (_isPracticeMode)
			{
				PlayerObject* p = _player1;
				if (p->_canPlaceCheckpoint)
				{
					p->tryPlaceCheckpoint();
					p->_canPlaceCheckpoint = false;
				}
				const bool flying = p->_currentGamemode == PlayerGamemodeShip || p->_currentGamemode == PlayerGamemodeUFO ||
									p->_currentGamemode == PlayerGamemodeWave || p->_currentGamemode == PlayerGamemodeSwing;
				if (flying && ++p->_onFlyCheckpointTries > 19)
				{
					p->_onFlyCheckpointTries = 0;
					p->tryPlaceCheckpoint();
				}
				if (p->_checkpointTimeout)
				{
					const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
					const double now = (double)((ms / 1000) & 0xfffff) + (double)(ms % 1000) / 1000.0;
					if (now - p->_lastCheckpointTime > 0.10000000149011612) p->_checkpointTimeout = false;
				}
			}
			processCheckpoints();
		};
		const double tickSec = 1.0 / 240.0;   // real time one step covers
		int half = 0;                         // 1 / 2 = the first / second half of a split step
		for (int i = 0; i < subStepCount;)
		{
			bool extraNext = false;
			// Click Between Steps (update 2.2081 :156666-156684): a press due in the SECOND half of this step splits it
			// into two half steps (dt, realDt, ticks halved), landing half a step earlier
			if (queuedInput && _clickBetweenSteps && firstSub && half == 0)
			{
				for (const auto& b : _queuedButtons)
				{
					if (b.t >= _inputTimeBase + tickSec) break;
					if (b.t >= _inputTimeBase + tickSec * 0.5) { half = 1; break; }
				}
			}
			const float halfMul = half ? 0.5f : 1.f;
			const double stepSec = tickSec * halfMul;
			const float wStart = _timeWarp;   // the warp as this update starts
			// above 1, GD runs extra updates per frame: an accumulator gains 1/warp - 1
			// after the first, 1/warp after each extra, one more while < -0.5; trace line / end check follow the last
			auto frameDone = [&]() -> bool {
				if (firstSub) { if (wStart > 1.f || _warpE != 0.0) _warpE += (wStart > 1.f ? 1.0 / wStart : 1.0) - 1.0; }
				else _warpE += wStart > 1.f ? 1.0 / wStart : 1.0;
				return !(_warpE < -0.5);
			};
			{
			// time warp (1935) below 1: a substep still every 1/240 s but covering warp/240 s; the level clock stays
			// unwarped. Read per substep: a warp fired inside one counts from the next.
			const float warp = _timeWarp < 1.f ? _timeWarp : 1.f;
			const float step = baseStep * warp * halfMul;
			// the move triggers step by seconds (their durations are in seconds), not the 60-scaled 'step'
			const bool isLastSubStep = (i == subStepCount - 1);
			const float moveDt = (1.f / 240.f) * warp * halfMul;   // seconds per tick

			// Lock-to-player moves read the PREVIOUS substep's player translation (GD's m_playerVelocity: a 1-substep lag)
			_effectManager->setCameraAccel(_camLockDelta.x, _camLockDelta.y);
			++GameObject::s_physTick;   // a new physics tick: every object's m_lastPosition is its current one
			// queued spawns come due at the top of EVERY update, before the moves, a time warp's extra updates included
			// (2.2081 GJBaseGameLayer::update 0x238011)
			processPendingSpawns();
			if (_queuedSpeed >= 0) { changePlayerSpeed(_queuedSpeed, _queuedSpeedNoEffects); _queuedSpeed = -1; }   // updateTimeMod (:469847)
			// The buttons come BEFORE the move actions (GJBaseGameLayer::update: spawns, processCommands :464096, moves).
			// m_totalTime advances before the buttons by the float quantum 1.f/240 (24 ticks = 0.1000000052 s, as in GD)
			{
				const double realDt = static_cast<double>(static_cast<float>(step / 60.f));
				_player1->_totalTime += realDt;
				if (_player2) _player2->_totalTime += realDt;
				// GJBaseGameLayer::update :469831 - the level clock keeps the unwarped frame delta
				if (firstSub && half != 2 && !_levelCompleted)
				{
					_playTimer += static_cast<double>(static_cast<float>(baseStep / 60.f));
					_attemptTime += static_cast<double>(static_cast<float>(baseStep / 60.f));   // updateAttemptTime
				}
			}
			if (firstSub && half != 2)
			{
				if (_replay.active) replayBeginTick();
				else ++_recTick;
			}
			// GJBaseGameLayer::update (2.2081 0x238090): processCommands(dt, m_isHalfTick, the frame's last update)
			_cmdQueuedInput = queuedInput;
			_cmdStepSec = stepSec;
			_isHalfTick = half != 0;   // m_isHalfTick (+0x3798), read by postCollision
			processCommands(moveDt, half != 0, isLastSubStep && half != 1);
			// ...set here, after this update's spawns and buttons: the lock follows the player's ABSOLUTE travel, so a teleport at the top of the update counts too
			{
				const Vec2 jump = _player1->getPosition() - _lockEndPos;
				float ay = _lockDelta.y;
				if (jump.y != 0.f)
				{
					const float ry = _lockRawY + jump.y;   // GD's y warp guard on the whole delta (:469866)
					ay = std::fabs(ry - _player1->_yOffsetLast) > 16.0f * step ? 0.f : ry;
				}
				_effectManager->setPlayerAccel(_lockDelta.x + jump.x, ay);
			}
			perf::ScopeMs tickScope(&perf::s_tickMs);
			if (perf::path()) perf::s_ticks++;
			{
				perf::ScopeMs moveScope(&perf::s_tickMoveMs);
				_effectManager->prepareMoveActions(moveDt, !isLastSubStep);
				this->processMoveActionsStep(moveDt);
			}
			measureCollisionActions();   // updateCollisionBlocks: after the moves, before the player update

			const Vec2 prePlayerPos = _player1->getPosition();
			const float preYVel = _player1->getYVel();

			const bool dualAtStart = _isDualMode;
			const bool aliveAtStep = !_player1->isDead();   // GD's player block (+0x324a) is skipped from here when dead
			// Visual ring power state: a new tick; rings not touched in the previous one power off.
			_ringTick++;
			powerOffUntouchedRings();
			// GJBaseGameLayer: drop rings no longer touched in the last collision pass
			_player1->resetTouchedRings(false);
			_player1->resetCollisionLog(false);
			this->_player1->update(step);

			// the wave's collision body is 10x10, not the cube's 30x30 (PlayerObject::toggleDartMode), centred on the same
			// player centre: its hazard box (getOuterBounds(0.3, 0.3)) is 3x3 vs the cube's 9x9
			this->updatePlayerBounds(_player1);

			{
				perf::ScopeMs collScope(&perf::s_tickCollMs);
				this->checkCollisions(_player1, step, false);
			}
			// updateSpecial's height history (after the collisions, while alive)
			if (!_player1->isDead()) recordYHistory(static_cast<float>(1.0 / 240.0) * warp);
			// m_levelTime (+0x3d0, update :156930): the substep's seconds over m_timeWarp after the collisions, while
			// alive, never gated on completion (unlike _playTimer); read only by mods
			if (aliveAtStep) _levelTime += static_cast<double>(static_cast<float>(step / 60.f)) / static_cast<double>(_timeWarp);
			// update's tail, after BOTH players' collisions: checkSpawnObjects, then the
			// per-tick trigger state (1815 collision triggers on enter / exit, 3640 state blocks no longer touched)
			auto postCollisionPass = [&]() {
				firePositionTriggers(step);
				savePositionsStep();   // (update 0x34146e: the position history, before postCollisionCheck)
				updateCollisionActions();
				processStateObjects();
			};
			if (!(dualAtStart && _isDualMode) && !_player1->isDead())
			{
				postCollisionPass();
				// GJBaseGameLayer::update :469606 tail: the rotation runs AFTER the position
				// triggers / collision triggers: a trigger flipping the ball turns it the same tick
				_player1->updateGroundRotation(step);
				_prevMaxPortalY = gdMaxPortalY();
			}
			// replay trace line + GD checkForEnd, once this substep's camera is stepped too
			auto replayTickDone = [&]() -> bool {
				if (!_replay.active) return false;
				replayEndTick();
				if (!isPlatformer() && _player1->getPositionX() >= m_lastObjXPos + 340.f - 300.f)
				{
					replayFinish("COMPLETE", _player1);
					return true;
				}
				return false;
			};

			// Net (post-collision) player translation this substep feeds NEXT substep's lock delta.
			_lockDelta = _player1->getPosition() - prePlayerPos;
			_lockRawY = _lockDelta.y;
			_lockEndPos = _player1->getPosition();
			// GD y-spike guard (GJBaseGameLayer::update :469866): a y move that differs from the player's own y offset of the
			// update (+2164, not the velocity) by more than 16 dt is a warp (teleport / portal snap) and is dropped
			if (std::fabs(_lockDelta.y - _player1->_yOffsetLast) > 16.0f * step)
				_lockDelta.y = 0.0f;
			(void)preYVel;

			// the hitbox trail (GJBaseGameLayer::update 2.209 :139484-139489): every update that began alive, after the
			// collisions and the rotation - the death's own update too
			if (this->_player1->isDead() || !(dualAtStart && _isDualMode)) recordHitboxTrails();
			if (this->_player1->isDead())
			{
				if (_replay.active) replayEndTick();
				if (_isEditor) stepCamera(step);   // (+0x324a skips the player block; the substep's camera still runs and the stop reads it)
				break;
			}

			if (!(dualAtStart && _isDualMode))
			{
				stepCamera(step);   // GD: updateTweenActions + updateCamera at the end of every substep
				practiceUpdateEnd();
				if (half != 1 && !frameDone()) { extraNext = true; goto substepEnd; }
				if (replayTickDone()) break;
				goto substepEnd;
			}

			_player2->resetTouchedRings(false);
			_player2->resetCollisionLog(false);
			this->_player2->update(step);

			this->updatePlayerBounds(_player2);

			this->checkCollisions(_player2, step, false);

			if (this->_player2->isDead())
			{
				recordHitboxTrails();
				if (_isEditor) stepCamera(step);
				break;
			}
			postCollisionPass();
			_player1->updateGroundRotation(step);
			_player2->updateGroundRotation(step);
			_prevMaxPortalY = gdMaxPortalY();
			recordHitboxTrails();
			checkRepellPlayer();   // after both players' collisions
			stepCamera(step);
			practiceUpdateEnd();
			if (half != 1 && !frameDone()) { extraNext = true; goto substepEnd; }
			if (replayTickDone()) break;
			}
		substepEnd:
			if (queuedInput) _inputTimeBase += stepSec;   // +0x3790 advances by the step's real time (:156988)
			if (half == 1)
				half = 2;   // run the step's second half
			else
			{
				half = 0;
				if (extraNext) firstSub = false;
				else
				{
					firstSub = true;
					i++;
				}
			}
		}
	}

	if (isPlatformer()) updateSpecialLabels();   // GJBaseGameLayer::update (2.2081 :157154), after the steps
	_inputTimeBase = frameStartTime;   // GJBaseGameLayer::update end (2.2081 :157296): next frame's steps start here
	postUpdate(_gameStarted ? modDt : dt);   // GJBaseGameLayer::update -> postUpdate (2.2081 vtable +0x3f8)

	// PlayLayer::checkForEnd (:87607): the portal at m_levelLength (furthest object x + 340), completion once player 1
	// reaches portal.x - 300 / zoom. Only PlayLayer has a checkForEnd: an editor playtest never ends.
	if (!_isEditor)
	{
		if (!isPlatformer()) updateEndPortal();
		checkForEnd();
	}

	// GJEffectManager::updateEffects (:470054): the colour / opacity actions, the frame's modified delta, after the physics
	stepEffectActions(_effectsDt);
	// GJBaseGameLayer::update (:470061): the ShaderLayer after the effects, with their delta
	updateGradientLayers();
	updateShaderLayer(_effectsDt);
	updateFlip(dt);
	this->updateVisibility(_lastFrameDt);
	updateTextLabels();
	_flipRestore = false;
	// (a parked benchmark: the camera follows the parked position, not this frame's physics step: no view jitter)
	if (g_parkActive)
	{
		if (_player1) { _player1->setPositionX(g_parkX); _player1->setPositionY(g_parkY); }
		if (_player2) { _player2->setPositionX(g_parkX); _player2->setPositionY(g_parkY); }
	}
	this->updateCamera(delta60);
	applyPlayerScreenFlip();
	syncPlayerChannels(true);

	// Drive the background color from channel 1000 every frame (the ground already
	// does this for 1001 via GroundLayer), so BG color triggers actually take effect.
	if (m_pBG && _colorChannels.contains(1000))
	{
		ax::Color32 bg = _colorChannels[1000].shown();
		if (colorFlashVisible()) bg = colorFlashTransform(bg);
		m_pBG->setColor(bg);
		m_pBG->setOpacity(255);
	}
	if (_colorFlashTime >= 0.f)
	{
		_colorFlashTime += dt;
		if (_colorFlashTime >= 0.2f) _colorFlashTime = -1.f;
	}
	// PlayLayer::updateVisibility (2.209 :366023-366026): while the hitboxes or the hitbox trail are on
	if (debugDrawEnabled() || hitboxTrailEnabled()) updateDebugDraw();
}

// GJBaseGameLayer::lightningFlash (:433380 -> :433247): a CCLightning from a random point above the screen (x in [to.x-50, to.x+100],
// y = camera bottom + (H + 50)/zoom) down to `to`, width 5, 0.5s, z 0; flash node +10916: Delay(0.08) -> Blink(0.12, 1) -> Hide.
void PlayLayer::lightningFlash(ax::Vec2 to, ax::Color32 color)
{
	auto winSize = Director::getInstance()->getVisibleSize();
	const float fx = (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f * 150.f + (to.x - 50.f);   // randRange
	const ax::Vec2 from{fx, m_obCamPos.y + (winSize.height + 50.f)};
	// (:433403: the full overload with width 5, 0.5 s, no displacement, the flash, opacity 1)
	lightningFlash(from, to, color, 5.f, 0.5f, 0, true, 1.f);
}

// GJBaseGameLayer::lightningFlash, full overload (2.2081 0x246d00): unless Low Detail, a CCLightning at `from` striking `to - from`, object
// layer z 0; `flash` (any detail) shows the flash node: Delay(0.08) -> Hide with a displacement, else Delay(0.08) -> Blink(0.12, 1) -> Hide.
void PlayLayer::lightningFlash(ax::Vec2 from, ax::Vec2 to, ax::Color32 color, float width, float duration,
							   int displacement, bool flash, float opacity)
{
	if (!GameManager::getInstance()->_performanceMode)
		if (auto l = displacement ? Lightning::create(to - from, color, width, duration, displacement)
								  : Lightning::create(to - from, color, width, duration))
		{
			l->setLightningOpacity(opacity);
			l->setPosition(from);
			if (_objectLayer) _objectLayer->addChild(l, BaseGameLayer::kTrailLocalZ);
			else addWorldChild(l, 0);
		}
	if (flash)
	{
		_colorFlashTime = 0.f;
		_colorFlashNoBlink = displacement != 0;
	}
}

// GJBaseGameLayer::getPortalTarget (:422931): the linked orange portal, else a member of target group key 51 (the only one, or picked
// with GD's LCG seed*214013+2531011, (seed>>16)&0x7FFF over 32767, 1.0 -> 0). The group holds the portal backs too (copyGroups).
GameObject* PlayLayer::getPortalTarget(GameObject* portal)
{
	if (portal->coldc()._orangePortal) return portal->coldc()._orangePortal;
	int g = portal->coldc()._teleportTargetGroup;
	// a Teleport trigger (3022) reads its +0x5c8 under the activation's remap (the spawn's 442 pairs)
	if (portal->getID() == 3022 && portal->_isTrigger) g = static_cast<EffectGameObject*>(portal)->rg(g);
	if (g <= 0 || !_groups.contains(g)) return nullptr;
	auto& objs = _groups[g]._objects;
	const int n = (int)objs.size();
	if (n <= 0) return nullptr;
	float r = 0.f;
	if (n > 1)
	{
		_portalRandSeed = _portalRandSeed * 214013u + 2531011u;
		r = (float)((_portalRandSeed >> 16) & 0x7FFF) / 32767.f;
		if (r == 1.f) r = 0.f;
	}
	return objs[(int)((float)n * r)];
}

// GJBaseGameLayer::checkCameraLimitAfterTeleport (:450837): unless a static camera holds Y (+476) or the gameplay is
// sideways, a player more than `margin` outside the visible band sets the snap-Y flag (+1369) and steps the camera by 0
void PlayLayer::checkCameraLimitAfterTeleport(PlayerObject* player, float margin)
{
	if (_cf[119] != 0.f || player->_isSideways) return;
	const float H = Director::getInstance()->getVisibleSize().height;   // GD getWinSize
	const float py = player->getPositionY();
	if (py > m_obCamPos.y + H + margin || py < m_obCamPos.y - margin)
	{
		_cb1369 = true;
		stepCamera(0.f);
	}
}

// GJBaseGameLayer::teleportPlayer (gd-ida-decomp.cpp:462274). Portal 747 keeps the
// player's x and lands at the entrance's current y + key 54; every other form lands on the target's position.
void PlayLayer::teleportPlayer(GameObject* portal, PlayerObject* player)
{
	PlayerObject* p = player ? player : _player1;
	p->_wasTeleported = true;
	const bool isTrigger = portal->getID() == 3022;
	const ax::Vec2 prePos = p->getPosition();
	GameObject* target = getPortalTarget(portal);
	if (target)
	{
		p->setPortalP(portal->getPosition());
		p->setPortalObject(portal);
		// (the REAL positions - start + move offsets: GD moves the node itself, OpenDash's node of an off-screen object lags)
		ax::Vec2 np = portal->getID() == 747
			? ax::Vec2(p->getPositionX(), portal->getRealPosition().y + portal->coldc()._teleportYOffset)
			: target->getRealPosition();
		if (portal->coldc()._tpSaveOffset) np -= portal->getRealPosition() - p->getPosition();
		if (portal->coldc()._tpIgnoreX) np.x = p->getPositionX();
		if (portal->coldc()._tpIgnoreY) np.y = p->getPositionY();
		p->setPosition(np);
	}
	switch (portal->coldc()._tpGravityMode)
	{
	case 1: p->flipGravity(false, true); break;
	case 2: p->flipGravity(true, true); break;
	case 3: p->flipGravity(!p->isGravityFlipped(), true); break;
	default: break;
	}
	if (!isTrigger)
	{
		portal->playShineEffect();
		// a teleport orb's activation (+760) runs in ringJump's tail (triggerActivated)
		if (!portal->isRingObject()) portal->triggerActivated(p);
	}
	float angle;
	if (target)
	{
		if (!portal->_noEffects) p->spawnPortalCircle(ax::Color32{0, 255, 255, 255}, 50.f);
		const int tid = target->getID();
		// teleportPlayer :462469: 180 for a portal-shaped target (749/2064/38/747 - not the
		// 2902 marker), else 90, minus its rotation, plus 180 when it is flipped in Y (flip = negative scale)
		const bool portalShaped = tid == 749 || tid == 2064 || tid == 38 || tid == 747;
		angle = (portalShaped ? 180.f : 90.f) - target->getRotation() + (target->getScaleY() < 0.f ? 180.f : 0.f);
		p->setPortalP(target->getPosition());
		p->setPortalObject(target);
		target->playShineEffect();
		if (!portal->_noEffects) p->spawnPortalCircle(ax::Color32{255, 200, 0, 255}, 50.f);
		p->resetStreak();
		if (p->_currentGamemode == PlayerGamemodeWave) p->placeStreakPoint();
		if (!portal->_noEffects)
			lightningFlash(isTrigger ? prePos : portal->getPosition(), isTrigger ? p->getPosition() : target->getPosition(),
						   p->fireColor1(), 4.f, 0.2f, 100, true, 1.f);
	}
	else
		angle = (portal->getScaleY() < 0.f ? 180.f : 0.f) - portal->getRotation();
	if (target)
	{
		checkCameraLimitAfterTeleport(p, portal->coldc()._teleportCamFlag ? 180.f : 60.f);
		p->playerTeleported();
	}
	// :462441-462443 (with or without a target): key 55 slows the camera's Y easing to k 30 for 0.5 s
	// (updateCamera :450553-450559)
	if (portal->coldc()._teleportCamFlag) _camTeleportEase = 0.5f;
	if (portal->coldc()._redirectForce)
		p->redirectPlayerForce(angle, portal->coldc()._redirectMod, portal->coldc()._redirectMin, portal->coldc()._redirectMax);
	else if (portal->coldc()._staticForce)
		p->updateStaticForce(angle, portal->coldc()._staticForceValue, portal->coldc()._staticForceAdditive);
	if (portal->coldc()._tpSnapCamera) _camSnapNext = true;
}

// the flash node's visibility: on for the 0.08s delay, then CCBlink(0.12, 1) = off for the first half
// of its slice and on for the second, then hidden.
bool PlayLayer::colorFlashVisible() const
{
	if (_colorFlashTime < 0.f) return false;
	if (_colorFlashTime < 0.08f) return true;
	if (_colorFlashNoBlink) return false;
	if (_colorFlashTime < 0.2f) return std::fmod(_colorFlashTime - 0.08f, 0.12f) > 0.06f;
	return false;
}

// GJBaseGameLayer::visitWithColorFlash (:433457): transformColor(c, 0, -0.2, +0.2) with additive
// saturation/brightness (the 4-arg overload passes 257).
ax::Color32 PlayLayer::colorFlashTransform(ax::Color32 c)
{
	GDHSV hsv;
	hsv.h = 0.f;
	hsv.s = -0.2f;
	hsv.v = 0.2f;
	hsv.sChecked = true;
	hsv.vChecked = true;
	ax::Color32 out = c;
	GameToolbox::applyHSV(hsv, &out);
	out.a = c.a;
	return out;
}

void PlayLayer::shakeCamera(float duration, float strength, float interval)
{
	// PlayLayer::init (:106890-106899): no shake (+10977) with the level's Disable Shake (+410, k112) or gv 0172
	if ((_level && _level->_disableShake) || GameManager::getInstance()->getGameVariable("0172")) return;
	if (duration <= 0.f || strength <= 0.f) return;
	_shakeLast = 0.0;
	_shakeStrength = std::min(strength, 100.f);
	_shakeOffset = ax::Vec2(0.f, 0.f);
	_shakeDuration = duration;
	_shakeInterval = interval;
	_shakeCorners = false;
}

// RobTop's CCLabelBMFont::createFontChars (libcocos2d 2.2081 0x47e00): a character the font does not have is looked up
// again as its upper case when it is 'a'..'z' (else skipped); the level fonts gjFont01-59 are mostly capitals only
static std::string gdFontText(const std::string& fntFile, const std::string& text)
{
	static std::unordered_map<std::string, std::unordered_set<int>> s_chars;
	auto it = s_chars.find(fntFile);
	if (it == s_chars.end())
	{
		std::unordered_set<int> ids;
		const std::string data = FileUtils::getInstance()->getStringFromFile(fntFile);
		for (size_t p = data.find("char id="); p != std::string::npos; p = data.find("char id=", p + 8))
			ids.insert(std::atoi(data.c_str() + p + 8));
		it = s_chars.emplace(fntFile, std::move(ids)).first;
	}
	if (it->second.empty()) return text;
	std::string out = text;
	for (char& c : out)
		if (c >= 'a' && c <= 'z' && !it->second.count((unsigned char)c)) c = (char)(c - 'a' + 'A');
	return out;
}

// TextGameObject::updateTextObject (:184404) / LabelGameObject::createLabel (:311110): BMFont label in the level font centred on the object
// (own sprite not drawn); 914 shows key-31 text, 1615 the count of item key 80. A pinned sprite's z is its home key's (GameObject::s_logicalZ).
static inline int odLogicalZ(const GameObject* obj)
{
	return GameObject::s_logicalZ ? GameObject::s_logicalZ(obj) : obj->getLocalZOrder();
}

void PlayLayer::updateTextLabels()
{
	for (GameObject* obj : _textObjects)
	{
		const bool shown = obj->getParent() && obj->isVisible() && obj->_toggledOn;
		if (!obj->coldc()._textLabel)
		{
			if (!shown) continue;
			const int f = std::clamp(_levelSettings.fontId, 0, 59);
			const std::string fnt = f == 0 ? std::string("bigFont.fnt") : fmt::format("gjFont{:02d}.fnt", f);
			std::string text = obj->coldc()._text;
			if (obj->getID() == 1615)
				text = obj->coldc()._labelSpecial < 0 && !obj->coldc()._specialText.empty() ? obj->coldc()._specialText
					   : obj->coldc()._labelTimer                                    ? timerLabelText(timerValue(obj->_itemID), obj->coldc()._labelSecondsOnly)
																			 : std::to_string(itemCount(obj->_itemID));
			else if (text.empty() || text == " ") text = "A";
			const std::string fntFile = GameToolbox::getTextureString(fnt);
			obj->cold()._textLabel = Label::createWithBMFont(fntFile, gdFontText(fntFile, text));
			if (!obj->coldc()._textLabel) { _textObjects.erase(std::find(_textObjects.begin(), _textObjects.end(), obj)); return; }
			// libcocos2d createFontChars (0x47e00): m_nExtraKerning (+0x210) per character is in font PIXELS
			if (obj->coldc()._textKerning != 0)
				obj->coldc()._textLabel->setAdditionalKerning(static_cast<float>(obj->coldc()._textKerning) / Director::getInstance()->getContentScaleFactor());
			obj->cold()._labelValue = itemCount(obj->_itemID);
			// LabelGameObject::createLabel -> updateLabelAlign (IDA :310875): a counter anchored at its left / right end
			if (obj->getID() == 1615)
				obj->coldc()._textLabel->setAnchorPoint({obj->coldc()._labelAlign == 1 ? 0.f : obj->coldc()._labelAlign == 2 ? 1.f : 0.5f, 0.5f});
			layerFor(obj)->addChild(obj->coldc()._textLabel, odLogicalZ(obj));
		}
		Label* l = obj->coldc()._textLabel;
		if (l->isVisible() != shown) l->setVisible(shown);
		if (!shown) continue;
		if (obj->getID() == 1615 && obj->coldc()._labelSpecial < 0)
		{
			if (!obj->coldc()._specialText.empty() && l->getString() != obj->coldc()._specialText) l->setString(obj->coldc()._specialText);
		}
		else if (obj->getID() == 1615 && obj->coldc()._labelTimer)
		{
			const std::string t = timerLabelText(timerValue(obj->_itemID), obj->coldc()._labelSecondsOnly);
			if (l->getString() != t) l->setString(t);
		}
		else if (obj->getID() == 1615)
		{
			const int v = itemCount(obj->_itemID);
			if (v != obj->coldc()._labelValue) { obj->cold()._labelValue = v; l->setString(std::to_string(v)); }
		}
		obj->applyFlatKey(l, odLogicalZ(obj), 1);   // the label is the text object's sprite (its slot)
		l->setPosition(obj->getPosition());
		l->setRotationSkewX(obj->getRotationSkewX());
		l->setRotationSkewY(obj->getRotationSkewY());
		l->setScaleX(obj->getScaleX());
		l->setScaleY(obj->getScaleY());
		l->setBlendFunc(obj->getBlendFunc());
		l->setOpacityModifyRGB(obj->isOpacityModifyRGB());
		l->setColor(obj->getColor());
	}
}

// GameObject::playDestroyObjectAnim (2.2081 0x1aa4a0), type 30 but the small coin: a copy of the item flown by
// playPickupAnimation(20, 30, 65, 115, 10, 0.6, 0.45, 0.15, spin), rx / ry rolled once per (int x, int y) (+0x3010)
void PlayLayer::playCollectibleDestroyAnim(GameObject* obj)
{
	const uint8_t op = obj->getOpacity();
	if (op == 0 || !obj->isVisible()) return;
	const auto& oj = GameObject::objectJson();
	const std::string key = std::to_string(obj->getID());
	if (!oj.contains(key)) return;
	const auto& e = oj[key];
	std::string frame = e.value("texture_name", std::string());
	if (frame.empty()) return;
	auto* spr = Sprite::createWithSpriteFrameName(frame);
	if (!spr) return;
	float csx = 1.f, csy = 1.f;
	if (e.contains("children") && e["children"].is_array() && !e["children"].empty())
	{
		csx = e["children"][0].value("scale_x", 1.f);
		csy = e["children"][0].value("scale_y", 1.f);
	}
	spr->setScaleX(obj->getScaleX() * csx);
	spr->setScaleY(obj->getScaleY() * csy);
	spr->setOpacity(op);
	spr->setColor(obj->getColor());
	spr->setOpacity(op);
	// getColorFrame: <name>_color_001.png
	std::string colFrame = frame;
	const auto at = colFrame.rfind("_001.png");
	if (at != std::string::npos) colFrame.replace(at, 8, "_color_001.png");
	if (auto* col = SpriteFrameCache::getInstance()->findFrame(colFrame) ? Sprite::createWithSpriteFrameName(colFrame) : nullptr)
	{
		spr->addChild(col, obj->_colorTop ? 1 : -1);
		col->setPosition(spr->getContentSize() * 0.5f);
		Color32 dc = Color32::white;
		uint8_t dop = op;
		for (size_t i = 0; i < obj->_childSprites.size(); i++)
			if (i + 1 < obj->_childSpritesChannel.size() && obj->_childSpritesChannel[i + 1] == 1)
			{
				dc = obj->_childSprites[i]->getColor();
				dop = obj->_childSprites[i]->getOpacity();
				break;
			}
		col->setColor(dc);
		col->setOpacity(dop);
		col->runAction(Sequence::create(DelayTime::create(0.45f), FadeTo::create(0.15f, 0), nullptr));
	}
	layerFor(obj)->addChild(spr, odLogicalZ(obj));
	const Vec2 p = obj->getPosition();
	spr->setPosition(p);
	const std::pair<int, int> cell{(int)p.x, (int)p.y};
	auto it = _pickupRand.find(cell);
	if (it == _pickupRand.end())
	{
		auto rnd = []() { return (float)GameToolbox::randomInt(0, 32767) / 32767.f; };
		const float ry = rnd();
		const float rx = rnd();
		it = _pickupRand.emplace(cell, Vec2(rx + rx - 1.f, ry)).first;
	}
	const float rx = it->second.x, ry = it->second.y;
	const float f = ry * 0.1f + 1.f;
	const Vec2 end(p.x + 20.f * rx, p.y - 30.f);
	ax::BezierConfig bz;
	bz.controlPoint_1 = Vec2(p.x, f * 65.f + p.y);
	bz.controlPoint_2 = Vec2(end.x, f * 115.f + p.y);
	bz.endPosition = Vec2(end.x, end.y - 10.f);
	spr->runAction(Sequence::create(BezierTo::create(0.6f, bz), RemoveSelf::create(), nullptr));
	spr->runAction(Sequence::create(DelayTime::create(0.45f), FadeTo::create(0.15f, 0), nullptr));
	spr->runAction(RotateBy::create(0.6f, -ry * 40.f));
}

// GJBaseGameLayer::destroyObject (:463125) for a collectible (type 30): spawnDefaultPickupParticle (:622150), then
// playDestroyObjectAnim (the small coin 1614: :622450)
void PlayLayer::collectObject(GameObject* obj)
{
	wakeObject(obj);
	const Vec2 pos = obj->getPosition();
	const uint8_t op = obj->getOpacity() ? obj->getOpacity() : 255;
	const Color32 objCol = obj->getColor();
	const bool small = obj->getID() == 1614;
	// GameObject::spawnDefaultPickupParticle (2.2081 0x1c5600): through spawnParticle
	if (auto ps = spawnParticle(small ? "coinPickupEffect.plist" : "glassDestroy01.plist", BaseGameLayer::kTrailLocalZ,
								(int)ParticleSystem::PositionType::GROUPED, pos))
	{
		ps->setStartColor({objCol.r / 255.f, objCol.g / 255.f, objCol.b / 255.f, op / 255.f});
		ps->setEndColor({objCol.r / 255.f, objCol.g / 255.f, objCol.b / 255.f, 0.f});
		if (small)
		{
			// loadScaledDefaults(0.6) (:846625): sizes / posVar / gravity speeds x scale
			ps->setStartSize(ps->getStartSize() * 0.6f);
			ps->setStartSizeVar(ps->getStartSizeVar() * 0.6f);
			ps->setEndSize(ps->getEndSize() * 0.6f);
			ps->setPosVar(ps->getPosVar() * 0.6f);
			if (ps->getEmitterMode() == ParticleSystem::Mode::GRAVITY)
			{
				ps->setSpeed(ps->getSpeed() * 0.6f);
				ps->setSpeedVar(ps->getSpeedVar() * 0.6f);
			}
		}
		ps->resetSystem();
	}
	if (!small)
	{
		if (auto cw = CircleWave::create(0.3f, ax::Color32{objCol.r, objCol.g, objCol.b, 255}, 12.f, 2.f, false, true))
		{
			cw->setPosition(pos);
			_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
		}
		playCollectibleDestroyAnim(obj);
		destroyObject(obj);
		return;
	}

	auto coin = Sprite::createWithSpriteFrameName("smallCoin_01_001.png");
	auto col = Sprite::createWithSpriteFrameName("smallCoin_01_color_001.png");
	auto hi = Sprite::createWithSpriteFrameName("smallCoin_01_highlight_001.png");
	if (coin && col && hi)
	{
		const Vec2 c = coin->getContentSize() * 0.5f;
		const Color32 colCol = obj->_childSprites.empty() ? Color32::white : obj->_childSprites[0]->getColor();
		coin->addChild(col, 1);
		col->setPosition(c);
		coin->addChild(hi, 2);
		hi->setPosition(c);
		coin->setScaleX(obj->getScaleX());
		coin->setScaleY(obj->getScaleY());
		_objectLayer->addChild(coin, odLogicalZ(obj));
		coin->setPosition(pos);
		coin->setOpacity(op);
		col->setOpacity(op);
		coin->setColor(Color32{255, 255, 200, op});
		col->setColor(Color32{255, 255, 200, op});
		hi->setOpacity(0);
		coin->runAction(TintTo::create(0.3f, objCol.r, objCol.g, objCol.b));
		col->runAction(TintTo::create(0.3f, colCol.r, colCol.g, colCol.b));
		hi->runAction(FadeTo::create(0.3f, op));
		const char* kinds[3] = {"", "color_", "highlight_"};
		Sprite* sprs[3] = {coin, col, hi};
		for (int k = 0; k < 3; k++)
		{
			Vector<SpriteFrame*> frames;
			for (int f = 1; f <= 4; f++)
				if (auto fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("smallCoin_{:02d}_{}001.png", f, kinds[k])))
					frames.pushBack(fr);
			if (frames.size() == 4)
				sprs[k]->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.05f))));
			if (k) sprs[k]->runAction(Sequence::create(DelayTime::create(0.3f), FadeTo::create(0.3f, 0), nullptr));
		}
		auto rnd = []() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
		const float r1 = rnd();
		const float sx = r1 + r1 - 1.f, sy = rnd();
		const float kk = sy * 0.1f + 1.f;
		const Vec2 endBase(pos.x + sx * 30.f, pos.y - 36.f);
		ax::BezierConfig bz;
		bz.controlPoint_1 = Vec2(pos.x, pos.y + 54.f * kk);
		bz.controlPoint_2 = Vec2(endBase.x, pos.y + 108.f * kk);
		bz.endPosition = Vec2(endBase.x, endBase.y - 12.f);
		coin->runAction(Sequence::create(BezierTo::create(0.6f, bz), RemoveSelf::create(), nullptr));
		coin->runAction(Sequence::create(DelayTime::create(0.4f), FadeTo::create(0.2f, 0), nullptr));
	}
	destroyObject(obj);
}

void PlayLayer::destroyObject(GameObject* obj)
{
	if (!obj) return;
	wakeObject(obj);
	if (obj->getID() == 142 || obj->getID() == 1329)
	{
		if (obj->coldc()._coinCollected) return;
		obj->cold()._coinCollected = true;
		obj->setVisible(false);
		if (obj->_glowSprite) obj->_glowSprite->setVisible(false);
		if (obj->_particle) obj->_particle->stopSystem();
		obj->playDestroyObjectAnim(this);
		return;
	}
	if (obj->_destroyed) return;
	if (obj->getID() == 143) obj->playDestroyObjectAnim(this);
	obj->_destroyed = true;
	wakeObject(obj);
	obj->_effectOpacityMultipler = 0.f;
}

void GameObject::playDestroyObjectAnim(BaseGameLayer* layer)
{
	auto* pl = dynamic_cast<PlayLayer*>(layer);
	if (!pl) return;
	if (getID() == 142 || getID() == 1329)
	{
		pl->playCoinDestroyAnim(this);
		return;
	}
	if (getID() == 143) pl->playGlassDestroyAnim(this);
}

// playDestroyObjectAnim (:622439): id 143's glassDestroy01 particle
void PlayLayer::playGlassDestroyAnim(GameObject* obj)
{
	if (auto ps = spawnParticle("glassDestroy01.plist", BaseGameLayer::kTrailLocalZ, (int)ParticleSystem::PositionType::GROUPED,
								obj->getPosition()))
		ps->resetSystem();
}

// GJBaseGameLayer::spawnParticle (2.2081 0x2402e0; 2.206 :431511): unless Low Detail Mode, GD's particle system (CCParticleSystemQuad
// = GDParticleSystem) from plist, with the position type, removed when it finishes, in the object layer at zOrder, at position
GDParticleSystem* PlayLayer::spawnParticle(const char* plist, int zOrder, int positionType, ax::Vec2 position)
{
	if (GameManager::getInstance()->_performanceMode) return nullptr;
	auto* ps = GDParticleSystem::create(plist ? plist : "");
	if (!ps) return nullptr;
	ps->setPositionTypeInt(positionType);
	ps->setAutoRemoveOnFinish(true);
	_objectLayer->addChild(ps, zOrder);
	ps->setPosition(position);
	return ps;
}

bool PlayLayer::hasUniqueCoin(GameObject* coin)
{
	return coin && GameStatsManager::hasUniqueCoin(_level, isEditorLevel(), coin->coldc()._coinIndex);
}

void PlayLayer::pickupItem(GameObject* item)
{
	if (item) _pickedUpItems[item->coldc()._coinIndex] = item;
}

// GameObject::playDestroyObjectAnim, coin branch (gd-ida-decomp.cpp:622600) + playPickupAnimation (:621962)
void PlayLayer::playCoinDestroyAnim(GameObject* coin)
{
	const bool hasUniqueCoin = this->hasUniqueCoin(coin);
	const bool user = coin->getID() == 1329;
	const Vec2 pos = coin->getPosition();
	if (auto ps = spawnParticle("coinPickupEffect.plist", BaseGameLayer::kTrailLocalZ, (int)ParticleSystem::PositionType::GROUPED, pos))
	{
		if (user)
		{
			ps->setStartColor({1.f, 1.f, 1.f, ps->getStartColor().a});
			ps->setEndColor({0.5f, 0.5f, 0.5f, ps->getEndColor().a});
		}
		ps->resetSystem();
	}
	if (auto cw = CircleWave::create(0.3f, user ? ax::Color32{200, 200, 200, 255} : ax::Color32{255, 200, 0, 255}, 25.f, 5.f, false, true, 2.f, false))
	{
		cw->setPosition(pos);
		_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
	}
	if (auto cw = CircleWave::create(0.3f, user ? ax::Color32{255, 255, 255, 255} : ax::Color32{255, 255, 0, 255}, 5.f, 60.f, false, false, 4.f))
	{
		cw->setPosition(pos);
		_objectLayer->addChild(cw, BaseGameLayer::kTrailLocalZ);
	}

	const char* base = user ? "secretCoin_2_01" : "secretCoin_01";
	auto spr = Sprite::createWithSpriteFrameName(fmt::format("{}_001.png", base));
	if (!spr) return;
	spr->setScale(coin->getScaleX());
	if (user) spr->setColor(coin->getColor());
	_objectLayer->addChild(spr, coin->getLocalZOrder());
	spr->setPosition(pos);
	// the copy spins on the "_b" (ghost) frames when the coin was collected before (hasUniqueCoin, :622684-622705),
	// though it is CREATED from the normal first frame (m_mainFramesForAnimation by key: -id for a collected coin)
	const std::string* tableBase = GameManager::getInstance()->mainFramesForAnimation(hasUniqueCoin ? -coin->getID() : coin->getID());
	const char* animBase = tableBase ? tableBase->c_str() : hasUniqueCoin ? (user ? "secretCoin_2_b_01" : "secretCoin_b_01") : base;
	Vector<SpriteFrame*> frames;
	for (int i = 1; i <= 4; i++)
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}_{:03d}.png", animBase, i)))
			frames.pushBack(f);
	if (frames.size() == 4)
		if (auto anim = Animation::createWithSpriteFrames(frames, 0.05f))
			spr->runAction(RepeatForever::create(Animate::create(anim)));
	auto rnd = []() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
	const float r1 = rnd();
	const float sx = r1 + r1 - 1.f, sy = rnd();
	const float k = sy * 0.1f + 1.f;
	const Vec2 endBase(pos.x + sx * 50.f, pos.y - 60.f);
	ax::BezierConfig bz;
	bz.controlPoint_1 = Vec2(pos.x, pos.y + 90.f * k);
	bz.controlPoint_2 = Vec2(endBase.x, pos.y + 180.f * k);
	bz.endPosition = Vec2(endBase.x, endBase.y - 20.f);
	spr->runAction(Sequence::create(BezierTo::create(0.75f, bz), RemoveSelf::create(), nullptr));
	spr->runAction(Sequence::create(DelayTime::create(0.5f), FadeTo::create(0.25f, 0), nullptr));
}

// GD levelType 2 (an editor level). OpenDash plays an editor level through PlayLayer with _testMode set.
bool PlayLayer::isEditorLevel() const
{
	return _testMode || (_level && _level->_levelType == 2);
}

// PlayLayer::createObjectsFromSetupFinished (:102136): user coins sorted by x and numbered 1..3 (key 12 overwritten), then updateUserCoin;
// an unverified level's coin is first tinted bronze and locked (EffectGameObject::customSetup :302424).
void PlayLayer::setupCoins()
{
	std::vector<GameObject*> userCoins;
	for (GameObject* o : _pObjects)
		if (o && o->getID() == 1329)
			userCoins.push_back(o);
	std::stable_sort(userCoins.begin(), userCoins.end(),
					 [](GameObject* a, GameObject* b) { return a->getStartPositionX() < b->getStartPositionX(); });
	for (size_t i = 0; i < userCoins.size(); i++)
		userCoins[i]->cold()._coinIndex = (int)i + 1;
	const bool editor = isEditorLevel();
	for (GameObject* o : _pObjects)
	{
		if (!o || (o->getID() != 142 && o->getID() != 1329))
			continue;
		if (o->getID() == 1329 && _level && !_level->_verifiedCoins && !editor)
		{
			const uint8_t op = o->getOpacity();
			o->cold()._lockedMainColor = Color32{255, 175, 75, 255};
			o->cold()._lockMainColor = true;
			o->setColor(Color32{255, 175, 75, op});   // setColor(Color32) sets the opacity too: re-set it after
			o->setOpacity(op);
		}
		o->updateUserCoin(hasUniqueCoin(o));
	}
}

// GJBaseGameLayer::processItems (:420676-420770; PC 0x216290), from levelComplete (:92844): picked coins are stored under getCoinKey(index):
// secret (type 22) first time + stat "8"; user (type 31) of a verified level first time + stat "12", unverified into the pending dict.
void PlayLayer::processItems()
{
	if (!_level || _replay.active)
		return;
	for (auto& [idx, o] : _pickedUpItems)
	{
		if (!o)
			continue;
		const std::string key = _level->getCoinKey(idx);
		const auto type = o->getGameObjectType();
		if (type == kGameObjectTypeSecretCoin)
		{
			if (GameStatsManager::storeSecretCoin(key, false))
				GameStatsManager::incrementStat("8", 1, false);
		}
		else if (type == kGameObjectTypeUserCoin)
		{
			if (_level->_verifiedCoins)
			{
				if (!GameStatsManager::hasUserCoin(key))
				{
					GameStatsManager::storeUserCoin(key, false);
					GameStatsManager::incrementStat("12", 1, false);
				}
			}
			else if (!GameStatsManager::hasPendingUserCoin(key))
				GameStatsManager::storePendingUserCoin(key, false);
		}
	}
}

// PlayLayer::incrementJumps (:92519): from PlayerObject::incrementJumps (:142239, only m_playEffects players)
// = the ground jump (updateJump :155855) and every ringJump (:159961)
void PlayLayer::incrementJumps()
{
	_hasJumped = true;
	++_uncommittedJumps;
	++_jumps;
	if (_level && !_replay.active && !isEditor())
		_level->_jumps++;
}

// PlayLayer::commitJumps (:92555): stat "1" += the jumps since the last commit (top of destroyPlayer and in
// levelComplete; the jumps of an attempt quit mid-run only reach the level's count)
void PlayLayer::commitJumps()
{
	if (!_replay.active && _uncommittedJumps != 0)
		GameStatsManager::incrementStat("1", _uncommittedJumps, false);
	_uncommittedJumps = 0;
}

// PlayLayer::delayedResetLevel (:107313): only while a death armed it (+11930)
void PlayLayer::delayedResetLevel()
{
	if (_resetArmed)
		resetLevel();
}

// PlayLayer::currencyWillExit (:107335): the CurrencyRewardLayer of a rewarded death finished collecting
void PlayLayer::currencyWillExit()
{
	delayedResetLevel();
}

void PlayLayer::toggleGlitter(bool on)
{
	if (GameManager::getInstance()->_performanceMode) return;   // toggleGlitter (:87779): not in Low Detail
	_glitterEnabled = on;                                      // :87782 the +12028 byte
	if (!_glitter) return;
	// :87783: a BG Effect Off trigger (1819) or "off" stops it; back on only resumes when glitter is wanted
	if (_bgEffectDisabled || !on) _glitter->stopSystem();
	else if (!_glitter->isActive()) _glitter->resetSystem();
}

// PlayLayer::toggleBGEffectVisibility (:92292): BG Effect Off / On triggers (1819 -> false, 1818 -> true). Off holds +12029 and stops
// the glitter emitter; On clears it and resumes only when the level/gamemode still wants glitter (+12028).
void PlayLayer::gdToggleBGEffectVisibility(bool on)
{
	_bgEffectDisabled = !on;
	if (!_glitter) return;
	if (!on) { _glitter->stopSystem(); return; }
	if (_glitterEnabled) _glitter->resumeSystem();
}

// GJBaseGameLayer::togglePlayerVisibility (:429707 3-arg, :429715 2-arg): the Hide/Show Player triggers
// 1612/1613. Player 1 always, player 2 only while dual (GD's +870).
void PlayLayer::gdTogglePlayerVisibility(bool show)
{
	if (_player1) _player1->toggleVisibility(show);
	if (_isDualMode && _player2) _player2->toggleVisibility(show);
}

// GJBaseGameLayer::playSpeedParticle (:431548): the speed portal's screen-wide streaks, game layer z 100
void PlayLayer::playSpeedParticle(float speed)
{
	if (GameManager::getInstance()->_performanceMode) return;   // playSpeedParticle (:431567): not in Low Detail
	const char* plist = "speedEffect_normal.plist";
	if (speed == 0.7f) plist = "speedEffect_slow.plist";
	else if (speed == 1.1f) plist = "speedEffect_fast.plist";
	else if (speed == 1.3f) plist = "speedEffect_vfast.plist";
	else if (speed == 1.6f) plist = "speedEffect_vvfast.plist";
	auto ps = ParticleSystemQuad::create(plist);
	if (!ps) return;
	auto winSize = Director::getInstance()->getVisibleSize();
	ps->setPositionType(ParticleSystem::PositionType::GROUPED);
	ps->setAutoRemoveOnFinish(true);
	cameraFollow->addChild(ps, 3);   // screen space (see playGravityEffect)
	ps->setPosition(winSize.width + 10.f, winSize.height * 0.5f);
	ps->setPosVar(ax::Vec2(10.f, 160.f));
	ps->resetSystem();
}

// GJEffectManager::calculateLightBGColor (:475052-475073); needs _glowLightBG (updated each frame in
// update()) and channel 1005 (P1 colour).
ax::Color32 PlayLayer::getLightBG()
{
	const ax::Color32 bg = _colorChannels.contains(1000) ? _colorChannels[1000].shown() : ax::Color32::white;
	ax::Color32 lbg = _glowLightBG;
	const float sum = static_cast<float>(bg.r + bg.g + bg.b);
	if (sum < 150.f)
	{
		const ax::Color32 p1 = _colorChannels.contains(1005) ? _colorChannels[1005].shown() : _player1->getMainColor();
		const float t = sum / 150.f;
		auto mix = [t](uint8_t L, uint8_t P) {
			const float v = (1.f - t) * P + L * t;   // getMixedColor(a1 = lbg, a2 = P1, t)
			return static_cast<uint8_t>(v > 255.f ? 255.f : (v <= 0.f ? 0.f : v));
		};
		lbg = ax::Color32(mix(lbg.r, p1.r), mix(lbg.g, p1.g), mix(lbg.b, p1.b), 255);
	}
	return lbg;
}

// Load this song's hand-authored beat timetable (GD LevelTools::getAudioString, extracted from
// the game into audioEffects.json as { "<track>": "time~value~time~value~..." }).
void PlayLayer::loadAudioEffectsTimeline()
{
	_audioFx.clear();
	_audioFxIdx = 0;
	std::string raw = FileUtils::getInstance()->getStringFromFile("audioEffects.json");
	if (raw.empty()) return;
	nlohmann::json j = nlohmann::json::parse(raw, nullptr, false);
	if (j.is_discarded()) return;
	std::string key = std::to_string(getLevel()->_officialSongID);
	if (!j.contains(key)) return;
	std::string table = j[key].get<std::string>();
	// "t~v~t~v~..." — alternating song-time / beat-value floats.
	float t = 0.f;
	bool isTime = true;
	size_t p = 0;
	while (p < table.size())
	{
		size_t e = table.find('~', p);
		if (e == std::string::npos) e = table.size();
		float f = GameToolbox::stof(table.substr(p, e - p));
		if (isTime) t = f;
		else _audioFx.push_back({t, f});
		isTime = !isTime;
		p = e + 1;
	}
	GameToolbox::log("audio beat timetable: {} entries (track {})", (int)_audioFx.size(), key);
}

// AudioEffectsLayer::audioStep (IDA :329769, PC 0x84dd0): the song clock is the accumulated dt since resetAudioVars,
// NOT the audio position; at most ONE entry per frame, strictly "entry time < clock"; practice pops without triggering
void PlayLayer::audioStep(float dt)
{
	_audioFxTime += dt;
	if (_audioFxIdx < _audioFx.size() && _audioFx[_audioFxIdx].first < _audioFxTime)
	{
		const float v = _audioFx[_audioFxIdx].second;
		_audioFxIdx++;
		if (!_isPracticeMode) triggerAudioEffect(v);
	}
}

// The tag-0 Sequence(CCActionTween(0.05, from->target), CCCallFunc(goingDown = true), CCActionTween(0.2, target->0.1)) stepped like
// cocos2d-x 2.2's CCActionManager (before the layer's update, REAL dt): first step has elapsed 0, outer split 0.05/0.25 = 0.2.
void PlayLayer::stepAudioTween(float realDt)
{
	if (!_audioTweenActive) return;
	if (_audioTweenFirst) _audioTweenFirst = false;
	else _audioTweenElapsed += realDt;
	const float t = std::min(1.f, _audioTweenElapsed / 0.25f);
	if (t < 0.2f)
		_audioScale = _audioTweenFrom + (_audioTweenTo - _audioTweenFrom) * (t / 0.2f);
	else
	{
		_audioScaleGoingDown = true;
		_audioScale = _audioTweenTo + (0.1f - _audioTweenTo) * ((t - 0.2f) / 0.8f);
		if (t >= 1.f) _audioTweenActive = false;
	}
}

// AudioEffectsLayer::triggerEffect (IDA :329701, PC 0x84ed4-0x84fda, f32 compares): target = min(1.1, audioScale + value*0.2);
// accepted while decaying or when it reaches the last target; restarts the tween from the current scale.
void PlayLayer::triggerAudioEffect(float value)
{
	if (value == 1.0f) value = 4.0f;
	else if (value == 0.9f) value = 3.0f;
	else if (value == 0.8f) value = 2.5f;

	float target = _audioScale + value * 0.2f;
	if (target >= 1.1f) target = 1.1f;

	if (_audioScaleGoingDown || _audioScaleTarget <= target)
	{
		_audioScaleTarget = target;
		_audioScaleGoingDown = false;
		_audioTweenActive = true;
		_audioTweenFirst = true;
		_audioTweenFrom = _audioScale;
		_audioTweenTo = target;
		_audioTweenElapsed = 0.f;
	}
}

// FMOD output metering of the music bus (setupAudioEngine PC 0x540d0: DSP buffer 512 x 4 at 44100 Hz, limiter at 0 dB before the fader):
// peaklevel of the last 512-sample block, L/R averaged (update PC 0x555e1-0x5571a), slider volume divided out; mono feeds peaklevel[0].
void PlayLayer::decodeAudioEnvelope(const std::string& path)
{
	std::vector<float> env;   // decoded blocks not yet published to _audioEnv
	auto publish = [&] {
		std::lock_guard<std::mutex> lk(_audioEnvMutex);
		_audioEnv.insert(_audioEnv.end(), env.begin(), env.end());
		env.clear();
	};
	AudioDecoder* dec = AudioDecoderManager::createDecoder(path);
	if (!dec) return;
	if (!dec->open(path)) { AudioDecoderManager::destroyDecoder(dec); return; }
	const uint32_t rate = dec->getSampleRate();
	const uint32_t ch = dec->getChannelCount();
	const AUDIO_SOURCE_FORMAT fmt = dec->getSourceFormat();
	if (rate == 0 || ch == 0 || (fmt != AUDIO_SOURCE_FORMAT::PCM_16 && fmt != AUDIO_SOURCE_FORMAT::PCM_FLT32))
	{
		dec->close(); AudioDecoderManager::destroyDecoder(dec); return;
	}
	// block k of the 44.1 kHz mix covers source frames [k*512*rate/44100, (k+1)*512*rate/44100)
	const uint32_t chunk = 4096;
	std::vector<char> buf(dec->framesToBytes(chunk));
	uint64_t frame = 0;
	int64_t block = 0;
	float pl = 0.f, pr = 0.f;
	auto flush = [&] {
		env.push_back(ch >= 2 ? (std::min(pl, 1.f) + std::min(pr, 1.f)) * 0.5f : std::min(pl, 1.f));
		pl = pr = 0.f;
	};
	for (;;)
	{
		if (_audioEnvStop) break;
		const uint32_t got = dec->read(chunk, buf.data());
		if (got == 0) break;
		for (uint32_t i = 0; i < got; i++, frame++)
		{
			const int64_t b = (int64_t)(frame * 44100ull / (512ull * rate));
			while (block < b) { flush(); block++; }
			float l, r;
			if (fmt == AUDIO_SOURCE_FORMAT::PCM_16)
			{
				const int16_t* s = reinterpret_cast<const int16_t*>(buf.data()) + (size_t)i * ch;
				l = std::fabs(s[0] / 32768.f);
				r = ch >= 2 ? std::fabs(s[1] / 32768.f) : l;
			}
			else
			{
				const float* s = reinterpret_cast<const float*>(buf.data()) + (size_t)i * ch;
				l = std::fabs(s[0]);
				r = ch >= 2 ? std::fabs(s[1]) : l;
			}
			pl = std::max(pl, l);
			pr = std::max(pr, r);
		}
		if (env.size() >= 256) publish();   // ~3 s of song per publish
		if (got < chunk) break;
	}
	flush();
	publish();
	dec->close();
	AudioDecoderManager::destroyDecoder(dec);
}

// The decode started in init publishes blocks as it goes (far faster than real time): the music never waits for it
void PlayLayer::buildAudioEnvelope()
{
	_audioEnvBuilt = true;
}

// FMODAudioEngine::update (PC 0x553c0, IDA :74799 + sub_2F35E8 :62965-63009): one detector step when the accumulated real dt reaches
// f32(1/60), remainder dropped. State is set once at level setup, never reset per attempt (the paused bus reads silence).
void PlayLayer::stepMetering(float realDt)
{
	// under tools/gdcapture (FMOD master group muted) real GD's meter never steps: match the harness, not the audible game
	if (VisualCapture::enabled()) return;
	if (_musicRunning) _songClock += realDt;
	_meterAcc += realDt;
	if (_meterAcc < 0.016666668f) return;
	float raw = 0.f;
	if (_musicRunning && _songClock >= 0.f)
	{
		const size_t idx = (size_t)(_songClock * (44100.f / 512.f));
		std::lock_guard<std::mutex> lk(_audioEnvMutex);
		if (idx < _audioEnv.size()) raw = _audioEnv[idx];
	}
	const float v = raw + 0.1f;
	float out;
	if (_meterCount >= 3 && v >= _meterOut * 1.1f && (v >= _meterPeak * 0.95f || _meterOut <= _meterPeak * 0.2f))
	{
		_meterPeak = v;
		_meterCount = 0;
		out = v * 1.1f;
	}
	else
		out = _meterOut * 0.93f;
	if (out <= 0.1f) _meterPeak = 0.f;
	_meterCount++;
	_meterOut = out;
	_meterAcc = 0.f;
}

// PlayLayer::updateVisibility (:95868-95891): v = metering ? getMeteringValue : m_audioScale; 0.5 when
// the music is muted (or practice without music sync).
float PlayLayer::sampleAudioScale()
{
	// 0.5 for a level without a song, muted music or practice (updateVisibility :95868-95891); before
	// startGame the song just has not started yet - the pulse still reads the audio scale like GD
	if (getLevel()->getAudioPath().empty() || _musicMuted || _isPracticeMode)
		return 0.5f;
	return _useMetering ? _meterOut : _audioScale;
}

void PlayLayer::destroyPlayer(PlayerObject* player, GameObject* object)
{
	if (player->isDead() || player->noclip)
		return;

	player->setIsDead(true);
	// GJBaseGameLayer::checkCollisions (2.2081 :132192-132200): player 1 dead within 0.1 s of an automatic ground
	// checkpoint takes it away again
	if (_player1->isDead() && _player1->_checkpointTimeout)
	{
		removeCheckpoint(false);
		_player1->_checkpointTimeout = false;
	}
	// destroyPlayer (2.2081 :400213-400216): "Hitbox On Death" (gv 0179) shows the hitboxes
	toggleDebugDraw();
	ax::g_axLatencyDrainRequest = true;   // (the death hides a short display-queue drain - see stepStartDelay)
	writeRecording("DEAD", player);
	_pauseCount = 0;   // destroyPlayer :93170
	// either dual player dying ends the attempt (m_playerDied): player 1 stops too
	if (player == _player2 && !_player1->isDead()) _player1->setIsDead(true);
	if (_replay.active)
	{
		if (_attempts < _replay.attempt) _replay.retrying = true;   // an earlier attempt: die and retry, no result
		else replayFinish("DEAD", player);
	}
	_musicRunning = false;       // the song stops (GD pauses it): the meter reads silence
	// destroyPlayer :93286-93297: pauseAllMusic + stopAllEffects (the song stays loaded; resetLevel repositions it)
	if (_songAudioID != -1) AudioEngine::pause(_songAudioID);
	for (const AudioVoice& v : _audioVoices)
		if (v.music) AudioEngine::pause(v.audioId);
	player->playDeathEffect();   // fades the icon out (FadeTo 0.05, tag 4) instead of hiding it
	// GJEffectManager::playerDied (:482265): the on-death triggers toggle their group, activating also spawns it; in
	// practice mode gv 0212 "Skip Death Triggers" skips them and the extra respawn time (2.2091 destroyPlayer 0x5124a3)
	const bool skipDeathTriggers = _isPracticeMode && GameManager::getInstance()->getGameVariable("0212");
	for (GameObject* t : skipDeathTriggers ? std::vector<GameObject*>{} : std::vector<GameObject*>(_deathActions))
	{
		auto* e = static_cast<EffectGameObject*>(t);
		toggleGroup(e->_targetGroupId, e->_activateGroup);
		if (e->_activateGroup) spawnGroup(e->_targetGroupId, 0.f, 0.0);
	}
	// destroyPlayer (2.2081 / 2.209 0x50ec5c): no shake in practice mode (+0x31f0) or with gv 0014 "Disable Explosion Shake"
	if (!_isPracticeMode && !GameManager::getInstance()->getGameVariable("0014"))
		shakeCamera(0.15f, 1.0f, 0.f);
	_shakeCorners = true;             // :93177
	player->stopRotation();

	commitJumps();   // :93168 (top of destroyPlayer): stat "1"

	// destroyPlayer hint gates (:93178-93189): once per PlayLayer, from the 2nd attempt on - level 1
	// (or 1001) when the player never jumped, level 3 (or 1003) when it never used a ring.
	if (_level && !_hintShown && _attempts > 1)
	{
		const int D = _level->_levelID;
		if (((D == 1 || D == 1001) && !_player1->_hasEverJumped) || ((D == 3 || D == 1003) && !_player1->_hasEverHitRing))
			showHint();
	}

	// percent + rewards (:93196-93282): the death percent is clamped to 0..99, newBest is judged BEFORE savePercentage;
	// gv 0099 turns a beaten newNormalPercent2 into a title-less new best; orbs / diamonds for a rated level in normal mode
	const bool practice = _isPracticeMode;
	bool newBest = false, noTitle = false, beatNormal = false;
	int orbs = 0, diamonds = 0;
	bool progressChanged = false;
	// 2.2091 Death Tracker (destroyPlayer 0x6ff190 :107-168, before the percent save): the death's record and marker cell
	const int dtPct = std::clamp((int)std::floor(getCurrentPercent()), 0, 99);
	const bool dtMayShow = _level && !_replay.active && dtRecordDeath(player, dtPct);
	// (2.2091: the percent is saved unless a start position is active (+0x3148 m_isTestMode), in a level with a percentage
	// (tracksPercent: not platformer, or one with a Progress object))
	if (_level && !_replay.active && !_isTestMode && tracksPercent())
	{
		const int p = std::clamp((int)std::floor(getCurrentPercent()), 0, 99);   // getCurrentPercentInt
		newBest = !practice && p > _level->getNormalPercent();
		beatNormal = newBest;
		const bool aboveOrb = !practice && p > _level->_orbCompletion;
		if (GameManager::getInstance()->getGameVariable("0099") && !practice && !newBest)
		{
			if (!aboveOrb && p > _level->_newNormalPercent2)
				newBest = true;
			noTitle = newBest;
		}
		const float oldNormal = _level->_normalPercent, oldPractice = _level->_practicePercent;
		const int oldOrb = _level->_orbCompletion, oldNp2 = _level->_newNormalPercent2;
		_level->savePercentage(p, practice);                                   // :93240
		if (_level->_levelType == 1 && !m_platformerMode)                       // reportPercentageForLevel (0x278580)
			AchievementManager::reportPercentageForLevel(_level->_levelID, p, practice);
		progressChanged = oldNormal != _level->_normalPercent || oldPractice != _level->_practicePercent ||
						  oldOrb != _level->_orbCompletion || oldNp2 != _level->_newNormalPercent2;
		if (!practice && _level->_stars > 0)                                   // :93264
		{
			orbs = GameStatsManager::awardCurrencyForLevel(_level, false);     // :93267
			if (GameStatsManager::isDaily(_level) || _level->_gauntlet)
				diamonds = GameStatsManager::awardDiamondsForLevel(_level, false);   // :93274
		}
	}
	if (!practice)
		_lastDeathPercent = (int)std::floor(getCurrentPercent());             // :93278-93282 (not clamped)

	// auto-retry (:93303-93401): gv 0052 ? 0.5 : 1.0 s, >= 1.4 s after a new best; with orbs / diamonds the reward
	// layer resets (Shopkeeper hint not ported); shown death markers set the respawn time (tryShowDeathMarkers)
	const float markerDelay = dtMayShow ? tryShowDeathMarkers(player->getPosition(), dtPct, beatNormal) : 0.f;
	_resetArmed = true;                                                        // +11930
	float delay = (!_replay.active && GameManager::getInstance()->getGameVariable("0052")) ? 0.5f : 1.f;
	if (markerDelay > 0.f) delay = markerDelay;
	// 2.2091 destroyPlayer (0x51311f-0x51318d): an Options trigger's respawn time (+0x518) lengthens it, unless practice mode
	// skips the death triggers (gv 0212)
	if (_respawnTime > delay && !skipDeathTriggers) delay = _respawnTime;
	const int rewards = orbs + diamonds;
	bool waitForCurrency = false;
	if (!_replay.active && (newBest || rewards > 0))
	{
		const bool shop = false;
		const bool key = GameStatsManager::awardSecretKey(false);               // :93349
		showNewBest(!newBest, orbs, diamonds, key, shop, noTitle);              // :93350
		delay = std::max(delay, 1.4f);
		waitForCurrency = rewards > 0 && !shop;
	}
	// (not in GD: a death that changed progress or paid rewards is saved; a closed web tab runs no shutdown code)
	if (_level && !_replay.active && (progressChanged || rewards > 0))
	{
		GameStatsManager::save();
		GameLevelManager::getInstance()->onLevelProgress(_level);
	}
	unschedule("playlayer_restart");                                          // stopActionByTag(16)
	// 2.2091 destroyPlayer (0x512fb4-0x5130ab): Auto-Retry off (gv 0026) outside practice mode -> no respawn: after
	// max(0.5, the Options trigger's respawn time) the RetryLevelLayer (showRetryLayer); never in the replay harness
	if (!_replay.active && !practice && !GameManager::getInstance()->getGameVariable("0026"))
	{
		scheduleOnce([this](float) { showRetryLayer(); }, std::max(0.5f, _respawnTime), "playlayer_restart");
		return;
	}
	if (waitForCurrency)
		return;
	scheduleOnce([this](float) { delayedResetLevel(); }, delay, "playlayer_restart");
}

// PlayLayer::showHint (:91707-91760): bigFont label at (W/2, H/2 + 60), z 3, faded in 0.5 s, held
// 3 s (spikes, scale 0.7) / 4 s (ring, scale 0.6), faded out 0.5 s and removed.
void PlayLayer::showHint()
{
	_hintShown = true;
	const int D = _level ? _level->_levelID : 0;
	const bool spikes = D == 1 || D == 1001;
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"),
										 spikes ? "Tap to jump over the spikes" : "Tap while touching a ring to jump mid air");
	if (!label) return;
	const auto win = Director::getInstance()->getVisibleSize();
	label->setScale(spikes ? 0.7f : 0.6f);
	label->setPosition(win.width * 0.5f, win.height * 0.5f + 60.f);
	label->setOpacity(0);
	m_pHudLayer->addChild(label, 3);   // screen space (OpenDash moves the camera, not the layer)
	label->runAction(Sequence::create(FadeIn::create(0.5f), DelayTime::create(spikes ? 3.f : 4.f), FadeOut::create(0.5f),
									  RemoveSelf::create(), nullptr));
}

// PlayLayer::showNewBest (2.2091 0x3a9550): GD adds it to the screen-space PlayLayer; OpenDash's screen space is
// the HUD layer. Pops in (ElasticOut 0.4, period 0.6), holds 0.7 s (1.3 s with rewards), shrinks out (EaseIn 0.2).
void PlayLayer::showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle)
{
	static const char* kTaunts[91] = {
		"RIP", "Y u die?", "Not 100%", "Try jump?", "Kappa", "Too slow", "Ples omg why no", "Maybe jump?", "Problem?",
		"Nice crash", "Try again?", "Almost...", "Hehe...", "U no like?", "RIP", "Rage time?", "One more?", "Noscope",
		"Feel the pain", "Over 1%!", "BOOM!", "Click faster", "Dont be sad", "Go again", "So close", "What!?",
		"You ok?", "Did he died?", "Go?", "Game Over", "LOL", "RubRub?", "You Died", "Continue?", "Fail",
		"Wrong button", "Too slow", "Insert coin", "You Lose", "Combo Breaker!", "Time's Up!", "GGWP", "VAMOS",
		"Not ok", "Dead, you are", "Slow down", "Nice try", "Take a break", "Explosion!", "So random", "...",
		"Is that it?", "Not even close", "Give up", "Hotel?", "liaf uoy", "Go home", "Spam?", "Try harder",
		"PogChamp", "Hang in there", "That's progress for ya", "Unlucky", "Why tho?", "Nope!", "Brutal",
		"Not like this", "Oopsie", "Crushed", "A for effort", "Denied", "So far, so bad", "Was that the plan?",
		"Spike loves you.", "Spike: 1, You: 0", "Need a Map?", "Who put that there?", "That looked painful",
		"Don't quit your day job", "Again? Really?", "Stop testing gravity", "I blame 240fps", "Wrong way!",
		"RobTop pls fix!", "Who buffed this?", "Geometry Dash'nt", "I like that part", "Checkpoints, pls",
		"Why jump there?", "Who said GO?!", "New Best'nt"};
	auto rnd01 = []() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");
	const int rewards = orbs + diamonds;
	const float hold = rewards > 0 ? 1.3f : 0.7f;
	const auto win = Director::getInstance()->getVisibleSize();
	auto root = Node::create();
	m_pHudLayer->addChild(root, 100);
	root->setPosition(win.width * 0.5f, win.height * 0.5f + 20.f + (rewards > 0 ? 10.f : 0.f));
	const bool taunts = _doNot;   // showNewBest reads m_doNot
	if (!noTitle)
	{
		if ((newReward && !taunts) || taunts)
		{
			// "New Reward!", or with gv 0095 a taunt: index roundf(rand() / RAND_MAX * 90) (PC 0x3a978e), 0 = "RIP"
			const char* text = "New Reward!";
			if (taunts)
				text = kTaunts[std::clamp((int)std::lround(rnd01() * 90.f), 0, 90)];
			if (auto t = Label::createWithBMFont(goldFont, text))
			{
				t->setScale(1.2f);
				t->setPosition(0.f, 5.f);
				t->setAnchorPoint({0.5f, 0.f});
				root->addChild(t);
			}
		}
		else if (auto spr = Sprite::createWithSpriteFrameName("GJ_newBest_001.png"))
		{
			root->addChild(spr);
			spr->setAnchorPoint({0.5f, 0.f});
		}
	}
	if (auto label = Label::createWithBMFont(bigFont, fmt::format("{}%", _lastDeathPercent)))
	{
		label->setAnchorPoint({0.5f, 1.f});
		label->setScale(1.1f);
		label->setPosition(0.f, -4.f);
		root->addChild(label);
	}
	if (rewards > 0)
	{
		const float xShift = (diamonds > 0 && orbs > 0) ? -20.f : -5.f;
		if (diamonds > 0)
		{
			auto l = Label::createWithBMFont(bigFont, fmt::format("+{}", diamonds));
			auto s = Sprite::createWithSpriteFrameName("GJ_bigDiamond_001.png");
			if (l && s)
			{
				l->setScale(0.6f);
				root->addChild(l);
				s->setAnchorPoint({0.f, 0.5f});
				s->setScale(0.55f);
				root->addChild(s);
				if (!demonKey)
					GameToolbox::playEffect("gold02.ogg");
				const float lw = l->getContentSize().width * l->getScale();
				const float x = orbs > 0 ? 40.f : -((lw + 1.f + s->getContentSize().width * s->getScale()) * 0.5f - lw * 0.5f);
				l->setPosition(x + xShift, -62.f);
				s->setPosition(l->getPosition() + Vec2(lw * 0.5f + 1.f, -1.f));
			}
		}
		if (orbs > 0)
		{
			auto l = Label::createWithBMFont(bigFont, fmt::format("+{}", orbs));
			auto s = Sprite::createWithSpriteFrameName("currencyOrbIcon_001.png");
			if (l && s)
			{
				l->setScale(0.6f);
				root->addChild(l);
				s->setAnchorPoint({0.f, 0.5f});
				root->addChild(s);
				GameToolbox::playEffect("magicExplosion.ogg");
				const float lw = l->getContentSize().width * l->getScale();
				const float x = diamonds > 0 ? -40.f : -((lw + 5.f + s->getContentSize().width * s->getScale()) * 0.5f - lw * 0.5f);
				l->setPosition(x + xShift, -62.f);
				s->setPosition(l->getPosition() + Vec2(lw * 0.5f + 5.f, -0.5f));
			}
		}
		// the flight starts at the player's (0,0) in world space (player1->convertToWorldSpace(CCPointZero))
		const Vec2 start = m_pHudLayer->convertToNodeSpace(_player1->convertToWorldSpace(Vec2(0.f, 0.f)));
		// Every node of the reward layer is built on the HUD ActionManager: its exit callback respawns the player, and
		// resetLevel's global removeAllActions would otherwise kill the counters' slide-out.
		auto dir = Director::getInstance();
		ActionManager* mainActions = dir->getActionManager();
		AX_SAFE_RETAIN(mainActions);
		dir->setActionManager(hudActions());
		auto crl = CurrencyRewardLayer::create(orbs, 0, 0, diamonds, demonKey ? 9 : 0, demonKey ? 1 : 0, 0, 0, start, 0, 0.f, 0.9f);
		dir->setActionManager(mainActions);
		AX_SAFE_RELEASE(mainActions);
		if (crl)
		{
			m_pHudLayer->addChild(crl, 101);
			if (demonKey)
				GameToolbox::playEffect("secretKey.ogg");
			if (!noRetry)
				crl->_delegate = [this](CurrencyRewardLayer*) { currencyWillExit(); };
		}
	}
	root->setScale(0.01f);
	root->setActionManager(hudActions());
	root->runAction(Sequence::create(EaseElasticOut::create(ScaleTo::create(0.4f, 1.f), 0.6f), DelayTime::create(hold),
									 EaseIn::create(ScaleTo::create(0.2f, 0.01f), 2.f), Hide::create(), RemoveSelf::create(), nullptr));
	if (rewards > 0)
		if (auto dim = LayerColor::create(Color32(0, 0, 0, 0)))
		{
			m_pHudLayer->addChild(dim, 99);
			dim->setActionManager(hudActions());
			dim->runAction(Sequence::create(FadeTo::create(0.3f, 100), DelayTime::create(hold + 0.3f), FadeTo::create(0.4f, 0),
											RemoveSelf::create(), nullptr));
		}
}

ax::ActionManager* PlayLayer::hudActions()
{
	if (!_hudActions)
	{
		_hudActions = new ActionManager();
		Director::getInstance()->getScheduler()->scheduleUpdate(_hudActions, Scheduler::PRIORITY_SYSTEM, false);
	}
	return _hudActions;
}

// AppDelegate::bgScale (:77139) = CCDirector::getScreenScaleFactorMax = max(winW / 480, winH / 320)
float PlayLayer::bgScale() const
{
	const auto win = Director::getInstance()->getVisibleSize();
	return std::max(win.width / 480.f, win.height / 320.f);
}

void PlayLayer::updateCamera(float dt)
{
	// Per-frame visuals only: the camera POSITION is stepped per substep in stepCamera (GD).
	auto winSize = Director::getInstance()->getVisibleSize();
	PlayerObject* player = _player1;
	// updateCameraBGArt (:430998-431006): the delta is of the view CENTRE - previous camera + half the previous
	// zoomed screen minus the current one + half the current (+656 old zoom, +328 new); camD = -that
	const float zNow = cameraZoom(), zOld = _lastRenderedZoom > 0.f ? _lastRenderedZoom : zNow;
	const float camDX = (m_obCamPos.x + winSize.width / zNow * 0.5f) - (_lastRenderedCamX + winSize.width / zOld * 0.5f);
	_lastRenderedCamX = m_obCamPos.x;
	const float camDY = (m_obCamPos.y + winSize.height / zNow * 0.5f) - (_lastRenderedCamY + winSize.height / zOld * 0.5f);
	_lastRenderedCamY = m_obCamPos.y;
	_lastRenderedZoom = zNow;
	(void)player;

	// camera shake: active while the duration is positive; it counts down by the frame time
	const bool shaking = _shakeDuration > 0.f;
	_shakeClock += _lastFrameDt;
	if (shaking)
	{
		_shakeDuration -= _lastFrameDt;
		if (_shakeLast < 0.0 || _shakeInterval <= 0.f || _shakeClock - _shakeLast > _shakeInterval)
		{
			_shakeLast = _shakeClock;
			auto rnd = []() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
			float sx, sy;
			if (_shakeCorners)
			{
				sx = rnd() > 0.5f ? 1.f : -1.f;
				sy = rnd() <= 0.5f ? -1.f : 1.f;
			}
			else
			{
				const float a = rnd(), b = rnd();
				sx = a + a - 1.f;
				sy = b + b - 1.f;
			}
			_shakeOffset = ax::Vec2(sx * _shakeStrength, sy * _shakeStrength);
		}
	}
	const ax::Vec2 shakeOff = shaking ? _shakeOffset : ax::Vec2(0.f, 0.f);

	// updateCameraBGArt (:430989) uses the un-shaken camera; our BG moves with this layer, so the shake is added back.
	// It moves by the camera delta x 0.1, x turned by the mirror flip, wrapping every texture width into (-w, 0].
	{
		const float flipF = 1.f - 2.f * _flipValue;
		const float bs = bgScale();
		// x += d.x * speedX * zoom * flip, y += d.y * speedY * zoom (:431010-431013; speeds +692/+696, 0.1)
		_bgScreenPos.x -= camDX * _cf[173] * zNow * flipF;
		_bgScreenPos.y -= camDY * _cf[174] * zNow;
		// the middleground (:431020-431058)
		if (_mg)
		{
			const float v24 = std::fabs(zNow);
			const float v25 = 1.f - (1.f - v24) * 0.300000012f;   // (play: the editor uses the layer's y scale)
			const float v27 = v25 * 1.2f;
			const float v28 = _mg->m_scale == v27 ? 0.f : _mg->scaleGround(v27);
			const float v29 = ((-camDX * _cf[175]) * (zNow / v27)) * flipF + v28 * 0.5f;
			const float v20 = _cf[176];
			const float v30 = (_mg->m_yOffset + _cf[151]) * ((1.f - v20) + zNow * v20) - m_obCamPos.y * v20;
			_mg->setPosition(ax::Vec2(0.f, v30));
			float x = v29 + _mg->m_ground1->getPositionX();
			const float w = _mg->m_textureWidth;
			while (x < -w) x += w;
			while (x > 0.f) x -= w;
			if (cameraAngle() != 0.f) x -= w;
			_mg->updateGroundPos(ax::Vec2(x, _mg->m_ground1->getPositionY()));
		}
		const float period = 512.f * bs;
		_bgScreenPos.x = std::fmod(_bgScreenPos.x, period);
		if (_bgScreenPos.x > 0.f) _bgScreenPos.x -= period;
		// our sprite is centred on a 10-tile rect starting at texture column 0 (see init): centre = left + 5 tiles
		// (screen-space: under the zoomed layer it is placed in screen units / zoom and counter-scaled)
		const float z = cameraZoom();
		m_pBG->setScale(bs / z);
		// One tile further left than GD's wrapped x (periodic, so nothing moves): GD covers a turned screen through its
		// shader layer's 100-unit margin (:434084), without which a turned view shows the clear colour in a corner.
		m_pBG->setPosition(m_obCamPos + shakeOff + ax::Vec2(_bgScreenPos.x - period + 5120.f * 0.5f * bs, _bgScreenPos.y) / z);
	}
	// Ground x (:431183-431199): node x - camDelta * (1 - 2 * flip), wrapped into (-w, 0]; the ceiling gets the
	// floor's x. Colours every frame (updateLevelColors :418700): body 1001, grass 1009, line 1002.
	{
		// :431172-431180: while the zoom differs from the last frame's, both ground layers are scaled to it
		// (scaleGround); the width gained shifts the scroll by half of it (:431184)
		float gain = 0.f;
		if (_bottomGround->getScaleX() != zNow)
		{
			gain = _bottomGround->scaleGround(zNow);
			_ceiling->scaleGround(zNow);
		}
		const float gx = _bottomGround->scrollGround(-camDX * (1.f - 2.f * _flipValue) + gain * 0.5f, _flipValue);
		_ceiling->setGroundX(gx);
		auto chan = [this](int id, ax::Color32 def) { auto it = _colorChannels.find(id); return it != _colorChannels.end() ? it->second.shown() : def; };
		ax::Color32 body = chan(1001, ax::Color32(0, 102, 255, 255)), grass = chan(1009, ax::Color32(0, 102, 255, 255));
		ax::Color32 line = chan(1002, ax::Color32::white);
		if (colorFlashVisible())   // GJBaseGameLayer::visitWithColorFlash :433457 (black stays black)
		{
			auto flashCol = [](ax::Color32 c) { return (c.r || c.g || c.b) ? PlayLayer::colorFlashTransform(c) : c; };
			body = flashCol(body);
			grass = flashCol(grass);
		}
		bool lineAdd = true;
		uint8_t lineOp = 255;
		if (auto it = _colorChannels.find(1002); it != _colorChannels.end())
		{
			lineAdd = it->second._blending;
			lineOp = (uint8_t)std::clamp((int)(it->second._opacity), 0, 255);   // (unsigned)(opacity * 255) :418742
		}
		for (GroundLayer* g : {_bottomGround, _ceiling})
		{
			g->updateGroundColors(body, grass);
			g->updateLine(line, lineOp, lineAdd);
		}
		if (_mg)
		{
			for (int k = 0; k < 2; k++)
			{
				const int ch = k == 0 ? 1013 : 1014;
				auto it = _colorChannels.find(ch);
				const ax::Color32 c = it != _colorChannels.end() ? it->second.shown() : ax::Color32(0, 102, 255, 255);
				const float op = it != _colorChannels.end() ? it->second.shownOpacity() / 255.f : 1.f;
				const bool first = k == 0;
				if (!first && !_mg->m_ground2) continue;
				_mg->updateGroundColor(c, first);
				_mg->updateGroundOpacity((uint8_t)(unsigned)(op * 255.f), first);
				_mg->updateBlend(it != _colorChannels.end() && it->second._blending, first);
			}
		}
	}
	// GD has no camera node: the layer moves by -camera (+shake). GJBaseGameLayer::updateCamera end (:450817): scale = zoom,
	// position -(camera + shake) * zoom; the Camera Rotate angle is a local rotation about the world point under the centre.
	{
		const float z = cameraZoom();
		setScale(z);
		setPosition(-(this->m_obCamPos + shakeOff) * z);
		cameraFollow->setPosition(m_obCamPos + shakeOff);
		cameraFollow->setScale(1.f / z);
		if (_gradScreenBelow)
		{
			_gradScreenBelow->setPosition(m_obCamPos + shakeOff);
			_gradScreenBelow->setScale(1.f / z);
		}
		if (_gravityFxLayer)
		{
			_gravityFxLayer->setPosition(m_obCamPos + shakeOff);
			_gravityFxLayer->setScale(1.f / z);
		}
		const float ang = cameraAngle();
		if (ang != 0.f)
		{
			const ax::Vec2 c = m_obCamPos + shakeOff + ax::Vec2(winSize.width * 0.5f, winSize.height * 0.5f) / z;
			ax::Mat4 m, r;
			ax::Mat4::createTranslation(c.x, c.y, 0.f, &m);
			ax::Mat4::createRotationZ(-AX_DEGREES_TO_RADIANS(ang), &r);
			m.multiply(r);
			m.translate(-c.x, -c.y, 0.f);
			setAdditionalTransform(&m);
			_camRotated = true;
		}
		else if (_camRotated)
		{
			setAdditionalTransform(nullptr);
			_camRotated = false;
		}
	}

	// Ground nodes (updateCameraBGArt :431201-431232, screen space): floor at max((H/2 + 1 - h/2)*f, (91 - camY - shakeY) * zoom),
	// ceiling at H - (H/2 - h/2 + 1)*f. v55 = half the extra height of the screen rect turned by the camera angle (preUpdateVisibility :452607).
	const float H = winSize.height, h = _bandHeight, f = _groundFactor;
	const float zg = cameraZoom();
	float v55 = 0.f;
	if (const float ang = cameraAngle(); ang != 0.f)
	{
		const float r = ang * 0.017453f;
		v55 = (winSize.width * std::fabs(std::sin(r)) + H * std::fabs(std::cos(r)) - H) * 0.5f;
	}
	const float v56 = v55 + H;
	const float floorScreen = std::max(((H * 0.5f + (1.f - h * 0.5f)) + v55) * f - v55, (91.f - (m_obCamPos.y + shakeOff.y)) * zg);
	const float ceilScreen = v56 - (v56 - (H * 0.5f + (h * 0.5f - 1.f))) * f;
	_bottomGround->setPositionY(floorScreen);
	// (GJGroundLayer +0x1c8 on-screen AND +0x1c9 shown - the Options 161 flag, updateCameraBGArt 0x?/toggleGroundVisibility 0x3b3700)
	_bottomGround->setVisible(floorScreen > -v55 && _groundShown);
	_ceiling->setPositionY(ceilScreen);
	_ceiling->setVisible(f > 0.f && ceilScreen < v56 && _groundShown);

	// GJBaseGameLayer::visit (2.2091 0x351210), camera not turned: the BG is drawn only from the floor - 1 up to the
	// ceiling + 1, its texture unmoved; below the ground the black clear colour shows. The turned-camera branch is not ported.
	if (ang0Bg(floorScreen, ceilScreen, H, shakeOff, zg)) _bgCropped = true;
	else if (_bgCropped)
	{
		_bgCropped = false;
		m_pBG->setTextureRect(Rect(0, -1024, 1024 * 5, 1024 * 3));
	}

	// The HUD is GD's UILayer (neither zoomed nor turned); here a child of the camera layer, so it gets the exact
	// inverse of the camera transform (rotate back about the same point, then 1 / zoom from the camera corner)
	{
		const float z = cameraZoom();
		const ax::Vec2 corner = this->m_obCamPos + shakeOff;
		// T(c) * R(ang) * T(corner - c) * S(1/z) == T(c + R(corner - c)) * R(ang) * S(1/z): a node at that position, turned
		// by ang about its origin. Node properties, not a forced transform (that is rebuilt without the turn when re-dirtied).
		const float ang = cameraAngle();
		ax::Vec2 pos = corner;
		if (ang != 0.f)
		{
			const ax::Vec2 c = corner + ax::Vec2(winSize.width * 0.5f, winSize.height * 0.5f) / z;
			const float r = AX_DEGREES_TO_RADIANS(ang), cs = std::cos(r), sn = std::sin(r);
			const ax::Vec2 d = corner - c;
			pos = c + ax::Vec2(d.x * cs - d.y * sn, d.x * sn + d.y * cs);
		}
		// GD's UI-object node (+0x3558) sits outside the camera in screen space too: the same inverse transform
		for (ax::Node* n : {static_cast<ax::Node*>(m_pHudLayer), static_cast<ax::Node*>(_uiObjectLayer)})
		{
			n->setAnchorPoint(ax::Vec2(0.f, 0.f));
			n->setPosition(pos);
			n->setScale(1.f / z);
			n->setRotation(-ang);   // axmol: positive = clockwise; createRotationZ(+ang) was counter-clockwise
		}
	}
	if (_glitter) _glitter->setPosition(m_obCamPos + winSize / 2);
	// mirrored (direction -1): the whole object layer renders mirrored about the screen centre
	_objectLayer->setScaleX(_flipDir);
	_objectLayer->setPositionX(_flipDir == -1.f ? 2.f * m_obCamPos.x + winSize.width : 0.f);
}

// the band of GJBaseGameLayer::visit (see updateCamera): screen y y0 .. y1 of the sprite whose texture bottom row (512 of ours)
// sits at _bgScreenPos.y. False with a turned camera.
bool PlayLayer::ang0Bg(float floorScreen, float ceilScreen, float H, ax::Vec2 shakeOff, float z)
{
	if (cameraAngle() != 0.f) return false;
	const float bs = bgScale();
	const float y0 = (_bottomGround->isVisible() ? std::max(floorScreen, 0.f) : 0.f) - 1.f;
	const float y1 = std::max(y0, ((_ceiling->isVisible() && ceilScreen < H) ? ceilScreen : H) + 1.f);
	const Rect rect(0.f, 512.f - (y1 - _bgScreenPos.y) / bs, 1024.f * 5, (y1 - y0) / bs);
	if (!_bgCropped || !rect.equals(m_pBG->getTextureRect())) m_pBG->setTextureRect(rect);
	m_pBG->setPositionY(m_obCamPos.y + shakeOff.y + (y0 + y1) * 0.5f / z);
	return true;
}

// PlayLayer::updateInvisibleBlock (:91356-91440), called from updateVisibility (:96028): near-transparent around the
// player, fading in towards the far right; the edge fade is getRelativeMod (:91303, k 0.014286 left / 0.02 right).
void PlayLayer::updateInvisibleBlock(GameObject* obj)
{
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const float halfW = win.width * 0.5f;          // +11008 (zoom 1)
	const float camLeft = m_obCamPos.x;            // +1028
	const float camCentre = camLeft + halfW;       // +11004
	const float v16 = win.width * 0.5f - 75.f;
	const float v18 = (win.width - (v16 + 110.f)) - 90.f;

	// a2[176] = +704 m_fadeMargin: a wide object is measured from its near edge - the getObjectTextureRect margin
	// updateEdgeFade just refreshed (width/2 - 15 for a rotated rect wider than 30, kept once written)
	const float margin = obj->_fadeMargin;
	const float x = obj->getRealPosition().x;
	const float px = x <= camCentre ? x + margin : x - margin;

	float rel;
	{
		const bool left = px <= camCentre;
		const float k = left ? 0.014286f : 0.02f;
		const float d = left ? camCentre - px : (px - camLeft) - halfW;
		rel = (halfW - d) * k;
		rel = rel < 0.f ? 0.f : (rel > 1.f ? 1.f : rel);
	}
	const float v19 = rel * 255.f;
	const bool le = px <= camLeft + (v16 + 110.f);
	float a5 = le ? (v16 - 30.f) : v18;
	const float v21 = le ? (camLeft + v16) - px : (px - camLeft) - (v16 + 110.f);
	if (a5 < 1.f) a5 = 1.f;
	float v22 = v21 / a5;
	v22 = v22 >= 1.f ? 1.f : (v22 <= 0.f ? 0.f : v22);
	const float op = std::min((v22 * 0.95f + 0.05f) * 255.f, v19);
	const float glow = std::min((v22 * 0.85f + 0.15f) * 255.f, v19);

	const auto bg = _colorChannels.contains(1000) ? _colorChannels[1000].shown() : ax::Color32::white;
	ax::Color32 a7 = ax::Color32::white;   // word_98116C
	if (static_cast<float>(bg.r + bg.g + bg.b) < 150.f && _colorChannels.contains(1007)) a7 = _colorChannels[1007].shown();
	const float o = static_cast<float>(static_cast<uint8_t>(op)) / 255.f;
	ax::Color32 col = _glowLightBG;   // +11040
	if (o > 0.8f)
	{
		// GJEffectManager::getMixedColor(a, b, t) = a*t + b*(1-t)
		const float t = (1.f - (o - 0.8f) / 0.2f) * 0.3f + 0.7f;
		auto mix = [&](uint8_t A, uint8_t B) {
			const float v = (1.f - t) * B + A * t;
			return static_cast<uint8_t>(v > 255.f ? 255.f : (v <= 0.f ? 0.f : v));
		};
		col = ax::Color32(mix(_glowLightBG.r, a7.r), mix(_glowLightBG.g, a7.g), mix(_glowLightBG.b, a7.b), 255);
	}
	obj->_effectOpacityMultipler = static_cast<float>(static_cast<uint8_t>(op)) / 255.f;
	obj->_invisGlowOpacity = static_cast<float>(static_cast<uint8_t>(glow)) / 255.f;
	obj->_invisColor = col;
	obj->_invisActive = true;
}

// GameObject::customSetup's m_intrinsicDontFade / m_isSolidColorBlock ids, read out of the PC 2.2081 binary by
// emulating customSetup for every id (tools/gd_customsetup_emu.py).
bool PlayLayer::isIntrinsicDontFade(int id)
{
	switch (id)
	{
	case 90: case 91: case 92: case 93: case 94: case 95: case 96:
	case 207: case 208: case 209: case 210: case 211: case 212: case 213:
	case 309: case 311: case 331: case 333: case 472: case 473: case 474:
	case 687: case 688: case 693: case 694: case 1747: case 1748:
		return true;
	default:
		return false;
	}
}

bool PlayLayer::isSolidColorBlock(int id)
{
	switch (id)
	{
	case 207: case 208: case 209: case 210: case 211: case 212: case 213: case 331: case 333: case 693: case 694:
		return true;
	default:
		return false;
	}
}

// The edge fade (updateVisibility :96052-96064): the side applyEnterEffect picks, its mod measured at x -+ the
// object's fade margin, times 255. Runs BEFORE obj->update(), which applies the opacity.
void PlayLayer::updateEdgeFade(GameObject* obj)
{
	if (_editorView)   // (LevelEditorLayer::updateVisibility 0x3f63b0 has no edge fade)
	{
		obj->_effectOpacityMultipler = 1.f;
		return;
	}
	const Vec2 objPos = obj->getRealPosition();   // == getStartPosition + _startPosOffset, or the UI pin
	// GD measures both edges on the ZOOMED view: +10996 = winW / objectLayer scale (preUpdateVisibility :452589),
	// getRelativeModNew (:91043) / the side test (:95966, +11008 = half of it)
	const float camX = m_obCamPos.x, W = Director::getInstance()->getVisibleSize().width / cameraZoom();
	const bool left = obj->_enterLatchRight == -1 && (obj->_enterLatchLeft != -1 || objPos.x <= camX + W * 0.5f);
	// getObjectTextureRect (:165021-165097): swap only at exactly +-90/+-270, the diagonal at angles but 0/+-180;
	// margin +704 = w/2 - 15 only when w > 30, never cleared. These ids (customSetup +1040): vfunc 656's rect, no +704
	const int fid = obj->getID();
	const bool rectFromObject = fid == 925 || fid == 926 || (fid >= 1019 && fid <= 1021) || fid == 1049 ||
								fid == 1120 || (fid >= 1122 && fid <= 1127) || (fid >= 1132 && fid <= 1139) || fid == 1170 ||
								(fid >= 1241 && fid <= 1246) || (fid >= 1758 && fid <= 1763) || (fid >= 4401 && fid <= 4539);
	const ax::Size rs = gdObjectRectSize(obj);
	if (!rectFromObject && rs.width > 30.f) obj->_fadeMargin = rs.width * 0.5f - 15.f;
	const float margin = rectFromObject ? 0.f : obj->_fadeMargin;
	const float fx = left ? objPos.x + margin : objPos.x - margin;
	const float fade = clampf(left ? (fx - camX) / 70.f : (camX + W - fx) / 70.f, 0.f, 1.f);
	// updateVisibility :96038-96053: ignoreFade or side code -14 -> opacity 255; code -15: applyCustomEnterEffect sets it;
	// m_intrinsicDontFade ids stay opaque under the default effect (-2) unless a solid colour block drawn blending.
	if (enterCode(obj, left) == -15 && !obj->_ignoreFade)
	{
		obj->_effectOpacityMultipler = obj->_ignoreEnter ? 1.f : applyCustomEnterEffect(obj, !left, true);
		if (obj->_invisibleBlock) updateInvisibleBlock(obj);
		if (obj->_animHidden || obj->_destroyed || obj->_isHide) obj->_effectOpacityMultipler = 0.f;
		return;
	}
	bool opaque = obj->_ignoreFade || enterCode(obj, left) == -14;
	if (!opaque && isIntrinsicDontFade(obj->getID()))
	{
		const short latch = left ? obj->_enterLatchLeft : obj->_enterLatchRight;
		const int code = enterCode(obj, left);
		const bool blending = GameObject::channelBlends(obj->_mainColor) || GameObject::channelBlends(obj->_secColor);
		opaque = (!isSolidColorBlock(obj->getID()) || !blending) && (latch == -2 || latch == -1) && code == -2;
	}
	obj->_effectOpacityMultipler = opaque ? 1.f : fade;
	if (obj->_invisibleBlock) updateInvisibleBlock(obj);
	// makeInvisible / destroyObject / key 135 "Hide", which activateObject (:169462) never shows
	if (obj->_animHidden || obj->_destroyed || obj->_isHide) obj->_effectOpacityMultipler = 0.f;
}

// ======================================== enter channels + custom enter effects + area tint ========================
namespace
{
	// GameToolbox::multipliedColorValue: (unsigned)(a + (b - a) * t) per component, b once t >= 1
	ax::Color32 mulColor(ax::Color32 a, ax::Color32 b, float t)
	{
		if (t >= 1.f) return b;
		auto l = [t](uint8_t x, uint8_t y) {
			return static_cast<uint8_t>(static_cast<unsigned>(static_cast<float>(x) + static_cast<float>(y - x) * t));
		};
		return {l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), b.a};
	}
	// GameToolbox::getMultipliedHSV (:43304)
	GDHSV mulHSV(const GDHSV& hsv, float t)
	{
		GDHSV r = hsv;
		r.h = hsv.h * t;
		r.s = hsv.sChecked ? t * hsv.s : (1.f - t) + t * hsv.s;
		r.v = hsv.vChecked ? t * hsv.v : (1.f - t) + t * hsv.v;
		return r;
	}
	GDHSV parseHSV(const std::string* s)
	{
		GDHSV h;
		if (!s) return h;
		auto p = GameToolbox::splitByDelimStringView(*s, 'a');
		if (p.size() >= 5)
		{
			h.h = GameToolbox::stof(p[0]);
			h.s = GameToolbox::stof(p[1]);
			h.v = GameToolbox::stof(p[2]);
			h.sChecked = GameToolbox::stoi(p[3]);
			h.vChecked = GameToolbox::stoi(p[4]);
		}
		return h;
	}
	// getEnterEasingValue (:419172), as BaseGameLayer's area moves read it
	float enterEaseValue(int type, float rate, float v)
	{
		if (type == 0) return v;
		if (type == 3 || type == 7 || type == 8 || type == 9) return PlayLayer::gdEasedValue(v, type, rate);
		const int k = std::clamp(static_cast<int>(v * 100.f), 0, 100);
		const float t0 = PlayLayer::gdEasedValue(static_cast<float>(k) / 100.f, type, rate);
		const float t1 = k < 100 ? PlayLayer::gdEasedValue(static_cast<float>(k + 1) / 100.f, type, rate) : t0;
		return t0 + (t1 - t0) * (v - static_cast<float>(k) * 0.01f) * 100.f;
	}
}

// applyCustomEnterEffect runs twice per walked object per frame: each effect's keys are decoded once (CustomEnterFx)
// when the channel lists change.
namespace
{
	struct CustomEnterFx
	{
		const GameObject* t = nullptr;
		int id = 0, easeType = 0, tintIdx = 0;
		float length = 0, lengthVar = 0, offset = 0, offsetVar = 0, deadzone = 0, easeRate = 2.f;
		bool xy = false, detailOnly = false, mainOnly = false, hsv = false;
		float mx = 0, mxVar = 0, my = 0, myVar = 0, md = 0, mdVar = 0, ang = 0, angVar = 0, tintAmt = 0;
		float rot = 0, rotVar = 0, sx = 0, sxVar = 0, sy = 0, syVar = 0;
		const std::string* hsvStr = nullptr;
	};
	CustomEnterFx decodeCustomEnter(GameObject* to)
	{
		auto* t = static_cast<EffectGameObject*>(to);
		CustomEnterFx e;
		e.t = to;
		e.id = t->getID();
		e.length = t->pF(222); e.lengthVar = t->pF(223); e.offset = t->pF(220); e.offsetVar = t->pF(221);
		e.deadzone = t->pF(282);
		e.easeType = t->pI(242);
		e.easeRate = t->pF(243, 2.f);
		e.xy = t->pB(241);
		e.mx = t->pF(237); e.mxVar = t->pF(238); e.my = t->pF(239); e.myVar = t->pF(240);
		e.md = t->pF(218); e.mdVar = t->pF(219); e.ang = t->pF(231); e.angVar = t->pF(232);
		e.detailOnly = t->pB(66); e.mainOnly = t->pB(65);
		e.tintIdx = t->pI(260);
		e.hsv = t->pB(278);
		e.hsvStr = t->pS(49);
		e.tintAmt = t->pF(265);
		e.rot = t->pF(270); e.rotVar = t->pF(271);
		e.sx = t->pF(233); e.sxVar = t->pF(234); e.sy = t->pF(235); e.syVar = t->pF(236);
		return e;
	}
	std::unordered_map<int, std::vector<CustomEnterFx>> s_customEnterFx[2];
	bool s_customEnterFxDirty = true;
	// object sleeping: enter channels whose code / custom effect list changed since the last walk (bit = channel 0..100);
	// the walk's start (scanSleepInputs) wakes only those channels' records.
	uint64_t s_pendEnterWake[2] = {};
}

// (an enter channel's code / effects changed: see s_pendEnterWake. Channel 0 is nearly every object's: wakeAll; so with
// lazy combinations, whose cluster checks read the epoch inside the ticks)
static void wakeEnterChannel(BaseGameLayer* L, int ch)
{
	if (L->_lazyOn || ch <= 0 || ch > 100)
	{
		L->wakeAll();
		return;
	}
	s_pendEnterWake[ch >> 6] |= 1ull << (ch & 63);
	odwake::touch(9);
}

void PlayLayer::resetEnterCodes()
{
	s_customEnterFxDirty = true;
	for (auto& side : _enterCodes) std::fill(std::begin(side), std::end(side), -2);
	wakeAll();   // (object sleeping: the edge codes changed)
	_customEnter[0].clear();
	_customEnter[1].clear();
}

int PlayLayer::enterCode(const GameObject* obj, bool left) const
{
	// preUpdateVisibility :95977: a UI object's enter code is forced to -14 on BOTH sides before the fade /
	// enter animation is applied - it never edge-fades and never plays an enter effect (GD set v45 = v47 = -14).
	if (obj->_isUIObject) return -14;
	return _enterCodes[left ? 0 : 1][std::clamp<int>(obj->_enterChannel, 0, 100)];
}

// GJBaseGameLayer::updateActiveEnterEffect (:467525-467620)
void PlayLayer::updateActiveEnterEffect(GameObject* trigObj)
{
	s_customEnterFxDirty = true;
	auto* t = static_cast<EffectGameObject*>(trigObj);
	int code = -2;
	switch (t->getID())
	{
	case 23: code = -6; break;     // from below
	case 24: code = -5; break;     // from above
	case 25: code = -7; break;     // from the left
	case 26: code = -8; break;     // from the right
	case 27: code = -3; break;     // scale up
	case 28: code = -4; break;     // scale down from 1.75
	case 55: code = -11; break;    // random angle
	case 56: code = -10; break;
	case 57: code = -9; break;
	case 58: code = -12; break;
	case 59: code = -13; break;
	case 1915: code = -14; break;  // no enter effect and no edge fade
	case 3017: case 3018: case 3019: case 3020: case 3021: code = -15; break;   // custom
	default: break;                // 22: none
	}
	const int ch = t->pI(344);     // +1828: the enter channel it sets
	const int mode = t->pI(217);   // +1636: 0 both sides, 1 enter (right) only, 2 exit (left) only
	if (ch < 0 || ch > 100) return;
	auto apply = [&](int side) {
		_enterCodes[side][ch] = code;
		wakeEnterChannel(this, ch);   // (object sleeping: that channel's code / effects changed)
		if (code != -15)
		{
			_customEnter[side].erase(ch);   // removeCustomEnterEffects
			return;
		}
		// addCustomEnterEffect (:467371): an effect ID replaces the instance that has it
		auto& list = _customEnter[side][ch];
		if (const int eid = t->pI(225); eid > 0)
			for (auto it = list.begin(); it != list.end(); ++it)
				if (static_cast<EffectGameObject*>(*it)->pI(225) == eid)
				{
					if (*it == trigObj) return;   // the same trigger again: its values reloaded (they are its own)
					list.erase(it);
					break;
				}
		list.push_back(trigObj);
	};
	if (static_cast<unsigned>(mode) <= 1u) apply(1);
	if ((mode & ~2) == 0) apply(0);
}

// GJBaseGameLayer::stopCustomEnterEffect (:467641-467704), trigger 3023: Effect ID (key 225) 0 clears the selected
// side(s) of the whole channel, else only the instance with that id goes; an emptied channel's code resets to -2.
void PlayLayer::stopCustomEnterEffect(GameObject* trigObj)
{
	s_customEnterFxDirty = true;
	auto* t = static_cast<EffectGameObject*>(trigObj);
	int ch = t->pI(344);           // +1828: enter channel (":467659-467661: > 100 -> 0")
	if (ch > 100) ch = 0;
	if (ch < 0) return;
	const int mode = t->pI(217);   // the same side selector updateActiveEnterEffect uses
	const int eid = t->pI(225);    // +1788: the Effect ID to remove (0 = the whole channel)
	auto apply = [&](int side) {
		auto it = _customEnter[side].find(ch);
		if (it == _customEnter[side].end()) return;
		auto& list = it->second;
		if (eid <= 0)
			list.clear();
		else
			for (auto i = list.begin(); i != list.end(); ++i)
				if (static_cast<EffectGameObject*>(*i)->pI(225) == eid) { list.erase(i); break; }
		if (list.empty())
		{
			_enterCodes[side][ch] = -2;
			wakeEnterChannel(this, ch);
			_customEnter[side].erase(it);
		}
	};
	if (static_cast<unsigned>(mode) <= 1u) apply(1);
	if ((mode & ~2) == 0) apply(0);
}

// PlayLayer::applyCustomEnterEffect (:90646-90950): each custom effect measures how far the object is inside the side's screen edge
// over its length (+ variance), with a deadzone. fadeOnly: just the opacity factor (updateEdgeFade, before the colours are set).
float PlayLayer::applyCustomEnterEffect(GameObject* obj, bool right, bool fadeOnly)
{
	const Vec2 objPos = obj->getRealPosition();
	const float camX = m_obCamPos.x, W = Director::getInstance()->getVisibleSize().width / cameraZoom();
	const float edge = right ? camX + W : camX;
	const float sign = right ? -1.f : 1.f;
	const int vi = varianceIndex(obj);
	seedVariance();

	float op = 1.f;
	Vec2 off(0.f, 0.f);
	bool moved = false, active = false;
	// 2.2081 0x3b0970: the rotate accumulator ([rsp+0x34]) starts at 1.0, not 0 - an object under an active Enter
	// Rotate is turned one extra degree (setRRotation(1 + sum)); scale X/Y (xmm7/xmm6) start at 1
	float rotAcc = 1.f, sclX = 1.f, sclY = 1.f;
	bool rotated = false, scaled = false;
	ax::Color32 tintCol;
	bool tint = false, tintHsv = false, tintMain = true, tintDetail = true;
	float tintT = 1.f;
	GDHSV tintH;

	auto it = _customEnter[right ? 1 : 0].find(obj->_enterChannel);
	const std::vector<CustomEnterFx>* fxList = nullptr;
	if (it != _customEnter[right ? 1 : 0].end() && !s_customEnterFxDirty)
		if (auto ci = s_customEnterFx[right ? 1 : 0].find(obj->_enterChannel); ci != s_customEnterFx[right ? 1 : 0].end() &&
			ci->second.size() == it->second.size())
			fxList = &ci->second;
	thread_local std::vector<CustomEnterFx> s_tmp;
	if (it != _customEnter[right ? 1 : 0].end() && !fxList)
	{
		s_tmp.clear();
		for (GameObject* to : it->second) s_tmp.push_back(decodeCustomEnter(to));
		fxList = &s_tmp;
	}
	if (fxList)
		for (const CustomEnterFx& e : *fxList)
		{
			const float length = e.length, lengthVar = e.lengthVar, offset = e.offset, offsetVar = e.offsetVar;
			const float deadzone = e.deadzone;
			const float ov = offsetVar != 0.f ? offsetVar * varianceAt(vi, 1) : 0.f;
			const float d = ((objPos.x - (edge + offset)) + ov) * sign;
			const float len = static_cast<float>(static_cast<int>(length + (lengthVar != 0.f ? lengthVar * varianceAt(vi, 0) : 0.f)));
			float v = 0.f;
			const float ratio = d / len;
			if (deadzone == 0.f) { if (ratio >= 1.f || ratio > 0.f) v = ratio; }
			else
			{
				const float r2 = (ratio - deadzone) / (1.f - deadzone);
				if (r2 >= 1.f || r2 > 0.f) v = r2;
			}
			if (v >= 1.f) continue;   // fully inside: this effect is done
			active = true;
			const int easeType = e.easeType;
			const float easeRate = e.easeRate;
			switch (e.id)
			{
			case 3017:   // move
				if (e.xy)
				{
					const float mx = (e.mx + e.mxVar * varianceAt(vi, 8)) * sign;
					const float my = (e.my + e.myVar * varianceAt(vi, 9)) * sign;
					if (mx == 0.f && my == 0.f) break;
					const float k = 1.f - enterEaseValue(easeType, easeRate, v);
					off += Vec2(mx * k, my * k);
					moved = true;
				}
				else
				{
					const float md = e.md + e.mdVar * varianceAt(vi, 10);
					if (md == 0.f) break;
					const float k = md * (1.f - enterEaseValue(easeType, easeRate, v));
					const float rad = (e.ang + e.angVar * varianceAt(vi, 11) - 90.f) * 0.017453f;
					off += Vec2(std::cos(rad) * k, std::sin(rad) * k);
					moved = true;
				}
				break;
			case 3020:   // fade
				if (!obj->_ignoreFade) op *= enterEaseValue(easeType, easeRate, v);
				break;
			case 3021:   // tint (the raw value, not eased)
				tint = true;
				tintMain = !e.detailOnly;    // +1446 detail only
				tintDetail = !e.mainOnly;  // +1445 main only
				tintCol = activeColorForIndex(e.tintIdx);
				tintHsv = e.hsv;
				if (tintHsv) tintH = mulHSV(parseHSV(e.hsvStr), 1.f - v);
				else
				{
					const float amt = e.tintAmt;
					tintT = (1.f - amt) + v * amt;
				}
				break;
			case 3018:   // rotate: key 270 (+0x7dc) + 271 variance (table slot 0x1114 -> 18); (1 - eased) of it
			{
				const float r = e.rot + e.rotVar * varianceAt(vi, 18);
				if (r == 0.f) break;
				rotAcc += (1.f - enterEaseValue(easeType, easeRate, v)) * r;
				rotated = true;
				break;
			}
			case 3019:   // scale: X 233 (+0x764) + 234 var (slot 0x10fc -> 12), Y 235 + 236 var (0x1100 -> 13)
			{
				const float sx = e.sx + e.sxVar * varianceAt(vi, 12);
				const float sy = e.sy + e.syVar * varianceAt(vi, 13);
				if (sx == 0.f && sy == 0.f) break;
				const float k = 1.f - enterEaseValue(easeType, easeRate, v);
				sclX *= (sx - 1.f) * k + 1.f;
				sclY *= (sy - 1.f) * k + 1.f;
				scaled = true;
				break;
			}
			default:
				break;
			}
		}
	if (fadeOnly) return op;

	short& latch = right ? obj->_enterLatchRight : obj->_enterLatchLeft;
	latch = active ? -15 : -1;
	// (the mirror-flip slide on top, as applyEnterEffect's flipAt)
	Vec2 p = objPos + (moved ? off : Vec2(0.f, 0.f));
	if (obj->_screenFlipActive)
		p.x += (Director::getInstance()->getVisibleSize().width - 2.f * (p.x - m_obCamPos.x)) *
			   (_flipDir == -1.f ? 1.f - _flipValue : _flipValue);
	obj->setPosition(p);
	// tail (0x3b1563): setRRotation(rotated ? acc : 0), setRScaleX/Y(scaled ? acc : 1) on every call
	{
		const float want = rotated ? rotAcc : 0.f;
		if (want != obj->_enterRotOff)
		{
			obj->addRotation(want - obj->_enterRotOff);
			obj->_enterRotOff = want;
		}
		if ((scaled || obj->_enterCustomScaled) && !obj->hasAudioScale())
		{
			obj->setScaleX(obj->getStartScale().x * obj->_trScale.x * sclX);
			obj->setScaleY(obj->getStartScale().y * obj->_trScale.y * sclY);
		}
		obj->_enterCustomScaled = scaled;
	}
	if (tint)
	{
		if (tintHsv)
			obj->recolorKinds([&](ax::Color32 c) {
				return GameToolbox::transformColor(c, tintH.h, tintH.s, tintH.v, tintH.sChecked, tintH.vChecked);
			}, tintMain, tintDetail);
		else
			obj->recolorKinds([&](ax::Color32 c) { return mulColor(tintCol, c, tintT); }, tintMain, tintDetail);
	}
	return op;
}

// GJBaseGameLayer::processAreaVisualActions (:470151) -> processAreaEffects(.., 4) -> processAreaTintGroupAction (:427082): after the
// frame's object colours, active objects of the group are lerped (multipliedColorValue, t = (1 - amount) + value * amount) or HSV-shifted by (1 - value); 66 detail, 65 main only.
void PlayLayer::processAreaTints()
{
	if (_areaFx.empty()) return;
	seedVariance();
	for (auto& fx : _areaFx)
	{
		auto* t = static_cast<EffectGameObject*>(fx.trig);
		if (t->getID() != 3010) continue;
		// (the spawn chain's remap captured at activation, as BaseGameLayer's RemapScope)
		const auto oldRemap = t->_activeRemap;
		t->_activeRemap = fx.remap;
		struct Restore { EffectGameObject* t; decltype(oldRemap) r; ~Restore() { t->_activeRemap = r; } } restore_{t, oldRemap};
		AreaCtx a;
		if (!areaContext(fx, _effectFrameDt, a)) continue;
		const ax::Color32 chan = activeColorForIndex(t->pI(260));
		const bool hsvMode = t->pB(278), mainOk = !t->pB(66), detailOk = !t->pB(65);
		const float amt = fx.f[21];   // (the instance value: 3015 edits tween it)
		const GDHSV hsv = hsvMode ? parseHSV(t->pS(49)) : GDHSV{};
		auto git = _groups.find(t->rg(t->_targetGroupId));
		if (git == _groups.end()) continue;
		for (GameObject* o : git->second._objects)
		{
			if (!o || !o->isActive() || o == fx.trig) continue;
			bool flag = false;
			const float v = areaObjectValue(a, o->getRealPosition(), varianceIndex(o), flag);
			if (v >= 1.f) continue;
			wakeObject(o);   // (the tint goes on top of this frame's colour: update() must re-set it next frame)
			if (hsvMode)
			{
				const GDHSV h = mulHSV(hsv, 1.f - v);
				o->recolorKinds([&](ax::Color32 c) {
					return GameToolbox::transformColor(c, h.h, h.s, h.v, h.sChecked, h.vChecked);
				}, mainOk, detailOk);
			}
			else
			{
				const float tt = (1.f - amt) + v * amt;
				o->recolorKinds([&](ax::Color32 c) { return mulColor(chan, c, tt); }, mainOk, detailOk);
			}
		}
	}
}

// PlayLayer::applyEnterEffect (:91072-91290), from updateVisibility (:95963-96034): LEFT edge (exit) while on the left half or latched
// there, else RIGHT; mod = distance from that edge / 70, clamped. The side's code is latched until mod reaches 1 or 0.
void PlayLayer::applyEnterEffect(GameObject* obj)
{
	if (_editorView) return;   // (the editor view: objects sit at their positions)
	// screenFlipObject runs AFTER the enter effect in GD, on the enter-shifted position: every position written here
	// carries the mirror-flip slide, and an x enter offset is scaled by (1 - 2g) too.
	const float flipG = _flipDir == -1.f ? 1.f - _flipValue : _flipValue;
	const float flipW = Director::getInstance()->getVisibleSize().width;
	auto flipAt = [&](Vec2 p) {
		if (obj->_screenFlipActive) p.x += (flipW - 2.f * (p.x - m_obCamPos.x)) * flipG;
		return p;
	};
	const Vec2 objPos = obj->getRealPosition();   // (a UI object's real position is its pinned screen position)
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float camX = m_obCamPos.x, W = winSize.width / cameraZoom();   // (the zoomed view, as updateEdgeFade)
	const bool left = obj->_enterLatchRight == -1 && (obj->_enterLatchLeft != -1 || objPos.x <= camX + W * 0.5f);
	const int code = enterCode(obj, left);
	// :96069: the channel's custom effects (3017-3021) replace the coded effect
	if (code == -15 && !obj->_ignoreEnter)
	{
		applyCustomEnterEffect(obj, !left, false);
		return;
	}
	short& latch = left ? obj->_enterLatchLeft : obj->_enterLatchRight;
	const float mod = clampf(left ? (objPos.x - camX) / 70.f : (camX + W - objPos.x) / 70.f, 0.f, 1.f);

	const bool done = obj->_ignoreEnter || mod == 1.f;
	const Vec2 startScale = Vec2(obj->getStartScale().x * obj->_trScale.x, obj->getStartScale().y * obj->_trScale.y);
	const bool musicScaled = obj->hasAudioScale();   // byte824 && !byte825 (rings AND the music-pulse decorations)
	auto restore = [&]() {
		obj->setPosition(flipAt(objPos));
		if (!musicScaled)
		{
			obj->setScaleX(startScale.x);
			obj->setScaleY(startScale.y);
		}
	};

	// :91097: a -14 (1915) code restarts any other latched effect
	if (latch == -1 || (code == -14 && latch != -14))
	{
		if (done)
		{
			obj->setPosition(flipAt(objPos));
			if (obj->_enterScaled)
			{
				obj->_enterScaled = false;
				if (!musicScaled) { obj->setScaleX(startScale.x); obj->setScaleY(startScale.y); }
			}
			return;
		}
		latch = (short)code;
		const float camCenterY = m_obCamPos.y + winSize.height * 0.5f;
		switch (code)
		{
		case -13: case -12:
			obj->_enterAngle = camCenterY < objPos.y ? 180.f : 0.f;
			if (code == -13) obj->_enterAngle += 180.f;
			break;
		case -11:
		{
			const float r = (float)GameToolbox::randomInt(0, 0x7fffffff) / 2147483648.f;
			obj->_enterAngle = (r + r - 1.f) * 180.f;
			break;
		}
		case -10:
			obj->_enterAngle = camCenterY >= objPos.y ? -45.f : -135.f;
			break;
		case -9:
			obj->_enterAngle = camCenterY >= objPos.y ? 45.f : 135.f;
			break;
		default: break;
		}
	}
	else if (done)
	{
		obj->_enterScaled = true;
		latch = -1;
	}

	switch (latch)
	{
	case -13: case -12: case -11: case -10: case -9:
	{
		const float rad = (obj->_enterAngle - 90.f) * 0.017453f;
		obj->setPosition(flipAt(objPos + Vec2(std::cos(rad), std::sin(rad)) * ((1.f - mod) * 100.f)));
		break;
	}
	case -8: obj->setPosition(flipAt(objPos + Vec2((1.f - mod) * 100.f, 0.f))); break;
	case -7: obj->setPosition(flipAt(objPos + Vec2((1.f - mod) * -100.f, 0.f))); break;
	case -6: obj->setPosition(flipAt(objPos + Vec2(0.f, (1.f - mod) * -100.f))); break;
	case -5: obj->setPosition(flipAt(objPos + Vec2(0.f, (1.f - mod) * 100.f))); break;
	case -4:
		obj->setPosition(flipAt(objPos));
		if (!musicScaled)
		{
			const float f = (1.f - mod) * 0.75f + 1.f;
			obj->setScaleX(startScale.x * f);
			obj->setScaleY(startScale.y * f);
		}
		break;
	case -3:
		obj->setPosition(flipAt(objPos));
		if (!musicScaled)
		{
			obj->setScaleX(startScale.x * mod);
			obj->setScaleY(startScale.y * mod);
		}
		break;
	default:
		restore();
		break;
	}
	if (mod == 0.f)
	{
		obj->_enterScaled = true;
		latch = -1;
	}
}

// The BG-derived colours: GD computes them at the top of updateVisibility, i.e. after the frame's physics.
void PlayLayer::updateLightBGColors(bool stepEffects)
{
	processColors(stepEffects);   // updateVisibility :95827, right before the LBG reads activeColorForIndex(1000/1005)
	// GameToolbox::transformColor(ch1000, 0, -0.2, +0.2) (:95845-95849, additive S/V clamped :43040-43150)
	{
		const ax::Color32 bg = _colorChannels.contains(1000) ? _colorChannels[1000].shown() : ax::Color32::white;
		// AnimatedGameObject glows: transformColor(BG, 0, -0.3, +0.4) (updateVisibility :95990)
		_beastGlowColor = GameToolbox::transformColor(bg, 0.f, -0.3f, 0.4f, true, true);
		_glowLightBG = GameToolbox::transformColor(bg, 0.f, -0.2f, 0.2f, true, true);
		_beastGlowColor.a = _glowLightBG.a = 255;
	}
	// 1007 (LBG) = calculateLightBGColor (:475052-475073) every frame: transformColor(BG, 0, -0.2, +0.2), mixed with P1
	// (1005) by sum/150 when BG r+g+b < 150. GD never force-blends 1007 (only 1005/1006): the level's own flag applies.
	auto& lbg = _colorChannels[1007];
	lbg._color = getLightBG();
	lbg._active = lbg._color;
	lbg._active.a = 255;
	lbg._activeValid = true;
}

// GJBaseGameLayer::positionUIObjects (:444377), once per level from updateSpecialGroupData: each 3613 "UI Settings" trigger lays its
// group out in SCREEN space; addUIObject (:444321) takes each object out of its section. GameObject::update re-asserts _uiPinPos.
void PlayLayer::positionUIObjects()
{
	const ax::Size win = Director::getInstance()->getVisibleSize();
	const float W = win.width, H = win.height;
	const float cx = W * 0.5f, cy = H * 0.5f;        // v9, v11
	const float ry = cy / 160.f, rx = cx / 240.f;    // v12, v13

	// GJBaseGameLayer::getGroup (:422899): the group's object array, empty when unknown (id clamped to 0..9999).
	auto getGroup = [&](int g) -> const std::vector<GameObject*>& {
		static const std::vector<GameObject*> kEmpty;
		g = std::clamp(g, 0, 9999);
		auto it = _groups.find(g);
		return it == _groups.end() ? kEmpty : it->second._objects;
	};
	// GJBaseGameLayer::addUIObject (:444321)
	auto addUIObject = [&](GameObject* o) {
		if (!o || o->_isUIObject) return;
		o->_uiPinPos = o->_startPosition;   // GD stores the pre-layout start position in the +1616 dict
		// GJBaseGameLayer::removeObjectFromSection: the object is no longer reached by the section walk
		if (o->_section >= 0 && (size_t)o->_section < _sectionObjects.size())
		{
			auto& sec = _sectionObjects[o->_section];
			sec.erase(std::remove(sec.begin(), sec.end(), o), sec.end());
			sectionChanged(o->_section);
		}
		o->_section = -1;
		if (o->getParent()) deactivateObject(o);   // already streamed into the object layer: re-stream into the UI node
		o->_isUIObject = true;
		_uiObjects.push_back(o);
		// a UI object takes each of its groups' moves ONCE even when key 57 repeats the group (real GD's behaviour, not
		// located in the decomp): the repeats leave its group list and the group's member list
		for (size_t i = 0; i < o->_groups.size();)
		{
			const int g = o->_groups[i];
			if (std::find(o->_groups.begin(), o->_groups.begin() + i, g) == o->_groups.begin() + i) { i++; continue; }
			o->_groups.erase(o->_groups.begin() + i);
			auto& members = _groups[g]._objects;
			if (auto it = std::find(members.rbegin(), members.rend(), o); it != members.rend()) members.erase(std::next(it).base());
		}
		o->_groupProps.clear();
		o->_groupPropsFor = SIZE_MAX;   // (GameObject::update rebuilds the cached group pointers from _groups)
	};

	// the level's own m_objects array (this+552)
	for (GameObject* obj : _pObjects)
	{
		if (!obj || obj->getID() != 3613)
			continue;
		auto* t = dynamic_cast<EffectGameObject*>(obj);
		if (!t)
			continue;

		const int groupId = t->_targetGroupId;        // key 51 (+1276)
		const int centerId = t->_centerGroupID;       // key 71 (+1280)
		GameObject* main = tryGetMainObject(centerId);
		GameObject* groupParent = this->groupParent(groupId);

		// v7: when the trigger has a group parent the laid-out array is a one-element array holding it
		// (removeAllObjects + addObject), otherwise key 51's own group.
		std::vector<GameObject*> one;
		const std::vector<GameObject*>* targets = nullptr;
		if (groupParent)
		{
			one.push_back(groupParent);
			targets = &one;
		}
		else if (_groups.contains(std::clamp(groupId, 0, 9999)))
			targets = &getGroup(groupId);
		if (!main || !targets || targets->empty())   // GD bails on a null main or an empty target array
			continue;

		const ax::Vec2 mainPos = main->getStartPosition();
		const int xModeKey = t->pI(385), yModeKey = t->pI(386);
		const bool relX = t->pB(387), relY = t->pB(388);

		for (GameObject* target : *targets)
		{
			if (!target || target->_isUIObject)
				continue;
			addUIObject(target);
			const ax::Vec2 p = target->_startPosition;
			int xMode = xModeKey, yMode = yModeKey;
			if (xMode <= 1) xMode = (p.x >= mainPos.x) ? 4 : 3;
			if (yMode == 5 || yMode == 0) yMode = (p.y >= mainPos.y) ? 8 : 7;

			ax::Vec2 np = p;
			switch (xMode)
			{
			case 2: np.x = (p.x - mainPos.x) * (relX ? rx : 1.f) + cx; break;
			case 3: np.x = (p.x - (mainPos.x - 240.f)) * (relX ? rx : 1.f); break;
			case 4: np.x = W + (p.x - (mainPos.x + 240.f)) * (relX ? rx : 1.f); break;
			default: break;
			}
			switch (yMode)
			{
			case 6: np.y = (p.y - mainPos.y) * (relY ? ry : 1.f) + cy; break;
			case 7: np.y = (p.y - (mainPos.y - 160.f)) * (relY ? ry : 1.f); break;
			case 8: np.y = H + (p.y - (mainPos.y + 160.f)) * (relY ? ry : 1.f); break;
			default: break;
			}
			target->_uiPinPos = np;
			target->setPosition(np);

			// the group parent drags the rest of key 51's group along by the same delta
			if (target == groupParent)
			{
				const ax::Vec2 delta = np - p;
				for (GameObject* member : getGroup(groupId))
				{
					if (!member || member->_isUIObject)
						continue;
					addUIObject(member);
					member->_uiPinPos = member->_startPosition + delta;
					member->setPosition(member->_uiPinPos);
				}
			}
		}
	}
}

// GJBaseGameLayer::generateVisibilityGroups (:457154-457360), once per level session: 3662 "Visibility Link" groups that
// share an object form one class; if one member is on screen the whole class is shown (preUpdateVisibility :452888).
void PlayLayer::generateVisibilityGroups()
{
	_visibilityGroups.clear();
	std::unordered_map<int, int> parent;                       // union-find over the linked group ids
	std::function<int(int)> find = [&](int x) -> int {
		auto it = parent.find(x);
		if (it == parent.end()) { parent.emplace(x, x); return x; }
		return it->second == x ? x : (it->second = find(it->second));
	};
	std::unordered_set<int> seeded;
	for (GameObject* o : _allObjects)
		if (o && o->getID() == 3662)
			if (const int g = static_cast<EffectGameObject*>(o)->_targetGroupId; g > 0) { seeded.insert(g); parent.emplace(g, g); }
	if (seeded.empty()) return;
	// seeded groups that share an object merge (an object's own group list)
	for (GameObject* o : _allObjects)
	{
		if (!o) continue;
		int root = -1;
		for (int g : o->_groups)
			if (seeded.count(g))
			{
				const int r = find(g);
				if (root < 0) root = r;
				else if (r != root) parent[r] = root;
			}
	}
	// stamp every object of every seeded group with its class id and collect the members (deduped below)
	for (int g : seeded)
	{
		auto it = _groups.find(g);
		if (it == _groups.end()) continue;
		const int root = find(g);
		for (GameObject* o : it->second._objects)
			if (o) { o->_visibilityGroupID = root; _visibilityGroups[root].push_back(o); }
	}
	for (auto& [g, v] : _visibilityGroups)
	{
		std::sort(v.begin(), v.end());
		v.erase(std::unique(v.begin(), v.end()), v.end());
	}
}

void PlayLayer::updateVisibility(float dt)
{
	const float keep = _lastFrameDt;
	_lastFrameDt = dt;
	updateVisibility();
	_lastFrameDt = keep;
}

// (cluster pass, on the pool: a cluster's members are its own) every member the cluster skips in the layer takes an alpha-only
// change - as gcolAlphaOnly, all or none: then their GPU alphas are set.
static bool clusterAlphaOnly(BaseGameLayer::LazyCluster& cl)
{
	if (cl.sm.empty()) return false;
	for (const BaseGameLayer::LazyCluster::SkipM& sm : cl.sm)
	{
		GameObject* o = sm.o;
		if (!o->_gcolGpuA || !o->groupPropsValid() || o->_effectOpacityMultipler != o->_gcolEff || o->_areaFade != o->_gcolArea || !o->_gpuMoveOk ||
			o->_odOwner != static_cast<const ax::Sprite*>(o) || !o->getParent() || o->_blackState[0] == 1 || o->_blackState[1] == 1 ||
			o->gcolInputSig() != o->_gcolInSig)
			return false;
	}
	bool touched = false;
	for (const BaseGameLayer::LazyCluster::SkipM& sm : cl.sm)
	{
		GameObject* o = sm.o;
		float m = 1.f;
		for (auto it = o->_groupProps.rbegin(); it != o->_groupProps.rend(); ++it) m *= (*it)->_alpha;
		const float ga = std::clamp(m, 0.f, 1.f);
		if (ga != o->_odAlpha)
		{
			o->_odAlpha = ga;
			touched = true;
		}
	}
	if (touched) odpose::touch();
	return true;
}

static bool gcolAlphaOnly(GameObject* obj, uint32_t flags)
{
	if (!obj->_gcolGpuA || (flags & (HOT_FADE | HOT_REUPDATE))) return false;
	if (!obj->groupPropsValid() || obj->_effectOpacityMultipler != obj->_gcolEff || obj->_areaFade != obj->_gcolArea) return false;
	if (!obj->_gpuMoveOk || obj->_odOwner != static_cast<ax::Sprite*>(obj) || !obj->getParent()) return false;
	if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1) return false;
	if (obj->gcolInputSig() != obj->_gcolInSig) return false;
	float m = 1.f;
	for (auto it = obj->_groupProps.rbegin(); it != obj->_groupProps.rend(); ++it) m *= (*it)->_alpha;
	const float ga = std::clamp(m, 0.f, 1.f);
	if (ga != obj->_odAlpha)
	{
		obj->_odAlpha = ga;
		odpose::touch();
	}
	return true;
}

void PlayLayer::updateVisibility()
{
	if (s_customEnterFxDirty)
	{
		for (int side = 0; side < 2; side++)
		{
			s_customEnterFx[side].clear();
			for (auto& [ch, list] : _customEnter[side])
			{
				auto& v = s_customEnterFx[side][ch];
				for (GameObject* to : list) v.push_back(decodeCustomEnter(to));
			}
		}
		s_customEnterFxDirty = false;
	}
	const bool visTiming = perf::path() != nullptr;
	auto visT0 = visTiming ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
	auto visLap = [&](double& acc) {
		if (!visTiming) return;
		const auto t = std::chrono::steady_clock::now();
		acc += std::chrono::duration<double, std::milli>(t - visT0).count();
		visT0 = t;
	};
	auto subT = visT0;
	auto subLap = [&](int k) {
		if (!visTiming) return;
		const auto t = std::chrono::steady_clock::now();
		perf::s_visPreSub[k] += std::chrono::duration<double, std::milli>(t - subT).count();
		subT = t;
	};
	OdSlotLap odLap;   // (OPENDASH_FRAMETL slots 0-11)
	updateLightBGColors(true);
	subLap(0);
	updateLingerParticles();
	processAreaFades(_effectFrameDt);   // processAreaVisualActions' fade (see BaseGameLayer::processAreaFades)
	subLap(1);
	dtUpdateLiveMarkers();   // 2.2091 PlayLayer::updateVisibility (0x700cd4): the live death markers' sections
	if (_visSkip)
	{
		_visSkipDt += _lastFrameDt;   // (the walk's spins of the frames it skips)
		_visPending = true;
		return;
	}
	_visPending = false;
	const bool caughtUp = _visSkipDt > 0.f;
	struct SpinDt
	{
		float& dt; float saved;
		~SpinDt() { dt = saved; }
	} spinDt{_lastFrameDt, _lastFrameDt};
	_lastFrameDt += _visSkipDt;
	_visSkipDt = 0.f;
	scanSleepInputs();
	subLap(2);
	odLap.lap(0);
	auto winSize = ax::Director::getInstance()->getVisibleSize();

	// Objects are filed at index sectionForPos(x) - 1, so index i holds GD section i + 1. preUpdateVisibility
	// (:452616-452700) walks GD sections floor(minX * 0.01) - 1 .. ceil(maxX * 0.01) + 1: the first index is floor - 2.
	const ax::Rect viewRect = visibleWorldRect();   // the zoomed / turned view (Camera Zoom / Rotate)
	int prevSection = floorf(viewRect.getMinX() / 100) - 2.0f;
	int nextSection = ceilf(viewRect.getMaxX() / 100) + 1.0f;

	// This frame's candidates: the sections around the camera, then (GD's second pass, :452853) the UI objects, tested
	// against the screen box (0,0)-(W,H) (:452867): never culled unless group-toggled off. (Reused vector.)
	const ax::Rect uiBox(0.f, 0.f, winSize.width, winSize.height);
	auto inUIBox = [&](GameObject* o) {
		const ax::Size rs = gdObjectRectSize(o);
		const Vec2 p = o->getRealPosition();
		return uiBox.getMaxX() >= p.x - rs.width * 0.5f && p.x + rs.width * 0.5f >= uiBox.getMinX() &&
			   uiBox.getMaxY() >= p.y - rs.height * 0.5f && p.y + rs.height * 0.5f >= uiBox.getMinY();
	};
	// No-change fast path: with no physics tick since the last full walk, the same view and nothing woken or bumped, a candidate whose
	// last walk was a side-effect-free "still asleep" check is not read; the rest run as the full walk would, in candidate order.
	struct FastWalk
	{
		const PlayLayer* owner = nullptr;
		bool valid = false;
		int tick = 0, prev = 0, next = 0;
		ax::Rect view;
		float camX = 0, w = 0;
		uint32_t epoch = 0;
		std::vector<size_t> set;
	};
	static FastWalk fw;
	const bool anyWake = odwake::g_changed.exchange(false, std::memory_order_relaxed);
	// (the objects woken one by one since the last walk - odwake::touchObj)
	static uint32_t s_woken[odwake::kObjMax];
	const uint32_t nWoken = std::min(odwake::g_objN.exchange(0, std::memory_order_relaxed), odwake::kObjMax);
	std::copy(odwake::g_obj, odwake::g_obj + nWoken, s_woken);
	bool fastWalk = fw.valid && fw.owner == this && !anyWake && fw.tick == GameObject::s_physTick && fw.prev == prevSection &&
					fw.next == nextSection && fw.view.equals(viewRect) && fw.camX == m_obCamPos.x && fw.w == winSize.width / cameraZoom() &&
					fw.epoch == _sleepEpoch && _visibilityGroups.empty() && !isFlipping() && !_flipRestore;
	// Each woken object: a candidate of the last full walk joins the fast set (record -> candidate index map, built once per full walk);
	// a non-candidate is not read by a full walk either, unless it is lazy or its record is a candidate twice (then the full walk).
	static std::vector<uint32_t> s_fiOf, s_fiStamp;
	static uint32_t s_fiGen = 1, s_fiBuilt = 0;
	static std::vector<size_t> s_wokenFi;
	s_wokenFi.clear();
	if (fastWalk && nWoken)
	{
		if (s_fiBuilt != s_fiGen)
		{
			s_fiBuilt = s_fiGen;
			s_fiOf.resize(_hot.size());
			s_fiStamp.resize(_hot.size(), 0u);
			for (size_t fi = 0; fi < _frameHotIdx.size(); fi++)
			{
				const uint32_t h = _frameHotIdx[fi];
				if (h >= s_fiOf.size()) continue;
				s_fiOf[h] = s_fiStamp[h] == s_fiGen ? 0xFFFFFFFFu : (uint32_t)fi;
				s_fiStamp[h] = s_fiGen;
			}
		}
		for (uint32_t k = 0; k < nWoken && fastWalk; k++)
		{
			const uint32_t h = s_woken[k];
			if (h < s_fiOf.size() && s_fiStamp[h] == s_fiGen)
			{
				if (s_fiOf[h] == 0xFFFFFFFFu) fastWalk = false;
				else s_wokenFi.push_back(s_fiOf[h]);
			}
			else if (h >= _hot.size() || !_hot[h].o || _hot[h].o->_lazy)
				fastWalk = false;
		}
	}
	if (!fastWalk && ++s_fiGen == 0) { std::fill(s_fiStamp.begin(), s_fiStamp.end(), 0u); s_fiGen = 1; }
	fw.valid = false;
	if (perf::path()) { perf::s_fastWalks += fastWalk; perf::s_fastWalkSet += fastWalk ? fw.set.size() : 0; }
	if (!fastWalk)
	{
	_frameList.clear();
	_frameHotIdx.clear();
	}
	if (perf::path()) perf::s_visFrames++;
	// object sleeping (see HotObj): the walk reads each candidate's compact record; levels with 3662 visibility links
	// keep the plain object walk
	const bool useHot = _visibilityGroups.empty();
	// Lazy combination members in the walked sections (section = gdMoveObject's expression with the combination's offset), with
	// their exact pose, merged into the walk in section / uid order: (section << 32 | uid, object, sleep record if any).
	struct LazyCand { uint64_t first; GameObject* second; uint32_t hot; };
	bool lazyCanSkip = false;
	static std::vector<LazyCand> s_lazyCand;
	if (!fastWalk) s_lazyCand.clear();
	if (_lazyOn && useHot && !fastWalk)
	{
		_lazyWalk++;
		if (perf::path()) s_clWalks++;
		// the members of a combination whose filing x can fall in the walked sections: [b, e) of its k0
		auto comboRange = [&](const LazyCombo& c, size_t& b0, size_t& e0)
		{
			// index i holds x in [(i + 1) * 100, (i + 2) * 100) (index 0 also everything left of it); a margin for the float
			if (c.turned)   // (its members no longer keep the order of k0)
			{
				b0 = 0;
				e0 = c.k0.size();
				return;
			}
			const float lo = prevSection <= 0 ? -FLT_MAX : (float)(prevSection + 1) * 100.f - c.off.x - 4.f;
			const float hi = (float)(nextSection + 1) * 100.f - c.off.x + 4.f;
			auto b = std::lower_bound(c.k0.begin(), c.k0.end(), lo);
			auto e = std::upper_bound(b, c.k0.end(), hi);
			b0 = (size_t)(b - c.k0.begin());
			e0 = (size_t)(e - c.k0.begin());
		};
		// (list: the members - of a cluster - to look at; none: the combination's own [b0, e0))
		auto comboCandsIdx = [&](LazyCombo& c, std::vector<LazyCand>& out, uint64_t& mats, const uint32_t* list, size_t b0, size_t e0)
		{
			for (size_t q = b0; q < e0; q++)
			{
				const size_t mk = list ? list[q] : q;
				LazyCombo::MInfo& mi = c.info[mk];
				if (!mi.lazy) continue;
				if (mi.skip && _lazyClusters[mi.cl].skipWalk == _lazyWalk) continue;   // (its pose is done: nothing else to do)
				float ox = c.off.x, oy = c.off.y;
				if (c.turned) c.offAt(mi, ox, oy);
				// (GameObject::sectionXAt's expressions)
				const float sx = mi.mode == 0 ? mi.a + ox : mi.mode == 1 ? (mi.a + ox) + mi.b : ((mi.a + ox) - 15.f) + mi.b;
				int idx = sectionForPos(sx) - 1;
				if (idx < 0) idx = 0;
				if (c.turned)
				{
					// (the rigid body's estimate of a turned member: only "not near", the replayed pose decides below)
					if (sx + LazyCombo::kRigidSlack < (float)(prevSection + 1) * 100.f && prevSection > 0) continue;
					if (sx - LazyCombo::kRigidSlack >= (float)(nextSection + 1) * 100.f) continue;
				}
				else if (idx < prevSection || idx >= nextSection) continue;
				// off screen at the combination's offset by the size its record held: nothing to do (see below) - decided
				// without reading the object
				if (mi.sized && !mi.live)
				{
					const float px = mi.sx + ox, py = mi.sy + oy;
					const float rw = c.rigid ? mi.rd + 2.f * LazyCombo::kRigidSlack : mi.rw, rh = c.rigid ? mi.rd + 2.f * LazyCombo::kRigidSlack : mi.rh;
					if (!(viewRect.getMaxX() >= px - rw * 0.5f && px + rw * 0.5f >= viewRect.getMinX() &&
						  viewRect.getMaxY() >= py - rh * 0.5f && py + rh * 0.5f >= viewRect.getMinY()))
						continue;
				}
				GameObject* m = c.members[mk];
				// A member whose valid record (off screen, out of the layer, unwoken) still holds off screen at the combination's offset
				// is not even materialized (same floats as the moved-only path: getRealPosition = start + offset).
				if (m->_hotIdx < _hot.size())
				{
					const HotObj& H = _hot[m->_hotIdx];
					if (H.o == m && H.epoch == _sleepEpoch && !(H.flags & (HOT_DIRTY | HOT_TRIGGER | HOT_STREAMED | HOT_UI | HOT_UIOFF | HOT_UIHID)) &&
						!m->_rotOv.on)
					{
						const float px = m->_startPosition.x + ox, py = m->_startPosition.y + oy;
						// (rigid: a turn changes the size - the record's may be an older one: no side beyond the diagonal)
						const float rd = std::max(H.w, H.h) * 1.4143f;
						if (mi.fixedSize)
						{
							mi.rw = H.w;
							mi.rh = H.h;
							mi.rd = rd;
							mi.sized = 1;
						}
						const float hw = c.rigid ? rd + 2.f * LazyCombo::kRigidSlack : H.w, hh = c.rigid ? rd + 2.f * LazyCombo::kRigidSlack : H.h;
						if (!(viewRect.getMaxX() >= px - hw * 0.5f && px + hw * 0.5f >= viewRect.getMinX() && viewRect.getMaxY() >= py - hh * 0.5f &&
							  py + hh * 0.5f >= viewRect.getMinY()))
							continue;
					}
				}
				materializeLazy(m, false, false);
				mats++;
				if (c.turned)
				{
					// (the pose is the exact one now: the section it would be filed in)
					const float ex = m->_startPosOffset.x;
					const float fx = mi.mode == 0 ? mi.a + ex : mi.mode == 1 ? (mi.a + ex) + mi.b : ((mi.a + ex) - 15.f) + mi.b;
					idx = sectionForPos(fx) - 1;
					if (idx < 0) idx = 0;
					if (idx < prevSection || idx >= nextSection) continue;
				}
				mi.seen = _lazyWalk;
				const uint32_t hx = m->_hotIdx < _hot.size() && _hot[m->_hotIdx].o == m ? m->_hotIdx : 0xFFFFFFFFu;
				out.push_back({((uint64_t)(uint32_t)idx << 32) | (uint32_t)m->_uniqueID, m, hx});
			}
		};
		auto comboCandsAt = [&](LazyCombo& c, std::vector<LazyCand>& out, uint64_t& mats, size_t b0, size_t e0) { comboCandsIdx(c, out, mats, nullptr, b0, e0); };
		auto comboCands = [&](LazyCombo& c, std::vector<LazyCand>& out, uint64_t& mats)
		{
			if (!c.lazyCount) return;
			size_t b0, e0;
			comboRange(c, b0, e0);
			comboCandsAt(c, out, mats, b0, e0);
		};
		// (per combination on the pool - a member is one combination's: materializing touches only it and its record - then
		// bucketed by section, each bucket in uid order: the order the serial loop's one sort gave)
		uint64_t mats = 0;
		if (OdPool::get().threads() <= 1)
			for (auto& cp : _lazyCombos) comboCands(*cp, s_lazyCand, mats);
		else
		{
			struct LazyBuf { std::vector<LazyCand> v; std::vector<GameObject*> turned; uint64_t mats = 0; };
			static std::mutex lm;
			static std::vector<LazyBuf*> lbufs;
			for (LazyBuf* lb : lbufs) { lb->v.clear(); lb->turned.clear(); }
			// (work items = runs of at most 48 in-range members, not whole combinations, to spread a big one over the threads;
			// the candidates are sorted below)
			struct Chunk { uint32_t combo, b, e; const uint32_t* list; };
			static std::vector<Chunk> chunks;
			chunks.clear();
			// (the clusters first: which are far from the walked sections, which only need their pose - no member read)
			static const bool gpuOn = GDRangeNode::gpuMoveOn() && !odGetenv("OPENDASH_CAPTURE_DIR");
			lazyCanSkip = gpuOn && !isFlipping() && !_flipRestore;
			const double clCam = m_obCamPos.x, clW = winSize.width / cameraZoom();
			const double secLo = prevSection <= 0 ? -1e18 : (double)(prevSection + 1) * 100.0, secHi = (double)(nextSection + 1) * 100.0;
			const double viewY0 = viewRect.getMinY(), viewY1 = viewRect.getMaxY();
			const auto tg0 = std::chrono::steady_clock::now();
			// clusters this pass finds interior, per pool thread (for the settle pass): unturned ones near the view,
			// last pass's interior ones, every turned one (cl.away).
			static std::vector<int32_t> s_clCell;
			static std::vector<uint8_t> s_clComboAll;
			static std::vector<uint32_t> s_clStamp, s_clWork;
			// (each cluster's start middle, radius, member count, animated: what the interior test reads, 20 bytes instead of a
			// LazyCluster + its combination - an in-range cluster that is not interior now nor was in the last pass is decided here)
			struct ClHot { float cx, cy, r; uint32_t n; uint32_t anim; };
			static std::vector<ClHot> s_clHot;
			static const void* s_clFor = nullptr;
			static size_t s_clForN = 0, s_clForCombos = 0;
			static uint32_t s_clStampV = 0;
			static double s_clMaxR = 0.0;
			bool clFull = false;
			if (s_clFor != (const void*)_lazyClusters.data() || s_clForN != _lazyClusters.size() || s_clForCombos != _lazyCombos.size())
			{
				s_clFor = _lazyClusters.data();
				s_clForN = _lazyClusters.size();
				s_clForCombos = _lazyCombos.size();
				s_clCell.resize(s_clForN);
				s_clStamp.assign(s_clForN, 0u);
				s_clStampV = 0;
				s_clMaxR = 0.0;
				for (size_t k = 0; k < s_clForN; k++)
				{
					s_clCell[k] = (int32_t)std::floor(_lazyClusters[k].cx / 40.f);
					s_clHot.resize(s_clForN);
					s_clHot[k] = {_lazyClusters[k].cx, _lazyClusters[k].cy, _lazyClusters[k].r, _lazyClusters[k].n, _lazyClusters[k].anim ? 1u : 0u};
					s_clMaxR = std::max(s_clMaxR, (double)_lazyClusters[k].r);
				}
				s_clMaxR += LazyCombo::kRigidSlack + LazyCombo::kCellSlack;
				s_clComboAll.assign(_lazyCombos.size(), 0);
				for (size_t ci = 0; ci < _lazyCombos.size(); ci++)
					for (uint32_t k = _lazyCombos[ci]->clBegin; k + 1 < _lazyCombos[ci]->clEnd; k++)
						if (s_clCell[k + 1] < s_clCell[k]) s_clComboAll[ci] = 1;
				for (auto* v : s_clIntBufs) v->clear();
				clFull = true;
			}
			s_clWork.clear();
			// (see the cluster pass: the shortest skip, in walks, after which a cluster may settle again at once)
			static constexpr uint32_t kResettle = 4;
			// (the list's interior test)
			auto listInY = [&](double cy, double r) { return cy - r >= viewY0 && cy + r <= viewY1; };
			// The cluster work list and the unturned combinations' chunk list run in one pool pass over the combinations (threads write
			// disjoint stamps); turned combinations' chunks still follow the cluster pass.
			static std::vector<uint32_t> s_turnedCi;
			bool listsDone = false;
			if (!clFull)
			{
				if (++s_clStampV == 0)
				{
					std::fill(s_clStamp.begin(), s_clStamp.end(), 0u);
					s_clStampV = 1;
				}
				auto add = [&](uint32_t k) {
					if (s_clStamp[k] != s_clStampV)
					{
						s_clStamp[k] = s_clStampV;
						s_clWork.push_back(k);
					}
				};
				for (auto* v : s_clIntBufs)
					for (uint32_t k : *v) add(k);
				{
					struct ListBuf { std::vector<uint32_t> work; std::vector<Chunk> chunks; std::vector<uint32_t> turned; };
					static std::mutex lbm;
					static std::vector<ListBuf*> s_listBufs;
					for (ListBuf* b : s_listBufs) { b->work.clear(); b->chunks.clear(); b->turned.clear(); }
					const uint32_t stampV = s_clStampV;
					OdPool::get().run(_lazyCombos.size(), 16, [&](size_t b0, size_t e0) {
						thread_local ListBuf* lb = nullptr;
						if (!lb)
						{
							lb = new ListBuf();
							std::lock_guard<std::mutex> l(lbm);
							s_listBufs.push_back(lb);
						}
						auto addT = [&](uint32_t k) {
							if (s_clStamp[k] != stampV)
							{
								s_clStamp[k] = stampV;
								lb->work.push_back(k);
							}
						};
						for (size_t ci = b0; ci < e0; ci++)
						{
							const LazyCombo& c = *_lazyCombos[ci];
							if (c.clBegin == c.clEnd) {}
							else if (c.turned || s_clComboAll[ci])
								for (uint32_t k = c.clBegin; k < c.clEnd; k++) addT(k);
							else
							{
								const double lo = clCam - (double)c.off.x - s_clMaxR - 2.0, hi = clCam + clW - (double)c.off.x + s_clMaxR + 2.0;
								const int32_t c0 = (int32_t)std::floor(lo / 40.0) - 1, c1 = (int32_t)std::floor(hi / 40.0) + 1;
								auto b = std::lower_bound(s_clCell.begin() + c.clBegin, s_clCell.begin() + c.clEnd, c0);
								auto e = std::upper_bound(b, s_clCell.begin() + c.clEnd, c1);
								for (auto it = b; it != e; ++it)
								{
									const uint32_t k = (uint32_t)(it - s_clCell.begin());
									if (s_clStamp[k] == stampV) continue;
									const ClHot& h = s_clHot[k];
									double cx = h.cx, cy = h.cy;
									cx += c.off.x;
									cy += c.off.y;
									const double r = (double)h.r + LazyCombo::kCellSlack;
									if (!h.anim && cx - r >= clCam + 70.0 && cx + r <= clCam + clW - 70.0 && listInY(cy, r))
									{
										addT(k);
										continue;
									}
									if (perf::path() && c.lazyCount && cx + r >= clCam && cx - r <= clCam + clW && cy + r >= viewY0 && cy - r <= viewY1)
									{
										s_clIn[6].fetch_add(h.n, std::memory_order_relaxed);
										const bool inX = cx - r >= clCam && cx + r <= clCam + clW, inY = cy - r >= viewY0 && cy + r <= viewY1;
										s_clOut[h.anim ? 3 : !inY ? 2 : !inX ? 1 : 0].fetch_add(h.n, std::memory_order_relaxed);
									}
								}
							}
							// (the chunk list's body for an unturned combination; a turned one's needs the cluster pass)
							if (!c.lazyCount) continue;
							if (c.turned)
							{
								lb->turned.push_back((uint32_t)ci);
								continue;
							}
							size_t cb0, ce0;
							comboRange(c, cb0, ce0);
							for (size_t k = cb0; k < ce0; k += 48) lb->chunks.push_back({(uint32_t)ci, (uint32_t)k, (uint32_t)std::min(ce0, k + 48), nullptr});
						}
					});
					s_turnedCi.clear();
					for (ListBuf* b : s_listBufs)
					{
						s_clWork.insert(s_clWork.end(), b->work.begin(), b->work.end());
						chunks.insert(chunks.end(), b->chunks.begin(), b->chunks.end());
						s_turnedCi.insert(s_turnedCi.end(), b->turned.begin(), b->turned.end());
					}
					// (the turned ones in combination order, as the serial chunk list takes them)
					std::sort(s_turnedCi.begin(), s_turnedCi.end());
					listsDone = true;
				}
			}
			for (auto* v : s_clIntBufs) v->clear();
			if (perf::path()) perf::s_gatherSub[5] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tg0).count();
			if (perf::path()) s_clWorkSum += clFull ? _lazyClusters.size() : s_clWork.size();
			OdPool::get().run(clFull ? _lazyClusters.size() : s_clWork.size(), 64, [&](size_t b0, size_t e0) {
				bool posed = false;
				thread_local std::vector<uint32_t>* ib = nullptr;
				if (!ib)
				{
					ib = new std::vector<uint32_t>();
					std::lock_guard<std::mutex> l(s_clIntMx);
					s_clIntBufs.push_back(ib);
				}
				for (size_t q = b0; q < e0; q++)
				{
					const size_t k = clFull ? q : s_clWork[q];
					LazyCluster& cl = _lazyClusters[k];
					const LazyCombo& c = *cl.c;
					double cx = cl.cx, cy = cl.cy;
					if (c.turned)
					{
						cx = c.ma * (double)cl.cx + c.mb * (double)cl.cy + c.tx;
						cy = c.mc * (double)cl.cx + c.md * (double)cl.cy + c.ty;
					}
					else
					{
						cx += c.off.x;
						cy += c.off.y;
					}
					const double ra = (double)cl.r + LazyCombo::kRigidSlack, r = (double)cl.r + LazyCombo::kCellSlack;
					cl.away = c.turned && (cx + ra + cl.mx < secLo || cx - ra - cl.mx >= secHi);
					const double rampW = 70.0;
					cl.interior = !cl.anim && cx - r >= clCam + rampW && cx + r <= clCam + clW - rampW && cy - r >= viewY0 && cy + r <= viewY1;
					// Hold (not GD, a performance grace): a settled Don't Enter + Don't Fade cluster keeps skipping
					// within clHold (300) of the view; its members stay in the layer, GPU-posed
					static constexpr double clHold = 300.0;
					bool hold = !cl.interior && cl.noRamp && cl.settled && cx + r >= clCam - clHold && cx - r <= clCam + clW + clHold &&
									  cy + r >= viewY0 - clHold && cy - r <= viewY1 + clHold;
					if (cl.interior || hold) ib->push_back((uint32_t)k);
					// (perf log "cluster members in view": interior members by state - skipping, ended by a signature / epoch change,
					// unsettled waiting for the retry or not; and members of clusters overlapping the view but not interior)
					if (perf::path() && c.lazyCount)
					{
						const bool overlaps = cx + r >= clCam && cx - r <= clCam + clW && cy + r >= viewY0 && cy - r <= viewY1;
						if (cl.interior)
						{
							int b;
							if (!cl.settled) b = _lazyWalk < cl.retryWalk ? 3 : 4;
							else if (!lazyCanSkip) b = 7;
							else if (cl.epoch != _sleepEpoch) b = 5;
							else if (lazyClusterSig(cl) != cl.sig) b = 2;
							else b = 1;
							s_clIn[b].fetch_add(cl.n, std::memory_order_relaxed);
							s_clIn[0].fetch_add(cl.n, std::memory_order_relaxed);
						}
						else if (overlaps)
						{
							s_clIn[6].fetch_add(cl.n, std::memory_order_relaxed);
							// (why not interior: inside the view but in a 70-unit ramp / across the left or right edge / across the top or
							// bottom / animated)
							const bool inX = cx - r >= clCam && cx + r <= clCam + clW, inY = cy - r >= viewY0 && cy + r <= viewY1;
							s_clOut[cl.anim ? 3 : !inY ? 2 : !inX ? 1 : 0].fetch_add(cl.n, std::memory_order_relaxed);
						}
					}
					// A cluster that skipped the last walk after a skip of at least kResettle walks and stops now may settle again after this
					// walk instead of waiting for its retry 32 walks ahead; a short skip keeps the wait (inputs changing every walk).
					const bool longSkip = cl.skipWalk + 1 == _lazyWalk && _lazyWalk - cl.settledWalk >= kResettle;
					if (!cl.settled)
					{
						if (longSkip) cl.retryWalk = _lazyWalk;
						continue;
					}
					// (a turned combination's skipped members are drawn at the rough rigid estimate, not at their own float steps'
					// positions - a fraction of a unit off)
					bool sigOK = lazyClusterSig(cl) == cl.sig;
					// An alpha-only change (channels, group pulses as the last colour pass read them, fades unchanged, group alpha on the
					// GPU owner): each skipped member's update() would only set its GPU alpha, so the cluster keeps skipping.
					if (!sigOK && lazyCanSkip && (cl.interior || hold) && cl.epoch == _sleepEpoch && clusterAlphaOnly(cl))
					{
						cl.sig = lazyClusterSig(cl);
						sigOK = true;
					}
					if (lazyCanSkip && (cl.interior || hold) && cl.epoch == _sleepEpoch && sigOK)
					{
						cl.skipWalk = _lazyWalk;
						if (perf::path()) { g_odCl[0].fetch_add(cl.nSkip, std::memory_order_relaxed); g_odCl[14].fetch_add(1, std::memory_order_relaxed); }
						if (cl.poseVer != c.poseVer)
						{
							cl.poseVer = c.poseVer;
							poseLazyCluster(cl);
							posed = true;
						}
						// Skipped members take the log in parts while it skips (catchUpLazy), staggered over the clusters, so the skip's
						// end replays at most about kCatch entries per member.
						static constexpr uint32_t kCatch = 32u;
						if (c.logged && c.logEnd() - cl.caughtAt >= kCatch + (uint32_t)(((uint32_t)k * 2654435761u) >> 16) % kCatch)
						{
							LazyCombo& cm = *cl.c;
							for (uint32_t q = 0; q < cl.n; q++)
							{
								const uint32_t mk = _lazyClMembers[cl.first + q];
								LazyCombo::MInfo& mi = cm.info[mk];
								if (mi.skip && mi.lazy) catchUpLazy(cm.members[mk], cm, mi);
							}
							cl.caughtAt = cm.logEnd();
						}
					}
					else
					{
						if (perf::path()) g_odCl[!cl.interior ? 15 : cl.epoch != _sleepEpoch ? 7 : 12].fetch_add(1, std::memory_order_relaxed);
						cl.settled = false;
						if (longSkip) cl.retryWalk = _lazyWalk;
					}
				}
				if (posed) odpose::touch();
			});
			const auto tg1 = std::chrono::steady_clock::now();
			// (when the lists were made above, the unturned combinations' chunks are listed already - only the turned ones here)
			const size_t nListCi = listsDone ? s_turnedCi.size() : _lazyCombos.size();
			for (size_t li = 0; li < nListCi; li++)
			{
				const size_t ci = listsDone ? (size_t)s_turnedCi[li] : li;
				const LazyCombo& c = *_lazyCombos[ci];
				if (!c.lazyCount) continue;
				if (c.turned)
				{
					for (uint32_t k = c.clBegin; k < c.clEnd; k++)
					{
						const LazyCluster& cl = _lazyClusters[k];
						if (cl.away || (cl.skipWalk == _lazyWalk && cl.nSkip == cl.n)) continue;
						for (uint32_t q = 0; q < cl.n; q += 48) chunks.push_back({(uint32_t)ci, q, std::min(cl.n, q + 48), _lazyClMembers.data() + cl.first});
					}
					continue;
				}
				size_t b0, e0;
				comboRange(c, b0, e0);
				for (size_t k = b0; k < e0; k += 48) chunks.push_back({(uint32_t)ci, (uint32_t)k, (uint32_t)std::min(e0, k + 48), nullptr});
			}
			const auto tg2 = std::chrono::steady_clock::now();
			OdPool::get().run(chunks.size(), 2, [&](size_t b0, size_t e0) {
				thread_local LazyBuf* lb = nullptr;
				if (!lb)
				{
					lb = new LazyBuf();
					std::lock_guard<std::mutex> l(lm);
					lbufs.push_back(lb);
				}
				s_turnSink = &lb->turned;
				for (size_t k = b0; k < e0; k++) comboCandsIdx(*_lazyCombos[chunks[k].combo], lb->v, lb->mats, chunks[k].list, chunks[k].b, chunks[k].e);
				s_turnSink = nullptr;
			});
			const auto tg3 = std::chrono::steady_clock::now();
			for (LazyBuf* lb : lbufs)
			{
				s_lazyCand.insert(s_lazyCand.end(), lb->v.begin(), lb->v.end());
				_rotPendingList.insert(_rotPendingList.end(), lb->turned.begin(), lb->turned.end());
				mats += lb->mats;
				lb->mats = 0;
			}
			if (perf::path())
			{
				const auto tg4 = std::chrono::steady_clock::now();
				auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
				perf::s_gatherSub[0] += ms(tg0, tg1);
				perf::s_gatherSub[1] += ms(tg1, tg2);
				perf::s_gatherSub[2] += ms(tg2, tg3);
				perf::s_gatherSub[3] += ms(tg3, tg4);
			}
		}
		const auto tgS = std::chrono::steady_clock::now();
		subLap(6);
		odLap.lap(1);
		perf::s_visPreSub[7] += (double)s_lazyCand.size();
		_lazyStats[2] += mats;
		static constexpr size_t lazySortPar = 512;
		if (s_lazyCand.size() > lazySortPar)
		{
			// counting sort by section, then each section's bucket by uid (the keys are unique)
			static std::vector<LazyCand> tmp;
			static std::vector<size_t> cnt;
			const int s0 = prevSection < 0 ? 0 : prevSection;
			const int ns = std::max(1, nextSection - s0 + 1);
			cnt.assign((size_t)ns + 1, 0);
			// A bucket holds one section, so it is sorted by uid alone (stable LSD radix sort, same order as std::sort); a section
			// outside [s0, s0 + ns), clamped into another's bucket, keeps std::sort.
			uint32_t uidBits = 0;
			bool clamped = false;
			for (const auto& e : s_lazyCand)
			{
				const int sk = (int)(e.first >> 32) - s0;
				clamped |= sk < 0 || sk >= ns;
				uidBits |= (uint32_t)e.first;
				cnt[std::clamp(sk, 0, ns - 1) + 1]++;
			}
			for (int k = 0; k < ns; k++) cnt[k + 1] += cnt[k];
			tmp.resize(s_lazyCand.size());
			std::vector<size_t> at(cnt.begin(), cnt.end() - 1);
			for (const auto& e : s_lazyCand) tmp[at[std::clamp((int)(e.first >> 32) - s0, 0, ns - 1)]++] = e;
			int bits = 1;
			while (bits < 32 && (uidBits >> bits) != 0) bits++;
			const bool useRadix = !clamped;
			OdPool::get().run((size_t)ns, 1, [&](size_t b0, size_t e0) {
				for (size_t k = b0; k < e0; k++)
				{
					const size_t n = cnt[k + 1] - cnt[k];
					if (!useRadix || n <= 64)
					{
						std::sort(tmp.begin() + cnt[k], tmp.begin() + cnt[k + 1], [](const auto& x, const auto& y) { return x.first < y.first; });
						continue;
					}
					// (2 passes of <= 11 bits for uids below 2^22, else 4 of 8: an even count, the result back in tmp)
					LazyCand* src = tmp.data() + cnt[k];
					LazyCand* dst = s_lazyCand.data() + cnt[k];
					const int passes = bits <= 22 ? 2 : 4;
					const int d = passes == 2 ? std::max(1, (bits + 1) / 2) : 8;
					const uint32_t mask = (1u << d) - 1u;
					thread_local std::vector<uint32_t> rc;
					rc.resize((size_t)mask + 2);
					for (int p = 0; p < passes; p++)
					{
						const int sh = p * d;
						std::fill(rc.begin(), rc.begin() + mask + 2, 0u);
						for (size_t i = 0; i < n; i++) rc[(((uint32_t)src[i].first >> sh) & mask) + 1]++;
						for (uint32_t j = 0; j <= mask; j++) rc[j + 1] += rc[j];
						for (size_t i = 0; i < n; i++) dst[rc[((uint32_t)src[i].first >> sh) & mask]++] = src[i];
						std::swap(src, dst);
					}
				}
			});
			s_lazyCand.swap(tmp);
		}
		if (!s_lazyCand.empty())
		{
			if (s_lazyCand.size() <= lazySortPar) std::sort(s_lazyCand.begin(), s_lazyCand.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			const int top = (int)(s_lazyCand.back().first >> 32);
			while ((int)_sectionObjects.size() <= top) _sectionObjects.push_back({});   // (an eager mover would have grown it)
		}
		if (perf::path()) perf::s_gatherSub[4] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tgS).count();
	}
	subLap(3);
	odLap.lap(2);
	size_t lazyAt = 0;
	struct SecMerge { int i; size_t lb, le, at; };
	static std::vector<SecMerge> s_secMerge;
	s_secMerge.clear();
	size_t mergeTotal = 0;
	for (int i = prevSection; i < nextSection && !fastWalk; i++)
	{
		if (i < 0 || i >= (int)_sectionObjects.size()) continue;
		const auto& section = _sectionObjects[i];
		if (!useHot)
		{
			_frameList.insert(_frameList.end(), section.begin(), section.end());
			continue;
		}
		if ((size_t)i >= _sectionHot.size()) _sectionHot.resize(i + 1);
		if ((size_t)i >= _sectionHotDirty.size()) _sectionHotDirty.resize(i + 1, 1);
		auto& sh = _sectionHot[i];
		bool stale = _sectionHotDirty[i] || sh.size() != section.size();
		if (stale)
		{
			sh.resize(section.size());
			for (size_t k = 0; k < section.size(); k++) sh[k] = section[k] ? ensureHot(section[k]) : 0xFFFFFFFFu;
			_sectionHotDirty[i] = 0;
		}
		// (the merge itself below, per section on the pool: its output place is known; only a record that does not exist yet
		// is made serially)
		const size_t lb = lazyAt;
		for (; lazyAt < s_lazyCand.size() && (int)(s_lazyCand[lazyAt].first >> 32) == i; lazyAt++)
			if (s_lazyCand[lazyAt].hot == 0xFFFFFFFFu) s_lazyCand[lazyAt].hot = ensureHot(s_lazyCand[lazyAt].second);
		s_secMerge.push_back({i, lb, lazyAt, mergeTotal});
		mergeTotal += sh.size() + (lazyAt - lb);
	}
	if (!s_secMerge.empty())
	{
		_frameHotIdx.resize(mergeTotal);
		uint32_t* const mergeOut = _frameHotIdx.data();
		OdPool::get().run(s_secMerge.size(), 1, [&](size_t b0, size_t e0) {
			for (size_t j = b0; j < e0; j++)
			{
				const SecMerge& m = s_secMerge[j];
				const auto& section = _sectionObjects[m.i];
				const auto& sh = _sectionHot[m.i];
				uint32_t* out = mergeOut + m.at;
				size_t k = 0;
				for (size_t l = m.lb; l < m.le; l++)
				{
					const int uid = (int)(uint32_t)s_lazyCand[l].first;
					// (each step reads an object's uid: a cache miss per object without the prefetch ahead)
					while (k < section.size() && (!section[k] || section[k]->_uniqueID < uid))
					{
						if (k + 12 < section.size() && section[k + 12]) OD_PREFETCH(&section[k + 12]->_uniqueID);
						*out++ = sh[k++];
					}
					*out++ = s_lazyCand[l].hot;
				}
				if (k < sh.size()) std::memcpy(out, sh.data() + k, (sh.size() - k) * sizeof(uint32_t));
			}
		});
	}
	subLap(4);
	odLap.lap(3);
	std::optional<GDRangeNode::BulkRemove> bulkLeft;   // (a section of a stacked level can hold 170,000 objects, leaving one by one)
	bulkLeft.emplace();
	if (fastWalk) {}
	else if (useHot)
	{
		static std::vector<GameObject*> s_uiFor;
		if (_uiHot.size() != _uiObjects.size() || s_uiFor != _uiObjects)
		{
			s_uiFor = _uiObjects;
			_uiHot.clear();
			for (GameObject* u : _uiObjects) _uiHot.push_back(u ? ensureHot(u) : 0xFFFFFFFFu);
		}
		_frameHotIdx.insert(_frameHotIdx.end(), _uiHot.begin(), _uiHot.end());
	}
	else
		_frameList.insert(_frameList.end(), _uiObjects.begin(), _uiObjects.end());
	// a sleeper's edge fade and enter effect are settled while it is at least 70 units inside both screen edges (the
	// fade and enter ramps; a fade margin only widens that) - the same expressions as updateEdgeFade / applyEnterEffect
	const float sleepCamX = m_obCamPos.x, sleepW = winSize.width / cameraZoom();
	// (HOT_NOEDGE: Don't Enter + Don't Fade - updateEdgeFade gives 1 and applyEnterEffect only re-sets the real position,
	// whatever the camera: settled in the ramps too)
	auto interiorH = [&](const HotObj& h) {
		return (h.flags & HOT_NOEDGE) || ((h.px - sleepCamX) / 70.f >= 1.f && (sleepCamX + sleepW - h.px) / 70.f >= 1.f);
	};
	// edge-band light path (HOT_FADE): in the 70-unit ramps a default-enter (-2) sleeper changes only its edge fade
	// and latch state: updateEdgeFade / applyEnterEffect's expressions, opacities from update()'s cached bases
	auto edgeBandLight = [&](GameObject* obj, const HotObj& h) {
		const Vec2 objPos = obj->getRealPosition();
		const float camX = sleepCamX, W = sleepW;
		short& L = obj->_enterLatchLeft;
		short& R = obj->_enterLatchRight;
		const bool left = R == -1 && (L != -1 || objPos.x <= camX + W * 0.5f);
		// updateEdgeFade
		const float margin = (h.flags & HOT_FADE_RECT0) ? 0.f : obj->_fadeMargin;
		const float fx = left ? objPos.x + margin : objPos.x - margin;
		const float fade = clampf(left ? (fx - camX) / 70.f : (camX + W - fx) / 70.f, 0.f, 1.f);
		// (intrinsic don't-fade ids: code -2 and a -1 / -2 latch - always so here - keep them opaque unless they are a solid
		// colour block drawn blending)
		const bool opaque = obj->_ignoreFade || (isIntrinsicDontFade(obj->getID()) &&
			(!isSolidColorBlock(obj->getID()) || !(GameObject::channelBlends(obj->_mainColor) || GameObject::channelBlends(obj->_secColor))));
		const float eff = opaque ? 1.f : fade;
		if (eff != obj->_effectOpacityMultipler) obj->applyFadeOnly(eff);
		// applyEnterEffect (code -2: only the latch / _enterScaled bookkeeping)
		short& latch = left ? L : R;
		const float mod = clampf(left ? (objPos.x - camX) / 70.f : (camX + W - objPos.x) / 70.f, 0.f, 1.f);
		const bool done = obj->_ignoreEnter || mod == 1.f;
		if (latch == -1)
		{
			if (done)
			{
				obj->_enterScaled = false;
				return;
			}
			latch = -2;
		}
		else if (done)
		{
			obj->_enterScaled = true;
			latch = -1;
		}
		if (mod == 0.f)
		{
			obj->_enterScaled = true;
			latch = -1;
		}
	};
	const bool sleepOK = useHot && !isFlipping() && !_flipRestore;
	if (!sleepOK && useHot) wakeAll();

	// GJBaseGameLayer::preUpdateVisibility (:452888-452923): a 3662 "Visibility Link" class with a member on screen this frame
	// force-shows the whole class, offscreen members included (addToObjectsToShow).
	std::unordered_set<int> visTouched;
	if (!_visibilityGroups.empty())
	{
		for (GameObject* obj : _frameList)
			if (obj && obj->_visibilityGroupID > 0 &&
				(obj->_isUIObject ? (obj->_toggledOn && inUIBox(obj)) : inCameraRect(obj, viewRect)))
				visTouched.insert(obj->_visibilityGroupID);
		if (!visTouched.empty())
		{
			std::unordered_set<GameObject*> present(_frameList.begin(), _frameList.end());
			for (int g : visTouched)
			{
				auto it = _visibilityGroups.find(g);
				if (it == _visibilityGroups.end()) continue;
				for (GameObject* m : it->second)
					if (m && present.insert(m).second) _frameList.push_back(m);
			}
		}
	}

	const size_t nCand = useHot ? _frameHotIdx.size() : _frameList.size();
	// (records made above belong to this walk's candidates, which it reads now: no wake for the next frame's fast walk)
	if (!fastWalk)
	{
		odwake::g_changed.store(false, std::memory_order_relaxed);
		odwake::g_objN.store(0, std::memory_order_relaxed);
	}
	subLap(5);
	visLap(perf::s_visPreMs);
	odLap.lap(4);
	// (hoisted: a function-local static is a guard check per candidate)
	const bool perfOn = visTiming;
	// the walk, one candidate at a time (mode 0). With sleeping on, sleep records go first through the OdPool (mode
	// 1: skips, object-local light paths); full processings (mode 2) and animated sleepers (mode 0) then run serially
	struct VisCtr { uint64_t visCand = 0, visIn = 0, sigWakes = 0, movedOnly = 0, animOnly = 0, skips = 0, fadeOnly = 0, gpuMoves = 0, enterOnly = 0, recolor = 0, pose = 0, wakes = 0; bool pure = false, hidPar = false, parOK = false, parLater = false; };
	// A trigger is invisible: it sleeps anywhere in the walked sections. A group pulse only recolours, so a pulsed object sleeps too
	// (its group's version is bumped every pulse frame, taking the recolour light path).
	static const bool gpuMove = GDRangeNode::gpuMoveOn() && !odGetenv("OPENDASH_CAPTURE_DIR");
	// GPU pose of a GPU-move-eligible object in the layer at real position pT (the moved-only path's pose: T(real) R(now - node)
	// T(-node position)) - the node and its parts stay where their quads were built. False when the pose cannot draw it.
	auto gpuPoseTo = [&](GameObject* obj, Vec2 pT) -> bool {
		if (!gpuMove || !obj->_gpuMoveOk || !obj->getParent() || obj->_screenFlipActive || obj->_screenFlipWasActive ||
			(obj->_rotPending && obj->_mirX != obj->_mirY) || obj->Sprite::getRotationSkewX() != obj->Sprite::getRotationSkewY())
			return false;
		const Vec2 pN = obj->getPosition();
		const float thN = obj->Sprite::getRotationSkewX();
		const float thT = obj->_rotPending ? obj->_mirX : thN;
		if (!obj->_gpuDetached && pT == pN && thT == thN) return true;
		obj->_gpuTarget = pT;
		obj->_gpuDetached = true;
		if (thT == thN)
		{
			obj->_odAff[0] = 1.f; obj->_odAff[1] = 0.f; obj->_odAff[2] = 0.f; obj->_odAff[3] = 1.f;
			obj->_odDelta = pT - pN;
		}
		else
		{
			const float da = -(thT - thN) * 0.017453292519943295f;
			const float c = std::cos(da), sn = std::sin(da);
			obj->_odAff[0] = c; obj->_odAff[1] = sn; obj->_odAff[2] = -sn; obj->_odAff[3] = c;
			obj->_odDelta = Vec2(pT.x - (c * pN.x - sn * pN.y), pT.y - (sn * pN.x + c * pN.y));
		}
		odpose::touch();
		return true;
	};
	// A full processing that may run on the pool past its layer adds: nothing in it touches another object's state (no random angle
	// -11, custom effect -15, particle, beast, animation, spin, flip, hover, linked class); group pointers and combination already set.
	auto parFullOK = [&](GameObject* obj, HotObj* H) {
		return H && obj && !obj->_isTrigger && !obj->_isUIObject && obj->_visibilityGroupID <= 0 && !obj->_particle &&
			   !obj->_hasParticle && !obj->_beast && !obj->_invisibleBlock && obj->_animFrames <= 1 && !GDBeastSprite::isBeastID(obj->getID()) &&
			   !GameObject::isScaleFadeRing(obj->getID()) && obj->getID() != 2063 &&
			   !(GameObject::hasHoverChild(obj->getID()) && obj->getGameObjectType() == kGameObjectTypeCollectible) && !isFlipping() && !_flipRestore &&
			   !obj->_screenFlipActive && !obj->_screenFlipWasActive && enterCode(obj, true) != -11 && enterCode(obj, false) != -11 &&
			   enterCode(obj, true) != -15 && enterCode(obj, false) != -15 && !obj->_hasRotateAnim && obj->groupPropsValid() &&
			   (obj->_groups.empty() || H->combo);
	};
	auto visStep = [&](size_t fi, int mode, VisCtr& C) -> int
	{
		uint32_t f0 = 0;
		HotObj* H = nullptr;
		GameObject* obj;
		bool touched = false;   // (anything done but a side-effect-free "still asleep" check - see the fast path)
		if (useHot)
		{
			const uint32_t hi = _frameHotIdx[fi];
			if (hi == 0xFFFFFFFFu) return 0;
			H = &_hot[hi];
			obj = H->o;
			f0 = H->flags;
			odwake::t_self = obj;
			// (the parallel walk: a full processing - or an animated sleeper's light path - is left for the serial pass)
			if (mode >= 2) goto fullProcessing;   // (3: the rest of a full processing whose layer adds the serial pass did)
			// Asleep, unwoken, inputs unchanged, still in view and inside the edge ramps: nothing to do. Moved only, out of the layer:
			// the record's size holds, only the position is re-read (not a UI object outside the screen box, HOT_UIOFF).
			if ((H->flags & (HOT_DIRTY | HOT_TRIGGER | HOT_STREAMED | HOT_UI | HOT_MOVED | HOT_UIOFF)) == HOT_MOVED && H->epoch == _sleepEpoch &&
				!obj->_rotOv.on)
			{
				const Vec2 rp = obj->getRealPosition();
				H->px = rp.x;
				H->py = rp.y;
				if (H->flags & HOT_TURNED)
				{
					const ax::Size rs = gdObjectRectSize(obj);
					H->w = rs.width;
					H->h = rs.height;
				}
				H->flags &= ~(HOT_MOVED | HOT_TURNED);
				// a group-toggled-off sleeper (detached, hidden) in view: its node follows too, as its full processing would do
				// (off screen the full processing leaves it where it was)
				if ((H->flags & HOT_ASLEEP) && !obj->_toggledOn)
				{
					if (viewRect.getMaxX() >= H->px - H->w * 0.5f && H->px + H->w * 0.5f >= viewRect.getMinX() && viewRect.getMaxY() >= H->py - H->h * 0.5f &&
						H->py + H->h * 0.5f >= viewRect.getMinY())
					{
						obj->flushRotation();
						obj->setPosition(rp);
						obj->markOrFlushXform();   // (re-glued by flushAllXform before the frame is drawn)
						H->flags &= ~HOT_DIRTY;   // (the setter's own wake)
					}
					// (off screen its node stays behind, as the full processing leaves it: not asleep any more, so the walk that sees it
					// back in view processes it fully)
					else
						H->flags &= ~HOT_ASLEEP;
				}
			}
			// A UI object out of the layer and not shown (toggled off - GD tests UI objects against the screen box only while on,
			// :452867 - or outside that box): nothing to do until a toggle wakes it or (outside the box) a move.
			if (H->epoch == _sleepEpoch && ((H->flags & (HOT_UIHID | HOT_DIRTY)) == HOT_UIHID ||
											(H->flags & (HOT_UIOFF | HOT_DIRTY | HOT_MOVED)) == HOT_UIOFF))
			{
				if (perfOn) C.visCand++;
				C.pure = !touched;
				return 0;
			}
			// a valid record of an object off screen and out of the layer: nothing to do (not even touching it)
			if (!(H->flags & (HOT_DIRTY | HOT_TRIGGER | HOT_STREAMED | HOT_UI | HOT_MOVED)) && H->epoch == _sleepEpoch &&
				!(viewRect.getMaxX() >= H->px - H->w * 0.5f && H->px + H->w * 0.5f >= viewRect.getMinX() &&
				  viewRect.getMaxY() >= H->py - H->h * 0.5f && H->py + H->h * 0.5f >= viewRect.getMinY()))
			{
				if (perfOn) C.visCand++;
				C.pure = !touched;
				return 0;
			}
			// (only now: an animated object out of the layer and off screen is decided on the pool by the two record checks above)
			if (mode == 1 && (H->flags & HOT_ANIM)) return 1;
			bool sigsHold = false;
			if (sleepOK && (H->flags & (HOT_ASLEEP | HOT_DIRTY)) == HOT_ASLEEP && H->epoch == _sleepEpoch)
			{
				sigsHold = hotChanSig(*H) == H->chanSig && hotComboSig(*H) == H->comboSig && !(H->flags & HOT_REUPDATE);
				if (!sigsHold) C.sigWakes++;
			}
			// The pose light path: a settled sleeper whose every wake came from a pose scope (HOT_POSEONLY: transform 2067 / keyframe
			// scale, area scale / turn / move): update() alone, then the record. Not a band sleeper (HOT_FADE) nor a particle-offset object.
			if (sleepOK &&
				(H->flags & (HOT_ASLEEP | HOT_DIRTY | HOT_POSEONLY | HOT_ANIM | HOT_UI | HOT_TRIGGER | HOT_ENTER | HOT_STREAMED | HOT_UIOFF | HOT_UIHID | HOT_FADE)) ==
					(HOT_ASLEEP | HOT_DIRTY | HOT_POSEONLY | HOT_STREAMED) &&
				H->epoch == _sleepEpoch && obj->getParent() && obj->_toggledOn && obj->isActive() && !obj->_rotOv.on && !obj->_particle && !obj->_hasParticle &&
				!obj->coldc()._textLabel && !obj->_isUIObject && !obj->_isTrigger && obj->_visibilityGroupID <= 0 && !isFlipping() &&
				!obj->_screenFlipActive && !obj->_screenFlipWasActive && !_flipRestore)
			{
				const Vec2 rp = obj->getRealPosition();
				const ax::Size rs = gdObjectRectSize(obj);
				const bool inV = viewRect.getMaxX() >= rp.x - rs.width * 0.5f && rp.x + rs.width * 0.5f >= viewRect.getMinX() &&
								 viewRect.getMaxY() >= rp.y - rs.height * 0.5f && rp.y + rs.height * 0.5f >= viewRect.getMinY();
				HotObj probe = *H;
				probe.px = rp.x;
				if (inV && interiorH(probe))
				{
					H->px = rp.x; H->py = rp.y; H->w = rs.width; H->h = rs.height;
					if (perfOn) { C.visCand++; C.visIn++; }
					obj->flushRotation();
					obj->update();
					// applyEnterEffect's settled branch (latch -1, interior = mod 1, no flip, not enter-scaled): the node at the real
					// (double) position - update() put it at the float mirror _startPosition + _startPosOffset, which drifts over many moves
					obj->setPosition(rp);
					H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY | HOT_POSEONLY | HOT_FADE_SETTLED);   // (the setters' own wakes)
					H->chanSig = hotChanSig(*H);
					H->comboSig = hotComboSig(*H);
					if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1 || obj->_animHidden ||
						obj->_fadeBase.size() != 1 + obj->_childSprites.size() || !obj->groupPropsValid() ||
						obj->_enterLatchLeft != -1 && !(H->flags & HOT_FADE) ||
						obj->_enterLatchRight != -1 && !(H->flags & HOT_FADE))
						hotDirtySelf(H->flags);
					C.pose++;
					C.skips++;
					return 0;
				}
			}
			// The recolour light path: a settled sleeper whose only change is what its colours read (channel / group alpha in a fade):
			// update() alone (+ the edge band's steps), then the record re-reads the signatures; else a full processing. Also for toggled-off sleepers.
			if (!sigsHold && sleepOK &&
				((H->flags & (HOT_ASLEEP | HOT_DIRTY | HOT_ANIM | HOT_UI | HOT_TRIGGER | HOT_ENTER | HOT_STREAMED)) == (HOT_ASLEEP | HOT_STREAMED) && obj->getParent() ||
				 (H->flags & (HOT_ASLEEP | HOT_DIRTY | HOT_ANIM | HOT_UI | HOT_TRIGGER | HOT_ENTER | HOT_STREAMED)) == HOT_ASLEEP &&
					 !obj->getParent() && !obj->_toggledOn) &&
				H->epoch == _sleepEpoch && !obj->_rotOv.on && !obj->_particle && !obj->coldc()._textLabel)
			{
				float px = H->px, py = H->py, w = H->w, h = H->h;
				if (H->flags & HOT_MOVED)
				{
					const Vec2 rp = obj->getRealPosition();
					px = rp.x;
					py = rp.y;
					if (H->flags & HOT_TURNED)
					{
						const ax::Size rs = gdObjectRectSize(obj);
						w = rs.width;
						h = rs.height;
					}
				}
				const bool inV = viewRect.getMaxX() >= px - w * 0.5f && px + w * 0.5f >= viewRect.getMinX() && viewRect.getMaxY() >= py - h * 0.5f &&
								 py + h * 0.5f >= viewRect.getMinY();
				HotObj probe = *H;
				probe.px = px;
				if (inV && ((H->flags & HOT_FADE) || interiorH(probe)))
				{
					H->px = px; H->py = py; H->w = w; H->h = h;
					if (perfOn) { C.visCand++; C.visIn++; }
					// (in place of the full processing a black state 1 used to take: its in-view stamp too - the linger grace's)
					if (H->flags & HOT_REUPDATE) obj->_lastInViewFrame = _sleepFrame;
					// a GPU-pose-eligible object in the layer keeps (or takes) its GPU pose and only recolours: the node is not
					// re-asserted, so only its quads' colours change.
					const bool gpuKeep = gpuPoseTo(obj, Vec2(px, py));
					if (!gpuKeep) obj->flushRotation();
					if (H->flags & HOT_FADE) edgeBandLight(obj, *H);
					// (the alpha light path: nothing the colour pass reads changed but the group alpha the GPU owner carries -
					// update() would only set _odAlpha)
					if (gpuKeep && gcolAlphaOnly(obj, H->flags))
					{
						odSlotAdd(2, 1);
					}
					else
					{
					obj->_odColorOnly = gpuKeep;
					const auto tRc0 = ax::g_axOdSlotOn ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
					obj->update();
					if (ax::g_axOdSlotOn)
					{
						odSlotAdd(0, (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - tRc0).count());
						odSlotAdd(1, 1);
					}
					obj->_odColorOnly = false;
					// (as the full processing's applyEnterEffect after update(): the node at the real (double) position, not update()'s
					// float mirror _startPosition + _startPosOffset)
					if (!gpuKeep) obj->setPosition(obj->getRealPosition());
					}
					H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY | HOT_FADE_SETTLED | HOT_REUPDATE);   // (the setters' own wakes)
					if ((H->flags & HOT_FADE) && obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled &&
						obj->_effectOpacityMultipler == 1.f)
						H->flags |= HOT_FADE_SETTLED;
					H->chanSig = hotChanSig(*H);
					H->comboSig = hotComboSig(*H);
					if (obj->_animHidden || obj->_fadeBase.size() != 1 + obj->_childSprites.size() || !obj->groupPropsValid() ||
						((obj->_blackState[0] == 1 || obj->_blackState[1] == 1) && !obj->getParent()))
						hotDirtySelf(H->flags);
					// (black state 1: only the next update() - 1 -> 2 - is left; the next walk's recolour light path runs it)
					else if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1)
						H->flags |= HOT_REUPDATE;
					C.recolor++;
					C.skips++;
					return 0;
				}
			}
			// The enter recolour light path: an enter-ramp sleeper (HOT_ENTER) in the layer whose colour inputs changed gets what its
			// full processing does for an in-view, active object outside a flip, in order: edge fade, update(), enter effect.
			if (!sigsHold && sleepOK &&
				(H->flags & (HOT_ASLEEP | HOT_DIRTY | HOT_ANIM | HOT_UI | HOT_TRIGGER | HOT_ENTER | HOT_STREAMED | HOT_FADE | HOT_UIOFF | HOT_UIHID)) ==
					(HOT_ASLEEP | HOT_ENTER | HOT_STREAMED) &&
				H->epoch == _sleepEpoch && obj->getParent() && obj->_toggledOn && obj->isActive() && !obj->_rotOv.on && !obj->_particle && !obj->_hasParticle &&
				!obj->coldc()._textLabel && !obj->_isUIObject && !obj->_isTrigger && obj->_visibilityGroupID <= 0 && !obj->_screenFlipActive &&
				!obj->_screenFlipWasActive)
			{
				float px = H->px, py = H->py, w = H->w, h = H->h;
				if (H->flags & HOT_MOVED)
				{
					const Vec2 rp = obj->getRealPosition();
					px = rp.x;
					py = rp.y;
					if (H->flags & HOT_TURNED)
					{
						const ax::Size rs = gdObjectRectSize(obj);
						w = rs.width;
						h = rs.height;
					}
				}
				if (viewRect.getMaxX() >= px - w * 0.5f && px + w * 0.5f >= viewRect.getMinX() && viewRect.getMaxY() >= py - h * 0.5f &&
					py + h * 0.5f >= viewRect.getMinY())
				{
					H->px = px; H->py = py; H->w = w; H->h = h;
					if (perfOn) { C.visCand++; C.visIn++; }
					obj->flushRotation();
					updateEdgeFade(obj);
					obj->update();
					applyEnterEffect(obj);
					obj->markOrFlushXform();
					H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY);   // (the setters' own wakes)
					H->chanSig = hotChanSig(*H);
					H->comboSig = hotComboSig(*H);
					// (settled, or something the sleeping rules exclude: the full processing next frame re-decides the record)
					if ((obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled && enterCode(obj, true) != -15 &&
						 enterCode(obj, false) != -15) ||
						obj->_blackState[0] == 1 || obj->_blackState[1] == 1 || obj->_animHidden ||
						obj->_fadeBase.size() != 1 + obj->_childSprites.size() || !obj->groupPropsValid() || obj->getNumberOfRunningActions() != 0)
						hotDirtySelf(H->flags);
					C.enterOnly++;
					C.recolor++;
					C.skips++;
					return 0;
				}
			}
			if (sigsHold)
			{
				// moved only (a move / follow trigger): everything but the position is settled - its full processing
				// would re-set the position from the offset (update() and the settled enter effect) and nothing else
				const bool moved = H->flags & HOT_MOVED;
				// (a settled move is not "touched": with the record refreshed the object's next walk is a pure check, and a no-tick
				// frame right after a tick must not re-run every object that moved in it.)
				if (moved && obj->_rotOv.on) { hotDirtySelf(H->flags); /* (self) */ }   // (a rotation-override pose: the full processing)
				else if (moved)
				{
					const Vec2 rp = obj->getRealPosition();
					H->px = rp.x;
					H->py = rp.y;
					if (H->flags & HOT_TURNED)
					{
						const ax::Size rs = gdObjectRectSize(obj);
						H->w = rs.width;
						H->h = rs.height;
					}
				}
				// (a UI object: the screen box, as inUIBox; both its edge codes are -14 - opaque, no enter effect - so its
				// processing is settled wherever the camera is)
				const ax::Rect& box = (H->flags & HOT_UI) ? uiBox : viewRect;
				const bool inViewH = box.getMaxX() >= H->px - H->w * 0.5f && H->px + H->w * 0.5f >= box.getMinX() &&
									 box.getMaxY() >= H->py - H->h * 0.5f && H->py + H->h * 0.5f >= box.getMinY();
				if (!(H->flags & HOT_DIRTY) && ((H->flags & HOT_TRIGGER) || inViewH) &&
					((H->flags & (HOT_UI | HOT_FADE | HOT_ENTER)) || (H->flags & HOT_TRIGGER) || interiorH(*H)))
				{
					if (perfOn) { C.visCand++; if (inViewH) C.visIn++; }
					if (moved && (H->flags & HOT_TRIGGER))
					{
						obj->flushRotation();
						H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY);
						C.movedOnly++;
					}
					else if (moved && gpuMove && obj->_gpuMoveOk && obj->getParent() && !(H->flags & HOT_ENTER) &&
						(!obj->_rotPending || obj->_mirX == obj->_mirY) && obj->Sprite::getRotationSkewX() == obj->Sprite::getRotationSkewY())
					{
						// GPU pose: only translated / turned about itself since its quads were built, so the vertex shader draws it at its
						// real position and rotation (no quad rebuilt): pose = T(real) R(now - node) T(-node position).
						const Vec2 pN = obj->getPosition();
						const Vec2 pT(H->px, H->py);
						const float thN = obj->Sprite::getRotationSkewX();
						const float thT = obj->_rotPending ? obj->_mirX : thN;
						obj->_gpuTarget = pT;
						obj->_gpuDetached = true;
						if (thT == thN)
						{
							obj->_odAff[0] = 1.f; obj->_odAff[1] = 0.f; obj->_odAff[2] = 0.f; obj->_odAff[3] = 1.f;
							obj->_odDelta = pT - pN;
							odpose::touch();
						}
						else
						{
							// (axmol turns by -degrees: clockwise-positive)
							const float da = -(thT - thN) * 0.017453292519943295f;
							const float c = std::cos(da), sn = std::sin(da);
							obj->_odAff[0] = c; obj->_odAff[1] = sn; obj->_odAff[2] = -sn; obj->_odAff[3] = c;
							obj->_odDelta = Vec2(pT.x - (c * pN.x - sn * pN.y), pT.y - (sn * pN.x + c * pN.y));
							odpose::touch();
						}
						H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY);
						C.gpuMoves++;
						C.movedOnly++;
					}
					else if (moved)
					{
						if (perfOn)   // (perf log "CPU moves": why the GPU pose did not take it)
							g_odCpuMoveWhy[!gpuMove ? 0 : !obj->_gpuMoveOk ? 1 : !obj->getParent() ? 2 : (H->flags & HOT_ENTER) ? 3 :
										   (obj->_rotPending && obj->_mirX != obj->_mirY) ? 4 : 5].fetch_add(1, std::memory_order_relaxed);
						obj->flushRotation();
						obj->setPosition(Vec2(H->px, H->py));
						obj->markOrFlushXform();   // (the parts re-glued by flushAllXform before the frame is drawn, as update()'s)
						H->flags &= ~(HOT_MOVED | HOT_TURNED | HOT_DIRTY);   // (the setter's own wake)
						C.movedOnly++;
					}
					if (H->flags & HOT_ANIM)
					{
						// what the full processing would change: the spin (same expressions as below) and the synced frame animation; a
						// frame that hides / shows the object is picked up by a full processing next frame
						if (obj->_hasRotateAnim && obj->_rotationSpeed != 0.f)
						{
							float rr = fmodf(obj->getRotation() + obj->_rotationSpeed * _lastFrameDt, 360.f);
							if (rr < 0.f) rr += 360.f;
							obj->_spinAcc = fmodf(obj->_spinAcc + obj->_rotationSpeed * _lastFrameDt, 360.f);
							obj->_inSpinUpdate = true;
							obj->setRotation(rr);
							obj->_inSpinUpdate = false;
						}
						if (obj->_animFrames > 1)
						{
							const bool hid = obj->_animHidden;
							obj->updateSyncedAnimation(_animClock);
							H->flags &= ~HOT_DIRTY;   // (setters' own wakes)
							if (obj->_animHidden != hid) { hotDirtySelf(H->flags); /* (self) */ }
						}
						else
							H->flags &= ~HOT_DIRTY;
						C.animOnly++;
						C.skips++;
						return 0;
					}
					if (H->flags & HOT_ENTER)
					{
						// Full processing minus update()'s colour pass (its inputs are the unchanged sleep signatures): edge fade, update()'s
						// opacity / scale / position re-assert, enter effect. Back to a full processing once the effect settled.
						updateEdgeFade(obj);
						obj->applyFadeOnly(obj->_effectOpacityMultipler);
						obj->setScaleX(obj->getStartScale().x * obj->_trScale.x);
						obj->setScaleY(obj->getStartScale().y * obj->_trScale.y);
						obj->setPosition(obj->getRealPosition());
						applyEnterEffect(obj);
						obj->markOrFlushXform();
						H->flags &= ~(HOT_DIRTY | HOT_MOVED | HOT_TURNED);   // (the setters' own wakes)
						if (obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled && enterCode(obj, true) != -15 &&
							enterCode(obj, false) != -15)
						{
							hotDirtySelf(H->flags); /* (self) */
						}
						C.enterOnly++;
						C.skips++;
						return 0;
					}
					if (H->flags & HOT_FADE)
					{
						// (settled inside both ramps with nothing latched: nothing to do, as a plain sleeper - HOT_FADE_SETTLED
						// caches the object's latch / scale / fade state, which only the light path and a refresh change)
						const bool settled = (H->flags & HOT_FADE_SETTLED) && interiorH(*H);
						if (!settled)
						{
							const short l0 = obj->_enterLatchLeft, r0 = obj->_enterLatchRight;
							const bool s0 = obj->_enterScaled;
							touched = true;
							edgeBandLight(obj, *H);
							H->flags &= ~(HOT_DIRTY | HOT_FADE_SETTLED);   // (the opacity setters' own wakes)
							if (obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled && obj->_effectOpacityMultipler == 1.f)
								H->flags |= HOT_FADE_SETTLED;
							C.fadeOnly++;
							// The step left the latch state as it found it: same inputs give the same state and opacity, so the next step
							// does nothing (a pure check for the fast walk's set, also when the camera or object moved).
							if (obj->_enterLatchLeft == l0 && obj->_enterLatchRight == r0 && obj->_enterScaled == s0)
								touched = false;
						}
					}
					C.skips++;
					C.pure = !touched;
					return 0;
				}
			}
			H->flags &= ~HOT_ASLEEP;
		}
		else
		{
			obj = _frameList[fi];
			odwake::t_self = obj;
		}
	fullProcessing:
		if (mode == 1)
		{
			// (perf log: why the light checks sent it to a full processing)
			if (perfOn && H)
			{
				int r = 0;
				if (obj->_isTrigger) r = 1;
				else if (H->epoch != _sleepEpoch) r = 2;
				else if (H->flags & HOT_DIRTY)
				{
					r = 3;
					// (woken: pose-only wakes, and of them asleep in the layer - the pose light path's own checks failed)
					if (H->flags & HOT_POSEONLY)
					{
						perf::s_fullWhy[14].fetch_add(1, std::memory_order_relaxed);
						if ((H->flags & (HOT_ASLEEP | HOT_STREAMED)) == (HOT_ASLEEP | HOT_STREAMED)) perf::s_fullWhy[15].fetch_add(1, std::memory_order_relaxed);
					}
				}
				else if (!(f0 & HOT_ASLEEP)) r = (f0 & HOT_STREAMED) ? 4 : 5;
				else if (!(hotChanSig(*H) == H->chanSig && hotComboSig(*H) == H->comboSig))
				{
					r = 6;
					const bool inV = viewRect.getMaxX() >= H->px - H->w * 0.5f && H->px + H->w * 0.5f >= viewRect.getMinX() &&
									 viewRect.getMaxY() >= H->py - H->h * 0.5f && H->py + H->h * 0.5f >= viewRect.getMinY();
					const int d = (f0 & HOT_ENTER) ? 8 : (f0 & HOT_ANIM) ? 9 : !(f0 & HOT_STREAMED) ? 12 : !inV ? 10 : !((f0 & HOT_FADE) || interiorH(*H)) ? 11 : 13;
					perf::s_fullWhy[d].fetch_add(1, std::memory_order_relaxed);
				}
				else r = 7;   // asleep, signatures hold: out of view / in an edge ramp
				perf::s_fullWhy[r].fetch_add(1, std::memory_order_relaxed);
			}
			// An object out of the layer and off screen (woken by a transform, say): its full processing only re-tests the camera rect
			// and refreshes the record (the !inView branch below), so it runs in the parallel pass; one that turns out in view is deferred.
			if (H && obj && !obj->_isTrigger && !obj->_isUIObject && !obj->getParent() && obj->_visibilityGroupID <= 0 &&
				!obj->_lazy && !obj->_lazyCombo && !inCameraRect(obj, viewRect))
			{
				if (perfOn) C.visCand++;
				const Vec2 rp = obj->getRealPosition();
				const ax::Size rs = gdObjectRectSize(obj);
				H->px = rp.x;
				H->py = rp.y;
				H->w = rs.width;
				H->h = rs.height;
				H->flags &= ~(HOT_DIRTY | HOT_ASLEEP | HOT_STREAMED | HOT_TRIGGER | HOT_UI | HOT_MOVED | HOT_TURNED);
				H->epoch = _sleepEpoch;
				return 0;
			}
			// A group-toggled-off object out of the layer (a toggle's wake): its full processing only writes the object and its record,
			// so it runs in the parallel pass; the serial pass marks it live (markLazyLiveAt). Not for random angle (-11), -15, particle, animation, flip.
			if (!obj || obj->getParent() || obj->_toggledOn || !parFullOK(obj, H))
				return 2;
			C.hidPar = true;
		}
		if (!obj)
			return 0;

		// preUpdateVisibility (:452801-452840): shown only while its texture rect (real position, |scale|, swapped at
		// 90/270, diagonal elsewhere) touches the camera rect, vertically too: nothing slides in from above
		bool inView = obj->_isUIObject ? (obj->_toggledOn && inUIBox(obj)) : inCameraRect(obj, viewRect);
		if (perfOn && mode != 3) { C.visCand++; if (inView) C.visIn++; }
		// a member of a linked class whose sibling is on screen is shown too, offscreen or not (the
		// _toggledOn gate below still keeps a group-disabled member hidden, GD's !obj[550])
		if (!inView && obj->_visibilityGroupID > 0 && visTouched.count(obj->_visibilityGroupID))
			inView = true;
		// Linger (NOT GD): a plain decoration that left the view stays in the layer for lingerN frames at group alpha 0;
		// GD removes it, and sprites reaching past their texture rect (gradients, edge circles) would otherwise still show.
		static constexpr unsigned lingerN = 20u;
		if (inView) obj->_lastInViewFrame = _sleepFrame;
		else if (!obj->_isTrigger && obj->getParent() && obj->_toggledOn && !obj->_isUIObject && !obj->_particle && !obj->_hasParticle &&
				 !obj->_beast && obj->getGameObjectType() == kGameObjectTypeDecoration && obj->_lastInViewFrame &&
				 _sleepFrame - obj->_lastInViewFrame <= lingerN)
		{
			// (a no-change frame's fast walk: nothing moved since it was posed - a pure check, out of the fast set)
			if (mode == 0)
			{
				C.pure = true;
				return 0;
			}
			// Out of view: a GPU-posed one takes its pose with group alpha 0 (quads stay); back in view it is a full processing again,
			// whose update() restores the alpha. One the GPU does not pose leaves the layer below, as in GD.
			if (gpuPoseTo(obj, obj->getRealPosition()))
			{
				if (obj->_odAlpha != 0.f)
				{
					obj->_odAlpha = 0.f;
					odpose::touch();
				}
				return 0;
			}
		}
		if (!obj->_isTrigger && !inView)
		{
			if (perf::path() && H)
			{
				perf::s_offFull++;
				if (H->epoch != _sleepEpoch)
				{
					perf::s_offFullStale++;
				}
				else if (H->flags & HOT_DIRTY)
				{
					perf::s_offFullDirty++;
				}
				else if (H->flags & HOT_STREAMED) perf::s_offFullStreamed++;
			}
			if (obj->getParent()) deactivateObject(obj);
			if (H && obj->_isUIObject && !obj->getParent())
			{
				H->flags = (H->flags & ~(HOT_DIRTY | HOT_MOVED | HOT_TURNED | HOT_ASLEEP | HOT_UIHID | HOT_UIOFF)) | (obj->_toggledOn ? HOT_UIOFF : HOT_UIHID);
				H->epoch = _sleepEpoch;
			}
			if (H && !obj->_isUIObject)
			{
				// off screen and out of the layer now: the record holds until something moves / changes the object
				const Vec2 rp = obj->getRealPosition();
				const ax::Size rs = gdObjectRectSize(obj);
				H->px = rp.x;
				H->py = rp.y;
				H->w = rs.width;
				H->h = rs.height;
				H->flags &= ~(HOT_DIRTY | HOT_ASLEEP | HOT_STREAMED | HOT_TRIGGER | HOT_UI | HOT_MOVED | HOT_TURNED);
				H->epoch = _sleepEpoch;
			}
			return 0;
		}
		obj->flushRotation();   // (a turn of the parallel move kernel: its node notifications before anything reads them)

		// Re-stream only objects that are visible AND not toggled off: a group toggle-off removes the object from the layer
		// and clears _toggledOn, so without this gate the next frame would re-add it.
		if (obj->getParent() == nullptr && obj->_toggledOn)
		{
			int objKind = obj->_childSpritesChannel.empty() ? 0 : obj->_childSpritesChannel[0];

			if (obj->_particle)
				unlingerParticle(obj);
			// GameObject::claimParticle -> GJBaseGameLayer::claimParticle: none left in the pool (40 of this key already
			// claimed) = no idle particle this time (a particle object 2065 has its own claim path)
			if (obj->_particle && (obj->getID() == 2065 || claimParticleSlot(obj)))
			{
				// GD claimParticle (:431680-431688): every object particle is a child of the object layer itself at z = its tag
				// (createParticle :458922): pads 0, orbs + portals 4 - above every B-layer object, below the player and T layers.
				obj->_particle->setLocalZOrder(obj->getID() == 2065 ? BaseGameLayer::packLocalZ(obj->_zLayer, false, obj->_zOrder, 0, 4)   // ParticleGameObject::addMainSpriteToParent (:301723): parentForZLayer(zl, 0, 4) at the object's z order
											   : obj->coldc()._particleGDZ == 0  ? BaseGameLayer::kTrailLocalZ
											   : obj->coldc()._particleGDZ == -2 ? BaseGameLayer::kRegularStreakLocalZ
																		 : BaseGameLayer::kObjParticleLocalZ);
				// orbs: setScale(1.0), no forwarding (byte680 :181388); pads / portals get the object's SIGNED scale
				// (claimParticle :169112-169145): a flipped pad emits downward
				const bool ring = obj->isRingObject();
				obj->_particle->setScaleX(ring || obj->coldc()._particleUnitScale ? 1.f : obj->_startScale.x);
				obj->_particle->setScaleY(ring || obj->coldc()._particleUnitScale ? 1.f : obj->_startScale.y);
				if (obj->getID() == 2065)
					obj->updateParticleObjectTransform();   // applyParticleSettings (:306162)
				obj->applyClaimParticleColors();
				layerFor(obj)->addChild(obj->_particle);
				// particleWasActivated (:302724): Quick Start (key 211) on a system that never ran = 10 updates of min(0.2, life / 10) s
				// (after the add: FREE particles are born at the emitter's world position).
				if (obj->getID() == 2065 && obj->coldc()._particleQuickStart && obj->_particle->getTimeElapsed() <= 0.f)
				{
					const float step = std::min(0.2f, obj->_particle->getLife() / 10.f);
					for (int q = 0; q < 10; q++) obj->_particle->update(step);
				}
				AX_SAFE_RELEASE(obj->_particle);
			}

			// Flat global sort: the object's sprite and flattened detail / black children go into _objectLayer keyed
			// packLocalZ(adjusted z-layer, z order, childZ); prepareForBatch must run BEFORE addChild(obj).

			// The glow goes into _objectLayer too (keyed below) and keeps its own additive blendFunc.
			if (obj->_hasGlow) obj->materializeGlow();
			if (obj->_glowSprite)
			{
				// GD: ONE glow batch per z-layer, under its sprites, above the layer below (activateObject :169466; B1
				// glow z -280 vs sheets -20/-40): keyed at the floor of the blending band (T1 glows above the player)
				obj->_glowSprite->setLocalZOrder(BaseGameLayer::packGdZ(BaseGameLayer::gdBatchZ(obj->_zLayer, true, 5), 0, 0));
				// key 96 (+876) hides the glow (GameObject::setVisible :164690); key 135 Hide (+1106) objects get no glow at
				// all: addGlow returns at once (:165833) and activateObject never shows them (+855, :169462)
				obj->_glowSprite->setVisible(!obj->_hasNoGlow && !obj->_isHide);
				layerFor(obj)->addChild(obj->_glowSprite);
				AX_SAFE_RELEASE(obj->_glowSprite);
			}

			if (!obj->_streamInit)
				obj->prepareForBatch();   // (fills the child kinds gdSpriteZLayer reads)
			obj->setLocalZOrder(BaseGameLayer::packLocalZ(obj->gdSpriteZLayer(objKind), obj->kindBlending(objKind), obj->_zOrder, 0, obj->gdParentMode()));
			layerFor(obj)->addChild(obj);   // a UI object: GD's UI node (parentForZLayer uiObject = 1), same batch keys
			// GD's tie-break for equal z orders is arrival = unique id (seen in real GD), not the stream-in order
			obj->_flatSeq = (uint32_t)obj->_uniqueID & 0x7fffff;
			obj->applyFlatKey(obj, obj->getLocalZOrder(), 0);
			AX_SAFE_RELEASE(obj);
			obj->reattachFlatChildren();  // assign each flattened child its packed key + add to _objectLayer
			// GPU translation: the object owns its quads (node, flattened parts, glow); it can be moved by the vertex shader
			// only if every one of them is a plain retained sprite
			{
				// ...and drawn from the object layer's retained runs at all: a sprite class the layer does not batch is visited on
				// its own, at its node transform, without the pose
				auto plain = [](ax::Sprite* sp) {
					auto* ps = sp->getProgramState();
					return GDRangeNode::isBatchClass(sp) && sp->getChildren().empty() && ps && ps->getProgram() &&
						   ps->getProgram()->getProgramType() == ax::rhi::ProgramType::POSITION_TEXTURE_COLOR;
				};
				// (decorations only: gameplay objects' node positions are read by collision effects - orb rings, pickups;
				// text objects carry a label that follows the node)
				bool ok = GDRangeNode::gpuMoveOn() && obj->getGameObjectType() == kGameObjectTypeDecoration && !obj->coldc()._textLabel &&
						  obj->getID() != 914 && obj->getID() != 1615 && !obj->_particle && !obj->_hasParticle && !obj->_beast &&
						  !GDBeastSprite::isBeastID(obj->getID()) && !obj->_isUIObject && plain(obj);
				// (an object in no group is never moved by a trigger: it takes no slot in the runs' tables)
				ok = ok && !obj->_groups.empty();
				for (ax::Sprite* c : obj->_flatChildren) ok = ok && plain(c);
				if (obj->_glowSprite) ok = ok && plain(obj->_glowSprite);
				ax::Sprite* owner = ok ? obj : nullptr;
				obj->_odOwner = owner;
				for (ax::Sprite* c : obj->_flatChildren) c->_odOwner = owner;
				if (obj->_glowSprite) obj->_glowSprite->_odOwner = owner;
				obj->_gpuMoveOk = ok;
			}
		}

		// (the serial pass: the layer adds done, the rest on the pool after it)
		if (mode == 2 && C.parOK && parFullOK(obj, H))
		{
			C.parLater = true;
			return 0;
		}
		obj->setActive(true);
		{
			// screenFlipObject inputs (applied inside update(), see GameObject.cpp)
			obj->_screenFlipActive = isFlipping();
			if (obj->_screenFlipActive)
			{
				const float W = Director::getInstance()->getVisibleSize().width;
				const float g = _flipDir == -1.f ? 1.f - _flipValue : _flipValue;
				const float bx = obj->getStartPosition().x + obj->_startPosOffset.x;
				obj->_screenFlipShiftX = (W - 2.f * (bx - m_obCamPos.x)) * g;
				obj->_screenFlipSprite = _flipDir == 1.f ? _flipValue >= 0.5f : _flipValue <= 0.5f;
			}
		}
		updateEdgeFade(obj);
		if (GameObject::isScaleFadeRing(obj->getID())) obj->updateScaleFadeRing(_animClock);
		else if (obj->getID() == 2063) obj->updateCheckpointAnimation(_animClock);
		// PlayLayer::updateVisibility (2.2081 :409438-409442): a collectible (type 30) hovers by the hover node's y
		if (_hoverNode && obj->getGameObjectType() == kGameObjectTypeCollectible && GameObject::hasHoverChild(obj->getID()))
			obj->updateInteractiveHover(_hoverNode->getPositionY());
		obj->update();

		// Auto-rotation: on-screen objects spin by their per-object speed (deg/sec, CW-positive) over the real frame time;
		// update() never touches rotation, so the angle accumulates.
		if (obj->_hasRotateAnim && obj->_rotationSpeed != 0.f)
		{
			float r = fmodf(obj->getRotation() + obj->_rotationSpeed * _lastFrameDt, 360.f);
			if (r < 0.f) r += 360.f;
			obj->_spinAcc = fmodf(obj->_spinAcc + obj->_rotationSpeed * _lastFrameDt, 360.f);
			obj->_inSpinUpdate = true;
			obj->setRotation(r);
			obj->_inSpinUpdate = false;
		}

		// (GD re-scales rings from the music here, setRScale :95998; ours is ringScaleBoost inside obj->update())

		// frame animations (PlayLayer::updateVisibility :95982-95986: updateSyncedAnimation(+792, -1))
		const bool animHidBefore = obj->_animHidden;
		if (obj->_animFrames > 1) obj->updateSyncedAnimation(_animClock);
		if (obj->_particle && obj->getID() == 2065) obj->updateParticleSync(_animClock);
		// AnimatedGameObject monsters: a GDBeastSprite stands in for the single-frame sprite
		if (GDBeastSprite::isBeastID(obj->getID()) && !obj->_isTrigger)
		{
			if (!obj->_beast)
				if (auto b = GDBeastSprite::create(obj->getID()))
				{
					layerFor(obj)->addChild(b, BaseGameLayer::packLocalZ(obj->_zLayer, false, obj->_zOrder, 0, obj->gdParentMode()));
					obj->_beast = b;
				}
			if (auto b = static_cast<GDBeastSprite*>(obj->_beast))
			{
				b->setPosition(obj->getPosition());
				b->setRotation(obj->getRotation());
				b->setScaleX(obj->getScaleX());
				b->setScaleY(obj->getScaleY());
				b->setVisible(obj->_toggledOn);
				b->setOpacity(obj->getOpacity());
				Color32 sec = Color32::white;   // default secondary mode 1011
				if (obj->_secColorChannel > 0 && _colorChannels.contains(obj->_secColorChannel))
					sec = _colorChannels[obj->_secColorChannel].shown();
				b->setGlowEnabled(!obj->_hasNoGlow);
				b->setColors(Color32(obj->getColor()), sec, _beastGlowColor);
				obj->setVisible(false);   // the AnimatedGameObject's own quad is not drawn
			}
		}

		this->applyEnterEffect(obj);   // (the edge fade was set before update(): updateEdgeFade)
		if (isFlipping()) {}   // screenFlipObject now runs inside GameObject::update
		else if (_flipRestore && !obj->_hasRotateAnim && obj->getRotation() != obj->_startRotation)
			obj->restoreStartRotation();

		// object sleeping: refresh the record from the processed object and decide whether it can sleep from the next frame
		if (H)
		{
			const Vec2 rp = obj->getRealPosition();
			const ax::Size rs = gdObjectRectSize(obj);
			H->px = rp.x;
			H->py = rp.y;
			H->w = rs.width;
			H->h = rs.height;
			H->mainCh = obj->_mainColor;
			H->secCh = obj->_secColor;
			if (!H->combo && !obj->_groupProps.empty() && obj->groupPropsValid())
			{
				auto& c = _groupCombos[obj->_groupProps];
				if (!c) { c = std::make_unique<GroupCombo>(); c->groups = obj->_groupProps; }
				H->combo = c.get();
			}
			bool globalCh = obj->_hasGlow || obj->_secColorChannel == 1012;
			for (auto k : obj->_childSpritesChannel) globalCh |= k == 2;
			const bool noEdge = obj->_ignoreEnter && obj->_ignoreFade && obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled &&
								!obj->_isUIObject && !obj->_screenFlipActive && !obj->_screenFlipWasActive;
			H->flags = (H->flags & ~(HOT_DIRTY | HOT_TRIGGER | HOT_GLOBALCH | HOT_STREAMED | HOT_UI | HOT_MOVED | HOT_TURNED | HOT_UIOFF | HOT_UIHID | HOT_NOEDGE | HOT_REUPDATE)) | (obj->_isTrigger ? HOT_TRIGGER : 0u) |
					   (globalCh ? HOT_GLOBALCH : 0u) | (obj->getParent() ? HOT_STREAMED : 0u) | (obj->_isUIObject ? HOT_UI : 0u) | (noEdge ? HOT_NOEDGE : 0u);
			H->epoch = _sleepEpoch;
			const int oid = obj->getID();
			const bool animSleeper = obj->_hasRotateAnim || obj->_animFrames > 1;
			const bool ui = obj->_isUIObject;
			const bool eligible = sleepOK && (!ui || obj->_toggledOn) && !obj->_particle &&
								  !obj->_beast && !GDBeastSprite::isBeastID(oid) && !GameObject::isScaleFadeRing(oid) && oid != 2063 && !obj->hasAudioScale() &&
				!(GameObject::hasHoverChild(oid) && obj->getGameObjectType() == kGameObjectTypeCollectible) &&
								  !obj->_invisibleBlock && obj->getEnterEffectID() == 0 && !obj->_ringTriggerScaling &&
								  obj->_visibilityGroupID <= 0 && !obj->_screenFlipActive && !obj->_screenFlipWasActive &&
								  (ui || obj->_isTrigger || (obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled)) &&
								  enterCode(obj, true) != -15 && enterCode(obj, false) != -15 && obj->_blackState[0] != 1 &&
								  obj->_blackState[1] != 1 && (obj->_groups.empty() || H->combo) &&
								  obj->getNumberOfRunningActions() == 0 &&
								  (obj->_isTrigger || obj->getParent() || !obj->_toggledOn) && (ui || obj->_isTrigger || interiorH(*H));
			const bool sleepStats = (mode == 0 || mode == 2) && odGetenv("OPENDASH_PERFLOG") != nullptr;
			if (sleepStats && !eligible)
			{
				// (perf log: the first failing condition)
				int r = 0;
				if (!sleepOK) r = 1;
				else if (obj->_isUIObject) r = 2;
				else if (obj->_particle) r = 9;
				else if (obj->_beast || GDBeastSprite::isBeastID(oid)) r = 10;
				else if (GameObject::isScaleFadeRing(oid)) r = 12;
				else if (obj->hasAudioScale()) r = 3;
				else if (obj->_invisibleBlock || obj->getEnterEffectID() != 0 || obj->_ringTriggerScaling || obj->_visibilityGroupID > 0) r = 4;
				else if (obj->_screenFlipActive || obj->_screenFlipWasActive) r = 5;
				else if (obj->_enterLatchLeft != -1 || obj->_enterLatchRight != -1 || obj->_enterScaled) r = 6;
				else if (enterCode(obj, true) == -15 || enterCode(obj, false) == -15) r = 7;
				else if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1) r = 8;
				else if (!(obj->_groups.empty() || H->combo)) r = 0;
				else if (anyGroupPulse(obj->_groups)) r = 11;
				else if (obj->getNumberOfRunningActions() != 0) r = 0;
				else if (!(obj->_isTrigger || obj->getParent() || !obj->_toggledOn)) r = 13;
				else if (!interiorH(*H)) r = 14;
				_sleepWhy[r]++;
			}
			if (sleepStats && obj->_isTrigger) _sleepWhy[15]++;   // (r15: full processings of triggers)
			if (sleepStats && !eligible && obj->_isTrigger)
			{
				int t = 15;
				if (!sleepOK) t = 1;
				else if (obj->_particle || obj->_beast || GDBeastSprite::isBeastID(oid) || GameObject::isScaleFadeRing(oid) || oid == 2063 || obj->hasAudioScale()) t = 2;
				else if (obj->_invisibleBlock || obj->getEnterEffectID() != 0 || obj->_ringTriggerScaling) t = 3;
				else if (obj->_visibilityGroupID > 0) t = 4;
				else if (obj->_screenFlipActive || obj->_screenFlipWasActive) t = 5;
				else if (enterCode(obj, true) == -15 || enterCode(obj, false) == -15) t = 7;
				else if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1) t = 8;
				else if (!(obj->_groups.empty() || H->combo)) t = 9;
				else if (obj->getNumberOfRunningActions() != 0) t = 11;
				s_trigWhy[t]++;
			}
			H->flags = (H->flags & ~(HOT_ANIM | HOT_FADE | HOT_FADE_RECT0 | HOT_FADE_SETTLED | HOT_ENTER)) | (animSleeper ? HOT_ANIM : 0u);
			// the edge-band light path: everything above but the band conditions (latch / interior), default enter code
			// on both sides, nothing that overrides the fade (intrinsic don't-fade, hidden, debug hide), no animation
			if (sleepStats && !eligible && sleepOK && !ui && !obj->_isTrigger)
			{
				int b = 15;
				if (animSleeper) b = 1;
				else if (obj->_particle || obj->_beast || GDBeastSprite::isBeastID(oid) || GameObject::isScaleFadeRing(oid) || obj->hasAudioScale()) b = 2;
				else if (obj->_invisibleBlock || obj->getEnterEffectID() != 0 || obj->_ringTriggerScaling || obj->_visibilityGroupID > 0) b = 3;
				else if (enterCode(obj, true) != -2 || enterCode(obj, false) != -2) b = 4;
				else if (!((obj->_enterLatchLeft == -1 || obj->_enterLatchLeft == -2) && (obj->_enterLatchRight == -1 || obj->_enterLatchRight == -2))) b = 5;
								else if (obj->_animHidden || obj->_destroyed || obj->_isHide) b = 7;
				else if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1) b = 8;
				else if (!(obj->_groups.empty() || H->combo)) b = 9;
				else if (anyGroupPulse(obj->_groups)) b = 10;
				else if (obj->getNumberOfRunningActions() != 0) b = 11;
				else if (!(obj->getParent() || !obj->_toggledOn)) b = 12;
				else if (obj->_fadeBase.size() != 1 + obj->_childSprites.size()) b = 13;
				else if (!(obj->getPosition() == obj->getRealPosition() && obj->getScaleX() == obj->getStartScale().x * obj->_trScale.x &&
						   obj->getScaleY() == obj->getStartScale().y * obj->_trScale.y)) b = 14;
				_bandWhy[b]++;
			}
			if (!eligible && sleepOK && !ui && !obj->_isTrigger && !animSleeper && !obj->_particle && !obj->_beast &&
				!GDBeastSprite::isBeastID(oid) && !GameObject::isScaleFadeRing(oid) && oid != 2063 && !obj->hasAudioScale() &&
				!(GameObject::hasHoverChild(oid) && obj->getGameObjectType() == kGameObjectTypeCollectible) && !obj->_invisibleBlock &&
				obj->getEnterEffectID() == 0 && !obj->_ringTriggerScaling && obj->_visibilityGroupID <= 0 && !obj->_screenFlipActive &&
				!obj->_screenFlipWasActive && enterCode(obj, true) == -2 && enterCode(obj, false) == -2 &&
				(obj->_enterLatchLeft == -1 || obj->_enterLatchLeft == -2) && (obj->_enterLatchRight == -1 || obj->_enterLatchRight == -2) &&
				!obj->_animHidden && !obj->_destroyed && !obj->_isHide && obj->_blackState[0] != 1 &&
				obj->_blackState[1] != 1 && (obj->_groups.empty() || H->combo) &&
				obj->getNumberOfRunningActions() == 0 && (obj->getParent() || !obj->_toggledOn) && obj->_fadeBase.size() == 1 + obj->_childSprites.size() &&
				// settled where applyEnterEffect's code -2 restore() would put it (a just-finished -5..-13 / -3 / -4 latch can leave
				// it displaced or scaled)
				obj->getPosition() == obj->getRealPosition() && obj->getScaleX() == obj->getStartScale().x * obj->_trScale.x &&
				obj->getScaleY() == obj->getStartScale().y * obj->_trScale.y)
			{
				const int fid = oid;
				const bool rectFromObject = fid == 925 || fid == 926 || (fid >= 1019 && fid <= 1021) || fid == 1049 || fid == 1120 ||
											(fid >= 1122 && fid <= 1127) || (fid >= 1132 && fid <= 1139) || fid == 1170 ||
											(fid >= 1241 && fid <= 1246) || (fid >= 1758 && fid <= 1763) || (fid >= 4401 && fid <= 4539);
				H->flags |= HOT_FADE | HOT_ASLEEP | (rectFromObject ? HOT_FADE_RECT0 : 0u) |
							(obj->_enterLatchLeft == -1 && obj->_enterLatchRight == -1 && !obj->_enterScaled && obj->_effectOpacityMultipler == 1.f
								 ? HOT_FADE_SETTLED : 0u);
				if (sleepStats) _bandWhy[0]++;
				H->epoch = _sleepEpoch;
				H->chanSig = hotChanSig(*H);
				H->comboSig = hotComboSig(*H);
			}
			// The enter light path: as the edge-band one, with any coded enter effect latched / pending. Not -15 custom channel effects
			// (they tint) nor -11 (its start draws GameToolbox's random angle in walk order). GD walks in-view triggers too (preUpdateVisibility 0x236200).
			const bool customReady = !s_customEnterFxDirty && _varianceSeeded && obj->_varianceIndex >= 0;
			auto customOK = [&](bool left) {
				if (!customReady) return false;
				const auto& m = s_customEnterFx[left ? 0 : 1];
				auto ci = m.find(obj->_enterChannel);
				if (ci == m.end()) return false;
				for (const CustomEnterFx& e : ci->second)
					if (e.id == 3021) return false;
				return true;
			};
			const bool customL = enterCode(obj, true) == -15 && customOK(true), customR = enterCode(obj, false) == -15 && customOK(false);
			auto plainCode = [](int c) { return c <= -2 && c >= -14 && c != -11; };
			auto plainLatch = [](short l) { return l == -1 || (l <= -2 && l >= -14 && l != -11); };
			const bool codesOK = (plainCode(enterCode(obj, true)) || customL) && (plainCode(enterCode(obj, false)) || customR);
			const bool latchOK = (plainLatch(obj->_enterLatchLeft) || (customL && obj->_enterLatchLeft == -15)) &&
								 (plainLatch(obj->_enterLatchRight) || (customR && obj->_enterLatchRight == -15));
			if (!eligible && !(H->flags & HOT_FADE) && sleepOK && !ui && (!obj->_isTrigger || customL || customR) && !animSleeper && !obj->_particle &&
				!obj->_beast && !GDBeastSprite::isBeastID(oid) && !GameObject::isScaleFadeRing(oid) && oid != 2063 && !obj->hasAudioScale() &&
				!(GameObject::hasHoverChild(oid) && obj->getGameObjectType() == kGameObjectTypeCollectible) &&
				!obj->_invisibleBlock && obj->getEnterEffectID() == 0 && !obj->_ringTriggerScaling && obj->_visibilityGroupID <= 0 &&
				!obj->_screenFlipActive && !obj->_screenFlipWasActive && codesOK && latchOK && !obj->_animHidden && !obj->_destroyed && !obj->_isHide &&
				obj->_blackState[0] != 1 && obj->_blackState[1] != 1 && (obj->_groups.empty() || H->combo) &&
				obj->getNumberOfRunningActions() == 0 && obj->getParent() && obj->_fadeBase.size() == 1 + obj->_childSprites.size() &&
				!obj->_rotOv.on)
			{
				H->flags |= HOT_ENTER | HOT_ASLEEP;
				H->epoch = _sleepEpoch;
				H->chanSig = hotChanSig(*H);
				H->comboSig = hotComboSig(*H);
			}
			if (sleepStats && !eligible && !(H->flags & (HOT_FADE | HOT_ENTER)) && sleepOK && !ui && !obj->_isTrigger)
			{
				int w = 15;
				if (animSleeper) w = 1;
				else if (obj->_particle || obj->_beast || GDBeastSprite::isBeastID(oid) || GameObject::isScaleFadeRing(oid) || obj->hasAudioScale()) w = 2;
				else if (obj->_invisibleBlock || obj->getEnterEffectID() != 0 || obj->_ringTriggerScaling || obj->_visibilityGroupID > 0) w = 3;
				else if (!plainCode(enterCode(obj, true)) || !plainCode(enterCode(obj, false))) w = 4;
				else if (!plainLatch(obj->_enterLatchLeft) || !plainLatch(obj->_enterLatchRight)) w = 5;
				else if (obj->_animHidden || obj->_destroyed || obj->_isHide) w = 6;
				else if (obj->_blackState[0] == 1 || obj->_blackState[1] == 1) w = 7;
				else if (!(obj->_groups.empty() || H->combo)) w = 8;
				else if (anyGroupPulse(obj->_groups)) w = 9;
				else if (obj->getNumberOfRunningActions() != 0) w = 10;
				else if (!obj->getParent()) w = 11;
				else if (obj->_fadeBase.size() != 1 + obj->_childSprites.size()) w = 12;
				else if (obj->_rotOv.on) w = 13;
				else if (obj->_screenFlipActive || obj->_screenFlipWasActive) w = 14;
				_enterWhy[w]++;
			}
			// a frame animation that just hid / showed the object: the next frame's edge fade applies it (full processing)
			if (obj->_animHidden != animHidBefore) { hotDirtySelf(H->flags); /* (self) */ }
			if (eligible)
			{
				H->flags |= HOT_ASLEEP;
				H->epoch = _sleepEpoch;
				H->chanSig = hotChanSig(*H);
				H->comboSig = hotComboSig(*H);
			}
			else if (mode == 1 || mode == 3) C.wakes++;
			else
				_sleepWakes++;
		}
		return 0;
	};
	// (a lazy member the walk's full processing put in the layer stays lazy - BaseGameLayer::_lazyLive)
	auto markLazyLiveAt = [&](size_t fi) {
		if (!_lazyOn) return;
		GameObject* o = nullptr;
		if (useHot) { const uint32_t hx = _frameHotIdx[fi]; if (hx < _hot.size()) o = _hot[hx].o; }
		else o = _frameList[fi];
		if (o && o->_lazy && !o->_lazyLive) markLazyLive(o);
	};
	VisCtr mainC;
	const bool parWalk = useHot && sleepOK && nCand >= 512 && OdPool::get().threads() > 1;
	auto armFast = [&] {
		fw.owner = this;
		fw.valid = true;
		fw.tick = GameObject::s_physTick;
		fw.prev = prevSection;
		fw.next = nextSection;
		fw.view = viewRect;
		fw.camX = m_obCamPos.x;
		fw.w = winSize.width / cameraZoom();
		fw.epoch = _sleepEpoch;
	};
	if (fastWalk)
	{
		const auto tSer0 = std::chrono::steady_clock::now();
		// (the set shrinks to the candidates that again did more than a side-effect-free asleep check: the set comes from the
		// last full walk, and a moved object's next walks are pure checks.)
		if (!s_wokenFi.empty())
		{
			// (the woken candidates merged in, candidate order, each once)
			std::sort(s_wokenFi.begin(), s_wokenFi.end());
			s_wokenFi.erase(std::unique(s_wokenFi.begin(), s_wokenFi.end()), s_wokenFi.end());
			static std::vector<size_t> merged;
			merged.clear();
			std::set_union(fw.set.begin(), fw.set.end(), s_wokenFi.begin(), s_wokenFi.end(), std::back_inserter(merged));
			fw.set.swap(merged);
		}
		size_t keep = 0;
		for (size_t fi : fw.set)
		{
			mainC.pure = false;
			visStep(fi, 0, mainC);
			markLazyLiveAt(fi);
			if (!mainC.pure) fw.set[keep++] = fi;
		}
		fw.set.resize(keep);
		if (perfOn) perf::s_visSerMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tSer0).count();
		armFast();
	}
	else if (!parWalk)
		for (size_t fi = 0; fi < nCand; fi++) { visStep(fi, 0, mainC); markLazyLiveAt(fi); }
	else
	{
		GameObject::prewarmFrameChannels(this);   // (update()'s per-frame channel cache: filled before the threads read it)
		// (hotComboSig fills its per-frame cache on the walk's threads)
		struct WalkBuf
		{
			std::vector<std::pair<ax::Node*, int>> notices;
			std::vector<GameObject*> xform;
			std::vector<uint64_t> deferred;   // candidate << 2 | (1 = from the top, 2 = full processing)
			std::vector<size_t> touched;      // (the fast path's set: light paths done here)
			VisCtr C;
		};
		static std::mutex wm;
		static std::vector<WalkBuf*> wbufs;
		// (the fast path's set: every candidate that did more than a side-effect-free asleep check, marked by its thread)
		static std::vector<uint8_t> s_fastMark;
		s_fastMark.assign(nCand, 0);
		const auto tPar0 = std::chrono::steady_clock::now();
		static constexpr size_t walkGrain = 128;
		OdPool::get().run(nCand, walkGrain, [&](size_t b0, size_t e0) {
			thread_local WalkBuf* wb = nullptr;
			if (!wb)
			{
				wb = new WalkBuf();
				std::lock_guard<std::mutex> l(wm);
				wbufs.push_back(wb);
			}
			OdNotifyDefer::tl = &wb->notices;
			GameObject::s_xformSink = &wb->xform;
			for (size_t fi = b0; fi < e0; fi++)
			{
				if (fi + 4 < e0)
					if (const uint32_t h4 = _frameHotIdx[fi + 4]; h4 < _hot.size()) OD_PREFETCH(&_hot[h4]);
				wb->C.pure = false;
				wb->C.hidPar = false;
				if (const int r = visStep(fi, 1, wb->C)) wb->deferred.push_back(((uint64_t)fi << 2) | (uint64_t)r);
				else if (wb->C.hidPar) wb->deferred.push_back(((uint64_t)fi << 2) | 3u);
				else if (!wb->C.pure) s_fastMark[fi] = 1;
			}
			OdNotifyDefer::tl = nullptr;
			odwake::t_self = nullptr;
			GameObject::s_xformSink = nullptr;
		});
		const auto tMerge0 = std::chrono::steady_clock::now();
		odLap.lap(5);
		static std::vector<uint64_t> deferred;
		deferred.clear();
		static std::vector<size_t> s_parRest;
		s_parRest.clear();
		fw.set.clear();
		{
			std::lock_guard<std::mutex> l(wm);
			for (WalkBuf* wb : wbufs)
			{
				if (OdNotifyDefer::replay) OdNotifyDefer::replay(wb->notices);
				else
				{
					for (auto& [node, kind] : wb->notices) node->odNotify(kind);
					wb->notices.clear();
				}
				GameObject::takeXformSink(wb->xform);
				deferred.insert(deferred.end(), wb->deferred.begin(), wb->deferred.end());
				wb->deferred.clear();
				mainC.visCand += wb->C.visCand; mainC.visIn += wb->C.visIn; mainC.sigWakes += wb->C.sigWakes; mainC.movedOnly += wb->C.movedOnly;
				mainC.animOnly += wb->C.animOnly; mainC.skips += wb->C.skips; mainC.fadeOnly += wb->C.fadeOnly; mainC.gpuMoves += wb->C.gpuMoves; mainC.enterOnly += wb->C.enterOnly; mainC.recolor += wb->C.recolor; mainC.pose += wb->C.pose; _sleepWakes += wb->C.wakes;
				wb->C = VisCtr{};
			}
		}
		std::sort(deferred.begin(), deferred.end());
		for (uint64_t d : deferred) s_fastMark[(size_t)(d >> 2)] = 1;
		// (the marks are sparse - a few hundred of ~28k - read 8 at a time, the same set in the same order)
		size_t fiAt = 0;
		const uint8_t* mk = s_fastMark.data();
		for (; fiAt + 8 <= nCand; fiAt += 8)
		{
			uint64_t w8;
			std::memcpy(&w8, mk + fiAt, 8);
			if (!w8) continue;
			for (size_t j = fiAt; j < fiAt + 8; j++)
				if (mk[j]) fw.set.push_back(j);
		}
		for (size_t fi = fiAt; fi < nCand; fi++)
			if (s_fastMark[fi]) fw.set.push_back(fi);
		armFast();
		odLap.lap(6);
		const auto tSer0 = std::chrono::steady_clock::now();
		for (uint64_t d : deferred)
		{
			if ((d & 3) == 3)   // (processed on the pool: a toggled-off object's full processing)
			{
				markLazyLiveAt((size_t)(d >> 2));
				continue;
			}
			mainC.parOK = true;
			mainC.parLater = false;
			visStep((size_t)(d >> 2), (d & 3) == 1 ? 0 : 2, mainC);
			mainC.parOK = false;
			if (mainC.parLater) s_parRest.push_back((size_t)(d >> 2));
			markLazyLiveAt((size_t)(d >> 2));
		}
		// the rest of the full processings whose layer adds were done above, on the pool
		if (!s_parRest.empty())
		{
			static std::vector<WalkBuf*> rbufs;
			OdPool::get().run(s_parRest.size(), 64, [&](size_t b0, size_t e0) {
				thread_local WalkBuf* rb = nullptr;
				if (!rb)
				{
					rb = new WalkBuf();
					std::lock_guard<std::mutex> l(wm);
					rbufs.push_back(rb);
				}
				OdNotifyDefer::tl = &rb->notices;
				GameObject::s_xformSink = &rb->xform;
				for (size_t i = b0; i < e0; i++) visStep(s_parRest[i], 3, rb->C);
				OdNotifyDefer::tl = nullptr;
				odwake::t_self = nullptr;
				GameObject::s_xformSink = nullptr;
			});
			std::lock_guard<std::mutex> l(wm);
			for (WalkBuf* rb : rbufs)
			{
				if (OdNotifyDefer::replay) OdNotifyDefer::replay(rb->notices);
				else
				{
					for (auto& [node, kind] : rb->notices) node->odNotify(kind);
					rb->notices.clear();
				}
				GameObject::takeXformSink(rb->xform);
				_sleepWakes += rb->C.wakes;
				rb->C = VisCtr{};
			}
			s_parRest.clear();
		}
		if (perfOn)
		{
			perf::s_visParMs += std::chrono::duration<double, std::milli>(tSer0 - tPar0).count();
			perf::s_visPreSub[5] += std::chrono::duration<double, std::milli>(tSer0 - tMerge0).count();   // (walk merge, in "rest")
			perf::s_visSerMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tSer0).count();
			perf::s_visDeferred += deferred.size();
		}
	}
	if (perfOn) { perf::s_visCand += mainC.visCand; perf::s_visIn += mainC.visIn; }
	_sleepSigWakes += mainC.sigWakes;
	_sleepMovedOnly += mainC.movedOnly;
	_sleepAnimOnly += mainC.animOnly;
	_sleepSkips += mainC.skips;
	_sleepFadeOnly += mainC.fadeOnly;
	_sleepGpuMoves += mainC.gpuMoves;
	_sleepEnterOnly += mainC.enterOnly;
	_sleepRecolor += mainC.recolor;
	_sleepPose += mainC.pose;
	odwake::t_self = nullptr;
	visLap(perf::s_visWalkMs);
	odLap.lap(7);
	processAreaTints();   // updateVisibility :96090 (processAreaVisualActions after the objects)

	// (a fast walk: the last walk left that section and nothing changed since)
	if (!fastWalk && _prevSection - 1 >= 0 && _sectionObjects.size() != 0 && _prevSection <= _sectionObjects.size())
	{
		// (a snapshot, as the copy it was - into a kept buffer: no allocation every frame)
		static std::vector<GameObject*> section;
		section.assign(_sectionObjects[_prevSection - 1].begin(), _sectionObjects[_prevSection - 1].end());
		for (size_t j = 0; j < section.size(); j++)
		{
			odwake::t_self = section[j];   // (left the walked sections: no candidate of a no-change frame, its wake is not a change)
			deactivateObject(section[j]);
		}
	}
	// preUpdateVisibility 0x236200 (+0x1030): an object that changed section while in the layer and now sits outside the
	// walked sections is deactivated
	for (GameObject* o : _movedActive)
	{
		o->_inMovedActive = false;
		// (not particle objects / triggers: their systems linger like any deactivated emitter, see updateLingerParticles)
		if (!o->_isTrigger && !o->_particle && o->_section >= 0 && (o->_section < prevSection || o->_section >= nextSection) && (o->getParent() || o->isActive()))
		{
			odwake::t_self = o;
			deactivateObject(o);
		}
	}
	odwake::t_self = nullptr;
	_movedActive.clear();
	// (after skipped frames the camera may have passed more than one section: those are left too)
	if (caughtUp)
		for (int sk = std::max(0, _prevSection); sk <= prevSection - 2 && sk < (int)_sectionObjects.size(); sk++)
		{
			auto section = _sectionObjects[sk];
			for (size_t j = 0; j < section.size(); j++)
				deactivateObject(section[j]);
		}

	odLap.lap(8);
	// lazy members the walk put in the layer are ordinary objects again (sections, move lists) until they leave it; the
	// ones that left it this frame go back to their combination
	if (_lazyOn && useHot && !fastWalk)
	{
		// Live lazy members: one the walk no longer reached left the walked sections (an eager object's section would be
		// deactivated), so it is deactivated and dropped here; the "still reached" test runs on the pool for a long list.
		auto reached = [&](const LazyCombo* cp, uint32_t mk) {
			const LazyCombo::MInfo& mi = cp->info[mk];
			return (mi.seen == _lazyWalk || (mi.skip && _lazyClusters[mi.cl].skipWalk == _lazyWalk)) && mi.lazy;
		};
		static std::vector<uint8_t> s_liveKeep;
		const bool parLive = _lazyLive.size() >= 2048 && OdPool::get().threads() > 1;
		if (parLive)
		{
			s_liveKeep.resize(_lazyLive.size());
			OdPool::get().run(_lazyLive.size(), 512, [&](size_t b0, size_t e0) {
				for (size_t k = b0; k < e0; k++) s_liveKeep[k] = reached(_lazyLive[k].first, _lazyLive[k].second) ? 1 : 0;
			});
		}
		// (the loop below keeps every entry in place up to the first drop - most ticks drop none - so it
		// starts there, found by memchr over the marks)
		size_t w = 0, k0 = 0;
		if (parLive)
		{
			const void* z = std::memchr(s_liveKeep.data(), 0, _lazyLive.size());
			k0 = w = z ? (size_t)(static_cast<const uint8_t*>(z) - s_liveKeep.data()) : _lazyLive.size();
		}
		for (size_t k = k0; k < _lazyLive.size(); k++)
		{
			const auto [cp, mk] = _lazyLive[k];
			if (parLive ? s_liveKeep[k] != 0 : reached(cp, mk)) { _lazyLive[w++] = {cp, mk}; continue; }
			LazyCombo::MInfo& mi = cp->info[mk];
			GameObject* m = cp->members[mk];
			if (m->_lazy && (m->getParent() || m->isActive()))
			{
				odwake::t_self = m;   // (no candidate any more: not a change for the next frame)
				deactivateObject(m);
				odwake::t_self = nullptr;
			}
			m->_lazyLive = false;
			mi.live = 0;
		}
		_lazyLive.resize(w);
	}
	bulkLeft.reset();
	odLap.lap(9);
	if (!_blendFlipped.empty())
	{
		reparentBlendFlips(useHot, useHot ? _frameHotIdx.size() : _frameList.size());
	}
	odLap.lap(10);
	if (!_lazyRejoin.empty())
	{
		for (GameObject* o : _lazyRejoin) tryRejoinLazy(o);
		_lazyRejoin.clear();
	}

	// (clusters inside the view whose members all went to sleep in this walk: the next ticks skip them; only those the
	// pre-walk pass found interior - every other one fails cl.interior)
	if (lazyCanSkip)
	{
		static std::vector<uint32_t> s_clInt;
		s_clInt.clear();
		for (auto* v : s_clIntBufs) s_clInt.insert(s_clInt.end(), v->begin(), v->end());
		if (perf::path()) s_clInteriorSum += s_clInt.size();
		OdPool::get().run(s_clInt.size(), 4, [&](size_t b0, size_t e0) {
			for (size_t q = b0; q < e0; q++)
				if (LazyCluster& cl = _lazyClusters[s_clInt[q]]; cl.interior && !cl.settled && _lazyWalk >= cl.retryWalk) trySettleLazyCluster(cl);
		});
	}
	this->_prevSection = prevSection;
	this->_nextSection = nextSection;
	// (OPENDASH_FRAMETL s24..s31: this walk's full processings by reason - trigger, stale epoch, woken, not asleep in layer,
	// not asleep out, signatures changed, asleep out of view / edge - and of the signature changes the in-view ones)
	if (ax::g_axOdSlotOn)
	{
		static uint64_t last[16] = {};
		for (int i = 1; i <= 8; i++)
		{
			const int src = i == 8 ? 13 : i;
			const uint64_t v = perf::s_fullWhy[src].load(std::memory_order_relaxed);
			ax::g_axOdSlot[23 + i] += (float)(v >= last[src] ? v - last[src] : v);
			last[src] = v;
		}
	}
	{
		static const float sc[8] = {1e-6f, 1, 1, 1, 1, 1, 1, 1};   // (s32 recolour update() ms summed over threads, s33 their count, s34 alpha-only)
		odSlotFold(32, sc);
	}
	visLap(perf::s_visPostMs);
	odLap.lap(11);
}

// ------------------------------------------------------------------ object sleeping helpers (see HotObj)

// GD PlayLayer::updateColor (2.2091 0x510a20) records a channel whose blending a trigger flips; the next updateVisibility
// (0x50e588-0x50e7fc) moves each activated object using it into its new batch (GameObject::reparentForBlend) in walk order, then empties the set.
void PlayLayer::reparentBlendFlips(bool useHot, size_t nCand)
{
	static std::vector<uint8_t> hit;
	hit.assign(nCand, 0);
	const auto& flipped = _blendFlipped;
	auto reads = [&flipped](const GameObject* o) {
		for (const SpriteColor* c : flipped)
			if (o->_mainColor == c || o->_secColor == c) return true;
		return false;
	};
	auto objAt = [&](size_t fi) -> GameObject* {
		if (!useHot) return _frameList[fi];
		const uint32_t hi = _frameHotIdx[fi];
		return hi == 0xFFFFFFFFu ? nullptr : _hot[hi].o;
	};
	// Matched by the sleep records' channel pointers first, then the object itself; a hit's new keys are planned there too.
	// The object layer keeps a flipping sprite's two places (GDRangeNode::ffNode); the plan reads the z a pinned sprite draws at.
	static const bool fastFlip = GDRangeNode::fastFlipOn();
	if (fastFlip) GameObject::s_logicalZ = &GDRangeNode::logicalZ;
	const ax::Node* const layerN = _objectLayer;
	static std::vector<GameObject::BlendPlan> plans;
	if (plans.size() < nCand) plans.resize(nCand);
	OdPool::get().run(nCand, 512, [&](size_t b0, size_t e0) {
		for (size_t fi = b0; fi < e0; fi++)
		{
			if (useHot)
			{
				const uint32_t hi = _frameHotIdx[fi];
				if (hi == 0xFFFFFFFFu) continue;
				const HotObj& h = _hot[hi];
				bool m = false;
				for (const SpriteColor* c : flipped) m |= h.mainCh == c || h.secCh == c;
				if (!m && !(h.flags & HOT_DIRTY)) continue;   // (a dirty record's pointers may be stale: read the object)
			}
			if (GameObject* o = objAt(fi); o && reads(o) && o->getParent())
			{
				hit[fi] = 1;
				if (o->planBlendReparent(plans[fi]))
				{
					hit[fi] = 2;
					// (3: planned, but a moving node is not a child of the object layer - the serial path. Read here on the pool,
					// not in the serial loop below)
					if (plans[fi].any)
					{
						const GameObject::BlendPlan& p = plans[fi];
						bool ok = !(p.mainMoves && o->getParent() != layerN);
						for (int j = 0; j < p.n && ok; j++)
							if (p.moves[j] && o->_flatChildren[j]->getParent() != layerN) ok = false;
						if (!ok) hit[fi] = 3;
					}
				}
			}
		}
	});
	_blendSeq = std::max<uint32_t>(_blendSeq, (uint32_t)_pObjects.size());
	// Every hit is planned: arrival numbers in candidate order, then the moves on the pool (GDRangeNode::rekeyPar / rekeyFinish).
	// NOT GD: with fast flips a flipped object keeps its unique id as arrival (a sprite's key per blend state must be a function of the object).
	static const bool flipUid = fastFlip;
	auto* layer = static_cast<GDRangeNode*>(_objectLayer);
	bool par = layer->rekeyBulkOK() && OdPool::get().threads() > 1;
	static std::vector<uint32_t> seqOf;
	static std::vector<uint32_t> movers;
	movers.clear();
	// Fast flips: every moving node of a planned object goes through GDRangeNode::ffNode on the pool; what it refuses is re-keyed
	// (rekeyPar) or dissolved and re-keyed serially, as are objects the plan could not take.
	if (fastFlip && par)
	{
		static std::vector<uint32_t> serialObjs;
		serialObjs.clear();
		for (size_t fi = 0; fi < nCand; fi++)
		{
			if (!hit[fi]) continue;
			if (hit[fi] != 2) { serialObjs.push_back((uint32_t)fi); continue; }
			const GameObject::BlendPlan& p = plans[fi];
			if (!p.any) continue;
			movers.push_back((uint32_t)fi);
		}
		using Dis = std::tuple<uint64_t, ax::Sprite*, int, uint32_t>;   // (plan order, sprite, z, arrival)
		struct FBuf { GDRangeNode::RekeyCtx x; GDRangeNode::FlipCtx f; std::vector<Dis> dis; };
		static std::mutex fm;
		static std::vector<FBuf*> fbufs;
		static constexpr size_t kRec = 1 + GameObject::BlendPlan::kMax;
		static std::vector<ax::Node*> movedNodes;   // (per mover, the nodes rekeyPar put on the moved list, null-ended)
		movedNodes.resize(movers.size() * kRec);
		const bool pinOK = layer->ffPinOK();
		OdPool::get().run(movers.size(), 64, [&](size_t b0, size_t e0) {
			thread_local FBuf* b = nullptr;
			if (!b)
			{
				b = new FBuf();
				std::lock_guard<std::mutex> l(fm);
				fbufs.push_back(b);
			}
			for (size_t q = b0; q < e0; q++)
			{
				const size_t fi = movers[q];
				GameObject* o = objAt(fi);
				const GameObject::BlendPlan& p = plans[fi];
				const uint32_t sq = (uint32_t)o->_uniqueID & 0x7fffff;
				auto key = [](int acc, uint32_t fs) { return (fs << 9) | (uint32_t)std::clamp(acc + 256, 0, 511); };
				ax::Node** rec = movedNodes.data() + q * kRec;
				size_t nr = 0;
				auto one = [&](ax::Sprite* n, int z, uint32_t arr, size_t r) {
					const uint64_t ord = (uint64_t)q * kRec + r;
					const int v = layer->ffNode(n, z, arr, ord, pinOK, b->f);
					if (v == GDRangeNode::FF_REKEY) { if (layer->rekeyPar(n, z, arr, b->x)) rec[nr++] = n; }
					else if (v == GDRangeNode::FF_DISSOLVE) b->dis.emplace_back(ord, n, z, arr);
				};
				if (p.mainMoves)
				{
					o->_flatSeq = sq;
					one(o, p.mainKey, key(0, sq), 0);
				}
				for (int j = 0; j < p.n; j++)
					if (p.moves[j]) one(o->_flatChildren[j], p.key[j], key(o->_flatChildZAccum[j], sq), 1 + (size_t)j);
				if (nr < kRec) rec[nr] = nullptr;
			}
		});
		static std::vector<GDRangeNode::FlipCtx*> fctx;
		static std::vector<Dis> dis;
		fctx.clear();
		dis.clear();
		for (FBuf* b : fbufs)
		{
			layer->rekeyFinish(b->x);
			fctx.push_back(&b->f);
			dis.insert(dis.end(), b->dis.begin(), b->dis.end());
			b->dis.clear();
		}
		layer->ffApply(fctx);
		for (size_t q = 0; q < movers.size(); q++)
		{
			ax::Node* const* rec = movedNodes.data() + q * kRec;
			for (size_t r = 0; r < kRec && rec[r]; r++) layer->rekeyMoved(rec[r]);
		}
		std::sort(dis.begin(), dis.end(), [](const Dis& a, const Dis& b) { return std::get<0>(a) < std::get<0>(b); });
		for (const auto& [ord, n, z, arr] : dis)
		{
			layer->ffDissolveSprite(n);
			n->setLocalZOrderAndArrival(z, arr);
		}
		for (const uint32_t fi : serialObjs)
		{
			GameObject* o = objAt(fi);
			if (hit[fi] >= 2 && !plans[fi].any) continue;
			layer->ffDissolveSprite(o);
			for (ax::Sprite* c : o->_flatChildren) layer->ffDissolveSprite(c);
			odwake::t_self = o;
			if (hit[fi] >= 2) o->applyBlendReparent(plans[fi], (uint32_t)o->_uniqueID);
			else o->reparentForBlend((uint32_t)o->_uniqueID);
			odwake::t_self = nullptr;
		}
		_blendFlipped.clear();
		return;
	}
	if (fastFlip)   // (the fast path needs the planned parallel one: the hits' pins dissolved first, then the ways below)
		for (size_t fi = 0; fi < nCand; fi++)
			if (hit[fi])
				if (GameObject* o = objAt(fi))
				{
					layer->ffDissolveSprite(o);
					for (ax::Sprite* c : o->_flatChildren) layer->ffDissolveSprite(c);
				}
	if (par)
	{
		seqOf.resize(nCand);
		uint32_t seq = _blendSeq;
		for (size_t fi = 0; fi < nCand && par; fi++)
		{
			if (!hit[fi]) continue;
			if (hit[fi] != 2) { par = false; break; }
			const GameObject::BlendPlan& p = plans[fi];
			if (!p.any) continue;
			if (!par) break;
			seqOf[fi] = flipUid ? (uint32_t)objAt(fi)->_uniqueID & 0x7fffff : seq;
			seq = std::min<uint32_t>(seq + 1, 0x7fffff);
			movers.push_back((uint32_t)fi);
		}
		if (par)
		{
			struct Buf { GDRangeNode::RekeyCtx x; };
			static std::vector<uint16_t> movedBits;   // (per mover: bit 0 main, bit 1 + j flat child j joined the moved list)
			movedBits.assign(movers.size(), 0);
			// (per mover, the nodes that joined the moved list in that order, null-ended: the serial append below reads them
			// contiguously instead of each object and its parts)
			static constexpr size_t kRec = 1 + GameObject::BlendPlan::kMax;
			static std::vector<ax::Node*> movedNodes;
			movedNodes.resize(movers.size() * kRec);
			static std::mutex bm;
			static std::vector<Buf*> bufs;
			OdPool::get().run(movers.size(), 64, [&](size_t b0, size_t e0) {
				thread_local Buf* b = nullptr;
				if (!b)
				{
					b = new Buf();
					std::lock_guard<std::mutex> l(bm);
					bufs.push_back(b);
				}
				for (size_t q = b0; q < e0; q++)
				{
					const size_t fi = movers[q];
					GameObject* o = objAt(fi);
					// (applyBlendReparent / applyFlatKey with the layer's part deferred)
					const GameObject::BlendPlan& p = plans[fi];
					const uint32_t sq = seqOf[fi] & 0x7fffff;
					auto key = [](int acc, uint32_t fs) { return (fs << 9) | (uint32_t)std::clamp(acc + 256, 0, 511); };
					uint16_t bits = 0;
					ax::Node** rec = movedNodes.data() + q * kRec;
					int nr = 0;
					if (p.mainMoves)
					{
						o->_flatSeq = sq;
						if (layer->rekeyPar(o, p.mainKey, key(0, o->_flatSeq), b->x)) { bits |= 1; rec[nr++] = o; }
					}
					for (int j = 0; j < p.n; j++)
						if (p.moves[j] && layer->rekeyPar(o->_flatChildren[j], p.key[j], key(o->_flatChildZAccum[j], sq), b->x))
						{
							bits |= (uint16_t)(2u << j);
							rec[nr++] = o->_flatChildren[j];
						}
					if (nr < kRec) rec[nr] = nullptr;
					movedBits[q] = bits;
				}
			});
			for (Buf* b : bufs) layer->rekeyFinish(b->x);
			for (size_t q = 0; q < movers.size(); q++)
				if (movedBits[q])
				{
					ax::Node* const* rec = movedNodes.data() + q * kRec;
					for (size_t r = 0; r < kRec && rec[r]; r++) layer->rekeyMoved(rec[r]);
				}
			_blendSeq = seq;
			_blendFlipped.clear();
			return;
		}
	}
	for (size_t fi = 0; fi < nCand; fi++)
		if (hit[fi])
		{
			GameObject* o = objAt(fi);
			if (hit[fi] >= 2 && !plans[fi].any) continue;
			odwake::t_self = o;
			if (hit[fi] >= 2)
			{
				o->applyBlendReparent(plans[fi], flipUid ? (uint32_t)o->_uniqueID : _blendSeq);
				_blendSeq = std::min<uint32_t>(_blendSeq + 1, 0x7fffff);
			}
			else if (o->reparentForBlend(flipUid ? (uint32_t)o->_uniqueID : _blendSeq)) _blendSeq = std::min<uint32_t>(_blendSeq + 1, 0x7fffff);
			odwake::t_self = nullptr;
		}
	_blendFlipped.clear();
}

// a sum of increasing versions: changes whenever any of them was bumped
uint32_t PlayLayer::hotChanSig(const HotObj& h) const
{
	return (h.mainCh ? h.mainCh->_odVer : 0u) + (h.secCh ? h.secCh->_odVer * 7u : 0u) + ((h.flags & HOT_GLOBALCH) ? _globalChanVer * 13u : 0u);
}

uint32_t PlayLayer::hotComboSig(HotObj& h)
{
	GroupCombo* c = h.combo;
	if (!c) return 0;
	// The walk's threads fill the per-frame cache themselves; group versions do not change during the walk, so two threads
	// filling one combination store the same values (frame published after the sig, read before it).
#if defined(_MSC_VER) && !defined(__clang__)
	if (std::atomic_ref<unsigned int>(c->frame).load(std::memory_order_acquire) == _sleepFrame)
		return std::atomic_ref<uint32_t>(c->sig).load(std::memory_order_relaxed);
#else
	if (__atomic_load_n(&c->frame, __ATOMIC_ACQUIRE) == _sleepFrame) return __atomic_load_n(&c->sig, __ATOMIC_RELAXED);
#endif
	uint32_t s = 0, k = 1;
	for (GroupProperties* g : c->groups) s += g->_odVer * k++;
#if defined(_MSC_VER) && !defined(__clang__)
	std::atomic_ref<uint32_t>(c->sig).store(s, std::memory_order_relaxed);
	std::atomic_ref<unsigned int>(c->frame).store(_sleepFrame, std::memory_order_release);
#else
	__atomic_store_n(&c->sig, s, __ATOMIC_RELAXED);
	__atomic_store_n(&c->frame, _sleepFrame, __ATOMIC_RELEASE);
#endif
	return s;
}

// once a frame, before the walk: bump the version of every colour channel / group whose read values changed
void PlayLayer::scanSleepInputs()
{
	_sleepFrame++;
	bool global = false;
	// (targeted wakes: every record whose object pred(o) holds, as wakeObject - the records scanned on the pool, woken in
	// record order on this thread)
	auto wakeRecordsIf = [this](auto&& pred) {
		const size_t n = _hot.size();
		static std::vector<uint8_t> hit;
		hit.assign(n, 0);
		OdPool::get().run(n, 8192, [&](size_t b0, size_t e0) {
			for (size_t i = b0; i < e0; i++)
				if (const GameObject* o = _hot[i].o; o && pred(o)) hit[i] = 1;
		});
		for (size_t i = 0; i < n; i++)
			if (hit[i]) wakeObject(_hot[i].o);
		odwake::touch(9);
	};
	if (s_pendEnterWake[0] | s_pendEnterWake[1])
	{
		const uint64_t m[2] = {s_pendEnterWake[0], s_pendEnterWake[1]};
		s_pendEnterWake[0] = s_pendEnterWake[1] = 0;
		wakeRecordsIf([&m](const GameObject* o) {
			const int c = std::clamp<int>(o->_enterChannel, 0, 100);
			return ((m[c >> 6] >> (c & 63)) & 1) != 0;
		});
	}
	// An object whose channel does not exist (white) re-resolves it in update() once a trigger creates it: records naming a new
	// channel as main / secondary wake (1005-1007 / 1010 via frameChannel). A removed channel, other layer's set or lazy combos: wakeAll.
	static size_t s_channelCount = 0;
	if (_colorChannels.size() != s_channelCount)
	{
		s_channelCount = _colorChannels.size();
		static std::unordered_set<int> s_known;
		static const PlayLayer* s_knownOwner = nullptr;
		std::vector<int> fresh;
		bool whole = _lazyOn || s_knownOwner != this;
		if (!whole)
		{
			for (auto& [id, c] : _colorChannels)
				if (!s_known.count(id)) fresh.push_back(id);
			whole = fresh.empty() || s_known.size() + fresh.size() != _colorChannels.size();
		}
		s_known.clear();
		for (auto& [id, c] : _colorChannels) s_known.insert(id);
		s_knownOwner = this;
		if (whole) wakeAll();
		else
		{
			for (int id : fresh)
				if (id == 1005 || id == 1006 || id == 1007 || id == 1010) global = true;
			wakeRecordsIf([&fresh](const GameObject* o) {
				for (int id : fresh)
					if (o->_mainColorChannel == id || o->_secColorChannel == id) return true;
				return false;
			});
		}
	}
	for (auto& [id, c] : _colorChannels)
	{
		const ax::Color32 sh = c.shown();
		const float op = c.shownOpacity();
		if (!(sh == c._odShown) || op != c._odOpacity || c._blending != c._odBlending || !(c._color == c._odColor) || c._opacity != c._odBaseOpacity)
		{
			c._odShown = sh;
			c._odOpacity = op;
			if (c._blending != c._odBlending) _blendFlipped.push_back(&c);   // (reparentBlendFlips, after the walk)
			c._odBlending = c._blending;
			c._odColor = c._color;
			c._odBaseOpacity = c._opacity;
			c._odVer++;
			odwake::touch(15);
			if (perf::path()) s_bumpCh++;
			if (id == 1005 || id == 1006 || id == 1007 || id == 1010) global = true;
		}
	}
	if (!(_glowLightBG == _odLBG))
	{
		_odLBG = _glowLightBG;
		global = true;
	}
	if (global) { _globalChanVer++; odwake::touch(16); if (perf::path()) s_bumpGlob++; }
	// (a pulsing group's objects read its pulses' values and settings - and a copy pulse's source colour - only: while
	// those hold, e.g. in a pulse's hold phase, nothing they draw changes)
	for (auto& [g, list] : _groupPulses)
		if (!list.empty())
			if (auto it = _groups.find(std::clamp(g, 0, 9999)); it != _groups.end())
			{
				uint64_t sig = 0xCBF29CE484222325ull ^ list.size();
				auto mix = [&](const void* p, size_t n) {
					const auto* b = static_cast<const unsigned char*>(p);
					for (size_t i = 0; i < n; i++) { sig ^= b[i]; sig *= 0x100000001B3ull; }
				};
				for (const auto& p : list)
				{
					mix(&p.value, sizeof(p.value));
					mix(&p.mode, sizeof(p.mode));
					mix(&p.rgb, sizeof(p.rgb));
					mix(&p.hsv.h, sizeof(float)); mix(&p.hsv.s, sizeof(float)); mix(&p.hsv.v, sizeof(float));
					const uint8_t f = (p.hsv.sChecked ? 1 : 0) | (p.hsv.vChecked ? 2 : 0) | (p.multHsv ? 4 : 0) | (p.mainOnly ? 8 : 0) | (p.detailOnly ? 16 : 0);
					mix(&f, 1);
					mix(&p.copyId, sizeof(p.copyId));
					if (p.copyId)
					{
						const ax::Color32 c = activeColorForIndex(p.copyId);
						mix(&c, sizeof(c));
					}
				}
				if (sig == 0) sig = 1;
				if (it->second._odPulseSig == sig) continue;
				it->second._odPulseSig = sig;
				it->second._odVer++;
				it->second._odPulseVer++;
				odwake::touch(17);
				if (perf::path()) s_bumpGrp++;
			}
}

// GameObject::getObjectTextureRect's size, cached like GD's +684 rect, but only once the object was prepared for the
// layer (prepareForBatch): before that its content size is not final
ax::Size PlayLayer::gdTexRectSize(GameObject* o)
{
	if (o->_gdTexRectSize.width >= 0.f) return o->_gdTexRectSize;
	if (o->_streamInit) o->_gdTexRectSize = o->getContentSize();
	return o->getContentSize();
}

// getObjectTextureRect's size (:165059-165089): see updateEdgeFade.
ax::Size PlayLayer::gdObjectRectSize(GameObject* o)
{
	// a pure function of the final texture rect size, the start scale and the rotation: cached on exactly those (the
	// texture rect is final only once the object streamed in - gdTexRectSize)
	const float rot = o->_hasRotateAnim ? o->_startRotation : o->getRotation();
	const Vec2 sc = o->getStartScale();
	// (gdObjectRectSizeUncached reads the rotation only as a class: 0 / +-180 as is, +-90 / +-270 swapped, any other angle
	// the diagonal - a turning object's size is the same every frame)
	auto rotClass = [](float r) -> float {
		if (r == 90.f || r == -90.f || r == 270.f || r == -270.f) return 90.f;
		if (r == 0.f || std::fabs(r) == 180.f) return 0.f;
		return 45.f;
	};
	const float rc = rotClass(rot);
	if (o->_gdTexRectSize.width >= 0.f && o->_gdRectValid && o->_gdRectRot == rc && o->_gdRectScale == sc) return o->_gdRectCache;
	const ax::Size r = gdObjectRectSizeUncached(o);
	if (o->_gdTexRectSize.width >= 0.f)
	{
		o->_gdRectValid = true;
		o->_gdRectRot = rc;
		o->_gdRectScale = sc;
		o->_gdRectCache = r;
	}
	return r;
}

ax::Size PlayLayer::gdObjectRectSizeUncached(GameObject* o)
{
	const Vec2 sc = o->getStartScale();
	const ax::Size ts = gdTexRectSize(o);
	float w = ts.width * std::fabs(sc.x);
	float h = ts.height * std::fabs(sc.y);
	const float rot = o->_hasRotateAnim ? o->_startRotation : o->getRotation();
	if (rot == 90.f || rot == -90.f || rot == 270.f || rot == -270.f) std::swap(w, h);
	else if (rot != 0.f && std::fabs(rot) != 180.f) w = h = std::sqrt(w * w + h * h);
	return {w, h};
}

bool PlayLayer::inCameraRect(GameObject* o)
{
	return inCameraRect(o, visibleWorldRect());
}

bool PlayLayer::inCameraRect(GameObject* o, const ax::Rect& v)
{
	const ax::Size rs = gdObjectRectSize(o);
	const float w = rs.width, h = rs.height;
	const Vec2 p = o->getRealPosition();
	const float x0 = v.getMinX(), x1 = v.getMaxX();
	const float y0 = v.getMinY(), y1 = v.getMaxY();
	return x1 >= p.x - w * 0.5f && p.x + w * 0.5f >= x0 && y1 >= p.y - h * 0.5f && p.y + h * 0.5f >= y0;
}

// The world rect the camera shows: the screen / zoom from the camera, widened to the bounds of the turned screen
// while the Camera Rotate angle is set (preUpdateVisibility :452598-452640 tests an OBB of it)
ax::Rect PlayLayer::visibleWorldRect() const
{
	const auto win = Director::getInstance()->getVisibleSize();
	const float z = cameraZoom();
	float w = win.width / z, h = win.height / z;
	ax::Vec2 o = m_obCamPos;
	if (const float a = cameraAngle(); a != 0.f)
	{
		const float r = AX_DEGREES_TO_RADIANS(a), c = std::fabs(std::cos(r)), sn = std::fabs(std::sin(r));
		const float bw = c * w + sn * h, bh = sn * w + c * h;
		o += ax::Vec2((w - bw) * 0.5f, (h - bh) * 0.5f);
		w = bw;
		h = bh;
	}
	return ax::Rect(o.x, o.y, w, h);
}

// A pooled particle object system that stopped emitting at deactivation: drop it once its last particle died, or take
// it back (restarted) when its object streams in again.
void PlayLayer::updateLingerParticles()
{
	for (auto it = _lingerParticles.begin(); it != _lingerParticles.end();)
	{
		GameObject* o = *it;
		auto* ps = o->_particle;
		if (!ps || !ps->getParent()) { it = _lingerParticles.erase(it); continue; }
		if (ps->getParticleCount() <= 0)
		{
			AX_SAFE_RETAIN(ps);   // (balanced by the stream-in AX_SAFE_RELEASE, like deactivateObject's detach)
			ps->getParent()->removeChild(ps, false);
			it = _lingerParticles.erase(it);
			continue;
		}
		++it;
	}
}

bool PlayLayer::claimParticleSlot(GameObject* o)
{
	if (o->coldc()._particleKey.empty()) return true;
	auto& pool = _particlePools[o->coldc()._particleKey];
	std::erase_if(pool, [](const ax::RefPtr<ax::Node>& n) { return !n || !n->getParent(); });   // handed back
	if (pool.size() >= kParticlePoolSize) return false;
	pool.emplace_back(static_cast<ax::Node*>(o->_particle));
	return true;
}

void PlayLayer::unlingerParticle(GameObject* o)
{
	auto it = std::find(_lingerParticles.begin(), _lingerParticles.end(), o);
	if (it == _lingerParticles.end()) return;
	_lingerParticles.erase(it);
	if (auto* ps = o->_particle; ps && ps->getParent())
	{
		AX_SAFE_RETAIN(ps);
		ps->getParent()->removeChild(ps, false);
		ps->resetSystem();   // a fresh claim from the pool
	}
}

// Takes a streamed-in object (with its particle, glow and flattened children) out of the object layer.
void PlayLayer::deactivateObject(GameObject* o)
{
	wakeObject(o);   // (object sleeping: re-read when it comes back)
	if (o->_lazyCombo && !o->_lazy && !o->_lazyBanned) _lazyRejoin.push_back(o);
	if (o->_beast) o->_beast->setVisible(false);
	o->setActive(false);
	if (o->getParent() != nullptr)
	{
		AX_SAFE_RETAIN(o);
		// a particle OBJECT's system goes back to GameManager's pool still running (ParticleGameObject::unclaimParticle
		// :302840): its live particles fade out, so it stays in the layer until empty (updateLingerParticles)
		if (o->_particle && o->getID() == 2065 && o->_particle->getParent() && o->_particle->getParticleCount() > 0)
		{
			o->_particle->stopSystem();
			if (std::find(_lingerParticles.begin(), _lingerParticles.end(), o) == _lingerParticles.end())
				_lingerParticles.push_back(o);
		}
		else if (o->_particle)
			if (auto* pp = o->_particle->getParent())   // _objectLayer, not `this`
			{
				AX_SAFE_RETAIN(o->_particle);
				// no cleanup: that unschedules the system's update for good (GD's pool never cleans up either)
				pp->removeChild(o->_particle, false);
			}
		if (o->_glowSprite)
		{
			AX_SAFE_RETAIN(o->_glowSprite);
			// the glow lives in _objectLayer: remove it from the parent that actually holds it
			if (auto* gp = o->_glowSprite->getParent())
				gp->removeChild(o->_glowSprite, true);
			if (GameObject::s_evictGlow) o->evictGlow();
		}
		// remove it from the batch node that actually holds it: re-deriving the node can pick another one once a Color
		// trigger flipped the channel's blending (stale atlas index)
		if (auto* node = o->getParent())
			node->removeChild(o, true);
		// flattened detail children are separate batch-node sprites (prepareForBatch): remove them too
		o->detachFlatChildrenFromNode();
	}
}

// GJBaseGameLayer::loadLevelSettings (2.2081 0x23ad00, decomp :139541-139603): m_isPlatformer (+0x309e) for the layer and both
// players (a platformer level's length becomes 5, Platformer), m_decreaseBoostSlide = !kA45; once at init, resets keep it.
void PlayLayer::loadLevelSettings()
{
	m_platformerMode = _levelSettings.platformer;
	for (PlayerObject* p : {_player1, _player2})
	{
		if (!p) continue;
		p->m_bIsPlatformer = m_platformerMode;
		p->_decreaseBoostSlide = !_levelSettings.decreaseBoostSlide;
	}
	if (m_platformerMode && _level) _level->_length = 5;
}

void PlayLayer::changeGameMode(GameObject* obj, PlayerObject* player, PlayerGamemode gameMode)
{
	obj->triggerActivated(player);
	toggleGlitter(gameMode == PlayerGamemodeShip || gameMode == PlayerGamemodeUFO || gameMode == PlayerGamemodeWave ||
				  gameMode == PlayerGamemodeSwing);   // switchToFlyMode (:420198) ends in toggleGlitter(true)
	_modeSwitchTarget = gameMode;
	playerWillSwitchMode(player, obj);
	_modeSwitchTarget = -1;
	// no setRotation(0) here: each mode's toggle decides (PlayerObject::applyModeSwitchRotation; a ball
	// entry keeps the cube's angle, a same-mode portal changes nothing)
	player->setGamemode(gameMode);
}

// the mode a mode portal (or GD's switchedToMode type) switches to
static PlayerGamemode gamemodeOfPortal(GameObjectType type)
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

// GJBaseGameLayer::canBeActivatedByPlayer (2.2081 0x2178c0): a multi-activate object is refused while the player kept
// touching it (multiActivateTouch), every object once the player activated it
bool PlayLayer::canBeActivatedByPlayer(PlayerObject* player, GameObject* obj)
{
	if (!multiActivateTouch(obj, player)) return false;
	return !obj->hasBeenActivatedByPlayer(player);
}

// GJBaseGameLayer::playerWillSwitchMode (2.2081 :141882; changeGameMode's - the mode it switches to, or the portal's)
void PlayLayer::playerWillSwitchMode(PlayerObject* player, GameObject* obj)
{
	const PlayerGamemode gameMode = _modeSwitchTarget >= 0 ? static_cast<PlayerGamemode>(_modeSwitchTarget)
														   : gamemodeOfPortal(obj->getGameObjectType());
	// GJBaseGameLayer::playerWillSwitchMode: camera portal (+844) for vehicle portals, the band
	// (updateDualGround); in dual, a portal whose OTHER player is already in that vehicle gives this player the opposite gravity.
	const bool startMode = dynamic_cast<PlayerObject*>(obj) != nullptr;
	// the portal's LEVEL position, not its moved one: a moved portal's camera portal and band
	// stay where it was placed
	const Vec2 portalPos = startMode ? obj->getPosition() : obj->getStartPosition();
	// playerWillSwitchMode (2.2081 :141882): m_lastActivatedPortal1 = the portal (never reset; a checkpoint's game state)
	if (!startMode) _lastActivatedPortal[0] = obj;
	// :462524: the portal's camera settings (Free Mode etc.) first - updateDualGround reads +689
	if (!startMode) updateCameraMode(obj);
	if (gameMode != PlayerGamemodeCube)
	{
		_cameraPortalPos = (_isDualMode && _hasDualPortal) ? _dualPortalPos : portalPos;
		_hasCameraPortal = true;
	}
	updateDualGround(gameMode, true, portalPos, player);
	// (0x212ef0: dual on a one-player level (settings +0x154); the flip itself only while linked, +0x860)
	if (_isDualMode && !startMode && !_levelSettings.twoPlayer)
	{
		PlayerObject* other = player == _player1 ? _player2 : _player1;
		const auto om = other->_currentGamemode;
		bool otherSame = false;
		switch (gameMode)
		{
		case PlayerGamemodeShip: otherSame = om == PlayerGamemodeShip; break;
		case PlayerGamemodeUFO: otherSame = om == PlayerGamemodeUFO; break;
		case PlayerGamemodeBall: otherSame = om == PlayerGamemodeBall; break;
		case PlayerGamemodeRobot: otherSame = om == PlayerGamemodeRobot; break;
		case PlayerGamemodeSpider: otherSame = om == PlayerGamemodeSpider; break;
		case PlayerGamemodeSwing: otherSame = om == PlayerGamemodeSwing; break;
		case PlayerGamemodeCube: otherSame = om == PlayerGamemodeCube; break;
		default: break;
		}
		if (otherSame && !_unlinkDualGravity) player->flipGravity(!other->isGravityFlipped(), true);
	}
}

// GJBaseGameLayer::updateCamera (IDA :449342-450821), classic gameplay at zoom 1, per substep.
void PlayLayer::stepCamera(float a2)
{
	auto winSize = Director::getInstance()->getVisibleSize();
	const float H = winSize.height;
	PlayerObject* p = _player1;
	const float sec = a2 / 60.f;

	// GJGameState::updateTweenActions runs before updateCamera in the same substep (:469988-469990): the camera
	// triggers' tweens (zoom, offset, static camera, angle) and the band's static Y
	gdUpdateTweens(sec);
	auto ease = [](float t, float rate) {
		t *= 2.f;
		return t < 1.f ? 0.5f * powf(t, rate) : 1.f - 0.5f * powf(2.f - t, rate);
	};
	if (_gfActive)   // the ground factor (tween 25, :451120 / animateOutGroundNew)
	{
		_gfElapsed += sec;
		float t = _gfDur > 0.f ? std::min(1.f, _gfElapsed / _gfDur) : 1.f;
		_groundFactor = _gfFrom + (_gfTo - _gfFrom) * ease(t, _gfRate);
		if (t >= 1.f) _gfActive = false;
	}
	// the player's +2076 (hitGround / jumps write the position): the zoom floor pin
	if (p->isOnGround()) _lastGroundedPosCam = p->getPosition();

	// OpenDash's own camera state is GD's: hand it to the transliterated updateCamera and take the result back
	_cf[155] = _camPadding;
	_cf[156] = _camEasing;
	_cf[254] = _camTeleportEase;
	if (_camSnapNext) { _cb1368 = true; _cb1369 = true; }
	_cf[213] = m_obCamPos.x;
	_cf[214] = m_obCamPos.y;
	gdUpdateCamera(a2);
	m_obCamPos = ax::Vec2(_cf[213], _cf[214]);
	_camTeleportEase = _cf[254];
	_camSnapNext = false;

	// updateStaticCameraPos' Y tween (tween 0xB, EaseInOut 1.8, 1.2 s) from playEndAnimationToPos
	if (_endCamStatic)
	{
		float endCenterY = _endCamTo;
		if (_endCamTweening)
		{
			_endCamElapsed += sec;
			const float t = std::min(1.f, _endCamElapsed / 1.2f);
			endCenterY = _endCamFrom + (_endCamTo - _endCamFrom) * ease(t, 1.8f);
			if (t >= 1.f) _endCamTweening = false;
		}
		m_obCamPos.y = endCenterY - H / cameraZoom() * 0.5f;
		_cf[214] = _cf[258] = m_obCamPos.y;
	}

	const ax::Vec2 centre = m_obCamPos + ax::Vec2(winSize.width, winSize.height) * (0.5f / cameraZoom());
	_camLockDelta = _camCentreHave ? centre - _camCentrePrev : ax::Vec2(0.f, 0.f);
	_camCentrePrev = centre;
	_camCentreHave = true;
}

// GJBaseGameLayer::updateDualGround -> animateInDualGroundNew (:451047-451137) + the static Y camera.
void PlayLayer::startBandCamera(float center, float height, bool instant)
{
	auto winSize = Director::getInstance()->getVisibleSize();
	const float oldH = _bandHeight;
	float gfDur = -1.f;
	if (!_bandActive) gfDur = 0.5f;
	else if (height != oldH) gfDur = 0.4f;
	const float camDur = _bandActive ? 0.4f : 0.5f;
	if (instant)
	{
		_gfActive = false;
		_groundFactor = 1.f;
	}
	else if (gfDur > 0.f)
	{
		float f = std::max(0.f, _groundFactor);
		if (f > 0.f) f = ((161.f - oldH * 0.5f) * f) / (161.f - height * 0.5f);
		_gfFrom = f; _gfTo = 1.f; _gfDur = gfDur; _gfElapsed = 0.f; _gfRate = 2.f; _gfActive = true;
	}
	// animateInDualGroundNew (:451120-451135): the band's centre becomes the static camera's Y (EaseInOut rate 2,
	// 0.5 s from no band, else 0.4; instant 0) - unless a Static Camera trigger holds the Y (+476 set, not +576)
	_cf[170] = center;
	if (_cf[119] == 0.f || _cb576)
	{
		gdUpdateStaticCameraPos(ax::Vec2(0.f, center), false, true, false, instant ? 0.f : camDur, 1, 2.f);
		_cb576 = true;
	}
	_cb688 = true;
	_cf[163] = height;
	_bandActive = true;
	_bandCenter = center;
	_bandHeight = height;
	(void)winSize;
}

// animateOutGroundNew (:448965): ground factor -> 0 over 0.4 s (EaseInOut 1.5); the static Y is
// released and the cube dead zone takes over from wherever the camera is.
void PlayLayer::endBandCamera(bool instant)
{
	// animateOutGroundNew (:448965): the band lets go of the static Y it set
	_cb688 = false;
	if (_cb576) gdResetStaticCamera(false, true);
	if (_bandActive || _groundFactor > 0.f)
	{
		if (instant) { _gfActive = false; _groundFactor = 0.f; }
		else { _gfFrom = _groundFactor; _gfTo = 0.f; _gfDur = _isDualMode ? 0.3f : 0.4f; _gfElapsed = 0.f; _gfRate = 1.5f; _gfActive = true; }
	}
	_bandActive = false;
}

void PlayLayer::updatePlayerBounds(PlayerObject* player)
{
	// the collision body is mode-sized and centred on the player (bounds space = GD + 15): wave 10x10 (toggleDartMode),
	// spider 27x27 (toggleSpiderMode), else 30x30; mini applies its factors in getOuterBounds
	const Vec2 c = player->getPosition() + Vec2(15.f, 15.f);
	float edge = 30.f;
	if (player->_currentGamemode == PlayerGamemodeWave) edge = 10.f;
	else if (player->_currentGamemode == PlayerGamemodeSpider) edge = 27.f;
	player->setOuterBounds(Rect(c - Vec2(edge, edge) * 0.5f, Vec2(edge, edge)));
	const float inner = edge == 10.f ? 7.5f : edge * 0.25f;   // cube 7.5; spider 6.75
	player->setInnerBounds(Rect(c - Vec2(inner, inner) * 0.5f, Vec2(inner, inner)));
}

// getMinPortalY (IDA :420443): centre - (height/2)/zoom, at least 90; getMaxPortalY (:420494) = that + height/zoom. With a Static Camera
// Y (+476 = _cf[119]) not owned by the band (+576) it is camera bottom + updateCameraBGArt's floor/ceiling node y (:420450-420466, :431201-431228).
bool PlayLayer::screenBand() const { return _cf[119] != 0.f && !_cb576; }
float PlayLayer::gdMinPortalY() const
{
	const float zoom = _cf[82] > 0.f ? _cf[82] : 1.f;
	if (screenBand())
	{
		const float camY = m_obCamPos.y;
		float node = (161.f - 0.5f * _bandHeight) * _groundFactor;
		const float floorY = (91.f - camY) * zoom;
		if (node <= floorY) node = floorY;
		const float v = camY + (node - 1.f) / zoom;
		return v > 90.f ? v : 90.f;
	}
	const float v = -(0.5f * _bandHeight) / zoom + (_bandBottom + _bandHeight * 0.5f);
	return v > 90.f ? v : 90.f;
}
float PlayLayer::gdMaxPortalY() const
{
	const float zoom = _cf[82] > 0.f ? _cf[82] : 1.f;
	if (screenBand())
		return m_obCamPos.y + (320.f - (161.f - 0.5f * _bandHeight) * _groundFactor + 1.f) / zoom;
	return gdMinPortalY() + _bandHeight / zoom;
}

float PlayLayer::bandFloorPosY(PlayerObject* player)
{
	// getMinPortalY + halfH - miniAdj
	return gdMinPortalY() + player->groundBoxHalf() - player->groundMiniAdj();
	// Fly-band floor: band bottom (= _bottomGround + camera + 78) plus half the player's box.
	return _bottomGround->getPositionY() + cameraFollow->getPositionY() + 78.f + player->collisionHalfSize();
}

float PlayLayer::bandCeilPosY(PlayerObject* player)
{
	// getMaxPortalY - halfH + miniAdj
	return gdMaxPortalY() - player->groundBoxHalf() + player->groundMiniAdj();
	return _ceiling->getPositionY() - (225.f + player->collisionHalfSize()) + m_fCameraYCenter - 12.f;
}

// GJBaseGameLayer::staticObjectsInRect (IDA :419454): solids, breakables and
// every slope (spike slopes too) whose rect meets `r`, from the sections around it and the extended list.
void PlayLayer::staticSolidsInRect(const ax::Rect& r, std::vector<GameObject*>& out)
{
	out.clear();
	const int s0 = std::max(0, sectionForPos(r.getMinX()) - 2);
	const int s1 = sectionForPos(r.getMaxX()) + 1;
	auto consider = [&](GameObject* o) {
		if (!o || o->_isTrigger || !o->_toggledOn || o->_destroyed) return;
		const auto type = o->getGameObjectType();
		if (type != kGameObjectTypeSolid && type != kGameObjectTypeSlope && type != kGameObjectTypeBreakable) return;
		const Rect orc = o->gdObjectRect();
		if (orc.getMaxX() < r.getMinX() || r.getMaxX() < orc.getMinX() || orc.getMaxY() < r.getMinY() || r.getMaxY() < orc.getMinY())
			return;
		if (std::find(out.begin(), out.end(), o) == out.end()) out.push_back(o);
	};
	for (int i = s0; i <= s1 && i < (int)_sectionObjects.size(); i++)
		for (GameObject* o : _sectionObjects[i])
			if (o && !o->_inExtendedList) consider(o);
	for (GameObject* o : _extendedObjects) consider(o);
}

// GD spider test jump / surface / collect (IDA :154650-155230), in BOUNDS space (GD + 15),
// along the TRAVEL axis: y, or x when rotated (m_isSideways picks each rect half). Returns the new position (GD).
float PlayLayer::spiderTeleportY(PlayerObject* player)
{
	const bool up = player->isGravityFlipped();   // gravity BEFORE the flip: true -> lands on tops (-axis)
	const bool sw = player->_isSideways;
	// getObjectRect(), moved into this function's +15 box space
	const Rect gr = player->gdRect();
	const Rect pr(gr.origin + Vec2(15.f, 15.f), gr.size);
	auto aMin = [&](const Rect& r) { return sw ? r.getMinX() : r.getMinY(); };
	auto aMax = [&](const Rect& r) { return sw ? r.getMaxX() : r.getMaxY(); };
	auto cMin = [&](const Rect& r) { return sw ? r.getMinY() : r.getMinX(); };
	const float aOrigin = aMin(pr), aSize = sw ? pr.size.width : pr.size.height;
	const float cOrigin = cMin(pr), cSize = sw ? pr.size.height : pr.size.width;
	const float half = aSize * 0.5f;
	const float centreX = pr.getMidX(), centreY = pr.getMidY();
	const float aPlayer = sw ? centreX : centreY, cPlayer = sw ? centreY : centreX;
	auto makeBox = [&](float a0, float aLen, float c0, float cLen) {
		return sw ? Rect(a0, c0, aLen, cLen) : Rect(c0, a0, cLen, aLen);
	};

	// Search limits along the travel axis, as box-centre limits. A spider is not "basic" -> the fly band;
	// a cube/robot (spider orb/pad) gets +-3000 above the ground; a rotated player always gets the window, clamped at 0.
	float loC, hiC;   // lowest / highest box centre allowed
	if (sw)
	{
		loC = std::max(0.f + 15.f, centreX - 3000.f) + half;
		hiC = centreX + 3000.f - half;
	}
	// the free camera (+689) forces the window too: the animated-out band is stale
	else if (player->isCubeLikeMode() || _freeCameraMode)
	{
		loC = std::max(90.f + 15.f, centreY - 3000.f) + half;
		hiC = centreY + 3000.f - half;
	}
	else
	{
		loC = bandFloorPosY(player) + 15.f;
		hiC = bandCeilPosY(player) + 15.f;
	}
	const float lo = loC - half, hi = hiC + half;   // limit edges (box space)

	// The column, stretched to the limit in the new fall direction, overlapping the player by 2.
	float aFrom, aLen;
	if (up) { aFrom = lo; aLen = (aOrigin - lo) + 2.f; }
	else    { aFrom = aOrigin + aSize - 2.f; aLen = hi - aFrom; }
	if (aLen < 0.f) aLen = 0.f;
	// solids: the FORWARD half of the box + 1 (mirrored when reversed, +1970); hazards: a vehicleSize*8 column centred on the
	// player; retry: the box + 4. Platformer (+2336, IDA :154853): the whole box less a unit on each side.
	const bool fullColumn = player->m_bIsPlatformer;
	const float nLen = fullColumn ? cSize - 2.f : cSize * 0.5f + 1.f;
	const float nFrom = fullColumn ? cOrigin + 1.f
								   : (player->_isGoingLeft ? (cOrigin - cSize * 0.5f - 1.f) : (cOrigin + cSize * 0.5f));
	const Rect narrow = makeBox(aFrom, aLen, nFrom, nLen);
	const float hazLen = player->_vehicleSize * 8.f;
	const Rect hazBox = makeBox(aFrom, aLen, cOrigin + (cSize - hazLen) * 0.5f, hazLen);
	const Rect wide = makeBox(aFrom, aLen, cOrigin, cSize + 4.f);

	auto collect = [&](const Rect& box, bool hazards, std::vector<GameObject*>& out) {
		out.clear();
		const int s0 = std::max(0, sectionForPos(box.getMinX()) - 2);
		const int s1 = sectionForPos(box.getMaxX()) + 1;
		auto consider = [&](GameObject* o) {
			if (!o || o->_isTrigger || !o->_toggledOn) return;
			const auto type = o->getGameObjectType();
			const Rect r = o->getOuterBounds();
			if (r.size.width <= 0 || r.size.height <= 0) return;
			if (hazards)
			{
				if (type != kGameObjectTypeHazard) return;
				if (o->_radius > 0)
				{
					if (!gdCircleHit(box, o)) return;
				}
				else if (!r.intersectsRect(box)) return;
			}
			else
			{
				if (!o->_toggledOn) return;   // group-toggle state, not on-screen streaming
				if (type != kGameObjectTypeSolid && type != kGameObjectTypeSlope && type != kGameObjectTypeBreakable) return;
				if (o->_destroyed) return;
				if (!r.intersectsRect(box)) return;
			}
			if (std::find(out.begin(), out.end(), o) == out.end()) out.push_back(o);
		};
		for (int i = s0; i <= s1 && i < (int)_sectionObjects.size(); i++)
			for (GameObject* o : _sectionObjects[i])
				if (o && !o->_inExtendedList) consider(o);
		for (GameObject* o : _extendedObjects) consider(o);   // the extended list too
	};

	std::vector<GameObject*> solids, hazards;
	auto surface = [&](const Rect& box, float& outC) -> bool {
		collect(box, false, solids);
		if (solids.empty()) return false;
		struct Cand { float c; bool ramp; GameObject* o; };
		std::vector<Cand> cands;
		for (GameObject* o : solids)
		{
			const Rect r = o->getOuterBounds();
			// A slope whose RAMP faces the player is landed on at the player's own cross-axis position; rotated,
			// the ramp is read in the turned frame, displacement applied to the unturned x. Box = GD rect + 15.
			const bool ramp = o->getGameObjectType() == kGameObjectTypeSlope && up != o->gdSlopeFloorTop();
			float c;
			if (ramp)
			{
				float base;
				if (sw)
				{
					const Vec2 pos0 = o->getRealPosition();
					player->rotateGameplayObject(o);
					base = pos0.x + (o->gdSlopeYPos(player->getPositionX()) - o->getRealPosition().y);
					player->unrotateGameplayObjects();
				}
				else
					base = o->gdSlopeYPos(centreX - 15.f);
				base += 15.f;
				c = up ? base + half : base - half;
			}
			else      c = up ? aMax(r) + half : aMin(r) - half;
			cands.push_back({c, ramp, o});
		}
		// nearest surface first in the new fall direction (ties: load order ~ uniqueID)
		std::stable_sort(cands.begin(), cands.end(), [&](const Cand& a, const Cand& b) {
			return up ? a.c > b.c : a.c < b.c;
		});
		for (size_t n = 0; n < cands.size(); n++)
		{
			const Cand& k = cands[n];
			if (up ? k.c > aPlayer + 10.f : k.c < aPlayer - 10.f) continue;   // behind the player
			if (cMin(k.o->getOuterBounds()) > cPlayer)
			{
				// object starts ahead of the centre: the landing spot must be free of other solids
				const Rect land = sw ? Rect(k.c - half, pr.getMinY(), pr.size.width, pr.size.height)
									 : Rect(pr.getMinX(), k.c - half, pr.size.width, pr.size.height);
				bool blocked = false;
				for (size_t m = 0; m < cands.size() && !blocked; m++)
				{
					if (m == n) continue;
					Rect r2 = cands[m].o->getOuterBounds();
					if (!k.ramp)   // the 2-unit inset of the landing test
					{
						if (sw) { r2.origin.x += 2.f; r2.size.width -= 4.f; }
						else    { r2.origin.y += 2.f; r2.size.height -= 4.f; }
					}
					blocked = r2.intersectsRect(land);
				}
				if (blocked) continue;
			}
			outC = k.c;
			return true;
		}
		return false;
	};

	collect(hazBox, true, hazards);
	std::stable_sort(hazards.begin(), hazards.end(), [&](GameObject* a, GameObject* b) {
		return up ? aMax(a->getOuterBounds()) > aMax(b->getOuterBounds()) : aMin(a->getOuterBounds()) < aMin(b->getOuterBounds());
	});

	float target = 0.f;
	bool found = surface(narrow, target);
	if (!found && !hazards.empty()) found = surface(wide, target);
	if (!found) target = up ? loC : hiC;
	// A hazard in front of the surface is what the spider teleports into (and dies on).
	if (!hazards.empty())
	{
		const Vec2 hp = hazards[0]->getRealPosition();
		const float hy = (sw ? hp.x : hp.y) + 15.f;
		if (up ? hy > target : hy < target)
		{
			float retry = target;
			if (surface(wide, retry) && (up ? hy <= retry : hy >= retry)) target = retry;
			else target = hy;
		}
	}
	return target - 15.f;   // box centre (bounds space) -> player position (GD centre) along the axis
}

// collisionCheckObjects (2.2081 :463309-463410): one collision cell's objects against a player (the extended list, key
// 511, last); solids are only collected (checkCollisions resolves them), hazards queued, into _collisionWalk's lists
void PlayLayer::collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* sectionObjects, int objectCount, float dt)
{
	if (!_collisionWalk || !sectionObjects) return;
	auto& section = *sectionObjects;
	auto& solids = *_collisionWalk->solids;
	auto& hazards = *_collisionWalk->hazards;
	auto& playerOuterBounds = *_collisionWalk->outerBounds;
	auto gdToBounds = [](const Rect& r) { return Rect(r.origin + Vec2(15.f, 15.f), r.size); };
	// each section list starts from the cached rect's edges as they are (an owed wave-exit
	// rebuild is paid here first)
	if (player->_rectPayAtList) player->gdRect();
	playerOuterBounds = gdToBounds(player->gdPeekRect());

	for (int j = 0; j < objectCount; j++)
	{
		GameObject* obj = section[j];

		if (!obj)
			continue;

		auto objBounds = gdCollisionBounds(obj);

		// a trigger without a hitbox entry still has GD's 30x30 rect on its position
		if (obj->_isTrigger && (objBounds.size.width <= 0 || objBounds.size.height <= 0))
			objBounds = Rect(obj->getRealPosition(), Size(30.f, 30.f));
		if ((objBounds.size.width <= 0 || objBounds.size.height <= 0))
			continue;

		// GD collides with every object of the walked sections, on screen or not: only a group toggled off
		// (m_isGroupDisabled) is skipped
		if (!obj->_toggledOn)
			continue;
		if (obj->getGameObjectType() == kGameObjectTypeHazard)
		{
			hazards.push_back(obj);
			if (showDn)
			{
				if (obj->_radius <= 0)
					renderRect(objBounds, ax::Color32::red);
				else
					dn->drawCircle(obj->getPosition() + Vec2(15, 15), obj->_radius, 0, 20, 0, ax::Color(ax::Color32::red));
			}
		}
		else if (obj->getGameObjectType() == kGameObjectTypeSpecial)
		{
			// 2.1 state blocks (1755/1813/1829/1859/2866) load as invisible triggers but collide as type 40; a radius object (3645) takes the circle test, and Fix Radius Collision skips the OBB test
			const bool radiusFix = _levelSettings.fixRadiusCollision;
			const bool hit = obj->_radius > 0 ? gdCircleHit(playerOuterBounds, obj, radiusFix)
											  : playerOuterBounds.intersectsRect(objBounds);
			if (hit && ((radiusFix && obj->_radius > 0) || gdRotatedOverlap(player, obj)))
				player->touchedObject(obj);
		}
		else
		{
			if (obj->_isTrigger)
			{
				auto trigger = dynamic_cast<EffectGameObject*>(obj);
				// Spawn-triggered triggers fire only via their spawn parent; a TOUCH-triggered one fires when the player box
				// overlaps its rect (collision case 20), never by x crossing.
				if (trigger->_touchTriggered)
				{
					const bool inside = !trigger->_spawnTriggered && playerOuterBounds.intersectsRect(objBounds) && gdRotatedOverlap(player, obj);
					// GJBaseGameLayer::playerTouchedTrigger (IDA :456782): a MULTI touch trigger (+1476) is re-armed only when the
					// player was not touching it on the previous tick (touch map, layer +992).
					bool armed = !trigger->_wasTriggerActivated;
					if (inside && trigger->_multiTriggered)
					{
						int& last = trigger->_multiTouchTick[player == _player2 ? 1 : 0];
						armed = last < _tickCount - 1;
						last = _tickCount;
					}
					if (inside && armed)
						trigger->triggerActivated(dt);
				}
				// (position triggers are not fired by the walk: firePositionTriggers walks the per-channel
				// ordered lists - a sideways channel's triggers can lie far from the player's x sections)
			}
			if (showDn && !obj->_isTrigger)  // triggers are invisible & non-solid — don't clutter with hitbox boxes
			{
				if (obj->isSlope())
				{
					// Draw the ACTUAL triangular hitbox using the exact same geometry
					// collidedWithSlope rides (slopeTriangle folds in flip + rotation).
					Vec2 a, b, c;
					obj->slopeTriangle(a, b, c);
					Vec2 tri[3] = {a, b, c};
					dn->drawPoly(tri, 3, true, ax::Color(ax::Color32::blue));
				}
				else
					renderRect(objBounds, ax::Color32::blue);
			}

			// triggers are not solid (their type is unset = solid: the _isTrigger guards). playerTouchedRing (:463276)
			// powers a ring on every overlapping tick until the player activated it
			if (!obj->_isTrigger && obj->isRingObject() && !obj->hasBeenActivatedByPlayer(player) &&
				playerOuterBounds.intersectsRect(objBounds) &&
				gdRotatedOverlap(player, obj))
			{
				if (!obj->_ringPoweredOn) _poweredRings.push_back(obj);
				obj->ringPowerOn(_ringTick);
			}
			// solids and breakables are only COLLECTED here, touching or not (collisionCheckObjects :7234): the reverse
			// pass tests the box, and testForMoving must see a sinking platform the player is just above
			if (!obj->_isTrigger && (obj->getGameObjectType() == kGameObjectTypeSolid ||
									 (obj->getGameObjectType() == kGameObjectTypeBreakable && !obj->_destroyed)))
			{
				solids.push_back(obj);
				continue;
			}
			// slopes (type 25): the broad phase is slopeRect2, the rect grown 2x about its centre, then collidedWithSlope; a slope collision re-reads the walk's player rect (:7379)
			if (!obj->_isTrigger && obj->getGameObjectType() == kGameObjectTypeSlope)
			{
				const Rect sr2(objBounds.getMidX() - objBounds.size.width, objBounds.getMidY() - objBounds.size.height,
							   objBounds.size.width * 2.f, objBounds.size.height * 2.f);
				if (playerOuterBounds.intersectsRect(sr2))
				{
					player->collidedWithSlope(dt, obj, false);
					if (player->isDead()) { _collisionWalk->died = true; return; }   // (killed through destroyPlayer by the slope itself: checkCollisions returns)
					playerOuterBounds = gdToBounds(player->gdRect());
				}
				continue;
			}
			if (!obj->_isTrigger && playerOuterBounds.intersectsRect(objBounds) && !obj->hasBeenActivatedByPlayer(player) &&
				gdRotatedOverlap(player, obj) && multiActivateTouch(obj, player))
			{
				// a portal does NOT end a dash (stopDashing callers: release, death / reset, block 1829, the platformer
				// max duration and platformer side collisions)
				switch (obj->getGameObjectType())
				{
				case kGameObjectTypeInverseGravityPortal:
					// GJBaseGameLayer collision case 3 (:463499-463500): sweep up unless already
					// flipped or the portal has key 116.
					if (!player->isGravityFlipped() && !obj->_noEffects)
						this->playGravityEffect(true);
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					flipGravityShared(player, true, obj->_noEffects || obj->_isHide);   // :463509 / :463531: key 116 or hidden
					obj->playShineEffect();   // :463514 / :463536
					break;

				case kGameObjectTypeNormalGravityPortal:
					// case 4 (:463525-463526): sweep down only when currently flipped.
					if (player->isGravityFlipped() && !obj->_noEffects)
						this->playGravityEffect(false);
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					flipGravityShared(player, false, obj->_noEffects || obj->_isHide);   // :463509 / :463531: key 116 or hidden
					obj->playShineEffect();   // :463514 / :463536
					break;

				case kGameObjectTypeGravityTogglePortal:
				{
					// case 0x2A (:463830-463851): the green portal 2926 flips to the
					// OTHER gravity - sweep toward it unless key 116, game event 52 (via triggerActivated)
					const bool flip = !player->isGravityFlipped();
					if (!obj->_noEffects)
						this->playGravityEffect(flip);
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);
					flipGravityShared(player, flip, obj->_noEffects || obj->_isHide);
					obj->playShineEffect();
					break;
				}

				case kGameObjectTypeShipPortal:
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					if (player->_currentGamemode != PlayerGamemodeShip && !obj->_noEffects)
						player->spawnPortalCircle({255, 0, 255}, 50.f);   // toggle*Mode(true): spawnPortalCircle(colour, 50)
					this->changeGameMode(obj, player, PlayerGamemodeShip);
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeBallPortal:
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					if (player->_currentGamemode != PlayerGamemodeBall && !obj->_noEffects)
						player->spawnPortalCircle({255, 50, 50}, 50.f);   // toggle*Mode(true): spawnPortalCircle(colour, 50)
					this->changeGameMode(obj, player, PlayerGamemodeBall);
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeUfoPortal:
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					if (player->_currentGamemode != PlayerGamemodeUFO && !obj->_noEffects)
						player->spawnPortalCircle({255, 200, 0}, 50.f);   // toggle*Mode(true): spawnPortalCircle(colour, 50)
					this->changeGameMode(obj, player, PlayerGamemodeUFO);
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeSwingPortal:   // 41: switchToFlyMode(..., 41) (:420198)
					if (_levelSettings.platformer) break;   // IDA :463816: there is no swing in platformer
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					// toggleSwingMode(true) (:152597): spawnPortalCircle({255, 200, 0}, 50) unless no-effects
					if (player->_currentGamemode != PlayerGamemodeSwing && !obj->_noEffects)
						player->spawnPortalCircle({255, 200, 0}, 50.f);
					this->changeGameMode(obj, player, PlayerGamemodeSwing);
					obj->playShineEffect();
					break;

				case kGameObjectTypeWavePortal:
					if (_levelSettings.platformer) break;   // IDA :463734: there is no wave in platformer
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					// toggleDartMode entry effects: a portal flash (radius 50) plus a ring in the player's primary colour growing
					// 10->60 over 0.4 s; done on the real portal hit because GD suppresses them on respawn (noEffects).
					if (player->_currentGamemode != PlayerGamemodeWave)
					{
						player->spawnPortalCircle({255, 200, 0}, 50.f);
						// toggleDartMode PC 0x39b15f-0x39b24c: fireColour1, object layer z 0
						if (auto ring = CircleWave::create(0.4f, player->fireColor1(), 10.f, 60.f, false, false, 4.f))
						{
							ring->setPosition(obj->getPosition());
							_objectLayer->addChild(ring, BaseGameLayer::kTrailLocalZ);
						}
					}

					this->changeGameMode(obj, player, PlayerGamemodeWave);
					// a GROUPED wave portal rebuilds the cached rect on the spot, an ungrouped one does not
					if (!obj->_groups.empty()) player->refreshCachedRect();
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeRobotPortal:
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					if (player->_currentGamemode != PlayerGamemodeRobot && !obj->_noEffects)
						player->spawnPortalCircle({255, 50, 50}, 50.f);   // toggle*Mode(true): spawnPortalCircle(colour, 50)
					this->changeGameMode(obj, player, PlayerGamemodeRobot);
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeSpiderPortal:
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					if (player->_currentGamemode != PlayerGamemodeSpider && !obj->_noEffects)
						player->spawnPortalCircle({255, 50, 50}, 50.f);   // toggle*Mode(true): spawnPortalCircle(colour, 50)
					this->changeGameMode(obj, player, PlayerGamemodeSpider);
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeCubePortal:

					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					this->changeGameMode(obj, player, PlayerGamemodeCube);
					// 2.2091 collisionCheckObjects 0x31c269-0x31c2c7: the cube portal ends in updatePlayerArt + updateDashArt
					// whatever mode the player was in (a cube portal taken as a cube redraws the dash art: the spin restarts)
					player->updatePlayerArt();
					player->updateDashArt();
					obj->playShineEffect();   // LABEL_129 (:463795)
					break;

				case kGameObjectTypeYellowJumpPad:
					player->setPortalP(obj->getPosition() - Vec2(0.f, 10.f));   // bumpPlayer :463185-463187
					player->setPortalObject(obj);
					obj->triggerActivated(player);
					player->propellPlayer(1);   // getBumpMod yellow 1.0
					player->platformerBumpAnim(1.f);   // bumpPlayer (2.209 0x4fa2d1): 1.2 for the red pad, else 1
					if (!obj->_noEffects) player->playBumpEffect(kGameObjectTypeYellowJumpPad, obj);
					player->_isAccelerating = false;
					player->_touchedPadObject = obj;
					break;

				case kGameObjectTypeGravityPad: {
					// GJBaseGameLayer::gravBumpPlayer :463221: the pad flips to "not facing down";
					// a player that already has that gravity is left alone.
					const bool flip = !obj->isFacingDown();
					if (player->isGravityFlipped() == flip)
						break;
					auto pos = obj->getPosition();
					pos.y -= 10;
					player->setPortalP(pos);
					player->setPortalObject(obj);
					obj->triggerActivated(player);
					player->propellPlayer(0.8);
					player->platformerBumpAnim(1.f);
					if (!obj->_noEffects) player->playBumpEffect(kGameObjectTypeGravityPad, obj);
					// gravBumpPlayer (:463244-463245): the gravity sweep, gated by key 116.
					if (!obj->_noEffects) this->playGravityEffect(flip);
					player->_touchedPadObject = obj;
					flipGravityShared(player, flip, true);   // gravBumpPlayer -> GJBaseGameLayer::flipGravity
					player->_padRingRelated = true;
					break;
				}

				case kGameObjectTypePinkJumpPad:
					player->setPortalP(obj->getPosition() - Vec2(0.f, 10.f));   // bumpPlayer :463185-463187
					player->setPortalObject(obj);
					obj->triggerActivated(player);
					player->propellPlayer(gdBumpMod(player, kGameObjectTypePinkJumpPad));
					player->platformerBumpAnim(1.f);
					if (!obj->_noEffects) player->playBumpEffect(kGameObjectTypePinkJumpPad, obj);
					player->_isAccelerating = false;
					player->_touchedPadObject = obj;
					break;

				case kGameObjectTypeSpiderPad:
				{
					// Spider pad (3005, IDA PlayerObject::bumpPlayer :157048): no bump velocity, pre-flip by the
					// pad's facing, then the spider teleport; kills a robot boost.
					player->setPortalP(obj->getPosition() - Vec2(0.f, 10.f));
					player->setPortalObject(obj);
					obj->triggerActivated(player);
					player->_touchedPadObject = obj;
					player->_robotBoostKilled = true;
					if (player->isGravityFlipped() != obj->isFacingDown())
						player->flipGravity(!player->isGravityFlipped(), true);
					player->spiderTestJump(false);
					// playBumpEffect from bumpPlayer (:157064) — no key-116 gate for the spider pad.
					player->playBumpEffect(kGameObjectTypeSpiderPad, obj);
					break;
				}

				case kGameObjectTypeRedJumpPad:
					player->setPortalP(obj->getPosition() - Vec2(0.f, 10.f));   // bumpPlayer :463185-463187
					player->setPortalObject(obj);
					obj->triggerActivated(player);
					player->propellPlayer(gdBumpMod(player, kGameObjectTypeRedJumpPad));
					player->platformerBumpAnim(1.2f);
					if (!obj->_noEffects) player->playBumpEffect(kGameObjectTypeRedJumpPad, obj);
					player->_isAccelerating = true;   // a red pad lifts the fly clamps
					player->_touchedPadObject = obj;
					break;

				case kGameObjectTypeYellowJumpRing:
				case kGameObjectTypeDashRing:
				case kGameObjectTypeGravityDashRing:
				case kGameObjectTypeGravityRing:
				case kGameObjectTypeRedJumpRing:
				case kGameObjectTypePinkJumpRing:
				case kGameObjectTypeDropRing:
				case kGameObjectTypeGreenRing:
				case kGameObjectTypeSpiderOrb:
				case kGameObjectTypeTeleportOrb:
				case kGameObjectTypeCustomRing:   // the toggle orb 1594 is a ring too
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);

					player->touchRing(obj);
					break;
				case kGameObjectTypeTeleportPortal:
					// collision case 0x1C (:463753): teleportPlayer, then
					// the player's rect is re-read for the rest of the walk (refreshRect).
					teleportPlayer(obj, player);
					// (getObjectRect at the NEW position - the stored bounds are from before the move)
					playerOuterBounds = gdToBounds(player->gdRect());
					break;
				case kGameObjectTypeModifier:
					if (obj->getID() == 2063)
					{
						// collision case 0x14 -> GJBaseGameLayer::playerTouchedTrigger (2.2081 0x217f50): the first touch
						// stores the triggered id and runs triggerObject (-> checkpointActivated), then triggerActivated
						checkpointActivated(obj);
						checkpointObjectTouched(obj);
						break;
					}
					// the speed change is a one-shot trigger (EffectGameObject::triggerObject :315470-315481): once per
					// player (GJEffectManager::hasBeenTriggered), not every tick of the overlap
					(player == _player1 ? obj->_hasBeenActivatedP1 : obj->_hasBeenActivatedP2) = true;
					if (!obj->_shineDone) { obj->_shineDone = true; obj->playShineEffect(); }
					// (the speed-change particle: updateTimeMod, when the queued speed is applied)
					_queuedSpeedNoEffects = obj->_noEffects;
					// GD queues the speed (+984) and applies it in updateTimeMod at the START of the next substep (IDA
					// :469847): the rest of this tick's collisions still see the old speed
					switch (obj->getID())
					{
					case 201: _queuedSpeed = 0; break;
					case 200: _queuedSpeed = 1; break;
					case 202: _queuedSpeed = 2; break;
					case 203: _queuedSpeed = 3; break;
					case 1334: _queuedSpeed = 4; break;
					}
					break;
				case kGameObjectTypeDualPortal:
				case kGameObjectTypeSoloPortal:
					// collision cases 0x17 / 0x18 (:463691-463730): toggleDualMode + the shine
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);
					toggleDualMode(obj->getGameObjectType() == kGameObjectTypeDualPortal, obj, player, false);
					obj->playShineEffect();
					break;
				case kGameObjectTypeNormalMirrorPortal:
				case kGameObjectTypeInverseMirrorPortal:
					// collision cases 0xE / 0xF (:463585-463620): toggleFlipped + the shine, once
					if (!obj->_shineDone)
					{
						obj->_shineDone = true;
						// :463590-463594: the portal point / object first (the circle follows the portal), and
						// key 116 (Hide Effects, byte900) makes the flip instant
						player->setPortalP(obj->getPosition());
						player->setPortalObject(obj);
						toggleFlipped(obj->getGameObjectType() == kGameObjectTypeInverseMirrorPortal, obj->_noEffects);
						obj->playShineEffect();
					}
					break;
				case kGameObjectTypeMiniSizePortal:
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);
					player->toggleMini(true, obj->_noEffects);
					obj->playShineEffect();   // :463638 / :463654
					break;
				case kGameObjectTypeRegularSizePortal:
					obj->triggerActivated(player);
					player->setPortalP(obj->getPosition());
					player->setPortalObject(obj);
					player->toggleMini(false, obj->_noEffects);
					obj->playShineEffect();   // :463638 / :463654
					break;
				case kGameObjectTypeSlope:   // handled above (slopeRect2 broad phase)
					break;
				case kGameObjectTypeSpecial:   // collision case 40: the state blocks
					player->touchedObject(obj);
					break;
				case kGameObjectTypeSolid:
					solids.push_back(obj);
					break;
				case kGameObjectTypeBreakable:
					// collisionCheckObjects (:463309-463410): breakables join the solids unless destroyed (+826)
					if (!obj->_destroyed) solids.push_back(obj);
					break;
				case kGameObjectTypeCollectible:
					// collision case 0x1E (:463762), once per object: EffectGameObject::triggerObject type 30 (IDA :314857): pickup count
					// (clamped 0..9999), toggle of group 51 (+ spawn when turned on), points; then destroyObject.
					if (!obj->_destroyed)
					{
						if (obj->_pickupItem)
						{
							const int item = std::clamp(obj->_itemID, 0, 9999);
							setItemCount(item, itemCount(item) + (obj->_subtractCount ? -1 : 1));
						}
						if (obj->_collectToggle)
						{
							toggleGroup(obj->coldc()._teleportTargetGroup, obj->_ringActivateGroup);
							if (obj->_ringActivateGroup) spawnGroup(obj->coldc()._teleportTargetGroup, 0.f, 0.0);
						}
						if (obj->_collectPoints)
						{
							_points += obj->_collectPoints;   // GJBaseGameLayer::addPoints
							_hasPoints = true;
						}
						gameEvent(63);
						collectObject(obj);
					}
					break;
				case kGameObjectTypeSecretCoin:
				case kGameObjectTypeUserCoin:
					// coin cases 0x16 secret (:463673) / 0x1F user (:463781): not in practice. triggerObject (:315154): key 51 spawnGroup,
					// destroyObject, pickupItem unless collected before. Not ported: platformer checkpoint gate, gameEventTriggered(62).
					if (!_isPracticeMode && !obj->coldc()._coinCollected && (obj->getID() == 142 || obj->getID() == 1329))
					{
						obj->triggerActivated(player);
						if (obj->coldc()._teleportTargetGroup > 0)
							spawnGroup(obj->coldc()._teleportTargetGroup, 0.f, 0.0);
						destroyObject(obj);
						if (!hasUniqueCoin(obj)) pickupItem(obj);   // GJBaseGameLayer::pickupItem (:420607)
					}
					break;
				default:
					// GD leaves every other type (decoration, coins, special...) alone here.
					break;
				}
			}
		}
	}
}

// GJBaseGameLayer::checkCollisions (2.2081 0x2137f0): 1 when the player dies here (rest of the pass skipped), else 0.
// ignoreDamage: the death is only reported (the editor and Ignore Damage take it inside destroyPlayer, so their callers pass false).
int PlayLayer::checkCollisions(PlayerObject* player, float dt, bool ignoreDamage)
{
	// PlayerObject::preCollision: slope state rolls over, the shield map is re-seeded.
	player->preCollision();
	// Floor + fly band: GJBaseGameLayer::checkCollisions :464582. Ground box = groundBoxHeight
	// (30; wave 20; spider 27), mini-adjusted by baseH*(1-scale)/2; the band is fixed from the mode portal.
	{
		const auto gmode = player->_currentGamemode;
		const bool flying = gmode == PlayerGamemodeShip || gmode == PlayerGamemodeUFO || gmode == PlayerGamemodeWave ||
							gmode == PlayerGamemodeSwing;
		// IDA :464691: the free camera (+689) skips the fly band entirely; a cube/robot is
		// bounded while the level is dual
		const bool bounded = !_freeCameraMode && (flying || gmode == PlayerGamemodeBall || gmode == PlayerGamemodeSpider || _isDualMode);
		const bool teleportedThisTick = player->_wasTeleported;   // +1168, consumed here
		player->_wasTeleported = false;
		// IDA :464708: in platformer the left edge is a wall at x -30 (x velocity stopped, player put back on it).
		// m_isOutOfBounds: last check's value, cleared (2.2081 :131793); `oob` is this check's (cVar4).
		const bool wasOOB = player->_isOutOfBounds;
		player->_isOutOfBounds = false;
		bool oob = false;
		if (_levelSettings.platformer)
		{
			if (player->getPositionX() < -30.f)
			{
				player->_platformerXVelocity = 0.0;
				player->setPositionX(-30.f);
			}
		}
		else if (player->_isGoingLeft && player->getPositionX() < -30.f)
			oob = true;   // (2.2081 :131797: going left past the level's start)
		const float y = player->getPositionY();
		const float floorCenter = player->groundBoxHalf() + 90.f - player->groundMiniAdj();
		if (y >= floorCenter || bounded)
		{
			// IDA :464731: y > miniAdj + m_maxGameplayY - out of bounds (2.2081 :131823)
			if (y > player->groundMiniAdj() + _maxGameplayY) oob = true;
		}
		else if (player->isGravityFlipped())
		{
			if (player->_lastFlipTime != 0.0 && player->_totalTime - player->_lastFlipTime < 0.1f)   // (0.10000000149, 2.2081 :131839)
			{
				// seated, and the rest of checkCollisions is skipped for this tick
				player->setPositionY(floorCenter);
				player->hitGround(nullptr, true);
				player->updateCollide(0 /*Top*/, nullptr);
				player->_isOnGround2 = false;
				return 0;
			}
			oob = true;
		}
		else if (!player->isRising())
		{
			player->setPositionY(floorCenter);
			player->hitGround(nullptr, false);
			player->updateCollide(1 /*Bottom*/, nullptr);
		}

		if (bounded && !teleportedThisTick)
		{
			// fly band (2.2081 :131852-132006): off a slope over half a box past the edge is not snapped; a snap ends the slope.
			// A basic-mode player at the edge it falls away from is out of bounds unless it flipped / changed mode in 0.2 s (pushDown).
			const float bandDelta = gdMaxPortalY() - _prevMaxPortalY;   // fVar23: the band edge moved this tick
			const bool shipFlag = gmode == PlayerGamemodeShip && player->_jumpBuffered;   // m_isShip && m_jumpBuffered (+0x985)
			// (m_isShip || m_isDart) && m_stateRingJump (+0x986): no stick-to-ground, the zoom lift instead
			const bool ringHold = (gmode == PlayerGamemodeShip || gmode == PlayerGamemodeWave) && player->_stateRingJump;
			const bool basic = player->isCubeLikeMode() && player->_stateHitHead < 1;
			const bool safeHead = player->isSafeFlip(0.2f) || player->isSafeMode(0.2f);   // (0.20000000298: the float 0.2)
			const bool flipped = player->isGravityFlipped();
			const float ceilCenter = bandCeilPosY(player);
			const float halfH = player->groundBoxHalf();
			const float by = player->getPositionY();
			// pushDown (inlined in GD): the y velocity and both ground flags cleared
			auto pushDown = [player]() {
				player->setYVel(0.0);
				player->_isOnGround2 = false;
				player->setIsOnGround(false);
			};
			if (by > ceilCenter)
			{
				if ((player->_wasOnSlope && by > ceilCenter + halfH) || (basic && !flipped && !safeHead))
					oob = true;
				else
				{
					const bool push = basic && !flipped;
					const float oldVy = static_cast<float>(player->getYVel());   // (a float in GD: fVar15)
					const bool stick = flipped && !ringHold && bandDelta != 0.f;
					player->setPositionY(ceilCenter);
					if (push) pushDown();
					else if (player->getYVel() > 0.0) player->hitGround(nullptr, !flipped);
					player->updateCollide(flipped ? 1 : 0, nullptr);
					if ((stick && player->getYVel() < oldVy) || (!flipped && shipFlag && bandDelta > 0.f))
						player->setYVelocityRounded(oldVy);
					player->_wasOnSlope = false;
				}
			}
			else
			{
				const float bandFloor = bandFloorPosY(player);
				if (by < bandFloor)
				{
					if ((player->_wasOnSlope && by < bandFloor - halfH) || (basic && flipped && !safeHead))
						oob = true;
					else
					{
						const bool push = basic && flipped;
						const float oldVy = static_cast<float>(player->getYVel());   // (fVar17)
						const bool stick = !flipped && !ringHold && bandDelta != 0.f;
						// one unit up while the camera zoom is still easing to its target (m_cameraZoom != the target,
						// GJGameState +0x1a8 / +0x1ac; IDA :464838 v80)
						const float lift = (!push && ringHold && _cf[82] != _cf[83]) ? 1.f : 0.f;
						player->setPositionY(bandFloor + lift);
						if (push) pushDown();
						// (!ship && !swing) || vy < 0
						else if ((gmode != PlayerGamemodeShip && gmode != PlayerGamemodeSwing) || player->getYVel() < 0.0)
							player->hitGround(nullptr, flipped);
						player->updateCollide(!flipped ? 1 : 0, nullptr);
						if ((stick && oldVy < player->getYVel()) || (flipped && shipFlag && bandDelta < 0.f))
							player->setYVelocityRounded(oldVy);
						player->_wasOnSlope = false;
					}
				}
			}
		}
		// out of bounds now and at the last check: the death (2.2081 :132008)
		if (wasOOB && oob)
		{
			if (!ignoreDamage) this->destroyPlayer(player, nullptr);
			return 1;
		}
		player->_isOutOfBounds = oob;
	}

	// collisionCheckObjects copies the player rect at the top of the walk, i.e. AFTER the floor / band seat above
	updatePlayerBounds(player);
	auto gdToBounds = [](const Rect& r) { return Rect(r.origin + Vec2(15.f, 15.f), r.size); };
	// the walk's player rect, and the one the hazard pass reads (both drawn by the debug overlay)
	Rect playerOuterBounds = gdToBounds(player->gdPeekRect());
	Rect playerHazardBounds = playerOuterBounds;

	dn->setVisible(showDn);

	if (showDn)
	{
		dn->clear();
		renderRect(playerOuterBounds, ax::Color32::red);
		renderRect(playerHazardBounds, ax::Color32::green);
	}

	// the PLAYER's section is a true division (checkCollisions: px / 100) - only
	// objects are filed by the float 0.01f product (sectionForPos)
	const float playerX = player->getPositionX();
	int current_section = playerX <= 0.f ? 0 : static_cast<int>(playerX / 100.f);

	std::vector<GameObject*> hazards;   // collected by the walk in section order, tested after the solids
	// GD collisionCheckObjects: solids are only COLLECTED during the
	// section walk and resolved afterwards in REVERSE order, re-reading the player rect after each.
	std::vector<GameObject*> solids;
	std::vector<GameObject*> section;
	if (_giantLevel)
	{
		size_t walked = 0;
		for (int i = std::max(0, current_section - 2); i < current_section + 2 && i < (int)_sectionObjects.size(); i++) walked += _sectionObjects[i].size();
		solids.reserve(walked);
		section.reserve(walked);
	}

	const bool useYSections = _levelSettings.platformer || _levelSettings.dynamicHeight;
	const float playerY = player->getPositionY();
	const int playerSecY = (!useYSections || playerY <= 0.f) ? 0 : static_cast<int>(playerY / 100.f);
	const int ySecY0 = playerSecY > 1 ? playerSecY - 1 : 0, ySecY1 = useYSections ? playerSecY + 1 : 0;
	// The pass after the last section (i == current_section + 1) is GD's EXTENDED-collision list (key 511): checkCollisions 0x2137f0
	// runs it after the section walk; its objects are in no section (addToSection 0x226500).
	if (player == _player1) refreshExtendedOrder();
	for (int i = current_section - 2; i < current_section + 2; i++)
	{
		const bool extPass = i == current_section + 1;
		if (extPass ? !_extendedObjects.empty() : (i < (int)_sectionObjects.size() && i >= 0))
		for (int yy = extPass ? 0 : ySecY0; yy <= (extPass ? 0 : ySecY1); ++yy)
		{
			// a snapshot (a fired trigger can re-bucket objects); with shouldUseYSection x-1..x+1 by y-1..y+1 around
			// the PRE-teleport position, x major, cells in uid order; decorations left out
			section.clear();
			if (extPass)
				section = _extendedObjects;
			else
			{
			// (each object is a cache miss - an art level's sections are thousands of decorations: the two hot-block lines the
			// filter reads, fetched 8 objects ahead)
			const auto& secv = _sectionObjects[i];
			const size_t secn = secv.size();
			for (size_t si = 0; si < secn; si++)
			{
				if (si + 8 < secn)
					if (const GameObject* po = secv[si + 8]) { OD_PREFETCH(&po->_isTrigger); OD_PREFETCH(po->odTypeAddr()); }
				GameObject* o = secv[si];
				if (!o) continue;
				if (!showDn && !o->_isTrigger && o->getGameObjectType() == kGameObjectTypeDecoration) continue;
				if (o->_inExtendedList) continue;
				if (useYSections && o->gdSectionY() != yy) continue;
				section.push_back(o);
			}
			}
			{
				CollisionWalk walk{&solids, &hazards, &playerOuterBounds};
				auto* outer = std::exchange(_collisionWalk, &walk);
				collisionCheckObjects(player, &section, static_cast<int>(section.size()), dt);
				_collisionWalk = outer;
				if (walk.died) return 0;
			}
		}
	}
	// While the player is carried by a moving platform (m_collidingBetweenSteps) each grouped solid is
	// tested for having moved away under it until one matches (checkCollisions :464988).
	bool testMoving = player->_lastGroundObject && player->_collidingBetweenSteps;
	for (int n = (int)solids.size() - 1; n >= 0 && !player->isDead(); --n)
	{
		GameObject* obj = solids[n];
		if (!obj->_toggledOn) continue;
		if (testMoving && !obj->_groups.empty()) testMoving = !player->testForMoving(dt, obj);
		const Rect pr = player->gdRect();
		const Rect orect = obj->gdObjectRect();
		if (pr.getMaxX() >= orect.getMinX() && orect.getMaxX() >= pr.getMinX() && pr.getMaxY() >= orect.getMinY() &&
			orect.getMaxY() >= pr.getMinY())
			player->collidedWithObject(dt, obj);
	}
	updatePlayerBounds(player);
	playerHazardBounds = gdToBounds(player->gdRect());   // the hazard pass reads getObjectRect

	// hazards test the player's FULL object rect (30x30, wave 10x10, spider 27, x0.6 mini), the same one the solids use;
	// getObjectRect(0.3,0.3) is only the solid death box
	const bool radiusFix = _levelSettings.fixRadiusCollision;
	for (GameObject* hazard : hazards)
	{
		const bool circle = hazard->_radius > 0;
		if (circle ? !gdCircleHit(playerHazardBounds, hazard, radiusFix)
				   : !playerHazardBounds.intersectsRect(gdCollisionBounds(hazard)))
			continue;
		// checkCollisions :465042: with the radius fix a rotated circle hazard skips the OBB test
		if (!(radiusFix && circle) && !gdRotatedOverlap(player, hazard)) continue;
		// the first hazard hit ends the pass (:132230-132240)
		if (!ignoreDamage) destroyPlayer(player, hazard);
		return 1;
	}

	// postCollision (:158438-158441): a wave-trail corner whenever the on-slope state changes.
	if (!player->isDead() && player->_wasOnSlope != player->_onSlope && player->_currentGamemode == PlayerGamemodeWave)
		player->placeStreakPoint();

	// PlayerObject::postCollision: slope exit launch, squeeze, moving-ground carry
	if (!player->isDead()) player->postCollision(dt, _isHalfTick);
	return 0;
}

void PlayLayer::resetLevel()
{
	// Practice mode: the last checkpoint goes back on after the reset (2.2081 resetLevel :404004-404007) and the level does not
	// start (no reset-time triggers, start position or music, :404092). Outside practice only a platformer Checkpoint places one.
	LevelCheckpoint* const ckpt = lastCheckpoint();
	// a start position (2.2091 resetLevel 0x711020): its cached checkpoint (+0x37a0, taken when the music first started from
	// it) or, the first time, the fast-forward (loadStartPosObject) - never over a practice checkpoint
	LevelCheckpoint* spCkpt = nullptr;
	if (!ckpt && _activeStartPos)
		if (auto it = _startPosCheckpoints.find(_activeStartPos->_uniqueID); it != _startPosCheckpoints.end()) spCkpt = it->second.first;
	const bool spFresh = !ckpt && _activeStartPos && !spCkpt;
	dtResetLevel(true);   // 2.2091 resetLevel (0x711020): markers + the ignore-damage latch
	// resetLevel (2.209 :360236-360243): the hitbox trails start over
	for (auto& t : _hitboxTrail) t.clear();
	_hitboxTrailIdx[0] = _hitboxTrailIdx[1] = 0;
	_trailDirty = true;
	_commandIndex = 0;          // :403880-403881 (GJGameState m_commandIndex / m_currentProgress)
	savePositionsReset();       // resetLevelVariables :149782-149783 (+0x4d4, +0x3f0 / +0x3f4)
	_currentProgress = 0;
	_tryPlaceCheckpoint = false;   // :403885
	_activatedCheckpoint = nullptr;   // :403884 (+0x3a68)
	_retryLayerShown = false;
	// PlayerObject::togglePlatformerMode (:141622) from the layer's m_isPlatformer (kA22), set before any reset so
	// everything below already runs as platformer
	if (_player1) _player1->m_bIsPlatformer = m_platformerMode;
	if (_player2) _player2->m_bIsPlatformer = m_platformerMode;
	// setupHasCompleted (2.2081 0x3a66d0 -> UILayer::togglePlatformerMode(+0x309e)); the dual reset below goes through
	// toggleDualMode's off path only when dual, so the UI's two-player state is cleared here too
	if (m_pHudLayer)
	{
		m_pHudLayer->updateDualMode(false);
		m_pHudLayer->togglePlatformerMode(m_platformerMode);   // (a held dpad stays held through a respawn, as in GD)
	}
	// resetLevel (2.2081 :403896-403900): each attempt seeds fast_rand from gettimeofday ((int)(float)tv_sec *
	// tv_usec) into m_randomSeed; a captured attempt's seed (_resetSeedKnown) is real GD's, a harness-set state stays
	if (_resetSeedKnown)
		_rngState = _resetSeed;
	else if (!_rngFixed)
	{
		const auto now = std::chrono::system_clock::now().time_since_epoch();
		const long long sec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
		const long long usec = std::chrono::duration_cast<std::chrono::microseconds>(now).count() - sec * 1000000;
		// (an int multiply in GD: it wraps)
		_resetSeed = static_cast<uint32_t>(static_cast<int>(static_cast<float>(sec))) * static_cast<uint32_t>(static_cast<int>(usec));
		_rngState = _resetSeed;
	}
	_rotPendingList.clear();   // (pending turns stay flagged on their objects: the walk flushes them on stream-in)
	if (_replay.retrying)
	{
		// the retry of an earlier attempt (OPENDASH_REPLAY_DIR/<id>-attempt.txt): the replayed attempt starts here
		_replay.retrying = false;
		if (_replay.held) { _replay.held = false; _player1->releaseButton(); if (_isDualMode) _player2->releaseButton(); buttonEdge(false); }
		if (_replay.dir != 0) { applyDirection(false, _replay.dir == 1 ? 2 : 3, true); _replay.dir = 0; }
		if (_replay.dir2 != 0) { applyDirection(false, _replay.dir2 == 1 ? 2 : 3, false); _replay.dir2 = 0; }
		_replay.dirNext = _replay.dir2Next = 0;
		_replay.tick = 0;
		_replay.next = 0;
		if (_replay.trace) { delete _replay.trace; _replay.trace = new std::ofstream(_replay.tracePath, std::ios::trunc); }
		VisualCapture::restartLevel(this);
	}
	_levelCompleted = false;   // resetLevel :105805
	_playTimer = 0.0;          // :105896
	_pauseCount = 0;           // GJBaseGameLayer::resetLevelVariables :462902
	// resetLevelVariables (2.2091 0x23b741): m_playerStreakBlend back on, the players' streaks additive again (inlined
	// updateStreakBlend(true))
	if (!_playerStreakBlend)
	{
		_playerStreakBlend = true;
		if (_player1) _player1->applyStreakBlend(true);
		if (_player2) _player2->applyStreakBlend(true);
	}
	_levelTime = 0.0;          // resetLevelVariables (2.2081 :149777) m_levelTime
	_unlinkDualGravity = false;   // resetLevelVariables 0x23b040 (+0x860)
	updateSpecialLabels();        // resetLevelVariables (2.2081 :149730) - before updateAttempts: -3 shows the last count
	_taps = 0;                 // resetLevel :105832
	// GJBaseGameLayer::resetLevelVariables (2.2081 :149777-149782): the queue is dropped unless platformer, then both
	// players let go of every button (no events); the harness drives its own button state
	if (!isPlatformer()) _queuedButtons.clear();
	if (!_replay.active)
	{
		if (_player1) _player1->releaseAllButtons();
		if (_player2) _player2->releaseAllButtons();
		_buttonHeld = false;
	}
	if (m_pHudLayer) { m_pHudLayer->enableMenu(); m_pHudLayer->toggleMenuVisibility(true); }   // :105831 (+ showEndLayer hid it)
	_endCamStatic = false;   // the end flight's static camera Y (updateStaticCameraPos) is cleared with the camera state
	_endCamTweening = false;
	_camLastTargetX = 0.f;
	_pendingSpawns.clear();
	_spawnedGroups.clear();
	// item counts are cleared BEFORE resetTriggers22 puts the persistent items (3641) back (transferPersistentItems)
	_itemCounts.clear();   // resetLevel: GJEffectManager item counts + count actions
	resetTriggers22();   // timers, events, collision/state actions, sequences, time warp, gravity mods
	_liveChannel = 0;
	_pendingPosTriggers.clear();
	std::fill(_channelIndex.begin(), _channelIndex.end(), 0);
	_queuedSpeed = -1;
	setGroundHidden(false);
	if (_player1) _player1->_controlsLocked = false;
	if (_player2) _player2->_controlsLocked = false;
	_countActions.clear();
	_deathActions.clear();
	_recTick = 0;
	_recToggles.clear();
	// PlayLayer::resetLevel (2.2081 :404170-404195): removeReleasedButtons, then a held jump (UILayer p1/p2 key or touch) is queued
	// and presses at the first step, whatever the Click Between Steps setting.
	if (!_replay.active)
	{
		removeReleasedButtons();
		_queuedButtons.push_back({physicalJumpHeld(), 0.0, 1, true});
	}
	// coins / rewards (resetLevelVariables :463046, :105803-105826): picked-up items, award flags, m_hasJumped, armed
	// reset; stat "2" and m_attempts += 1 after updateAttempts (_attempts++, below); never saved by the harness
	_pickedUpItems.clear();
	_isNewStarLevel = false;
	_orbsAwarded = 0;
	_diamondsAwarded = 0;
	_keyAwarded = false;
	_hasJumped = false;
	_resetArmed = false;
	if (_level && !_replay.active && !isEditor())   // (PlayLayer only: the editor and its playtest count no attempts)
	{
		GameStatsManager::incrementStat("2", 1, false);
		_level->_attempts++;
	}
	_freshStart = _resetFromStart;   // resetLevelVariables :463039-463044
	// GJBaseGameLayer::resetPlayer (:425029): (0, 105), or (no start pos object) the real position of tryGetObject(spawn group kA36)
	// (:423396: the group's main object, else a fast_rand pick), x forced to 0 unless platformer (+281).
	ax::Vec2 spawn(0.f, 105.f);
	if (_activeStartPos)
		spawn = _activeStartPos->getStartPosition();   // resetPlayer: the start position object's position
	else if (_levelSettings.spawnGroup > 0)
	{
		auto git = _groups.find(_levelSettings.spawnGroup);
		if (git != _groups.end() && !git->second._objects.empty())
		{
			const auto& objs = git->second._objects;
			GameObject* o = objs.front();
			if (objs.size() > 1)
			{
				float r = rand01();
				if (r == 1.f) r = 0.f;
				o = objs[(size_t)((float)objs.size() * r)];
			}
			if (o)
			{
				spawn = o->getStartPosition();
				if (!_levelSettings.platformer) spawn.x = 0.f;
				if (const char* f = odGetenv("OPENDASH_SMOKE_OUT"))
				{
					std::ofstream os(f, std::ios::app);
					os << "spawnGroup " << _levelSettings.spawnGroup << " n " << objs.size() << " id " << o->getID() << " start "
					   << o->getStartPosition().x << "," << o->getStartPosition().y << " pos " << o->getPositionX() << "," << o->getPositionY() << std::endl;
				}
			}
		}
	}
	_player1->setPosition(spawn);   // GD spawn x = 0 (tick 1: x = 1.298 = 5.193/4)
	_player1->setRotation(0);
	_player1->setVisible(true);
	for (PlayerObject* p : {_player1, _player2})
	{
		p->stopActionByTag(4);
		p->setOpacity(255);
	}
	_player2->setPosition(spawn);
	_player2->setRotation(0);
	_player2->setVisible(false);
	_player2->setActive(false);
	m_obCamPos.x = 0;
	m_obCamPos.y = 0;
	_bottomGround->setPositionX(0);
	_ceiling->setPositionX(0);
	_player1->reset();
	_player2->reset();
	// GJBaseGameLayer::resetLevel :105947-105951: the spawn blink + circles (player 2 only in dual)
	stopCameraShake();   // resetLevel :105953
	toggleGlitter(false);   // resetLevel :105838
	_bgEffectDisabled = false;   // resetLevelVariables :107231-107232 zeroes +12028 / +12029
	m_pBG->setPositionX(Director::getInstance()->getVisibleSize().x / 2);
	resetEnterCodes();
	m_bEndAnimation = false;
	_playerLocked = false;
	_flipped = false;
	_flipValue = 0.f;
	_flipDir = 1.f;
	_flipTweening = false;
	_flipRestore = true;
	_isDualMode = false;
	_secondsSinceStart = 0;

	// reset every group's runtime state, iterating the map's real entries (operator[] would create phantom groups);
	// also clear _color / groupState so a pulse or colour trigger does not persist across a death
	for (auto& [groupId, group] : _groups)
	{
		group.setAlpha(1.f);
		group._color = ax::Color32();
		group.groupState = GroupProperties::GroupState::NOT_CHANGING;
		group._pulseProgress = 0.f;
		group._pulseUseHsv = false;
		// Kill any in-flight pulse envelope on this group (tag scheme in EffectGameObject 1006).
		this->stopActionByTag(1006000 + groupId);
	}

	// drop all in-flight MOVE state (EffectManager move commands / accumulators, the follow-player delta) so moves
	// replay identically each attempt
	_effectManager->reset();
	// GJBaseGameLayer::resetLevelVariables (:462994): resetAllShaders + updateShaderLayer(0)
	_shader.resetAllShaders();
	updateShaderLayer(0.f);
	resetGradientLayers();
	resetArtState();
	_lockDelta = Vec2(0.f, 0.f);
	_lockRawY = 0.f;
	_lockEndPos = _player1 ? _player1->getPosition() : Vec2(0.f, 0.f);
	_camLockDelta = Vec2(0.f, 0.f);
	_camCentreHave = false;

	std::optional<GDRangeNode::BulkRemove> bulkReset;   // (every object in the layer leaves it)
	bulkReset.emplace();
	for (auto obj : this->_pObjects)
	{
		if (!obj)
			continue;
		if (obj->_isTrigger)
		{
			auto trigger = dynamic_cast<EffectGameObject*>(obj);
			trigger->_wasTriggerActivated = false;
		}
		obj->_hasBeenActivatedP1 = false;
		// CheckpointGameObject::resetObject (2.2081 0x4bafc0): an activated platformer checkpoint survives a death; only gv 0146
		// "Disable Checkpoints" (set by resetLevelFromStart 0x3b8d10 for its reset) or the editor turns it off.
		if (obj->coldc()._ckActivated && (_resetFromStart || GameManager::getInstance()->getGameVariable("0146"))) obj->setCheckpointActivated(false);
		obj->_multiTouchTick[0] = obj->_multiTouchTick[1] = -100;
		obj->_hasBeenActivatedP2 = false;
		obj->_effectOpacityMultipler = 1.f;
		obj->_ringPoweredOn = false;   // RingObject::resetObject -> powerOnObject may spawn its circle again
		obj->_shineDone = false;
		obj->_destroyed = false;   // resetObject restores a broken block
		if (obj->_beast) static_cast<GDBeastSprite*>(obj->_beast)->resetAnimation();   // AnimatedGameObject::resetObject
		// ParticleGameObject::updateAnimateOnTrigger (2.2081 0x4a16b0): a particle object is not hidden, it only stops
		// emitting until the Animate trigger (updateParticleSync)
		if (obj->_animOnTrigger) { obj->_animTriggered = false; obj->_animTimeOffset = 0.f; obj->_animHidden = obj->getID() != 2065; }
		if (obj->coldc()._coinCollected)
		{
			obj->cold()._coinCollected = false;
			obj->setVisible(true);
			if (obj->_glowSprite) obj->_glowSprite->setVisible(!obj->_hasNoGlow && !obj->_isHide);
			if (obj->_particle) obj->_particle->resetSystem();
		}
		obj->_enterLatchLeft = obj->_enterLatchRight = -1;
		obj->_enterScaled = false;
		obj->_enterRotOff = 0.f;
		obj->_enterCustomScaled = false;
		// If the player died mid-pop, the ScaleTo action is still running: kill it, drop the
		// suppression flag, and let the per-frame music re-assert take the scale back over.
		if (obj->_ringTriggerScaling)
		{
			obj->stopAllActions();
			obj->_ringTriggerScaling = false;
			obj->setScaleX(obj->getStartScaleX());
			obj->setScaleY(obj->getStartScaleY());
		}
		// Undo any MOVE-trigger displacement so the object returns to its authored start position.
		obj->_startPosOffset = Vec2(0.f, 0.f);
		obj->_offDX = obj->_offDY = 0.0;   // (the double position back on the start too)
		obj->_offSync = Vec2(0.f, 0.f);
		obj->_frozenSecY = -1;
		obj->_trScale = Vec2(1.f, 1.f);
		obj->_rotAcc = Vec2(0.f, 0.f);
		obj->_trRot = 0.f;
		obj->_trRotY = 0.f;
		obj->_areaRotOff = 0.f;   // GameObject::resetObject (:169951): the area accumulators
		obj->_areaRotOffY = 0.f;
		obj->_areaScaleD = Vec2(0.f, 0.f);
		obj->_areaFade = 1.f;
		obj->_areaFadeV = 2.f;
		obj->_pNext = -1.f;   // ParticleGameObject::resetObject (:302774)
		obj->_pFirst = true;
		obj->_prevPosTick = -1;
		obj->_firstPosition = Vec2(0.f, 0.f);
		// Auto-rotation AND Rotate triggers accumulate angle; reset every object to its authored
		// base rotation so each attempt starts identically.
		if (obj->getRotation() != obj->_startRotation)
			obj->restoreStartRotation();
		obj->_unkbool = false;
		// re-enable every group toggled OFF on a previous attempt: toggle triggers re-fire as the player reaches them
		obj->_toggledOn = true;
		obj->_groupDisableCount = 0;   // (every group's enabled bit is set again: resetTriggers22 clears _disabledGroups)
		obj->setActive(false);
		if (obj->getParent() != nullptr)
		{
			// the particle lives in _objectLayer: remove it from there, or the next stream-in adds it a second time
			if (obj->_particle)
				if (auto* pp = obj->_particle->getParent())
				{
					AX_SAFE_RETAIN(obj->_particle);
					pp->removeChild(obj->_particle, false);   // keep the update scheduled (see deactivateObject)
				}
			if (obj->_glowSprite)
			{
				AX_SAFE_RETAIN(obj->_glowSprite);
				if (auto* gp = obj->_glowSprite->getParent())
					gp->removeChild(obj->_glowSprite, true);
				if (GameObject::s_evictGlow) obj->evictGlow();
			}
			AX_SAFE_RETAIN(obj);
			// remove it from the batch node that actually holds it (re-deriving the node: see deactivateObject)
			if (auto* node = obj->getParent())
				node->removeChild(obj, true);
			// flattened detail children are separate batch-node sprites (prepareForBatch): remove them too
			obj->detachFlatChildrenFromNode();
		}
	}

	bulkReset.reset();
	scenetime::mark("reset: objects out of the layer");

	// rebuild the section buckets from the authored start positions (like loadLevel): MOVE triggers re-bucket objects
	// as they travel
	for (auto& sec : _sectionObjects)
		sec.clear();
	// lazy group combinations (BaseGameLayer::LazyCombo): built once (not with 3662 visibility links, whose walks do not
	// take lazy candidates); every member is lazy again and stays out of the sections
	if (!_lazyBuilt && !_visibilityGroups.empty()) _lazyBuilt = true;
	resetLazyCombos();
	for (auto obj : this->_pObjects)
	{
		if (!obj)
			continue;
		// a 3613 UI object was taken out of the sections by addUIObject and stays out (GD never re-files
		// it): keeping _section at -1 also keeps it non-collidable and always streamed via _uiObjects.
		if (obj->_isUIObject || obj->_lazy)
			continue;
		int section = sectionForPos(obj->gdSectionX());
		int idx = section - 1 < 0 ? 0 : section - 1;
		obj->_section = idx;
		while ((int)_sectionObjects.size() <= idx)
			_sectionObjects.push_back({});
		_sectionObjects[idx].push_back(obj);
	}
	_sectionHotDirty.assign(_sectionObjects.size(), 1);   // (object sleeping: every record is re-read)
	wakeAll();

	// GD's resetLevel (2.2081 :403778-404244) has no global action wipe: only the level objects (resetObject) and the
	// players are reset
	for (auto obj : this->_pObjects)
		if (obj) obj->stopAllActions();
	{
		std::function<void(Node*)> stopTree = [&](Node* n) {
			n->stopAllActions();
			for (auto c : n->getChildren())
				stopTree(c);
		};
		if (_player1) stopTree(_player1);
		if (_player2) stopTree(_player2);
	}
	// the layer's own: colour / tween trigger effects (runEffectAction; GD stopAllEffects), camera tweens. The
	// gravity-effect slot callbacks die with them, so the pool counter starts over.
	stopAllActions();
	stopAllEffectActions();
	_gravityEffectActive = 0;
	if (_bottomGround) _bottomGround->stopAllActions();   // tweenBottomGround / tweenCeiling
	if (_ceiling) _ceiling->stopAllActions();

	// Restore the initial colour channels element by element, never by replacing the map: objects cache raw pointers into
	// _colorChannels. The blending sleep shadow is kept (loadDefaultColors records those channels like updateColor).
	for (auto& [channelId, color] : _colorChannels)
	{
		auto it = _originalColors.find(channelId);
		if (it != _originalColors.end())
		{
			const bool ob = color._odBlending;
			color = it->second;
			color._odBlending = ob;
		}
	}
	_channelPulses.clear();   // stopAllEffects
	_groupPulses.clear();
	while (!_lingerParticles.empty()) unlingerParticle(_lingerParticles.back());   // (resetObject: resetSystem)

	_prevSection = -1;
	_nextSection = -1;

	// the background and the grounds show the restored colours at once (loadLevelBegin always defines channel 1000)
	if (auto bg = _colorChannels.find(1000); bg != _colorChannels.end())
	{
		m_pBG->setColor(bg->second.shown());
		m_pBG->setOpacity(255);
	}
	for (GroundLayer* ground : {_bottomGround, _ceiling})
		ground->update(0.f);

	// resetLevel (:105770-105779): stopAllEffects + pauseAudio (the song stays loaded), then preResumeGame (2 zero-delta frames,
	// tryResumeAudio after them); none in the replay harness (exact tick timing).
	GameToolbox::stopAllEffects();
	stopAudioVoices(true, true);   // the effects + the Song trigger's extra channels
	_songSpeed = 1.f;
	_songVolTw.on = _songSpTw.on = false;
	// what the last attempt's Song / Song Edit triggers set on channel 0 goes too: their volume, speed, end stop and
	// fade, prepared songs, and the metering of a song file that is not the level's (startMusic replays the level song)
	_musicVolume = 1.f;
	_songStopAt = -1.f;
	_songStopFade = 0.f;
	_songStopping = false;
	_musicFadeSeconds = 2.f;
	_preparedSongs.clear();
	if (_songAudioID != -1) AudioEngine::setPitch(_songAudioID, 1.f);
	if (_songAudioPath != getLevel()->getAudioPath())
	{
		_useMetering = getLevel()->_songID != 0 || getLevel()->_officialSongID >= 20;
		_audioEnvBuilt = false;
	}
	// only outside practice or with Practice Music Sync is the song paused (2.2081 :403823-403850); in a platformer
	// level only the effect channels are (:403836-403849): the song plays on through the respawn
	const bool practiceMusic = _isPracticeMode && !_practiceMusicSync;
	const bool platformerReset = m_platformerMode;
	if (_songAudioID != -1 && !practiceMusic && !platformerReset) AudioEngine::pause(_songAudioID);
	if (!platformerReset) _musicRunning = false;
	if (_gameStarted && !_replay.active)
	{
		_resumeTimer = 2;
		_resumeAudioPending = true;
	}
	// resetLevel :105997 / 2.2081 :404092: the music only restarts once the game has started, and not onto a checkpoint (loadAudioState).
	// :404150-404158: a platformer level is not started again here (+0x3258 m_started goes off, see the end).
	const bool wasStarted = _gameStarted || _platformerStartPending;
	if (!platformerReset)
	{
		if (_gameStarted && !ckpt && !_activeStartPos) startMusic();   // (from a start position: after its fast-forward, below)
	}
	else
		_gameStarted = false;

	// AudioEffectsLayer::resetAudioVars (:329531, from resetLevel :105891): the FULL table back and
	// time 0 - no song-offset skip, and the scale / goingDown / running tween are left alone.
	_audioFxIdx = 0;
	_audioFxTime = 0.f;
	// metering: the song restarts at its offset; the detector state carries over (never reset in GD)

	_bandActive = false;
	_groundFactor = 0.f;
	_gfActive = _camTweenActive = false;
	gdResetCamera();   // GJBaseGameLayer::resetCamera (resetLevel)
	_cb576 = _cb688 = false;
	// resetCamera (:451335-451340): padding 0.5, easing 10, free mode off. (+690 is not in resetCamera;
	// every portal rewrites it before a band is measured, so clearing it on a restart changes nothing.)
	_camPadding = 0.5f;
	_camEasing = 10.f;
	_camTeleportEase = 0.f;
	_freeCameraMode = false;
	_camNoGridSnap = false;
	_cameraInstant = true;   // setupLevelStart: updateDualGround(instant) - no ground/camera tweens
	{
		// GJBaseGameLayer::setupLevelStart (IDA :462751): a platformer level
		// cannot START as a wave or a swing (neither exists in platformer - their portals are ignored too): a cube
		PlayerGamemode startMode = _levelSettings.gamemode;
		if (_levelSettings.platformer && (startMode == PlayerGamemodeWave || startMode == PlayerGamemodeSwing))
			startMode = PlayerGamemodeCube;
		changeGameMode(_player1, _player1, startMode);
		changeGameMode(_player1, _player2, startMode);
	}
	_cameraInstant = false;
	_player1->toggleMini(_levelSettings.mini);
	_player2->toggleMini(_levelSettings.mini);
	// setupLevelStart (:462741): the level-start size is set instantly (togglePlayerScale's setScale
	// branch, :150472), never the portal's 0.5 s elastic shrink
	for (PlayerObject* p : {_player1, _player2})
	{
		p->stopActionByTag(PlayerObject::kMiniScaleTag);
		p->setScaleX(p->_vehicleSize);
		p->setScaleY(p->_vehicleSize);   // updatePlayerScale (:147988): always positive; the gravity flip lives on the art layer
		p->updatePlayerArt();
	}
	// resetLevelVariables (IDA :462939): m_disablePlayerSqueeze = !(setting || platformer)
	_player1->_disablePlayerSqueeze = _player2->_disablePlayerSqueeze = !(_levelSettings.playerSqueeze || _levelSettings.platformer);
	// resetPlayer (IDA :425077): player +2072 = kA45 ^ 1 (updateMove's brake once the input is let go of)
	_player1->_decreaseBoostSlide = _player2->_decreaseBoostSlide = !_levelSettings.decreaseBoostSlide;
	// (:462937-462966) layer +1547 = kA40, forced on for a platformer level or the official (level type 1) level 22
	// - Dash's own string has kA40 0 - and the players get +2497 = !that, +1169 = kA32, +1170 = kA42
	{
		const bool en22 = _levelSettings.enable22Changes || _levelSettings.platformer ||
						  (_level && _level->_levelType == 1 && _level->_levelID == 22);
		_enable22 = en22;
		_platformerLevel = _levelSettings.platformer;
		for (PlayerObject* p : {_player1, _player2})
		{
			p->_enable22Changes = en22;
			p->_fixGravityBug = _levelSettings.fixGravityBug;
			p->_fixRobotJump = _levelSettings.fixRobotJump;
			p->_reverseSync = _levelSettings.reverseSync;
			p->_enableImpulseFix = _levelSettings.enableImpulseFix;   // resetLevelVariables (2.2081 0x23b444)
		}
	}
	changePlayerSpeed(_levelSettings.speed);
	// PlayLayer::resetLevel (IDA :105962, fresh start): checkSpawnObjects with the player at its start, BEFORE updateCamera(0) and
	// tick 1: every trigger left of the start fires in the reset. The checkpoint base is recorded once here.
	if (!ckpt && !ckptBaseValid()) captureCheckpointBase();
	if (!ckpt && !_activeStartPos) firePositionTriggers(0.f);   // (a start position fast-forwards instead)
	// PlayLayer::updateAttempts (2.2081 0x3b9ba0) runs AFTER checkSpawnObjects (:404124 vs :404088): the reset-time
	// triggers read the PREVIOUS attempt count (getItemValue mode 5 = 0 on the first attempt)
	updateAttempts();
	m_obCamPos = Vec2(15.f, 0.f);
	_cf[257] = m_obCamPos.x; _cf[258] = m_obCamPos.y;   // +1028 (last camera) for the first velocity
	stepCamera(0.f);   // PlayLayer::resetLevel -> updateCamera(0): snap
	_lastRenderedCamX = m_obCamPos.x;
	_lastRenderedCamY = m_obCamPos.y;
	// createBackground (:418042) puts the BG at (0,0), anchor (0,0), moved only by updateCameraBGArt (-0.1 x the camera
	// delta); _bgScreenPos is that position, turned into our centred sprite's by updateCamera
	_bgScreenPos = ax::Vec2(0.f, 0.f);
	_bottomGround->setGroundX(0.f);   // ground tiles restart at node x 0 (createGroundLayer)
	_ceiling->setGroundX(0.f);
	_isDualMode = false;
	_hasDualPortal = false;
	if (_levelSettings.dual && !_activeStartPos)
	{
		_cameraInstant = true;
		toggleDualMode(true, nullptr, _player1, true);   // setupLevelStart: dual from the start, no effects
		_cameraInstant = false;
	}
	_prevMaxPortalY = gdMaxPortalY();
	if (ckpt)
	{
		loadFromCheckpoint(ckpt);
		spawnCheckpointRespawn(ckpt);   // :404092-404110 (key 448)
		gameEvent(64);   // resetLevel :404057 (respawned at a checkpoint)
	}
	else if (spCkpt)
	{
		loadFromCheckpoint(spCkpt);
		_startPosSongTime = _startPosCheckpoints[_activeStartPos->_uniqueID].second;
	}
	else if (spFresh)
		loadStartPosObject();
	if (_activeStartPos && !ckpt)
	{
		stepCamera(0.f);   // (the camera snaps onto the start position)
		_lastRenderedCamX = m_obCamPos.x;
		_lastRenderedCamY = m_obCamPos.y;
		if (_gameStarted) startMusic();
	}
	// GD's resetLevel camera snap is a full updateCamera(0): apply the snapped camera to the layer
	// offset / ground / BG now, so the frame drawn right after the reset never shows a stale view
	updateCamera(0.f);
	// updateAttempts (:92458) runs after the camera snap: camera + (W/2 + 50, H/2 + 85); attempt 1 sits at W/2
	// (setupHasCompleted :106455)
	if (_attemptLabel)
	{
		auto ws = Director::getInstance()->getVisibleSize();
		_attemptLabel->setPosition(m_obCamPos.x + ws.width * 0.5f + (_attempts > 1 ? 50.f : 0.f), m_obCamPos.y + ws.height * 0.5f + 85.f);
	}
	// :105947-105951: the spawn blink + circles on a respawn (both players in dual)
	if (!_freshStart && !_isEditor)   // (PlayLayer::resetLevel's: LevelEditorLayer::onPlaytest 0x3fe7e0 has none)
	{
		_player1->playSpawnEffect();
		if (_isDualMode) _player2->playSpawnEffect();
	}
	// 2.2081 :404217-404235: a platformer level that was running starts again 0.2 s after the respawn (startGameDelayed:
	// +0x3258 = 1, startMusic - the song from its start), or at once onto a checkpoint (the song plays on)
	if (platformerReset && wasStarted)
	{
		if (!ckpt)
		{
			stopActionByTag(kPlatformerStartTag);
			auto* a = ax::Sequence::create(ax::DelayTime::create(0.2f), ax::CallFunc::create([this] {
				_platformerStartPending = false;
				_gameStarted = true;
				startMusic();
			}), nullptr);
			a->setTag(kPlatformerStartTag);
			runAction(a);
			_platformerStartPending = true;
		}
		else
		{
			_platformerStartPending = false;
			_gameStarted = true;
		}
	}
	_resetFromStart = false;   // resetLevel :106010
	toggleDebugDraw();   // resetLevel (2.2081 :403862-403866): the death's hitboxes go again
	dtResetLevel(false);   // 2.2091 resetLevel (0x711020, after updateCamera): session, start %, held buttons
	scheduleUpdate();
}

// PlayLayer::startMusic (:105384): the song from its offset (prepareMusic positions it, startMusic fades in, kA15).
// A song kept from the last attempt is seeked in place, else created at the offset (setCurrentTime fails mid-load).
void PlayLayer::startMusic()
{
	// 2.2091 PlayLayer::startMusic (Android 0x710ddc): from a start position the music's first start also takes the start
	// position's checkpoint (+0x37a0), which every later respawn there loads instead of fast-forwarding again
	if (_activeStartPos && !_startPosCheckpoints.contains(_activeStartPos->_uniqueID) && !_player1->isDead())
		_startPosCheckpoints[_activeStartPos->_uniqueID] = {createCheckpoint(), _startPosSongTime};
	// prepareMusic (2.2081 0x3ba8e0): the level song is loaded only outside practice mode or with Practice Music Sync
	if (_isPracticeMode && !_practiceMusicSync) return;
	// LevelEditorLayer::onPlaytest 0x3fe7e0: gv 0002 "Playtest Music" (the editor's own music button plays anyway)
	if (_isEditor && !_editorMusicForced && !GameManager::getInstance()->getGameVariable("0002")) return;
	if (_useMetering) buildAudioEnvelope();
	const std::string song = getLevel()->getAudioPath();
	// start offset + an active Jukebox NONG's start offset + FMODAudioEngine's m_musicOffset (2.209 0x64340: +0x26c,
	// the Settings "Offset" in ms); from a start position the song starts where the fast-forward ended
	const float spTime = _activeStartPos ? _startPosSongTime : _editorSongStart;
	const float offset = _levelSettings.songOffset + spTime + (float)jukebox::startOffsetMsForSong(song) / 1000.f +
						 (float)GameManager::getInstance()->_musicOffset / 1000.f;
	bool ready = false;
	// channel 0 still holding a Song trigger's file: the attempt starts the level's own song again, not the triggered
	// one
	if (_songAudioID != -1 && _songAudioPath != song)
	{
		AudioEngine::stop(_songAudioID);
		_songAudioID = -1;
	}
	if (_songAudioID != -1)
	{
		const auto st = AudioEngine::getState(_songAudioID);
		if (st == AudioEngine::AudioState::PAUSED || st == AudioEngine::AudioState::PLAYING)
		{
			AudioEngine::pause(_songAudioID);
			ready = AudioEngine::setCurrentTime(_songAudioID, offset);   // false: still loading / not seekable
		}
		if (!ready)
		{
			AudioEngine::stop(_songAudioID);
			_songAudioID = -1;
		}
	}
	if (_songAudioID == -1 && !song.empty())
	{
		// (prepareMusic 0x3ba8e0: FMODAudioEngine::loadMusic(..., loop = +0x309e) - a platformer level's song loops)
		_songAudioID = GameToolbox::playMusic(song, m_platformerMode, kLevelMusicGain, offset);
		if (_songAudioID == AudioEngine::INVALID_AUDIO_ID) _songAudioID = -1;
		if (_songAudioID != -1 && _editorMusicSpeed != 1.f) AudioEngine::setPitch(_songAudioID, songPitch());
		_songAudioPath = song;
	}
	_songClock = offset;
	_musicFade = 1.f;
	_musicFadeDir = 0;
	// :105404-105410: songOffset <= 0 and kA15 "Fade In" -> fadeInMusic(2.0)
	if (_songAudioID != -1 && _levelSettings.songOffset <= 0.f && spTime <= 0.f && _levelSettings.fadeIn)
		startMusicFade(+1);
	applyMusicVolume();
	// the song runs from now (first start) or when the 2 resume frames are over (respawn: update resumes it)
	if (_songAudioID != -1)
	{
		if (_resumeTimer <= 0) AudioEngine::resume(_songAudioID);
		else AudioEngine::pause(_songAudioID);
	}
	_songResumePending = _songAudioID != -1 && _resumeTimer > 0;
	_musicRunning = _songAudioID != -1 && !_songResumePending;
}

// FMODAudioEngine::fadeInMusic / fadeOutMusic(2.0): a linear volume ramp of the song over 2 s
void PlayLayer::startMusicFade(int dir)
{
	_musicFadeDir = dir;
	_musicFadeSeconds = 2.f;
	_musicFade = dir > 0 ? 0.f : 1.f;
	applyMusicVolume();
}

void PlayLayer::stepMusicFade(float realDt)
{
	if (_musicFadeDir == 0) return;
	_musicFade += (float)_musicFadeDir * realDt / (_musicFadeSeconds > 0.f ? _musicFadeSeconds : 2.f);
	if (_musicFade >= 1.f) { _musicFade = 1.f; _musicFadeDir = 0; }
	else if (_musicFade <= 0.f) { _musicFade = 0.f; _musicFadeDir = 0; }
	applyMusicVolume();
}

void PlayLayer::applyMusicVolume()
{
	if (_songAudioID != -1)
		AudioEngine::setVolume(_songAudioID,
							   kLevelMusicGain * _musicVolume * GameManager::getInstance()->_bgVolume * _musicFade);
}

// ==================================== GD 2.2 song / sfx triggers ====================================
// FMODAudioEngine::pitchForIdx (2.2081 win 0x569e0): semitones -> frequency ratio 2^(i/12), -12..12, else 1.
static float gdPitchForIdx(int i)
{
	if (i == 0 || i < -12 || i > 12) return 1.f;
	return std::pow(2.f, (float)i / 12.f);
}

// A cut of [startMs, endMs) of a sound file as a 16-bit WAV (cached in the temp dir), so a looping SFX / song segment
// loops sample-exactly like FMOD's setLoopPoints (a 12 ms loop is a tone). Empty on failure.
std::string PlayLayer::sfxSegmentFile(const std::string& path, int startMs, int endMs)
{
	static std::unordered_map<std::string, std::string> cache;
	const std::string key = fmt::format("{}|{}|{}", path, startMs, endMs);
	if (auto it = cache.find(key); it != cache.end()) return it->second;
	std::string out;
	AudioDecoder* dec = AudioDecoderManager::createDecoder(path);
	if (dec && dec->open(path))
	{
		const uint32_t rate = dec->getSampleRate(), ch = dec->getChannelCount();
		const AUDIO_SOURCE_FORMAT fmtSrc = dec->getSourceFormat();
		const uint32_t total = dec->getTotalFrames();
		uint32_t f0 = startMs > 0 ? (uint32_t)((uint64_t)startMs * rate / 1000) : 0;
		uint32_t f1 = endMs > 0 ? (uint32_t)((uint64_t)endMs * rate / 1000) : total;
		if (total > 0) f1 = std::min(f1, total);
		if (rate && ch && f1 > f0 && (fmtSrc == AUDIO_SOURCE_FORMAT::PCM_16 || fmtSrc == AUDIO_SOURCE_FORMAT::PCM_FLT32))
		{
			const uint32_t n = f1 - f0;
			std::vector<char> raw(dec->framesToBytes(n));
			const bool ok = f0 == 0 || dec->seek(f0);
			const uint32_t got = ok ? dec->readFixedFrames(n, raw.data()) : 0;
			if (got > 0)
			{
				std::vector<int16_t> pcm((size_t)got * ch);
				if (fmtSrc == AUDIO_SOURCE_FORMAT::PCM_16)
					memcpy(pcm.data(), raw.data(), pcm.size() * 2);
				else
				{
					const float* fl = reinterpret_cast<const float*>(raw.data());
					for (size_t i = 0; i < pcm.size(); i++)
						pcm[i] = (int16_t)std::clamp((int)std::lround(fl[i] * 32767.f), -32768, 32767);
				}
				std::error_code ec;
				const auto dir = std::filesystem::temp_directory_path(ec) / "opendash_sfx";
				std::filesystem::create_directories(dir, ec);
				const auto file = dir / fmt::format("{:016x}.wav", std::hash<std::string>{}(key));
				std::ofstream f(file, std::ios::binary);
				auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
				auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
				const uint32_t bytes = (uint32_t)(pcm.size() * 2);
				f.write("RIFF", 4); u32(36 + bytes); f.write("WAVE", 4);
				f.write("fmt ", 4); u32(16); u16(1); u16((uint16_t)ch); u32(rate); u32(rate * ch * 2); u16((uint16_t)(ch * 2)); u16(16);
				f.write("data", 4); u32(bytes);
				f.write(reinterpret_cast<const char*>(pcm.data()), bytes);
				if (f.good()) out = file.string();
			}
		}
		dec->close();
	}
	if (dec) AudioDecoderManager::destroyDecoder(dec);
	cache[key] = out;
	return out;
}

// FMODAudioEngine::playEffectAdvanced (0x56f30) / startMusic (0x5a620): speed = setPitch(pitchForIdx(404)), volume capped at 2, start = setPosition(408 ms).
// Non-looping stops (end - start) / speed s later with fades 409 / 411 ms; looping uses setLoopPoints(start, end) (fade in only).
PlayLayer::AudioVoice* PlayLayer::startAudioVoice(const std::string& path, bool music, float speed, float volume, int startMs,
												  int endMs, int fadeInMs, int fadeOutMs, bool loop)
{
	if (endMs > 0 && endMs <= startMs) return nullptr;
	AudioVoice v;
	v.music = music;
	v.speed = speed > 0.f ? speed : 1.f;
	v.vol = std::min(volume, 2.f);
	v.fadeIn = fadeInMs > 0 ? fadeInMs * 0.001f : 0.f;
	std::string file = path;
	float startSec = startMs > 0 ? startMs * 0.001f : 0.f;
	if (loop && (startMs > 0 || endMs > 0))
	{
		const std::string seg = sfxSegmentFile(path, startMs, endMs);
		if (!seg.empty()) { file = seg; startSec = 0.f; }
	}
	else if (!loop)
	{
		if (endMs > 0)
			v.length = (endMs - startMs) * 0.001f / v.speed;
		v.fadeOut = fadeOutMs > 0 ? fadeOutMs * 0.001f : 0.f;
		if (v.fadeOut > 0.f && v.length < 0.f) v.length = -2.f;   // to the file end: known once the file is loaded
		if (!music && endMs > 0)
		{
			// a short SFX cut ends exactly (per-frame polling would overrun it by up to a frame)
			const std::string seg = sfxSegmentFile(path, startMs, endMs);
			if (!seg.empty()) { file = seg; startSec = 0.f; }
		}
	}
	ax::AudioPlayerSettings st;
	st.loop = loop;
	st.volume = 0.f;
	st.time = startSec;
	v.audioId = AudioEngine::play2d(file, st);
	if (v.audioId == AudioEngine::INVALID_AUDIO_ID) return nullptr;
	if (!music) GameToolbox::effectIds().push_back(v.audioId);
	AudioEngine::setPitch(v.audioId, v.speed);
	_audioVoices.push_back(v);
	stepAudioVoices(0.f);
	return _audioVoices.empty() ? nullptr : &_audioVoices.back();
}

void PlayLayer::stepAudioVoices(float realDt)
{
	auto stepTween = [realDt](AudioTween& tw, float& val) {
		if (!tw.on) return;
		tw.t += realDt;
		const float k = tw.dur > 0.f ? std::clamp(tw.t / tw.dur, 0.f, 1.f) : 1.f;
		val = (tw.to - tw.from) * k + tw.from;
		if (k >= 1.f) tw.on = false;
	};
	auto* gm = GameManager::getInstance();
	for (size_t i = 0; i < _audioVoices.size();)
	{
		AudioVoice& v = _audioVoices[i];
		if (AudioEngine::getState(v.audioId) == AudioEngine::AudioState::ERROR)   // finished / stopped
		{
			_audioVoices.erase(_audioVoices.begin() + i);
			continue;
		}
		if (AudioEngine::getState(v.audioId) == AudioEngine::AudioState::PAUSED)   // the music is paused (death)
		{
			i++;
			continue;
		}
		v.age += realDt;
		stepTween(v.volTw, v.vol);
		stepTween(v.spTw, v.speed);
		if (v.length == -2.f)
		{
			const float d = AudioEngine::getDuration(v.audioId);
			if (d > 0.f) v.length = (d - AudioEngine::getCurrentTime(v.audioId)) / v.speed + v.age;
		}
		if (v.length >= 0.f && v.age >= v.length)
		{
			AudioEngine::stop(v.audioId);
			_audioVoices.erase(_audioVoices.begin() + i);
			continue;
		}
		float env = 1.f;
		if (v.fadeIn > 0.f) env *= std::clamp(v.age / v.fadeIn, 0.f, 1.f);
		if (v.fadeOut > 0.f && v.length >= 0.f) env *= std::clamp((v.length - v.age) / v.fadeOut, 0.f, 1.f);
		const float slider = v.music ? kLevelMusicGain * gm->_bgVolume : gm->_sfxVolume;
		AudioEngine::setVolume(v.audioId, v.vol * env * slider);
		AudioEngine::setPitch(v.audioId, v.speed);
		i++;
	}
	// channel 0 (the level song): its updateChannel tweens
	const float oldVol = _musicVolume, oldSp = _songSpeed;
	stepTween(_songVolTw, _musicVolume);
	stepTween(_songSpTw, _songSpeed);
	if (_musicVolume != oldVol) applyMusicVolume();
	if (_songSpeed != oldSp && _songAudioID != -1) AudioEngine::setPitch(_songAudioID, songPitch());
}

void PlayLayer::stopAudioVoices(bool music, bool effects)
{
	for (size_t i = 0; i < _audioVoices.size();)
	{
		if (_audioVoices[i].music ? music : effects)
		{
			AudioEngine::stop(_audioVoices[i].audioId);
			_audioVoices.erase(_audioVoices.begin() + i);
		}
		else
			i++;
	}
}

// GJBaseGameLayer::applySFXEditTrigger (0x242130): key 417 (+0x7b8) / 414 (+0x787) stop; 419 (+0x7ba) tweens speed to pitchForIdx(404),
// 418 (+0x7b9) volume to 406 (0 when absent, as customObjectSetup reads it) over key 10 s; duration <= 0 sets at once.
void PlayLayer::applySFXEdit(AudioVoice* v, bool mainSong, EffectGameObject* t)
{
	const float dur = t->pF(10);
	auto tween = [dur](AudioTween& tw, float cur, float to, float& val) {
		if (dur <= 0.f) { tw.on = false; val = to; return; }
		tw = {cur, to, 0.f, dur, true};
	};
	if (t->pB(417) || t->pB(414))
	{
		if (mainSong)
		{
			if (_songAudioID != -1) AudioEngine::stop(_songAudioID);
			_songAudioID = -1;
			_musicRunning = false;
			_songResumePending = false;
		}
		else if (v)
		{
			AudioEngine::stop(v->audioId);
			v->length = 0.f;   // removed on the next step
		}
		return;
	}
	if (t->pB(419))
	{
		const float to = gdPitchForIdx(t->pI(404));
		if (mainSong) tween(_songSpTw, _songSpeed, to, _songSpeed);
		else if (v) tween(v->spTw, v->speed, to, v->speed);
	}
	if (t->pB(418))
	{
		const float to = t->pF(406);
		if (mainSong) tween(_songVolTw, _musicVolume, to, _musicVolume);
		else if (v) tween(v->volTw, v->vol, to, v->vol);
	}
	if (mainSong)
	{
		applyMusicVolume();
		if (_songAudioID != -1) AudioEngine::setPitch(_songAudioID, songPitch());
	}
}

// GJBaseGameLayer::activateSongTrigger (0x2415c0) -> FMODAudioEngine::queueStartMusic / startMusic on channel key 432. Keys: 392 id,
// 404 speed, 406 vol, 408-411 start/end/fades, 413 loop, 399 prep, 400 play prepared. Channel 0 is the level song; others are separate voices.
void PlayLayer::songTrigger(EffectGameObject* t)
{
	const int channel = t->pI(432);
	if (t->pB(400))
	{
		auto it = _preparedSongs.find(channel);
		if (it == _preparedSongs.end()) return;
		EffectGameObject* prep = it->second;
		_preparedSongs.erase(it);
		if (prep && prep != t) { _playingPrepared = true; songTrigger(prep); _playingPrepared = false; }
		return;
	}
	if (t->pB(399) && !_playingPrepared)
	{
		_preparedSongs[channel] = t;
		return;
	}
	const int songID = t->pI(392);
	if (songID <= 0) return;
	const std::string path = MusicDownloadManager::getInstance()->existingSongPath(songID);
	if (path.empty()) return;   // real GD downloads the song first, then plays it
	const int startMs = t->pI(408), endMs = t->pI(410), fadeInMs = t->pI(409), fadeOutMs = t->pI(411);
	const bool timed = startMs > 0 || endMs > 0 || fadeInMs > 0 || fadeOutMs > 0;
	const bool loop = timed ? t->pB(413) : true;
	const float speed = gdPitchForIdx(t->pI(404));
	const float volume = t->pF(406);
	if (channel != 0)
	{
		for (size_t i = 0; i < _audioVoices.size(); i++)
			if (_audioVoices[i].music && _audioVoices[i].channel == channel)
			{
				AudioEngine::stop(_audioVoices[i].audioId);
				_audioVoices.erase(_audioVoices.begin() + i);
				break;
			}
		if (AudioVoice* v = startAudioVoice(path, true, speed, volume, startMs, endMs, fadeInMs, fadeOutMs, loop))
			v->channel = channel;
		return;
	}
	if (_songAudioID != -1)
	{
		AudioEngine::stop(_songAudioID);
		_songAudioID = -1;
	}
	_musicVolume = std::min(volume, 2.f);
	_songVolTw.on = _songSpTw.on = false;
	_songSpeed = speed;
	const float start = startMs > 0 ? startMs * 0.001f : 0.f;
	_songAudioID = GameToolbox::playMusic(path, loop, kLevelMusicGain * _musicVolume, start);
	if (_songAudioID == AudioEngine::INVALID_AUDIO_ID) _songAudioID = -1;
	_songAudioPath = path;
	if (_songAudioID != -1) AudioEngine::setPitch(_songAudioID, songPitch());
	_songClock = start;
	_songStopAt = (!loop && endMs > 0) ? endMs * 0.001f : -1.f;
	_songStopFade = fadeOutMs > 0 ? fadeOutMs * 0.001f : 0.f;
	_songStopping = false;
	// the authored fades are in ms; GD's own music fades (startMusic / level end) stay 2 s
	_musicFadeDir = 0;
	_musicFade = 1.f;
	if (fadeInMs > 0) { _musicFadeSeconds = fadeInMs * 0.001f; startMusicFade(+1); }
	else applyMusicVolume();
	_songResumePending = false;
	_musicRunning = _songAudioID != -1;
	// the song changed: the metering envelope belongs to the old file
	_audioEnvBuilt = false;
	_useMetering = songID != 0 || (getLevel() && getLevel()->_officialSongID >= 20);
}

// GJBaseGameLayer::activateSongEditTrigger (0x241940): applySFXEditTrigger on the music channel key 432
void PlayLayer::songEditTrigger(EffectGameObject* t)
{
	const int channel = t->pI(432);
	if (channel == 0)
	{
		applySFXEdit(nullptr, true, t);
		return;
	}
	for (AudioVoice& v : _audioVoices)
		if (v.music && v.channel == channel)
			applySFXEdit(&v, false, t);
}

// GJBaseGameLayer::activateSFXTrigger (0x241c50) -> GameManager::playSFXTrigger (0x17bcc0) -> playEffectAdvanced; voice kept under the
// unique id (+0x768 map). Not modelled: 405 pitch-shift DSP, 407/502 reverb, 412 FFT, 434 min interval, 51 proximity.
void PlayLayer::playSFX(EffectGameObject* t)
{
	const int sfxID = t->pI(392);
	if (sfxID <= 0) return;
	const std::string path = MusicDownloadManager::getInstance()->existingSFXPath(sfxID);
	if (path.empty()) MusicDownloadManager::getInstance()->downloadSFX(sfxID);   // (GD: download, then play)
	auto rnd = [] { return (float)GameToolbox::crand() / 32767.f; };   // MSVC rand(), consumed in GD's order
	const int sIdx = t->pI(404);
	float speed = gdPitchForIdx(sIdx);
	float volume = t->pF(406);
	const bool steps = t->pB(599);
	if (const int var = t->pI(596); var > 0)
	{
		if (!steps)
		{
			const float lo = gdPitchForIdx(sIdx - var), hi = gdPitchForIdx(sIdx + var);
			speed = rnd() * (hi - lo) + lo;
		}
		else
		{
			const float r = rnd();
			speed = gdPitchForIdx((int)(std::round((r + r - 1.f) * (float)var) + (float)sIdx));
		}
	}
	if (t->pI(597) > 0)   // the pitch variance: drawn (RNG order) but the pitch DSP is not modelled
		(void)rnd();
	if (const float var = t->pF(598); var > 0.f)
	{
		float r = rnd();
		if (std::min((r + r - 1.f) * var + volume, 2.f) >= 0.f)
		{
			r = rnd();
			volume = std::min((r + r - 1.f) * var + volume, 2.f);
		}
		else
			volume = 0.f;
	}
	if (path.empty()) return;   // not in this build's library (GD downloads it on demand)
	const bool loop = t->pB(413);
	if (GameManager::getInstance()->_sfxVolume <= 0.f && !loop) return;   // playEffectAdvanced: effect volume 0 plays nothing
	int uniqueId = 0;
	if (t->pB(415)) uniqueId = t->pI(416) >= 1 ? t->pI(416) : -t->_uniqueID;
	if (uniqueId != 0)
	{
		auto it = std::find_if(_audioVoices.begin(), _audioVoices.end(), [&](const AudioVoice& v) { return !v.music && v.uniqueId == uniqueId; });
		if (it != _audioVoices.end())
		{
			if (!t->pB(420)) return;   // already playing, no override
			AudioEngine::stop(it->audioId);
			_audioVoices.erase(it);
		}
	}
	AudioVoice* v = startAudioVoice(path, false, speed, volume, t->pI(408), t->pI(410), t->pI(409), t->pI(411), loop);
	if (!v) return;
	v->trigUid = t->_uniqueID;
	v->uniqueId = uniqueId;
	v->group = t->pI(455);
}

// GJBaseGameLayer::activateSFXEditTrigger (0x241e50): edit the channels started by every SFX trigger (3602) in
// group key 457, the channels of sfx group key 455, and the channel with unique id key 416.
void PlayLayer::sfxEditTrigger(EffectGameObject* t)
{
	if (const int g = t->pI(457); g > 0)
	{
		auto it = _groups.find(std::clamp(g, 0, 9999));
		if (it != _groups.end())
		{
			std::set<int> uids;
			for (GameObject* o : it->second._objects)
				if (o && o->getID() == 3602) uids.insert(o->_uniqueID);
			for (AudioVoice& v : _audioVoices)
				if (!v.music && uids.count(v.trigUid)) applySFXEdit(&v, false, t);
		}
	}
	if (const int sg = t->pI(455); sg > 0)
		for (AudioVoice& v : _audioVoices)
			if (!v.music && v.group == sg) applySFXEdit(&v, false, t);
	if (const int u = t->pI(416); u > 0)
		for (AudioVoice& v : _audioVoices)
			if (!v.music && v.uniqueId == u) applySFXEdit(&v, false, t);
}

// The Song trigger's segment end: GD stops the channel at key 410's time (after key 411's fade).
void PlayLayer::stepSongSegment(float realDt)
{
	(void)realDt;
	if (_songStopAt < 0.f || _songAudioID == -1) return;
	// the engine's own position (the metering clock only runs on levels that drive the beat pulse)
	const float played = AudioEngine::getCurrentTime(_songAudioID);
	if (played <= 0.f && _songClock <= 0.f) return;
	if ((played > 0.f ? played : _songClock) < _songStopAt) return;
	if (!_songStopping && _songStopFade > 0.f)
	{
		_songStopping = true;
		_musicFadeSeconds = _songStopFade;
		startMusicFade(-1);
		return;
	}
	if (_songStopping && _musicFade > 0.f) return;   // still fading
	AudioEngine::stop(_songAudioID);
	_songAudioID = -1;
	_songStopAt = -1.f;
	_musicRunning = false;
}

// PlayLayer::resetLevelFromStart (2.2081 0x3b8d10): every checkpoint goes and the music stops (FMOD channel 0 / the
// queued song lists), then the reset from the very start (+0x3231)
void PlayLayer::resetLevelFromStart()
{
	removeAllCheckpoints();
	removePendingCheckpoint();
	stopPracticeMusic();   // (FMOD's music channel holds the practice music in practice mode)
	_resetFromStart = true;   // :107431
	resetLevel();
}

void PlayLayer::renderRect(ax::Rect rect, ax::Color32 col)
{
	dn->drawRect({rect.getMinX(), rect.getMinY()}, {rect.getMaxX(), rect.getMaxY()}, Color(col));
	dn->drawSolidRect({rect.getMinX(), rect.getMinY()}, {rect.getMaxX(), rect.getMaxY()},
					  Color(Color32(col.r, col.g, col.b, 100)));
}

void PlayLayer::onEnter()
{
	Layer::onEnter();
	auto* events = Director::getInstance()->getEventDispatcher();

	// the keyboard (GD: CCKeyboardDispatcher -> UILayer::keyDown / keyUp) comes in through this layer's own listener
	auto* keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](ax::KeyboardEvent* e) { onKeyPressed(e->getKeyCode(), e); };
	keys->onKeyReleased = [this](ax::KeyboardEvent* e) { onKeyReleased(e->getKeyCode(), e); };
	events->addEventListenerWithSceneGraphPriority(keys, this);

	// AppDelegate::applicationWillResignActive / DidEnterBackground -> pauseGame (:77201-77225): losing focus pauses (unfocused = true);
	// the unattended replay harness never pauses.
	auto unfocus = ax::EventListenerCustom::create(ax::RenderViewCore::EVENT_WINDOW_UNFOCUSED, [this](ax::EventCustom*) {
		if (!_replay.active)
			pauseGame(true);
	});
	events->addEventListenerWithSceneGraphPriority(unfocus, this);

	if (_showDebugImgui) showDebugWindow(true);
}

// OpenDash's debug window (F in a level; not in GD): its ImGui loop exists only while it is shown, as an idle loop still
// costs a pass every frame
void PlayLayer::showDebugWindow(bool show)
{
#if SHOW_IMGUI == true
	auto* imgui = ImGuiPresenter::getInstance();
	if (show)
		imgui->addRenderLoop("#playlayer", [this]() { drawDebugWindow(); }, Director::getInstance()->getRunningScene());
	else
		imgui->removeRenderLoop("#playlayer");
#else
	(void)show;
#endif
}

void PlayLayer::drawDebugWindow()
{
	if (!_showDebugImgui) return;
	ImGui::SetNextWindowSize({300.f, 0.f}, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Level"))
	{
		const float rate = ImGui::GetIO().Framerate;
		ImGui::Text("%.1f fps  %.2f ms", rate, rate > 0.f ? 1000.f / rate : 0.f);
		ImGui::Text("tick %d  objects %zu  sections %zu", _tickCount, _pObjects.size(), _sectionObjects.size());
		if (_player1)
		{
			ImGui::Text("P1 %.2f, %.2f  vy %.4f", _player1->getPositionX(), _player1->getPositionY(), _player1->getYVel());
			ImGui::Text("mode %d  %s  %s", static_cast<int>(_player1->_currentGamemode), _player1->isOnGround() ? "grounded" : "airborne",
						_player1->isGravityFlipped() ? "flipped" : "upright");
		}
		ImGui::Separator();
		ImGui::Checkbox("Hitboxes", &showDn);
		ImGui::Checkbox("Noclip", &noclip);
		ImGui::Checkbox("Freeze", &m_freezePlayer);
		if (ImGui::Button("Restart")) resetLevel();
		ImGui::SameLine();
		if (ImGui::Button("Quit")) exit();
	}
	ImGui::End();
}

void PlayLayer::onExit()
{
	setGameplayCursor(false);   // onQuit / ~PlayLayer
	if (_appliedWarp != 1.f)
	{
		Director::getInstance()->getScheduler()->setTimeScale(1.f);
		_appliedWarp = 1.f;
	}
	if (_audioEnvThread.joinable()) _audioEnvThread.join();
	if (_hudActions)
	{
		Director::getInstance()->getScheduler()->unscheduleUpdate(_hudActions);
		_hudActions->removeAllActions();
		AX_SAFE_RELEASE_NULL(_hudActions);
	}

	Director::getInstance()->getEventDispatcher()->removeEventListenersForTarget(this);   // (the keyboard, the focus loss)
	showDebugWindow(false);
	LevelPage::replacingScene = false;
	dtFlushCells();   // 2.2091 PlayLayer::onExit (0x6f2fa4)
	Layer::onExit();
}

// Level teardown after exit(), spread over frames under a time budget: 0. the culled (detached) objects, 1. the layer itself
// (once the scene transition lets go, or after 5 s), 2. the objects that were in the layer (extra retain so they outlive it).
namespace
{
struct LevelTeardown
{
	ax::RefPtr<PlayLayer> layer;
	std::vector<GameObject*> objs;
	std::vector<GameObject*> attached;
	size_t next = 0;
	int phase = 0;
	double waited = 0.0;
};
// (never destroyed: closing the app mid-teardown must not free nodes after the Director is gone)
std::deque<LevelTeardown>& s_teardowns = *new std::deque<LevelTeardown>();
const int s_teardownKey = 0;   // (scheduler target)

bool s_teardownFlush = false;   // (flushLevelTeardown: no budget, the layer is not waited for)

void runLevelTeardown(float dt)
{
	using clock = std::chrono::steady_clock;
	// a third of a frame at the frame cap, 1.5..6 ms (unlocked fps: 1.5 ms); 12 ms while the next level is still
	// creating its objects behind its loading frames
	const PlayLayer* next = PlayLayer::getInstance();
	const double budgetMs = s_teardownFlush ? 0.0
		: (next && next->_loadingObjects) ? 12.0
		: std::clamp(Director::getInstance()->getAnimationInterval() * 1000.0 / 3.0, 1.5, 6.0);
	const auto start = clock::now();
	auto overBudget = [&](size_t done) {
		return budgetMs > 0.0 && (done & 31) == 31 &&
			   std::chrono::duration<double, std::milli>(clock::now() - start).count() >= budgetMs;
	};
	size_t done = 0;
	while (!s_teardowns.empty())
	{
		LevelTeardown& t = s_teardowns.front();
		if (t.phase == 0)
		{
			for (; t.next < t.objs.size(); t.next++)
			{
				if (overBudget(done++)) return;
				GameObject* obj = t.objs[t.next];
				if (!obj) continue;
				if (obj->getParent())
				{
					obj->retain();
					t.attached.push_back(obj);
					continue;
				}
				// only the culled (detached) particle / glow carry our extra retain; a LINGERING particle
				// (deactivateObject) is owned by the layer alone
				if (obj->_particle && !obj->_particle->getParent())
				{
					obj->_particle->onExit();
					AX_SAFE_RELEASE_NULL(obj->_particle);
				}
				if (obj->_glowSprite && !obj->_glowSprite->getParent())
				{
					obj->_glowSprite->onExit();
					AX_SAFE_RELEASE_NULL(obj->_glowSprite);
				}
				obj->unscheduleAllCallbacks();
				obj->onExit();
				obj->setActive(false);
				obj->release();
			}
			std::vector<GameObject*>().swap(t.objs);
			t.next = 0;
			t.phase = 1;
			scenetime::mark("teardown: culled objects freed");
		}
		if (t.phase == 1)
		{
			t.waited += dt;
			if (t.layer->getReferenceCount() > 1 && t.waited < 5.0 && !s_teardownFlush) return;
			{
				scenetime::Scope _st("teardown: layer");
				t.layer = nullptr;
			}
			t.phase = 2;
			done += 32;   // (the layer counts as a slice of work)
		}
		for (; t.next < t.attached.size(); t.next++)
		{
			if (overBudget(done++)) return;
			t.attached[t.next]->release();
		}
		scenetime::mark("teardown: done");
		s_teardowns.pop_front();
	}
	Director::getInstance()->getScheduler()->unschedule("od_level_teardown", (void*)&s_teardownKey);
}
}

// OpenDash Draw Divide: Director::drawScene asks this on every undrawn loop; true skips the update and carries the
// delta, while the summed delta plus getModifiedDelta's carry does not reach a 1/240 s step.
namespace ax { extern bool (*g_axLoopSkippable)(float); extern bool g_axLoopIdle; extern double g_axLoopIdleSec; }
bool PlayLayer::loopSkippable(float pendingDt)
{
	// (a replay stepped by the real frame time, OPENDASH_REPLAY_REALDT, plays like a player: the skip's own test)
	static const bool s_realDt = odGetenv("OPENDASH_REPLAY_REALDT") != nullptr;
	PlayLayer* pl = s_current;
	ax::g_axLoopIdle = false;
	ax::g_axLoopIdleSec = 1.0;   // (nothing steps: menus, the start delay)
	// outside a level the update runs with the drawn frames; not the loading screens (one asset per update)
	if (!pl && s_teardowns.empty())
	{
		ax::Scene* sc = Director::getInstance()->getRunningScene();
		if (!sc) return false;
		for (ax::Node* c : sc->getChildren())
			if (dynamic_cast<LoadingLayer*>(c) || dynamic_cast<ResourcesLoadingLayer*>(c)) return false;
		return ax::g_axLoopIdle = true;
	}
	if (!pl ||!pl->isRunning() || pl->_isEditor || pl->_loadingObjects || (pl->_replay.active && !s_realDt) ||
		pl->_exitStarted || !s_teardowns.empty() || perf::path() || VisualCapture::enabled())
		return false;
	// a paused level is a menu: nothing steps, it updates with the drawn frames like the screens above
	if (pl->_isPaused)
	{
		ax::g_axLoopIdle = true;
		return true;
	}
	if (!pl->_gameStarted) return true;   // (the start delay: no steps)
	if (pl->_appliedWarp <= 0.f) return false;
	// updatePerfless / updateFrame: the scheduler's scaled delta over the applied warp, then lround((dt + carry) / step)
	const float scale = Director::getInstance()->getScheduler()->getTimeScale() / pl->_appliedWarp;
	const float dt = pendingDt * scale;
	if (std::lround(((double)dt + pl->_modDtCarry) / 0.00416666688) >= 1) return false;
	// (the director time left to the step: half a step short of the rounding; this function still decides the loop)
	ax::g_axLoopIdleSec = scale > 0.f ? (0.5 * 0.00416666688 - ((double)dt + pl->_modDtCarry)) / (double)scale : 0.0;
	return true;
}
static const bool s_loopSkipHook = (ax::g_axLoopSkippable = &PlayLayer::loopSkippable, true);

// the rest of any pending teardown, now (a level about to start must not share its frames with it)
void PlayLayer::flushLevelTeardown()
{
	if (s_teardowns.empty()) return;
	scenetime::Scope _st("teardown flush");
	s_teardownFlush = true;
	runLevelTeardown(0.f);
	s_teardownFlush = false;
}

void PlayLayer::scheduleLevelTeardown(PlayLayer* layer, const std::vector<GameObject*>& objects)
{
	const bool wasIdle = s_teardowns.empty();
	LevelTeardown t;
	t.layer = layer;
	t.objs = objects;
	s_teardowns.push_back(std::move(t));
	if (wasIdle)
		Director::getInstance()->getScheduler()->schedule(runLevelTeardown, (void*)&s_teardownKey, 0.f, false, "od_level_teardown");
}

void PlayLayer::exit(bool playQuitSound)
{
	// once: a second press (the pause menu, the level-complete screen) must not release every object again
	if (_exitStarted) return;
	_exitStarted = true;
	scenetime::Scope _sceneTime("PlayLayer::exit");
	// 2.2091 onQuit (0x703660): the marker cells and playtime are committed, then the stats and level progress saved
	// (never from the replay harness)
	dtFlushCells();
	dtCommitPlaytime();
	if (_level && !_replay.active)
	{
		{ scenetime::Scope _st("GameStatsManager::save"); GameStatsManager::save(); }
		{ scenetime::Scope _st("onLevelProgress"); GameLevelManager::getInstance()->onLevelProgress(_level); }
	}

	_player1->deactivateStreak();
	_player2->deactivateStreak();
	stopAllEffectActions();   // (their manager retains the layer)
	unscheduleAllCallbacks();
	_player1->unscheduleAllCallbacks();
	_player2->unscheduleAllCallbacks();
	_bottomGround->unscheduleUpdate();
	if (_ceiling)
	{
		_ceiling->unscheduleUpdate();
	}

	// the level's objects are torn down over the next frames, inside a per-frame time budget
	scheduleLevelTeardown(this, _pObjects);

	// nothing is being played any more, whichever layer was last set
	s_current = nullptr;
	BaseGameLayer::_instance = nullptr;
	clearGameManagerLayers();

	scenetime::mark("exit: teardown scheduled");
	AudioEngine::stopAll();
	if (_exitToEditor)
	{
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelEditorLayer::scene(getLevel())));
		return;
	}
	// GameManager::fadeInMenuMusic: through GameManager so the loop's id is tracked (gv 0122 respected)
	{ scenetime::Scope _st("menuLoop music"); GameManager::getInstance()->playMenuMusic(); }
	if (playQuitSound) GameToolbox::playEffect("quitSound_01.ogg", 0.1f);

	// GameManager::returnToLastScene (2.2081 0x189fb0), by where the level was played from (m_sceneEnum)
	GameManager::getInstance()->returnToLastScene(getLevel());
}

// GD's pause is CCNode::onExit on the PlayLayer (pauses every child recursively, :790926) and resume is onEnter
static void setSubtreePaused(ax::Node* node, bool paused)
{
	if (paused) node->pauseSchedulerAndActions();
	else node->resumeSchedulerAndActions();
	for (auto child : node->getChildren())
		setSubtreePaused(child, paused);
}

// PlayLayer::canPauseGame (:93417-93423): not once the level is complete (+11304) nor while the
// end / retry layer is up (+11929, set together with it here).
bool PlayLayer::canPauseGame()
{
	return !_levelCompleted && !_retryLayerShown;
}

void PlayLayer::showRetryLayer()
{
	setGameplayCursor(false);          // PlatformToolbox::showCursor
	_player1->releaseAllButtons();     // releaseAllPlayerButtons
	if (_player2) _player2->releaseAllButtons();
	releaseAllDirections();
	m_pHudLayer->resetUINodeState();   // UILayer::resetAllButtons
	m_pHudLayer->toggleMenuVisibility(false);
	_retryLayerShown = true;
	// (added to the screen-space HUD: OpenDash moves the PlayLayer with the camera, GD adds it to the PlayLayer at z 100)
	auto* retry = RetryLevelLayer::create(this);
	m_pHudLayer->addChild(retry, 1001);
	retry->showLayer(GameManager::getInstance()->getGameVariable("0168"));
}

// PlayLayer::pauseGame (:93439-93474)
void PlayLayer::pauseGame(bool unfocused)
{
	if (_loadingObjects) return;   // (pausing would also pause the object loader)
	if (!canPauseGame() || _isPaused)   // AppDelegate +9: already paused
		return;
	_isPaused = true;                   // +12031
	dtFlushCells();                     // 2.2091 pauseGame (0x6f71e8)
	dtCommitPlaytime();
	// processQueuedButtons + releaseAllButtons (player 1; OpenDash mirrors its input to player 2)
	_player1->releaseButton();
	if (_isDualMode) _player2->releaseButton();
	releaseAllDirections();
	_queuedButtons.clear();
	_buttonHeld = false;
	_jumpPointersHeld.clear();   // (the pause menu takes the touches / keys that end now)
	_jumpKeysHeld.clear();
	AudioEngine::pauseAll();            // GJBaseGameLayer::pauseAudio (:430103)
	_resumeAudioPending = false;
	m_pHudLayer->toggleMenuVisibility(false);
	setGameplayCursor(false);
	setSubtreePaused(this, true);       // vtable +352: onExit
	// PauseLayer::create: GD adds it at z 10 of the PlayLayer's parent; here in the screen-locked HUD (camera scrolls)
	m_pHudLayer->addChild(PauseLayer::create(unfocused), 10000);
}

// PlayLayer::resume (:93497-93568)
void PlayLayer::resume()
{
	if (!_isPaused)
		return;
	// GJBaseGameLayer::preResumeGame (:430083): two zero-delta frames, then the audio comes back
	_resumeTimer = 2;
	_resumeAudioPending = true;
	_musicMuted = GameManager::getInstance()->_bgVolume <= 0.f;   // +11804
	_clickBetweenSteps = GameManager::getInstance()->getGameVariable("0177");
	if (const char* c = odGetenv("OPENDASH_LATTEST_CBF"); c && odGetenv("OPENDASH_LATTEST")) _clickBetweenSteps = c[0] == '1';
	_clickOnSteps = GameManager::getInstance()->getGameVariable("0176");
	if (_clickBetweenSteps || _clickOnSteps)
		GameToolbox::startInputTimestamps();
	_isPaused = false;
	setSubtreePaused(this, false);      // vtable +344: onEnter
	// 2.209 PlayLayer::resume 0x517004: "Disable Player/Wave Trail" from the pause menu stops the streaks at once
	_player1->applyTrailDisable();
	if (_isDualMode && _player2) _player2->applyTrailDisable();
	_player1->releaseButton();
	if (_isDualMode) _player2->releaseButton();
	releaseAllDirections();
	m_pHudLayer->toggleMenuVisibility(true);
	setGameplayCursor(true);
}

// PlayLayer::resumeAndRestart (:107581-107630): no zero-delta frames, the audio restarts with the level.
void PlayLayer::resumeAndRestart(bool fromStart)
{
	// (2.2081 0x3ba3c0: the audio is reset outside practice mode or with Practice Music Sync)
	if (!_isPracticeMode || _practiceMusicSync)
	{
		AudioEngine::stopAll();          // GJBaseGameLayer::resetAudio
		_musicMuted = GameManager::getInstance()->_bgVolume <= 0.f;
	}
	_isPaused = false;
	_resumeTimer = 0;
	_resumeAudioPending = false;
	_player1->releaseButton();
	if (_isDualMode) _player2->releaseButton();
	releaseAllDirections();
	m_pHudLayer->toggleMenuVisibility(true);
	setGameplayCursor(true);
	setSubtreePaused(this, false);
	unschedule("playlayer_restart");     // a death's pending respawn must not reset a second time
	// 2.2081 :404484: from the start (every checkpoint gone) or a plain resetLevel (practice: the last checkpoint)
	if (fromStart) resetLevelFromStart();
	else resetLevel();
}

void PlayLayer::exitToEditor()
{
	_exitToEditor = true;
	m_pHudLayer->disableMenu();
	_isPaused = false;
	exit(false);
}

// PlayLayer::onQuit (:92388-92414); PauseLayer::onQuit plays the quit sound after it.
void PlayLayer::onQuit()
{
	if (perf::path()) perf::dump(_level ? _level->_levelID : 0);   // (OPENDASH_PERFLOG while playing normally: the log at the quit)
	m_pHudLayer->disableMenu();
	_isPaused = false;
	Director::getInstance()->getScheduler()->setTimeScale(1.f);   // PC 0x51b0b0: the scheduler's time scale back to 1
	exit(false);
}

// PauseLayer's TimeSpeedControl (PC 0x66dc50 / 0x66ddd0): +0x3560 / +0x3564. GD's applyTimeWarp (every update) puts the
// time speed on the scheduler and the music speed on the song's pitch once the scheduler's scale differs.
void PlayLayer::setEditorSpeeds(float timeSpeed, float musicSpeed)
{
	_editorTimeSpeed = timeSpeed;
	_editorMusicSpeed = musicSpeed;
	_timeSpeedPending = true;
	if (_songAudioID != -1) AudioEngine::setPitch(_songAudioID, songPitch());
}


void PlayLayer::setMusicVolume(float volume)
{
	GameManager::getInstance()->_bgVolume = volume;
	if (_songAudioID != -1)
		applyMusicVolume();
}

// PlayLayer::createObjectsFromSetupFinished (:102161-102172): the end of the level (= the end portal
// x) is the furthest object + 340, but at least one screen + 300 past the start
float PlayLayer::levelLength() const
{
	const float screenRight = Director::getInstance()->getVisibleSize().width;
	const float len = m_lastObjXPos + 340.f;
	return (screenRight + 300.f) >= len ? screenRight + 300.f : len;
}

// PlayLayer::getCurrentPercent: position over the level length, clamped 0..100 (a level with a verified m_timestamp
// uses ticks; main levels have none)
float PlayLayer::getCurrentPercent() const
{
	// 2.2091 PC 0x512300: a platformer level's percentage is the Progress trigger's (GJEffectManager +0x3f0)
	if (isPlatformer()) return (float)_platformerProgress;
	// IDA getCurrentPercent: with a level timestamp (+784) it is the processCommands tick count (+824) over it
	float p = (_level && _level->_timestamp > 0) ? ((float)_tickCount / (float)_level->_timestamp) * 100.f
												 : (_player1->getPositionX() / levelLength()) * 100.f;
	if (p <= 0.f) p = 0.f;
	else if (p >= 100.f) p = 100.f;
	return p;
}

// PlayLayer::toggleProgressbar (:91596-91660): bar = "Show Progress Bar" (GameManager +668), percentage = "Show Percentage" (gv 0040);
// platformer levels show the play time (gv 0145) in the percentage label instead.
// the window was resized: what init placed for the old screen size follows the new one (the camera, background and
// gradients read the size every frame)
void PlayLayer::relayoutForWindow()
{
	const auto win = Director::getInstance()->getVisibleSize();
	if (_glitter) _glitter->setPosVar(Vec2(win.width / 1.8f, win.height * 0.5f));
	if (_progressGroove) _progressGroove->setPosition({win.width * 0.5f, win.height - 8.f});
	if (m_pPercentage) m_pPercentage->setPositionY(win.height - 8.f);
	if (_infoLabel) _infoLabel->setPosition({5.f, win.height - 10.f});
	if (_progressGroove && m_pPercentage) toggleProgressbar();   // (the label's x)
	if (m_pHudLayer) m_pHudLayer->relayoutForWindow();
	// the grounds re-tiled for the new width at the current zoom
	const float z = cameraZoom();
	if (_bottomGround) _bottomGround->scaleGround(z);
	if (_ceiling) _ceiling->scaleGround(z);
	if (_mg && _mg->m_scale != 0.f) _mg->scaleGround(_mg->m_scale);
	// the shader target is the GL frame
	auto* view = Director::getInstance()->getRenderView();
	const ax::Size frame = view ? view->getFrameSize() : win;
	_shader.setupShader(frame, win);
	_shaderRender.reinit(frame, win);
}

void PlayLayer::toggleProgressbar()
{
	auto gm = GameManager::getInstance();
	bool bar = gm->_showProgressBar;
	float offset;
	bool label;
	if (isPlatformer())
	{
		offset = 0.f;
		bar = false;
		label = gm->getGameVariable("0145");
	}
	else
	{
		offset = bar ? 110.f : 0.f;
		label = gm->getGameVariable("0040");
	}
	_progressGroove->setVisible(bar);
	const float w = Director::getInstance()->getVisibleSize().width;
	m_pPercentage->setVisible(label);
	m_pPercentage->setPositionX(offset + w * 0.5f);
	m_pPercentage->setAnchorPoint({bar || isPlatformer() ? 0.f : 0.5f, 0.5f});
	updateProgressbar();
	if (isPlatformer() && label) updatePlatformerTime();
}

// PlayLayer::postUpdate (2.2081 0x3b4ba0): audioStep and the colours run elsewhere here (stepMetering, processColors)
void PlayLayer::postUpdate(float dt)
{
	updateProgressbar();
	updateInfoLabel();
}

// PlayLayer::updateProgressbar (:91503-91594), every frame from postUpdate
void PlayLayer::updateProgressbar()
{
	if (isPlatformer())
		return;
	const float pct = getCurrentPercent();
	const float f = pct <= 0.01f ? 0.0001f : pct / 100.f;
	float w = _progressWidth;
	if (w > w * f) w = w * f;
	_progressFill->setTextureRect({0.f, 0.f, w, _progressHeight});
	if (_decimalPercent)   // gv 0126 "Percentage Decimals"
	{
		const float v = pct < 0.f ? 0.f : (pct >= 100.f ? 100.f : pct);
		m_pPercentage->setString(fmt::sprintf("%.2f%%", v));
	}
	else
	{
		const int i = (int)pct > 99 ? 100 : std::max(0, (int)pct);
		m_pPercentage->setString(fmt::format("{}%", i));
	}
}

// PlayLayer::toggleInfoLabel (:103015-103022)
void PlayLayer::toggleInfoLabel()
{
	_infoLabel->setVisible(GameManager::getInstance()->getGameVariable("0109"));
	updateInfoLabel();
}

// PlayLayer::updateInfoLabel (:102884-103003). Counters OpenDash does not keep (gradients, particles, trigger perf / area)
// print 0; TimeWarp and Gravity print 1 (not ported).
void PlayLayer::updateInfoLabel()
{
	if (!_infoLabel || !_infoLabel->isVisible())
		return;
	std::string t;
	t += fmt::format("LevelID: {}", _level ? _level->_levelID : 0);
	t += fmt::format("\nTime: {}", std::round(_playTimer * 100.0) / 100.0);
	t += fmt::format("\nAttempt: {}", _attempts);
	t += fmt::format("\nTaps: {}", _taps);
	t += "\nTimeWarp: 1";
	t += "\nGravity: 1";
	t += fmt::format("\nX: {}", (int)std::round(_player1->getPositionX()));
	t += fmt::format("\nY: {}", (int)std::round(_player1->getPositionY()));
	t += "\nActive: 0\nGradients: 0\nParticles: 0\n";
	t += "-- Audio --\n";
	t += fmt::format("Songs: {}\n", _songAudioID != -1 ? 1 : 0);
	t += "SFX: 0\n";
	t += "-- Perf --\nMove: 0\nRotate: 0\nScale: 0\nFollow: 0\n";
	t += "-- Area --\nMove: 0 / 0\nRotate: 0 / 0\nScale: 0 / 0\nColOp: 0 / 0\n";
	_infoLabel->setString(t);
}

// GJBaseGameLayer::processCommands (2.2081 0x239c60), once per physics tick: m_commandIndex +2 (+1 a half step); while
// player 1 lives m_currentProgress the same and the queued buttons. GD's input recorder is not ported.
void PlayLayer::processCommands(float dt, bool isHalfTick, bool isLastTick)
{
	if (dt > 0.f) _commandIndex += isHalfTick ? 1 : 2;
	if (dt > 0.f) savePositionsAdvance(isHalfTick);   // (+0x3f4: the position-history clock)
	if (!_player1->isDead())
	{
		if (dt > 0.f) _currentProgress += isHalfTick ? 1 : 2;
		processQueuedButtons(dt, isLastTick);
	}
	tickPauseCount();
}

// GJBaseGameLayer::getModifiedDelta (2.2081 0x2377b0): a resume-freeze frame is 0 (m_resumeTimer counts them down), then
// the delta plus m_extraDelta - as a float - in whole steps of min(m_timeWarp, 1) / 240 s (roundf), the rest kept
double PlayLayer::getModifiedDelta(float dt)
{
	if (_resumeTimer > 0)
	{
		--_resumeTimer;
		dt = 0.f;
	}
	const float warp = 1.f < _timeWarp ? 1.f : _timeWarp;   // minss(1, warp)
	const double quantum = static_cast<double>(warp) * 0.004166666666666667;
	const double total = static_cast<double>(static_cast<float>(static_cast<double>(dt) + _modDtCarry));
	const int ticks = static_cast<int>(std::roundf(static_cast<float>(total / quantum)));
	const double modified = static_cast<double>(ticks) * quantum;
	_modDtCarry = total - modified;
	return modified;
}

void PlayLayer::tickPauseCount()
{
	if (_pauseCount > 0)
	{
		const int t = _pauseCountTimer - 1;
		if (t < 0)
		{
			_pauseCount--;
			_pauseCountTimer = 120;
		}
		else
			_pauseCountTimer = t;
	}
}

// the one-shot keybind actions held down (action -> the key that fired it): cleared when that key goes up
static std::unordered_map<int, int>& heldActionKeys()
{
	static std::unordered_map<int, int> m;
	return m;
}

void PlayLayer::onKeyPressed(EventKeyboard::KeyCode keyCode, Event* event)
{
	if (_loadingObjects) return;
	// GJKeybindManager (2.209 binds): the pressed key with the modifiers held -> the actions it fires. Only the
	// gameplay actions OpenDash has are dispatched here; F stays OpenDash's debug overlay and Escape the GD hard key.
	const int vk = GameToolbox::vkForKeyCode(keyCode);
	bool ctrl = false, alt = false, shift = false;
	GameToolbox::modifiersDown(ctrl, alt, shift);
	const std::vector<int> actions = vk ? GJKeybindManager::sharedState()->actionsForKey(GJKeybindManager::keyWithModifiers(vk, ctrl, alt, shift))
										: std::vector<int>{};
	bool jump = false;
	// (the one-shot actions fire on the press only - a held key's auto-repeat comes through here again)
	for (int action : actions)
	{
		if (action > 0x2717)
		{
			if (heldActionKeys().contains(action)) continue;
			heldActionKeys()[action] = vk;
		}
		switch (action)
		{
		case 0x2711:   // Jump P1
		case 0x2712:   // Jump P2 (OpenDash's applyButton drives both players in dual mode)
			jump = true;
			break;
		case 0x2713:   // Move Left P1
		case 0x2714:   // Move Right P1
		case 0x2715:   // Move Left P2
		case 0x2716:   // Move Right P2
			// GJBaseGameLayer::handleKeypress -> handleButton(down, 2 / 3, isPlayer1); a held key's auto-repeat is not a
			// new press (the held map already has it)
			if (isPlatformer())
			{
				const int button = (action == 0x2713 || action == 0x2715) ? 2 : 3;
				const bool p1 = action == 0x2713 || action == 0x2714;
				PlayerObject* p = (p1 || !_levelSettings.twoPlayer) ? _player1 : _player2;
				const bool held = button == 2 ? p->_heldLeft : p->_heldRight;
				if (!held && !queueButton(true, false, vk, button, p1)) handleButton(true, button, p1);
			}
			break;
		// UILayer::handleAction (Android 2.2091 0x6f0d40) for the rest: the key-down edge only; several show a text alert
		// (UILayer::showTextAlert: "<name>: On" / "Off")
		case 0x2719:   // Pause (UILayer::onPause, as Escape)
			m_pHudLayer->onPause();
			break;
		case 0x271a:   // Restart Level (canPauseGame: resetUINodeState, resetLevel - in practice mode onto the last checkpoint)
			if (canPauseGame())
			{
				m_pHudLayer->resetUINodeState();
				resetLevel();
			}
			break;
		case 0x271b:   // Full Reset (canPauseGame: resetUINodeState, PlayLayer::fullReset)
			if (canPauseGame())
			{
				m_pHudLayer->resetUINodeState();
				fullReset();
			}
			break;
		case 0x2717:   // Place Checkpoint ('Z': onCheck, once per press - the key repeat does not place more)
			if (!m_pHudLayer->_checkKeyDown)
			{
				m_pHudLayer->_checkKeyDown = true;
				if (_isPracticeMode) m_pHudLayer->onCheck();
			}
			break;
		case 0x2718:   // Delete Checkpoint ('X')
			if (_isPracticeMode) removeCheckpoint(false);
			break;
		case 0x271c:   // Practice Hitboxes ('P': gv 0166 in practice mode, updateDebugDrawSettings)
			if (_isPracticeMode)
			{
				const bool on = GameManager::getInstance()->toggleGameVariable("0166");
				toggleDebugDraw();
				m_pHudLayer->showTextAlert("Practice Hitboxes: ", on, false);
			}
			break;
		case 0x271d:   // Practice Mode
			if (canPauseGame())
			{
				if (!_isPracticeMode) GameManager::getInstance()->_openedPracticeMode = true;
				togglePracticeMode(!_isPracticeMode);
			}
			break;
		case 0x2720:   // Start Pos: Previous
		case 0x2721:   // Start Pos: Next
		case 0x2722:   // Start Pos: None
			if (canPauseGame())
			{
				// the start positions of the mode (getStartPosObjectsForCurrentMode): from the active one the previous /
				// next, past either end none; none active -> Next takes the first, Previous the last
				if (action == 0x2722)
				{
					if (_activeStartPos)
					{
						m_pHudLayer->resetUINodeState();
						switchToStartPosObject(nullptr);
						m_pHudLayer->showTextAlert("Start Pos: None", false, true);
					}
					break;
				}
				const std::vector<GameObject*> list = getStartPosObjectsForCurrentMode();
				if (list.empty()) break;
				const int n = (int)list.size();
				int idx = -1;
				const auto it = _activeStartPos ? std::find(list.begin(), list.end(), _activeStartPos) : list.end();
				if (it != list.end()) idx = (int)(it - list.begin()) + (action == 0x2721 ? 1 : -1);
				else idx = action == 0x2721 ? 0 : n - 1;
				m_pHudLayer->resetUINodeState();
				if (idx < 0 || idx >= n)
				{
					switchToStartPosObject(nullptr);
					m_pHudLayer->showTextAlert("Start Pos: None", false, true);
					break;
				}
				switchToStartPosObject(list[idx]);
				m_pHudLayer->showTextAlert(fmt::format("Start Pos {}: {}", idx + 1, startPosDisplayName(list[idx])), false, true);
			}
			break;
		case 0x2723:   // Auto-Checkpoints
			m_pHudLayer->showTextAlert("Auto-Checkpoints: ", GameManager::getInstance()->toggleGameVariable("0027"), false);
			break;
		case 0x2724:   // Platformer Checkpoints (gv 0146 "Disable Checkpoints", shown the other way round)
			m_pHudLayer->showTextAlert("Checkpoints: ", !GameManager::getInstance()->toggleGameVariable("0146"), false);
			break;
		// (0x2725 Ignore Damage and 0x2726 / 0x2727 Time Speed: editor levels only - OpenDash plays none)
		case 0x2728:   // Hitbox On Death
		{
			const bool on = GameManager::getInstance()->toggleGameVariable("0179");
			toggleDebugDraw();
			m_pHudLayer->showTextAlert("Hitbox On Death: ", on, false);
			break;
		}
		case 0x2729:   // All Death Markers (gv 0207 = markers off: the shown layers go)
		{
			const bool off = GameManager::getInstance()->toggleGameVariable("0207");
			if (off) dtRemoveMarkerLayers();
			dtLiveMarkersChanged();
			m_pHudLayer->showTextAlert("Death Markers: ", !off, false);
			break;
		}
		case 0x272a:   // Global Death Markers
			m_pHudLayer->showTextAlert("Global Markers: ", GameManager::getInstance()->toggleGameVariable("0202"), false);
			dtLiveMarkersChanged();
			break;
		case 0x272b:   // Local Death Markers
			m_pHudLayer->showTextAlert("Local Markers: ", GameManager::getInstance()->toggleGameVariable("0200"), false);
			dtLiveMarkersChanged();
			break;
		case 0x272c:   // Death Marker Labels (gv 0208 = labels hidden)
		{
			const bool hidden = GameManager::getInstance()->toggleGameVariable("0208");
			if (_localMarkers) _localMarkers->setLabelsVisible(!hidden);
			if (_globalMarkers) _globalMarkers->setLabelsVisible(!hidden);
			m_pHudLayer->showTextAlert("Marker Labels: ", !hidden, false);
			break;
		}
		case 0x272e:   // Live Death Markers
			m_pHudLayer->showTextAlert("Live Practice Markers: ", GameManager::getInstance()->toggleGameVariable("0216"), false);
			dtLiveMarkersChanged();
			break;
		case 0x272f:   // Hitbox Trail
		{
			const bool on = GameManager::getInstance()->toggleGameVariable("0213");
			toggleDebugDraw();
			m_pHudLayer->showTextAlert("Hitbox Trail: ", on, false);
			break;
		}
		case 0x2730:   // Trail On Death
		{
			const bool on = GameManager::getInstance()->toggleGameVariable("0214");
			toggleDebugDraw();
			m_pHudLayer->showTextAlert("Trail On Death: ", on, false);
			break;
		}
		default:
			break;
		}
	}
	if (jump) _jumpKeysHeld.insert(vk);   // (UILayer +0x242)
	if (jump && ax::latprobe::on())
		ax::latprobe::record('C', ax::latprobe::g_frame.load(), ax::latprobe::now());
	if (jump && !queueButton(true, false, vk))
	{
		handleButton(true, 1, true);
		_latPending = ax::latprobe::on();
	}

	if (keyCode == EventKeyboard::KeyCode::KEY_F)
	{
		_showDebugImgui = !_showDebugImgui;
		showDebugWindow(_showDebugImgui);
	}
	else if (keyCode == EventKeyboard::KeyCode::KEY_ESCAPE)
		m_pHudLayer->onPause();   // UILayer::handleKeypress (:84936): Escape key down -> onPause
}

void PlayLayer::onKeyReleased(EventKeyboard::KeyCode keyCode, Event* event)
{
	_jumpKeysHeld.erase(GameToolbox::vkForKeyCode(keyCode));   // (even while loading: a key let go of is up)
	if (_loadingObjects) return;
	// releases match the plain key: a Ctrl / Shift still held from the press must not strand a jump or a move
	const int vk = GameToolbox::vkForKeyCode(keyCode);
	std::erase_if(heldActionKeys(), [vk](const auto& kv) { return kv.second == vk; });
	const std::vector<int> actions = vk ? GJKeybindManager::sharedState()->actionsForKey(vk) : std::vector<int>{};
	bool jump = false;
	for (int action : actions)
	{
		switch (action)
		{
		case 0x2711:   // Jump P1
		case 0x2712:   // Jump P2
			jump = true;
			break;
		case 0x2713:   // Move Left P1
		case 0x2714:   // Move Right P1
		case 0x2715:   // Move Left P2
		case 0x2716:   // Move Right P2
			if (isPlatformer())
			{
				const int button = (action == 0x2713 || action == 0x2715) ? 2 : 3;
				const bool p1 = action == 0x2713 || action == 0x2714;
				if (!queueButton(false, false, vk, button, p1)) handleButton(false, button, p1);
			}
			break;
		default:
			break;
		}
	}
	for (int action : actions)
		if (action == 0x2717) m_pHudLayer->_checkKeyDown = false;   // (UILayer +0x244: the key went up)
	if (jump && !queueButton(false, false, vk))
		handleButton(false, 1, true);
}

// PlayLayer::fullReset (2.2081 0x3b8bf0): the attempt / jump counts and the clocks start over, then the level from the
// start - practice mode is left (togglePracticeMode(false) resets from the start)
void PlayLayer::fullReset()
{
	_attempts = 0;
	_jumps = 0;
	_playTimer = 0.0;
	_player1->_totalTime = 0.0;
	_player2->_totalTime = 0.0;
	_resetFromStart = true;
	if (!_isPracticeMode) resetLevelFromStart();
	else togglePracticeMode(false);
}

// PlayLayer::toggleDebugDraw (2.209 0x5024c0): the debug node shows while the hitboxes or the hitbox trail are on
void PlayLayer::toggleDebugDraw()
{
	const bool on = debugDrawEnabled() || hitboxTrailEnabled();
	if (on != _gdDebugDraw)
	{
		_gdDebugDraw = on;
		if (_debugDraw)
		{
			_debugDraw->clear();
			_debugDraw->setVisible(on);
		}
		if (on) updateDebugDraw();
	}
}

// GD updateTimeMod: every speed has its own x multiplier AND its own cube/robot gravity +
// jump start
struct SpeedRow { float speed; double xVel, yStart, gravity; };
static const SpeedRow kSpeedRows[] = {
	{0.9f, 5.7700018882751465, 11.180031776428223, 0.9581990242004395},   // 0 normal
	{0.7f, 5.980002, 10.620032, 0.940199},                                 // 1 slow
	{1.1f, 5.870002, 11.420032, 0.957199},                                 // 2 fast
	{1.3f, 6.000002, 11.230032, 0.961199},                                 // 3 faster
	{1.6f, 6.000002, 11.230032, 0.961199},                                 // 4 fastest
};

void PlayLayer::changePlayerSpeed(int speed, bool noEffects)
{
	if (speed < 0 || speed > 4) return;
	for (PlayerObject* p : {_player1, _player2}) p->updateTimeMod(kSpeedRows[speed].speed, noEffects);
}

// PlayerObject::updateTimeMod (2.2081 0x3a0d50): a changed speed plays the speed particle (playSpeedParticle, not in Low Detail Mode)
// unless noEffects (portal Disable Effects) or m_maybeReducedEffects (checkpoint restore).
void PlayerObject::updateTimeMod(float speed, bool noEffects)
{
	if (inPlayLayer && !noEffects && speed != getPlayerSpeed() && isVisible())
		if (auto* pl = dynamic_cast<PlayLayer*>(gameLayer)) pl->playSpeedParticle(speed);
	const SpeedRow* r = nullptr;
	for (const SpeedRow& row : kSpeedRows)
		if (row.speed == speed) r = &row;
	if (!r) return;
	m_dXVel = r->xVel;
	setPlayerSpeed(r->speed);
	setSpeedPhysics(r->gravity, r->yStart);
	updateRobotAnimationSpeed();
	// updateTimeMod tail (IDA :150570): a BALL restarts its rotate action (its spin rate depends on the speed)
	if (_currentGamemode == PlayerGamemodeBall) runRotateAction();
}

// GravityEffectSprite::init (gd-ida-decomp.cpp:107683): 22 additive gravityLine_001.png strips across the screen
// width with GD's random jitter; the CSF factors undo the texture's /CSF content size, as in GD
static ax::Node* createGravityEffectSprite()
{
	auto node = ax::Node::create();
	auto dir = Director::getInstance();
	const float csf = dir->getContentScaleFactor();
	const float W = dir->getVisibleSize().width;
	const float sx = csf * 480.f / W;
	const float step = (W - 60.f) / 22.f;
	auto rnd = []() { return GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
	for (int i = 0; i < 22; i++)
	{
		auto line = Sprite::create("gravityLine_001.png");
		if (!line) continue;
		line->setBlendFunc(BlendFunc::ADDITIVE);
		const float x = (30.f - W * 0.5f) + i * step + rnd() * step;
		const float r = rnd();
		line->setPosition(x, (r + r - 1.f) * 10.f);
		line->setScaleX((rnd() * 4.f + 2.f) * sx);
		line->setScaleY((rnd() + 2.f) * csf);
		line->setOpacity(static_cast<uint8_t>(rnd() * 130.f + 50.f));
		node->addChild(line);
	}
	return node;
}

// GJBaseGameLayer::canBeActivatedByPlayer (2.2081 0x2178c0) for a multi-activate object: refused while the player
// touched it in the previous update, so a multi pad fires again only when landed on anew. Others: always true here.
bool PlayLayer::multiActivateTouch(GameObject* obj, PlayerObject* player)
{
	// canMultiActivate(m_isPlatformer) (IDA :164106): key 99 in a classic level, !key 444 in a platformer one
	if (!obj->canMultiActivate(_levelSettings.platformer)) return true;
	// rings never reach canBeActivatedByPlayer (collisionCheckObjects, decomp :133211): a multi-activate ring is touched
	// on every tick of the overlap
	switch (obj->getGameObjectType())
	{
	case kGameObjectTypeYellowJumpRing: case kGameObjectTypePinkJumpRing: case kGameObjectTypeGravityRing:
	case kGameObjectTypeGreenRing:      case kGameObjectTypeDropRing:     case kGameObjectTypeRedJumpRing:
	case kGameObjectTypeCustomRing:     case kGameObjectTypeDashRing:     case kGameObjectTypeGravityDashRing:
	case kGameObjectTypeSpiderOrb:      case kGameObjectTypeTeleportOrb:
		return true;
	default: break;
	}
	int& last = obj->_multiTouchTick[player == _player2 ? 1 : 0];
	const bool wasTouching = last >= _tickCount - 1;
	last = _tickCount;
	return !wasTouching;
}

void PlayLayer::playGravityEffect(bool flipped)
{
	// 2.2091 PlayLayer::playGravityEffect (0x510ae0): off with gv 0072 "Disable Gravity Effect" or Low Detail mode
	auto gm = GameManager::getInstance();
	if (gm->getGameVariable("0072") || gm->_performanceMode) return;
	if (_gravityEffectPool.empty())
		for (int i = 0; i < 4; i++)
			_gravityEffectPool.pushBack(createGravityEffectSprite());
	const int poolSize = static_cast<int>(_gravityEffectPool.size());
	if (_gravityEffectActive >= poolSize) return;
	_gravityEffectActive++;

	auto winSize = Director::getInstance()->getVisibleSize();
	ax::Node* fx = _gravityEffectPool.at(_gravityEffectIdx);
	_gravityEffectIdx = _gravityEffectIdx >= poolSize - 1 ? 0 : _gravityEffectIdx + 1;
	fx->stopAllActions();
	fx->removeFromParent();

	// flip to upside-down: low -> high, yellow (0x70451c); back to normal: high -> low, cyan. Player 1 sideways: the
	// ends are (W + 95, H/2) / (-95, H/2) and the sweep turned 90 (GD's setFlipY on the empty container never shows)
	const bool side = _player1 && _player1->_isSideways;
	const Vec2 low = side ? Vec2{winSize.width + 95.f, winSize.height * 0.5f} : Vec2{winSize.width * 0.5f, -95.f};
	const Vec2 high = side ? Vec2{-95.f, winSize.height * 0.5f} : Vec2{winSize.width * 0.5f, winSize.height + 95.f};
	const Vec2 from = flipped ? low : high;
	const Vec2 to = flipped ? high : low;
	const ax::Color32 col = flipped ? ax::Color32{255, 255, 0, 255} : ax::Color32{0, 255, 255, 255};
	// (keep each line's random 50..180 opacity: setColor(Color32) would set it to the colour's alpha 255)
	for (auto c : fx->getChildren())
		c->setColor(ax::Color32(col.r, col.g, col.b, c->getOpacity()));
	fx->setRotation(side ? 90.f : 0.f);
	// this->addChild(sprite, 0) (0x510d1f): above m_objectParent (z -1) and below the ground and UI
	(_gravityFxLayer ? _gravityFxLayer : cameraFollow)->addChild(fx, 0);
	fx->setPosition(from);
	fx->runAction(Sequence::create(MoveTo::create(0.4f, to), RemoveSelf::create(false), nullptr));
	// gravityEffectFinished (:86766): frees the slot after 0.4s, clamped at 0.
	this->runAction(Sequence::create(DelayTime::create(0.4f), CallFunc::create([this]() {
		_gravityEffectActive = std::max(0, _gravityEffectActive - 1);
	}), nullptr));
}

// GJBaseGameLayer::processStateObjects -> RingObject::updateState (:421383, :181603): a powered
// ring that was not touched during the last tick powers off (so the next touch spawns a new ring).
void PlayLayer::powerOffUntouchedRings()
{
	for (size_t i = 0; i < _poweredRings.size();)
	{
		GameObject* r = _poweredRings[i];
		if (!r->_ringPoweredOn || r->_ringPowerStamp < _ringTick - 1)
		{
			r->_ringPoweredOn = false;
			_poweredRings[i] = _poweredRings.back();
			_poweredRings.pop_back();
		}
		else
			i++;
	}
}

void PlayLayer::changeGravity(PlayerObject* player, bool gravityFlipped)
{
	// Portal-driven flips show the flash (GD passes noEffects=false from the portal path); in dual the
	// other player flips to the opposite gravity when it is in the same vehicle (flipGravityShared).
	flipGravityShared(player, gravityFlipped, false);
}

PlayLayer* PlayLayer::getInstance()
{
	return s_current;
}

// PlayLayer::toggleHideAttempts (2.2081 0x3b37c0): only a change acts
void PlayLayer::toggleHideAttempts(bool hide)
{
	if (_hideAttempts == hide) return;
	_hideAttempts = hide;
	if (_attemptLabel) _attemptLabel->setVisible(attemptLabelShown(_attempts));
}

// PlayLayer::updateAttempts (2.2081 0x3b9ba0): the attempt counter and the "Attempt N" label (GameManager's session
// attempts are not counted)
void PlayLayer::updateAttempts()
{
	_attempts++;
	if (_attemptLabel)
	{
		_attemptLabel->setString(fmt::format("Attempt {}", _attempts));
		_attemptLabel->setVisible(attemptLabelShown(_attempts));
	}
}

// PlayLayer::checkForEnd (2.2081 0x3b4cf0, virtual): a classic level ends once player 1 reaches the end portal's spawn
// pos (portal x - 300; IDA :87607) - EndPortalObject::triggerObject -> playEndAnimationToPos
void PlayLayer::checkForEnd()
{
	if (!isPlatformer() && _player1->getPositionX() >= endPortalPosition().x - 300.f && !m_bEndAnimation && !_playerLocked)
	{
		if (_replay.active) replayFinish("COMPLETE", _player1);
		m_bEndAnimation = true;
		this->playEndAnimationToPos(endPortalPosition());
	}
}

// the attempt label shows unless the Options trigger hides it, gv 0134 in practice, gv 0135, or no attempt counted yet
bool PlayLayer::attemptLabelShown(int attempts)
{
	auto* gm = GameManager::getInstance();
	if (_hideAttempts) return false;
	if (_isPracticeMode && gm->getGameVariable("0134")) return false;
	if (gm->getGameVariable("0135")) return false;
	return attempts >= 1;
}

// PlayLayer::toggleGroundVisibility (2.2081 0x3b3700): sets each GJGroundLayer's shown flag (+0x1c9); the node is visible
// only while it is also on screen (+0x1c8, refreshed by updateCameraBGArt), so the camera code ANDs this in every frame
void PlayLayer::setGroundHidden(bool hidden)
{
	_groundShown = !hidden;
	if (hidden)
	{
		if (_bottomGround) _bottomGround->setVisible(false);
		if (_ceiling) _ceiling->setVisible(false);
	}
}

// ================================================ GD camera ================================================
// GJBaseGameLayer::updateCamera (IDA :449342); _cf[i] is the layer's slot i (byte offset / 4).

float PlayLayer::gdEasedValue(float t, int ease, float rate)
{
	// GameToolbox::getEasedValue (2.2081 0x68b70). A rate <= 0 is 2 BEFORE the switch (elastic's 0 -> 0.45 is dead code).
	if (ease == 0) return t;
	const float r = rate <= 0.f ? 2.f : rate;
	auto bounceTime = [](float t) {   // GameToolbox::bounceTime, cocos2d's
		if (t < 1.f / 2.75f) return 7.5625f * t * t;
		if (t < 2.f / 2.75f) { t -= 1.5f / 2.75f; return 7.5625f * t * t + 0.75f; }
		if (t < 2.5f / 2.75f) { t -= 2.25f / 2.75f; return 7.5625f * t * t + 0.9375f; }
		t -= 2.625f / 2.75f;
		return 7.5625f * t * t + 0.984375f;
	};
	constexpr float kPi = 3.1415927f, kHalfPi = 1.5707964f;
	switch (ease)
	{
	case 1: { const float v = t + t; return v >= 1.f ? 1.f - powf(2.f - v, r) * 0.5f : powf(v, r) * 0.5f; }
	case 2: return powf(t, r);
	case 3: return powf(t, 1.f / r);
	case 4:
	{
		if (t == 0.f || t == 1.f) return t;
		const float v = (t + t) - 1.f;
		float q = (v - r * 0.25f) * kPi;
		q = sinf((q + q) / r);
		return v < 0.f ? powf(2.f, v * 10.f) * -0.5f * q : powf(2.f, v * -10.f) * q * 0.5f + 1.f;
	}
	case 5:
	{
		if (t == 0.f || t == 1.f) return t;
		float q = ((t - 1.f) - r * 0.25f) * kPi;
		q = sinf((q + q) / r);
		return q * -powf(2.f, (t - 1.f) * 10.f);
	}
	case 6:
	{
		if (t == 0.f || t == 1.f) return t;
		float q = (t - r * 0.25f) * kPi;
		q = sinf((q + q) / r);
		return q * powf(2.f, t * -10.f) + 1.f;
	}
	case 7: return t >= 0.5f ? bounceTime((t + t) - 1.f) * 0.5f + 0.5f : (1.f - bounceTime(1.f - (t + t))) * 0.5f;
	case 8: return 1.f - bounceTime(1.f - t);
	case 9: return bounceTime(t);
	case 10: { const float v = (t + t) - 1.f; return (t + t) >= 1.f ? (2.f - powf(2.f, v * -10.f)) * 0.5f : powf(2.f, v * 10.f) * 0.5f; }
	case 11: return t == 0.f ? 0.f : powf(2.f, (t - 1.f) * 10.f) - 0.001f;
	case 12: return t == 1.f ? 1.f : 1.f - powf(2.f, t * -10.f);
	case 13: return (cosf(t * kPi) - 1.f) * -0.5f;
	case 14: return 1.f - cosf(t * kHalfPi);
	case 15: return sinf(t * kHalfPi);
	case 16:
	{
		float v = t + t;
		if (v >= 1.f) { v -= 2.f; return (v * 3.5949094f + 2.5949094f) * v * v * 0.5f + 1.f; }
		return (v * 3.5949094f - 2.5949094f) * v * v * 0.5f;
	}
	case 17: return t * t * (t * 2.70158f - 1.70158f);
	case 18: { const float v = t - 1.f; return v * v * (v * 2.70158f + 1.70158f) + 1.f; }
	default: return t;
	}
}

float* PlayLayer::gdTweenSlot(unsigned id)
{
	// GJGameState::updateTweenAction (:417615): state index + 82 = layer slot
	switch (id)
	{
	case 1: return &_cf[213];   // camera x (cameraMoveX)
	case 2: return &_cf[214];   // camera y (cameraMoveY)
	case 7: return &_cf[216];
	case 9: return &_cf[166];   // portal y
	case 10: return &_cf[96];   // static camera x
	case 11: return &_cf[97];   // static camera y
	case 12: return &_cf[100];  // static exit lerp x
	case 13: return &_cf[101];
	case 14: return &_cf[82];   // zoom
	case 15: return &_cf[84];   // camera offset x
	case 16: return &_cf[85];
	case 17: return &_cf[177];  // screen angle
	case 18: return &_cf[136];  // internal offset x
	case 19: return &_cf[137];
	case 20: return &_cf[151];  // MG offset y
	case 21: return &_cf[108];  // static follow progress x
	case 22: return &_cf[109];
	case 25: return &_cf[218];  // ground factor
	default: return nullptr;
	}
}

void PlayLayer::gdTweenValue(float from, float to, unsigned id, float dur, int ease, float rate)
{
	// GJGameState::tweenValue (:448905): replaces the id's tween
	_gdTweens[id] = GDTween{from, to, dur, 0.f, from, ease, rate, false};
}

void PlayLayer::gdStopTween(unsigned id) { _gdTweens.erase(id); }

void PlayLayer::gdUpdateTweens(float dt)
{
	// GJGameState::updateTweenActions (:451654) + GJValueTween::step: elapsed += dt, t = min(1, elapsed / dur),
	// eased when the easing is > 0, value = from + (to - from) * t; written every step; dropped once done
	for (auto it = _gdTweens.begin(); it != _gdTweens.end();)
	{
		GDTween& tw = it->second;
		if (!tw.done)
		{
			tw.elapsed += dt;
			float t = tw.elapsed >= tw.dur ? 1.f : tw.elapsed / tw.dur;
			if (tw.ease > 0) t = gdEasedValue(t, tw.ease, tw.rate);
			tw.value = tw.from + (tw.to - tw.from) * t;
			tw.done = tw.elapsed >= tw.dur;
		}
		if (float* s = gdTweenSlot(it->first)) *s = tw.value;
		if (tw.done) it = _gdTweens.erase(it);
		else ++it;
	}
}

// GJBaseGameLayer::checkSpawnObjects (:454433): walk the live channel's ordered list from its cursor while player 1 has
// reached the next trigger; firing one can switch the live channel (2900), so it is re-read every time round
void PlayLayer::firePositionTriggers(float dt)
{
	// TODO: GD's walk also ranges the trigger's y (band unconfirmed, do not fit a constant); OpenDash's is x-only
	for (int guard = 0; guard < 1 << 20; ++guard)
	{
		const int ci = (_liveChannel >= 0 && (size_t)_liveChannel < _channelTriggers.size()) ? _liveChannel : 0;
		if (_channelTriggers.empty() || (size_t)ci >= _channelTriggers.size()) break;
		auto& list = _channelTriggers[ci];
		size_t& idx = _channelIndex[ci];
		if (idx >= list.size()) break;
		EffectGameObject* t = list[idx];
		const bool sw = (size_t)ci < _channelAxis.size() && _channelAxis[ci].first;
		const bool rev = (size_t)ci < _channelAxis.size() && _channelAxis[ci].second;
		const float tv = sw ? t->getStartPosition().y : t->getStartPositionX();
		// platformer: posForTime(levelTime) = (t * 311.58, 0) (IDA :454460), so the triggers fire at fixed times
		const float pv = isPlatformer() ? (sw ? 0.f : static_cast<float>(_playTimer) * 311.58f)
										: (sw ? _player1->getPositionY() : _player1->getPositionX());
		if (!(rev ? tv >= pv : tv <= pv)) break;
		++idx;
		if (t->_toggledOn && !t->_wasTriggerActivated) t->triggerActivated(dt);
	}
}

// LevelTools::sortChannelOrderObjects (IDA :120294): position triggers per channel (key 170), sorted by (int)(order 115 +/- pos), then uniqueID.
// Filter is GameObject::isTrigger of the id (2.2091 0x50c9c2), not _isTrigger (also set for invisible non-triggers).
void PlayLayer::buildChannelTriggers()
{
	_channelTriggers.clear();
	_channelIndex.clear();
	int maxChannel = std::max(0, (int)_channelAxis.size() - 1);
	std::vector<EffectGameObject*> all;
	for (GameObject* o : _pObjects)
	{
		if (!o || !GameObject::isTrigger(o->getID())) continue;
		auto* t = dynamic_cast<EffectGameObject*>(o);
		if (!t || t->_spawnTriggered || t->_touchTriggered) continue;
		all.push_back(t);
		maxChannel = std::max(maxChannel, std::clamp(t->pI(170), 0, 9999));
	}
	_channelTriggers.assign(maxChannel + 1, {});
	_channelIndex.assign(maxChannel + 1, 0);
	for (EffectGameObject* t : all)
	{
		int c = t->pI(170);
		if (c < 0 || c > maxChannel) c = 0;
		_channelTriggers[c].push_back(t);
	}
	for (size_t c = 0; c < _channelTriggers.size(); ++c)
	{
		const bool sw = c < _channelAxis.size() && _channelAxis[c].first;
		const bool rev = c < _channelAxis.size() && _channelAxis[c].second;
		std::stable_sort(_channelTriggers[c].begin(), _channelTriggers[c].end(), [&](EffectGameObject* a, EffectGameObject* b) {
			const float av = sw ? a->getStartPosition().y : a->getStartPositionX();
			const float bv = sw ? b->getStartPosition().y : b->getStartPositionX();
			const float ao = a->pF(115), bo = b->pF(115);
			const int ak = static_cast<int>(rev ? ao - av : ao + av);
			const int bk = static_cast<int>(rev ? bo - bv : bo + bv);
			if (ak != bk) return ak < bk;
			return a->_uniqueID < b->_uniqueID;
		});
	}
}

float PlayLayer::gdCameraEdgeValue(int dir)
{
	// :429937: the x (left/right) or y (up/down) of tryGetMainObject(edge group)'s real position, 0 without one
	if (dir < 1 || dir > 4) return 0.f;
	const int group = (int)_cf[225 + dir];
	GameObject* main = tryGetMainObject(group);
	if (!main) return 0.f;
	const Vec2 p = main->getRealPosition();   // vtable +672, as in updateStaticCameraPosToGroup
	return dir <= 2 ? p.x : p.y;
}

void PlayLayer::gdResetStaticCamera(bool x, bool y)
{
	// :448856
	if (x) { gdStopTween(10); gdStopTween(12); _cf[96] = 0.f; _cf[100] = 0.f; _cf[118] = 0.f; _cf[120] = 0.f; _cf[128] = 0.f; }
	if (y) { gdStopTween(11); gdStopTween(13); _cf[97] = 0.f; _cf[101] = 0.f; _cf[119] = 0.f; _cf[121] = 0.f; _cf[129] = 0.f; }
}

void PlayLayer::gdUpdateStaticCameraPos(Vec2 pos, bool x, bool y, bool noTween, float dur, int ease, float rate)
{
	// :450937: from the current camera centre (+1028 + half the zoomed screen - the camera offset)
	_cb576 = false;
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const Vec2 centre = Vec2(_cf[257], _cf[258]) + Vec2(win.x * 0.5f / _cf[82], win.y * 0.5f / _cf[82]) - Vec2(_cf[84], _cf[85]);
	if (x)
	{
		_cf[118] = 1.f;
		_cf[96] = centre.x;
		_cf[100] = 0.f;
		gdStopTween(12);
		_cf[106] = dur;
		_cf[94] = centre.x;
		_cf[104] = std::clamp(_cf[92], -10000.f, 10000.f);
		_cf[98] = pos.x;
	}
	if (y)
	{
		_cf[119] = 1.f;
		_cf[97] = centre.y;
		_cf[101] = 0.f;
		gdStopTween(13);
		_cf[107] = dur;
		_cf[95] = centre.y;
		_cf[105] = std::clamp(_cf[93], -10000.f, 10000.f);
		_cf[99] = pos.y;
	}
	if (!noTween)
	{
		if (dur <= 0.f)
		{
			if (x) { gdStopTween(10); _cf[96] = _cf[98]; }
			if (y) { gdStopTween(11); _cf[97] = _cf[99]; }
		}
		else
		{
			if (x) gdTweenValue(_cf[96], _cf[98], 10, dur, ease, rate);
			if (y) gdTweenValue(_cf[97], _cf[99], 11, dur, ease, rate);
		}
	}
}

void PlayLayer::gdUpdateStaticCameraPosToGroup(int group, bool x, bool y, bool follow, float followEasing, float dur, int ease,
											   float rate, bool smooth, float velMod)
{
	// :451473 - a null tryGetMainObject is a TOTAL no-op (the IDA returns before touching _cf)
	GameObject* main = tryGetMainObject(group);
	if (!main) return;
	// vtable +672 = the real (move-trigger) position, not the node's: an enter effect must not move the camera target
	const Vec2 pos = main->getRealPosition();
	const float fe = followEasing <= 1.f ? 1.f : followEasing;
	if (x)
	{
		_cf[130] = velMod;
		_cf[112] = fe;
		_cf[114] = follow ? 1.f : 0.f;
		_cf[128] = smooth ? 1.f : 0.f;
		_cf[116] = (float)group;
		gdStopTween(21);
		if (_cf[114] != 0.f || _cf[128] != 0.f)
		{
			if (dur > 0.f) { _cf[108] = 0.f; _cf[110] = 0.f; gdTweenValue(0.f, 1.f, 21, dur, ease, rate); }
			else { _cf[108] = 1.f; _cf[110] = 1.f; }
		}
	}
	if (y)
	{
		_cf[131] = velMod;
		_cf[113] = fe;
		_cf[115] = follow ? 1.f : 0.f;
		_cf[117] = (float)group;
		_cf[129] = smooth ? 1.f : 0.f;
		gdStopTween(22);
		if (_cf[115] != 0.f || _cf[129] != 0.f)
		{
			if (dur > 0.f) { _cf[109] = 0.f; _cf[111] = 0.f; gdTweenValue(0.f, 1.f, 22, dur, ease, rate); }
			else { _cf[109] = 1.f; _cf[111] = 1.f; }
		}
	}
	gdUpdateStaticCameraPos(pos, x, y, smooth || follow, dur, ease, rate);
}

void PlayLayer::gdExitStaticCamera(bool x, bool y, float dur, int ease, float rate, bool smooth, float velMod, bool instant)
{
	// :451385
	if (instant)
	{
		if (x) _cb1368 = true;
		if (y) _cb1369 = true;
	}
	if (x && _cf[118] != 0.f)
	{
		_cf[120] = 1.f;
		_cf[118] = 0.f;
		gdStopTween(10);
		_cf[122] = dur;
		_cf[124] = rate;
		_cf[130] = velMod;
		_cf[126] = (float)ease;
		_cf[128] = smooth ? 1.f : 0.f;
		_cf[94] = _cf[96];
		_cf[104] = std::clamp(_cf[92], -10000.f, 10000.f);
	}
	if (y && _cf[119] != 0.f)
	{
		_cf[121] = 1.f;
		_cf[119] = 0.f;
		gdStopTween(11);
		_cf[123] = dur;
		_cf[125] = rate;
		_cf[131] = velMod;
		_cf[129] = smooth ? 1.f : 0.f;
		_cf[127] = (float)ease;
		_cf[95] = _cf[97];
		_cf[105] = std::clamp(_cf[93], -10000.f, 10000.f);
	}
	// (:451467 re-lays the dual ground here; OpenDash's band re-arms its camera Y in the next updateDualGround)
}

void PlayLayer::gdUpdateZoom(float zoom, float dur, int ease, float rate)
{
	// :451250: (0, 3] clamped to [0.4, 3]; 0 or less is 1
	float v8 = zoom;
	if (zoom > 0.f) v8 = zoom >= 3.f ? 3.f : (zoom <= 0.4f ? 0.4f : zoom);
	else v8 = 1.f;
	_cf[83] = v8;
	if (dur <= 0.f) { gdStopTween(14); _cf[82] = v8; }
	else gdTweenValue(_cf[82], v8, 14, dur, ease, rate);
	_cf[165] = dur;
}

void PlayLayer::gdUpdateCameraOffsetX(float v, float dur, int ease, float rate)
{
	_cf[86] = v;   // :449227
	if (dur <= 0.f) { gdStopTween(15); _cf[84] = _cf[86]; }
	else gdTweenValue(_cf[84], v, 15, dur, ease, rate);
}

void PlayLayer::gdUpdateCameraOffsetY(float v, float dur, int ease, float rate)
{
	_cf[87] = v;   // :449265
	if (dur <= 0.f) { gdStopTween(16); _cf[85] = _cf[87]; }
	else gdTweenValue(_cf[85], v, 16, dur, ease, rate);
}

void PlayLayer::gdUpdateScreenRotation(float deg, bool add, bool snap, float dur, int ease, float rate)
{
	// GJBaseGameLayer::updateScreenRotation (:449176) + convertToClosestDirection (180)
	auto closest = [](float v, float a) {
		if (v < -a) v += ceilf(floorf(fabsf(v) / a) * 0.5f) * (a + a);
		else if (v > a) v -= ceilf(floorf(fabsf(v) / a) * 0.5f) * (a + a);
		return v;
	};
	_cf[178] = add ? deg + _cf[178] : deg;
	if (snap)
	{
		_cf[177] = closest(_cf[177], 180.f);
		_cf[178] = closest(_cf[178], 180.f);
	}
	if (dur <= 0.f) { gdStopTween(17); _cf[177] = deg; }
	else gdTweenValue(_cf[177], _cf[178], 17, dur, ease, rate);
}

void PlayLayer::gdResetCamera()
{
	// resetCamera (:451330-451373)
	_gdTweens.clear();
	for (int i : {94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 108, 109, 110, 111, 118, 119, 120, 121, 128, 129,
				  136, 137, 138, 139, 140, 141, 149, 150, 177, 178, 226, 227, 228, 229, 254})
		_cf[i] = 0.f;
	_cf[155] = 0.5f;
	_cf[156] = 10.f;
	_cb1368 = _cb1369 = false;
	_cf[82] = _cf[83] = _cf[164] = 1.f;
	_cf[84] = _cf[85] = _cf[86] = _cf[87] = _cf[90] = _cf[91] = 0.f;
	_cf[145] = 75.f; _cb584 = false;   // restoreDefaultGameplayOffsetX/Y (:430024)
	_cf[147] = 75.f; _cb592 = false;
}

void PlayLayer::gdUpdateCamera(float a2)
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	PlayerObject* P = _player1;
	float v4, v5, v6, v7, v8, v9, v10, v11, v12, v14, CameraEdgeValue;
	float v208[2], v209[2], v210, v211, v212, v213, v214, v215, v216, v217, v218, v219, v220, v221, v222, v223;
	float v225[2], v226[2], v227, v228, v229, v230, v232, v233, v234[2], v235[2], v236, v237;
	float v21, v22, v24, v25, v27, v28, v36, v42, v43, v44, v46, v48, v51, v52, v53, v54, v55, v56, v57, v58, v59, v60;
	float v61, v62, v63, v64, v65, v66, v68, v69, v70, v71, v72, v73, v74, v75, v76, v77, v79, v80, v81, v82, v83;
	float v84, v85, v86, v87, v88, v89, v90, v91, v92, v93, v94, v95, v96, v97, v98, v99, v100, v101, v102, v104, v105, v106;
	float v107, v109, v110, v112, v113, v114, v115, v116, v118, v119, v120, v121, v122, v123, v124, v125, v126, v127, v128;
	float v129, v130, v131, v132, v135, v136, v148, v152, v153, v154, v162, v163, v164, v165, v166, v167, v168, v169;
	float v170, v171, v172, v173, v174, v175, v176, v177, v178, v179, v185, v186, v187, v188, v189, v190, v191, v192, v193;
	float v194, v197, v198, v199, v200, v231[2], v146;
	bool v18, v35, v45, v47, v202, v205;
	int v41, v67, v78, v134, v150, v203, v204, v137, v140;
	const bool platformer = P->m_bIsPlatformer;   // +10734 (*v201)

	v5 = win.x;
	v6 = win.y;
	v4 = _cf[82];
	v7 = v5 / v4;
	v8 = _cf[164];
	v9 = v6 / v4;
	v10 = (int)_cf[227] <= 0 ? -99999.f : gdCameraEdgeValue(2) - v7;
	v11 = (int)_cf[226] <= 0 ? -99999.f : gdCameraEdgeValue(1);
	v12 = (int)_cf[228] <= 0 ? (_maxGameplayY - 150.f) - v9 : gdCameraEdgeValue(3) - v9;
	CameraEdgeValue = gdCameraEdgeValue(4) <= 0.f ? 0.f : gdCameraEdgeValue(4);
	v208[0] = (float)(int)_cf[226]; v208[1] = (float)(int)_cf[229];
	v209[0] = (float)(int)_cf[227]; v209[1] = (float)(int)_cf[228];
	if (_endPortal)   // +2738: the end portal clamps x to portal.x (+2736) - W/zoom - offset
	{
		v14 = (_endPortal->getPositionX() - (v5 / _cf[82])) - _cf[84];
		if (v10 == -99999.f || v14 < v10) { v209[0] = 1.f; v10 = v14; }
	}
	if ((_levelSettings.camClampForce || _freshStart) && !_levelSettings.camClampOff && v11 <= 15.f) v11 = 15.f;
	v210 = v10; v211 = v12;
	v212 = v11; v213 = CameraEdgeValue;
	v205 = P->isCubeLikeMode();
	v18 = P->_isSideways;               // player +1971 (Rotate Gameplay)
	v203 = P->_isGoingLeft ? 1 : 0;     // player +1970 (reversed travel)
	v204 = P->isGravityFlipped() ? 1 : 0;   // +1967
	if (a2 == 0.f) { v214 = 1.f; v215 = 1.f; }   // (+10949 never set in play)
	else
	{
		v214 = (_cb1368 || _cf[120] != 0.f) ? 1.f : 0.f;
		v215 = (_cb1369 || _cf[121] != 0.f) ? 1.f : 0.f;
	}
	if (_cb1036 != v18 && a2 > 0.f)
	{
		if (_cf[118] == 0.f && v214 == 0.f) { _cf[120] = 1.f; _cf[128] = 0.f; _cf[122] = 1.f; _cf[126] = 1.f; _cf[124] = 2.f; }
		if (_cf[119] == 0.f && v215 == 0.f) { _cf[121] = 1.f; _cf[129] = 0.f; _cf[123] = 1.f; _cf[127] = 1.f; _cf[125] = 2.f; }
	}
	if (_cb1368 || _cb1369) { _cf[254] = 0.f; _cb1368 = false; _cb1369 = false; }
	v21 = 1.f;
	v22 = v203 ? -1.f : 1.f;
	if (v18) { v24 = (_cf[147] * v22) / (_cb592 ? 1.f : _cf[82]); v25 = 0.f; }
	else { v25 = (_cf[145] * v22) / (_cb584 ? 1.f : _cf[82]); v24 = 0.f; }
	(void)v21;
	// +852 (camera) -= +408 (last limit delta); += camera offset - last offset (+336 - +360)
	_cf[213] -= _cf[102]; _cf[214] -= _cf[103];
	v27 = 40.f;
	_cf[213] += _cf[84] - _cf[90]; _cf[214] += _cf[85] - _cf[91];
	v216 = v25; v217 = v24;
	v28 = 70.f;
	v218 = P->getPositionX(); v219 = P->getPositionY();
	v220 = P->getPositionX() - P->prevPos().x; v221 = P->getPositionY() - P->prevPos().y;
	v222 = _cf[213]; v223 = _cf[214];
	v225[0] = v5 * 0.5f - 2.f; v225[1] = v6 * 0.5f - 2.f;
	v226[0] = (v5 * 0.5f - (_cf[155] * (v225[0] - 30.f) + 30.f)) * (1.f / _cf[82]);
	v226[1] = (v6 * 0.5f - (_cf[155] * (v225[1] - 30.f) + 30.f)) * (1.f / _cf[82]);
	if (platformer) { v27 = 27.5f; v28 = 55.f; }
	if (P->isGravityFlipped()) std::swap(v27, v28);
	v227 = platformer ? 8.f : 1.f; v228 = 10.f;
	if (v18) { std::swap(v227, v228); goto LABEL_68; }
	if (v204) goto LABEL_68;
	if (_lastGroundedPosCam.y != 105.f || _cf[164] >= _cf[82] || P->_currentGamemode == PlayerGamemodeShip ||
		P->_currentGamemode == PlayerGamemodeUFO || P->_currentGamemode == PlayerGamemodeWave ||
		P->_currentGamemode == PlayerGamemodeSwing)   // PlayerObject::isFlying (:449342+)
		goto LABEL_68;
	v35 = v219 <= (v9 - (90.f / _cf[82]));
	goto LABEL_69;
LABEL_68:
	v35 = false;
LABEL_69:
	v202 = v35;
	if (_cf[82] != _cf[164])
	{
		v36 = (((v5 / v8) * 0.5f) - (v7 * 0.5f)) + v222;
		v222 = v36;
		if (!v35) v223 = v223 + (((v6 / v8) * 0.5f) - (v9 * 0.5f));
		if (platformer)
		{
			if (v18)
			{
				const float v180 = _cf[139];
				if (v180 != 0.f && _cf[119] == 0.f)
				{
					const float v181 = _cf[137], v182 = v181 / v180;
					if (v182 <= 1.f)
					{
						const float v183 = v217 * v182;
						if ((v181 >= 0.f && v183 >= 0.f) || (v181 < 0.f && v183 < 0.f)) { const float v184 = v183 - v181; _cf[137] = v181 + v184; v223 = v223 + v184; }
					}
				}
			}
			else
			{
				const float v37 = _cf[138];
				if (v37 != 0.f && _cf[118] == 0.f)
				{
					const float v38 = _cf[136], v39 = v38 / v37;
					if (v39 <= 1.f)
					{
						const float v40 = v216 * v39;
						if ((v38 >= 0.f && v40 >= 0.f) || (v38 < 0.f && v40 < 0.f)) { const float v161 = v40 - v38; _cf[136] = v38 + v161; v222 = v36 + v161; }
					}
				}
			}
		}
	}
	v41 = 0;
	v229 = v222; v230 = v223;
	while (true)
	{
		v42 = v41 == 1 ? v9 : v7;
		v43 = v42 * 0.5f;
		if (v41)
		{
			if (_cf[119] != 0.f) { v44 = _cf[115]; goto LABEL_91; }
		}
		else if (_cf[118] != 0.f)
		{
			v44 = _cf[114];
			goto LABEL_91;
		}
		goto LABEL_NONSTATIC;
	LABEL_91:
		v45 = v44 != 0.f;
		v46 = v41 ? _cf[129] : _cf[128];
		v47 = v46 != 0.f;
		if (!v45 && v46 == 0.f)
		{
			if (!v41) { v227 = 1.f; goto LABEL_121; }
			v228 = 1.f;
			goto LABEL_123;
		}
		if (v45)
		{
			v48 = v41 ? _cf[117] : _cf[116];
			v232 = 0.f; v233 = 0.f;
			// GJBaseGameLayer::tryGetMainObject (:449869): re-resolved every tick; no object keeps (0, 0)
			GameObject* main = tryGetMainObject((int)v48);
			if (main) { v232 = main->getRealPosition().x; v233 = main->getRealPosition().y; }   // vtable +672 (:449869)
		}
		else { v232 = _cf[98]; v233 = _cf[99]; }
		if (v41)
		{
			v53 = _cf[109];
			v52 = v233;
			if (v53 >= 1.f) { _cf[97] = v233; goto LABEL_527; }
			if (v47) goto LABEL_111;
			if (v53 == _cf[111]) goto LABEL_527;
			v186 = _cf[97];
		}
		else
		{
			v51 = _cf[108];
			v52 = v232;
			if (v51 >= 1.f) { _cf[96] = v232; goto LABEL_534; }
			if (v47) goto LABEL_111;
			if (v51 == _cf[110]) goto LABEL_534;
			v186 = _cf[96];
		}
		v187 = v52 - v186;
		v188 = v41 ? _cf[111] : _cf[110];
		v189 = 1.f - v188;
		v190 = v41 ? _cf[109] : _cf[108];
		v191 = v41 ? _cf[111] : _cf[110];
		v192 = v189 / (v190 - v191);
		v193 = v41 ? _cf[97] : _cf[96];
		v194 = v193 + (v187 / v192);
		if (!v41) { _cf[96] = v194; _cf[110] = _cf[108]; goto LABEL_534; }
		_cf[97] = v194; _cf[111] = _cf[109];
		goto LABEL_527;
	LABEL_111:
		v234[0] = ((_cf[104] * _cf[106]) / 3.f) + _cf[94];
		v234[1] = ((_cf[105] * _cf[107]) / 3.f) + _cf[95];
		v54 = v41 ? _cf[131] : _cf[130];
		v235[0] = v232 + (v54 * (v234[0] - v232));   // lerp(&v232, v234, v54)
		v235[1] = v233 + (v54 * (v234[1] - v233));
		v55 = v41 ? _cf[109] : _cf[108];
		{
			// cubicBezier(p0 = +376, p1 = v234, p2 = v235, p3 = v232, t)
			const float t = v55, u = 1.f - t;
			v236 = ((((_cf[94] * u) * u) * u) + ((((v234[0] * 3.f) * t) * u) * u)) + (((v235[0] * 3.f) * t) * t * u) + ((t * v232) * t) * t;
			v237 = ((((_cf[95] * u) * u) * u) + ((((v234[1] * 3.f) * t) * u) * u)) + (((v235[1] * 3.f) * t) * t * u) + ((t * v233) * t) * t;
		}
		if (v41) _cf[97] = v237;
		else _cf[96] = v236;
		if (!v45) goto LABEL_118;
		if (!v41) goto LABEL_526;
		goto LABEL_528;
	LABEL_534:
		if (!v45) goto LABEL_118;
	LABEL_526:
		v197 = _cf[112]; v198 = _cf[108];
		goto LABEL_529;
	LABEL_527:
		if (!v45) goto LABEL_118;
	LABEL_528:
		v197 = _cf[113]; v198 = _cf[109];
	LABEL_529:
		if ((v197 * v198) > 1.f)
		{
			v199 = v41 ? _cf[113] : _cf[112];
			v200 = v41 ? _cf[109] : _cf[108];
			v56 = v199 * v200;
			goto LABEL_119;
		}
	LABEL_118:
		v56 = 1.f;
	LABEL_119:
		if (!v41) { v227 = v56; goto LABEL_121; }
		v228 = v56;
		goto LABEL_123;
	LABEL_121:
		v57 = _cf[96];
		goto LABEL_131;
	LABEL_123:
		v57 = _cf[97];
		if (_cb688)
		{
			v58 = _cf[99];
			v59 = ((_cf[163] * 0.5f) / _cf[82]) + 90.f;
			if (v58 < v59)
			{
				v60 = _cf[95];
				v61 = v59 - v58;
				v62 = v58 == v60 ? 0.f : v58 - v57;
				if (v58 != v60) v62 = v62 / (v58 - v60);
				v57 = v57 + (v61 * (1.f - v62));
			}
		}
	LABEL_131:
		v63 = v57 - v43;
		v64 = v41 ? _cf[85] : _cf[84];
		v65 = v63 + v64;
	LABEL_141:
		if (!v41) { v229 = v65; goto LABEL_305; }
		v230 = v65;
		goto LABEL_307;

	LABEL_NONSTATIC:
		if (v41 != 1)
		{
			if (!v18) goto LABEL_251;
			v67 = v204;
		}
		else
		{
			if (v202) { v66 = v41 ? _cf[85] : _cf[84]; v65 = v66 + 0.f; goto LABEL_141; }
			if (v18) goto LABEL_251;
			v67 = v204 ^ 1;
		}
		goto LABEL_DEADZONE;
	LABEL_251:
		if (v41)
		{
			v100 = _cf[150];
			v101 = v217;
			_cf[139] = v217;
			if (v100 == 0.f) goto LABEL_255;
			goto LABEL_265;
		}
		v98 = _cf[149];
		v99 = v216;
		_cf[138] = v216;
		if (v98 != 0.f)
		{
		LABEL_263:
			_cf[136] = v99;
			goto LABEL_424;
		}
	LABEL_255:
		if (_cf[82] == _cf[164])
		{
		LABEL_266:
			if (!v41) goto LABEL_267;
		}
		else
		{
			if (!v41)
			{
				if (_cf[136] != _cf[140])
				{
				LABEL_267:
					v102 = _cf[136];
					if (v216 <= v102) { v102 = _cf[136]; goto LABEL_284; }
				LABEL_270:
					v104 = v41 ? v221 : v220;
					v105 = v102 + fabsf(v104);
					v106 = v41 ? v217 : v216;
					if (v105 <= v106)
					{
						v107 = v41 ? _cf[137] : _cf[136];
						v109 = v41 ? v221 : v220;
						v110 = v107 + fabsf(v109);
					LABEL_301:
						v115 = v110;
						if (!v41)
						{
						LABEL_302:
							_cf[136] = v115;
						LABEL_424:
							v162 = v214;
						LABEL_425:
							if (v162 == 0.f)
							{
								if (v41) goto LABEL_431;
							LABEL_430:
								v163 = v218;
							}
							else
							{
								if (!v41) { _cf[136] = v216; goto LABEL_430; }
								_cf[137] = v217;
							LABEL_431:
								v163 = v219;
							}
							v164 = v163 - v43;
							v165 = v41 ? _cf[137] : _cf[136];
							v166 = v164 + v165;
							v167 = v41 ? _cf[85] : _cf[84];
							v168 = v166 + v167;
							if (!v41) { v229 = v168; goto LABEL_305; }
							v230 = v168;
							goto LABEL_307;
						}
					LABEL_303:
						_cf[137] = v115;
					LABEL_440:
						v162 = v215;
						goto LABEL_425;
					}
				LABEL_291:
					if (!v41) { v115 = v216; goto LABEL_302; }
					v115 = v217;
					goto LABEL_303;
				}
			LABEL_260:
				if ((v203 ? 1 : 0) == (_cb1037 ? 1 : 0))
				{
					if (!v41) { v99 = v216; goto LABEL_263; }
					v101 = v217;
				LABEL_265:
					_cf[137] = v101;
					goto LABEL_440;
				}
				goto LABEL_266;
			}
			if (_cf[137] == _cf[141]) goto LABEL_260;
		}
		v102 = _cf[137];
		if (v217 > v102) goto LABEL_270;
	LABEL_284:
		v112 = v41 ? v221 : v220;
		v113 = v102 - fabsf(v112);
		v114 = v41 ? v217 : v216;
		if (v113 >= v114)
		{
			v116 = v41 ? _cf[137] : _cf[136];
			v118 = v41 ? v221 : v220;
			v110 = v116 - fabsf(v118);
			goto LABEL_301;
		}
		goto LABEL_291;

	LABEL_DEADZONE:
		if (v205)
		{
			v69 = v27;
			v68 = v28;
			if (!v41) goto LABEL_156;
		}
		else
		{
			v68 = v41 ? v226[1] : v226[0];
			if (!v41) { v227 = _cf[156]; v69 = v68; goto LABEL_156; }
			v228 = _cf[156];
			v69 = v68;
		}
		v70 = v219;
		v71 = _cf[85];
		goto LABEL_158;
	LABEL_156:
		v70 = v218;
		v71 = _cf[84];
	LABEL_158:
		v72 = v70 + v71;
		v73 = v41 ? v223 : v222;
		if (v72 <= ((v73 + v43) + v68))
		{
			v79 = v41 ? v219 : v218;
			v80 = v41 ? _cf[85] : _cf[84];
			v81 = v79 + v80;
			v82 = v41 ? v223 : v222;
			if (v81 >= ((v82 + v43) - v69)) v78 = 0;
			else
			{
				v83 = v41 ? v219 : v218;
				v84 = (v83 - v43) + v69;
				v85 = v41 ? _cf[85] : _cf[84];
				v86 = v84 + v85;
				if (v41) v230 = v86;
				else v229 = v86;
				v78 = v67;
			}
		}
		else
		{
			v74 = v41 ? v219 : v218;
			v75 = (v74 - v43) - v68;
			v76 = v41 ? _cf[85] : _cf[84];
			v77 = v75 + v76;
			if (v41) v230 = v77;
			else v229 = v77;
			v78 = v67 ^ 1;
		}
		if (!platformer || !v205) goto LABEL_304;
		if (v41) { v87 = _lastGroundedPosCam.y; v88 = _cf[85]; if (v78) goto LABEL_226; }
		else { v87 = _lastGroundedPosCam.x; v88 = _cf[84]; if (v78) goto LABEL_225; }
		v89 = (v87 - v43) + v88;
		if (v67)
		{
			if (!v41)
			{
				if (v89 <= v229 || v222 >= v89 || v218 < v87) goto LABEL_225;
				goto LABEL_223;
			}
			if (v89 > v230 && v223 < v89 && v219 >= v87) goto LABEL_224;
		}
		else
		{
			if (!v41)
			{
				if (v89 >= v229 || v222 <= v89 || v218 > v87) goto LABEL_225;
			LABEL_223:
				v229 = v89;
				v227 = 30.f;
			LABEL_225:
				v90 = v229;
				v91 = v222;
				goto LABEL_227;
			}
			if (v89 < v230 && v223 > v89 && v219 <= v87)
			{
			LABEL_224:
				v230 = v89;
				v228 = 30.f;
			}
		}
	LABEL_226:
		v90 = v230;
		v91 = v223;
	LABEL_227:
		v92 = fabsf(v90 - v91);
		v93 = v41 ? v228 : v227;
		v94 = 30.f - ((v92 / 100.f) * 20.f);
		if (v94 < 30.f)
		{
			if (v93 < v94) goto LABEL_239;
		}
		else if (v93 < 30.f)
		{
			if (v94 >= 30.f) v94 = 30.f;
		LABEL_239:
			if (!v41) goto LABEL_240;
			goto LABEL_241;
		}
		if (!v41)
		{
			v94 = v227;
		LABEL_240:
			v227 = v94;
			v95 = _cf[255];
			goto LABEL_242;
		}
		v94 = v228;
	LABEL_241:
		v228 = v94;
		v95 = _cf[256];
	LABEL_242:
		if (v94 < v95)
		{
			if (v41)
			{
				v97 = v228;
				v96 = _cf[256];
				if (a2 <= 0.f) { v185 = v96 + ((v228 - v96) / 10.f); v228 = v185; goto LABEL_307; }
			}
			else
			{
				v96 = _cf[255];
				v97 = v227;
				if (a2 <= 0.f) { v185 = v96 + ((v227 - v96) / 10.f); v227 = v185; goto LABEL_305; }
			}
			v185 = v96 + ((v97 - v96) / (10.f / a2));
			if (v41) { v228 = v185; goto LABEL_307; }
			v227 = v185;
			goto LABEL_305;
		}
	LABEL_304:
		if (v41) goto LABEL_307;
	LABEL_305:
		v119 = v210;
		if (v119 == -99999.f) goto LABEL_321;
		goto LABEL_308;
	LABEL_307:
		v119 = v211;
	LABEL_308:
		if (v41) { if (v230 > v211) v230 = v211; v120 = v209[1]; }
		else { if (v229 > v210) v229 = v210; v120 = v209[0]; }
		(void)v119;
		v121 = v41 ? v230 : v229;
		v122 = v41 ? v211 : v210;
		if ((v120 > 0.f || platformer) && v121 > (v122 - 60.f))
		{
			if (v41)
			{
				v124 = v230;
				if (v230 < _cf[89] && v230 < v223) goto LABEL_326;
				v169 = v228;
				if (v228 >= 24.f || (v228 == 1.f && _cf[119] != 0.f)) goto LABEL_326;
				v170 = v211;
			}
			else
			{
				v124 = v229;
				if (v229 < _cf[88] && v229 < v222) goto LABEL_322;
				v169 = v227;
				if (v227 >= 24.f || (v227 == 1.f && _cf[118] != 0.f)) goto LABEL_322;
				v170 = v210;
			}
			v171 = 1.f - ((v170 - v124) / 60.f);
			v172 = v41 ? v228 : v227;
			v173 = v169 + (v171 * (24.f - v172));
			if (v41) { v228 = v173; goto LABEL_326; }
			v227 = v173;
		}
		else
		{
		LABEL_321:
			if (v41) goto LABEL_326;
		}
	LABEL_322:
		v123 = v212;
		goto LABEL_327;
	LABEL_326:
		v123 = v213;
	LABEL_327:
		if (v123 == -99999.f) goto LABEL_340;
		if (v41) { if (v230 < v213) v230 = v213; v125 = v208[1]; }
		else { if (v229 < v212) v229 = v212; v125 = v208[0]; }
		if (v125 <= 0.f && !platformer) goto LABEL_340;
		v126 = v41 ? v230 : v229;
		v127 = v41 ? v213 : v212;
		if (v126 >= (v127 + 60.f)) goto LABEL_340;
		if (v41) break;
		v174 = v229;
		if (v229 <= _cf[88] || v229 <= v222)
		{
			v175 = v227;
			if (v227 < 24.f && (v227 != 1.f || _cf[118] == 0.f)) { v176 = v212; goto LABEL_488; }
		}
	LABEL_341:
		v41 = 1;
		continue;
	LABEL_488:
		v177 = 1.f - ((v174 - v176) / 60.f);
		v178 = v41 ? v228 : v227;
		v179 = v175 + (v177 * (24.f - v178));
		if (!v41) { v227 = v179; goto LABEL_341; }
		v228 = v179;
	LABEL_340:
		if (!v41) goto LABEL_341;
		goto LABEL_POST;
	}
	// (break: the Y axis below the bottom limit + 60)
	v174 = v230;
	if (!(v230 > _cf[89] && v230 > v223))
	{
		v175 = v228;
		if (!(v228 >= 24.f || (v228 == 1.f && _cf[119] != 0.f)))
		{
			v176 = v213;
			v177 = 1.f - ((v174 - v176) / 60.f);
			v178 = v228;
			v179 = v175 + (v177 * (24.f - v178));
			v228 = v179;
		}
	}
LABEL_POST:
	_cf[88] = v229; _cf[89] = v230;
	if (v215 == 0.f)
	{
		v128 = _cf[254];
		if (v128 > 0.f) { v228 = 30.f; _cf[254] = v128 - (a2 / 60.f); }
	}
	else { v228 = 1.f; _cf[254] = 0.f; }
	if (v214 != 0.f) v227 = 1.f;
	auto limitCamera = [&](float& x, float& y) {   // limitCamera (:430885)
		if (v210 > 0.f && x > v210) x = v210;
		if (v211 > 0.f && y > v211) y = v211;
		const float yy = y;
		if (x < v212) x = v212;
		if (yy < v213) y = v213;
	};
	limitCamera(v229, v230);
	v129 = v227; v130 = v229;
	if (v227 > 1.f) { if (a2 > 0.f) v129 = v227 / a2; v130 = v222 + ((v229 - v222) / v129); }
	v131 = v228; v222 = v130; v132 = v230;
	if (v228 > 1.f) { if (a2 > 0.f) v131 = v228 / a2; v132 = v223 + ((v230 - v223) / v131); }
	v223 = v132;
	_cf[255] = v227; _cf[256] = v228;
	limitCamera(v222, v223);
	// (:450835-450849 mirror flip: OpenDash's own)
	v231[0] = _cf[257] - v222; v231[1] = _cf[258] - v223;
	// exiting a static camera: the offset from where it was lerps back to 0 (tweens 12/13), or rides a Bezier
	v134 = 0;
	if (_cf[120] != 0.f)
	{
		v135 = _cf[122];
		v136 = v231[0];
		_cf[120] = 0.f;
		_cf[100] = v136;
		if (v135 > 0.f)
		{
			if (_cf[128] != 0.f) goto LABEL_367;
			v148 = _cf[126];
			v150 = 12;
			goto LABEL_393;
		}
		goto LABEL_384;
	}
	while (true)
	{
		v146 = 0.f;
		if (!(v134 ? _cf[119] == 0.f : _cf[118] == 0.f)) break;
		if (v134)
		{
			if (_cf[129] != 0.f)
			{
				if (_cf[109] < 1.f) goto LABEL_402;
				_cf[129] = 0.f;
				goto LABEL_414;
			}
			break;
		}
		if (_cf[128] == 0.f)
		{
		LABEL_382:
			v134 = 1;
			if (_cf[121] != 0.f)
			{
				v135 = _cf[123];
				v136 = v231[1];
				_cf[121] = 0.f;
				_cf[101] = v136;
				if (v135 > 0.f)
				{
					if (_cf[129] == 0.f)
					{
						v148 = _cf[127];
						v150 = 13;
					LABEL_393:
						v152 = v134 ? _cf[125] : _cf[124];
						gdTweenValue(v136, 0.f, (unsigned)v150, v135, (int)v148, v152);
					}
					else
					{
					LABEL_367:
						v137 = v134 ? 13 : 12;
						gdStopTween((unsigned)v137);
						float v139, v141;
						if (v134) { _cf[109] = 0.f; v139 = _cf[123]; _cf[133] = _cf[101]; v140 = 22; v141 = _cf[127]; }
						else { _cf[108] = 0.f; v139 = _cf[122]; _cf[132] = _cf[100]; v140 = 21; v141 = _cf[126]; }
						const float v144 = v134 ? _cf[125] : _cf[124];
						gdTweenValue(0.f, 1.f, (unsigned)v140, v139, (int)v141, v144);
					}
					if (!v134) continue;
				}
				else
				{
				LABEL_384:
					gdStopTween(v134 ? 13u : 12u);
					if (!v134) { _cf[100] = 0.f; continue; }
					_cf[101] = 0.f;
				}
			}
			continue;   // (v145 = +119; goto LABEL_379)
		}
		if (_cf[108] >= 1.f) { _cf[128] = 0.f; goto LABEL_412; }
	LABEL_402:
		v234[0] = ((_cf[104] * _cf[122]) / 3.f) + _cf[132];
		v234[1] = ((_cf[105] * _cf[123]) / 3.f) + _cf[133];
		v153 = v134 ? _cf[131] : _cf[130];
		v235[0] = 0.f + (v153 * (v234[0] - 0.f));   // lerp(&zero, v234, v153)
		v235[1] = 0.f + (v153 * (v234[1] - 0.f));
		v154 = v134 ? _cf[109] : _cf[108];
		{
			const float t = v154, u = 1.f - t;   // cubicBezier(+528, v234, v235, zero, t)
			v236 = ((((_cf[132] * u) * u) * u) + ((((v234[0] * 3.f) * t) * u) * u)) + (((v235[0] * 3.f) * t) * t * u);
			v237 = ((((_cf[133] * u) * u) * u) + ((((v234[1] * 3.f) * t) * u) * u)) + (((v235[1] * 3.f) * t) * t * u);
		}
		if (!v134)
		{
			v146 = v236;
		LABEL_412:
			_cf[100] = v146;
			goto LABEL_382;
		}
		v146 = v237;
	LABEL_414:
		_cf[101] = v146;
		break;
	}
	if (!v134) goto LABEL_382;   // (unreachable shape kept from the decompile: the loop leaves with v134 = 1)
	v232 = v222; v233 = v223;
	v222 += _cf[100]; v223 += _cf[101];
	limitCamera(v222, v223);
	_cf[102] = v222 - v232; _cf[103] = v223 - v233;
	_cf[213] = v222; _cf[214] = v223;
	_cb1036 = v18;
	_cf[164] = _cf[82];
	_cb1037 = v203 != 0;
	_cf[92] = (_cf[213] - _cf[257]) * 240.f; _cf[93] = (_cf[214] - _cf[258]) * 240.f;
	_cf[257] = _cf[213]; _cf[258] = _cf[214];
	_cf[168] = (v223 + (v9 * 0.5f)) - _cf[85];
	_cf[90] = _cf[84]; _cf[91] = _cf[85];
	_cf[140] = _cf[138]; _cf[141] = _cf[139];
	_cf[149] = 0.f; _cf[150] = 0.f;
	(void)v6;
}


// ============================================ GD 2.2 ShaderLayer (GDShaderLayer.h) ============================================
float GDShaderLayer::easeFn(float t, int ease, float rate) { return PlayLayer::gdEasedValue(t, ease, rate); }

// GJBaseGameLayer::triggerShaderCommand (:422254); fNNN / bNNN are ShaderGameObject's fields at +NNN, read from their keys
// (customObjectSetup :308798)
void PlayLayer::triggerShaderCommand(EffectGameObject* o)
{
	auto& S = _shader;
	auto f = [o](int k) { return o->pF(k); };
	auto b = [o](int k) { return o->pB(k); };
	const float f409 = f(175), f410 = f(176), f411 = f(191), f412 = f(177), f413 = f(179), f414 = f(180), f415 = f(189),
				f416 = f(181), f417 = f(182), f418 = f(290), f419 = f(291), f421 = f(183), f422 = f(512);
	const bool b1680 = b(184), b1692 = b(185), b1693 = b(186), b1694 = b(187), b1695 = b(188), b1696 = b(190),
			   b1697 = b(194), b1698 = b(515), b1699 = b(192), b1708 = b(513), b1709 = b(514);
	const float dur = f(10), rate = f(85);
	const int ease = o->pI(30);
	const int d319 = o->rg(o->pI(51)), d320 = o->pI(71);
	// (GD clamps negative targets to 0 only in the editor without playtest, :422286)
	const int v5 = b(138) ? -1 : b(200) ? -2 : b(201) ? -3 : d319;
	switch (o->getID())
	{
	case 2904: S.updateZLayer(o->pI(196), o->pI(197), b1695); if (b1699) S.resetAllShaders(); break;
	case 2905: S.triggerShockWave(f409, f414, f410, f413, f416, f417, f412, b1680, f421, f418, f419, v5, b1695, b1696, b1709, f411, f422, b1708, dur, ease, rate); break;
	case 2907: S.triggerShockLine(f409, f414, b1693, b1692, b1694, b1680, f410, f413, f416, f417, f412, f418, v5, b1695, b1696, b1709, f422, b1708, dur, ease, rate); break;
	case 2909: S.triggerGlitch(dur, f410, f409, f413, f411, f416, f417, b1709); break;
	case 2910:
		if (b1695) S.triggerChromaticX(dur, f414, ease, rate, b1709);
		if (b1696) S.triggerChromaticY(dur, f415, ease, rate, b1709);
		break;
	case 2911: S.triggerChromaticGlitch(!b1699, dur, f409, f410, f414, f413, f411, f415, ease, rate, b1709, b1697); break;
	case 2912:
		if (b1695) S.triggerPixelateX(dur, f414, b1697, b1698, ease, rate, b1709);
		if (b1696) S.triggerPixelateY(dur, f415, b1697, b1698, ease, rate, b1709);
		break;
	case 2913: S.triggerLensCircle(dur, f413, f416, f410, v5, d320, f418, f419, ease, rate, b1709); break;
	case 2914: S.triggerRadialBlur(dur, f413, f410, f416, d320, f418, f419, b1695, v5, ease, rate, b1698); break;
	case 2915:
		if (b1695) S.triggerMotionBlurX(dur, f414, f410, f416, v5, f411, b1697, d320, ease, rate, b1709, b1698);
		if (b1696) S.triggerMotionBlurY(dur, f415, f410, f416, v5, f411, b1697, d320, ease, rate, b1709, b1698);
		break;
	case 2916: S.triggerBulge(dur, f410, f418, f419, f414, b1695 ? v5 : 0, ease, rate, b1709); break;
	case 2917:
		if (b1696) S.triggerPinchX(dur, f414, f418, f422, f413, b1695, v5, ease, rate, b1709);
		if (b1697) S.triggerPinchY(dur, f415, f419, f422, f413, b1695, v5, ease, rate, b1709);
		break;
	case 2919: S.triggerGrayscale(dur, f410, b1695, b1696 ? d319 : -1, ease, rate); break;
	case 2920: S.triggerSepia(dur, f410, ease, rate); break;
	case 2921: S.triggerInvertColor(dur, f410, f413, f414, f415, b1695, b1696, b1697, ease, rate); break;
	case 2922: S.triggerHueShift(dur, f410, ease, rate); break;
	case 2923: S.triggerColorChange(dur, f410, f411, f409, f413, f414, f415, ease, rate); break;
	case 2924:
		if (b1695) S.triggerSplitScreenCols(dur, f414, ease, rate);
		if (b1696) S.triggerSplitScreenRows(dur, f415, ease, rate);
		break;
	default: break;
	}
}

// GJBaseGameLayer::positionForShaderTarget (:424325): -1 player 1, -2 player 2 (player 1 unless dual), else
// tryGetMainObject(group)'s real position; no object -> (0, 0)
ax::Vec2 PlayLayer::positionForShaderTarget(int t)
{
	if (t == -1 || (t == -2 && !_isDualMode)) return _player1->getPosition();
	if (t == -2) return _player2->getPosition();
	GameObject* main = tryGetMainObject(t);
	return main ? main->getRealPosition() : ax::Vec2(0.f, 0.f);
}
// GJBaseGameLayer::speedForShaderTarget (:424376): the target's move since the last frame
ax::Vec2 PlayLayer::speedForShaderTarget(int t)
{
	if (t == -1 || (t == -2 && !_isDualMode)) return _player1->getPosition() - _player1->prevPos();
	if (t == -2) return _player2->getPosition() - _player2->prevPos();
	return ax::Vec2(0.f, 0.f);   // (group targets: GameObject::getLastPosition - not tracked here yet)
}

// GJBaseGameLayer::updateShaderLayer (:424443)
void PlayLayer::updateShaderLayer(float dt)
{
	auto& S = _shader;
	auto active = [this](int id) -> GDColor3 {
		auto it = _colorChannels.find(id);
		const ax::Color32 c = it != _colorChannels.end() ? it->second.shown() : ax::Color32::white;
		return GDColor3{c.r, c.g, c.b};
	};
	S.m_grayscaleTint = S.m_grayscaleTintChannel > 0 ? active(S.m_grayscaleTintChannel) : GDColor3{255, 255, 255};
	S.m_blurRefColor = S.m_blurRefChannel > 0 ? active(S.m_blurRefChannel) : GDColor3{m_pBG->getColor().r, m_pBG->getColor().g, m_pBG->getColor().b};
	if (S.m_radialBlurTarget && S.m_radialBlurTargetID) S.m_radialBlurCenter = positionForShaderTarget(S.m_radialBlurTargetID);
	if (S.m_pinchTargetEnabledX && S.m_pinchTargetIDX) S.m_pinchCenter.x = positionForShaderTarget(S.m_pinchTargetIDX).x;
	if (S.m_pinchTargetEnabledY && S.m_pinchTargetIDY) S.m_pinchCenter.y = positionForShaderTarget(S.m_pinchTargetIDY).y;
	if (S.m_shockWaveTargetID) S.updateShockWaveCenter(positionForShaderTarget(S.m_shockWaveTargetID));
	if (S.m_shockLineTargetID) S.updateShockLineCenter(positionForShaderTarget(S.m_shockLineTargetID));
	if (S.m_lensCircleTargetID) S.m_lensCircleCenter = positionForShaderTarget(S.m_lensCircleTargetID);
	if (S.m_bulgeTargetID) S.m_bulgeCenter = positionForShaderTarget(S.m_bulgeTargetID);
	if (S.m_lensCircleTintChannel > 0)
	{
		S.m_lensCircleTint = active(S.m_lensCircleTintChannel);
		auto it = _colorChannels.find(S.m_lensCircleTintChannel);
		S.m_lensCircleAdditive = it != _colorChannels.end() && it->second._blending;
	}
	else
	{
		S.m_lensCircleTint = GDColor3{0, 0, 0};
		S.m_lensCircleAdditive = false;
	}
	S.updateMotionBlurSpeedX(S.m_motionBlurTargetIDX ? speedForShaderTarget(S.m_motionBlurTargetIDX).x : 0.f, dt * 60.f);
	S.updateMotionBlurSpeedY(S.m_motionBlurTargetIDY ? speedForShaderTarget(S.m_motionBlurTargetIDY).y : 0.f, dt * 60.f);
	S.update(dt);
	S.m_objectLayerScale = cameraZoom();
	S.m_toNode = [this](ax::Vec2 p) { return _objectLayer->convertToWorldSpace(p); };
	S.performCalculations();
	// the ShaderLayer is in the scene exactly while some shader is in use (the reparenting tail, :424690-424800)
	const bool wasVisible = S.m_visible;
	S.m_visible = S.m_usesShaders;
	// GD reparents the object layer's children into the shader containers only when the z layer is dirty (:424780): an
	// effect added to the object layer after that stays below the shader
	if (S.m_visible && (S.m_zLayerDirty || !wasVisible))
	{
		// (retained until the next reparent, so a new node at a freed member's address is not taken for a member)
		_shaderSnapshot.clear();
		_shaderSnapshotKeep.clear();
		for (ax::Node* c : _objectLayer->getChildren())
		{
			_shaderSnapshot.insert(c);
			_shaderSnapshotKeep.pushBack(c);
		}
		_shaderSnapshotVer++;
	}
	else if (!S.m_visible && !_shaderSnapshot.empty())
	{
		_shaderSnapshot.clear();
		_shaderSnapshotKeep.clear();
		_shaderSnapshotVer++;
	}
	S.m_zLayerDirty = false;
}

// The GD z order of an object-layer child: the player stack (L 9, z field 0) by its exact GD z, everything else by
// its band's shader layer (packLocalZ: L = adjusted z layer + 5; a blending bucket belongs to the layer above it).
static int gdZOrderOfObjectChild(ax::Node* n)
{
	// the object layer's key IS GD's z order (BaseGameLayer::packGdZ); gradients carry theirs
	if (n->getTag() == GDGradientLayer::kTag) return static_cast<GDGradientLayer*>(n)->m_gdZ;
	return BaseGameLayer::gdZOfKey(n->getLocalZOrder());
}

// A node GD adds straight to its object layer (player stack, streaks, circles, claimed particles - packGdZ(z, 0, 0)), as
// opposed to an object sprite (inside a batch node in GD, reparented as a whole) or a gradient.
static bool isLooseEffectChild(ax::Node* n)
{
	// (the cheap key tests first, the dynamic_cast last)
	if (n->getTag() == GDGradientLayer::kTag) return false;
	const int key = n->getLocalZOrder();
	if ((key & 0x7FFFF) != 262144) return false;   // (packGdZ(z, 0, 0): z order 0)
	const int z = BaseGameLayer::gdZOfKey(key);
	if (!((z >= 39 && z <= 61) || z == -3 || z == -2 || z == 0 || z == 4 || z == 5 || z == 100)) return false;
	return dynamic_cast<GameObject*>(n) == nullptr;
}

// GD's addChild on its PlayLayer: the layer never moves there, so the child is in screen space (see _screenChildren);
// OpenDash's own camera-moved children come through BaseGameLayer::addWorldChild
void PlayLayer::addChild(ax::Node* child, int localZOrder, int tag)
{
	BaseGameLayer::addChild(child, localZOrder, tag);
	if (!_addingWorld)
	{
		_screenChildren.emplace_back(child);
	}
}

void PlayLayer::addChild(ax::Node* child, int localZOrder, std::string_view name)
{
	BaseGameLayer::addChild(child, localZOrder, name);
	if (!_addingWorld)
	{
		_screenChildren.emplace_back(child);
	}
}

// GJBaseGameLayer::visit -> ShaderLayer::visit (PC 0x488a60): the layers in [min, max] render into the frame-sized RT,
// which then draws with GD's shader; below / above draw around it in the usual order
void PlayLayer::visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags)
{
	if (_loadingObjects) return;   // half-built: nothing to draw yet
	if (_visPending)
	{
		// (Draw Divide: the skipped loops' deltas are all in _visSkipDt, so none of _lastFrameDt's on top)
		const float last = _lastFrameDt;
		_lastFrameDt = 0.f;
		updateVisibility();
		_lastFrameDt = last;
	}
	// _screenChildren are drawn in screen space: undo the layer's camera transform P, A = T^-1 x P^-1 x T
	// (Axmol applies the additional transform in the child's space).
	if (!_screenChildren.empty())
	{
		const ax::Mat4 undo = getNodeToParentTransform().getInversed();
		std::erase_if(_screenChildren, [this](const ax::RefPtr<ax::Node>& n) { return n->getParent() != this; });
		for (const auto& n : _screenChildren)
		{
			n->setAdditionalTransform(nullptr);
			const ax::Mat4 t = n->getNodeToParentTransform();
			const ax::Mat4 a = t.getInversed() * undo * t;
			n->setAdditionalTransform(&a);
		}
	}
	struct ParkPool { ~ParkPool() { OdPool::get().park(); } } parkPool;   // (the frame's last parallel work: OdPool::park)
	flushPendingRotations();       // (the parallel move kernel's turns: their node notifications)
	GameObject::flushAllXform();   // objects moved / scaled / turned this frame but not updated (lazy transform)
	auto& S = _shader;
	if (!S.m_visible || !_shaderRender.ok || !_visible)
	{
		BaseGameLayer::visit(renderer, parentTransform, parentFlags);
		return;
	}
	const int minL = S.m_minBlendingLayer, maxL = S.m_maxBlendingLayer;
	int minZ = gdMinZOrderForShaderZ(minL), maxZ = gdMaxZOrderForShaderZ(maxL);
	if (S.m_noPlayerParticles)   // :424707: keep the player's particles (39) / top particles (61) out of a player-only range
	{
		if (minL == 8) minZ = 40;
		if (maxL == 8) maxZ = 60;
	}
	// 0 below, 1 inside, 2 above, for PlayLayer's own children by shader layer (BG 1, ground 13, the HUD etc. outside)
	auto band = [&](int l) { return l < minL ? 0 : (l <= maxL ? 1 : 2); };
	auto layerOf = [&](ax::Node* c) { return (c == m_pBG || c == _gradScreenBelow) ? 1 : c == cameraFollow ? 13 : 99; };

	const uint32_t flags = processParentFlags(parentTransform, parentFlags) | FLAGS_TRANSFORM_DIRTY;
	_director->pushMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
	_director->loadMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW, _modelViewTransform);
	sortAllChildren();
	auto* ol = static_cast<GDRangeNode*>(_objectLayer);
	// each object-layer child's pass (0 below, 1 inside, 2 above), once for the three passes
	auto bandOf = [&](ax::Node* n) {
		const int z = gdZOrderOfObjectChild(n);
		int b = z < minZ ? 0 : (z <= maxZ ? 1 : 2);
		// a loose effect child added since the last reparent stays in the base container: under the shader, or inside it
		// when the range starts at layer 1 (:424851). The ghost copies are added one by one in GD: always fresh.
		if (isLooseEffectChild(n) && ((_player1 && n == _player1->_ghostTrail) || (_player2 && n == _player2->_ghostTrail) || !_shaderSnapshot.count(n)))
			b = minL <= 1 ? 1 : 0;
		return b;
	};
	ol->sortAllChildren();
	// (recomputed only when something bandOf reads changed: the children / their z, the range, the snapshot, the ghosts)
	const OlBandsKey bandsKey{ol->structureEpoch(), _shaderSnapshotVer, static_cast<size_t>(ol->getChildrenCount()), minZ, maxZ, minL,
							  _player1 ? _player1->_ghostTrail : nullptr, _player2 ? _player2->_ghostTrail : nullptr};
	if (!(bandsKey == _olBandsKey) || _olBands.size() != ol->getChildrenCount())
	{
		_olBandsKey = bandsKey;
		_olBands.resize(ol->getChildrenCount());
		// (each child's band is pure reads: on the pool for a big layer)
		const auto& kids = ol->getChildren();
		const size_t nk = kids.size();
		if (nk >= 4096 && OdPool::get().threads() > 1)
			OdPool::get().run(nk, 1024, [&](size_t b0, size_t e0) {
				for (size_t k = b0; k < e0; k++) _olBands[k] = (uint8_t)bandOf(kids.at(k));
			});
		else
		{
			size_t i = 0;
			for (ax::Node* n : kids) _olBands[i++] = (uint8_t)bandOf(n);
		}
	}
	auto pass = [&](int which, const ax::Mat4& mv) {
		for (auto* c : _children)
		{
			if (c == _objectLayer)
			{
				ol->bands = &_olBands;
				ol->band = (uint8_t)which;
				ol->filter = [&](ax::Node* n) { return bandOf(n) == which; };   // (if the children changed meanwhile)
				c->visit(renderer, mv, flags);
				ol->bands = nullptr;
				ol->filter = nullptr;
			}
			else if (band(layerOf(c)) == which)
				c->visit(renderer, mv, flags);
		}
	};
	pass(0, _modelViewTransform);
	// ShaderLayer::visit: savedCameraRotation = the target layer's rotation (the camera angle, :434065); no pixelate
	S.m_pixelOffset = ax::Vec2(0.f, 0.f);
	S.m_savedCameraRotation = cameraAngle();
	S.updateEffectOffsets(S.m_pixelOffset + ax::Vec2(S.m_targetTextureSizeExtra.width, S.m_targetTextureSizeExtra.height) * 0.5f);
	S.preSplitScreenShader();
	// Pixelate (2912), ShaderLayer::prePixelateShader (2.2081 0x4860a0): the content is drawn scaled by textureScale into
	// the target's corner, sampled unfiltered, and the shader sprite scaled back. GD's pixel-grid snap is not ported.
	const bool pix = S.m_pixelatePixelating && S.m_textureScaleX > 0.f && S.m_textureScaleY > 0.f;
	ax::Mat4 contentMV = _modelViewTransform;
	if (pix)
	{
		ax::Mat4 sc;
		ax::Mat4::createScale(S.m_textureScaleX, S.m_textureScaleY, 1.f, &sc);
		contentMV = sc * _modelViewTransform;
	}
	if (_shaderRender.pixelating != pix)
	{
		_shaderRender.pixelating = pix;
		auto* tex = _shaderRender.rt->getSprite()->getTexture();
		if (pix) tex->setAliasTexParameters();
		else tex->setAntiAliasTexParameters();
	}
	_shaderRender.sprite->setScale(_shaderRender.baseScale.x / (pix ? S.m_textureScaleX : 1.f),
								   _shaderRender.baseScale.y / (pix ? S.m_textureScaleY : 1.f));
	// (the sprite keeps its bottom-left anchor: the scaled content sits at the canvas origin on every backend; on a
	// top-down target that is the texture's last rows, which gd_shader.frag's gdTc maps with 1 - v)
	_shaderRender.rt->beginWithClear(0.f, 0.f, 0.f, 0.f);
	pass(1, contentMV);
	_shaderRender.rt->end();
	_shaderRender.push(S);
	_shaderRender.sprite->visit(renderer, parentTransform, FLAGS_TRANSFORM_DIRTY);
	pass(2, _modelViewTransform);
	_director->popMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
}

void PlayLayer::dumpShaderState(const std::string& file)
{
	auto& S = _shader;
	std::string u;
	for (const auto& [name, v] : S.uniforms)
	{
		std::string vals;
		for (size_t k = 0; k < v.size(); k++) vals += fmt::format("{}{:.7g}", k ? "," : "", v[k]);
		if (!u.empty()) u += ",";
		u += fmt::format("\"{}\":[{}]", name, vals);
	}
	auto sz = [](ax::Size s) { return fmt::format("[{:.4f},{:.4f}]", s.width, s.height); };
	std::string gr;
	for (auto& [gid, g] : _gradientLayers)
	{
		std::string vs, cs;
		for (int i = 0; i < 4; i++)
		{
			vs += fmt::format("{}[{:.3f},{:.3f}]", i ? "," : "", g->m_verts[i].x, g->m_verts[i].y);
			cs += fmt::format("{}[{:.4f},{:.4f},{:.4f},{:.4f}]", i ? "," : "", g->m_colors[i].r, g->m_colors[i].g, g->m_colors[i].b, g->m_colors[i].a);
		}
		if (!gr.empty()) gr += ",";
		gr += fmt::format("{{\"id\":{},\"visible\":{},\"parent\":{},\"z\":{},\"layer\":{},\"blend\":{},\"pos\":[{:.3f},{:.3f}],"
						  "\"scale\":[{:.5f},{:.5f}],\"size\":[{:.2f},{:.2f}],\"verts\":[{}],\"cols\":[{}],\"trigger\":{}}}",
						  g->m_gradientID, g->isVisible() ? 1 : 0, g->getParent() ? 1 : 0, g->m_gdZ, g->m_layer, g->m_blendMode,
						  g->getPositionX(), g->getPositionY(), g->getScaleX(), g->getScaleY(), g->getContentSize().width,
						  g->getContentSize().height, vs, cs, g->m_trigger ? 1 : 0);
	}
	const std::string s = fmt::format(
		"{{\"visible\":{},\"parent\":{},\"minLayer\":{},\"maxLayer\":{},\"noPlayerParticles\":{},\"usesShaders\":{},\"time\":{:.6f},"
		"\"textureScale\":[{:.5f},{:.5f}],\"timeMult\":{:.6f},\"scaleFactor\":{:.6f},\"aspect\":{:.6f},\"screenSize\":{},"
		"\"targetTextureSize\":{},\"savedCamRot\":{:.4f},\"gradients\":[{}],\"uniforms\":{{{}}}}}",
		S.m_visible ? 1 : 0, S.m_visible ? 1 : 0, S.m_minBlendingLayer, S.m_maxBlendingLayer, S.m_noPlayerParticles ? 1 : 0,
		S.m_usesShaders ? 1 : 0, S.m_time, S.m_textureScaleX, S.m_textureScaleY, S.m_shockWaveTimeMult, S.m_scaleFactor,
		S.m_aspectRatio, sz(S.m_screenSize), sz(S.m_targetTextureSize), S.m_savedCameraRotation, gr, u);
	if (FILE* fp = std::fopen(file.c_str(), "wb"))
	{
		std::fwrite(s.data(), 1, s.size(), fp);
		std::fclose(fp);
	}
}


// ============================================ GD 2.2 gradient trigger (GDGradientLayer.h) ============================================
// the packed object-layer key for a gradient at GD z order `gdZ`
static int gradientObjectKey(int layer, int gdZ, int cz)
{
	// added to the object layer at its GD z order (triggerGradientCommand :436480), after the batches already there
	(void)layer;
	(void)cz;
	return BaseGameLayer::packGdZ(gdZ, 0, 0);
}

// GJBaseGameLayer::triggerGradientCommand (:436326); keys from GradientTriggerObject customObjectSetup (:300278):
// 202 layer (min 1), 174 blending, 209 id, 203-206 U/D/L/R groups, 207 vertex mode, 208 disable, 508 disable all, 456 preview opacity.
void PlayLayer::triggerGradientCommand(EffectGameObject* o)
{
	if (o->pB(508))
	{
		resetGradientLayers();
		return;
	}
	const int id = std::min(o->pI(209), 999);
	GDGradientLayer*& g = _gradientLayers[id];
	if (!g)
	{
		g = GDGradientLayer::create();
		g->retain();
		g->m_gradientID = id;
	}
	if (o->pB(208))
	{
		g->removeFromParentAndCleanup(false);
		g->m_trigger = nullptr;
		return;
	}
	g->m_trigger = o;
	g->m_mainChannel = o->_mainColorChannel > 0 ? o->_mainColorChannel : 0;
	g->m_secChannel = o->_secColorChannel > 0 ? o->_secColorChannel : 0;
	const int blend = (int)std::atof(o->_props.count(174) ? o->_props.at(174).c_str() : "0");
	g->m_blendMode = blend;
	bool premul = false;
	if (blend == 2) { g->setBlend(774, 771); premul = true; }
	else if (blend == 3) { g->setBlend(775, 769); premul = true; }
	else g->setBlend(770, blend == 1 ? 1 : 771);
	g->m_premultiply = premul;
	const int layer = std::max(1, o->pI(202));
	g->m_layer = layer;
	int base = gdMaxZOrderForShaderZ(layer);
	if (layer == 2) base = -14;
	else if (layer == 13) base = 46;
	else if (layer == 14) base = 56;
	else if (layer == 1) base = -54;
	int cz = o->_zOrder;   // getObjectZOrder: the custom z order, else the object's default
	cz = std::clamp(cz, -5, 5);
	const int z = base + cz;
	g->m_gdZ = z;
	g->m_objectSpace = !(layer == 1 || layer == 2 || layer == 13 || layer == 14 || layer == 15);
	// the parent (the node of that shader layer) and the z inside it
	ax::Node* parent;
	int localZ;
	if (g->m_objectSpace)
	{
		parent = _objectLayer;
		localZ = gradientObjectKey(layer, z, cz);
	}
	else if (layer <= 2)
	{
		parent = _gradScreenBelow;
		localZ = z;               // (BG -60 / MG -39 in GD's parent: both below the object layer here)
	}
	else
	{
		parent = cameraFollow;    // grounds at z 1 here, z 40 in GD
		localZ = layer == 15 ? 1000 + cz : z - 39;
	}
	if (g->getParent() == parent)
		parent->reorderChild(g, localZ);
	else
	{
		g->removeFromParentAndCleanup(false);
		parent->addChild(g, localZ);
	}
}

void PlayLayer::resetGradientLayers()
{
	for (auto& [id, g] : _gradientLayers)
	{
		g->removeFromParentAndCleanup(false);
		g->m_trigger = nullptr;
		g->m_objectSpace = false;
		g->setVisible(false);
	}
}

// GJBaseGameLayer::updateGradientLayers (:423485)
void PlayLayer::updateGradientLayers()
{
	if (_gradientLayers.empty()) return;
	const ax::Size win = Director::getInstance()->getVisibleSize();
	// the object layer's visible rect (object coords) and a screen-diagonal circle around its centre
	const float zoom = cameraZoom();
	const ax::Vec2 camBL = m_obCamPos;   // -objectLayerPos / scale
	const ax::Vec2 camTR = camBL + ax::Vec2(win.width, win.height) / zoom;
	const ax::Size vis(win.width / zoom, win.height / zoom);
	const ax::Vec2 centre = camBL + ax::Vec2(vis.width, vis.height) * 0.5f;
	const float r = std::sqrt(vis.width * vis.width + vis.height * vis.height) * 0.5f;
	const ax::Vec2 cullMin = centre - ax::Vec2(r, r), cullMax = centre + ax::Vec2(r, r);
	const ax::Vec2 objMin = camBL - ax::Vec2(20.f, 20.f), objMax = camTR + ax::Vec2(20.f, 20.f);
	const ax::Vec2 scrMin(-20.f, -20.f), scrMax(win.width + 20.f, win.height + 20.f);
	auto toScreen = [&](ax::Vec2 p) { return (p - m_obCamPos) * zoom; };   // p * objLayerScale + objLayerPos
	// the four edge groups (keys 203-206) resolve through GJBaseGameLayer::tryGetMainObject (:423716)
	auto mainObj = [&](int group) -> GameObject* { return tryGetMainObject(group); };
	auto chanColor = [&](int ch) -> ax::Color32 {
		auto it = _colorChannels.find(ch);
		return it != _colorChannels.end() ? it->second.shown() : ax::Color32::white;
	};
	auto chanOpacity = [&](int ch) -> float {
		auto it = _colorChannels.find(ch);
		return it != _colorChannels.end() ? it->second.shownOpacity() / 255.f : 1.f;
	};
	for (auto& [id, g] : _gradientLayers)
	{
		if (!g->getParent() || !g->m_trigger) continue;
		auto* t = g->m_trigger;
		if (std::min(t->pI(209), 999) != g->m_gradientID)
		{
			g->removeFromParentAndCleanup(false);
			g->m_trigger = nullptr;
			g->m_objectSpace = false;
			continue;
		}
		// opacityForObject (:416005): the product of the trigger's groups' alpha (groupOpacityMod: each distinct group once)
		float op = 1.f;
		std::vector<int> tg = t->_groups;
		std::sort(tg.begin(), tg.end());
		tg.erase(std::unique(tg.begin(), tg.end()), tg.end());
		for (int gid : tg)
		{
			auto it = _groups.find(gid);
			if (it != _groups.end()) op *= it->second._alpha;
		}
		ax::Color32 c1 = chanColor(g->m_mainChannel), c2 = chanColor(g->m_secChannel);
		auto hsvOn = [](const GDHSV& h) { return h.h != 0.f || h.s != 1.f || h.v != 1.f || h.sChecked || h.vChecked; };
		if (hsvOn(t->_mainHSV))
			c1 = GameToolbox::transformColor(c1, t->_mainHSV.h, t->_mainHSV.s, t->_mainHSV.v, t->_mainHSV.sChecked, t->_mainHSV.vChecked);
		if (hsvOn(t->_secondaryHSV))
			c2 = GameToolbox::transformColor(c2, t->_secondaryHSV.h, t->_secondaryHSV.s, t->_secondaryHSV.v, t->_secondaryHSV.sChecked, t->_secondaryHSV.vChecked);
		const float v22 = chanOpacity(g->m_mainChannel) * 255.f * op, v23 = chanOpacity(g->m_secChannel) * 255.f * op;
		auto hide = [&] { g->setVisible(false); };
		if ((v22 == 0.f && v23 == 0.f) ||
			(g->m_blendMode == 1 && !c1.r && !c1.g && !c1.b && !c2.r && !c2.g && !c2.b))
		{
			hide();
			continue;
		}
		const float a = -(t->getRotation() * 0.017453f);
		g->m_vector = ax::Vec2(std::cos(a), std::sin(a));
		GameObject *U = mainObj(t->pI(203)), *D = mainObj(t->pI(204)), *L = mainObj(t->pI(205)), *R = mainObj(t->pI(206));
		auto pos = [](GameObject* o) { return o->getRealPosition(); };
		bool cull = false;
		if (!t->pB(207))
		{
			// rectangle: left = L.x, bottom = D.y, right = R.x, top = U.y (else the view +-20)
			g->setVertices(ax::Vec2(0.f, 0.f), ax::Vec2(0.f, 0.f), ax::Vec2(0.f, 0.f));
			g->setContentSize(g->getContentSize());
			ax::Vec2 lb, rt;
			if (g->m_objectSpace)
			{
				lb = objMin;
				rt = objMax;
				if (D) lb.y = pos(D).y;
				if (L) lb.x = pos(L).x;
				if (U) rt.y = pos(U).y;
				if (R) rt.x = pos(R).x;
				cull = lb.x > cullMax.x || lb.y > cullMax.y || rt.x < cullMin.x || rt.y < cullMin.y;
			}
			else
			{
				lb = scrMin;
				rt = scrMax;
				if (D) lb.y = toScreen(pos(D)).y;
				if (L) lb.x = toScreen(pos(L)).x;
				if (U) rt.y = toScreen(pos(U)).y;
				if (R) rt.x = toScreen(pos(R)).x;
				cull = lb.x > win.width || lb.y > win.height || rt.x < 0.f || rt.y < 0.f;
			}
			g->setPosition(lb);
			g->setScaleX((rt.x - lb.x) / win.width);
			g->setScaleY((rt.y - lb.y) / win.height);
		}
		else
		{
			// vertex mode: U = vertex 0 (the position), D = 1, L = 2, R = 3; defaults the view corners
			const ax::Vec2 mn = g->m_objectSpace ? objMin : scrMin, mx = g->m_objectSpace ? objMax : scrMax;
			ax::Vec2 v0 = mn, v3 = mx, v2(mn.x, mx.y), v1(mx.x, mn.y);
			auto P = [&](GameObject* o) { return g->m_objectSpace ? pos(o) : toScreen(pos(o)); };
			if (U) v0 = P(U);
			if (D) v1 = P(D);
			if (L) v2 = P(L);
			if (R) v3 = P(R);
			g->setScale(1.f);
			g->setPosition(v0);
			g->setVertices(v1 - v0, v2 - v0, v3 - v0);
			const float minX = std::min({v0.x, v1.x, v2.x, v3.x}), maxX = std::max({v0.x, v1.x, v2.x, v3.x});
			const float minY = std::min({v0.y, v1.y, v2.y, v3.y}), maxY = std::max({v0.y, v1.y, v2.y, v3.y});
			if (g->m_objectSpace) cull = minX > cullMax.x || minY > cullMax.y || maxX < cullMin.x || maxY < cullMin.y;
			else cull = minX > win.width || minY > win.height || maxX < 0.f || maxY < 0.f;
		}
		if (cull)
		{
			hide();
			continue;
		}
		g->setValues(c1, (uint8_t)(unsigned)v22, c2, (uint8_t)(unsigned)v23, g->m_vector);
		g->setVisible(true);
		// blend 3 (invert) inside an active shader range is hidden (:424692)
		if (g->m_blendMode == 3 && _shader.m_usesShaders && _shader.m_minBlendingLayer <= g->m_layer &&
			_shader.m_maxBlendingLayer >= g->m_layer && g->m_layer <= 14)
			hide();
	}
}


// ============================================ GD 2.2 middleground / BG swap (GDMiddleground.h) ============================================
void PlayLayer::createMiddleground(int id)
{
	// GJBaseGameLayer::createMiddleground (:418214): the old one goes; ids clamp to 3; into m_objectParent at z -39
	if (_mg)
	{
		_mg->removeFromParent();
		_mg = nullptr;
	}
	_mgID = id;
	if (id <= 0 || !_gradScreenBelow) return;
	_mg = GDMGLayer::create(id >= 3 ? 3 : id);
	if (_mg) _gradScreenBelow->addChild(_mg, -39);
}

// (OpenDash, not GD: preloads at load the textures the level's Change BG / Ground / MG triggers (3029-3031, key 533) will
// swap to, with the same file names and clamps as the swaps, so no swap decodes mid-tick)
void PlayLayer::preloadArtTextures()
{
	std::set<std::string> files;
	for (GameObject* o : _pObjects)
	{
		if (!o || !o->_isTrigger) continue;
		const int oid = o->getID();
		if (oid != 3029 && oid != 3030 && oid != 3031) continue;
		const int id = static_cast<EffectGameObject*>(o)->pI(533);
		if (oid == 3029 && id > 0)
			files.insert(GameToolbox::getTextureString(fmt::format("game_bg_{:02}_001.png", std::clamp(id, 1, 59))));
		else if (oid == 3030)
		{
			const int g = std::clamp(id <= 0 ? 1 : id, 1, 22);   // (swapGround: 0 -> 1; GroundLayer::init clamps to 22)
			files.insert(GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_001.png", g)));
			if (g > 7) files.insert(GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_2_001.png", g)));
		}
		else if (oid == 3031 && id > 0)
		{
			const int m = id >= 3 ? 3 : id;   // (createMiddleground clamps to 3)
			files.insert(GameToolbox::getTextureString(fmt::format("fg_{:02}_001.png", m)));
			files.insert(GameToolbox::getTextureString(fmt::format("fg_{:02}_2_001.png", m)));
		}
	}
	auto* cache = Director::getInstance()->getTextureCache();
	auto* fu = FileUtils::getInstance();
	for (const std::string& f : files)
		if (fu->isFileExist(f)) cache->addImage(f);
	// the level font's atlas (the level setting's id, 0 = bigFont), so the first text label does not build it mid-level
	if (!_textObjects.empty())
	{
		const int fid = std::clamp(_levelSettings.fontId, 0, 59);
		const std::string fnt = GameToolbox::getTextureString(fid == 0 ? std::string("bigFont.fnt") : fmt::format("gjFont{:02d}.fnt", fid));
		if (fu->isFileExist(fnt)) FontAtlasCache::getFontAtlasFNT(fnt);
	}
}

void PlayLayer::swapBackground(int bgId)
{
	// createBackground (:418042): ids >= 59 load background 59; wrap_s REPEAT; wrap_t MIRRORED_REPEAT except for
	// BG ids 16, 35, 37, 40-51 and 53-59 (REPEAT), three tiles tall for the vertical parallax (updateCameraBGArt).
	if (!m_pBG) return;
	if (bgId >= 59) bgId = 59;
	if (bgId < 1) bgId = 1;
	if (auto* tex = Director::getInstance()->getTextureCache()->addImage(
			GameToolbox::getTextureString(fmt::format("game_bg_{:02}_001.png", bgId))))
		m_pBG->setTexture(tex);
	_bgID = bgId;
	const bool tRepeat = bgId == 16 || bgId == 35 || bgId == 37 || (bgId >= 40 && bgId <= 51) || (bgId >= 53 && bgId <= 59);
	const Texture2D::TexParams texParams = {.minFilter = ax::rhi::SamplerFilter::LINEAR,
											.magFilter = ax::rhi::SamplerFilter::LINEAR,
											.sAddressMode = ax::rhi::SamplerAddressMode::REPEAT,
											.tAddressMode = tRepeat ? ax::rhi::SamplerAddressMode::REPEAT
																	: ax::rhi::SamplerAddressMode::MIRROR};
	m_pBG->getTexture()->setTexParameters(texParams);
	// GD's sprite is (0,0)-anchored (:418123); ours is centred on a rect starting at column 0 whose centre row is the
	// tile bottom (512)
	m_pBG->setTextureRect(Rect(0, -1024, 1024 * 5, 1024 * 3));
	_bgCropped = false;
}

void PlayLayer::swapGround(int id)
{
	// GJBaseGameLayer::swapGround (:418154): store the ground id and reload the ground art (GroundLayer::create clamps
	// to 22); colour, scale, scroll and position are re-derived every frame, so only the parent and mirror are redone
	if (id <= 0) id = 1;
	if (id == _groundID || !_bottomGround || !_ceiling) return;
	ax::Node* camFollow = _bottomGround->getParent();
	if (!camFollow) return;
	_groundID = id;
	_bottomGround->removeFromParent();
	_ceiling->removeFromParent();
	createGroundLayer(id, _lineType);
	_bottomGround->update(0.f);
	_ceiling->update(0.f);
}

// GJBaseGameLayer::createGroundLayer (2.2091 0x311df0): the floor and the ceiling are two ground layers of one ground (ids
// clamp to 22 inside GroundLayer::create), the second mirrored; updateCamera places and shows both every frame
void PlayLayer::createGroundLayer(int ground, int line)
{
	_bottomGround = GroundLayer::create(ground, line);
	cameraFollow->addChild(_bottomGround, 1);
	_ceiling = GroundLayer::create(ground, line);
	cameraFollow->addChild(_ceiling, 1);
	_ceiling->setScaleY(-1.f);
	_ceiling->setVisible(false);
}

void PlayLayer::resetArtState()
{
	// resetLevelVariables :462922-462923 (BG speed 0.1/0.1, MG speed 0.3/0.5) and the MG offset (:203975)
	_cf[173] = 0.1f;
	_cf[174] = 0.1f;
	_cf[175] = 0.3f;
	_cf[176] = 0.5f;
	gdStopTween(20);
	_cf[151] = 0.f;
	if (_bgID != _levelBgID) swapBackground(_levelBgID);
	if (_mgID != _levelMgID || (!_mg && _levelMgID > 0)) createMiddleground(_levelMgID);
	if (_groundID != _levelGroundID) swapGround(_levelGroundID);
}

// GJBaseGameLayer::updatePlatformerTime (IDA :446122; 2.2081 0x2396c0): label and -1 counters get "%i.%02d", or seconds only (key 389).
void PlayLayer::updatePlatformerTime()
{
	const int milli = static_cast<int>(_playTimer * 1000.0);
	const unsigned s = static_cast<unsigned>(static_cast<float>(milli) / 1000.f);
	const unsigned c = static_cast<unsigned>(static_cast<float>(milli - static_cast<int>(s) * 1000) / 10.f);
	updateTimeLabel(static_cast<int>(s), static_cast<int>(c), true);
	const std::string full = fmt::sprintf("%i.%02d", s, c);
	const std::string secs = std::to_string(s);
	for (GameObject* obj : _textObjects)
		if (obj->getID() == 1615 && obj->coldc()._labelSpecial == -1) obj->cold()._specialText = obj->coldc()._labelSecondsOnly ? secs : full;
}

// PlayLayer::updateTimeLabel (IDA :87024; 2.2081 0x3b2560): only while the label is shown in a platformer level; x =
// half the window width - 5 per character (anchored left by toggleProgressbar)
void PlayLayer::updateTimeLabel(int seconds, int centis, bool decimals)
{
	if (!m_pPercentage || !m_pPercentage->isVisible() || !isPlatformer()) return;
	const std::string t = decimals ? fmt::sprintf("%i.%02d", seconds, centis) : std::to_string(seconds);
	if (m_pPercentage->getString() != t) m_pPercentage->setString(t);
	const float w = Director::getInstance()->getVisibleSize().width;
	m_pPercentage->setPositionX(w * 0.5f - static_cast<float>(t.size() * 5));
}

// GJBaseGameLayer::updateTimerLabels (2.2081 0x235240): s = floor(|t|), c = round((|t| - s) * 100) (100 carries into s);
// "-" for a negative time, then s, ".", and c as two digits - or only s with the label's "seconds only" (key 389)
std::string PlayLayer::timerLabelText(double t, bool secondsOnly)
{
	const double a = std::fabs(t);
	int s = static_cast<int>(std::floor(static_cast<float>(a)));
	const int r = static_cast<int>(std::round(static_cast<float>((a - static_cast<double>(s)) * 100.0)));
	int c = r;
	if (r == 100) { s += 1; c = 0; }
	if (secondsOnly) return std::to_string(s);
	return fmt::format("{}{}.{:02d}", t < 0.0 ? "-" : "", s, c);
}

std::string PlayLayer::pointsToString(int points)
{
	if (static_cast<unsigned>(points) + 999u <= 0x7CEu) return std::to_string(points);
	const std::string digits = std::to_string(points < 0 ? -static_cast<long long>(points) : static_cast<long long>(points));
	std::string out;
	int n = 0;
	for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i)
	{
		out.insert(out.begin(), digits[i]);
		if (++n % 3 == 0 && i) out.insert(out.begin(), ',');
	}
	return (points < 0 ? "-" : "") + out;
}

// GJBaseGameLayer::updateSpecialLabels (IDA :446203): the time; the points (-2) when they changed since the last call
// (+11308); the attempts (-3)
void PlayLayer::updateSpecialLabels()
{
	updatePlatformerTime();
	const bool pointsChanged = _points != _specialPoints;
	_specialPoints = _points;
	const std::string pts = pointsToString(_points);
	const std::string att = std::to_string(_attempts);
	for (GameObject* obj : _textObjects)
	{
		if (obj->getID() != 1615) continue;
		if (obj->coldc()._labelSpecial == -2 && (pointsChanged || obj->coldc()._specialText.empty())) obj->cold()._specialText = pts;
		else if (obj->coldc()._labelSpecial == -3) obj->cold()._specialText = att;
	}
}

// GJBaseGameLayer::getStartPosObjectsForCurrentMode (Android 0x99d7f0)
std::vector<GameObject*> PlayLayer::getStartPosObjectsForCurrentMode() const
{
	if (isEditorLevel()) return _startPosObjects;
	std::vector<GameObject*> out;
	if (!_isPracticeMode) return out;
	for (GameObject* sp : _startPosObjects)
		if (sp->coldc()._startPos && sp->coldc()._startPos->allowInPractice) out.push_back(sp);   // settings +0x1d1 (kA50)
	return out;
}

// StartPosObject::getDisplayName (Android 0x888b48)
std::string PlayLayer::startPosDisplayName(GameObject* startPos)
{
	if (!startPos || !startPos->coldc()._startPos || startPos->coldc()._startPos->name.empty()) return "Unnamed";
	std::string t = startPos->coldc()._startPos->name;   // LevelTools::base64DecodeString (URL-safe alphabet)
	for (char& c : t) c = c == '-' ? '+' : c == '_' ? '/' : c;
	return base64_decode(t);
}

// PlayLayer::toggleIgnoreDamage (Android 0x6fff8c)
void PlayLayer::toggleIgnoreDamage(bool on)
{
	_ignoreDamageOn = on;
	if (on) _usedIgnoreDamage = true;
	_player1->_ignoreDamage = on;
	if (_player2) _player2->_ignoreDamage = on;
	updateTestModeLabel();
}

#include "DeathTracker.inl"
#include "StartPos.inl"
#include "StartPosSpawn.inl"
#include "LevelCheckpoint.inl"
