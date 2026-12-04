#include <cstring>
#include "ODEnv.h"
#include "VisualCapture.h"

#include "GameObject.h"
#include "CircleWave.h"
#include "GroundLayer.h"
#include "PlayLayer.h"
#include "PlayerObject.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"

#include <fmt/format.h>
#include "AL/al.h"
#include "AL/alc.h"

#include <atomic>
#include <cctype>
#include <typeinfo>
#include "axmol/2d/ParticleSystem.h"
#include "GDParticleSystem.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <map>
#include <unordered_map>
#include <cmath>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace ax;

namespace
{
	enum class State { Idle, Freezing, Grabbing };

	struct Cap
	{
		int level = 0;
		fs::path dir;
		std::vector<int> ticks;
		size_t next = 0;
		State state = State::Idle;
		int waited = 0;
		int pendingTick = -1;
		std::thread worker;
		std::atomic<bool> grabbed{false};
		std::atomic<bool> grabOk{false};
		int grabRetries = 0;
		// a grab is kept only when two consecutive grabs of the frozen frame are identical: PrintWindow sometimes
		// hands back a stale / half-composed surface
		std::vector<unsigned char> grabPx, prevPx;
		int stableTries = 0;
		std::ofstream manifest;
		bool active = false;
	};
	Cap& cap()
	{
		static Cap c;
		return c;
	}

	const char* capDir()
	{
		static const char* d = odGetenv("OPENDASH_CAPTURE_DIR");
		return d;
	}

	std::string col3(const Color32& c) { return fmt::format("[{},{},{}]", (int)c.r, (int)c.g, (int)c.b); }

	std::string nodeJson(Node* n)
	{
		if (!n) return "null";
		Vec2 w = n->getParent() ? n->getParent()->convertToWorldSpace(n->getPosition()) : n->getPosition();
		std::string s = fmt::format("{{\"x\":{:.3f},\"y\":{:.3f},\"sx\":{:.3f},\"sy\":{:.4f},\"scx\":{:.4f},\"scy\":{:.4f},\"rot\":{:.3f},\"vis\":{},"
									"\"col\":{},\"op\":{}",
									n->getPositionX(), n->getPositionY(), w.x, w.y, n->getScaleX(), n->getScaleY(), n->getRotation(),
									n->isVisible() ? 1 : 0, col3(n->getDisplayedColor()), (int)n->getDisplayedOpacity());
		if (auto* bl = dynamic_cast<BlendProtocol*>(n)) s += fmt::format(",\"add\":{}", bl->getBlendFunc().dst == rhi::BlendFactor::ONE ? 1 : 0);
		const auto cs = n->getContentSize();
		s += fmt::format(",\"w\":{:.2f},\"h\":{:.2f}", cs.width, cs.height);
		return s + "}";
	}

