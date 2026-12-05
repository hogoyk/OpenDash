#pragma once
#include <map>
#include <vector>

#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"

#include "MenuItemSpriteExtra.h"

class SimplePlayer;
class GDMenu;
class GDTextInput;
class MenuItemSpriteExtra;
class MenuItemToggler;

namespace ax
{
	class Scene;
	class Sprite;
	class Node;
}

// GD 2.2 GJGarageLayer, the icon kit (gd-ida-decomp.cpp:330036-336651; PC 2.2081 init 0x273050, setupIconSelect 0x275210, setupPage 0x276090,
// getItems 0x2767f0, onSelect 0x277170). Icon types are GD's IconType ints (GJItemIcon.h GJGarage::k*).
class GarageLayer : public ax::Layer
{
public:
	// popSceneWithTransition = GameManager +788 (opened from a level page: onBack pops the scene and slides
	// the garage away instead of fading to the menu)
	static ax::Scene* scene(bool popSceneWithTransition = false);
	static GarageLayer* create();
	bool init() override;
	// GJGarageLayer::setupPage (2.2081 0x276090)
	void setupPage(int page, int type);

private:
	void setupIconSelect();
	void selectTab(int type);
	void setupSpecialPage();
	std::vector<MenuItemSpriteExtra*> getItems(int count, int page, int type, int current);
	std::vector<MenuItemSpriteExtra*> getItems(int type);
	ax::Node* createListButtonBar(const std::vector<MenuItemSpriteExtra*>& items, ax::Vec2 pos);
	void placeCursor(ax::Sprite* cursor, MenuItemSpriteExtra* item);

	void onSelect(MenuItemSpriteExtra* item, int type);
	void onToggleItem(MenuItemSpriteExtra* item);
	void showUnlockPopup(int itemID, int unlockType);
	void onArrow(bool right);
	void onNavigate(int page);
	void onBack();
	void onShop();
	void onShards();
	void onPaint();
	void onInfo();
	void playRainbowEffect();
	void updatePlayerColors();
	void playerColorChanged();
	void textInputOpened();
	void textInputClosed();
	void update(float dt) override;

	bool _popSceneWithTransition = false;
	GDTextInput* _usernameInput = nullptr;    // m_usernameInput
	SimplePlayer* _playerObject = nullptr;     // m_playerObject
	std::vector<MenuItemToggler*> _tabButtons; // m_tabButtons
	ax::Vector<MenuItemSpriteExtra*> _pageButtons;   // m_pageButtons (the nav dots, kept between pages)
	bool _hasClosed = false;                   // m_hasClosed
	int _iconType = 0;                         // m_iconType
	std::map<int, int> _iconPages;             // m_iconPages
	ax::Sprite* _cursor1 = nullptr;            // m_cursor1
	ax::Sprite* _cursor2 = nullptr;            // m_cursor2 (ship fire row of the trail page)
	MenuItemSpriteExtra* _currentIcon = nullptr;   // m_currentIcon
	ax::Node* _iconSelection = nullptr;        // m_iconSelection (ListButtonBar)
	MenuItemSpriteExtra* _leftArrow = nullptr; // m_leftArrow
	MenuItemSpriteExtra* _rightArrow = nullptr;   // m_rightArrow
	GDMenu* _navDotMenu = nullptr;             // m_navDotMenu
	int _iconID = 0;                           // m_iconID (last clicked)
	int _selectedIconType = -1;                // m_selectedIconType (last clicked)
	bool _inputWasAttached = false;
};
