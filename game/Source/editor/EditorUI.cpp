// GD 2.2091's EditorUI - see EditorUI.h. Offsets / RVAs are the 2.2091 PC exe's.
#include "EditorUI.h"
#include "ObjectEditPopups.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "CircleWave.h"
#include "TextAlertPopup.h"
#include "EditorControls.h"
#include "EditorPauseLayer.h"
#include "EditorWindowPopup.h"
#include "LevelSettingsLayer.h"
#include "ColorSetupPopups.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "GJGameLevel.h"
#include "GameObject.h"
#include "GJRobotSprite.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "UILayer.h"
#include "OnlineUI.h"
#include "Slider.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

using namespace ax;

namespace
{
	struct GDCreateBtn { int id; int bg; };
	struct GDEditorTab { const char* icon; const GDCreateBtn* items; int count; };
#include "EditorTabs.gen.inc"

	float sL() { return OnlineUI::screenLeft(); }
	float sR() { return OnlineUI::screenRight(); }
	float sT() { return OnlineUI::screenTop(); }
	float sB() { return OnlineUI::screenBottom(); }

	const char* bgFrame(int bgType)
	{
		switch (bgType)
		{
		case 2: return "GJ_button_02.png";
		case 3: return "GJ_button_03.png";
		case 4: return "GJ_button_04.png";
		case 5: return "GJ_button_05.png";
		case 6: return "GJ_button_06.png";
		default: return "GJ_button_01.png";
		}
	}
}

EditorUI* EditorUI::create(LevelEditorLayer* layer)
{
	auto* r = new EditorUI();
	if (r->init(layer))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

// EditorUI::getSpriteButton (0x1add30 -> 0x1addc0): the sprite on a GJ_button_0<bgType> ButtonSprite (2..6, else 01),
// fitted in size - 8 when size > 0, else a plain 32 x 32 background; setScale on the ITEM (base scale +0x194 = scale)
MenuItemSpriteExtra* EditorUI::getSpriteButton(ax::Sprite* sprite, std::function<void(ax::Node*)> cb, ax::Menu* menu, float scale,
											   int bgType, Vec2 offset, float size)
{
	const std::string bg = GameToolbox::getTextureString(bgFrame(bgType));
	ButtonSprite* bs;
	if (size > 0.f)
	{
		const Size cs = sprite->getContentSize();
		float k = std::min(32.f / cs.width, 32.f / cs.height);
		if (k > 1.f) k = 1.f;
		bs = ButtonSprite::create(sprite, (int)(size - 8.f), 0, 32.f, k, true, bg, false);
	}
	else
		bs = ButtonSprite::create(sprite, 32, 0, 32.f, 1.f, true, bg, true);
	auto* item = MenuItemSpriteExtra::create(bs, std::move(cb));
	item->useGDItemScale();
	item->setScale(scale);
	item->m_fUnselectedScale = scale;
	if (menu) menu->addChild(item);
	bs->setSpriteOffset(offset);
	bs->updateSpriteBGSize();
	return item;
}

MenuItemSpriteExtra* EditorUI::getSpriteButton(const char* frame, std::function<void(ax::Node*)> cb, ax::Menu* menu, float scale,
											   int bgType, Vec2 offset, float size)
{
	return getSpriteButton(Sprite::createWithSpriteFrameName(frame), std::move(cb), menu, scale, bgType, offset, size);
}

// CCMenuItemSpriteExtra::create(sprite, target, callback) as GD's EditorUI makes its plain buttons: the sprite keeps the
// scale it was given before the item was made (the item is its scaled size), the ITEM scales x1.26 while held
MenuItemSpriteExtra* EditorUI::gdButton(ax::Sprite* sprite, std::function<void(ax::Node*)> cb, ax::Menu* menu)
{
	auto* item = MenuItemSpriteExtra::create(sprite, std::move(cb));
	item->useGDItemScale();
	if (menu) menu->addChild(item);
	return item;
}

void EditorUI::setButtonBG(MenuItemSpriteExtra* item, bool on)
{
	if (!item) return;
	if (auto* bs = dynamic_cast<ButtonSprite*>(item->getSprite()))
		bs->updateBGImage(GameToolbox::getTextureString(on ? "GJ_button_02.png" : "GJ_button_01.png"));
}

// EditorUI::init (2.2091 0x1a9630). GD's menus sit at the screen centre; OpenDash's sit at (0, 0), so the same screen
// points are used directly.
bool EditorUI::init(LevelEditorLayer* layer)
{
	if (!Layer::init()) return false;
	_editorLayer = layer;
	auto gm = GameManager::getInstance();
	const Size win = Director::getInstance()->getVisibleSize();

	// +0x2bc: gv 0193 / 10, 0 outside [5, 300]; +0x2c0 gv 0194; +0x6a8: gv 0238 / 1000, 10 outside [0.01, 300]
	{
		float g = (float)gm->getIntGameVariable("0193") / 10.f;
		if (5.f > g || g > 300.f) g = 0.f;
		_freeMoveGrid = g;
		_gv0194 = gm->getGameVariable("0194");
		float c = (float)gm->getIntGameVariable("0238") / 1000.f;
		if (0.01f > c || c > 300.f) c = 10.f;
		_customMoveStep = c;
	}

	// the position slider (0x1a9a27-0x1a9b4a)
	{
		float t = std::min(1.f, (win.width / win.height - 1.5f) / 0.1f);
		if (0.f > t) t = 0.f;
		_positionSlider = Slider::create([this](SliderThumb* th) { sliderChanged(th->getValue()); }, "slidergroove_02.png",
										 "GJ_moveBtn.png", "GJ_moveSBtn.png", (t * 0.3f + 0.7f) * 0.8f);
	}
	_positionSlider->setBarVisibility(false);
	addChild(_positionSlider, 2);
	_positionSlider->setPosition(Vec2(win.width * 0.5f + 10.f, sT() - 20.f));
	_uiItems.push_back(_positionSlider);

	// the bar: edit_barBG_001; +0x388 = its height, +0x384 = its y + height + 20 + 120, +0x380 = screenBottom + 20
	auto bar = Sprite::create(GameToolbox::getTextureString("edit_barBG_001.png"));
	bar->setScaleX((win.width + 2.f) / bar->getContentSize().width);
	bar->setAnchorPoint(Vec2(0.f, 0.f));
	bar->setPosition(Vec2(sL() - 1.f, sB() - 1.f));
	bar->setOpacity(200);
	_toolbarHeight = bar->getContentSize().height;
	_gameLayerBottom = bar->getPositionY() + bar->getContentSize().height + 20.f + 120.f;
	addChild(bar, 1);
	_uiItems.push_back(bar);
	_selectedMode = 0;   // (+0x5e4 = 0; resetUI(build) below makes it 2)

	_mainMenu = GDMenu::create();
	_mainMenu->setPosition(Vec2(0.f, 0.f));
	addChild(_mainMenu, 2);

	// the mode buttons: tags 2 build / 3 edit / 1 delete / 4 view, then an edit_vLine_001
	auto modeBtn = [&](const char* frame, int tag) {
		auto* b = getSpriteButton(frame, [this](Node* n) { toggleMode(n->getTag()); }, _mainMenu, 1.f, 1, Vec2(0.f, 0.f), 0.f);
		b->setTag(tag);
		Sprite* top = static_cast<ButtonSprite*>(b->getSprite())->getTopSprite();
		top->setScale(1.05f);
		top->setPosition(top->getPosition() + Vec2(0.f, -1.f));
		return b;
	};
	_buildModeBtn = modeBtn("edit_buildBtn_001.png", 2);
	_editModeBtn = modeBtn("edit_editBtn_001.png", 3);
	_deleteModeBtn = modeBtn("edit_deleteBtn_001.png", 1);
	_viewModeBtn = modeBtn("edit_viewBtn_001.png", 4);
	const Vec2 modeBase(sL() + 25.f + 0.f, (sB() + _toolbarHeight) - 26.f);
	_buildModeBtn->setPosition(modeBase);
	_editModeBtn->setPosition(modeBase + Vec2(44.f, 0.f));
	_deleteModeBtn->setPosition(modeBase + Vec2(0.f, -43.f));
	_viewModeBtn->setPosition(modeBase + Vec2(44.f, -43.f));
	{
		auto v = Sprite::createWithSpriteFrameName("edit_vLine_001.png");
		addChild(v, 2);
		v->setPosition(Vec2(sL() + 96.f + 0.f, sB() + _toolbarHeight * 0.5f));
		_uiItems.push_back(v);
	}

	// the toggles: swipe, free move, snap, rotate (bottom right), then an edit_vLine_001
	_swipeBtn = getSpriteButton("edit_swipeBtn_001.png", [this](Node*) { toggleSwipe(); }, _mainMenu, 1.f, 1, Vec2(0.f, 0.f), 0.f);
	_freeMoveBtn = getSpriteButton("edit_freeMoveBtn_001.png", [this](Node*) { toggleFreeMove(); }, _mainMenu, 1.f, 1,
								   Vec2(0.f, -1.f), 0.f);
	_snapBtn = getSpriteButton("edit_snapBtn_001.png", [this](Node*) { toggleSnap(); }, _mainMenu, 1.f, 1, Vec2(0.f, 0.f), 0.f);
	_rotateBtn = getSpriteButton("edit_enableRotateBtn_001.png", [this](Node*) { toggleEnableRotate(); }, _mainMenu, 1.f, 1,
								 Vec2(0.f, 0.f), 0.f);
	_rotateBtn->setPosition(Vec2(sR() - 25.f - 0.f, (sB() + _toolbarHeight) - 26.f));
	_snapBtn->setPosition(_rotateBtn->getPosition() + Vec2(0.f, -43.f));
	_swipeBtn->setPosition(_rotateBtn->getPosition() + Vec2(-44.f, 0.f));
	_freeMoveBtn->setPosition(_snapBtn->getPosition() + Vec2(-44.f, 0.f));
	{
		auto v = Sprite::createWithSpriteFrameName("edit_vLine_001.png");
		addChild(v, 2);
		v->setPosition(Vec2(sR() - 96.f - 0.f, sB() + _toolbarHeight * 0.5f));
		_uiItems.push_back(v);
	}

	// top left: undo, redo, trash, hide; below undo playback, playtest, stop (hidden), zoom in, zoom out
	auto frameSpr = [](const char* f, float scale) {
		auto s = Sprite::createWithSpriteFrameName(f);
		if (scale != 1.f) s->setScale(scale);
		return s;
	};
	_undoBtn = gdButton(frameSpr("GJ_undoBtn_001.png", 1.f), [this](Node*) { onUndo(); }, _mainMenu);
	_undoBtn->setPosition(Vec2(sL() + 25.f + 0.f, sT() - 20.f));
	_redoBtn = gdButton(frameSpr("GJ_redoBtn_001.png", 1.f), [this](Node*) { onRedo(); }, _mainMenu);
	_redoBtn->setPosition(_undoBtn->getPosition() + Vec2(46.f, 0.f));
	_trashBtn = gdButton(frameSpr("GJ_trashBtn_001.png", 0.9f), [this](Node*) { onDeleteSelected(); }, _mainMenu);
	_trashBtn->setPosition(_redoBtn->getPosition() + Vec2(46.f, 0.f));
	_hideBtn = gdButton(frameSpr("sideBtn_hide_001.png", 1.f), [this](Node*) { showUI(false); }, _mainMenu);
	_hideBtn->setPosition(_trashBtn->getPosition() + Vec2(41.f, 0.f));
	_playbackBtn = gdButton(frameSpr("GJ_playMusicBtn_001.png", 1.f), [this](Node*) { onPlayback(); }, _mainMenu);
	_playbackBtn->setPosition(_undoBtn->getPosition() + Vec2(0.f, -45.f));
	_playtestBtn = gdButton(frameSpr("GJ_playEditorBtn_001.png", 1.f), [this](Node*) { onPlaytest(); }, _mainMenu);
	_playtestBtn->setPosition(_playbackBtn->getPosition() + Vec2(0.f, -45.f));
	_stopPlaytestBtn = gdButton(frameSpr("GJ_stopEditorBtn_001.png", 1.f), [this](Node*) { onStopPlaytest(); }, _mainMenu);
	_stopPlaytestBtn->setPosition(_playtestBtn->getPosition() + Vec2(50.f, 0.f));
	_stopPlaytestBtn->setVisible(false);
	auto zIn = gdButton(frameSpr("GJ_zoomInBtn_001.png", 0.8f), [this](Node*) { zoomIn(); }, _mainMenu);
	zIn->setPosition(_playtestBtn->getPosition() + Vec2(0.f, -45.f));
	auto zOut = gdButton(frameSpr("GJ_zoomOutBtn_001.png", 0.8f), [this](Node*) { zoomOut(); }, _mainMenu);
	zOut->setPosition(zIn->getPosition() + Vec2(0.f, -35.f));
	// the sticky-group buttons (link enable / link / link off); +0x393 = gv 0097, +0x394 = gv 0180; with gv 0097 off all
	// three are disabled and hidden
	{
		const Vec2 link = zIn->getPosition() + Vec2(34.f, -17.5f);
		_stickyToggleBtn = gdButton(frameSpr("gj_linkEnableBtn_001.png", 0.83f), [this](Node*) {
			GameManager::getInstance()->toggleGameVariable("0180");   // onStickyToggle 0x1b5020
			_gv0180 = GameManager::getInstance()->getGameVariable("0180");
			updateButtons();
		}, _mainMenu);
		_stickyToggleBtn->setPosition(link + Vec2(0.f, 25.f));
		_groupStickyBtn = gdButton(frameSpr("gj_linkBtn_001.png", 0.83f), [this](Node*) {
			if (!_gv0180 && !_selectedObjects.empty()) { _editorLayer->groupStickyObjects(_selectedObjects); updateButtons(); }   // onGroupSticky 0x1b4f80
		}, _mainMenu);
		_groupStickyBtn->setPosition(link + Vec2(0.f, 0.f));
		_ungroupStickyBtn = gdButton(frameSpr("gj_linkBtnOff_001.png", 0.83f), [this](Node*) {
			if (!_gv0180 && !_selectedObjects.empty()) { _editorLayer->ungroupStickyObjects(_selectedObjects); updateButtons(); }   // onUngroupSticky 0x1b4fd0
		}, _mainMenu);
		_ungroupStickyBtn->setPosition(link + Vec2(0.f, -25.f));
		_stickyControls = gm->getGameVariable("0097");
		_gv0180 = gm->getGameVariable("0180");
		if (!_stickyControls)
			for (auto* b : {_groupStickyBtn, _ungroupStickyBtn, _stickyToggleBtn})
			{
				b->setEnabled(false);
				b->setVisible(false);
			}
	}

	setupDeleteMenu();
	setupCreateMenu();
	createMoveMenu();
	updateEditMenu();
	setupViewMenu();
	// (0x1afc20 here: toggleMode(2) below runs it too)

	// the pause button alone in a CCMenu (z 10), m_volume +0x19c = 0
	auto topMenu = GDMenu::create();
	addChild(topMenu, 10);
	topMenu->setPosition(Vec2(0.f, 0.f));
	_pauseBtn = gdButton(frameSpr("GJ_pauseBtn_001.png", 1.f), [this](Node*) { onPause(); }, topMenu);
	_pauseBtn->setPosition(Vec2(sR() - 20.f - 0.f, sT() - 20.f));

	// resetUI(the build button): mode 2
	toggleMode(2);
	// the game layer at (screenLeft + 0, +0x384 + 30), then constrainGameLayerPosition(-1, -0.5), updateSlider
	_editorLayer->setGameLayerPosition(Vec2(sL() + 0.f, _gameLayerBottom + 30.f));
	constrainGameLayerPosition(-1.f, -0.5f);
	updateSlider();

	// options / config / grid: onSettings 0x1ac4f0, onEditorOptions 0x1ac760 (window 1), onToggleGrid 0x1ae920 (window 4)
	auto settings = gdButton(frameSpr("GJ_optionsBtn02_001.png", 1.f), [this](Node*) { onSettings(); }, topMenu);
	settings->setPosition(Vec2(sR() - 65.f - 0.f, sT() - 20.f));
	auto config = gdButton(frameSpr("sideBtn_config_001.png", 1.f), [this](Node*) { if (!_paused) onEditorWindow(1); }, topMenu);
	config->setPosition(settings->getPosition() + Vec2(-41.f, 0.f));
	auto gridBtn = gdButton(frameSpr("sideBtn_grid_001.png", 1.f), [this](Node*) { onEditorWindow(4); }, topMenu);
	gridBtn->setPosition(config->getPosition() + Vec2(-36.f, 0.f));

	// the edit buttons around P = (screenRight - 24, screenTop - 60), size multiplier +0x174 = 1.2
	const Vec2 side(sR() - 24.f - 0.f, sT() - 60.f);
	auto sideBtn = [&](const char* frame, Vec2 off, std::function<void(Node*)> cb) {
		auto* b = gdButton(frameSpr(frame, 1.f), std::move(cb), topMenu);
		b->setPosition(side + off);
		b->setSizeMult(1.2f);
		return b;
	};
	_duplicateBtn = sideBtn("GJ_duplicateObjectBtn2_001.png", Vec2(0.f, 0.f), [this](Node*) { onDuplicate(); });
	_copyBtn = sideBtn("GJ_copyBtn2_001.png", Vec2(-76.f, 0.f), [this](Node*) { onCopy(); });
	_pasteBtn = sideBtn("GJ_pasteBtn2_001.png", Vec2(-38.f, 0.f), [this](Node*) { onPaste(); });
	_editHSVBtn = sideBtn("GJ_editHSVBtn2_001.png", Vec2(-76.f, -105.f), [this](Node*) { onEditColor(); });
	_editSpecialBtn = sideBtn("GJ_editObjBtn4_001.png", Vec2(-76.f, -35.f), [this](Node*) { editObjectSpecial(); });
	_editObjectBtn = sideBtn("GJ_editObjBtn3_001.png", Vec2(0.f, -35.f), [this](Node*) { editObject(); });
	_deselectBtn = sideBtn("GJ_deSelBtn2_001.png", Vec2(0.f, -105.f), [this](Node*) { onDeselectAll(); });
	_editGroupBtn = sideBtn("GJ_groupIDBtn2_001.png", Vec2(-38.f, -35.f), [this](Node*) { editGroup(); });
	_copyStateBtn = sideBtn("GJ_copyStateBtn_001.png", Vec2(-76.f, -70.f), [this](Node*) { onCopyState(); });
	_pasteStateBtn = sideBtn("GJ_pasteStateBtn_001.png", Vec2(-38.f, -70.f), [this](Node*) { onPasteState(); });
	_pasteColorBtn = sideBtn("GJ_pasteColorBtn_001.png", Vec2(0.f, -70.f), [this](Node*) { onPasteColor(); });
	_goToLayerBtn = sideBtn("GJ_goToLayerBtn_001.png", Vec2(-38.f, -105.f), [this](Node*) { onGoToLayer(); });

	// the editor layer row around L = (screenRight - 46, screenBottom + 123): next / previous / base / next free layer,
	// "All", the lock toggle (an invisible GJ_arrow_03 on the next arrow) and the lock sprite
	const Vec2 L(sR() - 46.f - 0.f, sB() + 123.f);
	{
		auto s = frameSpr("GJ_arrow_03_001.png", 1.f);
		s->setFlippedX(true);
		s->setScale(0.6f);
		auto next = gdButton(s, [this](Node*) { onGroupUp(); }, topMenu);
		_nextLayerBtn = next;
		next->setPosition(L + Vec2(30.f, 0.f));
		next->setSizeMult(1.2f);
		auto prev = gdButton(frameSpr("GJ_arrow_03_001.png", 0.6f), [this](Node*) { onGroupDown(); }, topMenu);
		_prevLayerBtn = prev;
		prev->setPosition(L + Vec2(-30.f, 0.f));
		prev->setSizeMult(1.2f);
		auto bs = frameSpr("GJ_arrow_02_001.png", 0.54f);
		bs->setOpacity(175);
		_baseLayerBtn = gdButton(bs, [this](Node*) { onGoToBaseLayer(); }, topMenu);
		_baseLayerBtn->setPosition(L + Vec2(-58.f, 0.f));
		_baseLayerBtn->setSizeMult(1.2f);
		auto ps = frameSpr("GJ_plus2Btn_001.png", 0.84000003f);   // (exe 0x1abe75: flt 0x3f570a3e, one ulp above 0.84f)
		ps->setOpacity(200);
		_plusLayerBtn = gdButton(ps, [this](Node*) { onNextFreeLayer(); }, topMenu);
		_plusLayerBtn->setPosition(_baseLayerBtn->getPosition());
		_plusLayerBtn->setSizeMult(1.2f);
		_layerLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "All");
		addChild(_layerLabel);
		_layerLabel->setScale(0.6f);
		_uiItems.push_back(_layerLabel);
		_layerLabel->setPosition(L);
		auto ls = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
		ls->setOpacity(0);
		ls->setScaleY(0.8f);
		auto lockBtn = gdButton(ls, [this](Node*) { onLockLayer(); }, topMenu);
		lockBtn->setPosition(next->getPosition() + Vec2(-24.5f, 1.f));
		_lockSprite = Sprite::createWithSpriteFrameName("GJ_lock_001.png");
		_lockSprite->setScale(0.5f);
		_lockSprite->setPosition(_layerLabel->getPosition() + Vec2(12.f, 5.f));
		_uiItems.push_back(_lockSprite);
		addChild(_lockSprite, 2);
		_lockSprite->setVisible(false);
	}
	updateGroupIDLabel();
	updateButtons();

	// the object info label (chatFont) and the zoom label (bigFont "Zoom: 1.00", hidden)
	_objectInfoLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), " ");
	_objectInfoLabel->setScale(0.6f);
	_objectInfoLabel->setAnchorPoint(Vec2(0.f, 1.f));
	addChild(_objectInfoLabel);
	_objectInfoLabel->setPosition(Vec2(52.f, win.height - 50.f));
	_zoomLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Zoom: 1.00");
	_zoomLabel->setScale(0.5f);
	_zoomLabel->setAnchorPoint(Vec2(0.5f, 0.5f));
	addChild(_zoomLabel, 5);
	_zoomLabel->setPosition(Vec2(win.width * 0.5f, win.height - 60.f));
	_zoomLabel->setOpacity(0);
	_zoomLabel->setVisible(false);
	_uiItems.push_back(_zoomLabel);

	// each toggle set to the opposite of its gv; toggleSwipe / FreeMove / Snap / EnableRotate flip it back and light it
	_swipeEnabled = !gm->getGameVariable("0003");
	_freeMoveEnabled = !gm->getGameVariable("0004");
	gm->toggleGameVariable("0008");
	gm->toggleGameVariable("0007");
	toggleSwipe();
	toggleFreeMove();
	toggleSnap();
	toggleEnableRotate();
	toggleObjectInfoLabel();

	// (+0x2b0 also gets every child of the two menus except pause / playtest / stop: what onHideUI hides)
	for (auto* n : _mainMenu->getChildren())
		if (n != _playtestBtn && n != _stopPlaytestBtn) _uiItems.push_back(n);
	for (auto* n : topMenu->getChildren())
		if (n != _pauseBtn) _uiItems.push_back(n);

	// the "show UI" button (hideBtn_001, opacity 125) in its own hidden menu (+0x440, z 100) where the hide button is
	{
		auto s = frameSpr("hideBtn_001.png", 0.8f);
		s->setOpacity(125);
		auto showMenu = GDMenu::create();
		auto showBtn = gdButton(s, [this](Node*) { showUI(true); }, showMenu);
		showMenu->setPosition(Vec2(0.f, 0.f));
		showBtn->setPosition(_hideBtn->getPosition());
		showMenu->setVisible(false);
		addChild(showMenu, 100);
		_showUIMenu = showMenu;
	}

	// touches: GD's EditorUI is a targeted touch delegate under the menus
	auto listener = PointerEventListener::create();
	listener->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	listener->onPointerDown = [this](PointerEvent* e) { return ccTouchBegan(e); };
	listener->onPointerMove = [this](PointerEvent* e) { ccTouchMoved(e); };
	listener->onPointerUp = [this](PointerEvent* e) { ccTouchEnded(e); };
	listener->onPointerCancel = [this](PointerEvent* e) { ccTouchEnded(e); };
	listener->onPointerScroll = [this](PointerEvent* e) { onScroll(e->getScrollX(), e->getScrollY()); return true; };
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);

	_swipeRect = DrawNode::create();
	addChild(_swipeRect, 3);

	// the controls (GD: game layer children, z 10000; here under the bars)
	_rotationControl = GJRotationControl::create(this);
	addChild(_rotationControl, -1);
	_rotationControl->setVisible(false);
	_scaleControl = GJScaleControl::create(this);
	addChild(_scaleControl, -1);
	_scaleControl->setVisible(false);
	_transformControl = GJTransformControl::create(this);
	addChild(_transformControl, -1);
	_transformControl->setVisible(false);
	_increaseScale = gm->getGameVariable("0112");
	return true;
}

