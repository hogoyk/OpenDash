#pragma once

// GD 2.2091 Death Tracker data (the GJGameLevel half): per-level death buckets, start-pos runs, the session log and the
// death-marker cells, all kept as GD's comma strings in GJGameLevel::DeathData (Android 2.2091 build, named symbols).

#include <string>
#include <vector>

#include "axmol/math/Vec2.h"
#include "external/json.hpp"

class GJGameLevel;

namespace DeathTracker
{
	// GJGameLevel::scoreStringToVector (0x850e20): the ints of a "a,b,c" string (getline on ',' + atoi)
	void scoreStringToVector(const std::string& s, std::vector<int>& out);
	// GJGameLevel::dtBumpBucket (0x853b04): "pct,count" pairs sorted by pct; pct clamped 0..99
	void bumpBucket(std::string& s, int pct);
	// GJGameLevel::dtBumpRun (0x853e20): "from,to,count" triples; both clamped 0..99
	void bumpRun(std::string& s, int from, int to);
	// GJGameLevel::dtAppendOrder (0x832ba8): appends pct (0..100); compressed, a repeat of the last one becomes "pxN"
	void appendOrder(std::string& s, int pct, bool compress);
	// GJGameLevel::dtExpandOrder (0x813c90): "p" / "pxN" -> N copies of p
	void expandOrder(const std::string& s, std::vector<int>& out);

	// GJGameLevel::recordDeath (0x854224): a normal death -> bucket + the session order; from a start pos -> the run
	// triple + the session runs (start, death)
	void recordDeath(GJGameLevel* level, int startPct, int pct, bool fromStartPos);
	// GJGameLevel::getSessionBest (0x813e18): the highest death % of this session
	int getSessionBest(GJGameLevel* level);
	// GJGameLevel::rollSession (0x854580): a session older than `timeout` seconds is archived into the log
	void rollSession(GJGameLevel* level, int now, int timeout);
	// GJGameLevel::ensureSessionLog (0x83be00): the saved (compressed) log decompressed on first use
	void ensureSessionLog(GJGameLevel* level);
	// GJGameLevel::recordCompletion (0x80634c): k145 (completions) + 1
	void recordCompletion(GJGameLevel* level);
	// GJGameLevel::addPlaytime (0x80636c)
	void addPlaytime(GJGameLevel* level, int seconds);
	// GJGameLevel::clearDeathTrackerData (0x806398) / clearDeathMarkerData (0x8064a8)
	void clearTrackerData(GJGameLevel* level);
	void clearMarkerData(GJGameLevel* level);
	// GJGameLevel::dtSetCells (0x8542cc): the marker cells "x,y,count,pct,..." from the live vector
	void setCells(GJGameLevel* level, const std::vector<int>& cells);
	// GJGameLevel::dtParseGlobalBlob (0x8511b4): the server blob's part before '|' (';' read as ',') as ints; returns
	// whether the number after '|' is > 0 (no '|': true)
	bool parseGlobalBlob(const std::string& blob, std::vector<int>& out);
	// GJGameLevel::cellForPosition (0x8061e4): floor(pos / 10)
	void cellForPosition(const ax::Vec2& pos, int& x, int& y);
	// GJGameLevel::countDeathsNear (0x8062f0): (x, y) pairs within radius r (squared distance <= r*r)
	int countDeathsNear(const std::vector<int>& cells, int x, int y, int r);
	// GJGameLevel::accumulateDeathsInRadius (0x80620c): over the global 9-int records - sqrt(count) summed, max count
	void accumulateDeathsInRadius(const std::vector<int>& cells, int x, int y, int r, float& sum, int& maxCount);
	// GJGameLevel::clearDeathsNear (0x8140e0): drops the (x, y) pairs within radius r
	void clearDeathsNear(std::vector<int>& cells, int x, int y, int r);

	// OpenDash save glue: the GD keys (k133..k152) in a JSON object, and the GD-save (account Load) reader
	nlohmann::json toJson(const GJGameLevel* level);
	void fromJson(GJGameLevel* level, const nlohmann::json& j);
	bool isEmpty(const GJGameLevel* level);
}
