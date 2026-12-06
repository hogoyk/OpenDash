// GD 2.2091's EditorUI keyboard: the bind table (GJKeybindManager) -> actions 0x4e21.. (action switch FUN_1401c2270), and
// the mouse wheel (EditorUI::scrollWheel 0x1c50b0).
#include "EditorUI.h"
#include "EditorControls.h"
#include "EditorPauseLayer.h"
#include "EditorPausePopups.h"
#include "GDIdTables.h"
#include "GDObjectCode.h"
#include "KeybindingsLayer.h"
#include "LocalLevelExport.h"
#include "GameManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/keyboard.h"
#include "EditorWindowPopup.h"
#include "GJGameLevel.h"
#include "GJKeybindManager.h"
#include "LocalLevelManager.h"
#include "MenuItemSpriteExtra.h"
#include "TextAlertPopup.h"
#include "axmol/base/Director.h"
#include <cmath>
#include <algorithm>
#include <fmt/format.h>

using namespace ax;

bool isMirroredOffsetObject(int id);   // (EditorUI.cpp: 0x1a1a50)

namespace
{
	// CCKeyboardDispatcher's repeat flag (+0x9d): FUN_1401c1bf0 lets only these through on a repeat
	bool repeats(int a)
	{
		switch (a)
		{
		case 0x4e21: case 0x4e22: case 0x4e3f: case 0x4e40: case 0x4e41: case 0x4e42: case 0x4e49: case 0x4e4a: case 0x4e4b: case 0x4e4c:
		case 0x4e4d: case 0x4e4e: case 0x4e4f: case 0x4e50: case 0x4e5f: case 0x4e60: case 0x4e61: case 0x4e62: case 0x4e7f: case 0x4e80:
		case 0x4e81: case 0x4e82: case 0x4e83: case 0x4e84: case 0x4e85: case 0x4e86: case 0x4e87: case 0x4e88: case 0x4e89: case 0x4e8a:
		case 0x4e8b: case 0x4e8c: case 0x4e8d: case 0x4e8e: case 0x4e92: case 0x4e93: case 0x4ece: case 0x4ecf: case 0x4ed0: case 0x4ed1:
		case 0x4ed2: case 0x4ed3: case 0x4ed4: case 0x4ed5:
			return true;
		}
		return false;
	}

}

// the window's keys (the Ctrl / Alt / Shift state is CCKeyboardDispatcher's), then every action bound to the key
void EditorUI::keyDown(EventKeyboard::KeyCode key, bool down, bool repeat)
{
	using K = EventKeyboard::KeyCode;
	switch (key)
	{
	case K::KEY_LEFT_SHIFT: case K::KEY_RIGHT_SHIFT: _shiftDown = down; return;
	case K::KEY_LEFT_CTRL: case K::KEY_RIGHT_CTRL: _ctrlDown = down; return;
	case K::KEY_LEFT_ALT: case K::KEY_RIGHT_ALT: _altDown = down; return;
	case K::KEY_HYPER: _cmdDown = down; return;
	default: break;
	}
	// keyDown FUN_1401c1a90: Escape = 0x4e63 (the text inputs of the transform control first), Enter closes them
	if (key == K::KEY_ESCAPE)
	{
		if (down && !repeat) keyAction(0x4e63, true, false);
		return;
	}
	const int vk = GameToolbox::vkForKeyCode(key);
	if (!vk) return;
	const int code = GJKeybindManager::keyWithModifiers(vk, _ctrlDown, _altDown, _shiftDown);
	for (int action : GJKeybindManager::sharedState()->actionsForKey(code)) keyAction(action, down, repeat);
	// (a bind's release also fires for the plain key when the modifier went first)
	if (!down && code != vk)
		for (int action : GJKeybindManager::sharedState()->actionsForKey(vk)) keyAction(action, false, false);
}