// --- modes and toggles -------------------------------------------------------------------------------------------------
// EditorUI::toggleMode (0x1afd40, the bindings' "resetUI"): a new mode -> reloadCustomItems; its button GJ_button_02
void EditorUI::toggleMode(int mode)
{
	if (_selectedMode == mode) return;
	_selectedMode = mode;
	reloadCustomItems();
	MenuItemSpriteExtra* on = mode == 1 ? _deleteModeBtn : mode == 2 ? _buildModeBtn : mode == 3 ? _editModeBtn
							: mode == 4 ? _viewModeBtn : nullptr;
	if (!on) return;
	static_cast<ButtonSprite*>(on->getSprite())->updateBGImage(GameToolbox::getTextureString("GJ_button_02.png"));
}

// EditorUI::reloadCustomItems (0x1afc20): every mode button GJ_button_04, then each mode's menus (+0x67d hides them all)
void EditorUI::reloadCustomItems()
{
	for (auto* b : {_deleteModeBtn, _buildModeBtn, _editModeBtn, _viewModeBtn})
		static_cast<ButtonSprite*>(b->getSprite())->updateBGImage(GameToolbox::getTextureString("GJ_button_04.png"));
	if (_deleteMenu) _deleteMenu->setVisible(!_hideModeMenus && _selectedMode == 1);
	updateDeleteButtons();
	updateCreateMenu(false);
	updateEditMenu();
	if (_viewBar) _viewBar->setVisible(!_hideModeMenus && _selectedMode == 4);
	updateGridNodeSize();
	if (_hideModeMenus) showPlaytestUI(false);
	updateButtons();
}

// 0x1ba2a0: the d-pad node (+0x680) shown in edit mode (and not +0x67d), the legacy move bar (+0x370) then hidden; without
// the d-pad the legacy bar follows the same rule
void EditorUI::updateEditMenu()
{
	const bool show = !_hideModeMenus && _selectedMode == 3;
	if (_dpadNode)
	{
		_dpadNode->setVisible(show);
		if (_editBar) _editBar->setVisible(false);
	}
	else if (_editBar)
		_editBar->setVisible(show);
}

void EditorUI::toggleSwipe()
{
	_swipeEnabled = !_swipeEnabled;
	setButtonBG(_swipeBtn, _swipeEnabled);
	GameManager::getInstance()->setGameVariable("0003", _swipeEnabled);
}

void EditorUI::toggleFreeMove()
{
	_freeMoveEnabled = !_freeMoveEnabled;
	setButtonBG(_freeMoveBtn, _freeMoveEnabled);
	GameManager::getInstance()->setGameVariable("0004", _freeMoveEnabled);
}

void EditorUI::toggleSnap()
{
	const bool on = !GameManager::getInstance()->getGameVariable("0008");
	GameManager::getInstance()->setGameVariable("0008", on);
	setButtonBG(_snapBtn, on);
}

// 0x1b36a0: on -> toggleSpecialEditButtons(1) (the rotation control on the selection); off -> the rotation control hidden (0x202720)
void EditorUI::toggleEnableRotate()
{
	const bool on = !GameManager::getInstance()->getGameVariable("0007");
	GameManager::getInstance()->setGameVariable("0007", on);
	setButtonBG(_rotateBtn, on);
	if (on) toggleSpecialEditButtons(true);
	else hideRotationControl();
}

// the look GD gives a usable / unusable button: m_bEnabled +0x198, white / (166, 166, 166), opacity 255 / 175
void EditorUI::setButtonUsable(MenuItemSpriteExtra* item, bool on)
{
	if (!item) return;
	item->setEnabled(on);
	if (Node* s = item->getSprite())
	{
		s->setColor(on ? Color32(255, 255, 255, 255) : Color32(166, 166, 166, 255));
		s->setOpacity(on ? 255 : 175);
	}
}

namespace
{
	// EditorUI 0x1b5350: the editor layer (`second`: layer 2 +0x4bc, else layer 1 +0x4ba) all the objects share, else 0
	int commonEditorLayer(const std::vector<EdObj*>& objs, bool second)
	{
		int layer = -1;
		for (EdObj* o : objs)
		{
			const int l = o->gd->f<short>(second ? 0x4bc : 0x4ba);
			if (layer != -1 && layer != l) return 0;
			layer = l;
		}
		return layer == -1 ? 0 : layer;
	}
}

// EditorUI::updateButtons (0x1ad160)
void EditorUI::updateButtons()
{
	toggleEditObjectButton();
	const bool sel = _selectedObject || !_selectedObjects.empty();
	setButtonUsable(_duplicateBtn, sel);
	setButtonUsable(_copyBtn, sel);
	setButtonUsable(_pasteBtn, hasClipboard());   // (GameManager's clipboard string non-empty)
	if (_deleteMenu) _deleteMenu->setVisible(!_hideModeMenus && _selectedMode == 1);
	updateDeleteButtons();
	toggleSpecialEditButtons(false);
	setButtonUsable(_deselectBtn, sel);
	setButtonUsable(_undoBtn, !_editorLayer->_undoObjects.empty());
	setButtonUsable(_trashBtn, sel);
	setButtonUsable(_redoBtn, !_editorLayer->_redoObjects.empty());
	setButtonUsable(_editGroupBtn, sel);
	setButtonUsable(_copyStateBtn, _selectedObject != nullptr);
	bool goTo = _selectedObject != nullptr;
	if (!_selectedObject && !_selectedObjects.empty())
		goTo = 0 < commonEditorLayer(_selectedObjects, false) || 0 < commonEditorLayer(_selectedObjects, true);
	setButtonUsable(_goToLayerBtn, goTo);
	setButtonUsable(_copyStateBtn, _selectedObject != nullptr);
	// paste state / paste colour: usable with a copied state (LevelEditorLayer +0x39b8) and a selection
	setButtonUsable(_pasteStateBtn, _editorLayer->_copiedState && sel);
	setButtonUsable(_pasteColorBtn, _editorLayer->_copiedState && sel);
	if (_stickyControls)
	{
		if (auto* s = dynamic_cast<Sprite*>(_stickyToggleBtn->getSprite()))
			s->setSpriteFrame(_gv0180 ? "gj_linkDisableBtn_001.png" : "gj_linkEnableBtn_001.png");
		if (Node* s = _stickyToggleBtn->getSprite()) s->setOpacity(_gv0180 ? 200 : 255);
		const bool group = !_selectedObjects.empty() && !_gv0180;
		setButtonUsable(_groupStickyBtn, group);
		if (!group && _groupStickyBtn->getSprite()) _groupStickyBtn->getSprite()->setOpacity(_gv0180 ? 75 : 175);
		bool ungroup = false;
		if (!_gv0180)
		{
			if (_selectedObject)
				ungroup = 0 < _selectedObject->gd->f<int>(0x370);
			else
				for (EdObj* o : _selectedObjects)
					if (0 < o->gd->f<int>(0x370)) { ungroup = true; break; }
		}
		setButtonUsable(_ungroupStickyBtn, ungroup);
		if (!ungroup && _ungroupStickyBtn->getSprite()) _ungroupStickyBtn->getSprite()->setOpacity(_gv0180 ? 75 : 175);
	}
}

// EditorUI::toggleEditObjectButton (0x1baf50)
void EditorUI::toggleEditObjectButton()
{
	setButtonUsable(_editObjectBtn, editButtonUsable());
	setButtonUsable(_editSpecialBtn, editButton2Usable());
	updateEditColorButton();
}

#include "EditorIdSets.gen.inc"

// 0x1ba320
bool EditorUI::editButtonUsable()
{
	const auto sel = getSelectedObjects();
	EdObj* one = sel.size() == 1 ? sel[0] : nullptr;
	int id = -1;
	if (one) id = one->id();
	else if (!sel.empty())
		for (EdObj* e : sel)
		{
			if (id != 0 && id != -1 && e->id() != id) id = 0;
			else if (id == -1) id = e->id();
		}
	else return false;
	static const std::set<int> kWithPopup = {
		0x11e, 0x11f, 0x294, 0x2cd, 0x2ce, 0x2e7, 0x2e8, 0x2e9, 899, 900, 0x385, 0x393, 0x3ee, 0x3ef, 0x419, 0x4f4, 0x533, 0x536, 0x542, 0x543,
		0x5f0, 0x631, 0x63b, 0x64b, 0x64c, 0x64d, 0x650, 0x713, 0x714, 0x716, 0x717, 0x718, 0x719, 0x71a, 0x71b, 0x778, 0x779, 0x77a, 0x77c, 0x77d,
		0x78b, 0x78c, 0x78d, 0x78e, 0x78f, 0x7df, 0x7e0, 0x80e, 0x80f, 0x812, 0x813, 0x814, 0x815, 0xb53, 0xb54, 0xb55, 0xb57, 0xb58, 0xb59, 0xb5b,
		0xb5d, 0xb5e, 0xb5f, 0xb60, 0xb61, 0xb62, 0xb63, 0xb64, 0xb65, 0xb67, 0xb68, 0xb69, 0xb6a, 0xb6b, 0xb6c, 0xb6d, 2999, 0xbbe, 0xbbf, 0xbc0,
		0xbc1, 0xbc2, 0xbc3, 0xbc4, 0xbc5, 0xbc6, 0xbc7, 0xbc8, 0xbce, 0xbd0, 0xbd5, 0xbd6, 0xbd7, 0xbd8, 0xbd9, 0xe10, 0xe12, 0xe13, 0xe14, 0xe15,
		0xe16, 0xe17, 0xe18, 0xe19, 0xe1c, 0xe1d, 0xe1e, 0xe1f, 0xe21, 0xe22, 0xe23, 0xe24, 0xe38, 0xe39, 0xe3a, 0xe3b, 0xe3d, 0xe47, 0xe4c, 0xe4d,
		0xe4e, 0xe4f, 0xc, 0xd, 0x1d, 0x1e, 0x1f, 0x20, 0x21, 0x2f, 0x69, 0x6f, 0x8e, 200, 0xc9, 0xca, 0xcb, 0xdd};
	if (kWithPopup.count(id)) return true;
	auto colored = [](EdObj* e) {
		const gdobj::GDObj& o = *e->gd;
		return *reinterpret_cast<const int*>(o.color[0] + 4) != 0 || (o.hasDetail() && *reinterpret_cast<const int*>(o.color[1] + 4) != 0);
	};
	if (one)
	{
		if (isBasicTriggerId(one->id())) return true;
		return colored(one);
	}
	for (EdObj* e : sel)
		if (colored(e)) return true;
	auto all = [&](auto pred) {
		for (EdObj* e : sel)
			if (!pred(e->id())) return false;
		return true;
	};
	if (all([](int v) { return v == 0x2e8 || v == 0x1d || v == 0x1e || v == 0x69 || v == 899 || v == 900 || v == 0x393; })) return true;
	if (all([](int v) { return v == 0xbbe || v == 0xbbf || v == 0xbc0 || v == 0xbc1 || v == 0xbc2; })) return true;
	return all([](int v) { return isSpawnableTriggerId(v); });
}

// EditorUI::editObject 0x1bb3e0, the start position's popup
void EditorUI::editObject()
{
	if (!editButtonUsable()) return;
	closeLiveColorSelect();
	const auto sel = getSelectedObjects();
	EdObj* one = sel.size() == 1 ? sel[0] : nullptr;
	if (one && one->id() == 0x1f && one->gd->startSettings)
	{
		showStartPosLayer(this, one->gd->startSettings);
		return;
	}
	int id = -1;
	if (one) id = one->id();
	else
		for (EdObj* e : sel)
		{
			if (id != 0 && id != -1 && e->id() != id) id = 0;
			else if (id == -1) id = e->id();
		}
	if (showObjectPopup(this, one, one ? std::vector<EdObj*>{} : sel, id)) return;
	// (ids GD opens a popup of their own for, which has no port yet: nothing)
	static const std::set<int> kOwnPopup = {
		0x11e, 0x11f, 0x294, 0x385, 0x3ee, 0x3ef, 0x4f4, 0x533, 0x542, 0x543, 0x5f0, 0x631, 0x63b, 0x64b, 0x650,
		0x713, 0x716, 0x717, 0x718, 0x719, 0x778, 0x779, 0x77a, 0x77b, 0x77c, 0x78b, 0x78c, 0x78d, 0x78e, 0x78f, 0x7df, 0x7e0, 0x80e, 0x812,
		0x813, 0x814, 0x815, 0xb53, 0xb54, 0xb55, 0xbbe, 0xbbf, 0xbc0, 0xbc1, 0xbc2, 0xbc3, 0xbc4, 0xbc5, 0xbc6, 0xbc7, 0xbc8, 0xbc9, 0xbca, 0xbcb, 0xbcc,
		0xbcd, 0xbce, 0xbcf, 0xbd0, 0xbd5, 0xbd6, 0xbd7, 0xbd8, 0xbd9, 0xe10, 0xe12, 0xe13, 0xe14, 0xe15, 0xe16, 0xe17, 0xe18, 0xe19, 0xe1c, 0xe1d, 0xe1e,
		0xe1f, 0xe21, 0xe22, 0xe23, 0xe24, 0xe38, 0xe39, 0xe3a, 0xe3d, 0xe47, 0xe4c, 0xe4d, 0xe4e, 0xe4f, 0xc, 0xd, 0x2f, 0x6f, 0x8e, 200, 0xc9, 0xca, 0xcb,
		0x536};
	if (kOwnPopup.count(id)) return;
	editObjectFallback(one, sel, id);
}

// EditorUI::getEditColorTargets 0x1bdef0: the colour channels the selection's base / detail use (-1 = none; GD returns their
// ColorActions), `effect` = the one selected trigger with a colour of its own
void EditorUI::getEditColorTargets(int& base, int& detail, EdObj*& effect)
{
	base = detail = -1;
	effect = nullptr;
	auto colorId = [](const gdobj::GDObj& o, int which) { return reinterpret_cast<const int*>(o.color[which])[1]; };
	auto defaultId = [](const gdobj::GDObj& o, int which) { return reinterpret_cast<const int*>(o.color[which])[0]; };
	const auto sel = getSelectedObjects();
	if (sel.empty()) return;
	if (sel.size() == 1)
	{
		const gdobj::GDObj& o = *sel[0]->gd;
		if (o.f<int>(0x4e8) == 1 && (o.f<uint8_t>(0x4ee) != 0 || o.id() == 0x3ee)) effect = sel[0];
		const int c = colorId(o, 0);
		if (c != 0)
		{
			const int d = defaultId(o, 0);
			if (c == d || d == 0) base = c;
		}
		if (o.hasDetail())
		{
			const int c2 = colorId(o, 1);
			if (c2 != 0)
			{
				const int d = defaultId(o, 1);
				if (c2 == d || d == 0) detail = c2;
			}
		}
	}
	else
	{
		int b = -2, e = -2;
		bool differ = false, stop = false;
		for (EdObj* obj : sel)
		{
			const gdobj::GDObj& o = *obj->gd;
			int c = colorId(o, 0), next = e;
			if (c == 0)
			{
				if (!o.hasDetail() || colorId(o, 1) == 0)
				{
					stop = true;
					break;
				}
			}
			else
			{
				int d = defaultId(o, 0);
				if (c == d || d == 0) d = c;
				int v = d;
				if (b != -2 && b != d)
				{
					v = b;
					differ = true;
				}
				b = v;
			}
			if (o.hasDetail() && colorId(o, 1) != 0)
			{
				const int c2 = colorId(o, 1);
				int d = defaultId(o, 1);
				if (c2 == d || d == 0) d = c2;
				next = d;
				if (e != -2 && e != d)
				{
					stop = true;
					break;
				}
			}
			e = next;
			if (differ)
			{
				stop = true;
				break;
			}
		}
		if (stop) return;   // (LAB_1401be151: no channel)
		base = b;
		detail = e;
	}
	if (base < 0 && 0 <= detail)   // (0x1be151: the detail takes the first slot)
	{
		base = detail;
		detail = -1;
	}
}

// EditorUI::updateEditColorButton 0x1bdd10
void EditorUI::updateEditColorButton()
{
	const bool usable = !getSelectedObjects().empty();
	setButtonUsable(_editHSVBtn, usable);
	if (!usable) return;
	if (!_liveColor)
	{
		int base, detail;
		EdObj* effect;
		getEditColorTargets(base, detail, effect);
		if (0 <= base || 0 <= detail || effect)
		{
			static_cast<Sprite*>(_editHSVBtn->getSprite())->setSpriteFrame("GJ_editHSVBtn2_001.png");
			_editHSVBtn->setTag(0);
			return;
		}
	}
	static_cast<Sprite*>(_editHSVBtn->getSprite())->setSpriteFrame("GJ_hsvBtn_001.png");
	_editHSVBtn->setTag(1);
}

// EditorUI::toggleSpecialEditButtons (0x1bb050): the rotate buttons (tags 43, 44, 41, 42) usable when every selected
// object may turn freely (not solid type 0 / 21 / 25 unless No Touch +0x4c6); then the rotation control
void EditorUI::toggleSpecialEditButtons(bool force)
{
	auto freeTurn = [](EdObj* o) {
		const int t = o->objectType();
		return (t != 0 && ((unsigned)(t - 0x15) & 0xfffffffbu) != 0) || o->gd->f<bool>(0x4c6);
	};
	bool on = false;
	if (_selectedObjects.empty())
		on = _selectedObject && freeTurn(_selectedObject);
	else
	{
		on = true;
		for (EdObj* o : _selectedObjects)
			if (!freeTurn(o)) { on = false; break; }
	}
	for (int tag : {0x2b, 0x2c, 0x29, 0x2a})
	{
		auto it = _transformButtons.find(tag);
		if (it == _transformButtons.end()) continue;
		MenuItemSpriteExtra* b = it->second;
		if (auto* bs = dynamic_cast<ButtonSprite*>(b->getSprite()))
			bs->setColor(on ? Color32(255, 255, 255, 255) : Color32(166, 166, 166, 255));
		b->setEnabled(on);
	}
	if (!on) hideRotationControl();
	else if (GameManager::getInstance()->getGameVariable("0007") && (force || !(_transformControl && _transformControl->isVisible())))
		activateRotationControl();
	updateGridNodeSize();
}

// onHideUI (0x1b3ca0): not while paused (+0x67c) or hidden; +0x67d and +0x67e on, 0x1b3e20(false).
// onShowUI (0x1b3d10): not while paused; both off, the delete menu (mode 1), updateDeleteButtons, updateCreateMenu, the
// d-pad / legacy bar (0x1ba2a0's rule), the view bar (mode 4), 0x1b3e20(true). (The cursor, CursorManager 0xc2 / 0xbd:
// not ported)
void EditorUI::showUI(bool show)
{
	if (_paused) return;
	if (!show)
	{
		if (_hideModeMenus) return;
		_uiHidden = true;
		_hideModeMenus = true;
		_showUIButton = true;
		showPlaytestUI(false);
		return;
	}
	_uiHidden = false;
	_hideModeMenus = false;
	_showUIButton = false;
	if (_deleteMenu) _deleteMenu->setVisible(_selectedMode == 1);
	updateDeleteButtons();
	updateCreateMenu(false);
	updateEditMenu();
	if (_viewBar) _viewBar->setVisible(_selectedMode == 4);
	showPlaytestUI(true);
}

// EditorUI::onPlaytest (0x1b4770): not running -> edit mode, nothing selected; running -> pause, paused -> resume, else
// the zoom kept (+0x678) and the playtest started
void EditorUI::onPlaytest()
{
	const int mode = _editorLayer->playbackMode();
	if (mode != 1) toggleMode(3);
	deselectAll();
	bool pauseAtOnce = false;
	if (mode == 1) _editorLayer->onPausePlaytest();
	else if (mode == 2) _editorLayer->onResumePlaytest();
	else
	{
		_playtestZoom = _editorLayer->gameLayerScale();
		_editorLayer->onPlaytest();
		pauseAtOnce = _editorLayer->playtestHasStartPos() && GameManager::getInstance()->getGameVariable("0150");
	}
	const int now = _editorLayer->playbackMode();
	if (now == 0) return;
	showPlaytestUI(now != 1);
	if (auto* spr = dynamic_cast<Sprite*>(_playtestBtn->getSprite()))
		spr->setSpriteFrame(now == 1 ? "GJ_pauseEditorBtn_001.png" : "GJ_playEditorBtn_001.png");
	_stopPlaytestBtn->setVisible(!_hideModeMenus);
	if (pauseAtOnce) onPlaytest();
}

// EditorUI::playtestStopped (0x1b49f0): 0x1b3e20(true), the touches forgotten (+0x2c4), the play frame, the stop button
// hidden, the zoom back about the screen centre (+0x678), the zoom label off
void EditorUI::playtestStopped()
{
	showPlaytestUI(true);
	_touchID = -1;
	_touchID2 = -1;
	if (auto* spr = dynamic_cast<Sprite*>(_playtestBtn->getSprite())) spr->setSpriteFrame("GJ_playEditorBtn_001.png");
	_stopPlaytestBtn->setVisible(false);
	updateZoom(_playtestZoom);
	if (_zoomLabel)
	{
		_zoomLabel->stopAllActions();
		_zoomLabel->setOpacity(0);
		_zoomLabel->setVisible(false);
	}
	updateButtons();
}

// EditorUI::onStopPlaytest (0x1b4990)
void EditorUI::onStopPlaytest()
{
	showPlaytestUI(true);
	_editorLayer->onStopPlaytest();
	playtestStopped();
}

// 0x1b3e20: without +0x67d the UI shows unless `show` is off and gv 0046 hides it; with +0x67d nothing shows and the
// show button (+0x440) is on while +0x67e
void EditorUI::showPlaytestUI(bool show)
{
	if (_hideModeMenus) show = false;
	else if (!GameManager::getInstance()->getGameVariable("0046")) show = true;
	for (auto* n : _uiItems) n->setVisible(show);
	if (!_stickyControls)
		for (auto* b : {_ungroupStickyBtn, _groupStickyBtn, _stickyToggleBtn})
			if (b) b->setVisible(false);
	// (updateCreateMenu / updateEditMenu follow +0x67d: `show` in its place for these two calls)
	const bool hidden = _hideModeMenus;
	_hideModeMenus = !show;
	updateCreateMenu(false);
	updateEditMenu();
	if (_deleteMenu) _deleteMenu->setVisible(show && _selectedMode == 1);
	if (_viewBar) _viewBar->setVisible(show && _selectedMode == 4);
	_hideModeMenus = hidden;
	if (!_hideModeMenus)
	{
		if (show)
		{
			_playtestBtn->setVisible(true);
			if (_pauseBtn) _pauseBtn->setVisible(true);
			toggleObjectInfoLabel();
			updateGroupIDLabel();
		}
	}
	else
	{
		_playtestBtn->setVisible(false);
		_stopPlaytestBtn->setVisible(false);
		if (_pauseBtn) _pauseBtn->setVisible(false);
		if (_tabsMenu) _tabsMenu->setVisible(false);
		if (_objectInfoLabel) _objectInfoLabel->setVisible(false);
		if (show) updateGroupIDLabel();
	}
	if (_showUIMenu) _showUIMenu->setVisible(_hideModeMenus && _showUIButton);
}

// onSettings 0x1ac4f0: not while paused, own levels only
void EditorUI::onSettings()
{
	if (_paused) return;
	GJGameLevel* level = _editorLayer->getLevel();
	if (level && level->_levelType != 2) return;
	showLevelSettings(_editorLayer);
}

void EditorUI::showLiveColorSelectForMode(int channel)
{
	closeLiveColorSelect();
	_liveColor = showLiveColorSelect(_editorLayer, channel);
}

void EditorUI::closeLiveColorSelect()
{
	if (!_liveColor) return;
	PopupLayer* overlay = _liveColor;
	_liveColor = nullptr;
	::closeLiveColorSelect(overlay);
}

void EditorUI::liveColorClosed(PopupLayer* overlay)
{
	if (overlay == _liveColor) _liveColor = nullptr;
}

