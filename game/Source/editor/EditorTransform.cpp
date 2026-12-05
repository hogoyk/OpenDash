// EditorUI's object transforms: transformObjectCall 0x1ff2d0 -> 0x1ff300, transformObject 0x1ff8c0, flipObjectsX 0x1fff00 / Y 0x2000f0, rotateObjects 0x2002e0,
// scaleObjects 0x2007d0, centre 0x2022c0, control glue 0x2025e0 .. 0x203340, rotationForSlopeNearObject 0x3f1050, GameToolbox::getRelativeOffset 0x6e8b0.
#include "EditorUI.h"
#include "EditorControls.h"
#include "ButtonSprite.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "GameObject.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include <cmath>
#include <set>

using namespace ax;

namespace
{
	const Vec2 kNoPoint(0.f, 0.f);   // (DAT_14090a7a8: (0, 0), static init 0x47b0)

	bool objectHasOffset(int id);      // FUN_1401a1a50

	// GameObject::isTrigger (0x29f1e0), its ids from running the real function: tools/gd_idset.py 0x29f1e0
	bool isGDTrigger(int id)
	{
		static const std::set<int> ids = {22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 55, 56, 57, 58, 59, 105, 744, 899, 900, 901, 915, 1006,
			1007, 1049, 1268, 1346, 1347, 1520, 1585, 1595, 1611, 1612, 1613, 1616, 1811, 1812, 1814, 1815, 1817, 1818, 1819, 1912, 1913, 1914,
			1915, 1916, 1917, 1931, 1932, 1934, 1935, 2015, 2062, 2066, 2067, 2068, 2899, 2900, 2901, 2903, 2904, 2905, 2907, 2909, 2910, 2911,
			2912, 2913, 2914, 2915, 2916, 2917, 2919, 2920, 2921, 2922, 2923, 2924, 2925, 2999, 3006, 3007, 3008, 3009, 3010, 3011, 3012, 3013,
			3014, 3015, 3016, 3017, 3018, 3019, 3020, 3021, 3022, 3023, 3024, 3029, 3030, 3031, 3033, 3600, 3602, 3603, 3604, 3605, 3606, 3607,
			3608, 3609, 3612, 3613, 3614, 3615, 3617, 3618, 3619, 3620, 3640, 3641, 3655, 3660, 3661, 3662, 3663};
		return ids.count(id) != 0;
	}

	// EditorUIRange FUN_1401a1a50's switch
	bool objectHasOffset(int id)
	{
		switch (id)
		{
		case 0xea: case 0xf5: case 0x115: case 0x123: case 0x127: case 0x12d: case 0x133: case 0x137: case 0x13d: case 0x143:
		case 0x147: case 0x149: case 0x14d: case 0x153: case 0x159: case 0x15f: case 0x163: case 0x16c: case 0x16f: case 0x174:
		case 0x1e4: case 0x1ed:
		case 0x28c: case 0x28f: case 0x290: case 0x296: case 0x297: case 0x298: case 0x29a: case 0x2a2: case 0x2aa: case 0x2ac:
		case 0x2ae: case 0x2b0: case 0x2b2: case 0x2b4: case 0x2b6: case 0x2b8: case 0x2ba: case 700: case 0x2be: case 0x2c0:
		case 0x2c2: case 0x2c4: case 0x2c6: case 0x2c8: case 0x2ca: case 0x2cc: case 0x2d7: case 0x2d9: case 0x2db: case 0x2dd:
		case 0x33c: case 0x33d: case 0x369: case 0x36e: case 0x379: case 0x37b: case 0x3f7:
		case 0x41e: case 0x437: case 0x438: case 0x439: case 0x444: case 0x448: case 0x449: case 0x44a: case 0x454: case 0x457:
		case 0x4a4: case 0x4af: case 0x53b: case 0x53e: case 0x541: case 0x6b6:
		case 0x6bc: case 0x6d0: case 0x6d2: case 0x6d4: case 0x6d6: case 0x6df: case 0x6e1: case 0x6e3: case 0x6ed: case 0x6ee:
		case 0x6ef: case 0x6f0: case 0x6f9: case 0x6fa: case 0x6fb: case 0x6fc: case 0x6fd: case 0x6fe: case 0x6ff: case 0x700:
		case 0x702: case 0x704: case 0x708: case 0x70a: case 0x70c: case 0x70e: case 0x710: case 0x712: case 0x76c: case 0x773:
			return true;
		}
		return false;
	}

