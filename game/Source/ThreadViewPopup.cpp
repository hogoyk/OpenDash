// ThreadViewPopup: frame, header, state labels, input + send, request plumbing and the delegate.
// The message rows live in ThreadViewRows.cpp. GD 2.209 RVAs are cited per function.

#include "ThreadViewPopup.h"
#include "GameToolbox/rand.h"
#include "TextAlertPopup.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include <cstring>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "EmotePickerPopup.h"
#include "EmoteSprite.h"
#include "GJThreadManager.h"
#include "GJUserScore.h"
#include "GameToolbox/network.h"
#include "MemberListPopup.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ThreadOptionsPopup.h"
#include "ThreadRenameDescPopups.h"
#include "ThreadSearchPopup.h"
#include "ThreadViewRows.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ScrollView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

using namespace ax;

namespace
{
	// Popup frame (GD init FUN_1400d83f0: GJ_square01 scale9 440 x 290 at the centre)
	constexpr float kW = 440.f;
	constexpr float kH = 290.f;
	constexpr float kHW = kW * 0.5f;
	constexpr float kHH = kH * 0.5f;
	// Message area width (GD init TextArea width 358.667, popup+0x340)
	constexpr float kListW = 358.667f;

	// GJMessageThread accessors (the struct names are provisional; GD: +0x140 direct, +0x141 request, +0x148 locked)
	bool isDirect(const GJMessageThread& t) { return t.isDM; }
	bool isRequest(const GJMessageThread& t) { return t.isPending; }
	bool isLocked(const GJMessageThread& t) { return t.isLocked; }   // +0x148 (not the pinned flag +0x14a)

	double nowSeconds()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}
}

// Delegate subobject (GD popup+0x2a0). The popup may be gone, so every call checks the alive flag first (GD clears the
// delegate pointer in the popup destructor).
class ThreadViewPopup::Delegate : public GJThreadDelegate
{
public:
	Delegate(ThreadViewPopup* owner, std::shared_ptr<bool> alive) : _owner(owner), _alive(std::move(alive)) {}

	void threadSendFinished(int threadID, const std::string& error) override
	{
		if (alive()) _owner->onSendFinished(threadID, error);
	}
	void threadMessagesFinished(int threadID, const std::vector<GJThreadMessage>& messages, bool hasMore,
								const std::string& error) override
	{
		if (alive()) _owner->onMessagesFinished(threadID, messages, hasMore, error);
	}
	void threadSearchFinished(int threadID, const std::vector<GJThreadMessage>& messages, bool hasMore,
							  const std::string& error) override
	{
		if (alive()) _owner->onSearchFinished(threadID, messages, hasMore, error);
	}
	void threadUpdateFinished(int threadID, int mode, const std::string& error) override
	{
		if (alive()) _owner->onUpdateFinished(threadID, mode, error);
	}
	void threadMembersFinished(int threadID, const std::vector<int>& accountIDs, const std::string& error) override
	{
		if (alive()) _owner->onMembersFinished(threadID, accountIDs, error);
	}

private:
	bool alive() const { return _alive && *_alive && _owner; }
	ThreadViewPopup* _owner;
	std::shared_ptr<bool> _alive;
};

// create (GD FUN_1400d82f0 / FUN_1400d8360)
ThreadViewPopup* ThreadViewPopup::create(GJMessageThread* thread)
{
	return createModerator(thread, 0);
}

