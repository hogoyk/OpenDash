// GD 2.2091's EditorUI (the editor's interface layer), ported from the PC exe. Member comments give GD's offsets
// (0x6b8 bytes; the touch handlers run on the +0x140 sub-object, so their decomp offsets are these - 0x140).
#pragma once
#include <set>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "axmol/2d/Layer.h"
#include "axmol/base/RefPtr.h"
#include "axmol/base/KeyboardEvent.h"
#include "LevelEditorLayer.h"

namespace ax { class Menu; class Sprite; class Label; class PointerEvent; }
class GameObject;
class MenuItemSpriteExtra;
class MenuItemToggler;
class PopupLayer;
class Slider;
class SliderThumb;
class EditButtonBar;
class ButtonSprite;
class GJRotationControl;
class GJScaleControl;
class GJTransformControl;

// GD's CreateMenuItem (2.2091 0x19f300, 0x238 bytes): a create-menu button, +0x228 the object id
struct CreateMenuItemInfo
{
	MenuItemSpriteExtra* item = nullptr;
	int objectID = 0;
	GameObject* object = nullptr;   // ButtonSprite +0x280: the object drawn on it
	bool previewTint = false;       // 0x1adb90's EffectGameObject preview test (main (200,200,255) / selected (100,100,127))
	bool blackMain = false;         // 0x1adb90: ids 918/919/1327/1328/1584/2012 or main channel 1010 -> main (0,0,0)
	// setObjectColor 0x29d9e0 / setChildColor 0x29dd20 on the button's object: the root unless +0x285
	bool keepRoot = false;
	std::vector<std::pair<ax::Sprite*, uint8_t>> parts;   // (sprite, 0 follow main / 1 colour sprite / 2 keep)
	ax::Node* beast = nullptr;      // AnimatedGameObject's animated sprite (GDBeastSprite)
};

// the value of EditorUI's +0x1d0 map: an object's state when a control started
struct GJBaseTransformState
{
	ax::Vec2 pos;                 // +0x14
	float scaleX = 0.f, scaleY = 0.f;   // +0x1c / +0x20
	float rotX = 0.f, rotY = 0.f;       // +0x24 / +0x28
};

class EditorUI : public ax::Layer
{
public:
	static EditorUI* create(LevelEditorLayer* layer);
	bool init(LevelEditorLayer* layer);   // 0x1a9630

	// --- modes / toggles ---
	void toggleMode(int mode);                // 0x1afd40 (tag 1 delete, 2 build, 3 edit, 4 view)
	void toggleSwipe();                       // 0x1b33e0 (gv 0003)
	void toggleFreeMove();                    // 0x1b34c0 (gv 0004)
	void toggleSnap();                        // 0x1b3590 (gv 0008)
	void toggleEnableRotate();                // 0x1b36a0 (gv 0007)
	void reloadBars();                        // 0x1f69e0
	bool _reloadBars = false;                 // +0x67f (Settings changed the bars' game variables)
	void updateButtons();                     // 0x1ad160
	void toggleEditObjectButton();            // 0x1baf50
	bool editButtonUsable();                  // 0x1ba320
	bool editButton2Usable();                 // 0x1bab70
	void updateEditColorButton();             // 0x1bdd10
	void toggleSpecialEditButtons(bool force);   // 0x1bb050
	void toggleObjectInfoLabel();             // 0x1ae9b0 (gv 0041)
	void showUI(bool show);                   // onHideUI 0x1b3ca0 / onShowUI 0x1b3d10 -> 0x1b3e20
	void playtestStopped();                   // 0x1b49f0
	void showPlaytestUI(bool show);           // 0x1b3e20
	void onStopPlaytest();                    // 0x1b4990
	void onPlaytest();                        // 0x1b4770
	void onPause();                           // 0x1accb0

	// --- camera ---
	void zoomIn();                            // 0x1b4b00
	void zoomOut();                           // 0x1b4b80
	void updateZoom(float zoom);              // 0x1b4c00 (about the screen centre)
	void updateZoom(float zoom, ax::Vec2 anchor);   // 0x1b4c70
	void constrainGameLayerPosition(float xBlocks, float yBlocks);   // 0x1bf010
	float getXMin();                          // 0x1bf270
	void updateSlider();                      // 0x1ae100
	void sliderChanged(float value);          // 0x1ae000
	void moveGameLayer(ax::Vec2 delta);       // 0x1ae930

