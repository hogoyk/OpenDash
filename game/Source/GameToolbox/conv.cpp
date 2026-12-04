#include <cstring>
#include <cstdlib>
#include <climits>
#include "conv.h"
#include "external/fast_float.h"
#include "axmol/math/MathUtil.h"
#include <cmath>
#include <algorithm>
#include "log.h"

bool _showDebugImgui = false;   // the ImGui debug windows (Cocos Explorer, PlayLayer Debug): F in a level

USING_NS_AX;

ax::BlendFunc GameToolbox::getBlending()
{
	// GD "blending" = additive light. The sheets load premultiplied, so additive is {ONE, ONE}, not
	// BlendFunc::ADDITIVE ({SRC_ALPHA, ONE}), which would apply alpha twice.
	return BlendFunc{ax::rhi::BlendFactor::ONE, ax::rhi::BlendFactor::ONE};
}

int GameToolbox::stoi(const std::string_view s)
{
	size_t i = 0;
	const bool negative = !s.empty() && s[0] == '-';
	if (negative) i = 1;
	// accumulate in 64 bits; an int out of range gives 0 (std::from_chars leaves its output alone)
	long long value = 0;
	size_t digits = 0;
	for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; i++, digits++)
	{
		value = value * 10 + (s[i] - '0');
		if (value > 2147483648LL) return 0;
	}
	if (digits == 0) return 0;
	if (negative) return (int)-value;
	return value > INT_MAX ? 0 : (int)value;
}

float GameToolbox::stof(const std::string_view s)
{
	float value = 0.f;   // untouched when nothing parses
	fast_float::from_chars(s.data(), s.data() + s.size(), value);
	return value;
}

void GameToolbox::splitByDelimStringView(std::string_view str, char delim, std::vector<std::string_view>& tokens)
{
	tokens.clear();
	for (size_t from = 0; from < str.size();)
	{
		size_t to = str.find(delim, from);
		if (to == std::string_view::npos) to = str.size();
		tokens.push_back(str.substr(from, to - from));
		from = to + 1;
	}
}

std::vector<std::string_view> GameToolbox::splitByDelimStringView(std::string_view str, char delim)
{
	std::vector<std::string_view> tokens;
	splitByDelimStringView(str, delim, tokens);
	return tokens;
}

std::vector<std::string> GameToolbox::splitByDelim(const std::string& str, char delim)
{
	std::vector<std::string> tokens;
	for (std::string_view piece : splitByDelimStringView(str, delim))
		tokens.emplace_back(piece);
	return tokens;
}

// CCControlUtils::HSVfromRGB / RGBfromHSV as built into the PC game's libExtensions.dll (2.2081; differs from stock): a grey gives h = 0
// (not 0/0), and RGBfromHSV scales the hue by (double)(1/60.f), not / 60.0.
namespace
{
struct CCHsv { double h, s, v; };
CCHsv ccHSVfromRGB(double r, double g, double b)
{
	CCHsv out;
	double mn = r < g ? r : g;
	mn = mn < b ? mn : b;
	double mx = r > g ? r : g;
	mx = mx > b ? mx : b;
	out.v = mx;
	const double delta = mx - mn;
	if (mx > 0.0)
		out.s = delta / mx;
	else
	{
		out.s = 0.0;
		out.h = -1;
		return out;
	}
	if (r >= mx) out.h = delta == 0.0 ? 0.0 : (g - b) / delta;
	else if (g >= mx) out.h = 2.0 + (b - r) / delta;
	else out.h = 4.0 + (r - g) / delta;
	out.h *= 60.0;
	if (out.h < 0.0) out.h += 360.0;
	return out;
}
void ccRGBfromHSV(CCHsv in, double& r, double& g, double& b)
{
	if (in.s <= 0.0)
	{
		if (std::isnan(in.h)) { r = g = b = in.v; return; }
		r = g = b = 0.0;
		return;
	}
	double hh = in.h;
	if (hh >= 360.0) hh = 0.0;
	hh *= (double)(1.f / 60.f);
	const long i = (long)hh;
	const double ff = hh - i;
	const double p = (1.0 - in.s) * in.v;
	const double q = (1.0 - in.s * ff) * in.v;
	const double t = (1.0 - (1.0 - ff) * in.s) * in.v;
	switch (i)
	{
	case 0: r = in.v; g = t; b = p; break;
	case 1: r = q; g = in.v; b = p; break;
	case 2: r = p; g = in.v; b = t; break;
	case 3: r = p; g = q; b = in.v; break;
	case 4: r = t; g = p; b = in.v; break;
	case 5:
	default: r = in.v; g = p; b = q; break;
	}
}
} // namespace