// FUN_1401c1bf0
bool EditorUI::keyAction(int action, bool down, bool repeat)
{
	if (down && repeat && !repeats(action)) return true;
	LevelEditorLayer& L = *_editorLayer;
	if (action == 0x4e63)
	{
		if (down) onPause();
	}
	else if (action == 0x4e64)
	{
		if (down)
		{
			if (L.playbackMode() == 0)
			{
				if (_touchID == -1) onPlaytest();
			}
			else
			{
				showPlaytestUI(true);
				if (_musicOn) onPlayback();
				L.onStopPlaytest();
				playtestStopped();
			}
		}
	}
	else if (action == 0x4e65)
		_spaceDown = down;
	else if (action == 0x4e77)
	{
		if (down)
		{
			if (L.playbackMode() == 1) L.onPausePlaytest();
			else if (L.playbackMode() == 2) L.onResumePlaytest();
		}
	}
	else if (L.playbackMode() != 1)
		return editorAction(action, down);
	else if (auto* ui = L.playtestUILayer())
		return false;   // (the UILayer handles the game's binds: PlayLayer's keys)
	return true;
}

// FUN_1401c2270
bool EditorUI::editorAction(int a, bool down)
{
	LevelEditorLayer& L = *_editorLayer;
	auto* gm = GameManager::getInstance();
	const bool any = _selectedObject != nullptr || !_selectedObjects.empty();

	// the "On" / "Off" toggles: FUN_1401c1ed0(text, on, false)
	auto toggled = [&](const char* text, bool on) { showNotification(std::string(text) + (on ? "On" : "Off")); };
	auto rotateBy = [&](float deg, int tag) {
		createUndoObject(false);
		if (_transformControl && _transformControl->isVisible())
		{
			_transformControl->setRotationValue(_transformControl->rotationValue() + deg);
			return;
		}
		if (!_selectedObjects.empty())
		{
			rotateObjects(_selectedObjects, deg, Vec2(0.f, 0.f), false);
			return;
		}
		EdObj* o = _selectedObject;
		const int id = o->id();
		if (isMirroredOffsetObject(id) || id == 0xb54) _moveAfterTransform = true;
		transformObject(o, tag, false);
		_moveAfterTransform = false;
	};

	switch (a)
	{
	case 0x4e21: if (down) onUndo(); break;
	case 0x4e22: if (down) onRedo(); break;
	case 0x4e23: if (down && any) onCopy(); break;
	case 0x4e24: if (down) onPaste(); break;
	case 0x4e25: if (down) onDuplicate(); break;
	case 0x4e26:
		if (down)
		{
			if (any) createUndoSelectObject(false);
			deselectAll();
		}
		break;
	case 0x4e27: case 0x4e28: case 0x4e29: case 0x4e2a: case 0x4e2b: case 0x4e2c: case 0x4e2d: case 0x4e2e: case 0x4e2f: case 0x4e30:
		if (down) saveLoadView(a - 0x4e27, true);
		break;
	case 0x4e31: case 0x4e32: case 0x4e33: case 0x4e34: case 0x4e35: case 0x4e36: case 0x4e37: case 0x4e38: case 0x4e39: case 0x4e3a:
		if (down) saveLoadView(a - 0x4e31, false);
		break;
	case 0x4e3b: if (down) toggleMode(2); break;
	case 0x4e3c: if (down) toggleMode(3); break;
	case 0x4e3d: if (down) toggleMode(1); break;
	case 0x4e3e: if (down) toggleMode(4); break;
	case 0x4e3f: if (down) zoomIn(); break;
	case 0x4e40: if (down) zoomOut(); break;
	case 0x4e41: if (down) moveGameLayer(Vec2(0.f, -10.f)); break;
	case 0x4e42: if (down) moveGameLayer(Vec2(0.f, 10.f)); break;
	case 0x4e43: if (down) onDeleteSelected(); break;
	case 0x4e44: if (down) activateTransformControl(); break;
	case 0x4e45: if (down) transformObjectCall(0x25); break;
	case 0x4e46: if (down) transformObjectCall(0x26); break;
	case 0x4e47: if (down) transformObjectCall(0x28); break;
	case 0x4e48: if (down) transformObjectCall(0x27); break;
	case 0x4e49: if (down) moveObjectCall(5); break;
	case 0x4e4a: if (down) moveObjectCall(6); break;
	case 0x4e4b: if (down) moveObjectCall(7); break;
	case 0x4e4c: if (down) moveObjectCall(8); break;
	case 0x4e4d: if (down) moveObjectCall(1); break;
	case 0x4e4e: if (down) moveObjectCall(2); break;
	case 0x4e4f: if (down) moveObjectCall(3); break;
	case 0x4e50: if (down) moveObjectCall(4); break;
	case 0x4e7f: if (down) moveObjectCall(0x11); break;
	case 0x4e80: if (down) moveObjectCall(0x12); break;
	case 0x4e81: if (down) moveObjectCall(0x13); break;
	case 0x4e82: if (down) moveObjectCall(0x14); break;
	case 0x4e83: if (down) moveObjectCall(0x15); break;
	case 0x4e84: if (down) moveObjectCall(0x16); break;
	case 0x4e85: if (down) moveObjectCall(0x17); break;
	case 0x4e86: if (down) moveObjectCall(0x18); break;
	case 0x4e87: if (down) moveObjectCall(0x19); break;
	case 0x4e88: if (down) moveObjectCall(0x1a); break;
	case 0x4e89: if (down) moveObjectCall(0x1b); break;
	case 0x4e8a: if (down) moveObjectCall(0x1c); break;
	case 0x4e8b: if (down) moveObjectCall(9); break;
	case 0x4e8c: if (down) moveObjectCall(10); break;
	case 0x4e8d: if (down) moveObjectCall(0xb); break;
	case 0x4e8e: if (down) moveObjectCall(0xc); break;
	case 0x4ed2: if (down) moveObjectCall(0x21); break;
	case 0x4ed3: if (down) moveObjectCall(0x22); break;
	case 0x4ed4: if (down) moveObjectCall(0x23); break;
	case 0x4ed5: if (down) moveObjectCall(0x24); break;
	case 0x4e51: if (down) toggleEnableRotate(); break;
	case 0x4e52: if (down) toggleFreeMove(); break;
	case 0x4e53: case 0x4e54: if (down) toggleSnap(); break;
	case 0x4e55: if (down && _touchID == -1) onPlayback(); break;
	case 0x4e56:
		if (down)
		{
			// the view's centre (over the bar's half) locks the preview position
			const auto win = Director::getInstance()->getVisibleSize();
			const float z = L.gameLayerScale();
			const Vec2 p = L.gameLayerPosition();
			L._startLineX = (win.width * 0.5f - p.x) / z;
			L._startLineY = ((_toolbarHeight * 0.5f + win.height * 0.5f) - p.y) / z;
			showNotification("Preview Locked.");
		}
		break;
	case 0x4e57:
		if (down)
		{
			L._startLineX = 0.f;
			L._startLineY = 0.f;
			showNotification("Preview Unlocked.");
		}
		break;
	case 0x4e58: case 0x4e5a: case 0x4e5b: case 0x4eb9: case 0x4eba: case 0x4ebb: case 0x4ebc: case 0x4ebd: case 0x4ebe: case 0x4ebf:
	case 0x4ec0: case 0x4ec1: case 0x4ec2: case 0x4ec3: case 0x4ec4: case 0x4ec5: case 0x4ec6: case 0x4ec7: case 0x4ec8: case 0x4ec9:
	case 0x4ed7: case 0x4ed8:
		if (down)
		{
			int tag = 0;
			switch (a)
			{
			case 0x4e58: tag = 9; break;
			case 0x4e5a: tag = 0xb; break;
			case 0x4e5b: tag = 10; break;
			case 0x4eb9: tag = 0x14; break;
			case 0x4eba: tag = 8; break;
			case 0x4ebb: tag = 7; break;
			case 0x4ebc: tag = 6; break;
			case 0x4ebd: tag = 5; break;
			case 0x4ebe: tag = 4; break;
			case 0x4ebf: tag = 3; break;
			case 0x4ec0: tag = 2; break;
			case 0x4ec1: tag = 1; break;
			case 0x4ec2: tag = 0xc; break;
			case 0x4ec3: tag = 0xd; break;
			case 0x4ec4: tag = 0xe; break;
			case 0x4ec5: tag = 0xf; break;
			case 0x4ec6: tag = -16; break;
			case 0x4ec7: tag = 0x11; break;
			case 0x4ec8: tag = 0x12; break;
			case 0x4ec9: tag = 0x13; break;
			case 0x4ed7: tag = 0x15; break;
			case 0x4ed8: tag = 0x16; break;
			}
			toggleViewOption(tag);
		}
		break;
	case 0x4e59:
		if (down)
		{
			gm->toggleGameVariable("0137");
			L.updatePreviewParticles();
			toggled("Particle Icons: ", !gm->getGameVariable("0137"));
		}
		break;
	case 0x4e5c:
		if (down && gm->getGameVariable("0097"))
		{
			gm->toggleGameVariable("0180");
			_gv0180 = gm->getGameVariable("0180");
			updateButtons();
			toggled("Link Mode: ", !_gv0180);
		}
		break;
	case 0x4e5d:
		if (down && _selectedObjects.empty())
		{
			EdObj* o = _selectedObject;
			if (o && L._traceIn && L._traceIn->uniqueID() == o->uniqueID()) o = nullptr;
			L._traceIn = o;
			toggled("Trace In: ", L._traceIn != nullptr);
		}
		break;
	case 0x4e5e:
		if (down && _selectedObjects.empty())
		{
			EdObj* o = _selectedObject;
			if (!o || o->gd->f<int>(0x4e8) != 1) L._traceOut = nullptr;
			else
			{
				if (L._traceOut && L._traceOut->uniqueID() == o->uniqueID()) o = nullptr;
				L._traceOut = o;
			}
			toggled("Trace Out: ", L._traceOut != nullptr);
		}
		break;
	case 0x4e5f:
		if (down)
		{
			L._currentLayer = (short)(L._currentLayer + 1);
			updateGroupIDLabel();
		}
		break;
	case 0x4e60:
		if (down)
		{
			int v = L._currentLayer - 1;
			if (v < -1) v = 0xffff;
			L._currentLayer = (short)v;
			updateGroupIDLabel();
		}
		break;
	case 0x4e61: if (down) onTargetIDChange(1); break;
	case 0x4e62: if (down) onTargetIDChange(-1); break;
	case 0x4e65: _spaceDown = down; break;
	case 0x4e66: if (down && any) rotateBy(-45.f, 0x2a); break;
	case 0x4e67: if (down && any) rotateBy(45.f, 0x29); break;
	case 0x4e68:
		if (down && any)
		{
			createUndoObject(false);
			const float none = -1.f;
			float r = none;
			if (_selectedObjects.empty())
			{
				if (_selectedObject) r = rotationForSlopeNear(_selectedObject);
			}
			else
				for (EdObj* o : _selectedObjects)
				{
					r = rotationForSlopeNear(o);
					if (r != none) break;
				}
			if (r != none)
			{
				if (_transformControl && _transformControl->isVisible()) _transformControl->setRotationValue(r);
				else rotateObjects(_selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects, r, Vec2(0.f, 0.f), false);
			}
		}
		break;
	case 0x4e69: case 0x4e6a:
		if (down)
		{
			Node* n = Node::create();
			n->setTag(a != 0x4e69 ? 0x2e : 0x2d);
			activateScaleControl(n);
		}
		break;
	case 0x4e6e: if (down) editObject(); break;
	case 0x4e6f: if (down) editGroup(); break;
	case 0x4e70: if (down) editObjectSpecial(); break;
	case 0x4e71: if (down) onCopyState(); break;
	case 0x4e72: if (down) onPasteState(); break;
	case 0x4e73: if (down) onPasteColor(); break;
	case 0x4e74: case 0x4e75: case 0x4e96: case 0x4eb1: case 0x4eb2:
		if (down)
		{
			if (a == 0x4e96) setCustomGridEnabled(!_gv0194);
			else if (a == 0x4e74) cycleCustomGrid(true);
			else if (a == 0x4e75) cycleCustomGrid(false);
			else stepCustomMove(a == 0x4eb1 ? 1 : -1);
			refreshGridWindow();
			const float g = _gv0194 ? _freeMoveGrid : 0.f;
			if (!_gv0194 || g <= 0.f) showNotification("Gridsize: Off");
			else if (g == (float)(int)g) showNotification(fmt::format("Gridsize: {}", (int)g));
			else showNotification(fmt::format("Gridsize: {:.1f}", g));
		}
		break;
	case 0x4e76:
		if (down && L.getLevel()->_levelType == 2)
		{
			if (L.playbackMode() != 0) showNotification("Stop Playtest First.");
			else if (L.saveLevel()) showNotification("Level Saved.");
		}
		break;
	case 0x4e78: if (down) dynamicGroupUpdate(false); break;
	case 0x4e79: if (down) createLoop(); break;
	case 0x4e7a: if (down) distributeObjects(getSelectedObjects(), false); break;
	case 0x4e7b: if (down) distributeObjects(getSelectedObjects(), true); break;
	case 0x4e7c: if (down) selectAll(); break;
	case 0x4e7d: if (down) selectAllWithDirection(true); break;
	case 0x4e7e: if (down) selectAllWithDirection(false); break;
	case 0x4e90: if (down) goToBuildTab(_selectedTab - 1); break;
	case 0x4e91: if (down) goToBuildTab(_selectedTab + 1); break;
	case 0x4e92: if (down) scrollWheel(40.f, 0.f); break;
	case 0x4e93: if (down) scrollWheel(-40.f, 0.f); break;
	case 0x4e94:
		if (down)
		{
			const bool was = _hideModeMenus;
			_hideModeMenus = !was;
			_showUIButton = false;
			if (was)
			{
				if (_deleteMenu) _deleteMenu->setVisible(_selectedMode == 1);
				updateDeleteButtons();
				updateCreateMenu(false);
				updateEditMenu();
				if (_viewBar) _viewBar->setVisible(!_hideModeMenus && _selectedMode == 4);
			}
			showPlaytestUI(!_hideModeMenus);
		}
		break;
	case 0x4e95: if (down && _dpadNode) setDpadStep((_dpadStep + 1) % 9); break;
	case 0x4e97: if (down && !_paused) onEditorWindow(1); break;
	case 0x4e98: if (down) alignObjects(getSelectedObjects(), false); break;
	case 0x4e99: if (down) alignObjects(getSelectedObjects(), true); break;
	case 0x4e9a: if (down) createGradient(); break;
	case 0x4e9b: if (down) dynamicGroupUpdate(true); break;
	case 0x4e9c: if (down) assignNewGroups(false); break;
	case 0x4e9d: if (down) assignNewGroups(true); break;
	case 0x4e9e: if (down) onCopyWithColor(); break;
	case 0x4e9f: if (down) onPasteWithColor(); break;
	case 0x4ea0: if (down) createExtras(getSelectedObjects()); break;
	case 0x4ea1:
		if (down)
		{
			L._lockedLayers.assign(10000, false);
			L._lockedLayerCount = 0;
		}
		break;
	case 0x4ea2: if (down) resetUnusedColors(); break;
	case 0x4ea3: if (down) uncheckAllPortals(); break;
	case 0x4ea4:
		if (down && any)
		{
			if (_editHSVBtn && _editHSVBtn->getTag() == 1) editHSV();
			else editColor();
			updateEditColorButton();
		}
		break;
	case 0x4ea5: if (down) onGoToLayer(); break;
	case 0x4ea6:
		if (down)
		{
			L._currentLayer = -1;
			updateGroupIDLabel();
		}
		break;
	case 0x4ea7: if (down) onNextFreeLayer(); break;
	case 0x4ea8: if (down) onLockLayer(); break;
	case 0x4ea9: if (down && !_gv0180 && !_selectedObjects.empty()) { L.groupStickyObjects(_selectedObjects); updateButtons(); } break;
	case 0x4eaa: if (down && !_gv0180 && !_selectedObjects.empty()) { L.ungroupStickyObjects(_selectedObjects); updateButtons(); } break;
	case 0x4eac: if (down && !_paused) onEditorWindow(3); break;
	case 0x4ead: if (down) onClearFilters(); break;
	case 0x4eae: if (down) onDeleteAllOfSelected(); break;
	case 0x4eaf: if (down) onNewCustomItem(); break;
	case 0x4eb0:
		if (down && L.getLevel()->_levelType == 2)
		{
			if (L.playbackMode() != 0) showNotification("Stop Playtest First.");
			else
			{
				L.saveLevel();
				retain();
				exportLevels({L.getLevel()}, [this](int n) {
					if (n > 0) showNotification("Level Exported.");
					else if (n == 0) showNotification("Export Failed.");
					release();
				});
			}
		}
		break;
	case 0x4eb3: case 0x4eb4: case 0x4eb5: case 0x4eb6:
		if (!_transformControl || !_transformControl->isVisible()) return false;
		if (down) _transformControl->keyAlign(a - 0x4eb3);
		break;
	case 0x4eb7: if (down) openKeybindings(); break;
	case 0x4eb8: if (down) openEditorSounds(); break;
	case 0x4eca: if (down) onGroupIDFilter(); break;
	case 0x4ecb: if (down) onColorIDFilter(); break;
	case 0x4ecc: case 0x4ecd:
		if (down)
		{
			const int v = gm->getIntGameVariable("0230");
			if (0 < v) findObject(v, gm->getGameVariable("0232"), a == 0x4ecc ? 1 : -1);
			else if (!_paused) onEditorWindow(3);
		}
		break;
	case 0x4ece: case 0x4ecf: case 0x4ed0: case 0x4ed1:
		if (down) moveObjectCall(dpadCommand(_dpadStep) - 0x4ece + a);
		break;
	case 0x4ed6:
		if (down)
		{
			gm->toggleGameVariable("0242");
			toggled("Anchor Snap: ", !gm->getGameVariable("0242"));
		}
		break;
	case 0x4ed9:
		if (down)
		{
			const auto sel = getSelectedObjects();
			if (!sel.empty()) focusOn(centerOfObjects(sel, false));
		}
		break;
	case 0x4eda:
		if (down)
		{
			gm->toggleGameVariable("0248");
			L.updateOptions();
			toggled("Center Cross: ", !gm->getGameVariable("0248"));
		}
		break;
	case 0x4edb: if (down && any) openEventLink(); break;
	default: return false;
	}
	return true;
}

