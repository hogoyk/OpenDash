#pragma once

#include "axmol/2d/Layer.h"

class MenuItemSpriteExtra;
class MenuGameLayer;

namespace ax
{
	class Scene;
	class Label;
	class Sprite;
}

class MenuLayer : public ax::Layer
{
public:
	static ax::Scene* scene();
	bool init() override;
	bool initMenu();
	static MenuLayer* create();

	~MenuLayer() override;

	// MenuLayer::onPlay / onGarage / onCreator (2.2091 0x474b80 / 0x474f90 / 0x474f00): the first-open flags, then a 0.5 s fade
	void onPlay();
	void onGarage();
	void onCreator();
	// MenuLayer::onMyProfile (0x4742c0): the profile page of the linked account
	void onMyProfile();
	// MenuLayer::updateUserProfileButton (2.2081 0x3351f0): button, name and hint only while an account is linked;
	// GJAccountManager::linkToAccount / unlink call it on the live menu.
	void updateUserProfileButton();
	static AX_DLL MenuLayer* s_current;   // GameManager m_menuLayer: the live main menu, nullptr otherwise

	// 2.2091 news button (MenuLayer FUN_140471290 @0x471290): NewsPopup, the More Games achievement, badge refresh
	void onNews();
	// FUN_140471650 (@0x471650): exMark_001 on the news sprite while GameManager "newsLastReadID" < the latest news id
	void updateNewsBadge();
	// MenuLayer::onQuit: the "Quit Game" alert
	void onQuit();
	// MenuLayer::onAchievements / onStats (0x4749d0 / 0x474de0): the drop-down at z 100
	void onAchievements();
	void onStats();
	// MenuLayer::onNewgrounds (0x475020): the "Newgrounds" alert
	void onNewgrounds();
	// MenuLayer::showTOS (0x474190): the TOSPopup, while UGV "30" is unset
	void showTOS();

	MenuGameLayer* _mgl = nullptr;
	MenuItemSpriteExtra* _profileBtn = nullptr;
	ax::Label* _profileLabel = nullptr;
	ax::Sprite* _viewProfileTxt = nullptr;
	ax::Sprite* _chrSelHint = nullptr;   // +0x1e0: GJ_chrSel_001, hidden while the profile button shows (2.209)
	ax::Sprite* _newsSprite = nullptr;   // +0x1e8: GJ_newsBtn_001 (the badge's parent)
	bool _showingTOS = false;            // m_showingTOS: Play / Garage / Creator do nothing until showTOS runs
};
