#pragma once

#include <string>
#include <vector>

#include "axmol/math/Vec2.h"
#include "axmol/base/Types.h"
#include <functional>
#include <string_view>

class MenuItemSpriteExtra;

namespace ax
{
	class Node;
	class Menu;
	class Sprite;
}

class GDTextInput;

// Shared pieces of GD's online screens (LevelSearchLayer, LevelBrowserLayer, LevelInfoLayer).
namespace OnlineUI
{
	// CCDirector::getScreenLeft/Right/Top/Bottom
	float screenLeft();
	float screenRight();
	float screenTop();
	float screenBottom();

	// GJ_gradientBG.png (colour (0,102,255)) and the two GJ_sideArt_001.png corners; returns the gradient sprite
	ax::Sprite* addBackground(ax::Node* parent, int gradientZ);

	// CCMenuItemSpriteExtra::create: the item takes the sprite's SCALED size, so pre-scaled sprites lay out like GD's.
	MenuItemSpriteExtra* item(ax::Node* sprite, std::function<void(ax::Node*)> callback);
	MenuItemSpriteExtra* item(std::string_view frame, std::function<void(ax::Node*)> callback);

	// A server user's icon (GJUserScore iconType 0..8, id, colours, glow) as GD's comment / score cells draw it
	// (SimplePlayer); origin = the icon's centre.
	ax::Node* createPlayerIcon(int iconType, int iconID, int color1, int color2, bool glow);

	// FUN_140070750 (2.209): the social screens' text field: CCTextInputNode(w, h, placeholder, 24, "chatFont.fnt"),
	// label scale 0.7, width w - 8, placeholder colour (195,108,65)
	GDTextInput* textField(float width, float height, std::string_view placeholder, int charLimit);

	// A point in world space expressed in the menu's space (CCNode::convertToNodeSpace).
	ax::Vec2 toMenu(ax::Menu* menu, ax::Vec2 world);

	// GameToolbox::alignItemsHorisontally (gd-ida-decomp.cpp:42056): one row centred on origin, `padding` apart
	void alignItemsHorisontally(const std::vector<ax::Node*>& items, float padding, ax::Vec2 origin);

	// True while a PopupLayer is up in the running scene: the screen's own Escape handler must leave the key to it.
	bool isPopupOpen();

	// GameLevelManager's persisted search-filter dictionary ("star_filter", "Diff3", ...), kept in the GameManager save
	bool getBoolForKey(const std::string& key);
	void setBoolForKey(bool value, const std::string& key);
	int getIntForKey(const std::string& key);
	void setIntForKey(int value, const std::string& key);
}
