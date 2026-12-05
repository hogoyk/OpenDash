#include "LevelBindingsLayer.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>
#include "GJKeybindManager.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "KeybindingsLayer.h"
#include "LevelControlConfig.h"
#include "MenuItemSpriteExtra.h"
#include "TextAlertPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	// the gameplay actions the level editor lists (LevelBindingsLayer::actionsToShow, 0xcf0c40)
	constexpr int kActions[6] = {0x2711, 0x2712, 0x2713, 0x2714, 0x2715, 0x2716};

	// GD's clipboard: one encoded config per variant (keyboard, controller) - the static strings at 0x165f4a8 / 0x165f4c0
	std::string s_clipboard[2];
}

LevelBindingsLayer* LevelBindingsLayer::create(LevelKeybindSet* set, bool controller)
{
	auto ret = new LevelBindingsLayer();
	if (ret && ret->init(set, controller))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

LevelBindingsLayer::~LevelBindingsLayer()
{
	delete _source;
}

// LevelBindingsLayer::init (Android 0xcf0d90): the set keeps its own binds when it had any; the global binds of the variant
// are copied in; the flag is cleared so an unchanged set is cleared again on close
bool LevelBindingsLayer::init(LevelKeybindSet* set, bool controller)
{
	if (!PopupLayer::init())
		return false;
	_set = set;
	_controller = controller;
	_source = new LevelBindSource(set);
	if (!_set->empty())
		_set->flag = false;
	LevelControlConfig::bindGlobalBinds(*_set, controller);
	_opened = true;
	_set->flag = false;

	// KeybindingsLayer::init (2.2091 0xcf... base of 0x997494): SetupTriggerPopup::init(400, 280), the PWi background
	const auto visible = Director::getInstance()->getVisibleSize();
	const float cx = visible.width * 0.5f, cy = visible.height * 0.5f;
	const float W = 400.f, H = 280.f;
	const float top = cy + H * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({W, H});
	bg->setPosition({cx, cy});
	bg->setColor(Color32(80, 87, 105));
	bg->setOpacity(255);   // setColor(Color32) clobbers opacity: set it after the colour
	_mainLayer->addChild(bg);

	// TabbedPopupLayer::addCloseButton: GJ_closeBtn_001 at scale 0.7, sizeMult 1.2, top-left corner
	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.7f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node* s) { onClose(s); });
	closeBtn->setSizeMult(1.2f);
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition({cx - W * 0.5f, top});

	// LevelBindingsLayer::setupTabs (0xcf1290): the title at (cx, top - 22), goldFont at 0.6
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
		controller ? "Custom Controller Controls" : "Custom Keyboard Controls");
	title->setScale(0.6f);
	title->setPosition({cx, top - 22.f});
	_mainLayer->addChild(title);

	// the settings button (GJ_optionsBtn02, scale 0.7) at (cx + 180, top - 20): it opens the Keybind Settings popup
	auto settingsSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
	settingsSpr->setScale(0.7f);
	auto settingsBtn = MenuItemSpriteExtra::create(settingsSpr, [this](Node* s) { openSettings(); });
	_buttonMenu->addChild(settingsBtn);
	settingsBtn->setPosition({cx + W * 0.5f - 20.f, top - 20.f});

	// the row content: the scroll view's content is 370 wide at (cx - 185, top - 184): rows at y = -20 - 32 i below its top
	_rows = Node::create();
	_rows->setPosition({cx - 185.f, top - 184.f + 224.f});
	_mainLayer->addChild(_rows, 10);
	rebuildRows();
	return true;
}

