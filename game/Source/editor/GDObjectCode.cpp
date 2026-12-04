// GD 2.2091 object (de)serialisation: the runtime around GDObjectCode.gen.cpp and the functions ported by hand
// (GameObject::objectFromVector 0x29a210, GameObject::getSaveString 0x29c200, the container-holding classes).
#include "GDObjectCode.h"
#include "GDObjectCodeShims.h"
#include <algorithm>
#include <cstring>
#include <set>

namespace gdobj {

struct GDDefWord { uint16_t off; uint32_t v; };
struct GDDefByte { uint16_t off; uint8_t v; };
struct GDDefRow {
    int id;
    int cls;                       // index into kDefClassNames
    const GDDefWord* start;        // createWithKey's words beyond the class base
    const GDDefByte* setup;        // every byte customSetup writes (its final value)
    const GDDefByte* sprites;      // every byte setupCustomSprites writes (decorations' object type, ...)
    int hasDetail;
    uint32_t main[10];             // GJSpriteColor after customSetup
    uint32_t detail[10];
};
#include "GDObjectDefaults.gen.inc"

namespace {

const GDDefRow* defRow(int id)
{
    const GDDefRow* b = kDefRows;
    const GDDefRow* e = kDefRows + sizeof(kDefRows) / sizeof(kDefRows[0]);
    const GDDefRow* r = std::lower_bound(b, e, id, [](const GDDefRow& row, int k) { return row.id < k; });
    return r != e && r->id == id ? r : nullptr;
}

const GDClassFns* classFns(const char* name)
{
    for (int i = 0; i < kGDClassFnCount; i++)
        if (!std::strcmp(kGDClassFns[i].name, name)) return &kGDClassFns[i];
    return nullptr;
}

void applyWords(GDObj& o, const GDDefWord* w)
{
    for (; w->off != 0xffff; w++) o.f<uint32_t>(w->off) = w->v;
}
void applyBytes(GDObj& o, const GDDefByte* b)
{
    for (; b->off != 0xffff; b++) o.m[b->off] = b->v;
}

// GD's float key read: atof, NaN -> 0, clamped to [-1e9, 1e9] (DAT_1408360e0 / DAT_140835c3c)
float keyFloat(const GDKeys& K, int k)
{
    if (!K.exists(k)) return 0.0f;
    float v = (float)atof(K.val(k));
    if (std::isnan(v)) return 0.0f;
    const float lo = -1e9f, hi = 1e9f;
    float t = lo <= v ? v : lo;
    return t <= hi ? t : hi;
}
int keyInt(const GDKeys& K, int k) { return K.exists(k) ? atoi(K.val(k)) : 0; }

// GameObject::addToGroup (vtable +0x5a8, 2.2081 0x19c790): up to 10 groups 1..9999, no duplicates
void addToGroup(GDObj& o, int g)
{
    short& count = o.f<short>(0x498);
    if (count >= 10 || (unsigned)(g - 1) >= 9999) return;
    if (o.groups.size() < 10) o.groups.resize(10, 0);
    o.f<uint64_t>(0x490) = (uint64_t)(uintptr_t)o.groups.data();
    for (int i = 0; i < count; i++)
        if (o.groups[i] == g) return;
    o.groups[count] = (short)g;
    count++;
}

// GameObject::loadGroupsFromString (2.2081 0x19cad0): "a.b.c" -> each atoi appended, no checks; the container is
// created (count('.') + 1 shorts, 10 when +0x28d) if the object has none yet
void loadGroupsFromString(GDObj& o, const std::string& s)
{
    if (s.empty()) return;
    if (o.f<uint64_t>(0x490) == 0) {
        size_t n = o.f<char>(0x28d) ? 10 : std::count(s.begin(), s.end(), '.') + 1;
        o.groups.assign(std::max<size_t>(n, 10), 0);   // >= 10: getSaveString reads 10 slots
        o.f<uint64_t>(0x490) = (uint64_t)(uintptr_t)o.groups.data();
    }
    size_t start = 0;
    while (true) {
        size_t dot = s.find('.', start);
        std::string part = s.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        short& count = o.f<short>(0x498);
        if ((size_t)count >= o.groups.size()) o.groups.resize(count + 1, 0), o.f<uint64_t>(0x490) = (uint64_t)(uintptr_t)o.groups.data();
        o.groups[count] = (short)atoi(part.c_str());
        count++;
        if (dot == std::string::npos || dot + 1 >= s.size()) break;
        start = dot + 1;
    }
}

// GD's split on a separator (the hsvFromString / 41-44 parse): every piece, empty ones included
std::vector<std::string> split(const std::string& s, const std::string& sep)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t p = s.find(sep, start);
        if (p == std::string::npos) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, p - start));
        start = p + sep.size();
    }
    return out;
}

const float kHSVDefault[3] = {0.0f, 1.0f, 1.0f};   // DAT_1408fe360 / DAT_1408fe460: h 0, s 1, v 1, flags 0

// the HSV of a "h a s a v a absS a absV" string: GD's default unless it has at least 5 pieces
void hsvFrom(const std::string& s, unsigned char out[16])
{
    float h = kHSVDefault[0], sat = kHSVDefault[1], val = kHSVDefault[2];
    unsigned char a = 0, b = 0;
    if (!s.empty()) {
        auto p = split(s, "a");
        if (p.size() >= 5) {
            h = (float)atof(p[0].c_str());
            sat = (float)atof(p[1].c_str());
            val = (float)atof(p[2].c_str());
            a = atoi(p[3].c_str()) != 0;
            b = atoi(p[4].c_str()) != 0;
        }
    }
    std::memset(out, 0, 16);
    std::memcpy(out, &h, 4);
    std::memcpy(out + 4, &sat, 4);
    std::memcpy(out + 8, &val, 4);
    out[12] = a;
    out[13] = b;
}

bool hsvIsDefault(const unsigned char* hsv)
{
    float h, s, v;
    std::memcpy(&h, hsv, 4);
    std::memcpy(&s, hsv + 4, 4);
    std::memcpy(&v, hsv + 8, 4);
    return h == kHSVDefault[0] && s == kHSVDefault[1] && v == kHSVDefault[2] && hsv[12] == 0 && hsv[13] == 0;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
GDKeys GDKeys::parse(const std::string& s)
{
    GDKeys K;
    size_t i = 0;
    while (i <= s.size()) {
        size_t c1 = s.find(',', i);
        if (c1 == std::string::npos) break;
        size_t c2 = s.find(',', c1 + 1);
        std::string key = s.substr(i, c1 - i);
        std::string val = s.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1);
        K.set(atoi(key.c_str()), val);
        if (c2 == std::string::npos) break;
        i = c2 + 1;
    }
    return K;
}

void GDWriter::put(double v)
{
    char b[64];
    snprintf(b, sizeof b, "%g", v);
    s += b;
}

GDObj::GDObj()
{
    std::memset(m, 0, sizeof m);
    std::memset(color, 0, sizeof color);
}

std::string GameToolbox__stringFromHSV(const unsigned char* hsv, const char* sep)
{
    // GameToolbox::stringFromHSV (2.2081 0x65720): h, s, v as double (%g), then the two flags as unsigned
    float h, s, v;
    std::memcpy(&h, hsv, 4);
    std::memcpy(&s, hsv + 4, 4);
    std::memcpy(&v, hsv + 8, 4);
    GDWriter w;
    w.put((double)h);
    w.raw(sep);
    w.put((double)s);
    w.raw(sep);
    w.put((double)v);
    w.raw(sep);
    w.put((unsigned)hsv[12]);
    w.raw(sep);
    w.put((unsigned)hsv[13]);
    return w.s;
}

