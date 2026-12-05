#include "LevelPage.h"
#include "ODEnv.h"
#include "GameManager.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "AlertLayer.h"
#include "BoomScrollLayer.h"
#include "CircleWave.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameStatsManager.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/log.h"
#include "GameToolbox/rand.h"
#include "LevelAreaLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuLayer.h"
#include "PlayLayer.h"
#include "SecretLayer4.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"
#include "fmt/printf.h"

USING_NS_AX;

bool LevelPage::s_didClick = false;
bool LevelPage::replacingScene = false;

namespace
{
	// CCMenuItemSpriteExtra as GD runs it (:34566): the press animation scales the ITEM, not the sprite, so the
	// sprite's own actions (The Tower door's bob) are left alone.
	class GDItem : public MenuItemSpriteExtra
	{
	public:
		GDItem(Node* sprite, std::function<void(Node*)> cb) : MenuItemSpriteExtra("", sprite, std::move(cb)) {}

		static GDItem* create(Node* sprite, std::function<void(Node*)> cb, bool animation = true, bool color = false)
		{
			auto ret = new (std::nothrow) GDItem(sprite, std::move(cb));
			if (ret && ret->init())
			{
				ret->autorelease();
				ret->_animationEnabled = animation;
				ret->_colorEnabled = color;
				// CCMenuItemSpriteExtra::init: the item takes the sprite's scaled size
				const Vec2 s(sprite->getContentSize().width * sprite->getScaleX(), sprite->getContentSize().height * sprite->getScaleY());
				ret->setContentSize(s);
				sprite->setPosition(s * 0.5f);
				return ret;
			}
			AX_SAFE_DELETE(ret);
			return nullptr;
		}

		void selected() override
		{
			if (!isEnabled())
				return;
			MenuItem::selected();
			if (_colorEnabled)
				if (auto s = dynamic_cast<Sprite*>(m_pSprite))
					s->setColor(Color32(200, 200, 200, s->getOpacity()));
			if (_animationEnabled)
			{
				stopActionByTag(0);
				auto a = EaseBounceOut::create(ScaleTo::create(0.3f, _baseScale * m_fScaleMult));
				a->setTag(0);
				runAction(a);
			}
		}

		void unselected() override
		{
			if (!isEnabled())
				return;
			MenuItem::unselected();
			if (_colorEnabled)
				if (auto s = dynamic_cast<Sprite*>(m_pSprite))
					s->setColor(Color32(255, 255, 255, s->getOpacity()));
			if (_animationEnabled)
			{
				stopActionByTag(0);
				auto a = EaseBounceOut::create(ScaleTo::create(0.4f, _baseScale));
				a->setTag(0);
				runAction(a);
			}
		}

		void activate() override
		{
			if (!isEnabled())
				return;
			stopAllActions();
			if (_animationEnabled)
				Node::setScale(_baseScale);
			if (m_fCallback)
				m_fCallback(this);
		}

		bool _animationEnabled = true;   // +320
		bool _colorEnabled = false;      // +321
		float _baseScale = 1.f;          // +316
	};