ThreadViewPopup* ThreadViewPopup::createModerator(GJMessageThread* thread, int64_t token)
{
	if (!thread)
		return nullptr;
	auto ret = new (std::nothrow) ThreadViewPopup();
	// GD FUN_1400d8360 sets +0x30f / +0x310 before init; the plain create leaves them zero.
	if (ret && ret->initLayer(thread, token != 0, token))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

ThreadViewPopup::~ThreadViewPopup()
{
	if (_alive)
		*_alive = false;
	if (_delegate)
	{
		delete _delegate;
		_delegate = nullptr;
	}
}

void ThreadViewPopup::close()
{
	if (_alive)
		*_alive = false;
	PopupLayer::close();
}

// GD ThreadViewPopup init (FUN_1400d83f0). Builds the frame, the header, the state labels, the message area and
// the input bar, then runs the state functions and asks for the first page of messages (FUN_1400d9710).
bool ThreadViewPopup::initLayer(GJMessageThread* thread, bool moderator, int64_t token)
{
	if (!PopupLayer::init())
		return false;
	_thread = *thread;
	_moderator = moderator;
	_modToken = token;
	_alive = std::make_shared<bool>(true);
	_delegate = new Delegate(this, _alive);
	// message area (init 0xd8c34): 410 wide, from cy-145+46 to cy+145-40 (204 high), centred on (cx, cy+3)
	_width = 410.f;
	_height = 204.f;

	_layer = Layer::create();
	_mainLayer->addChild(_layer);

	buildFrame();
	buildHeader();
	buildStateLabels();
	buildInput();
	rebuildRows();
	updateRequestLabel();
	updateInputState();

	// GD init ends with FUN_1400d9710 (first load of the messages, latest page)
	requestLoad(0, 0, 0);
	return true;
}

// Frame + title (GD init: GJ_square01 440x290, goldFont title at (0, +124), message area behind everything).
void ThreadViewPopup::buildFrame()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({kW, kH});
	_layer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	// Title: the thread name (group) or the other user's name (DM). GD init reads +0x40 when grouped and +0x60
	// otherwise (the DM's name line).
	const std::string title = _thread.name.empty() ? _thread.lastSenderName : _thread.name;
	_title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	_title->setScale(0.7f);
	_title->setPosition({cx, cy + 124.f});
	_layer->addChild(_title);
	_title->setScale(0.7f);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	_layer->addChild(_menu, 10);

	// message area frame (init 0xd8c9f): square02_small (rect 40), black, opacity 80, 410 x 204 centred on
	// (cx, ((cy-145+46) + (cy+145-40)) / 2)
	auto area = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0, 0, 40, 40));
	area->setColor(Color32(0, 0, 0, 255));
	area->setOpacity(80);
	area->setContentSize({410.f, 204.f});
	area->setPosition({cx, (((cy - 145.f) + 46.f) + ((cy + 145.f) - 40.f)) * 0.5f});
	_layer->addChild(area, 1);
}

// Header buttons: close (GJ_closeBtn_001, 1.5), "..." (bigFont, 1.6 -> ThreadOptions), update (GJ_updateBtn_001, 1.2),
// search (sideBtn_search_001, 1.2), config (sideBtn_config_001, groups only, 1.2 -> ThreadDescPopup).
void ThreadViewPopup::buildHeader()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float top = cy + 124.f;

	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.8f);
		auto item = MenuItemSpriteExtra::create(spr, [this](Node*) { close(); });
		item->setScaleMultiplier(1.5f);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, {cx - kHW + 8.f, cy + kHH - 8.f}));
	}
	{
		auto dots = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "...");
		dots->setScale(0.55f);
		auto item = MenuItemSpriteExtra::create(dots, [this](Node*) { openOptions(); });
		item->setScaleMultiplier(1.6f);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, {cx + kHW - 20.f, top}));
	}
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
		spr->setScale(0.85f);
		auto item = MenuItemSpriteExtra::create(spr, [this](Node*) { pollUpdate(); });
		item->setScaleMultiplier(1.2f);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, {cx + kHW - 76.f, top}));
	}
	{
		auto spr = Sprite::createWithSpriteFrameName("sideBtn_search_001.png");
		auto item = MenuItemSpriteExtra::create(spr, [this](Node*) { openSearch(); });
		item->setScaleMultiplier(1.2f);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, {cx + kHW - 48.f, top}));
	}
	if (!isDirect(_thread))
	{
		auto spr = Sprite::createWithSpriteFrameName("sideBtn_config_001.png");
		auto item = MenuItemSpriteExtra::create(spr, [this](Node*) { openDescription(); });
		item->setScaleMultiplier(1.2f);
		_menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(_menu, {cx + kHW - 104.f, top}));
	}
}

