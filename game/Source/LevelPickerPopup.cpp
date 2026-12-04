// LevelPickerPopup = GD 2.209 "Share Level" / "Share List" popup (init RVA 0xe7da0; frame 410 x 290). TODO(decomp): row cells
// (FUN_1400e9d00) not ported; no saved-lists source; empty text colour unread; list frame colour (191,114,62) borrowed from LevelLeaderboard.

#include "ThreadViewPopup.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "ButtonSprite.h"
#include "CommentCell.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJGameLevel.h"
#include "GJSearchObject.h"
#include "GameLevelManager.h"
#include "InfoAlertButton.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

using namespace ax;

namespace
{
	// FUN_1400c1f40 / init: width 410 (xmm3), height 290 (stack)
	constexpr float kW = 410.f;
	constexpr float kH = 290.f;
	constexpr float kHW = kW * 0.5f;
	constexpr float kHH = kH * 0.5f;
	// list frame: CustomListView 340 x 200 (init stores +0x2c0 = 340, +0x2c4 = 200 as floats 0x43aa0000 / 0x43480000)
	constexpr float kListW = 340.f;
	constexpr float kListH = 200.f;
	constexpr float kListTopOffset = 176.f;   // +0x2c8 = (cx, top - 76 - 100)
	constexpr int kRowsPerPage = 10;          // FUN_1400ea760: (page + 1) * 10
	constexpr float kRowH = 40.f;             // TODO(decomp): the real cell height (cell source +0x310) is not ported
	constexpr int kMaxId = 0x7fffffff;        // FUN_1400e8d40 / FUN_1400e8ac0: 1 .. 0x7fffffff

	const char* kInfoText =
		"Pick a level or type an <cy>ID</c>.\nYou can also type links directly: <cg>l_123</c> for a level, "
		"<cg>li_123</c> for a list.";
}

struct LevelPickerState : GameLevelManager::LevelManagerDelegate
{
	using S = LevelPickerState;
	std::weak_ptr<LevelPickerState> self;   // set by initLayer; lambdas lock it (never capture a reference)
	LevelPickerPopup* pop = nullptr;
	std::shared_ptr<bool> alive;
	LevelPickerPopup::Mode startMode = LevelPickerPopup::Mode::Level;
	LevelPickerPopup::PickFn onPick;

	Node* layer = nullptr;          // GD +0x248 (the popup's content layer)
	ax::Menu* menu = nullptr;       // GD +0x228
	Label* title = nullptr;         // GD +0x2e8
	Label* pageLabel = nullptr;     // GD +0x2e0
	Label* info = nullptr;          // GD +0x398
	Label* empty = nullptr;         // GD +0x2f8
	Node* listFrame = nullptr;      // GD +0x320
	LoadingCircle* loading = nullptr;   // GD +0x2b8
	Sprite* listSpr = nullptr;      // GD +0x338
	ButtonSprite* tabSpr = nullptr; // GD +0x3a8
	ButtonSprite* useIdSpr = nullptr;   // GD +0x3b8
	Node* tabItem = nullptr;        // GD +0x2b8-ish: the tab button item (for visibility)
	Node* updateItem = nullptr;     // GD +0x3a0
	Node* useIdItem = nullptr;      // GD +0x3b0
	Node* heart = nullptr;          // GD +0x330
	Node* arrowL = nullptr;         // GD +0x2d0
	Node* arrowR = nullptr;         // GD +0x2d8
	GDTextInput* input = nullptr;   // GD +0x390

	bool list = false;      // GD +0x329
	bool online = false;    // GD +0x328
	bool favOnly = false;   // GD +0x32a
	int page = 0;           // GD +0x2a8
	std::string search;     // GD +0x370 (lower-cased, FUN_1400e9990)
	std::string key;        // GD +0x348 (the current online search key)

	~LevelPickerState() override
	{
		auto* glm = GameLevelManager::getInstance();
		if (glm->_levelManagerDelegate == this)
			glm->_levelManagerDelegate = nullptr;
	}

	// the list frame of a fetch, filled by loadLevelsFinished
	void loadLevelsFinished(const GameLevelManager::StoredResult& result, const std::string& k) override;
	void loadLevelsFailed(const std::string& k) override;
};

namespace
{
	using S = LevelPickerState;

