#pragma once
#include <string>
#include <vector>

#include "PopupLayer.h"
#include "UILayer.h"

class GJUINode;
class GDMenu;
class MenuItemToggler;
class MenuItemSpriteExtra;
class LevelControlConfig;
class Slider;
namespace ax
{
	class Label;
	class Sprite;
	class PointerEvent;
}

// TouchControlEditLayer (GD 2.2091 Android init 0xd068c4); fromEditor is GD's "two-player" flag (+0x3f4). Not ported: the Dual
// toggle's global mirror positions (GameManager +0x590 / +0x5e0), value-control text inputs, the editor flag on nodes (GJUINode +0x17c).
class TouchControlEditLayer : public PopupLayer
{
public:
	// TouchControlEditLayer::create (0xd069e4): autoreleased, shown by the caller with show()
	static TouchControlEditLayer* create(bool fromEditor, LevelControlConfig* config);
	bool init(bool fromEditor, LevelControlConfig* config);
	~TouchControlEditLayer() override;

	// The editor is the whole screen: shown on the popup host without the scale-in (its HUD is the screen)
	void show(Transitions transitions = kScaleUp) override;
	void onEnter() override;   // hideSiblings (0xd05344)
	void onExit() override;    // restoreSiblings (0xd05414)
	void onKeyBack() override { onOK(nullptr); }

	// TouchControlEditLayer::commitToTarget (0xd07548): the nodes are written to the draft (or the global dpad)
	void commitToTarget();
	// TouchControlEditLayer::reloadNodes (0xd06e08): the nodes are rebuilt from the layout (ControlSlotsPopup's load)
	void reloadNodes();
	// TouchControlEditLayer::onOK (0xd07504): the nodes are saved when they changed, the editor closes
	void onOK(ax::Node* sender);

private:
	void buildHud();                  // 0xd05438
	void buildNodes();                // 0xd064dc
	void clearNodes();                // 0xd0434c
	void updateHandles();             // 0xd04694
	void updateJumpGuide();           // 0xd04bd0
	void refreshHud();                // 0xd04570
	void updateHudVisibility();       // 0xd04630
	void valueDidChange(int tag, float value);   // 0xd07380
	void saveTarget();                // 0xd06fbc (commitToTarget is the same body)
	void copyTouchFrom(const LevelControlConfig& from);   // 0xd07950
	void hideSiblings();              // 0xd0525c
	void restoreSiblings();           // 0xd05368

	void onSlots(ax::Node* sender);        // 0xd063c0: ControlSlotsPopup for the save / load slots
	void onApplyGlobal(ax::Node* sender);  // 0xd08548
	void onCopy(ax::Node* sender);         // 0xd086a4
	void onPaste(ax::Node* sender);        // 0xd07eec
	void onReset(ax::Node* sender);        // 0xd079b4

	void showToast(const std::string& text);   // TextAlertPopup 0.5 s, scale 0.6, alpha 150, z 100
	GJUINode* activeNode() const;              // 0xd04434: the selected node, else the first one
	void setActive(GJUINode* node);            // the selection changed: the HUD and the handles follow
	int gmIndex(size_t nodeIndex) const { return _dual ? (int)nodeIndex + 1 : 0; }
	bool flipValue() const;                    // the jump half is the left one (draft or gv 0113)

	// touch (ccTouchBegan 0xd04e78, ccTouchMoved 0xd047d4, ccTouchEnded 0xd03f68)
	bool onPointerDown(ax::PointerEvent* event);
	void onPointerMove(ax::PointerEvent* event);
	void onPointerUp(ax::PointerEvent* event);
	void beginDeadzoneDrag(GJUINode* node, ax::Vec2 rel);   // 0xd04d4c

	bool _dual = false;                        // +0x3f4: the two-player layout
	LevelControlConfig* _config = nullptr;     // +0x3f8: the draft (not owned), null = the global dpad
	std::vector<GJUINode*> _nodes;             // +0x4c8
	std::vector<ax::Sprite*> _warps;           // +0x4e8: the four corner handles (warpBtn_02_001)
	GJUINode* _active = nullptr;               // +0x4e0
	std::vector<ax::Node*> _hidden;            // +0x500: the siblings hidden while open

	// the drag (ccTouchBegan / ccTouchMoved)
	int _dragMode = 0;                         // +0x508: 0 none, 1 move, 2..5 corner, 6 deadzone, 7 radius
	GJUINode* _dragNode = nullptr;             // +0x510
	ax::Vec2 _dragOffset;                      // +0x518
	ax::Vec2 _dragStart;                       // +0x524: the node-relative touch when a deadzone drag began
	ax::Vec2 _dragDir;                         // +0x52c
	float _dragDeadzone = 0.f;                 // +0x534
	float _radiusOffset = 0.f;                 // +0x520
	bool _changed = false;                     // +0x538

	ax::Label* _jumpLabel = nullptr;           // +0x540: "JUMP" (updateJumpGuide)
	GDMenu* _hudMenu = nullptr;                // +0x228
	bool _hudSync = false;                     // +0x2e8: the HUD is being set from the node, no value callbacks
	MenuItemToggler* _modeBToggle = nullptr;
	MenuItemToggler* _snapToggle = nullptr;
	MenuItemToggler* _splitToggle = nullptr;
	MenuItemToggler* _jumpToggle = nullptr;
	MenuItemToggler* _dualToggle = nullptr;
	Slider* _opacitySlider = nullptr;
	Slider* _scaleSlider = nullptr;
	ax::Label* _opacityLabel = nullptr;
	ax::Label* _scaleLabel = nullptr;
	ax::Label* _opacityValue = nullptr;
	ax::Label* _scaleValue = nullptr;
	MenuItemSpriteExtra* _slotsBtn = nullptr;  // "Slots" (draft) or "Global" (global)
};
