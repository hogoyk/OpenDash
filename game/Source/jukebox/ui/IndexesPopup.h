#pragma once

// jukebox/ui/indexes_popup.hpp/.cpp + list/index_cell.hpp/.cpp: the index list editor of the "Indexes" setting (Popup 320 x 240);
// closing hands the list back.

#include <functional>
#include <vector>

#include "widgets/Widgets.h"
#include "jukebox/Nong.h"

class MenuItemToggler;

namespace widgets
{
class ScrollLayer;
}

namespace jukebox
{

class IndexesPopup;

class IndexCell : public ax::Node
{
public:
	static IndexCell* create(IndexesPopup* parentPopup, index::IndexSource* index, std::function<void()> onDelete, const ax::Vec2& size);
	void updateUI();
	void onToggle();
	void onDelete();

protected:
	bool init(IndexesPopup* parentPopup, index::IndexSource* index, std::function<void()> onDelete, const ax::Vec2& size);
	IndexesPopup* m_parentPopup = nullptr;
	index::IndexSource* m_index = nullptr;
	std::function<void()> m_onDelete;
	MenuItemToggler* m_toggleButton = nullptr;
};

using IndexesCallback = std::function<void(std::vector<index::IndexSource>)>;

class IndexesPopup : public widgets::Popup
{
public:
	static IndexesPopup* create(std::vector<index::IndexSource> indexes, IndexesCallback setIndexesCallback);
	void onClose(ax::Object* sender) override;

protected:
	bool init(std::vector<index::IndexSource> indexes, IndexesCallback setIndexesCallback);
	void createList();
	ax::Vec2 getPopupSize() const { return {320.f, 240.f}; }
	void onAdd();

	std::vector<index::IndexSource> m_indexes;
	IndexesCallback m_setIndexesCallback;
	widgets::ScrollLayer* m_list = nullptr;
};

}  // namespace jukebox
