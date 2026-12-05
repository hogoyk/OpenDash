#include "GameToolbox/enums.h"

#include "ProfilePage.h"

#include <MenuItemSpriteExtra.h>

#include "GameManager.h"
#include "axmol/ui/Scale9Sprite.h"
#include "ButtonSprite.h"
#include "axmol/2d/Menu.h"
#include "GDMenu.h"
#include "axmol/base/UTF8.h"
#include "axmol/base/Director.h"
#include "AlertLayer.h"
#include "LoadingCircle.h"
#include "SimplePlayer.h"
#include "GJUserScore.h"
#include "GJSocialManager.h"
#include "NewThreadPopup.h"
#include "OnlineUI.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/network/HttpClient.h"
#include "GameToolbox/log.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/platform/Application.h"
#include "axmol/platform/Device.h"
#include "axmol/ui/ListView.h"
#include "CommentCell.h"
#include "FRequestProfilePage.h"
#include "FriendsProfilePage.h"
#include "GJAccountSettingsLayer.h"
#include "GJItemIcon.h"
#include "ItemInfoPopup.h"
#include "GJSearchObject.h"
#include "LevelBrowserLayer.h"
#include "MessageThreadsPage.h"
#include "NotificationsPage.h"
#include "ProfilePopups.h"
#include "ProfilePopups2.h"
#include "ShareCommentLayer.h"
#include "TextAlertPopup.h"
#include "AchievementManager.h"
#include "FriendRequestPopup.h"
#include "GJFriendRequest.h"
#include "InboxNet.h"
#include "ReportPopup.h"

#include <vector>

USING_NS_AX;

namespace
{
	// GD's GameToolbox::pointsToString: thousands separators (the LevelInfoLayer::pointsToString rule)
	std::string pointsToString(int value)
	{
		if (value > -1000 && value < 1000)
			return std::to_string(value);
		std::string digits = std::to_string(value < 0 ? -(long long)value : (long long)value);
		std::string out;
		int n = 0;
		for (int i = (int)digits.size() - 1; i >= 0; --i)
		{
			out.insert(out.begin(), digits[i]);
			if (++n % 3 == 0 && i)
				out.insert(out.begin(), ',');
		}
		return value < 0 ? "-" + out : out;
	}

	// GD gameVariable keys the profile reads: "0218" hides the follow heart, "0219" = parental controls
	bool gameVar(const char* key)
	{
		return GameManager::getInstance()->getGameVariable(key);
	}
}

ProfilePage::~ProfilePage()
{
	// the social manager keeps raw delegate pointers: drop ours so it never calls a dead page
	auto social = GJSocialManager::getInstance();
	if (social->_userInfoDelegate == static_cast<GJSocialManager::UserInfoDelegate*>(this))
		social->_userInfoDelegate = nullptr;
	if (social->_uploadActionDelegate == static_cast<GJSocialManager::UploadActionDelegate*>(this))
		social->_uploadActionDelegate = nullptr;
	auto glm = GameLevelManager::getInstance();
	if (glm->_commentDelegate == static_cast<GameLevelManager::CommentDelegate*>(this))
		glm->_commentDelegate = nullptr;
	if (glm->_commentUploadDelegate == static_cast<GameLevelManager::CommentUploadDelegate*>(this))
		glm->_commentUploadDelegate = nullptr;
	if (social->_followDelegate == static_cast<GJSocialManager::FollowDelegate*>(this))
		social->_followDelegate = nullptr;
	delete _userScore;
}

std::string ProfilePage::nameOrDash() const
{
	return _userScore && !_userScore->_userName.empty() ? _userScore->_userName : std::string("-");
}

ProfilePage* ProfilePage::create(int accountID, bool ownProfile)
{
	ProfilePage* pRet = new ProfilePage();

	if (pRet && pRet->init(accountID, ownProfile))
	{
		pRet->autorelease();
		return pRet;
	}

	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// ProfilePage::init (2.209 RVA 0x54cc20); cx = W/2, cy = H/2, menu items placed with convertToNodeSpace as GD does
bool ProfilePage::init(int accountID, bool ownProfile)
{
	if (!PopupLayer::init()) return false;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;
	_accountID = accountID;
	_ownProfile = ownProfile;

	// GD: parental controls (gv "0219") replace the page with "Disabled by Parental Controls"
	if (gameVar("0219"))
	{
		showParentalControls();
		return true;
	}

	// GD sets both delegates in init
	auto social = GJSocialManager::getInstance();
	social->_userInfoDelegate = this;
	social->_uploadActionDelegate = this;
	GameLevelManager::getInstance()->_commentUploadDelegate = this;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({ 440.0f, 290.0f });
	bg->setPosition({ cx, cy });
	_mainLayer->addChild(bg, -1);

	// user name; GD's tryGetUsername fallback "-"
	_nameLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "-");
	_nameLabel->setPosition({ cx, (cy + 145.0f) - 20.0f });
	GameToolbox::limitLabelWidth(_nameLabel, 160.0f, 0.8f, 0.0f);
	_mainLayer->addChild(_nameLabel, 20);

	auto floorLine = Sprite::createWithSpriteFrameName("floorLine_001.png");
	floorLine->setScaleX(0.8f);
	floorLine->setOpacity(100);
	floorLine->setPosition(_nameLabel->getPosition() + Vec2(0.0f, -21.0f));
	floorLine->setBlendFunc(BlendFunc{ ax::rhi::BlendFactor::SRC_ALPHA, ax::rhi::BlendFactor::ONE });
	_mainLayer->addChild(floorLine, 0);

	// the comment area panels
	const Vec2 panelPos{ cx, cy + 40.0f };
	auto panel1 = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	panel1->setContentSize({ 400.0f, 45.0f });
	panel1->setColor(Color32(0xbf, 0x72, 0x3e, 255));
	panel1->setPosition(panelPos);
	_mainLayer->addChild(panel1, 1);
	auto panel2 = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_002.png"), Rect(0, 0, 80, 80));
	panel2->setContentSize({ 400.0f, 45.0f });
	panel2->setColor(Color32(0x82, 0x40, 0x20, 255));   // (130,64,32)
	panel2->setPosition(panelPos);
	_mainLayer->addChild(panel2, 1);

	// button menu (+0x220)
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"),
		[this](Node*) { onClose(); });
	closeBtn->setScaleMultiplier(1.6f);
	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition({ (cx - 220.0f) + 10.0f, (cy + 145.0f) - 10.0f });
	_buttonMenu->addChild(closeBtn);
	_mainLayer->addChild(_buttonMenu, 10);

	// comment-browser arrows, hidden until comments load
	auto prevSprite = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSprite->setScale(0.8f);
	// ProfilePage::onPrevPage / onNextPage: loadPage(page -/+ 1)
	_prevBtn = MenuItemSpriteExtra::create(prevSprite, [this](Node*) { loadPage(_page - 1); });
	_prevBtn->setScaleMultiplier(2.0f);
	_buttonMenu->addChild(_prevBtn);
	_prevBtn->setPosition(_buttonMenu->convertToNodeSpace({ cx - 195.0f, cy - 53.0f }));
	_prevBtn->setVisible(false);

	auto nextSprite = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSprite->setFlippedX(true);
	nextSprite->setScale(0.8f);
	_nextBtn = MenuItemSpriteExtra::create(nextSprite, [this](Node*) { loadPage(_page + 1); });
	_nextBtn->setScaleMultiplier(2.0f);
	_buttonMenu->addChild(_nextBtn);
	_nextBtn->setPosition(_buttonMenu->convertToNodeSpace({ cx + 195.0f, cy - 53.0f }));
	_nextBtn->setVisible(false);

	_errorMsg = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_errorMsg->setPosition({ cx, cy - 53.0f });
	_errorMsg->setScale(0.6f);
	_errorMsg->setVisible(false);
	_mainLayer->addChild(_errorMsg, 10);

	// follow button (init 0x5508f0; other people's pages, gv 0218 / 0219 hide it): followBtnOn / Off at 1.1, size mult 1.1
	const bool showHeart = !ownProfile && !gameVar("0218") && !gameVar("0219");
	if (showHeart)
	{
		const bool following = GJSocialManager::getInstance()->isFollowingUser(accountID);   // GameLevelManager::isFollowingUser
		auto heartSprite = Sprite::createWithSpriteFrameName(following ? "followBtnOn_001.png" : "followBtnOff_001.png");
		heartSprite->setScale(1.1f);
		_heartSprite = heartSprite;
		_heartBtn = MenuItemSpriteExtra::create(heartSprite, [this](Node* sender) { onFollow(sender); });
		_heartBtn->setSizeMult(1.1f);
		_buttonMenu->addChild(_heartBtn);
		const Vec2 heartWorld{ cx - 158.0f, cy - 123.0f };
		_heartBtn->setPosition(_buttonMenu->convertToNodeSpace(heartWorld));
		// GJ_followTxt only when not following and (gv 0235 "Hide Mod Buttons" or mod level 0); OpenDash has no mod level (0)
		if (!following)
		{
			_followTxt = Sprite::createWithSpriteFrameName("GJ_followTxt_001.png");
			_mainLayer->addChild(_followTxt, 2);
			_followTxt->setPosition(heartWorld + Vec2(48.0f, -2.0f));
		}
	}

	// LoadingCircle: the circle draws at the window centre, the node is moved by (0,-53)
	_loading = LoadingCircle::create();
	_loading->setPosition({ 0.0f, -53.0f });
	_mainLayer->addChild(_loading, 10);

	// refresh button, hidden while loading
	auto updateSprite = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	_updateBtn = MenuItemSpriteExtra::create(updateSprite, [this](Node* sender) { onUpdate(sender); });
	_updateBtn->setScaleMultiplier(1.5f);
	_buttonMenu->addChild(_updateBtn);
	_updateBtn->setPosition(_buttonMenu->convertToNodeSpace({ (cx - 220.0f) + 10.0f, (cy - 145.0f) + 10.0f + 1.0f }));
	_updateBtn->setVisible(false);

	requestUserInfo();
	return true;
}

