#include "jukebox/JBHooks.h"

#include <fmt/format.h>

#include "AlertLayer.h"
#include "GJGameLevel.h"
#include "jukebox/IndexManager.h"
#include "jukebox/JBSettings.h"
#include "jukebox/NongManager.h"

namespace jukebox
{

bool g_disableTitleOverride = false;

void initMod()
{
	static bool done = false;
	if (done)
		return;
	done = true;
	IndexManager::get().init();
	NongManager::get().init();
}

void onMenuLayerInit(ax::Node* menuLayer)
{
	if (auto failed = Settings::get().getSaved("failed-load", false); !failed.is_boolean() || !failed.get<bool>())
		return;
	Settings::get().setSaved("failed-load", false);
	const std::string content = fmt::format(
		"Jukebox <cr>couldn't load nong_data.json</c>. This means that none of your saved songs have been loaded. Please check "
		"<cb>{}</c> for any created backups and report this to me on my Discord (fleeym)",
		pathToString(Settings::get().saveDir() / "backups"));
	auto popup = AlertLayer::create("Jukebox", content, "Ok", nullptr);
	popup->_scene = menuLayer;
	popup->show();
}

void onLevelInfoLayerInit(ax::Node* levelInfoLayer)
{
	const auto show = Settings::get().getSaved("show-tutorial", true);
	if (!show.is_boolean() || !show.get<bool>())
		return;
	Settings::get().setSaved("show-tutorial", false);
	auto popup = AlertLayer::create("Jukebox",
									"Thank you for using <co>Jukebox</c>! To begin swapping songs, click on the <cr>disc icon above the song name</c>!",
									"Ok", nullptr);
	popup->_scene = levelInfoLayer;
	popup->show();
}

std::optional<std::string> nongSongNameForLevel(const GJGameLevel* level)
{
	int id = level->_songID;
	if (level->_songID == 0)
		id = (-level->_officialSongID) - 1;
	auto opt = NongManager::get().getNongs(id);
	if (!opt.has_value())
		return std::nullopt;
	return opt.value()->active()->metadata()->name;
}

int startOffsetMsForSong(const std::string& path)
{
	return NongManager::get().startOffsetForPath(path);
}

}  // namespace jukebox
