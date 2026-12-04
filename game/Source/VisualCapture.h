#pragma once
// OpenDash side of tools/visual_compare.py (OPENDASH_CAPTURE_DIR on top of OPENDASH_REPLAY_QUEUE): per tick of <dir>/<id>/ticks.txt writes
// <tick>.json (the GD mod's schema) and <tick>.bmp (PrintWindow). Frames are exactly 1/OPENDASH_CAPTURE_FPS s; scheduler frozen while grabbing, OpenAL muted.
#include <cstdint>
#include <string>

class PlayLayer;
class PlayerObject;

class VisualCapture
{
  public:
	static bool enabled();
	static void muteIfRequested();                       // OPENDASH_CAPTURE_DIR set
	static void beginLevel(PlayLayer* pl, int levelID);
	// Start of PlayLayer::update: true while a grab is in progress (the frame must not advance).
	static bool busy(PlayLayer* pl);
	// End of a virtual frame (after its 4 ticks): dumps + starts a grab at a requested tick.
	static void afterFrame(PlayLayer* pl);
	static void endLevel(PlayLayer* pl, const char* verdict);
	// a replayed attempt > 1 starts (PlayLayer::resetLevel of the retry): captures + activity log begin again
	static void restartLevel(PlayLayer* pl);
	// Director fast-forward stop: the frame just stepped is a capture frame (or the level ended).
	static bool holdFrame();
	static void grabWindowTo(const std::string& bmp);    // tools/scene_compare.py: the window now (from a worker thread)
	static std::string circleWaveJson(void* node);   // CircleWave* or nullptr -> "null"
	// Activity log (OPENDASH_ACTIVITY=<every n ticks>, needs OPENDASH_CAPTURE_DIR): <dir>/<id>/activity.txt, in the format of
	// tools/gdcapture's job "activity" (tools/activity_compare.py diffs the two).
	static void activitySample(PlayLayer* pl);
	static void activityTrigger(class GameObject* o);
	static void activityEnd(int tick, const char* verdict);
	// debug sampling profiler (OPENDASH_PROFILE=<file>, SamplingProfiler.h): start once from the main thread; dump writes
	// the hottest functions
	static void profilerStart();
	static void profilerFrame(uint64_t frame);   // (Linux: tags the samples, tools/linux_prof.py --frames)
	static void profilerDump(const std::string& tag);
	static void profilerPause(bool p);

  private:
	static std::string playerJson(PlayerObject* p);
	static void dumpState(PlayLayer* pl, int tick, const std::string& file);
};
