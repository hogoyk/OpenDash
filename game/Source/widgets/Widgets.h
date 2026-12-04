#pragma once

// Parts ported from the Geode SDK UI (https://github.com/geode-sdk/geode, Boost Software License 1.0) on OpenDash's GD classes (for Jukebox).
// A node's layout / layout options live in an ax::Component on that node, so they die with the node.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "axmol/base/RefPtr.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Object.h"
#include "axmol/scene/Node.h"
#include "PopupLayer.h"

class GDTextInput;
class MenuItemSpriteExtra;
class AlertLayer;

namespace ax
{
class Sprite;
class Menu;
class LayerColor;
namespace ui
{
class Scale9Sprite;
}
}  // namespace ax

namespace widgets
{

enum class Anchor
{
	Center,
	TopLeft,
	Top,
	TopRight,
	Right,
	BottomRight,
	Bottom,
	BottomLeft,
	Left,
};

class Layout : public ax::Object
{
public:
	virtual void apply(ax::Node* on) = 0;
	virtual ~Layout() = default;
};

class LayoutOptions : public ax::Object
{
public:
	virtual ~LayoutOptions() = default;
};

// CCNode::setLayout(layout, apply = true, respectAnchor = true): a node that ignores its anchor for positioning (a menu,
// a layer) stops doing so, its children shifted by its scaled size so they stay put
void setLayout(ax::Node* node, Layout* layout, bool apply = true, bool respectAnchor = true);
Layout* getLayout(ax::Node* node);
void setLayoutOptions(ax::Node* node, LayoutOptions* options, bool apply = true);
LayoutOptions* getLayoutOptions(ax::Node* node);
// CCNode::updateLayout(updateChildOrder = true): sorts the children, then applies the layout
void updateLayout(ax::Node* node, bool updateChildOrder = true);

ax::Vec2 getAnchoredPosition(ax::Node* in, Anchor anchor, const ax::Vec2& offset = ax::Vec2::zero);
// CCNode::addChildAtPosition: the child at the anchored point of this node, with its own anchor point (default: the
// child's current one); with useAnchorLayout the node gets an AnchorLayout (if it has no layout) that keeps it there
void addChildAtPosition(ax::Node* parent, ax::Node* child, Anchor anchor, const ax::Vec2& offset = ax::Vec2::zero,
						bool useAnchorLayout = true);
void addChildAtPosition(ax::Node* parent, ax::Node* child, Anchor anchor, const ax::Vec2& offset, const ax::Vec2& nodeAnchor,
						bool useAnchorLayout = true);
void updateAnchoredPosition(ax::Node* node, Anchor anchor, const ax::Vec2& offset = ax::Vec2::zero);
void updateAnchoredPosition(ax::Node* node, Anchor anchor, const ax::Vec2& offset, const ax::Vec2& nodeAnchor);
// insertBefore / insertAfter: the child goes right before / after `ref` in the child order
void insertBefore(ax::Node* parent, ax::Node* child, ax::Node* ref);
void insertAfter(ax::Node* parent, ax::Node* child, ax::Node* ref);
// CCNode::setScale as GD sees it (a CCMenuItemSpriteExtra's node, not OpenDash's sprite-only override)
void setNodeScale(ax::Node* node, float scale);
// limitNodeSize / limitNodeWidth
void limitNodeSize(ax::Node* node, const ax::Vec2& size, float def, float min);
void limitNodeWidth(ax::Node* node, float width, float def, float min);
// handleTouchPriority: OpenDash's menus already take touches in draw order - nothing to do
inline void handleTouchPriority(ax::Node*) {}

class AnchorLayoutOptions : public LayoutOptions
{
public:
	static AnchorLayoutOptions* create();
	Anchor getAnchor() const { return _anchor; }
	ax::Vec2 getOffset() const { return _offset; }
	AnchorLayoutOptions* setAnchor(Anchor a) { _anchor = a; return this; }
	AnchorLayoutOptions* setOffset(const ax::Vec2& o) { _offset = o; return this; }
private:
	Anchor _anchor = Anchor::Center;
	ax::Vec2 _offset;
};

class AnchorLayout : public Layout
{
public:
	static AnchorLayout* create();
	void apply(ax::Node* on) override;
};

// --- SimpleAxisLayout (SimpleAxisLayout.hpp / .cpp) ---
enum class Axis { Row, Column };
enum class AxisScaling { None, ScaleDown, Scale, Grow, Fit, ScaleDownGaps };
enum class ScalingPriority { First, Early, Normal, Late, Last, Never = 128 };
enum class MainAxisAlignment { Start, Center, End, Even, Between, Around };
enum class CrossAxisAlignment { Start, Center, End };
enum class AxisDirection
{
	TopToBottom = 1,
	BottomToTop = 0,
	LeftToRight = 0,
	RightToLeft = 1,
	FrontToBack = 0,
	BackToFront = 1,
};
struct Padding
{
	float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
};

class SimpleAxisLayoutOptions : public LayoutOptions
{
public:
	static SimpleAxisLayoutOptions* create();
	SimpleAxisLayoutOptions* setMinRelativeScale(std::optional<float> s) { _min = s; return this; }
	SimpleAxisLayoutOptions* setMaxRelativeScale(std::optional<float> s) { _max = s; return this; }
	SimpleAxisLayoutOptions* setScalingPriority(ScalingPriority p) { _prio = p; return this; }
	std::optional<float> getMinRelativeScale() const { return _min; }
	std::optional<float> getMaxRelativeScale() const { return _max; }
	ScalingPriority getScalingPriority() const { return _prio; }
private:
	std::optional<float> _min = .5f;
	std::optional<float> _max = 2.f;
	ScalingPriority _prio = ScalingPriority::Normal;
};

class SimpleAxisLayout : public Layout
{
public:
	static SimpleAxisLayout* create(Axis axis);
	void apply(ax::Node* on) override;

