#include "LevelLeaderboard.h"

#include <map>
#include <random>
#include <fmt/format.h>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "LevelInfoLayer.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ProfilePage.h"
#include "TextArea.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	std::vector<std::string> split(std::string_view s, char sep)
	{
		std::vector<std::string> out;
		size_t p = 0;
		for (;;)
		{
			size_t q = s.find(sep, p);
			out.emplace_back(s.substr(p, q == std::string_view::npos ? std::string_view::npos : q - p));
			if (q == std::string_view::npos) break;
			p = q + 1;
		}
		return out;
	}

	std::string msToTimeString(int ms)
	{
		const int minutes = ms / 60000, seconds = (ms / 1000) % 60, millis = ms % 1000;
		return minutes > 0 ? fmt::format("{}:{:02}.{:03}", minutes, seconds, millis) : fmt::format("{}.{:03}", seconds, millis);
	}

	// GJLevelScoreCell::loadFromScore (:136344-136610)
	ui::Widget* createScoreCell(const LevelScore& s, float w, float h, bool platformer, bool pointsMode, int row)
	{
		auto cell = ui::Widget::create();
		cell->setContentSize({w, h});
		Color32 bg = (row & 1) ? Color32(194, 114, 62) : Color32(161, 88, 44);
		if (s.accountID > 0 && s.accountID == GameToolbox::accountID())
			bg = Color32(230, 150, 10);
		cell->addChild(LayerColor::create(Color32(bg.r, bg.g, bg.b, 255), w, h), -1);

		auto icon = OnlineUI::createPlayerIcon(s.iconType, s.icon, s.color1, s.color2, s.special == 2);
		icon->setScale(0.8f);
		icon->setPosition({60.f, h * 0.5f});
		cell->addChild(icon, 1);
		auto menu = GDMenu::create();
		menu->setPosition(Vec2::zero);
		cell->addChild(menu);

		if (s.rank >= 1 && s.rank <= 3)
		{
			auto r = Sprite::createWithSpriteFrameName(s.rank == 1 ? "rankIcon_top10_001.png" : s.rank == 2 ? "rankIcon_top50_001.png" : "rankIcon_top100_001.png");
			r->setPosition({22.f, h * 0.5f});
			r->setScale(0.8f);
			cell->addChild(r, 1);
		}
		else
		{
			auto r = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::format("{}", s.rank));
			r->setPosition({22.f, h * 0.5f});
			GameToolbox::limitLabelWidth(r, 20.f, 0.75f, 0.f);
			cell->addChild(r);
		}

		auto name = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), s.userName);
		if (platformer) GameToolbox::limitLabelWidth(name, 100.f, 0.7f, 0.f);
		else GameToolbox::limitLabelWidth(name, 130.f, 0.8f, 0.f);
		const int accountID = s.accountID;
		auto nameBtn = OnlineUI::item(name, [accountID](Node*) {
			if (accountID > 0) ProfilePage::create(accountID, false)->show();
		});
		menu->addChild(nameBtn);
		const Vec2 base = icon->getPosition() + Vec2(30.f, 0.f);
		const float nameW = name->getContentSize().width * name->getScale();
		nameBtn->setPosition(base + Vec2(nameW * 0.5f, 0.f));

		std::string scoreText;
		if (platformer) scoreText = pointsMode ? LevelInfoLayer::pointsToString(s.percent) : msToTimeString(s.percent);
		else scoreText = fmt::format("{}%", s.percent);
		auto score = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), scoreText);
		cell->addChild(score, 2);
		if (platformer)
		{
			score->setAnchorPoint({1.f, 0.5f});
			GameToolbox::limitLabelWidth(score, 85.f, 0.5f, 0.f);
			score->setPosition({w - 60.f, h * 0.5f});
		}
		else
		{
			score->setAnchorPoint({0.f, 0.5f});
			GameToolbox::limitLabelWidth(score, 200.f, 0.6f, 0.f);
			score->setPosition(base + Vec2(nameW + 6.f, -1.f));
			for (int i = 0; i < s.coins; i++)
			{
				auto coin = Sprite::createWithSpriteFrameName("usercoin_small01_001.png");
				coin->setScale(0.9f);
				cell->addChild(coin);
				coin->setPosition(score->getPosition() + Vec2(8.f * i + 65.f, 5.f));
			}
		}

		if (!s.age.empty())
		{
			auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("{} ago", s.age));
			age->setAnchorPoint({1.f, 0.5f});
			age->setScale(0.5f);
			age->setOpacity(125);
			cell->addChild(age, 1);
			age->setPosition({w - 11.f, 10.f});
			if (platformer) GameToolbox::limitLabelWidth(age, 35.f, 0.5f, 0.f);
		}
		return cell;
	}

	LayerColor* createCommentFrame(Node* list, float w, float h)
	{
		auto layer = LayerColor::create(Color32(191, 114, 62, 255), w, h);
		auto bottom = Sprite::createWithSpriteFrameName("GJ_commentTop2_001.png");
		bottom->setFlippedY(true);
		bottom->setPosition({w * 0.5f, 4.f});
		layer->addChild(bottom, 10);
		auto top = Sprite::createWithSpriteFrameName("GJ_commentTop2_001.png");
		top->setPosition({w * 0.5f, h - 4.f});
		layer->addChild(top, 10);
		auto left = Sprite::createWithSpriteFrameName("GJ_commentSide2_001.png");
		left->setAnchorPoint({0.f, 0.f});
		layer->addChild(left, 9);
		left->setPosition({-7.f, 0.f});
		left->setScaleY((h - 5.f) / left->getContentSize().height);
		auto right = Sprite::createWithSpriteFrameName("GJ_commentSide2_001.png");
		right->setAnchorPoint({1.f, 0.f});
		layer->addChild(right, 9);
		right->setPosition({w + 7.f, 0.f});
		right->setScaleY(left->getScaleY());
		right->setFlippedX(true);
		if (list) layer->addChild(list, 6);
		return layer;
	}

	std::map<std::string, std::vector<LevelScore>>& storedScores()
	{
		static std::map<std::string, std::vector<LevelScore>> s;
		return s;
	}
}

