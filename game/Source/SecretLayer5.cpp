#include "SecretLayer5.h"
#include "GameToolbox/rand.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <random>

#include "CCSpriteGrayscale.h"
#include "CircleWave.h"
#include "DialogLayer.h"
#include "GDMenu.h"
#include "GDParticleSystem.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GetGJRewards.h"
#include "LevelAreaInnerLayer.h"
#include "LevelAreaLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MusicDownloadManager.h"
#include "OnlineUI.h"
#include "RewardUnlockLayer.h"
#include "TextArea.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	constexpr const char* kFirstVisitUGV = "38";

	// the Wraith's lines, as SFX ids
	constexpr int kWraithSFX[17] = {22427, 22608, 22594, 22595, 22461, 22471, 22585, 22584, 22513,
									22587, 22588, 22589, 22592, 22487, 22539, 22327, 22349};

	// 0x588f30
	std::string wraithMessage(int sfxID)
	{
		switch (sfxID)
		{
		case 22327: return "Fascinating";
		case 22349: return "I will have my revenge";
		case 22427: return "All shall be revealed";
		case 22461: return "Fear The Undead";
		case 22471: return "I can sense your presence";
		case 22487: return "Your efforts<d100> so amusing";
		case 22513: return "Speak quickly";
		case 22539: return "Why<d040> have I<d080> been summoned?";
		case 22584: return "It is<d060> a secret...";
		case 22585: return "Leave<d020> this<d020> place";
		case 22587: return "There is<d020> no<d020> way<d020> out";
		case 22588: return "Time<d060> is running out";
		case 22589: return "Why<d040> are you here?";
		case 22592: return "You<d020> have<d040> no<d030> power<d010> here";
		case 22594: return "Come<d040> closer...";
		case 22595: return "Darkness...";
		case 22607: return "You again";
		case 22608: return "Always<d050> here...";
		default: return "...";
		}
	}

	// MSVC RAND_MAX
	float rand01() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }

	void playSFX(int sfxID, float speed, float volume)
	{
		const std::string path = MusicDownloadManager::getInstance()->existingSFXPath(sfxID);
		if (path.empty())
			return;
		GameToolbox::playEffect(path, volume, speed);
	}

	// libstdc++'s shuffle order differs from GD's MSVC one
	void shuffleSFX(std::vector<int>& v)
	{
		std::mt19937 engine((unsigned)GameToolbox::crand());
		std::shuffle(v.begin(), v.end(), engine);
	}

	// LoadingCircleSprite::fadeInCircle (0x78ca0)
	void fadeInCircle(Sprite* circle, float duration, float opacity)
	{
		circle->stopActionByTag(0);
		circle->setVisible(true);
		auto fade = FadeTo::create(duration, (uint8_t)(int)opacity);
		fade->setTag(0);
		circle->runAction(fade);
	}
}

