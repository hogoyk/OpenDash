#include "jukebox/ui/NongCell.h"

#include <fmt/format.h>

#include <algorithm>

#include "GDMenu.h"
#include "axmol/2d/ClippingNode.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/ProgressTimer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "widgets/Widgets.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"
#include "jukebox/ui/JBUI.h"
#include "jukebox/ui/NongAddPopup.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

// ---------------------------------------------------------------------------------------------------------------------
// NongCellUI

NongCellUI* NongCellUI::create(const Vec2& size, std::function<void()> onSelect, std::function<void()> onTrash,
							   std::function<void()> onFixDefault, std::function<void()> onDownload, std::function<void()> onEdit)
{
	auto ret = new NongCellUI();
	if (ret->init(size, std::move(onSelect), std::move(onTrash), std::move(onFixDefault), std::move(onDownload), std::move(onEdit)))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool NongCellUI::init(const Vec2& size, std::function<void()> onSelect, std::function<void()> onTrash, std::function<void()> onFixDefault,
					  std::function<void()> onDownload, std::function<void()> onEdit)
{
	if (!Node::init())
		return false;
	m_size = size;
	m_onSelect = std::move(onSelect);
	m_onTrash = std::move(onTrash);
	m_onFixDefault = std::move(onFixDefault);
	m_onDownload = std::move(onDownload);
	m_onEdit = std::move(onEdit);
	return true;
}

void NongCellUI::build()
{
	if (getChildrenCount() > 0)
		removeAllChildrenWithCleanup(true);

	setContentSize(m_size);
	setAnchorPoint({0.5f, 0.5f});
	constexpr float PADDING_X = 12.0f;
	constexpr float PADDING_Y = 6.0f;
	constexpr float OUTLINE_SIZE = 3.f;
	const Vec2 maxSize = {m_size.x - 2 * PADDING_X, m_size.y - 2 * PADDING_Y};
	const float songInfoWidth = maxSize.x * (2.0f / 3.0f);
	const float buttonsWidth = maxSize.x - songInfoWidth;

	// Create outline around the song if it's verified
	if (m_isVerified)
	{
		// Create the "Verified For Level" text
		auto verifiedLabel = GLabel::create("Verified For Level", "goldFont.fnt");
		verifiedLabel->setScale(0.35f);
		verifiedLabel->setName("verified-label");

		// Create outline shape
		auto outlineStencil = nineSlice("square02b_001.png");
		outlineStencil->setScale(0.4f);
		outlineStencil->setContentSize((m_size + Vec2(OUTLINE_SIZE, OUTLINE_SIZE)) / outlineStencil->getScale());

		// Create text background shape
		auto textBgStencil = nineSlice("square02b_001.png");
		textBgStencil->setScale(0.4f);
		const Vec2 labelSize = verifiedLabel->getContentSize() * verifiedLabel->getScale();
		textBgStencil->setContentSize(Vec2(labelSize.x + 5, labelSize.y * 2 + 4) / textBgStencil->getScale());

		// Combine the shapes into a single stencil node
		auto stencilNode = Node::create();
		addChildAtPosition(stencilNode, outlineStencil, Anchor::Center);
		addChildAtPosition(stencilNode, textBgStencil, Anchor::TopRight,
						   {(m_size.x + OUTLINE_SIZE - textBgStencil->getContentSize().width * textBgStencil->getScale()) / 2.f, m_size.y / 2.f});

		// Create the clip node based on the sprite
		auto clipNode = ClippingNode::create(stencilNode);
		clipNode->setAlphaThreshold(0.05f);
		clipNode->setInverted(false);
		clipNode->setName("gradient-clipping-node");

		// Draw a gradient that will be clipped by the clip node
		auto gradientLayer = LayerGradient::create(Color32(253, 166, 16, 255), Color32(253, 225, 71, 255));
		gradientLayer->setName("gradient");
		// The size of the gradient will be larger that this because of the scale, but it's fine.
		gradientLayer->setContentSize(outlineStencil->getContentSize());
		addChildAtPosition(clipNode, gradientLayer, Anchor::BottomLeft, outlineStencil->getContentSize() / -2.f);
		addChildAtPosition(this, clipNode, Anchor::Center);

		// Add the verified label on the text's background
		addChildAtPosition(this, verifiedLabel, Anchor::Center, textBgStencil->getPosition() + Vec2(0.f, 7.f));
	}

	auto bg = nineSlice("square02b_001.png");
	bg->setColor(Color32(76, 42, 25));
	bg->setScale(0.3f);
	bg->setContentSize(m_size / bg->getScale());
	bg->setName("background");
	addChildAtPosition(this, bg, Anchor::Center);

	m_songInfoNode = Node::create();
	m_songInfoNode->setAnchorPoint({0.0f, 0.5f});
	m_songInfoNode->setContentSize({songInfoWidth, maxSize.y});
	m_songInfoNode->setName("song-info-node");

	m_songNameLabel = GLabel::create(m_songName, "bigFont.fnt");
	m_songNameLabel->setAnchorPoint({0.0f, 0.5f});
	m_songNameLabel->setScale(0.6f);
	m_songNameLabel->setName("song-info-label");
	if (m_isSelected)
		m_songNameLabel->setColor(Color32(188, 254, 206));

	m_authorNameLabel = GLabel::create(m_authorName, "goldFont.fnt");
	m_authorNameLabel->setAnchorPoint({0.0f, 0.5f});
	m_authorNameLabel->setScale(0.5f);
	m_authorNameLabel->setName("artist-label");

	m_metadataLabel = GLabel::create(m_metadata, "bigFont.fnt");
	m_metadataLabel->setAnchorPoint({0.0f, 0.5f});
	m_metadataLabel->setColor(Color32(162, 191, 255));
	m_metadataLabel->setScale(0.4f);
	m_metadataLabel->setName("metadata-label");

	m_songInfoNode->addChild(m_songNameLabel);
	m_songInfoNode->addChild(m_authorNameLabel);
	if (!m_metadata.empty())
		m_songInfoNode->addChild(m_metadataLabel);
	setLayout(m_songInfoNode, SimpleColumnLayout::create()
								  ->setMainAxisAlignment(MainAxisAlignment::Even)
								  ->setCrossAxisAlignment(CrossAxisAlignment::Start)
								  ->setMainAxisScaling(AxisScaling::ScaleDown)
								  ->setCrossAxisScaling(AxisScaling::ScaleDown)
								  ->setMinRelativeScale(0.1f));
	addChildAtPosition(this, m_songInfoNode, Anchor::Left, {PADDING_X, 0.0f});

	// Buttons menu
	m_buttonsMenu = GDMenu::create();
	m_buttonsMenu->setName("buttons-menu");
	m_buttonsMenu->setAnchorPoint({1.0f, 0.5f});
	m_buttonsMenu->setContentSize({buttonsWidth, maxSize.y});
	auto buttonsMenuLayout = SimpleRowLayout::create()->setGap(5.0f)->setMainAxisAlignment(MainAxisAlignment::End);
	buttonsMenuLayout->ignoreInvisibleChildren(true);
	setLayout(m_buttonsMenu, buttonsMenuLayout);

	// Edit button
	auto editSprite = spriteFrame("fleym.nongd/JB_Edit.png");
	editSprite->setScale(0.7f);
	m_editButton = ui::button(editSprite, [this] { if (m_onEdit) m_onEdit(); });
	m_editButton->setName("edit-button");
	m_editButton->setAnchorPoint({0.5f, 0.5f});
	m_buttonsMenu->addChild(m_editButton);

	// Select button
	auto selectSprite = Sprite::createWithSpriteFrameName(m_isSelected ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png");
	selectSprite->setScale(0.7f);
	m_selectButton = ui::button(selectSprite, [this] { if (m_onSelect) m_onSelect(); });
	m_selectButton->setAnchorPoint({0.5f, 0.5f});
	m_selectButton->setName("set-button");
	// Make the width static so it doesn't change between ON/OFF
	m_selectButton->setContentSize({30.f, 30.f});
	selectSprite->setPosition(m_selectButton->getContentSize() / 2.f);
	m_buttonsMenu->addChild(m_selectButton);

	// Fix Default button
	auto fixDefaultSprite = Sprite::createWithSpriteFrameName("GJ_downloadsIcon_001.png");
	fixDefaultSprite->setScale(0.8f);
	if (!m_isSelected)
		fixDefaultSprite->setColor(Color32(0x80, 0x80, 0x80));
	m_fixButton = ui::button(fixDefaultSprite, [this] { if (m_onFixDefault) m_onFixDefault(); });
	m_fixButton->setName("fix-button");
	m_buttonsMenu->addChild(m_fixButton);

	// Download button
	auto downloadSprite = Sprite::createWithSpriteFrameName(m_isDownloading ? "GJ_cancelDownloadBtn_001.png" : "GJ_downloadBtn_001.png");
	downloadSprite->setScale(0.7f);
	m_downloadButton = ui::button(downloadSprite, [this] { if (m_onDownload) m_onDownload(); });
	m_downloadButton->setName("download-button");
	m_downloadButton->setVisible(!m_isDownloaded);
	m_buttonsMenu->addChild(m_downloadButton);

	auto progressBarBack = Sprite::createWithSpriteFrameName("d_circle_01_001.png");
	progressBarBack->setColor(Color32(50, 50, 50));
	progressBarBack->setScale(0.62f);

	auto spr = Sprite::createWithSpriteFrameName("d_circle_01_001.png");
	spr->setColor(Color32(0, 255, 0));

	m_downloadProgressTimer = ProgressTimer::create(spr);
	m_downloadProgressTimer->setType(ProgressTimer::Type::RADIAL);
	m_downloadProgressTimer->setPercentage(50.f);
	m_downloadProgressTimer->setName("progress-bar");
	m_downloadProgressTimer->setScale(0.66f);

	m_downloadProgressContainer = GDMenu::create();
	addChildAtPosition(m_downloadProgressContainer, m_downloadProgressTimer, Anchor::Center);
	addChildAtPosition(m_downloadProgressContainer, progressBarBack, Anchor::Center);
	m_downloadProgressContainer->setLocalZOrder(-1);
	m_downloadProgressContainer->setVisible(false);
	addChildAtPosition(m_downloadButton, m_downloadProgressContainer, Anchor::Center);

	// Trash button
	auto trashSprite = Sprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
	trashSprite->setScale(0.6475f);
	m_trashButton = ui::button(trashSprite, [this] { if (m_onTrash) m_onTrash(); });
	m_trashButton->setName("trash-button");
	m_buttonsMenu->addChild(m_trashButton);

	m_selectButton->setVisible(m_showSelectButton);
	m_trashButton->setVisible(m_showTrashButton);
	m_fixButton->setVisible(m_showFixDefaultButton);
	m_downloadButton->setVisible(m_showDownloadButton);
	m_editButton->setVisible(m_showEditButton);

	m_downloadProgressContainer->setVisible(m_isDownloading);
	// CCMenuItemSprite::setColor tints the button's image
	m_downloadButton->getSprite()->setColor(m_isDownloading ? Color32(105, 105, 105) : Color32(255, 255, 255));

	buildOnlyDownloadProgress();

	updateLayout(m_buttonsMenu);
	addChildAtPosition(this, m_buttonsMenu, Anchor::Right, {-PADDING_X, 0.0f});
}

void NongCellUI::buildOnlyDownloadProgress()
{
	if (m_isDownloading && !m_downloadProgressContainer->isVisible())
		build();
	else
		m_downloadProgressTimer->setPercentage(m_downloadProgress);
}

// ---------------------------------------------------------------------------------------------------------------------
// NongCell

NongCell* NongCell::create(int gdSongID, const std::string& uniqueID, const Vec2& size, std::optional<int> levelID,
						   std::optional<index::IndexSongMetadata*> indexSongMetadataOpt)
{
	auto ret = new NongCell();
	if (ret->init(gdSongID, uniqueID, size, levelID, indexSongMetadataOpt))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool NongCell::init(int gdSongID, const std::string& uniqueID, const Vec2& size, std::optional<int> levelID,
					std::optional<index::IndexSongMetadata*> indexSongMetadataOpt)
{
	if (!Node::init())
		return false;
	m_songID = gdSongID;
	m_uniqueID = uniqueID;
	m_levelID = levelID;
	m_indexSongMetadataOpt = indexSongMetadataOpt;

	m_nongCell = NongCellUI::create(
		size, [this] { onSelect(); }, [this] { onTrash(); }, [this] { onFixDefault(); }, [this] { onDownload(); }, [this] { onEdit(); });

	m_progressListener = event::SongDownloadProgress::listen([this](int gdId, const std::string& uid, float progress) {
		if (uid != m_uniqueID || gdId != m_songID)
			return;
		m_isDownloading = true;
		m_nongCell->m_isDownloading = m_isDownloading;
		m_nongCell->m_downloadProgress = progress;
		m_nongCell->buildOnlyDownloadProgress();
	});
	// Only on default song when doing fix default
	m_songInfoListener = event::GetSongInfo::listen([this](int gdId, const std::string& songName, const std::string& artistName) {
		if (gdId != m_songID || !m_isDefault)
			return;
		m_nongCell->m_songName = songName;
		m_nongCell->m_authorName = artistName;
		build();
	});
	m_downloadFailedListener = event::SongDownloadFailed::listen([this](int gdId, const std::string& uid, const std::string&) {
		if (gdId != m_songID || uid != m_uniqueID)
			return;
		m_isDownloading = false;
		build();
	});
	m_downloadSuccessListener = event::SongDownloadFinished::listen([this](std::optional<index::IndexSongMetadata*>, Song* destination) {
		if (destination->metadata()->gdID != m_songID || destination->metadata()->uniqueID != m_uniqueID)
			return;
		m_isDownloading = false;
		m_isDownloaded = true;
		build();
	});
	m_stateListener = event::SongStateChanged::listen([this](Nongs* nongs) {
		const bool sameIDAsActive = nongs->active()->metadata()->uniqueID == m_uniqueID;
		const bool switchedToActive = !m_isActive && sameIDAsActive;
		const bool switchedToInactive = m_isActive && !sameIDAsActive;
		if (nongs->songID() != m_songID || (!m_isDownloaded && !m_isDefault))
			return;
		if (!switchedToActive && !switchedToInactive)
			return;
		m_isActive = nongs->active()->metadata()->uniqueID == m_uniqueID;
		build();
	});

	if (isIndex() ? !initIndex() : !initLocal())
		return false;
	build();
	setContentSize(m_nongCell->getContentSize());
	addChildAtPosition(this, m_nongCell, Anchor::Center);
	return true;
}

static std::string joinPairs(const std::vector<std::string>& metadataList)
{
	std::string out;
	for (size_t i = 0; i + 1 < metadataList.size(); i += 2)
	{
		if (!out.empty())
			out += " | ";
		out += fmt::format("{}: {}", metadataList[i], metadataList[i + 1]);
	}
	return out;
}

bool NongCell::initLocal()
{
	auto nongs = NongManager::get().getNongs(m_songID);
	if (!nongs.has_value())
		return false;
	auto songInfoOpt = nongs.value()->findSong(m_uniqueID);
	if (!songInfoOpt.has_value())
		return false;
	Song* songInfo = songInfoOpt.value();

	std::vector<std::string> metadataList;
	switch (songInfo->type())
	{
	case NongType::YOUTUBE: metadataList.emplace_back("youtube"); break;
	case NongType::HOSTED: metadataList.emplace_back("hosted"); break;
	default: break;
	}
	if (songInfo->indexID().has_value())
	{
		const auto indexID = songInfo->indexID().value();
		const auto indexName = IndexManager::get().getIndexName(indexID);
		metadataList.push_back(indexName.has_value() ? indexName.value() : indexID);
	}
	else if (songInfo->type() == NongType::HOSTED)
	{
		const std::string url = static_cast<HostedSong*>(songInfo)->url();
		metadataList.push_back(getDomainFromUrl(url).value_or(url));
	}
	else if (songInfo->type() == NongType::YOUTUBE)
		metadataList.push_back(static_cast<YTSong*>(songInfo)->youtubeID());
	if (songInfo->metadata()->level.has_value())
	{
		metadataList.emplace_back("level");
		metadataList.push_back(songInfo->metadata()->level.value());
	}

	m_nongCell->m_songName = songInfo->metadata()->name;
	m_nongCell->m_authorName = songInfo->metadata()->artist;
	m_nongCell->m_metadata = joinPairs(metadataList);

	m_isVerified = m_levelID.has_value() ? NongManager::get().isNongVerifiedForLevelSong(m_levelID.value(), m_songID, m_uniqueID) : false;
	m_isDefault = nongs.value()->defaultSong()->metadata()->uniqueID == m_uniqueID;
	m_isActive = nongs.value()->active()->metadata()->uniqueID == m_uniqueID;
	m_isDownloaded = songInfo->path().has_value() && pathExists(songInfo->path().value());
	m_isDownloadable = songInfo->type() != NongType::LOCAL;
	m_isDownloading = false;
	m_nongCell->m_showEditButton = !m_isDefault && !songInfo->indexID().has_value();
	return true;
}

bool NongCell::initIndex()
{
	index::IndexSongMetadata* indexSongMetadata = m_indexSongMetadataOpt.value();
	std::vector<std::string> metadataList;
	if (indexSongMetadata->ytId.has_value())
		metadataList.emplace_back("youtube");
	else if (indexSongMetadata->url.has_value())
		metadataList.emplace_back("hosted");
	else
		return false;
	metadataList.push_back(indexSongMetadata->parentID->m_name);
	m_nongCell->m_metadata = joinPairs(metadataList);
	m_nongCell->m_songName = indexSongMetadata->name;
	m_nongCell->m_authorName = indexSongMetadata->artist;
	auto& verifiedLevelIDs = indexSongMetadata->verifiedLevelIDs;
	m_isVerified = m_levelID.has_value() && std::find(verifiedLevelIDs.begin(), verifiedLevelIDs.end(), m_levelID.value()) != verifiedLevelIDs.end();
	m_isDefault = false;
	m_isActive = false;
	m_isDownloaded = false;
	m_isDownloadable = true;
	m_isDownloading = false;
	m_nongCell->m_showEditButton = false;
	return true;
}

void NongCell::build()
{
	m_nongCell->m_isVerified = m_isVerified;
	m_nongCell->m_isDownloaded = m_isDownloaded;
	m_nongCell->m_isSelected = m_isActive;
	m_nongCell->m_isDownloading = m_isDownloading;
	m_nongCell->m_showDownloadButton = m_isDownloadable && !m_isDownloaded;
	m_nongCell->m_showFixDefaultButton = m_isDefault;
	m_nongCell->m_showSelectButton = m_isDownloaded || m_isDefault;
	m_nongCell->m_showTrashButton = !m_isDefault && !isIndex();
	m_nongCell->build();
}

void NongCell::onSelect()
{
	if (auto err = NongManager::get().setActiveSong(m_songID, m_uniqueID); err.isErr())
		ui::alert("Failed", fmt::format("Failed to set song: {}", err.unwrapErr()), "Ok")->show();
}

void NongCell::onTrash() { deleteSong(false); }

void NongCell::onDownload()
{
	if (m_nongCell->m_isDownloading)
		return;   // Canceling downloads is not currently implemented.
	event::StartDownload::send(m_songID, m_uniqueID);
}

void NongCell::onEdit()
{
	auto nongsOpt = NongManager::get().getNongs(m_songID);
	if (!nongsOpt.has_value())
		return;
	auto songInfoOpt = nongsOpt.value()->findSong(m_uniqueID);
	if (!songInfoOpt.has_value())
		return;
	NongAddPopup::create(m_songID, songInfoOpt.value())->show();
}

void NongCell::onFixDefault()
{
	if (!m_isActive)
	{
		ui::alert("Error", "Set the default song as <cr>active</c> first", "Ok")->show();
		return;
	}
	const int songID = m_songID;
	createQuickPopup("Fix default",
					 "Do you want to refetch song info <cb>for the default song</c>? Use this <cr>ONLY</c> if it gets renamed by accident!", "No",
					 "Yes", [songID](AlertLayer*, bool btn2) {
						 if (btn2)
							 NongManager::get().refetchDefault(songID);
					 });
}

void NongCell::deleteSong(bool onlyAudio)
{
	const int songID = m_songID;
	const std::string uniqueID = m_uniqueID;
	createQuickPopup("Are you sure?", "Are you sure you want to delete the song from your NONGs?", "No", "Yes",
					 [songID, uniqueID, onlyAudio](AlertLayer*, bool btn2) {
						 if (!btn2)
							 return;
						 if (onlyAudio)
						 {
							 if (auto err = NongManager::get().deleteSongAudio(songID, uniqueID); err.isErr())
								 fprintf(stderr, "[jukebox] Failed to delete audio for %s: %s\n", uniqueID.c_str(), err.unwrapErr().c_str());
						 }
						 else if (auto err = NongManager::get().deleteSong(songID, uniqueID); err.isErr())
						 {
							 ui::alert("Failed", fmt::format("Failed to delete song: {}", err.unwrapErr()), "Ok")->show();
							 return;
						 }
						 ui::alert("Success", "The song was deleted!", "Ok")->show();
					 });
}

}  // namespace jukebox
