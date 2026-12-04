#include "GJKeybindManager.h"

#include <algorithm>

#include "fmt/format.h"

// Tables transcribed from the 2.209 decomp (see the comment above each): the action names, the default binds,
// the controller key names and the virtual-key names.
struct KeyName
{
	int key;
	const char* name;
};
struct DefaultBind
{
	int key;
	int action;
};
using ActionDef = GJKeybindManager::ActionDef;

// action id -> display name (FUN_140387640, 2.209 0x387640)
static const ActionDef kActions[] = {
	{0x3e9, "Music Volume Up"},
	{0x3ea, "Music Volume Down"},
	{0x3ec, "SFX Volume Up"},
	{0x3ed, "SFX Volume Down"},
	{0x2711, "Jump P1"},
	{0x2712, "Jump P2"},
	{0x2713, "Move Left P1"},
	{0x2714, "Move Right P1"},
	{0x2715, "Move Left P2"},
	{0x2716, "Move Right P2"},
	{0x2717, "Place Checkpoint"},
	{0x2718, "Delete Checkpoint"},
	{0x2719, "Pause"},
	{0x271a, "Restart Level"},
	{0x271b, "Full Reset"},
	{0x271c, "Practice Hitboxes"},
	{0x271d, "Practice Mode"},
	{0x2720, "Start Pos: Previous"},
	{0x2721, "Start Pos: Next"},
	{0x2722, "Start Pos: None"},
	{0x2723, "Auto-Checkpoints"},
	{0x2724, "Platformer Checkpoints"},
	{0x2725, "Ignore Damage"},
	{0x2726, "Time Speed: Up"},
	{0x2727, "Time Speed: Down"},
	{0x2728, "Hitbox On Death"},
	{0x2729, "All Death Markers"},
	{0x272a, "Global Death Markers"},
	{0x272b, "Local Death Markers"},
	{0x272c, "Death Marker Labels"},
	{0x272e, "Live Death Markers"},
	{0x272f, "Hitbox Trail"},
	{0x2730, "Trail On Death"},
	{0x4e21, "Undo"},
	{0x4e22, "Redo"},
	{0x4e23, "Copy"},
	{0x4e24, "Paste"},
	{0x4e25, "Duplicate"},
	{0x4e26, "Deselect All"},
	{0x4e27, "Save Pos 0"},
	{0x4e28, "Save Pos 1"},
	{0x4e29, "Save Pos 2"},
	{0x4e2a, "Save Pos 3"},
	{0x4e2b, "Save Pos 4"},
	{0x4e2c, "Save Pos 5"},
	{0x4e2d, "Save Pos 6"},
	{0x4e2e, "Save Pos 7"},
	{0x4e2f, "Save Pos 8"},
	{0x4e30, "Save Pos 9"},
	{0x4e31, "Load Pos 0"},
	{0x4e32, "Load Pos 1"},
	{0x4e33, "Load Pos 2"},
	{0x4e34, "Load Pos 3"},
	{0x4e35, "Load Pos 4"},
	{0x4e36, "Load Pos 5"},
	{0x4e37, "Load Pos 6"},
	{0x4e38, "Load Pos 7"},
	{0x4e39, "Load Pos 8"},
	{0x4e3a, "Load Pos 9"},
	{0x4e3b, "Create Mode"},
	{0x4e3c, "Edit Mode"},
	{0x4e3d, "Delete Mode"},
	{0x4e3e, "View Mode"},
	{0x4e3f, "Zoom In"},
	{0x4e40, "Zoom Out"},
	{0x4e41, "Move View Up"},
	{0x4e42, "Move View Down"},
	{0x4e43, "Delete Selected"},
	{0x4e44, "Transform"},
	{0x4e45, "Flip X"},
	{0x4e46, "Flip Y"},
	{0x4e47, "Rotate CCW"},
	{0x4e48, "Rotate CW"},
	{0x4e49, "Move Left"},
	{0x4e4a, "Move Right"},
	{0x4e4b, "Move Up"},
	{0x4e4c, "Move Down"},
	{0x4e4d, "Move Left Small"},
	{0x4e4e, "Move Right Small"},
	{0x4e4f, "Move Up Small"},
	{0x4e50, "Move Down Small"},
	{0x4e51, "Rotate"},
	{0x4e52, "Free Move"},
	{0x4e53, "Swipe"},
	{0x4e54, "Snap"},
	{0x4e55, "Playback"},
	{0x4e56, "Preview Lock"},
	{0x4e57, "Preview Unlock"},
	{0x4e58, "Preview Mode"},
	{0x4e59, "Particle Icons"},
	{0x4e5a, "Show Hitboxes"},
	{0x4e5b, "Hide Invisible"},
	{0x4e5c, "Link Mode"},
	{0x4e5d, "Trace In"},
	{0x4e5e, "Trace Out"},
	{0x4e5f, "Group Up"},
	{0x4e60, "Group Down"},
	{0x4e61, "Target ID Up"},
	{0x4e62, "Target ID Down"},
	{0x4e63, "Editor Pause"},
	{0x4e64, "Playtest"},
	{0x4e65, "Spacebar"},
	{0x4e66, "Rotate CCW 45"},
	{0x4e67, "Rotate CW 45"},
	{0x4e68, "Rotate Snap"},
	{0x4e69, "Show Scale"},
	{0x4e6a, "Show Scale XY"},
	{0x4e6e, "Edit Object"},
	{0x4e6f, "Edit Group"},
	{0x4e70, "Edit Special"},
	{0x4e71, "Copy Values"},
	{0x4e72, "Paste State"},
	{0x4e73, "Paste Color"},
	{0x4e74, "Grid Size: Cycle Up"},
	{0x4e75, "Grid Size: Cycle Down"},
	{0x4e76, "Save Level"},
	{0x4e77, "Pause Playtest"},
	{0x4e78, "Build Helper"},
	{0x4e79, "Create Loop"},
	{0x4e7a, "Distribute X"},
	{0x4e7b, "Distribute Y"},
	{0x4e7c, "Select All"},
	{0x4e7d, "Select All Left"},
	{0x4e7e, "Select All Right"},
	{0x4e7f, "Move Left 1/2"},
	{0x4e80, "Move Right 1/2"},
	{0x4e81, "Move Up 1/2"},
	{0x4e82, "Move Down 1/2"},
	{0x4e83, "Move Left 1/4"},
	{0x4e84, "Move Right 1/4"},
	{0x4e85, "Move Up 1/4"},
	{0x4e86, "Move Down 1/4"},
	{0x4e87, "Move Left Tiny"},
	{0x4e88, "Move Right Tiny"},
	{0x4e89, "Move Up Tiny"},
	{0x4e8a, "Move Down Tiny"},
	{0x4e8b, "Move Left Big"},
	{0x4e8c, "Move Right Big"},
	{0x4e8d, "Move Up Big"},
	{0x4e8e, "Move Down Big"},
	{0x4e90, "Prev Build Tab"},
	{0x4e91, "Next Build Tab"},
	{0x4e92, "Scroll Up"},
	{0x4e93, "Scroll Down"},
	{0x4e94, "Hide UI"},
	{0x4e95, "Next Move Step"},
	{0x4e96, "Grid Size: Toggle"},
	{0x4e97, "Open Command Menu"},
	{0x4e98, "Align X"},
	{0x4e99, "Align Y"},
	{0x4e9a, "Create Gradient"},
	{0x4e9b, "Regroup"},
	{0x4e9c, "New Group X"},
	{0x4e9d, "New Group Y"},
	{0x4e9e, "Copy + Color"},
	{0x4e9f, "Paste + Color"},
	{0x4ea0, "Create Extras"},
	{0x4ea1, "Unlock Layers"},
	{0x4ea2, "Reset Unused Colors"},
	{0x4ea3, "Uncheck Portals"},
	{0x4ea4, "Edit Color"},
	{0x4ea5, "Go To Layer"},
	{0x4ea6, "Go To Base Layer"},
	{0x4ea7, "Go To Free Layer"},
	{0x4ea8, "Lock Layer"},
	{0x4ea9, "Group Sticky"},
	{0x4eaa, "Ungroup Sticky"},
	{0x4eac, "Find Object"},
	{0x4ead, "Reset Filter"},
	{0x4eae, "Delete Selected Type"},
	{0x4eaf, "New Custom Item"},
	{0x4eb0, "Export Level"},
	{0x4eb1, "Grid Size: +1"},
	{0x4eb2, "Grid Size: -1"},
	{0x4eb3, "Warp: Lock Scale"},
	{0x4eb4, "Warp: Opposite Anchor"},
	{0x4eb5, "Warp: Grid Snap"},
	{0x4eb6, "Warp: Free Rotate"},
	{0x4eb7, "Open Keybindings"},
	{0x4eb8, "Open Editor SFX"},
	{0x4eb9, "LDM"},
	{0x4eba, "Preview Anims"},
	{0x4ebb, "Preview Particles"},
	{0x4ebc, "Preview Shaders"},
	{0x4ebd, "Show Ground"},
	{0x4ebe, "Object Info"},
	{0x4ebf, "Show Grid"},
	{0x4ec0, "Select Filter"},
	{0x4ec1, "Ignore Damage"},
	{0x4ec2, "Effect Lines"},
	{0x4ec3, "Duration Lines"},
	{0x4ec4, "Song Guidelines"},
	{0x4ec5, "BPM Lines"},
	{0x4ec6, "Keyframe Lines"},
	{0x4ec7, "Local Death Markers"},
	{0x4ec8, "Global Death Markers"},
	{0x4ec9, "Death Marker Labels"},
	{0x4eca, "Group ID Filter"},
	{0x4ecb, "Color Filter"},
	{0x4ecc, "Find Next"},
	{0x4ecd, "Find Previous"},
	{0x4ece, "Move Left Selected"},
	{0x4ecf, "Move Right Selected"},
	{0x4ed0, "Move Up Selected"},
	{0x4ed1, "Move Down Selected"},
	{0x4ed2, "Move Left Custom"},
	{0x4ed3, "Move Right Custom"},
	{0x4ed4, "Move Up Custom"},
	{0x4ed5, "Move Down Custom"},
	{0x4ed6, "Warp: Anchor Snap"},
	{0x4ed7, "Live Trace In"},
	{0x4ed8, "Live Trace Out"},
	{0x4ed9, "Center On Selection"},
};

