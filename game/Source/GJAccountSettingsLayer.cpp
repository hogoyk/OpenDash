#include "GJAccountSettingsLayer.h"

#include <string>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDTextInput.h"
#include "GJUserScore.h"
#include "GameManager.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "axmol/2d/Menu.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// GD InfoAlertButton::create (2.209 RVA 0x3cab70): the alert is a 430-wide FLAlertLayer
	MenuItemSpriteExtra* infoAlertButton(ax::Menu* menu, const std::string& title, const std::string& text, float scale)
	{
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(scale);
		auto btn = MenuItemSpriteExtra::create(icon, [title, text](Node*) {
			AlertLayer::create(title, text, "OK", 430.f, nullptr)->show();
		});
		btn->setSizeMult(1.5f);
		menu->addChild(btn);
		return btn;
	}

	// GD ButtonSprite::init(caption, width, absolute, 0.5 (label max scale), 1, "bigFont.fnt", texture, height)
	Node* gdButton(const char* caption, int width, const char* texture, float height)
	{
		return ButtonSprite::create(caption, width, 0, 0.5f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString(std::string(texture)), height);
	}

	// GD GJ_square strips (CCScale9Sprite, 40x40 rect)
	ui::Scale9Sprite* gdStrip(Node* parent, const char* frame, float w, float h, float x, float y, unsigned char opacity, int z)
	{
		auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString(frame), ax::Rect(0.f, 0.f, 40.f, 40.f));
		box->setContentSize({w, h});
		box->setOpacity(opacity);
		parent->addChild(box, z);
		box->setPosition({x, y});
		return box;
	}

	// the settings GJUserScore stores (+0x1c4..+0x1d4)
	void readUserInfo(GJUserScore* info, AccountSettingsData& d)
	{
		d.mS = info->_messageState;
		d.frS = info->_friendsState;
		d.cS = info->_commentHistoryState;
		d.gF = info->_unk62;
		d.gO = info->_unk63;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// GJAccountSettingsLayer

GJAccountSettingsLayer* GJAccountSettingsLayer::create(int accountID)
{
	auto* pRet = new GJAccountSettingsLayer();
	if (pRet && pRet->init(accountID))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// GD GJAccountSettingsLayer::init (2.209 RVA 0x399f10)
bool GJAccountSettingsLayer::init(int accountID)
{
	if (!PopupLayer::init()) return false;
	_accountID = accountID;
	_settings.accountID = accountID;

	// the stored user info (GD GameLevelManager +0x4d0 dictionary)
	GJUserScore* info = GJSocialManager::getInstance()->getStoredUserInfo(accountID);
	if (info)
	{
		readUserInfo(info, _settings);
		// GD bVar11: +0x319 (key 70) or +0x2f0 (key 49, mod level 1/2) enables the help icons and the All toggles
		_helpLayout = info->_unk70 || info->_modlevel == 1 || info->_modlevel == 2;
	}
	else
	{
		_helpLayout = false;
		_settings.gO = 2;   // GD create default without stored info
	}
	if (_settings.mS == 0 && !_helpLayout) _settings.mS = 1;
	if (_settings.gF == 0) _settings.gF = 1;
	if (_helpLayout)
	{
		if (_settings.gO == 0) _settings.gO = 1;
	}
	else
	{
		_settings.gO = 2;
	}

	// gvs 0218 / 0219 / 0243: the settings are locked (GD bVar6): Off / Friends / Off / Off, grey toggles
	GameManager* gm = GameManager::getInstance();
	_locked = gm->getGameVariable("0218") || gm->getGameVariable("0219") || gm->getGameVariable("0243");
	if (_locked)
	{
		_settings.mS = 2;
		_settings.frS = 1;
		_settings.gF = 2;
		_settings.gO = 2;
	}

	// the menu (GD +0x228, z 10) sits at (0,0) of the main layer
	auto W = Director::getInstance()->getVisibleSize();
	const float cx = W.width * 0.5f;
	const float cy = W.height * 0.5f;
	auto main = _mainLayer;

	{
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
		bg->setContentSize({400.f, 280.f});
		main->addChild(bg, -1);
		bg->setPosition({cx, cy});
	}

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Account Settings");
	title->setScale(0.7f);
	title->setPosition({cx, cy + 122.f});
	main->addChild(title);

	_buttonMenu = Menu::create();
	_buttonMenu->setPosition({0.f, 0.f});
	main->addChild(_buttonMenu, 10);

	// the four sections; toggles from the shared createToggleButton, tags = GD's
	auto addToggle = [&](std::vector<MenuItemToggler*>& vec, const char* text, int tag, float x, float y,
		void (GJAccountSettingsLayer::*handler)(MenuItemToggler*)) {
		auto* t = createToggleButton(text, [this, handler](MenuItemToggler* sender) { (this->*handler)(sender); }, false,
			_buttonMenu, {cx + x, y}, main, 0.5f, 0.4f, 50.f, {4.f, 0.f}, "bigFont.fnt", false);
		t->setTag(tag);
		vec.push_back(t);
	};

	buildSection(cy + 96.f, "Direct messages:", "Direct Messages",
		"Who can send you <cg>direct messages</c>?\n<cy>All</c>: Anyone, as a message request you accept or ignore.\n<cg>Friends</c>: Friends can message you.\n<cr>Off</c>: No messages.",
		_helpLayout);
	if (_helpLayout) addToggle(_messageToggles, "All", 0, -105.f, cy + 76.f, &GJAccountSettingsLayer::onMessageSetting);
	addToggle(_messageToggles, "Friends", 1, _helpLayout ? -30.f : -70.f, cy + 76.f, &GJAccountSettingsLayer::onMessageSetting);
	addToggle(_messageToggles, "Off", 2, _helpLayout ? 70.f : 30.f, cy + 76.f, &GJAccountSettingsLayer::onMessageSetting);

	buildSection(cy + 56.f, "Friend requests:", "Friend Requests",
		"Who can send you <cg>friend requests</c>?\n<cy>Messages</c>: Anyone, and a request can carry a short message.\n<cg>On</c>: Anyone, without a message.\n<cr>Off</c>: No requests.",
		true);
	addToggle(_friendToggles, "Messages", 2, -112.f, cy + 36.f, &GJAccountSettingsLayer::onFriendRequests);
	addToggle(_friendToggles, "On", 0, -10.f, cy + 36.f, &GJAccountSettingsLayer::onFriendRequests);
	addToggle(_friendToggles, "Off", 1, 68.f, cy + 36.f, &GJAccountSettingsLayer::onFriendRequests);

	buildSection(cy + 16.f, "Group invites:", "Group Chats",
		"Who can invite you to <cg>group chats</c>?\n<cy>All</c>: Anyone can invite you.\n<cg>Friends</c>: Friends can invite you.\n<cr>Off</c>: No invites.\n<cy>All invites</c> must be accepted first.",
		true);
	if (_helpLayout) addToggle(_groupToggles, "All", 3, -105.f, cy - 4.f, &GJAccountSettingsLayer::onGroupInvites);
	addToggle(_groupToggles, "Friends", 1, _helpLayout ? -30.f : -70.f, cy - 4.f, &GJAccountSettingsLayer::onGroupInvites);
	addToggle(_groupToggles, "Off", 2, _helpLayout ? 70.f : 30.f, cy - 4.f, &GJAccountSettingsLayer::onGroupInvites);

	buildSection(cy - 24.f, "Show Comment History to:", nullptr, nullptr, false);
	addToggle(_commentToggles, "All", 0, -105.f, cy - 44.f, &GJAccountSettingsLayer::onCommentSetting);
	addToggle(_commentToggles, "Friends", 1, -30.f, cy - 44.f, &GJAccountSettingsLayer::onCommentSetting);
	addToggle(_commentToggles, "Me", 2, 70.f, cy - 44.f, &GJAccountSettingsLayer::onCommentSetting);

	{
		auto spr = gdButton("Social Link Settings", 160, "GJ_button_04.png", 28.f);
		spr->setScale(0.9f);
		auto links = MenuItemSpriteExtra::create(spr, [this](Node* s) { onSocialLinks(s); });
		links->setSizeMult(1.1f);
		_buttonMenu->addChild(links);
		links->setPosition(OnlineUI::toMenu(_buttonMenu, {cx, cy - 81.f}));
	}

	{
		ax::Vector<ax::Node*> row;
		auto cancel = MenuItemSpriteExtra::create(gdButton("Cancel", 50, "GJ_button_05.png", 25.f),
			[this](Node* s) { onClose(s); });
		_buttonMenu->addChild(cancel);
		row.pushBack(cancel);
		// TODO(decomp): the Update button's height argument is a register (xmm6) in the asm; 25 as for Cancel
		auto update = MenuItemSpriteExtra::create(gdButton("Update", 50, "GJ_button_01.png", 25.f),
			[this](Node* s) { onUpdate(s); });
		_buttonMenu->addChild(update);
		row.pushBack(update);
		GameToolbox::alignItemsHorizontally(row, 15.f, OnlineUI::toMenu(_buttonMenu, {cx, cy - 118.f}));
	}

	// the toggle groups from the settings; the group pass (FUN_14039c0c0) last
	setTogglesTo(_messageToggles, _settings.mS);
	setTogglesTo(_friendToggles, _settings.frS);
	setTogglesTo(_commentToggles, _settings.cS);
	applyGroupToggles();

	if (_locked)
	{
		// GD: not the comment toggles
		for (auto* group : {&_messageToggles, &_groupToggles, &_friendToggles})
		{
			for (auto* t : *group)
			{
				t->setEnabled(false);
				for (auto* child : {static_cast<Node*>(t->_offButton), static_cast<Node*>(t->_onButton)})
					if (child) child->setColor(ax::Color32(0x96, 0x96, 0x96, 255));
			}
		}
	}
	return true;
}

// one section: label, square02_small strip, help icon, toggles
void GJAccountSettingsLayer::buildSection(float labelY, const char* label, const char* helpTitle, const char* helpText,
	bool hasHelp)
{
	auto W = Director::getInstance()->getVisibleSize();
	const float cx = W.width * 0.5f;
	auto main = _mainLayer;

	// drawn over the backdrop (added after it)
	gdStrip(main, "square02_small.png", 400.f, 30.f, cx, labelY - 20.f, 50, -1)->setScale(0.7f);

	auto lbl = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), label);
	lbl->setScale(0.4f);
	lbl->setPosition({cx, labelY});
	main->addChild(lbl, 20);

	if (helpTitle && helpText)
	{
		// help icon: always for the friend / group sections, the message section only with the layout flag
		if (hasHelp)
		{
			const float x = cx + lbl->getContentSize().width * 0.4f * 0.5f + 10.f;
			auto btn = infoAlertButton(_buttonMenu, helpTitle, helpText, 0.5f);
			btn->setPosition(OnlineUI::toMenu(_buttonMenu, {x, labelY}));
		}
	}
}

