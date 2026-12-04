#pragma once

#include <string>
#include <vector>

#include <cstdint>

#include "axmol/2d/Layer.h"
#include "axmol/base/Types.h"

namespace ax
{
	class Sprite;
}

// GD's GJGroundLayer (2.2091 0x386d00..): the floor (or, flipped, the ceiling) - a row of ground tiles, the optional
// grass row (ground ids 8+), the floor line and the two edge shadows. The layer's origin is the surface.
class GroundLayer : public ax::Layer
{
public:
	static GroundLayer* create(int groundID, int lineType = 1);   // 0x386d00
	bool init(int groundID, int lineType = 1);                    // 0x386d80

	// the colours of the level's ground channels (1001 / 1009, flash included) on the tiles; never scheduled, called by
	// the play layer when it resets the colours
	void update(float dt) override;
	void updateGroundColors(ax::Color32 body, ax::Color32 grass);   // updateGround01Color / 02Color
	void updateLine(ax::Color32 color, uint8_t opacity, bool additive);   // line colour/opacity/blend
	void setGroundX(float x);                                       // updateGroundPos
	float scrollGround(float dx, float flipValue);                  // wrapped x scroll, returns the new x
	// GJGroundLayer::scaleGround (0x3877c0): the layer at the camera zoom (y keeps its sign), the ground width and
	// tile count re-derived; returns the width gained (local units)
	float scaleGround(float s);

	ax::Sprite* _sprite = nullptr;   // the first ground tile (its texture is m_ground1Sprite's)
	ax::Node* _bodyNode = nullptr;   // the ground batch node (z 2): scrolls as a whole
	ax::Node* _grassNode = nullptr;  // the grass batch node (z 3), ground ids 8+ only
	ax::Sprite* _line = nullptr;     // m_lineSprite (z 5, tag 2)
	ax::BlendFunc _lineNormalBlend;  // the line's non-additive blend (updateLineBlend false)
	bool _lineAdditive = true;       // m_blendLine
	int _lineType = 1;               // m_lineType (1..3)
	std::vector<ax::Sprite*> m_groundTiles; // the body tiles, left to right
	std::vector<ax::Sprite*> m_grassTiles;  // the grass tiles
	float _groundWidth = 0.f;        // m_groundWidth = winW / scaleX + 10
	std::string _tileName, _grassName;
	ax::Sprite* _shadowRight = nullptr;   // the tag-1 shadow

private:
	void createLine(int lineType);                   // 0x3875e0
	void loadGroundSprites(int count, bool ground1);  // 0x387320
	void updateShadows();                            // 0x387a00

	float _textureWidth = 0.f;   // m_textureWidth: one ground tile's width
};
