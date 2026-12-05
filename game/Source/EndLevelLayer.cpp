#include "GameToolbox/audio.h"
#include "EndLevelLayer.h"
#include "PlayLayer.h"
#include "DropDownLayer.h"
#include "MenuItemSpriteExtra.h"
#include "UILayer.h"
#include "CircleWave.h"
#include "CurrencyRewardLayer.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "DeathTrackerPopup.h"
#include "LevelLeaderboard.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "GDMenu.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/base/Director.h"
#include "axmol/audio/AudioEngine.h"

#include <array>
#include <functional>
#include <fmt/format.h>
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/rand.h"
#include "GameToolbox/keyboard.h"

#include "GJGameLevel.h"

// EndLevelLayer::getEndText (2.2091 0x208110): rand() % 100 into the long list with "Do Not..." (gv 0095) on, rand() % 18
// into the short one; entry 0 is the switch's default. (Entry 51 of the long list is the practice message's string
// literal, which the exe shares.)
std::string_view EndLevelLayer::getEndText()
{
	static const char* const kDoNot[100] = {
		"DROP THE BEAT", "Took you long enough...", "Teach me oh great one", "Haxxor?", "Tripple spikes?",
		"RubRubRubRubRubRub", "SO FAST", "Hmmmmmmmmmmm", "Ship part was cool", "Timing could be better",
		"I cant hear the music.", "Pump. It. Up.", "I am Batman", "Take a break.", "AFK", "he protec", "Kappa",
		"lol is lol backwards", "Dr. Click", "Speedrun complete", "YEEEEEEEEEEEEEEEEEEES!",
		"Why are we here, just to suffer?", "HOW!?", "Task failed successfully", "ok boomling",
		"I am not not impressed", "You are inevitable", "Sorry I fell asleep. Do it again?", "Did we win?",
		"Big brain moment", "E", "Nice song", "QUACK", "OMG Poggers", "pogchamp", "That's Sus", "BASED", "Fluked",
		"RubRub Approves", "NOICE", "You were not the Impostor", "I have the highground", "You got the W",
		"After a mental breakdown", "Not 1 attempt but ok", "Cool, now beat it with your eyes closed",
		"Some doubted... it happened", "Press alt + f4 for secret way", "Are ya winning son?", "el pepe",
		"LET'S ROCK IT!", "Well done... Now try to complete it without any checkpoints!",
		"You're cheating aren't you?", "YOU CANNOT VERIFY A LEVEL IF IT HAS A START POSITION!", "That doesnt count",
		"why am i argentina", "You are fuk map", "Robert Game", "You can now play as Luigi!", "these nuts",
		"What the BEEP was that?", "do it again I wasn't looking", "youre going to brazil", "Never Gonna Give You Up",
		"You cannot level a verify if the start pos has a checkpoint.", "You popped off fr.", "EMERGENCY MEETING!!!",
		"L", "huhu yo", "u have winned", "We're making balls ladies and gentleman", "I like ya cut G", "HOW",
		"Not impressive I beat that in like 2 seconds", "Does anyone read this?", "Uh oh, forgot to record",
		"Boy that's cap", "Time to go outside", "F in the chat", "Don't forget to thank the bus driver",
		"I can't believe you've done this", "Take a break!", "Update 2.3 coming soon",
		"She's in love with the concept...", "RobTop said funny messages, not cringe",
		"You're a pro? Name every Demon then", "poggie woggie", "Well yes, but actually no.", "Robala Topala approves",
		"Ropert Topert disapproves", "Never before have I seen such skill", "Listen here you little...",
		"kinda sloppy but ok u win", "This is why you have no friends", "BEHOLD, an endscreen comment!",
		"To be continued...", "Have you just... DASHED it???", "Why am I spending time on these messages",
		"Harder than FNF", "BUT BRO, DO YOU EVEN LIFT!?",
	};
	static const char* const kPlain[18] = {
		"Awesome!", "Awesome!", "Good Job!", "Well Done!", "Impressive!", "Amazing!", "Incredible!", "Skillful!",
		"Brilliant!", "You are... The One!", "How is this possible!?", "You beat me...", "Challenge Breaker!",
		"I am speechless...", "Reflex Master!", "Not bad!", "Warp Speed!", "Y u do dis?",
	};
	if (GameManager::getInstance()->getGameVariable("0095"))
		return kDoNot[GameToolbox::randomInt(0, 99)];
	return kPlain[GameToolbox::randomInt(0, 17)];
}

// EndLevelLayer::create (inlined in PlayLayer::showEndLayer 0x50b000): GJDropDownLayer::init(" ", 230) with m_playLayer set
EndLevelLayer* EndLevelLayer::create(PlayLayer* pl)
{
	if (!pl) return nullptr;
	auto layer = new (std::nothrow) EndLevelLayer();
	if (!layer) return nullptr;
	layer->_playlayer = pl;
	if (!layer->init(ax::Layer::create(), " ", 230.f))
	{
		AX_SAFE_DELETE(layer);
		return nullptr;
	}
	layer->autorelease();
	return layer;
}

