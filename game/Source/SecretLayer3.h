#pragma once

// GD 2.2091 SecretLayer3: the dungeon behind the Vault of Secrets' door (SecretLayer2::onDoor). A demon locked behind
// bars asks for three keys; with all three the bars drop, he leaves and the Keymaster finds the gate open.

#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"

#include "DialogLayer.h"

namespace ax
{
	class Sprite;
	class Scene;
}
class MenuItemSpriteExtra;

// GD 2.2091 DungeonBarsSprite (init 0x585010, visit 0x585090): the cage bars, clipped to a 140 x 125 box around the node
class DungeonBarsSprite : public ax::Node
{
public:
	static DungeonBarsSprite* create();
	bool init() override;
	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;

	ax::Sprite* _barsSprite = nullptr;   // +0x140 m_barsSprite

private:
	ax::Rect _scissor;   // the box in world points, worked out in visit
};

class SecretLayer3 : public ax::Layer, public DialogDelegate
{
public:
	// inlined in SecretLayer2::onDoor (the caller makes the scene and the 0.5 s fade)
	static SecretLayer3* create();
	bool init() override;     // 0x57fa80
	void onExit() override;   // 0x584fd0

	void dialogClosed(DialogLayer* dialog) override;   // 0x5849a0

private:
	void onChest01(ax::Node* sender);    // 0x581150
	void onChest02(ax::Node* sender);    // 0x5812d0
	void animateEyes();                  // 0x581450
	void firstInteractionStep2();        // 0x581570
	void firstInteractionStep4();        // 0x581a40
	void onClick(ax::Node* sender);      // 0x581ee0
	void showUnlockDialog();             // 0x583170
	void revealStep1();                  // 0x583680
	void revealStep2();                  // 0x583870
	void revealStep4();                  // 0x583c40
	void revealStep5();                  // 0x5843e0
	void onBack();                       // 0x584e50
	void keyBackClicked() override;      // 0x584fc0

	// onChest01 / onChest02: the special chest `key` opens in a RewardUnlockLayer
	void openSpecialChest(ax::Node* sender, const char* key);

	DungeonBarsSprite* _dungeonBars = nullptr;      // +0x1a0 m_dungeonBars
	bool _lockInput = false;                        // +0x1a8 m_lockInput
	ax::Vector<MenuItemSpriteExtra*> _locks;        // +0x1b0 m_locksArray
	ax::Sprite* _demonEyes = nullptr;               // +0x1b8 m_demonEyes
	ax::Sprite* _demonBody = nullptr;               // +0x1c0 m_demonBody
	MenuItemSpriteExtra* _secretChest = nullptr;    // +0x1c8 m_secretChest
	bool _keypadEnabled = false;                    // setKeypadEnabled
};
