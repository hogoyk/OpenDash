#include "ProfilePopups2.h"

#include <cstdlib>
#include <fmt/format.h>
#include <new>
#include <vector>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "LevelInfoLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

namespace
{
// GD string split on ',' (GameToolbox split helper 0x121d40, delimiter "," at 0x70ace8); empty fields are kept and
// read as 0 by atoi, like the decomp's atoi on each element.
std::vector<int> parseCommaInts(const std::string& info)
{
	std::vector<int> out;
	size_t start = 0;
	while (true)
	{
		size_t comma = info.find(',', start);
		out.push_back(std::atoi(info.substr(start, comma == std::string::npos ? std::string::npos : comma - start).c_str()));
		if (comma == std::string::npos)
			break;
		start = comma + 1;
	}
	return out;
}

// GJDifficultySprite::getDifficultyFrame (2.209 0x3a8540): "difficulty_%02d_" + ("btn2_001.png" for mode 1 and
// difficulty 6..10, else "btn_001.png"); difficulty -1 is the auto frame.
Sprite* makeDifficultySprite(int difficulty, int mode)
{
	std::string frame;
	if (difficulty == -1)
	{
		frame = "difficulty_auto_btn_001.png";
	}
	else
	{
		const bool btn2 = mode == 1 && difficulty >= 6 && difficulty <= 10;
		frame = fmt::format("difficulty_{:02}_{}", difficulty, btn2 ? "btn2_001.png" : "btn_001.png");
	}
	return Sprite::createWithSpriteFrameName(frame);
}

Label* goldLabel(const std::string& text)
{
	return Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
}

// FLAlertLayer panel: GJ_square02 at the screen centre, 380 x 210 (CCScale9Sprite, rect 80x80), z -1
ui::Scale9Sprite* addPanel(Node* parent, float hw, float hh)
{
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square02.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({380.f, 210.f});
	parent->addChild(bg, -1);
	bg->setPosition({hw, hh});
	return bg;
}
} // namespace

// StarInfoPopup

// GD StarInfoPopup::createFromString (2.209 0x557c00): fewer than 8 fields -> create(0 x 9, false); else the first
// eight fields, c9 = 0, not platformer.
StarInfoPopup* StarInfoPopup::createFromString(const std::string& info)
{
	const auto f = parseCommaInts(info);
	if (f.size() < 8)
		return create(0, 0, 0, 0, 0, 0, 0, 0, 0, false);
	return create(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], 0, false);
}

// GD StarInfoPopup::createFromStringMoons (2.209 0x557f20): fewer than 7 fields -> create(0 x 9, true); else
// c1..c6 = fields 0..5, c7 = c8 = 0, c9 = field 6, platformer = true.
StarInfoPopup* StarInfoPopup::createFromStringMoons(const std::string& info)
{
	const auto f = parseCommaInts(info);
	if (f.size() < 7)
		return create(0, 0, 0, 0, 0, 0, 0, 0, 0, true);
	return create(f[0], f[1], f[2], f[3], f[4], f[5], 0, 0, f[6], true);
}

