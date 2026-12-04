// GD 2.2091's EditorPauseLayer (init 0x180e80, customSetup 0x181550; the bindings mislabel its callbacks: Resume's is "onSong",
// Save and Play's "updateSongButton", Save and Exit 0x182b30); playback time node 0x66d790.
#pragma once
#include "GameManager.h"
#include "PopupLayer.h"

class LevelEditorLayer;
class Slider;
class SliderThumb;
class EditorTimeNode;

class EditorPauseLayer : public PopupLayer, public VolumeChangeDelegate
{
public:
	static EditorPauseLayer* create(LevelEditorLayer* layer);
	bool init(LevelEditorLayer* layer);
	~EditorPauseLayer() override;
	void show(Transitions t = kNone) override;
	void onKeyBack() override { onResume(); }   // keyBackClicked 0x1833f0

	void onResume();          // 0x1824e0 ("onSong")
	void onSaveAndPlay();     // 0x182590 ("updateSongButton") + playStep2 0x182630 + playStep3 0x182760
	void onSaveAndExit();     // 0x182b30
	void onSave();            // 0x182800: FLAlert "Save the level?" -> saveLevel
	void onExitNoSave();      // 0x182c80: an editor level asks first
	void onExitEditor();      // 0x182b90: GameManager::returnToLastScene
	void onHelp();            // 0x182f10
	void onExport();          // 0x182930
	void volumeChanged() override;

	LevelEditorLayer* _editorLayer = nullptr;   // +0x240
	bool _saved = false;                        // +0x238
	Slider* _musicSlider = nullptr;             // +0x268
	Slider* _sfxSlider = nullptr;               // +0x270
	Slider* _editorSfxSlider = nullptr;         // +0x278
};