	// GameToolbox::getRelativeOffset (0x6e8b0): the id's offset turned with the object
	Vec2 relativeOffset(EdObj* o, Vec2 off)
	{
		if (off.equals(Vec2(0.f, 0.f))) return off;
		const bool flipY = o->isFlipY(), flipX = o->isFlipX();
		float r = o->getRotation();
		if (std::fabs(r) == 90.f || std::fabs(r) == 270.f) std::swap(off.x, off.y);
		if (r < 0.f) r += 360.f;
		if (!flipX)
		{
			if (!flipY)
			{
				if (r == 90.f || r == 180.f)
				{
					off.y *= -1.f;
					if (r == 180.f) off.x *= -1.f;
				}
				else if (r == 270.f)
					off.x *= -1.f;
				return off;
			}
			if (r == 90.f || r == 180.f) off.x *= -1.f;
			if (r != 0.f && r != 90.f) return off;
			off.y *= -1.f;
			return off;
		}
		if (!flipY)
		{
			if (r == 0.f || r == 270.f)
			{
				off.x *= -1.f;
				if (r == 270.f) off.y *= -1.f;
			}
			else if (r == 180.f)
				off.y *= -1.f;
			return off;
		}
		if (r == 0.f || r == 90.f) off.x *= -1.f;
		if (r != 0.f && r != 270.f) return off;
		off.y *= -1.f;
		return off;
	}

	// GameObject::determineSlopeDirection (0x299320): the slope's +0x444 from flips and rotation
	int slopeDirection(EdObj* o)
	{
		const bool fx = o->isFlipX(), fy = o->isFlipY();
		const float r = (float)((int)o->getRotation() % 360);
		const bool r180 = std::fabs(r) == 180.f;
		const bool r90 = r == 90.f || r == -270.f;
		const bool r270 = r == -90.f || r == 270.f;
		const bool r0 = r == 0.f;
		if (!fx && !fy) return r0 ? 0 : r180 ? 3 : r90 ? 4 : r270 ? 5 : -1;
		if (!fx && fy) return r0 ? 1 : r180 ? 2 : r270 ? 6 : r90 ? 7 : -1;
		if (fx && !fy) return r180 ? 1 : r0 ? 2 : r90 ? 6 : r270 ? 7 : -1;
		return r180 ? 0 : r0 ? 3 : r270 ? 4 : r90 ? 5 : -1;
	}

	Rect rect1(EdObj* o)   // getObjectRect(1, 1) (vtable +0x498)
	{
		gdobj::updateStartPos(*o->gd);
		GameObject* n = o->main();
		return n ? n->gdObjectRect() : Rect(o->getPosition(), Size(0.f, 0.f));
	}

	void wrapRotation(gdobj::GDObj& g, EdObj* o)
	{
		// 0x1ff8c0's tail: a rotation at or past 360 / -360 comes back by 360, per axis
		const float rx = o->getRotationX(), ry = o->getRotationY();
		if (rx == ry)
		{
			float r = o->getRotation();
			if (360.f <= r) gdobj::setRotation(g, r - 360.f);
			else if (r <= -360.f) gdobj::setRotation(g, r + 360.f);
			return;
		}
		if (360.f <= rx) gdobj::setRotationX(g, rx - 360.f);
		else if (rx <= -360.f) gdobj::setRotationX(g, rx + 360.f);
		if (360.f <= ry) gdobj::setRotationY(g, ry - 360.f);
		else if (ry <= -360.f) gdobj::setRotationY(g, ry + 360.f);
	}
}

GJBaseTransformState& EditorUI::transformState(int uid) { return _transformStates[uid]; }

// LevelEditorLayer::rotationForSlopeNearObject (0x3f1050): the first slope in the object's rect gives the angle, -1 for none
float EditorUI::rotationForSlopeNear(EdObj* obj)
{
	const Rect r = rect1(obj);
	for (EdObj* s : _editorLayer->objectsInRect(r, true))
	{
		if (s->objectType() != 0x19) continue;
		const int dir = slopeDirection(s);
		const Size sz = (s->main() ? s->main()->gdObjectRect() : Rect()).size;   // (vtable +0x4a0)
		const int deg = (int)(std::atan(sz.height / sz.width) * 57.2957802f);
		int a = s->gd->f<bool>(0x440) ? -deg : deg;
		const bool up = dir == 1 || (((unsigned)(dir - 3) & 0xfffffffcu) == 0 && dir != 4);
		const bool add = up ? !obj->isFlipY() : obj->isFlipY();
		if (add)
		{
			a += a > 0 ? 180 : -180;
			a %= 360;
		}
		return (float)a;
	}
	return -1.f;
}

