/*************************************************************************
    OpenDash - GDParticleSystem  (see GDParticleSystem.h)
*************************************************************************/

// ============================================================================================================
// SPEC: Geometry Dash 2.2 CCParticleSystem / CCParticleSystemQuad  -> field map (IDA = asm/gd-ida-decomp.cpp,
// Android ARM32 2.206; offsets are BYTE offsets into the object, `+N`).  CCParticleSystemQuad is 0x2D8 bytes.
//
// Functions ported (IDA line numbers):
//   initParticle 844618-845110            update 845383-845834           resetSystem 845326
//   stopSystem 845126  resumeSystem 845148  isFull 845168  addParticle 845191   updateVisible 845301
//   setVisible 845850  saveDefaults 845870  loadDefaults 846586  loadScaledDefaults 846625
//   initWithTotalParticles 844041  initWithDictionary 845915  initWithFile 846460  create 846524
//   setBlendFunc 843722  setBlendAdditive 844274  updateBlendFunc 844213  setTexture 844159
//   calculateWorldSpace 844586  setters/getters 842266-844040
//   CCParticleSystemQuad: updateQuadWithParticle 848005  initTexCoordsWithRect 848249  setTotalParticles 848453
//     allocMemory 848545  initWithTotalParticles 848642  setTextureWithRect 848698  setTexture 848728
//     setDisplayFrame 848773  draw 847953  ctor 848135
//   isin 789466 (sin table, int degrees)  isin0_360 844310  ApproxAtan2 (844340-)  sub_5B76A8 842113 (RNG)
//   GameToolbox::particleStringToStruct 44862-45185  particleFromStruct 43927-44069  particleFromString 45186
//   GameToolbox split helper sub_2E3730 44739 (empty LAST token dropped, empty middle tokens kept)
//
// Object fields (offset -> name -> meaning):
//   +268 _plistFile              std::string of the plist's full path (initWithFile)
//   +272 _elapsed                seconds since (re)start; only advanced while emissionRate != 0
//   +276 _gravity (x,y)          mode A gravity
//   +284/+288 _speed/_speedVar   mode A launch speed
//   +292/+296 _tangentialAccel(+Var), +300/+304 _radialAccel(+Var)   mode A
//   +308 _rotationIsDir          "Start Rot is Dir": initial rotation points along the velocity (mode A) /
//                                along the tangent (mode B, via isin) ; ALSO honoured when +459 is set
//   +312/+316 _startRadius(+Var), +320/+324 _endRadius(+Var), +328/+332 _rotatePerSecond(+Var)   mode B
//   +336 _particles              148-byte sCCParticle array;  +340 _emitCounter ;  +344 _particleIdx (loop
//                                index, also the number of quads drawn);  +348 batchNode (NOT PORTED);
//                                +352 atlasIndex (NOT PORTED);  +356 _transformSystemDirty (set by setScale/
//                                setRotation, cleared at the end of update, never read);  +360 allocated;
//   +364 _isActive ; +368 _particleCount ; +372 _duration (-1 = forever) ; +376 _sourcePosition ; +384 _posVar
//   +392/+396 _life(+Var) ; +400/+404 _angle(+Var)  (degrees, truncated to int per particle)
//   +408/+412 _fadeIn(+Var)      seconds the particle takes to fade in  (particle +80)
//   +416/+420 _fadeOut(+Var)     seconds it takes to fade out at the end of life (particle +84)
//   +424/+428 _frictionP(+Var)   velocity friction  (particle +96)  : dir *= 1 - dt*f
//   +432/+436 _frictionS(+Var)   size-delta friction (particle +100): deltaSize *= 1 - dt*f
//   +440/+444 _frictionR(+Var)   rotation-delta friction (particle +104): deltaRotation *= 1 - dt*f
//   +448/+452 _respawn(+Var)     NOT used by CCParticleSystem itself - ParticleGameObject::updateSyncedAnimation
//                                (301779) reads them: next resetSystem() after max(0, +448 + R*+452) + life stuff
//   +456 _endSpinRelative        end spin is a delta from the start spin (flag set) vs an absolute angle (clear)
//   +457 _endSizeRelative        end size is a delta from the start size (flag) vs absolute (clear)
//   +458 _endRadiusRelative      end radius is a delta (flag) vs absolute (clear)       [editor "start = end"]
//   +459 _dynamicRotation        "Dynamic Rotation": rotation chases the direction of travel (particle +88)
//   +460 _orderSensitive         on particle death keep draw order (shift the tail) unless the blend is additive
//   +461 _startColorVarUniform   start colour: ONE random draw shared by r,g,b  (alpha has its own)
//   +462 _endColorVarUniform     same for the end colour
//   +463 _finished               set when the system removed itself (autoRemoveOnFinish) ; cleared by resetSystem
//   +464 _updateScheduled        scheduleUpdateWithPriority(1) was done (initWithTotalParticles, !dontSchedule)
//   +465 _userVisible            what setVisible() was told; the node is actually shown only while it has particles
//   +468/+472 _startSize(+Var), +476/+480 _endSize(+Var), +484 _startColor, +500 _startColorVar,
//   +516 _endColor, +532 _endColorVar (ccColor4F), +548/+552 _startSpin(+Var), +556/+560 _endSpin(+Var)
//   +564 _emissionRate (particles/second; NEGATIVE = add until full, see update), +568 _totalParticles
//   +572 _texture, +576/+580 _blendSrc/_blendDst (GL enums 1/770/771), +584 _opacityModifyRGB (premultiplied)
//   +588 _positionType (0 free, 1 relative, other grouped), +592 _autoRemoveOnFinish, +593 (see UNCERTAIN)
//   +596 _emitterMode (0 gravity, nonzero radius), +600 _worldPosDirty, +604 _worldPos
//   +612/+616/+620 _uniformColorStart rgb, +624 _uniformColorAlpha (written by ParticleGameObject::
//   updateMainParticleOpacity, never read by the system), +628/+632/+636 _uniformColorEnd rgb,
//   +644 _uniformObjColor        "Uniform Obj Color": particle rgb = lerp(+612.., +628.., age/life) and the
//                                per-particle colour deltas are ignored for rgb (alpha still integrates)
//   +648 defStartSize, +652 defStartSizeVar, +656/+660 defEndSize, +664 defAngle, +668/+672 defSpeed(+Var),
//   +676 defPosVar (saveDefaults/loadDefaults/loadScaledDefaults)
//   Quad: +688 quads (96 bytes each, GD vertex order bl,tl,br,tr), +692 indices, +704 CCRect texRect,
//   +720..723 scratch colour bytes, +724 short textureIndex (token 57), +726 byte opacity (255; multiplies
//   every particle's colour/alpha in updateQuadWithParticle; ParticleGameObject::updateMainParticleOpacity)
//
// Particle (sCCParticle, 148 bytes) - see GDParticle in the header for the per-field comments.
//
// GD's quad is vertically mirrored relative to cocos2d-x/axmol's: vertex "bl" (@0) sits at y+size/2 and
// carries the image's TOP texcoord row (v0 = rect.y / texH), "tl" (@24) sits at y-size/2 with the bottom row.
// Net result is an upright image; it is ported literally (vertex slots keep GD's names).
//
// Particle string tokens (particleStringToStruct) -> fields: see GDParticleStruct in the header and
// particleFromStruct() below (setter order preserved).
//
// UNCERTAIN / NOT PORTED:
//  1. GD's RNG initial state (qword_A9ED58) is not in the dump: a time seed here (seedRandom() overrides). The LCG
//     itself is exact (= MSVC rand()).
//  2. +593: the decompiler dropped removeChild's arguments; read as +593 clear -> unscheduleUpdate (if +464) +
//     removeChild(this, true), +593 set -> removeChild(this, false).
//  3. vtable+508 at the end of initWithDictionary has no visible arguments: ported as updateEmissionRate()
//     = totalParticles / life.
//  4. The sin tables (isin / isin0_360) are not in the dump: from the Android arm64 lib, 91 floats rounded to 6
//     decimals, with the real quirk sin(38 deg) = 0.615662.
//  5. Batch-node mode (CCParticleBatchNode, +348/+352/+72 atlas indices, postStep VBO upload) is NOT ported;
//     draw() submits a QuadCommand like axmol's ParticleSystemQuad.
//  6. Rotated sprite frames: GD ignores them (setDisplayFrame passes the rect only). The sheet here may be
//     packed rotated, so texcoords are mapped like axmol's Sprite does (engine compat, no GD math involved).
//  7. isin0_360 with an index outside [0,90] after folding reads past GD's table (UB in GD); returns 0 here.
//  8. initWithDictionary: GD temporarily swaps something in CCFileUtils (vtable+88/+92) around addImage; not
//     reproduced (axmol's popup-notify toggle is used instead).
//  9. GD stores/compares blend funcs as GL enums; axmol's BlendFunc is derived from them (syncBlendFunc).
// ============================================================================================================