// default binds (FUN_1403880b0, 2.209 0x3880b0): key, action
static const DefaultBind kDefaultBinds[] = {
	{0x20, 0x2711},  // Jump P1
	{0x57, 0x2711},  // Jump P1
	{0x3e9, 0x2711},  // Jump P1
	{0x3f5, 0x2711},  // Jump P1
	{0x26, 0x2712},  // Jump P2
	{0x3f7, 0x2712},  // Jump P2
	{0x3ea, 0x2712},  // Jump P2
	{0x41, 0x2713},  // Move Left P1
	{0x401, 0x2713},  // Move Left P1
	{0x409, 0x2713},  // Move Left P1
	{0x44, 0x2714},  // Move Right P1
	{0x403, 0x2714},  // Move Right P1
	{0x40b, 0x2714},  // Move Right P1
	{0x25, 0x2715},  // Move Left P2
	{0x402, 0x2715},  // Move Left P2
	{0x40a, 0x2715},  // Move Left P2
	{0x411, 0x2715},  // Move Left P2
	{0x27, 0x2716},  // Move Right P2
	{0x404, 0x2716},  // Move Right P2
	{0x40c, 0x2716},  // Move Right P2
	{0x413, 0x2716},  // Move Right P2
	{0x5a, 0x2717},  // Place Checkpoint
	{0x3ef, 0x2717},  // Place Checkpoint
	{0x58, 0x2718},  // Delete Checkpoint
	{0x3eb, 0x2718},  // Delete Checkpoint
	{0x3f1, 0x2719},  // Pause
	{0x3f2, 0x2719},  // Pause
	{0x52, 0x271a},  // Restart Level
	{0x10052, 0x271b},  // Full Reset
	{0x50, 0x271c},  // Practice Hitboxes
	{0x1005a, 0x4e21},  // Undo
	{0x5005a, 0x4e22},  // Redo
	{0x10043, 0x4e23},  // Copy
	{0x10056, 0x4e24},  // Paste
	{0x10044, 0x4e25},  // Duplicate
	{0x20044, 0x4e26},  // Deselect All
	{0x10030, 0x4e27},  // Save Pos 0
	{0x10031, 0x4e28},  // Save Pos 1
	{0x10032, 0x4e29},  // Save Pos 2
	{0x10033, 0x4e2a},  // Save Pos 3
	{0x10034, 0x4e2b},  // Save Pos 4
	{0x10035, 0x4e2c},  // Save Pos 5
	{0x10036, 0x4e2d},  // Save Pos 6
	{0x10037, 0x4e2e},  // Save Pos 7
	{0x10038, 0x4e2f},  // Save Pos 8
	{0x10039, 0x4e30},  // Save Pos 9
	{0x20030, 0x4e31},  // Load Pos 0
	{0x20031, 0x4e32},  // Load Pos 1
	{0x20032, 0x4e33},  // Load Pos 2
	{0x20033, 0x4e34},  // Load Pos 3
	{0x20034, 0x4e35},  // Load Pos 4
	{0x20035, 0x4e36},  // Load Pos 5
	{0x20036, 0x4e37},  // Load Pos 6
	{0x20037, 0x4e38},  // Load Pos 7
	{0x20038, 0x4e39},  // Load Pos 8
	{0x20039, 0x4e3a},  // Load Pos 9
	{0x31, 0x4e3b},  // Create Mode
	{0x32, 0x4e3c},  // Edit Mode
	{0x33, 0x4e3d},  // Delete Mode
	{0x34, 0x4e3e},  // View Mode
	{0x400bb, 0x4e3f},  // Zoom In
	{0x400bd, 0x4e40},  // Zoom Out
	{0xbb, 0x4e41},  // Move View Up
	{0xbd, 0x4e42},  // Move View Down
	{0x2e, 0x4e43},  // Delete Selected
	{0x10054, 0x4e44},  // Transform
	{0x20051, 0x4e45},  // Flip X
	{0x20045, 0x4e46},  // Flip Y
	{0x51, 0x4e47},  // Rotate CCW
	{0x45, 0x4e48},  // Rotate CW
	{0x41, 0x4e49},  // Move Left
	{0x44, 0x4e4a},  // Move Right
	{0x57, 0x4e4b},  // Move Up
	{0x53, 0x4e4c},  // Move Down
	{0x40041, 0x4e4d},  // Move Left Small
	{0x40044, 0x4e4e},  // Move Right Small
	{0x40057, 0x4e4f},  // Move Up Small
	{0x40053, 0x4e50},  // Move Down Small
	{0x52, 0x4e51},  // Rotate
	{0x46, 0x4e52},  // Free Move
	{0x54, 0x4e53},  // Swipe
	{0x47, 0x4e54},  // Snap
	{0x40047, 0x4e96},  // Grid Size: Toggle
	{0x10047, 0x4e74},  // Grid Size: Cycle Up
	{0x50047, 0x4e75},  // Grid Size: Cycle Down
	{0x1000d, 0x4e55},  // Playback
	{0x70, 0x4e56},  // Preview Lock
	{0x71, 0x4e57},  // Preview Unlock
	{0x72, 0x4e58},  // Preview Mode
	{0x73, 0x4e59},  // Particle Icons
	{0x74, 0x4e5a},  // Show Hitboxes
	{0x75, 0x4e5b},  // Hide Invisible
	{0x76, 0x4e5c},  // Link Mode
	{0x77, 0x4e5d},  // Trace In
	{0x78, 0x4e5e},  // Trace Out
	{0x27, 0x4e5f},  // Group Up
	{0x25, 0x4e60},  // Group Down
	{0x20026, 0x4e61},  // Target ID Up
	{0x20028, 0x4e62},  // Target ID Down
	{0xd, 0x4e64},  // Playtest
	{0x3f1, 0x4e64},  // Playtest
	{0x20, 0x4e65},  // Spacebar
	{0x10053, 0x4e76},  // Save Level
	{0x50053, 0x4eb0},  // Export Level
};

