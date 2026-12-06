#pragma once

// File pick (PickMode::OpenFile) for Jukebox's "select a song file": Windows Open dialog; web <input type=file> copied into the
// in-memory file system; elsewhere filepicker's dialogs (zenity / kdialog, Android's document picker: a copy). Callback on the main thread: (error, path), neither = nothing chosen.

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace jukebox
{

void pickFile(const std::string& description, const std::vector<std::string>& patterns,
			  std::function<void(std::optional<std::string> error, std::optional<std::string> path)> done);

// NongAddPopup::isPathValidSong: whether OpenDash's audio engine opens the file (FMOD's createSound OPENONLY in GD)
bool isPathValidSong(const std::string& path);

}  // namespace jukebox
