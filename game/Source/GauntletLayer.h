#pragma once

#include <memory>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GJGameLevel;
class GauntletLevelButton;
class LoadingCircle;
class MenuItemSpriteExtra;
class TextArea;

namespace ax
{
	class Scene;
}

// GauntletLayer (2.209 init 0x2f8570): the 5 levels of one gauntlet on a zig-zag path. GD keeps "unlocked" on the saved level
// (GJGameLevel +0x2ca); here it is "gl_unlock_<levelID>" in the save. The reward chest is GauntletNode::onClaimReward.
class GauntletLayer : public ax::Layer
{
public:
	static ax::Scene* scene(int gauntletID);
	static GauntletLayer* create(int gauntletID);

	bool init(int gauntletID);
	~GauntletLayer() override;
	// getGJLevels21 "gauntlet=<id>" results (GameLevelManager::getGauntletLevels, key "gauntlet_<id>")
	void loadLevelsFinished(const std::vector<GJGameLevel*>& levels);
	void loadLevelsFailed();

private:
	void setupGauntlet(const std::vector<GJGameLevel*>& levels);
	// GauntletLayer::unlockActiveItem: the pending level's lock opens (reveal, flash, bounce, flag)
	void unlockActiveItem();
	void onLevel(GJGameLevel* level);
	void onBack();

	int _gauntletID = 0;
	LoadingCircle* _loading = nullptr;
	TextArea* _error = nullptr;
	std::vector<GJGameLevel*> _levels;            // GauntletLayer +0x1a0 (the 5 levels)
	MenuItemSpriteExtra* _pendingItem = nullptr;  // +0x1c8: the level waiting for its unlock animation
	std::vector<ax::Node*> _pendingNodes;         // +0x1d0: its info nodes, hidden until the unlock
	std::shared_ptr<bool> _alive = std::make_shared<bool>(true);
};