// FUN_14054dd00 (2.209 0x54dd00): the parental-controls page
void ProfilePage::showParentalControls()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({ 260.0f, 110.0f });
	bg->setPosition({ cx, cy });
	_mainLayer->addChild(bg, -1);

	auto text = GameToolbox::createBMFont("Disabled by\nParental Controls", "goldFont.fnt", -1, TextHAlignment::CENTER);
	text->setScale(0.7f);
	text->setPosition({ cx, cy });
	_mainLayer->addChild(text, 10);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition({ (cx + 130.0f) - 10.0f, (cy + 55.0f) - 10.0f });
	_mainLayer->addChild(_buttonMenu, 10);
	auto closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), [this](Node*) { onClose(); });
	closeBtn->setScaleMultiplier(1.5f);
	_buttonMenu->addChild(closeBtn);
}

// GameLevelManager::getGJUserInfo (2.209 0x238350); answers come back to getUserInfoFinished / getUserInfoFailed
void ProfilePage::requestUserInfo()
{
	if (smokeNoRequest) return;
	GJSocialManager::getInstance()->getGJUserInfo(_accountID);
}

// GameLevelManager::onGetGJUserInfoCompleted -> ProfilePage delegate (slot +0): the page of this account only
void ProfilePage::getUserInfoFinished(GJUserScore* user)
{
	if (!user || user->_accountID != _accountID) return;
	delete _userScore;
	_userScore = new GJUserScore(*user);
	loadPageFromUserInfo(_userScore);
}

// the failure slot (+8) for this account
void ProfilePage::getUserInfoFailed(int accountID)
{
	if (accountID == _accountID) onUserInfoFailed();
}

// ProfilePage::userInfoChanged (0x559d80): reload; a blocked user (friend state 2) also loses the posts and the arrows
void ProfilePage::userInfoChanged(GJUserScore* user)
{
	if (!user || user->_accountID != _accountID) return;
	delete _userScore;
	_userScore = new GJUserScore(*user);
	loadPageFromUserInfo(_userScore);
	if (_userScore->_friendState == 2)
	{
		setupCommentsBrowser(nullptr);
		if (_prevBtn) _prevBtn->setVisible(false);
		if (_nextBtn) _nextBtn->setVisible(false);
	}
}

// ProfilePage::getUserInfoFailed (2.209 0x555fe0): loading off, error text on
void ProfilePage::onUserInfoFailed()
{
	_loading->setVisible(false);
	_errorMsg->setVisible(true);
}

// ProfilePage::loadPageFromUserInfo (0x552b60). Every node goes into
// m_pageNodes (+0x348) and is removed by the next load.
void ProfilePage::loadPageFromUserInfo(GJUserScore* userScore)
{
	const GJUserScore& score = *userScore;
	for (auto* n : _pageNodes) n->removeFromParent();
	_pageNodes.clear();
	_actionItems.clear();
	_statRow = nullptr;
	_iconRow = nullptr;
	_nameCopyBtn = nullptr;

	_nameLabel->setString(score._userName.empty() ? std::string("-") : score._userName);
	GameToolbox::limitLabelWidth(_nameLabel, 160.0f, 0.8f, 0.0f);
	_loading->setVisible(false);
	_errorMsg->setVisible(false);
	_updateBtn->setVisible(true);

	// friend state 2 (blocked): the heart and its text hide and only the action row (FUN_14054e6d0) is built
	const bool blocked = score._friendState == 2;
	if (_heartBtn) _heartBtn->setVisible(!blocked);
	if (_followTxt) _followTxt->setVisible(!blocked);
	if (blocked)
	{
		addActionButtons(score);
		return;
	}

	// 0x552b60: other user's page, logged in, gv 0241 -> the local following set takes the server's +0x318 and the
	// button follows it
	auto social = GJSocialManager::getInstance();
	if (!_ownProfile && GameToolbox::accountID() > 0 && gameVar("0241") && score._isFollowing != social->isFollowingUser(_accountID))
	{
		social->setFollowingLocal(_accountID, score._isFollowing);
		setFollowVisual(score._isFollowing);
	}

	addStatRow(score);
	addIconRow(score);
	addSocialButtons(score);
	addCommentHistoryButton(score);
	addRankAndBadge(score);
	addInfoAndCopyName();
	if (!_ownProfile)
	{
		addActionButtons(score);
		addProfileLinks();
	}
	else
		addOwnButtons(score);

	if (_commentKey.empty())
		loadPage(0);
}

void ProfilePage::trackPageNode(Node* node)
{
	if (node) _pageNodes.push_back(node);
}

// GD places menu items with menu->convertToNodeSpace(mainLayer->convertToWorldSpace(p))
void ProfilePage::placeInMenu(Node* item, const Vec2& layerPos)
{
	item->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(layerPos)));
}

