// The object commands of GD 2.2091's EditorCommandsPopup (FUN_14017daf0). New group IDs are handed out in ascending
// order, not GD's hash-table order, so which old group gets which new ID may differ.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"

using namespace ax;
using gdobj::GDObj;

namespace
{
	// GameObject::isSpawnableTrigger 0x29f650
	bool isSpawnableTrigger(int id)
	{
		static const std::set<int> kIds = {
			0x1d, 0x1e, 0x20, 0x21, 0x69, 0x2e8, 899, 900, 0x385, 0x393, 0x3ee, 0x3ef, 0x419, 0x4f4, 0x542, 0x543, 0x5f0, 0x631,
			0x63b, 0x64b, 0x64c, 0x64d, 0x650, 0x713, 0x714, 0x716, 0x717, 0x719, 0x71a, 0x71b, 0x778, 0x779, 0x77a, 0x77c, 0x77d,
			0x78b, 0x78c, 0x78e, 0x78f, 0x7df, 0x80e, 0x80f, 0x812, 0x813, 0x814, 0xb53, 0xb54, 0xb55, 0xb57, 0xb58, 0xb59, 0xb5b,
			0xb5d, 0xb5e, 0xb5f, 0xb60, 0xb61, 0xb62, 0xb63, 0xb64, 0xb65, 0xb67, 0xb68, 0xb69, 0xb6a, 0xb6b, 0xb6c, 0xb6d, 2999,
			0xbbe, 0xbbf, 0xbc0, 0xbc1, 0xbc2, 0xbc3, 0xbc4, 0xbc5, 0xbc6, 0xbc7, 0xbc8, 0xbc9, 0xbca, 0xbcb, 0xbcc, 0xbcd, 0xbce,
			0xbcf, 0xbd0, 0xbd5, 0xbd6, 0xbd7, 0xbd9, 0xe10, 0xe12, 0xe13, 0xe14, 0xe15, 0xe16, 0xe17, 0xe18, 0xe19, 0xe1c, 0xe1d,
			0xe1e, 0xe1f, 0xe21, 0xe22, 0xe23, 0xe24, 0xe38, 0xe39, 0xe47, 0xe4c, 0xe4d, 0xe4e, 0xe4f};
		return kIds.count(id) != 0;
	}

	bool xOrder(EdObj* a, EdObj* b) { return (int)(a->gd->f<float>(0x3c8) - b->gd->f<float>(0x3c8)) < 0; }   // FUN_14019f170
	bool yOrder(EdObj* a, EdObj* b) { return (int)(a->gd->f<float>(0x3cc) - b->gd->f<float>(0x3cc)) < 0; }   // FUN_14019f1c0

	void removeFromGroup(GDObj& o, int g)
	{
		short& count = o.f<short>(0x498);
		for (int i = 0; i < count; i++)
		{
			if (o.groups[i] != g) continue;
			for (int j = i; j + 1 < count; j++) o.groups[j] = o.groups[j + 1];
			o.groups[count - 1] = 0;
			count--;
			return;
		}
	}

	// the GJSpriteColor's channel: +0 the custom one unless it is 0 or the default's, else +4 the default
	int spriteChannel(const GDObj& o, int part)
	{
		if (o.f<uint64_t>(part == 0 ? 0x450 : 0x458) == 0) return 0;
		const int* c = reinterpret_cast<const int*>(o.color[part]);
		return (c[1] == c[0] || c[0] == 0) ? c[1] : c[0];
	}

	bool isPlainChannel(gdobj::GDColorAction& a)
	{
		const unsigned char* rgb = reinterpret_cast<const unsigned char*>(&a.f<char>(0x48));
		return rgb[0] == 255 && rgb[1] == 255 && rgb[2] == 255 && a.f<float>(0x60) == 1.f && a.f<int>(0x78) == 0 &&
			   !a.f<bool>(0x54) && a.f<int>(0x58) < 1;
	}
}

