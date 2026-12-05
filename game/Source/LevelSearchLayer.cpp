#include "LevelSearchLayer.h"
#include "WindowLayout.h"

#include <fmt/format.h>

#include "AlertLayer.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "LevelBrowserLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MoreSearchLayer.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

static const Color32 kOn{255, 255, 255, 255};
static const Color32 kOff{125, 125, 125, 255};

// SearchButton::init (:242701-242775): a GJ_longBtn sprite with a bigFont caption (z 1, labelScale) and
// an icon (z 1, scale 1.1) centred together as one group.
static Sprite* createSearchButton(const char* bg, const char* text, float labelScale, const char* icon)
{
	auto spr = Sprite::createWithSpriteFrameName(bg);
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
	spr->addChild(label, 1);
	label->setScale(labelScale);
	auto ic = Sprite::createWithSpriteFrameName(icon);
	spr->addChild(ic, 1);
	ic->setScale(1.1f);
	const Size bs = spr->getContentSize();
	const float iw = ic->getContentSize().width * 1.1f;
	const float lw = label->getContentSize().width * labelScale + 5.f;
	const float half = iw * 0.5f;
	const float total = (half + lw + 10.f) * 0.5f;
	label->setPosition({bs.width * 0.5f - total + lw * 0.5f - 1.f, bs.height * 0.5f + 1.f});
	ic->setPosition({bs.width * 0.5f + total - half, bs.height * 0.5f});
	return spr;
}