// controller key codes (FUN_140387120 switch, 2.209 0x387120)
static const KeyName kControllerNames[] = {
	{0x3e9, "CA"},
	{0x3ea, "C2A"},
	{0x3eb, "CB"},
	{0x3ec, "C2B"},
	{0x3ed, "CY"},
	{0x3ee, "C2Y"},
	{0x3ef, "CX"},
	{0x3f0, "C2X"},
	{0x3f1, "CStart"},
	{0x3f2, "C2Start"},
	{0x3f3, "CBack"},
	{0x3f4, "C2Back"},
	{0x3f5, "CRB"},
	{0x3f6, "C2RB"},
	{0x3f7, "CLB"},
	{0x3f8, "C2LB"},
	{0x3f9, "CRT"},
	{0x3fa, "C2RT"},
	{0x3fb, "CLT"},
	{0x3fc, "C2LT"},
	{0x3fd, "CUp"},
	{0x3fe, "C2Up"},
	{0x3ff, "CDown"},
	{0x400, "C2Down"},
	{0x401, "CLeft"},
	{0x402, "C2Left"},
	{0x403, "CRight"},
	{0x404, "C2Right"},
	{0x405, "CLUp"},
	{0x406, "C2LUp"},
	{0x407, "CLDown"},
	{0x408, "C2LDown"},
	{0x409, "CLLeft"},
	{0x40a, "C2LLeft"},
	{0x40b, "CLRight"},
	{0x40c, "C2LRight"},
	{0x40d, "CRUp"},
	{0x40e, "C2RUp"},
	{0x40f, "CRDown"},
	{0x410, "C2RDown"},
	{0x411, "CRLeft"},
	{0x412, "C2RLeft"},
	{0x413, "CRRight"},
	{0x414, "C2RRight"},
};

