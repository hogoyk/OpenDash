#pragma once

#include "PopupLayer.h"
#include "axmol/base/Vector.h"

class MenuItemSpriteExtra;

namespace ax
{
	class Node;
}

// GD RateLevelDelegate: told when the rating window went away (rated or cancelled)
class RateLevelDelegate
{
public:
	virtual ~RateLevelDelegate() = default;
	virtual void rateLevelClosed() = 0;
};

// GD 2.2091 RateLevelLayer (FLAlertLayer subclass, init 0x55dc40): "Rate Difficulty" with the auto face and the six
// difficulty faces to pick from, Cancel and Submit.
class RateLevelLayer : public PopupLayer
{
public:
	MenuItemSpriteExtra* m_submitButton = nullptr;
	ax::Vector<ax::Node*> m_difficulties;   // the face sprites, indexed by rating
	int m_levelID = 0;
	int m_levelRate = -1;                   // the picked face, -1 = none
	RateLevelDelegate* m_delegate = nullptr;

	static RateLevelLayer* create(int levelID);
	bool init(int levelID);

	void selectRating(ax::Node* sender);    // 0x55e160
	void onRate(ax::Node* sender);          // 0x55e2b0
	void onClose(ax::Node* sender);         // 0x55e300
	void onKeyBack() override;              // keyBackClicked 0x55e340
};
