// GD 2.2091's LevelEditorLayer (see LevelEditorLayer.h). RVAs are the 2.2091 PC exe's.
#include "LevelEditorLayer.h"
#include "GameToolbox/rand.h"
#include "editor/AutoBackup.h"
#include "axmol/platform/FileUtils.h"
#include "GameToolbox/gdsave.h"
#include <ctime>
#include <filesystem>

#include <set>
#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include "axmol/audio/AudioEngine.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/scene/Scene.h"
#include "editor/EditorUI.h"
#include "editor/EditorControls.h"
#include "editor/GDObjectCode.h"
#include "GameManager.h"
#include "GJGameLevel.h"
#include "GroundLayer.h"
#include "LocalLevelManager.h"
#include "PlayerObject.h"
#include "UILayer.h"
#include "GameToolbox/conv.h"
#include "MenuItemSpriteExtra.h"
#include "OBB2D.h"
#include "axmol/2d/Menu.h"
#include <cstdlib>
#include <climits>
#include "DeathMarkerLayer.h"
#include "DeathTracker.h"
#include "GameLevelManager.h"
#include "GDParticleSystem.h"

namespace ax { extern bool g_axSmoothFix; }   // axmol Director (OpenDash patch): GD's director +0xb2

EditorObjectEntry::~EditorObjectEntry() = default;

namespace
{
	// the playtest's level string, handed to its PlayLayer::init (read from the level's string field)
	thread_local const std::string* t_playtestString = nullptr;

	// LevelTools::timeForPos: seconds to reach x through the speed portals (by x) from the start speed. GD's speeds
	// (units / s): 0.5x 251.16, 1x 311.58, 2x 387.42, 3x 468, 4x 576 (kA4: 0 normal, 1 slow, 2 fast, 3 faster, 4 fastest)
	float speedValue(int speed)
	{
		switch (speed)
		{
		case 1: return 251.16f;
		case 2: return 387.42f;
		case 3: return 468.f;
		case 4: return 576.f;
		default: return 311.58f;
		}
	}
	int portalSpeed(int id)
	{
		switch (id)
		{
		case 200: return 1;
		case 201: return 0;
		case 202: return 2;
		case 203: return 3;
		case 1334: return 4;
		default: return -1;
		}
	}
}

// EditorPauseLayer::init 0x180e80 / updateLevelInfo 0x3ff620: timeForPos(last object x + 340), at least k95 (240ths);
// length: < 10 s tiny, < 30 short, < 60 medium, < 120 long, else XL, platformer 5
float LevelEditorLayer::timeAtX(float endX)
{
	std::vector<std::pair<float, int>> portals;
	for (EdObj* e : _objects)
		if (int sp = portalSpeed(e->gd->id()); sp >= 0) portals.emplace_back(e->gd->f<float>(0x4c), sp);
	std::sort(portals.begin(), portals.end());
	float t = 0.f, x = 0.f;
	int speed = _gdSettings->f<int>(0x14c);
	for (auto& [px, sp] : portals)
	{
		if (px >= endX) break;
		if (px > x) { t += (px - x) / speedValue(speed); x = px; }
		speed = sp;
	}
	if (endX > x) t += (endX - x) / speedValue(speed);
	return t;
}

float LevelEditorLayer::levelTime(int* lengthKey)
{
	const auto& S = *_gdSettings;
	const float endX = getLastObjectX() + 340.f;
	std::vector<std::pair<float, int>> portals;
	for (EdObj* e : _objects)
		if (int sp = portalSpeed(e->gd->id()); sp >= 0) portals.emplace_back(e->gd->f<float>(0x4c), sp);
	std::sort(portals.begin(), portals.end());
	float t = 0.f, x = 0.f;
	int speed = S.f<int>(0x14c);
	for (auto& [px, sp] : portals)
	{
		if (px >= endX) break;
		if (px > x) { t += (px - x) / speedValue(speed); x = px; }
		speed = sp;
	}
	if (endX > x) t += (endX - x) / speedValue(speed);
	const int k95 = getLevel()->coderInt("k95");
	if (k95 > 0 && t <= (float)k95 / 240.f) t = (float)k95 / 240.f;
	if (lengthKey)
	{
		int len = 0;
		if (S.f<bool>(0x155)) len = 5;
		else
		{
			const int s = (int)t;
			if (s > 9) len = s < 30 ? 1 : s < 60 ? 2 : (s > 0x77) + 3;
		}
		*lengthKey = len;
	}
	return t;
}

// getSongIDs 0x3f3600 / getSFXIDs 0x3f4040: sorted ids of the custom song, Song triggers (1934), SFX triggers (3602)
namespace
{
	std::string joinIDs(const std::set<int>& ids)
	{
		std::string out;
		for (int id : ids)
		{
			if (!out.empty()) out += ",";
			out += std::to_string(id);
		}
		return out;
	}
}

std::string LevelEditorLayer::songIDString()
{
	std::set<int> ids;
	if (getLevel()->_songID > 0) ids.insert(getLevel()->_songID);
	for (EdObj* e : _objects)
		if (e->gd->id() == 1934 && e->gd->f<int>(0x760) > 0) ids.insert(e->gd->f<int>(0x760));
	return joinIDs(ids);
}

std::string LevelEditorLayer::sfxIDString()
{
	std::set<int> ids;
	for (EdObj* e : _objects)
		if (e->gd->id() == 3602 && e->gd->f<int>(0x760) > 0) ids.insert(e->gd->f<int>(0x760));
	return joinIDs(ids);
}

int LevelEditorLayer::songIDCount()
{
	std::set<int> ids;
	if (getLevel()->_songID > 0) ids.insert(getLevel()->_songID);
	for (EdObj* e : _objects)
		if (e->gd->id() == 1934 && e->gd->f<int>(0x760) > 0) ids.insert(e->gd->f<int>(0x760));
	return (int)ids.size();
}

int LevelEditorLayer::sfxIDCount()
{
	std::set<int> ids;
	for (EdObj* e : _objects)
		if (e->gd->id() == 3602 && e->gd->f<int>(0x760) > 0) ids.insert(e->gd->f<int>(0x760));
	return (int)ids.size();
}

// levelSettingsUpdated 0x3ef860: (DrawGridLayer::loadTimeMarkers,) loadLevelSettings; a changed section factor re-files the objects
void LevelEditorLayer::levelSettingsUpdated()
{
	const float old = _sectionFactorY;
	_sectionFactorY = (_gdSettings->f<bool>(0x155) || _gdSettings->f<bool>(0x1cd)) ? 0.01f : 0.f;
	m_platformerMode = _gdSettings->f<bool>(0x155);
	if (old != _sectionFactorY)
		for (EdObj* e : _objects) updateObjectSection(e);
}

void LevelEditorLayer::setGroundArt(int id, int line)
{
	_lineType = line;
	_groundID = -1;   // swapGround returns on the same id, and the line is part of the layer
	swapGround(id);
}

void LevelEditorLayer::syncColorChannel(int channel)
{
	const std::string piece = gdobj::colorActionString(_gdSettings->colorAction(channel));
	auto parts = GameToolbox::splitByDelimStringView(piece, '_');
	fillColorChannel(parts, channel);
}

// updateLevelFont 0x3fd9c0: every text object's label is made again in the new font (updateTextLabels)
void LevelEditorLayer::updateLevelFont(int index)
{
	if (index == _gdSettings->f<int>(0x168)) return;
	for (GameObject* obj : _textObjects)
	{
		auto& cold = obj->cold();
		if (cold._textLabel)
		{
			cold._textLabel->removeFromParent();
			cold._textLabel = nullptr;
		}
	}
	_gdSettings->f<int>(0x168) = index;
	_levelSettings.fontId = index;
}

bool LevelEditorLayer::isPlatformerLevel() const { return _gdSettings->f<bool>(0x155); }

// DrawGridLayer::draw (0x40a8a0) after the grid: markers, guides, effect / music / duration lines, centre cross, portal band
void LevelEditorLayer::drawGridLines(LevelEditorLayer* ed, float x0, float y0, float x1, float y1, float top)
{
	auto* gm = GameManager::getInstance();
	auto* view = ax::Director::getInstance()->getRenderView();
	const float unit = 2.f / (view ? view->getScaleX() : 1.f);
	auto seg = [&](ax::Vec2 a, ax::Vec2 b, ax::Color32 c, float px) {
		const ax::Color col(c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f);
		if (px <= 1.f) _gridDraw->drawLine(a, b, col);
		else _gridDraw->drawLine(a, b, col, px * unit, ax::DrawNode::EndType::Butt, ax::DrawNode::EndType::Butt);
	};
	const float lo = -3000.f, hi = 240000.f;
	const float yb = std::max(lo, y0), yt = std::min(top, y1), xb = std::max(lo, x0), xt = std::min(hi, x1);
	const bool hideInvisible = gm->getGameVariable("0121"), ldm = gm->getGameVariable("0209");
	auto shown = [&](EdObj* o) {
		gdobj::GDObj& g = *o->gd;
		return ((!hideInvisible || !g.f<bool>(0x516)) && (!ldm || !g.f<bool>(0x4f3))) || g.f<bool>(0x475);
	};
	const int mode = ed->_playbackMode;

	// song markers (GameManager +0x3b9): type 0.9 yellow, 1 green, else orange
	if (gm->getGameVariable("showSongMarkers"))
	{
		if (ed->_markersString != (ed->_gdSettings ? ed->_gdSettings->guidelines : std::string())) ed->loadTimeMarkers();
		for (const auto& [x, type] : ed->_timeMarkers)
		{
			if (lo <= x)
			{
				if (x0 <= x && x <= x1)
				{
					const ax::Color32 c = type == 0.9f ? ax::Color32(255, 255, 0, 255) : type == 1.f ? ax::Color32(127, 255, 0, 255) : ax::Color32(255, 127, 0, 255);
					seg(ax::Vec2(x, yb), ax::Vec2(x, yt), c, 1.f);
				}
				if (x1 < x) break;
			}
		}
	}
	// BPM guides (GameManager +0x3ba, the id 3642 objects): +0x740 bpm, +0x744 beats per bar, +0x748 speed, +0x5bc duration
	if (gm->getGameVariable("showBPMMarkers"))
	{
		for (EdObj* o : ed->_gridAudioLines)
		{
			gdobj::GDObj& g = *o->gd;
			int bpm = g.f<int>(0x740);
			if (g.f<bool>(0x74c) || bpm <= 0 || !shown(o)) continue;
			float sp = 311.580017f;
			const int sid = g.f<int>(0x748);
			if (sid == 1) sp = 251.16f;
			else if (sid == 2) sp = 387.420013f;
			else if (sid == 3) sp = 468.000061f;
			else if (sid == 4) sp = 576.000061f;
			const int bar = g.f<int>(0x744);
			if (0 < bar) bpm *= bar;
			const float step = (60.f / (float)bpm) * sp;
			float x = o->getPosition().x;
			const float end = std::min(x1, sp * g.f<float>(0x5bc) + x);
			int i = 0;
			if (x < x0)
			{
				i = (int)std::ceil((x0 - x) / step);
				x += (float)i * step;
			}
			for (; x < end; x += step, i++)
				seg(ax::Vec2(x, yb), ax::Vec2(x, yt), (bar < 1 || i % bar == 0) ? ax::Color32(255, 255, 0, 255) : ax::Color32(255, 127, 0, 255), 1.f);
		}
	}
	if (mode != 1)
	{
		// effect lines (+0x3944 gv 0043): one per x, the +0x4ec objects sorted by x
		if (gm->getGameVariable("0043"))
		{
			if (ed->_sortEffects)
			{
				ed->_sortEffects = false;
				std::stable_sort(ed->_gridEffects.begin(), ed->_gridEffects.end(), [](EdObj* a, EdObj* b) { return a->getPosition().x < b->getPosition().x; });
			}
			float last = -1.f;
			for (EdObj* o : ed->_gridEffects)
			{
				const float x = o->getPosition().x;
				if (x < x0) continue;
				if (x1 < x) break;
				gdobj::GDObj& g = *o->gd;
				if ((!g.f<bool>(0x28e) && shown(o)) || g.f<bool>(0x475))
					if (!g.f<bool>(0x5d0) && !g.f<bool>(0x5d1) && last < x)
					{
						last = x;
						seg(ax::Vec2(x, yb), ax::Vec2(x, yt), ax::Color32(0, 255, 255, 150), 1.f);
					}
			}
		}
		// portal guides: the band a ship / ball / ... portal opens, on the 30 grid, never under 90
		for (EdObj* o : ed->_gridGuides)
		{
			if (!shown(o)) continue;
			const int t = o->objectType();
			const float h = t == 0x10 ? 240.f : t == 0x21 ? 270.f : 300.f;
			const float b = std::floor(((o->getPosition().y - h * 0.5f) + 0.f) / 30.f) * 30.f;
			const float y = 90.f <= b ? b : 90.f;
			const float y2 = (h + y) - 0.f;
			if (lo <= y && y <= top) seg(ax::Vec2(xb, y), ax::Vec2(xt, y), ax::Color32(0, 255, 255, 255), 2.f);
			if (lo <= y2 && y2 <= top) seg(ax::Vec2(xb, y2), ax::Vec2(xt, y2), ax::Color32(0, 255, 255, 255), 2.f);
		}
	}
	// the music line (EditorUI +0x2cc playing), the start line (+0x3ba8)
	if (mode == 0 && ed->_editorUI)
	{
		const bool playing = ed->_editorUI->musicPlaying();
		ax::Color32 c(50, 255, 50, playing ? 255 : 100);
		const float width = playing ? 5.f : 3.f;
		if (playing)
		{
			const float px = ed->xForTime(ed->_editorUI->musicTime());
			if (0.f < px) { ed->_playbackX = px; ed->_playbackY = 0.f; }
		}
		if (0.f < ed->_playbackX && x0 <= ed->_playbackX && ed->_playbackX <= x1)
			seg(ax::Vec2(ed->_playbackX, yb), ax::Vec2(ed->_playbackX, yt), c, width);
		else if (0.f < ed->_playbackY && y0 <= ed->_playbackY && ed->_playbackY <= y1)
			seg(ax::Vec2(xb, ed->_playbackY), ax::Vec2(xt, ed->_playbackY), c, width);
		const float s = ed->_startLineX;
		if ((s != 0.f || ed->_startLineY != 0.f) && 0.f < s && x0 <= s && s <= x1)
			seg(ax::Vec2(s, yb), ax::Vec2(s, yt), ax::Color32(255, 150, 0, 255), 2.f);
	}
	else if (mode != 0)
	{
		ed->_playbackX = 0.f;
		ed->_playbackY = 0.f;
	}
	// the centre cross (+0x3a69 preview mode, +0x3943 gv 0248 off, the UI up, not while running)
	if (mode != 1 && gm->getGameVariable("0036") && !gm->getGameVariable("0248") && ed->_editorUI && !ed->_editorUI->modeMenusHidden())
	{
		const auto win = ax::Director::getInstance()->getVisibleSize();
		const ax::Vec2 c = ed->toGameLayer(ax::Vec2(win.width * 0.5f, ed->_editorUI->toolbarHeight() * 0.5f + win.height * 0.5f));
		const ax::Color32 col(0, 0, 0, 50);
		seg(ax::Vec2(c.x, yb), ax::Vec2(c.x, yt), col, 2.f);
		seg(ax::Vec2(xb, c.y), ax::Vec2(xt, c.y), col, 2.f);
	}
	// the portal band of a running / paused playtest, in a flying-style mode
	if (mode != 0 && _inPlaybackMode && _player1)
	{
		const float a = gdMinPortalY(), b = gdMaxPortalY();
		if (portalBandMode())
		{
			const ax::Color32 c(255, 175, 50, 255);
			if (a != 90.f) seg(ax::Vec2(xb, a), ax::Vec2(xt, a), c, 2.f);
			seg(ax::Vec2(xb, b), ax::Vec2(xt, b), c, 2.f);
		}
	}
	// duration lines (+0x3946 gv 0058): the +0x4ef objects, +0x718 caches the end point
	if (mode != 1 && gm->getGameVariable("0058"))
	{
		for (EdObj* o : ed->_gridDurations)
		{
			gdobj::GDObj& g = *o->gd;
			if (!shown(o)) continue;
			if (ed->_updateTimeMarkers) g.f<ax::Vec2>(0x718) = ax::Vec2(0.f, 0.f);
			float dur = g.f<float>(0x5bc);
			if (g.id() == 0x3ee) dur = g.f<float>(0x64c) + g.f<float>(0x648) + g.f<float>(0x650);
			else if (g.id() == 0xe12) dur = g.f<float>(0x7d0);
			const ax::Vec2 p((float)g.f<double>(0x3b8), (float)g.f<double>(0x3c0));
			if (!(0.f < dur) || x1 < p.x || top < p.y || (g.f<bool>(0x28e) && !g.f<bool>(0x475))) continue;
			ax::Vec2 e = g.f<ax::Vec2>(0x718);
			if (!g.f<bool>(0x5d1))
			{
				if (e.x == 0.f && e.y == 0.f)
				{
					e = ax::Vec2(ed->xForTime(ed->timeAtX(p.x) + dur), p.y);
					g.f<ax::Vec2>(0x718) = e;
				}
			}
			else
				e = ax::Vec2(dur * 311.5801f + p.x, p.y);   // (exe 0x40bf1a: flt 0x439bca41 here, not 0x439bca3e)
			if (x0 <= e.x && y0 <= e.y)
				seg(ax::Vec2(std::max(x0, p.x), std::max(y0, p.y)), ax::Vec2(std::min(x1, e.x), std::min(y1, e.y)), ax::Color32(100, 100, 100, 75), 2.f);
		}
	}
	ed->_updateTimeMarkers = false;
}

