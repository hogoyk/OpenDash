#include "SecretLayer2.h"
#include "GameToolbox/rand.h"
#include "WindowLayout.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

#include "CircleWave.h"
#include "CreatorLayer.h"
#include "DialogLayer.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "PlayLayer.h"
#include "SecretLayer.h"
#include "SecretLayer3.h"
#include "SmokeRegistry.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

USING_NS_AX;

namespace
{
	// UGVs: "1" The Challenge unlocked, "2" thread 3 heard to the end, "3" glubfub accepted, "4" the door open
	constexpr const char* kChallengeUGV = "1";
	constexpr const char* kThread3UGV = "2";
	constexpr const char* kGlubfubUGV = "3";
	constexpr const char* kDoorUGV = "4";
	constexpr int kChallengeLevelID = 3001;

	// MSVC RAND_MAX
	float rand01() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }

	// GJLevelList::getUnpackedDescription(dst, GameManager +0x290): a copy of m_playerName
	std::string playerName() { return GameManager::getInstance()->get<std::string>("playerName"); }

	// GameManager +0x3a8 m_secretNumber (save key "secretNumber")
	int secretNumber() { return GameManager::getInstance()->get<int>("secretNumber"); }

	// GameManager::generateSecretNumber (0x281680): seven digits 1-9
	void generateSecretNumber()
	{
		int number = 0;
		for (int i = 0; i < 7; ++i)
		{
			const float r = (float)(GameToolbox::crand() % 32768);
			const float digit = std::round(r / 32767.f * 8.f + 1.f);
			number += (int)(digit * std::pow(10.f, (float)i));
		}
		(void)GameToolbox::crand();   // the seed of GD's protected int
		GameManager::getInstance()->set<int>("secretNumber", number);
	}

	// SecretNumberLayer::playNumberEffect (0x57f600) on a SecretNumberLayer (0x57f540, a plain CCLayer): six numbers
	// pop in turn, a random start then the running sum of the number's digits cut into three 1-digit and two 2-digit
	// pieces; the last one is (150, 255, 255) and removes the layer
	void playNumberEffect(Layer* layer, int number)
	{
		const Size win = Director::getInstance()->getVisibleSize();
		const std::string digits = fmt::format("{}", number);
		int ones = 0, twos = 0, pos = 0;
		int shown = (int)(rand01() * 100.f);
		for (int i = 0; i < 6; ++i)
		{
			if (i > 0)
			{
				int len;
				if (ones >= 3)
					len = 2;
				else if (twos >= 2)
					len = 1;
				else
					len = (rand01() <= 0.5f) + 1;
				if (len != 1)
					++twos;
				else
					++ones;
				if ((size_t)pos > digits.size())
					break;   // std::out_of_range in GD
				shown += std::atoi(digits.substr((size_t)pos, (size_t)len).c_str());
				pos += len;
			}
			Label* label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}", shown));
			layer->addChild(label);
			label->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f + 94.f));
			label->setVisible(false);
			if (i == 5)
				label->setColor(Color32(150, 255, 255));
			label->setOpacity(0);   // after the colour: setColor(Color32) also sets the alpha
			label->setScale(3.f);
			auto seq = Sequence::create(DelayTime::create((float)i * 0.55f), Show::create(),
										Spawn::createWithTwoActions(FadeIn::create(0.1f), ScaleTo::create(0.2f, 1.f)),
										DelayTime::create(0.2f), FadeOut::create(i == 5 ? 0.5f : 0.25f), RemoveSelf::create(), nullptr);
			if (i == 5)
			{
				label->runAction(Sequence::create(seq, CallFunc::create([layer] { layer->removeFromParent(); }), nullptr));
				break;
			}
			label->runAction(seq);
		}
	}

	DialogObject* keymasterLine(const std::string& text, bool unskippable = false)
	{
		return DialogObject::create("The Keymaster", text, 2, 1.f, unskippable, Color32(255, 255, 255));
	}

	// a DialogLayer at z 100, its main layer centred
	DialogLayer* addDialog(Node* parent, DialogObject* object, const Vector<DialogObject*>& objects)
	{
		DialogLayer* dialog = DialogLayer::createDialogLayer(object, objects, 2);
		parent->addChild(dialog, 100);
		const Size win = Director::getInstance()->getVisibleSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		return dialog;
	}
}