// GD GJAccountSettingsLayer::createToggleButton 0x39bcd0
void GJAccountSettingsLayer::setTogglesTo(std::vector<MenuItemToggler*>& toggles, int state)
{
	for (auto* t : toggles)
		t->toggle(t->getTag() == state);
}

// GD FUN_14039c0c0 (2.209 RVA 0x39c0c0): the group selection (gO == 1 -> the All toggle, else gF)
void GJAccountSettingsLayer::applyGroupToggles()
{
	const int selected = _settings.gO != 1 ? _settings.gF : 3;
	for (auto* t : _groupToggles)
		t->toggle(t->getTag() == selected);
}

// GD onMessageSetting 0x39bee0: the sender's tag becomes mS, the group toggles follow
void GJAccountSettingsLayer::onMessageSetting(MenuItemToggler* sender)
{
	if (sender) _settings.mS = sender->getTag();
	setTogglesTo(_messageToggles, _settings.mS);
}

// GD onFriendRequests 0x39bf80
void GJAccountSettingsLayer::onFriendRequests(MenuItemToggler* sender)
{
	if (sender) _settings.frS = sender->getTag();
	setTogglesTo(_friendToggles, _settings.frS);
}

// GD onCommentSetting 0x39c020
void GJAccountSettingsLayer::onCommentSetting(MenuItemToggler* sender)
{
	if (sender) _settings.cS = sender->getTag();
	setTogglesTo(_commentToggles, _settings.cS);
}