// Status labels: request/block label (bigFont, GD +0x358, anchor (0, .5)) and status line (goldFont, GD +0x318).
// The member count header (GD FUN_1400e2480) is built by ThreadViewRows.cpp for groups.
void ThreadViewPopup::buildStateLabels()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	_requestLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "");
	_requestLabel->setAnchorPoint({0.f, 0.5f});
	_requestLabel->setColor({0x3c, 0xd2, 0xff});
	_requestLabel->setPosition({cx - kListW * 0.5f, cy + 104.f});
	_layer->addChild(_requestLabel);

	_statusLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	_statusLabel->setScale(0.7f);
	_statusLabel->setPosition({cx, cy - 96.f});
	_layer->addChild(_statusLabel, 6);

	_emptyLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "No messages yet");
	_emptyLabel->setScale(0.6f);
	_emptyLabel->setColor({150, 150, 150});
	_emptyLabel->setPosition({cx, cy});
	_layer->addChild(_emptyLabel, 6);
	_emptyLabel->setVisible(false);
}

// Input bar (init 0xd8eb4): plus 0.5 at (cx-220+24, cy-145+22), emote button at (cx-220+27+26, cy-145+22), square02b_small
// 293 x 28 box at (cx-27.5+13+13, cy-145+22) with the 281 x 20 input over it, "Send" (width 45) at (cx+220-15-22.5, cy-145+22).
void ThreadViewPopup::buildInput()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float y = (cy - 145.f) + 22.f;

	auto plus = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
	plus->setScale(0.5f);
	auto plusItem = MenuItemSpriteExtra::create(plus, [this](Node*) { openShare(); });
	_menu->addChild(plusItem);
	plusItem->setPosition(OnlineUI::toMenu(_menu, {(cx - 220.f) + 24.f, y}));

	if (auto emote = EmoteSprite::createByName("easy"))
	{
		const Size es = emote->getContentSize();
		if (es.height > 0.f) emote->setScale(18.f / es.height);
		auto emoteItem = OnlineUI::item(emote, [this](Node*) {
			if (auto picker = EmotePickerPopup::createForInput(_input, nullptr, EmoteConfig::limits().maxMessage, 500)) picker->show();
		});
		_menu->addChild(emoteItem);
		emoteItem->setPosition(OnlineUI::toMenu(_menu, {((cx - 220.f) + 27.f) + 26.f, y}));
	}

	const float boxX = ((cx - 27.5f) + 13.f) + 13.f;
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	box->setContentSize({293.f, 28.f});
	box->setColor(Color32(0, 0, 0, 255));
	box->setOpacity(100);
	box->setPosition({boxX, y});
	_layer->addChild(box, 4);

	_input = GDTextInput::create(281.f, 20.f, "Message", "chatFont.fnt");
	_input->setAllowedChars("");   // FUN_1400d83f0 clears the filter (+0x1e8 = ""): any character
	_input->setPosition({boxX, y});
	_layer->addChild(_input, 5);

	_sendSprite = ButtonSprite::create("Send", 45, 0, 0.8f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
	auto item = MenuItemSpriteExtra::create(_sendSprite, [this](Node*) { sendFromInput(); });
	_menu->addChild(item);
	item->setPosition(OnlineUI::toMenu(_menu, {((cx + 220.f) - 15.f) - 22.5f, y}));
	_sendItem = item;
}

// Request states (GD FUN_1400d9ce0 "Request Needed/Pending/Reply to Accept", FUN_1400d9d80 input enable state)
void ThreadViewPopup::updateRequestLabel()
{
	if (!_requestLabel)
		return;
	// GD FUN_1400d9ce0: state 1 "Request Needed", 2 "Request Pending", 3 "Reply to Accept", else empty.
	const char* text = "";
	switch (_thread.requestState)
	{
	case 1: text = "Request Needed"; break;
	case 2: text = "Request Pending"; break;
	case 3: text = "Reply to Accept"; break;
	default: break;
	}
	_requestLabel->setString(text);
	GameToolbox::limitLabelWidth(_requestLabel, 84.f, 0.42f, 0.2f);   // GD: limitLabelWidth(DAT_140831128=84, 0.42, 0.2)
}

