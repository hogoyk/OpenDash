// GD 2.2091's EditorPauseLayer - see EditorPauseLayer.h
#include "EditorPauseLayer.h"

#include <cmath>

#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/ui/Scale9Sprite.h"
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "EditorPausePopups.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "GameSettingsLayer.h"
#include "LevelEditorLayer.h"
#include "LocalLevelExport.h"
#include "MenuItemSpriteExtra.h"
#include "PlatformerControlsPopup.h"
#include "PlayLayer.h"
#include "Slider.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "fmt/format.h"

using namespace ax;

namespace
{
	float sL() { return Director::getInstance()->getVisibleOrigin().x; }
	float sB() { return Director::getInstance()->getVisibleOrigin().y; }
	float sT() { return sB() + Director::getInstance()->getVisibleSize().height; }
	float sR() { return sL() + Director::getInstance()->getVisibleSize().width; }

	// GJGameLevel::lengthKeyToString
	const char* lengthName(int key)
	{
		static const char* const kNames[6] = {"Tiny", "Short", "Medium", "Long", "XL", "Plat."};
		return key >= 0 && key <= 5 ? kNames[key] : "Tiny";
	}
}

EditorPauseLayer* EditorPauseLayer::create(LevelEditorLayer* layer)
{
	auto* r = new EditorPauseLayer();
	if (r->init(layer))
	{
		r->autorelease();
		return r;
	}
	delete r;
	return nullptr;
}

EditorPauseLayer::~EditorPauseLayer()
{
	auto* gm = GameManager::getInstance();
	if (gm->_volumeDelegate == this) gm->_volumeDelegate = nullptr;
}

