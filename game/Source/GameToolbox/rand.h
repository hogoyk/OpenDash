#pragma once
#include <cstdint>
#include <random>
#include "axmol/base/Types.h"

namespace GameToolbox
{
	// the engine behind randomInt: seeded from the OS, or with 1 under the replay / capture harness
	std::mt19937& randomEngine();
	void reseedRandom(unsigned seed);
	// a uniformly distributed integer in [min, max]
	int randomInt(int min, int max);
	// GD's fast_rand state (GameToolbox::getfast_srand / fast_srand: a global qword in GD, 2.2081 0x6c2e90, seeded by
	// PlayLayer::resetLevel), kept in the running layer (BaseGameLayer::_rngState); with no layer the last value set here
	uint64_t getfast_srand();
	void fast_srand(uint64_t seed);
}