// 0x550017-0x550407 (skipped under gv 0218 / 0219): one link = its icon + name, more = accountBtn_social_001 -> MyStuffPopup
void ProfilePage::addSocialButtons(const GJUserScore& score)
{
	if (gameVar("0218") || gameVar("0219")) return;
	const std::string* links[5] = { &score._youTube, &score._twitter, &score._twitch, &score._instagram, &score._tiktok };
	int count = 0, first = -1;
	for (int i = 0; i < 5; i++)
		if (!links[i]->empty()) { ++count; if (first < 0) first = i; }
	if (count == 0) return;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const Vec2 pos{ (winSize.width * 0.5f + 220.0f) - 22.0f, (winSize.height * 0.5f + 145.0f) - 22.0f };
	const char* text = "GJ_stuffTxt_001.png";
	MenuItemSpriteExtra* item = nullptr;
	if (count == 1)
	{
		static const char* icons[5] = { "gj_ytIcon_001.png", "gj_twIcon_001.png", "gj_twitchIcon_001.png",
			"gj_instaIcon_001.png", "gj_tiktokIcon_001.png" };
		item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName(icons[first]), [this](Node* s) { onSocial(s); });
		item->setTag(first);
		if (first == 0) text = "GJ_youtubeTxt_001.png";
		else if (first == 1) text = "GJ_twitterTxt_001.png";
		else if (first == 2) text = "GJ_twitchTxt_001.png";
	}
	else
		item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("accountBtn_social_001.png"), [this](Node*) { onMySocials(); });
	_buttonMenu->addChild(item);
	placeInMenu(item, pos);
	trackPageNode(item);

	auto txt = Sprite::createWithSpriteFrameName(text);
	_mainLayer->addChild(txt, 2);
	txt->setPosition(pos + Vec2(-60.0f, 0.0f));
	trackPageNode(txt);
}

// FUN_140555790: the social URL of the tag's link (FUN_14054c470) -> CCApplication::openURL
void ProfilePage::onSocial(Node* sender)
{
	if (!_userScore) return;
	const std::string url = MyStuffPopup::socialURL(*_userScore, sender->getTag());
	if (!url.empty()) Application::getInstance()->openURL(url);
}

// FUN_140555810: MyStuffPopup (FUN_140558ba0)
void ProfilePage::onMySocials()
{
	if (_userScore)
		if (auto popup = MyStuffPopup::create(*_userScore)) popup->show();
}

// 0x55040d: comment history button. Allowed = setting +0x1cc 0 (everyone) or 1 (friends) with friend state 1; also shown on
// the own page or for an elder moderator (GameManager +0x428 - +0x42c == 2, not tracked: 0)
void ProfilePage::addCommentHistoryButton(const GJUserScore& score)
{
	bool allowed = true;
	if (score._commentHistoryState == 2) allowed = false;
	else if (score._commentHistoryState == 1) allowed = score._friendState == 1;
	if (gameVar("0218") || gameVar("0219") || gameVar("0076") || gameVar("0075")) return;
	if (!allowed && !_ownProfile) return;
	const auto winSize = Director::getInstance()->getVisibleSize();
	auto item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("btn_chatHistory_001.png"), [this](Node*) { onCommentHistory(); });
	_buttonMenu->addChild(item);
	placeInMenu(item, { (winSize.width * 0.5f + 220.0f) - 22.0f, winSize.height * 0.5f - 10.0f });
	trackPageNode(item);
}

// 0x556ad0: InfoLayer::create(nullptr, score) with this page as its alert delegate; not ported (OpenDash's InfoLayer
// takes a level only)
void ProfilePage::onCommentHistory()
{
}

// 0x55069c: global rank (+0x2f4 > 0) icon + label; 0x5508fa: mod badge (+0x2f0 > 0) button left of the name
void ProfilePage::addRankAndBadge(const GJUserScore& score)
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const int rank = score._globalRank;
	if (rank > 0)
	{
		const char* icon = "rankIcon_all_001.png";
		if (rank == 1) icon = "rankIcon_1_001.png";
		else if (rank <= 10) icon = "rankIcon_top10_001.png";
		else if (rank <= 50) icon = "rankIcon_top50_001.png";
		else if (rank <= 100) icon = "rankIcon_top100_001.png";
		else if (rank <= 200) icon = "rankIcon_top200_001.png";
		else if (rank <= 500) icon = "rankIcon_top500_001.png";
		else if (rank <= 1000) icon = "rankIcon_top1000_001.png";
		else if (rank <= 5000) icon = "rankIcon_top2500_001.png";
		else if (rank <= 10000) icon = "rankIcon_top5000_001.png";
		else if (rank <= 50000) icon = "rankIcon_top10000_001.png";
		const Vec2 pos{ cx - 164.0f, cy + 123.0f };
		auto rankIcon = Sprite::createWithSpriteFrameName(icon);
		_mainLayer->addChild(rankIcon, 10);
		rankIcon->setPosition(pos);
		trackPageNode(rankIcon);
		auto rankTxt = Sprite::createWithSpriteFrameName("gj_globalRankTxt_001.png");
		_mainLayer->addChild(rankTxt, 10);
		rankTxt->setPosition(pos + Vec2(40.0f, 6.0f));
		trackPageNode(rankTxt);
		auto rankLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), std::to_string(rank));
		_mainLayer->addChild(rankLabel, 10);
		rankLabel->setPosition(pos + Vec2(40.0f, -6.0f));
		rankLabel->setScale(0.6f);
		trackPageNode(rankLabel);
	}
	if (score._modlevel > 0)
	{
		GameToolbox::limitLabelWidth(_nameLabel, 140.0f, 0.8f, 0.0f);
		const float nameW = _nameLabel->getContentSize().width * _nameLabel->getScale();
		const Vec2 pos = _nameLabel->getPosition() + Vec2(-(nameW * 0.5f) - 16.0f, -1.0f);
		const char* frame = score._modlevel == 3 ? "modBadge_03_001.png" : score._modlevel == 2 ? "modBadge_02_001.png" : "modBadge_01_001.png";
		auto badge = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName(frame), [this](Node*) { onModBadge(); });
		badge->setScaleMultiplier(1.1f);
		_buttonMenu->addChild(badge);
		placeInMenu(badge, pos);
		trackPageNode(badge);
	}
}

// FUN_140552a00: the badge's role text (mod level 1 Rating Advisor, 2 Moderator, 3 Leaderboard Moderator), 380 wide
void ProfilePage::onModBadge()
{
	if (!_userScore) return;
	const int level = _userScore->_modlevel;
	const char* title = "Rating Advisor";
	const char* text = "Advisors can <cy>suggest</c> levels for a rating, with a difficulty and a tier: <cg>Rate</c>, <cy>Feature</c>, <co>Epic</c>, <cp>Legendary</c> or <cl>Mythic</c>. Advisor votes also carry extra weight when deciding <cr>demon</c> difficulty.\n<cl>--------------------</c>\n<cy>Advisors cannot rate levels or moderate content.\nAll ratings are decided by RobTop.</c>";
	if (level == 2)
	{
		title = "Moderator";
		text = "Moderators can suggest levels for a rating, respond to in-game <cy>reports</c>, <cy>delete comments</c>, <cy>ban players</c> from posting, delete or relist <cy>levels</c>, unlock levels for updating, and add <cy>Newgrounds</c> artists.\n<cl>--------------------</c>\n<cy>Moderators cannot rate levels.\nAll ratings are decided by RobTop.</c>";
	}
	else if (level == 3)
	{
		title = "Leaderboard Moderator";
		text = "Leaderboard Moderators review player <cy>stats</c> and remove invalid scores from the <cy>leaderboards</c>.\n<cl>--------------------</c>\n<cy>Leaderboard Moderators can only manage the leaderboards.\nThey cannot rate levels or moderate content.</c>";
	}
	AlertLayer::create(title, text, "OK", 380.0f, nullptr)->show();
}

