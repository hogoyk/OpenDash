/*************************************************************************
    OpenDash - GDParticleSystem
    Verbatim port of Geometry Dash 2.2's RobTop-modified cocos2d-x
    CCParticleSystem + CCParticleSystemQuad (one class), plus
    GameToolbox::particleStringToStruct / particleFromStruct (the
    'a'-separated level particle string, key 145 of object 2065).

    Field map with IDA offsets: the top of GDParticleSystem.cpp.
*************************************************************************/

#pragma once

#include <cstdint>
#include <type_traits>
#include <string>
#include <string_view>
#include <vector>

#include "axmol/2d/ParticleSystem.h"   // ax::ParticleSystem::Mode / ::PositionType enums only
#include "axmol/renderer/QuadCommand.h"
#include "axmol/base/Value.h"

namespace ax
{
class SpriteFrame;
class Texture2D;
}  // namespace ax

// One particle, EXACTLY GD's 148-byte sCCParticle (comments = byte offset in the struct).
struct GDParticle
{
    float pos[2];          // +0   current position (mode A: offset from the emitter; mode B: polar result)
    float startPos[2];     // +8   emitter position at birth (world space for FREE, node position for RELATIVE)
    float color[4];        // +16  current r,g,b,a (0..1)
    float deltaColor[4];   // +32  (end - start) / life
    float size;            // +48
    float deltaSize;       // +52
    float rotation;        // +56  degrees
    float deltaRotation;   // +60  degrees / second
    float timeToLive;      // +64  remaining life (seconds)
    float invLife;         // +68  1 / initial life
    int   atlasIndex;      // +72  batch-node slot (unused here, copied like GD)
    float age;             // +76  elapsed life (seconds)
    float fadeIn;          // +80  alpha fade-in duration (0 = none)
    float fadeOut;         // +84  alpha fade-out duration (0 = none)
    float dynamicRotation; // +88  "dynamic rotation" target (rotation+90 wrapped); 0 = off
    bool  hasFriction;     // +92  any of frictionP/S/R != 0
    float frictionP;       // +96  velocity friction (mode A direction vector)
    float frictionS;       // +100 size-delta friction
    float frictionR;       // +104 rotation-delta friction
    // mode A (gravity)
    float dir[2];          // +108 velocity
    float radialAccel;     // +116
    float tangentialAccel; // +120
    // mode B (radius)
    float angle;           // +124 radians
    float degreesPerSecond;// +128 radians / second (rotatePerSecond * 0.017453)
    float radius;          // +132
    float deltaRadius;     // +136 radius / second
    float cosAngle;        // +140 cached cos(angle) when degreesPerSecond == 0
    float sinAngle;        // +144 cached sin(angle) when degreesPerSecond == 0
};
static_assert(sizeof(GDParticle) == 148, "GDParticle must match GD's 148-byte sCCParticle");

