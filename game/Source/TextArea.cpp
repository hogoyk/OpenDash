#include "TextArea.h"
#include "GameToolbox/rand.h"

#include <cstdlib>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionEase.h"
#include <algorithm>
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
	struct ColorSection
	{
		int start, end;   // indices into the stripped text, inclusive
		Color32 color;
	};

	// MultilineBitmapFont::readColorInfo colour table (:48144-48234)
	Color32 tagColor(char c)
	{
		switch (c)
		{
		case 'r': return {255, 90, 90, 255};
		case 'g': return {64, 227, 72, 255};
		case 'b': return {74, 82, 225, 255};
		case 'l': return {96, 171, 239, 255};
		case 'j': return {50, 200, 255, 255};
		case 'y': return {255, 255, 0, 255};
		case 'o': return {255, 165, 75, 255};
		case 'p': return {255, 0, 255, 255};
		case 'a': return {150, 50, 255, 255};
		case 'd': return {255, 150, 255, 255};
		case 'c': return {255, 255, 150, 255};
		case 'f': return {150, 255, 255, 255};
		case 's': return {255, 220, 65, 255};
		default: return {255, 0, 0, 255};
		}
	}

	// MultilineBitmapFont descriptors (TextStyleSection, 2.2091 FUN_140079dd0): 1 colour, 2 instant (+0x48 = NNN / 100),
	// 3 shake (+0x50 strength A, +0x54 frequency FF), 4 delay (end -1, +0x4c = NNN / 100). start / end inclusive into stripped text.
	struct Special
	{
		int type;
		int start, end;
		float value = 0.f;
		int strength = 0, freq = 0;
	};

	// readColorInfo: descriptors in GD's array order (colours, instants, shakes, delays: FUN_140079dd0 looks for "<c", "<i", "<s",
	// "<d" in turn). A closing tag ends the oldest open one of its kind (GD finds the first "</i>" / "</s>"); unclosed <i> / <s> dropped.
	std::string readColorInfo(std::string_view in, std::vector<ColorSection>* sections, std::vector<Special>* specials = nullptr)
	{
		std::string out;
		out.reserve(in.size());
		int openStart = -1;
		Color32 openColor;
		std::vector<Special> colors, instants, shakes, delays;
		std::vector<size_t> openI, openS;
		size_t i = 0;
		while (i < in.size())
		{
			const std::string_view rest = in.substr(i);
			if (rest.size() >= 4 && rest[0] == '<' && rest[1] == 'c' && rest[3] == '>')
			{
				openStart = (int)out.size();
				openColor = tagColor(rest[2]);
				i += 4;
				continue;
			}
			if (rest.rfind("</c>", 0) == 0)
			{
				if (openStart >= 0 && sections && (int)out.size() > openStart)
					sections->push_back({openStart, (int)out.size() - 1, openColor});
				if (openStart >= 0)
					colors.push_back({1, openStart, (int)out.size() - 1});
				openStart = -1;
				i += 4;
				continue;
			}
			if (rest.size() >= 6 && rest[0] == '<' && (rest[1] == 'i' || rest[1] == 's' || rest[1] == 'd') && rest[5] == '>')
			{
				const int at = (int)out.size();
				if (rest[1] == 'd')   // atoi from i + 2
					delays.push_back({4, at, -1, (float)std::atoi(std::string(rest.substr(2, 3)).c_str()) / 100.f});
				else if (rest[1] == 'i')   // atoi of the 3 characters at i + 2
				{
					openI.push_back(instants.size());
					instants.push_back({2, at, -2, (float)std::atoi(std::string(rest.substr(2, 3)).c_str()) / 100.f});
				}
				else   // strength = atoi of 1 character at i + 2, frequency = atoi of 2 at i + 3
				{
					Special sh{3, at, -2};
					sh.strength = std::atoi(std::string(rest.substr(2, 1)).c_str());
					sh.freq = std::atoi(std::string(rest.substr(3, 2)).c_str());
					openS.push_back(shakes.size());
					shakes.push_back(sh);
				}
				i += 6;
				continue;
			}
			if (rest.rfind("</i>", 0) == 0 || rest.rfind("</s>", 0) == 0)
			{
				auto& open = rest[2] == 'i' ? openI : openS;
				auto& list = rest[2] == 'i' ? instants : shakes;
				if (!open.empty())
				{
					list[open.front()].end = (int)out.size() - 1;
					open.erase(open.begin());
				}
				i += 4;
				continue;
			}
			out += in[i++];
		}
		if (specials)
		{
			for (auto* list : {&colors, &instants, &shakes, &delays})
				for (const auto& sp : *list)
					if (sp.end != -2)
						specials->push_back(sp);
		}
		return out;
	}

	int utf8Lead(const std::string& s, size_t from, int lastInclusive)
	{
		int n = 0;
		for (int k = 0; k <= lastInclusive; k++)
			if (((unsigned char)s[from + k] & 0xc0) != 0x80)
				n++;
		return n;
	}
}