// EndLevelLayer::customSetup (2.2091 0x203d90)
void EndLevelLayer::customSetup()
{
	PlayLayer* pl = _playlayer;
	GJGameLevel* level = pl->getLevel();
	auto gm = GameManager::getInstance();
	const ax::Size visible = ax::Director::getInstance()->getVisibleSize();
	const float W = visible.width, H = visible.height;
	_mainLayer = _dropLayer;

	_attempts = pl->_attempts;   // PlayLayer +0x3164
	_jumps = pl->_jumps;         // +0x3bc8
	// (GD: (int) of GJBaseGameLayer +0x3d8, the time summed since the last full reset; OpenDash's session stopwatch)
	_time = pl->_secondsSinceStart;
	_platformer = pl->isPlatformer();
	_playMilli = pl->getPlayTimerMilli();   // +0x3660 * 1000
	_points = pl->_points;
	_practice = pl->_isPracticeMode;
	_editorLevel = pl->isEditorLevel();
	_levelType = level->_levelType;
	_moonLevel = level->_length == 5;

	// the rewards: stars (moons for a platformer) only on the level's first star completion (+0x3bdc), orbs, diamonds, key
	if (pl->_isNewStarLevel)
		(_moonLevel ? _moons : _stars) = level->_stars;
	_orbs = pl->_orbsAwarded;
	_diamonds = pl->_diamondsAwarded;
	_secretKey = pl->_keyAwarded;

	// one row per reward from (W/2 + 120, H/2 + 18), 34 apart for 3+ rewards (and 16 higher), else 38 (5 higher for two)
	{
		const int n = (_moons > 0) + (_orbs > 0) + (_diamonds > 0) + (_stars > 0);
		float yOff = 0.f, step = -38.f;
		if (n >= 3)
		{
			step = -34.f;
			yOff = 16.f;
		}
		else if (n == 2)
			yOff = 5.f;
		ax::Vec2 p(W * 0.5f + 120.f, (H * 0.5f + 18.f) + yOff);
		if (_stars > 0 || _moons > 0) { _starsPos = p; p += ax::Vec2(0.f, step); }
		if (_orbs > 0) { _orbsPos = p; p += ax::Vec2(0.f, step); }
		if (_diamonds > 0) { _diamondsPos = p; p += ax::Vec2(0.f, step); }
	}

	// "Level Complete" ("Practice Complete" in practice mode) 0.8, z 15, flipped with gv 0095
	auto sprite = ax::Sprite::createWithSpriteFrameName(_practice ? "GJ_practiceComplete_001.png" : "GJ_levelComplete_001.png");
	sprite->setScale(0.8f);
	_mainLayer->addChild(sprite, 15);
	sprite->setPosition(W * 0.5f, H * 0.5f + 75.f);
	if (gm->getGameVariable("0095"))
		sprite->setFlippedX(true);

	if (_backMenu) _backMenu->setVisible(false);   // m_buttonMenu
	_endPosition += ax::Vec2(0.f, 5.f);

	const std::string goldFontStr = GameToolbox::getTextureString("goldFont.fnt");
	const std::string bigFontStr = GameToolbox::getTextureString("bigFont.fnt");

	// the stats in goldFont 0.8, 24 apart from 40 under the image: Attempts, Jumps, Time; a platformer level shows only the
	// time to the millisecond (12 lower) and "Points: " when it has any. deathBtnPos = left of the Attempts label.
	ax::Vec2 lp = sprite->getPosition() + ax::Vec2(0.f, -40.f);
	ax::Vec2 deathBtnPos;
	int secs, millis = 0;
	if (_platformer)
	{
		lp.y += -12.f;
		deathBtnPos = lp;
		secs = _playMilli / 1000;
		millis = _playMilli % 1000;
	}
	else
	{
		auto attempts = ax::Label::createWithBMFont(goldFontStr, fmt::format("Attempts: {}", _attempts));
		_mainLayer->addChild(attempts, 3);
		attempts->setPosition(lp);
		attempts->setScale(0.8f);
		const ax::Size scaled = attempts->getContentSize() * attempts->getScale();   // getScaledContentSize
		deathBtnPos = lp + ax::Vec2(-scaled.width * 0.5f - 21.f, -2.f);
		lp.y += -24.f;
		auto jumps = ax::Label::createWithBMFont(goldFontStr, fmt::format("Jumps: {}", _jumps));
		_mainLayer->addChild(jumps, 3);
		jumps->setPosition(lp);
		jumps->setScale(0.8f);
		lp.y += -24.f;
		secs = _time;
	}
	{
		const int s = secs % 60, m = secs / 60 % 60, h = secs / 3600;
		std::string t;
		if (h) t = fmt::format("{:02d}:{:02d}:{:02d}", h, m, s);
		else if (!_platformer || m) t = fmt::format("{:02d}:{:02d}", m, s);
		else t = std::to_string(s);
		if (_platformer) t = fmt::format("{}.{:03d}", t, millis);
		auto time = ax::Label::createWithBMFont(goldFontStr, fmt::format("Time: {}", t));
		_mainLayer->addChild(time, 3);
		time->setPosition(lp);
		GameToolbox::limitLabelWidth(time, 150.f, 0.8f, 0.f);
		lp.y += -24.f;
	}
	if (_platformer && _points != 0)
	{
		auto pts = ax::Label::createWithBMFont(goldFontStr, "Points: " + PlayLayer::pointsToString(_points));
		_mainLayer->addChild(pts, 3);
		pts->setPosition(lp);
		GameToolbox::limitLabelWidth(pts, 150.f, 0.8f, 0.f);
		lp.y += -24.f;
	}

	// the text under the stats. GD's TextArea::create(" ", bigFont, 1, 620, (0.5, 1), 20) gets m_height = 34 before its
	// text is set: m_height is the line height setString lays out with, so it is created with 34 here.
	auto makeTextArea = [&]() {
		auto t = TextArea::create(" ", "bigFont.fnt", 1.f, 620.f, {0.5f, 1.f}, 34.f);
		_mainLayer->addChild(t);
		t->setScale(0.55f);
		t->setPosition(W * 0.5f, H * 0.5f - 51.f);
		return t;
	};
	if (_editorLevel)
	{
		// an editor level: whether this run verified it
		auto t = makeTextArea();
		if (_platformer)
			t->setPosition(lp + ax::Vec2(0.f, -12.f));
		if (pl->_usedIgnoreDamage)   // +0x39f9
			t->setString("You cannot verify a level after using Ignore Damage.");
		else if (pl->dtSpeedChanged())   // +0x39fa
			t->setString("You cannot verify a level after using Speed Changes.");
		else if (pl->_isTestMode)   // +0x3328: played from a start position
			t->setString("You cannot verify a level if it has a start pos.");
		else if (!_practice || level->_isVerified)
		{
			if (level->areCoinsVerified())
				t->setString(level->_coins <= 0 ? "Level Verified!" : "Level and Coins Verified!");
			else
				t->setString(getCoinString());
		}
		else
			t->setString("Complete the level in normal mode to verify it!");
	}
	else if (_practice)
		makeTextArea()->setString("Well done... Now try to complete it without any checkpoints!");
	else if (level->_coins <= 0)
	{
		// the end text (a level with coins shows their slots there instead)
		auto endText = ax::Label::createWithBMFont(bigFontStr, std::string(getEndText()));
		GameToolbox::limitLabelWidth(endText, 260.f, 0.9f, 0.f);
		_mainLayer->addChild(endText, 3);
		endText->setPosition(W * 0.5f, H * 0.5f - 65.f);
	}

	// the side menu (z 1): Replay 100 left and Menu 100 right of (W/2, H/2 - 115 - 10); an editor level's Edit (scaled to
	// the menu button's width) between them; Restart Checkpoint 180 left in practice mode
	_sideMenu = GDMenu::create();
	_mainLayer->addChild(_sideMenu, 1);
	const float buttonY = (H * 0.5f - 115.f) - 10.f;
	auto toMenu = [this](ax::Vec2 p) { return _sideMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(p)); };
	const ax::Vec2 base = toMenu({W * 0.5f, buttonY});
	auto replay = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("GJ_replayBtn_001.png"),
											  [this](ax::Node*) { onReplay(); });
	_sideMenu->addChild(replay);
	replay->setPosition(base + ax::Vec2(-100.f, 0.f));
	auto menuSpr = ax::Sprite::createWithSpriteFrameName("GJ_menuBtn_001.png");
	auto menuBtn = MenuItemSpriteExtra::create(menuSpr, [this](ax::Node*) { onMenu(); });
	_sideMenu->addChild(menuBtn);
	menuBtn->setPosition(base + ax::Vec2(100.f, 0.f));
	if (_editorLevel)
	{
		auto editSpr = ax::Sprite::createWithSpriteFrameName("GJ_editBtn_001.png");
		editSpr->setScale(menuSpr->getContentSize().width / editSpr->getContentSize().width);
		auto edit = MenuItemSpriteExtra::create(editSpr, [this](ax::Node*) { onEdit(); });
		_sideMenu->addChild(edit);
		edit->setPosition(toMenu({W * 0.5f, buttonY}));
	}
	if (_practice)
	{
		auto restart = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("GJ_restartCheckBtn_001.png"),
												   [this](ax::Node*) { onRestartCheckpoint(); });
		_sideMenu->addChild(restart);
		restart->setPosition(toMenu({W * 0.5f - 180.f, buttonY}));
	}
	// the level's leaderboard (not for main levels, nor a classic editor level) at (W/2 + 178, H/2 + 115); the Death
	// Tracker for every classic level, left of the Attempts label
	if (_platformer || !_editorLevel)
	{
		if (_levelType != 1)
		{
			auto lb = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("GJ_levelLeaderboardBtn_001.png"),
												  [this](ax::Node*) { onLevelLeaderboard(); });
			_sideMenu->addChild(lb);
			lb->setPosition(toMenu({W * 0.5f + 178.f, H * 0.5f + 115.f}));
		}
	}
	if (!_platformer)
	{
		auto death = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("sideBtn_death_001.png"),
												 [this](ax::Node*) { onDeathTracker(); });
		_sideMenu->addChild(death);
		death->setPosition(toMenu(deathBtnPos));
	}

	// the hide toggle: hideBtn_001 (opacity 0, FadeTo(1, 125)) in its own menu on this layer, z 100, at the top-right
	// corner (it stays when the panel slides away)
	{
		auto hideSpr = ax::Sprite::createWithSpriteFrameName("hideBtn_001.png");
		hideSpr->setOpacity(0);
		auto hideBtn = MenuItemSpriteExtra::create(hideSpr, [this](ax::Node*) { onHideLayer(); });
		auto hideMenu = GDMenu::createWithItems({hideBtn});
		addChild(hideMenu, 100);
		hideMenu->setPosition((W - 17.f) - 0.f, H - 15.f);
		hideSpr->runAction(ax::FadeTo::create(1.f, 125));
	}

	setupCoins();
	// (the controller glyphs under Replay / Menu are not ported: no controller support)

	// keyDown (0x2080c0) / keyBackClicked (0x206a30), for the top layer only (a popup over it takes the keys)
	GameToolbox::onKeyDown(false, this, [this](ax::EventKeyboard::KeyCode key, ax::Event*) {
		if (getParent() && GameToolbox::getHighestChildZ(getParent()) != getLocalZOrder()) return;
		keyDown(key);
	});
}