// GameToolbox's particle struct as filled by particleStringToStruct. Members are named by TOKEN index
// ("tNN") where the meaning is a raw token; ints are atoi'd, floats atof'd (narrowed), bools are atoi != 0.
struct GDParticleStruct
{
    int   totalParticles = 0;          // t0
    float duration = 0, life = 0, lifeVar = 0;   // t1..t3
    int   emissionRate = 0;            // t4 (int!, negative = fill to total and keep full)
    int   angle = 0, angleVar = 0;     // t5, t6
    int   speed = 0, speedVar = 0;     // t7, t8
    int   posVarX = 0, posVarY = 0;    // t9, t10
    int   gravityX = 0, gravityY = 0;  // t11, t12
    int   radialAccel = 0, radialAccelVar = 0;         // t13, t14
    int   tangentialAccel = 0, tangentialAccelVar = 0; // t15, t16
    int   startSize = 0, startSizeVar = 0;             // t17, t18
    int   startSpin = 0, startSpinVar = 0;             // t19, t20
    float startColor[4]    = {0, 0, 0, 0};  // t21 r, t23 g, t25 b, t27 a
    float startColorVar[4] = {0, 0, 0, 0};  // t22 r, t24 g, t26 b, t28 a
    int   endSize = 0, endSizeVar = 0;                 // t29, t30
    int   endSpin = 0, endSpinVar = 0;                 // t31, t32
    float endColor[4]    = {0, 0, 0, 0};    // t33 r, t35 g, t37 b, t39 a
    float endColorVar[4] = {0, 0, 0, 0};    // t34 r, t36 g, t38 b, t40 a
    float fadeIn = 0, fadeInVar = 0, fadeOut = 0, fadeOutVar = 0;  // t41..t44
    int   startRadius = 0, startRadiusVar = 0, endRadius = 0, endRadiusVar = 0;  // t45..t48
    int   rotatePerSecond = 0, rotatePerSecondVar = 0; // t49, t50
    int   emitterMode = 0;             // t51 (0 gravity, nonzero radius)
    int   positionType = 0;            // t52 (0 free, 1 relative, other grouped)
    bool  additive = false;            // t53
    bool  endSpinRelative = false;     // t54 -> +456
    bool  rotationIsDir = false;       // t55 -> setRotationIsDir (+308)
    bool  dynamicRotation = false;     // t56 -> +459
    int   textureIndex = 0;            // t57 -> +724 (short) and frame particle_%02d_001.png
    bool  uniformObjColor = false;     // t58 -> +644
    float frictionP = 0, frictionPVar = 0;  // t59, t60 -> +424, +428
    float respawn = 0, respawnVar = 0;      // t61, t62 -> +448, +452
    bool  orderSensitive = false;      // t63 -> +460   (absent = 0)
    bool  endSizeRelative = false;     // t64 -> +457
    bool  endRadiusRelative = false;   // t65 -> +458
    bool  startColorVarUniform = false;// t66 -> +461
    bool  endColorVarUniform = false;  // t67 -> +462
    float frictionS = 0, frictionSVar = 0;  // t68, t69 -> +432, +436   (absent = 0)
    float frictionR = 0, frictionRVar = 0;  // t70, t71 -> +440, +444   (absent = 0)
    std::string frameName;             // "particle_%02d_001.png" (t57)
};

class GDParticleSystem : public ax::Node, public ax::TextureProtocol
{
public:
    using RandomFn = int (*)();

    // ---- creation ---------------------------------------------------------------------------------
    // CCParticleSystemQuad::create() (150 particles)
    static GDParticleSystem* create();
    // CCParticleSystemQuad::create(plist) (initWithFile). dontScheduleUpdate = GD's a3.
    static GDParticleSystem* create(std::string_view plistFile, bool dontScheduleUpdate = false);
    static GDParticleSystem* create(const ax::ValueMap& dictionary, std::string_view dirname = "", bool dontScheduleUpdate = false);
    // CCParticleSystemQuad::createWithTotalParticles(n, a3)
    static GDParticleSystem* createWithTotalParticles(unsigned int total, bool dontScheduleUpdate = false);

    // GameToolbox::particleFromString (null/empty string -> returns `existing` untouched, i.e. nullptr for create)
    static GDParticleSystem* createFromString(const std::string& s, bool dontScheduleUpdate = false);
    // particleFromString(s, this): setTotalParticles, every field overwritten, resetSystem() + saveDefaults()
    bool applyString(const std::string& s);
    // GameToolbox::particleStringToStruct ("a"-separated; fewer than 63 tokens leaves `out` zeroed like GD)
    static void particleStringToStruct(const std::string& s, GDParticleStruct& out);
    // GameToolbox::particleFromStruct (existing may be null)
    static GDParticleSystem* particleFromStruct(const GDParticleStruct& d, GDParticleSystem* existing, bool dontScheduleUpdate = false);

    // RNG used by initParticle (GD: sub_5B76A8 = 64-bit MSVC LCG, (x>>16)&0x7FFF). Swap for tests/determinism.
    static void setRandomSource(RandomFn fn);   // nullptr restores GD's LCG
    static void seedRandom(uint64_t state);     // seed of the built-in LCG (GD's initial state is unknown)

