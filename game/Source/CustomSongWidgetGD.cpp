// CustomSongWidget as 2.2091 creates it with its flags (CustomSongLayer, the song list cells, the music library rows,
// the editor's level settings). LevelInfoLayer keeps the create(songID, officialID) flavour in CustomSongWidget.cpp.
#include "CustomSongWidget.h"

#include <cmath>
#include <cstdio>
#include <fmt/printf.h>

#include "AlertLayer.h"
#include "BackgroundMusic.h"
#include "ButtonSprite.h"
#include "GameManager.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "MusicDownloadManager.h"
#include "OnlineUI.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	void setFrame(MenuItemSpriteExtra* item, const char* frame)
	{
		if (auto spr = dynamic_cast<Sprite*>(item->m_pSprite))
			if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(frame)) spr->setSpriteFrame(f);
	}

	Vec2 scaledSize(Node* n) { return Vec2(n->getContentSize().width * n->getScaleX(), n->getContentSize().height * n->getScaleY()); }
}

// 0x169060
CustomSongWidget* CustomSongWidget::create(int songID, CustomSongDelegate* delegate, bool showSongSelect, bool showPlayMusic, bool showDownload,
										   bool isRobtopSong, bool hideBackground, bool isMusicLibrary, int noSelect, bool showFavourite, bool unk209b)
{
	auto ret = new (std::nothrow) CustomSongWidget();
	if (ret && ret->initGD(songID, delegate, showSongSelect, showPlayMusic, showDownload, isRobtopSong, hideBackground, isMusicLibrary, noSelect,
						   showFavourite, unk209b))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// init 0x1692e0
bool CustomSongWidget::initGD(int songID, CustomSongDelegate* delegate, bool showSongSelect, bool showPlayMusic, bool showDownload, bool isRobtopSong,
							  bool hideBackground, bool isMusicLibrary, int noSelect, bool showFavourite, bool unk209b)
{
	if (!Node::init())
		return false;
	_gd = true;
	m_firstRun = false;
	_songID = songID;
	_songDelegate = delegate;
	_showSelect = showSongSelect;
	_showPlay = showPlayMusic;
	_isRobtopSong = isRobtopSong;
	_showDownload = showDownload;
	_library = isMusicLibrary;
	_favourite = showFavourite && isMusicLibrary;
	if (noSelect == 1)
		_showSelect = false;
	// unk209b: the song usage button (statInfoIcon, SongUsagePopup) - not ported
	(void)unk209b;
	auto mdm = MusicDownloadManager::getInstance();
	// SongInfoObject::create(id) 0x4941e0: the stored / library object, else "Unknown" with +0x1d8 set
	_unknown = songID > 0 && !isRobtopSong && mdm->getSongInfoObject(songID) == nullptr;

	const float w = _library ? 320.f : 300.f, h = _library ? 50.f : 90.f;
	_size = Size(w, h);
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setOpacity(255);
	bg->setContentSize(_size);
	addChild(bg, -2);
	if (hideBackground)
		bg->setVisible(false);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	addChild(_menu);

	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Song Title");
	_artist = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Artist Name");
	_songIDLabel = Label::createWithBMFont(GameToolbox::getTextureString(_library ? "chatFont.fnt" : "bigFont.fnt"), "Song ID");
	_error = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Error");
	_error->setColor({255, 50, 25});
	_error->setVisible(false);
	addChild(_title);
	if (!_library)
		addChild(_artist);
	addChild(_songIDLabel);
	addChild(_error, 2);

	const float btnScale = _library ? 0.72f : 1.f;
	auto frameBtn = [&](const char* frame, float scale, std::function<void(Node*)> cb) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		spr->setScale(scale);
		auto item = OnlineUI::item(spr, std::move(cb));
		_menu->addChild(item);
		item->setSizeMult(1.1f);
		return item;
	};
	_downloadBtn = frameBtn("GJ_downloadBtn_001.png", btnScale, [this](Node*) { onDownloadGD(); });
	// 0x16b650: cancel
	_cancelBtn = frameBtn("GJ_cancelDownloadBtn_001.png", btnScale, [this](Node*) {
		_infoRequested = false;
		MusicDownloadManager::getInstance()->stopDownload(_songID);
	});
	_deleteBtn = frameBtn("GJ_trashBtn_001.png", 0.8f, [this](Node*) { onDeleteGD2091(); });
	if (noSelect == 1)
		_deleteBtn->setTag(-999);
	_selectBtn = frameBtn("GJ_selectSongBtn_001.png", btnScale, [this](Node*) { onSelect(); });
	_getInfoBtn = frameBtn("GJ_getSongInfoBtn_001.png", 1.f, [this](Node*) { onGetSongInfoGD(); });
	_playBtn = frameBtn("GJ_playMusicBtn_001.png", btnScale, [this](Node*) { onPlayback(); });
	_playBtn->setSizeMult(0.f);   // (no size mult set on the play button)
	auto moreSpr = ButtonSprite::create("More", 220, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
	_moreBtn = MenuItemSpriteExtra::create(moreSpr, [this](Node*) { onMore(); });
	_menu->addChild(_moreBtn);
	// the info button (GJ_infoIcon 0.65, onInfo 0x16ae60) and the song usage button are created hidden; not ported
	if (_library)
	{
		_moreBtn->setSizeMult(0.8f);
		_moreBtn->addChild(_artist);
		_artist->setPosition(Vec2(_artist->getContentSize().width * 0.5f, _artist->getContentSize().height * 0.5f));
		moreSpr->setVisible(false);
	}
	else
	{
		_moreBtn->setSizeMult(1.1f);
		_moreBtn->useGDItemScale();
		_moreBtn->Node::setScale(0.7f);
		_moreBtn->m_fUnselectedScale = 0.7f;
		_moreBtn->m_fSelectedScale = 0.7f * _moreBtn->m_fScaleMult;
	}

	_groove = Sprite::create(GameToolbox::getTextureString("slidergroove.png"));
	addChild(_groove, 3);
	_bar = Sprite::create(GameToolbox::getTextureString("sliderBar.png"));
	Texture2D::TexParams params{};
	params.minFilter = rhi::SamplerFilter::LINEAR;
	params.magFilter = rhi::SamplerFilter::LINEAR;
	params.sAddressMode = rhi::SamplerAddressMode::REPEAT;
	params.tAddressMode = rhi::SamplerAddressMode::REPEAT;
	_bar->getTexture()->setTexParameters(params);
	_groove->addChild(_bar, -1);
	_bar->setAnchorPoint({0.f, 0.f});
	_bar->setPosition({2.f, 4.f});

	_title->setAnchorPoint({0.f, 0.5f});
	if (_library)
	{
		_title->setPosition({10.f - w * 0.5f, h * 0.5f - 16.f});
		_songIDLabel->setPosition({11.f - w * 0.5f, h * 0.5f - 34.f});
		_songIDLabel->setAnchorPoint({0.f, 0.5f});
		_songIDLabel->setScale(0.5f);
		_songIDLabel->setColor({0, 0, 0});
		_songIDLabel->setOpacity(200);
		_error->setAnchorPoint({0.f, 0.5f});
		_downloadBtn->setPosition(_menu->convertToNodeSpace(Vec2(w * 0.5f - 20.f, 0.f)));
		_selectBtn->setPosition(_downloadBtn->getPosition() + Vec2(-32.f, 0.f));
		_playBtn->setPosition(_downloadBtn->getPosition());
		if (_favourite)
		{
			_heartBtn = frameBtn("gj_heartOff_001.png", 0.91f, [this](Node*) { onFavourite(); });
			_heartBtn->setPosition(_selectBtn->getPosition() + Vec2(-32.f, 0.f));
		}
		_groove->setScaleY(0.6f);
		_groove->setScaleX(0.8f);
		_error->setAnchorPoint({0.5f, 0.5f});
		_error->setPosition({0.f, 3.f - h * 0.5f});
		_groove->setPosition(_error->getPosition() + Vec2(0.f, -0.5f));
		auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_squareB_01.png"), Rect(0, 0, 86, 86));
		box->setOpacity(255);
		box->setPosition(_groove->getPosition());
		addChild(box, 1);
		box->setVisible(false);
		_bgSpr = box;
		// a dark full-width bar under the progress
		auto under = Sprite::create(GameToolbox::getTextureString("sliderBar.png"));
		_groove->addChild(under, -2);
		under->getTexture()->setTexParameters(params);
		under->setAnchorPoint({0.f, 0.f});
		under->setPosition({2.f, 4.f});
		under->setColor({50, 50, 50});
		under->setTextureRect(Rect(0.f, 0.f, _groove->getTextureRect().size.width - 4.f, 8.f));
	}
	else
	{
		_artist->setAnchorPoint({0.f, 0.5f});
		_error->setAnchorPoint({0.f, 0.5f});
		_songIDLabel->setAnchorPoint({0.f, 0.5f});
		_songIDLabel->setScale(0.5f);
		_downloadBtn->setPosition(_menu->convertToNodeSpace(Vec2(w * 0.5f - 23.f, (23.f - h * 0.5f) + 2.f)));
		_playBtn->setPosition(_menu->convertToNodeSpace(Vec2(w * 0.5f - 23.f, (h * 0.5f - 23.f) - 1.f)));
		_selectBtn->setPosition(_downloadBtn->getPosition());
		_getInfoBtn->setPosition(_downloadBtn->getPosition());
	}
	_ncsLogo = Sprite::createWithSpriteFrameName(isMusicLibrary ? "ncs_small_001.png" : "ncs_med_001.png");
	addChild(_ncsLogo);
	if (isMusicLibrary)
		_ncsLogo->setScale(1.1f);
	_ncsLogo->setAnchorPoint({0.f, 0.5f});
	_ncsLogo->setVisible(false);
	positionInfoObjectsGD();
	_cancelBtn->setPosition(_downloadBtn->getPosition());
	_deleteBtn->setPosition(_downloadBtn->getPosition() + Vec2(1.f, -2.f));
	updateProgressBar(0.f);
	_groove->setVisible(false);
	updateSongInfo();
	addListenerGD();
	if (_songID && mdm->isRunningActionForSongID(_songID))
		startDownloadGD();
	updatePlaybackBtn();
	return true;
}

void CustomSongWidget::addListenerGD()
{
	MusicDownloadManager::Listener l;
	// loadSongInfoFinished 0x16dee0
	l.infoLoaded = [this](const SongInfo& info) {
		if (!_songID || info.songID != _songID)
			return;
		_getInfoBtn->setVisible(false);
		if (_bgSpr) _bgSpr->setVisible(false);
		_unknown = false;
		updateSongInfo();
		if (_infoRequested)
		{
			// 0x16bb10
			_infoRequested = false;
			MusicDownloadManager::getInstance()->downloadSong(_songID);
			startDownloadGD();
		}
		runAction(Sequence::create(DelayTime::create(0.f), CallFunc::create([this] { updateSongInfo(); }), nullptr));
	};
	// loadSongInfoFailed 0x16e090
	l.infoFailed = [this](int id, int error) {
		if (!_songID || id != _songID)
			return;
		updateErrorGD(error);
		_groove->setVisible(false);
		unschedule("songProgress");
		_infoRequested = false;
		updateSongInfo();
	};
	// downloadSongFinished 0x16e190
	l.downloadFinished = [this](int id) {
		if (!_songID || id != _songID)
			return;
		_error->setColor({0, 255, 0});
		_error->setString("Download complete.");
		setLabelWidth(_error, _library ? 140.f : 230.f, _library ? 0.35f : 0.4f);
		showErrorGD(true);
	};
	// downloadSongFailed 0x16e250
	l.downloadFailed = [this](int id, int error) {
		if (!_songID || id != _songID)
			return;
		if (error < 0)
		{
			updateSongInfo();   // (a deleted file)
			return;
		}
		updateErrorGD(error);
		_groove->setVisible(false);
		unschedule("songProgress");
		_infoRequested = false;
		updateSongInfo();
	};
	// musicActionFinished 0x16e970: the custom content URL arrived for a library song
	l.musicActionFinished = [this](int action) {
		if (action == 2 && _waitingLibraryURL)
		{
			_waitingLibraryURL = false;
			onDownloadGD();
		}
	};
	// musicActionFailed 0x16e9a0
	l.musicActionFailed = [this](int action) {
		if (action == 8)
			return;
		_groove->setVisible(false);
		unschedule("songProgress");
		_infoRequested = false;
		updateSongInfo();
	};
	// songStateChanged 0x16c350
	l.songStateChanged = [this] {
		updateSongInfo();
		updatePlaybackBtn();
	};
	MusicDownloadManager::getInstance()->addListener(this, l);
}

void CustomSongWidget::setLabelWidth(Label* label, float width, float scale) { GameToolbox::limitLabelWidth(label, width, scale, 0.f); }

// positionInfoObjects 0x16a6f0
void CustomSongWidget::positionInfoObjectsGD()
{
	const float w = _size.width, h = _size.height;
	const SongInfo* info = _songID > 0 && !_isRobtopSong ? MusicDownloadManager::getInstance()->getSongInfoObject(_songID) : nullptr;
	const int type = info ? info->libraryType : 0;
	const bool logo = type > 0;
	_title->setPosition({10.f - w * 0.5f, h * 0.5f - 16.f});
	if (_library)
	{
		_songIDLabel->setPosition({11.f - w * 0.5f, h * 0.5f - 34.f});
		_error->setPosition({0.f, 3.f - h * 0.5f});
		_groove->setPosition(_error->getPosition() + Vec2(0.f, -0.5f));
		_bgSpr->setPosition(_groove->getPosition());
	}
	else
	{
		_artist->setPosition(_title->getPosition() + Vec2(1.f, -24.f));
		_error->setPosition(_artist->getPosition() + Vec2(1.f, -20.f));
		_songIDLabel->setPosition({_title->getPositionX() + 1.f, 14.f - h * 0.5f});
		_groove->setPosition({-34.f, _error->getPositionY()});
	}
	_ncsLogo->setVisible(logo);
	if (!logo)
		return;
	// "%s_%s_001.png": ncs / chompo, med / small
	const std::string frame = fmt::format("{}_{}_001.png", type == 2 ? "chompo" : "ncs", _library ? "small" : "med");
	if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(frame)) _ncsLogo->setSpriteFrame(f);
	if (_library)
	{
		_ncsLogo->setPosition(_title->getPosition() + Vec2(0.f, -1.f));
		const float dx = type == 2 ? 45.f : 37.f;
		_title->setPosition(_title->getPosition() + Vec2(dx, 0.f));
		_artist->setPosition(_artist->getPosition() + Vec2(dx, 0.f));
	}
	else
	{
		_ncsLogo->setPosition(_title->getPosition() + Vec2(0.f, -2.f));
		_title->setPosition(_title->getPosition() + Vec2(type == 2 ? 61.f : 53.f, 0.f));
	}
}

