#include "ShareCommentLayer.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "InfoAlertButton.h"
#include "EmoteSprite.h"
#include "EmotePickerPopup.h"
#include "TextArea.h"
#include <fmt/format.h>
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
// GD ShareCommentLayer::init (2.209 0x62a0d0): modes in the bitmask 0x2df get the emote button and the emote-aware
// length (FUN_14007faa0); +700
constexpr bool emoteMode(int type)
{
	return type >= 0 && type < 10 && ((0x2dfu >> type) & 1u);
}
}

ShareCommentLayer* ShareCommentLayer::create(const std::string& title, int charLimit, int type, int id,
	const std::string& extra)
{
	auto ret = new ShareCommentLayer();
	if (ret && ret->init(title, charLimit, type, id, extra))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

ShareCommentLayer::~ShareCommentLayer()
{
	if (_picker)
		_picker->dismiss();
	// the upload delegates point at us only while a send is pending; clear them if they still do
	auto gm = GameLevelManager::getInstance();
	if (gm && gm->_commentUploadDelegate == static_cast<GameLevelManager::CommentUploadDelegate*>(this))
		gm->_commentUploadDelegate = nullptr;
	auto social = GJSocialManager::getInstance();
	if (social && social->_uploadActionDelegate == this)
		social->_uploadActionDelegate = nullptr;
}

// ShareCommentLayer::init (2.209 0x62a0d0), every value read from the 2.209 init
bool ShareCommentLayer::init(const std::string& title, int limit, int t, int id, const std::string& extra)
{
	if (!PopupLayer::init())
		return false;
	charLimit = limit;
	type = t;
	targetID = id;
	_extra = extra;
	percent = false;
	_emoteMode = emoteMode(type);

	const auto winSize = Director::getInstance()->getVisibleSize();
	float panelH = 135.f, panelRaise = 80.f, boxH = 60.f, boxOff = 7.f;
	if (type == 2)
	{
		boxOff = -5.f;
		panelH = 160.f;
		panelRaise = 40.f;
	}
	else if (type == 4 || type == 9)
	{
		panelRaise = 0.f;
		panelH = 270.f;
		boxH = 180.f;
	}

	// GJ_square01 (rect 80, opacity 255) 400 x panelH at the window centre raised by panelRaise, z -1
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({400.f, panelH});
	const Vec2 c{winSize.width * 0.5f, winSize.height * 0.5f + panelRaise};
	bg->setPosition(c);
	_mainLayer->addChild(bg, -1);
	const float top = c.y + panelH * 0.5f, bottom = c.y - panelH * 0.5f;

	// title: bigFont 0.6 at (c.x, top - 16)
	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title);
	titleLabel->setPosition({c.x, top - 16.f});
	titleLabel->setScale(0.6f);
	_mainLayer->addChild(titleLabel);

	// friend request: "Send friend request to <name>" (goldFont 0.6) 20 under the title, when tryGetUsername(id)
	// knows the name (not empty, not "-")
	if (type == 2)
	{
		const std::string name = GameLevelManager::getInstance()->tryGetUsername(targetID);
		if (!name.empty() && name != "-")
		{
			auto to = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Send friend request to " + name);
			to->setPosition(titleLabel->getPosition() + Vec2(0.f, -20.f));
			_mainLayer->addChild(to);
			to->setScale(0.6f);
		}
	}

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	const Vec2 cornerTL{(c.x - 200.f) + 4.f, top - 4.f};
	if (type == 2)
	{
		auto info = InfoAlertButton::create("Friend Requests",
			"A request can carry a short <cy>message</c> only if the other player allows it in their <cg>Account "
			"Settings</c>.\nA request that is not answered expires after <cy>120 days</c>.", 1.f);
		_buttonMenu->addChild(info);
		info->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(cornerTL)));
	}
	else if (type == 0 || type == 7)
	{
		auto info = InfoAlertButton::create("Comment Rules",
			"1. Do <cr>not</c> spam.\n2. Do <cr>not</c> harass other players.\n3. Do <cr>not</c> post inappropriate "
			"or controversial content.\n4. Do <cr>not</c> try to bypass these rules.\n<cy>These rules and their "
			"enforcement are entirely at Moderators' discretion.</c>", 1.f);
		_buttonMenu->addChild(info);
		info->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(cornerTL)));

		// percent toggle (level id > 0): GJ_checkOff / On at 0.6, size mult 1.5, at (left + 20, bottom + 20); the
		// "%" label (chatFont 0.8, anchor (0, 0.5)) right of it
		if (targetID > 0)
		{
			auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
			auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
			on->setScale(0.6f);
			off->setScale(0.6f);
			const float onW = on->getContentSize().width;
			auto toggler = MenuItemToggler::create(off, on, [this](MenuItemToggler*) {
				// LAB_14062b5d0: flip +0x331, refresh the label
				percent = !percent;
				updatePercentLabel();
			});
			_buttonMenu->addChild(toggler);
			const Vec2 tp{(c.x - 200.f) + 20.f, bottom + 20.f};
			toggler->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(tp)));
			toggler->setSizeMult(1.5f);
			_percentLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "%");
			_mainLayer->addChild(_percentLabel);
			_percentLabel->setAnchorPoint({0.f, 0.5f});
			_percentLabel->setPosition(tp + Vec2(onW * 0.5f * 0.6f + 4.f, 0.f));
			_percentLabel->setScale(0.8f);
			updatePercentLabel();
		}
	}
	else if (type == 4 || type == 9)
	{
		auto clearBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png"),
			[this](Node* s) { onClear(s); });
		_buttonMenu->addChild(clearBtn);
		const Vec2 rp{(c.x - 200.f) + 18.f, top - 18.f};
		clearBtn->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(rp)));
	}

	// Cancel / Submit ("Save" for 4 / 9, "Create" for 5): ButtonSprite (width 0, scale 1), aligned 15 apart
	// (GameToolbox::alignItemsHorisontally) at (c.x, bottom + 24 + main layer y)
	const char* submit = (type == 4 || type == 9) ? "Save" : (type == 5 ? "Create" : "Submit");
	auto cancelBtn = MenuItemSpriteExtra::create(ButtonSprite::create("Cancel", 0, 0, 1.f), [this](Node* s) { onClose(s); });
	auto sendBtn = MenuItemSpriteExtra::create(ButtonSprite::create(submit, 0, 0, 1.f), [this](Node* s) { onShare(s); });
	_buttonMenu->addChild(cancelBtn);
	_buttonMenu->addChild(sendBtn);
	{
		const Vec2 at = _buttonMenu->convertToNodeSpace({c.x, bottom + 24.f + _mainLayer->getPositionY()});
		const float w0 = cancelBtn->getContentSize().width, w1 = sendBtn->getContentSize().width;
		const float total = w0 + w1 + 15.f;
		cancelBtn->setPosition({at.x - total * 0.5f + w0 * 0.5f, at.y});
		sendBtn->setPosition({at.x + total * 0.5f - w1 * 0.5f, at.y});
	}

	// text box: square02b_001 (rect 80), black, opacity 100, 360 x boxH, z 1, at (c.x, c.y + boxOff)
	const Vec2 boxPos{c.x, c.y + boxOff};
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	box->setContentSize({360.f, boxH});
	box->setColor(Color32(0, 0, 0, 255));
	box->setOpacity(100);
	box->setPosition(boxPos);
	_mainLayer->addChild(box, 1);

	// CCTextInputNode 360 x (boxH - 10), z 20; the limit is charLimit plus 17 per allowed emote in emote mode
	const char* placeholder = type == 5 ? "Insert List Name" : (type == 2 ? "[Optional Message]" : "Insert comment");
	_input = GDTextInput::create(360.f, boxH - 10.f, placeholder, "chatFont.fnt");
	if (type == 5)
		_input->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
	else if (type == 0 || (type < 10 && ((0x256u >> type) & 1u)))
		_input->setAllowedChars("");
	else
		_input->setAllowedChars(R"gd( abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\"'`*=+-_%[]<>|@&^#{}%$~)gd");
	_input->setCharLimit(_emoteMode ? EmoteConfig::limits().maxComment * 17 + charLimit : charLimit);
	_input->setMaxLabelWidth(324.5f);
	_input->setLabelPlaceholderColor(Color32(200, 200, 200, 255));
	_input->setPosition(boxPos);
	_mainLayer->addChild(_input, 20);
	_input->onTextChanged = [this](GDTextInput* in) { textChanged(in); };
	_input->onClosed = [this](GDTextInput* in) { textInputClosed(in); };

	// remaining characters "%i" (chatFont, anchor (1, 0.5)) at (c.x + 200 - 10, top - 14)
	_descText = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), std::to_string(charLimit));
	_mainLayer->addChild(_descText);
	_descText->setAnchorPoint({1.f, 0.5f});
	_descText->setPosition({(c.x + 200.f) - 10.f, top - 14.f});

	// emote button: the "easy" emote fitted to 18, size mult 1.5, at (c.x + 200 - 50, top - 16); toggles the picker
	if (_emoteMode)
	{
		if (auto emote = EmoteSprite::createByName("easy"))
		{
			const Size es = emote->getContentSize();
			if (es.height > 0.f) emote->setScale(18.f / es.height);
			_emoteItem = MenuItemSpriteExtra::create(emote, [this](Node* s) { onEmote(s); });
			_buttonMenu->addChild(_emoteItem);
			_emoteItem->setSizeMult(1.5f);
			const Vec2 ep{(c.x + 200.f) - 50.f, top - 16.f};
			_emoteItem->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(ep)));
		}
	}

	// FUN_14062bfd0(desc): store the initial text, updateDescText, then setString when it is not empty
	if (!extra.empty())
		_input->setString(extra);
	updateDescText();
	return true;
}

