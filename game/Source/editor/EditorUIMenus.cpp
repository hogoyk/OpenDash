// EditorUI's delete menu (setupDeleteMenu 0x1f42a0, updateDeleteButtons 0x1f5100) and view menu (0x1f6e80, 0x1f7f60,
// 0x1f8440, 0x1f81b0, 0x1f80f0). Floats via tools/gd_float_args.py, strings via tools/gd_str.py.
#include "EditorUI.h"
#include "ColorSetupPopups.h"
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "GameObject.h"
#include "GameToolbox/getTextureString.h"
#include "MenuItemSpriteExtra.h"
#include "SetIDPopup.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include <fmt/format.h>

using namespace ax;

namespace
{
	float screenBottom() { return Director::getInstance()->getVisibleOrigin().y; }
	Size winSize() { return Director::getInstance()->getCanvasSize(); }

	// ObjectToolbox +0x140 (the id's frame), as a sprite frame
	SpriteFrame* objectFrame(int id)
	{
		const char* f = GameObject::gdFrameForKey(id);
		return f ? SpriteFrameCache::getInstance()->getSpriteFrameByName(f) : nullptr;
	}

	// GameObject::isSpecialObject (0x29fa60; the table at 0x29fad0 for 914..924)
	bool isSpecialObject(int id)
	{
		switch (id)
		{
		case 914: case 918: case 919: case 920: case 921: case 923: case 924:
		case 1327: case 1328: case 1584: case 1615: case 1936: case 1937: case 1938: case 1939: case 2012:
			return true;
		}
		return false;
	}

	// the frame on `s`, scaled to fit `limit`, never above 1 (0x1f5100)
	void setIcon(Sprite* s, SpriteFrame* frame, float limit)
	{
		s->setSpriteFrame(frame);
		s->setVisible(true);
		const Size cs = s->getContentSize();
		float k = limit / std::max(cs.width, cs.height);
		if (k > 1.f) k = 1.f;
		s->setScale(k);
	}

	Sprite* emptySprite()
	{
		auto* s = Sprite::create();
		s->setTextureRect(Rect(0.f, 0.f, 0.f, 0.f));
		s->setOpacity(0);
		s->setCascadeOpacityEnabled(false);
		return s;
	}
}