// updateSongInfo 0x16c380
void CustomSongWidget::updateSongInfoGD2091()
{
	positionInfoObjectsGD();
	auto mdm = MusicDownloadManager::getInstance();
	const SongInfo* info = _songID > 0 && !_isRobtopSong ? mdm->getSongInfoObject(_songID) : nullptr;
	const bool hasObject = _songID > 0;   // SongInfoObject::create always gives one ("Unknown" when not stored)
	const std::string name = info ? info->songName : (_unknown && _waitingForInfo ? "Loading" : "Unknown");
	const std::string artistName = info ? info->artistName : "";
	const int extra = info && !info->extraArtists.empty() ? info->getExtraArtistCount() : 0;
	if (hasObject && _library)
	{
		_title->setString(name);
		_artist->setString(extra > 0 ? fmt::format("{} +{}", artistName, extra) : artistName);
		std::string id = info && info->duration > 0
			? fmt::sprintf("ID: %i  Size: %.01fMB (%is)", _songID, info ? info->fileSize : 0.f, info->duration)
			: fmt::sprintf("ID: %i  Size: %.01fMB", _songID, info ? info->fileSize : 0.f);
		if (info)
			if (const std::string tags = info->getTagsString(true); !tags.empty()) id += "    " + tags;
		_songIDLabel->setString(id);
	}
	else if (hasObject)
	{
		_title->setString(name);
		std::string by = artistName.empty() ? "" : fmt::format("By: {}", artistName);
		if (extra > 0)
			by = fmt::format("{} +{}", by, extra);
		_artist->setString(by);
		if (_isRobtopSong)
			_songIDLabel->setString("");
		else
		{
			_songIDLabel->setString(_unknown ? fmt::format("SongID: {}", _songID) : fmt::sprintf("SongID: %i  Size: %.02fMB", _songID, info ? info->fileSize : 0.f));
			if (info && info->bpm > 0)
			{
				// (m_lengthMod is 0 here: "BPM: %i")
				_error->setColor({0, 255, 0});
				_error->setScale(0.4f);
				_error->setString(fmt::format("BPM: {}", info->bpm));
				showErrorGD(false);
			}
		}
	}
	else
	{
		_title->setString("No song loaded");
		_artist->setString("");
		_songIDLabel->setString("");
	}

	// the buttons
	if (!hasObject || _isRobtopSong)
	{
		_selectBtn->setVisible(false);
		_playBtn->setVisible(false);
		_downloadBtn->setVisible(false);
		_cancelBtn->setVisible(false);
		_getInfoBtn->setVisible(false);
		_deleteBtn->setVisible(false);
		if (!hasObject) _groove->setVisible(false);
	}
	else if (mdm->isSongDownloaded(_songID))
	{
		_downloadBtn->setVisible(false);
		_cancelBtn->setVisible(false);
		_getInfoBtn->setVisible(_unknown && _showDownload);
		_deleteBtn->setVisible(_showDownload && !_getInfoBtn->isVisible() && _deleteBtn->getTag() != -999);
		if (_showSelect && _songDelegate)
		{
			_selectBtn->setVisible(true);
			_deleteBtn->setVisible(false);
			const bool active = _songDelegate->getActiveSongID() == _songID;
			_selectBtn->setEnabled(!active);
			setFrame(_selectBtn, active ? "GJ_selectSongOnBtn_001.png" : "GJ_selectSongBtn_001.png");
		}
		else
			_selectBtn->setVisible(false);
		_playBtn->setVisible(_showPlay);
		_groove->setVisible(false);
	}
	else
	{
		_selectBtn->setVisible(false);
		_playBtn->setVisible(false);
		_deleteBtn->setVisible(false);
		const bool busy = mdm->isRunningActionForSongID(_songID) || _infoRequested;
		_downloadBtn->setVisible(!busy && !_unknown && _showDownload);
		_cancelBtn->setVisible(busy && !_unknown && _showDownload);
		_getInfoBtn->setVisible(_unknown && _showDownload);
		_getInfoBtn->m_pSprite->setColor(busy ? Color32(166, 166, 166, 255) : Color32(255, 255, 255, 255));
		_getInfoBtn->setEnabled(!busy);
	}
	if (_heartBtn && hasObject)
		setFrame(_heartBtn, mdm->savedSet("MDLM_005").contains(_songID) ? "gj_heartOn_001.png" : "gj_heartOff_001.png");

	if (_library)
	{
		float songW = _ncsLogo->isVisible() ? 130.f : 140.f;
		float artistW = _ncsLogo->isVisible() ? 55.f : 80.f;
		if (_favourite)
		{
			songW -= 25.f;
			artistW -= 15.f;
		}
		setLabelWidth(_title, songW, 0.5f);
		setLabelWidth(_artist, std::max(0.f, songW - _title->getContentSize().width * _title->getScale()) + artistW, 0.5f);
		setLabelWidth(_songIDLabel, _favourite ? 180.f : 220.f, 0.6f);
		const float titleW = _title->getContentSize().width * _title->getScale();
		const float artistScaledW = _artist->getContentSize().width * _artist->getScale();
		const Vec2 at = _title->getPosition() + Vec2(artistScaledW * 0.5f + titleW + 4.f, 0.f);
		_moreBtn->setPosition(_menu->convertToNodeSpace(_title->getParent()->convertToWorldSpace(at)));
		_artist->setAnchorPoint({0.5f, 0.5f});
		_artist->setPosition(Vec2(_moreBtn->getContentSize().width * 0.5f, _moreBtn->getContentSize().height * 0.5f));
	}
	else
	{
		const bool logo = _ncsLogo->isVisible();
		const float scale = logo ? 0.75f : 0.8f;
		setLabelWidth(_title, logo ? 190.f : 240.f, scale);
		setLabelWidth(_artist, logo ? 165.f : 175.f, scale);
		setLabelWidth(_songIDLabel, 300.f, 0.4f);
		const Vec2 w = convertToWorldSpace(_artist->getPosition()) + Vec2(_artist->getContentSize().width * _artist->getScaleX() + 35.f, -2.f);
		_moreBtn->setPosition(_menu->convertToNodeSpace(w));
		_moreBtn->setVisible(info && !_unknown);
	}
}

