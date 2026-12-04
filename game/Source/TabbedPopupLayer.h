#pragma once

#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GDMenu;
class ButtonSprite;
class MenuItemSpriteExtra;
namespace ax
{
	class Label;
}

// TabbedPopupLayer: the 2.209 tabbed popup base (TabbedPopupLayer : SetupTriggerPopup). Each tab's items fall into sub-pages of 12 in
// insertion order. Use: initTabbedPopup, addTab, addTabItem per tab, show() (GameSettingsLayer.cpp is an example).
class TabbedPopupLayer : public ax::LayerColor
{
public:
	static constexpr int kItemsPerSubPage = 12;   // GD: 6 rows x 2 columns (count % 12, count / 12)

	void show();
	virtual void onClose();
	virtual void keyBackClicked() { onClose(); }

	// Currently selected tab (GD +0x418) and its sub-page (GD +0x44 of the tab entry).
	int currentTab() const { return _tab; }
	int currentSubPage() const;

	// Tab switch (GD FUN_14019cb20 / vslot +0x4b0)
	void selectTab(int tab);
	// Arrow step (GD FUN_1406691e0): +1 / -1 through the sub-pages of the current tab, wrapping. No-op with one sub-page.
	void selectSubPage(int delta);

protected:
	struct Tab
	{
		std::string title;
		int subPage = 0;                       // GD +0x44: current sub-page
		int subPageCount = 0;                  // GD +0x48: sub-pages in use
		int itemCount = 0;                     // GD +0x4c: grid items
		MenuItemSpriteExtra* button = nullptr; // GD +0x50: the tab button
		ButtonSprite* sprite = nullptr;        // the button's ButtonSprite (its background shows the selection)
		ax::Layer* layer = nullptr;            // content layer of the tab
		std::vector<ax::Node*> items;          // every node added to the tab, with its sub-page (see subPageOf)
		std::vector<int> itemSubPage;          // sub-page of items[i]
	};

	// The panel (GD SetupTriggerPopup::init (w, h, GJ_square07)), title, close button and sub-page arrows.
	bool initTabbedPopup(float width, float height, const char* title);

	// Adds a tab (GD FUN_1406685a0) and rebuilds the tab row (GD FUN_1406687b0 / FUN_140668850). Returns its index.
	int addTab(const std::string& title);
	// Appends a button to the end of the tab row (GD: the "Keys" button, FUN_1402c0500, sits after the tabs).
	void addTabRowButton(MenuItemSpriteExtra* button);

	Tab& tabData(int tab);
	int tabCount() const { return (int)_tabs.size(); }
	int tabItemCount(int tab);
	// Adds a node to a tab; it becomes visible when its sub-page is the tab's current one and the tab is selected.
	// `subPage` >= 0 puts an uncounted item on that sub-page (GD getPageContainer(page id of the tab's sub-page)).
	void addTabItem(int tab, ax::Node* node, bool countItem = true, int subPage = -1);
	// Rounds the tab's item count up to the next multiple of kItemsPerSubPage (GD offsetToNextPage: `count % 12`).
	void padTabToSubPage(int tab);
	int subPageOf(int tab, int itemIndex) const;

	// Called after each tab switch for every tab (GD vslot +0x440)
	virtual void onTabSelected(int tab, bool selected) {}

	ax::Vec2 panelSize() const { return {_width, _height}; }

	ax::Layer* _mainLayer = nullptr;   // the panel, title and tab row live here
	GDMenu* _buttonMenu = nullptr;     // close button, tab buttons, arrows (GD +0x228)
	ax::Label* _title = nullptr;

	float _width = 0.f;                // GD +0x2dc
	float _height = 0.f;               // GD +0x2e0

private:
	void rebuildTabRow();
	void refreshTabState();
	void refreshArrows();
	void updateItemVisibility(int tab);

	std::vector<Tab> _tabs;
	int _tab = -1;                          // GD +0x418
	MenuItemSpriteExtra* _prevArrow = nullptr;   // GD +0x420 (tag -1)
	MenuItemSpriteExtra* _nextArrow = nullptr;   // GD +0x428 (tag 1)
	std::vector<MenuItemSpriteExtra*> _rowExtras; // buttons appended after the tabs (addTabRowButton)
	bool _built = false;
};
