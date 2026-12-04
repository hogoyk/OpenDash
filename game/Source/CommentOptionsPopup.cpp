#include "CommentOptionsPopup.h"

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "axmol/platform/Device.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "MenuItemSpriteExtra.h"
#include "ReportPopup.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

CommentOptionsPopup* CommentOptionsPopup::create(const GJComment& c, bool own)
{
	auto ret = new CommentOptionsPopup();
	if (ret && ret->init(c, own))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// CommentOptionsPopup::init (FUN_1400c1130, 2.209 0xc1130): SetupTriggerPopup::init(170, 300), copy (threadBtn_copy_001), close
// (GJ_closeBtn_001 0.8), Report (GJ_button_06, height 30, scale 0.7) and Delete for the owner.
bool CommentOptionsPopup::init(const GJComment& c, bool own)
{
	if (!PopupLayer::init())
		return false;
	comment = c;
	isOwn = own;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;
	const float W = 300.f, H = 170.f;   // SetupTriggerPopup::init(this, 170, ..., 300) (the arguments as stored)
	const float top = cy + H * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
	bg->setContentSize({W, H});
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg);

	// title "Comment" (SetupTriggerPopup::addTitle)  TODO(decomp): exact title y
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Comment");
	title->setPosition({cx, top - 22.f});
	_mainLayer->addChild(title, 10);

	_buttonMenu = GDMenu::create();
	_buttonMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_buttonMenu, 30);

	// close: GJ_closeBtn_001, sprite scale 0.8 (FUN_1400c1130 ..., DAT 0.8), at (cx - 150 + 8, top - 12)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node* s) { onClose(s); });
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(_buttonMenu->convertToNodeSpace({cx - 150.f + 8.f, top - 12.f}));

	// copy: threadBtn_copy_001.png copies the comment text (TODO(decomp): exact position, FUN_1400c1130 +0x1a0)
	auto copyBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("threadBtn_copy_001.png"),
		[this](Node* s) { onCopy(s); });
	_buttonMenu->addChild(copyBtn);
	copyBtn->setPosition(_buttonMenu->convertToNodeSpace({cx + W * 0.5f - 18.f, top - 18.f}));

	// the comment body (TextArea, chatFont, width 343.75 from the call args, 20 line height)
	// TODO(decomp): scale and anchor of the TextArea (FUN_1400c1130 at 0xc17cc).
	auto text = TextArea::create(comment.text.empty() ? std::string(" ") : comment.text, "chatFont.fnt", 0.6f,
		W - 40.f, {0.5f, 0.5f}, 14.f);
	text->setPosition({cx, cy + 6.f});
	_mainLayer->addChild(text, 6);

	// Report: ButtonSprite("Report", 100), GJ_button_06, height 30, scale 0.7 (FUN_1400c1130 0xc1844 / 0xc189d)
	// TODO(decomp): exact width / position of the Report button (args at 0xc1844..0xc193a).
	auto reportSpr = ButtonSprite::create("Report", 100, 0, 0.7f);
	auto reportBtn = MenuItemSpriteExtra::create(reportSpr, [this](Node* s) { onReport(s); });
	_buttonMenu->addChild(reportBtn);
	reportBtn->setPosition(_buttonMenu->convertToNodeSpace({cx, cy - H * 0.5f + 24.f}));

	// Delete for the owner (TODO(decomp): the owner branch of FUN_1400c1130, which the GameLevelManager::
	// deleteComment(commentID, cType, levelID) call at 0x23dfb0 serves; cType 0 = level comment).
	return true;
}

void CommentOptionsPopup::onClose(ax::Node*)
{
	close();
}

// copy (the comment's text on the clipboard; GD copies the decoded comment)
void CommentOptionsPopup::onCopy(ax::Node*)
{
	Device::setClipboardText(comment.text);
}

// Report (FUN_1400c1130 -> ReportPopup): ReportType 3, targetID = comment id, special = level id, nameA = user name, nameB = text.
// TODO(decomp): confirm the exact ReportInfo fields GD fills for comments (the 0x1537e0 caller path).
void CommentOptionsPopup::onReport(ax::Node*)
{
	ReportInfo info;
	info.type = ReportType::Comment;
	info.targetID = comment.commentID;
	info.special = comment.levelID;
	info.nameA = comment.userName;
	info.nameB = comment.text;
	info.reasons = ReportPopup::reasonsForType(ReportType::Comment);
	if (auto popup = ReportPopup::create(info))
		popup->show();
}

// ---- smoke entry (shr_opts) ----
#include "SmokeRegistry.h"
OD_SMOKE_UI(shr_opts)
{
	GJComment c;
	c.levelID = 1;
	c.commentID = 4242;
	c.userName = "Solar_Kite";
	c.text = "Nice level, the wave part is great!";
	c.age = "2 days";
	CommentOptionsPopup::create(c, false)->show();
}
