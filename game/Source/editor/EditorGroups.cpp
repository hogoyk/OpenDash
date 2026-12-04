// GD 2.2091's group parent tables (GJBaseGameLayer +0xf80 / +0xf88 / +0xf90 ...) and the editor's next-free helpers.
#include <algorithm>
#include <cstdlib>
#include <set>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"

// FUN_14032c3a0: the object joins the group's parents (appended) and the group joins the object's list
void LevelEditorLayer::addGroupParent(EdObj* obj, int group)
{
	if (group <= 0 || !obj) return;
	auto& parents = _groupParents[group];
	if (std::find(parents.begin(), parents.end(), obj) != parents.end()) return;
	parents.push_back(obj);
	auto& groups = _parentGroupsOf[obj->uniqueID()];
	if (std::find(groups.begin(), groups.end(), group) == groups.end()) groups.push_back(group);
	obj->gd->f<bool>(0x49a) = true;
}

// GJBaseGameLayer::setGroupParent 0x32c4d0: the object becomes the group's main parent (index 0)
void LevelEditorLayer::setGroupParent(EdObj* obj, int group)
{
	if (group <= 0 || !obj) return;
	auto it = _groupParents.find(group);
	if (it == _groupParents.end() || it->second.empty() || std::find(it->second.begin(), it->second.end(), obj) == it->second.end())
	{
		addGroupParent(obj, group);
		return;
	}
	if (it->second[0] == obj) return;
	it->second.erase(std::find(it->second.begin(), it->second.end(), obj));
	it->second.insert(it->second.begin(), obj);
}

// GJBaseGameLayer::removeGroupParent 0x32c5a0
void LevelEditorLayer::removeGroupParent(EdObj* obj, int group)
{
	if (!obj) return;
	if (auto it = _groupParents.find(group); it != _groupParents.end())
	{
		auto& p = it->second;
		p.erase(std::remove(p.begin(), p.end(), obj), p.end());
		if (p.empty()) _groupParents.erase(it);
	}
	auto it = _parentGroupsOf.find(obj->uniqueID());
	if (it == _parentGroupsOf.end()) return;
	auto g = std::find(it->second.begin(), it->second.end(), group);
	if (g != it->second.end()) it->second.erase(g);
	if (it->second.empty()) obj->gd->f<bool>(0x49a) = false;
}

// FUN_14032c6a0, removeSpecial: the object leaves the parent lists, what it held is kept for an undo (+0xf90, its main groups +0xfd8)
void LevelEditorLayer::storeGroupParents(EdObj* obj)
{
	const int uid = obj->uniqueID();
	if (!obj->gd->f<bool>(0x49a)) return;
	auto it = _parentGroupsOf.find(uid);
	if (it == _parentGroupsOf.end()) return;
	std::set<int> mains;
	for (int g : it->second)
	{
		auto parents = _groupParents.find(g);
		if (parents == _groupParents.end()) continue;
		auto& p = parents->second;
		if (!p.empty() && p[0] == obj && !_removedMainGroups.count(g))
		{
			mains.insert(g);
			_removedMainGroups.insert(g);
		}
		p.erase(std::remove(p.begin(), p.end(), obj), p.end());
		if (p.empty()) _groupParents.erase(parents);
	}
	if (!mains.empty()) _savedMainGroups[uid] = mains;
	_savedParentGroups[uid] = it->second;
	_parentGroupsOf.erase(it);
}

// FUN_14032c9d0, addSpecial
void LevelEditorLayer::restoreGroupParents(EdObj* obj)
{
	const int uid = obj->uniqueID();
	if (!obj->gd->f<bool>(0x49a)) return;
	auto it = _savedParentGroups.find(uid);
	if (it == _savedParentGroups.end()) return;
	obj->gd->f<bool>(0x49a) = false;
	auto mains = _savedMainGroups.find(uid);
	for (int g : it->second)
	{
		addGroupParent(obj, g);
		if (mains != _savedMainGroups.end() && mains->second.count(g)) setGroupParent(obj, g);
	}
	if (mains != _savedMainGroups.end())
	{
		for (int g : mains->second) _removedMainGroups.erase(g);
		_savedMainGroups.erase(mains);
	}
	_savedParentGroups.erase(it);
}

// FUN_14032ceb0, the object's key 274: groups joined by '.', '+' = the main parent, unless the group had one before a paste (+0xf98)
void LevelEditorLayer::loadGroupParents(EdObj* obj)
{
	const std::string s = obj->gd->parentGroups;
	if (s.empty()) return;
	size_t pos = 0;
	while (true)
	{
		const size_t dot = s.find('.', pos);
		const std::string piece = s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
		const bool main = !piece.empty() && piece[0] == '+';
		const int group = std::atoi(piece.c_str());
		addGroupParent(obj, group);
		if (main && !_pasteParents.count(group)) setGroupParent(obj, group);
		if (dot == std::string::npos) break;
		pos = dot + 1;
		if (s.size() <= pos) break;
	}
}

