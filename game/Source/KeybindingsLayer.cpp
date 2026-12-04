#include "KeybindingsLayer.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <new>
#include <utility>
#include <vector>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "BindSource.h"
#include "GJKeybindManager.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	// GD DAT_140904798: the tab that was open when the popup was last closed (FUN_1403d28e0 stores it; the next init
	// opens it again when the tab still exists, else tab 0)
	int s_lastTab = 0;

	// the tab names in tab order (FUN_1403d3590): Gameplay, Practice, Editor, Tools, View; the search tab is "S"
	const char* const kTabNames[] = {"Gameplay", "Practice", "Editor", "Tools", "View"};
}

// ---- KeybindingsLayer ----

KeybindingsLayer* KeybindingsLayer::create()
{
	auto ret = new (std::nothrow) KeybindingsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// KeybindingsLayer::init (2.209 0x3d2d30): the SetupTriggerPopup panel (400 x 280, no title), the tabs, the scroll,
// the search box and the Settings button, then the remembered tab is selected
bool KeybindingsLayer::init()
{
	if (!initTabbedPopup(400.f, 280.f, nullptr))
		return false;

	// the GJ_square06 frame (tag 3) is tinted (0x505769 = 80, 87, 105)
	if (auto frame = dynamic_cast<ui::Scale9Sprite*>(_mainLayer->getChildByTag(3)))
		frame->setColor(Color32(80, 87, 105, 255));

	// FUN_1403d3590: the tabs ("S" last; its index is GD +0x498)
	for (const char* name : kTabNames)
		addTab(name);
	_searchTab = addTab("S");

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f;
	const float cy = win.y * 0.5f;
	const float w = _width - 30.f;   // fVar21 (370): the scroll and the search box

	// the scroll (GD FUN_140080d80 at (cx - w/2, cy - 128)); its rows live in the inner container
	_scroll = ui::ScrollView::create();
	_scroll->setDirection(ui::ScrollView::Direction::VERTICAL);
	_scroll->setBounceEnabled(true);
	_scroll->setScrollBarEnabled(false);
	_scroll->setClippingEnabled(true);
	_scroll->setClippingType(ui::Layout::ClippingType::SCISSOR);
	_scroll->setAnchorPoint({0.f, 0.f});
	_scroll->setPosition({cx - w * 0.5f, cy - 128.f});
	_scroll->setContentSize({w, 224.f});
	_mainLayer->addChild(_scroll, 5);
	_rows = Node::create();
	_scroll->getInnerContainer()->addChild(_rows);

	// search box: black 30 px bar at (cx, cy + 80), CCTextInputNode "Search..." (350 x 30, placeholder (150,150,150) at 0.4, max label
	// width 310), GJ_longBtn07 button (0.6) that does nothing (FUN_1403d5980); search tab only (FUN_1403d4d20).
	const float searchY = cy + 80.f;
	_searchBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	_searchBg->setContentSize({w, 30.f});
	_searchBg->setColor(Color32(0, 0, 0, 255));
	_searchBg->setOpacity(100);
	_searchBg->setPosition({cx, searchY});
	_searchBg->setVisible(false);
	_mainLayer->addChild(_searchBg, 0);

	_search = GDTextInput::create(w, 30.f, "Search...", "bigFont.fnt");
	_search->setPosition({cx, searchY});
	_search->setLabelPlaceholderColor(Color32(150, 150, 150, 255));
	_search->setLabelPlaceholderScale(0.4f);
	_search->setMaxLabelScale(0.4f);
	_search->setMaxLabelWidth(w - 60.f);
	// the allowed characters of the 2.209 search field (DAT_14071fec0)
	_search->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
	_search->onTextChanged = [this](GDTextInput*) { onSearchTextChanged(); };
	_search->setVisible(false);
	_mainLayer->addChild(_search, 1);

	auto searchSpr = Sprite::createWithSpriteFrameName("GJ_longBtn07_001.png");
	searchSpr->setScale(0.6f);
	_searchBtn = MenuItemSpriteExtra::create(searchSpr, [](Node*) {});
	// GD positions the buttons in the button menu's space (convertToNodeSpace): an axmol Menu sits at the window centre
	_searchBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + w * 0.5f - 24.f, searchY}));
	_searchBtn->setVisible(false);
	_buttonMenu->addChild(_searchBtn);

	// the Settings button at the panel's top-right corner (GJ_optionsBtn02 at 0.7)
	auto optionsSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
	optionsSpr->setScale(0.7f);
	auto options = MenuItemSpriteExtra::create(optionsSpr, [this](Node*) { openSettings(); });
	options->setPosition(_buttonMenu->convertToNodeSpace({cx + _width * 0.5f - 20.f, cy + _height * 0.5f - 20.f}));
	_buttonMenu->addChild(options);

	// the remembered tab, or tab 0 when it no longer exists (FUN_1403d2d30 tail)
	selectTab(s_lastTab >= 0 && s_lastTab < tabCount() ? s_lastTab : 0);
	return true;
}

