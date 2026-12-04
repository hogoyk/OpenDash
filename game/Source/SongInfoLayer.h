#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "PopupLayer.h"
#include "MusicDownloadManager.h"

class GDMenu;

// GD 2.2091 SongInfoLayer (Android init 0x9044e0): title, artist, song / artist link buttons, NCS / Chompo logo and,
// for a custom song, the Menu / Practice music toggles and "SongID: <id>". Not ported: BPM, song usage, tag line.
class SongInfoLayer : public PopupLayer
{
public:
	// main-level / official soundtrack id (LevelTools)
	static SongInfoLayer* create(int soundtrackID);
	// a custom song (CustomSongWidget's More button)
	static SongInfoLayer* create(const SongInfo& song);
	static SongInfoLayer* create(const std::string& title, const std::string& artist, const std::vector<GJLinkObject>& songLinks,
								 const std::vector<GJLinkObject>& artistLinks, int songID, int nongType);

private:
	bool init(const std::string& title, const std::string& artist, const std::vector<GJLinkObject>& songLinks,
			  const std::vector<GJLinkObject>& artistLinks, int songID, int nongType);
	void addLinkRows(const std::vector<GJLinkObject>& links, float y, int rows);
	void onMenuMusic();
	void onPracticeMusic();

	GDMenu* _menu = nullptr;            // +0x228
	std::string _title, _artist;        // +0x298 / +0x2b0
	int _songID = 0;                    // +0x2c8
	std::vector<std::string> _linkURLs; // +0x2d0 (a link button's tag is its index)
};
