#include "NewThreadPopup.h"

#include <cstdlib>
#include <new>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJThreadManager.h"
#include "GameManager.h"
#include "GameLevelManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "InfoAlertButton.h"
#include "GJUserScore.h"
#include "GJSocialManager.h"
#include "FriendPickerPopup.h"
#include "EmoteSprite.h"
#include "ThreadViewPopup.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "SmokeRegistry.h"
#include "TextAlertPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
// GD colour 0x5d341f (the dark box fill): the 2.209 code writes `mov word [rsp+50], 0x345d; mov byte [rsp+52], 0x1f`,
// so the ccColor3B bytes are r=0x5d g=0x34 b=0x1f (verified in the binary, init 0xee4e2 / 0xeebe4 / 0xeeed6).
const Color32 kBoxColour{0x5d, 0x34, 0x1f, 0xff};

// GD colour 0xf0f0f0 (threadBtn sprites, init 0xee82a / 0xee908).
const Color32 kToggleColour{0xf0, 0xf0, 0xf0, 0xff};

// GD 0x71fec0: the group-name allowed characters (97 bytes, copied by the init at 0xeecd1..0xeed12).
const char* const kGroupNameChars = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~";

// GD 0x6fee6c (red) / 0x6fee70 (white): the counter colours of FUN_1400f0010.
const Color32 kCounterRed{0xff, 0x00, 0x00, 0xff};
const Color32 kCounterWhite{0xff, 0xff, 0xff, 0xff};

// GD FUN_1400f0010 (RVA 0xf0010): the length counter. Opacity 100 below 70 %, 255 from 70 %, red from 90 %;
// the text is max - len (never negative). Colour is set before opacity (setColor clobbers opacity).
void updateCounter(Label* label, int len, int max)
{
	if (!label)
		return;
	const float fmax = static_cast<float>(max), flen = static_cast<float>(len);
	int alpha = 100;
	bool red = false;
	if (fmax * 0.7f <= flen)
	{
		alpha = 255;
		if (fmax * 0.9f <= flen)
			red = true;
	}
	label->setColor(red ? kCounterRed : kCounterWhite);
	label->setOpacity(static_cast<uint8_t>(alpha));
	const int left = max - len;
	label->setString(std::to_string(left < 0 ? 0 : left));
}

// Group descriptions and messages are cut at the limit (UTF-8 safe, like GD's char-count loop).
std::string cutToLimit(std::string s, int limit)
{
	if (static_cast<int>(s.size()) <= limit)
		return s;
	size_t n = static_cast<size_t>(limit);
	while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80)
		--n;
	s.resize(n);
	return s;
}
} // namespace

// GD FUN_1400f2fe0 (RVA 0xf2fe0): FLAlertLayer "Messaging Rules", 380 wide, scale 1, shown once (gv 0246).
void NewThreadPopup::showMessagingRules()
{
	auto gm = GameManager::getInstance();
	if (gm->getGameVariable("0246"))
		return;
	gm->setGameVariable("0246", true);
	AlertLayer::create("Messaging Rules",
		"1. <cr>Do not</c> harass, threaten, or bully other players.\n"
		"2. <cr>Do not</c> share personal info such as your address, passwords, or contact details.\n"
		"3. <cr>Do not</c> spam, scam, or send inappropriate content.\n"
		"4. <cr>Do not</c> try to bypass filters or safety systems.\n"
		"<cy>Messages are filtered automatically and may be reviewed when reported or flagged for safety.</c>\n"
		"<cl>Report or Block users who break these rules.</c>",
		"OK", 380.f, nullptr)
		->show();
}

// GD FUN_1400f2fe0 is reached from the threads page (FUN_1400d8170); nothing in this popup calls it.