// 0x2022c0: one object -> its position; several -> the rect's centre, or the one object with +0x486 set (unless forced)
Vec2 EditorUI::centerOfObjects(const std::vector<EdObj*>& objs, bool ignoreCenterObject)
{
	if (objs.size() == 1)
	{
		gdobj::updateStartPos(*objs[0]->gd);
		return objs[0]->getPosition();
	}
	float maxX = -999999.f, maxY = -999999.f, minX = 999999.f, minY = 999999.f;
	EdObj* centre = nullptr;
	for (EdObj* o : objs)
	{
		const Rect r = rect1(o);
		if (maxX < r.getMaxX()) maxX = r.getMaxX();
		if (r.getMinX() < minX || minX == 0.f) minX = r.getMinX();
		if (maxY < r.getMaxY()) maxY = r.getMaxY();
		if (r.getMinY() < minY || minY == 0.f) minY = r.getMinY();
		if (o->gd->f<bool>(0x486))
		{
			if (centre) ignoreCenterObject = true;
			else centre = o;
		}
	}
	if (centre && !ignoreCenterObject) return Vec2((float)centre->gd->f<double>(0x3b8), (float)centre->gd->f<double>(0x3c0));
	return Vec2((maxX - minX) * 0.5f + minX, (maxY - minY) * 0.5f + minY);
}

void EditorUI::refreshTransformed(EdObj* o)
{
	_editorLayer->refreshObjectNodes(o);
	_editorLayer->syncTwin(o);
}

// 0x2021a0 / 0x202230: the position without / with the id's offset, refiled
void EditorUI::applyObjectOffset(EdObj* o, bool add)
{
	const Vec2 off = relativeOffset(o, objectOffsetFor(o->id()));
	_editorLayer->setObjectPosition(o, add ? o->getPosition() + off : o->getPosition() - off);
	_editorLayer->removeObjectFromSection(o);
	_editorLayer->addToSection(o);
}

// 0x1ff8c0
void EditorUI::transformObject(EdObj* o, int tag, bool noOffset)
{
	gdobj::GDObj& g = *o->gd;
	bool skipOffset = true;
	if (!noOffset && (!objectHasOffset(o->id()) || 1u < (unsigned)(tag - 0x25)))
	{
		const float a = std::fabs(o->getRotation());
		if ((int)a == ((int)a / 0x5a) * 0x5a && tag != 0x2c)
		{
			skipOffset = false;
			applyObjectOffset(o, false);
		}
	}
	bool turned, run = true;
	unsigned sw = 0;
	if (o->getRotationX() == o->getRotationY())
	{
		const float a = std::fabs(o->getRotation());
		turned = (int)a != ((int)a / 0x5a) * 0x5a;
		if (a == 90.f || a == 270.f)
		{
			if (tag == 0x25) sw = 1;   // (flip X on a turned object is a flip Y)
			else
			{
				if (tag == 0x26) tag = 0x25;
				sw = (unsigned)(tag - 0x25);
				if (7u < sw) run = false;
			}
		}
		else
		{
			sw = (unsigned)(tag - 0x25);
			if (7u < sw) run = false;
		}
	}
	else
	{
		turned = true;
		sw = (unsigned)(tag - 0x25);
		if (7u < sw) run = false;
	}
	if (run) switch (sw)
	{
	case 0:
	case 1:
		if (sw == 0) gdobj::setFlipX(g, !o->isFlipX());
		else gdobj::setFlipY(g, !o->isFlipY());
		if (turned)
		{
			if (o->getRotationX() == o->getRotationY()) gdobj::setRotation(g, -o->getRotation());
			else
			{
				gdobj::setRotationX(g, -o->getRotationX());
				gdobj::setRotationY(g, -o->getRotationY());
			}
		}
		if (g.f<bool>(0x4c4)) g.f<bool>(0x368) = true;   // (vtable +0x658)
		break;
	case 2:
	case 3:
	case 4:
	case 5:
	{
		const float d = sw == 2 ? 90.f : sw == 3 ? -90.f : sw == 4 ? 45.f : -45.f;
		gdobj::setRotationX(g, o->getRotationX() + d);
		gdobj::setRotationY(g, o->getRotationY() + d);
		if (std::fabs(o->getRotationX()) == 360.f) gdobj::setRotationX(g, 0.f);
		if (std::fabs(o->getRotationY()) == 360.f) gdobj::setRotationY(g, 0.f);
		break;
	}
	case 7:
	{
		const float a = rotationForSlopeNear(o);
		if (a != -1.f)
			rotateObjects(_selectedObjects, a, kNoPoint, false);
		break;
	}
	default: break;
	}
	wrapRotation(g, o);
	if (!skipOffset) applyObjectOffset(o, true);
	if (_moveAfterTransform) moveObject(o, Vec2(0.f, 0.f));
	gdobj::updateStartValues(g);
	refreshTransformed(o);
}

