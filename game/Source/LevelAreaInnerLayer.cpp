#include "LevelAreaInnerLayer.h"
#include "WindowLayout.h"
#include "LevelAreaLayer.h"
#include "SecretLayer5.h"
#include "AlertLayer.h"
#include "CCSpriteGrayscale.h"
#include "DialogLayer.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "LocalLevelManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "PlayLayer.h"
#include "URLViewLayer.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"

#include <algorithm>
#include <memory>

USING_NS_AX;

namespace
{
	// door positions (init 0x3df810), in the floating node's space; door i is level 5001 + i
	const Vec2 kDoorPos[4] = {Vec2(-95.5f, -89.25f), Vec2(103.75f, -33.5f), Vec2(-95.5f, 21.25f), Vec2(57.5f, 75.5f)};
}

// 0x3df700
Scene* LevelAreaInnerLayer::scene(bool returning)
{
	Scene* scene = Scene::create();
	if (LevelAreaInnerLayer* layer = LevelAreaInnerLayer::create(returning)) scene->addChild(layer);
	return WindowLayout::rebuildable(scene, [] { return LevelAreaInnerLayer::scene(true); });
}

LevelAreaInnerLayer* LevelAreaInnerLayer::create(bool returning)
{
	auto* layer = new (std::nothrow) LevelAreaInnerLayer();
	if (layer && layer->init(returning))
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// 0x3df810
bool LevelAreaInnerLayer::init(bool returning)
{
	if (!Layer::init()) return false;

	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK) keyBackClicked();
	});

	const Size win = Director::getInstance()->getVisibleSize();
	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("TowerSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("TowerSheet.plist"));

	// back arrow
	Sprite* backSpr = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	backSpr->setOpacity(0);
	MenuItemSpriteExtra* backBtn = MenuItemSpriteExtra::create(backSpr, [this](Node* n) { onBack(n); });
	backBtn->setSizeMult(1.6f);
	backSpr->runAction(FadeIn::create(0.3f));
	GDMenu* buttonMenu = GDMenu::createWithItems({backBtn});
	addChild(buttonMenu, 1);
	buttonMenu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back button not ported

	// the floating node: the whole room
	Node* floatNode = Node::create();
	addChild(floatNode);
	GDMenu* doorMenu = GDMenu::create();
	Sprite* bg = Sprite::createWithSpriteFrameName("towerBG_01_001.png");
	floatNode->addChild(bg, 1);
	floatNode->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));

	int completed = 0;
	for (int i = 0; i < 4; i++)
	{
		const int levelID = 5001 + i;
		GJGameLevel* level = GameLevelManager::getInstance()->getMainLevel(levelID, true);
		const bool done = GameStatsManager::hasCompletedMainLevelID(levelID);
		// the first door is always open; the others once the level before is completed
		const bool unlocked = i == 0 || GameStatsManager::hasCompletedMainLevelID(levelID - 1);
		if (done) completed++;

		const char* frame = done ? "towerDoor_open_001.png" : unlocked ? "towerDoor_unlocked_001.png" : "towerDoor_locked_001.png";
		Sprite* doorSpr = Sprite::createWithSpriteFrameName(frame);
		MenuItemSpriteExtra* door = MenuItemSpriteExtra::create(doorSpr, [this](Node* n) { onDoor(n); });
		// GD: animation off (+0x198), colour on (+0x199)
		door->_animationEnabled = false;
		door->_colorEnabled = true;
		door->setTag(levelID);
		doorMenu->addChild(door);
		if (!done && !unlocked)
		{
			doorSpr->setColor(Color32(209, 229, 255));
			door->setEnabled(false);
		}
		// the menu is not in the floating node yet: convertToNodeSpace undoes only its own position
		door->setPosition(doorMenu->convertToNodeSpace(kDoorPos[i]));

		if (done)
		{
			// coins above a completed door
			const Vec2 base = kDoorPos[i] + Vec2(0.f, 32.f);
			for (int c = 1; c <= 3; c++)
			{
				const bool has = GameStatsManager::hasSecretCoin(level->getCoinKey(c));
				Sprite* coin = Sprite::createWithSpriteFrameName(has ? "GJ_coinsIcon_001.png" : "GJ_coinsIcon_gray_001.png");
				coin->setColor(has ? Color32(255, 255, 255) : Color32(225, 225, 225));
				coin->setScale(0.7f);
				floatNode->addChild(coin, 10);
				coin->setPosition(base + Vec2((float)(c - 2) * 20.f, c == 2 ? 8.f : 0.f));
			}
		}
	}

	// next-floor arrow
	Sprite* arrowSpr = Sprite::createWithSpriteFrameName("towerLockedArrow_001.png");
	_nextFloorButton = MenuItemSpriteExtra::create(arrowSpr, [this](Node* n) { onNextFloor(n); });
	doorMenu->addChild(_nextFloorButton);
	_nextFloorButton->setPosition(doorMenu->convertToNodeSpace(Vec2(-96.f, 108.f)));
	floatNode->addChild(doorMenu, 2);

	// torches
	for (int j = 0; j < 2; j++)
	{
		Sprite* torch = Sprite::createWithSpriteFrameName("towerTorchInner_001.png");
		floatNode->addChild(torch, 4);
		torch->setPosition(Vec2(j == 0 ? -195.f : 195.f, 4.f));
		LevelAreaLayer::addTorch(floatNode, torch->getPosition() + Vec2(0.f, 33.f), 2, 1.f, 4, true, 0, nullptr);
	}

	if (!returning)
	{
		floatNode->setScale(0.2f);
		floatNode->runAction(EaseExponentialOut::create(ScaleTo::create(1.f, 1.f)));
	}

	// online vault
	Sprite* lockSpr = Sprite::createWithSpriteFrameName("GJ_secretLock4_small_001.png");
	lockSpr->setOpacity(0);
	lockSpr->runAction(Sequence::create(DelayTime::create(0.5f), FadeTo::create(2.f, 200), nullptr));
	MenuItemSpriteExtra* vault = MenuItemSpriteExtra::create(lockSpr, [this](Node* n) { onOnlineVault(n); });
	buttonMenu->addChild(vault);
	vault->setPosition(buttonMenu->convertToNodeSpace(Vec2(OnlineUI::screenRight() - 22.f, 23.f)));

	// the room bobs
	floatNode->setPosition(floatNode->getPosition() + Vec2(0.f, -2.f));
	floatNode->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(2.f, Vec2(0.f, 4.f)), 2.f),
																EaseInOut::create(MoveBy::create(2.f, Vec2(0.f, -4.f)), 2.f), nullptr)));

	runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this]() { tryResumeTowerMusic(); }), nullptr));

	// info button
	Sprite* infoSpr = CCSpriteGrayscale::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setOpacity(0);
	infoSpr->setScale(0.8f);
	infoSpr->runAction(Sequence::create(DelayTime::create(0.1f), FadeTo::create(1.f, 200), nullptr));
	MenuItemSpriteExtra* info = MenuItemSpriteExtra::create(infoSpr, [this](Node* n) { onInfo(n); });
	buttonMenu->addChild(info);
	info->setPosition(buttonMenu->convertToNodeSpace(Vec2(OnlineUI::screenRight() - 20.f, OnlineUI::screenTop() - 20.f)));

	// all four completed: the arrow shows, after Scratch's dialog the first time (UGV 33)
	bool hideArrow = completed < 4;
	if (completed == 4 && !GameStatsManager::getUGV("33"))
	{
		_enteringLevel = true;
		runAction(Sequence::create(DelayTime::create(1.f), CallFunc::create([this]() { showFloor1CompleteDialog(); }), nullptr));
		hideArrow = true;
	}
	if (hideArrow)
	{
		_nextFloorButton->setEnabled(false);
		_nextFloorButton->setVisible(false);
	}
	return true;
}

