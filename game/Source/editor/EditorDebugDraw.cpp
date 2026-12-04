// LevelEditorLayer::updateDebugDraw (2.2091 0x406bd0) after GJBaseGameLayer's own hitboxes: guides, keyframe lines, trace in / out, trigger
// boxes (gv 0044), SFX / Event proximity radii, player path, click marks. Axmol's drawSegment half-width is thickness * 0.25, so radius r = 4r.
#include "LevelEditorLayer.h"
#include "editor/EditorUI.h"
#include "editor/GDObjectCode.h"
#include "GameManager.h"
#include "GDKeyframe.h"
#include "OBB2D.h"
#include "PlayerObject.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/base/Director.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	inline ax::Color rgba(int r, int g, int b, float a = 1.f) { return ax::Color(r / 255.f, g / 255.f, b / 255.f, a); }
}

// the keyframe animation of a group as GJEffectManager::createKeyframeCommand(.., 0, keys, 0) reads it: mods 1
static gdkf::KfCommand keyframeCommand(const std::vector<EdObj*>& keys)
{
	gdkf::KfAnim anim;
	for (EdObj* e : keys)
	{
		const gdobj::GDObj& g = *e->gd;
		gdkf::KfKey k;
		const ax::Vec2 p = e->getPosition();
		k.x = p.x;
		k.y = p.y;
		k.scaleX = g.f<float>(0x488);
		k.scaleY = g.f<float>(0x48c);
		k.rotX = g.f<float>(0x38);
		k.rotY = g.f<float>(0x3c);
		k.duration = g.f<float>(0x5bc);
		k.easing = g.f<int>(0x5e8);
		k.easingRate = g.f<float>(0x5ec);
		if (k.easingRate <= 0.f) k.easingRate = 2.f;
		k.referenceOnly = g.f<bool>(0x758);
		k.closeLoop = g.f<bool>(0x75b);
		k.proximity = g.f<bool>(0x759);
		k.curve = g.f<bool>(0x75a);
		k.timeMode = g.f<int>(0x75c);
		k.spawnGroup = g.f<int>(0x5cc);
		k.spawnDelay = g.f<float>(0x764);
		k.direction = g.f<int>(0x76c);
		k.revolutions = g.f<int>(0x770);
		k.targetGroup = g.f<int>(0x5c8);
		k.uid = g.f<int>(0x39c);
		// createKeyframeCommand 0x367563: +0x1b8 = (+0x538 / 255) * m_lineOpacity (+0x774)
		k.lineOpacity = ((float)g.f<unsigned char>(0x538) / 255.f) * g.f<float>(0x774);
		anim.keys.push_back(k);
	}
	return gdkf::buildKfCommand(anim, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f);
}