SecretLayer5* SecretLayer5::create()
{
	auto* layer = new (std::nothrow) SecretLayer5();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// 0x588de0
SecretLayer5::~SecretLayer5()
{
	auto glm = GameLevelManager::getInstance();
	if (glm->_onlineRewardDelegate == this)
		glm->_onlineRewardDelegate = nullptr;
}

// 0x5896a0
bool SecretLayer5::init()
{
	if (!Layer::init())
		return false;

	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("SecretSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("SecretSheet.plist"));
	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("TowerSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("TowerSheet.plist"));

	GameManager::getInstance()->fadeInMusic("secretLoop04.ogg");

	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK) keyBackClicked();
	});

	const Size win = Director::getInstance()->getVisibleSize();

	_soundEffects.assign(std::begin(kWraithSFX), std::end(kWraithSFX));
	GameToolbox::csrand((unsigned)std::time(nullptr));
	shuffleSFX(_soundEffects);

	_background = Sprite::create("GJ_gradientBG.png");
	_background->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(_background, -3);
	_background->setScaleX((win.width + 10.f) / _background->getTextureRect().size.width);
	_background->setScaleY((win.height + 10.f) / _background->getTextureRect().size.height);
	_background->setPosition(Vec2(-5.f, -5.f));
	_background->setColor(Color32(29, 14, 47));

	const Vec2 inputPos(win.width * 0.5f, win.height * 0.5f + 55.f);

	_messageLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	addChild(_messageLabel);
	_messageLabel->setPosition(inputPos + Vec2(0.f, 43.f));
	_messageLabel->setString(" ");
	GameToolbox::limitLabelWidth(_messageLabel, 320.f, 0.6f, 0.f);

	_inputBackground = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	_inputBackground->setContentSize(Size(200.f, 40.f));
	addChild(_inputBackground, -2);
	_inputBackground->setPosition(inputPos);
	_inputBackground->setColor(Color32(0, 0, 0));
	_inputBackground->setOpacity(100);   // after the colour: setColor(Color32) also sets the alpha

	_textInput = GDTextInput::create(180.f, 50.f, "...", "bigFont.fnt");
	addChild(_textInput, 20);
	_textInput->onOpened = [this](GDTextInput*) { textInputOpened(); };
	_textInput->onClosed = [this](GDTextInput*) { textInputClosed(); };
	_textInput->setPosition(inputPos);
	_textInput->setMaxLabelScale(0.7f);
	_textInput->setMaxLabelWidth(180.f);
	_textInput->setCharLimit(100);
	_textInput->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
	updateSearchLabel("");

	MenuItemSpriteExtra* back = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	back->setSizeMult(1.5f);
	GDMenu* menu = GDMenu::createWithItems({back});
	addChild(menu, 1);
	menu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back hint not ported

	// a CCSpriteWithHue in GD (hue shift not ported)
	_wraithSprite = Sprite::createWithSpriteFrameName("GJ_secretLock4_001.png");
	_wraithGraySprite = CCSpriteGrayscale::createWithSpriteFrameName("GJ_secretLock4_001.png");
	_wraithGraySprite->setColor(Color32(200, 100, 255));
	_wraithSprite->addChild(_wraithGraySprite, 1);
	_wraithGraySprite->setOpacity(0);
	_wraithGraySprite->setPosition(_wraithSprite->convertToNodeSpace(Vec2(0.f, 0.f)));

	_eyesSprite = Sprite::createWithSpriteFrameName("GJ_secretLock4_eyes_001.png");
	_eyesSprite->setBlendFunc(GameToolbox::getBlending());
	_wraithSprite->addChild(_eyesSprite, 2);
	_eyesSprite->setPosition(_wraithSprite->convertToNodeSpace(Vec2(0.f, 0.f)));
	_eyesSprite->setOpacity(0);

	// GD also creates one unused GJ_secretLock2_2_001 sprite
	Node* lockNode = Node::create();
	_lockSprite = Sprite::createWithSpriteFrameName("GJ_secretLock2_2_001.png");
	lockNode->addChild(_lockSprite, -1);
	_wraithSprite->addChild(lockNode, -2);
	lockNode->setPosition(_wraithSprite->convertToNodeSpace(Vec2(0.f, -30.f)));
	_lockSprite->setPosition(Vec2(0.f, 25.f));
	_lockSprite->setColor(Color32(110, 71, 153));

	// GD scales the item, not the sprite
	_wraithSprite->setScale(1.2f);
	_wraithButton = MenuItemSpriteExtra::create(_wraithSprite, [this](Node*) { onSubmit(); });
	_wraithButton->useGDItemScale();
	menu->addChild(_wraithButton);
	_wraithButton->setPosition(menu->convertToNodeSpace(Vec2(win.width * 0.5f, win.height * 0.5f - 25.f)));
	_wraithButton->setSizeMult(0.7f);

	_circleSprite = Sprite::create(GameToolbox::getTextureString("loadingCircle.png"));
	_circleSprite->setBlendFunc(GameToolbox::getBlending());
	_circleSprite->runAction(RepeatForever::create(RotateBy::create(1.f, 0.5f * 360.f)));
	_circleSprite->setScale(0.5f);
	addChild(_circleSprite, 28);
	_circleSprite->setPosition(inputPos);
	_circleSprite->setBlendFunc(GameToolbox::getBlending());
	_circleSprite->setColor(Color32(200, 100, 255));
	_circleSprite->setOpacity(0);   // after the colour: setColor(Color32) sets opacity too

	_messageArea = TextArea::create(" ", "gjFont19.fnt", 1.f, 533.33331f, Vec2(0.5f, 1.f), 20.f, false);
	_messageArea->setAnchorPoint(Vec2(0.5f, 0.5f));
	_messageArea->setScale(0.75f);
	addChild(_messageArea, 3);
	_messageArea->setPosition(inputPos + Vec2(0.f, 60.f));

	for (int i = 0; i < 2; i++)
	{
		Sprite* inner = Sprite::createWithSpriteFrameName("towerTorchInner_001.png");
		inner->setColor(Color32(120, 90, 153));
		addChild(inner, 4);
		inner->setPosition(Vec2((float)(i == 0 ? -195 : 195) + win.width * 0.5f, win.height * 0.5f + 4.f));
		Vector<Node*> nodes;
		LevelAreaLayer::addTorch(this, inner->getPosition() + Vec2(0.f, 33.f), 2, 1.f, 4, true, 1, &nodes);
		if (nodes.size() >= 2)
		{
			_torchFires.pushBack(nodes.at(0));
			_torchFires.pushBack(nodes.at(1));
		}
	}

	scheduleUpdate();
	GameLevelManager::getInstance()->_onlineRewardDelegate = this;

	// first visit
	if (!GameStatsManager::getUGV(kFirstVisitUGV))
	{
		_uiLocked = true;
		runAction(Sequence::create(DelayTime::create(1.2f), CallFunc::create([this] { showFirstDialog(); }), nullptr));
		_textInput->setTouchEnabled(false);
	}
	return true;
}