// 0x62c040: remaining characters. Length = FUN_14007faa0 (emote mode) or UTF-8 code points; below 70% of the limit
// opacity 125 black, from 70% opacity 255 black, from 90% opacity 255 red.
void ShareCommentLayer::updateDescText()
{
	const std::string text = _input ? _input->getString() : std::string();
	int len = 0;
	if (_emoteMode)
		len = EmoteConfig::textLength(text, EmoteConfig::limits().maxComment);
	else
		for (unsigned char ch : text)
			if ((ch & 0xc0) != 0x80)
				++len;
	const float limit = static_cast<float>(charLimit);
	if (limit * 0.7f <= (float)len)
	{
		_descText->setColor(limit * 0.9f <= (float)len ? Color32(255, 0, 0, 255) : Color32(0, 0, 0, 255));
		_descText->setOpacity(255);
	}
	else
	{
		_descText->setColor(Color32(0, 0, 0, 255));
		_descText->setOpacity(0x7d);
	}
	_descText->setString(std::to_string(charLimit - len));
}

// 0x62b5f0: on -> opacity 255, white, "%i%%" of +0x334; off -> opacity 125, black, "%"
void ShareCommentLayer::updatePercentLabel()
{
	if (!_percentLabel)
		return;
	if (percent)
	{
		_percentLabel->setColor(Color32(255, 255, 255, 255));
		_percentLabel->setOpacity(255);
		_percentLabel->setString(fmt::format("{}%", percentValue));
		return;
	}
	_percentLabel->setColor(Color32(0, 0, 0, 255));
	_percentLabel->setOpacity(0x7d);
	_percentLabel->setString("%");
}