void* GameToolbox__hsvFromString_s(void* out, const void* str)
{
    // GameToolbox::hsvFromString (2.2081 0x65510) on the key's string
    hsvFrom(*(const std::string*)str, (unsigned char*)out);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// GameObject::createWithKey + the class's state before any key: the emulated snapshot (GDObjectDefaults.gen.inc)
static std::unique_ptr<GDObj> createWithKey(int id, const GDDefRow** rowOut)
{
    const GDDefRow* row = defRow(id);
    if (!row) return nullptr;
    auto o = std::make_unique<GDObj>();
    applyWords(*o, kDefBase[row->cls]);
    applyWords(*o, row->start);
    o->f<int>(0x40c) = id;
    std::memcpy(o->color[0], row->main, 0x28);
    o->f<uint64_t>(0x450) = (uint64_t)(uintptr_t)o->color[0];
    if (row->hasDetail) {
        std::memcpy(o->color[1], row->detail, 0x28);
        o->f<uint64_t>(0x458) = (uint64_t)(uintptr_t)o->color[1];
    }
    o->cls = kDefClassNames[row->cls];
    *rowOut = row;
    return o;
}

// GameObject::objectFromVector (2.2091 0x29a210), the data part: keys -> fields in GD's order; the sprite/glow/
// particle setup it also does (addGlow, addColorSprite, setupCustomSprites, setRScale) is the renderer's business.
std::unique_ptr<GDObj> objectFromKeys(const GDKeys& K, void* layer, bool lowDetail)
{
    int highDetail = keyInt(K, 103);
    if (lowDetail && highDetail != 0) return nullptr;
    int key = 0, legacy = -1;
    if (K.exists(1)) {
        int id = atoi(K.val(1));
        // old ids GD loads as their replacements (legacy = the old id, for the fix-ups below)
        if (id == 0x2a5) key = 0x6c8;
        else if (id == 0x68) legacy = 0x68, key = 0x393;
        else if (id == 0xdd || id == 0x2cd || id == 0x2ce || id == 0x2e7) key = 899, legacy = id;
        else if (id == 0x2a3) key = 0x6c6;
        else if (id == 0x2a4) key = 0x6c7;
        else if (id == 0x3f0) key = 0x50c;
        else {
            key = id;
            if ((unsigned)(id - 0x7ac) < 0x30) key = 0x7ac;
        }
    }
    const GDDefRow* row = nullptr;
    auto po = createWithKey(key, &row);
    if (!po) return nullptr;
    GDObj& o = *po;

    float x = keyFloat(K, 2);
    float y = keyFloat(K, 3) + 90.0f;               // DAT_140835780
    if (std::isnan(x)) x = 0.0f;
    if (std::isnan(y)) y = 0.0f;
    bool flipX = keyInt(K, 4) != 0;
    bool flipY = keyInt(K, 5) != 0;
    float rot = keyFloat(K, 6);
    int layer1 = keyInt(K, 20), layer2 = keyInt(K, 61);
    o.f<int>(0x40c) = key;
    if (key == 9 || key == 0x6b3) o.f<int>(0x420) = 2;
    int zl = keyInt(K, 24);
    if (o.f<char>(0x468) == 0) o.f<int>(0x46c) = zl;
    o.f<int>(0x470) = keyInt(K, 25);
    o.f<bool>(0x4f3) = highDetail != 0;
    addToGroup(o, keyInt(K, 26));
    addToGroup(o, keyInt(K, 33));
    o.f<int>(0x370) = keyInt(K, 108);
    o.f<bool>(0x4c6) = keyInt(K, 121) != 0;
    {   // 343: >= 100 -> 100, negative -> 0
        short ch = 0;
        if (K.exists(343)) {
            int v = atoi(K.val(343));
            ch = v >= 100 ? 100 : v < 0 ? 0 : (short)v;
        }
        o.f<short>(0x3fc) = ch;
    }
    o.f<short>(0x3fe) = K.exists(446) ? (short)atoi(K.val(446)) : 0;
    loadGroupsFromString(o, K.str(57));
    o.f<bool>(0x486) = keyInt(K, 34) != 0;
    o.f<bool>(0x487) = keyInt(K, 279) != 0;
    // 274: the level's group-parent table gets it (FUN_14032ceb0); kept raw, written back by getSaveString
    o.parentGroups = K.str(274);
    o.f<bool>(0x49a) = !o.parentGroups.empty() && layer != nullptr;
    {   // scale: rounded to 1/1000 (DAT_140835aa4); legacy key 32 when neither 128 nor 129
        float sx = keyFloat(K, 128), sy = keyFloat(K, 129);
        auto setX = [&](float s) {
            float r = (float)(int)std::roundf(s * 1000.0f) / 1000.0f;
            o.f<float>(0x488) = r;
            o.f<float>(0x3e4) = r;
            o.f<float>(0x40) = 0.0f;
            o.f<char>(0x350) = 1;
            o.f<char>(0x368) = 1;
        };
        auto setY = [&](float s) {
            float r = (float)(int)std::roundf(s * 1000.0f) / 1000.0f;
            o.f<float>(0x48c) = r;
            o.f<float>(0x3e8) = r;
            o.f<float>(0x44) = 0.0f;
            o.f<char>(0x350) = 1;
            o.f<char>(0x368) = 1;
        };
        if (sx != 0.0f) setX(sx);
        if (sy != 0.0f) setY(sy);
        if (sx == 0.0f && sy == 0.0f && K.exists(32)) {
            float s = keyFloat(K, 32);
            if (s != 0.0f) {
                setX(s);
                setY(s);
            }
        }
        o.f<int>(0x3dc) = o.f<int>(0x488);
        o.f<int>(0x3e0) = o.f<int>(0x48c);
    }
    o.f<bool>(0x41b) = keyInt(K, 64) != 0;
    o.f<bool>(0x41a) = keyInt(K, 67) != 0;
    o.f<bool>(0x41c) = keyInt(K, 116) != 0;
    o.f<bool>(0x41d) = keyInt(K, 507) != 0;
    o.f<int>(0x530) = keyInt(K, 155);
    o.f<int>(0x534) = keyInt(K, 156);
    o.f<bool>(0x515) = keyInt(K, 134) != 0;
    o.f<bool>(0x516) = keyInt(K, 135) != 0;
    o.f<bool>(0x517) = keyInt(K, 136) != 0;
    o.f<bool>(0x518) = keyInt(K, 289) != 0;
    o.f<bool>(0x51c) = keyInt(K, 495) != 0;
    o.f<bool>(0x51d) = keyInt(K, 496) != 0;
    o.f<bool>(0x51e) = keyInt(K, 509) != 0;
    o.f<bool>(0x51b) = keyInt(K, 356) != 0;
    o.f<bool>(0x519) = keyInt(K, 137) != 0;
    o.f<bool>(0x51a) = keyInt(K, 193) != 0;
    o.f<bool>(0x3d1) = keyInt(K, 372) != 0;
    o.f<short>(0x418) = K.exists(497) ? (short)atoi(K.val(497)) : 0;
    o.f<bool>(0x280) = keyInt(K, 511) != 0;
    // virtual customSetup (+0x458): what it changes, from the emulated exe
    applyBytes(o, row->setup);
    if (const GDDefByte* ed = defEditorBytes(o.id())) applyBytes(o, ed);   // (GameObject +0x28d set: the object is in the editor)
    // virtual customObjectSetup (+0x4d0): the class's keys
    if (const GDClassFns* fns = classFns(o.cls))
        if (fns->setup) fns->setup(o.m, K);
    // addGlow, addColorSprite, then setupCustomSprites (+0x460): the data it sets (the renderer builds the sprites)
    applyBytes(o, row->sprites);
    // setFlipX/Y (+0x440/+0x448, 0x295390): the flags at +0x2c9/+0x2ca, then copies at +0x3ec/+0x3ed
    o.f<bool>(0x2c9) = flipX;
    o.f<bool>(0x2ca) = flipY;
    o.f<bool>(0x3ec) = flipX;
    o.f<bool>(0x3ed) = flipY;
    o.f<short>(0x4ba) = (short)layer1;
    o.f<short>(0x4bc) = (short)layer2;
    o.f<bool>(0x404) = keyInt(K, 96) != 0;
    {   // rotation: a solid (type 0, 21, 25) not at a multiple of 90 loses it unless No Touch
        int type = o.f<int>(0x3a0);
        bool solid = type == 0 || ((unsigned)(type - 0x15) & 0xfffffffbu) == 0;
        if (solid && !o.f<char>(0x4c6) && (int)rot != ((int)rot / 90) * 90) rot = 0.0f;
        o.f<float>(0x38) = rot;                     // setRotation (CCNode +0x38 / +0x3c)
        o.f<float>(0x3c) = rot;
        o.f<float>(0x3d4) = rot;
        o.f<float>(0x3d8) = rot;
        float rx = keyFloat(K, 131), ry = keyFloat(K, 132);
        if (rx != ry && (!solid || o.f<char>(0x4c6))) {
            o.f<float>(0x38) = rx;
            o.f<float>(0x3d4) = rx;
            o.f<float>(0x3c) = ry;
            o.f<float>(0x3d8) = ry;
        }
    }
    // setStartPos (+0x4c0, 0x28d700): +0x3c8 the point, +0x3b8/+0x3c0 as doubles, +0x4d0, then setPosition
    o.f<float>(0x3c8) = x;
    o.f<float>(0x3cc) = y;
    o.f<double>(0x3b8) = x;
    o.f<double>(0x3c0) = y;
    o.f<float>(0x4d0) = x;
    o.f<float>(0x4d4) = y;
    o.f<float>(0x4c) = x;
    o.f<float>(0x50) = y;
    if (legacy == 0x68) o.f<char>(0x5df) = 1;
    else if (legacy == 0xdd) o.f<int>(0x408) = 1;
    else if (legacy == 0x2cd) o.f<int>(0x408) = 2;
    else if (legacy == 0x2ce) o.f<int>(0x408) = 3;
    else if (legacy == 0x2e7) o.f<int>(0x408) = 4;
    // 41/43, 42/44: HSV of the main / detail colour (only when not GD's default)
    if (keyInt(K, 41) != 0) {
        unsigned char hsv[16];
        hsvFrom(K.str(43), hsv);
        if (!hsvIsDefault(hsv)) {
            o.color[0][0x20] = 1;
            std::memcpy(o.color[0] + 0x10, hsv, 16);
        }
    }
    if (keyInt(K, 42) != 0 && o.hasDetail()) {
        unsigned char hsv[16];
        hsvFrom(K.str(44), hsv);
        if (!hsvIsDefault(hsv)) {
            o.color[1][0x20] = 1;
            std::memcpy(o.color[1] + 0x10, hsv, 16);
        }
    }
    // 19: the 1.x colour slot; when set it replaces 21/22
    int legacyCol = keyInt(K, 19);
    static const int kLegacy[] = {0, 0x3ed, 0x3ee, 1, 2, 0x3ef, 3, 4, 0x3eb};
    if (legacyCol != 0) {
        if (legacyCol >= 1 && legacyCol <= 8) {
            int* c = (int*)(o.hasDetail() ? o.color[1] : o.color[0]);
            *c = kLegacy[legacyCol];
        }
        // any other non-zero value: neither 21 nor 22 is read (switchD default)
    } else {
        if (K.exists(21)) {
            int v = atoi(K.val(21));
            if (v < 0) v = 0;
            if (v >= 0x44e) *(int*)o.color[0] = 0x44d;
            else if (v != 0) *(int*)o.color[0] = v;
        }
        if (K.exists(22)) {
            int v = atoi(K.val(22));
            if (v < 0) v = 0;
            if (v >= 0x44e) v = 0x44d;
            if (v != 0 && o.hasDetail()) *(int*)o.color[1] = v;
        }
    }
    o.f<uint64_t>(0x40) = 0;
    return po;
}

// LevelEditorLayer::createObject (2.2091 0x3f0820), the data part. No customObjectSetup: a placed trigger keeps its
// class init's defaults; a start position gets a fresh LevelSettingsObject with kA9 set (StartPosObject::init 0x653340).
std::unique_ptr<GDObj> createObject(int id, float x, float y, int editorLayer)
{
    const GDDefRow* row = nullptr;
    auto po = createWithKey(id, &row);
    if (!po) return nullptr;
    GDObj& o = *po;
    if (id == 9 || id == 0x6b3) o.f<int>(0x420) = 2;
    applyBytes(o, row->setup);
    applyBytes(o, row->sprites);
    if (const GDDefByte* ed = defEditorBytes(o.id())) applyBytes(o, ed);
    if (editorLayer != -1) o.f<short>(0x4ba) = (short)editorLayer;
    setObjectPosition(o, x, y);
    if (id == 31) {
        o.startSettings = std::make_shared<GDLevelSettings>();
        o.startSettings->f<bool>(0x170) = true;
    }
    return po;
}

// GameObject::setStartPos (+0x4c0, 0x28d700): +0x3c8 the point, +0x3b8/+0x3c0 as doubles, +0x4d0, then setPosition
void setObjectPosition(GDObj& o, float x, float y)
{
    o.f<float>(0x3c8) = x;
    o.f<float>(0x3cc) = y;
    o.f<double>(0x3b8) = x;
    o.f<double>(0x3c0) = y;
    o.f<float>(0x4d0) = x;
    o.f<float>(0x4d4) = y;
    o.f<float>(0x4c) = x;
    o.f<float>(0x50) = y;
}

void addObjectToGroup(GDObj& o, int g) { addToGroup(o, g); }
int addObjectToGroupChecked(GDObj& o, int g)
{
    const int count = o.f<short>(0x498);
    if (count >= 10 || (unsigned)(g - 1) >= 9999u) return 0;
    for (int i = 0; i < count; i++)
        if (o.groups[i] == g) return -1;
    addToGroup(o, g);
    return 1;
}
void removeObjectFromGroup(GDObj& o, int g)
{
    short& count = o.f<short>(0x498);
    for (int i = 0; i < count; i++)
    {
        if (o.groups[i] != g) continue;
        for (int j = i; j + 1 < count; j++) o.groups[j] = o.groups[j + 1];
        o.groups[count - 1] = 0;
        count--;
        return;
    }
}
namespace
{
#include "EditorIdSets.gen.inc"
}
int getParentMode(GDObj& o)
{
    short m = o.f<short>(0x402);
    if (m == -1)
    {
        m = o.f<bool>(0x304) ? 4 : o.f<bool>(0x424) ? 1 : (short)parentModeForId(o.id());
        o.f<short>(0x402) = m;
    }
    return m;
}
bool isOrderObject(int id) { return isOrderId(id); }
void updateSpeedModType(GDObj& o)
{
    int v = 0;
    switch (o.id())
    {
    case 0x78e: v = -3; break;
    case 200: v = 1; break;
    case 202: v = 2; break;
    case 203: v = 3; break;
    case 0x536: v = 4; break;
    case 0x77d: v = -1; break;
    case 0x78f: v = -2; break;
    case 0xb54: v = -4; break;
    case 0xb56: case 0xbce: case 0xbd3: v = -5; break;
    }
    o.f<short>(0x706) = o.f<bool>(0x704) ? -1 : (short)v;
}
void saveActiveColors(GDObj& o)
{
    o.f<int>(0x3a4) = o.f<int>(0x3a0);
    if (o.f<bool>(0x41a)) o.f<bool>(0x412) = true;
    if (o.f<bool>(0x41b)) o.f<bool>(0x413) = true;
    bool free = o.f<bool>(0x4c6);
    if (free) o.f<int>(0x3a0) = 7;
    const int t = o.f<int>(0x3a0);
    if (t != 0 && ((unsigned)(t - 0x15) & 0xfffffffbu) != 0) free = true;
    o.f<bool>(0x36c) = free;
    o.f<bool>(0x511) = t == 7;
    o.f<bool>(0x512) = t == 7;
    if (o.f<bool>(0x516) && !o.f<bool>(0x28d)) o.f<bool>(0x3ef) = true;
}

// --- GameObject's transform methods (2.2091) --------------------------------------------------------------------------
void setPosition(GDObj& o, float x, float y)
{
    o.f<float>(0x4c) = x;
    o.f<float>(0x50) = y;
}

// 0x28d7a0: d = m_positionX (double +0x3b8) - the start x (+0x3c8); the new start = (float)(position - d); if it moved,
// +0x368 / +0x369 / +0x350 set, m_positionX = new start + d (y likewise), the start = the new one
void updateStartPos(GDObj& o)
{
    const float px = o.f<float>(0x4c), py = o.f<float>(0x50);
    const float sx = o.f<float>(0x3c8), sy = o.f<float>(0x3cc);
    const double dx = o.f<double>(0x3b8) - (double)sx;
    const double dy = o.f<double>(0x3c0) - (double)sy;
    const float nx = (float)((double)px - dx);
    const float ny = (float)((double)py - dy);
    if (!(sx == nx) || !(sy == ny)) {
        o.f<char>(0x368) = 1;
        o.f<char>(0x369) = 1;
        o.f<char>(0x350) = 1;
        o.f<double>(0x3b8) = (double)nx + dx;
        o.f<double>(0x3c0) = (double)ny + dy;
        o.f<float>(0x3c8) = nx;
        o.f<float>(0x3cc) = ny;
    }
}

// 0x28db90: updateStartPos; +0x3ec / +0x3ed = the flips; +0x3d4 / +0x3d8 = the rotation (less +0x2a8 / +0x2b0, rounded,
// when those are set); +0x3dc / +0x3e0 = m_scaleX - +0x2b8 / m_scaleY - +0x2bc
void updateStartValues(GDObj& o)
{
    updateStartPos(o);
    o.f<bool>(0x3ec) = o.f<bool>(0x2c9);
    o.f<bool>(0x3ed) = o.f<bool>(0x2ca);
    float rx = o.f<float>(0x38), ry = o.f<float>(0x3c);
    const float dx = o.f<float>(0x2a8);
    if (rx == ry) {
        if (dx != 0.0f) rx = std::roundf(rx - dx);
        o.f<float>(0x3d4) = rx;
        o.f<float>(0x3d8) = rx;
    } else {
        if (dx == 0.0f && o.f<float>(0x2b0) == 0.0f) {
            o.f<float>(0x3d4) = rx;
        } else {
            o.f<float>(0x3d4) = std::roundf(rx - dx);
            ry = std::roundf(ry - o.f<float>(0x2b0));
        }
        o.f<float>(0x3d8) = ry;
    }
    o.f<float>(0x3dc) = o.f<float>(0x488) - o.f<float>(0x2b8);
    o.f<float>(0x3e0) = o.f<float>(0x48c) - o.f<float>(0x2bc);
}

void setRotation(GDObj& o, float r)
{
    if (o.f<float>(0x38) == r && o.f<float>(0x3c) == r) return;
    o.f<char>(0x368) = 1;
    o.f<char>(0x369) = 1;
    o.f<char>(0x350) = 1;
    o.f<float>(0x38) = r;                          // CCSprite::setRotation: m_fRotationX = m_fRotationY
    o.f<float>(0x3c) = r;
}

void setRotationX(GDObj& o, float r)
{
    if (o.f<float>(0x38) == r) return;
    o.f<char>(0x368) = 1;
    o.f<char>(0x369) = 1;
    o.f<char>(0x350) = 1;
    o.f<float>(0x38) = r;
}

void setRotationY(GDObj& o, float r)
{
    if (o.f<float>(0x3c) == r) return;
    o.f<char>(0x368) = 1;
    o.f<char>(0x369) = 1;
    o.f<char>(0x350) = 1;
    o.f<float>(0x3c) = r;
}

void setFlipX(GDObj& o, bool f)
{
    if (o.f<bool>(0x2c9) == f) return;
    o.f<bool>(0x2c9) = f;
    o.f<float>(0x40) = -o.f<float>(0x40);          // setScaleX(-getScaleX())
}

void setFlipY(GDObj& o, bool f)
{
    if (o.f<bool>(0x2ca) == f) return;
    o.f<bool>(0x2ca) = f;
    o.f<float>(0x44) = -o.f<float>(0x44);
}

void updateCustomScaleX(GDObj& o, float k)
{
    const float v = (o.f<bool>(0x2c9) ? -1.0f : 1.0f) * k * o.f<float>(0x488);
    if (v != o.f<float>(0x40)) o.f<float>(0x40) = v;
}

void updateCustomScaleY(GDObj& o, float k)
{
    const float v = (o.f<bool>(0x2ca) ? -1.0f : 1.0f) * k * o.f<float>(0x48c);
    if (v != o.f<float>(0x44)) o.f<float>(0x44) = v;
}

void setObjectScaleX(GDObj& o, float s)
{
    const float v = (float)(int)std::roundf(s * 1000.0f) / 1000.0f;
    o.f<float>(0x40) = 0.0f;
    o.f<float>(0x488) = v;
    o.f<float>(0x3e4) = v;
    updateCustomScaleX(o, 1.0f);
    o.f<char>(0x350) = 1;
    o.f<char>(0x368) = 1;
}

void setObjectScaleY(GDObj& o, float s)
{
    const float v = (float)(int)std::roundf(s * 1000.0f) / 1000.0f;
    o.f<float>(0x44) = 0.0f;
    o.f<float>(0x48c) = v;
    o.f<float>(0x3e8) = v;
    updateCustomScaleY(o, 1.0f);
    o.f<char>(0x350) = 1;
    o.f<char>(0x368) = 1;
}

std::unique_ptr<GDObj> objectFromString(const std::string& s, void* layer)
{
    auto o = objectFromKeys(GDKeys::parse(s), layer, false);
    // the level loader (LevelEditorLayer::createObjectsFromString 0x3f0150) gives a start position its settings:
    // StartPosObject::loadSettingsFromString(the whole object string)
    if (o && o->id() == 31) o->startSettings = GDLevelSettings::fromString(s);
    return o;
}

// ---------------------------------------------------------------------------------------------------------------
// GameObject::getSaveString (2.2091 0x29c200)
std::string GameObject__getSaveString(void* self, void* layer)
{
    const unsigned char* p = (const unsigned char*)self;
    auto I = [&](int off) { return *(const int*)(p + off); };
    auto B = [&](int off) { return *(const unsigned char*)(p + off); };
    auto S = [&](int off) { return *(const short*)(p + off); };
    auto F = [&](int off) { return *(const float*)(p + off); };
    GDWriter w;
    auto key = [&](int k) {
        w.raw(",");
        w.put(k);
        w.raw(",");
    };
    w.put(1);
    w.raw(",");
    w.put(I(0x40c));
    float x = F(0x4c), y = F(0x50) - 90.0f;       // getPosition (+0xc8), y - DAT_140835780
    key(2);
    if ((float)(int)x == x) w.put((int)x); else w.put((double)x);
    key(3);
    if ((float)(int)y == y) w.put((int)y); else w.put((double)y);
    if (B(0x404)) key(96), w.put(1);
    if (B(0x515)) key(134), w.put((unsigned)B(0x515));
    if (B(0x516)) key(135), w.put((unsigned)B(0x516));
    if (B(0x280)) key(511), w.put((unsigned)B(0x280));
    if (B(0x517)) key(136), w.put((unsigned)B(0x517));
    if (B(0x518)) key(289), w.put((unsigned)B(0x518));
    if (B(0x51c)) key(495), w.put((unsigned)B(0x51c));
    if (B(0x51d)) key(496), w.put((unsigned)B(0x51d));
    if (B(0x51e)) key(509), w.put((unsigned)B(0x51e));
    if (B(0x51b)) key(356), w.put((unsigned)B(0x51b));
    if (B(0x3d1)) key(372), w.put((unsigned)B(0x3d1));
    if (S(0x418)) key(497), w.put((int)S(0x418));
    if (B(0x519)) key(137), w.put((unsigned)B(0x519));
    if (B(0x51a)) key(193), w.put((unsigned)B(0x51a));
    if (B(0x4c6)) key(121), w.put((unsigned)B(0x4c6));
    if (S(0x3fc)) key(343), w.put((int)S(0x3fc));
    if (S(0x3fe)) key(446), w.put((int)S(0x3fe));
    if (B(0x2c9)) key(4), w.put(1);                 // isFlipX (+0x4f8)
    if (B(0x2ca)) key(5), w.put(1);                 // isFlipY (+0x500)
    if (0 < I(0x370)) key(108), w.put(I(0x370));
    if (S(0x4ba)) key(20), w.put((int)S(0x4ba));
    if (S(0x4bc)) key(61), w.put((int)S(0x4bc));
    if (B(0x4f3)) key(103), w.put((unsigned)B(0x4f3));
    if (0 < S(0x498)) {
        key(57);
        const short* g = (const short*)(uintptr_t)*(const uint64_t*)(p + 0x490);
        GDWriter gw;
        bool first = true;
        for (int i = 0; i < 10; i++) {
            if (0 < g[i]) {
                if (!first) gw.raw(".");
                gw.put((int)g[i]);
                first = false;
            }
        }
        w.raw(gw.s);
    }
    if (B(0x49a) && layer) {
        // FUN_14032ccd0(layer, obj): the parent groups the level holds for this object - the editor keeps the
        // string it loaded (GDObj::parentGroups, reached through the layer slot)
        const std::string& parents = *(const std::string*)layer;
        if (!parents.empty()) key(274), w.raw(parents);
    }
    if (B(0x41b)) key(64), w.put(1);
    if (B(0x41a)) key(67), w.put(1);
    if (B(0x41c)) key(116), w.put((unsigned)B(0x41c));
    if (B(0x41d)) key(507), w.put((unsigned)B(0x41d));
    if (0 < I(0x530)) key(155), w.put(I(0x530));
    if (0 < I(0x534)) key(156), w.put(I(0x534));
    if (I(0x434)) key(53), w.put(I(0x434));
    if (I(0x470)) key(25), w.put(I(0x470));
    {   // rotation: (r - (int)(r / 360) * 360), rounded to 1/100 (0x29d0f8)
        auto norm = [](float r) {
            float t = r - (float)((int)(r / 360.0f) * 360);
            return std::roundf(t * 100.0f) / 100.0f;
        };
        float rx = norm(F(0x38)), ry = norm(F(0x3c));
        if (rx == ry) {
            if (rx != 0.0f) key(6), w.put((double)rx);
        } else {
            key(131), w.put((double)rx);
            key(132), w.put((double)ry);
        }
    }
    const unsigned char* mainc = (const unsigned char*)(uintptr_t)*(const uint64_t*)(p + 0x450);
    const unsigned char* detc = (const unsigned char*)(uintptr_t)*(const uint64_t*)(p + 0x458);
    if (*(const int*)mainc) key(21), w.put(*(const int*)mainc);
    if (detc && *(const int*)detc) key(22), w.put(*(const int*)detc);
    if (I(0x46c)) key(24), w.put(I(0x46c));
    if (F(0x488) != 1.0f) key(128), w.put((double)F(0x488));
    if (F(0x48c) != 1.0f) key(129), w.put((double)F(0x48c));
    if (B(0x486)) key(34), w.put((unsigned)B(0x486));
    if (B(0x487)) key(279), w.put((unsigned)B(0x487));
    if (!hsvIsDefault(mainc + 0x10)) {
        key(41), w.put(1);
        key(43), w.raw(GameToolbox__stringFromHSV(mainc + 0x10, "a"));
    }
    if (detc && !hsvIsDefault(detc + 0x10)) {
        key(42), w.put(1);
        key(44), w.raw(GameToolbox__stringFromHSV(detc + 0x10, "a"));
    }
    return w.s;
}

// ---------------------------------------------------------------------------------------------------------------
// Class (de)serialisers whose data GD keeps in std::string / gd::vector / std::set members (MSVC x64 layout).

const std::string& GDStr(void* obj, int off) { return ((GDObj*)obj)->strings[off]; }

namespace {

GDObj& objOf(void* m) { return *(GDObj*)m; }      // GDObj::m is the first member

// GD's split into a CCArray (FUN_140637340): every '.'-separated piece, empty ones included, except an empty last
// one; CCString::intValue = atoi
std::vector<int> dotInts(const std::string& s)
{
    std::vector<int> out;
    size_t pos = 0;
    while (true) {
        size_t dot = s.find('.', pos);
        std::string piece = s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
        if (piece.empty() && dot == std::string::npos) break;
        out.push_back(atoi(piece.c_str()));
        if (dot == std::string::npos) break;
        pos = dot + 1;
    }
    return out;
}

} // namespace
void pairListSync(GDObj& o)
{
    uint64_t begin = (uint64_t)(uintptr_t)o.intList.data();
    o.f<uint64_t>(0x740) = begin;
    o.f<uint64_t>(0x748) = begin + o.intList.size() * 4;
    o.f<uint64_t>(0x750) = begin + o.intList.size() * 4;
}
namespace {

// pairs a.b.c.d... -> the gd::vector at +0x740 of {a, a, b, 0} (FUN_1405d4b60 = emplace_back); an odd last piece
// pairs with 0 (GD would read past the array)
void pairListFrom(GDObj& o, const std::string& s)
{
    auto v = dotInts(s);
    o.intList.clear();
    for (size_t i = 0; i < v.size(); i += 2) {
        int a = v[i], b = i + 1 < v.size() ? v[i + 1] : 0;
        o.intList.insert(o.intList.end(), {a, a, b, 0});
    }
    pairListSync(o);
}

void effectThen(void* self, const GDKeys& K) { EffectGameObject__customObjectSetup(self, K); }

} // namespace

// SpawnTriggerGameObject::customObjectSetup (0x65a5e0)
void SpawnTriggerGameObject__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    effectThen(self, K);
    o.f<int>(0x5c8) = keyInt(K, 51);
    o.f<float>(0x780) = keyFloat(K, 63);
    o.f<float>(0x784) = keyFloat(K, 556);
    o.f<bool>(0x691) = keyInt(K, 102) != 0;
    o.f<bool>(0x692) = keyInt(K, 441) != 0;
    o.f<bool>(0x788) = keyInt(K, 581) != 0;
    if (!K.str(442).empty()) pairListFrom(o, K.str(442));
}

