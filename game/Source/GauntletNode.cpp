#include "GauntletNode.h"

#include <fmt/format.h>

#include "GJChestSprite.h"
#include "GameStatsManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	// generateNode's per-id look (2.209 0x2fe940 switch, cases 1..62): fill colour (lo(pw), hi(pw), pb), label colour
	// (lo(qw), hi(qw), qb), name scale (fVar25), island offset (fVar24). lo() is the red channel (word at rsp+0x34).
	struct Look
	{
		unsigned short pw, qw;
		unsigned char pb, qb;
		float scale, off;
	};

	// default (any id not listed, including 0 and > 62): white colours, scale 0.7, offset 0
	const Look kDefaultLook = {0xffff, 0xffff, 0xff, 0xff, 0.7f, 0.f};

	const Look kLooks[63] = {
		kDefaultLook,                                                 // 0
		{0x64ff, 0xc8ff, 0x00, 0x00, 0.7f, 0.f},                      // 1 Fire
		{0x7d00, 0xff96, 0xff, 0xff, 0.7f, 0.f},                      // 2 Ice
		{0xaf00, 0xff64, 0x00, 0x32, 0.62f, 0.f},                     // 3 Poison
		{0x0064, 0x32dc, 0xc8, 0xff, 0.62f, 0.f},                     // 4 Shadow
		{0x00c8, 0x5aff, 0x00, 0x00, 0.7f, 0.f},                      // 5 Lava
		{0x644b, 0xffff, 0xff, 0xff, 0.7f, 0.f},                      // 6 Bonus
		{0x6464, 0x19ff, 0x64, 0x19, 0.7f, 0.f},                      // 7 Chaos
		{0x3232, 0x19ff, 0x32, 0x19, 0.7f, 0.f},                      // 8 Demon
		{0x6400, 0xff00, 0xff, 0xff, 0.7f, 0.f},                      // 9 Time
		{0x32ff, 0xc8ff, 0x96, 0xff, 0.6f, 0.f},                      // 10 Crystal
		{0x3200, 0xff32, 0x7d, 0xff, 0.7f, 0.f},                      // 11 Magic
		{0x6496, 0xc8ff, 0x00, 0x32, 0.7f, 0.f},                      // 12 Spike
		{0x4b00, 0xff32, 0x00, 0x00, 0.55f, 0.f},                     // 13 Monster
		{0x4b64, 0x19ff, 0x32, 0x19, 0.7f, 0.f},                      // 14 Doom
		{0x3232, 0x19ff, 0x32, 0x19, 0.7f, 0.f},                      // 15 Death
		{0x6400, 0xff32, 0x00, 0x00, 0.7f, 2.f},                      // 16 Forest
		{0x6496, 0xc8ff, 0x00, 0x32, 0.7f, 1.f},                      // 17 Rune
		{0x005f, 0x7dff, 0xb9, 0xff, 0.7f, 0.f},                      // 18 Force
		{0x4b00, 0xc800, 0x4b, 0xc8, 0.7f, -2.f},                     // 19 Spooky
		{0x006e, 0x4bff, 0x00, 0x00, 0.7f, 3.f},                      // 20 Dragon
		{0x7d32, 0xff64, 0xff, 0xff, 0.7f, 3.f},                      // 21 Water
		{0x2c24, 0xffff, 0x30, 0x6e, 0.55f, 0.f},                     // 22 Haunted
		{0x5a5a, 0xffa0, 0x50, 0x0d, 0.7f, 0.f},                      // 23 Acid
		{0x3e23, 0xf48f, 0x3d, 0xff, 0.7f, 0.f},                      // 24 Witch
		{0x2c3d, 0xe6ff, 0x28, 0xaa, 0.7f, 2.f},                      // 25 Power
		{0x235a, 0x96ff, 0x3c, 0xff, 0.7f, 0.f},                      // 26 Potion
		{0x2835, 0xb4ff, 0x68, 0x72, 0.7f, 0.f},                      // 27 Snake
		{0x1953, 0xff00, 0x60, 0x00, 0.7f, 0.f},                      // 28 Toxic
		{0x1e47, 0x82ff, 0x00, 0x00, 0.48f, 3.f},                     // 29 Halloween
		{0x372d, 0xdcff, 0x2d, 0x00, 0.55f, 3.f},                     // 30 Treasure
		{0x3200, 0xffff, 0x50, 0xff, 0.7f, 0.f},                      // 31 Ghost
		{0x2532, 0x60aa, 0x3f, 0xff, 0.7f, 0.f},                      // 32 Spider
		{0x4600, 0xe619, 0x7d, 0xff, 0.7f, 2.f},                      // 33 Gem
		{0x004c, 0x8cff, 0x4c, 0x00, 0.6f, 6.f},                      // 34 Inferno
		{0x1c32, 0xff00, 0x69, 0xff, 0.7f, 5.f},                      // 35 Portal
		{0x005e, 0xff7c, 0x96, 0x00, 0.55f, -4.f},                    // 36 Strange
		{0x643c, 0xffd9, 0x00, 0x00, 0.6f, 0.f},                      // 37 Fantasy
		{0x9100, 0xffff, 0xff, 0xff, 0.5f, 0.f},                      // 38 Christmas
		{0x3775, 0xffff, 0x00, 0xff, 0.55f, 0.f},                     // 39 Surprise
		{0x3219, 0xffff, 0x00, 0x00, 0.6f, 0.f},                      // 40 Mystery
		{0x004c, 0xff00, 0x32, 0x00, 0.7f, 0.f},                      // 41 Cursed
		{0x3232, 0xff00, 0x32, 0xff, 0.7f, 0.f},                      // 42 Cyborg
		{0x6400, 0xffff, 0xff, 0xff, 0.7f, -2.f},                     // 43 Castle
		{0x3200, 0xfe8e, 0x32, 0xb2, 0.7f, 0.f},                      // 44 Grave
		{0x4700, 0xffff, 0x00, 0xa0, 0.7f, 0.f},                      // 45 Temple
		{0x6623, 0xffff, 0xd2, 0xff, 0.7f, 0.f},                      // 46 World
		{0x2740, 0xbdf7, 0x4d, 0xff, 0.7f, 0.f},                      // 47 Galaxy
		{0x1c1c, 0xff00, 0x4e, 0xff, 0.7f, 0.f},                      // 48 Universe
		{0x291a, 0xff96, 0x46, 0xff, 0.7f, 0.f},                      // 49 Discord
		{0x0645, 0xaaff, 0x45, 0xf4, 0.7f, 0.f},                      // 50 Split
		{0x3d18, 0xff1e, 0x46, 0xff, 0.7f, 0.f},                      // 51 NCS I
		{0x2240, 0xafff, 0x44, 0xff, 0.7f, 0.f},                      // 52 NCS II
		{0x341c, 0xff32, 0x42, 0xff, 0.7f, 0.f},                      // 53 Space
		{0x2d37, 0xc8ff, 0x2d, 0x00, 0.7f, 0.f},                      // 54 Cosmos
		{0x5693, 0xd7ff, 0x13, 0x00, 0.7f, 0.f},                      // 55 Random
		{0x3234, 0xff00, 0x69, 0xff, 0.7f, 0.f},                      // 56 Chance
		{0x4c25, 0xff7e, 0x25, 0x00, 0.7f, 0.f},                      // 57 Future
		{0x1c24, 0xbec8, 0x39, 0xff, 0.7f, 0.f},                      // 58 Utopia
		{0x323f, 0xffff, 0x2a, 0xdc, 0.7f, 0.f},                      // 59 Cinema
		{0x308c, 0xaaff, 0x5c, 0xff, 0.7f, 0.f},                      // 60 Love
		{0x4141, 0xffff, 0x41, 0xff, 0.7f, 0.f},                      // 61 Duality
		{0x2317, 0xe119, 0x3c, 0xff, 0.7f, 0.f},                      // 62 Paradox
	};

	const Look& lookFor(int id)
	{
		return (id >= 1 && id <= 62) ? kLooks[id] : kLooks[0];
	}

	Color32 channels(unsigned short word, unsigned char third)
	{
		return Color32((uint8_t)(word & 0xff), (uint8_t)(word >> 8), third, 255);
	}

	// GameStatsManager::isSpecialChestUnlocked(getGauntletRewardKey(id))
	bool specialChestUnlocked(int id)
	{
		return GameStatsManager::isSpecialChestUnlocked(GameStatsManager::gauntletRewardKey(id));
	}

	// the shadow every label and sprite gets: black, opacity 60, z 1, offset (2, -3) from its owner
	template <typename T>
	void addShadow(ax::Node* parent, T* owner, T* shadow)
	{
		parent->addChild(shadow, 1);
		shadow->setScale(owner->getScale());
		shadow->setPosition(owner->getPosition() + Vec2(2.f, -3.f));
		shadow->setColor({0, 0, 0});
		shadow->setOpacity(60);
	}
}