// GD FUN_1400f2e50 (RVA 0xf2e50). gv 0218 (Safe Mode), 0219 (Offline Mode), 0243 (Disable Messaging).
void NewThreadPopup::openDirectMessage(int accountID, const std::string& userName)
{
	auto gm = GameManager::getInstance();
	if (gm->getGameVariable("0218") || gm->getGameVariable("0219") || gm->getGameVariable("0243"))
	{
		AlertLayer::create("Restricted", "This feature is disabled by <cy>Parental Controls</c>.", "OK", 250.f, nullptr)->show();
		return;
	}
	NewThreadPopup::create(accountID, userName)->show();
}

// GD FUN_1400eddb0 (RVA 0xeddb0): new + init + autorelease; a failed init is released (FUN_1400edfe0 returns 0).
NewThreadPopup* NewThreadPopup::create(int accountID, const std::string& userName)
{
	auto p = new (std::nothrow) NewThreadPopup();
	if (p && p->initLayer(accountID, userName))
	{
		p->autorelease();
		return p;
	}
	delete p;
	return nullptr;
}

// GD FUN_1400edfe0 (2.209 RVA 0xedfe0); positions are GD's formulas with cx = W/2, cy = H/2. setMode runs last.
bool NewThreadPopup::initLayer(int accountID, const std::string& userName)
{
	_accountID = accountID;
	_userName = userName;
	_isDM = true; // GD eddb0 writes 0x100 at +0x2e8: busy = 0, DM = 1
	if (!PopupLayer::init())
	{
		return false;
	}

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	// GD: layer +0x248 holds everything (buttons menu +0x228 at the origin).
	_layer = _mainLayer;

	// panel: GJ_square01 420 x 230 at the centre, z -2
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({420.f, 230.f});
	panel->setPosition({cx, cy});
	_layer->addChild(panel, -2);

	// title goldFont 0.7 at (cx, cy + 115 - 16); setMode rewrites it ("New Direct Message" / "New Group Chat")
	_title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "New Message");
	_title->setScale(0.7f);
	_title->setPosition({cx, cy + 99.f});
	_layer->addChild(_title);

	_menu = GDMenu::create();
	_menu->setPosition({0.f, 0.f});
	_layer->addChild(_menu, 10);

	// "To:" row (FUN_1400edfe0 lines 117-202)
	if (accountID < 1)
	{
		auto toLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "To:");
		toLabel->setAnchorPoint({0.f, 0.5f});
		toLabel->setScale(0.5f);
		toLabel->setPosition({cx - 180.f, cy + 70.f});
		_layer->addChild(toLabel);

		// square02b_small 320 x 24, fill 0x5d341f, at (cx + 20, cy + 70)
		auto field = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
		field->setContentSize({320.f, 24.f});
		field->setColor(kBoxColour);
		field->setPosition({cx + 20.f, cy + 70.f});
		_layer->addChild(field);

		// "Select user" bigFont 0.45, opacity 120, anchor (0, 0.5) at (cx - 132, cy + 70), z5
		_pickLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Select user");
		_pickLabel->setAnchorPoint({0.f, 0.5f});
		_pickLabel->setScale(0.45f);
		_pickLabel->setOpacity(120);
		_pickLabel->setPosition({cx - 132.f, cy + 70.f});
		_layer->addChild(_pickLabel, 5);

		// the transparent 320 x 24 pick button: whiteSquare60 scaled (5.33333, 0.4) and hidden (GD setVisible 0)
		auto pickSpr = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		pickSpr->setScaleX(5.33333f);
		pickSpr->setScaleY(0.4f);
		// FUN_1400f0d60: ignored while busy; FriendPickerPopup (FUN_1400e5ac0) over the stored friends list: one
		// tap-pick for a DM, a multi-selection for a group chat
		auto pickBtn = OnlineUI::item(pickSpr, [this](Node*) {
			if (_busy)
				return;
			std::vector<GJUserScore*> friends;
			if (auto* list = GJSocialManager::getInstance()->getStoredUserList(0))
				for (const auto& u : *list)
					friends.push_back(u.get());
			FriendPickerPopup::Options opts;
			opts.pickOnTap = _isDM;
			opts.selectable = !_isDM;
			opts.clearable = !_isDM;
			auto picker = FriendPickerPopup::create(friends, opts, [this](const std::vector<GJUserScore*>& picked) {
				_selectedIDs.clear();
				_selectedNames.clear();
				for (GJUserScore* u : picked)
				{
					_selectedIDs.push_back(u->_accountID);
					_selectedNames.push_back(u->_userName);
				}
				updatePicker();
			});
			if (picker)
				picker->show();
		});
		pickBtn->setOpacity(0); // hidden but still hit-testable (the sprite's own visibility is reset by the item)
		_menu->addChild(pickBtn);
		pickBtn->setPosition({cx + 20.f, cy + 70.f});
	}
	else
	{
		// GD: "To: %s" with GameLevelManager::tryGetUsername(accountID). OpenDash keeps the caller's name as a fallback
		// for an account its name cache has not seen ("-").
		std::string toName = GameLevelManager::getInstance()->tryGetUsername(_accountID);
		if (toName == "-" && !_userName.empty())
			toName = _userName;
		auto to = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "To: " + toName);
		to->setScale(0.5f);
		GameToolbox::limitLabelWidth(to, 360.f, 0.5f, 0.2f);
		to->setPosition({cx, cy + 79.f});
		_layer->addChild(to);
	}

	// close X: GJ_closeBtn_001 scale 0.8, sizeMult 1.5, at (cx - 202, cy + 107)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	_menu->addChild(closeBtn);
	closeBtn->setPosition({cx - 202.f, cy + 107.f});

	// DM toggle (threadBtn_dm_001, colour 0xf0f0f0, scale 0.9, sizeMult 1.2) at (cx - 180, cy - 93)
	// TODO(decomp): FUN_14006c360 builds the tag-1 / tag-2 on/off children; only the base sprite is drawn here.
	auto dmSpr = Sprite::createWithSpriteFrameName("threadBtn_dm_001.png");
	dmSpr->setColor(kToggleColour);
	dmSpr->setScale(0.9f);
	_dmItem = OnlineUI::item(dmSpr, [this](Node*) { onModeClicked(true); });
	_dmItem->setSizeMult(1.2f);
	_menu->addChild(_dmItem);
	_dmItem->setPosition({cx - 180.f, cy - 93.f});

	// group toggle (threadBtn_groupOn_001) at (cx - 142, cy - 93)
	auto groupSpr = Sprite::createWithSpriteFrameName("threadBtn_groupOn_001.png");
	groupSpr->setColor(kToggleColour);
	groupSpr->setScale(0.9f);
	_groupItem = OnlineUI::item(groupSpr, [this](Node*) { onModeClicked(false); });
	_groupItem->setSizeMult(1.2f);
	_menu->addChild(_groupItem);
	_groupItem->setPosition({cx - 142.f, cy - 93.f});

	// group icon picker: GJ_button_04 Scale9 29 x 29, scale 0.9, sizeMult 1.2, at (cx - 104, cy - 93), group only;
	// the picked emote (FUN_1400ef8e0) sits inside it
	auto emoteSpr = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_button_04.png"), Rect(0, 0, 40, 40));
	emoteSpr->setContentSize({29.f, 29.f});
	emoteSpr->setScale(0.9f);
	_groupIconBox = emoteSpr;
	_emoteItem = OnlineUI::item(emoteSpr, [this](Node* s) { onGroupIcon(s); });
	_emoteItem->setSizeMult(1.2f);
	_menu->addChild(_emoteItem);
	_emoteItem->setPosition({cx - 104.f, cy - 93.f});

	// info button: InfoAlertButton "Messages" scale 0.5 at (cx - 135, cy + 99)
	auto info = InfoAlertButton::create("Messages",
		"<cl>Direct Message: Private chat with another user. Friends are instant, non-friends get a message request.</c>\n"
		"<cy>Group Chat: Up to 10 users. The users you pick get an invite and join when they accept.</c>",
		0.5f);
	_menu->addChild(info);
	info->setPosition({cx - 135.f, cy + 99.f});

	// group name: square02b_small 360 x 26 at (cx, cy + 37), input 318 x 26 at (cx - 15, cy + 37) z5, counter z6
	auto groupBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
	groupBg->setContentSize({360.f, 26.f});
	groupBg->setColor(kBoxColour);
	groupBg->setPosition({cx, cy + 37.f});
	_layer->addChild(groupBg);
	_groupBg = groupBg;

	_groupName = OnlineUI::textField(318.f, 26.f, "Group name", 20);   // FUN_140070750 (0xeec64)
	_groupName->setAllowedChars(kGroupNameChars);
	_groupName->setCharLimit(20);
	_groupName->setPosition({cx - 15.f, cy + 37.f});
	_groupName->onTextChanged = [this](GDTextInput* in) { updateCounter(_groupCounter, static_cast<int>(in->getString().size()), 64); };
	_layer->addChild(_groupName, 5);

	_groupCounter = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "64");
	_groupCounter->setAnchorPoint({1.f, 0.5f});
	_groupCounter->setPosition({cx + 170.f, cy + 37.f});
	_layer->addChild(_groupCounter, 6);
	updateCounter(_groupCounter, 0, 64);

	// message box: square02b_001 360 x 90 at (cx, cy - 29); input 348 x 80 z5; counter "500" anchor (1, 0.5) at (cx + 200, cy + 101)
	_msgY = cy - 29.f;
	auto msgBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	msgBg->setContentSize({360.f, 90.f});
	msgBg->setColor(kBoxColour);
	msgBg->setPosition({cx, _msgY});
	_layer->addChild(msgBg);
	_msgBg = msgBg;
	// the input itself is (re)built by setMode (placeholder and limit depend on the mode)
	// TODO(decomp): GD CCTextInputNode 348 x 80 is multi-line with a TextArea (0.75, chatFont); GDTextInput is one line.

	_counter = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "500");
	_counter->setAnchorPoint({1.f, 0.5f});
	_counter->setPosition({cx + 200.f, cy + 101.f});
	_layer->addChild(_counter, 6);

	// send: ButtonSprite "Send" width 80, scale 0.6, sizeMult 1.1, at (cx, cy - 93)
	auto sendBtn = ButtonSprite::create("Send", 80, 0.f, 0.6f);
	_sendItem = OnlineUI::item(sendBtn, [this](Node*) { onSend(); });
	_sendItem->setSizeMult(1.1f);
	_menu->addChild(_sendItem);
	_sendItem->setPosition({cx, cy - 93.f});

	// plus: GJ_plusBtn_001 scale 0.5, sizeMult 1.3, at (cx + 186, cy - 93). GD gives it no selector.
	auto plusSpr = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
	plusSpr->setScale(0.5f);
	// FUN_1400f0300: LevelPickerPopup (ignored while busy); the pick goes into the message as "l_<id>" / "li_<id>"
	_plusItem = OnlineUI::item(plusSpr, [this](Node*) {
		if (_busy)
			return;
		auto popup = LevelPickerPopup::create(LevelPickerPopup::Mode::Level, [this](LevelPickerPopup* p, LevelPickerPopup::Mode mode, int64_t id) {
			// FUN_1400f0620: append "<token> " (a ' ' first unless the text ends in ' ' / '\n'); over the limit (DM: 500
			// with "maxmessage", group: 300 with "maxcomment") -> "Message too long" instead
			if (id > 0 && _message)
			{
				char buf[64];
				std::snprintf(buf, sizeof(buf), "%s_%lld ", mode == LevelPickerPopup::Mode::List ? "li" : "l", static_cast<long long>(id));
				std::string text = _message->getString();
				if (!text.empty() && text.back() != ' ' && text.back() != '\n')
					text += ' ';
				text += buf;
				const int maxEmotes = _isDM ? EmoteConfig::limits().maxMessage : EmoteConfig::limits().maxComment;
				if (EmoteConfig::textLength(text, maxEmotes) <= (_isDM ? 500 : 300))
					_message->setString(text);
				else
					Director::getInstance()->getRunningScene()->addChild(TextAlertPopup::create("Message too long", 0.5f, 0.6f, 150));
			}
			p->close();
		});
		if (popup)
			popup->show();
	});
	_plusItem->setSizeMult(1.3f);
	_menu->addChild(_plusItem);
	_plusItem->setPosition({cx + 186.f, cy - 93.f});
	// emoji button: the "easy" emote fitted to 18, sizeMult 1.4, at (cx + 153, cy - 93) -> FUN_1400ef5b0
	if (auto easy = EmoteSprite::createByName("easy"))
	{
		easy->fitTo(18.f);
		auto emoji = OnlineUI::item(easy, [this](Node* s) { onEmoji(s); });
		emoji->setSizeMult(1.4f);
		_menu->addChild(emoji);
		emoji->setPosition({cx + 153.f, cy - 93.f});
	}
	refreshGroupIcon();

	// the mode (FUN_1400efad0) runs last in GD: title, visibility, message placeholder and limit, picker label
	setMode(_isDM);
	return true;
}