// RandTriggerGameObject::customObjectSetup (0x6557e0)
void RandTriggerGameObject__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    effectThen(self, K);
    o.f<bool>(0x675) = keyInt(K, 56) != 0;
    pairListFrom(o, K.str(152));
}

// SequenceTriggerGameObject::customObjectSetup (0x6560a0); +0x7e8 = the sum of the counts
void SequenceTriggerGameObject__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    effectThen(self, K);
    o.f<float>(0x7d8) = keyFloat(K, 437);
    o.f<int>(0x7dc) = keyInt(K, 436);
    o.f<int>(0x7e0) = keyInt(K, 439);
    o.f<float>(0x7e4) = keyFloat(K, 438);
    o.f<bool>(0x7ec) = keyInt(K, 505) != 0;
    pairListFrom(o, K.str(435));
    unsigned sum = 0;
    for (size_t i = 0; i < o.intList.size(); i += 4) sum += (unsigned)o.intList[i + 2];
    o.f<unsigned>(0x7e8) = sum;
}

// EventLinkTrigger::customObjectSetup (0x659e10): key 430's ids into the std::set<int> at +0x740 / +0x748, laid out
// as a right-leaning chain in ascending order (walks the same as the MSVC tree in getSaveString).
void EventLinkTrigger__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    effectThen(self, K);
    o.f<int>(0x5c8) = keyInt(K, 51);
    o.f<int>(0x754) = keyInt(K, 447);
    o.f<int>(0x758) = keyInt(K, 525);
    o.f<bool>(0x750) = keyInt(K, 431) != 0;
    std::vector<int> ids;
    const std::string& s = K.str(430);
    if (!s.empty()) {
        // FUN_14047f5f0: split on '.', each atoi, inserted into the set (sorted, unique)
        size_t pos = 0;
        while (true) {
            size_t dot = s.find('.', pos);
            ids.push_back(atoi(s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos).c_str()));
            if (dot == std::string::npos) break;
            pos = dot + 1;
        }
    }
    setEventLinkIds(o, ids);
}