// VK names (CCKeyboardDispatcher::keyToString, 2.206 IDA gd-ida-decomp.cpp:903117)
static const KeyName kVkNames[] = {
	{8, "Backspace"},
	{9, "Tab"},
	{12, "Clear"},
	{13, "Enter"},
	{16, "Shift"},
	{17, "Control"},
	{18, "Alt"},
	{19, "Pause"},
	{20, "CapsLock"},
	{27, "Escape"},
	{32, "Space"},
	{33, "PageUp"},
	{34, "PageDown"},
	{36, "Home"},
	{37, "Left"},
	{39, "Right"},
	{40, "Down"},
	{42, "Print"},
	{44, "PrintScreen"},
	{45, "Insert"},
	{47, "Help"},
	{48, "0"},
	{65, "A"},
	{66, "B"},
	{68, "D"},
	{69, "E"},
	{71, "G"},
	{73, "I"},
	{74, "J"},
	{76, "L"},
	{77, "M"},
	{80, "P"},
	{82, "R"},
	{84, "T"},
	{87, "W"},
	{88, "X"},
	{90, "Z"},
	{91, "LeftWindowsKey"},
	{93, "ApplicationsKey"},
	{95, "Sleep"},
	{96, "NumPad0"},
	{97, "NumPad1"},
	{99, "NumPad3"},
	{100, "NumPad4"},
	{102, "NumPad6"},
	{103, "NumPad7"},
	{105, "NumPad9"},
	{107, "Add"},
	{108, "Separator"},
	{110, "Decimal"},
	{111, "Divide"},
	{113, "F2"},
	{114, "F3"},
	{116, "F5"},
	{118, "F7"},
	{119, "F8"},
	{121, "F10"},
	{123, "F12"},
	{124, "F13"},
	{126, "F15"},
	{128, "F17"},
	{129, "F18"},
	{131, "F20"},
	{132, "F21"},
	{134, "F23"},
	{135, "F24"},
	{144, "Numlock"},
	{145, "ScrollLock"},
	{160, "LeftShift"},
	{161, "RightShift"},
	{162, "LeftControl"},
	{164, "LeftMenu"},
	{165, "RightMenu"},
	{167, "BrowserForward"},
	{168, "BrowserRefresh"},
	{170, "BrowserSearch"},
	{172, "BrowserHome"},
	{173, "VolumeMute"},
	{175, "VolumeUp"},
	{176, "NextTrack"},
	{178, "StopMedia"},
	{179, "PlayPause"},
	{181, "SelectMedia"},
	{183, "LaunchApp2"},
	{184, "OEMPlus"},
	{186, "OEM1"},
	{188, ","},
	{189, "-"},
	{191, "OEM2"},
	{192, "OEM3"},
	{219, "OEM4"},
	{220, "OEM5"},
	{222, "OEM7"},
	{223, "OEM8"},
	{226, "<"},
	{229, "Process"},
	{231, "Packet"},
	{246, "Attn"},
	{247, "CrSel"},
	{248, "ExSel"},
	{250, "Play"},
	{251, "Zoom"},
	{253, "PA1"},
	{254, "OEMClear"},
	{283, "ArrowUp"},
	{284, "ArrowDown"},
	{285, "ArrowLeft"},
	{286, "ArrowRight"},
	{1001, "Controller_A"},
	{1003, "Controller_B"},
	{1005, "Controller_Y"},
	{1007, "Controller_X"},
	{1009, "Controller_Start"},
	{1011, "Controller_Back"},
	{1013, "Controller_RB"},
	{1015, "Controller_LB"},
	{1017, "Controller_RT"},
	{1019, "Controller_LT"},
	{1021, "Controller_Up"},
	{1023, "Controller_Down"},
	{1025, "Controller_Left"},
	{1027, "Controller_Right"},
};

