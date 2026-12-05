#pragma once

#include <string>

#include "EmotePickerPopup.h"
#include "GJSocialManager.h"
#include "GameLevelManager.h"
#include "PopupLayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"

class GDTextInput;
class MenuItemSpriteExtra;

// GD 2.2091 ShareCommentLayer (create 0x62dc40, init 0x62de70). type (+0x2b8): 0 level comment, 1 account post, 2 friend request
// message; 3 (multiplayer comment), 4 / 5 / 9 (delegate text) and 6 / 7 / 8 (comment cTypes) are not ported: nothing opens them.
// id: levelID (type 0) or accountID; extra: the caller's level / user name (+0x2a0).
class ShareCommentLayer : public PopupLayer, public GJSocialManager::UploadActionDelegate,
                                       public GameLevelManager::CommentUploadDelegate, public EmotePickerDelegate
{
public:
	~ShareCommentLayer() override;
	static ShareCommentLayer* create(const std::string& title, int charLimit, int type, int id,
	                                 const std::string& extra);
	bool init(const std::string& title, int charLimit, int type, int id, const std::string& extra);

	// GJSocialManager::UploadActionDelegate (GD uploadActionFinished 0x62c2c0 / uploadActionFailed 0x62c350)
	void uploadActionFinished(int id, int type) override;
	void uploadActionFailed(int id, int type) override;

	// GameLevelManager::CommentUploadDelegate (level comment / account post)
	void commentUploadFinished(int id) override;
	void commentUploadFailed(int id, GameLevelManager::CommentError error) override;
	void commentDeleteFailed(int id, int page) override;

	// EmotePickerDelegate: inserts ":name:" into the text (GD emote button -> EmotePickerPopup)
	void emotePicked(EmotePickerPopup* picker, const EmoteInfo* info) override;
	void emotePickerClosed(EmotePickerPopup* picker) override;

	// ProfilePage 0x556e40 on a user whose key 19 != 2: the input, the emote button and the count hide and `text`
	// (TextArea, chatFont, width ((input width - 40) * 1.1) / 0.8, scale 0.8) sits where the input was, z 2
	void showNoMessageNotice(const std::string& text);

	int charLimit = 0;   // GD +0x2b0
	int type = 0;        // GD +0x2b8
	int targetID = 0;    // GD +0x2b4
	bool percent = false;// GD +0x331: percent toggle on
	int percentValue = 0;// GD +0x334: the percent sent with a level comment (set by the caller)

private:
	void onShare(ax::Node* sender);    // 0x62b6d0
	void onClear(ax::Node* sender);    // 0x62b560
	void onClose(ax::Node* sender);    // 0x62bc80
	void onEmote(ax::Node* sender);    // emote button -> EmotePickerPopup
	void updateDescText();             // 0x62c040: remaining characters "%i"
	void updatePercentLabel();         // 0x62b5f0: "%i%%"
	void textChanged(GDTextInput* input);      // 0x62bea0
	void textInputClosed(GDTextInput* input);  // 0x62bd40
	void finishSending();
	void sendFailed();

	GDTextInput* _input = nullptr;
	ax::Label* _descText = nullptr;
	ax::Label* _percentLabel = nullptr;
	ax::Menu* _buttonMenu = nullptr;
	std::string _extra;
	bool _emoteMode = false;                      // GD +700: modes in bitmask 0x2df (emote button, emote-aware length)
	MenuItemSpriteExtra* _emoteItem = nullptr;    // GD +0x2c8
	EmotePickerPopup* _picker = nullptr;          // GD +0x2d0
	bool _sending = false;
	int _uploadID = 0;
};
