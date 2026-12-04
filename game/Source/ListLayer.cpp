#include "ListLayer.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

using namespace ax;

ListLayer* ListLayer::create(Node* list, const char* title, Color32 color, Vec2 size, int mode)
{
	auto layer = new (std::nothrow) ListLayer();
	if (layer && layer->init(list, title, color, size, mode))
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// GJListLayer::init (0x38dcc0)
bool ListLayer::init(Node* list, const char* title, Color32 color, Vec2 size, int mode)
{
	if (!initWithColor(color, size.x, size.y))
		return false;

	const float width = size.x;
	const float height = size.y;
	const bool sideways = mode == 1;

	const char* bottomFrame = sideways ? "GJ_table_side_001.png" : "GJ_table_bottom_001.png";
	const char* topFrame = sideways ? "GJ_table_side_001.png" : (title ? "GJ_table_top_001.png" : "GJ_table_top02_001.png");

	auto bottom = Sprite::createWithSpriteFrameName(bottomFrame);
	bottom->setPosition({width * 0.5f, -10.f});
	addChild(bottom, 10);

	auto top = Sprite::createWithSpriteFrameName(topFrame);
	top->setPosition({width * 0.5f, (height - 5.f) + 20.f});
	top->setAnchorPoint({0.5f, 0.5f});
	addChild(top, 10);

	float sideHeight = height;
	if (sideways)
	{
		// the frame lies on its side: the two long borders are rotated side sprites, the four corners close it
		sideHeight = height - 2.f;
		top->setScaleY((width - 2.f) / top->getContentSize().height);
		top->setRotation(90.f);
		top->setPosition({width * 0.5f, (height - 14.f) + 20.f});
		bottom->setScaleY((width - 2.f) / bottom->getContentSize().height);
		bottom->setRotation(-90.f);
		bottom->setPosition({width * 0.5f, -6.f});

		struct Corner { Vec2 at; bool flipX; bool flipY; };
		const Corner corners[4] = {
			{{-5.f, height + 6.f}, false, false},
			{{width + 5.f, height + 6.f}, true, false},
			{{-5.f, -6.f}, false, true},
			{{width + 5.f, -6.f}, true, true},
		};
		for (const auto& c : corners)
		{
			auto corner = Sprite::createWithSpriteFrameName("GJ_table_corner_001.png");
			addChild(corner, 11);
			corner->setPosition(c.at);
			if (c.flipX) corner->setFlippedX(true);
			if (c.flipY) corner->setFlippedY(true);
		}
	}

	const float sideY = sideways ? 1.f : 0.f;
	auto left = Sprite::createWithSpriteFrameName("GJ_table_side_001.png");
	left->setAnchorPoint({0.f, 0.f});
	addChild(left, 9);
	left->setPosition({-20.f, sideY});
	left->setScaleY(sideHeight / left->getContentSize().height);

	auto right = Sprite::createWithSpriteFrameName("GJ_table_side_001.png");
	right->setAnchorPoint({1.f, 0.f});
	addChild(right, 9);
	right->setPosition({width + 20.f, sideY});
	right->setScaleY(left->getScaleY());
	right->setFlippedX(true);

	if (title)
	{
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title, TextHAlignment::CENTER);
		addChild(label, 11);
		GameToolbox::limitLabelWidth(label, 280.f, 0.8f, 0.f);
		label->setPosition(top->getPosition() + Vec2(0.f, 3.f));
	}

	if (list)
	{
		// (an Axmol list view needs its size and place given: GD's BoomListView carries its own)
		list->setContentSize(size);
		list->setPosition(size * 0.5f);
		addChild(list, 6);
		list->setTag(9);
	}
	return true;
}