// 0x1fff00 / 0x2000f0: each flipped in place, then mirrored inside the group's rect
void EditorUI::flipObjects(const std::vector<EdObj*>& objs, bool yAxis)
{
	float lo = -9999.f, hi = -9999.f;
	for (EdObj* o : objs)
	{
		const Rect r = rect1(o);
		const float mx = yAxis ? r.getMaxY() : r.getMaxX(), mn = yAxis ? r.getMinY() : r.getMinX();
		if (hi < mx) hi = mx;
		if (mn < lo || lo == -9999.f) lo = mn;
		transformObject(o, yAxis ? 0x26 : 0x25, true);
	}
	for (EdObj* o : objs)
	{
		const Vec2 p = o->getPosition();
		const Vec2 to = yAxis ? Vec2(p.x, hi - (p.y - lo)) : Vec2(hi - (p.x - lo), p.y);
		moveObject(o, to - p);
	}
}

// 0x2002e0: unless `locked` (the rotation lock: each object turns in place) each object moves around the centre, then turns
void EditorUI::rotateObjects(const std::vector<EdObj*>& objs, float angle, Vec2 center, bool locked)
{
	if (!locked && center.equals(kNoPoint)) center = centerOfObjects(objs, false);
	for (EdObj* o : objs)
	{
		gdobj::GDObj& g = *o->gd;
		if (!locked)
		{
			const Vec2 d = o->getPosition() - center;
			const float len = std::sqrt(std::pow(d.y, 2.f) + std::pow(d.x, 2.f));
			const float a = std::atan2(d.y, d.x) - angle * 0.0174532924f;
			const Vec2 to = Vec2(std::cos(a), std::sin(a)) * len + center;
			moveObject(o, to - o->getPosition());
		}
		const float rx = o->getRotationX(), ry = o->getRotationY();
		if (rx == ry)
		{
			gdobj::setRotation(g, o->getRotation() + angle);
			const float r = o->getRotation();
			if (360.f <= r) gdobj::setRotation(g, r - 360.f);
			else if (r <= -360.f) gdobj::setRotation(g, r + 360.f);
		}
		else
		{
			gdobj::setRotationX(g, rx + angle);
			gdobj::setRotationY(g, ry + angle);
			g.f<bool>(0x350) = true;
			const float x = o->getRotationX();
			if (360.f <= x) gdobj::setRotationX(g, x - 360.f);
			else if (x <= -360.f) gdobj::setRotationX(g, x + 360.f);
			const float y = o->getRotationY();
			if (360.f <= y) gdobj::setRotationY(g, y - 360.f);
			else if (y <= -360.f) gdobj::setRotationY(g, y + 360.f);
		}
		gdobj::updateStartValues(g);
		refreshTransformed(o);
	}
}