// onPause(int) 0x1ac780: a window that is open closes, else it is made (1 commands, 3 find, 4 grid, 5 move step)
void EditorUI::onEditorWindow(int id)
{
	auto it = _windows.find(id);
	if (it != _windows.end())
	{
		closeEditorWindow(it->second);
		return;
	}
	if (ax::Node* w = createEditorWindow(this, id)) _windows[id] = w;
}

// EditorUI::onPause (0x1accb0). Its save of the view into the level's kI keys lives in LevelEditorLayer::saveLevel.
void EditorUI::onPause()
{
	if (_hideModeMenus)
	{
		_hideModeMenus = false;
		_showUIButton = false;
		_uiHidden = false;
		showPlaytestUI(true);
	}
	_spaceDown = false;
	if (_editorLayer->playbackMode() == 0) _playtestZoom = _editorLayer->gameLayerScale();
	showPlaytestUI(true);
	_editorLayer->onStopPlaytest();
	playtestStopped();
	if (auto* p = EditorPauseLayer::create(_editorLayer))
	{
		p->show();
		_paused = true;
	}
}

// --- camera ------------------------------------------------------------------------------------------------------------
// zoomIn / zoomOut (0x1b4b00 / 0x1b4b80): the next 0.1 step, clamped to 0.1 .. 10, about the screen centre
void EditorUI::zoomIn()
{
	const float z = std::roundf((_editorLayer->gameLayerScale() + 0.1f) / 0.1f + 0.001f) * 0.1f;
	updateZoom(std::clamp(z, 0.1f, 10.f));
}

void EditorUI::zoomOut()
{
	const float z = std::roundf((_editorLayer->gameLayerScale() - 0.1f) / 0.1f + 0.001f) * 0.1f;
	updateZoom(std::clamp(z, 0.1f, 10.f));
}

void EditorUI::updateZoom(float zoom)
{
	const Size win = Director::getInstance()->getVisibleSize();
	updateZoom(zoom, Vec2(win.width * 0.5f, win.height * 0.5f));
}

// EditorUI::updateZoom (0x1b4c70): the scale changes about `anchor` (the world point under it stays), the position is
// constrained (-100, -100), the slider follows; "Zoom: %.02f" fades in (0.1 s) and out (0.9 s later, 0.3 s) unless gv 0195
void EditorUI::updateZoom(float zoom, Vec2 anchor)
{
	const Vec2 world = _editorLayer->toGameLayer(anchor);
	_editorLayer->setGameLayerScale(zoom);
	_editorLayer->setGameLayerPosition(_editorLayer->gameLayerPosition() + (anchor - _editorLayer->fromGameLayer(world)));
	constrainGameLayerPosition(-100.f, -100.f);
	updateSlider();
	if (_zoomLabel && !GameManager::getInstance()->getGameVariable("0195"))
	{
		_zoomLabel->setString(fmt::format("Zoom: {:.2f}", zoom));
		_zoomLabel->setVisible(true);
		if (!_zoomLabel->getActionByTag(0x81) && _zoomLabel->getOpacity() != 255)
		{
			auto a = FadeTo::create(0.1f, 255);
			a->setTag(0x81);
			_zoomLabel->runAction(a);
		}
		_zoomLabel->stopActionByTag(0x82);
		auto seq = Sequence::create(DelayTime::create(0.9f), FadeTo::create(0.3f, 0), nullptr);
		seq->setTag(0x82);
		_zoomLabel->runAction(seq);
	}
}

// EditorUI::constrainGameLayerPosition (0x1bf010): the view stays within world x >= xBlocks * 30 - 30, y >= yBlocks *
// 30 + 90 (at the screen's (left, +0x384)) and x <= 240030, y <= 80 (kA37: 1000) blocks + 120
void EditorUI::constrainGameLayerPosition(float xBlocks, float yBlocks)
{
	const float z = _editorLayer->gameLayerScale();
	Vec2 p = _editorLayer->gameLayerPosition();
	const Vec2 minW(xBlocks * 30.f - 30.f, yBlocks * 30.f + 90.f);
	const float topBlocks = _editorLayer->_gdSettings && _editorLayer->_gdSettings->f<bool>(0x1cd) ? 1000.f : 80.f;
	const Vec2 maxW(240030.f, topBlocks * 30.f + 90.f + 30.f);
	const Vec2 lo(sL(), _gameLayerBottom), hi(sR(), sT());   // (+0x384)
	p.x = std::min(p.x, lo.x - minW.x * z);
	p.x = std::max(p.x, hi.x - maxW.x * z);
	p.y = std::min(p.y, lo.y - minW.y * z);
	p.y = std::max(p.y, hi.y - maxW.y * z);
	_editorLayer->setGameLayerPosition(p);
}

// getXMin (0x1bf270): the screen left minus world x -30 at the current scale
float EditorUI::getXMin() { return sL() + 30.f * _editorLayer->gameLayerScale(); }

// updateSlider (0x1ae100): -(x - xMin) / (scale * max(100, sections) * 100), clamped to 0..1
void EditorUI::updateSlider()
{
	if (!_positionSlider) return;
	const float z = _editorLayer->gameLayerScale();
	const float len = z * (float)std::max(100, _editorLayer->sectionCount()) * 100.f;
	const float v = -(_editorLayer->gameLayerPosition().x - getXMin()) / len;
	_positionSlider->setValue(std::clamp(v, 0.f, 1.f));
}

// sliderChanged (0x1ae000): x = -(scale * max(100, sections) * 100 * value - xMin)
void EditorUI::sliderChanged(float value)
{
	const float z = _editorLayer->gameLayerScale();
	const float len = z * (float)std::max(100, _editorLayer->sectionCount()) * 100.f;
	Vec2 p = _editorLayer->gameLayerPosition();
	p.x = -(len * value - getXMin());
	_editorLayer->setGameLayerPosition(p);
	constrainGameLayerPosition(-100.f, -100.f);
}

void EditorUI::moveGameLayer(Vec2 delta)
{
	_editorLayer->setGameLayerPosition(_editorLayer->gameLayerPosition() + delta);
	constrainGameLayerPosition(-100.f, -100.f);
	updateSlider();
}


// --- objects -----------------------------------------------------------------------------------------------------------
Vec2 EditorUI::screenToWorld(Vec2 screen) { return _editorLayer->toGameLayer(screen); }

namespace
{
	// EditorUI 0x19f3e0: the offset from its grid cell a new object of `id` is placed at (tools/editor_offsets.py)
#include "EditorObjectOffsets.gen.inc"
	Vec2 objectOffset(int id)
	{
		const auto* end = kEditorObjectOffsets + sizeof(kEditorObjectOffsets) / sizeof(kEditorObjectOffsets[0]);
		const auto* it = std::lower_bound(kEditorObjectOffsets, end, id, [](const auto& e, int v) { return e.id < v; });
		return it != end && it->id == id ? Vec2(it->x, it->y) : Vec2(0.f, 0.f);
	}

	// EditorUI 0x1a1a50: the ids whose offset alignedOffset (0x202050) mirrors toward the grid cell
	bool mirroredOffsetObject(int id)
	{
		switch (id)
		{
		case 0xea: case 0xf5: case 0x115: case 0x123: case 0x127: case 0x12d: case 0x133: case 0x137: case 0x13d:
		case 0x143: case 0x147: case 0x149: case 0x14d: case 0x153: case 0x159: case 0x15f: case 0x163: case 0x16c:
		case 0x16f: case 0x174: case 0x1e4: case 0x1ed:
		case 0x28c: case 0x28f: case 0x290: case 0x296: case 0x297: case 0x298: case 0x29a: case 0x2a2: case 0x2aa:
		case 0x2ac: case 0x2ae: case 0x2b0: case 0x2b2: case 0x2b4: case 0x2b6: case 0x2b8: case 0x2ba: case 700:
		case 0x2be: case 0x2c0: case 0x2c2: case 0x2c4: case 0x2c6: case 0x2c8: case 0x2ca: case 0x2cc: case 0x2d7:
		case 0x2d9: case 0x2db: case 0x2dd: case 0x33c: case 0x33d: case 0x369: case 0x36e: case 0x379: case 0x37b:
		case 0x3f7:
		case 0x41e: case 0x437: case 0x438: case 0x439: case 0x444: case 0x448: case 0x449: case 0x44a: case 0x454:
		case 0x457: case 0x4a4: case 0x4af: case 0x53b:
		case 0x53e: case 0x541: case 0x6b6:
		case 0x6bc: case 0x6d0: case 0x6d2: case 0x6d4: case 0x6d6: case 0x6df: case 0x6e1: case 0x6e3: case 0x6ed:
		case 0x6ee: case 0x6ef: case 0x6f0: case 0x6f9: case 0x6fa: case 0x6fb: case 0x6fc: case 0x6fd: case 0x6fe:
		case 0x6ff: case 0x700: case 0x702: case 0x704: case 0x708: case 0x70a: case 0x70c: case 0x70e: case 0x710:
		case 0x712: case 0x76c: case 0x773:
			return true;
		default:
			return false;
		}
	}

	// GameToolbox::getRelativeOffset (0x6e8b0) - see LevelEditorLayer.cpp
	Vec2 relativeOffset(const EdObj* obj, Vec2 p)
	{
		if (p.x == 0.f && p.y == 0.f) return p;
		const bool fy = obj->isFlipY(), fx = obj->isFlipX();
		float r = obj->getRotation();
		const float a = std::fabs(r);
		if (a == 90.f || a == 270.f) std::swap(p.x, p.y);
		if (0.f > r) r += 360.f;
		if (!fx)
		{
			if (!fy)
			{
				if (r == 90.f || r == 180.f) p.y *= -1.f;
				if (r == 180.f || r == 270.f) p.x *= -1.f;
			}
			else
			{
				if (r == 90.f || r == 180.f) p.x *= -1.f;
				if (r == 0.f || r == 90.f) p.y *= -1.f;
			}
		}
		else if (!fy)
		{
			if (r == 0.f || r == 270.f) p.x *= -1.f;
			if (r == 270.f || r == 180.f) p.y *= -1.f;
		}
		else
		{
			if (r == 0.f || r == 90.f) p.x *= -1.f;
			if (r == 0.f || r == 270.f) p.y *= -1.f;
		}
		return p;
	}

	// a GJSpriteColor's resolved channel: its colour id unless 0 or equal to the default, else the default
	int resolvedColor(const unsigned char* c)
	{
		const int id = *(const int*)c, def = *(const int*)(c + 4);
		return (def == id || id == 0) ? def : id;
	}

	// gv_XXXX's int value (GameManager valueForKey(...)->intValue())
	int intVar(const char* key) { return GameManager::getInstance()->getIntGameVariable(key); }
	bool boolVar(const char* key) { return GameManager::getInstance()->getGameVariable(key); }
}

// GameObject::duplicateColorMode (0x29eab0): the source's main (or, when this one has a custom sprite colour +0x416 and
// no detail, its detail if that resolves to a channel) channel and HSV onto this one's main; the detail onto the detail
static void duplicateColorMode(gdobj::GDObj& dst, const gdobj::GDObj& src)
{
	const unsigned char* pick = src.color[0];
	const bool srcDetail = src.hasDetail();
	if (dst.f<bool>(0x416) && !dst.hasDetail() && srcDetail && resolvedColor(src.color[1]) != 0) pick = src.color[1];
	int v = resolvedColor(pick);
	if (v < 0) v = 0;
	if (v > 0x44d) v = 0x44d;
	*(int*)dst.color[0] = v;
	std::memcpy(dst.color[0] + 0x10, pick + 0x10, 16);
	if (srcDetail && dst.hasDetail())
	{
		int w = resolvedColor(src.color[1]);
		if (w < 0) w = 0;
		if (w > 0x44d) w = 0x44d;
		*(int*)dst.color[1] = w;
		std::memcpy(dst.color[1] + 0x10, src.color[1] + 0x10, 16);
	}
}

// GameObject::duplicateValues (0x29ecd0): rotation, flips, colours, z order (+0x470) and z layer (+0x46c unless +0x468),
// don't fade / don't enter / no effects, the groups (addToGroup each), the scales
static void duplicateValues(gdobj::GDObj& dst, const gdobj::GDObj& src)
{
	const float rx = src.f<float>(0x38), ry = src.f<float>(0x3c);
	if (rx == ry)
		gdobj::setRotation(dst, rx);
	else
	{
		gdobj::setRotationX(dst, rx);
		gdobj::setRotationY(dst, ry);
	}
	gdobj::setFlipX(dst, src.f<bool>(0x2c9));
	gdobj::setFlipY(dst, src.f<bool>(0x2ca));
	duplicateColorMode(dst, src);
	dst.f<int>(0x470) = src.f<int>(0x470);
	if (!dst.f<bool>(0x468)) dst.f<int>(0x46c) = src.f<int>(0x46c);
	dst.f<bool>(0x41b) = src.f<bool>(0x41b);
	dst.f<bool>(0x41a) = src.f<bool>(0x41a);
	dst.f<bool>(0x41c) = src.f<bool>(0x41c);
	const int n = src.f<short>(0x498);
	for (int i = 0; i < n; i++)
		gdobj::addObjectToGroup(dst, i <= 9 && !src.groups.empty() ? src.groups[i] : 0);
	gdobj::setObjectScaleX(dst, src.f<float>(0x488));
	gdobj::setObjectScaleY(dst, src.f<float>(0x48c));
}

// EditorUI 0x1c1ed0: a TextAlertPopup (chatFont, 0.6 s, scale 0.6, box alpha 100) in green, top left (+20, -20), z 100
void EditorUI::showNotification(const std::string& text)
{
	auto* p = TextAlertPopup::create(text, 0.6f, 0.6f, 100, "chatFont.fnt");
	if (!p) return;
	p->setLabelColor(Color32(0, 255, 0, 255));
	p->setAlertPosition(Vec2(0.f, 1.f), Vec2(20.f, -20.f));
	addChild(p, 100);
}

// EditorUI::clickOnPosition (0x1ada10): +0x618 = the point in the game layer; delete mode deletes there, build mode
// creates (or, unless swipe, picks the id under the point), edit mode selects (with a select undo)
void EditorUI::clickOnPosition(Vec2 screen)
{
	if (!(_toolbarHeight <= screen.y)) return;
	_lastTouchWorld = screenToWorld(screen);
	if (_selectedMode == 1)
	{
		onDelete();
		updateButtons();
		return;
	}
	if (_selectedMode == 2)
	{
		if (!onCreate() && !_swipeEnabled)
			if (EdObj* o = _editorLayer->objectAtPosition(_lastTouchWorld))
			{
				_selectedObjectID = o->id();
				updateCreateMenu(true);
			}
	}
	else if (_selectedMode == 3)
	{
		EdObj* o = _editorLayer->objectAtPosition(_lastTouchWorld);
		if (o && (!_selectedObject || _selectedObject->uniqueID() != o->uniqueID()))
		{
			createUndoSelectObject(false);
			selectObject(o, false);
			// (CursorManager 0x79: not ported)
		}
		updateEditMenu();
		selectionChanged();
	}
	updateButtons();
}

// EditorUI::onCreate (0x1b2460)
bool EditorUI::onCreate()
{
	const int id = _selectedObjectID;
	if (id == 0) return false;
	LevelEditorLayer& L = *_editorLayer;
	if (!L._lockedLayers.empty())
	{
		int layer = L._currentLayer < 9999 ? L._currentLayer : 9999;
		if (layer < 0) layer = 0;
		if (L._lockedLayers[layer])
		{
			showNotification(fmt::format("Layer {} is locked.", (int)L._currentLayer));   // 0x1c20c0
			return true;
		}
	}
	// the object limits: 40000 .. 80000 objects need GJGameLevel +0x510 m_highObjectsEnabled (k69), 80000+ also +0x511
	// m_unlimitedObjectsEnabled (k93); start positions (31) are never limited (and skip the coin check)
	GJGameLevel* level = L.getLevel();
	const int count = L.objectCount();
	bool skipCoinCheck = false;
	if (39999 < count)
	{
		if (id == 31)
			skipCoinCheck = true;
		else
		{
			if (80000 <= count && !(level && level->coderBool("k93")))
			{
				showMaxError();
				return true;
			}
			if (!(level && level->coderBool("k69")))
			{
				showMaxBasicError();
				return true;
			}
		}
	}
	if (!skipCoinCheck && id == 1329 && 2 < L.coinCount())
	{
		if (_alertShown) return true;   // +0x2a8
		_alertShown = true;
		auto* a = AlertLayer::create("Max Coins", "You cannot add more than <cy>3</c> <cg>coins</c> in a single level.", "OK", 300.f,
									 [this](Node*) { _alertShown = false; });   // (tag 0x7a: FLAlert_Clicked clears +0x2a8)
		if (a) a->show();
		return true;
	}
	if (_selectedObject || !_selectedObjects.empty()) createUndoSelectObject(true);
	onCreateObject(_selectedObjectID);
	// (0x1b26c0: the cursor for the object's kind - CursorManager, not ported)
	return true;
}

// EditorUI 0x1b32a0: LevelEditorLayer::createObject(id, pos, false); an id whose default scale (+0x528 / +0x52c) is
// not 1 gets it (setObjectScale)
EdObj* EditorUI::createObject(int id, Vec2 pos)
{
	EdObj* o = _editorLayer->createObject(id, pos, false);
	if (!o) return nullptr;
	gdobj::GDObj& g = *o->gd;
	if (g.f<float>(0x528) != 1.f || g.f<float>(0x52c) != 1.f)
	{
		gdobj::setObjectScaleX(g, g.f<float>(0x528));
		gdobj::setObjectScaleY(g, g.f<float>(0x52c));
		_editorLayer->refreshObjectNodes(o);
	}
	return o;
}

// EditorUI::onCreateObject (0x1b2930): the object at +0x618's grid cell (clamped to the level) plus the id's offset;
// a selected object of the same id passes on its rotation / flips (duplicateValues)
EdObj* EditorUI::onCreateObject(int id)
{
	Vec2 p = gridPosition(_lastTouchWorld);
	const Vec2 cell = p;
	const float half = _gridSize * 0.5f;
	if (!(p.x > half - 3000.f)) p.x = half - 3000.f;
	if (!(p.y > -3000.f)) p.y = -3000.f;
	if (p.x > 240000.f - half) p.x = 240000.f - half;
	const bool tall = _editorLayer->_gdSettings && _editorLayer->_gdSettings->f<bool>(0x1cd);
	const float top = (float)(tall ? 1000 : 80) * 30.f + 90.f - half;
	if (p.y > top) p.y = top;
	const Vec2 idOff = objectOffset(id);
	bool flipX = false, flipY = false;
	float rot = 0.f;
	Vec2 checkOff = idOff;
	if (_selectedObject && _selectedObject->id() == id)
	{
		flipX = _selectedObject->isFlipX();
		flipY = _selectedObject->isFlipY();
		rot = _selectedObject->getRotation();
		checkOff = relativeOffset(_selectedObject, objectOffset(_selectedObject->id()));
	}
	const Vec2 checkPos = p + checkOff;
	p = p + idOff;
	if (_editorLayer->typeExistsAtPosition(id, checkPos, flipX, flipY, rot))
	{
		_swipeGridPos = Vec2(0.f, 0.f);
		return nullptr;
	}
	if (id < 0)
		for (auto& n : _swipePositions)
			if (n->getPosition().x == cell.x && n->getPosition().y == cell.y)
			{
				_swipeGridPos = Vec2(0.f, 0.f);
				return nullptr;
			}
	{
		auto n = Node::create();
		n->setPosition(cell);
		_swipePositions.emplace_back(n);
	}
	if (id < 1)
	{
		// a custom object: its string pasted (and selected), moved so its group parent (+0x486), else its centre, is on the
		// cell; when the selection before was the same custom object turned, the copy is turned the same way
		const std::vector<EdObj*> before = _selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
		const std::string str = GameManager::getInstance()->stringForCustomObject(id);
		// (+0x2f4: the editor statistics' per-gesture count - not kept)
		_touchMovedFlag = true;
		const std::vector<EdObj*> made = pasteObjects(str, false);
		if (made.empty()) return nullptr;
		auto parentIn = [](const std::vector<EdObj*>& v) -> EdObj* {
			for (EdObj* o : v)
				if (o->gd->f<bool>(0x486)) return o;
			return nullptr;
		};
		Vec2 target = cell;
		if (EdObj* parent = parentIn(made)) target = cell + (centerOfObjects(made, false) - parent->getPosition());
		repositionObjectsToCenter(made, target, false);
		if (made.size() != before.size()) return nullptr;
		EdObj* was = parentIn(before);
		EdObj* now = parentIn(made);
		if (!was || !now || was->id() != now->id() || was->getRotation() == now->getRotation()) return nullptr;
		const int turn = (int)(was->getRotation() - now->getRotation());
		if (turn % 90 != 0)
			for (EdObj* o : made)
			{
				const int t = o->objectType();
				if ((t == 0 || t == 21 || t == 25) && !o->gd->f<bool>(0x4c6)) return nullptr;
			}
		rotateObjects(made, (float)turn, Vec2(0.f, 0.f), false);   // (0x90a6e8 = (0, 0): rotateObjects' "no centre")
		return nullptr;
	}
	// (+0x2f4: the editor statistics' per-gesture count, LevelEditorLayer +0x3c50 / +0x3c70 - not kept)
	_touchMovedFlag = true;
	EdObj* o = createObject(id, p);
	if (!o) return nullptr;
	if (_selectedObject && o->id() == _selectedObject->id())
	{
		// 0x2021a0: back to the cell (the offset as the new object is turned), duplicateValues, 0x202230: the offset again
		gdobj::GDObj& g = *o->gd;
		Vec2 q = o->getPosition() - relativeOffset(o, objectOffset(o->id()));
		gdobj::setPosition(g, q.x, q.y);
		_editorLayer->removeObjectFromSection(o);
		_editorLayer->addToSection(o);
		duplicateValues(g, *_selectedObject->gd);
		q = o->getPosition() + relativeOffset(o, objectOffset(o->id()));
		gdobj::setPosition(g, q.x, q.y);
		_editorLayer->removeObjectFromSection(o);
		_editorLayer->addToSection(o);
		_editorLayer->refreshObjectNodes(o);
	}
	if (id == 914)
	{
		o->gd->text = "A";   // TextGameObject::updateTextObject("A", false)
		_editorLayer->refreshObjectNodes(o);
	}
	// (3032 keyframe objects: their keyframe group - not ported yet)
	selectObject(o, false);
	// (+0x4e8 == 1 speed objects: DrawGridLayer's speed-change list - not ported yet)
	updateSlider();
	return o;
}

// EditorUI::showMaxError (0x1b50d0) / showMaxBasicError (0x1b5210): once (+0x2a8), FLAlertLayer "Max Objects" (380 wide)
// tag 0x7e / 0x7d; its second button (FLAlert_Clicked 0x1b0fd0) sets the level's +0x511 / +0x510
void EditorUI::showMaxError()
{
	if (_alertShown) return;
	_alertShown = true;
	const std::string text = fmt::format(
		"You have reached the upper max limit of <cg>{}</c> objects. This limit can be removed completely, but it is <cr>not</c> "
		"recommended. Levels with object count above this limit will display a <co>warning</c> when played online.\n<cy>Unoptimized "
		"levels that use too many objects have a lower chance of being rated and featured.</c>",
		80000);
	auto* a = AlertLayer::create("Max Objects", text, "Cancel", "Unlimited", 380.f, [this](Node*) { _alertShown = false; },
								 [this](Node*) {
									 _alertShown = false;
									 if (GJGameLevel* l = _editorLayer->getLevel()) l->setCoderBool("k93", true);
								 });
	if (a) a->show();
}

void EditorUI::showMaxBasicError()
{
	if (_alertShown) return;
	_alertShown = true;
	const std::string text = fmt::format(
		"You have reached the max limit of <cg>{}</c> objects. You can increase it to <cy>{}</c>, but your level may become unstable "
		"on some devices, so it is recommended to stay below this limit. Levels with object count above this limit will display a "
		"<co>warning</c> when played online.",
		40000, 80000);
	auto* a = AlertLayer::create("Max Objects", text, "Cancel", "Increase", 380.f, [this](Node*) { _alertShown = false; },
								 [this](Node*) {
									 _alertShown = false;
									 if (GJGameLevel* l = _editorLayer->getLevel()) l->setCoderBool("k69", true);
								 });
	if (a) a->show();
}

