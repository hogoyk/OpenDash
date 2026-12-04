#include "widgets/Widgets.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

#include "AlertLayer.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/platform/Device.h"
#include "axmol/scene/Component.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace widgets
{

// ---------------------------------------------------------------------------------------------------------------------
// layout storage (a node's layout / layout options)

namespace
{
class LayoutComponent : public Component
{
public:
	static constexpr std::string_view kName = "widgets.layout";
	RefPtr<Layout> layout;
	RefPtr<LayoutOptions> options;

	static LayoutComponent* get(Node* node, bool create)
	{
		if (!node)
			return nullptr;
		if (auto c = dynamic_cast<LayoutComponent*>(node->getComponent(kName)))
			return c;
		if (!create)
			return nullptr;
		auto c = new LayoutComponent();
		c->init();
		c->setName(kName);
		c->autorelease();
		node->addComponent(c);
		return c;
	}
};
}  // namespace

void setLayout(Node* node, Layout* layout, bool apply, bool respectAnchor)
{
	if (respectAnchor && node->isIgnoreAnchorPointForPosition())
	{
		const Vec2 shift = Vec2(node->getContentSize().width * node->getScaleX(), node->getContentSize().height * node->getScaleY());
		for (auto child : node->getChildren())
			child->setPosition(child->getPosition() + shift);
		node->setIgnoreAnchorPointForPosition(false);
	}
	LayoutComponent::get(node, true)->layout = layout;
	if (apply)
		updateLayout(node);
}

Layout* getLayout(Node* node)
{
	auto c = LayoutComponent::get(node, false);
	return c ? c->layout.get() : nullptr;
}

void setLayoutOptions(Node* node, LayoutOptions* options, bool apply)
{
	LayoutComponent::get(node, true)->options = options;
	if (apply && node->getParent())
		updateLayout(node->getParent());
}

LayoutOptions* getLayoutOptions(Node* node)
{
	auto c = LayoutComponent::get(node, false);
	return c ? c->options.get() : nullptr;
}

void updateLayout(Node* node, bool updateChildOrder)
{
	if (updateChildOrder && !node->getChildren().empty())
		node->sortAllChildren();
	if (auto layout = getLayout(node))
		layout->apply(node);
}

Vec2 getAnchoredPosition(Node* in, Anchor anchor, const Vec2& offset)
{
	Vec2 pos = offset;
	const Vec2 size = in->getContentSize();
	switch (anchor)
	{
	default:
	case Anchor::Center: pos += size / 2; break;
	case Anchor::TopLeft: pos += Vec2(0, size.y); break;
	case Anchor::Top: pos += Vec2(size.x / 2, size.y); break;
	case Anchor::TopRight: pos += Vec2(size.x, size.y); break;
	case Anchor::Right: pos += Vec2(size.x, size.y / 2); break;
	case Anchor::BottomRight: pos += Vec2(size.x, 0); break;
	case Anchor::Bottom: pos += Vec2(size.x / 2, 0); break;
	case Anchor::BottomLeft: break;
	case Anchor::Left: pos += Vec2(0, size.y / 2); break;
	}
	return pos;
}

void addChildAtPosition(Node* parent, Node* child, Anchor anchor, const Vec2& offset, bool useAnchorLayout)
{
	addChildAtPosition(parent, child, anchor, offset, child->getAnchorPoint(), useAnchorLayout);
}

void addChildAtPosition(Node* parent, Node* child, Anchor anchor, const Vec2& offset, const Vec2& nodeAnchor, bool useAnchorLayout)
{
	if (!getLayout(parent) && useAnchorLayout)
		setLayout(parent, AnchorLayout::create());
	child->setPosition(getAnchoredPosition(parent, anchor, offset));
	child->setAnchorPoint(nodeAnchor);
	if (useAnchorLayout)
		setLayoutOptions(child, AnchorLayoutOptions::create()->setAnchor(anchor)->setOffset(offset));
	parent->addChild(child);
}

void updateAnchoredPosition(Node* node, Anchor anchor, const Vec2& offset)
{
	updateAnchoredPosition(node, anchor, offset, node->getAnchorPoint());
}

void updateAnchoredPosition(Node* node, Anchor anchor, const Vec2& offset, const Vec2& nodeAnchor)
{
	if (!node->getParent())
		return;
	node->setPosition(getAnchoredPosition(node->getParent(), anchor, offset));
	node->setAnchorPoint(nodeAnchor);
	if (auto opts = dynamic_cast<AnchorLayoutOptions*>(getLayoutOptions(node)))
	{
		opts->setAnchor(anchor);
		opts->setOffset(offset);
	}
}

// the child order is the draw / layout order: re-add everything from `ref` on behind the new child
static void insertAt(Node* parent, Node* child, Node* ref, bool after)
{
	if (!ref || ref->getParent() != parent)
	{
		parent->addChild(child);
		return;
	}
	std::vector<RefPtr<Node>> tail;
	bool found = false;
	for (auto c : parent->getChildren())
	{
		if (c == ref)
		{
			found = true;
			if (after)
				continue;
		}
		if (found)
			tail.emplace_back(c);
	}
	for (auto& c : tail)
		parent->removeChild(c.get(), false);
	parent->addChild(child, ref->getLocalZOrder());
	for (auto& c : tail)
		parent->addChild(c.get(), c->getLocalZOrder());
}

void insertBefore(Node* parent, Node* child, Node* ref) { insertAt(parent, child, ref, false); }
void insertAfter(Node* parent, Node* child, Node* ref) { insertAt(parent, child, ref, true); }

void limitNodeSize(Node* node, const Vec2& size, float def, float min)
{
	setNodeScale(node, std::clamp(std::min(size.y / node->getContentSize().height, size.x / node->getContentSize().width), min, def));
}

void limitNodeWidth(Node* node, float width, float def, float min)
{
	setNodeScale(node, std::clamp(width / node->getContentSize().width, min, def));
}

// GD's CCMenuItemSpriteExtra scales the item node (its press animation works from m_baseScale); OpenDash's
// MenuItemSpriteExtra::setScale scales the sprite inside instead - a layout must scale the node like GD does
void setNodeScale(Node* node, float scale)
{
	if (auto btn = dynamic_cast<MenuItemSpriteExtra*>(node))
		btn->Node::setScale(scale);
	else
		node->setScale(scale);
}

// ---------------------------------------------------------------------------------------------------------------------
// AnchorLayout

AnchorLayoutOptions* AnchorLayoutOptions::create()
{
	auto ret = new AnchorLayoutOptions();
	ret->autorelease();
	return ret;
}

AnchorLayout* AnchorLayout::create()
{
	auto ret = new AnchorLayout();
	ret->autorelease();
	return ret;
}

void AnchorLayout::apply(Node* on)
{
	on->setIgnoreAnchorPointForPosition(false);
	for (auto node : on->getChildren())
		if (auto opts = dynamic_cast<AnchorLayoutOptions*>(getLayoutOptions(node)))
			node->setPosition(getAnchoredPosition(on, opts->getAnchor(), opts->getOffset()));
}

// ---------------------------------------------------------------------------------------------------------------------
// SimpleAxisLayout (SimpleAxisLayout.cpp, verbatim but for the cocos API)

SimpleAxisLayoutOptions* SimpleAxisLayoutOptions::create()
{
	auto ret = new SimpleAxisLayoutOptions();
	ret->autorelease();
	return ret;
}

SimpleAxisLayout::SimpleAxisLayout(Axis axis) : m_axis(axis)
{
	switch (axis)
	{
	case Axis::Column:
		m_mainAxisDirection = AxisDirection::TopToBottom;
		m_crossAxisDirection = AxisDirection::LeftToRight;
		break;
	case Axis::Row:
		m_mainAxisDirection = AxisDirection::LeftToRight;
		m_crossAxisDirection = AxisDirection::TopToBottom;
		break;
	}
}

SimpleAxisLayout* SimpleAxisLayout::create(Axis axis)
{
	auto ret = new SimpleAxisLayout(axis);
	ret->autorelease();
	return ret;
}

SimpleRowLayout* SimpleRowLayout::create()
{
	auto ret = new SimpleRowLayout();
	ret->autorelease();
	return ret;
}

SimpleColumnLayout* SimpleColumnLayout::create()
{
	auto ret = new SimpleColumnLayout();
	ret->autorelease();
	return ret;
}

struct SimpleAxisLayout::Impl
{
	SimpleAxisLayout& s;

	float getContentWidth(Node* on) const { return s.m_axis == Axis::Column ? on->getContentSize().width : on->getContentSize().height; }
	float getContentHeight(Node* on) const { return s.m_axis == Axis::Column ? on->getContentSize().height : on->getContentSize().width; }
	void setContentWidth(Node* on, float w)
	{
		if (s.m_axis == Axis::Column) on->setContentSize({w, on->getContentSize().height});
		else on->setContentSize({on->getContentSize().width, w});
	}
	void setContentHeight(Node* on, float h)
	{
		if (s.m_axis == Axis::Column) on->setContentSize({on->getContentSize().width, h});
		else on->setContentSize({h, on->getContentSize().height});
	}
	void setPositionX(Node* on, float x)
	{
		if (s.m_axis == Axis::Column) on->setPosition(x, on->getPositionY());
		else on->setPosition(on->getPositionX(), x);
	}
	void setPositionY(Node* on, float y)
	{
		if (s.m_axis == Axis::Column) on->setPosition(on->getPositionX(), y);
		else on->setPosition(y, on->getPositionY());
	}
	float axisPadding() const { return s.m_axis == Axis::Column ? s.m_padding.top + s.m_padding.bottom : s.m_padding.left + s.m_padding.right; }
	float crossPadding() const { return s.m_axis == Axis::Column ? s.m_padding.left + s.m_padding.right : s.m_padding.top + s.m_padding.bottom; }
	float axisStartPadding() const { return s.m_axis == Axis::Column ? s.m_padding.bottom : s.m_padding.left; }
	float crossStartPadding() const { return s.m_axis == Axis::Column ? s.m_padding.left : s.m_padding.bottom; }
	float getInnerContentWidth(Node* on) const { return getContentWidth(on) - crossPadding(); }
	float getInnerContentHeight(Node* on) const { return getContentHeight(on) - axisPadding(); }
	void setOuterContentWidth(Node* on, float w) { setContentWidth(on, w + crossPadding()); }
	float getScale(Node* on) const { return on->getScale(); }
	float getUncommittedScale(Node* on) { return s.m_originalScalesPerNode[on] * s.m_relativeScalesPerNode[on]; }
	void setScale(Node* on, float scale)
	{
		if (on->getScale() == scale) return;
		setNodeScale(on, scale);
	}
	SimpleAxisLayoutOptions* opts(Node* on) const { return dynamic_cast<SimpleAxisLayoutOptions*>(getLayoutOptions(on)); }
	std::optional<float> getMinScale(Node* on) const
	{
		auto o = opts(on);
		auto m = o ? o->getMinRelativeScale() : s.m_minRelativeScale;
		if (m) return *m / s.m_relativeScalesPerNode.at(on);
		return std::nullopt;
	}
	std::optional<float> getMaxScale(Node* on) const
	{
		auto o = opts(on);
		auto m = o ? o->getMaxRelativeScale() : s.m_maxRelativeScale;
		if (m) return *m / s.m_relativeScalesPerNode.at(on);
		return std::nullopt;
	}
	float getMaxCrossScale(Node* layout, Node* on)
	{
		const float layoutWidth = getInnerContentWidth(layout);
		const float width = getContentWidth(on) * getUncommittedScale(on);
		const float maxAllowedScale = layoutWidth / width;
		auto maxScale = getMaxScale(on);
		if (maxScale) return std::min(maxAllowedScale, *maxScale);
		return maxAllowedScale;
	}

	std::unordered_map<Node*, float> calculateCrossScaling(Node* layout, const std::vector<Node*>& nodes)
	{
		std::unordered_map<Node*, float> scales;
		float maxWidth = std::numeric_limits<float>::min();
		float layoutWidth = getInnerContentWidth(layout);
		for (auto node : nodes)
		{
			const float width = getContentWidth(node) * getUncommittedScale(node);
			if (width > maxWidth) maxWidth = width;
		}
		switch (s.m_crossAxisScaling)
		{
		case AxisScaling::Grow:
			if (s.m_minCrossAxis == std::nullopt) s.m_minCrossAxis = getContentWidth(layout);
			layoutWidth = std::max(s.m_minCrossAxis.value() - crossPadding(), maxWidth);
			break;
		case AxisScaling::Fit: layoutWidth = maxWidth; break;
		default: break;
		}
		setOuterContentWidth(layout, layoutWidth);
		for (auto node : nodes)
		{
			switch (s.m_crossAxisScaling)
			{
			case AxisScaling::ScaleDownGaps:
			case AxisScaling::ScaleDown:
			{
				const float width = getContentWidth(node) * getUncommittedScale(node);
				const auto minScale = getMinScale(node);
				if (width > layoutWidth) scales[node] = std::clamp(layoutWidth / width, minScale.value_or(0.f), 1.f);
				break;
			}
			case AxisScaling::Scale:
			{
				const float width = getContentWidth(node) * getUncommittedScale(node);
				const auto minScale = getMinScale(node);
				const float maxScale = getMaxCrossScale(layout, node);
				scales[node] = std::clamp(layoutWidth / width, minScale.value_or(0.f), maxScale);
				break;
			}
			default: break;
			}
		}
		return scales;
	}

	std::unordered_map<Node*, float> calculateMainScaling(Node* layout, const std::vector<Node*>& nodes, float totalGap)
	{
		std::unordered_map<Node*, float> scales;
		float totalHeight = totalGap;
		float layoutHeight = getInnerContentHeight(layout);
		float outerLayoutHeight = getContentHeight(layout);
		for (auto node : nodes)
			totalHeight += getContentHeight(node) * getUncommittedScale(node);
		switch (s.m_mainAxisScaling)
		{
		case AxisScaling::Grow:
			if (s.m_minMainAxis == std::nullopt) s.m_minMainAxis = outerLayoutHeight;
			outerLayoutHeight = std::max(s.m_minMainAxis.value(), totalHeight + axisPadding());
			layoutHeight = outerLayoutHeight - axisPadding();
			break;
		case AxisScaling::Fit:
			layoutHeight = totalHeight;
			outerLayoutHeight = totalHeight + axisPadding();
			break;
		case AxisScaling::ScaleDownGaps:
			if (totalHeight > layoutHeight && totalHeight - totalGap <= layoutHeight)
				totalHeight = layoutHeight;
			else if (totalHeight > layoutHeight)
				totalHeight -= totalGap;
			[[fallthrough]];
		default: break;
		}
		setContentHeight(layout, outerLayoutHeight);

		std::unordered_map<ScalingPriority, std::vector<Node*>> sortedNodes;
		std::unordered_map<ScalingPriority, float> reducedHeightPerPriority;
		std::unordered_map<ScalingPriority, float> increasedHeightPerPriority;
		for (auto node : nodes)
		{
			auto o = opts(node);
			const auto prio = o ? o->getScalingPriority() : ScalingPriority::Normal;
			sortedNodes[prio].push_back(node);
			switch (s.m_mainAxisScaling)
			{
			case AxisScaling::ScaleDownGaps:
			case AxisScaling::ScaleDown:
			{
				const float height = getContentHeight(node) * getUncommittedScale(node);
				const auto minScale = getMinScale(node);
				reducedHeightPerPriority[prio] += height - height * minScale.value_or(0.f);
				break;
			}
			case AxisScaling::Scale:
			{
				const float height = getContentHeight(node) * getUncommittedScale(node);
				const auto minScale = getMinScale(node);
				const float maxScale = getMaxCrossScale(layout, node);
				reducedHeightPerPriority[prio] += height - height * minScale.value_or(0.f);
				increasedHeightPerPriority[prio] += height * maxScale - height;
				break;
			}
			default: break;
			}
		}
		switch (s.m_mainAxisScaling)
		{
		case AxisScaling::None:
		case AxisScaling::Grow:
		case AxisScaling::Fit: return scales;
		default: break;
		}
		if (totalHeight > layoutHeight)
		{
			for (auto& [p, sorted] : sortedNodes)
				std::sort(sorted.begin(), sorted.end(), [&](Node* a, Node* b) { return getMinScale(a).value_or(0.f) > getMinScale(b).value_or(0.f); });
		}
		else
		{
			for (auto& [p, sorted] : sortedNodes)
				std::sort(sorted.begin(), sorted.end(), [&](Node* a, Node* b) { return getMaxCrossScale(layout, a) < getMaxCrossScale(layout, b); });
		}
		for (auto priority : {ScalingPriority::First, ScalingPriority::Early, ScalingPriority::Normal, ScalingPriority::Late, ScalingPriority::Last})
		{
			if (totalHeight > layoutHeight)
			{
				const float reducedHeight = reducedHeightPerPriority[priority];
				float difference = totalHeight - layoutHeight;
				if (reducedHeight > difference)
				{
					float priorityHeight = 0.f;
					for (auto node : sortedNodes[priority])
						priorityHeight += getContentHeight(node) * getUncommittedScale(node);
					float remainingHeight = priorityHeight;
					float targetScale = (remainingHeight - difference) / remainingHeight;
					for (auto node : sortedNodes[priority])
					{
						const float height = getContentHeight(node) * getUncommittedScale(node);
						const auto minScale = getMinScale(node);
						const float scale = std::max(targetScale, minScale.value_or(0.f));
						scales[node] = scale;
						remainingHeight -= height;
						difference -= height - height * scale;
						targetScale = (remainingHeight - difference) / remainingHeight;
					}
					break;
				}
				else
				{
					for (auto node : sortedNodes[priority])
						scales[node] = getMinScale(node).value_or(0.f);
				}
				totalHeight -= reducedHeight;
			}
			else
			{
				if (s.m_mainAxisScaling != AxisScaling::Scale)
					break;
				const float increasedHeight = increasedHeightPerPriority[priority];
				float difference = layoutHeight - totalHeight;
				if (increasedHeight > difference)
				{
					float priorityHeight = 0.f;
					for (auto node : sortedNodes[priority])
						priorityHeight += getContentHeight(node) * getUncommittedScale(node);
					float remainingHeight = priorityHeight;
					float targetScale = (remainingHeight + difference) / remainingHeight;
					for (auto node : sortedNodes[priority])
					{
						const float height = getContentHeight(node) * getUncommittedScale(node);
						const float maxScale = getMaxCrossScale(layout, node);
						const float scale = std::min(targetScale, maxScale);
						scales[node] = scale;
						remainingHeight -= height;
						difference -= height * scale - height;
						targetScale = (remainingHeight + difference) / remainingHeight;
					}
					break;
				}
				else
				{
					for (auto node : sortedNodes[priority])
						scales[node] = getMaxCrossScale(layout, node);
				}
			}
		}
		return scales;
	}

	void applyCrossPositioning(Node* layout, const std::vector<Node*>& nodes)
	{
		float maxWidth = 0.f;
		float layoutWidth = getInnerContentWidth(layout);
		for (auto node : nodes)
		{
			const float width = getContentWidth(node) * getScale(node);
			if (width > maxWidth) maxWidth = width;
		}
		switch (s.m_crossAxisScaling)
		{
		case AxisScaling::Grow:
			if (s.m_minCrossAxis == std::nullopt) s.m_minCrossAxis = getContentWidth(layout);
			layoutWidth = std::max(s.m_minCrossAxis.value() - crossPadding(), maxWidth);
			break;
		case AxisScaling::Fit: layoutWidth = maxWidth; break;
		default: break;
		}
		setOuterContentWidth(layout, layoutWidth);
		layoutWidth = getInnerContentWidth(layout);

		CrossAxisAlignment alignment = s.m_crossAxisAlignment;
		if (s.m_crossAxisDirection == AxisDirection::BackToFront)
		{
			if (alignment == CrossAxisAlignment::Start) alignment = CrossAxisAlignment::End;
			else if (alignment == CrossAxisAlignment::End) alignment = CrossAxisAlignment::Start;
		}
		for (auto node : nodes)
		{
			const float width = getContentWidth(node) * getScale(node);
			const float remainingWidth = layoutWidth - width;
			node->setIgnoreAnchorPointForPosition(false);
			node->setAnchorPoint({0.5f, 0.5f});
			switch (alignment)
			{
			case CrossAxisAlignment::Start: setPositionX(node, crossStartPadding() + width * 0.5f); break;
			case CrossAxisAlignment::Center: setPositionX(node, crossStartPadding() + remainingWidth * 0.5f + width * 0.5f); break;
			case CrossAxisAlignment::End: setPositionX(node, crossStartPadding() + remainingWidth + width * 0.5f); break;
			}
		}
	}

	void applyMainPositioning(Node* layout, const std::vector<Node*>& nodes, float totalGap)
	{
		float totalHeight = totalGap;
		for (auto node : nodes)
			totalHeight += getContentHeight(node) * getScale(node);
		const float layoutHeight = getInnerContentHeight(layout);
		float gapPercentage = 1.f;
		if (s.m_mainAxisScaling == AxisScaling::ScaleDownGaps)
		{
			if (totalHeight > layoutHeight && totalHeight - totalGap <= layoutHeight)
			{
				const float difference = totalHeight - layoutHeight;
				gapPercentage = 1.f - difference / totalGap;
				totalHeight = layoutHeight;
			}
			else if (totalHeight > layoutHeight)
			{
				gapPercentage = 0.f;
				totalHeight -= totalGap;
			}
		}
		const float remainingHeight = layoutHeight - totalHeight;
		float extraGap = remainingHeight;
		float offset = 0.f;
		switch (s.m_mainAxisAlignment)
		{
		case MainAxisAlignment::Start: extraGap = 0.f; offset = 0.f; break;
		case MainAxisAlignment::Center: extraGap = 0.f; offset = remainingHeight / 2; break;
		case MainAxisAlignment::End: extraGap = 0.f; offset = remainingHeight; break;
		case MainAxisAlignment::Even: extraGap = remainingHeight / (nodes.size() + 1); offset = extraGap; break;
		case MainAxisAlignment::Between: extraGap = remainingHeight / (nodes.size() - 1); offset = 0.0f; break;
		case MainAxisAlignment::Around: extraGap = remainingHeight / nodes.size(); offset = extraGap / 2.0f; break;
		}
		if (s.m_mainAxisDirection == AxisDirection::BackToFront)
			offset = layoutHeight - offset;
		Node* lastChild = nullptr;
		for (auto node : nodes)
		{
			if (lastChild)
				offset += (s.m_gap * gapPercentage) * (s.m_mainAxisDirection == AxisDirection::BackToFront ? -1.f : 1.f);
			const float height = getContentHeight(node) * getScale(node);
			node->setIgnoreAnchorPointForPosition(false);
			node->setAnchorPoint({0.5f, 0.5f});
			if (s.m_mainAxisDirection == AxisDirection::BackToFront)
			{
				setPositionY(node, axisStartPadding() + offset - height / 2);
				offset -= height + extraGap;
			}
			else
			{
				setPositionY(node, axisStartPadding() + offset + height / 2);
				offset += height + extraGap;
			}
			lastChild = node;
		}
	}

	void apply(Node* layout)
	{
		std::vector<Node*> realChildren;
		float totalGap = 0.f;
		Node* lastChild = nullptr;
		for (auto child : layout->getChildren())
		{
			if (s.m_ignoreInvisibleChildren && !child->isVisible())
				continue;
			if (lastChild)
				totalGap += s.m_gap;
			realChildren.push_back(child);
			lastChild = child;
		}
		for (auto child : realChildren)
		{
			const float expectedScale = s.m_originalScalesPerNode[child] * s.m_relativeScalesPerNode[child];
			const float scale = getScale(child);
			if (scale != expectedScale)
				s.m_originalScalesPerNode[child] = scale;
			s.m_relativeScalesPerNode[child] = 1.f;
		}
		auto crossScales = calculateCrossScaling(layout, realChildren);
		for (auto child : realChildren)
			if (crossScales.contains(child))
				s.m_relativeScalesPerNode[child] *= crossScales[child];
		auto mainScales = calculateMainScaling(layout, realChildren, totalGap);
		for (auto child : realChildren)
			if (mainScales.contains(child))
				s.m_relativeScalesPerNode[child] *= mainScales[child];
		for (auto child : realChildren)
			setScale(child, s.m_originalScalesPerNode[child] * s.m_relativeScalesPerNode[child]);
		applyCrossPositioning(layout, realChildren);
		applyMainPositioning(layout, realChildren, totalGap);
	}
};

void SimpleAxisLayout::apply(Node* on)
{
	Impl{*this}.apply(on);
}

// RowLayout (AxisLayout.cpp: one row, no options - priorities 0, scale limits 0.65..1, gap 5, centred on both axes,
// cross axis overflow allowed (the node's height becomes the row's), no growing)

RowLayout* RowLayout::create()
{
	auto ret = new RowLayout();
	ret->autorelease();
	return ret;
}

void RowLayout::apply(Node* on)
{
	constexpr float kMinScale = 0.65f, kMaxScale = 1.f;
	std::vector<Node*> nodes;
	for (auto child : on->getChildren())
		if (child->isVisible())
			nodes.push_back(child);
	for (auto node : nodes)
		node->setIgnoreAnchorPointForPosition(false);
	if (m_autoGrowAxis.has_value())
	{
		float total = 0.f;
		for (size_t i = 0; i < nodes.size(); i++)
			total += nodes[i]->getContentSize().width * nodes[i]->getScaleX() + (i ? m_gap : 0.f);
		on->setContentSize({std::max(total, *m_autoGrowAxis), on->getContentSize().height});
	}
	if (nodes.empty())
		return;
	// scaleByOpts(nullptr, scale, prio 0, squish) with no options: clamp(scale, min, max), or min when squishing
	auto clampScale = [&](float scale) { return std::clamp(scale, kMinScale, kMaxScale); };
	const float availableAxis = on->getContentSize().width;
	float scale = kMaxScale, squish = 1.f;
	float axisLength = 0.f, axisUnsquished = 0.f, crossLength = 0.f;
	auto fit = [&] {
		axisLength = axisUnsquished = crossLength = 0.f;
		for (size_t ix = 0; ix < nodes.size(); ix++)
		{
			Node* node = nodes[ix];
			if (m_autoScale)
				setNodeScale(node, 1.f);
			const float nodeScale = m_autoScale ? clampScale(scale) : 1.f;
			const Vec2 sz = Vec2(node->getContentSize().width * node->getScaleX(), node->getContentSize().height * node->getScaleY());
			const float posAxis = sz.x * nodeScale * squish, posCross = sz.y * nodeScale * squish;
			const float squishAxis = sz.x * (m_autoScale ? kMinScale : 1.f);
			if (ix)
			{
				axisLength += m_gap * scale * squish;
				axisUnsquished += m_gap * scale;
			}
			axisLength += posAxis;
			axisUnsquished += squishAxis;
			if (posCross / squish > crossLength)
				crossLength = posCross / squish;
		}
	};
	fit();
	int tries = 1000;
	while (axisLength > availableAxis)
	{
		// canTryScalingDown(.., scale - .002): stops at the minimum scale, then squishes
		const float down = scale - .002f;
		if (!(down < kMinScale || std::fabs(down - scale) < .001f))
		{
			scale = down;
			scale -= .002f;
		}
		else
		{
			scale = kMinScale;
			squish = availableAxis / axisUnsquished;
		}
		fit();
		if (tries-- <= 0)
			break;
	}
	const float firstScale = m_autoScale ? clampScale(scale) : 1.f;
	const float axisEndsLength = nodes.front()->getContentSize().width * nodes.front()->getScaleX() * firstScale / 2 +
								 nodes.back()->getContentSize().width * nodes.back()->getScaleX() * firstScale / 2;
	// cross axis overflow allowed: the node takes the row's height
	on->setContentSize({availableAxis, crossLength});
	float rowCrossPos = crossLength / 2 + crossLength / 2;   // centred: available.cross / 2 + total / 2
	rowCrossPos -= crossLength;
	float rowAxisPos = availableAxis / 2 - axisLength / 2;
	for (auto node : nodes)
		if (m_autoScale)
			setNodeScale(node, clampScale(scale));
	for (size_t ix = 0; ix < nodes.size(); ix++)
	{
		Node* node = nodes[ix];
		const Vec2 sz = Vec2(node->getContentSize().width * node->getScaleX(), node->getContentSize().height * node->getScaleY()) * squish;
		const Vec2 anchor = node->getAnchorPoint();
		if (ix == 0)
			rowAxisPos += axisEndsLength * scale / 2 * (1.f - squish);
		else
			rowAxisPos += m_gap * scale * squish;
		const float axisPos = rowAxisPos + sz.x * anchor.x;
		rowAxisPos += sz.x - axisEndsLength * scale * (1.f - squish) * 1.f / nodes.size();
		const float crossOffset = crossLength / 2 - sz.y * (.5f - anchor.y);
		node->setPosition(axisPos, rowCrossPos + crossOffset);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// GLabel

GLabel* GLabel::create(std::string_view text, std::string_view font)
{
	auto ret = new GLabel();
	if (ret->setBMFontFilePath(GameToolbox::getTextureString(std::string(font))))
	{
		ret->ax::Label::setString(text);
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

void GLabel::setString(std::string_view text)
{
	ax::Label::setString(text);
	applyLimitScale();
}

void GLabel::setLimitLabelWidth(float width, float maxScale, float minScale)
{
	_limitWidth = width;
	_defaultScale = maxScale;
	_minScale = minScale;
	applyLimitScale();
}

void GLabel::applyLimitScale()
{
	if (_limitWidth <= 0.f)
		return;
	const Vec2 size = getContentSize();
	if (size.x <= 0.f || size.y <= 0.f)
		return;
	float scale = std::min(_defaultScale, _limitWidth / size.x);
	if (_minScale > 0.f)
		scale = std::max(scale, _minScale);
	setScale(scale);
}

ui::Scale9Sprite* nineSlice(std::string_view file, const Rect& rect)
{
	const std::string path = GameToolbox::getTextureString(std::string(file));
	return rect.equals(Rect::zero) ? ui::Scale9Sprite::create(path) : ui::Scale9Sprite::create(path, rect);
}

Sprite* spriteFrame(std::string_view frame)
{
	return Sprite::createWithSpriteFrameName(frame);
}

// ---------------------------------------------------------------------------------------------------------------------
// Popup

bool Popup::initPopup(float width, float height, std::string_view bg)
{
	if (!PopupLayer::init())
		return false;
	setOpacity(105);
	m_size = {width, height};
	const Vec2 winSize = Director::getInstance()->getCanvasSize();

	m_bgSprite = nineSlice(bg);
	m_bgSprite->setContentSize(m_size);
	m_mainLayer->addChild(m_bgSprite);

	m_buttonMenu = GDMenu::create();
	m_mainLayer->addChild(m_buttonMenu, 100);

	m_mainLayer->setIgnoreAnchorPointForPosition(false);
	m_mainLayer->setPosition(winSize / 2);
	m_mainLayer->setContentSize(m_size);
	// CopySizeLayout(m_buttonMenu, m_bgSprite): both take the main layer's size, centred in it
	for (Node* n : {static_cast<Node*>(m_buttonMenu), static_cast<Node*>(m_bgSprite)})
	{
		n->setIgnoreAnchorPointForPosition(false);
		n->setContentSize(m_size);
		n->setPosition(m_size / 2);
	}
	setLayout(m_mainLayer, AnchorLayout::create());

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	m_closeBtn = OnlineUI::item(closeSpr, [this](Node* btn) { onClose(btn); });
	addChildAtPosition(m_buttonMenu, m_closeBtn, Anchor::TopLeft, {3.f, -3.f});
	return true;
}

void Popup::onClose(Object*)
{
	close();
}

void Popup::setTitle(std::string_view title, std::string_view font, float scale, float offset)
{
	if (!m_title)
	{
		m_title = Label::createWithBMFont(GameToolbox::getTextureString(std::string(font)), "");
		m_title->setLocalZOrder(2);
		addChildAtPosition(m_mainLayer, m_title, Anchor::Top, {0, -offset});
	}
	m_title->setString(title);
	GameToolbox::limitLabelWidth(m_title, m_size.x - 20.f, scale, .1f);
}

void Popup::show(Transitions t)
{
	PopupLayer::show(t);
}

AlertLayer* createQuickPopup(std::string_view title, std::string_view content, std::string_view btn1, std::string_view btn2,
							 std::function<void(AlertLayer*, bool)> selected, bool doShow)
{
	return createQuickPopup(title, content, btn1, btn2, 350.f, std::move(selected), doShow);
}

AlertLayer* createQuickPopup(std::string_view title, std::string_view content, std::string_view btn1, std::string_view btn2,
							 float width, std::function<void(AlertLayer*, bool)> selected, bool doShow)
{
	auto alert = AlertLayer::create(title, content, btn1, btn2, width, nullptr, nullptr);
	auto shared = std::make_shared<std::function<void(AlertLayer*, bool)>>(std::move(selected));
	alert->setBtn1Callback([alert, shared](Node*) {
		alert->close();
		if (*shared) (*shared)(alert, false);
	});
	alert->setBtn2Callback([alert, shared](Node*) {
		alert->close();
		if (*shared) (*shared)(alert, true);
	});
	if (doShow)
		alert->show();
	return alert;
}

// ---------------------------------------------------------------------------------------------------------------------
// TextInput

const char* getCommonFilterAllowedChars(CommonFilter filter)
{
	switch (filter)
	{
	default:
	case CommonFilter::Uint: return "0123456789";
	case CommonFilter::Int: return "-0123456789";
	case CommonFilter::Float: return "-.0123456789";
	case CommonFilter::ID: return "abcdefghijklmnopqrstuvwxyz0123456789-_.";
	case CommonFilter::Name: return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_ ";
	case CommonFilter::Any: return "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ#_-+/\\&$%^~*\'\"{}()[]<>=!?@,;.:|\xe2\x80\xa2 ";
	case CommonFilter::Hex: return "0123456789abcdefABCDEF";
	case CommonFilter::Base64Normal: return "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ+/=";
	case CommonFilter::Base64URL: return "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_=";
	case CommonFilter::Alphanumeric: return "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
	case CommonFilter::Alphabetic: return "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
	}
}

TextInput* TextInput::create(float width, std::string_view placeholder, std::string_view font)
{
	auto ret = new TextInput();
	if (ret->init(width, placeholder, font))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool TextInput::init(float width, std::string_view placeholder, std::string_view font)
{
	if (!Node::init())
		return false;
	constexpr float HEIGHT = 30.f;
	setContentSize({width, HEIGHT});
	setAnchorPoint({.5f, .5f});

	_bg = nineSlice("square02b_001.png", Rect(0, 0, 80, 80));
	_bg->setScale(.5f);
	_bg->setColor(Color32(0, 0, 0));
	_bg->setOpacity(90);
	_bg->setContentSize({width * 2, HEIGHT * 2});
	addChildAtPosition(this, _bg, Anchor::Center);

	_input = GDTextInput::create(width - 10.f, HEIGHT, placeholder, font);
	_input->setLabelPlaceholderColor(Color32(150, 150, 150));
	_input->setLabelPlaceholderScale(.5f);
	_input->setMaxLabelScale(.6f);
	addChildAtPosition(this, _input, Anchor::Center);
	return true;
}

void TextInput::setCommonFilter(CommonFilter f) { setFilter(getCommonFilterAllowedChars(f)); }
void TextInput::setFilter(std::string_view chars) { _input->setAllowedChars(chars); }
void TextInput::setMaxCharCount(size_t length) { _input->setCharLimit(length == 0 ? 9999999 : (int)length); }

void TextInput::setCallback(std::function<void(const std::string&)> cb)
{
	_onInput = std::move(cb);
	_input->onTextChanged = [this](GDTextInput* in) {
		if (_onInput && !_suppress)
			_onInput(in->getString());
	};
}

void TextInput::setTextAlign(TextInputAlign align)
{
	if (align == TextInputAlign::Left)
	{
		_input->setLabelAnchor({0.f, .5f});
		updateAnchoredPosition(_input, Anchor::Left, {5.f, 0.f});
	}
	else
	{
		_input->setLabelAnchor({.5f, .5f});
		updateAnchoredPosition(_input, Anchor::Center);
	}
}

void TextInput::setString(std::string_view str, bool triggerCallback)
{
	_input->setString(str);
	if (triggerCallback && _onInput)
		_onInput(_input->getString());
}

std::string TextInput::getString() const { return _input->getString(); }

// ---------------------------------------------------------------------------------------------------------------------
// LoadingSpinner

LoadingSpinner* LoadingSpinner::create(float sideLength)
{
	auto ret = new LoadingSpinner();
	if (ret->init(sideLength))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool LoadingSpinner::init(float sideLength)
{
	if (!Node::init())
		return false;
	setName("loading-spinner");
	setContentSize({sideLength, sideLength});
	setAnchorPoint({.5f, .5f});
	setCascadeOpacityEnabled(true);
	_spinner = Sprite::create(GameToolbox::getTextureString("loadingCircle.png"));
	_spinner->setBlendFunc({rhi::BlendFactor::ONE, rhi::BlendFactor::ONE});
	limitNodeSize(_spinner, getContentSize(), 1.f, .1f);
	addChildAtPosition(this, _spinner, Anchor::Center);
	auto spin = RepeatForever::create(RotateBy::create(1.f, 360.f));
	spin->setTag(1);
	_spinner->runAction(spin);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Notification

static std::deque<RefPtr<Notification>> s_notifications;

Notification* Notification::create(std::string_view text, NotificationIcon icon, float time)
{
	Node* iconNode = nullptr;
	switch (icon)
	{
	default:
	case NotificationIcon::None: break;
	case NotificationIcon::Loading: iconNode = LoadingSpinner::create(20.f); break;
	case NotificationIcon::Success: iconNode = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png"); break;
	case NotificationIcon::Warning: iconNode = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png"); break;
	case NotificationIcon::Error: iconNode = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png"); break;
	case NotificationIcon::Info: iconNode = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png"); break;
	}
	auto ret = new Notification();
	if (ret->init(text, iconNode, time))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool Notification::init(std::string_view text, Node* icon, float time)
{
	if (!Node::init())
		return false;
	_icon = icon;
	_time = time;
	_bg = nineSlice("square02b_small.png", Rect(0, 0, 40, 40));
	_bg->setColor(Color32(0, 0, 0));
	addChild(_bg);
	_content = Node::create();
	_content->setAnchorPoint({.5f, .5f});
	_content->setCascadeOpacityEnabled(true);
	addChild(_content);
	if (icon)
		_content->addChild(icon);
	_label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
	_label->setScale(.6f);
	_content->addChild(_label);
	setScale(.75f);
	layoutContent();
	return true;
}

// RowLayout()->setGap(5)->setAutoGrowAxis(0)->setAutoScale(false): the row is exactly as wide as its items
void Notification::layoutContent()
{
	if (_icon)
		limitNodeWidth(_icon, 19.f, 1.f, 0.f);
	auto row = RowLayout::create()->setGap(5.f)->setAutoGrowAxis(0.f)->setAutoScale(false);
	row->apply(_content);
	_bg->setContentSize(_content->getContentSize() + Vec2(10.f, 10.f));
}

void Notification::show()
{
	if (_showing)
		return;
	if (std::find(s_notifications.begin(), s_notifications.end(), this) == s_notifications.end())
		s_notifications.emplace_back(this);
	if (s_notifications.front().get() != this)
		return;
	const Vec2 winSize = Director::getInstance()->getCanvasSize();
	setPosition(winSize.x / 2, winSize.y / 4);
	// OverlayManager: above the running scene's children, in screen space
	auto scene = Director::getInstance()->getRunningScene();
	int z = 10;
	for (auto c : scene->getChildren())
		if (c->getLocalZOrder() != INT_MAX && c->getLocalZOrder() + 2 > z)
			z = c->getLocalZOrder() + 2;
	scene->addChild(this, z);
	_showing = true;

	_content->setOpacity(0);
	_content->setScale(.6f);
	_content->setPositionY(-60.f);
	_bg->setOpacity(0);
	_bg->setScale(.6f);
	_bg->setPositionY(-60.f);
	constexpr float FADEIN = .3f;
	runAction(Sequence::create(CallFunc::create([this] {
		_content->runAction(FadeTo::create(FADEIN, 255));
		_content->runAction(EaseExponentialOut::create(ScaleTo::create(FADEIN, 1.f, 1.f)));
		_content->runAction(EaseExponentialOut::create(MoveBy::create(FADEIN, {0.f, 60.f})));
		_bg->runAction(FadeTo::create(FADEIN, 150));
		_bg->runAction(EaseExponentialOut::create(ScaleTo::create(FADEIN, 1.f, 1.f)));
		_bg->runAction(EaseExponentialOut::create(MoveBy::create(FADEIN, {0.f, 60.f})));
	}), DelayTime::create(FADEIN), CallFunc::create([this] { waitThenHide(); }), nullptr));
}

void Notification::waitThenHide()
{
	stopAllActions();
	if (_time != 0.f)
		runAction(Sequence::create(DelayTime::create(_time), CallFunc::create([this] { hide(); }), nullptr));
}

void Notification::hide()
{
	stopAllActions();
	constexpr float FADEOUT = .5f;
	runAction(Sequence::create(CallFunc::create([this] {
		_content->runAction(EaseExponentialIn::create(FadeTo::create(FADEOUT, 0)));
		_content->runAction(EaseExponentialIn::create(MoveBy::create(FADEOUT, {0.f, -25.f})));
		_bg->runAction(EaseExponentialIn::create(FadeTo::create(FADEOUT, 0)));
		_bg->runAction(EaseExponentialIn::create(MoveBy::create(FADEOUT, {0.f, -25.f})));
	}), DelayTime::create(FADEOUT * .25f), CallFunc::create([this] {
		_content->runAction(EaseExponentialIn::create(ScaleTo::create(FADEOUT, .2f, .2f)));
		_bg->runAction(EaseExponentialIn::create(ScaleTo::create(FADEOUT, .2f, .2f)));
	}), DelayTime::create(FADEOUT * .75f), CallFunc::create([this] { showNextNotification(); }), nullptr));
}

void Notification::showNextNotification()
{
	_showing = false;
	RefPtr<Notification> keep(this);
	removeFromParent();
	if (!s_notifications.empty())
		s_notifications.pop_front();
	if (!s_notifications.empty())
		s_notifications.front()->show();
}

void openLinkInBrowser(const std::string& url)
{
	Application::getInstance()->openURL(url);
}

void readClipboard(std::function<void(std::string)> done)
{
	Device::getClipboardText([done = std::move(done)](std::string_view text) {
		std::string s(text);
		Director::getInstance()->postTask([done, s] { done(s); });
	});
}

}  // namespace widgets
