#include "DialogLayer.h"
#include "GameToolbox/rand.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEvent.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"

#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "OnlineUI.h"

USING_NS_AX;

namespace
{
	// _ftime64: time + millitm / 1000.0
	double ftimeNow()
	{
		const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
								 std::chrono::system_clock::now().time_since_epoch())
								 .count();
		return (double)(ms % 1000) / 1000.0 + (double)(ms / 1000);
	}
}

// DialogObject::create (2.2091 0x174920)
DialogObject* DialogObject::create(std::string_view character, std::string_view text, int characterFrame, float textScale,
								   bool unskippable, Color32 nameColor)
{
	auto ret = new (std::nothrow) DialogObject();
	if (!ret)
		return nullptr;
	ret->_character = character;
	ret->_text = text;
	ret->_characterFrame = characterFrame;
	ret->_textScale = textScale;
	ret->_unskippable = unskippable;
	ret->_nameColor = Color32(nameColor.r, nameColor.g, nameColor.b, 255);
	ret->autorelease();
	return ret;
}

// DialogLayer::createDialogLayer (2.2091 0x174ae0)
DialogLayer* DialogLayer::createDialogLayer(DialogObject* object, const Vector<DialogObject*>& objects, int background)
{
	auto ret = new (std::nothrow) DialogLayer();
	if (ret && ret->init(object, objects, background))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// DialogLayer::init (2.2091 0x174c40). The main layer's content size is 0x0 (the CCSize at 0x90a4c0 is built (0, 0)).
bool DialogLayer::init(DialogObject* object, const Vector<DialogObject*>& objects, int background)
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 150)))
		return false;
	if (!objects.empty())
	{
		_objects = objects;
		_hasObjects = true;
	}
	const Size win = Director::getInstance()->getCanvasSize();

	// touches: CCTouchDispatcher prio -501, swallowing (registerWithTouchDispatcher 0x5bab0)
	auto touch = PointerEventListener::create();
	_touchListener = touch;
	touch->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	// ccTouchBegan (0x175750): the first touch taps; returns true
	touch->onPointerDown = [this](PointerEvent* e) {
		if (_touchID == -1)
		{
			_touchID = e->getPointerId();
			handleDialogTap();
		}
		return true;
	};
	// ccTouchEnded (0x175780) / ccTouchCancelled
	touch->onPointerUp = [this](PointerEvent* e) {
		if (_touchID == e->getPointerId())
			_touchID = -1;
	};
	touch->onPointerCancel = touch->onPointerUp;
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch, this);

	// keyDown (0x175c80): keys 0x1b, 0x20, 0x26 (and controller 0x3e9 / 0x3f5 / 0x3f7) tap; keyBackClicked closes.
	// Escape reaches both in GD; either order ends in onClose, so here it only closes.
	auto keys = KeyboardEventListener::create();
	_keyListener = keys;
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		switch (e->getKeyCode())
		{
		case EventKeyboard::KeyCode::KEY_ESCAPE:
			e->stopPropagation();
			keyBackClicked();
			break;
		case EventKeyboard::KeyCode::KEY_SPACE:
		case EventKeyboard::KeyCode::KEY_UP_ARROW:
			e->stopPropagation();
			handleDialogTap();
			break;
		default:
			break;
		}
	};
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);

	_mainLayer = Layer::create();
	addChild(_mainLayer);
	_mainLayer->setContentSize(Size(0.f, 0.f));
	_mainLayer->setPosition(win.width * 0.5f, win.height * 0.5f);

	char name[32];
	std::snprintf(name, sizeof(name), "GJ_square%02d.png", background);
	if (auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString(name), Rect(0.f, 0.f, 80.f, 80.f)))
	{
		bg->setContentSize(Size(380.f, 100.f));
		_mainLayer->addChild(bg, -2);
	}

	_characterLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_mainLayer->addChild(_characterLabel, 2);
	_characterLabel->setAnchorPoint(Vec2(0.f, 1.f));
	_characterLabel->setPosition(Vec2(-93.f, 36.f));
	GameToolbox::limitLabelWidth(_characterLabel, 200.f, 0.5f, 0.f);

	if (auto inner = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0.f, 0.f, 80.f, 80.f)))
	{
		inner->setContentSize(Size(280.f, 80.f));
		_mainLayer->addChild(inner, -1);
		inner->setPosition(Vec2(40.f, 0.f));
		inner->setColor(Color32(0, 0, 0, 255));
		inner->setOpacity(50);
	}

	_navSprite = Sprite::createWithSpriteFrameName("GJ_chatBtn_01_001.png");
	_mainLayer->addChild(_navSprite, 3);
	_navSprite->setPosition(Vec2(0.f, -50.f));
	_navSprite->setOpacity(0);

	if (_hasObjects)
		displayNextObject();
	else
		displayDialogObject(object);
	updateNavButtonFrame();
	return true;
}

