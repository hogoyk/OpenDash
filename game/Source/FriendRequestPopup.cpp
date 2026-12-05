#include "FriendRequestPopup.h"

#include <algorithm>
#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GJSocialManager.h"
#include "GameLevelManager.h"
#include "MenuItemSpriteExtra.h"
#include "ReportPopup.h"
#include "SmokeRegistry.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"

USING_NS_AX;

namespace
{
	// GameToolbox 0x70150: keeps the well-formed UTF-8 sequences and drops stray bytes and U+00A0
	std::string cleanText(const std::string& s)
	{
		std::string out;
		size_t i = 0;
		while (i < s.size())
		{
			const unsigned char c = (unsigned char)s[i];
			size_t n = 1;
			if ((c & 0xE0) == 0xC0) n = 2;
			else if ((c & 0xF0) == 0xE0) n = 3;
			else if ((c & 0xF8) == 0xF0) n = 4;
			else if (c >= 0x80) { ++i; continue; }
			if (i + n > s.size()) { ++i; continue; }
			bool ok = true;
			for (size_t k = 1; k < n; ++k)
				if (((unsigned char)s[i + k] & 0xC0) != 0x80) { ok = false; break; }
			if (!ok) { ++i; continue; }
			if (!(n == 2 && c == 0xC2 && (unsigned char)s[i + 1] == 0xA0))
				out.append(s, i, n);
			i += n;
		}
		return out;
	}
}

FriendRequestPopup* FriendRequestPopup::create(const FriendRequestRow& row, bool sent, bool ignored)
{
	auto ret = new FriendRequestPopup();
	if (ret && ret->init(row, sent, ignored))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// init 0x3a16e0 + loadFromGJFriendRequest 0x3a1ed0
bool FriendRequestPopup::init(const FriendRequestRow& r, bool isSent, bool isIgnored)
{
	if (!PopupLayer::init())
		return false;
	row = r;
	sent = isSent;
	ignored = isIgnored;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setOpacity(255);
	bg->setContentSize({340.f, 190.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition({cx, cy});

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 10);

	// title (bigFont, 0.6) at (cx, cy + 95 - 16); "From: " / "To: " + the name (goldFont, 0.6) 20 below
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), sent ? "Sent Request" : "Friend Request");
	title->setPosition({cx, (cy + 95.f) - 16.f});
	_mainLayer->addChild(title);
	title->setScale(0.6f);
	const std::string name = GameLevelManager::getInstance()->tryGetUsername(row.user._accountID);
	auto from = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), std::string(sent ? "To: " : "From: ") + name);
	from->setPosition(title->getPosition() + Vec2(0.f, -20.f));
	_mainLayer->addChild(from);
	from->setScale(0.6f);

	// close: GJ_closeBtn_001 at 0.8, size mult 1.6, at (cx - 170 + 5, cy + 95 - 5)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node* s) { onClose(s); });
	closeBtn->setSizeMult(1.6f);
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(_buttonMenu->convertToNodeSpace({(cx - 170.f) + 5.f, (cy + 95.f) - 5.f}));

	// the message box: square02b_001 290 x 80 at (cx, cy - 4), colour (0, 0, 0) (set after (130, 64, 33)), opacity 75
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0.f, 0.f, 80.f, 80.f));
	box->setContentSize({290.f, 80.f});
	_mainLayer->addChild(box, -1);
	box->setPosition({cx, cy - 4.f});
	box->setColor({0, 0, 0});
	box->setOpacity(75);

	// report (a received request with a message): GJ_reportBtn_001 at 0.6, size mult 1.2, at (cx - 170 + 5, cy - 95 + 8)
	if (!sent && !row.comment.empty())
	{
		auto reportSpr = Sprite::createWithSpriteFrameName("GJ_reportBtn_001.png");
		reportSpr->setScale(0.6f);
		auto reportBtn = MenuItemSpriteExtra::create(reportSpr, [this](Node* s) { onReportClicked(s); });
		reportBtn->setSizeMult(1.2f);
		_buttonMenu->addChild(reportBtn);
		reportBtn->setPosition(_buttonMenu->convertToNodeSpace({(cx - 170.f) + 5.f, (cy - 95.f) + 8.f}));
	}

	// the message (or the default line), shrunk from 1.0 to 0.7 between 70 and 180 visible characters
	std::string msg = row.comment;
	if (msg.empty()) msg = sent ? "Friend request sent" : "Sent you a friend request";
	msg = cleanText(msg);
	float scale = 1.f;
	const int len = EmoteText::visibleLength(msg, 5);
	if (len > 70)
		scale = ((float)(180 - std::min(len, 180)) / 180.f) * 0.3f + 0.7f;
	auto text = EmoteText::create(msg, "chatFont.fnt", 1.f, 231.f / scale, {0.5f, 0.5f}, 20.f);
	text->setDisableColor(true);
	_mainLayer->addChild(text);
	text->setPosition(Vec2(cx, cy - 4.f) + Vec2(0.f, 1.f));
	text->setScale(scale);

	// "%s ago" (chatFont 0.6, anchor (1, 0.5), black, opacity 225) at (cx + 170 - 8, cy + 95 - 12)
	if (!row.timeAgo.empty())
	{
		auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("{} ago", row.timeAgo));
		_mainLayer->addChild(age, 1);
		age->setAnchorPoint({1.f, 0.5f});
		age->setScale(0.6f);
		age->setColor({0, 0, 0});
		age->setOpacity(225);
		age->setPosition({(cx + 170.f) - 8.f, (cy + 95.f) - 12.f});
	}

	// buttons around (cx, cy - 95 + 22): ButtonSprite(caption, 65, 0, 0.55, absolute, bigFont, texture, 26)
	const Vec2 base(cx, (cy - 95.f) + 22.f);
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	auto addBtn = [&](const char* caption, const char* tex, Vec2 at, std::function<void(Node*)> cb) {
		auto spr = ButtonSprite::create(caption, 65, 0, 0.55f, true, bigFont, GameToolbox::getTextureString(tex), 26.f);
		auto btn = MenuItemSpriteExtra::create(spr, cb);
		_buttonMenu->addChild(btn);
		btn->setPosition(_buttonMenu->convertToNodeSpace(at));
	};
	if (sent)
		addBtn("Cancel", "GJ_button_06.png", base, [this](Node* s) { onRemoveClicked(s); });
	else
	{
		const float gap = ignored ? 50.f : 95.f;
		addBtn("Accept", "GJ_button_01.png", base + Vec2(-gap, 0.f), [this](Node* s) { onAcceptClicked(s); });
		if (!ignored)
			addBtn("Ignore", "GJ_button_04.png", base, [this](Node* s) { onIgnoreClicked(s); });
		addBtn("Block", "GJ_button_06.png", base + Vec2(gap, 0.f), [this](Node* s) { onBlockClicked(s); });
	}
	return true;
}

