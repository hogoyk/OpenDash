#include "MessagesProfilePage.h"

#include <algorithm>
#include <new>
#include <cstdio>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJMessagePopup.h"
#include "GJSocialManager.h"
#include "InboxCells.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "SmokeRegistry.h"
#include "SocialCells.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// messages per page: the server default (TODO(decomp): the page size the 2.209 loadPage requests)
	const int kPageSize = 10;

	std::string pageKey(bool sent, int page)
	{
		char buf[64];
		std::snprintf(buf, sizeof(buf), "messages_%i_%i", sent ? 1 : 0, page);
		return buf;
	}
}

MessagesProfilePage* MessagesProfilePage::create(bool sent)
{
	auto ret = new (std::nothrow) MessagesProfilePage();
	if (ret && ret->init(sent))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

MessagesProfilePage::~MessagesProfilePage()
{
	if (_alive) *_alive = false;
}

// MessagesProfilePage::init (2.209 0x472750): 440 x 290 GJ_square01 panel, title, page info, back, sent toggle,
// select-all / delete, page arrows, update, the list.
bool MessagesProfilePage::init(bool sent)
{
	if (!PopupLayer::init())
		return false;
	_sent = sent;
	_alive = std::make_shared<bool>(true);
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({440.f, 290.f});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg, -1);

	// title "Old Messages" / "Old Sent Messages" (bigFont, limit 185 @0.8) at (cx, cy + 145 - 20)
	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), sent ? "Old Sent Messages" : "Old Messages");
	_title->setPosition({cx, cy + 125.f});
	GameToolbox::limitLabelWidth(_title, 185.f, 0.8f, 0.f);
	_mainLayer->addChild(_title, 20);

	// page info (goldFont, anchor right) at (cx + 220 - 10, cy + 125)
	_pageInfo = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), " ");
	_pageInfo->setAnchorPoint({1.f, 0.5f});
	_pageInfo->setPosition({cx + 210.f, cy + 125.f});
	_mainLayer->addChild(_pageInfo, 20);

	_errorMsg = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorMsg->setScale(0.6f);
	_errorMsg->setPosition({cx, cy});
	_errorMsg->setVisible(false);
	_mainLayer->addChild(_errorMsg, 10);

	_loading = LoadingCircle::create();
	_loading->setPosition({cx, cy});
	_loading->setVisible(false);   // 2.209 init: hidden until loadPage shows it
	_mainLayer->addChild(_loading, 10);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 10);

	// back (GJ_backBtn, sizeMult 1.6) at (cx - 210, cy + 135)
	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_backBtn_001.png"),
		[this](Node* s) { onClose(s); });
	backBtn->setSizeMult(1.6f);
	_buttonMenu->addChild(backBtn);
	backBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 210.f, cy + 135.f}));

	// the other box: accountBtn_messagessent at (cx + 210, cy + 135) (inbox only)
	if (!_sent)
	{
		auto sentBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("accountBtn_messagessent_001.png"),
			[this](Node* s) { onSentMessages(s); });
		_buttonMenu->addChild(sentBtn);
		sentBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 210.f, cy + 135.f}));
	}

	// select all (threadBtn_selectAll, 1.4) and delete (threadBtn_delete, 1.2) with the "(n)" count (bigFont 0.4); hidden while nothing
	// is selected (FUN_1404732c0). TODO(decomp): the 2.209 bottom-bar offsets (FUN_140473110 / FUN_1404732c0 CCPoint args).
	auto selectSpr = Sprite::createWithSpriteFrameName("threadBtn_selectAll_001.png");
	_selectAllBtn = MenuItemSpriteExtra::create(selectSpr, [this](Node* s) { onSelectAll(s); });
	_selectAllBtn->setSizeMult(1.4f);
	_buttonMenu->addChild(_selectAllBtn);
	_selectAllBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 199.f, cy - 124.f}));

	_selectionCount = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "");
	_selectionCount->setScale(0.4f);
	_selectionCount->setPosition({cx - 168.f, cy - 124.f});
	_mainLayer->addChild(_selectionCount, 10);

	auto delSpr = Sprite::createWithSpriteFrameName("threadBtn_delete_001.png");
	_deleteBtn = MenuItemSpriteExtra::create(delSpr, [this](Node* s) { onDeleteSelected(s); });
	_deleteBtn->setSizeMult(1.2f);
	_buttonMenu->addChild(_deleteBtn);
	_deleteBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 136.f, cy - 124.f}));

	// update (GJ_updateBtn, sizeMult 1.5) at (cx + 210, cy - 134); hidden until the messages are shown (2.209)
	_updateBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png"),
		[this](Node* s) { onUpdate(s); });
	_updateBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(_updateBtn);
	_updateBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 210.f, cy - 134.f}));
	_updateBtn->setVisible(false);

	// page arrows (GJ_arrow_01_001, 0.8; the next one flipped) at cx -/+ 195
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSpr->setScale(0.8f);
	_prevBtn = MenuItemSpriteExtra::create(prevSpr, [this](Node* s) { onPrevPage(s); });
	_prevBtn->setSizeMult(2.0f);
	_buttonMenu->addChild(_prevBtn);
	_prevBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 195.f, cy}));

	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setScale(0.8f);
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node* s) { onNextPage(s); });
	_nextBtn->setSizeMult(2.0f);
	_buttonMenu->addChild(_nextBtn);
	_nextBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + 195.f, cy}));

	_prevBtn->setVisible(false);
	_nextBtn->setVisible(false);
	_selectionCount->setVisible(false);
	_deleteBtn->setVisible(false);

	loadPage(0);
	return true;
}

