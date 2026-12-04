#include "DropDownLayer.h"
#include "axmol/base/Director.h"
#include "GameManager.h"
#include "axmol/2d/Menu.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "ListLayer.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "GameToolbox/keyboard.h"

USING_NS_AX;

DropDownLayer* DropDownLayer::create(Node* scrollLayer, const char* label, float height)
{
	DropDownLayer* layer = new (std::nothrow) DropDownLayer();
	if (layer && layer->init(scrollLayer, label, height))
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// GJDropDownLayer::init (2.2091 0x35f960): a black shade (alpha 125), the main layer parked at (0, winH) until showLayer
// slides it to (0, 0), the list layer 356 wide, the back arrow menu at z 10 and the two chains behind the list
bool DropDownLayer::init(Node* scrollLayer, const char* label, float height)
{
	if (!initWithColor(Color32(0, 0, 0, 125)))
		return false;

	const Size win = Director::getInstance()->getVisibleSize();

	_dropLayer = Layer::create();
	addChild(_dropLayer);
	_endPosition = Vec2(0.f, 0.f);
	_startPosition = Vec2(0.f, win.height);
	_dropLayer->setPosition(_startPosition);

	ListLayer* list = ListLayer::create(scrollLayer, label, Color32(0, 0, 0, 180), Vec2(356.f, height));
	list->setPosition(Vec2((win.width - 356.f) * 0.5f, ((win.height - height) * 0.5f - 10.f) + 5.f));
	_dropLayer->addChild(list);

	_backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), [this](Node*) { hideLayer(); });
	_backBtn->setSizeMult(1.6f);
	_backMenu = GDMenu::createWithItems({_backBtn});
	_backMenu->setPosition(Vec2(24.f, win.height - 23.f));
	_dropLayer->addChild(_backMenu, 10);

	// the chains hang from the top of the screen down to the list: y = height + list y + 12, anchored at their bottom
	const float chainY = (height + list->getPositionY()) + 12.f;
	const float chainX[2] = {win.width * 0.5f - 156.f, win.width * 0.5f + 156.f};
	for (int i = 0; i < 2; i++)
	{
		Sprite* chain = Sprite::createWithSpriteFrameName("chain_01_001.png");
		_dropLayer->addChild(chain, -1);
		chain->setAnchorPoint(Vec2(0.5f, 0.f));
		chain->setPosition(Vec2(chainX[i], chainY));
		chain->setTag(i);
	}

	customSetup();

	// the layer swallows every press (GD: a forced touch priority)
	auto swallow = PointerEventListener::create();
	swallow->setEnabled(true);
	swallow->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	swallow->onPointerDown = [](PointerEvent*) { return true; };
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, this);

	return true;
}

// GJDropDownLayer::showLayer (0x35fe40): the main layer slides to its end position over 0.5 s (EaseInOut 2) while the shade
// fades 0 -> 125; Fast Menu (gv 0168) places both at once
void DropDownLayer::showLayer(bool attachToScene, bool bounce)
{
	_dropLayer->stopAllActions();
	setVisible(true);

	if (attachToScene)
		Director::getInstance()->getRunningScene()->addChild(this, 100);

	if (GameManager::getInstance()->getGameVariable("0168"))
	{
		_dropLayer->setPosition(_endPosition);
		setOpacity(125);
	}
	else
	{
		if (bounce)
			_dropLayer->runAction(EaseBounceOut::create(MoveTo::create(1.f, _endPosition)));
		else
			_dropLayer->runAction(EaseInOut::create(MoveTo::create(0.5f, _endPosition), 2.f));
		setOpacity(0);
		runAction(FadeTo::create(0.5f, 125));
	}

	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*)
	{
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE) hideLayer();
	});
}

// GJDropDownLayer::keyBackClicked -> exitLayer
void DropDownLayer::keyBackClicked()
{
	hideLayer();
}

// GJDropDownLayer::hideLayer (0x35ff90) + layerHidden (0x3600e0): the main layer slides back to its start position and the
// shade fades out, then the layer is removed; Fast Menu (gv 0168) does it at once
void DropDownLayer::hideLayer()
{
	_dropLayer->stopAllActions();
	auto remove = CallFunc::create([this]()
	{
		Director::getInstance()->getEventDispatcher()->removeEventListenersForTarget(this);
		removeFromParent();
	});

	if (GameManager::getInstance()->getGameVariable("0168"))
	{
		_dropLayer->setPosition(_startPosition);
		setOpacity(0);
		runAction(remove);
		return;
	}
	_dropLayer->runAction(Sequence::create(EaseInOut::create(MoveTo::create(0.5f, _startPosition), 2.f), remove, nullptr));
	runAction(FadeTo::create(0.5f, 0));
}

void DropDownLayer::hideBackButton()
{
	_backBtn->setEnabled(false);
	_backBtn->setVisible(false);
}
