#include "GameToolbox/scenetime.h"
#include "WindowLayout.h"
#include "jukebox/JBHooks.h"
#include "LevelInfoLayer.h"
#include "editor/LevelPagePopups.h"
#include "ODEnv.h"

#include <cmath>
#include <fmt/format.h>

#include <axmol/audio/AudioEngine.h>
#include "AlertLayer.h"
#include "CustomSongWidget.h"
#include "GameManager.h"
#include "GameOptionsLayer.h"
#include "GarageLayer.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameStatsManager.h"
#include "InfoLayer.h"
#include "LevelCell.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MusicDownloadManager.h"
#include "OnlineUI.h"
#include "GJAccountManager.h"
#include "PlayLayer.h"
#include "ProfilePage.h"
#include "RateLevelLayer.h"
#include "RatePopups.h"
#include "LevelLeaderboard.h"
#include "LevelEditorLayer.h"
#include "EditLevelLayer.h"
#include "LocalLevelManager.h"
#include "SetIDPopup.h"
#include "axmol/2d/ProgressTimer.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/scene/Scene.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

LevelInfoLayer* LevelInfoLayer::create(GJGameLevel* level)
{
	auto ret = new (std::nothrow) LevelInfoLayer();
	if (ret && ret->init(level))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

Scene* LevelInfoLayer::scene(GJGameLevel* level)
{
	auto scene = Scene::create();
	scene->addChild(LevelInfoLayer::create(level));
	return WindowLayout::rebuildable(scene, [level] { return LevelInfoLayer::scene(level); });
}

LevelInfoLayer::~LevelInfoLayer()
{
	auto glm = GameLevelManager::getInstance();
	if (glm->_levelDownloadDelegate == this)
		glm->_levelDownloadDelegate = nullptr;
}

void LevelInfoLayer::onEnter()
{
	Layer::onEnter();
	_isPlaying = false;
	clearPlayCircles();
	if (_playMenu) _playMenu->setVisible(!GameLevelManager::getInstance()->isDownloading(_level->_levelID));
	updateLabelValues();
}

// LevelInfoLayer::onEnterTransitionDidFinish (2.2091 Android 0x7ecfb8): uploadDeathData (OpenDash never uploads), then the
// level's server death data unless it is about to be downloaded (which brings it) - not for main / editor levels
void LevelInfoLayer::onEnterTransitionDidFinish()
{
	Layer::onEnterTransitionDidFinish();
	if (_level && !shouldDownloadLevel() && (unsigned)(_level->_levelType - 1) > 1)
		GameLevelManager::getInstance()->getDeathData(_level->_levelID, _level->_version, false);
}

void LevelInfoLayer::onExit()
{
	Layer::onExit();
}

std::string LevelInfoLayer::pointsToString(int value)
{
	if (value > -1000 && value < 1000)
		return std::to_string(value);
	std::string digits = std::to_string(value < 0 ? -(long long)value : (long long)value);
	std::string out;
	int n = 0;
	for (int i = (int)digits.size() - 1; i >= 0; --i)
	{
		out.insert(out.begin(), digits[i]);
		if (++n % 3 == 0 && i)
			out.insert(out.begin(), ',');
	}
	return value < 0 ? "-" + out : out;
}

static int difficultyFace(GJGameLevel* level)
{
	if (level->_demon)
	{
		switch (level->_demonDifficulty)
		{
		case 3: return 7;
		case 4: return 8;
		case 5: return 9;
		case 6: return 10;
		default: return 6;
		}
	}
	if (level->_difficultyDenominator <= 0)
		return 0;
	return (int)std::lround((double)level->_difficultyNumerator / (double)level->_difficultyDenominator);
}

bool LevelInfoLayer::init(GJGameLevel* level)
{
	if (!ax::Node::init())
		return false;
	_level = level;
	level->prefetchSong();

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();
	const bool isDaily = level->_dailyNumber > 0;
	const bool isWeekly = level->_dailyNumber > 100000;
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");

	// spinner (:249223-249230), hidden at init
	_loading = LoadingCircle::create();
	addChild(_loading, 105);
	_loading->setVisible(false);

	_playMenu = GDMenu::create();
	addChild(_playMenu, 3);
	auto sideMenu = GDMenu::create();
	addChild(sideMenu, 2);

	// background (:249245-249300)
	OnlineUI::addBackground(this, -2);
	if (isWeekly)
	{
		for (auto c : getChildren())
			if (auto s = dynamic_cast<Sprite*>(c); s && c->getLocalZOrder() == -2)
				s->setColor({51, 51, 51});
	}

	// title (:249301-249351)
	auto title = Label::createWithBMFont(bigFont, level->_levelName);
	addChild(title, 20);
	title->setPosition({W * 0.5f, sT - 17.f});
	GameToolbox::limitLabelWidth(title, isDaily ? 260.f : 300.f, 0.8f, 0.f);
	if (isDaily)
	{
		auto tag = Label::createWithBMFont(goldFont, isWeekly ? "(Weekly)" : "(Daily)");
		tag->setScale(0.6f);
		addChild(tag, 20);
		tag->setAnchorPoint({0.f, 0.5f});
		tag->setPosition(title->getPosition() + Vec2(title->getContentSize().width * 0.5f * title->getScale() + 3.f, -0.5f));
	}

	// byline (:249363-249398)
	const int accountID = level->_accountID;
	auto byline = Label::createWithBMFont(goldFont, "By " + level->_levelCreator);
	byline->setPosition({W * 0.5f, title->getPositionY() - 26.f});
	GameToolbox::limitLabelWidth(byline, 300.f, 0.8f, 0.f);
	const Vec2 bylinePos = byline->getPosition();
	auto bylineBtn = OnlineUI::item(byline, [accountID](Node*) {
		if (accountID > 0) ProfilePage::create(accountID, false)->show();
	});
	sideMenu->addChild(bylineBtn);
	bylineBtn->setPosition(OnlineUI::toMenu(sideMenu, bylinePos));
	if (accountID == 0)
	{
		byline->setColor({90, 255, 255});
		bylineBtn->setEnabled(false);
	}
	const float bylineHalf = byline->getContentSize().width * 0.5f * byline->getScale();
	Vec2 cursor{bylinePos.x + bylineHalf + 6.f, bylinePos.y - 1.f};

	// byline badges (:249401-249445)
	if (level->_copiedID == 0)
	{
		if (level->_objects <= 40000 && accountID > 0)
		{
			auto view = Sprite::createWithSpriteFrameName("GJ_viewProfileTxt_001.png");
			addChild(view, 2);
			view->setPosition(bylinePos + Vec2(bylineHalf + 48.f, -1.f));
		}
	}
	else
	{
		auto collab = Sprite::createWithSpriteFrameName("collaborationIcon_001.png");
		collab->setAnchorPoint({0.f, 0.5f});
		addChild(collab);
		collab->setPosition(cursor);
		cursor += Vec2(18.f, 0.f);
	}
	if (level->_objects > 40000)
	{
		auto high = Sprite::createWithSpriteFrameName("highObjectIcon_001.png");
		high->setAnchorPoint({0.f, 0.5f});
		addChild(high, 10);
		high->setPosition(cursor);
	}

	// play button (:249447-249459); the spinner sits on it
	_playBtn = OnlineUI::item(Sprite::createWithSpriteFrameName("GJ_playBtn2_001.png"), [this](Node*) { onPlay(); });
	_playMenu->addChild(_playBtn);
	_playBtn->setPosition(OnlineUI::toMenu(_playMenu, {W * 0.5f, H * 0.5f + 51.f}));
	if (_loading->getCircle())
		_loading->getCircle()->setPosition({W * 0.5f, H * 0.5f + 51.f});

	setupLevelInfo();
	setupProgressBars();

	// right column (:249503-249699)
	Vec2 pos = OnlineUI::toMenu(sideMenu, {sR - 30.f, sT - 30.f});
	auto addSide = [&](const char* frame, std::function<void(Node*)> cb) {
		auto item = OnlineUI::item(frame, cb);
		sideMenu->addChild(item);
		item->setPosition(pos);
		pos += Vec2(0.f, -50.f);
		return item;
	};
	if (!isDaily)
	{
		// confirmDelete (:245668-245691) -> onDelete (:247710): forget the downloaded copy, back out
		addSide("GJ_deleteBtn_001.png", [this](Node*) {
			auto alert = AlertLayer::create("Delete Level", "Are you sure you want to <cr>delete</c> this level?", "NO", "YES", 300.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert](Node*) {
				alert->close();
				GameLevelManager::getInstance()->deleteSavedLevel(_level->_levelID);
				onBack();
			});
			alert->show();
		});
		addSide("GJ_updateBtn_001.png", [this](Node*) {
			if (!_isPlaying) downloadLevel();
		});
	}
	addSide("GJ_infoBtn_001.png", [this](Node*) { InfoLayer::create(_level)->show(); });
	addSide("GJ_levelLeaderboardBtn_001.png", [this](Node*) {
		auto gm = GameManager::getInstance();
		const int type = gm->get<int>("gv_0098_set") ? gm->get<int>("gv_0098") : 1;
		LevelLeaderboard::create(_level, type, gm->get<int>("gv_0164"))->show();
	});
	_likeBtn = addSide(GameLevelManager::getInstance()->hasLikedItem(1, level->_levelID, 0) ? "GJ_like2Btn2_001.png" : "GJ_like2Btn_001.png",
		[this](Node*) {
			// onLike (:246430-246456): the vote popup; a repeat is ignored silently
			if (GameLevelManager::getInstance()->hasLikedItem(1, _level->_levelID, 0))
				return;
			LikeItemLayer::create(1, _level->_levelID, 0, [this](bool) {
				_likeBtn->setSpriteFrame("GJ_like2Btn2_001.png");
				updateLabelValues();
			})->show();
		});
	if (level->_stars == 0)
		addSide("GJ_starBtn_001.png", [this](Node*) {
			// onRateStars (:246166-246231): the rating guide once, then the popup
			auto gm = GameManager::getInstance();
			if (!gm->get<int>("rating_guide_seen"))
			{
				gm->set<int>("rating_guide_seen", 1);
				gm->save();
				AlertLayer::create("Rating guide",
					"<co>Auto:</c> 1 Star or Moon\n<cl>Easy:</c> 2 Stars or Moons\n<cg>Normal:</c> 3 Stars or Moons\n<cy>Hard:</c> 4 to 5 Stars or Moons\n"
					"<cr>Harder:</c> 6 to 7 Stars or Moons\n<ca>Insane:</c> 8 to 9 Stars or Moons\n<cp>Demon:</c> 10 Stars or Moons\n"
					"(These values are not assigned before a rating is manually given by RobTop.)", "OK", 300.f, nullptr)->show();
				return;
			}
			RateStarsLayer::create(_level->_levelID, _level->_length == 5)->show();
		});
	if (level->_demon)
		addSide("GJ_rateDiffBtn_001.png", [this](Node*) { RateDemonLayer::create(_level->_levelID)->show(); });
	{
		// the left column (2.2091 LevelInfoLayer::init 0x41d6da-0x41db01); no moderator level (mod = 0). GJ_starBtnMod, GJ_deleteServerBtn and
		// the owner's GJ_updateBtn are not ported. Clone button: plain GJ_duplicateBtn for owner / mod, else by copy password (1 = free, 0 = hidden).
		auto am          = GJAccountManager::sharedState();
		const bool owner = am->getUserID() == level->_playerID || (am->getAccountID() != 0 && am->getAccountID() == level->_accountID);
		const int mod    = 0;
		const bool modStar   = mod == 1 || mod == 2;
		const bool delServer = owner || mod >= 2;
		const bool plain     = owner || mod >= 1;
		const float n        = (float)((delServer ? 1 : 0) + (modStar ? 1 : 0) + (owner ? 1 : 0));
		const float hh       = H - 51.f;
		const float r        = (hh - 92.f) / (n * 50.f + 48.f);
		const float scale    = r <= 1.f ? r : 1.f;
		const float spacing  = scale * 50.f;
		Vec2 lpos            = OnlineUI::toMenu(sideMenu, {sL + 30.f + 0.f, spacing * n * 0.5f + (hh + 92.f) * 0.5f});
		lpos.y -= spacing * n;   // (the unported buttons' places)
		const int pw = GameToolbox::stoi(level->_XORPassword);
		auto spr = Sprite::createWithSpriteFrameName(plain || pw == 1 ? "GJ_duplicateBtn_001.png" : "GJ_duplicateLockedBtn_001.png");
		spr->setScale(scale);
		auto clone = OnlineUI::item(spr, [this, plain](Node*) { plain ? confirmClone() : tryCloneLevel(); });
		sideMenu->addChild(clone);
		clone->setPosition(lpos);
		if (!plain)
		{
			_cloneBtn = clone;
			_cloneBtn->setVisible(pw != 0);
			_cloneBtn->setEnabled(_cloneBtn->isVisible());
		}
	}

	// back (:249701-249717)
	auto backBtn = OnlineUI::item("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backBtn);
	addChild(backMenu, 1);
	backMenu->setPosition({sL + 24.f, sT - 23.f});

	// bottom-left info + favourite / folder column (:249738-249903)
	auto leftMenu = GDMenu::create();
	addChild(leftMenu, 2);
	auto infoIcon = OnlineUI::item("GJ_infoIcon_001.png", [this](Node*) { InfoLayer::showLevelInfo(_level); });
	infoIcon->setSizeMult(1.2f);
	leftMenu->addChild(infoIcon);
	infoIcon->setPosition(OnlineUI::toMenu(leftMenu, {sL + 30.f, sB + 30.f}));

	// LevelInfoLayer::init (:249849-249857): GJ_optionsBtn_001 at 0.65, (30, 70) -> onLevelOptions, which opens
	// GameLevelOptionsLayer (Low Detail Mode / Disable Shake) once the level is downloaded
	auto optSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
	optSpr->setScale(0.65f);
	auto opt = OnlineUI::item(optSpr, [this](Node*) {
		if (_level && !_level->_levelString.empty()) GameOptionsLayer::createForLevel(_level)->show();
	});
	leftMenu->addChild(opt);
	opt->setPosition(OnlineUI::toMenu(leftMenu, {30.f, 70.f}));

	auto garageMenu = GDMenu::create();
	addChild(garageMenu, 21);
	garageMenu->setPosition({W - 85.f, H - 25.f});
	auto garage = OnlineUI::item("garageRope_001.png", [](Node*) {
		Director::getInstance()->pushScene(TransitionMoveInT::create(0.5f, GarageLayer::scene(true)));
	});
	garage->setSizeMult(1.2f);
	garage->setDestination({0.f, -8.f});
	garage->setPosition({0.f, -8.f});
	garageMenu->addChild(garage);

	if (!isDaily)
	{
		// onFavorite (:246388-246414)
		auto heart = OnlineUI::item(level->_favourite ? "gj_heartOn_001.png" : "gj_heartOff_001.png", nullptr);
		heart->setCallback([this, heart](Node*) {
			_level->_favourite = !_level->_favourite;
			heart->setSpriteFrame(_level->_favourite ? "gj_heartOn_001.png" : "gj_heartOff_001.png");
			GameLevelManager::getInstance()->saveLevelsToDisk();
		});
		heart->setSizeMult(1.1f);
		leftMenu->addChild(heart, 100);
		heart->setPosition(infoIcon->getPosition() + Vec2(38.f, 0.f));

		auto upSpr = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
		upSpr->setScale(0.9f);
		upSpr->setRotation(90.f);
		auto up = OnlineUI::item(upSpr, [this](Node*) {
			auto alert = AlertLayer::create("Move to Top", "Move this level to the top of the levels list?", "NO", "YES", 300.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert](Node*) {
				alert->close();
				GameLevelManager::getInstance()->moveSavedLevel(_level->_levelID, true);
			});
			alert->show();
		});
		up->setSizeMult(1.1f);
		leftMenu->addChild(up, 100);
		up->setPosition(OnlineUI::toMenu(leftMenu, {W - 73.f, 55.f}));
		auto downSpr = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
		downSpr->setFlippedY(true);
		downSpr->setScale(0.9f);
		downSpr->setRotation(-90.f);
		auto down = OnlineUI::item(downSpr, [this](Node*) {
			auto alert = AlertLayer::create("Move to Bottom", "Move this level to the bottom of the levels list?", "NO", "YES", 300.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert](Node*) {
				alert->close();
				GameLevelManager::getInstance()->moveSavedLevel(_level->_levelID, false);
			});
			alert->show();
		});
		down->setSizeMult(1.1f);
		leftMenu->addChild(down, 100);
		down->setPosition(up->getPosition() + Vec2(0.f, -30.f));

		auto folderSpr = Sprite::createWithSpriteFrameName("gj_folderBtn_001.png");
		auto folderLabel = Label::createWithBMFont(bigFont, fmt::format("{}", level->_folder));
		folderSpr->addChild(folderLabel, 1);
		folderLabel->setPosition({folderSpr->getContentSize().width * 0.5f, folderSpr->getContentSize().height * 0.5f + 1.f});
		GameToolbox::limitLabelWidth(folderLabel, 24.f, 0.55f, 0.f);
		folderSpr->setScale(0.8f);
		// onSetFolder (:245371-245398): SetFolderPopup(folder, saved levels, "Set Folder")
		auto folder = OnlineUI::item(folderSpr, [this, folderLabel](Node*) {
			showSetFolderPopup(_level->_folder, false, "Set Folder", [this, folderLabel](int value) {
				_level->_folder = value;
				folderLabel->setString(fmt::format("{}", value));
				GameToolbox::limitLabelWidth(folderLabel, 24.f, 0.55f, 0.f);
				GameLevelManager::getInstance()->saveLevelsToDisk();
			});
		});
		folder->setSizeMult(1.2f);
		leftMenu->addChild(folder);
		folder->setPosition(OnlineUI::toMenu(leftMenu, {W - 73.f, 80.f}));
		auto listSpr = Sprite::createWithSpriteFrameName("GJ_listAddBtn_001.png");
		listSpr->setScale(0.9f);
		auto list = OnlineUI::item(listSpr, [](Node*) {});
		leftMenu->addChild(list);
		list->setPosition(folder->getPosition() + Vec2(0.f, 35.f));
	}

	// song widget (:249816-249847)
	_songWidget = CustomSongWidget::create(level->_songID, level->_officialSongID);
	addChild(_songWidget);
	_songWidget->setPosition({W * 0.5f, sB + 45.f});
	// :249848 (2.2081 LevelInfoLayer::init @ 0x2f7340): the level's songs / SFX (GJGameLevel m_songIDs, m_sfxIDs,
	// m_songSize)
	_songWidget->updateWithMultiAssets(level->_songIDs, level->_sfxIDs, level->_songSize);

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (OnlineUI::isPopupOpen())
			return;
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE) onBack();
		else if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_SPACE || e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ENTER) onPlay();
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

	// download decision (:249461-249494)
	if (shouldDownloadLevel())
		downloadLevel();
	else if (_level->_gameVersion >= 22 && _level->_timestamp == 0 && !_level->_timestampFetched && _level->_levelID > 0)
	{
		// OpenDash-only: a saved 2.2 copy without its key 57 timestamp is re-downloaded once, in the background (play stays
		// available; a failure is silent)
		_silentRefresh = true;
		auto glm = GameLevelManager::getInstance();
		glm->_levelDownloadDelegate = this;
		glm->downloadLevel(_level->_levelID);
	}

	// test probe: OPENDASH_ONLINE_DL=1 presses the song widget's download button after a moment
	// test probe: OPENDASH_ONLINE_POPUP=info|leaderboard|like|rate|demon opens that popup after a moment
	if (const char* pop = odGetenv("OPENDASH_ONLINE_POPUP"))
	{
		std::string which = pop;
		scheduleOnce([this, which](float) {
			if (which == "info") { auto l = InfoLayer::create(_level); l->show(); }
			else if (which == "comments") { auto l = InfoLayer::create(_level); l->show(); GameManager::getInstance()->setGameVariable("0090", false); }
			else if (which == "leaderboard") LevelLeaderboard::create(_level, 1, 0)->show();
			else if (which == "like") LikeItemLayer::create(1, _level->_levelID, 0)->show();
			else if (which == "rate") RateStarsLayer::create(_level->_levelID, false)->show();
			else if (which == "demon") RateDemonLayer::create(_level->_levelID)->show();
		}, 1.5f, "probePopup");
	}
	if (odGetenv("OPENDASH_ONLINE_DL"))
		scheduleOnce([this](float) { _songWidget->onDownload(); }, 1.f, "probeDL");
	// test probe: OPENDASH_ONLINE_PLAY=1 presses Play once the level is here (the real entry: download, deferred load)
	if (odGetenv("OPENDASH_ONLINE_PLAY"))
		schedule([this](float) {
			if (shouldDownloadLevel() || _isPlaying || !_playMenu->isVisible()) return;
			unschedule("probePlay");
			_songWarningAccepted = true;
			_highObjectsAccepted = true;
			scenetime::mark("=== PLAY pressed");
			onPlay();
		}, 0.25f, "probePlay");
	// Jukebox (JBLevelInfoLayer::init): the level ID for the verified NONGs
	// (Jukebox's one-time "click on the disc icon" tutorial is not ported)
	_songWidget->setLevelID(_level->_levelID);
	return true;
}