// getNextFreeGroupID 0x3f7d10: the first ID >= kA?? (+0x1bc) no object, trigger or `used` holds (the settings' own set
// is not read yet)
int EditorUI::nextFreeGroupID(const std::set<int>& used)
{
	std::set<int> taken = used;
	for (EdObj* e : _editorLayer->objects())
	{
		const GDObj& o = *e->gd;
		for (int i = 0; i < o.f<short>(0x498) && i < 10; i++) taken.insert(o.groups[i]);
		if (o.f<int>(0x4e8) == 1 && (o.id() != 0x3ee || o.f<int>(0x658) == 1))
			for (int off : {0x5c8, 0x5cc, 0x6a0, 0x694})
				if (o.f<int>(off) > 0) taken.insert(o.f<int>(off));
	}
	int id = std::max(_editorLayer->_gdSettings->f<int>(0x1bc), 1);
	if (id > 9999) return id;
	while (taken.count(id) && id + 1 <= 9999) id++;
	return id;
}

// replaceGroupID 0x1b8ab0
void EditorUI::replaceGroupID(EdObj* obj, int oldID, int newID)
{
	GDObj& o = *obj->gd;
	for (int i = 0; i < o.f<short>(0x498) && i < 10; i++)
		if (o.groups[i] == oldID)
		{
			removeFromGroup(o, oldID);
			gdobj::addObjectToGroup(o, newID);
			break;
		}
	if (o.f<int>(0x4e8) != 1) return;
	const int clamped = std::clamp(newID, 0, 9999);
	if (o.f<int>(0x5c8) == oldID) o.f<int>(0x5c8) = clamped;
	if (o.f<int>(0x5cc) == oldID) o.f<int>(0x5cc) = clamped;
	if (o.f<int>(0x6a0) == oldID) o.f<int>(0x6a0) = newID;
	if (o.f<int>(0x694) == oldID) o.f<int>(0x694) = newID;
	switch (o.id())
	{
	case 0x385:
		if (o.f<int>(0x608) == oldID) o.f<int>(0x608) = newID;
		break;
	case 0x4f4:   // SpawnTriggerGameObject::changeRemap, both sides
		for (size_t i = 0; i + 3 < o.intList.size(); i += 4)
		{
			if (o.intList[i] == oldID) o.intList[i] = o.intList[i + 1] = newID;
			if (o.intList[i + 2] == oldID) o.intList[i + 2] = newID;
		}
		break;
	case 0x814:
		for (size_t i = 0; i + 3 < o.intList.size(); i += 4)
			if (o.intList[i] == oldID) o.intList[i] = newID;
		break;
	case 0xb57:
		for (int off : {0x74c, 0x750, 0x754, 0x758})
			if (o.f<int>(off) == oldID) o.f<int>(off) = newID;
		break;
	default: break;
	}
}

// dynamicGroupUpdate 0x1b8200: reGroup = every group the selection holds or targets gets a new ID; else (Build Helper)
// only the groups it targets that it also holds
void EditorUI::dynamicGroupUpdate(bool reGroup)
{
	auto objs = getSelectedObjects();
	if (objs.empty()) return;
	std::set<int> held, target;
	for (EdObj* e : objs)
	{
		GDObj& o = *e->gd;
		for (int i = 0; i < o.f<short>(0x498) && i < 10; i++) held.insert(o.groups[i]);
		if (o.id() == 0x718)
		{
			if (o.f<int>(0x6a0) > 0) held.insert(o.f<int>(0x6a0));
		}
		else if (o.id() == 0xb57)
			o.f<int>(0x748) = nextFreeGroupID({});
	}
	std::set<int>& list = reGroup ? held : target;
	for (EdObj* e : objs)
	{
		const GDObj& o = *e->gd;
		if (o.f<int>(0x4e8) != 1) continue;
		int first = o.f<int>(0x5c8);
		if (o.id() == 0x3ee && o.f<int>(0x658) == 0 && first > 999) first = 0;
		list.insert(first);
		list.insert(o.f<int>(0x5cc));
		list.insert(o.f<int>(0x6a0));
		list.insert(o.f<int>(0x694));
		switch (o.id())
		{
		case 0x385: list.insert(o.f<int>(0x608)); break;
		case 0x4f4:
			for (size_t i = 0; i + 3 < o.intList.size(); i += 4)
			{
				list.insert(o.intList[i + 2]);
				if (reGroup) list.insert(o.intList[i]);
			}
			break;
		case 0x814:
			for (size_t i = 0; i + 3 < o.intList.size(); i += 4) list.insert(o.intList[i]);
			break;
		case 0xb57:
			for (int off : {0x74c, 0x750, 0x754, 0x758}) list.insert(o.f<int>(off));
			break;
		default: break;
		}
	}
	list.erase(0);
	std::set<int> given;
	const std::set<int> ids = list;
	for (int id : ids)
	{
		if (!reGroup && !held.count(id)) continue;
		const int fresh = nextFreeGroupID(given);
		for (EdObj* e : objs)
		{
			replaceGroupID(e, id, fresh);
		}
		given.insert(fresh);
	}
	updateButtons();
}

