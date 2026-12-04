#include "SongInfoLayer.h"
#include <axmol/ui/Scale9Sprite.h>

#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "ButtonSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/platform/Application.h"
#include "axmol/platform/Device.h"
#include "GDMenu.h"
#include "axmol/base/Director.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "fmt/format.h"

USING_NS_AX;

// a link with an empty title (the button shows linkTitleForType of its URL's type); an empty URL adds nothing
static void pushLink(std::vector<GJLinkObject>& v, const std::string& url, const std::string& title)
{
	if (url.empty()) return;
	GJLinkObject l;
	l.type = gdlinks::linkTypeForURL(url);
	l.title = title;
	l.url = url;
	v.push_back(std::move(l));
}

// SongInfoLayer::create(int) (0x905d68): an official track - LevelTools' title, artist and URLs, no song id (no music toggles)
SongInfoLayer* SongInfoLayer::create(int soundtrackID)
{
	const int artistID = LevelTools::getArtistForAudio(soundtrackID);
	std::vector<GJLinkObject> song, artist;
	pushLink(song, LevelTools::getURLForAudio(soundtrackID), "");
	pushLink(artist, LevelTools::getNgURLForArtist(artistID), "");
	pushLink(artist, LevelTools::getYtURLForArtist(artistID), "");
	pushLink(artist, LevelTools::getFbURLForArtist(artistID), "");
	return create(LevelTools::getAudioTitle(soundtrackID), LevelTools::getNameForArtist(artistID), song, artist, 0, 0);
}

// SongInfoLayer::create(SongInfoObject*) (0x906478): song + artist links, plus "Chompo YT" / "NCS YT" by nong type
SongInfoLayer* SongInfoLayer::create(const SongInfo& s)
{
	std::vector<GJLinkObject> song = gdlinks::songLinks(s), artist = gdlinks::artistLinks(s);
	if (s.nongType == 2) pushLink(artist, "https://www.youtube.com/@CHOMPOCHOMPO", "Chompo YT");
	else if (s.nongType == 1) pushLink(artist, "https://www.youtube.com/@NoCopyrightSounds", "NCS YT");
	return create(s.songName, s.artistName, song, artist, s.songID, s.nongType);
}

SongInfoLayer* SongInfoLayer::create(const std::string& title, const std::string& artist, const std::vector<GJLinkObject>& songLinks,
									 const std::vector<GJLinkObject>& artistLinks, int songID, int nongType)
{
	auto pRet = new SongInfoLayer();
	if (pRet && pRet->init(title, artist, songLinks, artistLinks, songID, nongType))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// SongInfoLayer::init (Android 2.2091 0x9044e0)
bool SongInfoLayer::init(const std::string& title, const std::string& artist, const std::vector<GJLinkObject>& songLinks,
						 const std::vector<GJLinkObject>& artistLinks, int songID, int nongType)
{
	if (!PopupLayer::init())
		return false;
	_title = title;
	_artist = artist;
	_songID = songID;
	const auto win = Director::getInstance()->getVisibleSize();
	const float top = 140.f + win.height * 0.5f;

	auto bg = ax::ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), {0, 0, 80, 80});
	bg->setContentSize({420.f, 280.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(win / 2);

	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title);
	_mainLayer->addChild(titleLabel, 20);
	titleLabel->setPosition({win.width * 0.5f, top - 16.f});
	GameToolbox::limitLabelWidth(titleLabel, 240.f, 0.6f, 0.2f);

	auto artistLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), artist);
	_mainLayer->addChild(artistLabel, 20);
	artistLabel->setPosition({win.width * 0.5f, top - 37.f});
	GameToolbox::limitLabelWidth(artistLabel, 300.f, 0.55f, 0.2f);

	// the close button's menu (+0x228) at the box's top-left corner + (10, -10), z 10
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); });
	closeBtn->setSizeMult(1.6f);
	_menu = GDMenu::create();
	_menu->addChild(closeBtn);
	_menu->setPosition({-210.f + win.width * 0.5f + 10.f, top - 10.f});
	_mainLayer->addChild(_menu, 10);
	closeBtn->setPosition(Vec2::zero);
	auto toMenu = [this](Vec2 p) { return _menu->convertToNodeSpace(p); };

	// "Song Links" (scale 0.4, (255, 188, 83)) and up to two rows of link buttons; 17 lower with fewer than 4 links
	float shift = songLinks.size() < 4 ? 17.f : 0.f;
	if (!songLinks.empty())
	{
		auto head = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Song Links");
		_mainLayer->addChild(head, 20);
		head->setPosition({win.width * 0.5f, (top - 75.f) - shift});
		head->setScale(0.4f);
		head->setColor({255, 188, 83});
	}
	addLinkRows(songLinks, (top - 102.f) - shift, 2);
	if (!artistLinks.empty())
	{
		shift = artistLinks.size() < 4 ? 17.f : 0.f;
		auto head = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("More By {}", artist));
		_mainLayer->addChild(head, 20);
		head->setPosition({win.width * 0.5f, (top - 165.f) - shift});
		GameToolbox::limitLabelWidth(head, 300.f, 0.4f, 0.3f);
		head->setColor({255, 188, 83});
		addLinkRows(artistLinks, (top - 192.f) - shift, 2);
	}

	// the NCS (nong type 1) / Chompo (2) logo at the box's top-right corner
	if (nongType > 0)
	{
		const bool chompo = nongType == 2;
		if (auto logo = Sprite::createWithSpriteFrameName(chompo ? "chompo_med_001.png" : "ncs_med_001.png"))
		{
			_mainLayer->addChild(logo, 11);
			logo->setPosition({210.f + win.width * 0.5f + (chompo ? -66.f : -62.f), top - 18.f});
		}
	}

	if (_songID > 0)
	{
		// the Menu / Practice music toggles (bottom-left): on when this is GameManager's custom menu / practice song
		auto gm = GameManager::getInstance();
		const Vec2 base{-210.f + win.width * 0.5f + 20.f, -140.f + win.height * 0.5f + 20.f};
		Label* menuLabel = nullptr;
		Label* pracLabel = nullptr;
		auto menuToggle = createToggleButton("Menu", [this](MenuItemToggler*) { onMenuMusic(); }, gm->_menuSongID == _songID, _menu,
											 base, _mainLayer, 0.7f, 0.3f, 80.f, {5.f, 1.f}, "bigFont.fnt", false, &menuLabel);
		auto pracToggle = createToggleButton("Practice", [this](MenuItemToggler*) { onPracticeMusic(); }, gm->_practiceSongID == _songID,
											 _menu, base + Vec2(68.f, 0.f), _mainLayer, 0.7f, 0.3f, 80.f, {5.f, 1.f}, "bigFont.fnt", false,
											 &pracLabel);
		if (!GameStatsManager::musicCustomizerUnlocked())
		{
			// (locked: both greyed (150, 150, 150) and not toggling - The Mechanic's dialog is not ported)
			const Color32 grey(150, 150, 150, 255);
			for (auto* t : {menuToggle, pracToggle})
			{
				t->_dontToggle = true;
				t->activeItem()->getSprite()->setColor(grey);
			}
			if (menuLabel) menuLabel->setColor(grey);
			if (pracLabel) pracLabel->setColor(grey);
		}
		// "SongID: <id>" (bigFont 0.4) at (W/2 + 78, bottom + 20): copies the id (PlatformToolbox::copyToClipboard)
		auto idLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("SongID: {}", _songID));
		idLabel->setScale(0.4f);
		auto idBtn = MenuItemSpriteExtra::create(idLabel, [this](Node*) { Device::setClipboardText(std::to_string(_songID)); });
		fitItemToScaledSprite(idBtn);
		_menu->addChild(idBtn);
		idBtn->setPosition(toMenu({78.f + win.width * 0.5f, -140.f + win.height * 0.5f + 20.f}));
	}
	return true;
}