// 0x2007d0: mode 0 both, 1 X only, 2 Y only. All or none: one object out of the limits (or unchanged) stops it.
void EditorUI::scaleObjects(const std::vector<EdObj*>& objs, float sx, float sy, Vec2 center, int mode, bool locked)
{
	for (EdObj* o : objs)
	{
		GJBaseTransformState& st = transformState(o->uniqueID());
		float lo = 0.25f, hi = 4.f;
		if (!_increaseScale && !isGDTrigger(o->id()))
		{
			hi = 2.f;
			lo = 0.5f;
		}
		bool checkY = true;
		if (mode != 2)
		{
			const float v = (float)(int)std::roundf(sx * st.scaleX * 100.f) / 100.f;
			if (v < lo || hi < v) return;
			if (v * o->gd->f<float>(0x528) == o->gd->f<float>(0x488)) return;
			checkY = mode != 1;
		}
		if (checkY)
		{
			const float v = (float)(int)std::roundf(sy * st.scaleY * 100.f) / 100.f;
			if (v < lo || hi < v) return;
			if (v * o->gd->f<float>(0x52c) == o->gd->f<float>(0x48c)) return;
		}
	}
	if (center.equals(kNoPoint)) center = centerOfObjects(objs, false);
	for (EdObj* o : objs)
	{
		gdobj::GDObj& g = *o->gd;
		GJBaseTransformState& st = transformState(o->uniqueID());
		const float nx = st.scaleX * g.f<float>(0x528) * sx;
		const float ny = st.scaleY * g.f<float>(0x52c) * sy;
		Vec2 d = o->getPosition() - center;
		if (mode != 2) d.x = d.x * (nx / g.f<float>(0x488));
		if (mode != 1) d.y = d.y * (ny / g.f<float>(0x48c));
		const Vec2 to = center + d;
		if (mode != 2) setObjectScaleX(o, nx);
		if (mode != 1) setObjectScaleY(o, ny);
		if (!locked) moveObject(o, to - o->getPosition());
		gdobj::updateStartValues(g);
		refreshTransformed(o);
	}
}

// +0x40 = 0, m_scaleX and the start scale = roundf(v * 1000) / 1000, updateCustomScaleX(1), +0x350, +0x368
void EditorUI::setObjectScaleX(EdObj* o, float v)
{
	gdobj::GDObj& g = *o->gd;
	const float r = (float)(int)std::roundf(v * 1000.f) / 1000.f;
	g.f<float>(0x40) = 0.f;
	g.f<float>(0x488) = r;
	g.f<float>(0x3e4) = r;
	gdobj::updateCustomScaleX(g, 1.f);
	g.f<bool>(0x350) = true;
	g.f<bool>(0x368) = true;
}

void EditorUI::setObjectScaleY(EdObj* o, float v)
{
	gdobj::GDObj& g = *o->gd;
	const float r = (float)(int)std::roundf(v * 1000.f) / 1000.f;
	g.f<float>(0x44) = 0.f;
	g.f<float>(0x48c) = r;
	g.f<float>(0x3e8) = r;
	gdobj::updateCustomScaleY(g, 1.f);
	g.f<bool>(0x350) = true;
	g.f<bool>(0x368) = true;
}

// 0x1ff300
void EditorUI::transformObjectCall(int tag)
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	createUndoObject(false);
	if (!_selectedObjects.empty())
	{
		if (tag == 0x25) { flipObjects(_selectedObjects, false); return; }
		if (tag == 0x26) { flipObjects(_selectedObjects, true); return; }
	}
	const float a = tag == 0x27 ? 90.f : tag == 0x28 ? -90.f : tag == 0x29 ? 45.f : tag == 0x2a ? -45.f : 0.f;
	if (_selectedObjects.empty() || a == 0.f)
	{
		if (tag == 0x2c)
		{
			float slope = -1.f;
			if (_selectedObjects.empty())
			{
				if (!_selectedObject) return;
				slope = rotationForSlopeNear(_selectedObject);
			}
			else
				for (EdObj* o : _selectedObjects)
				{
					slope = rotationForSlopeNear(o);
					if (slope != -1.f) break;
				}
			if (slope == -1.f) return;
			rotateObjects(_selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects, slope, kNoPoint, false);
		}
		else if (_selectedObjects.empty())
		{
			EdObj* o = _selectedObject;
			if ((objectHasOffset(o->id()) && (unsigned)(tag - 0x27) < 4u) || o->id() == 0xb54) _moveAfterTransform = true;
			transformObject(o, tag, false);
			_moveAfterTransform = false;
		}
		else
			for (EdObj* o : std::vector<EdObj*>(_selectedObjects)) transformObject(o, tag, false);
	}
	else
		rotateObjects(_selectedObjects, a, kNoPoint, false);
}

// --- the rotation control -----------------------------------------------------------------------------------------------

