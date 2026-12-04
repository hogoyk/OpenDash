#include "GameSettingsLayer.h"
#include "GameStatsManager.h"
#include "PlayLayer.h"
#include "ODEnv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GameManager.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "LevelEditorLayer.h"
#include "editor/EditorUI.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "Slider.h"
#include "SongsLayer.h"
#include "VideoOptionsLayer.h"
#include "GameToolbox/getTextureString.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

#if __has_include("KeybindingsLayer.h")
#include "KeybindingsLayer.h"
#define OPENDASH_HAS_KEYBINDINGS 1
#endif

USING_NS_AX;

int GameSettingsLayer::s_lastTab = -1;   // GD DAT_1408f9478

// FUN_1402c0220 (create, GD 0x2c0220): the 400 x 280 GJ_square07 popup, then the tabs and their options
GameSettingsLayer* GameSettingsLayer::create(int defaultTab)
{
	auto ret = new (std::nothrow) GameSettingsLayer();
	if (ret && ret->init(defaultTab))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GameSettingsLayer::init(int defaultTab)
{
	if (!initTabbedPopup(400.f, 280.f, nullptr))
		return false;

	// GD 0x2c03e9-0x2c0428: right after SetupTriggerPopup::init, the GJ_square06 frame (m_mainLayer child tag 3) takes
	// setColor(0x50, 0x57, 0x69) = (80, 87, 105), the same tint KeybindingsLayer gives its frame
	if (auto frame = dynamic_cast<ui::Scale9Sprite*>(_mainLayer->getChildByTag(3)))
		frame->setColor(Color32(80, 87, 105, 255));

	// FUN_1402c0500 (GD 0x2c0500): the six tabs (Gameplay, Visual, Practice, Editor, Audio, Other), then the "Keys"
	// button (tag -1003) at the end of the tab row
	addTab("Gameplay");
	addTab("Visual");
	addTab("Practice");
	addTab("Editor");
	addTab("Audio");
	addTab("Other");

	// 0x2c0853: ButtonSprite::init("Keys", 58, 0, 0.475, false, "goldFont.fnt", "GJ_button_05.png", 25)
	auto keysSpr = ButtonSprite::create("Keys", 58, false, 0.475f, false, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_05.png"), 25.f);
	auto keys = MenuItemSpriteExtra::create(keysSpr, [this](Node*) { openKeybinds(); });
	keys->setTag(-1003);
	addTabRowButton(keys);

	// FUN_1402c09d0 (GD 0x2c09d0): the toggles, in GD's order. A tab's sub-page holds 12 of them (see addOption).
	// Gameplay (tab 0)
	addOption(0, "Auto-Retry", "0026", "Restarts level upon death automatically.");
	addOption(0, "Faster Reset", "0052", "Restarts in 0.5s instead of 1.0s upon death.");
	addOption(0, "Click Between Steps", "0177",
			  "Toggles substeps on, allowing you to click in-between the default normal steps. This may affect performance.");
	addOption(0, "Click On Steps", "0176",
			  "Allows you to click on every step, regardless of your refresh rate. This is beneficial for users below 240 Hz.");
	addOption(0, "Lock Cursor In-Game", "0128", "Locks and hides cursor during gameplay.");
	addOption(0, "Flip 2-Player\nControls", "0010", "Flips which side controls which player during 2-player mode.");
	addOption(0, "Always Limit\nControls", "0011", "Limits player 1 controls to one side even when dual mode is inactive.");
	addOption(0, "Disable Thumbstick", "0028", "Disables mouse movement when using a controller thumbstick.");
	addOption(0, "Disable Auto\nCreator Controls", "0203", "Ignores creator controls in platformer levels.");
	addOption(0, "Progress Bar", nullptr, nullptr);   // heading: gv -1, no info
	addOption(0, "Percentage", "0040", nullptr);
	addOption(0, "Show Time", "0145", nullptr);

	// Visual (tab 1)
	addOption(1, "Show Cursor In-Game", "0024", "Shows cursor and pause button during gameplay.");
	addOption(1, "Hide Attempts", "0135", "Hides the attempt counter when playing levels.");
	addOption(1, "Flip Pause Button", "0015", "Flips the location of the pause button.");
	addOption(1, "Disable Portal Guide", "0129", "Disables extra indicators on portals.");
	addOption(1, "Orb Guide", "0130", "Enables extra indicators on orbs.");
	addOption(1, "Disable Orb Scale", "0140", "Disables the scaling effect on all orbs.");
	addOption(1, "Disable Trigger\nOrb Scale", "0141", "Disables the scaling effect on only trigger orbs.");
	addOption(1, "Disable Shake", "0172", "Disables shake effects.");
	addOption(1, "Disable Explosion\nShake", "0014", "Disables the shake effect that happens upon death.");
	addOption(1, "Disable Gravity\nEffect", "0072", "Disables the effect that happens upon changing gravity.");
	addOption(1, "Default Mini Icon", "0060", "Sets player icon in mini mode to default.");
	addOption(1, "Switch Spider\nTeleport Color", "0061",
			  "Toggles between main and secondary color for the teleport effect in spider mode.");
	addOption(1, "Switch Dash\nFire Color", "0062", "Toggles between main and secondary color for the fire effect from dash orbs.");
	addOption(1, "Switch Wave\nTrail Color", "0096", "Toggles between main and secondary color for the trail in wave mode.");
	addOption(1, "Disable Player\nTrail", "0196",
			  "Hides the player trail in all modes except wave, including the trail from orbs and pads.");
	addOption(1, "Disable Wave\nTrail", "0197", "Hides the trail in wave mode.");
	addOption(1, "Hide Playtest Text", "0174", "Hides text in the top left when using start positions or ignore damage.");
	addOption(1, "Hitbox On Death", "0179", "Shows hitboxes upon death in both normal and practice mode.");
	addOption(1, "Hitbox Trail\nOn Death", "0214", "Shows a hitbox trail when you die, in normal and practice mode.");
	addOption(1, "Hitbox Trail\nHighlight", "0217",
			  "Draws the hitbox trail in solid red with no fade. Easier to see on some backgrounds.");

	// Practice (tab 2)
	addOption(2, "Hide Practice Buttons", "0071", "Hides the checkpoint buttons shown in practice mode.");
	addOption(2, "Hide Attempts", "0134", "Hides the attempt counter when playing levels in practice mode.");
	addOption(2, "Auto-Checkpoints", "0027", "Places checkpoints automatically in practice mode.");
	addOption(2, "No Auto-Checkpoints\nFor Start Pos", "0234",
			  "Disables automatic checkpoints when using StartPos in Practice mode.");
	addOption(2, "Quick-Checkpoints", "0068", "Tries to place checkpoints more often in practice mode.");
	addOption(2, "Death Effect", "0100", "Shows death effects in practice mode.");
	addOption(2, "Skip Death Triggers", "0212", "Skips <cy>On Death</c> triggers and extra reset time in practice mode.");
	addOption(2, "Normal Music\nIn Editor", "0125", "Plays normal music in sync to editor levels in practice mode.");
	addOption(2, "Show Hitboxes", "0166", "Shows hitboxes while in practice mode.");
	addOption(2, "Disable Player Hitbox", "0171",
			  "Disables the player's hitbox in practice mode\n(if hitboxes are shown).");
	addOption(2, "Show Hitbox Trail", "0213", "Shows a hitbox trail in practice mode.");
	addOption(2, "Disable Checkpoints", "0146", nullptr);

	// Editor (tab 3)
	addOption(3, "Draw Trigger Boxes", "0044", "Draws the hitbox for touch triggered objects.");
	addOption(3, "Playtest No UI", "0046", "Hides part of the editor's user interface during playtesting.");
	addOption(3, "Playtest Music", "0002", "Plays music during playtesting.");
	addOption(3, "Effect Lines", "0043", "Shows a vertical line for triggers to indicate where they are activated.");
	addOption(3, "Duration Lines", "0058", "Shows a horizontal line for triggers to indicate how long they are active.");
	addOption(3, "Grid On Top", "0039", "Shows the grid on top of objects in editor.");
	addOption(3, "Playtest No Grid", "0079", "Hides grid during playtesting.");
	addOption(3, "Hide Background", "0078", "Hides background in editor.");
	addOption(3, "Link Controls", "0097",
			  "Enables option to link objects together in the editor. Linked objects are always selected and deleted together.");
	addOption(3, "Hold To Swipe", "0057",
			  "Enables swiping after holding down anywhere on the grid for a short duration. Useful when selecting objects without the need to toggle swiping manually.");
	padTabToSubPage(3);   // FUN_1402c09d0: the current tab's counter is rounded up to a multiple of 12
	addOption(3, "Swipe Cycle Mode", "0059",
			  "Cycles through touched objects instead of adding to selection when tapping in the same position while swiping is enabled. Useful if you want to select multiple objects that are mixed with other objects.");
	addOption(3, "Layer Locking", "0103", "Allows you to click on the editor layer number to lock and unlock a layer.");
	addOption(3, "Show Clicks", "0149", "Shows a marker during playtesting when the player clicks.");
	addOption(3, "Auto-Pause", "0150",
			  "Pauses gameplay when starting from a start position to prepare gameplay. Click a second time to actually start playing. This is used to handle start lag in larger levels.");
	addOption(3, "Hide Path", "0152", "Hides the player path from playtesting.");
	addOption(3, "Start Optimization", "0151", "Tries to speed up start position loading in editor. Experimental.");
	addOption(3, "Hide Particle Icons", "0137", "Hides particle icons while preview mode is enabled.");
	addOption(3, "Increase Undo/Redo", "0013", "Increases maximum undo and redo limit from 200 to 1000 in editor.");
	addOption(3, "Playtest Smooth Fix", "0102", "Enables smooth fix when playtesting in the editor.");
	addOption(3, "Increase Scale", "0112",
			  "Increases maximum object scale to 4x and minimum scale to 0.25x. Note that objects larger than 6x grid size may disappear near the screen edge. This may be fixed in the future.");
	addOption(3, "Disable Paste\nState Groups", "0156",
			  "Makes it so that pasting state no longer updates the group info of the target object(s). Group state can be pasted directly on the edit group page instead.");
	addOption(3, "Small Warp Buttons", "0169", "Warp control buttons are 50% smaller. (Restart editor)");
	addOption(3, "Static Trace Arrows", "0181", "Disable the arrows showing directed connections when using Trace In/Out.");
	addOption(3, "Legacy Move Menu", "0191", "Uses the classic grid layout for move buttons instead of the d-pad layout.");
	addOption(3, "Disable Zoom Label", "0195", "Hides the zoom label when zooming.");
	addOption(3, "Hitbox Trail", "0215", "Shows a trail of previous hitboxes while playtesting. The trail stays until the next playtest.");
	addOption(3, "Disable Anchor Snap", "0242", "Stops the warp anchor point from snapping to corners, midpoints and the grid.");
	addOption(3, "Disable Pinch", "0245", "Disables pinch to zoom and two-finger panning in the editor.");

	// Audio (tab 4): FUN_1402c09d0 sets the tab index to 4 at 0x2c2032 (the fifth tab of FUN_1402c0500)
	addToggle(4, "Practice Music Sync", nullptr, -2,
			  "Plays normal music in practice mode in main and online levels. <cy>Requires the Music Unlocker.</c>",
			  !GameStatsManager::practiceMusicSyncUnlocked());
	addOption(4, "Audio Visualizer", "0144", nullptr);
	addOption(4, "Change Custom Songs\nLocation", "0033", "Saves custom songs in a different directory. May fix custom songs not working.");
	addOption(4, "Disable Song Alert", "0083", "Removes the alert shown when starting levels without the song downloaded.");
	addOption(4, "No Song Limit", "0018", "Stops automatic deletion of custom songs. This is done by default to save space.");
	addOption(4, "Reduce Quality\n(Read Info)", "0142",
			  "Lowers audio sampling rate from 44100 Hz to 24000 Hz. Requires restarting to take effect.");
	addOption(4, "Audio Fix 01", "0159",
			  "Increases the audio buffer size, which may fix certain issues. Do not enable if audio is working fine. Causes a slight more audio delay. Requires restarting to take effect.");

	// Other (tab 5): FUN_1402c09d0 sets the tab index to 5 at 0x2c2296
	addOption(5, "Increase Draw Capacity", "0066",
			  "Increases draw capacity for batch nodes at level start. Can improve performance on some levels, but may cause issues on low-end devices.");
	addOption(5, "Low Detail", "0108", "Enables low detail mode on levels that support it automatically.");
	addOption(5, "Disable High Object\nAlert", "0082", "Removes the alert shown when starting levels with a high object count.");
	addOption(5, "Extra LDM", "0136", "Removes glow and enter effects while in low detail mode. Levels without LDM show LDM Lite.");
	addOption(5, "Increase Maximum\nLevels", "0042",
			  "Increases maximum locally saved levels from 10 to 100. This refers to level data, not statistics. Enabling this can make your save file considerably larger, so keeping the option off is recommended for quicker saving.");
	addOption(5, "Disable Level Saving", "0119",
			  "Saves level statistics as usual, but levels need to be redownloaded every time you restart the game. Makes saving and loading faster.");
	addOption(5, "Save Gauntlets", "0127",
			  "Saves gauntlet levels locally so they do not have to be redownloaded. Increases save time but helpful if you have poor connection.");
	addOption(5, "Disable Shader\nAnti-Aliasing", "0155", "Disables anti-aliasing on shader effects.");
	addOption(5, "Show Info Label", "0109", nullptr);
	addOption(5, "More Comments", "0094", "Shows more comments per page. Why not?");
	addOption(5, "Load Comments", "0090", "Loads comments automatically.");
	addOption(5, "New Completed Filter", "0073",
			  "Makes completed levels filter based only on percentage from update 2.1. Useful to rebeat levels for Mana Orbs.");
	addOption(5, "Increase Local Levels\nPer Page", "0093", "Increases created and saved levels per page from 10 to 20.");
	addOption(5, "Manual Level Order", "0084",
			  "Places new levels last in the saved levels list. Useful if you want to manually move levels to the top.");
	addOption(5, "Percentage Decimals", "0126", "Shows decimals in level progress.");
	addOption(5, "Show Leaderboard\nPercentage", "0099",
			  "Toggles viewing the leaderboard percentage you have on levels. To upload your level progress to the level leaderboard, you need to replay levels completed before 2.11.");
	addOption(5, "Do Not...", "0095", "Does not do anything... Well, nothing useful.");
	addOption(5, "Confirm Exit", "0167", "Adds an extra confirmation window when exiting levels.");
	addOption(5, "Fast\nMenu", "0168", "Makes transitions between menu pages faster.");
	addOption(5, "Disable Auto-Save\nPlatformer", "0192",
			  "Stops the game from automatically saving checkpoints on platformer levels. Existing saves are kept until you clear them.");
	addOption(5, "Hide Mod Buttons", "0235", "Hides the report, admin panel and mod chat buttons. For streaming.");
	// OpenDash's own option, on a third Other sub-page so GD's two pages stay exactly as they are (page 1's bottom row
	// holds the Scroll control and Clear Plat. Saves). Game variable ids from 9001 are clear of GD's.
	padTabToSubPage(5);
	addOption(5, "Unlock Demon\nLevels", "9001",
			  "Unlocks demon levels without the required Secret Coins.");
	addOption(5, "Unlock All\nIcons", "9002",
			  "Unlocks all icons and effects in the icon kit.");
	addOption(5, "Unlock All\nColors", "9003", "Unlocks all colors in the icon kit.");
#if defined(_WIN32) || defined(__ANDROID__) || defined(__linux__)   // (the Win32 / Linux loops, AxmolPlayerJni odDrawDivideFrame: the web has no loop of its own)
	addOption(5, "Draw Divide", "9005",
			  "Draws once per refresh when FPS is above the refresh rate. Requires vertical sync to be disabled.");
#endif
#ifdef __EMSCRIPTEN__
	addOption(5, "Clicky\nCursor", "9004",
			  "Changes the cursor when hovering over buttons and text boxes.");
#endif

	// FUN_1402c2970 (GD 0x2c2970): the Offset and Scroll value controls, then the widgets after the toggles
	addValueControls();
	addLayoutWidgets();

	// Screenshot aid only: OPENDASH_SETTINGS_TAB=<n> opens the popup on tab n
	if (const char* env = odGetenv("OPENDASH_SETTINGS_TAB"))
		s_lastTab = std::atoi(env);

	// GD 0x2c0220: the tab that was open last time, or the first tab
	selectTab(s_lastTab >= 0 && s_lastTab < tabCount() ? s_lastTab : defaultTab);
	return true;
}

// FUN_1402c2970 (GD 0x2c2970): "Offset" on the Audio tab's sub-page 0 and "Scroll" on the Other tab's sub-page 1, both at
// P = (W/2 - w/2 + 90, H/2 - h/2 + 40) in the bottom row those sub-pages leave free
void GameSettingsLayer::addValueControls()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const Vec2 at(win.x * 0.5f - _width * 0.5f + 90.f, win.y * 0.5f - _height * 0.5f + 40.f);

	auto* gm = GameManager::getInstance();
	_savedOffset = gm->_musicOffset;
	_savedScroll = gm->_scrollSensitivity;

	ValueSpec offset{};
	offset.tag = -3;
	offset.label = "Offset";
	offset.scale = 0.7f;
	offset.labelScale = 0.5f;
	offset.type = 2;
	offset.decimals = 2;   // the ctor default; types 2/3 force 0 (GD clamps the decimals on creation)
	offset.minValue = -100.f;
	offset.maxValue = 100.f;
	offset.width = 70.f;
	offset.font = "bigFont.fnt";
	offset.infoTitle = "Music Offset";
	offset.infoText = "Offset the game music in milliseconds.";
	addValueControl(4, 0, offset, at, false);
	setValueDisplay(-3, (float)gm->_musicOffset);

	ValueSpec scroll{};
	scroll.tag = -4;
	scroll.label = "Scroll";
	scroll.scale = 0.7f;
	scroll.labelScale = 0.5f;
	scroll.type = 1;
	scroll.decimals = 2;
	scroll.minValue = 0.5f;
	scroll.maxValue = 3.f;
	scroll.width = 70.f;
	scroll.font = "bigFont.fnt";
	scroll.infoTitle = "Scroll Sensitivity";
	scroll.infoText = "Scroll wheel speed in menus and the editor.";
	addValueControl(5, 1, scroll, at, false);
	setValueDisplay(-4, gm->_scrollSensitivity);
}

// SetupTriggerPopup::createValueControlAdvanced (GD 0x609a30); positions in the popup's node space, GD's order
void GameSettingsLayer::addValueControl(int tab, int subPage, const ValueSpec& spec, ax::Vec2 position, bool arrowsOff)
{
	const float S = spec.scale;
	const float width = spec.width;
	const int tag = spec.tag;
	(void)arrowsOff;   // GD's arrow flag is off for both settings (no arrows, no reset button)

	// The decimals are forced to 0 for the integer types and clamped to 4 otherwise (GD: param_2[0x16])
	int decimals = (spec.type == 2 || spec.type == 3) ? 0 : std::min(spec.decimals, 4);
	_decimals[tag] = decimals;
	_minValues[tag] = spec.minValue;
	_maxValues[tag] = spec.maxValue;

	// Label (anchor 1, 0.5 at the control's position: the label sits left of the box)
	auto label = Label::createWithBMFont(GameToolbox::getTextureString(spec.font), spec.label);
	label->setAnchorPoint({1.f, 0.5f});
	label->setScale(0.7f * spec.labelScale);
	label->setPosition(position);
	addTabItem(tab, label, false, subPage);

	// Box: the Scale9 background at the right of the label
	const Vec2 boxAt = position + Vec2((width * 0.5f + 10.f) * S, 0.f);
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
	box->setOpacity(100);
	box->setContentSize({width, 30.f});
	box->setScale(S);
	box->setPosition(boxAt);
	box->setLocalZOrder(-1);
	addTabItem(tab, box, false, subPage);

	// Text input on the box: 40 * S tall, (width - 10) * S wide; the label is at most 0.6 * S and (width - 20) * S wide
	auto input = GDTextInput::create((width - 10.f) * S, 40.f * S, "Num", spec.font);   // GDTextInput resolves the font itself
	input->setPosition(boxAt);
	input->setLocalZOrder(20);
	input->setMaxLabelScale(0.6f * S);
	input->setMaxLabelWidth((width - 20.f) * S);
	const char* chars = spec.type == 2 ? "0123456789-" : spec.type == 3 ? "0123456789" : spec.type == 4
		? " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~"
		: "0123456789-.";
	input->setAllowedChars(chars);
	input->setCharLimit(((spec.type == 2 || spec.type == 3) ? 0 : decimals + 1) + 4);
	input->setLabelPlaceholderScale(0.4f);
	input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
	input->onClosed = [this, tag](GDTextInput*) { onTextChanged(tag); };
	input->onTextChanged = [this, tag](GDTextInput*) { onTextChanged(tag); };
	addTabItem(tab, input, false, subPage);
	_inputs[tag] = input;

	// Slider under the label (Slider scale 0.8 * S; GD's default maximum offset of 200 is kept)
	auto slider = Slider::create([this, tag](SliderThumb*) { onSliderChanged(tag, _sliders[tag]->getValue()); }, 0.8f * S);
	slider->setPosition(position + Vec2(0.f, -32.f * S));
	addTabItem(tab, slider, false, subPage);
	_sliders[tag] = slider;

	// Info icon (InfoAlertButton::create, GD 0x3cab70: GJ_infoIcon_001 at scale 0.5, m_sizeMult 1.5) at P + (-49, 5),
	// set in the menu's space. Its alert shows the title and the description of the setting.
	if (spec.infoTitle && spec.infoText)
	{
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.5f);
		const std::string title = spec.infoTitle;
		const std::string text = spec.infoText;
		auto infoBtn = MenuItemSpriteExtra::create(icon, [title, text](Node*) {
			AlertLayer::create(title, text, "OK", 380.f, nullptr)->show();
		});
		fitItemToScaledSprite(infoBtn);
		infoBtn->setSizeMult(1.5f);
		_buttonMenu->addChild(infoBtn);
		infoBtn->setPosition(_buttonMenu->convertToNodeSpace(position + Vec2(-49.f, 5.f)));
		addTabItem(tab, infoBtn, false, subPage);
	}
}