// SongInfoLayer::addLinkRows (0x903778): at most rows * 3 ButtonSprites (87 wide, scale 0.6, GJ_button_05), three a
// row, 34 apart; tag = the URL's index
void SongInfoLayer::addLinkRows(const std::vector<GJLinkObject>& links, float y, int rows)
{
	const auto win = Director::getInstance()->getVisibleSize();
	const size_t n = std::min(links.size(), (size_t)(rows * 3));
	ax::Vector<Node*> row;
	for (size_t i = 0; i < n; i++)
	{
		auto spr = ButtonSprite::create(links[i].getTitle(), 87, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_05.png"), 27.f);
		const int tag = (int)_linkURLs.size();
		_linkURLs.push_back(links[i].url);
		auto btn = MenuItemSpriteExtra::create(spr, [this, tag](Node*) {
			if (tag >= 0 && tag < (int)_linkURLs.size()) Application::getInstance()->openURL(_linkURLs[tag]);
		});
		btn->setTag(tag);
		_menu->addChild(btn);
		row.pushBack(btn);
		if (row.size() == 3 || i + 1 == n)
		{
			GameToolbox::alignItemsHorizontally(row, 14.f, _menu->convertToNodeSpace({win.width * 0.5f, y - (float)((int)(i / 3) * 34)}));
			row.clear();
		}
	}
}

// SongInfoLayer::onMenuMusic (0x903fc4): this song as the menu music, or off again; the menu music restarts with it
void SongInfoLayer::onMenuMusic()
{
	if (!GameStatsManager::musicCustomizerUnlocked() || _songID < 1) return;
	auto gm = GameManager::getInstance();
	gm->_menuSongID = gm->_menuSongID == _songID ? 0 : _songID;
	gm->restartMenuMusic();
}

// SongInfoLayer::onPracticeMusic (0x90405c): this song as the practice music (togglePracticeMode), or StayInsideMe again
void SongInfoLayer::onPracticeMusic()
{
	if (!GameStatsManager::musicCustomizerUnlocked() || _songID < 1) return;
	auto gm = GameManager::getInstance();
	gm->_practiceSongID = gm->_practiceSongID == _songID ? 0 : _songID;
}

#include "SmokeRegistry.h"
// OPENDASH_SMOKE=ui:songinfo[:<official id>]: an official track's popup, or with no id a custom song with links
OD_SMOKE_UI(songinfo)
{
	if (!arg.empty())
	{
		SongInfoLayer::create(std::atoi(arg.c_str()))->show();
		return;
	}
	SongInfo s;
	s.songID = 467339;
	s.songName = "At the Speed of Light";
	s.artistName = "Dimrain47";
	s.songLinks = "0,1,,https%3A%2F%2Fwww.youtube.com%2Fwatch%3Fv%3Dx;0,4,,https%3A%2F%2Fopen.spotify.com%2Ftrack%2Fx";
	s.artistLinks = "0,2,,https%3A%2F%2Fdimrain47.newgrounds.com;0,3,,https%3A%2F%2Fsoundcloud.com%2Fdimrain47;"
					"0,9,,https%3A%2F%2Fx.com%2Fdimrain47;0,5,,https%3A%2F%2Fdimrain47.bandcamp.com";
	SongInfoLayer::create(s)->show();
}
