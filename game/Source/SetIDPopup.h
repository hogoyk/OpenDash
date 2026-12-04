#pragma once

#include <functional>
#include <string>

#include "PopupLayer.h"


class GDTextInput;

// GD SetIDPopup (init gd-ida-decomp.cpp:504744): a 220 x 150 panel, a number field between arrows, optional reset,
// confirm and X. Everything but X reports the clamped value to `onClosed`.
class SetIDPopup : public PopupLayer
{
public:
	static SetIDPopup* create(int value, int min, int max, const std::string& title, const std::string& button, bool reset,
							  int defaultValue, float yOffset, std::function<void(int)> onClosed);
	void close() override;
	// SetFolderPopup (a subclass in GD: valueChanged 0x438)
	std::function<void(int)> onValueChanged;
	int getValue() const { return _value; }
	GDTextInput* input() const { return _input; }
	void setValueQuiet(int value) { _value = value; }   // (GD writes +0x2a0 directly)
	ax::Menu* getMenu() const { return _buttonMenu; }

	// GD SetIDPopup::init (2.2081 0x29b340), which create runs
	bool init(int value, int min, int max, std::string title, std::string button, bool reset, int defaultValue,
						  float yOffset, bool numberInput, bool arrows);

private:
	bool initLayer(int value, int min, int max, const std::string& title, const std::string& button, bool reset, int defaultValue,
				   float yOffset);
	void updateTextInputLabel();
	void finish(bool cancelled);

	GDTextInput* _input = nullptr;
	int _value = 0, _min = 0, _max = 0, _default = 0;
	bool _updating = false;
	bool _done = false;
	std::function<void(int)> _onClosed;

};