// onDownload 0x16b890
void CustomSongWidget::onDownloadGD()
{
	_error->setVisible(false);
	if (_bgSpr) _bgSpr->setVisible(false);
	if (!GameManager::getInstance()->getGameVariable("0016"))
	{
		showTOS([this] { onDownloadGD(); });
		return;
	}
	if (_songID <= 0)
		return;
	auto mdm = MusicDownloadManager::getInstance();
	_groove->setVisible(true);
	_downloadBtn->setVisible(false);
	_cancelBtn->setVisible(true);
	_deleteBtn->setVisible(false);
	if (_songID >= 10000000 && !mdm->hasCustomContentURL())
	{
		_waitingLibraryURL = true;
		mdm->getCustomContentURL();
		return;
	}
	const SongInfo* info = mdm->getSongInfoObject(_songID);
	if (info && info->fromSongInfo)
	{
		// 0x16bb10
		_infoRequested = false;
		mdm->downloadSong(_songID);
		startDownloadGD();
	}
	else
	{
		_infoRequested = true;
		mdm->getSongInfo(_songID, true);
	}
}

// startDownload 0x16bb80: the bar from 0, polled every 1/30 s
void CustomSongWidget::startDownloadGD()
{
	updateProgressBar(0.f);
	_groove->setVisible(true);
	unschedule("songProgress");
	schedule([this](float dt) { updateDownloadProgressGD(dt); }, 1.f / 30.f, "songProgress");
}

