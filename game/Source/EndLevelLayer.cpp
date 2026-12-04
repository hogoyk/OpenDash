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

// EndLevelLayer::create (2.2091): the layer is built for the PlayLayer that just finished; its numbers are read here
// so customSetup / init only lay them out
EndLevelLayer* EndLevelLayer::create(PlayLayer* pl)
{
	if (!pl) return nullptr;
	auto layer = new (std::nothrow) EndLevelLayer();
	if (!layer) return nullptr;

	GJGameLevel* level = pl->getLevel();
	layer->_attempts = pl->_attempts;   // PlayLayer +10708 (session "Attempt N")
	layer->_jumps = pl->_jumps;         // PlayLayer +11916 m_jumps
	layer->_time = pl->_secondsSinceStart;
	layer->_platformer = pl->isPlatformer();
	layer->_playMilli = static_cast<int>(pl->_playTimer * 1000.0);   // getPlayTimerMilli (2.2081: (int)(t * 1000))
	layer->_points = pl->_points;
	layer->_testmode = pl->_testMode;
	// customSetup (:369239): stars only on the first star completion; orbs / diamonds / key as awarded
	layer->_moonLevel = level && level->_length == 5;
	if (pl->_isNewStarLevel && level)
		(layer->_moonLevel ? layer->_moons : layer->_stars) = level->_stars;
	layer->_orbs = pl->_orbsAwarded;
	layer->_diamonds = pl->_diamondsAwarded;
	layer->_secretKey = pl->_keyAwarded;

	if (!layer->init(pl))
	{
		AX_SAFE_DELETE(layer);
		return nullptr;
	}
	layer->autorelease();
	return layer;
}

