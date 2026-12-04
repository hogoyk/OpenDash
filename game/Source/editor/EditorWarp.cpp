// GD 2.2091's GJTransformControl (warp tool): init 0x1a4fb0, refresh 0x1a5ff0, touches 0x1a6f20 / 0x1a7410 / 0x1a7cb0. An EditorUI
// child with scale = zoom, so local units are level units; GD's CCNode transforms are written out (cocos2d-x 2.2 nodeToParentTransform).
#include "EditorControls.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include <cmath>
#include <limits>

using namespace ax;

namespace
{
	struct Aff { float a = 1.f, b = 0.f, c = 0.f, d = 1.f, tx = 0.f, ty = 0.f; };

	// CCAffineTransformConcat(t1, t2)
	Aff concat(const Aff& t1, const Aff& t2)
	{
		Aff r;
		r.a = t1.a * t2.a + t1.b * t2.c;
		r.b = t1.a * t2.b + t1.b * t2.d;
		r.c = t1.c * t2.a + t1.d * t2.c;
		r.d = t1.c * t2.b + t1.d * t2.d;
		r.tx = t1.tx * t2.a + t1.ty * t2.c + t2.tx;
		r.ty = t1.tx * t2.b + t1.ty * t2.d + t2.ty;
		return r;
	}

	// CCNode::nodeToParentTransform with anchor 0
	Aff nodeTransform(Vec2 pos, float scaleX, float scaleY, float rotX, float rotY, float skewX, float skewY)
	{
		float cx = 1.f, sx = 0.f, cy = 1.f, sy = 0.f;
		if (rotX != 0.f || rotY != 0.f)
		{
			const float rx = -AX_DEGREES_TO_RADIANS(rotX), ry = -AX_DEGREES_TO_RADIANS(rotY);
			cx = std::cos(rx);
			sx = std::sin(rx);
			cy = std::cos(ry);
			sy = std::sin(ry);
		}
		Aff t;
		t.a = cy * scaleX;
		t.b = sy * scaleX;
		t.c = -sx * scaleY;
		t.d = cx * scaleY;
		t.tx = pos.x;
		t.ty = pos.y;
		if (skewX != 0.f || skewY != 0.f)
		{
			Aff skew;
			skew.b = std::tan(AX_DEGREES_TO_RADIANS(skewY));
			skew.c = std::tan(AX_DEGREES_TO_RADIANS(skewX));
			t = concat(skew, t);
		}
		return t;
	}

	Vec2 apply(const Aff& m, Vec2 p) { return Vec2(m.a * p.x + m.c * p.y + m.tx, m.b * p.x + m.d * p.y + m.ty); }

	Aff invert(const Aff& t)
	{
		const float det = 1.f / (t.a * t.d - t.b * t.c);
		Aff r;
		r.a = det * t.d;
		r.b = -det * t.b;
		r.c = -det * t.c;
		r.d = det * t.a;
		r.tx = det * (t.c * t.ty - t.d * t.tx);
		r.ty = det * (t.b * t.tx - t.a * t.ty);
		return r;
	}

	SpriteFrame* frame(const char* name) { return SpriteFrameCache::getInstance()->getSpriteFrameByName(name); }

	struct MenuAccess : ax::Menu
	{
		static void listenerOff(ax::Menu* m) { static_cast<MenuAccess*>(m)->_pointerListener->setEnabled(false); }
	};
}