    GDParticleSystem();
    ~GDParticleSystem() override;

    // ---- init -------------------------------------------------------------------------------------
    bool init() override;                                    // initWithTotalParticles(150, false)
    bool initWithTotalParticles(unsigned int total, bool dontScheduleUpdate = false);
    bool initWithFile(std::string_view plistFile, bool dontScheduleUpdate = false);
    bool initWithDictionary(const ax::ValueMap& dictionary, std::string_view dirname, bool dontScheduleUpdate = false);

    // ---- lifecycle --------------------------------------------------------------------------------
    void resetSystem();                 // GD: kills every particle, active, elapsed 0, finished flag clear
    void stopSystem();                  // inactive, elapsed = duration, emitCounter = 0 (particles keep living)
    void resumeSystem() { _isActive = true; }   // RobTop addition
    void start() { resetSystem(); }
    void stop() { stopSystem(); }
    bool isActive() const { return _isActive; }
    bool isFull() const { return _particleCount == _totalParticles; }
    bool addParticle();
    void updateWithNoTime() { update(0.0f); }
    float getTimeElapsed() const { return _elapsed; }
    bool isFinished() const { return _finished; }   // +463

    void update(float dt) override;
    void draw(ax::Renderer* renderer, const ax::Mat4& transform, uint32_t flags) override;
    void setVisible(bool visible) override;
    void setScale(float s) override { _transformSystemDirty = true; Node::setScale(s); }
    void setScale(float sx, float sy) override { _transformSystemDirty = true; Node::setScale(sx, sy); }
    void setScaleX(float s) override { _transformSystemDirty = true; Node::setScaleX(s); }
    void setScaleY(float s) override { _transformSystemDirty = true; Node::setScaleY(s); }
    void setRotation(float r) override { _transformSystemDirty = true; Node::setRotation(r); }

    // ---- saved defaults ---------------------------------------------------------------------------
    void saveDefaults();
    void loadDefaults();
    void loadScaledDefaults(float scale);
    float getDefAngle() const { return _defAngle; }

    // ---- texture / blend (TextureProtocol) --------------------------------------------------------
    ax::Texture2D* getTexture() const override { return _texture; }
    void setTexture(ax::Texture2D* texture) override;
    void setTextureWithRect(ax::Texture2D* texture, const ax::Rect& rect);
    void setDisplayFrame(ax::SpriteFrame* spriteFrame);
    const ax::BlendFunc& getBlendFunc() const override { return _blendFunc; }
    void setBlendFunc(const ax::BlendFunc& blendFunc) override;
    void setGLBlendFunc(int src, int dst);           // GD's (src, dst) as GL enums (1, 770, 771...)
    void setBlendAdditive(bool additive);
    bool isBlendAdditive() const { return _blendSrc == 770 && _blendDst == 1; }
    bool isOpacityModifyRGB() const { return _opacityModifyRGB; }
    void setOpacityModifyRGB(bool v) { _opacityModifyRGB = v; }
    // CCParticleSystemQuad +726: the 0..255 factor every particle colour/alpha is multiplied by
    void setGDOpacity(uint8_t o) { _gdOpacity = o; }
    uint8_t getGDOpacity() const { return _gdOpacity; }
    // +724 (short): particle texture index (token 57), metadata only
    void setTextureIndex(int16_t i) { _textureIndex = i; }
    int16_t getTextureIndex() const { return _textureIndex; }

    // ---- properties (names follow axmol's ParticleSystem / cocos2d) -------------------------------
    int getTotalParticles() const { return (int)_totalParticles; }
    void setTotalParticles(int total);               // CCParticleSystemQuad::setTotalParticles (realloc + reset)
    int getParticleCount() const { return (int)_particleCount; }

