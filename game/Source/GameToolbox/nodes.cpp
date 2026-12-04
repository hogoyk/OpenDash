#include <climits>
#include <algorithm>
#include "nodes.h"

#include "axmol/2d/Transition.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Label.h"
#include "AltDirector.h"

#include "getTextureString.h"

USING_NS_AX;


// cocos2d::CCLabelBMFont::limitLabelWidth (gd-ida-decomp.cpp:816032): from scale 1, shrink to width/w only when
// the text is wider (and the limit > 0), then cap at normalScale and floor at minScale - each only when non-zero.
void GameToolbox::limitLabelWidth(ax::Label* label, float width, float normalScale, float minScale) {
	label->setScale(1.f);
	const float w = label->getContentSize().width;
	float s = label->getScale();
	if (w > width && width > 0.f) s = width / w;
	if (normalScale != 0.f && normalScale <= s) s = normalScale;
	if (minScale != 0.f && minScale >= s) s = minScale;
	label->setScale(s);
}

// cocos2d::CCDirector::popSceneWithTransition (libcocos2d 0xc2440): pop the running scene; with scenes left, the new top
// comes in through a transition (1 = MoveInT, else Fade) and the popped scene is cleaned up; with none left the game ends.
void GameToolbox::popSceneWithTransition(float duration, PopTransition type) {
	AltDirector* director = AltDirector::getInstance();
	if (!director->getRunningScene()) return;

	director->popScene();
	if (director->getScenesStack().empty())
	{
		director->end();
		return;
	}
	director->setSendCleanupToScene(true);
	Scene* top = director->getScenesStack().back();
	if (type == kPopTransitionShop)
		director->replaceScene(TransitionMoveInT::create(duration, top));
	else
		director->replaceScene(TransitionFade::create(duration, top));
}

// CCLabelBMFont::create(text, fnt, width, alignment): the font file name gets the quality suffix
Label* GameToolbox::createBMFont(const std::string& text, const std::string& font, int width, TextHAlignment alignment) {
	return Label::createWithBMFont(getTextureString(font), text, alignment, width);
}

// GameToolbox::alignItemsHorisontally (2.2091 0x6c740): the items side by side, `gap` apart, centred on x = 0 and then
// moved by `position` (each keeps its own y: the position is added to the one the loop just set)
void GameToolbox::alignItemsHorizontally(const ax::Vector<Node*>& items, float gap, Point position)
{
	float total = -gap;
	for (Node* item : items)
		total += item->getContentSize().width * item->getScaleX() + gap;

	float x = -total * 0.5f;
	for (Node* item : items)
	{
		const float w = item->getContentSize().width * item->getScaleX();
		item->setPosition(Vec2(w * 0.5f + x, 0.f));
		item->setPosition(position + item->getPosition());
		x += w + gap;
	}
}

// cocos2d::CCScene::getHighestChildZ (libcocos2d 0x53920): the largest child z, 0 when none is higher. (The engine's ImGui
// input tracker sits at INT_MAX in every scene and is skipped: "highest + 1" would overflow.)
int GameToolbox::getHighestChildZ(ax::Node* node)
{
	int highest = 0;
	for (Node* child : node->getChildren())
	{
		const int z = child->getLocalZOrder();
		if (z != INT_MAX) highest = std::max(highest, z);
	}
	return highest;
}

Sprite* GameToolbox::createProgressBar(float scale, int percent, Color32 color)
{
	auto bar = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	bar->setColor(Color32(0, 0, 0, 255));
	bar->setOpacity(125);   // after setColor: setColor(Color32) overwrites the opacity
	bar->setScale(scale);
	addProgressBarFill(bar, percent, color, 1);
	return bar;
}

void GameToolbox::addProgressBarFill(Sprite* bar, int percent, Color32 color, int z)
{
	auto fill = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	fill->setScaleX(0.992f);
	fill->setScaleY(0.86f);
	fill->setColor(Color32(color.r, color.g, color.b, 255));
	const float w = fill->getTextureRect().size.width;
	bar->addChild(fill, z);
	fill->setAnchorPoint({0.f, 0.5f});
	fill->setPosition((w - 0.992f * w) * 0.5f, bar->getContentSize().height * 0.5f);
	float cut = ((float)percent / 100.f) * w;
	if (w <= cut) cut = w;
	fill->setTextureRect(Rect(0.f, 0.f, cut, fill->getTextureRect().size.height));
}
