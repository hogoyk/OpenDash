#include "ColorAction.h"
#include "SpriteColor.h"
#include "BaseGameLayer.h"
#include "GameToolbox/conv.h"

ColorAction* ColorAction::create(float duration, SpriteColor* target, ax::Color32 from, ax::Color32 to, float afrom,
								 float ato, int copyColor, GDHSV* hsv)
{
	auto* action = new ColorAction();
	if (!action->ActionInterval::initWithDuration(duration))
	{
		delete action;
		return nullptr;
	}
	action->_channel = target;
	action->_fromColor = from;
	action->_toColor = to;
	action->_fromOpacity = afrom;
	action->_toOpacity = ato;
	action->_copyID = copyColor;
	action->_copyHSV = hsv;
	action->autorelease();
	return action;
}

// the copy runs to the source's colour as it is now, every step (gdrender CopyColorAction::update); a missing source
// keeps the trigger's own end colour
ax::Color32 ColorAction::copyTargetColor() const
{
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl || !bgl->_colorChannels.contains(_copyID))
		return _toColor;

	SpriteColor source = bgl->_colorChannels.at(_copyID);
	for (int hops = 0; source._copyingColorID != -1 && hops < 3; hops++)
	{
		if (!bgl->_colorChannels.contains(source._copyingColorID))
			break;
		source = bgl->_colorChannels[source._copyingColorID];
	}
	ax::Color32 col = source._color;
	if (_copyHSV)
		GameToolbox::applyHSV(*_copyHSV, &col);
	return col;
}

// ColorAction::step (2.2091 0x3633f0): each component is (int)((to - from) * t + from), the start colour at t 0 and the end
// colour once t reaches 1; the opacity (to - from) * t + from, the end one at 1
void ColorAction::update(float t)
{
	const ax::Color32 from = _fromColor;
	const ax::Color32 to = _copyID > -1 ? copyTargetColor() : _toColor;
	auto mix = [t](uint8_t a, uint8_t b) -> uint8_t {
		if (t >= 1.f) return b;
		if (t <= 0.f) return a;
		return static_cast<uint8_t>(static_cast<int>(static_cast<float>(b - a) * t + static_cast<float>(a)));
	};
	_channel->setColor(mix(from.r, to.r), mix(from.g, to.g), mix(from.b, to.b));
	if (_toOpacity >= 0.f)
		_channel->_opacity = t >= 1.f ? _toOpacity : (_toOpacity - _fromOpacity) * t + _fromOpacity;

	if (_elapsed < _duration) return;
	// the run is over: the channel takes the action's copy link and HSV (a plain colour drops an earlier link and its
	// HSV) and no longer has an action fading it
	_channel->_copyingColorID = _copyID > -1 ? _copyID : -1;
	_channel->_copyOpacity = false;   // (the trigger's own copy-opacity, key 60, is not read here)
	if (_copyID > -1 && _copyHSV && _channel->_applyHsv)
		_channel->_hsvModifier = *_copyHSV;
	else if (_copyID <= -1)
		_channel->_hsvModifier = GDHSV{};
	if (_channel->_colorAction == this)
		_channel->_colorAction = nullptr;
}

namespace
{
// ActionInterval's run state (_elapsed / _firstTick / _done) is protected: read through a derived type
struct ColorActionTiming : ax::ActionInterval
{
	static void copy(ax::ActionInterval* d, const ax::ActionInterval* s)
	{
		auto* dd = static_cast<ColorActionTiming*>(d);
		auto* ss = static_cast<const ColorActionTiming*>(s);
		dd->_elapsed = ss->_elapsed;
		dd->_firstTick = ss->_firstTick;
		dd->_done = ss->_done;
	}
};
}

ColorAction* ColorAction::cloneWithState(ax::Node* node) const
{
	auto* c = ColorAction::create(_duration, _channel, _fromColor, _toColor, _fromOpacity, _toOpacity, _copyID, _copyHSV);
	if (!c) return nullptr;
	c->startWithTarget(node);
	ColorActionTiming::copy(c, this);
	c->setTag(getTag());
	return c;
}
