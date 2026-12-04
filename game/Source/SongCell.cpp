#include "SongCell.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"
#include "SongInfoLayer.h"
#include "SongObject.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "GameToolbox/getTextureString.h"
#include "fmt/format.h"

USING_NS_AX;

SongCell* SongCell::create(SongObject* song)
{
	auto cell = new (std::nothrow) SongCell();
	if (cell && cell->init(song))
	{
		cell->autorelease();
		return cell;
	}
	AX_SAFE_DELETE(cell);
	return nullptr;
}

// TableViewCell::TableViewCell (0x89ab0): a transparent background layer behind a main layer holding the row
bool SongCell::init(SongObject* song)
{
	if (!Widget::init())
		return false;
	setContentSize({356.f, 60.f});

	_bgColor = LayerColor::create(Color32(0, 0, 0, 0), getContentSize().width, getContentSize().height);
	addChild(_bgColor, -1);
	_layer = Layer::create();
	addChild(_layer);

	loadFromObject(song);
	return true;
}

// CustomListView::loadCell (the song list's cases): the row colour by index parity, opacity 255
void SongCell::updateBGColor(int index)
{
	_bgColor->setColor((index & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255));
	_bgColor->setOpacity(255);
}

// SongCell::loadFromObject (0x14fde0)
void SongCell::loadFromObject(SongObject* song)
{
	_layer->removeAllChildrenWithCleanup(true);
	const float width = getContentSize().width;
	const float height = getContentSize().height;
	const int audioID = _audioID = song->_songID;
	const int artist = LevelTools::getArtistForAudio(audioID);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), LevelTools::getAudioTitle(audioID));
	_layer->addChild(title);
	title->setAnchorPoint({0.f, 0.5f});
	title->setScale(1.f);
	title->setPosition({10.f, height * 0.5f + 10.f});
	if (title->getContentSize().width > 240.f)
		title->setScale(240.f / title->getContentSize().width);
	title->setScale(std::min(title->getScale(), 0.7f));

	auto viewSprite = ButtonSprite::create("View", 50, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"),
	                                       GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto viewButton = MenuItemSpriteExtra::create(viewSprite, [this](Node*) { onClick(); });
	viewButton->setScaleMultiplier(1.5f);
	auto menu = GDMenu::create();
	menu->addChild(viewButton);
	_layer->addChild(menu);
	menu->setPosition({(width - viewSprite->getContentSize().width * 0.5f) - 9.f, height * 0.5f});

	auto byLine = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
	                                      fmt::format("By {}", LevelTools::getNameForArtist(artist)));
	_layer->addChild(byLine);
	byLine->setAnchorPoint({0.f, 0.5f});
	byLine->setScale(1.f);
	byLine->setPosition(title->getPosition() + Vec2(2.f, -21.f));
	if (byLine->getContentSize().width > 140.f)
		byLine->setScale(140.f / byLine->getContentSize().width);
	byLine->setScale(std::min(byLine->getScale(), 0.7f));
}

// SongCell::onClick (0x150200)
void SongCell::onClick()
{
	SongInfoLayer::create(_audioID)->show();
}