	// --- objects ---
	void clickOnPosition(ax::Vec2 screen);    // 0x1ada10
	bool onCreate();                          // 0x1b2460: the selected create button's object at +0x618
	EdObj* onCreateObject(int id);            // 0x1b2930
	EdObj* createObject(int id, ax::Vec2 pos);   // 0x1b32a0: LevelEditorLayer::createObject + the id's default scale
	void showMaxError();                      // 0x1b50d0
	void showMaxBasicError();                 // 0x1b5210
	void editObject();                                // 0x1bb3e0
	void getEditColorTargets(int& base, int& detail, EdObj*& effect);   // 0x1bdef0
	void showNotification(const std::string& text);   // 0x1c1ed0 (a green TextAlertPopup, top left)
	bool isInteracting() const { return _panning || _dragStarted || _touchID != -1; }   // (FUN_1404089f0: +0x630, +0x631, +0x2f0)
	void onDelete();                          // 0x1aff90: the object(s) under +0x618
	void onDeleteSelected();                  // 0x1b0990
	bool canDeleteObject(EdObj* obj);         // 0x1b0530 (the delete filter, gv 0005 / 0006)
	void selectObject(EdObj* obj, bool ignoreFilter);   // 0x1c7490
	void selectObjects(std::vector<EdObj*> objs, bool ignoreFilter);   // 0x1c7590
	void selectObjectsWithUndo(std::vector<EdObj*> objs);   // 0x1c9570
	void selectAll();                         // 0x1c7ed0 (the current layer's)
	void selectAllWithDirection(bool left);   // 0x1c8010 (right / left of the screen centre)
	void deselectObject(EdObj* obj);          // 0x1c81d0
	void deselectAll();                       // 0x1c82b0
	void deselectTargetPlayers();             // 0x1c83a0 (the 749 teleport targets)
	void onDeselectAll();                     // 0x1c98d0 (the button: with a select undo)
	std::vector<EdObj*> getSelectedObjects(); // 0x1c9630
	bool canSelectObject(EdObj* obj);         // 0x1c8500 (the select filters)
	bool selectFilterMatchesColor(EdObj* obj);   // 0x1c8a30 (gv 0005 = 3 id, then the colour filter)
	void selectionChanged();                  // 0x1b3b60 (controls hidden without a selection, info label, scale control)
	void refreshLiveSelect();                 // 0x1c96e0 (the live colour / HSV overlays: not ported - returns)
	void moveObject(EdObj* obj, ax::Vec2 delta);   // 0x1fee70
	void moveObjectCall(int command);         // 0x1feb10 (the move buttons' tag via 0x1feae0)
	void transformObjectCall(int tag);        // 0x1ff2d0 -> 0x1ff300 (flip / rotate buttons' tag)
	void transformObject(EdObj* o, int tag, bool noOffset);   // 0x1ff8c0
	void flipObjects(const std::vector<EdObj*>& objs, bool yAxis);   // 0x1fff00 / 0x2000f0
	void rotateObjects(const std::vector<EdObj*>& objs, float angle, ax::Vec2 center, bool locked);   // 0x2002e0
	void scaleObjects(const std::vector<EdObj*>& objs, float sx, float sy, ax::Vec2 center, int mode, bool locked);   // 0x2007d0
	void setObjectScaleX(EdObj* o, float v);
	void setObjectScaleY(EdObj* o, float v);
	ax::Vec2 centerOfObjects(const std::vector<EdObj*>& objs, bool ignoreCenterObject);   // 0x2022c0
	float rotationForSlopeNear(EdObj* obj);   // LevelEditorLayer 0x3f1050
	void applyObjectOffset(EdObj* o, bool add);   // 0x2021a0 / 0x202230
	void refreshTransformed(EdObj* o);
	void tintTransformButton(int tag, ax::Color32 c);   // 0x202a20
	// the controls (EditorControls.h, EditorTransform.cpp)
	void activateRotationControl();           // 0x2025e0
	void hideRotationControl();               // 0x202720
	void angleChangeBegin();                  // 0x202790
	void angleChanged(float delta, bool locked);   // 0x2027a0
	void angleChangeEnded() {}                // (delegate slot 0x3f5c0: empty)
	void activateScaleControl(ax::Node* sender);   // 0x202bc0
	void hideScaleControl();                  // 0x202dd0
	void updateScaleControl();                // 0x202e80
	void scaleChangeBegin();                  // 0x202fe0
	void scaleChangeEnded() {}                // (delegate slot 0x3f5c0: empty)
	void scaleXChanged(float value, bool locked);   // 0x202ff0
	void scaleYChanged(float value, bool locked);   // 0x2030f0
	void scaleXYChanged(float x, float y, bool locked);   // 0x2031f0
	void activateTransformControl();          // 0x2032b0
	void hideTransformControl();              // 0x2034c0
	void updateTransformControl();            // 0x203590
	void placeControls();
	void moveControls(ax::Vec2 delta);
	GJBaseTransformState& transformState(int uid);
	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;
	ax::Vec2 moveForCommand(int command);     // 0x201d60
	void onDuplicate();                       // 0x1c5520
	void onCopy();                            // 0x1c5c50
	void onPaste();                           // 0x1c5e20
	bool hasClipboard() const;
	void onUndo();                            // 0x1b3bc0 (the undo button)
	void onRedo();                            // 0x1b3c30
	EditorUndoPtr createUndoObject(bool noAdd);   // 0x1b37e0 (Transform: the selection's GameObjectCopies)
	void createUndoSelectObject(bool chained);    // 0x1b3a50 (Select: the selection now)
	void onGroupUp();                         // 0x1beaa0 (the layer arrows)
	void onGroupDown();                       // 0x1beac0
	void onGoToBaseLayer();                   // 0x1b56a0
	void onLockLayer();                       // 0x1bec50
	void onCopyState();                       // 0x1c7030
	void copyObjectState(EdObj* obj);         // LevelEditorLayer::copyObjectState 0x400c10
	void pasteColorInto(EdObj* obj);          // GameObject::duplicateColorMode from the copied state
	void duplicateValuesFrom(EdObj* dst, EdObj* src);   // GameObject::duplicateValues
	void createNewKeyframeAnim();             // 0x1b90b0
	void onPasteState();                      // 0x1c70e0
	void onPasteColor();                      // 0x1c72a0
	void onGoToLayer();                       // 0x1b53f0
	void onNextFreeLayer();                   // 0x1b5560
	void updateGroupIDLabel();
	void optionsChanged();                    // updateOptions 0x3eef70's EditorUI part: the link buttons (gv 0097), gv 0180, gv 0112
	void updateObjectInfoLabel();             // 0x1aea40

