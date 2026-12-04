#include "TabbedPopupLayer.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "PopupLayer.h"
#include "GameToolbox/getTextureString.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/MenuItem.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

#include <algorithm>

USING_NS_AX;

// FLAlertLayer::init swallows every touch and key while the layer is up (same as VideoOptionsLayer's blockInput)
static void blockTabbedInput(LayerColor* layer, std::function<void()> onEscape)
{
	auto block = PointerEventListener::create();
	block->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	block->onPointerDown = [](PointerEvent*) { return true; };
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(block, layer);
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [onEscape](KeyboardEvent* e) {
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_F11)
			return;   // the global fullscreen key still works
		e->stopPropagation();
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onEscape();
	};
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, layer);
}

// SetupTriggerPopup::init (GD 0x6070e0) as TabbedPopupLayer uses it: FLAlertLayer::init(0x96) = black 150, the
// GJ_square07 panel of the given size centred on the screen at z -2 (GJ_square06 frame over it, tag 3).
bool TabbedPopupLayer::initTabbedPopup(float width, float height, const char* title)
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 150)))
		return false;
	blockTabbedInput(this, [this]() { keyBackClicked(); });

	_width = width;
	_height = height;
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;

	// SetupTriggerPopup::init: GJ_square0<param_6> (here 7), tag 1, then GJ_square06 for 7, tag 3
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square07.png"), Rect(0.f, 0.f, 80.f, 80.f));
	panel->setContentSize({width, height});
	_mainLayer->addChild(panel, -2);
	panel->setPosition(cx, cy);
	panel->setTag(1);

	auto frame = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square06.png"), Rect(0.f, 0.f, 80.f, 80.f));
	frame->setContentSize({width, height});
	_mainLayer->addChild(frame, -2);
	frame->setPosition(cx, cy);
	frame->setTag(3);

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	if (title && *title)
	{
		_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title);
		_title->setPosition(cx, cy + height * 0.5f - 16.f);
		_mainLayer->addChild(_title);
		_title->setScale(0.7f);
	}

	// FUN_1406684a0: GJ_closeBtn_001 at 0.7, sizeMult 1.2, at the panel's top-left corner, callback onClose
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.7f);
	auto close = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	close->setSizeMult(1.2f);
	_buttonMenu->addChild(close);
	close->setPosition(_buttonMenu->convertToNodeSpace({cx - width * 0.5f, cy + height * 0.5f}));   // (an axmol Menu sits at the window centre)

	// FUN_140668850: arrows GJ_arrow_01_001 (sizeMult 1.5) 24 px outside the panel's sides; left tag -1, right tag 1 flipped
	const float arrowX = width * 0.5f + 24.f;
	// (a frame from the sprite sheet, not a file: MenuItemSpriteExtra::create(const char*) would load a file)
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	_prevArrow = MenuItemSpriteExtra::create(prevSpr, [this](Node*) { selectSubPage(-1); });
	_prevArrow->setTag(-1);
	_prevArrow->setSizeMult(1.5f);
	_buttonMenu->addChild(_prevArrow);
	_prevArrow->setPosition(_buttonMenu->convertToNodeSpace({cx - arrowX, cy}));

	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setFlippedX(true);
	_nextArrow = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { selectSubPage(1); });
	_nextArrow->setTag(1);
	_nextArrow->setSizeMult(1.5f);
	_buttonMenu->addChild(_nextArrow);
	_nextArrow->setPosition(_buttonMenu->convertToNodeSpace({cx + arrowX, cy}));

	_built = true;
	refreshArrows();
	return true;
}

void TabbedPopupLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

void TabbedPopupLayer::onClose()
{
	removeFromParentAndCleanup(true);
}

int TabbedPopupLayer::currentSubPage() const
{
	if (_tab < 0 || _tab >= (int)_tabs.size())
		return 0;
	return _tabs[_tab].subPage;
}

// FUN_1406685a0: a new page entry (0x58 bytes) with its title, then the tab row is rebuilt (FUN_1406687b0)
int TabbedPopupLayer::addTab(const std::string& title)
{
	Tab t;
	t.title = title;
	t.layer = Layer::create();
	_mainLayer->addChild(t.layer);
	t.layer->setVisible(false);
	_tabs.push_back(std::move(t));
	rebuildTabRow();
	return (int)_tabs.size() - 1;
}

void TabbedPopupLayer::addTabRowButton(MenuItemSpriteExtra* button)
{
	_rowExtras.push_back(button);
	_buttonMenu->addChild(button);
	rebuildTabRow();
}

