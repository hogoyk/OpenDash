// GD 2.209 emote table + EmoteSprite (see EmoteSprite.h); rows generated verbatim from the exe (EmoteTable.inc).
#include "EmoteSprite.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "axmol/2d/SpriteFrameCache.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/platform/FileUtils.h"

namespace
{
	const EmoteInfo kStaticTable[] = {
#include "EmoteTable.inc"
	};

	struct EmoteState
	{
		std::vector<EmoteInfo> table;
		std::map<std::string, const EmoteInfo*> byName;   // FUN_14007ea50 map (lowercased name -> record)
		EmoteLimits limits;
		bool loaded = false;
	};

	EmoteState& state()
	{
		static EmoteState s;
		return s;
	}

	// FUN_14007ee30 lowercases A..Z before the lookup (chars in '@'..'[')
	std::string lowerAscii(std::string_view s)
	{
		std::string r(s);
		for (char& c : r)
			if (c > '@' && c < '[') c = static_cast<char>(c + ' ');
		return r;
	}

	// emoteConfig.txt line handler (FUN_14007e650 loop body). Defaults: f1=1.0, f2=f3=0, r=g=b=-1.
	void applyConfigLine(EmoteState& st, const char* line)
	{
		char name[64] = {0};
		float f1 = 1.f, f2 = 0.f, f3 = 0.f;
		int r = -1, g = -1, b = -1;
		int n = std::sscanf(line, "%63s %f %f %f %d %d %d", name, &f1, &f2, &f3, &r, &g, &b);
		if (n <= 1 || name[0] == '/') return;
		if (std::strcmp(name, "factor") == 0) { st.limits.factor = f1; return; }
		if (std::strcmp(name, "jumbo") == 0) { st.limits.jumbo = f1; return; }
		if (std::strcmp(name, "jumbomulti") == 0) { st.limits.jumboMulti = f1; return; }
		if (std::strcmp(name, "jumboaspect") == 0) { st.limits.jumboAspect = f1; return; }
		if (std::strcmp(name, "maxcomment") == 0) { st.limits.maxComment = static_cast<int>(f1); return; }
		if (std::strcmp(name, "maxmessage") == 0) { st.limits.maxMessage = static_cast<int>(f1); return; }
		for (EmoteInfo& rec : st.table)
		{
			if (!rec.name || std::strcmp(rec.name, name) != 0) continue;
			rec.factor = f1;
			if (n > 3) { rec.offsetX = f2; rec.offsetY = f3; }
			if (n > 6)
			{
				rec.color = ax::Color32(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255);
			}
			return;   // GD breaks after the first match
		}
	}

	void buildAndLoad(EmoteState& st)
	{
		// FUN_1400803b0 copies the static table (the 262nd slot is past the real data and is not copied)
		st.table.assign(std::begin(kStaticTable), std::end(kStaticTable));
		// FUN_14007ea50: name map; an alias record maps to the earlier non-alias record with the same id and flipX; first
		// insert per key wins.
		for (const EmoteInfo& rec : st.table)
		{
			if (!rec.name) continue;
			const EmoteInfo* target = &rec;
			if (rec.alias)
			{
				for (const EmoteInfo& other : st.table)
				{
					if (other.name && !other.alias && other.id == rec.id && other.flipX == rec.flipX)
					{
						target = &other;
						break;
					}
				}
			}
			st.byName.emplace(lowerAscii(rec.name), target);
		}
		// emoteConfig.txt (FUN_14007e650): optional, absent file keeps the defaults
		std::string cfg = ax::FileUtils::getInstance()->getStringFromFile("emoteConfig.txt");
		size_t pos = 0;
		while (pos < cfg.size())
		{
			size_t eol = cfg.find('\n', pos);
			if (eol == std::string::npos) eol = cfg.size();
			std::string line = cfg.substr(pos, eol - pos);
			applyConfigLine(st, line.c_str());
			pos = eol + 1;
		}
		st.loaded = true;
	}

	void ensure()
	{
		EmoteState& st = state();
		if (!st.loaded) buildAndLoad(st);
	}
}

namespace EmoteConfig
{
	void load() { ensure(); }
	const std::vector<EmoteInfo>& table() { ensure(); return state().table; }
	const EmoteLimits& limits() { ensure(); return state().limits; }

