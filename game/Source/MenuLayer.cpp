#include "jukebox/JBHooks.h"
#include "WindowLayout.h"
#include <fstream>
#include "ODEnv.h"
#include <cstdlib>
#include "MenuLayer.h"
#include "AppDelegate.h"

#include "GarageLayer.h"
#include "AchievementsLayer.h"
#include "StatsLayer.h"
#include "TOSPopup.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "MenuGameLayer.h"
#include "CreatorLayer.h"
#include "AlertLayer.h"
#include "axmol/rhi/DriverContext.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "axmol/audio/AudioEngine.h"
#include "MenuItemSpriteExtra.h"

#include "axmol/platform/PlatformMacros.h"
#include "PlayLayer.h"
#include "LoadingCircle.h"
#include "LevelSelectLayer.h"
#include "DropDownLayer.h"
#include "NewsPopup.h"
#include "MusicDownloadManager.h"
#include "GameStatsManager.h"
#include "GameManager.h"
#include "OptionsLayer.h"
#include "EndLevelLayer.h"
#include "axmol/2d/Transition.h"
#include "axmol/2d/Menu.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/2d/Label.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "ProfilePage.h"
#include "RewardsPage.h"
#include "GameToolbox/log.h"
#include "GameToolbox/getTextureString.h"
#include "external/json.hpp"
#include <optional>
#include <climits>
#include "fmt/format.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/network.h"
#include "GDMenu.h"

USING_NS_AX;

MenuLayer* MenuLayer::s_current = nullptr;

namespace
{
// MenuLayer::onRobTop .. onDiscord (2.2091 0x474360 .. 0x474450): each opens one URL
void openLink(const char* url)
{
	Application::getInstance()->openURL(url);
}

// a sprite frame button as the main menu builds them: GD makes the image first (scaled before the item exists)
MenuItemSpriteExtra* frameButton(const char* frame, std::function<void(Node*)> callback, float spriteScale = 1.f)
{
	Sprite* image = Sprite::createWithSpriteFrameName(frame);
	image->setScale(spriteScale);
	return MenuItemSpriteExtra::create(image, std::move(callback));
}
}

// MenuLayer::scene (2.2091 0x471f10)
Scene* MenuLayer::scene()
{
	Scene* scene = Scene::create();
	scene->addChild(MenuLayer::create());
	return WindowLayout::rebuildable(scene, [] { return MenuLayer::scene(); });
}

MenuLayer* MenuLayer::create()
{
	MenuLayer* layer = new (std::nothrow) MenuLayer();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

MenuLayer::~MenuLayer()
{
	MusicDownloadManager::getInstance()->removeListener(this);
	GameManager* gm = GameManager::getInstance();
	if (s_current == this) s_current = nullptr;
	if (gm->m_menuLayer == this) gm->m_menuLayer = nullptr;
}

// MenuLayer::updateUserProfileButton: shown while an account is linked and Offline (gv 0219) is off
void MenuLayer::updateUserProfileButton()
{
	const bool linked = GameToolbox::accountID() > 0 && !GameManager::getInstance()->getGameVariable("0219");
	if (_profileBtn) _profileBtn->setVisible(linked);
	if (_profileLabel) _profileLabel->setVisible(linked);
	if (_viewProfileTxt) _viewProfileTxt->setVisible(linked);
	if (_chrSelHint) _chrSelHint->setVisible(!linked);
	if (linked && _profileLabel)
	{
		_profileLabel->setString(GameToolbox::accountName());
		GameToolbox::limitLabelWidth(_profileLabel, 70.f, 0.7f, 0.f);
	}
}

void MenuLayer::onNews()
{
	NewsPopup::create()->show();
	// the button took the More Games button's place and still awards its achievement
	if (!GameStatsManager::isAchievementEarned("geometry.ach.moreGames"))
		GameStatsManager::reportAchievement("geometry.ach.moreGames");
	updateNewsBadge();
}

void MenuLayer::updateNewsBadge()
{
	if (!_newsSprite) return;
	_newsSprite->removeAllChildren();
	if (GameManager::getInstance()->get<int>("newsLastReadID") >= MusicDownloadManager::getInstance()->latestNewsID())
		return;
	Sprite* badge = Sprite::createWithSpriteFrameName("exMark_001.png");
	badge->setScale(0.8f);
	const Size size = _newsSprite->getContentSize();
	badge->setPosition(Vec2((size.width - 8.f) * 0.8f, size.height - 7.f));
	_newsSprite->addChild(badge, 10);
}

// MenuLayer::onQuit (2.2091 0x475160) + FLAlert_Clicked tag 0, button 2: the game is saved (AppDelegate::trySaveGame), then
// endGame (0x4755c0) 0.5 s later
void MenuLayer::onQuit()
{
	AlertLayer* alert = AlertLayer::create("Quit Game", "Are you sure you want to <cr>quit</c>?", "Cancel", "Yes", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this](Node*)
	{
		GameManager::getInstance()->save();
		runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([] { Director::getInstance()->end(); }), nullptr));
	});
	alert->show();
}

