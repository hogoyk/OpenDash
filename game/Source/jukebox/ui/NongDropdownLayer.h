#pragma once

// jukebox/ui/nong_dropdown_layer.hpp/.cpp: the NONG popup (Popup 420 x 280, GJ_square01) opened by the song widget's disc.

#include <optional>
#include <vector>

#include "widgets/Widgets.h"
#include "jukebox/JBEvents.h"
#include "jukebox/Nong.h"

class CustomSongWidget;

namespace jukebox
{

class NongList;

class NongDropdownLayer : public widgets::Popup
{
public:
	static NongDropdownLayer* create(std::vector<int> ids, CustomSongWidget* parent, int defaultSongID, std::optional<int> levelID);

	void onSelectSong(int songID);
	void onDiscord();
	void addSong(Nongs&& song, bool popup = true);

protected:
	bool init(float width, float height, std::vector<int> ids, CustomSongWidget* parent, int defaultSongID, std::optional<int> levelID,
			  const char* bg);
	void createList();
	ax::Vec2 getCellSize() const { return {320.f, 60.f}; }
	void deleteAllNongs();
	void onSettings();
	void openAddPopup();

	std::vector<int> m_songIDS;
	std::optional<int> m_currentSongID;
	int m_defaultSongID = 0;
	ax::RefPtr<CustomSongWidget> m_parentWidget;
	NongList* m_list = nullptr;
	std::optional<int> m_levelID;

	MenuItemSpriteExtra* m_addBtn = nullptr;
	MenuItemSpriteExtra* m_discordBtn = nullptr;
	MenuItemSpriteExtra* m_deleteBtn = nullptr;
	ax::Menu* m_bottomRightMenu = nullptr;

	event::SongError::Handle m_songErrorListener;
	event::GetSongInfo::Handle m_songInfoListener;
	event::SongDownloadFailed::Handle m_downloadFailedListener;
};

}  // namespace jukebox
