#pragma once

// GD 2.2091 LevelAreaInnerLayer: inside the Tower (levels 5001-5004, vault door).

#include "axmol/2d/Layer.h"
#include "DialogLayer.h"

namespace ax
{
	class Scene;
	class Node;
}
class MenuItemSpriteExtra;

class LevelAreaInnerLayer : public ax::Layer, public DialogDelegate
{
public:
	static ax::Scene* scene(bool returning);   // 0x3df700
	static LevelAreaInnerLayer* create(bool returning);
	bool init(bool returning);                 // 0x3df810
	void onExit() override;
	void dialogClosed(DialogLayer* dialog) override;

private:
	void onNextFloor(ax::Node* sender);    // 0x3e0800
	void showFloor1CompleteDialog();       // 0x3e0900
	void onInfo(ax::Node* sender);         // 0x3e0f60
	void tryResumeTowerMusic();            // 0x3e1450
	void onDoor(ax::Node* sender);         // 0x3e14f0
	void playStep1();                      // 0x3e16c0
	void onOnlineVault(ax::Node* sender);  // 0x3e1800
	void onBack(ax::Node* sender);         // 0x3e19e0
	void keyBackClicked();                 // 0x3e1a90

	MenuItemSpriteExtra* _nextFloorButton = nullptr;   // +0x1a0
	bool _enteringLevel = false;                       // +0x1a8
	int _levelID = 0;
	bool _exiting = false;                             // onExit unloads TowerSheet
	bool _keypadEnabled = true;
};
