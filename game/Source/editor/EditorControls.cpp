// See EditorControls.h. Offsets in the comments are GD's (the touch handlers' decomp offsets + 0x140).
#include "EditorControls.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "Slider.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"
#include <fmt/format.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace ax;

namespace
{
	// CCMenu::setTouchEnabled(false): the control forwards the touches itself
	struct MenuAccess : ax::Menu
	{
		static void listenerOff(ax::Menu* m) { static_cast<MenuAccess*>(m)->_pointerListener->setEnabled(false); }
	};

	SpriteFrame* frame(const char* name) { return SpriteFrameCache::getInstance()->getSpriteFrameByName(name); }

	// 0x1a2090: the first menu that takes the touch is remembered
	ax::Menu* menusBegan(std::vector<ax::Menu*>& menus, PointerEvent* e)
	{
		for (auto* m : menus)
			if (m->ccTouchBegan(e, nullptr)) return m;
		return nullptr;
	}

	Vec2 location(PointerEvent* e) { return GDMenu::pointerToWorld(e); }

	// the number field the controls share: CCTextInputNode(48, 19.2, "", bigFont), max scale 0.48, max width 48, the field's
	// own label hidden, on a square02_small (0, 0, 40, 40) 80 x 32 scale 0.625 opacity 90 at z -1
	GDTextInput* numberInput(int limit, const char* chars)
	{
		auto* in = GDTextInput::create(48.f, 19.2f, "", "bigFont.fnt");
		in->setMaxLabelScale(0.48f);
		in->setMaxLabelWidth(48.f);
		in->setCharLimit(limit);
		in->setAllowedChars(chars);
		auto* bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
		bg->setContentSize(Size(80.f, 32.f));
		bg->setScale(0.625f);
		bg->setOpacity(0x5a);
		in->addChild(bg, -1);
		return in;
	}
}

// --- GJRotationControl --------------------------------------------------------------------------------------------------

