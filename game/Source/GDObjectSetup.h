#pragma once
// GD 2.2081's object setup: what <Class>::customObjectSetup makes of an object's save-string keys (fields of its GD class, e.g.
// EffectGameObject::m_duration), computed on first use (GameObject::gdFields). GDObjectSetup.gen.inc is frozen (GD class per id: GDClassTable.h).

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "GDClassTable.h"

class GameObject;

namespace gdf {
    // Ghidra's types (the generated bodies keep the decompile's locals)
    using undefined = unsigned char;
    using undefined1 = unsigned char;
    using undefined2 = unsigned short;
    using undefined4 = unsigned int;
    using undefined8 = unsigned long long;
    using uint = unsigned int;
    using ulonglong = unsigned long long;
    using longlong = long long;
    using byte = unsigned char;
    using code = void;
    using CCArray = void;
    using CCString = void;
    struct CCPoint { float x, y; };   // (a Ghidra local of that type; the field is gdf::Point)

    struct Color3B { unsigned char r = 0, g = 0, b = 0; };
    struct Point { float x = 0.f, y = 0.f; };
    struct HSV {   // cocos2d::ccHSVValue
        float h = 0.f, s = 0.f, v = 0.f;
        bool absoluteSaturation = false, absoluteBrightness = false;
    };
    struct ChanceObject {   // GD's ChanceObject(groupID, chance)
        int m_groupID = 0, m_oldGroupID = 0, m_chance = 0, m_unk00c = 0;
    };

    // the object's keys as customObjectSetup sees them (GD's key array: an absent key is an empty string)
    struct Keys {
        ::GameObject const* object;
        bool has(int key) const;
        char* str(int key) const;   // (char*: the decompile's locals are)
    };

    // "a.b.c.d" -> ChanceObject(a, b), ChanceObject(c, d) (customObjectSetup: split by '.', 0x495350)
    void gdfParsePairs(std::vector<ChanceObject>& out, Keys const& keys, int key);
    // "a.b.c" -> {a, b, c} (EventLinkTrigger: split by '.', 0x4950e0)
    void gdfParseIntSet(std::set<int>& out, Keys const& keys, int key);
    // GameToolbox::hsvFromString: "h a s a v a absS a absV"
    HSV gdfHsvFromString(char const* s);

#include "GDObjectSetup.gen.inc"

    // GD's fields of `object` (its GD class's struct, setup run on its keys), or null for a plain GameObject /
    // a class whose setup is not ported
    std::unique_ptr<GameObject> setupFor(::GameObject const* object);
}