// EndLevelLayer::customSetup (gd-ida-decomp.cpp:369234) + showLayer (:368536); m_mainLayer = DropDownLayer _dropLayer.
// Not ported: editor TextArea texts, practice text, platformer rows, edit / leaderboard / hide buttons, rate dialog.
bool EndLevelLayer::init(PlayLayer* pl)
{
	if (!pl) return false;
	_playlayer = pl;
	// the drop-down shade and panel; GD's EndLevelLayer is itself a GJDropDownLayer, here the layer stands beside it
	_statsLayer = DropDownLayer::create(ax::Layer::create(), "");
	_statsLayer->hideBackButton();
	pl->m_pHudLayer->addChild(_statsLayer, 1001);   // PlayLayer::showEndLayer: addChild(EndLevelLayer, 0x3e9) (PC 0x3ac8a0)
	_mainLayer = _statsLayer->_dropLayer;
	const ax::Size visible = ax::Director::getInstance()->getVisibleSize();
	const float W = visible.width, H = visible.height;

	const std::string goldFontStr = GameToolbox::getTextureString("goldFont.fnt");
	const std::string bigFontStr = GameToolbox::getTextureString("bigFont.fnt");

	// reward positions (:369248): one row per reward, 34 apart for 3+ rewards (38 otherwise)
	{
		const int n = (_moons > 0) + (_stars > 0) + (_orbs > 0) + (_diamonds > 0);
		const float step = n > 2 ? -34.f : -38.f;
		const float yOff = n > 2 ? 16.f : (n == 2 ? 5.f : 0.f);
		ax::Vec2 p(W * 0.5f + 120.f, H * 0.5f + 18.f + yOff);
		if (_stars > 0 || _moons > 0) { _starsPos = p; p.y += step; }
		if (_orbs > 0) { _orbsPos = p; p.y += step; }
		if (_diamonds > 0) { _diamondsPos = p; p.y += step; }
	}

	// level complete image ("Practice Complete" in practice mode), flipped with gv 0095 (2.2081 customSetup :101083)
	const bool practice = pl->_isPracticeMode;
	auto sprite = ax::Sprite::createWithSpriteFrameName(practice ? "GJ_practiceComplete_001.png" : "GJ_levelComplete_001.png");
	sprite->setScale(0.8f);
	sprite->setPosition(W * 0.5f, H * 0.5f + 75.f);
	_mainLayer->addChild(sprite, 15);
	sprite->setFlippedX(pl->_doNot);   // gv 0095, as PlayLayer read it

	// stats in goldFont 0.8, 24 apart (customSetup :369425); a platformer level shows only the time to the millisecond
	// (12 lower) and "Points: " when nonzero
	ax::Vec2 lp = sprite->getPosition() + ax::Vec2(0.f, -40.f);
	int secs = _time, millis = 0;
	if (_platformer)
	{
		lp.y -= 12.f;
		secs = _playMilli / 1000;
		millis = _playMilli % 1000;
	}
	else
	{
		auto attempts = ax::Label::createWithBMFont(goldFontStr, fmt::format("Attempts: {}", _attempts));
		_mainLayer->addChild(attempts, 3);
		attempts->setPosition(lp);
		attempts->setScale(0.8f);
		lp.y -= 24.f;
		auto jumps = ax::Label::createWithBMFont(goldFontStr, fmt::format("Jumps: {}", _jumps));
		_mainLayer->addChild(jumps, 3);
		jumps->setPosition(lp);
		jumps->setScale(0.8f);
		lp.y -= 24.f;
	}
	{
		const int s = secs, h = s / 3600, m = s / 60 % 60;
		std::string t;
		if (h) t = fmt::format("{:02d}:{:02d}:{:02d}", h, m, s % 60);
		else if (!_platformer || m) t = fmt::format("{:02d}:{:02d}", m, s % 60);
		else t = std::to_string(s % 60);
		if (_platformer) t = fmt::format("{}.{:03d}", t, millis);
		auto time = ax::Label::createWithBMFont(goldFontStr, fmt::format("Time: {}", t));
		_mainLayer->addChild(time, 3);
		time->setPosition(lp);
		GameToolbox::limitLabelWidth(time, 150.f, 0.8f, 0.f);
		lp.y -= 24.f;
	}
	if (_platformer && _points != 0)
	{
		auto pts = ax::Label::createWithBMFont(goldFontStr, "Points: " + PlayLayer::pointsToString(_points));
		_mainLayer->addChild(pts, 3);
		pts->setPosition(lp);
		GameToolbox::limitLabelWidth(pts, 150.f, 0.8f, 0.f);
		lp.y -= 24.f;
	}

	// the end text (only without coins: the coin slots sit there); an editor level says "Level Verified!"
	GJGameLevel* level = pl->getLevel();
	if (_testmode)
	{
		auto t = ax::Label::createWithBMFont(bigFontStr, "Level Verified!");
		t->setAnchorPoint({0.5f, 1.f});
		t->setScale(0.55f);
		_mainLayer->addChild(t, 3);
		t->setPosition(W * 0.5f, H * 0.5f - 51.f);
	}
	else if (practice)
	{
		// 2.2081 customSetup :101385: a TextArea at scale 0.55
		auto t = TextArea::create(" ", "bigFont.fnt", 1.f, 620.f, {0.5f, 1.f}, 20.f);
		t->setScale(0.55f);
		_mainLayer->addChild(t, 3);
		t->setPosition(W * 0.5f, H * 0.5f - 51.f);
		t->setString("Well done... Now try to complete it without any checkpoints!");
	}
	else if (!level || level->_coins <= 0)
	{
		auto randomt = ax::Label::createWithBMFont(bigFontStr, std::string(getEndText()));
		GameToolbox::limitLabelWidth(randomt, 260.f, 0.9f, 0.f);
		_mainLayer->addChild(randomt, 3);
		randomt->setPosition(W * 0.5f, H * 0.5f - 65.f);
	}

	// the side menu (customSetup 0x203d90): Replay 100 left and Menu 100 right of (W/2, H/2 - 125), and in practice mode
	// Restart Checkpoint 180 left
	auto sideMenu = GDMenu::create();
	sideMenu->setPosition(0.f, 0.f);
	_mainLayer->addChild(sideMenu, 1);
	const float buttonY = H * 0.5f - 125.f;
	auto addButton = [&](const char* frame, float x, std::function<void()> action) {
		auto button = MenuItemSpriteExtra::create(ax::Sprite::createWithSpriteFrameName(frame),
												  [action = std::move(action)](ax::Node*) { action(); });
		button->setPosition(x, buttonY);
		sideMenu->addChild(button);
	};
	addButton("GJ_replayBtn_001.png", W * 0.5f - 100.f, [this] { onReplay(); });
	addButton("GJ_menuBtn_001.png", W * 0.5f + 100.f, [this] { onMenu(); });
	if (practice)
		addButton("GJ_restartCheckBtn_001.png", W * 0.5f - 180.f, [this] { onRestartCheckpoint(); });

	setupCoins();

	// EndLevelLayer::showLayer (:368536): bounce down to m_endPosition over 1.0 s, shade to 100; gv 0168 = instant
	const bool instant = GameManager::getInstance()->getGameVariable("0168");
	_mainLayer->stopAllActions();
	_statsLayer->stopAllActions();
	if (instant)
	{
		_mainLayer->setPosition(0.f, 5.f);
		_statsLayer->setOpacity(100);
	}
	else
	{
		_mainLayer->runAction(ax::EaseBounceOut::create(ax::MoveTo::create(1.f, ax::Vec2(0.f, 5.f))));
		_statsLayer->setOpacity(0);
		_statsLayer->runAction(ax::FadeTo::create(1.f, 100));
	}
	showRewards(instant);

	return true;
}

