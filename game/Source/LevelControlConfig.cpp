#include "LevelControlConfig.h"

#include <cstdlib>

#include "GJKeybindManager.h"
#include "axmol/base/Types.h"
#include "axmol/base/Utils.h"
#include "axmol/base/Director.h"
#include "GameManager.h"
#include "UILayer.h"
#include <cstdio>

namespace
{
	// std::stoi / stof as GD calls them, without the exception: a bad number reads as the default
	int toInt(const std::string& s, int def)
	{
		if (s.empty()) return def;
		char* end = nullptr;
		long v = std::strtol(s.c_str(), &end, 10);
		return end == s.c_str() ? def : (int)v;
	}
	float toFloat(const std::string& s, float def)
	{
		if (s.empty()) return def;
		char* end = nullptr;
		float v = std::strtof(s.c_str(), &end);
		return end == s.c_str() ? def : v;
	}

	// std::string split on one char (GD's func_0x00df2a30 with the literal "|", ";" or ",")
	std::vector<std::string> split(const std::string& s, char sep)
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			size_t at = s.find(sep, start);
			out.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
			if (at == std::string::npos) break;
			start = at + 1;
		}
		return out;
	}

	// one slot's (or the header's) fields: "k=v,k=v" (GD's map parser func_0x00df44f8)
	std::map<std::string, std::string> parseFields(const std::string& entry)
	{
		std::map<std::string, std::string> fields;
		for (const auto& pair : split(entry, ','))
		{
			const size_t eq = pair.find('=');
			if (eq == std::string::npos) continue;
			fields[pair.substr(0, eq)] = pair.substr(eq + 1);
		}
		return fields;
	}

	// the map getters GD's decode uses: func_0x00df2fd8 (int, a missing key is the default) and func_0x00df2e7c (float)
	int fieldInt(const std::map<std::string, std::string>& f, const char* key, int def)
	{
		auto it = f.find(key);
		return it == f.end() ? def : toInt(it->second, def);
	}
	float fieldFloat(const std::map<std::string, std::string>& f, const char* key, float def)
	{
		auto it = f.find(key);
		return it == f.end() ? def : toFloat(it->second, def);
	}
	bool fieldBool(const std::map<std::string, std::string>& f, const char* key)
	{
		return fieldInt(f, key, 0) != 0;
	}
}

void LevelKeybindSet::bindChord(int chord, int action)
{
	actionsByChord[chord].insert(action);
	chordsByAction[action].insert(chord);
}

void LevelKeybindSet::clear()
{
	actionsByChord.clear();
	chordsByAction.clear();
}

// LevelControlConfig::createFromB64 (Android 0xcf657c): the level's text is URL-safe base64 (k149)
LevelControlConfig* LevelControlConfig::createFromB64(const std::string& b64)
{
	std::string std64 = b64;
	for (char& c : std64)
	{
		if (c == '-') c = '+';
		else if (c == '_') c = '/';
	}
	while (std64.size() % 4) std64.push_back('=');
	auto* config = new LevelControlConfig();
	auto raw = ax::utils::base64Decode(std64);
	config->decode(std::string(reinterpret_cast<const char*>(raw.data()), raw.size()));
	return config;
}

