#include "MapPackCell.h"

#include <algorithm>
#include <string>

#include <fmt/format.h>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJMapPack.h"
#include "GJSearchObject.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "LevelBrowserLayer.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/scene/Scene.h"
#include "axmol/2d/Transition.h"
#include "axmol/2d/Menu.h"
#include "axmol/ui/ListView.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// GameStatsManager::hasCompletedOnlineLevel (2.2081 0x1de040): the saved copy of the level is completed
	bool hasCompletedLevelID(int levelID)
	{
		auto level = GameLevelManager::getInstance()->getSavedLevel(levelID);
		return level && GameStatsManager::hasCompletedLevel(level);
	}

	// GameStatsManager::hasCompletedMapPack (2.2081 0x1def90): the reward is claimed (kept in OpenDash's GameManager save)
	std::string claimedKey(int packID)
	{
		return "gsm_mpack_" + std::to_string(packID);
	}
	bool hasClaimedMapPack(int packID)
	{
		return GameManager::getInstance()->get<bool>(claimedKey(packID));
	}

	// GJMapPack::completedMaps (2.2081 0x170f90): levels of the pack the player has completed
	int completedMaps(const GJMapPack& pack)
	{
		int n = 0;
		for (int id : pack.levels)
			if (hasCompletedLevelID(id))
				n++;
		return n;
	}

	// CustomListView row colour (the same rows LevelCell / LevelListCell use)
	ui::Widget* makeCell(float w, float h, int row)
	{
		auto cell = ui::Widget::create();
		cell->setContentSize({w, h});
		Color32 bg = (row & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255);
		cell->addChild(LayerColor::create(bg, w, h), -1);
		return cell;
	}
}

