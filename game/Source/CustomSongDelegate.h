#pragma once

#include <string>

namespace gdobj
{
	struct GDLevelSettings;
}
class MusicBrowser;

// GD CustomSongDelegate: who owns the song a CustomSongWidget / CustomSongLayer selects
class CustomSongDelegate
{
public:
	virtual ~CustomSongDelegate() = default;
	virtual void songIDChanged(int songID) {}
	virtual int getActiveSongID() { return 0; }
	virtual std::string getSongFileName() { return ""; }
	// the editor's level settings (non-null = CustomSongLayer shows Create Lines and the song options)
	virtual gdobj::GDLevelSettings* getLevelSettings() { return nullptr; }
};

// GD MusicBrowserDelegate
class MusicBrowserDelegate
{
public:
	virtual ~MusicBrowserDelegate() = default;
	virtual void musicBrowserClosed(MusicBrowser* browser) {}
};