// setupLevelInfo (:248597-248843)
void LevelInfoLayer::setupLevelInfo()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const bool hasStars = _level->_stars > 0;
	const bool platformer = _level->_length == 5;

	auto timeIcon = Sprite::createWithSpriteFrameName("GJ_timeIcon_001.png");
	auto dlIcon = Sprite::createWithSpriteFrameName("GJ_downloadsIcon_001.png");
	_orbIcon = Sprite::createWithSpriteFrameName("currencyOrbIcon_001.png");
	_likesIcon = Sprite::createWithSpriteFrameName("GJ_likesIcon_001.png");
	auto mk = [&]() {
		auto l = Label::createWithBMFont(bigFont, " ");
		l->setScale(0.5f);
		l->setAnchorPoint({0.f, 0.5f});
		return l;
	};
	_lengthLabel = mk();
	_downloadsLabel = mk();
	_likesLabel = mk();
	_orbsLabel = mk();
	for (Node* n : std::initializer_list<Node*>{timeIcon, dlIcon, _orbIcon, _likesIcon, _downloadsLabel, _lengthLabel, _likesLabel, _orbsLabel})
		addChild(n);

	const float x = win.width * 0.5f + 80.f;
	float y = win.height * 0.5f + 51.f;
	const float x2 = x + 33.f;
	const float step = hasStars ? 28.f : 30.f;
	if (hasStars) y += 10.f;
	dlIcon->setAnchorPoint({0.f, 0.5f});
	dlIcon->setPosition({x, y + step});
	_downloadsLabel->setPosition({x2, dlIcon->getPositionY()});
	_likesIcon->setAnchorPoint({0.f, 0.5f});
	_likesIcon->setPosition({x, y + 1.f});
	_likesLabel->setPosition({x2, _likesIcon->getPositionY()});
	timeIcon->setAnchorPoint({0.f, 0.5f});
	timeIcon->setPosition({x, y - step});
	_lengthLabel->setPosition({x2, timeIcon->getPositionY() + (platformer ? 6.f : 0.f)});
	_orbIcon->setAnchorPoint({0.f, 0.5f});
	_orbIcon->setPosition({x + 1.f, y - 2.f * step});
	_orbsLabel->setPosition({x2, _orbIcon->getPositionY()});
	_orbIcon->setVisible(hasStars);
	_orbsLabel->setVisible(hasStars);

	_diffPos = Vec2(win.width * 0.5f - 100.f, y + 5.f);
	_diffFace = Sprite::createWithSpriteFrameName("difficulty_01_btn_001.png");
	addChild(_diffFace, 3);
	_diffFace->setPosition(_diffPos);
	_starIcon = Sprite::createWithSpriteFrameName(platformer ? "moon_small01_001.png" : "star_small01_001.png");
	addChild(_starIcon);
	_starIcon->setPosition(_diffPos + Vec2(8.f, -30.f));
	_starLabel = Label::createWithBMFont(bigFont, "0");
	addChild(_starLabel);
	_starLabel->setAnchorPoint({1.f, 0.5f});
	_starLabel->setPosition(_starIcon->getPosition() + Vec2(-8.f, 0.f));
	_starLabel->setScale(0.4f);
	_starLabelY = _starLabel->getPositionY();

	updateLabelValues();
}

