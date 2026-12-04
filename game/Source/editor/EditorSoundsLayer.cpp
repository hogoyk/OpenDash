// GD 2.2091's EditorSoundsLayer (init 0x19cd50) and EditorSoundsSettingsPopup (0x3d4970). The SFX library the
// bindings need is not ported, so every action has 0 sounds.
#include <algorithm>
#include <cctype>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "EditorPausePopups.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "ScrollableContentLayer.h"
#include "TabbedPopupLayer.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "fmt/format.h"

using namespace ax;

namespace
{
	std::string font(const char* n) { return GameToolbox::getTextureString(n); }

	// 0x702fb0: (action, tab)
	struct SoundAction { int id, tab; };
	const SoundAction kActions[] = {{100, 0}, {250, 0}, {251, 0}, {252, 0}, {253, 0}, {254, 0}, {255, 0}, {256, 0}, {257, 0}, {265, 0}, {258, 0}, {259, 0},
		{260, 0}, {261, 0}, {262, 0}, {263, 0}, {264, 0}, {101, 0}, {102, 0}, {103, 0}, {104, 0}, {105, 0}, {106, 0}, {107, 0}, {108, 0}, {109, 0}, {110, 0},
		{111, 0}, {112, 0}, {113, 0}, {114, 0}, {120, 0}, {121, 0}, {122, 0}, {130, 1}, {131, 1}, {132, 1}, {275, 1}, {150, 1}, {153, 1}, {152, 1}, {155, 1},
		{151, 1}, {276, 1}, {160, 2}, {161, 2}, {162, 2}, {163, 2}, {164, 2}, {278, 2}, {277, 2}, {169, 2}, {170, 2}, {171, 2}, {172, 2}, {173, 2}, {189, 2},
		{190, 2}, {191, 2}, {192, 2}, {193, 2}, {194, 2}, {195, 2}, {196, 2}, {197, 2}, {269, 2}, {198, 2}, {200, 2}, {201, 2}, {202, 2}, {203, 2}, {204, 2},
		{205, 2}, {180, 3}, {181, 3}, {210, 3}, {211, 3}, {220, 3}, {221, 3}, {222, 3}, {223, 3}, {224, 3}, {225, 3}, {226, 3}, {274, 3}, {266, 4}, {267, 4},
		{268, 4}, {272, 4}, {270, 4}, {273, 4}, {271, 4}};

	// FUN_140185f20
	const char* actionName(int id)
	{
		switch (id)
		{
		case 100: return "Place (Any)";
		case 101: return "Delete One";
		case 102: return "Delete Many";
		case 103: return "Duplicate";
		case 104: return "Pickup Object";
		case 105: return "Drop Object";
		case 106: return "Drop Object (Snapped)";
		case 107: return "Edit Object";
		case 108: return "Edit Group";
		case 109: return "Edit Special";
		case 110: return "Copy";
		case 111: return "Paste";
		case 112: return "Copy Values";
		case 113: return "Paste State";
		case 114: return "Paste Color";
		case 120: return "Deselect All";
		case 121: return "Select Object";
		case 122: return "Select Rect";
		case 130: return "Rotate";
		case 131: return "Rotate Snap";
		case 132: return "Flip";
		case 150: return "Move (Any)";
		case 151: return "Move Tiny (2, 0.5, 0.1)";
		case 152: return "Move Normal (1)";
		case 153: return "Move Big (5)";
		case 155: return "Move Small (1/2, 1/4, 1/8)";
		case 160: return "Zoom In";
		case 161: return "Zoom Out";
		case 162: return "Save Position";
		case 163: return "Load Position";
		case 164: return "Build Tab Switch";
		case 169: return "Mode (Any)";
		case 170: return "Mode: Create";
		case 171: return "Mode: Edit";
		case 172: return "Mode: Delete";
		case 173: return "Mode: View";
		case 180: return "Undo";
		case 181: return "Redo";
		case 189: return "Toggle Setting (Any)";
		case 190: return "Toggle Snap";
		case 191: return "Toggle Free Move";
		case 192: return "Toggle Swipe";
		case 193: return "Toggle Rotate";
		case 194: return "Toggle UI";
		case 195: return "Toggle Preview Mode";
		case 196: return "Toggle Hitboxes";
		case 197: return "Toggle Hide Invisible";
		case 198: return "Toggle Particle Icons";
		case 200: return "Increase Grid Size";
		case 201: return "Decrease Grid Size";
		case 202: return "Toggle Grid On";
		case 203: return "Toggle Grid Off";
		case 204: return "Grid Size +1";
		case 205: return "Grid Size -1";
		case 210: return "Playtest Start";
		case 211: return "Playtest Stop";
		case 220: return "Open Settings";
		case 221: return "Open Pause Menu";
		case 222: return "Save Level";
		case 223: return "Resume";
		case 224: return "Exit Editor";
		case 225: return "Auto Save";
		case 226: return "Auto Backup";
		case 250: return "Place Trigger";
		case 251: return "Place Particle";
		case 252: return "Place Text";
		case 253: return "Place Animated";
		case 254: return "Place Spinning";
		case 255: return "Place Spin Hazard";
		case 256: return "Place Hazard";
		case 257: return "Place Portal";
		case 258: return "Place Orb";
		case 259: return "Place Pad";
		case 260: return "Place Interactive";
		case 261: return "Place Slope";
		case 262: return "Place Solid";
		case 263: return "Place Decoration";
		case 264: return "Place Monster";
		case 265: return "Place Speed Portal";
		case 266: return "Death Marker (Any)";
		case 267: return "Death Marker (Local)";
		case 268: return "Death Marker (Global)";
		case 269: return "Toggle LDM";
		case 270: return "Death Marker Label (Global)";
		case 271: return "Death Marker Label (Star)";
		case 272: return "Death Marker Label (Local)";
		case 273: return "Death Marker Label (Fire)";
		case 274: return "Hold Swipe";
		case 275: return "Anchor Snap";
		case 276: return "Move Custom";
		case 277: return "Select Build Object";
		case 278: return "Build Page Switch";
		default: return "Unknown";
		}
	}