NewThreadPopup::~NewThreadPopup()
{
	if (_picker)
		_picker->dismiss();
}

// GD FUN_1400ef790: the group icon picker. Ignored while busy; an open picker is closed, else a picker with no text
// target opens anchored at the button (its pick lands in emotePicked).
void NewThreadPopup::onGroupIcon(Node* sender)
{
	if (_busy)
		return;
	if (_picker)
	{
		_picker->close();
		_picker = nullptr;
		return;
	}
	if (!sender)
		return;
	const Vec2 anchor = sender->getParent()->convertToWorldSpace(sender->getPosition());
	_picker = EmotePickerPopup::createForInput(nullptr, &anchor, 0, 0, this);
	if (_picker)
		_picker->show();
}

// GD FUN_1400ef5b0: the emoji picker over the message box. DM: "maxmessage" emotes and 500 characters; group:
// "maxcomment" emotes and 300. An open picker is closed instead.
void NewThreadPopup::onEmoji(Node* sender)
{
	const int maxLength = _isDM ? 500 : 300;
	const int maxEmotes = _isDM ? EmoteConfig::limits().maxMessage : EmoteConfig::limits().maxComment;
	if (_picker)
	{
		_picker->close();
		_picker = nullptr;
		return;
	}
	if (!sender || !_message)
		return;
	const Vec2 anchor = sender->getParent()->convertToWorldSpace(sender->getPosition());
	_picker = EmotePickerPopup::createForInput(_message, &anchor, maxEmotes, maxLength, this);
	if (_picker)
		_picker->show();
}

