#pragma once
#include <functional>
#include <string>

#include "PopupLayer.h"
#include "axmol/base/KeyboardEvent.h"
#include "TabbedPopupLayer.h"

class BindSource;
class GDMenu;
class GDTextInput;
class MenuItemSpriteExtra;
namespace ax
{
	class Label;
	namespace ui
	{
		class ScrollView;
		class Scale9Sprite;
	}
}

// The Keybinds screen of GD 2.209 (KeybindingsLayer : TabbedPopupLayer, create 0x3d5680). Not ported: controller rows,
// GD's scroll-layer internals (a ui::ScrollView stands in) and Export / Import (a notice is shown instead).
class KeybindingsLayer : public TabbedPopupLayer
{
public:
	static KeybindingsLayer* create();

	// InputCaptureDelegate side (GD vslots +0x18 / +0x20 of the layer the capture popup was opened from): bind a key
	// to an action, and remove one of its binds. Both save the bind table and redraw the rows.
	void setBind(int action, int key, int replacedKey);
	void removeBind(int action, int key);

	// GD vslot +0x4d0 (FUN_1403d5630): opens KeybindCapturePopup for an action; replacedKey 0 binds a new key ("+").
	void openCapture(int action, int replacedKey);
	// The "Settings" button (GD FUN_1403d5770): KeybindingsSettingsPopup.
	void openSettings();
	// Reset: every bind back to the GD defaults (GD FUN_1403880b0), saved and redrawn
	void resetAll();

	void onClose() override;

protected:
	void onTabSelected(int tab, bool selected) override;

private:
	bool init();
	void showPage(int tab);                     // GD FUN_1403d4d20: selects a tab, rebuilds its rows
	void buildRows(int tab);                    // GD FUN_1403d3c90
	void onSearchTextChanged();                 // GD FUN_1403d59c0
	bool searchMatches(int action, const std::string& text) const;   // GD FUN_1403d52f0 / FUN_1403d2820
	bool controllerConnected() const { return false; }   // GD CCApplication +0xd1
	bool isConflict(int action, int key) const;  // GD FUN_1403d3c90 first loop (another action with the same key)
	static void saveBinds();                    // GameManager save (GJKB_Binds)

	ax::ui::ScrollView* _scroll = nullptr;      // GD 0x460
	ax::Node* _rows = nullptr;                  // the rows, inside the scroll's inner container
	GDMenu* _rowMenu = nullptr;                 // GD 0x468: the row buttons
	GDTextInput* _search = nullptr;             // GD 0x448 (CCTextInputNode "Search...")
	ax::ui::Scale9Sprite* _searchBg = nullptr;  // GD 0x450
	MenuItemSpriteExtra* _searchBtn = nullptr;  // GD 0x458
	int _searchTab = 5;                         // GD 0x498: the "S" tab
	std::string _lastSearch;                    // GD 0x488: the text the rows were last built for
};

// KeybindingsSettingsPopup (GD 2.209 0x3d72c0.., FLAlertLayer: create FUN_1403d5770, init FUN_1403d63c0, ui209.cpp 14977-15045 and
// 15534-15677): Export / Import / Reset (built from KeybindingsLayer vslot +0x4e0: GJ_button_02 / 01 / 06) and a close button.
class KeybindingsSettingsPopup : public PopupLayer
{
public:
	static KeybindingsSettingsPopup* create(KeybindingsLayer* owner);

	void setup() override;

private:
	void exportBinds();   // GD FUN_1403d69c0
	void importBinds();   // GD FUN_1403d6b80
	void resetBinds();    // GD FUN_1403d71a0 (confirm, then FUN_1403d72c0 -> reset)

	KeybindingsLayer* _owner = nullptr;
};

// KeybindCapturePopup (GD 2.209 create FUN_14044af50, init FUN_14044a180, keys FUN_14044bd10 / FUN_14044bf80, Set FUN_14044bae0,
// Remove FUN_14044bbb0): first press picks the key, release arms it, the next press sets it. Controller variant (kind 1) not ported.
class KeybindCapturePopup : public PopupLayer
{
public:
	static KeybindCapturePopup* create(KeybindingsLayer* delegate, int action, int key);
	// a capture on any bind table (the level's keyboard / controller editor): Set / Remove edit the source and call onChanged
	static KeybindCapturePopup* create(BindSource* source, int action, int key, std::function<void()> onChanged);
	// opens the popup for one row key (key) or for a new bind ("+", key 0)
	static void open(KeybindingsLayer* delegate, int action, int key);

	void setup() override;

private:
	void refresh();
	std::string conflictText() const;
	void onKeyPressed(ax::KeyboardEvent* e);
	void onKeyReleased(ax::KeyboardEvent* e);
	void commit();      // Set
	void removeKey();   // Remove

	KeybindingsLayer* _delegate = nullptr;
	BindSource* _source = nullptr;          // the table being edited when not the global one
	std::function<void()> _onChanged;
	int _action = 0;
	int _original = 0;      // GD +0x404: the key being replaced (0 = a new bind)
	int _candidate = 0;     // GD +0x408: the key picked by the last press (with its modifiers)
	bool _isNew = true;     // GD +0x40c
	bool _armed = false;    // GD +0x40d: the picked key was released, the next press sets it
	ax::Label* _keyLabel = nullptr;     // GD 0x430: the picked key
	ax::Label* _hintLabel = nullptr;    // GD 0x440: the conflict hint
	ax::Label* _pressLabel = nullptr;   // GD 0x438: "Press Keys..." / "Press again to set"
	MenuItemSpriteExtra* _setItem = nullptr;     // GD 0x448
	MenuItemSpriteExtra* _removeItem = nullptr;  // GD 0x450
};
