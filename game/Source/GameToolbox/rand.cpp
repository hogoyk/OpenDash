#include "../ODEnv.h"
#include "rand.h"
#include "../BaseGameLayer.h"
#include <random>

// fixed seed under the replay / capture harness (deterministic frames, like GDParticleSystem's gdLcgRand);
// GameToolbox::reseedRandom restarts it per level there
std::mt19937& GameToolbox::randomEngine()
{
	static std::mt19937 engine = [] {
		const bool harness = odGetenv("OPENDASH_REPLAY_QUEUE") || odGetenv("OPENDASH_REPLAY");
		return std::mt19937(harness ? 1u : std::random_device{}());
	}();
	return engine;
}

void GameToolbox::reseedRandom(unsigned seed)
{
	randomEngine().seed(seed);
}

int GameToolbox::randomInt(int min, int max)
{
	return std::uniform_int_distribution<int>(min, max)(randomEngine());
}

namespace
{
	uint64_t s_fastRandNoLayer = 0;
}

uint64_t GameToolbox::getfast_srand()
{
	if (BaseGameLayer* l = BaseGameLayer::getInstance()) return l->_rngState;
	return s_fastRandNoLayer;
}

void GameToolbox::fast_srand(uint64_t seed)
{
	s_fastRandNoLayer = seed;
	if (BaseGameLayer* l = BaseGameLayer::getInstance()) l->_rngState = static_cast<uint32_t>(seed);
}

static thread_local uint32_t s_crandState = 1;

int GameToolbox::crand()
{
	s_crandState = s_crandState * 214013u + 2531011u;
	return (int)((s_crandState >> 16) & 0x7fff);
}

void GameToolbox::csrand(unsigned seed)
{
	s_crandState = seed;
}
