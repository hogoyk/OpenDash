#include "ReportPopup.h"

#include <cstdlib>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
// PTR_s_Inappropriate_Content_1406fede0 (0x6fede0): the checkbox label of reason id 0..7 (FUN_1400bdd80)
const char* kReasonNames[8] = {
	"Inappropriate Content", "Harassment / Hate", "Spam / Trolling", "Scam / Phishing",
	"Cheating / Hacking", "Impersonation", "Stolen / Reupload", "Threats / Danger",
};
}

// FUN_1400bd930 (0xbd930): the reason ids offered per content type (the vector the caller gives init).
std::vector<int> ReportPopup::reasonsForType(int type)
{
	switch (type)
	{
	case ReportType::Level:
	case ReportType::List:
		return {0, 1, 2, 3, 6, 7};
	case ReportType::Comment:
	case ReportType::Post:
	case ReportType::Message:
	case ReportType::Request:
	case ReportType::SFX:
	case ReportType::Conversation:
		return {0, 1, 2, 3, 7};
	case ReportType::Pack:
		return {0, 1, 2, 6};
	default:
		return {0, 1, 2, 3, 4, 5, 7};
	}
}

ReportPopup* ReportPopup::create(const ReportInfo& info)
{
	auto ret = new ReportPopup();
	if (ret && ret->init(info))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// ReportPopup::init (FUN_1400bf960, 2.209 0xbf960). Returns false when there are no reasons (GD: the
// reason vector must be non-empty at the top of init, else no popup).
bool ReportPopup::init(const ReportInfo& i)
{
	if (i.reasons.empty())
		return false;
	if (!PopupLayer::init())
		return false;
	info = i;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	// GD: rowH = 28 for <= 6 reasons else 24; the quote line adds 16; the panel adds 162 (fVar25)
	const int n = static_cast<int>(info.reasons.size());
	const float rowH = n > 6 ? 24.f : 28.f;
	const float quoteExtra = info.nameB.empty() ? 0.f : 16.f;
	const float H = (n - 1) * rowH + quoteExtra + 162.f;
	const float W = 320.f;
	const float top = cy + H * 0.5f;
	const float bottom = cy - H * 0.5f;

	// panel GJ_square01 (scale9) W x H
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({W, H});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title "Report" (SetupTriggerPopup::addTitle)  TODO(decomp): exact title y (addTitle helper not read yet)
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Report");
	title->setPosition({cx, top - 22.f});
	_mainLayer->addChild(title, 10);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	// close GJ_closeBtn_001 at (cx - 160 + 8, top - 12), sizeMult 1.5 (FUN_1400bf960: item +0x174 = 1.5)
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"),
		[this](Node* s) { onClose(s); });
	closeBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 160.f + 8.f, top - 12.f}));

	// the content name: nameC when a quote is shown and nameC is set, else nameA (bigFont 0.6, width 280, min 0.2)
	const std::string& shown = (!info.nameB.empty() && !info.nameC.empty()) ? info.nameC : info.nameA;
	auto nameLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), shown);
	nameLabel->setScale(0.6f);
	GameToolbox::limitLabelWidth(nameLabel, 280.f, 0.6f, 0.2f);
	nameLabel->setPosition({cx, top - 36.f});
	_mainLayer->addChild(nameLabel, 10);

	// TODO(decomp): the quoted body (info.nameB) is wrapped with "..." under the name (FUN_1400bf960 lines
	// 150-350: UTF-8-aware truncation). Not ported yet.

	// "Select one or more reasons:" (goldFont 0.5) at (cx, top - 66 - quoteExtra)
	auto select = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Select one or more reasons:");
	select->setScale(0.5f);
	select->setPosition({cx, top - 66.f - quoteExtra});
	_mainLayer->addChild(select, 10);

	// reason checkboxes (FUN_1400bdd80): one column, row step rowH, GJ_checkOff/On at 0.7, bigFont labels. TODO(decomp): column x / first row y
	// unverified (float args of the call at 0xbf960 + 0x3a9: stack+28 = 110, +30 = y origin, +38 = row step, +40 = 0.7).
	const float colX = cx - 110.f;
	const float firstY = top - 66.f - quoteExtra - 24.f;
	for (int k = 0; k < n; ++k)
	{
		const int reason = info.reasons[k];
		auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
		auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
		auto toggler = MenuItemToggler::create(off, on, nullptr);
		toggler->setScale(0.7f);
		_buttonMenu->addChild(toggler);
		toggler->setPosition(_buttonMenu->convertToNodeSpace({colX, firstY - k * rowH}));
		_checkboxes.push_back(toggler);

		const char* text = (reason >= 0 && reason < 8) ? kReasonNames[reason] : "?";
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
		label->setScale(0.6f);
		GameToolbox::limitLabelWidth(label, 230.f, 0.6f, 0.4f);
		label->setAnchorPoint({0.f, 0.5f});
		label->setPosition({colX + 16.f, firstY - k * rowH});
		_mainLayer->addChild(label, 10);
	}

	// "Report" button ButtonSprite(width 100) sizeMult 1.1 at (cx, bottom + 24) (FUN_1400bf960: +0x174 = 1.1)
	auto reportSpr = ButtonSprite::create("Report", 100, 0, 1.0f);
	auto reportBtn = MenuItemSpriteExtra::create(reportSpr, [this](Node* s) { onReport(s); });
	reportBtn->setSizeMult(1.1f);
	_buttonMenu->addChild(reportBtn);
	reportBtn->setPosition(_buttonMenu->convertToNodeSpace({cx, bottom + 24.f}));
	return true;
}