	SimpleAxisLayout* setAxis(Axis a) { m_axis = a; return this; }
	SimpleAxisLayout* setMainAxisScaling(AxisScaling s) { m_mainAxisScaling = s; return this; }
	SimpleAxisLayout* setCrossAxisScaling(AxisScaling s) { m_crossAxisScaling = s; return this; }
	SimpleAxisLayout* setMainAxisAlignment(MainAxisAlignment a) { m_mainAxisAlignment = a; return this; }
	SimpleAxisLayout* setCrossAxisAlignment(CrossAxisAlignment a) { m_crossAxisAlignment = a; return this; }
	SimpleAxisLayout* setMainAxisDirection(AxisDirection d) { m_mainAxisDirection = d; return this; }
	SimpleAxisLayout* setCrossAxisDirection(AxisDirection d) { m_crossAxisDirection = d; return this; }
	SimpleAxisLayout* setGap(float g) { m_gap = g; return this; }
	SimpleAxisLayout* setMinRelativeScale(std::optional<float> s) { m_minRelativeScale = s; return this; }
	SimpleAxisLayout* setMaxRelativeScale(std::optional<float> s) { m_maxRelativeScale = s; return this; }
	SimpleAxisLayout* ignoreInvisibleChildren(bool ignore = true) { m_ignoreInvisibleChildren = ignore; return this; }
	SimpleAxisLayout* setPadding(const Padding& p) { m_padding = p; return this; }

protected:
	explicit SimpleAxisLayout(Axis axis);

	Axis m_axis;
	float m_gap = 0.f;
	bool m_ignoreInvisibleChildren = true;
	AxisScaling m_mainAxisScaling = AxisScaling::ScaleDownGaps;
	AxisScaling m_crossAxisScaling = AxisScaling::None;
	MainAxisAlignment m_mainAxisAlignment = MainAxisAlignment::Center;
	CrossAxisAlignment m_crossAxisAlignment = CrossAxisAlignment::Center;
	AxisDirection m_mainAxisDirection = AxisDirection::FrontToBack;
	AxisDirection m_crossAxisDirection = AxisDirection::FrontToBack;
	std::optional<float> m_minRelativeScale = 0.5f;
	std::optional<float> m_maxRelativeScale = 2.f;
	std::optional<float> m_minMainAxis;
	std::optional<float> m_minCrossAxis;
	std::unordered_map<ax::Node*, float> m_originalScalesPerNode;
	std::unordered_map<ax::Node*, float> m_relativeScalesPerNode;
	Padding m_padding;

private:
	struct Impl;
	friend struct Impl;
};

class SimpleRowLayout : public SimpleAxisLayout
{
public:
	static SimpleRowLayout* create();
protected:
	SimpleRowLayout() : SimpleAxisLayout(Axis::Row) {}
};

class SimpleColumnLayout : public SimpleAxisLayout
{
public:
	static SimpleColumnLayout* create();
protected:
	SimpleColumnLayout() : SimpleAxisLayout(Axis::Column) {}
};

// --- AxisLayout: RowLayout::create()'s defaults (gap 5, centred, auto-scale on, no
// auto-grow), enough for the mods' rows ---
class RowLayout : public Layout
{
public:
	static RowLayout* create();
	void apply(ax::Node* on) override;
	RowLayout* setGap(float g) { m_gap = g; return this; }
	RowLayout* setAutoScale(bool on) { m_autoScale = on; return this; }
	RowLayout* setAutoGrowAxis(std::optional<float> min) { m_autoGrowAxis = min; return this; }
private:
	float m_gap = 5.f;
	bool m_autoScale = true;
	std::optional<float> m_autoGrowAxis;
};

// --- Label (BMFont): CCLabelBMFont-like text with a lazily applied size limit (Label::applyLimitScale: the
// node's own scale = min(maxScale, width / textWidth), at least minScale) re-applied whenever the text changes ---
class GLabel : public ax::Label
{
public:
	static GLabel* create(std::string_view text, std::string_view font);
	void setString(std::string_view text) override;
	void setText(std::string_view text) { setString(text); }
	void setLimitLabelWidth(float width, float maxScale = 1.f, float minScale = 0.f);
private:
	void applyLimitScale();
	float _limitWidth = 0.f;
	float _defaultScale = 1.f;
	float _minScale = 0.f;
};

// NineSlice::create(file) - a 9-slice whose insets are a third of the texture (= CCScale9Sprite's default)
ax::ui::Scale9Sprite* nineSlice(std::string_view file, const ax::Rect& rect = ax::Rect::zero);
// CCSprite::createWithSpriteFrameName for a mod sprite ("fleym.nongd/JB_Edit.png"_spr)
ax::Sprite* spriteFrame(std::string_view frame);

// --- Popup ---
class Popup : public ::PopupLayer
{
public:
	// Popup::init(width, height, bg = "GJ_square01.png"): m_mainLayer (size w x h, centred), the 9-sliced background,
	// m_buttonMenu (z 100) and the close button (GJ_closeBtn_001 at 0.8, top left + (3, -3)); escape = onClose
	bool initPopup(float width, float height, std::string_view bg = "GJ_square01.png");
	virtual void onClose(ax::Object* sender);
	// Popup::setTitle(title, font = goldFont, scale = 0.7, offset = 20)
	void setTitle(std::string_view title, std::string_view font = "goldFont.fnt", float scale = .7f, float offset = 20.f);
	void onKeyBack() override { onClose(nullptr); }
	// FLAlertLayer::show for a popup set to a z order (FLAlertLayer m_ZOrder): Jukebox raises its list to 106
	void show(Transitions t = kScaleUp) override;