	// GameToolbox::particleFromString (:44862 + :43927); missing tokens read as 0
	ParticleSystemQuad* particleFromString(const std::string& str)
	{
		std::vector<std::string> t;
		size_t a = 0;
		while (true)
		{
			size_t b = str.find('a', a);
			t.push_back(str.substr(a, b == std::string::npos ? std::string::npos : b - a));
			if (b == std::string::npos)
				break;
			a = b + 1;
		}
		while (t.size() < 72)
			t.push_back("0");
		auto I = [&](int i) { return (float)std::atoi(t[i].c_str()); };
		auto F = [&](int i) { return (float)std::atof(t[i].c_str()); };
		const int total = std::atoi(t[0].c_str());
		if (total <= 0)
			return nullptr;
		auto ps = ParticleSystemQuad::createWithTotalParticles(total);
		if (!ps)
			return nullptr;
		ps->setDuration(F(1));
		ps->setLife(F(2));
		ps->setLifeVar(F(3));
		ps->setEmissionRate(I(4));
		ps->setAngle(I(5));
		ps->setAngleVar(I(6));
		const bool radius = std::atoi(t[51].c_str()) == 1;
		ps->setEmitterMode(radius ? ParticleSystem::Mode::RADIUS : ParticleSystem::Mode::GRAVITY);
		if (radius)
		{
			ps->setStartRadius(I(45));
			ps->setStartRadiusVar(I(46));
			ps->setEndRadius(I(47));
			ps->setEndRadiusVar(I(48));
			ps->setRotatePerSecond(I(49));
			ps->setRotatePerSecondVar(I(50));
		}
		else
		{
			ps->setSpeed(I(7));
			ps->setSpeedVar(I(8));
			ps->setGravity({I(11), I(12)});
			ps->setRadialAccel(I(13));
			ps->setRadialAccelVar(I(14));
			ps->setTangentialAccel(I(15));
			ps->setTangentialAccelVar(I(16));
			ps->setRotationIsDir(std::atoi(t[55].c_str()) != 0);
		}
		ps->setPosVar({I(9), I(10)});
		ps->setStartSize(I(17));
		ps->setStartSizeVar(I(18));
		ps->setStartSpin(I(19));
		ps->setStartSpinVar(I(20));
		ps->setStartColor({F(21), F(23), F(25), F(27)});
		ps->setStartColorVar({F(22), F(24), F(26), F(28)});
		ps->setEndSize(I(29));
		ps->setEndSizeVar(I(30));
		ps->setEndSpin(I(31));
		ps->setEndSpinVar(I(32));
		ps->setEndColor({F(33), F(35), F(37), F(39)});
		ps->setEndColorVar({F(34), F(36), F(38), F(40)});
		const int pt = std::atoi(t[52].c_str());
		ps->setPositionType(pt == 0 ? ParticleSystem::PositionType::FREE
							: pt == 1 ? ParticleSystem::PositionType::RELATIVE
									  : ParticleSystem::PositionType::GROUPED);
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("particle_{:02d}_001.png", std::atoi(t[57].c_str()))))
			ps->setDisplayFrame(f);
		ps->setBlendAdditive(std::atoi(t[53].c_str()) != 0);
		if (F(41) > 0.f || F(42) > 0.f)
		{
			ps->setSpawnFadeIn(F(41));
			ps->setSpawnFadeInVar(F(42));
		}
		ps->setGDFadeOut(F(43), F(44));
		return ps;
	}

	std::string bigFont() { return GameToolbox::getTextureString("bigFont.fnt"); }

	Label* makeLabel(const std::string& text)
	{
		return Label::createWithBMFont(bigFont(), text);
	}
}

