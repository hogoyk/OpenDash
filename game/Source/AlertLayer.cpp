#include "AlertLayer.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "TextArea.h"
#include "axmol/2d/ClippingRectangleNode.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

bool AlertLayer::init(std::string_view title, std::string_view desc, std::string_view btn1Str, std::string_view btn2Str, float width,
					  std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback, bool scroll, float height)
{
	if (!PopupLayer::init())
		return false;

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	float boxH;
	TextArea* text = nullptr;

	if (!scroll)
	{
		// FLAlertLayer::init 0x5aa1e: chatFont, (width - 60) * 1.1 / text scale (1 here), line height 20; box = text + 120, at least 140
		text = TextArea::create(desc, "chatFont.fnt", 1.f, (width - 60.f) * 1.1f, {0.5f, 0.5f}, 20.f);
		_mainLayer->addChild(text, 3);
		boxH = std::max(140.f, text->getContentSize().height + 120.f);
	}
	else
	{
		// 0x5aaed: the text (wrapped to (370 - 60) * 1.1 / 0.8, drawn at 0.8) in a 370 x 180 drag view
		boxH = height;
		text = TextArea::create(desc, "chatFont.fnt", 1.f, (370.f - 60.f) * 1.1f / 0.8f, {0.5f, 1.f}, 20.f);
		text->setAnchorPoint({0.5f, 0.5f});
		text->setScale(0.8f);
		const float half = text->getContentSize().height * 0.5f + 10.f;
		const float range = std::max(half * 1.2f, 180.f * 0.5f - 20.f);
		auto clip = ClippingRectangleNode::create(Rect(W * 0.5f - 185.f, H * 0.5f - 90.f, 370.f, 180.f));
		_mainLayer->addChild(clip, 10);
		auto shade = LayerColor::create(Color32(0, 0, 0, 50), 370.f, 180.f);
		shade->setPosition({W * 0.5f - 185.f, H * 0.5f - 90.f});
		clip->addChild(shade, -2);
		auto content = Node::create();
		clip->addChild(content, -1);
		content->addChild(text);
		text->setPosition({W * 0.5f, H * 0.5f});
		const float lo = -(half * 0.5f);
		content->setPosition({0.f, lo});
		// ScrollingLayer::ccTouchMoved (:62604-62646): vertical drag clamped to [lo, lo + range]
		auto drag = PointerEventListener::create();
		auto lastY = std::make_shared<float>(0.f);
		auto active = std::make_shared<bool>(false);
		drag->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
		drag->onPointerDown = [=](PointerEvent* e) {
			const Vec2 p = e->getLocation();
			if (!Rect(W * 0.5f - 185.f, H * 0.5f - 90.f, 370.f, 180.f).containsPoint(p))
				return false;
			*active = true;
			*lastY = p.y;
			return true;
		};
		drag->onPointerMove = [=](PointerEvent* e) {
			if (!*active)
				return;
			const float y = e->getLocation().y;
			const float ny = std::min(std::max(content->getPositionY() + (y - *lastY), lo), lo + range);
			content->setPositionY(ny);
			*lastY = y;
		};
		drag->onPointerUp = [=](PointerEvent*) { *active = false; };
		_eventDispatcher->addEventListenerWithSceneGraphPriority(drag, this);
	}

	const float boxBottom = (H - boxH) * 0.5f;

	// panel: square01_001.png (94 x 94 cap rect) at the centre, z 1
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square01_001.png"), Rect(0, 0, 94, 94));
	box->setContentSize({width, boxH});
	_mainLayer->addChild(box, 1);
	box->setPosition({W * 0.5f, H * 0.5f});

	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	titleLabel->setAnchorPoint({0.5f, 1.f});
	titleLabel->setPosition({W * 0.5f, boxBottom + boxH - 15.f});
	_mainLayer->addChild(titleLabel, 3);
	titleLabel->setScale(0.9f);

	if (!scroll)
	{
		text->setAnchorPoint({0.5f, 0.5f});
		text->setPosition({W * 0.5f, boxBottom + boxH * 0.5f + 5.f});
	}

	// buttons (:41697-41737; PC 2.2081 FLAlertLayer::init 0x52533): ButtonSprite::create(caption, 90, 0, 1, false,
	// goldFont, GJ_button_01, 0) - the label shrinks to 90 wide; padding min((width - widths) / 2, 15), 30 above the bottom
	auto button = [](std::string_view caption) {
		return ButtonSprite::create(caption, 90, 0, 1.f, false, GameToolbox::getTextureString("goldFont.fnt"),
									GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
	};
	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 2);
	_buttonMenu = menu;
	auto cb1 = btn1Callback ? btn1Callback : [this](Node*) { close(); };
	_btn1 = MenuItemSpriteExtra::create(button(btn1Str), cb1);
	fitItemToScaledSprite(_btn1);
	menu->addChild(_btn1);
	float totalW = _btn1->getContentSize().width;
	if (!btn2Str.empty())
	{
		auto cb2 = btn2Callback ? btn2Callback : [this](Node*) { close(); };
		_btn2 = MenuItemSpriteExtra::create(button(btn2Str), cb2);
		fitItemToScaledSprite(_btn2);
		menu->addChild(_btn2);
		totalW += _btn2->getContentSize().width;
		menu->alignItemsHorizontallyWithPadding(std::min((width - totalW) * 0.5f, 15.f));
	}
	menu->setPosition({W * 0.5f, boxBottom + 30.f});
	return true;
}

