#include "CreatorLayer.h"
#include "GameToolbox/rand.h"
#include "WindowLayout.h"
#include "CreatorDestinations.h"
#include "ChallengesPage.h"
#include "DailyLevelPage.h"
#include <axmol/audio/AudioEngine.h>
#include "LevelBrowserLayer.h"
#include "LevelSearchLayer.h"
#include "LevelInfoLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuLayer.h"
#include "GDMenu.h"
#include "GJSearchObject.h"
#include "SecretLayer2.h"
#include "SecretRewardsLayer.h"
#include "AlertLayer.h"
#include "DialogLayer.h"
#include "GJPromoPopup.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "GameStatsManager.h"
#include "GameManager.h"
#include "GameLevelManager.h"
#include "GameToolbox/log.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "SmokeRegistry.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include <cmath>
#include <cstdlib>

USING_NS_AX;



// CreatorLayer::scene (0x135510); OpenDash's layer is the scene itself
Scene* CreatorLayer::scene()
{
	return WindowLayout::rebuildable(create(), [] { return CreatorLayer::scene(); });
}

CreatorLayer* CreatorLayer::create()
{
	auto layer = new (std::nothrow) CreatorLayer();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// CreatorLayer::onBack (0x139780) / keyBackClicked (0x139960): back to the main menu in a 0.5 s fade
void CreatorLayer::onBack()
{
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, MenuLayer::scene()));
}

// GD 2.209 FUN_140137f40 setBadge(sprite, show): exMark_001 (0.8, z 10) at (20, the sprite's scaled height)
static void setBadge(Sprite* btn, bool show)
{
	if (!btn) return;
	btn->removeAllChildren();
	if (!show) return;
	auto mark = Sprite::createWithSpriteFrameName("exMark_001.png");
	if (!mark) return;
	btn->addChild(mark, 10);
	mark->setScale(0.8f);
	mark->setPosition(Vec2(20.f, btn->getContentSize().height * btn->getScaleY()));   // vtable +0x148 = getScaledContentSize (2.209 0x137fbd)
}

