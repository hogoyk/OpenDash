#include "DeathTrackerPopup.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "DeathHistogram.h"
#include "DeathTracker.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetIDPopup.h"
#include "TextAlertPopup.h"
#include "GameToolbox/getTextureString.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>
#include <sstream>

#include <fmt/format.h>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using DeathData = GJGameLevel::DeathData;

namespace
{
// the popup's remembered state across opens (GD file statics DAT_01648500.., DAT_0165f068..)
int s_view = 2;               // DAT_01648500
bool s_attemptLine = true;    // DAT_01648504
bool s_global = true;         // DAT_01648505
int s_normalPct = -1;         // DAT_01648508
bool s_summary = false;       // DAT_0165f068
int s_scope = 0;              // DAT_0165f06c
bool s_rate = false;          // DAT_0165f070
int s_globalLevel = 0;        // DAT_0165f074
bool s_globalStack = false;   // DAT_0165f078
int s_restoreLevel = 0;       // DAT_0165f07c

// the panel buttons (PTR_s_dtrack_graph_001_png_014fb430: 3 groups x 4) and the view each first-group button picks
// (DAT_012a2830)
const char* kPanelSprites[3][4] = {{"dtrack_graph_001.png", "dtrack_pillar_001.png", "dtrack_list_001.png", "dtrack_prog_001.png"},
								   {"dtrack_full_001.png", "dtrack_sp_001.png", "dtrack_fullsp_001.png", nullptr},
								   {"dtrack_raw_001.png", "dtrack_rate_001.png", nullptr, nullptr}};
const int kPanelCounts[3] = {4, 3, 2};
const int kPanelView[4] = {2, 0, 1, 3};

const Color32 kWhite(255, 255, 255);

Label* bm(const std::string& text, const char* font)
{
	return Label::createWithBMFont(GameToolbox::getTextureString(font), text);
}

ui::Scale9Sprite* scale9(const char* file, float inset)
{
	return ui::Scale9Sprite::create(GameToolbox::getTextureString(file), Rect(0.f, 0.f, inset, inset));
}

// (fcvtas) round to nearest, ties away
int rnd(float v) { return (int)std::round(v); }

std::vector<int> expand(const std::string& s)
{
	std::vector<int> v;
	DeathTracker::expandOrder(s, v);
	return v;
}

// FUN_00da9510: green (25,235,45) -> yellow (255,205,0) -> red (255,25,15) over 0..1
Color32 rampColor(float t)
{
	float r0, rd, g0, gd, b0, bd;
	if (t < 0.f)
	{
		t = 0.f;
		r0 = 25.f; rd = 230.f; g0 = 235.f; gd = -30.f; b0 = 45.f; bd = -45.f;
	}
	else if (t <= 1.f && t < 0.5f)
	{
		r0 = 25.f; rd = 230.f; g0 = 235.f; gd = -30.f; b0 = 45.f; bd = -45.f;
		t = t + t;
		return Color32((uint8_t)(unsigned)(r0 + rd * t), (uint8_t)(unsigned)(g0 + gd * t), (uint8_t)(unsigned)(b0 + bd * t));
	}
	else
	{
		if (t > 1.f) t = 1.f;
		r0 = 255.f; rd = 0.f; g0 = 205.f; gd = -180.f; b0 = 0.f; bd = 15.f;
	}
	if (0.5f <= t) t = t - 0.5f;
	t = t + t;
	return Color32((uint8_t)(unsigned)(r0 + rd * t), (uint8_t)(unsigned)(g0 + gd * t), (uint8_t)(unsigned)(b0 + bd * t));
}

// FUN_00da967c: a label anchored (1, 0.5)
void rightLabel(Node* parent, float x, float y, float scale, const std::string& text, Color32 color, const char* font)
{
	auto* l = bm(text, font);
	l->setAnchorPoint(Vec2(1.f, 0.5f));
	l->setScale(scale);
	l->setColor(color);
	l->setPosition(x, y);
	parent->addChild(l);
}

// FUN_00da9c5c: a row's stripe
void rowStripe(Node* parent, float w, float y)
{
	auto* s = scale9("square02b_small.png", 40.f);
	s->setContentSize(Size((w - 12.f) * 1.2f, 18.f));
	s->setScale(0.833333f);
	s->setColor(Color32(0x42, 0x24, 0x16));
	s->setPosition(w * 0.5f, y);
	parent->addChild(s);
}

// FUN_00da97c0
void setFrame(Sprite* s, const char* frame)
{
	if (!s) return;
	if (auto* f = SpriteFrameCache::getInstance()->getSpriteFrameByName(frame)) s->setSpriteFrame(f);
}

// FUN_00daa638: the session start as "%m/%d/%y" (none for 0)
std::string dateString(int t)
{
	if (t < 1) return "";
	time_t tt = (time_t)t;
	char buf[24] = {};
	if (tm* tp = localtime(&tt)) strftime(buf, sizeof(buf), "%m/%d/%y", tp);
	return buf;
}

// FUN_00daeff4: "0s" / "Ns" / "Nm Ns" / "Nh Nm"
std::string timeString(int s)
{
	if (s < 1) return "0s";
	const int h = s / 3600, m = (s % 3600) / 60;
	if (h != 0) return fmt::format("{}h {}m", h, m);
	if (m == 0) return fmt::format("{}s", s % 60);
	return fmt::format("{}m {}s", m, s % 60);
}

// FUN_00daf7fc: getline split
std::vector<std::string> split(const std::string& s, char sep)
{
	std::vector<std::string> out;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, sep)) out.push_back(item);
	return out;
}
}

DeathTrackerPopup* DeathTrackerPopup::create(GJGameLevel* level)
{
	auto* p = new DeathTrackerPopup();
	if (p->init(level))
	{
		p->autorelease();
		return p;
	}
	delete p;
	return nullptr;
}