// init 0x180e80 + customSetup 0x181550
bool EditorPauseLayer::init(LevelEditorLayer* layer)
{
	if (!PopupLayer::init()) return false;
	_editorLayer = layer;
	setOpacity(0xaf);
	const Size win = Director::getInstance()->getVisibleSize();
	GJGameLevel* level = layer->getLevel();
	const int levelType = level->_levelType;   // +0x4c4 k21

	// the labels (goldFont, scale 0.5, anchor (0, 1)): (screenLeft + 10, screenTop - 5) and 20 under it
	const bool high = level->coderBool("k69"), unlimited = level->coderBool("k93");
	const int tier = (high ? 1 : 0) + (unlimited ? 1 : 0);
	const int objects = layer->objectCount();
	std::string text;
	if (tier < 2)
	{
		text = fmt::format("Objects: {}/{}", objects, tier != 0 ? 80000 : 40000);
		if (tier != 0) text += " (high)";
	}
	else
		text = fmt::format("Objects: {} (Unlimited)", objects);
	const int songs = std::max(layer->songIDCount(), 1);
	const int sfx = layer->sfxIDCount();
	if (sfx > 0) text += fmt::format(", Songs: {}, SFX: {}", songs, sfx);
	if (levelType != 2) text += " (Read-Only)";
	auto objectsLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
	objectsLabel->setAnchorPoint(Vec2(0.f, 1.f));
	addChild(objectsLabel);
	objectsLabel->setPosition(Vec2(sL() + 10.f + 0.f, sT() - 5.f));
	objectsLabel->setScale(0.5f);

	int lengthKey = 0;
	const float time = layer->levelTime(&lengthKey);
	const int minutes = (int)std::floor(time / 60.f);
	const int seconds = (int)(time - (float)(minutes * 60));
	const bool platformer = layer->isPlatformerLevel();
	std::string length;
	if (platformer) length = "Length: Platformer";
	else if (minutes < 1) length = fmt::format("Length: {} seconds ({})", seconds, lengthName(lengthKey));
	else length = fmt::format("Length: {}min {}s ({})", minutes, seconds, lengthName(lengthKey));
	auto lengthLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), length);
	lengthLabel->setAnchorPoint(Vec2(0.f, 1.f));
	addChild(lengthLabel);
	lengthLabel->setPosition(objectsLabel->getPosition() + Vec2(0.f, -20.f));
	lengthLabel->setScale(0.5f);

	// customSetup: the five buttons, ButtonSprite(text, 180, 0, 0.8, absolute, goldFont, GJ_button_01, 28), aligned with padding 14 at the menu's default position
	auto menu = GDMenu::create();
	addChild(menu);
	auto add = [&](const char* label, std::function<void(Node*)> cb, ButtonSprite** spriteOut = nullptr) {
		auto bs = ButtonSprite::create(label, 180, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_01.png"), 28.f);
		auto item = MenuItemSpriteExtra::create(bs, std::move(cb));
		menu->addChild(item);
		if (spriteOut) *spriteOut = bs;
		return item;
	};
	ButtonSprite* savePlaySprite = nullptr;
	ButtonSprite* saveExitSprite = nullptr;
	ButtonSprite* saveSprite = nullptr;
	add("Resume", [this](Node*) { onResume(); });
	auto savePlay = add("Save and Play", [this](Node*) { onSaveAndPlay(); }, &savePlaySprite);
	auto saveExit = add("Save and Exit", [this](Node*) { onSaveAndExit(); }, &saveExitSprite);
	auto save = add("Save", [this](Node*) { onSave(); }, &saveSprite);
	add("Exit", [this](Node*) { onExitNoSave(); });
	menu->alignItemsVerticallyWithPadding(14.f);
	menu->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	if (levelType != 2)
	{
		// the sprite and the label (75, 75, 75), the item disabled
		for (auto [item, sprite] : {std::pair{savePlay, savePlaySprite}, {saveExit, saveExitSprite}, {save, saveSprite}})
		{
			sprite->setColor(Color32(75, 75, 75, 255));
			item->setEnabled(false);
		}
	}

	// the right column: a second menu at (w/2, screenBottom + 28), the items in its space from (screenRight - 50, screenTop - 20)
	// down 32 each: GJ_button_05 scale9 82 x 26, the text (bigFont, limit 50 at 0.45) and the icon side by side
	auto side = GDMenu::create();
	addChild(side);
	side->setPosition(Vec2(win.width * 0.5f, sB() + 28.f));
	struct Entry
	{
		const char* text;
		const char* icon;
		Vec2 offset;
		float scale;
		std::function<void(Node*)> cb;
		bool isExport;
		bool platformerOnly;
	};
	EditorUI* ui = layer->_editorUI;
	const Entry entries[8] = {
		{"Settings", "GJ_sSettingsIcon_001.png", Vec2(-0.75f, 1.f), 1.f, [](Node*) { GameSettingsLayer::create(3)->show(); }, false, false},
		{"Export", "GJ_sExportIcon_001.png", Vec2(-1.f, 1.f), 1.f, [this](Node*) { onExport(); }, true, false},
		{"Editor SFX", "GJ_sSFXIcon_001.png", Vec2(-0.5f, 0.5f), 0.95f, [ui](Node*) { showEditorSounds(ui); }, false, false},
		{"Auto-Save", "GJ_sSaveIcon_001.png", Vec2(-1.f, 0.5f), 0.95f, [](Node*) { showAutoSaveSettings(); }, false, false},
		{"Death Stats", "GJ_sMarkerIcon_001.png", Vec2(-0.5f, 0.5f), 0.95f, [this](Node*) { showDeathStats(_editorLayer); }, false, false},
		{"Get Audio", "GJ_sAudioDLIcon_001.png", Vec2(-0.5f, 0.5f), 0.95f, [this](Node*) { showAudioAssets(_editorLayer); }, false, false},
		{"Help", "GJ_sHelpIcon_001.png", Vec2(-0.5f, 0.5f), 1.f, [this](Node*) { onHelp(); }, false, false},
		{"Controls", "controllerBtn_DPad_None_001.png", Vec2(-0.5f, 0.5f), 0.55f,
		 [level](Node*) { PlatformerControlsPopup::create(level, true)->show(); }, false, true},
	};
	const Vec2 column(sR() - 50.f - 0.f, sT() - 20.f);
	for (int i = 0; i < 8; i++)
	{
		const Entry& e = entries[i];
		if (e.platformerOnly && !platformer) continue;
		auto button = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_button_05.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
		button->setContentSize({82.f, 26.f});
		const Size size = button->getContentSize();
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), e.text);
		button->addChild(label, 1);
		// limitLabelWidth(50, 0.45, 0)
		{
			const float w = label->getContentSize().width;
			label->setScale(w > 0.f ? std::min(50.f / w, 0.45f) : 0.45f);
		}
		auto icon = Sprite::createWithSpriteFrameName(e.icon);
		button->addChild(icon, 1);
		icon->setScale(e.scale);
		const float halfIcon = icon->getContentSize().width * e.scale * 0.5f;
		const float labelWidth = label->getContentSize().width * label->getScale() + 5.f;
		const float half = (halfIcon + labelWidth + 8.f) * 0.5f;
		label->setPosition(Vec2((size.width * 0.5f - half) + labelWidth * 0.5f - 1.f, size.height * 0.5f + 1.f));
		icon->setPosition(Vec2(((size.width * 0.5f + half) - halfIcon) + e.offset.x, size.height * 0.5f + e.offset.y));
		auto item = MenuItemSpriteExtra::create(button, e.cb);
		side->addChild(item);
		item->setPosition(side->convertToNodeSpace(column - Vec2(0.f, (float)i * 32.f)));
		if (levelType != 2 && e.isExport)
		{
			button->setColor(Color32(75, 75, 75, 255));
			label->setColor(Color32(75, 75, 75, 255));
			icon->setColor(Color32(75, 75, 75, 255));
			item->setEnabled(false);
		}
	}

	// the three sliders: x = w/2 + i * 160, label (bigFont 0.4) at screenBottom + 42, Slider scale 0.55 with its bar at + 22
	auto* gm = GameManager::getInstance();
	const float sliderY = sB() + 22.f;
	struct SliderRow
	{
		const char* text;
		float value;
		std::function<void(SliderThumb*)> cb;
		Slider** out;
	};
	const SliderRow rows[3] = {
		{"Music", gm->_bgVolume,
		 [](SliderThumb* t) {
			 float v = t->getValue();
			 if (v < 0.03f) v = 0.f;
			 GameManager::getInstance()->_bgVolume = v;
			 GameToolbox::applyMenuMusicVolume();
		 },
		 &_musicSlider},
		{"SFX", gm->_sfxVolume,
		 [](SliderThumb* t) {
			 float v = t->getValue();
			 if (v < 0.03f) v = 0.f;
			 GameManager::getInstance()->_sfxVolume = v;
			 GameToolbox::applyEffectsVolume();
		 },
		 &_sfxSlider},
		{"Editor SFX", gm->_editorSfxVolume,
		 [](SliderThumb* t) {
			 float v = t->getValue();
			 if (v < 0.03f) v = 0.f;
			 GameManager::getInstance()->_editorSfxVolume = std::clamp(v, 0.f, 1.f);
		 },
		 &_editorSfxSlider},
	};
	for (int i = 0; i < 3; i++)
	{
		const float x = (float)(i - 1) * 160.f + win.width * 0.5f;
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), rows[i].text);
		label->setScale(0.4f);
		label->setAnchorPoint(Vec2(0.5f, 0.5f));
		label->setPosition(Vec2(x, sliderY + 20.f));
		addChild(label, 1);
		auto slider = Slider::create(rows[i].cb, 0.55f);
		slider->setBarVisibility(true);
		slider->setPosition(Vec2(x, sliderY));
		slider->setValue(rows[i].value);
		addChild(slider, 1);
		*rows[i].out = slider;
	}
	gm->_volumeDelegate = this;

	auto timeNode = createEditorTimeNode(layer);
	addChild(timeNode, 1);
	timeNode->setPosition(Vec2(sL() + 40.f + 0.f, win.height * 0.5f + 14.f));
	return true;
}