// ---------------------------------------------------------------------------------------------------
LevelPage* LevelPage::create(GJGameLevel* level)
{
	auto ret = new (std::nothrow) LevelPage();
	if (ret && ret->init(level))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// LevelPage::init (gd-ida-decomp.cpp:338641). The level is ignored: the pages are filled by updateDynamicPage.
bool LevelPage::init(GJGameLevel*)
{
	if (!ax::Node::init())
		return false;

	const Vec2 win = Director::getInstance()->getVisibleSize();
	_levelDisplaySize = Vec2(340.f, 95.f);

	// the level box: a CCMenu z -1 with one item around a 340 x 95 square02_001 (opacity 125)
	_levelMenu = GDMenu::create();
	addChild(_levelMenu, -1);
	_levelMenu->setPosition(win.x * 0.5f, win.y * 0.5f + 60.f);

	_levelDisplay = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_001.png"));
	_levelDisplay->setOpacity(125);
	_levelDisplay->setContentSize(_levelDisplaySize);
	_levelDisplay->setPosition(win.x * 0.5f, win.y * 0.5f + 50.f);
	auto holder = Sprite::create();
	holder->addChild(_levelDisplay);
	holder->setContentSize(_levelDisplay->getContentSize());
	_levelDisplay->setPosition(_levelDisplay->getContentSize().width * 0.5f, _levelDisplay->getContentSize().height * 0.5f);
	auto playItem = GDItem::create(holder, [this](Node* n) { onPlay(n); });
	playItem->m_fScaleMult = 1.1f;   // +0x190 (m_scaleMultiplier)
	_levelMenu->addChild(playItem);
	_progressObjects.pushBack(_levelMenu);

	// progress bars: GJ_progressBar_001 with a 0.992 x 0.86 fill; normal (0,255,0), practice (0,255,255) 50 below
	auto normalBg = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	normalBg->setColor(Color32(0, 0, 0, 255));
	normalBg->setOpacity(125);
	normalBg->setScale(1.f);
	addChild(normalBg, 3);
	normalBg->setPosition(win.x * 0.5f, win.y * 0.5f - 30.f);
	_progressObjects.pushBack(normalBg);

	_normalProgressBar = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	_normalProgressBar->setScaleX(0.992f);
	_normalProgressBar->setScaleY(0.86f);
	_normalProgressBar->setColor(Color32(0, 255, 0, 255));
	const float w = _normalProgressBar->getContentSize().width;
	_progressWidth = w;
	normalBg->addChild(_normalProgressBar);
	_normalProgressBar->setAnchorPoint(Vec2(0.f, 0.5f));
	_normalProgressBar->setPosition((w - w * 0.992f) * 0.5f, normalBg->getContentSize().height * 0.5f);

	auto practiceBg = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	practiceBg->setColor(Color32(0, 0, 0, 255));
	practiceBg->setOpacity(125);
	practiceBg->setScale(1.f);
	addChild(practiceBg, 3);
	practiceBg->setPosition(normalBg->getPosition() + Vec2(0.f, -50.f));
	_progressObjects.pushBack(practiceBg);

	_practiceProgressBar = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	_practiceProgressBar->setScaleX(0.992f);
	_practiceProgressBar->setScaleY(0.86f);
	_practiceProgressBar->setColor(Color32(0, 255, 255, 255));
	practiceBg->addChild(_practiceProgressBar, 1);
	_practiceProgressBar->setAnchorPoint(Vec2(0.f, 0.5f));
	_practiceProgressBar->setPosition(_normalProgressBar->getPosition());

	_normalProgressLabel = makeLabel(" ");
	addChild(_normalProgressLabel, 4);
	_normalProgressLabel->setPosition(normalBg->getPosition());
	_normalProgressLabel->setScale(0.5f);
	_progressObjects.pushBack(_normalProgressLabel);

	_practiceProgressLabel = makeLabel(" ");
	addChild(_practiceProgressLabel, 4);
	_practiceProgressLabel->setPosition(practiceBg->getPosition());
	_practiceProgressLabel->setScale(0.5f);
	_progressObjects.pushBack(_practiceProgressLabel);

	auto normalText = makeLabel("Normal Mode");
	addChild(normalText, 4);
	normalText->setPosition(normalBg->getPosition() + Vec2(0.f, 20.f));
	normalText->setScale(0.5f);
	_progressObjects.pushBack(normalText);

	auto practiceText = makeLabel("Practice Mode");
	addChild(practiceText, 4);
	practiceText->setPosition(practiceBg->getPosition() + Vec2(0.f, 20.f));
	practiceText->setScale(0.5f);
	_progressObjects.pushBack(practiceText);

	// box contents: name, difficulty face, stars icon + label, three coins 26 apart
	_nameLabel = makeLabel(" ");
	_nameLabel->setAnchorPoint(Vec2(0.f, 0.5f));
	_levelDisplay->addChild(_nameLabel);
	_levelObjects.pushBack(_nameLabel);

	_difficultySprite = Sprite::createWithSpriteFrameName("diffIcon_01_btn_001.png");
	_levelDisplay->addChild(_difficultySprite);
	_difficultySprite->setScale(1.1f);
	_levelObjects.pushBack(_difficultySprite);

	_starsSprite = Sprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
	_levelDisplay->addChild(_starsSprite);
	_starsSprite->setScale(0.7f);
	_starsSprite->setPosition(_levelDisplaySize.width - 15.f, _levelDisplaySize.height - 13.f);
	_levelObjects.pushBack(_starsSprite);

	_starsLabel = makeLabel(" ");
	_levelDisplay->addChild(_starsLabel);
	_starsLabel->setAnchorPoint(Vec2(1.f, 0.5f));
	_starsLabel->setPosition(_starsSprite->getPosition() + Vec2(-12.f, 0.5f));
	_starsLabel->setScale(0.5f);
	_levelObjects.pushBack(_starsLabel);

	const Vec2 coinBase(_levelDisplaySize.width - 16.f, 16.f);
	for (int i = 2; i >= 0; i--)
	{
		auto coin = Sprite::createWithSpriteFrameName("GJ_coinsIcon_001.png");
		_levelDisplay->addChild(coin);
		coin->setScale(1.f);
		coin->setPosition(coinBase + Vec2((float)i * -26.f, 0.f));
		_coins.pushBack(coin);
		_levelObjects.pushBack(coin);
	}
	// (controllerBtn_Start_001 under the box only with a controller connected)
	return true;
}

// LevelPage::updateDynamicPage (gd-ida-decomp.cpp:340011)
void LevelPage::updateDynamicPage(GJGameLevel* level)
{
	if (_isBusy || !level)
		return;
	if (_level)
	{
		if (level->_levelID == _level->_levelID)
			return;
		_level = nullptr;
	}
	for (auto n : _dynamicObjects)
		n->removeFromParent();
	_dynamicObjects.clear();
	if (_secretDoorMenu)
	{
		_secretDoorMenu->removeFromParent();
		_secretDoorMenu = nullptr;
	}
	_level = level;
	_secretDoor = nullptr;
	if (level->_levelID > 0)
		level->prefetchSong();

	const int id = level->_levelID;
	const Vec2 win = Director::getInstance()->getVisibleSize();
	if (id <= 0)
	{
		for (auto n : _progressObjects)
			n->setVisible(false);
		if (id == -2)
		{
			// The Tower: the bobbing door button, its label and three particle systems pre-warmed for 2 s
			auto door = Sprite::createWithSpriteFrameName("theTowerDoor_001.png");
			auto item = GDItem::create(door, [this](Node* n) { onTheTower(n); });
			auto menu = GDMenu::create();
			menu->addChild(item);
			addChild(menu);
			menu->setPosition(win.x * 0.5f, win.y * 0.5f - 5.f);
			_dynamicObjects.pushBack(menu);

			auto label = Sprite::createWithSpriteFrameName("theTowerLabel_001.png");
			door->addChild(label);
			label->setPosition(door->getContentSize().width * 0.5f, door->getContentSize().height + 23.f);

			door->runAction(RepeatForever::create(Sequence::create(
				EaseInOut::create(MoveBy::create(2.5f, Vec2(0.f, 5.f)), 1.8f),
				EaseInOut::create(MoveBy::create(2.5f, Vec2(0.f, -5.f)), 1.8f), nullptr)));

			static const char* kParticles[3] = {
				"30a-1a2.2a0.48a11a90a180a29a0a11a0a0a0a0a0a0a0a5a1a0a0a0.0745098a0a0a0a0.611765a0a1a0a2a1a0a0a0a0a0.937255a0a1"
				"a0a1a0a0.54a0a0.57a0a56a0a11a0a-25a17a1a2a1a0a0a1a0a0a0a0a0a0a0a0a0a0a0a0a0a0a0",
				"20a-1a2a0.3a8a90a90a0a2a27a30a0a0a0a0a0a0a75a28a0a360a0a0a0.839216a0a1a0a0.05a0a0a0a0a0a0.184314a0a0a0a1a0a0.0"
				"5a0a0.73a0a0.71a0a0a0a0a0a0a0a0a2a1a1a0a0a184a0a0a0a0a0a0a1a0a0a0a0a0a0a0",
				"3a-1a3a0.3a1a90a90a0a2a11a13a0a0a0a0a0a0a15a5a0a0a0a0a0.839216a0a1a0a0.15a0.16a0a0a0a0a0.184314a0a0a0a1a0a0.21"
				"a0.07a1a0a1a0a0a0a0a0a0a0a0a2a1a1a0a0a34a0a0a0a0a0a0a1a0a0a0a0a0a0a0",
			};
			ParticleSystemQuad* ps[3] = {};
			for (int i = 0; i < 3; i++)
			{
				ps[i] = particleFromString(kParticles[i]);
				if (!ps[i])
					continue;
				door->addChild(ps[i], 11);
				ps[i]->setScale(1.f);
				ps[i]->resetSystem();
				ps[i]->setPosition(door->getContentSize().width * 0.5f, door->getContentSize().height * 0.5f);
			}
			for (int i = 0; i < 20; i++)
			{
				if (ps[0]) ps[0]->update(0.1f);
				if (ps[1]) ps[1]->update(0.1f);
			}
		}
		else
		{
			// Coming Soon (-1): the label 50 above the centre and the secret door
			auto label = makeLabel("Coming Soon!");
			addChild(label);
			label->setPosition(win.x * 0.5f, win.y * 0.5f + 50.f);
			_dynamicObjects.pushBack(label);
			addSecretDoor();
		}
	}
	else
	{
		for (auto n : _progressObjects)
			n->setVisible(true);
		for (auto n : _levelObjects)
			n->setVisible(true);

		const int normal = level->getNormalPercent();
		const int practice = (int)level->_practicePercent;
		const float pw = _progressWidth;
		const float nw = pw > pw * ((float)normal / 100.f) ? pw * ((float)normal / 100.f) : pw;
		_normalProgressBar->setTextureRect(Rect(0.f, 0.f, nw, _normalProgressBar->getContentSize().height));
		const float pr = pw > pw * ((float)practice / 100.f) ? pw * ((float)practice / 100.f) : pw;
		_practiceProgressBar->setTextureRect(Rect(0.f, 0.f, pr, _practiceProgressBar->getContentSize().height));
		_normalProgressLabel->setString(fmt::sprintf("%i%%", normal));
		_practiceProgressLabel->setString(fmt::sprintf("%i%%", practice));

		const int coinStat = GameStatsManager::getStat("8");
		const int required = GameManager::getInstance()->getGameVariable("9001") ? 0 : level->_requiredCoins;   // 9001: OpenDash 'Unlock Demon Levels'

		// the name: 1.0, shrunk to 250 wide
		_nameLabel->setScale(1.f);
		_nameLabel->setString(level->_levelName);
		if (_nameLabel->getContentSize().width > 250.f)
			_nameLabel->setScale(250.f / _nameLabel->getContentSize().width);
		_nameLabel->setScale(_nameLabel->getScale() > 1.f ? 1.f : _nameLabel->getScale());

		const int diff = std::clamp(level->_difficulty, 1, 6);
		_difficultySprite->setSpriteFrame(fmt::format("diffIcon_{:02d}_btn_001.png", diff));
		// face + 5 + name, centred on the box (the face counted at half width + 30), 3 above the middle
		const float iconW = _difficultySprite->getContentSize().width * _difficultySprite->getScale();
		const float nameW = _nameLabel->getContentSize().width * _nameLabel->getScale();
		const float boxW = _levelDisplaySize.width, boxH = _levelDisplaySize.height;
		_difficultySprite->setPosition(boxW * 0.5f - ((iconW * 0.5f + (nameW + 5.f)) + 30.f) * 0.5f + iconW * 0.5f,
									   boxH * 0.5f + 3.f);
		_nameLabel->setPosition(_difficultySprite->getPositionX() + 30.f, boxH * 0.5f + 3.f);

		_starsLabel->setString(fmt::sprintf("%i", level->_stars));
		if (GameStatsManager::hasCompletedStarLevel(level))
			_starsLabel->setColor(Color32(255, 255, 50, 255));
		else
			_starsLabel->setColor(Color32(255, 255, 255, 255));

		for (int k = 1; k <= 3; k++)
		{
			const bool has = GameStatsManager::hasSecretCoin(level->getCoinKey(k));
			auto coin = _coins.at(k - 1);
			coin->setSpriteFrame(has ? "GJ_coinsIcon_001.png" : "GJ_coinsIcon_gray_001.png");
			coin->setColor(has ? Color32(255, 255, 255, 255) : Color32(225, 225, 225, 255));
		}

		Node* icon;
		Label* label;
		// OPENDASH_ALL_LEVELS_UNLOCKED: no coin lock
		if (required <= coinStat || odGetenv("OPENDASH_ALL_LEVELS_UNLOCKED"))
		{
			// orbs: "awarded/total" (0.4, anchor 0, 0.5) at (8, 12) and the orb (0.7) 9 right of it
			const int base = GameStatsManager::getBaseCurrencyForLevel(level);
			const int awarded = GameStatsManager::getAwardedCurrencyForLevel(level);
			auto orb = Sprite::createWithSpriteFrameName("currencyOrbIcon_001.png");
			_levelDisplay->addChild(orb);
			orb->setScale(0.7f);
			label = makeLabel(fmt::sprintf("%i/%i", awarded, base + (int)((float)base * 0.25f)));
			_levelDisplay->addChild(label);
			label->setAnchorPoint(Vec2(0.f, 0.5f));
			label->setPosition(8.f, 12.f);
			label->setScale(0.4f);
			orb->setPosition(label->getPositionX() + label->getContentSize().width * label->getScale() + 9.f,
							 label->getPositionY() - 0.5f);
			icon = orb;
		}
		else
		{
			// locked: the box contents hidden, a large lock in the middle and "have/need" coins
			for (auto n : _levelObjects)
				n->setVisible(false);
			auto lock = Sprite::createWithSpriteFrameName("GJLargeLock_001.png");
			_levelDisplay->addChild(lock);
			lock->setPosition(_levelDisplaySize.width * 0.5f, _levelDisplaySize.height * 0.5f);
			auto coin = Sprite::createWithSpriteFrameName("GJ_coinsIcon_001.png");
			_levelDisplay->addChild(coin);
			coin->setScale(1.f);
			coin->setPosition(_levelDisplaySize.width - 15.f, 15.f);
			label = makeLabel(fmt::sprintf("%i/%i", coinStat, required));
			_levelDisplay->addChild(label);
			label->setAnchorPoint(Vec2(1.f, 0.5f));
			label->setPosition(coin->getPosition() + Vec2(-15.f, 0.5f));
			label->setScale(0.7f);
			_dynamicObjects.pushBack(lock);
			icon = coin;
		}
		_dynamicObjects.pushBack(icon);
		_dynamicObjects.pushBack(label);
	}
	if (_coinObject)
		_coinObject->setVisible(id == -1);
	_isBusy = false;
}

// LevelPage::onPlay (gd-ida-decomp.cpp:337997)
void LevelPage::onPlay(Node*)
{
	if (!_level || _level->_levelID == -1)
		return;
	const int coinStat = GameStatsManager::getStat("8");
	if (_level->_levelID == -2)
	{
		onTheTower(nullptr);
		return;
	}
	const int required = GameManager::getInstance()->getGameVariable("9001") ? 0 : _level->_requiredCoins;   // 9001: OpenDash 'Unlock Demon Levels'
	if (required <= coinStat)
	{
		if (_isBusy)
			return;
		_isBusy = true;
		s_didClick = true;
		replacingScene = true;
		AudioEngine::stopAll();   // FMODAudioEngine::stopAllMusic
		GameToolbox::playEffect("playSound_01.ogg", 0.3f);
		runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this]() { playStep2(); }), nullptr));
	}
	else
	{
		AlertLayer::create("Locked",
						   fmt::sprintf("Collect %i more <cy>Secret Coins</c> to unlock this <cl>level</c>!", required - coinStat),
						   "OK", 300.f, nullptr)
			->show();
	}
}