// xForTime: LevelTools::posForTimeInternal's horizontal case over the speed portals (timeAtX's inverse)
float LevelEditorLayer::xForTime(float time)
{
	std::vector<std::pair<float, int>> portals;
	for (EdObj* e : _objects)
		if (int sp = portalSpeed(e->gd->id()); sp >= 0) portals.emplace_back(e->gd->f<float>(0x4c), sp);
	std::sort(portals.begin(), portals.end());
	float t = 0.f, x = 0.f;
	int speed = _gdSettings->f<int>(0x14c);
	for (auto& [px, sp] : portals)
	{
		const float dt = (px - x) / speedValue(speed);
		if (px > x)
		{
			if (time < t + dt) break;
			t += dt;
			x = px;
		}
		speed = sp;
	}
	return x + (time - t) * speedValue(speed);
}

// DrawGridLayer::loadTimeMarkers (0x40a3a0): "time~type~..." pairs; a type under 0.8 (not 0) drops... kept only 0 or from 0.8
void LevelEditorLayer::loadTimeMarkers()
{
	_timeMarkers.clear();
	_markersString = _gdSettings ? _gdSettings->guidelines : std::string();
	if (_markersString.empty()) return;
	std::vector<std::string> parts;
	size_t i = 0;
	while (i <= _markersString.size())
	{
		size_t j = _markersString.find('~', i);
		if (j == std::string::npos) j = _markersString.size();
		parts.push_back(_markersString.substr(i, j - i));
		i = j + 1;
	}
	const float offset = _gdSettings->f<float>(0x158);
	for (size_t k = 0; k + 1 < parts.size(); k += 2)
	{
		const float t = (float)std::atof(parts[k].c_str());
		float type = (float)std::atof(parts[k + 1].c_str());
		if (type == 0.f || 0.8f <= type)
		{
			if (type == 0.f) type = 0.8f;   // (fVar16 keeps 0.8 when the value is 0)
			char a[32], b[32];
			snprintf(a, sizeof a, "%.02f", (double)xForTime(t - offset));
			snprintf(b, sizeof b, "%.02f", (double)type);
			_timeMarkers.emplace_back((float)std::atof(a), (float)std::atof(b));
		}
	}
}

// updateOptions (0x3eef70): the game variables the layer caches (the rest OpenDash reads where it uses them)
void LevelEditorLayer::updateOptions()
{
	auto* gm = GameManager::getInstance();
	_ignoreDamage = gm->getGameVariable("0009");     // +0x8a2 (+ each player's +0xc4c)
	_drawTriggerBoxes = gm->getGameVariable("0044"); // +0x3940
	_showHitboxes = gm->getGameVariable("0045");     // +0x3888
	_increaseMaxUndo = gm->getGameVariable("0013");  // +0x3947
	_previewMode = gm->getGameVariable("0036");      // +0x3a69
	// +0x10e0 (the background) hidden with gv 0078 "Hide Background"; the grid layer z 1399 / -1599 with gv 0039 "Grid On Top"
	setEditorBackgroundVisible(!gm->getGameVariable("0078"));
	if (_gridDraw && _gridDraw->getParent()) _gridDraw->setLocalZOrder(gm->getGameVariable("0039") ? 0x577 : -50);   // (-50: under the object layer here)
	updateHiddenObjects();
	toggleDebugDraw();
	if (_editorUI) _editorUI->optionsChanged();
}

// removeAllObjectsOfType (0x3f22f0): every object of the id (never 747) in one DeleteMulti undo
void LevelEditorLayer::removeAllObjectsOfType(int id)
{
	if (id == 0x2ed) return;
	std::vector<EdObj*> list;
	for (auto& col : _edSections)
		for (auto& sec : col)
			for (EdObj* o : sec)
				if (o->id() == id) list.push_back(o);
	pushUndo(makeUndoWithArray(list, EditorUndoCommand::DeleteMulti));
	for (EdObj* o : list)
	{
		deactivateEditorObject(o);
		removeObjectFromSection(o);
		removeSpecial(o);
		_ldmDirty = true;
	}
}

void LevelEditorLayer::startEditorMusic(float time)
{
	_editorSongStart = time;
	_editorMusicForced = true;
	startMusic();
	_editorMusicForced = false;
	_editorSongStart = 0.f;
}

bool LevelEditorLayer::debugDrawEnabled() { return GameManager::getInstance()->getGameVariable("0045"); }
bool LevelEditorLayer::hitboxTrailEnabled() { return GameManager::getInstance()->getGameVariable("0215"); }
void LevelEditorLayer::recordClick()
{
	if (_player1) _clickPoints.push_back(_player1->getPosition());
}

// updateVisibility 0x3f63b0: gv 0121 hides key 135 objects, gv 0209 the high detail ones (+0x4f3); a selected object stays
void LevelEditorLayer::updateHiddenObjects()
{
	if (_inPlaybackMode) return;
	auto* gm = GameManager::getInstance();
	const bool hideInvisible = gm->getGameVariable("0121"), ldm = gm->getGameVariable("0209");
	for (EdObj* e : _objects)
	{
		gdobj::GDObj& g = *e->gd;
		const bool hide = ((hideInvisible && g.f<bool>(0x516)) || (ldm && g.f<bool>(0x4f3))) && !g.f<bool>(0x475);
		for (GameObject* n : e->nodes)
		{
			n->_isHide = hide;
			n->setVisible(!hide);
			wakeObject(n);
		}
	}
}

void LevelEditorLayer::stopEditorMusic()
{
	if (_songAudioID != -1) ax::AudioEngine::stop(_songAudioID);
	_songAudioID = -1;
}

float LevelEditorLayer::editorMusicElapsed() const
{
	if (_songAudioID == -1) return 0.f;
	return ax::AudioEngine::getCurrentTime(_songAudioID) - _levelSettings.songOffset - (_editorUI ? _editorUI->_musicStart : 0.f);
}

void LevelEditorLayer::setEditorBackgroundVisible(bool visible)
{
	if (m_pBG) m_pBG->setVisible(visible);
}

// DrawGridLayer::draw: dual, or the player in one of the modes with a band (+0x9c1 .. +0x9cc); the layer's band state says so
bool LevelEditorLayer::portalBandMode() const { return _isDualMode || _bandActive; }

void LevelEditorLayer::setEditorGroundVisible(bool visible)
{
	_groundShown = visible;   // (+0x1c9 of both ground layers, the per-frame placement reads it)
}

// updatePreviewParticles (0x401090): gv 0117 / gv 0137 cached, every 2065 object updated
void LevelEditorLayer::updatePreviewParticles()
{
	auto* gm = GameManager::getInstance();
	_previewParticles = gm->getGameVariable("0117");
	_hideParticleIcons = _forceHideParticleIcons || gm->getGameVariable("0137");
	for (EdObj* e : _particleObjects) updatePreviewParticle(e);
}

// updatePreviewParticle (0x4011a0): preview off -> stopped, icon 255; on -> started when visible, icon 50
// (0 with +0x394f); icon 0 while the playtest runs
void LevelEditorLayer::updatePreviewParticle(EdObj* e)
{
	GameObject* n = e->main();
	if (!n) return;
	LevelEditorLayer* ed = _inPlaybackMode && _playtestEditor ? _playtestEditor : this;
	const bool running = ed->_playbackMode == 1;
	int icon;
	if (!_previewParticles)
	{
		if (n->_particle) n->_particle->stopSystem();
		icon = running ? 0 : 255;
	}
	else
	{
		if (n->isVisible() && n->_particle) n->_particle->resetSystem();
		icon = (_hideParticleIcons || running) ? 0 : 50;
	}
	for (GameObject* k : e->nodes) k->_edIconOpacity = icon;
	wakeObject(n);
}

// FUN_140400e80: gv 0118 changed -> cached; the animated objects follow (the per-frame side is updateVisibility's)
void LevelEditorLayer::updatePreviewAnims()
{
	const bool v = GameManager::getInstance()->getGameVariable("0118");
	if (_previewAnims == v) return;
	_previewAnims = v;
	for (EdObj* e : _objects)
		for (GameObject* n : e->nodes) wakeObject(n);
}

// updateEditorMode (0x3fa010): +0x3a69 = +0x3a6a or gv 0036; colours reset (the grey is in updateVisibility)
void LevelEditorLayer::updateEditorMode()
{
	_previewMode = GameManager::getInstance()->getGameVariable("0036");
	for (EdObj* e : _objects) updateObjectEditorColor(e);
	updatePreviewParticles();
}

// FUN_1403f5a70: both marker layers again from the View tab's toggles (0x909784 local, 0x909786 global), unanimated
void LevelEditorLayer::updateDeathMarkers()
{
	dtRemoveMarkerLayers();
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const float z = gameLayerScale();
	const ax::Vec2 p = gameLayerPosition();
	const ax::Rect rect(-p.x / z, -p.y / z, win.width / z, win.height / z);
	if (EditorUI::markersGlobal() && _level)
	{
		std::string blob = GameLevelManager::getInstance()->getDeathDisplayData(_level->_levelID);
		if (blob.empty()) blob = _level->_deathData.globalBlob;
		_dtGlobalCells.clear();
		_dtGlobalMore = DeathTracker::parseGlobalBlob(blob, _dtGlobalCells);
		if (!_dtGlobalCells.empty()) _globalMarkers = addDeathMarkerLayer(true, _dtGlobalCells, false, rect, INT_MIN, INT_MIN, 0.f, 0.f, 0.f, 0);
	}
	if (EditorUI::markersLocal() && _level)
	{
		std::vector<int> cells, triples;
		DeathTracker::scoreStringToVector(_level->_deathData.markerCells, cells);
		for (size_t i = 0; i + 4 <= cells.size(); i += 4)
		{
			triples.push_back(cells[i]);
			triples.push_back(cells[i + 1]);
			triples.push_back(cells[i + 2]);
		}
		if (!triples.empty()) _localMarkers = addDeathMarkerLayer(false, triples, false, rect, INT_MIN, INT_MIN, 0.f, 0.f, 0.f, 0);
	}
	setDeathMarkerLabels(EditorUI::markerLabels());
}

