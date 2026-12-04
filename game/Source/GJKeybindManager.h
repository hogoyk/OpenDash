#pragma once
#include <map>
#include <string>
#include <vector>

#include "axmol/platform/PlatformDefine.h"   // AX_DLL (data a mod DLL imports)

// GJKeybindManager (2.209 0x3857e0): the bind table (many-to-many). A bind is a 32-bit key code: a Windows virtual key with Ctrl / Alt /
// Shift in bits 16-18, or a controller button 0x3e9-0x414. Actions: 0x2711.. gameplay, 0x4e21.. editor, 0x3e9.. volume.
class GJKeybindManager
{
public:
	static constexpr int kModCtrl = 0x10000;    // FUN_140385ab0 (2.209 0x385ab0): key | 0x10000 when Ctrl is held
	static constexpr int kModAlt = 0x20000;
	static constexpr int kModShift = 0x40000;

	struct ActionDef
	{
		int id;
		const char* name;
	};

	// ----- the action table -----
	static const std::vector<ActionDef>& actions();
	static std::string actionName(int action);              // FUN_140387640 (2.209 0x387640); "" when unknown
	static std::string categoryName(int action);            // the Keybinds pages: "Gameplay" (0x2711-0x27xx, volumes) / "Editor"
	static bool isEditorAction(int action);

	// the Keybinds tab of each action (2.209 DAT_1406ff4d0, ui209.cpp FUN_1403d52f0): 0 Gameplay, 1 Practice,
	// 2 Editor, 3 Tools, 4 View; -1 when no tab lists it. tabTable() is the full list in row order.
	struct TabEntry
	{
		int action;
		int tab;
	};
	static const std::vector<TabEntry>& tabTable();
	static int tabForAction(int action);

	// ----- key codes -----
	// the key code a press produces: the VK plus the modifiers held (controller codes take none, FUN_140385ab0)
	static int keyWithModifiers(int vk, bool ctrl, bool alt, bool shift);
	static bool isControllerKey(int key) { return key >= 0x3e9 && key <= 0x414; }
	// display text of a key code, exactly GD's FUN_140387120 (2.209 0x387120): "Ctrl+" "Alt+" "Shift+" then the key name
	static std::string keyName(int key);

	// ----- the bind table -----
	static GJKeybindManager* sharedState();

	void resetToDefaults();                                 // FUN_1403880b0: the default table (the GD defaults)
	void addKeyPair(int action, int key);                   // FUN_140386430: both directions, no duplicates
	void removeKeyPair(int action, int key);
	void clearAction(int action);                           // every key of one action
	bool hasKeyPair(int action, int key) const;
	std::vector<int> keysForAction(int action) const;        // in bind order
	std::vector<int> actionsForKey(int key) const;           // every action the key fires, in action-id order

	// LevelControlConfig: the level's gameplay binds while a level with custom controls plays (nullptr = the global table).
	// key -> the gameplay actions (0x2711-0x2716) it fires in that level; actionsForKey uses it instead of the global ones.
	static void setLevelOverride(const std::map<int, std::vector<int>>* gameplayBinds);
	static bool levelOverrideActive() { return s_levelOverride; }

	// ----- save / load (GameManager "GJKB_Binds") -----
	// text form: "<action hex>=<key hex>,<key hex>;" per action with binds (empty string = no binds at all)
	std::string serialize() const;
	void deserialize(const std::string& text);

private:
	GJKeybindManager();
	static AX_DLL std::map<int, std::vector<int>> s_levelGameplayBinds;
	static AX_DLL bool s_levelOverride;
	std::map<int, std::vector<int>> _keysByAction;          // action -> its keys (GD 0x78 map)
	std::map<int, std::vector<int>> _actionsByKey;          // key -> its actions (GD 0x38 map)
};