// DialogLayer::displayNextObject (0x1750b0)
void DialogLayer::displayNextObject()
{
	if (_objects.empty())
		return;
	DialogObject* next = _objects.at(0);
	next->retain();
	displayDialogObject(next);
	_objects.erase(0);
	next->release();
	updateNavButtonFrame();
}

// DialogLayer::displayDialogObject (0x175110)
void DialogLayer::displayDialogObject(DialogObject* object)
{
	_animating = true;
	_unskippable = object ? object->_unskippable : false;
	_navSprite->stopAllActions();
	_navSprite->setOpacity(0);
	if (_characterSprite)
	{
		_characterSprite->removeFromParent();
		_characterSprite = nullptr;
	}
	if (_textArea)
	{
		_textArea->_delegate = nullptr;
		_textArea->removeFromParent();
		_textArea = nullptr;
	}
	if (!object)
		return;

	_characterLabel->setString(object->_character);
	_characterLabel->setColor(object->_nameColor);

	if (object->_characterFrame > 0)
	{
		char name[32];
		std::snprintf(name, sizeof(name), "dialogIcon_%03d.png", std::min(object->_characterFrame, 56));
		_characterSprite = Sprite::create(GameToolbox::getTextureString(name));
		if (_characterSprite)
		{
			_mainLayer->addChild(_characterSprite, 2);
			_characterSprite->setPosition(Vec2(-143.f, 0.f));
		}
	}

	const float scale = object->_textScale;
	_textArea = TextArea::create(object->_text, "chatFont.fnt", 1.f, 242.f / scale, Vec2(0.f, 1.f), 20.f, false);
	_textArea->setAnchorPoint(Vec2(0.f, 0.5f));
	_textArea->setScale(scale);
	_textArea->_delegate = this;
	_mainLayer->addChild(_textArea, 3);
	_textArea->setPosition(Vec2(-92.f, 0.f));
	_textArea->fadeInCharacters(0.2f, 0.02f, false, 0);
}

// DialogLayer::updateNavButtonFrame (0x175460): GJ_chatBtn_01 while objects are left, else GJ_chatBtn_02
void DialogLayer::updateNavButtonFrame()
{
	auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(
		!_objects.empty() ? "GJ_chatBtn_01_001.png" : "GJ_chatBtn_02_001.png");
	if (frame)
		_navSprite->setSpriteFrame(frame);
}

// DialogLayer::handleDialogTap (0x1754e0, disasm): ignored for 0.2 s after animating in (unless m_handleTap, or the clock went back).
// Animating: an unskippable object ignores it, else the text shows at once (m_allShown) and the arrow appears. Done: next object, or close.
void DialogLayer::handleDialogTap()
{
	const float dt = (float)(ftimeNow() - _animateTime);
	if (_animateTime > 0.0 && dt < 0.2f && !_handleTap && dt >= 0.f)
		return;
	if (!_animating)
	{
		if (_hasObjects && !_objects.empty())
		{
			displayNextObject();
			return;
		}
		onClose();
		return;
	}
	if (_unskippable)
		return;
	_animating = false;
	if (_textArea)
	{
		_textArea->_delegate = nullptr;
		_textArea->stopAllCharacterActions();
		_textArea->stopAllCharacterActions();
		_textArea->setOpacity(255);
		_textArea->_allShown = true;
	}
	_navSprite->stopAllActions();
	_navSprite->setOpacity(255);
	updateNavButtonFrame();
}