// EditorUI::setupDeleteMenu (0x1f42a0)
void EditorUI::setupDeleteMenu()
{
	const float W = winSize().width;
	_deleteMenu = GDMenu::create();
	addChild(_deleteMenu, 2);
	_deleteMenu->setPosition(Vec2(W * 0.5f, _toolbarHeight * 0.5f + screenBottom()));

	_deleteBtn = getSpriteButton("edit_delBtn_001.png", [this](Node*) { onDeleteSelected(); }, _deleteMenu, 0.9f, 4, Vec2(0.f, -1.f), 0.f);
	const Vec2 origin(W * 0.5f - 5.f, (screenBottom() + _toolbarHeight) - 6.f);
	const Vec2 left = _deleteMenu->convertToNodeSpace(Vec2((((origin.x - 108.f) - 10.f) - 18.f) + 18.f, origin.y - 18.f));
	_deleteBtn->setPosition(left);

	// delete every start position (0x1b0f30)
	{
		auto* s = emptySprite();
		auto* a = Sprite::createWithSpriteFrameName("GJ_deleteAllIcon_001.png");
		s->addChild(a);
		a->setPosition(Vec2(0.f, 8.f));
		auto* b = Sprite::createWithSpriteFrameName("edit_eStartPosBtn_001.png");
		s->addChild(b);
		b->setPosition(Vec2(0.f, -8.f));
		b->setScale(0.7f);
		auto* it = getSpriteButton(s, [this](Node*) { onDeleteStartPos(); }, _deleteMenu, 0.9f, 4, Vec2(0.f, 0.f), 0.f);
		it->setPosition(left + Vec2(40.f, 0.f));
	}
	// delete every object of the selected object's id (0x1b0e60)
	{
		auto* s = emptySprite();
		auto* a = Sprite::createWithSpriteFrameName("GJ_deleteAllIcon_001.png");
		s->addChild(a);
		a->setPosition(Vec2(0.f, 8.f));
		_delSameIcon = Sprite::create();
		s->addChild(_delSameIcon);
		_delSameIcon->setPosition(Vec2(0.f, -8.f));
		_delSameBtn = getSpriteButton(s, [this](Node*) { onDeleteAllOfSelected(); }, _deleteMenu, 0.9f, 4, Vec2(0.f, 0.f), 0.f);
		_delSameBtn->setPosition(left + Vec2(0.f, -40.f));
	}

	const Vec2 right = _deleteMenu->convertToNodeSpace(Vec2(origin.x + 108.f + 10.f, origin.y - 18.f));
	const Vec2 zero(0.f, 0.f);   // (DAT_14090a768 = CCPointZero)
	auto filter = [&](const char* frame, int tag) {
		auto* it = getSpriteButton(frame, [this](Node* n) { onDeleteFilter(n); }, _deleteMenu, 0.9f, 4, zero, 0.f);
		it->setTag(tag);
		return it;
	};
	_filterNoneBtn = filter("deleteFilter_none_001.png", 0);
	_filterNoneBtn->setPosition(right + Vec2(-40.f, 0.f));
	_filterStaticBtn = filter("deleteFilter_static_001.png", 2);
	_filterStaticBtn->setPosition(right);
	_filterDetailBtn = filter("deleteFilter_details_001.png", 1);
	_filterDetailBtn->setPosition(right + Vec2(-40.f, -40.f));
	{
		auto* s = Sprite::createWithSpriteFrameName("deleteFilter_custom_001.png");
		_filterCustomIcon = Sprite::create();
		s->addChild(_filterCustomIcon, -1);
		_filterCustomIcon->setPosition(s->convertToNodeSpace(Vec2(0.f, -4.f)));
		_filterCustomBtn = getSpriteButton(s, [this](Node* n) { onDeleteFilter(n); }, _deleteMenu, 0.9f, 4, zero, 0.f);
		_filterCustomBtn->setTag(3);
		_filterCustomBtn->setPosition(right + Vec2(0.f, -40.f));
	}

	auto* info = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	info->setScale(0.6f);
	auto* infoBtn = MenuItemSpriteExtra::create(info, [](Node*) {
		AlertLayer::create("Delete Filters",
						   "<co>Only remove certain objects.</c>\n<cy>Static:</c> Blocks, Spikes...\n<cg>Details</c>: Details, portals, "
						   "triggers...\n<cl>Custom</c>: Selected object\n<cr>None:</c> Disabled",
						   "OK", 300.f, nullptr)
			->show();
	});
	infoBtn->setSizeMult(1.5f);   // (+0x174 = 1.5)
	_deleteMenu->addChild(infoBtn);
	infoBtn->setPosition(_deleteMenu->convertToNodeSpace(origin + Vec2(160.f, -8.f)));

	auto* gm = GameManager::getInstance();
	auto textBtn = [&](int value) {
		return ButtonSprite::create(fmt::format("{}", value), 0x18, 0, 0.8f, true, GameToolbox::getTextureString("bigFont.fnt"),
									GameToolbox::getTextureString("GJ_button_04.png"), 40.f);
	};
	_groupFilterSprite = textBtn(gm->getIntGameVariable("0133"));
	_groupFilterSprite->setScale(0.9f);
	auto* groupBtn = MenuItemSpriteExtra::create(_groupFilterSprite, [this](Node*) { onGroupIDFilter(); });
	_deleteMenu->addChild(groupBtn);
	groupBtn->setPosition(right + Vec2(-80.f, 0.f));

	_colorFilterSprite = textBtn(gm->getIntGameVariable("0139"));
	_colorFilterSprite->setScale(0.9f);
	auto* colorBtn = MenuItemSpriteExtra::create(_colorFilterSprite, [this](Node*) { onColorIDFilter(); });
	_deleteMenu->addChild(colorBtn);
	colorBtn->setPosition(right + Vec2(-80.f, -40.f));

	auto* clear = getSpriteButton("edit_delBtn_001.png", [this](Node*) { onClearFilters(); }, _deleteMenu, 0.9f, 4, Vec2(0.f, -1.f), 0.f);
	clear->setPosition(right + Vec2(-120.f, -40.f));
	auto* find = getSpriteButton("edit_findBtn_001.png", [this](Node*) {
		if (!_paused) onEditorWindow(3);   // LAB_1401b20d0
	}, _deleteMenu, 0.9f, 4, Vec2(0.f, -1.f), 0.f);
	find->setPosition(right + Vec2(-120.f, 0.f));
}

