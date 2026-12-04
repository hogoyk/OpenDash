#pragma once

// jukebox/ui/list/nong_list.hpp/.cpp: the list in the NONG popup - the song cells of a multi-song level, or one song's
// default song, stored NONGs and downloadable index NONGs, with the search bar.

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "axmol/scene/Node.h"
#include "jukebox/JBEvents.h"
#include "jukebox/Nong.h"

class MenuItemSpriteExtra;
namespace ax
{
class Menu;
namespace ui
{
class Scale9Sprite;
}
}  // namespace ax
namespace widgets
{
class ScrollLayer;
class TextInput;
}  // namespace widgets

namespace jukebox
{

class NongList : public ax::Node
{
public:
	static NongList* create(std::vector<int> songIds, const ax::Vec2& size, std::optional<int> levelID,
							std::function<void(std::optional<int>)> onListTypeChange = {});

	void scrollToTop();
	void setCurrentSong(int songId);
	void build();
	void onBack();
	void onSelectSong(int songId);

protected:
	bool init(std::vector<int> songIds, const ax::Vec2& size, std::optional<int> levelID, std::function<void(std::optional<int>)> onListTypeChange);
	void addNoLocalSongsNotice(bool liveInsert = false);
	void addSongToList(Song* nong, Nongs* parent, bool liveInsert = false);
	void addIndexSongToList(index::IndexSongMetadata* song, Nongs* parent);
	void onDownloadFinish(std::optional<index::IndexSongMetadata*> indexSource, Song* destination);
	void onNongDeleted(int gdId, const std::string& uniqueId);
	void onSongAdded(Nongs* nongs, Song* song);
	void onIndexesLoaded();
	// This just moves the list up by 0.00001. That's it. Don't ask.
	void updateLayoutAndFixWeirdDisplay() const;
	bool matchesSearch(std::string_view name) const;

	static constexpr float s_padding = 10.0f;
	static constexpr float s_itemSize = 60.f;
	static constexpr float s_searchBarHeight = 30.0f;

	std::vector<int> m_songIds;
	widgets::ScrollLayer* m_list = nullptr;
	ax::ui::Scale9Sprite* m_bg = nullptr;
	std::optional<int> m_currentSong;
	std::optional<int> m_levelID;
	ax::Menu* m_backMenu = nullptr;
	MenuItemSpriteExtra* m_backBtn = nullptr;
	std::function<void(std::optional<int>)> m_onListTypeChange;
	widgets::TextInput* m_searchInput = nullptr;
	std::string m_searchQuery;

	event::IndexesLoaded::Handle m_indexesLoadedListener;
	event::SongDownloadFinished::Handle m_downloadFinishedListener;
	event::NongDeleted::Handle m_nongDeletedListener;
	event::ManualSongAdded::Handle m_nongAddedListener;
};

}  // namespace jukebox
