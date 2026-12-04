#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "axmol/scene/Node.h"
#include "axmol/base/Types.h"
#include "TextArea.h"

class EmoteSprite;
struct EmoteInfo;

// GD comment/message text: MultilineBitmapFont::initWithFont (@0x78cb0) + stringWithMaxWidth (@0x7aca0), with ":name:"
// emote codes (FUN_14007f840) as inline EmoteSprites sized to the line height; emote codes wrap as one unit.
struct EmoteSegment
{
	enum class Kind { Text, Emote };
	Kind kind = Kind::Text;
	std::string text;     // Text: the characters; Emote: the name between the colons (no colons)
	int line = 0;         // wrapped line index
};

class EmoteText : public ax::Node
{
public:
	// `width` = wrap width in node units, `anchor` applies per line like TextArea, `lineHeight` = distance between lines.
	static EmoteText* create(std::string_view text, std::string_view font, float scale, float width, ax::Vec2 anchor,
							 float lineHeight);
	void setString(std::string_view text);
	const std::string& getString() const { return _text; }

	// FUN_14007fc10: code points, with each of the first maxCount emotes counted as one
	static int visibleLength(std::string_view text, int maxCount);
	static std::vector<EmoteSegment> layoutSegments(std::string_view text, const std::string& font, float scale,
													float width);
	// Emote sprites created for the current string, in order.
	const std::vector<EmoteSprite*>& getEmotes() const { return _emotes; }
	int getLineCount() const { return _lineCount; }

	// MultilineBitmapFont+0x268 ("jumbo" fit ratio). 0 = off (GD default); emotes-only messages set the jumbo rule value.
	void setJumbo(float jumbo);
	float getJumbo() const { return _jumbo; }
	// Emote scan limit (MultilineBitmapFont+0x264 / TextArea+0x25c). Default EmoteConfig::limits().maxMessage.
	void setEmoteLimit(int limit);
	int getEmoteLimit() const { return _emoteLimit; }
	// TextArea +0x259 (m_disableColor): the <cX> tags are shown as typed (chat messages set it)
	void setDisableColor(bool disable);
	// TextArea::colorAllCharactersTo (2.209 0x8a720): every glyph of every line to one colour
	void colorAllCharactersTo(ax::Color32 color);
	// extra colour runs as inclusive byte indices into the RAW string (the chat link colouring of FUN_1400e3880)
	void setRawColorRuns(const std::vector<TextArea::ColorRun>& runs);

	// GD 2.2091 TextArea::setString (0x8a090) node geometry instead of this class's own (CCTextInputNode::addTextArea's
	// field uses it): content ((int)(width * csf), (lines - 1) * (int)lineHeight), lines in an inner node.
	void setGDTextAreaLayout(bool on);
	// TextArea +0x270 (the wrap width), rewrapped
	void setWidth(float width);
	float getWidth() const { return _width; }
	float getLineHeight() const { return _lineHeight; }
	// TextArea +0x2b0 in the GD layout
	int gdHeight() const { return _gdHeight; }
	// MultilineBitmapFont +0x288: the line labels, in order
	const std::vector<ax::Label*>& getLines() const { return _lineLabels; }
	// One-line CCLabelBMFont with emotes (2.209 NewsPopup title): the first maxCount ":name:" codes become placeholder
	// glyphs, then FUN_14007ffd0 puts an EmoteSprite on each (added to `parent` at the label's z + 1).
	static std::string labelString(std::string_view text, int maxCount, std::vector<const EmoteInfo*>& emotes);
	static void addLabelEmotes(ax::Label* label, ax::Node* parent, const std::vector<const EmoteInfo*>& emotes);

private:
	bool init(std::string_view text, std::string_view font, float scale, float width, ax::Vec2 anchor, float lineHeight);
	void rebuild();

	std::string _text;
	std::string _font;
	float _scale = 1.f;
	float _width = 0.f;
	float _lineHeight = 20.f;
	ax::Vec2 _anchor{0.5f, 0.5f};
	float _jumbo = 0.f;
	int _emoteLimit = 10;
	bool _disableColor = false;
	std::vector<TextArea::ColorRun> _rawRuns;
	int _lineCount = 0;
	std::vector<EmoteSprite*> _emotes;
	ax::Node* _emoteNode = nullptr;   // MultilineBitmapFont+0x270 emote container (z 10)
	std::vector<ax::Label*> _lineLabels;
	bool _gdLayout = false;
	int _gdHeight = 0;
};
