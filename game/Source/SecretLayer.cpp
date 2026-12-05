#include "SecretLayer.h"
#include "GameToolbox/rand.h"
#include "WindowLayout.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string_view>

#include "AchievementNotifier.h"
#include "CircleWave.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "MenuItemSpriteExtra.h"
#include "MenuLayer.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"
#include "OnlineUI.h"

#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

USING_NS_AX;

namespace
{
	// AchievementManager::addManualAchievements: id, title, achievedDescription, unachievedDescription, icon, limits
	struct AchievementRow
	{
		const char* id;
		const char* title;
		const char* achieved;
		const char* unachieved;
		const char* unlock;
		int limit;
	};
	const AchievementRow kAchievements[] = {
#include "AchievementUnlocks.inc"
	};

	// GameManager::getUnlockForAchievement (0x277870) + the key completedAchievement stores: colorKey (0x277680)
	// "c<type == 2>_<id>" for color / color2, else iconKey (0x2771b0) of unlockTypeToIconType
	std::string unlockKeyForIcon(std::string_view icon)
	{
		const size_t sep = icon.find('_');
		if (sep == std::string_view::npos)
			return "";
		const std::string_view prefix = icon.substr(0, sep);
		const int id = std::atoi(std::string(icon.substr(sep + 1)).c_str());
		const char* key = nullptr;
		if (prefix == "icon") key = "i_";
		else if (prefix == "ship") key = "ship_";
		else if (prefix == "ball") key = "ball_";
		else if (prefix == "bird") key = "bird_";
		else if (prefix == "dart") key = "dart_";
		else if (prefix == "robot") key = "robot_";
		else if (prefix == "spider") key = "spider_";
		else if (prefix == "death") key = "death_";
		else if (prefix == "item") key = "item_";
		else if (prefix == "swing") key = "swing_";
		else if (prefix == "jetpack") key = "jetpack_";
		else if (prefix == "shipstreak") key = "shipstreak_";
		else if (prefix == "color") key = "c1_";
		else if (prefix == "color2") key = "c0_";
		else if (prefix == "special") key = "special_";
		if (!key)
			return "";
		return key + std::to_string(id);
	}

	// MSVC rand(): 0..32767
	float rand01() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }

	const Color32 kWhite(255, 255, 255);   // 0x704638
	const Color32 kGreen(0, 255, 0);       // 0x704634
}

void SecretLayer::reportAchievement(const std::string& id)
{
	if (GameStatsManager::isAchievementEarned(id))
		return;
	const AchievementRow* row = nullptr;
	for (const AchievementRow& r : kAchievements)
		if (id == r.id)
		{
			row = &r;
			break;
		}
	auto gm = GameManager::getInstance();
	if (row)
	{
		const std::string key = unlockKeyForIcon(row->unlock);
		if (!key.empty())
			gm->set<bool>("gm_unlock_" + key, true);
	}
	GameStatsManager::reportAchievement(id);
	if (row)
		AchievementNotifier::sharedState()->notifyAchievement(row->title, row->achieved, row->unlock, false);
}