// 0x58a880
void SecretLayer5::fadeInSubmitMessage()
{
	_messageArea->setString(wraithMessage(_soundEffects[_chatIndex]));
	for (Label* line : _messageArea->getLines())
		for (int i = 0; i < line->getStringLength(); i++)
		{
			const int r = (int)(rand01() * 25.f + 150.f);
			if (auto glyph = line->getLetter(i))
				glyph->setColor(Color32((uint8_t)r, 0, 255));
		}
	const float t = _messageArea->fadeInCharacters(0.6f, 0.06f, false, 1);
	runAction(Sequence::create(DelayTime::create(t + 0.6f), CallFunc::create([this] { fadeOutMessage(); }), nullptr));
}

// 0x58aa50
void SecretLayer5::fadeOutMessage()
{
	_messageArea->fadeInCharacters(0.6f, 0.06f, true, 0);
}

// 0x58aa80
void SecretLayer5::animateHead()
{
	playSFX(_soundEffects[_chatIndex], 1.f, 0.7f);

	runAction(Sequence::create(EaseInOut::create(ActionTween::create(1.35f, "1", 0.f, 25.f), 2.f), DelayTime::create(0.45f),
							   EaseInOut::create(ActionTween::create(1.35f, "1", 25.f, 0.f), 2.f), nullptr));

	_eyesSprite->stopAllActions();
	_eyesSprite->setColor(Color32(255, 255, 255));
	_eyesSprite->setOpacity(0);
	_eyesSprite->runAction(Sequence::create(EaseInOut::create(FadeTo::create(1.35f, 175), 2.f), DelayTime::create(0.45f),
											EaseInOut::create(FadeTo::create(1.62f, 0), 2.f), nullptr));

	_wraithGraySprite->setColor(Color32(200, 100, 255, _wraithGraySprite->getOpacity()));   // keeps the opacity (ccColor3B setColor)
	_wraithGraySprite->runAction(
		Sequence::create(DelayTime::create(0.72f), EaseInOut::create(FadeTo::create(2.7f, 255), 1.6f), nullptr));

	_lockSprite->stopAllActions();
	_lockSprite->runAction(Sequence::create(EaseInOut::create(TintTo::create(1.35f, 165, 71, 183), 2.f), DelayTime::create(0.045f),
											EaseInOut::create(TintTo::create(1.35f, 49, 31, 68), 2.f), nullptr));

	_background->runAction(Sequence::create(EaseInOut::create(TintTo::create(1.35f, 50, 14, 50), 2.f),
											EaseInOut::create(TintTo::create(1.8f, 29, 14, 47), 2.f), nullptr));
}

void SecretLayer5::updateTweenAction(float value, std::string_view key)
{
	if (key == "1")
		updateTweenActionInt(value, 1);
}

// 0x58ae40: the Wraith's hue (hue shift not ported)
void SecretLayer5::updateTweenActionInt(float value, int tag)
{
	if (tag != 1)
		return;
	while (value < 0.f)
		value += 360.f;
	_hue = value / 360.f * 6.2831855f;
}

// 0x58ae90: after onSubmit's 4 s delay
void SecretLayer5::submitDelayFinished()
{
	_loading = false;
	if (_rewardStatus != 0)
		handleSecretResponse();
}

