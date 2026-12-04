#pragma once

#include <map>
#include <string>

#include "TabbedPopupLayer.h"

class MenuItemToggler;
class GDTextInput;
class Slider;

// The "Settings" popup of OptionsLayer's Options button in GD 2.209 (GameSettingsLayer : TabbedPopupLayer; create = FUN_1402c0220, RVA 0x2c0110-0x2c6fe0).
// Six tabs of toggles, the "Keys" button, two value controls (createValueControlAdvanced): "Offset" (tag -3, Audio), "Scroll" (tag -4, Other).
class GameSettingsLayer : public TabbedPopupLayer
{
public:
	static GameSettingsLayer* create(int defaultTab = 0);   // FUN_1402c2640(editor, tab): the last tab if there is one, else this
	void onClose() override;

private:
	// The parameters of one value control (GD's ValueControl args struct, ctor FUN_14009bcf0 at 0x9bcf0 gives the defaults)
	struct ValueSpec
	{
		int tag;                 // GD [0x00]: the variable tag (-3 Offset, -4 Scroll)
		const char* label;       // GD [0x02]
		float scale;             // GD [0x0c]: 0.7 for both settings
		float labelScale;        // GD [0x22]: label scale factor (0.5 -> label 0.7 * 0.5 = 0.35)
		int type;                // GD [0x0e]: 1 decimal number, 2 signed integer, 3 unsigned integer, 4 text
		int decimals;            // GD [0x16]: forced to 0 for types 2/3, clamped to 0..4
		float minValue;          // GD [0x11]: the slider's minimum (dict +0x348)
		float maxValue;          // GD [0x12]: the slider's maximum (dict +0x350)
		float width;             // GD [0x18]: 70 (ctor default)
		const char* font;        // GD [0x1a]: "bigFont.fnt"
		const char* infoTitle;   // the info icon's alert title (the Music Offset / Scroll Sensitivity strings)
		const char* infoText;    // the info icon's alert text
	};
	bool init(int defaultTab);
	void addOption(int tab, const char* label, const char* key, const char* info);
	// One checkbox. `key` null = heading with no variable (tag -1); `tag` overrides the tag (GD's gv -2 heading);
	// `grey` = GD's param_5: the label and the checkbox art are drawn 0x969696.
	void addToggle(int tab, const char* label, const char* key, int tag, const char* info, bool grey);
	void onToggle(int tag, bool on);
	void openKeybinds();
	void openSavedSongs();
	void clearPlatformerSaves();
	// FUN_1402c2970 (GD 0x2c2970): the Offset and Scroll value controls (tabs Audio and Other)
	void addValueControls();
	// SetupTriggerPopup::createValueControlAdvanced (GD 0x609a30): label, box + text input, slider, value ranges
	void addValueControl(int tab, int subPage, const ValueSpec& spec, ax::Vec2 position, bool arrowsOff);
	// SetupTriggerPopup::updateValueControls (0x60b5a0): stores the value, shows it in the text input, moves the slider
	void setValueDisplay(int tag, float value);
	// SetupTriggerPopup::updateInputNode (0x60b650): the text of the input for a value (%i / %.0Nf by decimals)
	void updateInputText(int tag, float value);
	// triggerValueFromSliderValue (0x60fc60) / triggerSliderValueFromValue (0x60fcf0)
	float valueFromSlider(int tag, float t) const;
	float sliderFromValue(int tag, float value) const;
	// triggerSliderChanged (0x6095a0): the slider was dragged to normalised position t
	void onSliderChanged(int tag, float t);
	// textChanged (0x608f30): the text input now holds `text`
	void onTextChanged(int tag);
	// FUN_1402c47d0 (GD 0x2c47d0) value branch for tags -3 / -4: the value is written to its GameManager field
	void commitValue(int tag, float value);
	// FUN_1402c2970: the widgets after the toggles
	void addLayoutWidgets();
	// FUN_1402c3d20 / FUN_1402c3db0: the stepper arrows (delta = +1 for the right arrow, -1 for the left one)
	void stepPerRow(int delta);
	void stepRows(int delta);

	std::map<int, std::string> _keys;   // tag -> game variable key
	std::map<int, std::string> _info;   // tag -> info description

	// Value controls by tag (GD dicts: +0x340 value, +0x348 min, +0x350 max, +0x2f8 input, +0x300 slider)
	std::map<int, float> _values;
	std::map<int, float> _minValues;
	std::map<int, float> _maxValues;
	std::map<int, int> _decimals;
	std::map<int, GDTextInput*> _inputs;
	std::map<int, Slider*> _sliders;

	int _perRow = 0;                    // GD +0x484: "0049" (Buttons Per Row), clamped 6..12
	int _rows = 0;                      // GD +0x488: "0050" (Button Rows), clamped 2..3
	bool _legacyMoveMenu = false;       // GD +0x4a0: gv 0191 when the popup opened
	bool _dpadSwap = false;             // GD +0x4a1: gv 0247 when the popup opened
	ax::Label* _perRowValue = nullptr;  // GD +0x490
	ax::Label* _rowsValue = nullptr;    // GD +0x498
	int _savedOffset = 0;               // the music offset and scroll sensitivity at open (saved on close when changed)
	float _savedScroll = 1.f;

	// GD DAT_1408f9478: the tab that was open last time, reopened by the next instance
	static AX_DLL int s_lastTab;
};
