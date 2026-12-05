#include "PlatformerControlsPopup.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameToolbox/getTextureString.h"
#include "KeybindingsLayer.h"
#include "LevelBindingsLayer.h"
#include "LevelControlConfig.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlayLayer.h"
#include "TextAlertPopup.h"
#include "TouchControlEditLayer.h"
#include "UILayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	// class bits: keyboard 1, touch 2, controller 4; button rows 108, 140, 172 under the top (Android 0x11a54f0)
	constexpr int kClassBits[3] = {1, 2, 4};
	constexpr float kClassRowY[3] = {108.f, 140.f, 172.f};
}

PlatformerControlsPopup* PlatformerControlsPopup::create(GJGameLevel* level, bool fromEditor)
{
	auto ret = new PlatformerControlsPopup();
	if (ret && ret->init(level, fromEditor))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

PlatformerControlsPopup::~PlatformerControlsPopup()
{
	delete _draft;
}

// PlatformerControlsPopup::init (Android 0xcface0): the pause-menu 226-high panel (the editor upload column not built)
bool PlatformerControlsPopup::init(GJGameLevel* level, bool fromEditor)
{
	if (!PopupLayer::init())
		return false;

	const float W = 320.f, H = 226.f;
	_level = level;
	_fromEditor = fromEditor;
	// init: SetupTriggerPopup::init(320, 226 / 228), setCustomBGColor "PWi"
	if (level && !level->_controlsB64.empty())
	{
		// init only keeps the config's classes (+0x510) - LevelControlConfig::createFromB64 then presentClasses
		auto* shipped = LevelControlConfig::createFromB64(level->_controlsB64);
		_presentShipped = shipped->presentClasses();
		delete shipped;
	}

	const auto visible = Director::getInstance()->getVisibleSize();
	const float cx = visible.width * 0.5f, cy = visible.height * 0.5f;
	const float top = cy + H * 0.5f;

	// the panel (SetupTriggerPopup's background, the custom colour PWi = (80, 87, 105))
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({W, H});
	bg->setPosition({cx, cy});
	bg->setColor(Color32(80, 87, 105));
	bg->setOpacity(255);   // setColor(Color32) clobbers opacity: set it after the colour
	_mainLayer->addChild(bg);

	// SetupTriggerPopup::addTitle (Android 0xb1b6c4): bigFont "Controls" at scale 0.5, (w/2, top - 14)
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Controls");
	title->setScale(0.5f);
	title->setPosition({cx, top - 14.f});
	_mainLayer->addChild(title);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	// the toggler: GJ_checkOn_001 and GJ_checkOff_001, at (w/2 - 95, top - 44)
	auto onSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	auto offSpr = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	_sourceToggle = MenuItemToggler::create(offSpr, onSpr, [this](MenuItemToggler* item) { onToggleSource(item); });
	_buttonMenu->addChild(_sourceToggle);
	_sourceToggle->setPosition({cx - 95.f, top - 44.f});
	_sourceToggle->toggle(sourceIsCustom());

	// "Use Custom Controls": bigFont at scale 0.5, anchor (0, 0.5), at (w/2 - 75, top - 44)
	auto useLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Use Custom Controls");
	useLabel->setScale(0.5f);
	useLabel->setAnchorPoint({0.f, 0.5f});
	useLabel->setPosition({cx - 75.f, top - 44.f});
	_mainLayer->addChild(useLabel);

	// the gold edit label at (w/2, top - 78), scale 0.7 (its text is updateEditLabel's)
	_editLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	_editLabel->setScale(0.7f);
	_editLabel->setPosition({cx, top - 78.f});
	_mainLayer->addChild(_editLabel);
	updateEditLabel();

	// Keyboard / Touch / Controller: ButtonSprite width 120, scale 0.6, height 26, GJ_button_01 (positions: refreshModeUI)
	auto keyboardSpr = ButtonSprite::create("Keyboard", 120, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
	_keyboardSpr = keyboardSpr;
	_keyboardBtn = MenuItemSpriteExtra::create(keyboardSpr, [this](Node* s) { onKeyboard(s); });
	_buttonMenu->addChild(_keyboardBtn);

	auto touchSpr = ButtonSprite::create("Touch", 120, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
	_touchSpr = touchSpr;
	_touchBtn = MenuItemSpriteExtra::create(touchSpr, [this](Node* s) { onTouch(s); });
	_buttonMenu->addChild(_touchBtn);

	auto controllerSpr = ButtonSprite::create("Controller", 120, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 26.f);
	_controllerSpr = controllerSpr;
	_controllerBtn = MenuItemSpriteExtra::create(controllerSpr, [this](Node* s) { onController(s); });
	_buttonMenu->addChild(_controllerBtn);

	// Apply Creator Controls: width 150, GJ_button_04. The row is the popup's bottom + 22; x = (w/2 + 160 - 50) - width / 2
	auto applySpr = ButtonSprite::create("Apply Creator Controls", 150, 0, 0.6f, true,
		GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 26.f);
	_applyBtn = MenuItemSpriteExtra::create(applySpr, [this](Node* s) { onApplyCreator(s); });
	_buttonMenu->addChild(_applyBtn);
	const float applyW = applySpr->getContentSize().width;
	_applyBtn->setPosition({cx + W * 0.5f - 50.f - applyW * 0.5f, cy - H * 0.5f + 22.f});

	// info (GJ_infoIcon_001, scale 0.7) at the top-right corner, close (GJ_closeBtn_001, scale 0.7) at the top-left
	auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.7f);
	auto infoBtn = MenuItemSpriteExtra::create(infoSpr, [this](Node* s) { onInfo(s); });
	_buttonMenu->addChild(infoBtn);
	infoBtn->setPosition({cx + W * 0.5f - 18.f, top - 18.f});

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.7f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node* s) { onClose(s); });
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition({cx - W * 0.5f, top});

	refreshModeUI();
	return true;
}