// updateLabelValues (:248076-248467)
void LevelInfoLayer::updateLabelValues()
{
	if (!_lengthLabel)
		return;
	static const char* kLen[6] = {"Tiny", "Short", "Medium", "Long", "XL", "Plat."};
	_lengthLabel->setString((_level->_length >= 0 && _level->_length <= 5) ? kLen[_level->_length] : "XL");
	_downloadsLabel->setString(pointsToString(_level->_downloads));
	// :248202-248212: "%i/%i" getAwardedCurrencyForLevel (the paid-% dict) / (int)(getBaseCurrencyForLevel * 1.25)
	const int base = GameStatsManager::getBaseCurrencyForLevel(_level);
	const int total = (int)(base * 1.25f);
	const int awarded = GameStatsManager::getAwardedCurrencyForLevel(_level);
	_orbsLabel->setString(fmt::format("{}/{}", awarded, total));
	_likesLabel->setString(pointsToString(_level->_likes));
	_likesIcon->setSpriteFrame(_level->_likes < 0 ? "GJ_dislikesIcon_001.png" : "GJ_likesIcon_001.png");
	GameToolbox::limitLabelWidth(_lengthLabel, 60.f, 0.5f, 0.f);
	GameToolbox::limitLabelWidth(_downloadsLabel, 60.f, 0.5f, 0.f);
	GameToolbox::limitLabelWidth(_likesLabel, 60.f, 0.5f, 0.f);
	GameToolbox::limitLabelWidth(_orbsLabel, 60.f, 0.5f, 0.f);

	// difficulty face + feature coin
	Vec2 point = _diffPos;
	int face = difficultyFace(_level);
	float yOff = 0.f;
	if (_level->_demon)
	{
		point.y += 5.f;
		yOff = -4.f;
	}
	_diffFace->setSpriteFrame(_level->_auto ? std::string("difficulty_auto_btn_001.png") : fmt::format("difficulty_{:02}_btn_001.png", face));
	_diffFace->setPosition(point);
	if (_featureCoin)
	{
		_featureCoin->removeFromParent();
		_featureCoin = nullptr;
	}
	const char* coinFrame = nullptr;
	if (_level->_epic > 0)
		coinFrame = _level->_epic == 1 ? "GJ_epicCoin_001.png" : _level->_epic == 2 ? "GJ_epicCoin2_001.png" : "GJ_epicCoin3_001.png";
	else if (_level->_featureScore > 0)
		coinFrame = "GJ_featuredCoin_001.png";
	if (coinFrame)
	{
		_featureCoin = Sprite::createWithSpriteFrameName(coinFrame);
		_diffFace->addChild(_featureCoin, -2);
		_featureCoin->setPosition(_diffFace->getContentSize() / 2);
	}

	const bool hasStars = _level->_stars > 0;
	_starLabel->setString(fmt::format("{}", _level->_stars));
	if (GameStatsManager::hasCompletedStarLevel(_level))   // :248292-248300
		_starLabel->setColor({255, 255, 50});
	_starLabel->setVisible(hasStars);
	_starIcon->setVisible(hasStars);
	_starLabel->setPositionY(_starLabelY + yOff);
	_starIcon->setPositionY(_starLabelY + yOff);
	_orbsLabel->setVisible(hasStars);
	_orbIcon->setVisible(hasStars);

	// coins (:248346-248466)
	for (auto c : _coins) c->removeFromParent();
	_coins.clear();
	const int count = std::min(_level->_coins, 3);
	const float cy = hasStars ? ((_level->_dailyNumber > 0 || _level->_gauntlet) ? -60.f : -45.5f) : -31.5f;
	for (int i = 0; i < count; i++)
	{
		float cx = 0.f;
		if (i == 0) cx = count == 2 ? -5.f : count > 2 ? -10.f : 0.f;
		else if (i == 1) cx = count == 2 ? 5.f : 0.f;
		else cx = 10.f;
		auto coin = Sprite::createWithSpriteFrameName("usercoin_small01_001.png");
		addChild(coin);
		coin->setPosition(_diffPos + Vec2(cx, cy + yOff));
		_coins.push_back(coin);
		// :248418-248466: collected = a user coin or a pending one; verified: only an uncollected coin greys,
		// unverified: bronze (255,175,75) collected / dark bronze (165,113,48) not
		const std::string coinKey = _level->getCoinKey(i + 1);
		const bool has = GameStatsManager::hasUserCoin(coinKey) || GameStatsManager::hasPendingUserCoin(coinKey);
		if (_level->_verifiedCoins)
		{
			if (!has)
				coin->setColor({165, 165, 165});
		}
		else
			coin->setColor(has ? Color32(255, 175, 75) : Color32(165, 113, 48));
	}
}