    float getDuration() const { return _duration; }
    void setDuration(float v) { _duration = v; }
    float getLife() const { return _life; }
    void setLife(float v) { _life = v; }
    float getLifeVar() const { return _lifeVar; }
    void setLifeVar(float v) { _lifeVar = v; }
    float getAngle() const { return _angle; }
    void setAngle(float v) { _angle = v; }
    float getAngleVar() const { return _angleVar; }
    void setAngleVar(float v) { _angleVar = v; }
    float getEmissionRate() const { return _emissionRate; }
    void setEmissionRate(float v) { _emissionRate = v; }
    void updateEmissionRate();                       // emissionRate = totalParticles / life (dictionary init)

    const ax::Vec2& getSourcePosition() const { return _sourcePosition; }
    void setSourcePosition(const ax::Vec2& p) { _sourcePosition = p; }
    const ax::Vec2& getPosVar() const { return _posVar; }
    void setPosVar(const ax::Vec2& p) { _posVar = p; }

    ax::ParticleSystem::Mode getEmitterMode() const
    {
        return _emitterMode ? ax::ParticleSystem::Mode::RADIUS : ax::ParticleSystem::Mode::GRAVITY;
    }
    void setEmitterMode(ax::ParticleSystem::Mode m) { _emitterMode = (int)m; }
    void setEmitterModeInt(int m) { _emitterMode = m; }
    int getEmitterModeInt() const { return _emitterMode; }
    ax::ParticleSystem::PositionType getPositionType() const
    {
        return _positionType == 0 ? ax::ParticleSystem::PositionType::FREE
               : _positionType == 1 ? ax::ParticleSystem::PositionType::RELATIVE
                                    : ax::ParticleSystem::PositionType::GROUPED;
    }
    void setPositionType(ax::ParticleSystem::PositionType t) { _positionType = (int)t; }
    // GD's tCCPositionType (free 0, relative 1, grouped 2: the same numbers)
    template <class E>
        requires(std::is_enum_v<E> && !std::is_same_v<E, ax::ParticleSystem::PositionType>)
    void setPositionType(E t) { _positionType = static_cast<int>(t); }
    int getPositionTypeInt() const { return _positionType; }
    void setPositionTypeInt(int t) { _positionType = t; }

    bool isAutoRemoveOnFinish() const { return _autoRemoveOnFinish; }
    void setAutoRemoveOnFinish(bool v) { _autoRemoveOnFinish = v; }
    // +593 (uncertain, see spec): when set the finish-removal skips unscheduleUpdate and cleans up nothing
    void setRemoveOnFinishNoCleanup(bool v) { _removeOnFinishNoCleanup = v; }

    // mode A
    const ax::Vec2& getGravity() const { return _gravity; }
    void setGravity(const ax::Vec2& g) { _gravity = g; }
    float getSpeed() const { return _speed; }
    void setSpeed(float v) { _speed = v; }
    float getSpeedVar() const { return _speedVar; }
    void setSpeedVar(float v) { _speedVar = v; }
    float getTangentialAccel() const { return _tangentialAccel; }
    void setTangentialAccel(float v) { _tangentialAccel = v; }
    float getTangentialAccelVar() const { return _tangentialAccelVar; }
    void setTangentialAccelVar(float v) { _tangentialAccelVar = v; }
    float getRadialAccel() const { return _radialAccel; }
    void setRadialAccel(float v) { _radialAccel = v; }
    float getRadialAccelVar() const { return _radialAccelVar; }
    void setRadialAccelVar(float v) { _radialAccelVar = v; }
    bool getRotationIsDir() const { return _rotationIsDir; }
    void setRotationIsDir(bool v) { _rotationIsDir = v; }
    // mode B
    float getStartRadius() const { return _startRadius; }
    void setStartRadius(float v) { _startRadius = v; }
    float getStartRadiusVar() const { return _startRadiusVar; }
    void setStartRadiusVar(float v) { _startRadiusVar = v; }
    float getEndRadius() const { return _endRadius; }
    void setEndRadius(float v) { _endRadius = v; }
    float getEndRadiusVar() const { return _endRadiusVar; }
    void setEndRadiusVar(float v) { _endRadiusVar = v; }
    float getRotatePerSecond() const { return _rotatePerSecond; }
    void setRotatePerSecond(float v) { _rotatePerSecond = v; }
    float getRotatePerSecondVar() const { return _rotatePerSecondVar; }
    void setRotatePerSecondVar(float v) { _rotatePerSecondVar = v; }

