// The popups of GD 2.2091's EditorPauseLayer right column: see EditorPausePopups.cpp
#pragma once
#include <string>
class LevelEditorLayer;
class EditorUI;
namespace ax { class Node; }

void showAutoSaveSettings();                        // 0x1831b0 -> AutoSaveSettingsLayer 0x9ae60
void showDeathStats(LevelEditorLayer* editor);      // 0x183050 -> DeathStatsPopup 0x11e430
void showAudioAssets(LevelEditorLayer* editor);     // 0x183210 -> AudioAssetsPopup 0xbde40
void showEditorSounds(EditorUI* ui);                // 0x1831d0 -> EditorSoundsLayer 0x19ca70
void showAutoBackupOptions();                       // 0x9d260 -> AutoBackupOptionsPopup 0xcda10
std::string backupDirectory();                      // FUN_14009d3c0
ax::Node* createEditorTimeNode(LevelEditorLayer* editor);   // 0x66d6e0
