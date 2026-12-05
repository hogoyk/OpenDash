#include "LeaderboardsLayer.h"
#include "WindowLayout.h"

#include <fmt/format.h>
#include <map>
#include <set>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJUserScore.h"
#include "GameLevelManager.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineCells.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "CreatorDestinations.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/ListView.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// GameLevelManager::m_leaderboardType / m_leaderboardStat (GLM +0x538 / +0x53c): the last tab and stat, kept between visits
	int s_leaderboardType = 0;
	int s_leaderboardStat = 0;

	// GameManager flag [0x56] (2.209 selectLeaderboard): the own score row is ready. The own row is not built here, so
	// it is treated as always ready.
	constexpr bool kUserScoreReady = true;

	// GameLevelManager leaderboard cache: a stored result per "lb_<type>_<stat>" key, and the requests in flight
	std::map<std::string, std::vector<std::shared_ptr<GJUserScore>>> s_stored;
	std::set<std::string> s_active;

	// the leaderboard key "lb_%i_%i": the tab type, then the stat (0 for creators)
	std::string leaderboardKey(int type, int stat)
	{
		return fmt::format("lb_{}_{}", type, type != 3 ? stat : 0);
	}

	// GameLevelManager::getLeaderboardScores (2.209 0x235df0): type 2 relative (count 50), 4 friends, 3 creators, else top
	// (count 100); relative and friends fail at once without an account
	void requestLeaderboard(LeaderboardsLayer* layer, std::shared_ptr<bool> alive, int type, int stat)
	{
		const std::string key = leaderboardKey(type, stat);
		const bool loggedIn = GameToolbox::accountID() > 0;
		if ((type == 2 || type == 4) && !loggedIn)
		{
			layer->loadLeaderboardFailed(key);
			return;
		}
		if (s_active.contains(key))
			return;
		s_active.insert(key);

		const char* typeName = type == 2 ? "relative" : type == 4 ? "friends" : type == 3 ? "creators" : "top";
		const int count = type == 2 ? 50 : 100;
		const int sentStat = type != 3 ? stat : 0;
		std::string post = GameToolbox::getBasePostString();
		if (loggedIn)
			post += fmt::format("&accountID={}&gjp2={}", GameToolbox::accountID(), GameToolbox::accountGJP2());
		post += fmt::format("&type={}&count={}&stat={}&secret={}", typeName, count, sentStat, GameToolbox::kGJSecret);

		GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getGJScores20.php", post, ax::network::HttpRequest::Type::POST,
			[key, type, alive, layer](ax::network::HttpClient*, ax::network::HttpResponse* response) {
				s_active.erase(key);
				if (!*alive)
					return;
				std::string body = "-1";
				if (auto str = GameToolbox::getResponse(response))
					body = *str;
				// onGetLeaderboardScoresCompleted (2.209 0x236200): "-1" = failed
				if (body == "-1")
				{
					layer->loadLeaderboardFailed(key);
					return;
				}
				// createAndGetScores (2.209 0x21cb00): '|' separated user records
				std::vector<std::shared_ptr<GJUserScore>> users;
				for (auto rec : GameToolbox::splitByDelimStringView(body, '|'))
				{
					if (rec.empty())
						continue;
					if (GJUserScore* u = GJUserScore::createWithResponse(rec))
					{
						GameLevelManager::getInstance()->storeUserName(u->_userID, u->_accountID, u->_userName);
						users.emplace_back(u);
					}
				}
				(void)type;
				s_stored[key] = users;
				layer->loadLeaderboardFinished(key, users);
			});
	}

	// GJ_table layout copied from LevelBrowserLayer (GJListLayer::init, :340867-341058, no title)
	LayerColor* createListLayer(Node* list, Color32 color, float w, float h)
	{
		auto layer = LayerColor::create(color, w, h);
		auto bottom = Sprite::createWithSpriteFrameName("GJ_table_bottom_001.png");
		bottom->setPosition({w / 2, -10.f});
		layer->addChild(bottom, 10);
		auto top = Sprite::createWithSpriteFrameName("GJ_table_top02_001.png");
		top->setPosition({w / 2, h + 15.f});
		layer->addChild(top, 10);
		auto left = Sprite::createWithSpriteFrameName("GJ_table_side_001.png");
		left->setAnchorPoint({0.f, 0.f});
		left->setPosition({-20.f, 0.f});
		left->setScaleY(h / left->getContentSize().height);
		layer->addChild(left, 9);
		auto right = Sprite::createWithSpriteFrameName("GJ_table_side_001.png");
		right->setAnchorPoint({1.f, 0.f});
		right->setPosition({w + 20.f, 0.f});
		right->setScaleY(left->getScaleY());
		right->setFlippedX(true);
		layer->addChild(right, 9);
		if (list)
			layer->addChild(list, 6);
		return layer;
	}
}

