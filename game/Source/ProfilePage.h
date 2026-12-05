#pragma once

#include "PopupLayer.h"
#include "GJUserScore.h"
#include "GJSocialManager.h"
#include "GameLevelManager.h"

#include <vector>

class LoadingCircle;
class GDMenu;
namespace ax { class Sprite; }
class MenuItemSpriteExtra;

namespace ax
{
	class Node;
	class Label;
	class Menu;
	class MenuItem;
}

// GD ProfilePage (2.209 RVA 0x54ca10 create, 0x54cc20 init, 0x54ee10 loadPageFromUserInfo)
class ProfilePage : public PopupLayer, public GJSocialManager::UserInfoDelegate, public GJSocialManager::UploadActionDelegate,
	public GameLevelManager::CommentDelegate, public GameLevelManager::CommentUploadDelegate, public GJSocialManager::FollowDelegate
{
public:
	~ProfilePage() override;

	// smoke screens only: canned pages must not be replaced by the server's answer
	static inline bool smokeNoRequest = false;

	// ProfilePage::create(int accountID, bool ownProfile): ownProfile = the logged-in account's own page
	static ProfilePage* create(int accountID, bool ownProfile);

	bool init(int accountID, bool ownProfile);   // GD ProfilePage::init (2.2081 0x3be840)

	int accountID() const { return _accountID; }
	bool isOwnProfile() const { return _ownProfile; }

	// ProfilePage::onClose (0x5551f0) / keyBackClicked (0x555280): close the popup
	void onClose();

	// ProfilePage::onUpdate (0x54df70): refresh button ("GJ_updateBtn_001")
	void onUpdate(ax::Node* sender);

	// ProfilePage::onStatInfo (0x552000): tag 1 stars, 2 moons, 3 demons, 4 followers (the stat icon tags)
	void onStatInfo(ax::Node* sender);

	// ProfilePage::onInfo (0x552550): the (i) button
	void onInfo(ax::Node* sender);

	// GD ProfilePage::loadPageFromUserInfo; the page's score is _userScore (GD's m_score), set by the caller
	void loadPageFromUserInfo(GJUserScore* userScore);

	// GJSocialManager::UserInfoDelegate (ProfilePage::getUserInfoFinished 0x5554b0)
	void getUserInfoFinished(GJUserScore* user) override;
	void getUserInfoFailed(int accountID) override;
	void userInfoChanged(GJUserScore* user) override;
	// GJSocialManager::UploadActionDelegate (ProfilePage::uploadActionFinished 0x554f40 / uploadActionFailed 0x555140)
	void uploadActionFinished(int id, int type) override;
	void uploadActionFailed(int id, int type) override;

	// 0x557a60: follow / unfollow, with the account gate; FollowDelegate 0x557cd0 / 0x558510
	void onFollow(ax::Node* sender);
	void followFinished(int accountID, bool follow) override;
	void followFailed(int accountID, bool follow) override;
	// FUN_140552dc0: "send messages" -> NewThreadPopup::openDirectMessage
	void onMessages(ax::Node* sender);
	// FUN_140553690 / FUN_140553900: block / unblock confirm dialogs
	void onBlock(ax::Node* sender);
	void onUnblock(ax::Node* sender);
	// FUN_1405530f0 (friend button: friend state 1 = remove, 3 / 4 = pending)
	void onFriendAction(ax::Node* sender);
	// FUN_140555290: "Unfriend" confirm
	void onRemoveFriend();

	// GameLevelManager::CommentDelegate / CommentUploadDelegate (ProfilePage::loadCommentsFinished 0x5566a0)
	void loadCommentsFinished(const GameLevelManager::CommentResult& result, const std::string& key) override;
	void loadCommentsFailed(const std::string& key) override;
	void commentUploadFinished(int id) override;
	void commentUploadFailed(int id, GameLevelManager::CommentError error) override;
	void commentDeleteFailed(int id, int commentID) override;

private:
	void addActionButtons(const GJUserScore& score);   // FUN_14054e6d0 (the friend / message / block / report row)
	void setFollowVisual(bool following);
	std::string nameOrDash() const;
	void showParentalControls();     // FUN_14054dd00: "Disabled by\nParental Controls"
	void requestUserInfo();          // getGJUserInfo20 (GameLevelManager::getGJUserInfo)
	void onUserInfoFailed();         // ProfilePage::getUserInfoFailed (0x555fe0)
	void addStatRow(const GJUserScore& score);
	void addIconRow(const GJUserScore& score);
	// the rest of loadPageFromUserInfo (2.209 0x54ee10), in GD's order
	void addSocialButtons(const GJUserScore& score);          // 0x550017-0x550407: one link icon or "My Socials"
	void addCommentHistoryButton(const GJUserScore& score);   // 0x55040d: btn_chatHistory_001
	void addRankAndBadge(const GJUserScore& score);           // 0x55069c: rank icon + text, mod badge button
	void addInfoAndCopyName();                                // 0x550d45: (i) button, invisible copy-name button
	void addProfileLinks();                                   // 0x551034: my levels / my lists (other users)
	void addOwnButtons(const GJUserScore& score);             // 0x551516: messages / friends / requests / ...
	void placeInMenu(ax::Node* item, const ax::Vec2& layerPos);   // GD: menu->convertToNodeSpace(layer->toWorld(p))
	void trackPageNode(ax::Node* node);                       // GD m_pageNodes (+0x348): removed on every reload
	void onSocial(ax::Node* sender);                          // FUN_140555790: open the link of tag 0..4
	void onMySocials();                                       // FUN_140555810: MyStuffPopup
	void onModBadge();                                        // FUN_140552a00: advisor / moderator info
	void onCommentHistory();                                  // ProfilePage::onCommentHistory
	void onCopyName();                                        // ProfilePage::onCopyName 0x552320
	void onMyLevels();                                        // 0x552ad0
	void onMyLists();                                         // 0x552c50
	void onPostComment();                                     // ProfilePage::onComment 0x552f10
	// posts browser (ProfilePage::setupCommentsBrowser 0x5564f0)
	void setupCommentsBrowser(const std::vector<GJComment>* comments);
	void loadPage(int page);
	void updatePageArrows();

	int _accountID = 0;
	bool _ownProfile = false;
	GJUserScore* _userScore = nullptr;     // GD m_userScore (+0x2d8)

	LoadingCircle* _loading = nullptr;     // +0x368
	ax::Label* _errorMsg = nullptr;        // +0x2e0 "Something went wrong..."
	ax::Label* _nameLabel = nullptr;       // +0x310
	ax::Node* _statRow = nullptr;          // the stats row node (this_01 in loadPageFromUserInfo, y = H/2 + 85)
	GDMenu* _buttonMenu = nullptr;         // +0x220 (CCMenu): close, arrows, follow, update, info buttons
	MenuItemSpriteExtra* _heartBtn = nullptr;     // m_followBtn: followBtnOn / Off_001
	MenuItemSpriteExtra* _updateBtn = nullptr;    // +0x348 GJ_updateBtn_001
	ax::Node* _iconRow = nullptr;          // SimplePlayer row
	ax::Sprite* _heartSprite = nullptr;    // the follow button's sprite, swapped by setFollowVisual
	ax::Sprite* _followTxt = nullptr;      // GJ_followTxt_001, created only when not following at init
	std::vector<ax::Node*> _actionItems;   // the friend / message / block / report buttons (GD m_buttons +0x348)
	std::vector<ax::Node*> _pageNodes;     // everything loadPageFromUserInfo adds (GD +0x348, cleared on reload)
	MenuItemSpriteExtra* _prevBtn = nullptr;   // +0x2a0 comment arrows
	MenuItemSpriteExtra* _nextBtn = nullptr;
	ax::Node* _postsList = nullptr;        // GJCommentListLayer (+0x328)
	std::string _commentKey;               // a_<accountID>_<page>
	int _page = 0;
	int _total = 0, _offset = 0, _count = 0;   // page info (total / offset / count)
	MenuItemSpriteExtra* _nameCopyBtn = nullptr;

};