// DeathTrackerPopup::init (0xcb3e78)
bool DeathTrackerPopup::init(GJGameLevel* level)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);   // initWithColor (0, 0, 0, 150)
	_level = level;
	parseGlobal();
	_view = s_view;
	_summary = s_summary;
	_scope = s_scope;
	_rate = s_rate;
	_globalStack = s_globalStack;
	_attemptLine = s_attemptLine;
	std::vector<int> order;
	if (level) order = expand(level->_deathData.sessionOrder);

	// the starting mode: global when the level has server data and fewer than 3 deaths this session (or as left on the same
	// level); editor levels (type 2) have no global button
	bool noGlobalButton = false;
	bool newBest = false;
	auto finishLocal = [&]() {
		const int normal = level->getNormalPercent();
		newBest = s_restoreLevel == level->_levelID && normal > s_normalPct;
	};
	// (no server data: local; data and fewer than 3 deaths this session: global; the same level as last time: as left)
	const bool sameLevel = level && s_globalLevel == level->_levelID;
	if (!_hasGlobal) _global = false;
	else
	{
		_global = (int)order.size() < 3;
		if (sameLevel) _global = s_global;
	}
	if (!level)
	{
		_savedView = _view;
		if (_global) _view = 0;
	}
	else if (level->_levelType == 2)
	{
		noGlobalButton = true;
		_global = false;
		_savedView = _view;
		finishLocal();
	}
	else
	{
		_savedView = _view;
		if (_global) _view = 0;
		finishLocal();
	}
	_newBest = newBest;
	_firstOpen = true;

	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 c(win.width * 0.5f, win.height * 0.5f);
	auto* bg = scale9("GJ_square01.png", 80.f);
	bg->setContentSize(Size(380.f, 280.f));
	bg->setPosition(c);
	_mainLayer->addChild(bg, -2);

	auto* title = bm(level ? level->_levelName : std::string("Death Tracker"), "bigFont.fnt");
	title->setScale(0.6f);
	if (title->getContentSize().width * 0.6f > 310.f) title->setScale(std::max(0.3f, 310.f / title->getContentSize().width));   // limitLabelWidth(310, 0.6, 0.3)
	title->setPosition(c.x, (c.y + 140.f) - 18.f);
	_mainLayer->addChild(title);

	auto* menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	auto* closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.76f);
	auto* closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition((c.x - 190.f) + 4.f, (c.y + 140.f) - 8.f);

	const float rowY = (c.y + 140.f) - 42.f;
	_sessionLabel = bm("", "goldFont.fnt");
	_sessionLabel->setScale(0.5f);
	_sessionLabel->setPosition(c.x, rowY);
	_mainLayer->addChild(_sessionLabel);
	_globalStatRow = Node::create();
	_globalStatRow->setPosition(c.x, rowY);
	_mainLayer->addChild(_globalStatRow);

	auto arrow = [&](const char* frame, bool flip, float x, std::function<void()> fn) {
		auto* s = Sprite::createWithSpriteFrameName(frame);
		s->setScale(0.45f);
		s->setFlippedX(flip);
		auto* item = MenuItemSpriteExtra::create(s, [fn](Node*) { fn(); });
		item->setSizeMult(1.5f);
		menu->addChild(item);
		item->setPosition(x, rowY);
		return item;
	};
	auto* prev = arrow("GJ_arrow_01_001.png", false, c.x - 106.f, [this] { onPrevSession(); });
	auto* next = arrow("GJ_arrow_01_001.png", true, c.x + 106.f, [this] { onNextSession(); });
	auto* first = arrow("GJ_arrow_03_001.png", false, c.x - 136.f, [this] { onJumpSummary(); });
	auto* last = arrow("GJ_arrow_03_001.png", true, c.x + 136.f, [this] { onJumpCurrent(); });
	auto* searchSpr = Sprite::createWithSpriteFrameName("dtrackBtn_search_001.png");
	searchSpr->setScale(0.8f);
	_searchBtn = MenuItemSpriteExtra::create(searchSpr, [this](Node*) { onJumpSession(); });
	_searchBtn->setSizeMult(1.5f);
	menu->addChild(_searchBtn);
	_searchBtn->setPosition(c.x + 168.f, rowY);
	_navItems = {prev, next, first, last, _searchBtn};
	if (!noGlobalButton)
	{
		_globalBtnSprite = Sprite::createWithSpriteFrameName(_global ? "dtrackBtn_local_001.png" : "dtrackBtn_global_001.png");
		_globalBtnSprite->setScale(0.8f);
		auto* gb = MenuItemSpriteExtra::create(_globalBtnSprite, [this](Node*) { onToggleGlobal(); });
		gb->setSizeMult(1.5f);
		menu->addChild(gb);
		gb->setPosition(c.x - 168.f, rowY);
	}

	_statRow = Node::create();
	_statRow->setPosition(c.x, (c.y + 140.f) - 62.f);
	_mainLayer->addChild(_statRow);

	const float listTop = (c.y + 140.f) - 74.f;
	const float listBottom = (c.y - 140.f) + 58.f;
	_listW = 350.f;
	_listH = listTop - listBottom;
	_listCenter = Vec2(c.x, (listTop + listBottom) * 0.5f);
	auto* listBg = scale9("GJ_square06.png", 80.f);
	listBg->setColor(Color32(0x68, 0x3a, 0x23));
	listBg->setContentSize(Size(_listW, _listH));
	listBg->setPosition(_listCenter);
	_mainLayer->addChild(listBg, -1);
	auto* listFrame = scale9("GJ_square07.png", 80.f);
	listFrame->setContentSize(Size(_listW, _listH));
	listFrame->setPosition(_listCenter);
	listFrame->setColor(Color32(0xff, 0xaa, 0x55));
	listFrame->setOpacity(100);
	_mainLayer->addChild(listFrame, 6);
	const Vec2 listOrigin(_listCenter.x - _listW * 0.5f, _listCenter.y - _listH * 0.5f);
	_list = ScrollableContentLayer::create(Size(_listW, _listH));
	_list->setPosition(listOrigin);
	_list->setThumbOpacity(0);
	_mainLayer->addChild(_list, 1);
	_listHeader = Node::create();
	_listHeader->setPosition(listOrigin.x, listTop - 11.f);
	_listHeader->setVisible(_view == 1);
	_mainLayer->addChild(_listHeader, 5);
	_hist = DeathHistogram::create(Size(_listW, _listH));
	_hist->setPosition(listOrigin);
	_mainLayer->addChild(_hist, 1);
	static const char* kViewNames[4] = {"Death Distribution", "Death List", "Death History", "Progression"};
	_viewTitle = bm(kViewNames[std::clamp(_view, 0, 3)], "goldFont.fnt");
	_viewTitle->setScale(0.4f);
	_viewTitle->setPosition(c.x, listTop - 11.f);
	_viewTitleBg = scale9("square02b_small.png", 40.f);
	_viewTitleBg->setContentSize(Size(_viewTitle->getContentSize().width * _viewTitle->getScale() + 22.f, 18.f));
	_viewTitleBg->setColor(Color32(0x2d, 0x18, 0x0e));
	_viewTitleBg->setPosition(c.x, listTop - 11.f);
	_mainLayer->addChild(_viewTitleBg, 5);
	_mainLayer->addChild(_viewTitle, 5);
	_viewTitleBg->setVisible(_view != 1);
	_viewTitle->setVisible(_view != 1);
	_prog = DeathHistogram::create(Size(_listW, _listH));
	_prog->setPosition(listOrigin);
	_mainLayer->addChild(_prog, 1);

	// the three button groups along the bottom (graph / pillar / list / progression, full / sp / both, raw / rate)
	float x = (c.x - 190.f) + 10.f;
	const float avail = ((c.x + 190.f) - 38.f) - x;
	const float panelY = (c.y - 140.f) + 30.f;
	for (int g = 0; g < 3; g++)
	{
		const int n = kPanelCounts[g];
		const float w = 32.f * (float)n + 10.f;
		auto* pbg = scale9("GJ_square06.png", 80.f);
		pbg->setContentSize(Size(w * 1.5f, 60.f));
		pbg->setScale(0.666667f);
		pbg->setColor(Color32(0x68, 0x3a, 0x23));
		pbg->setOpacity(128);
		pbg->setPosition(x + w * 0.5f, panelY);
		_mainLayer->addChild(pbg);
		_panelBg[g] = pbg;
		for (int i = 0; i < n; i++)
		{
			auto* s = Sprite::createWithSpriteFrameName(kPanelSprites[g][i]);
			s->setScale(30.f / s->getContentSize().height);
			const int tag = g * 10 + i;
			auto* item = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onPanelButton(tag); });
			item->setTag(tag);
			menu->addChild(item);
			item->setPosition(x + 5.f + 32.f * (float)i + 16.f, panelY);
			_panelSprites[g].push_back(s);
		}
		x = x + w + (avail - (32.f * 3.f + 10.f + 32.f * 4.f + 10.f + 0.f + 74.f)) * 0.5f;
	}
	auto* optSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
	optSpr->setScale(0.65f);
	auto* opt = MenuItemSpriteExtra::create(optSpr, [this](Node*) { onOptions(); });
	menu->addChild(opt);
	opt->setPosition((c.x + 190.f) - 20.f, panelY);
	auto* info = InfoAlertButton::create(
		"Death Tracker",
		"Deaths are grouped into <cy>sessions</c>.\nA new session starts after 30+ minutes away.\n<cy>Rate</c> shows how deadly a spot "
		"is.\n<cl>Of the runs that reached it, the percent that died there.</c>\nThe <cg>100</c> column counts completions.\n<cy>Startpos</c> "
		"runs are tracked separately from full runs.\nPractice attempts and runs using cheats are not tracked.",
		1.f);
	menu->addChild(info);
	info->setPosition((c.x + 190.f) - 8.f, (c.y + 140.f) - 8.f);

	parseSessions();
	setView(_view);
	refreshView();

	// the progression graph: every session's best, start time and number, oldest first
	std::vector<int> bests, starts, numbers;
	for (int i = (int)_sessions.size() - 1; i >= 0; i--)
	{
		bests.push_back(_sessions[i].best);
		starts.push_back(_sessions[i].start);
		numbers.push_back((int)_sessions.size() - i);
	}
	_prog->setProgression(bests, starts, numbers);

	// touches go to the visible panel (ccTouchBegan/Moved/Ended/Cancelled)
	auto* touch = PointerEventListener::create();
	touch->onPointerDown = [this](PointerEvent* e) { touchBegan(e->getLocation()); return true; };
	touch->onPointerMove = [this](PointerEvent* e) { touchMoved(e->getLocation()); };
	touch->onPointerUp = [this](PointerEvent* e) { touchEnded(e->getLocation(), false); };
	touch->onPointerCancel = [this](PointerEvent* e) { touchEnded(e->getLocation(), true); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);
	auto* keys = KeyboardEventListener::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		using K = KeyboardEvent::KeyCode;
		const K k = e->getKeyCode();
		if (k == K::KEY_LEFT_ARROW) onPrevSession();
		else if (k == K::KEY_RIGHT_ARROW) onNextSession();
		else if (k == K::KEY_ESCAPE) onClose();   // (KEY_BACK is KEY_ESCAPE in axmol)
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);
	return true;
}