void LevelEditorLayer::setDeathMarkerLabels(bool visible)
{
	if (_localMarkers) _localMarkers->setLabelsVisible(visible);
	if (_globalMarkers) _globalMarkers->setLabelsVisible(visible);
}

LevelEditorLayer::~LevelEditorLayer()
{
	if (_probeOBB) _probeOBB->release();
	if (_objectOBB) _objectOBB->release();
	auto gm = GameManager::getInstance();
	if (static_cast<void*>(gm->m_levelEditorLayer) == static_cast<void*>(this))
	{
		gm->m_levelEditorLayer = nullptr;
		if (!_inPlaybackMode) gm->m_editorEnabled = false;   // (OpenDash: leaving the editor; a new editor may already be up)
	}
}

ax::Scene* LevelEditorLayer::scene(GJGameLevel* level)
{
	auto scene = ax::Scene::create();
	scene->addChild(LevelEditorLayer::create(level));
	return scene;
}

LevelEditorLayer* LevelEditorLayer::create(GJGameLevel* level)
{
	LevelEditorLayer* pRet = new LevelEditorLayer();
	if (pRet->init(level))
	{
		pRet->autorelease();
		return pRet;
	}
	delete pRet;
	return nullptr;
}

LevelEditorLayer* LevelEditorLayer::createPlaytest(GJGameLevel* level, LevelEditorLayer* editor)
{
	LevelEditorLayer* pRet = new LevelEditorLayer();
	pRet->_inPlaybackMode = true;
	pRet->_resetFromStart = false;   // (only PlayLayer's first attempt is fresh: GD's playtest camera has no x >= 15 clamp)
	pRet->_playtestEditor = editor;
	pRet->_editorTimeSpeed = editor->_timeSpeed;
	pRet->_editorMusicSpeed = editor->_musicSpeed;
	const std::string str = editor->getLevelString();
	t_playtestString = &str;
	const bool ok = pRet->init(level, true);
	t_playtestString = nullptr;
	if (ok)
	{
		pRet->autorelease();
		return pRet;
	}
	delete pRet;
	return nullptr;
}

bool LevelEditorLayer::init(GJGameLevel* level)
{
	return init(level, false);
}

// LevelEditorLayer::init (2.2091 0x3ed8e0)
bool LevelEditorLayer::init(GJGameLevel* level, bool noUI)
{
	_isEditor = true;
	_editorView = true;   // (also while a playtest runs: LevelEditorLayer::updateVisibility 0x3f63b0 has no edge fade / enter effect)
	// GameManager +0x2ba = 1: every object made from now on is an editor object (no glow, audio scale, ring circle)
	GameManager::getInstance()->m_editorEnabled = true;
	{
		// init 0x3edb02..: read once here, updateOptions keeps the rest
		auto* gm = GameManager::getInstance();
		_smoothFix = gm->getGameVariable("0102");
		_previewParticles = gm->getGameVariable("0117");
		_previewAnims = gm->getGameVariable("0118");
		_hideParticleIcons = _forceHideParticleIcons || gm->getGameVariable("0137");
		_increaseMaxUndo = gm->getGameVariable("0013");
		_drawTriggerBoxes = gm->getGameVariable("0044");
	}

	// the string PlayLayer loads: the level's (decompressed), or the playtest's
	std::string levelStr = t_playtestString ? *t_playtestString : level->getUnpackedLevelString();
	// a new level: GD starts from a default LevelSettingsObject (init 0x40ea10)
	if (levelStr.find_first_not_of(" \t\r\n;") == std::string::npos)
		levelStr = gdobj::GDLevelSettings().saveString() + ";";
	const std::string keepString = level->_levelString;
	level->_levelString = levelStr;   // (raw "kS38,..." - PlayLayer::init only decompresses a non-'k' string)

	// the pieces PlayLayer makes objects of, with the nodes each one made
	struct Made { size_t piece; GameObject* obj; size_t firstNode; };
	std::vector<Made> made;
	_onObjectLoaded = [&made](size_t piece, GameObject* obj, size_t firstNode) { made.push_back({piece, obj, firstNode}); };
	const bool ok = PlayLayer::init(level, false, false);
	_onObjectLoaded = nullptr;
	level->_levelString = keepString;
	if (!ok) return false;
	setGameplayCursor(false);   // (PlayLayer::init hides / locks the cursor for play; the editor is pointer-driven)
	if (!_inPlaybackMode) ax::g_axSmoothFix = false;   // (GD: director +0xb2 is only on during a playtest with gv 0102)

	// the GD copy of every object, in level-string order = GD's creation order (uniqueIDs 1..)
	auto pieces = GameToolbox::splitByDelimStringView(levelStr, ';');
	if (pieces.empty()) pieces.emplace_back();
	_gdSettings = gdobj::GDLevelSettings::fromString(std::string(pieces[0]));
	std::vector<std::pair<size_t, size_t>> nodeRange(pieces.size(), {0, 0});   // piece -> [first, end) of _pObjects
	for (size_t k = 0; k < made.size(); k++)
	{
		const size_t end = k + 1 < made.size() ? made[k + 1].firstNode : _pObjects.size();
		if (made[k].piece + 1 < nodeRange.size()) nodeRange[made[k].piece + 1] = {made[k].firstNode, made[k].obj ? end : made[k].firstNode};
	}
	// loadLevelSettings: y sections (+0x37a4 = 0.01) only for a platformer (kA22) or kA37 level
	_sectionFactorY = (_gdSettings->f<bool>(0x155) || _gdSettings->f<bool>(0x1cd)) ? 0.01f : 0.f;
	// EditorUI::setupCreateMenu 0x1ca6c0: kI7 = the current editor layer
	_currentLayer = (short)level->coderInt("kI7", 0);
	// the editor's OBBs (+0x908 the probe, +0x3a18 the object's)
	_probeOBB = OBB2D::create(ax::Vec2(0.f, 0.f), 0.f, 0.f, 0.f);
	_objectOBB = OBB2D::create(ax::Vec2(0.f, 0.f), 0.f, 0.f, 0.f);
	_probeOBB->retain();
	_objectOBB->retain();
	int layerToken = 0;   // (non-null: loaded into a level - GD keeps key 274)
	for (size_t i = 1; i < pieces.size(); i++)
	{
		if (pieces[i].empty()) continue;
		auto gd = gdobj::objectFromString(std::string(pieces[i]), &layerToken);
		auto [first, end] = nodeRange[i];
		// createObjectsFromString: no secret coins, a fourth user coin is dropped
		if (gd && (gd->id() == 0x8e || (gd->id() == 0x531 && 2 < coinCount()))) gd = nullptr;
		if (!gd)
		{
			// an object GD would not make: never drawn, never saved
			for (size_t n = first; n < end && n < _pObjects.size(); n++)
				if (_pObjects[n]) { deactivateObject(_pObjects[n]); unfileFromSection(_pObjects[n]); _pObjects[n]->setVisible(false); }
			continue;
		}
		// createObjectsFromString (0x3f0150): each object filed in its section and addSpecial, in string order
		EdObj* e = addEntry(std::move(gd));
		for (size_t n = first; n < end && n < _pObjects.size(); n++)
			if (_pObjects[n])
			{
				e->nodes.push_back(_pObjects[n]);
				_nodeEntry[_pObjects[n]] = e;
			}
		loadGroupParents(e);
		addToSection(e);
		addSpecial(e);
	}
	_savedLevelString = getLevelString();

	// the death cross (init 0x3ee78e): d_cross_01_001 in the GJ_GameSheet T1 batch at z 10, red, hidden, scale 0.7
	if ((_deathCross = ax::Sprite::createWithSpriteFrameName("d_cross_01_001.png")))
	{
		_objectLayer->addChild(_deathCross, BaseGameLayer::packGdZ(360, 10, 0));
		_deathCross->setColor(ax::Color32(255, 0, 0, 255));
		_deathCross->setVisible(false);
		_deathCross->setScale(0.7f);
	}

	if (_inPlaybackMode)
	{
		// the playtest's game: starts at once (onPlaytest 0x3fe7e0, +0x89c = 1); no progress bar, percentage, end portal
		_playerPoints.clear();
		_player2Points.clear();
		if (m_pHudLayer && m_pHudLayer->_listener) m_pHudLayer->_listener->setEnabled(false);
		if (_endPortal) _endPortal->setVisible(false);
		if (_progressGroove) _progressGroove->setVisible(false);
		if (_progressFill) _progressFill->setVisible(false);
		if (m_pPercentage) m_pPercentage->setVisible(false);
		if (_infoLabel) _infoLabel->setVisible(false);
		_gridDraw = ax::DrawNode::create();
		addWorldChild(_gridDraw, -50);
		_startDelayActive = false;
		startGame();
		return true;
	}

	// the editor view: no players, no HUD; the camera is the editor's
	if (_player1) _player1->setVisible(false);
	if (_player2) _player2->setVisible(false);
	// the HUD's UILayer would take every touch; GD's editor UILayer only gets them from EditorUI::ccTouchBegan
	if (m_pHudLayer)
	{
		m_pHudLayer->setVisible(false);
		if (m_pHudLayer->_listener) m_pHudLayer->_listener->setEnabled(false);
	}
	if (_endPortal) _endPortal->setVisible(false);
	if (_progressGroove) _progressGroove->setVisible(false);
	if (_progressFill) _progressFill->setVisible(false);
	_player1->noclip = true;
	_player2->noclip = true;

	_gridDraw = ax::DrawNode::create();
	addWorldChild(_gridDraw, -50);   // (DrawGridLayer: under the object layer)

	if (!noUI)
	{
		_editorUI = EditorUI::create(this);
		addChild(_editorUI, 100);
		updateOptions();
		setEditorGroundVisible(GameManager::getInstance()->getGameVariable("0037"));
	}
	// init 0x3ed8e0: the saved game layer position (kI1 / kI2) unless (0, 0), then its scale (kI3) unless 0
	const ax::Vec2 savedPos(level->coderFloat("kI1", 0.f), level->coderFloat("kI2", 0.f));
	if (!(savedPos.x == 0.f && savedPos.y == 0.f))
	{
		setGameLayerPosition(savedPos);
		if (_editorUI) _editorUI->updateSlider();
	}
	if (level->coderFloat("kI3", 0.f) != 0.f)
	{
		setGameLayerScale(level->coderFloat("kI3", 0.f));
		if (_editorUI) _editorUI->updateSlider();
	}
	// the ground scrolls by the camera's delta: PlayLayer::init's play camera must not count as one
	m_obCamPos = _camWorld;
	_lastRenderedCamX = m_obCamPos.x;
	_lastRenderedCamY = m_obCamPos.y;
	_lastRenderedZoom = _camZoom;
	if (_bottomGround) _bottomGround->setGroundX(0.f);
	// updateCameraBGArt's first delta in GD: the camera from (0, 0) to the editor's, at the BG's speed
	_bgScreenPos = ax::Vec2(-_camWorld.x * _cf[173] * _camZoom, -_camWorld.y * _cf[174] * _camZoom);
	return true;
}

// --- the editor's camera ----------------------------------------------------------------------------------------------
// GD's object layer (+0x10c8) draws world w at P + w * z; OpenDash's layer is moved by -camera * zoom, so P = -camera * zoom
ax::Vec2 LevelEditorLayer::gameLayerPosition() const
{
	const LevelEditorLayer* v = viewLayer();
	return -v->_camWorld * v->_camZoom;
}
void LevelEditorLayer::setGameLayerPosition(ax::Vec2 p)
{
	LevelEditorLayer* v = const_cast<LevelEditorLayer*>(viewLayer());
	v->_camWorld = -p / v->_camZoom;
}
float LevelEditorLayer::gameLayerScale() const { return viewLayer()->_camZoom; }
void LevelEditorLayer::setGameLayerScale(float z)
{
	const ax::Vec2 p = gameLayerPosition();
	const_cast<LevelEditorLayer*>(viewLayer())->_camZoom = z;
	setGameLayerPosition(p);
}
ax::Vec2 LevelEditorLayer::toGameLayer(ax::Vec2 screen) const { return (screen - gameLayerPosition()) / gameLayerScale(); }
ax::Vec2 LevelEditorLayer::fromGameLayer(ax::Vec2 world) const { return gameLayerPosition() + world * gameLayerScale(); }

void LevelEditorLayer::updateCamera(float dt)
{
	if (!_inPlaybackMode || _playtestPaused)
	{
		m_obCamPos = _camWorld;
		_cf[82] = _camZoom;
	}
	PlayLayer::updateCamera(dt);
	// (the EditorUI is a screen child: PlayLayer::visit already undoes the camera for it)
}

void LevelEditorLayer::updateGame(float delta)
{
	setInstance();
	if (!_inPlaybackMode && !_loadingObjects) updateAutoSave(delta);
	if (_inPlaybackMode)
	{
		if (_playtestPaused)
		{
			// +0x89c == 2: the game stands still, the editor's camera moves the view
			updateCamera(delta);
			updateVisibility(delta);
		}
		else
			PlayLayer::updateGame(delta);
		drawGrid();
		return;
	}
	if (_loadingObjects) return;
	_editorTime += delta;
	updateCamera(delta);
	updateVisibility(delta);
	drawGrid();
}

