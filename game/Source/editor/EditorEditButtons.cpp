// GD 2.2091's Edit Special / Edit Color buttons (EditorUI::editButton2Usable 0x1bab70, editObjectSpecial 0x1bd1a0, editColor 0x1be180,
// editHSV 0x1be410, onEditColor 0x1bde80) and the tail of editObject 0x1bb3e0.
#include <algorithm>
#include <cstring>
#include <set>

#include "ColorSetupPopups.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "ObjectEditPopups.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

using namespace ax;
using gdobj::GDObj;

namespace
{
#include "EditorIdSets.gen.inc"

	bool enhanced(const EdObj* e)   // the class has EnhancedGameObject's slots (GameObject, SmartGameObject and TextGameObject keep the false ones)
	{
		const char* c = e->gd->cls;
		return std::strcmp(c, "GameObject") != 0 && std::strcmp(c, "SmartGameObject") != 0 && std::strcmp(c, "TextGameObject") != 0;
	}
	bool canAllowMultiActivate(const EdObj* e) { return enhanced(e) && isMultiActivateId(e->id()); }   // vtable +0x5c8, 0x2a1770
	bool hasCustomAnimation(const EdObj* e) { return enhanced(e) && e->gd->f<bool>(0x57a); }           // vtable +0x628, 0x288740
	bool hasCustomRotation(const EdObj* e) { return enhanced(e) && e->gd->f<bool>(0x57b); }            // vtable +0x630, 0x288750
	int classType(const EdObj* e) { return e->gd->f<int>(0x4e8); }
	int savedType(const EdObj* e) { return e->gd->f<int>(0x3a4); }
	int objectType(const EdObj* e) { return e->gd->f<int>(0x3a0); }   // vtable +0x670

	// the common value of the selection: 0 = mixed, -1 = no objects
	template <class F> int common(const std::vector<EdObj*>& list, F&& f)
	{
		int v = -1;
		for (EdObj* e : list)
		{
			const int x = f(e);
			if (v == -1) v = x;
			else if (v != x && v != 0) v = 0;
		}
		return v;
	}
}

// 0x1bab70
bool EditorUI::editButton2Usable()
{
	const auto sel = getSelectedObjects();
	EdObj* one = _selectedObject;
	const int id = common(sel, [](EdObj* e) { return e->id(); });
	const int cls = common(sel, classType);
	const int type = common(sel, savedType);
	if (id == -1 && cls == -1) return false;
	if (cls == 5) return true;
	for (EdObj* e : _selectedObjects)
		if (classType(e) == 5) return true;
	if (type == 0x1e) return true;
	if (id < 0xb58)
	{
		if (id == 0xb57 || id == 0x6d7 || id == 0x63a || id == 0x64f || id == 0x6a8 || id == 0x80f || id == 0x811) return true;
	}
	else if (id < 0xe3c)
	{
		if (id == 0xe3b) return false;
		if (id == 0xb58 || id == 0xb59 || id == 0xb5b || (0xb5d <= id && id <= 0xb65) || (0xb67 <= id && id <= 0xb6c)) return editButton2Tail(one);
	}
	return editButton2Tail(one);
}

// LAB_1401baf13 and what precedes it: the object's own abilities
bool EditorUI::editButton2Tail(EdObj* one)
{
	if (one)
	{
		if (objectType(one) == 0x1e || one->id() == 0x811 || one->id() == 0x64f) return true;
		if (hasCustomRotation(one) || hasCustomAnimation(one) || canAllowMultiActivate(one)) return true;
		return false;
	}
	bool allMulti = true;
	for (EdObj* e : _selectedObjects)
		if (!canAllowMultiActivate(e)) allMulti = false;
	if (allMulti) return true;
	// LAB_1401bae3b, as the exe has it: none with a custom animation = usable, else none with a custom rotation
	if (!_selectedObjects.empty())
	{
		bool anyAnim = false;
		for (EdObj* e : _selectedObjects)
			if (hasCustomAnimation(e)) anyAnim = true;
		if (!anyAnim) return true;
	}
	if (_selectedObjects.empty()) return false;
	for (EdObj* e : _selectedObjects)
		if (hasCustomRotation(e)) return false;
	return true;
}