#include <unordered_map>
#include "GDParticleSystem.h"
#include "ODEnv.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>

#include "axmol/2d/SpriteFrame.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/Macros.h"
#include "axmol/base/Utils.h"
#include "axmol/base/ZipUtils.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/platform/Image.h"
#include "axmol/renderer/ProgramManager.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/Shaders.h"
#include "axmol/renderer/Texture2D.h"
#include <memory>
#include "axmol/renderer/TextureCache.h"
#include "axmol/rhi/ProgramState.h"

using namespace ax;

// ---- RNG: GD sub_5B76A8 (842113): 64-bit state, state = state * 214013 + 2531011, return (state >> 16) & 0x7FFF ----
namespace
{
uint64_t g_gdRngState = 0;
bool g_gdRngSeeded = false;
GDParticleSystem::RandomFn g_randomOverride = nullptr;

int gdLcgRand()
{
    if (!g_gdRngSeeded)
    {
        // fixed seed under the replay / capture harness: deterministic frames
        g_gdRngState = (odGetenv("OPENDASH_REPLAY_QUEUE") || odGetenv("OPENDASH_REPLAY")) ? 1ull
                     : (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
        g_gdRngSeeded = true;
    }
    g_gdRngState = g_gdRngState * 214013ull + 2531011ull;
    return (int)((g_gdRngState >> 16) & 0x7FFF);
}

inline int gdRand() { return g_randomOverride ? (g_randomOverride() & 0x7FFF) : gdLcgRand(); }

// ((r/32767) + (r/32767)) - 1  == CCRANDOM_MINUS1_1 with GD's float ops (initParticle, every use)
inline float rnd11()
{
    const float r = (float)gdRand();
    const float x = r / 32767.0f;
    return (x + x) - 1.0f;
}

// cocos2d::clampf(value, 0, 1)
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v < 1.0f ? v : 1.0f); }

// ---- sin tables / isin / isin0_360 / ApproxAtan2 ----
const float kSinTable[91] = {
    0.000000f, 0.017452f, 0.034899f, 0.052336f, 0.069756f, 0.087156f,
    0.104528f, 0.121869f, 0.139173f, 0.156434f, 0.173648f, 0.190809f,
    0.207912f, 0.224951f, 0.241922f, 0.258819f, 0.275637f, 0.292372f,
    0.309017f, 0.325568f, 0.342020f, 0.358368f, 0.374607f, 0.390731f,
    0.406737f, 0.422618f, 0.438371f, 0.453990f, 0.469472f, 0.484810f,
    0.500000f, 0.515038f, 0.529919f, 0.544639f, 0.559193f, 0.573576f,
    0.587785f, 0.601815f, 0.615662f, 0.629320f, 0.642788f, 0.656059f,
    0.669131f, 0.681998f, 0.694658f, 0.707107f, 0.719340f, 0.731354f,
    0.743145f, 0.754710f, 0.766044f, 0.777146f, 0.788011f, 0.798636f,
    0.809017f, 0.819152f, 0.829038f, 0.838671f, 0.848048f, 0.857167f,
    0.866025f, 0.874620f, 0.882948f, 0.891007f, 0.898794f, 0.906308f,
    0.913545f, 0.920505f, 0.927184f, 0.933580f, 0.939693f, 0.945519f,
    0.951057f, 0.956305f, 0.961262f, 0.965926f, 0.970296f, 0.974370f,
    0.978148f, 0.981627f, 0.984808f, 0.987688f, 0.990268f, 0.992546f,
    0.994522f, 0.996195f, 0.997564f, 0.998630f, 0.999391f, 0.999848f,
    1.000000f};

inline float tbl(int idx) { return (idx >= 0 && idx <= 90) ? kSinTable[idx] : 0.0f; }

// isin(int) 789466
float gdIsin(int a1)
{
    bool pos = !(a1 < 0);
    if (a1 < 0) a1 = -a1;
    if (a1 >= 360) a1 %= 360;
    const bool le180 = a1 <= 180;
    if (le180)
        a1 = (uint8_t)a1;
    else
        a1 += 76;
    if (!le180)
    {
        pos = !pos;
        a1 = (uint8_t)a1;
    }
    if ((unsigned int)a1 > 0x5A) a1 = (uint8_t)(-76 - a1);
    const float v = tbl(a1);
    return pos ? v : -v;
}

// isin0_360(short) 844310
float gdIsin0_360(int a1)
{
    a1 = (int16_t)a1;
    if (a1 > 180)
    {
        a1 = (uint8_t)(a1 + 76);
        if ((unsigned int)a1 <= 0x5A) return -tbl(a1);
        a1 = (uint8_t)(-76 - a1);
        return -tbl(a1);
    }
    a1 = (uint8_t)a1;
    if ((uint8_t)a1 > 0x5A)
    {
        a1 = (uint8_t)(-76 - a1);
        return tbl(a1);
    }
    return tbl(a1);
}

inline float bitsToFloat(uint32_t b)
{
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

// ApproxAtan2(y, x) 844340-: IDA signature (float a1 = y, float a2 = x)
float gdApproxAtan2(float y, float x)
{
    if (x == 0.0f)
    {
        if (y > 0.0f) return 1.5708f;
        if (y < 0.0f) return -1.5708f;
        return 0.0f;
    }
    uint32_t yb, xb;
    std::memcpy(&yb, &y, 4);
    std::memcpy(&xb, &x, 4);
    const uint32_t sign = yb & 0x80000000u;
    const float ax = x > 0.0f ? x : -x;
    const float ay = y > 0.0f ? y : -y;
    if (ax < ay)
    {
        const float t = x / y;
        return bitsToFloat(sign | 0x3FC90FDBu) - ((((t * -0.19195f) * t) + 0.97239f) * t);
    }
    const float t = y / x;
    return bitsToFloat((sign | 0x40490FDBu) * (xb >> 31)) + ((((t * -0.19195f) * t) + 0.97239f) * t);
}

// cocos2d::ccpNormalize = ccpMult(v, 1.0f / ccpLength(v))
inline void ccpNormalize(float x, float y, float& ox, float& oy)
{
    const float len = std::sqrt(x * x + y * y);
    const float inv = 1.0f / len;
    ox = x * inv;
    oy = y * inv;
}

// the odd flag-compare clamp used for fadeIn / fadeOut (initParticle 844797-844846):
// result = (v clamped to hi) when that is > 0, else 0
inline float clampPositiveTo(float v, float hi)
{
    bool zf, nf;
    if (v <= hi)
    {
        zf = (v == 0.0f);
        nf = (v < 0.0f);
    }
    else
    {
        zf = (hi == 0.0f);
        nf = (hi < 0.0f);
    }
    if (!nf && !zf)
    {
        if (v > hi) v = hi;
        return v;
    }
    return 0.0f;
}

inline uint32_t f2u(float f)
{
    if (!(f > 0.0f)) return 0u;
    if (f >= 4294967296.0f) return 0xFFFFFFFFu;
    return (uint32_t)f;
}

std::vector<std::string> splitA(const std::string& s)   // sub_2E3730 with delimiter "a"
{
    std::vector<std::string> out;
    const size_t len = s.size();
    size_t start = 0;
    size_t pos = s.find('a', 0);
    while (true)
    {
        std::string tok = s.substr(start, pos == std::string::npos ? std::string::npos : pos - start);
        if (!tok.empty() || start != len) out.push_back(std::move(tok));
        if (pos == std::string::npos) break;
        start = pos + 1;
        pos = s.find('a', start);
    }
    return out;
}
}  // namespace