// 0x1f5100: the filter buttons, the custom icon, the "all of this id" icon, what is usable
void EditorUI::updateDeleteButtons()
{
	if (!_deleteMenu) return;
	auto* gm = GameManager::getInstance();
	const int filter = gm->getIntGameVariable("0005");
	auto bg = [&](MenuItemSpriteExtra* it, bool on) {
		static_cast<ButtonSprite*>(it->getSprite())->updateBGImage(GameToolbox::getTextureString(on ? "GJ_button_02.png" : "GJ_button_04.png"));
	};
	bg(_filterNoneBtn, filter == 0);
	bg(_filterStaticBtn, filter == 2);
	bg(_filterDetailBtn, filter == 1);
	bg(_filterCustomBtn, filter == 3);

	const int single = _selectedObject ? _selectedObject->id() : 0;
	SpriteFrame* customFrame = nullptr;
	if (filter == 3)
		customFrame = objectFrame(gm->getIntGameVariable("0006"));
	else if (_selectedObject && !isSpecialObject(single))
		customFrame = objectFrame(single);
	if (customFrame)
		setIcon(_filterCustomIcon, customFrame, 20.f);
	else
		_filterCustomIcon->setVisible(false);

	SpriteFrame* sameFrame = nullptr;
	if (_selectedObject && _selectedObjects.empty() && !isSpecialObject(single)) sameFrame = objectFrame(single);
	if (sameFrame)
		setIcon(_delSameIcon, sameFrame, 15.f);
	else
		_delSameIcon->setVisible(false);

	// setEnabled + ButtonSprite colour (label, sprite, background) a6a6a6 / white (0x7033d0 / 0x7033d4); no opacity here
	auto usable = [](MenuItemSpriteExtra* it, bool on) {
		it->setEnabled(on);
		static_cast<ButtonSprite*>(it->getSprite())->setColor(on ? Color32(255, 255, 255, 255) : Color32(166, 166, 166, 255));
	};
	usable(_deleteBtn, _selectedObject || !_selectedObjects.empty());
	usable(_delSameBtn, _selectedObject && _selectedObjects.empty());
	usable(_filterCustomBtn, filter == 3 || (_selectedObject && _selectedObjects.empty()));
}

// 0x1b1c30: tags 0 none, 1 details, 2 static (gv 0005 = the tag), 3 custom (without a selected object the filter goes off,
// with one gv 0005 = 3 and gv 0006 = its id)
void EditorUI::onDeleteFilter(Node* sender)
{
	auto* gm = GameManager::getInstance();
	const int tag = sender->getTag();
	if (tag >= 0 && tag <= 2)
		gm->setIntGameVariable("0005", tag);
	else if (tag == 3)
	{
		if (!_selectedObject)
			gm->setIntGameVariable("0005", 0);
		else
		{
			gm->setIntGameVariable("0005", 3);
			gm->setIntGameVariable("0006", _selectedObject->id());
		}
	}
	updateDeleteButtons();
}

// 0x1b0e60
void EditorUI::onDeleteAllOfSelected()
{
	if (!_selectedObject) return;
	const int id = _selectedObject->id();
	deselectAll();
	const int before = _editorLayer->objectCount();
	_editorLayer->removeAllObjectsOfType(id);
	_editorLayer->_objectsDeleted += before - _editorLayer->objectCount();
	updateButtons();
}

// 0x1b0f30
void EditorUI::onDeleteStartPos()
{
	deselectAll();
	const int before = _editorLayer->objectCount();
	_editorLayer->removeAllObjectsOfType(31);
	_editorLayer->_objectsDeleted += before - _editorLayer->objectCount();
}

// onGroupIDFilter 0x1b1550: SetIDPopup(gv 0133, 0, 9999, "GroupID Filter", "OK", reset, 0, 0, numberInput), tag 1. Closed
// (0x1b10b0): gv 0133, the button's text.
void EditorUI::onGroupIDFilter()
{
	SetIDPopup::create(GameManager::getInstance()->getIntGameVariable("0133"), 0, 9999, "GroupID Filter", "OK", true, 0, 0.f, [this](int v) {
		GameManager::getInstance()->setIntGameVariable("0133", v);
		_groupFilterSprite->setString(fmt::format("{}", v));
	})->show();
}

