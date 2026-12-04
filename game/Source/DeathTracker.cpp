#include "DeathTracker.h"
#include "GJGameLevel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include <fmt/format.h>

namespace DeathTracker
{
using DeathData = GJGameLevel::DeathData;

// GD's fmt writer loops: ints joined by ','
static std::string joinInts(const std::vector<int>& v)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++)
	{
		if (i) out += ',';
		out += std::to_string(v[i]);
	}
	return out;
}

void scoreStringToVector(const std::string& s, std::vector<int>& out)
{
	if (s.empty()) return;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, ','))
		out.push_back(std::atoi(item.c_str()));
}

void bumpBucket(std::string& s, int pct)
{
	pct = std::clamp(pct, 0, 99);
	std::vector<int> v;
	scoreStringToVector(s, v);
	const size_t n = v.size();
	size_t insertAt = n;
	for (size_t i = 0; i + 2 <= n; i += 2)
	{
		if (v[i] == pct)
		{
			v[i + 1]++;
			s = joinInts(v);
			return;
		}
		if (pct < v[i] && insertAt == n) insertAt = i;
	}
	v.insert(v.begin() + insertAt, pct);
	v.insert(v.begin() + insertAt + 1, 1);
	s = joinInts(v);
}

void bumpRun(std::string& s, int from, int to)
{
	from = std::clamp(from, 0, 99);
	to = std::clamp(to, 0, 99);
	std::vector<int> v;
	scoreStringToVector(s, v);
	for (size_t i = 0; i + 3 <= v.size(); i += 3)
		if (v[i] == from && v[i + 1] == to)
		{
			v[i + 2]++;
			s = joinInts(v);
			return;
		}
	v.push_back(from);
	v.push_back(to);
	v.push_back(1);
	s = joinInts(v);
}

void appendOrder(std::string& s, int pct, bool compress)
{
	pct = std::clamp(pct, 0, 100);
	if (compress && !s.empty())
	{
		const size_t comma = s.rfind(',');
		const size_t start = comma == std::string::npos ? 0 : comma + 1;
		if (std::atoi(s.c_str() + start) == pct)
		{
			int count = 2;
			const size_t x = s.find('x', start);
			if (x != std::string::npos) count = std::atoi(s.c_str() + x + 1) + 1;
			s.erase(start);
			s += fmt::format("{}x{}", pct, count);
			return;
		}
	}
	if (!s.empty()) s += ',';
	s += std::to_string(pct);
}

void expandOrder(const std::string& s, std::vector<int>& out)
{
	const size_t len = s.size();
	if (!len) return;
	size_t start = 0;
	while (true)
	{
		size_t end = s.find(',', start);
		if (end == std::string::npos) end = len;
		const char* seg = s.c_str() + start;
		const void* x = std::memchr(seg, 'x', end - start);
		const int pct = std::atoi(seg);
		const int count = x ? std::atoi(static_cast<const char*>(x) + 1) : 1;
		for (int i = 0; i < count; i++) out.push_back(pct);
		start = end + 1;
		if (len <= start) return;
	}
}

void recordDeath(GJGameLevel* level, int startPct, int pct, bool fromStartPos)
{
	DeathData& d = level->_deathData;
	d.version = 2;
	if (!fromStartPos)
	{
		bumpBucket(d.buckets, pct);
		appendOrder(d.sessionOrder, pct, true);
		d.dirty = true;
		return;
	}
	bumpRun(d.runs, startPct, pct);
	appendOrder(d.sessionRuns, startPct, false);
	appendOrder(d.sessionRuns, pct, false);
}

int getSessionBest(GJGameLevel* level)
{
	std::vector<int> v;
	expandOrder(level->_deathData.sessionOrder, v);
	int best = 0;
	for (int p : v) best = std::max(best, p);
	return best;
}

void rollSession(GJGameLevel* level, int now, int timeout)
{
	DeathData& d = level->_deathData;
	if (d.sessionLast < 1 || now - d.sessionLast <= timeout)
	{
		if (d.sessionStart != 0)
		{
			d.sessionLast = now;
			return;
		}
	}
	else if (!d.sessionOrder.empty() || !d.sessionRuns.empty())
	{
		ensureSessionLog(level);
		const int best = getSessionBest(level);
		std::string entry = fmt::format("{}:{}:{}:{}:{}", d.sessionStart, d.sessionOrder, d.sessionRuns, d.sessionPlaytime, best);
		d.sessionLog = d.sessionLog.empty() ? entry : entry + "|" + d.sessionLog;
		d.sessionLogDirty = true;
	}
	d.sessionOrder.clear();
	d.sessionRuns.clear();
	d.sessionPlaytime = 0;
	d.sessionStart = now;
	d.sessionLast = now;
}

void ensureSessionLog(GJGameLevel* level)
{
	DeathData& d = level->_deathData;
	if (!d.sessionLogZ.empty() && d.sessionLog.empty())
		d.sessionLog = GJGameLevel::decompressLvlStr(d.sessionLogZ);   // ZipUtils::decompressString
}

void recordCompletion(GJGameLevel* level)
{
	DeathData& d = level->_deathData;
	d.version = 2;
	d.dirty = true;
	d.k145++;
}

void addPlaytime(GJGameLevel* level, int seconds)
{
	if (seconds <= 0) return;
	DeathData& d = level->_deathData;
	d.version = 2;
	d.totalPlaytime += seconds;
	d.sessionPlaytime += seconds;
}

void clearTrackerData(GJGameLevel* level)
{
	DeathData& d = level->_deathData;
	d.buckets.clear();
	d.runs.clear();
	d.sessionOrder.clear();
	d.sessionRuns.clear();
	d.sessionLog.clear();
	d.sessionLogZ.clear();
	d.sessionLogDirty = false;
	d.sessionStart = d.sessionLast = d.sessionPlaytime = d.totalPlaytime = d.k145 = 0;
	d.dirty = false;
}

