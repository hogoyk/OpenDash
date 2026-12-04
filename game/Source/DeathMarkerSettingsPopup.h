#pragma once

#include "PopupLayer.h"

class GJGameLevel;
class Slider;

namespace ax
{
	class Label;
}

// GD 2.2091 DeathMarkerSettingsPopup (Android named build, references/decomps/gd-android-2091/ghidra/out/full_death.ann.c
// 0xca5788-0xca70f8): 360x300 SetupTriggerPopup; Frequency (gv 0205) and Display Duration (gv 0211) sliders, nine gv toggles, Clear Markers
class DeathMarkerSettingsPopup : public PopupLayer
{
  public:
	static DeathMarkerSettingsPopup* create(GJGameLevel* level);

  private:
	bool init(GJGameLevel* level);
	void updateFrequencyLabel(int idx);    // 0xca5c88
	void onFrequencySlider();              // 0xca5ccc
	void updateTimescaleLabel(int value);  // 0xca5da4
	void onTimescaleSlider();              // 0xca5dfc
	void onClearMarkers();                 // 0xca5b78
	void clearMarkers();                   // FLAlert_Clicked 0xca5eec (button 2)

	GJGameLevel* _level = nullptr;         // +0x420
	Slider* _frequencySlider = nullptr;    // +0x400
	ax::Label* _frequencyLabel = nullptr;  // +0x408
	Slider* _timescaleSlider = nullptr;    // +0x410
	ax::Label* _timescaleLabel = nullptr;  // +0x418
};