// DrawGridLayer::draw (0x40a8a0) up to the ground line: grid lines inside -3000 .. 240000 x -3000 .. top, x 0 / 240000 /
// top white (255, 255, 255, 150), the rest black 150; gv 0038 / 0079 hide it; ground line (y 90) unless gv 0037
void LevelEditorLayer::drawGrid()
{
	if (!_gridDraw) return;
	_gridDraw->clear();
	LevelEditorLayer* ed = _inPlaybackMode ? _playtestEditor : this;
	if (!ed || !ed->_editorUI) return;   // (+0x3a38)
	auto* gm = GameManager::getInstance();
	const bool grid = gm->getGameVariable("0038") && !(ed->_playbackMode == 1 && gm->getGameVariable("0079"));
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const float z = cameraZoom(), x0 = m_obCamPos.x, y0 = m_obCamPos.y, x1 = win.width / z + x0, y1 = win.height / z + y0;
	const float g = ed->_editorUI->_gridSize, lo = -3000.f, hi = 240000.f;
	const float top = (float)(ed->_gdSettings && ed->_gdSettings->f<bool>(0x1cd) ? 1000 : 80) * 30.f + 90.f;
	const ax::Color white(1.f, 1.f, 1.f, 150.f / 255.f), black(0.f, 0.f, 0.f, 150.f / 255.f);
	// glLineWidth is in frame pixels; 2 px = half a point width of 1 px, Axmol's half-width being thickness * 0.25
	auto* view = ax::Director::getInstance()->getRenderView();
	const float wide = 4.f / (view ? view->getScaleX() : 1.f);
	auto line = [&](ax::Vec2 a, ax::Vec2 b, const ax::Color& c, bool two) {
		if (two) _gridDraw->drawLine(a, b, c, wide, ax::DrawNode::EndType::Butt, ax::DrawNode::EndType::Butt);
		else _gridDraw->drawLine(a, b, c);
	};
	std::vector<std::pair<ax::Vec2, ax::Vec2>> batch;
	const float xb = std::max(lo, x0), xt = std::min(hi, x1), yb = std::max(lo, y0), yt = std::min(top, y1);
	int i = (int)std::floor(x0 / g);
	float p = (float)i * g;
	while (p < x1)
	{
		p = (float)i * g;
		if (lo <= p && p <= hi)
		{
			if (p == 0.f || p == hi) line(ax::Vec2(p, yb), ax::Vec2(p, yt), white, false);
			else if (grid && batch.size() < 600) batch.emplace_back(ax::Vec2(p, yb), ax::Vec2(p, yt));
		}
		i++;
	}
	const float f = std::fmod(90.f, g);
	i = (int)std::floor((y0 - f) / g);
	while ((p = (float)i * g + f) < y1)
	{
		if (lo <= p && p <= top && p != 90.f)
		{
			if (p == top) line(ax::Vec2(xb, p), ax::Vec2(xt, p), white, true);
			else if (grid && batch.size() < 600) batch.emplace_back(ax::Vec2(xb, p), ax::Vec2(xt, p));
		}
		i++;
	}
	for (const auto& [a, b] : batch) line(a, b, black, false);
	if (!gm->getGameVariable("0037") && y0 <= 90.f && 90.f <= y1) line(ax::Vec2(xb, 90.f), ax::Vec2(xt, 90.f), white, true);
	drawGridLines(ed, x0, y0, x1, y1, top);
}

void LevelEditorLayer::showCompleteText() {}

void LevelEditorLayer::onEnter()
{
	// (not PlayLayer::onEnter: losing the window focus must not open the play pause menu)
	Layer::onEnter();
	auto listener = ax::EventListenerKeyboard::create();
	listener->onKeyPressed = [this](ax::EventKeyboard* e) { this->onKeyPressed(e->getKeyCode(), e); };
	listener->onKeyReleased = [this](ax::EventKeyboard* e) { this->onKeyReleased(e->getKeyCode(), e); };
	// (CCKeyboardDispatcher's repeat flag +0x9d: EditorUI FUN_1401c1bf0 lets only some actions repeat)
	listener->onKeyRepeat = [this](ax::EventKeyboard* e) {
		EditorUI* ui = _inPlaybackMode ? (_playtestEditor ? _playtestEditor->_editorUI : nullptr) : _editorUI;
		if (ui && (!_inPlaybackMode || _playtestPaused)) ui->keyDown(e->getKeyCode(), true, true);
	};
	ax::Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);
	setInstance();
}

void LevelEditorLayer::onExit()
{
	ax::Director::getInstance()->getEventDispatcher()->removeEventListenersForTarget(this);
	PlayLayer::onExit();
	if (!_inPlaybackMode) ax::g_axSmoothFix = GameManager::getInstance()->getGameVariable("0023");   // (back to what PlayLayer expects)
	clearInstance();   // (onEnter sets it again; PlayLayer clears it in exit(), which the editor does not run)
}

void LevelEditorLayer::onKeyPressed(ax::EventKeyboard::KeyCode keyCode, ax::Event* event)
{
	if (_inPlaybackMode)
	{
		EditorUI* ui = _playtestEditor ? _playtestEditor->_editorUI : nullptr;
		// EditorUI::keyBackClicked -> onPause (it stops the playtest); paused, the keys are the editor's
		if (keyCode == ax::EventKeyboard::KeyCode::KEY_ESCAPE) { if (ui) ui->onPause(); return; }
		if (_playtestPaused) { if (ui) ui->keyDown(keyCode, true); return; }
		PlayLayer::onKeyPressed(keyCode, event);
		return;
	}
	if (_editorUI) _editorUI->keyDown(keyCode, true);
}

void LevelEditorLayer::onKeyReleased(ax::EventKeyboard::KeyCode keyCode, ax::Event* event)
{
	if (_inPlaybackMode)
	{
		if (_playtestPaused) { if (_playtestEditor && _playtestEditor->_editorUI) _playtestEditor->_editorUI->keyDown(keyCode, false); return; }
		PlayLayer::onKeyReleased(keyCode, event);
		return;
	}
	if (_editorUI) _editorUI->keyDown(keyCode, false);
}

// a solid: +0x98c alone, the player keeps moving until postUpdate reads it (no +0x334a)
void LevelEditorLayer::playerCrashed(PlayerObject* player, GameObject* object)
{
	if (GameManager::getInstance()->getGameVariable("0009")) return;   // gv 0009 "Ignore Damage" (+0x8a2)
	if (_inPlaybackMode && !_deadPlayer) _deadPlayer = player ? player : _player1;
}

// LevelEditorLayer::playerTookDamage (0x4008b0): the player marked; postUpdate (0x4008c0) ends the playtest the same frame
void LevelEditorLayer::destroyPlayer(PlayerObject* player, GameObject* object)
{
	if (GameManager::getInstance()->getGameVariable("0009")) return;   // gv 0009 "Ignore Damage" (+0x8a2)
	if (!_inPlaybackMode || _deadPlayer) return;
	_deadPlayer = player ? player : _player1;
	_deadPlayer->setIsDead(true);
}

void LevelEditorLayer::resetLevel()
{
	PlayLayer::resetLevel();
	if (!_inPlaybackMode) ax::AudioEngine::stopAll();
}

// LevelEditorLayer::postUpdate (0x4008c0): a dead player ends the playtest; else player 1 joins the path every 1/30 s
void LevelEditorLayer::postUpdate(float dt)
{
	if (!_inPlaybackMode) return;
	if (_isDualMode && !_pathWasDual) _player2NewRun = true;
	_pathWasDual = _isDualMode;
	_trailTimer += dt;
	if (_deadPlayer)
	{
		if (LevelEditorLayer* ed = _playtestEditor)
		{
			_deathPoint = _deadPlayer->getPosition();
			_hasDeathPoint = true;
			ed->onStopPlaytest();
			// the editor is the instance again, so the effect goes into the layer that stays
			_deadPlayer->playerDestroyed(false);
			if (ed->_editorUI) ed->_editorUI->playtestStopped();
		}
		return;
	}
	if (_trailTimer < 0.033333335f || !_player1) return;
	_trailTimer = 0.f;
	_playerPoints.push_back(_player1->getPosition());
	if (_isDualMode && _player2)
	{
		if (_player2NewRun || _player2Points.empty()) _player2Points.emplace_back();
		_player2Points.back().push_back(_player2->getPosition());
		_player2NewRun = false;
	}
}

// LevelEditorLayer::updateDebugDraw (0x406bd0): the player path (unless gv 0152), green / cyan 0.5-wide segments
void LevelEditorLayer::updateVisibility(float dt)
{
	PlayLayer::updateVisibility(dt);
	// updateEditorMode 0x3fa010: without preview mode (+0x3a69, gv 0036) the background and the ground are (166, 166, 166), the line 225
	if (!_inPlaybackMode && !GameManager::getInstance()->getGameVariable("0036"))
	{
		const ax::Color32 grey(166, 166, 166, 255), line(225, 225, 225, 255);
		if (m_pBG) m_pBG->setColor(grey);
		for (GroundLayer* g : {_bottomGround, _ceiling})
			if (g)
			{
				g->updateGroundColors(grey, grey);
				g->updateLine(line, 255, false);
			}
	}
	// the objects loaded with the level: their labels and the hide test (the first frame)
	if (!_labelsDone)
	{
		_labelsDone = true;
		for (EdObj* e : _objects) updateObjectLabel(*e);
		updateHiddenObjects();
	}
	updateTextLabels();   // (the editing frame has no updateFrame: text objects draw through their label here)
	updateEditorDebugDraw();
	// (postUpdate 0x4008c0: at the player's death the cross moves to the player and is shown; onPlaytest hides it)
	if (_deathCross)
	{
		_deathCross->setVisible(_hasDeathPoint && !_inPlaybackMode);
		if (_hasDeathPoint) _deathCross->setPosition(_deathPoint);
	}
}

// --- playtest ----------------------------------------------------------------------------------------------------------
// LevelEditorLayer::onPlaytest (0x3fe7e0): the game runs in a layer of its own under the EditorUI
void LevelEditorLayer::onPlaytest()
{
	if (_inPlaybackMode || _playbackMode != 0) return;
	ax::AudioEngine::stopAll();
	_hasDeathPoint = false;
	if (_deathCross) _deathCross->setVisible(false);
	auto layer = LevelEditorLayer::createPlaytest(_level, this);
	if (!layer) return;
	layer->retain();
	_playLayer = layer;
	getParent()->addChild(layer, -1);   // (under this layer, which now draws only the EditorUI)
	if (_smoothFix) ax::g_axSmoothFix = true;      // 0x3fe9db: resetSmoothFixCounter, director +0xb2 = 1
	ax::Node::pause();
	_playbackMode = 1;
	ax::Director::getInstance()->getScheduler()->setTimeScale(_timeSpeed);
}

// (the UI keeps PlayLayer::visit's camera undo; hit tests walk the parents, so this frozen layer's transform must apply)
void LevelEditorLayer::visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags)
{
	if (_playLayer)
	{
		if (_editorUI) _editorUI->visit(renderer, parentTransform * getNodeToParentTransform(), parentFlags | FLAGS_TRANSFORM_DIRTY);
		return;
	}
	PlayLayer::visit(renderer, parentTransform, parentFlags);
}

// 0x3ffb00: +0x89c = 2, players and audio stopped, time warp 1 (+0x3a20 kept, +0x3a24 the zoom)
void LevelEditorLayer::onPausePlaytest()
{
	LevelEditorLayer* p = _playLayer;
	if (!p || _playbackMode != 1) return;
	if (_smoothFix) ax::g_axSmoothFix = false;     // 0x3ffc18
	_playbackMode = 2;
	p->_playtestPaused = true;
	p->_resumeCamPos = p->m_obCamPos;
	p->_resumeZoom = p->_cf[82];
	p->_camWorld = p->m_obCamPos;
	p->_camZoom = p->cameraZoom();
	if (p->_player1) p->_player1->ax::Node::pause();
	if (p->_player2) p->_player2->ax::Node::pause();
	p->_resumeWarp = p->_appliedWarp;
	p->applyTimeWarp(1.f);
	ax::AudioEngine::pauseAll();
	mapPlaytestObjects();
}

// a paused playtest is edited: each object here is paired with its twin in the game layer (uniqueID order, without the
// +0x51f ones); _pausedEditing stays off if the lists do not line up
void LevelEditorLayer::mapPlaytestObjects()
{
	if (_pausedEditing || !_playLayer) return;
	std::vector<EdObj*> mine;
	for (EdObj* o : _objects)
		if (!o->gd->f<bool>(0x51f)) mine.push_back(o);
	std::stable_sort(mine.begin(), mine.end(), [](EdObj* a, EdObj* b) { return a->uniqueID() < b->uniqueID(); });
	const std::vector<EdObj*>& theirs = _playLayer->_objects;
	if (mine.size() != theirs.size()) return;
	for (size_t i = 0; i < mine.size(); i++)
		if (mine[i]->id() != theirs[i]->id()) return;
	for (size_t i = 0; i < mine.size(); i++) mine[i]->twin = theirs[i];
	_pausedEditing = true;
}

// the twin rebuilt from this object's string (a rotation, scale, flip or key change)
void LevelEditorLayer::syncTwin(EdObj* obj)
{
	if (!_playLayer || !obj || !obj->twin) return;
	int layerToken = 0;
	syncParentString(obj);
	auto gd = gdobj::objectFromString(gdobj::saveString(*obj->gd, true), &layerToken);
	if (!gd) return;
	gd->f<int>(0x39c) = obj->twin->uniqueID();
	gd->f<int>(0x34) = obj->twin->uniqueID();
	obj->twin->gd = std::move(gd);
	_playLayer->refreshObjectNodes(obj->twin);
}

// an object made while paused: its twin too
void LevelEditorLayer::makeTwin(EdObj* obj)
{
	if (_pausedEditing && _playLayer && obj && !obj->twin) obj->twin = _playLayer->addObjectFromString(gdobj::saveString(*obj->gd, true));
}

// 0x3ffcb0: time warp and zoom back, +0x89c = 1, player 1 resumed and player 2 paused (as the exe has it), the audio
void LevelEditorLayer::onResumePlaytest()
{
	LevelEditorLayer* p = _playLayer;
	if (!p || _playbackMode != 2) return;
	if (_smoothFix) ax::g_axSmoothFix = true;      // 0x3ffdd9
	p->applyTimeWarp(p->_resumeWarp);
	_playbackMode = 1;
	p->_playtestPaused = false;
	p->m_obCamPos = p->_resumeCamPos;
	p->_cf[82] = p->_resumeZoom;
	if (p->_player1) p->_player1->ax::Node::resume();
	if (p->_player2) p->_player2->ax::Node::pause();
	ax::AudioEngine::resumeAll();
}