void KeybindingsLayer::onTabSelected(int tab, bool selected)
{
	// GD vslot +0x4b0 (FUN_1403d4d20) runs on the selected tab; the other tabs only get the notification
	if (!selected || !_scroll)
		return;
	showPage(tab);
}

// FUN_1403d4d20: shows a tab. The search widgets are visible on the search tab only; the scroll is 224 px tall (192
// on the search tab, under the search bar); the rows are rebuilt from the tab's actions.
void KeybindingsLayer::showPage(int tab)
{
	const bool search = tab == _searchTab;
	if (!search)
		_search->detach();   // FUN_1403d4d20: leaving the search tab stops the text input (vslot +0x408)
	_searchBg->setVisible(search);
	_search->setVisible(search);
	_searchBtn->setVisible(search);

	const float viewH = search ? 192.f : 224.f;   // (cy + 64 or 96) - (cy - 128)
	_scroll->setContentSize({_width - 30.f, viewH});
	buildRows(tab);
	_scroll->jumpToTop();
}

// The text of the search box changed: the list is rebuilt when it really changed (FUN_1403d59c0)
void KeybindingsLayer::onSearchTextChanged()
{
	const std::string text = _search->getString();
	if (text == _lastSearch)
		return;
	_lastSearch = text;
	showPage(currentTab());
}

// GD FUN_1403d2820 / FUN_1403d52f0: an action matches when its name, or one of its key names, contains the search text
// (case-insensitive substring). An empty text matches nothing here; the caller lists nothing for an empty search.
bool KeybindingsLayer::searchMatches(int action, const std::string& text) const
{
	auto contains = [&text](const std::string& haystack) {
		if (text.size() > haystack.size())
			return false;
		for (size_t start = 0; start + text.size() <= haystack.size(); ++start)
		{
			size_t i = 0;
			while (i < text.size() && std::tolower((unsigned char)haystack[start + i]) == std::tolower((unsigned char)text[i]))
				++i;
			if (i == text.size())
				return true;
		}
		return false;
	};
	if (contains(GJKeybindManager::actionName(action)))
		return true;
	for (int key : GJKeybindManager::sharedState()->keysForAction(action))
		if (contains(GJKeybindManager::keyName(key)))
			return true;
	return false;
}

// Another action bound to the same key, unless both actions are in different non-zero groups (group = action / 10000;
// GD FUN_1403d3c90 first loop: `iVar26 != 0 && group != 0 && iVar26 != group` skips the other action)
bool KeybindingsLayer::isConflict(int action, int key) const
{
	const int group = action > 0 ? action / 10000 : 0;
	for (int other : GJKeybindManager::sharedState()->actionsForKey(key))
	{
		if (other == action)
			continue;
		const int otherGroup = other > 0 ? other / 10000 : 0;
		if (otherGroup != 0 && group != 0 && otherGroup != group)
			continue;
		return true;
	}
	return false;
}

