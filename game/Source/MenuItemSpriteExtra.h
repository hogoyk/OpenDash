#pragma once

#include <string>
#include <string_view>
#include <functional>

#include "axmol/2d/MenuItem.h"
#include "axmol/math/Vec2.h"

namespace ax
{
	class Node;
}

// GD CCMenuItemSpriteExtra (0x208 bytes in 2.2091): a sprite button that bounces when pressed. It scales its normal
// image by default; useGDItemScale() switches a button to GD's own behaviour (the item scales).
class MenuItemSpriteExtra : public ax::MenuItemSprite {
public:
	MenuItemSpriteExtra(std::string_view sprite, ax::Node* sprNode, std::function<void(ax::Node*)> callback);

	bool init() override;
	void selected() override;
	void unselected() override;
	void activate() override;

	// the normal image (GD getNormalImage)
	ax::Node* m_pSprite;
	// press animation: time to the pressed scale (GD m_duration, 0.3); release always takes GD's 0.4
	float m_fAnimDuration;
	// scale the image grows to while held / returns to (GD m_baseScale x m_scaleMultiplier / m_baseScale)
	float m_fSelectedScale;
	float m_fUnselectedScale;
	// GD m_scaleMultiplier, 1.26 unless a screen sets another
	float m_fScaleMult;
	std::function<void(ax::Node*)> m_fCallback;

	// the move animation of GD's second animation type (setDestination): the image slides to start + offset
	ax::Vec2 _startPos;
	ax::Vec2 _offsetPos;
	bool _altAnim = false;
	// CCMenuItem m_fSizeMult (+296, CCMenuItemSpriteExtra::setSizeMult): GDMenu's second hit-test
	// pass grows the touch rect by it (0 = the default, which GDMenu treats as 1.2).
	float _sizeMult = 0.f;
	void setSizeMult(float m) { _sizeMult = m; }
	// GD m_selectSound / m_activateSound / m_volume (default 1): effects played when the button is pressed / activated
	std::string _selectSound;
	std::string _activateSound;
	float _soundVolume = 1.f;
	// GD m_colorEnabled (+0x199) / m_colorDip (+0x1e0, default 0.78431374): selected() tints the normal image
	// dip*255 grey, unselected() restores white (2.2091 0x48bb0 / 0x48e00).
	bool _colorEnabled = false;
	// m_animationEnabled (+0x198)
	bool _animationEnabled = true;
	float _colorDip = 0.78431374f;
	// GD's semantics (2.2091 0x48940-0x48e00): the ITEM scales (m_baseScale 1, x1.26 held) and setScale is CCNode's
	bool _gdItemScale = false;
	void useGDItemScale()
	{
		_gdItemScale = true;
		m_fUnselectedScale = 1.f;
		m_fSelectedScale = m_fScaleMult;
	}

	// sprite = a sprite FRAME name (in a plist); callback runs on release with the touch still over the
	// button, and may be a lambda: its Node* is the button itself
	static MenuItemSpriteExtra* create(std::string_view sprite, std::function<void(Node*)> callback);
	static MenuItemSpriteExtra* create(ax::Node* , std::function<void(ax::Node*)> callback);
	virtual void setScaleMultiplier(float);
	void setDestination(ax::Vec2 dest);

	ax::Node* getSprite();
	void setScale(float) override;
	// a new normal image (CCMenuItemSprite::setNormalImage) is the animated image from then on
	void setNormalImage(ax::Node* image) override;
	void setCallback(std::function<void(ax::Node*)> callback);
	void setSpriteFrame(std::string_view spriteFrame);

};
