#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "PopupLayer.h"

class GJUserScore;
class GDTextInput;

namespace ax
{
	class Label;
	class Menu;
	class Sprite;
	namespace ui
	{
		class ListView;
		class Widget;
	}
}

// GD FriendPickerPopup ("Select Users", 2.2091 init 0xe6c60): frame FUN_1400c1f40 (260 x 340), table
// FUN_1400c23f0 (310 wide, rows 40 high).
class FriendPickerPopup : public PopupLayer
{
public:
	// FUN_1400e5c70's flags: pickOnTap (0x339), selectable (0x33a: checkboxes and Done), clearable (0x33b: Clear and
	// select-all), addCaption (0x33c: "Add" instead of "Done", count limited to 10 instead of 9).
	struct Options
	{
		bool pickOnTap = false;
		bool selectable = false;
		bool clearable = false;
		bool addCaption = false;
		// add mode only: the users already in the group chat, counted in the "%i/10" label (GD delegate vtbl +0x38)
		int existingMembers = 0;
	};
	using DoneFn = std::function<void(const std::vector<GJUserScore*>& selected)>;
	// memberState(accountID): 0 = none, 1 = "Member", 2 = "Invited" label on the row (FUN_1400e7480)
	using MemberStateFn = std::function<int(int accountID)>;

	// `friends` are borrowed (the caller keeps them alive while the popup is up).
	static FriendPickerPopup* create(const std::vector<GJUserScore*>& friends, Options options, DoneFn onDone,
									 MemberStateFn memberState = nullptr);
	~FriendPickerPopup() override;

	void close() override;

	// The compact user row of GD FUN_140156960 (approximation): zebra background, icon, the name in a profile button.
	enum class NameTint
	{
		Normal,
		Selected,   // green (0, 255, 0): a selected row
		Dim,        // 175 grey: a row that cannot be picked / an invited user
	};
	static ax::ui::Widget* createUserRow(GJUserScore* user, int row, float width, NameTint tint, ax::Menu*& menu);

private:
	bool initLayer(const std::vector<GJUserScore*>& friends, Options options, DoneFn onDone, MemberStateFn memberState);
	void rebuildList();
	void refreshCount();
	void setEmptyText(const char* text);
	void toggleUser(GJUserScore* user);
	void selectAll(bool on);
	void runSearch();
	void finishSearch(const std::vector<GJUserScore*>& results, bool ok);
	void finish(bool submit);

	Options _opts;
	DoneFn _onDone;
	MemberStateFn _memberState;
	std::vector<GJUserScore*> _friends;               // GD +0x320 (friends)
	std::vector<std::unique_ptr<GJUserScore>> _found; // GD +0x328 (search results owned by the popup)
	std::vector<GJUserScore*> _shown;                 // GD +0x330 (rows currently in the list)
	std::vector<GJUserScore*> _selected;              // selected users (the Done payload)
	bool _searching = false;                          // GD +0x338: showing network search results
	bool _selectAllOn = false;                        // GD +0x360
	bool _done = false;
	bool _touched = false;   // a pick was toggled (outside add mode a close then hands the picks over)
	std::string _query;                               // search text filter (GD +0x350)

	GDTextInput* _input = nullptr;                    // GD +0x368
	ax::Label* _countLabel = nullptr;                 // GD +0x370
	ax::Sprite* _selectAllCheck = nullptr;            // GD +0x378
	ax::Label* _emptyLabel = nullptr;                 // GD +0x2f8
	ax::ui::ListView* _list = nullptr;                // GD +0x2b0
	std::shared_ptr<bool> _alive;
};
