#include "ThreadRenameDescPopups.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "SmokeRegistry.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
	// The 2.209 standard allowed-character set of the CCTextInputNode fields (DAT_14071fec0, 96 chars; the same
	// string KeybindingsLayer gives its search field)
	const char* kAllowedChars = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~";

	// The input boxes' colour: the bytes of the 0x1f345d constant as ccColor3B (r 0x5d, g 0x34, b 0x1f)
	const Color32 kInputBoxColor(0x5d, 0x34, 0x1f, 255);

	// SetupTriggerPopup::init (2.209 RVA 0x6070e0) + addTitle (0x607e80) + the close button (GJ_closeBtn_001 at 0.8, sizeMult 1.5,
	// at (-w/2 + 8, h/2 - 12)). Menu z 10 at (cx, cy - h/2 + 24); panel GJ_square01 (z -2, tag 1); title bigFont 0.5 at (cx, cy + h/2 - 14).
	GDMenu* buildTriggerFrame(Layer* main, float w, float h, const std::string& title, std::function<void()> onClose)
	{
		const Size win = Director::getInstance()->getCanvasSize();
		const float cx = win.width * 0.5f, cy = win.height * 0.5f;

		auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
		panel->setContentSize({w, h});
		main->addChild(panel, -2);
		panel->setPosition({cx, cy});
		panel->setTag(1);

		auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title);
		main->addChild(titleLabel);
		titleLabel->setScale(0.5f);
		titleLabel->setPosition({cx, cy + h * 0.5f - 14.f});

		auto menu = GDMenu::create();
		main->addChild(menu, 10);
		menu->setPosition({cx, cy - h * 0.5f + 24.f});

		auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		closeSpr->setScale(0.8f);
		auto closeBtn = OnlineUI::item(closeSpr, [onClose](Node*) { onClose(); });
		closeBtn->setSizeMult(1.5f);
		menu->addChild(closeBtn);
		closeBtn->setPosition(OnlineUI::toMenu(menu, {cx - w * 0.5f + 8.f, cy + h * 0.5f - 12.f}));
		return menu;
	}

	// The black-ish input backdrop: square02b_small (40 x 40 rect) at the given content size, tinted kInputBoxColor
	ui::Scale9Sprite* inputBacking(Layer* main, Vec2 at, float w, float h)
	{
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"), Rect(0, 0, 40, 40));
		bg->setContentSize({w, h});
		bg->setColor(kInputBoxColor);
		bg->setPosition(at);
		main->addChild(bg, 0);
		return bg;
	}
}

// RenameThreadPopup (2.209 RVA 0xf8cc0)

