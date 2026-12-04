#pragma once
#include "axmol/2d/Layer.h"

class MenuItemSpriteExtra;

namespace ax
{
	class Node;
}

// cocos GJDropDownLayer: a shade with a main layer that slides in from the top (list, back arrow, chains)
class DropDownLayer : public ax::LayerColor {
protected:
	virtual bool init(ax::Node* scrollLayer, const char* label, float height = 220.f);
	virtual void customSetup() {}
	MenuItemSpriteExtra* _backBtn = nullptr;
	// GJDropDownLayer m_endPosition / m_startPosition: where the main layer rests / waits above the screen
	ax::Vec2 _endPosition;
	ax::Vec2 _startPosition;
public:
	ax::Layer* _dropLayer = nullptr;   // m_mainLayer
	ax::Node* _backMenu = nullptr;     // m_buttonMenu (the back arrow's menu)

	static DropDownLayer* create(ax::Node* scrollLayer, const char* label, float height = 220.f);
	void showLayer(bool attachToScene = true, bool bounce = false);
	void hideLayer();
	virtual void hideBackButton();
	void keyBackClicked();
};
