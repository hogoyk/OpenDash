#pragma once
#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"
#include "axmol/math/Vec2.h"
#include "DialogLayer.h"

namespace ax
{
	class Sprite;
	class Node;
	class Scene;
}

// GD 2.2091 LevelAreaLayer: the Tower's outside.
class LevelAreaLayer : public ax::Layer, public DialogDelegate
{
public:
	// 0x3dd570
	static ax::Scene* scene();
	static LevelAreaLayer* create();
	bool init() override;
	void onExit() override;

	// 0x3deb90. fireType 2 = Fire_02 frames; colorType 1 = blue set; nodes gets fire, back fire, shine, front shine
	static void addTorch(ax::Node* parent, ax::Vec2 position, int fireType, float scale, int zOrder, bool noTorch,
						 int colorType, ax::Vector<ax::Node*>* nodes);

	void dialogClosed(DialogLayer* dialog) override;

private:
	void showDialog();         // 0x3de580
	void onClickDoor();        // 0x3de8c0
	void fadeInsideTower();    // 0x3dea30
	void onEnterTower();       // 0x3dead0
	void addGodRay(float startOpacity, float midOpacity, float endOpacity, float fadeDuration, float scaleY,
				   ax::Vec2 position);   // 0x3df240
	void onBack();             // 0x3df5f0
	void keyBackClicked() override;

	ax::Sprite* _towerSprite = nullptr;      // +0x1a0
	ax::Vector<ax::Node*> _godRays;          // +0x1a8
	bool _enteringTower = false;             // +0x1b0
	bool _exiting = false;                   // onExit unloads TowerSheet
	bool _keypadEnabled = true;
};