	// --- create menu ---
	void setupCreateMenu();                   // 0x1ca6c0
	void selectBuildTab(int tab);             // onSelectBuildTab 0x1b56c0
	void onCreateButton(int objectID);        // CreateMenuItem's callback: the build tab's selected object
	void updateCreateMenu(bool selectTab);    // 0x1b2140
	MenuItemSpriteExtra* getCreateBtn(int id, int bg);   // 0x1f1390
	void classifyCreateObject(CreateMenuItemInfo& info, int id);
	void createMoveMenu();                    // 0x1f1a70

	// --- delete menu (EditorUIMenus.cpp) ---
	void setupDeleteMenu();                   // 0x1f42a0
	void updateDeleteButtons();               // 0x1f5100
	void onDeleteFilter(ax::Node* sender);    // 0x1b1c30
	void onDeleteAllOfSelected();             // 0x1b0e60
	void onDeleteStartPos();                  // 0x1b0f30
	void onGroupIDFilter();                   // 0x1b1550
	void onColorIDFilter();                   // 0x1b1770
	void onClearFilters();                    // 0x1b19c0
	// --- view menu ---
	void setupViewMenu();                     // 0x1f6e80
	void updateViewButtons();                 // 0x1f80f0
	bool viewOptionOn(int tag);               // 0x1f81b0
	void toggleViewOption(int tag);           // 0x1f8440
	static bool markersLocal();               // 0x909784
	static bool markersGlobal();              // 0x909786
	static bool markerLabels();               // 0x8fe354
	static bool liveTraceIn();                // 0x909787
	static bool liveTraceOut();               // 0x909785

