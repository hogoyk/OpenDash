#pragma once
#include "axmol/2d/Layer.h"
#include "axmol/math/Vec2.h"
#include "PlatformMacros.h"

class PlayerObject;
class GroundLayer;

namespace ax
{
	class Sprite;
	class Scene;
	class PointerEvent;
}

// GD MenuGameLayer (gd-ida-decomp.cpp:236798-237890): the main menu's background bot, a real PlayerObject that
// jumps by dice, is re-rolled off-screen, explodes when tapped; the BG and ground cycle colours every 5 s.
class MenuGameLayer : public ax::Layer {
public:
	PlayerObject* player = nullptr;      // +340 m_playerObject
	GroundLayer* groundLayer = nullptr;  // +348 m_groundLayer
	ax::Sprite* bgSprite = nullptr;      // +344 the tiled BG

	CREATE_FUNC(MenuGameLayer);
	bool init() override;

	void update(float dt) override;
	void tryJump(float dt);              // scheduled every 0.25 s
	void updateColor(float dt);          // scheduled every 5 s
	void resetPlayer();
	void destroyPlayer();
	bool onPointerDown(ax::PointerEvent* event);

private:
	static void bgColorFor(int idx, unsigned char* out);   // MenuGameLayer::getBGColor
	void updateColors();                 // tween state -> BG sprite + ground colours
	void menuPush();                     // PlayerObject::pushButton without the PlayLayer
	void menuRelease();                  // PlayerObject::releaseButton without the PlayLayer
	bool playerIsFlying() const;

	// CCTintTo on one node: linear per-channel lerp over `duration`, truncated to bytes
	struct Tint
	{
		unsigned char from[3] = {0, 102, 255};
		unsigned char to[3] = {0, 102, 255};
		unsigned char cur[3] = {0, 102, 255};
		float elapsed = 0.f;
		float duration = 4.f;
		void start(const unsigned char* target);
		void step(float dt);
	};
	Tint _bgTint, _bodyTint, _grassTint;

	float _time = 0.f;         // +320 m_time
	float _pendingDt = 0.f;
	float _minDt = 0.f;
	int _colorIdx = 0;         // +328 the next getBGColor index
	bool _destroyed = false;   // +324: set by destroyPlayer, never cleared (tryJump jumps twice as often)
	float _scrollX = 0.f;      // +332 the world scroll the BG / ground follow
	float _bgW = 0.f;          // +352 BG tile width (rect width * scale)
};
