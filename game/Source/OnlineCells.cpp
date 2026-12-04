#include "OnlineCells.h"

#include <ctime>
#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GJUserScore.h"
#include "GameLevelManager.h"
#include "LevelCell.h"
#include "LevelInfoLayer.h"
#include "LevelListLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ProfilePage.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/platform/RenderView.h"
#include "axmol/ui/Widget.h"
#include "external/base64.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	ui::Widget* makeRow(float w, float h, int row, Color32 overrideColor = Color32(0, 0, 0, 0))
	{
		auto cell = ui::Widget::create();
		cell->setContentSize({w, h});
		Color32 bg = (row & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255);
		if (overrideColor.a) bg = overrideColor;
		cell->addChild(LayerColor::create(Color32(bg.r, bg.g, bg.b, 255), w, h), -1);
		return cell;
	}

	void addSeparators(Node* cell, float w, float h)
	{
		auto lines = DrawNode::create();
		float px = 1.f;
		if (auto view = Director::getInstance()->getRenderView()) px = 1.f / std::max(0.01f, view->getScaleY());
		const Color c(Color32(0, 0, 0, 75));
		lines->drawLine({1.f, h}, {w - 1.f, h}, c, px, DrawNode::EndType::Butt, DrawNode::EndType::Butt);
		lines->drawLine({1.f, 0.f}, {w - 1.f, 0.f}, c, px, DrawNode::EndType::Butt, DrawNode::EndType::Butt);
		cell->addChild(lines, 5);
	}
}

// GJScoreCell::loadFromScore (:135599-136033), user search (type 2 scores: no rank)
ui::Widget* OnlineCells::createUserCell(const GJUserScore& s, float w, float h, int row)
{
	const bool me = s._accountID > 0 && s._accountID == GameToolbox::accountID();
	auto cell = makeRow(w, h, row, me ? Color32(230, 150, 10, 255) : Color32(0, 0, 0, 0));
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	auto icon = OnlineUI::createPlayerIcon(s._iconType, s._iconID, s._playerColor, s._playerColor2, s._special == 2);
	icon->setScale(s._iconType == 1 ? 0.9f : 1.f);
	icon->setPosition({30.f, h * 0.5f + 7.f});
	cell->addChild(icon, 1);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	cell->addChild(menu);

	auto name = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), s._userName);
	GameToolbox::limitLabelWidth(name, 120.f, 0.8f, 0.f);
	const int accountID = s._accountID;
	auto nameBtn = OnlineUI::item(name, [accountID](Node*) {
		if (accountID > 0) ProfilePage::create(accountID, false)->show();
	});
	menu->addChild(nameBtn);
	const Vec2 base = icon->getPosition() + Vec2(30.f, 7.f);
	const float nameW = name->getContentSize().width * name->getScale();
	nameBtn->setPosition(base + Vec2(nameW * 0.5f, 0.f));
	if (s._accountID <= 0)
	{
		name->setColor({90, 255, 255});
		nameBtn->setEnabled(false);
	}
	if (s._special == 2)
		icon->setPosition(icon->getPosition() + Vec2(0.f, -7.f));

	const bool cp = s._creatorpoints > 0;
	const float sc = cp ? 0.45f : 0.5f;
	const float wl = cp ? 36.f : 50.f;
	auto stat = [&](int value, float width) {
		auto l = Label::createWithBMFont(bigFont, LevelInfoLayer::pointsToString(value));
		cell->addChild(l, 2);
		l->setAnchorPoint({0.f, 0.5f});
		GameToolbox::limitLabelWidth(l, width, sc, 0.f);
		return l;
	};
	auto statIcon = [&](const char* frame, Label* after) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		cell->addChild(spr, 2);
		spr->setPosition(after->getPosition() + Vec2(after->getContentSize().width * after->getScale() + 10.f, 0.f));
		spr->setScale(0.7f);
		return spr;
	};
	auto next = [](Sprite* icon) { return icon->getPosition() + Vec2(icon->getContentSize().width * icon->getScale() * 0.5f + 8.f, 0.f); };

	auto stars = stat(s._stars, 60.f);
	stars->setPosition(base + Vec2(nameW + 5.f, -2.f));
	auto starIcon = statIcon("GJ_starsIcon_001.png", stars);
	auto moons = stat(s._moons, 60.f);
	moons->setPosition(next(starIcon));
	statIcon("GJ_moonsIcon_001.png", moons);

	auto diamonds = stat(s._diamonds, wl);
	diamonds->setPosition({62.f, h * 0.5f - 13.f});
	auto diamondIcon = statIcon("GJ_diamondsIcon_001.png", diamonds);
	auto coins = stat(s._secretCoins, wl);
	coins->setPosition(next(diamondIcon));
	auto coinIcon = statIcon("GJ_coinsIcon_001.png", coins);
	auto ucoins = stat(s._usercoins, wl);
	ucoins->setPosition(next(coinIcon));
	auto ucoinIcon = statIcon("GJ_coinsIcon2_001.png", ucoins);
	auto demons = stat(s._demons, wl);
	demons->setPosition(next(ucoinIcon));
	auto demonIcon = statIcon("GJ_demonIcon_001.png", demons);
	if (cp)
	{
		auto cpl = stat(s._creatorpoints, wl);
		cpl->setPosition(next(demonIcon));
		auto hammer = Sprite::createWithSpriteFrameName("GJ_hammerIcon_001.png");
		cell->addChild(hammer, 2);
		// :136024-136029 the offset uses the demon label's scale
		hammer->setPosition(cpl->getPosition() + Vec2(cpl->getContentSize().width * demons->getScale() + 10.f, 0.f));
		hammer->setScale(0.7f);
	}
	addSeparators(cell, w, h);
	return cell;
}