// action -> Keybinds tab (2.209 DAT_1406ff4d0, RVA 0x6ff4d0): tabs 0 Gameplay .. 4 View, rows in this table's order; the
// search tab lists every entry. 0x4e63 "Editor Pause" has no tab, so it is never listed.
static const GJKeybindManager::TabEntry kTabTable[] = {
	{0x2711,0}, {0x2712,0}, {0x2713,0}, {0x2714,0}, {0x2715,0}, {0x2716,0}, {0x2719,0}, {0x271a,0},
	{0x271b,0}, {0x2729,0}, {0x272a,0}, {0x272b,0}, {0x272c,0}, {0x272e,0}, {0x3e9,0}, {0x3ea,0},
	{0x3ec,0}, {0x3ed,0}, {0x2717,1}, {0x2718,1}, {0x271c,1}, {0x271d,1}, {0x2723,1}, {0x2724,1},
	{0x2725,1}, {0x2728,1}, {0x272f,1}, {0x2730,1}, {0x2720,1}, {0x2721,1}, {0x2722,1}, {0x2726,1},
	{0x2727,1}, {0x4e21,2}, {0x4e22,2}, {0x4e23,2}, {0x4e24,2}, {0x4e25,2}, {0x4e26,2}, {0x4e43,2},
	{0x4e3b,2}, {0x4e3c,2}, {0x4e3d,2}, {0x4e3e,2}, {0x4e64,2}, {0x4e55,2}, {0x4e65,2}, {0x4e76,2},
	{0x4eb0,2}, {0x4e77,2}, {0x4e71,2}, {0x4e72,2}, {0x4e73,2}, {0x4e6e,2}, {0x4e6f,2}, {0x4e70,2},
	{0x4e61,2}, {0x4e62,2}, {0x4e7c,2}, {0x4e7d,2}, {0x4e7e,2}, {0x4ed9,2}, {0x4e78,2}, {0x4e79,2},
	{0x4e9a,2}, {0x4e9b,2}, {0x4e9c,2}, {0x4e9d,2}, {0x4e9e,2}, {0x4e9f,2}, {0x4ea0,2}, {0x4ea1,2},
	{0x4ea2,2}, {0x4ea3,2}, {0x4e90,2}, {0x4e91,2}, {0x4e95,2}, {0x4e97,2}, {0x4ea4,2}, {0x4ea5,2},
	{0x4ea6,2}, {0x4ea7,2}, {0x4ea8,2}, {0x4ea9,2}, {0x4eaa,2}, {0x4eac,2}, {0x4ecc,2}, {0x4ecd,2},
	{0x4ead,2}, {0x4eca,2}, {0x4ecb,2}, {0x4e5f,2}, {0x4e60,2}, {0x4eae,2}, {0x4eaf,2}, {0x4eb7,2},
	{0x4eb8,2}, {0x4e44,3}, {0x4e47,3}, {0x4e48,3}, {0x4e66,3}, {0x4e67,3}, {0x4e68,3}, {0x4e45,3},
	{0x4e46,3}, {0x4e69,3}, {0x4e6a,3}, {0x4eb3,3}, {0x4eb4,3}, {0x4eb5,3}, {0x4eb6,3}, {0x4ed6,3},
	{0x4e51,3}, {0x4e52,3}, {0x4e53,3}, {0x4e54,3}, {0x4e5c,3}, {0x4e98,3}, {0x4e99,3}, {0x4e7a,3},
	{0x4e7b,3}, {0x4e49,3}, {0x4e4a,3}, {0x4e4b,3}, {0x4e4c,3}, {0x4e4d,3}, {0x4e4e,3}, {0x4e4f,3},
	{0x4e50,3}, {0x4e87,3}, {0x4e88,3}, {0x4e89,3}, {0x4e8a,3}, {0x4e7f,3}, {0x4e80,3}, {0x4e81,3},
	{0x4e82,3}, {0x4e83,3}, {0x4e84,3}, {0x4e85,3}, {0x4e86,3}, {0x4e8b,3}, {0x4e8c,3}, {0x4e8d,3},
	{0x4e8e,3}, {0x4ece,3}, {0x4ecf,3}, {0x4ed0,3}, {0x4ed1,3}, {0x4ed2,3}, {0x4ed3,3}, {0x4ed4,3},
	{0x4ed5,3}, {0x4e96,3}, {0x4e74,3}, {0x4e75,3}, {0x4eb1,3}, {0x4eb2,3}, {0x4e56,4}, {0x4e57,4},
	{0x4e58,4}, {0x4e5a,4}, {0x4e59,4}, {0x4e5b,4}, {0x4eb9,4}, {0x4eba,4}, {0x4ebb,4}, {0x4ebc,4},
	{0x4ebd,4}, {0x4ebe,4}, {0x4ebf,4}, {0x4ec0,4}, {0x4ec1,4}, {0x4ec2,4}, {0x4ec3,4}, {0x4ec4,4},
	{0x4ec5,4}, {0x4ec6,4}, {0x4ec7,4}, {0x4ec8,4}, {0x4ec9,4}, {0x4e5d,4}, {0x4e5e,4}, {0x4ed7,4},
	{0x4ed8,4}, {0x4e94,4}, {0x4e3f,4}, {0x4e40,4}, {0x4e92,4}, {0x4e93,4}, {0x4e41,4}, {0x4e42,4},
	{0x4e27,4}, {0x4e28,4}, {0x4e29,4}, {0x4e2a,4}, {0x4e2b,4}, {0x4e2c,4}, {0x4e2d,4}, {0x4e2e,4},
	{0x4e2f,4}, {0x4e30,4}, {0x4e31,4}, {0x4e32,4}, {0x4e33,4}, {0x4e34,4}, {0x4e35,4}, {0x4e36,4},
	{0x4e37,4}, {0x4e38,4}, {0x4e39,4}, {0x4e3a,4},
};

