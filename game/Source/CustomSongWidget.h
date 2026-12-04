#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "axmol/scene/Node.h"
#include "jukebox/JBEvents.h"

class MenuItemSpriteExtra;

namespace ax
{
	class Label;
	class Menu;
	class Sprite;
}

namespace jukebox
{
	class Nongs;
}

// GD CustomSongWidget (init gd-ida-decomp.cpp:294778) as LevelInfoLayer uses it: song title / artist / id + size, custom song download states, one download
// button for a 2.2 multi-asset level's missing songs and SFX. Jukebox (JBSongWidget) adds the NONG disc button, active NONG labels and the real multi-asset size.
class CustomSongWidget : public ax::Node
{
public:
	// songID > 0: a custom (Newgrounds / library) song; otherwise the official track `officialID`
	static CustomSongWidget* create(int songID, int officialID);
	~CustomSongWidget() override;

	void onDownload();
	void onMore();
	// MusicDownloadManager::showTOS 0x484c30: "I Accept" sets gv 0016, then accepted runs
	static void showTOS(std::function<void()> accepted);
	bool isSongDownloaded() const;

	// CustomSongWidget::updateWithMultiAssets(songIDs, sfxIDs, songSize) (+ the Jukebox hook)
	void updateWithMultiAssets(std::string songs, std::string sfx, int totalBytes);
	// CustomSongWidget::updateMultiAssetInfo (+ the Jukebox hook)
	void updateMultiAssetInfo(bool updateSong);
	// JBSongWidget::setLevelID (JBLevelInfoLayer::init)
	void setLevelID(int levelID);

	// m_songs / m_sfx: every asset of a multi-asset level and whether it is downloaded
	std::map<int, bool> m_songs;
	std::map<int, bool> m_sfx;

private:
	bool init(int songID, int officialID);
	void updateSongInfo();
	void updateSongInfoGD();
	void updateWithMultiAssetsGD(const std::string& songs, const std::string& sfx, int totalBytes);
	void updateMultiAssetInfoGD(bool updateSong);
	void positionInfoObjects();
	void startDownload();
	void startMonitorDownload();
	void updateDownloadProgress(float dt);
	void updateProgressBar(float percent);
	void downloadFailed();
	void updateError(int error);
	void showError(bool fast);
	void onCancelDownload();
	void onDelete();
	void onDeleteGD();
	void onGetSongInfo();
	// multi-asset downloads
	void startMultiAssetDownload();
	void processNextMultiAsset();
	void downloadAssetFinished(int id, int type);
	void downloadAssetFailed(int id, int type);

	// JBSongWidget
	void setVerifiedUI();
	void maybeChangeDownloadedMark(jukebox::Nongs* nongs);
	void onFixMultiAssetSizeFinished(const std::string& value, bool alterEnqueued = true);
	void fixMultiAssetSize();
	void restoreUI();
	void setupJBSW();
	void getMultiAssetSongInfo();
	void resetIdAndSizeLabel();
	void updateIdAndSizeLabel(jukebox::Nongs* nongs);
	void addPopupOpener(jukebox::Nongs* nongs);
	void createSongLabels(jukebox::Nongs* nongs);
	void addNongLayer();
	// m_songInfoObject->m_songID: the custom song ID, or the official track for a RobTop song
	int songInfoID() const { return _isRobtopSong ? _officialID : _songID; }

	int _songID = 0;
	int _officialID = 0;
	bool _isRobtopSong = false;
	bool _waitingForInfo = false;   // +351: download right after the song info arrives
	bool _unknown = false;          // SongInfoObject +304: no info loaded yet

	ax::Menu* _menu = nullptr;
	ax::Label* _title = nullptr;
	ax::Label* _artist = nullptr;
	ax::Label* _songIDLabel = nullptr;
	ax::Label* _error = nullptr;
	MenuItemSpriteExtra* _downloadBtn = nullptr;
	MenuItemSpriteExtra* _cancelBtn = nullptr;
	MenuItemSpriteExtra* _deleteBtn = nullptr;
	MenuItemSpriteExtra* _getInfoBtn = nullptr;
	MenuItemSpriteExtra* _moreBtn = nullptr;   // +0x1a8 (onMore: SongInfoLayer)
	ax::Sprite* _groove = nullptr;
	ax::Sprite* _bar = nullptr;

	// multi-asset state (+373 m_hasMultiAssets, +374 not all downloaded, +436 m_totalBytes, +424 the download queue,
	// +440 the song whose info is fetched before downloading it)
	bool _hasMultiAssets = false;
	bool _notAllDownloaded = false;
	int _totalBytes = 0;
	struct AssetAction
	{
		int id;
		int type;    // 1 song, 2 SFX
		int fails;
	};
	std::vector<AssetAction> _assetActions;
	int _pendingInfoSongID = 0;

	// JBSongWidget::Fields
	jukebox::Nongs* m_nongs = nullptr;
	ax::Menu* m_labelMenu = nullptr;
	ax::Menu* m_pinMenu = nullptr;
	std::string m_songIds;
	std::string m_sfxIds;
	bool m_firstRun = true;
	ax::Sprite* m_sprRays = nullptr;
	std::string m_lastMultiAssetValue;
	bool m_isCalculatingMultiAssetSize = false;
	bool m_enqueuedMultiAssetTask = false;
	MenuItemSpriteExtra* m_btnDisc = nullptr;
	std::unordered_map<int, jukebox::Nongs*> m_assetNongData;
	std::optional<int> m_levelID;
	jukebox::event::IndexesLoaded::Handle m_indexesLoadedListener;
	jukebox::event::SongStateChanged::Handle m_songStateListener;
};