// LevelControlConfig::decode (Android 0xcf5abc): '|' sections "key:value": 1 version; 2 / 5 binds (';' entries "action,chord,..."; controller codes
// 0x3e9-0x414 go to the controller set); 3 touch slots (';' entries, entry 0 = header "cw=<design width>,ch=<design height>"); 4 jump flip
void LevelControlConfig::decode(const std::string& text)
{
	version = 0;
	designWidth = 0.f;
	designHeight = 0.f;
	jumpFlip = 0;
	keyboard.clear();
	keyboard.flag = true;
	controller.clear();
	controller.flag = true;
	slots.clear();

	for (const auto& section : split(text, '|'))
	{
		const size_t colon = section.find(':');
		if (colon == std::string::npos) continue;
		const int key = toInt(section.substr(0, colon), -1);
		const std::string value = section.substr(colon + 1);

		if (key == 1)
		{
			version = toInt(value, 0);
		}
		else if (key == 2 || key == 5)
		{
			for (const auto& entry : split(value, ';'))
			{
				const auto tokens = split(entry, ',');
				if (tokens.size() < 2) continue;
				const int action = toInt(tokens[0], 0);
				for (size_t t = 1; t < tokens.size(); t++)
				{
					const int chord = toInt(tokens[t], 0);
					(GJKeybindManager::isControllerKey(chord) ? controller : keyboard).bindChord(chord, action);
				}
			}
		}
		else if (key == 3)
		{
			const auto entries = split(value, ';');
			if (entries.empty()) continue;
			const auto header = parseFields(entries[0]);
			designWidth = fieldFloat(header, "cw", 0.f);
			designHeight = fieldFloat(header, "ch", 0.f);
			for (size_t i = 1; i < entries.size(); i++)
			{
				const auto f = parseFields(entries[i]);
				LevelTouchSlot s;
				s.width = fieldInt(f, "w", 280);
				s.height = fieldInt(f, "h", 120);
				s.deadzone = fieldFloat(f, "dz", 0.f);
				s.scale = fieldFloat(f, "s", 1.f);
				s.opacity = fieldInt(f, "o", 255);
				s.radius = fieldFloat(f, "rd", 10.f);
				s.modeB = fieldBool(f, "mb");
				s.snap = fieldBool(f, "sr");
				s.oneButton = fieldBool(f, "ob");
				s.player2 = false;
				s.split = fieldBool(f, "ns");
				s.offsetX = fieldFloat(f, "ox", 0.f);
				s.offsetY = fieldFloat(f, "oy", 0.f);
				s.anchorX = fieldInt(f, "ax", 0);
				s.anchorY = fieldInt(f, "ay", 0);
				s.scaleX = fieldBool(f, "rx");
				s.scaleY = fieldBool(f, "ry");
				slots.push_back(s);
			}
		}
		else if (key == 4)
		{
			jumpFlip = toInt(value, 0);
		}
	}
}

// LevelControlConfig::presentClasses (Android 0xcf2010)
int LevelControlConfig::presentClasses() const
{
	int classes = 0;
	if (!keyboard.empty()) classes |= 1;
	if (!slots.empty()) classes |= 2;
	if (!controller.empty()) classes |= 4;
	return classes;
}

// LevelControlConfig::keepClasses (Android 0xcf598c): the class bits NOT in keep are cleared (keyboard 1, touch 2,
// controller 4), each cleared class sets its set's flag
void LevelControlConfig::keepClasses(int keep)
{
	if ((keep & 1) == 0)
	{
		keyboard.clear();
		keyboard.flag = true;
	}
	if ((keep & 2) == 0)
	{
		slots.clear();
	}
	if ((keep & 4) == 0)
	{
		controller.clear();
		controller.flag = true;
	}
}

// LevelControlConfig::bindDefaultKeyboard (Android 0xcf2044): the keyboard defaults, action ids 0x2711-0x2716
void LevelControlConfig::bindDefaultKeyboard(LevelKeybindSet& set)
{
	set.bindChord(0x57, 0x2711);   // W -> Jump P1
	set.bindChord(0x20, 0x2711);   // Space -> Jump P1
	set.bindChord(0x41, 0x2713);   // A -> Move Left P1
	set.bindChord(0x44, 0x2714);   // D -> Move Right P1
	set.bindChord(0x26, 0x2712);   // Up -> Jump P2
	set.bindChord(0x25, 0x2715);   // Left -> Move Left P2
	set.bindChord(0x27, 0x2716);   // Right -> Move Right P2
}

// LevelControlConfig::bindDefaultController (Android 0xcf2194): the controller defaults
void LevelControlConfig::bindDefaultController(LevelKeybindSet& set)
{
	set.bindChord(0x3e9, 0x2711);
	set.bindChord(0x3f5, 0x2711);
	set.bindChord(0x401, 0x2713);
	set.bindChord(0x409, 0x2713);
	set.bindChord(0x403, 0x2714);
	set.bindChord(0x40b, 0x2714);
	set.bindChord(0x3f7, 0x2712);
	set.bindChord(0x3ea, 0x2712);
	set.bindChord(0x402, 0x2715);
	set.bindChord(0x40a, 0x2715);
	set.bindChord(0x411, 0x2715);
	set.bindChord(0x404, 0x2716);
	set.bindChord(0x40c, 0x2716);
	set.bindChord(0x413, 0x2716);
}

