#pragma once
#include <string>

#include "BindSource.h"
#include "PopupLayer.h"

class GDMenu;
class LevelKeybindSet;
namespace ax
{
	class Label;
	class Node;
}

// LevelBindingsLayer (GD 2.2091 Android 0xcf0d90 init): "Custom Keyboard / Controller Controls" editor for one LevelKeybindSet of the draft
// (the six gameplay actions 0x2711-0x2716). Capturing a controller code needs a controller, so only Remove works in the controller variant.
class LevelBindingsLayer : public PopupLayer
{
public:
	// LevelBindingsLayer::create (0xcf0e04): the layer is autoreleased, shown by the caller
	static LevelBindingsLayer* create(LevelKeybindSet* set, bool controller);
	bool init(LevelKeybindSet* set, bool controller);
	~LevelBindingsLayer() override;

	void onKeyBack() override { onClose(nullptr); }
	void openSettings();                          // the Settings button (GJ_optionsBtn02): the Keybind Settings popup

private:
	void rebuildRows();                           // LevelBindingsLayer vslot 0x518 (rebuildContent)
	void openBindingEditor(int action, int key);  // 0xcf0b1c: a key of the row (key) or a new bind (0)
	void showToast(const std::string& text);      // TextAlertPopup, z 100
	void onClose(ax::Node* sender);               // 0xcf1700
	void onCopy(ax::Node* sender);                // 0xcf13ec
	void onPaste(ax::Node* sender);               // 0xcf1b58
	void onReset(ax::Node* sender);               // 0xcf174c
	void onApplyGlobal(ax::Node* sender);         // 0xcf18b4 ("Paste Global")
	void onClear(ax::Node* sender);               // 0xcf1a0c

	LevelKeybindSet* _set = nullptr;              // GD +0x4a8
	bool _controller = false;                     // GD +0x4b0
	bool _opened = false;                         // GD +0x4b1: init finished
	BindSource* _source = nullptr;
	ax::Node* _rows = nullptr;
	GDMenu* _buttonMenu = nullptr;
};