// 0x550d45: (i) info button next to the name + an invisible copy-name button over it
void ProfilePage::addInfoAndCopyName()
{
	const float s = _nameLabel->getScale();
	const Size cs = _nameLabel->getContentSize();
	auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.45f);
	auto info = MenuItemSpriteExtra::create(infoSpr, [this](Node* n) { onInfo(n); });
	info->setSizeMult(1.5f);
	_buttonMenu->addChild(info);
	placeInMenu(info, _nameLabel->getPosition() + Vec2(cs.width * 0.5f * s + 8.0f, cs.height * 0.5f * s - 5.0f));
	trackPageNode(info);

	auto square = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
	square->setScale(0.8f);
	square->setOpacity(0);
	_nameCopyBtn = MenuItemSpriteExtra::create(square, [this](Node*) { onCopyName(); });
	_nameCopyBtn->setScaleMultiplier(1.0f);
	_buttonMenu->addChild(_nameCopyBtn);
	placeInMenu(_nameCopyBtn, _nameLabel->getPosition() + Vec2(0.0f, -2.0f));
	trackPageNode(_nameCopyBtn);
}

// ProfilePage::onCopyName (0x552320)
void ProfilePage::onCopyName()
{
	if (!_userScore || _userScore->_userName.empty()) return;
	Device::setClipboardText(_userScore->_userName);
	if (auto popup = TextAlertPopup::create("Copied to clipboard", 0.5f, 0.6f, 150))
		addChild(popup, 100);
}

// 0x551034 (other users): my levels / my lists buttons; gv 0218 / 0219 / 0077 hide and disable them
void ProfilePage::addProfileLinks()
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const Vec2 levelsPos{ ((winSize.width * 0.5f + 220.0f) - 22.0f) - 1.0f, (winSize.height * 0.5f - 145.0f) + 22.0f };
	auto mk = [this](const char* frame, std::function<void(Node*)> cb) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		spr->setScale(0.75f);
		auto item = MenuItemSpriteExtra::create(spr, std::move(cb));
		item->setSizeMult(1.2f);
		_buttonMenu->addChild(item);
		trackPageNode(item);
		return item;
	};
	auto levels = mk("accountBtn_myLevels_001.png", [this](Node*) { onMyLevels(); });
	placeInMenu(levels, levelsPos);
	auto levelsTxt = Sprite::createWithSpriteFrameName("GJ_myLevelsTxt_001.png");
	_mainLayer->addChild(levelsTxt, 2);
	levelsTxt->setPosition(levelsPos + Vec2(0.0f, 26.0f));
	trackPageNode(levelsTxt);
	const Vec2 listsPos = levelsPos + Vec2(-42.0f, 0.0f);
	auto lists = mk("accountBtn_myLists_001.png", [this](Node*) { onMyLists(); });
	placeInMenu(lists, listsPos);
	auto listsTxt = Sprite::createWithSpriteFrameName("GJ_myListsTxt_001.png");
	_mainLayer->addChild(listsTxt, 2);
	listsTxt->setPosition(listsPos + Vec2(-46.0f, 0.0f));
	trackPageNode(listsTxt);
	if (gameVar("0218") || gameVar("0219") || gameVar("0077"))
	{
		for (Node* n : std::initializer_list<Node*>{ levels, levelsTxt, lists, listsTxt }) n->setVisible(false);
		levels->setEnabled(false);
		lists->setEnabled(false);
	}
}

// ProfilePage::onMyLevels (0x552ad0): other user = search type 5 with their userID, own page = type 98 (local levels)
void ProfilePage::onMyLevels()
{
	GJSearchObject* search = nullptr;
	if (!_ownProfile)
	{
		const int userID = _userScore && _userScore->_userID > 0 ? _userScore->_userID : 0;
		search = GJSearchObject::create(kGJSearchTypeUsersLevels, std::to_string(userID));
	}
	else
		search = GJSearchObject::create(kGJSearchTypeMyLevels);
	Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
}

// ProfilePage::onMyLists (0x552c50): list search type 5 with their accountID
void ProfilePage::onMyLists()
{
	if (_ownProfile) return;   // type 102 = the local (editor) lists: no list editor
	auto search = GJSearchObject::create(kGJSearchTypeUsersLevels, std::to_string(_accountID));
	search->_searchMode = 1;
	Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
}

// 0x551516 (own page): messages / friends / requests / notifications / settings buttons with d_ball counters (unless gv
// 0240), then the post button
void ProfilePage::addOwnButtons(const GJUserScore& score)
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const bool restricted = gameVar("0218") || gameVar("0219");
	std::vector<Node*> row;
	auto mk = [&](const char* frame, std::function<void(Node*)> cb) {
		auto item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName(frame), std::move(cb));
		item->setSizeMult(1.1f);
		_buttonMenu->addChild(item);
		row.push_back(item);
		trackPageNode(item);
		return item;
	};
	MenuItemSpriteExtra* messages = nullptr;
	MenuItemSpriteExtra* friends = nullptr;
	MenuItemSpriteExtra* requests = nullptr;
	if (!restricted && !gameVar("0243"))
		messages = mk("accountBtn_messages_001.png", [](Node*) { MessageThreadsPage::create()->show(); });
	friends = mk("accountBtn_friends_001.png", [](Node*) { FriendsProfilePage::create(0)->show(); });
	if (!restricted && !gameVar("0243"))
		requests = mk("accountBtn_requests_001.png", [this](Node*) { onClose(); FRequestProfilePage::create(0)->show(); });
	mk("accountBtn_notifications_001.png", [this](Node*) { onClose(); NotificationsPage::create()->show(); });
	if (!restricted)
		mk("accountBtn_settings_001.png", [this](Node*) { GJAccountSettingsLayer::create(_accountID)->show(); });
	OnlineUI::alignItemsHorisontally(row, 20.0f, _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(Vec2(cx, (cy - 145.0f) + 10.0f))));

	if (!gameVar("0240"))
	{
		auto counter = [](MenuItemSpriteExtra* btn, int value) {
			if (!btn || value <= 0) return;
			auto ball = Sprite::createWithSpriteFrameName("d_ball_01_001.png");
			auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), std::to_string(value));
			GameToolbox::limitLabelWidth(label, 28.0f, 0.8f, 0.0f);
			ball->addChild(label);
			label->setPosition(Vec2(ball->getContentSize().width * 0.5f + (value == 1 ? -0.5f : 0.0f), ball->getContentSize().height * 0.5f + 1.0f));
			ball->setScale(0.6f);
			btn->addChild(ball, 1);
			ball->setPosition({ 38.0f, 38.0f });
		};
		counter(messages, score._messages);
		counter(friends, score._newFriends);
		counter(requests, score._friendRequests);
	}

	auto post = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_chatBtn_001.png"), [this](Node*) { onPostComment(); });
	post->setSizeMult(1.5f);
	_buttonMenu->addChild(post);
	placeInMenu(post, { (cx + 220.0f) - 10.0f, ((cy - 145.0f) + 10.0f) + 1.0f });
	trackPageNode(post);
	if (restricted || gameVar("0076")) post->setEnabled(false);
}