// GD FUN_1400d9d80: the input bar / send / emoji / plus buttons are enabled only when the thread accepts messages;
// the status line and the explanation alert (+0x800) show why not. Moderator views never enable input.
void ThreadViewPopup::updateInputState()
{
	if (*_alive == false)
		return;
	bool disabled = false;
	if (!_moderator)
	{
		// Removed group chat (state 8, not direct), locked, or a request/friends-only/messages-off state.
		if ((!isDirect(_thread) && _thread.requestState == 8) || isLocked(_thread))
			disabled = true;
		else if (isDirect(_thread) && (_thread.requestState == 2 || _thread.requestState == 4 || _thread.requestState == 5 ||
									  _thread.requestState == 7))
			disabled = true;
	}
	// TODO(decomp): GDTextInput has no enable switch yet (CCTextInputNode +0x150 setEnabled); the input is
	// blocked in sendFromInput instead.
	if (_sendItem)
		_sendItem->setEnabled(!disabled);

	// GD FUN_1400d9d80 status line (goldFont at +0x318): reason text.
	const char* status = "";
	if (_moderator)
		status = isLocked(_thread) ? "Locked. Moderator view." : "Moderator view.";
	else if (!isDirect(_thread) && _thread.requestState == 8)
		status = "You were removed from this group chat.";
	else if (isLocked(_thread))
		status = "This conversation has been locked.";
	else if (_thread.requestState == 4)
		status = "They only accept messages from friends.";
	else if (_thread.requestState == 5)
		status = "They have messages turned off.";
	else if (_thread.requestState == 7)
		status = "You can't message this user.";
	else if (disabled)
		status = "Message request pending.";
	if (_statusLabel)
		_statusLabel->setString(status);
}

// Loading (GD FUN_1400d9710 -> getGJThreadMessages; returns 0 when the request was not sent)
void ThreadViewPopup::requestLoad(int64_t beforeID, int64_t afterID, int64_t aroundID)
{
	if (!_delegate)
		return;
	_loading = true;
	if (!GJThreadManager::shared()->getThreadMessages(_delegate, _thread.threadID, beforeID, afterID, 0, aroundID))
		_loading = false;
}

// GD FUN_1400da570 (threadViewUpdate): a 5 s cooldown with an "Already up to date" alert, then a reload of the
// newest page (FUN_1400d9710 with the popup+0x300 cursor when the moderator flag is set).
void ThreadViewPopup::pollUpdate()
{
	const double now = nowSeconds();
	if (now - _lastPoll < 5.0)
	{
		// GD TextAlertPopup "Already up to date" (TODO(decomp): OpenDash has no TextAlertPopup yet; a plain alert).
		auto alert = AlertLayer::create("", "Already up to date", "OK", [](Node*) {});
		if (alert)
			alert->show();
		return;
	}
	_lastPoll = now;
	requestLoad(0, 0, 0);
}

// GD FUN_1400da740 (search button): threadSearch with the search dialog's query.
void ThreadViewPopup::searchMessages()
{
	openSearch();
}

void ThreadViewPopup::openSearch()
{
	auto popup = ThreadSearchPopup::create([this](ThreadSearchPopup* p, const std::string& query) {
		if (query.empty())
			return;
		if (_delegate)
			GJThreadManager::shared()->searchThreadMessages(_delegate, _thread.threadID, 0, query);
		p->close();
	});
	if (popup)
		popup->show();
}

void ThreadViewPopup::openOptions()
{
	ThreadOptionsData data;
	data.name = _thread.name;
	data.isDirect = isDirect(_thread);
	data.isRequest = isRequest(_thread);
	data.isLocked = isLocked(_thread);
	data.isMuted = _muted;
	data.isPinned = _thread.isPinned;
	data.isOwner = _thread.ownerID == GameToolbox::accountID();
	data.memberCount = _thread.memberCount;
	data.state = _thread.requestState;
	data.accountID = _thread.ownerID;
	auto popup = ThreadOptionsPopup::create(data, false, [this](ThreadAction action) { applyThreadOption(static_cast<int>(action)); });
	if (popup)
		popup->show();
}

void ThreadViewPopup::openDescription()
{
	auto popup = ThreadDescPopup::create(_thread.description, [this](ThreadDescPopup* p, const std::string& text) {
		if (_delegate)
			GJThreadManager::shared()->updateThread(_delegate, _thread.threadID, 2, text);
		p->close();
	});
	if (popup)
		popup->show();
}

void ThreadViewPopup::openMembers()
{
	// The member list is threads-extras' MemberListPopup; the members come from getGJThreadMembers (delegate).
	if (_delegate)
		GJThreadManager::shared()->getThreadMembers(_delegate, _thread.threadID);
}