// LevelPage::playStep2 (:338012 region): FMODAudioEngine::loadMusic(level audio), then playStep3 next frame
void LevelPage::playStep2()
{
	AudioEngine::preload(_level->getAudioPath());
	runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this]() { playStep3(); }), nullptr));
}

// LevelPage::playStep3: GameManager scene 9, the main level string, PlayLayer::scene in a 0.5 s fade
void LevelPage::playStep3()
{
	GameManager::getInstance()->_sceneEnum = 9;   // (2.2081 0x31dd38)
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, PlayLayer::scene(_level)));
}

// LevelPage::onInfo (gd-ida-decomp.cpp:340666-340753)
void LevelPage::onInfo(Node*)
{
	if (!_level)
		return;
	const int id = _level->_levelID;
	if (id == -1)
	{
		AlertLayer::create("It's a secret...", "<cr>Roses are red</c>\n<cl>Violets are blue</c>\n<cg>Welcome to</c>\n<cy>2.2</c>", "OK", 360.f, nullptr)->show();
	}
	else if (id == -2)
	{
		AlertLayer::create("The Tower",
						   "The path leads to an <cr>old tower</c>. It's been left alone for <cg>years</c>, with little reason to <co>explore</c>.",
						   "OK", 360.f, nullptr)
			->show();
	}
	else
	{
		AlertLayer::create("Level Stats",
						   fmt::sprintf("<cy>%s</c>\n<cg>Total Attempts</c>: %i\n<cl>Total Jumps</c>: %i\n<cp>Normal</c>: %i%%\n<co>Practice</c>: %i%%",
										_level->_levelName, _level->_attempts, _level->_jumps, _level->getNormalPercent(),
										(int)_level->_practicePercent),
						   "OK", 300.f, nullptr)
			->show();
	}
}