// ProfilePage::onComment (0x552f10): "acc_comment" 15 s timer, else ShareCommentLayer (type 1 = account post)
void ProfilePage::onPostComment()
{
	auto glm = GameLevelManager::getInstance();
	const int left = glm->getTimeLeft("acc_comment", 15.0f);
	if (left > 0 && left - 1 < 15)
	{
		AlertLayer::create("Too fast", fmt::format("Please wait {} seconds before posting a new update!", left), "OK", 300.0f, nullptr)->show();
		return;
	}
	ShareCommentLayer::create("Post Update", 0x8c, 1, 0, "")->show();
}

// ProfilePage::setupCommentsBrowser (0x5564f0)
void ProfilePage::setupCommentsBrowser(const std::vector<GJComment>* comments)
{
	if (_postsList) _postsList->removeFromParent();
	_postsList = nullptr;
	const Size win = Director::getInstance()->getVisibleSize();
	ui::ListView* view = nullptr;
	if (comments)
	{
		view = ui::ListView::create();
		view->setDirection(ui::ScrollView::Direction::VERTICAL);
		view->setBounceEnabled(comments->size() * 90.0f > 100.0f);
		view->setScrollBarEnabled(false);
		view->setClippingEnabled(true);
		view->setClippingType(ui::Layout::ClippingType::SCISSOR);
		view->setContentSize({ 340.0f, 100.0f });
		int row = 0;
		for (const auto& c : *comments)
		{
			CommentCell::Options opts;
			opts.isAccountPost = true;
			opts.ownerAccountID = _accountID;
			opts.row = row++;
			view->pushBackCustomItem(CommentCell::create(c, opts, 340.0f));
		}
	}
	_postsList = CommentCell::createListLayer(view, { 191, 114, 62, 255 }, 340.0f, 100.0f);
	_mainLayer->addChild(_postsList);
	_postsList->setPosition({ (win.width - 340.0f) * 0.5f, (win.height - 100.0f) * 0.5f - 53.0f });
}

// ProfilePage::loadPage (0x5561f0): key a_<accountID>_<page>; the stored result shown at once, else getAccountComments
void ProfilePage::loadPage(int page)
{
	page = std::max(0, page);
	auto glm = GameLevelManager::getInstance();
	_commentKey = GameLevelManager::getAccountCommentKey(_accountID, page);
	_page = page;
	_loading->setVisible(true);
	_prevBtn->setVisible(page > 0);
	_nextBtn->setVisible(glm->getStoredLevelComments(GameLevelManager::getAccountCommentKey(_accountID, page + 1)) != nullptr);
	if (auto stored = glm->getStoredLevelComments(_commentKey))
	{
		loadCommentsFinished(*stored, _commentKey);
		return;
	}
	setupCommentsBrowser(nullptr);
	glm->_commentDelegate = this;
	glm->getAccountComments(_accountID, page, _total);
}

// ProfilePage::updatePageArrows: prev when offset != 0, next when offset + count < total
void ProfilePage::updatePageArrows()
{
	_prevBtn->setVisible(_offset != 0);
	_nextBtn->setVisible(_offset + _count < _total);
}

void ProfilePage::loadCommentsFinished(const GameLevelManager::CommentResult& result, const std::string& key)
{
	if (key != _commentKey) return;
	_total = result.page.total;
	_offset = result.page.offset;
	_count = result.page.count;
	updatePageArrows();
	setupCommentsBrowser(&result.comments);
	_loading->setVisible(false);
}

void ProfilePage::loadCommentsFailed(const std::string& key)
{
	if (key != _commentKey) return;
	_loading->setVisible(false);
	setupCommentsBrowser(nullptr);
}

// ProfilePage::commentUploadFinished (0x55a6f0): the logged-in account's post -> total reset, page 0 reloaded
void ProfilePage::commentUploadFinished(int id)
{
	if (id != GameToolbox::accountID()) return;
	_total = 0;
	GameLevelManager::getInstance()->resetCommentTimersForAccountID(_accountID);
	_commentKey.clear();
	loadPage(0);
}

// ProfilePage::commentUploadFailed (0x55a740): the logged-in account's post, code -1 only
void ProfilePage::commentUploadFailed(int id, GameLevelManager::CommentError error)
{
	if (id != GameToolbox::accountID() || error != GameLevelManager::CommentError::Failed) return;
	AlertLayer::create("Failed", "Comment upload failed. Please try again later.", "OK", 250.0f, nullptr)->show();
}

// ProfilePage::commentDeleteFailed (0x55a880): the alert, then the stored comment's m_commentDeleted is cleared and the
// current page reloads
void ProfilePage::commentDeleteFailed(int id, int commentID)
{
	if (id != GameToolbox::accountID()) return;
	AlertLayer::create("Failed", "Comment delete failed. Please try again later.", "OK", 250.0f, nullptr)->show();
	auto stored = const_cast<GameLevelManager::CommentResult*>(GameLevelManager::getInstance()->getStoredLevelComments(_commentKey));
	if (!stored) return;
	for (auto& c : stored->comments)
	{
		if (c.commentID != commentID) continue;
		c.commentDeleted = false;
		loadPage(_page);
		return;
	}
}

// 0x5523c0: the friend / message / block / report row of another user's page, centred 12 apart at (cx, cy - 123). The
// viewer's moderator badge button (GameManager +0x428 mod level, gv 0235) is not ported: OpenDash has no mod level (0).
void ProfilePage::addActionButtons(const GJUserScore& score)
{
	for (auto* item : _actionItems) item->removeFromParent();
	_actionItems.clear();

	// own page (or the logged-in account's own page): no row
	if (_ownProfile || GameToolbox::accountID() == _accountID)
		return;

	auto addBtn = [this](Sprite* spr, std::function<void(Node*)> cb) {
		auto item = MenuItemSpriteExtra::create(spr, std::move(cb));
		item->setSizeMult(1.2f);
		_buttonMenu->addChild(item);
		_actionItems.push_back(item);
	};
	auto frame075 = [](const char* frame) {
		auto spr = Sprite::createWithSpriteFrameName(frame);
		spr->setScale(0.75f);
		return spr;
	};

	auto blockedSpr = frame075("accountBtn_blocked_001.png");
	bool addBlock = true;
	if (score._friendState == 2)
	{
		// key 71 (score +0x31a) set skips the unblock button and offers block instead; OpenDash does not parse key 71
		addBtn(frame075("accountBtn_unblock_001.png"), [this](Node* s) { onUnblock(s); });
		addBlock = false;
	}
	else
	{
		// gv 0218 / 0219 / 0243 hide messages and friend
		const bool allowed = !(gameVar("0218") || gameVar("0219") || gameVar("0243"));
		// message state 1 (friends only) without friendship needs mod level 1 / 2 (0 here)
		if (score._messageState != 2 && !(score._messageState == 1 && score._friendState != 1) && allowed)
			addBtn(frame075("accountBtn_messages_001.png"), [this](Node* s) { onMessages(s); });

		if ((score._friendsState != 1 || score._friendState != 0) && allowed)
		{
			const char* frame = "accountBtn_requests_001.png";
			if (score._friendState == 1) frame = "accountBtn_removeFriend_001.png";
			else if (score._friendState == 3) frame = "accountBtn_pendingRequest_001.png";
			else if (score._friendState == 4) frame = "accountBtn_pending_001.png";
			addBtn(frame075(frame), [this](Node* s) { onFriendAction(s); });
		}
	}
	if (addBlock && score._modlevel != 1 && score._modlevel != 2)
		addBtn(blockedSpr, [this](Node* s) { onBlock(s); });

	// report (0x557840 -> 0xbf270): GJ_reportBtn scaled to 0.75 of the blocked button's height
	auto reportSpr = Sprite::createWithSpriteFrameName("GJ_reportBtn_001.png");
	reportSpr->setScale((blockedSpr->getContentSize().height * 0.75f) / reportSpr->getContentSize().height);
	addBtn(reportSpr, [this](Node*) {
		if (!_userScore || _userScore->_accountID <= 0) return;
		// a user report: type 0, the accountID, the name, the default reasons
		ReportInfo info;
		info.type = 0;
		info.targetID = _userScore->_accountID;
		info.nameA = _userScore->_userName;
		info.reasons = ReportPopup::reasonsForType(0);
		if (auto popup = ReportPopup::create(info)) popup->show();
	});

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;
	const Vec2 origin = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(Vec2(cx, cy - 123.0f)));
	std::vector<ax::Node*> items(_actionItems.begin(), _actionItems.end());
	OnlineUI::alignItemsHorisontally(items, 12.0f, origin);
}