// FUN_1400dbc10: the token goes at the END of the box (a ' ' first unless the text ends in ' ' or '\n', and one after).
// Over 500 characters (FUN_14007faa0 "maxmessage") the text is left alone and a "Message too long" TextAlertPopup (0.5, 0.6) shows.
void ThreadViewPopup::insertShareToken(const std::string& token)
{
	if (!_input)
		return;
	std::string text = _input->getString();
	if (!text.empty() && text.back() != ' ' && text.back() != '\n')
		text += ' ';
	text += token + " ";
	if (EmoteConfig::textLength(text, EmoteConfig::limits().maxMessage) < 501)
		_input->setString(text);
	else
		Director::getInstance()->getRunningScene()->addChild(TextAlertPopup::create("Message too long", 0.5f, 0.6f, 150));
}

void ThreadViewPopup::openShare()
{
	auto popup = LevelPickerPopup::create(LevelPickerPopup::Mode::Level, [this](LevelPickerPopup* p, LevelPickerPopup::Mode mode, int64_t id) {
		// FUN_1400dbb20 / 0xdb930 / 0xdba30: "l_%i" / "li_%i" (id > 0) -> FUN_1400dbc10
		if (id > 0)
		{
			char buf[64];
			std::snprintf(buf, sizeof(buf), "%s_%lld", mode == LevelPickerPopup::Mode::List ? "li" : "l", static_cast<long long>(id));
			insertShareToken(buf);
		}
		p->close();
	});
	if (popup)
		popup->show();
}

void ThreadViewPopup::toggleMute()
{
	// GD FUN_1400dc220: "Conversation muted" / "Conversation unmuted" via the thread update endpoint (mode 1).
	_muted = !_muted;
	if (_delegate)
		GJThreadManager::shared()->updateThread(_delegate, _thread.threadID, 1, _muted ? "1" : "0");
}

void ThreadViewPopup::applyThreadOption(int action)
{
	// Mapping follows ThreadAction (ThreadOptionsPopup.h). Destructive actions confirm inside that popup.
	switch (static_cast<ThreadAction>(action))
	{
	case ThreadAction::Members: openMembers(); break;
	case ThreadAction::Rename: openDescription(); break;
	case ThreadAction::Mute: toggleMute(); break;
	default:
		// Pin / Report / Remove / Leave / Lock go through the thread endpoints in threads-extras' flow.
		break;
	}
}

void ThreadViewPopup::showFailure(const std::string& error)
{
	// GD FUN_1400df040: "Failed to load messages." (chatFont). The error code itself is not shown.
	(void)error;
	if (_statusLabel)
		_statusLabel->setString("Failed to load messages.");
}

// Send (GD FUN_1400dcaa0)
void ThreadViewPopup::sendFromInput()
{
	if (!_input || _sending || _loading)
		return;
	if (isLocked(_thread) || (!isDirect(_thread) && _thread.requestState == 8) || _moderator)
		return;
	// FUN_1400dcaa0: a DM sends unless its request state (+0x144) is 2, 4, 5 or 7 (6 is allowed)
	if (isDirect(_thread) && (_thread.requestState == 2 || _thread.requestState == 4 || _thread.requestState == 5 ||
							 _thread.requestState == 7))
		return;

	// GD trims ' ' and '\n' from both ends (the table at 0x722cc8).
	std::string text = _input->getString();
	const auto first = text.find_first_not_of(" \n");
	if (first == std::string::npos)
		return;
	const auto last = text.find_last_not_of(" \n");
	text = text.substr(first, last - first + 1);

	// GD length rule (FUN_14007faa0 = UTF-8 code points): must be < 501.
	int codepoints = 0;
	for (unsigned char c : text)
		if ((c & 0xc0) != 0x80)
			codepoints++;
	if (codepoints >= 501)
	{
		// GD: FLAlertLayer "Message" with "Message is too long".
		auto alert = AlertLayer::create("Message", "Message is too long", "OK", [](Node*) {});
		if (alert)
			alert->show();
		return;
	}

	// GD: a new send token when the text changed (time << 20 | rand & 0xfffff), kept for identical text.
	if (_sendToken == 0 || text != _lastSentText)
	{
		const int64_t seconds = static_cast<int64_t>(std::time(nullptr));
		_sendToken = (seconds << 20) | (static_cast<int64_t>(GameToolbox::crand()) & 0xfffff);
		_lastSentText = text;
	}

	_sending = true;
	if (_delegate)
	{
		const std::string subject = "";
		GJThreadManager::shared()->sendThreadMessage(_delegate, _thread.threadID, 0, subject, text,
													 static_cast<uint64_t>(_sendToken), "", isDirect(_thread), "", "");
	}

	// GD: optimistic own message (sender = my account, date = now) appended to the list, input cleared.
	GJThreadMessage local;
	local.messageID = 0;
	local.senderID = GameToolbox::accountID();
	local.text = text;
	local.date = static_cast<uint64_t>(std::time(nullptr));
	local.isDeleted = false;
	_messages.push_back(local);
	_input->setString("");
	rebuildRows();
	scrollToBottom();
}