// PlatformerControlsPopup::sourceIsCustom (0xcfa258)
bool PlatformerControlsPopup::sourceIsCustom() const
{
	return _level && _level->_controlsSource == 1;
}

// PlatformerControlsPopup::presentClasses (0xcfa70c): the draft's classes, else +0x510
int PlatformerControlsPopup::presentClasses() const
{
	return _draft ? _draft->presentClasses() : _presentShipped;
}

// PlatformerControlsPopup::updateEditLabel (0xcfa63c)
void PlatformerControlsPopup::updateEditLabel()
{
	if (_editLabel)
		_editLabel->setString(sourceIsCustom() ? "Edit Custom Controls" : "Edit Global Controls");
}

// PlatformerControlsPopup::refreshApplyVisible (0xcfa68c): shown when the level has creator controls (+0x6f8, k147)
void PlatformerControlsPopup::refreshApplyVisible()
{
	const bool show = _level && !_level->_creatorControls.empty();
	if (_applyBtn)
	{
		_applyBtn->setVisible(show);
		_applyBtn->setEnabled(show);
	}
}

// PlatformerControlsPopup::refreshModeUI (0xcfa92c): the class buttons at x = w/2 (w/2 - 45 custom), y = top - row,
// shown only in custom mode
void PlatformerControlsPopup::refreshModeUI()
{
	const bool custom = sourceIsCustom();
	const auto visible = Director::getInstance()->getVisibleSize();
	const float H = 226.f;
	const float top = visible.height * 0.5f + H * 0.5f;
	const float x = custom ? visible.width * 0.5f - 45.f : visible.width * 0.5f;

	MenuItemSpriteExtra* rows[3] = {_keyboardBtn, _touchBtn, _controllerBtn};
	for (int i = 0; i < 3; i++)
	{
		if (!rows[i]) continue;
		rows[i]->setPosition({x, top - kClassRowY[i]});
		rows[i]->setVisible(custom);
		rows[i]->setEnabled(custom);
	}
	refreshApplyVisible();
	refreshClassUI();
}

// PlatformerControlsPopup::syncSourceUI (0xcfac08): the toggler, the edit label and the mode follow the source
void PlatformerControlsPopup::syncSourceUI()
{
	if (_sourceToggle)
		_sourceToggle->toggle(sourceIsCustom());
	updateEditLabel();
	refreshModeUI();
}

// PlatformerControlsPopup::refreshClassUI (0xcfa878): GJ_button_01 when the class is present (or global), else 04
void PlatformerControlsPopup::refreshClassUI()
{
	_presentClasses = presentClasses();
	const bool custom = sourceIsCustom();
	ButtonSprite* sprs[3] = {_keyboardSpr, _touchSpr, _controllerSpr};
	for (int i = 0; i < 3; i++)
	{
		if (!sprs[i]) continue;
		const bool present = (_presentClasses & kClassBits[i]) != 0;
		sprs[i]->updateBGImage(GameToolbox::getTextureString((!custom || present) ? "GJ_button_01.png" : "GJ_button_04.png"));
	}
}