// the std::set<int> at +0x740 / +0x748, as a right-leaning chain in ascending order (above)
void setEventLinkIds(GDObj& o, std::vector<int> ids)
{
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    // node i at nodes[4 * (i + 1)]: [0] left [1] parent [2] right [3] = color/isnil (byte 0x18/0x19) + value (0x1c)
    size_t n = ids.size();
    o.nodes.assign(4 * (n + 1), 0);
    auto node = [&](size_t i) { return (uint64_t)(uintptr_t)&o.nodes[4 * i]; };   // 0 = head
    uint64_t head = node(0);
    o.nodes[0] = n ? node(1) : head;                          // head->left = min
    o.nodes[1] = n ? node(1) : head;                          // head->parent = root
    o.nodes[2] = n ? node(n) : head;                          // head->right = max
    o.nodes[3] = (uint64_t)1 << 8;                            // head isnil
    for (size_t i = 1; i <= n; i++) {
        uint64_t* nd = &o.nodes[4 * i];
        nd[0] = head;                                         // left: nil
        nd[1] = i == 1 ? head : node(i - 1);                  // parent
        nd[2] = i == n ? head : node(i + 1);                  // right
        nd[3] = (uint64_t)(uint32_t)ids[i - 1] << 32;         // color 0, isnil 0, value at +0x1c
    }
    o.f<uint64_t>(0x740) = head;
    o.f<uint64_t>(0x748) = n;
}

