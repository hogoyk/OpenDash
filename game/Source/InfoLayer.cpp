#include "InfoLayer.h"

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ShareCommentLayer.h"
#include "CommentCell.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GJSearchObject.h"
#include "GJUserScore.h"
#include "GameManager.h"
#include "LevelBrowserLayer.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ProfilePage.h"
#include "SimplePlayer.h"
#include "TextArea.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Device.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "external/base64.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/network.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

// -------------------------------------------------------------------------------------------------
// CommentCell (loadFromComment gd-ida-decomp.cpp:134307-135228, updateBGColor :135267)


// -------------------------------------------------------------------------------------------------

InfoLayer* InfoLayer::create(GJGameLevel* level)
{
	auto ret = new (std::nothrow) InfoLayer();
	if (ret && ret->init(level))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

InfoLayer::~InfoLayer()
{
	auto glm = GameLevelManager::getInstance();
	if (glm->_commentDelegate == this)
		glm->_commentDelegate = nullptr;
	if (glm->_commentUploadDelegate == static_cast<GameLevelManager::CommentUploadDelegate*>(this))
		glm->_commentUploadDelegate = nullptr;
}

void InfoLayer::close()
{
	auto glm = GameLevelManager::getInstance();
	if (glm->_commentDelegate == this)
		glm->_commentDelegate = nullptr;
	PopupLayer::close();
}

// 2.209 FUN_1403cd370: comments are off while a parental option is on - gv 0218 or 0219, or 0075 (for a level's
// comments; an account wall checks 0076 instead)
bool InfoLayer::commentsDisabled() const
{
	auto* gm = GameManager::getInstance();
	return gm->getGameVariable("0218") || gm->getGameVariable("0219") || gm->getGameVariable("0075");
}
// setupCommentsBrowser / init (2.209 0x3cf1df / 0x3cb3fb): extended = gv 0089 unless comments are off
bool InfoLayer::isExtended() const { return GameManager::getInstance()->getGameVariable("0089") && !commentsDisabled(); }
bool InfoLayer::isSmall() const { return GameManager::getInstance()->getGameVariable("0088"); }

bool InfoLayer::init(GJGameLevel* level)
{
	if (!PopupLayer::init())
		return false;
	_level = level;
	GameLevelManager::getInstance()->_commentUploadDelegate = this;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	const bool ext = isExtended();
	const float rowY = ext ? -4.f : -53.f;   // v19
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({440.f, 290.f});
	_mainLayer->addChild(panel, -1);
	panel->setPosition({hw, hh});
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// title + "By"
	auto title = Label::createWithBMFont(bigFont, level->_levelName);
	title->setPosition({hw, hh + 145.f - (ext ? 16.f : 20.f)});
	GameToolbox::limitLabelWidth(title, ext ? 150.f : 320.f, ext ? 0.6f : 1.f, 0.f);
	_mainLayer->addChild(title, 20);
	auto by = Label::createWithBMFont(goldFont, "By " + level->_levelCreator);
	GameToolbox::limitLabelWidth(by, ext ? 150.f : 320.f, ext ? 0.5f : 0.8f, 0.f);
	Vec2 byPos{hw, title->getPositionY() - 26.f};
	if (ext)
	{
		const float tw = title->getContentSize().width * title->getScale();
		const float bw = by->getContentSize().width * by->getScale();
		title->setPositionX(hw - (tw + bw + 15.f) * 0.5f + tw * 0.5f);
		byPos = title->getPosition() + Vec2(tw * 0.5f + bw * 0.5f + 15.f, 0.f);
	}
	const int accountID = level->_accountID;
	auto byBtn = OnlineUI::item(by, [accountID](Node*) {
		if (accountID > 0) ProfilePage::create(accountID, false)->show();
	});
	menu->addChild(byBtn);
	byBtn->setPosition(byPos);
	if (accountID == 0)
	{
		by->setColor({90, 255, 255});
		byBtn->setEnabled(false);
	}

	if (!ext)
	{
		// Original (:377168-377209)
		if (level->_copiedID != 0)
		{
			auto origSpr = ButtonSprite::create("Original", 0, 0, 0.45f, false, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
			origSpr->setScale(0.8f);
			const int orig = level->_copiedID;
			auto orig_ = OnlineUI::item(origSpr, [this, orig](Node*) {
				close();
				Director::getInstance()->pushScene(TransitionFade::create(0.5f,
					LevelBrowserLayer::scene(GJSearchObject::create(kGJSearchTypeSearch, std::to_string(orig)))));
			});
			orig_->setSizeMult(1.2f);
			menu->addChild(orig_);
			orig_->setPosition(byPos + Vec2(by->getContentSize().width * 0.5f * by->getScale() + 70.f, 0.f));
		}

		// description (:377093-377166)
		auto descBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
		descBg->setContentSize({340.f, 55.f});
		_mainLayer->addChild(descBg, -1);
		descBg->setPosition({hw, hh + 52.f});
		descBg->setColor({130, 64, 33});
		std::string desc = "(No description provided)";
		if (!level->_description.empty())
		{
			std::string b64 = level->_description;
			std::replace(b64.begin(), b64.end(), '_', '/');
			std::replace(b64.begin(), b64.end(), '-', '+');
			std::string decoded = base64_decode(b64);
			if (!decoded.empty()) desc = decoded;
		}
		const int M = 180;
		const int L = std::min((int)desc.size(), M);
		const float scale = L <= 70 ? 1.f : ((float)(180 - L) / M) * 0.3f + 0.7f;
		auto area = TextArea::create(desc, "chatFont.fnt", 1.f, 295.f / scale, {0.5f, 0.5f}, 20.f, true);
		area->setPosition({hw, hh + 53.f});
		area->setScale(scale);
		_mainLayer->addChild(area);

		// version / ID (setupLevelInfo :375958-376033)
		auto version = Label::createWithBMFont(goldFont, fmt::format("Version: {}", level->_version));
		_mainLayer->addChild(version, 2);
		version->setPosition({hw - 50.f, hh - 131.f});
		version->setScale(0.6f);
		auto idMenu = GDMenu::create();
		_mainLayer->addChild(idMenu, 2);
		idMenu->setPosition({hw + 50.f, hh - 131.f});
		auto idLabel = Label::createWithBMFont(goldFont, level->_levelID ? fmt::format("ID: {}", level->_levelID) : "ID: na");
		idLabel->setScale(0.6f);
		const int id = level->_levelID;
		auto idBtn = OnlineUI::item(idLabel, [this, id](Node*) {
			Device::setClipboardText(std::to_string(std::abs(id)));
			auto toast = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Copied to clipboard");
			const Size w2 = Director::getInstance()->getCanvasSize();
			toast->setPosition({w2.width * 0.5f, w2.height * 0.5f});
			toast->setScale(0.6f);
			_mainLayer->addChild(toast, 100);
			toast->runAction(Sequence::create(DelayTime::create(0.5f), FadeOut::create(0.5f), RemoveSelf::create(), nullptr));
		});
		idMenu->addChild(idBtn);
		idBtn->setPosition(Vec2::zero);
	}

	// comment / report (:377210-377262)
	auto commentBtn = OnlineUI::item("GJ_chatBtn_001.png", [this](Node*) { onComment(); });
	commentBtn->setSizeMult(1.5f);
	menu->addChild(commentBtn);
	commentBtn->setPosition({hw + 220.f - 10.f, hh - 145.f + 10.f});
	const bool disabled = commentsDisabled();
	if (disabled)   // 2.209 init 0x3cc42b: setVisible(false) + setEnabled(false)
	{
		commentBtn->setVisible(false);
		commentBtn->setEnabled(false);
	}
	auto reportBtn = OnlineUI::item("GJ_reportBtn_001.png", nullptr);
	reportBtn->setSizeMult(1.5f);
	menu->addChild(reportBtn);
	reportBtn->setPosition({hw - 220.f + 10.f, hh - 145.f + 10.f});
	auto refreshReport = [reportBtn, this]() {
		const bool reported = GameLevelManager::getInstance()->hasReportedLevel(_level->_levelID);
		reportBtn->getSprite()->setColor(reported ? Color32(75, 75, 75) : Color32(255, 255, 255));
		reportBtn->setEnabled(!reported);
	};
	reportBtn->setCallback([this, refreshReport](Node*) {
		auto alert = AlertLayer::create("Report Level", "Do you want to <cr>report</c> this level?", "NO", "YES", 300.f, nullptr, nullptr);
		alert->setBtn2Callback([this, alert, refreshReport](Node*) {
			alert->close();
			GameLevelManager::getInstance()->reportLevel(_level->_levelID);
			refreshReport();
		});
		alert->show();
	});
	refreshReport();

	// close
	auto closeBtn = OnlineUI::item("GJ_closeBtn_001.png", [this](Node*) { close(); });
	closeBtn->setSizeMult(1.6f);
	menu->addChild(closeBtn);
	closeBtn->setPosition({hw - 220.f + 10.f, hh + 145.f - 10.f});

	_loading = LoadingCircle::create();
	_mainLayer->addChild(_loading, 105);
	if (_loading->getCircle()) _loading->getCircle()->setPosition({hw, hh + rowY});
	_loading->setVisible(false);

	// page arrows
	auto prevSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	prevSpr->setScale(0.8f);
	_prevBtn = OnlineUI::item(prevSpr, [this](Node*) { loadPage(_page - 1, false); });
	_prevBtn->setSizeMult(2.f);
	menu->addChild(_prevBtn);
	_prevBtn->setPosition({hw - 195.f, hh + rowY});
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setScale(0.8f);
	nextSpr->setFlippedX(true);
	_nextBtn = OnlineUI::item(nextSpr, [this](Node*) { loadPage(_page + 1, false); });
	_nextBtn->setSizeMult(2.f);
	menu->addChild(_nextBtn);
	_nextBtn->setPosition({hw + 195.f, hh + rowY});
	_prevBtn->setVisible(false);
	_nextBtn->setVisible(false);

	_pageLabel = Label::createWithBMFont(goldFont, " ");
	_mainLayer->addChild(_pageLabel, 10);
	_pageLabel->setAnchorPoint({1.f, 1.f});
	_pageLabel->setPosition({OnlineUI::screenRight() - 7.f, OnlineUI::screenTop() - 2.f});
	_pageLabel->setScale(0.4f);

	// mode toggles (:377353-377438)
	auto toggles = GDMenu::create();
	_mainLayer->addChild(toggles, 10);
	auto iconBtn = [&](const char* frame, Vec2 offset, std::function<void(Node*)> cb) {
		auto icon = Sprite::createWithSpriteFrameName(frame);
		auto spr = ButtonSprite::create(icon, 32, 0, 30.f, 1.f, true, GameToolbox::getTextureString("GJ_button_01.png"), true);
		icon->setPosition(icon->getPosition() + offset);
		spr->setScale(0.7f);
		auto item = OnlineUI::item(spr, cb);
		toggles->addChild(item);
		return item;
	};
	_likesBtn = iconBtn("GJ_likesIcon_001.png", {0.f, -0.5f}, [this](Node*) {
		GameManager::getInstance()->setGameVariable("0069", true);
		updateCommentModeButtons();
		loadPage(0, false);
	});
	_timeBtn = iconBtn("GJ_timeIcon_001.png", {0.f, -1.f}, [this](Node*) {
		GameManager::getInstance()->setGameVariable("0069", false);
		updateCommentModeButtons();
		loadPage(0, false);
	});
	if (!disabled)   // 2.209 init 0x3cc9e7: the extended / compact toggles only while comments are on
	{
		auto extBtn = iconBtn("GJ_extendedIcon_001.png", {0.f, -1.f}, [this](Node*) {
			GameManager::getInstance()->toggleGameVariable("0089");
			reloadWindow();
		});
		static_cast<ButtonSprite*>(extBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(ext ? "GJ_button_02.png" : "GJ_button_01.png"));
		auto smallBtn = iconBtn("GJ_smallModeIcon_001.png", {0.f, -1.5f}, [this](Node*) {
			GameManager::getInstance()->toggleGameVariable("0088");
			GameLevelManager::getInstance()->resetCommentTimersForLevelID(_level->_levelID, 0);
			reloadWindow();
		});
		static_cast<ButtonSprite*>(smallBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(isSmall() ? "GJ_button_02.png" : "GJ_button_01.png"));
	}
	toggles->setPosition({hw - 195.f, hh + 145.f - 110.f});
	toggles->alignItemsVerticallyWithPadding(4.f);
	updateCommentModeButtons();

	// Load Comments (:377439-377460)
	auto loadSpr = ButtonSprite::create("Load Comments", 0, 0, 0.6f, false, bigFont, GameToolbox::getTextureString("GJ_button_01.png"), 25.f);
	_loadBtn = OnlineUI::item(loadSpr, [this](Node*) { loadPage(0, false); });
	_loadBtn->setSizeMult(2.f);
	menu->addChild(_loadBtn);
	_loadBtn->setPosition({hw, hh + rowY});

	_noComments = Label::createWithBMFont(goldFont, "No comments");
	_mainLayer->addChild(_noComments, 10);
	_noComments->setPosition({hw, hh + rowY});
	_noComments->setScale(0.6f);
	_noComments->setVisible(false);

	// info / refresh (:377506-377538)
	auto info = OnlineUI::item("GJ_infoIcon_001.png", [this](Node*) { showLevelInfo(_level); });
	info->setSizeMult(2.f);
	menu->addChild(info);
	info->setPosition({hw + 220.f - 17.f, hh + 145.f - 17.f});
	auto refreshSpr = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
	refreshSpr->setScale(0.6f);
	auto refresh = OnlineUI::item(refreshSpr, [this](Node*) {
		GameLevelManager::getInstance()->resetCommentTimersForLevelID(_level->_levelID, 0);
		loadPage(0, true);
	});
	refresh->setSizeMult(1.5f);
	menu->addChild(refresh);
	refresh->setPosition({hw + 195.f, hh});

	// start (:377484-377505): a cached page loads at once, otherwise the empty list + Load Comments
	const int mode = GameManager::getInstance()->getGameVariable("0069") ? 1 : 0;
	if (disabled)   // 2.209 init 0x3ccfdf: comments off - the empty list only, nothing is requested
	{
		_loadBtn->setVisible(false);
		_loadBtn->setEnabled(false);
		setupCommentsBrowser(nullptr);
	}
	else if (GameLevelManager::getInstance()->getStoredLevelComments(GameLevelManager::getCommentKey(level->_levelID, 0, mode, 0))
		|| GameManager::getInstance()->getGameVariable("0090"))
		loadPage(0, false);
	else
		setupCommentsBrowser(nullptr);
	return true;
}

// updateCommentModeButtons (:376658-376687)
void InfoLayer::updateCommentModeButtons()
{
	const bool likes = GameManager::getInstance()->getGameVariable("0069");
	static_cast<ButtonSprite*>(_likesBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(likes ? "GJ_button_02.png" : "GJ_button_01.png"));
	static_cast<ButtonSprite*>(_timeBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(likes ? "GJ_button_01.png" : "GJ_button_02.png"));
}

// reloadWindow (:377647-377706): the same popup rebuilt in place
void InfoLayer::reloadWindow()
{
	auto parent = getParent();
	if (!parent)
		return;
	const int z = getLocalZOrder();
	auto gm = GameManager::getInstance();
	gm->setGameVariable("0090", true);
	auto fresh = InfoLayer::create(_level);
	gm->setGameVariable("0090", false);
	fresh->setOpacity(getOpacity());
	parent->addChild(fresh, z);
	auto glm = GameLevelManager::getInstance();
	if (glm->_commentDelegate == this) glm->_commentDelegate = fresh;
	removeFromParent();
}

// setupCommentsBrowser (:376169-376247)
void InfoLayer::setupCommentsBrowser(const std::vector<GJComment>* comments)
{
	if (_list)
		_list->removeFromParent();
	_list = nullptr;
	const Size win = Director::getInstance()->getCanvasSize();
	const bool ext = isExtended();
	const float h = ext ? 234.f : 140.f;
	ui::ListView* view = nullptr;
	if (comments)
	{
		view = ui::ListView::create();
		view->setDirection(ui::ScrollView::Direction::VERTICAL);
		view->setBounceEnabled(true);
		view->setScrollBarEnabled(false);
		view->setClippingEnabled(true);
		view->setClippingType(ui::Layout::ClippingType::SCISSOR);
		view->setContentSize({340.f, h});   // CustomListView::create(.., height, width 340, .., type 6)
		const bool small = isSmall();
		const float cellH = CommentCell::cellHeight(small);
		int row = 0;
		for (const auto& c : *comments)
		{
			CommentCell::Options opts;
			opts.level = _level;
			opts.small = small;
			opts.row = row++;
			view->pushBackCustomItem(CommentCell::create(c, opts, 340.f));
		}
		if (comments->size() * cellH <= h)
			view->setBounceEnabled(false);
	}
	_list = CommentCell::createListLayer(view, {191, 114, 62, 255}, 340.f, h);   // GJCommentListLayer::create(.., 0xff3e72bf, 340, h)
	_mainLayer->addChild(_list);
	_list->setPosition({(win.width - 340.f) * 0.5f, (ext ? -4.f : -53.f) + (win.height - h) * 0.5f});   // 2.2081 0x2be8c0
}

// loadPage (:376314-376414)
void InfoLayer::loadPage(int page, bool force)
{
	page = std::max(0, page);
	auto glm = GameLevelManager::getInstance();
	_loadBtn->setVisible(false);
	const int mode = GameManager::getInstance()->getGameVariable("0069") ? 1 : 0;
	_key = GameLevelManager::getCommentKey(_level->_levelID, page, mode, 0);
	_loading->setVisible(true);
	_noComments->setVisible(false);
	_prevBtn->setVisible(page > 0);
	_nextBtn->setVisible(glm->getStoredLevelComments(GameLevelManager::getCommentKey(_level->_levelID, page + 1, mode, 0)) != nullptr);
	_page = page;
	if (auto stored = glm->getStoredLevelComments(_key))
	{
		loadCommentsFinished(*stored, _key);
		return;
	}
	if (!force)
		setupCommentsBrowser(nullptr);
	glm->_commentDelegate = this;
	glm->getLevelComments(_level->_levelID, page, _total, mode, 0, isSmall());
	if (!force)
		_pageLabel->setString(" ");
}

// setupPageInfo (:376558-376623) + updateLevelsLabel (:376526)
void InfoLayer::setupPageInfo(const GameLevelManager::PageInfo& info)
{
	_total = info.total;
	_offset = info.offset;
	_count = info.count;
	_prevBtn->setVisible(_offset != 0);
	_nextBtn->setVisible(_offset + _count < _total);
	_pageLabel->setString(fmt::format("{} to {} of {}", _offset + 1, std::min(_offset + _count, _total), _total));
}

void InfoLayer::loadCommentsFinished(const GameLevelManager::CommentResult& result, const std::string& key)
{
	if (key != _key)
		return;
	setupPageInfo(result.page);
	setupCommentsBrowser(&result.comments);
	_loading->setVisible(false);
	_noComments->setVisible(result.comments.empty());
}

void InfoLayer::loadCommentsFailed(const std::string& key)
{
	if (key != _key)
		return;
	_loading->setVisible(false);
	_noComments->setVisible(true);
}

// InfoLayer::onLevelInfo (:375284-375388)
void InfoLayer::showLevelInfo(GJGameLevel* level)
{
	std::string text = fmt::format("Uploaded: <cy>{} ago</c>\nUpdated: <cy>{} ago</c>", level->_uploadDate, level->_updateDate);
	if (level->_starsRequested > 0)
		text += fmt::format("\n{} Requested: <cy>{}</c>", level->_length == 5 ? "Moons" : "Stars", level->_starsRequested);
	if (level->_copiedID != 0)
		text += fmt::format("\nOriginal: <cy>{}</c>", level->_copiedID);
	AlertLayer::create("Level Info", text, "OK", 320.f, nullptr)->show();
}

// InfoLayer::onComment (2.209 0x3cdcc0), level comments: no account -> account popup; first time (gv 0012) -> "Comment Rules" (380 wide);
// "c_<levelID>" within 15 s -> "Too fast" (300); else ShareCommentLayer("Add Comment", 100, 0, levelID), +0x334 = normal %. TODO(decomp): history / mod branches, mod level 2's 140.
void InfoLayer::onComment()
{
	if (GameToolbox::accountID() <= 0)
	{
		AlertLayer::create("Account Needed", "You need to be <cg>logged in</c> to an <cl>account</c> to post <cg>comments</c>.",
			"OK", 380.f, nullptr)->show();
		return;
	}
	auto gm = GameManager::getInstance();
	if (!gm->getGameVariable("0012"))
	{
		gm->setGameVariable("0012", true);
		AlertLayer::create("Comment Rules",
			"1. Do <cr>not</c> spam.\n2. Do <cr>not</c> harass other players.\n3. Do <cr>not</c> post inappropriate or "
			"controversial content.\n4. Do <cr>not</c> try to bypass these rules.\n<cy>These rules and their enforcement are "
			"entirely at Moderators' discretion.</c>",
			"Next", 380.f, [this](Node*) { onComment(); })->show();
		return;
	}
	if (!_level)
		return;
	const int levelID = _level->_levelID;
	const int left = GameLevelManager::getInstance()->getTimeLeft(fmt::format("c_{}", levelID), 15.f);
	if (left >= 1 && left <= 15)
	{
		AlertLayer::create("Too fast", fmt::format("Please wait {} seconds before posting a new comment!", left), "OK", 300.f,
			nullptr)->show();
		return;
	}
	auto layer = ShareCommentLayer::create("Add Comment", 100, 0, levelID, "");
	layer->percentValue = _level->getNormalPercent();
	layer->show();
}

// commentUploadFinished (0x3cf880): our level's upload -> gv "0069" = 0, mode buttons, page 0 reloaded
void InfoLayer::commentUploadFinished(int id)
{
	if (!_level || id != _level->_levelID)
		return;
	GameManager::getInstance()->setGameVariable("0069", false);
	updateCommentModeButtons();
	loadPage(0, false);
}

// commentUploadFailed (0x3cf940): our level and the "-1" failure -> "Failed" (250 wide)
void InfoLayer::commentUploadFailed(int id, GameLevelManager::CommentError error)
{
	if (!_level || id != _level->_levelID || error != GameLevelManager::CommentError::Failed)
		return;
	AlertLayer::create("Failed", "Comment upload failed. Please try again later.", "OK", 250.f, nullptr)->show();
}