// MenuLayer::onAchievements (0x4749d0): AchievementsLayer at z 100, showLayer(false). GD makes it a child of the menu; here
// it goes in the menu's scene at the same z, where the drop-down's Escape and the menu's keys see it (as OptionsLayer's does)
void MenuLayer::onAchievements()
{
	AchievementsLayer::create()->showLayer();
}

// MenuLayer::onStats (0x474de0): StatsLayer at z 100, showLayer(false) (in the scene, as onAchievements)
void MenuLayer::onStats()
{
	StatsLayer::create()->showLayer();
}

// MenuLayer::onNewgrounds (0x475020) + FLAlert_Clicked tag 3, button 2: the Newgrounds audio portal
void MenuLayer::onNewgrounds()
{
	AlertLayer* alert = AlertLayer::create("Newgrounds", "Visit Newgrounds to find awesome music?", "Cancel", "Open", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([](Node*) { openLink("https://www.newgrounds.com/audio"); });
	alert->show();
}

// MenuLayer::showTOS (0x474190): the popup goes in the menu's own scene (FLAlertLayer m_scene = getParent())
void MenuLayer::showTOS()
{
	_showingTOS = false;
	TOSPopup* popup = TOSPopup::create();
	popup->_scene = getParent();
	popup->show();
}

// MenuLayer::onMyProfile (0x4742c0)
void MenuLayer::onMyProfile()
{
	const int accountID = GameToolbox::accountID();
	if (accountID <= 0) return;
	GameManager::getInstance()->setGameVariable("0048", true);
	ProfilePage::create(accountID, true)->show();
}

// MenuLayer::onGarage (0x474f90): GJGarageLayer in a 0.5 s fade (not while the TOS popup is pending)
void MenuLayer::onGarage()
{
	if (_showingTOS) return;
	GameManager::getInstance()->_openedGarage = true;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, GarageLayer::scene()));
}

// MenuLayer::onCreator (0x474f00): CreatorLayer in a 0.5 s fade (not while the TOS popup is pending)
void MenuLayer::onCreator()
{
	if (_showingTOS) return;
	GameManager::getInstance()->_openedCreator = true;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, CreatorLayer::scene()));
}

// MenuLayer::onPlay (0x474b80): scene enum 8, LevelSelectLayer::scene(0) in a 0.5 s fade (not while the TOS popup is pending)
void MenuLayer::onPlay()
{
	if (_showingTOS) return;
	GameManager::getInstance()->_sceneEnum = 8;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelSelectLayer::scene(0)));
}

#ifdef __EMSCRIPTEN__
// web: the release notes (the site's /news.json, edited from its dashboard): the newest version top left, tap it for GD's
// news popup with one page per release; it opens by itself once per new release (a new player only records it)
namespace
{
	struct WebRelease
	{
		int id = 0;
		std::string version, title, date, notes;
	};
	std::vector<WebRelease> s_releases;   // newest first
	bool s_releasesAsked = false;

