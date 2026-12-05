#include "SecretLayer4.h"
#include "GameToolbox/rand.h"
#include "WindowLayout.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

#include "DialogLayer.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJChestSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GetGJRewards.h"
#include "LevelSelectLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "RewardUnlockLayer.h"
#include "SecretLayer.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"

#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

USING_NS_AX;

namespace
{
	// MSVC rand(): 0..32767
	float rand01() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }

	const Color32 kWhite(255, 255, 255);   // 0x704650
	const Color32 kGreen(0, 255, 0);       // 0x704654

	// GameManager m_playerName; GD starts it as "Player", OpenDash leaves the key unset
	std::string playerName()
	{
		std::string name = GameManager::getInstance()->get<std::string>("playerName");
		return name.empty() ? "Player" : name;
	}
}

SecretLayer4* SecretLayer4::create()
{
	auto* layer = new (std::nothrow) SecretLayer4();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

Scene* SecretLayer4::scene()
{
	Scene* scene = Scene::create();
	if (SecretLayer4* layer = SecretLayer4::create())
		scene->addChild(layer);
	return WindowLayout::rebuildable(scene, [] { return SecretLayer4::scene(); });
}

// 0x585340
bool SecretLayer4::init()
{
	if (!Layer::init())
		return false;

	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("SecretSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("SecretSheet.plist"));

	GameManager::getInstance()->fadeInMusic("secretLoop03.mp3");
	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (_keypadEnabled && (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK))
			keyBackClicked();
	});

	const Size win = Director::getInstance()->getVisibleSize();

	// one riddle thread per Gatekeeper achievement not earned yet
	for (int i = 1; i <= 7; i++)
		if (!GameStatsManager::isAchievementEarned(fmt::format("geometry.ach.v3.secret0{}", i)))
			_messageThreads.push_back(i);

	// first visit: the Gatekeeper speaks after 0.8 s; the first basic line is then "Why have I been awoken?"
	if (!GameStatsManager::getUGV("9"))
	{
		runAction(Sequence::create(DelayTime::create(0.8f), CallFunc::create([this] { showFirstDialog(); }), nullptr));
		_basicMessageIndex = 30;
	}

	Sprite* background = Sprite::create("GJ_gradientBG.png");
	background->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(background, -3);
	background->setScaleX((win.width + 10.f) / background->getTextureRect().size.width);
	background->setScaleY((win.height + 10.f) / background->getTextureRect().size.height);
	background->setPosition(Vec2(-5.f, -5.f));
	background->setColor(Color32(75, 10, 0));

	Label* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Chamber of Time");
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
	_searchInput->setCharLimit(100);
	_searchInput->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
	updateSearchLabel("");

	MenuItemSpriteExtra* back = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	back->setSizeMult(1.5f);
	GDMenu* menu = GDMenu::createWithItems({back});
	addChild(menu, 1);
	menu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back hint not ported

	// the lock sits in an 80 x 80 node
	Node* lockNode = Node::create();
	lockNode->setContentSize(Size(80.f, 80.f));
	Sprite* lock = Sprite::createWithSpriteFrameName("GJ_secretLock3_001.png");
	lockNode->addChild(lock);
	lock->setPosition(Vec2(40.f, 40.f));
	_submitButton = MenuItemSpriteExtra::create(lockNode, [this](Node*) { onSubmit(); });
	menu->addChild(_submitButton);
	_submitButton->setPosition(menu->convertToNodeSpace(Vec2(win.width * 0.5f, win.height * 0.5f - 20.f)));
	_submitButton->setSizeMult(1.f);

	// the bottom-right chest (special chest "0003")
	if (!GameStatsManager::isSpecialChestUnlocked("0003"))
	{
		GDMenu* chestMenu = GDMenu::create();
		addChild(chestMenu, 10);
		GJRewardItem* item = GameStatsManager::specialChestForKey("0003");
		GJChestSprite* chest = GJChestSprite::create(item ? item->_rewardType : 0);
		chest->switchToState(2, false);
		chest->setScale(0.6f);
		auto chestItem = MenuItemSpriteExtra::create(chest, [this](Node* sender) { onChest01(sender); });
		chestItem->useGDItemScale();
		chestItem->_selectSound = "chestClick.ogg";
		chestItem->setContentSize(Size(60.f, 48.f));
		chest->setPosition(Vec2(chestItem->getContentSize().width * 0.5f, chestItem->getContentSize().height * 0.5f));
		chestMenu->addChild(chestItem);
		chestItem->setPosition(chestMenu->convertToNodeSpace(Vec2(win.width - 60.f, 60.f)));
	}
	return true;
}