SecretLayer* SecretLayer::create()
{
	auto* layer = new (std::nothrow) SecretLayer();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

Scene* SecretLayer::scene()
{
	Scene* scene = Scene::create();
	if (SecretLayer* layer = SecretLayer::create())
		scene->addChild(layer);
	return WindowLayout::rebuildable(scene, [] { return SecretLayer::scene(); });
}

// 0x572490
bool SecretLayer::init()
{
	if (!Layer::init())
		return false;

	GameManager::getInstance()->fadeInMusic("secretLoop.mp3");
	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (_keypadEnabled && (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK))
			keyBackClicked();
	});

	const Size win = Director::getInstance()->getVisibleSize();

	// the message threads (CCDictionary of nodes tagged with their key), in insertion order
	struct Thread
	{
		const char* achievement;   // the thread is added while this one is below 100%
		int tag;
	};
	const Thread threads[] = {{"geometry.ach.secret06", 6},  {nullptr, 101}, {"geometry.ach.secret07", 7},  {nullptr, 102},
							  {"geometry.ach.secret08", 8},  {nullptr, 103}, {"geometry.ach.secret09", 9},  {nullptr, 104},
							  {"geometry.ach.secret10", 10}, {nullptr, 105}, {"geometry.ach.secret13", 13}, {nullptr, 120},
							  {"geometry.ach.secret14", 14}, {nullptr, 121}, {"geometry.ach.secret15", 15},
							  {"geometry.ach.secret16", 16}, {"geometry.ach.secret17", 17}, {"geometry.ach.secret19", 19}};
	for (const Thread& t : threads)
		if (!t.achievement || !GameStatsManager::isAchievementEarned(t.achievement))
			_messageThreads.push_back(t.tag);
	// the GateKeeper thread: Cold as Ice not earned and UGV "2"
	if (!GameStatsManager::isAchievementEarned("geometry.ach.v2.secret03") && GameStatsManager::getUGV("2"))
		_messageThreads.push_back(11);

	Sprite* background = Sprite::create("GJ_gradientBG.png");
	background->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(background, -3);
	background->setScaleX((win.width + 10.f) / background->getTextureRect().size.width);
	background->setScaleY((win.height + 10.f) / background->getTextureRect().size.height);
	background->setPosition(Vec2(-5.f, -5.f));
	background->setColor(Color32(0, 75, 100));

	Label* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "The Vault");
	title->setScale(1.f);
	addChild(title);
	title->setPosition(Vec2(win.width * 0.5f, win.height - 24.f));

	const Vec2 inputPos(win.width * 0.5f, win.height * 0.5f + 50.f);

	_messageLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	addChild(_messageLabel);
	_messageLabel->setPosition(inputPos + Vec2(0.f, 43.f));
	updateMessageLabel(getMessage());

	auto inputBackground = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	inputBackground->setContentSize(Size(200.f, 40.f));
	addChild(inputBackground, -2);
	inputBackground->setPosition(inputPos);
	inputBackground->setColor(Color32(0, 0, 0));
	inputBackground->setOpacity(100);   // after the colour: setColor(Color32) also sets the alpha

	_searchInput = GDTextInput::create(180.f, 50.f, "...", "bigFont.fnt");
	addChild(_searchInput, 20);
	_searchInput->onOpened = [this](GDTextInput*) { textInputOpened(); };
	_searchInput->onClosed = [this](GDTextInput*) { textInputClosed(); };
	_searchInput->setPosition(inputPos);
	_searchInput->setMaxLabelScale(0.7f);
	_searchInput->setMaxLabelWidth(180.f);
	_searchInput->setCharLimit(20);
	_searchInput->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
	updateSearchLabel("");

	MenuItemSpriteExtra* back = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	back->setSizeMult(1.5f);
	GDMenu* menu = GDMenu::createWithItems({back});
	addChild(menu, 1);
	menu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back hint not ported

	_submitButton = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_secretLock_001.png"),
												[this](Node*) { onSubmit(); });
	menu->addChild(_submitButton);
	_submitButton->setPosition(menu->convertToNodeSpace(Vec2(win.width * 0.5f, win.height * 0.5f - 20.f)));
	_submitButton->setSizeMult(0.7f);
	return true;
}

