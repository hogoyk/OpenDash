#include "GJPathsLayer.h"

#include <cmath>
#include <new>
#include <string>

#include <fmt/format.h>

#include "CreatorDestinations.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "AlertLayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Layer.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// the sheet GJPathsLayer::init loads (addImage + addSpriteFramesWithFile) and onExit removes
	const char* kPathSheet = "GJ_PathSheet.plist";
}

GJPathsLayer* GJPathsLayer::create()
{
	auto ret = new (std::nothrow) GJPathsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GJPathsLayer::nameForPath (2.2081 0x284890)
std::string GJPathsLayer::nameForPath(int pathID)
{
	switch (pathID)
	{
	case 1: return "Fire";
	case 2: return "Ice";
	case 3: return "Poison";
	case 4: return "Shadow";
	case 5: return "Lava";
	case 6: return "Earth";
	case 7: return "Blood";
	case 8: return "Metal";
	case 9: return "Light";
	case 10: return "Souls";
	default: return "NA";
	}
}

// GJPathsLayer::init (2.2081 0x284c00). The positions are the decomp's, with W/H the canvas size; the ring
// of ten icons sits on a 100 px circle around the centre, path 1 at the top and the rest clockwise (36 deg apart).
bool GJPathsLayer::init()
{
	if (!PopupLayer::init())
		return false;

	auto cache = SpriteFrameCache::getInstance();
	cache->addSpriteFramesWithFile(GameToolbox::getTextureString(kPathSheet));

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;

	// pathSelectBG_001 at the centre, scale 1.2, z -1
	if (auto bg = Sprite::createWithSpriteFrameName("pathSelectBG_001.png"))
	{
		bg->setScale(1.2f);
		bg->setPosition({W * 0.5f, H * 0.5f});
		_mainLayer->addChild(bg, -1);
	}

	// close (GJ_closeBtn_001, sizeMult 1.6) at (W/2 - 120, H/2 + 120)
	auto closeMenu = GDMenu::create();
	_mainLayer->addChild(closeMenu, 10);
	auto close = OnlineUI::item("GJ_closeBtn_001.png", [this](Node*) { this->close(); });
	close->setSizeMult(1.6f);
	closeMenu->addChild(close);
	close->setPosition(OnlineUI::toMenu(closeMenu, {W * 0.5f - 120.f, H * 0.5f + 120.f}));

	// label_paths (+29), label_of (0), label_power (-34) at z 20, scale 0.8
	const char* labels[3] = {"label_paths_001.png", "label_of_001.png", "label_power_001.png"};
	const float labelY[3] = {H * 0.5f + 29.f, H * 0.5f, H * 0.5f - 34.f};
	for (int i = 0; i < 3; i++)
	{
		if (auto spr = Sprite::createWithSpriteFrameName(labels[i]))
		{
			spr->setPosition({W * 0.5f, labelY[i]});
			spr->setScale(0.8f);
			_mainLayer->addChild(spr, 20);
		}
	}

	// the ten paths (tag = path id) at angle 90 - 36 * (id - 1); GD places them through convertToNodeSpace of the world
	// point, so the ring is centred on the stone wherever the close menu is
	for (int id = 1; id <= 10; id++)
	{
		auto icon = GJPathSprite::create(id);
		if (!icon)
			continue;
		auto item = OnlineUI::item(icon, [this, id](Node*) { onPath(id); });
		item->setTag(id);
		closeMenu->addChild(item);
		const double angle = (90.0 - (double)(id - 1) * 36.0) * 0.017453292519943295;
		const Vec2 world = {W * 0.5f + (float)std::cos(angle) * 100.f, H * 0.5f + (float)std::sin(angle) * 100.f};
		item->setPosition(OnlineUI::toMenu(closeMenu, world));
	}
	return true;
}

void GJPathsLayer::onExit()
{
	PopupLayer::onExit();
	SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString(kPathSheet));
}

// GJPathsLayer::onPath (2.2081 0x2851b0): the page of the path that was tapped
void GJPathsLayer::onPath(int pathID)
{
	GJPathPage::create(pathID)->show();
}

// CreatorLayer::onPaths (2.2081 0x9d9d0): GJPathsLayer::create()->show()
void CreatorDestinations::showPaths()
{
	GJPathsLayer::create()->show();
}

// ----- GJPathPage (partial, see GJPathsLayer.h) -----

GJPathPage* GJPathPage::create(int pathID)
{
	auto ret = new (std::nothrow) GJPathPage();
	if (ret && ret->init(pathID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GJPathPage::init (2.2081 0x2855e0) is not ported yet: the panel geometry below is a placeholder, the
// title is GJPathsLayer::nameForPath and the icon is GJPathSprite
bool GJPathPage::init(int pathID)
{
	if (!PopupLayer::init())
		return false;
	_pathID = pathID;

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), GJPathsLayer::nameForPath(pathID));
	title->setPosition({W * 0.5f, H * 0.5f + 100.f});
	_mainLayer->addChild(title, 5);

	if (auto icon = GJPathSprite::create(pathID))
	{
		icon->setPosition({W * 0.5f, H * 0.5f});
		_mainLayer->addChild(icon, 5);
	}

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	auto close = OnlineUI::item("GJ_closeBtn_001.png", [this](Node*) { this->close(); });
	close->setSizeMult(1.6f);
	menu->addChild(close);
	close->setPosition(OnlineUI::toMenu(menu, {W * 0.5f + 150.f, H * 0.5f + 100.f}));
	return true;
}

// ----- GJPathSprite -----

ax::Sprite* GJPathSprite::create(int pathID)
{
	auto spr = Sprite::createWithSpriteFrameName(fmt::format("pathIcon_{:02d}_001.png", pathID));
	if (!spr)
		return nullptr;
	// updateState (2.2081 0x289220): unlocked = GameStatsManager item (type 12, key pathID + 5); the level is
	// floor(stat / 100) of stat pathID + 29 (a stat never written reads 0). Levels of 10 and up show shards (not ported)
	if (GameStatsManager::isItemUnlocked(12, pathID + 5))
	{
		const int level = GameStatsManager::getStat(std::to_string(pathID + 29)) / 100;
		if (level < 10)
		{
			auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), std::to_string(level));
			label->setPosition({0.f, 1.f});
			spr->addChild(label, 1);
		}
	}
	return spr;
}