// 0x557c50: the follow button's sprite frame (the text is left as it is)
void ProfilePage::setFollowVisual(bool following)
{
	if (_heartSprite) _heartSprite->setSpriteFrame(following ? "followBtnOn_001.png" : "followBtnOff_001.png");
}

// the follow button (0x557a60): needs an account; once the request starts the button shows the new state
void ProfilePage::onFollow(Node*)
{
	if (GameToolbox::accountID() <= 0)
	{
		AlertLayer::create("Follow", "You need an <cg>account</c> to follow this user.", "OK", 250.0f, nullptr)->show();
		return;
	}
	auto social = GJSocialManager::getInstance();
	const bool following = social->isFollowingUser(_accountID);
	social->_followDelegate = this;
	if (social->followUser(_accountID, !following))
		setFollowVisual(!following);
}

// FollowDelegate success (0x557cd0): the followCreator achievements (1 / 10 / 25 / 50 followed), then on this page the
// score's follow flag and follower count, a reload and the "Following" / "Unfollowed" toast
void ProfilePage::followFinished(int accountID, bool follow)
{
	if (follow)
	{
		const float n = (float)GJSocialManager::getInstance()->followingCount();
		if (AchievementManager::percentForAchievement("geometry.ach.followCreator") < 100)
		{
			AchievementManager::completedAchievement("geometry.ach.followCreator");
			AchievementManager::reportAchievementWithID("geometry.ach.followCreator", 100);
		}
		const std::pair<const char*, float> steps[] = {
			{"geometry.ach.followCreator02", 10.f}, {"geometry.ach.followCreator03", 25.f}, {"geometry.ach.followCreator04", 50.f}};
		for (const auto& [id, need] : steps)
		{
			const int percent = (int)std::floor((n / need) * 100.f);
			if (AchievementManager::percentForAchievement(id) < 100)
			{
				if (percent >= 100) AchievementManager::completedAchievement(id);
				AchievementManager::reportAchievementWithID(id, percent);
			}
		}
	}
	if (accountID != _accountID || !_userScore) return;
	_userScore->_isFollowing = follow;
	_userScore->_followers = std::max(0, _userScore->_followers + (follow ? 1 : -1));
	loadPageFromUserInfo(_userScore);
	addChild(TextAlertPopup::create(follow ? "Following" : "Unfollowed", 0.5f, 0.6f, 150, ""), 100);
}

// FollowDelegate failure (0x558510): the button goes back; "Error" unless GD's global error notice (byte 0x9097d9) is
// up, which OpenDash does not have
void ProfilePage::followFailed(int accountID, bool follow)
{
	if (accountID != _accountID) return;
	setFollowVisual(!follow);
	AlertLayer::create("Error", "Something went wrong, please try again later.", "OK", 250.0f, nullptr)->show();
}

// FUN_140552dc0 (2.209 0x552dc0): "send messages" needs an account, otherwise the direct-message popup
void ProfilePage::onMessages(Node*)
{
	if (GameToolbox::accountID() <= 0)
	{
		GJSocialManager::showAccountRequiredAlert("send <cg>messages</c>");
		return;
	}
	NewThreadPopup::openDirectMessage(_accountID, _userScore ? _userScore->_userName : std::string());
}

// FUN_140553690 (2.209 0x553690): the block confirm ("Confirm Block", Back / Block, 380 wide)
void ProfilePage::onBlock(Node*)
{
	if (GameToolbox::accountID() <= 0)
	{
		GJSocialManager::showAccountRequiredAlert("block <cg>users</c>");
		return;
	}
	const std::string name = nameOrDash();
	const std::string desc = fmt::format(
		"Are you sure you want to block <cg>{0}</c>?\n<cg>{0}</c> will no longer be able to:\n- <cy>View your profile</c>\n"
		"- <cl>Send messages</c>\n- <cp>Send friend requests</c>\n- <cr>Messages from this user will be removed</c>\n"
		"You will leave <cy>group chats</c> they own or group chats with only the two of you. Other shared group chats are not affected.",
		name);
	AlertLayer::create("Confirm Block", desc, "Back", "Block", 380.0f, nullptr,
		[this](Node*) { GJSocialManager::getInstance()->blockUser(_accountID); })->show();
}

// FUN_140553900 (2.209 0x553900): "Unblock user" confirm
void ProfilePage::onUnblock(Node*)
{
	const std::string desc = fmt::format("Are you sure you want to <cl>unblock</c> <cy>{}</c>?", nameOrDash());
	AlertLayer::create("Unblock user", desc, "Back", "Unblock", 380.0f, nullptr,
		[this](Node*) { GJSocialManager::getInstance()->unblockUser(_accountID); })->show();
}

// 0x556e40: the friend button. 0 = send a request (ShareCommentLayer type 2), 1 = unfriend, 3 = the received request,
// 4 = the sent request (or a "Cancel friend request" confirm when it is not stored)
void ProfilePage::onFriendAction(Node*)
{
	if (GameToolbox::accountID() <= 0)
	{
		GJSocialManager::showAccountRequiredAlert("add <cg>friends</c>");
		return;
	}
	auto social = GJSocialManager::getInstance();
	social->_userInfoDelegate = this;
	if (!_userScore) return;
	auto openRequest = [this](const std::shared_ptr<GJFriendRequest>& fr, bool sent) {
		FriendRequestRow row;
		row.user = *_userScore;
		row.requestID = fr->_requestID;
		row.comment = fr->_message;
		row.timeAgo = fr->_uploadDate;
		row.isNew = !fr->_isRead;
		FriendRequestPopup::create(row, sent, fr->_isIgnored)->show();
	};
	switch (_userScore->_friendState)
	{
	case 0:
	{
		auto layer = ShareCommentLayer::create("Friend Request", 140, 2, _accountID, "");
		// key 19 != 2: "does not accept messages in friend requests" replaces the message box
		if (_userScore->_friendsState != 2)
			layer->showNoMessageNotice("<cy>This user does not accept messages in friend requests.</c>");
		layer->show();
		break;
	}
	case 1:
		onRemoveFriend();
		break;
	case 3:
		// GD opens the stored request unchecked; nothing opens here when it is not stored
		_userScore->_newFriendRequest = 0;
		if (auto fr = social->getStoredFriendRequest(_userScore->_accountID)) openRequest(fr, false);
		break;
	case 4:
		if (auto fr = social->getStoredFriendRequest(_userScore->_accountID))
		{
			openRequest(fr, true);
			break;
		}
		{
			auto alert = AlertLayer::create("Cancel friend request", "Are you sure you want to remove this friend request?",
				"Back", "Remove", 380.0f, nullptr, [this](Node*) {
					// FLAlert tag 1: deleteFriendRequests([accountID], sender)
					auto social = GJSocialManager::getInstance();
					social->_uploadActionDelegate = this;
					social->deleteFriendRequests({ _accountID }, true);
				});
			if (auto* bs = dynamic_cast<ButtonSprite*>(alert->button2()->getNormalImage()))
				bs->updateBGImage(GameToolbox::getTextureString("GJ_button_06.png"));
			alert->show();
		}
		break;
	default:
		break;
	}
}

