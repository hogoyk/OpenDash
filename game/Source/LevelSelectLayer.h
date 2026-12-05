#pragma once

#include <vector>

#include "axmol/2d/Layer.h"
#include "axmol/base/KeyboardEvent.h"
#include "BoomScrollLayer.h"

class GroundLayer;
class GJGameLevel;
namespace ax
{
	class Sprite;
	class Scene;
}

// GD LevelSelectLayer (gd-ida-decomp.cpp:337369; PC init 0x3183f0): a looped BoomScrollLayer of three LevelPages
// over 24 objects; scrolling lerps the background / ground colours between pages.
class LevelSelectLayer : public ax::Layer, public BoomScrollLayerDelegate, public DynamicScrollDelegate
{
public:
	static ax::Scene* scene(int page);
	static LevelSelectLayer* create(int page);
	int currentPage() const;   // the page shown, 0..23
	bool init(int page);
	~LevelSelectLayer() override;

	void onDownload();
	void onNext();
	void onPrev();
	void onBack();
	void onInfo();
	void onPlay();
	void keyDown(ax::KeyboardEvent::KeyCode key);

	ax::Color32 colorForPage(int page);
	ax::Color32 getColorValue(int page1, int page2, float progress);

	// BoomScrollLayerDelegate / DynamicScrollDelegate
	void scrollLayerMoved(ax::Vec2 position) override;
	void updatePageWithObject(ax::Node* page, GJGameLevel* object) override;

	float _width = 0.f;                          // +324
	ax::Sprite* _backgroundSprite = nullptr;     // +328
	GroundLayer* _groundLayer = nullptr;         // +332
	BoomScrollLayer* _scrollLayer = nullptr;     // +336
	int _scrolls = 0;                            // +344
	bool _masterDetectiveUnlocked = false;       // +348 (achievement geometry.ach.secret04)

private:
	std::vector<GJGameLevel*> _extraLevels;      // the Tower / Coming Soon objects this layer owns
	bool _leaving = false;
};
