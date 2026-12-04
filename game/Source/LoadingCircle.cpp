#include "LoadingCircle.h"

#include "GameToolbox/log.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/conv.h"

// the tag of the circle's fade-in, which fadeAndRemove cuts short
static constexpr int kFadeInTag = 0;

LoadingCircle* LoadingCircle::create()
{
	auto circle = new LoadingCircle();
	if (!circle->init())
	{
		delete circle;
		return nullptr;
	}
	circle->autorelease();
	return circle;
}

// LoadingCircle::init (2.2091 0x78890): the sprite in the middle of the screen, additive on its alpha
bool LoadingCircle::init()
{
	if (!ax::Node::init())
		return false;
	const auto win = ax::Director::getInstance()->getCanvasSize();
	m_pCircle = ax::Sprite::create(GameToolbox::getTextureString("loadingCircle.png"));
	if (!m_pCircle)
	{
		GameToolbox::log("WARN: loadingCircle is not present in your gd textures!");
		return true;
	}
	m_pCircle->setPosition({win.width * 0.5f, win.height * 0.5f});
	m_pCircle->setBlendFunc(GameToolbox::getBlending());   // (SRC_ALPHA, ONE) on premultiplied textures
	this->addChild(m_pCircle);
	return true;
}

// LoadingCircle::show (2.2091 0x78970): the circle goes on its parent layer or the scene above everything (z 105)
void LoadingCircle::show()
{
	ax::Node* host = m_parentLayer ? m_parentLayer : ax::Director::getInstance()->getRunningScene();
	host->addChild(this, 105);
}

// the spin and the fade-in of show(), started when the circle enters the scene
void LoadingCircle::onEnter()
{
	ax::Layer::onEnter();
	if (!m_pCircle)
		return;
	m_pCircle->stopAllActions();
	m_pCircle->runAction(ax::RepeatForever::create(ax::RotateBy::create(1.f, 360.f)));
	m_pCircle->setOpacity(0);
	auto fadeIn = ax::FadeTo::create(0.4f, 200);
	fadeIn->setTag(kFadeInTag);
	m_pCircle->runAction(fadeIn);
}

// LoadingCircle::fadeAndRemove (2.2091 0x78a80): the circle fades out in 0.3 s, then the layer goes
void LoadingCircle::fadeAndRemove()
{
	if (!m_pCircle)
	{
		removeFromParent();
		return;
	}
	m_pCircle->stopActionByTag(kFadeInTag);
	m_pCircle->runAction(ax::Sequence::create(ax::FadeTo::create(0.3f, 0), ax::CallFunc::create([this]() { removeMeAndCleanup(); }), nullptr));
}

void LoadingCircle::removeMeAndCleanup()
{
	if (m_pCircle) m_pCircle->removeFromParentAndCleanup(true);
	m_pCircle = nullptr;
	removeFromParentAndCleanup(true);
}
