#pragma once

#include "Types.h"
#include "GDHSV.h"

namespace ax { class Action; }

class SpriteColor
{
  public:
	ax::Color32 _color;
	// the channel's colour without pulses: colour triggers keep it with _color (pulses are BaseGameLayer's envelopes now)
	ax::Color32 _nonPulsedColor;
	float _opacity = 255.f;
	bool _blending = false;
	int _copyingColorID = -1;
	// colour-string key 4 (1 = player colour 1, 2 = player colour 2): the channel TAKES the player's
	// colour once at setup (ColorAction::updateCustomColor :473080) - not a live copy link
	int _playerColor = 0;
	bool _applyHsv = false;
	GDHSV _hsvModifier;

	// Exclusivity handle: the single live color action animating this channel.
	// A new color trigger stops the prior one before starting, so two actions never fight.
	ax::Action* _colorAction = nullptr;

	// GD ColorActionSprite +271: the colour objects draw with this frame = base (or the copy source's
	// active colour + HSV) with every running pulse applied (BaseGameLayer::processColors).
	ax::Color32 _active = ax::Color32::white;
	bool _activeValid = false;
	bool _inheritDone = false;   // GD ColorAction +120 (processInheritedColors' visited flag)
	// colour-string key 17 (ColorAction +121, setupFromMap :480457): a copying channel's opacity is its
	// own times the source's (calculateInheritedColor :474600) - else its own
	bool _copyOpacity = false;
	float _activeOpacity = 255.f;   // ColorActionSprite +264 for this frame (0-255)
	ax::Color32 _inheritedColor;    // after processInheritedColors, before the copy-colour pulses (capture dump)
	// Copy-colour trigger WITH a duration (GD ColorAction +0x78 copy id, +0x48 from, +0x50 duration, +0x44 elapsed): linked when the trigger
	// FIRES; calculateInheritedColor (2.2081 0x25b840) fades from `from` toward the LIVE source, HSV applied AFTER the lerp.
	ax::Color32 _copyFadeFrom;
	float _copyFadeDur = 0.f, _copyFadeElapsed = 0.f;
	float shownOpacity() const { return _activeValid ? _activeOpacity : _opacity; }
	// what draws this frame (activeColorForIndex): the active colour once processColors ran, else the base
	ax::Color32 shown() const { return _activeValid ? _active : _color; }
	// object sleeping: bumped once a frame when what objects read from the channel changed (PlayLayer::scanSleepInputs)
	uint32_t _odVer = 1;
	ax::Color32 _odShown, _odColor;
	float _odOpacity = -1.f, _odBaseOpacity = -1.f;
	bool _odBlending = false;
	// (perf) processColors' copy HSV: the last input / modifier and result - most copying channels' sources hold still
	ax::Color32 _odHsvIn, _odHsvOut;
	GDHSV _odHsvFor;
	bool _odHsvMemo = false;

	// a colour trigger's write: the channel's RGB and the base kept with it
	void setColor(uint8_t r, uint8_t g, uint8_t b)
	{
		_color.r = r; _color.g = g; _color.b = b;
		_nonPulsedColor.r = r; _nonPulsedColor.g = g; _nonPulsedColor.b = b;
	}

	SpriteColor(ax::Color32 color, float opacity, bool blending)
		: _color(color), _nonPulsedColor(color), _opacity(opacity), _blending(blending) {}
	SpriteColor() = default;
};