// FUN_14032ccd0 (GameObject::getSaveString's key 274)
void LevelEditorLayer::syncParentString(EdObj* obj)
{
	gdobj::GDObj& o = *obj->gd;
	if (!o.f<bool>(0x49a)) return;
	std::string s;
	if (auto it = _parentGroupsOf.find(obj->uniqueID()); it != _parentGroupsOf.end())
	{
		bool first = true;
		for (int g : it->second)
		{
			if (g <= 0) continue;
			if (!first) s += '.';
			auto p = _groupParents.find(g);
			if (p != _groupParents.end() && !p->second.empty() && p->second[0] == obj) s += '+';
			s += std::to_string(g);
			first = false;
		}
	}
	o.parentGroups = s;
}

// the pasted objects' '+' groups: 0x1c6100 fills +0xf98 with every group that has a parent (createObjectsFromString), then clears it
void LevelEditorLayer::beginPasteParents()
{
	_pasteParents.clear();
	for (auto& [g, p] : _groupParents)
		if (!p.empty()) _pasteParents.insert(g);
}
void LevelEditorLayer::endPasteParents() { _pasteParents.clear(); }

// LevelEditorLayer::removeFromGroup 0x3fd4a0 (GD's group arrays: OpenDash files objects by the nodes it rebuilds)
void LevelEditorLayer::editorRemoveFromGroup(EdObj* obj, int group)
{
	if (obj->gd->f<bool>(0x49a))
		if (auto it = _groupParents.find(group); it != _groupParents.end() && std::find(it->second.begin(), it->second.end(), obj) != it->second.end())
			removeGroupParent(obj, group);
	_ldmDirty = true;
}

// 0x3fcf50
void LevelEditorLayer::resetToggledGroupsAndObjects()
{
	for (EdObj* e : _objects)
	{
		e->gd->f<int>(0x4c0) = 0;
		e->gd->f<bool>(0x28e) = false;
	}
}

// FUN_1403f8ac0: the first of 1..1000 no object has as its first or second editor layer
int LevelEditorLayer::nextFreeEditorLayer()
{
	std::set<int> taken;
	for (EdObj* e : _objects)
	{
		taken.insert(e->gd->f<short>(0x4ba));
		taken.insert(e->gd->f<short>(0x4bc));
	}
	int id = 1;
	while (taken.count(id) && id + 1 <= 1000) id++;
	return id;
}

// FUN_1403f8850: the first free order channel (+0x700, the Sequence trigger's +0x758 too)
int LevelEditorLayer::nextFreeOrderChannel()
{
	std::set<int> taken;
	for (EdObj* e : _objects)
	{
		const gdobj::GDObj& o = *e->gd;
		if (o.f<int>(0x4e8) != 1) continue;
		taken.insert(o.f<int>(0x700));
		if (o.id() == 0xb54) taken.insert(o.f<int>(0x758));
	}
	int id = 1;
	while (taken.count(id) && id + 1 <= 1000) id++;
	return id;
}

// 0x3f5820: the lists of DrawGridLayer (+0x248 guides, +0x250 speed changes); true for what is a speed object
bool LevelEditorLayer::tryUpdateSpeedObject(EdObj* obj, bool remove)
{
	gdobj::GDObj& o = *obj->gd;
	const bool out = !o.f<bool>(0x6f8) || remove;
	const int id = o.id();
	bool speed = false;
	switch (id)
	{
	case 200: case 0xc9: case 0xca: case 0xcb: case 0x536: case 0x77d: case 0x78e: case 0x78f: case 0xb54: case 0xb56: case 0xbce: case 0xbd3:
		speed = true;
		break;
	}
	if (id == 0x294 || id == 0xd || id == 0x2f || id == 0x6f || id == 0x533 || id == 0x78d)
	{
		auto it = std::find(_gridGuides.begin(), _gridGuides.end(), obj);
		if (out)
		{
			if (it != _gridGuides.end()) _gridGuides.erase(it);
		}
		else if (it == _gridGuides.end()) _gridGuides.push_back(obj);
	}
	if (!speed)
	{
		if (!gdobj::isOrderObject(id) || !o.f<bool>(0x704)) return false;
		speed = true;
	}
	auto it = std::find(_gridEffects.begin(), _gridEffects.end(), obj);
	if (out)
	{
		if (it != _gridEffects.end())
		{
			_gridEffects.erase(it);
			_sortEffects = true;
		}
	}
	else if (it == _gridEffects.end())
	{
		_gridEffects.push_back(obj);
		_sortEffects = true;
		gdobj::updateSpeedModType(o);
	}
	return true;
}