void LevelEditorLayer::clearTwins()
{
	for (auto& [handle, e] : _edObjects) e->twin = nullptr;
	_pausedEditing = false;
}

// LevelEditorLayer::onStopPlaytest (0x3ffeb0): the game layer stays where the playtest left it; path and cross stay
void LevelEditorLayer::onStopPlaytest()
{
	if (_inPlaybackMode)
	{
		if (_playtestEditor) _playtestEditor->onStopPlaytest();
		return;
	}
	LevelEditorLayer* p = _playLayer;
	if (!p) return;
	if (_smoothFix) ax::g_axSmoothFix = false;     // 0x40016e
	ax::Director::getInstance()->getScheduler()->setTimeScale(1.f);
	_playerPoints = p->_playerPoints;
	_player2Points = p->_player2Points;
	_hasDeathPoint = p->_hasDeathPoint;
	_deathPoint = p->_deathPoint;
	// (the game layer's node position lags the camera until the frame's updateCamera)
	const float zoom = p->cameraZoom();
	const ax::Vec2 pos = -p->m_obCamPos * zoom;
	clearTwins();
	ax::AudioEngine::stopAll();
	p->unscheduleUpdate();
	p->setVisible(false);
	_playLayer = nullptr;
	_playbackMode = 0;
	ax::Node::resume();
	setInstance();
	_camZoom = zoom;
	setGameLayerPosition(pos);
	// (the layer may be stopping from inside its own update: it goes next frame)
	scheduleOnce([p](float) {
		p->removeFromParent();
		p->release();
	}, 0.f, "odRemovePlaytest");
}

// --- objects -----------------------------------------------------------------------------------------------------------
int EditorObjectEntry::uniqueID() const { return gd->f<int>(0x39c); }
int EditorObjectEntry::id() const { return gd->id(); }
int EditorObjectEntry::objectType() const { return gd->f<int>(0x3a0); }
ax::Vec2 EditorObjectEntry::getPosition() const { return ax::Vec2(gd->f<float>(0x4c), gd->f<float>(0x50)); }
float EditorObjectEntry::getRotation() const { return gd->f<float>(0x38); }
float EditorObjectEntry::getRotationX() const { return gd->f<float>(0x38); }
float EditorObjectEntry::getRotationY() const { return gd->f<float>(0x3c); }
bool EditorObjectEntry::isFlipX() const { return gd->f<bool>(0x2c9); }
bool EditorObjectEntry::isFlipY() const { return gd->f<bool>(0x2ca); }
float EditorObjectEntry::getRScaleX() const { return gd->f<float>(0x488); }
float EditorObjectEntry::getRScaleY() const { return gd->f<float>(0x48c); }
bool EditorObjectEntry::isSelected() const { return gd->f<bool>(0x475); }

// GameObjectCopy::create (0x409e20)
EditorObjectCopy EditorObjectCopy::create(EdObj* obj)
{
	EditorObjectCopy c;
	c.obj = obj;
	if (!obj) return c;
	c.position = obj->getPosition();
	c.rotationX = obj->getRotationX();
	c.rotationY = obj->getRotationY();
	c.flipX = obj->isFlipX();
	c.flipY = obj->isFlipY();
	c.scaleX = obj->gd->f<float>(0x488);
	c.scaleY = obj->gd->f<float>(0x48c);
	return c;
}

int LevelEditorLayer::rnd1000() { return (int)(((float)GameToolbox::crand() / 32767.f) * 1000.f); }

// a new GameObject: the next uniqueID (GameObject's global counter)
EdObj* LevelEditorLayer::addEntry(std::unique_ptr<gdobj::GDObj> gd)
{
	auto e = std::make_unique<EditorObjectEntry>();
	e->handle = _nextHandle++;
	gd->f<int>(0x39c) = _nextUID;
	gd->f<int>(0x34) = _nextUID;
	_nextUID++;
	gd->f<int>(0x278) = -1;   // (in no section yet)
	e->gd = std::move(gd);
	EdObj* p = e.get();
	_edObjects[p->handle] = std::move(e);
	return p;
}

EdObj* LevelEditorLayer::entryForNode(GameObject* node) const
{
	auto it = _nodeEntry.find(node);
	return it == _nodeEntry.end() ? nullptr : it->second;
}

std::string LevelEditorLayer::objectSaveString(EdObj* obj)
{
	if (!obj) return std::string();
	syncParentString(obj);
	return gdobj::saveString(*obj->gd, true);
}

// the per-object part of PlayLayer's setup (setupHasCompleted's object loop): its section, blending, a first update
void LevelEditorLayer::finishEditorNode(GameObject* o)
{
	fileInSection(o);
	// TriggerControlGameObject::updateTriggerControlFrame 0x664340: Stop's icon follows its mode (+0x760)
	if (o->getID() == 0x650)
		if (EdObj* e = entryForNode(o))
		{
			const int mode = e->gd->f<int>(0x760);
			if (mode == 1) o->setSpriteFrame("edit_ePauseBtn_001.png");
			else if (mode == 2) o->setSpriteFrame("edit_eResumeBtn_001.png");
		}
	if (_colorChannels.contains(o->_mainColorChannel) && _colorChannels[o->_mainColorChannel]._blending)
		o->setBlendFunc(ax::BlendFunc::ADDITIVE);
	if (_colorChannels.contains(o->_secColorChannel) && _colorChannels[o->_secColorChannel]._blending)
		for (auto s : o->_childSprites) s->setBlendFunc(ax::BlendFunc::ADDITIVE);
	o->setCascadeOpacityEnabled(false);
	o->update();
	if (o->getID() == 914 || o->getID() == 1615) _textObjects.push_back(o);
	wakeObject(o);
}

void LevelEditorLayer::buildObjectNodes(EditorObjectEntry& e)
{
	const std::string s = gdobj::saveString(*e.gd, true);
	const size_t first = _pObjects.size();
	int coins = 0;
	GameObject* o = loadObjectString(s, false, coins);
	if (!o) return;
	for (size_t n = first; n < _pObjects.size(); n++)
	{
		GameObject* node = _pObjects[n];
		if (!node) continue;
		node->setStartPosition(node->getPosition());
		finishEditorNode(node);
		e.nodes.push_back(node);
		_nodeEntry[node] = &e;
	}
	if (GameObject* m = e.main())
	{
		m->_edSelected = e.isSelected();
		m->_edSelectColor = e.selectColor;
	}
	// (GD's editor draws key 135 objects: the hide test is updateHiddenObjects)
	if (!_inPlaybackMode)
	{
		auto* gm = GameManager::getInstance();
		const bool hide = ((gm->getGameVariable("0121") && e.gd->f<bool>(0x516)) || (gm->getGameVariable("0209") && e.gd->f<bool>(0x4f3))) && !e.isSelected();
		for (GameObject* n : e.nodes)
		{
			n->_isHide = hide;
			n->setVisible(!hide);
		}
	}
	updateObjectLabel(e);
}

std::string specialColorName(int channel);   // ColorSetupPopups

// LevelEditorLayer::updateObjectLabel (0x3f4650): bigFont number at (w / 2, h / 2 + -5 or 0), z 1, scale 0.5,
// limitLabelWidth(30, 0.5, 0); here a label node in the flat object layer, placed from the object
void LevelEditorLayer::updateObjectLabel(EditorObjectEntry& e)
{
	gdobj::GDObj& g = *e.gd;
	const int id = g.id();
	static const std::set<int> ids = {1049, 899, 901, 1006, 1007, 1268, 1346, 1347, 1585, 1811, 1595, 1611, 1616, 1812, 1814, 1815, 1816, 1817, 1912,
									  2062, 2067, 3016, 3033, 3609, 3640, 3660};
	if (!ids.count(id)) return;
	const int target = g.f<int>(0x5c8);
	int v = target;
	float yOff = -5.f;
	if (id == 899) v = g.f<int>(0x408);
	else if (id == 0x713 || id == 0x719) v = g.f<int>(0x6a0);
	else if (id == 0x718)
	{
		v = g.f<int>(0x6a0);
		yOff = 0.f;
	}
	std::string text;
	if (id == 0x718) text = fmt::format("{}", g.f<int>(0x6a0)) + (g.f<bool>(0x69d) ? "." : "");
	else if (id == 0xe38)
	{
		text = fmt::format("{}\n{}", target, g.f<int>(0x5cc));
		yOff = 0.f;
	}
	else if (id == 0x778) text = fmt::format("{}/{}", target, g.f<int>(0x5cc));
	else if (v < 1000 || (id != 899 && (id != 0x3ee || g.f<int>(0x658) != 0))) text = fmt::format("{}", v);
	else text = specialColorName(v);
	if (!e.label)
	{
		e.label = ax::Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
		e.label->setScale(0.5f);
		_objectLayer->addChild(e.label, 9000);
	}
	else
		e.label->setString(text);
	e.labelOffsetY = yOff;
	const float w = e.label->getContentSize().width;
	e.label->setScale(w > 0.f ? std::min(0.5f, 30.f / w) : 0.5f);
	placeObjectLabel(e);
}

void LevelEditorLayer::placeObjectLabel(EditorObjectEntry& e)
{
	if (!e.label) return;
	const float a = -e.getRotation() * 0.0174532924f;
	const ax::Vec2 off(-e.labelOffsetY * std::sin(a), e.labelOffsetY * std::cos(a));
	e.label->setPosition(e.getPosition() + off);
	e.label->setRotation(e.getRotation());
}

void LevelEditorLayer::dropObjectNodes(EditorObjectEntry& e)
{
	if (e.label)
	{
		e.label->removeFromParent();
		e.label = nullptr;
	}
	for (GameObject* o : e.nodes)
	{
		if (!o) continue;
		o->_edSelected = false;
		deactivateObject(o);
		unfileFromSection(o);
		for (int g : o->_groups)
		{
			auto it = _groups.find(g);
			if (it != _groups.end())
			{
				auto& v = it->second._objects;
				v.erase(std::remove(v.begin(), v.end(), o), v.end());
			}
		}
		_textObjects.erase(std::remove(_textObjects.begin(), _textObjects.end(), o), _textObjects.end());
		if (o->coldc()._textLabel)   // (a rebuilt or deleted text object: its label lives beside it in the flat layer)
		{
			o->cold()._textLabel->removeFromParent();
			o->cold()._textLabel = nullptr;
		}
		_startPosObjects.erase(std::remove(_startPosObjects.begin(), _startPosObjects.end(), o), _startPosObjects.end());
		o->setVisible(false);
		_nodeEntry.erase(o);
		// (the node stays alive in _pObjects: the renderer's records may still point at it; it is in no section)
	}
	e.nodes.clear();
}

void LevelEditorLayer::deactivateEditorObject(EdObj* obj)
{
	if (!obj) return;
	dropObjectNodes(*obj);
	if (_playLayer && obj->twin) _playLayer->deactivateEditorObject(obj->twin);
}

void LevelEditorLayer::reactivateEditorObject(EdObj* obj)
{
	if (!obj) return;
	if (obj->nodes.empty()) buildObjectNodes(*obj);
	if (_playLayer && obj->twin) _playLayer->reactivateEditorObject(obj->twin);
}

void LevelEditorLayer::refreshObjectNodes(EdObj* obj)
{
	if (!obj || !obj->live) return;
	dropObjectNodes(*obj);
	buildObjectNodes(*obj);
	syncTwin(obj);
}

// GameObject::setPosition (0x294d10): the node position; the drawn nodes follow (their own sections)
void LevelEditorLayer::setObjectPosition(EdObj* obj, ax::Vec2 pos)
{
	if (!obj) return;
	const ax::Vec2 delta = pos - obj->getPosition();
	if (_playLayer && obj->twin) _playLayer->setObjectPosition(obj->twin, obj->twin->getPosition() + delta);
	gdobj::setPosition(*obj->gd, pos.x, pos.y);
	placeObjectLabel(*obj);
	for (GameObject* n : obj->nodes)
	{
		const ax::Vec2 p = n->getPosition() + delta;
		n->setPosition(p);
		n->setStartPosition(p);
		const int section = std::max(0, sectionForPos(n->gdSectionX()) - 1);
		if (section != n->_section) refileSection(n, section);
		wakeObject(n);
	}
}

// GameObject::updateObjectEditorColor (0x29e1f0): the drawn object back to its channels' colours
void LevelEditorLayer::updateObjectEditorColor(EdObj* obj)
{
	if (!obj) return;
	if (GameObject* m = obj->main())
	{
		m->_edSelected = obj->isSelected();
		m->_edSelectColor = obj->selectColor;
		wakeObject(m);
	}
	if (_playLayer && obj->twin)
	{
		obj->twin->gd->f<bool>(0x475) = obj->isSelected();
		obj->twin->selectColor = obj->selectColor;
		_playLayer->updateObjectEditorColor(obj->twin);
	}
}

// GameObject::selectObject(ccColor3B) (vtable +0x560, 0x29dda0): a select colour of exactly (0, 255, 0) within 20 of the
// unselected object's colour becomes (150, 255, 0); the colour sprite gets c x 0.8, truncated
void LevelEditorLayer::selectObjectColor(EdObj* obj, ax::Color32 c)
{
	if (!obj) return;
	if (!obj->isSelected())
	{
		GameObject* m = obj->main();
		const ax::Color32 cur = m ? m->getColor() : ax::Color32(255, 255, 255, 255);   // (+0x140 getColor)
		if (std::abs((int)cur.r - (int)c.r) < 20 && std::abs((int)cur.g - (int)c.g) < 20 && std::abs((int)cur.b - (int)c.b) < 20 &&
			c.r == 0 && c.g == 255 && c.b == 0)
			c = ax::Color32(150, 255, 0, 255);
	}
	obj->gd->f<bool>(0x475) = true;
	obj->selectColor = c;
	updateObjectEditorColor(obj);
}