// setupProgressBars (:246915-247105)
void LevelInfoLayer::setupProgressBars()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	auto makeBar = [&](Vec2 pos, float percent, Color32 fillColor) {
		auto track = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
		track->setColor({0, 0, 0});
		track->setOpacity(125);
		track->setScale(0.7f);
		addChild(track, 3);
		track->setPosition(pos);
		auto fill = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
		fill->setScaleX(0.992f);
		fill->setScaleY(0.86f);
		fill->setColor(fillColor);
		const float w = fill->getContentSize().width;
		const float h = fill->getContentSize().height;
		track->addChild(fill, 1);
		fill->setAnchorPoint({0.f, 0.5f});
		fill->setPosition({(w - w * 0.992f) * 0.5f, track->getContentSize().height * 0.5f});
		fill->setTextureRect(Rect(0.f, 0.f, w * std::min(100.f, std::max(0.f, percent)) / 100.f, h));
		auto label = Label::createWithBMFont(bigFont, fmt::format("{}%", (int)percent));
		addChild(label, 4);
		label->setPosition(pos);
		label->setScale(0.4f);
		return track;
	};
	const Vec2 p1{win.width * 0.5f, OnlineUI::screenBottom() + 136.f};
	auto t1 = makeBar(p1, _level->_normalPercent, {0, 255, 0});
	auto t2 = makeBar(p1 + Vec2(0.f, -32.f), _level->_practicePercent, {0, 255, 255});
	auto normal = Label::createWithBMFont(bigFont, "Normal Mode");
	addChild(normal, 4);
	normal->setPosition(t1->getPosition() + Vec2(0.f, 15.f));
	normal->setScale(0.4f);
	auto practice = Label::createWithBMFont(bigFont, "Practice Mode");
	addChild(practice, 4);
	practice->setPosition(t2->getPosition() + Vec2(0.f, 15.f));
	practice->setScale(0.4f);
}