// FUN_140668850 / FUN_1402c0500: tab buttons (ButtonSprite bigFont, width 58, scale 0.266, height 25, GJ_button_05) and
// the extra buttons, aligned with padding 4 at (W/2, H/2 + h/2 - 20)
void TabbedPopupLayer::rebuildTabRow()
{
	if (!_built)
		return;
	const Vec2 win = Director::getInstance()->getVisibleSize();
	for (int i = 0; i < (int)_tabs.size(); i++)
	{
		Tab& t = _tabs[i];
		if (t.button)
			continue;
		auto spr = ButtonSprite::create(t.title, 58, 0, 0.266f, false, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_05.png"), 25.f);
		// FUN_140668850 0x6689c5: label scale x1.15 (+0x26c) and text offset x 0.3 (+0x298), set straight after init
		spr->setLabelScaleMult(1.15f);
		spr->setTextOffsetX(0.3f);
		t.sprite = spr;
		t.button = MenuItemSpriteExtra::create(spr, [this, i](Node*) { selectTab(i); });
		t.button->setTag(i);
		_buttonMenu->addChild(t.button);
	}

	std::vector<ax::Node*> row;
	for (auto& t : _tabs)
		row.push_back(t.button);
	for (auto* extra : _rowExtras)
		row.push_back(extra);
	if (!row.empty())
		OnlineUI::alignItemsHorisontally(row, 4.f,
										 OnlineUI::toMenu(_buttonMenu, {win.x * 0.5f, win.y * 0.5f + _height * 0.5f - 20.f}));
	refreshTabState();
}

TabbedPopupLayer::Tab& TabbedPopupLayer::tabData(int tab)
{
	return _tabs[tab];
}

int TabbedPopupLayer::subPageOf(int tab, int itemIndex) const
{
	(void)tab;
	return itemIndex / kItemsPerSubPage;
}

int TabbedPopupLayer::tabItemCount(int tab)
{
	return _tabs[tab].itemCount;
}

// GD FUN_1402c3e40 bookkeeping: the item goes to sub-page count/12 and the tab's sub-page count grows to fit it. Info
// icons (countItem false) follow the last item into its sub-page.
void TabbedPopupLayer::addTabItem(int tab, ax::Node* node, bool countItem, int subPage)
{
	Tab& t = _tabs[tab];
	const int index = t.itemCount;
	const int sub = countItem ? index / kItemsPerSubPage
					: subPage >= 0 ? subPage
								   : std::max(0, (index - 1) / kItemsPerSubPage);
	if (countItem)
		t.itemCount++;
	t.subPageCount = std::max(t.subPageCount, sub + 1);
	t.items.push_back(node);
	t.itemSubPage.push_back(sub);

	// Menu items live in the button menu, everything else in the tab's layer. Nodes that a helper already parented
	// (createToggleButton adds the toggle to its menu and the label to its label parent) are left where they are.
	ax::Node* parent = dynamic_cast<ax::MenuItem*>(node) ? static_cast<ax::Node*>(_buttonMenu) : t.layer;
	if (node->getParent() != parent)
	{
		if (node->getParent())
			node->removeFromParent();
		parent->addChild(node);
	}
	node->setVisible(false);
	updateItemVisibility(tab);
}

void TabbedPopupLayer::padTabToSubPage(int tab)
{
	Tab& t = _tabs[tab];
	if (t.itemCount % kItemsPerSubPage)
		t.itemCount = t.itemCount - t.itemCount % kItemsPerSubPage + kItemsPerSubPage;
}

// FUN_14019cb20 (tab switch): clamp the sub-page, show the new tab, refresh the buttons and arrows, onTabSelected for all
void TabbedPopupLayer::selectTab(int tab)
{
	if (tab < 0 || tab >= (int)_tabs.size())
		return;
	_tab = tab;
	Tab& t = _tabs[tab];
	if (t.subPageCount < 1)
		t.subPage = 0;
	else if (t.subPage >= t.subPageCount)
		t.subPage = t.subPageCount - 1;

	for (int i = 0; i < (int)_tabs.size(); i++)
	{
		updateItemVisibility(i);
		onTabSelected(i, i == _tab);
	}
	refreshTabState();
	refreshArrows();
}

// FUN_1406691e0: the arrows step the sub-page of the current tab by their tag, wrapping at both ends (no-op with one)
void TabbedPopupLayer::selectSubPage(int delta)
{
	if (_tab < 0)
		return;
	Tab& t = _tabs[_tab];
	if (t.subPageCount <= 1)
		return;
	t.subPage += delta;
	if (t.subPage < 0)
		t.subPage = t.subPageCount - 1;
	else if (t.subPage >= t.subPageCount)
		t.subPage = 0;
	updateItemVisibility(_tab);
	onTabSelected(_tab, true);
}

void TabbedPopupLayer::updateItemVisibility(int tab)
{
	Tab& t = _tabs[tab];
	const bool selected = tab == _tab;
	if (t.layer)
		t.layer->setVisible(selected);
	for (size_t i = 0; i < t.items.size(); i++)
		t.items[i]->setVisible(selected && t.itemSubPage[i] == t.subPage);
}

// FUN_140668fe0: the selected tab's button uses GJ_button_02, the others GJ_button_05
void TabbedPopupLayer::refreshTabState()
{
	for (int i = 0; i < (int)_tabs.size(); i++)
	{
		if (!_tabs[i].sprite)
			continue;
		_tabs[i].sprite->updateBGImage(GameToolbox::getTextureString(i == _tab ? "GJ_button_02.png" : "GJ_button_05.png"));
	}
}

// FUN_1406690d0: the arrows are shown (and enabled) only while the tab has more than one sub-page
void TabbedPopupLayer::refreshArrows()
{
	const bool more = _tab >= 0 && _tab < (int)_tabs.size() && _tabs[_tab].subPageCount > 1;
	if (_prevArrow)
	{
		_prevArrow->setVisible(more);
		_prevArrow->setEnabled(more);
	}
	if (_nextArrow)
	{
		_nextArrow->setVisible(more);
		_nextArrow->setEnabled(more);
	}
}
