#include "StatsCell.h"

#include <algorithm>

#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

StatsCell* StatsCell::create(const StatsObject& object, int index)
{
	auto cell = new (std::nothrow) StatsCell();
	if (cell && cell->init(object, index))
	{
		cell->autorelease();
		return cell;
	}
	AX_SAFE_DELETE(cell);
	return nullptr;
}

// TableViewCell (356 x CustomListView::getCellHeight(2) = 40): a background layer behind the main layer. CustomListView::loadCell
// case 2 loads the row, then colours the background by index: even rows (161, 88, 44), odd rows (194, 114, 62).
bool StatsCell::init(const StatsObject& object, int index)
{
	if (!Widget::init())
		return false;
	setContentSize({356.f, 40.f});

	_bgColor = LayerColor::create(Color32(0, 0, 0, 0), getContentSize().width, getContentSize().height);
	addChild(_bgColor, -1);
	_layer = Layer::create();
	addChild(_layer);

	loadFromObject(object);
	_bgColor->setColor((index & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255));
	_bgColor->setOpacity(255);
	return true;
}

// StatsCell::loadFromObject (0x14e920): title (at most 200 wide) and value (at most 100 wide), each at most 0.7, title
// anchored left at x 20, value anchored right at x 330, both 1 below the middle
void StatsCell::loadFromObject(const StatsObject& object)
{
	_bgColor->setOpacity(255);
	_layer->removeAllChildrenWithCleanup(true);
	const float height = getContentSize().height;

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), getTitleFromKey(object.key));
	_layer->addChild(title);
	if (title->getContentSize().width > 200.f)
		title->setScale(std::min(1.f, 200.f / title->getContentSize().width));

	auto value = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), std::to_string(object.value));
	_layer->addChild(value);
	if (value->getContentSize().width > 100.f)
		value->setScale(std::min(1.f, 100.f / value->getContentSize().width));

	title->setScale(std::min(title->getScale(), 0.7f));
	value->setScale(std::min(value->getScale(), 0.7f));
	title->setAnchorPoint({0.f, 0.5f});
	value->setAnchorPoint({1.f, 0.5f});
	title->setPosition({20.f, height * 0.5f - 1.f});
	value->setPosition({330.f, height * 0.5f - 1.f});
}

std::string StatsCell::getTitleFromKey(const std::string& key)
{
	static const struct { const char* key; const char* title; } kTitles[] = {
		{"1", "Total Jumps:"},
		{"2", "Total Attempts:"},
		{"3", "Completed Levels:"},
		{"4", "Completed Online Levels:"},
		{"15", "Completed Daily Levels:"},
		{"5", "Completed Demon Levels:"},
		{"6", "Collected Stars:"},
		{"28", "Collected Moons:"},
		{"8", "Collected Secret Coins:"},
		{"12", "Collected User Coins:"},
		{"7", "Completed Map Packs:"},
		{"40", "Completed Gauntlets:"},
		{"9", "Players destroyed:"},
		{"10", "Liked/Disliked Levels:"},
		{"11", "Rated Levels:"},
		{"14", "Total orbs collected:"},
		{"13", "Collected Diamonds:"},
		{"41", "Collected List Rewards:"},
		{"42", "Completed Insane Levels:"},
	};
	for (const auto& t : kTitles)
		if (key == t.key)
			return t.title;
	return key;
}