// shouldDownloadLevel (:246691-246710)
bool LevelInfoLayer::shouldDownloadLevel() const
{
	return _level->_levelString.empty();
}

// downloadLevel (:246726-246782)
void LevelInfoLayer::downloadLevel()
{
	_playMenu->setVisible(false);
	_loading->setVisible(true);
	auto glm = GameLevelManager::getInstance();
	glm->_levelDownloadDelegate = this;
	glm->downloadLevel(_level->_levelID, _level->_dailyNumber);   // (2.2091: id, m_gauntletLevel, m_dailyID)
}

// levelDownloadFinished (:250059-250119)
void LevelInfoLayer::levelDownloadFinished(GJGameLevel* level)
{
	if (level->_levelID != _level->_levelID)
		return;
	_silentRefresh = false;
	_loading->setVisible(false);
	_level = level;
	_playMenu->setVisible(true);
	updateLabelValues();
	updateCloneBtn();   // (the copy password only comes with the download: a page opened from a search had none)
	// levelDownloadFinished (2.2081 @ 0x2fba60): the downloaded level's songs / SFX
	_songWidget->updateWithMultiAssets(level->_songIDs, level->_sfxIDs, level->_songSize);
}

// levelDownloadFinished (2.2091 0x420a1e-0x420c8a), after updateLabelValues: m_cloneBtn->setVisible(password != 0); when
// visible its normal image takes GJ_duplicateBtn (password 1) or GJ_duplicateLockedBtn; then setEnabled(isVisible())
void LevelInfoLayer::updateCloneBtn()
{
	if (!_cloneBtn)
		return;
	const int pw = GameToolbox::stoi(_level->_XORPassword);
	_cloneBtn->setVisible(pw != 0);
	if (_cloneBtn->isVisible())
	{
		if (auto spr = dynamic_cast<Sprite*>(_cloneBtn->getSprite()))
			spr->setSpriteFrame(pw == 1 ? "GJ_duplicateBtn_001.png" : "GJ_duplicateLockedBtn_001.png");
	}
	_cloneBtn->setEnabled(_cloneBtn->isVisible());
}