// 0x5864b0
void SecretLayer4::onChest01(Node* sender)
{
	if (auto item = dynamic_cast<MenuItemSpriteExtra*>(sender))
		item->setEnabled(false);
	sender->setVisible(false);
	if (GJRewardItem* reward = GameStatsManager::unlockSpecialChest("0003"))
	{
		GameStatsManager::save();
		auto layer = RewardUnlockLayer::create(reward->_rewardType, nullptr);
		addChild(layer, 100);
		layer->showCollectReward(reward);
	}
}

// 0x586620: the code is lower-cased and its spaces removed
void SecretLayer4::onSubmit()
{
	const std::string raw = _searchInput->getString();
	std::string code = raw;
	for (char& c : code)
		c = (char)std::tolower((unsigned char)c);
	for (size_t pos; (pos = code.find(' ')) != std::string::npos;)
		code.erase(pos, 1);
	_searchInput->setString("");

	auto earned = [](const char* id) { return GameStatsManager::isAchievementEarned(id); };

	const char* achievement = nullptr;
	const char* reply = nullptr;
	// "ariver" / "avolcano" also count
	if (code == "darkness") achievement = "geometry.ach.v3.secret01", reply = "Impressive";
	else if (code == "silence") achievement = "geometry.ach.v3.secret02", reply = "Something you always ruin...";
	else if (code == "river" || code == "ariver") achievement = "geometry.ach.v3.secret03", reply = "Be like water my friend";
	else if (code == "hunger") achievement = "geometry.ach.v3.secret04", reply = "A pizza would be nice";
	else if (code == "volcano" || code == "avolcano") achievement = "geometry.ach.v3.secret05", reply = "Hot answer, well done";
	else if (code == "backontrack") achievement = "geometry.ach.v3.secret06", reply = "That's some skill";
	else if (code == "givemehelper") achievement = "geometry.ach.v3.secret07", reply = "Is that even a real thing...";
	else if (!raw.empty())
	{
		updateMessageLabel(getErrorMessage());
		_selectedThread = 0;
		_messageLabel->setColor(Color32(255, 150, 0));
		return;
	}

	if (achievement && !earned(achievement))
	{
		SecretLayer::reportAchievement(achievement);
		updateMessageLabel(reply);
		_messageLabel->setColor(Color32(0, 255, 255));
		GameToolbox::limitLabelWidth(_messageLabel, 400.f, 0.8f, 0.f);
		_selectedThread = 0;
		return;
	}

	// an empty code, or a riddle already solved
	const int oldThread = _selectedThread;
	updateMessageLabel(getMessage());
	_messageLabel->setColor((oldThread > 0 || _selectedThread > 0) ? kGreen : kWhite);
}

void SecretLayer4::textInputOpened()
{
	if (_searchInput->getString().empty())
		_searchInput->setDisplayText(" ");
}

void SecretLayer4::textInputClosed()
{
	updateSearchLabel(_searchInput->getString());
}

void SecretLayer4::updateSearchLabel(const std::string& text)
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

void SecretLayer4::updateMessageLabel(const std::string& text)
{
	_messageLabel->setString(text);
	GameToolbox::limitLabelWidth(_messageLabel, 320.f, 0.6f, 0.f);
}

