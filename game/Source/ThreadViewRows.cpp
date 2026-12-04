// ThreadViewPopup message rows (GD FUN_1400dfc30 row builder, FUN_1400e0730 cell builder).

#include "ThreadViewRows.h"

#include <algorithm>
#include <ctime>

#ifndef _WIN32
// (MSVC's localtime_s(tm*, const time_t*) on POSIX: localtime_r, arguments swapped)
static inline int localtime_s(std::tm* out, const std::time_t* t) { return localtime_r(t, out) ? 0 : 1; }
#endif
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "ButtonSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "ThreadViewPopup.h"
#include "GameLevelManager.h"
#include "GJThreadManager.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ScrollView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/enums.h"
#include "GameToolbox/nodes.h"
#include "ProfilePage.h"
#include "GJSearchObject.h"
#include "LevelBrowserLayer.h"
#include "axmol/2d/Transition.h"
#include <cctype>
#include "SimplePlayer.h"

using namespace ax;

namespace
{
	std::vector<std::string> explodeComma(const std::string& s)
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			const size_t pos = s.find(',', start);
			if (pos == std::string::npos)
			{
				out.push_back(s.substr(start));
				break;
			}
			out.push_back(s.substr(start, pos - start));
			start = pos + 1;
		}
		return out;
	}

	int toInt(const std::string& s)
	{
		return std::atoi(s.c_str());
	}

	// Row kinds, the GD row type numbers of FUN_1400e0730 (the cell builder switches on them).
	enum RowKind
	{
		kLoadEarlier = 0,
		kDate = 1,
		kUnread = 2,
		kSystem = 3,
		kMessage = 4,
		kLoadNewer = 5,
		kLatest = 6,
	};

	struct Row
	{
		RowKind kind;
		int msg = -1;      // index into the message array
		float height = 0.f;
	};

	// Message area geometry (GD popup+0x340 = 358.667 wide; bubble text width = width - 58 at scale 0.75).
	constexpr float kTextScale = 0.75f;
	constexpr float kBubbleInset = 58.f;
	constexpr float kLineHeight = 18.f;
	constexpr float kRowGap = 4.f;
}

// Pure helpers

// GD FUN_1400df170 (RVA 0xdf170). Fields: [0] type, [1] int argument, [2] name A, [4] name B.
bool threadSystemMessage(const std::string& raw, ThreadSystemText& out)
{
	out = ThreadSystemText{};
	const std::vector<std::string> f = explodeComma(raw);
	if (f.size() < 3)
		return false;
	const std::string& a = f[2];
	const std::string b = f.size() >= 5 ? f[4] : std::string();
	const int type = toInt(f[0]);
	char buf[512];
	auto colour = [&out](unsigned char r, unsigned char g, unsigned char bl) {
		out.r = r;
		out.g = g;
		out.b = bl;
	};
	switch (type)
	{
	case 1:  // "%s added %s"
		std::snprintf(buf, sizeof(buf), "%s added %s", a.c_str(), b.c_str());
		break;
	case 2:  // "%s joined" (name B)
		std::snprintf(buf, sizeof(buf), "%s joined", b.c_str());
		colour(120, 255, 120);
		break;
	case 3:  // "%s left the group chat"
		std::snprintf(buf, sizeof(buf), "%s left the group chat", a.c_str());
		break;
	case 4:  // "%s kicked %s"
		std::snprintf(buf, sizeof(buf), "%s kicked %s", a.c_str(), b.c_str());
		colour(255, 120, 120);
		break;
	case 5:  // owner change: arg < 1 -> "%s is now the owner" (B), else "%s made %s the owner" (A, B)
		if (toInt(f[1]) < 1)
			std::snprintf(buf, sizeof(buf), "%s is now the owner", b.c_str());
		else
			std::snprintf(buf, sizeof(buf), "%s made %s the owner", a.c_str(), b.c_str());
		colour(255, 200, 80);
		break;
	case 6:  // "%s invited %s"
		std::snprintf(buf, sizeof(buf), "%s invited %s", a.c_str(), b.c_str());
		break;
	case 7:  // "%s updated the description"
		std::snprintf(buf, sizeof(buf), "%s updated the description", a.c_str());
		break;
	case 8:  // "%s renamed the group chat"
		std::snprintf(buf, sizeof(buf), "%s renamed the group chat", a.c_str());
		colour(255, 200, 80);
		break;
	case 9:
	case 10:  // "%s started this conversation as an Advisor / a Moderator"
		std::snprintf(buf, sizeof(buf), "%s started this conversation as %s", a.c_str(),
					  type == 10 ? "a Moderator" : "an Advisor");
		colour(120, 200, 255);
		break;
	case 11:  // closed: arg < 1 -> "This conversation was closed", else "%s closed this conversation"
		if (toInt(f[1]) < 1)
			std::snprintf(buf, sizeof(buf), "This conversation was closed");
		else
			std::snprintf(buf, sizeof(buf), "%s closed this conversation", a.c_str());
		break;
	default:
		return false;
	}
	out.text = buf;
	return true;
}

