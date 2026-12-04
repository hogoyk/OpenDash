#include "ProfilePopups.h"

#include <MenuItemSpriteExtra.h>

#include "axmol/ui/Scale9Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "OnlineUI.h"

#include <vector>

USING_NS_AX;

MyStuffPopup* MyStuffPopup::create(const GJUserScore& score)
{
	MyStuffPopup* pRet = new MyStuffPopup();

	if (pRet && pRet->init(score))
	{
		pRet->autorelease();
		return pRet;
	}

	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// FUN_140558ba0 (2.209 RVA 0x558ba0). Positions = GD's float constants (gdcallargs), cx = W/2, cy = H/2.
bool MyStuffPopup::init(const GJUserScore& score)
{
	if (!PopupLayer::init()) return false;
	_score = score;
	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f;
	const float cy = winSize.height * 0.5f;

	// bg: GJ_square01, rect (0,0,80,80), 240 x 100, z -1
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({ 240.0f, 100.0f });
	bg->setPosition({ cx, cy });
	_mainLayer->addChild(bg, -1);

	// the menu sits at the origin (CCMenu::create); items are placed in its space
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	// title "My Socials": goldFont, scale 0.7, (cx, cy+50-22), z 5
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "My Socials");
	title->setScale(0.7f);
	title->setPosition({ cx, (cy + 50.0f) - 22.0f });
	_mainLayer->addChild(title, 5);

	// close: GJ_closeBtn scale 0.8, press 1.6, at (cx-120+4, cy+50-4)
	auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSprite->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { close(); });
	closeBtn->setScaleMultiplier(1.6f);
	menu->addChild(closeBtn);
	closeBtn->setPosition(menu->convertToNodeSpace({ (cx - 120.0f) + 4.0f, (cy + 50.0f) - 4.0f }));

	// one button per non-empty link, in GD's order (YouTube, Twitter, Twitch, TikTok, Instagram); press 1.2
	const char* icons[5] = { "gj_ytIcon_001.png", "gj_twIcon_001.png", "gj_twitchIcon_001.png",
		"gj_instaIcon_001.png", "gj_tiktokIcon_001.png" };
	const int order[5] = { 0, 1, 2, 4, 3 };   // decomp order: yt, tw, twitch, tiktok (0x280), insta (0x260)
	std::vector<Node*> items;
	for (int kind : order)
	{
		if (socialURL(_score, kind).empty())
			continue;
		auto item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName(icons[kind]),
			[this](Node* sender) {
				Application::getInstance()->openURL(socialURL(_score, sender->getTag()));
			});
		item->setTag(kind);
		item->setScaleMultiplier(1.2f);
		menu->addChild(item);
		items.push_back(item);
	}

	// GameToolbox::alignItemsHorisontally(array, 9, menu-space (cx, cy-10))
	OnlineUI::alignItemsHorisontally(items, 9.0f, menu->convertToNodeSpace({ cx, cy - 10.0f }));
	return true;
}

// FUN_14054c470 (2.209 RVA 0x54c470)
std::string MyStuffPopup::socialURL(const GJUserScore& score, int kind)
{
	switch (kind)
	{
		case 0:
		{
			// a 24-char channel id starting with "UC" links /channel/, anything else /@name
			const bool channel = score._youTube.size() == 24 && score._youTube.compare(0, 2, "UC") == 0;
			return (channel ? "https://www.youtube.com/channel/" : "https://www.youtube.com/@") + score._youTube;
		}
		case 1: return "https://www.twitter.com/" + score._twitter;
		case 2: return "https://www.twitch.tv/" + score._twitch;
		// TODO(decomp): Instagram (score +0x260) and TikTok (+0x280) need GJUserScore fields not parsed yet
		case 3:
		case 4:
		default:
			return "";
	}
}

// Smoke screen (OPENDASH_SMOKE=ui:prof_socials)
#include "SmokeRegistry.h"
OD_SMOKE_UI(prof_socials)
{
	GJUserScore canned;
	canned._youTube = "UCabcdefghijklmnopqrstu";
	canned._twitter = "robtop";
	canned._twitch = "robtop";
	MyStuffPopup::create(canned)->show();
}