// 0x577ca0
Scene* SecretLayer2::scene()
{
	Scene* scene = Scene::create();
	if (SecretLayer2* layer = SecretLayer2::create())
		scene->addChild(layer);
	return WindowLayout::rebuildable(scene, [] { return SecretLayer2::scene(); });
}

// 0x577e20
bool SecretLayer2::init()
{
	if (!Layer::init())
		return false;

	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("SecretSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("SecretSheet.plist"));

	GameManager::getInstance()->fadeInMusic("secretLoop02.mp3");

	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK)
			keyBackClicked();
	});

	const Size win = Director::getInstance()->getVisibleSize();

	// the message threads still to tell, by tag
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret01"))
		_messageThreads.push_back(1);
	if (GameStatsManager::isAchievementEarned("geometry.ach.secret06") &&
		!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret03"))
		_messageThreads.push_back(3);
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret05"))
		_messageThreads.push_back(5);
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret06"))
		_messageThreads.push_back(6);
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret08"))
		_messageThreads.push_back(8);
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret09"))
		_messageThreads.push_back(9);
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret10"))
		_messageThreads.push_back(10);
	if (!GameStatsManager::getUGV(kChallengeUGV))
		_messageThreads.push_back(20);

	Sprite* gradient = Sprite::create("GJ_gradientBG.png");
	gradient->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(gradient, -3);
	gradient->setScaleX((win.width + 10.f) / gradient->getTextureRect().size.width);
	gradient->setScaleY((win.height + 10.f) / gradient->getTextureRect().size.height);
	gradient->setPosition(Vec2(-5.f, -5.f));
	gradient->setColor(Color32(75, 0, 100));

	Label* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Vault of Secrets");
	title->setScale(1.f);
	addChild(title);
	title->setPosition(Vec2(win.width * 0.5f, win.height - 24.f));

	const Vec2 inputPos(win.width * 0.5f, win.height * 0.5f + 50.f);

	_messageLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	addChild(_messageLabel);
	_messageLabel->setPosition(inputPos + Vec2(0.f, 43.f));
	updateMessageLabel(getMessage());

	auto inputBG = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	inputBG->setContentSize(Size(200.f, 40.f));
	addChild(inputBG, -2);
	inputBG->setPosition(inputPos);
	inputBG->setColor(Color32(0, 0, 0));
	inputBG->setOpacity(100);   // after the colour: setColor(Color32) also sets the alpha

	_searchInput = GDTextInput::create(180.f, 50.f, "...", "bigFont.fnt");
	addChild(_searchInput, 20);
	_searchInput->onOpened = [this](GDTextInput*) { textInputOpened(); };
	_searchInput->onClosed = [this](GDTextInput*) { textInputClosed(); };
	// textChanged shares textInputClosed's body (vtable 0x7df480 slots 0 and 2 = 0x57cbb0)
	_searchInput->onTextChanged = [this](GDTextInput*) { textInputClosed(); };
	_searchInput->setPosition(inputPos);
	_searchInput->setMaxLabelScale(0.7f);
	_searchInput->setMaxLabelWidth(180.f);
	_searchInput->setCharLimit(100);
	_searchInput->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
	updateSearchLabel("");

	MenuItemSpriteExtra* back = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	back->setSizeMult(1.5f);
	GDMenu* menu = GDMenu::createWithItems({back});
	addChild(menu, 1);
	menu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back hint (GameToolbox::addBackButton) not ported

	// the Keymaster: submits the code
	Sprite* keymaster = Sprite::createWithSpriteFrameName("GJ_secretLock2_001.png");
	Sprite* keymasterBack = Sprite::createWithSpriteFrameName("GJ_secretLock2_2_001.png");
	keymaster->addChild(keymasterBack, -1);
	keymasterBack->setPosition(keymaster->convertToNodeSpace(Vec2(0.f, 0.f)));
	_submitButton = MenuItemSpriteExtra::create(keymaster, [this](Node*) { onSubmit(); });
	_submitButton->useGDItemScale();
	menu->addChild(_submitButton);
	_submitButton->setPosition(menu->convertToNodeSpace(Vec2(win.width * 0.5f, win.height * 0.5f - 20.f)));
	_submitButton->setSizeMult(0.7f);

	_secretDoorButton = MenuItemSpriteExtra::create(
		GameStatsManager::getUGV(kDoorUGV) ? "secretDoor_open_001.png" : "secretDoor_closed_001.png", [this](Node*) { onDoor(); });
	_secretDoorButton->useGDItemScale();
	_secretDoorButton->_animationEnabled = false;
	_secretDoorButton->_colorEnabled = true;
	menu->addChild(_secretDoorButton);
	_secretDoorButton->setPosition(menu->convertToNodeSpace(Vec2(win.width - 45.f, 45.f)));

	// The Challenge
	Sprite* playSprite = Sprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
	playSprite->setScale(0.5f);
	_secretLevelButton = MenuItemSpriteExtra::create(playSprite, [this](Node*) { onSecretLevel(); });
	_secretLevelButton->useGDItemScale();
	menu->addChild(_secretLevelButton);
	const Vec2 levelPos(win.width - 45.f - 0.f, 130.f);
	_secretLevelButton->setPosition(menu->convertToNodeSpace(levelPos));

	Label* theLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "The");
	theLabel->setScale(0.4f);
	addChild(theLabel);
	theLabel->setPosition(levelPos + Vec2(0.f, 46.f));
	_secretLevelLabels.pushBack(theLabel);

	Label* challengeLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Challenge");
	challengeLabel->setScale(0.4f);
	addChild(challengeLabel);
	challengeLabel->setPosition(theLabel->getPosition() + Vec2(0.f, -15.f));
	_secretLevelLabels.pushBack(challengeLabel);

	// the 200 diamonds it asks for, while the player has fewer
	if (GameStatsManager::getStat("13") < 200)
	{
		const Vec2 costPos = levelPos + Vec2(3.f, -30.f);
		Sprite* diamond = Sprite::createWithSpriteFrameName("GJ_diamondsIcon_001.png");
		addChild(diamond);
		diamond->setPosition(costPos + Vec2(12.f, -1.f));
		diamond->setScale(0.7f);
		_secretLevelLabels.pushBack(diamond);

		Label* cost = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}", 200));
		addChild(cost);
		cost->setPosition(costPos + Vec2(-8.5f, 0.f));
		cost->setScale(0.4f);
		_secretLevelLabels.pushBack(cost);
	}

	if (!GameStatsManager::getUGV(kChallengeUGV))
	{
		_secretLevelButton->setEnabled(false);
		_secretLevelButton->setVisible(false);
		for (Node* n : _secretLevelLabels)
			n->setVisible(false);
	}

	// The Challenge beaten and the door still shut: the Keymaster opens it
	if (!GameStatsManager::getUGV(kDoorUGV))
	{
		GJGameLevel* level = GameLevelManager::getInstance()->getMainLevel(kChallengeLevelID, true);
		if (level && level->getNormalPercent() >= 100)
			runAction(Sequence::create(DelayTime::create(0.8f), CallFunc::create([this] { showCompletedLevel(); }), nullptr));
	}
	return true;
}