const std::vector<GJKeybindManager::TabEntry>& GJKeybindManager::tabTable()
{
	static const std::vector<TabEntry> list(std::begin(kTabTable), std::end(kTabTable));
	return list;
}

int GJKeybindManager::tabForAction(int action)
{
	for (const auto& e : tabTable())
		if (e.action == action)
			return e.tab;
	return -1;
}

const std::vector<GJKeybindManager::ActionDef>& GJKeybindManager::actions()
{
	static const std::vector<ActionDef> list(std::begin(kActions), std::end(kActions));
	return list;
}

std::string GJKeybindManager::actionName(int action)
{
	for (const auto& a : kActions)
		if (a.id == action)
			return a.name;
	return "";
}

bool GJKeybindManager::isEditorAction(int action)
{
	return action >= 0x4e21;
}

std::string GJKeybindManager::categoryName(int action)
{
	return isEditorAction(action) ? "Editor" : "Gameplay";
}

int GJKeybindManager::keyWithModifiers(int vk, bool ctrl, bool alt, bool shift)
{
	// FUN_140385ab0 (2.209 0x385ab0): controller codes never take modifiers
	if (isControllerKey(vk))
		return vk;
	int key = vk;
	if (ctrl)
		key |= kModCtrl;
	if (alt)
		key |= kModAlt;
	if (shift)
		key |= kModShift;
	return key;
}

