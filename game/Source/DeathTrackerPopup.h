#pragma once

// GD 2.2091 Death Tracker popup (Android build 0xca9634-0xcb5b28): a 380x280 panel of the level's deaths by session or
// all-time (distribution / survival histogram, death list, history or attempt line, session progression).

#include <string>
#include <vector>

#include "PopupLayer.h"
#include "ScrollableContentLayer.h"

class GJGameLevel;
class DeathHistogram;
class MenuItemSpriteExtra;

namespace ax
{
	class Label;
	class Sprite;
	class MenuItem;
	namespace ui
	{
		class Scale9Sprite;
	}
}

class DeathTrackerPopup : public PopupLayer, public VirtualRowSource
{
  public:
	static DeathTrackerPopup* create(GJGameLevel* level);   // 0xcb5778
	void onClose();                                         // 0xcaee44

	// VirtualRowSource (the history rows)
	int virtualRowCount() override;                                        // 0xca9634
	float virtualRowHeight(int row) override;                              // 0xca9658
	void mountVirtualRow(int row, ax::Node* parent, ax::Menu* menu) override;   // 0xcaa900

	// DTSession (0x40): a session's start time, deaths order "p,pxN", start-pos runs "from,to,...", playtime, best
	struct Session
	{
		int start = 0;
		std::string order;
		std::string runs;
		int playtime = 0;
		int best = 0;
	};
	// DTHistRow (0x30): type 0 session header, 1 sub header (x = a), 2 full-run death, 3 start-pos run, 4 message
	struct HistRow
	{
		int type = 0;
		float height = 16.f;
		int a = 0, b = 0, c = 0, d = 0;
		std::string text;
	};
	// DTStatSeg (0x58): icon (or none), label, value (coloured), suffix
	struct StatSeg
	{
		const char* icon = nullptr;
		std::string label;
		std::string value;
		std::string suffix;
		ax::Color32 color = ax::Color32(255, 255, 255);
	};

  private:
	bool init(GJGameLevel* level);   // 0xcb3e78
	void parseGlobal();              // 0xcab5a4
	void parseSessions();            // 0xcafbb0
	void countsForScope(std::vector<int>& out);   // 0xcab828
	void buildStatRow(const std::vector<StatSeg>& segs, ax::Node* node);   // 0xcabe68
	void refreshGlobal();            // 0xcac72c
	void buildHistory();             // 0xcae078
	void buildAttemptLine();         // 0xcaf384
	void buildList();                // 0xcb03e4
	void refreshView();              // 0xcb1b28
	void setView(int view);          // 0xcb3bec
	void updatePanel();              // 0xcaa2bc
	std::string dtScrollKey() const; // 0xcaecb8
	void onPrevSession();            // 0xcb3a78
	void onNextSession();            // 0xcb3ad4
	void onJumpCurrent();            // 0xcb3b54
	void onJumpSummary();            // 0xcb3b74
	void onJumpSession();            // 0xcaa774
	void setIDPopupClosed(int value);   // 0xcb3b8c
	void onToggleGlobal();           // 0xcb5a14
	void onPanelButton(int tag);     // 0xcb5b28
	void onOptions();                // 0xca9798
	void addRow(ax::Node* parent, const std::string& text, float y, float scale, ax::Color32 color);   // 0xcaa1ac
	bool touchBegan(const ax::Vec2& p);      // ccTouchBegan 0xca9888
	void touchMoved(const ax::Vec2& p);      // 0xca9a4c
	void touchEnded(const ax::Vec2& p, bool cancelled);   // 0xca9afc / 0xca9bac

	GJGameLevel* _level = nullptr;                  // +0x2a8
	ScrollableContentLayer* _list = nullptr;        // +0x2b0
	float _listW = 0.f, _listH = 0.f;               // +0x2b8 / +0x2bc
	ax::Vec2 _listCenter;                           // +0x2c0
	DeathHistogram* _hist = nullptr;                // +0x2c8 distribution / survival / attempt line
	DeathHistogram* _prog = nullptr;                // +0x2d0 progression
	int _view = 0;                                  // +0x2d8 0 distribution, 1 list, 2 history, 3 progression
	bool _summary = false;                          // +0x2dc all-time instead of a session
	int _session = 0;                               // +0x2e0 (0 = the newest)
	int _scope = 0;                                 // +0x2e4 0 full runs, 1 start-pos runs, 2 both
	bool _rate = false;                             // +0x2e8 the distribution as death rates
	bool _resetScroll = false;                      // +0x2e9
	std::vector<Session> _sessions;                 // +0x2f0
	ax::Label* _sessionLabel = nullptr;             // +0x308
	ax::Node* _statRow = nullptr;                   // +0x310
	ax::Node* _globalStatRow = nullptr;             // +0x318
	ax::Node* _listHeader = nullptr;                // +0x320
	ax::Label* _viewTitle = nullptr;                // +0x328
	ax::ui::Scale9Sprite* _viewTitleBg = nullptr;   // +0x330
	std::vector<ax::Sprite*> _panelSprites[3];      // +0x338
	ax::ui::Scale9Sprite* _panelBg[3] = {};         // +0x380
	bool _global = false;                           // +0x398
	ax::Sprite* _globalBtnSprite = nullptr;         // +0x3a0
	MenuItemSpriteExtra* _searchBtn = nullptr;      // +0x3a8
	std::vector<int> _globalCounts;                 // +0x3b0 (101)
	int _globalTotal = 0, _globalComplete = 0;      // +0x3c8 / +0x3cc
	bool _hasGlobal = false;                        // +0x3d0
	bool _globalStack = false;                      // +0x3d1
	int _savedView = 2;                             // +0x3d4
	bool _newBest = false;                          // +0x3d8
	bool _firstOpen = false;                        // +0x3d9
	bool _attemptLine = false;                      // +0x3da
	std::vector<HistRow> _rows;                     // +0x3e0
	std::vector<ax::MenuItem*> _navItems;           // +0x3f8
	int _touchTarget = 0;                           // (which panel the touch began on: 0 none, 1 histogram, 2 list, 3 progression)
};

// DeathTrackerOptionsPopup (0xca8a04-0xca9370): a 320x150 SetupTriggerPopup - Auto-Scroll To Cluster (gv 0199, shown
// inverted) and Clear Data
class DeathTrackerOptionsPopup : public PopupLayer
{
  public:
	static DeathTrackerOptionsPopup* create(GJGameLevel* level, DeathTrackerPopup* tracker);

  private:
	bool init(GJGameLevel* level, DeathTrackerPopup* tracker);
	void onClearData();
	GJGameLevel* _level = nullptr;               // +0x400
	DeathTrackerPopup* _tracker = nullptr;       // +0x408
};
