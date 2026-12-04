#pragma once

// GD 2.2091 DeathHistogram (Android decomp dh_full.c): draws the death tracker's distribution / survival histogram, the
// attempt line and the progression bars, in a horizontal scroll layer (+0x148) with a fixed axis node (+0x158, z 2).

#include <string>
#include <vector>

#include "ScrollableContentLayer.h"
#include "axmol/scene/Node.h"
#include "axmol/math/Color.h"
#include "axmol/math/Rect.h"
#include "axmol/math/Vec2.h"

namespace ax
{
	class DrawNode;
}

class DeathHistogram : public ax::Node
{
  public:
	static DeathHistogram* create(const ax::Size& size);   // DeathHistogram::create (0xc989c0)

	// OpenDash passes world points (GD passed CCTouch*)
	void handleTouchBegan(const ax::Vec2& p);   // DeathHistogram::handleTouchBegan (0xc9931c)
	void handleTouchMoved(const ax::Vec2& p);   // DeathHistogram::handleTouchMoved (0xc9940c)
	void handleTouchEnded(const ax::Vec2& p);   // DeathHistogram::handleTouchEnded (0xc9941c)

	void persistScroll(const std::string& key);   // DeathHistogram::persistScroll (0xc992f8)
	bool restoreScroll(const std::string& key);   // DeathHistogram::restoreScroll (0xc99308)

	// The Death Tracker's progression view: bests / session start times / session numbers, one bar per session
	void setProgression(const std::vector<int>& bests, const std::vector<int>& starts, const std::vector<int>& numbers);   // 0xc9942c
	// The survival curve: surv[p] = percent of runs that reached p (0..100). columns10 selects the 11-column layout
	// (GD param_3 = !_globalStack); best is the percent marked with the "You" line
	void setSurvival(const std::vector<int>& surv, bool columns10, bool resetScroll, int best);   // 0xc99c9c
	// The death distribution (counts[p] per percent) or, with isRate, the rate axis (0..100)
	void setData(const std::vector<int>& counts, int best, bool isRate, bool resetScroll, bool newBest);   // 0xc9aa04
	// The attempt line: deaths / maxes per attempt, drawn in color; the attempts above prevBest use bestColor
	void setAttemptLine(const std::vector<int>& deaths, const std::vector<int>& maxes, ax::Color32 color, int prevBest,
	                    ax::Color32 bestColor, bool resetScroll);   // 0xc9b30c

  private:
	bool init(const ax::Size& size);   // DeathHistogram::init (0xc9883c)
	// The axis of the bar charts: the axis labels, the two arrows (their hit rects), the grid (DeathHistogram::rebuildAxis
	// (0xc98ac4); GD's argument order is (axisText, maxValue, bottom, height, title))
	void rebuildAxis(const std::string& axisText, int maxValue, float bottom, float height, const std::string& title);

	ax::DrawNode* _grid = nullptr;                // +0x150
	ax::Node* _axis = nullptr;                    // +0x158
	ScrollableContentLayer* _scroll = nullptr;    // +0x148 (horizontal; its content node is ScrollableContentLayer::_content, +0x1a0)
	int _best = 0;                                // +0x160 (setData's best)
	ax::Rect _hitLeft;                            // +0x164 (left arrow)
	ax::Rect _hitRight;                           // +0x174 (right arrow)
};
