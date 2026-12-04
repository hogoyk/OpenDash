#pragma once
// The level page's popups, from the 2.2091 binary: SetTextPopup (init 0x3a71f0), SetFolderPopup (0x3a67b0),
// CreatorSettingsPopup (0x448490) and LevelStatsInfoPopup (0x426920).
#include <functional>
#include <string>

class GJGameLevel;
class GDTextInput;

// SetTextPopup::create 0x3a6f70. resetCorner = GJ_resetBtn at the corner, resetLong = GJ_longBtn07 beside the field, lines > 1 =
// chat font text box, emotes > 0 = emote button. closed hears the text unless cancelled.
void showSetTextPopup(const std::string& value, const std::string& placeholder, int limit, const std::string& title,
	const std::string& button, bool resetCorner, float yOffset, bool resetLong, int lines, int emotes,
	std::function<void(GDTextInput*)> configure, std::function<void(const std::string&)> closed);

// SetFolderPopup::create 0x3a6670: SetIDPopup 0..999 with the folder's name above it and the Set Folder Name button
void showSetFolderPopup(int folder, bool created, const std::string& title, std::function<void(int)> closed);

// EditLevelLayer's config button 0x17b600: descriptionChanged is the delegate call 0x17b640 (the text, decoded)
void showCreatorSettings(GJGameLevel* level, std::function<void(const std::string&)> descriptionChanged);

// LevelStatsInfoPopup::create 0x4267b0
void showLevelStats(GJGameLevel* level);

// GameToolbox::msToTimeString 0x74770
std::string msToTimeString(int ms, bool alwaysMinutes);