void NewThreadPopup::emotePicked(EmotePickerPopup*, const EmoteInfo* info)
{
	if (!info || !info->name)
		return;
	_groupEmote = info->name;
	refreshGroupIcon();
}

void NewThreadPopup::emotePickerClosed(EmotePickerPopup* picker)
{
	if (_picker == picker)
		_picker = nullptr;
}

// GD FUN_1400ef8e0: empty the box, then the group emote (+0x328, "na" when unset) fitted to 18 at the box centre,
// tag 1, z 1
void NewThreadPopup::refreshGroupIcon()
{
	if (!_groupIconBox)
		return;
	_groupIconBox->removeAllChildren();
	if (auto emote = EmoteSprite::createByName(_groupEmote.empty() ? std::string("na") : _groupEmote))
	{
		emote->fitTo(18.f);
		const Size bs = _groupIconBox->getContentSize();
		emote->setPosition({bs.width * 0.5f, bs.height * 0.5f});
		emote->setTag(1);
		_groupIconBox->addChild(emote, 1);
	}
}

// GD FUN_1400ef710 (RVA 0xef710). Ignored while busy. Switching to DM drops every picked user but none (GD removes
// the picks only when there are more than one).
void NewThreadPopup::onModeClicked(bool dm)
{
	if (_busy || dm == _isDM)
		return;
	_isDM = dm;
	if (dm && _selectedIDs.size() > 1)
	{
		_selectedIDs.clear();
		_selectedNames.clear();
		updatePicker();
	}
	setMode(_isDM);
}