// Section grid. GJBaseGameLayer::addToSection (vtable +0x4a8, 0x32f280): x = (int)(m_positionX * +0x37a0), y likewise with +0x37a4
// (0 for positions <= 0); +0x270 the index, +0x278 / +0x27c the section
void LevelEditorLayer::addToSection(EdObj* obj)
{
	gdobj::GDObj& g = *obj->gd;
	const double px = g.f<double>(0x3b8), py = g.f<double>(0x3c0);
	double sx = 0.0, sy = 0.0;
	if (0.0 < px) sx = px < 10000000.0 ? (double)_sectionFactorX * px : (double)(_sectionFactorX * 1e7f);
	if (0.0 < py) sy = py < 10000000.0 ? (double)_sectionFactorY * py : (double)(_sectionFactorY * 1e7f);
	const int ix = (int)sx;
	const int iy = (int)(unsigned)sy;
	if ((int)_edSections.size() <= ix) _edSections.resize(ix + 1);
	auto& column = _edSections[ix];
	if ((int)column.size() <= iy) column.resize(iy + 1);
	auto& bucket = column[iy];
	g.f<int>(0x270) = (int)bucket.size();
	bucket.push_back(obj);
	g.f<int>(0x278) = ix;
	g.f<int>(0x27c) = iy;
}

// removeObjectFromSection: the section's last object takes this one's slot (+0x278 left as it was, like GD)
void LevelEditorLayer::removeObjectFromSection(EdObj* obj)
{
	gdobj::GDObj& g = *obj->gd;
	const int ix = g.f<int>(0x278), iy = g.f<int>(0x27c);
	if (ix < 0 || ix >= (int)_edSections.size() || iy < 0 || iy >= (int)_edSections[ix].size()) return;
	auto& bucket = _edSections[ix][iy];
	int idx = g.f<int>(0x270);
	if (idx < 0 || idx >= (int)bucket.size() || bucket[idx] != obj)
	{
		// (GD would overwrite whatever sits at the stale index; OpenDash looks the object up instead)
		auto it = std::find(bucket.begin(), bucket.end(), obj);
		if (it == bucket.end()) return;
		idx = (int)(it - bucket.begin());
	}
	bucket[idx] = bucket.back();
	bucket[idx]->gd->f<int>(0x270) = idx;
	bucket.pop_back();
}

// LevelEditorLayer::updateObjectSection (0x3fe460): a new section -> out of the old one, into the new one
void LevelEditorLayer::updateObjectSection(EdObj* obj)
{
	gdobj::GDObj& g = *obj->gd;
	if (g.f<int>(0x278) < 0) return;
	const double px = g.f<double>(0x3b8), py = g.f<double>(0x3c0);
	double sx = 0.0, sy = 0.0;
	if (0.0 < px) sx = px < 10000000.0 ? (double)_sectionFactorX * px : (double)(_sectionFactorX * 1e7f);
	if (0.0 < py) sy = py < 10000000.0 ? (double)_sectionFactorY * py : (double)(_sectionFactorY * 1e7f);
	if ((int)sx != g.f<int>(0x278) || (int)sy != g.f<int>(0x27c))
	{
		removeObjectFromSection(obj);
		addToSection(obj);
	}
}

// addSpecial (0x3f4b80), the ported parts: object count (unless +0x4f2), user-coin count, m_objects (+0xdd0) appended
void LevelEditorLayer::addSpecial(EdObj* obj)
{
	gdobj::GDObj& g = *obj->gd;
	if (!g.f<bool>(0x4f2))
	{
		const int count = (_objectCountA - _objectCountB) + 1;
		const int r = rnd1000();
		_objectCountB = r;
		_objectCountA = r + count;
	}
	if (obj->id() == 1329)
	{
		const int count = (_coinCountA - _coinCountB) + 1;
		const int r = rnd1000();
		_coinCountB = r;
		_coinCountA = r + count;
	}
	_objects.push_back(obj);
	obj->live = true;
	reactivateEditorObject(obj);
	restoreGroupParents(obj);   // (FUN_14032c9d0)
	fileGridObject(obj, true);
	// the lists of addSpecial's id switch that the debug draw / preview read
	const int id = obj->id();
	if (id == 0x811)
	{
		updatePreviewParticle(obj);
		_particleObjects.push_back(obj);
	}
	else if (id == 0xbd8)
	{
		_keyframeObjects.push_back(obj);
		addKeyframe(obj);
	}
	else if (id == 0x7e0)
		_cameraGuides.push_back(obj);
	// a level's linked objects (key 108): their group, the counter past it; a re-added object gets back the group removeSpecial noted (+0x37b0)
	gdobj::GDObj& go = *obj->gd;
	if (go.f<int>(0x370) == 0)
	{
		auto it = _stickyRemoved.find(go.f<int>(0x39c));
		if (it != _stickyRemoved.end())
		{
			auto sg = _stickyGroups.find(it->second);
			if (sg != _stickyGroups.end())
			{
				sg->second.push_back(obj);
				go.f<int>(0x370) = it->second;
				_stickyRemoved.erase(it);
			}
		}
	}
	else
	{
		_stickyGroups[go.f<int>(0x370)].push_back(obj);
		if (_stickyCounter < go.f<int>(0x370)) _stickyCounter = go.f<int>(0x370);
	}
}

// GJBaseGameLayer::groupStickyObjects (0x32d310): the first object's group (a second group ungroups them all), else a new
// one; 747 / 749 stay out
void LevelEditorLayer::groupStickyObjects(const std::vector<EdObj*>& objs)
{
	int group = 0;
	for (EdObj* o : objs)
	{
		const int g = o->gd->f<int>(0x370);
		if (group == 0) group = g;
		else if (0 < g && g != group) ungroupStickyObjects(objs);
	}
	if (group == 0) group = ++_stickyCounter;
	std::vector<EdObj*> list;
	for (EdObj* o : objs)
		if (((unsigned)(o->id() - 0x2eb) & 0xfffffffdu) != 0)
		{
			o->gd->f<int>(0x370) = group;
			list.push_back(o);
		}
	_stickyGroups[group] = list;
}

// 0x32d430
void LevelEditorLayer::ungroupStickyObjects(const std::vector<EdObj*>& objs)
{
	for (EdObj* o : objs)
	{
		auto it = _stickyGroups.find(o->gd->f<int>(0x370));
		if (it != _stickyGroups.end())
		{
			auto& v = it->second;
			v.erase(std::remove(v.begin(), v.end(), o), v.end());
			if (v.empty()) _stickyGroups.erase(it);
		}
		o->gd->f<int>(0x370) = 0;
	}
}

// addKeyframe (0x401340): the current keyframe group (+0x3cbc) when set, at its index in the group (else the end)
void LevelEditorLayer::addKeyframe(EdObj* obj)
{
	gdobj::GDObj& g = *obj->gd;
	if (0 < _currentKeyframeGroup) g.f<int>(0x750) = _currentKeyframeGroup;
	g.f<bool>(0x769) = true;
	auto& keys = _keyframeGroups[g.f<int>(0x750)];
	const size_t i = (size_t)g.f<int>(0x754);
	if (i < keys.size()) keys.insert(keys.begin() + (long long)i, obj);
	else keys.push_back(obj);
	updateKeyframeOrder(g.f<int>(0x750));
}

// GJBaseGameLayer::updateKeyframeOrder: each key's index = its place
void LevelEditorLayer::updateKeyframeOrder(int group)
{
	auto it = _keyframeGroups.find(group);
	if (it == _keyframeGroups.end()) return;
	int i = 0;
	for (EdObj* k : it->second) k->gd->f<int>(0x754) = i++;
}

// the lists DrawGridLayer reads: +0x4ec effect lines (+0x240), the guide ids (+0x248, tryUpdateSpeedObject 0x3f5820), +0x4ef
// durations (+0x3960), id 3642 audio lines (+0x1b0)
void LevelEditorLayer::fileGridObject(EdObj* obj, bool add)
{
	gdobj::GDObj& g = *obj->gd;
	const int id = g.id();
	auto file = [&](std::vector<EdObj*>& list) {
		auto it = std::find(list.begin(), list.end(), obj);
		if (add && it == list.end()) list.push_back(obj);
		else if (!add && it != list.end()) list.erase(it);
	};
	if (g.f<bool>(0x4ec)) { file(_gridEffects); _sortEffects = true; }
	if (id == 0x294 || id == 0xd || id == 0x2f || id == 0x6f || id == 0x533 || id == 0x78d) file(_gridGuides);
	if (g.f<bool>(0x4ef)) file(_gridDurations);
	if (id == 0xe3a) file(_gridAudioLines);
	if (g.f<int>(0x4e8) == 1) _updateTimeMarkers = true;
}

// removeSpecial (0x3f5290), the same parts: the counts, out of m_objects
void LevelEditorLayer::removeSpecial(EdObj* obj)
{
	fileGridObject(obj, false);
	storeGroupParents(obj);   // (FUN_14032c6a0)
	if (_playbackObject == obj) _playbackObject = nullptr;   // (+0x3ca0)
	gdobj::GDObj& g = *obj->gd;
	if (!g.f<bool>(0x4f2))
	{
		const int count = (_objectCountA - _objectCountB) - 1;
		const int r = rnd1000();
		_objectCountB = r;
		_objectCountA = r + count;
	}
	if (obj->id() == 1329)
	{
		const int count = (_coinCountA - _coinCountB) - 1;
		const int r = rnd1000();
		_coinCountB = r;
		_coinCountA = r + count;
	}
	const int id = obj->id();
	auto drop = [&](std::vector<EdObj*>& v) { v.erase(std::remove(v.begin(), v.end(), obj), v.end()); };
	if (id == 0x811) drop(_particleObjects);
	else if (id == 0x7e0) drop(_cameraGuides);
	else if (id == 0xbd8)
	{
		auto it = _keyframeGroups.find(g.f<int>(0x750));
		if (it != _keyframeGroups.end())
		{
			drop(it->second);
			updateKeyframeOrder(g.f<int>(0x750));
		}
		drop(_keyframeObjects);
	}
	_objects.erase(std::remove(_objects.begin(), _objects.end(), obj), _objects.end());
	obj->live = false;
	if (g.f<int>(0x370) != 0)
	{
		auto it = _stickyGroups.find(g.f<int>(0x370));
		if (it != _stickyGroups.end()) drop(it->second);
		_stickyRemoved[g.f<int>(0x39c)] = g.f<int>(0x370);
		g.f<int>(0x370) = 0;
	}
	if (_traceIn == obj) _traceIn = nullptr;
	if (_traceOut == obj) _traceOut = nullptr;
}

EdObj* LevelEditorLayer::createObject(int id, ax::Vec2 pos, bool noUndo)
{
	auto gd = gdobj::createObject(id, pos.x, pos.y, _currentLayer);
	if (!gd) return nullptr;
	if (!noUndo) _objectsCreated++;
	EdObj* obj = addEntry(std::move(gd));
	addToSection(obj);
	addSpecial(obj);
	if (!noUndo) pushUndo(makeUndoWithObject(obj, EditorUndoCommand::New));
	makeTwin(obj);
	return obj;
}

EdObj* LevelEditorLayer::addObjectFromString(const std::string& str)
{
	int layerToken = 0;
	auto gd = gdobj::objectFromString(str, &layerToken);
	if (!gd || gd->id() == 0x8e || (gd->id() == 0x531 && 2 < coinCount())) return nullptr;   // (as createObjectsFromString)
	EdObj* obj = addEntry(std::move(gd));
	addToSection(obj);
	addSpecial(obj);
	loadGroupParents(obj);
	makeTwin(obj);
	return obj;
}

void LevelEditorLayer::removeObject(EdObj* obj, bool noUndo)
{
	if (!obj) return;
	if (!noUndo)
	{
		_objectsDeleted++;
		pushUndo(makeUndoWithObject(obj, EditorUndoCommand::Delete));
	}
	deactivateEditorObject(obj);
	removeObjectFromSection(obj);
	removeSpecial(obj);
}

float LevelEditorLayer::getLastObjectX()
{
	float x = 0.f;
	for (EdObj* o : _objects) x = std::max(x, o->gd->f<float>(0x4c));
	return x;
}

// --- hit tests ---------------------------------------------------------------------------------------------------------
bool LevelEditorLayer::isObjectOnLayer(EdObj* obj, bool checkLocked) const
{
	const gdobj::GDObj& g = *obj->gd;
	const int l1 = g.f<short>(0x4ba);
	const int l2 = g.f<short>(0x4bc) == 0 ? -1 : g.f<short>(0x4bc);
	const bool on = _currentLayer == -1 || _currentLayer == l1 || _currentLayer == l2;
	if (!checkLocked) return on;
	int c1 = l1 < 9999 ? l1 : 9999;
	if (c1 < 0) c1 = 0;
	int c2 = l2 < 9999 ? l2 : 9999;
	if (c2 < -1) c2 = -1;
	return on && !_lockedLayers[c1] && (c2 == -1 || !_lockedLayers[c2]);
}

namespace
{
	// GameToolbox::getRelativeOffset (0x6e8b0): object frame -> level: x / y swapped at +-90 / +-270, negated per flips
	ax::Vec2 relativeOffset(const EdObj* obj, ax::Vec2 p)
	{
		if (p.x == 0.f && p.y == 0.f) return p;
		const bool fy = obj->isFlipY(), fx = obj->isFlipX();
		float r = obj->getRotation();
		const float a = std::fabs(r);
		if (a == 90.f || a == 270.f) std::swap(p.x, p.y);
		if (0.f > r) r += 360.f;
		if (!fx)
		{
			if (!fy)
			{
				if (r == 90.f || r == 180.f) p.y *= -1.f;
				if (r == 180.f || r == 270.f) p.x *= -1.f;
			}
			else
			{
				if (r == 90.f || r == 180.f) p.x *= -1.f;
				if (r == 0.f || r == 90.f) p.y *= -1.f;
			}
		}
		else if (!fy)
		{
			if (r == 0.f || r == 270.f) p.x *= -1.f;
			if (r == 270.f || r == 180.f) p.y *= -1.f;
		}
		else
		{
			if (r == 0.f || r == 90.f) p.x *= -1.f;
			if (r == 0.f || r == 270.f) p.y *= -1.f;
		}
		return p;
	}