void GDParticleSystem::setRandomSource(RandomFn fn) { g_randomOverride = fn; }

void GDParticleSystem::seedRandom(uint64_t state)
{
    g_gdRngState = state;
    g_gdRngSeeded = true;
}

// ---- creation / init ----
GDParticleSystem::GDParticleSystem() {}

GDParticleSystem::~GDParticleSystem()
{
    AX_SAFE_RELEASE(_texture);
}

GDParticleSystem* GDParticleSystem::create()
{
    auto ret = new (std::nothrow) GDParticleSystem();
    if (ret && ret->init())
    {
        ret->autorelease();
        return ret;
    }
    AX_SAFE_DELETE(ret);
    return nullptr;
}

GDParticleSystem* GDParticleSystem::create(std::string_view plistFile, bool dontScheduleUpdate)
{
    auto ret = new (std::nothrow) GDParticleSystem();
    if (ret && ret->initWithFile(plistFile, dontScheduleUpdate))
    {
        ret->autorelease();
        return ret;
    }
    AX_SAFE_DELETE(ret);
    return nullptr;
}

GDParticleSystem* GDParticleSystem::create(const ValueMap& dictionary, std::string_view dirname, bool dontScheduleUpdate)
{
    auto ret = new (std::nothrow) GDParticleSystem();
    if (ret && ret->initWithDictionary(dictionary, dirname, dontScheduleUpdate))
    {
        ret->autorelease();
        return ret;
    }
    AX_SAFE_DELETE(ret);
    return nullptr;
}

GDParticleSystem* GDParticleSystem::createWithTotalParticles(unsigned int total, bool dontScheduleUpdate)
{
    auto ret = new (std::nothrow) GDParticleSystem();
    if (ret && ret->initWithTotalParticles(total, dontScheduleUpdate))
    {
        ret->autorelease();
        return ret;
    }
    AX_SAFE_DELETE(ret);
    return nullptr;
}

bool GDParticleSystem::init()
{
    return initWithTotalParticles(150, false);   // CCParticleSystem::init 842133
}

// CCParticleSystem::initWithTotalParticles (844041) + CCParticleSystemQuad::initWithTotalParticles (848642)
bool GDParticleSystem::initWithTotalParticles(unsigned int total, bool dontScheduleUpdate)
{
    _totalParticles = total;
    _particles.assign(total, GDParticle{});   // calloc(total, 148)
    _allocatedParticles = total;
    _isActive = true;
    _blendDst = 771;
    _blendSrc = 1;
    syncBlendFunc();
    _positionType = 0;
    _emitterMode = 0;
    _autoRemoveOnFinish = false;
    _transformSystemDirty = false;
    if (!dontScheduleUpdate)
    {
        scheduleUpdateWithPriority(1);
        _updateScheduled = true;
    }
    return allocMemory();   // Quad: allocMemory + initIndices (axmol's QuadCommand builds its own indices)
}

bool GDParticleSystem::allocMemory()
{
    _quads.assign(_totalParticles, V3F_T2F_C4B_Quad{});   // memset 0
    return true;
}

bool GDParticleSystem::initWithFile(std::string_view plistFile, bool dontScheduleUpdate)
{
    // CCParticleSystem::initWithFile 846460: +268 = full path; dirname = up to the last '/' (each plist parsed once)
    static std::unordered_map<std::string, std::string> s_fullPaths;
    static std::unordered_map<std::string, ValueMap> s_dicts;
    const std::string key(plistFile);
    auto fp = s_fullPaths.find(key);
    if (fp == s_fullPaths.end()) fp = s_fullPaths.emplace(key, FileUtils::getInstance()->fullPathForFilename(plistFile)).first;
    _plistFile = fp->second;
    auto it = s_dicts.find(_plistFile);
    if (it == s_dicts.end()) it = s_dicts.emplace(_plistFile, FileUtils::getInstance()->getValueMapFromFile(_plistFile)).first;
    const ValueMap& dict = it->second;
    if (dict.empty()) return false;
    std::string_view dirname;
    const size_t slash = plistFile.rfind('/');
    if (slash != std::string_view::npos) dirname = plistFile.substr(0, slash + 1);
    return initWithDictionary(dict, dirname, dontScheduleUpdate);
}

// CCParticleSystem::initWithDictionary 845915-846459 (GD's key set; compare axmol: no configName/yCoordFlipped,
// radius mode reads maxRadius/maxRadiusVariance/minRadius only, endRadiusVar forced 0)
bool GDParticleSystem::initWithDictionary(const ValueMap& d, std::string_view dirname, bool dontScheduleUpdate)
{
    auto V = [&](const char* k) -> const Value& { return optValue(d, k); };

    if (!initWithTotalParticles((unsigned int)V("maxParticles").asInt(), dontScheduleUpdate)) return false;

    _angle = V("angle").asFloat();
    _angleVar = V("angleVariance").asFloat();
    _duration = V("duration").asFloat();
    _blendSrc = V("blendFuncSource").asInt();   // raw store (+576/+580), no updateBlendFunc here
    _blendDst = V("blendFuncDestination").asInt();
    syncBlendFunc();
    _startColor.r = V("startColorRed").asFloat();
    _startColor.g = V("startColorGreen").asFloat();
    _startColor.b = V("startColorBlue").asFloat();
    _startColor.a = V("startColorAlpha").asFloat();
    _startColorVar.r = V("startColorVarianceRed").asFloat();
    _startColorVar.g = V("startColorVarianceGreen").asFloat();
    _startColorVar.b = V("startColorVarianceBlue").asFloat();
    _startColorVar.a = V("startColorVarianceAlpha").asFloat();
    _endColor.r = V("finishColorRed").asFloat();
    _endColor.g = V("finishColorGreen").asFloat();
    _endColor.b = V("finishColorBlue").asFloat();
    _endColor.a = V("finishColorAlpha").asFloat();
    _endColorVar.r = V("finishColorVarianceRed").asFloat();
    _endColorVar.g = V("finishColorVarianceGreen").asFloat();
    _endColorVar.b = V("finishColorVarianceBlue").asFloat();
    _endColorVar.a = V("finishColorVarianceAlpha").asFloat();
    _startSize = V("startParticleSize").asFloat();
    _startSizeVar = V("startParticleSizeVariance").asFloat();
    _endSize = V("finishParticleSize").asFloat();
    _endSizeVar = V("finishParticleSizeVariance").asFloat();
    {
        const float sx = V("sourcePositionx").asFloat();
        const float sy = V("sourcePositiony").asFloat();
        setPosition(Vec2(sx, sy));   // GD: vtable+92 = CCNode::setPosition (NOT +376 sourcePosition)
    }
    _posVar.x = V("sourcePositionVariancex").asFloat();
    _posVar.y = V("sourcePositionVariancey").asFloat();
    _startSpin = V("rotationStart").asFloat();
    _startSpinVar = V("rotationStartVariance").asFloat();
    _endSpin = V("rotationEnd").asFloat();
    _endSpinVar = V("rotationEndVariance").asFloat();
    _emitterMode = V("emitterType").asInt();
    if (_emitterMode == 0)
    {
        _gravity.x = V("gravityx").asFloat();
        _gravity.y = V("gravityy").asFloat();
        _speed = V("speed").asFloat();
        _speedVar = V("speedVariance").asFloat();
        _radialAccel = V("radialAcceleration").asFloat();
        _radialAccelVar = V("radialAccelVariance").asFloat();
        _tangentialAccel = V("tangentialAcceleration").asFloat();
        _tangentialAccelVar = V("tangentialAccelVariance").asFloat();
        _rotationIsDir = V("rotationIsDir").asBool();
    }
    else if (_emitterMode == 1)
    {
        _startRadius = V("maxRadius").asFloat();
        _startRadiusVar = V("maxRadiusVariance").asFloat();
        _endRadius = V("minRadius").asFloat();
        _endRadiusVar = 0.0f;
        _rotatePerSecond = V("rotatePerSecond").asFloat();
        _rotatePerSecondVar = V("rotatePerSecondVariance").asFloat();
    }
    _life = V("particleLifespan").asFloat();
    _lifeVar = V("particleLifespanVariance").asFloat();
    updateEmissionRate();   // vtable+508 (see UNCERTAIN 3)
    saveDefaults();

    // texture (only when no batch node, which is always here)
    _opacityModifyRGB = false;
    std::string textureName = V("textureFileName").asString();
    const size_t rPos = textureName.rfind('/');
    if (rPos == std::string::npos)
    {
        textureName = std::string(dirname) + textureName;
    }
    else
    {
        const std::string textureDir = textureName.substr(0, rPos + 1);
        if (textureDir != dirname)
            textureName = std::string(dirname) + textureName.substr(rPos + 1);
    }

    Texture2D* tex = nullptr;
    if (!textureName.empty())
    {
        const bool notify = FileUtils::getInstance()->isPopupNotify();
        FileUtils::getInstance()->setPopupNotify(false);
        tex = Director::getInstance()->getTextureCache()->addImage(textureName);
        FileUtils::getInstance()->setPopupNotify(notify);
    }
    if (tex)
    {
        setTexture(tex);
        return true;
    }

    const std::string textureData = V("textureImageData").asString();
    if (textureData.empty()) return true;   // GD: LABEL_23 -> success without a texture

    auto buffer = utils::base64Decode(textureData);
    if (buffer.empty()) return false;
    auto deflated = ZipUtils::decompressGZ(std::span{buffer});
    if (deflated.empty()) return false;
    Image* image = new Image();
    const auto imageDataLen = deflated.size();
    const bool ok = image->initWithImageData(deflated.detach_abi(), imageDataLen, true);
    if (!ok)
    {
        image->release();
        return false;
    }
    setTexture(Director::getInstance()->getTextureCache()->addImage(image, textureName));
    image->release();
    return true;
}

