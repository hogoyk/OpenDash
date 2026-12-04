#include "SecretLayer2.h"
#include "CreatorLayer.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/scene/Scene.h"

USING_NS_AX;

// SecretLayer2::scene (2.2091 0x577ca0)
Scene* SecretLayer2::scene()
{
	Scene* scene = Scene::create();
	if (SecretLayer2* layer = SecretLayer2::create()) scene->addChild(layer);
	return scene;
}

// SecretLayer2::init (2.2091 0x577e20): the part with a counterpart here
bool SecretLayer2::init()
{
	if (!Layer::init()) return false;
	const Size win = Director::getInstance()->getVisibleSize();

	AudioEngine::stopAll();
	GameToolbox::playMusic("secretLoop02.mp3", true, 0.2f);

	// the gradient: anchor (0, 0), z -3, stretched 5 past each edge, colour (75, 0, 100)
	Sprite* gradient = Sprite::create("GJ_gradientBG.png");
	gradient->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(gradient, -3);
	const Size textureSize = gradient->getTextureRect().size;
	gradient->setScale((win.width + 10.f) / textureSize.width, (win.height + 10.f) / textureSize.height);
	gradient->setPosition(-5.f, -5.f);
	gradient->setColor(Color32(75, 0, 100));

	Label* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Vault of Secrets");
	title->setScale(1.f);
	addChild(title);
	title->setPosition(win.width * 0.5f, win.height - 24.f);

	// the back arrow, 24 from the left and 23 from the top
	GDMenu* menu = GDMenu::create();
	addChild(menu, 1);
	MenuItemSpriteExtra* back = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { onBack(); });
	back->setSizeMult(1.5f);
	back->setPosition(menu->convertToNodeSpace(Vec2(24.f, win.height - 23.f)));
	menu->addChild(back);

	// keyBackClicked (0x57f4e0) is onBack
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK) onBack();
	});
	return true;
}

// SecretLayer2::onBack (2.2091 0x57f430): the menu music returns and CreatorLayer fades in over 0.5 s
void SecretLayer2::onBack()
{
	if (_exiting) return;
	_exiting = true;
	GameManager::getInstance()->playMenuMusic();   // (tracked: a menu reached later must not restart it)
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, CreatorLayer::scene()));
}