// EndLevelLayer::onReplay (2.2091 0x2061b0): the audio stops, playSound_01 plays at 0.3, the panel leaves and PlayLayer's
// fullReset runs 0.5 s later
void EndLevelLayer::onReplay()
{
	if (_exiting) return;
	_exiting = true;
	ax::AudioEngine::stopAll();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f);
	_statsLayer->hideLayer();
	scheduleOnce([this](float) {
		_playlayer->fullReset();
		PlayLayer::setGameplayCursor(true);
		removeFromParentAndCleanup(true);
	}, 0.5f, "EndLevelLayer_resetlevel");
}

// EndLevelLayer::onMenu (2.2091 0x2063c0): PlayLayer::onQuit, the panel leaves, quitSound_01 plays at 0.7
void EndLevelLayer::onMenu()
{
	if (_exiting) return;
	_exiting = true;
	_playlayer->onQuit();
	_statsLayer->hideLayer();
	GameToolbox::playEffect("quitSound_01.ogg", 0.7f);
}

// EndLevelLayer::onRestartCheckpoint (2.2091 0x206800): as onReplay, but PlayLayer respawns at the last checkpoint
void EndLevelLayer::onRestartCheckpoint()
{
	if (_exiting) return;
	_exiting = true;
	ax::AudioEngine::stopAll();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f);
	_statsLayer->hideLayer();
	scheduleOnce([this](float) {
		_playlayer->resetLevel();
		PlayLayer::setGameplayCursor(true);
		if (_playlayer->_isPracticeMode && !_playlayer->_practiceMusicSync) _playlayer->startPracticeMusic();
		removeFromParentAndCleanup(true);
	}, 0.5f, "EndLevelLayer_restartcheckpoint");
}

