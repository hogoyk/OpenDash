#include "TutorialLayer.h"
#include "GDMenu.h"
#include "ButtonSprite.h"
#include "MenuItemSpriteExtra.h"
#include "TextArea.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/ui/Scale9Sprite.h"
#include <fmt/format.h>

USING_NS_AX;

TutorialLayer* TutorialLayer::create()
{
	auto layer = new TutorialLayer();
	if (!layer->init())
	{
		delete layer;
		return nullptr;
	}
	layer->autorelease();
	return layer;
}

// TutorialLayer::init (2.2091 0x66f200)
bool TutorialLayer::init()
{
	if (!PopupLayer::init()) return false;

	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f;
	const float cy = win.height * 0.5f;

	_tutorialLayer = Layer::create();
	_mainLayer->addChild(_tutorialLayer);

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	panel->setOpacity(255);
	panel->setContentSize({420.f, 260.f});
	panel->setPosition(cx, cy);
	_mainLayer->addChild(panel, -1);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "How To Play");
	_mainLayer->addChild(title, 20);
	title->setPosition(cx, cy + 130.f - 25.f);
	if (title->getContentSize().width > 300.f)
		title->setScale(300.f / title->getContentSize().width);

	auto closeItem = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { close(); });
	closeItem->setSizeMult(1.4f);
	_buttonMenu = GDMenu::createWithItems({closeItem});
	_buttonMenu->setPosition(cx - 210.f + 10.f, cy + 130.f - 10.f);
	_mainLayer->addChild(_buttonMenu, 10);

	_nextButton = MenuItemSpriteExtra::create(
		ButtonSprite::create("Next", 220, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 40.f), [this](Node*) { onNext(); });
	_buttonMenu->addChild(_nextButton);
	_exitButton = MenuItemSpriteExtra::create(
		ButtonSprite::create("Exit", 220, 0, 0.6f, false, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 40.f), [this](Node*) { close(); });
	_buttonMenu->addChild(_exitButton);

	// both sit at the window's bottom right, given in the scene's space and moved into the menu's
	_nextButton->setPosition(Vec2(cx + 210.f - 52.f, cy - 130.f + 50.f) - _buttonMenu->getPosition());
	_exitButton->setPosition(_nextButton->getPosition());
	_exitButton->setVisible(false);

	_page = 0;
	loadPage(1);
	return true;
}

void TutorialLayer::removePageTexture()
{
	if (_page)
		Director::getInstance()->getTextureCache()->removeTextureForKey(
			GameToolbox::getTextureString(fmt::format("tutorial_{:02d}.png", _page)));
}

// TutorialLayer::loadPage (2.2091 0x66f780): the page's picture at the window's bottom left and its text under the title
void TutorialLayer::loadPage(int page)
{
	_tutorialLayer->removeAllChildrenWithCleanup(true);
	removePageTexture();
	_page = page;

	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f;
	const float cy = win.height * 0.5f;

	auto picture = Sprite::create(GameToolbox::getTextureString(fmt::format("tutorial_{:02d}.png", page)));
	picture->setStretchEnabled(false);
	picture->setAnchorPoint({0.f, 0.f});
	_tutorialLayer->addChild(picture);
	picture->setPosition(cx - 210.f + 10.f, cy - 130.f + 10.f);

	float scale = 0.7f;
	float yOffset = 0.f;
	float lineHeight = 40.f;
	std::string text;
	switch (page)
	{
		case 1:
			text = "<cg>Tap</c> the screen to jump.\n<cg>Hold</c> down to keep jumping.";
			break;
		case 2:
			text = "<cg>Hold</c> to fly up.\n<cg>Release</c> to fly down.";
			break;
		case 3:
			text = "You can enter <cl>practice mode</c> from the pause menu.\nPractice mode lets you place <cg>checkpoints</c>.";
			scale = 0.6f;
			yOffset = -13.f;
			break;
		case 4:
			text = "You can place checkpoints manually, or use the auto-checkpoint feature.\nTap the delete button to remove your last checkpoint.";
			scale = 0.55f;
			yOffset = -13.f;
			lineHeight = 45.f;
			break;
		case 5:
			text = "<cy>Jump Orbs</c> activate when you are on top of them.\n<cg>Tap</c> while touching an orb to interact with it and use its effect.";
			scale = 0.6f;
			yOffset = -13.f;
			break;
		default:
			break;
	}
	auto textArea = TextArea::create(text, "bigFont.fnt", 1.f, 400.f / scale, {0.5f, 1.f}, lineHeight);
	textArea->setScale(scale);
	_tutorialLayer->addChild(textArea);
	textArea->setPosition(cx, cy + 130.f - 75.f + yOffset);

	// the last page swaps Next for Exit
	const bool last = _page >= 5;
	_nextButton->setVisible(!last);
	_nextButton->setEnabled(!last);
	_exitButton->setVisible(last);
	_exitButton->setEnabled(last);
}

// the Next button (2.2091 0x66f760): the following page, Exit's job past the last
void TutorialLayer::onNext()
{
	if (_page < 5)
		loadPage(_page + 1);
	else
		close();
}

// TutorialLayer::onClose (2.2091 0x66fdd0)
void TutorialLayer::close()
{
	_tutorialLayer->removeAllChildrenWithCleanup(true);
	removePageTexture();
	PopupLayer::close();
}
