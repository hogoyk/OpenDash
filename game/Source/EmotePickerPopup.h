#pragma once

#include <string>
#include <vector>

#include "PopupLayer.h"
#include "EmoteSprite.h"
#include "axmol/ui/ListView.h"

namespace ax { class Menu; class MenuItem; }

class EmotePickerPopup;
class GDTextInput;
class GDMenu;

// GD EmotePickerDelegate (2.209): slot 0 emotePickerClosed (FUN_1401235e0), slot 1 emotePicked (FUN_140123250), only
// called when the picker has no text target (with one GD inserts ":name:" itself and stays open).
class EmotePickerDelegate
{
public:
	virtual ~EmotePickerDelegate() = default;
	virtual void emotePickerClosed(EmotePickerPopup* picker) {}
	// The selector name is OpenDash's; the GD slot takes (picker, EmoteInfo record) in the same order.
	virtual void emotePicked(EmotePickerPopup* picker, const EmoteInfo* info) = 0;
};

// GD EmotePickerPopup (vtable 0x72e4d8). Grid of every real emote (EmoteConfig::table(), separators as gaps,
// aliases skipped) with a "recent" row on top read from GameManager "recentEmotes".
class EmotePickerPopup : public PopupLayer
{
public:
	// Delegate-only picker (no text target, delegate may be null). GD FUN_140122440 with owner == 0.
	static EmotePickerPopup* create(EmotePickerDelegate* delegate);

	// Text-target picker (GD FUN_140122440): anchor = world point to sit next to (nullptr = centred).
	static EmotePickerPopup* createForInput(GDTextInput* owner, const ax::Vec2* anchor, int maxEmotes, int maxLength,
	                                        EmotePickerDelegate* delegate = nullptr);

	bool init(GDTextInput* owner, const ax::Vec2* anchor, int maxEmotes, int maxLength, EmotePickerDelegate* delegate);

	// GD FUN_140122ff0 (@0x122ff0): true when the owner's text can take one more emote (used to grey out buttons).
	bool canInsertEmote() const;

	// GD EmotePickerPopup::onEmote (FUN_140123250 @0x123250): the grid/recent button callback.
	void onEmote(const EmoteInfo* info);

	void onExit() override;

	// The owner layer is going away: forget the text target and the delegate, then close.
	void dismiss();

private:
	void rebuildRecents();                      // GD FUN_140122740 (@0x122740) list fill from GM "recentEmotes"
	void layoutGrid();                          // GD FUN_140122b20 (@0x122b20)
	void refreshButtonOpacity();                // GD FUN_140123110 (@0x123110)
	ax::MenuItem* makeEmoteButton(const EmoteInfo* info, int tag);   // GD FUN_140122a40 (@0x122a40)

	GDTextInput* _owner = nullptr;              // GD +0x480
	EmotePickerDelegate* _delegate = nullptr;   // GD +0x490
	int _maxEmotes = 0;                         // GD +0x488
	int _maxLength = 0;                         // GD +0x48c
	bool _canInsertCache = false;               // GD +0x4a8 (last greyed state)
	GDMenu* _menu = nullptr;                  // GD +0x408
	ax::ui::ScrollView* _scroll = nullptr;      // GD +0x400
	std::vector<ax::MenuItem*> _recentItems;    // GD +0x4b0 (recent buttons, in recent order)
};