// 0x5738b0: the code is lower-cased and its spaces removed; all codes are checked here
void SecretLayer::onSubmit()
{
	std::string code = _searchInput->getString();
	for (char& c : code)
		c = (char)std::tolower((unsigned char)c);
	// GameManager m_playerName; GD starts it as "Player", OpenDash leaves the key unset
	std::string playerName = GameManager::getInstance()->get<std::string>("playerName");
	if (playerName.empty())
		playerName = "Player";
	for (char& c : playerName)
		c = (char)std::tolower((unsigned char)c);
	for (size_t pos; (pos = code.find(' ')) != std::string::npos;)
		code.erase(pos, 1);

	_searchInput->setString("");
	const int doomedIndex = _doomedIndex;
	_doomedIndex = 0;

	auto earned = [](const char* id) { return GameStatsManager::isAchievementEarned(id); };
	auto found = [this](const char* achievement, const char* reply) {
		reportAchievement(achievement);
		updateMessageLabel(reply);
		_selectedThread = 0;
	};

	bool wrong = false;
	if (code == "lenny")
	{
		if (!earned("geometry.ach.secret05")) found("geometry.ach.secret05", "Noooooo!!!!");
		else wrong = true;
	}
	else if (code == "sparky")
	{
		if (!earned("geometry.ach.secret06"))
		{
			GameToolbox::playEffect("highscoreGet02.ogg", 1.f, 1.f);
			reportAchievement("geometry.ach.secret06");
			GameStatsManager::storeSecretCoin("secret06", false);
			GameStatsManager::incrementStat("8", 1);
			updateMessageLabel("My coin.. NOOOOOO!!!");
			playCoinEffect();
			_selectedThread = 0;
		}
		else
			wrong = true;
	}
	else if (code == "spooky")
	{
		if (!earned("geometry.ach.secret07")) found("geometry.ach.secret07", "WHAT!? How did you know my name!?!");
		else wrong = true;
	}
	else if (code == "blockbite")
	{
		if (!earned("geometry.ach.secret08")) found("geometry.ach.secret08", "How do you know my secrets!?");
		else wrong = true;
	}
	else if (code == "robotop")
	{
		if (!earned("geometry.ach.secret09")) found("geometry.ach.secret09", "So he told you?...");
		else wrong = true;
	}
	// "a head" cannot match: the spaces are already gone
	else if (code == "ahead" || code == "a head")
	{
		if (!earned("geometry.ach.secret10")) found("geometry.ach.secret10", "You learn quickly!");
		else wrong = true;
	}
	else if (code == "mule")
	{
		if (!earned("geometry.ach.secret13")) found("geometry.ach.secret13", "Ah, right you are.");
		else wrong = true;
	}
	else if (code == "neverending")
	{
		if (!earned("geometry.ach.secret14")) found("geometry.ach.secret14", "You're pretty good at this");
		else wrong = true;
	}
	else if (code == "gandalfpotter")
	{
		if (!earned("geometry.ach.secret15")) found("geometry.ach.secret15", "That was weird...");
		else wrong = true;
	}
	else if (code == playerName)
	{
		if (!earned("geometry.ach.secret17")) found("geometry.ach.secret17", "He could be watching right now...");
		else wrong = true;
	}
	else if (code == "finalboss")
	{
		if (!earned("geometry.ach.secret19")) found("geometry.ach.secret19", "Maybe Rub should add some of these");
		else wrong = true;
	}
	else if (earned("geometry.ach.secret16"))
		wrong = true;
	else
	{
		// the numbers, one per submit, in order
		static const char* const kNumbers[6] = {"8", "16", "30", "32", "46", "84"};
		if (doomedIndex < 0 || doomedIndex > 5 || code != kNumbers[doomedIndex])
			wrong = true;
		else
		{
			Color32 color(255, 100, 0);
			switch (doomedIndex)
			{
			case 0: updateMessageLabel(getBasicMessage()); color = kWhite; break;
			case 1: updateMessageLabel("..."); color = kWhite; break;
			case 2: updateMessageLabel("What do you think you're doing?"); break;
			case 3: updateMessageLabel("Those numbers, aren't they..."); break;
			case 4: updateMessageLabel("NO NO NO NO!!!"); break;
			default: updateMessageLabel("GAH!! You have doomed us all!"); break;
			}
			_doomedIndex = doomedIndex + 1;
			_messageLabel->setColor(color);
			if (_doomedIndex > 5)
			{
				_doomedIndex = 0;
				reportAchievement("geometry.ach.secret16");
			}
			_selectedThread = 0;
		}
	}

	if (!wrong)
		return;
	const int oldThread = _selectedThread;
	_messageLabel->setString(getMessage());
	GameToolbox::limitLabelWidth(_messageLabel, 320.f, 0.6f, 0.f);
	Color32 color = kWhite;
	if (oldThread > 0 || _selectedThread > 0)
		color = (_selectedThread > 100 || oldThread > 100) ? Color32(0, 255, 200) : kGreen;
	_messageLabel->setColor(color);
}

// 0x575410
void SecretLayer::textInputOpened()
{
	if (_searchInput->getString().empty())
		_searchInput->setDisplayText(" ");
}

// 0x575570
void SecretLayer::textInputClosed()
{
	updateSearchLabel(_searchInput->getString());
}

