#include "FriendRequestPopup.h"

#include <cstdio>
#include <cstdlib>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJSocialManager.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "SmokeRegistry.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

FriendRequestPopup* FriendRequestPopup::create(const FriendRequestRow& row, bool sent)
{
	auto ret = new FriendRequestPopup();
	if (ret && ret->init(row, sent))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool FriendRequestPopup::init(const FriendRequestRow& r, bool isSent)
{
	if (!PopupLayer::init())
		return false;
	row = r;
	sent = isSent;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	// panel GJ_square02 340 x 190 (FriendRequestPopup::init)
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"));
	bg->setContentSize({340.f, 190.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title: "Sent Request" / "Friend Request" (bigFont) at (cx, cy + 95 - 16)
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"),
		sent ? "Sent Request" : "Friend Request");
	title->setPosition({cx, cy + 95.f - 16.f});
	_mainLayer->addChild(title, 10);

	// status line under the title (loadFromGJFriendRequest): "Sent you a friend request" / "Friend request sent"
	auto status = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
		sent ? "Friend request sent" : "Sent you a friend request");
	status->setScale(0.5f);
	status->setPosition({cx, cy + 95.f - 16.f - 20.f});
	_mainLayer->addChild(status, 10);

	// message box (square02b_001, 290 x 80) with the TextArea message (chatFont)
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"));
	box->setContentSize({290.f, 80.f});
	box->setPosition({cx, cy - 4.f});
	_mainLayer->addChild(box, 5);
	const std::string msg = row.comment.empty() ? std::string(" ") : row.comment;
	auto text = TextArea::create(msg, "chatFont.fnt", 0.6f, 280.f, {0.5f, 0.5f}, 14.f);
	text->colorAllCharactersTo(Color32(0, 0, 0, 255));   // TODO(decomp): message text colour not verified
	text->setPosition({cx, cy - 4.f});
	_mainLayer->addChild(text, 6);

	// age line "%s ago" (chatFont) under the box
	if (!row.timeAgo.empty())
	{
		auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), row.timeAgo);
		age->setScale(0.6f);
		age->setPosition({cx, cy - 4.f - 40.f - 8.f});
		_mainLayer->addChild(age, 10);
	}

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	// close (GJ_closeBtn_001 at (cx - 170 + 5, cy + 95 - 5))
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"),
		[this](Node* s) { onClose(s); });
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 170.f + 5.f, cy + 95.f - 5.f}));

	// action buttons: sent -> Cancel; received -> Accept, Ignore, Block. TODO(decomp): row positions not verified.
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	auto addBtn = [&](const char* caption, const char* tex, float x, std::function<void(Node*)> cb) {
		auto spr = ButtonSprite::create(caption, 80, 0, 0.6f, false, bigFont, GameToolbox::getTextureString(tex), 30.f);
		auto btn = MenuItemSpriteExtra::create(spr, cb);
		btn->setSizeMult(1.2f);
		_buttonMenu->addChild(btn);
		btn->setPosition(_buttonMenu->convertToNodeSpace({x, cy - 76.f}));
	};
	if (sent)
		addBtn("Cancel", "GJ_button_06.png", cx, [this](Node* s) { onRemoveClicked(s); });
	else
	{
		addBtn("Accept", "GJ_button_01.png", cx - 100.f, [this](Node* s) { onAcceptClicked(s); });
		addBtn("Ignore", "GJ_button_04.png", cx, [this](Node* s) { onIgnoreClicked(s); });
		addBtn("Block", "GJ_button_06.png", cx + 100.f, [this](Node* s) { onBlockClicked(s); });
	}
	return true;
}

void FriendRequestPopup::onClose(Node*)
{
	close();
}

void FriendRequestPopup::onAcceptClicked(Node*)
{
	GJSocialManager::getInstance()->acceptFriendRequest(row.user._accountID, row.requestID);
	close();
}

void FriendRequestPopup::onIgnoreClicked(Node*)
{
	// TODO(decomp): exact FUN_14039fc60 confirm text (the "...ignored under Ignored." sentence is partial)
	auto alert = AlertLayer::create("Ignore",
		"Are you sure you want to <cl>ignore</c> this request? You can find it under <cy>Ignored</c>.",
		"Back", "Ignore", [](Node*) {},
		[this](Node*) {
			GJSocialManager::getInstance()->deleteFriendRequests({row.user._accountID}, false);
			close();
		});
	alert->show();
}

void FriendRequestPopup::onRemoveClicked(Node*)
{
	GJSocialManager::getInstance()->deleteFriendRequests({row.user._accountID}, true);
	close();
}

void FriendRequestPopup::onBlockClicked(Node*)
{
	// FriendRequestPopup::onBlock: "Confirm Block" alert (Back / Block) with the full block warning text
	auto desc = std::string("Are you sure you want to block <cg>") + row.user._userName +
		"</c>?\nThey will no longer be able to:\n-View your <cy>profile</c>.\n-Send you a <cl>friend request</c>.\n"
		"-Send you <cp>messages</c>, and all older messages from them will be <cr>deleted</c>.";
	auto alert = AlertLayer::create("Confirm Block", desc, "Back", "Block", [](Node*) {},
		[this](Node*) {
			GJSocialManager::getInstance()->blockUser(row.user._accountID);
			close();
		});
	alert->show();
}

// Smoke entry: fr_popup shows a received friend request from a canned sender.

OD_SMOKE_UI(fr_popup)
{
	const bool sent = arg == "sent";
	FriendRequestRow r;
	if (auto s = GJUserScore::createWithResponse("1:Solar_Kite:2:712:9:6:10:3:11:7:14:0:16:90123"))
	{
		r.user = *s;
		delete s;
	}
	r.requestID = 311;
	r.comment = "hey, want to play some levels together?";
	r.timeAgo = "3 days ago";
	FriendRequestPopup::create(r, sent)->show();
}