// updateValueControls (GD 0x60b5a0): the value is stored, the text input shows it and the slider follows
void GameSettingsLayer::setValueDisplay(int tag, float value)
{
	_values[tag] = value;
	updateInputText(tag, value);
	auto it = _sliders.find(tag);
	if (it != _sliders.end() && it->second)
		it->second->setValue(sliderFromValue(tag, value));
}

// SetupTriggerPopup::updateInputNode (GD 0x60b650): integer types (2, 3, 5) and decimals 0 print "%i", otherwise
// "%.0Nf" with N = decimals (1..4; anything else "%.02f")
void GameSettingsLayer::updateInputText(int tag, float value)
{
	auto it = _inputs.find(tag);
	if (it == _inputs.end() || !it->second)
		return;
	char buf[32];
	const int decimals = _decimals[tag];
	const bool integer = decimals == 0;
	if (integer)
		std::snprintf(buf, sizeof(buf), "%i", (int)value);
	else
		std::snprintf(buf, sizeof(buf), decimals == 1 ? "%.01f" : decimals == 3 ? "%.03f" : decimals == 4 ? "%.04f" : "%.02f",
					  (double)value);
	it->second->setString(buf);
}

// triggerValueFromSliderValue (GD 0x60fc60): min + (max - min) * t
float GameSettingsLayer::valueFromSlider(int tag, float t) const
{
	const float mn = _minValues.count(tag) ? _minValues.at(tag) : 0.f;
	const float mx = _maxValues.count(tag) ? _maxValues.at(tag) : 1.f;
	return (mx - mn) * t + mn;
}

