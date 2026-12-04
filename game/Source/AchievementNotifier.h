#pragma once

#include "axmol/scene/Node.h"
#include "axmol/base/Vector.h"

namespace ax
{
	class LayerColor;
	class Label;
	class Scene;
	class Sprite;
	namespace ui { class Scale9Sprite; }
}
class TextArea;

// GD AchievementBar (PC 2.2081 init 0x806c0): the banner that drops in at the top - icon, title, description - then
// fades. `icon` is a quest sprite frame (`quest`, gold title), "<type>_<id>" of an unlocked item, or anything else.
class AchievementBar : public ax::Node
{
public:
	static AchievementBar* create(const char* title, const char* desc, const char* icon, bool quest);
	bool init(const char* title, const char* desc, const char* icon, bool quest);
	void show();
	// the background, icon, title and description (not the glow / flash, which fade on their own)
	void setOpacity(uint8_t opacity) override;

	ax::LayerColor* _layerColor = nullptr;          // +0x158 (everything is inside; centred at the bar's middle)
	float _offsetUnused = 0.f;                      // +0x160 (86)
	ax::Scene* _nextScene = nullptr;                // +0x168 (AchievementNotifier::willSwitchToScene)
	ax::ui::Scale9Sprite* _bg = nullptr;            // +0x170 GJ_square01 / GJ_square02 (quest)
	ax::ui::Scale9Sprite* _bg2 = nullptr;           // +0x178 the additive square02b flash
	ax::Sprite* _achievementGlowSprite = nullptr;   // +0x180
	ax::Node* _achievementSprite = nullptr;         // +0x188 (a sprite, or a GJItemIcon)
	ax::Label* _titleLabel = nullptr;               // +0x190
	TextArea* _achievementDescription = nullptr;    // +0x198

};

// GD AchievementNotifier (PC 2.2081 0x3ab00, gd-ida-decomp.cpp :21549): shows queued achievement bars one at a time,
// 3.2 s each; a bar moves along with scene switches (ax::Director::s_odWillSwitchToScene = GD's willSwitchToScene).
class AchievementNotifier : public ax::Node
{
public:
	static AchievementNotifier* sharedState();
	bool init() override;
	void notifyAchievement(const char* title, const char* desc, const char* icon, bool quest);
	void showNextAchievement();
	void achievementDisplayFinished();
	void willSwitchToScene(ax::Scene* scene);

	ax::Scene* _nextScene = nullptr;                       // +0x140
	ax::Vector<AchievementBar*> _achievementBarArray;      // +0x148
	AchievementBar* _activeAchievementBar = nullptr;       // +0x150

};