GJRotationControl* GJRotationControl::create(EditorUI* delegate)
{
	auto* r = new GJRotationControl();
	if (r->initControl(delegate))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

bool GJRotationControl::initControl(EditorUI* delegate)
{
	if (!Layer::init()) return false;
	_delegate = delegate;
	setIgnoreAnchorPointForPosition(true);
	setAnchorPoint(Vec2(0.f, 0.f));

	// draw 0x1a2e70: ccDrawCircle((0, 0), 60, 0, 80 segments), white alpha 50, under the children
	auto* circle = DrawNode::create();
	circle->drawCircle(Vec2(0.f, 0.f), 60.f, 0.f, 0x50, false, Color(1.f, 1.f, 1.f, 50.f / 255.f));
	addChild(circle, -1);

	_handle = Sprite::createWithSpriteFrameName("GJ_rotationControlBtn01_001.png");
	addChild(_handle, 1);

	_lockBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpLockOffBtn_001.png"), [this](Node*) { onToggleLock(); });
	auto* lockMenu = GDMenu::createWithItems({_lockBtn});
	lockMenu->setPosition(Vec2(110.f, 35.f));
	addChild(lockMenu, 3);
	MenuAccess::listenerOff(lockMenu);
	_menus.push_back(lockMenu);

	_input = numberInput(7, "0123456789.-");
	_input->setPosition(Vec2(110.f, 0.f));
	addChild(_input, 2);

	auto* upd = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	upd->setScale(0.4f);
	_updateBtn = MenuItemSpriteExtra::create(upd, [this](Node*) { onUpdateValue(); });
	_updateBtn->setPosition(Vec2(151.f, 0.f));
	auto* menu = GDMenu::create();
	menu->setPosition(Vec2(0.f, 0.f));
	menu->addChild(_updateBtn);
	addChild(menu, 3);
	MenuAccess::listenerOff(menu);
	_menus.push_back(menu);

	setAngle(0.f);
	return true;
}

void GJRotationControl::detachInput()
{
	if (_input) _input->detach();
}

void GJRotationControl::updateAngleLabel(float angle)
{
	if (_input && !_input->isAttached()) _input->setString(fmt::format("{:.2f}", angle));
}

void GJRotationControl::setAngle(float angle)
{
	_startAngle = angle;
	_angle = angle;
	const float a = -angle * 0.0174532924f;
	_handlePos = Vec2(std::cos(a) * 60.f, std::sin(a) * 60.f);
	_handle->setPosition(_handlePos);
	updateAngleLabel(_angle);
}

void GJRotationControl::onToggleLock()
{
	_locked = !_locked;
	static_cast<Sprite*>(_lockBtn->getSprite())->setSpriteFrame(frame(_locked ? "warpLockOnBtn_001.png" : "warpLockOffBtn_001.png"));
}

// 0x1a2640: an empty field gives the old angle back; else the typed angle in (-180, 180] as one change from the current one
void GJRotationControl::onUpdateValue()
{
	if (!_input) return;
	const std::string text = _input->getString();
	_input->detach();
	if (text.empty())
	{
		updateAngleLabel(_angle);
		return;
	}
	float v = std::fmod((float)std::atof(text.c_str()), 360.f);
	if (v <= 180.f)
	{
		if (v <= -180.f) v += 360.f;
	}
	else
		v += -360.f;
	float d = v - _angle;
	if (d <= 180.f)
	{
		if (d <= -180.f) d += 360.f;
	}
	else
		d += -360.f;
	if (d != 0.f && _delegate)
	{
		_delegate->angleChangeBegin();
		_delegate->angleChanged(d, false);
		_delegate->angleChangeEnded();
	}
	setAngle(v);
}

bool GJRotationControl::ccTouchBegan(PointerEvent* e)
{
	if (_touchID != -1) return false;
	_activeMenu = menusBegan(_menus, e);
	if (!_activeMenu)
	{
		if (_input->isVisible() && _input->hitTest(location(e))) return true;
		_input->detach();
		const Vec2 p = convertToNodeSpace(location(e));
		if (24.f <= p.distance(_handlePos)) return false;
		_startAngle = _angle;
		_touchOffset = p - _handlePos;
		_touchID = e->getPointerId();
		if (_delegate) _delegate->angleChangeBegin();
		_handle->setSpriteFrame(frame("GJ_rotationControlBtn02_001.png"));
	}
	return true;
}

void GJRotationControl::ccTouchMoved(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchMoved(e, nullptr);
		return;
	}
	if (_touchID != e->getPointerId()) return;
	const Vec2 p = convertToNodeSpace(location(e));
	const float a = std::atan2((p.y - 0.f) - _touchOffset.y, (p.x - 0.f) - _touchOffset.x);
	_handlePos = Vec2(std::cos(a) * 60.f + 0.f, std::sin(a) * 60.f + 0.f);
	_handle->setPosition(_handlePos);
	const float v = std::roundf(-(a * 57.2957802f) * 1000.f) / 1000.f;
	const float old = _angle;
	if (v != old)
	{
		_angle = v;
		updateAngleLabel(v);
		if (_delegate) _delegate->angleChanged(_angle - old, _locked);
	}
}

void GJRotationControl::ccTouchEnded(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchEnded(e, nullptr);
		_activeMenu = nullptr;
		return;
	}
	if (_touchID == e->getPointerId()) finishTouch();
}

void GJRotationControl::finishTouch()
{
	if (_activeMenu) _activeMenu->ccTouchCancelled(nullptr, nullptr);
	_activeMenu = nullptr;
	if (_touchID != -1)
	{
		_touchID = -1;
		_handle->setSpriteFrame(frame("GJ_rotationControlBtn01_001.png"));
		if (_delegate) _delegate->angleChangeEnded();
	}
}

// --- GJScaleControl -----------------------------------------------------------------------------------------------------