// 0x2025e0: shown at the object (several: their centre, +0x330), turned back to 0. Shown already: only when the selection
// changed (+0x338) is it placed again.
void EditorUI::activateRotationControl()
{
	if (_selectedObjects.empty() && !_selectedObject) return;
	if (_rotationControl->isVisible() && !_selectionChanged) return;
	hideTransformControl();
	_selectionChanged = false;
	if (_selectedObjects.empty())
		_rotationWorld = _selectedObject->getPosition();
	else
	{
		_controlsOffset = centerOfObjects(_selectedObjects, false);
		_rotationWorld = _controlsOffset;
	}
	_rotationControl->setAngle(0.f);
	_rotationControl->setVisible(true);
}

// 0x202720
void EditorUI::hideRotationControl()
{
	_rotationTouchID = -1;
	if (_rotationControl && _rotationControl->isVisible())
	{
		_rotationControl->setVisible(false);
		_rotationControl->finishTouch();
		_rotationControl->detachInput();
	}
}

void EditorUI::angleChangeBegin() { createUndoObject(false); }

// 0x2027a0: one object turns in place; a selection around +0x330
void EditorUI::angleChanged(float delta, bool locked)
{
	if (_selectedObject)
	{
		EdObj* o = _selectedObject;
		gdobj::GDObj& g = *o->gd;
		if (o->getRotationX() == o->getRotationY()) gdobj::setRotation(g, o->getRotation() + delta);
		else
		{
			gdobj::setRotationX(g, o->getRotationX() + delta);
			gdobj::setRotationY(g, o->getRotationY() + delta);
		}
		gdobj::updateStartValues(g);
		refreshTransformed(o);
	}
	else if (!_selectedObjects.empty())
		rotateObjects(_selectedObjects, delta, _controlsOffset, locked);
}

// --- the scale control --------------------------------------------------------------------------------------------------

// 0x202a20: a transform button's colour by tag
void EditorUI::tintTransformButton(int tag, Color32 c)
{
	auto it = _transformButtons.find(tag);
	if (it == _transformButtons.end()) return;
	if (auto* bs = dynamic_cast<ButtonSprite*>(it->second->getSprite())) bs->setColor(c);
}

// 0x202bc0: the scale buttons; the same button again closes it
void EditorUI::activateScaleControl(Node* sender)
{
	if (_selectedObjects.empty() && !_selectedObject) return;
	hideTransformControl();
	if (_scaleControl->isVisible())
	{
		const int tag = sender->getTag();
		const int current = _scaleControl->_tag;
		hideScaleControl();
		if (tag == current) return;
	}
	if (_scaleControl->isVisible() && !_selectionChanged) return;
	tintTransformButton(sender->getTag(), Color32(166, 166, 166, 255));   // (0x7033dc)
	_selectionChanged = false;
	_controlsOffset = _selectedObjects.empty() ? _selectedObject->getPosition() : centerOfObjects(_selectedObjects, false);
	_scaleControl->_tag = sender->getTag();
	_scaleWorld = _controlsOffset + Vec2(0.f, 40.f);
	_scaleControl->setVisible(true);
	updateScaleControl();
}

// 0x202dd0
void EditorUI::hideScaleControl()
{
	if (!_scaleControl) return;
	if (_scaleControl->isVisible())
	{
		_scaleControl->setVisible(false);
		_scaleControl->finishTouch();
		_scaleControl->detachInputs();
		_scaleControl->_upperBound = 2.f;
		_scaleControl->_lowerBound = 0.5f;
	}
	tintTransformButton(_scaleControl->_tag, Color32(255, 255, 255, 255));   // (0x7033e0)
	_scaleControl->_tag = 0;
}

// 0x202e80 (vtable +0x1b0 slot 5): the limits (+0x2e3 gv 0112 "Increase Scale": 0.25 .. 4; else all triggers or id 747 up to 4,
// 0.5 .. 2 otherwise), the values
void EditorUI::updateScaleControl()
{
	if (!_scaleControl || !_scaleControl->isVisible()) return;
	bool triggers = false;
	if (!_selectedObject)
	{
		if (!_selectedObjects.empty())
		{
			triggers = true;
			for (EdObj* o : _selectedObjects)
				if (!isGDTrigger(o->id())) { triggers = false; break; }
		}
	}
	else
		triggers = isGDTrigger(_selectedObject->id());
	if (!_increaseScale)
	{
		_scaleControl->_lowerBound = 0.5f;
		_scaleControl->_upperBound = (!triggers && (!_selectedObject || _selectedObject->id() != 0x2eb)) ? 2.f : 4.f;
	}
	else
	{
		_scaleControl->_upperBound = 4.f;
		_scaleControl->_lowerBound = 0.25f;
	}
	_scaleControl->loadValues(_selectedObject, _selectedObjects);
}