// 0x3e0800
void LevelAreaInnerLayer::onNextFloor(Node*)
{
	if (_enteringLevel) return;
	AlertLayer::create("Locked", "The Tower Second Floor is...\n<cg>Coming Soon</c>", "OK", 250.f, nullptr)->show();
}

// 0x3e0900
void LevelAreaInnerLayer::showFloor1CompleteDialog()
{
	GameStatsManager::setUGV("33", true);
	const Color32 white(255, 255, 255, 255);
	Vector<DialogObject*> lines;
	lines.pushBack(DialogObject::create("Scratch", "Where have you been?!\nI've been looking everywhere for you!", 14, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "<co>You really shouldn't be poking around here.</c>", 11, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "Never know what you could find.\n<d050><co>Or who<d010>.<d010>.<d010>.</c>", 13, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "<cl><d010>.<d010>.<d010>.<d050> I thought this was a simple cube</c> <cl>game.</c>", 26, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", ".<d010>.<d010>.", 8, 1.f, false, white));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	if (!dialog) return;
	Director::getInstance()->getRunningScene()->addChild(dialog, 1000);
	dialog->_delegate = this;
	const Size win = Director::getInstance()->getCanvasSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// 0x3e0ee0
void LevelAreaInnerLayer::dialogClosed(DialogLayer*)
{
	_enteringLevel = false;
	Node* image = _nextFloorButton->getNormalImage();
	image->setOpacity(0);
	image->runAction(FadeIn::create(1.f));
	_nextFloorButton->setEnabled(true);
	_nextFloorButton->setVisible(true);
}

// 0x3e0f60: music credits
void LevelAreaInnerLayer::onInfo(Node*)
{
	const std::vector<CCURLObject> credits = {
		{"Kevin MacLeod", "https://www.youtube.com/channel/UCSZXFhRIx6b0dFX3xS8L1yQ"},
		{"Sebaravila", "https://www.youtube.com/channel/UCz8jlAFDvKO9GkdfiltHdxA"},
		{"Cyberwave Orchestra", "https://cyberwaveorchestra.com"},
		{"Daniel Carl", "https://danielcarlcomposer.de"},
		{"Boom Kitty", "https://www.youtube.com/channel/UCwHQ93ecuoQne93sgY-x8Nw"},
		{"Skyth", "https://linktr.ee/Skyth"},
	};
	URLViewLayer* layer = URLViewLayer::create("Music Credits", credits);
	if (!layer) return;
	addChild(layer, 100);
	layer->showLayer(false);
}

// 0x3e1450
void LevelAreaInnerLayer::tryResumeTowerMusic()
{
	GameManager::getInstance()->fadeInMusic("tower01.mp3");
}

// 0x3e14f0
void LevelAreaInnerLayer::onDoor(Node* sender)
{
	if (_enteringLevel) return;
	_enteringLevel = true;
	_levelID = sender->getTag();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f, 1.f);
	LayerColor* shade = LayerColor::create(Color32(0, 0, 0, 0));
	addChild(shade, 90);
	shade->runAction(FadeIn::create(0.5f));

	// FMODAudioEngine::fadeOutMusic 0x654a0
	const int musicID = GameManager::getInstance()->_menuMusicID;
	if (musicID != -1)
	{
		const float start = GameToolbox::kMusicGain * GameManager::getInstance()->_bgVolume;
		auto elapsed = std::make_shared<float>(0.f);
		schedule([musicID, start, elapsed](float dt) {
			*elapsed += dt;
			const float t = std::min(*elapsed / 0.5f, 1.f);
			AudioEngine::setVolume(musicID, start * (1.f - t));
		}, "fadeOutMusic");
	}

	runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([this]() { playStep1(); }), nullptr));
}

