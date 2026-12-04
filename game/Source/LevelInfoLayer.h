#pragma once
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"
#include "GameLevelManager.h"

class LoadingCircle;
class MenuItemSpriteExtra;
class GJGameLevel;
class CustomSongWidget;

namespace ax
{
	class Scene;
	class Label;
	class Sprite;
	class Menu;
}

// GD LevelInfoLayer (init gd-ida-decomp.cpp:248859-249931, setupLevelInfo :248597, updateLabelValues
// :248076, setupProgressBars :246915, onPlay :247297): the page of one online level.
class LevelInfoLayer : public ax::Layer, public GameLevelManager::LevelDownloadDelegate
{
public:
	static LevelInfoLayer* create(GJGameLevel* level);
	static ax::Scene* scene(GJGameLevel* level);
	bool init(GJGameLevel* level);
	~LevelInfoLayer() override;
	void onEnter() override;
	void onExit() override;

	void levelDownloadFinished(GJGameLevel* level) override;
	void levelDownloadFailed(int response) override;

	// GameToolbox::pointsToString: thousands separated with ","
	static std::string pointsToString(int value);

private:
	void setupLevelInfo();
	void updateLabelValues();
	void setupProgressBars();
	bool shouldDownloadLevel() const;
	void onEnterTransitionDidFinish() override;
	void downloadLevel();
	void onPlay();
	void playLevel();
	void showSongWarning();
	void onBack();
	void tryCloneLevel();
	void confirmClone();
	void clearPlayCircles();

	GJGameLevel* _level = nullptr;
	LoadingCircle* _loading = nullptr;
	ax::Menu* _playMenu = nullptr;
	MenuItemSpriteExtra* _playBtn = nullptr;
	CustomSongWidget* _songWidget = nullptr;
	MenuItemSpriteExtra* _likeBtn = nullptr;
	std::vector<ax::Node*> _playCircles;
	int _cloneAttempts = 0;
	MenuItemSpriteExtra* _cloneBtn = nullptr;   // GD m_cloneBtn (2.2091 +0x260): shown only for a copyable level
	void updateCloneBtn();
	bool _isPlaying = false;
	bool _silentRefresh = false;   // a background re-download of an old saved copy (its 2.2 timestamp was never parsed)
	bool _songWarningAccepted = false;    // level +688
	bool _highObjectsAccepted = false;    // level +776

	ax::Vec2 _diffPos;                    // +456
	ax::Sprite* _diffFace = nullptr;
	ax::Sprite* _featureCoin = nullptr;
	ax::Sprite* _starIcon = nullptr;
	ax::Label* _starLabel = nullptr;
	float _starLabelY = 0.f;              // +464
	ax::Label* _lengthLabel = nullptr;    // [96]
	ax::Label* _downloadsLabel = nullptr; // [98]
	ax::Label* _likesLabel = nullptr;     // [99]
	ax::Label* _orbsLabel = nullptr;      // [100]
	ax::Sprite* _likesIcon = nullptr;     // [104]
	ax::Sprite* _orbIcon = nullptr;       // [105]
	std::vector<ax::Node*> _coins;        // [91]
};