// the one construction path: new, init, autorelease (the plain and the scrolling alert differ only in init's last two arguments)
AlertLayer* AlertLayer::build(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, float width,
							  std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback, bool scroll, float height)
{
	AlertLayer* alert = new (std::nothrow) AlertLayer();
	if (alert && alert->init(title, desc, btn1, btn2, width, std::move(btn1Callback), std::move(btn2Callback), scroll, height))
	{
		alert->autorelease();
		return alert;
	}
	AX_SAFE_DELETE(alert);
	return nullptr;
}

AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, float width,
							   std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback)
{
	return build(title, desc, btn1, btn2, width, std::move(btn1Callback), std::move(btn2Callback), false, 0.f);
}

AlertLayer* AlertLayer::createScrolling(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2,
										float width, float height, std::function<void(Node*)> btn1Callback,
										std::function<void(Node*)> btn2Callback)
{
	return build(title, desc, btn1, btn2, width, std::move(btn1Callback), std::move(btn2Callback), true, height);
}

// FLAlertLayer::create(target, title, desc, btn1, btn2) uses width 250 (:41861)
AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2,
							   std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback)
{
	return build(title, desc, btn1, btn2, 250.f, std::move(btn1Callback), std::move(btn2Callback), false, 0.f);
}

AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc, std::string_view btn1, float width,
							   std::function<void(Node*)> btn1Callback)
{
	return build(title, desc, btn1, {}, width, std::move(btn1Callback), nullptr, false, 0.f);
}

AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc, std::string_view btn1,
							   std::function<void(Node*)> btn1Callback)
{
	return build(title, desc, btn1, {}, 250.f, std::move(btn1Callback), nullptr, false, 0.f);
}

AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc, float width)
{
	return build(title, desc, "OK", {}, width, nullptr, nullptr, false, 0.f);
}

AlertLayer* AlertLayer::create(std::string_view title, std::string_view desc)
{
	return build(title, desc, "OK", {}, 250.f, nullptr, nullptr, false, 0.f);
}

void AlertLayer::onKeyBack()
{
	if (_btn1) _btn1->activate();
	else close();
}

void AlertLayer::setBtn1Callback(std::function<void(Node*)> btn1Callback)
{
	_btn1->setCallback(btn1Callback);
}

void AlertLayer::setBtn2Callback(std::function<void(Node*)> btn2Callback)
{
	if (_btn2) _btn2->setCallback(btn2Callback);
}