	// --- input ---
	bool ccTouchBegan(ax::PointerEvent* e);   // 0x1bff50
	void ccTouchMoved(ax::PointerEvent* e);   // 0x1c0500
	void ccTouchEnded(ax::PointerEvent* e);   // 0x1c0cf0
	void onScroll(float dx, float dy);
	void keyDown(ax::EventKeyboard::KeyCode key, bool down, bool repeat = false);   // EditorKeybinds.cpp
	bool keyAction(int action, bool down, bool repeat);   // FUN_1401c1bf0
	bool editorAction(int action, bool down);             // FUN_1401c2270
	void saveLoadView(int n, bool save);                  // FUN_1401c4b40
	void focusOn(ax::Vec2 p);                             // 0x1b1490
	void goToBuildTab(int tab);                           // 0x1b56f0
	void onTargetIDChange(int delta);                     // 0x1beea0
	void scrollWheel(float y, float x);                   // 0x1c50b0
	void updateScroll(float dt);                          // 0x1c5260
	void stepCustomMove(int delta);                       // 0x1ae6f0
	void refreshGridWindow();                             // (0x1c2a?? the open Grid window's values)
	void onNewCustomItem();                               // 0x1f5a90
	void onDeleteCustomItem();                            // 0x1f5fa0
	void orderUpCustomItem();                             // 0x1f60f0
	void orderDownCustomItem();                           // 0x1f6180
	std::vector<ax::Node*> createCustomItems();           // 0x1f6210
	void reloadCustomObjectItems();                       // 0x1f6770 (the bindings' reloadCustomItems: the custom tab)
	MenuItemSpriteExtra* menuItemFromObjectString(const std::string& str, int key);   // 0x1f1160
	ax::Sprite* spriteFromObjectString(const std::string& str, bool absoluteCenter, int limit);   // 0x1f0860
	// LevelEditorLayer::createObjectsFromString (0x3f0150) on the editor's objects: each ';' piece as a new object
	std::vector<EdObj*> createObjectsFromString(const std::string& str, bool noLimit);
	void setKeepPasteLayer(bool on) { _keepPasteLayer = on; }   // LevelEditorLayer +0x39d8 (SetupKeyframePopup's Dup Anim)
	void repositionObjectsToCenter(const std::vector<EdObj*>& objs, ax::Vec2 center, bool ignoreCenterObject);   // 0x1c73f0
	void assignNewStickyGroups(const std::vector<EdObj*>& objs);   // GJBaseGameLayer 0x32d4f0
	void copyToClipboard(bool withColor);                 // 0x1c5ca0
	void pasteFromClipboard(bool withColor);              // 0x1c5ea0
	void openKeybindings();                               // 0x3d5650
	void openEditorSounds();                              // 0x19ca70
	void openEventLink();                                 // 0x5948e0
	void findObject(int value, bool byID, int dir);       // 0x1c8dd0
	int dpadCommand(int step) const;                      // the step table 0x7032b0
	void editGroup();                                     // 0x1be710
	bool editButton2Tail(EdObj* one);
	void editObjectFallback(EdObj* one, const std::vector<EdObj*>& sel, int id);
	void onEditColor();                                   // 0x1bde80
	void editObjectSpecial();                             // 0x1bd1a0
	void editColor();                                     // 0x1be180
	void editHSV();                                       // 0x1be410
	// the warp control's delegate (EditorWarp.cpp)
	struct TransformFields                                // +0x210 .. +0x254 (FUN_1401b39c0 copies them for an undo)
	{
		float scaleX = 1.f, scaleY = 1.f, rotX = 0.f, rotY = 0.f, skewX = 0.f, skewY = 0.f, saved = 0.f;
		bool flag = false;
		float scaleCtlX = 1.f, scaleCtlY = 1.f;
		ax::Vec2 originA, originB, posA;
	};
	TransformFields& transformSnapshot() { return _snap; }
	void storeTransformUndo(EditorUndoObject& u);   // 0x2038d0 into the undo's +0x54, +0x51 = 1
	void restoreTransformUndo(EditorUndoObject& pushed, EditorUndoObject& from);   // handleAction's Transform
	void showTransformControl();                          // 0x203340
	void placeTransformControl();
	void storeTransformState(EdObj* o);
	void rebuildTransformStates(const std::vector<EdObj*>& objs);
	void storeTransformStates(const std::vector<EdObj*>& list);   // 0x203800
	void applyTransform(const std::vector<EdObj*>& objs, ax::Vec2 center, float sx, float sy, float rx, float ry, float skX, float skY);   // 0x200d60
	void applyTransformFields();                          // 0x200c20
	void applyAnchorOnly();
	void transformScaleXChanged(float v);                 // 0x2028c0
	void transformScaleYChanged(float v);                 // 0x2028e0
	void transformScaleXYChanged(float x, float y);       // 0x202900
	void transformSkewXChanged(float v);                  // 0x202920
	void transformSkewYChanged(float v);                  // 0x202940
	void transformRotationChanged(float v);               // 0x2029a0
	void transformResetRotation();                        // 0x2029c0
	void transformRestoreRotation();                      // 0x2029f0
	void transformChangeBegin();                          // 0x2038c0
	void transformChangeEnded();
	void anchorPointMoved(ax::Vec2 world);                // 0x203990
	void fixAnchorOffset(ax::Vec2 delta, const std::vector<EdObj*>& objs);   // 0x203a10
	ax::Vec2 anchorPoint() const { return _transformWorld; }   // +0x330
	ax::Vec2 screenToLevel(ax::Vec2 screen) { return _editorLayer->toGameLayer(screen); }
	float levelZoom() const { return _editorLayer->gameLayerScale(); }
	float gridSize() const { return _gridSize; }
	bool altDown() const { return _altDown; }
	bool shiftDown() const { return _shiftDown; }
	bool isRotatingObject(EdObj* o);                      // vtable +0x630
	GJTransformControl* transformControl() const { return _transformControl; }