int DeathTrackerPopup::virtualRowCount() { return (int)_rows.size(); }
float DeathTrackerPopup::virtualRowHeight(int row) { return _rows[row].height; }

// DeathTrackerPopup::onOptions (0xca9798)
void DeathTrackerPopup::onOptions()
{
	if (auto* p = DeathTrackerOptionsPopup::create(_level, this)) p->show();
}

// ccTouchBegan (0xca9888): the distribution / attempt line, the list or the progression takes the touch inside its rect
bool DeathTrackerPopup::touchBegan(const Vec2& p)
{
	_touchTarget = 0;
	auto inside = [&](Node* n, Size s) {
		const Vec2 o = n->convertToWorldSpace(Vec2::zero);
		return Rect(o.x, o.y, s.width, s.height).containsPoint(p);
	};
	if (_view == 0 || (_view == 2 && _attemptLine))
	{
		if (_hist && inside(_hist, Size(_listW, _listH)))
		{
			_touchTarget = 1;
			_hist->handleTouchBegan(p);
		}
	}
	else if (_view == 1 || _view == 2)
	{
		if (_list && inside(_list, Size(_listW, _listH)))
		{
			_touchTarget = 2;
			_list->feedTouchBegan(p);
		}
	}
	else if (_prog && inside(_prog, Size(_listW, _listH)))
	{
		_touchTarget = 3;
		_prog->handleTouchBegan(p);
	}
	return true;
}

void DeathTrackerPopup::touchMoved(const Vec2& p)
{
	if (_view == 0 || (_view == 2 && _attemptLine)) { if (_hist) _hist->handleTouchMoved(p); }
	else if (_view == 1 || _view == 2) { if (_list) _list->feedTouchMoved(p); }
	else if (_prog) _prog->handleTouchMoved(p);
}

void DeathTrackerPopup::touchEnded(const Vec2& p, bool cancelled)
{
	if (_view == 0 || (_view == 2 && _attemptLine)) { if (_hist) _hist->handleTouchEnded(p); }
	else if (_view == 1 || _view == 2)
	{
		if (_list)
		{
			if (cancelled) _list->feedTouchCancelled(p);
			else _list->feedTouchEnded(p);
		}
	}
	else if (_prog) _prog->handleTouchEnded(p);
	_touchTarget = 0;
}

// DeathTrackerPopup::addRow (0xcaa1ac): a chatFont line at x 12
void DeathTrackerPopup::addRow(Node* parent, const std::string& text, float y, float scale, Color32 color)
{
	auto* l = bm(text, "chatFont.fnt");
	l->setAnchorPoint(Vec2(0.f, 0.5f));
	l->setScale(scale);
	l->setColor(color);
	l->setPosition(12.f, y);
	parent->addChild(l);
}

// DeathTrackerPopup::updatePanel (0xcaa2bc): which panel buttons are selected / usable in the current view and mode
void DeathTrackerPopup::updatePanel()
{
	const Color32 selected(255, 255, 255), unselected(110, 110, 110), disabled(100, 100, 100);
	int sel[3] = {0, _scope, _rate ? 1 : 0};
	bool en[3] = {true, true, false};
	const int v = _view;
	if (v == 2) sel[0] = 0;
	else if (v == 0) sel[0] = 1;
	else if (v == 1) sel[0] = 2;
	else if (v == 3) sel[0] = 3;
	en[1] = v != 3;
	if (_scope == 0 && v == 0) en[2] = true;
	else if (v == 2)
	{
		en[2] = true;
		if (!_attemptLine) sel[2] = 1;
		else
		{
			sel[2] = 0;
			en[1] = false;
		}
	}
	if (!_global)
	{
		en[0] = true;
		if (!_panelSprites[0].empty()) setFrame(_panelSprites[0][0], "dtrack_graph_001.png");
	}
	else
	{
		en[0] = true;
		sel[0] = _globalStack ? 1 : 0;
		en[1] = false;
		en[2] = false;
		if (!_panelSprites[0].empty()) setFrame(_panelSprites[0][0], "dtrack_pillar2_001.png");
	}
	if (_panelSprites[2].size() >= 2) setFrame(_panelSprites[2][1], v == 2 ? "dtrack_list_001.png" : "dtrack_rate_001.png");
	if (_globalBtnSprite) setFrame(_globalBtnSprite, _global ? "dtrackBtn_local_001.png" : "dtrackBtn_global_001.png");
	for (int g = 0; g < 3; g++)
	{
		if (_panelBg[g]) _panelBg[g]->setOpacity(en[g] ? 0x80 : 0x55);
		for (size_t i = 0; i < _panelSprites[g].size(); i++)
		{
			Sprite* s = _panelSprites[g][i];
			bool on;
			if (!en[g] || (g == 0 && _global && i > 1))
			{
				on = false;
				s->setColor(disabled);
				s->setOpacity(70);
			}
			else
			{
				on = true;
				s->setColor(sel[g] == (int)i ? selected : unselected);
				s->setOpacity(255);
			}
			if (auto* item = dynamic_cast<MenuItem*>(s->getParent())) item->setEnabled(on);
		}
	}
}

// DeathTrackerPopup::onJumpSession (0xcaa774): "Go To Session" (SetIDPopup 1..n)
void DeathTrackerPopup::onJumpSession()
{
	const int n = (int)_sessions.size();
	if (n < 1) return;
	const int value = _summary ? n : n - _session;
	if (auto* p = SetIDPopup::create(value, 1, n, "Go To Session", "OK", false, 0, 0.f, [this](int v) { setIDPopupClosed(v); }))
		p->show();
}

