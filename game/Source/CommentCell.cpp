#include "CommentCell.h"
#include <algorithm>
#include <fmt/format.h>
#include <new>
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "CommentOptionsPopup.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GJUserScore.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ProfilePage.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "GameToolbox/network.h"

using namespace ax;

// -------------------------------------------------------------------------------------------------
// CommentCell (2.209 0x150890..0x1539e0)

// GJCommentListLayer::init (0x39c590): the thin comment frame (GJ_commentTop / GJ_commentSide) around a list
LayerColor* CommentCell::createListLayer(Node* list, Color32 color, float w, float h)
{
	return createListLayer(list, color, w, h, false);
}

LayerColor* CommentCell::createListLayer(Node* list, Color32 color, float w, float h, bool blue)
{
	// GJCommentListLayer::create's last argument: the "2" frame pair
	const char* const topFrame = blue ? "GJ_commentTop2_001.png" : "GJ_commentTop_001.png";
	const char* const sideFrame = blue ? "GJ_commentSide2_001.png" : "GJ_commentSide_001.png";
	auto layer = LayerColor::create(color, w, h);
	auto bottom = Sprite::createWithSpriteFrameName(topFrame);
	bottom->setFlippedY(true);
	bottom->setPosition({w * 0.5f, 4.f});
	layer->addChild(bottom, 10);
	auto top = Sprite::createWithSpriteFrameName(topFrame);
	top->setPosition({w * 0.5f, h - 4.f});
	layer->addChild(top, 10);
	auto left = Sprite::createWithSpriteFrameName(sideFrame);
	left->setAnchorPoint({0.f, 0.f});
	layer->addChild(left, 9);
	left->setPosition({-7.f, 0.f});
	left->setScaleY((h - 5.f) / left->getContentSize().height);
	auto right = Sprite::createWithSpriteFrameName(sideFrame);
	right->setAnchorPoint({1.f, 0.f});
	layer->addChild(right, 9);
	right->setPosition({w + 7.f, 0.f});
	right->setScaleY(left->getScaleY());
	right->setFlippedX(true);
	if (list)
		layer->addChild(list, 6);
	return layer;
}

