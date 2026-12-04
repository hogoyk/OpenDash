#pragma once

#include <string>

#include "PopupLayer.h"

class TouchControlEditLayer;
class GDMenu;

// ControlSlotsPopup (2.2091 Android 0xd05ce4): the touch editor's "Control Slots"; Save n / Load n use slot n of the single or
// two-player layout under GD's keys ("dpadLayout01"..,  "dpadLayoutDual01"..; UILayer's dpadPersist).
class ControlSlotsPopup : public PopupLayer
{
public:
	// ControlSlotsPopup::create (0xd0611c): the editor and whether it is the two-player layout (GD's +0x400)
	static ControlSlotsPopup* create(TouchControlEditLayer* editor, bool dual);
	bool init(TouchControlEditLayer* editor, bool dual);
	~ControlSlotsPopup() override;

	void onKeyBack() override { close(); }

private:
	void onSave(ax::Node* sender);   // 0xd0754c
	void onLoad(ax::Node* sender);   // 0xd06e4c
	void showToast(const std::string& text);

	TouchControlEditLayer* _editor = nullptr;   // +0x3f8 (not owned)
	bool _dual = false;                          // +0x400
	GDMenu* _buttonMenu = nullptr;               // +0x228
};