// 0x587ae0: with no thread running, each basic message raises the chance (5% a message) that a riddle starts
std::string SecretLayer4::getMessage()
{
	if (!_selectedThread)
	{
		const float threshold = 1.f - (float)_basicMessageCount * 0.05f;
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

// 0x587c50: the riddle's next line; its last line ends it
std::string SecretLayer4::getThreadMessage()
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
	case 1:
		return line({"I hide behind rocks and rills", "under the mountains and hills", "I cannot be seen or felt",
					 "nor heard or smelt", "the more I am the less you see", "what am I?"});
	case 2:
		return line({"Shh, quiet!", "Can you feel it closing in?", "Shadows creep where it begins", "Speak its name and it is gone",
					 "from every moment dusk till dawn"});
	case 3:
		return line({"What always runs, but never walks", "Often murmurs, never talks", "Has a bed, but never sleeps",
					 "Has a mouth, but never eats?"});
	case 4:
		return line({"The less you consume", "the stronger I become", "wait too long", "and death will come", "What am I?"});
	case 5:
		return line({"My thunder comes before my lightning", "My lightning comes before my rain",
					 "My rain dries up all the land it touches", "What am I?"});
	case 6:
		return line({"Legend tells of a level so hard no one can beat it", "Anything harder than it is impossible",
					 "Don't even get me started"});
	case 7:
		return line({"Good levels are hard to find sometimes", "Wish I had someone who could find them for me", "...",
					 "Forget it..."});
	default:
		return "zzzZZZZ";
	}
}

// 0x588530: random start in 0..20, then in order; past 20 back to the first
std::string SecretLayer4::getBasicMessage()
{
	++_basicMessageCount;
	int index;
	if (_basicMessageIndex >= 0)
		index = _basicMessageIndex + 1;
	else
		index = (int)std::roundf(rand01() * 20.f);
	_basicMessageIndex = index;
	if (index > 20)
	{
		_basicMessageIndex = 0;
		index = 0;
	}
	switch (index)
	{
	case 0: return "Why have I been awoken?";
	case 1: return "Leave this place";
	case 2: return "You are not welcome here";
	case 3: return "None shall pass";
	case 4: return "You test my patience";
	case 6: return "How long will you keep this up?";
	case 7: return "Don't you have other things to do?";
	case 9: return "Gah I can't stand this anymore!";
	case 10: return "The smell, it's killing me";
	case 11: return "Can you smell it?";
	case 12: return "Chicken, burning chicken";
	case 13: return "El pollo ardiente...";
	case 14: return "Ok, playtime is over";
	case 15: return "Tick tock";
	case 16: return "Time is running out";
	case 18: return "Really? Still here?";
	case 19: return "This is my first conversation in 1000 years";
	case 20: return "Not what I was hoping for...";
	default: return "...";   // 5, 8 and 17 have no line of their own
	}
}

// SecretLayer2::getErrorMessage (0x57e3b0): random start in 0..30, then in order; past 29 back to the first
std::string SecretLayer4::getErrorMessage()
{
	int index;
	if (_errorMessageIndex >= 0)
		index = _errorMessageIndex + 1;
	else
		index = (int)std::roundf(rand01() * 30.f);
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

// 0x588070
void SecretLayer4::showFirstDialog()
{
	GameStatsManager::setUGV("9", true);
	const Color32 white(255, 255, 255);
	Vector<DialogObject*> lines;
	lines.pushBack(DialogObject::create("The Gatekeeper", "Wait, you are not <cl>RubRub</c>...", 3, 1.f, true, white));
	lines.pushBack(DialogObject::create("The Gatekeeper", "You seem to be skilled in the art of <co>deception</c>...", 3, 1.f, false, white));
	lines.pushBack(DialogObject::create("The Gatekeeper", "But it does not matter, your <cl>trickery</c> ends here.", 3, 1.f, false, white));
	lines.pushBack(DialogObject::create("The Gatekeeper",
										"<cr>Leave now, <d010>before you cause more problems<d010>.<d010>.<d010>.</c>", 3, 1.f, false, white));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	addChild(dialog, 100);
	const Size win = Director::getInstance()->getVisibleSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateIn(2);
}

// 0x588d00
void SecretLayer4::onBack()
{
	_searchInput->detach();
	_keypadEnabled = false;
	GameManager::getInstance()->playMenuMusic();   // GameManager::fadeInMenuMusic
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelSelectLayer::scene(23)));
	_exiting = true;
}

// 0x588dc0
void SecretLayer4::keyBackClicked()
{
	onBack();
}