CommentCell* CommentCell::create(const GJComment& comment, const Options& options, float width)
{
	auto ret = new (std::nothrow) CommentCell();
	if (ret && ret->init(comment, options, width))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool CommentCell::init(const GJComment& comment, const Options& options, float width)
{
	if (!Widget::init())
		return false;
	_comment = comment;
	_options = options;
	_width = width;
	// account posts sit in the profile list (2.209 CustomListView type 15 = 90 px), comments in types 6 (80) / 7-8 (36)
	_height = options.isAccountPost ? 90.f : cellHeight(options.small);
	setContentSize({_width, _height});
	loadFromComment(&_comment);
	return true;
}

// CommentCell::loadFromComment (2.2081 0xb5c00): the comment is copied into the cell and the row is built from it
void CommentCell::loadFromComment(GJComment* comment)
{
	_comment = *comment;
	removeAllChildren();
	_layer = nullptr;
	_likeIcon = nullptr;
	_likeLabel = nullptr;
	_ageLabel = nullptr;
	buildLayout(_width);
}

void CommentCell::buildLayout(float w)
{
	const float h = _height;
	const bool small = _options.small;
	const GJComment& c = _comment;
	const Color32 bg = small ? ((_options.row & 1) ? Color32(144, 79, 39) : Color32(156, 85, 42))
							 : ((_options.row & 1) ? Color32(194, 114, 62) : Color32(161, 88, 44));
	addChild(LayerColor::create(Color32(bg.r, bg.g, bg.b, 255), w, h), -1);
	_layer = Node::create();
	addChild(_layer);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_layer->addChild(menu, 2);

	const bool robtop = c.accountID == 71;
	const float nameScale = small ? 0.5f : 0.7f;

	// name (hidden on a profile wall: GD comment+0x1c9); the user-name cache fills an empty name
	float iconW = 0.f;
	float nameW = 0.f;
	float rowY = h - (small ? 11.5f : 19.5f);
	if (!_options.isAccountPost)
	{
		const std::string name = !c.userName.empty() ? c.userName : GameLevelManager::getInstance()->userNameForUserID(c.userID);
		auto nameLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), name);
		GameToolbox::limitLabelWidth(nameLabel, 150.f, nameScale, 0.f);

		if (c.user)
		{
			auto icon = OnlineUI::createPlayerIcon(c.user->_iconType, c.user->_iconID, c.user->_playerColor, c.user->_playerColor2, c.user->_special == 2);
			float s = small ? 0.45f : 0.6f;   // loadFromComment 0x151ea0: (compact 0.75 : 1) x 0.6
			Vec2 pos{20.f, h - (small ? 11.f : 19.5f)};
			if (c.user->_iconType == kIconTypeWave) { s *= 1.15f; pos.x += 1.f; }
			else if (c.user->_iconType == kIconTypeSpider || c.user->_iconType == kIconTypeShip) s *= 0.9f;
			else if (c.user->_iconType == kIconTypeUfo) s *= 0.95f;
			icon->setScale(s);
			icon->setPosition(pos);
			_layer->addChild(icon, 1);
			iconW = 26.f;
		}

		nameW = nameLabel->getContentSize().width * nameLabel->getScale();
		nameLabel->setAnchorPoint({0.f, 0.5f});
		const int accountID = c.accountID;
		auto nameBtn = OnlineUI::item(nameLabel, [this, accountID](Node*) {
			if (accountID > 0) onViewProfile();
		});
		nameBtn->setAnchorPoint({0.f, 0.5f});
		menu->addChild(nameBtn);
		nameBtn->setPosition({iconW + 10.f, h - (small ? 10.f : 18.f)});
		if (!robtop && accountID <= 0)
		{
			nameLabel->setColor({90, 255, 255});
			nameBtn->setEnabled(false);
		}

		// loadFromComment (0x151ea0, 0x1525a6..0x1528dd): the friend icon (comment +0x1c4, key 13) and the elder badge
		// (modBadge 2 only) follow the name at nameW + iconW + 10 + (12, compact 8); each moves the percent right
		const float afterName = nameW + (iconW + 10.f) + (small ? 8.f : 12.f);
		float advance = 0.f;
		if (c.isFriend)
		{
			auto friends = Sprite::createWithSpriteFrameName("GJ_sFriendsIcon_001.png");
			friends->setScale(small ? 0.66f : 0.9f);
			_layer->addChild(friends, 10);
			friends->setPosition({afterName, rowY});
			advance = small ? 15.f : 20.f;
		}
		if (c.modBadge == 2)
		{
			auto badge = Sprite::createWithSpriteFrameName("modBadge_02_001.png");
			badge->setScale(small ? 0.55f : 0.75f);
			_layer->addChild(badge, 10);
			badge->setPosition({advance + afterName, rowY});
			advance += small ? 15.f : 22.f;
		}
		if (c.percent > 0)
		{
			auto pct = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("{}%", c.percent));
			pct->setAnchorPoint({0.f, 0.5f});
			pct->setScale((small ? 0.8f : 1.f) * 0.6f);   // loadFromComment: (compact 0.8 : 1.0) x 0.6
			pct->setColor({0, 0, 0});   // 0x702f60
			pct->setOpacity(150);
			_layer->addChild(pct);
			pct->setPosition({(iconW + 10.f) + advance + nameW + 4.f, rowY});
		}
	}
	else if (c.percent > 0)
	{
		auto pct = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("{}%", c.percent));
		pct->setAnchorPoint({0.f, 0.5f});
		pct->setScale((small ? 0.8f : 1.f) * 0.6f);
		pct->setOpacity(150);
		_layer->addChild(pct);
		pct->setPosition({10.f, rowY});
	}

	// spam (2.209 loadFromComment 0x152671..0x1527ca): a "Show" button instead of likes / delete / age / options: ButtonSprite("Show", 40, 0, 0.6,
	// absolute, goldFont, GJ_button_04, 30), compact x0.8, size mult 1.2, at (w - width/2 - 9, h/2); onUnhide (2.2081 0xb8310) clears the flag
	if (c.isSpam)
	{
		auto showSpr = ButtonSprite::create("Show", 40, 0, 0.6f, true, GameToolbox::getTextureString("goldFont.fnt"),
											GameToolbox::getTextureString("GJ_button_04.png"), 30.f);
		if (small) showSpr->setScale(0.8f);
		auto show = OnlineUI::item(showSpr, [this](Node*) { onUnhide(); });
		show->setSizeMult(1.2f);
		menu->addChild(show);
		show->setPosition({w - showSpr->getContentSize().width * 0.5f - 9.f, h * 0.5f});
		buildText(w, h);
		return;
	}

	// likes / dislikes (2.209 loadFromComment 0x1527cf..0x152b3b; skipped while comment +0x1c9): the icon, the bigFont
	// count beside it, then the icon moves up 2 and becomes a size-mult-2 button
	const float likeIconScale = small ? 0.6f : 0.8f;
	_likeIcon = Sprite::createWithSpriteFrameName(c.likes < 0 ? "GJ_dislikesIcon_001.png" : "GJ_likesIcon_001.png");
	_likeIcon->setScale(likeIconScale);
	const Vec2 likePos{w - (small ? 32.f : 35.f) - (small ? 0.f : 4.f) - (small ? 16.f : 20.f), h - (small ? 14.f : 20.f)};
	_likeLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}", c.likes));
	_layer->addChild(_likeLabel);
	_likeLabel->setAnchorPoint({0.5f, 0.5f});
	_likeLabel->setPosition(likePos + Vec2((small ? 8.f : 14.f) + (small ? 12.f : 13.f), small ? 1.f : 0.5f));
	GameToolbox::limitLabelWidth(_likeLabel, small ? 15.f : 28.f, small ? 0.3f : 0.4f, 0.f);
	auto likeBtn = OnlineUI::item(_likeIcon, [this](Node*) {
		const int levelID = _options.level ? _options.level->_levelID : 0;
		GameLevelManager::getInstance()->likeItem(2, _comment.commentID, true, levelID);
		likedItem(true);
	});
	likeBtn->setSizeMult(2.f);
	menu->addChild(likeBtn);
	likeBtn->setPosition(likePos + Vec2(0.f, 2.f));

	// delete (loadFromComment 0x154071..0x1542d5): your own comment (+0x184), a post on your own profile (+0x258, +0x194),
	// or a comment on your own saved level (getSavedLevel, not RobTop's comment); types 4 / 5 only your own.
	// The moderator branches (GameManager +0x428 mod level, the mod checkbox) are not ported: OpenDash has no mod level.
	{
		const int myUserID = GameToolbox::accountUserID();
		bool ownLevel = false;
		if (c.commentType != 4 && c.levelID > 0 && c.commentType != 3 && c.accountID != 71)
		{
			GJGameLevel* saved = GameLevelManager::getInstance()->getSavedLevel(c.levelID);
			ownLevel = saved && myUserID > 0 && saved->_playerID == myUserID;
		}
		// levelID <= 0 / type 3 read comment +0x1ca (the list / audio owner flag InfoLayer sets): no such lists here
		const bool own = myUserID > 0 && myUserID == c.userID;
		bool showDelete;
		if (c.commentType == 4 || c.commentType == 5)
			showDelete = own;
		else
			showDelete = (_options.isAccountPost && c.accountID == GameToolbox::accountID()) || own || ownLevel;
		if (showDelete)
		{
			auto delSpr = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
			delSpr->setScale((small ? 0.6f : 0.8f) * 0.95f);
			auto del = OnlineUI::item(delSpr, [this](Node*) { onConfirmDelete(); });
			del->setSizeMult(2.f);
			menu->addChild(del);
			del->setPosition(likeBtn->getPosition() + Vec2(small ? -20.f : -24.f, -1.f));
		}
	}

	// age ("%s ago")
	if (!c.age.empty())
	{
		_ageLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), fmt::format("{} ago", c.age));
		_ageLabel->setAnchorPoint({1.f, 0.5f});
		_ageLabel->setScale(small ? 0.4f : 0.55f);   // 2.209 0x153214: compact 0.4, else 0.55; opacity 0x8c
		_ageLabel->setOpacity(140);
		_layer->addChild(_ageLabel, 1);
		_ageLabel->setPosition({w - (small ? 8.f : 11.f), small ? 7.f : 14.f});
	}

	buildText(w, h);

	// options button (2.209 loadFromComment 0x15303c): a "..." bigFont label (scale 0.5, small 0.4; opacity 120) as a
	// CCMenuItemSpriteExtra (size mult 1.6, FUN_1401537e0 -> CommentOptionsPopup) at (w-12, h-9), small (w-10, h-7)
	auto dots = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "...");
	dots->setScale(small ? 0.4f : 0.5f);
	dots->setOpacity(120);
	auto opt = OnlineUI::item(dots, [this](Node*) { onOptions(); });
	opt->setSizeMult(1.6f);
	menu->addChild(opt);
	opt->setPosition({w - (small ? 10.f : 12.f), h - (small ? 7.f : 9.f)});
}