	// cocos2d-x 2.2 CCNode::nodeToParentTransform on a point of the object (anchor 0.5, scale = flipSign x m_scale)
	ax::Vec2 objectToLayer(const EdObj* obj, ax::Size contentSize, ax::Vec2 p)
	{
		const gdobj::GDObj& g = *obj->gd;
		const float scaleX = (obj->isFlipX() ? -1.f : 1.f) * g.f<float>(0x488);
		const float scaleY = (obj->isFlipY() ? -1.f : 1.f) * g.f<float>(0x48c);
		float cx = 1.f, sx = 0.f, cy = 1.f, sy = 0.f;
		const float rx = g.f<float>(0x38), ry = g.f<float>(0x3c);
		if (rx != 0.f || ry != 0.f)
		{
			const float radX = -AX_DEGREES_TO_RADIANS(rx), radY = -AX_DEGREES_TO_RADIANS(ry);
			cx = std::cos(radX);
			sx = std::sin(radX);
			cy = std::cos(radY);
			sy = std::sin(radY);
		}
		float x = g.f<float>(0x4c), y = g.f<float>(0x50);
		const ax::Vec2 anchor(contentSize.width * 0.5f, contentSize.height * 0.5f);
		if (!(anchor.x == 0.f && anchor.y == 0.f))
		{
			x += cy * -anchor.x * scaleX + -sx * -anchor.y * scaleY;
			y += sy * -anchor.x * scaleX + cx * -anchor.y * scaleY;
		}
		const float a = cy * scaleX, b = sy * scaleX, c = -sx * scaleY, d = cx * scaleY;
		return ax::Vec2(a * p.x + c * p.y + x, b * p.x + d * p.y + y);
	}

	// CCRect::intersectsRect (cocos2d-x 2.2: edges touching intersect)
	bool rectsIntersect(const ax::Rect& a, const ax::Rect& b)
	{
		return !(a.getMaxX() < b.getMinX() || b.getMaxX() < a.getMinX() || a.getMaxY() < b.getMinY() || b.getMaxY() < a.getMinY());
	}
}

// LevelEditorLayer::getObjectRect (0x3f1960); the sprite sizes are the drawn node's, the rest GD's object data
ax::Rect LevelEditorLayer::getObjectRect(EdObj* obj)
{
	_obbUsed = false;
	const gdobj::GDObj& g = *obj->gd;
	GameObject* n = obj->main();
	const ax::Size contentSize = n ? n->getContentSize() : ax::Size(0.f, 0.f);
	const ax::Size texSize = n ? n->gdTextureSize() : ax::Size(0.f, 0.f);
	const ax::Vec2 unflipped = n ? n->unflippedOffsetFromCenter() : ax::Vec2(0.f, 0.f);
	const bool hasColorSprite = g.f<uint64_t>(0x380) != 0;
	bool customChild = g.f<bool>(0x37e);
	const bool unk510 = g.f<bool>(0x510);
	ax::Size textSize(0.f, 0.f);
	if (g.id() == 0x392 && n && n->cold()._textLabel)
	{
		// TextGameObject::updateTextObject 0x2a4530: the node takes the label's size, +0x37e set
		textSize = n->cold()._textLabel->getContentSize();
		customChild = true;
	}
	ax::Size base, size;
	if (!g.f<bool>(0x4c5))
	{
		if (g.f<bool>(0x4c4))
			return n ? n->gdObjectRect() : ax::Rect(obj->getPosition(), ax::Size(0.f, 0.f));   // GameObject::getObjectRect
		if (!unk510 && (hasColorSprite || customChild || g.f<bool>(0x37f)))
		{
			base = g.id() == 0x392 ? textSize : contentSize;
			size = ax::Size(obj->getRScaleX() * base.width, obj->getRScaleY() * base.height);
		}
		else
		{
			base = texSize;
			size = ax::Size(obj->getRScaleX() * texSize.width, obj->getRScaleY() * texSize.height);
		}
	}
	else
	{
		base = ax::Size(g.f<float>(0x4c8), g.f<float>(0x4cc));
		size = ax::Size(obj->getRScaleX() * base.width, obj->getRScaleY() * base.height);
	}
	if (size.width <= 7.5f) size.width = 7.5f;
	if (size.height <= 7.5f) size.height = 7.5f;
	ax::Vec2 off(0.f, 0.f);
	const bool plainSprite = (!hasColorSprite && !customChild) || unk510;
	if (!g.f<bool>(0x4c5))
	{
		const float rot = obj->getRotation();
		if ((int)rot != ((int)rot / 90) * 90 && n)
		{
			// CCSprite +0x1bc m_obOffsetPosition (setTextureRect: the unflipped offset + (content - rect) / 2)
			if (plainSprite)
				off = unflipped + ax::Vec2((contentSize.width - texSize.width) * 0.5f, (contentSize.height - texSize.height) * 0.5f);
			const ax::Vec2 centre = objectToLayer(obj, contentSize, ax::Vec2(base.width * 0.5f + off.x, base.height * 0.5f + off.y));
			const float angle = -rot * 0.0174532924f;
			_objectOBB->calculateWithCenter(centre, size.width, size.height, angle);
			_obbUsed = true;
			return _objectOBB->getBoundingRect();
		}
		if (g.f<bool>(0x390)) std::swap(size.width, size.height);
	}
	if (plainSprite) off = relativeOffset(obj, unflipped);
	const ax::Vec2 p = obj->getPosition();
	return ax::Rect((off.x + p.x) - size.width * 0.5f, (off.y + p.y) - size.height * 0.5f, size.width, size.height);
}

template <class F>
void LevelEditorLayer::scanSections(ax::Vec2 pos, F&& f)
{
	float fx = 0.f, fy = 0.f;
	if (0.f < pos.x) fx = pos.x < 10000000.f ? _sectionFactorX * pos.x : _sectionFactorX * 10000000.f;
	if (0.f < pos.y) fy = _sectionFactorY * (10000000.f <= pos.y ? 10000000.f : pos.y);
	if (_edSections.empty()) return;
	const size_t lastX = _edSections.size() - 1;
	int x1 = (int)fx + 1;
	if (lastX <= (size_t)(long long)x1) x1 = (int)lastX;
	const int y0 = std::max(0, (int)fy - 1);
	const int yEnd = (int)fy + 1;
	for (int x = std::max(0, (int)fx - 1); x <= x1; x++)
	{
		auto& column = _edSections[x];
		int y1 = -1;
		if (!column.empty())
		{
			y1 = yEnd;
			if (column.size() - 1 <= (size_t)(long long)yEnd) y1 = (int)(column.size() - 1);
		}
		for (int y = y0; y <= y1; y++)
		{
			auto& bucket = column[y];
			const size_t count = bucket.size();
			for (size_t k = 0; k < count; k++)
				if (f(bucket[k])) return;
		}
	}
}

EdObj* LevelEditorLayer::objectAtPosition(ax::Vec2 pos)
{
	_probeOBB->calculateWithCenter(ax::Vec2(pos.x + 0.5f, pos.y + 0.5f), 1.f, 1.f, 0.f);
	EdObj* hit = nullptr;
	scanSections(pos, [&](EdObj* o) {
		if (!isObjectOnLayer(o, true)) return false;
		const ax::Rect r = getObjectRect(o);
		if (!_obbUsed)
		{
			if (r.containsPoint(pos)) { hit = o; return true; }
			return false;
		}
		if (_objectOBB->overlaps1Way(_probeOBB) && _probeOBB->overlaps1Way(_objectOBB)) { hit = o; return true; }
		return false;
	});
	return hit;
}

std::vector<EdObj*> LevelEditorLayer::objectsAtPosition(ax::Vec2 pos)
{
	_probeOBB->calculateWithCenter(ax::Vec2(pos.x + 0.5f, pos.y + 0.5f), 1.f, 1.f, 0.f);
	std::vector<EdObj*> out;
	scanSections(pos, [&](EdObj* o) {
		if (!isObjectOnLayer(o, true)) return false;
		const ax::Rect r = getObjectRect(o);
		if (!_obbUsed)
		{
			if (r.containsPoint(pos)) out.push_back(o);
		}
		else if (_objectOBB->overlaps1Way(_probeOBB) && _probeOBB->overlaps1Way(_objectOBB))
			out.push_back(o);
		return false;
	});
	return out;
}

std::vector<EdObj*> LevelEditorLayer::objectsInRect(ax::Rect rect, bool ignoreLayer)
{
	_probeOBB->calculateWithCenter(ax::Vec2(rect.origin.x + rect.size.width * 0.5f, rect.origin.y + rect.size.height * 0.5f),
								   rect.size.width, rect.size.height, 0.f);
	std::vector<EdObj*> out;
	auto sec = [](float v, float k) { return 0.f < v ? (v < 10000000.f ? k * v : k * 10000000.f) : 0.f; };
	float x0 = sec(rect.origin.x, _sectionFactorX);
	x0 = 0.f <= x0 - 1.f ? x0 - 1.f : 0.f;
	const float xr = sec(rect.origin.x + rect.size.width, _sectionFactorX);
	float x1 = (float)((long long)_edSections.size() - 1);
	if (xr + 1.f < x1) x1 = xr + 1.f;
	float y0 = sec(rect.origin.y, _sectionFactorY);
	y0 = 0.f <= y0 - 1.f ? y0 - 1.f : 0.f;
	const int yEnd = (int)(sec(rect.origin.y + rect.size.height, _sectionFactorY) + 1.f);
	if (_edSections.empty()) return out;
	for (int x = (int)x0; x <= (int)x1; x++)
	{
		auto& column = _edSections[x];
		int y1 = -1;
		if (!column.empty())
		{
			y1 = yEnd;
			if (column.size() - 1 <= (size_t)(long long)yEnd) y1 = (int)(column.size() - 1);
		}
		for (int y = (int)y0; y <= y1; y++)
		{
			auto& bucket = column[y];
			const size_t count = bucket.size();
			for (size_t k = 0; k < count; k++)
			{
				EdObj* o = bucket[k];
				if (!ignoreLayer && !isObjectOnLayer(o, true)) continue;
				const ax::Rect r = getObjectRect(o);
				if (!_obbUsed)
				{
					if (!rectsIntersect(rect, r)) continue;
				}
				else if (!_objectOBB->overlaps1Way(_probeOBB) || !_probeOBB->overlaps1Way(_objectOBB))
					continue;
				out.push_back(o);
			}
		}
	}
	return out;
}

// typeExistsAtPosition (0x3f0bf0): same layer, id, rotation and flips, its scaled texture rect holds `pos` and
// position / 30 equals pos / 30
bool LevelEditorLayer::typeExistsAtPosition(int id, ax::Vec2 pos, bool flipX, bool flipY, float rotation)
{
	const float qx = pos.x / 30.f, qy = pos.y / 30.f;
	bool found = false;
	scanSections(pos, [&](EdObj* o) {
		if (!isObjectOnLayer(o, false) || o->id() != id || o->getRotation() != rotation || o->isFlipX() != flipX ||
			o->isFlipY() != flipY)
			return false;
		GameObject* n = o->main();
		const ax::Size t = n ? n->gdTextureSize() : ax::Size(0.f, 0.f);
		const ax::Size s(o->getRScaleX() * t.width, o->getRScaleY() * t.height);
		const ax::Vec2 p = o->getPosition();
		const ax::Rect r(p.x - s.width * 0.5f, p.y - s.height * 0.5f, s.width, s.height);
		if (r.containsPoint(pos) && qx == p.x / 30.f && qy == p.y / 30.f) { found = true; return true; }
		return false;
	});
	return found;
}

// --- undo --------------------------------------------------------------------------------------------------------------
EditorUndoPtr LevelEditorLayer::makeUndo(EditorUndoCommand cmd)
{
	auto u = std::make_shared<EditorUndoObject>();
	u->command = cmd;
	return u;
}

EditorUndoPtr LevelEditorLayer::makeUndoWithObject(EdObj* obj, EditorUndoCommand cmd)
{
	auto u = makeUndo(cmd);
	if (obj)
	{
		u->hasCopy = true;
		u->copy = EditorObjectCopy::create(obj);
	}
	return u;
}

EditorUndoPtr LevelEditorLayer::makeUndoWithArray(const std::vector<EdObj*>& objs, EditorUndoCommand cmd)
{
	auto u = makeUndo(cmd);
	u->hasArray = true;
	u->objects = objs;
	return u;
}

void LevelEditorLayer::pushUndo(EditorUndoPtr undo)
{
	if (!undo) return;
	_redoObjects.clear();
	const size_t max = _increaseMaxUndo ? 1000 : 200;
	if (_undoObjects.size() >= max) _undoObjects.erase(_undoObjects.begin());
	_undoObjects.push_back(std::move(undo));
}

// 0x3f3020 / 0x3f2fa0 (their editor statistics counters are not kept)
void LevelEditorLayer::undoLastAction() { handleAction(true, _undoObjects); }
void LevelEditorLayer::redoLastAction() { handleAction(false, _redoObjects); }

namespace
{
	// GameObjectCopy::resetObject (0x409f20): position, rotation (one call when x == y), flips, scales, updateStartValues
	void resetObjectFromCopy(const EditorObjectCopy& c)
	{
		gdobj::GDObj& g = *c.obj->gd;
		gdobj::setPosition(g, c.position.x, c.position.y);
		if (c.rotationX == c.rotationY)
			gdobj::setRotation(g, c.rotationX);
		else
		{
			gdobj::setRotationX(g, c.rotationX);
			gdobj::setRotationY(g, c.rotationY);
		}
		gdobj::setFlipX(g, c.flipX);
		gdobj::setFlipY(g, c.flipY);
		gdobj::setObjectScaleX(g, c.scaleX);
		gdobj::setObjectScaleY(g, c.scaleY);
		gdobj::updateStartValues(g);
	}
}

