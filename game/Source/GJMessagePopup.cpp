#include "GJMessagePopup.h"

#include <new>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJSocialManager.h"
#include "InboxNet.h"
#include "LoadingCircle.h"
#include "OnlineUI.h"
#include "MenuItemSpriteExtra.h"
#include "NewThreadPopup.h"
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

GJMessagePopup* GJMessagePopup::create(const GJUserMessage& msg, bool sent)
{
	auto ret = new (std::nothrow) GJMessagePopup();
	if (ret && ret->init(msg, sent))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

GJMessagePopup::~GJMessagePopup()
{
	if (_alive) *_alive = false;
}

// GJMessagePopup::init (2.209 0x3a09d0); the body and button row come from loadFromGJMessage (0x3a1400).
bool GJMessagePopup::init(const GJUserMessage& msg, bool sent)
{
	if (!PopupLayer::init())
		return false;
	_message = msg;
	_sent = sent;
	_alive = std::make_shared<bool>(true);
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"));
	bg->setContentSize({420.f, 240.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg, -1);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	_mainLayer->addChild(_menu, 10);

	// subject (bigFont, scale 0.6): the title
	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), _message.subject.empty() ? " " : _message.subject);
	_title->setPosition({cx, cy + 104.f});
	_title->setScale(0.6f);
	_mainLayer->addChild(_title);

	// "From: name" / "To: name" (goldFont, scale 0.6) under the title
	_from = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
		std::string(_message.isSender ? "To: " : "From: ") + _message.userName);
	_from->setScale(0.6f);
	_from->setPosition(_title->getPosition() + Vec2(0.f, -20.f));
	_mainLayer->addChild(_from);

	// loading circle (scale 0.8, hidden unless the body has to be downloaded)
	_loading = LoadingCircle::create();
	_loading->setScale(0.8f);
	_loading->setPosition({cx, cy - 4.f});
	_loading->setVisible(false);
	_mainLayer->addChild(_loading, 10);

	// "Something went wrong..." (goldFont, scale 0.6, z 10), hidden
	_error = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_error->setScale(0.6f);
	_error->setPosition({cx, cy});
	_error->setVisible(false);
	_mainLayer->addChild(_error, 10);

	// close (GJ_closeBtn_001, scale 0.8, size mult 1.6) at (cx - 205, cy + 115)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node* s) { onClosePopup(s); });
	closeBtn->setSizeMult(1.6f);
	_menu->addChild(closeBtn);
	closeBtn->setPosition(_menu->convertToNodeSpace({cx - 205.f, cy + 115.f}));

	// body box (square02b_001, 370 x 130, colour 130,64,33, opacity 75, z -1)
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"));
	box->setContentSize({370.f, 130.f});
	box->setPosition({cx, cy});
	box->setColor(Color32(130, 64, 33, 255));
	box->setOpacity(75);
	_mainLayer->addChild(box, -1);

	// "<age> ago" (chatFont, scale 0.6, opacity 225, anchor right) at (cx + 202, cy + 108)
	if (!_message.age.empty())
	{
		auto age = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), _message.age + " ago");
		age->setAnchorPoint({1.f, 0.5f});
		age->setScale(0.6f);
		age->setOpacity(225);
		age->setPosition({cx + 202.f, cy + 108.f});
		_mainLayer->addChild(age);
	}

	// report (GJ_reportBtn_001, scale 0.6, size mult 1.2) at (cx - 200, cy - 110): received messages only
	// TODO(decomp): the callback FUN_1403a1de0 -> FUN_1400bf430 (report popup for this message) is not wired yet
	if (!_message.isSender)
	{
		auto reportSpr = Sprite::createWithSpriteFrameName("GJ_reportBtn_001.png");
		reportSpr->setScale(0.6f);
		auto reportBtn = MenuItemSpriteExtra::create(reportSpr, [](Node*) {});
		reportBtn->setSizeMult(1.2f);
		_menu->addChild(reportBtn);
		reportBtn->setPosition(_menu->convertToNodeSpace({cx - 200.f, cy - 110.f}));
	}

	// a message without its body fetches it first (loading shown); otherwise loadFromGJMessage builds it now
	if (!_message.body.empty())
	{
		loadFromGJMessage();
	}
	else
	{
		_loading->setVisible(true);
		const auto alive = _alive;
		const int id = _message.messageID;
		InboxNet::downloadUserMessage(id, _message.isSender, [this, alive](int, bool ok, const GJUserMessage& full) {
			if (!*alive)
				return;
			_loading->setVisible(false);
			if (!ok)
			{
				_error->setVisible(true);
				return;
			}
			_message.body = full.body;
			loadFromGJMessage();
		});
	}
	return true;
}