// 0x58aeb0
void SecretLayer5::handleSecretResponse()
{
	fadeInCircle(_circleSprite, 0.5f, 0.f);
	_wraithButton->setEnabled(true);
	if (_rewardStatus == 1)
	{
		showSuccessAnimation();
	}
	else
	{
		showFailAnimation();
		showTextInput();
	}
}

// 0x58af10
void SecretLayer5::showFailAnimation()
{
	_wraithGraySprite->setColor(Color32(255, 100, 200, _wraithGraySprite->getOpacity()));
	_wraithGraySprite->stopAllActions();
	_wraithGraySprite->runAction(
		Sequence::create(DelayTime::create(0.8f), EaseInOut::create(FadeTo::create(1.8f, 0), 2.f), nullptr));

	_eyesSprite->stopAllActions();
	_eyesSprite->setColor(Color32(255, 0, 0));
	_eyesSprite->setOpacity(0);
	_eyesSprite->runAction(Sequence::create(EaseInOut::create(FadeTo::create(0.01f, 255), 2.f), DelayTime::create(0.2f),
											EaseInOut::create(FadeTo::create(2.2f, 0), 2.f), nullptr));

	// the shake
	_wraithSprite->runAction(Sequence::create(MoveBy::create(0.f, Vec2(3.f, 0.f)), MoveBy::create(0.f, Vec2(-3.f, 0.f)),
											  MoveBy::create(0.05f, Vec2(3.f, 0.f)), MoveBy::create(0.05f, Vec2(-3.f, 0.f)),
											  MoveBy::create(0.06f, Vec2(2.f, 0.f)), MoveBy::create(0.06f, Vec2(-2.f, 0.f)), nullptr));

	playSFX(2306, 0.8f, 1.f);
	{
		const float volume = rand01() * 0.3f + 0.4f;
		const float speed = rand01() * 0.3f + 0.8f;
		playSFX(12918, speed, volume);
	}

	// the lock's node swings
	_lockSprite->getParent()->runAction(Sequence::create(
		EaseOut::create(RotateBy::create(0.125f, 6.f), 1.8f), EaseInOut::create(RotateBy::create(0.25f, -12.f), 1.8f),
		EaseInOut::create(RotateBy::create(0.275f, 11.4f), 1.8f), EaseInOut::create(RotateBy::create(0.3f, -10.2f), 1.8f),
		EaseInOut::create(RotateBy::create(0.35f, 9.f), 1.8f), EaseInOut::create(RotateBy::create(0.425f, -7.2f), 1.8f),
		EaseInOut::create(RotateBy::create(0.275f, 3.f), 2.f), nullptr));
	_lockSprite->setColor(Color32(88, 28, 61));
	_lockSprite->runAction(
		Sequence::create(DelayTime::create(0.6f), EaseInOut::create(TintTo::create(2.2f, 110, 71, 153), 1.8f), nullptr));
}

