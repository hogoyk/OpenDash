#include "AchievementsLayer.h"

#include <algorithm>
#include <fmt/format.h>

#include "AchievementCell.h"
#include "AchievementManager.h"
#include "GDMenu.h"
#include "ListLayer.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"

USING_NS_AX;

// MenuLayer::onAchievements (0x4749d0): GJDropDownLayer::init("Achievements", 220)
AchievementsLayer* AchievementsLayer::create()
{
	auto layer = new (std::nothrow) AchievementsLayer();
	if (layer && layer->init(nullptr, "Achievements", 220.f))
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// 0x976c0 (the controller sprites and the right-thumb scroll button are not ported)
void AchievementsLayer::customSetup()
{
	const Size win = Director::getInstance()->getVisibleSize();
	for (auto child : _dropLayer->getChildren())
		if (auto list = dynamic_cast<ListLayer*>(child))
			_listLayer = list;

	// CCMenu::create sits at the screen centre: the items are placed through convertToNodeSpace
	auto menu = GDMenu::create();
	menu->setPosition(win.width * 0.5f, win.height * 0.5f);

	_prevPageButton = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
												  [this](Node* n) { onPrevPage(n); });
	menu->addChild(_prevPageButton);
	_prevPageButton->setPosition(menu->convertToNodeSpace(Vec2(0.f + 24.f, win.height * 0.5f)));

	auto nextSprite = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSprite->setFlippedX(true);
	_nextPageButton = MenuItemSpriteExtra::create(nextSprite, [this](Node* n) { onNextPage(n); });
	menu->addChild(_nextPageButton);
	_nextPageButton->setPosition(menu->convertToNodeSpace(Vec2(win.width - 24.f, win.height * 0.5f)));
	_dropLayer->addChild(menu, 10);

	_pageLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_dropLayer->addChild(_pageLabel);
	_pageLabel->setPosition((win.width - 7.f) - 0.f, win.height - 4.f);
	_pageLabel->setAnchorPoint({1.f, 1.f});
	_pageLabel->setScale(0.6f);

	loadPage(0);

	// keyDown (0x97980): left / right arrow = the visible page arrow
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_LEFT_ARROW)
		{
			if (_prevPageButton->isVisible())
				loadPage(_currentPage - 1);
		}
		else if (key == EventKeyboard::KeyCode::KEY_RIGHT_ARROW)
		{
			if (_nextPageButton->isVisible())
				loadPage(_currentPage + 1);
		}
	});
}

// 0x97c10 / 0x97c20
void AchievementsLayer::onNextPage(Node*)
{
	loadPage(_currentPage + 1);
}

void AchievementsLayer::onPrevPage(Node*)
{
	loadPage(_currentPage - 1);
}

// 0x97a20: 10 a page of AchievementManager m_allAchievementsSorted, "%i to %i of %i", the list replaced (tag 9, z 6) by
// CustomListView::create(page, null, 220, 356, type 3)
void AchievementsLayer::loadPage(int page)
{
	_currentPage = page;
	const auto& all = AchievementManager::allAchievementsSorted();
	const int total = (int)all.size();
	const int first = 10 * page;

	std::vector<const AchievementManager::Achievement*> items;
	for (int i = first; i < first + 10 && i < total; i++)
		items.push_back(all[i]);

	int last = first + 10;
	_prevPageButton->setVisible(first != 0);
	if (last < total)
	{
		_nextPageButton->setVisible(true);
	}
	else
	{
		_nextPageButton->setVisible(false);
		last = total;
	}
	_pageLabel->setString(fmt::format("{} to {} of {}", first + 1, last, total));

	if (!_listLayer)
		return;
	_listLayer->removeChildByTag(9, true);

	const float listW = 356.f, listH = 220.f, cellH = 80.f;
	auto list = ui::ListView::create();
	list->setDirection(ui::ScrollView::Direction::VERTICAL);
	list->setBounceEnabled(true);
	list->setScrollBarEnabled(false);
	list->setClippingEnabled(true);
	list->setClippingType(ui::Layout::ClippingType::SCISSOR);
	list->setContentSize({listW, listH});
	list->setAnchorPoint({0.5f, 0.5f});
	list->setPosition({listW * 0.5f, listH * 0.5f});
	int row = 0;
	for (auto a : items)
		if (auto cell = AchievementCell::create(*a, row++, listW, cellH))
			list->pushBackCustomItem(cell);
	// BoomListView::init: lockList when the rows don't fill the view
	if (row * cellH <= listH)
	{
		list->setBounceEnabled(false);
	}
	else
	{
		list->setTopPadding(1.f);
		list->setBottomPadding(2.f);
	}
	list->setTag(9);
	_listLayer->addChild(list, 6);
}