std::string TextArea::stripTags(std::string_view text)
{
	return readColorInfo(text, nullptr);
}

std::string TextArea::parseColorTags(std::string_view text, std::vector<ColorRun>* runs)
{
	std::vector<ColorSection> sections;
	std::string out = readColorInfo(text, &sections);
	if (runs)
		for (const auto& s : sections)
			runs->push_back({s.start, s.end, s.color});
	return out;
}

TextArea* TextArea::create(std::string_view text, std::string_view font, float scale, float width, Vec2 anchor, float lineHeight,
						   bool disableColor)
{
	auto ret = new (std::nothrow) TextArea();
	if (ret && ret->init(text, font, scale, width, anchor, lineHeight, disableColor))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool TextArea::init(std::string_view text, std::string_view font, float scale, float width, Vec2 anchor, float lineHeight,
					bool disableColor)
{
	if (!Node::init())
		return false;
	_font = GameToolbox::getTextureString(std::string(font));
	_scale = scale;
	_width = width;
	_anchor = anchor;
	_lineHeight = lineHeight;
	_disableColor = disableColor;
	setAnchorPoint({0.5f, 0.5f});
	setString(text);
	return true;
}

// TextArea::setString (:51788) + MultilineBitmapFont::initWithFont (:48319): wrap with stringWithMaxWidth (an overflowing
// line is cut back to its last space), one label per line.
void TextArea::setString(std::string_view textIn)
{
	// TextArea::setString (2.2091 0x8a090) stops the old characters' actions before dropping the old text
	stopAllCharacterActions();
	unscheduleUpdate();
	_chars.clear();
	_shakeGroups.clear();
	for (auto l : _lines)
		l->removeFromParent();
	_lines.clear();

	std::vector<ColorSection> sections;
	std::vector<Special> specials;
	std::string text = _disableColor ? std::string(textIn) : readColorInfo(textIn, &sections, &specials);
	if (text.empty())
		text = " ";

	auto measure = Label::createWithBMFont(_font, " ");
	auto widthOf = [&](const std::string& s) {
		measure->setString(s.empty() ? " " : s);
		return measure->getContentSize().width * _scale;
	};

	size_t lineStart = 0;
	std::vector<std::pair<size_t, std::string>> lines;   // (start index in text, line text)
	while (lineStart < text.size())
	{
		std::string line;
		size_t i = lineStart;
		bool newline = false;
		while (i < text.size())
		{
			const char c = text[i];
			if (c == '\n')
			{
				newline = true;
				break;
			}
			if (!line.empty() && widthOf(line + c) > _width)
				break;
			line += c;
			i++;
		}
		size_t consumed = line.size();
		if (!newline && i < text.size())
		{
			const size_t sp = line.find_last_of(' ');
			if (sp != std::string::npos && sp > 0)
			{
				line = line.substr(0, sp + 1);
				consumed = line.size();
			}
		}
		lines.emplace_back(lineStart, line);
		lineStart += consumed + (newline ? 1 : 0);
		if (newline && lineStart >= text.size())
			break;
	}

	const float totalH = (float)((int)lines.size() - 1) * _lineHeight;
	setContentSize({_width, totalH});
	float y = totalH;
	_maxWidth = 0.f;
	for (auto& [start, str] : lines)
	{
		std::string shown = str;
		while (!shown.empty() && shown.back() == ' ')
			shown.pop_back();
		auto label = Label::createWithBMFont(_font, shown.empty() ? " " : shown);
		label->setScale(_scale);
		label->setAnchorPoint(_anchor);
		label->setPosition({_width * _anchor.x, y});
		addChild(label);
		_lines.push_back(label);
		_maxWidth = std::max(_maxWidth, label->getContentSize().width * label->getScale());
		for (const auto& s : sections)
		{
			for (int k = std::max(s.start, (int)start); k <= s.end && k < (int)(start + shown.size()); k++)
				if (auto glyph = label->getLetter(k - (int)start))
					glyph->setColor(s.color);
		}
		y -= _lineHeight;
	}

	// Characters fadeInCharacters walks: GD's line string is the text up to the newline plus one space standing for it
	// (stringWithMaxWidth 0x7ae10), or up to and including the last space of a wrapped line (child i = character i).
	std::vector<int> lineOff, lineLen, lineChars;
	for (size_t n = 0; n < lines.size(); n++)
	{
		const int st = (int)lines[n].first;
		const int len = (n + 1 < lines.size() ? (int)lines[n + 1].first : (int)text.size()) - st;
		lineOff.push_back(st);
		lineLen.push_back(len);
		lineChars.push_back(len > 0 ? utf8Lead(text, st, len - 1) : 0);
		std::vector<CharFx> row((size_t)lineChars.back());
		const std::string shown(_lines[n]->getString());
		const int shownChars = shown.empty() ? 0 : utf8Lead(shown, 0, (int)shown.size() - 1);
		for (int k = 0; k < (int)row.size(); k++)
			if (k < shownChars)
				row[k].sprite = _lines[n]->getLetter(k);
		_chars.push_back(std::move(row));
	}

	// MultilineBitmapFont::initWithFont (2.2091 0x78e20): per line, descriptors sorted by start; GD quirk kept: a start of 1 becomes 0.
	// GD's MSVC qsort is not stable, so tied shakes may get other group numbers there.
	std::vector<Special> pending = specials;
	for (size_t n = 0; n < _chars.size(); n++)
	{
		const int off = lineOff[n], L = lineLen[n];
		auto exists = [&](int idx) { return idx >= 0 && idx < lineChars[n]; };
		std::stable_sort(pending.begin(), pending.end(), [](const Special& a, const Special& b) { return a.start < b.start; });
		int ordinal = 0;
		while (!pending.empty())
		{
			Special sec = pending.front();
			ordinal++;
			if (sec.start < off || sec.start > off + L)
				break;
			int end = sec.end;
			if (sec.end != -1 && sec.end > off + L)
			{
				pending.front().start = off + L + 1;
				end = off + L;
			}
			else
				pending.erase(pending.begin());
			const int s0 = sec.start - off, e0 = end - off;
			const int a = s0 < L ? s0 : L - 1;
			const int cnt = a >= 0 ? utf8Lead(text, off, a) : 0;
			int first = s0 < L ? cnt - 1 : cnt;
			const int b = e0 < L ? e0 : L - 1;
			const int cnt2 = b >= 0 ? utf8Lead(text, off, b) : 0;
			const int last = e0 < L ? cnt2 - 1 : cnt2;
			if (first == 1)
				first = 0;
			const int from = exists(first) ? first : first - 1;
			if (sec.end == -1)
			{
				if (exists(from) && sec.type == 4)
					_chars[n][from].delay = sec.value;
				continue;
			}
			for (int k = from; k <= last; k++)
			{
				if (!exists(k))
					continue;
				auto& c = _chars[n][k];
				if (sec.type == 2)
				{
					c.instant = true;
					c.instantTime = sec.value;
				}
				else if (sec.type == 3)
				{
					c.shakeStrength = (float)sec.strength;
					c.shakeInterval = sec.freq > 0 ? 1.f / (float)sec.freq : 0.f;
					c.shakeGroup = ordinal;
				}
			}
		}
	}
}

// TextArea::stopAllCharacterActions (2.2091 0x8a770): every character of every line
void TextArea::stopAllCharacterActions()
{
	for (auto& row : _chars)
		for (auto& c : row)
			if (c.sprite)
				c.sprite->stopAllActions();
}

// TextArea::fadeInCharacters (2.2091 0x8ab40): each character fades at index * charDelay + the accumulated <d> delays
// (an <i> instant one does not advance the index); the finish callback follows the last one.
float TextArea::fadeInCharacters(float fadeTime, float charDelay, bool fadeOut, int animation)
{
	_shakeGroups.clear();
	float total = 0.f;
	float accum = 0.f;
	int index = 0;
	bool shakes = false;
	const int lineCount = (int)_chars.size();
	for (int n = 0; n < lineCount; n++)
	{
		float t = 0.f;
		for (int k = 0; k < (int)_chars[n].size(); k++)
		{
			auto& c = _chars[n][k];
			if (!fadeOut)
			{
				if (c.sprite)
				{
					c.sprite->stopAllActions();
					c.sprite->setOpacity(0);
				}
				accum += c.delay;
			}
			t = c.instant ? c.instantTime : fadeTime;
			const float at = (float)index * charDelay + accum;
			if (c.sprite)
			{
				FiniteTimeAction* fade = fadeOut ? (FiniteTimeAction*)FadeOut::create(t) : (FiniteTimeAction*)FadeIn::create(t);
				c.sprite->runAction(Sequence::create(DelayTime::create(at), fade, nullptr));
				if (animation == 1)
				{
					ActionInterval* scale;
					if (fadeOut)
						scale = ScaleTo::create(t, 1.4f);
					else
					{
						c.sprite->setScale(1.4f);
						scale = ScaleTo::create(t * 0.5f, 1.0f);
					}
					c.sprite->runAction(Sequence::create(DelayTime::create(at), EaseInOut::create(scale, 2.0f), nullptr));
				}
			}
			if (!c.instant)
				index++;
			if (c.shakeGroup > 0)
			{
				if (c.sprite)
					c.origin = c.sprite->getPosition();
				auto it = std::find_if(_shakeGroups.begin(), _shakeGroups.end(), [&](const auto& g) { return g.first == c.shakeGroup; });
				if (it == _shakeGroups.end())
				{
					_shakeGroups.push_back({c.shakeGroup, {}});
					it = _shakeGroups.end() - 1;
				}
				it->second.push_back({n, k});
				shakes = true;
			}
		}
		if (n == lineCount - 1)
		{
			total = (float)index * charDelay + t + accum;
			runAction(Sequence::create(DelayTime::create(total), CallFunc::create([this]() {
				// 2.2091 0x8a830
				_allShown = true;
				if (_delegate)
					_delegate->fadeInTextFinished(this);
			}), nullptr));
		}
	}
	unscheduleUpdate();
	if (shakes)
		scheduleUpdate();
	return total;
}

// TextArea::update (2.2091 0x8a940): per group, once m_shakeElapsed passes the first member's next time, every member goes to
// position + (x, y), x = (2 * rand2 / 32767 - 1) * strength * 0.5, y the same from the first rand()
void TextArea::update(float dt)
{
	_shakeElapsed = dt + _shakeElapsed;
	for (auto& [key, members] : _shakeGroups)
	{
		if (members.empty())
			continue;
		auto& head = _chars[members[0].first][members[0].second];
		if (!(_shakeElapsed > head.nextShake))
			continue;
		const float strengthY = head.shakeStrength;
		head.nextShake = _shakeElapsed + head.shakeInterval;
		const float r1 = (float)GameToolbox::crand() / 32767.0f;
		const float strengthX = head.shakeStrength;
		const float r2 = (float)GameToolbox::crand() / 32767.0f;
		const Vec2 offset(((r2 + r2) - 1.0f) * strengthX * 0.5f, ((r1 + r1) - 1.0f) * strengthY * 0.5f);
		for (auto [ln, idx] : members)
			if (auto spr = _chars[ln][idx].sprite)
				spr->setPosition(_chars[ln][idx].origin + offset);
	}
}

void TextArea::setOpacity(uint8_t opacity)
{
	Node::setOpacity(opacity);
	for (auto line : _lines)
		line->setOpacity(opacity);
	// GD's MultilineBitmapFont::setOpacity (0x79b00) sets every character to it: the typewriter's characters
	// (letters at their own opacity) come back to full here, the lines carry the value
	for (auto& row : _chars)
		for (auto& c : row)
			if (c.sprite)
				c.sprite->setOpacity(255);
}

void TextArea::colorAllCharactersTo(ax::Color32 color)
{
	for (auto line : _lines)
		for (int i = 0; i < line->getStringLength(); i++)
			if (auto glyph = line->getLetter(i))
				glyph->setColor(color);
}
