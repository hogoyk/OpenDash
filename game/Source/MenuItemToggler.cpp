#include "MenuItemToggler.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"

USING_NS_AX;

void fitItemToScaledSprite(MenuItemSpriteExtra* item)
{
	Node* spr = item->getSprite();
	const Size size(spr->getContentSize().width * spr->getScaleX(), spr->getContentSize().height * spr->getScaleY());
	item->setContentSize(size);
	spr->setPosition(Vec2(size.width, size.height) * 0.5f);
}

MenuItemToggler* MenuItemToggler::create(Node* offSprite, Node* onSprite, std::function<void(MenuItemToggler*)> callback)
{
	auto ret = new (std::nothrow) MenuItemToggler();
	if (ret && ret->init(offSprite, onSprite, callback))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// CCMenuItemToggler::init: off button -> normalTouch (turns on), on button -> selectedTouch (turns off)
bool MenuItemToggler::init(Node* offSprite, Node* onSprite, std::function<void(MenuItemToggler*)> callback)
{
	if (!MenuItem::initWithCallback(nullptr))
		return false;
	_togglerCallback = callback;
	_offButton = MenuItemSpriteExtra::create(offSprite, [this](Node*) { if (!_dontToggle) toggle(true); });
	_onButton = MenuItemSpriteExtra::create(onSprite, [this](Node*) { if (!_dontToggle) toggle(false); });
	fitItemToScaledSprite(_offButton);
	fitItemToScaledSprite(_onButton);
	addChild(_offButton);
	addChild(_onButton);
	_dontToggle = false;
	toggle(false);
	return true;
}

// CCMenuItemToggler::toggle: show the active button, take its size, centre both children in it
void MenuItemToggler::toggle(bool on)
{
	_toggled = on;
	_offButton->setVisible(!on);
	_onButton->setVisible(on);
	const Size size = activeItem()->getContentSize();
	setContentSize(size);
	const Vec2 centre(size.width * 0.5f, size.height * 0.5f);
	_offButton->setPosition(centre);
	_onButton->setPosition(centre);
}

MenuItemSpriteExtra* MenuItemToggler::activeItem() const { return _toggled ? _onButton : _offButton; }

// CCMenuItemToggler::setSizeMult sets it on both children (the toggler's own stays 0 -> GDMenu's 1.2x)
void MenuItemToggler::setSizeMult(float mult)
{
	_offButton->setSizeMult(mult);
	_onButton->setSizeMult(mult);
	toggle(_toggled);
}

void MenuItemToggler::activate()
{
	if (!_enabled)
		return;
	if (_togglerCallback)
		_togglerCallback(this);
	activeItem()->activate();
}

void MenuItemToggler::selected()
{
	MenuItem::selected();
	activeItem()->selected();
}

void MenuItemToggler::unselected()
{
	MenuItem::unselected();
	activeItem()->unselected();
}

MenuItemToggler* createToggleButton(std::string_view text, std::function<void(MenuItemToggler*)> callback, bool toggled,
									Menu* menu, Vec2 pos, Node* labelParent, float checkScale, float labelScale,
									float labelWidth, Vec2 offset, std::string_view font, bool labelAbove, Label** outLabel)
{
	auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	on->setScale(checkScale);
	off->setScale(checkScale);
	auto toggler = MenuItemToggler::create(off, on, callback);
	toggler->toggle(toggled);
	menu->addChild(toggler);
	// pos is in the menu's parent space (CCNode::convertToNodeSpace(menu, pos))
	toggler->setPosition(menu->convertToNodeSpace(menu->getParent()->convertToWorldSpace(pos)));
	toggler->setSizeMult(1.5f);

	auto label = Label::createWithBMFont(GameToolbox::getTextureString(std::string(font)), text);
	labelParent->addChild(label);
	const Size check = on->getContentSize();
	if (labelAbove)
	{
		label->setAnchorPoint({0.5f, 0.f});
		label->setPosition(pos + Vec2(offset.x, offset.y + check.height * 0.5f * checkScale));
	}
	else
	{
		label->setAnchorPoint({0.f, 0.5f});
		label->setPosition(pos + Vec2(offset.x + check.width * 0.5f * checkScale, offset.y));
	}
	GameToolbox::limitLabelWidth(label, labelWidth, labelScale, 0.f);
	if (outLabel) *outLabel = label;
	return toggler;
}