void ShareCommentLayer::textChanged(GDTextInput*)
{
	updateDescText();
}

void ShareCommentLayer::textInputClosed(GDTextInput*)
{
	updateDescText();
}

void ShareCommentLayer::emotePicked(EmotePickerPopup*, const EmoteInfo* info)
{
	if (!info || !info->name || !_input)
		return;
	const std::string text = _input->getString() + ":" + info->name + ":";
	if (static_cast<int>(text.size()) > charLimit)
		return;
	_input->setString(text);
	updateDescText();
}

// FUN_14062c180: toggles the picker. Open -> close it. Else an EmotePickerPopup over the text input (max emotes =
// "maxcomment", max length = charLimit) anchored at the emote button's world position (FUN_1401222b0).
void ShareCommentLayer::onEmote(ax::Node*)
{
	if (_picker)
	{
		_picker->close();
		_picker = nullptr;
		return;
	}
	if (!_emoteItem || !_input)
		return;
	const Vec2 anchor = _emoteItem->getParent()->convertToWorldSpace(_emoteItem->getPosition());
	_picker = EmotePickerPopup::createForInput(_input, &anchor, EmoteConfig::limits().maxComment, charLimit, this);
	if (_picker)
		_picker->show();
}

void ShareCommentLayer::showNoMessageNotice(const std::string& text)
{
	_input->setVisible(false);
	_input->setTouchEnabled(false);
	if (_emoteItem) _emoteItem->setVisible(false);
	if (_descText) _descText->setVisible(false);
	auto area = TextArea::create(text, "chatFont.fnt", 1.f, ((_input->getInputWidth() - 40.f) * 1.1f) / 0.8f, {0.5f, 0.5f}, 20.f);
	area->setScale(0.8f);
	area->setPosition(_input->getPosition());
	_mainLayer->addChild(area, 2);
}