// EndLevelLayer::keyDown (0x2080c0): Escape -> onMenu, Space -> onReplay (controller B / A / Start: no controller support)
void EndLevelLayer::keyDown(ax::EventKeyboard::KeyCode key)
{
	if (key == ax::EventKeyboard::KeyCode::KEY_ESCAPE)
		onMenu();
	else if (key == ax::EventKeyboard::KeyCode::KEY_SPACE)
		onReplay();
}

// EndLevelLayer::getCoinString (0x205c80): the user coins an editor level still needs for its verification
std::string EndLevelLayer::getCoinString()
{
	if (!_playlayer) return "";
	GJGameLevel* level = _playlayer->getLevel();
	std::string coins = "<cy>all</c> coins";
	const bool v1 = level->_coinVerified[0], v2 = level->_coinVerified[1], v3 = level->_coinVerified[2];
	if (level->_coins >= 2 && (v1 || v2 || v3))
	{
		coins = "coin ";
		bool first = true;
		if (!v1)
		{
			first = false;
			coins += "<cy>1</c>";
		}
		if (!v2)
		{
			if (!first) coins += ", ";
			first = false;
			coins += "<cy>2</c>";
		}
		if (!v3 && level->_coins >= 3)
		{
			if (!first) coins += ", ";
			coins += "<cy>3</c>";
		}
	}
	return fmt::format("You need to <cg>collect</c> {} to verify the level!", coins);
}