// 0x58b540
void SecretLayer5::showSuccessAnimation()
{
	_uiLocked = true;
	const Size win = Director::getInstance()->getVisibleSize();

	_wraithGraySprite->setColor(Color32(175, 255, 175, _wraithGraySprite->getOpacity()));
	_wraithGraySprite->stopAllActions();
	_wraithGraySprite->runAction(
		Sequence::create(DelayTime::create(0.8f), EaseInOut::create(FadeTo::create(1.8f, 0), 2.f), nullptr));

	_eyesSprite->stopAllActions();
	_eyesSprite->setColor(Color32(50, 255, 50));
	_eyesSprite->setOpacity(0);
	_eyesSprite->runAction(Sequence::create(EaseInOut::create(FadeTo::create(0.01f, 255), 2.f), DelayTime::create(0.2f),
											EaseInOut::create(FadeTo::create(2.2f, 0), 2.f), nullptr));

	_wraithSprite->runAction(Sequence::create(MoveBy::create(0.f, Vec2(5.f, 0.f)), MoveBy::create(0.f, Vec2(-5.f, 0.f)),
											  MoveBy::create(0.05f, Vec2(5.f, 0.f)), MoveBy::create(0.05f, Vec2(-5.f, 0.f)),
											  MoveBy::create(0.06f, Vec2(2.f, 0.f)), MoveBy::create(0.06f, Vec2(-2.f, 0.f)), nullptr));
	_wraithSprite->runAction(Sequence::create(DelayTime::create(0.05f), EaseOut::create(ScaleTo::create(0.2f, 1.5f), 1.8f),
											  DelayTime::create(0.15f), EaseInOut::create(ScaleTo::create(1.2f, 1.2f), 2.f), nullptr));

	// CCLightning (0x48270)
	if (auto bolt = Lightning::create(Vec2(0.f, -win.height * 0.5f - 25.f), Color32(0, 255, 0), 5.f, 0.5f))
	{
		bolt->setLightningOpacity(1.f);
		bolt->setPosition(Vec2(win.width * 0.5f, win.height + 10.f));
		addChild(bolt, 0);
	}

	auto flash = LayerColor::create(Color32(150, 150, 100, 50));
	flash->setBlendFunc(BlendFunc::ADDITIVE);
	addChild(flash, 10);
	flash->runAction(Sequence::create(DelayTime::create(0.08f), Blink::create(0.12f, 1),
									  CallFunc::create([flash] { flash->removeFromParent(); }), nullptr));

	_background->runAction(Sequence::create(EaseInOut::create(TintTo::create(0.3f, 29, 42, 47), 2.f), DelayTime::create(0.1f),
											EaseInOut::create(TintTo::create(0.8f, 29, 14, 47), 2.f), nullptr));

	playSFX(1254, 0.8f, 1.f);
	playSFX(7636, rand01() * 0.2f + 0.9f, 0.8f);
	playSFX(1277, rand01() * 0.3f + 0.8f, 1.f);
	playSFX(20986, rand01() * 0.3f + 0.8f, 1.f);

	_lockSprite->setColor(Color32(44, 56, 61));
	_lockSprite->runAction(
		Sequence::create(DelayTime::create(0.6f), EaseInOut::create(TintTo::create(2.2f, 110, 71, 153), 1.8f), nullptr));

	// the torch fires flash green
	for (ssize_t i = 0; i < _torchFires.size(); i++)
	{
		Node* fire = _torchFires.at(i);
		const Color32 c = fire->getColor();
		fire->runAction(Sequence::create(EaseInOut::create(TintTo::create(0.2f, (i & 1) ? 150 : 0, 255, 0), 2.f),
										 EaseInOut::create(TintTo::create(1.2f, c.r, c.g, c.b), 2.f), nullptr));
	}

	runAction(Sequence::create(DelayTime::create(0.3f), CallFunc::create([this] { playWinSFX(); }), nullptr));
	runAction(Sequence::create(DelayTime::create(1.f), CallFunc::create([this] { claimOnlineReward(); }), nullptr));
}

// 0x58bfa0
void SecretLayer5::playWinSFX()
{
	playSFX(20982, 1.f, 0.7f);
}

// 0x58c070
void SecretLayer5::claimOnlineReward()
{
	if (!GameStatsManager::isSpecialChestUnlocked(_chestID))
	{
		if (GJRewardItem* item = GameStatsManager::unlockOnlineChest(_chestID))
		{
			auto layer = RewardUnlockLayer::create(item->_rewardType, nullptr);
			getParent()->addChild(layer, getLocalZOrder() + 1);
			layer->showCollectReward(item);
			runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([this] { rewardLayerShown(); }), nullptr));
			return;
		}
	}
	_uiLocked = false;
	showTextInput();
}

// 0x58c290
void SecretLayer5::rewardLayerShown()
{
	_uiLocked = false;
	showTextInput();
}

// 0x58c2a0
void SecretLayer5::onlineRewardStatusFinished(std::string key)
{
	if (GameStatsManager::specialChestForKey(key) && !GameStatsManager::isSpecialChestUnlocked(key))
	{
		_rewardStatus = 1;
		_chestID = key;
		if (!_loading)
			handleSecretResponse();
		return;
	}
	onlineRewardStatusFailed();
}

// 0x58c420
void SecretLayer5::onlineRewardStatusFailed()
{
	_rewardStatus = 2;
	_chestID = "";
	if (!_loading)
		handleSecretResponse();
}

// 0x58c470
void SecretLayer5::showTextInput()
{
	_textInput->setTouchEnabled(true);
	_textInput->setVisible(true);
	_inputBackground->stopAllActions();
	_inputBackground->runAction(FadeTo::create(1.2f, 100));
}