// GD FUN_1400efad0 (RVA 0xefad0). In DM the group name input is moved 3000 px off screen (GD's `+ _DAT_140831500`).
void NewThreadPopup::setMode(bool dm)
{
	_isDM = dm;
	if (_title)
	{
		_title->setString(dm ? "New Direct Message" : "New Group Chat");
		GameToolbox::limitLabelWidth(_title, 230.f, 0.7f, 0.4f);
	}
	// TODO(decomp): the DM / group toggle child states (FUN_14006c360 tag 1 / tag 2) are not drawn yet.
	if (_emoteItem)
		_emoteItem->setVisible(!dm);
	if (_plusItem)
		_plusItem->setVisible(dm);

	if (_groupBg)
		_groupBg->setVisible(!dm);
	if (_groupCounter)
		_groupCounter->setVisible(!dm);
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	if (_groupName)
	{
		// GD efad0: in DM the input is moved 3000 px down (off screen) and disabled; in group it returns home
		_groupName->setVisible(!dm);
		if (dm)
		{
			_groupName->detach();
			_groupName->setPosition({cx - 15.f, cy + 37.f + 3000.f});
		}
		else
		{
			_groupName->setPosition({cx - 15.f, cy + 37.f});
		}
	}

	// the message box: 23 px higher in DM (GD fVar16 + DAT_140830fa4 = 23)
	const float msgYNow = _msgY + (dm ? 23.f : 0.f);
	if (_msgBg)
		_msgBg->setPosition({cx, msgYNow});

	// placeholder + limit (GD: DM 500, group 300); the input is rebuilt because GDTextInput has no placeholder setter
	// limit = (dm ? "maxmessage" : "maxcomment") * 17 + (500 / 300): room for the ":name:" tokens (FUN_1400efad0)
	const int emoteRoom = (dm ? EmoteConfig::limits().maxMessage : EmoteConfig::limits().maxComment) * 17;
	rebuildMessageInput(dm ? "Message" : "Description", emoteRoom + (dm ? 500 : 300));

	updatePicker();
}