// KeybindingsLayer row builder (2.2091 buildContentForTab 0x995ed4): row i at y = -20 - 32 i, 370 x 30 background, the
// key chips right to left from x 330, the "+" button at x 347
void LevelBindingsLayer::rebuildRows()
{
	_rows->removeAllChildren();
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_rows->addChild(menu, 2);
	const float rowW = 370.f;
	const float fitW = 155.f;
	for (int r = 0; r < 6; r++)
	{
		const int action = kActions[r];
		const float y = -20.f - 32.f * r;

		auto bgSpr = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"));
		bgSpr->setContentSize({rowW, 30.f});
		bgSpr->setColor(Color32(0, 0, 0));
		bgSpr->setOpacity(r % 2 == 0 ? 70 : 40);   // after the colour: setColor(Color32) also sets the alpha
		bgSpr->setPosition({rowW * 0.5f, y});
		_rows->addChild(bgSpr, 0);

		auto nameNode = Node::create();
		nameNode->setPosition({10.f, y});
		_rows->addChild(nameNode, 1);
		auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), GJKeybindManager::actionName(action));
		name->setAnchorPoint({0.f, 0.5f});
		name->setColor(Color32(120, 255, 120));
		name->setPosition({0.f, 0.f});
		nameNode->addChild(name);

		// the chips: width max(22, 8 per char); the row fits them in 155 px (gaps of 4) at scale 1 down to 0.4
		const std::vector<int> keys = _source->keysForAction(action);
		std::vector<float> widths;
		float total = 0.f;
		for (int key : keys)
		{
			const float w = std::max(22.f, (float)GJKeybindManager::keyName(key).size() * 8.f);
			widths.push_back(w);
			total += w;
		}
		float scale = 1.f;
		const float gaps = 4.f * (float)keys.size();
		if (total + gaps > fitW)
		{
			scale = (fitW - gaps) / total;
			if (scale < 0.4f) scale = 0.4f;
		}
		float x = rowW - 23.f - 13.f - 4.f;   // the first chip's right edge (decomp fVar42)
		for (size_t i = 0; i < keys.size(); i++)
		{
			const int key = keys[i];
			const float w = widths[i] * scale;
			auto spr = ButtonSprite::create(GJKeybindManager::keyName(key), (int)widths[i], 0, 0.4f, true,
				GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 22.f);
			auto btn = MenuItemSpriteExtra::create(spr, [this, action, key](Node*) { openBindingEditor(action, key); });
			if (scale < 1.f) btn->setScale(scale);
			menu->addChild(btn);
			btn->setPosition({x - w * 0.5f, y});
			x -= w + 4.f;
		}

		auto addSpr = ButtonSprite::create("+", 10, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
			GameToolbox::getTextureString("GJ_button_01.png"), 22.f);
		auto addBtn = MenuItemSpriteExtra::create(addSpr, [this, action](Node*) { openBindingEditor(action, 0); });
		menu->addChild(addBtn);
		addBtn->setPosition({rowW - 23.f, y});
	}
}

// LevelBindingsLayer::openBindingEditor (0xcf0b1c): KeybindCapturePopup on this set (key 0 = a new bind)
void LevelBindingsLayer::openBindingEditor(int action, int key)
{
	KeybindCapturePopup::create(_source, action, key, [this]() { rebuildRows(); })->show();
}

// the toast every button of the row shows (TextAlertPopup 0.5 s, scale 0.6, alpha 150, z 100)
void LevelBindingsLayer::showToast(const std::string& text)
{
	addChild(TextAlertPopup::create(text, 0.5f, 0.6f, 150), 100);
}

// LevelBindingsLayer::onClose (0xcf1700): an opened set that was not changed is cleared, then the popup closes
void LevelBindingsLayer::onClose(ax::Node* sender)
{
	if (_opened && !_set->flag)
		_set->clear();
	close();
}

// LevelBindingsLayer::onCopy (0xcf13ec): the variant's chords of the six actions go into a fresh config; its encoded text is
// the clipboard of the variant; "Copied"
void LevelBindingsLayer::onCopy(ax::Node* sender)
{
	LevelControlConfig copy;
	LevelKeybindSet& dst = _controller ? copy.controller : copy.keyboard;
	for (int action : kActions)
		for (int chord : _source->keysForAction(action))
			dst.bindChord(chord, action);
	s_clipboard[_controller ? 1 : 0] = copy.encodeB64();
	showToast("Copied");
}

// LevelBindingsLayer::onPaste (0xcf1b58): an empty clipboard says so; a clipboard that does not decode to a config
// (version < 1) says "Invalid config"; otherwise the set is replaced by the copied chords of the variant, rows redrawn
void LevelBindingsLayer::onPaste(ax::Node* sender)
{
	const std::string& clip = s_clipboard[_controller ? 1 : 0];
	if (clip.empty())
		showToast("Nothing copied");
	std::unique_ptr<LevelControlConfig> cfg(LevelControlConfig::createFromB64(clip));
	if (!cfg || cfg->version < 1)
	{
		showToast("Invalid config");
		return;
	}
	_set->clear();
	const LevelKeybindSet& src = _controller ? cfg->controller : cfg->keyboard;
	for (int action : kActions)
	{
		auto it = src.chordsByAction.find(action);
		if (it == src.chordsByAction.end()) continue;
		for (int chord : it->second)
			_source->setBind(action, chord, 0);
	}
	rebuildRows();
	showToast("Pasted");
}