// updateDownloadProgress 0x16c280
void CustomSongWidget::updateDownloadProgressGD(float)
{
	const float p = MusicDownloadManager::getInstance()->getDownloadProgress(_songID);
	if (_songID <= 0 || p == -1.f)
	{
		unschedule("songProgress");
		updateSongInfo();
		return;
	}
	updateProgressBar((float)(int)p);
}

// onSelect 0x16bc40
void CustomSongWidget::onSelect()
{
	if (_songID <= 0)
		return;
	if (_songDelegate)
		_songDelegate->songIDChanged(_songID);
	updateSongInfo();
	if (_isInCell)
		MusicDownloadManager::getInstance()->songStateChanged();
}

// onPlayback 0x16bcd0
void CustomSongWidget::onPlayback()
{
	if (_playbackDelegate)
	{
		_playbackDelegate(_songID);
		return;
	}
	if (_songID <= 0)
		return;
	auto mdm = MusicDownloadManager::getInstance();
	const std::string path = mdm->pathForSong(_songID);
	if (bgmusic::isPlaying() && !bgmusic::isPlaying(path))
		bgmusic::stop();
	if (bgmusic::isPlaying())
		bgmusic::stop();
	else
		bgmusic::play(path, false);
	mdm->songStateChanged();
}

// updatePlaybackBtn 0x16c160
void CustomSongWidget::updatePlaybackBtn()
{
	if (!_gd || !_playBtn || _songID <= 0)
		return;
	setFrame(_playBtn, bgmusic::isPlaying(MusicDownloadManager::getInstance()->pathForSong(_songID)) ? "GJ_stopMusicBtn_001.png" : "GJ_playMusicBtn_001.png");
}