// The comment text (2.209 loadFromComment 0x1516d5..0x15216a): the length scale, the spam notice, one chatFont line
// (compact) or a TextArea, the RobTop / creator / moderator colours.
void CommentCell::buildText(float w, float h)
{
	const bool small = _options.small;
	const GJComment& c = _comment;
	std::string text = c.text;
	const int cap = _options.isAccountPost ? 180 : 100;
	// the length counts an emote as one character (2.209 FUN_14007faa0 over the :name: scan)
	int counted = 0;
	for (const auto& seg : EmoteText::layoutSegments(text, "chatFont.fnt", 1.f, 1.0e9f))
		counted += seg.kind == EmoteSegment::Kind::Emote ? 1 : (int)seg.text.size();
	const int len = std::min(counted, cap);
	const float minScale = small ? 0.6f : 0.7f;
	const float scale = (float)len > (float)cap * 0.5f ? minScale + ((float)(cap - len) / (float)cap) * (1.f - minScale) : 1.f;
	if (c.isSpam) text = small ? "Comment flagged as spam" : "<cy>Comment flagged as spam</c>";

	bool colored = false;
	Color32 textColor{255, 255, 255, 255};
	if (c.accountID == 71) { textColor = {50, 255, 255, 255}; colored = true; }
	else if (_options.level && _options.level->_playerID == c.userID) { textColor = {255, 255, 75, 255}; colored = true; }
	else if (c.modBadge > 0 && !_options.isAccountPost) { textColor = {c.r, c.g, c.b, 255}; colored = true; }

	EmoteText* emote = nullptr;
	if (small)
	{
		// one line: no wrap, then CCLabelBMFont::limitLabelWidth(270, 0.7, 0) on the whole line
		emote = EmoteText::create(text, "chatFont.fnt", 1.f, 1.0e6f, {0.f, 0.5f}, 20.f);
		emote->setDisableColor(true);
		float lineW = 0.f;
		for (auto* child : emote->getChildren())
			if (auto* label = dynamic_cast<Label*>(child)) lineW = std::max(lineW, label->getContentSize().width);
		const float fit = lineW > 0.f ? std::min(0.7f, 270.f / lineW) : 0.7f;
		emote->setAnchorPoint({0.f, 0.5f});
		emote->setPosition({10.f, h * 0.5f - 9.f});
		emote->setScale(fit);
	}
	else
	{
		auto bubble = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
		bubble->setContentSize({w - 10.f, h - 12.f});
		_layer->addChild(bubble, -1);
		bubble->setPosition({w * 0.5f, h * 0.5f});
		bubble->setColor({130, 64, 33});
		bubble->setOpacity(100);
		emote = EmoteText::create(text, "chatFont.fnt", 1.f, (w - 10.f - 45.f) * 1.1f / scale, {0.f, 1.f}, 20.f);
		if (!c.isSpam) emote->setDisableColor(true);
		emote->setAnchorPoint({0.f, 0.5f});
		emote->setPosition({10.f, h * 0.5f});
		emote->setScale(scale);
	}
	_layer->addChild(emote);
	if (colored) emote->colorAllCharactersTo(textColor);
}

