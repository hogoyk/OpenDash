#pragma once
#include "DropDownLayer.h"

class MenuItemSpriteExtra;

namespace ax
{
	class Label;
}

// GD AchievementsLayer (a GJDropDownLayer "Achievements", 220 tall; customSetup 0x976c0, loadPage 0x97a20): every
// achievement, 10 a page, as AchievementCell rows, with prev / next arrows and "X to Y of Z".
// MenuLayer::onAchievements (0x4749d0): GD adds it to the MenuLayer at z 100, then showLayer(false). In OpenDash call
//     AchievementsLayer::create()->showLayer();
// (DropDownLayer::showLayer(true) adds it to the running scene at z 100: the same place on screen, and the Escape key
// handler of DropDownLayer only answers for a direct child of the scene.)
class AchievementsLayer : public DropDownLayer
{
public:
	static AchievementsLayer* create();

	void customSetup() override;
	void loadPage(int page);

private:
	void onNextPage(ax::Node* sender);
	void onPrevPage(ax::Node* sender);

	ax::Node* _listLayer = nullptr;            // GD m_listLayer (the GJListLayer the page list goes into, tag 9)
	MenuItemSpriteExtra* _nextPageButton = nullptr;
	MenuItemSpriteExtra* _prevPageButton = nullptr;
	ax::Label* _pageLabel = nullptr;
	int _currentPage = 0;
};