void EditorPauseLayer::show(Transitions t) { PopupLayer::show(t); }

// volumeChanged: the sliders follow a volume changed elsewhere
void EditorPauseLayer::volumeChanged()
{
	auto* gm = GameManager::getInstance();
	if (_musicSlider) _musicSlider->setValue(gm->_bgVolume);
	if (_sfxSlider) _sfxSlider->setValue(gm->_sfxVolume);
}

// 0x1824e0: LevelEditorLayer::updateOptions, the UI's pause flag (+0x67c) off, the layer removed, the bars reloaded when Settings
// asked for it (+0x67f)
void EditorPauseLayer::onResume()
{
	if (_saved) return;
	_editorLayer->updateOptions();
	EditorUI* ui = _editorLayer->_editorUI;
	if (ui) ui->_paused = false;
	close();
	if (ui && ui->_reloadBars) ui->reloadBars();
}

// "Save and Play": the level saved, then played (PlayLayer, sceneEnum 3: leaving it returns to the editor's level page)
void EditorPauseLayer::onSaveAndPlay()
{
	if (!_editorLayer || _saved) return;
	_saved = true;
	_editorLayer->saveLevel();
	GJGameLevel* level = _editorLayer->getLevel();
	AudioEngine::stopAll();
	// the editor's update sets PlayLayer::Instance every frame: stop it, or during the 0.5 s fade it would steal the new
	// PlayLayer's Instance and leave it dangling once the editor is freed
	_editorLayer->unscheduleUpdate();
	GameManager::getInstance()->_sceneEnum = 3;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, PlayLayer::scene(level)));
}