// EditorUI 0x1b0530: the delete filter (gv 0005): 0 all, 1 decorations (type 7), 2 solids / slopes (type 0 / 25), 3 the
// id of gv 0006; never a 749 teleport target
bool EditorUI::canDeleteObject(EdObj* obj)
{
	if (!obj || obj->id() == 0x2ed) return false;
	const int mode = intVar("0005");
	if (mode == 0) return true;
	if (mode == 1) return obj->objectType() == 7;
	if (mode == 2) return obj->objectType() == 0 || obj->objectType() == 0x19;
	if (mode == 3) return obj->id() == intVar("0006");
	return false;
}

// EditorUI::onDelete (0x1aff90): the objects at +0x618. Swipe on (no shift): every one the delete filter allows; else
// the least recently picked (+0x478) one, cycling with the touch counter. Each is removed with its own undo.
void EditorUI::onDelete()
{
	std::vector<EdObj*> at = _editorLayer->objectsAtPosition(_lastTouchWorld);
	bool sticky = false;
	if (_swipeEnabled && !_shiftDown)
	{
		bool targets = false;
		for (EdObj* o : at)
			if (canDeleteObject(o))
			{
				if (!targets && o->id() == 0x2eb)
				{
					targets = true;
					deselectTargetPlayers();
				}
				_deleteList.push_back(o);
				if (!sticky) sticky = 0 < o->gd->f<int>(0x370);
			}
	}
	else
	{
		const int n = (int)at.size();
		for (int k = 0; k < n; k++)
		{
			EdObj* pick = nullptr;
			if (at.empty()) break;
			for (EdObj* o : at)
				if ((!pick || o->gd->f<int>(0x478) < pick->gd->f<int>(0x478)) && canSelectObject(o)) pick = o;
			if (!pick) break;
			pick->gd->f<int>(0x478) = _touchCounter;
			if (canDeleteObject(pick))
			{
				if (pick->id() == 0x2eb) deselectTargetPlayers();
				_deleteList.push_back(pick);
				sticky = 0 < pick->gd->f<int>(0x370);
				break;
			}
		}
	}
	if (!_stickyControls || _gv0180) sticky = false;
	else if (sticky)
	{
		// the linked groups' other members join the list; one DeleteMulti undo
		std::set<int> keys;
		for (EdObj* o : _deleteList)
			if (0 < o->gd->f<int>(0x370)) keys.insert(o->gd->f<int>(0x370));
		for (int k : keys)
		{
			auto it = _editorLayer->_stickyGroups.find(k);
			if (it == _editorLayer->_stickyGroups.end()) continue;
			for (EdObj* o : it->second)
				if (std::find(_deleteList.begin(), _deleteList.end(), o) == _deleteList.end()) _deleteList.push_back(o);
		}
		_editorLayer->pushUndo(LevelEditorLayer::makeUndoWithArray(_deleteList, EditorUndoCommand::DeleteMulti));
	}
	if (!_deleteList.empty()) _touchMovedFlag = true;   // (+0x2f4; CursorManager)
	for (EdObj* o : std::vector<EdObj*>(_deleteList))
	{
		o->gd->f<bool>(0x474) = o->gd->f<bool>(0x475);
		deselectObject(o);
		_editorLayer->removeObject(o, sticky);
		hideTransformControls();
	}
	_deleteList.clear();
	if (!_selectedObject && _selectedObjects.empty()) hideTransformControls();
	updateObjectInfoLabel();
	updateScaleControl();   // (vtable +0x1b0 slot 5, 0x202e80)
}

// EditorUI::onDeleteSelected (0x1b0990): the selected object (if the delete filter allows it: one Delete undo) or every
// selected object the filter allows (one DeleteMulti undo)
void EditorUI::onDeleteSelected()
{
	LevelEditorLayer& L = *_editorLayer;
	if (_selectedObjects.empty())
	{
		if (_selectedObject && canDeleteObject(_selectedObject))
		{
			EdObj* o = _selectedObject;
			o->gd->f<bool>(0x474) = o->gd->f<bool>(0x475);
			deselectObject(o);
			L._objectsDeleted++;
			L.pushUndo(LevelEditorLayer::makeUndoWithObject(o, EditorUndoCommand::Delete));
			L.deactivateEditorObject(o);
			L.removeObjectFromSection(o);
			L.removeSpecial(o);
			hideTransformControls();
		}
	}
	else
	{
		std::vector<EdObj*> del;
		for (EdObj* o : _selectedObjects)
			if (canDeleteObject(o)) del.push_back(o);
		bool targets = false;
		for (EdObj* o : del)
		{
			if (o->id() == 0x2eb) targets = true;
			o->gd->f<bool>(0x474) = o->gd->f<bool>(0x475);
			deselectObject(o);
			L.deactivateEditorObject(o);
			L.removeObjectFromSection(o);
			L.removeSpecial(o);
			hideTransformControls();
		}
		L._objectsDeleted += (int)del.size();
		L.pushUndo(LevelEditorLayer::makeUndoWithArray(del, EditorUndoCommand::DeleteMulti));
		if (targets) deselectTargetPlayers();
	}
	if (!_selectedObject && _selectedObjects.empty()) hideTransformControls();
	updateObjectInfoLabel();
	updateButtons();
}

void EditorUI::hideTransformControls()
{
	hideRotationControl();
	hideScaleControl();
	hideTransformControl();
}

// --- the selection -----------------------------------------------------------------------------------------------------
// EditorUI 0x1c9630: the selected object (unless a 749 teleport target) alone, else the selected objects without 749s
std::vector<EdObj*> EditorUI::getSelectedObjects()
{
	if (_selectedObject && _selectedObject->id() != 0x2ed) return {_selectedObject};
	std::vector<EdObj*> out;
	for (EdObj* o : _selectedObjects)
		if (o->id() != 0x2ed) out.push_back(o);
	return out;
}

// EditorUI 0x1c8500: the select filters (gv 0064 on: gv 0005 = 3 -> only gv 0006's id; gv 0133 a group the object must be
// in; gv 0139 a colour channel its main or detail must resolve to)
bool EditorUI::canSelectObject(EdObj* obj)
{
	if (boolVar("0064") && intVar("0005") == 3 && obj->id() != intVar("0006")) return false;
	const int group = intVar("0133");
	if (group != 0)
	{
		bool in = false;
		const int n = obj->gd->f<short>(0x498);
		for (int i = 0; i < n && i < (int)obj->gd->groups.size(); i++)
			if (obj->gd->groups[i] == group) { in = true; break; }
		if (!in) return false;
	}
	const int color = intVar("0139");
	if (color == 0) return true;
	if (resolvedColor(obj->gd->color[0]) == color) return true;
	if (obj->gd->hasDetail()) return resolvedColor(obj->gd->color[1]) == color;
	return false;
}

// EditorUI 0x1c8a30: gv 0005 = 3 -> only gv 0006's id; then the colour filter (gv 0139)
bool EditorUI::selectFilterMatchesColor(EdObj* obj)
{
	if (intVar("0005") == 3 && obj->id() != intVar("0006")) return false;
	const int color = intVar("0139");
	if (color == 0) return true;
	if (resolvedColor(obj->gd->color[0]) == color) return true;
	if (!obj->gd->hasDetail()) return false;
	return resolvedColor(obj->gd->color[1]) == color;
}

// EditorUI 0x1c7490 (selectObject): unless ignoreFilter, the select filters; everything deselected, the object selected
// (green, +0x478 = the touch counter)
void EditorUI::selectObject(EdObj* obj, bool ignoreFilter)
{
	if (!obj) return;
	if (!ignoreFilter && !canSelectObject(obj)) return;
	// 0x1c7490: an object of a linked group (+0x370, more than one object) selects through selectObjects
	if (_stickyControls && !_gv0180 && 0 < obj->gd->f<int>(0x370))
	{
		auto it = _editorLayer->_stickyGroups.find(obj->gd->f<int>(0x370));
		if (it != _editorLayer->_stickyGroups.end() && it->second.size() > 1)
		{
			deselectAll();
			selectObjects({obj}, false);
			return;
		}
	}
	_selectedNow = true;
	deselectAll();
	_selectedObject = obj;
	_editorLayer->selectObjectColor(obj, Color32(0, 255, 0, 255));   // 0x7032a4
	obj->gd->f<int>(0x478) = _touchCounter;
	_selectionChanged = true;
	refreshLiveSelect();
}

// EditorUI::selectObjects (0x1c7590): unless ignoreFilter the select filters drop objects; the selected object joins
// the selection, each new one is appended and coloured; one object in both -> selectObject
void EditorUI::selectObjects(std::vector<EdObj*> objs, bool ignoreFilter)
{
	if (objs.empty()) return;
	if (!ignoreFilter)
	{
		if (boolVar("0064") && intVar("0005") == 3)
		{
			const int id = intVar("0006");
			objs.erase(std::remove_if(objs.begin(), objs.end(), [&](EdObj* o) { return o->id() != id; }), objs.end());
			if (objs.empty()) return;
		}
		const int group = intVar("0133");
		if (group != 0)
		{
			objs.erase(std::remove_if(objs.begin(), objs.end(),
									  [&](EdObj* o) {
										  const int n = o->gd->f<short>(0x498);
										  for (int i = 0; i < n && i < (int)o->gd->groups.size(); i++)
											  if (o->gd->groups[i] == group) return false;
										  return true;
									  }),
					   objs.end());
			if (objs.empty()) return;
		}
		const int color = intVar("0139");
		if (color != 0)
		{
			objs.erase(std::remove_if(objs.begin(), objs.end(),
									  [&](EdObj* o) {
										  if (resolvedColor(o->gd->color[0]) == color) return false;
										  return !(o->gd->hasDetail() && resolvedColor(o->gd->color[1]) == color);
									  }),
					   objs.end());
			if (objs.empty()) return;
		}
	}
	stopActionByTag(0x7c);
	if (_selectedObject && std::find(objs.begin(), objs.end(), _selectedObject) == objs.end())
	{
		if (_selectedObjects.empty())
		{
			_selectedObjects.push_back(_selectedObject);
			_editorLayer->selectObjectColor(_selectedObject, Color32(0, 255, 0, 255));
		}
		else
			objs.push_back(_selectedObject);
		_selectionChanged = true;
	}
	_selectedObject = nullptr;
	std::set<int> stickies;   // (a CCDictionary keyed by the group: allKeys)
	for (EdObj* o : objs)
	{
		if (std::find(_selectedObjects.begin(), _selectedObjects.end(), o) != _selectedObjects.end()) continue;
		_selectedObjects.push_back(o);
		_editorLayer->selectObjectColor(o, Color32(0, 255, 0, 255));
		_selectionChanged = true;
		if (_stickyControls && !_gv0180 && 0 < o->gd->f<int>(0x370)) stickies.insert(o->gd->f<int>(0x370));
	}
	if (objs.size() == 1 && _selectedObjects.size() == 1)
	{
		EdObj* o = objs[0];
		bool solo = !_stickyControls || _gv0180 || o->gd->f<int>(0x370) < 1;
		if (!solo)
		{
			auto it = _editorLayer->_stickyGroups.find(o->gd->f<int>(0x370));
			solo = it == _editorLayer->_stickyGroups.end() || it->second.size() < 2;
		}
		if (solo) selectObject(o, false);
	}
	if (!_selectedObjects.empty() && !stickies.empty())
	{
		_stickyFound = true;   // +0x632
		for (int k : stickies)
		{
			auto it = _editorLayer->_stickyGroups.find(k);
			if (it == _editorLayer->_stickyGroups.end()) continue;
			for (EdObj* o : it->second)
				if (std::find(_selectedObjects.begin(), _selectedObjects.end(), o) == _selectedObjects.end())
				{
					_selectedObjects.push_back(o);
					_editorLayer->selectObjectColor(o, Color32(0, 255, 0, 255));
				}
		}
	}
	refreshLiveSelect();
}

// EditorUI 0x1c9570: a select undo unless every object is already selected, then selectObjects, updateButtons, 0x1b3b60
void EditorUI::selectObjectsWithUndo(std::vector<EdObj*> objs)
{
	if (objs.empty()) return;
	for (EdObj* o : objs)
		if ((_selectedObject && _selectedObject->uniqueID() != o->uniqueID()) ||
			std::find(_selectedObjects.begin(), _selectedObjects.end(), o) == _selectedObjects.end())
		{
			createUndoSelectObject(false);
			break;
		}
	selectObjects(objs, false);
	updateButtons();
	selectionChanged();
}

// EditorUI 0x1c7ed0: every object (m_objects) on the current editor layer
void EditorUI::selectAll()
{
	std::vector<EdObj*> objs;
	const short cur = _editorLayer->_currentLayer;
	for (EdObj* o : _editorLayer->objects())
	{
		const short l2 = o->gd->f<short>(0x4bc) == 0 ? (short)-1 : o->gd->f<short>(0x4bc);
		if (cur == -1 || cur == o->gd->f<short>(0x4ba) || cur == l2) objs.push_back(o);
	}
	selectObjectsWithUndo(objs);
	hideTransformControls();
}

// EditorUI 0x1c8010: the current layer's objects right of the view's centre (left: left of it; the centre = (W / 2,
// barH / 2 + H / 2) in the game layer)
void EditorUI::selectAllWithDirection(bool left)
{
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 c = screenToWorld(Vec2(win.width * 0.5f, _toolbarHeight * 0.5f + win.height * 0.5f));
	std::vector<EdObj*> objs;
	const short cur = _editorLayer->_currentLayer;
	for (EdObj* o : _editorLayer->objects())
	{
		const short l2 = o->gd->f<short>(0x4bc) == 0 ? (short)-1 : o->gd->f<short>(0x4bc);
		if (!(cur == -1 || cur == o->gd->f<short>(0x4ba) || cur == l2)) continue;
		const float x = o->getPosition().x;
		if (!left ? c.x < x : (x <= c.x && c.x != x)) objs.push_back(o);
	}
	selectObjectsWithUndo(objs);
	hideTransformControls();
}

// EditorUI 0x1c81d0: the selected object (same uniqueID) -> none (+0x608 reset), else out of the selection
void EditorUI::deselectObject(EdObj* obj)
{
	if (!obj) return;
	if (_selectedObject && _selectedObject->uniqueID() == obj->uniqueID())
	{
		stopActionByTag(0x7c);
		_selectedObject->gd->f<bool>(0x475) = false;
		_editorLayer->updateObjectEditorColor(_selectedObject);
		_selectedObject = nullptr;
		toggleEditObjectButton();
		_selectionChanged = true;
		_lastTouchEnd = Vec2(0.f, 0.f);
		return;
	}
	obj->gd->f<bool>(0x475) = false;
	_editorLayer->updateObjectEditorColor(obj);
	auto it = std::find(_selectedObjects.begin(), _selectedObjects.end(), obj);
	if (it != _selectedObjects.end())
	{
		_selectionChanged = true;
		_selectedObjects.erase(it);
	}
}

// EditorUI 0x1c82b0: everything deselected, then updateButtons, the controls hidden, the info label
void EditorUI::deselectAll()
{
	stopActionByTag(0x7c);
	if (_selectedObject)
	{
		_selectedObject->gd->f<bool>(0x475) = false;
		_editorLayer->updateObjectEditorColor(_selectedObject);
	}
	_selectedObject = nullptr;
	toggleEditObjectButton();
	_selectionChanged = true;
	_lastTouchEnd = Vec2(0.f, 0.f);
	for (EdObj* o : _selectedObjects)
	{
		o->gd->f<bool>(0x475) = false;
		_editorLayer->updateObjectEditorColor(o);
	}
	_selectedObjects.clear();
	updateButtons();
	hideTransformControls();
	updateObjectInfoLabel();
}

// EditorUI 0x1c83a0: the 749 teleport targets out of the selection
void EditorUI::deselectTargetPlayers()
{
	if (_selectedObjects.empty())
	{
		if (_selectedObject && _selectedObject->id() == 0x2ed)
		{
			stopActionByTag(0x7c);
			_selectedObject->gd->f<bool>(0x475) = false;
			_editorLayer->updateObjectEditorColor(_selectedObject);
			_selectedObject = nullptr;
			toggleEditObjectButton();
			_selectionChanged = true;
			_lastTouchEnd = Vec2(0.f, 0.f);
		}
		return;
	}
	std::vector<EdObj*> t;
	for (EdObj* o : _selectedObjects)
		if (o->id() == 0x2ed) t.push_back(o);
	for (EdObj* o : t) deselectObject(o);
}

// EditorUI::onDeselectAll (0x1c98d0): with a selection, a select undo first (cursor 0x78)
void EditorUI::onDeselectAll()
{
	if (_selectedObject || !_selectedObjects.empty()) createUndoSelectObject(false);
	deselectAll();
}

// EditorUI 0x1b3b60: without a selection the rotation / scale / transform controls hidden; the info label; the scale
// control's values (vtable +0x1b0 slot 5, 0x202e80)
void EditorUI::selectionChanged()
{
	if (!_selectedObject && _selectedObjects.empty()) hideTransformControls();
	updateObjectInfoLabel();
	updateScaleControl();
}

// EditorUI 0x1c96e0: with the live colour (+0x650) or HSV (+0x658) overlay open, it is reopened for the new selection
// (the overlays are not ported: nothing to do)
void EditorUI::refreshLiveSelect() {}

// EditorUI::createUndoObject (0x1b37e0): Transform = the selected object's GameObjectCopy, or the selected objects'
// (with the transform control shown, its state: +0x54, +0x51 = 1); unless noAdd, pushed
EditorUndoPtr EditorUI::createUndoObject(bool noAdd)
{
	EditorUndoPtr u;
	if (_selectedObjects.empty())
		u = LevelEditorLayer::makeUndoWithObject(_selectedObject, EditorUndoCommand::Transform);
	else
	{
		u = LevelEditorLayer::makeUndo(EditorUndoCommand::Transform);
		u->hasArray = true;
		for (EdObj* o : _selectedObjects) u->copies.push_back(EditorObjectCopy::create(o));
	}
	if (u && _transformControl && _transformControl->isVisible()) storeTransformUndo(*u);
	if (!noAdd) _editorLayer->pushUndo(u);
	return u;
}

// EditorUI::createUndoSelectObject (0x1b3a50): Select - the selection now (getSelectedObjects), +0x50 = chained; pushed
void EditorUI::createUndoSelectObject(bool chained)
{
	auto u = LevelEditorLayer::makeUndoWithArray(getSelectedObjects(), EditorUndoCommand::Select);
	u->chained = chained;
	_editorLayer->pushUndo(u);
}

// the undo / redo buttons (0x1b3bc0 / 0x1b3c30): LevelEditorLayer::undoLastAction / redoLastAction, updateButtons, a
// shown rotation control placed again (+0x338 = 1, 0x2025e0), 0x1b3b60. (The cursor: not ported)
void EditorUI::onUndo()
{
	_editorLayer->undoLastAction();
	updateButtons();
	if (_rotationControl && _rotationControl->isVisible())
	{
		_selectionChanged = true;
		activateRotationControl();
	}
	selectionChanged();
}

void EditorUI::onRedo()
{
	_editorLayer->redoLastAction();
	updateButtons();
	if (_rotationControl && _rotationControl->isVisible())
	{
		_selectionChanged = true;
		activateRotationControl();
	}
	selectionChanged();
}

// EditorUI::moveObject (0x1fee70): position + delta clamped to the level, setPosition, updateStartValues, section move
void EditorUI::moveObject(EdObj* obj, Vec2 delta)
{
	if (!obj) return;
	Vec2 p = obj->getPosition() + delta;
	float y = -3000.f <= p.y ? p.y : -3000.f;
	float x = -3000.f <= p.x ? p.x : -3000.f;
	if (!(x <= 240000.f)) x = 240000.f;
	const bool tall = _editorLayer->_gdSettings && _editorLayer->_gdSettings->f<bool>(0x1cd);
	const float top = (float)(tall ? 1000 : 80) * 30.f + 90.f;
	if (!(y <= top)) y = top;
	_editorLayer->setObjectPosition(obj, Vec2(x, y));
	gdobj::updateStartValues(*obj->gd);
	_editorLayer->removeObjectFromSection(obj);
	_editorLayer->addToSection(obj);
	if (obj->gd->f<bool>(0x4ef))
	{
		obj->gd->f<float>(0x718) = 0.f;
		obj->gd->f<float>(0x71c) = 0.f;
	}
}

// EditorUI 0x1feb10 (via 0x1feae0, the button's tag): moveForCommand; one object: a Transform undo with its copy, moved;
// several: createUndoObject, each moved; then the transform / rotation / scale controls, updateButtons
void EditorUI::moveObjectCall(int command)
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	// (the editor statistics +0x3c3c / +0x3c70 and the cursor: not kept)
	const Vec2 d = moveForCommand(command);
	if (_selectedObjects.empty())
	{
		_editorLayer->pushUndo(LevelEditorLayer::makeUndoWithObject(_selectedObject, EditorUndoCommand::Transform));
		moveObject(_selectedObject, d);
	}
	else
	{
		createUndoObject(false);
		for (EdObj* o : std::vector<EdObj*>(_selectedObjects)) moveObject(o, d);
	}
	// a shown transform control: its position + d, then 0x1a5880
	if (_transformControl && _transformControl->isVisible())
	{
		_transformWorld += d;
		_controlsOffset += d;
		_transformControl->anchorDragged();
	}
	if (_rotationControl && _rotationControl->isVisible())
	{
		_selectionChanged = true;
		activateRotationControl();
	}
	updateScaleControl();
	updateButtons();
}

// EditorUI::moveForCommand (0x201d60, jump table 0x201fc0 for commands 1..36): small 2, normal the grid +0x2b8, big
// 5 x grid, tiny 0.5, half grid / 2, quarter grid / 4, 0.1, grid / 8, custom +0x6a8 x 3
Vec2 EditorUI::moveForCommand(int command)
{
	const float g = _gridSize;
	switch (command)
	{
	case 1: return Vec2(-2.f, 0.f);
	case 2: return Vec2(2.f, 0.f);
	case 3: return Vec2(0.f, 2.f);
	case 4: return Vec2(0.f, -2.f);
	case 5: return Vec2(-g, 0.f);
	case 6: return Vec2(g, 0.f);
	case 7: return Vec2(0.f, g);
	case 8: return Vec2(0.f, -g);
	case 9: return Vec2(-g * 5.f, 0.f);
	case 10: return Vec2(g * 5.f, 0.f);
	case 11: return Vec2(0.f, g * 5.f);
	case 12: return Vec2(0.f, -g * 5.f);
	case 13: return Vec2(-0.5f, 0.f);
	case 14: return Vec2(0.5f, 0.f);
	case 15: return Vec2(0.f, 0.5f);
	case 16: return Vec2(0.f, -0.5f);
	case 17: return Vec2(-g * 0.5f, 0.f);
	case 18: return Vec2(g * 0.5f, 0.f);
	case 19: return Vec2(0.f, g * 0.5f);
	case 20: return Vec2(0.f, -g * 0.5f);
	case 21: return Vec2(-g * 0.25f, 0.f);
	case 22: return Vec2(g * 0.25f, 0.f);
	case 23: return Vec2(0.f, g * 0.25f);
	case 24: return Vec2(0.f, -g * 0.25f);
	case 25: return Vec2(-0.1f, 0.f);
	case 26: return Vec2(0.1f, 0.f);
	case 27: return Vec2(0.f, 0.1f);
	case 28: return Vec2(0.f, -0.1f);
	case 29: return Vec2(-g * 0.125f, 0.f);
	case 30: return Vec2(g * 0.125f, 0.f);
	case 31: return Vec2(0.f, g * 0.125f);
	case 32: return Vec2(0.f, -g * 0.125f);
	case 33: return Vec2(-_customMoveStep * 3.f, 0.f);
	case 34: return Vec2(_customMoveStep * 3.f, 0.f);
	case 35: return Vec2(0.f, _customMoveStep * 3.f);
	case 36: return Vec2(0.f, -_customMoveStep * 3.f);
	default: return Vec2(0.f, 0.f);
	}
}


// the editor's split (0x1c5360): every piece between separators, a trailing empty one dropped
static std::vector<std::string> splitPieces(const std::string& s, char sep)
{
	std::vector<std::string> out;
	size_t from = 0;
	for (;;)
	{
		const size_t at = s.find(sep, from);
		const std::string piece = s.substr(from, at == std::string::npos ? std::string::npos : at - from);
		if (!piece.empty() || from != s.size()) out.push_back(piece);
		if (at == std::string::npos) break;
		from = at + 1;
	}
	return out;
}