// 0x579360
void SecretLayer2::showSecretLevel()
{
	GameStatsManager::setUGV(kChallengeUGV, true);
	_secretLevelButton->setVisible(true);
	_secretLevelButton->setEnabled(true);
	for (Node* n : _secretLevelLabels)
		n->setVisible(true);

	Node* image = _secretLevelButton->getNormalImage();
	image->setScale(1.f);
	image->setOpacity(0);
	image->runAction(EaseBounceOut::create(ScaleTo::create(0.5f, 0.5f)));
	image->runAction(FadeIn::create(0.15f));
}

// 0x5794d0
void SecretLayer2::showCompletedLevel()
{
	Vector<DialogObject*> lines;
	lines.pushBack(keymasterLine("Huh!?", true));
	lines.pushBack(keymasterLine("My level<d010>.<d010>.<d010>.<d040> You beat it?"));
	lines.pushBack(keymasterLine("I guess I underestimated you.<d030>\nIt will not happen again."));
	lines.pushBack(keymasterLine("<d010>.<d010>.<d010>.<d030> Why are you still here?"));
	lines.pushBack(keymasterLine("Ah of course,<d030> you want a <cg>prize</c>."));
	lines.pushBack(keymasterLine("RubRub always gives prizes."));
	lines.pushBack(keymasterLine("Uhm<d010>.<d010>.<d010>.<d030> Not sure what to<d010>.<d010>.<d010>."));
	lines.pushBack(keymasterLine("Oh I know!"));
	lines.pushBack(keymasterLine("I left an old chest down in the <co>basement</c>."));
	lines.pushBack(keymasterLine("You can have that as a <cg>reward</c>!"));
	lines.pushBack(keymasterLine("Take the <cy>door</c> on the right, I will open it for you."));
	lines.pushBack(keymasterLine("Grab the chest and come back<d010>.<d010>.<d010>.\n"
								 "<d050><cr><i000>DONT</i> <d050><i000>TOUCH</i> <d050><i000>ANYTHING</i></c>!"));
	DialogLayer* dialog = addDialog(this, nullptr, lines);
	dialog->_delegate = this;
	dialog->animateIn(2);
}

