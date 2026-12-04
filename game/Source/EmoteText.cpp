// EmoteText: GD 2.209 emote-aware MultilineBitmapFont (see EmoteText.h for the function map).
#include "EmoteText.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "EmoteSprite.h"
#include "TextArea.h"
#include "axmol/2d/FontAtlas.h"
#include "axmol/base/Director.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/SpriteFrame.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
	// FUN_14007fe30 placeholders: one char per emote in the rewritten string (0x1e = jumbo-capable, 0x7f = normal)
	constexpr char kPlaceholder = 0x7f;
	constexpr char kPlaceholderJumbo = 0x1e;
	// DAT_140830a48 (default aspect when the frame is missing) and DAT_140830a74 (jumboaspect 1.1)
	constexpr float kDefaultAspect = 1.f;
	constexpr float kJumboAspect = 1.1f;

	// FUN_14007f840 match: {':' start, length incl. both colons, record}; after FUN_14007fe30, {new start, 1, record}.
	struct Match
	{
		size_t start;
		size_t len;
		const EmoteInfo* info;
	};

	// Name chars accepted by FUN_14007f840: 0-9, A-Z, '_' (mask 0x87fffffe03ff below 'a') and a-z
	bool isNameChar(unsigned char c)
	{
		return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 'a' && c <= 'z');
	}

	// FUN_14007f840 (@0x7f840): scans ":name:" codes, at most maxCount matches; a name is 1..16 name chars and must
	// exist in the emote table (FUN_14007ee30). After a match the scan resumes after the closing colon.
	std::vector<Match> scanEmotes(std::string_view t, int maxCount)
	{
		std::vector<Match> out;
		const size_t n = t.size();
		size_t p = 0;   // local_70
		while (n > 0 && p < n && (int)out.size() < maxCount)
		{
			if (t[p] == ':' && p + 1 < n)
			{
				size_t q = p + 1;   // pvVar7
				size_t k = 0;       // uVar6
				while (q < n)
				{
					const unsigned char c = (unsigned char)t[q];
					if (isNameChar(c) && k <= 0xf)
					{
						q++;
						k++;
						continue;
					}
					// LAB_14007f8e6: closing colon with a non-empty name
					if (t[q] == ':' && p + 1 < q)
					{
						const std::string name(t.substr(p + 1, q - p - 1));
						if (const EmoteInfo* info = EmoteConfig::findByName(name))
						{
							out.push_back({p, q + 1 - p, info});
							p = q;
						}
					}
					break;
				}
			}
			p++;
		}
		return out;
	}

	// FUN_14007fbd0 (@0x7fbd0): emote aspect (frame width / height, 1.0 when the frame is missing), clamped to the
	// jumbo value when 0 < jumbo <= aspect; true when aspect * factor > jumboaspect (1.1)
	bool emoteIsJumbo(const EmoteInfo* info, float jumbo)
	{
		float aspect = kDefaultAspect;
		char frameName[32];
		snprintf(frameName, sizeof(frameName), "particle_%02d_001.png", info->id);
		if (auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName))
		{
			const Size sz = frame->getOriginalSize();
			if (sz.height > 0.f)
				aspect = sz.width / sz.height;
		}
		if (jumbo > 0.f && jumbo <= aspect)
			aspect = jumbo;
		return aspect * info->factor > kJumboAspect;
	}

	// FUN_14007fe30 (@0x7fe30): copies the text, every match becomes one placeholder char; the returned records are
	// {placeholder index in the new string, 1, record}
	std::string rewriteEmotes(std::string_view t, const std::vector<Match>& matches, float jumbo, std::vector<Match>& recs)
	{
		std::string out;
		size_t cur = 0;
		for (const auto& m : matches)
		{
			out.append(t.substr(cur, m.start - cur));
			recs.push_back({out.size(), 1, m.info});
			out.push_back(emoteIsJumbo(m.info, jumbo) ? kPlaceholderJumbo : kPlaceholder);
			cur = m.start + m.len;
		}
		out.append(t.substr(std::min(cur, t.size())));
		return out;
	}

	// FontAtlas glyph advance (FUN_14003e9f0 returns the xadvance of the glyph, 0 when the font has no glyph)
	int glyphAdvance(FontAtlas* atlas, char32_t cp)
	{
		if (!atlas)
			return 0;
		FontLetterDefinition def{};
		if (atlas->getLetterDefinitionForChar(cp, def) && def.validDefinition)
			return (int)def.xAdvance;
		return 0;
	}

	// One wrapped line of MultilineBitmapFont::stringWithMaxWidth (@0x7aca0), flag 0 (TextArea) path. `text` is the
	// remaining string; the returned line is text[0, consumed).
	std::string wrapLine(std::string_view text, FontAtlas* atlas, float width, float scale)
	{
		const int len = (int)text.size();
		std::string out;
		// GD compares -hd pixel advances with 2 * width; OpenDash may load -uhd fonts, so the caller's `scale` converts the
		// advances to points and they are compared with the width itself.
		const float maxW = width;
		int acc = 0;          // uVar15 (accumulated width of the line)
		int spaceAcc = 0;     // local_a8 (width up to the last space)
		uint32_t uVar12 = 0;  // consumed / width state, see the loop below
		int start = 0;        // local_88
		bool newline = false; // bVar5
		if (len > 0)
		{
			do
			{
				if (maxW <= (float)acc)
					break;
				const int cur = start;
				const unsigned char b = (unsigned char)text[cur];
				int n = 1;
				char32_t cp = b;
				if (b >= 0xf0)
					n = 4;
				else if (b >= 0xe0)
					n = 3;
				else if (b >= 0xc0)
					n = 2;
				if (n > 1)
				{
					if (cur + n > len)
						n = 1;
					else
					{
						cp = b & (n == 2 ? 0x1f : n == 3 ? 0x0f : 0x07);
						for (int i = 1; i < n && n > 1; i++)
						{
							const unsigned char cb = (unsigned char)text[cur + i];
							if ((cb & 0xc0) != 0x80)
							{
								n = 1;
								cp = b;
								break;
							}
							cp = (cp << 6) | (cb & 0x3f);
						}
					}
				}
				const int next = cur + n;   // uVar19
				const int adv = glyphAdvance(atlas, cp);
				acc = (int)((float)adv * scale + (float)acc);
				if (cp == '\n')
				{
					out += '\n';
					newline = true;
					uVar12 = (uint32_t)next;
					start = next;
					break;
				}
				if (cp == ' ')
					spaceAcc = acc;
				uVar12 = (uint32_t)spaceAcc;
				out.append(text.substr(cur, (size_t)(next - cur)));
				start = next;
			} while (start < len);
			if (!newline && start >= len)
				uVar12 = (uint32_t)start;
		}
		else
		{
			uVar12 = 0;
		}
		(void)uVar12;
		// LAB_14007af0b: a line cut by the width (not by a newline, not at the end of the text) ends after its last space
		// (FUN_14007b0d0 = last ' ' with index != 0)
		if (!newline && start < len)
		{
			const size_t sp = out.rfind(' ');
			if (sp != std::string::npos && sp != 0)
				out.resize(sp + 1);
		}
		return out;
	}

	// Points per FNT advance unit of the loaded font (the label's own layout of a reference string / the sum of its
	// advances): 1 / content-scale-factor for a font whose pixels match the resolution it was made for.
	float advanceUnit(Label* measure)
	{
		if (!measure || !measure->getFontAtlas())
			return 1.f;
		static const char ref[] = "abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789";
		int sum = 0;
		for (const char* c = ref; *c; ++c)
			sum += glyphAdvance(measure->getFontAtlas(), (char32_t)(unsigned char)*c);
		measure->setString(ref);
		const float w = measure->getContentSize().width;
		return sum > 0 && w > 0.f ? w / (float)sum : 1.f;
	}

	// The whole layout of a text: wrapped lines, the emote records, the colour runs
	struct Layout
	{
		std::vector<std::string> lines;   // wrapped lines (placeholders still in place)
		std::vector<size_t> lineStarts;   // index of each line in the colour-stripped text
		std::string text;                 // colour-stripped text
		std::vector<Match> emotes;        // records in placeholder order
		std::vector<TextArea::ColorRun> colors;
	};

	// MultilineBitmapFont::initWithFont steps: emote scan (FUN_140079a10) when limit > 0, colour tags
	// (FUN_140079c60), then the wrap loop (stringWithMaxWidth) with a trailing blank line for a final '\n'
	Layout computeLayout(std::string_view raw, FontAtlas* atlas, float scale, float width, int emoteLimit, float jumbo,
						 bool disableColor = false, const std::vector<TextArea::ColorRun>* rawRuns = nullptr)
	{
		Layout lay;
		std::string s;
		std::vector<Match> matches;
		if (emoteLimit > 0)
		{
			matches = scanEmotes(raw, emoteLimit);
			s = rewriteEmotes(raw, matches, jumbo, lay.emotes);
		}
		else
			s = std::string(raw);
		if (disableColor)
			lay.text = s;
		else
			lay.text = TextArea::parseColorTags(s, &lay.colors);
		// raw byte index -> index in the rewritten text (each emote token collapses to one placeholder)
		if (rawRuns && disableColor)
			for (const auto& run : *rawRuns)
			{
				auto map = [&](int r) {
					int shift = 0;
					for (const auto& m : matches)
						if ((int)(m.start + m.len) <= r)
							shift += (int)m.len - 1;
					return r - shift;
				};
				lay.colors.push_back({map(run.start), map(run.end), run.color});
			}
		if (lay.text.empty())
			lay.text = " ";
		std::string rest = lay.text;
		size_t consumedTotal = 0;
		while (!rest.empty())
		{
			std::string line = wrapLine(rest, atlas, width, scale);
			if (line.empty())
				break;
			lay.lines.push_back(line);
			lay.lineStarts.push_back(consumedTotal);
			consumedTotal += line.size();
			rest.erase(0, line.size());
		}
		if (!lay.text.empty() && lay.text.back() == '\n')
		{
			lay.lines.push_back(" ");
			lay.lineStarts.push_back(consumedTotal);
		}
		return lay;
	}

	bool isPlaceholder(char c)
	{
		return c == kPlaceholder || c == kPlaceholderJumbo;
	}
}