	// effect nodes anywhere in the scene, same filter as the GD side (raw class names)
	std::string lowerName(Node* n)
	{
		std::string s = typeid(*n).name();
		for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return s;
	}
	bool isEffectName(const std::string& s)
	{
		if (s.find("batchnode") != std::string::npos) return false;
		for (const char* k : {"wave", "particle", "streak", "trail", "flash", "lightning", "explode", "shard", "shockwave"})
			if (s.find(k) != std::string::npos) return true;
		return false;
	}
	void walkEffects(Node* n, std::string& out)
	{
		if (!n || !n->isVisible()) return;
		const std::string name = lowerName(n);
		if (isEffectName(name))
		{
			int count = -1;
			if (auto* ps = dynamic_cast<ParticleSystem*>(n)) count = static_cast<int>(ps->getParticleCount());
			else if (auto* gps = dynamic_cast<GDParticleSystem*>(n)) count = gps->getParticleCount();
			// the first live particle of a GD particle system (what a 1-particle sketch stroke actually draws)
			std::string p0 = "null";
			if (auto* gps = dynamic_cast<GDParticleSystem*>(n); gps && gps->getParticleCount() > 0 && !gps->getParticles().empty())
			{
				const GDParticle& q = gps->getParticles()[0];
				p0 = fmt::format("{{\"x\":{:.2f},\"y\":{:.2f},\"sx\":{:.2f},\"sy\":{:.2f},\"size\":{:.2f},\"rot\":{:.1f},\"col\":[{:.3f},{:.3f},{:.3f},{:.3f}],"
								 "\"age\":{:.3f},\"ttl\":{:.3f},\"gop\":{},\"z\":{},\"blend\":[{},{}],\"tex\":{}}}",
								 q.pos[0], q.pos[1], q.startPos[0], q.startPos[1], q.size, q.rotation, q.color[0], q.color[1], q.color[2],
								 q.color[3], q.age, q.timeToLive, (int)gps->getGDOpacity(), gps->getLocalZOrder(),
								 (int)gps->getBlendFunc().src, (int)gps->getBlendFunc().dst, (int)gps->getTextureIndex());
			}
			if (!out.empty()) out += ",\n";
			out += fmt::format("{{\"type\":\"{}\",\"n\":{},\"cw\":{},\"p0\":{},\"node\":{}}}", typeid(*n).name(), count,
							   VisualCapture::circleWaveJson(dynamic_cast<CircleWave*>(n)), p0, nodeJson(n));
		}
		for (Node* c : n->getChildren()) walkEffects(c, out);
	}

#ifdef _WIN32
	HWND ownWindow()
	{
		struct Find { DWORD pid; HWND found; } f{GetCurrentProcessId(), nullptr};
		EnumWindows(
			[](HWND h, LPARAM lp) -> BOOL {
				auto* f = reinterpret_cast<Find*>(lp);
				DWORD pid = 0;
				GetWindowThreadProcessId(h, &pid);
				if (pid == f->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER))
				{
					// the GLFW window, not a console window the process also owns
					char cls[64] = {};
					GetClassNameA(h, cls, sizeof(cls));
					if (std::strncmp(cls, "GLFW", 4) != 0)
					{
						if (!f->found) f->found = h;
						return TRUE;
					}
					f->found = h;
					return FALSE;
				}
				return TRUE;
			},
			reinterpret_cast<LPARAM>(&f));
		return f.found;
	}

	// PrintWindow(PW_CLIENTONLY | PW_RENDERFULLCONTENT) of our own window from a worker thread (the main thread keeps pumping messages).
	// false (nothing written) when PrintWindow handed back an all-black bitmap.
	bool grabWindow(fs::path out, std::vector<unsigned char>* pxOut = nullptr)
	{
		HWND h = ownWindow();
		if (!h) return true;
		RECT rc{};
		GetClientRect(h, &rc);
		const int w = rc.right, hh = rc.bottom;
		HDC wdc = GetDC(h);
		HDC mdc = CreateCompatibleDC(wdc);
		HBITMAP bmp = CreateCompatibleBitmap(wdc, w, hh);
		HGDIOBJ old = SelectObject(mdc, bmp);
		PrintWindow(h, mdc, 3);
		BITMAPINFO bi{};
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = w;
		bi.bmiHeader.biHeight = hh;   // bottom-up, as the GD side writes it
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		std::vector<unsigned char> px(static_cast<size_t>(w) * hh * 4);
		GetDIBits(mdc, bmp, 0, hh, px.data(), &bi, DIB_RGB_COLORS);
		SelectObject(mdc, old);
		DeleteObject(bmp);
		DeleteDC(mdc);
		ReleaseDC(h, wdc);
		bool any = false;
		for (size_t i = 0; i + 3 < px.size() && !any; i += 4) any = px[i] > 4 || px[i + 1] > 4 || px[i + 2] > 4;
		if (!any) return false;
		for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
		if (pxOut) *pxOut = px;
		BITMAPFILEHEADER fh{};
		fh.bfType = 0x4D42;
		fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
		fh.bfSize = fh.bfOffBits + static_cast<DWORD>(px.size());
		bi.bmiHeader.biSizeImage = static_cast<DWORD>(px.size());
		std::ofstream f(out, std::ios::binary | std::ios::trunc);
		f.write(reinterpret_cast<const char*>(&fh), sizeof(fh));
		f.write(reinterpret_cast<const char*>(&bi.bmiHeader), sizeof(BITMAPINFOHEADER));
		f.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
		return true;
	}
#elif defined(__linux__)
	// (Linux test harness: KDE's spectacle grabs the active window - the game, started in front - as <name>.png)
	bool grabWindow(fs::path out, std::vector<unsigned char>* = nullptr)
	{
		out.replace_extension(".png");
		const std::string cmd = "spectacle -b -n -a -o '" + out.string() + "' >/dev/null 2>&1";
		return std::system(cmd.c_str()) == 0;
	}
#else
	bool grabWindow(fs::path, std::vector<unsigned char>* = nullptr) { return true; }
#endif
}   // namespace

bool VisualCapture::enabled() { return capDir() != nullptr; }
void VisualCapture::grabWindowTo(const std::string& bmp) { grabWindow(bmp); }
static void activityBegin(int level);

// OPENDASH_MUTE (the physics compare tool): silent like the capture runs - only the OpenAL listener is at 0,
// so the game still "plays" its music at the saved volume (audio scale, music clock unchanged)
void VisualCapture::muteIfRequested()
{
	static const bool mute = odGetenv("OPENDASH_MUTE") != nullptr;
	if (mute && alcGetCurrentContext()) alListenerf(AL_GAIN, 0.f);
}

void VisualCapture::beginLevel(PlayLayer* pl, int levelID)
{
	if (!enabled()) return;
	Cap& c = cap();
	if (c.worker.joinable()) c.worker.join();
	c.level = levelID;
	c.dir = fs::path(capDir()) / std::to_string(levelID);
	c.ticks.clear();
	c.next = 0;
	c.state = State::Idle;
	c.pendingTick = -1;
	c.active = true;
	std::error_code ec;
	fs::create_directories(c.dir, ec);
	std::ifstream in(c.dir / "ticks.txt");
	int t = 0;
	while (in >> t) c.ticks.push_back(t);
	if (c.manifest.is_open()) c.manifest.close();
	c.manifest.open(c.dir / "manifest.txt", std::ios::trunc);
	c.manifest << "level " << levelID << "\n";
	c.manifest.flush();
	activityBegin(levelID);
	Director::getInstance()->getScheduler()->setTimeScale(1.f);
	(void)pl;
}

