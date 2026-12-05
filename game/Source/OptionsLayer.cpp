#include "OptionsLayer.h"
#include "GameToolbox/rand.h"
#include "ButtonSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "Slider.h"
#include "GameToolbox/audio.h"
#include "axmol/2d/Menu.h"
#include "GDMenu.h"
#include "axmol/base/Director.h"
#include "DropDownLayer.h"
#include "AccountLoginLayer.h"
#include "AlertLayer.h"
#include "GameToolbox/network.h"
#include "GameSettingsLayer.h"
#include "ParentalOptionsLayer.h"
#include "TutorialLayer.h"
#include "VideoOptionsLayer.h"
#include "DialogLayer.h"
#include "SecretLayer.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/scene/Scene.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include <cmath>
#include <cstdlib>
#include <memory>
#include <new>

USING_NS_AX;

OptionsLayer* OptionsLayer::create()
{
	auto layer = new (std::nothrow) OptionsLayer();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// OptionsLayer::customSetup (GD 2.209 0x4c7c70): seven GJ_button_01 buttons, 130 wide in the top two rows, 78 in the bottom one
// (Account, How To Play / Options, Graphics / Rate, Parent, Help); then vault lock, Menu Music toggle (gv 0122), Music / SFX sliders.
bool OptionsLayer::init()
{

	auto scrollLayer = Layer::create();

	// goldFont / GJ_button_01 buttons in a menu at (W/2, H/2 + 80)
	auto button = [](const char* text, int width, std::function<void(Node*)> cb) {
		auto spr = ButtonSprite::create(text, width, 0, 1.f, true, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
		return MenuItemSpriteExtra::create(spr, cb);
	};
	auto accountBtn = button("Account", 130, [](Node*) {
		if (!GameToolbox::kAccountsEnabled)   // (OpenDash: no accounts in the web build - GameToolbox/network.h)
		{
			AlertLayer::create("Account", "Accounts are not available in the <cy>web version</c>.", "OK", 300.f, nullptr)->show();
			return;
		}
		AccountLayer::create()->showLayer();
	});
	auto howToPlayBtn = button("How To Play", 130, [](Node*) { TutorialLayer::create()->show(); });
	auto optionsBtn = button("Options", 130, [](Node*) { GameSettingsLayer::create()->show(); });   // FUN_1404c8a40
	auto graphicsBtn = button("Graphics", 130, [](Node*) { VideoOptionsLayer::create()->show(); });   // onVideo
	auto rateBtn = button("Rate", 78, [](Node*) { onRate(); });
	auto parentBtn = button("Parent", 78, [](Node*) { ParentalOptionsLayer::create()->show(); });   // FUN_1404c8a70
	// onSupport: the Settings drop-down leaves, and OptionsLayer::layerHidden (:360976) then opens SupportLayer
	auto dropdown = std::make_shared<DropDownLayer*>(nullptr);
	auto helpBtn = button("Help", 78, [dropdown](Node*) {
		if (*dropdown) (*dropdown)->hideLayer();
		Director::getInstance()->getRunningScene()->runAction(Sequence::create(
			DelayTime::create(0.5f), CallFunc::create([]() { SupportLayer::create()->showLayer(); }), nullptr));
	});

	auto menu = GDMenu::createWithItems({accountBtn, howToPlayBtn, optionsBtn, graphicsBtn, rateBtn, parentBtn, helpBtn});

	scrollLayer->addChild(menu);
	// scrollLayer sits at (W/2, H/2 - 5) inside the drop-down's list
	menu->setPosition({0.0f, 85.0f});

	accountBtn->setPosition({-79.0f, 0.0f});
	howToPlayBtn->setPosition({79.0f, 0.0f});
	optionsBtn->setPosition({-79.0f, -40.0f});
	graphicsBtn->setPosition({79.0f, -40.0f});
	rateBtn->setPosition({-105.0f, -80.0f});
	parentBtn->setPosition({0.0f, -80.0f});
	helpBtn->setPosition({105.0f, -80.0f});

	// Positions below are GD's screen coordinates (W/2, H/2 + ...) moved into scrollLayer's space (origin W/2, H/2 - 5)
	const Vec2 win = Director::getInstance()->getVisibleSize();
	auto gm = GameManager::getInstance();

	// Secret vault lock at the top-right (GD (W - 20, H - 18)): GJ_lock_open once 10 of stat "12" are collected, else a grey lock
	// with the 10 needed (coin icon 0.5, "10" at 0.4).
	auto vaultMenu = GDMenu::create();
	scrollLayer->addChild(vaultMenu);
	const bool unlocked = GameStatsManager::getStat("12") >= 10;
	auto lockSpr = Sprite::createWithSpriteFrameName(unlocked ? "GJ_lock_open_001.png" : "GJ_lockGray_001.png");
	if (!unlocked)
	{
		const Size lockSize = lockSpr->getContentSize();
		auto coin = Sprite::createWithSpriteFrameName("GJ_coinsIcon2_001.png");
		coin->setScale(0.5f);
		coin->setPosition({lockSize.width * 0.5f + 7.5f, lockSize.height * 0.5f - 21.f});
		lockSpr->addChild(coin);
		auto cost = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "10");
		cost->setScale(0.4f);
		cost->setPosition({lockSize.width * 0.5f - 7.5f, lockSize.height * 0.5f - 21.f});
		lockSpr->addChild(cost);
	}
	// m_lastVaultDialog (+0x298) starts at -1 (this layer does not outlive init: the value lives with the button)
	auto lastVaultDialog = std::make_shared<int>(-1);
	auto vault = MenuItemSpriteExtra::create(lockSpr, [dropdown, lastVaultDialog](Node*) {
		if (*dropdown) onSecretVault(*dropdown, *lastVaultDialog);
	});
	vault->setSizeMult(1.5f);
	vault->setScaleMultiplier(1.5f);   // the decomp writes 1.5 to the item's +372 (m_scaleMultiplier)
	vaultMenu->addChild(vault);
	vault->setPosition({win.x * 0.5f - 20.f, win.y * 0.5f - 13.f});

	// Music and SFX sliders: "Music" label at (W/2, H/2 - 34) with its slider 20 below, "SFX" 40 below that. The
	// slider values are the saved volumes (GameManager _bgVolume / _sfxVolume).
	auto musicLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Music");
	scrollLayer->addChild(musicLabel);
	musicLabel->setPosition({0.f, -29.f});
	musicLabel->setScale(0.6f);   // OptionsLayer::customSetup (2.209 0x4c7c70): label scale 0.6 (0x3f19999a)

	auto musicSlider = Slider::create([this](SliderThumb* t) { musicSliderChanged(t); });
	scrollLayer->addChild(musicSlider);
	musicSlider->setBarVisibility(true);
	musicSlider->setPosition({0.f, -49.f});
	musicSlider->setValue(gm->_bgVolume);

	auto sfxLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "SFX");
	scrollLayer->addChild(sfxLabel);
	sfxLabel->setPosition({0.f, -69.f});
	sfxLabel->setScale(0.6f);

	auto sfxSlider = Slider::create([this](SliderThumb* t) { sfxSliderChanged(t); });
	scrollLayer->addChild(sfxSlider);
	sfxSlider->setBarVisibility(true);
	sfxSlider->setPosition({0.f, -89.f});
	sfxSlider->setValue(gm->_sfxVolume);

	// Menu Music (gv 0122 is the off switch): a checkbox that is ticked while the music plays, 0.6 with a 0.35 label
	// above it, at the Music label + (145, -35)
	auto menuMusicMenu = GDMenu::create();
	scrollLayer->addChild(menuMusicMenu);
	createToggleButton("Menu\nMusic", [this](MenuItemToggler*) { onMenuMusic(); }, !gm->getGameVariable("0122"),
					   menuMusicMenu, {145.f, -64.f}, scrollLayer, 0.6f, 0.35f, 0.f, {0.f, 2.f}, "bigFont.fnt", true);

	auto dropdownlayer = DropDownLayer::create(scrollLayer, "Settings");
	*dropdown = dropdownlayer;
	dropdownlayer->showLayer();
	return true;
}