// loadPage (2.209 0x473ff0): a cached page ("messages_<sent>_<page>") is shown without a request; otherwise the
// page is fetched. The page is kept as the current one (GD 0x31c) for the arrows.
void MessagesProfilePage::loadPage(int page)
{
	_page = std::max(0, page);
	// 2.209 loadPage start: loading shown, update / error hidden, prev shown from page 1 on
	_loading->setVisible(true);
	_updateBtn->setVisible(false);
	_errorMsg->setVisible(false);
	_prevBtn->setVisible(_page > 0);
	untoggleAll();
	if (const auto* cached = InboxNet::storedMessages(_sent, _page))
	{
		showMessages(*cached, _page);
		return;
	}
	const auto alive = _alive;
	const int wanted = _page;
	InboxNet::getUserMessages(_sent, _page, _total, [this, alive, wanted](const std::string& key, bool ok, const InboxNet::MessagesPage& page) {
		if (!*alive || key != pageKey(_sent, wanted))
			return;   // isCorrect: only the page still on screen may answer
		if (!ok)
			showFailed(false);
		else
			showMessages(page, wanted);
	});
}

void MessagesProfilePage::reloadPage()
{
	loadPage(_page);
}

// loadMessagesFinished (2.209 0x4745b0): the list, then the page buttons from the server's info
void MessagesProfilePage::showMessages(const InboxNet::MessagesPage& page, int requestedPage)
{
	_page = requestedPage;
	_total = page.total;
	_loading->setVisible(false);
	_updateBtn->setVisible(true);   // loadMessagesFinished: the update button shows once the box is loaded
	setupMessagesBrowser(page.messages);
	setupPageInfo(page);
	if (page.messages.empty())
		showFailed(true);
}

// FUN_140474710 (2.209 0x474710): "Nothing found" for an empty box, "Something went wrong..." on failure
void MessagesProfilePage::showFailed(bool empty)
{
	_loading->setVisible(false);
	_errorMsg->setString(empty ? "Nothing found" : "Something went wrong...");
	_errorMsg->setVisible(true);
}

// setupPageInfo (2.209 0x473210 family): prev while offset != 0, next while offset + count < total
void MessagesProfilePage::setupPageInfo(const InboxNet::MessagesPage& page)
{
	_prevBtn->setVisible(page.offset != 0);
	_nextBtn->setVisible(page.offset + page.count < page.total);
}