// CommentCell::onUnhide (2.2081 0xb8310): the spam flag is cleared and the cell reloads the comment
void CommentCell::onUnhide(ax::Object*)
{
	_comment.isSpam = false;
	loadFromComment(&_comment);
}

void CommentCell::updateLabelValues()
{
	setLikeCount(_comment.likes);
}

void CommentCell::setLikeCount(int likes)
{
	if (_likeLabel)
	{
		_likeLabel->setString(fmt::format("{}", likes));
		GameToolbox::limitLabelWidth(_likeLabel, _options.small ? 15.f : 28.f, _options.small ? 0.3f : 0.4f, 0.f);
	}
	if (_likeIcon)
		_likeIcon->setSpriteFrame(SpriteFrameCache::getInstance()->getSpriteFrameByName(likes < 0 ? "GJ_dislikesIcon_001.png" : "GJ_likesIcon_001.png"));
}

// CommentCell::likedItem (0x153560): the stored like count moves by one and the labels follow
void CommentCell::likedItem(bool like)
{
	_comment.likes += like ? 1 : -1;
	updateLabelValues();
}

void CommentCell::onViewProfile()
{
	if (_comment.accountID > 0)
		ProfilePage::create(_comment.accountID, false)->show();
}

// CommentCell::onConfirmDelete (0x153660): "Delete Comment" (300 px); the confirm button runs
// deleteComment(commentID, cType, id), cType 1 + the profile id on a profile wall
void CommentCell::onConfirmDelete()
{
	auto alert = AlertLayer::create("Delete Comment", "Are you sure you want to <cr>delete</c> this comment?", "Cancel", "Delete", 300.f,
		nullptr, [this](Node*) {
			if (_options.isAccountPost)
				GameLevelManager::getInstance()->deleteAccountComment(_options.ownerAccountID, _comment.commentID);
			else
				GameLevelManager::getInstance()->deleteLevelComment(_options.level ? _options.level->_levelID : _comment.levelID, _comment.commentID);
			_deleted = true;
			_comment.commentDeleted = true;   // GD m_commentDeleted
			setVisible(false);
		});
	alert->show();
}