	LevelEditorLayer* _editorLayer = nullptr;         // +0x5e8 m_editorLayer
	int _selectedMode = 2;                            // +0x5e4 m_selectedMode (1 delete, 2 build, 3 edit, 4 view)
	int _selectedObjectID = 0;                        // +0x570 the build tab's selected id
	int _selectedTab = 0;                             // +0x5d0
	EdObj* _selectedObject = nullptr;                 // +0x620 m_selectedObject
	std::vector<EdObj*> _selectedObjects;             // +0x3b0 m_selectedObjects
	float _gridSize = 30.f;                           // +0x2b8 (ctor 30)
	float _toolbarHeight = 0.f;                       // +0x388 the bar's height (touches below it hit the UI)
	float _gameLayerBottom = 0.f;                     // +0x384 (the camera's lowest screen y)
	float _playtestZoom = 1.f;                        // +0x678 (the zoom a playtest / the pause layer returns to)
	bool _swipeEnabled = false;                       // +0x38c m_swipeEnabled (gv 0003)
	bool _freeMoveEnabled = false;                    // +0x390 m_freeMoveEnabled (gv 0004)
	bool _uiHidden = false;
	std::map<int, ax::Node*> _windows;                // +0x258: the open editor windows by id
	void onSettings();
	float toolbarHeight() const { return _toolbarHeight; }   // +0x388
	bool modeMenusHidden() const { return _hideModeMenus; }  // +0x67d
	bool musicPlaying() const { return _musicPlaying; }      // +0x2cc
	float musicTime() const;                                 // DrawGridLayer::update 0x40a690's time
	void onPlayback();                                       // 0x1b4170
	void updatePlaybackBtn();                                // 0x1b4630
	bool _musicOn = false;                                   // +0x298
	bool _musicPlaying = false;                              // +0x2cc
	float _musicStart = 0.f;                                 // +0x2d0
	float customGrid() const { return _freeMoveGrid; }
	bool customGridOn() const { return _gv0194; }
	float customMoveStep() const { return _customMoveStep; }
	void setCustomGrid(float size);                   // 0x1ae390
	void setCustomGridEnabled(bool on);               // 0x1ae520
	void cycleCustomGrid(bool up);                    // 0x1ae5d0
	void setCustomMoveStep(float step);               // 0x1ae790
	void updateGridNodeSize();                        // 0x1ae1c0
	void runEditorCommand(int tag);                   // the commands window, FUN_14017daf0
	void alignObjects(std::vector<EdObj*> objs, bool yAxis);   // FUN_140201300
	void distributeObjects(std::vector<EdObj*> objs, bool yAxis);   // FUN_1402017a0
	int nextFreeGroupID(const std::set<int>& used);   // getNextFreeGroupID 0x3f7d10
	void replaceGroupID(EdObj* obj, int oldID, int newID);   // 0x1b8ab0
	void dynamicGroupUpdate(bool reGroup);            // 0x1b8200
	void assignNewGroups(bool groupY);                // 0x1b8e70
	void createLoop();                                // 0x1b9360
	void createGradient();                            // FUN_1401b9a70
	void createExtras(std::vector<EdObj*> objs);      // FUN_1401fb1f0
	void resetUnusedColors();                         // resetUnusedColorChannels 0x3f9cb0
	void uncheckAllPortals();                         // FUN_1401ba1b0
	int nextColorChannel();                           // getNextColorChannel 0x3f98e0
	std::string copyObjectsWithColor(const std::vector<EdObj*>& objs);   // copyObjects 0x1c5700, flag on
	std::vector<EdObj*> pasteObjectsWithColor(const std::string& str);   // pasteObjects 0x1c6100, flag on
	void onCopyWithColor();                           // FUN_1401c5ca0(this, true)
	void onPasteWithColor();                          // FUN_1401c5ea0(this, true)
	ax::Vec2 objectOffsetFor(int id);                 // 0x19f3e0
	void onEditorWindow(int id);
	void showLiveColorSelectForMode(int channel);   // 0x1be2d0
	void closeLiveColorSelect();                    // 0x1be3a0
	void liveColorClosed(PopupLayer* overlay);      // colorSelectClosed 0x1bed60
	PopupLayer* _liveColor = nullptr;               // +0x650
	bool _paused = false;                             // +0x67c: the pause screen is up
	bool _selectionChanged = false;                   // +0x338 (the rotation control re-places itself)
	int _touchCounter = 1;                            // +0x64c (ctor 1; +1 each ccTouchEnded: select cycling +0x478)

private:
	MenuItemSpriteExtra* getSpriteButton(const char* frame, std::function<void(ax::Node*)> cb, ax::Menu* menu, float scale,
										 int bgType, ax::Vec2 offset, float size);
	MenuItemSpriteExtra* getSpriteButton(ax::Sprite* sprite, std::function<void(ax::Node*)> cb, ax::Menu* menu, float scale,
										 int bgType, ax::Vec2 offset, float size);
	MenuItemSpriteExtra* gdButton(ax::Sprite* sprite, std::function<void(ax::Node*)> cb, ax::Menu* menu);
	void setButtonBG(MenuItemSpriteExtra* item, bool on);
	// the enabled look GD gives a button (CCMenuItem +0x198 m_bEnabled, colour (166, 166, 166) / white, opacity 175 / 255)
	void setButtonUsable(MenuItemSpriteExtra* item, bool on);
	void reloadCustomItems();                 // 0x1afc20 (the mode buttons' backgrounds + each mode's menus)
	void updateEditMenu();                    // 0x1ba2a0 (the d-pad / the legacy move bar: edit mode only)
	void setupDpad(const std::vector<ax::Node*>& transformItems);   // 0x1f33b0 (gv 0191 "Legacy Move Menu" off)
	void setDpadStep(int step);               // 0x1f3e60
	void updateDpadLabel();                   // 0x1f4000
	void onDpadStep(ax::Node* sender);        // 0x1f3f90
	// the rotation / scale / transform controls' hide (0x202720 / 0x202dd0 / 0x2034c0)
	void hideTransformControls();
	// the touch helpers
	bool shouldDragObject();                  // 0x1bfa60
	void beginObjectDrag();                   // 0x1bfaf0
	bool swipeTouch(ax::Vec2 screen);         // 0x1bfdb0 (the swipe: edit mode's rect end, else build / delete there)
	void delayedTouchCheck();                 // 0x1bfe90 (the 0x80 action's)
	void onLongPress();                       // 0x1bf810 (gv 0057's 0.3 s hold)
	ax::Vec2 gridPosition(ax::Vec2 world);    // 0x1bf900 (the grid cell's centre, 90 % grid offset in y)
	ax::Vec2 clampToLevel(ax::Vec2 p);        // 0x202550
	ax::Vec2 alignedOffset(ax::Vec2 offset, EdObj* obj, ax::Vec2 grid);   // 0x202050
	void findSnapObject(ax::Vec2 world, float limit);   // 0x1bf400 (the selected objects under the point)
	void findSnapObject(const std::vector<EdObj*>* objs, float limit);   // 0x1bf500
	ax::Vec2 screenToWorld(ax::Vec2 screen);  // convertToNodeSpace(the game layer)
	void updateSwipeRect();
	std::vector<EdObj*> pasteObjects(const std::string& str, bool noUndo);   // 0x1c6100 (its colour part: pasteObjectsWithColor)
	std::string copyObjects(std::vector<EdObj*>& objs, bool noSort = false);   // 0x1c5700 (sorts objs in place; its colour part: copyObjectsWithColor)
	bool _keepPasteLayer = false;                     // LevelEditorLayer +0x39d8 (onDuplicate: the copies keep their editor layer)
	EditButtonBar* _customBar = nullptr;              // +0x2a0 (the custom objects' tab)
	std::vector<CreateMenuItemInfo> _customButtons;   // +0x580 (the custom objects' create buttons)
	std::vector<ax::RefPtr<ax::Node>> _customTabButtons;   // +0x3c0 (up, down, add, delete: made once)