// FUN_1403d3c90: the rows of one tab (on the search tab each name gets its tab's name as a coloured prefix)
void KeybindingsLayer::buildRows(int tab)
{
	_rows->removeAllChildren();
	// the row menu (GD CCMenu at z 2 of the scroll's inner container, FUN_1403d2d30): an axmol Menu starts at the window
	// centre, so it is moved to the container's origin, and it sits above the row backgrounds (z 0) and the names (z 1)
	_rowMenu = GDMenu::create();
	_rowMenu->setPosition({0.f, 0.f});
	_rows->addChild(_rowMenu, 2);

	const bool search = tab == _searchTab;
	const std::string text = search ? _search->getString() : std::string();
	_lastSearch = text;

	// the actions of the tab, in table order; the search tab lists every action that matches (none for an empty text)
	std::vector<int> list;
	if (!search || !text.empty())
	{
		for (const auto& entry : GJKeybindManager::tabTable())
		{
			if (search ? searchMatches(entry.action, text) : entry.tab == tab)
				list.push_back(entry.action);
		}
	}

	const float w = _width - 30.f;
	const float viewH = search ? 192.f : 224.f;
	const float innerH = std::max(viewH, (float)list.size() * 32.f + 8.f);
	_scroll->setInnerContainerSize({w, innerH});

	for (size_t i = 0; i < list.size(); ++i)
	{
		const int action = list[i];
		const float y = innerH - 20.f - 32.f * (float)i;

		// the row background: black, opacity 70 on even rows, 40 on odd (colour first, the opacity after it)
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
		bg->setContentSize({w, 30.f});
		bg->setColor(Color32(0, 0, 0, 255));
		bg->setOpacity(i % 2 == 0 ? 70 : 40);
		bg->setPosition({w * 0.5f, y});
		_rows->addChild(bg, 0);

		// the name holder at x 10 (z 1)
		auto holder = Node::create();
		holder->setPosition({10.f, y});
		_rows->addChild(holder, 1);

		float nameX = 0.f;
		if (search)
		{
			// the tab prefix, coloured by the tab (FUN_1403d3c90: green, yellow, orange, purple, blue)
			const int tabIndex = GJKeybindManager::tabForAction(action);
			static const Color32 kTabColors[] = {Color32(120, 255, 120, 255), Color32(255, 230, 100, 255),
												 Color32(255, 170, 80, 255), Color32(200, 150, 255, 255),
												 Color32(100, 200, 255, 255)};
			const char* tabName = (tabIndex >= 0 && tabIndex < (int)std::size(kTabNames)) ? kTabNames[tabIndex] : "";
			const Color32 color = kTabColors[std::clamp(tabIndex, 0, 4)];
			auto prefix = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), std::string(tabName) + ":");
			prefix->setAnchorPoint({0.f, 0.5f});
			prefix->setColor(color);
			holder->addChild(prefix);
			nameX = prefix->getContentSize().width + 15.f;
		}

		auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), GJKeybindManager::actionName(action));
		name->setAnchorPoint({0.f, 0.5f});
		name->setPosition({nameX, 0.f});
		holder->addChild(name);
		const float nameRight = nameX + name->getContentSize().width;   // FUN_1403d3c90: xmm12 = name x + name width

		// the "+" button (tag = the action) binds a new key (FUN_1403d5290); FUN_1403d3c90 (2.209 0x3d3c90, "+" at 0x3d4272):
		// ButtonSprite("+", 10, 0, 0.6, absolute, bigFont, GJ_button_01, 22)
		auto plusSpr = ButtonSprite::create("+", 10, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
											GameToolbox::getTextureString("GJ_button_01.png"), 22.f);
		auto plus = MenuItemSpriteExtra::create(plusSpr, [this, action](Node*) { openCapture(action, 0); });
		plus->setPosition({w - 23.f, y});
		_rowMenu->addChild(plus);

		// the key buttons (FUN_1403d3c90 key loop): controller codes only with a controller connected, the text of
		// each key as a button of width max(22, 8 per character) that turns red when another action shares the key
		struct KeyItem
		{
			MenuItemSpriteExtra* item;
			float width;
		};
		std::vector<KeyItem> items;
		const auto keys = GJKeybindManager::sharedState()->keysForAction(action);
		for (int key : keys)
		{
			if (GJKeybindManager::isControllerKey(key) && !controllerConnected())
				continue;
			const std::string keyText = GJKeybindManager::keyName(key);
			const int width = (int)std::max(22.f, (float)keyText.size() * 8.f);
			// the key loop of FUN_1403d3c90 (2.209 0x3d3c90, call at 0x3d4838): scale 0.4, absolute width, bigFont,
			// GJ_button_04, 22 tall
			auto spr = ButtonSprite::create(keyText, width, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
											GameToolbox::getTextureString("GJ_button_04.png"), 22.f);
			if (isConflict(action, key))
				spr->setColor(Color32(255, 80, 80, 255));
			auto item = MenuItemSpriteExtra::create(spr, [this, action, key](Node*) { openCapture(action, key); });
			_rowMenu->addChild(item);
			items.push_back({item, item->getContentSize().width});
		}

		// packing: available = w/2 - 26 - 4; gaps of 4 between keys; when they overflow, the scale is
		// (available - gaps) / sum of widths, but at least 0.4. Keys are laid out right to left from x = w - 40.
		const float gap = 4.f;
		float sum = 0.f;
		for (const auto& k : items)
			sum += k.width;
		const float available = (w * 0.5f - 26.f) - gap;
		const float gaps = (float)items.size() * gap;
		float scale = 1.f;
		if (available < gaps + sum)
		{
			scale = (available - gaps) / sum;
			if (scale <= 0.4f)
				scale = 0.4f;
		}
		float x = (w - 23.f - 13.f) - gap;
		for (auto it = items.rbegin(); it != items.rend(); ++it)
		{
			if (scale < 1.f)
				it->item->setScale(scale);
			const float half = scale * it->width * 0.5f;
			it->item->setPosition({x - half, y});
			x -= 2.f * half + gap;
		}

		// the name holder (FUN_1403d3c90 row tail): scale 0.35 (DAT_830888), shrunk to the free space left of the keys
		// (x minus the holder's x of 10) when the name is too wide, never below 0.2 (DAT_83082c)
		float holderScale = 0.35f;
		const float freeSpace = x - 10.f;
		if (nameRight > 0.f && nameRight * 0.35f > freeSpace)
			holderScale = std::max(0.2f, freeSpace / nameRight);
		holder->setScale(holderScale);
	}
}

