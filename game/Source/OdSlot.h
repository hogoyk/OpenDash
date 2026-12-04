#pragma once
// OPENDASH_FRAMETL per-frame phase timers (axmol Director: one row per drawn frame, columns s0..s15). ODSLOT(k) times the
// rest of the scope into slot k; ODSLOT_LAP(k) closes the running lap into slot k and starts the next.
#include <chrono>
namespace ax { extern float g_axOdSlot[40]; extern bool g_axOdSlotOn; }
struct OdSlotScope
{
	int k;
	std::chrono::steady_clock::time_point t0;
	explicit OdSlotScope(int i) : k(ax::g_axOdSlotOn ? i : -1) { if (k >= 0) t0 = std::chrono::steady_clock::now(); }
	~OdSlotScope() { if (k >= 0) ax::g_axOdSlot[k] += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
};
struct OdSlotLap
{
	std::chrono::steady_clock::time_point t0 = ax::g_axOdSlotOn ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
	void lap(int k)
	{
		if (!ax::g_axOdSlotOn) return;
		const auto t = std::chrono::steady_clock::now();
		ax::g_axOdSlot[k] += std::chrono::duration<float, std::milli>(t - t0).count();
		t0 = t;
	}
};
#define ODSLOT_CAT2(a, b) a##b
#define ODSLOT_CAT(a, b) ODSLOT_CAT2(a, b)
#define ODSLOT(k) OdSlotScope ODSLOT_CAT(odSlot_, __LINE__)(k)
// (counters from pool threads: summed atomically, folded into the frame's slots by odSlotFold)
#include <atomic>
inline std::atomic<uint64_t> g_odSlotAcc[8];
inline void odSlotAdd(int k, uint64_t v) { if (ax::g_axOdSlotOn) g_odSlotAcc[k].fetch_add(v, std::memory_order_relaxed); }
inline void odSlotFold(int base, const float* scale)
{
	if (!ax::g_axOdSlotOn) return;
	for (int k = 0; k < 8; k++) ax::g_axOdSlot[base + k] += (float)g_odSlotAcc[k].exchange(0, std::memory_order_relaxed) * scale[k];
}