// GameToolbox::transformColor (2.2081 0x652c0): channels x 1/255.f (PC; Android 0.0039216f), HSV in doubles, hue wrapped (+360 / int % 360),
// S / V added when "absolute" else multiplied, min 1 then a 0.0001 floor, truncated (x * 255); the default HSV (0, 1, 1) returns the colour as is.
Color32 GameToolbox::transformColor(Color32 c, float h, float s, float v, bool absS, bool absV)
{
	if (h == 0.f && s == 1.f && v == 1.f && !absS && !absV) return c;
	CCHsv hsv = ccHSVfromRGB((float)c.r * (1.f / 255.f), (float)c.g * (1.f / 255.f), (float)c.b * (1.f / 255.f));
	if (h != 0.f)
	{
		double hh = hsv.h + h;
		if (hh >= 0.0)
		{
			if (hh > 360.0) hh = (double)((int)hh % 360);
		}
		else
			hh = hh + 360.0;
		hsv.h = hh;
	}
	double ns = absS ? hsv.s + s : hsv.s * s;
	ns = std::min(1.0, ns);
	if (ns < 0.0001) ns = 0.0001;
	double nv = absV ? hsv.v + v : hsv.v * v;
	nv = std::min(1.0, nv);
	if (nv < 0.0001) nv = 0.0001;
	hsv.s = ns;
	hsv.v = nv;
	double r, g, b;
	ccRGBfromHSV(hsv, r, g, b);
	return Color32((uint8_t)(unsigned)(r * 255.0), (uint8_t)(unsigned)(g * 255.0), (uint8_t)(unsigned)(b * 255.0), c.a);
}

void GameToolbox::applyHSV(GDHSV const& hsv, Color32* color)
{
	// (pure: memoized per thread - thousands of objects share an HSV and a colour every frame)
	struct Memo { float h = 0, s = 0, v = 0; bool sc = false, vc = false, valid = false; Color32 in, out; };
	static thread_local Memo memo[256];
	uint32_t rgba, hb, sb, vb;
	std::memcpy(&rgba, color, 4);
	std::memcpy(&hb, &hsv.h, 4);
	std::memcpy(&sb, &hsv.s, 4);
	std::memcpy(&vb, &hsv.v, 4);
	const uint64_t k = ((uint64_t)rgba * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)hb * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)sb * 0x165667B19E3779F9ull) ^
					   ((uint64_t)vb * 0x27D4EB2F165667C5ull) ^ (uint64_t)(hsv.sChecked * 2 + hsv.vChecked);
	Memo& m = memo[(k >> 56) & 255];
	if (m.valid && m.in == *color && m.h == hsv.h && m.s == hsv.s && m.v == hsv.v && m.sc == hsv.sChecked && m.vc == hsv.vChecked)
	{
		*color = m.out;
		return;
	}
	m.in = *color;
	m.h = hsv.h; m.s = hsv.s; m.v = hsv.v; m.sc = hsv.sChecked; m.vc = hsv.vChecked;
	*color = transformColor(*color, hsv.h, hsv.s, hsv.v, hsv.sChecked, hsv.vChecked);
	m.out = *color;
	m.valid = true;
}