	ax::Vec2 m_size;
	ax::ui::Scale9Sprite* m_bgSprite = nullptr;
	ax::Label* m_title = nullptr;
	MenuItemSpriteExtra* m_closeBtn = nullptr;
	ax::Menu* m_buttonMenu = nullptr;
	ax::Layer*& m_mainLayer = _mainLayer;
	int m_requestedZ = 0;
};

// createQuickPopup(title, content, btn1, btn2, width = 350, selected): a two-button FLAlertLayer whose buttons
// call selected(alert, isButton2); escape = button 1
AlertLayer* createQuickPopup(std::string_view title, std::string_view content, std::string_view btn1, std::string_view btn2,
							 std::function<void(AlertLayer*, bool)> selected, bool doShow = true);
AlertLayer* createQuickPopup(std::string_view title, std::string_view content, std::string_view btn1, std::string_view btn2,
							 float width, std::function<void(AlertLayer*, bool)> selected, bool doShow = true);

// --- TextInput ---
enum class CommonFilter { Uint, Int, Float, ID, Name, Any, Hex, Base64Normal, Base64URL, Alphanumeric, Alphabetic };
const char* getCommonFilterAllowedChars(CommonFilter filter);
enum class TextInputAlign { Center, Left };

class TextInput : public ax::Node
{
public:
	static TextInput* create(float width, std::string_view placeholder, std::string_view font = "bigFont.fnt");
	void setCommonFilter(CommonFilter f);
	void setFilter(std::string_view chars);
	void setMaxCharCount(size_t length);
	void setCallback(std::function<void(const std::string&)> cb);
	void setTextAlign(TextInputAlign align);
	// setString(str, triggerCallback = false)
	void setString(std::string_view str, bool triggerCallback = false);
	std::string getString() const;
	GDTextInput* getInputNode() const { return _input; }
	ax::ui::Scale9Sprite* getBGSprite() const { return _bg; }
private:
	bool init(float width, std::string_view placeholder, std::string_view font);
	ax::ui::Scale9Sprite* _bg = nullptr;
	GDTextInput* _input = nullptr;
	std::function<void(const std::string&)> _onInput;
	bool _suppress = false;
};

// --- LoadingSpinner: loadingCircle.png (additive) fitted to the side length, a turn per second ---
class LoadingSpinner : public ax::Node
{
public:
	static LoadingSpinner* create(float sideLength);
private:
	bool init(float sideLength);
	ax::Sprite* _spinner = nullptr;
};

// --- Notification ---
enum class NotificationIcon { None, Loading, Success, Warning, Error, Info };
class Notification : public ax::Node
{
public:
	static Notification* create(std::string_view text, NotificationIcon icon = NotificationIcon::None, float time = 1.8f);
	void show();
private:
	bool init(std::string_view text, ax::Node* icon, float time);
	void layoutContent();
	void waitThenHide();
	void hide();
	void showNextNotification();
	ax::ui::Scale9Sprite* _bg = nullptr;
	ax::Node* _content = nullptr;
	ax::Label* _label = nullptr;
	ax::Node* _icon = nullptr;
	float _time = 1.8f;
	bool _showing = false;
};

// openLinkInBrowser
void openLinkInBrowser(const std::string& url);
// clipboard read (the web build reads the browser clipboard asynchronously: the callback runs later)
void readClipboard(std::function<void(std::string)> done);

}  // namespace widgets