// the coin block of EndLevelLayer::customSetup (:369833)
void EndLevelLayer::setupCoins()
{
	GJGameLevel* level = _playlayer ? _playlayer->getLevel() : nullptr;
	if (!level)
		return;
	_isUser = level->_levelType != 1;
	_coinsVerified = level->_verifiedCoins;
	const int coins = level->_coins;
	if (coins <= 0 || _playlayer->_isPracticeMode || _playlayer->isEditorLevel())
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
	OnlineUI::alignItemsHorisontally(slots, coins > 4 ? 13.f : (coins == 4 ? 15.f : 20.f),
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

// the effect half of EndLevelLayer::showLayer (:368536): coins from 0.7 s, 0.35 s apart, then the other rewards
void EndLevelLayer::showRewards(bool instant)
{
	if (instant)
	{
		playStarEffect(0.f);
		playCoinEffect(0.f);
		playCurrencyEffect(0.f);
		playDiamondEffect(0.f);
		return;
	}
	playCoinEffect(0.7f);
	const float d = (float)_coinsToAnimate.size() * 0.35f + 0.7f;
	playStarEffect(d);
	playCurrencyEffect(d);
	playDiamondEffect(d);
}

// EndLevelLayer::playCoinEffect (:368046-368110): each coin of this run at z 10, scale 3 -> EaseBounceOut
// (ScaleTo 0.4 -> 1) with a 0.1 s fade in, delay + i * 0.35; coinEnterFinished 0.1 s later
void EndLevelLayer::playCoinEffect(float delay)
{
	for (ssize_t i = 0; i < _coinsToAnimate.size(); i++)
	{
		ax::Sprite* c = _coinsToAnimate.at(i);
		_mainLayer->addChild(c, 10);
		c->setScale(3.f);
		c->setOpacity(0);
		const float d = delay + (float)i * 0.35f;
		c->runAction(ax::Sequence::create(ax::DelayTime::create(d),
										  ax::Spawn::create(ax::EaseBounceOut::create(ax::ScaleTo::create(0.4f, 1.f)), ax::FadeIn::create(0.1f), nullptr),
										  nullptr));
		c->runAction(ax::Sequence::create(ax::DelayTime::create(d + 0.1f),
										  ax::CallFunc::create([this, c]() { coinEnterFinished(c->getPosition()); }), nullptr));
	}
}

// EndLevelLayer::coinEnterFinished (:368127): starEffect.plist (user coin tinted (1, 255, 255) verified / (1, 175, 75)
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

// shared body of playStarEffect / playCurrencyEffect / playDiamondEffect (:367898): a node (z 10, scale 3), the icon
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

// EndLevelLayer::playStarEffect (:367898-368040): GJ_bigStar_001 (GJ_bigMoon_001 for a platformer) 0.8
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

// EndLevelLayer::playCurrencyEffect (:368266-368395): currencyOrbIcon_001 1.25, label limitLabelWidth(40, 0.7)
void EndLevelLayer::playCurrencyEffect(float delay)
{
	if (_orbs <= 0)
		return;
	const ax::Vec2 pos = _orbsPos;
	playRewardNode(_mainLayer, pos, "currencyOrbIcon_001.png", 1.25f, _orbs, true, delay,
				   [this, pos]() { rewardEnterFinished(pos, ax::Color32(255, 255, 0, 255)); });
}

// EndLevelLayer::playDiamondEffect (:368401-368530): GJ_bigDiamond_001 0.7, label limitLabelWidth(40, 0.7)
void EndLevelLayer::playDiamondEffect(float delay)
{
	if (_diamonds <= 0)
		return;
	const ax::Vec2 pos = _diamondsPos;
	playRewardNode(_mainLayer, pos, "GJ_bigDiamond_001.png", 0.7f, _diamonds, true, delay,
				   [this, pos]() { rewardEnterFinished(pos, ax::Color32(255, 255, 255, 255)); });
}

// star / currency / diamondEnterFinished (:368695): starEffect.plist and a FILLED CCCircleWave 10 -> 90 over 0.4 s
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

// EndLevelLayer::playEndEffect (:368609), once: gold02.ogg, then secretKey.ogg (key) else magicExplosion.ogg (orbs);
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
		_statsLayer->addChild(crl, 100);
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
