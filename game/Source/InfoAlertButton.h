#pragma once

#include <string>

class MenuItemSpriteExtra;

// GD InfoAlertButton (2.209 create 0x3cab70, activate 0x3cad70): a GJ_infoIcon_001 item whose press shows FLAlertLayer(title, desc,
// "OK", width 430); `scrolling` = the scrolling alert of height `height` (FLAlertLayer +0x24c / +0x248).
namespace InfoAlertButton
{
	MenuItemSpriteExtra* create(const std::string& title, const std::string& desc, float scale, bool scrolling = false,
		float height = 0.f, float textScale = 1.f);
}
