#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "PopupLayer.h"

class GJUserScore;
class MenuItemSpriteExtra;

namespace ax
{
	class Label;
	class Menu;
	namespace ui
	{
		class ListView;
	}
}

// GD MemberListPopup ("Members", 2.209 init 0xeab00). Server actions (kick, take back an invite, transfer ownership,
// the adds toggle) are handed to the caller; the confirm texts and buttons are GD's (FUN_1400ebe70 / ec080 / ec2b0).
class MemberListPopup : public PopupLayer
{
public:
	struct Member
	{
		GJUserScore* user = nullptr;
		int state = 1;   // 1 = member, 2 = invited (GD thread member state)
	};

	struct Callbacks
	{
		std::function<void(GJUserScore* user)> onKick;                    // FUN_1400ec080 confirm (Kick)
		std::function<void(GJUserScore* user)> onTakeBack;                // FUN_1400ebe70 confirm (Take Back)
		std::function<void(GJUserScore* user)> onTransfer;                // FUN_1400ec2b0 confirm (Transfer)
		std::function<void(bool ownerOnly)> onToggleAdds;                 // FUN_1400eb410 (Adds toggle, sent to the server)
		std::function<void(const std::vector<GJUserScore*>& users)> onAdd; // FUN_1400ec920 (friend picker Add)
	};

	// `members` and `friends` are borrowed. `viewerIsOwner` shows the owner row actions and Adds toggle; `readOnly` hides
	// "Add Member" and every action (GD's param_4 flag); `addsOwnerOnly` is the thread's add setting (field 0xf8).
	static MemberListPopup* create(const std::vector<Member>& members, const std::vector<GJUserScore*>& friends,
								   int ownerAccountID, bool viewerIsOwner, bool readOnly, bool addsOwnerOnly,
								   Callbacks callbacks);
	~MemberListPopup() override;

	// Server answers, called by the popup's owner once the request succeeded: the Adds setting (FUN_1400ed890 case 0xd: "Anyone can
	// add" / "Only the owner can add"), and a replacement of the member data (rows and "%i/10" count rebuilt).
	void applyAddsSetting(bool ownerOnly);
	void setMembers(const std::vector<Member>& members);

	// FUN_1400ed180 (RVA 0xed180): the add result. Only added members: the short toast "Member added" /
	// "%i members added"; otherwise the "Add Members" alert with the Added / Invited / Unavailable lines.
	static void showAddResult(const std::vector<std::string>& added, const std::vector<std::string>& invited,
							  const std::vector<std::string>& unavailable);
	// FUN_1400ed890 (RVA 0xed890): a TextAlertPopup toast on the running scene (0.5 s, scale 0.6, alpha 150), e.g.
	// "Member removed", "Owner changed", "Anyone can add", "Only the owner can add", "Invite cancelled"
	static void showNotice(const std::string& text);

	void close() override;

private:
	bool initLayer(const std::vector<Member>& members, const std::vector<GJUserScore*>& friends, int ownerAccountID,
				   bool viewerIsOwner, bool readOnly, bool addsOwnerOnly, Callbacks callbacks);
	void rebuildList();
	void refreshCount();
	void refreshAddEnabled();
	void buildAddButton();
	void buildAddsButton();
	void setFooter(const char* text);
	int acceptedCount() const;
	bool anyPending() const;
	// FUN_1400ebe70 / ec080 / ec2b0: one confirm at a time (GD's pending-account guard: +0x364 kick, +0x368 transfer,
	// +0x36c take back), buttons "Back" and `btn2`, width 380; btn2 runs the caller's action
	void confirm(int* pending, GJUserScore* user, const std::string& title, const std::string& desc, const std::string& btn2,
				 std::function<void(GJUserScore*)> action);
	void openFriendPicker();

	std::vector<Member> _members;
	std::vector<GJUserScore*> _friends;
	int _ownerID = 0;
	bool _viewerIsOwner = false;
	bool _readOnly = false;
	bool _addsOwnerOnly = false;
	int _pendKick = 0;       // GD +0x364
	int _pendTransfer = 0;   // GD +0x368
	int _pendTakeBack = 0;   // GD +0x36c
	Callbacks _cb;

	ax::Menu* _menu = nullptr;
	MenuItemSpriteExtra* _addItem = nullptr;    // GD +0x338
	MenuItemSpriteExtra* _addsItem = nullptr;   // GD +0x340
	ax::ui::ListView* _list = nullptr;
	ax::Label* _count = nullptr;                // GD +0x348
	ax::Label* _footer = nullptr;               // GD +0x2f8 (the "Failed to load members" text)
	float _listCY = 0.f;
	float _bottom = 0.f;
	std::shared_ptr<bool> _alive;
};