// FUN_1401c4b40: position n of the 10 saved views (+0x3b90, in level units): a save keeps the view's centre, a load puts it back
void EditorUI::saveLoadView(int n, bool save)
{
	LevelEditorLayer& L = *_editorLayer;
	const auto win = Director::getInstance()->getVisibleSize();
	const float z = L.gameLayerScale();
	const float cx = win.width * 0.5f, cy = _toolbarHeight * 0.5f + win.height * 0.5f;
	if (!save)
	{
		const Vec2 v = n < 10 ? L._savedPositions[n] : Vec2(0.f, 0.f);
		if (v.x != 0.f || v.y != 0.f)
		{
			L.setGameLayerPosition(Vec2(cx - v.x * z, cy - v.y * z));
			constrainGameLayerPosition(-100.f, -100.f);
			updateSlider();
			return;
		}
		addChild(TextAlertPopup::create(fmt::format("Position {} empty.", n), 0.5f, 0.6f, 255));
		return;
	}
	const Vec2 p = L.gameLayerPosition();
	if (n < 10) L._savedPositions[n] = Vec2((cx - p.x) / z, (cy - p.y) / z);
	addChild(TextAlertPopup::create(fmt::format("Position {} saved.", n), 0.5f, 0.6f, 255));
}

// 0x1b1490: the world point at the window's centre
void EditorUI::focusOn(Vec2 p)
{
	LevelEditorLayer& L = *_editorLayer;
	const auto win = Director::getInstance()->getVisibleSize();
	const float z = L.gameLayerScale();
	L.setGameLayerPosition(Vec2(win.width * 0.5f - z * p.x, win.height * 0.5f - z * p.y));
	constrainGameLayerPosition(-100.f, -100.f);
	updateSlider();
}