std::string VisualCapture::circleWaveJson(void* node)
{
	auto* w = static_cast<CircleWave*>(node);
	if (!w) return "null";
	w->syncFollow();   // GD dumps after its circles follow; ours update after PlayLayer::update (the dump point)
	// drawn around the node's own origin; opacity in GD's 0..1 like m_opacity
	const Vec2 c = w->convertToWorldSpace(Vec2(0.f, 0.f));
	const Color32 col{w->_color.r, w->_color.g, w->_color.b, 255};
	return fmt::format("{{\"sx\":{:.2f},\"sy\":{:.2f},\"r\":{:.3f},\"op\":{:.4f},\"col\":{},\"lw\":{},\"mode\":{},\"add\":{}}}", c.x, c.y,
					   w->_radius, w->_opacity / 255.f, col3(col), w->_lineWidth, w->_filled ? 0 : 1,
					   w->getBlendFunc().dst == rhi::BlendFactor::ONE ? 1 : 0);
}

std::string VisualCapture::playerJson(PlayerObject* p)
{
	if (!p) return "null";
	const bool ball = p->_currentGamemode == PlayerGamemodeBall && p->_ballSprite;
	const bool wave = p->_currentGamemode == PlayerGamemodeWave && p->_waveSprite;   // GD: the icon shows the dart frame
	Node* icon = ball ? static_cast<Node*>(p->_ballSprite) : wave ? static_cast<Node*>(p->_waveSprite) : p->m_pMainSprite;
	Node* icon2 = ball ? static_cast<Node*>(p->_ballSecondarySprite)
					   : wave ? static_cast<Node*>(p->_waveSecondarySprite) : p->m_pSecondarySprite;
	return fmt::format("{{\"x\":{:.3f},\"y\":{:.3f},\"rot\":{:.3f},\"scx\":{:.4f},\"scy\":{:.4f},\"vis\":{},\"mode\":{},\"size\":{:.3f},\"up\":{},"
					   "\"icon\":{},\"icon2\":{},\"glow\":{},\"vehicle\":{},\"vehicle2\":null}}",
					   p->getPositionX(), p->getPositionY(), p->getRotation(), p->getScaleX(), p->getScaleY(), p->isVisible() ? 1 : 0,
					   (int)p->_currentGamemode, p->_vehicleSize, p->isGravityFlipped() ? 1 : 0,
					   // GD draws the ball with its main icon sprites (player_ball frames); OpenDash has own ones
					   nodeJson(icon), nodeJson(icon2), nodeJson(p->_iconGlow),
					   // GD's UFO dome/saucer is the vehicle sprite (m_vehicleSprite); OpenDash keeps a separate one
					   nodeJson(p->_currentGamemode == PlayerGamemodeUFO && p->_ufoSprite ? static_cast<Node*>(p->_ufoSprite)
																							  : p->m_pShipSprite));
}

static std::string groundJson(GroundLayer* gl)
{
	if (!gl) return "null";
	Node* g1 = !gl->m_groundTiles.empty() ? gl->m_groundTiles.front() : gl->_sprite;
	Node* g2 = !gl->m_grassTiles.empty() ? gl->m_grassTiles.front() : nullptr;
	return fmt::format("{{\"layer\":{},\"g1\":{},\"g2\":{},\"line\":{}}}", nodeJson(gl), nodeJson(g1), nodeJson(g2), nodeJson(gl->_line));
}