std::vector<int> eventLinkIds(const GDObj& o)
{
    std::vector<int> ids;
    const size_t n = (size_t)o.f<uint64_t>(0x748);
    for (size_t i = 1; i <= n && 4 * i + 3 < o.nodes.size(); i++) ids.push_back((int)(o.nodes[4 * i + 3] >> 32));
    return ids;
}

// ParticleGameObject::customObjectSetup (0x6419d0): key 145 = the particle string, stored as is (+0x5b8; GD also
// parses it into the struct at +0x5e0 for the emitter); 146 -> +0x331, 147 -> +0x708, 211 -> +0x710
void ParticleGameObject__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    EnhancedGameObject__customObjectSetup(self, K);
    o.strings[0x5b8] = K.str(145);
    o.f<uint64_t>(0x5c8) = o.strings[0x5b8].size();
    o.f<bool>(0x331) = keyInt(K, 146) != 0;
    o.f<bool>(0x708) = keyInt(K, 147) != 0;
    o.f<bool>(0x710) = keyInt(K, 211) != 0;
}

namespace {
// cocos2d::ZipUtils::base64URLDecode / base64URLEncode: base64 with '-' '_' for '+' '/', '=' padding on encode
const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
std::string b64urlEncode(const std::string& in)
{
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8 | (uint8_t)in[i + 2];
        out += kB64[v >> 18 & 63], out += kB64[v >> 12 & 63], out += kB64[v >> 6 & 63], out += kB64[v & 63];
    }
    if (i + 1 == in.size()) {
        uint32_t v = (uint8_t)in[i] << 16;
        out += kB64[v >> 18 & 63], out += kB64[v >> 12 & 63], out += "==";
    } else if (i + 2 == in.size()) {
        uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8;
        out += kB64[v >> 18 & 63], out += kB64[v >> 12 & 63], out += kB64[v >> 6 & 63], out += '=';
    }
    return out;
}
std::string b64urlDecode(const std::string& in)
{
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : in) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '-' || c == '+') v = 62;
        else if (c == '_' || c == '/') v = 63;
        else if (c == '=') break;
        else continue;
        acc = acc << 6 | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)(acc >> bits & 0xff);
        }
    }
    return out;
}
} // namespace