// LevelPage::onTheTower 0x445240: first visit (UGV 28 unset) shows Scratch's dialog first
void LevelPage::onTheTower(Node*)
{
	if (GameStatsManager::getUGV("28"))
	{
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelAreaLayer::scene()));
		GameManager::getInstance()->_sceneEnum = 9;
		return;
	}
	const Color32 white(255, 255, 255, 255);
	Vector<DialogObject*> lines;
	lines.pushBack(DialogObject::create("Scratch", "Where do you <cl>think</c> you're going?", 10, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "There's nothing over there, that place has been <cr>abandoned</c> for years.",
										13, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "<d010>.<d010>.<d010>.", 8, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "We can take a <cg>quick</c> look if you want, <d030>but we can't stay long.",
										13, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "<co>RubRub is always watching.<d010>.<d010>.<d010>.</c>", 12, 1.f, false, white));
	GameStatsManager::setUGV("28", true);
	auto dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	if (!dialog)
		return;
	dialog->_delegate = this;
	if (auto running = Director::getInstance()->getRunningScene())
		running->addChild(dialog, 1000);
	dialog->setTag(1);
	dialog->_delegate = this;
	dialog->_noRemove = true;
	const Size win = Director::getInstance()->getCanvasSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// LevelPage::dialogClosed 0x446c60: tag 2 = the Gatekeeper opened the gate (UGV "8", the open door frame)
