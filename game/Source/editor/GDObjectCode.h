// GD 2.2091's object (de)serialisation, run on a GDObj: the bytes of the GD object laid out as in GD 2.2091 (x64), so
// customObjectSetup / getSaveString (ported in GDObjectCode.gen.cpp and GDObjectCode.cpp) round-trip byte-exactly.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "GDObjectCode.gen.h"

namespace gdobj {

// Ghidra's types
typedef int64_t longlong;
typedef uint64_t ulonglong;
typedef unsigned int uint;
typedef unsigned char byte;
typedef unsigned char uchar;
typedef unsigned short ushort;
typedef unsigned char undefined;
typedef unsigned char undefined1;
typedef unsigned short undefined2;
typedef unsigned int undefined4;
typedef uint64_t undefined8;

// The keys of one object string: GD's objectFromVector gets `values` (one std::string per key, "" if absent) and
// `exists` (non-null where the string had the key).
struct GDKeys {
    static constexpr int kMax = 1000;          // > every key 2.2091 reads (highest ~ 600)
    std::vector<std::string> v;
    std::vector<char> e;
    GDKeys() : v(kMax), e(kMax, 0) {}
    bool exists(int k) const { return k >= 0 && k < kMax && e[k]; }
    const char* val(int k) const { return k >= 0 && k < kMax ? v[k].c_str() : ""; }
    const std::string& str(int k) const { static const std::string empty; return k >= 0 && k < kMax ? v[k] : empty; }
    void set(int k, std::string s) { if (k >= 0 && k < kMax) { v[k] = std::move(s); e[k] = 1; } }
    // "1,8,2,15,..." (keys and values alternate); a key outside 0..kMax is ignored, like GD's vector bound
    static GDKeys parse(const std::string& objectString);
};

// GD's fmt::BasicWriter as libcocos2d 2.2091 implements it: int -> %d, unsigned -> %u, double -> %g (write_double:
// precision -1, type 0 -> snprintf "%g"), StringRef -> as is.
struct GDWriter {
    std::string s;
    void raw(const char* p) { s += p; }
    void raw(const std::string& p) { s += p; }
    void put(int v) { char b[16]; snprintf(b, sizeof b, "%d", v); s += b; }
    void put(unsigned v) { char b[16]; snprintf(b, sizeof b, "%u", v); s += b; }
    void put(double v);
    void put(long long v) { put((int)v); }
    const std::string& str() const { return s; }
};

struct GDLevelSettings;
struct GDObj;
void pairListSync(GDObj& o);   // the gd::vector at +0x740 after intList changed (spawn remaps, random / sequence groups)

// A GD object, byte-compatible with GD 2.2091's for every field the (de)serialisers touch.
struct GDObj {
    static constexpr int kSize = 0x900;        // > the largest 2.2091 object class
    alignas(16) unsigned char m[kSize];
    alignas(16) unsigned char color[2][0x28];  // GJSpriteColor main (+0x450 points here) / detail (+0x458, if any)
    std::vector<short> groups;                 // +0x490 points at its data once the object has groups; +0x498 = count
    std::vector<short> colorGroups;            // +0x4a0 / +0x4a8: its groups a pulse/alpha trigger targets (levelString)
    std::string parentGroups;                  // key 274 as loaded (GD keeps it in the level's group-parent table)
    std::string text;                          // TextGameObject's text (+0x550)
    std::map<int, std::string> strings;        // std::string members by offset (the particle string +0x5b8, ...)
    std::vector<int> intList;                  // storage behind the gd::vector / std::set GD keeps at +0x740
    std::vector<uint64_t> nodes;               //   (spawn remaps, random/sequence groups, event-link ids)
    std::shared_ptr<GDObj> linked;             // teleport portal partner (+0x748)
    std::shared_ptr<GDLevelSettings> startSettings;   // a start position's settings (StartPosObject +0x740)
    const char* cls = "GameObject";            // the GD class createWithKey makes for the id (2.2091)