// setupCommentsBrowser (2.209 0x474420 / 0x338030 in 2.2081): a 340 x 196 list at (cx - 170, cy - 103)
void MessagesProfilePage::setupMessagesBrowser(const std::vector<GJUserMessage>& msgs)
{
	if (_list)
		_list->removeFromParent();
	_list = nullptr;
	_cells.clear();
	_messages = msgs;
	updateSelectionCount();
	if (msgs.empty())
		return;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	auto view = ui::ListView::create();
	view->setDirection(ui::ScrollView::Direction::VERTICAL);
	view->setBounceEnabled(true);
	view->setScrollBarEnabled(false);
	view->setClippingEnabled(true);
	view->setClippingType(ui::Layout::ClippingType::SCISSOR);
	view->setContentSize({340.f, 196.f});
	int index = 0;
	for (const auto& m : _messages)
	{
		auto cell = GJMessageCell::create(m, index++, 340.f, 50.f);   // CustomListView type 17 = 50 px
		cell->onToggle = [this](const GJUserMessage& msg, bool on) {
			for (auto* c : _cells)
				if (c->message.messageID == msg.messageID) c->setSelected(on);
			updateSelectionCount();
		};
		cell->onView = [this](const GJUserMessage& msg) {
			GJMessagePopup::create(msg, _sent)->show();
		};
		cell->onDelete = [this](const GJUserMessage& msg) {
			auto alert = AlertLayer::create("Delete", "Are you sure you want to <cr>delete</c> this <cg>message</c>?", "Cancel", "Delete",
				[](Node*) {}, [this, msg](Node*) {
					std::vector<int> ids{msg.messageID};
					deleteSelected(ids);
				});
			alert->show();
		};
		cell->onViewProfile = [](const GJUserMessage& msg) {
			(void)msg;   // TODO: ProfilePage::create(accountID, false)->show() (the profile page owner)
		};
		_cells.push_back(cell);
		view->pushBackCustomItem(cell);
	}
	if (msgs.size() * 50.f <= 196.f)
		view->setBounceEnabled(false);
	_list = createSocialListFrame(view, 340.f, 196.f);
	_mainLayer->addChild(_list, 5);
	_list->setPosition({cx - 170.f, cy - 103.f});
}

void MessagesProfilePage::untoggleAll()
{
	for (auto* c : _cells)
		c->setSelected(false);
	updateSelectionCount();
}

// FUN_1404732c0 (2.209 0x4732c0): "(n)" and the delete button show while n > 0
void MessagesProfilePage::updateSelectionCount()
{
	int n = 0;
	for (auto* c : _cells)
		if (c->selected) n++;
	char buf[32];
	std::snprintf(buf, sizeof(buf), "(%i)", n);
	_selectionCount->setString(buf);
	_selectionCount->setVisible(n > 0);
	_deleteBtn->setVisible(n > 0);
}

void MessagesProfilePage::onClose(Node*)
{
	// 2.209 onClose 0x473d40: the sent box reopens the inbox; the inbox returns to MessageThreadsPage (FUN_1400d3440),
	// which is not ported yet (TODO: MessageThreadsPage::create(...)->show()).
	if (_sent)
		MessagesProfilePage::create(false)->show();
	close();
}

void MessagesProfilePage::onUpdate(Node*)
{
	// upd_messages (2.209 0x473380): once per 5 s (getTimeLeft == 0): stamp, invalidate the box, fetch the page again
	if (InboxNet::updateTimeLeft("upd_messages") != 0)
		return;
	InboxNet::makeTimeStamp("upd_messages");
	InboxNet::invalidateMessages(_sent);
	loadPage(_page);
}

void MessagesProfilePage::onPrevPage(Node*)
{
	loadPage(_page - 1);
}

void MessagesProfilePage::onNextPage(Node*)
{
	loadPage(_page + 1);
}

// 2.209 0x473490: the sent box replaces this popup
void MessagesProfilePage::onSentMessages(Node*)
{
	MessagesProfilePage::create(true)->show();
	close();
}

// FUN_140473110 (2.209 0x473110): all selected -> none, otherwise every row selected
void MessagesProfilePage::onSelectAll(Node*)
{
	int selected = 0;
	for (auto* c : _cells)
		if (c->selected) selected++;
	const bool all = selected == static_cast<int>(_cells.size());
	for (auto* c : _cells)
		c->setSelected(!all);
	updateSelectionCount();
}