// OptionsLayer::onSecretVault (2.2091 0x4cbd30): below 10 user coins (stat "12") the Guard says one line (a random
// one 0..10 first, then the next each click, back to the first past the last); else The Vault (SecretLayer) fades in
void OptionsLayer::onSecretVault(DropDownLayer* layer, int& lastVaultDialog)
{
	if (GameStatsManager::getStat("12") >= 10)
	{
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, SecretLayer::scene()));
		return;
	}
	int index;
	if (lastVaultDialog >= 0)
		index = lastVaultDialog + 1;
	else
		index = (int)roundf((float)(GameToolbox::crand() % 32768) / 32767.f * 10.f);   // MSVC rand()
	lastVaultDialog = index;
	if (index > 10)
	{
		lastVaultDialog = 0;
		index = 0;
	}
	static const char* const kLines[11] = {"Go away!", "No!", "It's a secret...", "Stop it!", "Not allowed!", "Why u click?",
										   "Nothing to see here...", "Don't touch!", "Just, stop.", "No one seems to be home.",
										   "zzzZZZ..."};
	DialogObject* object = DialogObject::create("The Guard", kLines[index], 1, 1.f, false, Color32(255, 255, 255));
	DialogLayer* dialog = DialogLayer::createDialogLayer(object, {}, 1);
	layer->addChild(dialog, 100);
	const Size win = Director::getInstance()->getVisibleSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// OptionsLayer::onRate (2.2091 0x4cc4f0): the Steam recommendation page; GameManager m_ratedGame (+0x2cc, not saved)
// and m_hasRatedGame (+0x420, "hasRatedGame") are set
void OptionsLayer::onRate()
{
	Application::getInstance()->openURL("https://store.steampowered.com/recommended/recommendgame/322170");
	GameManager::getInstance()->set<bool>("hasRatedGame", true);
}

// OptionsLayer::onMenuMusic (GD 0x4c8820): flips gv 0122; the menu track stops when it is on, plays when it is off
void OptionsLayer::onMenuMusic()
{
	GameManager::getInstance()->toggleGameVariable("0122");
	GameManager::getInstance()->playMenuMusic();
}

// OptionsLayer::musicSliderChanged (GD 0x4c8930): below 0.03 is silence; the volume is kept for the menu track
void OptionsLayer::musicSliderChanged(SliderThumb* thumb)
{
	float v = thumb->getValue();
	if (v < 0.03f) v = 0.f;
	GameManager::getInstance()->_bgVolume = v;
	GameToolbox::applyMenuMusicVolume();   // (FMODAudioEngine::setBackgroundMusicVolume: the playing menu track follows)
}

void OptionsLayer::sfxSliderChanged(SliderThumb* thumb)
{
	float v = thumb->getValue();
	if (v < 0.03f) v = 0.f;
	GameManager::getInstance()->_sfxVolume = v;
	GameToolbox::applyEffectsVolume();
}