// DeathTrackerPopup::setIDPopupClosed (0xcb3b8c)
void DeathTrackerPopup::setIDPopupClosed(int value)
{
	const int n = (int)_sessions.size();
	if (n < 1) return;
	const int clamped = std::min(value, n);
	int v = 1;
	if (clamped > 1) v = value < n ? value : n;
	_summary = false;
	_session = n - v;
	refreshView();
}

// DeathTrackerPopup::mountVirtualRow (0xcaa900): one history row
void DeathTrackerPopup::mountVirtualRow(int row, Node* parent, Menu*)
{
	const HistRow& r = _rows[row];
	const float w = _listW;
	const float y = r.height - 8.f;
	const float cx = w * 0.5f;
	const Color32 dim(160, 140, 120);
	switch (r.type)
	{
	case 0:
	{
		auto* l = bm(r.text, "goldFont.fnt");
		l->setAnchorPoint(Vec2(0.f, 0.5f));
		l->setScale(0.35f);
		l->setPosition(10.f, y);
		parent->addChild(l);
		break;
	}
	case 1:
	{
		auto* l = bm(r.text, "goldFont.fnt");
		l->setAnchorPoint(Vec2(0.f, 0.5f));
		l->setScale(0.32f);
		l->setColor(dim);
		l->setPosition((float)r.a, y);
		parent->addChild(l);
		break;
	}
	case 2:
	{
		if ((r.d & 1) == 0) rowStripe(parent, w, y);
		rightLabel(parent, 34.f, y, 0.45f, fmt::format("{}", r.a), dim, "chatFont.fnt");
		auto* pct = bm(fmt::format("{}%", r.b), "bigFont.fnt");
		pct->setScale(0.3f);
		pct->setColor(rampColor(1.f - (float)r.b / 100.f));
		pct->setPosition(cx, y);
		parent->addChild(pct);
		if (r.c > 0)
		{
			if (r.c == 2) rightLabel(parent, w - 14.f, y, 0.3f, "New Best!", Color32(255, 255, 255), "goldFont.fnt");
			else rightLabel(parent, w - 14.f, y, 0.3f, "Session Best", Color32(180, 160, 130), "goldFont.fnt");
		}
		break;
	}
	case 3:
	{
		if ((r.d & 1) == 0) rowStripe(parent, w, y);
		rightLabel(parent, 34.f, y, 0.45f, fmt::format("{}", r.a), dim, "chatFont.fnt");
		rightLabel(parent, cx - 12.f, y, 0.3f, fmt::format("{}%", r.b), dim, "bigFont.fnt");
		auto* arrowSpr = Sprite::createWithSpriteFrameName("edit_rightBtn_001.png");
		arrowSpr->setScaleX(0.3f);
		arrowSpr->setScaleY(0.21f);
		arrowSpr->setColor(Color32(255, 200, 120));
		arrowSpr->setOpacity(120);
		arrowSpr->setPosition(cx, y);
		parent->addChild(arrowSpr);
		auto* to = bm(fmt::format("{}%", r.c), "bigFont.fnt");
		to->setScale(0.3f);
		to->setAnchorPoint(Vec2(0.f, 0.5f));
		to->setColor(rampColor(1.f - (float)r.c / 100.f));
		to->setPosition(cx + 12.f, y);
		parent->addChild(to);
		break;
	}
	case 4:
		addRow(parent, r.text, y, 0.6f, Color32(150, 150, 150));
		break;
	default:
		break;
	}
}

// DeathTrackerPopup::parseGlobal (0xcab5a4): the server's survival data - the part after '|': 101 per-percent counts, the
// player total and the completions
void DeathTrackerPopup::parseGlobal()
{
	_globalCounts.assign(101, 0);
	_globalTotal = _globalComplete = 0;
	_hasGlobal = false;
	if (!_level) return;
	const std::string blob = GameLevelManager::getInstance()->getDeathDisplayData(_level->_levelID);
	const size_t bar = blob.find('|');
	if (blob.empty() || bar == std::string::npos) return;
	std::vector<int> v = expand(blob.substr(bar + 1));
	if (v.size() < 103) return;
	std::copy(v.begin(), v.begin() + 101, _globalCounts.begin());
	_globalTotal = v[101];
	_globalComplete = v[102];
	_hasGlobal = _globalTotal > 0;
}

// DeathTrackerPopup::countsForScope (0xcab828): deaths per percent (index 100 = completions) of the selected session or of
// all time, for full runs (scope 0 / 2) and start-pos runs (1 / 2)
void DeathTrackerPopup::countsForScope(std::vector<int>& out)
{
	out.assign(101, 0);
	if (!_level) return;
	const bool full = (_scope & ~2) == 0;
	const bool noSp = (unsigned)(_scope - 1) > 1u;
	const DeathData& d = _level->_deathData;
	if (!_summary)
	{
		if (_session < 0 || _session >= (int)_sessions.size()) return;
		const Session& s = _sessions[_session];
		if (full)
			for (int p : expand(s.order))
				if ((unsigned)p < 101u) out[p]++;
		if (noSp) return;
		const std::vector<int> runs = expand(s.runs);
		for (size_t i = 0; i + 2 <= runs.size(); i += 2)
			if ((unsigned)runs[i + 1] < 100u) out[runs[i + 1]]++;
		return;
	}
	if (full)
	{
		const std::vector<int> b = expand(d.buckets);
		for (size_t i = 0; i + 2 <= b.size(); i += 2)
			if ((unsigned)b[i] < 100u) out[b[i]] += b[i + 1];
		out[100] += d.k145;
	}
	if (noSp) return;
	const std::vector<int> r = expand(d.runs);
	for (size_t i = 0; i + 3 <= r.size(); i += 3)
		if ((unsigned)r[i + 1] < 100u) out[r[i + 1]] += r[i + 2];
}

// DeathTrackerPopup::buildStatRow (0xcabe68): icon / gold label / big value / suffix segments, centred, 16 apart, shrunk to
// 350 wide
void DeathTrackerPopup::buildStatRow(const std::vector<StatSeg>& segs, Node* node)
{
	if (!node) return;
	node->removeAllChildren();
	node->setScale(1.f);
	const float valueScale = 0.4f;
	std::vector<Sprite*> icons;
	std::vector<Label*> labels, values, suffixes;
	float total = 0.f;
	for (size_t k = 0; k < segs.size(); k++)
	{
		const StatSeg& s = segs[k];
		Sprite* icon = nullptr;
		if (s.icon)
		{
			icon = Sprite::createWithSpriteFrameName(s.icon);
			if (icon)
			{
				const std::string_view name = s.icon;
				icon->setScale(name == "GJ_attemptsIcon_001.png" ? 0.72f : (name == "GJ_flagIcon_001.png" ? 0.66f : 0.6f));
				icon->setAnchorPoint(Vec2(0.f, 0.5f));
			}
		}
		icons.push_back(icon);
		auto* label = bm(s.label, "goldFont.fnt");
		label->setScale(0.5f);
		label->setAnchorPoint(Vec2(0.f, 0.5f));
		labels.push_back(label);
		auto* value = bm(s.value, "bigFont.fnt");
		value->setScale(valueScale);
		value->setAnchorPoint(Vec2(0.f, 0.5f));
		value->setColor(s.color);
		values.push_back(value);
		Label* suffix = nullptr;
		if (!s.suffix.empty())
		{
			suffix = bm(s.suffix, "goldFont.fnt");
			suffix->setScale(0.5f);
			suffix->setAnchorPoint(Vec2(0.f, 0.5f));
		}
		suffixes.push_back(suffix);
		if (k != 0) total += 16.f;
		if (icon) total += icon->getContentSize().width * icon->getScale() + 4.f;
		total += label->getContentSize().width * 0.5f + 5.f + valueScale * value->getContentSize().width;
		if (suffix) total += suffix->getContentSize().width * 0.5f + 5.f;
	}
	float x = -total * 0.5f;
	for (size_t k = 0; k < segs.size(); k++)
	{
		if (icons[k])
		{
			icons[k]->setPosition(x, -1.5f);
			node->addChild(icons[k]);
			x += icons[k]->getContentSize().width * icons[k]->getScale() + 4.f;
		}
		labels[k]->setPosition(x, 0.f);
		node->addChild(labels[k]);
		x += labels[k]->getContentSize().width * 0.5f + 5.f;
		values[k]->setPosition(x, -0.5f);
		node->addChild(values[k]);
		x += valueScale * values[k]->getContentSize().width;
		if (suffixes[k])
		{
			suffixes[k]->setPosition(x + 5.f, 0.f);
			node->addChild(suffixes[k]);
			x += 5.f + suffixes[k]->getContentSize().width * 0.5f;
		}
		x += 16.f;
	}
	if (350.f < total) node->setScale(350.f / total);
}