// GJMessagePopup::loadFromGJMessage (2.209 0x3a1400): the body (chatFont, width 319, "No message" while empty) in the
// box, then Reply (received only) / Remove / Block (received only) at (cx, cy - 98), 35 apart, scale 0.55
void GJMessagePopup::loadFromGJMessage()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	if (_body)
		_body->removeFromParent();
	for (auto* item : _buttons)
		item->removeFromParent();
	_buttons.clear();

	const std::string text = _message.body.empty() ? std::string("No message") : _message.body;
	_body = TextArea::create(text, "chatFont.fnt", 1.f, 319.f, {0.f, 0.5f}, 20.f);
	_body->setAnchorPoint({0.f, 0.5f});   // GD loadFromGJMessage: vfunc 0x120 (0, 0.5) after create
	_mainLayer->addChild(_body, 6);
	_body->setPosition({cx + (370.f - 319.f) * 0.5f - 185.f, cy});

	std::vector<ax::Node*> row;
	if (!_message.isSender)
	{
		auto replySpr = ButtonSprite::create("Reply", 80, 0, 0.55f, true, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
		auto reply = MenuItemSpriteExtra::create(replySpr, [this](Node* s) { onReply(s); });
		_menu->addChild(reply);
		row.push_back(reply);
		_buttons.push_back(reply);
	}
	auto removeSpr = ButtonSprite::create("Remove", 65, 0, 0.55f, true, bigFont, GameToolbox::getTextureString("GJ_button_04.png"), 26.f);
	auto remove = MenuItemSpriteExtra::create(removeSpr, [this](Node* s) { onRemove(s); });
	_menu->addChild(remove);
	row.push_back(remove);
	_buttons.push_back(remove);
	if (!_message.isSender)
	{
		auto blockSpr = ButtonSprite::create("Block", 65, 0, 0.55f, true, bigFont, GameToolbox::getTextureString("GJ_button_06.png"), 26.f);
		auto block = MenuItemSpriteExtra::create(blockSpr, [this](Node* s) { onBlock(s); });
		_menu->addChild(block);
		row.push_back(block);
		_buttons.push_back(block);
	}
	OnlineUI::alignItemsHorisontally(row, 35.f, _menu->convertToNodeSpace({cx, cy - 98.f}));
}

void GJMessagePopup::onClosePopup(Node*)
{
	close();
}

// onReply (2.209 0x3a1400 button): a direct message to the sender (NewThreadPopup::openDirectMessage, FUN_1400f2e50)
void GJMessagePopup::onReply(Node*)
{
	NewThreadPopup::openDirectMessage(_message.accountID, _message.userName);
}

// onRemove (2.209 0x3a1a10): "Delete" confirm, then deleteUserMessages for this one id
void GJMessagePopup::onRemove(Node*)
{
	const auto alive = _alive;
	auto alert = AlertLayer::create("Delete", "Are you sure you want to <cr>delete</c> this <cg>message</c>?", "Cancel", "Delete",
		[](Node*) {}, [this, alive](Node*) {
			if (!*alive)
				return;
			const int id = _message.messageID;
			InboxNet::deleteUserMessages({id}, _sent, [this, alive, id](bool ok, int) {
				if (!*alive)
					return;
				if (!ok)
				{
					AlertLayer::create("Failed", "Failed. Please try again later.", "OK", [](Node*) {})->show();
					return;
				}
				InboxNet::messageWasRemoved(id, _sent);
				close();
			});
		});
	alert->show();
}

// onBlock (2.209 0x3a1ba0): confirm, then GJSocialManager::blockUser (FUN_1404e... net agent)
void GJMessagePopup::onBlock(Node*)
{
	const std::string name = _message.userName;
	const std::string text = "Are you sure you want to block <cg>" + name + "</c>?\n<cg>" + name +
		"</c> will no longer be able to:\n- <cy>View your profile</c>\n- <cl>Send messages</c>\n- <cp>Send friend requests</c>\n- <cr>Messages from this user will be removed</c>";
	const int accountID = _message.accountID;
	auto alert = AlertLayer::create("Block", text, "Cancel", "Block", [](Node*) {}, [accountID](Node*) {
		GJSocialManager::getInstance()->blockUser(accountID);
	});
	alert->show();
}

// Smoke entry: ui:inbox_msg[:sent] shows one canned message (the body is already known, so no download request).
OD_SMOKE_UI(inbox_msg)
{
	GJUserMessage m;
	m.messageID = 9001;
	m.accountID = 700;
	m.userID = 5;
	m.subject = "Say hi";
	m.body = "Hey! Want to play some levels together tonight? I just finished my new one.";
	m.userName = "NeonFox";
	m.age = "2 days";
	m.isSender = arg == "sent";
	GJMessagePopup::create(m, m.isSender)->show();
}