// 0x57a090: the Keymaster's story is over, the door opens
void SecretLayer2::dialogClosed(DialogLayer*)
{
	GameStatsManager::setUGV(kDoorUGV, true);
	if (auto image = dynamic_cast<Sprite*>(_secretDoorButton->getNormalImage()))
		image->setSpriteFrame("secretDoor_open_001.png");
}

// 0x57a130
void SecretLayer2::onSecretLevel()
{
	if (GameStatsManager::getStat("13") < 200)
	{
		addDialog(this, keymasterLine("You are not prepared.\n<d030>Collect more diamonds..."), {})->animateInRandomSide();
		return;
	}
	GJGameLevel* level = GameLevelManager::getInstance()->getMainLevel(kChallengeLevelID, false);
	GameManager* gm = GameManager::getInstance();
	gm->_sceneEnum = 12;
	// GD's level song replaces the room's music on its one music channel; here the song plays on its own voice
	if (gm->_menuMusicID != -1)
	{
		AudioEngine::stop(gm->_menuMusicID);
		gm->_menuMusicID = -1;
	}
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, PlayLayer::scene(level, false, false)));
}

// 0x57a3e0: open, it leads down to SecretLayer3; shut, the Keymaster keeps you out
void SecretLayer2::onDoor()
{
	if (GameStatsManager::getUGV(kDoorUGV))
	{
		Scene* scene = Scene::create();
		scene->addChild(SecretLayer3::create());
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, scene));
		return;
	}

	// the first line is random, then they follow in order
	int index = _doorDialogIndex >= 0 ? _doorDialogIndex + 1 : (int)std::round(rand01() * 10.f);
	_doorDialogIndex = index;
	if (index > 10)
	{
		_doorDialogIndex = 0;
		index = 0;
	}
	std::string text = "Not allowed";
	switch (index)
	{
	case 0: text = "Sorry,<d020> I can't let you in."; break;
	case 1: text = "Its too dangerous, just stay here."; break;
	case 2: text = "Leave that alone..."; break;
	case 3: text = "That area is off limits."; break;
	case 4: text = "I keep that door locked.\n<d030>RubRub's orders."; break;
	case 5: text = "I've only been down there once. <d030>Its pretty creepy."; break;
	case 6: text = "Just forget about it."; break;
	case 7: text = "Some things are best left alone."; break;
	case 8: text = "Even I dont want to go down there."; break;
	case 9: text = "Off. <d030> Limits."; break;
	case 10: text = "Does the word locked mean nothing to you?"; break;
	default: break;
	}
	addDialog(this, keymasterLine(text), {})->animateInRandomSide();
}