	// a menu callback that runs with the live state (no-op once the popup and its state are gone)
	template <typename F>
	auto withState(std::weak_ptr<S> w, F f)
	{
		return [w, f](auto*) {
			if (auto sp = w.lock(); sp && *sp->alive)
				f(*sp);
		};
	}

	std::string trimmed(const std::string& text)
	{
		size_t b = 0, e = text.size();
		while (b < e && text[b] == ' ') b++;
		while (e > b && text[e - 1] == ' ') e--;
		return text.substr(b, e - b);
	}

	// FUN_1400e8ac0 / FUN_1400e8d40: 1..10 digits and 1 <= value <= 0x7fffffff
	bool validId(const std::string& text, int& id)
	{
		const std::string t = trimmed(text);
		if (t.empty() || t.size() > 10)
			return false;
		for (char c : t)
			if (!std::isdigit(static_cast<unsigned char>(c)))
				return false;
		const long long v = std::atoll(t.c_str());
		if (v < 1 || v > kMaxId)
			return false;
		id = static_cast<int>(v);
		return true;
	}

	// FUN_1400e8ac0 (RVA 0xe8ac0): the Use ID button shows for a valid id ("Use ID %s", trimmed text)
	void updateUseId(S& s)
	{
		int id = 0;
		const std::string t = s.input ? trimmed(s.input->getString()) : std::string();
		const bool ok = validId(t, id);
		if (s.useIdItem)
			s.useIdItem->setVisible(ok);
		if (ok && s.useIdSpr)
			s.useIdSpr->setString("Use ID " + t);
	}

	void hideLoading(S& s)
	{
		if (s.loading)
			s.loading->fadeAndRemove();
		s.loading = nullptr;
	}

	// FUN_1400c28e0 (RVA 0xc28e0): the loading circle at the list centre (+0x2c8)
	void showLoading(S& s)
	{
		hideLoading(s);
		const Size win = Director::getInstance()->getCanvasSize();
		const float cx = win.width * 0.5f, cy = win.height * 0.5f;
		s.loading = LoadingCircle::create();
		s.layer->addChild(s.loading, 105);
		s.loading->setPosition({cx, cy + kHH - kListTopOffset});
	}