// The row buttons: a key (replacedKey set) or "+" (0). GD FUN_1403d51f0 / FUN_1403d5290 -> FUN_1403d5630
void KeybindingsLayer::openCapture(int action, int replacedKey)
{
	KeybindCapturePopup::open(this, action, replacedKey);
}

void KeybindingsLayer::openSettings()
{
	KeybindingsSettingsPopup::create(this)->show();
}

void KeybindingsLayer::setBind(int action, int key, int replacedKey)
{
	auto* manager = GJKeybindManager::sharedState();
	if (replacedKey && replacedKey != key)
		manager->removeKeyPair(action, replacedKey);
	manager->addKeyPair(action, key);
	saveBinds();
	showPage(currentTab());
}

void KeybindingsLayer::removeBind(int action, int key)
{
	GJKeybindManager::sharedState()->removeKeyPair(action, key);
	saveBinds();
	showPage(currentTab());
}

void KeybindingsLayer::resetAll()
{
	GJKeybindManager::sharedState()->resetToDefaults();
	saveBinds();
	showPage(currentTab());
}

void KeybindingsLayer::saveBinds()
{
	GameManager::getInstance()->save();   // GameManager::setMembersToMap writes the GJKB_Binds string
}

void KeybindingsLayer::onClose()
{
	s_lastTab = currentTab();
	TabbedPopupLayer::onClose();
}

// ---- KeybindingsSettingsPopup ----