// US-layout text of the OEM punctuation keys (GD asks ToUnicodeEx for these, FUN_140387120 2.209 0x387120)
static const char* oemKeyText(int vk)
{
	switch (vk)
	{
	case 0xba: return ";";
	case 0xbb: return "=";
	case 0xbc: return ",";
	case 0xbd: return "-";
	case 0xbe: return ".";
	case 0xbf: return "/";
	case 0xc0: return "`";
	case 0xdb: return "[";
	case 0xdc: return "\\";
	case 0xdd: return "]";
	case 0xde: return "'";
	}
	return nullptr;
}

std::string GJKeybindManager::keyName(int key)
{
	std::string name;
	if (key & kModCtrl)
		name += "Ctrl+";
	if (key & kModAlt)
		name += "Alt+";
	if (key & kModShift)
		name += "Shift+";
	const int vk = key & 0xffff;
	if (isControllerKey(vk))
	{
		for (const auto& k : kControllerNames)
			if (k.key == vk)
				return name + k.name;
	}
	if (vk >= 0x41 && vk <= 0x5a)   // letters: the layout character, upper-cased
		return name + static_cast<char>(vk);
	if (vk >= 0x30 && vk <= 0x39)   // digits
		return name + static_cast<char>(vk);
	if (const char* oem = oemKeyText(vk))
		return name + oem;
	for (const auto& k : kVkNames)
		if (k.key == vk)
			return name + k.name;
	return name + "?";   // keyToString returned null (FUN_140387120: lVar8 = 1, "?")
}

GJKeybindManager* GJKeybindManager::sharedState()
{
	static GJKeybindManager* instance = nullptr;
	if (!instance)
		instance = new GJKeybindManager();   // FUN_140385880 (2.209 0x385880): created with the defaults
	return instance;
}

GJKeybindManager::GJKeybindManager()
{
	resetToDefaults();
}