	// FUN_1400c2980 (RVA 0xc2980): the empty text, chatFont 0.6 at the list centre
	void setEmpty(S& s, const std::string& text)
	{
		if (s.empty)
			s.empty->removeFromParent();
		const Size win = Director::getInstance()->getCanvasSize();
		const float cx = win.width * 0.5f, cy = win.height * 0.5f;
		s.empty = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), text);
		s.empty->setScale(0.6f);
		s.empty->setPosition({cx, cy + kHH - kListTopOffset});
		// z 7 above the list frame (z 6): GD adds the label with no z (c2980), the frame with z 2 (e9b60);
		// TODO(decomp): verify the GD draw order against a real-GD capture
		s.layer->addChild(s.empty, 7);
	}

	void clearEmpty(S& s)
	{
		if (s.empty)
			s.empty->removeFromParent();
		s.empty = nullptr;
	}

	// FUN_1400c2a50 (RVA 0xc2a50): arrows (left: offset > 0, right: offset + count < total) and "%i to %i of %i"
	void setPageState(S& s, int total, int offset, int count)
	{
		if (s.arrowL)
			s.arrowL->setVisible(0 < offset);
		if (s.arrowR)
			s.arrowR->setVisible(offset + count < total);
		if (!s.pageLabel)
			return;
		if (total < 1 || count < 1)
			s.pageLabel->setString("");
		else
			s.pageLabel->setString(fmt::format("{} to {} of {}", offset + 1, offset + count, total));
	}

	// FUN_1400e9b60 (RVA 0xe9b60): the list frame (GJCommentListLayer over CustomListView 340 x 200), the rows are
	// the page's items
	void buildList(S& s, const std::vector<GJGameLevel*>& rows)
	{
		if (s.listFrame)
			s.listFrame->removeFromParent();
		s.listFrame = nullptr;

		ui::ListView* view = nullptr;
		if (!rows.empty())
		{
			view = ui::ListView::create();
			view->setDirection(ui::ScrollView::Direction::VERTICAL);
			view->setBounceEnabled(rows.size() * kRowH > kListH);
			view->setScrollBarEnabled(false);
			view->setClippingEnabled(true);
			view->setClippingType(ui::Layout::ClippingType::SCISSOR);
			view->setContentSize({kListW, kListH});
			for (GJGameLevel* level : rows)
			{
				auto cell = ui::Widget::create();
				cell->setContentSize({kListW, kRowH});
				auto cellMenu = GDMenu::create();
				cellMenu->setPosition(Vec2::zero);
				cell->addChild(cellMenu);
				auto name = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), level->_levelName);
				GameToolbox::limitLabelWidth(name, 250.f, 0.6f, 0.f);
				const int levelID = level->_levelID;
				auto item = OnlineUI::item(name, withState(s.self, [levelID](S& st) {
					// TODO(decomp): the row button's callback is not verified; picking a row hands the id to the
					// delegate like "Use ID" does
					if (!*st.alive || !st.onPick)
						return;
					st.onPick(st.pop, st.list ? LevelPickerPopup::Mode::List : LevelPickerPopup::Mode::Level, levelID);
					st.pop->close();
				}));
				cellMenu->addChild(item);
				item->setPosition({14.f + name->getContentSize().width * name->getScale() * 0.5f, kRowH * 0.5f});
				view->pushBackCustomItem(cell);
			}
		}
		const Size win = Director::getInstance()->getCanvasSize();
		const float cx = win.width * 0.5f, cy = win.height * 0.5f;
		s.listFrame = CommentCell::createListLayer(view, Color32(191, 114, 62, 255), kListW, kListH);
		s.layer->addChild(s.listFrame, 6);
		s.listFrame->setPosition({cx - kListW * 0.5f, cy + kHH - kListTopOffset - kListH * 0.5f});
	}

	// FUN_1400e9xxx matching (FUN_1400ea330): the name or the creator contains the search text
	bool matches(const GJGameLevel* l, const std::string& search)
	{
		auto lower = [](std::string v) {
			std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			return v;
		};
		return lower(l->_levelName).find(search) != std::string::npos ||
			   lower(l->_levelCreator).find(search) != std::string::npos;
	}

	// FUN_1400ea760 (RVA 0xea760): the saved rows (levels; lists have no data source yet)
	void rebuildSaved(S& s)
	{
		std::vector<GJGameLevel*> all;
		if (!s.list)
			all = GameLevelManager::getInstance()->getSavedLevels(false, 0);

		// FUN_1400ea330: favourites only in level mode, then the search text
		std::vector<GJGameLevel*> filtered;
		for (GJGameLevel* l : all)
		{
			if (s.favOnly && !s.list && !l->_favourite)
				continue;
			if (!s.search.empty() && !matches(l, s.search))
				continue;
			filtered.push_back(l);
		}

		const int total = static_cast<int>(filtered.size());
		if (total <= s.page * kRowsPerPage)
			s.page = 0;
		const int offset = s.page * kRowsPerPage;
		const int end = std::min(total, offset + kRowsPerPage);
		std::vector<GJGameLevel*> view;
		for (int i = offset; i < end; i++)
			view.push_back(filtered[i]);

		buildList(s, view);
		if (view.empty())
		{
			std::string text = "No saved levels";
			if (s.list)
				text = "No saved lists";
			else if (s.favOnly)
				text = s.search.empty() ? "No favorite levels" : "No saved levels";
			if (!all.empty() && (s.list || !s.favOnly || !s.search.empty()))
				text = "Nothing found";
			setEmpty(s, text);
		}
		else
		{
			clearEmpty(s);
		}
		setPageState(s, total, offset, static_cast<int>(view.size()));
	}

	// the tab (FUN_1400e9380 / FUN_1400e8ee0 / FUN_1400e8800): the tab button shows the other tab's name
	void showSavedTab(S& s)
	{
		s.online = false;
		if (s.tabSpr)
			s.tabSpr->setString("Online");
		if (s.info)
			s.info->setVisible(false);
		if (s.updateItem)
			s.updateItem->setVisible(false);
	}

	// FUN_1400c2780 (RVA 0xc2780) + FUN_1400e8f90 (RVA 0xe8f90): request a page; the fetch runs next frame
	void requestPage(S& s, int page);

	// FUN_1400e8fc0 (RVA 0xe8fc0): the page fetch
	void runFetch(S& s)
	{
		if (!s.online)
		{
			hideLoading(s);
			rebuildSaved(s);
			return;
		}
		auto* glm = GameLevelManager::getInstance();
		GJSearchObject* so = GJSearchObject::create(kGJSearchTypeUsersLevels, std::to_string(GameToolbox::accountID()));
		so->_searchMode = s.list ? 1 : 0;
		so->_page = s.page;
		s.key = so->getKey();
		if (auto* stored = glm->getStoredOnlineLevels(s.key))
		{
			GameLevelManager::StoredResult copy = *stored;
			s.loadLevelsFinished(copy, s.key);
			return;
		}
		glm->_levelManagerDelegate = &s;
		glm->getOnlineLevels(so);
	}

	void requestPage(S& s, int page)
	{
		s.page = page;
		if (s.arrowL)
			s.arrowL->setVisible(false);
		if (s.arrowR)
			s.arrowR->setVisible(false);
		clearEmpty(s);
		showLoading(s);
		s.pop->scheduleOnce([w = s.self](float) {
			if (auto sp = w.lock(); sp && *sp->alive)
				runFetch(*sp);
		}, 0.f, "lvlpick_fetch");
	}

	void setListVisuals(S& s)
	{
		if (s.title)
			s.title->setString(s.list ? "Share List" : "Share Level");
		if (s.info)
			s.info->setString(s.list ? "Showing your online lists" : "Showing your online levels");
		if (s.listSpr)
		{
			auto* frames = SpriteFrameCache::getInstance();
			auto* frame = frames->getSpriteFrameByName(s.list ? "GJ_viewLevelsBtn_001.png" : "GJ_viewListsBtn_001.png");
			if (frame)
				s.listSpr->setSpriteFrame(frame);
		}
		if (s.heart)
			s.heart->setVisible(!s.list);
	}
}