void LevelEditorLayer::updateEditorDebugDraw()
{
	if (!_pathDraw)
	{
		_pathDraw = ax::DrawNode::create();
		_objectLayer->addChild(_pathDraw, 9999);
	}
	_pathDraw->clear();
	LevelEditorLayer* ed = _inPlaybackMode && _playtestEditor ? _playtestEditor : this;
	EditorUI* ui = ed->_editorUI;
	auto* gm = GameManager::getInstance();

	// radius 0.25 / the game layer's scale
	const float zoom = cameraZoom();
	const float radius = (float)(0.25 / (double)zoom);
	const float thick = radius * 4.f;
	const ax::Rect view = visibleWorldRect();
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const bool hideInvisible = gm->getGameVariable("0121"), ldm = gm->getGameVariable("0209");
	auto shown = [&](EdObj* o) {
		const gdobj::GDObj& g = *o->gd;
		return ((!hideInvisible || !g.f<bool>(0x516)) && (!ldm || !g.f<bool>(0x4f3))) || g.f<bool>(0x475);
	};
	auto rectLines = [&](ax::Vec2 a, ax::Vec2 b, const ax::Color& c) {
		const ax::Vec2 p1(a.x, b.y), p2(b.x, a.y);
		_pathDraw->drawSegment(a, p1, thick, c);
		_pathDraw->drawSegment(p1, b, thick, c);
		_pathDraw->drawSegment(b, p2, thick, c);
		_pathDraw->drawSegment(p2, a, thick, c);
	};

	// camera guides (+0x3990, id 2016): the zoomed 480 x 320 frame (green), the window's when it differs (orange, unzoomed window
	// size), a yellow line where the player sits (+0x2a4 = 75 / zoom left of the centre)
	const float wx = win.width * 2.f, wy = win.height * 2.f;
	for (EdObj* o : _cameraGuides)
	{
		const gdobj::GDObj& g = *o->gd;
		ax::Vec2 pos = o->getPosition();
		const ax::Rect box(pos.x - wx * 0.5f, pos.y - wy * 0.5f, wx, wy);
		const float op = g.f<float>(0x758);
		if (g.id() != 0x7e0 || !view.intersectsRect(box) || !shown(o) || !(0.f < op)) continue;
		float z = g.f<float>(0x6e0);
		if (3.f <= z) z = 3.f;
		if (z < 0.4f) z = 0.4f;
		const float fw = 480.f / z, fh = 320.f / z, ww = win.width / z, wh = win.height / z;
		const ax::Vec2 off = g.f<ax::Vec2>(0x5e0);
		if (fw != ww || wh != fh)
		{
			ax::Vec2 c = pos;
			const float h2 = wh * 0.5f;
			if (c.y - h2 < 0.f) c.y = h2 + 0.f;
			const float w2 = ww * 0.5f;
			rectLines(ax::Vec2((c.x - w2) + off.x, (c.y - h2) + off.y), ax::Vec2(w2 + c.x + off.x, h2 + c.y + off.y), ax::Color(1.f, 0.5f, 0.f, op));
		}
		const float h2 = fh * 0.5f;
		if (pos.y - h2 < 0.f) pos.y = h2 + 0.f;
		const float w2 = fw * 0.5f;
		const ax::Vec2 a((pos.x - w2) + off.x, (pos.y - h2) + off.y), b(w2 + pos.x + off.x, h2 + pos.y + off.y);
		rectLines(a, b, ax::Color(0.f, 1.f, 0.f, op));
		const float lx = pos.x - 75.f / z;
		_pathDraw->drawSegment(ax::Vec2(lx, a.y), ax::Vec2(lx, b.y), thick, ax::Color(1.f, 1.f, 0.f, op));
	}

	// keyframe lines (unless gv 0182): each animation of +0x3630 (from 2 keys, its first key shown), a colour per animation:
	// a curved run 50 points = 25 dashes (drawLines takes pairs) in (0, 1, 1), a straight key to the next in the colour
	if (!gm->getGameVariable("0182"))
	{
		int index = 0;
		for (auto& [group, keys] : _keyframeGroups)
		{
			const int i = index;
			index = i + 1 < 6 ? i + 1 : 0;
			static const int cols[6][3] = {{50, 255, 50}, {255, 150, 50}, {0, 255, 255}, {255, 255, 0}, {255, 0, 255}, {50, 255, 50}};
			if (keys.size() < 2 || !shown(keys[0])) continue;
			const ax::Color line = rgba(cols[i][0], cols[i][1], cols[i][2]);
			const gdkf::KfCommand cmd = keyframeCommand(keys);
			const size_t n = cmd.keys.size();
			if (n < 2) continue;
			for (size_t k = 0; k + 1 < n; k++)
			{
				const gdkf::KfObj& o = cmd.keys[k];
				if (!(0.0 < o.splineTotal)) continue;
				const float step = (float)(o.splineTotal / 50.0);
				const ax::Vec2 base(o.ax, o.ay);
				for (int p = 0; p < 50; p += 2)
				{
					const double t0 = (double)((float)p * step), t1 = (double)((float)(p + 1) * step);
					const ax::Vec2 a = base + ax::Vec2((float)o.splX(t0), (float)o.splY(t0));
					const ax::Vec2 b = base + ax::Vec2((float)o.splX(t1), (float)o.splY(t1));
					_pathDraw->drawSegment(a, b, thick, ax::Color(0.f, 1.f, 1.f, o.lineOpacity));
				}
			}
			for (size_t k = 0; k + 1 < n; k++)
			{
				const gdkf::KfObj& o = cmd.keys[k];
				if (o.curve) continue;
				ax::Color c = line;
				c.a = cmd.keys[k + 1].lineOpacity;
				_pathDraw->drawSegment(ax::Vec2(o.ax, o.ay), ax::Vec2(cmd.keys[k + 1].ax, cmd.keys[k + 1].ay), thick, c);
			}
		}
	}

	updateTraceDraw(view, radius);

	// trigger boxes (+0x3940 gv 0044): the sections in view; the object's collision box (its four corners when turned) of touch
	// triggered effect objects (+0x4e8 == 1, +0x5d0) and type 30 objects without +0x3d2, unless +0x54a; at most 1200 points
	if (_drawTriggerBoxes)
	{
		int count = 0;
		const int sx0 = std::max(0, (int)(view.getMinX() * 0.01f) - 1), sx1 = (int)(view.getMaxX() * 0.01f) + 1;
		const ax::Color cyan(0.f, 1.f, 1.f, 1.f);
		auto& sections = _edSections;
		for (int x = sx0; x <= sx1 && x < (int)sections.size(); x++)
			for (auto& bucket : sections[x])
				for (EdObj* o : bucket)
				{
					const gdobj::GDObj& g = *o->gd;
					GameObject* n = o->main();
					if (!n || !n->isVisible() || !ed->isObjectOnLayer(o, false) || !shown(o)) continue;
					if (!((g.f<int>(0x4e8) == 1 && g.f<bool>(0x5d0)) || (o->objectType() == 0x1e && !g.f<bool>(0x3d2)))) continue;
					if (g.f<bool>(0x54a)) continue;
					if (count > 0x4a7) continue;
					const float rot = o->getRotation();
					ax::Vec2 c[4];
					if ((int)rot == ((int)rot / 90) * 90)
					{
						const ax::Rect r = n->gdObjectRect();
						c[0] = r.origin;
						c[2] = ax::Vec2(r.getMaxX(), r.getMaxY());
						c[1] = ax::Vec2(c[0].x, c[2].y);
						c[3] = ax::Vec2(c[2].x, c[0].y);
					}
					else
					{
						getObjectRect(o);
						for (int k = 0; k < 4; k++) c[k] = _objectOBB->m_corners[k];
					}
					for (int k = 0; k < 4; k++) _pathDraw->drawSegment(c[k], c[(k + 1) % 4], thick, cyan);
					count += 8;
				}
	}

	// the selected object: an SFX / Event trigger's proximity radii (id 3602, 3603, 3605) around every object of its target group
	if (EdObj* sel = ui ? ui->_selectedObject : nullptr)
	{
		const gdobj::GDObj& g = *sel->gd;
		const int id = g.id();
		if (id == 0xe12 || id == 0xe13 || id == 0xe15)
		{
			int group = g.f<int>(0x5c8);
			if (0 < group)
			{
				if (group > 9999) group = 9999;
				const int mode = g.f<int>(0x7ac);
				const float r1 = (float)g.f<int>(0x7a0) * 3.f;
				const float r2 = (float)g.f<int>(0x7a4) * 3.f + r1;
				const float r3 = (float)g.f<int>(0x7a8) * 3.f + r2;
				const float minX = view.getMinX(), minY = view.getMinY(), maxX = view.getMaxX(), maxY = view.getMaxY();
				int drawn = 0;
				auto ring = [&](ax::Vec2 p, float r, const ax::Color& c) {
					if (mode == 0)
					{
						const unsigned segs = (unsigned)(int)r;
						if (segs > 0) _pathDraw->drawCircle(p, r, 0.f, segs, false, c, thick);
						drawn++;
						return;
					}
					if (mode == 1 || mode == 2) { _pathDraw->drawSegment(ax::Vec2(p.x - r, minY), ax::Vec2(p.x - r, maxY), thick, c); drawn++; }
					if (mode == 1 || mode == 3) { _pathDraw->drawSegment(ax::Vec2(p.x + r, minY), ax::Vec2(p.x + r, maxY), thick, c); drawn++; }
					if (mode == 4 || mode == 5) { _pathDraw->drawSegment(ax::Vec2(minX, p.y - r), ax::Vec2(maxX, p.y - r), thick, c); drawn++; }
					if (mode == 4 || mode == 6) { _pathDraw->drawSegment(ax::Vec2(minX, p.y + r), ax::Vec2(maxX, p.y + r), thick, c); drawn++; }
				};
				for (EdObj* o : ed->_objects)
				{
					if (std::find(o->gd->groups.begin(), o->gd->groups.end(), (short)group) == o->gd->groups.end()) continue;
					const ax::Vec2 p = o->getPosition();
					if (0.f < r1) ring(p, r1, ax::Color(1.f, 0.f, 0.f, 1.f));
					if (r2 != r1) ring(p, r2, ax::Color(0.f, 1.f, 0.f, 1.f));
					if (r3 != r2) ring(p, r3, ax::Color(0.f, 0.f, 1.f, 1.f));
					if (100 < drawn) break;
				}
			}
		}
	}

	// the player path (unless gv 0152 "Hide Path"): green / cyan 0.5 radius segments touching the view, the last one ending at the
	// player while the playtest runs
	if (!gm->getGameVariable("0152"))
	{
		auto drawRun = [&](const std::vector<ax::Vec2>& pts, PlayerObject* live, const ax::Color& c) {
			const int n = (int)pts.size();
			for (int i = 0; i + 1 < n; i++)
			{
				if (!view.containsPoint(pts[i]) && !view.containsPoint(pts[i + 1])) continue;
				const ax::Vec2 to = (live && i == n - 2) ? live->getPosition() : pts[i + 1];
				_pathDraw->drawSegment(pts[i], to, 0.5f * 4.f, c);
			}
		};
		drawRun(_playerPoints, _inPlaybackMode ? _player1 : nullptr, ax::Color(0.2f, 1.f, 0.2f, 1.f));
		for (size_t k = 0; k < _player2Points.size(); k++)
			drawRun(_player2Points[k], _inPlaybackMode && _isDualMode && k + 1 == _player2Points.size() ? _player2 : nullptr, ax::Color(0.2f, 1.f, 1.f, 1.f));
	}
	// gv 0149 "Show Clicks": (1, 0.5, 0) squares 4 wide at the clicks in view
	if (gm->getGameVariable("0149"))
		for (const ax::Vec2& p : _clickPoints)
			if (view.containsPoint(p))
				_pathDraw->drawSolidRect(p - ax::Vec2(2.f, 2.f), p + ax::Vec2(2.f, 2.f), ax::Color(1.f, 0.5f, 0.f, 1.f));
}

// FUN_140403620 (the graph) + FUN_140406240 (its drawing): not ported yet
void LevelEditorLayer::updateTraceDraw(const ax::Rect&, float) {}