LevelSearchLayer* LevelSearchLayer::create(int mode)
{
	auto ret = new (std::nothrow) LevelSearchLayer();
	if (ret && ret->init(mode))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

Scene* LevelSearchLayer::scene(int mode)
{
	auto scene = Scene::create();
	scene->addChild(LevelSearchLayer::create(mode));
	return WindowLayout::rebuildable(scene, [mode] { return LevelSearchLayer::scene(mode); });
}

bool LevelSearchLayer::init(int mode)
{
	if (!ax::Node::init())
		return false;
	_mode = mode;

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();

	OnlineUI::addBackground(this, -3);   // :243088-243128

	// top-right column: clear filters (X), more options (+), levels/lists mode (:243129-243182)
	auto menuTop = GDMenu::create();
	addChild(menuTop, 2);
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { confirmClearFilters(); });
	closeBtn->setPosition(OnlineUI::toMenu(menuTop, {sR - 25.f, sT - 25.f}));
	menuTop->addChild(closeBtn);

	auto plusSpr = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
	plusSpr->setScale(0.8f);
	auto plusBtn = OnlineUI::item(plusSpr, [this](Node*) { onMoreOptions(); });
	plusBtn->setSizeMult(1.5f);
	if (_mode == 1)
	{
		plusSpr->setColor(kOff);
		plusBtn->setEnabled(false);
	}
	plusBtn->setPosition(closeBtn->getPosition() + Vec2(0.f, -50.f));
	menuTop->addChild(plusBtn);

	auto modeSpr = Sprite::createWithSpriteFrameName(_mode != 0 ? "GJ_viewLevelsBtn_001.png" : "GJ_viewListsBtn_001.png");
	modeSpr->setScale(0.8f);
	auto modeBtn = OnlineUI::item(modeSpr, [this](Node*) { onSearchMode(); });
	modeBtn->setPosition(plusBtn->getPosition() + Vec2(0.f, -50.f));
	menuTop->addChild(modeBtn);

	// search bar (:243183-243249)
	auto searchBg = ui::Scale9Sprite::createWithSpriteFrameName("square02b_001.png", Rect(0, 0, 80, 80));
	if (!searchBg) searchBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	searchBg->setOpacity(255);
	searchBg->setContentSize({365.f, 40.f});
	addChild(searchBg, -2);
	searchBg->setPosition({W / 2, H / 2 + 130.f});
	searchBg->setColor({0, 56, 141});

	auto innerBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	innerBg->setOpacity(255);
	innerBg->setContentSize({210.f, 30.f});
	addChild(innerBg, -1);
	innerBg->setPosition({W / 2 - 73.f, H / 2 + 130.f});
	innerBg->setColor({0, 39, 98});

	_placeholder = _mode == 1 ? "Enter a list or id" : "Enter a level, user or id";
	_searchField = GDTextInput::create(194.f, 50.f, _placeholder, "bigFont.fnt");
	addChild(_searchField, 20);
	_searchField->setPosition({W / 2 - 174.f, H / 2 + 130.f});
	_searchField->setLabelAnchor({0.f, 0.5f});
	// web only: hover / click on the drawn 210 x 30 inner bar, not GD's taller 194 x 50 box
	_searchField->setWebHitRect(Rect(innerBg->getPositionX() - 105.f - _searchField->getPositionX(), -15.f, 210.f, 30.f));
	_searchField->setMaxLabelScale(0.7f);
	_searchField->setMaxLabelWidth(194.f);
	_searchField->setCharLimit(20);
	_searchField->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
	// updateSearchLabel (:241206-241261): placeholder (108,153,216), typed text white
	_searchField->setLabelPlaceholderColor({108, 153, 216, 255});
	_searchField->setLabelNormalColor({255, 255, 255, 255});
	_searchField->onClosed = [this](GDTextInput*) { updateSearchLabel(); };
	updateSearchLabel();

	auto menuSearch = GDMenu::create();
	addChild(menuSearch);
	auto searchBtn = OnlineUI::item("GJ_longBtn06_001.png", [this](Node*) { onSearch(); });
	searchBtn->setPosition(OnlineUI::toMenu(menuSearch, {W / 2 + 63.f, H / 2 + 130.f}));
	menuSearch->addChild(searchBtn);
	auto userBtn = OnlineUI::item("GJ_longBtn05_001.png", [this](Node*) { onSearchUser(); });
	userBtn->setPosition(OnlineUI::toMenu(menuSearch, {W / 2 + 110.f, H / 2 + 130.f}));
	menuSearch->addChild(userBtn);
	auto clearBtn = OnlineUI::item("GJ_longBtn07_001.png", [this](Node*) { onClearFreeSearch(); });
	clearBtn->setPosition(OnlineUI::toMenu(menuSearch, {W / 2 + 157.f, H / 2 + 130.f}));
	menuSearch->addChild(clearBtn);

	// Quick Search (:243283-243441)
	auto qsLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Quick Search");
	qsLabel->setPosition({W / 2, H / 2 + 28.f + 69.5f});
	addChild(qsLabel);
	qsLabel->setScale(0.5f);

	auto qsBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	qsBg->setOpacity(255);
	qsBg->setContentSize({365.f, 115.f});
	addChild(qsBg, -1);
	qsBg->setPosition({W / 2, H / 2 + 28.f});
	qsBg->setColor({0, 46, 117});

	auto menuQS = GDMenu::create();
	addChild(menuQS);
	const Vec2 qsOrigin = OnlineUI::toMenu(menuQS, {W / 2, H / 2 + 28.f});
	struct Tile { const char* text; float scale; const char* icon; SearchType type; Vec2 off; };
	const Tile tiles[] = {
		{"Downloads", 0.43f, "GJ_sDownloadIcon_001.png", kGJSearchTypeDownloaded, {-119.f, 36.f}},
		{"Likes", 0.5f, "GJ_sLikeIcon_001.png", kGJSearchTypeLiked, {0.f, 36.f}},
		{"Sent", 0.5f, "GJ_sModIcon_001.png", kGJSearchTypeSent, {119.f, 36.f}},
		{"Trending", 0.5f, "GJ_sTrendingIcon_001.png", kGJSearchTypeTrending, {-119.f, 0.f}},
		{"Recent", 0.5f, "GJ_sRecentIcon_001.png", kGJSearchTypeRecent, {0.f, 0.f}},
		{"Magic", 0.5f, "GJ_sMagicIcon_001.png", kGJSearchTypeMagic, {119.f, 0.f}},
		{"Awarded", 0.5f, "GJ_sStarsIcon_001.png", kGJSearchTypeAwarded, {-119.f, -36.f}},
		{"Followed", 0.5f, "GJ_sFollowedIcon_001.png", kGJSearchTypeFollowed, {0.f, -36.f}},
		{"Friends", 0.5f, "GJ_sFriendsIcon_001.png", kGJSearchTypeFriends, {119.f, -36.f}},
	};
	for (const Tile& t : tiles)
	{
		auto spr = createSearchButton("GJ_longBtn04_001.png", t.text, t.scale, t.icon);
		if (t.type == kGJSearchTypeSent)   // :243336-243341 the Sent icon sits 0.5 higher
		{
			auto ic = spr->getChildren().back();
			ic->setPosition(ic->getPosition() + Vec2(0.f, 0.5f));
		}
		const SearchType type = t.type;
		auto item = OnlineUI::item(spr, [this, type](Node*) { onQuick(type); });
		item->setPosition(qsOrigin + t.off);
		menuQS->addChild(item);
	}

	// Filters (:243443-243519)
	auto filtersLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Filters");
	filtersLabel->setPosition({W / 2, H / 2 - 77.f + 37.f});
	addChild(filtersLabel);
	filtersLabel->setScale(0.5f);

	auto filtersBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	filtersBg->setOpacity(255);
	filtersBg->setContentSize({365.f, 50.f});
	addChild(filtersBg, -1);
	filtersBg->setPosition({W / 2, H / 2 - 77.f});
	filtersBg->setColor({0, 36, 91});

	auto menuDiff = GDMenu::create();
	addChild(menuDiff, 10);
	std::vector<Node*> diffItems;
	for (int i = 0; i < 8; i++)
	{
		auto spr = Sprite::createWithSpriteFrameName(i == 7 ? std::string("difficulty_auto_btn_001.png") : fmt::format("difficulty_{:02}_btn_001.png", i));
		spr->setColor(kOff);
		_diffSprites.push_back(spr);
		spr->setScale(0.8f);
		auto item = OnlineUI::item(spr, [this, i](Node*) { toggleDifficulty(i); });
		item->setTag(i);
		menuDiff->addChild(item);
		diffItems.push_back(item);
		if (i == 6) _demonSprite = spr;
	}
	OnlineUI::alignItemsHorisontally(diffItems, 18.f, OnlineUI::toMenu(menuDiff, {W / 2, H / 2 - 77.f}));
	for (auto n : diffItems) static_cast<MenuItemSpriteExtra*>(n)->setSizeMult(1.5f);

	_specialDemonBtn = OnlineUI::item("GJ_plus2Btn_001.png", [this](Node*) { onSpecialDemon(); });
	menuDiff->addChild(_specialDemonBtn);
	_specialDemonBtn->setPosition(OnlineUI::toMenu(menuDiff, {W / 2, H / 2 - 77.f}) + Vec2(202.5f, 0.f));

	// length / star row (:243520-243585)
	auto lenBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	lenBg->setOpacity(255);
	lenBg->setContentSize({365.f, 35.f});
	addChild(lenBg, -1);
	lenBg->setPosition({W / 2, H / 2 - 128.f});
	lenBg->setColor({0, 31, 79});

	auto menuLen = GDMenu::create();
	addChild(menuLen, 10);
	std::vector<Node*> lenItems;
	if (_mode == 0)
	{
		auto timeIcon = OnlineUI::item(Sprite::createWithSpriteFrameName("GJ_timeIcon_001.png"), nullptr);
		timeIcon->setEnabled(false);
		menuLen->addChild(timeIcon);
		lenItems.push_back(timeIcon);
		static const char* kLen[6] = {"Tiny", "Short", "Medium", "Long", "XL", "Plat."};   // lengthKeyToString
		for (int j = 0; j < 6; j++)
		{
			auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), kLen[j]);
			label->setColor(kOff);
			_lenLabels.push_back(label);
			label->setScale(0.42f);
			auto item = OnlineUI::item(label, [this, j](Node*) { toggleTime(j); });
			item->setTag(j);
			menuLen->addChild(item);
			lenItems.push_back(item);
		}
	}
	_starSprite = Sprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
	auto starItem = OnlineUI::item(_starSprite, [this](Node*) { toggleStar(); });
	menuLen->addChild(starItem);
	lenItems.push_back(starItem);
	OnlineUI::alignItemsHorisontally(lenItems, 12.f, OnlineUI::toMenu(menuLen, {W / 2, H / 2 - 128.f}));
	for (auto n : lenItems) static_cast<MenuItemSpriteExtra*>(n)->setSizeMult(1.3f);

	// back (:243586-243602)
	auto backBtn = OnlineUI::item("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.5f);
	auto menuBack = GDMenu::create();
	menuBack->addChild(backBtn);
	addChild(menuBack, 1);
	menuBack->setPosition({sL + 24.f, sT - 23.f});

	// restore the persisted filters (:243607-243648)
	for (int i = 0; i < 8; i++)
		toggleDifficultyNum(i, OnlineUI::getBoolForKey(fmt::format("Diff{}", i)));
	for (int i = 0; i < 6; i++)
		toggleTimeNum(i, OnlineUI::getBoolForKey(fmt::format("Len{}", i)));
	_starSprite->setColor(OnlineUI::getBoolForKey("star_filter") ? kOn : kOff);
	updateSpecialDemon();
	demonFilterSelectClosed(OnlineUI::getIntForKey("demon_filter"));

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE && !OnlineUI::isPopupOpen()) onBack();
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

	(void)sB;
	return true;
}