// 0x57ad00
void SecretLayer2::onSubmit()
{
	const std::string input = _searchInput->getString();
	// lower case, spaces removed
	std::string code = input;
	for (char& c : code)
		c = (char)std::tolower((unsigned char)c);
	for (size_t at = code.find(' '); at != std::string::npos; at = code.find(' ', at))
		code.erase(at, 1);
	_searchInput->setString("");
	textInputClosed();   // CCTextInputNode::setString calls the delegate's textChanged

	const Color32 cyan(0, 255, 255);

	// the Keymaster's next line: green while a thread is told
	auto nextMessage = [this] {
		const int oldThread = _selectedThread;
		updateMessageLabel(getMessage());
		_messageLabel->setColor(oldThread > 0 || _selectedThread > 0 ? Color32(0, 255, 0) : Color32(255, 255, 255));
	};

	if (code == "brainpower")
	{
		if (GameStatsManager::isAchievementEarned("geometry.ach.v2.secret01"))
			return nextMessage();
		SecretLayer::reportAchievement("geometry.ach.v2.secret01");
		updateMessageLabel("O-oooooooooo AAAAE-A-A-I-A-U- JO-oooooooooooo!");
		_messageLabel->setColor(cyan);
		GameToolbox::limitLabelWidth(_messageLabel, 400.f, 0.8f, 0.f);
		_selectedThread = 0;
		return;
	}

	const int number = secretNumber();
	if (number > 0 && std::atoi(input.c_str()) == number)
	{
		if (GameStatsManager::isAchievementEarned("geometry.ach.v2.secret02"))
			return nextMessage();
		SecretLayer::reportAchievement("geometry.ach.v2.secret02");
		updateMessageLabel("Impressive...");
		_messageLabel->setColor(cyan);
		_selectedThread = 0;
		return;
	}

	if (GameStatsManager::getUGV(kGlubfubUGV) && code == "glubfub")
	{
		if (GameStatsManager::isAchievementEarned("geometry.ach.v2.secret03"))
			return nextMessage();
		GameToolbox::playEffect("highscoreGet02.ogg", 1.f, 1.f);
		SecretLayer::reportAchievement("geometry.ach.v2.secret03");
		GameStatsManager::storeSecretCoin("secretB03");
		GameStatsManager::incrementStat("8", 1);
		// (the colour stays)
		updateMessageLabel("NOOOO!! THIEF! THIEF!");
		playCoinEffect();
		_selectedThread = 0;
		return;
	}

	if (code == "octocube")
	{
		if (GameStatsManager::isAchievementEarned("geometry.ach.v2.secret04"))
			return;
		SecretLayer::reportAchievement("geometry.ach.v2.secret04");
		updateMessageLabel("Ugh... Slippery");
		_messageLabel->setColor(cyan);
		GameToolbox::limitLabelWidth(_messageLabel, 400.f, 0.8f, 0.f);
		_selectedThread = 0;
		return;
	}

	// the typed text (not lowered) equal to stat 6
	if (input == fmt::format("{}", GameStatsManager::getStat("6")))
	{
		if (GameStatsManager::isAchievementEarned("geometry.ach.v2.secret05"))
			return nextMessage();
		SecretLayer::reportAchievement("geometry.ach.v2.secret05");
		updateMessageLabel("I wish I had that many shinies...");
		_messageLabel->setColor(cyan);
		_selectedThread = 0;
		return;
	}

	// already earned: nothing happens for these three, the next line for the two after
	struct Riddle
	{
		const char* code;
		const char* achievement;
		const char* reply;
		bool nextIfEarned;
	};
	static const Riddle kRiddles[] = {
		{"seven", "geometry.ach.v2.secret06", "I should have been a doctor...", false},
		{"gimmiethecolor", "geometry.ach.v2.secret07", "How many colors do you need?", false},
		{"thechickenisonfire", "geometry.ach.v2.secret08", "Indeed it is...", false},
		{"d4shg30me7ry", "geometry.ach.v2.secret09", "Good times", true},
		{"thechickenisready", "geometry.ach.v2.secret10", "You overcooked it again!", true},
	};
	for (const Riddle& r : kRiddles)
	{
		if (code != r.code)
			continue;
		if (GameStatsManager::isAchievementEarned(r.achievement))
		{
			if (r.nextIfEarned)
				nextMessage();
			return;
		}
		SecretLayer::reportAchievement(r.achievement);
		updateMessageLabel(r.reply);
		_messageLabel->setColor(cyan);
		GameToolbox::limitLabelWidth(_messageLabel, 300.f, 0.8f, 0.f);
		_selectedThread = 0;
		return;
	}

	if (code == "thechallenge")
	{
		if (GameStatsManager::getUGV(kChallengeUGV))
			return nextMessage();
		updateMessageLabel("My level? You want to try it!?");
		_messageLabel->setColor(cyan);
		_selectedThread = 0;
		showSecretLevel();
		return;
	}

	if (code == "cod3breaker")
	{
		updateMessageLabel(" ");
		_selectedThread = 0;
		if (secretNumber() <= 0)
			generateSecretNumber();
		Layer* numberLayer = Layer::create();   // SecretNumberLayer::create (0x57f540)
		addChild(numberLayer, 100);
		playNumberEffect(numberLayer, secretNumber());
		return;
	}

	if (input.empty())
		return nextMessage();

	std::string reply;
	if (code == "unicorn")
		reply = "Why do they have a horn?";
	else if (code == "rubrubpowah123")
		reply = "Ultimate Haxxor mode enabled. Not...";
	else if (code == "battop")
		reply = "He could be watching us right now...";
	else if (code == "kappa")
		reply = "There is no Kappa icon...";
	else if (code == "robtop")
		reply = "RUBRUBRUBRUBRUBRUB";
	else
		reply = getErrorMessage();
	updateMessageLabel(reply);
	_selectedThread = 0;
	_messageLabel->setColor(Color32(255, 150, 0));
}

