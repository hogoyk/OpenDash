#include "jukebox/ui/JBSettingsPopup.h"

#include <string>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemToggler.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "widgets/ScrollLayer.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBSettings.h"
#include "jukebox/ui/IndexesPopup.h"
#include "jukebox/ui/JBUI.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

JBSettingsPopup* JBSettingsPopup::create()
{
	auto ret = new JBSettingsPopup();
	if (ret->init())
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool JBSettingsPopup::init()
{
	constexpr float W = 380.f, H = 280.f;
	if (!initPopup(W, H))
		return false;
	setTitle("Jukebox Settings");

	constexpr float listW = W - 20.f, listH = H - 50.f, rowH = 34.f;
	auto list = ScrollLayer::create({listW, listH});
	list->setPosition({10.f, 10.f});
	m_mainLayer->addChild(list);

	auto bg = nineSlice("square02b_001.png");
	bg->setColor(Color32(0, 0, 0));
	bg->setOpacity(75);
	bg->setScale(0.3f);
	bg->setContentSize(Vec2(listW, listH) / 0.3f);
	bg->setPosition({10.f + listW / 2, 10.f + listH / 2});
	m_mainLayer->addChild(bg, -1);

	auto content = list->m_contentLayer;
	auto addRow = [&](const std::string& name, const std::string& description, bool title) {
		auto row = Node::create();
		row->setContentSize({listW, title ? 26.f : rowH});
		auto label = GLabel::create(name, title ? "goldFont.fnt" : "bigFont.fnt");
		label->setAnchorPoint({title ? 0.5f : 0.f, 0.5f});
		label->setLimitLabelWidth(title ? listW - 20.f : listW * 0.55f, title ? 0.6f : 0.45f, 0.1f);
		label->setPosition(title ? Vec2(listW / 2, 13.f) : Vec2(10.f, rowH / 2));
		row->addChild(label);
		if (!description.empty())
		{
			auto menu = GDMenu::create();
			menu->setPosition(Vec2::zero);
			auto info = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
			info->setScale(0.45f);
			auto btn = ui::button(info, [name, description] { ui::alert(name, description, "OK")->show(); });
			btn->setPosition(label->getPosition() +
							 Vec2(title ? label->getContentSize().width * label->getScale() / 2 + 10.f : label->getContentSize().width * label->getScale() + 10.f, 0.f));
			menu->addChild(btn);
			row->addChild(menu);
		}
		content->addChild(row);
		return row;
	};
	auto addToggle = [&](const std::string& name, const std::string& description, const std::string& key, bool value) {
		auto row = addRow(name, description, false);
		auto menu = GDMenu::create();
		menu->setPosition(Vec2::zero);
		auto toggler = MenuItemToggler::create(Sprite::createWithSpriteFrameName("GJ_checkOff_001.png"),
											   Sprite::createWithSpriteFrameName("GJ_checkOn_001.png"),
											   [key](MenuItemToggler* t) { Settings::get().setBool(key, !t->isToggled()); });
		toggler->setScale(0.6f);
		toggler->toggle(value);
		toggler->setPosition({listW - 25.f, rowH / 2});
		menu->addChild(toggler);
		row->addChild(menu);
	};
	auto addInt = [&](const std::string& name, const std::string& description, const std::string& key, int value, int min) {
		auto row = addRow(name, description, false);
		auto input = TextInput::create(70.f, "Num", "bigFont.fnt");
		input->setCommonFilter(CommonFilter::Int);
		input->setString(std::to_string(value));
		input->setScale(0.8f);
		input->setPosition({listW - 40.f, rowH / 2});
		input->setCallback([key, min](const std::string& text) {
			try
			{
				size_t used = 0;
				const int v = std::stoi(text, &used);
				if (used == text.size())
					Settings::get().setInt(key, std::max(v, min));
			}
			catch (...)
			{
			}
		});
		row->addChild(input);
	};
	auto addButton = [&](const std::string& name, const std::string& description, const std::string& caption, std::function<void()> cb) {
		auto row = addRow(name, description, false);
		auto menu = GDMenu::create();
		menu->setPosition(Vec2::zero);
		auto spr = ButtonSprite::create(caption);
		spr->setScale(0.6f);
		auto btn = ui::button(spr, std::move(cb));
		btn->setPosition({listW - 10.f - btn->getContentSize().width / 2, rowH / 2});
		menu->addChild(btn);
		row->addChild(menu);
	};

	auto& s = Settings::get();
	addRow("Downloads", "", true);
	addButton("Indexes",
			  "An index is a JSON file that tells Jukebox where to fetch song data from. The default indexes that are provided fetch data "
			  "from Song File Hub. The system is extensible, so you can add your own indexes!",
			  "View", [] { IndexesPopup::create(Settings::get().indexes(), [](std::vector<index::IndexSource> v) { Settings::get().setIndexes(v); })->show(); });
	addInt("Request timeout (s)", "How many seconds to wait for non-download web requests to finish until cancelling", "request-timeout",
		   s.requestTimeout(), 30);
	addInt("Download timeout (s)", "How many seconds to wait when downloading a song until the download cancels", "download-timeout",
		   s.downloadTimeout(), 30);
	// main.cpp ButtonSettingPressedEventV3 "clear-cache" / "clear-index-cache"
	addButton("Clear cache", "", "Clear index cache", [] {
		createQuickPopup("Clear cache",
						 "Are you sure you want to clear <cr>ALL</c> index caches? Only do this if you are having trouble with index songs.", "No",
						 "Yes", [](AlertLayer*, bool btn2) {
							 if (!btn2)
								 return;
							 IndexManager::get().clearCaches();
							 Notification::create("Caches cleared successfully", NotificationIcon::Success)->show();
						 });
	});
	addRow("Visual", "", true);
	addToggle("Old popup flow", "Enables the old way to open the nong popup, by clicking on the song label", "old-label-display",
			  s.oldLabelDisplay());
	addToggle("Fix 0.0B", "Fixes levels with multiple songs (and sfx) showing 0.0B size.", "fix-empty-size", s.fixEmptySize());
	addRow("Experimental", "Settings that may improve your life, or crash your game. Have fun! :)", true);
	addToggle("Autocomplete metadata (unavailable)",
			  "(TEMPORARILY UNAVAILABLE) Try to autocomplete song info from metadata when adding. Causes a tiny bit of lag after picking a song "
			  "file. Doesn't play nice with UTF-8, at the moment",
			  "autocomplete-metadata", s.autocompleteMetadata());

	setLayout(content, SimpleColumnLayout::create()
						   ->setMainAxisDirection(AxisDirection::TopToBottom)
						   ->setMainAxisAlignment(MainAxisAlignment::Start)
						   ->setMainAxisScaling(AxisScaling::Grow)
						   ->ignoreInvisibleChildren(false)
						   ->setGap(2.f));
	list->scrollToTop();
	return true;
}

}  // namespace jukebox