ax::Scene* CreatorDestinations::leaderboards()
{
	return LeaderboardsLayer::scene();
}

// CreatorLayer::onLeaderboards (2.209 0x136020): scene + LeaderboardsLayer with the saved type / stat
ax::Scene* LeaderboardsLayer::scene()
{
	auto scene = ax::Scene::create();
	scene->addChild(LeaderboardsLayer::create(s_leaderboardType, s_leaderboardStat));
	return WindowLayout::rebuildable(scene, [] { return LeaderboardsLayer::scene(); });
}

LeaderboardsLayer* LeaderboardsLayer::create(int type, int stat)
{
	auto ret = new (std::nothrow) LeaderboardsLayer();
	if (ret && ret->init(type, stat))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

LeaderboardsLayer::~LeaderboardsLayer()
{
	*_alive = false;
}

void LeaderboardsLayer::onExit()
{
	*_alive = false;
	Layer::onExit();
}

// LeaderboardsLayer::init (2.209 0x3d7a30)
bool LeaderboardsLayer::init(int type, int stat)
{
	if (!ax::Node::init())
		return false;
	const int initType = type != 0 ? type : 1;

	// resetTimerForKey on every leaderboard key: each visit fetches again
	for (int t : {1, 4, 2})
		for (int st = 0; st < 4; st++)
			s_stored.erase(leaderboardKey(t, st));
	s_stored.erase(leaderboardKey(3, 0));

	OnlineUI::addBackground(this, -2);   // :16378-16430 (addChild GJ_gradientBG, z -2) + the side arts

	// loading circle, hidden until selectLeaderboard
	_loading = LoadingCircle::create();
	addChild(_loading, 105);
	_loading->setVisible(false);

	const Size win = Director::getInstance()->getCanvasSize();
	_text = TextArea::create("No <cg>Internet</c> connection!", "bigFont.fnt", 1.f, 600.f, {0.5f, 1.f}, 30.f);
	_text->setPosition({win.width * 0.5f, win.height * 0.5f + 10.f});
	_text->setScale(0.6f);
	addChild(_text, 2);
	_text->setVisible(false);

	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();
	(void)sR;
	auto infoMenu = GDMenu::create();
	addChild(infoMenu, 10);
	auto info = OnlineUI::item("GJ_infoIcon_001.png", [this](Node*) { onInfo(); });
	info->setSizeMult(2.f);
	infoMenu->addChild(info);
	info->setPosition(OnlineUI::toMenu(infoMenu, {sL + 30.f, sB + 30.f}));

	setupTabs();

	selectLeaderboard(initType, stat);

	auto backBtn = OnlineUI::item("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backBtn);
	addChild(backMenu, 1);
	backMenu->setPosition({sL + 24.f, sT - 23.f});

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (OnlineUI::isPopupOpen())
			return;
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onBack();
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);
	return true;
}

// setupTabs (2.209 0x3d8d40): four toggler tabs (menus at z 2 / -1) and the four stat buttons (menu z 10)
void LeaderboardsLayer::setupTabs()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float y = H * 0.5f + 110.f + 13.f + 10.f;

	auto tab = [this, W, y](const char* offFrame, const char* onFrame, float x, int z, int type, MenuItemToggler*& out) {
		auto menu = GDMenu::create();
		addChild(menu, z);
		auto off = Sprite::createWithSpriteFrameName(offFrame);
		auto on = Sprite::createWithSpriteFrameName(onFrame);
		out = MenuItemToggler::create(off, on, [this, type](MenuItemToggler*) {
			selectLeaderboard(type, _stat);
		});
		out->setSizeMult(0.9f);
		out->toggle(false);
		menu->addChild(out);
		out->setPosition(OnlineUI::toMenu(menu, {W * 0.5f + x, y}));
	};
	tab("top_tab_off_001.png", "top_tab_on_001.png", -142.5f, 2, 1, _topTab);
	tab("friends_tab_off_001.png", "friends_tab_on_001.png", -47.5f, 2, 4, _friendsTab);
	tab("global_tab_off_001.png", "global_tab_on_001.png", 47.5f, -1, 2, _globalTab);
	tab("creators_tab_off_001.png", "creators_tab_on_001.png", 142.5f, -1, 3, _creatorsTab);

	static const char* kStatIcons[4] = {"GJ_starsIcon_001.png", "GJ_moonsIcon_001.png", "GJ_demonIcon_001.png",
		"GJ_coinsIcon2_001.png"};
	auto menu = GDMenu::create();
	addChild(menu, 10);
	for (int i = 0; i < 4; i++)
	{
		auto icon = Sprite::createWithSpriteFrameName(kStatIcons[i]);
		if (!icon)
			continue;
		icon->setScale(0.9f);
		auto btn = ButtonSprite::create(icon, 32, 0, 32.f, 1.f, false, GameToolbox::getTextureString("GJ_button_01.png"), false);
		auto item = OnlineUI::item(btn, [this, i](Node*) { onStat(i); });
		item->setScale(0.6f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {W * 0.5f + 220.f, H * 0.5f + 52.5f - 35.f * i}));
		_statButtons.emplace_back(btn, item);
	}
}

