#include "GauntletLevelButton.h"

#include "GauntletNode.h"
#include "axmol/2d/Sprite.h"
#include "axmol/rhi/ProgramState.h"

USING_NS_AX;

namespace
{
	// half of a content size, the centre of a node whose children are positioned from its bottom-left
	Vec2 halfSize(const Size& s)
	{
		return {s.width * 0.5f, s.height * 0.5f};
	}
}

GauntletLevelButton* GauntletLevelButton::create(int gauntletID)
{
	auto ret = new (std::nothrow) GauntletLevelButton();
	if (ret && ret->init(gauntletID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GauntletLevelButton::init(int gauntletID)
{
	if (!Node::init())
		return false;
	_gauntletID = gauntletID;
	// GauntletSprite node: CCSize(60, 60) (2.209 setContentSize at 0x2f95d4)
	setContentSize({60.f, 60.f});
	return true;
}

// GauntletSprite::toggleLockedSprite (2.209 0x2face0): locked -> addLockedSprite, else the plain island
// icon at the centre (CCPoint(content w/2, content h/2))
void GauntletLevelButton::toggleLockedSprite(bool locked)
{
	if (_icon)
	{
		removeChild(_icon, true);
		_icon = nullptr;
	}
	if (locked)
	{
		addLockedSprite();
		return;
	}
	auto icon = Sprite::createWithSpriteFrameName(GauntletNode::frameForType(_gauntletID));
	if (!icon)
		return;
	addChild(icon);
	icon->setPosition(halfSize(getContentSize()));
	_icon = icon;
}

// GauntletSprite::addLockedSprite (2.209 0x2fa990): the island as CCSpriteGrayscale (colour 225 grey after the initial 0,255,255 tint) at the
// centre, gauntletLock_001.png on top. Not ported: per-gauntlet luminance weights (axmol's GRAY_SCALE is used).
void GauntletLevelButton::addLockedSprite()
{
	auto grey = Sprite::createWithSpriteFrameName(GauntletNode::frameForType(_gauntletID));
	if (!grey)
		return;
	grey->setProgramState(rhi::ProgramType::GRAY_SCALE);
	addChild(grey);
	grey->setPosition(halfSize(getContentSize()));
	grey->setColor({225, 225, 225});
	_icon = grey;

	if (auto lock = Sprite::createWithSpriteFrameName("gauntletLock_001.png"))
	{
		grey->addChild(lock, 1);
		lock->setPosition(halfSize(grey->getContentSize()));
	}
}