// EndLevelLayer::showLayer (0x205fe0): Fast Menu (gv 0168) or instant -> at m_endPosition with the shade at 100 and every
// reward at once; else the panel bounces down over 1 s while the shade fades to 100, the coins come from 0.7 s (0.35 s
// apart) and the other rewards after them
void EndLevelLayer::showLayer(bool instant)
{
	instant = GameManager::getInstance()->getGameVariable("0168") || instant;
	_mainLayer->stopAllActions();
	setVisible(true);   // layerVisible
	float delay;
	if (instant)
	{
		_mainLayer->setPosition(_endPosition);
		setOpacity(100);
		delay = 0.f;
		playStarEffect(0.f);
		playCoinEffect(0.f);
	}
	else
	{
		_mainLayer->runAction(ax::EaseBounceOut::create(ax::MoveTo::create(1.f, _endPosition)));   // (then enterAnimFinished: empty)
		setOpacity(0);
		runAction(ax::FadeTo::create(1.f, 100));
		playCoinEffect(0.7f);
		delay = (float)_coinsToAnimate.size() * 0.35f + 0.7f;
		playStarEffect(delay);
	}
	playCurrencyEffect(delay);
	playDiamondEffect(delay);
}

// EndLevelLayer::onReplay (0x2061b0): the cursor hides again (unless gv 0024), the audio stops, playSound_01 at 0.3, the
// panel leaves and the PlayLayer runs fullReset 0.5 s later. (A platformer level also gets m_started = 0 and the delayed
// restart flag +0x39ec: OpenDash's resetLevel restarts a started platformer level 0.2 s after the reset by itself.)
void EndLevelLayer::onReplay()
{
	if (_exiting || !_playlayer) return;
	_exiting = true;
	PlayLayer::setGameplayCursor(true);
	ax::AudioEngine::stopAll();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f);
	hideLayer();
	PlayLayer* pl = _playlayer;
	pl->runAction(ax::Sequence::create(ax::DelayTime::create(0.5f), ax::CallFunc::create([pl]() { pl->fullReset(); }), nullptr));
}

// EndLevelLayer::onMenu (0x2063c0): a quick save when this run gave anything (stars, coins, orbs, diamonds), then
// PlayLayer::onQuit, the panel leaves, quitSound_01 at 0.7
void EndLevelLayer::onMenu()
{
	if (_exiting || !_playlayer) return;
	_exiting = true;
	if (_playlayer->_isNewStarLevel || _animateCoins || _playlayer->_orbsAwarded > 0 || _playlayer->_diamondsAwarded > 0)
		GameManager::getInstance()->save();
	_playlayer->onQuit();
	_playlayer = nullptr;
	hideLayer();
	GameToolbox::playEffect("quitSound_01.ogg", 0.7f);
}

