#pragma once
// std::thread, except on the web, where the work runs inline in the constructor: with wasm threads, a thread started
// and joined from the main thread deadlocks (axmol's JobSystem holds every idle pool worker).
#include <thread>
#include <utility>

#if defined(__EMSCRIPTEN__)
struct OdThread
{
	OdThread() = default;
	template <class F>
	explicit OdThread(F&& f) { std::forward<F>(f)(); }
	bool joinable() const { return false; }
	void join() {}
};
#else
using OdThread = std::thread;
#endif
