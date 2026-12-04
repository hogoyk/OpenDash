// Keyframe animations (objects 3032, played by trigger 3033; GJEffectManager::createKeyframeCommand IDA :489789).
// Every tick the elapsed time picks the segment; the values become a move, rotation and scale of the target group.
#pragma once

#include <vector>

namespace gdkf {

// tk::spline as compiled into GD (set_points IDA :728675): only what setupSpline uses, cspline with zero
// second-derivative boundaries.
struct TkSpline {
    std::vector<double> x, y, b, c, d;
    double c0 = 0.0;
    bool valid = false;
    void setPoints(std::vector<double> const& xs, std::vector<double> const& ys);
    double operator()(double t) const;
};

// One keyframe object, as extracted (KeyframeGameObject + EffectGameObject fields).
struct KfKey {
    float x = 0.f, y = 0.f;                 // position
    double scaleX = 1.0, scaleY = 1.0;      // getScaleX/Y
    double rotX = 0.0, rotY = 0.0;          // getRotationX/Y
    float duration = 0.f;                   // m_duration (property 10)
    int easing = 0;                         // m_easingType (30)
    float easingRate = 2.f;                 // m_easingRate (85)
    bool referenceOnly = false;             // 375
    bool closeLoop = false;                 // 376
    bool proximity = false;                 // 377
    bool curve = false;                     // 378
    int timeMode = 0;                       // 379
    int spawnGroup = 0;                     // m_centerGroupID (71): spawned as this keyframe is reached
    float spawnDelay = 0.f;                 // 557 (or 63)
    int direction = 0;                      // 536: 1 = counter-clockwise, 2 = clockwise
    int revolutions = 0;                    // 537
    int targetGroup = 0;                    // m_targetGroupID (51): the target when the trigger has none
    float lineOpacity = 1.f;                // (+0x538 / 255) * m_lineOpacity (524): KeyframeObject +0x1b8, the editor's lines
    int uid = 0;
};

// One keyframe animation (a keyframe group, m_keyframeGroups[id] in the game's order).
struct KfAnim {
    int keyGroup = 0;
    std::vector<KfKey> keys;
};

// One entry of GroupCommandObject2::m_keyframes (KeyframeObject, 336 bytes in the game).
struct KfObj {
    double duration = 0.0;       // +0
    int easing = 0;              // +8
    float easingRate = 2.f;      // +12
    bool refOnly = false;        // +16
    int spawnGroup = 0;          // +20
    float spawnDelay = 0.f;      // +24
    bool proximity = false;      // +28
    bool curve = false;          // +30
    TkSpline splX, splY;         // +32, +144 (only on the first keyframe of a curved run)
    double splineTotal = 0.0;    // +256
    double segTotal = 0.0;       // +264 (a run of reference-only keyframes eased as one)
    int timeMode = 0;            // +272
    float dx = 0.f, dy = 0.f;    // +280 position delta from the previous keyframe
    float ax = 0.f, ay = 0.f;    // +288 absolute (modded) position
    double scaleX = 0.0, scaleY = 0.0;   // +296/+304 scale ratio delta from the previous keyframe
    double rot = 0.0;            // +312 rotation delta from the previous keyframe
    float lineOpacity = 1.f;     // 2.2091 +0x1b8 (LevelEditorLayer::updateDebugDraw)
};

// A built command: what one (animation, trigger mods) pair plays.
struct KfCommand {
    std::vector<KfObj> keys;
    double total = 0.0;          // +24: the command ends once its elapsed time reaches this
    bool valid = false;
    // Final offsets (the command's pose once it has run out), used by the "finished" fast paths.
    float endDx = 0.f, endDy = 0.f;
    double endRot = 0.0, endScaleX = 1.0, endScaleY = 1.0;
    bool anyRot = false, anyScale = false, anyMove = false;
};

// createKeyframeCommand for one animation and one trigger's mods.
KfCommand buildKfCommand(KfAnim const& anim, float posXMod, float posYMod, float rotMod,
                         float scaleXMod, float scaleYMod, float timeMod);

// Where the command stands after `elapsed` seconds: the accumulated position, rotation and
// scale, and how many keyframes have been passed (their spawn groups have fired).
struct KfPose {
    float dx = 0.f, dy = 0.f;
    double rot = 0.0, scaleX = 1.0, scaleY = 1.0;
};
KfPose evalKfCommand(KfCommand const& cmd, double elapsed);
// The position on the keyframe timeline after `elapsed` seconds (stage 1 of evalKfCommand); a key's spawn is due
// when this passes the key.
double kfTimelinePos(KfCommand const& cmd, double elapsed);

}  // namespace gdkf