// LevelEditorLayer::handleAction (0x3f2580): the last UndoObject reversed / replayed, then moved to the other list; a
// chained one continues (redo while the replayed one has +0x50, undo while the NEXT one has it)
void LevelEditorLayer::handleAction(bool undo, std::vector<EditorUndoPtr>& list)
{
	if (list.empty()) return;
	EditorUndoPtr u = list.back();
	list.pop_back();
	const int cmd = (int)u->command;
	EditorUndoPtr pushed = u;
	EditorUI* ui = _editorUI;

	auto reAdd = [&](EdObj* o) {
		addToSection(o);
		addSpecial(o);
	};
	auto newUID = [&](EdObj* o) {
		o->gd->f<int>(0x39c) = _nextUID;
		o->gd->f<int>(0x34) = _nextUID;
		_nextUID++;
	};
	auto takeOut = [&](EdObj* o) {
		removeObjectFromSection(o);
		removeSpecial(o);
		o->gd->f<bool>(0x474) = o->gd->f<bool>(0x475);
		if (ui) ui->deselectObject(o);
		deactivateEditorObject(o);
	};
	auto addOne = [&]() {   // caseD_1
		EdObj* o = u->copy.obj;
		if (!u->hasCopy || !o) return;
		reAdd(o);
		if (o->gd->f<bool>(0x474) && ui) ui->selectObjects({o}, true);
		newUID(o);
	};
	auto removeOne = [&]() {   // caseD_2
		EdObj* o = u->copy.obj;
		if (!u->hasCopy || !o) return;
		takeOut(o);
	};
	auto removeMany = [&]() {   // caseD_3
		for (EdObj* o : u->objects) takeOut(o);
	};
	auto addMany = [&]() {   // caseD_4
		std::vector<EdObj*> sel;
		for (EdObj* o : u->objects)
		{
			reAdd(o);
			if (o->gd->f<bool>(0x474)) sel.push_back(o);
			newUID(o);
		}
		if (!sel.empty() && ui) ui->selectObjects(sel, true);
	};

	bool restoredTransform = false;
	auto commonCase = [&]() {
		if (cmd == 5)
		{
			if (!u->hasArray)
			{
				EdObj* o = u->copy.obj;
				pushed = makeUndoWithObject(u->hasCopy ? o : nullptr, EditorUndoCommand::Transform);
				if (u->hasCopy && o)
				{
					resetObjectFromCopy(u->copy);
					removeObjectFromSection(o);
					addToSection(o);
					refreshObjectNodes(o);
				}
			}
			else
			{
				std::vector<EditorObjectCopy> now;
				for (const EditorObjectCopy& c : u->copies)
				{
					now.push_back(EditorObjectCopy::create(c.obj));
					resetObjectFromCopy(c);
					removeObjectFromSection(c.obj);
					addToSection(c.obj);
					refreshObjectNodes(c.obj);
				}
				pushed = makeUndo(EditorUndoCommand::Transform);
				pushed->hasArray = true;
				pushed->copies = std::move(now);
			}
			pushed->chained = u->chained;
			if (u->transformState && ui && ui->transformControl() && ui->transformControl()->isVisible())
			{
				ui->restoreTransformUndo(*pushed, *u);
				restoredTransform = true;
			}
		}
		else if (cmd == 6)
		{
			std::vector<EdObj*> now = ui ? ui->getSelectedObjects() : std::vector<EdObj*>();
			if (ui)
			{
				ui->deselectAll();
				if (!u->objects.empty())
				{
					ui->selectObjects(u->objects, true);
					ui->_selectionChanged = true;   // +0x338
					ui->selectionChanged();         // 0x1b3b60
				}
			}
			u->objects = std::move(now);
			u->hasArray = true;
		}
	};

	if (!undo)
	{
		if (cmd == 1) removeOne();
		else if (cmd == 2) addOne();
		else if (cmd == 3) addMany();
		else if (cmd == 4) removeMany();
		else commonCase();
	}
	else
	{
		switch (cmd)
		{
		case 1: addOne(); break;
		case 2: removeOne(); break;
		case 3: removeMany(); break;
		case 4: addMany(); break;
		default: commonCase(); break;
		}
	}
	// (then, with the GJTransformControl shown - unless a Transform restored its state - EditorUI 0x2034c0 / 0x203340)
	if (!restoredTransform && ui && ui->transformControl() && ui->transformControl()->isVisible())
	{
		ui->hideTransformControl();
		ui->showTransformControl();
	}

	auto& other = undo ? _redoObjects : _undoObjects;
	const size_t max = _increaseMaxUndo ? 1000 : 200;
	if (other.size() >= max) other.erase(other.begin());
	other.push_back(pushed);
	if (!list.empty())
	{
		if (!undo)
		{
			if (u->chained) redoLastAction();
		}
		else if (list.back()->chained)
			undoLastAction();
	}
}

// --- save --------------------------------------------------------------------------------------------------------------
std::string LevelEditorLayer::getLevelString()
{
	// m_objects sorted by uniqueID (0x19f2e0); +0x3952 (High Detail, k72) = any written object (not +0x51f) with +0x4f3
	std::vector<EdObj*> live = _objects;
	std::sort(live.begin(), live.end(), [](EdObj* a, EdObj* b) { return a->uniqueID() < b->uniqueID(); });
	std::vector<gdobj::GDObj*> objs;
	objs.reserve(live.size());
	_hasHighDetail = false;
	for (EdObj* e : live)
	{
		syncParentString(e);
		objs.push_back(e->gd.get());
		if (!e->gd->f<bool>(0x51f) && !_hasHighDetail) _hasHighDetail = e->gd->f<bool>(0x4f3);
	}
	if (!_gdSettings) _gdSettings = std::make_unique<gdobj::GDLevelSettings>();
	return gdobj::levelString(*_gdSettings, objs);
}

// The 2.2091 save (0x3ff1f0): a changed string resets what the old one earned and bumps an uploaded level's version;
// then the compressed string, updateLevelInfo (0x3ff620), the editor time, LocalLevelManager's save
bool LevelEditorLayer::saveLevel()
{
	GJGameLevel* L = _level;
	if (!L) return false;
	const std::string str = getLevelString();
	if (str != _savedLevelString)
	{
		L->setCoderBool("k47", true);         // +0x35a
		L->_isVerified = false;               // +0x350 k14 (a SeedValue set to 0)
		L->_coinVerified[0] = L->_coinVerified[1] = L->_coinVerified[2] = false;   // unverifyCoins
		L->_bestTime = 0;                     // +0x588 k107
		L->_bestPoints = 0;                   // +0x5b8 k108
		L->setCoderBool("k123", false);       // +0x630
		L->setCoderBool("k124", false);       // +0x631
		if (L->_levelType == 2)
		{
			L->_normalPercent = 0.f;          // +0x3a4 k19
			L->_orbCompletion = 0;            // +0x3a8 k71
			L->_newNormalPercent2 = 0;        // +0x3b4 k90
			L->_practicePercent = 0.f;        // +0x3c0 k20
			L->setCoderInt("k85", 0);         // +0x37c
			L->setCoderInt("k86", 0);         // +0x388
			L->_chk = 0;                      // +0x394 k87
		}
		if (L->coderBool("k15"))              // +0x359 uploaded: a new version
		{
			L->setCoderBool("k15", false);
			L->_version++;                    // +0x35c k16
		}
	}
	L->_levelString = GJGameLevel::compressLvlStr(str, L->_levelID);   // +0x198 k4
	updateLevelInfo();
	L->_editorTime += (int)std::floor((float)_editorTime);   // +0x2d4 k80
	_editorTime = 0.0;
	_savedLevelString = str;
	return LocalLevelManager::sharedState()->save();
}

// LevelEditorLayer::updateLevelInfo (0x3ff620)
void LevelEditorLayer::updateLevelInfo()
{
	GJGameLevel* L = _level;
	const auto& S = *_gdSettings;
	L->_2P = S.f<bool>(0x154);                // k43 = kA10
	{
		// length: levelTime; platformer (kA22) = 5
		int len = 0;
		levelTime(&len);
		L->_length = len;                     // +0x3cc k23
	}
	const int objects = objectCount();
	L->_objects = objects;                    // +0x2b4 k48
	L->_coins = coinCount();                  // +0x40c k64 (+0x39dc - +0x39e0)
	L->_LDM = _hasHighDetail;                 // +0x348 k72
	if (objects <= 40000) L->setCoderBool("k69", false);
	if (objects <= 80000) L->setCoderBool("k93", false);
	L->setCoderFloat("kI1", gameLayerPosition().x);   // +0x4ac the object layer's position and scale
	L->setCoderFloat("kI2", gameLayerPosition().y);
	L->setCoderFloat("kI3", gameLayerScale());        // +0x4b4
	{
		std::string locked;                   // +0x240 k91: the locked editor layers, ','-joined
		for (int i = 0; i < 10000; i++)
			if (_lockedLayers[i]) locked += (locked.empty() ? "" : ",") + std::to_string(i);
		L->setCoderStr("k91", locked);
	}
}

// FUN_1404089f0. EditorUI's three popup checks (+0x328 / +0x340 / +0x348 visible) are not decoded.
bool LevelEditorLayer::canAutoSave()
{
	if (backupWriteRunning() || !_level || _level->_levelType != 2 || _playbackMode != 0 || _loadingObjects) return false;
	if (!_editorUI) return true;
	return !_editorUI->isInteracting();
}

// FUN_140408ee0: the level's file data with the current objects and editor time (the level keeps its saved ones)
std::string LevelEditorLayer::levelFileData(const std::string& str)
{
	GJGameLevel* L = _level;
	const std::string string = L->_levelString;
	const int time = L->_editorTime;
	L->_levelString = GJGameLevel::compressLvlStr(str, L->_levelID);
	updateLevelInfo();
	L->_editorTime += (int)_editorTime;
	GameToolbox::DSWriter w;
	L->encodeWithCoder(w);
	std::string out = w.saveRootSubDictToString();
	L->_levelString = string;
	L->_editorTime = time;
	return out;
}

// FUN_1404091d0
void LevelEditorLayer::autoSaveLevel()
{
	if (!canAutoSave()) return;
	const std::string str = getLevelString();
	if (str == _autoSaveString) return;
	_autoSaveString = str;
	if (_editorUI) _editorUI->showNotification("Auto-Save.");
	std::string data = levelFileData(str);
	const std::string path = ax::FileUtils::getInstance()->getWritablePath() + fmt::format("autosave_{}.gdlvl", _level->coderStr("k126"));
	writeLevelFile(path, std::move(data), "", "", 0);
}

// FUN_140409620
void LevelEditorLayer::autoBackupLevel()
{
	if (!canAutoSave()) return;
	const std::string str = getLevelString();
	if (str == _autoBackupString) return;
	_autoBackupString = str;
	const std::string chosen = GameManager::getInstance()->get<std::string>("autoBackupDir");
	std::error_code ec;
	const bool missing = !chosen.empty() && !std::filesystem::is_directory(std::filesystem::u8path(chosen), ec);
	const std::string dir = backupDirectorySlash();
	if (_editorUI) _editorUI->showNotification(missing ? "Auto-Backup. Folder missing, using default." : "Auto-Backup.");
	std::string data = levelFileData(str);
	char stamp[32];
	const std::time_t now = std::time(nullptr);
	std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
	std::string name = _level->_levelName;
	for (char& c : name)
		if (c == '/' || c == '|' || c == '"' || c == '*' || c == ':' || c == '<' || c == '>' || c == '?' || c == '\\') c = '_';
	const std::string key = _level->coderStr("k126");
	writeLevelFile(dir + fmt::format("{}_{}_{}.gdlvl", key, name, stamp), std::move(data), dir, key + "_", maxBackupsPerLevel());
}

// FUN_140408b10: the auto-save clock runs on real time, the backup's on the level's editing time (k127 = the last backup)
void LevelEditorLayer::updateAutoSave(float dt)
{
	auto* gm = GameManager::getInstance();
	if (gm->getGameVariable("0184"))
	{
		int interval = gm->getIntGameVariable("0185");
		if (interval < 1) interval = 300;
		_autoSaveTimer += dt;
		if ((float)interval <= _autoSaveTimer && canAutoSave())
		{
			_autoSaveTimer = 0.f;
			autoSaveLevel();
		}
	}
	if (gm->getGameVariable("0186"))
	{
		int interval = gm->getIntGameVariable("0187");
		if (interval < 1) interval = 3600;
		else if (interval < 600) interval = 600;
		const double total = (double)_level->_editorTime + _editorTime;
		const int last = _level->coderInt("k127");
		if (last < 1 || (float)total < (float)last) _level->setCoderInt("k127", (int)total);
		if ((float)interval <= (float)total - (float)_level->coderInt("k127") && canAutoSave())
		{
			_level->setCoderInt("k127", (int)total);
			autoBackupLevel();
		}
	}
}

// Smoke: OPENDASH_SMOKE=ui:editor[:<level string file>] opens the editor on a test level (nothing is saved)
#include "SmokeRegistry.h"
#include <fstream>
#include <sstream>
OD_SMOKE_UI(editor)
{
	std::string str;
	if (!arg.empty())
	{
		std::ifstream f(arg);
		std::stringstream ss;
		ss << f.rdbuf();
		str = ss.str();
	}
	if (str.empty())
	{
		str = gdobj::GDLevelSettings().saveString() + ";";
		const int ids[] = {1, 1, 1, 8, 36, 84, 141, 35, 67, 1022, 8, 39, 1, 2, 3};
		for (int i = 0; i < (int)(sizeof(ids) / sizeof(ids[0])); i++)
			str += fmt::format("1,{},2,{},3,{};", ids[i], 15 + 30 * (i + 1), ids[i] == 1 || ids[i] == 8 || ids[i] == 39 || ids[i] == 2 || ids[i] == 3 ? 105 : 135);
	}
	auto level = GJGameLevel::createWithMinimumData("Smoke", "You", 0);
	level->_levelType = 2;
	level->_levelString = str;
	ax::Director::getInstance()->replaceScene(LevelEditorLayer::scene(level));
}