// GD FUN_14039c0c0 as the group callback: gO = (tag != 3) + 1 ; gF = (tag == 2) + 1 (see applyGroupToggles)
void GJAccountSettingsLayer::onGroupInvites(MenuItemToggler* sender)
{
	if (sender)
	{
		const int tag = sender->getTag();
		_settings.gO = (tag != 3) ? 2 : 1;
		_settings.gF = (tag == 2) ? 2 : 1;
	}
	applyGroupToggles();
}

// GD onUpdate 0x39c340: the Update popup with the seven links (key order 0..6)
void GJAccountSettingsLayer::onUpdate(Node*)
{
	closeAccInputNodes();
	auto* popup = UpdateAccountSettingsPopup::create(_settings);
	if (!popup) return;
	popup->setParentLayer(this);
	popup->show();
}

// GD onClose 0x39c300
void GJAccountSettingsLayer::onClose(Node*)
{
	closeAccInputNodes();
	close();
}

// GD closeAccInputNodes 0x39c190: each editor input's text goes to its link key (the input's tag)
void GJAccountSettingsLayer::closeAccInputNodes()
{
	std::string* links[7] = {&_settings.yt, &_settings.twitter, &_settings.twitch, &_settings.instagram,
		&_settings.tiktok, &_settings.discord, &_settings.custom};
	for (auto* input : _linkInputs)
	{
		if (!input) continue;
		const int key = input->getTag();
		if (key >= 0 && key < 7) *links[key] = input->getString();
	}
}

