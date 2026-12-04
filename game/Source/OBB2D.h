#pragma once
// GD's OBB2D (2.2081 PC create 0x6d8b0), tested after the AABB passed. Arithmetic: float corners,
// axis = edge * float(1 / |edge|^2), projection origin in a double. Implemented in PlayLayer.cpp.
#include "axmol/scene/Node.h"
#include <array>

class OBB2D : public ax::Node
{
public:
	static OBB2D* create(ax::Vec2 center, float width, float height, float rotationAngle);
	bool init(ax::Vec2 center, float width, float height, float rotationAngle);
	// the corners of a width x height box about center turned by rotationAngle (radians), then the axes and the corners'
	// order
	void calculateWithCenter(ax::Vec2 center, float width, float height, float rotationAngle);
	void computeAxes();
	void orderCorners();
	ax::Rect getBoundingRect();
	bool overlaps1Way(OBB2D* other);
	bool overlaps(OBB2D* other) { return overlaps1Way(other) && other->overlaps1Way(this); }

	std::array<ax::Vec2, 4> m_corners;
	std::array<ax::Vec2, 4> m_positions;   // orderCorners: the two highest (left first), then the two lowest (right first)
	std::array<ax::Vec2, 4> m_edges;       // [0] / [1]: the axes (edges 1-0 and 3-0 over their squared lengths)
	std::array<double, 2> m_projections;   // corner 0 projected on each axis
	ax::Vec2 m_center;

};