// EndLevelLayer::onEdit (0x206540): the PlayLayer's actions and selectors stop, the audio stops, goEdit on the next frame
void EndLevelLayer::onEdit()
{
	if (_exiting || !_playlayer) return;
	_exiting = true;
	_playlayer->stopAllActions();
	_playlayer->unscheduleAllCallbacks();
	ax::AudioEngine::stopAll();
	runAction(ax::Sequence::create(ax::DelayTime::create(0.f), ax::CallFunc::create([this]() { goEdit(); }), nullptr));
}

// EndLevelLayer::goEdit (0x206640): the panel leaves and the level's editor opens (GJGameLoadingLayer::
// transitionToLoadingLayer(level, true): OpenDash's PlayLayer exit to its LevelEditorLayer)
void EndLevelLayer::goEdit()
{
	PlayLayer* pl = _playlayer;
	_playlayer = nullptr;
	hideLayer();
	if (pl) pl->exitToEditor();
}

// EndLevelLayer::onHideLayer (0x206710): the panel moves to m_startPosition (hidden) or back to m_endPosition over 1 s
// (EaseInOut 2) while the shade fades to 0 / 100; both actions tagged 12341
void EndLevelLayer::onHideLayer()
{
	_hidden = !_hidden;
	_mainLayer->stopActionByTag(12341);
	stopActionByTag(12341);
	auto move = ax::EaseInOut::create(ax::MoveTo::create(1.f, _hidden ? _startPosition : _endPosition), 2.f);
	move->setTag(12341);
	_mainLayer->runAction(move);
	auto fade = ax::FadeTo::create(1.f, _hidden ? 0 : 100);
	fade->setTag(12341);
	runAction(fade);
}

// EndLevelLayer::onRestartCheckpoint (0x206800): as onReplay, but in practice mode the practice song starts at once
// (unless the level's song plays in practice, +0x32e1) and PlayLayer::resetLevel runs 0.5 s later (action tag 16)
void EndLevelLayer::onRestartCheckpoint()
{
	if (_exiting || !_playlayer) return;
	_exiting = true;
	PlayLayer::setGameplayCursor(true);
	ax::AudioEngine::stopAll();
	PlayLayer* pl = _playlayer;
	if (pl->_isPracticeMode && !pl->_practiceMusicSync) pl->startPracticeMusic();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f);
	hideLayer();
	auto reset = ax::Sequence::create(ax::DelayTime::create(0.5f), ax::CallFunc::create([pl]() { pl->resetLevel(); }), nullptr);
	reset->setTag(16);
	pl->runAction(reset);
}

// 0x2059c0 (the leaderboard button): LevelLeaderboard::create(level, gv 0098, gv 0164)->show()
void EndLevelLayer::onLevelLeaderboard()
{
	if (_exiting || !_playlayer) return;
	auto gm = GameManager::getInstance();
	LevelLeaderboard::create(_playlayer->getLevel(), gm->get<int>("gv_0098"), gm->get<int>("gv_0164"))->show();
}

// 0x205c40 (the death button): the level's Death Tracker
void EndLevelLayer::onDeathTracker()
{
	if (_exiting || !_playlayer) return;
	DeathTrackerPopup::create(_playlayer->getLevel())->show();
}

// the coin block of EndLevelLayer::customSetup: one slot per coin (not in practice, from a start pos or for an editor
// level), 13 / 15 / 20 apart (5+ / 4 / fewer) centred on (W/2, H/2 - 64); the coins already owned sit in them, those
// picked up this run come in with playCoinEffect
void EndLevelLayer::setupCoins()
{
	GJGameLevel* level = _playlayer ? _playlayer->getLevel() : nullptr;
	if (!level)
		return;
	_isUser = level->_levelType != 1;
	_coinsVerified = level->_verifiedCoins;
	const int coins = level->_coins;
	if (coins <= 0 || _playlayer->_isPracticeMode || _playlayer->_isTestMode || level->_levelType == 2)
		return;
	const auto wsize = ax::Director::getInstance()->getVisibleSize();
	const ax::Color32 bronze(255, 175, 75);
	const bool tintBronze = _isUser && !_coinsVerified;
	std::vector<ax::Node*> slots;
	for (int i = 1; i <= coins; i++)
	{
		auto slot = ax::Sprite::createWithSpriteFrameName(_isUser ? "secretCoin_2_b_01_001.png" : "secretCoin_b_01_001.png");
		if (!slot)
			return;
		_mainLayer->addChild(slot, 8);
		slots.push_back(slot);
		if (tintBronze)
			slot->setColor(bronze);
	}
	OnlineUI::alignItemsHorisontally(slots, coins >= 5 ? 13.f : (coins == 4 ? 15.f : 20.f),
									 ax::Vec2(wsize.width * 0.5f, wsize.height * 0.5f - 64.f));
	for (int i = 1; i <= coins; i++)
	{
		const std::string key = level->getCoinKey(i);
		const bool has = _isUser ? (_coinsVerified ? GameStatsManager::hasUserCoin(key) : GameStatsManager::hasPendingUserCoin(key))
								 : GameStatsManager::hasSecretCoin(key);
		const bool got = _playlayer->hasItem(i);   // picked up this run (processItems already stored it)
		if (!has && !got)
			continue;
		auto coin = ax::Sprite::createWithSpriteFrameName(_isUser ? "secretCoinUI2_001.png" : "secretCoinUI_001.png");
		if (!coin)
			continue;
		coin->setPosition(slots[i - 1]->getPosition());
		if (got)
		{
			_coinsToAnimate.pushBack(coin);   // added by playCoinEffect
			_animateCoins = true;
		}
		else
			_mainLayer->addChild(coin, 9);
		if (tintBronze)
			coin->setColor(bronze);
	}
}

