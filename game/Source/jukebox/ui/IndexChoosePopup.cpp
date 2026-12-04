#include "jukebox/ui/IndexChoosePopup.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "axmol/2d/Sprite.h"
#include "jukebox/IndexManager.h"
#include "jukebox/ui/JBUI.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

IndexChoosePopup* IndexChoosePopup::create(std::vector<std::string> indexIDs, std::function<void(const std::string&)> chooseIndex)
{
	auto ret = new IndexChoosePopup();
	if (ret->init(std::move(indexIDs), std::move(chooseIndex)))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool IndexChoosePopup::init(std::vector<std::string> indexIDs, std::function<void(const std::string&)> chooseIndex)
{
	if (!initPopup(280.0f, 80.0f))
		return false;
	m_indexIDs = std::move(indexIDs);
	m_chooseIndex = std::move(chooseIndex);

	auto menu = GDMenu::create();
	menu->setContentSize({m_mainLayer->getContentSize().width - 10.f, m_mainLayer->getContentSize().height - 20.f});

	auto switchMenu = GDMenu::create();
	setLayout(switchMenu, RowLayout::create());
	switchMenu->setContentSize({menu->getContentSize().width, 40.f});

	auto spriteLeft = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
	spriteLeft->setScale(1.5);
	auto btnLeft = ui::button(spriteLeft, [this] { onLeft(); });

	auto spriteRight = Sprite::createWithSpriteFrameName("edit_rightBtn_001.png");
	spriteRight->setScale(1.5);
	auto btnRight = ui::button(spriteRight, [this] { onRight(); });

	auto label = GLabel::create("", "bigFont.fnt");
	m_label = label;
	label->setLimitLabelWidth(switchMenu->getContentSize().width - 10.f, 0.8f, 0.1f);
	label->setName("index-name");
	auto labelMenu = GDMenu::create();
	labelMenu->addChild(label);
	labelMenu->setContentSize({switchMenu->getContentSize().width, labelMenu->getContentSize().height});
	// (addChildAtPosition re-adds a child it is given: the label is already in the menu, CCNode::addChild then
	// just asserts in debug - the position and options are what count)
	label->removeFromParent();
	addChildAtPosition(labelMenu, label, Anchor::Center);

	switchMenu->addChild(btnLeft);
	switchMenu->addChild(labelMenu);
	switchMenu->addChild(btnRight);
	updateLayout(switchMenu);

	auto addSongButton = OnlineUI::item(ButtonSprite::create("OK"), [this](Node*) { onOK(); });
	auto addSongMenu = GDMenu::create();
	addSongMenu->setName("add-song-menu");
	addSongButton->setName("add-song-button");
	addSongMenu->setAnchorPoint({0.5f, 0.5f});
	addSongMenu->setContentSize(addSongButton->getContentSize());
	addChildAtPosition(addSongMenu, addSongButton, Anchor::Center);

	addChildAtPosition(menu, switchMenu, Anchor::Center);
	addChildAtPosition(m_mainLayer, menu, Anchor::Center);
	addChildAtPosition(m_mainLayer, addSongMenu, Anchor::Bottom, {0, 3});

	label->setPositionY(label->getPositionY() + 1.f);
	updateLabel();
	return true;
}

void IndexChoosePopup::updateLabel()
{
	m_label->setText(IndexManager::get().getIndexName(m_indexIDs.at(m_currentIndex)).value_or(m_indexIDs.at(m_currentIndex)));
}

void IndexChoosePopup::onLeft()
{
	m_currentIndex = (m_currentIndex - 1 + (int)m_indexIDs.size()) % (int)m_indexIDs.size();
	updateLabel();
}

void IndexChoosePopup::onRight()
{
	m_currentIndex = (m_currentIndex + 1) % (int)m_indexIDs.size();
	updateLabel();
}

void IndexChoosePopup::onOK()
{
	m_chooseIndex(m_indexIDs.at(m_currentIndex));
	m_closeBtn->activate();
}

}  // namespace jukebox