    float getStartSize() const { return _startSize; }
    void setStartSize(float v) { _startSize = v; }
    float getStartSizeVar() const { return _startSizeVar; }
    void setStartSizeVar(float v) { _startSizeVar = v; }
    float getEndSize() const { return _endSize; }
    void setEndSize(float v) { _endSize = v; }
    float getEndSizeVar() const { return _endSizeVar; }
    void setEndSizeVar(float v) { _endSizeVar = v; }
    float getStartSpin() const { return _startSpin; }
    void setStartSpin(float v) { _startSpin = v; }
    float getStartSpinVar() const { return _startSpinVar; }
    void setStartSpinVar(float v) { _startSpinVar = v; }
    float getEndSpin() const { return _endSpin; }
    void setEndSpin(float v) { _endSpin = v; }
    float getEndSpinVar() const { return _endSpinVar; }
    void setEndSpinVar(float v) { _endSpinVar = v; }

    const ax::Color& getStartColor() const { return _startColor; }
    void setStartColor(const ax::Color& c) { _startColor = c; }
    const ax::Color& getStartColorVar() const { return _startColorVar; }
    void setStartColorVar(const ax::Color& c) { _startColorVar = c; }
    const ax::Color& getEndColor() const { return _endColor; }
    void setEndColor(const ax::Color& c) { _endColor = c; }
    const ax::Color& getEndColorVar() const { return _endColorVar; }
    void setEndColorVar(const ax::Color& c) { _endColorVar = c; }

    // GD fade in / out (per particle, seconds) +408..+420
    float getSpawnFadeIn() const { return _fadeIn; }
    void setSpawnFadeIn(float v) { _fadeIn = v; }
    float getSpawnFadeInVar() const { return _fadeInVar; }
    void setSpawnFadeInVar(float v) { _fadeInVar = v; }
    void setGDFadeOut(float time, float var) { _fadeOut = time; _fadeOutVar = var; }
    float getGDFadeOut() const { return _fadeOut; }
    float getGDFadeOutVar() const { return _fadeOutVar; }

    // friction (+424..+444), respawn (+448/+452: consumed by ParticleGameObject, not by the system itself)
    float getFrictionP() const { return _frictionP; }
    void setFrictionP(float v) { _frictionP = v; }
    float getFrictionPVar() const { return _frictionPVar; }
    void setFrictionPVar(float v) { _frictionPVar = v; }
    float getFrictionS() const { return _frictionS; }
    void setFrictionS(float v) { _frictionS = v; }
    float getFrictionSVar() const { return _frictionSVar; }
    void setFrictionSVar(float v) { _frictionSVar = v; }
    float getFrictionR() const { return _frictionR; }
    void setFrictionR(float v) { _frictionR = v; }
    float getFrictionRVar() const { return _frictionRVar; }
    void setFrictionRVar(float v) { _frictionRVar = v; }
    float getRespawn() const { return _respawn; }
    void setRespawn(float v) { _respawn = v; }
    float getRespawnVar() const { return _respawnVar; }
    void setRespawnVar(float v) { _respawnVar = v; }

