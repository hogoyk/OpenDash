#include "ThreadOptionsPopup.h"

#include <vector>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "SmokeRegistry.h"

USING_NS_AX;

namespace
{
	// GD ThreadOptionsPopup::init button rows (RVA 0xf3350): caption, texture, action, in GD's order.
	struct Row
	{
		std::string caption;
		const char* texture;
		ThreadAction action;
	};
}

ThreadOptionsPopup* ThreadOptionsPopup::create(const ThreadOptionsData& data, bool compact, std::function<void(ThreadAction)> onAction)
{
	auto ret = new (std::nothrow) ThreadOptionsPopup();
	if (ret && ret->init() && ret->initLayer(data, compact))
	{
		ret->_onAction = std::move(onAction);
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GD ThreadOptionsPopup::init (2.209 RVA 0xf3350). Rows (GJ_button_NN): compact Lock / Unlock (06); group removed (state 8) Report (05), Remove (06);
// DM View Profile (01), Mute, Pin (04), Report (05), Clear | Leave | Cancel Request (06); group Members (01), [Rename (04) if owner], Mute, Pin, Report (05), Leave (06)
bool ThreadOptionsPopup::initLayer(const ThreadOptionsData& data, bool compact)
{
	_data = data;

	std::vector<Row> rows;
	if (compact)
	{
		rows.push_back({_data.isLocked ? "Unlock Conversation" : "Lock Conversation", "GJ_button_06.png", ThreadAction::ToggleLock});
	}
	else if (!_data.isDirect && _data.state == 8)
	{
		rows.push_back({"Report", "GJ_button_05.png", ThreadAction::Report});
		rows.push_back({"Remove", "GJ_button_06.png", ThreadAction::Remove});
	}
	else if (_data.isDirect)
	{
		rows.push_back({"View Profile", "GJ_button_01.png", ThreadAction::ViewProfile});
		rows.push_back({_data.isMuted ? "Unmute" : "Mute", "GJ_button_04.png", ThreadAction::Mute});
		rows.push_back({_data.isPinned ? "Unpin" : "Pin", "GJ_button_04.png", ThreadAction::Pin});
		rows.push_back({"Report", "GJ_button_05.png", ThreadAction::Report});
		if (_data.isRequest)
			rows.push_back({"Cancel Request", "GJ_button_06.png", ThreadAction::CancelRequest});
		else if (_data.canLeave)
			rows.push_back({"Clear", "GJ_button_06.png", ThreadAction::Clear});
		else
			rows.push_back({"Leave", "GJ_button_06.png", ThreadAction::Clear});
	}
	else
	{
		rows.push_back({"Members", "GJ_button_01.png", ThreadAction::Members});
		if (_data.isOwner)
			rows.push_back({"Rename", "GJ_button_04.png", ThreadAction::Rename});
		rows.push_back({_data.isMuted ? "Unmute" : "Mute", "GJ_button_04.png", ThreadAction::Mute});
		rows.push_back({_data.isPinned ? "Unpin" : "Pin", "GJ_button_04.png", ThreadAction::Pin});
		rows.push_back({"Report", "GJ_button_05.png", ThreadAction::Report});
		rows.push_back({"Leave", "GJ_button_06.png", ThreadAction::Leave});
	}

	// Panel height: 88 for one row, +29 per extra row (GD fVar28 = (count-1)*29 + 88).
	const float panelH = (float)(rows.size() - 1) * 29.f + 88.f;
	const float panelW = 240.f;

	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f;
	const float cy = win.height * 0.5f;
	// GD: top edge of the centred panel, (winH + H) / 2
	const float top = cy + panelH * 0.5f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({panelW, panelH});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	menu->setPosition({cx, cy});

	// SetupTriggerPopup::addTitle (2.2081 RVA 0x474830): bigFont, scale 0.5, at (cx, top - 14)
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), _data.name);
	title->setScale(0.5f);
	_mainLayer->addChild(title);
	title->setPosition({cx, top - 14.f});
	GameToolbox::limitLabelWidth(title, 180.f, 0.5f, 0.2f);

	// "Created: <date>" (chatFont, scale 0.6, colour (0,0,0), opacity 150) at top - 33
	if (!_data.created.empty())
	{
		auto created = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Created: " + _data.created);
		created->setScale(0.6f);
		created->setColor({0, 0, 0});
		created->setOpacity(150);
		_mainLayer->addChild(created);
		created->setPosition({cx, top - 33.f});
	}

	// Close X: GJ_closeBtn_001 scale 0.8, press 1.5, at (cx - 120 + 8, top - 12)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - 120.f + 8.f, top - 12.f}));

	// Action rows: ButtonSprite(caption, 130, 0, 0.5, absolute, bigFont, texture, 22), press 1.1,
	// at (cx, (top - 61) - i * 29)
	for (size_t i = 0; i < rows.size(); ++i)
	{
		const Row& row = rows[i];
		auto spr = ButtonSprite::create(row.caption, 130, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString(row.texture), 22.f);
		auto item = OnlineUI::item(spr, [this, action = row.action](Node*) {
			switch (action)
			{
				case ThreadAction::Remove:
					confirm(action, "Remove Group Chat", "Remove this group chat?\n<cy>You will no longer be able to read or report it.</c>",
							"Remove", 380.f);
					break;
				case ThreadAction::Leave:
				{
					// GD FUN_1400f4010 (RVA 0xf4010): the text depends on role and member count
					std::string who = "a member";
					if (_data.memberRole == 1)
						who = _data.selfMember ? "the new owner" : "the owner";
					std::string desc;
					if (_data.selfMember)
					{
						if (_data.memberCount < 2)
						{
							desc = "Leave this group chat?\n<cy>You are the last member, so the group chat will end.</c>";
						}
						else
						{
							desc = "Leave this group chat?\n<cy>Ownership will pass to the member who\nhas been here the longest.</c>\n"
								   "<cl>You can only rejoin if " + who + " invites you back.</c>";
						}
					}
					else
					{
						desc = "Leave this group chat?\n<cl>You can only rejoin if " + who + " invites you back.</c>";
					}
					confirm(action, "Leave Group Chat", desc, "Leave", 380.f);
					break;
				}
				case ThreadAction::ToggleLock:
					if (_data.isLocked)
						confirm(action, "Unlock Conversation", "Unlock this conversation?", "Unlock", 380.f);
					else
						confirm(action, "Lock Conversation",
								"Lock this conversation?\n<cy>Everyone keeps reading, nobody can send or add.</c>", "Lock", 380.f);
					break;
				case ThreadAction::Clear:
				{
					// GD FUN_1400f4630 (RVA 0xf4630): canLeave -> Clear / Leave wording
					std::string desc;
					if (_data.canLeave)
					{
						desc = "Clear this conversation?\n<cy>Your message history will be permanently deleted.\n" + _data.otherName +
							   " can still message you unless you block or unfriend them.</c>";
						confirm(action, "Clear Messages", desc, "Clear", 380.f);
					}
					else
					{
						desc = "Leave this conversation?\n<cy>Your message history will be permanently deleted.\n" + _data.otherName +
							   " will need to send you a new message request to contact you again.</c>";
						confirm(action, "Leave Conversation", desc, "Leave", 380.f);
					}
					break;
				}
				case ThreadAction::CancelRequest:
					confirm(action, "Cancel Request",
							"Cancel this request?\n<cy>The message will be removed. You can send a new request later.</c>", "Cancel Request",
							380.f);
					break;
				default:
					// Mute, Pin, Report, Members, Rename, View Profile: the caller runs them directly
					if (_onAction)
						_onAction(action);
					if (action == ThreadAction::Members || action == ThreadAction::Rename || action == ThreadAction::Report ||
						action == ThreadAction::ViewProfile)
						close();
					break;
			}
		});
		item->setSizeMult(1.1f);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx, (top - 61.f) - (float)i * 29.f}));
	}
	return true;
}

// FLAlertLayer::create(this, title, desc, "Back", button, 380, 0, 0, 1.0) with the action run on the
// second button. Escape / Back closes the alert only.
void ThreadOptionsPopup::confirm(ThreadAction action, const char* title, const std::string& desc, const char* button, float width)
{
	auto alert = AlertLayer::create(title, desc, "Back", button, width, nullptr, [this, action](Node*) {
		// TODO(dep): the threads owner performs the request (GD FUN_1400f5130 / FUN_1400f5510 and their result texts)
		if (_onAction)
			_onAction(action);
		close();
	});
	if (alert)
		alert->show();
}

// Canned group chat (owner, 4 members) for screenshots: OPENDASH_SMOKE=ui:thx_opts
OD_SMOKE_UI(thx_opts)
{
	ThreadOptionsData d;
	d.name = "Dash Crew";
	d.otherName = "Dash Crew";
	d.created = "2026-10-01";
	d.isDirect = false;
	d.isOwner = true;
	d.selfMember = true;
	d.memberRole = 1;
	d.memberCount = 4;
	d.state = 1;
	ThreadOptionsPopup::create(d, false, [](ThreadAction) {})->show();
}