	void showReleases(int seenID)
	{
		std::vector<GJNewsEntry> entries;
		std::vector<std::string> headers;
		for (const auto& r : s_releases)
		{
			GJNewsEntry e;
			e.id = r.id;
			e.date = r.date;
			e.title = r.title.empty() ? "What's New" : r.title;
			if (!r.notes.empty()) e.items.push_back(GJNewsItem{.type = 0, .text = r.notes});
			entries.push_back(std::move(e));
			headers.push_back("OpenDash " + r.version);
		}
		NewsPopup::create(std::move(entries), std::move(headers), seenID)->show();
	}

	void addRelease(MenuLayer* menu)
	{
		if (s_releases.empty() || menu->getChildByName("odRelease")) return;
		const Size win = Director::getInstance()->getVisibleSize();
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "OpenDash " + s_releases.front().version);
		label->setScale(0.6f);
		label->setOpacity(160);
		auto item = MenuItemSpriteExtra::create(label, [](Node*) { showReleases(INT_MAX); });
		auto menuNode = GDMenu::createWithItems({item});
		menuNode->setName("odRelease");
		menu->addChild(menuNode, 2);
		menuNode->setPosition(Vec2(6.f + item->getContentSize().width * 0.5f, win.height - 6.f - item->getContentSize().height * 0.5f));

		auto gm = GameManager::getInstance();
		const int seen = gm->get<int>("od_releaseSeenID"), newest = s_releases.front().id;
		if (seen >= newest) return;
		gm->set<int>("od_releaseSeenID", newest);
		if (GameStatsManager::getStat("2") > 0) showReleases(seen);   // (attempts: not a new player)
	}

	MenuLayer* runningMenu()
	{
		if (auto scene = Director::getInstance()->getRunningScene())
			for (auto child : scene->getChildren())
				if (auto menu = dynamic_cast<MenuLayer*>(child)) return menu;
		return nullptr;
	}

	// ?gpu=webgpu but the browser gave no WebGPU: say so once per visit
	void webGPUWarning()
	{
		static bool s_shown = false;
		if (s_shown || ax::rhi::DriverContext::isWebGPU()) return;
		char buf[256] = {0};
		const int wanted = EM_ASM_INT({
			var why = Module.odWebGPUWhy || "";
			stringToUTF8(why, $0, $1);
			return Module.odWebGPUWanted ? (/Linux/.test(navigator.userAgent) && /Chrome/.test(navigator.userAgent) && !/Android/.test(navigator.userAgent) ? 2 : 1) : 0;
		}, buf, (int)sizeof(buf));
		if (!wanted) return;
		s_shown = true;
		std::string text = fmt::format("This browser did not provide WebGPU (<cy>{}</c>), so the game uses <cg>WebGL</c>.", buf[0] ? buf : "unknown");
		if (wanted == 2)
			text += "\nOn Linux Chrome, turn on <cy>chrome://flags/#enable-unsafe-webgpu</c> and <cy>#enable-vulkan</c>, then restart the browser.";
		Director::getInstance()->getScheduler()->schedule([text](float) {
			if (runningMenu()) AlertLayer::create("WebGPU is disabled", text, "OK", 400.f, nullptr)->show();
		}, Director::getInstance(), 0.f, 0, 0.5f, false, "od_webgpu_warning");
	}

	void webRelease(MenuLayer* menu)
	{
		if (!s_releases.empty()) addRelease(menu);
		if (s_releasesAsked) return;
		s_releasesAsked = true;
		GameToolbox::executeHttpRequest("/news.json", "", ax::network::HttpRequest::Type::GET,
			[](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				auto body = GameToolbox::getResponse(response);
				if (!body) return;
				auto j = nlohmann::json::parse(*body, nullptr, false);
				if (!j.is_object() || !j.contains("releases") || !j["releases"].is_array()) return;
				std::vector<WebRelease> list;
				for (const auto& r : j["releases"])
				{
					if (!r.is_object()) continue;
					auto str = [&](const char* k) { return r.contains(k) && r[k].is_string() ? r[k].get<std::string>() : std::string(); };
					WebRelease w{r.contains("id") && r["id"].is_number_integer() ? r["id"].get<int>() : 0, str("version"), str("title"), str("date"), {}};
					if (w.version.empty()) continue;
					if (r.contains("notes") && r["notes"].is_array())
						for (const auto& n : r["notes"])
							if (n.is_string()) w.notes += (w.notes.empty() ? "" : "\n") + n.get<std::string>();
					list.push_back(std::move(w));
				}
				std::stable_sort(list.begin(), list.end(), [](const WebRelease& a, const WebRelease& b) { return a.id > b.id; });
				if (list.empty()) return;
				s_releases = std::move(list);
				if (auto m = runningMenu()) addRelease(m);
			});
	}
}
#endif