// assignNewGroups 0x1b8e70: each object, in order along the axis, joins a group of its own
void EditorUI::assignNewGroups(bool groupY)
{
	auto objs = getSelectedObjects();
	if (objs.empty()) return;
	std::sort(objs.begin(), objs.end(), groupY ? yOrder : xOrder);
	for (EdObj* e : objs) gdobj::addObjectToGroup(*e->gd, nextFreeGroupID({}));
	updateButtons();
}

// createLoop 0x1b9360: the spawnable triggers, per column, behind a chain of spawn triggers
void EditorUI::createLoop()
{
	auto objs = getSelectedObjects();
	if (objs.empty()) return;
	objs.erase(std::remove_if(objs.begin(), objs.end(), [](EdObj* e) { return !isSpawnableTrigger(e->id()); }), objs.end());
	std::sort(objs.begin(), objs.end(), xOrder);
	std::vector<std::vector<EdObj*>> columns;
	float minX = 0.f, maxY = 0.f;
	for (EdObj* e : objs)
	{
		const float x = e->gd->f<float>(0x3c8), y = e->gd->f<float>(0x3cc);
		e->gd->f<bool>(0x5d1) = true;
		e->gd->f<bool>(0x690) = true;
		if (x < minX || minX == 0.f) minX = x;
		if (maxY < y || maxY == 0.f) maxY = y;
		if (columns.empty() || 0.1f < x - columns.back()[0]->gd->f<float>(0x3c8)) columns.push_back({e});
		else columns.back().push_back(e);
	}
	const int firstGroup = nextFreeGroupID({});
	int group = firstGroup;
	EdObj* head = createObject(0x4f4, Vec2(minX, maxY + 90.f));
	if (head) head->gd->f<int>(0x5c8) = std::clamp(group, 0, 9999);
	const float startTime = _editorLayer->timeAtX(minX);
	float delay = 0.f, total = 0.f;
	const int last = (int)columns.size() - 1;
	for (int i = 0; i <= last; i++)
	{
		float span = delay;
		if (i < last) span = _editorLayer->timeAtX(columns[i + 1][0]->gd->f<float>(0x3c8)) - startTime;
		int next = group;
		for (size_t j = 0; j < columns[i].size(); j++)
		{
			EdObj* e = columns[i][j];
			gdobj::addObjectToGroup(*e->gd, group);
			if (j != 0) continue;
			next = firstGroup;
			if (i != last) next = nextFreeGroupID({});
			delay = i != last ? span - total : span;
			EdObj* spawn = createObject(0x4f4, Vec2(e->gd->f<float>(0x3c8), maxY + 60.f));
			if (!spawn) continue;
			gdobj::addObjectToGroup(*spawn->gd, group);
			spawn->gd->f<int>(0x5c8) = std::clamp(next, 0, 9999);
			spawn->gd->f<float>(0x780) = delay;
			spawn->gd->f<bool>(0x5d1) = true;
			spawn->gd->f<bool>(0x690) = true;
			total += delay;
		}
		group = next;
	}
	updateButtons();
}

// FUN_1402017a0 (the sticky-group branch is not ported: sticky groups are not)
void EditorUI::distributeObjects(std::vector<EdObj*> objs, bool yAxis)
{
	if (objs.size() < 3) return;
	std::sort(objs.begin(), objs.end(), yAxis ? yOrder : xOrder);
	Vec2 mn = objs[0]->getPosition(), mx = mn;
	for (EdObj* e : objs)
	{
		const Vec2 p = e->getPosition();
		mn.x = std::min(mn.x, p.x);
		mn.y = std::min(mn.y, p.y);
		mx.x = std::max(mx.x, p.x);
		mx.y = std::max(mx.y, p.y);
	}
	if (mn.x == mx.x && mn.y == mx.y) return;
	createUndoObject(false);
	const Vec2 step = (mx - mn) * (1.f / (float)(objs.size() - 1));
	for (size_t i = 1; i + 1 < objs.size(); i++)
	{
		const Vec2 p = objs[i]->getPosition();
		Vec2 to = p;
		if (yAxis) to.y = (float)i * step.y + mn.y;
		else to.x = (float)i * step.x + mn.x;
		moveObject(objs[i], to - p);
	}
	updateButtons();
}

