#pragma once
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/KeyboardEvent.h"
#include "axmol/scene/Node.h"

namespace GameToolbox
{
	void onKeyDown(bool equalZOrder, ax::Node*, const std::function<void(ax::EventKeyboard::KeyCode, ax::Event*)>& callback);
}

// Precise input timestamps for Click Between Steps / Click On Steps (gv 0177 / 0176): GD stamps raw input on its window
// thread; here a raw-input thread records each key / button change and the window event is matched to that time.
namespace GameToolbox
{
	double inputClockNow();          // seconds, steady (QPC) clock
	void startInputTimestamps();     // idempotent; starts the raw-input thread (Windows)
	// the raw time of the key (vk = Windows virtual key) / mouse button change just delivered by the window, or now
	double takeInputTimestamp(bool mouse, int vk, bool down);
	// OPENDASH_LATTEST: after the level's entry fade, inject real Space presses for OPENDASH_LATTEST_SECS (default 4), then
	// write the OPENDASH_LATLOG probe and quit
	void startLatencyTest(void* hwnd);

	// ---- keybinds (GJKeybindManager) ----
	// the Windows virtual-key code GD binds for an axmol key (US layout codes); 0 when GD has no bind for it
	int vkForKeyCode(ax::EventKeyboard::KeyCode code);
	// Ctrl / Alt / Shift held right now (Windows: the async key state; elsewhere the key events startModifierTracking saw)
	void modifiersDown(bool& ctrl, bool& alt, bool& shift);
	// listens for Ctrl / Alt / Shift presses (not Windows); once the Director has its event dispatcher
	void startModifierTracking();
}