std::string OnlineCells::listDifficultyFrame(int d)
{
	if (d < 0 || d > 10 || d == 0) return "difficulty_auto_btn_001.png";
	if (d == 6 || d == 7) return fmt::format("difficulty_{:02}_btn_001.png", d + 1);
	if (d == 8) return "difficulty_06_btn_001.png";
	return fmt::format("difficulty_{:02}_btn_001.png", d);
}

int OnlineCells::completedLevels(const GJLevelList& list)
{
	int n = 0;
	for (int id : list.levels)
		if (GJGameLevel* l = GameLevelManager::getInstance()->getSavedLevel(id); l && l->_normalPercent >= 100.f) n++;
	return n;
}

static std::string formatDate(int ts)
{
	std::time_t t = ts;
	std::tm tm{};
#ifdef _WIN32
	localtime_s(&tm, &t);
#else
	localtime_r(&t, &tm);
#endif
	char buf[64];
	std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
	return buf;
}

void OnlineCells::showListInfo(const GJLevelList& list)
{
	std::string desc = "(No description provided)";
	if (!list.description.empty())
	{
		std::string b = list.description;
		std::replace(b.begin(), b.end(), '_', '/');
		std::replace(b.begin(), b.end(), '-', '+');
		std::string d = base64_decode(b);
		if (!d.empty()) desc = d;
	}
	desc += fmt::format("\n\nList ID: <cy>{}</c>\nUploaded: <cy>{}</c>", list.listID, formatDate(list.uploadDate));
	if (list.updateDate > 0 && list.updateDate != list.uploadDate)
		desc += fmt::format("\nUpdated: <cy>{}</c>", formatDate(list.updateDate));
	AlertLayer::create("List Info", desc, "OK", 380.f, nullptr)->show();
}