// EndLevelLayer::playCoinEffect (0x206f30): each coin of this run at z 10, scale 3 -> EaseBounceOut(ScaleTo 0.4 -> 1)
// with a 0.1 s fade in, delay + i * 0.35; coinEnterFinished 0.1 s after its start
void EndLevelLayer::playCoinEffect(float delay)
{
	for (ssize_t i = 0; i < _coinsToAnimate.size(); i++)
	{
		ax::Sprite* c = _coinsToAnimate.at(i);
		_mainLayer->addChild(c, 10);
		c->setScale(3.f);
		c->setOpacity(0);
		const float d = (float)i * 0.35f + delay;
		c->runAction(ax::Sequence::create(ax::DelayTime::create(d),
										  ax::Spawn::create(ax::EaseBounceOut::create(ax::ScaleTo::create(0.4f, 1.f)), ax::FadeIn::create(0.1f), nullptr),
										  nullptr));
		c->runAction(ax::Sequence::create(ax::DelayTime::create(d + 0.1f),
										  ax::CallFunc::create([this, c]() { coinEnterFinished(c->getPosition()); }), nullptr));
	}
}

// EndLevelLayer::coinEnterFinished (0x2071c0): starEffect.plist (user coin tinted (1, 255, 255) verified / (1, 175, 75)
// unverified), highscoreGet02.ogg and a FILLED CCCircleWave 10 -> 90 over 0.4 s in the coin's colour
void EndLevelLayer::coinEnterFinished(ax::Vec2 pos)
{
	if (auto ps = ax::ParticleSystemQuad::create("starEffect.plist"))
	{
		if (_isUser)
		{
			const float g = _coinsVerified ? 1.f : 175.f / 255.f, b = _coinsVerified ? 1.f : 75.f / 255.f;
			ps->setStartColor(ax::Color(1.f, g, b, ps->getStartColor().a));
			ps->setEndColor(ax::Color(1.f, g, b, 0.f));
		}
		ps->setAutoRemoveOnFinish(true);
		_mainLayer->addChild(ps, 9);
		ps->setPosition(pos);
	}
	GameToolbox::playEffect("highscoreGet02.ogg");
	const ax::Color32 col = !_isUser ? ax::Color32(255, 255, 0, 255) : (_coinsVerified ? ax::Color32(255, 255, 255, 255) : ax::Color32(255, 175, 75, 255));
	if (auto cw = CircleWave::create(0.4f, col, 10.f, 90.f, false, true, 2.f, true))
	{
		cw->setPosition(pos);
		_mainLayer->addChild(cw, 9);
	}
}

// shared body of playStarEffect / playCurrencyEffect / playDiamondEffect: a node (z 10, scale 3), the icon
// at (15, 0) and "+N" at (-5, 0) EaseBounceOut-scales to 1 over 0.3 s while fading in; `done` runs 0.2 s after delay
static void playRewardNode(ax::Node* mainLayer, ax::Vec2 pos, const char* frame, float iconScale, int amount,
						   bool limitWidth, float delay, std::function<void()> done)
{
	auto node = ax::Node::create();
	mainLayer->addChild(node, 10);
	auto icon = ax::Sprite::createWithSpriteFrameName(frame);
	if (!icon)
		return;
	node->addChild(icon);
	icon->setScale(iconScale);
	icon->setPosition(15.f, 0.f);
	auto label = ax::Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("+{}", amount));
	label->setAnchorPoint({1.f, 0.5f});
	node->addChild(label);
	label->setPosition(icon->getPosition() + ax::Vec2(-20.f, 0.f));
	label->setScale(0.7f);
	if (limitWidth)
		GameToolbox::limitLabelWidth(label, 40.f, 0.7f, 0.f);
	node->setPosition(pos);
	node->setScale(3.f);
	node->runAction(ax::Sequence::create(ax::DelayTime::create(delay), ax::EaseBounceOut::create(ax::ScaleTo::create(0.3f, 1.f)), nullptr));
	node->runAction(ax::Sequence::create(ax::DelayTime::create(delay + 0.2f), ax::CallFunc::create(done), nullptr));
	icon->setOpacity(0);
	label->setOpacity(0);
	icon->runAction(ax::Sequence::create(ax::DelayTime::create(delay), ax::FadeIn::create(0.3f), nullptr));
	label->runAction(ax::Sequence::create(ax::DelayTime::create(delay), ax::FadeIn::create(0.3f), nullptr));
}

