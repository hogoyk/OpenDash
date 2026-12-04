#pragma once

#include <string>
#include <vector>

#include "PopupLayer.h"

// GD 2.209 ReportPopup (vtable 0x71eec0; create FUN_1400be210, init FUN_1400bf960, size 0x498). Content types (FUN_1400bdb30):
// 1 Level, 2 List, 3 Comment, 4 Post, 5 Message, 6 Request, 7 SFX, 8 Conversation, 9 Pack; 10..18 are the labels of FUN_1400bdcf0.
namespace ReportType
{
	enum : int
	{
		Level = 1,
		List = 2,
		Comment = 3,
		Post = 4,
		Message = 5,
		Request = 6,
		SFX = 7,
		Conversation = 8,
		Pack = 9,
	};
}

// GD ReportPopup constructor argument (ReportPopup::init reads +0x00 int, +0x04 int, +0x08 int, +0x10 string, +0x30 string,
// +0x50 int64, +0x58 string, +0x78 vector<int>; stored at +0x3f0 .. +0x468). TODO(decomp): meaning of nameB / nameC / reasons (FUN_14025ead0).
struct ReportInfo
{
	int type = 0;             // +0x00 -> popup +0x3f0 (ReportType)
	int targetID = 0;         // +0x04 -> popup +0x3f4 (the reported item id)
	int special = 0;          // +0x08 -> popup +0x3f8 (the request "special" value)
	std::string nameA;        // +0x10 -> popup +0x400
	std::string nameB;        // +0x30 -> popup +0x420 (quoted body text; shown wrapped under the title)
	long long messageID = 0;  // +0x50 -> popup +0x440 (&messageID=%lli)
	std::string nameC;        // +0x58 -> popup +0x448 (label used when nameB is set and nameC non-empty)
	std::vector<int> reasons; // +0x78 -> popup +0x468 (the reason list entries)
};

namespace ax
{
	class Menu;
}
class MenuItemToggler;

class ReportPopup : public PopupLayer
{
public:
	// GD ReportPopup::create (FUN_1400be210): returns nullptr when init fails (no reasons, or PopupLayer::init).
	static ReportPopup* create(const ReportInfo& info);
	bool init(const ReportInfo& info);

	// FUN_1400bd930 (0xbd930): the reason ids offered for a content type (ReportType value).
	static std::vector<int> reasonsForType(int type);

	ReportInfo info;

private:
	void onReport(ax::Node* sender);   // Report button: confirm then send (FUN_1400c05d0 / FUN_1400c0f80)
	void onClose(ax::Node* sender);

	ax::Menu* _buttonMenu = nullptr;
	std::vector<MenuItemToggler*> _checkboxes;   // one per info.reasons entry (GD popup +0x480)
};

// ReportNet: GD reportGJContent.php request (FUN_14025ead0). Sends only when the caller passes
// `reportGJContent`; the BLOCKED guard in OPENDASH_NET_READONLY logs it instead.
namespace ReportNet
{
	// type / targetID / special / reasons (comma list) / accountID+gjp2 / secret / &messageID=%lli.
	// Returns false when the request could not be started.
	bool sendReport(const ReportInfo& info, const std::vector<int>& checkedReasons);
}