void ShareCommentLayer::emotePickerClosed(EmotePickerPopup* picker)
{
	if (_picker == picker)
		_picker = nullptr;
}

void ShareCommentLayer::onClear(ax::Node*)
{
	if (_input)
		_input->setString("");
	updateDescText();
}

void ShareCommentLayer::onClose(ax::Node*)
{
	close();
}

// ShareCommentLayer::onShare (0x62f470). A comment's result goes to GameLevelManager's comment-upload delegate (the page
// behind), and the layer closes regardless.
void ShareCommentLayer::onShare(ax::Node*)
{
	const std::string text = _input ? _input->getString() : std::string();
	if (_emoteMode && EmoteConfig::textLength(text, EmoteConfig::limits().maxComment) > charLimit)
		return;
	if (type == 2)
	{
		if (_sending)
			return;
		GJSocialManager::getInstance()->_uploadActionDelegate = this;
		if (GJSocialManager::getInstance()->uploadFriendRequest(targetID, text))
		{
			_sending = true;
			_uploadID = targetID;
			return;
		}
	}
	// type 3 (GJMultiplayerManager::uploadComment), 4 / 5 / 9 (the delegate +0x338 gets the text) and 6 / 7 / 8
	// (uploadComment with that cType) not ported: no OpenDash screen opens them
	else if (!text.empty())
	{
		if (type == 0)
			GameLevelManager::getInstance()->uploadLevelComment(targetID, text, percent ? percentValue : 0);
		else if (type == 1)
			GameLevelManager::getInstance()->uploadAccountComment(text);
	}
	if (_input)
		_input->detach();
	close();
}

void ShareCommentLayer::finishSending()
{
	_sending = false;
	close();
}

void ShareCommentLayer::sendFailed()
{
	_sending = false;
	AlertLayer::create("", "Failed. Please try again later.", "OK", [](Node*) {})->show();
}

void ShareCommentLayer::uploadActionFinished(int id, int)
{
	if (id != _uploadID)
		return;
	GJSocialManager::getInstance()->_uploadActionDelegate = nullptr;
	finishSending();
}

void ShareCommentLayer::uploadActionFailed(int id, int)
{
	if (id != _uploadID)
		return;
	GJSocialManager::getInstance()->_uploadActionDelegate = nullptr;
	sendFailed();
}

void ShareCommentLayer::commentUploadFinished(int id)
{
	if (id != _uploadID)
		return;
	GameLevelManager::getInstance()->_commentUploadDelegate = nullptr;
	finishSending();
}

void ShareCommentLayer::commentUploadFailed(int id, GameLevelManager::CommentError)
{
	if (id != _uploadID)
		return;
	GameLevelManager::getInstance()->_commentUploadDelegate = nullptr;
	sendFailed();
}

void ShareCommentLayer::commentDeleteFailed(int, int)
{
}

// ---- smoke entries (shr_*) ----
#include "SmokeRegistry.h"
OD_SMOKE_UI(shr_comment) { ShareCommentLayer::create("Add Comment", 100, 0, 1, "")->show(); }
OD_SMOKE_UI(shr_post) { ShareCommentLayer::create("Post Update", 140, 1, 71, "")->show(); }
OD_SMOKE_UI(shr_friendreq)
{
	GameLevelManager::getInstance()->storeUserName(16, 71, "RobTop");   // in memory only
	ShareCommentLayer::create("Friend Request", 140, 2, 71, "")->show();
}
OD_SMOKE_UI(shr_listdesc) { ShareCommentLayer::create("Description", 280, 4, 0, "")->show(); }
