#pragma once
#include "PopupLayer.h"

class MenuItemSpriteExtra;

// GD TutorialLayer (2.2091 0x66f200): the "How To Play" window, five pages of an image and a text under a title
class TutorialLayer : public PopupLayer
{
public:
	static TutorialLayer* create();
	bool init();
	void loadPage(int page);
	void onNext();
	// onClose also drops the shown page's texture (as GD does), then closes the popup
	void close() override;

private:
	ax::Layer* _tutorialLayer = nullptr;       // m_tutorialLayer: what changes from page to page
	MenuItemSpriteExtra* _nextButton = nullptr;
	MenuItemSpriteExtra* _exitButton = nullptr;
	int _page = 0;                             // m_page: 0 before the first page
	void removePageTexture();
};