// updateEmissionRate 844255 -> emission rate setter: totalParticles / life
void GDParticleSystem::updateEmissionRate()
{
    _emissionRate = (float)_totalParticles / _life;
}

// ---- lifecycle ----
void GDParticleSystem::stopSystem()   // 845126
{
    _isActive = false;
    _elapsed = _duration;
    _emitCounter = 0.0f;
}

void GDParticleSystem::resetSystem()   // 845326
{
    _isActive = true;
    _elapsed = 0.0f;
    _finished = false;
    _particleIdx = 0;
    while (_particleIdx < _particleCount)
    {
        _particles[_particleIdx].timeToLive = 0.0f;
        _particleIdx++;
    }
    while (_particleCount != 0)
    {
        _particleIdx = _particleCount - 1;
        --_particleCount;
    }
    updateVisible();
}

bool GDParticleSystem::addParticle()   // 845191
{
    if (isFull()) return false;
    initParticle(&_particles[_particleCount]);
    ++_particleCount;
    return true;
}

void GDParticleSystem::updateVisible()   // 845301: node visibility = user flag && any particle alive
{
    bool v = _userVisible;
    if (v) v = _particleCount != 0;
    Node::setVisible(v);
}

void GDParticleSystem::setVisible(bool visible)   // 845850
{
    _userVisible = visible;
    updateVisible();
}

void GDParticleSystem::calculateWorldSpace()   // 844586
{
    if (_worldPosDirty)
    {
        _worldPosDirty = false;
        _worldPos = convertToWorldSpace(Vec2(0.0f, 0.0f));
    }
}

void GDParticleSystem::setTotalParticles(int total)   // CCParticleSystemQuad::setTotalParticles 848453
{
    const unsigned int a2 = (unsigned int)total;
    if (a2 <= _allocatedParticles)
    {
        _totalParticles = a2;
        resetSystem();
        return;
    }
    _particles.assign(a2, GDParticle{});
    _quads.assign(a2, V3F_T2F_C4B_Quad{});
    _allocatedParticles = a2;
    _totalParticles = a2;
    updateTexCoords();
    resetSystem();
}

// ---- saved defaults (845870 / 846586 / 846625) ----
void GDParticleSystem::saveDefaults()
{
    _defStartSize = _startSize;
    _defStartSizeVar = _startSizeVar;
    _defEndSize656 = _endSize;
    _defEndSize = _endSize;
    _defPosVar = _posVar;
    _defAngle = _angle;
    if (_emitterMode == 0)
    {
        _defSpeed = _speed;
        _defSpeedVar = _speedVar;
    }
}

void GDParticleSystem::loadDefaults()
{
    _startSize = _defStartSize;
    _startSizeVar = _defStartSizeVar;
    _endSize = _defEndSize;
    _posVar = _defPosVar;
    _angle = _defAngle;
    if (_emitterMode == 0)
    {
        _speed = _defSpeed;
        _speedVar = _defSpeedVar;
    }
}

void GDParticleSystem::loadScaledDefaults(float scale)
{
    _startSize = _defStartSize * scale;
    _startSizeVar = _defStartSizeVar * scale;
    _endSize = _defEndSize * scale;
    _posVar = Vec2(_defPosVar.x * scale, _defPosVar.y * scale);
    if (_emitterMode == 0)
    {
        _speed = scale * _defSpeed;
        _speedVar = scale * _defSpeedVar;
    }
}

// ---- blend / texture ----
void GDParticleSystem::syncBlendFunc()
{
    auto safe = [](int gl) {
        switch (gl)
        {
        case 0: case 1: case 0x0300: case 0x0301: case 0x0302: case 0x0303: case 0x0304: case 0x0305:
        case 0x0306: case 0x0307: case 0x0308: case 0x8001: case 0x8002: case 0x8003: case 0x8004:
            return gl;
        default:
            return 1;
        }
    };
    _blendFunc.src = utils::toBackendBlendFactor(safe(_blendSrc));
    _blendFunc.dst = utils::toBackendBlendFactor(safe(_blendDst));
}

void GDParticleSystem::updateBlendFunc()   // 844213
{
    if (_texture)
    {
        const bool premultiplied = _texture->hasPremultipliedAlpha();
        _opacityModifyRGB = false;
        if (_blendSrc == 1 && _blendDst == 771)
        {
            if (premultiplied)
            {
                _opacityModifyRGB = true;
            }
            else
            {
                _blendDst = 771;
                _blendSrc = 770;
                syncBlendFunc();
            }
        }
    }
}

void GDParticleSystem::setGLBlendFunc(int src, int dst)   // 843722
{
    if (_blendSrc != src || _blendDst != dst)
    {
        _blendSrc = src;
        _blendDst = dst;
        syncBlendFunc();
        updateBlendFunc();
    }
}

void GDParticleSystem::setBlendFunc(const BlendFunc& blendFunc)
{
    setGLBlendFunc(utils::toGLBlendFactor(blendFunc.src), utils::toGLBlendFactor(blendFunc.dst));
}

void GDParticleSystem::setBlendAdditive(bool additive)   // 844274
{
    if (additive)
    {
        _blendSrc = 770;
        _blendDst = 1;
    }
    else
    {
        _blendSrc = (!_texture || _texture->hasPremultipliedAlpha()) ? 1 : 770;
        _blendDst = 771;
    }
    syncBlendFunc();
}

void GDParticleSystem::setTexture(Texture2D* texture)   // CCParticleSystemQuad::setTexture 848728
{
    if (!texture) return;
    _frameRotated = false;
    const Vec2& s = texture->getContentSize();
    setTextureWithRect(texture, Rect(0.0f, 0.0f, s.width, s.height));
}