void VisualCapture::dumpState(PlayLayer* pl, int tick, const std::string& file)
{
	const auto win = Director::getInstance()->getVisibleSize();
	const float cx = pl->m_obCamPos.x, cy = pl->m_obCamPos.y;
	const float margin = 90.f;
	const float zv = pl->cameraZoom() > 0.f ? pl->cameraZoom() : 1.f;   // (as tools/gdcapture: the zoomed view)
	const float x0 = cx - margin, x1 = cx + win.width / zv + margin, y0 = cy - margin, y1 = cy + win.height / zv + margin;

	std::string objs;
	std::set<int> channels;
	pl->materializeAllLazy();   // (lazy group combinations: every pose exact before the whole-level scan)
	// (GPU translation: every node where it is drawn, its parts re-glued, before the scan reads them)
	// (and every turn still in its rotation mirror - out-of-layer objects keep it until they stream in)
	for (GameObject* o : pl->_pObjects)
		if (o)
		{
			o->settleGpuMove();
			o->flushRotation();
		}
	GameObject::flushAllXform();
	for (GameObject* o : pl->_pObjects)
	{
		if (!o || o->_isTrigger) continue;
		const Vec2 pos = o->getPosition();
		if (pos.x < x0 || pos.x > x1 || pos.y < y0 || pos.y > y1) continue;
		if (o->_mainColorChannel > 0) channels.insert(o->_mainColorChannel);
		if (o->_secColorChannel > 0) channels.insert(o->_secColorChannel);
		Node* detail = nullptr;   // (a beast - AnimatedGameObject - draws through its GDBeastSprite: dumped as visible)
		// _childSpritesChannel[0] is the root's kind; child i is _childSpritesChannel[i + 1]
		for (size_t i = 0; i < o->_childSprites.size() && i + 1 < o->_childSpritesChannel.size(); i++)
			if (o->_childSpritesChannel[i + 1] == 1) { detail = o->_childSprites[i]; break; }
		if (!objs.empty()) objs += ",\n";
		objs += fmt::format("{{\"uid\":{},\"id\":{},\"stx\":{:.3f},\"sty\":{:.3f},\"x\":{:.3f},\"y\":{:.3f},\"rot\":{:.3f},\"scx\":{:.4f},\"scy\":{:.4f},"
							"\"vis\":{},\"act\":{},\"col\":{},\"op\":{},\"ch\":{},\"dch\":{},\"zl\":{},\"zo\":{},\"w\":{:.2f},\"h\":{:.2f},\"add\":{},"
							"\"arng\":{},\"aud\":{},\"arr\":{},\"detail\":{},\"glow\":{},\"dbg\":{}}}",
							o->_uniqueID + 1, o->getID(), o->getStartPositionX(), o->getStartPositionY(), pos.x, pos.y, o->getRotation(),
							o->getScaleX(), o->getScaleY(), (o->_beast ? o->_beast->isVisible() : o->isVisible()) ? 1 : 0, o->getParent() ? 1 : 0, col3(o->getDisplayedColor()),
							(int)o->getDisplayedOpacity(), o->_mainColorChannel, o->_secColorChannel, o->_zLayer, o->_zOrder,
							o->getContentSize().width, o->getContentSize().height, o->getBlendFunc().dst == rhi::BlendFactor::ONE ? 1 : 0,
							// a frame animation whose phase or speed is random (EnhancedGameObject customSetup rand(), key 106):
							// which frame shows / when a one-shot ends is RNG on both sides - visual_compare demotes it
							(o->_animFrames > 1 && (o->_animRandomStart || o->_animSpeed != 1.f || o->_animTimeOffset != 0.f)) ? 1 : 0,
							// scaled by the music every frame (PlayLayer::updateVisibility :96000 setRScale(audioScale)): GD's
							// live FMOD meter vs the capture's frozen one - not comparable per tick
							o->hasAudioScale() ? 1 : 0,
							o->getParent() ? (long long)o->_flatSeq : -1LL,   // the flat sort's tie-break (stream-in order)
							nodeJson(detail), nodeJson(o->_glowSprite),
							std::string("null"));
	}
	// every channel the level has (visual_compare checks all of them, exactly - tools/gdcapture dumps every colour action)
	for (const auto& [id, sc] : pl->_colorChannels)
		if (id > 0) channels.insert(id);
	for (int i = 1000; i <= 1014; i++) channels.insert(i);
	std::string effects;
	walkEffects(Director::getInstance()->getRunningScene(), effects);
	std::string chans;
	for (int ch : channels)
	{
		auto it = pl->_colorChannels.find(ch);
		if (!chans.empty()) chans += ",";
		if (it == pl->_colorChannels.end())
		{
			// (no channel: what GD's activeColorForIndex gives an unset one - white, 1010 black)
			chans += fmt::format("\"{}\":{{\"col\":{},\"op\":1.0000,\"blend\":0}}", ch, col3(pl->activeColorForIndex(ch)));
			continue;
		}
		SpriteColor& sc = it->second;
		// GD's capture reads activeColorForIndex at a point where a non-copying channel holds its BASE colour (no running
		// pulse) and a copying one its inherited colour (copy chain + HSV, without the copy-colour pulses). Same here.
		const ax::Color32 shown = sc._copyingColorID > 0 ? (sc._activeValid ? sc._inheritedColor : sc._color) : sc._color;
		chans += fmt::format("\"{}\":{{\"col\":{},\"op\":{:.4f},\"blend\":{}}}", ch, col3(shown), sc.shownOpacity() / 255.f, sc._blending ? 1 : 0);
	}
	// GD's BG node keeps the channel colour; visitWithColorFlash (:433457) only tints it while drawing.
	std::string bgJson;
	{
		const ax::Color32 shown = pl->m_pBG->getColor();
		auto it = pl->_colorChannels.find(1000);
		if (pl->colorFlashVisible() && it != pl->_colorChannels.end()) pl->m_pBG->setColor(it->second.shown());
		bgJson = nodeJson(pl->m_pBG);
		pl->m_pBG->setColor(shown);
	}
	// While the level flips GD's player NODE sits at the drawn (slid) x but is never mirrored itself (past the
	// midpoint the mirror is on its art); ours negates the node's scaleX / rotation - report them un-negated
	auto dumpPlayer = [&](PlayerObject* p, int i) {
		const bool mir = pl->_flipSaved[i].active && pl->_flipSaved[i].mirrored;
		if (mir) { p->ax::Sprite::setScaleX(-p->getScaleX()); p->ax::Sprite::setRotation(-p->getRotation()); }
		std::string j = playerJson(p);
		if (mir) { p->ax::Sprite::setScaleX(-p->getScaleX()); p->ax::Sprite::setRotation(-p->getRotation()); }
		return j;
	};
	const std::string p1 = dumpPlayer(pl->_player1, 0);
	const std::string p2 = pl->_isDualMode ? dumpPlayer(pl->_player2, 1) : std::string("null");
	std::string s = fmt::format(
		"{{\"side\":\"od\",\"level\":{},\"tick\":{},\"levelTime\":{:.6f},\"win\":[{:.3f},{:.3f}],"
		"\"camera\":{{\"x\":{:.3f},\"y\":{:.3f},\"zoom\":{:.4f},\"angle\":{:.3f}}},\"dual\":{},\n\"bg\":{},\n\"mg\":null,\n\"ground\":{},\n\"ceiling\":{},\n"
		"\"players\":[{},{}],\n\"channels\":{{{}}},\n\"effects\":[\n{}\n],\n\"objects\":[\n{}\n]}}\n",
		cap().level, tick, tick / 240.0, win.width, win.height, cx, cy, pl->cameraZoom(), pl->cameraAngle(), pl->_isDualMode ? 1 : 0, bgJson,
		groundJson(pl->_bottomGround), groundJson(pl->_ceiling), p1, p2, chans, effects, objs);
	std::ofstream f(file, std::ios::binary | std::ios::trunc);
	f << s;
}

