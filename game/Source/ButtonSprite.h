#pragma once

#include <string>
#include <string_view>

#include "axmol/2d/Sprite.h"
#include "axmol/math/Vec2.h"
#include "axmol/base/Types.h"

namespace ax
{
	class Label;

	namespace ui
	{
		class Scale9Sprite;
	}
}

// GD ButtonSprite (CCSprite subclass, 0x2c8 bytes in 2.2091). Field names follow the GeometryDash.bro layout.
class ButtonSprite : public ax::Sprite
{
	int m_mode = 0;                         // 0x258: 1 = text button, 0 = sprite button
	float m_width = 0.f;                    // 0x25c
	float m_minWidth = 0.f;                 // 0x260
	float m_scale = 0.f;                    // 0x264
	float m_height = 0.f;                   // 0x268
	float m_labelScaleMult = 1.f;           // 0x26c: setString multiplies the final label scale by it
	bool m_absolute = false;                // 0x270
	ax::Label* m_label = nullptr;           // 0x278
	Sprite* m_subSprite = nullptr;          // 0x280: top sprite of a sprite button
	Sprite* m_subBGSprite = nullptr;        // 0x288: plain background sprite (noScaleSpriteForBG)
	ax::ui::Scale9Sprite* m_BGSprite = nullptr; // 0x290
	ax::Vec2 m_textOffset{0.f, 0.f};        // 0x298: label offset from the centre
	ax::Vec2 m_spritePosition{0.f, 0.f};    // 0x2a0: top sprite offset from the centre
	std::string m_caption;                  // 0x2a8

public:
	// Text button (GD create 0x42be0): width = label width cap, minWidth = minimum button width,
	// scale = label scale cap, absoluteWidth = lock the width, height 0 = from the label.
	static ButtonSprite* create(std::string_view caption,
		int width, int minWidth, float scale, bool absoluteWidth,
		std::string_view font, std::string_view texture, float height
	);

	// Sprite button (GD create 0x428a0): width / height cap the top sprite, dontUseScale9 picks a plain Sprite
	// background over the Scale9Sprite one. GD ignores minWidth and absolute here (the width is always the given one).
	static ButtonSprite* create(Sprite* iconSprite,
		int width, int minWidth, float height, float scale,
		bool absoluteWidth, std::string_view texture, bool dontUseScale9
	);

	static ButtonSprite* create(std::string_view caption, int width, float minWidth, float scale);
	static ButtonSprite* create(std::string_view caption);

	bool initWithText(std::string_view caption,
		int width, int minWidth, float scale, bool absoluteWidth,
		std::string_view font, std::string_view texture, float height
	);

	bool initWithSprite(Sprite* iconSprite,
		int width, int minWidth, float height, float scale,
		bool absoluteWidth, std::string_view texture, bool dontUseScale9
	);

	void updateBGImage(std::string_view file);
	// Fields GD callers write directly after init (TabbedPopupLayer tabs: +0x26c = 1.15, +0x298.x = 0.3); they take
	// effect on the next setString / updateBGImage.
	void setLabelScaleMult(float mult) { m_labelScaleMult = mult; }
	void setTextOffsetX(float x) { m_textOffset.x = x; }
	// GD updateSpriteOffset (+0x2a0); call updateSpriteBGSize afterwards
	void setSpriteOffset(ax::Vec2 offset) { m_spritePosition = offset; }
	// GD +0x280: the top sprite of a sprite button (null for a text button)
	Sprite* getTopSprite() const { return m_subSprite; }
	ax::Label* getLabel() const { return m_label; }
	// the background alone (+0x288 sprite, else +0x290 scale9) ->setColor: EditorUI::updateCreateMenu / 0x1adb90
	void setBackgroundColor(ax::Color32 c);
	void setString(std::string_view str);
	void setColor(ax::Color32 color);
	void updateSpriteBGSize();

};