// menuItemFromObjectString 0x1b1770 (a wrong name in the bindings): SetColorIDPopup 0x3a6350, tag 2. Closed (0x1b10b0):
// gv 0139, the button shows the number below 1000, else textForColorIdx.
void EditorUI::onColorIDFilter()
{
	showSetColorIDPopup(GameManager::getInstance()->getIntGameVariable("0139"), [this](int v) {
		GameManager::getInstance()->setIntGameVariable("0139", v);
		_colorFilterSprite->setString(v < 1000 ? fmt::format("{}", v) : specialColorName(v));
	});
}

// 0x1b19c0: DAT_1406fe790 = "0"
void EditorUI::onClearFilters()
{
	auto* gm = GameManager::getInstance();
	gm->setIntGameVariable("0133", 0);
	_groupFilterSprite->setString("0");
	gm->setIntGameVariable("0139", 0);
	_colorFilterSprite->setString("0");
}

// --- the view menu ------------------------------------------------------------------------------------------------------

namespace
{
	struct ViewButton { const char* frame; int tag; const char* gv; float offsetY; float scale; const char* text; };
	// 0x1f6e80's calls in order; the names of 0x1f8440's messages by tag
	const ViewButton kViewButtons[] = {
		{"edit_previewModeBtn_001.png", 9, "0036", -2.f, 1.3f, "Preview Mode: "},
		{"edit_hitboxesBtn_001.png", 0xb, "0045", -2.f, 1.3f, "Show Hitboxes: "},
		{"edit_showHiddenBtn_001.png", 10, "0121", -2.f, 1.3f, "Hide Invisible: "},
		{"edit_LDMBtn_001.png", 0x14, "0209", -2.f, 1.3f, "LDM: "},
		{"edit_animsBtn_001.png", 8, "0118", -1.5f, 1.35f, "Preview Anims: "},
		{"edit_particlesBtn_001.png", 7, "0117", -2.f, 1.3f, "Preview Particles: "},
		{"edit_shadersBtn_001.png", 6, "0158", -2.f, 1.3f, "Preview Shaders: "},
		{"edit_groundBtn_001.png", 5, "0037", -2.f, 1.3f, "Show Ground: "},
		{"edit_objInfoBtn_001.png", 4, "0041", -2.f, 1.3f, "Object Info: "},
		{"edit_gridBtn_001.png", 3, "0038", -2.f, 1.3f, "Show Grid: "},
		{"edit_selectFilterBtn_001.png", 2, "0064", -2.f, 1.3f, "Select Filter: "},
		{"edit_ignoreDamageBtn_001.png", 1, "0009", -2.f, 1.3f, "Ignore Damage: "},
		{"edit_effectLinesBtn_001.png", 0xc, "0043", -2.f, 1.3f, "Effect Lines: "},
		{"edit_durationLinesBtn_001.png", 0xd, "0058", -2.f, 1.3f, "Duration Lines: "},
		{"edit_songLinesBtn_001.png", 0xe, "", -2.f, 1.3f, "Song Guidelines: "},
		{"edit_bpmLinesBtn_001.png", 0xf, "", -2.f, 1.3f, "BPM Lines: "},
		{"edit_keyframeLinesBtn_001.png", -16, "0182", -2.f, 1.3f, "Keyframe Lines: "},
		{"deathMarker_x_white_001.png", 0x11, "", 0.f, 0.6f, "Local Markers: "},
		{"deathMarker_red_global_001.png", 0x12, "", 0.f, 0.6f, "Global Markers: "},
		{"deathMarker_bg_001.png", 0x13, "", 0.f, 0.6f, "Marker Labels: "},
		{"edit_traceInBtn_001.png", 0x15, "", -2.f, 1.3f, "Live Trace In: "},
		{"edit_traceOutBtn_001.png", 0x16, "", -2.f, 1.3f, "Live Trace Out: "},
	};
	// the statics 0x909784 local markers, 0x909786 global markers, 0x8fe354 labels, 0x909787 trace in, 0x909785 trace out
	bool sLocalMarkers = false, sGlobalMarkers = false, sMarkerLabels = true, sTraceIn = false, sTraceOut = false;

	const ViewButton* viewButton(int tag)
	{
		for (const auto& b : kViewButtons)
			if (b.tag == tag) return &b;
		return nullptr;
	}
}