	GJRotationControl* _rotationControl = nullptr;    // +0x328
	GJScaleControl* _scaleControl = nullptr;          // +0x340
	GJTransformControl* _transformControl = nullptr;  // +0x348
	ax::Vec2 _transformWorld;                         // +0x330 (the anchor)
	bool _transformDirty = false;                     // +0x22c
	TransformFields _snap;                            // +0x210
	int _transformTouchID = -1;                       // +0x2f8
	float _scrollX = 0.f, _scrollY = 0.f;             // +0x6ac / +0x6b0
	bool _scrolling = false;                          // +0x6b4
	int _findUID = 0;                                 // +0x5e0
	ax::Vec2 _rotationWorld, _scaleWorld;             // (the controls' positions in the game layer)
	std::unordered_map<int, GJBaseTransformState> _transformStates;   // +0x1d0 (by uniqueID)
	int _scaleTouchID = -1;                           // +0x2ec
	bool _moveAfterTransform = false;                 // +0x2e4
	bool _increaseScale = false;                      // +0x2e3 (gv 0112)
	ax::Menu* _mainMenu = nullptr;
	ax::Menu* _deleteMenu = nullptr;                  // +0x3b8
	MenuItemSpriteExtra* _deleteBtn = nullptr;        // +0x500
	MenuItemSpriteExtra* _delSameBtn = nullptr;       // +0x508
	MenuItemSpriteExtra* _filterNoneBtn = nullptr;    // +0x510
	MenuItemSpriteExtra* _filterStaticBtn = nullptr;  // +0x518
	MenuItemSpriteExtra* _filterDetailBtn = nullptr;  // +0x520
	MenuItemSpriteExtra* _filterCustomBtn = nullptr;  // +0x528
	ax::Sprite* _delSameIcon = nullptr;               // +0x4f0
	ax::Sprite* _filterCustomIcon = nullptr;          // +0x4f8
	ButtonSprite* _groupFilterSprite = nullptr;       // +0x550
	ButtonSprite* _colorFilterSprite = nullptr;       // +0x558
	EditButtonBar* _viewBar = nullptr;                // +0x598
	std::map<int, MenuItemSpriteExtra*> _viewButtons; // +0x590 (by tag; +0x5a0 tag -> gv)
	MenuItemSpriteExtra* _deleteModeBtn = nullptr;    // +0x3c8
	MenuItemSpriteExtra* _buildModeBtn = nullptr;     // +0x3d0
	MenuItemSpriteExtra* _editModeBtn = nullptr;      // +0x3d8
	MenuItemSpriteExtra* _viewModeBtn = nullptr;      // +0x3e0
	MenuItemSpriteExtra* _swipeBtn = nullptr;         // +0x3e8
	MenuItemSpriteExtra* _freeMoveBtn = nullptr;      // +0x3f0
	MenuItemSpriteExtra* _deselectBtn = nullptr;      // +0x3f8
	MenuItemSpriteExtra* _snapBtn = nullptr;          // +0x400
	MenuItemSpriteExtra* _rotateBtn = nullptr;        // +0x408
	MenuItemSpriteExtra* _playbackBtn = nullptr;      // +0x410
	MenuItemSpriteExtra* _playtestBtn = nullptr;      // +0x418
	MenuItemSpriteExtra* _stopPlaytestBtn = nullptr;  // +0x420
	MenuItemSpriteExtra* _pauseBtn = nullptr;         // +0x428
	MenuItemSpriteExtra* _trashBtn = nullptr;         // +0x430
	MenuItemSpriteExtra* _hideBtn = nullptr;          // +0x438
	ax::Menu* _showUIMenu = nullptr;                  // +0x440
	MenuItemSpriteExtra* _groupStickyBtn = nullptr;   // +0x448 gj_linkBtn
	MenuItemSpriteExtra* _ungroupStickyBtn = nullptr; // +0x450 gj_linkBtnOff
	MenuItemSpriteExtra* _stickyToggleBtn = nullptr;  // +0x458 gj_linkEnableBtn
	MenuItemSpriteExtra* _undoBtn = nullptr;          // +0x460
	MenuItemSpriteExtra* _redoBtn = nullptr;          // +0x468
	MenuItemSpriteExtra* _editObjectBtn = nullptr;    // +0x470 GJ_editObjBtn3 (editObject)
	MenuItemSpriteExtra* _editGroupBtn = nullptr;     // +0x478 GJ_groupIDBtn2 (editGroup)
	MenuItemSpriteExtra* _editHSVBtn = nullptr;       // +0x480 GJ_editHSVBtn2 (onEditColor)
	MenuItemSpriteExtra* _editSpecialBtn = nullptr;   // +0x488 GJ_editObjBtn4 (editObject2)
	MenuItemSpriteExtra* _duplicateBtn = nullptr;     // +0x498
	MenuItemSpriteExtra* _copyBtn = nullptr;          // +0x4a0
	MenuItemSpriteExtra* _pasteBtn = nullptr;         // +0x4a8
	MenuItemSpriteExtra* _copyStateBtn = nullptr;     // +0x4b0
	MenuItemSpriteExtra* _pasteStateBtn = nullptr;    // +0x4b8
	MenuItemSpriteExtra* _pasteColorBtn = nullptr;    // +0x4c0
	MenuItemSpriteExtra* _goToLayerBtn = nullptr;     // +0x4c8
	MenuItemSpriteExtra* _plusLayerBtn = nullptr;     // +0x4d0
	ax::Label* _layerLabel = nullptr;                 // +0x530 "All"
	MenuItemSpriteExtra* _nextLayerBtn = nullptr;     // +0x538
	MenuItemSpriteExtra* _prevLayerBtn = nullptr;     // +0x540
	MenuItemSpriteExtra* _baseLayerBtn = nullptr;     // +0x548
	ax::Sprite* _lockSprite = nullptr;                // +0x670
	ax::Label* _objectInfoLabel = nullptr;            // +0x320 (chatFont)
	ax::Label* _zoomLabel = nullptr;                  // +0x640 "Zoom: 1.00"
	Slider* _positionSlider = nullptr;                // +0x378
	std::vector<ax::Node*> _uiItems;                  // +0x2b0 m_uiItems (hidden with the UI)

