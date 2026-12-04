// Smoke entries for EmoteText (emo_text): plain text, colour tags, inline emotes, emotes-only jumbo, long wrapping text
// and a real-looking comment.
#include "SmokeRegistry.h"
#include <cstdio>

#include "EmoteSprite.h"
#include "EmoteText.h"
#include "axmol/base/Director.h"
#include "axmol/2d/Layer.h"
#include "axmol/scene/Scene.h"

OD_SMOKE_UI(emo_text)
{
	auto winSize = ax::Director::getInstance()->getVisibleSize();
	auto layer = ax::LayerColor::create(ax::Color32(24, 24, 48, 255));
	const float x = 24.f;
	float y = winSize.height - 24.f;
	auto add = [&](const char* text, bool jumbo, float width) {
		EmoteText* t = EmoteText::create(text, "chatFont.fnt", 0.5f, width, ax::Vec2(0.f, 1.f), 20.f);
		if (jumbo)
			t->setJumbo(EmoteConfig::limits().jumbo);
		// EmoteText nodes are centre-anchored (TextArea convention): place the centre, not the top-left
		const float h = t->getContentSize().height;
		t->setPosition(ax::Vec2(x + width * 0.5f, y - h * 0.5f));
		layer->addChild(t);
		std::fprintf(stderr, "emo_text: lines=%d emotes=%d \"%s\"\n", t->getLineCount(), (int)t->getEmotes().size(), text);
		y -= h + 40.f;
	};
	add("Hello world this is plain text", false, 400.f);
	add("<cr>red</c> and <cg>green</c> and <cb>blue</c> text", false, 400.f);
	add("good game :dizzy: nice :like: work", false, 400.f);
	add(":easy::normal::hard:", true, 400.f);
	add("this is a long comment with :laugh: emotes in the middle that has to wrap over several lines :wink: and keep going until it ends :joy:", false, 300.f);
	add("i really liked this level :yay: the jumps were fair and the decoration is great :hyped: thanks for sharing", false, 380.f);
	ax::Director::getInstance()->getRunningScene()->addChild(layer, 1000);
}