GauntletNode* GauntletNode::create(const GauntletPack& pack)
{
	auto ret = new (std::nothrow) GauntletNode();
	if (ret && ret->init(pack))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// GauntletNode::nameForType (2.209 0x301970); other ids are "Unknown"
std::string GauntletNode::nameForType(int type)
{
	static const char* kNames[] = {
		"", "Fire", "Ice", "Poison", "Shadow", "Lava", "Bonus", "Chaos", "Demon", "Time", "Crystal", "Magic",
		"Spike", "Monster", "Doom", "Death", "Forest", "Rune", "Force", "Spooky", "Dragon", "Water", "Haunted",
		"Acid", "Witch", "Power", "Potion", "Snake", "Toxic", "Halloween", "Treasure", "Ghost", "Spider", "Gem",
		"Inferno", "Portal", "Strange", "Fantasy", "Christmas", "Surprise", "Mystery", "Cursed", "Cyborg", "Castle",
		"Grave", "Temple", "World", "Galaxy", "Universe", "Discord", "Split", "NCS I", "NCS II", "Space", "Cosmos",
		"Random", "Chance", "Future", "Utopia", "Cinema", "Love", "Duality", "Paradox",
	};
	if (type < 1 || type >= (int)(sizeof(kNames) / sizeof(kNames[0])))
		return "Unknown";
	return kNames[type];
}

// GauntletNode::frameForType (2.209 0x3005f0); ids without art (incl. 1) use the Fire island
std::string GauntletNode::frameForType(int type)
{
	switch (type)
	{
	case 2: return "island_ice_001.png";
	case 3: return "island_poison_001.png";
	case 4: return "island_shadow_001.png";
	case 5: return "island_lava_001.png";
	case 6: return "island_bonus_001.png";
	case 7: return "island_chaos_001.png";
	case 8: return "island_demon_001.png";
	case 9: return "island_time_001.png";
	case 10: return "island_crystal_001.png";
	case 11: return "island_magic_001.png";
	case 12: return "island_spike_001.png";
	case 13: return "island_monster_001.png";
	case 14: return "island_doom_001.png";
	case 15: return "island_death_001.png";
	case 51: return "island_ncs01_001.png";
	case 52: return "island_ncs02_001.png";
	case 53: return "island_space_001.png";
	case 54: return "island_cosmos_001.png";
	case 55: return "island_random_001.png";
	case 56: return "island_chance_001.png";
	case 57: return "island_future_001.png";
	case 58: return "island_utopia_001.png";
	case 59: return "island_cinema_001.png";
	case 60: return "island_love_001.png";
	case 61: return "island_duality_001.png";
	case 62: return "island_paradox_001.png";
	default:
		if (type >= 16 && type <= 50)
			return fmt::format("island_new{:02}_001.png", type - 15);
		return "island_fire_001.png";
	}
}

// GJMapPack::completedMaps (2.209 0x2698a0): each pack level with "c_<id>" recorded counts once
int GauntletNode::completedMaps(const GauntletPack& pack)
{
	int count = 0;
	for (int levelID : pack.levels)
		if (GameStatsManager::hasCompletedKey("c_" + std::to_string(levelID)))
			count++;
	return count;
}

bool GauntletNode::init(const GauntletPack& pack)
{
	if (!Node::init())
		return false;
	_pack = pack;
	generateNode();
	return true;
}

// the lock state flips the whole tile: GD's unlock flows call generateNode again on the same node
void GauntletNode::setLocked(bool locked)
{
	_locked = locked;
	removeAllChildrenWithCleanup(true);
	generateNode();
}

// GauntletNode::generateNode (2.209 0x2fe940)
void GauntletNode::generateNode()
{
	removeAllChildrenWithCleanup(true);
	if (_pack.id == 0)
		return;

	const int id = _pack.id;
	const Look& look = lookFor(id);
	const Color32 fill = channels(look.pw, look.pb);      // the square (+0x153)
	const Color32 text = channels(look.qw, look.qb);      // the name / "Gauntlet" labels (+0x150)
	const float scale = look.scale;                       // fVar25: the name label scale
	const float off = look.off;                           // fVar24: the island art offset
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");

	auto square = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_squareB_01.png"), Rect(0.f, 0.f, 86.f, 86.f));
	if (square)
	{
		square->setContentSize({110.f, 234.f});
		square->setColor(fill);
		square->setOpacity(255);
		addChild(square, -1);
	}

	// containerA (+0x140): island / count or lock; containerB (+0x148): the completed reward, starts hidden
	auto contentA = Node::create();
	addChild(contentA, 1);
	auto contentB = Node::create();
	addChild(contentB, 2);
	contentB->setVisible(false);

	auto name = Label::createWithBMFont(bigFont, nameForType(id));
	addChild(name, 2);
	GameToolbox::limitLabelWidth(name, 75.f, scale, 0.f);
	name->setPosition({0.f, 94.f});
	name->setColor(text);

	auto gauntlet = Label::createWithBMFont(bigFont, "Gauntlet");
	addChild(gauntlet, 2);
	gauntlet->setScale(0.45f);
	gauntlet->setPosition(name->getPosition() + Vec2(0.f, -19.f));
	gauntlet->setColor(text);

	auto nameShadow = Label::createWithBMFont(bigFont, nameForType(id));
	addShadow<Label>(this, name, nameShadow);
	auto gauntletShadow = Label::createWithBMFont(bigFont, "Gauntlet");
	addShadow<Label>(this, gauntlet, gauntletShadow);

	if (_locked)
	{
		square->setColor({0x50, 0x50, 0x50});
		name->setColor({0xaf, 0xaf, 0xaf});
		gauntlet->setColor({0xaf, 0xaf, 0xaf});

		auto lock = Sprite::createWithSpriteFrameName("GJ_lockGray_001.png");
		lock->setScale(1.75f);
		contentA->addChild(lock, 2);
		lock->setPosition({0.f, off + 16.f});

		auto unlock = Sprite::createWithSpriteFrameName("GJ_unlockBtn_001.png");
		contentA->addChild(unlock, 2);
		unlock->setPosition({0.f, -41.f});

		auto ad = Sprite::createWithSpriteFrameName("GJ_adVideoBtn_001.png");
		contentA->addChild(ad, 2);
		ad->setPosition(unlock->getPosition() + Vec2(0.f, -31.f));

		auto viewAd = Label::createWithBMFont(bigFont, "View Ad");
		viewAd->setScale(0.3f);
		viewAd->setColor({0x87, 0x87, 0x87});
		contentA->addChild(viewAd, 2);
		viewAd->setPosition(ad->getPosition() + Vec2(0.f, -25.f));
		return;
	}

	auto frame = Sprite::createWithSpriteFrameName(frameForType(id));
	contentA->addChild(frame, 2);
	frame->setPosition({0.f, off + 16.f});

	auto frameCopy = Sprite::createWithSpriteFrameName(frameForType(id));
	contentA->addChild(frameCopy, 1);
	frameCopy->setPosition(frame->getPosition() + Vec2(0.f, -10.f));
	frameCopy->setScaleY(1.2f);
	frameCopy->setColor({0, 0, 0});
	frameCopy->setOpacity(50);

	const int completed = completedMaps(_pack);
	auto count = Label::createWithBMFont(bigFont, fmt::format("{}/5", completed));
	contentA->addChild(count, 2);
	count->setScale(0.4f);
	count->setPosition(frame->getPosition() + Vec2(0.f, -40.f - off));
	auto countShadow = Label::createWithBMFont(bigFont, fmt::format("{}/5", completed));
	addShadow<Label>(contentA, count, countShadow);

	const bool hasLevels = !_pack.levels.empty();
	const bool complete = hasLevels && completed >= (int)_pack.levels.size();
	if (!complete)
	{
		auto reward = Label::createWithBMFont(goldFont, "Reward");
		reward->setScale(0.45f);
		contentA->addChild(reward, 2);
		reward->setPosition({0.f, -47.f});
		auto rewardShadow = Label::createWithBMFont(goldFont, "Reward");
		addShadow<Label>(contentA, reward, rewardShadow);

		// chest scale 0.4: the compiler left the count's value in the register (2.209 0x3000fe: xmm7)
		auto chest = GJChestSprite::create(2);
		contentA->addChild(chest, 2);
		chest->setScale(0.4f);
		chest->setPosition({0.f, reward->getPositionY() - 31.5f});
		auto chestShadow = GJChestSprite::create(2);
		addShadow<Sprite>(contentA, chest, chestShadow);
		chestShadow->getChildren().at(0)->setColor({0, 0, 0});
		chestShadow->getChildren().at(0)->setOpacity(60);
		return;
	}

	auto icon = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
	addChild(icon, 5);
	icon->setScale(1.1f);
	icon->setPosition({0.f, -72.f});
	auto iconShadow = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
	addShadow<Sprite>(this, icon, iconShadow);
	iconShadow->setScale(1.1f);

	if (specialChestUnlocked(id))
		return;

	// the chest is still to be claimed: containerB shows the reward instead
	contentA->setVisible(false);
	contentB->setVisible(true);
	auto reward = Label::createWithBMFont(goldFont, "Reward");
	reward->setScale(0.65f);
	contentB->addChild(reward, 2);
	reward->setPosition({0.f, 43.f});
	auto rewardShadow = Label::createWithBMFont(goldFont, "Reward");
	addShadow<Label>(contentB, reward, rewardShadow);

	auto chest = GJChestSprite::create(2);
	contentB->addChild(chest, 2);
	chest->setScale(0.6f);
	chest->setPosition({0.f, reward->getPositionY() - 46.f});
	auto chestShadow = GJChestSprite::create(2);
	addShadow<Sprite>(contentB, chest, chestShadow);
	chestShadow->getChildren().at(0)->setColor({0, 0, 0});
	chestShadow->getChildren().at(0)->setOpacity(60);
}