    // flags
    bool getEndSpinRelative() const { return _endSpinRelative; }
    void setEndSpinRelative(bool v) { _endSpinRelative = v; }
    bool getEndSizeRelative() const { return _endSizeRelative; }
    void setEndSizeRelative(bool v) { _endSizeRelative = v; }
    bool getEndRadiusRelative() const { return _endRadiusRelative; }
    void setEndRadiusRelative(bool v) { _endRadiusRelative = v; }
    bool getDynamicRotation() const { return _dynamicRotation; }
    void setDynamicRotation(bool v) { _dynamicRotation = v; }
    bool getOrderSensitive() const { return _orderSensitive; }
    void setOrderSensitive(bool v) { _orderSensitive = v; }
    bool getStartColorVarUniform() const { return _startColorVarUniform; }
    void setStartColorVarUniform(bool v) { _startColorVarUniform = v; }
    bool getEndColorVarUniform() const { return _endColorVarUniform; }
    void setEndColorVarUniform(bool v) { _endColorVarUniform = v; }
    // "uniform obj colour" (+644): particle rgb lerps uniformColorStart -> uniformColorEnd over its life
    bool getUniformObjColor() const { return _uniformObjColor; }
    void setUniformObjColor(bool v) { _uniformObjColor = v; }
    // +612/+616/+620 (start rgb), +624 (alpha, written by ParticleGameObject, not read here), +628/+632/+636 (end rgb)
    void setUniformColorStart(float r, float g, float b) { _uniformColorStart[0] = r; _uniformColorStart[1] = g; _uniformColorStart[2] = b; }
    void setUniformColorEnd(float r, float g, float b) { _uniformColorEnd[0] = r; _uniformColorEnd[1] = g; _uniformColorEnd[2] = b; }
    void setUniformColorAlpha(float a) { _uniformColorAlpha = a; }

    const std::vector<GDParticle>& getParticles() const { return _particles; }
    const std::string& getPlistFile() const { return _plistFile; }

public:
    // GD's CCParticleSystem::initParticle and CCParticleSystemQuad::initTexCoordsWithRect, with GD's signatures
    void initParticle(GDParticle* particle);
    void initTexCoordsWithRect(const ax::Rect& pointRect);

private:
    GDParticleSystem(const GDParticleSystem&) = delete;
    GDParticleSystem& operator=(const GDParticleSystem&) = delete;

    void updateVisible();
    void calculateWorldSpace();
    void updateBlendFunc();
    void syncBlendFunc();
    void updateQuadWithParticle(const GDParticle& p, float x, float y);
    void updateTexCoords();
    bool allocMemory();

