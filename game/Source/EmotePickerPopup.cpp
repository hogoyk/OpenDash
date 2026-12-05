#include "EmotePickerPopup.h"

#include <algorithm>
#include <cctype>
#include <new>
#include <string>
#include <vector>

#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/ListView.h"
#include "axmol/ui/Scale9Sprite.h"
#include "SmokeRegistry.h"

namespace
{
	// Layout constants, all read from the GD 2.209 exe (fval.py on the .rdata/.data addresses noted).
	constexpr float kWidth = 224.f;          // DAT_1408312f0 (224), SetupTriggerPopup::init width arg
	constexpr float kCell = 26.f;            // DAT_140830fc0 (26): button cell pitch and item size
	constexpr float kHalfCell = 13.f;        // DAT_140830ee4 (13): item anchor offset / row centre offset
	constexpr float kEmoteH = 20.f;          // DAT_140830f7c (20): FUN_14007f090(sprite, 20, 0) target height
	constexpr float kSideMargin = 8.f;       // DAT_140830e9c (8): columns = (W - 8) / 26
	constexpr float kTopPad = -4.f;          // DAT_140831718 (-4): first row top
	constexpr float kRowStep = -26.f;        // DAT_140831834 (-26)
	constexpr float kGroupGap = -38.f;       // DAT_140831034 (38): subtracted after the recent row
	constexpr float kSeparatorGap = -12.f;   // DAT_1408317b0 (-12): extra gap at a separator record
	constexpr float kBottomPad = 5.f;        // DAT_140830e38 (5): content height = 5 - lastRowY
	constexpr float kMaxContentH = 150.f;    // DAT_140831224 (150): SetupTriggerPopup height clamp
	constexpr float kScreenPad = 50.f;       // DAT_140831078 (50): (winH - 50 - ownerH - 10)
	constexpr float kScreenSub = 10.f;       // DAT_140830eb4 (10)
	constexpr float kHeightAdd = 11.f;       // DAT_140830ebc (11)
	constexpr float kAnchorGap = 14.f;       // DAT_140830ef8 (14): gap between anchor and popup edge
	constexpr int kRecentTagBase = 100000;   // FUN_140122740: recent buttons tagged 100000 + table index
	constexpr int kRecentCap = 16;           // FUN_14027f4e0: loop breaks when 16 entries are kept
	constexpr int kDimOpacity = 90;          // FUN_140123110: 0x5a when no more emotes can be inserted

	// std::string split on ',' (GD FUN_1401c3580 / FUN_140121d40). An empty trailing token is dropped.
	std::vector<std::string> splitComma(const std::string& s)
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			size_t p = s.find(',', start);
			std::string tok = s.substr(start, p == std::string::npos ? std::string::npos : p - start);
			if (!tok.empty() || p != std::string::npos)
				out.push_back(tok);
			if (p == std::string::npos)
				break;
			start = p + 1;
		}
		return out;
	}

	// GD FUN_14027f4e0: the new recent list is [name] + the previous entries that are not name (non-empty only),
	// capped at kRecentCap entries.
	void addRecentEmote(const std::string& name)
	{
		const std::string old = GameManager::getInstance()->get<std::string>("recentEmotes");
		std::string out = name;
		int kept = 1;
		for (const std::string& p : splitComma(old))
		{
			if (kept > kRecentCap - 1)
				break;
			if (p.empty() || p == name)
				continue;
			out += ',';
			out += p;
			++kept;
		}
		GameManager::getInstance()->set<std::string>("recentEmotes", out);
	}

	// GD FUN_14007f090(sprite, targetH, maxW): scale to targetH (optionally capped by maxW), times the record factor,
	// then shift by the record offset (X negated when flipX) scaled by the sprite scale.
	void fitEmote(ax::Sprite* sprite, const EmoteInfo* info, float targetH, float maxW)
	{
		const ax::Size cs = sprite->getContentSize();
		if (cs.height <= 0.f)
			return;
		float s = targetH / cs.height;
		if (maxW > 0.f)
		{
			const float f = (targetH * maxW) / cs.width;
			if (f <= s)
				s = f;
		}
		sprite->setScale(s * info->factor);
		const float ox = info->flipX ? -info->offsetX : info->offsetX;
		const float oy = info->offsetY;
		const float sc = sprite->getScale();
		sprite->setPosition(sprite->getPosition() + ax::Vec2(ox * sc, oy * sc));
	}
}