bool MenuLayer::init()
{
	jukebox::initMod();
	{
		jukebox::TitleOverrideGuard titleGuard;   // Jukebox: the menu builds with the original track titles
		if (!initMenu())
			return false;
	}
	jukebox::onMenuLayerInit(this);
#ifdef __EMSCRIPTEN__
	webRelease(this);
	webGPUWarning();
#endif
	return true;
}

// MenuLayer::init (2.2091 0x4720c0), in GD's order. Not ported: the controller hints, the mod badge (ReportQueuePopup),
// GameManager m_inMenuLayer, firstNetworkTest (a request with no visible result), the account sync started at the end
// (GameLevelManager 0x2519c0, the delayed 0x4d42b0), the Google Play sign-in.
bool MenuLayer::initMenu()
{
	AppDelegate::s_menuReady = true;
	if (const char* path = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream out(path, std::ios::app); out << "MenuLayer::init\n"; }
	GameManager* gm = GameManager::getInstance();
	gm->_sceneEnum = 0;

	if (!Node::init()) return false;

	// GameManager::fadeInMenuMusic: gv 0122 silences, else menuLoop.mp3 unless it already plays (the fade is not ported)
	gm->playMenuMusic();

	const Size win = Director::getInstance()->getVisibleSize();
	const bool safeMode = gm->getGameVariable("0218");   // parental Safe / Offline
	const bool offline = gm->getGameVariable("0219");

	_mgl = MenuGameLayer::create();
	addChild(_mgl);

	Sprite* logo = Sprite::createWithSpriteFrameName("GJ_logo_001.png");
	addChild(logo, 2);
	logo->setPosition(Vec2(win.width * 0.5f, win.height - 50.f));

	// play at the menu's origin, garage 110 left and creator 110 right of it; the first-run hints sit at each button's
	// world position + (-50 / 50, -50) until the screen has been opened
	MenuItemSpriteExtra* playBtn = frameButton("GJ_playBtn_001.png", [this](Node*) { onPlay(); });
	GDMenu* mainMenu = GDMenu::createWithItems({playBtn});
	addChild(mainMenu);
	mainMenu->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f + 10.f));

	MenuItemSpriteExtra* garageBtn = frameButton("GJ_garageBtn_001.png", [this](Node*) { onGarage(); });
	mainMenu->addChild(garageBtn);
	garageBtn->setPosition(playBtn->getPosition() + Vec2(-110.f, 0.f));
	if (!gm->_openedGarage)
	{
		_chrSelHint = Sprite::createWithSpriteFrameName("GJ_chrSel_001.png");
		addChild(_chrSelHint);
		_chrSelHint->setPosition(mainMenu->convertToWorldSpace(garageBtn->getPosition()) + Vec2(-50.f, -50.f));
	}

	MenuItemSpriteExtra* creatorBtn = frameButton("GJ_creatorBtn_001.png", [this](Node*) { onCreator(); });
	mainMenu->addChild(creatorBtn);
	creatorBtn->setPosition(playBtn->getPosition() + Vec2(110.f, 0.f));
	if (!gm->_openedCreator)
	{
		Sprite* editHint = Sprite::createWithSpriteFrameName("GJ_lvlEdit_001.png");
		addChild(editHint);
		editHint->setPosition(mainMenu->convertToWorldSpace(creatorBtn->getPosition()) + Vec2(50.f, -50.f));
	}

	// the bottom menu: Achievements, Options, Stats (and Newgrounds outside Safe / Offline), 5 apart
	GDMenu* bottomMenu = GDMenu::create();
	addChild(bottomMenu);
	MenuItemSpriteExtra* achievementsBtn = frameButton("GJ_achBtn_001.png", [this](Node*) { onAchievements(); });
	bottomMenu->addChild(achievementsBtn);
	MenuItemSpriteExtra* optionsBtn = frameButton("GJ_optionsBtn_001.png", [this](Node*) { addChild(OptionsLayer::create()); });
	bottomMenu->addChild(optionsBtn);
	MenuItemSpriteExtra* statsBtn = frameButton("GJ_statsBtn_001.png", [this](Node*) { onStats(); });
	bottomMenu->addChild(statsBtn);
	if (!safeMode && !offline)
		bottomMenu->addChild(frameButton("GJ_ngBtn_001.png", [this](Node*) { onNewgrounds(); }));
	bottomMenu->setPosition(Vec2(win.width * 0.5f, 45.f));
	bottomMenu->alignItemsHorizontallyWithPadding(5.f);

	// the social buttons: images at 0.8, size multiplier 1.1 for RobTop's logo and 1.5 for the rest; Facebook at (22, 55) on
	// screen, Twitter / YouTube / Twitch 29 apart after it, Discord under YouTube
	MenuItemSpriteExtra* robTopBtn = frameButton("robtoplogo_small.png", [](Node*) { openLink("https://www.geometrydash.com"); }, 0.8f);
	robTopBtn->setSizeMult(1.1f);
	GDMenu* socialMenu = GDMenu::createWithItems({robTopBtn});
	addChild(socialMenu, 2);
	socialMenu->setPosition(Vec2(50.f, 30.f - 5.f));

	MenuItemSpriteExtra* facebookBtn = frameButton("gj_fbIcon_001.png", [](Node*) { openLink("https://www.facebook.com/geometrydash"); }, 0.8f);
	MenuItemSpriteExtra* twitterBtn = frameButton("gj_twIcon_001.png", [](Node*) { openLink("https://twitter.com/robtopgames"); }, 0.8f);
	MenuItemSpriteExtra* youTubeBtn = frameButton("gj_ytIcon_001.png", [](Node*) { openLink("https://www.youtube.com/user/RobTopGames"); }, 0.8f);
	MenuItemSpriteExtra* twitchBtn = frameButton("gj_twitchIcon_001.png", [](Node*) { openLink("https://www.twitch.tv/directory/category/geometry-dash"); }, 0.8f);
	MenuItemSpriteExtra* discordBtn = frameButton("gj_discordIcon_001.png", [](Node*) { openLink("https://discord.com/invite/geometrydash"); }, 0.8f);
	for (MenuItemSpriteExtra* btn : {facebookBtn, twitterBtn, youTubeBtn, twitchBtn, discordBtn})
	{
		btn->setSizeMult(1.5f);
		socialMenu->addChild(btn);
	}
	facebookBtn->setPosition(socialMenu->convertToNodeSpace(Vec2(22.f, 30.f + 25.f)));
	twitterBtn->setPosition(facebookBtn->getPosition() + Vec2(29.f, 0.f));
	youTubeBtn->setPosition(twitterBtn->getPosition() + Vec2(29.f, 0.f));
	twitchBtn->setPosition(youTubeBtn->getPosition() + Vec2(29.f, 0.f));
	discordBtn->setPosition(youTubeBtn->getPosition() + Vec2(29.f, -29.f));
	if (safeMode || offline)
		socialMenu->setVisible(false);

	// the news button (GJ_newsBtn_001 at 0.85) sits where More Games was, bottom right; Offline hides and disables the
	// button, not its menu
	_newsSprite = Sprite::createWithSpriteFrameName("GJ_newsBtn_001.png");
	_newsSprite->setScale(0.85f);
	MenuItemSpriteExtra* newsBtn = MenuItemSpriteExtra::create(_newsSprite, [this](Node*) { onNews(); });
	GDMenu* moreMenu = GDMenu::createWithItems({newsBtn});
	addChild(moreMenu, 2);
	moreMenu->setPosition(Vec2(win.width - 43.f, 45.f));
	if (offline)
	{
		newsBtn->setVisible(false);
		newsBtn->setEnabled(false);
	}
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
	// 2.2091 0x472e60: the quit button, GJ_closeBtn_001 at 0.7, top left; Windows only (not Android / web)
	MenuItemSpriteExtra* closeBtn = frameButton("GJ_closeBtn_001.png", [this](Node*) { onQuit(); }, 0.7f);
	moreMenu->addChild(closeBtn);
	closeBtn->setPosition(moreMenu->convertToNodeSpace(Vec2(18.f, win.height - 18.f)));
