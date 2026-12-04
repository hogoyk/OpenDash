#pragma once
// A GPU pose (Sprite::_odAff / _odDelta, drawn by gd_offset_vs) changed this frame: GDRangeNode rebuilds its runs'
// owner tables only then.
#include <atomic>
#include <cstdint>
namespace odpose
{
struct alignas(64) Flag { std::atomic<bool> v{true}; };
inline Flag g_flag;
inline std::atomic<bool>& g_changed = g_flag.v;
inline void touch()
{
	if (!g_changed.load(std::memory_order_relaxed)) g_changed.store(true, std::memory_order_relaxed);
}
}  // namespace odpose

// Something a sleeping object's record depends on changed: PlayLayer::updateVisibility's no-change fast path holds only
// while nothing did since its last full walk. (site: the kind of change that set it first, for the perf log)
namespace odwake
{
struct alignas(64) Flag { std::atomic<bool> v{true}; };
inline Flag g_flag;
inline std::atomic<bool>& g_changed = g_flag.v;
inline uint64_t g_firstSite[32] = {};
// (the object the visibility walk is processing on this thread: its own wakes don't count, it is re-run anyway)
inline thread_local const void* t_self = nullptr;
// (inside a pose scope - transforms, area effects - a wake changes only an object's position / rotation / scale: HOT_POSEONLY)
inline thread_local bool t_pose = false;
struct PoseScope
{
	bool prev;
	PoseScope() : prev(t_pose) { t_pose = true; }
	~PoseScope() { t_pose = prev; }
	PoseScope(const PoseScope&) = delete;
	PoseScope& operator=(const PoseScope&) = delete;
};
inline void touch(int site = 0)
{
	if (!g_changed.load(std::memory_order_relaxed))
	{
		g_changed.store(true, std::memory_order_relaxed);
		g_firstSite[site & 31]++;
	}
}
// One object's record was woken (HOT_DIRTY / HOT_MOVED): kept in a short list instead of the flag, so the next no-tick frame's fast walk
// runs the woken candidates too, in candidate order; past kObjMax objects it is the flag. (written from any thread: one slot per wake)
inline constexpr uint32_t kObjMax = 32;
inline std::atomic<uint32_t> g_objN{0};
inline uint32_t g_obj[kObjMax];
inline void touchObj(uint32_t hot, int site)
{
	if (g_changed.load(std::memory_order_relaxed)) return;   // (a full walk anyway)
	const uint32_t k = g_objN.fetch_add(1, std::memory_order_relaxed);
	if (k < kObjMax) g_obj[k] = hot;
	else touch(site);
}
}  // namespace odwake