// DeathTrackerPopup::refreshGlobal (0xcac72c): the world survival curve and "you beat N% of players"
void DeathTrackerPopup::refreshGlobal()
{
	if (_sessionLabel) _sessionLabel->setString("");
	if (_viewTitle)
	{
		_viewTitle->setString("World Survival");
		if (_viewTitleBg) _viewTitleBg->setContentSize(Size(_viewTitle->getContentSize().width * _viewTitle->getScale() + 22.f, 18.f));
	}
	std::vector<int> surv(101, 0);
	std::vector<StatSeg> top, bottom;
	int best;
	if (!_hasGlobal)
	{
		top.push_back({nullptr, "Global:", "No data yet", "", kWhite});
		best = -1;
	}
	else
	{
		const float total = (float)_globalTotal;
		for (int i = 0; i < 101; i++) surv[i] = rnd(((float)_globalCounts[i] * 100.f) / total);
		const int completion = rnd(((float)_globalComplete * 100.f) / total);
		int idx;
		if (!_level)
		{
			idx = 1;
			best = 0;
		}
		else if (_level->_deathData.k145 < 1)
		{
			best = _level->getNormalPercent();
			idx = best < 99 ? best + 1 : 100;
		}
		else
		{
			idx = 100;
			best = 100;
		}
		long beatenBy = (long)_globalTotal - (long)_globalCounts[idx];
		if (beatenBy < 0) beatenBy = 0;
		const int beat = rnd(((float)beatenBy * 100.f) / total);
		top.push_back({nullptr, "Global: You beat", fmt::format("{}%", beat), "of players", rampColor(1.f - (float)beat / 100.f)});
		bottom.push_back({"GJ_flagIcon_001.png", "Completion:", fmt::format("{}%", completion), "", kWhite});
		bottom.push_back({"GJ_trophyIcon_001.png", "Best:", fmt::format("{}%", best), "", kWhite});
	}
	buildStatRow(top, _globalStatRow);
	buildStatRow(bottom, _statRow);
	if (_hist) _hist->setSurvival(surv, !_globalStack, _resetScroll, best);
	_resetScroll = false;
	updatePanel();
}

// DeathTrackerPopup::buildHistory (0xcae078): the history rows (virtual): a header per session (in all-time), each full-run
// death with its percent ("New Best!" / "Session Best"), then the start-pos runs
void DeathTrackerPopup::buildHistory()
{
	_rows.clear();
	const int scope = _scope;
	const int n = (int)_sessions.size();
	int best = 0;
	int i = n - 1;
	if (!_summary)
		for (int k = n - 1; k > _session; k--) best = std::max(best, _sessions[k].best);
	auto push = [&](int type, int a, int b, int c, int d, const std::string& text) {
		HistRow r;
		r.type = type;
		r.height = 16.f;
		r.a = a;
		r.b = b;
		r.c = c;
		r.d = d;
		r.text = text;
		_rows.push_back(r);
	};
	bool any = false;
	int stripe = 0;
	for (; i >= 0; i--)
	{
		if (!_summary && i != _session) continue;
		const Session& s = _sessions[i];
		const std::vector<int> order = expand(s.order);
		const std::vector<int> runs = expand(s.runs);
		const bool full = (scope & ~2) == 0 && !order.empty();
		const bool sp = (unsigned)(scope - 1) < 2u && runs.size() >= 2;
		if (!full && !sp) continue;
		if (_summary)
		{
			const std::string date = dateString(s.start);
			push(0, 0, 0, 0, 0, fmt::format("Session {}{}{}", n - i, date.empty() ? "" : "  -  ", date));
		}
		if (full)
		{
			if (scope == 2) push(1, _summary ? 20 : 10, 0, 0, 0, "Full Runs");
			int sessionMax = 0;
			for (size_t j = 0; j < order.size(); j++)
			{
				const int p = std::clamp(order[j], 0, 100);
				int mark = 0;
				if (sessionMax < p)
				{
					sessionMax = p;
					mark = p <= best ? 1 : 2;
				}
				push(2, (int)j + 1, p, mark, stripe++, "");
			}
			best = std::max(best, sessionMax);
		}
		if (sp)
		{
			if (scope == 2) push(1, _summary ? 20 : 10, 0, 0, 0, "Startpos Runs");
			int k = 0;
			for (size_t j = 0; j + 2 <= runs.size(); j += 2)
				push(3, ++k, std::clamp(runs[j], 0, 100), std::clamp(runs[j + 1], 0, 100), stripe++, "");
		}
		_rows.back().height += 6.f;
		any = true;
	}
	if (!any) push(4, 0, 0, 0, 0, "No attempts recorded.");
	_list->setVirtualRows(this, 64.f, 26.f, 8.f);
}

// DeathTrackerPopup::dtScrollKey (0xcaecb8): "dtdist_<level id>"
std::string DeathTrackerPopup::dtScrollKey() const
{
	return "dtdist_" + std::to_string(_level ? _level->_levelID : 0);
}

// DeathTrackerPopup::onClose (0xcaee44): the view / mode / scope are remembered for the next open
void DeathTrackerPopup::onClose()
{
	s_global = _global;
	s_view = _global ? _savedView : _view;
	s_summary = _summary;
	s_scope = _scope;
	s_rate = _rate;
	s_attemptLine = _attemptLine;
	s_globalStack = _globalStack;
	if (!_level)
	{
		s_restoreLevel = 0;
		s_globalLevel = 0;
		s_normalPct = -1;
	}
	else
	{
		s_globalLevel = _level->_levelID;
		s_normalPct = _level->getNormalPercent();
		s_restoreLevel = _level->_levelID;
	}
	if (_hist && !_global && (_view != 2 || !_attemptLine)) _hist->persistScroll(dtScrollKey());
	close();
}

