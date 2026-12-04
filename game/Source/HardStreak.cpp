#include "HardStreak.h"

#include <cmath>

USING_NS_AX;

bool (*HardStreak::s_odDrawPolygon)(DrawNode*, Vec2*, unsigned int, const Color&, float, const Color&) = nullptr;

HardStreak* HardStreak::create()
{
	auto pRet = new (std::nothrow) HardStreak();
	if (pRet && pRet->init())
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

bool HardStreak::init()
{
	if (!DrawNode::init())
		return false;

	// firstSetup seeds a point at the origin and a head at (10,10), then ENDS with reset()
	// (gd-ida-decomp.cpp:389753-389769): the streak starts with no points at all.
	_currentPoint = {10.f, 10.f};
	reset();
	return true;
}

void HardStreak::addPoint(Vec2 point)
{
	// No distance threshold here: the CALLER commits vertices only at direction/gravity/scale
	// changes (PlayerObject::placeStreakPoint); the head segment stretches live in between.
	_points.push_back(point);
}

void HardStreak::reset()
{
	clear();
	_points.clear();
}

void HardStreak::stopStroke()
{
	unscheduleUpdate();
	_drawStreak = false;
	reset();
}

void HardStreak::resumeStroke()
{
	_drawStreak = true;
	scheduleUpdate();
	updateStroke(0.f);
}

void HardStreak::clearBehindXPos(float x)
{
	// Drop points fully behind the left screen edge, always keeping the segment that straddles
	// it (and at least one point) so the trail still reaches off-screen.
	while (_points.size() > 1 && _points[1].x < x)
		_points.erase(_points.begin());
}

void HardStreak::clearAboveXPos(float x)
{
	while (_points.size() > 1 && _points[1].x > x)
		_points.erase(_points.begin());
}

// Half-width offset vector perpendicular to p0->p1 (decomp quadCornerOffset: segment angle
// +90 deg, normalized to [0,360), scaled by width/2; zero when the stroke is under 1px).
Vec2 HardStreak::quadCornerOffset(const Vec2& p0, const Vec2& p1, float width) const
{
	if (width < 1.f)
		return {0.f, 0.f};

	float angle = std::atan2(p1.y - p0.y, p1.x - p0.x) * 180.f / (float)M_PI + 90.f;
	if (angle <= 360.f)
	{
		if (angle < 0.f)
			angle += 360.f;
	}
	else
		angle -= 360.f;

	float rad = angle * (float)M_PI / 180.f;
	return {std::cos(rad) * width * 0.5f, std::sin(rad) * width * 0.5f};
}

void HardStreak::updateStroke(float)
{
	if (!_drawStreak)
		return;

	clear();
	if (_points.empty() || getOpacity() == 0)
		return;

	// Two passes unless solid: outer band in the node colour, then an inner WHITE core at a third of the width and 0.65x opacity.
	// Both scale with _pulseSize and _waveSize (mini = 0.6).
	const int passes = _isSolid ? 1 : 2;

	// The decomp strokes in node-local space (node position subtracted from every stored world point, restored after); same net
	// transform here without mutating the stored points.
	const Vec2 nodePos = getPosition();

	// GD's vertex colour per pass (updateStroke 0x2b8ef0): rgb = node colour (white core) / 255.f, alpha = opacity / 255.f (x0.65 core),
	// bytes via ccc4BFromccc4F (x255.f, truncated). axmol's DrawNode shader multiplies opacity in again (u_alpha), so alpha is divided by it.
	const uint8_t opByte = getOpacity();
	const uint8_t shaderOp = getDisplayedOpacity();   // (u_alpha)
	if (shaderOp == 0) return;
	const Color32 nodeCol = getColor();
	auto gdByte = [](float f) { return (float)(uint8_t)(int)(f * 255.f); };

	for (int pass = 0; pass < passes; ++pass)
	{
		const float width = (pass ? _waveSize * 2.f : _waveSize * 6.f) * _pulseSize;

		for (size_t i = 0; i < _points.size(); ++i)
		{
			Vec2 p0 = _points[i] - nodePos;
			Vec2 p1 = (i + 1 < _points.size() ? _points[i + 1] : _currentPoint) - nodePos;

			if (p0.x == p1.x && p0.y == p1.y)   // degenerate segment
				continue;
			if (_isFlipped)
				std::swap(p0, p1);

			const Vec2 off = quadCornerOffset(p0, p1, width);
			const float extX = std::fabs(off.x);
			// Joint-shaping factor: how much of the horizontal end-extension leaks into the
			// vertical, smoothed so shallow and steep segments both join cleanly.
			const float t = std::tanh(std::asinh(extX / (width * 0.5f)));
			const float extY = std::fabs(t * extX);

			// Cap flag: only the LAST segment of the OUTER pass gets the rounded end taper.
			bool cap = (i + 1 >= _points.size()) && pass == 0;
			if (_isFlipped)
				cap = false;
			else if (cap && p0.distance(p1) > 10.f)
			{
				// Pull the live tip back 4px horizontally and toward p0 vertically so the open
				// end narrows instead of ending in a blunt full-width edge.
				const float pull = std::fabs(t * 4.f);
				p1.y += (p0.y < p1.y) ? -pull : pull;
				p1.x -= 4.f;
			}

			// e0/e1: segment ends extended HORIZONTALLY by |off.x| (two 45-degree segments overlap seamlessly at a corner); the
			// inner pass shrinks p0/p1 inward so the white core stays inside the outer band.
			Vec2 e0 = p0, e1 = p1;
			e0.x -= extX;
			e1.x += extX;
			if (pass)
			{
				p0.x += extX;
				p1.x -= extX;
			}

			const bool up = e0.y < e1.y;
			const Vec2* first;   // which end the c0 corner anchors to (decomp v41)
			if (!up)
			{
				e0.y += extY;
				e1.y -= extY;
				if (pass)
				{
					p0.y -= extY;
					p1.y += extY;
				}
				first = &p0;
			}
			else
			{
				e0.y -= extY;
				e1.y += extY;
				if (pass)
				{
					p0.y += extY;
					p1.y -= extY;
				}
				first = &e0;
			}

			Vec2 quad[4];
			quad[0] = *first - off;
			quad[1] = (up ? p0 : e0) + off;
			quad[2] = ((!up || cap) ? p1 : e1) + off;
			quad[3] = ((up || cap) ? p1 : e1) - off;

			float a = (float)opByte / 255.f;
			if (pass) a = (float)((double)a * 0.65);
			const Color32 c = pass ? Color32(255, 255, 255, 255) : nodeCol;
			const Color fill{gdByte((float)c.r / 255.f) / 255.f, gdByte((float)c.g / 255.f) / 255.f, gdByte((float)c.b / 255.f) / 255.f,
							 gdByte(a) / (float)shaderOp};
			// drawPolygon(verts, 4, fill, 0.f, transparent border)
			if (s_odDrawPolygon)
				s_odDrawPolygon(this, quad, 4, fill, 0.f, Color(0.f, 0.f, 0.f, 0.f));
			else
				gdDrawPolygon(quad, 4, fill);
		}
	}
}

// cocos2d-x 2.2 CCDrawNode::drawPolygon without a border (GD libcocos2d 0x13270): GD's antialias strip is fully opaque,
// so every polygon comes out 0.5 units fatter on each side (axmol's drawSolidPoly fills the bare polygon).
void HardStreak::gdDrawPolygon(const Vec2* v, int count, const Color& fill)
{
	auto perp = [](const Vec2& p) { return Vec2(-p.y, p.x); };
	auto normalize = [](const Vec2& p) {   // ccpNormalize: a zero vector becomes (1, 0)
		const float len = p.getLength();
		return len == 0.f ? Vec2(1.f, 0.f) : p / len;
	};
	Vec2 off[8], nrm[8];
	count = std::min(count, 8);
	for (int i = 0; i < count; i++)
	{
		const Vec2& v0 = v[(i - 1 + count) % count];
		const Vec2& v1 = v[i];
		const Vec2& v2 = v[(i + 1) % count];
		const Vec2 n1 = normalize(perp(v1 - v0));
		const Vec2 n2 = normalize(perp(v2 - v1));
		off[i] = (n1 + n2) * (float)(1.0 / ((double)n1.dot(n2) + 1.0));
		nrm[i] = n2;
	}
	auto tri = [&](const Vec2& a, const Tex2F& ta, const Vec2& b, const Tex2F& tb, const Vec2& c, const Tex2F& tc) {
		_triangles.push_back(V2F_T2F_C4F{a, ta, fill});
		_triangles.push_back(V2F_T2F_C4F{b, tb, fill});
		_triangles.push_back(V2F_T2F_C4F{c, tc, fill});
	};
	const Tex2F t0(0.f, 0.f);
	for (int i = 0; i < count - 2; i++)
		tri(v[0] - off[0] * 0.5f, t0, v[i + 1] - off[i + 1] * 0.5f, t0, v[i + 2] - off[i + 2] * 0.5f, t0);
	for (int i = 0; i < count; i++)
	{
		const int j = (i + 1) % count;
		const Tex2F tn(nrm[i].x, nrm[i].y);
		const Vec2 inner0 = v[i] - off[i] * 0.5f, inner1 = v[j] - off[j] * 0.5f;
		const Vec2 outer0 = v[i] + off[i] * 0.5f, outer1 = v[j] + off[j] * 0.5f;
		tri(inner0, t0, inner1, t0, outer1, tn);
		tri(inner0, t0, outer0, tn, outer1, tn);
	}
	_trianglesDirty = true;
}

HardStreak* HardStreak::createDuplicate()
{
	HardStreak* d = HardStreak::create();
	if (!d) return nullptr;
	d->setBlendFunc(getBlendFunc());
	d->_currentPoint = _currentPoint;
	d->_waveSize = _waveSize;
	d->_pulseSize = _pulseSize;
	d->_isSolid = _isSolid;
	d->_isFlipped = _isFlipped;
	d->setOpacity(getOpacity());
	d->setColor(getColor());
	d->_points = _points;
	if (getParent()) getParent()->addChild(d, getLocalZOrder());
	d->setPosition(getPosition());
	d->resumeStroke();
	return d;
}
