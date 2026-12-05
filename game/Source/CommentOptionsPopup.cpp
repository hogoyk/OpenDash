#include "CommentOptionsPopup.h"

#include <ctime>

#include "ButtonSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "MenuItemSpriteExtra.h"
#include "ReportPopup.h"
#include "TextAlertPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Device.h"

USING_NS_AX;

namespace
{
	// 0x70150: keeps the well-formed UTF-8 sequences and drops stray bytes and U+00A0
	std::string cleanText(const std::string& s)
	{
		std::string out;
		size_t i = 0;
		while (i < s.size())
		{
			const unsigned char c = (unsigned char)s[i];
			size_t n = 1;
			if ((c & 0xE0) == 0xC0) n = 2;
			else if ((c & 0xF0) == 0xE0) n = 3;
			else if ((c & 0xF8) == 0xF0) n = 4;
			else if (c >= 0x80) { ++i; continue; }
			if (i + n > s.size()) { ++i; continue; }
			bool ok = true;
			for (size_t k = 1; k < n; ++k)
				if (((unsigned char)s[i + k] & 0xC0) != 0x80) { ok = false; break; }
			if (!ok) { ++i; continue; }
			if (!(n == 2 && c == 0xC2 && (unsigned char)s[i + 1] == 0xA0))
				out.append(s, i, n);
			i += n;
		}
		return out;
	}

	// 0x744c0: "%Y-%m-%d %H:%M:%S" in local time, "NA" when it cannot be converted
	std::string dateString(long long t)
	{
		if (t > 0)
		{
			const std::time_t tt = (std::time_t)t;
			if (const std::tm* tm = std::localtime(&tt))
			{
				char buf[32];
				std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tm);
				return buf;
			}
		}
		return "NA";
	}

	// the title / report name: the comment's user name, else the cached name of its accountID
	std::string commentUserName(const GJComment& c)
	{
		if (!c.userName.empty()) return c.userName;
		return GameLevelManager::getInstance()->tryGetUsername(c.accountID);
	}
}

CommentOptionsPopup* CommentOptionsPopup::create(const GJComment& c, bool showReport)
{
	auto ret = new CommentOptionsPopup();
	if (ret && ret->init(c, showReport))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// init 0xc1fc0
bool CommentOptionsPopup::init(const GJComment& c, bool showReport)
{
	if (!initPopup(300.f, 170.f, 1))
		return false;
	comment = c;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;
	const float top = cy + 85.f;

	// title: the user name, else "Comment"; moved down 4
	std::string name = commentUserName(comment);
	if (name.empty()) name = "Comment";
	if (Label* title = addTitle(name)) title->setPosition(title->getPosition() + Vec2(0.f, -4.f));

	// the upload date (key 15) when known, else "<age> ago": chatFont 0.6, black, opacity 150, at (cx, top - 36)
	std::string when;
	if (comment.uploadTime > 0) when = dateString(comment.uploadTime);
	else if (!comment.age.empty()) when = comment.age + " ago";
	if (!when.empty())
	{
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), when);
		label->setScale(0.6f);
		label->setColor({0, 0, 0});
		label->setOpacity(150);
		label->setPosition({cx, top - 36.f});
		_mainLayer->addChild(label, 1);
	}

	// close: GJ_closeBtn_001 at 0.8, size mult 1.5, at (cx - 150 + 8, top - 12)
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	closeBtn->setSizeMult(1.5f);
	_buttonMenu->addChild(closeBtn);
	closeBtn->setPosition(_buttonMenu->convertToNodeSpace({(cx - 150.f) + 8.f, top - 12.f}));

	// copy: threadBtn_copy_001, size mult 1.4, at (cx + 150 - 18, top - 19)
	auto copyBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("threadBtn_copy_001.png"), [this](Node*) { onCopy(); });
	copyBtn->setSizeMult(1.4f);
	_buttonMenu->addChild(copyBtn);
	copyBtn->setPosition(_buttonMenu->convertToNodeSpace({(cx + 150.f) - 18.f, top - 19.f}));

	// the text: TextArea(text, chatFont, 1, 343.75, (0.5, 0.5), 20, colours off) at 0.8, at (cx, cy + 6)
	auto text = EmoteText::create(cleanText(comment.text), "chatFont.fnt", 1.f, 343.75f, {0.5f, 0.5f}, 20.f);
	text->setDisableColor(true);
	text->setScale(0.8f);
	text->setPosition({cx, cy + 6.f});
	_mainLayer->addChild(text, 1);

	// Report: ButtonSprite("Report", 100, 0, 0.7, absolute, bigFont, GJ_button_06, 30), size mult 1.1, at (cx, cy - 85 + 24)
	if (showReport)
	{
		auto reportSpr = ButtonSprite::create("Report", 100, 0, 0.7f, true, GameToolbox::getTextureString("bigFont.fnt"),
											  GameToolbox::getTextureString("GJ_button_06.png"), 30.f);
		auto reportBtn = MenuItemSpriteExtra::create(reportSpr, [this](Node*) { onReport(); });
		reportBtn->setSizeMult(1.1f);
		_buttonMenu->addChild(reportBtn);
		reportBtn->setPosition(_buttonMenu->convertToNodeSpace({cx, (cy - 85.f) + 24.f}));
	}
	_disableTextDelegate = false;
	return true;
}

// 0xc28d0: the cleaned text on the clipboard, then the "Copied to clipboard" toast (0.5 s, 0.6, alpha 150) at z 100
void CommentOptionsPopup::onCopy()
{
	Device::setClipboardText(cleanText(comment.text));
	addChild(TextAlertPopup::create("Copied to clipboard", 0.5f, 0.6f, 150, ""), 100);
}

// 0xc2890: the report popup (if any) shows, then this popup closes
void CommentOptionsPopup::onReport()
{
	if (ReportPopup* popup = createReportPopup(comment))
		popup->show();
	onClose();
}

// 0xbfaf0: type 3 -> SFX (special = levelID), a level comment -> Comment (special = levelID), a type 1 post without level
// -> Post (special = accountID); nameA = the user name or "Comment", nameB = the text, nameC = the user name
ReportPopup* CommentOptionsPopup::createReportPopup(const GJComment& c)
{
	if (c.commentType == 4 || c.commentType == 5)
		return nullptr;
	ReportInfo info;
	if (c.commentType == 3)
	{
		info.type = ReportType::SFX;
		info.special = c.levelID;
	}
	else if (c.levelID != 0)
	{
		info.type = ReportType::Comment;
		info.special = c.levelID;
	}
	else if (c.commentType == 1 && c.accountID > 0)
	{
		info.type = ReportType::Post;
		info.special = c.accountID;
	}
	else
		return nullptr;
	info.targetID = c.commentID;
	const std::string name = commentUserName(c);
	info.nameC = name;
	info.nameA = name.empty() ? std::string("Comment") : name;
	info.nameB = c.text;
	info.reasons = ReportPopup::reasonsForType(info.type);
	return ReportPopup::create(info);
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
	CommentOptionsPopup::create(c, true)->show();
}