KeybindingsSettingsPopup* KeybindingsSettingsPopup::create(KeybindingsLayer* owner)
{
	auto ret = new (std::nothrow) KeybindingsSettingsPopup();
	if (ret)
		ret->_owner = owner;
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// KeybindingsSettingsPopup::init (2.209 0x3d63c0): GJ_square01 panel 260 x (3 * 38 + 66 = 180), title "Keybind Settings" (goldFont 0.7),
// three buttons (130 wide, 0.7 scale, 28 tall, 38 apart, first at h/2 - 62), close button top-left (GJ_closeBtn_001 sizeMult 1.5)
void KeybindingsSettingsPopup::setup()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f;
	const float cy = win.y * 0.5f;

	struct Entry
	{
		const char* text;
		const char* texture;
		void (KeybindingsSettingsPopup::*action)();
	};
	const Entry entries[] = {
		{"Export", "GJ_button_02.png", &KeybindingsSettingsPopup::exportBinds},
		{"Import", "GJ_button_01.png", &KeybindingsSettingsPopup::importBinds},
		{"Reset", "GJ_button_06.png", &KeybindingsSettingsPopup::resetBinds},
	};
	const int count = (int)std::size(entries);
	const float h = (float)count * 38.f + 66.f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	panel->setContentSize({260.f, h});
	panel->setPosition({cx, cy});
	_mainLayer->addChild(panel, -2);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Keybind Settings");
	title->setScale(0.7f);
	title->setPosition({cx, cy + h * 0.5f - 20.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	menu->setPosition({cx, cy});
	_mainLayer->addChild(menu, 10);

	for (int i = 0; i < count; ++i)
	{
		const Entry& e = entries[i];
		auto spr = ButtonSprite::create(e.text, 130, 0, 0.7f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString(e.texture), 28.f);
		auto item = MenuItemSpriteExtra::create(spr, [this, action = e.action](Node*) { (this->*action)(); });
		item->setPosition({0.f, h * 0.5f - 62.f - (float)i * 38.f});
		menu->addChild(item);
	}

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	auto close = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { this->close(); });
	close->setSizeMult(1.5f);
	close->setPosition({-120.f, h * 0.5f - 10.f});
	menu->addChild(close);
}

// FUN_1403d69c0: Export writes the bind table to a file chosen in the Windows save dialog. OpenDash has no file
// dialogs yet, so the export is refused with a notice.
void KeybindingsSettingsPopup::exportBinds()
{
	AlertLayer::create("Export", "Exporting keybinds is not supported yet.", "OK", [](Node*) {})->show();
}

// FUN_1403d6b80: Import reads a bind file chosen in the Windows open dialog (not supported in OpenDash yet).
void KeybindingsSettingsPopup::importBinds()
{
	AlertLayer::create("Import", "Importing keybinds is not supported yet.", "OK", [](Node*) {})->show();
}

// FUN_1403d71a0 / FUN_1403d72c0: confirm, then reset every bind to the GD defaults
void KeybindingsSettingsPopup::resetBinds()
{
	auto alert = AlertLayer::create("Reset Keybinds", "Reset all keybinds to <cy>default</c>?", "Cancel", "Reset",
									[](Node*) {}, [this](Node*) { _owner->resetAll(); });
	alert->show();
}

// ---- KeybindCapturePopup ----

namespace
{
	// modifier keys on their own never pick a bind (FUN_14044bd10: VK_SHIFT/CONTROL/MENU and the L/R variants)
	bool isModifierVk(int vk)
	{
		return vk == 0x10 || vk == 0x11 || vk == 0x12 || (vk >= 0xa0 && vk <= 0xa3);
	}

	// actions that never make a key "used by" another (DAT_1406ff480: the six player-move actions 10001-10006)
	bool isUnlistedConflict(int action)
	{
		static const int kIgnored[] = {10001, 10002, 10003, 10004, 10005, 10006};
		for (int id : kIgnored)
			if (id == action)
				return true;
		return false;
	}
}

KeybindCapturePopup* KeybindCapturePopup::create(KeybindingsLayer* delegate, int action, int key)
{
	auto ret = new (std::nothrow) KeybindCapturePopup();
	if (ret)
	{
		ret->_delegate = delegate;
		ret->_action = action;
		ret->_original = key;
		ret->_candidate = key;
		ret->_isNew = key == 0;
	}
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

KeybindCapturePopup* KeybindCapturePopup::create(BindSource* source, int action, int key, std::function<void()> onChanged)
{
	auto ret = new (std::nothrow) KeybindCapturePopup();
	if (ret)
	{
		ret->_source = source;
		ret->_onChanged = std::move(onChanged);
		ret->_action = action;
		ret->_original = key;
		ret->_candidate = key;
		ret->_isNew = key == 0;
	}
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void KeybindCapturePopup::open(KeybindingsLayer* delegate, int action, int key)
{
	if (auto popup = create(delegate, action, key))
		popup->show();
}

// KeybindCapturePopup::init (2.209 0x44a180, keyboard variant = kind 0, 300 x 240): GJ_square07 panel with tinted GJ_square06 frame,
// "Edit Keybind" title, action name (blue), picked key (goldFont 0.9), conflict hint (orange), "Press Keys...", Set / Remove buttons.
void KeybindCapturePopup::setup()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f;
	const float cy = win.y * 0.5f;
	const float w = 300.f;
	const float h = 240.f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square07.png"), Rect(0.f, 0.f, 80.f, 80.f));
	panel->setContentSize({w, h});
	panel->setPosition({cx, cy});
	_mainLayer->addChild(panel, -1);

	auto frame = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square06.png"), Rect(0.f, 0.f, 80.f, 80.f));
	frame->setContentSize({w, h});
	frame->setPosition({cx, cy});
	frame->setColor(Color32(80, 87, 105, 255));
	_mainLayer->addChild(frame, 0, 3);

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.7f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { this->close(); });
	closeBtn->setPosition({cx - w * 0.5f, cy + h * 0.5f});
	menu->addChild(closeBtn);

	// SetupTriggerPopup::addTitle: bigFont at 0.5, (cx, top - 14)
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Edit Keybind");
	title->setScale(0.6f);   // KeybindCapturePopup::init (2.209 0x44a180) setScale xmm8 = 0.6 at 0x44a445
	title->setPosition({cx, cy + h * 0.5f - 14.f});
	_mainLayer->addChild(title);

	// the action name, blue, limited to 260 px (scale 0.65 down to 0.1)
	auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), GJKeybindManager::actionName(_action));
	name->setColor(Color32(100, 200, 255, 255));
	GameToolbox::limitLabelWidth(name, 260.f, 0.65f, 0.1f);
	name->setScale(0.5f);   // 2.209 0x44a5b5: the action name is scaled 0.5 (xmm7)
	name->setPosition({cx, cy + 70.f});
	_mainLayer->addChild(name);

	// the picked key (goldFont 0.9, shown while a key is picked)
	_keyLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_keyLabel->setScale(0.8f);   // 2.209 0x44a4fe setScale 0.8 on the goldFont key label
	_keyLabel->setPosition({cx, cy + 30.f});
	_mainLayer->addChild(_keyLabel);

	// the conflict hint ("Used by ...") in orange
	_hintLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_hintLabel->setScale(0.6f);
	_hintLabel->setColor(Color32(255, 150, 50, 255));
	_hintLabel->setPosition({cx, cy - 32.f});
	_mainLayer->addChild(_hintLabel);

	// "Press Keys..." / "Press again to set" at 0.5, white, opacity 150 (colour first)
	_pressLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Press Keys...");
	_pressLabel->setScale(0.5f);
	_pressLabel->setColor(Color32(255, 255, 255, 255));
	_pressLabel->setOpacity(150);
	_pressLabel->setPosition({cx, cy - 4.f});
	_mainLayer->addChild(_pressLabel);

	// Set (60 wide, GJ_button_01) and Remove (80 wide, GJ_button_06), both 0.7 scale, 28 tall, at y = bottom + 26
	auto setSpr = ButtonSprite::create("Set", 60, 0, 0.7f, true, GameToolbox::getTextureString("bigFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
	_setItem = MenuItemSpriteExtra::create(setSpr, [this](Node*) { commit(); });
	_setItem->setPosition({cx - 55.f, cy - 94.f});
	menu->addChild(_setItem);

	auto removeSpr = ButtonSprite::create("Remove", 80, 0, 0.7f, true, GameToolbox::getTextureString("bigFont.fnt"),
										  GameToolbox::getTextureString("GJ_button_06.png"), 28.f);
	_removeItem = MenuItemSpriteExtra::create(removeSpr, [this](Node*) { removeKey(); });
	_removeItem->setPosition({cx + 55.f, cy - 94.f});
	menu->addChild(_removeItem);

	// the key presses and releases (the popup owns the keyboard while it is up)
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) { onKeyPressed(e); };
	keys->onKeyReleased = [this](KeyboardEvent* e) { onKeyReleased(e); };
	getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);

	refresh();
}

