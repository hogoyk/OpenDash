// GD 2.2091's object controls: GJRotationControl (init 0x1a2140), GJScaleControl (0x1a2ef0), GJTransformControl (0x1a4fb0).
// Children of the EditorUI (EditorUI::placeControls), not of the game layer; touches forwarded by EditorUI::ccTouchBegan / Moved / Ended.
#pragma once
#include <vector>
#include "axmol/2d/Layer.h"
#include "axmol/base/Types.h"

namespace ax { class DrawNode; class Label; class Menu; class PointerEvent; class Sprite; }
class EditorUI;
class GDTextInput;
class MenuItemSpriteExtra;
class Slider;
struct EditorObjectEntry;

// GJRotationControl, delegate +0x200 = the EditorUI (angleChanged 0x2027a0, angleChangeBegin 0x202790, angleChangeEnded)
class GJRotationControl : public ax::Layer
{
public:
	static GJRotationControl* create(EditorUI* delegate);
	bool ccTouchBegan(ax::PointerEvent* e);          // 0x1a2a60
	void ccTouchMoved(ax::PointerEvent* e);          // 0x1a2bd0
	void ccTouchEnded(ax::PointerEvent* e);          // 0x1a2dc0
	void finishTouch();                              // 0x1a29b0
	void setAngle(float angle);                      // 0x1a28e0
	void detachInput();

private:
	bool initControl(EditorUI* delegate);
	void updateAngleLabel(float angle);              // 0x1a2850
	void onToggleLock();                             // 0x1a25b0
	void onUpdateValue();                            // 0x1a2640
	EditorUI* _delegate = nullptr;                   // +0x200
	ax::Vec2 _touchOffset;                           // +0x198
	ax::Vec2 _handlePos{60.f, 0.f};                  // +0x1a0
	ax::Sprite* _handle = nullptr;                   // +0x1a8
	float _startAngle = 0.f;                         // +0x1b0
	float _angle = 0.f;                              // +0x1b4
	int _touchID = -1;                               // +0x1b8
	MenuItemSpriteExtra* _lockBtn = nullptr;         // +0x1c0
	bool _locked = false;                            // +0x1c8
	GDTextInput* _input = nullptr;                   // +0x1d0
	MenuItemSpriteExtra* _updateBtn = nullptr;       // +0x1d8
	std::vector<ax::Menu*> _menus;                   // +0x1e0
	ax::Menu* _activeMenu = nullptr;                 // +0x1f8
};

// GJScaleControl, delegate +0x240 = the EditorUI
class GJScaleControl : public ax::Layer
{
public:
	static GJScaleControl* create(EditorUI* delegate);
	bool ccTouchBegan(ax::PointerEvent* e);          // 0x1a3c90
	void ccTouchMoved(ax::PointerEvent* e);          // 0x1a3f70
	void ccTouchEnded(ax::PointerEvent* e);          // 0x1a4370
	void finishTouch();                              // 0x1a3680
	void detachInputs();                             // 0x1a4cc0
	bool applyAttachedInput();                       // 0x1a4d20 (Return: the attached field's update button)
	// 0x1a36f0: the sliders and labels from the object / the selection (each one's state in `state`)
	void loadValues(struct EditorObjectEntry* obj, const std::vector<struct EditorObjectEntry*>& objs);
	float _upperBound = 2.f;                         // +0x248
	float _lowerBound = 0.5f;                        // +0x24c
	int _tag = 0;                                    // +0x250 (the button's tag: 0x2e = X and Y)

private:
	bool initControl(EditorUI* delegate);
	GDTextInput* makeInput(ax::Vec2 pos, int tag, MenuItemSpriteExtra** btn);   // 0x1a46d0
	void updateLabelX(float v);                      // 0x1a4520
	void updateLabelY(float v);                      // 0x1a45b0
	void updateLabelXY(float v);                     // 0x1a4640
	void onToggleLock();                             // 0x1a35f0
	void onUpdateValue(ax::Node* sender);            // 0x1a4990
	float toSlider(float v) const;                   // (v - lower) / (upper - lower), clamped 0..1
	float sliderValue(Slider* s) const;              // the "%.02f" of lower + (upper - lower) * value
	EditorUI* _delegate = nullptr;                   // +0x240
	Slider* _sliderX = nullptr;                      // +0x198
	Slider* _sliderY = nullptr;                      // +0x1a0
	Slider* _sliderXY = nullptr;                     // +0x1a8
	int _touchID = -1;                               // +0x1b0
	float _valueX = 1.f, _valueY = 1.f;              // +0x1b4 / +0x1b8
	float _lastX = 0.f, _lastY = 0.f;                // +0x1c0 / +0x1c4
	bool _flag = false;                              // +0x1c8 (loadValues)
	short _sliderIdx = 0;                            // +0x1ca (0 X, 1 Y, 2 XY)
	ax::Label* _labelX = nullptr;                    // +0x1d0
	ax::Label* _labelY = nullptr;                    // +0x1d8
	ax::Label* _labelXY = nullptr;                   // +0x1e0
	GDTextInput* _inputX = nullptr;                  // +0x1e8
	GDTextInput* _inputY = nullptr;                  // +0x1f0
	GDTextInput* _inputXY = nullptr;                 // +0x1f8
	MenuItemSpriteExtra* _btnX = nullptr;            // +0x200
	MenuItemSpriteExtra* _btnY = nullptr;            // +0x208
	MenuItemSpriteExtra* _btnXY = nullptr;           // +0x210
	ax::Menu* _inputMenu = nullptr;                  // +0x218
	std::vector<ax::Menu*> _menus;                   // +0x220
	ax::Menu* _activeMenu = nullptr;                 // +0x238
	MenuItemSpriteExtra* _lockBtn = nullptr;         // +0x258
	bool _locked = false;                            // +0x260
};