// MapPackCell::loadFromMapPack (2.2081 0xb1c60): cell-local positions, the decomp's W*0.5 / H*0.5 offsets as written
ui::Widget* MapPackCell::create(const std::shared_ptr<GJMapPack>& packPtr, float w, float h, int row)
{
	const GJMapPack pack = *packPtr;
	auto cell = makeCell(w, h, row);
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const bool claimed = hasClaimedMapPack(pack.packID);
	const int done = completedMaps(pack);
	const int total = (int)pack.levels.size();

	// difficulty face (difficulty_%02d_btn_001, auto for 0), scale 1.1, z 2
	auto face = Sprite::createWithSpriteFrameName(pack.difficulty != 0
		? fmt::format("difficulty_{:02d}_btn_001.png", pack.difficulty)
		: std::string("difficulty_auto_btn_001.png"));
	const Vec2 facePos(31.f, h * 0.5f);
	if (face)
	{
		face->setPosition(facePos);
		face->setScale(1.1f);
		cell->addChild(face, 2);
	}

	// name (bigFont, nameColor from key 8), width limited to 205
	auto name = Label::createWithBMFont(bigFont, pack.name);
	name->setColor(Color32(pack.nameColor[0], pack.nameColor[1], pack.nameColor[2]));
	name->setPosition({w * 0.5f - 14.f - 2.f, h * 0.5f + 30.f});
	GameToolbox::limitLabelWidth(name, 205.f, 1.f, 0.f);
	cell->addChild(name);

	// "View" button (sizeMult 1.5), replaced by the claim button once every level is completed (onClaimReward 0xb28a0)
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	cell->addChild(menu, 3);
	// ButtonSprite::create("View", 50, 0, 0.6, false, "bigFont.fnt", "GJ_button_01.png", 50) (2.209 0x14c230)
	auto viewSpr = ButtonSprite::create("View", 50, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 50.f);
	const float viewX = w - viewSpr->getContentSize().width * 0.5f - 9.f;
	const float rowY = h * 0.5f;
	auto view = OnlineUI::item(viewSpr, [levelsStr = pack.levelsStr](Node*) {
		// onClick (0xb2780): the pack's levels as a type 10 search
		auto search = GJSearchObject::create(kGJSearchTypeMapPackOnClick, levelsStr);
		Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
	});
	view->setSizeMult(1.5f);
	menu->addChild(view);
	view->setPosition({viewX, rowY});

	// progress track (black at opacity 125, scale 0.6 x 0.8) at (W/2 - 14, H/2 - 2), z 3
	const float trackX = w * 0.5f - 14.f, trackY = h * 0.5f - 2.f;
	auto track = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	if (track)
	{
		track->setColor({0, 0, 0});
		track->setOpacity(125);
		track->setScaleX(0.6f);
		track->setScaleY(0.8f);
		track->setPosition({trackX, trackY});
		cell->addChild(track, 3);

		// fill: scale 0.985 x 0.83, anchor (0, 0.5), barColor, clipped to done / total (z 1 in the track)
		auto fill = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
		if (fill)
		{
			track->addChild(fill, 1);
			fill->setAnchorPoint({0.f, 0.5f});
			fill->setScaleX(0.985f);
			fill->setScaleY(0.83f);
			fill->setColor({pack.barColor[0], pack.barColor[1], pack.barColor[2]});
			const float fw = fill->getContentSize().width, fh = fill->getContentSize().height;
			fill->setPosition({(fw - fw * 0.985f) * 0.5f, track->getContentSize().height * 0.5f});
			const float frac = total > 0 ? std::min(1.f, (float)done / (float)total) : 0.f;
			fill->setTextureRect(Rect(0.f, 0.f, fw * frac, fh));
		}
	}

	// "done/total" (bigFont, scale 0.5) at the track, z 4
	auto count = Label::createWithBMFont(bigFont, fmt::format("{}/{}", done, total));
	count->setScale(0.5f);
	count->setPosition({trackX, trackY});
	cell->addChild(count, 4);

	// claimable: every level done and not claimed yet (the reward button takes the view button's place)
	if (!claimed && total <= done)
	{
		view->setVisible(false);
		view->setEnabled(false);
		if (auto rewardSpr = Sprite::createWithSpriteFrameName("GJ_rewardBtn_001.png"))
		{
			auto reward = OnlineUI::item(rewardSpr, [packID = pack.packID, cell, facePos, view](Node* sender) {
				// onClaimReward (0xb28a0): the claim is stored, the reward button goes and the completes mark shows
				GameManager::getInstance()->set<bool>(claimedKey(packID), true);
				GameManager::getInstance()->save();
				sender->setVisible(false);
				if (auto item = dynamic_cast<ax::MenuItem*>(sender)) item->setEnabled(false);
				view->setVisible(false);
				if (auto done = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png"))
				{
					done->setPosition(facePos + Vec2(86.f, 1.f));
					cell->addChild(done, 5);
				}
			});
			reward->setSizeMult(1.5f);
			menu->addChild(reward);
			reward->setPosition({viewX, rowY});
		}
	}

	// stars / coins (GJ_starsIcon / GJ_coinsIcon at y H/2 - 30, scale 0.7), 40 either side of centre when both; gold
	// when claimed
	const bool hasStars = pack.stars > 0, hasCoins = pack.coins > 0;
	const bool both = hasStars && hasCoins;
	const float rewardY = h * 0.5f - 30.f;
	auto addReward = [&](const char* icon, int value, float x, float labelOffset) {
		auto spr = Sprite::createWithSpriteFrameName(icon);
		if (!spr)
			return;
		spr->setPosition({x, rewardY});
		cell->addChild(spr, 2);
		auto label = Label::createWithBMFont(bigFont, fmt::format("{}", value));
		label->setAnchorPoint({1.f, 0.5f});
		label->setScale(0.7f);
		label->setPosition(spr->getPosition() + Vec2(labelOffset, 0.f));
		if (claimed)
			label->setColor(Color32(255, 255, 50));
		cell->addChild(label, 1);
	};
	if (hasStars)
		addReward("GJ_starsIcon_001.png", pack.stars, w * 0.5f - 4.f - (both ? 40.f : 0.f), -17.f);
	if (hasCoins)
		addReward("GJ_coinsIcon_001.png", pack.coins, w * 0.5f - 4.f + (both ? 40.f : 0.f), -19.f);

	// claimed: the completes mark at the face + (86, 1) (z 5)
	if (claimed)
	{
		if (auto doneSpr = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png"))
		{
			doneSpr->setPosition(facePos + Vec2(86.f, 1.f));
			cell->addChild(doneSpr, 5);
		}
	}
	return cell;
}