// the "..." button (0x154d10): Report is offered unless the comment is your own post / comment or of type 4 / 5
void CommentCell::onOptions()
{
	const GJComment& c = _comment;
	const int myUserID = GameToolbox::accountUserID();
	const bool ownPost = _options.isAccountPost && c.accountID == GameToolbox::accountID();
	const bool own = myUserID > 0 && myUserID == c.userID;
	const bool showReport = !ownPost && !own && c.commentType != 4 && c.commentType != 5;
	CommentOptionsPopup::create(_comment, showReport)->show();
}

// smoke entries: cmc_level:<levelID>, cmc_posts:<accountID>, cmc_history:<userID>, cmc_upload:<levelID>,
// cmc_delete:<levelID>:<commentID> (mutating POSTs blocked by OPENDASH_NET_READONLY)

#include "SmokeRegistry.h"
#include "InfoLayer.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"

namespace
{
	// a smoke-only list of comment rows, shown on the running scene (no PopupLayer)
	struct CmcRowsDelegate : GameLevelManager::CommentDelegate
	{
		std::string key;
		bool accountPosts = false;
		int ownerID = 0;
		void loadCommentsFinished(const GameLevelManager::CommentResult& result, const std::string& k) override
		{
			if (k != key)
				return;
			const Size win = Director::getInstance()->getCanvasSize();
			auto bg = LayerColor::create(Color32(0, 0, 0, 160), win.width, win.height);
			auto view = ui::ListView::create();
			view->setDirection(ui::ScrollView::Direction::VERTICAL);
			view->setClippingEnabled(true);
			view->setClippingType(ui::Layout::ClippingType::SCISSOR);
			view->setContentSize({352.f, 300.f});
			int row = 0;
			for (const auto& c : result.comments)
			{
				CommentCell::Options o;
				o.isAccountPost = accountPosts;
				o.ownerAccountID = ownerID;
				o.row = row++;
				view->pushBackCustomItem(CommentCell::create(c, o, 352.f));
			}
			view->setPosition({(win.width - 352.f) * 0.5f, (win.height - 300.f) * 0.5f});
			bg->addChild(view);
			Director::getInstance()->getRunningScene()->addChild(bg, 1000);
		}
		void loadCommentsFailed(const std::string& k) override
		{
			(void)k;
		}
	};
	CmcRowsDelegate gCmcRows;
}

OD_SMOKE_UI(cmc_level)
{
	const int levelID = std::atoi(arg.c_str());
	GJGameLevel* level = GJGameLevel::createWithMinimumData("comments", "", levelID);
	InfoLayer::create(level)->show();
}

OD_SMOKE_UI(cmc_posts)
{
	const int accountID = std::atoi(arg.c_str());
	gCmcRows.accountPosts = true;
	gCmcRows.ownerID = accountID;
	gCmcRows.key = GameLevelManager::getAccountCommentKey(accountID, 0);
	GameLevelManager::getInstance()->_commentDelegate = &gCmcRows;
	GameLevelManager::getInstance()->getAccountComments(accountID, 0, 0);
}

OD_SMOKE_UI(cmc_history)
{
	const int userID = arg.empty() ? 71 : std::atoi(arg.c_str());
	gCmcRows.accountPosts = false;
	gCmcRows.ownerID = 0;
	gCmcRows.key = GameLevelManager::getCommentKey(userID, 0, 0, 1);
	GameLevelManager::getInstance()->_commentDelegate = &gCmcRows;
	GameLevelManager::getInstance()->getLevelComments(userID, 0, 0, 0, 1, false);
}

OD_SMOKE_UI(cmc_upload)
{
	const int levelID = std::atoi(arg.c_str());
	GameLevelManager::getInstance()->uploadLevelComment(levelID, "OpenDash smoke comment", 0);
}

OD_SMOKE_UI(cmc_delete)
{
	const auto colon = arg.find(':');
	const int levelID = std::atoi(arg.c_str());
	const int commentID = colon == std::string::npos ? 0 : std::atoi(arg.c_str() + colon + 1);
	GameLevelManager::getInstance()->deleteLevelComment(levelID, commentID);
}