void clearMarkerData(GJGameLevel* level)
{
	level->_deathData.markerCells.clear();
	level->_deathData.dirty = false;
}

void setCells(GJGameLevel* level, const std::vector<int>& cells)
{
	std::vector<int> v(cells.begin(), cells.begin() + (cells.size() / 4) * 4);
	level->_deathData.markerCells = joinInts(v);
}

bool parseGlobalBlob(const std::string& blob, std::vector<int>& out)
{
	const size_t bar = blob.find('|');
	std::string head = bar == std::string::npos ? blob : blob.substr(0, bar);
	std::replace(head.begin(), head.end(), ';', ',');
	out.clear();
	if (!head.empty()) scoreStringToVector(head, out);
	if (bar == std::string::npos) return true;
	return std::atoi(blob.c_str() + bar + 1) > 0;
}

void cellForPosition(const ax::Vec2& pos, int& x, int& y)
{
	x = (int)std::floor(pos.x / 10.f);
	y = (int)std::floor(pos.y / 10.f);
}

int countDeathsNear(const std::vector<int>& cells, int x, int y, int r)
{
	int n = 0;
	for (size_t i = 0; i + 2 <= cells.size(); i += 2)
	{
		const int dx = cells[i] - x, dy = cells[i + 1] - y;
		if (dy * dy + dx * dx <= r * r) n++;
	}
	return n;
}

void accumulateDeathsInRadius(const std::vector<int>& cells, int x, int y, int r, float& sum, int& maxCount)
{
	for (size_t i = 0; i + 9 <= cells.size(); i += 9)
	{
		const int dx = cells[i] - x, dy = cells[i + 1] - y;
		if (dy * dy + dx * dx > r * r) continue;
		const int c = cells[i + 2];
		sum += std::sqrt((float)c);
		if (maxCount < c) maxCount = c;
	}
}

void clearDeathsNear(std::vector<int>& cells, int x, int y, int r)
{
	std::vector<int> kept;
	kept.reserve(cells.size());
	for (size_t i = 0; i + 2 <= cells.size(); i += 2)
	{
		const int dx = cells[i] - x, dy = cells[i + 1] - y;
		if (dy * dy + dx * dx <= r * r) continue;
		kept.push_back(cells[i]);
		kept.push_back(cells[i + 1]);
	}
	cells.swap(kept);
}

bool isEmpty(const GJGameLevel* level)
{
	const DeathData& d = level->_deathData;
	return d.version <= 0 && d.k151 == 1000 && d.globalBlob.empty();
}

// GJGameLevel::encodeWithCoder (0x8560d0): the death keys only once something was recorded (k133 > 0); the session log is
// kept decompressed here ("k146" holds GD's compressed copy only until it is first read)
nlohmann::json toJson(const GJGameLevel* level)
{
	const DeathData& d = level->_deathData;
	nlohmann::json j = nlohmann::json::object();
	if (d.version > 0)
	{
		j["k133"] = d.version;
		if (!d.buckets.empty()) j["k134"] = d.buckets;
		if (!d.runs.empty()) j["k135"] = d.runs;
		if (!d.sessionOrder.empty()) j["k136"] = d.sessionOrder;
		if (!d.sessionRuns.empty()) j["k137"] = d.sessionRuns;
		if (d.sessionStart > 0) j["k138"] = d.sessionStart;
		if (d.sessionLast > 0) j["k139"] = d.sessionLast;
		if (d.sessionPlaytime > 0) j["k142"] = d.sessionPlaytime;
		if (d.totalPlaytime > 0) j["k143"] = d.totalPlaytime;
		if (d.k145 > 0) j["k145"] = d.k145;
		if (!d.sessionLog.empty()) j["log"] = d.sessionLog;
		else if (!d.sessionLogZ.empty()) j["k146"] = d.sessionLogZ;
		if (!d.markerCells.empty()) j["k140"] = d.markerCells;
		if (d.dirty) j["k141"] = true;
	}
	if (d.k151 != 1000) j["k151"] = 1000 - d.k151;
	if (!d.globalBlob.empty())
	{
		j["gv"] = d.globalVersion;
		j["gc"] = d.globalCount;
		j["gb"] = d.globalBlob;   // (GD: k152 "v,c,<compressed>"; kept plain here)
	}
	return j;
}

// GJGameLevel::dataLoaded (0x83d08c): k133 gates the rest; a version below 2 drops the marker cells
void fromJson(GJGameLevel* level, const nlohmann::json& j)
{
	if (!j.is_object()) return;
	DeathData& d = level->_deathData;
	auto i = [&](const char* k) { return j.contains(k) && j[k].is_number() ? j[k].get<int>() : 0; };
	auto s = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string(); };
	d.version = i("k133");
	if (d.version > 0)
	{
		d.buckets = s("k134");
		d.runs = s("k135");
		d.sessionOrder = s("k136");
		d.sessionRuns = s("k137");
		d.sessionStart = i("k138");
		d.sessionLast = i("k139");
		d.sessionPlaytime = i("k142");
		d.totalPlaytime = i("k143");
		d.k145 = i("k145");
		d.sessionLog = s("log");
		d.sessionLogZ = s("k146");
		d.markerCells = s("k140");
		if (d.version < 2) d.markerCells.clear();
		d.dirty = j.contains("k141") && j["k141"].is_boolean() && j["k141"].get<bool>();
	}
	d.k151 = 1000 - i("k151");
	d.globalVersion = i("gv");
	d.globalCount = i("gc");
	d.globalBlob = s("gb");
}
}