// LevelListCell::loadFromList (:138590-139140)
ui::Widget* OnlineCells::createListCell(const std::shared_ptr<GJLevelList>& list, float w, float h, int row)
{
	auto cell = makeRow(w, h, row);
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	auto face = Sprite::createWithSpriteFrameName(listDifficultyFrame(list->difficulty));
	face->setPosition({26.f, h * 0.5f});
	cell->addChild(face, 2);

	const int completed = completedLevels(*list), total = (int)list->levels.size();
	const bool hasReward = list->reward > 0 && list->rewardCount > 0;
	const bool claimed = false;
	int denominator = total;
	if (hasReward)
	{
		face->setPosition(face->getPosition() + Vec2(0.f, 5.f));
		auto diamond = Sprite::createWithSpriteFrameName("diamond_small01_001.png");
		cell->addChild(diamond);
		diamond->setPosition(face->getPosition() + Vec2(8.f, -30.f));
		auto reward = Label::createWithBMFont(bigFont, fmt::format("{}", list->reward));
		reward->setAnchorPoint({1.f, 0.5f});
		reward->setPosition(diamond->getPosition() + Vec2(-8.f, 0.f));
		reward->setScale(0.4f);
		cell->addChild(reward);
		denominator = list->rewardCount;
	}
	const bool showDiamonds = hasReward && !claimed;
	if (list->featured)
	{
		auto coin = Sprite::createWithSpriteFrameName("GJ_featuredCoin_001.png");
		coin->setPosition(face->getPosition());
		cell->addChild(coin, 1);
	}

	auto name = Label::createWithBMFont(bigFont, list->name);
	name->setAnchorPoint({0.f, 0.5f});
	name->setPosition({50.f, h * 0.5f + 30.f});
	GameToolbox::limitLabelWidth(name, 190.f, 0.7f, 0.f);
	cell->addChild(name);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	cell->addChild(menu, 3);
	auto viewSpr = ButtonSprite::create("View", 50, 0, 0.6f, true, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto view = OnlineUI::item(viewSpr, [list](Node*) {
		auto next = TransitionFade::create(0.5f, LevelListLayer::scene(list));
		// (a created list's back replaces the scene, LevelListLayer::onBack 0x42ef00)
		if (list->listType == 2) Director::getInstance()->replaceScene(next);
		else Director::getInstance()->pushScene(next);
	});
	menu->addChild(view);
	view->setPosition({w - viewSpr->getContentSize().width * 0.5f - 9.f, h * 0.5f});

	auto creator = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "By " + list->userName);
	GameToolbox::limitLabelWidth(creator, 140.f, 0.7f, 0.f);
	const int accountID = list->accountID;
	auto creatorBtn = OnlineUI::item(creator, [accountID](Node*) {
		if (accountID > 0) ProfilePage::create(accountID, false)->show();
	});
	menu->addChild(creatorBtn);
	creatorBtn->setPosition(name->getPosition() + Vec2(creator->getContentSize().width * 0.5f * creator->getScale() + 2.f, -21.f));

	// progress (:138912-138977)
	auto track = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	track->setColor({0, 0, 0});
	track->setOpacity(125);
	// 2.2091 LevelListCell::loadFromList (0x15ecb1-0x15ecc1): scaleY flt 0x3f23d70b, scaleX flt 0x3ef5c290 (one ulp above 0.64f / 0.48f);
	// x = name label x + track width * scaleX * 0.5, y = height * 0.5 - 12. Not ported: name x is 50 + 5 when bool +0x239 is set (50 here)
	track->setScaleY(0.64000005f);
	track->setScaleX(0.48000002f);
	track->setPosition({name->getPositionX() + track->getContentSize().width * 0.48000002f * 0.5f, h * 0.5f - 12.f});
	cell->addChild(track, 3);
	auto fill = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	track->addChild(fill, 1);
	fill->setAnchorPoint({0.f, 0.5f});
	fill->setScaleX(0.978f);
	fill->setScaleY(0.76f);
	const float fw = fill->getContentSize().width, fh = fill->getContentSize().height;
	fill->setPosition({(fw * (1.f - 0.978f)) * 0.5f, track->getContentSize().height * 0.5f});
	fill->setColor((!hasReward || claimed) ? Color32(80, 190, 255) : Color32(255, 84, 50));
	const float frac = denominator > 0 ? std::min(1.f, (float)completed / (float)denominator) : 0.f;
	fill->setTextureRect(Rect(0.f, 0.f, fw * frac, fh));
	auto count = Label::createWithBMFont(bigFont, fmt::format("{}/{}", completed, denominator));
	count->setScale(0.4f);
	cell->addChild(count, 4);
	count->setPosition(track->getPosition() + Vec2(0.f, 0.5f));

	// LevelListCell::loadFromList 0x15e330, a created list: the state instead of the stats
	if (list->listType == 2)
	{
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.6f);
		icon->setPosition({name->getPositionX() + 8.f, 14.f});
		cell->addChild(icon);
		auto state = Label::createWithBMFont(bigFont, list->uploaded ? "Uploaded" : "Unpublished");
		state->setAnchorPoint({0.f, 0.5f});
		state->setScale(0.4f);
		state->setPosition(icon->getPosition() + Vec2(13.f, 0.f));
		cell->addChild(state);
		addSeparators(cell, w, h);
		return cell;
	}

	// stats (:139003-139122)
	auto dlIcon = Sprite::createWithSpriteFrameName("GJ_downloadsIcon_001.png");
	dlIcon->setScale(0.6f);
	dlIcon->setPosition({name->getPositionX() + 9.f, 14.f});
	cell->addChild(dlIcon);
	auto dl = Label::createWithBMFont(bigFont, LevelCell::intToShortString(list->downloads));
	dl->setAnchorPoint({0.f, 0.5f});
	dl->setScale(0.4f);
	dl->setPosition(dlIcon->getPosition() + Vec2(9.f, 0.f));
	GameToolbox::limitLabelWidth(dl, 45.f, 0.4f, 0.f);
	cell->addChild(dl);
	auto likeIcon = Sprite::createWithSpriteFrameName(list->likes >= 0 ? "GJ_likesIcon_001.png" : "GJ_dislikesIcon_001.png");
	likeIcon->setScale(0.6f);
	likeIcon->setPosition({dl->getPositionX() + dl->getContentSize().width * dl->getScale() + 25.f, dlIcon->getPositionY()});
	cell->addChild(likeIcon);
	auto likes = Label::createWithBMFont(bigFont, LevelCell::intToShortString(list->likes));
	likes->setAnchorPoint({0.f, 0.5f});
	likes->setScale(0.4f);
	likes->setPosition(likeIcon->getPosition() + Vec2(10.f, 0.f));
	GameToolbox::limitLabelWidth(likes, 45.f, 0.4f, 0.f);
	cell->addChild(likes);
	likeIcon->setPosition(likeIcon->getPosition() + Vec2(0.f, 1.f));
	if (showDiamonds)
	{
		auto d = Sprite::createWithSpriteFrameName("diamond_small01_001.png");
		cell->addChild(d, 10);
		d->setPosition(track->getPosition() + Vec2(73.f, 0.f));
		auto check = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
		check->setScale(0.6f);
		check->setPosition({likes->getPositionX() + likes->getContentSize().width * likes->getScale() + 25.f, dlIcon->getPositionY()});
		cell->addChild(check);
		auto prog = Label::createWithBMFont(bigFont, fmt::format("{}/{}", completed, total));
		prog->setAnchorPoint({0.f, 0.5f});
		prog->setScale(0.4f);
		prog->setPosition(check->getPosition() + Vec2(10.f, 0.f));
		GameToolbox::limitLabelWidth(prog, 45.f, 0.4f, 0.f);
		cell->addChild(prog);
	}

	auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.65f);
	auto info = OnlineUI::item(infoSpr, [list](Node*) { showListInfo(*list); });
	info->setSizeMult(1.2f);
	menu->addChild(info);
	info->setPosition(name->getPosition() + Vec2(name->getContentSize().width * name->getScale() + 15.f, -1.f));

	addSeparators(cell, w, h);
	return cell;
}