// GD StarInfoPopup::create (2.209 0x5581f0)
StarInfoPopup* StarInfoPopup::create(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9,
	bool platformer)
{
	auto ret = new (std::nothrow) StarInfoPopup();
	if (ret && ret->init(c1, c2, c3, c4, c5, c6, c7, c8, c9, platformer))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GD StarInfoPopup::init (2.209 0x558340; body = 2.2081 StarInfoPopup::init)
bool StarInfoPopup::init(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, bool platformer)
{
	if (!PopupLayer::init())
		return false;
	// FLAlertLayer::init(this, 75): the dim alpha is 75 (PopupLayer's default is 106)
	LayerColor::initWithColor(Color32(0, 0, 0, 75));

	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	addPanel(_mainLayer, hw, hh);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// title: "Classic: <c2+c3+c4+c5+c6>" (the auto icon c1 is not in the total)
	const int total = c6 + c5 + c4 + c3 + c2;
	auto title = goldLabel(fmt::format("{}: {}", platformer ? "Platformer" : "Classic", LevelInfoLayer::pointsToString(total)));
	_mainLayer->addChild(title);
	title->setScale(0.7f);
	title->setPosition({hw, (hh + 105.f) - 20.f});

	// six difficulty icons (auto, 1..5), 59 px apart, starting at (hw - 147.5, hh + 25)
	const int values[6] = {c1, c2, c3, c4, c5, c6};
	const Vec2 base(hw - 147.5f, hh + 25.f);
	for (int i = 0; i < 6; i++)
	{
		const Vec2 pos = base + Vec2(i * 59.f, 0.f);
		auto icon = makeDifficultySprite(i == 0 ? -1 : i, 1);
		icon->setScale(0.9f);
		icon->setPosition(pos);
		_mainLayer->addChild(icon);

		auto value = goldLabel(LevelInfoLayer::pointsToString(values[i]));
		_mainLayer->addChild(value);
		value->setScale(0.6f);
		value->setPosition(pos + Vec2(0.f, -40.f));
	}

	// Gauntlet (c8), Daily (c7), Map (c9): one row each when non-zero, 16 px apart, anchored bottom-right
	const Vec2 rowStart((hw + 190.f) - 12.f, (hh - 105.f) + 14.f);
	float rowY = rowStart.y;
	auto row = [&](const char* name, int count) {
		if (count <= 0)
			return;
		auto label = goldLabel(fmt::format("{}: {}", name, LevelInfoLayer::pointsToString(count)));
		_mainLayer->addChild(label);
		label->setScale(0.4f);
		label->setAnchorPoint({1.f, 0.f});
		label->setPosition({rowStart.x, rowY});
		rowY += 16.f;
	};
	row("Gauntlet", c8);
	row("Daily", c7);
	row("Map", c9);

	// "OK" button, at (hw, hh - 105 + 25) in menu space (the menu sits at the origin)
	auto ok = OnlineUI::item(ButtonSprite::create("OK"), [this](Node*) { close(); });
	menu->addChild(ok);
	ok->setPosition({hw, (hh - 105.f) + 25.f});
	return true;
}

// DemonInfoPopup

// GD DemonInfoPopup::createFromString (2.209 0x556d30): fewer than 12 fields -> create(0 x 12); else the 12 fields.
DemonInfoPopup* DemonInfoPopup::createFromString(const std::string& info)
{
	const auto f = parseCommaInts(info);
	if (f.size() < 12)
		return create(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	return create(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11]);
}

// GD DemonInfoPopup::create (2.209 0x557130)
DemonInfoPopup* DemonInfoPopup::create(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9,
	int c10, int c11, int c12)
{
	auto ret = new (std::nothrow) DemonInfoPopup();
	if (ret && ret->init(c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GD DemonInfoPopup::init (2.209 0x5572a0; body = 2.2081 DemonInfoPopup::init)
bool DemonInfoPopup::init(int c1, int c2, int c3, int c4, int c5, int c6, int c7, int c8, int c9, int c10, int c11,
	int c12)
{
	if (!PopupLayer::init())
		return false;
	LayerColor::initWithColor(Color32(0, 0, 0, 75));

	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	addPanel(_mainLayer, hw, hh);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// Classic / Platformer totals, side by side at (hw, hh + 85), 30 px apart
	const int classicTotal = c5 + c4 + c3 + c2 + c1;
	const int platformerTotal = c10 + c9 + c8 + c7 + c6;
	auto classicTitle = goldLabel(fmt::format("Classic: {}", LevelInfoLayer::pointsToString(classicTotal)));
	auto platformerTitle = goldLabel(fmt::format("Platformer: {}", LevelInfoLayer::pointsToString(platformerTotal)));
	for (Label* title : {classicTitle, platformerTitle})
	{
		_mainLayer->addChild(title);
		title->setScale(0.7f);
	}
	OnlineUI::alignItemsHorisontally({classicTitle, platformerTitle}, 30.f, {hw, (hh + 105.f) - 20.f});

	// five demon faces (7, 8, 6, 9, 10), 70 px apart, starting at (hw - 140, hh + 35)
	static const int kFaces[5] = {7, 8, 6, 9, 10};
	const int classicValues[5] = {c1, c2, c3, c4, c5};
	const int platformerValues[5] = {c6, c7, c8, c9, c10};
	const Vec2 base(hw - 140.f, hh + 35.f);
	for (int i = 0; i < 5; i++)
	{
		const Vec2 pos = base + Vec2(i * 70.f, 0.f);
		auto face = Sprite::createWithSpriteFrameName(fmt::format("difficulty_{:02}_btn2_001.png", kFaces[i]));
		face->setScale(1.f);
		face->setPosition(pos);
		_mainLayer->addChild(face);

		auto classicValue = goldLabel(LevelInfoLayer::pointsToString(classicValues[i]));
		_mainLayer->addChild(classicValue);
		classicValue->setScale(0.6f);
		const Vec2 classicPos = pos + Vec2(0.f, -50.f);
		classicValue->setPosition(classicPos);

		// the platformer count sits 26 px below the classic count and is tinted (255, 200, 255)
		auto platformerValue = goldLabel(LevelInfoLayer::pointsToString(platformerValues[i]));
		_mainLayer->addChild(platformerValue);
		platformerValue->setScale(0.6f);
		platformerValue->setPosition(classicValue->getPosition() + Vec2(0.f, -26.f));
		platformerValue->setColor(Color32(255, 200, 255, 255));
	}

	// Gauntlet (c12), Weekly (c11): one row each when non-zero, 16 px apart, anchored bottom-right
	const Vec2 rowStart((hw + 190.f) - 12.f, (hh - 105.f) + 14.f);
	float rowY = rowStart.y;
	auto row = [&](const char* name, int count) {
		if (count <= 0)
			return;
		auto label = goldLabel(fmt::format("{}: {}", name, LevelInfoLayer::pointsToString(count)));
		_mainLayer->addChild(label);
		label->setScale(0.4f);
		label->setAnchorPoint({1.f, 0.f});
		label->setPosition({rowStart.x, rowY});
		rowY += 16.f;
	};
	row("Gauntlet", c12);
	row("Weekly", c11);

	auto ok = OnlineUI::item(ButtonSprite::create("OK"), [this](Node*) { close(); });
	menu->addChild(ok);
	ok->setPosition({hw, (hh - 105.f) + 25.f});
	return true;
}

// Smoke entries (acc_stars / acc_moons / acc_demons): canned server strings in GD's format
#include "SmokeRegistry.h"

OD_SMOKE_UI(acc_stars) { StarInfoPopup::createFromString("2,4,8,13,20,6,3,1")->show(); }
OD_SMOKE_UI(acc_moons) { StarInfoPopup::createFromStringMoons("12,8,15,4,30,2,9")->show(); }
OD_SMOKE_UI(acc_demons) { DemonInfoPopup::createFromString("2,1,0,3,1,4,1,0,2,0,1,3")->show(); }
