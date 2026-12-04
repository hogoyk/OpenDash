#include "jukebox/ui/NongDropdownLayer.h"

#include <fmt/format.h>

#include "CustomSongWidget.h"
#include "GDMenu.h"
#include "axmol/2d/Sprite.h"
#include "jukebox/NongManager.h"
#include "jukebox/ui/JBSettingsPopup.h"
#include "jukebox/ui/JBUI.h"
#include "jukebox/ui/NongAddPopup.h"
#include "jukebox/ui/NongList.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

NongDropdownLayer* NongDropdownLayer::create(std::vector<int> ids, CustomSongWidget* parent, int defaultSongID, std::optional<int> levelID)
{
	auto ret = new NongDropdownLayer();
	if (ret->init(420.f, 280.f, std::move(ids), parent, defaultSongID, levelID, "GJ_square01.png"))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool NongDropdownLayer::init(float width, float height, std::vector<int> ids, CustomSongWidget* parent, int defaultSongID,
							 std::optional<int> levelID, const char* bg)
{
	if (!initPopup(width, height, bg))
		return false;
	m_songIDS = ids;
	m_parentWidget = parent;
	m_defaultSongID = defaultSongID;
	const bool isMultiple = ids.size() > 1;
	if (ids.size() == 1)
		m_currentSongID = ids[0];
	m_levelID = levelID;

	const Vec2 contentSize = m_mainLayer->getContentSize();

	const int manifest = NongManager::get().getCurrentManifestVersion();
	const int count = NongManager::get().getStoredIDCount();
	auto manifestLabel = GLabel::create(fmt::format("Manifest v{}, storing {} unique song IDs.", manifest, count), "chatFont.fnt");
	manifestLabel->setPosition(contentSize.x / 2, 12.f);
	manifestLabel->setLimitLabelWidth(140.f, 0.9f, 0.1f);
	manifestLabel->setColor(Color32(220, 220, 220));
	manifestLabel->setName("manifest-label");
	m_mainLayer->addChild(manifestLabel);

	m_bottomRightMenu = GDMenu::create();
	m_bottomRightMenu->setName("bottom-right-menu");
	auto spr = Sprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
	spr->setScale(0.7f);
	m_addBtn = ui::button(spr, [this] { openAddPopup(); });

	spr = Sprite::createWithSpriteFrameName("gj_discordIcon_001.png");
	m_discordBtn = ui::button(spr, [this] { onDiscord(); });
	m_discordBtn->setName("discord-button");

	spr = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
	m_deleteBtn = ui::button(spr, [this] { deleteAllNongs(); });

	m_addBtn->setVisible(!isMultiple);
	m_deleteBtn->setVisible(!isMultiple);
	m_bottomRightMenu->addChild(m_addBtn);
	m_bottomRightMenu->addChild(m_discordBtn);
	m_bottomRightMenu->addChild(m_deleteBtn);
	auto layout = SimpleColumnLayout::create()
					  ->setMainAxisAlignment(MainAxisAlignment::Start)
					  ->setMainAxisDirection(AxisDirection::BottomToTop)
					  ->setMainAxisScaling(AxisScaling::ScaleDown)
					  ->setCrossAxisScaling(AxisScaling::ScaleDown)
					  ->setGap(5.0f);
	layout->ignoreInvisibleChildren(true);
	m_bottomRightMenu->setContentSize({40.0f, m_mainLayer->getContentSize().height / 2 - 5.0f});
	m_bottomRightMenu->setAnchorPoint({1.0f, 0.0f});
	setLayout(m_bottomRightMenu, layout);
	m_bottomRightMenu->setLocalZOrder(2);
	addChildAtPosition(m_mainLayer, m_bottomRightMenu, Anchor::BottomRight, {-5.0f, 5.0f});

	auto settingsMenu = GDMenu::create();
	settingsMenu->setName("settings-menu");
	auto sprite = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
	sprite->setScale(0.8f);
	auto settingsButton = ui::button(sprite, [this] { onSettings(); });
	settingsButton->setName("settings-button");
	settingsMenu->addChild(settingsButton);
	settingsMenu->setAnchorPoint({1.0f, 1.0f});
	setLayout(settingsMenu,
			  SimpleColumnLayout::create()->setMainAxisAlignment(MainAxisAlignment::Start)->setMainAxisScaling(AxisScaling::Fit)->setCrossAxisScaling(AxisScaling::Fit));
	settingsMenu->setLocalZOrder(1);
	addChildAtPosition(m_mainLayer, settingsMenu, Anchor::TopRight, {-5.0f, -5.0f});

	auto bottomLeftArt = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
	bottomLeftArt->setAnchorPoint({0.0f, 0.0f});
	addChildAtPosition(m_mainLayer, bottomLeftArt, Anchor::BottomLeft);

	auto bottomRightArt = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
	bottomRightArt->setAnchorPoint({1.0f, 0.0f});
	bottomRightArt->setFlippedX(true);
	addChildAtPosition(m_mainLayer, bottomRightArt, Anchor::BottomRight);

	auto topLeftArt = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
	topLeftArt->setAnchorPoint({0.0f, 1.0f});
	topLeftArt->setFlippedY(true);
	addChildAtPosition(m_mainLayer, topLeftArt, Anchor::TopLeft);

	auto topRightArt = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
	topRightArt->setAnchorPoint({1.0f, 1.0f});
	topRightArt->setFlippedY(true);
	topRightArt->setFlippedX(true);
	addChildAtPosition(m_mainLayer, topRightArt, Anchor::TopRight);

	createList();
	auto title = spriteFrame("fleym.nongd/JB_ListLogo.png");
	title->setPosition(contentSize.x / 2, contentSize.y - 10.f);
	title->setScale(0.75f);
	m_mainLayer->addChild(title);

	m_songErrorListener = event::SongError::listen([this](bool notifyUser, const std::string& error) {
		if (notifyUser)
			ui::alert("Error", error, "OK")->show();
	});
	m_songInfoListener = event::GetSongInfo::listen([this](int gdId, const std::string&, const std::string&) {
		if (!m_list || m_currentSongID != gdId)
			return ListenerResult::Propagate;
		ui::alert("Song Refetched", "Successfully refetched default song data", "Ok")->show();
		return ListenerResult::Propagate;
	});
	m_downloadFailedListener = event::SongDownloadFailed::listen([this](int gdId, const std::string&, const std::string& error) {
		if (!m_list || m_currentSongID != gdId)
			return ListenerResult::Propagate;
		ui::alert("Download failed", fmt::format("Song download failed. Reason: {}", error), "Ok")->show();
		return ListenerResult::Propagate;
	});
	return true;
}

// openSettingsPopup(Mod::get()): Jukebox's settings
void NongDropdownLayer::onSettings()
{
	JBSettingsPopup::create()->show();
}

void NongDropdownLayer::onSelectSong(int songID) { m_currentSongID = songID; }

void NongDropdownLayer::openAddPopup()
{
	if (!m_currentSongID.has_value())
		return;
	NongAddPopup::create(m_currentSongID.value())->show();
}

void NongDropdownLayer::createList()
{
	if (!m_list)
	{
		m_list = NongList::create(m_songIDS, {getCellSize().x, 220.f}, m_levelID, [this](std::optional<int> currentSongID) {
			m_currentSongID = currentSongID;
			const bool multiple = !currentSongID.has_value();
			m_addBtn->setVisible(!multiple);
			m_deleteBtn->setVisible(!multiple);
			updateLayout(m_bottomRightMenu);
		});
		addChildAtPosition(m_mainLayer, m_list, Anchor::Center);
		return;
	}
	if (m_currentSongID.has_value())
		m_list->setCurrentSong(m_currentSongID.value());
	m_list->build();
}

void NongDropdownLayer::onDiscord()
{
	createQuickPopup("Discord", "Do you want to <cb>join the Song File Hub discord server</c> to receive updates and submit bug reports?",
					 "No", "Yes", [](AlertLayer*, bool btn2) {
						 if (btn2)
							 openLinkInBrowser("https://discord.gg/maSgd4zpEF");
					 });
}

void NongDropdownLayer::addSong(Nongs&& song, bool popup)
{
	if (!m_currentSongID)
		return;
	if (auto err = NongManager::get().addNongs(std::move(song)); err.isErr())
	{
		ui::alert("Failed", fmt::format("Failed to add song: {}", err.unwrapErr()), "Ok")->show();
		return;
	}
	if (popup)
		ui::alert("Success", "The song was added!", "Ok")->show();
}

void NongDropdownLayer::deleteAllNongs()
{
	if (!m_currentSongID)
		return;
	createQuickPopup("Delete all nongs", "Are you sure you want to <cr>delete all nongs</c> for this song?", "No", "Yes",
					 [this](AlertLayer*, bool btn2) {
						 if (!btn2 || !m_currentSongID)
							 return;
						 const int id = m_currentSongID.value();
						 if (auto err = NongManager::get().deleteAllSongs(id); err.isErr())
						 {
							 ui::alert("Failed", fmt::format("Failed to delete nongs: {}", err.unwrapErr()), "Ok")->show();
							 return;
						 }
						 createList();
						 ui::alert("Success", "All nongs were deleted successfully!", "Ok")->show();
					 });
}

}  // namespace jukebox