// FUN_140555290 (2.209 0x555290): "Unfriend" confirm (Back / Unfriend, 380 wide)
void ProfilePage::onRemoveFriend()
{
	const std::string desc = fmt::format(
		"Are you sure you want to <cr>remove</c> <cy>{}</c> from your friends list?\nYour <cl>direct messages</c> with them will close.",
		nameOrDash());
	AlertLayer::create("Unfriend", desc, "Back", "Unfriend", 380.0f, nullptr,
		[this](Node*) { GJSocialManager::getInstance()->removeFriend(_accountID); })->show();
}

// ProfilePage::uploadActionFinished (0x558c90); unblock (0x29) refreshes the page. GD's UploadActionPopup (+0x370) is
// not ported, so its "User blocked" / "Friend removed" / ... messages never show (GD's no-popup path).
void ProfilePage::uploadActionFinished(int id, int type)
{
	if (id != _accountID) return;
	if (type == 0x29) onUpdate(nullptr);
}

// ProfilePage::uploadActionFailed (0x558e90): only the UploadActionPopup's "Failed. Please try again later." (not ported)
void ProfilePage::uploadActionFailed(int, int)
{
}

// The stats row of loadPageFromUserInfo (2.209, y = cy+85)
void ProfilePage::addStatRow(const GJUserScore& score)
{
	const bool hasCP = score._creatorpoints > 0;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;
	const float labelLimit = hasCP ? 50.0f : 60.0f;

	struct Stat { const char* icon; int value; int tag; float spriteScale; float labelXOffset; };
	std::vector<Stat> stats = {
		{ "GJ_starsIcon_001.png", score._stars, 1, 0.9f, 0.0f },
		{ "GJ_moonsIcon_001.png", score._moons, 2, 0.9f, 0.0f },
		{ "GJ_coinsIcon_001.png", score._secretCoins, 0, 0.9f, 0.0f },
		{ "GJ_coinsIcon2_001.png", score._usercoins, 0, 0.9f, 0.0f },
		{ "GJ_demonIcon_001.png", score._demons, 3, 0.9f, 0.0f },
	};
	// 2.209 case 6: followers (+0x310), unless gv 0218 / 0219; clickable (tag 4) on the own page only
	if (!gameVar("0218") && !gameVar("0219") && score._followers > 0)
		stats.push_back({ "GJ_followIcon_001.png", score._followers, _ownProfile ? 4 : 0, 0.9f, 3.0f });
	if (hasCP)
		stats.push_back({ "GJ_hammerIcon_001.png", score._creatorpoints, 0, 0.9f, 3.0f });

	_statRow = Node::create();
	_mainLayer->addChild(_statRow, 10);

	// pass 1: the row's own (unscaled) layout; the row transform is set before any world conversion
	struct Placed { Vec2 iconPos; float labelW; };
	struct PendingStat { MenuItemSpriteExtra* item; Vec2 iconPos; };
	std::vector<PendingStat> pendingStats;
	std::vector<Placed> placed;
	Vec2 cursor{ 0.0f, 0.0f };
	float total = 0.0f;
	for (size_t i = 0; i < stats.size(); ++i)
	{
		const auto& st = stats[i];
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), pointsToString(st.value));
		label->setAnchorPoint({ 0.0f, 0.5f });
		label->setScale(0.6f);
		GameToolbox::limitLabelWidth(label, labelLimit, 0.6f, 0.0f);
		_statRow->addChild(label, 2);
		label->setPosition(cursor + Vec2(st.labelXOffset, 0.0f));

		auto iconSprite = Sprite::createWithSpriteFrameName(st.icon);
		iconSprite->setScale(st.spriteScale);
		const float labelW = label->getContentSize().width * label->getScale();
		const Vec2 iconPos = label->getPosition() + Vec2(labelW + 14.0f, 0.0f);

		if (st.tag == 0)
		{
			_statRow->addChild(iconSprite, 2);
			iconSprite->setPosition(iconPos);
		}
		else
		{
			// setContentSize(30, 30) THEN the sprite at (15, 15): the item re-centres its sprite at creation
			auto item = MenuItemSpriteExtra::create(iconSprite, [this](Node* s) { onStatInfo(s); });
			item->setTag(st.tag);
			item->setContentSize({ 30.0f, 30.0f });
			iconSprite->setPosition({ 15.0f, 15.0f });
			pendingStats.push_back({ item, iconPos });
		}

		placed.push_back({ iconPos, labelW });
		cursor = iconPos + Vec2(20.0f, 0.0f);
		total += labelW + 14.0f + (i == 0 ? 10.0f : 20.0f);
	}

	// wider than 420: scaled to 420 and centred on x = cx
	if (total > 420.0f)
	{
		_statRow->setScale(420.0f / total);
		total = 420.0f;
	}
	_statRow->setPosition({ cx - total * 0.5f, cy + 85.0f });

	// pass 2: clickable items go into the button menu at the row's final world position
	for (auto& p : pendingStats)
	{
		_buttonMenu->addChild(p.item);
		p.item->setPosition(_buttonMenu->convertToNodeSpace(_statRow->convertToWorldSpace(p.iconPos)));
	}
}

// The icon row of loadPageFromUserInfo (2.209 0x54fc36..0x54ff8b): 9 SimplePlayers (type 0..8); pressing one
// (ProfilePage::toggleShip 0x551f90) opens ItemInfoPopup
void ProfilePage::addIconRow(const GJUserScore& score)
{
	const auto winSize = Director::getInstance()->getVisibleSize();
	_iconRow = Node::create();
	_mainLayer->addChild(_iconRow, 10);
	const Vec2 rowBase{ winSize.width * 0.5f, winSize.height * 0.5f + 40.f };
	const int ids[9] = { score._accIcon, score._accShip, score._accBall, score._accBird, score._accDart,
		score._accRobot, score._accSpider, score._accSwing, score._accJetpack };
	for (int i = 0; i <= 8; i++)
	{
		float off = i < 5 ? 3.f : -3.f;
		float scale = 0.95f;
		if (i == 7) off += 2.f;
		if (i >= 7) scale = 0.9f;
		const IconType gamemode = static_cast<IconType>(i);
		const int iconID = std::max(1, std::min(ids[i], GameManager::countForType(i)));

		SimplePlayer* iconSprite = SimplePlayer::create(iconID);
		iconSprite->setColor(GameToolbox::colorForIdx(score._playerColor));
		iconSprite->setSecondColor(GameToolbox::colorForIdx(score._playerColor2));
		iconSprite->m_hasGlowOutline = score._special == 2 || score._accGlow;
		iconSprite->tryEnableCustomGlowColor(score._playerColor3);
		iconSprite->updatePlayerFrame(iconID, gamemode);
		iconSprite->updateColors();
		iconSprite->setScale(scale);

		auto item = MenuItemSpriteExtra::create(iconSprite, [iconID, i](Node*) {
			ItemInfoPopup::create(iconID, GJGarage::iconTypeToUnlockType(i))->show();
		});
		item->setTag(i);
		item->setContentSize(Size(30.f, 30.f));
		iconSprite->setPosition(Vec2(15.f, 15.f));
		_buttonMenu->addChild(item);
		const Vec2 iconPos = rowBase + Vec2((float)i * 44.f - 176.f + off - 1.f, 0.f);
		item->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(iconPos)));
		_pageNodes.push_back(item);
	}
}