    GDObj();
    GDObj(const GDObj&) = delete;
    GDObj& operator=(const GDObj&) = delete;
    int id() const { return f<int>(0x40c); }
    template <class T> T& f(int off) { return *reinterpret_cast<T*>(m + off); }
    template <class T> const T& f(int off) const { return *reinterpret_cast<const T*>(m + off); }
    bool hasDetail() const { return f<uint64_t>(0x458) != 0; }
};

// GD's ColorAction (one colour channel of the level settings): its fields at GD 2.2091's offsets
struct GDColorAction {
    alignas(8) unsigned char m[0xa8];
    GDColorAction();                           // ColorAction::create (0x363310)
    template <class T> T& f(int off) { return *reinterpret_cast<T*>(m + off); }
    template <class T> const T& f(int off) const { return *reinterpret_cast<const T*>(m + off); }
    int channel() const { return f<int>(0x5c); }
};

// GD's LevelSettingsObject (level string header; a start position's "kA" settings): fields at GD 2.2091's offsets + the GJEffectManager colour
// channels in dictionary order. Strings GD keeps parsed into structures (kA55, kA56, kA59, kA62) are kept as written.
struct GDLevelSettings {
    alignas(8) unsigned char m[0x300];
    std::vector<std::unique_ptr<GDColorAction>> colors;
    std::string guidelines;                    // kA14 (+0x188)
    std::string kA53;                          // +0x1e8
    std::string kA55, kA56, kA59, kA62;        // as written
    std::string kA60;                          // +0x298, decoded (written base64url)
    GDLevelSettings();                         // LevelSettingsObject::init (0x40ea10)
    template <class T> T& f(int off) { return *reinterpret_cast<T*>(m + off); }
    template <class T> const T& f(int off) const { return *reinterpret_cast<const T*>(m + off); }
    bool isStartPos() const { return f<bool>(0x170); }   // kA9
    GDColorAction& colorAction(int channel);   // GJEffectManager::getColorAction (created on demand)
    void setColorAction(std::unique_ptr<GDColorAction> a);   // GJEffectManager::setColorAction
    static std::unique_ptr<GDLevelSettings> fromString(const std::string& s);   // objectFromString -> objectFromDict
    std::string saveString() const;            // LevelSettingsObject::getSaveString (0x40ed20)
};

// GDObj for a level-string object (GD: GameObject::objectFromVector -> createWithKey + keys); nullptr when GD makes no object (unknown id,
// High Detail object in Low Detail). `layer` non-null = loaded into a level (GD then keeps key 274, the group parents).
std::unique_ptr<GDObj> objectFromString(const std::string& objectString, void* layer = nullptr);
std::unique_ptr<GDObj> objectFromKeys(const GDKeys& keys, void* layer = nullptr, bool lowDetail = false);
// LevelEditorLayer::createObject's object (an editor-placed one: class defaults, no level keys), at GD position (x, y)
// (y includes the 90 ground offset, as GD's node position); editorLayer -1 = keep 0
std::unique_ptr<GDObj> createObject(int id, float x, float y, int editorLayer = -1);
// GameObject::setStartPos: the position fields (+0x4c / +0x50 the node position getSaveString writes)
void setObjectPosition(GDObj& o, float x, float y);

// GameObject's transform methods (2.2091) on the object's bytes (the sprite side is rebuilt from the data).
void setPosition(GDObj& o, float x, float y);     // vtable +0xb8 (0x294d10): CCSprite::setPosition (+0x4c / +0x50)
void updateStartPos(GDObj& o);                    // 0x28d7a0: the start position follows the node position
void updateStartValues(GDObj& o);                 // vtable +0x4c8 (0x28db90): start pos, flips, rotation, scale
void setRotation(GDObj& o, float r);              // vtable +0x160 (0x294fc0)
void setRotationX(GDObj& o, float r);             // vtable +0x170 (0x295120)
void setRotationY(GDObj& o, float r);             // vtable +0x180 (0x295270)
void setFlipX(GDObj& o, bool f);                  // vtable +0x440 (0x295390): +0x2c9, the node's scale x negated
void setFlipY(GDObj& o, bool f);                  // vtable +0x448 (0x2953d0)
void updateCustomScaleX(GDObj& o, float k);       // vtable +0x508 (0x2956f0): node scale x = flipSign * k * m_scaleX
void updateCustomScaleY(GDObj& o, float k);       // vtable +0x510 (0x295730)
// the object scale as GD's editor sets it (EditorUI 0x1b32a0, GameObjectCopy::resetObject 0x409f20): node scale 0,
// m_scaleX (+0x488) and +0x3e4 = (float)(int)roundf(s * 1000) / 1000, updateCustomScaleX(1), +0x350 / +0x368 set
void setObjectScaleX(GDObj& o, float s);
void setObjectScaleY(GDObj& o, float s);
// GameObject::addToGroup (vtable +0x5a8): up to 10 groups 1..9999, no duplicates
void addObjectToGroup(GDObj& o, int g);
int addObjectToGroupChecked(GDObj& o, int g);     // GameObject::addToGroup's result (0x2997d0): 1 added, -1 already in, 0 full / bad id
void removeObjectFromGroup(GDObj& o, int g);      // GameObject::removeFromGroup (vtable +0x5b0, 0x299900)
int getParentMode(GDObj& o);                      // GameObject::getParentMode 0x297b80
bool isOrderObject(int id);                       // EffectGameObject vtable +0x5f8 (0x64dd20)
void updateSpeedModType(GDObj& o);                // EffectGameObject::updateSpeedModType 0x64dbd0 (+0x706 by +0x704)
void saveActiveColors(GDObj& o);                  // GameObject::saveActiveColors 0x29d830, the saved type and flag part
void duplicateAttributes(GDObj& o, const GDObj& src);   // GameObject::duplicateAttributes 0x29eb90
void applyGroupState(GDObj& o, const GDObj& src);       // LevelEditorLayer::applyGroupState 0x400db0
// GD's getSaveString for the object's class; inLevel = written by a level (GD's layer argument: key 274 is written)
std::string saveString(const GDObj& obj, bool inLevel = false);
void setupColorFromString(GDColorAction& action, const std::string& s);   // ColorAction::setupFromMap 0x363da0
void setEventLinkIds(GDObj& o, std::vector<int> ids);   // EventLinkTrigger: the std::set<int> at +0x740
std::vector<int> eventLinkIds(const GDObj& o);
std::string colorActionString(const GDColorAction& action);   // ColorAction::writeSaveString 0x363580
// LevelEditorLayer::getLevelString (2.2091 0x3f30a0): settings + ";" + every object + ";", in creation order; first
// recomputes each object's colour groups and colour keys 155/156, like GD.
std::string levelString(const GDLevelSettings& settings, const std::vector<GDObj*>& objectsInCreationOrder);

} // namespace gdobj
