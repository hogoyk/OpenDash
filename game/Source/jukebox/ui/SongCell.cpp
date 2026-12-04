#include "jukebox/ui/SongCell.h"

#include <fmt/format.h>

#include "GDMenu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "widgets/Widgets.h"
#include "jukebox/ui/JBUI.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

SongCell* SongCell::create(int id, SongMetadata* songInfo, const Vec2& size, std::function<void()> selectCallback)
{
	auto ret = new SongCell();
	if (ret->init(id, songInfo, size, std::move(selectCallback)))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool SongCell::init(int id, SongMetadata* songInfo, const Vec2& size, std::function<void()> selectCallback)
{
	if (!Node::init())
		return false;
	m_songID = id;
	m_active = songInfo;
	m_callback = std::move(selectCallback);

	setContentSize(size);
	setAnchorPoint({0.5f, 0.5f});

	auto bg = nineSlice("square02b_001.png");
	bg->setColor(Color32(0, 0, 0));
	bg->setOpacity(75);
	bg->setScale(0.3f);
	bg->setContentSize(size / bg->getScale());
	addChildAtPosition(this, bg, Anchor::Center);

	auto label = GLabel::create(songInfo->name, "bigFont.fnt");
	label->setAnchorPoint({0, 0.5f});
	label->setLimitLabelWidth(240.f, 0.8f, 0.1f);
	label->setPosition({12.f, 40.f});
	addChild(label);
	auto author = GLabel::create(songInfo->artist, "goldFont.fnt");
	author->setAnchorPoint({0, 0.5f});
	author->setLimitLabelWidth(260.f, 0.6f, 0.1f);
	author->setPosition({12.f, 15.f});
	addChild(author);
	auto idLabel = GLabel::create(fmt::format("#{}", id), "chatFont.fnt");
	idLabel->setPosition({size.x - 5.f, 0 + 3.f});
	idLabel->setAnchorPoint({1.0f, 0.0f});
	idLabel->setColor(Color32(230, 230, 230));
	idLabel->setScale(0.6f);
	addChild(idLabel);
	auto menu = GDMenu::create();
	auto spr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	spr->setFlippedX(true);
	spr->setScale(0.8f);
	auto btn = ui::button(spr, [this] { if (m_callback) m_callback(); });
	menu->addChild(btn);
	addChild(menu);
	menu->setPosition({290.f, 30.f});
	return true;
}

}  // namespace jukebox
