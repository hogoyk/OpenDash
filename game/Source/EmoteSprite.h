#pragma once

#include <string_view>
#include <vector>

#include "axmol/2d/Sprite.h"
#include "axmol/base/Types.h"

// GD 2.209 emote table: static array at RVA 0x6fa7d0 (261 records x 0x30), loaded by FUN_14007e650 with the emoteConfig.txt overrides.
// Record (FUN_14007ef70, FUN_14007f090): +0 name, +8 id (213..361), +0xc factor, +0x10/+0x14 offset, +0x18 rgb, +0x1b alias flag, +0x28 flipX
struct EmoteInfo
{
	const char* name = nullptr;
	int id = 0;
	float factor = 1.f;
	float offsetX = 0.f;
	float offsetY = 0.f;
	ax::Color32 color{255, 255, 255, 255};
	bool alias = false;
	bool flipX = false;
};

// Emote config limits (FUN_14007e650 globals). Defaults written at the top of FUN_14007e650:
// factor 1.0, jumbo 2.0, jumbomulti 1.4, jumboaspect 1.1, maxmessage 10, maxcomment 5.
struct EmoteLimits
{
	float factor = 1.f;        // DAT_1408f9390 ("factor")
	float jumbo = 2.f;         // DAT_1408f939c ("jumbo")
	float jumboMulti = 1.4f;   // DAT_1408f9398 ("jumbomulti")
	float jumboAspect = 1.1f;  // DAT_1408f93a0 ("jumboaspect")
	int maxMessage = 10;       // DAT_1408f9394 ("maxmessage"), message text limit in emotes
	int maxComment = 5;        // DAT_1408f93a4 ("maxcomment"), comment text limit in emotes
};

namespace EmoteConfig
{
	// Builds the table + name map and applies emoteConfig.txt once (FUN_14007ea50 + FUN_14007e650). Lazy: every
	// accessor calls it.
	void load();
	const std::vector<EmoteInfo>& table();          // the 261 records in table order (separators included)
	const EmoteLimits& limits();
	// ":name:" lookup (FUN_14007ee30): the name is lowercased first, exact match; nullptr when unknown.
	const EmoteInfo* findByName(std::string_view name);
	// First real record with this particle id (213..361); nullptr when none.
	const EmoteInfo* findById(int id);

	// One ":name:" token found by scan(): byte offset of the opening ':', byte length including both colons.
	struct Token
	{
		size_t start;
		size_t length;
		const EmoteInfo* info;
	};
	// FUN_14007f840: scans for ":name:" tokens (1..16 chars of [a-zA-Z0-9_], known to findByName), at most maxCount, left to
	// right. A failed candidate lets its closing ':' open the next one.
	int scan(const std::string& text, std::vector<Token>* out, int maxCount);
	// FUN_14007faa0: the text length GD checks against limits: UTF-8 code points, each of the first maxCount
	// emote tokens counting as one character.
	int textLength(const std::string& text, int maxCount);
}

// GD EmoteSprite (FUN_14007ef70 @0x7ef70): a CCSprite of frame "particle_%02d_001.png" with the record's colour and
// flipX. Returns nullptr (and releases itself) when the frame is missing, exactly like GD.
class EmoteSprite : public ax::Sprite
{
public:
	static EmoteSprite* create(const EmoteInfo* info);   // autoreleased, nullptr on missing frame
	static EmoteSprite* createByName(std::string_view name);
	const EmoteInfo* getInfo() const { return _info; }
	// FUN_14007f090(sprite, targetH, maxW): scale to targetH (capped by maxW when > 0) times the record factor,
	// then shift by the record offset (X negated when flipped) times the new scale.
	void fitTo(float targetH, float maxW = 0.f);

private:
	const EmoteInfo* _info = nullptr;
};
