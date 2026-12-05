#pragma once
#include "PopupLayer.h"

// GD TOSPopup (init 0x3a9290): the first-launch "Notice" asking the player to accept the Terms of Use and Privacy Policy;
// MenuLayer::showTOS (0x474190) shows it while UGV "30" is unset. OK sets it; Escape only closes the popup.
class TOSPopup : public PopupLayer
{
public:
	static TOSPopup* create();

private:
	bool initPopup();
	void onClose();   // 0x3a9960
};