// TextGameObject::customObjectSetup (0x2a4a70): 488 -> updateTextKerning (+0x570), 31 -> base64URLDecode -> text
void TextGameObject__customObjectSetup(void* self, const GDKeys& K)
{
    GDObj& o = objOf(self);
    o.f<int>(0x570) = keyInt(K, 488);
    o.text = K.exists(31) ? b64urlDecode(K.str(31)) : std::string();
}

// TextGameObject::getSaveString (0x2a4c10): GameObject's string, ",31," + base64URLEncode(text) (empty text -> ""),
// then 488 when non-zero
std::string TextGameObject__getSaveString(void* self, void* layer)
{
    GDObj& o = objOf(self);
    GDWriter w;
    w.raw(GameObject__getSaveString(self, layer));
    w.raw(",");
    w.put(31);
    w.raw(",");
    if (!o.text.empty()) w.raw(b64urlEncode(o.text));
    if (o.f<int>(0x570) != 0) {
        w.raw(",");
        w.put(0x1e8);
        w.raw(",");
        w.put(o.f<int>(0x570));
    }
    return w.s;
}

// StartPosObject::customObjectSetup (0x6534f0) = EffectGameObject's; the level loader then calls
// StartPosObject::loadSettingsFromString (0x653450) with the whole object string (objectFromString below)
void StartPosObject__customObjectSetup(void* self, const GDKeys& K) { EffectGameObject__customObjectSetup(self, K); }

// StartPosObject::getSaveString (0x653500): EffectGameObject's string, then "," + its LevelSettingsObject's
std::string StartPosObject__getSaveString(void* self, void* layer)
{
    GDObj& o = objOf(self);
    std::string s = EffectGameObject__getSaveString(self, layer);
    if (o.startSettings) s += "," + o.startSettings->saveString();
    return s;
}

// ---------------------------------------------------------------------------------------------------------------
// LevelSettingsObject / ColorAction / GJEffectManager (2.2091, references/decomps/gd-2.2091-ghidra/out/lso/)

GDColorAction::GDColorAction()
{
    // ColorAction::create (0x363310)
    std::memset(m, 0, sizeof m);
    f<float>(0x40) = 1.0f;
    f<float>(0x60) = 1.0f;
    f<float>(0x64) = 1.0f;
    f<float>(0x6c) = 1.0f;                     // HSV default {0, 1, 1, 0, 0} (DAT_1408fe490)
    f<float>(0x70) = 1.0f;
    m[0x48] = m[0x49] = m[0x4a] = 0xff;        // DAT_140703460: white, from-colour too
    m[0x4b] = m[0x4c] = m[0x4d] = 0xff;
    f<int>(0x58) = -1;
}

namespace {

// cocos2d::CCString as GD reads dictionary values
bool csBool(const std::string& s) { return !(s.empty() || s == "0" || s == "false"); }
int csInt(const std::string& s) { return atoi(s.c_str()); }
float csFloat(const std::string& s) { return (float)atof(s.c_str()); }

// GameToolbox::stringSetupToMap / stringSetupToDict: "k,v,k,v" pairs (a repeated key: the last one)
std::map<std::string, std::string> setupPairs(const std::string& s, char sep)
{
    std::map<std::string, std::string> out;
    std::vector<std::string> p;
    size_t pos = 0;
    while (true) {
        size_t c = s.find(sep, pos);
        p.push_back(s.substr(pos, c == std::string::npos ? std::string::npos : c - pos));
        if (c == std::string::npos) break;
        pos = c + 1;
    }
    for (size_t i = 0; i + 1 < p.size(); i += 2) out[p[i]] = p[i + 1];
    return out;
}

// ColorAction::setupFromMap (0x363da0): a missing key reads as "" (std::map operator[])
void colorSetupFromString(GDColorAction& a, const std::string& s)
{
    auto mp = setupPairs(s, '_');
    auto get = [&](const char* k) -> const std::string& { return mp[k]; };
    a.m[0x48] = (unsigned char)atoi(get("1").c_str());
    a.m[0x49] = (unsigned char)atoi(get("2").c_str());
    a.m[0x4a] = (unsigned char)atoi(get("3").c_str());
    a.m[0x4b] = (unsigned char)atoi(get("11").c_str());
    a.m[0x4c] = (unsigned char)atoi(get("12").c_str());
    a.m[0x4d] = (unsigned char)atoi(get("13").c_str());
    a.f<int>(0x58) = atoi(get("4").c_str());
    a.f<float>(0x50) = (float)atof(get("16").c_str());
    if (a.f<int>(0x5c) == 0) a.f<int>(0x5c) = atoi(get("6").c_str());
    a.f<bool>(0x54) = atof(get("5").c_str()) != 0.0;
    a.f<bool>(0x7d) = atoi(get("17").c_str()) != 0;
    a.f<float>(0x60) = 1.0f;
    if (0 < atoi(get("8").c_str())) a.f<float>(0x60) = (float)atof(get("7").c_str());
    a.f<float>(0x64) = (float)atof(get("15").c_str());
    a.f<int>(0x78) = atoi(get("9").c_str());
    hsvFrom(get("10"), a.m + 0x68);
    a.f<float>(0x44) = (float)atof(get("14").c_str());
    a.f<bool>(0x39) = atoi(get("19").c_str()) != 0;
}

// ColorAction::writeSaveString (0x363580)
void colorWrite(const GDColorAction& a, GDWriter& w)
{
    auto kv = [&](const char* k) {
        w.raw(k);
        w.raw("_");
    };
    kv("1"), w.put((unsigned)a.m[0x48]), w.raw("_");
    kv("2"), w.put((unsigned)a.m[0x49]), w.raw("_");
    kv("3"), w.put((unsigned)a.m[0x4a]), w.raw("_");
    if (a.m[0x39]) kv("19"), w.put((unsigned)a.m[0x39]), w.raw("_");
    if (a.m[0x4b] || a.m[0x4c] || a.m[0x4d]) {
        kv("11"), w.put((unsigned)a.m[0x4b]), w.raw("_");
        kv("12"), w.put((unsigned)a.m[0x4c]), w.raw("_");
        kv("13"), w.put((unsigned)a.m[0x4d]), w.raw("_");
    }
    if (a.f<int>(0x58) != 0) kv("4"), w.put(a.f<int>(0x58)), w.raw("_");
    if (a.f<float>(0x50) != 0.0f) kv("16"), w.put((double)a.f<float>(0x50)), w.raw("_");
    kv("6"), w.put(a.f<int>(0x5c)), w.raw("_");
    if (a.m[0x54]) kv("5"), w.put((unsigned)a.m[0x54]), w.raw("_");
    kv("7"), w.put((double)a.f<float>(0x60)), w.raw("_");
    kv("15"), w.put((double)a.f<float>(0x64)), w.raw("_");
    if (a.m[0x7d]) kv("17"), w.put(1), w.raw("_");
    if (a.f<int>(0x78) != 0) kv("9"), w.put(a.f<int>(0x78)), w.raw("_");
    if (!hsvIsDefault(a.m + 0x68)) kv("10"), w.raw(GameToolbox__stringFromHSV(a.m + 0x68, "a")), w.raw("_");
    if (0.0f < a.f<float>(0x44)) kv("14"), w.put((double)a.f<float>(0x44)), w.raw("_");
    kv("18"), w.put(a.f<int>(0x80)), w.raw("_");
    kv("8"), w.put(1);
}

// the kA keys LevelSettingsObject::objectFromDict (0x410b20) reads and getSaveString (0x40ed20) writes, by offset
enum KAType { KB, KI, KF };
struct KAField { const char* key; KAType type; int off; };
// written only when the settings are not a start position's (+0x170 = kA9), after kS38
const KAField kLevelOnly[] = {
    {"kA13", KF, 0x158}, {"kA15", KB, 0x15c}, {"kA16", KB, 0x15d}, {"kA14", KB, -1},   // -1: the guidelines string
    {"kA6", KI, 0x160}, {"kA7", KI, 0x164}, {"kA25", KI, 0x16c}, {"kA17", KI, 0x1b0}, {"kA18", KI, 0x168},
    {"kS39", KI, 0x1ac},
};
const KAField kAlways[] = {
    {"kA2", KI, 0x148}, {"kA3", KB, 0x150}, {"kA8", KB, 0x151}, {"kA4", KI, 0x14c}, {"kA9", KB, 0x170},
    {"kA10", KB, 0x154}, {"kA22", KB, 0x155}, {"kA23", KB, 0x1b4}, {"kA24", KB, 0x1b5}, {"kA27", KB, 0x1c8},
    {"kA40", KB, 0x1d0}, {"kA57", KB, 0x1d1}, {"kA58", KB, 0x1d2}, {"kA48", KB, 0x1d6}, {"kA41", KB, 0x1d3},
    {"kA42", KB, 0x1d4}, {"kA63", KB, 0x152}, {"kA29", KB, 0x153}, {"kA31", KB, 0x1c9}, {"kA32", KB, 0x1ca},
    {"kA36", KI, 0x1c4}, {"kA43", KB, 0x1b6}, {"kA44", KI, 0x1b8}, {"kA45", KB, 0x1d5}, {"kA46", KB, 0x15e},
    {"kA47", KI, 0x1bc}, {"kA33", KB, 0x1cb}, {"kA34", KB, 0x1cc}, {"kA35", KB, 0x1c0}, {"kA37", KB, 0x1cd},
    {"kA38", KB, 0x1ce}, {"kA39", KB, 0x1cf}, {"kA19", KI, 0x174}, {"kA26", KI, 0x178}, {"kA20", KB, 0x172},
    {"kA21", KB, 0x1d8}, {"kA49", KB, 0x1d7}, {"kA50", KB, 0x1d9}, {"kA51", KI, 0x1dc}, {"kA52", KF, 0x1e4},
};
const KAField kAfter[] = {{"kA54", KI, 0x1e0}, {"kA61", KI, 0x2b8}, {"kA11", KB, 0x171}};

void readField(GDLevelSettings& s, const KAField& k, const std::string& v)
{
    if (k.off < 0) return;
    if (k.type == KB) s.f<bool>(k.off) = csBool(v);
    else if (k.type == KI) s.f<int>(k.off) = csInt(v);
    else s.f<float>(k.off) = csFloat(v);
}

void writeField(const GDLevelSettings& s, const KAField& k, GDWriter& w)
{
    w.raw(k.key);
    w.raw(",");
    if (k.off < 0) w.raw(s.guidelines);
    else if (k.type == KB) w.put((unsigned)s.m[k.off]);
    else if (k.type == KI) w.put(s.f<int>(k.off));
    else w.put((double)s.f<float>(k.off));
    w.raw(",");
}

} // namespace

