#include "PurchaseItemPopup.h"

#include <new>
#include <string>

#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJItemIcon.h"
#include "GameStatsManager.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "ItemInfoPopup.h"
#include "LevelInfoLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextArea.h"

USING_NS_AX;

// 0x3b4f40
PurchaseItemPopup* PurchaseItemPopup::create(const GJStoreItem* item)
{
	if (!item)
		return nullptr;
	auto ret = new (std::nothrow) PurchaseItemPopup();
	if (ret && ret->init(item))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// 0x3b5040
bool PurchaseItemPopup::init(const GJStoreItem* item)
{
	if (!PopupLayer::init())
		return false;
	_shade = 75;   // initWithColor (0, 0, 0, 75)
	_item = *item;

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	// GJ_square02 (rect 0, 0, 80, 80), 260 x 190 (280 wide for a death effect), z -1
	const float boxW = _item.unlockType == 11 ? 280.f : 260.f;
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0.f, 0.f, 80.f, 80.f));
	box->setContentSize(Size(boxW, 190.f));
	_mainLayer->addChild(box, -1);
	box->setPosition(cx, cy);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Buy Item");
	title->setPosition(cx, cy + 95.f - 16.f);
	_mainLayer->addChild(title);
	title->setScale(0.6f);

	// GJItemIcon::createStoreItem(unlockType, typeID, false) at scale 1.2; the path items (type 12, ids 6-15) sit higher
	float yOff = _item.unlockType == 6 ? -8.f : 0.f;
	bool isPath = false;
	if (_item.unlockType == 12)
	{
		isPath = true;
		switch (_item.typeID)
		{
		case 6: yOff = 0.f; break;
		case 7: yOff = 12.f; break;
		case 8: case 10: case 12: yOff = 15.f; break;
		case 9: case 13: case 14: case 15: yOff = 10.f; break;
		case 11: yOff = 5.f; break;
		default: isPath = false; break;
		}
	}
	if (auto icon = GJItemIcon::create(_item.unlockType, _item.typeID, Color32(255, 255, 255), Color32(0, 255, 255), false, false, false))
	{
		icon->setAnchorPoint(Vec2(0.5f, 0.5f));   // GD's GJItemIcon is a centred CCSprite
		icon->setScale(1.2f);
		_mainLayer->addChild(icon, 1);
		icon->setPosition(cx, cy + 22.f + yOff);
	}

	const std::string itemName = ItemInfoPopup::nameForUnlockType(_item.typeID, _item.unlockType);
	std::string name = itemName;
	if (name.size() >= 8)
		name = "\n" + name;
	const char* currency = _item.shopType == 4 ? "<cc>Diamond Shards</c>" : "<cj>Mana Orbs</c>";
	const std::string price = LevelInfoLayer::pointsToString(_item.price);
	const std::string text = isPath
		? fmt::format("Do you want to <cg>unlock</c><co>{}</c>\nfor <cy>{}</c> {}?", name, price, currency)
		: fmt::format("Do you want to <cg>buy</c> this <co>{}</c>\nfor <cy>{}</c> {}?", name, price, currency);
	auto area = TextArea::create(text, "bigFont.fnt", 1.f, 999.f, Vec2(0.5f, 1.f), 35.f, false);
	area->setScale(0.4f);
	_mainLayer->addChild(area);
	area->setPosition(cx, cy - 20.f);

	auto menu = GDMenu::create();
	_buttonMenu = menu;
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	auto cancelSpr = ButtonSprite::create("Cancel", 50, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
										  GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
	auto cancel = MenuItemSpriteExtra::create(cancelSpr, [this](Node*) { close(); });
	cancel->useGDItemScale();
	menu->addChild(cancel);
	auto buySpr = ButtonSprite::create("Buy", 50, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto buy = MenuItemSpriteExtra::create(buySpr, [this](Node*) { onPurchase(); });
	buy->useGDItemScale();
	menu->addChild(buy);
	OnlineUI::alignItemsHorisontally({cancel, buy}, 15.f, menu->convertToNodeSpace(Vec2(cx, cy - 95.f + 22.f + _mainLayer->getPositionY())));

	if (_item.unlockType == 12)
	{
		std::string desc;
		if (_item.typeID == 16)
			desc = "This item lets you <co>customize Practice and Menu music</c>.\nAfter purchasing this item you will be able to "
				   "change practice and menu music from the more info page on custom songs.";
		else if (_item.typeID == 17)
			desc = "This item lets you play\n<co>Normal mode music in sync in Practice mode</c>.\nAfter purchasing this item you "
				   "will be able to toggle the option in the game menu.";
		else if (_item.typeID >= 6 && _item.typeID <= 15)
			desc = "When you activate a path, <cy>Stars</c> and <cl>Moons</c> you <cg>collect</c> will level up your <co>Path</c>."
				   "\nYou can unlock multiple paths, but <cr>only one</c> can be <cr>active</c> at a time";
		if (!desc.empty())
			if (auto info = InfoAlertButton::create(itemName, desc, 1.f))
			{
				menu->addChild(info);
				info->setPosition(menu->convertToNodeSpace(Vec2(cx + boxW * 0.5f - 20.f, cy + 95.f - 18.f)));
			}
	}
	return true;
}

// 0x3b5ef0
void PurchaseItemPopup::onPurchase()
{
	if (GameStatsManager::purchaseItem(_item.index) && _delegate)
		_delegate->didPurchaseItem(&_item);
	close();
}