// GD's capture reads the scene inline (no frame between the dump and the next tick). Our freeze draws frames at timeScale 0 and an action's
// first step consumes no time (ActionInterval::step _firstTick), so the action manager is paused instead.
static void freezeActions(PlayLayer*, bool freeze)
{
	static bool frozen = false;
	if (frozen == freeze) return;
	frozen = freeze;
	auto sched = Director::getInstance()->getScheduler();
	auto am = Director::getInstance()->getActionManager();
	if (freeze) sched->pauseTarget(am);
	else sched->resumeTarget(am);
}

bool VisualCapture::busy(PlayLayer* pl)
{
	if (!enabled()) return false;
	// silent, without telling the game: the music still "plays" (audio scale, music clock) at the
	// user's volume, only the OpenAL listener is at 0 - the GD side mutes FMOD's master group alike
	if (alcGetCurrentContext()) alListenerf(AL_GAIN, 0.f);
	Cap& c = cap();
	if (!c.active) return false;
	switch (c.state)
	{
	case State::Idle:
		return false;
	case State::Freezing:
		// a few frames of the frozen state so the swapchain/DWM hold exactly this frame
		if (++c.waited >= 3)
		{
			c.grabbed = false;
			// the ShaderLayer's uniforms as the frozen frame drew them (updateEffectOffsets runs in visit), like
			// tools/gdcapture's read-back after the swap
			pl->dumpShaderState((c.dir / fmt::format("{}.shader.json", c.pendingTick)).string());
			fs::path out = c.dir / fmt::format("{}.bmp", c.pendingTick);
			c.worker = std::thread([out] {
				cap().grabOk = grabWindow(out, &cap().grabPx);
				cap().grabbed = true;
			});
			c.state = State::Grabbing;
		}
		return true;
	case State::Grabbing:
		if (!c.grabbed) return true;
		c.worker.join();
		if (!c.grabOk && ++c.grabRetries <= 5)
		{
			c.state = State::Freezing;   // grab the same frozen frame again a few frames later
			c.waited = 0;
			return true;
		}
		c.grabRetries = 0;
		if (c.grabOk && !c.grabPx.empty() && c.grabPx != c.prevPx && ++c.stableTries <= 8)
		{
			c.prevPx.swap(c.grabPx);   // not confirmed yet: grab the same frozen frame again
			c.state = State::Freezing;
			c.waited = 0;
			return true;
		}
		if (c.stableTries > 8) c.manifest << "unstable " << c.pendingTick << "\n";
		c.stableTries = 0;
		c.prevPx.clear();
		c.grabPx.clear();
		c.state = State::Idle;
		c.pendingTick = -1;
		Director::getInstance()->getScheduler()->setTimeScale(pl->_appliedWarp);   // (the level's time warp)
		freezeActions(pl, false);
		if (c.next >= c.ticks.size())
		{
			activityEnd(pl->_replay.tick, "DONE");   // before "result": visual_compare ends the process on it
			c.manifest << "result DONE\n";
			c.manifest.flush();
			c.active = false;
			pl->replayFinish("CAPTURED", pl->_player1);
		}
		return true;
	}
	return false;
}

void VisualCapture::afterFrame(PlayLayer* pl)
{
	if (!enabled()) return;
	Cap& c = cap();
	if (!c.active || c.state != State::Idle) return;
	const int tick = pl->_replay.tick;
	if (c.next >= c.ticks.size() || tick < c.ticks[c.next]) return;
	dumpState(pl, tick, (c.dir / fmt::format("{}.json", tick)).string());
	c.manifest << "capture " << c.ticks[c.next] << " " << tick << "\n";
	c.manifest.flush();
	c.next++;
	while (c.next < c.ticks.size() && tick >= c.ticks[c.next])
	{
		c.manifest << "skip " << c.ticks[c.next] << "\n";
		c.next++;
	}
	c.pendingTick = tick;
	c.state = State::Freezing;
	c.waited = 0;
	Director::getInstance()->getScheduler()->setTimeScale(0.f);
	freezeActions(pl, true);
}