void EditorPauseLayer::onSaveAndExit()
{
	if (!_editorLayer || _saved) return;
	_saved = true;
	_editorLayer->saveLevel();
	onExitEditor();
}

void EditorPauseLayer::onSave()
{
	if (_saved) return;
	auto alert = AlertLayer::create("Save", "<cy>Save</c> the level?", "NO", "YES", 300.f, nullptr,
									[this](Node*) { if (_editorLayer) _editorLayer->saveLevel(); });
	if (alert) alert->show();
}

void EditorPauseLayer::onExitNoSave()
{
	if (_saved) return;
	GJGameLevel* level = _editorLayer ? _editorLayer->getLevel() : nullptr;
	if (!level || level->_levelType != 2)
	{
		onExitEditor();
		return;
	}
	auto alert = AlertLayer::create("Exit", "<cy>Exit</c> without saving? All unsaved changes will be <cr>lost</c>!", "NO", "YES",
									300.f, nullptr, [this](Node*) { onExitEditor(); });
	if (alert) alert->show();
}

// EditorPauseLayer::onExitEditor (0x182b90): unload the effects, GameManager::returnToLastScene(level)
void EditorPauseLayer::onExitEditor()
{
	AudioEngine::stopAll();
	GJGameLevel* level = _editorLayer ? _editorLayer->getLevel() : nullptr;
	GameManager::getInstance()->returnToLastScene(level);
}

// 0x182f10: the alert, tag 4: FLAlert_Clicked (0x182df0) opens the guide in the browser
void EditorPauseLayer::onHelp()
{
	if (_saved) return;
	auto alert = AlertLayer::create("Editor Guide", "Open the <cy>Editor Guide</c> in your browser?", "NO", "YES", 300.f, nullptr,
									[](Node*) { Application::getInstance()->openURL("https://www.boomlings.com/GDEditor"); });
	if (alert) alert->show();
}

// 0x182930: the level saved first, LocalLevelManager's export (0x46e780) of this level, then the result alert
void EditorPauseLayer::onExport()
{
	if (_saved) return;
	_editorLayer->saveLevel();
	retain();
	exportLevels({_editorLayer->getLevel()}, [this](int result) {
		if (result >= 1) AlertLayer::create("Exported", "Level exported!", "OK", 300.f, nullptr)->show();
		else if (result == 0) AlertLayer::create("Error", "Failed to export level.", "OK", 300.f, nullptr)->show();
		release();
	});
}
