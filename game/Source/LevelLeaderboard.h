#pragma once

#include <memory>
#include <string>
#include <vector>

#include "PopupLayer.h"

class GJGameLevel;
class LoadingCircle;
class MenuItemSpriteExtra;
class TextArea;

namespace ax
{
	class LayerColor;
}

// One getGJLevelScores211 row (leaderboardscore keys 1,2,3,6,9,10,11,13,14,15,16,42)
struct LevelScore
{
	std::string userName;
	int playerID = 0, percent = 0, rank = 0, icon = 0, color1 = 0, color2 = 0, coins = 0, iconType = 0, special = 0, accountID = 0;
	std::string age;
};

// GD LevelLeaderboard (init gd-ida-decomp.cpp:558382): friends / top / weekly (+ local for platformer) tabs over a
// 340 x 220 score list; logged out = the "Create an account" text and no request.
class LevelLeaderboard : public PopupLayer
{
public:
	static LevelLeaderboard* create(GJGameLevel* level, int type, int mode);
	void show(Transitions = kScaleUp) override;
	void close() override;
	~LevelLeaderboard() override;

private:
	bool initLayer(GJGameLevel* level, int type, int mode);
	void loadScores(bool force);
	void setupLeaderboard(const std::vector<LevelScore>* scores);
	void loadFinished(const std::string& key, const std::vector<LevelScore>& scores);
	void loadFailed(const std::string& key);
	void reloadLeaderboard(int type, int mode);
	std::string key() const;

	GJGameLevel* _level = nullptr;
	int _type = 1, _mode = 0;
	bool _platformer = false;
	ax::LayerColor* _list = nullptr;
	LoadingCircle* _loading = nullptr;
	TextArea* _error = nullptr;
	MenuItemSpriteExtra* _updateBtn = nullptr;
	std::shared_ptr<bool> _alive;
};