// 0x1bd1a0 (the popups of ids still without a port do nothing: they come with the trigger popups)
void EditorUI::editObjectSpecial()
{
	const auto sel = getSelectedObjects();
	if (sel.empty()) return;
	const int id = common(sel, [](EdObj* e) { return e->id(); });
	const int cls = common(sel, classType);
	const int type = common(sel, savedType);
	bool rotation = !sel.empty();
	for (EdObj* e : sel)
		if (!hasCustomRotation(e)) rotation = false;
	if (id == -1 && cls == -1 && type == -1 && !rotation) return;
	const std::vector<EdObj*> group = _selectedObject ? std::vector<EdObj*>{} : _selectedObjects;
	bool smart = cls == 5;
	if (!smart)
		for (EdObj* e : _selectedObjects)
			if (classType(e) == 5) smart = true;
	if (smart)
	{
		std::vector<EdObj*> blocks;
		for (EdObj* e : _selectedObjects)
			if (classType(e) == 5) blocks.push_back(e);
		showSpecialPopup(SpecialPopup::SmartBlock, _selectedObject, blocks, id);
		return;
	}
	LevelEditorLayer& L = *_editorLayer;
	if (L.isPlatformerLevel() && (id == 0x6a8 || id == 0x6d7))
	{
		showSpecialPopup(SpecialPopup::DashRing, _selectedObject, group, id);
		return;
	}
	if (id == 0xb57) { showSpecialPopup(SpecialPopup::Gradient, _selectedObject, group, id); return; }
	if (id == 0xb58) return;
	if (id == 0x80f) { showSpecialPopup(SpecialPopup::Checkpoint, _selectedObject, group, id); return; }
	if (id == 0x2eb || id == 0xb56 || id == 0xbd3) { showSpecialPopup(SpecialPopup::Teleport, _selectedObject, group, id); return; }
	if (id == 0x64f) { showSpecialPopup(SpecialPopup::ItemID, _selectedObject, group, id); return; }
	if (id == 0x811) { showSpecialPopup(SpecialPopup::Particle, _selectedObject, group, id); return; }
	if (id == 0x63a)
	{
		showObjectPopup(this, _selectedObject, group, 0xe3b);   // (SetupObjectTogglePopup: its own id test names Toggle Orb)
		return;
	}
	bool multi = !sel.empty();
	for (EdObj* e : sel)
		if (!canAllowMultiActivate(e)) multi = false;
	if (multi)
	{
		showEditGameObjectPopup(_selectedObject, group, L.isPlatformerLevel());
		return;
	}
	if (rotation) { showSpecialPopup(SpecialPopup::Rotate, _selectedObject, group, id); return; }
	if (type == 0x1e) { showSpecialPopup(SpecialPopup::Interact, _selectedObject, group, id); return; }
	if (_selectedObject && hasCustomAnimation(_selectedObject)) { showSpecialPopup(SpecialPopup::AnimSettings, _selectedObject, {}, id); return; }
	if (_selectedObjects.empty()) return;
	bool allInteract = true;
	for (EdObj* e : _selectedObjects)
		if (objectType(e) != 0x1e) allInteract = false;
	if (allInteract) { showSpecialPopup(SpecialPopup::Interact, _selectedObject, group, id); return; }
	bool allParticles = true;
	for (EdObj* e : _selectedObjects)
		if (e->id() != 0x811) allParticles = false;
	if (allParticles) { showSpecialPopup(SpecialPopup::Particle, _selectedObject, group, id); return; }
	bool allAnim = true;
	for (EdObj* e : _selectedObjects)
		if (!hasCustomAnimation(e)) allAnim = false;
	if (allAnim) { showSpecialPopup(SpecialPopup::AnimSettings, _selectedObject, group, id); return; }
	bool allRotate = true;
	for (EdObj* e : _selectedObjects)
		if (!hasCustomRotation(e)) allRotate = false;
	if (allRotate) showSpecialPopup(SpecialPopup::Rotate, _selectedObject, group, id);
}

// 0x1bde80
void EditorUI::onEditColor()
{
	if (getSelectedObjects().empty()) return;
	if (_editHSVBtn->getTag() == 1) editHSV();
	else editColor();
	updateEditColorButton();
}

// the end of editObject 0x1bb3e0
void EditorUI::editObjectFallback(EdObj* one, const std::vector<EdObj*>& sel, int id)
{
	const std::vector<EdObj*> group = one ? std::vector<EdObj*>{} : sel;
	auto all = [&](auto pred) {   // (GD walks m_selectedObjects only: with one object these stay false)
		if (one || sel.empty()) return false;
		for (EdObj* e : sel)
			if (!pred(e)) return false;
		return true;
	};
	const bool allBasic = all([](EdObj* e) { return isBasicTriggerId(e->id()); });
	const bool allSpawnable = all([](EdObj* e) { return isSpawnableTriggerId(e->id()); });
	const bool colorTrigger = all([](EdObj* e) {
		const int i = e->id();
		return i == 0x2e8 || i == 0x1d || i == 0x1e || i == 0x69 || i == 899 || i == 900 || i == 0x393;
	});
	if (allBasic || (one && isBasicTriggerId(one->id())))
	{
		showEditTriggersPopup(one, group);
		return;
	}
	if (!allSpawnable)
	{
		if (id == 0x77d)
		{
			showEditTriggersPopup(one, group);
			return;
		}
	}
	else if (id != 0xb57)
	{
		showEditTriggersPopup(one, group);
		return;
	}
	auto noChannels = [](EdObj* e) {
		const GDObj& o = *e->gd;
		return reinterpret_cast<const int*>(o.color[0])[1] == 0 && (!o.hasDetail() || reinterpret_cast<const int*>(o.color[1])[1] == 0);
	};
	if (colorTrigger || (one && noChannels(one)))
	{
		showColorTriggerPopup(one, group);
		return;
	}
	if (_selectedObjects.empty() && !one) return;
	showCustomizeObjectLayer(one, group);
}