EmoteText* EmoteText::create(std::string_view text, std::string_view font, float scale, float width, Vec2 anchor,
							 float lineHeight)
{
	auto ret = new (std::nothrow) EmoteText();
	if (ret && ret->init(text, font, scale, width, anchor, lineHeight))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool EmoteText::init(std::string_view text, std::string_view font, float scale, float width, Vec2 anchor,
					 float lineHeight)
{
	if (!Node::init())
		return false;
	_font = GameToolbox::getTextureString(std::string(font));
	_scale = scale;
	_width = width;
	_anchor = anchor;
	_lineHeight = lineHeight;
	_emoteLimit = EmoteConfig::limits().maxMessage;
	setAnchorPoint({0.5f, 0.5f});
	_text = std::string(text);
	rebuild();
	return true;
}

void EmoteText::setString(std::string_view text)
{
	_text = std::string(text);
	rebuild();
}

void EmoteText::setGDTextAreaLayout(bool on)
{
	_gdLayout = on;
	rebuild();
}

void EmoteText::setWidth(float width)
{
	_width = width;
	rebuild();
}

void EmoteText::setJumbo(float jumbo)
{
	_jumbo = jumbo;
	rebuild();
}

void EmoteText::setDisableColor(bool disable)
{
	_disableColor = disable;
	rebuild();
}

void EmoteText::setRawColorRuns(const std::vector<TextArea::ColorRun>& runs)
{
	_rawRuns = runs;
	rebuild();
}

void EmoteText::setEmoteLimit(int limit)
{
	_emoteLimit = limit;
	rebuild();
}

std::vector<EmoteSegment> EmoteText::layoutSegments(std::string_view text, const std::string& font, float scale,
													float width)
{
	std::vector<EmoteSegment> segs;
	auto measure = Label::createWithBMFont(font, " ");
	Layout lay = computeLayout(text, measure ? measure->getFontAtlas() : nullptr, scale * advanceUnit(measure), width,
							   EmoteConfig::limits().maxMessage, 0.f);
	for (size_t li = 0; li < lay.lines.size(); li++)
	{
		const std::string& line = lay.lines[li];
		std::string run;
		auto flush = [&] {
			if (!run.empty())
			{
				segs.push_back({EmoteSegment::Kind::Text, run, (int)li});
				run.clear();
			}
		};
		for (char c : line)
		{
			if (isPlaceholder(c))
			{
				flush();
				segs.push_back({EmoteSegment::Kind::Emote, "", (int)li});
			}
			else
				run += c;
		}
		flush();
	}
	// emote segments take their names from the records, in placeholder order
	size_t e = 0;
	for (auto& seg : segs)
		if (seg.kind == EmoteSegment::Kind::Emote && e < lay.emotes.size())
			seg.text = lay.emotes[e++].info->name;
	return segs;
}

// Position a CCLabelBMFont letter sprite would have (axmol Label::getLetter's formula) for any glyph, including the
// zero-size emote placeholders axmol makes no sprite for.
struct LabelSlot : public Label
{
	static bool get(Label* label, int index, Vec2& out)
	{
		auto self = static_cast<LabelSlot*>(label);
		if (index < 0 || index >= (int)self->_lettersInfo.size())
			return false;
		const auto& li = self->_lettersInfo[index];
		if (!li.valid || li.lineIndex < 0 || li.lineIndex >= (int)self->_linesOffsetX.size())
			return false;
		out = {li.positionX + self->_linesOffsetX[li.lineIndex], li.positionY + self->_letterOffsetY};
		return true;
	}
};

int EmoteText::visibleLength(std::string_view text, int maxCount)
{
	int n = 0;
	for (unsigned char c : text)
		if ((c & 0xc0) != 0x80) n++;
	for (const Match& m : scanEmotes(text, maxCount)) n += 1 - (int)m.len;
	return n;
}

std::string EmoteText::labelString(std::string_view text, int maxCount, std::vector<const EmoteInfo*>& emotes)
{
	std::vector<Match> recs;
	// FUN_14007fbd0(record, 0) picks the placeholder: jumbo 0
	std::string out = rewriteEmotes(text, scanEmotes(text, maxCount), 0.f, recs);
	for (const auto& r : recs)
		emotes.push_back(r.info);
	return out;
}

void EmoteText::addLabelEmotes(Label* label, Node* parent, const std::vector<const EmoteInfo*>& emotes)
{
	if (!label || !parent)
		return;
	const Size cs = label->getContentSize();   // (updates the label's letter layout)
	const float height = EmoteConfig::limits().factor * cs.height;
	const Vec2 anchorOff{label->getAnchorPoint().x * cs.width, label->getAnchorPoint().y * cs.height};
	const std::string str{label->getString()};
	size_t e = 0;
	int glyph = 0;   // GD: the record's byte index counted in UTF-8 characters
	for (size_t i = 0; i < str.size() && e < emotes.size(); i++)
	{
		if (((unsigned char)str[i] & 0xc0) == 0x80)
			continue;
		if (isPlaceholder(str[i]))
		{
			const EmoteInfo* info = emotes[e++];
			Vec2 slot;
			if (EmoteSprite* spr = EmoteSprite::create(info); spr && LabelSlot::get(label, glyph, slot))
			{
				spr->setPosition(label->getPosition() + (slot - anchorOff) * label->getScale());
				spr->fitTo(label->getScale() * height);
				parent->addChild(spr, label->getLocalZOrder() + 1);
			}
		}
		glyph++;
	}
}

// TextArea::setString + MultilineBitmapFont::initWithFont: one CCLabelBMFont per wrapped line with its colour runs, each
// emote sprite at its placeholder glyph, then the FUN_14007f090 fit + offset.
void EmoteText::rebuild()
{
	removeAllChildren();
	_emotes.clear();
	_emoteNode = nullptr;
	_lineCount = 0;

	auto measure = Label::createWithBMFont(_font, " ");
	Layout lay = computeLayout(_text, measure ? measure->getFontAtlas() : nullptr, _scale * advanceUnit(measure), _width, _emoteLimit,
							   _jumbo, _disableColor, &_rawRuns);
	const int lines = (int)lay.lines.size();
	_lineCount = lines;
	_lineLabels.clear();
	// the node spans every line (lines x line height); each line sits from the top by its label anchor
	const float totalH = (float)std::max(lines, 1) * _lineHeight;
	Node* host = this;
	const int lh = (int)_lineHeight;   // (TextArea::setString passes (int)+0x298)
	if (_gdLayout)
	{
		// TextArea::setString: the MultilineBitmapFont (+0x268) at z 1; initWithFont's tail (0x79a3a): height (lines - 1) *
		// line height, width (int)(width * content scale), inner offset by the anchor x
		const float csf = Director::getInstance()->getContentScaleFactor();
		_gdHeight = (lines - 1) * lh;
		const int w = (int)(_width * csf + 0.f);
		int x = w;
		if (_anchor.x != 0.f && _anchor.x != 1.f)
			x = w / 2;
		const float fx = _anchor.x != 0.f ? (float)x : 0.f;
		setContentSize({(float)w, (float)_gdHeight});
		host = Node::create();
		addChild(host, 1);
		host->setPosition({fx, (float)_gdHeight});
	}
	else
		setContentSize({_width, totalH});

	size_t emoteIdx = 0;
	for (int li = 0; li < lines; li++)
	{
		// the wrap already ends the line at its '\n'; the label shows the line without it
		std::string shown = lay.lines[li];
		if (!shown.empty() && shown.back() == '\n')
			shown.pop_back();
		if (shown.empty())
			shown = " ";
		auto label = Label::createWithBMFont(_font, shown.empty() ? " " : shown);
		if (_gdLayout)
		{
			// initWithFont (0x78fd0..): at (0, -i * lineHeight), scaled, anchored; an anchor coordinate of 0.5 becomes 0
			// with the position moved back by round(half the label's (unscaled) size)
			label->setPosition({0.f, (float)(-li * lh)});
			label->setScale(_scale);
			label->setAnchorPoint(_anchor);
			if (label->getAnchorPoint().x == 0.5f)
			{
				label->setAnchorPoint({0.f, label->getAnchorPoint().y});
				label->setPosition({std::round(label->getPositionX() - label->getContentSize().width * 0.5f),
									label->getPositionY()});
			}
			if (label->getAnchorPoint().y == 0.5f)
			{
				label->setAnchorPoint({label->getAnchorPoint().x, 0.f});
				label->setPosition({label->getPositionX(),
									std::round(label->getPositionY() - label->getContentSize().height * 0.5f)});
			}
		}
		else
		{
			label->setScale(_scale);
			label->setAnchorPoint(_anchor);
			label->setPosition({_width * _anchor.x, totalH - (float)li * _lineHeight - (1.f - _anchor.y) * _lineHeight});
		}
		host->addChild(label);
		_lineLabels.push_back(label);

		const size_t lineStart = lay.lineStarts[li];
		for (const auto& run : lay.colors)
			for (int k = std::max(run.start, (int)lineStart); k <= run.end && k < (int)(lineStart + shown.size()); k++)
				if (auto glyph = label->getLetter(k - (int)lineStart))
					glyph->setColor(run.color);

		for (size_t c = 0; c < shown.size(); c++)
		{
			if (!isPlaceholder(shown[c]))
				continue;
			const size_t ei = emoteIdx++;
			if (ei >= lay.emotes.size())
				continue;
			EmoteSprite* spr = EmoteSprite::create(lay.emotes[ei].info);
			const Size cs = label->getContentSize();   // (updates the label's letter layout)
			Vec2 slot;
			if (!spr || !LabelSlot::get(label, (int)c, slot))
				continue;
			// GD: parent position = label pos + scale * (letter pos - anchor * label size); axmol makes no letter sprite for the
			// zero-size placeholder glyph, so the position comes from its letter layout (LabelSlot).
			const Vec2 anchorOff{label->getAnchorPoint().x * cs.width, label->getAnchorPoint().y * cs.height};
			const Vec2 p = label->getPosition() + (slot - anchorOff) * label->getScale();
			if (!_emoteNode)
			{
				_emoteNode = Node::create();
				host->addChild(_emoteNode, 10);
			}
			spr->setPosition(p);
			// FUN_14007f090 (@0x7f090) with targetH = scale * factor(1.0) * label height, jumbo = _jumbo
			const float targetH = label->getScale() * 1.f * cs.height;
			const EmoteInfo* info = spr->getInfo();
			const Size ss = spr->getContentSize();
			if (ss.height > 0.f)
			{
				float s = targetH / ss.height;
				if (_jumbo > 0.f)
				{
					const float sj = (targetH * _jumbo) / ss.width;
					if (sj < s)
						s = sj;
				}
				spr->setScale(s * info->factor);
				float ox = info->offsetX;
				if (info->flipX)
					ox = -ox;
				const float sc = spr->getScale();
				spr->setPosition(spr->getPosition() + Vec2{sc * ox, sc * info->offsetY});
			}
			_emoteNode->addChild(spr);
			_emotes.push_back(spr);
		}
	}
}

void EmoteText::colorAllCharactersTo(ax::Color32 color)
{
	for (auto* label : _lineLabels)
		for (int i = 0; i < label->getStringLength(); i++)
			if (auto* glyph = label->getLetter(i))
				glyph->setColor(color);
}
