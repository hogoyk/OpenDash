#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GDMenu;
class MenuItemSpriteExtra;
class MenuItemToggler;

// "Parental Control" (GD 2.209 ParentalOptionsLayer, create 0x4ce200 / init 0x4ce340): the lock toggle (gv 0228) and the
// online restrictions as checkbox cards, Safe / Offline Mode on page 0, the four toggles on page 1.
class ParentalOptionsLayer : public ax::LayerColor
{
public:
	static ParentalOptionsLayer* create();
	void show();
	void onClose();

private:
	struct Card
	{
		std::string key;      // game variable
		std::string label;
		std::string info;     // empty: no info icon
		MenuItemToggler* toggle = nullptr;
		ax::Node* infoIcon = nullptr;   // the info icon (only the two online-mode cards have one)
		int page = 0;
	};

	bool init();
	int countOnPage(int page) const;
	void addCard(const char* key, const char* label, const char* description, const char* info);
	void onCardToggled(size_t index);
	void refreshOnlineToggles();
	void goToPage(int page);

	ax::Layer* _mainLayer = nullptr;
	GDMenu* _buttonMenu = nullptr;
	std::vector<Card> _cards;
	std::vector<ax::Layer*> _pageLayers;
	MenuItemToggler* _lockToggle = nullptr;   // gv 0228
	int _page = 0;                           // GD FUN_1404cf860: clamped to [0, _pageCount - 1]
	int _pageCount = 1;
	MenuItemSpriteExtra* _prevArrow = nullptr;
	MenuItemSpriteExtra* _nextArrow = nullptr;
	bool _dirty = false;                     // GD +0x2a4: an online restriction was changed
	std::map<std::string, std::string> _infoByKey;
};