// triggerSliderValueFromValue (GD 0x60fcf0): (v - min) / (max - min), clamped to 0..1
float GameSettingsLayer::sliderFromValue(int tag, float value) const
{
	const float mn = _minValues.count(tag) ? _minValues.at(tag) : 0.f;
	const float mx = _maxValues.count(tag) ? _maxValues.at(tag) : 1.f;
	float t = (value - mn) / (mx - mn);
	t = t > 1.f ? 1.f : t;
	return t < 0.f ? 0.f : t;
}

// triggerSliderChanged (GD 0x6095a0): the value comes from the slider and is truncated to the input's decimals
// (getTruncatedValue: a 0 decimal count truncates toward zero, otherwise rounds half away from zero)
void GameSettingsLayer::onSliderChanged(int tag, float t)
{
	float value = valueFromSlider(tag, t);
	const int decimals = _decimals.count(tag) ? _decimals.at(tag) : 0;
	if (decimals < 1)
		value = (float)(int)value;
	else
	{
		const float scale = std::pow(10.f, (float)decimals);
		value = std::round(value * scale) / scale;
	}
	_values[tag] = value;
	updateInputText(tag, value);
	commitValue(tag, value);
}

// textChanged (GD 0x608f30): the input's text is read as a number, truncated to its decimals and applied to the slider
void GameSettingsLayer::onTextChanged(int tag)
{
	auto it = _inputs.find(tag);
	if (it == _inputs.end() || !it->second)
		return;
	const float parsed = (float)std::atof(std::string(it->second->getString()).c_str());
	const int decimals = _decimals.count(tag) ? _decimals.at(tag) : 0;
	float value = parsed;
	if (decimals < 1)
		value = (float)(int)parsed;
	else
	{
		const float scale = std::pow(10.f, (float)decimals);
		value = std::round(parsed * scale) / scale;
	}
	_values[tag] = value;
	if (auto s = _sliders.find(tag); s != _sliders.end() && s->second)
		s->second->setValue(sliderFromValue(tag, value));
	commitValue(tag, value);
}