void GDParticleSystem::setTextureWithRect(Texture2D* texture, const Rect& rect)   // 848698
{
    if (!texture) return;

    // program state: same recipe as axmol's ParticleSystemQuad::setTextureWithRect
    const bool needsUpdatePS =
        ((!_programState || _programState->getProgram()->getProgramType() < rhi::ProgramType::CUSTOM_PROGRAM) &&
         (_texture == nullptr || _texture->getSamplerFlags() != texture->getSamplerFlags() ||
          _texture->getPixelFormat() != texture->getPixelFormat()));
    if (needsUpdatePS)
    {
        const auto programType = ProgramManager::chooseSpriteProgramType(texture->getPixelFormat());
        setProgramState((uint32_t)programType);
        _quadCommand.setWeakPSVL(_programState, _vertexLayout);
        _extraQuadCommands.clear();   // rebuilt on the next draw with the new program state
        _mvpMatrixLocation = _programState->getUniformLocation("u_MVPMatrix");
    }

    if (!_texture || texture->getRHITexture() != _texture->getRHITexture())
    {
        // CCParticleSystem::setTexture 844159
        if (_texture != texture)
        {
            AX_SAFE_RETAIN(texture);
            AX_SAFE_RELEASE(_texture);
            _texture = texture;
            updateBlendFunc();
        }
        _programState->setTexture(_texture->getRHITexture());
    }
    initTexCoordsWithRect(rect);
}

void GDParticleSystem::setDisplayFrame(SpriteFrame* spriteFrame)   // 848773
{
    if (spriteFrame)
    {
        _frameRotated = spriteFrame->isRotated();
        setTextureWithRect(spriteFrame->getTexture(), spriteFrame->getRect());
    }
}

// initTexCoordsWithRect 848249: rect in points, x contentScaleFactor -> pixels, / texture pixel size
void GDParticleSystem::initTexCoordsWithRect(const Rect& pointRect)
{
    _texRect = pointRect;
    const float csf = AX_CONTENT_SCALE_FACTOR();
    float rx = pointRect.origin.x * csf;
    float ry = pointRect.origin.y * csf;
    float rw = pointRect.size.width * csf;
    float rh = pointRect.size.height * csf;

    float wide = pointRect.size.width;
    float high = pointRect.size.height;
    if (_texture)
    {
        wide = (float)_texture->getPixelsWide();
        high = (float)_texture->getPixelsHigh();
    }
    if (_frameRotated)
        std::swap(rw, rh);   // engine compat (UNCERTAIN 6): the packed image is rotated 90 deg clockwise

    const float u0 = rx / wide;
    const float v0 = ry / high;
    const float u1 = u0 + rw / wide;
    const float v1 = v0 + rh / high;

    for (auto& q : _quads)
    {
        if (!_frameRotated)
        {
            // GD slots: bl = (u0,v0) tl = (u0,v1) br = (u1,v0) tr = (u1,v1)   (v0 = image top row)
            q.bl.texCoord.u = u0;
            q.bl.texCoord.v = v0;
            q.tl.texCoord.u = u0;
            q.tl.texCoord.v = v1;
            q.br.texCoord.u = u1;
            q.br.texCoord.v = v0;
            q.tr.texCoord.u = u1;
            q.tr.texCoord.v = v1;
        }
        else
        {
            // axmol Sprite::setTextureCoords rotated mapping, expressed in GD's mirrored slots
            q.tl.texCoord.u = u0;
            q.tl.texCoord.v = v0;
            q.tr.texCoord.u = u0;
            q.tr.texCoord.v = v1;
            q.bl.texCoord.u = u1;
            q.bl.texCoord.v = v0;
            q.br.texCoord.u = u1;
            q.br.texCoord.v = v1;
        }
    }
}

void GDParticleSystem::updateTexCoords()   // 848357
{
    if (_texture) initTexCoordsWithRect(_texRect);
}

// ---- initParticle 844618-845110 (RNG call order preserved) ----
void GDParticleSystem::initParticle(GDParticle* particle)
{
    GDParticle& p = *particle;
    // life
    const float life = _life + _lifeVar * rnd11();
    float ttl = life;
    if ((double)life <= 0.0001) ttl = 0.0001f;
    p.timeToLive = ttl;
    p.invLife = 1.0f / ttl;

    // position
    p.pos[0] = _sourcePosition.x + _posVar.x * rnd11();
    p.pos[1] = _sourcePosition.y + _posVar.y * rnd11();

    // start colour
    const float sVarR = _startColorVar.r * rnd11();
    const float sR = clamp01(sVarR + _startColor.r);
    float sG, sBraw;
    if (_startColorVarUniform)
    {
        sG = clamp01(sVarR + _startColor.g);
        sBraw = sVarR + _startColor.b;
    }
    else
    {
        sG = clamp01(_startColor.g + _startColorVar.g * rnd11());
        sBraw = _startColor.b + _startColorVar.b * rnd11();
    }
    const float sB = clamp01(sBraw);
    const float sA = clamp01(_startColor.a + _startColorVar.a * rnd11());

    // end colour
    const float eVarR = _endColorVar.r * rnd11();
    const float eR = clamp01(eVarR + _endColor.r);
    float eG, eBraw;
    if (_endColorVarUniform)
    {
        eG = clamp01(eVarR + _endColor.g);
        eBraw = eVarR + _endColor.b;
    }
    else
    {
        eG = clamp01(_endColor.g + _endColorVar.g * rnd11());
        eBraw = _endColor.b + _endColorVar.b * rnd11();
    }
    const float eB = clamp01(eBraw);
    const float eA = clamp01(_endColor.a + _endColorVar.a * rnd11());

    p.age = 0.0f;
    p.color[0] = sR;
    p.color[1] = sG;
    p.color[2] = sB;
    p.color[3] = sA;
    p.deltaColor[0] = (eR - sR) / ttl;
    p.deltaColor[1] = (eG - sG) / ttl;
    p.deltaColor[2] = (eB - sB) / ttl;
    p.deltaColor[3] = (eA - sA) / ttl;

    // fade in / fade out
    const float fi = _fadeIn + _fadeInVar * rnd11();
    p.fadeIn = clampPositiveTo(fi, p.timeToLive);
    const float room = p.timeToLive - p.fadeIn;
    const float fo = _fadeOut + _fadeOutVar * rnd11();
    p.fadeOut = clampPositiveTo(fo, room);

    // start size
    float size = _startSize + _startSizeVar * rnd11();
    if (size <= 0.0f) size = 0.0f;
    p.size = size;

    // friction (P = velocity, S = size delta, R = rotation delta)
    const float fP = _frictionP + _frictionPVar * rnd11();
    p.frictionP = fP;
    const float fS = _frictionS + _frictionSVar * rnd11();
    p.frictionS = fS;
    const float fR = _frictionR + _frictionRVar * rnd11();
    p.frictionR = fR;
    p.hasFriction = fP != 0.0f || fS != 0.0f || fR != 0.0f;

    // end size
    const float endSize = _endSize + _endSizeVar * rnd11();
    float dSize = endSize;
    if (_endSizeRelative)
    {
        if ((size + endSize) < 0.0f) dSize = -size;
    }
    else
    {
        if (endSize <= 0.0f) dSize = 0.0f;
        dSize = dSize - size;
    }
    p.deltaSize = dSize / p.timeToLive;

    // spin
    const int startSpinInt = (int)(_startSpin + _startSpinVar * rnd11());
    int spin = startSpinInt;
    if ((unsigned int)(spin + 360) > 0x2D0u) spin %= 360;
    float rot = (float)spin;
    if (rot < 0.0f) rot = rot + 360.0f;
    p.rotation = rot;
    if (_dynamicRotation)
    {
        p.deltaRotation = 0.0f;
        float v = p.rotation;
        float c = 270.0f;
        const bool le = v <= 270.0f;
        if (v > 270.0f)
            v = v - 270.0f;
        else
            c = 90.0f;
        if (le) v = v + c;
        p.dynamicRotation = v;
    }
    else
    {
        p.dynamicRotation = 0.0f;
        int endSpin = (int)(_endSpin + _endSpinVar * rnd11());
        if (!_endSpinRelative) endSpin -= startSpinInt;
        p.deltaRotation = (float)endSpin / p.timeToLive;
    }

    // start position (world / node position at birth)
    if (_positionType == 0)
    {
        calculateWorldSpace();
        p.startPos[0] = _worldPos.x;
        p.startPos[1] = _worldPos.y;
    }
    else if (_positionType == 1)
    {
        p.startPos[0] = getPosition().x;
        p.startPos[1] = getPosition().y;
    }

    // emission angle (integer degrees)
    const int ang = (int)(_angle + _angleVar * rnd11());

    if (_emitterMode != 0)
    {
        // mode B (radius)
        const float startRadius = _startRadius + _startRadiusVar * rnd11();
        p.radius = startRadius;
        float endRadius = _endRadius + _endRadiusVar * rnd11();
        if (!_endRadiusRelative) endRadius = endRadius - startRadius;
        p.deltaRadius = endRadius / p.timeToLive;
        p.angle = (float)ang * 0.017453f;
        const float rps = (_rotatePerSecond + _rotatePerSecondVar * rnd11()) * 0.017453f;
        p.degreesPerSecond = rps;
        if (rps == 0.0f)
        {
            p.cosAngle = std::cos(p.angle);
            p.sinAngle = std::sin(p.angle);
        }
        if (_rotationIsDir || _dynamicRotation)
        {
            const float px = gdIsin(ang + 90);
            const float py = gdIsin(ang);
            const float a = gdApproxAtan2(py, px);
            p.rotation = p.rotation + (90.0f - a * 57.296f);
            if (_dynamicRotation)
            {
                if (p.degreesPerSecond == 0.0f) p.dynamicRotation = 0.0f;
            }
        }
    }
    else
    {
        // mode A (gravity)
        const float dx = gdIsin(ang + 90);
        const float dy = gdIsin(ang);
        const float speed = _speed + _speedVar * rnd11();
        p.dir[0] = dx * speed;
        p.dir[1] = dy * speed;
        p.radialAccel = _radialAccel + _radialAccelVar * rnd11();
        p.tangentialAccel = _tangentialAccel + _tangentialAccelVar * rnd11();
        if (_rotationIsDir || _dynamicRotation)
        {
            const float a = gdApproxAtan2(p.dir[1], p.dir[0]);
            p.rotation = p.rotation + (90.0f - a * 57.296f);
        }
    }
}