// GD FUN_1400dfc30: localtime64 + strftime "%b %d, %Y"
std::string threadDateText(unsigned long long unixSeconds)
{
	const std::time_t t = static_cast<std::time_t>(unixSeconds);
	std::tm tmv{};
	localtime_s(&tmv, &t);
	char buf[32] = {};
	std::strftime(buf, sizeof(buf), "%b %d, %Y", &tmv);
	return buf;
}

bool threadSameDay(unsigned long long a, unsigned long long b)
{
	const std::time_t ta = static_cast<std::time_t>(a), tb = static_cast<std::time_t>(b);
	std::tm ma{}, mb{};
	localtime_s(&ma, &ta);
	localtime_s(&mb, &tb);
	return ma.tm_year == mb.tm_year && ma.tm_yday == mb.tm_yday;
}

// Row list (GD FUN_1400dfc30 builds the descriptors, FUN_1400e0730 creates the nodes)
void ThreadViewPopup::rebuildRows()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	if (!_list)
	{
		// the message area: 410 x 204, bottom-left at (cx - 205, cy - 145 + 46)
		_list = ui::ScrollView::create();
		_list->setDirection(ui::ScrollView::Direction::VERTICAL);
		_list->setBounceEnabled(true);
		_list->setScrollBarEnabled(false);
		_list->setClippingEnabled(true);
		_list->setClippingType(ui::Layout::ClippingType::SCISSOR);
		_list->setContentSize({_width, _height});
		_list->setAnchorPoint({0.f, 0.f});
		_list->setPosition({cx - _width * 0.5f, (cy - 145.f) + 46.f});
		_layer->addChild(_list, 4);
	}
	ax::Node* inner = _list->getInnerContainer();
	inner->removeAllChildren();

	// --- FUN_1400dfc30: the item list (type, message, height) top to bottom; a cursor starts at -6 and steps down
	struct Item { int type; int msg; float height; bool header; bool spacer; std::string text; };
	std::vector<Item> items;
	if (_hasOlder)
		items.push_back({0, -1, 26.f, false, false, {}});   // "Load earlier" / "More results"
	unsigned long long prevDate = 0;
	int prevSender = -1;
	bool prevSystem = false;
	for (size_t i = 0; i < _messages.size(); ++i)
	{
		const GJThreadMessage& m = _messages[i];
		ThreadSystemText sys;
		const bool system = m.senderID == 0;
		if (system && !threadSystemMessage(m.text, sys))
			continue;   // an unknown system record is skipped
		if (i == 0 || !threadSameDay(prevDate, m.date))
		{
			// date header: 15 high before a system message, else 7
			items.push_back({1, (int)i, system ? 15.f : 7.f, false, false, threadDateText(m.date)});
			prevSender = -1;
		}
		if (system)
		{
			// system line: 28 when the text has a newline, else 16
			items.push_back({3, (int)i, sys.text.find('\n') != std::string::npos ? 28.f : 16.f, false, false, sys.text});
			prevSystem = true;
			prevDate = m.date;
			continue;
		}
		// header unless the same sender wrote within 600 s (never in search results); height = 16 + 8 (unless after a system
		// line) + text (FUN_1400df8b0) + 4
		const bool header = _searchMode || m.senderID != prevSender || (long long)(m.date - prevDate) >= 0x259;
		const bool spacer = header && !prevSystem;
		float textH = 20.f * 0.75f;
		{
			const float scale = 0.75f;
			auto probe = EmoteText::create(m.text, "chatFont.fnt", 1.f, (_width - 58.f) / scale, {0.f, 1.f}, 20.f);
			if (probe) textH = std::max(1, probe->getLineCount()) * 20.f * scale;
		}
		items.push_back({4, (int)i, (spacer ? 8.f : 0.f) + (header ? 16.f : 0.f) + textH + 4.f, header, spacer, {}});
		prevSender = m.senderID;
		prevSystem = false;
		prevDate = m.date;
	}
	if (_hasNewer && !_searchMode)
		items.push_back({5, -1, 26.f, false, false, {}});   // "Load newer" + "Latest"

	float total = 6.f;
	for (const Item& it : items) total += it.height;
	const float contentH = std::max(_height, total);
	_list->setInnerContainerSize({_width, contentH});

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	inner->addChild(menu, 10);
	const std::string chatFont = GameToolbox::getTextureString("chatFont.fnt");
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const int me = GameToolbox::accountID();

	// --- FUN_1400e0730: each item drawn downward from its top (y = item top)
	float cursor = contentH - 6.f;
	for (const Item& it : items)
	{
		const float top = cursor;
		cursor -= it.height;
		switch (it.type)
		{
		case 0:
		case 5:
		{
			// "Load earlier" (search: "More results") / "Load newer" + "Latest" ButtonSprites at top - 12
			auto mk = [&](const char* caption, int width, float x, std::function<void()> cb) {
				auto spr = ButtonSprite::create(caption, width, 0, 0.4f, false, bigFont, GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
				auto item = MenuItemSpriteExtra::create(spr, [cb](Node*) { cb(); });
				item->setScaleMultiplier(1.1f);
				menu->addChild(item);
				item->setPosition(Vec2{x, top - 12.f});
			};
			if (it.type == 0)
				mk(_searchMode ? "More results" : "Load earlier", 90, _width * 0.5f, [this] {
					if (!_messages.empty()) requestLoad((int64_t)_messages.front().messageID, 0, 0);
				});
			else
			{
				mk("Load newer", 90, _width * 0.5f - 62.f, [this] {
					if (!_messages.empty()) requestLoad(0, (int64_t)_messages.back().messageID, 0);
				});
				mk("Latest", 70, _width * 0.5f + 58.f, [this] { requestLoad(0, 0, 0); });
			}
			break;
		}
		case 1:
		{
			// "- %s -" chatFont 0.5 opacity 150 at (W/2, top); a floorLine (white, opacity 125, width W - 20) under it
			auto label = Label::createWithBMFont(chatFont, "- " + it.text + " -");
			label->setScale(0.5f);
			label->setOpacity(150);
			label->setPosition({_width * 0.5f, top});
			inner->addChild(label, 1);
			break;
		}
		case 3:
		{
			// system line: chatFont, limitLabelWidth(W - 30, 0.5, 0.2), its colour, opacity 200, centred
			ThreadSystemText sys;
			threadSystemMessage(_messages[it.msg].text, sys);
			auto label = Label::createWithBMFont(chatFont, it.text);
			GameToolbox::limitLabelWidth(label, _width - 30.f, 0.5f, 0.2f);
			label->setColor({sys.r, sys.g, sys.b});
			label->setOpacity(200);
			label->setPosition({_width * 0.5f, top - it.height * 0.5f + 1.f});
			inner->addChild(label, 1);
			break;
		}
		case 4:
		{
			const GJThreadMessage& m = _messages[it.msg];
			float y = top;
			if (it.spacer) y -= 8.f;
			if (it.header)
			{
				// avatar (FUN_1400e0730): the sender among the members (FUN_1400e41a0), else compact users (+0x4c8), else a grey
				// default cube; scale 0.55
				auto* tm = GJThreadManager::shared();
				const GJUserScore* user = nullptr;
				auto info = _memberInfo.find(m.senderID);   // smoke screens fill this directly
				if (info != _memberInfo.end()) user = &info->second;
				const GJUserScore* member = nullptr;
				if (!user)
					if (auto* list = tm->threadMembers(_thread.threadID))
						for (const auto& u : *list)
							if (u._accountID == m.senderID) { member = &u; break; }
				if (member) user = member;
				if (!user)
					if (auto* list = tm->threadCompactUsers(_thread.threadID))
						for (const auto& u : *list)
							if (u._accountID == m.senderID) { user = &u; break; }
				auto icon = SimplePlayer::create(1);
				icon->setScale(0.55f);
				if (user)
				{
					const GJUserScore& u = *user;
					icon->setColor(GameToolbox::colorForIdx(u._playerColor));
					icon->setSecondColor(GameToolbox::colorForIdx(u._playerColor2));
					icon->tryEnableCustomGlowColor(u._playerColor3);
					icon->m_hasGlowOutline = u._special == 2 || u._accGlow;
					icon->updatePlayerFrame(std::max(1, u._iconID), static_cast<IconType>(u._iconType));
				}
				else
				{
					icon->setColor({125, 125, 125, 255});
					icon->setSecondColor({80, 80, 80, 255});
				}
				icon->updateColors();
				icon->setPosition({17.f, y - 14.f});
				inner->addChild(icon, 1);
				// name (FUN_1400e3d30): own name ("You" when empty), the DM partner's, a member's, else tryGetUsername ("?")
				std::string name;
				if (m.senderID == me)
				{
					name = GameToolbox::accountName();
					if (name.empty()) name = "You";
				}
				else if (_thread.isDM && m.senderID == _thread.ownerID)
					name = _thread.name;
				else if (info != _memberInfo.end())
					name = info->second._userName;
				else if (member)
					name = member->_userName;
				else
				{
					name = GameLevelManager::getInstance()->tryGetUsername(m.senderID);
					if (name.empty()) name = "?";
				}
				// name: bigFont limitLabelWidth(150, 0.35, 0.2), own (100,255,100) else (255,200,80), a profile button
				auto nameLabel = Label::createWithBMFont(bigFont, name);
				GameToolbox::limitLabelWidth(nameLabel, 150.f, 0.35f, 0.2f);
				nameLabel->setColor(m.senderID == me ? Color32(100, 255, 100, 255) : Color32(255, 200, 80, 255));
				const float nameW = nameLabel->getContentSize().width * nameLabel->getScale();
				const int sender = m.senderID;
				auto nameItem = OnlineUI::item(nameLabel, [sender](Node*) {
					if (sender > 0) ProfilePage::create(sender, false)->show();
				});
				menu->addChild(nameItem);
				nameItem->setPosition(Vec2{32.f + nameW * 0.5f, y - 7.f});
				// time "%d:%02d %s" (12 h, AM / PM) chatFont 0.5 opacity 150, anchor (0,0.5) at (32 + w + 5, y - 8)
				const std::time_t t = static_cast<std::time_t>(m.date);
				std::tm tmv{};
				localtime_s(&tmv, &t);
				int hour = tmv.tm_hour % 12;
				if (hour == 0) hour = 12;
				char buf[32];
				std::snprintf(buf, sizeof(buf), "%d:%02d %s", hour, tmv.tm_min, tmv.tm_hour < 12 ? "AM" : "PM");
				auto time = Label::createWithBMFont(chatFont, buf);
				time->setAnchorPoint({0.f, 0.5f});
				time->setScale(0.5f);
				time->setOpacity(150);
				time->setPosition({32.f + nameW + 5.f, y - 8.f});
				inner->addChild(time, 1);
				y -= 16.f;
			}
			// text: chatFont 0.75 at (32, y); deleted -> grey with a "deleted" tag. FUN_1400e32d0 / FUN_1400e3880: "l_<id>" /
			// "li_<id>" become "Level <id>" / "List <id>" links (here one tap target opening the first)
			std::string shown;
			int64_t linkID = 0;
			bool linkIsList = false;
			std::vector<TextArea::ColorRun> linkRuns;   // FUN_1400e3880: link letters in (255,200,80); at most 5 links
			{
				size_t pos = 0;
				const std::string& src = m.text;
				while (pos < src.size())
				{
					const bool wordStart = pos == 0 || src[pos - 1] == ' ' || src[pos - 1] == '\n';
					const bool isList = wordStart && src.compare(pos, 3, "li_") == 0;
					const bool isLevel = wordStart && !isList && src.compare(pos, 2, "l_") == 0;
					if ((isList || isLevel) && linkRuns.size() < 5)
					{
						size_t d = pos + (isList ? 3 : 2), e = d;
						while (e < src.size() && std::isdigit((unsigned char)src[e])) ++e;
						if (e > d && (e == src.size() || src[e] == ' ' || src[e] == '\n'))
						{
							const long long id = std::atoll(src.substr(d, e - d).c_str());
							const int runStart = (int)shown.size();
							shown += (isList ? "List " : "Level ") + std::to_string(id);
							linkRuns.push_back({runStart, (int)shown.size() - 1, Color32(255, 200, 80, 255)});
							if (!linkID) { linkID = id; linkIsList = isList; }
							pos = e;
							continue;
						}
					}
					shown += src[pos++];
				}
			}
			// TextArea +0x259 = 1: chat text shows <c> tags as typed
			auto text = EmoteText::create(shown, "chatFont.fnt", 1.f, (_width - 58.f) / 0.75f, {0.f, 1.f}, 20.f);
			if (text)
			{
				text->setDisableColor(true);
				if (!linkRuns.empty())
					text->setRawColorRuns(linkRuns);
			}
			if (text && linkID)
			{
				auto area = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
				area->setOpacity(0);
				area->setScaleX(text->getContentSize().width * 0.75f / 60.f);
				area->setScaleY(text->getContentSize().height * 0.75f / 60.f);
				auto tap = OnlineUI::item(area, [linkID, linkIsList](Node*) {
					auto search = GJSearchObject::create(kGJSearchTypeSearch, std::to_string(linkID));
					if (linkIsList) search->_searchMode = 1;
					Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
				});
				tap->setScaleMultiplier(1.f);
				menu->addChild(tap, -1);
				tap->setPosition(Vec2{32.f + text->getContentSize().width * 0.75f * 0.5f,
					y - text->getContentSize().height * 0.75f * 0.5f});
			}
			if (text)
			{
				text->setAnchorPoint({0.f, 1.f});
				text->setScale(0.75f);
				text->setPosition({32.f, y});
				if (m.isDeleted) text->setColor({150, 150, 150, 255});
				inner->addChild(text, 1);
			}
			if (m.isDeleted)
			{
				auto tag = Label::createWithBMFont(bigFont, "deleted");
				tag->setScale(0.3f);
				tag->setColor({255, 120, 120, 255});
				tag->setAnchorPoint({1.f, 1.f});
				tag->setPosition({_width - 34.f, y});
				inner->addChild(tag, 2);
			}
			// "..." bigFont 0.35 opacity 120 (size mult 1.6) at (W - 16 - w/2, y - h/2) -> ThreadMessageOptionsPopup
			auto dots = Label::createWithBMFont(bigFont, "...");
			dots->setScale(0.35f);
			dots->setOpacity(120);
			const float dw = dots->getContentSize().width * 0.35f, dh = dots->getContentSize().height * 0.35f;
			const GJThreadMessage msgCopy = m;
			auto opts = OnlineUI::item(dots, [msgCopy, me](Node*) {
				ThreadMessageOptionsPopup::create(msgCopy, msgCopy.senderID == me, false, [](ThreadMessageAction) {})->show();
			});
			opts->setSizeMult(1.6f);
			menu->addChild(opts);
			opts->setPosition(Vec2{_width - 16.f - dw * 0.5f, y - dh * 0.5f});
			break;
		}
		}
	}
	refreshEmpty();
	_list->jumpToBottom();
}
