#include "DeathMarkerSettingsPopup.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "DeathMarkerLayer.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlayLayer.h"
#include "Slider.h"
#include "TextAlertPopup.h"
#include "GameToolbox/getTextureString.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fmt/format.h>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
Label* bmLabel(const char* text, const char* font)
{
	return Label::createWithBMFont(GameToolbox::getTextureString(font), text);
}

// GameManager::sharedState()->m_playLayer (+0x220): the running level, never the editor
PlayLayer* gmPlayLayer()
{
	return GameManager::getInstance()->m_playLayer;
}
}

DeathMarkerSettingsPopup* DeathMarkerSettingsPopup::create(GJGameLevel* level)
{
	auto ret = new DeathMarkerSettingsPopup();
	if (ret->init(level))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

// DeathMarkerSettingsPopup::init (0xca60e8): SetupTriggerPopup::init(360, 300, GJ_square01)
bool DeathMarkerSettingsPopup::init(GJGameLevel* level)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);   // FLAlertLayer::init(150)
	_level = level;
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f;
	const float top = 150.f + win.height * 0.5f;

	// SetupTriggerPopup::init (0xb1a87c): the GJ_square0<n> panel (80x80 insets, tag 1) at the centre, z -2; the button menu
	// (z 10) at (w/2, h/2 - height/2 + 24), its items placed at screen positions through convertToNodeSpace
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize(Size(360.f, 300.f));
	_mainLayer->addChild(bg, -2);
	bg->setPosition(cx, win.height * 0.5f);
	bg->setTag(1);
	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	menu->setPosition(cx, (win.height * 0.5f - 150.f) + 24.f);
	auto place = [menu](Node* item, float x, float y) { item->setPosition(menu->convertToNodeSpace(Vec2(x, y))); };

	// SetupTriggerPopup::addTitle (0xb1b6c4): bigFont 0.5 at (w/2, top - 14)
	auto title = bmLabel("Death Markers", "bigFont.fnt");
	title->setScale(0.5f);
	title->setPosition(cx, top - 14.f);
	_mainLayer->addChild(title);

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { this->close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	place(closeBtn, (cx - 180.f) + 8.f, top - 12.f);

	std::string help = "<cg>Local Markers:</c> Your deaths.\n<cl>Label counts your deaths near that spot.</c>\n \n<cr>Global Markers:</c> "
					   "Online players.\n";
	PlayLayer* pl = gmPlayLayer();
	if (!pl || pl->_dtGlobalMore)
		help += "<cl>Of the players that reached the spot:</c>\n<cr>Skull%</c> died here.\n<cr>Wall%</c> never got past it.";
	else
		help += "<cl>No Progress triggers in this level, less info:</c>\n<cr>Skull%</c> of all players died here.\n<cr>Wall%</c> of "
				"the players that died here never beat the level.";
	auto info = InfoAlertButton::create("Death Markers", help, 0.9f);
	menu->addChild(info);
	place(info, (cx + 180.f) - 16.f, top - 16.f);

	const float leftX = cx - 84.f, rightX = cx + 92.f, labelY = top - 44.f, sliderY = top - 70.f;
	auto freqTitle = bmLabel("Frequency:", "goldFont.fnt");
	freqTitle->setScale(0.45f);
	freqTitle->setAnchorPoint(Vec2(1.f, 0.5f));
	freqTitle->setPosition(leftX + 8.f, labelY);
	_mainLayer->addChild(freqTitle, 1);
	auto freqInfo = InfoAlertButton::create(
		"Frequency",
		"How often markers show when you die.\nLower settings only show them for <cy>new bests</c>, <cy>repeated deaths</c> at one spot, "
		"or spots <cy>deadly to everyone</c>.\n<cl>Always</c> shows them on every death.",
		0.5f);
	menu->addChild(freqInfo);
	place(freqInfo, leftX - 62.f, labelY);
	_frequencyLabel = bmLabel("Normal", "bigFont.fnt");
	_frequencyLabel->setScale(0.4f);
	_frequencyLabel->setAnchorPoint(Vec2(0.f, 0.5f));
	_frequencyLabel->setPosition(leftX + 12.f, labelY);
	_mainLayer->addChild(_frequencyLabel, 1);
	_frequencySlider = Slider::create([this](SliderThumb*) { onFrequencySlider(); }, 0.65f);
	_frequencySlider->setBarVisibility(true);
	_frequencySlider->setSnapStep(0.2f);
	_mainLayer->addChild(_frequencySlider, 1);
	_frequencySlider->setPosition(leftX, sliderY);
	{
		int v = GameManager::getInstance()->getIntGameVariable("0205");
		float pos;
		if (v < 1)
		{
			v = 2;
			pos = 0.4f;
		}
		else if (v < 6)
		{
			v = v - 1;
			pos = (float)v / 5.f;
		}
		else
		{
			v = 5;
			pos = 1.f;
		}
		_frequencySlider->setValue(pos);
		updateFrequencyLabel(v);
	}

	auto durTitle = bmLabel("Duration:", "goldFont.fnt");
	durTitle->setScale(0.45f);
	durTitle->setAnchorPoint(Vec2(1.f, 0.5f));
	durTitle->setPosition(rightX + 13.f, labelY);
	_mainLayer->addChild(durTitle, 1);
	auto durInfo = InfoAlertButton::create(
		"Display Duration",
		"<cg>Increase</c> or <cr>decrease</c> the death marker <cy>display time</c>.\n<cl>Animations are not affected.</c>", 0.5f);
	menu->addChild(durInfo);
	place(durInfo, rightX - 57.f, labelY);
	_timescaleLabel = bmLabel("1.0x", "bigFont.fnt");
	_timescaleLabel->setScale(0.4f);
	_timescaleLabel->setAnchorPoint(Vec2(0.f, 0.5f));
	_timescaleLabel->setPosition(rightX + 17.f, labelY);
	_mainLayer->addChild(_timescaleLabel, 1);
	_timescaleSlider = Slider::create([this](SliderThumb*) { onTimescaleSlider(); }, 0.65f);
	_timescaleSlider->setBarVisibility(true);
	_timescaleSlider->setSnapStep(0.0666667f);
	_mainLayer->addChild(_timescaleSlider, 1);
	_timescaleSlider->setPosition(rightX, sliderY);
	{
		int v = GameManager::getInstance()->getIntGameVariable("0211");
		float pos;
		if (v < 1)
		{
			v = 100;
			pos = 0.333333f;
		}
		else
		{
			v = std::clamp(v, 50, 200);
			pos = (float)(v - 50) / 150.f;
		}
		_timescaleSlider->setValue(pos);
		updateTimescaleLabel(v);
	}

	// the nine toggles (two columns at w/2 - 130 / w/2 + 26), each a GJ_check toggler (0.62), its bigFont name (0.33) and an
	// info button
	struct Toggle
	{
		const char* name;
		const char* gv;
		const char* desc;
		float x, y;
		std::function<void()> onToggle;
	};
	const float lx = cx - 130.f, rx = cx + 26.f;
	auto live = [](auto&& f) {
		return [f]() {
			f();
			if (PlayLayer* p = gmPlayLayer()) p->dtLiveMarkersChanged();
		};
	};
	const Toggle toggles[9] = {
		{"Local Markers", "0200", "Shows your own deaths as markers in the level.", lx, top - 102.f,
		 live([] { GameManager::getInstance()->toggleGameVariable("0200"); })},
		{"Global Markers", "0202", "Shows where all players die. Downloaded automatically for online levels.", rx, top - 102.f,
		 live([] { GameManager::getInstance()->toggleGameVariable("0202"); })},
		{"Switch Color", "0204", "Tints your local markers with your primary color instead of your secondary color.", lx, top - 134.f,
		 [] { GameManager::getInstance()->toggleGameVariable("0204"); }},
		{"Disable Anim", "0201", "Markers appear instantly when you die, without the pop-in animation.", rx, top - 134.f,
		 [] { GameManager::getInstance()->toggleGameVariable("0201"); }},
		{"Disable Sound", "0206", "Mutes the marker pop-in sound.", lx, top - 166.f,
		 [] { GameManager::getInstance()->toggleGameVariable("0206"); }},
		{"Disable Markers", "0207", "Hides all death markers.", rx, top - 166.f,
		 [] {
			 // onToggleDisabled (0xca58d8): turning them off removes the shown layers first
			 const bool off = GameManager::getInstance()->toggleGameVariable("0207");
			 PlayLayer* p = gmPlayLayer();
			 if (!p) return;
			 if (off) p->dtRemoveMarkerLayers();
			 p->dtLiveMarkersChanged();
		 }},
		{"Hide Labels", "0208", "Hides the count and rate labels.", lx, top - 198.f,
		 [] {
			 const bool hidden = GameManager::getInstance()->toggleGameVariable("0208");
			 if (PlayLayer* p = gmPlayLayer())
			 {
				 if (p->_localMarkers) p->_localMarkers->setLabelsVisible(!hidden);
				 if (p->_globalMarkers) p->_globalMarkers->setLabelsVisible(!hidden);
			 }
		 }},
		{"Limited Labels", "0210", "Only shows the global label where you died. Ignored in the editor.", rx, top - 198.f,
		 [] { GameManager::getInstance()->toggleGameVariable("0210"); }},
		{"Live Practice Markers", "0216",
		 "<cr>Death markers</c> stay visible in <cl>Practice mode</c>,\nfrom a <cy>Start pos</c>, or in your <cg>local created</c> "
		 "levels.\nNormal runs use the <cp>Frequency</c> setting.",
		 lx, top - 230.f, live([] { GameManager::getInstance()->toggleGameVariable("0216"); })},
	};
	for (const Toggle& t : toggles)
	{
		auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
		auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
		auto fn = t.onToggle;
		auto toggler = MenuItemToggler::create(off, on, [fn](MenuItemToggler*) { fn(); });
		toggler->setScale(0.62f);
		toggler->toggle(GameManager::getInstance()->getGameVariable(t.gv));
		menu->addChild(toggler);
		place(toggler, t.x, t.y);
		auto label = bmLabel(t.name, "bigFont.fnt");
		label->setAnchorPoint(Vec2(0.f, 0.5f));
		label->setScale(0.33f);
		label->setPosition(t.x + 20.f, t.y);
		_mainLayer->addChild(label, 1);
		auto tInfo = InfoAlertButton::create(t.name, t.desc, 0.5f);
		menu->addChild(tInfo);
		place(tInfo, t.x - 16.f, t.y + 13.f);
	}

	auto clearSpr = ButtonSprite::create("Clear Markers", 110, 0, 0.6f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
	clearSpr->setScale(0.85f);
	auto clear = MenuItemSpriteExtra::create(clearSpr, [this](Node*) { onClearMarkers(); });
	clear->setSizeMult(1.1f);
	menu->addChild(clear);
	place(clear, cx, top - 266.f);
	return true;
}

// updateFrequencyLabel (0xca5c88): Never / Rare / Normal / Common / Often / Always
void DeathMarkerSettingsPopup::updateFrequencyLabel(int idx)
{
	static const char* kNames[6] = {"Never", "Rare", "Normal", "Common", "Often", "Always"};
	idx = std::clamp(idx, 0, 5);
	if (_frequencyLabel) _frequencyLabel->setString(kNames[idx]);
}

// onFrequencySlider (0xca5ccc): gv 0205 = the step + 1 (0..5 -> 1..6)
void DeathMarkerSettingsPopup::onFrequencySlider()
{
	if (!_frequencySlider) return;
	int stored, idx;
	const int step = (int)std::lround(_frequencySlider->getValue() * 5.f);   // fcvtas: nearest, ties away from 0
	if (step < 5 && step < 1)
	{
		stored = 1;
		idx = 0;
	}
	else if (step < 5)
	{
		idx = step;
		stored = step + 1;
	}
	else
	{
		stored = 6;
		idx = 5;
	}
	GameManager::getInstance()->setIntGameVariable("0205", stored);
	updateFrequencyLabel(idx);
}

// updateTimescaleLabel (0xca5da4): "%.1fx" of value / 100
void DeathMarkerSettingsPopup::updateTimescaleLabel(int value)
{
	if (_timescaleLabel) _timescaleLabel->setString(fmt::format("{:.1f}x", (double)((float)value / 100.f)));
}

// onTimescaleSlider (0xca5dfc): gv 0211 = 50 + 10 per step (15 steps: 50..200)
void DeathMarkerSettingsPopup::onTimescaleSlider()
{
	if (!_timescaleSlider) return;
	const int step = (int)std::lround(_timescaleSlider->getValue() * 15.f);   // fcvtas
	int v;
	if (step < 15 && step < 1) v = 50;
	else if (step < 15) v = step * 10 + 50;
	else v = 200;
	GameManager::getInstance()->setIntGameVariable("0211", v);
	updateTimescaleLabel(v);
}

// onClearMarkers (0xca5b78): FLAlertLayer(320) "Clear Markers" / Cancel / Clear, the Clear button on GJ_button_06. The alert
// closes after either button (FLAlertLayer::onBtn2 runs FLAlert_Clicked, then removes itself).
void DeathMarkerSettingsPopup::onClearMarkers()
{
	auto alert = AlertLayer::create(
		"Clear Markers",
		"Clear your saved <cb>death markers</c> for this level? Death stats are not affected. This cannot be undone.", "Cancel",
		"Clear", 320.f, nullptr, nullptr);
	if (!alert) return;
	alert->setBtn2Callback([this, alert](Node*) {
		clearMarkers();
		alert->close();
	});
	if (alert->button2())
		if (auto* bs = dynamic_cast<ButtonSprite*>(alert->button2()->getNormalImage())) bs->updateBGImage(GameToolbox::getTextureString("GJ_button_06.png"));
	alert->show();
}

// FLAlert_Clicked (0xca5eec): every copy of the level loses its marker cells; a running PlayLayer drops its cells and the
// local layer (live markers rebuild); "Death markers cleared"
void DeathMarkerSettingsPopup::clearMarkers()
{
	if (_level) GameLevelManager::getInstance()->clearDeathDataInstances(_level, true);
	if (PlayLayer* p = gmPlayLayer())
	{
		p->_dtCells.clear();
		p->_dtCellsDirty = false;
		if (p->_localMarkers)
		{
			p->_localMarkers->removeFromParent();
			p->_localMarkers = nullptr;
		}
		p->dtLiveMarkersChanged();
	}
	if (auto* scene = Director::getInstance()->getRunningScene())
		scene->addChild(TextAlertPopup::create("Death markers cleared", 0.5f, 0.6f, 150), 1000);
}

#include "SmokeRegistry.h"
#include "axmol/base/Scheduler.h"

// ui:dmarkers_pause[:<level id>]: a main level that pauses after 3 s (the pause menu's marker button opens this popup)
OD_SMOKE_UI(dmarkers_pause)
{
	static int tag = 0;
	auto* level = GJGameLevel::createWithMinimumData("Smoke Level", "RobTop", arg.empty() ? 1 : std::atoi(arg.c_str()));
	Director::getInstance()->replaceScene(PlayLayer::scene(level));
	Director::getInstance()->getScheduler()->schedule(
		[](float) {
			if (PlayLayer* p = PlayLayer::getInstance()) p->pauseGame(false);
		},
		&tag, 0.f, 0, 3.f, false, "od_smoke_dmarkers_pause");
}