GJScaleControl* GJScaleControl::create(EditorUI* delegate)
{
	auto* r = new GJScaleControl();
	if (r->initControl(delegate))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

GDTextInput* GJScaleControl::makeInput(Vec2 pos, int tag, MenuItemSpriteExtra** btn)
{
	auto* in = numberInput(6, "0123456789.");
	in->setPosition(pos + Vec2(0.f, 0.f));
	addChild(in, 2);
	auto* s = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	s->setScale(0.4f);
	auto* it = MenuItemSpriteExtra::create(s, [this](Node* n) { onUpdateValue(n); });
	it->setTag(tag);
	it->setPosition(pos + Vec2(41.f, 0.f));
	_inputMenu->addChild(it);
	*btn = it;
	return in;
}

bool GJScaleControl::initControl(EditorUI* delegate)
{
	if (!Layer::init()) return false;
	_delegate = delegate;
	setIgnoreAnchorPointForPosition(true);
	setAnchorPoint(Vec2(0.f, 0.f));

	_lockBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("warpLockOffBtn_001.png"), [this](Node*) { onToggleLock(); });
	auto* lockMenu = GDMenu::createWithItems({_lockBtn});
	addChild(lockMenu, 3);
	MenuAccess::listenerOff(lockMenu);
	_menus.push_back(lockMenu);

	auto makeSlider = [this](Vec2 pos) {
		auto* s = Slider::create([](SliderThumb*) {}, "slidergroove_02.png", "GJ_moveBtn.png", "GJ_moveSBtn.png", 0.8f);
		s->setBarVisibility(false);
		addChild(s, 2);
		MenuAccess::listenerOff(s->_touchLogic);
		s->setPosition(pos);
		return s;
	};
	_sliderX = makeSlider(Vec2(0.f, 0.f));
	_sliderY = makeSlider(_sliderX->getPosition() + Vec2(0.f, 60.f));
	_sliderXY = makeSlider(_sliderX->getPosition());
	_touchID = -1;

	_inputMenu = GDMenu::create();
	_inputMenu->setPosition(Vec2(0.f, 0.f));
	addChild(_inputMenu, 4);
	MenuAccess::listenerOff(_inputMenu);
	_menus.push_back(_inputMenu);

	const Vec2 ax = _sliderX->getPosition() + Vec2(14.f, 30.f);
	const Vec2 ay = _sliderY->getPosition() + Vec2(14.f, 30.f);
	const Vec2 az = _sliderXY->getPosition() + Vec2(14.f, 30.f);
	auto label = [this](const char* text, Vec2 at) {
		auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
		l->setScale(0.6f);
		l->setAnchorPoint(Vec2(1.f, 0.5f));
		addChild(l);
		l->setPosition(at + Vec2(-30.f, 0.f));
		return l;
	};
	_labelX = label("ScaleX:", ax);
	_inputX = makeInput(ax, 0, &_btnX);
	_labelY = label("ScaleY:", ay);
	_inputY = makeInput(ay, 1, &_btnY);
	_labelXY = label("Scale:", az);
	_inputXY = makeInput(az, 2, &_btnXY);
	return true;
}

float GJScaleControl::toSlider(float v) const
{
	float k = (v - _lowerBound) / (_upperBound - _lowerBound);
	if (k > 1.f) k = 1.f;
	if (k < 0.f) k = 0.f;
	return k;
}

// the code's CCString::createWithFormat("%.02f", (upper - lower) * value + lower)->floatValue()
float GJScaleControl::sliderValue(Slider* s) const
{
	char b[64];
	snprintf(b, sizeof b, "%.02f", (double)((_upperBound - _lowerBound) * s->getValue() + _lowerBound));
	return (float)std::atof(b);
}

void GJScaleControl::updateLabelX(float v)
{
	if (_inputX && !_inputX->isAttached()) _inputX->setString(fmt::format("{:.2f}", v));
}
void GJScaleControl::updateLabelY(float v)
{
	if (_inputY && !_inputY->isAttached()) _inputY->setString(fmt::format("{:.2f}", v));
}
void GJScaleControl::updateLabelXY(float v)
{
	if (_inputXY && !_inputXY->isAttached()) _inputXY->setString(fmt::format("{:.2f}", v));
}

void GJScaleControl::onToggleLock()
{
	_locked = !_locked;
	static_cast<Sprite*>(_lockBtn->getSprite())->setSpriteFrame(frame(_locked ? "warpLockOnBtn_001.png" : "warpLockOffBtn_001.png"));
}

void GJScaleControl::detachInputs()
{
	if (_inputX) _inputX->detach();
	if (_inputY) _inputY->detach();
	if (_inputXY) _inputXY->detach();
}

bool GJScaleControl::applyAttachedInput()
{
	if (_inputX && _inputX->isAttached()) { onUpdateValue(_btnX); return true; }
	if (_inputY && _inputY->isAttached()) { onUpdateValue(_btnY); return true; }
	if (_inputXY && _inputXY->isAttached()) { onUpdateValue(_btnXY); return true; }
	return false;
}

void GJScaleControl::finishTouch()
{
	if (_activeMenu) _activeMenu->ccTouchCancelled(nullptr, nullptr);
	_activeMenu = nullptr;
	if (_touchID != -1)
	{
		_touchID = -1;
		if (_delegate) _delegate->scaleChangeEnded();
	}
}