// onDeleteSelected (2.209 0x473530): nothing selected -> "Nothing here..." / "No messages selected."
void MessagesProfilePage::onDeleteSelected(Node*)
{
	std::vector<int> ids;
	for (auto* c : _cells)
		if (c->selected) ids.push_back(c->message.messageID);
	if (ids.empty())
	{
		AlertLayer::create("Nothing here...", "No messages selected.", "OK", [](Node*) {})->show();
		return;
	}
	auto alert = AlertLayer::create("Delete", "Are you sure you want to <cr>delete</c> the selected <cg>messages</c>?", "Cancel", "Delete",
		[](Node*) {}, [this, ids](Node*) { deleteSelected(ids); });
	alert->show();
}

// deleteSelected (2.209 0x473820): deleteUserMessages, then the box is refreshed. TODO(decomp): the
// "Deleting Messages..." / "Messages removed" UploadActionPopup (not ported yet); a failure shows the alert text.
void MessagesProfilePage::deleteSelected(const std::vector<int>& ids)
{
	const auto alive = _alive;
	const bool single = ids.size() == 1;
	InboxNet::deleteUserMessages(ids, _sent, [this, alive, single, ids](bool ok, int) {
		if (!*alive)
			return;
		if (!ok)
		{
			AlertLayer::create("Failed", "Failed. Please try again later.", "OK", [](Node*) {})->show();
			return;
		}
		for (int id : ids)
		{
			if (single)
				InboxNet::messageWasRemoved(id, _sent);
		}
		if (!single)
			InboxNet::invalidateMessages(_sent);
		loadPage(_page);
	});
}

// Smoke entries: ui:inbox_msgs[:sent] shows the canned inbox through the real parser and cache (InboxNet::handleMessagesResponse).
namespace
{
	// "<record>|<record>#<total>:<offset>:<count>"; record = 1:id:2:acc:3:uid:4:b64url(subject):5:b64(xor 14251):6:name:7:age:8:read:9:sender
	std::string cannedInbox(bool sent)
	{
		// subjects / bodies: base64url("...") (body XOR "14251" then base64, see GJUserMessage::create)
		const char* subjects[] = {"U2F5IGhp", "VGhhbmtzIQ", "R29vZCBsdWNr", "Q2FsbCBtZQ"};
		const char* names[] = {"NeonFox", "pixel_wizard", "Solar_Kite", "Nightjar"};
		const char* ages[] = {"2 days", "5 hours", "1 week", "3 days"};
		std::string out;
		for (int i = 0; i < 4; i++)
		{
			if (i) out += "|";
			out += "1:" + std::to_string(9000 + i) + ":2:" + std::to_string(700 + i) + ":3:" + std::to_string(5 + i) +
				   ":4:" + subjects[i] + ":5:" + "" + ":6:" + names[i] + ":7:" + ages[i] + ":8:" + (i % 2 ? "1" : "0") +
				   ":9:" + (sent ? "1" : "0");
		}
		out += "#4:0:4";
		return out;
	}
}

OD_SMOKE_UI(inbox_msgs)
{
	const bool sent = arg == "sent";
	InboxNet::handleMessagesResponse(pageKey(sent, 0), cannedInbox(sent), nullptr);
	MessagesProfilePage::create(sent)->show();
}

// Netlog check (not a screen): ui:inbox_actions sends the mutating / marking requests so their POST bodies appear as
// BLOCKED lines in OPENDASH_NETLOG (delete single + multi, sent-box delete, body download, reward claim, notifications).
OD_SMOKE_UI(inbox_actions)
{
	InboxNet::deleteUserMessages({9000}, false, nullptr);
	InboxNet::deleteUserMessages({9000, 9001, 9002}, false, nullptr);
	InboxNet::deleteUserMessages({9003}, true, nullptr);
	InboxNet::downloadUserMessage(9000, false, nullptr);
	InboxNet::claimNotificationReward(4000, nullptr);
	InboxNet::getNotifications(0, 0, nullptr);
	InboxNet::getUserMessages(false, 0, 0, nullptr);
}
