// What GDObjectCode.gen.cpp (GD 2.2091 pseudocode, ported by tools/gd_port_objcode.py) calls besides the generated functions: exe constants,
// cocos2d/CRT helpers and virtual calls, each with the 2.2091 function it stands for. Only included by the generated file and GDObjectCode.cpp.
#pragma once
#include "GDObjectCode.h"

namespace gdobj {

// an exe constant (the bytes read from the exe by the generator), typed at its use
#define GDC(T, k) (*(const T *)(k))

// cocos2d::clampf (libcocos2d 2.2091): swaps an inverted range, then clamps
inline float clampf(float value, float min_inclusive, float max_inclusive)
{
    if (min_inclusive > max_inclusive) {
        float t = min_inclusive;
        min_inclusive = max_inclusive;
        max_inclusive = t;
    }
    return value < min_inclusive ? min_inclusive : value < max_inclusive ? value : max_inclusive;
}

inline int _isnan(double v) { return std::isnan(v) ? 1 : 0; }

struct CCPoint { float x, y; };
struct gdstring;   // MSVC std::string (only declared pointers to it survive the port)

// cocos2d::CCPoint::CCPoint(float, float) on a stack slot Ghidra keeps as raw bytes
inline longlong CCPoint_ctor(void* p, float x, float y)
{
    float* f = (float*)p;
    f[0] = x;
    f[1] = y;
    return (longlong)p;
}

inline CCPoint* CCPoint_assign(CCPoint* to, const CCPoint* from)
{
    *to = *from;
    return to;
}

// GameToolbox::stringFromHSV (2.2091): "h<sep>s<sep>v<sep>sChecked<sep>vChecked" from a ccHSVValue
// {float h, s, v; bool absoluteSaturation, absoluteBrightness} - GDObjectCode.cpp
std::string GameToolbox__stringFromHSV(const unsigned char* hsv, const char* sep);
// GameToolbox::hsvFromString (2.2081 0x65510) of a key's std::string into the 16-byte ccHSVValue at out
void* GameToolbox__hsvFromString_s(void* out, const void* str);

// a std::string member of the GD object (kept beside the buffer, GDObj::strings)
const std::string& GDStr(void* obj, int off);

// virtual GameObject::getStartPos (vtable +0x680, 2.2091 0x208e40): the object's m_startPosition (+0x3c8),
// returned through the out slot
inline longlong VCALL_TeleportPortalObject_680(void* obj, void* out)
{
    std::memcpy(out, (const unsigned char*)obj + 0x3c8, 8);
    return (longlong)out;
}

// LabelGameObject::updateTextKerning (vtable +0x640, 0x654cc0): +0x784 (and the label child's, not data)
inline void VCALL_LabelGameObject_640(void* obj, int kerning) { *(int*)((char*)obj + 0x784) = kerning; }

} // namespace gdobj