	const EmoteInfo* findByName(std::string_view name)
	{
		ensure();
		auto& m = state().byName;
		auto it = m.find(lowerAscii(name));
		return it == m.end() ? nullptr : it->second;
	}

	const EmoteInfo* findById(int id)
	{
		ensure();
		for (const EmoteInfo& rec : state().table)
			if (rec.name && rec.id == id) return &rec;
		return nullptr;
	}

	int scan(const std::string& text, std::vector<Token>* out, int maxCount)
	{
		const size_t n = text.size();
		int count = 0;
		if (n == 0 || maxCount <= 0)
			return 0;
		size_t i = 0;
		do
		{
			size_t j = i + 1;
			if (text[i] == ':' && j < n)
			{
				int nameLen = 0;
				do
				{
					const char c = text[j];
					const bool nameChar = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
					if (!nameChar || nameLen > 15)
					{
						if (c == ':' && i + 1 < j)
						{
							if (const EmoteInfo* info = findByName(std::string_view(text).substr(i + 1, j - i - 1)))
							{
								if (out)
									out->push_back({i, j + 1 - i, info});
								++count;
								i = j;
							}
						}
						break;
					}
					++j;
					++nameLen;
				} while (j < n);
			}
			++i;
		} while (i < n && count < maxCount);
		return count;
	}

	int textLength(const std::string& text, int maxCount)
	{
		std::vector<Token> tokens;
		scan(text, &tokens, maxCount);
		int len = 0;
		for (unsigned char c : text)
			if ((c & 0xc0) != 0x80)
				++len;
		for (const Token& t : tokens)
			len += 1 - (int)t.length;
		return len;
	}
}

// FUN_14007ef70: particle_%02d_001.png with the record's colour and flipX; nullptr (released) on a missing frame
EmoteSprite* EmoteSprite::create(const EmoteInfo* info)
{
	if (!info) return nullptr;
	char frame[64];
	std::snprintf(frame, sizeof(frame), "particle_%02d_001.png", info->id);
	auto* sprite = new EmoteSprite();
	if (sprite->initWithSpriteFrameName(frame))
	{
		sprite->_info = info;
		// ccColor3B semantics: colour only, opacity kept (axmol has only Color32)
		sprite->setColor(ax::Color32(info->color.r, info->color.g, info->color.b, sprite->getOpacity()));
		if (info->flipX) sprite->setFlippedX(true);
		sprite->autorelease();
		return sprite;
	}
	delete sprite;
	return nullptr;
}

void EmoteSprite::fitTo(float targetH, float maxW)
{
	const ax::Size cs = getContentSize();
	if (cs.height <= 0.f || !_info)
		return;
	float s = targetH / cs.height;
	if (maxW > 0.f)
	{
		const float f = (targetH * maxW) / cs.width;
		if (f <= s)
			s = f;
	}
	setScale(s * _info->factor);
	const float ox = _info->flipX ? -_info->offsetX : _info->offsetX;
	const float sc = getScale();
	setPosition(getPosition() + ax::Vec2(ox * sc, _info->offsetY * sc));
}

EmoteSprite* EmoteSprite::createByName(std::string_view name)
{
	return create(EmoteConfig::findByName(name));
}

// Smoke: every real emote of the table in a grid, table order (frames exist, flip / colour from the record).
#include "SmokeRegistry.h"
#include "axmol/base/Director.h"
#include "axmol/2d/Layer.h"
#include "axmol/scene/Scene.h"

OD_SMOKE_UI(emo_grid)
{
	auto winSize = ax::Director::getInstance()->getVisibleSize();
	auto layer = ax::LayerColor::create(ax::Color32(24, 24, 48, 255));
	int col = 0, row = 0, missing = 0;
	for (const EmoteInfo& rec : EmoteConfig::table())
	{
		if (!rec.name || rec.id < 213) continue;   // real emotes only (ids 213..361)
		auto spr = EmoteSprite::create(&rec);
		if (!spr)
		{
			missing++;
			continue;
		}
		spr->setScale(0.5f);
		spr->setPosition(ax::Vec2(30.f + col * 56.f, winSize.height - 30.f - row * 56.f));
		layer->addChild(spr);
		if (++col == 16) { col = 0; row++; }
	}
	std::fprintf(stderr, "emo_grid: missing frames=%d\n", missing);
	ax::Director::getInstance()->getRunningScene()->addChild(layer, 1000);
}