// getSearchObject (:241854-241956)
GJSearchObject* LevelSearchLayer::getSearchObject(SearchType type, std::string_view query)
{
	auto o = GJSearchObject::create(type, query);
	o->_difficulty = GJSearchObject::getDifficultyStr(checkDiff(0), checkDiff(1), checkDiff(2), checkDiff(3), checkDiff(4), checkDiff(5), checkDiff(6), checkDiff(7));
	o->_length = GJSearchObject::getLengthStr(checkTime(0), checkTime(1), checkTime(2), checkTime(3), checkTime(4), checkTime(5));
	o->_page = 0;
	o->_starFilter = OnlineUI::getBoolForKey("star_filter");
	o->_uncompletedFilter = OnlineUI::getBoolForKey("uncompleted_filter");
	o->_featuredFilter = OnlineUI::getBoolForKey("featured_filter");
	o->_songID = OnlineUI::getIntForKey("song_filter");
	o->_originalFilter = OnlineUI::getIntForKey("original_filter") != 0;
	o->_twoPlayerFilter = OnlineUI::getBoolForKey("twoP_filter");
	o->_customSongFilter = OnlineUI::getBoolForKey("customsong_filter");
	o->_songFilter = OnlineUI::getBoolForKey("enable_songFilter");
	o->_noStarFilter = OnlineUI::getBoolForKey("nostar_filter");
	o->_coinsFilter = OnlineUI::getBoolForKey("coin_filter");
	o->_epicFilter = OnlineUI::getBoolForKey("epic_filter");
	o->_mythicFilter = OnlineUI::getBoolForKey("mythic_filter");
	o->_legendaryFilter = OnlineUI::getBoolForKey("legendary_filter");
	o->_completedFilter = OnlineUI::getBoolForKey("completed_filter");
	o->_demonFilter = OnlineUI::getIntForKey("demon_filter");
	o->_searchMode = _mode;
	return o;
}

