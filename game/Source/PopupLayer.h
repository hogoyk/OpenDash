#pragma once

#include "axmol/2d/Layer.h"

namespace ax { class Menu; class PointerEventListener; }

enum Transitions
{
	kNone,
	kScaleUp
};

// Where an FLAlertLayer-style popup goes (FLAlertLayer::show: the running scene at z max(105, highest+1)). While a level runs
// the scene's camera scrolls, so popups go in the screen-locked PlayLayer HUD (above the pause layer).
ax::Node* popupHost(int* zOut);

class PopupLayer : public ax::LayerColor {
public:
	ax::Layer* _mainLayer = nullptr;   // m_mainLayer: the box's contents
	ax::PointerEventListener* _blockListener = nullptr;   // the swallow-all listener (a non-modal window turns it off)
	// FLAlertLayer m_scene: show() adds the popup there (highest z + 1, at least 105) instead of the running scene - a
	// layer that is still in a scene transition shows its popup on itself
	ax::Node* _scene = nullptr;
	// the rest of FLAlertLayer's fields
	ax::Menu* _buttonMenu = nullptr;   // m_buttonMenu
	int _shade = 150;                  // the alpha of FLAlertLayer::init (show fades to it)
	bool _noElasticity = false;        // m_noElasticity (+0x24c): Fast Menu - show() skips the scale-in and fade
	int _zOrder = 0;                   // m_ZOrder
	void* _alertProtocol = nullptr;    // m_alertProtocol (an FLAlertLayerProtocol*)

	virtual void setup() {};
	
	bool init();
	void keyBackClicked();

	virtual void show(Transitions = kScaleUp);
	virtual void close();
	// Escape / back: close by default; AlertLayer runs button 1 (FLAlertLayer::keyBackClicked, :40970)
	virtual void onKeyBack() { close(); }
};
