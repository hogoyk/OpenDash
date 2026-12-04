#include "InfoAlertButton.h"

#include "AlertLayer.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/Sprite.h"

USING_NS_AX;

MenuItemSpriteExtra* InfoAlertButton::create(const std::string& title, const std::string& desc, float scale, bool scrolling,
	float height, float /*textScale*/)
{
	auto sprite = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	sprite->setScale(scale);
	return MenuItemSpriteExtra::create(sprite, [title, desc, scrolling, height](Node*) {
		if (scrolling)
			AlertLayer::createScrolling(title, desc, "OK", "", 430.f, height, nullptr, nullptr)->show();
		else
			AlertLayer::create(title, desc, "OK", 430.f, nullptr)->show();   // (textScale != 1 is not ported: AlertLayer has no such argument)
	});
}
