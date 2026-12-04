#pragma once
// OpenDash input-latency probe (OPENDASH_LATLOG=<file>, tools/latency_test.py): one shared event list, written by dump(), in
// steady_clock seconds. Records: F frame start, W wait done, P present, D on screen, I press injected, C key, A physics step.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace ax::latprobe
{
inline double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline const char* path()
{
    static const char* p = std::getenv("OPENDASH_LATLOG");
    return p;
}
inline bool on()
{
    static const bool b = path() != nullptr;
    return b;
}
struct Event
{
    char kind;
    uint64_t a;
    double t, v;
};
inline std::mutex& mutex()
{
    static std::mutex m;
    return m;
}
inline std::vector<Event>& events()
{
    static std::vector<Event> v;
    return v;
}
inline std::atomic<uint64_t> g_frame{0};   // the Director frame being built (drawScene count)

inline void record(char kind, uint64_t a, double t, double v = 0.0)
{
    if (!on())
        return;
    std::lock_guard<std::mutex> lk(mutex());
    events().push_back({kind, a, t, v});
}
inline void note(const char* text)   // a free-form "# ..." line (configuration)
{
    if (!on())
        return;
    if (FILE* f = std::fopen(path(), "a"))
    {
        std::fprintf(f, "# %s\n", text);
        std::fclose(f);
    }
}
inline void dump()
{
    if (!on())
        return;
    std::lock_guard<std::mutex> lk(mutex());
    if (FILE* f = std::fopen(path(), "a"))
    {
        for (const auto& e : events())
            std::fprintf(f, "%c %llu %.7f %.7f\n", e.kind, (unsigned long long)e.a, e.t, e.v);
        std::fclose(f);
    }
    events().clear();
}
}  // namespace ax::latprobe