// selectLeaderboard (2.209 0x3d9980)
void LeaderboardsLayer::selectLeaderboard(int type, int stat)
{
	if (_type == type && _stat == stat)
		return;
	_type = type;
	_stat = stat;
	s_leaderboardType = type;
	s_leaderboardStat = stat;
	toggleTabButtons();
	_loading->setVisible(true);
	_text->setVisible(false);

	if (!kUserScoreReady)
		return;

	const std::string key = leaderboardKey(type, stat);
	if (auto it = s_stored.find(key); it != s_stored.end())
	{
		loadLeaderboardFinished(key, it->second);
		return;
	}
	setupLevelBrowser(nullptr);
	requestLeaderboard(this, _alive, type, stat);
}

// toggleTabButtons (2.209 0x3d9cf0): all stat buttons are off for creators
void LeaderboardsLayer::toggleTabButtons()
{
	_topTab->toggle(_type == 1);
	_topTab->setEnabled(_type != 1);
	_friendsTab->toggle(_type == 4);
	_friendsTab->setEnabled(_type != 4);
	_globalTab->toggle(_type == 2);
	_globalTab->setEnabled(_type != 2);
	_creatorsTab->toggle(_type == 3);
	_creatorsTab->setEnabled(_type != 3);
	for (int i = 0; i < (int)_statButtons.size(); i++)
	{
		auto& [btn, item] = _statButtons[i];
		btn->updateBGImage(GameToolbox::getTextureString(i == _stat ? "GJ_button_02.png" : "GJ_button_01.png"));
		item->setEnabled(_type != 3);
	}
}

