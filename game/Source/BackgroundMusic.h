#pragma once

#include <string>

#include "axmol/audio/AudioEngine.h"
#include "GameManager.h"
#include "GameToolbox/audio.h"

// FMODAudioEngine's background music channel as the song previews use it (isMusicPlaying, isMusicPlaying(path),
// stopAllMusic, playMusic): the one track GameManager follows as its menu music.
namespace bgmusic
{
	// isMusicPlaying(0): something plays on the music channel
	inline bool isPlaying()
	{
		auto gm = GameManager::getInstance();
		if (gm->_menuMusicID == -1)
			return false;
		const auto st = ax::AudioEngine::getState(gm->_menuMusicID);
		return st == ax::AudioEngine::AudioState::INITIALIZING || st == ax::AudioEngine::AudioState::PLAYING;
	}

	// isMusicPlaying(path): that file plays on the music channel
	inline bool isPlaying(const std::string& path) { return isPlaying() && GameManager::getInstance()->_menuMusicFile == path; }

	inline void stop()
	{
		auto gm = GameManager::getInstance();
		if (gm->_menuMusicID != -1)
			ax::AudioEngine::stop(gm->_menuMusicID);
		gm->_menuMusicID = -1;
		gm->_menuMusicFile.clear();
	}

	// playMusic(path, loop, fade 0, channel 0)
	inline void play(const std::string& path, bool loop)
	{
		stop();
		auto gm = GameManager::getInstance();
		gm->_menuMusicFile = path;
		gm->_menuMusicID = GameToolbox::playMusic(path, loop);
	}
}