LevelLeaderboard* LevelLeaderboard::create(GJGameLevel* level, int type, int mode)
{
	auto ret = new (std::nothrow) LevelLeaderboard();
	if (ret && ret->init() && ret->initLayer(level, type, mode))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

LevelLeaderboard::~LevelLeaderboard()
{
	if (_alive) *_alive = false;
}

std::string LevelLeaderboard::key() const
{
	return fmt::format("ll_{}_{}_{}", _level->_levelID, _type, _mode);
}

bool LevelLeaderboard::initLayer(GJGameLevel* level, int type, int mode)
{
	_alive = std::make_shared<bool>(true);
	_level = level;
	_platformer = level->_length == 5;
	if (type == 3 && !_platformer) type = 1;
	_type = type;
	_mode = mode;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0, 0, 80, 80));
	bg->setOpacity(255);
	bg->setContentSize({440.f, 290.f});
	bg->setPosition({hw, hh});
	_mainLayer->addChild(bg, -1);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), level->_levelName + " Leaderboard");
	_mainLayer->addChild(title, 20);
	title->setPosition({hw, hh + 127.f});
	GameToolbox::limitLabelWidth(title, 300.f, 0.8f, 0.f);

	if (_platformer)
	{
		auto icon = Sprite::createWithSpriteFrameName(mode == 1 ? "GJ_pointsIcon_001.png" : "GJ_timeIcon_001.png");
		_mainLayer->addChild(icon, 20);
		icon->setPosition(title->getPosition() + Vec2(title->getScale() * title->getContentSize().width * 0.5f + 2.5f, -3.f));
		title->setPosition(title->getPosition() + Vec2(-(icon->getContentSize().width * 0.5f) - 2.5f, 0.f));
		auto modeBtn = [&](const char* frame, int tag, Vec2 off) {
			auto spr = Sprite::createWithSpriteFrameName(frame);
			auto bs = ButtonSprite::create(spr, 32, 0, 30.f, 1.f, true,
				GameToolbox::getTextureString(_mode == tag ? "GJ_button_02.png" : "GJ_button_01.png"), true);
			spr->setPosition(spr->getPosition() + off);
			bs->setScale(0.7f);
			auto item = OnlineUI::item(bs, [this, tag](Node*) {
				GameManager::getInstance()->set<int>("gv_0164", tag);
				reloadLeaderboard(_type, tag);
			});
			item->setEnabled(_mode != tag);
			menu->addChild(item);
			return item;
		};
		modeBtn("GJ_timeIcon_001.png", 0, {0.f, -0.5f})->setPosition({hw - 195.f, hh + 40.f + 20.f});
		modeBtn("GJ_pointsIcon_001.png", 1, {0.f, -1.f})->setPosition({hw - 195.f, hh + 40.f - 20.f});
	}

	auto closeBtn = OnlineUI::item("GJ_closeBtn_001.png", [this](Node*) { close(); });
	closeBtn->setSizeMult(1.6f);
	menu->addChild(closeBtn);
	closeBtn->setPosition({hw - 210.f, hh + 135.f});

	auto updSpr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	updSpr->setScale(0.6f);
	_updateBtn = OnlineUI::item(updSpr, [this](Node*) {
		if (GameToolbox::accountID() <= 0)
			return;
		storedScores().erase(key());
		loadScores(true);
	});
	_updateBtn->setSizeMult(1.5f);
	menu->addChild(_updateBtn);
	_updateBtn->setPosition({hw + 195.f, hh + 100.f});
	_updateBtn->setVisible(false);

	_loading = LoadingCircle::create();
	_mainLayer->addChild(_loading, 105);
	_loading->setVisible(false);

	_error = TextArea::create("No <cg>Internet</c> connection!", "bigFont.fnt", 1.f, 640.f, {0.5f, 1.f}, 20.f);
	_error->setPosition({hw, hh + 10.f});
	_error->setScale(0.6f);
	_mainLayer->addChild(_error, 2);
	_error->setVisible(false);

	// tabs (:558717-558784): friends / global / weekly (/ local)
	auto tabs = GDMenu::create();
	tabs->setPosition(Vec2::zero);
	_mainLayer->addChild(tabs, 2);
	static const char* kTabs[4] = {"levelLeaderboard_friendsBtn_001.png", "levelLeaderboard_globalBtn_001.png",
								   "levelLeaderboard_globalWeeklyBtn_001.png", "levelLeaderboard_localBtn_001.png"};
	const int count = _platformer ? 4 : 3;
	for (int i = 0; i < count; i++)
	{
		auto spr = Sprite::createWithSpriteFrameName(kTabs[i]);
		if (!spr) continue;
		auto item = OnlineUI::item(spr, [this, i](Node*) {
			if (GameToolbox::accountID() <= 0)
				return;   // onChangeType: logged-in gate
			GameManager::getInstance()->set<int>("gv_0098", i);
			reloadLeaderboard(i, _mode);
		});
		item->setTag(i);
		tabs->addChild(item);
		item->setPosition({hw + 195.f, hh + 42.f - 42.f * i + (_platformer ? 15.f : 0.f)});
		if (i == _type)
		{
			item->setEnabled(false);
			spr->setColor({150, 150, 150});
		}
	}

	loadScores(false);
	return true;
}