// copyObjects (0x1c5700): unless noSort the objects sorted by uniqueID in place (qsort 0x19f2e0); each one but a 749
// teleport target as its save string + ";" (a 3032 keyframe with +0x754 one higher while it is written)
std::string EditorUI::copyObjects(std::vector<EdObj*>& objs, bool noSort)
{
	if (!noSort) std::sort(objs.begin(), objs.end(), [](EdObj* a, EdObj* b) { return a->uniqueID() < b->uniqueID(); });
	std::string out;
	for (EdObj* o : objs)
	{
		if (o->id() == 0x2ed) continue;
		if (o->id() == 0xbd8) o->gd->f<int>(0x754)++;
		out += _editorLayer->objectSaveString(o);
		out += ';';
		if (o->id() == 0xbd8) o->gd->f<int>(0x754)--;
	}
	return out;
}

// LevelEditorLayer::createObjectsFromString (0x3f0150): an empty string makes nothing; the redo list cleared; each piece
// (while below 80000 objects, unless noLimit) as a new object (no 142, no fourth 1329); with a current editor layer a
// copy on neither of its layers moves to it (not while +0x39d8); stopped by the limit: the Max Objects alert
std::vector<EdObj*> EditorUI::createObjectsFromString(const std::string& str, bool noLimit)
{
	std::vector<EdObj*> made;
	if (str.empty()) return made;
	LevelEditorLayer& L = *_editorLayer;
	L._redoObjects.clear();
	for (const std::string& piece : splitPieces(str, ';'))
	{
		if (!noLimit && 80000 <= L.objectCount())
		{
			showMaxError();
			break;
		}
		EdObj* o = L.addObjectFromString(piece);
		if (!o) continue;
		gdobj::GDObj& g = *o->gd;
		const short cur = L._currentLayer;
		if (cur != -1 && !_keepPasteLayer && g.f<short>(0x4ba) != cur && g.f<short>(0x4bc) != cur) g.f<short>(0x4ba) = cur;
		made.push_back(o);
	}
	return made;
}

// LevelEditorLayer 0x3f4410: with locked layers, the first locked layer a piece would land on (keys 20 / 61, the current
// editor layer as createObjectsFromString moves it), else -1
static int lockedLayerForPaste(LevelEditorLayer& L, const std::string& str, bool keepLayer)
{
	if (L._lockedLayerCount == 0) return -1;
	for (const std::string& piece : splitPieces(str, ';'))
	{
		const std::vector<std::string> kv = splitPieces(piece, ',');
		int l1 = 0, l2 = 0;
		for (size_t i = 0; i + 1 < kv.size(); i += 2)
		{
			const int k = std::atoi(kv[i].c_str());
			if (k == 20) l1 = std::atoi(kv[i + 1].c_str());
			else if (k == 61) l2 = std::atoi(kv[i + 1].c_str());
		}
		const int cur = L._currentLayer;
		if (cur != -1 && !keepLayer && l1 != cur && l2 != cur) l1 = cur;
		const int c1 = std::clamp(l1, 0, 9999), c2 = std::clamp(l2, 0, 9999);
		if (L._lockedLayers[c1]) return c1;
		if (c2 != 0 && L._lockedLayers[c2]) return c2;
	}
	return -1;
}

// pasteObjects (0x1c6100, without its colour part - pasteObjectsWithColor): a locked target layer stops it ("Layer %i is
// locked."); the objects made with the group parents kept apart (+0xf98), no object limit with the level's +0x511 (k93);
// unless noUndo one Paste undo; the copies selected: one by selectObject, several straight into the selection, all
// (0, 255, 255); their linked groups made new
std::vector<EdObj*> EditorUI::pasteObjects(const std::string& str, bool noUndo)
{
	LevelEditorLayer& L = *_editorLayer;
	const int locked = lockedLayerForPaste(L, str, _keepPasteLayer);
	if (locked != -1)
	{
		showNotification(fmt::format("Layer {} is locked.", locked));   // 0x1c20c0 (tag 127: the replaced popup's fade - not ported)
		return {};
	}
	L.beginPasteParents();
	GJGameLevel* level = L.getLevel();
	std::vector<EdObj*> made = createObjectsFromString(str, level && level->coderBool("k93"));
	L.endPasteParents();
	if (str.empty()) return made;
	// (+0x3c34: the editor statistics' pasted count - not kept)
	if (!noUndo) L.pushUndo(LevelEditorLayer::makeUndoWithArray(made, EditorUndoCommand::Paste));
	if (!made.empty())
	{
		deselectAll();
		if (made.size() == 1)
		{
			selectObject(made[0], false);
			if (_selectedObject) L.selectObjectColor(_selectedObject, Color32(0, 255, 255, 255));
		}
		else
			for (EdObj* o : made)
			{
				_selectedObjects.push_back(o);
				L.selectObjectColor(o, Color32(0, 255, 255, 255));
			}
		assignNewStickyGroups(made);
	}
	return made;
}

// GJBaseGameLayer::assignNewStickyGroups (0x32d4f0): the objects by linked group (a CCDictionary: insertion order), each
// set ungrouped and grouped again (a new group)
void EditorUI::assignNewStickyGroups(const std::vector<EdObj*>& objs)
{
	std::vector<std::pair<int, std::vector<EdObj*>>> groups;
	for (EdObj* o : objs)
	{
		const int k = o->gd->f<int>(0x370);
		if (k <= 0) continue;
		auto it = std::find_if(groups.begin(), groups.end(), [k](const auto& g) { return g.first == k; });
		if (it == groups.end()) groups.push_back({k, {o}});
		else it->second.push_back(o);
	}
	for (auto& [k, list] : groups)
	{
		_editorLayer->ungroupStickyObjects(list);
		_editorLayer->groupStickyObjects(list);
	}
}

// 0x1c73f0: every object moved by center - centerOfObjects(objs)
void EditorUI::repositionObjectsToCenter(const std::vector<EdObj*>& objs, Vec2 center, bool ignoreCenterObject)
{
	const Vec2 d = center - centerOfObjects(objs, ignoreCenterObject);
	for (EdObj* o : objs) moveObject(o, d);
}

namespace
{
	std::string s_clipboard;   // GameManager +0x208 (not saved)
	int s_clipboardCount = 0;  // GameManager +0x228: the selection's size when copied (0 for a single object)
}

// onDuplicate (0x1c5520): the object limits (count + the selection's size: above 80000 needs k93 and k69, above 40000
// k69); copy + paste in place with the copies on their own editor layers (+0x39d8); no select undo, no move
void EditorUI::onDuplicate()
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	// (CursorManager 0x67: not ported)
	LevelEditorLayer& L = *_editorLayer;
	GJGameLevel* level = L.getLevel();
	const int count = L.objectCount() + (int)_selectedObjects.size();
	if (count > 80000 && !(level && level->coderBool("k93")))
	{
		showMaxError();
		return;
	}
	if (count > 40000 && !(level && level->coderBool("k69")))
	{
		showMaxBasicError();
		return;
	}
	std::vector<EdObj*> one{_selectedObject};
	const std::string s = copyObjects(_selectedObjects.empty() ? one : _selectedObjects, false);
	_keepPasteLayer = true;
	pasteObjects(s, false);
	_keepPasteLayer = false;
	// (the editor statistics +0x3c3c: not kept)
	updateButtons();
	updateObjectInfoLabel();
}

// 0x1c5ca0: the selection (not a lone 749) copied into the clipboard, with its size; updateButtons
void EditorUI::copyToClipboard(bool withColor)
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	if (_selectedObject && _selectedObject->id() == 0x2ed) return;
	std::vector<EdObj*> one{_selectedObject};
	std::vector<EdObj*>& objs = _selectedObjects.empty() ? one : _selectedObjects;
	if (withColor)
	{
		// (copyObjects sorts the array in place by uniqueID before it collects the colours)
		std::sort(objs.begin(), objs.end(), [](EdObj* a, EdObj* b) { return a->uniqueID() < b->uniqueID(); });
		s_clipboard = copyObjectsWithColor(objs);
	}
	else
		s_clipboard = copyObjects(objs, false);
	s_clipboardCount = (int)_selectedObjects.size();
	updateButtons();
}

// 0x1c5ea0: the object limits with the copied count; pasteObjects, the copies centred on the view's centre cell
// (gridPosition of (W / 2, barH / 2 + H / 2)); updateButtons, the info label
void EditorUI::pasteFromClipboard(bool withColor)
{
	if (s_clipboard.empty()) return;
	LevelEditorLayer& L = *_editorLayer;
	GJGameLevel* level = L.getLevel();
	const int count = s_clipboardCount + L.objectCount();
	if (count > 80000 && !(level && level->coderBool("k93")))
	{
		showMaxError();
		return;
	}
	if (count > 40000 && !(level && level->coderBool("k69")))
	{
		showMaxBasicError();
		return;
	}
	const std::vector<EdObj*> made = withColor ? pasteObjectsWithColor(s_clipboard) : pasteObjects(s_clipboard, false);
	// (the editor statistics +0x3c3c: not kept)
	if (!made.empty())
	{
		const Size win = Director::getInstance()->getVisibleSize();
		const Vec2 target = gridPosition(screenToWorld(Vec2(win.width * 0.5f, _toolbarHeight * 0.5f + win.height * 0.5f)));
		repositionObjectsToCenter(made, target, false);
	}
	updateButtons();
	updateObjectInfoLabel();
}

// onCopy (0x1c5c50) / onPaste (0x1c5e20): (CursorManager 0x6e / 0x6f: not ported)
void EditorUI::onCopy()
{
	if (_selectedObject || !_selectedObjects.empty()) copyToClipboard(false);
}

void EditorUI::onPaste()
{
	if (!s_clipboard.empty()) pasteFromClipboard(false);
}

bool EditorUI::hasClipboard() const { return !s_clipboard.empty(); }

// FUN_1401c5ca0 / FUN_1401c5ea0 with the colour flag
void EditorUI::onCopyWithColor() { copyToClipboard(true); }

void EditorUI::onPasteWithColor() { pasteFromClipboard(true); }

bool isMirroredOffsetObject(int id) { return mirroredOffsetObject(id); }

Vec2 EditorUI::objectOffsetFor(int id) { return objectOffset(id); }

// the editor layer arrows. NOT yet checked against the exe (onGroupUp 0x1beaa0 / onGroupDown 0x1beac0 / onGoToBaseLayer
// 0x1b56a0 / onLockLayer / updateGroupIDLabel: TODO)
void EditorUI::onGroupUp()
{
	_editorLayer->_currentLayer = (short)std::min(9999, _editorLayer->_currentLayer + 1);
	deselectAll();
	updateGroupIDLabel();
}

void EditorUI::onGroupDown()
{
	_editorLayer->_currentLayer = (short)std::max(-1, _editorLayer->_currentLayer - 1);
	deselectAll();
	updateGroupIDLabel();
}

void EditorUI::onGoToBaseLayer()
{
	_editorLayer->_currentLayer = -1;
	updateGroupIDLabel();
}

// EditorUI::onLockLayer (0x1bec50): only with gv 0103 "Layer Locking" (+0x394a), layers 1 .. 9999; +0x3b88 counts the locked ones
void EditorUI::onLockLayer()
{
	if (!GameManager::getInstance()->getGameVariable("0103")) return;
	LevelEditorLayer& L = *_editorLayer;
	const short l = L._currentLayer;
	if (l < 10000 && 0 < l)
	{
		L._lockedLayers[l] = !L._lockedLayers[l];
		L._lockedLayerCount += L._lockedLayers[l] ? 1 : -1;
	}
	updateGroupIDLabel();
}

// LevelEditorLayer::copyObjectState (0x400c10): a hidden object (id 207 with a main and a detail colour) keeps the colours, the
// attributes and the groups
void EditorUI::onCopyState()
{
	if (!_selectedObject) return;
	copyObjectState(_selectedObject);
	updateButtons();
}
void EditorUI::copyObjectState(EdObj* obj)
{
	if (!obj) return;
	LevelEditorLayer& L = *_editorLayer;
	if (!L._copiedState)
	{
		L._copiedState = gdobj::createObject(0xcf, 0.f, 0.f);
		gdobj::GDObj& c = *L._copiedState;
		c.f<uint64_t>(0x450) = reinterpret_cast<uint64_t>(c.color[0]);
		c.f<uint64_t>(0x458) = reinterpret_cast<uint64_t>(c.color[1]);
	}
	gdobj::GDObj& c = *L._copiedState;
	*reinterpret_cast<uint64_t*>(c.color[0]) = 0;
	*reinterpret_cast<uint64_t*>(c.color[1]) = 0;
	duplicateColorMode(c, *obj->gd);
	gdobj::duplicateAttributes(c, *obj->gd);
	gdobj::applyGroupState(c, *obj->gd);
}

// 0x1c70e0: attributes on each; unless gv 0156 "Disable Paste State Groups" the groups too
void EditorUI::onPasteState()
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	LevelEditorLayer& L = *_editorLayer;
	if (L._copiedState)
	{
		const auto objs = _selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
		const bool groups = !GameManager::getInstance()->getGameVariable("0156");
		for (EdObj* o : objs)
		{
			gdobj::duplicateAttributes(*o->gd, *L._copiedState);
			o->gd->f<bool>(0x484) = true;
			if (groups) gdobj::applyGroupState(*o->gd, *L._copiedState);
			L.refreshObjectNodes(o);
		}
	}
	updateObjectInfoLabel();
}

// 0x1c72a0
void EditorUI::onPasteColor()
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	LevelEditorLayer& L = *_editorLayer;
	if (L._copiedState)
	{
		const auto objs = _selectedObject ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
		for (EdObj* o : objs)
		{
			duplicateColorMode(*o->gd, *L._copiedState);
			o->gd->f<bool>(0x484) = true;
			L.refreshObjectNodes(o);
		}
	}
	updateObjectInfoLabel();
}

// 0x1b53f0: the selection's first layer (or second, when already on the first and it has one)
void EditorUI::onGoToLayer()
{
	if (!_selectedObject && _selectedObjects.empty()) return;
	LevelEditorLayer& L = *_editorLayer;
	const short cur = L._currentLayer;
	short a = 0, b = 0;
	if (_selectedObject)
	{
		a = _selectedObject->gd->f<short>(0x4ba);
		b = _selectedObject->gd->f<short>(0x4bc);
	}
	else
	{
		a = (short)commonEditorLayer(_selectedObjects, false);
		b = (short)commonEditorLayer(_selectedObjects, true);
	}
	L._currentLayer = b == 0 ? a : a == 0 ? b : cur == b ? a : b;
	updateGroupIDLabel();
}

// 0x1b5560 -> 0x3f8ac0: the first layer from 1 (at most 1000) no object is on
void EditorUI::onNextFreeLayer()
{
	std::set<int> used;
	for (EdObj* o : _editorLayer->objects())
	{
		used.insert(o->gd->f<short>(0x4ba));
		used.insert(o->gd->f<short>(0x4bc));
	}
	int l = 1;
	while (used.count(l) && l + 1 <= 1000) l++;
	_editorLayer->_currentLayer = (short)l;
	updateGroupIDLabel();
}

void EditorUI::updateGroupIDLabel()
{
	if (!_layerLabel) return;
	const int l = _editorLayer->_currentLayer;
	_layerLabel->setString(l < 0 ? "All" : std::to_string(l));
	GameToolbox::limitLabelWidth(_layerLabel, 38.f, 0.6f, 0.f);
	// (updateGroupIDLabel 0x1beaf0: a locked layer: label (255, 150, 0) + the lock; the base arrow +0x548 on a real layer, the next
	// free layer + +0x4d0 on "All")
	const bool locked = l >= 0 && l < 10000 && _editorLayer->_lockedLayers[l];
	_layerLabel->setColor(locked ? Color32(255, 150, 0, 255) : Color32(255, 255, 255, 255));
	if (_lockSprite) _lockSprite->setVisible(locked);
	if (_baseLayerBtn) _baseLayerBtn->setVisible(l >= 0);
	if (_plusLayerBtn) _plusLayerBtn->setVisible(l < 0);
}

// updateOptions 0x3eef70's EditorUI part: the layer label, +0x393 = gv 0097 (the three link buttons enabled and shown with it), +0x394 =
// gv 0180, +0x2e3 = gv 0112
void EditorUI::optionsChanged()
{
	auto* gm = GameManager::getInstance();
	updateGroupIDLabel();
	_stickyControls = gm->getGameVariable("0097");
	_gv0180 = gm->getGameVariable("0180");
	for (auto* b : {_stickyToggleBtn, _groupStickyBtn, _ungroupStickyBtn})
		if (b)
		{
			b->setEnabled(_stickyControls);
			b->setVisible(_stickyControls);
		}
	_increaseScale = gm->getGameVariable("0112");
}

// updateObjectInfoLabel (0x1aea40), with gv 0041: the selection's colours ("C: " / "C1: \nC2: "; several objects: "?" where
// they differ), up to 5 groups ("(g)" where not every object has it, "*" = this object is the group's parent), the z layer
// / z order, the editor layers ("EL: "), up to 5 control IDs, a lone trigger's order + points, the selection's size
void EditorUI::updateObjectInfoLabel()
{
	if (!GameManager::getInstance()->getGameVariable("0041")) return;
	if (!_objectInfoLabel) return;
	constexpr int kMixed = -10001;
	// the colour shown as main / detail (0x450 / 0x458: {id, default}; id 0 or = default -> default)
	auto chan = [](const gdobj::GDObj& g, int off) -> const int* { return (const int*)(uintptr_t)g.f<uint64_t>(off); };
	auto resolve = [](const int* c) { return (c[1] == c[0] || c[0] == 0) ? c[1] : c[0]; };
	auto twoColors = [&](const gdobj::GDObj& g) {
		const short cct = g.f<short>(0x418);
		const bool notColorable = cct ? cct == 1 : g.f<bool>(0x514);
		const int* m = chan(g, 0x450);
		return notColorable || g.f<uint64_t>(0x380) != 0 || (m && (m[1] == 1004 || m[1] == 0));
	};
	int count = 0;   // +0x3b0's count (0 for a lone object)
	int mainC = -2, detailC = -2, zLayer = -1, zOrder = -1, layer1 = -1, layer2 = -1;
	auto zLayerOf = [](const gdobj::GDObj& g) { return g.f<int>(0x46c) ? g.f<int>(0x46c) : g.f<int>(0x464); };
	auto zOrderOf = [](const gdobj::GDObj& g) { return g.f<int>(0x470) ? g.f<int>(0x470) : g.f<int>(0x420); };
	if (!_selectedObjects.empty())
	{
		count = (int)_selectedObjects.size();
		auto merge = [&](int& acc, int v, int unset) {
			if (acc == kMixed) return;
			if (acc == unset) acc = v;
			else if (acc != v) acc = kMixed;
		};
		for (EdObj* o : _selectedObjects)
		{
			const gdobj::GDObj& g = *o->gd;
			const bool two = twoColors(g);
			if (mainC != kMixed && two)
				if (const int* m = chan(g, 0x450)) merge(mainC, resolve(m), -2);
			if (detailC != kMixed)
				if (const int* d = two ? chan(g, 0x458) : chan(g, 0x450)) merge(detailC, resolve(d), -2);
			merge(zLayer, zLayerOf(g), -1);
			merge(zOrder, zOrderOf(g), -1);
			merge(layer1, g.f<short>(0x4ba), -1);
			merge(layer2, g.f<short>(0x4bc), -1);
		}
	}
	else
	{
		if (!_selectedObject)
		{
			_objectInfoLabel->setString(" ");
			return;
		}
		const gdobj::GDObj& g = *_selectedObject->gd;
		const bool two = twoColors(g);
		const int* m = chan(g, 0x450);
		mainC = two && m ? resolve(m) : -2;
		const int* d = two ? chan(g, 0x458) : m;
		detailC = d ? resolve(d) : -2;
		zLayer = zLayerOf(g);
		zOrder = zOrderOf(g);
		layer1 = g.f<short>(0x4ba);
		layer2 = g.f<short>(0x4bc);
	}
	// the groups (count per group, the groups this object parents) and the triggers' control IDs (+0x698)
	std::map<int, int> groups, cids;
	std::set<int> parents;
	int groupEntries = 0;
	const std::vector<EdObj*> objs = _selectedObjects.empty() ? std::vector<EdObj*>{_selectedObject} : _selectedObjects;
	for (EdObj* o : objs)
	{
		const gdobj::GDObj& g = *o->gd;
		const int n = g.f<short>(0x498);
		for (int i = 0; i < n; i++)
		{
			const int group = i <= 9 && i < (int)g.groups.size() ? g.groups[i] : 0;
			groups[group]++;
			if (g.f<bool>(0x49a))
			{
				auto it = _editorLayer->_groupParents.find(group);
				if (it != _editorLayer->_groupParents.end() && !it->second.empty() && it->second[0] == o) parents.insert(group);
			}
			groupEntries++;
		}
		if (g.f<int>(0x4e8) == 1 && g.f<int>(0x698) > 0) cids[g.f<int>(0x698)]++;
	}
	auto colorText = [](int c) { return c < 1000 ? fmt::format("{}", c) : specialColorName(c); };
	const std::string mainS = mainC == -2 ? "-" : mainC == kMixed ? "?" : colorText(mainC);
	const std::string detailS = detailC == -2 ? "-" : detailC == kMixed ? "?" : detailC < 0 ? "-" : colorText(detailC);
	std::string s;
	if (detailC == -2 || mainC == -2)
		s += "C: " + (detailC == -2 ? mainS : detailS) + "\n";
	else
		s += fmt::format("C1: {}\nC2: {}\n", mainS, detailS);
	if (groupEntries > 0)
	{
		s += "G: ";
		int shown = 0;
		for (const auto& [group, n] : groups)
		{
			if (shown) s += ",";
			const std::string mark = parents.count(group) ? "*" : "";
			s += n >= (int)objs.size() ? fmt::format("{}{}", group, mark) : fmt::format("({}{})", group, mark);
			if (++shown >= 5) break;
		}
		if (groups.size() > 5) s += "...";
		s += "\n";
	}
	const char* layerS = "?";
	switch (zLayer)
	{
	case -5: layerS = "B5"; break;
	case -3: layerS = "B4"; break;
	case -1: layerS = "B3"; break;
	case 1: layerS = "B2"; break;
	case 3: layerS = "B1"; break;
	case 5: layerS = "T1"; break;
	case 7: layerS = "T2"; break;
	case 9: layerS = "T3"; break;
	case 11: layerS = "T4"; break;
	default: break;
	}
	const std::string zS = zOrder == kMixed ? "?" : fmt::format("{}", zOrder);
	s += fmt::format("Layer: {}\nZ: {}\n", layerS, zS);
	std::string el;
	if (layer1 && layer1 != kMixed) el += fmt::format("{}", layer1);
	if (layer2 && layer2 != kMixed) el += el.empty() ? fmt::format("{}", layer1) : fmt::format(", {}", layer2);   // (GD: layer 1 here)
	if (!el.empty()) s += fmt::format("EL: {}\n", el);
	if (!cids.empty())
	{
		s += "CID: ";
		int shown = 0;
		for (const auto& [cid, n] : cids)
		{
			const bool all = n >= (int)objs.size();
			if (shown) s += ",";
			if (!all) s += "(";
			s += fmt::format("{}", cid);
			if (!all) s += ")";
			if (++shown >= 5) break;
		}
		if (cids.size() > 5) s += "...";
		s += "\n";
	}
	if (_selectedObject && _selectedObject->gd->f<int>(0x4e8) == 1)
	{
		const gdobj::GDObj& g = *_selectedObject->gd;
		if (g.f<uint64_t>(0x6fc) != 0) s += fmt::format("Order: {},{}\n", g.f<int>(0x700), g.f<int>(0x6fc));
		const Vec2 p = _selectedObject->getPosition();
		s += fmt::format("{:.1f} {:.1f}, {:.1f} {:.1f}\n", p.x, p.y, g.f<float>(0x708), g.f<float>(0x70c));
	}
	if (count > 1) s += fmt::format("Objects: {}", count);
	_objectInfoLabel->setString(s);
}

// EditorUI::toggleObjectInfoLabel (0x1ae9b0): the label shown with gv 0041, refreshed when shown
void EditorUI::toggleObjectInfoLabel()
{
	const bool on = boolVar("0041");
	if (_objectInfoLabel) _objectInfoLabel->setVisible(on);
	if (on) updateObjectInfoLabel();
}