// FUN_1401b9a70: a gradient trigger over 2 or 4 selected objects
void EditorUI::createGradient()
{
	auto objs = _selectedObjects;
	const size_t n = objs.size();
	if (n != 2 && n != 4)
	{
		showNotification("Create gradient failed.");
		return;
	}
	float minX = 0.f, maxX = 0.f, maxY = 0.f;
	for (size_t i = 0; i < n; i++)
	{
		const float x = objs[i]->gd->f<float>(0x3c8), y = objs[i]->gd->f<float>(0x3cc);
		if (i == 0 || x < minX) minX = x;
		if (i == 0 || maxX < x) maxX = x;
		if (i == 0 || maxY < y) maxY = y;
	}
	EdObj* bottomLeft = nullptr;
	EdObj* bottomRight = nullptr;
	EdObj* topLeft = nullptr;
	EdObj* topRight = nullptr;
	bool vertical = false;
	auto X = [](EdObj* e) { return e->gd->f<float>(0x3c8); };
	auto Y = [](EdObj* e) { return e->gd->f<float>(0x3cc); };
	if (n == 2)
	{
		EdObj* a = objs[0];
		EdObj* b = objs[1];
		if (std::fabs(Y(a) - Y(b)) < std::fabs(X(a) - X(b)))
		{
			topLeft = X(a) <= X(b) ? a : b;
			topRight = X(a) <= X(b) ? b : a;
		}
		else
		{
			bottomLeft = Y(a) <= Y(b) ? a : b;
			bottomRight = Y(a) <= Y(b) ? b : a;
		}
	}
	else
	{
		auto sorted = objs;
		std::sort(sorted.begin(), sorted.end(), yOrder);
		EdObj* a = sorted[0];
		EdObj* b = sorted[1];
		EdObj* c = sorted[2];
		EdObj* d = sorted[3];
		bottomLeft = X(a) <= X(b) ? a : b;
		topLeft = X(c) <= X(d) ? c : d;
		bottomRight = bottomLeft == a ? b : a;
		topRight = topLeft == c ? d : c;
		vertical = true;
	}
	auto assign = [this](EdObj* e) {   // FUN_1401ba030
		if (!e) return 0;
		const int id = nextFreeGroupID({});
		gdobj::addObjectToGroup(*e->gd, id);
		return id;
	};
	const int g1 = assign(bottomLeft);
	const int g2 = assign(bottomRight);
	const int g3 = assign(topLeft);
	const int g4 = assign(topRight);
	EdObj* trigger = createObject(0xb57, gridPosition(Vec2((maxX + minX) * 0.5f, maxY + 60.f)));
	if (!trigger)
	{
		showNotification("Create gradient failed.");
		return;
	}
	GDObj& t = *trigger->gd;
	t.f<int>(0x748) = nextFreeGroupID({});
	t.f<bool>(0x75c) = vertical;
	t.f<int>(0x74c) = g1;
	t.f<int>(0x750) = g2;
	t.f<int>(0x754) = g3;
	t.f<int>(0x758) = g4;
	deselectAll();
	selectObject(trigger, true);
	updateButtons();
}

