#include "jukebox/ui/NongAddPopup.h"

#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <regex>
#include <system_error>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBEvents.h"
#include "jukebox/JBFilePicker.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"
#include "jukebox/ui/IndexChoosePopup.h"
#include "jukebox/ui/JBUI.h"

USING_NS_AX;
using namespace widgets;
namespace fs = std::filesystem;

namespace jukebox
{

static void setInputProps(TextInput* i)
{
	i->getInputNode()->setLabelPlaceholderColor(Color32(108, 153, 216));
	i->getInputNode()->setMaxLabelScale(0.7f);
	i->getInputNode()->setLabelPlaceholderScale(0.7f);
}

static ButtonSprite* textButton(std::string_view caption, std::string_view font, std::string_view texture)
{
	// ButtonSprite::create(caption, font, texture) = create(caption, 0, 0, 1, false, font, texture, 0)
	return ButtonSprite::create(caption, 0, 0, 1.f, false, GameToolbox::getTextureString(std::string(font)),
								GameToolbox::getTextureString(std::string(texture)), 0.f);
}

NongAddPopup* NongAddPopup::create(int songID, std::optional<Song*> replacedNong)
{
	auto ret = new NongAddPopup();
	if (ret->init(songID, replacedNong))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool NongAddPopup::init(int songID, std::optional<Song*> replacedNong)
{
	const Vec2 size = getPopupSize();
	if (!initPopup(size.x, size.y))
		return false;
	setTitle("Add Song");
	m_songID = songID;
	m_replacedNong = replacedNong;

	if (replacedNong.has_value() && replacedNong.value()->type() == NongType::YOUTUBE)
	{
		addChildAtPosition(m_mainLayer, GLabel::create("Sorry, YouTube songs are not available at the moment.", "bigFont.fnt"), Anchor::Center);
		return true;
	}

	const Vec2 usefulSize = {size.x, size.y - 50.0f};
	const float inputWidth = size.x;

	m_container = Node::create();
	m_container->setContentSize(usefulSize);
	m_container->setAnchorPoint({0.5f, 0.5f});
	m_container->setName("container");

	// <SWITCHER>
	m_switchMenu = GDMenu::create();
	m_switchMenu->setName("switch-menu");
	m_switchMenu->setIgnoreAnchorPointForPosition(false);
	m_switchMenu->setContentSize({inputWidth, 30.0f});

	m_switchLocalSpr = textButton("Local", "bigFont.fnt", "GJ_button_01.png");
	m_switchLocalButton = OnlineUI::item(m_switchLocalSpr, [this](Node*) { onSwitchToLocal(); });
	m_switchLocalButton->setName("switch-local-button");

	m_switchHostedSpr = textButton("Hosted", "bigFont.fnt", "GJ_button_04.png");
	m_switchHostedButton = OnlineUI::item(m_switchHostedSpr, [this](Node*) { onSwitchToHosted(); });
	m_switchLocalButton->setName("switch-hosted-button");

	m_switchYTSpr = textButton("YouTube", "bigFont.fnt", "GJ_button_04.png");
	m_switchYTButton = OnlineUI::item(m_switchYTSpr, [this](Node*) { onSwitchToYT(); });
	m_switchYTButton->setName("switch-yt-button");

	m_switchMenu->addChild(m_switchLocalButton);
	m_switchMenu->addChild(m_switchHostedButton);
	m_switchMenu->addChild(m_switchYTButton);
	setLayout(m_switchMenu, SimpleRowLayout::create()
								->setMainAxisAlignment(MainAxisAlignment::Center)
								->setMainAxisScaling(AxisScaling::ScaleDown)
								->setCrossAxisScaling(AxisScaling::ScaleDown)
								->setGap(5.0f));
	m_container->addChild(m_switchMenu);
	// </SWITCHER>

	// <MAIN_METADATA>
	m_songNameInput = TextInput::create(inputWidth, "Song name*", "bigFont.fnt");
	m_songNameInput->setName("song-name-input");
	m_songNameInput->setCommonFilter(CommonFilter::Any);
	setInputProps(m_songNameInput);

	m_artistNameInput = TextInput::create(inputWidth, "Artist name*", "bigFont.fnt");
	m_artistNameInput->setName("artist-name-input");
	m_artistNameInput->setCommonFilter(CommonFilter::Any);
	setInputProps(m_artistNameInput);

	m_levelNameInput = TextInput::create(inputWidth, "Level name", "bigFont.fnt");
	m_levelNameInput->setName("artist-name-input");
	m_levelNameInput->setCommonFilter(CommonFilter::Any);
	setInputProps(m_levelNameInput);

	m_startOffsetInput = TextInput::create(inputWidth, "Start offset (ms)", "bigFont.fnt");
	m_startOffsetInput->setName("start-offset-input");
	m_startOffsetInput->setCommonFilter(CommonFilter::Int);
	setInputProps(m_startOffsetInput);

	m_container->addChild(m_songNameInput);
	m_container->addChild(m_artistNameInput);
	m_container->addChild(m_levelNameInput);
	m_container->addChild(m_startOffsetInput);
	// </MAIN_METADATA>

	// <SPECIAL>
	m_specialInfoNode = Node::create();
	m_specialInfoNode->setAnchorPoint({0.5f, 0.5f});
	m_specialInfoNode->setContentSize({usefulSize.x, 40.0f});
	m_specialInfoNode->setName("special-info-node");

	const char* placeholder = "Select a file";
	switch (m_songType)
	{
	case SongType::HOSTED: placeholder = "Enter a song URL"; break;
	case SongType::LOCAL: placeholder = "Select a file"; break;
	case SongType::YOUTUBE: placeholder = "YouTube URL"; break;
	}
	m_specialInput = TextInput::create(inputWidth, placeholder, "bigFont.fnt");
	m_specialInput->setName("special-input");
	m_specialInput->setCommonFilter(CommonFilter::Any);
	setInputProps(m_specialInput);

	m_localSongMenu = GDMenu::create();
	m_localSongMenu->setIgnoreAnchorPointForPosition(true);
	m_localSongMenu->setAnchorPoint({0.5f, 0.5f});
	m_localSongMenu->setName("local-song-menu");
	auto spr = Sprite::createWithSpriteFrameName("accountBtn_myLevels_001.png");
	spr->setScale(0.7f);
	m_localSongButton = ui::button(spr, [this] { openFile(); });
	m_localSongMenu->addChild(m_localSongButton);
	spr = Sprite::createWithSpriteFrameName("GJ_pasteBtn2_001.png");
	m_localSongPasteButton = ui::button(spr, [this] { onPaste(); });
	m_localSongMenu->addChild(m_localSongPasteButton);
	setLayout(m_localSongMenu, SimpleRowLayout::create()->setGap(5.0f)->setMainAxisScaling(AxisScaling::Fit)->setCrossAxisScaling(AxisScaling::Fit));

	m_specialInfoNode->addChild(m_specialInput);
	m_specialInfoNode->addChild(m_localSongMenu);
	auto specialInfoLayout = SimpleRowLayout::create()->setGap(5.0f)->setMainAxisScaling(AxisScaling::ScaleDown)->setCrossAxisScaling(AxisScaling::Fit);
	specialInfoLayout->ignoreInvisibleChildren(true);
	setLayout(m_specialInfoNode, specialInfoLayout);
	m_container->addChild(m_specialInfoNode);
	// </SPECIAL>

	// <BOTTOM_MENU>
	m_addSongMenu = GDMenu::create();
	m_addSongMenu->setName("add-song-menu");
	m_addSongButton = OnlineUI::item(ButtonSprite::create(m_replacedNong.has_value() ? "Edit" : "Add"), [this](Node*) { addSong(); });
	if (m_replacedNong.has_value())
	{
		m_publishSongButton = OnlineUI::item(ButtonSprite::create("Publish"), [this](Node*) { onPublish(); });
		m_publishSongButton->setName("publish-song-button");
		m_addSongMenu->addChild(m_publishSongButton);
	}
	m_addSongMenu->addChild(m_addSongButton);
	m_addSongMenu->setAnchorPoint({0.5f, 0.5f});
	m_addSongMenu->setContentSize({m_size.x, 20.0f});
	auto bottomLayout = SimpleRowLayout::create()->setMainAxisAlignment(MainAxisAlignment::Center)->setCrossAxisScaling(AxisScaling::Fit)->setGap(5.0f);
	bottomLayout->ignoreInvisibleChildren(true);
	setLayout(m_addSongMenu, bottomLayout);
	m_container->addChild(m_addSongMenu);
	// </BOTTOM_MENU>

	m_container->setContentSize(usefulSize);
	m_container->setAnchorPoint({0.5f, 1.0f});
	setLayout(m_container, SimpleColumnLayout::create()->setGap(5.0f)->setMainAxisScaling(AxisScaling::ScaleDown));
	addChildAtPosition(m_mainLayer, m_container, Anchor::Top, {0.0f, -40.f});

	if (!m_replacedNong.has_value())
		return true;

	// edit mode
	Song* edit = m_replacedNong.value();
	m_songNameInput->setString(edit->metadata()->name);
	m_artistNameInput->setString(edit->metadata()->artist);
	if (edit->metadata()->level.has_value())
		m_levelNameInput->setString(edit->metadata()->level.value());
	m_startOffsetInput->setString(std::to_string(edit->metadata()->startOffset));

	switch (edit->type())
	{
	case NongType::LOCAL:
		m_memoizedLocalInput = pathToString(edit->path().value());
		m_localPath = edit->path();
		setSongType(SongType::LOCAL, false);
		break;
	case NongType::YOUTUBE:
		m_memoizedYoutubeInput = static_cast<YTSong*>(edit)->youtubeID();
		setSongType(SongType::YOUTUBE, false);
		break;
	case NongType::HOSTED:
		m_memoizedHostedInput = static_cast<HostedSong*>(edit)->url();
		setSongType(SongType::HOSTED, false);
		break;
	}

	using SST = index::IndexMetadata::Features::SupportedSongType;
	std::vector<std::string> indexIDs;
	for (auto& [id, index] : IndexManager::get().m_loadedIndexes)
	{
		if (!index->m_features.m_submit.has_value())
			continue;
		auto& submit = index->m_features.m_submit.value();
		bool shouldSubmit = false;
		switch (m_replacedNong.value()->type())
		{
		case NongType::LOCAL:
			setSongType(SongType::LOCAL, true);
			shouldSubmit = submit.m_supportedSongTypes.at(SST::LOCAL);
			break;
		case NongType::YOUTUBE:
			setSongType(SongType::YOUTUBE, true);
			shouldSubmit = submit.m_supportedSongTypes.at(SST::YOUTUBE);
			break;
		case NongType::HOSTED:
			setSongType(SongType::HOSTED, true);
			shouldSubmit = submit.m_supportedSongTypes.at(SST::HOSTED);
			break;
		}
		if (!shouldSubmit)
			continue;
		indexIDs.push_back(id);
	}
	std::stable_sort(indexIDs.begin(), indexIDs.end(), [](const std::string& a, const std::string& b) {
		// Ensure "song-file-hub-index" comes first
		if (a == "song-file-hub-index")
			return true;
		if (b == "song-file-hub-index")
			return false;
		return false;   // maintain relative order for other strings
	});
	m_publishableIndexes = std::move(indexIDs);
	return true;
}

void NongAddPopup::openFile()
{
	RefPtr<NongAddPopup> self(this);
	pickFile("Songs", {"*.mp3", "*.mp2", "*.ogg", "*.wav", "*.aiff", "*.aif", "*.flac", "*.aac", "*.m4a", "*.mid", "*.midi", "*.mod", "*.s3m", "*.xm", "*.it"},
			 [self](std::optional<std::string> error, std::optional<std::string> path) { self->onFileOpen(error, path); });
}

void NongAddPopup::onPaste()
{
	RefPtr<NongAddPopup> self(this);
	readClipboard([self](std::string clipboard) {
		if (clipboard.empty())
			return;
		self->m_specialInput->setString(clipboard);
	});
}

void NongAddPopup::onFileOpen(std::optional<std::string> error, std::optional<std::string> pathOpt)
{
	if (m_songType != SongType::LOCAL)
		return;
	if (error)
	{
		ui::alert("Error", fmt::format("Failed to open file. Error: {}", *error), "Ok")->show();
		return;
	}
	if (!pathOpt)
	{
		ui::alert("Error", "No file selected", "Ok")->show();
		return;
	}
	if (!isPathValidSong(*pathOpt))
	{
		ui::alert("Error", "The selected file is not a valid song", "Ok")->show();
		return;
	}
	m_localPath = stringToPath(*pathOpt);
	m_specialInput->setString(*pathOpt);
}

void NongAddPopup::setSongType(SongType type, bool memorizePrevious)
{
	if (memorizePrevious)
	{
		switch (m_songType)
		{
		case SongType::LOCAL: m_memoizedLocalInput = m_specialInput->getString(); break;
		case SongType::HOSTED: m_memoizedHostedInput = m_specialInput->getString(); break;
		case SongType::YOUTUBE: m_memoizedYoutubeInput = m_specialInput->getString(); break;
		}
	}
	m_songType = type;
	const std::string on = GameToolbox::getTextureString("GJ_button_01.png");
	const std::string off = GameToolbox::getTextureString("GJ_button_04.png");
	m_switchLocalSpr->updateBGImage(type == SongType::LOCAL ? on : off);
	m_switchHostedSpr->updateBGImage(type == SongType::HOSTED ? on : off);
	m_switchYTSpr->updateBGImage(type == SongType::YOUTUBE ? on : off);

	switch (type)
	{
	case SongType::LOCAL:
		m_specialInput->setString("");
		m_localSongMenu->setVisible(true);
		updateLayout(m_specialInfoNode);
		m_specialInput->getInputNode()->getTextLabel()->setString("Select a file");
		if (!m_memoizedLocalInput.empty())
			m_specialInput->setString(m_memoizedLocalInput);
		break;
	case SongType::HOSTED:
		m_specialInput->setString("");
		m_localSongMenu->setVisible(false);
		updateLayout(m_specialInfoNode);
		m_specialInput->getInputNode()->getTextLabel()->setString("Enter a song URL");
		if (!m_memoizedHostedInput.empty())
			m_specialInput->setString(m_memoizedHostedInput);
		break;
	case SongType::YOUTUBE:
		return;
	}
}

void NongAddPopup::onSwitchToLocal() { setSongType(SongType::LOCAL, true); }

void NongAddPopup::onSwitchToYT()
{
	ui::alert("Unavailable", "YouTube songs are currently <cr>unavailable</c>. They will be enabled in a future <cb>update</c> :)", "Ok")->show();
}

void NongAddPopup::onSwitchToHosted() { setSongType(SongType::HOSTED, true); }

void NongAddPopup::onPublish()
{
	if (m_publishableIndexes.empty())
		return;
	RefPtr<NongAddPopup> self(this);
	IndexChoosePopup::create(m_publishableIndexes, [self](const std::string& id) {
		auto index = IndexManager::get().m_loadedIndexes.at(id).get();
		const std::string name = IndexManager::get().getIndexName(id).value_or(id);
		const auto submit = index->m_features.m_submit.value();

		// (the disclaimer's "Back" runs it too, as in Jukebox: FLAlert_Clicked ignores which button was pressed)
		auto submitFunc = [self, submit](AlertLayer*, bool) {
			if (!submit.m_requestParams.has_value())
				return;
			if (!submit.m_requestParams.value().m_params)
			{
				openLinkInBrowser(submit.m_requestParams.value().m_url);
				return;
			}
			Song* replacedNong = self->m_replacedNong.value();
			std::string songSpecificParams;
			const std::string pathStr = pathToString(replacedNong->path().value());
			switch (replacedNong->type())
			{
			case NongType::LOCAL: songSpecificParams = fmt::format("&path={}&source=local", pathStr); break;
			case NongType::YOUTUBE:
				songSpecificParams = fmt::format("&yt-id={}&source=youtube", static_cast<YTSong*>(replacedNong)->youtubeID());
				break;
			case NongType::HOSTED:
				songSpecificParams = fmt::format("&url={}&source=youtube", static_cast<HostedSong*>(replacedNong)->url());
				break;
			}
			auto metadata = replacedNong->metadata();
			openLinkInBrowser(fmt::format("{}song-name={}&artist-name={}&start-offset={}&song-id={}&level-id={}&level-name={}{}",
										  submit.m_requestParams.value().m_url, metadata->name, metadata->artist, metadata->startOffset,
										  metadata->gdID, 0, metadata->level.value_or(""), songSpecificParams));
		};

		if (submit.m_preSubmitMessage.has_value())
		{
			// IndexDisclaimerPopup: FLAlertLayer(title, message, "Back", "Continue", 420, scroll)
			auto popup = AlertLayer::createScrolling(fmt::format("{} Disclaimer", name), submit.m_preSubmitMessage.value(), "Back", "Continue",
													 420.f, 280.f, nullptr, nullptr);
			popup->setBtn1Callback([popup, submitFunc](Node*) {
				popup->close();
				submitFunc(popup, false);
			});
			popup->setBtn2Callback([popup, submitFunc](Node*) {
				popup->close();
				submitFunc(popup, true);
			});
			popup->_scene = self.get();
			popup->show();
		}
		else
			submitFunc(nullptr, true);
	})->show();
}

void NongAddPopup::addSong()
{
	const std::string artistName = m_artistNameInput->getString();
	const std::string songName = m_songNameInput->getString();
	const std::optional<std::string> levelName =
		!m_levelNameInput->getString().empty() ? std::optional(m_levelNameInput->getString()) : std::nullopt;
	const std::string startOffsetStr = m_startOffsetInput->getString();
	int startOffset = 0;
	if (!startOffsetStr.empty())
	{
		try
		{
			size_t used = 0;
			const int v = std::stoi(startOffsetStr, &used);
			if (used == startOffsetStr.size())
				startOffset = v;
		}
		catch (...)
		{
		}
	}
	Result<> res = Ok();
	if (m_songType == SongType::LOCAL)
		res = addLocalSong(songName, artistName, levelName, startOffset);
	else if (m_songType == SongType::YOUTUBE)
		res = addYTSong(songName, artistName, levelName, startOffset);
	else if (m_songType == SongType::HOSTED)
		res = addHostedSong(songName, artistName, levelName, startOffset);
	if (res.isErr())
	{
		ui::alert("Error", res.unwrapErr(), "Ok")->show();
		return;
	}
	ui::alert("Success", "Song was added successfuly!", "Ok")->show();
	onClose(this);
}

Result<> NongAddPopup::addLocalSong(const std::string& songName, const std::string& artistName, std::optional<std::string> levelName, int offset)
{
	if (!m_localPath.has_value())
	{
		const fs::path path = stringToPath(m_specialInput->getString());
		if (pathExists(path))
			m_localPath = path;
	}
	if (!m_localPath.has_value())
		return Err("No file selected.");
	const fs::path path = m_localPath.value();
	if (!pathExists(path))
		return Err(fmt::format("The selected file ({}) does not exist.", pathToString(path)));
	if (pathIsDir(path))
		return Err("You selected a directory.");
	const std::string extension = pathToString(path.extension());
	if (songName.empty())
		return Err("Song name is empty");
	if (artistName.empty())
		return Err("Artist name is empty");

	const std::string id = m_replacedNong.has_value() ? m_replacedNong.value()->metadata()->uniqueID : random_string(16);
	const std::string unique = fmt::format("{}{}", id, extension);
	fs::path destination = Settings::get().saveDir() / "nongs";
	std::error_code ec;
	if (!pathExists(destination))
	{
		fs::create_directories(destination, ec);
		if (ec)
			return Err("Failed to create nongs directory.");
	}
	destination /= stringToPath(unique);
	if (destination.compare(path) != 0)
	{
		fs::copy_file(path, destination, fs::copy_options::overwrite_existing, ec);
		if (ec)
			return Err(fmt::format("Failed to save song. Please try again! {}", ec.message()));
		syncFs();
	}

	LocalSong song = LocalSong{SongMetadata{m_songID, id, songName, artistName, levelName, offset}, destination};
	Nongs* nongs = NongManager::get().getNongs(m_songID).value();
	if (m_replacedNong.has_value())
	{
		auto res = nongs->replaceSong(m_replacedNong.value()->metadata()->uniqueID, std::move(song));
		if (res.isErr())
			return Err(fmt::format("Failed to add song: {}", res.unwrapErr()));
	}
	else
	{
		auto res = nongs->add(std::move(song));
		if (res.isErr())
			return Err(fmt::format("Failed to add song: {}", res.unwrapErr()));
		event::ManualSongAdded::send(nongs, res.unwrap());
	}
	if (auto commitRes = nongs->commit(); commitRes.isErr())
		return Err(fmt::format("Failed to save song data: {}", commitRes.unwrapErr()));
	return Ok();
}

Result<> NongAddPopup::addYTSong(const std::string&, const std::string&, std::optional<std::string>, int)
{
	return Err("YouTube songs are coming soon :)");
}

Result<> NongAddPopup::addHostedSong(const std::string& songName, const std::string& artistName, std::optional<std::string> levelName, int offset)
{
	if (songName.empty())
		return Err("Song name is empty");
	if (artistName.empty())
		return Err("Artist name is empty");
	const std::string hostedLink = m_specialInput->getString();
	if (hostedLink.empty())
		return Err("No URL specified");
	const std::string id = m_replacedNong.has_value() ? m_replacedNong.value()->metadata()->uniqueID : random_string(16);
	Nongs* nongs = NongManager::get().getNongs(m_songID).value();
	HostedSong song = HostedSong{SongMetadata{m_songID, id, songName, artistName, levelName, offset}, hostedLink, std::nullopt};
	if (m_replacedNong.has_value())
	{
		auto res = nongs->replaceSong(id, std::move(song));
		if (res.isErr())
			return Err(fmt::format("Failed to update song: {}", res.unwrapErr()));
	}
	else
	{
		auto res = nongs->add(std::move(song));
		if (res.isErr())
			return Err(fmt::format("Failed to create song: {}", res.unwrapErr()));
		if (auto commitRes = nongs->commit(); commitRes.isErr())
			return Err(fmt::format("Failed to save song data: {}", commitRes.unwrapErr()));
		event::ManualSongAdded::send(nongs, res.unwrap());
	}
	return Ok();
}

}  // namespace jukebox