void GJScaleControl::loadValues(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs)
{
	const float none = -1.f, mixed = -2.f;
	_flag = true;
	float vx = none, vy = none;
	if (objs.empty())
	{
		if (obj)
		{
			vx = obj->gd->f<float>(0x488) / obj->gd->f<float>(0x528);
			vy = obj->gd->f<float>(0x48c) / obj->gd->f<float>(0x52c);
			_sliderX->setValue(toSlider(vx));
			_sliderY->setValue(toSlider(vy));
		}
	}
	else
	{
		float fx = none, fy = none;
		for (auto* o : objs)
		{
			auto& st = _delegate->transformState(o->uniqueID());
			const float a = o->gd->f<float>(0x488) / o->gd->f<float>(0x528);
			const float b = o->gd->f<float>(0x48c) / o->gd->f<float>(0x52c);
			float nx = a, ny = b;
			if (fx != none && (nx = fx, fx != a)) nx = mixed;
			if (fy != none && (ny = fy, fy != b)) ny = mixed;
			st.scaleX = a;
			st.scaleY = b;
			fx = nx;
			fy = ny;
		}
		vx = fx == mixed ? 1.f : fx;
		vy = fy == mixed ? 1.f : fy;
		for (auto* o : objs)
		{
			auto& st = _delegate->transformState(o->uniqueID());
			st.pos = o->getPosition();
			st.scaleX = o->gd->f<float>(0x488) / o->gd->f<float>(0x528);
			st.scaleY = o->gd->f<float>(0x48c) / o->gd->f<float>(0x52c);
			st.rotX = o->getRotationX();
			st.rotY = o->getRotationY();
			st.scaleY /= vy;
			st.scaleX /= vx;
		}
		_sliderX->setValue(toSlider(vx));
		_sliderY->setValue(toSlider(vy));
	}
	const float vm = vx <= vy ? vy : vx;
	_sliderXY->setValue(toSlider(vm));
	updateLabelX(vx);
	updateLabelY(vy);
	updateLabelXY(vm);
	_valueX = vx;
	_valueY = vy;
	const bool both = _tag == 0x2e;
	_sliderXY->setVisible(!both);
	_labelXY->setVisible(!both);
	_inputXY->setVisible(!both);
	_btnXY->setVisible(!both);
	_sliderX->setVisible(both);
	_labelX->setVisible(both);
	_inputX->setVisible(both);
	_btnX->setVisible(both);
	_sliderY->setVisible(both);
	_labelY->setVisible(both);
	_inputY->setVisible(both);
	_btnY->setVisible(both);
	// the lock button 60 above the top slider (its menu is the item's parent)
	_lockBtn->getParent()->setPosition((both ? _sliderY : _sliderXY)->getPosition() + Vec2(0.f, 60.f));
}

bool GJScaleControl::ccTouchBegan(PointerEvent* e)
{
	if (_touchID != -1) return false;
	_activeMenu = menusBegan(_menus, e);
	if (_activeMenu) return true;
	const Vec2 p = location(e);
	if (_inputX->isVisible() && _inputX->hitTest(p)) return true;
	if (_inputY->isVisible() && _inputY->hitTest(p)) return true;
	if (_inputXY->isVisible() && _inputXY->hitTest(p)) return true;
	detachInputs();
	// (GD calls each slider's own touch began in the order X, Y, XY; a hidden slider's thumb takes no touch)
	auto began = [&](Slider* s) { return s->isVisible() && s->_touchLogic->ccTouchBegan(e, nullptr); };
	if (began(_sliderX))
	{
		_touchID = e->getPointerId();
		_valueX = sliderValue(_sliderX);
		if (_delegate) _delegate->scaleChangeBegin();
		_sliderIdx = 0;
		return true;
	}
	if (began(_sliderY))
	{
		_touchID = e->getPointerId();
		_valueY = sliderValue(_sliderY);
		if (_delegate) _delegate->scaleChangeBegin();
		_sliderIdx = 1;
		return true;
	}
	if (began(_sliderXY))
	{
		_touchID = e->getPointerId();
		if (_delegate) _delegate->scaleChangeBegin();
		_sliderIdx = 2;
		return true;
	}
	return false;
}

