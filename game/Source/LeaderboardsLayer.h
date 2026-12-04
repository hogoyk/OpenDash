#pragma once

#include <memory>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GJUserScore;
class LoadingCircle;
class MenuItemToggler;
class MenuItemSpriteExtra;
class ButtonSprite;
class TextArea;

namespace ax
{
	class Scene;
	class LayerColor;
}

// GD LeaderboardsLayer (2.209 init 0x3d7a30): Top 100 / Friends / Global / Creators tabs and the stat buttons (tab
// index = stat). The (type, stat) state is GameLevelManager's, read on open and written on every change.
class LeaderboardsLayer : public ax::Layer
{
public:
	// CreatorLayer::onLeaderboards (2.209 0x136020): init(type, stat) from the saved state
	static ax::Scene* scene();
	static LeaderboardsLayer* create(int type, int stat);

	bool init(int type, int stat);
	~LeaderboardsLayer() override;
	void onExit() override;

	// LeaderboardsLayer::loadLeaderboardFinished (2.209 0x3d9fd0): key "lb_<type>_<stat>"
	void loadLeaderboardFinished(const std::string& key, const std::vector<std::shared_ptr<GJUserScore>>& users);
	// LeaderboardsLayer::loadLeaderboardFailed (2.209 0x3da090)
	void loadLeaderboardFailed(const std::string& key);

private:
	void setupTabs();
	void selectLeaderboard(int type, int stat);
	void toggleTabButtons();
	void setupLevelBrowser(const std::vector<std::shared_ptr<GJUserScore>>* users);
	void onStat(int stat);
	void onInfo();
	void onBack();
	bool isCorrect(const std::string& key) const;
	std::string currentKey() const;

	int _type = 0;   // +0x1b8
	int _stat = 0;   // +0x1bc
	LoadingCircle* _loading = nullptr;
	TextArea* _text = nullptr;
	ax::LayerColor* _list = nullptr;
	std::vector<std::shared_ptr<GJUserScore>> _users;

	MenuItemToggler* _topTab = nullptr;        // type 1
	MenuItemToggler* _friendsTab = nullptr;    // type 4
	MenuItemToggler* _globalTab = nullptr;     // type 2
	MenuItemToggler* _creatorsTab = nullptr;   // type 3
	std::vector<std::pair<ButtonSprite*, MenuItemSpriteExtra*>> _statButtons;

	std::shared_ptr<bool> _alive = std::make_shared<bool>(true);
};
