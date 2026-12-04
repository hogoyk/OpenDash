#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

class GDMenu;
class MenuItemSpriteExtra;
class MenuItemToggler;
class PlayLayer;
class GJGameLevel;

// The pause menu's options popup: GameOptionsLayer / GJOptionsLayer / SetupTriggerPopup / FLAlertLayer
// (gd-ida-decomp.cpp :491864): a 400x280 box of paged toggles over a black 150 layer, shown without animation.
class GameOptionsLayer : public ax::LayerColor
{
public:
	static GameOptionsLayer* create(PlayLayer* playLayer);
	// GameLevelOptionsLayer (IDA :506699, same GJOptionsLayer setup: row 40, label 0.4): the level page's options
	static GameOptionsLayer* createForLevel(GJGameLevel* level);
	void show();

	void onClose();
	void goToPage(int page);

private:
	struct Page
	{
		ax::Layer* layer = nullptr;
		std::vector<ax::Node*> objects;
		int count = 0;
	};

	bool init(PlayLayer* playLayer);
	void setupOptions();
	void addToggle(const char* label, int tag, bool toggled, const char* info);
	ax::Vec2 nextPosition(int page);
	Page& pageData(int page);
	ax::Vec2 toMenu(ax::Vec2 layerPos);
	void onToggle(MenuItemToggler* sender);
	void didToggle(int tag);
	void onInfo(int tag);

	PlayLayer* _playLayer = nullptr;      // +728
	GJGameLevel* _gameLevel = nullptr;    // GameLevelOptionsLayer +728
	ax::Layer* _mainLayer = nullptr;      // FLAlertLayer +456
	GDMenu* _buttonMenu = nullptr;        // +440
	MenuItemSpriteExtra* _prevBtn = nullptr;   // +716
	MenuItemSpriteExtra* _nextBtn = nullptr;   // +720
	std::map<int, Page> _pages;           // +708 dictionary (page_%i / object_%i / layer_%i)
	std::map<int, std::string> _info;     // info_%i
	float _rowSpacing = 40.f;             // +680 (GJOptionsLayer 50, GameOptionsLayer 40)
	int _currentPage = -1;                // +684
	int _perPage = 10;                    // +688
	int _toggleCount = 0;                 // +692
	int _maxPage = 0;                     // +696
	float _labelScale = 0.4f;             // +700 (GJOptionsLayer 0.5, GameOptionsLayer 0.4)
	float _labelWidth = 200.f;            // +704
	float _yOffset = 0.f;                 // +724
};