void LevelPickerState::loadLevelsFinished(const GameLevelManager::StoredResult& result, const std::string& k)
{
	if (k != key || !*alive)
		return;
	if (layer == nullptr || !online)
		return;
	hideLoading(*this);
	if (result.levels.empty())
	{
		setEmpty(*this, list ? "No online lists" : "No online levels");
	}
	else
	{
		clearEmpty(*this);
	}
	std::vector<GJGameLevel*> rows(result.levels.begin(), result.levels.end());
	buildList(*this, rows);
	setPageState(*this, result.page.total, result.page.offset, static_cast<int>(rows.size()));
}

void LevelPickerState::loadLevelsFailed(const std::string& k)
{
	if (k != key || !*alive)
		return;
	if (layer == nullptr || !online)
		return;
	hideLoading(*this);
	setEmpty(*this, list ? "No lists found" : "No levels found");
}

LevelPickerPopup* LevelPickerPopup::create(Mode mode, PickFn onPick)
{
	auto ret = new (std::nothrow) LevelPickerPopup();
	if (ret && ret->init() && ret->initLayer(mode, std::move(onPick)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void LevelPickerPopup::close()
{
	if (_alive)
		*_alive = false;
	if (_state)
	{
		auto* glm = GameLevelManager::getInstance();
		if (glm->_levelManagerDelegate == _state.get())
			glm->_levelManagerDelegate = nullptr;
	}
	PopupLayer::close();
}

// LevelPickerPopup init (FUN_1400e7da0, RVA 0xe7da0)
bool LevelPickerPopup::initLayer(Mode mode, PickFn onPick)
{
	_alive = std::make_shared<bool>(true);
	auto st = std::make_shared<LevelPickerState>();
	_state = st;
	S& s = *st;
	s.pop = this;
	s.alive = _alive;
	s.startMode = mode;
	s.onPick = std::move(onPick);
	s.layer = _mainLayer;
	s.self = st;

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float top = cy + kHH, bottom = cy - kHH;

	// FUN_1400c1d10 + FUN_1400c1f40: GJ_square01 410 x 290 (z -2), the menu (z 10)
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({kW, kH});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	s.menu = menu;

	// title (FUN_1400c1f40: goldFont 0.7 at top - 18; the text comes from the list state)
	s.title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Share Level");
	s.title->setScale(0.7f);
	s.title->setPosition({cx, top - 18.f});
	_mainLayer->addChild(s.title);

	// close (GJ_closeBtn_001 0.72, sizeMult 1.5 at left + 4, top - 8)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.72f);
		auto item = OnlineUI::item(spr, [this](Node*) { close(); });
		item->setSizeMult(1.5f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 4.f, top - 8.f}));
	}

	// page arrows (GJ_arrow_01_001 0.7, sizeMult 2; hidden until FUN_1400c2a50 shows them)
	for (int side = 0; side < 2; side++)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
		if (side == 1)
			spr->setFlippedX(true);
		spr->setScale(0.7f);
		auto arrow = OnlineUI::item(spr, withState(s.self, [side](S& s) {
			// FUN_1400c28c0 (page - 1) / FUN_1400c28d0 (page + 1), then FUN_1400c2780
			requestPage(s, s.page + (side ? 1 : -1));
		}));
		arrow->setSizeMult(2.f);
		menu->addChild(arrow);
		arrow->setPosition(OnlineUI::toMenu(menu, {cx + (side ? kHW + 24.f : -kHW - 24.f), cy}));
		arrow->setVisible(false);
		(side ? s.arrowR : s.arrowL) = arrow;
	}

	// page label (chatFont 0.48, anchor (1, 0.5), colour black, opacity 150 at right - 9, top - 13)
	s.pageLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
	s.pageLabel->setAnchorPoint({1.f, 0.5f});
	s.pageLabel->setScale(0.48f);
	s.pageLabel->setColor({0, 0, 0});
	s.pageLabel->setOpacity(150);
	s.pageLabel->setPosition({cx + kHW - 9.f, top - 13.f});
	_mainLayer->addChild(s.pageLabel);

	// the search row: square02b_small 200 x 24 (93, 52, 31) at (cx - 20, top - 48), the input at the same point
	{
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
		bg->setContentSize({200.f, 24.f});
		bg->setColor({93, 52, 31});
		_mainLayer->addChild(bg, 0);
		bg->setPosition({cx - 20.f, top - 48.f});

		s.input = OnlineUI::textField(188.f, 24.f, "Search saved", 24);
		_mainLayer->addChild(s.input, 5);
		s.input->setPosition({cx - 20.f, top - 48.f});
		s.input->setMaxLabelScale(0.6f);
		s.input->onTextChanged = withState(s.self, [](S& s) {
			// FUN_1400e9990: page 0, the Saved tab, the search text (lower-cased), Use ID, then the saved rows
			if (!*s.alive)
				return;
			s.page = 0;
			showSavedTab(s);
			s.search = trimmed(s.input->getString());
			std::transform(s.search.begin(), s.search.end(), s.search.begin(),
						   [](unsigned char c) { return (char)std::tolower(c); });
			updateUseId(s);
			hideLoading(s);
			rebuildSaved(s);
		});
	}

	// the tab button (ButtonSprite "Online", 44 wide, 0.4, bigFont, GJ_button_01, h 24) at (cx + 122, top - 48)
	{
		auto btn = ButtonSprite::create("Online", 44, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 24.f);
		s.tabSpr = btn;
		auto item = OnlineUI::item(btn, withState(s.self, [](S& s) {
			// FUN_1400e9380
			if (!*s.alive)
				return;
			if (s.online)
			{
				s.page = 0;
				showSavedTab(s);
				hideLoading(s);
				rebuildSaved(s);
				return;
			}
			if (s.input && !s.input->getString().empty())
				s.input->setString("");
			s.search.clear();
			s.online = true;
			s.tabSpr->setString("Saved");
			if (s.info)
				s.info->setVisible(true);
			if (s.updateItem)
				s.updateItem->setVisible(true);
			updateUseId(s);
			requestPage(s, 0);
		}));
		item->setSizeMult(1.2f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + 122.f, top - 48.f}));
		s.tabItem = item;
	}

	// info line (chatFont 0.35, opacity 140, top - 70), hidden until the online tab
	s.info = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Showing your online levels");
	s.info->setScale(0.35f);
	s.info->setOpacity(140);
	s.info->setPosition({cx, top - 70.f});
	s.info->setVisible(false);
	_mainLayer->addChild(s.info, 5);

	// update (GJ_updateBtn_001 0.54, sizeMult 1.2 at right - 175 = cx + 175, top - 48), hidden
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
		spr->setScale(0.54f);
		auto item = OnlineUI::item(spr, withState(s.self, [](S& s) {
			// FUN_1400e95b0: online only: reset the key's timer and fetch the current page again
			if (!*s.alive || !s.online)
				return;
			GameLevelManager::getInstance()->resetTimerForKey(s.key);
			requestPage(s, s.page);
		}));
		item->setSizeMult(1.2f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + 175.f, top - 48.f}));
		item->setVisible(false);
		s.updateItem = item;
	}

	// "Use ID" (ButtonSprite 110 wide, 0.4, h 24) at (cx, bottom + 20), hidden until the search text is an id
	{
		auto btn = ButtonSprite::create("Use ID", 110, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 24.f);
		s.useIdSpr = btn;
		auto item = OnlineUI::item(btn, withState(s.self, [](S& s) {
			// FUN_1400e8d40: 1..0x7fffffff -> delegate(id, list), then close
			if (!*s.alive || !s.input)
				return;
			int id = 0;
			if (!validId(s.input->getString(), id) || !s.onPick)
				return;
			s.onPick(s.pop, s.list ? LevelPickerPopup::Mode::List : LevelPickerPopup::Mode::Level, id);
			s.pop->close();
		}));
		item->setSizeMult(1.2f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx, bottom + 20.f}));
		item->setVisible(false);
		s.useIdItem = item;
	}

	// InfoAlertButton "Share" (0.6) at (right - 17, bottom + 16)
	{
		auto info = InfoAlertButton::create("Share", kInfoText, 0.6f);
		menu->addChild(info);
		info->setPosition(OnlineUI::toMenu(menu, {cx + kHW - 17.f, bottom + 16.f}));
	}

	// levels / lists toggle (GJ_viewListsBtn_001 0.6, sizeMult 1.2 at left + 145 -> cx - 145, top - 48)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_viewListsBtn_001.png");
		spr->setScale(0.6f);
		s.listSpr = spr;
		auto item = OnlineUI::item(spr, withState(s.self, [](S& s) {
			// FUN_1400e8800
			if (!*s.alive)
				return;
			s.list = !s.list;
			setListVisuals(s);
			s.page = 0;
			showSavedTab(s);
			updateUseId(s);
			hideLoading(s);
			rebuildSaved(s);
		}));
		item->setSizeMult(1.2f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - 145.f, top - 48.f}));
	}

	// favourites heart (gj_heartOn / gj_heartOff 0.72; sizeMult 1.2), toggled off at creation, at (left + 18, bottom + 18)
	{
		auto on = Sprite::createWithSpriteFrameName("gj_heartOn_001.png");
		auto off = Sprite::createWithSpriteFrameName("gj_heartOff_001.png");
		on->setScale(0.72f);
		off->setScale(0.72f);
		auto heart = MenuItemToggler::create(on, off, withState(s.self, [](S& s) {
			// FUN_1400e8ee0: the favourites filter; the toggler already flipped itself
			if (!*s.alive)
				return;
			s.favOnly = !s.favOnly;
			s.page = 0;
			showSavedTab(s);
			hideLoading(s);
			rebuildSaved(s);
		}));
		heart->setSizeMult(1.2f);
		heart->toggle(false);
		menu->addChild(heart);
		heart->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 18.f, bottom + 18.f}));
		s.heart = heart;
	}

	// start state: list mode when opened as a list (title / info / sprite / heart), Saved tab
	if (mode == Mode::List)
	{
		s.list = true;
		setListVisuals(s);
	}
	s.tabSpr->setString("Online");
	updateUseId(s);

	// FUN_1400c2780(this, 0): the first page (Saved rows)
	requestPage(s, 0);
	return true;
}

// Smoke: thv_lvlpick[:list] opens the level picker on the thread view's share action.
#include "SmokeRegistry.h"

OD_SMOKE_UI(thv_lvlpick)
{
	LevelPickerPopup::create(arg == "list" ? LevelPickerPopup::Mode::List : LevelPickerPopup::Mode::Level,
							 [](LevelPickerPopup* p, LevelPickerPopup::Mode, int64_t) { p->close(); })
		->show();
}
