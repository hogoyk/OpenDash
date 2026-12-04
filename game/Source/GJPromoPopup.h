#pragma once

#include <string>
#include <string_view>

#include "PopupLayer.h"

// GD 2.2091 GJPromoPopup (init 0x3aabf0, onExit 0x3aaed0): an FLAlertLayer showing one picture (a file, e.g.
// "mapPromo.png") at the window centre over a 175-alpha shade, with a close button at its top-left corner.
class GJPromoPopup : public PopupLayer
{
public:
	static GJPromoPopup* create(std::string_view filename);
	void onExit() override;

private:
	bool init(std::string_view filename);
	std::string _promoFrame;   // m_promoFrame (the texture path, removed from the cache on exit)
};