// PlatformerControlsPopup::onToggleSource (0xcfac48): flip level +0x730, the UI and the running level follow
void PlatformerControlsPopup::onToggleSource(MenuItemToggler* item)
{
	if (!_level) return;
	_level->_controlsSource = sourceIsCustom() ? 0 : 1;
	updateEditLabel();
	refreshModeUI();
	reapplyRuntime();
}

// PlatformerControlsPopup::reapplyRuntime (0xcfa5fc): the running level's UILayer resolves its controls again
void PlatformerControlsPopup::reapplyRuntime()
{
	if (auto pl = PlayLayer::getInstance())
		if (auto ui = pl->m_pHudLayer)
			ui->resolveLevelControls();
}

// PlatformerControlsPopup::ensureCustomDraft (0xcfa278): the level's custom text (k149) or a seedBase config
void PlatformerControlsPopup::ensureCustomDraft()
{
	if (_draft) return;
	if (_level && !_level->_controlsB64.empty())
		_draft = LevelControlConfig::createFromB64(_level->_controlsB64);
	else
	{
		_draft = new LevelControlConfig();
		_draft->seedBase();
	}
	_draftB64 = _draft->encodeB64();
}

// PlatformerControlsPopup::commitCustomDraft (0xcfbf30): a changed draft goes to the level (k149) and flags it (k153)
void PlatformerControlsPopup::commitCustomDraft()
{
	if (!_draft) return;
	const std::string text = _draft->encodeB64();
	if (text != _draftB64 && _level)
	{
		_level->_controlsB64 = text;
		_level->_controlsFromCreator = true;
	}
	_draftB64 = text;
}

// PlatformerControlsPopup::onKeyboard (0xcfa4d8): global -> KeybindingsLayer::create(0); custom -> LevelBindingsLayer
void PlatformerControlsPopup::onKeyboard(ax::Node* sender)
{
	if (!sourceIsCustom())
	{
		KeybindingsLayer::create()->show();
		return;
	}
	ensureCustomDraft();
	LevelBindingsLayer::create(&_draft->keyboard, false)->show();
}

// PlatformerControlsPopup::onController (0xcfa544): custom controls only - LevelBindingsLayer (controller)
void PlatformerControlsPopup::onController(ax::Node* sender)
{
	if (!sourceIsCustom()) return;
	ensureCustomDraft();
	LevelBindingsLayer::create(&_draft->controller, true)->show();
}

// PlatformerControlsPopup::onTouch (0xcfa590): TouchControlEditLayer on the global layout or the draft's
void PlatformerControlsPopup::onTouch(ax::Node* sender)
{
	if (!sourceIsCustom())
	{
		TouchControlEditLayer::create(false, nullptr)->show();
		return;
	}
	ensureCustomDraft();
	TouchControlEditLayer::create(false, _draft)->show();
}

// PlatformerControlsPopup::onInfo (0xcfa040): FLAlertLayer 400 wide with the info text from the binary
void PlatformerControlsPopup::onInfo(ax::Node* sender)
{
	static const char* kInfo =
		"<cy>Global</c> controls are used in every level.\n"
		"<cg>Custom</c> controls only apply to this level.\n"
		"Keyboard, Touch and Controller are separate.\n"
		"Only the ones you change are used.\n"
		"Creator controls apply automatically unless disabled in Options.\n"
		"<cl>Apply Creator Controls</c> copies them to your custom controls.\n"
		"<co>Update</c> fetches the latest.\n"
		"Creators: select what to include and press <co>Upload Selected</c>.";
	AlertLayer::create("Controls", kInfo, "OK", 400.f, nullptr)->show();
}

// PlatformerControlsPopup::onApplyCreator (0xcfc4c4): the creator's controls (k147) become the level's custom ones,
// the draft is dropped, then the "Creator controls applied" toast
void PlatformerControlsPopup::onApplyCreator(ax::Node* sender)
{
	if (!_level || _level->_creatorControls.empty()) return;
	_level->_controlsB64 = _level->_creatorControls;
	_level->_controlsFromCreator = false;
	_level->_controlsSource = 1;
	delete _draft;
	_draft = nullptr;
	auto* shipped = LevelControlConfig::createFromB64(_level->_controlsB64);
	_presentShipped = shipped->presentClasses();
	delete shipped;
	syncSourceUI();
	reapplyRuntime();
	addChild(TextAlertPopup::create("Creator controls applied", 0.5f, 0.6f, 150), 100);
}

// PlatformerControlsPopup::onClose (0xcfc488): commit the draft, refresh, close
void PlatformerControlsPopup::onClose(ax::Node* sender)
{
	commitCustomDraft();
	refreshClassUI();
	reapplyRuntime();
	close();
}