bool EditorUI::liveTraceIn() { return sTraceIn; }
bool EditorUI::markersLocal() { return sLocalMarkers; }
bool EditorUI::markersGlobal() { return sGlobalMarkers; }
bool EditorUI::markerLabels() { return sMarkerLabels; }
bool EditorUI::liveTraceOut() { return sTraceOut; }

void EditorUI::setupViewMenu()
{
	std::vector<ax::Node*> items;
	for (const auto& v : kViewButtons)
	{
		// 0x1f7f60: getSpriteButton(frame, 0x1f8410, no menu, 0.9, bg 4, offset, 0), the ButtonSprite's sprite scaled
		auto* it = getSpriteButton(v.frame, [this](Node* n) { toggleViewOption(n->getTag()); }, nullptr, 0.9f, 4, Vec2(0.f, v.offsetY), 0.f);
		static_cast<ButtonSprite*>(it->getSprite())->getTopSprite()->setScale(v.scale);
		it->setTag(v.tag);
		_viewButtons[v.tag] = it;
		items.push_back(it);
	}
	const Size w = winSize();
	_viewBar = EditButtonBar::create(items, Vec2(w.width * 0.5f, (screenBottom() + _toolbarHeight) - 6.f), 0, false, 11, 2);
	addChild(_viewBar, 10);
	updateViewButtons();
}

// 0x1f81b0
bool EditorUI::viewOptionOn(int tag)
{
	auto* gm = GameManager::getInstance();
	switch (tag)
	{
	case 0xe: return gm->getGameVariable("showSongMarkers");   // (GameManager +0x3b9: a save key of its own)
	case 0xf: return gm->getGameVariable("showBPMMarkers");     // (+0x3ba)
	case 0x11: return sLocalMarkers;
	case 0x12: return sGlobalMarkers;
	case 0x13: return sMarkerLabels;
	case 0x15: return sTraceIn;
	case 0x16: return sTraceOut;
	}
	const ViewButton* b = viewButton(tag);
	if (!b || !b->gv[0]) return false;
	const bool on = gm->getGameVariable(b->gv);
	return tag < 0 ? !on : on;   // (a negative tag is the inverted variable)
}

// 0x1f80f0
void EditorUI::updateViewButtons()
{
	for (auto& [tag, it] : _viewButtons)
		static_cast<ButtonSprite*>(it->getSprite())->updateBGImage(GameToolbox::getTextureString(viewOptionOn(tag) ? "GJ_button_03.png" : "GJ_button_04.png"));
}

// 0x1f8440
void EditorUI::toggleViewOption(int tag)
{
	auto* gm = GameManager::getInstance();
	LevelEditorLayer& L = *_editorLayer;
	if ((tag == 9 || tag == 0x14) && L._playbackMode != 0)
	{
		showNotification("Stop Playtest First");   // (0x1c1ed0(.., 0, 1))
		return;
	}
	const ViewButton* b = viewButton(tag);
	if (b && b->gv[0]) gm->toggleGameVariable(b->gv);
	switch (tag)
	{
	case 4: toggleObjectInfoLabel(); break;
	case 5: L.setEditorGroundVisible(gm->getGameVariable("0037")); break;   // (+0x3598 = !gv, +0x10f0 setVisible(gv))
	case 7: L.updatePreviewParticles(); break;
	case 8: L.updatePreviewAnims(); break;
	case 9: L.updateEditorMode(); break;
	case 0xe: gm->toggleGameVariable("showSongMarkers"); break;
	case 0xf: gm->toggleGameVariable("showBPMMarkers"); break;
	case 0x11: sLocalMarkers = !sLocalMarkers; L.updateDeathMarkers(); break;
	case 0x12: sGlobalMarkers = !sGlobalMarkers; L.updateDeathMarkers(); break;
	case 0x13: sMarkerLabels = !sMarkerLabels; L.setDeathMarkerLabels(sMarkerLabels); break;
	case 0x14: L._ldmDirty = true; break;   // +0x3d32
	case 0x15: sTraceIn = !sTraceIn; break;
	case 0x16: sTraceOut = !sTraceOut; break;
	}
	L.updateOptions();
	updateViewButtons();
	// the end of 0x1f8440: TextAlertPopup(text, 0.6, 0.6, chatFont), green, added at the top left + (20, -20)
	if (b) showNotification(std::string(b->text) + (viewOptionOn(tag) ? "On" : "Off"));
}