// 0x1b90b0: one new keyframe per parent group the selection holds, on its object, each its own animation; they end up selected
// (KeyframeGameObject::updateShadowObjects 0x656870 comes with the keyframe popups)
void EditorUI::createNewKeyframeAnim()
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	std::vector<EdObj*> sel;
	if (_selectedObject) sel.push_back(_selectedObject);
	else sel = _selectedObjects;
	deselectAll();
	_editorLayer->updateVisibility(0.f);
	std::vector<EdObj*> made;
	for (EdObj* e : sel)
	{
		if (!e->gd->f<bool>(0x49a)) continue;
		auto it = _editorLayer->_parentGroupsOf.find(e->uniqueID());
		if (it == _editorLayer->_parentGroupsOf.end()) continue;
		const std::vector<int> groups = it->second;
		for (int g : groups)
		{
			EdObj* k = createObject(0xbd8, e->getPosition());
			if (!k) continue;
			_editorLayer->removeSpecial(k);
			made.push_back(k);
			k->gd->f<int>(0x5c8) = std::clamp(g, 0, 9999);
			const int anim = _editorLayer->_nextKeyframeGroup++;
			_editorLayer->_keyframeGroups[anim];
			k->gd->f<int>(0x750) = anim;
			k->gd->f<int>(0x754) = 0;
			_editorLayer->addSpecial(k);
		}
	}
	selectObjects(made, false);
}

// 0x3f98e0: the first of 1.. no base / detail channel below 1000 and no Color trigger's target uses (+0x3970: id 899's +0x408)
int LevelEditorLayer::getNextColorChannel()
{
	std::set<int> taken;
	for (EdObj* e : _objects)
	{
		const gdobj::GDObj& o = *e->gd;
		auto channel = [](const unsigned char* c) {
			const int* p = reinterpret_cast<const int*>(c);
			return (p[1] == p[0] || p[0] == 0) ? p[1] : p[0];
		};
		if (o.f<uint64_t>(0x450))
		{
			const int c = channel(o.color[0]);
			if (c < 1000) taken.insert(c);
		}
		if (o.hasDetail())
		{
			const int c = channel(o.color[1]);
			if (c < 1000) taken.insert(c);
		}
		if (o.id() == 899 && o.f<int>(0x408) < 1000) taken.insert(o.f<int>(0x408));
	}
	int id = 1;
	while (taken.count(id) && id + 1 <= 1000) id++;
	return id;
}

// 0x3fdf10: one text object per glyph, at the glyph's place in the old object; spaces drop; the new objects end up selected
void LevelEditorLayer::breakApartTextObject(EdObj* obj)
{
	if (!obj || obj->id() != 0x392) return;
	if (_editorUI) _editorUI->deselectAll();
	GameObject* node = obj->main();
	ax::Label* label = node ? node->cold()._textLabel : nullptr;
	if (!label) return;
	const std::string text = obj->gd->text;
	const ax::Vec2 origin = obj->getPosition();
	struct Glyph { std::string s; ax::Vec2 at; };
	std::vector<Glyph> glyphs;
	int index = 0;
	for (size_t i = 0; i < text.size(); index++)
	{
		const unsigned char b = (unsigned char)text[i];
		const size_t n = (b & 0xe0) == 0xc0 ? 2 : (b & 0xf0) == 0xe0 ? 3 : (b & 0xf8) == 0xf0 ? 4 : 1;
		const std::string s = text.substr(i, n);
		i += n;
		if (s == " ") continue;
		ax::Sprite* letter = label->getLetter(index);
		if (!letter) continue;
		glyphs.push_back({s, toGameLayer(letter->getParent()->convertToWorldSpace(letter->getPosition()))});
	}
	removeObject(obj, false);
	std::vector<EdObj*> made;
	for (const Glyph& g : glyphs)
	{
		EdObj* n = createObject(0x392, g.at, false);
		if (!n) continue;
		if (_editorUI) _editorUI->duplicateValuesFrom(n, obj);
		n->gd->text = g.s;
		n->gd->f<bool>(0x485) = true;
		refreshObjectNodes(n);
		// the first letter of the new object sits where the glyph did
		ax::Vec2 pos = g.at;
		if (GameObject* m = n->main())
			if (ax::Label* l = m->cold()._textLabel)
				if (ax::Sprite* first = l->getLetter(0))
					pos -= toGameLayer(first->getParent()->convertToWorldSpace(first->getPosition())) - n->getPosition();
		gdobj::setObjectPosition(*n->gd, pos.x, pos.y);
		removeObjectFromSection(n);
		addToSection(n);
		refreshObjectNodes(n);
		made.push_back(n);
	}
	(void)origin;
	if (_editorUI) _editorUI->selectObjects(made, true);
}
