#pragma once
#include "../ODEnv.h"

// Debug probe: OPENDASH_DBG_SCENETIME=<file> logs timestamped markers around level enter / exit and every slow frame
// (> 25 ms, with the running scene's class) - to find what makes entering / leaving a level hitch.
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <typeinfo>

#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "fmt/format.h"

double odProcessPrivateMB();   // (AppDelegate.cpp) the process's private memory in MB, -1 where unknown

namespace scenetime
{
	inline const char* path()
	{
		static const char* p = odGetenv("OPENDASH_DBG_SCENETIME");
		return p;
	}
	inline double nowMs()
	{
		static const auto t0 = std::chrono::steady_clock::now();
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	}
	inline void mark(const std::string& what)
	{
		if (!path()) return;
		static std::ofstream f(path(), std::ios::trunc);
		f << fmt::format("{:10.2f} ms  {}\n", nowMs(), what);
		f.flush();
	}
	// once: a per-frame hook that logs frames slower than 25 ms
	inline void installFrameHook()
	{
		if (!path()) return;
		static bool done = false;
		if (done) return;
		done = true;
		static double last = -1.0;
		auto dir = ax::Director::getInstance();
		dir->getScheduler()->schedule([](float) {
			const double t = nowMs();
			if (last >= 0.0 && t - last > 25.0)
			{
				ax::Node* sc = ax::Director::getInstance()->getRunningScene();
				std::string name = sc ? typeid(*sc).name() : "-";
				if (sc && !sc->getChildren().empty()) name += std::string(" / ") + typeid(*sc->getChildren().front()).name();
				mark(fmt::format("SLOW FRAME {:.1f} ms  ({})", t - last, name));
			}
			// OPENDASH_DBG_SCENETIME_WIN=<ms>: also a frame-time summary per window (fps drops too small to be SLOW frames)
			static const double win = odGetenv("OPENDASH_DBG_SCENETIME_WIN") ? std::atof(odGetenv("OPENDASH_DBG_SCENETIME_WIN")) : 0.0;
			static double winStart = -1.0, winMax = 0.0;
			static int winFrames = 0;
			if (win > 0.0 && last >= 0.0)
			{
				if (winStart < 0.0) winStart = last;
				winFrames++;
				winMax = std::max(winMax, t - last);
				if (t - winStart >= win)
				{
					mark(fmt::format("frames {:4d}  avg {:6.2f} ms  max {:6.2f} ms", winFrames, (t - winStart) / winFrames, winMax));
					winStart = t;
					winFrames = 0;
					winMax = 0.0;
				}
			}
			last = t;
		}, dir, 0.f, false, "opendash_scenetime_frames");
	}
	struct Scope
	{
		std::string what;
		double t;
		explicit Scope(std::string w) : what(std::move(w)), t(path() ? nowMs() : 0.0) { if (path()) mark(what + " {"); }
		~Scope() { if (path()) mark(fmt::format("}} {} took {:.2f} ms", what, nowMs() - t)); }
	};
}