// show (:557668-557721): the panel slides in from x = -160 (EaseElasticOut(MoveTo 0.5), 0.6)
void LevelLeaderboard::show(Transitions)
{
	PopupLayer::show(kNone);
	const Vec2 p = _mainLayer->getPosition();
	_mainLayer->setPosition({-160.f, p.y});
	_mainLayer->runAction(EaseElasticOut::create(MoveTo::create(0.5f, p), 0.6f));
}

void LevelLeaderboard::close()
{
	if (_alive) *_alive = false;
	PopupLayer::close();
}

void LevelLeaderboard::reloadLeaderboard(int type, int mode)
{
	auto fresh = LevelLeaderboard::create(_level, type, mode);
	if (getParent())
	{
		getParent()->addChild(fresh, getLocalZOrder());
		fresh->setOpacity(getOpacity());
	}
	if (_alive) *_alive = false;
	removeFromParent();
}

// setupLeaderboard (:558064-558143): a 340 x 220 list of 40-high rows
void LevelLeaderboard::setupLeaderboard(const std::vector<LevelScore>* scores)
{
	if (_list)
		_list->removeFromParent();
	const Size win = Director::getInstance()->getCanvasSize();
	ui::ListView* view = nullptr;
	if (scores)
	{
		view = ui::ListView::create();
		view->setDirection(ui::ScrollView::Direction::VERTICAL);
		view->setBounceEnabled(scores->size() * 40.f > 220.f);
		view->setScrollBarEnabled(false);
		view->setClippingEnabled(true);
		view->setClippingType(ui::Layout::ClippingType::SCISSOR);
		view->setContentSize({340.f, 220.f});
		int row = 0;
		for (const auto& s : *scores)
			view->pushBackCustomItem(createScoreCell(s, 340.f, 40.f, _platformer, _mode == 1, row++));
	}
	_list = createCommentFrame(view, 340.f, 220.f);
	_mainLayer->addChild(_list);
	_list->setPosition({(win.width - 340.f) * 0.5f, (win.height - 220.f) * 0.5f - 10.f});
}