// levelDownloadFailed (:245418-245431)
void LevelInfoLayer::levelDownloadFailed(int)
{
	if (_silentRefresh) { _silentRefresh = false; return; }
	_loading->setVisible(false);
	AlertLayer::create("Error", "Level download failed, please try again later.", "OK", 300.f, nullptr)->show();
}

// onPlay (:247297-247549)
void LevelInfoLayer::onPlay()
{
	if (_isPlaying || !_playMenu->isVisible())
		return;
	if (shouldDownloadLevel())
	{
		downloadLevel();
		return;
	}
	auto gm = GameManager::getInstance();
	if (!gm->getGameVariable("0083") && _level->_songID != 0 && !_songWarningAccepted
		&& !MusicDownloadManager::getInstance()->isSongDownloaded(_level->_songID))
	{
		showSongWarning();
		return;
	}
	if (_level->_coins > 0 && !_level->_verifiedCoins && !gm->getGameVariable("0063"))
	{
		gm->setGameVariable("0063", true);
		AlertLayer::create("Unverified Coins",
			"This level contains <cr>unverified</c> user coins (bronze).\nThe coins will not count until they become <cg>verified</c> (silver).", "OK", 300.f, nullptr)->show();
		return;
	}
	if (!gm->getGameVariable("0082") && _level->_objects > 40000 && !_highObjectsAccepted)
	{
		const char* text = _level->_objects <= 80000
			? "This level has a <co>high object</c> count and can be <cr>unstable</c> on some devices. This may effect <cg>performance</c>, <cl>load time</c> etc."
			: "This level has a <cr>VERY HIGH object</c> count and can be <cr>unstable</c> on some devices. This may effect <cg>performance</c>, <cl>load time</c> etc.";
		auto alert = AlertLayer::create("High Objects", text, "Cancel", "Play", 380.f, nullptr, nullptr);
		alert->setBtn2Callback([this, alert](Node*) {
			alert->close();
			_highObjectsAccepted = true;
			onPlay();
		});
		alert->show();
		return;
	}
	playLevel();
}