// LevelBindingsLayer::onReset (0xcf174c): the set is cleared, then the keyboard variant gets the GD defaults (GD binds
// both default tables into the set - as written)
void LevelBindingsLayer::onReset(ax::Node* sender)
{
	_set->clear();
	if (!_controller)
	{
		LevelControlConfig::bindDefaultKeyboard(*_set);
		LevelControlConfig::bindDefaultController(*_set);
	}
	rebuildRows();
	showToast("Reset");
}

// LevelBindingsLayer::onApplyGlobal (0xcf18b4, "Paste Global"): the set becomes the global binds of the variant
void LevelBindingsLayer::onApplyGlobal(ax::Node* sender)
{
	_set->clear();
	LevelControlConfig::bindGlobalBinds(*_set, _controller);
	rebuildRows();
	showToast("Global controls applied");
}

// LevelBindingsLayer::onClear (0xcf1a0c)
void LevelBindingsLayer::onClear(ax::Node* sender)
{
	_set->clear();
	rebuildRows();
	showToast("Cleared");
}

// The Keybind Settings popup (KeybindingsSettingsPopup 2.2091 0xcf00f0): the five settingsEntries (0xcf1108) as buttons
// 130 wide, 38 apart from y 66, in a 260-wide panel, title "Keybind Settings"
class LevelSettingsPopup : public PopupLayer
{
public:
	struct Entry
	{
		std::string label;
		std::string sprite;
		std::function<void()> callback;
	};
	static LevelSettingsPopup* create(std::vector<Entry> entries)
	{
		auto ret = new LevelSettingsPopup();
		ret->_entries = std::move(entries);
		if (ret && ret->init())
		{
			ret->autorelease();
			return ret;
		}
		AX_SAFE_DELETE(ret);
		return nullptr;
	}
	void setup() override
	{
		const auto visible = Director::getInstance()->getVisibleSize();
		const float cx = visible.width * 0.5f, cy = visible.height * 0.5f;
		const float total = 66.f + 38.f * (float)_entries.size();
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
		bg->setContentSize({260.f, total});
		bg->setPosition({cx, cy});
		_mainLayer->addChild(bg, -2);

		auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Keybind Settings");
		title->setScale(0.7f);
		title->setPosition({cx, cy + total * 0.5f - 20.f});
		_mainLayer->addChild(title);

		_menu = GDMenu::create();
		_menu->setPosition({cx, cy});
		_mainLayer->addChild(_menu, 10);
		const float half = total * 0.5f;
		for (size_t i = 0; i < _entries.size(); i++)
		{
			auto spr = ButtonSprite::create(_entries[i].label, 130, 0, 0.7f, true, GameToolbox::getTextureString("bigFont.fnt"),
				GameToolbox::getTextureString(_entries[i].sprite), 28.f);
			auto btn = MenuItemSpriteExtra::create(spr, [this, i](Node*) { _entries[i].callback(); close(); });
			btn->setTag((int)i);
			_menu->addChild(btn);
			btn->setPosition({0.f, (half - 62.f) - 38.f * (float)i});
		}
		auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
		auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { close(); });
		closeBtn->setSizeMult(1.5f);
		_menu->addChild(closeBtn);
		closeBtn->setPosition({-120.f, half - 10.f});
	}

private:
	std::vector<Entry> _entries;
	GDMenu* _menu = nullptr;
};

// the Settings button: the entries are the five buttons (their actions run the layer's handlers)
void LevelBindingsLayer::openSettings()
{
	using Entry = LevelSettingsPopup::Entry;
	std::vector<Entry> entries = {
		{"Reset", "GJ_button_05.png", [this]() { onReset(nullptr); }},
		{"Paste Global", "GJ_button_04.png", [this]() { onApplyGlobal(nullptr); }},
		{"Clear", "GJ_button_06.png", [this]() { onClear(nullptr); }},
		{"Copy", "GJ_button_04.png", [this]() { onCopy(nullptr); }},
		{"Paste", "GJ_button_04.png", [this]() { onPaste(nullptr); }},
	};
	LevelSettingsPopup::create(std::move(entries))->show();
}