void ReportPopup::onClose(ax::Node*)
{
	close();
}

// Report button (FUN_1400c0f80 / FUN_1400c05d0): no reason checked -> "Please select at least one reason."
// (FLAlertLayer "Report", width 250, OK); otherwise the confirm alert "Confirm Report" (Cancel / Report, width 380).
void ReportPopup::onReport(ax::Node*)
{
	std::vector<int> checked;
	for (size_t k = 0; k < _checkboxes.size(); ++k)
		if (_checkboxes[k]->isToggled())
			checked.push_back(info.reasons[k]);
	if (checked.empty())
	{
		AlertLayer::create("Report", "Please select at least one reason.", "OK", 250.f, [](Node*) {})->show();
		return;
	}
	// TODO(decomp): the confirm description (FUN_1400c05d0, 0xc05d0) also adds the content-type words
	// ("comment" / "post" / "message" / "friend request") and "by <cg>name</c>"; only the reason lines are built.
	std::string desc;
	for (int r : checked)
	{
		desc += "\n- <cy>";
		desc += (r >= 0 && r < 8) ? kReasonNames[r] : "?";
		desc += "</c>";
	}
	AlertLayer::create("Confirm Report", desc, "Cancel", "Report", 380.f, [](Node*) {},
		[this, checked](Node*) {
			ReportNet::sendReport(info, checked);
			// GD: "Report received" TextAlertPopup, then the popup closes (FUN_1400c0f80)
			// TODO(dep): TextAlertPopup port (none in OpenDash yet); a plain alert for now.
			AlertLayer::create("", "Report received", "OK", [](Node*) {})->show();
			close();
		})->show();
}

namespace ReportNet
{
// reportGJContent.php (FUN_14025ead0, 0x25ead0): "type=%i&targetID=%i&special=%i&reasons=%s&accountID=%i&gjp2=%s&secret=%s"
// + "&messageID=%lli" when messageID > 0. reasons = the checked ids joined with ",".
bool sendReport(const ReportInfo& info, const std::vector<int>& checked)
{
	if (checked.empty())
		return false;
	std::string reasons;
	for (size_t k = 0; k < checked.size(); ++k)
	{
		if (k)
			reasons += ",";
		reasons += std::to_string(checked[k]);
	}
	std::string post = "type=" + std::to_string(info.type) + "&targetID=" + std::to_string(info.targetID) +
		"&special=" + std::to_string(info.special) + "&reasons=" + reasons +
		"&accountID=" + std::to_string(GameToolbox::accountID()) + "&gjp2=" + GameToolbox::accountGJP2() +
		"&secret=" + GameToolbox::kGJSecret;
	if (info.messageID > 0)
		post += "&messageID=" + std::to_string(info.messageID);
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/reportGJContent.php", post,
		ax::network::HttpRequest::Type::POST, [](ax::network::HttpClient*, ax::network::HttpResponse*) {});
	return true;
}
}

// ---- smoke entry (shr_report:<type>): 1 Level, 3 Comment, 4 Post, 6 Request ... ----
#include "SmokeRegistry.h"
OD_SMOKE_UI(shr_report)
{
	ReportInfo info;
	info.type = std::atoi(arg.c_str());
	if (info.type <= 0)
		info.type = ReportType::Comment;
	info.targetID = 4242;
	info.special = 1;
	info.nameA = "Solar_Kite";
	info.nameB = "Nice level, the wave part is great!";
	info.reasons = ReportPopup::reasonsForType(info.type);
	if (auto popup = ReportPopup::create(info))
		popup->show();
}