	void underConstruction(const char* what)
	{
		AlertLayer::create("Under Construction", fmt::format("<cy>{}</c> is not available in OpenDash yet.", what), "OK", 300.f, nullptr)->show();
	}

	int s_lastTab = -1;          // DAT_140909794
	std::string s_lastSearch;    // DAT_1408fe440

	// 0x3d4970
	class EditorSoundsSettingsPopup : public PopupLayer
	{
	public:
		static EditorSoundsSettingsPopup* create()
		{
			auto* r = new EditorSoundsSettingsPopup();
			r->autorelease();
			r->initLayer();
			return r;
		}

	private:
		void initLayer()
		{
			PopupLayer::init();
			setOpacity(150);
			_noElasticity = true;
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 at(win.width * 0.5f, win.height * 0.5f);
			auto panel = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setContentSize({280.f, 160.f});
			panel->setPosition(at);
			_mainLayer->addChild(panel, -2);
			auto title = Label::createWithBMFont(font("goldFont.fnt"), "Editor SFX");
			title->setScale(0.7f);
			title->setPosition(at + Vec2(0.f, 80.f - 20.f));
			_mainLayer->addChild(title);
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(at);
			auto download = ButtonSprite::create("Download used SFX", 0xaa, 0, 0.55f, true, font("bigFont.fnt"), font("GJ_button_04.png"), 28.f);
			auto downloadItem = MenuItemSpriteExtra::create(download, [](Node*) {});   // (no bindings, nothing to fetch)
			downloadItem->setPosition(Vec2(0.f, 12.f));
			menu->addChild(downloadItem);
			auto clear = ButtonSprite::create("Clear All bindings", 0xaa, 0, 0.55f, true, font("bigFont.fnt"), font("GJ_button_06.png"), 28.f);
			auto clearItem = MenuItemSpriteExtra::create(clear, [](Node*) {
				AlertLayer::create("Clear All", "Remove ALL editor sound effect bindings? This cannot be undone.", "Cancel", "Clear", 320.f, nullptr, nullptr)->show();   // 0x3d4ff0
			});
			clearItem->setPosition(Vec2(0.f, -28.f));
			menu->addChild(clearItem);
			auto closeItem = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); });
			closeItem->setSizeMult(1.5f);
			closeItem->setPosition(Vec2(-130.f, 70.f));
			menu->addChild(closeItem);
		}
	};

	class EditorSoundsLayer : public TabbedPopupLayer
	{
	public:
		static EditorSoundsLayer* create()
		{
			auto* r = new EditorSoundsLayer();
			if (r->initLayer())
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		void onClose() override
		{
			s_lastTab = currentTab();
			s_lastSearch = _search->getString();
			TabbedPopupLayer::onClose();
		}

	protected:
		void onTabSelected(int tab, bool selected) override
		{
			if (selected && _scroll) showPage(tab);
		}

	private:
		bool initLayer()
		{
			if (!initTabbedPopup(400.f, 280.f, nullptr)) return false;
			if (auto frame = dynamic_cast<ui::Scale9Sprite*>(_mainLayer->getChildByTag(3))) frame->setColor(Color32(80, 87, 105, 255));
			for (const char* name : {"Object", "Transform", "View", "Actions", "Gameplay"}) addTab(name);
			_searchTab = addTab("S");
			// (FUN_14066c650: a tab with an icon hides its text; searchIcon_001 at 0.7, its y (+0x29c = 2 here) - 1 above the centre)
			if (ButtonSprite* tabSprite = tabData(_searchTab).sprite)
			{
				tabSprite->getLabel()->setVisible(false);
				auto icon = Sprite::createWithSpriteFrameName("searchIcon_001.png");
				icon->setScale(0.7f);
				icon->setPosition(Vec2(tabSprite->getContentSize().width * 0.5f, tabSprite->getContentSize().height * 0.5f + 1.f));
				tabSprite->addChild(icon, 1);
			}
			const Vec2 win = Director::getInstance()->getVisibleSize();
			const float cx = win.x * 0.5f, cy = win.y * 0.5f;
			const float w = _width - 30.f;
			_scroll = ScrollableContentLayer::create(Size(w, 196.f));
			_scroll->setPosition({cx - w * 0.5f, cy - 100.f});
			_scroll->setAnchorPoint(Vec2(0.f, 0.f));
			_scroll->setThumbOffset(Vec2(2.f, 0.f));
			_mainLayer->addChild(_scroll, 5);
			_rows = _scroll->ensureOwnedContentNode();
			auto* touch = PointerEventListener::create();
			touch->onPointerDown = [this](PointerEvent* e) { _scroll->feedTouchBegan(e->getLocation()); return true; };
			touch->onPointerMove = [this](PointerEvent* e) { _scroll->feedTouchMoved(e->getLocation()); };
			touch->onPointerUp = [this](PointerEvent* e) { _scroll->feedTouchEnded(e->getLocation()); };
			_eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);

			const float searchY = (_height * 0.5f + cy) - 60.f;
			_searchBg = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			_searchBg->setContentSize({w, 30.f});
			_searchBg->setColor(Color32(0, 0, 0, 255));
			_searchBg->setOpacity(100);
			_searchBg->setPosition({cx, searchY});
			_searchBg->setVisible(false);
			_mainLayer->addChild(_searchBg, 0);
			_search = GDTextInput::create(w - 20.f, 30.f, "Search...", "bigFont.fnt");
			_search->setPosition({cx, searchY});
			_search->setLabelPlaceholderColor(Color32(150, 150, 150, 255));
			_search->setLabelPlaceholderScale(0.4f);
			_search->setMaxLabelScale(0.4f);
			_search->setMaxLabelWidth(w - 60.f);
			_search->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
			_search->onTextChanged = [this](GDTextInput*) { showPage(currentTab()); };
			_search->setVisible(false);
			_mainLayer->addChild(_search, 1);
			auto searchSpr = Sprite::createWithSpriteFrameName("GJ_longBtn07_001.png");
			searchSpr->setScale(0.6f);
			_searchBtn = MenuItemSpriteExtra::create(searchSpr, [this](Node*) { _search->setString(""); showPage(currentTab()); });
			fitItemToScaledSprite(_searchBtn);
			_searchBtn->setPosition(_buttonMenu->convertToNodeSpace({(cx + w * 0.5f) - 18.f, searchY}));
			_searchBtn->setVisible(false);
			_buttonMenu->addChild(_searchBtn);

			auto browse = ButtonSprite::create("Browse", 0x32, 0, 0.4f, true, font("goldFont.fnt"), font("GJ_button_05.png"), 26.f);
			browse->getLabel()->setScale(0.5f);
			auto browseItem = MenuItemSpriteExtra::create(browse, [](Node*) { underConstruction("The SFX library"); });
			browseItem->setPosition(_buttonMenu->convertToNodeSpace({(_width * 0.5f + cx) - 42.f, (cy - _height * 0.5f) + 20.f}));
			_buttonMenu->addChild(browseItem);
			auto options = Sprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
			options->setScale(0.7f);
			auto optionsItem = MenuItemSpriteExtra::create(options, [](Node*) { EditorSoundsSettingsPopup::create()->show(); });
			fitItemToScaledSprite(optionsItem);
			optionsItem->setPosition(_buttonMenu->convertToNodeSpace({(_width * 0.5f + cx) - 20.f, (_height * 0.5f + cy) - 20.f}));
			_buttonMenu->addChild(optionsItem);

			if (!s_lastSearch.empty()) _search->setString(s_lastSearch);
			selectTab(s_lastTab >= 0 && s_lastTab < tabCount() ? s_lastTab : 0);
			return true;
		}

		// FUN_14019e100
		void showPage(int tab)
		{
			const bool search = tab == _searchTab;
			if (!search) _search->detach();
			_searchBg->setVisible(search);
			_search->setVisible(search);
			_searchBtn->setVisible(search);
			const float w = _width - 30.f, viewH = search ? 164.f : 196.f;
			_scroll->setContentSize(Size(w, viewH));
			buildRows(tab, w, viewH);
		}

		// FUN_14019d990: the rows of a tab, or those whose name holds the search text
		void buildRows(int tab, float w, float viewH)
		{
			_rows->removeAllChildren();
			auto menu = GDMenu::create();
			menu->setAnchorPoint(Vec2::zero);
			menu->setContentSize(Size(0.f, 0.f));
			menu->setPosition(Vec2::zero);
			_rows->addChild(menu, 2);
			std::vector<int> ids;
			const bool search = tab == _searchTab;
			const std::string& text = _search->getString();
			if (!search || !text.empty())
				for (const SoundAction& a : kActions)
				{
					if (!search)
					{
						if (a.tab == tab) ids.push_back(a.id);
						continue;
					}
					const std::string name = actionName(a.id);
					auto it = std::search(name.begin(), name.end(), text.begin(), text.end(),
						[](char x, char y) { return std::tolower((unsigned char)x) == std::tolower((unsigned char)y); });
					if (it != name.end()) ids.push_back(a.id);
				}
			const float height = std::max(viewH, (float)ids.size() * 32.f + 8.f);
			_scroll->setContentHeight(height);
			for (int i = 0; i < (int)ids.size(); i++)
			{
				const float y = -20.f - (float)i * 32.f;
				auto bg = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				bg->setContentSize({w, 30.f});
				bg->setColor(Color32(0, 0, 0, 255));
				bg->setOpacity((i & 1) == 0 ? 0x46 : 0x28);
				bg->setPosition({w * 0.5f, y});
				_rows->addChild(bg, 0);
				auto name = Label::createWithBMFont(font("bigFont.fnt"), actionName(ids[i]));
				name->setAnchorPoint({0.f, 0.5f});
				name->setScale(0.45f);
				GameToolbox::limitLabelWidth(name, w - 70.f, 0.45f, 0.25f);
				name->setPosition({10.f, y});
				_rows->addChild(name, 1);
				auto count = Label::createWithBMFont(font("bigFont.fnt"), "0");
				count->setAnchorPoint({1.f, 0.5f});
				count->setScale(0.5f);
				count->setColor(Color32(180, 180, 180, 255));
				count->setPosition({(w - 23.f) - 24.f, y});
				_rows->addChild(count, 1);
				auto plus = ButtonSprite::create("+", 10, 0, 0.6f, true, font("bigFont.fnt"), font("GJ_button_01.png"), 22.f);
				auto item = MenuItemSpriteExtra::create(plus, [](Node*) { underConstruction("Editor sound effects"); });   // (EditorSFXActionConfigLayer)
				item->setPosition({w - 23.f, y});
				menu->addChild(item);
			}
		}

		ScrollableContentLayer* _scroll = nullptr; // +0x478
		Node* _rows = nullptr;
		GDTextInput* _search = nullptr;            // +0x438
		ui::Scale9Sprite* _searchBg = nullptr;     // +0x440
		MenuItemSpriteExtra* _searchBtn = nullptr; // +0x448
		int _searchTab = 5;                        // +0x470
	};
}

void showEditorSounds(EditorUI*) { EditorSoundsLayer::create()->show(); }
