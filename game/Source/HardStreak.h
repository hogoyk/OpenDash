#pragma once

#include <vector>
#include <axmol/2d/DrawNode.h>

// GD's wave trail node (HardStreak, gd-ida-decomp.cpp updateStroke / quadCornerOffset): committed points plus a live head, restroked
// every frame (two passes when not solid); segment ends extended by |offset.x| with GD's asinh/tanh-shaped correction at joints.
class HardStreak : public ax::DrawNode
{
public:
	static HardStreak* create();

	void addPoint(ax::Vec2 point);          // commit a vertex (PlayerObject::placeStreakPoint)
	void reset();                           // clear geometry + all committed points
	void stopStroke();                      // stop redrawing (also resets)
	void resumeStroke();                    // start redrawing every frame
	void clearBehindXPos(float x);          // drop points that scrolled off the LEFT edge
	void clearAboveXPos(float x);           // mirror (right edge; reverse gameplay only)

	void updateStroke(float dt);            // rebuild the quads (scheduled per frame)
	// HardStreak::createDuplicate (:389785): same blend/head/sizes/flags/opacity/colour/points, added to
	// the same parent at the same z and position, stroking - the caller fades it out (createFadeOutDartStreak)
	HardStreak* createDuplicate();
	void update(float dt) override { updateStroke(dt); }

	ax::Vec2 _currentPoint;                 // live head: the player's position this frame
	float _waveSize = 1.f;                  // m_vehicleSize (1.0 normal, 0.6 mini)
	float _pulseSize = 1.f;                 // music pulse; scales BOTH passes' widths
	bool _isSolid = false;                  // single opaque pass (GD: white primary colour)
	bool _isFlipped = false;                // reverse gameplay swaps segment ends
	bool _drawStreak = false;               // master gate (activateStreak/stopStroke)

	// GD's HardStreak is a CCDrawNode and fills each quad with CCDrawNode::drawPolygon(verts, 4, fill, 0, transparent).
	// When set, s_odDrawPolygon takes that call; unset, gdDrawPolygon is called directly.
	static bool (*s_odDrawPolygon)(ax::DrawNode* node, ax::Vec2* verts, unsigned int count, const ax::Color& fillColor,
								   float borderWidth, const ax::Color& borderColor);
	// GD's CCDrawNode::drawPolygon with no border: inset fill + a 1-unit opaque rim (see HardStreak.cpp)
	void gdDrawPolygon(const ax::Vec2* v, int count, const ax::Color& fill);

private:
	bool init() override;
	// Perpendicular half-width offset vector for the segment p0->p1 (zero when width < 1).
	ax::Vec2 quadCornerOffset(const ax::Vec2& p0, const ax::Vec2& p1, float width) const;
	std::vector<ax::Vec2> _points;          // committed vertices, world space

};