// 0x3a28a0 (GD's readFriendRequest there is behind GJFriendRequest +0x190, which create always sets: never sent)
void FriendRequestPopup::onClose(Node*)
{
	close();
}

// the request actions close the popup once sent; GD shows an UploadActionPopup instead (not ported)
void FriendRequestPopup::onAcceptClicked(Node*)
{
	GJSocialManager::getInstance()->acceptFriendRequest(row.user._accountID, row.requestID);
	close();
}

// 0x3a2720: "Ignore" confirm (Back / Ignore, 380); Ignore runs onRemove
void FriendRequestPopup::onIgnoreClicked(Node*)
{
	auto alert = AlertLayer::create("Ignore", "Ignore this request?\n<cy>They won't be notified.\nChange your mind under Ignored.</c>",
		"Back", "Ignore", 380.f, [](Node*) {}, [this](Node* s) { onRemoveClicked(s); });
	alert->show();
}

// onRemove 0x3a2b30: deleteFriendRequests(accountID, isSender = sent)
void FriendRequestPopup::onRemoveClicked(Node*)
{
	GJSocialManager::getInstance()->deleteFriendRequests({row.user._accountID}, sent);
	close();
}

// onBlock 0x3a2c60: "Confirm Block" (Back / Block on GJ_button_06, 380); Block runs blockUser (FLAlert_Clicked 0x3a3210)
void FriendRequestPopup::onBlockClicked(Node*)
{
	const std::string name = GameLevelManager::getInstance()->tryGetUsername(row.user._accountID);
	auto desc = fmt::format("Are you sure you want to block <cg>{}</c>?\nThey will no longer be able to:\n-View your <cy>profile</c>.\n"
							"-Send you a <cl>friend request</c>.\n-Send you <cp>messages</c>, and all older messages from them will be <cr>deleted</c>.",
							name);
	auto alert = AlertLayer::create("Confirm Block", desc, "Back", "Block", 380.f, [](Node*) {},
		[this](Node*) {
			GJSocialManager::getInstance()->blockUser(row.user._accountID);
			close();
		});
	if (alert->button2())
		if (auto* bs = dynamic_cast<ButtonSprite*>(alert->button2()->getNormalImage()))
			bs->updateBGImage(GameToolbox::getTextureString("GJ_button_06.png"));
	alert->show();
}

// 0x3a2ed0 -> 0xbffa0: a request from someone else with a message -> ReportPopup type 6 (Request)
void FriendRequestPopup::onReportClicked(Node*)
{
	if (row.user._accountID == GameToolbox::accountID() || row.comment.empty())
		return;
	ReportInfo info;
	info.type = ReportType::Request;
	info.targetID = row.requestID;
	const std::string name = GameLevelManager::getInstance()->tryGetUsername(row.user._accountID);
	info.nameA = name;
	info.nameC = name;
	info.nameB = row.comment;
	info.reasons = ReportPopup::reasonsForType(ReportType::Request);
	if (auto popup = ReportPopup::create(info))
		popup->show();
}

// Smoke entry: fr_popup[:sent|:ignored] shows a request from a canned sender.

OD_SMOKE_UI(fr_popup)
{
	const bool sent = arg == "sent";
	FriendRequestRow r;
	if (auto s = GJUserScore::createWithResponse("1:Solar_Kite:2:712:9:6:10:3:11:7:14:0:16:90123"))
	{
		r.user = *s;
		delete s;
	}
	GameLevelManager::getInstance()->storeUserName(r.user._userID, r.user._accountID, r.user._userName);
	r.requestID = 311;
	r.comment = "hey, want to play some levels together?";
	r.timeAgo = "3 days";
	FriendRequestPopup::create(r, sent, arg == "ignored")->show();
}