// ProfilePage::onStatInfo (2.209 RVA 0x552000)
void ProfilePage::onStatInfo(Node* sender)
{
	if (!_userScore) return;
	switch (sender->getTag())
	{
		case 1: if (auto p = StarInfoPopup::createFromString(_userScore->_starInfo)) p->show(); break;          // +0x368
		case 2: if (auto p = StarInfoPopup::createFromStringMoons(_userScore->_moonInfo)) p->show(); break;     // +0x388
		case 3: if (auto p = DemonInfoPopup::createFromString(_userScore->_demonInfo)) p->show(); break;        // +0x348
		case 4:
			AlertLayer::create("Followers", fmt::format("Followers: <cg>{}</c>\nFollowing: <cy>{}</c>\n<cy>Follower counts update once per hour.\nA new follow can take up to an hour to show.</c>",
				pointsToString(_userScore->_followers), pointsToString(_userScore->_following)), "OK", 380.0f, nullptr)->show();
			break;
	}
}

// ProfilePage::onInfo (2.209 RVA 0x552550): the stats text, plus creator points when > 0
void ProfilePage::onInfo(Node* sender)
{
	(void)sender;
	if (!_userScore) return;
	const GJUserScore& s = *_userScore;
	std::string text = fmt::format(
		"<cy>Stars:</c> {}\n<cb>Moons:</c> {}\n<cf>Diamonds:</c> {}\n<co>Secret Coins:</c> {}\n<cc>User Coins:</c> {}\n<cr>Demons:</c> {}",
		pointsToString(s._stars), pointsToString(s._moons), pointsToString(s._diamonds),
		pointsToString(s._secretCoins), pointsToString(s._usercoins), pointsToString(s._demons));
	if (s._creatorpoints > 0)
		text += fmt::format("\n<cg>Creator Points:</c> {}", pointsToString(s._creatorpoints));
	if (!s._discord.empty())
		text += fmt::format("\n<cl>Discord:</c> @{}", s._discord);   // score +0x240
	const std::string title = s._userName.empty() ? std::string("-") : s._userName;
	AlertLayer::create(title, text, "OK", nullptr)->show();
}

// ProfilePage::onUpdate (0x551c60). Other pages: drop the a_<id>_* comment pages, empty the posts browser and reload.
// Own page: a 5 s "upd_profile" cooldown, then the cached posts, both message boxes and both friend-request lists are
// dropped before the reload. Not ported there: m_userReplies, the stored user lists (0x257e70 types 0 / 1 / 3 / 4) and
// the loading circle's sprite move.
void ProfilePage::onUpdate(Node* sender)
{
	(void)sender;
	auto glm = GameLevelManager::getInstance();
	if (!_ownProfile)
	{
		glm->resetCommentTimersForAccountID(_accountID);
		_loading->setVisible(true);
		if (_prevBtn) _prevBtn->setVisible(false);
		if (_nextBtn) _nextBtn->setVisible(false);
		_updateBtn->setVisible(false);
		setupCommentsBrowser(nullptr);
		requestUserInfo();
		return;
	}
	const int left = glm->getTimeLeft("upd_profile", 5.0f);
	if (left >= 1 && left <= 5)
		return;
	glm->makeTimeStamp("upd_profile");
	glm->resetCommentTimersForAccountID(GameToolbox::accountID());
	InboxNet::invalidateMessages(true);
	InboxNet::invalidateMessages(false);
	auto social = GJSocialManager::getInstance();
	social->friendRequestWasRemoved(true, false);
	social->friendRequestWasRemoved(false, false);
	_errorMsg->setVisible(false);
	_loading->setVisible(true);
	_updateBtn->setVisible(false);
	requestUserInfo();
}

void ProfilePage::onClose()
{
	close();
}

// Smoke screens
#include "SmokeRegistry.h"
OD_SMOKE_UI(prof_view) { ProfilePage::create(std::atoi(arg.c_str()), false)->show(); }
// canned states for the other-user button row (friend 1 = friends, 2 = blocked, 0 = stranger)
static GJUserScore cannedOther(int friendState)
{
	GJUserScore canned;
	canned._accountID = 71;
	canned._userName = "RobTop";
	canned._userID = 71;
	canned._stars = 2450; canned._moons = 0; canned._diamonds = 8; canned._secretCoins = 3; canned._usercoins = 7;
	canned._demons = 12; canned._creatorpoints = 0; canned._accIcon = 1; canned._accShip = 1; canned._accBall = 1;
	canned._accBird = 1; canned._accDart = 1; canned._accRobot = 1; canned._accSpider = 1; canned._accSwing = 1;
	canned._accJetpack = 1; canned._playerColor = 5; canned._playerColor2 = 9;
	canned._friendState = friendState;
	canned._friendsState = friendState == 1 ? 1 : 0;
	canned._messageState = 0;
	canned._modlevel = 0;
	return canned;
}

static void showCanned(int accountID, GJUserScore canned)
{
	ProfilePage::smokeNoRequest = true;
	auto page = ProfilePage::create(accountID, false);
	ProfilePage::smokeNoRequest = false;
	page->loadPageFromUserInfo(&canned);
	page->show();
}

OD_SMOKE_UI(prof_friend) { showCanned(71, cannedOther(1)); }
OD_SMOKE_UI(prof_blocked) { showCanned(71, cannedOther(2)); }
OD_SMOKE_UI(prof_stranger) { showCanned(71, cannedOther(0)); }

OD_SMOKE_UI(prof_own)
{
	// own profile: no request can succeed while logged out, so the page gets a canned GJUserScore
	ProfilePage::smokeNoRequest = true;
	auto page = ProfilePage::create(71, true);
	ProfilePage::smokeNoRequest = false;
	GJUserScore canned;
	canned._userName = "PlayerTest";
	canned._stars = 1234; canned._moons = 3; canned._diamonds = 12; canned._secretCoins = 5; canned._usercoins = 9;
	canned._demons = 2; canned._creatorpoints = 17; canned._accIcon = 12; canned._accShip = 3; canned._accBall = 4;
	canned._accBird = 5; canned._accDart = 6; canned._accRobot = 2; canned._accSpider = 3; canned._accSwing = 2;
	canned._accJetpack = 2; canned._playerColor = 5; canned._playerColor2 = 9; canned._youTube = "UCabcdefghijklmnopqrstu";
	page->loadPageFromUserInfo(&canned);
	page->show();
}