// EditorUI::updateScaleControl per the bindings = 0x1b56f0 is onSelectBuildTab's body: only in build mode (or on the first call)
void EditorUI::goToBuildTab(int tab)
{
	if (_selectedTab == tab || (_selectedMode != 2 && _selectedTab != -1)) return;
	const int last = (int)_createBars.size() - 1;
	if ((unsigned)last < (unsigned)tab) tab = last;
	selectBuildTab(tab);
}

// EditorUI::onTargetIDChange (0x1beea0): every target must be a trigger; targets > 0 stepped, kept in 0..9999, their labels updated
void EditorUI::onTargetIDChange(int delta)
{
	std::vector<EdObj*> list;
	if (_selectedObject) list.push_back(_selectedObject);
	else list = _selectedObjects;
	if (list.empty()) return;
	for (EdObj* o : list)
		if (!gd_GameObject_isTrigger(o->id())) return;
	for (EdObj* o : list)
	{
		gdobj::GDObj& g = *o->gd;
		if (0 < g.f<int>(0x5c8))
		{
			int v = g.f<int>(0x5c8) + delta;
			if (v < 0) v = 0;
			if (9999 < v) v = 9999;
			g.f<int>(0x5c8) = v;
			_editorLayer->updateObjectLabel(*o);
		}
	}
}