// DeathTrackerPopup::buildAttemptLine (0xcaf384): every death of the session (or of all sessions, oldest first) with the
// running best
void DeathTrackerPopup::buildAttemptLine()
{
	std::vector<int> deaths;
	if (!_summary)
	{
		if (_session >= 0 && _session < (int)_sessions.size()) deaths = expand(_sessions[_session].order);
	}
	else
		for (int i = (int)_sessions.size() - 1; i >= 0; i--)
		{
			const std::vector<int> v = expand(_sessions[i].order);
			deaths.insert(deaths.end(), v.begin(), v.end());
		}
	std::vector<int> maxes(deaths.size(), 0);
	int m = 0;
	for (size_t i = 0; i < deaths.size(); i++)
	{
		m = std::max(m, deaths[i]);
		maxes[i] = m;
	}
	Color32 color;
	int prevBest = 0;
	if (!_summary)
	{
		color = Color32(255, 205, 0);
		for (int k = (int)_sessions.size() - 1; k > _session; k--) prevBest = std::max(prevBest, _sessions[k].best);
	}
	else
		color = Color32(25, 235, 45);
	if (_hist) _hist->setAttemptLine(deaths, maxes, color, prevBest, Color32(25, 235, 45), _resetScroll);
}

// DeathTrackerPopup::parseSessions (0xcafbb0): the open session (when it has deaths) and the logged ones, newest first
void DeathTrackerPopup::parseSessions()
{
	_sessions.clear();
	if (!_level) return;
	DeathData& d = _level->_deathData;
	if (!d.sessionOrder.empty() || !d.sessionRuns.empty())
	{
		Session s;
		s.start = d.sessionStart;
		s.order = d.sessionOrder;
		s.runs = d.sessionRuns;
		s.playtime = d.sessionPlaytime;
		for (int p : expand(s.order)) s.best = std::max(s.best, p);
		_sessions.push_back(s);
	}
	DeathTracker::ensureSessionLog(_level);
	for (const std::string& entry : split(d.sessionLog, '|'))
	{
		const std::vector<std::string> f = split(entry, ':');
		if (f.size() < 5) continue;
		Session s;
		s.start = std::atoi(f[0].c_str());
		s.order = f[1];
		s.runs = f[2];
		s.playtime = std::atoi(f[3].c_str());
		s.best = std::atoi(f[4].c_str());
		_sessions.push_back(s);
	}
}

// DeathTrackerPopup::buildList (0xcb03e4; the unanalysed-project decompile): the per-percent table - %, deaths, reached and
// rate for full runs; deaths and rate for start-pos runs (grouped by start %); full / sp / total for both
void DeathTrackerPopup::buildList()
{
	_list->setVirtualRows(nullptr, 64.f, 0.f, 0.f);
	Node* content = _list->ensureOwnedContentNode();
	content->removeAllChildren();
	const Color32 pctColor(255, 200, 120), reachedColor(200, 200, 200);
	if (_listHeader)
	{
		_listHeader->removeAllChildren();
		auto* hb = scale9("square02b_small.png", 40.f);
		hb->setContentSize(Size(_listW - 4.f, 18.f));
		hb->setColor(Color32(0x2d, 0x18, 0x0e));
		hb->setPosition(_listW * 0.5f, 0.f);
		_listHeader->addChild(hb, -1);
		rightLabel(_listHeader, 60.f, 0.f, 0.4f, "%", kWhite, "goldFont.fnt");
		if (_scope == 0)
		{
			rightLabel(_listHeader, 160.f, 0.f, 0.4f, "Deaths", kWhite, "goldFont.fnt");
			rightLabel(_listHeader, 250.f, 0.f, 0.4f, "Reached", kWhite, "goldFont.fnt");
			rightLabel(_listHeader, 330.f, 0.f, 0.4f, "Rate", kWhite, "goldFont.fnt");
		}
		else if (_scope == 1)
		{
			rightLabel(_listHeader, 160.f, 0.f, 0.4f, "Deaths", kWhite, "goldFont.fnt");
			rightLabel(_listHeader, 250.f, 0.f, 0.4f, "Rate", kWhite, "goldFont.fnt");
		}
		else
		{
			rightLabel(_listHeader, 160.f, 0.f, 0.4f, "Full", kWhite, "goldFont.fnt");
			rightLabel(_listHeader, 250.f, 0.f, 0.4f, "SP", kWhite, "goldFont.fnt");
			rightLabel(_listHeader, 330.f, 0.f, 0.4f, "Total", kWhite, "goldFont.fnt");
		}
	}
	// full-run deaths per percent (index 100 = completions) and the start-pos runs: start % -> (death % -> count)
	std::vector<int> deaths(101, 0);
	std::map<int, std::map<int, int>> runs;
	if (_level)
	{
		if (!_summary)
		{
			if (_session >= 0 && _session < (int)_sessions.size())
			{
				const Session& s = _sessions[_session];
				for (int p : expand(s.order))
					if ((unsigned)p < 101u) deaths[p]++;
				const std::vector<int> r = expand(s.runs);
				for (size_t i = 0; i + 2 <= r.size(); i += 2)
					if ((unsigned)r[i + 1] < 100u) runs[r[i]][r[i + 1]]++;
			}
		}
		else
		{
			const DeathData& d = _level->_deathData;
			const std::vector<int> b = expand(d.buckets);
			for (size_t i = 0; i + 2 <= b.size(); i += 2)
				if ((unsigned)b[i] < 100u) deaths[b[i]] += b[i + 1];
			deaths[100] += d.k145;
			const std::vector<int> r = expand(d.runs);
			for (size_t i = 0; i + 3 <= r.size(); i += 3)
				if ((unsigned)r[i + 1] <= 99u) runs[r[i]][r[i + 1]] += r[i + 2];
		}
	}
	// reached[p] = the runs that got to p (the deaths at p and beyond, completions included)
	std::vector<long> reached(100, 0);
	{
		long acc = deaths[100];
		for (int p = 99; p >= 0; p--)
		{
			acc += deaths[p];
			reached[p] = acc;
		}
	}
	float y = -34.f;
	bool any = false;
	if (_scope == 0)
	{
		int stripe = 0;
		for (int p = 0; p < 100; p++)
		{
			if (deaths[p] <= 0) continue;
			if ((stripe & 1) == 0) rowStripe(content, _listW, y);
			const int rate = rnd(((float)deaths[p] * 100.f) / (float)reached[p]);
			rightLabel(content, 60.f, y, 0.3f, fmt::format("{}%", p), pctColor, "bigFont.fnt");
			rightLabel(content, 160.f, y, 0.3f, fmt::format("{}", deaths[p]), kWhite, "bigFont.fnt");
			rightLabel(content, 250.f, y, 0.3f, fmt::format("{}", reached[p]), reachedColor, "bigFont.fnt");
			rightLabel(content, 330.f, y, 0.3f, fmt::format("{}%", rate), rampColor((float)rate / 100.f), "bigFont.fnt");
			any = true;
			y -= 16.f;
			stripe++;
		}
	}
	else if (_scope != 1)
	{
		std::vector<int> sp(100, 0);
		for (auto& [from, tos] : runs)
			for (auto& [to, count] : tos) sp[to] += count;
		int stripe = 0;
		for (int p = 0; p < 100; p++)
		{
			const int total = deaths[p] + sp[p];
			if (total <= 0) continue;
			if ((stripe & 1) == 0) rowStripe(content, _listW, y);
			rightLabel(content, 60.f, y, 0.3f, fmt::format("{}%", p), pctColor, "bigFont.fnt");
			rightLabel(content, 160.f, y, 0.3f, fmt::format("{}", deaths[p]), kWhite, "bigFont.fnt");
			rightLabel(content, 250.f, y, 0.3f, fmt::format("{}", sp[p]), Color32(140, 200, 255), "bigFont.fnt");
			rightLabel(content, 330.f, y, 0.3f, fmt::format("{}", total), kWhite, "bigFont.fnt");
			y -= 16.f;
			any = true;
			stripe++;
		}
	}
	else
	{
		bool stripe = false;
		for (auto& [from, tos] : runs)
		{
			int count = 0;
			for (auto& [to, c] : tos) count += c;
			auto* h = bm(fmt::format("From {}%  ({} runs)", from, count), "goldFont.fnt");
			h->setAnchorPoint(Vec2(0.f, 0.5f));
			h->setScale(0.32f);
			h->setPosition(10.f, y);
			content->addChild(h);
			y -= 16.f;
			if (tos.empty())
			{
				y -= 5.f;
				continue;
			}
			// reached[to] within this start: the runs that got to `to` (died there or later)
			std::map<int, long> reach;
			long acc = 0;
			for (auto it = tos.rbegin(); it != tos.rend(); ++it)
			{
				acc += it->second;
				reach[it->first] = acc;
			}
			for (auto& [to, c] : tos)
			{
				stripe = !stripe;
				if (stripe) rowStripe(content, _listW, y);
				const int rate = rnd(((float)c * 100.f) / (float)reach[to]);
				rightLabel(content, 60.f, y, 0.3f, fmt::format("{}%", to), pctColor, "bigFont.fnt");
				rightLabel(content, 160.f, y, 0.3f, fmt::format("{}", c), kWhite, "bigFont.fnt");
				rightLabel(content, 250.f, y, 0.3f, fmt::format("{}%", rate), rampColor((float)rate / 100.f), "bigFont.fnt");
				y -= 16.f;
			}
			y -= 5.f;
			any = true;
		}
	}
	if (!any)
	{
		addRow(content, "No deaths in this view.", y, 0.6f, Color32(150, 150, 150));
		y -= 16.f;
	}
	_list->setContentHeight(8.f - y);
}