// 0x575650
void SecretLayer::updateSearchLabel(const std::string& text)
{
	Color32 color(255, 255, 255);
	if (text.empty() || text == "...")
	{
		_searchInput->setDisplayText("...");
		color = Color32(108, 153, 216);
	}
	if (Label* label = _searchInput->getTextLabel())
		label->setColor(color);
}

// 0x575970
void SecretLayer::updateMessageLabel(const std::string& text)
{
	_messageLabel->setString(text);
	GameToolbox::limitLabelWidth(_messageLabel, 320.f, 0.6f, 0.f);
}

// 0x575a00: with no thread running, each basic message raises the chance (8% a message) that a thread starts
std::string SecretLayer::getMessage()
{
	if (!_selectedThread && _doomedIndex <= 0)
	{
		const float threshold = 1.f - (float)_basicMessageCount * 0.08f;
		if (rand01() > threshold)
		{
			const int count = (int)_messageThreads.size();
			int tag;
			if (_threadTag >= 0)
				tag = _threadTag + 1;
			else
				tag = (int)std::roundf(rand01() * (float)(count - 1));
			_threadTag = tag;
			if (tag >= count)
				_threadTag = 0;
			if (count)
				_selectedThread = _messageThreads[_threadTag];
			_threadMessageIndex = 0;
		}
	}
	if (_selectedThread)
		return getThreadMessage();
	return getBasicMessage();
}

// 0x575b80: the thread's next line; its last line ends the thread
std::string SecretLayer::getThreadMessage()
{
	_basicMessageCount = 0;
	const int i = _threadMessageIndex++;
	auto line = [&](std::initializer_list<const char*> lines) -> std::string {
		const int n = (int)lines.size();
		if (i >= n)
			return "zzzzzzZZZZZZZZZ";
		if (i == n - 1)
			_selectedThread = 0;
		return lines.begin()[i];
	};
	switch (_selectedThread)
	{
	case 6:
		return line({"You're here for my gold, aren't you?", "I had a secret coin once", "It was so beautiful", "I called it 'Sparky'"});
	case 7:
		return line({"Don't tell RubRub, but I stole an icon", "He will never notice...", "I hid it with my name as the password",
					 "Muahahaha!"});
	case 8:
		return line({"You want a hint... don't you?", "I've hidden a password in the game", "I won't tell you where it is...",
					 "It's definitely not on the support page."});
	case 9:
		return line({"I like the new Robot mode", "I even have my own Robot", "RubRub gave it to me as a present",
					 "No, I won't give you a hint...", "I said no...", "You will have to ask RubRub..."});
	case 10:
		return line({"Ok, I will give you a hint.", "Without it, I'm dead.", "If I'm not, then I'm behind.", "What am I?",
					 "That didn't go very well..."});
	case 11:
	{
		std::string s = line({"So you met the GateKeeper...", "I heard he made fun of me", "Made fun of 'Sparky'...", "...",
							  "Like he has a better name", "What does 'Glubfub' mean anyway?", "I mean... oh no...",
							  "I DIDNT TELL YOU ANYTHING!"});
		if (i == 7)
			GameStatsManager::setUGV("3", true);
		return s;
	}
	case 13:
		return line({"Why are you still here?", "You're so stubborn", "Stubborn as a Fox...", "wait, that's not right",
					 "Gah, I forgot the word", "Those animals that are stubborn", "Nevermind..."});
	case 14:
		// the first line is overwritten by the second before it is shown
		return line({"It does get lonely sometimes", "It does get lonely sometimes", "It's so quiet...",
					 "Except for the annoying music", "Just keeps looping", "Over and over and over", "It never ends",
					 "It doesn't have an end", "...no ending", "That's like 5 hints"});
	case 15:
		return line({"There's a trail hidden somewhere", "But RubRub didn't tell me where", "...or what the password is",
					 "You will have to ask him", "Fly, you fool!", "...or use the force", "Whichever comes first",
					 "Sneaky hobbitses...", "Gryffindor!"});
	case 16:
		return line({"Secrets secrets secrets...", "It's hard to keep track of", "makes me feel Lost...",
					 "Maybe we are in a twilight zone?", "Reminds me of a book I read", "The pages were weird",
					 "Page one was page two", "Page three was page six", "Made it really hard to read"});
	case 17:
		return line({"I don't feel good about this...", "RubRub will be back soon", "...unless he's already here",
					 "Watching, waiting, lurking...", "He knows every move I make", "Every move YOU make",
					 "But maybe you can stop him?", "Maybe you are the key?"});
	case 19:
		return line({"What is the hardest Demon?", "...", "Even harder than Extreme Demons", "There must be more"});
	case 101:
		return line({"So... whats up?", "The back button is in the corner.", "Ready to leave yet?", "Whenever you're ready...",
					 "Fine, I can wait."});
	case 102:
		return line({"I have an idea for a gamemode", "You play as a cube", "that can jump", "...and there are spikes",
					 "nevermind..."});
	case 103:
		return line({"Look behind you!", "I thought I saw something", "Maybe it's just my imagination", "Or was it?",
					 "DUN DUN DUN!"});
	case 104:
		return line({"Don't you get tired of clicking?", "I mean, isn't it boring?", "Click click click", "Is that all you do?"});
	case 105:
		return line({"I heard a joke the other day", "Two cubes walk into a bar", "wait... did they walk or slide?",
					 "I don't think cubes can walk", "Nevermind..."});
	case 120:
		return line({"Are you always like this?", "I mean, what's the point?", "Let me guess, you're gonna push the button?",
					 "What a surprise..."});
	case 121:
		return line({"Roses are red", "Violets are blue", "Click the back button", "So I get rid of you"});
	default:
		return "zzzZZZZ";
	}
}

