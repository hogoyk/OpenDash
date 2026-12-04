#pragma once
#include <string_view>

#include "axmol/2d/DrawNode.h"
#include "axmol/2d/ActionTween.h"
#include "axmol/platform/PlatformMacros.h"
#include <vector>
#include "axmol/2d/Sprite.h"
#include "axmol/2d/ParticleSystem.h"

namespace ax 
{
	class Renderer;
	class Mat4;
	class Node;
}

// GD's CCCircleWave (2.2091 0x464d0..0x46c10): a disc or ring whose radius and opacity are tweened by the director's
// action manager, drawn additive; it removes itself when the tweens end. The DrawNode geometry is rebuilt in update().
class CircleWave : public ax::DrawNode, public ax::ActionTweenDelegate {
	friend class VisualCapture;   // tools/visual_compare.py state dumps
public:
	// GD create(startRadius, endRadius, duration, fadeIn, easeOut) plus what its callers set next: m_color (rgb of
	// `color`, its alpha becomes m_opacityMod), m_circleMode (outline unless `filled`) and m_lineWidth
	static CircleWave* create(float duration, ax::Color32 color, float startRadius, float endRadius, bool fadeIn, bool filled,
							  float lineWidth = 2.0f, bool easeOut = true);
	~CircleWave() override { AX_SAFE_RELEASE(_followedNode); }

	// followObject(target, false): the wave sits on the target every frame (updatePosition) and at every tween step
	void followNode(ax::Node* node);
	// updatePosition (0x46800); the capture calls it before dumping
	void syncFollow() { if (_followedNode) setPosition(_followedNode->getPosition()); }

	float _opacityMod = 1.f;   // m_opacityMod: scales the drawn opacity, m_opacity tweens unscaled

private:
	bool init(float startRadius, float endRadius, float duration, bool fadeIn, bool easeOut);
	void updateTweenAction(float value, std::string_view key) override;   // 0x46840
	// do NOT override DrawNode::draw(): the base one submits the geometry update() builds (CCCircleWave::draw 0x46ae0)
	void update(float dt) override;

	ax::Color32 _color{255, 255, 255, 255};   // m_color (rgb)
	float _radius = 0.f;                       // m_radius
	float _opacity = 255.f;                    // m_opacity, 0..255
	bool _filled = true;                       // m_circleMode 0 (filled) / 1 (outline)
	float _lineWidth = 2.f;                    // m_lineWidth: the outline's glLineWidth, framebuffer pixels
	ax::Node* _followedNode = nullptr;         // m_target
};
// GD's cocos2d::CCLightning (gd-ida-decomp.cpp:34051): a midpoint-displacement bolt from the node to `strike`
// (relative), fixed LCG seed, additive lines `width` FRAMEBUFFER pixels wide, Show -> FadeOut(duration) -> removed.
class Lightning : public ax::DrawNode {
public:
	static Lightning* create(ax::Vec2 strike, ax::Color32 color, float width, float duration, int displacement = 160);
	// CCLightning +0x17c m_opacity (2.2081 lightningFlash's last argument): the bolt's alpha before the fade
	void setLightningOpacity(float opacity) { _opacity = opacity; update(0.f); }
private:
	bool init(ax::Vec2 strike, ax::Color32 color, float width, float duration, int displacement);
	void update(float dt) override;
	std::vector<ax::Vec2> _verts;
	ax::Color32 _color;
	float _width = 2.f, _duration = 0.5f, _elapsed = 0.f;
	float _opacity = 1.f;
};

// GD ExplodeItemNode (2.2081 createSprites 0x3845b0): the death shatter. The icon is rendered into a texture and cut
// into countX x countY pieces that fly, spin, bounce off y = 90 and fade over the last 0.5 s of a 1.4 s life.
class ExplodeItemNode : public ax::Node {
public:
	static ExplodeItemNode* create(ax::Texture2D* tex, bool texFlippedY);
	void createSprites(int countX, int countY, float xVel, float xVar, float yVel, float yVar, float life,
					   float lifeVar, ax::Color startColor, ax::Color endColor, bool noParticles);
	void update(float dt) override;
private:
	struct Piece { ax::Sprite* spr; float vx, vy, life, fade, spin; ax::ParticleSystem* trail; };
	std::vector<Piece> _pieces;
	ax::Texture2D* _tex = nullptr;
	bool _texFlippedY = true;
	float _floorHeight = 90.f;   // m_floorHeight (init: 90)
	bool _noGravity = false;

};

// GD CCLightStrip (gd-ida-decomp.cpp:60504-60900): additive trapezoid growing along +y after `delay`: height 1 -> `height`, width
// startW -> endW over `duration` (EaseOut 2); bottom width startW + (w - startW) * 0.25, top width w, alpha = opacity / 255.
class LightStrip : public ax::DrawNode, public ax::ActionTweenDelegate {
public:
	static LightStrip* create(float startW, float endW, float height, float duration, float delay);
	void updateTweenAction(float value, std::string_view key) override;
	void update(float dt) override;
	ax::Color32 _color{255, 255, 255, 255};
	float _opacity = 255.f;
private:
	float _startW = 0.f, _endW = 0.f, _w = 0.f, _h = 1.f;
};

// GD CCLightFlash::playEffect (:60904-61010): `count` strips at `pos` spread over [rot - rotVar, rot + rotVar] (random remaining slot
// + random fraction), delay base + i*step +- delayVar; `fadeDelay` after the last strip, fadeAndRemove: Delay(r*0.2) + opacity tween 0.5 +- 0.1.
class LightFlash : public ax::Node {
public:
	static LightFlash* create();
	void playEffect(ax::Vec2 pos, ax::Color32 color, float startW, float startWVar, float endW, float endWVar,
					float height, float dur, float durVar, float delayStep, float delayBase, float delayVar,
					float rot, float rotVar, float op, float opVar, int count, float fadeDelay);
private:
	std::vector<LightStrip*> _strips;

};