// EditorUI::getCreateBtn (0x1f1390): the object as the top sprite of a 32 x 32 ButtonSprite on GJ_button_0<bg> (else 01),
// shrunk to 32 / max(w, h) of getObjectRect when needed; the item at 0.9, the id at +0x228
MenuItemSpriteExtra* EditorUI::getCreateBtn(int id, int bg)
{
	const char* tex = bg == 2 ? "GJ_button_02.png" : bg == 3 ? "GJ_button_03.png" : bg == 4 ? "GJ_button_04.png"
					  : bg == 5 ? "GJ_button_05.png" : bg == 6 ? "GJ_button_06.png" : "GJ_button_01.png";
	GameObject* obj = GameObject::createEditorIcon(id);
	// (OpenDash only: an id it cannot draw yet gets a placeholder block)
	Sprite* top = obj ? static_cast<Sprite*>(obj) : Sprite::createWithSpriteFrameName("square_01_001.png");
	auto* bs = ButtonSprite::create(top, 32, 0, 32.f, 1.f, true, GameToolbox::getTextureString(tex), true);
	if (obj)
	{
		EditorObjectEntry probe;
		probe.gd = gdobj::createObject(id, 0.f, 0.f);
		probe.nodes.push_back(obj);
		if (probe.gd)
		{
			// (getObjectRect measures the button's object: getRScaleX / Y (0x2957b0) = its node scale, which ButtonSprite::init
			// may have lowered to fit - 918, 48 x 48 in a 32 button)
			probe.gd->f<float>(0x488) = obj->getScaleX();
			probe.gd->f<float>(0x48c) = obj->getScaleY();
			// (getObjectRect: an object with a colour sprite / custom child measures its content size, not the trimmed texture
			// rect - the emulated object data has no +0x380 sprite pointer for every id, the drawn node knows)
			Rect r = _editorLayer->getObjectRect(&probe);
			if (!obj->_childSprites.empty()) r.size = r.size.width >= obj->getContentSize().width ? r.size : obj->getContentSize();
			const float m = std::max(r.size.width, r.size.height);
			if (32.f / m < obj->getScale() || 1.f < obj->gdPixelScale().x) obj->setScale(32.f / m);
		}
	}
	auto* item = MenuItemSpriteExtra::create(bs, [this, id](Node*) { onCreateButton(id); });
	item->setTag(id);
	item->setScale(0.9f);   // (and +0x194 = 0.9)
	CreateMenuItemInfo info{item, id, obj};
	if (obj) classifyCreateObject(info, id);
	if (auto g = gdobj::createObject(id, 0.f, 0.f))
	{
		// (the preview test, 0x1adb90: an EffectGameObject (+0x4e8 == 1), not colourable, no colour sprite +0x380, main
		// default channel not 1004 / 0, +0x6f8 m_shouldPreview)
		const unsigned char* mc = (const unsigned char*)(uintptr_t)g->f<uint64_t>(0x450);
		const int mainID = mc ? *(const int*)mc : 0, mainDef = mc ? *(const int*)(mc + 4) : 0;
		const short cct = g->f<short>(0x418);
		const bool notColorable = cct == 0 ? g->f<bool>(0x514) : cct == 1;
		info.previewTint = g->f<int>(0x4e8) == 1 && !notColorable && g->f<uint64_t>(0x380) == 0 && mainDef != 1004 &&
						   mainDef != 0 && g->f<bool>(0x6f8);
		const int resolved = (mainDef == mainID || mainID == 0) ? mainDef : mainID;
		info.blackMain = !info.previewTint && mc &&
						 (id == 918 || id == 919 || id == 1327 || id == 1328 || id == 1584 || id == 2012 || resolved == 1010);
	}
	_createButtons.push_back(info);
	return item;
}

// EditorUI::getCreateBtn's GameObject::addColorSprite (0x1f1567): the colour sprite frame it makes for an id, if any
static const char* createBtnColorFrame(int id)
{
	switch (id)
	{
#include "EditorCreateBtnColor.gen.inc"
	default: return nullptr;
	}
}

// GD's colouring of a create button's object (getCreateBtn 0x1f1390 + 0x1adb90): setObjectColor (0x29d9e0) the root unless +0x285
// and, with +0x37e and not +0x284, every child but the colour sprite; setChildColor (0x29dd20) only the colour sprite +0x380
void EditorUI::classifyCreateObject(CreateMenuItemInfo& info, int id)
{
	GameObject* obj = info.object;
	info.beast = obj->_beast;
	auto g = gdobj::createObject(id, 0.f, 0.f);
	if (!g || info.beast) return;
	info.keepRoot = g->f<char>(0x285) != 0;
	const bool follow = g->f<char>(0x37e) != 0 && g->f<char>(0x284) == 0;
	const bool setupColor = g->f<uint64_t>(0x380) != 0;
	const char* btn = setupColor ? nullptr : createBtnColorFrame(id);
	SpriteFrame* btnFrame = btn ? SpriteFrameCache::getInstance()->getSpriteFrameByName(btn) : nullptr;
	if (info.keepRoot)   // (its colour as made: OpenDash's black root parts are black)
		obj->setColor(!obj->_childSpritesChannel.empty() && obj->_childSpritesChannel[0] == 2 ? Color32(0, 0, 0, 255) : Color32(255, 255, 255, 255));
	for (size_t i = 0; i < obj->_childSprites.size(); i++)
	{
		ax::Sprite* c = obj->_childSprites[i];
		if (!c) continue;
		const int kind = i + 1 < obj->_childSpritesChannel.size() ? obj->_childSpritesChannel[i + 1] : 0;   // ([0] = root)
		if (btnFrame && c->getSpriteFrame() == btnFrame)
		{
			c->setVisible(false);
			continue;
		}
		uint8_t role = setupColor && kind == 1 ? 1 : kind == 2 ? 2 : follow ? 0 : 2;
		if (role == 2) c->setColor(kind == 2 ? Color32(0, 0, 0, 255) : Color32(255, 255, 255, 255));
		info.parts.emplace_back(c, role);
	}
	if (btnFrame && g->f<char>(0x290) == 0)
		if (auto* cs = Sprite::createWithSpriteFrame(btnFrame))
		{
			cs->setStretchEnabled(false);
			const Size sz = obj->getContentSize();
			cs->setPosition(Vec2(sz.width * 0.5f, sz.height * 0.5f));
			obj->addChild(cs, g->f<char>(0x425) ? 1 : -1);
			info.parts.emplace_back(cs, 1);
			// setupCustomSprites (vtable +0x460) of the co-tiled blades / cogwheel 678 and 1734: the colour sprite setDontDraw
			// and a colour tile per base tile (0x294610, z -1); of 1619 only the setDontDraw
			if (id == 678 || id == 1734 || id == 1619)
			{
				Rect zr = cs->getTextureRect();
				zr.size = Size(0.f, 0.f);
				cs->setTextureRect(zr, cs->isTextureRectRotated(), cs->getContentSize());   // (its children still draw)
			}
			if (id == 678 || id == 1734)
			{
				SpriteFrame* rootFrame = obj->getSpriteFrame();
				const Vec2 to = Vec2(cs->getContentSize().width * 0.5f, cs->getContentSize().height * 0.5f) - cs->getPosition();
				for (size_t i = 0; i < obj->_childSprites.size(); i++)
				{
					ax::Sprite* t = obj->_childSprites[i];
					const int kind = i + 1 < obj->_childSpritesChannel.size() ? obj->_childSpritesChannel[i + 1] : 0;
					if (!t || kind != 0 || t->getSpriteFrame() != rootFrame) continue;
					if (auto* tile = Sprite::createWithSpriteFrame(btnFrame))
					{
						tile->setStretchEnabled(false);
						tile->setScaleX(t->getScaleX() < 0.f ? -1.f : 1.f);   // (OpenDash flips with a negative scale)
						tile->setScaleY(t->getScaleY() < 0.f ? -1.f : 1.f);
						tile->setPosition(t->getPosition() + to);
						cs->addChild(tile, -1);
						info.parts.emplace_back(tile, 1);
					}
				}
			}
		}
}

// the object on a create button in GD's colours (0x1adb90): setObjectColor (vtable +0x540) with the main colour, then
// setChildColor (+0x3b0) with the child colour - see classifyCreateObject
static void tintCreateObject(const CreateMenuItemInfo& b, Color32 main, Color32 child)
{
	GameObject* obj = b.object;
	if (!obj) return;
	if (b.beast)   // (AnimatedGameObject: its parts the main colour, its colour parts the child colour, the glow white)
	{
		static_cast<GDBeastSprite*>(b.beast)->setColors(main, child, Color32(255, 255, 255, 255));
		return;
	}
	if (!b.keepRoot) obj->setColor(main);
	for (const auto& [c, role] : b.parts)
		if (role == 0) c->setColor(main);
		else if (role == 1) c->setColor(child);
}

// EditorUI::setupCreateMenu (0x1ca6c0): one EditButtonBar per tab (gv 0049 buttons per row >= 6, gv 0050 rows >= 2)
// and the tab toggles above it
void EditorUI::setupCreateMenu()
{
	auto gm = GameManager::getInstance();
	int perRow = gm->getIntGameVariable("0049"), rows = gm->getIntGameVariable("0050");
	if (perRow < 6) { perRow = 6; gm->setIntGameVariable("0049", perRow); }
	if (rows < 2) { rows = 2; gm->setIntGameVariable("0050", rows); }
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 barPos(win.width / 2.f, (sB() + _toolbarHeight) - 6.f);
	_tabsMenu = GDMenu::create();
	addChild(_tabsMenu, 100);
	int t = 0;
	for (const GDEditorTab& tab : kEditorTabs)
	{
		const bool custom = std::string(tab.icon) == "custom";
		std::vector<Node*> items;
		if (custom)
			items = createCustomItems();   // (0x1f6210: the custom tab's bar is +0x2a0)
		else
			for (int i = 0; i < tab.count; i++) items.push_back(getCreateBtn(tab.items[i].id, tab.items[i].bg));
		auto* bar = EditButtonBar::create(items, barPos, t, true, perRow, rows);
		addChild(bar, 10);
		_createBars.push_back(bar);
		if (custom) _customBar = bar;

		auto off = Sprite::createWithSpriteFrameName("GJ_tabOff_001.png");
		auto on = Sprite::createWithSpriteFrameName("GJ_tabOn_001.png");
		auto mkIcon = [&]() -> Sprite* {
			// "custom" (0x1f01c1): a bigFont "C" label's first letter sprite, re-made from its texture and texture rect
			if (custom)
			{
				auto l = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "C");
				Sprite* letter = l ? l->getLetter(0) : nullptr;
				return letter ? Sprite::createWithTexture(letter->getTexture(), letter->getTextureRect()) : nullptr;
			}
			return Sprite::createWithSpriteFrameName(tab.icon);
		};
		for (Sprite* bg : {off, on})
		{
			if (!bg) continue;
			Sprite* ic = mkIcon();
			if (!ic) continue;
			const Size bs = bg->getContentSize();
			const float h = bs.height - 4.f, w = bs.width - 8.f;
			const Size is = ic->getContentSize();
			const float k = std::min(is.height > 0.f ? h / is.height : 1.f, is.width > 0.f ? w / is.width : 1.f);
			ic->setScale(k);
			ic->setPosition(Vec2(bs.width / 2.f, bs.height / 2.f - 1.f));
			if (bg == off) { bg->setOpacity(150); ic->setOpacity(150); }
			bg->addChild(ic);
		}
		const int tabIdx = t;
		auto tog = MenuItemToggler::create(off, on, [this, tabIdx](MenuItemToggler*) { selectBuildTab(tabIdx); });
		tog->_dontToggle = true;   // (0x1ca6c0: FUN_1400ac250(toggler, 1): the tab is set by selectBuildTab, a tap does not flip it)
		tog->setTag(t);
		_tabsMenu->addChild(tog);
		_tabToggles.push_back(tog);
		t++;
	}
	_tabsMenu->alignItemsHorizontallyWithPadding(2.f);
	for (auto* tog : _tabToggles) tog->setSizeMult(1.2f);   // (0x1f062a)
	_tabsMenu->setPosition(barPos + Vec2(0.f, 14.f));
	_selectedTab = 0;
	selectBuildTab(0);
}

// onSelectBuildTab -> selectBuildTab (0x1b56c0): the tab's bar shown, its toggle on
void EditorUI::selectBuildTab(int tab)
{
	_selectedTab = std::clamp(tab, 0, (int)_createBars.size() - 1);
	for (size_t i = 0; i < _tabToggles.size(); i++) _tabToggles[i]->toggle((int)i == _selectedTab);
	updateCreateMenu(false);
}

// CreateMenuItem's callback (EditorUI::onCreateButton): the build mode's object; its button lit (GJ_button_05 vs 04)
void EditorUI::onCreateButton(int objectID)
{
	_selectedObjectID = _selectedObjectID == objectID ? 0 : objectID;
	updateCreateMenu(false);
}

// updateCreateMenu (0x1b2140): outside build mode (or while +0x67d) the create bar and the tabs are hidden; else every
// create button reset and the selected id's tinted. (The scale control and selectTab's page jump: not ported yet.)
void EditorUI::updateCreateMenu(bool)
{
	const bool show = !_hideModeMenus && _selectedMode == 2;
	for (size_t t = 0; t < _createBars.size(); t++) _createBars[t]->setVisible(show && (int)t == _selectedTab);
	if (_tabsMenu) _tabsMenu->setVisible(show);
	if (!show) return;
	// 0x1adb90 on every button: background white (0x70329c); the object white - (200, 200, 255) for the preview test, black
	// (0x703294) for the black ids / channel 1010 - and its colour sprite (200, 200, 255)
	for (auto& b : _createButtons)
	{
		if (auto* bs = dynamic_cast<ButtonSprite*>(b.item->getSprite())) bs->setBackgroundColor(Color32(255, 255, 255, 255));
		if (b.objectID < 0) continue;
		tintCreateObject(b, b.previewTint ? Color32(200, 200, 255, 255) : b.blackMain ? Color32(0, 0, 0, 255) : Color32(255, 255, 255, 255),
						 Color32(200, 200, 255, 255));
	}
	// the selected id's button: background (127, 127, 127), the object (127, 127, 127) ((100, 100, 127) for the preview
	// test), its colour sprite (100, 100, 127)
	// (the custom objects' buttons, +0x580: their background only)
	for (auto& b : _customButtons)
		if (auto* bs = dynamic_cast<ButtonSprite*>(b.item->getSprite())) bs->setBackgroundColor(Color32(255, 255, 255, 255));
	// the first button with the id, +0x578 then +0x580
	for (auto* list : {&_createButtons, &_customButtons})
		for (auto& b : *list)
			if (b.objectID == _selectedObjectID)
			{
				if (auto* bs = dynamic_cast<ButtonSprite*>(b.item->getSprite())) bs->setBackgroundColor(Color32(127, 127, 127, 255));
				if (b.objectID >= 0)
					tintCreateObject(b, b.previewTint ? Color32(100, 100, 127, 255) : Color32(127, 127, 127, 255), Color32(100, 100, 127, 255));
				return;
			}
}

// EditorUI::createMoveMenu (0x1f1a70). gv 0191 ("Legacy Move Menu") on: the 20 move buttons and the transform buttons
// in an EditButtonBar (+0x370); off (the default): only the transform buttons, laid out by setupDpad
void EditorUI::createMoveMenu()
{
	auto gm = GameManager::getInstance();
	const Size win = Director::getInstance()->getVisibleSize();
	_transformButtons.clear();
	std::vector<Node*> items;
	const bool legacy = gm->getGameVariable("0191");
	float size = 0.f;
	if (legacy)
	{
		auto move = [&](const char* frame, int tag) {
			auto* b = getSpriteButton(frame, [this](Node* n) { moveObjectCall(n->getTag()); }, nullptr, 0.9f, 1, Vec2(0.f, 0.f), 0.f);
			b->setTag(tag);
			items.push_back(b);
			return b;
		};
		move("edit_upBtn_001.png", 3);
		move("edit_downBtn_001.png", 4);
		move("edit_leftBtn_001.png", 1);
		move("edit_rightBtn_001.png", 2);
		move("edit_upBtn2_001.png", 7);
		move("edit_downBtn2_001.png", 8);
		move("edit_leftBtn2_001.png", 5);
		move("edit_rightBtn2_001.png", 6);
		move("edit_upBtn3_001.png", 11);
		move("edit_downBtn3_001.png", 12);
		move("edit_leftBtn3_001.png", 9);
		move("edit_rightBtn3_001.png", 10);
		auto* t15 = move("edit_upBtn_001.png", 15);
		auto* t16 = move("edit_downBtn_001.png", 16);
		auto* t13 = move("edit_leftBtn_001.png", 13);
		auto* t14 = move("edit_rightBtn_001.png", 14);
		for (auto* t : {t14, t15, t16, t13})
			static_cast<ButtonSprite*>(t->getSprite())->getTopSprite()->setScale(0.8f);
		move("edit_upBtn5_001.png", 19);
		move("edit_downBtn5_001.png", 20);
		move("edit_leftBtn5_001.png", 17);
		move("edit_rightBtn5_001.png", 18);
	}
	else
	{
		const float w = (sR() - 96.f - 0.f) - (sL() + 96.f + 0.f);
		float r = w / std::min(1.f, w / 299.f) - 299.f;
		r = r - std::min(1.f, r / 29.f) * 29.f;
		size = std::min(32.f, r / 7.f + 23.f) / 0.575f;
	}
	auto tf = [&](const char* frame, int tag) {
		auto* b = getSpriteButton(Sprite::createWithSpriteFrameName(frame), [this](Node* n) {
			const int t = n->getTag();
			if (t == 43) activateRotationControl();          // 0x2025e0
			else if (t == 45 || t == 46) activateScaleControl(n);   // 0x202bc0
			else if (t == 47) activateTransformControl();     // 0x2032b0
			else transformObjectCall(t);
		},
								  nullptr, 0.9f, 1, Vec2(0.f, 0.f), size);
		b->setTag(tag);
		items.push_back(b);
		if (tag >= 41) _transformButtons[tag] = b;
	};
	tf("edit_flipXBtn_001.png", 37);
	tf("edit_flipYBtn_001.png", 38);
	tf("edit_cwBtn_001.png", 39);
	tf("edit_ccwBtn_001.png", 40);
	tf("edit_rotate45rBtn_001.png", 41);
	tf("edit_rotate45lBtn_001.png", 42);
	tf("edit_freeRotateBtn_001.png", 43);
	tf("edit_rotateSnapBtn_001.png", 44);
	tf("edit_scaleBtn_001.png", 45);
	tf("edit_scaleXYBtn_001.png", 46);
	tf("edit_warpBtn_001.png", 47);
	if (legacy)
	{
		_editBar = EditButtonBar::create(items, Vec2(win.width * 0.5f, (sB() + _toolbarHeight) - 6.f), 0, false,
										 gm->getIntGameVariable("0049"), gm->getIntGameVariable("0050"));
		addChild(_editBar, 10);
	}
	else
		setupDpad(items);
}

namespace
{
	// GD's DpadMenu (2.2091 CCMenu subclass, itemForTouch 0x1f3250): one of the four arrows by the touch's direction from
	// the centre; none in the dead zone, outside the size or on a diagonal (smaller normalised axis > 0.85 x the larger)
	class DpadMenu : public GDMenu
	{
	public:
		static DpadMenu* create(Vec2 center, Size size, Size deadZone)
		{
			auto ret = new (std::nothrow) DpadMenu();
			if (ret && ret->init())
			{
				ret->autorelease();
				ret->_center = center;
				ret->_size = size;
				ret->_deadZone = deadZone;
				return ret;
			}
			AX_SAFE_DELETE(ret);
			return nullptr;
		}
		MenuItem* _arrows[4] = {};   // +0x1c0

	protected:
		MenuItem* hitTestItem(PointerEvent* event, const Camera*, Vec3* outHitPoint) override
		{
			const Vec2 world = GDMenu::pointerToWorld(event);
			const Vec2 d = convertToNodeSpace(world) - _center;
			const float ax = std::fabs(d.x), ay = std::fabs(d.y);
			if (_deadZone.width > ax && _deadZone.height > ay) return nullptr;
			const float nx = ax / _size.width, ny = ay / _size.height;
			if (nx > 1.f || ny > 1.f) return nullptr;
			if (std::min(nx, ny) > std::max(nx, ny) * 0.85f) return nullptr;
			const int idx = nx > ny ? (0.f <= d.x ? 1 : 0) : (d.y <= 0.f ? 3 : 2);
			MenuItem* item = _arrows[idx];
			if (!item || !item->isVisible() || !item->isEnabled()) return nullptr;
			if (outHitPoint) *outHitPoint = Vec3(world.x, world.y, 0.f);
			return item;
		}

	private:
		Vec2 _center;   // +0x1e0
		Size _size;     // +0x1e8
		Size _deadZone; // +0x1f0
	};

	// 0x7032b0: the d-pad's nine step buttons, 0x20 bytes each: first command of its four (left, right, up, down = tags + 0..3),
	// label (null = custom step, "%.3f"), top sprite, scale (x1.32 on the button), colour type (1 = (255,226,74), 2 = (255,130,220))
	struct DpadStep { int command; const char* label; const char* frame; float scale; int colorType; };
	const DpadStep kDpadSteps[9] = {
		{9, "5", "edit_upBtn3_001.png", 1.f, 0},
		{5, "1", "edit_upBtn2_001.png", 1.f, 0},
		{33, nullptr, "edit_upBtn_001.png", 1.f, 2},
		{17, "1/2", "edit_upBtn5_001.png", 1.f, 0},
		{21, "1/4", "edit_upBtn5_001.png", 0.8f, 0},
		{29, "1/8", "edit_upBtn5_001.png", 0.7f, 0},
		{1, "2", "edit_upBtn_001.png", 1.f, 1},
		{13, "0.5", "edit_upBtn_001.png", 0.75f, 1},
		{25, "0.1", "edit_upBtn_001.png", 0.5f, 1},
	};
	Color32 dpadStepColor(int type)
	{
		if (type == 1) return Color32(255, 226, 74, 255);
		if (type == 2) return Color32(255, 130, 220, 255);
		return Color32(255, 255, 255, 255);
	}
}

