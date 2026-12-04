#pragma once

#include <vector>

#include "PopupLayer.h"

class GDTextInput;
class LevelSearchLayer;
class MenuItemSpriteExtra;

namespace ax
{
	class Label;
	class Menu;
}

// GD MoreSearchLayer ("Advanced Options", init gd-ida-decomp.cpp:244307-244830): the filter toggles and
// the song filter (official track picker / custom song id).
class MoreSearchLayer : public PopupLayer
{
public:
	static MoreSearchLayer* create();
	// MoreSearchLayer::init (2.2081 0x312bd0, virtual in GD): FLAlertLayer's init, then the popup's children (initLayer)
	bool init() override;
	void close() override;

private:
	bool initLayer();
	void addToggle(const char* text, const char* key, ax::Vec2 world);
	void onSongFilter(bool fromButton);
	void onSongMode(int tag);
	void toggleSongNodes(bool custom, bool hidden);
	void updateAudioLabel();
	void selectSong(int song);

	ax::Menu* _menu = nullptr;
	ax::Label* _songLabel = nullptr;
	GDTextInput* _songInput = nullptr;
	MenuItemSpriteExtra* _normalBtn = nullptr;
	MenuItemSpriteExtra* _customBtn = nullptr;
	std::vector<ax::Node*> _selectNodes;   // +524
	std::vector<ax::Node*> _officialNodes; // +528
	std::vector<ax::Node*> _customNodes;   // +532

};

// GD DemonFilterSelectLayer (init :240989-241131): Any / Easy / Medium / Hard / Insane / Extreme.
class DemonFilterSelectLayer : public PopupLayer
{
public:
	// create(delegate) sets the delegate, then init (GD's virtual init, 2.2081 0x317950) builds the popup
	static DemonFilterSelectLayer* create(LevelSearchLayer* delegate);
	bool init() override;
	void close() override;

private:
	bool initLayer();
	void selectRating(int tag);

	LevelSearchLayer* _delegate = nullptr;
	std::vector<MenuItemSpriteExtra*> _items;
	int _selected = 0;

};
