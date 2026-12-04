#include "PopupLayer.h"
#include <algorithm>
#include <climits>
#include "PlayLayer.h"
#include "UILayer.h"

#include <axmol/2d/ActionEase.h>
#include <axmol/2d/ActionInterval.h>
#include <axmol/base/Director.h>
#include "GameManager.h"
#include <axmol/base/EventDispatcher.h>
#include <axmol/base/PointerEventListener.h>
#include <axmol/base/PointerEvent.h>
#include <axmol/2d/Menu.h>
#include "GameToolbox/nodes.h"
#include "GameToolbox/log.h"
#include "GameToolbox/keyboard.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/base/KeyboardEvent.h"

USING_NS_AX;

// CCScene::getHighestChildZ + 1, at least 105 (FLAlertLayer::show 0x5b8a0). Axmol's ImGui input tracker sits in every scene
// at INT_MAX: it is skipped, or the z would overflow.
static int popupZOrder(Node* host)
{
	int highest = 0;
	for (Node* child : host->getChildren())
	{
		const int z = child->getLocalZOrder();
		if (z != INT_MAX) highest = std::max(highest, z);
	}
	return std::max(105, highest + 1);
}

Node* popupHost(int* zOut)
{
	Scene* scene = Director::getInstance()->getRunningScene();
	Node* host = scene;
	// a level's camera scrolls the scene, so its popups go in the HUD; the editor hides that layer and uses the scene
	PlayLayer* pl = PlayLayer::getInstance();
	if (pl && pl->getScene() == scene && pl->m_pHudLayer && !pl->isEditor())
		host = pl->m_pHudLayer;
	if (zOut) *zOut = popupZOrder(host);
	return host;
}

// FLAlertLayer::show (2.2091 0x5b8a0): added to m_scene (else the running scene) at the highest z + 1; the shade fades in over
// 0.14 s and the box scales in with EaseElasticOut(0.6), unless Fast Menu (gv 0168) is on
void PopupLayer::show(Transitions transitions)
{
	int z = 0;
	Node* host = popupHost(&z);
	if (_scene)
	{
		host = _scene;
		z = popupZOrder(host);
	}
	host->addChild(this, z);

	if (_noElasticity)
	{
		setOpacity(_shade);
	}
	else
	{
		setOpacity(0);
		if (transitions != kNone)
		{
			_mainLayer->setScale(0.1f);
			_mainLayer->runAction(EaseElasticOut::create(ScaleTo::create(0.5f, 1.f), 0.6f));
		}
		runAction(FadeTo::create(0.14f, _shade));
	}

	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode code, Event*) {
		if (code == EventKeyboard::KeyCode::KEY_BACK) onKeyBack();
	});
}

// FLAlertLayer::init (2.2091 0x5a720): the shade colour layer (black), Fast Menu (gv 0168) -> m_noElasticity, an empty layer
// for the box (m_mainLayer). GD's touch priority swallow is a pointer listener that takes every hit here.
bool PopupLayer::init()
{
	if (!initWithColor(Color32(0, 0, 0, 106))) return false;
	_noElasticity = GameManager::getInstance()->getGameVariable("0168");

	_mainLayer = Layer::create();
	addChild(_mainLayer);

	auto blocker = PointerEventListener::create();
	blocker->setEnabled(true);
	blocker->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	blocker->onPointerDown = [](PointerEvent*) { return true; };
	_blockListener = blocker;
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, this);

	setup();
	return true;
}

// FLAlertLayer::keyBackClicked (0x5b550)
void PopupLayer::keyBackClicked()
{
	onKeyBack();
}

// leaves on the next update, its listeners first
void PopupLayer::close()
{
	runAction(Sequence::create(DelayTime::create(0), CallFunc::create([this] {
		Director::getInstance()->getEventDispatcher()->removeEventListenersForTarget(this);
		removeFromParent();
	}), nullptr));
}