// Rebuilds the message input (GD CCTextInputNode +0x388) with a new placeholder and limit, keeping the text.
void NewThreadPopup::rebuildMessageInput(const char* placeholder, int limit)
{
	std::string keep = _message ? _message->getString() : std::string();
	if (_message)
	{
		_message->removeFromParent();
		_message = nullptr;
	}
	if (!_isDM)
	{
		for (auto& c : keep)
			if (c == '\n')
				c = ' '; // GD: group descriptions are single-line
	}
	const Size win = Director::getInstance()->getCanvasSize();
	_message = GDTextInput::create(348.f, 80.f, placeholder, "chatFont.fnt");
	_message->setAllowedChars("");   // FUN_1400edfe0 clears the filter (+0x1e8 = ""): any character
	_message->setCharLimit(limit);
	_message->setPosition({win.width * 0.5f, _msgY + (_isDM ? 23.f : 0.f)});
	_message->onTextChanged = [this](GDTextInput* in) {
		updateCounter(_counter, static_cast<int>(in->getString().size()), _isDM ? 500 : 300);
	};
	_layer->addChild(_message, 5);
	_message->setString(cutToLimit(keep, limit));
	updateCounter(_counter, static_cast<int>(_message->getString().size()), limit);
}

// GD FUN_1400f0ab0 (RVA 0xf0ab0). Empty: "Select users..." (group) / "Select user" (DM), 0.45, opacity 120.
// Picked: "name0, name1 +N" (the " +N" only beyond two), 0.45 limited to 264 px (min 0.2), opacity 255.
void NewThreadPopup::updatePicker()
{
	if (!_pickLabel)
		return;
	if (_selectedNames.empty())
	{
		_pickLabel->setString(_isDM ? "Select user" : "Select users...");
		_pickLabel->setScale(0.45f);
		_pickLabel->setOpacity(120);
		return;
	}
	std::string text = _selectedNames[0];
	if (_selectedNames.size() > 1)
		text += ", " + _selectedNames[1];
	if (_selectedNames.size() > 2)
		text += " +" + std::to_string(_selectedNames.size() - 2);
	_pickLabel->setString(text);
	_pickLabel->setScale(0.45f);
	GameToolbox::limitLabelWidth(_pickLabel, 264.f, 0.45f, 0.2f);
	_pickLabel->setOpacity(255);
}