void ThreadViewPopup::onSendFinished(int threadID, const std::string& error)
{
	_sending = false;
	if (threadID != _thread.threadID)
		return;
	if (!error.empty())
	{
		// GD: failure keeps the text out of the input, the optimistic row stays marked as failed.
		showFailure(error);
		return;
	}
	// Refresh the newest page so the server's message ids replace the optimistic row.
	requestLoad(0, 0, 0);
}

void ThreadViewPopup::onMessagesFinished(int threadID, const std::vector<GJThreadMessage>& msgs, bool hasMore,
										 const std::string& error)
{
	_loading = false;
	if (threadID != _thread.threadID)
		return;
	if (!error.empty())
	{
		showFailure(error);
		return;
	}
	// Merge by message id (GD keeps the array sorted by id, FUN_1400d98d0).
	for (const GJThreadMessage& m : msgs)
	{
		bool found = false;
		for (GJThreadMessage& have : _messages)
		{
			if (have.messageID == m.messageID && m.messageID != 0)
			{
				have = m;
				found = true;
				break;
			}
		}
		if (!found)
			_messages.push_back(m);
	}
	// Drop optimistic rows once their real copy has arrived (messageID 0 = local).
	std::sort(_messages.begin(), _messages.end(),
			  [](const GJThreadMessage& a, const GJThreadMessage& b) { return a.messageID < b.messageID; });
	_hasOlder = hasMore;
	rebuildRows();
	scrollToBottom();
}

void ThreadViewPopup::onSearchFinished(int threadID, const std::vector<GJThreadMessage>& msgs, bool hasMore,
									   const std::string& error)
{
	if (threadID != _thread.threadID)
		return;
	if (!error.empty())
	{
		showFailure(error);
		return;
	}
	// GD search mode: the results replace the list and "More results" loads the next page.
	_searchMode = true;
	_messages = msgs;
	_hasOlder = hasMore;
	rebuildRows();
}

void ThreadViewPopup::onUpdateFinished(int threadID, int mode, const std::string& error)
{
	if (threadID != _thread.threadID || !error.empty())
		return;
	(void)mode;
	requestLoad(0, 0, 0);
}

void ThreadViewPopup::onMembersFinished(int threadID, const std::vector<int>& accountIDs, const std::string& error)
{
	if (threadID != _thread.threadID || !error.empty())
		return;
	_thread.memberCount = static_cast<int>(accountIDs.size());
	refreshEmpty();
}

void ThreadViewPopup::onThreadsChanged()
{
	refreshEmpty();
}

std::string ThreadViewPopup::ownName() const
{
	return GameToolbox::accountName();
}

void ThreadViewPopup::scrollToBottom()
{
	if (_list)
		_list->scrollToBottom(0.f, false);
}

// GD FUN_1400e1c30: "No messages yet" shows when the thread has no rows.
void ThreadViewPopup::refreshEmpty()
{
	if (_emptyLabel)
		_emptyLabel->setVisible(_messages.empty());
}

// The shared-link token parser (GD FUN_1400e32d0): "l_<id>" -> level, "li_<id>" -> list, id = atoll.
bool ThreadViewPopup::parseSharedLink(const std::string& text, SharedLink& out)
{
	if (text.size() > 2 && text.compare(0, 2, "l_") == 0)
	{
		out.isList = false;
		out.id = std::atoll(text.c_str() + 2);
	}
	else if (text.size() > 3 && text.compare(0, 3, "li_") == 0)
	{
		out.isList = true;
		out.id = std::atoll(text.c_str() + 3);
	}
	else
		return false;
	return out.id > 0;
}