RenameThreadPopup* RenameThreadPopup::create(const std::string& currentName,
											 std::function<void(RenameThreadPopup*, const std::string&)> onSave)
{
	auto ret = new (std::nothrow) RenameThreadPopup();
	if (ret && ret->init() && ret->initLayer(currentName))
	{
		ret->_onSave = onSave;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// FUN_1400f8cc0 (RVA 0xf8cc0)
bool RenameThreadPopup::initLayer(const std::string& currentName)
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float w = 300.f, h = 140.f;

	auto menu = buildTriggerFrame(_mainLayer, w, h, "Rename Group Chat", [this]() { close(); });

	// "Everyone sees this name": chatFont, scale 0.5, opacity 160, at (cx, cy + 32) (z 1)
	auto note = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "Everyone sees this name");
	_mainLayer->addChild(note, 1);
	note->setScale(0.5f);
	note->setOpacity(160);
	note->setPosition({cx, cy + 32.f});

	// the input backdrop 250 x 26 at (cx, cy + 2) (z 0)
	auto bg = inputBacking(_mainLayer, {cx, cy + 2.f}, 250.f, 26.f);

	// the Group name CCTextInputNode (238 wide, 20 characters, the field's max label scale 0.5), z 5, at the backdrop
	_input = OnlineUI::textField(238.f, 26.f, "Group name", 20);   // FUN_140070750 (0xf9000)
	_mainLayer->addChild(_input, 5);
	_input->setPosition(bg->getPosition());
	_input->setCharLimit(20);
	_input->setAllowedChars(kAllowedChars);
	_input->setString(currentName);

	// Save: ButtonSprite("Save", 70, absolute, scale 0.6, bigFont, GJ_button_01, height 28), press scale 1.1,
	// at (cx, cy - 48)
	auto saveSpr = ButtonSprite::create("Save", 70, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
	auto save = OnlineUI::item(saveSpr, [this](Node*) { this->save(); });
	save->setSizeMult(1.1f);
	menu->addChild(save);
	save->setPosition(OnlineUI::toMenu(menu, {cx, cy - 48.f}));
	return true;
}

// FUN_1400f9280 (RVA 0xf9280): a value with no non-space character is refused (TextAlertPopup "Enter a name",
// TODO(dep): TextAlertPopup is not ported yet); anything else goes to the owner, which sends the update.
void RenameThreadPopup::save()
{
	if (_closed || !_input)
		return;
	const std::string& text = _input->getString();
	bool hasName = false;
	for (char c : text)
	{
		if (c != ' ')
		{
			hasName = true;
			break;
		}
	}
	if (!hasName)
	{
		// TODO(dep): TextAlertPopup::create("Enter a name", 0.5, 0.6, 150) on the running scene at z 1000
		return;
	}
	if (_onSave)
		_onSave(this, text);
}

// the owner calls this after the server accepted the new name (FUN_1400f9650 closes the popup)
void RenameThreadPopup::finishRename()
{
	close();
}

// onClose of SetupTriggerPopup: the popup goes at once (the input is released first)
void RenameThreadPopup::close()
{
	if (_closed)
		return;
	_closed = true;
	if (_input)
		_input->detach();
	PopupLayer::close();
}

// ThreadDescPopup (2.209 RVA 0xfb830)

ThreadDescPopup* ThreadDescPopup::create(const std::string& currentDescription,
										 std::function<void(ThreadDescPopup*, const std::string&)> onSave)
{
	auto ret = new (std::nothrow) ThreadDescPopup();
	if (ret && ret->init() && ret->initLayer(currentDescription))
	{
		ret->_onSave = onSave;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// FUN_1400fb830 (RVA 0xfb830), the parts ported so far
bool ThreadDescPopup::initLayer(const std::string& currentDescription)
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const float w = 340.f, h = 190.f;

	buildTriggerFrame(_mainLayer, w, h, "Description", [this]() { close(); });

	// the description backdrop 300 x 92 and the input 288 x 82, both at (cx, cy + 8)
	auto bg = inputBacking(_mainLayer, {cx, cy + 8.f}, 300.f, 92.f);
	// TODO(decomp): multi-line CCTextInputNode (wrapped TextArea 280 wide, anchor (0, 0.5), grey "No description")
	_input = GDTextInput::create(288.f, 82.f, "Describe this group chat", "chatFont.fnt");
	_input->setAllowedChars("");   // FUN_1400fb830 clears the filter (+0x1e8 = ""): any character
	_mainLayer->addChild(_input, 5);
	_input->setPosition(bg->getPosition());
	_input->setString(currentDescription);
	return true;
}

// the Save button and the Icon picker row are TODO(decomp) (see the header); the box is the only input
void ThreadDescPopup::save()
{
	if (_closed || !_input)
		return;
	if (_onSave)
		_onSave(this, _input->getString());
}

void ThreadDescPopup::close()
{
	if (_closed)
		return;
	_closed = true;
	if (_input)
		_input->detach();
	PopupLayer::close();
}

// Smoke entries: canned data only (OpenDash is not logged in; no request leaves the client)

OD_SMOKE_UI(thx_rename)
{
	(void)arg;
	RenameThreadPopup::create("Dash Squad", [](RenameThreadPopup*, const std::string&) {})->show();
}

OD_SMOKE_UI(thx_desc)
{
	(void)arg;
	ThreadDescPopup::create("Weekly level swap, be nice!", [](ThreadDescPopup*, const std::string&) {})->show();
}