// 0x16b7e0: the favourite heart toggles the song in MDLM_005
void CustomSongWidget::onFavourite()
{
	if (_songID > 0)
	{
		auto mdm = MusicDownloadManager::getInstance();
		auto& set = mdm->savedSet("MDLM_005");
		if (!set.erase(_songID))
			set.insert(_songID);
		mdm->saveStateSoon();
	}
	updateSongInfo();
}

// onDelete 0x16b140 (FLAlertLayer tag 2 -> deleteSong)
void CustomSongWidget::onDeleteGD2091()
{
	if (_songID <= 0)
		return;
	auto alert = AlertLayer::create("Delete Song", "Do you want to <cr>delete</c> this song?", "Cancel", "Delete", 300.f, nullptr, nullptr);
	alert->setTag(2);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		deleteSongGD();
	});
	alert->show();
}

// deleteSong 0x16b270
void CustomSongWidget::deleteSongGD()
{
	if (_songID <= 0)
		return;
	const std::string path = MusicDownloadManager::getInstance()->pathForSong(_songID);
	if (bgmusic::isPlaying(path))
		bgmusic::stop();
	std::remove(path.c_str());
	updateSongInfo();
	_error->setColor({255, 100, 0});
	_error->setString("Song Deleted");
	setLabelWidth(_error, _library ? 140.f : 230.f, _library ? 0.35f : 0.4f);
	showErrorGD(true);
}