// 0x576910: random start in 0..10, then in order; past 29 back to the first
std::string SecretLayer::getBasicMessage()
{
	++_basicMessageCount;
	int index;
	if (_basicMessageIndex >= 0)
		index = _basicMessageIndex + 1;
	else
		index = (int)std::roundf(rand01() * 10.f);
	_basicMessageIndex = index;
	if (index >= 30)
	{
		_basicMessageIndex = 0;
		index = 0;
	}
	switch (index)
	{
	case 0: return "How did you get in here?!";
	case 1: return "What are you poking around for?";
	case 2: return "Don't you have better things to do?";
	case 3: return "There is no spoon";
	case 4: return "Go away!";
	case 5: return "I should have hid this room better...";
	case 6: return "You're not supposed to be in here...";
	case 7: return "RubRub won't like this...";
	case 8: return "zzzZZZZ...";
	case 10: return "Why U touch my stuff?";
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
	default: return "Don't touch that!";   // 9 has no line of its own
	}
}

// 0x577520: the Vault Keeper's coin flies off the lock
void SecretLayer::playCoinEffect()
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
	if (auto cw = CircleWave::create(0.3f, Color32(255, 255, 0, 255), 5.f, 60.f, false, false, 4.f))
	{
		cw->setPosition(pos);
		addChild(cw, 0);
	}

	Sprite* coin = Sprite::createWithSpriteFrameName("secretCoin_01_001.png");
	if (!coin)
		return;
	addChild(coin, 2);
	coin->setPosition(pos);
	Vector<SpriteFrame*> frames;
	for (int i = 1; i <= 4; i++)
		if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("secretCoin_01_{:03d}.png", i)))
			frames.pushBack(f);
	if (frames.size() == 4)
		coin->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.05f))));
	const float r = rand01();
	const Vec2 side(pos.x + (r + r - 1.f) * 50.f, pos.y - 60.f);
	ax::BezierConfig bz;
	bz.controlPoint_1 = Vec2(pos.x, pos.y + 90.f);
	bz.controlPoint_2 = Vec2(side.x, pos.y + 180.f);
	bz.endPosition = Vec2(side.x, side.y - 20.f);
	coin->runAction(Sequence::create(BezierTo::create(0.75f, bz), RemoveSelf::create(), nullptr));
	coin->runAction(Sequence::create(DelayTime::create(0.5f), FadeOut::create(0.3f), nullptr));
}

// 0x5779c0
void SecretLayer::onBack()
{
	_searchInput->detach();
	_keypadEnabled = false;
	GameManager::getInstance()->playMenuMusic();   // GameManager::fadeInMenuMusic
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, MenuLayer::scene()));
}

// 0x577a60
void SecretLayer::keyBackClicked()
{
	onBack();
}