// GD updateScoreValues 0x39c530: the values go back to the stored GJUserScore (keys 18/19/50 and the group / links)
void GJAccountSettingsLayer::writeToUserInfo(const AccountSettingsData& d)
{
	GJUserScore* info = GJSocialManager::getInstance()->getStoredUserInfo(d.accountID);
	if (!info) return;
	info->_messageState = d.mS;
	info->_friendsState = d.frS;
	info->_commentHistoryState = d.cS;
	info->_unk62 = d.gF;
	info->_unk63 = d.gO;
	info->_youTube = d.yt;
	info->_twitter = d.twitter;
	info->_twitch = d.twitch;
	info->_instagram = d.instagram;
	info->_tiktok = d.tiktok;
	info->_discord = d.discord;
	info->_customString = d.custom;
}

// GD "Social Link Settings" 0x39c870 editor (see SocialLinksPopup below)
void GJAccountSettingsLayer::onSocialLinks(Node*)
{
	closeAccInputNodes();
	auto* popup = SocialLinksPopup::create(this);
	if (popup) popup->show();
}

// ---------------------------------------------------------------------------------------------------------------
// UpdateAccountSettingsPopup

UpdateAccountSettingsPopup* UpdateAccountSettingsPopup::create(const AccountSettingsData& data)
{
	auto* pRet = new UpdateAccountSettingsPopup();
	if (pRet && pRet->init(data))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// the delegate of the account manager is this popup while the request runs (GD sets +0x1c0 to the popup)
UpdateAccountSettingsPopup::~UpdateAccountSettingsPopup()
{
	GJSocialManager* mgr = GJSocialManager::getInstance();
	if (mgr && mgr->_accountSettingsDelegate == static_cast<GJSocialManager::UpdateAccountSettingsDelegate*>(this))
		mgr->_accountSettingsDelegate = nullptr;
}

// GD UpdateAccountSettingsPopup::init (2.209 RVA 0x39d920)
bool UpdateAccountSettingsPopup::init(const AccountSettingsData& data)
{
	if (!PopupLayer::init()) return false;
	_data = data;

	auto W = Director::getInstance()->getVisibleSize();
	const float cx = W.width * 0.5f;
	const float cy = W.height * 0.5f;
	auto main = _mainLayer;

	gdStrip(main, "GJ_square02.png", 200.f, 100.f, cx, cy, 255, 0);

	_menu = Menu::create();
	_menu->setPosition({0.f, 0.f});
	main->addChild(_menu, 10);

	auto text = TextArea::create("Updating...", "chatFont.fnt", 1.f, 400.f, {0.5f, 0.5f}, 20.f);
	text->setScale(0.8f);
	text->setPosition({cx, cy - 20.f});
	main->addChild(text);
	_text = text;

	auto* circle = LoadingCircle::create();
	main->addChild(circle);
	circle->setScale(0.7f);
	circle->getCircle()->setPosition({cx, cy + 10.f});
	_circle = circle;

	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.6f);
		auto close = MenuItemSpriteExtra::create(spr, [this](Node* s) { onClose(s); });
		close->setSizeMult(1.6f);
		_menu->addChild(close);
		close->setPosition(OnlineUI::toMenu(_menu, {cx - 95.f, cy + 45.f}));
	}

	GJSocialManager* mgr = GJSocialManager::getInstance();
	mgr->_accountSettingsDelegate = this;
	const bool started = mgr->updateAccountSettings(data.mS, data.frS, data.cS, data.gF, data.gO, data.yt, data.twitter,
		data.twitch, data.instagram, data.tiktok, data.discord, data.custom);
	if (!started) updateSettingsFailed();
	return true;
}

