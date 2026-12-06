// LocalLevelManager's .gdlvl export (2.2091 0x46e780): one level through a save dialog (0x74d10), several into a
// folder (0x75450). The dialogs are GameToolbox/filepicker's.
#pragma once
#include <functional>
#include <string>
#include <vector>

class GJGameLevel;

// done(the count written): 0 on failure, -1 if the dialog was cancelled, -2 if the system has no dialog (an alert
// already says so). Each level is encoded before the dialog opens.
void exportLevels(const std::vector<GJGameLevel*>& levels, std::function<void(int)> done);
// FUN_14046e340: the level's name as a safe file name, + ".gdlvl"
std::string safeLevelFileName(const std::string& name);
// the alert for Status::Unavailable / -2 (Linux without zenity or kdialog)
void showNoFileDialog();