// ---- update 845383-845834 ----
void GDParticleSystem::update(float dt)
{
    _worldPosDirty = true;

    if (_isActive)
    {
        const float rate = _emissionRate;
        if (rate != 0.0f)
        {
            const float interval = 1.0f / rate;
            // GD: `emitCounter += dt` only when not already full; then add while emitCounter > interval
            // (a NEGATIVE rate makes `interval` negative -> always true -> fill to total)
            if (_particleCount < _totalParticles) _emitCounter = _emitCounter + dt;
            while (!(_particleCount >= _totalParticles || _emitCounter <= interval))
            {
                addParticle();
                _emitCounter = _emitCounter - interval;
            }
            const float duration = _duration;
            const float el = dt + _elapsed;
            _elapsed = el;
            if (duration != -1.0f && duration < el) stopSystem();
            updateVisible();
        }
    }

    if (!isVisible()) return;   // LABEL_106 (postStep is a VBO upload in GD - nothing to do here)

    const bool orderSens = _orderSensitive && !isBlendAdditive();
    _particleIdx = 0;

    float curX = 0.0f, curY = 0.0f;   // v94
    if (_positionType == 0)
    {
        calculateWorldSpace();
        curX = _worldPos.x;
        curY = _worldPos.y;
    }
    else if (_positionType == 1)
    {
        curX = getPosition().x;
        curY = getPosition().y;
    }
    const float v13 = dt * 10.0f;

    while (true)
    {
        if (_particleIdx >= _particleCount)
        {
            _transformSystemDirty = false;
            updateVisible();
            return;
        }

        GDParticle& p = _particles[_particleIdx];
        p.timeToLive = p.timeToLive - dt;

        if (p.timeToLive <= 0.0f)
        {
            // death: keep order (shift the tail down) or swap with the last particle
            if (_particleIdx != _particleCount - 1)
            {
                if (orderSens)
                {
                    for (unsigned int j = _particleIdx; j < _particleCount - 1; ++j)
                        _particles[j] = _particles[j + 1];
                }
                else
                {
                    p = _particles[_particleCount - 1];
                }
            }
            --_particleCount;
            if (_particleCount == 0 && _autoRemoveOnFinish) break;
            continue;
        }

        const float rot0 = p.rotation + dt * p.deltaRotation;
        p.rotation = rot0;

        if (_emitterMode == 0)
        {
            // ---- mode A
            float tx = _gravity.x;
            float ty = _gravity.y;
            float rx = 0.0f, ry = 0.0f;
            bool radialSkipped;
            const float radial = p.radialAccel;
            if (radial == 0.0f || (p.pos[0] == 0.0f && p.pos[1] == 0.0f))
            {
                radialSkipped = true;
            }
            else
            {
                float nx, ny;
                ccpNormalize(p.pos[0], p.pos[1], nx, ny);
                radialSkipped = false;
                rx = nx;
                ry = ny;
                tx = tx + nx * radial;
                ty = ty + ny * radial;
            }
            const float tangential = p.tangentialAccel;
            if (tangential != 0.0f)
            {
                if (radialSkipped)
                {
                    if (!(p.pos[0] == 0.0f && p.pos[1] == 0.0f))
                    {
                        float nx, ny;
                        ccpNormalize(p.pos[0], p.pos[1], nx, ny);
                        const float old = nx;
                        tx = tx + (-ny) * tangential;
                        ty = ty + old * tangential;
                    }
                }
                else
                {
                    const float old = rx;
                    tx = tx + (-ry) * tangential;
                    ty = ty + old * tangential;
                }
            }

            const float vx = p.dir[0] + dt * tx;
            const float vy = p.dir[1] + dt * ty;
            p.dir[0] = vx;
            p.dir[1] = vy;
            const float mx = vx * dt;
            const float my = vy * dt;
            const float dyn = p.dynamicRotation;
            const float x0 = p.pos[0];
            const float y0 = p.pos[1];
            if (dyn == 0.0f)
            {
                p.pos[0] = x0 + mx;
                p.pos[1] = y0 + my;
            }
            else
            {
                const float at = gdApproxAtan2(my, mx);
                const float cur = p.rotation;
                float diff = (dyn - at * 57.296f) - cur;
                if (diff <= 180.0f)
                {
                    if (diff < -180.0f) diff = diff + 360.0f;
                }
                else
                {
                    diff = diff - 360.0f;
                }
                p.rotation = cur + diff * v13;
                p.pos[1] = y0 + my;
                p.pos[0] = x0 + mx;
            }
        }
        else
        {
            // ---- mode B (radius)
            const float dyn = p.dynamicRotation;
            const float radius = p.radius + dt * p.deltaRadius;
            p.radius = radius;
            const float dps = p.degreesPerSecond;
            if (dyn == 0.0f)
            {
                float py;
                if (dps == 0.0f)
                {
                    p.pos[0] = -(p.cosAngle * radius);
                    py = p.sinAngle;
                }
                else
                {
                    float a = p.angle + dps * dt;
                    if (a <= 6.2832f)
                    {
                        if (a < 0.0f) a = a + 6.2832f;
                    }
                    else
                    {
                        a = a - 6.2832f;
                    }
                    p.angle = a;
                    const int deg = (int)(p.angle * 57.296f);
                    const int cosIdx = ((int16_t)deg <= 270) ? (int16_t)(deg + 90) : (int16_t)(deg - 270);
                    p.pos[0] = -(gdIsin0_360(cosIdx) * radius);
                    py = gdIsin0_360((int16_t)deg);
                }
                p.pos[1] = -(py * radius);
            }
            else
            {
                const float a = p.angle + dt * dps;
                p.angle = a;
                const float nx = -(std::cos(a) * radius);
                const float ny = -(std::sin(a) * radius);
                float diff = (dyn - gdApproxAtan2(ny - p.pos[1], nx - p.pos[0]) * 57.296f) - rot0;
                if (diff <= 180.0f)
                {
                    if (diff < -180.0f) diff = diff + 360.0f;
                }
                else
                {
                    diff = diff - 360.0f;
                }
                const float ageBefore = p.age;
                p.pos[0] = nx;
                p.pos[1] = ny;
                p.rotation = (ageBefore < 0.1f) ? (rot0 + diff) : (rot0 + diff * v13);
            }
        }

        // LABEL_30: age, colour, size, rotation wrap, quad
        const float newAge = dt + p.age;
        p.age = newAge;
        float cb;
        if (_uniformObjColor)
        {
            const float t = newAge * p.invLife;
            p.color[0] = (t * _uniformColorEnd[0]) + ((1.0f - t) * _uniformColorStart[0]);
            p.color[1] = (t * _uniformColorEnd[1]) + ((1.0f - t) * _uniformColorStart[1]);
            cb = (t * _uniformColorEnd[2]) + ((1.0f - t) * _uniformColorStart[2]);
        }
        else
        {
            p.color[0] = p.color[0] + dt * p.deltaColor[0];
            p.color[1] = p.color[1] + dt * p.deltaColor[1];
            cb = p.color[2] + dt * p.deltaColor[2];
        }
        p.color[2] = cb;
        p.color[3] = p.color[3] + dt * p.deltaColor[3];
        float sz = p.size + dt * p.deltaSize;
        if (sz <= 0.0f) sz = 0.0f;
        p.size = sz;
        if (p.rotation > 360.0f)
            p.rotation = p.rotation - 360.0f;
        else if (p.rotation < 0.0f)
            p.rotation = p.rotation + 360.0f;

        float qx = p.pos[0];
        float qy = p.pos[1];
        if ((unsigned int)_positionType <= 1u)
        {
            qx = (qx - curX) + p.startPos[0];
            qy = (qy - curY) + p.startPos[1];
        }
        updateQuadWithParticle(p, qx, qy);

        if (p.hasFriction)
        {
            if (p.frictionP != 0.0f)
            {
                const float f = 1.0f - dt * p.frictionP;
                p.dir[0] = p.dir[0] * f;
                p.dir[1] = p.dir[1] * f;
            }
            if (p.frictionS != 0.0f) p.deltaSize = p.deltaSize * (1.0f - dt * p.frictionS);
            if (p.frictionR != 0.0f) p.deltaRotation = p.deltaRotation * (1.0f - dt * p.frictionR);
        }
        ++_particleIdx;
    }

    // all particles dead and autoRemoveOnFinish (loop break above)
    _finished = true;
    if (_removeOnFinishNoCleanup)
    {
        removeFromParentAndCleanup(false);   // UNCERTAIN 2
    }
    else
    {
        if (_updateScheduled) unscheduleUpdate();
        removeFromParentAndCleanup(true);
    }
}