// EndLevelLayer::playStarEffect (0x206a40): GJ_bigStar_001 (GJ_bigMoon_001 for a platformer) 0.8
void EndLevelLayer::playStarEffect(float delay)
{
	const int n = _moonLevel ? _moons : _stars;
	if (n <= 0)
		return;
	const ax::Vec2 pos = _starsPos;
	const ax::Color32 col = _moonLevel ? ax::Color32(0, 255, 255, 255) : ax::Color32(255, 255, 0, 255);
	playRewardNode(_mainLayer, pos, _moonLevel ? "GJ_bigMoon_001.png" : "GJ_bigStar_001.png", 0.8f, n, false, delay,
				   [this, pos, col]() { rewardEnterFinished(pos, col); });
}

// EndLevelLayer::playCurrencyEffect (0x2074a0): currencyOrbIcon_001 1.25, label limitLabelWidth(40, 0.7)
void EndLevelLayer::playCurrencyEffect(float delay)
{
	if (_orbs <= 0)
		return;
	const ax::Vec2 pos = _orbsPos;
	playRewardNode(_mainLayer, pos, "currencyOrbIcon_001.png", 1.25f, _orbs, true, delay,
				   [this, pos]() { rewardEnterFinished(pos, ax::Color32(255, 255, 0, 255)); });
}

// EndLevelLayer::playDiamondEffect (0x207950): GJ_bigDiamond_001 0.7, label limitLabelWidth(40, 0.7)
void EndLevelLayer::playDiamondEffect(float delay)
{
	if (_diamonds <= 0)
		return;
	const ax::Vec2 pos = _diamondsPos;
	playRewardNode(_mainLayer, pos, "GJ_bigDiamond_001.png", 0.7f, _diamonds, true, delay,
				   [this, pos]() { rewardEnterFinished(pos, ax::Color32(255, 255, 255, 255)); });
}

// star / currency / diamondEnterFinished (0x206de0 / 0x207830 / 0x207ce0): starEffect.plist and a FILLED CCCircleWave 10 -> 90 over 0.4 s
// at pos + (0, 8), z 9; then playEndEffect
void EndLevelLayer::rewardEnterFinished(ax::Vec2 pos, ax::Color32 circleColor)
{
	const ax::Vec2 p = pos + ax::Vec2(0.f, 8.f);
	if (auto ps = ax::ParticleSystemQuad::create("starEffect.plist"))
	{
		ps->setAutoRemoveOnFinish(true);
		_mainLayer->addChild(ps, 9);
		ps->setPosition(p);
	}
	if (auto cw = CircleWave::create(0.4f, circleColor, 10.f, 90.f, false, true, 2.f, true))
	{
		cw->setPosition(p);
		_mainLayer->addChild(cw, 9);
	}
	playEndEffect();
}

// EndLevelLayer::playEndEffect (0x207e00), once: gold02.ogg, then secretKey.ogg (key) else magicExplosion.ogg (orbs);
// a CurrencyRewardLayer (time 1.0, z 100) from the orbs' position (the stars' without orbs)
void EndLevelLayer::playEndEffect()
{
	if (_endEffectPlayed)
		return;
	_endEffectPlayed = true;
	GameToolbox::playEffect("gold02.ogg");
	if (_secretKey)
		GameToolbox::playEffect("secretKey.ogg");
	else if (_orbs > 0)
		GameToolbox::playEffect("magicExplosion.ogg");
	const ax::Vec2 start = _orbs > 0 ? _orbsPos : _starsPos;
	if (auto crl = CurrencyRewardLayer::create(_orbs, _stars, _moons, _diamonds, _secretKey ? 9 : 0, _secretKey ? 1 : 0, 0, 0,
											   start, 0, 0.f, 1.f))
		addChild(crl, 100);
}

// ================================ RetryLevelLayer (see EndLevelLayer.h) ================================

