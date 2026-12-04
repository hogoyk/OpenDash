#pragma once
#include <string>

#include "PopupLayer.h"

// GD 2.209 StarInfoPopup (FLAlertLayer alpha 75, GJ_square02 380 x 210), from ProfilePage::onStatInfo: tag 1 (stars)
// -> createFromString (GJUserScore key 55), tag 2 (moons) -> createFromStringMoons (key 56).
class StarInfoPopup : public PopupLayer
{
public:
	// info = the server string, comma separated integers (see the .cpp for the field order)
	static StarInfoPopup* createFromString(const std::string& info);
	static StarInfoPopup* createFromStringMoons(const std::string& info);
	// c1..c6 = the six difficulty counts (c1 = the auto icon), c7 = daily, c8 = gauntlet, c9 = map; platformer selects
	// the "Platformer" title instead of "Classic".
	static StarInfoPopup* create(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, bool platformer);
	bool init(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, bool platformer);
};

// GD 2.209 DemonInfoPopup (FLAlertLayer alpha 75, GJ_square02), from ProfilePage::onStatInfo tag 3 (GJUserScore +0x328; its server
// key is unresolved). c1..c5 = Classic per demon face (7, 8, 6, 9, 10), c6..c10 = Platformer per face, c11 = Weekly, c12 = Gauntlet.
class DemonInfoPopup : public PopupLayer
{
public:
	static DemonInfoPopup* createFromString(const std::string& info);
	static DemonInfoPopup* create(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, int c10,
		int c11, int c12);
	bool init(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, int c10, int c11, int c12);
};
