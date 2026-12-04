#pragma once

// jukebox/ui/list/nong_cell.hpp/.cpp + nong_cell_ui.hpp/.cpp: one song in the NONG list - name / artist / source line,
// the verified outline, and the edit / select / fix-default / download (with progress ring) / trash buttons.

#include <functional>
#include <optional>
#include <string>

#include "axmol/scene/Node.h"
#include "jukebox/JBEvents.h"
#include "jukebox/Nong.h"

class MenuItemSpriteExtra;
namespace ax
{
class Menu;
class ProgressTimer;
}  // namespace ax
namespace widgets
{
class GLabel;
}

namespace jukebox
{

// Fields are public because they are meant to be changed and then UI will update when build() is called.
class NongCellUI : public ax::Node
{
public:
	static NongCellUI* create(const ax::Vec2& size, std::function<void()> onSelect, std::function<void()> onTrash,
							  std::function<void()> onFixDefault, std::function<void()> onDownload, std::function<void()> onEdit);
	void build();
	void buildOnlyDownloadProgress();

	std::string m_songName = "None";
	std::string m_authorName = "None";
	std::string m_metadata;
	ax::Vec2 m_size;
	std::function<void()> m_onSelect, m_onTrash, m_onFixDefault, m_onDownload, m_onEdit;
	bool m_showSelectButton = false;
	bool m_showTrashButton = false;
	bool m_showFixDefaultButton = false;
	bool m_showDownloadButton = false;
	bool m_showEditButton = false;
	bool m_isVerified = false;
	bool m_isDownloaded = false;
	bool m_isSelected = false;
	bool m_isDownloading = false;
	float m_downloadProgress = 0;

protected:
	bool init(const ax::Vec2& size, std::function<void()> onSelect, std::function<void()> onTrash, std::function<void()> onFixDefault,
			  std::function<void()> onDownload, std::function<void()> onEdit);

	widgets::GLabel* m_songNameLabel = nullptr;
	widgets::GLabel* m_authorNameLabel = nullptr;
	widgets::GLabel* m_metadataLabel = nullptr;
	ax::Node* m_songInfoNode = nullptr;
	ax::Menu* m_buttonsMenu = nullptr;
	MenuItemSpriteExtra* m_selectButton = nullptr;
	MenuItemSpriteExtra* m_trashButton = nullptr;
	MenuItemSpriteExtra* m_fixButton = nullptr;
	MenuItemSpriteExtra* m_downloadButton = nullptr;
	MenuItemSpriteExtra* m_editButton = nullptr;
	ax::Node* m_downloadProgressContainer = nullptr;
	ax::ProgressTimer* m_downloadProgressTimer = nullptr;
};

class NongCell : public ax::Node
{
public:
	static NongCell* create(int gdSongID, const std::string& uniqueID, const ax::Vec2& size, std::optional<int> levelID,
							std::optional<index::IndexSongMetadata*> indexSongMetadataOpt);

protected:
	bool init(int gdSongID, const std::string& uniqueID, const ax::Vec2& size, std::optional<int> levelID,
			  std::optional<index::IndexSongMetadata*> indexSongMetadataOpt);
	bool initLocal();
	bool initIndex();
	void build();
	void onSelect();
	void onTrash();
	void onFixDefault();
	void onDownload();
	void onEdit();
	void deleteSong(bool onlyAudio);
	bool isIndex() const { return m_indexSongMetadataOpt.has_value(); }

	int m_songID = 0;
	std::string m_uniqueID;
	std::optional<int> m_levelID;
	std::optional<index::IndexSongMetadata*> m_indexSongMetadataOpt;
	NongCellUI* m_nongCell = nullptr;
	bool m_isDefault = false;
	bool m_isActive = false;
	bool m_isDownloaded = false;
	bool m_isDownloadable = false;
	bool m_isDownloading = false;
	bool m_isVerified = false;

	event::SongDownloadProgress::Handle m_progressListener;
	event::GetSongInfo::Handle m_songInfoListener;
	event::SongDownloadFinished::Handle m_downloadSuccessListener;
	event::SongDownloadFailed::Handle m_downloadFailedListener;
	event::SongStateChanged::Handle m_stateListener;
};

}  // namespace jukebox