// FUN_14044b270 (labels and buttons) with FUN_14044b3d0 (the conflict hint)
void KeybindCapturePopup::refresh()
{
	_pressLabel->setString(_armed ? "Press again to set" : "Press Keys...");
	_keyLabel->setString(_candidate ? GJKeybindManager::keyName(_candidate) : " ");
	_keyLabel->setVisible(_candidate != 0);
	_hintLabel->setString(conflictText());
	_setItem->setEnabled(_candidate != 0);
	_removeItem->setEnabled(!_isNew);
}

// FUN_14044b3d0: "Used by <action>, <action>" for the other actions that the picked key is bound to (the player-move
// actions and actions in a different non-zero group do not count); " " when none
std::string KeybindCapturePopup::conflictText() const
{
	if (!_candidate)
		return " ";
	const int group = _action > 0 ? _action / 10000 : 0;
	std::string names;
	const std::vector<int> actions = _source ? _source->actionsForKey(_candidate)
											 : GJKeybindManager::sharedState()->actionsForKey(_candidate);
	for (int other : actions)
	{
		if (other == _action || isUnlistedConflict(other))
			continue;
		const int otherGroup = other > 0 ? other / 10000 : 0;
		if (otherGroup != 0 && group != 0 && otherGroup != group)
			continue;
		names += (names.empty() ? "" : ", ") + GJKeybindManager::actionName(other);
	}
	return names.empty() ? " " : "Used by " + names;
}