// GD updateSettingsFinished 0x39dfe0
void UpdateAccountSettingsPopup::updateSettingsFinished()
{
	_finished = true;
	auto icon = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
	icon->setScale(1.5f);
	icon->setPosition(_circle->getCircle()->getPosition());
	_mainLayer->addChild(icon);
	_circle->fadeAndRemove();
	_text->setString("Account settings updated!");
}

// GD updateSettingsFailed 0x39e0d0
void UpdateAccountSettingsPopup::updateSettingsFailed()
{
	auto icon = Sprite::createWithSpriteFrameName("exMark_001.png");
	icon->setPosition(_circle->getCircle()->getPosition());
	_mainLayer->addChild(icon);
	_circle->fadeAndRemove();
	_text->setString("Update Failed.");
}

// GD UpdateAccountSettingsPopup::onClose 0x39e190: a finished update writes the values back and closes the settings
void UpdateAccountSettingsPopup::onClose(Node*)
{
	close();
	if (_finished && _parent)
	{
		GJAccountSettingsLayer::writeToUserInfo(_data);
		_parent->closeAccInputNodes();
		_parent->close();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// SocialLinksPopup (2.209 RVA 0x39c870): the "Social Links" editor (FUN_14039c870)

namespace
{
	// one editor row: GD's label, placeholder, the input's character limit (+0x268) and the InfoAlertButton help text
	struct SocialLinkRow
	{
		const char* label;
		const char* placeholder;
		int maxLength;
		const char* help;
	};

	// GD FUN_14039c870 (2.209 RVA 0x39c870) row table, in key order 0..6 (the parent link map keys)
	const SocialLinkRow kSocialLinkRows[7] = {
		{"YouTube:", "youtube.com/...", 30,
			"For <cr>YouTube</c>, enter your @handle (your unique YouTube username found in your channel URL or account settings).\n"
			"<cl>Display names do not work.</c>\nYou can also use your old channel ID starting with 'UC'."},
		{"Twitter:", "twitter.com/...", 20,
			"For <ca>Twitter</c> (X), input your username handle, seen after '@' on your profile.\n"
			"<cl>Display names do not work.</c>"},
		{"Twitch:", "twitch.tv/...", 30,
			"For <cb>Twitch</c>, input your username, seen at the end of your channel's link (after 'twitch.tv/') or within "
			"your profile settings.\n<cl>Display names do not work.</c>"},
		{"Instagram:", "instagram.com/...", 30,
			"For <cp>Instagram</c>, input your username, seen on posts or within your settings.\n"
			"<cl>Display names (at the top of your profile) do not work.</c>"},
		{"TikTok:", "tiktok.com/@...", 30,
			"For <cb>TikTok</c>, input your unique username handle, seen after '@' on your profile or at the end of your "
			"channel link (after 'tiktok.com/@').\n<cl>Display names do not work.</c>"},
		{"Discord:", "Discord username...", 40,
			"For <cl>Discord</c>, input your username, seen on your profile info page (button next to your display name). "
			"This is also used to tag users with by writing '@' first.\n<cl>Display names do not work.</c>\n"
			"Your Discord username is used for account linking and notifications through the Discord bot <co>Rateon</c>."},
		{"Custom:", "custom...", 30,
			"This field can be used for a custom, one-time <cg>authentication token</c> generated by a third-party service "
			"(such as a mod). Once saved here, the service can link and verify your account.\n"
			"<cr>Do not share any tokens generated for you with other users.</c>"},
	};

	// GD text-input filter (2.209 string at VA 0x140771bd0, 67 chars)
	const char* kSocialLinkChars = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_'.";

	// the parent's link value for a row key (GD map at parent +0x2b8, key = row index)
	std::string& socialLinkField(AccountSettingsData& d, int key)
	{
		switch (key)
		{
		case 0: return d.yt;
		case 1: return d.twitter;
		case 2: return d.twitch;
		case 3: return d.instagram;
		case 4: return d.tiktok;
		case 5: return d.discord;
		default: return d.custom;
		}
	}
}

SocialLinksPopup* SocialLinksPopup::create(GJAccountSettingsLayer* parent)
{
	auto* pRet = new SocialLinksPopup();
	if (pRet && pRet->init(parent))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// GD FUN_14039c870 (2.209 RVA 0x39c870)
bool SocialLinksPopup::init(GJAccountSettingsLayer* parent)
{
	if (!PopupLayer::init()) return false;
	_parent = parent;

	auto W = Director::getInstance()->getVisibleSize();
	const float cx = W.width * 0.5f;
	const float cy = W.height * 0.5f;
	auto main = _mainLayer;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({420.f, 280.f});
	main->addChild(bg, -2);
	bg->setPosition({cx, cy});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Social Links");
	title->setScale(0.7f);
	title->setPosition({cx, cy + 122.f});
	main->addChild(title);

	auto* menu = Menu::create();
	menu->setPosition({0.f, 0.f});
	main->addChild(menu, 10);

	// close: GD FUN_14039d560, no write-back
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.8f);
		auto item = MenuItemSpriteExtra::create(spr, [this](Node* s) { onClose(s); });
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - 202.f, cy + 132.f}));
	}

	// the seven rows: column x = cx +- 95 (even keys left), row y = (cy+58) - floor(i/2)*46
	_inputs.clear();
	for (int i = 0; i < 7; ++i)
	{
		const SocialLinkRow& row = kSocialLinkRows[i];
		const float rx = cx + float((i & 1) * 2 - 1) * 95.f;
		const float ry = (cy + 58.f) - float(i / 2) * 46.f;
		const ax::Vec2 rowPos{rx, ry};

		auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), row.label);
		main->addChild(label);
		label->setScale(0.45f);
		label->setAnchorPoint({0.5f, 0.f});
		label->setPosition(rowPos + ax::Vec2(0.f, 12.f));

		auto help = infoAlertButton(menu, row.label, row.help, 0.5f);
		const float hx = label->getScaleX() * label->getContentSize().width * 0.5f + 10.f;
		help->setPosition(OnlineUI::toMenu(menu, label->getPosition() + ax::Vec2(hx, 5.f)));

		auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
		box->setContentSize({160.f, 20.f});
		box->setColor(ax::Color32(93, 52, 31, 255));
		main->addChild(box, -1);
		box->setPosition(rowPos + ax::Vec2(0.f, -1.f));

		auto* input = GDTextInput::create(160.f, 20.f, row.placeholder, "bigFont.fnt");
		const std::string value = _parent ? socialLinkField(_parent->settings(), i) : std::string();
		if (!value.empty()) input->setString(value);
		main->addChild(input, 20);
		input->setPosition(rowPos);
		input->setMaxLabelWidth(140.f);
		input->setMaxLabelScale(0.5f);
		input->setLabelPlaceholderScale(0.45f);
		input->setLabelPlaceholderColor({120, 170, 240, 255});
		input->setAllowedChars(kSocialLinkChars);
		input->setCharLimit(row.maxLength);
		input->setTag(i);
		_inputs.push_back(input);
	}

	// OK: GD FUN_14039d3b0, write-back
	{
		auto* okSpr = ButtonSprite::create("OK", 50, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
		auto item = MenuItemSpriteExtra::create(okSpr, [this](Node* s) { onOK(s); });
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + 95.f, cy - 81.f}));
	}
	return true;
}