// CreatorLayer::init (2.209 0x134180; 2.2081 0x9c140): the button grid, lock / door / back items
bool CreatorLayer::init()
{
	if (!Scene::init())
		return false;

	auto director = Director::getInstance();
	const auto& winSize = director->getVisibleSize();
	const Vec2 origin = director->getVisibleOrigin();
	const float left = origin.x, bottom = origin.y;
	const float right = origin.x + winSize.width, top = origin.y + winSize.height;

	// GJ_gradientBG.png: anchor (0,0), scaled to (w+10, h+10), at (-5,-5), colour (0,102,255), z -2
	if (auto bg = Sprite::create("GJ_gradientBG.png"))
	{
		bg->setAnchorPoint(Vec2(0.f, 0.f));
		const Size texSize = bg->getContentSize();
		bg->setScaleX((winSize.width + 10.f) / texSize.width);
		bg->setScaleY((winSize.height + 10.f) / texSize.height);
		bg->setPosition(Vec2(-5.f, -5.f));
		bg->setColor(Color32(0x00, 0x66, 0xff, bg->getOpacity()));
		addChild(bg, -2);
	}

	auto menu = GDMenu::create();
	addChild(menu);

	// GJ_sideArt_001: GD adds only the bottom-left (z 1) and top-left (z -1) pieces; the right-hand ones are never added.
	{
		auto artBL = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
		artBL->setAnchorPoint(Vec2(0.f, 0.f));
		artBL->setPosition(Vec2(left - 1.f, bottom - 1.f));
		addChild(artBL, 1);

		auto artBR = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
		artBR->setAnchorPoint(Vec2(1.f, 0.f));
		artBR->setPosition(Vec2(right + 1.f, bottom - 1.f));
		artBR->setFlippedX(true);

		auto artTL = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
		artTL->setAnchorPoint(Vec2(0.f, 1.f));
		artTL->setPosition(Vec2(left - 1.f, top + 1.f));
		artTL->setFlippedY(true);
		addChild(artTL, -1);

		auto artTR = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
		artTR->setAnchorPoint(Vec2(1.f, 1.f));
		artTR->setPosition(Vec2(right + 1.f, top + 1.f));
		artTR->setFlippedX(true);
		artTR->setFlippedY(true);
	}

	// 15 buttons, 5 per row: 0 create (onMyLevels), 1 saved, 2 highscore (leaderboards), 3 challenge, 4 versus (onMultiplayer, grey), 5 map (onAdventureMap, grey),
	// 6 daily, 7 weekly, 8 event, 9 gauntlets, 10 featured, 11 lists (top lists), 12 paths, 13 map packs, 14 search.
	struct CreatorBtn { const char* frame; bool gray; };
	static const CreatorBtn buttons[15] = {
		{"GJ_createBtn_001.png", false},   {"GJ_savedBtn_001.png", false},  {"GJ_highscoreBtn_001.png", false},
		{"GJ_challengeBtn_001.png", false}, {"GJ_versusBtn_001.png", true},  {"GJ_mapBtn_001.png", true},
		{"GJ_dailyBtn_001.png", false},    {"GJ_weeklyBtn_001.png", false}, {"GJ_eventBtn_001.png", false},
		{"GJ_gauntletsBtn_001.png", false}, {"GJ_featuredBtn_001.png", false}, {"GJ_listsBtn_001.png", false},
		{"GJ_pathsBtn_001.png", false},    {"GJ_mapPacksBtn_001.png", false}, {"GJ_searchBtn_001.png", false},
	};

	// scale = clamp((winW - 100) / (searchBtn.width * 0.8 + 360), 0.9, 1); sprite scale 0.8*scale, cell 90*scale. The
	// width is the search sprite's TEXTURE RECT width (+0x1b0), not its content size.
	float btnW = Sprite::createWithSpriteFrameName("GJ_searchBtn_001.png")->getTextureRect().size.width;
	float scale = std::min(1.0f, std::max(0.9f, (winSize.width - 100.0f) / (btnW * 0.8f + 360.0f)));
	float cell = scale * 90.0f;
	Vec2 center = menu->convertToNodeSpace({ winSize.width * 0.5f, winSize.height * 0.5f });

	// Gating (2.209 0x134180): gv 0219 keeps only 0 create, 1 saved, 3 challenge and 12 paths; without it, lists (11) and
	// search (14) are hidden while 0218 or 0077 is set.
	auto* gm = GameManager::getInstance();
	const bool gv0219 = gm->getGameVariable("0219");
	const bool gv0218or0077 = gm->getGameVariable("0218") || gm->getGameVariable("0077");

	for (int i = 0; i < 15; i++)
	{
		Sprite* spr = Sprite::createWithSpriteFrameName(buttons[i].frame);
		if (buttons[i].gray)
		{
			spr->setProgramState(rhi::ProgramType::GRAY_SCALE);
			spr->setColor({ 0xaf, 0xaf, 0xaf });
		}
		spr->setScale(scale * 0.8f);
		auto btn = MenuItemSpriteExtra::create(spr, [this, i](Node*) { onButton(i); });
		const float row = floorf(i / 5.0f);
		const int col = i % 5;
		menu->addChild(btn);
		btn->setPosition(center + Vec2((col - 1.5f) * cell - cell * 0.5f, -(row - 1.0f) * cell));

		if (i == 3)
		{
			_challengeSprite = spr;
			checkChallengeBadge();
		}
		else if (i == 6) _dailySprite = spr;
		else if (i == 7) _weeklySprite = spr;
		else if (i == 8) _eventSprite = spr;
		else if (i == 9) _gauntletsSprite = spr;

		bool hide = false;
		if (!gv0219)
			hide = gv0218or0077 && (i == 11 || i == 14);
		else
			hide = i > 12 || !((0x100b >> i) & 1);
		if (hide)
		{
			btn->setEnabled(false);
			btn->setVisible(false);
		}
	}

	// after the grid (2.2091 init): the badges, then getGJContentStatus once per run unless gv 0219
	checkDailyBadges();
	{
		auto glm = GameLevelManager::getInstance();
		if (!glm->_contentStatusLoaded && !GameManager::getInstance()->getGameVariable("0219"))
		{
			glm->_contentStatusDelegate = [this] { checkDailyBadges(); };
			glm->getContentStatus();
		}
	}

	// Vault lock (top right): open when diamonds (stat 13) exceed 49, else grey with the 50-diamond cost label.
	const int diamonds = GameStatsManager::getStat("13");
	auto lockSpr = Sprite::createWithSpriteFrameName(diamonds > 49 ? "GJ_lock_open_001.png" : "GJ_lockGray_001.png");
	auto vault = MenuItemSpriteExtra::create(lockSpr, [this](Node*) { onSecretVault(); });
	vault->setSizeMult(2.0f);   // +0x174 (m_fSizeMult); the press scale stays init's 1.26
	menu->addChild(vault);
	vault->setPosition(menu->convertToNodeSpace({ winSize.width - 22.0f, winSize.height - 18.0f }));
	if (diamonds < 50)
	{
		const Size vs = vault->getContentSize();
		const Vec2 base(vs.width * 0.5f, vs.height * 0.5f - 22.0f);
		auto icon = Sprite::createWithSpriteFrameName("GJ_diamondsIcon_001.png");
		lockSpr->addChild(icon);
		icon->setPosition(base + Vec2(9.0f, -1.0f));
		icon->setScale(0.7f);
		auto cost = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "50");
		lockSpr->addChild(cost);
		cost->setPosition(base + Vec2(-8.5f, 0.0f));
		cost->setScale(0.4f);
	}

	// Treasure room door (bottom right): open once UGV "5" is set (dialogClosed swaps the frame)
	auto doorSpr = Sprite::createWithSpriteFrameName(
		GameStatsManager::getUGV("5") ? "secretDoorBtn_open_001.png" : "secretDoorBtn_closed_001.png");
	_secretDoorSprite = doorSpr;
	auto door = MenuItemSpriteExtra::create(doorSpr, [this](Node*) { onTreasureRoom(); });
	door->setSizeMult(1.2f);   // +0x174
	door->_animationEnabled = false;   // +0x198 = 0, +0x199 = 1: the door dims when pressed instead of growing
	door->_colorEnabled = true;
	menu->addChild(door);
	door->setPosition(menu->convertToNodeSpace({ winSize.width - 22.0f, 24.0f }));

	// Back arrow (top left): own menu at (left+24, top-23), z 1
	auto backMenu = GDMenu::create();
	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.6f);   // +0x174
	backMenu->addChild(backBtn);
	backMenu->setPosition(Vec2(left + 24.0f, top - 23.0f));
	addChild(backMenu, 1);

	// keyBackClicked (0x139960) is onBack
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK) onBack();
	});
	return true;
}

