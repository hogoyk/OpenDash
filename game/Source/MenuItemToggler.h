#pragma once

#include <functional>
#include <string_view>

#include "axmol/2d/MenuItem.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
	class Sprite;
}
class MenuItemSpriteExtra;

// CCMenuItemToggler (gd-ida-decomp.cpp): "off" / "on" CCMenuItemSpriteExtra children, only the active one visible. A
// click runs the toggler's callback first (it still sees the OLD state), then the child's, which flips unless locked.
class MenuItemToggler : public ax::MenuItem
{
public:
	static MenuItemToggler* create(ax::Node* offSprite, ax::Node* onSprite, std::function<void(MenuItemToggler*)> callback);

	void toggle(bool on);
	bool isToggled() const { return _toggled; }
	MenuItemSpriteExtra* activeItem() const;
	void setSizeMult(float mult);

	void activate() override;
	void selected() override;
	void unselected() override;

	MenuItemSpriteExtra* _offButton = nullptr;   // +300
	MenuItemSpriteExtra* _onButton = nullptr;    // +304
	bool _toggled = false;                       // +308
	bool _dontToggle = false;                    // +309

private:
	bool init(ax::Node* offSprite, ax::Node* onSprite, std::function<void(MenuItemToggler*)> callback);
	std::function<void(MenuItemToggler*)> _togglerCallback;

};

// GameToolbox::createToggleButton (gd-ida-decomp.cpp :237-316): a GJ_checkOff/On toggler in `menu` at `pos` (menu's
// parent space), touch area x1.5, plus a label in `labelParent` at pos + offset + half the check's width.
MenuItemToggler* createToggleButton(std::string_view text, std::function<void(MenuItemToggler*)> callback, bool toggled,
									ax::Menu* menu, ax::Vec2 pos, ax::Node* labelParent, float checkScale,
									float labelScale, float labelWidth, ax::Vec2 offset, std::string_view font,
									bool labelAbove, ax::Label** outLabel = nullptr);

// CCMenuItemSpriteExtra::init sizes the item to the sprite's SCALED size; OpenDash's MenuItemSpriteExtra
// uses the unscaled one, which only differs for pre-scaled sprites - fix one up to GD's.
void fitItemToScaledSprite(MenuItemSpriteExtra* item);