// 0x16b710: fetch the song info
void CustomSongWidget::onGetSongInfoGD()
{
	if (_songID <= 0)
		return;
	_getInfoBtn->setVisible(false);
	if (_bgSpr) _bgSpr->setVisible(false);
	MusicDownloadManager::getInstance()->getSongInfo(_songID, false);
	_getInfoBtn->m_pSprite->setColor({166, 166, 166});
	_getInfoBtn->setEnabled(false);
}

// getSongInfoIfUnloaded 0x16b590: an unknown song shows "Loading" while its info is fetched
void CustomSongWidget::getSongInfoIfUnloaded()
{
	if (!_gd || !_unknown)
		return;
	_waitingForInfo = true;   // (the object's name becomes "Loading")
	updateSongInfo();
	onGetSongInfoGD();
}

// updateSongObject (inlined)
void CustomSongWidget::updateSongObject(int songID)
{
	_error->setVisible(false);
	if (_bgSpr) _bgSpr->setVisible(false);
	_songID = songID;
	_waitingForInfo = false;
	_infoRequested = false;
	_unknown = songID > 0 && MusicDownloadManager::getInstance()->getSongInfoObject(songID) == nullptr;
	unschedule("songProgress");
	_groove->setVisible(false);
	updateSongInfo();
	if (_songID && MusicDownloadManager::getInstance()->isRunningActionForSongID(_songID))
		startDownloadGD();
	updatePlaybackBtn();
}