GJTransformControl* GJTransformControl::create(EditorUI* delegate)
{
	auto* r = new GJTransformControl();
	if (r->initControl(delegate))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

// GJTransformControl::init (0x1a4fb0)
bool GJTransformControl::initControl(EditorUI* delegate)
{
	if (!Layer::init()) return false;
	_delegate = delegate;
	setAnchorPoint(Vec2(0.f, 0.f));
	_rotNode = Node::create();
	addChild(_rotNode);
	_warpNode = Node::create();
	_rotNode->addChild(_warpNode);
	_lockBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpLockOffBtn_001.png"), [this](Node*) { onToggleLock(); });
	_anchorBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpAnchorOffBtn_001.png"), [this](Node*) { onToggleAnchor(); });
	_gridBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpGridOffBtn_001.png"), [this](Node*) { onToggleGrid(); });
	_rotateBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpRotateOffBtn_001.png"), [this](Node*) { onToggleRotate(); });
	_menu = GDMenu::create();
	for (auto* b : {_lockBtn, _anchorBtn, _gridBtn, _rotateBtn}) _menu->addChild(b);
	_menu->alignItemsHorizontallyWithPadding(4.f);
	_menu->setContentSize(Size(0.f, 0.f));
	_warpNode->addChild(_menu);
	MenuAccess::listenerOff(_menu);
	auto* gm = GameManager::getInstance();
	_anchorMode = gm->getGameVariable("0188");
	_gridSnap = gm->getGameVariable("0189");
	_rotateMode = gm->getGameVariable("0190");
	_lockScale = gm->getGameVariable("0229");
	auto set = [](MenuItemSpriteExtra* b, const char* f) { static_cast<Sprite*>(b->getSprite())->setSpriteFrame(frame(f)); };
	if (_anchorMode) set(_anchorBtn, "warpAnchorOnBtn_001.png");
	if (_gridSnap) set(_gridBtn, "warpGridOnBtn_001.png");
	if (_rotateMode) set(_rotateBtn, "warpRotateOnBtn_001.png");
	if (_lockScale) set(_lockBtn, "warpLockOnBtn_001.png");
	for (int tag = 1; tag < 13; tag++)
	{
		const char* name = tag == 10 || tag == 11 ? "warpBtn_03_001.png" : tag == 1 || tag == 12 ? "warpBtn_01_001.png" : "warpBtn_02_001.png";
		auto* s = Sprite::createWithSpriteFrameName(name);
		if (tag == 12 || tag == 1) addChild(s);
		else _warpNode->addChild(s);
		s->setTag(tag);
		s->setRotation(tag == 11 ? 90.f : 0.f);
		_handles.push_back(s);
	}
	_buttonScale = gm->getGameVariable("0169") ? 0.5f : 1.f;   // gv 0169 "Small Warp Buttons" (read once: "Restart editor")
	setZoomScale(1.f);
	return true;
}

// 0x1a5df0: 0.7 / zoom, the first nine handles x +0x268; the menu 1 / zoom
void GJTransformControl::setZoomScale(float k)
{
	for (Sprite* s : _handles)
	{
		const int tag = s->getTag();
		s->setScale(k * 0.7f * ((unsigned)(tag - 1) < 9 ? _buttonScale : 1.f));
	}
	if (_menu) _menu->setScale(k);
}

void GJTransformControl::setObjects(EdObj* one, std::vector<EdObj*> list)
{
	if (one && list.empty()) list.push_back(one);
	_objects = std::move(list);
	for (EdObj* o : _objects)
	{
		gdobj::updateStartPos(*o->gd);
		_delegate->storeTransformState(o);
	}
	refresh(true, false);
}

Vec2 GJTransformControl::fromWarp(Vec2 p) const
{
	const float r = _rotNode ? AX_DEGREES_TO_RADIANS(_rotNode->getRotation()) : 0.f;
	return Vec2(p.x * std::cos(r) + p.y * std::sin(r), -p.x * std::sin(r) + p.y * std::cos(r));
}
Vec2 GJTransformControl::toWarp(Vec2 p) const
{
	const float r = _rotNode ? AX_DEGREES_TO_RADIANS(_rotNode->getRotation()) : 0.f;
	return Vec2(p.x * std::cos(r) - p.y * std::sin(r), p.x * std::sin(r) + p.y * std::cos(r));
}
Vec2 GJTransformControl::controlPos() const { return _delegate->anchorPoint(); }
Vec2 GJTransformControl::touchLevel(PointerEvent* e) const { return _delegate->screenToLevel(GDMenu::pointerToWorld(e)); }

// FUN_1401a5ff0(reset, apply): the handles around the selection's box. apply: the selection (+0x330, scale 1) transformed by rotation and
// skew only to measure it upright, measured, put back. reset: the box taken as the new origin, the scale 1, the turn 0.
void GJTransformControl::refresh(bool reset, bool apply)
{
	EditorUI* ui = _delegate;
	if (apply)
		ui->applyAnchorOnly();
	else
		ui->transformResetRotation();

	float left = 9999999.f, right = -9999999.f, bottom = 9999999.f, top = -9999999.f;
	for (EdObj* o : _objects)
	{
		const gdobj::GDObj& g = *o->gd;
		GameObject* n = o->main();
		const Vec2 off = n ? n->gdOffsetPosition() : Vec2(0.f, 0.f);   // (+0x1bc)
		float w = g.f<float>(0x2fc), h = g.f<float>(0x300), ox = off.x, oy = off.y;
		if (ui->isRotatingObject(o))   // (vtable +0x630: a free-rotating object's box is square)
		{
			if (w <= h) w = h;
			h = w;
			if (ox <= oy) ox = oy;
			oy = ox;
		}
		const float bw = ox + w, bh = oy + h;
		const Aff m = nodeTransform(Vec2(0.f, 0.f), (o->isFlipX() ? -1.f : 1.f) * g.f<float>(0x488), (o->isFlipY() ? -1.f : 1.f) * g.f<float>(0x48c), g.f<float>(0x38), g.f<float>(0x3c), 0.f, 0.f);
		const Vec2 pos = o->getPosition();
		const Vec2 c[4] = {pos + ::apply(m, Vec2(-bw * 0.5f, bh * 0.5f)), pos + ::apply(m, Vec2(bw * 0.5f, bh * 0.5f)),
						   pos + ::apply(m, Vec2(-bw * 0.5f, -bh * 0.5f)), pos + ::apply(m, Vec2(bw * 0.5f, -bh * 0.5f))};
		for (const Vec2& k : c)
		{
			if (k.x > right) right = k.x;
			if (k.x < left) left = k.x;
			if (k.y > top) top = k.y;
			if (k.y < bottom) bottom = k.y;
		}
	}
	const Vec2 cp = controlPos();
	Vec2 hi = Vec2(right, top) - cp;    // local_res20 / 24
	Vec2 lo = Vec2(left, bottom) - cp;  // local_res8 / c
	if (apply)
	{
		ui->applyTransformFields();
		_boxMax = hi;
		_boxMin = lo;
		return;
	}
	ui->transformRestoreRotation();   // (delegate vtable +0x38: the decomp's "getTag")
	if (!reset)
	{
		if (0.f < _originMax.x) hi.x = _scaleX;
		if (_originMin.x < 0.f) lo.x = _scaleX * -1.f;
		if (0.f < _originMax.y) hi.y = _scaleY;
		if (_originMin.y < 0.f) lo.y = _scaleY * -1.f;
	}
	else
	{
		// (0x1a66ee: +0x1f0 / +0x1f8 = a copy of the point minus the point: always 0)
		_originMax = Vec2(0.f, 0.f);
		_originMin = Vec2(0.f, 0.f);
		_boxMax = hi;
		_boxMin = lo;
		_scaleX = 1.f;
		_scaleY = 1.f;
		_rotHold = 0.f;   // (+0x25c and +0x260: one 8-byte store)
		_angle = 0.f;
		_rotNode->setRotation(0.f);
	}
	float x1 = hi.x, x0 = lo.x;
	if (_scaleX <= 0.f && _scaleX != 0.f) { x1 = lo.x; x0 = hi.x; }
	float y0 = lo.y, y1 = hi.y;
	if (_scaleY <= 0.f && _scaleY != 0.f) { y0 = hi.y; y1 = lo.y; }
	const float mx = (hi.x - lo.x) * 0.5f, my = (hi.y - lo.y) * 0.5f;
	_handles[2]->setPosition(x1, my + lo.y);
	_handles[1]->setPosition(x0, my + lo.y);
	_handles[3]->setPosition(mx + lo.x, y1);
	_handles[4]->setPosition(mx + lo.x, y0);
	_handles[5]->setPosition(x0, y1);
	_handles[6]->setPosition(x1, y1);
	_handles[7]->setPosition(x0, y0);
	_handles[8]->setPosition(x1, y0);
	_handles[9]->setPosition(reset ? 0.f : _handles[9]->getPositionX(), hi.y + 30.f);
	_handles[10]->setPosition(hi.x + 30.f, reset ? 0.f : _handles[10]->getPositionY());
	_menu->setPosition(mx + lo.x, hi.y + 60.f);
	for (auto* b : {_lockBtn, _anchorBtn, _gridBtn, _rotateBtn}) b->getSprite()->setRotation(-_angle);
	_rotHandle = Vec2(hi.x + 60.f, my + y0);
	const float a = std::atan2(_rotHandle.y, _rotHandle.x);
	_baseAngle = (-(a * 57.2957802f) * 100.f) / 100.f;
	_handles[11]->setPosition(fromWarp(_rotHandle));
}

// FUN_1401a8440: the anchor's snap: the nine box points (warp node) nearest within 8 / zoom, the one it sits on keeps it 1.5x as far.
// Order 6, 7, 8, 9, 2, 3, 4, 5, 1 (arrays at 0x836810 / 0x8367c0)
Vec2 GJTransformControl::snapAnchor(Vec2 p)
{
	static const int order[9] = {6, 7, 8, 9, 2, 3, 4, 5, 1};
	Vec2 pts[9];
	pts[0] = _handles[5]->getPosition();
	pts[1] = _handles[6]->getPosition();
	pts[2] = _handles[7]->getPosition();
	pts[3] = _handles[8]->getPosition();
	pts[4] = _handles[1]->getPosition();
	pts[5] = _handles[2]->getPosition();
	pts[6] = _handles[3]->getPosition();
	pts[7] = _handles[4]->getPosition();
	pts[8] = (pts[0] + pts[3]) / 2.f;
	Vec2 out = p;
	float best = 8.f / _delegate->levelZoom();
	int found = 0;
	for (int i = 0; i < 9; i++)
	{
		const Vec2 q = fromWarp(pts[i]);
		float d = p.distance(q);
		if (order[i] == _snapIndex) d = d / 1.5f;
		if (d < best)
		{
			out = q;
			best = d;
			found = order[i];
		}
	}
	_snapIndex = found;
	return out;
}

// FUN_1401a8780: the grid snap of a control (anchor = true) / warp node point
Vec2 GJTransformControl::snapGrid(Vec2 p, bool anchor)
{
	const Vec2 cp = controlPos();
	const Vec2 world = (anchor ? p : fromWarp(p)) + cp;
	const float grid = _delegate->gridSize();
	const float yOff = std::fmod(90.f, grid);
	float limit = grid * 0.1f;
	if (5.f <= limit) limit = 5.f;
	Vec2 keep(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
	if (anchor)
	{
		const float k = 8.f / _delegate->levelZoom();
		limit = grid * 0.349999994f <= k ? grid * 0.349999994f : k;
		keep = _gridKeep;
	}
	const float gx = std::roundf(world.x / grid), gy = std::roundf((world.y - yOff) / grid);
	float dx = std::fabs(gx * grid - world.x);
	float ty = gy * grid + yOff;
	const float kx = std::fabs(keep.x - world.x) / 1.5f;
	float tx = gx * grid;
	if (kx < dx) { dx = kx; tx = keep.x; }
	keep.x = tx;
	float rx = tx;
	if (limit <= dx)
	{
		keep.x = std::numeric_limits<float>::max();
		rx = world.x;
	}
	const float ky = std::fabs(keep.y - world.y) / 1.5f;
	float dy = std::fabs(ty - world.y);
	if (ky < dy) { dy = ky; ty = keep.y; }
	keep.y = ty;
	float ry = ty;
	if (limit <= dy)
	{
		keep.y = std::numeric_limits<float>::max();
		ry = world.y;
	}
	if (anchor) _gridKeep = keep;
	const Vec2 local = Vec2(rx, ry) - cp;
	return anchor ? local : toWarp(local);
}

// FUN_1401a5880 + 0x1a82b0: the anchor at a level position, the box kept where it was
void GJTransformControl::moveAnchorTo(Vec2 world)
{
	if (!_delegate) return;
	const Vec2 before = _objects.empty() ? Vec2(0.f, 0.f) : _objects[0]->getPosition();
	_delegate->anchorPointMoved(world);
	_handles[0]->setPosition(Vec2(0.f, 0.f));
	refresh(false, true);
	refresh(false, false);
	const Vec2 after = _objects.empty() ? Vec2(0.f, 0.f) : _objects[0]->getPosition();
	_delegate->fixAnchorOffset(before - after, _objects);
	refresh(false, true);
	refresh(false, false);
}

void GJTransformControl::anchorDragged()
{
	const Vec2 world = _handles[0]->getPosition() + controlPos();
	moveAnchorTo(world);
}

bool GJTransformControl::ccTouchBegan(PointerEvent* e)
{
	if (_touchID != -1) return false;
	for (auto* m : {_menu})
		if (m->ccTouchBegan(e, nullptr))
		{
			_activeMenu = m;
			return true;
		}
	const Vec2 world = touchLevel(e);
	const Vec2 local = world - controlPos();       // (the control)
	const Vec2 warp = toWarp(local);               // (the warp node)
	Vec2 at = Vec2(0.f, 0.f);
	for (int tag = 1; tag < 13; tag++)
	{
		const Vec2 p = tag == 12 || tag == 1 ? local : warp;
		if (_handles[tag - 1]->getBoundingBox().containsPoint(p))
		{
			_hit = (short)tag;
			at = p;
			break;
		}
	}
	if (_hit == 0) return false;
	if (_delegate) _delegate->transformChangeBegin();
	const bool opposite = _anchorMode ? true : _delegate->altDown();
	if (opposite && (unsigned short)(_hit - 2) < 8 && _delegate)
	{
		_tempAnchor = true;
		int to = 1;
		switch (_hit)
		{
		case 2: to = 2; break;
		case 3: to = 1; break;
		case 4: to = 4; break;
		case 5: to = 3; break;
		case 6: to = 8; break;
		case 7: to = 7; break;
		case 8: to = 6; break;
		case 9: to = 5; break;
		}
		const Vec2 a = toWarp(_handles[0]->getPosition());
		const Vec2 tl = _handles[5]->getPosition(), br = _handles[8]->getPosition();
		const float fy = br.y - tl.y != 0.f ? (a.y - tl.y) / (br.y - tl.y) : 0.5f;
		const float fx = br.x - tl.x != 0.f ? (a.x - tl.x) / (br.x - tl.x) : 0.5f;
		_anchorFrac = Vec2(fx, fy);
		const Vec2 w = fromWarp(_handles[to]->getPosition()) + controlPos();
		moveAnchorTo(w);
		at = toWarp(touchLevel(e) - controlPos());
	}
	else
		_tempAnchor = false;
	_touchID = (int)e->getPointerId();
	_touchOffset = _handles[_hit - 1]->getPosition() - at;
	_startTL = _handles[6]->getPosition();
	_startBR = _handles[7]->getPosition();
	_startScale = Vec2(_scaleX, _scaleY);
	if (_hit == 0xc) _rotHold = _angle;
	else if (_hit == 1)
	{
		_gridKeep = Vec2(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
		_snapIndex = 0;
		snapAnchor(_handles[0]->getPosition());
	}
	return true;
}

void GJTransformControl::ccTouchMoved(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchMoved(e, nullptr);
		return;
	}
	if ((int)e->getPointerId() != _touchID) return;
	const Vec2 world = touchLevel(e);
	const Vec2 local = world - controlPos();
	const Vec2 at = _hit == 0xc || _hit == 1 ? local : toWarp(local);
	Sprite* anchor = _handles[0];
	switch (_hit)
	{
	case 1:
	{
		Vec2 p = at + _touchOffset;
		if (!GameManager::getInstance()->getGameVariable("0242"))
		{
			p = snapAnchor(p);
			if (_gridSnap && _snapIndex == 0) p = snapGrid(p, true);
		}
		anchor->setPosition(p);
		break;
	}
	case 2: case 3:
	{
		Sprite* h = _handles[_hit - 1];
		h->setPosition(at.x + _touchOffset.x, h->getPositionY());
		if (_gridSnap) h->setPosition(snapGrid(h->getPosition(), false).x, h->getPositionY());
		const float ax = toWarp(anchor->getPosition()).x;
		const float s = (_hit != 3 ? _boxMin.x : _boxMax.x) - ax;
		if (0.00999999978f < std::fabs(s))
		{
			_scaleX = (h->getPositionX() - ax) / s;
			_delegate->transformScaleXChanged(_scaleX);
		}
		break;
	}
	case 4: case 5:
	{
		Sprite* h = _handles[_hit - 1];
		h->setPosition(h->getPositionX(), at.y + _touchOffset.y);
		if (_gridSnap) h->setPosition(h->getPositionX(), snapGrid(h->getPosition(), false).y);
		const float ay = toWarp(anchor->getPosition()).y;
		const float s = (_hit != 4 ? _boxMin.y : _boxMax.y) - ay;
		if (0.00999999978f < std::fabs(s))
		{
			_scaleY = (h->getPositionY() - ay) / s;
			_delegate->transformScaleYChanged(_scaleY);
		}
		break;
	}
	case 6: case 7: case 8: case 9:
	{
		Sprite* h = _handles[_hit - 1];
		h->setPosition(at + _touchOffset);
		if (_gridSnap) h->setPosition(snapGrid(h->getPosition(), false));
		const Vec2 a = toWarp(anchor->getPosition());
		const float sx = (_hit == 7 || _hit == 9 ? _boxMax.x : _boxMin.x) - a.x;
		const float sy = (_hit == 6 || _hit == 7 ? _boxMax.y : _boxMin.y) - a.y;
		if (0.00999999978f < std::fabs(sx)) _scaleX = (h->getPositionX() - a.x) / sx;
		if (0.00999999978f < std::fabs(sy)) _scaleY = (h->getPositionY() - a.y) / sy;
		if (!_lockScale || _startScale.x == 0.f || _startScale.y == 0.f)
		{
			if (_lockScale || _delegate->shiftDown())
			{
				float v = _scaleX;
				if (std::fabs(_scaleX) < std::fabs(_scaleY)) v = _scaleY;
				_scaleX = v;
				_scaleY = v;
			}
		}
		else
			_scaleY = (_startScale.y * _scaleX) / _startScale.x;
		_delegate->transformScaleXYChanged(_scaleX, _scaleY);
		break;
	}
	case 10:
	{
		float v = at.x + _touchOffset.x;
		v = v < -100.f ? -100.f : v > 100.f ? 100.f : v;
		_handles[9]->setPosition(v, _handles[9]->getPositionY());
		_delegate->transformSkewXChanged(v * 0.449999988f);
		break;
	}
	case 11:
	{
		float v = at.y + _touchOffset.y;
		v = v < -100.f ? -100.f : v > 100.f ? 100.f : v;
		_handles[10]->setPosition(_handles[10]->getPositionX(), v);
		_delegate->transformSkewYChanged(v * 0.449999988f);
		break;
	}
	case 12:
	{
		float a = std::atan2(at.y + _touchOffset.y, at.x + _touchOffset.x);
		a = (-(a * 57.2957802f) * 100.f) / 100.f - _baseAngle;
		if (_gridSnap)
		{
			const float n = std::roundf(a / 45.f);
			if (std::fabs(n * 45.f - a) < 4.f) a = n * 45.f;
		}
		if (a != _angle)
		{
			_angle = a;
			_rotNode->setRotation(a);
			if (!_rotateMode) _delegate->transformRotationChanged(_angle);
		}
		break;
	}
	}
	refresh(false, false);
}

void GJTransformControl::ccTouchEnded(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchEnded(e, nullptr);
		_activeMenu = nullptr;
		return;
	}
	if ((int)e->getPointerId() != _touchID) return;
	bool moved = false;
	Vec2 before = Vec2(0.f, 0.f);
	if (_hit == 1)
	{
		_touchID = -1;
		if (_delegate)
		{
			_delegate->anchorPointMoved(_handles[0]->getPosition() + controlPos());
			_handles[0]->setPosition(Vec2(0.f, 0.f));
			moved = true;
			before = _objects.empty() ? Vec2(0.f, 0.f) : _objects[0]->getPosition();
		}
	}
	else if (_hit != 0)
	{
		_touchID = -1;
		if (_rotateMode && _hit == 0xc)
		{
			_hit = 0;
			bakeRotation(_angle);
			return;
		}
		if (_delegate) _delegate->transformChangeEnded();
		if (_tempAnchor && _delegate)
		{
			const Vec2 tl = _handles[5]->getPosition(), br = _handles[8]->getPosition();
			const Vec2 p((br.x - tl.x) * _anchorFrac.x + tl.x, (br.y - tl.y) * _anchorFrac.y + tl.y);
			moveAnchorTo(fromWarp(p) + controlPos());
		}
	}
	if (_hit == 10 || _hit == 11) refresh(false, true);
	_hit = 0;
	refresh(false, false);
	if (moved)
	{
		const Vec2 after = _objects.empty() ? Vec2(0.f, 0.f) : _objects[0]->getPosition();
		_delegate->fixAnchorOffset(before - after, _objects);
		refresh(false, true);
		refresh(false, false);
	}
}

// FUN_1401a7fd0
void GJTransformControl::cancelTouch()
{
	_activeMenu = nullptr;
	if (_touchID != -1)
	{
		_touchID = -1;
		_hit = 0;
		if (_delegate) _delegate->transformChangeEnded();
	}
}

// FUN_1401a8020
void GJTransformControl::setRotationValue(float v)
{
	if (_rotateMode)
	{
		bakeRotation(v);
		return;
	}
	if (v != _angle)
	{
		_angle = v;
		_rotNode->setRotation(v);
		if (_delegate) _delegate->transformRotationChanged(_angle);
	}
	refresh(false, false);
}

// FUN_1401a8090: the turn applied to the objects themselves, the control straight again
void GJTransformControl::bakeRotation(float v)
{
	if (!_delegate || _objects.empty()) return;
	auto& s = _delegate->transformSnapshot();
	_angle = 0.f;
	_rotNode->setRotation(0.f);
	s.scaleX = 1.f;
	s.scaleY = 1.f;
	s.rotX = 0.f;
	s.skewX = 0.f;
	s.skewY = 0.f;
	s.saved = 0.f;
	s.flag = false;
	s.originA = Vec2(0.f, 0.f);
	s.originB = Vec2(0.f, 0.f);
	s.scaleCtlX = 1.f;
	s.scaleCtlY = 1.f;
	s.rotY = 0.f;
	s.posA = Vec2(0.f, 0.f);
	setObjects(nullptr, _objects);
	_delegate->applyTransform(_objects, _delegate->anchorPoint(), 1.f, 1.f, -v, -v, 0.f, 0.f);
	_delegate->storeTransformStates(_objects);
	s.rotX = v;
	s.rotY = v;
	_angle = v;
	_rotNode->setRotation(v);
	refresh(false, false);
	_boxMax = _handles[6]->getPosition();
	_boxMin = _handles[7]->getPosition();
}

void GJTransformControl::onToggleLock()
{
	_lockScale = !_lockScale;
	GameManager::getInstance()->setGameVariable("0229", _lockScale);
	static_cast<Sprite*>(_lockBtn->getSprite())->setSpriteFrame(frame(_lockScale ? "warpLockOnBtn_001.png" : "warpLockOffBtn_001.png"));
}
void GJTransformControl::onToggleAnchor()
{
	_anchorMode = !_anchorMode;
	GameManager::getInstance()->setGameVariable("0188", _anchorMode);
	static_cast<Sprite*>(_anchorBtn->getSprite())->setSpriteFrame(frame(_anchorMode ? "warpAnchorOnBtn_001.png" : "warpAnchorOffBtn_001.png"));
}
void GJTransformControl::onToggleGrid()
{
	_gridSnap = !_gridSnap;
	GameManager::getInstance()->setGameVariable("0189", _gridSnap);
	static_cast<Sprite*>(_gridBtn->getSprite())->setSpriteFrame(frame(_gridSnap ? "warpGridOnBtn_001.png" : "warpGridOffBtn_001.png"));
}
void GJTransformControl::onToggleRotate()
{
	_rotateMode = !_rotateMode;
	GameManager::getInstance()->setGameVariable("0190", _rotateMode);
	static_cast<Sprite*>(_rotateBtn->getSprite())->setSpriteFrame(frame(_rotateMode ? "warpRotateOnBtn_001.png" : "warpRotateOffBtn_001.png"));
}

void GJTransformControl::keyAlign(int which)
{
	if (which == 0) onToggleLock();
	else if (which == 1) onToggleAnchor();
	else if (which == 2) onToggleGrid();
	else onToggleRotate();
}

GJTransformControl::Snapshot GJTransformControl::controlState() const
{
	Snapshot s;
	s.rotStart = _rotHold;
	s.angle = _angle;
	s.pos = _delegate->anchorPoint();
	s.handleA = _handles[9]->getPosition();
	s.handleB = _handles[10]->getPosition();
	s.scaleX = _scaleX;
	s.scaleY = _scaleY;
	return s;
}

// handleAction's Transform with a saved state: the control as it was
void GJTransformControl::restoreState(const Snapshot& s)
{
	_rotHold = s.rotStart;
	_angle = s.angle;
	_scaleX = s.scaleX;
	_scaleY = s.scaleY;
	_rotNode->setRotation(_angle);
	_handles[0]->setPosition(Vec2(0.f, 0.f));
	_handles[9]->setPosition(s.handleA);
	_handles[10]->setPosition(s.handleB);
}

// --- EditorUI's half --------------------------------------------------------------------------------------------------------

// FUN_140203340
void EditorUI::showTransformControl()
{
	if (_selectedObjects.empty() && !_selectedObject) return;
	_transformDirty = true;
	tintTransformButton(0x2f, Color32(166, 166, 166, 255));   // (0x7033dc)
	_selectionChanged = false;
	_controlsOffset = _selectedObjects.empty() ? _selectedObject->getPosition() : centerOfObjects(_selectedObjects, false);
	_transformWorld = _controlsOffset;
	_transformControl->setZoomScale(1.f / _editorLayer->gameLayerScale());
	_transformControl->setVisible(true);
	_transformControl->handleAt(0)->setPosition(Vec2(0.f, 0.f));
	updateTransformControl();
}

// 0x2032b0
void EditorUI::activateTransformControl()
{
	if (_selectedObjects.empty() && !_selectedObject) return;
	hideScaleControl();
	hideRotationControl();
	if (_transformControl->isVisible())
	{
		hideTransformControl();
		toggleSpecialEditButtons(false);
		return;
	}
	showTransformControl();
}

// 0x2034c0
void EditorUI::hideTransformControl()
{
	if (_transformControl && _transformControl->isVisible())
	{
		_transformControl->setVisible(false);
		_transformControl->cancelTouch();
		tintTransformButton(0x2f, Color32(255, 255, 255, 255));   // (0x7033e0)
	}
}

// EditorUI::updateTransformControl (0x203590)
void EditorUI::updateTransformControl()
{
	if (!_transformControl || !_transformControl->isVisible()) return;
	_snap.rotY = 0.f;
	_snap.skewY = 0.f;
	_snap.skewX = 0.f;
	_snap.rotX = 0.f;
	_snap.saved = 0.f;
	_snap.scaleX = 1.f;
	_snap.scaleY = 1.f;
	_snap.scaleCtlX = 1.f;
	_snap.scaleCtlY = 1.f;
	float r = 0.f;
	if (_transformDirty)
	{
		_transformDirty = false;
		if (_selectedObject) r = _selectedObject->getRotation();
		else if (!_selectedObjects.empty()) r = _selectedObjects[0]->getRotation();
		if (r != 0.f && !_transformControl->rotateMode())
		{
			std::vector<EdObj*> list = _selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
			storeTransformStates(list);
			applyTransform(list, _transformWorld, 1.f, 1.f, -r, -r, 0.f, 0.f);
		}
	}
	_transformControl->setObjects(_selectedObject, _selectedObjects);
	if (r != 0.f) _transformControl->setRotationValue(r);
}

void EditorUI::placeTransformControl()
{
	if (!_transformControl || !_transformControl->isVisible()) return;
	const float z = _editorLayer->gameLayerScale();
	_transformControl->setPosition(convertToNodeSpace(_editorLayer->fromGameLayer(_transformWorld)));
	_transformControl->setScale(z);
	_transformControl->setZoomScale(1.f / z);
}

// vtable +0x630: false for GameObject, EndPortalObject, PlayerObject, SmartGameObject, TextGameObject; every other class +0x57b
bool EditorUI::isRotatingObject(EdObj* o)
{
	const std::string c = o->gd->cls;
	if (c == "GameObject" || c == "EndPortalObject" || c == "SmartGameObject" || c == "TextGameObject") return false;
	return o->gd->f<bool>(0x57b);
}

// 0x1a2010 through +0x1d0: the object's start state
void EditorUI::storeTransformState(EdObj* o)
{
	gdobj::GDObj& g = *o->gd;
	GJBaseTransformState& st = transformState(o->uniqueID());
	st.pos = o->getPosition();
	st.scaleX = g.f<float>(0x488) / g.f<float>(0x528);
	st.scaleY = g.f<float>(0x48c) / g.f<float>(0x52c);
	st.rotX = g.f<float>(0x38);
	st.rotY = g.f<float>(0x3c);
}

// 0x203800
void EditorUI::storeTransformStates(const std::vector<EdObj*>& list)
{
	for (EdObj* o : list)
	{
		gdobj::updateStartPos(*o->gd);
		storeTransformState(o);
	}
}

// FUN_140200d60 (objs, centre, scale, rotation, skew): +0x350 the frame at the centre, +0x358 each object's start state in it; the
// matrix read back: scale x |(a, b)|, scale y |(c, d)|, rotation y -atan2(b, a), rotation x 90 - atan2(d, c), the position
void EditorUI::applyTransform(const std::vector<EdObj*>& objs, Vec2 center, float sx, float sy, float rx, float ry, float skX, float skY)
{
	if (center.equals(Vec2(0.f, 0.f))) center = centerOfObjects(objs, false);
	const Aff frame = nodeTransform(center, sx, sy, rx, ry, skX, skY);
	for (EdObj* o : objs)
	{
		gdobj::GDObj& g = *o->gd;
		const GJBaseTransformState& st = transformState(o->uniqueID());
		const Aff local = nodeTransform(st.pos - center, st.scaleX * g.f<float>(0x528), st.scaleY * g.f<float>(0x52c), st.rotX, st.rotY, 0.f, 0.f);
		const Aff m = concat(local, frame);
		const float yLen = std::sqrt(m.c * m.c + m.d * m.d);
		const float rotX = std::atan2(m.d, m.c) * 57.2957802f - 90.f;
		const float rotY = std::atan2(m.b, m.a) * 57.2957802f;
		const float xLen = std::sqrt(m.a * m.a + m.b * m.b);
		const float nx = (float)(int)std::roundf(xLen * 1000.f) / 1000.f;
		g.f<float>(0x40) = 0.f;
		g.f<float>(0x488) = nx;
		g.f<float>(0x3e4) = nx;
		gdobj::updateCustomScaleX(g, 1.f);
		g.f<bool>(0x350) = true;
		g.f<bool>(0x368) = true;
		const float ny = (float)(int)std::roundf(yLen * 1000.f) / 1000.f;
		g.f<float>(0x44) = 0.f;
		g.f<float>(0x48c) = ny;
		g.f<float>(0x3e8) = ny;
		gdobj::updateCustomScaleY(g, 1.f);
		g.f<bool>(0x350) = true;
		g.f<bool>(0x368) = true;
		gdobj::setRotationX(g, -rotX);
		gdobj::setRotationY(g, -rotY);
		moveObject(o, Vec2(m.tx, m.ty) - o->getPosition());
		gdobj::updateStartValues(g);
		refreshTransformed(o);
	}
}

// FUN_140200c20
void EditorUI::applyTransformFields()
{
	std::vector<EdObj*> list = _selectedObjects;
	if (list.empty())
	{
		if (!_selectedObject) return;
		list.push_back(_selectedObject);
	}
	applyTransform(list, _controlsOffset, _snap.scaleX, _snap.scaleY, _snap.rotX, _snap.rotY, _snap.skewX, _snap.skewY);
}

// FUN_1401a5ff0's first half: only the skew, at scale 1 and no turn
void EditorUI::applyAnchorOnly()
{
	std::vector<EdObj*> list = _selectedObjects;
	if (list.empty())
	{
		if (!_selectedObject) return;
		list.push_back(_selectedObject);
	}
	applyTransform(list, _controlsOffset, 1.f, 1.f, 0.f, 0.f, _snap.skewX, _snap.skewY);
}

void EditorUI::transformScaleXChanged(float v) { _snap.scaleX = v; applyTransformFields(); }
void EditorUI::transformScaleYChanged(float v) { _snap.scaleY = v; applyTransformFields(); }
void EditorUI::transformScaleXYChanged(float x, float y) { _snap.scaleX = x; _snap.scaleY = y; applyTransformFields(); }
void EditorUI::transformSkewXChanged(float v) { _snap.skewX = v; applyTransformFields(); }
void EditorUI::transformSkewYChanged(float v) { _snap.skewY = v; applyTransformFields(); }
void EditorUI::transformRotationChanged(float v) { _snap.rotX = v; _snap.rotY = v; applyTransformFields(); }
// 0x2029c0
void EditorUI::transformResetRotation()
{
	_snap.saved = _snap.rotX;
	if (_snap.rotX != 0.f)
	{
		_snap.rotX = 0.f;   // (+0x60 from the delegate: an 8-byte store, X and Y)
		_snap.rotY = 0.f;
		applyTransformFields();
	}
}
// 0x2029f0
void EditorUI::transformRestoreRotation()
{
	if (_snap.saved != 0.f)
	{
		_snap.rotX = _snap.saved;
		_snap.rotY = _snap.saved;
		applyTransformFields();
	}
}
void EditorUI::transformChangeBegin() { createUndoObject(false); }
void EditorUI::transformChangeEnded() {}

// EditorUI::anchorPointMoved (0x203990)
void EditorUI::anchorPointMoved(Vec2 world)
{
	_controlsOffset = world;
	_transformWorld = world;
}

// FUN_140203a10: the start states moved by `delta` in the frame of the transform
void EditorUI::fixAnchorOffset(Vec2 delta, const std::vector<EdObj*>& objs)
{
	const Aff frame = nodeTransform(Vec2(0.f, 0.f), _snap.scaleX, _snap.scaleY, _snap.rotX, _snap.rotY, _snap.skewX, _snap.skewY);
	const Aff inv = invert(frame);
	const Vec2 o = ::apply(frame, Vec2(0.f, 0.f)) + delta;
	const Vec2 local = ::apply(inv, o);
	for (EdObj* e : objs)
	{
		GJBaseTransformState& st = transformState(e->uniqueID());
		st.pos = st.pos + local;
	}
}

// LevelEditorLayer::handleAction 0x3f2580: the Transform undo's: with the frame +0x350 at the anchor, each object's state from where it stands
void EditorUI::rebuildTransformStates(const std::vector<EdObj*>& objs)
{
	const Aff frame = nodeTransform(_snap.posA, _snap.scaleX, _snap.scaleY, _snap.rotX, _snap.rotY, _snap.skewX, _snap.skewY);
	const Aff inv = invert(frame);
	for (EdObj* o : objs)
	{
		gdobj::GDObj& g = *o->gd;
		GJBaseTransformState& st = transformState(o->uniqueID());
		st.pos = ::apply(inv, o->getPosition()) + _snap.posA;
		st.rotX = g.f<float>(0x38) - _snap.rotX;
		st.rotY = g.f<float>(0x3c) - _snap.rotY;
		if (_snap.scaleX != 0.f && g.f<float>(0x528) != 0.f) st.scaleX = g.f<float>(0x488) / (g.f<float>(0x528) * _snap.scaleX);
		if (_snap.scaleY != 0.f && g.f<float>(0x52c) != 0.f) st.scaleY = g.f<float>(0x48c) / (g.f<float>(0x52c) * _snap.scaleY);
	}
}
