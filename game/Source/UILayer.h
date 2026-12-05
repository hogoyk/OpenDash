#pragma once

#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include <vector>

namespace ax
{
	class PointerEvent;
    class PointerEventListener;
}

class MenuItemSpriteExtra;
class GDMenu;
class LevelControlConfig;
struct LevelTouchSlot;

// UIButtonConfig (GameManager +960 .. +1120, 40 bytes each; IDA UIButtonConfig::reset :108228): one platformer touch
// control's layout - a dpad or a one-button node
struct UIButtonConfig
{
	int m_width = 280;
	int m_height = 120;
	float m_deadzone = 0.f;
	float m_scale = 1.f;
	int m_opacity = 255;
	float m_radius = 10.f;
	bool m_modeB = false;
	bool m_snap = false;
	ax::Vec2 m_position{95.f, 36.f};
	bool m_oneButton = false;
	bool m_player2 = false;
	bool m_split = false;
	void reset() { *this = UIButtonConfig(); }
	void resetOneBtn()
	{
		reset();
		m_width = 200;
		m_height = 200;
		m_position = ax::Vec2(95.f, (36.f + 60.f) + 100.f);
		m_oneButton = true;
	}

};

// GameManager::prepareDPadSettings' value for dpad node i (the layouts OpenDash keeps; see UILayer.cpp)
UIButtonConfig gameDpadSetting(int i, bool dual);
// The global dpad table in GameManager order: 0 = single player (+0x524), 1..4 = two-player (+0x54c..+0x5c4); an entry
// the editor changed overrides the default
UIButtonConfig gameDpadIndexSetting(int index);
void setGameDpadIndexSetting(int index, const UIButtonConfig& config);
// GameManager::resetDPadSettings(dual): the set's overrides go, the defaults come back
void resetGameDpadSettings(bool dual);
// GameManager::saveDPadLayout / loadDPadLayout: slot 1..3 of the single (dual false) or two-player layout
void saveDPadLayoutSlot(int slot, bool dual);
bool loadDPadLayoutSlot(int slot, bool dual);
// a level's touch slot as the UIButtonConfig a node loads (LevelTouchSlot -> UIButtonConfig)
UIButtonConfig buttonConfigFromSlot(const LevelTouchSlot& s);

// GJUINode (IDA :83849-86110, 2.206 Android): one platformer touch control (dpad, or mode B's range arrow).
// Touch results: 0 none, 1 the one button (jump), 2 left, 3 right, 5 the dead zone / range anchor.
class GJUINode : public ax::Node
{
public:
	static GJUINode* create(const UIButtonConfig& config);
	bool init(const UIButtonConfig& config);
	void loadFromConfig(const UIButtonConfig& config);
	void updateButtonFrames();
	void updateSize(float w, float h);
	void updateButtonPositions();
	void updateDragRadius(float r);
	void updateDeadzone(int d) { m_deadzone = (float)d; }
	void updateButtonScale(float s);
	void toggleModeB(bool modeB);
	void setButtonOpacity(uint8_t o);
	int activeRangeTouchTest(ax::Vec2 p);
	int activeTouchTest(ax::Vec2 p);
	void updateRangePos(ax::Vec2 p);
	int touchTest(ax::Vec2 p);
	void toggleHighlight(int button, bool on);
	void highlightButton(int button);
	void touchEnded();
	void resetState();
	// the editor's reads (GJUINode::getOpacity / getButtonScale and the config it saves to: GJUINode::saveToConfig)
	uint8_t getOpacity() const { return m_firstSprite ? m_firstSprite->getOpacity() : 255; }
	float getButtonScale() const { return m_firstSprite ? m_firstSprite->getScale() : 1.f; }
	float getContentWidth() const { return m_rect.size.width; }
	float getContentHeight() const { return m_rect.size.height; }
	void saveToConfig(UIButtonConfig& config) const;