// GD EmotePickerDelegate-less factory: FUN_140122440 with owner == 0.
EmotePickerPopup* EmotePickerPopup::create(EmotePickerDelegate* delegate)
{
	return createForInput(nullptr, nullptr, 0, 0, delegate);
}

// GD FUN_140122440 (2.209 RVA 0x122440): owner/anchor/limits, base popup, populate, layout, opacity.
EmotePickerPopup* EmotePickerPopup::createForInput(GDTextInput* owner, const ax::Vec2* anchor, int maxEmotes,
                                                   int maxLength, EmotePickerDelegate* delegate)
{
	auto ret = new (std::nothrow) EmotePickerPopup();
	if (ret && ret->init(owner, anchor, maxEmotes, maxLength, delegate))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// init 0x123970 (an EditorWindowPopup, init 0x17dde0, window id 2): width 224, height min(150, winH - 60) + 11; centred,
// or above / below the anchor point depending on its screen half, kept 6 inside the screen.
bool EmotePickerPopup::init(GDTextInput* owner, const ax::Vec2* anchor, int maxEmotes, int maxLength,
                            EmotePickerDelegate* delegate)
{
	if (!PopupLayer::init())
		return false;

	_owner = owner;
	_delegate = delegate;
	_maxEmotes = maxEmotes;
	_maxLength = maxLength;

	const ax::Size win = ax::Director::getInstance()->getVisibleSize();
	// The soft-keyboard branch (0x909780, the height CCTextInputNode::keyboardWillShow stores: top-right placement) is not
	// ported: OpenDash tracks no keyboard height. The saved window state (GameManager +0x478 "ws_" key 2 with v == 1, which
	// skips the anchor placement) and dragging the window are not ported.
	const float h = std::min(kMaxContentH, win.height - kScreenPad - kScreenSub) + kHeightAdd;

	float cx = win.width * 0.5f;
	float cy = win.height * 0.5f;
	if (anchor)
	{
		cx = anchor->x;
		if (win.height * 0.5f <= anchor->y)
			cy = (anchor->y - kAnchorGap) - h * 0.5f;
		else
			cy = (anchor->y + kAnchorGap) + h * 0.5f;
		// 0x17eaa0: kept 6 inside the screen (the middle when it cannot fit); no editor toolbar under this window
		const ax::Vec2 org = ax::Director::getInstance()->getVisibleOrigin();
		const float minX = (org.x + 6.f) + kWidth * 0.5f, maxX = ((org.x + win.width) - 6.f) - kWidth * 0.5f;
		const float minY = (org.y + 6.f) + h * 0.5f, maxY = ((org.y + win.height) - 6.f) - h * 0.5f;
		if (minX > maxX) cx = (maxX + minX) * 0.5f;
		else if (minX > cx) cx = minX;
		else if (cx > maxX) cx = maxX;
		if (minY > maxY) cy = (maxY + minY) * 0.5f;
		else if (minY > cy) cy = minY;
		else if (cy > maxY) cy = maxY;
	}

	// SetupTriggerPopup::init (0x6070e0) bgType 5: GJ_square05 sized (w, h), tinted (150,150,150), opacity 200
	auto bg = ax::ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square05.png"), ax::Rect(0, 0, 80, 80));
	bg->setContentSize(ax::Size(kWidth, h));
	bg->setColor(ax::Color32(150, 150, 150, 255));
	bg->setOpacity(200);
	bg->setPosition({cx, cy});
	_mainLayer->addChild(bg, -2);

	// GJ_deleteIcon_001 at 0.35 on the top-left corner, z 10 (FUN_14017cfd0); a hit (scaled size + 12) closes the picker
	auto del = ax::Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
	del->setScale(0.35f);
	auto delItem = MenuItemSpriteExtra::create(del, [this](ax::Node*) { close(); });
	const ax::Size ds = del->getContentSize() * 0.35f;
	delItem->setContentSize(ds + ax::Size(12.f, 12.f));
	del->setPosition(delItem->getContentSize() * 0.5f);
	auto delMenu = GDMenu::create();
	delMenu->setPosition(ax::Vec2::zero);
	delMenu->addChild(delItem);
	delItem->setPosition({(cx - kWidth * 0.5f) + 4.f, (cy + h * 0.5f) - 4.f});
	_mainLayer->addChild(delMenu, 10);

	// scroll layer (FUN_140080d80) of (w, h - 4) at (left, bottom + 2)
	_scroll = ax::ui::ScrollView::create();
	_scroll->setDirection(ax::ui::ScrollView::Direction::VERTICAL);
	_scroll->setBounceEnabled(true);
	_scroll->setScrollBarEnabled(false);
	_scroll->setContentSize(ax::Size(kWidth, h - 4.f));
	_scroll->setClippingType(ax::ui::Layout::ClippingType::SCISSOR);
	_scroll->setPosition({cx - kWidth * 0.5f, (cy - h * 0.5f) + 2.f});
	_mainLayer->addChild(_scroll, 1);

	_menu = GDMenu::create();
	_menu->setPosition(ax::Vec2::zero);
	_scroll->getInnerContainer()->addChild(_menu);

	rebuildRecents();   // GD FUN_140122740: builds the recent and grid buttons
	layoutGrid();       // GD FUN_140122b20
	refreshButtonOpacity();   // 0x124640
	return true;
}

// GD FUN_140122ff0 (2.209 RVA 0x122ff0): no owner = true; else emote count < limit and one more character fits.
bool EmotePickerPopup::canInsertEmote() const
{
	if (!_owner)
		return true;
	const std::string text = _owner->getString();
	if (EmoteConfig::scan(text, nullptr, _maxEmotes) >= _maxEmotes)
		return false;
	return EmoteConfig::textLength(text, _maxEmotes) + 1 <= _maxLength;
}

// GD FUN_140122740 (2.209 RVA 0x122740): recent buttons (tag 100000 + table index), then one per real record
// (tag = table index); aliases and separators get none.
void EmotePickerPopup::rebuildRecents()
{
	const auto& table = EmoteConfig::table();
	const std::string raw = GameManager::getInstance()->get<std::string>("recentEmotes");
	for (const std::string& tok : splitComma(raw))
	{
		const EmoteInfo* info = EmoteConfig::findByName(tok);
		if (!info || info->alias)
			continue;
		const int idx = (int)(info - table.data());
		if (ax::MenuItem* item = makeEmoteButton(info, kRecentTagBase + idx))
			_recentItems.push_back(item);
	}
	for (int t = 0; t < (int)table.size(); ++t)
	{
		const EmoteInfo& rec = table[t];
		if (!rec.name || rec.alias)
			continue;
		makeEmoteButton(&rec, t);
	}
}

// GD FUN_140122a40 (2.209 RVA 0x122a40): 26x26 item, sprite at (13,13) fit to 20 px; null when the frame is missing.
ax::MenuItem* EmotePickerPopup::makeEmoteButton(const EmoteInfo* info, int tag)
{
	EmoteSprite* sprite = EmoteSprite::create(info);
	if (!sprite)
		return nullptr;
	// GD order: position first, then the fit adds the record offset to it; fit before creating the item so its bounce
	// returns to the fitted scale.
	sprite->setPosition(ax::Vec2(kHalfCell, kHalfCell));
	fitEmote(sprite, info, kEmoteH, 0.f);
	auto item = MenuItemSpriteExtra::create(sprite, [this, info](ax::Node*) { onEmote(info); });
	item->setContentSize(ax::Size(kCell, kCell));
	item->setTag(tag);
	_menu->addChild(item);
	return item;
}

// GD FUN_140122b20 (2.209 RVA 0x122b20): recent row(s), group gap, grid rows with separator gaps; positions in GD
// space (y down from 0), converted to the scroll container.
void EmotePickerPopup::layoutGrid()
{
	int cols = (int)((kWidth - kSideMargin) / kCell);
	if (cols < 3)
		cols = 3;
	const float marginX = (kWidth - (float)cols * kCell) * 0.5f;   // fVar17
	float y = kTopPad;                                                  // fVar16

	struct Placed
	{
		ax::Node* node;
		float x;
		float y;
	};
	std::vector<Placed> placed;
	auto place = [&](ax::Node* n, float x, float gy) { placed.push_back({n, x, gy}); };

	// Recent row(s): GD first loop over the recent buttons.
	int placedCol = 0;   // iVar10
	for (ax::MenuItem* item : _recentItems)
	{
		if (cols <= placedCol)
			y += kRowStep;
		const int c = placedCol < cols ? placedCol : 0;   // iVar12
		place(item, ((float)c + 0.5f) * kCell + marginX, y - kHalfCell);
		placedCol = c + 1;
	}
	if (0 < placedCol)
		y += kGroupGap;

	// Grid: GD second loop over the 261 table records (separator = name null, skipped alias = no button).
	const auto& table = EmoteConfig::table();
	bool any = false;   // bVar2
	int col = 0;        // iVar12 (carried column)
	for (int t = 0; t < (int)table.size(); ++t)
	{
		int next = col;   // iVar10
		if (!table[t].name)
		{
			if (any)
			{
				if (0 < col)
					y += kRowStep;
				y += kSeparatorGap;
				next = 0;
			}
		}
		else if (!table[t].alias)
		{
			if (ax::Node* item = _menu->getChildByTag(t))
			{
				if (cols <= col)
					y += kRowStep;
				next = col < cols ? col : 0;
				place(item, ((float)next + 0.5f) * kCell + marginX, y - kHalfCell);
				any = true;
				next += 1;
			}
		}
		col = next;
	}
	if (0 < col)
		y += kRowStep;

	const float contentH = std::max(kBottomPad - y, _scroll->getContentSize().height);   // 5 - fVar16
	_scroll->setInnerContainerSize(ax::Size(kWidth, contentH));
	for (const Placed& p : placed)
		p.node->setPosition(ax::Vec2(p.x, contentH + p.y));
	_scroll->jumpToTop();
}

// 0x124640: disables and greys every button (opacity 90) when no emote fits. Only on a change of the cached state
// (+0x4a8, starts false), so a full text at open time is not greyed - as in GD.
void EmotePickerPopup::refreshButtonOpacity()
{
	if (!_menu || !_owner)
		return;
	const bool can = canInsertEmote();
	if (can == _canInsertCache)
		return;
	_canInsertCache = can;
	for (ax::Node* child : _menu->getChildren())
	{
		if (auto* item = dynamic_cast<ax::MenuItem*>(child))
			item->setEnabled(can);   // vtable +0x3a8 = CCMenuItem::setEnabled
		if (child->getChildrenCount() == 0)
			continue;
		child->getChildren().at(0)->setOpacity(can ? 255 : kDimOpacity);
	}
}

// GD FUN_140123250 (2.209 RVA 0x123250): records the emote in "recentEmotes"; no text target = delegate + close, else
// inserts ":name:" and stays open.
void EmotePickerPopup::onEmote(const EmoteInfo* info)
{
	if (!canInsertEmote() || !info)
		return;
	addRecentEmote(info->name);
	if (!_owner)
	{
		if (_delegate)
			_delegate->emotePicked(this, info);
		close();
		return;
	}
	_owner->appendText(std::string(":") + info->name + ":");   // FUN_140054f60 (works with the keyboard closed)
	refreshButtonOpacity();
}

void EmotePickerPopup::dismiss()
{
	_owner = nullptr;
	_delegate = nullptr;
	close();
}

// GD FUN_1401235e0 (2.209 RVA 0x1235e0): on teardown the delegate's slot 0 is told the picker closed.
void EmotePickerPopup::onExit()
{
	if (_delegate)
	{
		EmotePickerDelegate* d = _delegate;
		_delegate = nullptr;
		d->emotePickerClosed(this);
	}
	PopupLayer::onExit();
}


// Smoke: the recent row is filled from the first 12 real emote names (in memory only, never saved).
OD_SMOKE_UI(emo_picker)
{
	const auto& table = EmoteConfig::table();
	std::string recent;
	int n = 0;
	for (const EmoteInfo& r : table)
	{
		if (!r.name || r.alias)
			continue;
		if (n++ >= 12)
			break;
		if (!recent.empty())
			recent += ',';
		recent += r.name;
	}
	GameManager::getInstance()->set<std::string>("recentEmotes", recent);
	EmotePickerPopup::create(nullptr)->show();
}