// 0x58c4e0: the reply shows no sooner than 4 s later
void SecretLayer5::onSubmit()
{
	if (_loading || _uiLocked)
		return;
	_rewardStatus = 0;
	_chestID = "";
	_loading = true;

	const std::string code = _textInput->getString();
	_textInput->setString("");
	_textInput->setDisplayText(" ");

	{
		const int sfx = rand01() <= 0.5f ? 9983 : 9982;
		const float speed = rand01() * 0.1f + 0.9f;
		playSFX(sfx, speed, 0.5f);
	}

	{
		GDParticleStruct d;
		GDParticleSystem::particleStringToStruct(
			"40a0.21a0.81a0.2a180a90a10a12a6a90a12a0a0a0a0a0a0a25a10a0a10a0a0a0.815686a0a1a0a1a0a4a1a0a0a0.733333a0a0a0a1a0a1a0a0a0a0.2a"
			"0a0a0a0a0a0a0a0a2a1a1a0a0a26a0a0a0a0a0a0a0a0a0a0a0a0a0a0",
			d);
		if (auto particles = GDParticleSystem::particleFromStruct(d, nullptr))
		{
			addChild(particles, 30);
			particles->setPosition(_textInput->getPosition() + Vec2(0.f, 0.f));
		}
	}

	// past the end: reshuffled, never starting with the last line
	const int old = _chatIndex;
	_chatIndex = old + 1;
	if (old + 1 > (int)_soundEffects.size() - 1)
	{
		const int last = _soundEffects[old];
		shuffleSFX(_soundEffects);
		_chatIndex = 0;
		if (_soundEffects[0] == last)
			_chatIndex = 1;
	}
	runAction(Sequence::create(DelayTime::create(0.3f), CallFunc::create([this] { fadeInSubmitMessage(); }), nullptr));
	runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this] { animateHead(); }), nullptr));

	_textInput->setTouchEnabled(false);
	_textInput->detach();
	_textInput->setVisible(false);
	_inputBackground->stopAllActions();
	_inputBackground->runAction(FadeTo::create(0.5f, 0));
	fadeInCircle(_circleSprite, 0.8f, 150.f);
	_wraithButton->setEnabled(false);

	GameLevelManager::getInstance()->getGJSecretReward(code);
	runAction(Sequence::create(DelayTime::create(4.f), CallFunc::create([this] { submitDelayFinished(); }), nullptr));
}

// 0x58cc70
void SecretLayer5::textInputOpened()
{
	if (_textInput->getString().empty())
		_textInput->setDisplayText(" ");
}

// 0x58cdd0
void SecretLayer5::textInputClosed()
{
	updateSearchLabel(_textInput->getString());
}

// 0x58ceb0
void SecretLayer5::updateSearchLabel(const std::string& text)
{
	Label* label = _textInput->getTextLabel();
	Color32 color(255, 255, 255);
	if (text.empty() || text == "...")
	{
		_textInput->setDisplayText("...");
		color = Color32(108, 153, 216);
	}
	if (label)
		label->setColor(color);
}

// 0x58d1d0
void SecretLayer5::showFirstDialog()
{
	GameStatsManager::setUGV(kFirstVisitUGV, true);
	const Color32 white(255, 255, 255);
	Vector<DialogObject*> lines;
	lines.pushBack(DialogObject::create(
		"The Wraith", "<cl>Great...</c><d020> Just what I needed.<d050>\nAnother visitor to my <cr>prison</c>.", 54, 1.f, true, white));
	lines.pushBack(DialogObject::create(
		"The Wraith", "Must be my lucky day...<d040> <cg>or yours</c>.\n<d050><cl>I don't really have days anymore.</c>", 53, 1.f,
		false, white));
	lines.pushBack(DialogObject::create(
		"The Wraith", "I wasn't always like this,<d015> you know.\n<d050>I used to be something,<d040> <co>greater</c><d010>.<d015>.<d020>.",
		55, 1.f, false, white));
	lines.pushBack(DialogObject::create("The Wraith", "Now instead,<d030> I get to listen to you.\n<d050><cl>What a treat...</c>",
										53, 1.f, false, white));
	lines.pushBack(DialogObject::create("The Wraith", "<cg>Go on</c>, <d030><co>or don't</c>.\n<d050>Not like I can stop you.", 56,
										1.f, false, white));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	const Size win = Director::getInstance()->getVisibleSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateIn(2);
	_uiLocked = false;
	_textInput->setTouchEnabled(true);
}

// 0x58d820
void SecretLayer5::onBack()
{
	if (_uiLocked)
		return;
	_textInput->detach();
	_keypadEnabled = false;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelAreaInnerLayer::scene(true)));
	_exiting = true;
}

// 0x58d8a0
void SecretLayer5::keyBackClicked()
{
	onBack();
}