static void pushBrowser(GJSearchObject* search)
{
	Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
}

void LevelSearchLayer::onClose()
{
	_searchField->detach();
}

void LevelSearchLayer::onQuick(SearchType type)
{
	onClose();
	pushBrowser(getSearchObject(type, ""));
}

// onSearch (:242332-242367): the text as typed (type 0); an empty field runs Most Liked
void LevelSearchLayer::onSearch()
{
	onClose();
	const std::string text = _searchField->getString();
	if (text.empty())
	{
		onQuick(kGJSearchTypeLiked);
		return;
	}
	pushBrowser(getSearchObject(kGJSearchTypeSearch, text));
}

// onSearchUser (:242383-242415): type 14; an empty field does nothing
void LevelSearchLayer::onSearchUser()
{
	onClose();
	const std::string text = _searchField->getString();
	if (text.empty())
		return;
	pushBrowser(getSearchObject(kGJSearchTypeUsers, text));
}

void LevelSearchLayer::onClearFreeSearch()
{
	_searchField->setString("");
	updateSearchLabel();
}

void LevelSearchLayer::onBack()
{
	onClose();
	GameToolbox::popSceneWithTransition(0.5f);
}

// onSearchMode (:243748): the other mode's scene, cross-faded
void LevelSearchLayer::onSearchMode()
{
	onClose();
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelSearchLayer::scene(_mode == 0 ? 1 : 0)));
}

void LevelSearchLayer::onMoreOptions()
{
	onClose();
	MoreSearchLayer::create()->show();
}

void LevelSearchLayer::onSpecialDemon()
{
	onClose();
	DemonFilterSelectLayer::create(this)->show();
}

// confirmClearFilters (:240133-240149)
void LevelSearchLayer::confirmClearFilters()
{
	onClose();
	auto alert = AlertLayer::create("Clear Filters", "Do you want to <cr>reset</c> all search <cy>filters</c>?", "NO", "YES", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		clearFilters();
	});
	alert->show();
}

