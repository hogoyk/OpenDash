#pragma once
#include "axmol/base/Types.h"
#include "enums.h"
#include "axmol/base/Vector.h"

namespace ax
{
	class Label;
	class Node;
	class Sprite;
}

namespace GameToolbox
{
	void popSceneWithTransition(float duration, PopTransition type = kPopTransitionFade);
	void limitLabelWidth(ax::Label* label, float width, float normalScale, float minScale = 0);
	ax::Label* createBMFont(const std::string& text, const std::string& font, int width, ax::TextHAlignment alignment);
	void alignItemsHorizontally(const ax::Vector<ax::Node*>& items, float gap, ax::Point position);
	int getHighestChildZ(ax::Node* node);

	// GameToolbox::createProgressBar (Android 2.2091 0x69cfac): a GJ_progressBar_001 black at opacity 125, scaled, holding a
	// fill (addProgressBarFill at z 1) for `percent`
	ax::Sprite* createProgressBar(float scale, int percent, ax::Color32 color);
	// GameToolbox::addProgressBarFill (0x69ce08): another GJ_progressBar_001 scaled 0.992 x 0.86 in `color`, anchored left
	// at ((w - 0.992w) / 2, barH / 2), its texture rect cut to min(w, percent / 100 * w); added to `bar` at `z`
	void addProgressBarFill(ax::Sprite* bar, int percent, ax::Color32 color, int z);
}