// DeathTrackerPopup::refreshView (0xcb1b28): the stats row and the selected view for the session / all-time and the scope
void DeathTrackerPopup::refreshView()
{
	for (MenuItem* item : _navItems)
	{
		item->setVisible(!_global);
		item->setEnabled(!_global);
	}
	if (_searchBtn && _sessions.empty())
	{
		_searchBtn->setVisible(false);
		_searchBtn->setEnabled(false);
	}
	if (_global)
	{
		refreshGlobal();
		return;
	}
	if (_sessions.empty())
	{
		_summary = true;
		if (_session < 0) _session = 0;
	}
	else
	{
		if (_session < 0) _session = 0;
		if ((int)_sessions.size() <= _session) _session = (int)_sessions.size() - 1;
	}

	std::vector<int> counts;
	countsForScope(counts);
	bool isRate = false;
	if (_rate && _scope == 0)
	{
		// rates: the deaths at p over the runs that reached p
		std::vector<int> rates(101, 0);
		long total = counts.size() > 100 ? counts[100] : 0;
		for (int p = 99; p >= 0; p--)
		{
			total += counts[p];
			if (counts[p] > 0) rates[p] = rnd(((float)counts[p] * 100.f) / (float)total);
		}
		counts = rates;
		isRate = true;
	}

	std::vector<StatSeg> segs;
	std::string title;
	int best = 0;
	if (!_summary)
	{
		int attempts = 0;
		const bool valid = _session >= 0 && _session < (int)_sessions.size();
		if (valid)
		{
			const Session& s = _sessions[_session];
			const int full = (int)expand(s.order).size();
			const int sp = (int)expand(s.runs).size() / 2;
			attempts = _scope == 0 ? full : (_scope == 1 ? sp : full + sp);
			best = s.best;
			const std::string date = dateString(s.start);
			const int n = (int)_sessions.size();
			title = fmt::format("Session {} / {}{}{}", n - _session, n, date.empty() ? "" : "  -  ", date);
			segs.push_back({"GJ_attemptsIcon_001.png", "Attempts:", fmt::format("{}", attempts), "", kWhite});
			segs.push_back({"GJ_trophyIcon_001.png", "Best:", fmt::format("{}%", best), "", kWhite});
			segs.push_back({"GJ_timeIcon_001.png", "PlayTime:", timeString(s.playtime), "", kWhite});
		}
	}
	else
	{
		int attempts = 0, playtime = 0, completions = 0;
		if (_level)
		{
			const DeathData& d = _level->_deathData;
			int full = 0, sp = 0;
			const std::vector<int> b = expand(d.buckets);
			for (size_t i = 1; i < b.size(); i += 2) full += b[i];
			full += d.k145;
			const std::vector<int> r = expand(d.runs);
			for (size_t i = 2; i < r.size(); i += 3) sp += r[i];
			attempts = _scope == 0 ? full : (_scope == 1 ? sp : full + sp);
			playtime = d.totalPlaytime;
			completions = d.k145;
			best = _level->getNormalPercent();
		}
		title = "Summary (All-Time)";
		segs.push_back({"GJ_attemptsIcon_001.png", "Attempts:", fmt::format("{}", attempts), "", kWhite});
		segs.push_back({"GJ_trophyIcon_001.png", "Best:", fmt::format("{}%", best), "", kWhite});
		segs.push_back({"GJ_timeIcon_001.png", "PlayTime:", timeString(playtime), "", kWhite});
		segs.push_back({"GJ_flagIcon_001.png", "Completed:", fmt::format("{}", completions), "", kWhite});
	}
	if (_sessionLabel)
	{
		_sessionLabel->setString(title);
		_sessionLabel->setScale(0.5f);
		if (_sessionLabel->getContentSize().width * 0.5f > 185.f)
			_sessionLabel->setScale(std::max(0.25f, 185.f / _sessionLabel->getContentSize().width));   // limitLabelWidth(185, 0.5, 0.25)
	}
	if (_globalStatRow) _globalStatRow->removeAllChildren();
	buildStatRow(segs, _statRow);

	if (_view == 2)
	{
		if (!_attemptLine)
		{
			if (_hist) _hist->setData(counts, best, isRate, _resetScroll, false);
			buildHistory();
		}
		else
			buildAttemptLine();
	}
	else
	{
		if (_hist)
		{
			_hist->setData(counts, best, isRate, _resetScroll, _view == 0 ? _newBest : false);
			if (_view == 0 && _firstOpen && !_newBest && !_resetScroll) _hist->restoreScroll(dtScrollKey());
		}
		buildList();
	}
	_resetScroll = false;
	if (_view == 0)
	{
		_newBest = false;
		_firstOpen = false;
	}
	updatePanel();
}

// onPrevSession (0xcb3a78) / onNextSession (0xcb3ad4): older / newer; past either end is the all-time summary
void DeathTrackerPopup::onPrevSession()
{
	if (_summary)
	{
		if (!_sessions.empty())
		{
			_summary = false;
			_session = 0;
		}
	}
	else if ((int)_sessions.size() - 1 <= _session)
		_summary = true;
	else
		_session++;
	refreshView();
}

void DeathTrackerPopup::onNextSession()
{
	if (_summary)
	{
		if (!_sessions.empty())
		{
			_summary = false;
			_session = (int)_sessions.size() - 1;
		}
	}
	else if (0 < _session)
		_session--;
	else
		_summary = true;
	refreshView();
}

void DeathTrackerPopup::onJumpCurrent()
{
	if (_sessions.empty()) return;
	_summary = false;
	_session = 0;
	refreshView();
}

void DeathTrackerPopup::onJumpSummary()
{
	if (_summary) return;
	_summary = true;
	refreshView();
}

