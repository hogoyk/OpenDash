#pragma once
#include <algorithm>
#include <memory>
#include <string_view>
#include <vector>

#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "GameManager.h"

// FMODAudioEngine: music and effects go through two channel groups whose volumes are the music / SFX sliders
// (GameManager _bgVolume / _sfxVolume); a sound's own volume is relative to its group.
namespace GameToolbox
{
	// GD plays every song at volume 1.0 on the music group (PlayLayer::prepareMusic -> loadMusic(..., 1.0, ...), :93610; menu songs the
	// same), so the audible level is the music slider. This ONE constant is the tuning knob for all music (level + menus).
	inline constexpr float kMusicGain = 1.0f;

	// Ids of the effects started by playEffect, so FMODAudioEngine::stopAllEffects can stop them without
	// touching the song (axmol has no effect / music split).
	inline std::vector<int>& effectIds()
	{
		static std::vector<int> ids;
		return ids;
	}

	// (the sounds started by playEffect / playMusic with their own volume: a slider change re-applies the group volume to
	// the ones still playing - FMOD's channel-group volumes act on playing sounds at once)
	inline std::vector<std::pair<int, float>>& effectBases()
	{
		static std::vector<std::pair<int, float>> v;
		return v;
	}
	inline std::vector<std::pair<int, float>>& musicBases()
	{
		static std::vector<std::pair<int, float>> v;
		return v;
	}
	inline void trackSound(std::vector<std::pair<int, float>>& v, int id, float base)
	{
		if (v.size() >= 64)   // drop finished ones
			std::erase_if(v, [](const std::pair<int, float>& e) { return ax::AudioEngine::getState(e.first) == ax::AudioEngine::AudioState::ERROR; });
		v.push_back({id, base});
	}
	inline void applyGroupVolume(std::vector<std::pair<int, float>>& v, float group)
	{
		std::erase_if(v, [](const std::pair<int, float>& e) { return ax::AudioEngine::getState(e.first) == ax::AudioEngine::AudioState::ERROR; });
		for (const auto& [id, base] : v) ax::AudioEngine::setVolume(id, base * group);
	}

	// FMODAudioEngine::playEffect(path, speed, p, volume): `speed` is FMOD's frequency multiplier (OpenAL's pitch)
	inline int playEffect(std::string_view file, float volume = 1.f, float speed = 1.f)
	{
		const int id = ax::AudioEngine::play2d(file, false, volume * GameManager::getInstance()->_sfxVolume);
		if (id != ax::AudioEngine::INVALID_AUDIO_ID && speed != 1.f)
			ax::AudioEngine::setPitch(id, speed);
		if (id != ax::AudioEngine::INVALID_AUDIO_ID)
		{
			auto& ids = effectIds();
			if (ids.size() >= 64)   // drop finished ones
				std::erase_if(ids, [](int i) { return ax::AudioEngine::getState(i) == ax::AudioEngine::AudioState::ERROR; });
			ids.push_back(id);
			trackSound(effectBases(), id, volume);
		}
		return id;
	}

	// FMODAudioEngine::stopAllEffects
	inline void stopAllEffects()
	{
		for (int id : effectIds()) ax::AudioEngine::stop(id);
		effectIds().clear();
	}

	// Music at the slider value: `volume` is ignored (music is always kMusicGain x the slider). `time` = start offset
	// in seconds, applied at creation (setCurrentTime fails until the async load finishes).
	inline int playMusic(std::string_view file, bool loop, float volume = kMusicGain, float time = 0.f)
	{
		(void)volume;
		ax::AudioPlayerSettings settings;
		settings.loop = loop;
		settings.volume = kMusicGain * GameManager::getInstance()->_bgVolume;
		settings.time = time;
		const int id = ax::AudioEngine::play2d(file, settings);
		if (id != ax::AudioEngine::INVALID_AUDIO_ID) trackSound(musicBases(), id, kMusicGain);
		return id;
	}

	// FMODAudioEngine::setBackgroundMusicVolume / setEffectsVolume (the options sliders): the playing menu music and
	// effects follow at once (a level's song has its own gain chain - PlayLayer::setMusicVolume)
	inline void applyMenuMusicVolume() { applyGroupVolume(musicBases(), GameManager::getInstance()->_bgVolume); }
	inline void applyEffectsVolume() { applyGroupVolume(effectBases(), GameManager::getInstance()->_sfxVolume); }

	// FMODAudioEngine::fadeMusic (0x655e0): linear ramp from -> to over duration, on the menu music
	inline void fadeMusic(float duration, float from, float to)
	{
		static int target;   // one fade at a time
		auto scheduler = ax::Director::getInstance()->getScheduler();
		scheduler->unschedule("od_fadeMusic", &target);
		auto apply = [](float v) {
			auto gm = GameManager::getInstance();
			if (gm->_menuMusicID != -1)
				ax::AudioEngine::setVolume(gm->_menuMusicID, v * kMusicGain * gm->_bgVolume);
		};
		apply(from);
		if (duration <= 0.f)
		{
			apply(to);
			return;
		}
		auto elapsed = std::make_shared<float>(0.f);
		scheduler->schedule(
			[=](float dt) {
				*elapsed += dt;
				const float t = std::min(*elapsed / duration, 1.f);
				apply(from + (to - from) * t);
				if (t >= 1.f)
					ax::Director::getInstance()->getScheduler()->unschedule("od_fadeMusic", &target);
			},
			&target, 0.f, false, "od_fadeMusic");
	}
}