// FUN_1401fb1f0: the outline pieces that go with the selected blocks
void EditorUI::createExtras(std::vector<EdObj*> objs)
{
	for (size_t index = 0; index < objs.size(); index++)
	{
		EdObj* src = objs[index];
		const int id = src->id();
		const Vec2 at(src->gd->f<float>(0x3c8), src->gd->f<float>(0x3cc));
		bool a = false, b = false, c = false, d = false, full = false;
		if ((unsigned)(id - 0x544) < 4)
		{
			Vec2 p[4];
			switch (id)
			{
			case 0x544: p[0] = {30.f, 0.f}; p[1] = {30.f, -30.f}; p[2] = {0.f, -30.f}; p[3] = {0.f, -30.f}; break;
			case 0x545: p[0] = {-30.f, 0.f}; p[1] = {-30.f, -30.f}; p[2] = {0.f, -30.f}; p[3] = {-30.f, 0.f}; break;
			case 0x546: p[0] = {0.f, 30.f}; p[1] = {30.f, 30.f}; p[2] = {30.f, 0.f}; p[3] = {30.f, 0.f}; break;
			default: p[0] = {0.f, 30.f}; p[1] = {-30.f, 30.f}; p[2] = {-30.f, 0.f}; p[3] = {0.f, 30.f}; break;
			}
			for (size_t other = 0; other < objs.size(); other++)
			{
				if (other != index)
				{
					const ax::Rect r = _editorLayer->getObjectRect(objs[other]);
					a = a || r.containsPoint(at + p[0]);
					b = b || r.containsPoint(at + p[1]);
					c = c || r.containsPoint(at + p[2]);
					d = d || r.containsPoint(at + p[3]);
				}
				if (a && b && c) full = true;
				if (full && d) break;
			}
		}
		int made = 0, second = 0;
		Vec2 extra(0.f, 0.f);
		switch (id)
		{
		case 0x544:
			made = full ? 0x548 : 0x56b;
			if (!full && d) { second = 0x56f; extra = Vec2(0.f, -30.f); }
			break;
		case 0x545:
			made = full ? 0x549 : 0x56c;
			if (!full && d) second = 0x570;
			break;
		case 0x546:
			made = full ? 0x54a : 0x56d;
			if (!full && d) second = 0x572;
			break;
		case 0x547:
			made = full ? 0x54b : 0x56e;
			if (!full && d) second = 0x571;
			break;
		case 0x5e6: made = 0x5e9; break;
		case 0x5e7: made = 0x5ea; break;
		case 0x5e8: made = 0x5eb; break;
		default:
			if (id >= 0x597 && id <= 0x5a1) made = id + 0xb;
			break;
		}
		if (!made) continue;
		auto copyLook = [src](EdObj* e) {
			GDObj& n = *e->gd;
			const GDObj& s = *src->gd;
			gdobj::setRotation(n, s.f<float>(0x38));
			gdobj::setFlipX(n, s.f<bool>(0x2c9));
			gdobj::setFlipY(n, s.f<bool>(0x2ca));
			gdobj::setObjectScaleX(n, s.f<float>(0x488));
			gdobj::setObjectScaleY(n, s.f<float>(0x48c));
			n.f<short>(0x4bc) = (short)(s.f<short>(0x4ba) + 2);
		};
		if (EdObj* piece = createObject(made, at))
		{
			copyLook(piece);
			_editorLayer->refreshObjectNodes(piece);
		}
		if (second)
			if (EdObj* piece = createObject(second, at + objectOffsetFor(second) + extra))
			{
				copyLook(piece);
				_editorLayer->refreshObjectNodes(piece);
			}
	}
	updateButtons();
}

// resetUnusedColorChannels 0x3f9cb0
void EditorUI::resetUnusedColors()
{
	std::set<int> used;
	for (EdObj* e : _editorLayer->objects())
	{
		const GDObj& o = *e->gd;
		const int main = spriteChannel(o, 0), detail = spriteChannel(o, 1);
		if (main < 1000) used.insert(main);
		if (detail < 1000) used.insert(detail);
		if (o.id() == 899 && o.f<int>(0x408) < 1000) used.insert(o.f<int>(0x408));
	}
	auto& colors = _editorLayer->_gdSettings->colors;
	colors.erase(std::remove_if(colors.begin(), colors.end(), [&used](const auto& a) {
		const int channel = a->channel();
		return (unsigned)(channel - 1) < 999 && !used.count(channel);
	}), colors.end());
}

// FUN_1401ba1b0: the "checked" flag (+0x6f8) of portals 13, 47, 111, 660, 1331, 1933
void EditorUI::uncheckAllPortals()
{
	for (EdObj* e : _editorLayer->objects())
	{
		const int id = e->id();
		if (id == 13 || id == 47 || id == 111 || id == 660 || id == 1331 || id == 1933) e->gd->f<bool>(0x6f8) = false;
	}
}

