#pragma once

#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"
#include "BoomScrollTouchTarget.h"
#include "DialogLayer.h"

class GJGameLevel;
namespace ax
{
	class Node;
	class Menu;
	class Sprite;
	class Label;
	namespace ui { class Scale9Sprite; }
}

// GD LevelPage (PC init 0x319c20): one of the three re-used main level select pages (level box, progress bars, and
// The Tower door (id -2) or "Coming Soon!" + the secret door (id -1)).
class LevelPage : public ax::Layer, public BoomScrollTouchTarget, public DialogDelegate
{
public:
	static LevelPage* create(GJGameLevel* level);
	bool init(GJGameLevel* level);

	void updateDynamicPage(GJGameLevel* level);
	void onPlay(ax::Node* sender);
	void playStep2();
	void playStep3();
	void onInfo(ax::Node* sender);
	// 0x445240
	void onTheTower(ax::Node* sender);
	// 0x446c60
	void dialogClosed(DialogLayer* dialog) override;
	void onSecretDoor(ax::Node* sender);
	void addSecretDoor();
	void addSecretCoin();
	void playCoinEffect();

	// LevelPage::ccTouchBegan (:339848, priority 0): the secret coin on the Coming Soon page
	bool scrollTouchBegan(ax::Vec2 location) override;

	// set while a level is being started (GD s_didClick); PlayLayer::onExit clears replacingScene
	static AX_DLL bool s_didClick;
	static AX_DLL bool replacingScene;

	bool _isBusy = false;                             // +320
	GJGameLevel* _level = nullptr;                    // +324
	ax::Menu* _levelMenu = nullptr;                   // +328
	ax::ui::Scale9Sprite* _levelDisplay = nullptr;    // +332
	ax::Label* _normalProgressLabel = nullptr;        // +336
	ax::Label* _practiceProgressLabel = nullptr;      // +340
	ax::Label* _nameLabel = nullptr;                  // +344
	ax::Label* _starsLabel = nullptr;                 // +348
	float _progressWidth = 0.f;                       // +352
	ax::Sprite* _normalProgressBar = nullptr;         // +356
	ax::Sprite* _practiceProgressBar = nullptr;       // +360
	ax::Sprite* _difficultySprite = nullptr;          // +364
	ax::Sprite* _starsSprite = nullptr;               // +368
	ax::Size _levelDisplaySize;                       // +372
	ax::Vector<ax::Sprite*> _coins;                   // +380
	ax::Vector<ax::Node*> _dynamicObjects;            // +384
	ax::Vector<ax::Node*> _levelObjects;              // +388
	ax::Vector<ax::Node*> _progressObjects;           // +392
	ax::Sprite* _coinObject = nullptr;                // +396
	ax::Sprite* _secretDoor = nullptr;                // +400
	ax::Menu* _secretDoorMenu = nullptr;              // the menu addSecretDoor adds (GD never removes it)
	bool _touchEnabled = true;

};
