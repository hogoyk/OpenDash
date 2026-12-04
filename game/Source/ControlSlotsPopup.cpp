#include "ControlSlotsPopup.h"

#include <cstdio>
#include <string>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "MenuItemSpriteExtra.h"
#include "TextAlertPopup.h"
#include "TouchControlEditLayer.h"
#include "UILayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

ControlSlotsPopup* ControlSlotsPopup::create(TouchControlEditLayer* editor, bool dual)
{
	auto ret = new ControlSlotsPopup();
	if (ret && ret->init(editor, dual))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

ControlSlotsPopup::~ControlSlotsPopup() = default;

// ControlSlotsPopup::init (Android 0xd05ce4): SetupTriggerPopup::init(240, 200), background PWi (80, 87, 105), title "Control Slots" (bigFont 0.5, 14 under the top edge).
// Save n at (W/2 - 45, H/2 + 25 - 42 (n - 1)), Load n at (W/2 + 45, same y): ButtonSprites 50 x 28, scale 0.7, goldFont (Save GJ_button_01, Load 02); close top-left at 0.7.
bool ControlSlotsPopup::init(TouchControlEditLayer* editor, bool dual)
{
	if (!PopupLayer::init())
		return false;
	_editor = editor;
	_dual = dual;

	const float W = 240.f, H = 200.f;
	const auto visible = Director::getInstance()->getVisibleSize();
	const float cx = visible.width * 0.5f, cy = visible.height * 0.5f;
	const float top = cy + H * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({W, H});
	bg->setPosition({cx, cy});
	bg->setColor(Color32(80, 87, 105));
	bg->setOpacity(255);   // setColor(Color32) clobbers opacity: set it after the colour
	_mainLayer->addChild(bg);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Control Slots");
	title->setScale(0.5f);
	title->setPosition({cx, top - 14.f});
	_mainLayer->addChild(title);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	for (int n = 1; n <= 3; n++)
	{
		const float y = cy + 25.f - 42.f * (n - 1);
		char label[16];

		// Save n (GJ_button_01) at x - 45
		std::snprintf(label, sizeof(label), "Save %i", n);
		auto saveSpr = ButtonSprite::create(label, 50, 0, 0.7f, true, GameToolbox::getTextureString("goldFont.fnt"),
			GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
		auto saveBtn = MenuItemSpriteExtra::create(saveSpr, [this](Node* s) { onSave(s); });
		saveBtn->setTag(n);
		_buttonMenu->addChild(saveBtn);
		saveBtn->setPosition({cx - 45.f, y});

		// Load n (GJ_button_02) at x + 45
		std::snprintf(label, sizeof(label), "Load %i", n);
		auto loadSpr = ButtonSprite::create(label, 50, 0, 0.7f, true, GameToolbox::getTextureString("goldFont.fnt"),
			GameToolbox::getTextureString("GJ_button_02.png"), 28.f);
		auto loadBtn = MenuItemSpriteExtra::create(loadSpr, [this](Node* s) { onLoad(s); });
		loadBtn->setTag(n);
		_buttonMenu->addChild(loadBtn);
		loadBtn->setPosition({cx + 45.f, y});
	}

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.7f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { close(); });
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition({cx - W * 0.5f, top});
	return true;
}

// ControlSlotsPopup::onSave (0xd0754c): the editor's nodes are committed, the set is saved to slot tag, a toast reports it
void ControlSlotsPopup::onSave(Node* sender)
{
	const int slot = sender ? sender->getTag() : 1;
	if (_editor)
		_editor->commitToTarget();
	saveDPadLayoutSlot(slot, _dual);
	char text[32];
	std::snprintf(text, sizeof(text), "Slot %i saved", slot);
	showToast(text);
}

// ControlSlotsPopup::onLoad (0xd06e4c): the slot is loaded into the set; the editor's nodes are rebuilt from it
void ControlSlotsPopup::onLoad(Node* sender)
{
	const int slot = sender ? sender->getTag() : 1;
	loadDPadLayoutSlot(slot, _dual);
	if (_editor)
		_editor->reloadNodes();
	char text[32];
	std::snprintf(text, sizeof(text), "Slot %i loaded", slot);
	showToast(text);
}

void ControlSlotsPopup::showToast(const std::string& text)
{
	addChild(TextAlertPopup::create(text, 0.5f, 0.6f, 150), 100);
}