// 0x57ca50
void SecretLayer2::textInputOpened()
{
	if (_searchInput->getString().empty())
		_searchInput->setDisplayText(" ");
}

// 0x57cbb0
void SecretLayer2::textInputClosed()
{
	updateSearchLabel(_searchInput->getString());
}

// 0x57cc90
void SecretLayer2::updateSearchLabel(const std::string& text)
{
	Label* label = _searchInput->getTextLabel();
	Color32 color(255, 255, 255);
	if (text.empty() || text == "...")
	{
		_searchInput->setDisplayText("...");
		color = Color32(108, 153, 216);
	}
	if (label)
		label->setColor(color);
}

// 0x57cfb0
void SecretLayer2::updateMessageLabel(const std::string& text)
{
	_messageLabel->setString(text);
	GameToolbox::limitLabelWidth(_messageLabel, 320.f, 0.6f, 0.f);
}

// 0x57d040: a thread now and then (more likely the longer the basic lines run), else a basic line
std::string SecretLayer2::getMessage()
{
	if (_selectedThread == 0)
	{
		const float threshold = 1.f - (float)_basicMessageCount * 0.05f;
		if (rand01() > threshold)
		{
			const unsigned count = (unsigned)_messageThreads.size();
			unsigned tag;
			if (_threadTag >= 0)
				tag = (unsigned)(_threadTag + 1);
			else
				tag = (unsigned)(int)std::round(rand01() * (float)(int)(count - 1));
			_threadTag = (int)tag;
			if (tag >= count)
				_threadTag = 0;
			if (count)
				_selectedThread = _messageThreads[(size_t)_threadTag];
			_threadMessageIndex = 0;
		}
	}
	return _selectedThread ? getThreadMessage() : getBasicMessage();
}

