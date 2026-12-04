// GD 2.2091's LevelSettingsLayer (init 0x457b10) and submenus: SelectSettingLayer 0x45c400, SelectArtLayer 0x45b500, SongSelectNode 0x167d80,
// LevelOptionsLayer 0x45d1a0 / 2 0x45db80. The settings object is the level's or a start position's gdobj::GDLevelSettings (GD's offsets).
#pragma once
#include <functional>
#include <string>

#include "axmol/2d/Sprite.h"

namespace gdobj { struct GDLevelSettings; }
namespace ax { class Label; class Node; }
class LevelEditorLayer;
class EditorUI;

// EditorUI::onSettings 0x1ac4f0
void showLevelSettings(LevelEditorLayer* editor);
// the same layer on a start position's settings (Edit Object of id 31)
void showStartPosSettings(LevelEditorLayer* editor, gdobj::GDLevelSettings* settings);
std::string selectSettingFrame(int type, int item);   // SelectSettingLayer::frameForItem 0x45cb30
// SelectSettingLayer / SelectArtLayer for the triggers that pick one: `closed` gets the selected item (frame order, not the speed value)
void showSelectSetting(int type, int value, std::function<void(int)> closed);
void showSelectArt(int type, int value, std::function<void(int)> closed);
void showStartPosLayer(class EditorUI* ui, std::shared_ptr<gdobj::GDLevelSettings> settings);   // EditorUI::editObject, id 31

// ColorChannelSprite (0x362e40): GJ_colorBtn with the copy / opacity / blending labels
class ColorChannelSprite : public ax::Sprite
{
public:
	ax::Label* _copy = nullptr;       // +0x258
	ax::Label* _opacity = nullptr;    // +0x260
	ax::Label* _blending = nullptr;   // +0x268
};
ColorChannelSprite* createColorChannelSprite();
// LevelSettingsLayer::updateColorSprite 0x45acd0
void updateColorChannelSprite(ColorChannelSprite* sprite, gdobj::GDLevelSettings& settings, int channel);