CreatorLayer::~CreatorLayer()
{
	auto glm = GameLevelManager::getInstance();
	glm->_contentStatusDelegate = nullptr;
}

// CreatorLayer::sceneWillResume (2.2091 0x1397e0): an open DailyLevelPage's level node is rebuilt from the saved copy,
// then the quest and content badges
void CreatorLayer::onEnter()
{
	Scene::onEnter();
	if (DailyLevelPage* page = DailyLevelPage::s_openPage)
	{
		DailyLevelNode* node = page->_dailyNode;
		if (node && !node->_needsDownloading && node->_level)
		{
			GJGameLevel* level = node->_level;
			auto glm = GameLevelManager::getInstance();
			GJGameLevel* saved = level->_dailyNumber > 0 ? glm->getSavedDailyLevel(level->_dailyNumber) : glm->getSavedLevel(level->_levelID);
			if (saved) level = saved;
			page->_dailyNode = nullptr;
			page->createDailyNode(level, true, 0.f, false);
			node->removeFromParent();
		}
	}
	checkChallengeBadge();
	checkDailyBadges();
}

void CreatorLayer::checkChallengeBadge()
{
	setBadge(_challengeSprite, ChallengesPage::hasNewChallenge());
}

// FUN_139530 (2.2091): a badge on daily / weekly / event / gauntlets while the server's newest id is above the last seen
void CreatorLayer::checkDailyBadges()
{
	auto glm = GameLevelManager::getInstance();
	setBadge(_dailySprite, glm->_contentStatus[0] > glm->_contentSeen[0]);
	setBadge(_weeklySprite, glm->_contentStatus[1] > glm->_contentSeen[1]);
	setBadge(_eventSprite, glm->_contentStatus[2] > glm->_contentSeen[2]);
	setBadge(_gauntletsSprite, glm->_contentStatus[3] > glm->_contentSeen[3]);
}

// onDailyLevel / onWeeklyLevel / onEventLevel (2.2091 0x1382b0 / 0x138340 / 0x1383d0): id seen, badge removed, page opened
void CreatorLayer::onDailyPage(int type)
{
	auto glm = GameLevelManager::getInstance();
	glm->_contentSeen[type] = glm->_contentStatus[type];
	Sprite* spr = type == 0 ? _dailySprite : type == 1 ? _weeklySprite : _eventSprite;
	if (spr) spr->removeAllChildren();
	DailyLevelPage::create(type)->show();
}

// onGauntlets (2.2091 0x137a50): the gauntlet id is seen, the badge goes, GauntletSelectLayer (fade 0.5). Not ported:
// GameLevelManager +0x628 / GameManager +0x2e4 = 1 (readers unchecked)
void CreatorLayer::onGauntlets()
{
	auto glm = GameLevelManager::getInstance();
	glm->_contentSeen[3] = glm->_contentStatus[3];
	if (_gauntletsSprite) _gauntletsSprite->removeAllChildren();
	Director::getInstance()->pushScene(TransitionFade::create(0.5f, CreatorDestinations::gauntlets()));
}