// 0x3e16c0
void LevelAreaInnerLayer::playStep1()
{
	GameManager::getInstance()->_sceneEnum = 15;
	_exiting = true;
	GJGameLevel* level = GameLevelManager::getInstance()->getMainLevel(_levelID, true);
	level->_levelString = LocalLevelManager::sharedState()->getMainLevelString(_levelID);

	// the level song plays on its own voice here, so stop the faded menu music
	unschedule("fadeOutMusic");
	GameManager* gm = GameManager::getInstance();
	if (gm->_menuMusicID != -1)
	{
		AudioEngine::stop(gm->_menuMusicID);
		gm->_menuMusicID = -1;
	}

	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, PlayLayer::scene(level, false, false)));
}

// 0x3e1800: the Wraith's vault
void LevelAreaInnerLayer::onOnlineVault(Node*)
{
	Scene* scene = Scene::create();
	if (SecretLayer5* layer = SecretLayer5::create()) scene->addChild(layer);
	Director::getInstance()->replaceScene(TransitionFade::create(1.f, scene));
}

// 0x3e19e0
void LevelAreaInnerLayer::onBack(Node*)
{
	if (_enteringLevel) return;
	_keypadEnabled = false;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelAreaLayer::scene()));
}

// 0x3e1a90
void LevelAreaInnerLayer::keyBackClicked()
{
	if (!_keypadEnabled) return;
	if (_enteringLevel) return;
	_keypadEnabled = false;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelAreaLayer::scene()));
}

// 0x3e1a40: TowerSheet is unloaded only when leaving for a level
void LevelAreaInnerLayer::onExit()
{
	Layer::onExit();
	if (_exiting)
	{
		SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString("TowerSheet.plist"));
		Director::getInstance()->getTextureCache()->removeTextureForKey(GameToolbox::getTextureString("TowerSheet.png"));
	}
}