void GJKeybindManager::resetToDefaults()
{
	_keysByAction.clear();
	_actionsByKey.clear();
	for (const auto& b : kDefaultBinds)   // FUN_1403880b0 (2.209 0x3880b0)
		addKeyPair(b.action, b.key);
}

void GJKeybindManager::addKeyPair(int action, int key)
{
	auto& keys = _keysByAction[action];
	if (std::find(keys.begin(), keys.end(), key) == keys.end())
		keys.push_back(key);
	auto& actionsOfKey = _actionsByKey[key];
	if (std::find(actionsOfKey.begin(), actionsOfKey.end(), action) == actionsOfKey.end())
	{
		// keep the action list sorted by id, the way GD's ordered map walks it
		actionsOfKey.push_back(action);
		std::sort(actionsOfKey.begin(), actionsOfKey.end());
	}
}

void GJKeybindManager::removeKeyPair(int action, int key)
{
	if (auto it = _keysByAction.find(action); it != _keysByAction.end())
	{
		auto& keys = it->second;
		keys.erase(std::remove(keys.begin(), keys.end(), key), keys.end());
		if (keys.empty())
			_keysByAction.erase(it);
	}
	if (auto it = _actionsByKey.find(key); it != _actionsByKey.end())
	{
		auto& actionsOfKey = it->second;
		actionsOfKey.erase(std::remove(actionsOfKey.begin(), actionsOfKey.end(), action), actionsOfKey.end());
		if (actionsOfKey.empty())
			_actionsByKey.erase(it);
	}
}

void GJKeybindManager::clearAction(int action)
{
	for (int key : keysForAction(action))
		removeKeyPair(action, key);
}

bool GJKeybindManager::hasKeyPair(int action, int key) const
{
	auto it = _keysByAction.find(action);
	return it != _keysByAction.end() && std::find(it->second.begin(), it->second.end(), key) != it->second.end();
}

std::vector<int> GJKeybindManager::keysForAction(int action) const
{
	auto it = _keysByAction.find(action);
	return it != _keysByAction.end() ? it->second : std::vector<int>{};
}

std::map<int, std::vector<int>> GJKeybindManager::s_levelGameplayBinds;
bool GJKeybindManager::s_levelOverride = false;

// LevelControlConfig (GD 2.2091): while a level plays with its custom controls, its gameplay binds (0x2711-0x2716) replace the
// global ones; other actions of a key still come from the global table, which itself is untouched.
void GJKeybindManager::setLevelOverride(const std::map<int, std::vector<int>>* gameplayBinds)
{
	s_levelOverride = gameplayBinds != nullptr;
	s_levelGameplayBinds = gameplayBinds ? *gameplayBinds : std::map<int, std::vector<int>>{};
}

std::vector<int> GJKeybindManager::actionsForKey(int key) const
{
	auto it = _actionsByKey.find(key);
	std::vector<int> actions = it != _actionsByKey.end() ? it->second : std::vector<int>{};
	if (!s_levelOverride)
		return actions;
	std::vector<int> result;
	for (int action : actions)
		if (action < 0x2711 || action > 0x2716)
			result.push_back(action);
	if (auto lv = s_levelGameplayBinds.find(key); lv != s_levelGameplayBinds.end())
		for (int action : lv->second)
			result.push_back(action);
	return result;
}

std::string GJKeybindManager::serialize() const
{
	std::string out;
	for (const auto& [action, keys] : _keysByAction)
	{
		if (keys.empty())
			continue;
		out += fmt::format("{:x}=", action);
		for (size_t i = 0; i < keys.size(); i++)
			out += fmt::format("{}{:x}", i ? "," : "", keys[i]);
		out += ";";
	}
	return out;
}

void GJKeybindManager::deserialize(const std::string& text)
{
	_keysByAction.clear();
	_actionsByKey.clear();
	size_t pos = 0;
	while (pos < text.size())
	{
		size_t end = text.find(';', pos);
		if (end == std::string::npos)
			end = text.size();
		const std::string entry = text.substr(pos, end - pos);
		pos = end + 1;
		const size_t eq = entry.find('=');
		if (eq == std::string::npos)
			continue;
		const int action = std::stoi(entry.substr(0, eq), nullptr, 16);
		size_t kp = eq + 1;
		while (kp <= entry.size())
		{
			size_t comma = entry.find(',', kp);
			if (comma == std::string::npos)
				comma = entry.size();
			if (comma > kp)
				addKeyPair(action, std::stoi(entry.substr(kp, comma - kp), nullptr, 16));
			kp = comma + 1;
		}
	}
}
