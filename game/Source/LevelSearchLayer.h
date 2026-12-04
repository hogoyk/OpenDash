#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"
#include "GJSearchObject.h"

class GDTextInput;
class MenuItemSpriteExtra;

namespace ax
{
	class Scene;
	class Sprite;
	class Label;
}

// GD LevelSearchLayer (init gd-ida-decomp.cpp:242837-243652): the "Search" screen of Online Levels.
class LevelSearchLayer : public ax::Layer {
public:
	static LevelSearchLayer* create(int mode);
	static ax::Scene* scene(int mode = 0);

	bool init(int mode);

	// getSearchObject (:241854): a search of `type` with every persisted filter applied
	GJSearchObject* getSearchObject(SearchType type, std::string_view query);

	// demonFilterSelectClosed (:240060): the demon tier picked in DemonFilterSelectLayer
	void demonFilterSelectClosed(int index);

private:
	void onSearch();
	void onSearchUser();
	void onClearFreeSearch();
	void onQuick(SearchType type);
	void onClose();
	void onBack();
	void onSearchMode();
	void onMoreOptions();
	void onSpecialDemon();
	void confirmClearFilters();
	void clearFilters();

	void toggleDifficulty(int tag);
	void toggleDifficultyNum(int index, bool value);
	void toggleTime(int tag);
	void toggleTimeNum(int index, bool value);
	void toggleStar();
	bool checkDiff(int index) const;
	bool checkTime(int index) const;
	void updateSearchLabel();
	void updateSpecialDemon();

	int _mode = 0;
	GDTextInput* _searchField = nullptr;
	ax::Sprite* _starSprite = nullptr;
	std::vector<ax::Sprite*> _diffSprites;
	std::vector<ax::Label*> _lenLabels;
	ax::Sprite* _demonSprite = nullptr;
	MenuItemSpriteExtra* _specialDemonBtn = nullptr;
	std::map<std::string, bool> _state;   // "D%i" / "T%i"
	std::string _placeholder;
};
