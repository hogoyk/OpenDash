#pragma once

#include <string>
#include <string_view>

class GJGameLevel;

namespace LevelTools {
	bool verifyLevelIntegrity(std::string_view levelData, int id);
	
	std::string getAudioFilename(int lid);
	std::string getAudioTitle(int lid);
	int getArtistForAudio(int lid);
	std::string getNameForArtist(int artistId);
	std::string getFbURLForArtist(int artistId);
	std::string getNgURLForArtist(int artistId);
	std::string getYtURLForArtist(int artistId);
	std::string getURLForAudio(int lid);

	// LevelTools::getLevel (gd-ida-decomp.cpp:120696): a new main / tower level object (caller owns it)
	GJGameLevel* getLevel(int levelID, bool dontGetLevelString);
}
