#pragma once

#include <vector>

#include "axmol/2d/Layer.h"
#include "axmol/base/KeyboardEvent.h"
#include "GameManager.h"

class GameObject;
class Slider;
class SliderThumb;
class MenuItemSpriteExtra;
class GDMenu;
class TimeSpeedControl;
namespace ax
{
	class Label;
	class Menu;
	class Sprite;
}

// GD 2.2091 PauseLayer (a CCBlockLayer; PC customSetup 0x4d68e0). Everything but the hide-UI toggle lives in a content
// layer (+0x278) that slides off screen when the UI is hidden.
class PauseLayer : public ax::LayerColor, public VolumeChangeDelegate
{
public:
	static PauseLayer* create(bool unfocused);
	~PauseLayer() override;

	// GD's button callbacks, with GD's signature (the button as sender)
	void onResume(ax::Object* sender = nullptr);
	void onNormalMode(ax::Object* sender = nullptr);
	void onPracticeMode(ax::Object* sender = nullptr);
	void onRestart(ax::Object* sender = nullptr);
	void onRestartFull(ax::Object* sender = nullptr);
	// PauseLayer::onTryEdit / onEdit / goEdit (PC 2.2091 0x4db090 / 0x4db250, 2.2081 0x37e8f0): the editor button
	void onTryEdit(ax::Object* sender = nullptr);
	void onEdit(ax::Object* sender = nullptr);
	void goEdit();
	void tryQuit();
	void onQuit(ax::Object* sender = nullptr);
	void onToggleUI();
	void onSideButtonPressed(MenuItemSpriteExtra* item);
	void onChangeStartpos(int dir);          // -1 / +1 = the arrows (tag), 0 = refresh the label (GD sender null)
	void onShowStartposBrowser();
	void onCreateStartpos();
	void startPosSelected(int index);        // StartPosBrowserDelegate
	void createStartPosPopupClosed();        // CreateStartPosPopupDelegate
	void musicSliderChanged(SliderThumb* thumb);
	void sfxSliderChanged(SliderThumb* thumb);
	void volumeChanged() override;           // VolumeChangeDelegate (GameManager +0x3d8)
	void keyBackClicked();
	void keyDown(ax::KeyboardEvent::KeyCode key);
	bool handleAction(int action, bool down);

	// PauseLayer::customSetup (PC 2.2091 0x4d68e0): public and out of line
	virtual void customSetup();   // (virtual as in GD)

private:
	bool init(bool unfocused);
	void setupSessionProgressBar();
	void setupLegacyProgressBars();
	void setupPlatformerLabels(bool tracksPercent);
	void checkQuestsStatus();
	GameObject* getQueuedStartPos() const;
	void resumeToQueuedStartPos();           // the onResume body GD inlines into every resume button
	void exitLayer();

	bool _unfocused = false;                 // +0x248
	bool _keyBackLatch = false;              // +0x249: keyBackClicked latch (cleared when the exit alert is cancelled)
	bool _uiHidden = false;                  // +0x24a
	ax::Label* _startPosLabel = nullptr;     // +0x250
	int _startPosIndex = 0;                  // +0x258: 0 = none, else 1-based index into _startPosObjects
	std::vector<GameObject*> _startPosObjects;   // +0x260 getStartPosObjectsForCurrentMode
	bool _startPosChanged = false;           // +0x268: the selector was touched -> resume switches to the queued one
	TimeSpeedControl* _timeControl = nullptr;// +0x270
	ax::Layer* _content = nullptr;           // +0x278
	Slider* _musicSlider = nullptr;          // +0x280
	Slider* _sfxSlider = nullptr;            // +0x288
	ax::Menu* _hideMenu = nullptr;           // +0x290
	ax::Sprite* _questsSprite = nullptr;     // +0x298
	bool _quitting = false;                  // OpenDash: onQuit ran (the exit takes a moment while the menu is still up)

};
