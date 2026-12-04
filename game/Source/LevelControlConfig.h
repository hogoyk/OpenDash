#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "UILayer.h"
#include "axmol/base/Types.h"

// LevelControlConfig (GD 2.2091 Android 0xcf1efc..0xcf657c): one level's keyboard / controller binds and touch layout,
// shipped as text in the level (k149, GJGameLevel::_controlsB64).

// LevelTouchSlot (GD slot, 0x3c bytes): one platformer touch control of a level's custom layout. The first fields are the
// UIButtonConfig fields in the same order, so a resolved slot is handed to GJUINode::loadFromConfig as a UIButtonConfig.
struct LevelTouchSlot
{
	int width = 280;               // +0x00 (w)
	int height = 120;              // +0x04 (h)
	float deadzone = 0.f;          // +0x08 (dz)
	float scale = 1.f;             // +0x0c (s)
	int opacity = 255;             // +0x10 (o)
	float radius = 10.f;           // +0x14 (rd)
	bool modeB = false;            // +0x18 (mb)
	bool snap = false;             // +0x19 (sr)
	ax::Vec2 position{95.f, 36.f}; // +0x1c: the position once resolved (the anchored offset before)
	bool oneButton = false;        // +0x24 (ob)
	bool player2 = false;          // +0x25: always false (slotFromConfig clears it)
	bool split = false;            // +0x26 (ns)
	float offsetX = 0.f;           // +0x28 (ox): the offset from the anchor
	float offsetY = 0.f;           // +0x2c (oy)
	int anchorX = 0;               // +0x30 (ax): 2 = from the left, 3 = from the right, else the centre (0 = auto in the editor)
	int anchorY = 0;               // +0x34 (ay): 2 = from the bottom, 3 = from the top, else the centre
	bool scaleX = false;           // +0x38 (rx): the offset scales with the screen / the design width
	bool scaleY = false;           // +0x39 (ry)
};

// KeybindSet (GD 2.2091 0xcf3128..0xcf568c): chord <-> action binds of one set; both directions, sorted sets as GD's
// std::map<int, std::set<int>>. A chord is a GJKeybindManager key code (VK + modifiers, or a controller code 0x3e9-0x414).
struct LevelKeybindSet
{
	std::map<int, std::set<int>> actionsByChord;   // GD map in the set's first slot
	std::map<int, std::set<int>> chordsByAction;   // GD map in the set's second slot
	bool flag = false;                             // +0x20 / +0x40 of the set: set once the set was cleared or decoded
	void bindChord(int chord, int action);         // KeybindSet::bindChord (0xcf4314)
	void clear();
	bool empty() const { return actionsByChord.empty(); }
};

class LevelControlConfig
{
public:
	// LevelControlConfig::createFromB64 (0xcf657c): URL-safe base64 -> text -> decode. Returns a new config the caller owns.
	static LevelControlConfig* createFromB64(const std::string& b64);
	// LevelControlConfig::decode (0xcf5abc): "|" sections, "key:value" each, keys 1 / 2 / 3 / 4 / 5 (see the .cpp)
	void decode(const std::string& text);

	// LevelControlConfig::presentClasses (0xcf2010): bit 1 keyboard binds, bit 2 touch slots, bit 4 controller binds
	int presentClasses() const;
	// LevelControlConfig::keepClasses (0xcf598c): clears every class whose bit is NOT in keep
	void keepClasses(int keep);

	// LevelControlConfig::bindDefaultKeyboard (0xcf2044) / bindDefaultController (0xcf2194): GD's default gameplay binds
	static void bindDefaultKeyboard(LevelKeybindSet& set);
	static void bindDefaultController(LevelKeybindSet& set);

	// LevelControlConfig::encode (0xcf4a98): "1:<version>|2:<keyboard binds>|3:cw=..,ch=..;<slot>..|4:<flip>|5:<controller binds>"; binds
	// ";action,chord,.." over six actions, slots ";ax,ay,rx,ry,ox,oy,w,h,s,o,dz,rd,mb,sr,ns,ob" as key=value, floats as %g
	std::string encode() const;
	// LevelControlConfig::encodeB64 (0xcf55f8): LevelTools::base64EncodeString = ZipUtils::base64URLEncode
	std::string encodeB64() const;
	// LevelControlConfig::seedBase (0xcf2574): version 1, the design size = the window, the jump flip = gv 0113
	void seedBase();
	// LevelControlConfig::seedDefaults (0xcf5a24): seedBase, the default keyboard / controller binds, no slots
	void seedDefaults();
	// LevelControlConfig::bindGlobalBinds (0xcf2418): the global binds of the six gameplay actions into one set; controller
	// picks the controller codes (true) or the keyboard ones (false)
	static void bindGlobalBinds(LevelKeybindSet& set, bool controller);
	// LevelControlConfig::createFromGlobal (0xcf3c9c): a config made from the global layout and the global binds. dual = the
	// two-player layout (four slots), else the single-player dpad (one slot)
	static LevelControlConfig* createFromGlobal(bool dual);
	// LevelControlConfig::slotFromConfig (0xcf27b8): a UIButtonConfig as a slot anchored to the screen (xMode / yMode 0 =
	// automatic: the side the position is nearer to, 2 = from left / bottom, 3 = from right / top)
	static LevelTouchSlot slotFromConfig(const UIButtonConfig& cfg, float screenW, float screenH, int xMode, int yMode,
		bool scaleX, bool scaleY);

	// LevelControlConfig::resolveSlot (0xcf25f0): a slot's anchored offset resolved against the screen size
	LevelTouchSlot resolveSlot(const LevelTouchSlot& slot, float screenW, float screenH) const;

	int version = 0;               // +0x38 (key 1)
	float designWidth = 0.f;       // +0x3c (key 3, "cw")
	float designHeight = 0.f;      // +0x40 (key 3, "ch")
	int jumpFlip = 0;              // +0x44 (key 4): the jump half is the left one (the controls are flipped)
	LevelKeybindSet keyboard;      // +0x48
	LevelKeybindSet controller;    // +0x70
	std::vector<LevelTouchSlot> slots;   // +0x98
};
