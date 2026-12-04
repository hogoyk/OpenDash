#pragma once
#include <string>

#include "PopupLayer.h"

class GJGameLevel;
class GDMenu;
class LevelControlConfig;
class MenuItemToggler;
class MenuItemSpriteExtra;
class ButtonSprite;
namespace ax
{
	class Label;
}

// PlatformerControlsPopup (GD 2.2091 Android init 0xcface0). The draft (+0x428) is the config being edited; commitCustomDraft
// stores it in the level (k149) on close. Not built: the editor-only upload column, the update button, every upload path.
class PlatformerControlsPopup : public PopupLayer
{
public:
	static PlatformerControlsPopup* create(GJGameLevel* level, bool fromEditor);
	bool init(GJGameLevel* level, bool fromEditor);
	~PlatformerControlsPopup() override;

	// PlatformerControlsPopup::sourceIsCustom (0xcfa258): the level's controls source is custom (+0x730 == 1)
	bool sourceIsCustom() const;
	// PlatformerControlsPopup::presentClasses (0xcfa70c): the draft's classes, else the shipped config's
	int presentClasses() const;
	// PlatformerControlsPopup::ensureCustomDraft (0xcfa278): the draft is the level's custom config (k149) or a fresh one
	void ensureCustomDraft();
	// PlatformerControlsPopup::commitCustomDraft (0xcfbf30): the draft's text goes back to the level when it changed
	void commitCustomDraft();

	void onKeyBack() override { onClose(nullptr); }

private:
	void updateEditLabel();              // 0xcfa63c
	void refreshApplyVisible();          // 0xcfa68c
	void refreshClassUI();               // 0xcfa878
	void refreshModeUI();                // 0xcfa92c
	void syncSourceUI();                 // 0xcfac08
	void reapplyRuntime();               // 0xcfa5fc

	void onToggleSource(MenuItemToggler* item);   // 0xcfac48
	void onKeyboard(ax::Node* sender);            // 0xcfa4d8
	void onController(ax::Node* sender);          // 0xcfa544
	void onTouch(ax::Node* sender);               // 0xcfa590
	void onInfo(ax::Node* sender);                // 0xcfa040
	void onApplyCreator(ax::Node* sender);        // 0xcfc4c4
	void onClose(ax::Node* sender);               // 0xcfc488

	GDMenu* _buttonMenu = nullptr;                          // +0x228
	GJGameLevel* _level = nullptr;                          // +0x418
	bool _fromEditor = false;                               // +0x420
	int _presentShipped = 0;                                // +0x510: the level's custom config's classes (init)
	int _presentClasses = 0;                                // +0x514: the classes last shown
	LevelControlConfig* _draft = nullptr;                   // +0x428
	std::string _draftB64;                                  // +0x430: the draft's text when it was last stored
	MenuItemToggler* _sourceToggle = nullptr;               // +0x450
	ax::Label* _editLabel = nullptr;                        // +0x458
	MenuItemSpriteExtra* _keyboardBtn = nullptr;            // +0x460
	MenuItemSpriteExtra* _touchBtn = nullptr;               // +0x468
	MenuItemSpriteExtra* _controllerBtn = nullptr;          // +0x470
	ButtonSprite* _keyboardSpr = nullptr;                   // +0x478
	ButtonSprite* _touchSpr = nullptr;                      // +0x480
	ButtonSprite* _controllerSpr = nullptr;                 // +0x488
	MenuItemSpriteExtra* _applyBtn = nullptr;               // +0x490
};
