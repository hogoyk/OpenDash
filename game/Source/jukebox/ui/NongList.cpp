#include "jukebox/ui/NongList.h"

#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <unordered_set>

#include "GDMenu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"
#include "widgets/Widgets.h"
#include "widgets/ScrollLayer.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"
#include "jukebox/ui/JBUI.h"
#include "jukebox/ui/NongCell.h"
#include "jukebox/ui/SongCell.h"

USING_NS_AX;
using namespace widgets;

namespace jukebox
{

NongList* NongList::create(std::vector<int> songIds, const Vec2& size, std::optional<int> levelID,
						   std::function<void(std::optional<int>)> onListTypeChange)
{
	auto ret = new NongList();
	if (ret->init(std::move(songIds), size, levelID, std::move(onListTypeChange)))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool NongList::init(std::vector<int> songIds, const Vec2& size, std::optional<int> levelID, std::function<void(std::optional<int>)> onListTypeChange)
{
	if (!Node::init())
		return false;

	m_indexesLoadedListener = event::IndexesLoaded::listen([this]() { onIndexesLoaded(); });

	m_songIds = std::move(songIds);
	m_levelID = levelID;
	m_onListTypeChange = std::move(onListTypeChange);
	if (m_songIds.size() == 1)
		m_currentSong = m_songIds.front();

	m_downloadFinishedListener = event::SongDownloadFinished::listen(
		[this](std::optional<index::IndexSongMetadata*> src, Song* dst) { onDownloadFinish(src, dst); });
	m_nongDeletedListener = event::NongDeleted::listen([this](int gdId, const std::string& uniqueId) { onNongDeleted(gdId, uniqueId); });
	m_nongAddedListener = event::ManualSongAdded::listen([this](Nongs* nongs, Song* song) { onSongAdded(nongs, song); });

	setContentSize(size);
	setAnchorPoint({0.5f, 0.5f});
	setName("NongList");

	m_bg = nineSlice("square02b_001.png");
	m_bg->setColor(Color32(0, 0, 0));
	m_bg->setOpacity(75);
	m_bg->setScale(0.3f);
	m_bg->setContentSize(size / m_bg->getScale());
	m_bg->setName("background");
	addChildAtPosition(this, m_bg, Anchor::Center);

	m_backMenu = GDMenu::create();
	auto spr = Sprite::createWithSpriteFrameName("backArrowPlain_01_001.png");
	m_backBtn = ui::button(spr, [this] { onBack(); });
	m_backBtn->setName("back-btn");
	m_backBtn->setVisible(false);
	m_backMenu->addChild(m_backBtn);
	m_backMenu->setContentSize({m_backBtn->getContentSize().width, size.y});
	setLayout(m_backMenu, SimpleColumnLayout::create()->setGap(1.0f)->setMainAxisScaling(AxisScaling::ScaleDown));
	m_backMenu->setLocalZOrder(1);
	m_backMenu->setName("back-menu");
	addChildAtPosition(this, m_backMenu, Anchor::Left, {-10.0f, 0.0f});

	m_searchInput = TextInput::create(size.x - s_padding * 2, "Search NONGs...");
	m_searchInput->setName("search-input");
	m_searchInput->setScale(0.75f);
	m_searchInput->setCallback([this](const std::string& query) {
		m_searchQuery = query;
		build();
	});
	m_searchInput->setVisible(false);
	addChildAtPosition(this, m_searchInput, Anchor::Top, {0.0f, -(s_searchBarHeight / 2 + s_padding / 2)});

	m_list = ScrollLayer::create({size.x, size.y - s_padding});
	setLayout(m_list->m_contentLayer, SimpleColumnLayout::create()
										  ->setMainAxisDirection(AxisDirection::TopToBottom)
										  ->setMainAxisAlignment(MainAxisAlignment::Start)
										  ->setMainAxisScaling(AxisScaling::Grow)
										  ->ignoreInvisibleChildren(false)
										  ->setGap(s_padding / 2));
	m_list->setName("list");
	addChildAtPosition(this, m_list, Anchor::Center, -m_list->getContentSize() / 2);

	if (m_onListTypeChange)
		m_onListTypeChange(m_currentSong);
	build();
	return true;
}

bool NongList::matchesSearch(std::string_view name) const
{
	if (m_searchQuery.empty())
		return true;
	auto it = std::search(name.begin(), name.end(), m_searchQuery.begin(), m_searchQuery.end(),
						  [](unsigned char u1, unsigned char u2) { return std::tolower(u1) == std::tolower(u2); });
	return it != name.end();
}

void NongList::build()
{
	auto content = m_list->m_contentLayer;
	if (content->getChildrenCount() > 0)
		content->removeAllChildrenWithCleanup(true);
	if (m_songIds.empty())
		return;

	const Vec2 itemSize = {m_list->getContentSize().width - s_padding, s_itemSize};
	if (m_onListTypeChange)
		m_onListTypeChange(m_currentSong);

	if (!m_currentSong)
	{
		// Multi-song view
		m_searchInput->setVisible(false);
		m_list->setContentSize({m_list->getContentSize().width, getContentSize().height - s_padding});
		updateAnchoredPosition(m_list, Anchor::Center, -m_list->getContentSize() / 2);
		for (int id : m_songIds)
		{
			auto nongs = NongManager::get().getNongs(id);
			if (!nongs)
				continue;
			Song* active = nongs.value()->active();
			content->addChild(SongCell::create(id, active->metadata(), itemSize, [this, id]() { onSelectSong(id); }));
		}
	}
	else
	{
		// Single item
		m_searchInput->setVisible(true);
		const float listHeight = getContentSize().height - s_padding - s_searchBarHeight;
		m_list->setContentSize({m_list->getContentSize().width, listHeight});
		updateAnchoredPosition(m_list, Anchor::Center, Vec2(0.0f, -(s_searchBarHeight / 2)) - m_list->getContentSize() / 2);

		const int id = m_currentSong.value();
		auto optNongs = NongManager::get().getNongs(id);
		if (!optNongs)
			return;
		Nongs* nongs = optNongs.value();
		const std::string defaultID = nongs->defaultSong()->metadata()->uniqueID;

		content->addChild(NongCell::create(id, defaultID, itemSize, m_levelID, std::nullopt));

		auto localSongs = GLabel::create("Stored NONGs", "goldFont.fnt");
		localSongs->setName("local-section");
		localSongs->setScale(0.5f);
		content->addChild(localSongs);

		std::unordered_set<std::string> localYt;
		std::unordered_set<std::string> localHosted;

		if (nongs->locals().empty() && nongs->youtube().empty() && nongs->hosted().empty())
			addNoLocalSongsNotice();

		std::vector<Song*> allLocalNongs;
		allLocalNongs.reserve(nongs->locals().size() + nongs->youtube().size() + nongs->hosted().size());
		for (auto& nong : nongs->locals())
			allLocalNongs.push_back(nong.get());
		for (auto& nong : nongs->youtube())
		{
			allLocalNongs.push_back(nong.get());
			if (nong->indexID().has_value())
				localYt.insert(fmt::format("{}|{}", nong->indexID().value(), nong->metadata()->uniqueID));
		}
		for (auto& nong : nongs->hosted())
		{
			allLocalNongs.push_back(nong.get());
			if (nong->indexID().has_value())
				localHosted.insert(fmt::format("{}|{}", nong->indexID().value(), nong->metadata()->uniqueID));
		}

		const std::vector<std::string> verifiedNongs =
			m_levelID.has_value() ? NongManager::get().getVerifiedNongsForLevel(m_levelID.value(), {m_currentSong.value()}) : std::vector<std::string>{};

		std::sort(allLocalNongs.begin(), allLocalNongs.end(), [&verifiedNongs](Song* a, Song* b) {
			auto sourcePriority = [](Song* s) {
				switch (s->type())
				{
				case NongType::LOCAL: return 0;
				case NongType::HOSTED: return 1;
				case NongType::YOUTUBE: return 2;
				}
				return 3;
			};
			const bool aVerified = std::find(verifiedNongs.begin(), verifiedNongs.end(), a->metadata()->uniqueID) != verifiedNongs.end();
			const bool bVerified = std::find(verifiedNongs.begin(), verifiedNongs.end(), b->metadata()->uniqueID) != verifiedNongs.end();
			// Sort by Verified
			if (aVerified != bVerified)
				return aVerified;
			// Then by source priority
			const int sourceA = sourcePriority(a), sourceB = sourcePriority(b);
			if (sourceA != sourceB)
				return sourceA < sourceB;
			// Then by name
			return a->metadata()->name < b->metadata()->name;
		});

		for (Song* nong : allLocalNongs)
		{
			if (!matchesSearch(nong->metadata()->name) && !matchesSearch(nong->metadata()->artist))
				continue;
			addSongToList(nong, nongs);
		}

		auto indexLabel = GLabel::create("Download nongs", "goldFont.fnt");
		indexLabel->setName("index-section");
		indexLabel->setScale(0.5f);
		content->addChild(indexLabel);

		if (IndexManager::get().fetchingIndexes())
		{
			auto indexFetchingNode = Node::create();
			indexFetchingNode->setName("index-fetching-node");
			indexFetchingNode->setContentSize({178.0f, 20.0f});
			indexFetchingNode->addChild(LoadingSpinner::create(25.0f));
			indexFetchingNode->addChild(GLabel::create("Fetching indexes...", "bigFont.fnt"));
			setLayout(indexFetchingNode,
					  SimpleRowLayout::create()->setGap(3.0f)->setMainAxisScaling(AxisScaling::Scale)->setCrossAxisScaling(AxisScaling::Scale));
			content->addChild(indexFetchingNode);
		}
		else
		{
			std::vector<index::IndexSongMetadata*> allIndexNongs;
			allIndexNongs.reserve(nongs->indexSongs().size());
			for (index::IndexSongMetadata* index : nongs->indexSongs())
			{
				const std::string key = fmt::format("{}|{}", index->parentID->m_id, index->uniqueID);
				if (index->ytId.has_value() && localYt.contains(key))
					continue;
				if (index->url.has_value() && localHosted.contains(key))
					continue;
				allIndexNongs.push_back(index);
			}
			std::sort(allIndexNongs.begin(), allIndexNongs.end(), [this](index::IndexSongMetadata* a, index::IndexSongMetadata* b) {
				auto sourcePriority = [](index::IndexSongMetadata* s) {
					if (s->url.has_value())
						return 0;
					if (s->ytId.has_value())
						return 1;
					return 2;
				};
				const bool aVerified = m_levelID.has_value() &&
									   std::find(a->verifiedLevelIDs.begin(), a->verifiedLevelIDs.end(), m_levelID.value()) != a->verifiedLevelIDs.end();
				const bool bVerified = m_levelID.has_value() &&
									   std::find(b->verifiedLevelIDs.begin(), b->verifiedLevelIDs.end(), m_levelID.value()) != b->verifiedLevelIDs.end();
				if (aVerified != bVerified)
					return aVerified;
				const int sourceA = sourcePriority(a), sourceB = sourcePriority(b);
				if (sourceA != sourceB)
					return sourceA < sourceB;
				return a->name < b->name;
			});

			uint32_t inserted = 0;
			for (index::IndexSongMetadata* indexNong : allIndexNongs)
			{
				if (!matchesSearch(indexNong->name) && !matchesSearch(indexNong->artist))
					continue;
				inserted++;
				addIndexSongToList(indexNong, nongs);
			}
			if (inserted == 0)
			{
				std::string message = "No downloadable NONGs for this song";
				if (!m_searchQuery.empty() && !allIndexNongs.empty())
					message = "No NONGs match this search query";
				auto label = GLabel::create(message, "bigFont.fnt");
				label->setName("no-index-songs");
				label->setLimitLabelWidth(150.0f, 0.7f, 0.1f);
				content->addChild(label);
			}
		}
	}
	updateLayout(content);
	scrollToTop();
}

void NongList::addSongToList(Song* nong, Nongs* parent, bool liveInsert)
{
	const int id = m_currentSong.value();
	const Vec2 itemSize = {m_list->getContentSize().width - s_padding, s_itemSize};
	const std::string uniqueID = nong->metadata()->uniqueID;
	NongCell* cell = NongCell::create(id, uniqueID, itemSize, m_levelID, std::nullopt);
	if (!cell)
		return;
	cell->setName(uniqueID);
	auto content = m_list->m_contentLayer;
	if (!liveInsert)
	{
		content->addChild(cell);
		return;
	}
	if (Node* indexSection = content->getChildByName("index-section"))
		insertBefore(content, cell, indexSection);
	else
		content->addChild(cell);
}

void NongList::addIndexSongToList(index::IndexSongMetadata* song, Nongs*)
{
	const Vec2 itemSize = {m_list->getContentSize().width - s_padding, s_itemSize};
	NongCell* cell = NongCell::create(m_currentSong.value(), song->uniqueID, itemSize, m_levelID, song);
	if (!cell)
		return;
	cell->setName(fmt::format("{}-{}", song->parentID->m_id, song->uniqueID));
	m_list->m_contentLayer->addChild(cell);
}

void NongList::addNoLocalSongsNotice(bool liveInsert)
{
	auto label = GLabel::create("You have no stored NONGs :(", "bigFont.fnt");
	label->setName("no-local-songs");
	label->setLimitLabelWidth(150.0f, 0.7f, 0.1f);
	auto content = m_list->m_contentLayer;
	if (!liveInsert)
		content->addChild(label);
	else if (Node* section = content->getChildByName("local-section"))
		insertAfter(content, label, section);
}

void NongList::scrollToTop()
{
	m_list->m_contentLayer->setPositionY(-m_list->m_contentLayer->getContentSize().height + m_list->getContentSize().height);
}

void NongList::onBack()
{
	if (!m_currentSong.has_value() || m_songIds.size() < 2)
		return;
	// Multi-song view has no search
	m_searchQuery = "";
	if (m_searchInput)
		m_searchInput->setString("");
	m_currentSong = std::nullopt;
	build();
	scrollToTop();
	m_backBtn->setVisible(false);
	updateLayout(m_backMenu);
}

void NongList::setCurrentSong(int songId)
{
	if (std::find(m_songIds.begin(), m_songIds.end(), songId) != m_songIds.end())
		m_currentSong = songId;
}

void NongList::onSelectSong(int songId)
{
	if (m_currentSong.has_value() || std::find(m_songIds.begin(), m_songIds.end(), songId) == m_songIds.end())
		return;
	m_currentSong = songId;
	build();
	scrollToTop();
	m_backBtn->setVisible(true);
	updateLayout(m_backMenu);
}

void NongList::onDownloadFinish(std::optional<index::IndexSongMetadata*> indexSource, Song* destination)
{
	if (!m_list || !m_currentSong.has_value() || !indexSource.has_value())
		return;
	auto optNongs = NongManager::get().getNongs(m_currentSong.value());
	if (!optNongs.has_value())
		return;
	Nongs* nongs = optNongs.value();
	if (!nongs->findSong(destination->metadata()->uniqueID))
		return;
	index::IndexSongMetadata* meta = indexSource.value();
	auto content = m_list->m_contentLayer;
	if (Node* i = content->getChildByName(fmt::format("{}-{}", meta->parentID->m_id, meta->uniqueID)))
		i->removeFromParentAndCleanup(true);
	addSongToList(destination, nongs, true);
	// Remove "you have no local songs label"
	if (auto node = content->getChildByName("no-local-songs"))
		node->removeFromParentAndCleanup(true);
	updateLayoutAndFixWeirdDisplay();
}

void NongList::onNongDeleted(int gdId, const std::string& uniqueId)
{
	if (!m_list || !m_currentSong.has_value() || m_currentSong.value() != gdId)
		return;
	auto content = m_list->m_contentLayer;
	if (Node* found = content->getChildByName(uniqueId))
	{
		found->removeFromParentAndCleanup(true);
		updateLayoutAndFixWeirdDisplay();
	}
	auto optNongs = NongManager::get().getNongs(m_currentSong.value());
	if (!optNongs.has_value())
		return;
	Nongs* nongs = optNongs.value();
	for (index::IndexSongMetadata* i : nongs->indexSongs())
	{
		if (i->uniqueID != uniqueId)
			continue;
		if (!content->getChildByName("index-section"))
		{
			auto indexLabel = GLabel::create("Download NONGs", "goldFont.fnt");
			indexLabel->setName("index-section");
			indexLabel->setScale(0.5f);
			content->addChild(indexLabel);
		}
		addIndexSongToList(i, nongs);
	}
	updateLayoutAndFixWeirdDisplay();
}

void NongList::onIndexesLoaded()
{
	if (!m_list || !m_currentSong.has_value())
		return;
	build();
}

void NongList::onSongAdded(Nongs* nongs, Song* song)
{
	if (!m_list || !m_currentSong.has_value() || m_currentSong.value() != nongs->songID())
		return;
	addSongToList(song, nongs, true);
	if (auto node = m_list->m_contentLayer->getChildByName("no-local-songs"))
		node->removeFromParentAndCleanup(true);
	updateLayoutAndFixWeirdDisplay();
}

void NongList::updateLayoutAndFixWeirdDisplay() const
{
	updateLayout(m_list->m_contentLayer);
	m_list->m_contentLayer->setPositionY(m_list->m_contentLayer->getPositionY() + 0.00001f);
}

}  // namespace jukebox

// Smoke OPENDASH_SMOKE=ui:jbdl:<gd song id>: opens the Jukebox list for that song, downloads its first index NONG (the cell's download
// button path) and writes the list rows to OPENDASH_SMOKE_OUT before / after the download and after reopening (a downloaded song listed twice).
#include "SmokeRegistry.h"
#include "ODEnv.h"
#include "MusicDownloadManager.h"
#include "jukebox/ui/NongDropdownLayer.h"
#include "jukebox/JBHooks.h"
#include <fstream>
#include "axmol/base/Director.h"
#include "axmol/scene/Scene.h"
#include "axmol/base/Scheduler.h"

namespace
{
void jbdlDump(const char* what)
{
	std::ofstream o(odGetenv("OPENDASH_SMOKE_OUT") ? odGetenv("OPENDASH_SMOKE_OUT") : "jbdl.txt", std::ios::app);
	o << "== " << what << '\n';
	auto scene = ax::Director::getInstance()->getRunningScene();
	std::function<ax::Node*(ax::Node*)> findList = [&](ax::Node* n) -> ax::Node* {
		if (n->getName() == "NongList")
			return n;
		for (ax::Node* c : n->getChildren())
			if (auto f = findList(c))
				return f;
		return nullptr;
	};
	ax::Node* listNode = scene ? findList(scene) : nullptr;
	if (!listNode)
	{
		o << "(no list)\n";
		return;
	}
	auto scroll = static_cast<widgets::ScrollLayer*>(listNode->getChildByName("list"));
	if (!scroll)
		return;
	auto content = scroll->m_contentLayer;
	for (ax::Node* c : content->getChildren())
		o << "  " << c->getName() << '\n';
}
}

OD_SMOKE_UI(jbdl)
{
	static int songID = std::atoi(arg.c_str());
	static int step = 0;
	static std::string uid;
	static auto finished = jukebox::event::SongDownloadFinished::listen([](std::optional<jukebox::index::IndexSongMetadata*>, jukebox::Song* s) {
		jbdlDump(("download finished " + s->metadata()->uniqueID).c_str());
		ax::Director::getInstance()->getScheduler()->schedule([](float) { jbdlDump("1 s after the download"); }, &step, 0.f, 0, 1.f, false,
															   "jbdl_after");
	});
	static auto failed = jukebox::event::SongDownloadFailed::listen([](int, const std::string&, const std::string& e) { jbdlDump(("failed " + e).c_str()); });
	jukebox::initMod();
	ax::Director::getInstance()->getScheduler()->schedule([](float) {
		step++;
		auto& nm = jukebox::NongManager::get();
		if (!nm.getNongs(songID))
			(void)nm.initSongID(nullptr, songID, false);
		auto nongs = nm.getNongs(songID);
		if (step < 4 || jukebox::IndexManager::get().fetchingIndexes() || !nongs)
			return;
		if (uid.empty())
		{
			for (auto* s : nongs.value()->indexSongs())
				if (s->url.has_value())
				{
					uid = s->uniqueID;
					break;
				}
			if (uid.empty())
			{
				if (step == 40)
					jbdlDump(fmt::format("no hosted index song ({} index songs)", nongs.value()->indexSongs().size()).c_str());
				return;
			}
			jukebox::NongDropdownLayer::create({songID}, nullptr, songID, std::nullopt)->show();
			ax::Director::getInstance()->getScheduler()->schedule([](float) {
				jbdlDump(("before download of " + uid).c_str());
				jukebox::event::StartDownload::send(songID, uid);
			}, &uid, 0.f, 0, 1.f, false, "jbdl_start");
		}
		if (step == 80)
		{
			// reopen: a fresh popup over the current one
			jukebox::NongDropdownLayer::create({songID}, nullptr, songID, std::nullopt)->show();
			ax::Director::getInstance()->getScheduler()->schedule([](float) { jbdlDump("reopened"); }, &songID, 0.f, 0, 1.f, false, "jbdl_reopen");
		}
	}, &songID, 0.5f, false, "jbdl_poll");
}