void LevelPage::dialogClosed(DialogLayer* dialog)
{
	if (dialog && dialog->getTag() == 2)
	{
		GameStatsManager::setUGV("8", true);
		if (_secretDoor)
			if (auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName("secretDoorBtn2_open_001.png"))
				_secretDoor->setSpriteFrame(frame);
	}
	else if (dialog && dialog->getTag() == 1)
		onTheTower(nullptr);
}

// LevelPage::addSecretDoor (gd-ida-decomp.cpp:339922): only with UGV "6"; open with UGV "8", invisible until UGV "7"
void LevelPage::addSecretDoor()
{
	if (!GameStatsManager::getUGV("6"))
		return;
	const bool open = GameStatsManager::getUGV("8");
	const Vec2 win = Director::getInstance()->getVisibleSize();
	_secretDoor = Sprite::createWithSpriteFrameName(open ? "secretDoorBtn2_open_001.png" : "secretDoorBtn2_closed_001.png");
	if (!GameStatsManager::getUGV("7"))
		_secretDoor->setOpacity(0);
	auto menu = GDMenu::create();
	addChild(menu);
	_secretDoorMenu = menu;
	auto item = GDItem::create(_secretDoor, [this](Node* n) { onSecretDoor(n); }, false, true);
	menu->addChild(item);
	float y = win.y * 0.5f - 110.f;
	if (y > 128.f)
		y = 158.f;
	else
		y += 30.f;
	menu->setPosition(win.x * 0.5f, y);
	item->setSizeMult(2.f);
	_dynamicObjects.pushBack(item);
	_dynamicObjects.pushBack(_secretDoor);
}

