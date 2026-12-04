// The commands of GD 2.2091's EditorCommandsPopup (FUN_14017daf0) and the custom grid / move step (0x1ae1c0..0x1ae790)
#include <algorithm>
#include <cmath>

#include "EditorUI.h"
#include "GameManager.h"
#include "LevelEditorLayer.h"

using namespace ax;

// FUN_140201300: every object to the middle of the selection's x (or y) range, one Transform undo
void EditorUI::alignObjects(std::vector<EdObj*> objs, bool yAxis)
{
	if (objs.size() < 2) return;
	Vec2 mn = objs[0]->getPosition(), mx = mn;
	for (EdObj* o : objs)
	{
		const Vec2 p = o->getPosition();
		mn.x = std::min(mn.x, p.x);
		mn.y = std::min(mn.y, p.y);
		mx.x = std::max(mx.x, p.x);
		mx.y = std::max(mx.y, p.y);
	}
	if (yAxis ? mn.y == mx.y : mn.x == mx.x) return;
	const Vec2 mid = (mn + mx) / 2.f;
	createUndoObject(false);
	for (EdObj* o : objs)
	{
		const Vec2 p = o->getPosition();
		Vec2 to = p;
		if (yAxis) to.y = mid.y;
		else to.x = mid.x;
		moveObject(o, to - p);
	}
	updateButtons();
}

// FUN_14017daf0
void EditorUI::runEditorCommand(int tag)
{
	switch (tag)
	{
	case 1: dynamicGroupUpdate(true); break;
	case 2: dynamicGroupUpdate(false); break;
	case 3: createLoop(); break;
	case 4: alignObjects(getSelectedObjects(), false); break;
	case 5: alignObjects(getSelectedObjects(), true); break;
	case 6: distributeObjects(getSelectedObjects(), false); break;
	case 7: distributeObjects(getSelectedObjects(), true); break;
	case 8: selectAll(); break;
	case 9: selectAllWithDirection(true); break;
	case 10: selectAllWithDirection(false); break;
	case 0xb: assignNewGroups(false); break;
	case 0xc: assignNewGroups(true); break;
	case 0xd: onCopyWithColor(); break;
	case 0xe: onPasteWithColor(); break;
	case 0xf: createExtras(getSelectedObjects()); break;
	case 0x10:
		std::fill(_editorLayer->_lockedLayers.begin(), _editorLayer->_lockedLayers.end(), false);
		break;
	case 0x11: resetUnusedColors(); break;
	case 0x12: uncheckAllPortals(); break;
	case 0x13: createGradient(); break;
	default: break;
	}
}

// updateGridNodeSize 0x1ae1c0, nothing to place: the custom size wins over the default
void EditorUI::updateGridNodeSize()
{
	float size = 30.f;
	if (_gv0194 && _freeMoveGrid > 0.f) size = _freeMoveGrid;
	_gridSize = size;
}

// 0x1ae390: 0 or 5..300; gv 0193 = size x 10
void EditorUI::setCustomGrid(float size)
{
	float v = 0.f;
	if (size > 0.f) v = std::clamp(size, 5.f, 300.f);
	_freeMoveGrid = v;
	GameManager::getInstance()->setIntGameVariable("0193", (int)(v * 10.f));
	updateGridNodeSize();
}

void EditorUI::setCustomGridEnabled(bool on)
{
	_gv0194 = on;
	GameManager::getInstance()->setGameVariable("0194", on);
	if (on && _freeMoveGrid <= 0.f)
	{
		setCustomGrid(30.f);
		return;
	}
	updateGridNodeSize();
}

// 0x1ae5d0: on at 30 when off; else the next preset of 7.5, 15, 30, 60, 120
void EditorUI::cycleCustomGrid(bool up)
{
	if (!_gv0194)
	{
		_gv0194 = true;
		GameManager::getInstance()->setGameVariable("0194", true);
		setCustomGrid(30.f);
		return;
	}
	static const float kSizes[5] = {7.5f, 15.f, 30.f, 60.f, 120.f};
	if (up)
	{
		for (float s : kSizes)
			if (_freeMoveGrid + 0.001f < s) { setCustomGrid(s); return; }
		setCustomGrid(120.f);
	}
	else
	{
		for (int i = 4; i >= 0; i--)
			if (kSizes[i] < _freeMoveGrid - 0.001f) { setCustomGrid(kSizes[i]); return; }
		setCustomGrid(7.5f);
	}
}

// 0x1ae790: 0.01..300, gv 0238 = roundf(step x 1000)
void EditorUI::setCustomMoveStep(float step)
{
	_customMoveStep = std::clamp(step, 0.01f, 300.f);
	GameManager::getInstance()->setIntGameVariable("0238", (int)std::round(_customMoveStep * 1000.f));
	updateDpadLabel();
}