// Button callbacks (2.2081 selector table; 2.209 CreatorLayer::on* RVAs)
void CreatorLayer::onButton(int index)
{
	auto dir = Director::getInstance();
	switch (index)
	{
	case 0: return dir->pushScene(TransitionFade::create(0.5f, CreatorDestinations::myLevels()));   // onMyLevels
	case 1:   // onSavedLevels: folder = gv 0092, at most 999
	{
		auto* search = GJSearchObject::create(kGJSearchTypeSavedLevels);
		search->_folder = std::clamp(GameManager::getInstance()->getIntGameVariable("0092"), 0, 999);
		return dir->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
	}
	case 2: return dir->pushScene(TransitionFade::create(0.5f, CreatorDestinations::leaderboards()));   // onLeaderboards
	case 3: return onChallenge();   // onChallenge
	case 4: return onMultiplayer();   // onMultiplayer
	case 5: return onAdventureMap();   // onAdventureMap
	case 6: return onDailyPage(0);   // onDailyLevel
	case 7: return onDailyPage(1);   // onWeeklyLevel
	case 8: return onDailyPage(2);   // onEventLevel
	case 9: return onGauntlets();   // onGauntlets
	case 10: return dir->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(GJSearchObject::create(kGJSearchTypeFeatured))));   // onFeaturedLevels
	case 11: return dir->pushScene(TransitionFade::create(0.5f, CreatorDestinations::topLists()));   // onTopLists
	case 12: return CreatorDestinations::showPaths();   // onPaths
	case 13: return dir->pushScene(TransitionFade::create(0.5f, CreatorDestinations::mapPacks()));   // onMapPacks
	case 14: return dir->pushScene(TransitionFade::create(0.5f, LevelSearchLayer::scene()));   // onOnlineLevels
	}
}

// CreatorLayer::onChallenge (2.2081 0x9e420): clear the badge, then open ChallengesPage
void CreatorLayer::onChallenge()
{
	if (_challengeSprite) _challengeSprite->removeAllChildren();
	ChallengesPage::create()->show();
}

// CreatorLayer::onAdventureMap (2.2091 0x138140): GJPromoPopup::init("mapPromo.png"), autorelease, show
void CreatorLayer::onAdventureMap()
{
	if (auto popup = GJPromoPopup::create("mapPromo.png"))
		popup->show();
}

namespace
{
	// the DialogLayer of GD's Keymaster / Scratch lines: createDialogLayer(object, null, 2), z 100, animateInRandomSide
	void showCreatorDialog(CreatorLayer* layer, const char* name, const std::string& text, int frame)
	{
		auto dialog = DialogLayer::create(DialogObject::create(name, text, frame, 1.f, false, Color32(255, 255, 255, 255)), 2);
		if (!dialog)
			return;
		layer->addChild(dialog, 100);
		const Size win = Director::getInstance()->getCanvasSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		dialog->animateInRandomSide();
	}
}

// CreatorLayer::onMultiplayer (2.2091 0x137b50; jump table 0x13810c): the line for m_versusDialogIndex (+0x1e4), which
// then steps on and wraps to 0 past 11; 0 and anything outside 1..11 is the default line
void CreatorLayer::onMultiplayer()
{
	struct Line { const char* name; int frame; const char* text; };
	static const Line kLines[12] = {
		{"The Keymaster", 2, "Versus mode has been <co>delayed</c>,\nbut it's in the works!"},   // 0x737278
		{"The Keymaster", 2, "Yea<d010>.<d010>.<d010>. It's still <cl>delayed</c>."},
		{"Scratch", 10, "I blame <cg>RobTop</c>."},
		{"The Keymaster", 2, "Who else could we <cr>blame</c>?\nWe're not even real."},
		{"Scratch", 14, "Speak for yourself <co>I'm real!</c>"},
		{"The Keymaster", 2, "<cl>Yea, a real pain in the<d010>.<d010>.<d010>.</c>"},
		{"Scratch", 26, "You're just <cr>mad</c> because you don't have a <cy>shop</c>."},
		{"The Keymaster", 4, "You have a <cy>shop</c>?"},
		{"Scratch", 10, "<co>I HAVE SAID TOO MUCH!\nQUICKLY TO THE <i050><s260>CHOPPER!</s></i></c>"},
		{"The Keymaster", 2, "You don't have a chop<d010>.<d010>.<d010>."},
		{"Scratch", 52, ".<d010>.<d010>."},
		{"The Keymaster", 17, ".<d010>.<d010>.<d010>.<d010>."},
	};
	const int idx = _versusCounter >= 1 && _versusCounter <= 11 ? _versusCounter : 0;
	showCreatorDialog(this, kLines[idx].name, kLines[idx].text, kLines[idx].frame);
	_versusCounter++;
	if (_versusCounter > 11)
		_versusCounter = 0;
}