// LevelPage::onSecretDoor (2.2091 0x446250): the first tap reveals the door (UGV "7"); then, while UGV "8" is not set,
// the Gatekeeper asks for the Master Emblem (item 12/4) and opens the gate once it is unlocked (dialogClosed, tag 2);
// with UGV "8" the Chamber of Time (SecretLayer4) fades in
void LevelPage::onSecretDoor(Node*)
{
	if (s_didClick)
		return;
	if (GameStatsManager::getUGV("7"))
	{
		if (GameStatsManager::getUGV("8"))
		{
			s_didClick = true;
			Director::getInstance()->replaceScene(TransitionFade::create(0.5f, SecretLayer4::scene()));
			return;
		}
		const Color32 white(255, 255, 255);
		Vector<DialogObject*> lines;
		DialogLayer* dialog = nullptr;
		if (GameStatsManager::isItemUnlocked(12, 4))
		{
			lines.pushBack(DialogObject::create("The Gatekeeper", "The <cp>Master Emblem</c>!", 7, 1.f, true, white));
			lines.pushBack(DialogObject::create("The Gatekeeper", "Lord <cl>RubRub</c>, I will open the gate for you.", 7, 0.8f, false, white));
			lines.pushBack(DialogObject::create("The Gatekeeper", "Please, come in.", 7, 1.f, false, white));
			dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
			dialog->_delegate = this;
			dialog->setTag(2);
		}
		else
		{
			lines.pushBack(DialogObject::create("The Gatekeeper", "Who disturbs my slumber?", 7, 1.f, true, white));
			lines.pushBack(DialogObject::create("The Gatekeeper", "<cl>RubRub</c> is that you?<d040>\nI cannot see in this light.", 7,
												1.f, false, white));
			lines.pushBack(DialogObject::create("The Gatekeeper", "Show me the <cp>Master Emblem</c>,\n<d030>and I will let you pass.", 7,
												1.f, false, white));
			dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
		}
		if (auto running = Director::getInstance()->getRunningScene())
			running->addChild(dialog, 1000);
		const Size win = Director::getInstance()->getCanvasSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		dialog->animateIn(2);
		return;
	}
	if (!_secretDoor)
		return;
	GameStatsManager::setUGV("7", true);
	auto flash = Sprite::createWithSpriteFrameName("secretDoorBtn2_closed_001.png");
	_secretDoor->addChild(flash, 2);
	flash->setPosition(_secretDoor->getContentSize().width * 0.5f, _secretDoor->getContentSize().height * 0.5f);
	flash->setBlendFunc(BlendFunc::ADDITIVE);   // GD (770, 1) = SRC_ALPHA, ONE
	_secretDoor->setOpacity(255);
	_secretDoor->setScale(2.f);
	_secretDoor->runAction(EaseBounceOut::create(ScaleTo::create(0.5f, 1.f)));
	flash->runAction(FadeOut::create(0.5f));
}

