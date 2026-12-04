#pragma once
#include "axmol/2d/Layer.h"

namespace ax
{
	class Scene;
	class Sprite;
	class SpriteFrameCache;
	class TextureCache;
}

// GD LoadingLayer: the boot screen that loads the sheets, fonts and selected icons behind a progress slider
class LoadingLayer : public ax::Layer {
private:
	// The selected icon of every type (GameManager::loadIcon); every other icon sheet is loaded on
	// demand by SimplePlayer / PlayerObject / GJRobotSprite, as GD does.
	void loadIcons();
	static constexpr int kBootIconSheets = 9;   // IconType 0..8
	ax::Sprite* _sliderBar = nullptr;           // m_sliderBar
	float _sliderGrooveXPos = 0.f;              // m_sliderGrooveXPos: the bar's full width
	float _sliderGrooveHeight = 0.f;            // m_sliderGrooveHeight
public:
	const char* getSplash();                    // GD getLoadingString
	static ax::Scene* scene();
	static LoadingLayer* create();
	bool init();
	void loadAssets();
	void assetLoaded(ax::Object*);
	void updateProgress(int progress);          // percent, 0..100

	float m_nAssetsLoaded = 0;
	float m_nTotalAssets = 0;

	ax::SpriteFrameCache* _sprFrameCache = nullptr;
	ax::TextureCache* _textureCache = nullptr;
};
