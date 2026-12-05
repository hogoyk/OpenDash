#include "MenuItemSpriteExtra.h"
#include "axmol/base/RefPtr.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/ActionEase.h"
#include "GameToolbox/audio.h"
#include <cmath>

USING_NS_AX;

namespace
{
	// GD init 0x48940 sets m_scaleMultiplier 1.26; the constructor 0x48740 sets m_unselectedDuration 0.4
	constexpr float kDefaultScaleMultiplier = 1.26f;
	constexpr float kReleaseDuration = 0.4f;

	// selected / unselected (0x48bb0 / 0x48e00) stop tag 0 and start the new action with tag 0, so a quick
	// re-press retargets from the current state without touching other actions
	void restartTagged(Node* node, Action* action)
	{
		node->stopActionByTag(0);
		action->setTag(0);
		node->runAction(action);
	}

	Action* bounceScale(float duration, float scale)
	{
		return EaseBounceOut::create(ScaleTo::create(duration, scale));
	}
}

MenuItemSpriteExtra::MenuItemSpriteExtra(std::string_view spriteStr, Node* sprNode, std::function<void(Node*)> callback)
{
	if (!spriteStr.empty())
		m_pSprite = Sprite::createWithSpriteFrameName(spriteStr);
	else
		m_pSprite = sprNode ? sprNode : Sprite::createWithSpriteFrameName("GJ_newBtn_001.png");

	const float baseScale = m_pSprite ? m_pSprite->getScale() : 1.f;
	m_fScaleMult = kDefaultScaleMultiplier;
	m_fUnselectedScale = baseScale;
	m_fSelectedScale = baseScale * m_fScaleMult;
	m_fAnimDuration = 0.3f;
	m_fCallback = std::move(callback);
}

// CCMenuItemSpriteExtra::init @ 0x48940
bool MenuItemSpriteExtra::init()
{
	if (!initWithNormalSprite(m_pSprite, m_pSprite, m_pSprite, nullptr))
		return false;

	// the item is the image's SCALED size, the image centred in it
	m_pSprite->setAnchorPoint(Vec2(0.5f, 0.5f));
	const Size content = m_pSprite->getContentSize();
	const Size itemSize(content.width * std::fabs(m_pSprite->getScaleX()),
						content.height * std::fabs(m_pSprite->getScaleY()));
	setContentSize(itemSize);
	m_pSprite->setPosition(itemSize * 0.5f);
	return true;
}

// CCMenuItemSpriteExtra::selected @ 0x48bb0
void MenuItemSpriteExtra::selected()
{
	MenuItemSprite::selected();

	if (!_selectSound.empty())
		GameToolbox::playEffect(_selectSound, _soundVolume);

	if (_colorEnabled && getNormalImage())
	{
		const auto grey = static_cast<uint8_t>(static_cast<int>(_colorDip * 255.f));
		getNormalImage()->setColor(Color32(grey, grey, grey));
	}

	if (!_animationEnabled)
	{
	}
	else if (_altAnim)
	{
		restartTagged(m_pSprite, EaseInOut::create(MoveTo::create(m_fAnimDuration, _offsetPos), 1.5f));
	}
	else if (_gdItemScale)
	{
		restartTagged(this, bounceScale(m_fAnimDuration, m_fUnselectedScale * m_fScaleMult));
	}
	else
	{
		restartTagged(m_pSprite, bounceScale(m_fAnimDuration, m_fSelectedScale));
	}
}

// CCMenuItemSpriteExtra::unselected @ 0x48e00
void MenuItemSpriteExtra::unselected()
{
	MenuItemSprite::unselected();

	if (_colorEnabled && getNormalImage())
		getNormalImage()->setColor(Color32::white);

	if (!_animationEnabled)
	{
	}
	else if (_altAnim)
	{
		restartTagged(m_pSprite, EaseInOut::create(MoveTo::create(m_fAnimDuration, _startPos), 2.0f));
	}
	else if (_gdItemScale)
	{
		restartTagged(this, bounceScale(kReleaseDuration, m_fUnselectedScale));
	}
	else
	{
		restartTagged(m_pSprite, bounceScale(kReleaseDuration, m_fUnselectedScale));
	}
}

// CCMenuItemSpriteExtra::activate @ 0x48aa0
void MenuItemSpriteExtra::activate()
{
	if (_gdItemScale)
	{
		stopAllActions();
		if (!_altAnim)
			setScale(m_fUnselectedScale);
	}
	else
	{
		m_pSprite->stopAllActions();
		if (_altAnim)
			m_pSprite->setPosition(_startPos);
		else
			m_pSprite->setScale(m_fUnselectedScale);
	}

	if (!_activateSound.empty())
		GameToolbox::playEffect(_activateSound, _soundVolume);

	// the callback may remove the button, so hold it across both calls
	RefPtr<MenuItemSpriteExtra> keepAlive(this);
	if (m_fCallback)
		m_fCallback(this);
	// CCMenuItem::activate: the target + selector (GD setTarget) when one is set
	MenuItemSprite::activate();
}

void MenuItemSpriteExtra::setScale(float s)
{
	if (_gdItemScale)
	{
		MenuItemSprite::setScale(s);
		return;
	}
	m_fUnselectedScale = s;
	m_fSelectedScale = s * m_fScaleMult;
	m_pSprite->setScale(s);
}

void MenuItemSpriteExtra::setScaleMultiplier(float mult)
{
	m_fScaleMult = mult;
	m_fSelectedScale = m_fUnselectedScale * mult;
}

void MenuItemSpriteExtra::setDestination(Vec2 dest)
{
	_altAnim = true;
	_startPos = m_pSprite->getPosition();
	_offsetPos = _startPos + dest;
}

void MenuItemSpriteExtra::setNormalImage(Node* image)
{
	MenuItemSprite::setNormalImage(image);
	m_pSprite = image;
}

void MenuItemSpriteExtra::setCallback(std::function<void(Node*)> callback)
{
	m_fCallback = std::move(callback);
}

void MenuItemSpriteExtra::setSpriteFrame(std::string_view frame)
{
	if (auto* sprite = dynamic_cast<Sprite*>(m_pSprite))
		sprite->setSpriteFrame(frame);
}

Node* MenuItemSpriteExtra::getSprite()
{
	return m_pSprite;
}

MenuItemSpriteExtra* MenuItemSpriteExtra::create(std::string_view sprite, std::function<void(Node*)> callback)
{
	auto* item = new (std::nothrow) MenuItemSpriteExtra(sprite, nullptr, std::move(callback));
	if (item && item->init())
	{
		item->autorelease();
		return item;
	}
	AX_SAFE_DELETE(item);
	return nullptr;
}

MenuItemSpriteExtra* MenuItemSpriteExtra::create(Node* sprite, std::function<void(Node*)> callback)
{
	auto* item = new (std::nothrow) MenuItemSpriteExtra("", sprite, std::move(callback));
	if (item && item->init())
	{
		item->autorelease();
		return item;
	}
	AX_SAFE_DELETE(item);
	return nullptr;
}
