#pragma once

#include <string>

#include "PopupLayer.h"
#include "GJUserScore.h"

// GD's "My Socials" popup (2.209 FUN_140558ba0; 240 x 100): one button per non-empty social link, opening it.
class MyStuffPopup : public PopupLayer
{
public:
	static MyStuffPopup* create(const GJUserScore& score);
	bool init(const GJUserScore& score);

	// FUN_14054c470 (2.209 RVA 0x54c470): kind 0 YouTube ("/channel/" for a 24-char "UC..." id, else "/@"), 1 Twitter,
	// 2 Twitch, 3 Instagram, 4 TikTok; empty when the user has none.
	static std::string socialURL(const GJUserScore& score, int kind);

private:
	GJUserScore _score;
};