// EditorUI::scrollWheel (0x1c50b0): ctrl zooms in 0.1 steps about the screen centre, else the wheel feeds a momentum (+0x6ac / +0x6b0,
// x GameManager +0x474 "Scroll") that 0x1c5260 spends. CCEGLView::onGLFWMouseScrollCallback (libcocos2d 0x7a550): y = wheel up ? -12 : 12.
void EditorUI::scrollWheel(float y, float x)
{
	LevelEditorLayer& L = *_editorLayer;
	if (L.playbackMode() == 1) return;
	if (_ctrlDown)
	{
		const float step = 0.1f;
		const float z = (0.f < y || 0.f < x) ? L.gameLayerScale() - step : L.gameLayerScale() + step;
		const float n = std::roundf(z / step + 0.001f);
		float v = n * step;
		if (10.f <= v) v = 10.f;
		if (v <= step) v = step;
		updateZoom(v);
		return;
	}
	const float k = GameManager::getInstance()->_scrollSensitivity;
	_scrollX += k * x;
	_scrollY += k * y;
	if (!_scrolling)
	{
		_scrolling = true;
		schedule([this](float dt) { updateScroll(dt); }, "odEditorScroll");
	}
}

// FUN_1401c5260
void EditorUI::updateScroll(float dt)
{
	float dx = _scrollX * dt * 15.f, dy = _scrollY * dt * 15.f;
	_scrollX -= dx;
	_scrollY -= dy;
	if (std::fabs(_scrollX) < 0.1f)
	{
		dx += _scrollX;
		_scrollX = 0.f;
	}
	if (std::fabs(_scrollY) < 0.1f)
	{
		dy += _scrollY;
		_scrollY = 0.f;
	}
	moveGameLayer(Vec2(dx, dy));
	updateSlider();
	if (_scrollX == 0.f && _scrollY == 0.f)
	{
		unschedule("odEditorScroll");
		_scrolling = false;
	}
}