// GJTransformControl (the warp tool, EditorWarp.cpp): local units = level units (scale = zoom, see there)
class GJTransformControl : public ax::Layer
{
public:
	static GJTransformControl* create(EditorUI* delegate);
	bool ccTouchBegan(ax::PointerEvent* e);          // 0x1a6f20
	void ccTouchMoved(ax::PointerEvent* e);          // 0x1a7410
	void ccTouchEnded(ax::PointerEvent* e);          // 0x1a7cb0
	void cancelTouch();                              // 0x1a7fd0
	void setZoomScale(float k);                      // 0x1a5df0
	void setObjects(EditorObjectEntry* one, std::vector<EditorObjectEntry*> list);   // 0x1a5ef0
	void refresh(bool reset, bool apply);            // 0x1a5ff0
	void setRotationValue(float v);                  // 0x1a8020
	float rotationValue() const { return _angle; }   // +0x260
	void bakeRotation(float v);                      // 0x1a8090
	void anchorDragged();                            // 0x1a5880 (the view dragged the control)
	void keyAlign(int which);                        // 0x1a5a30 / b20 / c10 / d00 by keybind
	bool rotateMode() const { return _rotateMode; }  // +0x25b
	ax::Sprite* handleAt(int i) const { return _handles[i]; }
	struct Snapshot { float rotStart = 0.f, angle = 0.f, scaleX = 1.f, scaleY = 1.f; ax::Vec2 pos, handleA, handleB; };
	Snapshot controlState() const;                   // 0x2038d0's control half
	void restoreState(const Snapshot& s);

private:
	bool initControl(EditorUI* delegate);
	ax::Vec2 fromWarp(ax::Vec2 p) const;             // the warp node (+0x198) -> the control
	ax::Vec2 toWarp(ax::Vec2 p) const;
	ax::Vec2 controlPos() const;
	ax::Vec2 touchLevel(ax::PointerEvent* e) const;
	ax::Vec2 snapAnchor(ax::Vec2 p);                 // 0x1a8440
	ax::Vec2 snapGrid(ax::Vec2 p, bool anchor);      // 0x1a8780
	void moveAnchorTo(ax::Vec2 world);               // 0x1a82b0
	void onToggleLock();                             // 0x1a5a30
	void onToggleAnchor();                           // 0x1a5b20
	void onToggleGrid();                             // 0x1a5c10
	void onToggleRotate();                           // 0x1a5d00
	EditorUI* _delegate = nullptr;                   // +0x1b8
	ax::Node* _warpNode = nullptr;                   // +0x198
	ax::Node* _rotNode = nullptr;                    // +0x1a0
	std::vector<EditorObjectEntry*> _objects;        // +0x1a8
	int _touchID = -1;                               // +0x1b0
	short _hit = 0;                                  // +0x1b4
	ax::Vec2 _touchOffset;                           // +0x1c0
	ax::Vec2 _boxMax, _boxMin;                       // +0x1c8 / +0x1d0
	ax::Vec2 _startTL, _startBR;                     // +0x1d8 / +0x1e0
	ax::Vec2 _startScale;                            // +0x1e8
	ax::Vec2 _originMax, _originMin;                 // +0x1f0 / +0x1f8
	std::vector<ax::Sprite*> _handles;               // +0x200
	ax::Vec2 _rotHandle;                             // +0x208
	MenuItemSpriteExtra* _lockBtn = nullptr;         // +0x210
	MenuItemSpriteExtra* _anchorBtn = nullptr;       // +0x218
	MenuItemSpriteExtra* _gridBtn = nullptr;         // +0x220
	MenuItemSpriteExtra* _rotateBtn = nullptr;       // +0x228
	ax::Menu* _menu = nullptr;                       // +0x230
	ax::Menu* _activeMenu = nullptr;                 // +0x248
	float _scaleX = 1.f, _scaleY = 1.f;              // +0x250 / +0x254
	bool _lockScale = false;                         // +0x258 (gv 0229)
	bool _anchorMode = false;                        // +0x259 (gv 0188)
	bool _gridSnap = false;                          // +0x25a (gv 0189)
	bool _rotateMode = false;                        // +0x25b (gv 0190)
	float _rotHold = 0.f;                            // +0x25c
	float _angle = 0.f;                              // +0x260
	float _baseAngle = 0.f;                          // +0x264
	float _buttonScale = 1.f;                        // +0x268 (gv 0169)
	ax::Vec2 _anchorFrac;                            // +0x26c
	bool _tempAnchor = false;                        // +0x274
	int _snapIndex = 0;                              // +0x278
	ax::Vec2 _gridKeep;                              // +0x27c
};