// EditorUI 0x1f33b0 (createMoveMenu without gv 0191): a node (+0x680, z 10) with the d-pad, the 3 x 3 step buttons and
// the transform buttons from screenLeft + 96 (mirrored by gv 0247), scaled by min(1, w / 299); then setDpadStep(+0x688)
void EditorUI::setupDpad(const std::vector<Node*>& transformItems)
{
	_dpadNode = Node::create();
	addChild(_dpadNode, 10);
	_dpadArrows.clear();
	_dpadSteps.clear();
	float x9 = sL() + 96.f + 0.f;
	const float y10 = sB() + _toolbarHeight * 0.5f;
	const float w = (sR() - 96.f - 0.f) - (sL() + 96.f + 0.f);
	const float a = std::min(1.f, w / 299.f);
	float r = w / a - 299.f;
	const float b = std::min(1.f, r / 29.f);
	const float c = b + 3.f;
	r = r - b * 29.f;
	float s = std::min(32.f, r / 7.f + 23.f);
	r = (r - (s - 23.f) * 7.f) * 0.25f;
	const float gapA = b * 4.f + 4.f + r;
	float gapB = b * 8.f + 8.f + r;
	_dpadNode->setScale(a);
	_dpadNode->setPosition(Vec2((1.f - a) * x9, (1.f - a) * y10));
	const float cell = s + c;
	float x15 = c + c + s * 3.f;
	const float transformWidth = s * 4.f + c * 3.f;
	_dpadSwapped = GameManager::getInstance()->getGameVariable("0247");
	x9 = x9 + gapA;
	float x7, x1;
	if (_dpadSwapped)
	{
		x7 = x9 + transformWidth + gapB;
		x1 = x7 + x15 + gapB;
		x15 = x9;
		x9 = x1;
	}
	else
	{
		x7 = x9 + 99.f + gapB;
		x1 = x7 + x15 + gapB;
		x15 = x1;
	}
	x9 = x9 + 49.5f;
	gapB = gapB * 0.5f;
	const float lineX[2] = {x7 - gapB, x1 - gapB};
	for (float lx : lineX)
	{
		auto v = Sprite::createWithSpriteFrameName("edit_vLine_001.png");
		v->setOpacity(50);
		v->setPosition(Vec2(lx, y10));
		_dpadNode->addChild(v);
	}

	auto* menu = DpadMenu::create(Vec2(x9, y10), Size(49.5f + 3.f, 40.f + 3.f), Size(10.f, 7.f));
	menu->setPosition(Vec2(0.f, 0.f));
	_dpadNode->addChild(menu);
	const Vec2 dirs[4] = {Vec2(-1.f, 0.f), Vec2(1.f, 0.f), Vec2(0.f, 1.f), Vec2(0.f, -1.f)};
	const float rot[4] = {0.f, 0.f, 90.f, -90.f};   // (0x836cd0)
	for (int i = 0; i < 4; i++)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_editorArrow_001.png");
		spr->setScale(0.85365856f);
		auto* item = MenuItemSpriteExtra::create(spr, [this](Node* n) { moveObjectCall(n->getTag()); });
		item->useGDItemScale();
		spr->setRotation(rot[i]);
		spr->setFlippedX(i == 1);
		spr->setFlippedY(i == 2);
		menu->addChild(item);
		const float len = (i < 2 ? 49.5f : 40.f) - 14.085366f;
		item->setPosition(Vec2(x9, y10) + dirs[i] * len);
		menu->_arrows[i] = item;
		_dpadArrows.push_back(item);
	}

	_dpadLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_dpadLabel->setPosition(Vec2(x9, y10 + 1.f));   // (0x1f3b24: the pad's centre + (0, 1))
	_dpadNode->addChild(_dpadLabel, 1);

	auto stepMenu = GDMenu::create();
	stepMenu->setPosition(Vec2(0.f, 0.f));
	_dpadNode->addChild(stepMenu);
	const float btnSize = s / 0.575f;
	s = s * 0.5f;
	const float stepX0 = s + x7;
	for (int i = 0; i < 9; i++)
	{
		const DpadStep& st = kDpadSteps[i];
		auto spr = Sprite::createWithSpriteFrameName(st.frame);
		auto* b = getSpriteButton(spr, [this](Node* n) { onDpadStep(n); }, stepMenu, 0.575f, 4, Vec2(0.f, 0.f), btnSize);
		b->setTag(i);
		spr->setScale(st.scale * 1.32f);
		spr->setColor(dpadStepColor(st.colorType));
		const int row = i / 3, col = i - row * 3;
		b->setPosition(Vec2((float)col * cell + stepX0, (float)(1 - row) * 28.f + y10));
		_dpadSteps.push_back(b);
	}
	const float tfX0 = s + x15;
	for (size_t i = 0; i < transformItems.size(); i++)
	{
		auto* item = static_cast<MenuItemSpriteExtra*>(transformItems[i]);
		item->setScale(0.575f);
		item->m_fUnselectedScale = 0.575f;   // (+0x194)
		stepMenu->addChild(item);
		const int row = (int)i / 4, col = (int)i % 4;
		item->setPosition(Vec2((float)col * cell + tfX0, (float)(1 - row) * 28.f + y10));
	}
	setDpadStep(_dpadStep);
}

// 0x1f3e60: step 0..8 (+0x688) - the arrows' tags = its first command + 0..3, its button GJ_button_02 and the rest
// GJ_button_04, then the label (0x1f4000)
void EditorUI::setDpadStep(int step)
{
	if (!_dpadNode || (unsigned)step > 8u) return;
	_dpadStep = step;
	for (size_t i = 0; i < _dpadArrows.size(); i++) _dpadArrows[i]->setTag(kDpadSteps[_dpadStep].command + (int)i);
	for (size_t i = 0; i < _dpadSteps.size(); i++)
		static_cast<ButtonSprite*>(_dpadSteps[i]->getSprite())
			->updateBGImage(GameToolbox::getTextureString((int)i == step ? "GJ_button_02.png" : "GJ_button_04.png"));
	updateDpadLabel();
}

// 0x1f4000: the step's label, or for the custom step +0x6a8 as "%.3f" without trailing zeros (and then without a trailing
// '.'); coloured like its button; limitLabelWidth(26, 0.45, 0.1)
void EditorUI::updateDpadLabel()
{
	if (!_dpadLabel) return;
	const DpadStep& st = kDpadSteps[_dpadStep];
	std::string text;
	if (st.label)
		text = st.label;
	else
	{
		text = fmt::format("{:.3f}", _customMoveStep);
		if (!text.empty())
		{
			size_t end = text.size() - 1;
			while (end > 0 && text[end] == '0') end--;
			text.resize(end + 1);
			if (!text.empty() && text.back() == '.') text.pop_back();
		}
	}
	_dpadLabel->setString(text);
	_dpadLabel->setColor(dpadStepColor(st.colorType));
	GameToolbox::limitLabelWidth(_dpadLabel, 26.f, 0.45f, 0.1f);
}

// 0x1f3f90: a step button. The custom step's button pressed again (tag 2 while step 2) opens 0x1ac780(this, 5) (not
// ported yet); otherwise (the cursor: CursorManager 0xbd, not ported) setDpadStep(tag)
void EditorUI::onDpadStep(Node* sender)
{
	const int tag = sender->getTag();
	if (tag == 2 && _dpadStep == 2) return;
	setDpadStep(tag);
}

// --- touches -----------------------------------------------------------------------------------------------------------

// EditorUI 0x1bf900: the grid cell's centre (cells of the DrawGridLayer's grid +0x27c, offset 90 % grid in y), clamped
// (0x202550)
Vec2 EditorUI::gridPosition(Vec2 p)
{
	const float g = _gridSize;   // (DrawGridLayer +0x27c: EditorUI::updateGridNodeSize keeps it = +0x2b8)
	const float f = std::fmod(90.f, g);
	const float y = std::floor((p.y - f) / g) + 0.5f;
	const float x = std::floor(p.x / g);
	return clampToLevel(Vec2((x + 0.5f) * g, y * g + f));
}

// EditorUI 0x202550: x in -3000 .. 240000, y in -3000 .. 80 (kA37: 1000) cells + 90
Vec2 EditorUI::clampToLevel(Vec2 p)
{
	float y = -3000.f <= p.y ? p.y : -3000.f;
	float x = -3000.f <= p.x ? p.x : -3000.f;
	if (!(x <= 240000.f)) x = 240000.f;
	const bool tall = _editorLayer->_gdSettings && _editorLayer->_gdSettings->f<bool>(0x1cd);
	const float top = (float)(tall ? 1000 : 80) * 30.f + 90.f;
	if (!(y <= top)) y = top;
	return Vec2(x, y);
}

// EditorUI 0x202050: for the 0x1a1a50 ids, each non-zero component of `offset` gets the sign that puts the object
// (position +- |offset|) nearer `grid` (or the object's own cell when grid is the static point 0x90a7a8)
Vec2 EditorUI::alignedOffset(Vec2 offset, EdObj* obj, Vec2 grid)
{
	if (!mirroredOffsetObject(obj->id())) return offset;
	Vec2 g = gridPosition(obj->getPosition());
	if (!(grid.x == 0.f && grid.y == 0.f)) g = grid;
	const Vec2 p = obj->getPosition();
	float ax = std::fabs(offset.x);
	if (0.f < ax)
	{
		if (std::fabs((ax + p.x) - g.x) < std::fabs((p.x - ax) - g.x)) ax = -ax;
		offset.x = ax;
	}
	float ay = std::fabs(offset.y);
	if (0.f < ay)
	{
		if (std::fabs((ay + p.y) - g.y) < std::fabs((p.y - ay) - g.y)) ay = -ay;
		offset.y = ay;
	}
	return offset;
}

// EditorUI::findSnapObject (0x1bf400): the selected objects whose rect holds the point
void EditorUI::findSnapObject(Vec2 world, float limit)
{
	std::vector<EdObj*> hits;
	const bool any = !_selectedObjects.empty();
	if (any)
		for (EdObj* o : _selectedObjects)
		{
			_editorLayer->getObjectRect(o);
			if (_editorLayer->getObjectRect(o).containsPoint(world)) hits.push_back(o);
		}
	findSnapObject(any ? &hits : nullptr, limit);
}

// EditorUI::findSnapObject (0x1bf500): of the objects, the one nearest its grid cell (|dx| + |dy| of (pos - offset)
// aligned vs its cell; within `limit` when > 0) is the snap object; a 90-turned one's distance is kept (999 start; 0 stops)
void EditorUI::findSnapObject(const std::vector<EdObj*>* objs, float limit)
{
	if (!objs || objs->empty())
	{
		if (!_selectedObject) return;
		const float r = _selectedObject->getRotation();
		if ((int)r != ((int)r / 90) * 90) return;
		EdObj* o = _selectedObject;
		const Vec2 base = o->getPosition() - relativeOffset(o, objectOffset(o->id()));
		const Vec2 a = alignedOffset(base, o, Vec2(0.f, 0.f));
		const Vec2 g = gridPosition(a);
		if (limit <= 0.f || (std::fabs(g.x - a.x) <= limit && std::fabs(g.y - a.y) <= limit)) _snapObject = _selectedObject;
		return;
	}
	float best = 999.f;
	for (EdObj* o : *objs)
	{
		gdobj::updateStartPos(*o->gd);
		const Vec2 base = o->getPosition() - relativeOffset(o, objectOffset(o->id()));
		const Vec2 a = alignedOffset(base, o, Vec2(0.f, 0.f));
		const Vec2 g = gridPosition(a);
		const float dx = std::fabs(g.x - a.x), dy = std::fabs(g.y - a.y);
		if (0.f >= limit || (dx <= limit && dy <= limit))
		{
			const float d = dy + dx;
			if (d < best)
			{
				_snapObject = o;
				const float r = o->getRotation();
				if ((int)r == ((int)r / 90) * 90) best = d;
			}
		}
		if (best == 0.f) return;
	}
}

// EditorUI 0x1bfa60: drag the selection - edit mode, not space / shift held, free move on (or ctrl / cmd)
bool EditorUI::shouldDragObject()
{
	if (_editorLayer->pausedNoEdit()) return false;
	if (_spaceDown || _shiftDown) return false;
	if (!_freeMoveEnabled && !_ctrlDown && !_cmdDown) return false;
	return _selectedMode == 3;
}

// EditorUI 0x1bfaf0: the drag's snap object (the touched selected object, or what a click there selects); alt duplicates
// the selection first (and the drag gets no undo of its own); the Transform undo kept for the release
void EditorUI::beginObjectDrag()
{
	_selectedNow = false;
	_snapObject = nullptr;
	const Vec2 w = screenToWorld(_touchStart);
	if (_altDown && (_selectedObject || !_selectedObjects.empty()))
	{
		onDuplicate();
		_dragNoUndo = true;
	}
	_stickyFound = false;
	if (_selectedObjects.empty())
	{
		if (!_selectedObject)
		{
			_dragClicked = true;
			clickOnPosition(_touchStart);
			if (_selectedNow) _snapObject = _selectedObject;
		}
		else
		{
			for (EdObj* o : _editorLayer->objectsAtPosition(w))
				if (o->uniqueID() == _selectedObject->uniqueID())
				{
					_snapObject = o;
					break;
				}
			if (!_snapObject && (!_selectedObject || !_swipeEnabled))
			{
				_dragClicked = true;
				clickOnPosition(_touchStart);
				if (_selectedNow) _snapObject = _selectedObject;
			}
		}
	}
	else
		findSnapObject(w, 0.f);
	if (_stickyFound && !_snapObject && !_selectedObjects.empty()) findSnapObject(w, 0.f);
	if (_snapObject)
	{
		_dragObject = true;
		_dragStartPos = _snapObject->getPosition();
	}
	_lastDrag = w;
	if (!_dragNoUndo) _dragUndo = createUndoObject(true);
}

// EditorUI 0x1bfdb0: a swiping touch (swipe on, shift or a long press; not space): edit mode moves the rect's end, build
// / delete mode act on the point
bool EditorUI::swipeTouch(Vec2 screen)
{
	if (_editorLayer->pausedNoEdit()) return false;
	if (_spaceDown) return false;
	if (!_swipeEnabled && !_shiftDown && !_longPressFired) return false;
	if (_selectedMode == 3)
		_swipeStart = screen;
	else
	{
		_swipeGridPos = gridPosition(screen);
		clickOnPosition(screen);
	}
	stopActionByTag(0x7b);
	return true;
}

// EditorUI 0x1bfe90
void EditorUI::delayedTouchCheck()
{
	_touchHeld = false;
	if (_touchID == -1) return;
	if (shouldDragObject()) beginObjectDrag();
	if (!_dragObject && !(_touchPos == _touchStart))
		if (swipeTouch(_touchStart)) swipeTouch(_touchPos);
}

// CreateMenuItem::create's slot in GD's names - really EditorUI 0x1bf810, the long press (gv 0057, 0.3 s, tag 0x7b):
// +0x668; edit mode starts a swipe rect there (and drops the drag unless it moved); a white circle wave (1 -> 30, 0.2 s)
void EditorUI::onLongPress()
{
	_longPressFired = true;
	if (_editorLayer->pausedNoEdit()) return;
	if (_selectedMode == 3)
	{
		_swipeActive = true;
		_swipeStart = _touchStart;
		if (!_dragMoved)
		{
			_snapObject = nullptr;
			_dragObject = false;
		}
	}
	if (auto* w = CircleWave::create(0.2f, Color32(255, 255, 255, 255), 1.f, 30.f, false, true, 2.f, false))
	{
		w->setPosition(_touchStart);
		addChild(w);
	}
}

// EditorUI::ccTouchBegan (0x1bff50)
bool EditorUI::ccTouchBegan(PointerEvent* e)
{
	// a running playtest: a touch no menu took goes to the game's UILayer (GD: EditorUI::ccTouchBegan hands it on)
	if (_editorLayer->playbackMode() == 1)
	{
		UILayer* hud = _editorLayer->playtestUILayer();
		return hud ? hud->onPointerDown(e) : false;
	}
	// 0x1bff50's start: the visible controls take the touch first
	if (_rotationTouchID == -1 && _rotationControl->isVisible() && _rotationControl->ccTouchBegan(e))
	{
		_rotationTouchID = (int)e->getPointerId();
		return true;
	}
	if (_scaleTouchID == -1 && _scaleControl->isVisible() && _scaleControl->ccTouchBegan(e))
	{
		_scaleTouchID = (int)e->getPointerId();
		return true;
	}
	if (_transformTouchID == -1 && _transformControl->isVisible() && _transformControl->ccTouchBegan(e))
	{
		_transformTouchID = (int)e->getPointerId();
		return true;
	}
	const bool paused = _editorLayer->pausedNoEdit();
	const Vec2 p = e->getLocation();
	const int id = (int)e->getPointerId();
	if (_touchID != -1 && _touchID2 == -1 && !_pinching)
	{
		// a second finger: the pinch (not with gv 0245 "disable pinch", nor during a drag / swipe)
		if (boolVar("0245") || (!_touchHeld && (_dragObject || _swipeActive || _swipeTouch))) return false;
		_touchID2 = id;
		_touch2Pos = p;
		_pinchDist = _touchPos.distance(_touch2Pos);
		_pinchThreshold = 24.5f;
		_pinchZoom = _editorLayer->gameLayerScale();
		_pinching = true;
		_pinchZooming = false;
		stopActionByTag(0x7b);
		stopActionByTag(0x80);
		_swipeActive = false;
		_swipeTouch = false;
		_touchHeld = false;
		return true;
	}
	_touchStart = p;
	if (!(_toolbarHeight <= _touchStart.y)) return false;
	if (_touchID != -1) return false;
	_dragUndo.reset();
	if (shouldDragObject()) beginObjectDrag();
	if (!paused && !_spaceDown && (_swipeEnabled || _shiftDown) && _selectedMode == 3)
	{
		_swipeActive = true;
		_swipeStart = _touchStart;
	}
	_swipeTouch = !paused && (_swipeEnabled || _shiftDown);
	_dragMoved = false;
	_touchID = id;
	_touchMovedFlag = false;
	_touchPos = _touchStart;
	stopActionByTag(0x7b);
	if (!_swipeTouch && boolVar("0057"))
	{
		auto seq = Sequence::create(DelayTime::create(0.3f), CallFunc::create([this]() { onLongPress(); }), nullptr);
		seq->setTag(0x7b);
		runAction(seq);
	}
	_touchTime = (double)std::chrono::duration_cast<std::chrono::milliseconds>(
					 std::chrono::system_clock::now().time_since_epoch()).count() / 1000.0;   // (_ftime64)
	_longPressFired = false;
	stopActionByTag(0x80);
	_touchHeld = false;
	updateSwipeRect();
	return true;
}

// EditorUI::ccTouchMoved (0x1c0500)
void EditorUI::ccTouchMoved(PointerEvent* e)
{
	if (_editorLayer->playbackMode() == 1)
	{
		if (UILayer* hud = _editorLayer->playtestUILayer()) hud->onPointerMove(e);
		return;
	}
	const Vec2 p = e->getLocation();
	const int id = (int)e->getPointerId();
	if (_rotationTouchID == id)
	{
		stopActionByTag(0x7b);
		_rotationControl->ccTouchMoved(e);
		return;
	}
	if (_scaleTouchID == id)
	{
		stopActionByTag(0x7b);
		_scaleControl->ccTouchMoved(e);
		return;
	}
	if (_transformTouchID == id)
	{
		stopActionByTag(0x7b);
		_transformControl->ccTouchMoved(e);
		return;
	}
	if (!_pinching)
	{
		if (_touchID != id) return;
		_touchPos = p;
		if (_touchHeld) return;
		if (_dragObject)
		{
			if (!_dragStarted)
			{
				if (4.f <= std::fabs(p.distance(_touchStart))) _dragStarted = true;
				if (!_dragStarted)
				{
					stopActionByTag(0x7b);
					return;
				}
			}
			const Vec2 w = screenToWorld(p);
			if (!(w == _lastDrag))
			{
				if (!_dragMoved)
				{
					// with snap on, a 90-turned snap object is drawn orange while dragged: setObjectColor((255, 155, 50))
					if (_snapObject && boolVar("0008"))
					{
						const float r = _snapObject->getRotation();
						if ((int)r == ((int)r / 90) * 90 && _snapObject->main())
						{
							_snapObject->selectColor = Color32(255, 155, 50, 255);
							_editorLayer->updateObjectEditorColor(_snapObject);
						}
					}
					// (CursorManager 0x68)
				}
				_dragMoved = true;
				const Vec2 d = w - _lastDrag;
				if (_selectedObjects.empty())
					moveObject(_selectedObject, d);
				else
					for (EdObj* o : std::vector<EdObj*>(_selectedObjects)) moveObject(o, d);
				_lastDrag = w;
				_controlsOffset = _controlsOffset + d;
				moveControls(d);
			}
			stopActionByTag(0x7b);
			return;
		}
		if (swipeTouch(p))
		{
			updateSwipeRect();
			return;
		}
		if (!_panning)
		{
			if (std::fabs(p.distance(_touchStart)) < 20.f) return;
			_lastDrag = p;
			_panning = true;
			stopActionByTag(0x7b);
			return;
		}
		const Vec2 d = p - _lastDrag;
		_editorLayer->setGameLayerPosition(_editorLayer->gameLayerPosition() + d);
		constrainGameLayerPosition(-100.f, -100.f);
		_lastDrag = p;
		updateSlider();
		return;
	}
	// the pinch: the view follows the fingers' midpoint; past 24.5 px of spread change it zooms (0.1 .. 10, 1 within 0.02)
	const Vec2 oldMid = (_touchPos + _touch2Pos) / 2.f;
	if (id == _touchID) _touchPos = p;
	else if (id == _touchID2) _touch2Pos = p;
	const Vec2 mid = (_touchPos + _touch2Pos) / 2.f;
	_editorLayer->setGameLayerPosition(_editorLayer->gameLayerPosition() + (mid - oldMid));
	const float d = _touchPos.distance(_touch2Pos);
	if (!_pinchZooming)
	{
		if (!(d > 1.f) || std::fabs(d - _pinchDist) < _pinchThreshold)
		{
			constrainGameLayerPosition(-100.f, -100.f);
			updateSlider();
			return;
		}
		_pinchZooming = true;
		_pinchDist = d;
	}
	float z = std::min(d / _pinchDist * _pinchZoom, 10.f);
	if (!(z > 0.1f)) z = 0.1f;
	if (std::fabs(z - 1.f) <= 0.02f) z = 1.f;
	updateZoom(z, mid);
}

// EditorUI::ccTouchEnded (0x1c0cf0)
void EditorUI::ccTouchEnded(PointerEvent* e)
{
	if (_editorLayer->playbackMode() == 1)
	{
		if (UILayer* hud = _editorLayer->playtestUILayer()) hud->onPointerUp(e);
		return;
	}
	const int id = (int)e->getPointerId();
	if (_rotationTouchID == id)
	{
		_rotationTouchID = -1;
		_rotationControl->ccTouchEnded(e);
		return;
	}
	if (_scaleTouchID == id)
	{
		_scaleTouchID = -1;
		_scaleControl->ccTouchEnded(e);
		return;
	}
	if (_transformTouchID == id)
	{
		_transformTouchID = -1;
		_transformControl->ccTouchEnded(e);
		return;
	}
	if (_touchHeld && _touchID == id)
	{
		stopActionByTag(0x80);
		delayedTouchCheck();
	}
	_selectionChanged = false;
	stopActionByTag(0x7b);
	if (_pinching)
	{
		_touchID2 = -1;
		_touchID = -1;
		_pinching = false;
		_panning = false;
		return;
	}
	if (_touchID != id) return;
	const bool tapMode = boolVar("0059");
	const Vec2 p = e->getLocation();
	// gv 0059: a tap (< 2 px from where it began) / a tap where the last touch ended (a second tap there deselects)
	const bool tapAtStart = tapMode && _touchStart.distance(p) < 2.f;
	const bool tapAtLast = tapMode && _lastTouchEnd.distance(p) < 2.f;
	_touchID = -1;
	int snapped = 0;
	if (_dragObject && _dragMoved && _snapObject)
	{
		const Vec2 w = screenToWorld(p);
		const float r = _snapObject->getRotation();
		if (boolVar("0008") && (int)r == ((int)r / 90) * 90 && !(p == _touchStart))
		{
			// the snap object onto the grid cell under the release point (its offset aligned), the rest by as much
			snapped = 1;
			Vec2 g = gridPosition(w);
			const Vec2 off = relativeOffset(_snapObject, objectOffset(_snapObject->id()));
			g = g + alignedOffset(off, _snapObject, g);
			const Vec2 old = _snapObject->getPosition();
			_editorLayer->setObjectPosition(_snapObject, g);   // (GameObject::setPosition alone)
			const Vec2 delta = g - old;
			for (EdObj* o : std::vector<EdObj*>(_selectedObjects))
				if (o->uniqueID() != _snapObject->uniqueID()) moveObject(o, delta);
			_controlsOffset = _controlsOffset + delta;
			moveControls(delta);
		}
		if (_snapObject->getPosition() == _dragStartPos) _dragNoUndo = true;
		if (!_dragNoUndo && _dragUndo)
		{
			_editorLayer->pushUndo(_dragUndo);
			_dragUndo.reset();
		}
	}
	else if (!_swipeActive || tapAtStart)
	{
		if (!_panning)
		{
			const float d = _touchStart.distance(p);
			if (!_editorLayer->pausedNoEdit() && (!_swipeTouch || d < 20.f))
			{
				if (_selectedMode == 3)
				{
					if (!_snapObject || !_dragClicked)
					{
						// the least recently picked unselected object there (+0x478), cycling with the touch counter
						const Vec2 w = screenToWorld(p);
						EdObj* pick = nullptr;
						for (EdObj* o : _editorLayer->objectsAtPosition(w))
							if (!o->isSelected() && (!pick || o->gd->f<int>(0x478) < pick->gd->f<int>(0x478)) && canSelectObject(o))
								pick = o;
						if (pick)
						{
							pick->gd->f<int>(0x478) = _touchCounter;
							createUndoSelectObject(false);
							if (!_swipeActive)
								selectObject(pick, false);   // (CursorManager 0x79)
							else
							{
								if (tapAtLast)
								{
									// a second tap at the same place: the last pick deselected first
									if (!_selectedObject)
									{
										if (!_selectedObjects.empty())
										{
											EdObj* last = _selectedObjects.back();
											last->gd->f<bool>(0x475) = false;
											_editorLayer->updateObjectEditorColor(last);
											_selectedObjects.pop_back();
										}
									}
									else
									{
										stopActionByTag(0x7c);
										_selectedObject->gd->f<bool>(0x475) = false;
										_editorLayer->updateObjectEditorColor(_selectedObject);
										_selectedObject = nullptr;
										toggleEditObjectButton();
										_selectionChanged = true;
										_lastTouchEnd = Vec2(0.f, 0.f);
									}
								}
								selectObjects({pick}, false);
							}
						}
					}
				}
				else if (!_longPressFired)
					clickOnPosition(_touchStart);
			}
		}
		else
			_panning = false;
	}
	else
	{
		// the swipe rect: from the touch's start to the swipe end (+0x5f8) in the game layer
		const Vec2 a = screenToWorld(_touchStart), b = screenToWorld(_swipeStart);
		const Rect rect(std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(a.x - b.x), std::fabs(a.y - b.y));
		if (2.f <= _touchStart.distance(p))
		{
			auto objs = _editorLayer->objectsInRect(rect, false);
			if (!objs.empty()) selectObjectsWithUndo(objs);   // (CursorManager 0x7a)
		}
		else
		{
			EdObj* pick = nullptr;
			for (EdObj* o : _editorLayer->objectsAtPosition(b))
				if (!o->isSelected() && (!pick || o->gd->f<int>(0x478) < pick->gd->f<int>(0x478)) && canSelectObject(o)) pick = o;
			if (pick)
			{
				pick->gd->f<int>(0x478) = _touchCounter;
				createUndoSelectObject(false);
				selectObjects({pick}, false);
			}
		}
	}
	if (_snapObject)
	{
		if (_dragObject && _dragMoved)
		{
			// the snap object's colour back: its select colour if still selected, else its own
			if (!_snapObject->isSelected())
			{
				_snapObject->gd->f<bool>(0x475) = false;
				_editorLayer->updateObjectEditorColor(_snapObject);
			}
			else
			{
				_snapObject->selectColor = Color32(0, 255, 0, 255);   // selectObject((0, 255, 0))
				_editorLayer->updateObjectEditorColor(_snapObject);
			}
			(void)snapped;   // (CursorManager 0x69 + snapped)
		}
		_snapObject = nullptr;
	}
	_swipeActive = false;
	_swipeTouch = false;
	_dragObject = false;
	_dragNoUndo = false;
	_swipeGridPos = Vec2(0.f, 0.f);
	_dragMoved = false;
	_dragClicked = false;
	_lastTouchStart = _touchStart;
	_dragStarted = false;
	const bool changed = _selectionChanged;
	updateButtons();
	_touchCounter++;
	_swipePositions.clear();
	if (changed)
	{
		selectionChanged();
		_selectionChanged = false;
		updateTransformControl();
	}
	_lastTouchEnd = p;
	updateSwipeRect();
}