// getNextColorChannel 0x3f98e0
int EditorUI::nextColorChannel()
{
	std::set<int> used;
	for (EdObj* e : _editorLayer->objects())
	{
		const GDObj& o = *e->gd;
		const int main = spriteChannel(o, 0), detail = spriteChannel(o, 1);
		if (main < 1000) used.insert(main);
		if (detail < 1000) used.insert(detail);
		if (o.id() == 899 && o.f<int>(0x408) < 1000) used.insert(o.f<int>(0x408));
	}
	auto& S = *_editorLayer->_gdSettings;
	int channel = 1;
	for (;; channel++)
	{
		if (!used.count(channel))
		{
			const bool exists = std::any_of(S.colors.begin(), S.colors.end(), [channel](const auto& a) { return a->channel() == channel; });
			if (!exists || isPlainChannel(S.colorAction(channel))) break;
		}
		if (channel + 1 >= 0x3e9) break;
	}
	return std::min(channel, 999);
}

// copyObjects 0x1c5700, withColor: "#" + "id,channel|id,channel" of the custom channels used
std::string EditorUI::copyObjectsWithColor(const std::vector<EdObj*>& objs)
{
	std::vector<EdObj*> sorted = objs;
	std::string out = copyObjects(sorted, false);
	std::set<int> used;
	for (EdObj* e : sorted)
	{
		if (e->id() == 0x2ed) continue;
		for (int part : {0, 1})
		{
			const int channel = spriteChannel(*e->gd, part);
			if ((unsigned)(channel - 1) < 999) used.insert(channel);
		}
	}
	if (used.empty()) return out;
	std::string colors;
	for (int channel : used)
	{
		if (!colors.empty()) colors += "|";
		colors += std::to_string(channel) + "," + gdobj::colorActionString(_editorLayer->_gdSettings->colorAction(channel));
	}
	return out + "#" + colors;
}

// pasteObjects 0x1c6100, withColor: a channel already in use comes in on a free one, and the objects follow it
std::vector<EdObj*> EditorUI::pasteObjectsWithColor(const std::string& str)
{
	const size_t hash = str.find('#');
	if (hash == std::string::npos) return pasteObjects(str, false);
	const std::vector<EdObj*> made = pasteObjects(str.substr(0, hash), false);
	auto& S = *_editorLayer->_gdSettings;
	std::map<int, int> moved;
	std::vector<gdobj::GDColorAction*> actions;
	size_t pos = hash + 1;
	while (pos < str.size())
	{
		size_t bar = str.find('|', pos);
		if (bar == std::string::npos) bar = str.size();
		const std::string entry = str.substr(pos, bar - pos);
		pos = bar + 1;
		const size_t comma = entry.find(',');
		if (comma == std::string::npos) continue;
		const int channel = std::atoi(entry.c_str());
		gdobj::GDColorAction* action = &S.colorAction(channel);
		bool skip = false;
		if (!isPlainChannel(*action))
		{
			const int fresh = nextColorChannel();
			if ((unsigned)(fresh - 1) > 0x3e6) skip = true;
			else
			{
				action = &S.colorAction(fresh);
				moved[channel] = fresh;
			}
		}
		if (!skip)
		{
			const int keep = action->channel();
			gdobj::setupColorFromString(*action, entry.substr(comma + 1));
			action->f<int>(0x5c) = keep;
			actions.push_back(action);
			_editorLayer->syncColorChannel(keep);
		}
		if (moved.empty()) continue;
		for (auto* a : actions)
		{
			auto it = moved.find(a->f<int>(0x78));
			if ((unsigned)(a->f<int>(0x78) - 1) < 999 && it != moved.end()) a->f<int>(0x78) = it->second;
		}
		for (EdObj* e : made)
		{
			GDObj& o = *e->gd;
			for (int part : {0, 1})
			{
				if (o.f<uint64_t>(part == 0 ? 0x450 : 0x458) == 0) continue;
				auto it = moved.find(spriteChannel(o, part));
				if (it != moved.end()) reinterpret_cast<int*>(o.color[part])[0] = std::clamp(it->second, 0, 0x44d);
			}
			if (o.id() == 899 || o.id() == 0x3ee)
			{
				if (o.id() == 899 || o.f<int>(0x658) == 0)
				{
					auto it = moved.find(o.f<int>(0x408));
					if (it != moved.end()) o.f<int>(0x408) = it->second;
				}
				auto it = moved.find(o.f<int>(0x66c));
				if (it != moved.end()) o.f<int>(0x66c) = it->second;
			}
		}
	}
	for (EdObj* e : made) _editorLayer->refreshObjectNodes(e);
	return made;
}