void EditorUI::scaleChangeBegin() { createUndoObject(false); }

// 0x202ff0
void EditorUI::scaleXChanged(float value, bool locked)
{
	if (EdObj* o = _selectedObject)
	{
		setObjectScaleX(o, value * o->gd->f<float>(0x528));
		gdobj::updateStartValues(*o->gd);
		refreshTransformed(o);
	}
	else if (!_selectedObjects.empty())
		scaleObjects(_selectedObjects, value, 1.f, _controlsOffset, 1, locked);
}

// 0x2030f0
void EditorUI::scaleYChanged(float value, bool locked)
{
	if (EdObj* o = _selectedObject)
	{
		setObjectScaleY(o, value * o->gd->f<float>(0x52c));
		gdobj::updateStartValues(*o->gd);
		refreshTransformed(o);
	}
	else if (!_selectedObjects.empty())
		scaleObjects(_selectedObjects, 1.f, value, _controlsOffset, 2, locked);
}

// 0x2031f0
void EditorUI::scaleXYChanged(float x, float y, bool locked)
{
	if (_selectedObject)
	{
		scaleXChanged(x, locked);
		scaleYChanged(y, locked);
	}
	else if (!_selectedObjects.empty())
		scaleObjects(_selectedObjects, x, y, _controlsOffset, 0, locked);
}

// --- placement ----------------------------------------------------------------------------------------------------------

// GD: children of the game layer, scale 1 / zoom. Here: the same screen position, scale 1.
void EditorUI::placeControls()
{
	if (_rotationControl && _rotationControl->isVisible()) _rotationControl->setPosition(convertToNodeSpace(_editorLayer->fromGameLayer(_rotationWorld)));
	if (_scaleControl && _scaleControl->isVisible()) _scaleControl->setPosition(convertToNodeSpace(_editorLayer->fromGameLayer(_scaleWorld)));
	placeTransformControl();
}

void EditorUI::moveControls(Vec2 delta)
{
	if (_rotationControl && _rotationControl->isVisible()) _rotationWorld += delta;
	if (_scaleControl && _scaleControl->isVisible()) _scaleWorld += delta;
	// (ccTouchMoved / Ended 0x1c0500 / 0x1c0cf0: control + delta, then FUN_1401a5880)
	if (_transformControl && _transformControl->isVisible())
	{
		_transformWorld += delta;
		_controlsOffset += delta;
		_transformControl->anchorDragged();
	}
}

void EditorUI::visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags)
{
	placeControls();
	Layer::visit(renderer, parentTransform, parentFlags);
}

// (GJTransformControl: next)

// --- the music button ---------------------------------------------------------------------------------------------------

// EditorUI::updatePlaybackBtn (0x1b4630)
void EditorUI::updatePlaybackBtn()
{
	const bool idle = _editorLayer->playbackMode() == 0;
	if (auto* s = dynamic_cast<Sprite*>(_playbackBtn->getSprite()))
		s->setSpriteFrame(SpriteFrameCache::getInstance()->getSpriteFrameByName(_musicOn && idle ? "GJ_stopMusicBtn_001.png" : "GJ_playMusicBtn_001.png"));
	_playbackBtn->setEnabled(idle);
	if (Node* s = _playbackBtn->getSprite())
	{
		s->setColor(idle ? Color32(255, 255, 255, 255) : Color32(166, 166, 166, 255));
		s->setOpacity(idle ? 255 : 0xaf);
	}
	_musicPlaying = _musicOn && idle;
}

// EditorUI::onPlayback (0x1b4170): from the view's left edge (0 when that is under 20), the song at that time; again stops it.
void EditorUI::onPlayback()
{
	if (_paused || _editorLayer->playbackMode() != 0) return;
	LevelEditorLayer& L = *_editorLayer;
	if (!_musicOn)
	{
		float x = L.toGameLayer(Vec2(0.f, 0.f)).x;
		if (x - -30.f < 50.f) x = 0.f;
		_musicStart = L.timeAtX(x);
		L._updateTimeMarkers = true;
		L.startEditorMusic(_musicStart);
	}
	else
		L.stopEditorMusic();
	_musicOn = !_musicOn;
	updatePlaybackBtn();
}

float EditorUI::musicTime() const { return _musicStart + _editorLayer->editorMusicElapsed(); }