std::string GameToolbox::xorCipher(const std::string& message, const std::string& key)
{
	std::string out(message);
	if (key.empty()) return out;
	for (size_t i = 0; i < out.size(); i++)
		out[i] = (char)(out[i] ^ key[i % key.size()]);
	return out;
}

const char* GameToolbox::getNameGamemode(IconType mode)
{
	// the 2.2091 switch in SimplePlayer::updatePlayerFrame: types 1..8 by name, anything else (cube included) "player"
	static const char* const kNames[] = {"player", "ship", "player_ball", "bird", "dart", "robot", "spider", "swing", "jetpack"};
	return mode >= kIconTypeShip && mode <= kIconTypeJetpack ? kNames[mode] : kNames[0];
}

Color32 GameToolbox::colorForIdx(int col)
{
	// GameManager::colorForIdx (2.2091 0x27c5b0): a jump table of 107 constant colours, 12 and everything else white
	static const Color32 kPalette[107] = {
		{125, 255, 0}, {0, 255, 0}, {0, 255, 125}, {0, 255, 255},
		{0, 125, 255}, {0, 0, 255}, {125, 0, 255}, {255, 0, 255},
		{255, 0, 125}, {255, 0, 0}, {255, 125, 0}, {255, 255, 0},
		{255, 255, 255}, {185, 0, 255}, {255, 185, 0}, {0, 0, 0},
		{0, 200, 255}, {175, 175, 175}, {90, 90, 90}, {255, 125, 125},
		{0, 175, 75}, {0, 125, 125}, {0, 75, 175}, {75, 0, 175},
		{125, 0, 125}, {175, 0, 75}, {175, 75, 0}, {125, 125, 0},
		{75, 175, 0}, {255, 75, 0}, {150, 50, 0}, {150, 100, 0},
		{100, 150, 0}, {0, 150, 100}, {0, 100, 150}, {100, 0, 150},
		{150, 0, 100}, {150, 0, 0}, {0, 150, 0}, {0, 0, 150},
		{125, 255, 175}, {125, 125, 255}, {255, 250, 127}, {250, 127, 255},
		{0, 255, 192}, {80, 50, 14}, {205, 165, 118}, {182, 128, 255},
		{255, 58, 58}, {77, 77, 143}, {0, 10, 76}, {253, 212, 206},
		{190, 181, 255}, {112, 0, 0}, {82, 2, 0}, {56, 1, 6},
		{128, 79, 79}, {122, 53, 53}, {81, 36, 36}, {163, 98, 70},
		{117, 73, 54}, {86, 53, 40}, {255, 185, 114}, {255, 160, 64},
		{102, 49, 30}, {91, 39, 0}, {71, 32, 0}, {167, 123, 77},
		{109, 83, 57}, {81, 62, 42}, {255, 255, 192}, {253, 224, 160},
		{192, 255, 160}, {177, 255, 109}, {192, 255, 224}, {148, 255, 228},
		{67, 161, 138}, {49, 109, 95}, {38, 84, 73}, {0, 96, 0},
		{0, 64, 0}, {0, 96, 96}, {0, 64, 64}, {160, 255, 255},
		{1, 7, 112}, {0, 73, 109}, {0, 50, 76}, {0, 38, 56},
		{80, 128, 173}, {51, 83, 117}, {35, 60, 86}, {224, 224, 224},
		{61, 6, 140}, {55, 8, 96}, {64, 64, 64}, {111, 73, 164},
		{84, 54, 127}, {66, 42, 99}, {252, 181, 255}, {175, 87, 175},
		{130, 67, 130}, {94, 49, 94}, {128, 128, 128}, {102, 3, 62},
		{71, 1, 52}, {210, 255, 50}, {118, 189, 255},
	};
	if (col < 0 || col > 106) return Color32(255, 255, 255);
	return kPalette[col];
}