// CCEGLView::onGLFWMouseScrollCallback: GLFW y > 0 (wheel up) -> -12. Axmol's scroll event carries -y (RenderView-pc.cpp), so wheel
// up is dy < 0 here.
void EditorUI::onScroll(float dx, float dy)
{
	scrollWheel(dy < 0.f ? -12.f : 12.f, 0.f);
}

// 0x1ae6f0: gv 0194 on first, else a step
void EditorUI::stepCustomMove(int delta)
{
	if (!_gv0194)
	{
		_gv0194 = true;
		GameManager::getInstance()->setGameVariable("0194", true);
		setCustomGrid(_freeMoveGrid);
		return;
	}
	setCustomGrid((float)delta + _freeMoveGrid);
}

// (0x1c2a42: window 4's value control and toggle, when it is open)
void EditorUI::refreshGridWindow()
{
	auto it = _windows.find(4);
	if (it != _windows.end()) refreshEditorWindow(it->second);
}

// 0x7032b0 is 9 rows of 0x20 bytes, the first int of a row = the step's first moveForCommand id
int EditorUI::dpadCommand(int step) const
{
	static const int first[9] = {9, 5, 33, 17, 21, 29, 1, 13, 25};
	return first[step];
}

void EditorUI::openKeybindings()
{
	if (auto* l = KeybindingsLayer::create()) l->show();
}

