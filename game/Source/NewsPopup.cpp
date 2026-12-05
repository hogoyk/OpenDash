// GD 2.209 NewsPopup (see NewsPopup.h). Reference: references/decomps/gd-2.209-ghidra/out/news209.cpp (0x49a000-0x49e100) +
// tools/gdcallargs.py for the float arguments Ghidra drops.
#include "NewsPopup.h"

#include <algorithm>
#include <cstdio>
#include <new>

#include <fmt/format.h>

#include "AlertLayer.h"
#include "CommentCell.h"
#include "EmoteSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "SmokeRegistry.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/ui/ScrollView.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

namespace
{
	constexpr float kWidth = 420.f, kHeight = 280.f;     // GJ_square01 (DAT_1408313ec / DAT_140831350)
	constexpr float kListW = 340.f, kListH = 232.f;      // the GJCommentListLayer / scroll (DAT_14083139c / DAT_140831308)
	constexpr float kMargin = 20.f;                      // DAT_140830f7c: left edge of the page content
	constexpr float kTextScale = 0.75f;                  // DAT_140830994
	constexpr float kLineHeight = 20.f;                  // the TextArea's line height (xmm11 = 20)
}

NewsPopup* NewsPopup::create()
{
	auto ret = new (std::nothrow) NewsPopup();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

NewsPopup* NewsPopup::create(std::vector<GJNewsEntry> entries, std::vector<std::string> headers, int seenID)
{
	auto ret = new (std::nothrow) NewsPopup();
	if (!ret)
		return nullptr;
	ret->_fixed = true;
	ret->_news = std::move(entries);
	ret->_headers = std::move(headers);
	ret->_lastReadID = seenID;
	if (!ret->init())
	{
		delete ret;
		return nullptr;
	}
	ret->autorelease();
	return ret;
}

// FUN_14049a800 (destructor): leaves the delegates, drops the image textures it loaded
NewsPopup::~NewsPopup()
{
	MusicDownloadManager::getInstance()->removeListener(this);
	for (const auto& path : _loadedTextures)
		Director::getInstance()->getTextureCache()->removeTextureForKey(path);
}

bool NewsPopup::init()
{
	// FLAlertLayer::init(150)
	if (!PopupLayer::init())
		return false;
	// +0x254 (2.209 m_noElasticity) = 1: shown without the scale-in
	_noElasticity = true;

	auto mdm = MusicDownloadManager::getInstance();
	if (!_fixed && !mdm->newsLoadedFromDisk())
	{
		mdm->markNewsLoadedFromDisk();
		if (mdm->getNews().empty())
			mdm->loadNews();
	}
	MusicDownloadManager::Listener l;
	l.newsLoaded = [this] { reloadNews(); };   // FUN_14049d220: musicActionFinished(11)
	// FUN_14049d240: while there is nothing to show, the loading label tells why
	l.newsFailed = [this](int code) {
		if (!_loadingLabel || !_news.empty())
			return;
		if (code == 9 || code == 11)
			_loadingLabel->setString("Could not load news.");
		else if (code == 10)
			_loadingLabel->setString("No news yet!");
	};
	// FUN_14049d290 / FUN_14049d320: an image of the shown page arrived / failed -> the page is built again
	l.newsImageFinished = [this](const std::string& file) {
		_failedImages.erase(file);
		if (pageHasImage(_page, file))
			showPage(_page);
	};
	l.newsImageFailed = [this](const std::string& file) {
		_failedImages.insert(file);
		if (pageHasImage(_page, file))
			showPage(_page);
	};
	if (!_fixed)
		mdm->addListener(this, std::move(l));
	if (!_fixed && mdm->getNews().empty())
		mdm->resetNewsChecked();

	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 c{win.width * 0.5f, win.height * 0.5f};

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({kWidth, kHeight});
	bg->setPosition(c);
	_mainLayer->addChild(bg, -1);

	// dailyLevelCorner_001 in the four corners (z 8): bottom-left, top-left (flipY), top-right (flipX + flipY),
	// bottom-right (flipX)
	const Vec2 corners[4] = {{-185.f, -116.f}, {-185.f, 115.f}, {185.f, 115.f}, {185.f, -116.f}};
	for (int i = 0; i < 4; i++)
	{
		auto corner = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
		_mainLayer->addChild(corner, 8);
		corner->setFlippedX(i == 2 || i == 3);
		corner->setFlippedY(i == 1 || i == 2);
		corner->setPosition(c + corners[i]);
	}

	_headerLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "News");
	_headerLabel->setScale(0.9f);
	_headerLabel->setPosition({c.x, (c.y + kHeight * 0.5f) - 17.f});
	_mainLayer->addChild(_headerLabel, 3);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	_buttonMenu = menu;

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.2f);
	closeBtn->setPosition({(c.x - kWidth * 0.5f) + 6.f, (c.y + kHeight * 0.5f) - 6.f});
	menu->addChild(closeBtn);

	// the arrows sit 28 outside the frame, kept 20 inside the screen
	_prevBtn = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) {
		if (_page > 0)
			showPage(_page - 1);
	});
	_prevBtn->setSizeMult(1.5f);
	_prevBtn->setPosition({std::max((c.x - kWidth * 0.5f) - 28.f, 20.f), c.y});
	menu->addChild(_prevBtn);
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setFlippedX(true);
	_nextBtn = MenuItemSpriteExtra::create(nextSpr, [this](Node*) {
		if (_page < (int)_news.size() - 1)
			showPage(_page + 1);
	});
	_nextBtn->setSizeMult(1.5f);
	_nextBtn->setPosition({std::min(c.x + kWidth * 0.5f + 28.f, win.width - 20.f), c.y});
	menu->addChild(_nextBtn);

	// GJCommentListLayer(null, (0,0,0,50), 340, 232) at (cx - 170, cy - 140 + 12), z 4; the scroll layer (FUN_140080d80)
	// in it at z 6
	const Vec2 listPos{c.x - kListW * 0.5f, (c.y - kHeight * 0.5f) + 12.f};
	_scroll = ui::ScrollView::create();
	_scroll->setDirection(ui::ScrollView::Direction::VERTICAL);
	_scroll->setBounceEnabled(true);
	_scroll->setScrollBarEnabled(false);
	_scroll->setClippingEnabled(true);
	_scroll->setClippingType(ui::Layout::ClippingType::SCISSOR);
	_scroll->setAnchorPoint({0.f, 0.f});
	_scroll->setContentSize({kListW, kListH});
	_content = Node::create();
	_scroll->getInnerContainer()->addChild(_content);
	auto list = CommentCell::createListLayer(_scroll, Color32(0, 0, 0, 50), kListW, kListH);
	list->setPosition(listPos);
	_mainLayer->addChild(list, 4);

	_pageLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	_pageLabel->setScale(0.5f);
	_pageLabel->setAnchorPoint({1.f, 0.f});
	_pageLabel->setPosition({listPos.x + kListW, listPos.y + kListH + 5.f});
	_mainLayer->addChild(_pageLabel, 9);

	// FUN_14049d3c0: Left (0x25) / Right (0x27) page through
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode code, Event*) {
		if (code == EventKeyboard::KeyCode::KEY_LEFT_ARROW)
		{
			if (_page > 0)
				showPage(_page - 1);
		}
		else if (code == EventKeyboard::KeyCode::KEY_RIGHT_ARROW)
		{
			if (_page < (int)_news.size() - 1)
				showPage(_page + 1);
		}
	});

	if (_fixed)
	{
		showPage(0);
		return true;
	}
	_lastReadID = GameManager::getInstance()->get<int>("newsLastReadID");
	reloadNews();
	return true;
}

