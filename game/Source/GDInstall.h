#pragma once

#include <string>

// Where the player's own Geometry Dash is installed (the folder holding GeometryDash.exe and Resources).
// Paths are UTF-8. The desktop part is plain C++ and OS calls: it does not need the engine.
namespace GDInstall
{
// true when `folder` holds GeometryDash.exe and Resources/icons
bool isInstall(const std::string& folder);
// `folder`, or its parent when the player picked the Resources folder; empty when neither is an install
std::string normalize(const std::string& folder);
// the install found through Steam's libraries (OPENDASH_GD_DIR first), empty when there is none
std::string find();
// a native "choose folder" dialog; blocks until it closes. Empty: cancelled, or no dialog on this system
std::string pickFolder();
// Linux: real GD's save folder in Steam's Proton prefix (its downloaded songs and effects), with a trailing slash; empty
// when there is none (and on the other platforms)
std::string protonSaveFolder();
// Linux: the folder of a GeometryDash.exe running under Wine / Proton, empty when none runs (and on the other platforms)
std::string runningFolder();

#ifdef __ANDROID__
// Android has no install folder: the files are the installed app's assets, or those of an APK the player picks.
// true when Geometry Dash is installed; its assets are then found by the engine's file lookups, after OpenDash's own
bool attachInstalledApp();
// the folder a picked APK's assets were copied to, empty when there is none
std::string copiedAssets();
enum class Copy { Idle, Working, Done, Failed };
// opens the system file picker; the chosen APK's assets are copied in the background
void pickApk();
Copy copyState();
// files copied so far
int copiedFiles();
#endif
}
