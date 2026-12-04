#pragma once

#include "axmol/2d/Sprite.h"
#include "axmol/base/Types.h"

#include "GameToolbox/enums.h"
#include "GJRobotSprite.h"

// GD's SimplePlayer (UI icon; IDA init :333583), a zero-size node. Tree (z): m_firstLayer (1) -> { glow (-3), m_birdDome (-2),
// m_secondLayer (-1), m_detailSprite (+1) }; m_robotSprite / m_spiderSprite (0) on the SimplePlayer.
class SimplePlayer : public ax::Sprite {
public:
	static SimplePlayer* create(int id);
	bool init(int id);

	// 0 cube .. 8 jetpack; id <= 0 -> 1, id > countForType -> max. Loads the sheet on demand.
	void updatePlayerFrame(int id, IconType type);
	void setFrames(const char* firstFrame, const char* secondFrame, const char* domeFrame, const char* glowFrame,
				   const char* extraFrame);

	// Colours (ccColor3B semantics: the parts keep their opacity)
	void setColors(ax::Color32 color1, ax::Color32 color2);
	void setColor(const ax::Color32& color) override;   // first layer
	void setSecondColor(ax::Color32 color);
	void updateColors();
	void enableCustomGlowColor(ax::Color32 color);
	void disableCustomGlowColor();
	// PC 2.2081: idx >= 0 -> enableCustomGlowColor(colorForIdx(idx)), else disableCustomGlowColor()
	void tryEnableCustomGlowColor(int colorIdx);
	// GD's inline bodies (bindings): custom glow colour + m_hasGlowOutline on (resp. both off), then updateColors
	void setGlowOutline(ax::Color32 color);
	void disableGlowOutline();

	void setOpacity(uint8_t opacity) override;
	void hideSecondary();
	void hideAll();

	ax::Sprite* m_firstLayer = nullptr;
	ax::Sprite* m_secondLayer = nullptr;
	ax::Sprite* m_birdDome = nullptr;
	ax::Sprite* m_outlineSprite = nullptr;
	ax::Sprite* m_detailSprite = nullptr;
	GJRobotSprite* m_robotSprite = nullptr;
	GJRobotSprite* m_spiderSprite = nullptr;   // GD GJSpiderSprite = GJRobotSprite(Kind::Spider) here
	bool m_hasGlowOutline = false;
	bool m_hasCustomGlowColor = false;
	ax::Color32 m_glowColor{255, 255, 255, 255};

	// --- older API (kept for callers not yet ported) ---
	ax::Sprite*& m_pMainSprite = m_firstLayer;
	ax::Sprite*& m_pDomeSprite = m_birdDome;
	void updateGamemode(int iconID, IconType mode) { updatePlayerFrame(iconID, mode); }
	void setMainColor(ax::Color32 col) { setColor(col); }
	void setSecondaryColor(ax::Color32 col) { setSecondColor(col); }
	void setGlow(bool glow) { m_hasGlowOutline = glow; updateColors(); }
	void setGlowColor(ax::Color32 col) { enableCustomGlowColor(col); updateColors(); }

private:
	void createRobotSprite(int id);
	void createSpiderSprite(int id);
	int _robotID = 0, _spiderID = 0;

};
