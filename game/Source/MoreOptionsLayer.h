#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GDMenu;
class MenuItemSpriteExtra;
class MenuItemToggler;
class GDTextInput;
namespace ax
{
	class Label;
}

// The "Options" popup (MoreOptionsLayer, PC 2.2081 init 0x373740): a 400x280 GJ_square01 box with seven pages of
// two-column toggles (10 per page, offsetToNextPage pads each section), wrapping arrows, Keys, and the Audio extras.
class MoreOptionsLayer : public ax::LayerColor
{
public:
	static MoreOptionsLayer* create();
	// GD's MoreOptionsLayer::init (PC 0x373740), public and virtual as GD's
	bool init() override;
	void show();
	void onClose();

private:
	struct Page
	{
		ax::Layer* layer = nullptr;
		std::vector<ax::Node*> objects;
		int count = 0;
	};

	void addToggle(const char* label, const char* key, const char* info);
	void offsetToNextPage();
	Page& pageData(int page);
	void goToPage(int page);
	void onToggle(MenuItemToggler* sender);

	ax::Layer* _mainLayer = nullptr;
	GDMenu* _buttonMenu = nullptr;
	ax::Label* _title = nullptr;
	int _page = -1;               // m_page (+0x290)
	int _toggleCount = 0;         // m_toggleCount (+0x294)
	int _pageCount = 0;           // m_pageCount
	std::map<int, Page> _pages;
	std::map<int, std::string> _variables;   // tag -> game variable
	std::map<int, std::string> _info;
	MenuItemSpriteExtra* _prevButton = nullptr;
	MenuItemSpriteExtra* _nextButton = nullptr;
	GDTextInput* _offsetInput = nullptr;     // "Music Offset (MS)"

};