// CreatorLayer::onSecretVault (2.2091 0x1384a0): 50+ diamonds (stat 13) -> SecretLayer2; else the Keymaster's next line
// (counter from roundf(rand() / 32767 * 10), wrapping past 10)
void CreatorLayer::onSecretVault(ax::Object*)
{
	if (GameStatsManager::getStat("13") > 49)
	{
		Director::getInstance()->replaceScene(TransitionFade::create(0.5, SecretLayer2::scene()));
		return;
	}
	static const char* kLines[11] = {
		"You are not ready...",
		"I can't let you in.",
		"Player used knock.<d040>\nIt's not very effective.",
		"Don't you have something better to do?",
		"That is a bad idea...",
		".<d030>.<d030>.",
		"I guess you don't like rules...",
		"RubRub told me not to let anyone in.",
		"This is not the door you are looking for.",
		"I don't understand why you keep clicking...",
		"Trust me,<d030> you don't want to come in here.",
	};
	if (_vaultCounter < 0)
		_vaultCounter = (int)roundf((float)GameToolbox::crand() / 32767.0f * 10.0f);
	else
		_vaultCounter++;
	if (_vaultCounter > 10)
		_vaultCounter = 0;
	// (a negative counter would keep the initial "zzz" text; rand() never makes one)
	const std::string text = _vaultCounter >= 0 ? kLines[_vaultCounter] : "zzz";
	showCreatorDialog(this, "The Keymaster", text, 2);
}

// CreatorLayer::onTreasureRoom (0x138cd0): under 5 keys (stat "21") the Keymaster asks for them
void CreatorLayer::onTreasureRoom(ax::Object*)
{
	const int keys = GameStatsManager::getStat("21");
	if (GameStatsManager::getUGV("5"))
	{
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, SecretRewardsLayer::scene(false)));
		return;
	}
	const Color32 white(255, 255, 255, 255);
	if (keys >= 5)
	{
		Vector<DialogObject*> lines;
		lines.pushBack(DialogObject::create("The Keymaster", "Well, well, well.<d035>\nLook who it is.", 2, 1.f, false, white));
		lines.pushBack(DialogObject::create("The Keymaster", "I see you have the <cg>keys</c>.<d040>\nBut what comes next?", 2, 1.f, false, white));
		lines.pushBack(DialogObject::create("The Keymaster", "The <co>door</c> is open.<d040>\nTime to find out<d010>.<d010>.<d010>.", 2, 1.f, false, white));
		auto dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
		if (!dialog)
			return;
		dialog->_delegate = this;
		dialog->setTag(0);
		addChild(dialog, 100);
		const Size win = Director::getInstance()->getCanvasSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		dialog->animateIn(2);
		return;
	}
	std::string text = "Bring me <cy>5</c> <cg>keys</c>,<d020>\nand I will let you pass.";
	if (keys > 0)
	{
		const int left = 5 - keys;
		text = fmt::format("Collect <cy>{}</c> more <cg>key{}</c>,<d020>\nand I will let you pass.", left, left > 1 ? "s" : "");
	}
	showCreatorDialog(this, "The Keymaster", text, 2);
}

// CreatorLayer::dialogClosed (2.2091 0x1396c0, disasm): tag 0 sets UGV "5" and shows the open door
// (secretDoorBtn_open_001.png); tag 1 opens the map promo
void CreatorLayer::dialogClosed(DialogLayer* dialog)
{
	const int tag = dialog->getTag();
	if (tag == 0)
	{
		GameStatsManager::setUGV("5", true);
		if (_secretDoorSprite)
			if (auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName("secretDoorBtn_open_001.png"))
				_secretDoorSprite->setSpriteFrame(frame);
	}
	else if (tag == 1)
		onAdventureMap();
}

// OPENDASH_SMOKE=ui:creator_dia:<n>: the creator menu with n diamonds (stat 13)
OD_SMOKE_UI(creator_dia)
{
	GameManager::getInstance()->set<int>("gsm_stat_13", std::atoi(arg.c_str()));
	Director::getInstance()->replaceScene(CreatorLayer::scene());
}