// onPlay (:247395-247495) + playStep2..4 (:245896-246037): the play sprite dims to 125, three static d_circle rings (1.88 z-5, 1.63 z-2,
// 1.75 z-4) and a radial progress timer (1.75, z-3) fill while the level loads, then a 0.5 s CCTransitionFade into the PlayLayer.
void LevelInfoLayer::playLevel()
{
	_isPlaying = true;
	AudioEngine::stopAll();
	GameToolbox::playEffect("playSound_01.ogg", 1.0f);
	_level->_musicID = _level->_officialSongID;

	Color32 ringAB{0, 46, 115}, ringC{0, 87, 218}, progress{100, 255, 0};
	if (_level->_dailyNumber > 100000)
	{
		ringAB = {23, 23, 23};
		ringC = {43, 43, 43};
		progress = {255, 50, 0};
	}
	Node* playSpr = _playBtn->getSprite();
	const Vec2 center = playSpr->getContentSize() / 2;
	auto ring = [&](float scale, Color32 color, int z) {
		auto r = Sprite::createWithSpriteFrameName("d_circle_01_001.png");
		r->setPosition(center);
		r->setScale(scale);
		r->setColor(color);
		playSpr->addChild(r, z);
		_playCircles.push_back(r);
	};
	ring(1.88f, ringAB, -5);
	ring(1.63f, ringAB, -2);
	ring(1.75f, ringC, -4);
	auto timerSpr = Sprite::createWithSpriteFrameName("d_circle_01_001.png");
	timerSpr->setColor(progress);
	auto timer = ProgressTimer::create(timerSpr);
	timer->setType(ProgressTimer::Type::RADIAL);
	timer->setPosition(center);
	timer->setScale(1.75f);
	timer->setPercentage(0.f);
	playSpr->addChild(timer, -3);
	_playCircles.push_back(timer);
	playSpr->setColor({125, 125, 125});
	_playMenu->setEnabled(false);

	// OpenDash builds the PlayLayer in one go (no per-tick object loading), so the ring fills in one step
	GJGameLevel* level = _level;
	runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this, timer, level]() {
		GameManager::getInstance()->_sceneEnum = 3;   // LevelInfoLayer::playStep3 (2.2081 0x2fd1d8)
		auto scene = PlayLayer::scene(level);
		timer->setPercentage(100.f);
		Director::getInstance()->pushScene(TransitionFade::create(0.5f, scene));
	}), nullptr));
}