bool VisualCapture::holdFrame()
{
	Cap& c = cap();
	return !c.active || c.state != State::Idle;
}

void VisualCapture::restartLevel(PlayLayer* pl)
{
	if (!enabled()) return;
	Cap& c = cap();
	if (!c.active) return;
	c.next = 0;
	c.manifest << "retry " << pl->_attempts << "\n";
	c.manifest.flush();
	activityBegin(c.level);
}

void VisualCapture::endLevel(PlayLayer* pl, const char* verdict)
{
	if (!enabled()) return;
	Cap& c = cap();
	if (!c.active) return;
	if (c.worker.joinable()) c.worker.join();
	c.active = false;
	c.state = State::Idle;
	Director::getInstance()->getScheduler()->setTimeScale(1.f);
	freezeActions(pl, false);
	// the activity log is closed BEFORE the result line: visual_compare ends the process as soon as it reads "result"
	activityEnd(pl->_replay.tick, verdict);
	c.manifest << "result " << verdict << " " << pl->_replay.tick << "\n";
	c.manifest.flush();
}

// ---- activity log (tools/activity_compare.py; same format in tools/gdcapture): lines A <level> every <n> | T <tick> <uid> <id> <x> <y> | O <uid> <id> <stx> <sty> <groups>
// | I <uid> <field> <value> | S <uid> <field> <t0> <t1> <v0> <v1> | GI / G (layer, channels) | E <tick> <verdict>. uid = m_uniqueID = _uniqueID + 1; fields x y rx ry sx sy op en.
namespace
{
	struct Seg
	{
		float last = 0.f, v0 = 0.f;
		int t0 = 0, tPrev = 0, tChange = 0;
		bool active = false, init = false;
	};
	struct ActObj
	{
		Seg f[8];
		bool header = false;
	};
	struct Act
	{
		bool on = false;
		int every = 4, next = 0, level = 0, lastTick = 0;
		bool headers = false;
		std::ofstream out;
		std::unordered_map<int, ActObj> objs;
		std::map<std::string, Seg> glob;
	};
	Act& act()
	{
		static Act a;
		return a;
	}
	const char* const kActField[8] = {"x", "y", "rx", "ry", "sx", "sy", "op", "en"};
	const float kActEps[8] = {0.01f, 0.01f, 0.01f, 0.01f, 0.0005f, 0.0005f, 0.002f, 0.5f};

	// one sample of a tracked value: returns 1 = first sample (caller decides on an I line), 2 = a segment closed
	int actStep(Seg& s, float v, float eps, int tick)
	{
		if (!s.init)
		{
			s.init = true;
			s.last = v;
			s.tPrev = tick;
			return 1;
		}
		int r = 0;
		if (std::fabs(v - s.last) > eps)
		{
			if (!s.active) { s.active = true; s.t0 = s.tPrev; s.v0 = s.last; }
			s.last = v;
			s.tChange = tick;
		}
		else if (s.active)
		{
			s.active = false;
			r = 2;
		}
		s.tPrev = tick;
		return r;
	}

	void actHeader(Act& a, ActObj& t, GameObject* o)
	{
		if (t.header) return;
		t.header = true;
		std::string g;
		for (int id : o->_groups) g += (g.empty() ? "" : ".") + std::to_string(id);
		// a UI object (3613): GD's m_startPosition is the laid-out screen position (positionUIObjects), OpenDash's _uiPinPos
		const ax::Vec2 sp = o->_isUIObject ? o->_uiPinPos : o->getStartPosition();
		// (trailing flags: "spin" = an auto-spinner, whose rotation samples the comparison skips - GD's getRotationY of a
		// spinner carries spin residue the authored pose never had)
		a.out << fmt::format("O {} {} {:.3f} {:.3f} {}{}\n", o->_uniqueID + 1, o->getID(), sp.x, sp.y, g.empty() ? "-" : g,
							 o->_hasRotateAnim ? " spin" : "");
	}

	void actGlobal(Act& a, const std::string& name, float v, float eps, float neutral, int tick)
	{
		Seg& s = a.glob[name];
		const int r = actStep(s, v, eps, tick);
		if (r == 1 && std::fabs(v - neutral) > eps) a.out << fmt::format("GI {} {:.4f}\n", name, v);
		else if (r == 2) a.out << fmt::format("G {} {} {} {:.4f} {:.4f}\n", name, s.t0, s.tChange, s.v0, s.last);
	}

	void actFinish(Act& a, int tick, const char* verdict)
	{
		if (!a.on) return;
		for (auto& [uid, t] : a.objs)
			for (int i = 0; i < 8; i++)
				if (t.f[i].active) a.out << fmt::format("S {} {} {} {} {:.4f} {:.4f}\n", uid, kActField[i], t.f[i].t0, t.f[i].tChange, t.f[i].v0, t.f[i].last);
		for (auto& [name, s] : a.glob)
			if (s.active) a.out << fmt::format("G {} {} {} {:.4f} {:.4f}\n", name, s.t0, s.tChange, s.v0, s.last);
		a.out << "E " << tick << " " << verdict << "\n";
		a.out.close();
		a.on = false;
		a.objs.clear();
		a.glob.clear();
	}
}   // namespace