// ---- CCParticleSystemQuad::updateQuadWithParticle 848005 (x,y = a3) ----
void GDParticleSystem::updateQuadWithParticle(const GDParticle& p, float x, float y)
{
    if (_particleIdx >= _quads.size()) return;
    V3F_T2F_C4B_Quad& q = _quads[_particleIdx];

    float v8 = p.age;
    float v10 = p.fadeIn;
    const float opacity = (float)_gdOpacity;
    const float c0 = p.color[0];

    uint8_t cr, cg, cb, ca;
    bool fade = v8 < v10;
    if (!fade)
    {
        v8 = p.timeToLive;
        v10 = p.fadeOut;
        fade = v8 < v10;
    }
    if (_opacityModifyRGB)
    {
        float v12 = opacity * p.color[3];
        if (fade) v12 = v12 * (v8 / v10);
        cr = (uint8_t)f2u(v12 * c0);
        cg = (uint8_t)f2u(v12 * p.color[1]);
        cb = (uint8_t)f2u(v12 * p.color[2]);
        ca = (uint8_t)f2u(v12);
    }
    else
    {
        float v13 = opacity;
        if (fade) v13 = v13 * (v8 / v10);
        cr = (uint8_t)f2u(v13 * c0);
        cg = (uint8_t)f2u(v13 * p.color[1]);
        cb = (uint8_t)f2u(v13 * p.color[2]);
        ca = (uint8_t)f2u(v13 * p.color[3]);
    }
    const Color32 col(cr, cg, cb, ca);
    q.bl.color = col;
    q.tl.color = col;
    q.br.color = col;
    q.tr.color = col;

    const float rot = p.rotation;
    const float h = p.size * 0.5f;
    if (rot == 0.0f)
    {
        // GD (+24,+0 = x-h ; +72,+48 = x+h ; +4,+52 = y+h ; +28,+76 = y-h)
        q.tl.position.x = x - h;
        q.bl.position.x = x - h;
        q.tr.position.x = x + h;
        q.br.position.x = x + h;
        q.bl.position.y = y + h;
        q.br.position.y = y + h;
        q.tl.position.y = y - h;
        q.tr.position.y = y - h;
    }
    else
    {
        const float nh = -h;
        const int ang = (int)(360.0f - rot);
        const int cosIdx = ((int16_t)ang <= 270) ? (int16_t)(ang + 90) : (int16_t)(ang - 270);
        const float s1 = nh * gdIsin0_360(cosIdx);        // v20
        const float s2 = nh * gdIsin0_360((int16_t)ang);  // v18 * result
        const float v21 = s1 - s2;
        const float v22 = s2 + s1;
        const float v23 = s2 - s1;
        q.tl.position.x = v21 + x;
        q.tl.position.y = v22 + y;
        q.bl.position.x = v22 + x;
        q.bl.position.y = v23 + y;
        q.tr.position.x = ((-s1) - s2) + x;
        q.tr.position.y = v21 + y;
        q.br.position.x = v23 + x;
        q.br.position.y = ((-s2) - s1) + y;
    }
    q.bl.position.z = q.tl.position.z = q.br.position.z = q.tr.position.z = 0.0f;
}

// ---- draw (CCParticleSystemQuad::draw 847953 -> axmol QuadCommand) ----
void GDParticleSystem::draw(Renderer* renderer, const Mat4& transform, uint32_t flags)
{
    if (!_texture || !_programState || _particleCount == 0 || _particleIdx == 0) return;
    auto* ps = _quadCommand.unsafePS();
    if (!ps) return;
    const unsigned int count = _particleIdx < _quads.size() ? _particleIdx : (unsigned int)_quads.size();

    Mat4 projectionMat = _director->getMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION);
    ps->setUniform(_mvpMatrixLocation, projectionMat.m, sizeof(projectionMat.m));

    // one QuadCommand holds at most kQuadsPerCommand quads: larger systems are submitted in chunks
    const unsigned int first = std::min(count, kQuadsPerCommand);
    _quadCommand.init(_globalZOrder, _texture, _blendFunc, _quads.data(), first, transform, flags);
    renderer->addCommand(&_quadCommand);
    size_t k = 0;
    for (unsigned int off = first; off < count; off += kQuadsPerCommand, ++k)
    {
        if (k >= _extraQuadCommands.size())
        {
            _extraQuadCommands.push_back(std::make_unique<QuadCommand>());
            _extraQuadCommands.back()->setWeakPSVL(_programState, _vertexLayout);
        }
        QuadCommand* qc = _extraQuadCommands[k].get();
        qc->init(_globalZOrder, _texture, _blendFunc, _quads.data() + off, std::min(kQuadsPerCommand, count - off), transform, flags);
        renderer->addCommand(qc);
    }
}