void NewsPopup::reloadNews()
{
	auto mdm = MusicDownloadManager::getInstance();
	_news = mdm->getNews();
	auto gm = GameManager::getInstance();
	if (gm->get<int>("newsLastReadID") < mdm->latestNewsID())
		gm->set<int>("newsLastReadID", mdm->latestNewsID());
	if ((int)_news.size() <= _page)
		_page = 0;
	showPage(_page);
}

void NewsPopup::showPage(int page)
{
	_content->removeAllChildren();
	_pageMenu = nullptr;
	_loadingLabel = nullptr;

	const int count = (int)_news.size();
	const int last = count - 1;
	page = std::min(std::max(page, 0), std::max(last, 0));
	_page = page;
	_prevBtn->setVisible(page > 0);
	_nextBtn->setVisible(page < last);

	float contentH = kListH;
	if (count == 0)
	{
		_pageLabel->setString("");
		_loadingLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Loading news...");
		_loadingLabel->setScale(0.55f);
		_loadingLabel->setPosition({kListW * 0.5f, -kListH * 0.5f});
		_content->addChild(_loadingLabel);
		_scroll->setInnerContainerSize({kListW, contentH});
		_content->setPosition({0.f, contentH});
		_scroll->jumpToTop();
		MusicDownloadManager::getInstance()->checkNews();
		return;
	}

	_pageLabel->setString(fmt::format("{} of {}", page + 1, count));
	if (_fixed && page < (int)_headers.size())
		_headerLabel->setString(_headers[page]);
	const GJNewsEntry& entry = _news[page];

	_pageMenu = GDMenu::create();
	_pageMenu->setPosition(Vec2::zero);
	_content->addChild(_pageMenu, 5);

	auto date = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), entry.date);
	date->setScale(0.45f);
	date->setAnchorPoint({0.f, 1.f});
	date->setPosition({kMargin, -10.f});
	_content->addChild(date);
	if (_lastReadID < entry.id)
	{
		auto newIcon = Sprite::createWithSpriteFrameName("newMusicIcon_001.png");
		newIcon->setPosition({kListW - kMargin, -20.f});
		_content->addChild(newIcon, 6);
	}

	// the title: up to 3 emotes, bigFont limited to 270 (0.62 .. 0.3)
	std::vector<const EmoteInfo*> emotes;
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), EmoteText::labelString(entry.title, 3, emotes));
	const float textW = kListW - 40.f;   // fVar39
	GameToolbox::limitLabelWidth(title, textW - 30.f, 0.62f, 0.3f);
	title->setAnchorPoint({0.f, 1.f});
	title->setPosition({kMargin, -32.f});
	_content->addChild(title);
	EmoteText::addLabelEmotes(title, _content, emotes);
	float y = -32.f - (title->getScale() * title->getContentSize().height + 12.f);

	const float imageW = textW - 10.f;   // fVar40 (290)
	auto mdm = MusicDownloadManager::getInstance();
	for (int i = 0; i < (int)entry.items.size(); i++)
	{
		const GJNewsItem& item = entry.items[i];
		if (item.type == 0)
		{
			// one TextArea (chatFont, wrap (W - 60) / 0.75, scale 0.75) per '\n' line; an empty line is 10 of space
			for (const auto& line : GameToolbox::splitByDelim(item.text, '\n'))
			{
				if (line.empty())
				{
					y -= 10.f;
					continue;
				}
				// (the plain name: EmoteText::init adds the quality suffix itself)
				auto text = EmoteText::create(line, "chatFont.fnt", 1.f,
											  (textW - kMargin) / kTextScale, {0.f, 1.f}, kLineHeight);
				text->setAnchorPoint({0.f, 1.f});
				text->setScale(kTextScale);
				text->setPosition({kMargin, y});
				_content->addChild(text);
				// GD TextArea height = (lines - 1) * line height
				const float h = (float)(std::max(text->getLineCount(), 1) - 1) * kLineHeight;
				y -= (h + kLineHeight) * kTextScale + 4.f;
			}
			y -= 4.f;
		}
		else if (item.type == 2)
		{
			// a link: chatFont (50,200,255) limited to W - 60 (0.75 .. 0.3) in a button its own size
			auto label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), item.text);
			label->setColor(Color32(50, 200, 255, 255));
			GameToolbox::limitLabelWidth(label, textW - kMargin, kTextScale, 0.3f);
			const float w = label->getContentSize().width * label->getScale();
			const float h = label->getContentSize().height * label->getScale();
			auto holder = Sprite::create();
			holder->setContentSize({w, h});
			holder->setCascadeColorEnabled(true);
			label->setPosition({w * 0.5f, h * 0.5f});
			holder->addChild(label);
			auto btn = MenuItemSpriteExtra::create(holder, [this](Node* n) { onItem(n); });
			btn->setTag(i);
			btn->setContentSize({w, h});
			btn->setSizeMult(1.2f);
			btn->setScaleMultiplier(1.f);   // (m_animationEnabled = false)
			btn->setPosition({w * 0.5f + kMargin, y - h * 0.5f});
			_pageMenu->addChild(btn);
			y -= h + 8.f;
		}
		else if (item.type == 1 && item.width > 0 && item.height > 0)
		{
			const float h = ((float)item.height / (float)item.width) * imageW;
			const Vec2 center{kListW * 0.5f, y - h * 0.5f};
			const Vec2 local{imageW * 0.5f, h * 0.5f};
			auto holder = Sprite::create();
			holder->setContentSize({imageW, h});
			holder->setCascadeColorEnabled(true);

			bool shown = false;
			if (mdm->isNewsImageDownloaded(item.file))
			{
				const std::string path = mdm->pathForNewsImage(item.file);
				auto image = Sprite::create(path);
				if (!image)
				{
					// a broken file is deleted and counts as failed
					std::remove(path.c_str());
					_failedImages.insert(item.file);
				}
				else
				{
					_loadedTextures.insert(path);
					image->setScaleX(imageW / image->getContentSize().width);
					image->setScaleY(h / image->getContentSize().height);
					image->setPosition(local);
					holder->addChild(image);
					shown = true;
					if (item.youtube)
					{
						auto play = Sprite::createWithSpriteFrameName("youtubePlayButton_001.png");
						play->setPosition(local);
						play->setScale(1.25f);
						holder->addChild(play, 2);
					}
				}
			}
			if (shown && item.url.empty())
			{
				holder->setPosition(center);
				_content->addChild(holder);
			}
			else
			{
				if (!shown)
				{
					// square02_small (opacity 90) with "Loading..." or, after a failure, "Tap to retry" (0.5, opacity 150)
					auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
					box->setContentSize({imageW, h});
					box->setOpacity(90);
					box->setPosition(local);
					holder->addChild(box);
					const bool failed = _failedImages.contains(item.file);
					auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), failed ? "Tap to retry" : "Loading...");
					label->setScale(0.5f);
					label->setOpacity(150);
					label->setPosition(local);
					holder->addChild(label, 2);
					if (!failed)
						mdm->downloadNewsImage(item.file);
				}
				auto btn = MenuItemSpriteExtra::create(holder, [this](Node* n) { onItem(n); });
				btn->setTag(i);
				btn->setContentSize({imageW, h});
				btn->setSizeMult(1.f);
				btn->setScaleMultiplier(1.f);   // (m_animationEnabled = false)
				holder->setPosition(local);
				btn->setPosition(center);
				_pageMenu->addChild(btn);
			}
			y -= h + 10.f;
		}
	}

	contentH = std::max(kListH, 6.f - y);
	_scroll->setInnerContainerSize({kListW, contentH});
	_content->setPosition({0.f, contentH});
	_scroll->jumpToTop();
	preloadPage(page - 1);
	preloadPage(page + 1);
}