    // ---- CCParticleSystem state (IDA byte offsets in comments) ------------------------------------
    std::string _plistFile;                // +268
    float _elapsed = 0.0f;                 // +272
    ax::Vec2 _gravity{0.0f, 0.0f};         // +276
    float _speed = 0, _speedVar = 0;       // +284 +288
    float _tangentialAccel = 0, _tangentialAccelVar = 0;   // +292 +296
    float _radialAccel = 0, _radialAccelVar = 0;           // +300 +304
    bool  _rotationIsDir = false;          // +308
    float _startRadius = 0, _startRadiusVar = 0;           // +312 +316
    float _endRadius = 0, _endRadiusVar = 0;               // +320 +324
    float _rotatePerSecond = 0, _rotatePerSecondVar = 0;   // +328 +332 (degrees / second)
    std::vector<GDParticle> _particles;    // +336
    float _emitCounter = 0.0f;             // +340
    unsigned int _particleIdx = 0;         // +344
    bool  _transformSystemDirty = false;   // +356
    unsigned int _allocatedParticles = 0;  // +360
    bool  _isActive = true;                // +364
    unsigned int _particleCount = 0;       // +368
    float _duration = 0.0f;                // +372
    ax::Vec2 _sourcePosition{0.0f, 0.0f};  // +376
    ax::Vec2 _posVar{0.0f, 0.0f};          // +384
    float _life = 0, _lifeVar = 0;         // +392 +396
    float _angle = 0, _angleVar = 0;       // +400 +404
    float _fadeIn = 0, _fadeInVar = 0;     // +408 +412
    float _fadeOut = 0, _fadeOutVar = 0;   // +416 +420
    float _frictionP = 0, _frictionPVar = 0;   // +424 +428
    float _frictionS = 0, _frictionSVar = 0;   // +432 +436
    float _frictionR = 0, _frictionRVar = 0;   // +440 +444
    float _respawn = 0, _respawnVar = 0;       // +448 +452
    bool  _endSpinRelative = false;        // +456
    bool  _endSizeRelative = false;        // +457
    bool  _endRadiusRelative = false;      // +458
    bool  _dynamicRotation = false;        // +459
    bool  _orderSensitive = false;         // +460
    bool  _startColorVarUniform = false;   // +461
    bool  _endColorVarUniform = false;     // +462
    bool  _finished = false;               // +463
    bool  _updateScheduled = false;        // +464
    bool  _userVisible = true;             // +465
    float _startSize = 0, _startSizeVar = 0, _endSize = 0, _endSizeVar = 0;   // +468 +472 +476 +480
    ax::Color _startColor{0, 0, 0, 0};     // +484
    ax::Color _startColorVar{0, 0, 0, 0};  // +500
    ax::Color _endColor{0, 0, 0, 0};       // +516
    ax::Color _endColorVar{0, 0, 0, 0};    // +532
    float _startSpin = 0, _startSpinVar = 0, _endSpin = 0, _endSpinVar = 0;   // +548 +552 +556 +560
    float _emissionRate = 0.0f;            // +564
    unsigned int _totalParticles = 0;      // +568
    ax::Texture2D* _texture = nullptr;     // +572
    int   _blendSrc = 1, _blendDst = 771;  // +576 +580 (GL enums)
    bool  _opacityModifyRGB = false;       // +584
    int   _positionType = 0;               // +588
    bool  _autoRemoveOnFinish = false;     // +592
    bool  _removeOnFinishNoCleanup = false;// +593
    int   _emitterMode = 0;                // +596
    bool  _worldPosDirty = false;          // +600
    ax::Vec2 _worldPos{0.0f, 0.0f};        // +604
    float _uniformColorStart[3] = {0, 0, 0};   // +612
    float _uniformColorAlpha = 0.0f;       // +624
    float _uniformColorEnd[3] = {0, 0, 0}; // +628
    bool  _uniformObjColor = false;        // +644
    // saveDefaults / loadDefaults storage
    float _defStartSize = 0, _defStartSizeVar = 0;   // +648 +652
    float _defEndSize656 = 0, _defEndSize = 0;       // +656 +660
    float _defAngle = 0;                             // +664
    float _defSpeed = 0, _defSpeedVar = 0;           // +668 +672
    ax::Vec2 _defPosVar{0.0f, 0.0f};                 // +676

    // ---- CCParticleSystemQuad state -----------------------------------------------------------------
    std::vector<ax::V3F_T2F_C4B_Quad> _quads;   // +688
    ax::Rect _texRect;                          // +704 (points)
    bool _frameRotated = false;                 // engine compat only (UNCERTAIN 6), not a GD field
    int16_t _textureIndex = 0;                  // +724
    uint8_t _gdOpacity = 255;                   // +726

    ax::BlendFunc _blendFunc = ax::BlendFunc::ALPHA_PREMULTIPLIED;   // mirror of _blendSrc/_blendDst for axmol
    ax::QuadCommand _quadCommand;
    // the quads beyond one renderer batch (GD's own VBO has no limit; some levels have 25000-particle systems)
    std::vector<std::unique_ptr<ax::QuadCommand>> _extraQuadCommands;
    static constexpr unsigned int kQuadsPerCommand = 10000;   // QuadCommand's shared index array caps at 65536 indices = 10922 quads
    ax::rhi::UniformLocation _mvpMatrixLocation;
};

namespace GameToolbox
{
    // GameToolbox::particleFromString(string, existing, dontScheduleUpdate): a new system from the string, or the
    // string applied to `existing` (returned); an empty string leaves `existing` as it is
    GDParticleSystem* particleFromString(const std::string& s, GDParticleSystem* existing, bool dontScheduleUpdate);
}