void GJScaleControl::ccTouchMoved(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchMoved(e, nullptr);
		return;
	}
	if (_touchID != e->getPointerId()) return;
	Slider* s = _sliderIdx == 0 ? _sliderX : _sliderIdx == 1 ? _sliderY : _sliderXY;
	const float before = s->getValue();
	s->_touchLogic->ccTouchMoved(e, nullptr);
	float v = sliderValue(s);
	// +0x1c8 (set by loadValues): 0.97 .. 1.03 snaps to 1
	if (_flag && 0.970000029f < v && v < 1.02999997f)
	{
		s->setValue(toSlider(1.f));
		v = 1.f;
	}
	bool same = false;
	float x = v, y = v;
	if (_sliderIdx == 2)
	{
		if (_valueX != _valueY)
		{
			if (_valueX <= _valueY)
				x = (float)(int)std::roundf((v / _valueY) * _valueX * 100.f) / 100.f;
			else
				y = (float)(int)std::roundf((v / _valueX) * _valueY * 100.f) / 100.f;
		}
		same = x == _lastX || y == _lastY;
	}
	const short idx = _sliderIdx;
	if (idx == 2)
	{
		const float hi = x <= y ? y : x;
		const float lo = y <= x ? y : x;
		if ((_upperBound <= hi && hi != _upperBound) || lo < _lowerBound || same)
		{
			s->setValue(before);
			return;
		}
	}
	_lastX = x;
	_lastY = y;
	if (_delegate)
	{
		if (idx == 0) _delegate->scaleXChanged(x, _locked);
		else if (idx == 1) _delegate->scaleYChanged(y, _locked);
		else _delegate->scaleXYChanged(x, y, _locked);
	}
	float m;
	if (idx == 0)
	{
		m = x <= _valueY ? _valueY : x;
		updateLabelX(x);
	}
	else if (idx == 1)
	{
		m = _valueX <= y ? y : _valueX;
		updateLabelY(y);
	}
	else
	{
		m = x <= y ? y : x;
		updateLabelX(x);
		updateLabelY(y);
	}
	updateLabelXY(m);
	if (idx == 2)
	{
		_sliderX->setValue(toSlider(x));
		_sliderY->setValue(toSlider(y));
	}
	else
		_sliderXY->setValue(toSlider(m));
}

void GJScaleControl::ccTouchEnded(PointerEvent* e)
{
	if (_activeMenu)
	{
		_activeMenu->ccTouchEnded(e, nullptr);
		_activeMenu = nullptr;
		return;
	}
	if (_touchID != e->getPointerId()) return;
	Slider* s = _sliderXY;
	if (_sliderIdx == 0)
	{
		_valueX = sliderValue(_sliderX);
		s = _sliderX;
	}
	else if (_sliderIdx == 1)
	{
		_valueY = sliderValue(_sliderY);
		s = _sliderY;
	}
	s->_touchLogic->ccTouchEnded(e, nullptr);
	finishTouch();
}

// 0x1a4990
void GJScaleControl::onUpdateValue(Node* sender)
{
	if (!_delegate) return;
	const int tag = sender->getTag();
	GDTextInput* in = tag == 0 ? _inputX : tag == 1 ? _inputY : _inputXY;
	if (!in) return;
	const std::string text = in->getString();
	if (text.empty())
	{
		in->detach();
		updateLabelX(_valueX);
		updateLabelY(_valueY);
		updateLabelXY(_valueX <= _valueY ? _valueY : _valueX);
		return;
	}
	float v = (float)std::atof(text.c_str());
	if (_upperBound < v) v = _upperBound;
	if (v < _lowerBound) v = _lowerBound;
	in->detach();
	_delegate->scaleChangeBegin();
	if (tag == 0)
	{
		_delegate->scaleXChanged(v, false);
		_valueX = v;
	}
	else if (tag == 1)
	{
		_delegate->scaleYChanged(v, false);
		_valueY = v;
	}
	else
	{
		_delegate->scaleXYChanged(v, v, false);
		_valueY = v;
		_valueX = v;
	}
	_delegate->scaleChangeEnded();
	const float m = _valueX <= _valueY ? _valueY : _valueX;
	_sliderX->setValue(toSlider(_valueX));
	_sliderY->setValue(toSlider(_valueY));
	_sliderXY->setValue(toSlider(m));
	updateLabelX(_valueX);
	updateLabelY(_valueY);
	updateLabelXY(m);
}