// DeathTrackerPopup::setView (0xcb3bec)
void DeathTrackerPopup::setView(int view)
{
	_view = view;
	const bool attempt = view == 2 && _attemptLine;
	if (_hist) _hist->setVisible(attempt || view == 0);
	if (_list) _list->setVisible(view == 1 || (view == 2 && !_attemptLine));
	if (_listHeader) _listHeader->setVisible(view == 1);
	if (_prog) _prog->setVisible(view == 3);
	if (_viewTitleBg) _viewTitleBg->setVisible(view != 1);
	if (_viewTitle)
	{
		_viewTitle->setVisible(view != 1);
		static const char* kNames[4] = {"Death Distribution", "Death List", "Death History", "Progression"};
		_viewTitle->setString(attempt ? "Attempt Progress" : kNames[std::clamp(view, 0, 3)]);
		if (_viewTitleBg)
		{
			if (view == 2 && !_attemptLine) _viewTitleBg->setContentSize(Size(_listW - 4.f, 18.f));
			else _viewTitleBg->setContentSize(Size(_viewTitle->getContentSize().width * _viewTitle->getScale() + 22.f, 18.f));
		}
	}
	if (view == 1) buildList();
	else if (view == 2)
	{
		if (_attemptLine) buildAttemptLine();
		else buildHistory();
	}
	updatePanel();
}

// DeathTrackerPopup::onToggleGlobal (0xcb5a14)
void DeathTrackerPopup::onToggleGlobal()
{
	int view;
	if (!_global)
	{
		if (_hist && (_view != 2 || !_attemptLine)) _hist->persistScroll(dtScrollKey());
		_global = true;
		_savedView = (_hist && _view == 2 && _attemptLine) ? 2 : _view;
		view = 0;
	}
	else
	{
		_global = false;
		view = _savedView;
		_firstOpen = true;
	}
	_view = view;
	setView(view);
	refreshView();
}

// DeathTrackerPopup::onPanelButton (0xcb5b28): tag = group * 10 + index
void DeathTrackerPopup::onPanelButton(int tag)
{
	const int group = tag / 10, idx = tag % 10;
	if (!_global)
	{
		if (group == 0)
		{
			setView(kPanelView[idx]);
			refreshView();
			return;
		}
		if (group == 1)
		{
			if (_view != 3 && (_view != 2 || !_attemptLine))
			{
				_scope = idx;
				if (idx != 0) _rate = false;
				_resetScroll = true;
				refreshView();
			}
			return;
		}
		if (_view == 0)
		{
			_rate = idx == 1;
			_resetScroll = true;
			refreshView();
			return;
		}
		if (idx < 2 && _view == 2 && _attemptLine != (idx == 0))
		{
			_attemptLine = idx == 0;
			setView(2);
		}
		return;
	}
	if (idx < 2 && group == 0 && _globalStack != (idx == 1))
	{
		_globalStack = idx == 1;
		refreshView();
	}
}

// ---- DeathTrackerOptionsPopup ----

DeathTrackerOptionsPopup* DeathTrackerOptionsPopup::create(GJGameLevel* level, DeathTrackerPopup* tracker)
{
	auto* p = new DeathTrackerOptionsPopup();
	if (p->init(level, tracker))
	{
		p->autorelease();
		return p;
	}
	delete p;
	return nullptr;
}

// DeathTrackerOptionsPopup::init (0xca8cac): SetupTriggerPopup::init(320, 150)
bool DeathTrackerOptionsPopup::init(GJGameLevel* level, DeathTrackerPopup* tracker)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);
	_level = level;
	_tracker = tracker;
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f;
	const float top = win.height * 0.5f + 75.f;
	auto* bg = scale9("GJ_square01.png", 80.f);
	bg->setContentSize(Size(320.f, 150.f));
	bg->setPosition(cx, win.height * 0.5f);
	_mainLayer->addChild(bg, -2);
	auto* menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	auto* title = bm("Death Tracker", "bigFont.fnt");
	title->setScale(0.5f);
	title->setPosition(cx, top - 14.f);
	_mainLayer->addChild(title);
	auto* closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto* closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { this->close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition((cx - 160.f) + 8.f, top - 12.f);
	const float y = top - 56.f, x = cx - 120.f;
	auto* off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	auto* on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto* toggle = MenuItemToggler::create(off, on, [](MenuItemToggler*) { GameManager::getInstance()->toggleGameVariable("0199"); });
	toggle->setScale(0.7f);
	toggle->toggle(!GameManager::getInstance()->getGameVariable("0199"));
	menu->addChild(toggle);
	toggle->setPosition(x, y);
	auto* label = bm("Auto-Scroll To Cluster", "bigFont.fnt");
	label->setAnchorPoint(Vec2(0.f, 0.5f));
	label->setScale(0.5f);
	label->setPosition(x + 18.f, y);
	_mainLayer->addChild(label, 1);
	auto* clearSpr = ButtonSprite::create("Clear Data", 100, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
	auto* clear = MenuItemSpriteExtra::create(clearSpr, [this](Node*) { onClearData(); });
	clear->setSizeMult(1.1f);
	menu->addChild(clear);
	clear->setPosition(cx, (win.height * 0.5f - 75.f) + 26.f);
	return true;
}

// onClearData (0xca8b90) / FLAlert_Clicked (0xca9370): every copy of the level loses its tracker data; both popups close
void DeathTrackerOptionsPopup::onClearData()
{
	if (!_level) return;
	auto* alert = AlertLayer::create("Clear Data",
									 "Clear your death stats for this level? <cb>Death markers</c> are not affected. This cannot be undone.",
									 "Cancel", "Clear", 320.f, nullptr, nullptr);
	if (!alert) return;
	// (a button callback replaces the alert's own close: FLAlertLayer removes itself after FLAlert_Clicked)
	alert->setBtn2Callback([this, alert](Node*) {
		GameLevelManager::getInstance()->clearDeathDataInstances(_level, false);
		if (auto* scene = Director::getInstance()->getRunningScene())
			scene->addChild(TextAlertPopup::create("Death data cleared", 0.5f, 0.6f, 150), 1000);
		if (_tracker) _tracker->onClose();
		close();
		alert->close();
	});
	if (alert->button2())
		if (auto* bs = dynamic_cast<ButtonSprite*>(alert->button2()->getNormalImage())) bs->updateBGImage(GameToolbox::getTextureString("GJ_button_06.png"));
	alert->show();
}

#include "SmokeRegistry.h"
#include "DeathMarkerSettingsPopup.h"
#include "GameToolbox/rand.h"

// ui:dtrack[:opts|:markers]: test screen (OPENDASH_SMOKE only) - the tracker, its options or the marker settings on a
// generated level with three sessions of random deaths
OD_SMOKE_UI(dtrack)
{
	auto* level = GJGameLevel::createWithMinimumData("Smoke Level", "RobTop", 999001);
	level->_levelType = 3;
	const int now = (int)std::time(nullptr);
	for (int s = 0; s < 3; s++)
	{
		DeathTracker::rollSession(level, now - (3 - s) * 7200, 1800);
		for (int i = 0; i < 40 + s * 15; i++)
			DeathTracker::recordDeath(level, 0, (GameToolbox::crand() % (30 + s * 25)), false);
		for (int i = 0; i < 6; i++)
			DeathTracker::recordDeath(level, 40, 40 + GameToolbox::crand() % 30, true);
		DeathTracker::addPlaytime(level, 600 + s * 120);
	}
	if (arg == "markers") { DeathMarkerSettingsPopup::create(level)->show(); return; }
	auto* p = DeathTrackerPopup::create(level);
	p->show();
	if (arg == "opts") DeathTrackerOptionsPopup::create(level, p)->show();
}