// LevelControlConfig::resolveSlot (Android 0xcf25f0): the anchor picks the edge; cw / ch stretch scaling offsets
LevelTouchSlot LevelControlConfig::resolveSlot(const LevelTouchSlot& slot, float screenW, float screenH) const
{
	LevelTouchSlot out = slot;
	const float refW = designWidth > 0.f ? designWidth : screenW;
	const float refH = designHeight > 0.f ? designHeight : screenH;
	const float ratioX = slot.scaleX ? screenW / refW : 1.f;
	const float ratioY = slot.scaleY ? screenH / refH : 1.f;

	float x;
	if (slot.anchorX == 2)
		x = ratioX * slot.offsetX;
	else if (slot.anchorX == 3)
		x = screenW - slot.offsetX * ratioX;
	else
		x = ratioX * slot.offsetX + screenW * 0.5f;

	float y;
	if (slot.anchorY == 2)
		y = ratioY * slot.offsetY;
	else if (slot.anchorY == 3)
		y = screenH - slot.offsetY * ratioY;
	else
		y = ratioY * slot.offsetY + screenH * 0.5f;

	// cocos2d::clampf (GD clamps the resolved point to the screen)
	auto clampf = [](float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); };
	out.position = ax::Vec2(clampf(x, 0.f, screenW), clampf(y, 0.f, screenH));
	return out;
}

namespace
{
	// fmt's default double writing as GD's encoder calls it (FormatDouble, no type): %g
	std::string fmtG(double v)
	{
		char buf[64];
		std::snprintf(buf, sizeof(buf), "%g", v);
		return buf;
	}

	// LevelControlConfig::encode's bind writer (FUN_00df4834): ';'-separated "action,chord,..." (actions with chords)
	std::string encodeBinds(const LevelKeybindSet& set)
	{
		std::string out;
		static const int kActions[6] = {0x2711, 0x2712, 0x2713, 0x2714, 0x2715, 0x2716};
		bool first = true;
		for (int action : kActions)
		{
			auto it = set.chordsByAction.find(action);
			if (it == set.chordsByAction.end() || it->second.empty()) continue;
			if (!first) out += ';';
			first = false;
			out += std::to_string(action);
			for (int chord : it->second) out += ',' + std::to_string(chord);
		}
		return out;
	}
}

// LevelControlConfig::encode (Android 0xcf4a98)
std::string LevelControlConfig::encode() const
{
	std::string out = "1:" + std::to_string(version);
	out += "|2:" + encodeBinds(keyboard);
	out += "|3:cw=" + fmtG(designWidth) + ",ch=" + fmtG(designHeight);
	for (const auto& s : slots)
	{
		out += ";ax=" + std::to_string(s.anchorX) + ",ay=" + std::to_string(s.anchorY);
		out += ",rx=" + std::to_string(s.scaleX ? 1 : 0) + ",ry=" + std::to_string(s.scaleY ? 1 : 0);
		out += ",ox=" + fmtG(s.offsetX) + ",oy=" + fmtG(s.offsetY);
		out += ",w=" + std::to_string(s.width) + ",h=" + std::to_string(s.height);
		out += ",s=" + fmtG(s.scale) + ",o=" + std::to_string(s.opacity);
		out += ",dz=" + fmtG(s.deadzone) + ",rd=" + fmtG(s.radius);
		out += ",mb=" + std::to_string(s.modeB ? 1 : 0) + ",sr=" + std::to_string(s.snap ? 1 : 0);
		out += ",ns=" + std::to_string(s.split ? 1 : 0) + ",ob=" + std::to_string(s.oneButton ? 1 : 0);
	}
	out += "|4:" + std::to_string(jumpFlip);
	out += "|5:" + encodeBinds(controller);
	return out;
}