// 0x57d1b0: the selected thread's next line; its last line ends the thread
std::string SecretLayer2::getThreadMessage()
{
	_basicMessageCount = 0;
	std::string text = "zzzzzzZZZZZZZZZ";
	const int i = _threadMessageIndex;
	auto end = [this, &text](const char* last) {
		text = last;
		_selectedThread = 0;
	};
	switch (_selectedThread)
	{
	case 1:
		switch (i)
		{
		case 0: text = "Oh my head..."; break;
		case 1: text = "I feel so drained"; break;
		case 2: text = "Would be nice to get some energy"; break;
		case 3: text = "You know, for my head..."; break;
		case 4: end("Nothing? Ok..."); break;
		default: break;
		}
		break;
	case 3:
		switch (i)
		{
		case 0: text = "I heard what you did"; break;
		case 1: text = "You little thief"; break;
		case 2: text = "You took 'Spookys' coin"; break;
		case 3: text = "That is pure evil..."; break;
		case 4: text = "I like it"; break;
		case 5: text = "I know what you're thinking"; break;
		case 6: text = "But you will never get my coin..."; break;
		case 7: text = "I keep it safe"; break;
		case 8:
			end("Too clever for you...");
			GameStatsManager::setUGV(kThread3UGV, true);
			break;
		default: break;
		}
		break;
	case 4:
		switch (i)
		{
		case 0: text = "This is thread 4"; break;
		case 1: end("Thread 4 end"); break;
		default: break;
		}
		break;
	case 5:
		switch (i)
		{
		case 0: text = "So... there is a tree"; break;
		case 1: text = "A very short tree"; break;
		case 2: text = "In this tree there lives a Witch"; break;
		case 3: text = "A very short Witch"; break;
		case 4: text = "The Witch stinks of fish"; break;
		case 5: text = "My question to you is this..."; break;
		case 6: text = "On a scale from tree to fish"; break;
		case 7: end("How many shinies do you have?"); break;
		default: break;
		}
		break;
	case 6:
		switch (i)
		{
		case 0: text = "..."; break;
		case 1: text = "Might as well give you a riddle"; break;
		case 2: text = "Since you insist on staying"; break;
		case 3: text = "'I have always been odd'"; break;
		case 4: text = "'Remove my start and I am even'"; break;
		case 5: text = "'When you complete this riddle'"; break;
		case 6: text = "'I hope you are leaving'"; break;
		case 7: end("Can you go now?"); break;
		default: break;
		}
		break;
	case 8:
		switch (i)
		{
		case 0: text = "Which came first?"; break;
		case 1: text = "The chicken or the egg?"; break;
		case 2: text = "..."; break;
		case 3: text = "The egg, of course."; break;
		case 4: text = "Then the egg laid the chicken"; break;
		case 5: text = "... and the chicken said"; break;
		case 6: text = "The password is on fire"; break;
		case 7: end("I need to get some rest..."); break;
		default: break;
		}
		break;
	case 9:
		switch (i)
		{
		case 0: text = "Remember the 2.1 Awards?"; break;
		case 1: end("me neither"); break;
		default: break;
		}
		break;
	case 10:
		switch (i)
		{
		case 0: text = "It's been so long"; break;
		case 1: text = "I feel like I've forgotten something"; break;
		case 2: text = "..."; break;
		case 3: end("Where's that smoke coming from?"); break;
		default: break;
		}
		break;
	case 20:
		switch (i)
		{
		case 0: text = "Want to hear a secret?"; break;
		case 1: text = "Just don't tell RubRub"; break;
		case 2: text = "I am building my own level"; break;
		case 3: text = "I call it \"The Challenge\""; break;
		case 4: text = "Hope it gets featured"; break;
		case 5: text = "But probably not..."; break;
		case 6: end("RubRub will never notice me"); break;
		default: break;
		}
		break;
	default: text = "zzzZZZZ"; break;
	}
	++_threadMessageIndex;
	return text;
}

// 0x57d8b0: the lines in order from a random start (0, or 9 one time in five)
std::string SecretLayer2::getBasicMessage()
{
	++_basicMessageCount;
	int index = _basicMessageIndex >= 0 ? _basicMessageIndex + 1 : (rand01() > 0.8f ? 9 : 0);
	_basicMessageIndex = index;
	if (index >= 30)
	{
		_basicMessageIndex = 0;
		index = 0;
	}
	switch (index)
	{
	case 0: return "I have heard about you";
	case 1: return fmt::format("{} the sneaky one...", playerName());
	case 2: return "You think you can fool me";
	case 3: return "You are deeply mistaken";
	case 4: return "Go away!";
	case 5: return "I should have hid this room better...";
	case 6: return "You're not supposed to be in here...";
	case 7: return "RubRub won't like this...";
	case 8: return "zzzZZZZ...";
	case 10: return "Why you touch my stuff?";
	case 11: return "RubRub better not find you in here...";
	case 12: return "Can't you just leave?";
	case 13: return "This is not the room you are looking for...";
	case 14: return "Sneaky sneaky...";
	case 15: return "It's my precious...";
	case 16: return "You shall not pass!";
	case 17: return "Don't push the button!";
	case 18: return "You're gonna get me in trouble...";
	case 19: return "This is getting ridiculus...";
	case 20: return "Go collect some stars";
	case 21: return "Maybe there are new levels?";
	case 22: return "Just, stop bothering me";
	case 23: return "I'm gonna stop talking";
	case 24: return "...";
	case 25: return "......";
	case 26: return "GAH!";
	case 27: return "You're hopeless...";
	case 28: return "Really, still here?";
	case 29: return "Fine, press the button";
	default: return "Don't touch that!";   // 9
	}
}

