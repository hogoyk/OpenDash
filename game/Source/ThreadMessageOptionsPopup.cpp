// ThreadMessageOptionsPopup (GD 2.209 RVA 0xe4550-0xe5130): the menu of one chat message - Copy, Report, and Delete
// (confirmed first, FUN_1400e4bc0).

#include "ThreadViewPopup.h"

#include <memory>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Device.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/network.h"

using namespace ax;

namespace
{
	constexpr float kW = 300.f;   // GD SetupTriggerPopup::init(170, 300) layout: 300 wide
	constexpr float kH = 170.f;
	constexpr float kHW = kW * 0.5f;
	constexpr float kHH = kH * 0.5f;
}

ThreadMessageOptionsPopup* ThreadMessageOptionsPopup::create(const GJThreadMessage& message, bool isMine, bool moderator,
															 std::function<void(ThreadMessageAction)> onAction)
{
	auto ret = new (std::nothrow) ThreadMessageOptionsPopup();
	if (ret && ret->init() && ret->initLayer(message, isMine, moderator, std::move(onAction)))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void ThreadMessageOptionsPopup::close()
{
	if (_alive)
		*_alive = false;
	PopupLayer::close();
}

bool ThreadMessageOptionsPopup::initLayer(const GJThreadMessage& message, bool isMine, bool moderator,
										  std::function<void(ThreadMessageAction)> onAction)
{
	_alive = std::make_shared<bool>(true);
	auto alive = _alive;
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({kW, kH});
	_mainLayer->addChild(panel, -2);
	panel->setPosition({cx, cy});

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// Close (GJ_closeBtn_001, 0.8)
	{
		auto spr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		spr->setScale(0.8f);
		auto item = MenuItemSpriteExtra::create(spr, [this](Node*) { close(); });
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx - kHW + 8.f, cy + kHH - 8.f}));
	}
	// Copy (threadBtn_copy_001, top right, inset 18 / 19)
	{
		auto spr = Sprite::createWithSpriteFrameName("threadBtn_copy_001.png");
		const std::string text = message.text;
		auto item = MenuItemSpriteExtra::create(spr, [this, text](Node*) {
			// GD: the clipboard copy then "Copied to clipboard" (TextAlertPopup 1.0 s; TODO(decomp) toast)
			Device::setClipboardText(text);
			close();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + kHW - 18.f, cy + kHH - 19.f}));
	}

	// Message preview (chatFont, 250 wide)
	ax::Node* preview = nullptr;
	if (EmoteText* text = EmoteText::create(message.text, "chatFont.fnt", 1.f, 250.f, {0.5f, 0.5f}, 18.f))
	{
		text->setPosition({cx, cy + 10.f});
		_mainLayer->addChild(text, 3);
		preview = text;
	}
	(void)preview;

	// Buttons at the bottom: Report (not mine), Delete (mine or moderator). GJ_button_06 scale 0.7, height 30.
	const bool canReport = !isMine;
	const bool canDelete = isMine || moderator;
	const float btnY = cy - kHH + 30.f;
	if (canReport)
	{
		auto spr = ButtonSprite::create("Report", 80, 0.f, 0.7f);
		auto item = MenuItemSpriteExtra::create(spr, [alive, this, onAction](Node*) {
			if (onAction)
				onAction(ThreadMessageAction::Report);
			close();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + (canDelete ? -70.f : 0.f), btnY}));
	}
	if (canDelete)
	{
		auto spr = ButtonSprite::create("Delete", 80, 0, 0.7f, false, GameToolbox::getTextureString("bigFont.fnt"),
			GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
		auto item = MenuItemSpriteExtra::create(spr, [alive, this, onAction](Node*) {
			// GD FUN_1400e4bc0: "Delete Message" / "Delete this message for <cr>everyone</c>?" / Cancel / Delete
			auto confirm = AlertLayer::create("Delete Message", "Delete this message for <cr>everyone</c>?", "Cancel",
											  "Delete", 380.f, [](Node*) {}, [alive, onAction](Node*) {
												  if (alive && *alive && onAction)
													  onAction(ThreadMessageAction::Delete);
											  });
			if (confirm)
				confirm->show();
		});
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, {cx + (canReport ? 70.f : 0.f), btnY}));
	}
	return true;
}

// Smoke: thv_msgopt[:mine|other|mod] shows the options for a canned message.
#include "SmokeRegistry.h"

OD_SMOKE_UI(thv_msgopt)
{
	GJThreadMessage m;
	m.messageID = 90001;
	m.senderID = arg == "other" ? 90202 : GameToolbox::accountID();
	m.text = "Did you see the new level? :cube: <cg>look</c> at it";
	m.date = 1760000000;
	ThreadMessageOptionsPopup::create(m, arg != "other", arg == "mod", [](ThreadMessageAction) {})->show();
}