void NewsPopup::preloadPage(int page)
{
	if (page < 0 || page >= (int)_news.size())
		return;
	auto mdm = MusicDownloadManager::getInstance();
	for (const auto& item : _news[page].items)
		if (item.type == 1 && !item.file.empty() && !_failedImages.contains(item.file) && !mdm->isNewsImageDownloaded(item.file))
			mdm->downloadNewsImage(item.file);
}

bool NewsPopup::pageHasImage(int page, const std::string& file) const
{
	if (page < 0 || page >= (int)_news.size())
		return false;
	for (const auto& item : _news[page].items)
		if (item.file == file)
			return true;
	return false;
}

void NewsPopup::onItem(Node* sender)
{
	if (!sender || _page >= (int)_news.size())
		return;
	const auto& items = _news[_page].items;
	const int idx = sender->getTag();
	if (idx < 0 || idx >= (int)items.size())
		return;
	const GJNewsItem item = items[idx];
	auto mdm = MusicDownloadManager::getInstance();
	// an image that is not on disk: tapping retries the download
	if (item.type == 1 && !mdm->isNewsImageDownloaded(item.file))
	{
		_failedImages.erase(item.file);
		mdm->downloadNewsImage(item.file);
		showPage(_page);
		return;
	}
	if (item.url.empty())
		return;
	_url = item.url;

	std::string desc = "Watch this video on <cy>YouTube</c>?";
	if (!item.youtube)
	{
		// the host: after "://", without "www.", up to the first '/'
		std::string host = item.url;
		if (const size_t p = host.find("://"); host.size() >= 3 && p != std::string::npos)
			host = host.substr(p + 3);
		if (host.rfind("www.", 0) == 0)
			host = host.substr(4);
		if (const size_t p = host.find('/'); p != std::string::npos)
			host = host.substr(0, p);
		desc = host.empty() ? "Open this link in your browser?" : fmt::format("Open <cy>{}</c> in your browser?", host);
	}
	// FUN_14049d1e0: "Open" opens the stored link
	AlertLayer::create(item.youtube ? "Open YouTube" : "Open Link", desc, "Cancel", "Open", nullptr, [url = _url](Node*) {
		Application::getInstance()->openURL(url);
	})->show();
}

OD_SMOKE_UI(news) { NewsPopup::create()->show(); }
