#pragma once

// Jukebox's settings (mod.json "settings"; the original mod leaves them to the mod loader's settings screen, not ported): a popup with the
// same entries (Downloads, Visual, Experimental: Autocomplete metadata unavailable), opened by the NONG popup's settings button.

#include "widgets/Widgets.h"

namespace jukebox
{

class JBSettingsPopup : public widgets::Popup
{
public:
	static JBSettingsPopup* create();

protected:
	bool init();
};

}  // namespace jukebox
