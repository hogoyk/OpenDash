#pragma once

// GD calls Jukebox's screens make, in OpenDash's classes.

#include <functional>
#include <string_view>

#include "AlertLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"

namespace jukebox::ui
{

// FLAlertLayer::create(title, desc, btn) = FLAlertLayer::create(nullptr, title, desc, btn, nullptr, 300)
inline AlertLayer* alert(std::string_view title, std::string_view desc, std::string_view btn = "Ok")
{
	return AlertLayer::create(title, desc, btn, 300.f, nullptr);
}

// CCMenuItemSpriteExtra::create(sprite, target, selector): the item takes the sprite's scaled size
inline MenuItemSpriteExtra* button(ax::Node* sprite, std::function<void()> cb)
{
	return OnlineUI::item(sprite, [cb = std::move(cb)](ax::Node*) {
		if (cb)
			cb();
	});
}

}  // namespace jukebox::ui
