#pragma once

#include <functional>
#include <vector>

#include "PopupLayer.h"

class GameObject;
namespace ax
{
	class Label;
	namespace ui
	{
		class ListView;
	}
}

// GD 2.2091 StartPosBrowser (FLAlertLayer; Android init 0x7d6db0, setupList 0x7d6a04, updatePageLabel 0x7d664c, cellPerformedAction
// 0x7d528c; PC create inlined in PauseLayer 0x4d9150): "Select StartPos", OptionsCell rows ("No StartPos" + "<i>: <name>").
class StartPosBrowser : public PopupLayer
{
public:
	using SelectedFn = std::function<void(int index)>;   // StartPosBrowserDelegate::startPosSelected(browser, index, obj)
	static StartPosBrowser* create(const std::vector<GameObject*>& startPositions, int selected, SelectedFn onSelected);

	void onKeyBack() override { onClose(); }

private:
	bool init(const std::vector<GameObject*>& startPositions, int selected, SelectedFn onSelected);
	void setupList();
	void updatePageLabel();
	void cellToggled(int index);   // OptionsCell::onToggleOption -> cellPerformedAction(cell, 0x18, 1)
	void onClose();

	std::vector<GameObject*> _startPositions;   // +0x2a8
	int _selected = 0;                          // +0x2b8
	ax::Node* _listLayer = nullptr;             // +0x2b0 (GJCommentListLayer)
	ax::Label* _totalLabel = nullptr;           // +0x2c0
	SelectedFn _onSelected;                     // +0x2c8 delegate
};