// updateError 0x16ea00
void CustomSongWidget::updateErrorGD(int error)
{
	_error->setColor({255, 50, 25});
	switch (error)
	{
	case 1: _error->setString("Failed to fetch song info."); break;
	case 2: _error->setString("Song is not allowed for use."); break;
	case 3: _error->setString("Download canceled."); break;
	default: _error->setString("Download failed. Please try later."); break;
	}
	setLabelWidth(_error, _library ? 140.f : 230.f, _library ? 0.35f : 0.4f);
	showErrorGD(false);
}

// showError 0x16ead0
void CustomSongWidget::showErrorGD(bool fast)
{
	_error->stopAllActions();
	_error->setVisible(true);
	_error->setOpacity(255);
	if (!_library)
		return;   // (only the library row fades its message out)
	if (auto box = dynamic_cast<ui::Scale9Sprite*>(_bgSpr))
	{
		box->stopAllActions();
		box->setVisible(true);
		box->setOpacity(255);
		const Color32 c = _error->getColor();
		box->setColor(Color32((uint8_t)(int)(c.r * 0.5f), (uint8_t)(int)(c.g * 0.5f), (uint8_t)(int)(c.b * 0.5f), 255));
		box->setContentSize(Size((_error->getContentSize().width * _error->getScale() + 10.f) / 0.2f, 60.f));
		box->setScale(0.2f);
	}
	const float delay = fast ? 0.8f : 1.6f;
	_error->runAction(Sequence::create(DelayTime::create(delay), FadeTo::create(0.5f, 0), nullptr));
	if (_bgSpr)
		_bgSpr->runAction(Sequence::create(DelayTime::create(delay), FadeTo::create(0.5f, 0), nullptr));
}
