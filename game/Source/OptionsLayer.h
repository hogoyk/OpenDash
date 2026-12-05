#pragma once

#include "axmol/2d/Layer.h"


class SliderThumb;
class DropDownLayer;

// The "Settings" drop-down of the main menu (GD 2.209 OptionsLayer : GJDropDownLayer, customSetup 0x4c7c70); Options is
// GameSettingsLayer, Parent ParentalOptionsLayer, Help SupportLayer.
class OptionsLayer : public ax::Layer {
private:
	bool init();
	void onMenuMusic();                 // OptionsLayer::onMenuMusic (0x4c8820)
	void musicSliderChanged(SliderThumb* thumb);   // OptionsLayer::musicSliderChanged (0x4c8930)
	void sfxSliderChanged(SliderThumb* thumb);
	static void onSecretVault(DropDownLayer* layer, int& lastVaultDialog);   // OptionsLayer::onSecretVault (0x4cbd30)
	static void onRate();               // OptionsLayer::onRate (0x4cc4f0)
public:
	static OptionsLayer* create();
};