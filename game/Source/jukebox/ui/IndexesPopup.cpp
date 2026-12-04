#include "jukebox/ui/IndexesPopup.h"

#include "GDMenu.h"
#include "MenuItemToggler.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "widgets/ScrollLayer.h"
#include "jukebox/ui/JBUI.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

// ---------------------------------------------------------------------------------------------------------------------
// IndexCell

IndexCell* IndexCell::create(IndexesPopup* parentPopup, index::IndexSource* index, std::function<void()> onDelete, const Vec2& size)
{
	auto ret = new IndexCell();
	if (ret->init(parentPopup, index, std::move(onDelete), size))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool IndexCell::init(IndexesPopup* parentPopup, index::IndexSource* index, std::function<void()> onDelete, const Vec2& size)
{
	if (!Node::init())
		return false;
	static constexpr float HORIZONTAL_PADDING = 2.5f;
	m_parentPopup = parentPopup;
	m_index = index;
	m_onDelete = std::move(onDelete);

	setContentSize(size);
	setAnchorPoint({0.5f, 0.5f});

	auto bg = nineSlice("square02b_001.png");
	bg->setColor(Color32(0, 0, 0));
	bg->setOpacity(75);
	bg->setScale(0.3f);
	bg->setContentSize(size / bg->getScale());
	addChildAtPosition(this, bg, Anchor::Center);

	// CCMenuItemToggler::createWithStandardSprites(target, selector, 1.0): GJ_checkOff / GJ_checkOn
	auto sprOff = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	auto sprOn = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	m_toggleButton = MenuItemToggler::create(sprOff, sprOn, [this](MenuItemToggler*) { onToggle(); });
	m_toggleButton->setScale(0.7f);
	m_toggleButton->setAnchorPoint({0.5f, 0.5f});

	auto buttonsMenu = GDMenu::create();
	buttonsMenu->addChild(m_toggleButton);
	buttonsMenu->setAnchorPoint({1.0f, 0.5f});
	buttonsMenu->setContentSize({50.f, 30.f});

	if (m_index->m_userAdded)
	{
		auto sprite = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
		auto deleteButton = ui::button(sprite, [this] { this->onDelete(); });
		deleteButton->setName("delete-button");
		setNodeScale(deleteButton, 0.7f);
		buttonsMenu->addChild(deleteButton);
	}

	setLayout(buttonsMenu, SimpleRowLayout::create()
							   ->setGap(5.0f)
							   ->setMainAxisAlignment(MainAxisAlignment::Even)
							   ->setMainAxisScaling(AxisScaling::ScaleDown)
							   ->setCrossAxisScaling(AxisScaling::ScaleDown));
	buttonsMenu->setName("button-menu");

	auto inputNode = TextInput::create(size.x - HORIZONTAL_PADDING * 2 - buttonsMenu->getContentSize().width, "Index url", "chatFont.fnt");
	inputNode->setScale(1.f);
	inputNode->setCommonFilter(CommonFilter::Any);
	inputNode->setMaxCharCount(300);
	inputNode->setString(m_index->m_url, false);
	inputNode->setTextAlign(TextInputAlign::Left);
	inputNode->setCallback([this](const std::string& str) { m_index->m_url = str; });

	auto menu = GDMenu::create();
	menu->addChild(inputNode);
	menu->addChild(buttonsMenu);
	setLayout(menu, SimpleRowLayout::create()->setGap(5.0f)->setMainAxisAlignment(MainAxisAlignment::Between)->setMainAxisScaling(AxisScaling::Scale));
	menu->setName("menu");
	menu->setAnchorPoint({0.5f, 0.5f});
	menu->setContentSize({size.x - HORIZONTAL_PADDING * 2, size.y});
	updateLayout(menu);

	addChildAtPosition(this, menu, Anchor::Center, {0.0f, 0.0f});
	updateUI();
	return true;
}

void IndexCell::updateUI() { m_toggleButton->toggle(m_index->m_enabled); }

void IndexCell::onToggle()
{
	m_index->m_enabled = !m_index->m_enabled;
	updateUI();
	// Cancel the toggling of the button by cocos that happens after the callback.
	m_toggleButton->toggle(!m_toggleButton->isToggled());
}

void IndexCell::onDelete()
{
	if (m_onDelete)
		m_onDelete();
}

// ---------------------------------------------------------------------------------------------------------------------
// IndexesPopup

IndexesPopup* IndexesPopup::create(std::vector<index::IndexSource> indexes, IndexesCallback setIndexesCallback)
{
	auto ret = new IndexesPopup();
	if (ret->init(std::move(indexes), std::move(setIndexesCallback)))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool IndexesPopup::init(std::vector<index::IndexSource> indexes, IndexesCallback setIndexesCallback)
{
	const Vec2 size = getPopupSize();
	if (!initPopup(size.x, size.y))
		return false;
	m_indexes = std::move(indexes);
	m_setIndexesCallback = std::move(setIndexesCallback);
	createList();

	auto spr = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
	spr->setScale(0.7f);
	auto addBtn = ui::button(spr, [this] { onAdd(); });
	addBtn->setAnchorPoint({0.5f, 0.5f});
	auto menu = GDMenu::create();
	menu->addChild(addBtn);
	menu->setLocalZOrder(1);
	addChildAtPosition(m_mainLayer, menu, Anchor::BottomRight,
					   {-5.f - addBtn->getContentSize().width / 2.f, 8.f + addBtn->getContentSize().height / 2.f});
	return true;
}

void IndexesPopup::onClose(Object* sender)
{
	if (m_setIndexesCallback)
		m_setIndexesCallback(m_indexes);
	Popup::onClose(sender);
}

void IndexesPopup::onAdd()
{
	m_indexes.push_back({"", true, true});
	createList();
}

void IndexesPopup::createList()
{
	const Vec2 size = m_mainLayer->getContentSize();
	constexpr float s_padding = 5.f;
	if (m_list)
		m_list->removeFromParent();
	m_list = ScrollLayer::create({size.x - s_padding * 2, size.y - s_padding * 2 - 4.f});
	m_list->setPosition({s_padding, s_padding + 2.f});
	for (size_t i = 0; i < m_indexes.size(); i++)
	{
		auto cell = IndexCell::create(
			this, &m_indexes[i],
			[this, i] {
				m_indexes.erase(m_indexes.begin() + (ptrdiff_t)i);
				// (the cell's own button is in the list being rebuilt: rebuild after the press)
				runAction(CallFunc::create([this] { createList(); }));
			},
			{getPopupSize().x - s_padding * 2, 35.f});
		cell->setAnchorPoint({0.f, 0.f});
		m_list->m_contentLayer->addChild(cell);
	}
	auto menu = GDMenu::create();
	menu->setContentSize({0.f, 36.f});
	m_list->m_contentLayer->addChild(menu);
	setLayout(m_list->m_contentLayer, SimpleColumnLayout::create()
										  ->setMainAxisDirection(AxisDirection::TopToBottom)
										  ->setMainAxisAlignment(MainAxisAlignment::Start)
										  ->setMainAxisScaling(AxisScaling::Grow)
										  ->setGap(s_padding / 2));
	m_mainLayer->addChild(m_list);
}

}  // namespace jukebox
