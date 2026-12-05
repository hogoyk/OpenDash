#include "CustomSongWidget.h"
#include "SongInfoLayer.h"
#include "ButtonSprite.h"

#include <cmath>
#include <fmt/format.h>
#include <fmt/printf.h>

#include "AlertLayer.h"
#include "GameManager.h"
#include "GDMenu.h"
#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "MusicDownloadManager.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "widgets/Widgets.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"
#include "jukebox/ui/NongDropdownLayer.h"

USING_NS_AX;
using namespace jukebox;

static constexpr float kBoxW = 300.f, kBoxH = 90.f;

CustomSongWidget* CustomSongWidget::create(int songID, int officialID)
{
	auto ret = new (std::nothrow) CustomSongWidget();
	if (ret && ret->init(songID, officialID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

CustomSongWidget::~CustomSongWidget()
{
	MusicDownloadManager::getInstance()->removeListener(this);
}

bool CustomSongWidget::init(int songID, int officialID)
{
	if (!Node::init())
		return false;
	_songID = songID;
	_officialID = officialID;
	_isRobtopSong = songID <= 0;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setOpacity(255);
	bg->setContentSize({kBoxW, kBoxH});
	addChild(bg, -1);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	addChild(_menu);

	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Song Title");
	_artist = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Artist Name");
	_songIDLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Song ID");
	_error = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Error");
	_error->setColor({255, 50, 25});
	_error->setVisible(false);
	addChild(_title);
	addChild(_artist);
	addChild(_songIDLabel);
	addChild(_error, 2);

	_downloadBtn = OnlineUI::item("GJ_downloadBtn_001.png", [this](Node*) { onDownload(); });
	_menu->addChild(_downloadBtn);
	_downloadBtn->setSizeMult(1.1f);
	_cancelBtn = OnlineUI::item("GJ_cancelDownloadBtn_001.png", [this](Node*) { onCancelDownload(); });
	_menu->addChild(_cancelBtn);
	_cancelBtn->setSizeMult(1.1f);
	auto trash = Sprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
	trash->setScale(0.8f);
	_deleteBtn = OnlineUI::item(trash, [this](Node*) { onDelete(); });
	_menu->addChild(_deleteBtn);
	_deleteBtn->setSizeMult(1.1f);
	_getInfoBtn = OnlineUI::item("GJ_getSongInfoBtn_001.png", [this](Node*) { onGetSongInfo(); });
	_menu->addChild(_getInfoBtn);
	_getInfoBtn->setSizeMult(1.1f);
	// 2.2091 init (Android 0x86aed4): "More" (ButtonSprite 220 / scale 0.6 / height 25, GJ_button_01) -> onMore
	_moreBtn = MenuItemSpriteExtra::create(ButtonSprite::create("More", 220, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"),
																 GameToolbox::getTextureString("GJ_button_01.png"), 25.f),
										   [this](Node*) { onMore(); });
	_menu->addChild(_moreBtn);
	_moreBtn->setVisible(false);

	_groove = Sprite::create(GameToolbox::getTextureString("slidergroove.png"));
	addChild(_groove, 3);
	_bar = Sprite::create(GameToolbox::getTextureString("sliderBar.png"));
	if (_bar)
	{
		Texture2D::TexParams params{};
		params.minFilter = rhi::SamplerFilter::LINEAR;
		params.magFilter = rhi::SamplerFilter::LINEAR;
		params.sAddressMode = rhi::SamplerAddressMode::REPEAT;
		params.tAddressMode = rhi::SamplerAddressMode::REPEAT;
		_bar->getTexture()->setTexParameters(params);
		_groove->addChild(_bar, -1);
		_bar->setAnchorPoint({0.f, 0.f});
		_bar->setPosition({2.f, 4.f});
	}

	// non-compact layout (init :295269-295312): labels anchored left, songID at 0.5; download /
	// select / get-info share (w/2 - 23, -h/2 + 25), playback above
	_title->setAnchorPoint({0.f, 0.5f});
	_artist->setAnchorPoint({0.f, 0.5f});
	_error->setAnchorPoint({0.f, 0.5f});
	_songIDLabel->setAnchorPoint({0.f, 0.5f});
	_songIDLabel->setScale(0.5f);
	_downloadBtn->setPosition({kBoxW * 0.5f - 23.f, -kBoxH * 0.5f + 23.f + 2.f});
	_getInfoBtn->setPosition(_downloadBtn->getPosition());
	positionInfoObjects();
	_cancelBtn->setPosition(_downloadBtn->getPosition());
	_deleteBtn->setPosition(_downloadBtn->getPosition() + Vec2(1.f, -2.f));
	updateProgressBar(0.f);
	_groove->setVisible(false);

	auto mdm = MusicDownloadManager::getInstance();
	MusicDownloadManager::Listener l;
	l.infoLoaded = [this](const SongInfo& info) {
		// loadSongInfoFinished (:294711): a multi-asset song waiting for its info is downloaded now
		if (_pendingInfoSongID != 0 && info.songID == _pendingInfoSongID)
		{
			_pendingInfoSongID = 0;
			MusicDownloadManager::getInstance()->downloadSong(info.songID);
			return;
		}
		if (info.songID != _songID)
			return;
		_unknown = false;
		if (_waitingForInfo)
			startDownload();
		updateSongInfo();
	};
	l.infoFailed = [this](int id, int error) {
		if (_pendingInfoSongID != 0 && id == _pendingInfoSongID)
		{
			_pendingInfoSongID = 0;
			downloadAssetFailed(id, 1);
			return;
		}
		if (id != _songID)
			return;
		updateError(error == 2 ? 2 : 1);
		downloadFailed();
	};
	l.downloadFinished = [this](int id) {
		// downloadSongFinished (:296745-296771)
		if (_hasMultiAssets)
		{
			downloadAssetFinished(id, 1);
			return;
		}
		if (id != _songID)
			return;
		_error->setColor({0, 255, 0});
		_error->setString("Download complete.");
		GameToolbox::limitLabelWidth(_error, 230.f, 0.4f, 0.f);
		showError(true);
	};
	l.downloadFailed = [this](int id, int error) {
		// downloadSongFailed: a multi-asset level retries the asset later
		if (_hasMultiAssets && error >= 0)
		{
			downloadAssetFailed(id, 1);
			return;
		}
		if (id != _songID)
			return;
		if (error >= 0)
			updateError(error);
		downloadFailed();
	};
	l.sfxFinished = [this](int id) {
		if (_hasMultiAssets)
			downloadAssetFinished(id, 2);
	};
	l.sfxFailed = [this](int id) {
		if (_hasMultiAssets)
			downloadAssetFailed(id, 2);
	};
	mdm->addListener(this, l);

	if (!_isRobtopSong)
	{
		_unknown = mdm->getSongInfoObject(_songID) == nullptr;
		if (mdm->isDownloadingSong(_songID))
			startMonitorDownload();
	}
	updateSongInfoGD();

	// JBSongWidget::init: set up the disc, then follow the indexes and the active song
	setupJBSW();
	m_firstRun = false;

	m_indexesLoadedListener = event::IndexesLoaded::listen([this]() {
		auto nongs = NongManager::get().getNongs(songInfoID());
		if (!nongs)
			return;
		addPopupOpener(nongs.value());
	});
	m_songStateListener = event::SongStateChanged::listen([this](Nongs* nongs) {
		maybeChangeDownloadedMark(nongs);
		if (nongs->songID() != NongManager::get().adjustSongID(songInfoID(), _isRobtopSong))
			return;
		updateSongInfo();
		fixMultiAssetSize();
	});
	return true;
}

bool CustomSongWidget::isSongDownloaded() const
{
	return _isRobtopSong || MusicDownloadManager::getInstance()->isSongDownloaded(_songID);
}

// positionInfoObjects (:293778-293845), non-compact
void CustomSongWidget::positionInfoObjects()
{
	_title->setPosition({-kBoxW * 0.5f + 10.f, kBoxH * 0.5f - 16.f});
	_artist->setPosition(_title->getPosition() + Vec2(1.f, -24.f));
	_songIDLabel->setPosition({_title->getPositionX() + 1.f, -kBoxH * 0.5f + 14.f});
	_error->setPosition(_artist->getPosition() + Vec2(1.f, -20.f));
	_groove->setPosition({-34.f, _error->getPositionY()});
}

// JBSongWidget::updateSongInfo: the original, then (after init) the Jukebox labels again
void CustomSongWidget::updateSongInfo()
{
	if (_gd)
	{
		updateSongInfoGD2091();
		return;
	}
	updateSongInfoGD();
	if (!m_firstRun)
		setupJBSW();
}

// updateSongInfo (:294217-294655)
void CustomSongWidget::updateSongInfoGD()
{
	positionInfoObjects();
	auto mdm = MusicDownloadManager::getInstance();
	const SongInfo* info = _isRobtopSong ? nullptr : mdm->getSongInfoObject(_songID);

	if (_isRobtopSong)
	{
		// (LevelTools::getAudioTitle carries Jukebox's NONG title; the artist follows the active NONG too - JBSongWidget
		// sets the song object's names from it)
		_title->setString(LevelTools::getAudioTitle(_officialID));
		std::string artist = LevelTools::getNameForArtist(LevelTools::getArtistForAudio(_officialID));
		if (auto nongs = NongManager::get().getNongs(NongManager::get().adjustSongID(_officialID, true)))
			artist = nongs.value()->active()->metadata()->artist;
		_artist->setString(artist.empty() ? "" : fmt::format("By: {}", artist));
		if (!_hasMultiAssets)
			_songIDLabel->setString("");
	}
	else
	{
		std::string title = info ? info->songName : (_waitingForInfo || _unknown ? "Loading" : "Unknown");
		std::string artist = info ? info->artistName : "";
		// JBSongWidget::adjustSongInfoObject: an unloaded song object takes the active NONG's names
		if (!info)
			if (auto nongs = NongManager::get().getNongs(_songID))
			{
				title = nongs.value()->active()->metadata()->name;
				artist = nongs.value()->active()->metadata()->artist;
			}
		_title->setString(title);
		_artist->setString(!artist.empty() ? fmt::format("By: {}", artist) : "");
		if (!_hasMultiAssets)
		{
			if (!info)
				_songIDLabel->setString(fmt::format("SongID: {}", _songID));
			else
				_songIDLabel->setString(fmt::sprintf("SongID: %i  Size: %.02fMB", _songID, info->fileSize));
		}
	}

	// buttons (LABEL_33, :294440-294572)
	const bool downloaded = isSongDownloaded();
	if (_hasMultiAssets)
	{
		// (+373): only the download button, while assets are missing
		_downloadBtn->setVisible(_notAllDownloaded);
		_cancelBtn->setVisible(false);
		_deleteBtn->setVisible(false);
		_getInfoBtn->setVisible(false);
	}
	else if (_isRobtopSong)
	{
		_downloadBtn->setVisible(false);
		_cancelBtn->setVisible(false);
		_deleteBtn->setVisible(false);
		_getInfoBtn->setVisible(false);
	}
	else if (downloaded)
	{
		_downloadBtn->setVisible(false);
		_cancelBtn->setVisible(false);
		_getInfoBtn->setVisible(_unknown);
		_deleteBtn->setVisible(!_unknown && !mdm->existingSongPath(_songID).empty());
		_groove->setVisible(false);
	}
	else
	{
		const bool downloading = mdm->isDownloadingSong(_songID) || _waitingForInfo;
		_downloadBtn->setVisible(!downloading && !_unknown);
		_cancelBtn->setVisible(downloading && !_unknown);
		_deleteBtn->setVisible(false);
		_getInfoBtn->setVisible(_unknown);
		_getInfoBtn->setEnabled(!downloading);
	}

	// LABEL_73: the label widths
	GameToolbox::limitLabelWidth(_title, 240.f, 0.8f, 0.f);
	GameToolbox::limitLabelWidth(_artist, 175.f, 0.8f, 0.f);
	if (!_hasMultiAssets)
		GameToolbox::limitLabelWidth(_songIDLabel, 300.f, 0.4f, 0.f);
	// 2.2091 updateSongInfo (Android 0x869cbc, non-compact): the More button 35 past the end of the artist label, 2 lower,
	// shown while the widget has a song object (an official track's, or a custom song's info)
	if (_moreBtn)
	{
		const Vec2 w = convertToWorldSpace(_artist->getPosition()) +
					   Vec2(35.f + _artist->getScaleX() * _artist->getContentSize().width, -2.f);
		_moreBtn->setPosition(_menu->convertToNodeSpace(w));
		_moreBtn->setVisible(_isRobtopSong || info != nullptr);
	}
}

// CustomSongWidget::onMore (Android 0x867e20): an official track's SongInfoLayer by its id, else the song's info object
void CustomSongWidget::onMore()
{
	SongInfoLayer* layer = nullptr;
	if (_isRobtopSong) layer = SongInfoLayer::create(_officialID);
	else if (const SongInfo* info = MusicDownloadManager::getInstance()->getSongInfoObject(_songID)) layer = SongInfoLayer::create(*info);
	if (layer) layer->show();
}

// onDownload (:296486-296546)
void CustomSongWidget::showTOS(std::function<void()> accepted)
{
	auto alert = AlertLayer::createScrolling("Terms of Use",
		"Important notification - Terms of use. RobTop Games provides a library of music and sound effects for creative use within "
		"Geometry Dash. You are free to use these assets for creating and sharing levels within the game. However, redistributing, "
		"selling, manipulating, or using these assets outside the game is prohibited. If you share game-related content on social "
		"media or upload videos featuring custom music, please give credit to the respective artist. Regarding music from "
		"Newgrounds.com: Some custom songs are available via a third party website, Newgrounds.com. These songs, created by artists "
		"using Newgrounds.com, are under Creative Commons licensing terms accessible on Newgrounds.com. By downloading a song from "
		"Newgrounds, you accept these terms and any others designated by Newgrounds. RobTop Games is not the provider of songs from "
		"Newgrounds.com, nor a party to the licensing agreements, and does not store any audio files downloaded from Newgrounds.com. "
		"You are responsible for the content you create using all music and sound effects provided. Ensure your creations adhere to "
		"the game's community guidelines and do not infringe on any rights. The availability of music and sound effects in Geometry "
		"Dash is subject to change. RobTop Games may add or remove content from both the custom library and the Newgrounds.com "
		"selection without prior notice. We do not guarantee the continuous availability or suitability of any music or sound "
		"effects in the game. We may update these terms at any time, with your continued use of Geometry Dash signifying acceptance "
		"of any changes. By clicking the 'I Accept' button, you acknowledge and approve of the above-stated terms of use.",
		"Cancel", "I Accept", 400.f, 280.f, nullptr, nullptr);
	alert->setBtn2Callback([accepted, alert](Node*) {
		alert->close();
		GameManager::getInstance()->setGameVariable("0016", true);
		GameManager::getInstance()->save();
		if (accepted) accepted();
	});
	alert->show();
}

void CustomSongWidget::onDownload()
{
	_error->setVisible(false);
	// GM var "0016": the Terms of Use were accepted (MusicDownloadManager::showTOS :391878, scrolling
	// FLAlertLayer 400 wide, 280 high)
	if (!GameManager::getInstance()->getGameVariable("0016"))
	{
		showTOS([this] { onDownload(); });
		return;
	}
	if (_hasMultiAssets)
	{
		// (+373): every missing song and sound effect, one after another (MusicDownloadManager fetches the custom
		// content URL itself when it is not known yet)
		_downloadBtn->setVisible(false);
		_cancelBtn->setVisible(true);
		startMultiAssetDownload();
		return;
	}
	_groove->setVisible(true);
	_downloadBtn->setVisible(false);
	_cancelBtn->setVisible(true);
	_deleteBtn->setVisible(false);
	auto mdm = MusicDownloadManager::getInstance();
	const SongInfo* info = mdm->getSongInfoObject(_songID);
	if (MusicDownloadManager::isLibrarySong(_songID) || (info && info->fromSongInfo))
	{
		startDownload();
		return;
	}
	// the level listing's URL can be "-": fetch the song info first, then download
	_waitingForInfo = true;
	mdm->getSongInfo(_songID, true);
}

// startMultiAssetDownload (:296396): a song action (type 1) per missing song, then an SFX action (type 2) per missing SFX
void CustomSongWidget::startMultiAssetDownload()
{
	_assetActions.clear();
	for (auto& [id, downloaded] : m_songs)
		if (!downloaded)
			_assetActions.push_back({id, 1, 0});
	for (auto& [id, downloaded] : m_sfx)
		if (!downloaded)
			_assetActions.push_back({id, 2, 0});
	processNextMultiAsset();
}

// processNextMultiAsset (:295960)
void CustomSongWidget::processNextMultiAsset()
{
	auto mdm = MusicDownloadManager::getInstance();
	if (_assetActions.empty())
	{
		_error->setColor({0, 255, 0});
		_error->setString("Download complete.");
		GameToolbox::limitLabelWidth(_error, 230.f, 0.4f, 0.f);
		showError(true);
		_notAllDownloaded = false;
		updateMultiAssetInfo(true);
		return;
	}
	const AssetAction& a = _assetActions.front();
	if (a.fails <= 1)
	{
		if (a.type == 1)
		{
			if (MusicDownloadManager::isLibrarySong(a.id))
				mdm->downloadSong(a.id);
			else
			{
				_pendingInfoSongID = a.id;
				mdm->getSongInfo(a.id, false);
			}
		}
		else if (a.type == 2)
		{
			if (mdm->isSFXDownloaded(a.id))
				downloadAssetFinished(a.id, 2);
			else
				mdm->downloadSFX(a.id);
		}
		return;
	}
	updateMultiAssetInfo(true);
	_error->setColor({255, 50, 25});
	_error->setString("Some assets failed to download.");
	GameToolbox::limitLabelWidth(_error, 230.f, 0.4f, 0.f);
	showError(false);
}

// downloadAssetFinished: the asset is marked downloaded and leaves the queue
void CustomSongWidget::downloadAssetFinished(int id, int type)
{
	for (size_t i = 0; i < _assetActions.size(); i++)
	{
		if (_assetActions[i].id != id || _assetActions[i].type != type)
			continue;
		if (type == 1)
			m_songs[id] = true;
		else
			m_sfx[id] = true;
		_assetActions.erase(_assetActions.begin() + (ptrdiff_t)i);
		if (!_assetActions.empty())
			updateMultiAssetInfo(false);
		processNextMultiAsset();
		return;
	}
}

// downloadAssetFailed: one more failure, and the asset goes to the back of the queue (std::rotate)
void CustomSongWidget::downloadAssetFailed(int id, int type)
{
	for (size_t i = 0; i < _assetActions.size(); i++)
	{
		if (_assetActions[i].id != id || _assetActions[i].type != type)
			continue;
		_assetActions[i].fails++;
		std::rotate(_assetActions.begin() + (ptrdiff_t)i, _assetActions.begin() + (ptrdiff_t)i + 1, _assetActions.end());
		processNextMultiAsset();
		return;
	}
}

// startDownload (:294032-294040)
void CustomSongWidget::startDownload()
{
	_waitingForInfo = false;
	MusicDownloadManager::getInstance()->downloadSong(_songID);
	startMonitorDownload();
}

// startMonitorDownload (:294010-294016): poll the progress at 30 Hz
void CustomSongWidget::startMonitorDownload()
{
	updateProgressBar(0.f);
	_groove->setVisible(true);
	unschedule("songProgress");
	schedule([this](float dt) { updateDownloadProgress(dt); }, 1.f / 30.f, "songProgress");
}

// updateDownloadProgress (:295650-295661)
void CustomSongWidget::updateDownloadProgress(float)
{
	const float p = MusicDownloadManager::getInstance()->getDownloadProgress(_songID);
	if (p != -1.f)
	{
		updateProgressBar(p);
		return;
	}
	unschedule("songProgress");
	_groove->setVisible(false);
	updateSongInfo();
}

// updateProgressBar (:293975-293994): the bar is (grooveWidth - 4) * p% wide, 8 high
void CustomSongWidget::updateProgressBar(float percent)
{
	if (!_bar || !_groove)
		return;
	const float full = _groove->getContentSize().width - 4.f;
	const float w = std::min(full, full * (std::max(0.f, percent) / 100.f));
	_bar->setTextureRect(Rect(0.f, 0.f, w, 8.f));
}

// downloadFailed (:295497-295502)
void CustomSongWidget::downloadFailed()
{
	_groove->setVisible(false);
	unschedule("songProgress");
	_waitingForInfo = false;
	updateSongInfo();
}

// updateError (PC 0xcd6b0): (255,50,25) text by GJSongError
void CustomSongWidget::updateError(int error)
{
	_error->setColor({255, 50, 25});
	switch (error)
	{
	case 1: _error->setString("Failed to fetch song info."); break;
	case 2: _error->setString("Song is not allowed for use."); break;
	case 3: _error->setString("Download canceled."); break;
	default: _error->setString("Download failed. Please try later."); break;
	}
	GameToolbox::limitLabelWidth(_error, 230.f, 0.4f, 0.f);
	showError(false);
}

// showError (:294078-294155): shown at full opacity, held 0.8 s (success) / 1.6 s, faded out over 0.5 s
void CustomSongWidget::showError(bool fast)
{
	_error->stopAllActions();
	_error->setVisible(true);
	_error->setOpacity(255);
	_error->runAction(Sequence::create(DelayTime::create(fast ? 0.8f : 1.6f), FadeTo::create(0.5f, 0), nullptr));
}

// onCancelDownload (:293583-293593)
void CustomSongWidget::onCancelDownload()
{
	_waitingForInfo = false;
	MusicDownloadManager::getInstance()->stopDownload(_songID);
}

// JBSongWidget::onDelete: the song cannot be deleted while a NONG is set
void CustomSongWidget::onDelete()
{
	if (!m_nongs)
	{
		onDeleteGD();
		return;
	}
	if (!m_nongs->isDefaultActive())
		AlertLayer::create("Cannot delete", "Cannot delete song while a NONG is set. Change to default song first.", "Ok", nullptr)->show();
	else
		onDeleteGD();
}

// onDelete (:293386-293409)
void CustomSongWidget::onDeleteGD()
{
	auto alert = AlertLayer::create("Delete Song", "Do you want to delete this song?", "Cancel", "Delete", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		MusicDownloadManager::getInstance()->deleteSong(_songID);
		updateSongInfo();
	});
	alert->show();
}

// onGetSongInfo (:293892-293910)
void CustomSongWidget::onGetSongInfo()
{
	_getInfoBtn->setEnabled(false);
	_unknown = true;
	updateSongInfo();
	MusicDownloadManager::getInstance()->getSongInfo(_songID, false);
}

// updateWithMultiAssets (:296847): the comma-separated song / SFX ids with their downloaded state
void CustomSongWidget::updateWithMultiAssetsGD(const std::string& songs, const std::string& sfx, int totalBytes)
{
	if (!_hasMultiAssets && songs.empty() && sfx.empty())
		return;
	m_songs.clear();
	m_sfx.clear();
	_totalBytes = totalBytes;
	auto split = [](const std::string& s) {
		std::vector<std::string> out;
		size_t p = 0;
		while (true)
		{
			const size_t q = s.find(',', p);
			std::string part = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
			if (!part.empty() || p != s.size())
				out.push_back(part);
			if (q == std::string::npos)
				break;
			p = q + 1;
		}
		return out;
	};
	auto mdm = MusicDownloadManager::getInstance();
	for (const std::string& s : split(songs))
	{
		const int id = std::atoi(s.c_str());
		m_songs[id] = mdm->isSongDownloaded(id);
	}
	for (const std::string& s : split(sfx))
	{
		const int id = std::atoi(s.c_str());
		m_sfx[id] = mdm->isSFXDownloaded(id);
	}
	updateMultiAssetInfo(true);
}

// formatBytes (:391200): B / KB / MB, "%0.1f %s"
static std::string formatBytes(int bytes)
{
	static const char* units[] = {"B", "KB", "MB"};
	int unit = 0;
	float v = (float)bytes;
	while (std::roundf(v * 0.00097656f) >= 1.f && unit != 2)
	{
		unit++;
		v *= 0.00097656f;
	}
	return fmt::sprintf("%0.1f %s", v, units[unit]);
}

// updateMultiAssetInfo (:295828)
void CustomSongWidget::updateMultiAssetInfoGD(bool updateSong)
{
	int downloaded = 0;
	for (auto& [id, d] : m_songs)
		if (d) downloaded++;
	for (auto& [id, d] : m_sfx)
		if (d) downloaded++;
	const int total = (int)(m_songs.size() + m_sfx.size());
	_hasMultiAssets = !m_songs.empty() || !m_sfx.empty();
	_notAllDownloaded = _hasMultiAssets && downloaded < total;
	if (_hasMultiAssets)
	{
		std::string text = fmt::sprintf("Songs: %i  SFX: %i  Size: %s", (int)m_songs.size(), (int)m_sfx.size(), formatBytes(_totalBytes));
		if (downloaded > 0 && total > downloaded)
			text = fmt::sprintf("%s (%i/%i)", text, downloaded, total);
		_songIDLabel->setString(text);
		GameToolbox::limitLabelWidth(_songIDLabel, 230.f, 0.4f, 0.f);
	}
	if (updateSong)
		updateSongInfo();
}

// JBSongWidget::updateWithMultiAssets
void CustomSongWidget::updateWithMultiAssets(std::string songs, std::string sfx, int totalBytes)
{
	updateWithMultiAssetsGD(songs, sfx, totalBytes);
	m_songIds = songs;
	m_sfxIds = sfx;
	fixMultiAssetSize();
	if (_isRobtopSong)
		return;
	if (!m_nongs)
	{
		if (auto res = NongManager::get().getNongs(songInfoID()))
		{
			m_nongs = res.value();
			createSongLabels(m_nongs);
		}
	}
	else
		createSongLabels(m_nongs);
}

// JBSongWidget::updateMultiAssetInfo
void CustomSongWidget::updateMultiAssetInfo(bool updateSong)
{
	updateMultiAssetInfoGD(updateSong);
	fixMultiAssetSize();
}

void CustomSongWidget::setLevelID(int levelID)
{
	m_levelID = levelID;
	setVerifiedUI();
}

// Set the disc to show the song is verified. The function only works if there is a verified song.
void CustomSongWidget::setVerifiedUI()
{
	if (!m_levelID.has_value())
		return;
	std::vector<int> songIDs;
	songIDs.reserve(m_songs.size() + 1);
	for (auto& kv : m_songs)
		songIDs.push_back(kv.first);
	int id = songInfoID();
	if (_isRobtopSong)
	{
		id++;
		id = -id;
	}
	songIDs.push_back(id);
	const bool isVerified = !NongManager::get().getVerifiedNongsForLevel(m_levelID.value(), songIDs).empty();
	if (!isVerified)
		return;
	if (m_sprRays)
		m_sprRays->setVisible(true);
	if (m_btnDisc)
	{
		// CCMenuItemSpriteExtra::setSprite: the new normal image, the item resized to it
		Sprite* sprDiscGold = widgets::spriteFrame("fleym.nongd/JB_PinDiscGold.png");
		sprDiscGold->setScale(0.7f);
		auto old = m_btnDisc->getSprite();
		m_btnDisc->setNormalImage(sprDiscGold);
		m_btnDisc->m_pSprite = sprDiscGold;
		m_btnDisc->m_fUnselectedScale = 0.7f;
		m_btnDisc->m_fSelectedScale = 0.7f * m_btnDisc->m_fScaleMult;
		const Size size(sprDiscGold->getContentSize().width * 0.7f, sprDiscGold->getContentSize().height * 0.7f);
		sprDiscGold->setAnchorPoint({.5f, .5f});
		sprDiscGold->setPosition(Vec2(size.width, size.height) / 2);
		m_btnDisc->setContentSize(size);
		(void)old;
	}
}

void CustomSongWidget::maybeChangeDownloadedMark(Nongs* nongs)
{
	if (m_songs.empty())
		return;
	const auto optPath = nongs->active()->path();
	if (auto found = m_songs.find(nongs->songID()); found != m_songs.end())
		found->second = optPath ? pathExists(optPath.value()) : false;
}

void CustomSongWidget::onFixMultiAssetSizeFinished(const std::string& value, bool alterEnqueued)
{
	m_lastMultiAssetValue = value;
	if (alterEnqueued)
	{
		m_isCalculatingMultiAssetSize = false;
		if (m_enqueuedMultiAssetTask)
		{
			m_enqueuedMultiAssetTask = false;
			fixMultiAssetSize();
		}
	}
	if (!_songIDLabel)
		return;
	int downloaded = 0, total = 0;
	for (auto& kv : m_songs)
	{
		total++;
		if (kv.second) downloaded++;
	}
	for (auto& kv : m_sfx)
	{
		total++;
		if (kv.second) downloaded++;
	}
	std::string label;
	if (downloaded != total)
		label = fmt::format("Songs: {}  SFX: {}  Size: {} ({}/{})", m_songs.size(), m_sfx.size(), value, downloaded, total);
	else
		label = fmt::format("Songs: {}  SFX: {}  Size: {}", m_songs.size(), m_sfx.size(), value);
	_songIDLabel->setString(label);
}

void CustomSongWidget::fixMultiAssetSize()
{
	if ((m_songIds.empty() && m_sfxIds.empty()) || !Settings::get().fixEmptySize())
		return;
	if (m_isCalculatingMultiAssetSize)
	{
		if (!m_lastMultiAssetValue.empty())
			onFixMultiAssetSizeFinished(m_lastMultiAssetValue, false);
		m_enqueuedMultiAssetTask = true;
		return;
	}
	if (_songIDLabel && !m_lastMultiAssetValue.empty())
		onFixMultiAssetSizeFinished(m_lastMultiAssetValue, false);
	m_isCalculatingMultiAssetSize = true;
	RefPtr<CustomSongWidget> node(this);
	NongManager::get().getMultiAssetSizes(m_songIds, m_sfxIds, [node](std::string result) { node->onFixMultiAssetSizeFinished(result); });
}

void CustomSongWidget::restoreUI()
{
	if (m_pinMenu)
	{
		m_pinMenu->removeFromParent();
		m_pinMenu = nullptr;
	}
	if (m_labelMenu)
	{
		_title->setVisible(true);
		m_labelMenu->removeFromParent();
		m_labelMenu = nullptr;
	}
	resetIdAndSizeLabel();
}

void CustomSongWidget::setupJBSW()
{
	if (!m_songs.empty())
		getMultiAssetSongInfo();
	const int id = songInfoID();
	const int adjustedId = NongManager::get().adjustSongID(id, _isRobtopSong);
	if (adjustedId == 0)
	{
		restoreUI();
		return;
	}
	Nongs* nongs = nullptr;
	if (!NongManager::get().hasSongID(adjustedId))
	{
		// the song object: the stored info of a custom song (nullptr = unknown), the track's for a RobTop song
		SongInfo robtop;
		const SongInfo* obj = nullptr;
		if (_isRobtopSong)
		{
			robtop.songID = _officialID;
			robtop.songName = LevelTools::getAudioTitle(_officialID);
			robtop.artistName = LevelTools::getNameForArtist(LevelTools::getArtistForAudio(_officialID));
			obj = &robtop;
		}
		else
			obj = MusicDownloadManager::getInstance()->getSongInfoObject(id);
		auto res = NongManager::get().initSongID(obj, id, _isRobtopSong);
		if (res.isErr())
		{
			AlertLayer::create("Error",
							   fmt::format("Failed to initialize Jukebox data for this song ID. Please open a help thread on the Discord server "
										   "if this keeps happening. Error: {}",
										   res.unwrapErr()),
							   "Ok", nullptr)
				->show();
			restoreUI();
			return;
		}
		nongs = res.unwrap();
	}
	else
		nongs = NongManager::get().getNongs(adjustedId).value();
	m_nongs = nongs;
	createSongLabels(nongs);
}

void CustomSongWidget::getMultiAssetSongInfo()
{
	for (auto& kv : m_songs)
	{
		Nongs* nongs = nullptr;
		if (!NongManager::get().hasSongID(kv.first))
		{
			auto result = NongManager::get().initSongID(nullptr, kv.first, false);
			if (result.isErr())
				continue;
			nongs = result.unwrap();
		}
		else
			nongs = NongManager::get().getNongs(kv.first).value();
		m_assetNongData[kv.first] = nongs;
	}
}

void CustomSongWidget::resetIdAndSizeLabel()
{
	if (!_songIDLabel)
		return;
	if (m_songs.empty() && m_sfx.empty())
	{
		const SongInfo* info = _isRobtopSong ? nullptr : MusicDownloadManager::getInstance()->getSongInfoObject(_songID);
		_songIDLabel->setString(fmt::format("SongID: {}  Size: {}MB", songInfoID(), info ? info->fileSize : 0.f));
	}
	else
	{
		int downloaded = 0, total = 0;
		for (auto& [k, v] : m_songs)
		{
			total++;
			if (v) downloaded++;
		}
		for (auto& [k, v] : m_sfx)
		{
			total++;
			if (v) downloaded++;
		}
		if (downloaded != total)
			_songIDLabel->setString(fmt::format("Songs: {}  SFX: {}  Size: 0.00MB ({}/{})", m_songs.size(), m_sfx.size(), downloaded, total));
		else
			_songIDLabel->setString(fmt::format("Songs: {}  SFX: {}  Size: 0.0MB", m_songs.size(), m_sfx.size()));
	}
}

void CustomSongWidget::updateIdAndSizeLabel(Nongs* nongs)
{
	if (!m_songs.empty() || !m_sfx.empty())
		return;
	Song* active = nongs->active();
	auto activePathOpt = active->path();
	const int songID = NongManager::get().adjustSongID(nongs->songID(), _isRobtopSong);
	if (!activePathOpt)
		return;
	const auto activePath = activePathOpt.value();
	std::string sizeText;
	const SongInfo* info = _isRobtopSong ? nullptr : MusicDownloadManager::getInstance()->getSongInfoObject(_songID);
	if (pathExists(activePath))
		sizeText = NongManager::get().getFormattedSize(activePath);
	else if (info || !_isRobtopSong)
		sizeText = fmt::format("{:.2f}MB", info ? info->fileSize : 0.f);
	else
		sizeText = "N/A";
	std::string idDisplay;
	if (nongs->isDefaultActive())
	{
		const int displayId = songID < 0 ? -songID - 1 : songID;
		idDisplay = fmt::format("{}{}", songID < 0 ? "(R) " : "", displayId);
	}
	else
		idDisplay = songID < 0 ? "(R) NONG" : "NONG";
	_songIDLabel->setString(fmt::format("SongID: {}  Size: {}", idDisplay, sizeText));
}

void CustomSongWidget::addPopupOpener(Nongs* nongs)
{
	Song* active = nongs->active();
	if (m_pinMenu)
	{
		m_pinMenu->removeFromParent();
		m_pinMenu = nullptr;
	}
	if (m_labelMenu)
	{
		m_labelMenu->removeFromParent();
		m_labelMenu = nullptr;
	}
	using namespace widgets;
	if (Settings::get().oldLabelDisplay())
	{
		m_labelMenu = GDMenu::create();
		m_labelMenu->setName("fleym.nongd/nong-menu");
		m_labelMenu->setIgnoreAnchorPointForPosition(false);
		auto label = GLabel::create(active->metadata()->name, "bigFont.fnt");
		label->setName("fleym.nongd/song-name-label");
		auto btn = MenuItemSpriteExtra::create(label, [this](Node*) { addNongLayer(); });
		btn->setName("fleym.nongd/nong-button");
		m_labelMenu->addChild(btn);
		m_labelMenu->setAnchorPoint(_title->getAnchorPoint());
		m_labelMenu->setContentSize(_title->getContentSize());
		m_labelMenu->setScale(_title->getScale());
		m_labelMenu->setPosition(_title->getPosition());
		setLayout(m_labelMenu, SimpleRowLayout::create()->setMainAxisScaling(AxisScaling::Scale)->setCrossAxisScaling(AxisScaling::Scale));
		_title->setVisible(false);
		addChild(m_labelMenu);
	}
	else
	{
		const Vec2 pos = _title->getPosition() + Vec2(-9.0f, 13.0f);
		m_pinMenu = GDMenu::create();
		m_pinMenu->setName("fleym.nongd/nong-menu");

		Sprite* sprRays = spriteFrame("fleym.nongd/JB_PinDiscRays.png");
		Sprite* sprDisc = spriteFrame("fleym.nongd/JB_PinDisc.png");
		sprDisc->setScale(0.7f);
		sprRays->setScale(0.7f * 1.15f);
		sprDisc->setName("fleym.nongd/nong-pin");

		auto btnDisc = OnlineUI::item(sprDisc, [this](Node*) { addNongLayer(); });
		btnDisc->setName("fleym.nongd/nong-button");

		sprRays->setName("fleym.nongd/nong-pin-rays");
		sprRays->setLocalZOrder(-1);
		sprRays->setAnchorPoint({0.5f, 0.5f});
		sprRays->setVisible(false);

		m_sprRays = sprRays;
		m_btnDisc = btnDisc;

		addChildAtPosition(m_pinMenu, sprRays, Anchor::Center);
		static constexpr float rotationDuration = 80.0f;
		sprRays->runAction(RepeatForever::create(RotateBy::create(rotationDuration, 360)));

		m_pinMenu->setAnchorPoint({0.5f, 0.5f});
		m_pinMenu->setIgnoreAnchorPointForPosition(false);
		addChildAtPosition(m_pinMenu, btnDisc, Anchor::Center);
		m_pinMenu->setContentSize({btnDisc->getContentSize().width * btnDisc->getScaleX(), btnDisc->getContentSize().height * btnDisc->getScaleY()});
		setLayout(m_pinMenu, AnchorLayout::create());

		m_pinMenu->setPosition(pos);
		addChild(m_pinMenu);
		setVerifiedUI();
	}
}

void CustomSongWidget::createSongLabels(Nongs* nongs)
{
	addPopupOpener(nongs);
	updateIdAndSizeLabel(nongs);
}

void CustomSongWidget::addNongLayer()
{
	if (!m_songs.empty())
		getMultiAssetSongInfo();
	std::vector<int> ids;
	int id = songInfoID();
	if (_isRobtopSong)
	{
		id++;
		id = -id;
	}
	if (m_songs.size() > 1)
	{
		for (auto& kv : m_songs)
		{
			if (!NongManager::get().getNongs(kv.first).has_value())
				return;
			ids.push_back(kv.first);
		}
	}
	else
		ids.push_back(id);
	auto layer = NongDropdownLayer::create(ids, this, id, m_levelID);
	if (!layer)
		return;
	layer->show();
}