// DialogLayer::addToMainScene (0x175660): the running scene at z max(1000, highest child z + 1). (Axmol's ImGui input
// tracker child at INT_MAX is skipped, as in popupHost.)
void DialogLayer::addToMainScene()
{
	auto scene = Director::getInstance()->getRunningScene();
	if (!scene)
		return;
	int highest = 0;
	for (auto child : scene->getChildren())
		if (int cz = child->getLocalZOrder(); cz != INT_MAX && cz > highest)
			highest = cz;
	scene->addChild(this, highest + 1 < 1000 ? 1000 : highest + 1);
}

// DialogLayer::onClose (0x1756d0): delegate->dialogClosed(this), delegate and the text's delegate cleared, keypad and
// keyboard off, removed unless m_noRemove
void DialogLayer::onClose()
{
	// (kept alive to the end of the frame: the delegate or the removal may drop the last reference mid-call)
	retain();
	autorelease();
	if (auto delegate = _delegate)
		delegate->dialogClosed(this);
	_delegate = nullptr;
	if (_textArea)
		_textArea->_delegate = nullptr;
	if (_keyListener)
		_keyListener->setEnabled(false);
	if (!_noRemove)
		removeFromParent();
}

// DialogLayer::fadeInTextFinished (0x1757c0): not animating; the arrow fades in over 0.3 s while objects are left,
// else 0.5 s
void DialogLayer::fadeInTextFinished(TextArea*)
{
	_animating = false;
	_navSprite->stopAllActions();
	_navSprite->setOpacity(0);
	_navSprite->runAction(FadeIn::create(_hasObjects && !_objects.empty() ? 0.3f : 0.5f));
}

// DialogLayer::animateInRandomSide (0x175830, disasm): r = rand() / 32767; r > 0.66 -> animateIn(2); r <= 0.33 ->
// animateIn(1); else the slide from the right (animateIn(3)'s body, inlined)
void DialogLayer::animateInRandomSide()
{
	const float r = (float)GameToolbox::crand() / 32767.0f;
	if (r > 0.66f)
		animateIn(2);
	else if (r <= 0.33f)
		animateIn(1);
	else
		animateIn(3);
}

// 2.2091 0x175a20 (disasm): m_animateTime = now; 1: scale 0.1 then EaseElasticOut(ScaleTo(0.5, 1), 0.6); 2 / 3 / 4 / 5: from (-191, y) /
// (screenRight + 190 + 1, y) / (x, screenTop + 50 + 1) / in place, EaseElasticOut(MoveTo(0.5, pos), 0.6); opacity > 0 -> 0, FadeTo(0.14) back
void DialogLayer::animateIn(int type)
{
	setVisible(true);
	_animateTime = ftimeNow();
	if (type == 1)
	{
		_mainLayer->setScale(0.1f);
		_mainLayer->runAction(EaseElasticOut::create(ScaleTo::create(0.5f, 1.0f), 0.6f));
	}
	else if (type >= 2 && type <= 5)
	{
		const Vec2 pos = _mainLayer->getPosition();
		if (type == 2)
			_mainLayer->setPosition(Vec2(-191.f, pos.y));
		else if (type == 3)
			_mainLayer->setPosition(Vec2(OnlineUI::screenRight() + 190.f + 1.f, pos.y));
		else if (type == 4)
			_mainLayer->setPosition(Vec2(pos.x, OnlineUI::screenTop() + 50.f + 1.f));
		_mainLayer->runAction(EaseElasticOut::create(MoveTo::create(0.5f, pos), 0.6f));
	}
	const float opacity = (float)getOpacity();
	if (opacity > 0.f)
	{
		setOpacity(0);
		runAction(FadeTo::create(0.14f, (uint8_t)(int)opacity));
	}
}