// loadScores (:558268-558328) + GameLevelManager::getLevelLeaderboard (:280893-281139)
void LevelLeaderboard::loadScores(bool force)
{
	const std::string k = key();
	if (!force)
	{
		auto it = storedScores().find(k);
		if (it != storedScores().end())
		{
			loadFinished(k, it->second);
			return;
		}
	}
	_loading->setVisible(true);
	_error->setVisible(false);
	_updateBtn->setVisible(false);
	setupLeaderboard(nullptr);
	if (GameToolbox::accountID() <= 0)
	{
		loadFailed(k);
		return;
	}

	// The request also submits the viewer's score: OpenDash sends 0 so the account's real GD score is never overwritten.
	const int levelID = _level->_levelID;
	const int percent = 0, time = 0, points = 0;
	const std::string s7 = GameLevelManager::genRandom(10);
	std::random_device rd;
	const int s5 = (int)(((double)(rd() & 0x7FFFFFFF) / 2147483648.0) * 1999.0);
	std::string s6 = ax::utils::base64Encode("", 0);
	const std::string raw = fmt::format("{}{}{}{}{}{}{}{}{}{}{}", GameToolbox::accountID(), levelID, percent, 0, 0, 0, 0, "", 0, 0,
										_level->_dailyNumber) + "yPg6pUrtWn0J" + s7;
	const std::string chk = GameLevelManager::makeChk(raw, "39673");
	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&levelID={}&percent={}&time={}&points={}&plat={}&secret={}&type={}&mode={}", levelID, percent, time, points,
						_platformer ? 1 : 0, GameToolbox::kGJSecret, _type, _mode);
	post += fmt::format("&s1={}&s2={}&s3={}&s4={}&s5={}&s6={}&s7={}&s8={}&s9={}&s10={}&chk={}", 8354, 3991, 4085, 1482, s5, s6, s7, 0, 5819,
						_level->_dailyNumber, chk);
	const char* url = _platformer ? "https://www.boomlings.com/database/getGJLevelScoresPlat.php"
								  : "https://www.boomlings.com/database/getGJLevelScores211.php";
	auto alive = _alive;
	GameToolbox::executeHttpRequest(url, post, ax::network::HttpRequest::Type::POST,
		[this, alive, k](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!*alive)
				return;
			auto str = GameToolbox::getResponse(response);
			if (!str)
			{
				loadFailed(k);
				return;
			}
			// onGetLevelLeaderboardCompleted (:274614): rows "|", "key:value" pairs
			std::vector<LevelScore> scores;
			for (const auto& row : split(*str, '|'))
			{
				auto f = split(row, ':');
				std::map<std::string, std::string> d;
				for (size_t i = 0; i + 1 < f.size(); i += 2) d[f[i]] = f[i + 1];
				if (d.empty()) continue;
				auto get = [&](const char* key) { auto it = d.find(key); return it == d.end() ? std::string() : it->second; };
				LevelScore s;
				s.userName = get("1");
				s.playerID = GameToolbox::stoi(get("2"));
				s.percent = GameToolbox::stoi(get("3"));
				s.rank = GameToolbox::stoi(get("6"));
				s.icon = GameToolbox::stoi(get("9"));
				s.color1 = GameToolbox::stoi(get("10"));
				s.color2 = GameToolbox::stoi(get("11"));
				s.coins = GameToolbox::stoi(get("13"));
				s.iconType = GameToolbox::stoi(get("14"));
				s.special = GameToolbox::stoi(get("15"));
				s.accountID = GameToolbox::stoi(get("16"));
				s.age = get("42");
				GameLevelManager::getInstance()->storeUserName(s.playerID, s.accountID, s.userName);
				scores.push_back(std::move(s));
			}
			storedScores()[k] = scores;
			loadFinished(k, scores);
		});
}

// loadLeaderboardFinished (:558209-558231)
void LevelLeaderboard::loadFinished(const std::string& k, const std::vector<LevelScore>& scores)
{
	if (k != key())
		return;
	setupLeaderboard(&scores);
	_loading->setVisible(false);
	_error->setVisible(false);
	_updateBtn->setVisible(_type != 3);
}

// loadLeaderboardFailed (:557987-558030)
void LevelLeaderboard::loadFailed(const std::string& k)
{
	if (k != key())
		return;
	_loading->setVisible(false);
	if (GameToolbox::accountID() > 0)
	{
		_updateBtn->setVisible(_type != 3);
		return;
	}
	_error->setString("Create an <cg>account</c> to\ncompare scores\nwith <cl>other players</c>!");
	_error->setVisible(true);
	_updateBtn->setVisible(_type != 3);
}