// FUN_14044bd10: a press picks the key (with the modifiers held); a second press of the picked key sets it. Escape
// closes. Modifier keys alone are ignored.
void KeybindCapturePopup::onKeyPressed(KeyboardEvent* e)
{
	if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
	{
		close();
		return;
	}
	const int vk = GameToolbox::vkForKeyCode(e->getKeyCode());
	if (!vk || isModifierVk(vk))
		return;
	bool ctrl = false, alt = false, shift = false;
	GameToolbox::modifiersDown(ctrl, alt, shift);
	const int key = GJKeybindManager::keyWithModifiers(vk, ctrl, alt, shift);
	if (_armed && key == _candidate)
	{
		commit();
		return;
	}
	_candidate = key;
	_armed = false;
	refresh();
}

// FUN_14044bf80: releasing the picked key arms it, so the next press of it sets it
void KeybindCapturePopup::onKeyReleased(KeyboardEvent* e)
{
	const int vk = GameToolbox::vkForKeyCode(e->getKeyCode());
	if (_candidate && vk && vk == (_candidate & 0xffff))
	{
		_armed = true;
		refresh();
	}
}

// FUN_14044bae0 (Set): the picked key replaces the original one (when there was one), then the popup closes
void KeybindCapturePopup::commit()
{
	if (!_candidate)
		return;
	if (_source)
	{
		_source->setBind(_action, _candidate, _isNew ? 0 : _original);
		if (_onChanged) _onChanged();
		close();
		return;
	}
	if (!_delegate)
		return;
	_delegate->setBind(_action, _candidate, _isNew ? 0 : _original);
	close();
}

// FUN_14044bbb0 (Remove): the original key is dropped, then the popup closes
void KeybindCapturePopup::removeKey()
{
	if (_original && _source)
	{
		_source->removeBind(_action, _original);
		if (_onChanged) _onChanged();
	}
	else if (_original && _delegate)
		_delegate->removeBind(_action, _original);
	close();
}