// ---- GameToolbox::particleStringToStruct 44862-45185 ----
void GDParticleSystem::particleStringToStruct(const std::string& s, GDParticleStruct& d)
{
    d = GDParticleStruct{};
    if (s.empty()) return;
    const std::vector<std::string> t = splitA(s);
    const size_t n = t.size();
    if (n <= 62) return;   // GD leaves the struct untouched (zero)

    auto I = [&](size_t i) { return std::atoi(t[i].c_str()); };
    auto F = [&](size_t i) { return (float)std::atof(t[i].c_str()); };

    d.totalParticles = I(0);
    d.duration = F(1);
    d.life = F(2);
    d.lifeVar = F(3);
    d.emissionRate = I(4);
    d.angle = I(5);
    d.angleVar = I(6);
    d.speed = I(7);
    d.speedVar = I(8);
    d.posVarX = I(9);
    d.posVarY = I(10);
    d.gravityX = I(11);
    d.gravityY = I(12);
    d.radialAccel = I(13);
    d.radialAccelVar = I(14);
    d.tangentialAccel = I(15);
    d.tangentialAccelVar = I(16);
    d.startSize = I(17);
    d.startSizeVar = I(18);
    d.startSpin = I(19);
    d.startSpinVar = I(20);
    d.startColor[0] = F(21);
    d.startColorVar[0] = F(22);
    d.startColor[1] = F(23);
    d.startColorVar[1] = F(24);
    d.startColor[2] = F(25);
    d.startColorVar[2] = F(26);
    d.startColor[3] = F(27);
    d.startColorVar[3] = F(28);
    d.endSize = I(29);
    d.endSizeVar = I(30);
    d.endSpin = I(31);
    d.endSpinVar = I(32);
    d.endColor[0] = F(33);
    d.endColorVar[0] = F(34);
    d.endColor[1] = F(35);
    d.endColorVar[1] = F(36);
    d.endColor[2] = F(37);
    d.endColorVar[2] = F(38);
    d.endColor[3] = F(39);
    d.endColorVar[3] = F(40);
    d.fadeIn = F(41);
    d.fadeInVar = F(42);
    d.fadeOut = F(43);
    d.fadeOutVar = F(44);
    d.startRadius = I(45);
    d.startRadiusVar = I(46);
    d.endRadius = I(47);
    d.endRadiusVar = I(48);
    d.rotatePerSecond = I(49);
    d.rotatePerSecondVar = I(50);
    d.emitterMode = I(51);
    d.positionType = I(52);
    d.additive = I(53) != 0;
    d.endSpinRelative = I(54) != 0;
    d.rotationIsDir = I(55) != 0;
    d.dynamicRotation = I(56) != 0;
    d.textureIndex = I(57);
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "particle_%02d_001.png", d.textureIndex);
        d.frameName = buf;
    }
    d.uniformObjColor = I(58) != 0;
    d.frictionP = F(59);
    d.frictionPVar = F(60);
    d.respawn = F(61);
    d.respawnVar = F(62);
    d.orderSensitive = n > 63 && I(63) != 0;
    d.endSizeRelative = n > 64 && I(64) != 0;
    d.endRadiusRelative = n > 65 && I(65) != 0;
    d.startColorVarUniform = n > 66 && I(66) != 0;
    d.endColorVarUniform = n > 67 && I(67) != 0;
    d.frictionS = n > 68 ? F(68) : 0.0f;
    d.frictionSVar = n > 69 ? F(69) : 0.0f;
    d.frictionR = n > 70 ? F(70) : 0.0f;
    d.frictionRVar = n > 71 ? F(71) : 0.0f;
}

// ---- GameToolbox::particleFromStruct 43927-44069 (setter order preserved) ----
GDParticleSystem* GDParticleSystem::particleFromStruct(const GDParticleStruct& d, GDParticleSystem* existing,
                                                       bool dontScheduleUpdate)
{
    GDParticleSystem* ps = existing;
    if (ps)
        ps->setTotalParticles(d.totalParticles);
    else
        ps = createWithTotalParticles((unsigned int)d.totalParticles, dontScheduleUpdate);
    if (!ps) return nullptr;

    ps->setDuration(d.duration);
    ps->setLife(d.life);
    ps->setLifeVar(d.lifeVar);
    ps->setEmissionRate((float)d.emissionRate);
    ps->setAngle((float)d.angle);
    ps->setAngleVar((float)d.angleVar);
    ps->setSpeed((float)d.speed);
    ps->setSpeedVar((float)d.speedVar);
    ps->setPosVar(Vec2((float)d.posVarX, (float)d.posVarY));
    ps->setGravity(Vec2((float)d.gravityX, (float)d.gravityY));
    ps->setRadialAccel((float)d.radialAccel);
    ps->setRadialAccelVar((float)d.radialAccelVar);
    ps->setTangentialAccel((float)d.tangentialAccel);
    ps->setTangentialAccelVar((float)d.tangentialAccelVar);
    ps->setStartSize((float)d.startSize);
    ps->setStartSizeVar((float)d.startSizeVar);
    ps->setStartSpin((float)d.startSpin);
    ps->setStartSpinVar((float)d.startSpinVar);
    ps->setStartColor(Color(d.startColor[0], d.startColor[1], d.startColor[2], d.startColor[3]));
    ps->setStartColorVar(Color(d.startColorVar[0], d.startColorVar[1], d.startColorVar[2], d.startColorVar[3]));
    ps->setEndSize((float)d.endSize);
    ps->setEndSizeVar((float)d.endSizeVar);
    ps->setEndSpin((float)d.endSpin);
    ps->setEndSpinVar((float)d.endSpinVar);
    ps->setEndColor(Color(d.endColor[0], d.endColor[1], d.endColor[2], d.endColor[3]));
    ps->setEndColorVar(Color(d.endColorVar[0], d.endColorVar[1], d.endColorVar[2], d.endColorVar[3]));
    ps->_fadeIn = d.fadeIn;         // +408
    ps->_fadeInVar = d.fadeInVar;   // +412
    ps->_fadeOut = d.fadeOut;       // +416
    ps->_fadeOutVar = d.fadeOutVar; // +420
    ps->setStartRadius((float)d.startRadius);
    ps->setStartRadiusVar((float)d.startRadiusVar);
    ps->setEndRadius((float)d.endRadius);
    ps->setEndRadiusVar((float)d.endRadiusVar);
    ps->setRotatePerSecond((float)d.rotatePerSecond);
    ps->setRotatePerSecondVar((float)d.rotatePerSecondVar);
    ps->setEmitterModeInt(d.emitterMode);
    ps->setPositionTypeInt(d.positionType);
    ps->setBlendAdditive(d.additive);
    ps->_endSpinRelative = d.endSpinRelative;   // +456
    ps->setRotationIsDir(d.rotationIsDir);
    ps->_dynamicRotation = d.dynamicRotation;   // +459
    {
        SpriteFrame* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(d.frameName);
        ps->setDisplayFrame(frame);
    }
    ps->_textureIndex = (int16_t)d.textureIndex;   // +724
    ps->_uniformObjColor = d.uniformObjColor;      // +644
    ps->_frictionP = d.frictionP;                  // +424
    ps->_frictionPVar = d.frictionPVar;            // +428
    ps->_respawn = d.respawn;                      // +448
    ps->_respawnVar = d.respawnVar;                // +452
    ps->_orderSensitive = d.orderSensitive;        // +460
    ps->_endSizeRelative = d.endSizeRelative;      // +457
    ps->_endRadiusRelative = d.endRadiusRelative;  // +458
    ps->_startColorVarUniform = d.startColorVarUniform;   // +461
    ps->_endColorVarUniform = d.endColorVarUniform;       // +462
    ps->_frictionS = d.frictionS;                  // +432
    ps->_frictionSVar = d.frictionSVar;            // +436
    ps->_frictionR = d.frictionR;                  // +440
    ps->_frictionRVar = d.frictionRVar;            // +444

    if (existing) ps->resetSystem();
    ps->saveDefaults();
    return ps;
}

// GameToolbox::particleFromString 45186: empty string -> returns the incoming system (null) untouched
GDParticleSystem* GDParticleSystem::createFromString(const std::string& s, bool dontScheduleUpdate)
{
    if (s.empty()) return nullptr;
    GDParticleStruct d;
    particleStringToStruct(s, d);
    return particleFromStruct(d, nullptr, dontScheduleUpdate);
}

bool GDParticleSystem::applyString(const std::string& s)
{
    if (s.empty()) return false;
    GDParticleStruct d;
    particleStringToStruct(s, d);
    return particleFromStruct(d, this, false) != nullptr;
}

GDParticleSystem* GameToolbox::particleFromString(const std::string& s, GDParticleSystem* existing, bool dontScheduleUpdate)
{
    if (s.empty()) return existing;
    GDParticleStruct d;
    GDParticleSystem::particleStringToStruct(s, d);
    return GDParticleSystem::particleFromStruct(d, existing, dontScheduleUpdate);
}