void setupColorFromString(GDColorAction& action, const std::string& s) { colorSetupFromString(action, s); }

std::string colorActionString(const GDColorAction& action)
{
    GDWriter w;
    colorWrite(action, w);
    return w.str();
}

GDLevelSettings::GDLevelSettings()
{
    // LevelSettingsObject::init (0x40ea10): the effect manager's first channels, in this dictionary order
    std::memset(m, 0, sizeof m);
    struct Def { int id; unsigned char r, g, b; bool blend; };
    static const Def kDefs[] = {{1000, 40, 125, 255, false}, {1001, 0, 102, 255, false}, {1009, 0, 102, 255, false},
                                {1002, 255, 255, 255, true}, {1013, 40, 125, 255, false}, {1014, 40, 125, 255, false}};
    for (const Def& d : kDefs) {
        auto a = std::make_unique<GDColorAction>();
        a->m[0x48] = d.r, a->m[0x49] = d.g, a->m[0x4a] = d.b;
        a->m[0x54] = d.blend;
        a->f<int>(0x5c) = d.id;
        colors.push_back(std::move(a));
    }
    m[0x1c8] = m[0x1c9] = m[0x1ca] = m[0x1cb] = 1;
    m[0x1d0] = m[0x1d1] = m[0x1d2] = m[0x1d3] = 1;
    m[0x1d5] = m[0x1d6] = 1;
    m[0x1cc] = m[0x1cd] = m[0x1ce] = m[0x1cf] = 1;
    m[0x1d4] = 1;
}

GDColorAction& GDLevelSettings::colorAction(int channel)
{
    // GJEffectManager::getColorAction (0x365ef0): clamped 0..1101, created and appended when missing
    channel = std::max(0, std::min(channel, 0x44d));
    for (auto& a : colors)
        if (a->channel() == channel) return *a;
    auto a = std::make_unique<GDColorAction>();
    a->f<int>(0x5c) = channel;
    colors.push_back(std::move(a));
    return *colors.back();
}

void GDLevelSettings::setColorAction(std::unique_ptr<GDColorAction> a)
{
    // GJEffectManager::setColorAction (0x366100) -> CCDictionary::setObject: an existing key's element is removed
    // and the new one appended (cocos2d-x replaces by remove + add)
    int ch = std::max(0, std::min(a->channel(), 0x44d));
    a->f<int>(0x5c) = ch;
    for (size_t i = 0; i < colors.size(); i++)
        if (colors[i]->channel() == ch) {
            colors.erase(colors.begin() + i);
            break;
        }
    colors.push_back(std::move(a));
}

std::unique_ptr<GDLevelSettings> GDLevelSettings::fromString(const std::string& str)
{
    // objectFromString / StartPosObject::loadSettingsFromString: GameToolbox::stringSetupToDict, objectFromDict
    auto dict = setupPairs(str, ',');
    auto has = [&](const char* k) { return dict.count(k) != 0; };
    auto val = [&](const char* k) -> std::string { auto it = dict.find(k); return it == dict.end() ? "" : it->second; };
    auto s = std::make_unique<GDLevelSettings>();
    for (const KAField& k : kLevelOnly) readField(*s, k, val(k.key));
    for (const KAField& k : kAlways) readField(*s, k, val(k.key));
    for (const KAField& k : kAfter) readField(*s, k, val(k.key));
    s->guidelines = val("kA14");          // FUN_140132c80
    s->kA53 = val("kA53");                // FUN_1403ecce0
    if (has("kA55")) s->kA55 = val("kA55");
    if (has("kA56")) s->kA56 = val("kA56");
    if (has("kA59")) s->kA59 = val("kA59");
    if (has("kA62")) s->kA62 = val("kA62");
    if (has("kA60")) s->kA60 = val("kA60").empty() ? std::string() : b64urlDecode(val("kA60"));
    if (!s->isStartPos()) {
        if (has("kS38")) {
            // GJEffectManager::setupFromString (0x36e470): '|' pieces (an empty last one dropped), each a new
            // ColorAction; channels above 1101 are dropped
            const std::string& list = dict["kS38"];
            size_t pos = 0;
            while (true) {
                size_t bar = list.find('|', pos);
                std::string piece = list.substr(pos, bar == std::string::npos ? std::string::npos : bar - pos);
                if (piece.empty() && bar == std::string::npos) break;
                auto a = std::make_unique<GDColorAction>();
                colorSetupFromString(*a, piece);
                if (a->channel() < 0x44e) s->setColorAction(std::move(a));
                if (bar == std::string::npos) break;
                pos = bar + 1;
            }
        } else if (has("kS29")) {
            // 2.0-era channel keys
            static const std::pair<const char*, int> kOld[] = {{"kS29", 1000}, {"kS30", 1001}, {"kS31", 1002},
                {"kS32", 1004}, {"kS33", 1}, {"kS34", 2}, {"kS35", 3}, {"kS36", 4}, {"kS37", 1003}};
            for (auto& [k, ch] : kOld) {
                GDColorAction& a = s->colorAction(ch);
                colorSetupFromString(a, val(k));
                if (ch == 1002) a.m[0x54] = 1;
            }
        }
        // else kS1..: LevelSettingsObject::setupColorsFromLegacyMode (0x412c60) - 1.x levels, NOT PORTED
    }
    return s;
}