	// the create menu (+0x4d8 / +0x4e8 / +0x4e0 tab menus and bars)
	ax::Menu* _tabsMenu = nullptr;                    // +0x4e0
	std::vector<MenuItemToggler*> _tabToggles;        // +0x4e8
	std::vector<EditButtonBar*> _createBars;          // +0x4d8
	std::vector<CreateMenuItemInfo> _createButtons;   // +0x578
	EditButtonBar* _editBar = nullptr;                // +0x370 (createMoveMenu, gv 0191 "Legacy Move Menu" on)
	std::map<int, MenuItemSpriteExtra*> _transformButtons;   // +0x360 (tags 41..47 by "%i")
	// the d-pad move menu (setupDpad 0x1f33b0)
	ax::Node* _dpadNode = nullptr;                    // +0x680
	int _dpadStep = 1;                                // +0x688 (ctor 1: the "1" step)
	bool _dpadSwapped = false;                        // +0x68c (gv 0247)
	std::vector<MenuItemSpriteExtra*> _dpadArrows;    // +0x690
	std::vector<MenuItemSpriteExtra*> _dpadSteps;     // +0x698
	ax::Label* _dpadLabel = nullptr;                  // +0x6a0
	float _customMoveStep = 10.f;                     // +0x6a8 (ctor 10; init: gv 0238 / 1000 in [0.01, 300], else 10)
	float _freeMoveGrid = 0.f;                        // +0x2bc (gv 0193 / 10 in [5, 300], else 0)
	bool _gv0194 = false;                             // +0x2c0
	bool _hideModeMenus = false;                      // +0x67d
	bool _showUIButton = false;                       // +0x67e (onHideUI: the show button in its place)
	bool _stickyControls = false;                     // +0x393 (gv 0097)
	bool _gv0180 = false;                             // +0x394