// the swipe rect (EditorUI::draw: from the touch's start to +0x5f8 while +0x38d)
void EditorUI::updateSwipeRect()
{
	auto* dn = dynamic_cast<DrawNode*>(_swipeRect);
	if (!dn) return;
	dn->clear();
	if (_swipeActive) dn->drawRect(_touchStart, _swipeStart, Color(0.f, 1.f, 0.f, 1.f));
}

// EditorUI::keyDown (2.2081 0x125320, the PC keys): 1 / 2 / 3 / 4 modes, Delete, Ctrl+Z / Ctrl+Y (Ctrl+Shift+Z) undo /
// redo, Ctrl+D duplicate, Ctrl+C / Ctrl+V, WASD move (shift: small), Q / E rotate 90, Space held = pan, Escape = pause

// --- custom objects (the custom tab) -----------------------------------------------------------------------------------
// 0x1f5a90: more than 1000 selected objects -> "Max Limit"; 200 custom objects already -> "Max Custom Objects"; else the
// selection (not a lone 749) copied (sorted in place) and kept as a new custom object, the build selection cleared, the tab
// reloaded
void EditorUI::onNewCustomItem()
{
	auto* gm = GameManager::getInstance();
	if (_selectedObjects.size() > 1000)
	{
		if (auto* a = AlertLayer::create("Max Limit", fmt::format("A custom object cannot contain more than <cg>{}</c> objects.", 1000), "OK",
										 340.f, nullptr))
			a->show();
		return;
	}
	if (gm->customObjectKeys().size() >= 200)
	{
		if (auto* a = AlertLayer::create("Max Custom Objects", fmt::format("You cannot create more than <cy>{}</c> custom objects.", 200),
										 "OK", 340.f, nullptr))
			a->show();
		return;
	}
	if (!_selectedObject && _selectedObjects.empty()) return;
	if (_selectedObject && _selectedObject->id() == 0x2ed) return;
	std::vector<EdObj*> one{_selectedObject};
	const std::string s = copyObjects(_selectedObjects.empty() ? one : _selectedObjects, false);
	if (s.empty() || _selectedObjects.size() > 1000) return;
	gm->addNewCustomObject(s);
	_selectedObjectID = 0;
	reloadCustomObjectItems();
}

// 0x1f5fa0: the selected custom object (a key below 0) removed, the build selection cleared, the tab reloaded
void EditorUI::onDeleteCustomItem()
{
	if (_selectedObjectID >= 0) return;
	GameManager::getInstance()->removeCustomObject(_selectedObjectID);
	_selectedObjectID = 0;
	reloadCustomObjectItems();
}

// 0x1f60f0 / 0x1f6180: the selected custom object one place up / down (GameManager::reorderKey); moved -> the tab
// reloaded, the selection follows its new key
void EditorUI::orderUpCustomItem()
{
	if (_selectedObjectID >= 0) return;
	const int key = GameManager::getInstance()->reorderKey(_selectedObjectID, true);
	if (key == _selectedObjectID) return;
	reloadCustomObjectItems();
	_selectedObjectID = key;
	updateCreateMenu(false);
}

void EditorUI::orderDownCustomItem()
{
	if (_selectedObjectID >= 0) return;
	const int key = GameManager::getInstance()->reorderKey(_selectedObjectID, false);
	if (key == _selectedObjectID) return;
	reloadCustomObjectItems();
	_selectedObjectID = key;
	updateCreateMenu(false);
}

// 0x1f6210: one button per custom object (keys ascending, newest first), then the up / down / add / delete buttons
// (made once, +0x3c0)
std::vector<Node*> EditorUI::createCustomItems()
{
	_customButtons.clear();
	std::vector<Node*> items;
	auto* gm = GameManager::getInstance();
	for (int key : gm->customObjectKeys())
	{
		const std::string s = gm->stringForCustomObject(key);
		if (!s.empty()) items.push_back(menuItemFromObjectString(s, key));
	}
	if (_customTabButtons.empty())
	{
		// getSpriteButton's button: ButtonSprite(32, 32, scale 1, GJ_button_0x, no scale9), item scale and +0x194 0.9, offset
		// (0, 0) (0x90a768)
		auto add = [this](const char* frame, int bg, void (EditorUI::*fn)()) {
			_customTabButtons.emplace_back(getSpriteButton(frame, [this, fn](Node*) { (this->*fn)(); }, nullptr, 0.9f, bg, Vec2(0.f, 0.f), 0.f));
		};
		add("edit_upBtn_001.png", 5, &EditorUI::orderUpCustomItem);
		add("edit_downBtn_001.png", 5, &EditorUI::orderDownCustomItem);
		add("edit_addCBtn_001.png", 1, &EditorUI::onNewCustomItem);
		add("edit_delCBtn_001.png", 6, &EditorUI::onDeleteCustomItem);
	}
	for (auto& b : _customTabButtons) items.push_back(b.get());
	return items;
}

// 0x1f6770 (the bindings' reloadCustomItems): the custom tab's bar (+0x2a0) loaded again with gv 0049 / gv 0050, its page kept
void EditorUI::reloadCustomObjectItems()
{
	if (!_customBar) return;
	auto* gm = GameManager::getInstance();
	const int columns = gm->getIntGameVariable("0049"), rows = gm->getIntGameVariable("0050");
	for (auto& b : _customTabButtons) b->removeFromParentAndCleanup(false);   // (they move to the new pages)
	const std::vector<Node*> items = createCustomItems();
	_customBar->loadFromItems(items, columns, rows, true);
}

// 0x1f1160: spriteFromObjectString(str, true, false, 100) scaled to 40 on its longer side, on a GJ_button_04 ButtonSprite
// (32 x 32, scale 1, scale9 background), 1 lower; the item (onCreateButton with the key, +0x228) scaled 0.9 into +0x580
MenuItemSpriteExtra* EditorUI::menuItemFromObjectString(const std::string& str, int key)
{
	Sprite* spr = spriteFromObjectString(str, true, 100);
	const Size cs = spr->getContentSize();
	const float side = cs.width <= cs.height ? cs.height : cs.width;
	if (side > 0.f) spr->setScale(40.f / side);   // (an empty sprite: GD divides by 0)
	auto* bs = ButtonSprite::create(spr, 32, 0, 32.f, 1.f, false, GameToolbox::getTextureString("GJ_button_04.png"), false);
	spr->setPosition(spr->getPosition() + Vec2(0.f, -1.f));
	auto* item = MenuItemSpriteExtra::create(bs, [this, key](Node*) { onCreateButton(key); });
	item->setScale(0.9f);   // (and +0x194 = 0.9)
	CreateMenuItemInfo info{item, key, nullptr};
	_customButtons.push_back(info);
	return item;
}

// spriteFromObjectString (0x1f0860) as the custom tab calls it (no group colours, no object array): the string's objects
// centred (ignoring the group parent when absoluteCenter), without smart-template (+0x4e8 == 5) or 2065 particle objects,
// at most `limit`; each a child of a plain sprite at z = zOrder + 10000 * zLayer, the sprite as big as their rects, the
// objects about its centre; hidden ones (+0x516) invisible.
// OpenDash draws each object with GameObject::createEditorIcon (its create-button node, colours included) from the
// object's data, and measures it with LevelEditorLayer::getObjectRect: GD's own level objects, their blend funcs and
// split colour sprites (shouldBlendColor, addColorSpriteToSelf) and GameObject::getObjectRect are not ported here.
Sprite* EditorUI::spriteFromObjectString(const std::string& str, bool absoluteCenter, int limit)
{
	auto* sprite = Sprite::create();
	std::vector<std::unique_ptr<EditorObjectEntry>> objs;
	LevelEditorLayer& L = *_editorLayer;
	for (const std::string& piece : splitPieces(str, ';'))
	{
		auto gd = gdobj::objectFromString(piece);
		if (!gd || gd->id() == 0x8e || (gd->id() == 0x531 && 2 < L.coinCount())) continue;   // (as createObjectsFromString)
		GameObject* node = GameObject::createEditorIcon(gd->id());
		if (!node) continue;   // (OpenDash cannot draw this id)
		auto e = std::make_unique<EditorObjectEntry>();
		e->gd = std::move(gd);
		e->nodes.push_back(node);
		objs.push_back(std::move(e));
	}
	auto place = [](EditorObjectEntry& e) {
		GameObject* n = e.main();
		const gdobj::GDObj& g = *e.gd;
		n->setPosition(e.getPosition());
		if (g.f<float>(0x38) == g.f<float>(0x3c)) n->setRotation(g.f<float>(0x38));
		else
		{
			n->setRotationSkewX(g.f<float>(0x38));
			n->setRotationSkewY(g.f<float>(0x3c));
		}
		// (updateCustomScaleX / Y (0x2956f0 / 0x295730) with 1: flip sign x m_scaleX / m_scaleY)
		n->setScaleX((g.f<bool>(0x2c9) ? -1.f : 1.f) * g.f<float>(0x488));
		n->setScaleY((g.f<bool>(0x2ca) ? -1.f : 1.f) * g.f<float>(0x48c));
	};
	for (auto& e : objs) place(*e);
	// repositionObjectsToCenter((1000, 1000), absoluteCenter): centerOfObjects (0x2022c0), then moveObject (its clamp)
	Vec2 center(0.f, 0.f);
	if (objs.size() == 1)
		center = objs[0]->getPosition();
	else if (!objs.empty())
	{
		float maxX = -999999.f, maxY = -999999.f, minX = 999999.f, minY = 999999.f;
		EditorObjectEntry* parent = nullptr;
		bool ignore = absoluteCenter;
		for (auto& e : objs)
		{
			const Rect r = L.getObjectRect(e.get());
			if (maxX < r.getMaxX()) maxX = r.getMaxX();
			if (r.getMinX() < minX || minX == 0.f) minX = r.getMinX();
			if (maxY < r.getMaxY()) maxY = r.getMaxY();
			if (r.getMinY() < minY || minY == 0.f) minY = r.getMinY();
			if (e->gd->f<bool>(0x486))
			{
				if (parent) ignore = true;
				else parent = e.get();
			}
		}
		center = parent && !ignore ? Vec2((float)parent->gd->f<double>(0x3b8), (float)parent->gd->f<double>(0x3c0))
								   : Vec2((maxX - minX) * 0.5f + minX, (maxY - minY) * 0.5f + minY);
	}
	const Vec2 d = Vec2(1000.f, 1000.f) - center;
	const bool tall = L._gdSettings && L._gdSettings->f<bool>(0x1cd);
	const float top = (float)(tall ? 1000 : 80) * 30.f + 90.f;
	for (auto& e : objs)
	{
		Vec2 p = e->getPosition() + d;
		p.y = -3000.f <= p.y ? p.y : -3000.f;
		p.x = -3000.f <= p.x ? p.x : -3000.f;
		if (!(p.x <= 240000.f)) p.x = 240000.f;
		if (!(p.y <= top)) p.y = top;
		gdobj::setPosition(*e->gd, p.x, p.y);
	}
	// deleteSmartBlocksFromObjects (0x1b7740), the 2065 particle objects, then the limit (from the end)
	objs.erase(std::remove_if(objs.begin(), objs.end(), [](const std::unique_ptr<EditorObjectEntry>& e) { return e->gd->f<int>(0x4e8) == 5; }), objs.end());
	objs.erase(std::remove_if(objs.begin(), objs.end(), [](const auto& e) { return e->id() == 0x811; }), objs.end());
	if (limit > 0 && (int)objs.size() > limit) objs.resize(limit);
	float minX = 0.f, maxX = 0.f, minY = 0.f, maxY = 0.f;
	for (auto& e : objs)
	{
		const Vec2 p = e->getPosition() - Vec2(1000.f, 1000.f);
		gdobj::setPosition(*e->gd, p.x, p.y);
		place(*e);
		gdobj::GDObj& g = *e->gd;
		const int zOrder = g.f<int>(0x470) ? g.f<int>(0x470) : g.f<int>(0x420);
		const int zLayer = g.f<int>(0x46c) ? g.f<int>(0x46c) : g.f<int>(0x464);
		sprite->addChild(e->main(), zOrder + 10000 * zLayer);
		const Rect r = L.getObjectRect(e.get());
		if (minX == 0.f || minX > r.getMinX()) minX = r.getMinX();
		if (maxX == 0.f || r.getMaxX() > maxX) maxX = r.getMaxX();
		if (minY == 0.f || minY > r.getMinY()) minY = r.getMinY();
		if (maxY == 0.f || r.getMaxY() > maxY) maxY = r.getMaxY();
	}
	sprite->setContentSize(Size(maxX - minX, maxY - minY));
	// convertToNodeSpace of the parentless sprite: + its anchor point in points
	const Vec2 half(sprite->getContentSize().width * 0.5f, sprite->getContentSize().height * 0.5f);
	for (auto& e : objs)
	{
		GameObject* n = e->main();
		n->setPosition(n->getPosition() + half);
		n->setVisible(!e->gd->f<bool>(0x516));
	}
	return sprite;
}

// --- EditButtonBar -----------------------------------------------------------------------------------------------------
EditButtonBar* EditButtonBar::create(const std::vector<Node*>& items, Vec2 position, int tab, bool hasCreateItems, int columns, int rows)
{
	auto* r = new EditButtonBar();
	if (!r->init())
	{
		delete r;
		return nullptr;
	}
	r->autorelease();
	r->_position = position;
	r->_tab = tab;
	r->_hasCreateItems = hasCreateItems;
	r->loadFromItems(items, columns, rows, false);
	return r;
}

// EditButtonBar::loadFromItems (0x177060): pages of columns x rows in an area 84 high (78 with several pages) and
// winW - 200 (256) wide; arrows at the sides, page dots below
void EditButtonBar::loadFromItems(const std::vector<Node*>& items, int columns, int rows, bool keepPage)
{
	for (auto* p : _pages) p->removeFromParent();
	_pages.clear();
	if (_arrows) { _arrows->removeFromParent(); _arrows = nullptr; }
	if (_dots) { _dots->removeFromParent(); _dots = nullptr; }
	_items.clear();
	for (Node* n : items) _items.emplace_back(n);
	const Size win = Director::getInstance()->getVisibleSize();
	const int perPage = std::max(1, columns * rows);
	const int pages = std::max(1, ((int)items.size() - 1 + perPage) / perPage);
	float areaH = 84.f, areaWcut = 200.f;
	if (pages > 1) { areaH = 78.f; areaWcut = 256.f; }
	const float areaW = (win.width - areaWcut);
	const float gapW = (float)(columns * 4 - 4), gapH = (float)(rows * 4 - 4);
	const float k = std::min((areaH - gapH) / (float)rows / 40.f, (areaW - gapW) / (float)columns / 40.f);
	const float cell = k * 40.f;
	// the pages' top centre: (bar x, (rows * cell + gapH) / 2 + (bar y + 6 + (one page ? 0 : 8)) / 2)
	const float y0 = (_position.y + 6.f + (pages > 1 ? 8.f : 0.f)) * 0.5f;
	const Vec2 pagePoint(_position.x, ((float)rows * cell + gapH) * 0.5f + y0);
	for (int pg = 0; pg < pages; pg++)
	{
		auto* menu = GDMenu::create();
		menu->setPosition(Vec2(0.f, 0.f));
		const int first = pg * perPage, last = std::min((int)items.size(), first + perPage);
		// ButtonPage::create (0x177dc0): item i at x0 + (i % cols) * (cell + 4), (top - cell / 2) - (i / cols) * (cell + 4),
		// x0 = x - cols * cell / 2 - (cols - 1) * 2 + cell / 2
		const float x0 = pagePoint.x - (float)columns * 0.5f * cell - (float)(columns - 1) * 0.5f * 4.f + cell * 0.5f;
		for (int i = first; i < last; i++)
		{
			const int local = i - first, col = local % columns, row = local / columns;
			Node* n = items[i];
			n->setScale(k);   // (loadFromItems: setScale(k), the base scale +0x194 = k)
			if (auto* extra = dynamic_cast<MenuItemSpriteExtra*>(n)) extra->m_fUnselectedScale = k;
			n->setPosition(Vec2(x0 + (float)col * (cell + 4.f), (pagePoint.y - cell * 0.5f) - (float)row * (cell + 4.f)));
			if (auto* item = dynamic_cast<MenuItem*>(n)) menu->addChild(item);
		}
		addChild(menu);
		menu->setVisible(pg == 0);
		_pages.push_back(menu);
	}
	if (pages > 1)
	{
		_arrows = GDMenu::create();
		_arrows->setPosition(Vec2(0.f, 0.f));
		addChild(_arrows);
		const float side = areaW * 0.5f + 16.f;
		auto l = Sprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
		l->setScale(0.6f);   // (0x17757a)
		auto lb = MenuItemSpriteExtra::create(l, [this](Node*) { onLeft(); });
		lb->setPosition(Vec2(_position.x - side, y0));   // (the arrows at the pages' (y + 6 + 8) / 2)
		lb->setSizeMult(1.1f);
		_arrows->addChild(lb);
		auto r = Sprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
		r->setScale(0.6f);
		r->setFlippedX(true);
		auto rb = MenuItemSpriteExtra::create(r, [this](Node*) { onRight(); });
		rb->setPosition(Vec2(_position.x + side, y0));
		rb->setSizeMult(1.1f);
		_arrows->addChild(rb);
	}
	// (the page dots show for one page too: GD's view bar has one)
	{
		_dots = GDMenu::create();
		_dots->setPosition(Vec2(_position.x, 2.f));   // (W / 2, 2)
		addChild(_dots);
		for (int i = 0; i < pages; i++)
		{
			auto d = Sprite::create(GameToolbox::getTextureString("smallDot.png"));
			if (!d) d = Sprite::create("smallDot.png");
			if (!d) break;
			d->setScale(0.4f);   // (0x17781a: the 0.4 of the scroll layer's own dots, 0x17747e)
			const int page = i;
			auto db = MenuItemSpriteExtra::create(d, [this, page](Node*) { goToPage(page); });
			db->setSizeMult(2.5f);
			db->setPosition(Vec2(((float)i - (float)(pages - 1) * 0.5f) * 16.f, 0.f));
			_dots->addChild(db);
		}
	}
	goToPage(keepPage ? _page : 0);
}

void EditButtonBar::goToPage(int page)
{
	if (_pages.empty()) return;
	const int n = (int)_pages.size();
	_page = ((page % n) + n) % n;
	for (int i = 0; i < n; i++) _pages[i]->setVisible(i == _page);
	if (_dots)
	{
		int i = 0;
		for (auto* c : _dots->getChildren())
		{
			if (auto* it = dynamic_cast<MenuItemSpriteExtra*>(c))
				if (auto* s = dynamic_cast<Sprite*>(it->getSprite()))
					s->setColor(i == _page ? Color32(255, 255, 255, 255) : Color32(150, 150, 150, 255));
			i++;
		}
	}
}

void EditButtonBar::onLeft() { goToPage(_page - 1); }
void EditButtonBar::onRight() { goToPage(_page + 1); }

// loadFromItems(bar, bar +0x150 = its own items, ..): the buttons leave their old pages first
void EditButtonBar::reload(int columns, int rows, bool keepPage)
{
	const std::vector<RefPtr<Node>> keep = _items;
	std::vector<Node*> items;
	for (const auto& n : keep)
	{
		items.push_back(n.get());
		n->removeFromParentAndCleanup(false);
	}
	loadFromItems(items, columns, rows, keepPage);
}

// 0x1f69e0, from EditorPauseLayer's resume when Settings changed these (+0x67f): every create bar reloaded on page 0;
// the move menu rebuilt when gv 0191 or gv 0247 changed, else the legacy bar reloaded; updateButtons
void EditorUI::reloadBars()
{
	_reloadBars = false;
	auto* gm = GameManager::getInstance();
	const int perRow = gm->getIntGameVariable("0049"), rows = gm->getIntGameVariable("0050");
	for (auto* bar : _createBars) bar->reload(perRow, rows, false);
	const bool legacy = gm->getGameVariable("0191");
	const bool swapChanged = _dpadNode && gm->getGameVariable("0247") != _dpadSwapped;
	if (!legacy == (_dpadNode != nullptr) && !swapChanged)
	{
		if (_editBar) _editBar->reload(perRow, rows, false);
		return;
	}
	if (_dpadNode) _dpadNode->removeFromParent();
	_dpadNode = nullptr;
	_dpadArrows.clear();
	_dpadSteps.clear();
	_dpadLabel = nullptr;
	if (_editBar) _editBar->removeFromParent();
	_editBar = nullptr;
	createMoveMenu();
	const bool show = !_hideModeMenus && _selectedMode == 3;
	if (_dpadNode)
	{
		_dpadNode->setVisible(show);
		if (_editBar) _editBar->setVisible(false);
	}
	else if (_editBar)
		_editBar->setVisible(show);
	updateButtons();
}

void EditorUI::openEventLink() {}
// 0x1be710 (the cursor: CursorManager, the +0x3c40 action counter: not ported)
void EditorUI::editGroup()
{
	if (_selectedObject || !_selectedObjects.empty()) showSetGroupIDLayer(_selectedObject, _selectedObjects);
}
// 0x1be180 (the Base / Detail tabs of ColorSelectLiveOverlay and the trigger's own colour: the overlay opens on the first channel)
void EditorUI::editColor()
{
	int base, detail;
	EdObj* effect;
	getEditColorTargets(base, detail, effect);
	if (base < 0 && detail < 0 && !effect) return;
	closeLiveColorSelect();
	if (effect) return;
	showLiveColorSelectForMode(0 <= base ? base : detail);
	for (EdObj* e : getSelectedObjects())
	{
		e->gd->f<bool>(0x475) = false;
		_editorLayer->updateObjectEditorColor(e);
	}
}
void EditorUI::pasteColorInto(EdObj* obj)
{
	if (_editorLayer->_copiedState) duplicateColorMode(*obj->gd, *_editorLayer->_copiedState);
}
void EditorUI::duplicateValuesFrom(EdObj* dst, EdObj* src) { duplicateValues(*dst->gd, *src->gd); }
void EditorUI::editHSV() {}