std::string GDLevelSettings::saveString() const
{
    GDWriter w;
    if (!isStartPos()) {
        w.raw("kS38,");
        for (const auto& a : colors) {
            // a channel is written unless it is a default white one below 1000
            if (999 < a->channel() || a->m[0x48] != 0xff || a->m[0x49] != 0xff || a->m[0x4a] != 0xff || a->m[0x54] ||
                a->f<float>(0x60) != 1.0f || a->f<int>(0x78) != 0 || 0 < a->f<int>(0x58)) {
                colorWrite(*a, w);
                w.raw("|");
            }
        }
        w.raw(",");
        for (const KAField& k : kLevelOnly) writeField(*this, k, w);
    }
    for (const KAField& k : kAlways) writeField(*this, k, w);
    w.raw("kA53,");
    w.raw(kA53);
    w.raw(",");
    writeField(*this, kAfter[0], w);          // kA54
    if (!kA55.empty()) w.raw("kA55");
    w.raw(",");
    w.raw(kA55);
    w.raw(",");
    if (!kA56.empty()) w.raw("kA56");
    w.raw(",");
    w.raw(kA56);
    w.raw(",");
    if (!kA59.empty()) w.raw("kA59");
    w.raw(",");
    w.raw(kA59);
    w.raw(",");
    if (f<int>(0x2b8) != 0 && !kA62.empty() && !kA60.empty()) {
        writeField(*this, kAfter[1], w);      // kA61
        w.raw("kA62,");
        w.raw(kA62);
        w.raw(",kA60,");
        w.raw(b64urlEncode(kA60));
        w.raw(",");
    }
    w.raw("kA11,");
    w.put((unsigned)m[0x171]);
    return w.s;
}

std::string saveString(const GDObj& o, bool inLevel)
{
    const GDClassFns* fns = classFns(o.cls);
    // the layer slot carries the object's parent-group string (274) - see GameObject__getSaveString
    void* layer = inLevel ? (void*)&o.parentGroups : nullptr;
    return fns && fns->save ? fns->save((void*)o.m, layer) : GameObject__getSaveString((void*)o.m, layer);
}

namespace {

bool inGroup(const GDObj& o, int g)
{
    short n = o.f<short>(0x498);
    for (int i = 0; i < n && i < (int)o.groups.size(); i++)
        if (o.groups[i] == g) return true;
    return false;
}

// GameObject::addToColorGroup (0x299a20): as addToGroup - up to 10, 1..9999, no duplicates
void addToColorGroup(GDObj& o, int g)
{
    short& count = o.f<short>(0x4a8);
    if (count >= 10 || (unsigned)(g - 1) >= 9999) return;
    if (o.colorGroups.size() < 10) o.colorGroups.resize(10, 0);
    o.f<uint64_t>(0x4a0) = (uint64_t)(uintptr_t)o.colorGroups.data();
    for (int i = 0; i < count; i++)
        if (o.colorGroups[i] == g) return;
    o.colorGroups[count] = (short)g;
    count++;
}

// a GJSpriteColor's channel as getColorKey reads it: the set one, its default when 0 / the same
int resolvedChannel(const unsigned char* c)
{
    int id = ((const int*)c)[0], def = ((const int*)c)[1];
    return def == id || id == 0 ? def : id;
}

// GameObject::getColorKey (2.2091 0x299db0) with colorGroups = true (getLevelString's call)
std::string colorKey(const GDObj& o, bool main)
{
    if (!main && o.f<char>(0x416)) main = true;
    GDWriter w;
    auto hsv = [&](const unsigned char* c) {
        w.raw(".");
        w.put((double)*(const float*)(c + 0x10));
        w.put((double)*(const float*)(c + 0x14));
        w.put((double)*(const float*)(c + 0x18));
        w.put((unsigned)c[0x1c]);
        w.put((unsigned)c[0x1d]);
    };
    const unsigned char* mainc = (const unsigned char*)(uintptr_t)o.f<uint64_t>(0x450);
    const unsigned char* detc = (const unsigned char*)(uintptr_t)o.f<uint64_t>(0x458);
    if (!main) {
        if (!detc) w.put(0);
        else {
            int ch = resolvedChannel(detc);
            w.put(ch);
            if (ch == 0x3f4) {
                w.raw(".");
                w.raw(colorKey(o, true));
            }
        }
        if (detc && detc[0x20]) hsv(detc);
    } else {
        w.put(mainc ? resolvedChannel(mainc) : 0);
        if (mainc && mainc[0x20]) hsv(mainc);
        if (o.f<char>(0x416)) w.raw("d");
    }
    w.raw(".");
    for (int i = 0; i < o.f<short>(0x4a8); i++) {
        w.put((int)o.colorGroups[i]);
        w.raw(".");
    }
    w.raw(".");
    w.put((unsigned)main);
    return w.s;
}

} // namespace

std::string levelString(const GDLevelSettings& settings, const std::vector<GDObj*>& objects)
{
    // GJBaseGameLayer::calculateColorGroups (0x314130): the groups pulse / alpha triggers target, closed over the
    // spawn remap pairs, each added in ascending order to its objects' colour groups
    std::set<int> targets;
    for (GDObj* o : objects) {
        o->f<short>(0x4a8) = 0;
        if (o->id() == 1006 || o->id() == 1007) targets.insert(o->f<int>(0x5c8));
    }
    std::map<int, std::vector<int>> edges;
    for (GDObj* o : objects)
        if (o->id() == 1268)
            for (size_t i = 0; i + 3 < o->intList.size(); i += 4) {
                edges[o->intList[i]].push_back(o->intList[i + 2]);
                edges[o->intList[i + 2]].push_back(o->intList[i]);
            }
    std::vector<int> queue(targets.begin(), targets.end());
    for (size_t i = 0; i < queue.size(); i++)
        for (int n : edges[queue[i]])
            if (targets.insert(n).second) queue.push_back(n);
    for (int g : targets)
        for (GDObj* o : objects)
            if (inGroup(*o, std::max(0, std::min(g, 9999)))) addToColorGroup(*o, g);

    std::string out = settings.saveString();
    out += ";";
    std::map<std::string, int> keys;
    int next = 1;
    for (GDObj* o : objects) {
        if (o->f<char>(0x51f)) continue;
        for (int c = 0; c < 2; c++) {
            if (o->f<uint64_t>(0x450 + 8 * c)) o->color[c][0x20] = !hsvIsDefault(o->color[c] + 0x10);
        }
        int n = o->hasDetail() ? 2 : 1;       // GD: +0x380 m_colorSprite
        for (int i = 0; i < n; i++) {
            std::string k = colorKey(*o, i == 0);
            auto it = keys.find(k);
            int idx = it != keys.end() ? it->second : (keys[k] = next++);
            o->f<int>(i == 0 ? 0x530 : 0x534) = idx;
        }
        out += saveString(*o, true);
        out += ";";
    }
    return out;
}

} // namespace gdobj

namespace gdobj {
// 0x29eb90 (offsets read from the exe): z order and z layer (0 = the default's; the layer stays with +0x468), editor layers, flags
void duplicateAttributes(GDObj& o, const GDObj& s)
{
    int z = s.f<int>(0x470);
    if (z == 0) z = s.f<int>(0x420);
    o.f<int>(0x470) = z;
    int l = s.f<int>(0x46c);
    if (l == 0) l = s.f<int>(0x464);
    if (!o.f<bool>(0x468)) o.f<int>(0x46c) = l;
    o.f<short>(0x4ba) = s.f<short>(0x4ba);
    o.f<short>(0x4bc) = s.f<short>(0x4bc);
    for (int off : {0x41b, 0x4f3, 0x519, 0x41a, 0x4c6, 0x51a, 0x41c, 0x515, 0x404, 0x516, 0x517, 0x518, 0x51d, 0x51c, 0x51b, 0x51e, 0x41d, 0x3d1})
        o.f<char>(off) = s.f<char>(off);
}

// 0x400db0: the groups replaced by the source's
void applyGroupState(GDObj& o, const GDObj& s)
{
    o.groups.clear();
    o.f<short>(0x498) = 0;
    o.f<int>(0x4c0) = 0;
    o.f<char>(0x28e) = 0;
    for (short g : std::vector<short>(s.groups)) addObjectToGroup(o, g);
}
}
