// GD 2.2091's colour popups: ColorSelectPopup 0x126b40, GJColorSetupLayer, ColorSelectLiveOverlay, GJSpecialColorSelect, and SelectFontLayer2
#pragma once
#include <functional>
#include <string>
#include "axmol/base/Types.h"
namespace gdobj { struct GDLevelSettings; }
class LevelEditorLayer;
class PopupLayer;

void showColorSelectPopup(gdobj::GDLevelSettings* settings, int channel, std::function<void()> closed);
void showColorSetupLayer(gdobj::GDLevelSettings* settings, std::function<void()> closed);
// GJColorSetupLayer with +0x2f0 set: pressing a channel closes it and hands the channel over (colorSetupClosed)
void showColorSetupPicker(gdobj::GDLevelSettings* settings, std::function<void(int)> picked);
// HSVWidgetPopup 0x12f670: ConfigureHSVWidget with inputs and the colour preview; h == -0.001 = mixed; closed unless left mixed
void showHSVWidgetPopup(float h, float s, float v, bool absS, bool absV, ax::Color32 color, const std::string& title,
						std::function<void(float, float, float, bool, bool)> closed);
PopupLayer* showLiveColorSelect(LevelEditorLayer* editor, int channel);   // call through EditorUI::showLiveColorSelectForMode
void closeLiveColorSelect(PopupLayer* overlay);
void showSelectFontLayer(LevelEditorLayer* editor);
void showSetColorIDPopup(int value, std::function<void(int)> closed);   // SetColorIDPopup 0x3a6350
std::string specialColorName(int channel);   // GJSpecialColorSelect::textForColorIdx
