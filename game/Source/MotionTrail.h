#pragma once

#include "axmol/2d/MotionStreak.h"

namespace ax
{
	class Texture2D;
	struct Color32;
}

// GD's CCMotionStreak (libcocos2d 2.2091), on top of axmol's MotionStreak: GD's point capacity, the stored-point
// origin, m_maxSeg, the stroke switch, m_dontOpacityFade and the repeat mode
class MotionTrail : public ax::MotionStreak
{
public:
	// CCMotionStreak::create (0x5ec40 path, 0x5eb90 texture)
	static MotionTrail* create(float fade, float minSeg, float stroke, const ax::Color32& color, std::string_view path);
	static MotionTrail* create(float fade, float minSeg, float stroke, const ax::Color32& color, ax::Texture2D* texture);

	// CCMotionStreak::initWithFade (0x5eef0 / 0x5f0e0)
	bool initWithFade(float fade, float minSeg, float stroke, const ax::Color32& color, ax::Texture2D* texture);
	bool initWithFade(float fade, float minSeg, float stroke, const ax::Color32& color, std::string_view path);

	void update(float dt) override;   // CCMotionStreak::update (0x5f270)
	void reset();                     // CCMotionStreak::reset (0x5f150): no points, repeat scroll back to 0

	void resumeStroke() { _appendNewPoints = true; }   // 0x5f160
	void stopStroke() { _appendNewPoints = false; }    // 0x5f1f0
	// CCMotionStreak::updateFade (0x5fa50)
	void updateFade(float fade) { _fadeDelta = 1.f / fade; }
	// CCMotionStreak::enableRepeatMode (0x5ee40): the texture repeats along the streak and scrolls as points die
	void enableRepeatMode(float speed);

	bool _appendNewPoints = true;   // the stroke flag stopStroke / resumeStroke write
	float _maxSeg = 0.f;            // m_fMaxSeg: a head further than this from the last point restarts the streak (0 = off)
	bool _dontOpacityFade = false;  // m_dontOpacityFade (+0x1d4): every point stays at alpha 255
	bool _repeatMode = false;
	float _repeatSpeed = 0.f;
	float _repeatTime = 0.f;

private:
	// the point the stored points and vertices are relative to; the node sits there
	ax::Vec2 _origin{0.f, 0.f};
	void placeNode(const ax::Vec2& p);
};