// FUN_1402c47d0 (GD 0x2c47d0), value branch: tag -3 writes the music offset as an int (FMODAudioEngine +0x26c), tag -4
// the scroll sensitivity as a float (GameManager +0x474)
void GameSettingsLayer::commitValue(int tag, float value)
{
	auto* gm = GameManager::getInstance();
	if (tag == -3)
		gm->_musicOffset = (int)value;
	else if (tag == -4)
		gm->_scrollSensitivity = value;
}

// FUN_1402c2970 (GD 0x2c2970): the widgets after the toggles: saved songs (Audio sub-page 0), Clear Plat. Saves (Other
// sub-page 1) and the Buttons Per Row / Button Rows steppers (Editor sub-page 0). W/H = window, w/h = panel.
void GameSettingsLayer::addLayoutWidgets()
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float W = win.x, H = win.y;
	const float w = _width, h = _height;
	const int audio = 4, editor = 3, other = 5;

	// Saved songs (GD: only when DAT_140906fd0[0x46] == 0; the flag's meaning is not decoded yet)
	auto savedSpr = Sprite::createWithSpriteFrameName("GJ_savedSongsBtn_001.png");
	auto saved = MenuItemSpriteExtra::create(savedSpr, [this](Node*) { openSavedSongs(); });   // tag -1001
	saved->setTag(-1001);
	saved->setSizeMult(1.2f);   // +0x174 = 0x3f99999a
	_buttonMenu->addChild(saved);
	saved->setPosition(_buttonMenu->convertToNodeSpace({w * 0.5f + W * 0.5f - 38.f, H * 0.5f - h * 0.5f + 38.f}));
	addTabItem(audio, saved, false, 0);

	// Clear Plat. Saves (tag -1004): ButtonSprite::init("Clear Plat. Saves", 0, 0, 0.475, false, goldFont, GJ_button_05, 25)
	auto clearSpr = ButtonSprite::create("Clear Plat. Saves", 0, false, 0.475f, false,
										 GameToolbox::getTextureString("goldFont.fnt"),
										 GameToolbox::getTextureString("GJ_button_05.png"), 25.f);
	auto clear = MenuItemSpriteExtra::create(clearSpr, [this](Node*) { clearPlatformerSaves(); });   // tag -1004
	clear->setTag(-1004);
	_buttonMenu->addChild(clear);
	clear->setPosition(_buttonMenu->convertToNodeSpace({W * 0.5f + 44.f, H * 0.5f - h * 0.5f + 26.f}));
	addTabItem(other, clear, false, 1);

	// The two steppers: gv 0049 Buttons Per Row, gv 0050 Button Rows (written back on close when changed).
	// +0x4a0 / +0x4a1: gv 0191 / gv 0247 as the popup opened (0x2c2df0)
	auto* gm = GameManager::getInstance();
	_perRow = gm->getIntGameVariable("0049");
	_rows = gm->getIntGameVariable("0050");
	_legacyMoveMenu = gm->getGameVariable("0191");
	_dpadSwap = gm->getGameVariable("0247");

	const float row = H * 0.5f - h * 0.5f + 28.f;   // GD fVar23
	const float labelY = row - 1.f;                 // GD fVar22 = fVar23 - 1.0 (DAT_140830a48)

	// Buttons Per Row: label, value and the two arrows (GJ_arrow_03_001, scale 0.6)
	auto perRowLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Buttons\nPer Row:");
	perRowLabel->setScale(0.45f);
	perRowLabel->setAnchorPoint({0.f, 0.5f});
	perRowLabel->setPosition(W * 0.5f - 172.f, labelY);
	addTabItem(editor, perRowLabel, false, 0);

	_perRowValue = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), std::to_string(_perRow));
	_perRowValue->setScale(0.85f);
	_perRowValue->setPosition(W * 0.5f - 65.f, row);
	addTabItem(editor, _perRowValue, false, 0);

	const Vec2 perRowAt(W * 0.5f - 65.f, row);
	auto perRowLeftSpr = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	perRowLeftSpr->setScale(0.6f);
	auto perRowLeft = MenuItemSpriteExtra::create(perRowLeftSpr, [this](Node*) { stepPerRow(-1); });
	perRowLeft->setTag(0);
	perRowLeft->setSizeMult(2.f);   // +0x174 = 0x40000000
	_buttonMenu->addChild(perRowLeft);
	perRowLeft->setPosition(_buttonMenu->convertToNodeSpace(perRowAt + Vec2(-32.f, -2.f)));
	addTabItem(editor, perRowLeft, false, 0);

	auto perRowRightSpr = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
	perRowRightSpr->setFlippedX(true);
	perRowRightSpr->setScale(0.6f);
	auto perRowRight = MenuItemSpriteExtra::create(perRowRightSpr, [this](Node*) { stepPerRow(1); });
	perRowRight->setTag(1);
	perRowRight->setSizeMult(2.f);   // +0x174 = 0x40000000
	_buttonMenu->addChild(perRowRight);
	perRowRight->setPosition(_buttonMenu->convertToNodeSpace(perRowAt + Vec2(32.f, -2.f)));
	addTabItem(editor, perRowRight, false, 0);

	// Button Rows: the same shape on the right half (GJ_arrow_02_001)
	auto rowsLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Button\nRows:");
	rowsLabel->setScale(0.45f);
	rowsLabel->setAnchorPoint({0.f, 0.5f});
	rowsLabel->setPosition(W * 0.5f + 20.f, labelY);
	addTabItem(editor, rowsLabel, false, 0);

	_rowsValue = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), std::to_string(_rows));
	_rowsValue->setScale(0.85f);
	_rowsValue->setPosition(W * 0.5f + 115.f, row);
	addTabItem(editor, _rowsValue, false, 0);

	const Vec2 rowsAt(W * 0.5f + 115.f, row);
	auto rowsLeftSpr = Sprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
	rowsLeftSpr->setScale(0.6f);
	auto rowsLeft = MenuItemSpriteExtra::create(rowsLeftSpr, [this](Node*) { stepRows(-1); });
	rowsLeft->setTag(0);
	rowsLeft->setSizeMult(2.f);   // +0x174 = 0x40000000
	_buttonMenu->addChild(rowsLeft);
	rowsLeft->setPosition(_buttonMenu->convertToNodeSpace(rowsAt + Vec2(-32.f, -2.f)));
	addTabItem(editor, rowsLeft, false, 0);

	auto rowsRightSpr = Sprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
	rowsRightSpr->setFlippedX(true);
	rowsRightSpr->setScale(0.6f);
	auto rowsRight = MenuItemSpriteExtra::create(rowsRightSpr, [this](Node*) { stepRows(1); });
	rowsRight->setTag(1);
	rowsRight->setSizeMult(2.f);   // +0x174 = 0x40000000
	_buttonMenu->addChild(rowsRight);
	rowsRight->setPosition(_buttonMenu->convertToNodeSpace(rowsAt + Vec2(32.f, -2.f)));
	addTabItem(editor, rowsRight, false, 0);
}

