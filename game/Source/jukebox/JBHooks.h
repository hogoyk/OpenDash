#pragma once

// Where Jukebox hooks GD (jukebox/hooks/*.cpp, main.cpp), as calls OpenDash's classes make.

#include <optional>
#include <string>

namespace ax
{
class Node;
}
class GJGameLevel;

namespace jukebox
{

// hooks/level_tools.cpp: MenuLayer::init and LevelSelectLayer::init build with the original track titles
extern bool g_disableTitleOverride;
struct TitleOverrideGuard
{
	TitleOverrideGuard() { g_disableTitleOverride = true; }
	~TitleOverrideGuard() { g_disableTitleOverride = false; }
};

// main.cpp $on_mod(Loaded): IndexManager::init, NongManager::init (once)
void initMod();

// hooks/menu_layer.cpp: the "couldn't load nong_data.json" alert when the saved value "failed-load" is set
void onMenuLayerInit(ax::Node* menuLayer);

// hooks/custom_song_widget.cpp JBLevelInfoLayer::init: the one-time "click on the disc icon" tutorial
void onLevelInfoLayerInit(ax::Node* levelInfoLayer);

// hooks/level_cell.cpp JBLevelCell::getNongSongName: the active NONG's name for the level's song (nullopt: no Jukebox
// data for it)
std::optional<std::string> nongSongNameForLevel(const GJGameLevel* level);

// hooks/fmod_audio_engine.cpp queueStartMusic / setMusicTimeMS: the start offset (ms) to add to the level music when the
// path being played is an active NONG (set by the last song path lookup)
int startOffsetMsForSong(const std::string& path);

}  // namespace jukebox