// 0x57e3b0: a wrong code; the lines in order from a random start
std::string SecretLayer2::getErrorMessage()
{
	int index = _errorMessageIndex >= 0 ? _errorMessageIndex + 1 : (int)std::round(rand01() * 30.f);
	_errorMessageIndex = index;
	if (index >= 30)
	{
		_errorMessageIndex = 0;
		index = 0;
	}
	switch (index)
	{
	case 0: return "No, just no";
	case 1: return "Swing and a miss!";
	case 2: return "I told you, it wont work...";
	case 3: return "Door is now open. Oh wait, no it's not.";
	case 4: return "Is that actually your guess?";
	case 5: return fmt::format("Go home {}.", playerName());
	case 6: return "Nope";
	case 7: return "Give up, please";
	case 8: return "Door is still locked";
	case 9: return "That tickles!";
	case 10: return "Try harder please";
	case 11: return "Don't make me angry";
	case 12: return "You won't like me when im angry...";
	case 13: return "Oh no, you just unlocked... NOTHING";
	case 14: return "Only 3 attempts left!";
	case 15: return "Only 2 attempts left!";
	case 16: return "LAST ATTEMPT!";
	case 17: return "Just kidding, unlimited attempts";
	case 18: return "Maybe you should do something else?";
	case 19: return "This is getting ridiculus...";
	case 20: return "Go collect some stars";
	case 21: return "How about no?";
	case 22: return fmt::format("{}, please give up...", playerName());
	case 23: return "Error, error. Bad answers.";
	case 24: return "Failure";
	case 25: return "May I suggest thinking?";
	case 26: return "WRONG";
	case 27: return "You're hopeless...";
	case 28: return "Really, still here?";
	case 29: return fmt::format("What kind of name is {} anyway?", playerName());
	default: return "Don't touch that!";
	}
}

// 0x57ef90: the Keymaster's coin flies out of the message
void SecretLayer2::playCoinEffect()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 pos(win.width * 0.5f, win.height * 0.5f + 50.f);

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
	if (auto cw = CircleWave::create(0.3f, Color32(255, 255, 0, 255), 5.f, 60.f, false, false, 4.f, true))
	{
		cw->setPosition(pos);
		addChild(cw, 0);
	}

	Sprite* coin = Sprite::createWithSpriteFrameName("secretCoin_01_001.png");
	addChild(coin, 2);
	coin->setPosition(pos);
	Vector<SpriteFrame*> frames;
	for (int i = 1; i <= 4; i++)
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}_01_{:03d}.png", "secretCoin", i)))
			frames.pushBack(f);
	coin->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.05f))));

	const float r = rand01();
	const Vec2 side((r + r - 1.f) * 50.f + pos.x, pos.y - 60.f);
	BezierConfig bz;
	bz.controlPoint_1 = Vec2(pos.x, pos.y + 90.f);
	bz.controlPoint_2 = Vec2(side.x, pos.y + 180.f);
	bz.endPosition = Vec2(side.x, side.y - 20.f);
	coin->runAction(Sequence::create(BezierTo::create(0.75f, bz), RemoveSelf::create(), nullptr));
	coin->runAction(Sequence::create(DelayTime::create(0.5f), FadeOut::create(0.3f), nullptr));
}

// 0x57f430
void SecretLayer2::onBack()
{
	_searchInput->detach();
	_keypadEnabled = false;
	GameManager::getInstance()->playMenuMusic();   // fadeInMenuMusic
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, CreatorLayer::scene()));
	_exiting = true;
}

// 0x57f4e0
void SecretLayer2::keyBackClicked()
{
	if (_keypadEnabled)
		onBack();
}

// 0x57f4f0: GD unloads SecretSheet when leaving through onBack; OpenDash keeps it loaded from the start (LoadingLayer)
void SecretLayer2::onExit()
{
	Layer::onExit();
}

// OPENDASH_SMOKE=ui:vault[:<code>]: the vault; a code is typed and the Keymaster pressed after a second
OD_SMOKE_UI(vault)
{
	Scene* scene = SecretLayer2::scene();
	Director::getInstance()->replaceScene(scene);
	if (arg.empty())
		return;
	scene->runAction(Sequence::create(DelayTime::create(1.f), CallFunc::create([scene, arg] {
		for (Node* layer : scene->getChildren())
			if (auto vault = dynamic_cast<SecretLayer2*>(layer))
			{
				for (Node* child : vault->getChildren())
					if (auto input = dynamic_cast<GDTextInput*>(child))
						input->setString(arg);
				for (Node* child : vault->getChildren())
					if (auto menu = dynamic_cast<GDMenu*>(child); menu && menu->getChildrenCount() > 1)
						if (auto submit = dynamic_cast<MenuItemSpriteExtra*>(menu->getChildren().at(1)))
							submit->activate();
			}
	}), nullptr));
}