	// touches. GD's +0x140 touch-delegate offsets are given +0x140 here (the EditorUI's own offsets).
	int _touchID = -1;                                // +0x2f0
	bool _touchMovedFlag = false;                     // +0x2f4 (statistics: one count per gesture)
	int _touchID2 = -1;                               // +0x2fc (the pinch's second finger)
	ax::Vec2 _touchPos;                               // +0x300 (the first finger, screen)
	ax::Vec2 _touch2Pos;                              // +0x308
	float _pinchDist = 0.f;                           // +0x310
	float _pinchThreshold = 0.f;                      // +0x314 (24.5)
	float _pinchZoom = 1.f;                           // +0x318
	bool _pinching = false;                           // +0x31c
	bool _pinchZooming = false;                       // +0x31d
	bool _touchHeld = false;                          // +0x31e (the 0x80 delayed check pending)
	ax::Vec2 _controlsOffset;                         // +0x330 (the transform controls' position, moved with a drag)
	bool _swipeActive = false;                        // +0x38d (a swipe rect is being drawn, edit mode)
	bool _swipeTouch = false;                         // +0x38e (this touch swipes: swipe on or shift)
	bool _dragMoved = false;                          // +0x38f
	bool _dragObject = false;                         // +0x391 (this touch drags the selection)
	bool _selectedNow = false;                        // +0x392 (selectObject ran during the touch)
	bool _movedSpecial = false;                       // +0x395 (moveObject moved a speed-change / special object)
	ax::Vec2 _swipeGridPos;                           // +0x398 (the build / delete swipe's grid cell)
	std::vector<ax::RefPtr<ax::Node>> _swipePositions;   // +0x3a0 (the cells a build swipe created objects in)
	ax::Vec2 _dragStartPos;                           // +0x3a8 (the snap object's position when the drag began)
	EditorUndoPtr _dragUndo;                          // +0x2d8 (the drag's Transform undo, pushed if the drag moved)
	bool _spaceDown = false;                          // +0x2e0 (space held: touches pan)
	bool _dragNoUndo = false;                         // +0x2e1 (alt-drag duplicated, or the snap object ended where it began)
	bool _dragClicked = false;                        // +0x2e2
	bool _alertShown = false;                         // +0x2a8 (an editor FLAlertLayer is up)
	int _rotationTouchID = -1;                        // +0x2e8 (GJRotationControl's touch: no control yet)
	std::vector<EdObj*> _deleteList;                  // +0x588
	ax::Vec2 _touchStart;                             // +0x5f0 (screen)
	ax::Vec2 _swipeStart;                             // +0x5f8 (edit mode's swipe rect end)
	ax::Vec2 _lastTouchStart;                         // +0x600
	ax::Vec2 _lastTouchEnd;                           // +0x608
	ax::Vec2 _lastDrag;                               // +0x610 (game layer / screen point of the pan or drag)
	ax::Vec2 _lastTouchWorld;                         // +0x618 (clickOnPosition's point in the game layer)
	EdObj* _snapObject = nullptr;                     // +0x628
	bool _panning = false;                            // +0x630
	bool _dragStarted = false;                        // +0x631 (the drag passed its 4 px)
	bool _stickyFound = false;                        // +0x632
	double _touchTime = 0.0;                          // +0x660 (ftime at the touch)
	bool _longPressFired = false;                     // +0x668
	bool _shiftDown = false, _ctrlDown = false, _altDown = false, _cmdDown = false;   // CCKeyboardDispatcher +0x98..+0x9b
	ax::Node* _swipeRect = nullptr;
};

// GD's EditButtonBar (2.2091 create 0x176f00, loadFromItems 0x177060, goToPage 0x177aa0): a page of rows x columns
// buttons; arrows and page dots when there is more than one page
class EditButtonBar : public ax::Node
{
public:
	static EditButtonBar* create(const std::vector<ax::Node*>& items, ax::Vec2 position, int tab, bool hasCreateItems,
								 int columns, int rows);
	void loadFromItems(const std::vector<ax::Node*>& items, int columns, int rows, bool keepPage);
	void reload(int columns, int rows, bool keepPage);   // loadFromItems on its own items
	void goToPage(int page);
	void onLeft();
	void onRight();
	int page() const { return _page; }

private:
	std::vector<ax::RefPtr<ax::Node>> _items;
	std::vector<ax::Menu*> _pages;
	ax::Menu* _arrows = nullptr;
	ax::Menu* _dots = nullptr;
	ax::Vec2 _position;
	int _page = 0;
	int _tab = 0;
	bool _hasCreateItems = false;
};