void VisualCapture::activityEnd(int tick, const char* verdict) { actFinish(act(), tick, verdict); }

// from beginLevel, i.e. PlayLayer::init BEFORE the level's reset: the reset-time triggers belong to this level's log
static void activityBegin(int level)
{
	static const int every = odGetenv("OPENDASH_ACTIVITY") ? std::max(1, std::atoi(odGetenv("OPENDASH_ACTIVITY"))) : 0;
	Act& a = act();
	actFinish(a, a.lastTick, "NEXT");
	if (!every) return;
	a.objs.clear();
	a.glob.clear();
	a.on = true;
	a.headers = false;
	a.every = every;
	// OPENDASH_ACTFROM=<tick>: sample from that tick, W (watch) lines only - the GD side's job "actfrom" (a fast watch run)
	a.next = odGetenv("OPENDASH_ACTFROM") ? std::max(0, std::atoi(odGetenv("OPENDASH_ACTFROM"))) : 0;
	a.lastTick = 0;
	a.level = level;
	a.out.open(fs::path(capDir()) / std::to_string(level) / "activity.txt", std::ios::trunc);
	a.out << "A " << level << " every " << every << "\n";
}

void VisualCapture::activityTrigger(GameObject* o)
{
	Act& a = act();
	if (!a.on || !o) return;
	auto* pl = PlayLayer::getInstance();
	const Vec2 p = o->getRealPosition();
	a.out << fmt::format("T {} {} {} {:.2f} {:.2f} p {:.4f} {:.4f}\n", pl ? pl->_replay.tick : -1, o->_uniqueID + 1, o->getID(), p.x, p.y, pl && pl->_player1 ? pl->_player1->getPositionX() : 0.f, pl && pl->_player1 ? pl->_player1->getPositionY() : 0.f);
}