#endif

	// the profile button (in the main menu at z 2), its name and the "view profile" hint, shown while an account is linked
	const Vec2 profileAt(45.f, 105.f);
	_profileBtn = frameButton("GJ_profileButton_001.png", [this](Node*) { onMyProfile(); });
	mainMenu->addChild(_profileBtn, 2);
	_profileBtn->setPosition(mainMenu->convertToNodeSpace(profileAt));

	_profileLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	addChild(_profileLabel, 2);
	_profileLabel->setPosition(profileAt + Vec2(2.f, 36.f));
	GameToolbox::limitLabelWidth(_profileLabel, 70.f, 0.7f, 0.f);

	if (!gm->getGameVariable("0048") && gm->_openedGarage)
	{
		_viewProfileTxt = Sprite::createWithSpriteFrameName("GJ_viewProfileTxt_001.png");
		addChild(_viewProfileTxt, 2);
		_viewProfileTxt->setPosition(profileAt + Vec2(76.f, -1.f));
	}
	updateUserProfileButton();
	s_current = this;
	gm->m_menuLayer = this;

	// the daily reward chest rides in the bottom menu, at the screen's right edge
	MenuItemSpriteExtra* dailyBtn = frameButton("GJ_dailyRewardBtn_001.png", [](Node*) { RewardsPage::create()->show(); });
	bottomMenu->addChild(dailyBtn);
	dailyBtn->setPosition(bottomMenu->convertToNodeSpace(Vec2(win.width - 40.f, win.height * 0.5f + 20.f)));
	dailyBtn->setSizeMult(1.5f);

	// GD's CCMenuItemSpriteExtra scales the ITEM: these buttons get GD's semantics (MenuItemSpriteExtra::useGDItemScale)
	for (Node* menu : {(Node*)mainMenu, (Node*)bottomMenu, (Node*)socialMenu, (Node*)moreMenu})
		for (Node* child : menu->getChildren())
			if (auto item = dynamic_cast<MenuItemSpriteExtra*>(child))
				item->useGDItemScale();

	// MenuLayer::keyDown (0x475550): Enter / Space = onPlay; keyBackClicked = onQuit
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*)
	{
		if (key == EventKeyboard::KeyCode::KEY_SPACE || key == EventKeyboard::KeyCode::KEY_ENTER)
			onPlay();
		else if (key == EventKeyboard::KeyCode::KEY_ESCAPE)
			onQuit();
	});

	// the Terms of Use notice 0.01 s in while UGV "30" is unset
	if (!GameStatsManager::getUGV("30"))
	{
		_showingTOS = true;
		runAction(Sequence::create(DelayTime::create(0.01f), CallFunc::create([this] { showTOS(); }), nullptr));
	}

	// the menu is a MusicDownloadDelegate: a finished news download refreshes the badge; unless Offline it starts the news
	// check and shows the badge
	MusicDownloadManager::Listener news;
	news.newsLoaded = [this] { updateNewsBadge(); };
	MusicDownloadManager::getInstance()->addListener(this, std::move(news));
	if (!offline)
	{
		MusicDownloadManager::getInstance()->checkNews();
		updateNewsBadge();
	}

	return true;
}