// clearFilters (:242546-242636): the search text stays
void LevelSearchLayer::clearFilters()
{
	if (OnlineUI::getBoolForKey("star_filter"))
		toggleStar();
	for (int i = 0; i < 8; i++) toggleDifficultyNum(i, false);
	for (int i = 0; i < 6; i++) toggleTimeNum(i, false);
	for (const char* k : {"uncompleted_filter", "completed_filter", "featured_filter", "twoP_filter", "enable_songFilter",
						  "customsong_filter", "nostar_filter", "coin_filter", "follow_filter", "friend_filter", "epic_filter",
						  "mythic_filter", "legendary_filter"})
		OnlineUI::setBoolForKey(false, k);
	for (const char* k : {"song_filter", "original_filter", "demon_filter"})
		OnlineUI::setIntForKey(0, k);
}

bool LevelSearchLayer::checkDiff(int index) const
{
	auto it = _state.find(fmt::format("D{}", index));
	return it != _state.end() && it->second;
}

bool LevelSearchLayer::checkTime(int index) const
{
	auto it = _state.find(fmt::format("T{}", index));
	return it != _state.end() && it->second;
}

// toggleDifficultyNum (:241567-241602)
void LevelSearchLayer::toggleDifficultyNum(int index, bool value)
{
	_state[fmt::format("D{}", index)] = value;
	_diffSprites[index]->setColor(value ? kOn : kOff);
	OnlineUI::setBoolForKey(value, fmt::format("Diff{}", index));
}

// toggleDifficulty (:241618-241735): N/A, Demon and Auto exclude everything else; a normal
// difficulty (or turning anything off) clears those three
void LevelSearchLayer::toggleDifficulty(int tag)
{
	onClose();
	const bool on = !checkDiff(tag);
	if (_mode == 1)
		for (int i = 0; i < 8; i++)
			if (i != tag) toggleDifficultyNum(i, false);
	_state[fmt::format("D{}", tag)] = on;
	_diffSprites[tag]->setColor(on ? kOn : kOff);
	if (on && tag == 0)
		for (int i = 1; i <= 7; i++) toggleDifficultyNum(i, false);
	else if (on && tag == 6)
	{
		for (int i = 0; i <= 5; i++) toggleDifficultyNum(i, false);
		toggleDifficultyNum(7, false);
	}
	else if (on && tag == 7)
		for (int i = 0; i <= 6; i++) toggleDifficultyNum(i, false);
	else
	{
		toggleDifficultyNum(0, false);
		toggleDifficultyNum(6, false);
		toggleDifficultyNum(7, false);
		if (on) _state[fmt::format("D{}", tag)] = true, _diffSprites[tag]->setColor(kOn);
	}
	OnlineUI::setBoolForKey(on, fmt::format("Diff{}", tag));
	updateSpecialDemon();
}

void LevelSearchLayer::updateSpecialDemon()
{
	const bool d6 = checkDiff(6);
	_specialDemonBtn->setEnabled(d6);
	_specialDemonBtn->setVisible(d6);
}

// toggleTime (:242431-242474): no exclusion
void LevelSearchLayer::toggleTime(int tag)
{
	onClose();
	const bool on = !checkTime(tag);
	_state[fmt::format("T{}", tag)] = on;
	_lenLabels[tag]->setColor(on ? kOn : kOff);
	OnlineUI::setBoolForKey(on, fmt::format("Len{}", tag));
}

void LevelSearchLayer::toggleTimeNum(int index, bool value)
{
	if (_mode == 1)
		return;
	_state[fmt::format("T{}", index)] = value;
	_lenLabels[index]->setColor(value ? kOn : kOff);
	OnlineUI::setBoolForKey(value, fmt::format("Len{}", index));
}

// toggleStar (:240195-240222)
void LevelSearchLayer::toggleStar()
{
	onClose();
	const bool on = !OnlineUI::getBoolForKey("star_filter");
	_starSprite->setColor(on ? kOn : kOff);
	OnlineUI::setBoolForKey(on, "star_filter");
}

void LevelSearchLayer::updateSearchLabel()
{
	// GDTextInput already shows the placeholder while empty (updateSearchLabel's two branches)
}

// demonFilterSelectClosed (:240060-240095): the demon button shows the picked tier's face
void LevelSearchLayer::demonFilterSelectClosed(int index)
{
	OnlineUI::setIntForKey(index, "demon_filter");
	if (!_demonSprite)
		return;
	const std::string frame = index != 0 ? fmt::format("difficulty_{:02}_btn2_001.png", index) : std::string("difficulty_06_btn_001.png");
	_demonSprite->setSpriteFrame(frame);
}