// GD FUN_1400f1030 (RVA 0xf1030). Validation texts are GD's; the request is GJThreadManager::sendThreadMessage.
void NewThreadPopup::onSend()
{
	if (_busy)
		return;
	const char* title = _isDM ? "New Direct Message" : "New Group Chat";
	if (_accountID < 1 && _selectedIDs.empty())
	{
		AlertLayer::create(title, "Please select a recipient.", "OK", nullptr)->show();
		return;
	}

	const std::string text = _message ? _message->getString() : std::string();
	std::string subject, body, description, targets;
	int toAccountID = 0;
	if (_isDM)
	{
		toAccountID = _accountID > 0 ? _accountID : _selectedIDs[0];
		body = text;
	}
	else
	{
		subject = _groupName ? _groupName->getString() : std::string();
		description = text;
		if (static_cast<int>(text.size()) > 300)
		{
			AlertLayer::create(title, "Description is too long.", "OK", nullptr)->show();
			return;
		}
		for (size_t i = 0; i < _selectedIDs.size(); ++i)
			targets += (i ? "," : "") + std::to_string(_selectedIDs[i]);
	}

	_busy = true;
	// TODO(decomp): GD shows its loading circle here (FUN_1400f0f50); not drawn yet.
	const bool sent = GJThreadManager::shared()->sendThreadMessage(this, 0, toAccountID, subject, body, 0, targets,
		_isDM, description, std::string());
	if (!sent)
		_busy = false; // a request with the same key is already in flight
}

// GD FUN_1400f23f0 (RVA 0xf23f0): the send result. TODO(decomp): the friend / request branch (FUN_1400ab0f0) and the
// " - %i invited" / " - %i unavailable" suffixes need response counts that threadSendFinished does not carry yet.
void NewThreadPopup::threadSendFinished(int threadID, const std::string& error)
{
	(void)threadID;
	_busy = false;
	auto scene = Director::getInstance()->getRunningScene();
	if (!error.empty())
	{
		if (scene)
		{
			if (auto toast = TextAlertPopup::create("Send failed", 0.5f, 0.6f, 150))
				scene->addChild(toast, 1000);
		}
		return;
	}
	GJThreadManager::shared()->postNotification("ThreadsChangedNotification");
	if (scene)
	{
		if (auto toast = TextAlertPopup::create(_isDM ? "Message request sent" : "Group chat created", 0.5f, 0.6f, 150))
			scene->addChild(toast, 1000);
	}
	close();
}

// ui:thx_new (no account: "Select user" row), ui:thx_dm:<accountID> (Direct Message entry point),
// ui:thx_ntpgroup (group mode with the Group name box).
OD_SMOKE_UI(thx_new) { NewThreadPopup::create(0, "")->show(); }
OD_SMOKE_UI(thx_dm) { NewThreadPopup::openDirectMessage(std::atoi(arg.c_str()), ""); }
OD_SMOKE_UI(thx_ntpgroup)
{
	auto p = NewThreadPopup::create(0, "");
	p->show();
	p->onModeClicked(false);
}
OD_SMOKE_UI(thx_sendnone) { auto p = NewThreadPopup::create(0, ""); p->show(); p->onSend(); }