// FUN_1402c3d20 (GD 0x2c3d20): +1 for the right arrow, -1 for the left one; clamped to 6..12 (GD: < 6 -> 6, > 11 -> 12)
void GameSettingsLayer::stepPerRow(int delta)
{
	_perRow = std::clamp(_perRow + delta, 6, 12);
	_perRowValue->setString(std::to_string(_perRow));
}

// FUN_1402c3db0 (GD 0x2c3db0): +1 / -1, clamped to 2..3 (GD: < 2 -> 2, > 2 -> 3)
void GameSettingsLayer::stepRows(int delta)
{
	_rows = std::clamp(_rows + delta, 2, 3);
	_rowsValue->setString(std::to_string(_rows));
}

// FUN_1402c3e40 (GD 0x2c3e40): one checkbox with its label and, when there is a description, an info icon.
// A null key is a heading: its tag is -1 and it has no variable.
void GameSettingsLayer::addOption(int tab, const char* label, const char* key, const char* info)
{
	addToggle(tab, label, key, key ? std::atoi(key) : -1, info, false);
}

void GameSettingsLayer::addToggle(int tab, const char* label, const char* key, int tag, const char* info, bool grey)
{
	const Vec2 win = Director::getInstance()->getVisibleSize();
	const int slot = tabItemCount(tab) % kItemsPerSubPage;
	const Vec2 pos((slot % 2) ? win.x * 0.5f + 32.f : win.x * 0.5f - 160.f,
				   win.y * 0.5f + 75.f - 37.f * (float)(slot / 2));

	bool toggled = false;
	if (key)
	{
		_keys[tag] = key;
		toggled = GameManager::getInstance()->getGameVariable(key);
	}
	else if (tag == -2)   // Practice Music Sync: GameStatsManager item 12/17 (see onToggle)
		toggled = GameStatsManager::practiceMusicSyncUnlocked() && GameStatsManager::isItemEnabled(12, 17);

	ax::Label* text = nullptr;
	auto toggler = createToggleButton(
		label,
		[this](MenuItemToggler* sender) { onToggle(sender->getTag(), !sender->isToggled()); },
		toggled, _buttonMenu, pos, tabData(tab).layer, 0.7f, 0.35f, 500.f, {8.f, 0.f}, "bigFont.fnt", false, &text);
	toggler->setTag(tag);
	addTabItem(tab, toggler);
	if (text)
		addTabItem(tab, text, false);

	// FUN_1402c3e40 param_5 (the heading look): the label and both checkbox sprites are set to 0x969696
	if (grey)
	{
		const Color32 greyColor(0x96, 0x96, 0x96, 255);
		if (text)
			text->setColor(greyColor);
		for (auto* item : {toggler->_offButton, toggler->_onButton})
			if (auto* sprite = dynamic_cast<ax::Sprite*>(item->getNormalImage()))
				sprite->setColor(greyColor);
	}

	if (info)
	{
		_info[tag] = info;
		// The alert title is the label without its line breaks (GD replaces '\n' with ' ' in the copy it passes on)
		std::string title = label;
		for (char& c : title)
			if (c == '\n')
				c = ' ';
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.5f);
		auto infoBtn = MenuItemSpriteExtra::create(icon, [this, tag, title](Node*) {
			AlertLayer::create(title, _info[tag], "OK", 380.f, nullptr)->show();
		});
		fitItemToScaledSprite(infoBtn);
		infoBtn->setSizeMult(1.5f);   // InfoAlertButton::create (GD 0x3cab70) sets m_sizeMult 1.5 (+0x174 = 0x3fc00000)
		// FUN_1402c3e40: the icon sits at the checkbox's own (menu-space) position + (-17, 15), not the layer-space slot
		infoBtn->setPosition(toggler->getPosition() + Vec2(-17.f, 15.f));
		addTabItem(tab, infoBtn, false);
	}
}

