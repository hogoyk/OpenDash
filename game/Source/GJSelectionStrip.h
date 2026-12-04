#pragma once
// GD's GJSelectionStrip (2.2091 create 0x3a8e00): the row under a list with a select-all button, the "(n)" count and the
// buttons that only show while something is selected. Used by LevelBrowserLayer and AutoBackupPopup.
#include <functional>
#include <string>
#include <vector>

#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "fmt/format.h"

class GJSelectionStrip
{
public:
	// the object is owned by the layer; every node lives in menu / parent
	GJSelectionStrip(ax::Menu* menu, ax::Node* parent, const ax::Vec2& origin, float scale, std::function<void(ax::Node*)> selectAll)
		: _menu(menu), _parent(parent), _origin(origin), _scale(scale)
	{
		addButton("threadBtn_selectAll_001.png", 0.f, std::move(selectAll), 1.4f);
	}

	// 0x3a8fe0: sprite at the strip's scale, x past the origin, size mult
	MenuItemSpriteExtra* addButton(const char* frame, float x, std::function<void(ax::Node*)> cb, float sizeMult)
	{
		auto spr = ax::Sprite::createWithSpriteFrameName(frame);
		spr->setScale(_scale);
		auto item = OnlineUI::item(spr, std::move(cb));
		item->setSizeMult(sizeMult);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, _parent->convertToWorldSpace(_origin + ax::Vec2(x, 0.f))));
		return item;
	}
	// the buttons of +0x180: hidden while nothing is selected
	void addSelectionButton(MenuItemSpriteExtra* item) { _buttons.push_back(item); }

	// 0x3a90f0: the count label, bigFont scale 0.4
	void addCountLabel(float x, int z)
	{
		_count = ax::Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "");
		_count->setScale(0.4f);
		_count->setPosition(_origin + ax::Vec2(x, 0.f));
		_parent->addChild(_count, z);
	}

	// 0x3a91a0
	void update(int selected)
	{
		if (_count)
		{
			_count->setVisible(selected > 0);
			_count->setString(fmt::format("({})", selected));
		}
		for (auto* b : _buttons) b->setVisible(selected > 0);
	}

private:
	ax::Menu* _menu;
	ax::Node* _parent;
	ax::Vec2 _origin;
	float _scale;
	ax::Label* _count = nullptr;
	std::vector<MenuItemSpriteExtra*> _buttons;
};