void LevelInfoLayer::clearPlayCircles()
{
	for (auto c : _playCircles) c->removeFromParent();
	_playCircles.clear();
	if (_playBtn) _playBtn->getSprite()->setColor({255, 255, 255});
	if (_playMenu) _playMenu->setEnabled(true);
}

// tryCloneLevel (:246053-246090): a free copy goes straight to the confirm; a password level asks for it
void LevelInfoLayer::tryCloneLevel()
{
	const int stored = GameToolbox::stoi(_level->_XORPassword);
	if (stored == 1)
	{
		confirmClone();
		return;
	}
	if (_cloneAttempts > 4)
	{
		AlertLayer::create("Error", "Too many failed attempts!", "OK", nullptr)->show();
		return;
	}
	// NumberInputLayer: the password, checked as pw + 1000000 or pw + 10000 (:246106-246130)
	SetIDPopup::create(0, 0, 99999999, "Enter Password", "OK", false, 0, 60.f, [this, stored](int pw) {
		if (pw + 1000000 == stored || pw + 10000 == stored)
		{
			confirmClone();
			return;
		}
		_cloneAttempts++;
		AlertLayer::create("Error", "Incorrect password!", "OK", nullptr)->show();
	})->show();
}

// confirmClone (:245626-245652) -> onClone (:247624-247675): the copy opens in the editor
void LevelInfoLayer::confirmClone()
{
	auto alert = AlertLayer::create("Clone Level", "Create a <cl>copy</c> of this <cg>level</c>?", "NO", "YES", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		if (shouldDownloadLevel())
			return;
		// FLAlert_Clicked (2.2081): sceneEnum 2, createNewLevel + copyLevelInfo, the copy's m_originalLevel = this
		// level's original (or its own ID), then the copy's EditLevelLayer
		GameManager::getInstance()->_sceneEnum = 2;
		GJGameLevel* copy = GameLevelManager::getInstance()->createNewLevel();
		copy->copyLevelInfo(_level);
		copy->_copiedID = _level->_copiedID != 0 ? _level->_copiedID : _level->_levelID;
		LocalLevelManager::sharedState()->save();
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, EditLevelLayer::scene(copy)));
	});
	alert->show();
}

// showSongWarning (:247259-247281)
void LevelInfoLayer::showSongWarning()
{
	auto alert = AlertLayer::create("No Song",
		"This level uses a <cl>custom song</c> that has not been <cg>downloaded</c> yet.\nDo you want to play without music?\n<cy>Download by using the bar below</c>",
		"Cancel", "Play", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		_songWarningAccepted = true;
		onPlay();
	});
	alert->show();
}

void LevelInfoLayer::onBack()
{
	auto glm = GameLevelManager::getInstance();
	if (glm->_levelDownloadDelegate == this)
		glm->_levelDownloadDelegate = nullptr;
	GameToolbox::popSceneWithTransition(0.5f);
}
