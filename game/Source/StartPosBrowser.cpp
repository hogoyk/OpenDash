#include "StartPosBrowser.h"
#include "CommentCell.h"
#include "GDMenu.h"
#include "GameObject.h"
#include "MenuItemSpriteExtra.h"
#include "PlayLayer.h"
#include "GameToolbox/getTextureString.h"

#include <fmt/printf.h>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

static constexpr float kListW = 340.f;
static constexpr float kListH = 220.f;
static constexpr float kCellH = 25.f;   // CustomListView::getCellHeight(0x18) (Android table 0x123c040)

StartPosBrowser* StartPosBrowser::create(const std::vector<GameObject*>& startPositions, int selected, SelectedFn onSelected)
{
	auto ret = new (std::nothrow) StartPosBrowser();
	if (ret && ret->init(startPositions, selected, std::move(onSelected)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// StartPosBrowser::init (Android 0x7d6db0)
bool StartPosBrowser::init(const std::vector<GameObject*>& startPositions, int selected, SelectedFn onSelected)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);   // FLAlertLayer::init(150)
	_selected = selected;
	_startPositions = startPositions;
	_onSelected = std::move(onSelected);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({400.f, 280.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(cx, cy);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Select StartPos");
	_mainLayer->addChild(title, 10);
	title->setPosition(cx, (140.f + cy) - 20.f);
	title->setScale(0.8f);

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	auto close = MenuItemSpriteExtra::create("GJ_closeBtn_001.png", [this](Node*) { onClose(); });
	menu->addChild(close);
	close->setSizeMult(1.6f);
	close->setPosition(menu->convertToNodeSpace(Vec2(-200.f + cx + 10.f, (140.f + cy) - 10.f)));

	_totalLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	_mainLayer->addChild(_totalLabel, 10);
	_totalLabel->setPosition((200.f + cx) - 15.f, (140.f + cy) - 8.f);
	_totalLabel->setAnchorPoint({1.f, 1.f});
	_totalLabel->setScale(0.5f);
	setupList();
	return true;
}

// StartPosBrowser::setupList (Android 0x7d6a04): an OptionsObject per row ("No StartPos" tag 0, never ticked; "<i>: <name>" tag i) in a
// CustomListView type 0x18 (OptionsCell, 25 tall), framed by a GJCommentListLayer (50, 50, 50) 340 x 220 at ((W - 340) / 2, (H - 220) / 2 - 10)
void StartPosBrowser::setupList()
{
	if (_listLayer)
	{
		_listLayer->removeFromParent();
		_listLayer = nullptr;
	}
	const Vec2 win = Director::getInstance()->getVisibleSize();
	auto list = ui::ListView::create();
	list->setDirection(ui::ScrollView::Direction::VERTICAL);
	list->setBounceEnabled(true);
	list->setScrollBarEnabled(false);
	list->setClippingEnabled(true);
	list->setClippingType(ui::Layout::ClippingType::SCISSOR);
	list->setContentSize({kListW, kListH});
	list->setAnchorPoint({0.f, 0.f});
	list->setPosition({0.f, 0.f});

	// OptionsCell::loadFromObject (Android 0x74880c) + updateBGColor (0x738b08)
	const int rows = (int)_startPositions.size() + 1;
	for (int row = 0; row < rows; row++)
	{
		GameObject* sp = row == 0 ? nullptr : _startPositions[row - 1];
		const bool on = row != 0 && _selected == row;
		const std::string text = row == 0 ? std::string("No StartPos")
										  : fmt::sprintf("%i: %s", row, PlayLayer::startPosDisplayName(sp));

		auto cell = ui::Widget::create();
		cell->setContentSize({kListW, kCellH});
		auto bg = LayerColor::create((row & 1) == 0 ? Color32(161, 88, 44, 255) : Color32(194, 114, 62, 255), kListW, kCellH);
		cell->addChild(bg, -1);

		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
		cell->addChild(label, 2);
		label->setScale(0.4f);
		label->setAnchorPoint({0.f, 0.5f});
		label->setPosition(40.f, kCellH * 0.5f);
		// a start position allowed in practice (kA50) is yellow, a disabled one (kA21) grey-blue
		if (sp && sp->coldc()._startPos)
		{
			if (sp->coldc()._startPos->allowInPractice) label->setColor(Color32(255, 255, 150, 255));
			else if (sp->coldc()._startPos->disabled) label->setColor(Color32(185, 185, 210, 255));
		}

		auto check = Sprite::createWithSpriteFrameName(on ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png");
		check->setScale(0.6f);
		auto checkBtn = MenuItemSpriteExtra::create(check, [this, row](Node*) { cellToggled(row); });
		checkBtn->setSizeMult(1.5f);
		auto cellMenu = GDMenu::createWithItems({checkBtn});
		cell->addChild(cellMenu, 3);
		cellMenu->setPosition(20.f, kCellH * 0.5f);
		checkBtn->setPosition(Vec2::zero);
		list->pushBackCustomItem(cell);
	}

	auto framed = CommentCell::createListLayer(list, Color32(50, 50, 50, 255), kListW, kListH);
	_mainLayer->addChild(framed, 10);
	framed->setPosition((win.x - kListW) * 0.5f, (win.y - kListH) * 0.5f + -10.f);
	_listLayer = framed;
	updatePageLabel();
}

// StartPosBrowser::updatePageLabel (Android 0x7d664c)
void StartPosBrowser::updatePageLabel()
{
	_totalLabel->setString(fmt::sprintf("Total: %i", (int)_startPositions.size() + 1));
}

// StartPosBrowser::cellPerformedAction (Android 0x7d528c): the row's tag becomes the selection, the delegate hears it,
// the browser closes
void StartPosBrowser::cellToggled(int index)
{
	_selected = index;
	if (_onSelected) _onSelected(index);
	onClose();
}

// StartPosBrowser::onClose (Android 0x7d50e0)
void StartPosBrowser::onClose()
{
	close();
}