RetryLevelLayer* RetryLevelLayer::create(PlayLayer* pl)
{
	auto ret = new (std::nothrow) RetryLevelLayer();
	if (ret && ret->init(pl))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// RetryLevelLayer::create (0x918758: GJDropDownLayer::init(" ", 230)) + customSetup (0x918f24) + setupLastProgress (0x9188c4)
bool RetryLevelLayer::init(PlayLayer* pl)
{
	if (!ax::Node::init()) return false;
	_playLayer = pl;
	_drop = DropDownLayer::create(ax::Layer::create(), " ", 230.f);
	addChild(_drop);
	if (_drop->_backMenu) _drop->_backMenu->setVisible(false);
	_mainLayer = _drop->_dropLayer;
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const float W = win.width, H = win.height;
	const std::string big = GameToolbox::getTextureString("bigFont.fnt"), gold = GameToolbox::getTextureString("goldFont.fnt");

	// the level name (bigFont, at most 320 wide) at (W/2, H/2 + 80 - 15)
	auto name = ax::Label::createWithBMFont(big, pl && pl->getLevel() ? pl->getLevel()->_levelName : "");
	name->setPosition(W * 0.5f, (80.f + H * 0.5f) - 15.f);
	_mainLayer->addChild(name);
	GameToolbox::limitLabelWidth(name, 320.f, 1.f, 0.f);

	// setupLastProgress: the progress bar at the death's percent (green, scale 1) z 3 at (W/2, H/2 + 25 - 15), "%i%%" on it and
	// "Attempt N" 23 above it (bigFont 0.5, z 4)
	const int pct = pl ? pl->_lastDeathPercent : 0;
	auto bar = GameToolbox::createProgressBar(1.f, pct, ax::Color32(0, 255, 0, 255));
	_mainLayer->addChild(bar, 3);
	bar->setPosition(W * 0.5f, (H * 0.5f + 25.f) - 15.f);
	auto pctLabel = ax::Label::createWithBMFont(big, fmt::format("{}%", pct));
	_mainLayer->addChild(pctLabel, 4);
	pctLabel->setPosition(bar->getPosition());
	pctLabel->setScale(0.5f);
	auto att = ax::Label::createWithBMFont(big, fmt::format("Attempt {}", pl ? pl->_attempts : 0));
	_mainLayer->addChild(att, 4);
	att->setPosition(bar->getPosition() + ax::Vec2(0.f, 23.f));
	att->setScale(0.5f);

	// "Jumps: N" / "Time: MM:SS" (or HH:MM:SS) in goldFont 0.8 at (W/2, H/2 - 10 - 15) and 24 below it
	auto jumps = ax::Label::createWithBMFont(gold, fmt::format("Jumps: {}", pl ? pl->_jumps : 0));
	_mainLayer->addChild(jumps, 3);
	jumps->setPosition(W * 0.5f, (H * 0.5f - 10.f) - 15.f);
	jumps->setScale(0.8f);
	const int t = pl ? (int)pl->_secondsSinceStart : 0;
	const std::string clock = t / 3600 == 0 ? fmt::format("{:02d}:{:02d}", (t / 60) % 60, t % 60)
											: fmt::format("{:02d}:{:02d}:{:02d}", t / 3600, (t / 60) % 60, t % 60);
	auto time = ax::Label::createWithBMFont(gold, fmt::format("Time: {}", clock));
	_mainLayer->addChild(time, 3);
	time->setPosition(jumps->getPosition() + ax::Vec2(0.f, -24.f));
	time->setScale(0.8f);

	// Replay / Menu (GJ_replayBtn_001 / GJ_menuBtn_001) 100 either side of (W/2, H/2 - 115 - 10), in a menu at z 1
	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 1);
	const ax::Vec2 base = menu->convertToNodeSpace(_mainLayer->convertToWorldSpace({W * 0.5f, (-115.f + H * 0.5f) - 10.f}));
	auto replay = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("GJ_replayBtn_001.png"), [this](ax::Node*) { onReplay(); });
	menu->addChild(replay);
	replay->setPosition(base + ax::Vec2(-100.f, 0.f));
	auto back = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName("GJ_menuBtn_001.png"), [this](ax::Node*) { onMenu(); });
	menu->addChild(back);
	back->setPosition(base + ax::Vec2(100.f, 0.f));

	// keyDown (0x9186ec) / keyBackClicked (0x918734): Escape -> the menu (once)
	GameToolbox::onKeyDown(true, this, [this](ax::EventKeyboard::KeyCode key, ax::Event*) {
		if (key == ax::EventKeyboard::KeyCode::KEY_ESCAPE && !_exiting)
		{
			_exiting = true;
			onMenu();
		}
	});
	return true;
}

// RetryLevelLayer::showLayer (0x9184d8): instant -> at m_endPosition (0, 5) with the shade at 100; else the main layer scales
// in from 0.1 (ScaleTo(0.5, 1) in EaseElasticOut(0.6)) while the shade fades from 0 to 100 over 0.5 s
void RetryLevelLayer::showLayer(bool instant)
{
	_mainLayer->stopAllActions();
	_mainLayer->setPosition(0.f, 5.f);
	if (instant)
	{
		_drop->setOpacity(100);
		return;
	}
	_mainLayer->setScale(0.1f);
	_mainLayer->runAction(ax::EaseElasticOut::create(ax::ScaleTo::create(0.5f, 1.f), 0.6f));
	_drop->setOpacity(0);
	_drop->runAction(ax::FadeTo::create(0.5f, 100));
}

// RetryLevelLayer::onReplay (0x918478): the cursor hides again (unless gv 0024), the level restarts, the layer goes
void RetryLevelLayer::onReplay()
{
	if (_playLayer)
	{
		PlayLayer::setGameplayCursor(true);
		_playLayer->_retryLayerShown = false;
		_playLayer->resetLevel();
	}
	removeFromParent();
}

// RetryLevelLayer::onMenu (0x918620): PlayLayer::onQuit and the quit sound (0.7)
void RetryLevelLayer::onMenu()
{
	if (_playLayer) _playLayer->onQuit();
	GameToolbox::playEffect("quitSound_01.ogg", 0.7f);
}

#include "SmokeRegistry.h"
// OPENDASH_SMOKE=ui:retry (screenshot check): the retry layer without a level
OD_SMOKE_UI(retry)
{
	auto* r = RetryLevelLayer::create(nullptr);
	ax::Director::getInstance()->getRunningScene()->addChild(r, 100);
	r->showLayer(true);
}
