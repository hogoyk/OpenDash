#pragma once

// jukebox/ui/nong_add_popup.hpp/.cpp: "Add Song" / edit (Popup 320 x 240), Local / Hosted / YouTube switch.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "widgets/Widgets.h"
#include "jukebox/Nong.h"

class ButtonSprite;

namespace jukebox
{

class NongAddPopup : public widgets::Popup
{
public:
	static NongAddPopup* create(int songID, std::optional<Song*> nong = std::nullopt);

protected:
	enum class SongType { LOCAL, YOUTUBE, HOSTED };

	bool init(int songID, std::optional<Song*> replacedNong);
	void onFileOpen(std::optional<std::string> error, std::optional<std::string> path);
	void setSongType(SongType type, bool memorizePrevious);
	void onSwitchToLocal();
	void onSwitchToYT();
	void onSwitchToHosted();
	ax::Vec2 getPopupSize() const { return {320.f, 240.f}; }
	void openFile();
	void addSong();
	void onPaste();
	Result<> addLocalSong(const std::string& songName, const std::string& artistName, std::optional<std::string> levelName, int offset);
	Result<> addYTSong(const std::string& songName, const std::string& artistName, std::optional<std::string> levelName, int offset);
	Result<> addHostedSong(const std::string& songName, const std::string& artistName, std::optional<std::string> levelName, int offset);
	void onPublish();

	int m_songID = 0;
	std::vector<std::string> m_publishableIndexes;
	std::string m_memoizedLocalInput;
	std::string m_memoizedYoutubeInput;
	std::string m_memoizedHostedInput;
	std::optional<std::filesystem::path> m_localPath;

	ax::Node* m_container = nullptr;
	widgets::TextInput* m_songNameInput = nullptr;
	widgets::TextInput* m_artistNameInput = nullptr;
	widgets::TextInput* m_levelNameInput = nullptr;
	widgets::TextInput* m_startOffsetInput = nullptr;

	ax::Menu* m_switchMenu = nullptr;
	ButtonSprite* m_switchLocalSpr = nullptr;
	MenuItemSpriteExtra* m_switchLocalButton = nullptr;
	ButtonSprite* m_switchYTSpr = nullptr;
	MenuItemSpriteExtra* m_switchYTButton = nullptr;
	ButtonSprite* m_switchHostedSpr = nullptr;
	MenuItemSpriteExtra* m_switchHostedButton = nullptr;

	ax::Node* m_specialInfoNode = nullptr;
	widgets::TextInput* m_specialInput = nullptr;
	ax::Menu* m_localSongMenu = nullptr;
	MenuItemSpriteExtra* m_localSongButton = nullptr;
	MenuItemSpriteExtra* m_localSongPasteButton = nullptr;

	ax::Menu* m_addSongMenu = nullptr;
	MenuItemSpriteExtra* m_addSongButton = nullptr;
	MenuItemSpriteExtra* m_publishSongButton = nullptr;

	SongType m_songType = SongType::LOCAL;
	std::optional<Song*> m_replacedNong;
};

}  // namespace jukebox