	ax::Sprite* m_firstSprite = nullptr;    // +264
	ax::Sprite* m_secondSprite = nullptr;   // +268
	ax::Rect m_rect;                        // +272
	intptr_t m_touchID = -1;                // +288
	float m_radius = 0.f;                   // +308
	float m_deadzone = 0.f;                 // +312
	bool m_modeB = false;                   // +317
	bool m_snap = false;                    // +318
	bool m_swiping = false;                 // +319
	bool m_moving = false;                  // +320
	bool m_player2 = false;                 // +321
	bool m_oneButton = false;               // +322
	bool m_split = false;                   // +323
	int m_currentButton = 0;                // +324

};

class UILayer : public ax::Layer {
public:
	static UILayer* create();
	bool init();

    ax::PointerEventListener *_listener;

	// UILayer::init (:86223, pause part :86306-86338)
	MenuItemSpriteExtra* _pauseBtn = nullptr;   // +452
	GDMenu* _pauseMenu = nullptr;

	// practice mode (UILayer::init 2.2081 0x4ccb00): checkpoint / remove buttons in a menu (+0x230); position / opacity
	// from GameManager +0x658 / +0x660, else (W/2, bottom + 40)
	GDMenu* _checkpointMenu = nullptr;
	std::vector<ax::Sprite*> _checkpointSprites;   // +0x278
	bool _checkKeyDown = false;                      // +0x244: the Place Checkpoint key is held (no repeat)
	void toggleCheckpointsMenu(bool on);        // 0x4cded0
	void updateCheckState();                    // 0x4cd420
	void relayoutForWindow();
	void placeUINodes();
	void onCheck(ax::Object* sender = nullptr);         // 0x4ce060 (GD's signature)
	void onDeleteCheck(ax::Object* sender = nullptr);   // 0x4ce0e0
	void onPause(ax::Object* sender = nullptr);         // :84865
	void doPause();                             // :84830
	void toggleMenuVisibility(bool visible);    // :85330
	void enableMenu();                          // :84150
	void disableMenu();                         // :84169

	bool onPointerDown(ax::PointerEvent* event);
	void onPointerMove(ax::PointerEvent* event);
	void onPointerUp(ax::PointerEvent* event);

	// ---- platformer touch controls (GD mobile; PC 2.2081's togglePlatformerMode hides every node and a click jumps) ----
	std::vector<GJUINode*> _uiNodes;        // +488: P1 dpad, P2 dpad, P1 jump, P2 jump (+321 player 2 on 1 and 3)
	bool _platformerMode = false;           // +476
	bool _uiEnabled = true;                 // +484
	bool _dualUI = false;                   // +492: dual in a two-player level (updateDualMode)
	bool _flipControls = false;             // +493: gv 0113 - the jump half is the left one
	intptr_t _jumpTouch[2] = {-1, -1};      // +464 / +468: the touches holding player 1's / player 2's jump
	bool _touchUI = false;                  // GD mobile: Android, or the web build on a touch device
	void togglePlatformerMode(bool on);     // :86202
	void refreshDpad();                     // :86152
	// LevelControlConfig (GD 2.2091 UILayer::resolveLevelControls 0x6f0138): the level's custom controls replace the
	// dpad layout, the jump flip and the gameplay binds
	void resolveLevelControls();
	void applyLevelBindings(const LevelControlConfig* config);   // the gameplay binds of the config, null = the global table
	LevelControlConfig* _levelControls = nullptr;                 // GD +0x280: the config the level plays with
	~UILayer() override;
	void updateUINodeVisibility(bool on);   // :84088
	void updateDualMode(bool dual);         // :86495
	void resetUINodeState();                // :84787
	// UILayer::showTextAlert (Android 2.2091 0x6f0b68): text + "On" / "Off" (unless noSuffix) as a TextAlertPopup
	void showTextAlert(std::string text, bool on, bool noSuffix);
	bool processUINodeTouch(int phase, intptr_t touchID, ax::Vec2 location, GJUINode* node);   // :85497
	bool processUINodesTouch(int phase, ax::PointerEvent* event);                              // :85622
	void queueButton(int button, bool down, bool player2);   // GJBaseGameLayer::queueButton (:438352), applied by the layer

};
