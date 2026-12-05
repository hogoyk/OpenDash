#pragma once

#include <set>
#include <string>
#include <vector>

#include "PopupLayer.h"
#include "MusicDownloadManager.h"

namespace ax
{
	class Label;
	class Menu;
	namespace ui { class ScrollView; }
}
class MenuItemSpriteExtra;

// GD 2.209 NewsPopup (init FUN_14049a9f0): the main menu's news, one MusicDownloadManager::getNews entry per page;
// images come from the custom content server into <writable>/news.
class NewsPopup : public PopupLayer
{
public:
	static NewsPopup* create();
	// the same popup for entries of our own (the web release notes), one page each with its own header: no news download,
	// no read marks; entries with an id above `seenID` get the new-entry icon
	static NewsPopup* create(std::vector<GJNewsEntry> entries, std::vector<std::string> headers, int seenID);
	~NewsPopup() override;

private:
	bool init();
	bool _fixed = false;
	std::vector<std::string> _headers;
	ax::Label* _headerLabel = nullptr;
	// FUN_14049b2d0 (@0x49b2d0): copies the news, marks the latest id read (GameManager "newsLastReadID") and shows the
	// current page again
	void reloadNews();
	// FUN_14049b4d0 (@0x49b4d0): builds page `page` (clamped) into the scroll layer
	void showPage(int page);
	// FUN_14049c730 (@0x49c730): starts the downloads of a page's images that are neither failed nor on disk
	void preloadPage(int page);
	// FUN_14049c920 (@0x49c920): page `page` has an item with this image file
	bool pageHasImage(int page, const std::string& file) const;
	// FUN_14049cab0 (@0x49cab0): an item button (tag = item index)
	void onItem(ax::Node* sender);

	std::vector<GJNewsEntry> _news;   // +0x2a8
	int _page = 0;                    // +0x2c0
	int _lastReadID = 0;              // +0x2c4: newsLastReadID when the popup opened (new-entry icon)
	ax::ui::ScrollView* _scroll = nullptr;   // +0x2c8
	ax::Node* _content = nullptr;            // the scroll layer's content layer (+0x1a0), origin at its top-left
	ax::Menu* _pageMenu = nullptr;           // +0x2d0
	ax::Label* _pageLabel = nullptr;         // +0x2e0 "%i of %i"
	ax::Label* _loadingLabel = nullptr;      // +0x2e8 "Loading news..."
	MenuItemSpriteExtra* _prevBtn = nullptr; // +0x2f0
	MenuItemSpriteExtra* _nextBtn = nullptr; // +0x2f8
	std::string _url;                        // +0x300: the link the open alert opens
	std::set<std::string> _failedImages;     // +0x320
	std::set<std::string> _loadedTextures;   // +0x330 (released when the popup goes)
};
