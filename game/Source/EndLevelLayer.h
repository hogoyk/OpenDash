#pragma once

#include <string_view>

#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Vector.h"

class DropDownLayer;
class PlayLayer;


class EndLevelLayer : public ax::Layer {
private:
	DropDownLayer* _statsLayer = nullptr;
	PlayLayer* _playlayer = nullptr;
	bool _exiting = false;   // m_exiting: Replay, Menu and Restart Checkpoint each run once, and only one of them

	int _jumps = 0;
	int _attempts = 0;
	int _time = 0;
	// platformer (PlayLayer +10734): the time is getPlayTimerMilli, and the points (+1516) follow it
	bool _platformer = false;
	int _playMilli = 0;
	int _points = 0;
	int _stars = 0;            // +528 m_stars: the level's stars, only on its first star completion
	bool _testmode = false;

	// GD EndLevelLayer (gd-ida-decomp.cpp:367898) reward display; m_mainLayer (+464) = DropDownLayer's _dropLayer
	ax::Node* _mainLayer = nullptr;
	bool _isUser = false;          // +484 m_notLocal: levelType != 1 -> user coins
	bool _coinsVerified = false;   // +485
	bool _animateCoins = false;    // +488
	bool _endEffectPlayed = false; // +489
	ax::Vector<ax::Sprite*> _coinsToAnimate;   // +496 coins picked up this run (added by playCoinEffect)
	ax::Vec2 _starsPos, _orbsPos, _diamondsPos;   // +500 / +508 / +516
	int _orbs = 0;                 // +524
	int _moons = 0;                // +532
	int _diamonds = 0;             // +536
	bool _secretKey = false;       // +540
	bool _moonLevel = false;       // levelLength 5 (platformer) -> moons instead of stars
	void setupCoins();
	void showRewards(bool instant);   // the effect half of EndLevelLayer::showLayer (:368536)
	void playStarEffect(float delay);
	void playCoinEffect(float delay);
	void playCurrencyEffect(float delay);
	void playDiamondEffect(float delay);
	void coinEnterFinished(ax::Vec2 pos);
	void rewardEnterFinished(ax::Vec2 pos, ax::Color32 circleColor);   // star / currency / diamondEnterFinished
	void playEndEffect();
	void onReplay();              // EndLevelLayer::onReplay (2.2091 0x2061b0)
	void onMenu();                // onMenu (0x2063c0)
	void onRestartCheckpoint();   // onRestartCheckpoint (0x206800)
public:
	static EndLevelLayer* create(PlayLayer* pl);
	// EndLevelLayer::getEndText (0x208110): one of the end screen's random lines; "Do Not..." (gv 0095) picks from the long list
	static std::string_view getEndText();

	bool init(PlayLayer* pl);
};
// GD RetryLevelLayer (Android 2.2091 create 0x918758): shown on death with Auto-Retry (gv 0026) off outside practice -
// a GJDropDownLayer with the level name, progress, "Attempt N", jumps, time and Replay / Menu.
class RetryLevelLayer : public ax::Layer
{
public:
	static RetryLevelLayer* create(PlayLayer* pl);
	bool init(PlayLayer* pl);
	void showLayer(bool instant);
	void onReplay();
	void onMenu();

private:
	PlayLayer* _playLayer = nullptr;
	DropDownLayer* _drop = nullptr;
	ax::Node* _mainLayer = nullptr;
	bool _exiting = false;   // +0x270 (keyBackClicked: once)
};