void EditorUI::openEditorSounds()
{
	showEditorSounds(this);
}

// FUN_1401c8dd0 (Find): gv 0230 = the value; the group's objects (or, byID, the object with that uniqueID), through the select filter when
// gv 0231 says so, sorted by x then y (FUN_1401c9920). dir 0: all selected, the view on their centre; +-1: the next one
void EditorUI::findObject(int value, bool byID, int dir)
{
	auto* gm = GameManager::getInstance();
	gm->setIntGameVariable("0230", value);
	const bool filter = gm->getGameVariable("0231");
	std::vector<EdObj*> found;
	if (!byID)
	{
		if (0 < value)
			for (EdObj* o : _editorLayer->objects())
				if (std::find(o->gd->groups.begin(), o->gd->groups.end(), (short)value) != o->gd->groups.end() && (!filter || selectFilterMatchesColor(o)))
					found.push_back(o);
	}
	else
		for (EdObj* o : _editorLayer->objects())
			if (o->uniqueID() == value)
			{
				if (!filter || selectFilterMatchesColor(o)) found.push_back(o);
				break;
			}
	if (found.empty())
	{
		showNotification("No Match.");
		return;
	}
	std::sort(found.begin(), found.end(), [](EdObj* a, EdObj* b) {
		const Vec2 pa = a->getPosition(), pb = b->getPosition();
		return pa.x == pb.x ? pa.y < pb.y : pa.x < pb.x;
	});
	if (dir == 0)
	{
		_findUID = 0;
		selectObjectsWithUndo(found);
		focusOn(centerOfObjects(found, false));
		return;
	}
	const int n = (int)found.size();
	int i = dir < 1 ? n - 1 : 0;
	for (int k = 0; k < n; k++)
		if (found[k]->uniqueID() == _findUID)
		{
			i = (dir + k + n) % n;
			break;
		}
	EdObj* o = found[i];
	_findUID = o->uniqueID();
	if (!_selectedObject || _selectedObject->uniqueID() != o->uniqueID()) createUndoSelectObject(false);
	selectObject(o, false);
	updateButtons();
	selectionChanged();
	focusOn(o->getPosition());
}

namespace
{
	struct TransformUndoState { EditorUI::TransformFields f; GJTransformControl::Snapshot c; };
}

// 0x2038d0: the transform control's state for an undo (+0x54), +0x51 set
void EditorUI::storeTransformUndo(EditorUndoObject& u)
{
	auto now = std::make_shared<TransformUndoState>();
	now->f = _snap;
	now->c = _transformControl->controlState();
	u.transform = now;
	u.transformState = true;
}

void EditorUI::restoreTransformUndo(EditorUndoObject& pushed, EditorUndoObject& from)
{
	using T = TransformUndoState;
	storeTransformUndo(pushed);
	auto* was = static_cast<T*>(from.transform.get());
	if (!was) return;
	_snap = was->f;
	_transformWorld = was->c.pos;
	_controlsOffset = was->c.pos;
	_transformControl->restoreState(was->c);
	// the start states again from the objects as they are: their position in the frame, turn and scale without it
	std::vector<EdObj*> list = _selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
	rebuildTransformStates(list);
	_transformControl->anchorDragged();
}