// setupLevelBrowser (2.209 0x3d96b0)
void LeaderboardsLayer::setupLevelBrowser(const std::vector<std::shared_ptr<GJUserScore>>* users)
{
	if (_list)
		_list->removeFromParent();
	const Size win = Director::getInstance()->getCanvasSize();
	const float listH = 220.f;

	auto list = ui::ListView::create();
	list->setDirection(ui::ScrollView::Direction::VERTICAL);
	list->setBounceEnabled(true);
	list->setScrollBarEnabled(false);
	list->setClippingEnabled(true);
	list->setClippingType(ui::Layout::ClippingType::SCISSOR);
	list->setContentSize({356.f, listH});
	list->setAnchorPoint({0.f, 0.f});
	list->setPosition({0.f, 0.f});
	if (users)
	{
		const float cellH = 60.f;
		int row = 0;
		for (const auto& u : *users)
			list->pushBackCustomItem(OnlineCells::createUserCell(*u, 356.f, cellH, row++));
		// BoomListView::init: lockList when the rows don't fill the view
		if (row * cellH <= listH)
			list->setBounceEnabled(false);
	}

	_list = createListLayer(list, {191, 114, 62, 255}, 356.f, listH);
	addChild(_list);
	_list->setPosition({(win.width - 356.f) / 2, (win.height - listH) / 2 - 10.f + 5.f});
}

bool LeaderboardsLayer::isCorrect(const std::string& key) const
{
	return key == currentKey();
}

std::string LeaderboardsLayer::currentKey() const
{
	return leaderboardKey(_type, _stat);
}

// loadLeaderboardFinished (2.209 0x3d9fd0)
void LeaderboardsLayer::loadLeaderboardFinished(const std::string& key, const std::vector<std::shared_ptr<GJUserScore>>& users)
{
	if (!isCorrect(key))
		return;
	_users = users;
	setupLevelBrowser(&_users);
	_loading->setVisible(false);
	_text->setVisible(false);
}

// loadLeaderboardFailed (2.209 0x3da090): the account hint for friends (4) and online (2)
void LeaderboardsLayer::loadLeaderboardFailed(const std::string& key)
{
	if (!isCorrect(key))
		return;
	_loading->setVisible(false);
	if (_type == 4)
		_text->setString("Create an <cg>account</c> to\ncompare scores\nwith <cl>Friends</c>!");
	else if (_type == 2)
		_text->setString("Create an <cg>account</c> to\ncompare scores\n <cl>Online</c>!");
	else
		return;
	_text->setVisible(true);
}

// onStat (2.209 0x3d98d0)
void LeaderboardsLayer::onStat(int stat)
{
	selectLeaderboard(_type, stat);
}

// onInfo (2.209 0x3da370): the per-tab explanation popup
void LeaderboardsLayer::onInfo()
{
	std::string title, text;
	switch (_type)
	{
	case 1:
		title = "Top 100";
		text = "The <cg>Top 100</c> leaderboard shows the players with the most <cy>Stars</c> in the game. Players must be "
			   "<cl>manually whitelisted</c> by a Leaderboard Moderator to appear here, ensuring legitimate rankings.";
		break;
	case 2:
		title = "Global";
		text = "The <cg>Global</c> leaderboard shows players in order of <cy>Stars</c>.\n"
			   "Players banned by Leaderboard Moderators are excluded.";
		break;
	case 3:
		title = "Creators";
		text = "The <cg>Creators</c> leaderboard is sorted by amount of Creator Points. Creating a rated level rewards 1, "
			   "<cy>Featured</c> rewards 2, <co>Epic</c> rewards 3, <cp>Legendary</c> rewards 4, and <cj>Mythic</c> rewards 5.";
		break;
	case 4:
		title = "Friends";
		text = "The <cg>Friends</c> leaderboard shows your friends in order of <cy>Stars</c>.";
		break;
	default:
		return;
	}
	AlertLayer::create(title, text, 300.f)->show();
}

// onBack (2.209 0x3da8c0) / keyBackClicked
void LeaderboardsLayer::onBack()
{
	GameToolbox::popSceneWithTransition(0.5f);
}
