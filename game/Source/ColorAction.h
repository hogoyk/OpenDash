#pragma once

#include "axmol/2d/ActionInterval.h"
#include "axmol/base/Types.h"
#include "GDHSV.h"

class SpriteColor;

// GD ColorAction (2.2091): a colour trigger's fade of one channel, m_fromColor -> m_toColor and m_fromOpacity ->
// m_toOpacity over the duration; with a copy id the end colour is the copied channel's live one. Stepped as an action of
// the layer's effect action manager (BaseGameLayer::runEffectAction).
class ColorAction : public ax::ActionInterval
{
  public:
	// a negative toOpacity leaves the channel's opacity alone
	static ColorAction* create(float duration, SpriteColor* target, ax::Color32 from, ax::Color32 to, float afrom = -1,
							   float ato = -1, int copyColor = -1, GDHSV* hsv = nullptr);

	void update(float t) override;
	// practice checkpoints (GD EffectManagerState CAState): a copy at the same point of its run, started on `node`
	ColorAction* cloneWithState(ax::Node* node) const;
	SpriteColor* channel() const { return _channel; }

  private:
	SpriteColor* _channel = nullptr;
	ax::Color32 _fromColor, _toColor;
	float _fromOpacity = -1.f, _toOpacity = -1.f;
	int _copyID = -1;                // m_copyID (+0x78)
	GDHSV* _copyHSV = nullptr;       // the trigger's HSV, applied to the copied colour
	// the copied channel's colour through its copy chain, with this action's HSV
	ax::Color32 copyTargetColor() const;
};
