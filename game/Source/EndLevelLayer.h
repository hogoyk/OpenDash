#pragma once

#include <string_view>

#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Vector.h"
#include "axmol/base/KeyboardEvent.h"
#include "axmol/2d/Menu.h"

#include "DropDownLayer.h"

class PlayLayer;
class MenuItemSpriteExtra;
class TextArea;

// GD EndLevelLayer (2.2091 customSetup 0x203d90): the level-complete panel, a GJDropDownLayer (" ", 230) that PlayLayer::
// showEndLayer adds at z 1001 and shows with showLayer(false). m_mainLayer = _dropLayer.
class EndLevelLayer : public DropDownLayer {
private:
	PlayLayer* _playlayer = nullptr;   // +0x260 m_playLayer (cleared by onMenu / goEdit)
	bool _exiting = false;             // +0x26b m_exiting: Replay, Menu, Edit and Restart Checkpoint run once, one of them
	bool _hidden = false;              // m_hidden (onHideLayer)

	// the numbers customSetup reads off the PlayLayer
	int _jumps = 0;
	int _attempts = 0;
	int _time = 0;
	bool _platformer = false;          // PlayLayer +0x317e: the time is getPlayTimerMilli, the points (+0x864) follow it
	int _playMilli = 0;
	int _points = 0;
	bool _practice = false;            // PlayLayer +0x32e0
	bool _editorLevel = false;         // level +0x4c4 == 2
	int _levelType = 0;                // level +0x4c4

	bool _isUser = false;              // +0x268 m_notLocal: levelType != 1 -> user coins
	bool _coinsVerified = false;       // +0x269
	bool _animateCoins = false;        // m_animateCoins
	bool _endEffectPlayed = false;     // m_endEffectPlayed
	ax::Node* _mainLayer = nullptr;    // m_mainLayer (= _dropLayer)
	ax::Menu* _sideMenu = nullptr;     // +0x270 m_sideMenu
	ax::Vector<ax::Sprite*> _coinsToAnimate;   // m_coinsToAnimate: coins picked up this run (added by playCoinEffect)
	ax::Vec2 _starsPos, _orbsPos, _diamondsPos;
	int _orbs = 0;
	int _stars = 0;                    // m_stars: the level's stars, only on its first star completion
	int _moons = 0;
	int _diamonds = 0;
	bool _secretKey = false;
	bool _moonLevel = false;           // levelLength 5 (platformer) -> moons instead of stars

	void customSetup() override;
	void setupCoins();
	std::string getCoinString();       // 0x205c80
	void playStarEffect(float delay);
	void playCoinEffect(float delay);
	void playCurrencyEffect(float delay);
	void playDiamondEffect(float delay);
	void coinEnterFinished(ax::Vec2 pos);
	void rewardEnterFinished(ax::Vec2 pos, ax::Color32 circleColor);   // star / currency / diamondEnterFinished
	void playEndEffect();
	void onReplay();              // 0x2061b0
	void onMenu();                // 0x2063c0
	void onEdit();                // 0x206540
	void goEdit();                // 0x206640
	void onHideLayer();           // 0x206710
	void onRestartCheckpoint();   // 0x206800
	void onLevelLeaderboard();    // 0x2059c0
	void onDeathTracker();        // 0x205c40
	void keyDown(ax::EventKeyboard::KeyCode key);   // 0x2080c0
public:
	static EndLevelLayer* create(PlayLayer* pl);
	// EndLevelLayer::getEndText (0x208110): one of the end screen's random lines; "Do Not..." (gv 0095) picks from the long list
	static std::string_view getEndText();
	// EndLevelLayer::showLayer (0x205fe0)
	void showLayer(bool instant);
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