// GD FUN_14039d560 (2.209 RVA 0x39d560): no write-back
void SocialLinksPopup::onClose(Node*)
{
	for (auto* input : _inputs) input->detach();
	close();
}

// GD FUN_14039d3b0 (2.209 RVA 0x39d3b0): each input's text goes to the parent's link under the input's tag
void SocialLinksPopup::onOK(Node*)
{
	for (auto* input : _inputs)
	{
		input->detach();
		if (_parent) socialLinkField(_parent->settings(), input->getTag()) = input->getString();
	}
	close();
}

// ---------------------------------------------------------------------------------------------------------------
// smoke entries: the settings layer with canned user info, and the update popup
#include "SmokeRegistry.h"

OD_SMOKE_UI(acc_settings)
{
	auto* u = GJUserScore::createWithResponse("1:Tester:2:4242:16:4242:18:1:19:0:50:2:62:1:63:2:70:1:49:0");
	if (u)
	{
		u->_youTube = "tester_yt";
		u->_twitter = "tester_tw";
		u->_twitch = "tester_twitch";
		u->_instagram = "tester_ig";
		u->_tiktok = "tester_tt";
		u->_discord = "tester#1234";
		GJSocialManager::getInstance()->userInfoChanged(u);
	}
	GJAccountSettingsLayer::create(4242)->show();
}

OD_SMOKE_UI(acc_upd)
{
	AccountSettingsData d;
	d.accountID = 4242;
	d.mS = 1;
	d.frS = 0;
	d.cS = 2;
	d.gF = 1;
	d.gO = 2;
	d.yt = "tester_yt";
	d.twitter = "tester_tw";
	d.twitch = "tester_twitch";
	d.instagram = "tester_ig";
	d.tiktok = "tester_tt";
	d.discord = "tester#1234";
	UpdateAccountSettingsPopup::create(d)->show();
}

// Social Links editor smoke: canned link values, opened from the settings layer
OD_SMOKE_UI(acc_links)
{
	auto* u = GJUserScore::createWithResponse("1:Tester:2:4242:16:4242:18:1:19:0:50:2:62:1:63:2:70:1:49:0");
	if (u)
	{
		u->_youTube = "tester_yt";
		u->_twitter = "tester_tw";
		u->_twitch = "tester_twitch";
		u->_instagram = "tester_ig";
		u->_tiktok = "tester_tt";
		u->_discord = "tester#1234";
		GJSocialManager::getInstance()->userInfoChanged(u);
	}
	auto* layer = GJAccountSettingsLayer::create(4242);
	layer->show();
	layer->onSocialLinks(nullptr);
}