// GameSettingsLayer's value setter (the vslot the trigger toggle calls with the new state): the variable is written,
// then the few settings that act at once are applied. Headings (tag -1) have no variable.
void GameSettingsLayer::onToggle(int tag, bool on)
{
	// Practice Music Sync (as GameOptionsLayer::onPracticeMusicSync): the item switched, then the running level re-reads it
	if (tag == -2)
	{
		if (!GameStatsManager::practiceMusicSyncUnlocked()) return;
		GameStatsManager::toggleEnableItem(12, 17, on);
		if (auto pl = PlayLayer::getInstance()) pl->toggleMusicInPractice();
		return;
	}
	auto it = _keys.find(tag);
	if (tag < 0 || it == _keys.end())
		return;
	GameManager::getInstance()->setGameVariable(it->second.c_str(), on);
	applyGameVariableSideEffects(it->second);
}

void GameSettingsLayer::openKeybinds()
{
#ifdef OPENDASH_HAS_KEYBINDINGS
	KeybindingsLayer::create()->show();
#endif
}

// tag -1001 (FUN_1402c51f0, GD 0x2c51f0): GJSongBrowser::create, added to the running scene (zorder 0x6a). The
// OpenDash saved songs browser is SongsLayer (a DropDownLayer).
void GameSettingsLayer::openSavedSongs()
{
	SongsLayer::create()->showLayer();
}

