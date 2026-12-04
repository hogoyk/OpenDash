#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "axmol/scene/Node.h"

namespace ax
{
	class Label;
	class Sprite;
}

class TextArea;

// GD TextAreaDelegate: TextArea::fadeInCharacters ends with a CCCallFunc (2.2091 0x8a830) that sets m_allShown and
// calls m_delegate->fadeInTextFinished(this)
class TextAreaDelegate
{
public:
	virtual ~TextAreaDelegate() = default;
	virtual void fadeInTextFinished(TextArea*) {}
};

// GD TextArea + MultilineBitmapFont (gd-ida-decomp.cpp:51788-51945, 47831-48600): wrapped BMFont lines with GD's colour tags
// (readColorInfo :48100). Content size (width, (lines-1) * lineHeight); line i at y = height - i * lineHeight, x = width * anchor.x.
class TextArea : public ax::Node
{
public:
	static TextArea* create(std::string_view text, std::string_view font, float scale, float width, ax::Vec2 anchor,
							float lineHeight, bool disableColor = false);
	void setString(std::string_view text);
	const std::vector<ax::Label*>& getLines() const { return _lines; }
	// TextArea::setOpacity (gd-ida-decomp.cpp TextArea::setOpacity): the node's own opacity and its text's
	void setOpacity(uint8_t opacity) override;
	// GD m_maxWidth (MultilineBitmapFont +1748, :48444): the widest line, content width x scale
	float getMaxWidth() const { return _maxWidth; }
	// TextArea::colorAllCharactersTo: every glyph of every line to one colour
	void colorAllCharactersTo(ax::Color32 color);
	// text with the colour tags removed
	static std::string stripTags(std::string_view text);
	// readColorInfo as a public helper (2.209 MultilineBitmapFont::readColorInfo): the text without the tags, and the
	// colour runs as inclusive indices into that text
	struct ColorRun
	{
		int start, end;
		ax::Color32 color;
	};
	static std::string parseColorTags(std::string_view text, std::vector<ColorRun>* runs);

	// TextArea::fadeInCharacters (2.2091 0x8ab40): the typewriter (spaces included), with <dNNN> delays, <iNNN> groups
	// and <sAFF> shakes. Returns the time until the last one is in.
	float fadeInCharacters(float fadeTime, float charDelay, bool fadeOut = false, int animation = 0);
	// TextArea::stopAllCharacterActions (2.2091 0x8a770)
	void stopAllCharacterActions();
	// TextArea::update (2.2091 0x8a940): the <s> shake
	void update(float dt) override;

	TextAreaDelegate* _delegate = nullptr;   // m_delegate (+0x2c8)
	bool _allShown = false;                  // m_allShown (+0x2a8)

private:
	// the per-character fields GD keeps on its font sprites (+0x260..+0x27c), for each character of GD's line
	// string; `sprite` is null where Axmol makes no letter (spaces, the newline, trailing spaces)
	struct CharFx
	{
		ax::Sprite* sprite = nullptr;
		bool instant = false;        // +0x260 (<i>)
		float instantTime = 0.f;     // +0x264
		float delay = 0.f;           // +0x268 (<d>)
		float shakeInterval = 0.f;   // +0x26c (<s>: 1 / the two-digit frequency)
		float shakeStrength = 0.f;   // +0x270 (<s>: the one-digit strength)
		float nextShake = 0.f;       // +0x274
		int shakeGroup = 0;          // +0x278
		ax::Vec2 origin;             // +0x27c
	};
	std::vector<std::vector<CharFx>> _chars;
	// m_shakeCharacters (CCDictionary group -> CCArray, in insertion order): (line, index) of each member
	std::vector<std::pair<int, std::vector<std::pair<int, int>>>> _shakeGroups;
	float _shakeElapsed = 0.f;   // m_shakeElapsed

private:
	bool init(std::string_view text, std::string_view font, float scale, float width, ax::Vec2 anchor, float lineHeight,
			  bool disableColor);

	std::string _font;
	float _scale = 1.f;
	float _width = 0.f;
	float _lineHeight = 20.f;
	ax::Vec2 _anchor{0.5f, 0.5f};
	bool _disableColor = false;
	std::vector<ax::Label*> _lines;
	float _maxWidth = 0.f;
	friend class AchievementBar;   // (sets GD's m_height after creating it)

};