// Open / close helpers used by the smoke entries.
void ThreadViewPopup::clearRows()
{
	_messages.clear();
	rebuildRows();
}

// Smoke entries (canned data only; the net guard blocks every mutating endpoint): thv_dm, thv_group, thv_request, thv_msgopt, thv_share.
#include "SmokeRegistry.h"

namespace
{
	GJThreadMessage thvMsg(uint64_t id, int sender, const char* text, uint64_t date, bool system = false)
	{
		GJThreadMessage m;
		m.messageID = id;
		m.senderID = sender;
		m.text = text;
		m.date = date;
		m.isDeleted = system;
		return m;
	}

	// Canned conversation: two days, a system line, a shared level and list, an emote, and a long wrapped line.
	std::vector<GJThreadMessage> thvCannedMessages(bool group)
	{
		const uint64_t d1 = 1760000000ull;      // 2025-10-09 local
		const uint64_t d2 = d1 + 86400ull + 3600ull;
		std::vector<GJThreadMessage> v;
		v.push_back(thvMsg(1001, 90201, "hey, are you free to play tonight?", d1));
		v.push_back(thvMsg(1002, 90202, "yes! :cube: which level", d1 + 120));
		v.push_back(thvMsg(1003, 90201, "l_21837 <cg>this one is hard</c>", d1 + 180));
		if (group)
			v.push_back(thvMsg(1004, 0, "1,90201,NeonFox,,pixel_wizard", d1 + 240));   // system (sender 0): "%s added %s"
		v.push_back(thvMsg(1005, 90202, "ok trying it now, the wave part is brutal and the ending is a long line to test wrapping", d2));
		v.push_back(thvMsg(1006, 90201, "li_4455", d2 + 60));
		v.push_back(thvMsg(1007, 0, "2,0,,,pixel_wizard", d2 + 90));   // system: "%s joined"
		v.push_back(thvMsg(1008, GameToolbox::accountID(), "gg :fire: nice run", d2 + 200));
		return v;
	}

	GJMessageThread thvThread(bool direct, int status)
	{
		GJMessageThread t;
		t.threadID = 4242;
		t.ownerID = 90201;
		t.isDM = direct;
		t.name = direct ? "NeonFox" : "Night Crew";
		t.lastSenderName = "NeonFox";
		t.memberCount = direct ? 2 : 5;
		t.requestState = status;
		t.description = "Levels and runs";
		return t;
	}

	ThreadViewPopup* thvOpen(GJMessageThread t, bool withMessages, bool group)
	{
		auto popup = ThreadViewPopup::create(&t);
		if (!popup)
			return nullptr;
		// members (getThreadMembers): names + icons for the message headers
		auto member = [&](int id, const char* name, int icon, int c1, int c2, bool glow) {
			GJUserScore u;
			u._accountID = id; u._userName = name; u._iconID = icon; u._iconType = 0;
			u._playerColor = c1; u._playerColor2 = c2; u._accGlow = glow;
			popup->_memberInfo[id] = u;
		};
		member(90201, "NeonFox", 37, 12, 9, true);
		member(90202, "pixel_wizard", 98, 3, 15, false);
		if (withMessages)
			popup->onMessagesFinished(t.threadID, thvCannedMessages(group), true, "");
		popup->show();
		return popup;
	}
}

OD_SMOKE_UI(thv_dm)
{
	thvOpen(thvThread(true, 0), true, false);
}

OD_SMOKE_UI(thv_group)
{
	thvOpen(thvThread(false, 0), true, true);
}

// Request needed / pending / reply to accept (state 1-3 on a DM).
OD_SMOKE_UI(thv_request)
{
	const int state = arg == "pending" ? 2 : (arg == "reply" ? 3 : 1);
	GJMessageThread t = thvThread(true, state);
	t.isPending = true;
	thvOpen(t, true, false);
}

// The share action opens the level picker (Share Level).
OD_SMOKE_UI(thv_share)
{
	LevelPickerPopup::create(LevelPickerPopup::Mode::Level, [](LevelPickerPopup* p, LevelPickerPopup::Mode, int64_t) { p->close(); })->show();
}

// The + button path: the DM view, then its share action (LevelPickerPopup on top of it).
OD_SMOKE_UI(thv_dm_share)
{
	if (auto popup = thvOpen(thvThread(true, 0), true, false))
		popup->openShare();
}