// LevelControlConfig::encodeB64 (Android 0xcf55f8): the level stores the URL-safe form (+ and / become - and _)
std::string LevelControlConfig::encodeB64() const
{
	const std::string text = encode();
	std::string b64 = ax::utils::base64Encode(text.data(), text.size());
	for (char& c : b64)
	{
		if (c == '+') c = '-';
		else if (c == '/') c = '_';
	}
	return b64;
}

// LevelControlConfig::seedBase (Android 0xcf2574)
void LevelControlConfig::seedBase()
{
	version = 1;
	const auto visible = ax::Director::getInstance()->getVisibleSize();
	designWidth = visible.width;
	designHeight = visible.height;
	jumpFlip = GameManager::getInstance()->getGameVariable("0113") ? 1 : 0;
}

// LevelControlConfig::seedDefaults (Android 0xcf5a24): both binds reset to the defaults and the touch slots cleared
void LevelControlConfig::seedDefaults()
{
	seedBase();
	keyboard.clear();
	keyboard.flag = true;
	bindDefaultKeyboard(keyboard);
	controller.clear();
	controller.flag = true;
	bindDefaultController(controller);
	slots.clear();
}

// LevelControlConfig::bindGlobalBinds (Android 0xcf2418): GJKeybindManager's chords of each gameplay action
void LevelControlConfig::bindGlobalBinds(LevelKeybindSet& set, bool controller)
{
	static const int kActions[6] = {0x2711, 0x2712, 0x2713, 0x2714, 0x2715, 0x2716};
	for (int action : kActions)
		for (int chord : GJKeybindManager::sharedState()->keysForAction(action))
			if (GJKeybindManager::isControllerKey(chord) == controller)
				set.bindChord(chord, action);
}

// LevelControlConfig::slotFromConfig (Android 0xcf27b8)
LevelTouchSlot LevelControlConfig::slotFromConfig(const UIButtonConfig& cfg, float screenW, float screenH, int xMode, int yMode,
	bool scaleX, bool scaleY)
{
	LevelTouchSlot s;
	s.width = cfg.m_width;
	s.height = cfg.m_height;
	s.deadzone = cfg.m_deadzone;
	s.scale = cfg.m_scale;
	s.opacity = cfg.m_opacity;
	s.radius = cfg.m_radius;
	s.modeB = cfg.m_modeB;
	s.snap = cfg.m_snap;
	s.position = cfg.m_position;
	s.oneButton = cfg.m_oneButton;
	s.player2 = false;
	s.split = cfg.m_split;
	s.scaleX = scaleX;
	s.scaleY = scaleY;
	if (xMode == 0) xMode = screenW * 0.5f <= cfg.m_position.x ? 3 : 2;
	if (yMode == 0) yMode = screenH * 0.5f <= cfg.m_position.y ? 3 : 2;
	s.anchorX = xMode;
	s.anchorY = yMode;
	if (xMode == 2)
		s.offsetX = cfg.m_position.x;
	else if (xMode == 3)
		s.offsetX = screenW - cfg.m_position.x;
	else
		s.offsetX = cfg.m_position.x - screenW * 0.5f;
	if (yMode == 2)
		s.offsetY = cfg.m_position.y;
	else if (yMode == 3)
		s.offsetY = screenH - cfg.m_position.y;
	else
		s.offsetY = cfg.m_position.y - screenH * 0.5f;
	return s;
}

// LevelControlConfig::createFromGlobal (Android 0xcf3c9c): slots from GameManager::prepareDPadSettings' layouts.
// TODO(decomp): GD's two-player slot mirroring is not applied.
LevelControlConfig* LevelControlConfig::createFromGlobal(bool dual)
{
	auto* config = new LevelControlConfig();
	config->seedBase();
	config->slots.clear();
	const auto visible = ax::Director::getInstance()->getVisibleSize();
	const int count = dual ? 4 : 1;
	for (int i = 0; i < count; i++)
		config->slots.push_back(slotFromConfig(gameDpadSetting(i, dual), visible.width, visible.height, 0, 0, false, true));
	config->bindGlobalBinds(config->keyboard, false);
	config->bindGlobalBinds(config->controller, true);
	return config;
}