// tag -1004 (FUN_1402c51f0, GD 0x2c51f0): ClearPlatformerSavesPopup (FLAlertLayer "Clear Platformer Saves", init 0xa3080). No platformer
// checkpoint saves are kept, so confirming clears nothing; its options button is not ported.
void GameSettingsLayer::clearPlatformerSaves()
{
	AlertLayer::create("Clear Platformer Saves",
					   "Clears the saved checkpoint on all platformer levels.\nStats and best runs are kept.", "Cancel",
					   "Clear", 300.f, nullptr, [](Node*) {})
		->show();
}

// The popup keeps the tab that was open when it closed (GD FUN_1402c5ae0 stores it in DAT_1408f9478)
void GameSettingsLayer::onClose()
{
	s_lastTab = currentTab();
	// The value controls write their GameManager fields as they change; the save file is written once, on close
	auto* gm = GameManager::getInstance();
	if (gm->_musicOffset != _savedOffset || gm->_scrollSensitivity != _savedScroll)
		gm->save();
	// 0x2c7e80: the steppers' values are written back when they, gv 0191 or gv 0247 changed, and an open editor reloads its bars when
	// its pause layer resumes (GM +0x238 -> EditorUI +0x67f)
	if (gm->getIntGameVariable("0049") != _perRow || gm->getIntGameVariable("0050") != _rows
		|| gm->getGameVariable("0191") != _legacyMoveMenu || gm->getGameVariable("0247") != _dpadSwap)
	{
		gm->setIntGameVariable("0049", _perRow);
		gm->setIntGameVariable("0050", _rows);
		gm->save();
		if (auto* editor = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance()))
			if (editor->_editorUI) editor->_editorUI->_reloadBars = true;
	}
	TabbedPopupLayer::onClose();
}

// ---- smoke entries ----
#include "SmokeRegistry.h"
OD_SMOKE_UI(game_settings) { GameSettingsLayer::create()->show(); }