void VisualCapture::activitySample(PlayLayer* pl)
{
	Act& a = act();
	if (!a.on || !pl) return;
	const int tick = pl->_replay.tick;
	if (pl->_replay.finished)
	{
		actFinish(a, tick, "END");
		return;
	}
	if (tick < a.next) return;
	a.next = (tick / a.every + 1) * a.every;
	a.lastTick = tick;
	pl->materializeAllLazy();   // (lazy group combinations: every pose exact before the whole-level scan)
	// every object's header once (uids differ between the games: activity_compare pairs by id + start position)
	if (!a.headers)
	{
		a.headers = true;
		for (GameObject* o : pl->_pObjects)
			if (o) actHeader(a, a.objs[o->_uniqueID + 1], o);
	}

	for (GameObject* o : pl->_pObjects)
	{
		if (!o || o->_groups.empty()) continue;
		const int uid = o->_uniqueID + 1;
		ActObj& t = a.objs[uid];
		const Vec2 rp = o->getRealPosition();
		static const std::vector<int> watch = [] {   // OPENDASH_DBG_ACTWATCH=<id>,<stx>,<sty>: W lines, exact pos every sample
			std::vector<int> v;
			if (const char* e = odGetenv("OPENDASH_DBG_ACTWATCH"))
				for (const char* c = e; *c;) { v.push_back(std::atoi(c)); while (*c && *c != ',') c++; if (*c) c++; }
			return v;
		}();
		for (size_t w = 0; w + 2 < watch.size(); w += 3)   // id,stx,sty[,id,stx,sty...]; a UI object by its laid-out position
		{
			const Vec2 sp = o->_isUIObject ? o->_uiPinPos : o->getStartPosition();
			if (o->getID() == watch[w] && std::lround(sp.x) == watch[w + 1] && std::lround(sp.y) == watch[w + 2])
				a.out << fmt::format("W {} {:.4f} {:.4f} p1 {:.4f} {:.4f} id {} {} {} r {:.4f} {:.4f} s {:.4f} {:.4f}\n", tick, rp.x, rp.y,
									 pl->_player1->getPositionX(), pl->_player1->getPositionY(), watch[w], watch[w + 1], watch[w + 2],
									 o->getRotationSkewX(), o->getRotationSkewY(), o->getScaleX(), o->getScaleY());
		}
		static const bool watchOnly = odGetenv("OPENDASH_ACTFROM") && std::atoi(odGetenv("OPENDASH_ACTFROM")) > 0;
		if (watchOnly) continue;
		// (GameObject::groupOpacityMod: each distinct group once, ascending - see GameObject::_effectGroups)
		float op = 1.f;
		std::vector<int> og = o->_groups;
		std::sort(og.begin(), og.end());
		og.erase(std::unique(og.begin(), og.end()), og.end());
		for (int g : og)
		{
			auto it = pl->_groups.find(g);
			if (it != pl->_groups.end()) op *= it->second._alpha;
		}
		// (an auto-spinner: GD's getRotationX/Y never see the visual spin - its sample is the authored rotation plus the rotate
		// triggers' turns - so OpenDash logs the same, not the spun node angle; the spin itself is decoration)
		const float rxs = o->_hasRotateAnim ? o->_startRotation + o->_trRot : o->getRotationSkewX();
		const float rys = o->_hasRotateAnim ? o->_startRotation + o->_trRot : o->getRotationSkewY();
		const float v[8] = {rp.x, rp.y, rxs, rys, o->gdScaleX(), o->gdScaleY(), op, o->_toggledOn ? 1.f : 0.f};
		const float neutral[8] = {o->getStartPositionX(), o->getStartPositionY(), 0.f, 0.f, 1.f, 1.f, 1.f, 1.f};
		for (int i = 0; i < 8; i++)
		{
			const int r = actStep(t.f[i], v[i], kActEps[i], tick);
			if (r == 1 && std::fabs(v[i] - neutral[i]) > kActEps[i])
			{
				actHeader(a, t, o);
				a.out << fmt::format("I {} {} {:.4f}\n", uid, kActField[i], v[i]);
			}
			else if (r == 2)
			{
				actHeader(a, t, o);
				a.out << fmt::format("S {} {} {} {} {:.4f} {:.4f}\n", uid, kActField[i], t.f[i].t0, t.f[i].tChange, t.f[i].v0, t.f[i].last);
			}
		}
	}
	// layer state
	actGlobal(a, "cam.x", pl->m_obCamPos.x, 0.01f, 0.f, tick);
	actGlobal(a, "cam.y", pl->m_obCamPos.y, 0.01f, 0.f, tick);
	actGlobal(a, "cam.zoom", pl->cameraZoom(), 0.0005f, 1.f, tick);
	actGlobal(a, "cam.angle", pl->cameraAngle(), 0.01f, 0.f, tick);
	actGlobal(a, "timewarp", pl->_timeWarp, 0.0005f, 1.f, tick);
	actGlobal(a, "bg.id", (float)pl->_bgID, 0.5f, 1.f, tick);
	actGlobal(a, "ground.id", (float)pl->_groundID, 0.5f, 1.f, tick);
	actGlobal(a, "mg.id", (float)pl->_mgID, 0.5f, 0.f, tick);
	actGlobal(a, "bg.vis", pl->m_pBG && pl->m_pBG->isVisible() ? 1.f : 0.f, 0.5f, 1.f, tick);
	actGlobal(a, "ground.vis", pl->_bottomGround && pl->_bottomGround->isVisible() ? 1.f : 0.f, 0.5f, 1.f, tick);
	actGlobal(a, "ceiling.vis", pl->_ceiling && pl->_ceiling->isVisible() ? 1.f : 0.f, 0.5f, 1.f, tick);
	actGlobal(a, "mg.vis", pl->_mg && pl->_mg->isVisible() ? 1.f : 0.f, 0.5f, 1.f, tick);
	actGlobal(a, "attempt", pl->_attemptLabel && pl->_attemptLabel->isVisible() ? pl->_attemptLabel->getDisplayedOpacity() / 255.f : 0.f, 0.002f, 0.f, tick);
	actGlobal(a, "p1.vis", pl->_player1 && pl->_player1->isVisible() ? 1.f : 0.f, 0.5f, 1.f, tick);
	actGlobal(a, "p2.vis", pl->_isDualMode && pl->_player2 && pl->_player2->isVisible() ? 1.f : 0.f, 0.5f, 0.f, tick);
	actGlobal(a, "dual", pl->_isDualMode ? 1.f : 0.f, 0.5f, 0.f, tick);
	if (pl->_player1)   // end-of-tick player position
	{
		actGlobal(a, "p1.x", pl->_player1->getPositionX(), 0.001f, 0.f, tick);
		actGlobal(a, "p1.y", pl->_player1->getPositionY(), 0.001f, 0.f, tick);
	}
	// colour channels as the capture dumps them (see dumpState)
	for (int ch = 1; ch <= 1013; ch++)
	{
		Color32 col = Color32::white;
		float o = 1.f;
		if (auto it = pl->_colorChannels.find(ch); it != pl->_colorChannels.end())
		{
			SpriteColor& sc = it->second;
			col = sc._copyingColorID > 0 ? (sc._activeValid ? sc._inheritedColor : sc._color) : sc._color;
			o = sc.shownOpacity() / 255.f;
		}
		const std::string p = "c" + std::to_string(ch);
		actGlobal(a, p + "r", col.r, 0.5f, 255.f, tick);
		actGlobal(a, p + "g", col.g, 0.5f, 255.f, tick);
		actGlobal(a, p + "b", col.b, 0.5f, 255.f, tick);
		actGlobal(a, p + "o", o, 0.002f, 1.f, tick);
	}
}

#include "SamplingProfiler.h"
#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
#endif

void VisualCapture::profilerStart() { SamplingProfiler::start(); }
void VisualCapture::profilerFrame(uint64_t frame)
{
#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
	SamplingProfiler::g_frame.store(frame, std::memory_order_relaxed);
#else
	(void)frame;
#endif
}
void VisualCapture::profilerDump(const std::string& tag) { SamplingProfiler::dump(tag); }
void VisualCapture::profilerPause(bool p) { SamplingProfiler::setPaused(p); }