// LevelPage::addSecretCoin (gd-ida-decomp.cpp:339594): secretCoin_01, four frames looping at 0.115 s
void LevelPage::addSecretCoin()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	_coinObject = Sprite::createWithSpriteFrameName("secretCoin_01_001.png");
	if (!_coinObject)
		return;
	addChild(_coinObject, 1);
	_coinObject->setPosition(win.x * 0.5f, win.y * 0.5f);
	Vector<SpriteFrame*> frames;
	for (int i = 1; i <= 4; i++)
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("secretCoin_01_{:03d}.png", i)))
			frames.pushBack(f);
	if (frames.size() == 4)
		_coinObject->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.115f))));
}

// LevelPage::playCoinEffect (gd-ida-decomp.cpp:339681): pickup particles, two circle waves and a copy of the coin
// flying a 0.75 s bezier to a random side, fading out after 0.5 s
void LevelPage::playCoinEffect()
{
	if (!_coinObject)
		return;
	_coinObject->setVisible(false);
	const Vec2 pos = _coinObject->getPosition();

	if (auto ps = ParticleSystemQuad::create("coinPickupEffect.plist"))
	{
		ps->setAutoRemoveOnFinish(true);
		addChild(ps, 1);
		ps->setPosition(pos);
	}
	if (auto cw = CircleWave::create(0.3f, Color32(255, 200, 0, 255), 25.f, 5.f, false, true, 2.f, false))
	{
		cw->setPosition(pos);
		addChild(cw, 0);
	}
	if (auto cw = CircleWave::create(0.3f, Color32(255, 255, 0, 255), 5.f, 60.f, false, false, 4.f))
	{
		cw->setPosition(pos);
		addChild(cw, 0);
	}

	auto copy = Sprite::createWithSpriteFrameName("secretCoin_01_001.png");
	if (!copy)
		return;
	addChild(copy, 2);
	copy->setPosition(pos);
	Vector<SpriteFrame*> frames;
	for (int i = 1; i <= 4; i++)
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("secretCoin_01_{:03d}.png", i)))
			frames.pushBack(f);
	if (frames.size() == 4)
		copy->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.05f))));
	// v46 = rand() / 2^31; side = (x + (2 v46 - 1) * 50, y - 60); control points (x, y + 90),
	// (side.x, y + 180); end (side.x, side.y - 20)
	const float r = (float)GameToolbox::randomInt(0, 0x7fffffff) / 2147483648.f;
	const Vec2 side(pos.x + (r + r - 1.f) * 50.f, pos.y - 60.f);
	ax::BezierConfig bz;
	bz.controlPoint_1 = Vec2(pos.x, pos.y + 90.f);
	bz.controlPoint_2 = Vec2(side.x, pos.y + 180.f);
	bz.endPosition = Vec2(side.x, side.y - 20.f);
	copy->runAction(Sequence::create(BezierTo::create(0.75f, bz), RemoveSelf::create(), nullptr));
	copy->runAction(Sequence::create(DelayTime::create(0.5f), FadeOut::create(0.3f), nullptr));
}

// LevelPage::ccTouchBegan (gd-ida-decomp.cpp:339848): on Coming Soon a press within 30 of the secret coin collects it
// (secret04) and turns the page's touches off
bool LevelPage::scrollTouchBegan(Vec2 location)
{
	if (!_touchEnabled || !_level || !_coinObject || !isVisible())
		return false;
	if (_level->_levelID != -1)
		return false;
	const Vec2 local = convertToNodeSpace(location);
	if (_coinObject->getPosition().distance(local) <= 30.f)
	{
		_touchEnabled = false;
		playCoinEffect();
		GameStatsManager::reportAchievement("geometry.ach.secret04");
		GameStatsManager::storeSecretCoin("secret04");
		GameStatsManager::incrementStat("8");
	}
	return true;
}
