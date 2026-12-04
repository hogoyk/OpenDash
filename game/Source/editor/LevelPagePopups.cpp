#include "LevelPagePopups.h"

#include <ctime>

#include <fmt/format.h>
#include <fmt/printf.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "EmotePickerPopup.h"
#include "EmoteSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "LevelInfoLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlatformerControlsPopup.h"
#include "PopupLayer.h"
#include "SetIDPopup.h"
#include "SetupTriggerPopup.h"
#include "TextAlertPopup.h"
#include "TextArea.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
	std::string font(const char* name) { return GameToolbox::getTextureString(name); }

	class SetTextPopup : public PopupLayer, public EmotePickerDelegate
	{
	public:
		static SetTextPopup* create(const std::string& value, const std::string& placeholder, int limit, const std::string& title,
			const std::string& button, bool resetCorner, float yOffset, bool resetLong, int lines, int emotes,
			std::function<void(GDTextInput*)> configure, std::function<void(const std::string&)> closed)
		{
			auto* r = new SetTextPopup();
			r->autorelease();
			r->initLayer(value, placeholder, limit, title, button, resetCorner, yOffset, resetLong, lines, emotes, std::move(configure), std::move(closed));
			return r;
		}
		void onKeyBack() override { finish(true); }   // keyBackClicked 0x3a8740
		void emotePicked(EmotePickerPopup*, const EmoteInfo*) override {}
		void emotePickerClosed(EmotePickerPopup* picker) override { if (_picker == picker) _picker = nullptr; }

	private:
		void initLayer(const std::string& value, const std::string& placeholder, int limit, const std::string& title,
			const std::string& button, bool resetCorner, float yOffset, bool resetLong, int lines, int emotes,
			std::function<void(GDTextInput*)> configure, std::function<void(const std::string&)> closed)
		{
			PopupLayer::init();
			setOpacity(150);
			_noElasticity = true;   // (+0x254)
			_closed = std::move(closed);
			_value = value;
			_limit = limit;
			_emotes = lines > 1 ? emotes : 0;   // (+0x2dc: 0 with one line)
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			const float boxH = lines < 2 ? 30.f : (float)lines * 15.f + 10.f;
			const float height = (boxH - 30.f) + 150.f;
			const float off = yOffset <= 0.f ? 0.f : yOffset;

			auto panel = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setContentSize({300.f, height});
			_mainLayer->addChild(panel, -2);
			panel->setPosition(Vec2(cx, cy + off));

			auto titleLabel = Label::createWithBMFont(font("goldFont.fnt"), title);
			_mainLayer->addChild(titleLabel);
			titleLabel->setScale(0.7f);
			const float half = height * 0.5f;
			titleLabel->setPosition(Vec2(cx, ((cy + half) - 18.f) + off));

			auto ok = ButtonSprite::create(button, 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto okItem = MenuItemSpriteExtra::create(ok, [this](Node*) { finish(false); });
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			menu->addChild(okItem);
			okItem->setPosition(Vec2::zero);
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2(cx, ((cy - half) + 24.f) + off));

			const Vec2 inputAt(cx, cy + 5.f + off);
			const float width = lines > 1 ? 260.f : 200.f;
			auto box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setColor(Color32(0, 0, 0, 255));
			box->setOpacity(100);
			box->setContentSize({width, boxH});
			_mainLayer->addChild(box, -1);
			box->setPosition(inputAt);

			if (lines < 2)
			{
				_input = GDTextInput::create(width, 40.f, placeholder, "bigFont.fnt");
				_input->setMaxLabelScale(0.6f);
				_input->setMaxLabelWidth(width - 10.f);
				_input->setLabelPlaceholderScale(0.5f);
			}
			else
			{
				const float w = width - 8.f, h = boxH - 6.f;
				_input = GDTextInput::create(w, h, placeholder, "chatFont.fnt");
				if (_emotes > 0) _input->setEmoteLimit(_emotes);
				// (FUN_140054880 puts the text area in a scrolling box: not ported, a long text runs past the box)
				if (auto* area = EmoteText::create("", "chatFont.fnt", 1.f, (width - 20.f) / 0.75f, {0.f, 1.f}, 20.f))
				{
					area->setDisableColor(true);
					area->setScale(0.75f);
					_input->addTextArea(area);
					area->setAnchorPoint(Vec2(0.f, 1.f));
					area->setPosition(Vec2(-w * 0.5f + 4.f, h * 0.5f - 2.f));
				}
			}
			_mainLayer->addChild(_input, 20);
			_input->setPosition(inputAt);
			_input->setCharLimit(_emotes > 0 ? _emotes * 17 + limit : limit);
			_input->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
			_input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
			_input->onTextChanged = [this](GDTextInput* in) {
				if (!_disableDelegate) _value = in->getString();
			};
			if (configure) configure(_input);

			auto toMenu = [menu](Vec2 p) { return menu->convertToNodeSpace(p); };
			if (_emotes > 0)
			{
				if (auto easy = EmoteSprite::createByName("easy"))
				{
					easy->fitTo(18.f, 0.f);
					_emoteItem = MenuItemSpriteExtra::create(easy, [this](Node*) { onEmote(); });
					_emoteItem->setSizeMult(1.5f);
					menu->addChild(_emoteItem);
					_emoteItem->setPosition(toMenu(Vec2((cx + 150.f) - 24.f, ((cy - half) + 24.f) + off)));
				}
			}
			if (resetLong)
			{
				auto s = Sprite::createWithSpriteFrameName("GJ_longBtn07_001.png");
				s->setScale(0.54f);
				auto item = MenuItemSpriteExtra::create(s, [this](Node*) { onResetValue(); });
				fitItemToScaledSprite(item);
				item->setSizeMult(1.2f);
				menu->addChild(item);
				item->setPosition(toMenu(Vec2(width * 0.5f + inputAt.x + 16.f, inputAt.y)));
			}
			if (resetCorner)
			{
				auto item = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png"), [this](Node*) { onResetValue(); });
				item->setSizeMult(1.2f);
				menu->addChild(item);
				item->setPosition(toMenu(Vec2((cx + 150.f) - 20.f, ((cy + half) - 20.f) + off)));
			}
			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.8f);
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { finish(true); });
			fitItemToScaledSprite(closeItem);
			menu->addChild(closeItem);
			closeItem->setSizeMult(1.6f);
			closeItem->setPosition(toMenu(Vec2((cx - 150.f) + 10.f, ((cy + half) - 10.f) + off)));

			_disableDelegate = true;
			_input->setString(_value);
			_disableDelegate = false;
		}

		// onResetValue 0x3a7eb0
		void onResetValue()
		{
			_value.clear();
			_disableDelegate = true;
			_input->setString(_value);
			_disableDelegate = false;
		}

		// 0x3a8470
		void onEmote()
		{
			if (_picker)
			{
				_picker->close();
				_picker = nullptr;
				return;
			}
			if (!_emoteItem) return;
			const Vec2 anchor = _emoteItem->getParent()->convertToWorldSpace(_emoteItem->getPosition());
			_picker = EmotePickerPopup::createForInput(_input, &anchor, _emotes, _limit, this);
			if (_picker) _picker->show();
		}

		// onClose 0x3a85a0 (the close button and the back key set +0x2a9: no delegate call, no length check)
		void finish(bool cancelled)
		{
			if (!cancelled && _emotes > 0 && _limit < EmoteText::visibleLength(_value, _emotes))
			{
				addChild(TextAlertPopup::create("Text too long", 0.5f, 0.6f, 150), 100);
				return;
			}
			if (_picker)
			{
				_picker->close();
				_picker = nullptr;
			}
			_input->onTextChanged = nullptr;
			_input->detach();
			auto closed = _closed;
			const std::string value = _value;
			retain();
			if (!cancelled && closed) closed(value);
			close();
			release();
		}

		GDTextInput* _input = nullptr;              // +0x2a0
		std::string _value;                         // +0x2b8
		int _limit = 0;                             // +0x2d8
		int _emotes = 0;                            // +0x2dc
		MenuItemSpriteExtra* _emoteItem = nullptr;  // +0x2e0
		EmotePickerPopup* _picker = nullptr;        // +0x2e8
		bool _disableDelegate = false;              // +0x2a8
		std::function<void(const std::string&)> _closed;
	};

	// CreatorSettingsPopup init 0x448490
	class CreatorSettingsPopup : public SetupTriggerPopup
	{
	public:
		static CreatorSettingsPopup* create(GJGameLevel* level, std::function<void(const std::string&)> changed)
		{
			auto* r = new CreatorSettingsPopup();
			if (r->initLayer(level, std::move(changed)))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		bool initLayer(GJGameLevel* level, std::function<void(const std::string&)> changed)
		{
			if (!initPopup(300.f, 200.f, 7)) return false;
			_level = level;
			_changed = std::move(changed);
			if (auto* frame = dynamic_cast<ui::Scale9Sprite*>(_mainLayer->getChildByTag(3))) frame->setColor(Color32(80, 87, 105, 255));
			addTitle("Creator Settings");
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			const bool showControls = level && level->_length == 5 && (level->_2P || !level->_creatorControls.empty());

			auto description = ButtonSprite::create("Description", 120, 0, 0.8f, true, font("bigFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto descItem = MenuItemSpriteExtra::create(description, [this](Node*) { onDescription(); });
			_buttonMenu->addChild(descItem);
			descItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2(cx, showControls ? cy + 15.f : cy - 10.f)));
			if (showControls)
			{
				auto controls = ButtonSprite::create("Controls", 120, 0, 0.8f, true, font("bigFont.fnt"), font("GJ_button_01.png"), 30.f);
				auto item = MenuItemSpriteExtra::create(controls, [this](Node*) { PlatformerControlsPopup::create(_level, true)->show(); });   // 0x448f20
				_buttonMenu->addChild(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(Vec2(cx, cy - 35.f)));
			}
			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.7f);
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { close(); });
			fitItemToScaledSprite(closeItem);
			_buttonMenu->addChild(closeItem);
			closeItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2(cx - 150.f, cy + 100.f)));
			return true;
		}

		// 0x448c00: SetTextPopup on the decoded description; the field takes any code point
		void onDescription()
		{
			showSetTextPopup(GameLevelManager::decodeDescription(_level->_description), "Description", 180, "Update Description", "Update",
				false, 0.f, false, 4, EmoteConfig::limits().maxComment, [](GDTextInput* input) {
					input->setUnicodeFilter(true);
					input->setAllowedChars("");
				}, [this](const std::string& text) {
					// setTextPopupClosed 0x448f50. An uploaded level also sends the text to the servers there: OpenDash does not upload
					_level->_description = GameLevelManager::encodeDescription(text);
					if (_changed) _changed(text);
				});
		}

		GJGameLevel* _level = nullptr;   // +0x400
		std::function<void(const std::string&)> _changed;
	};

	// FUN_140426640: seconds as h / m / s, "NA" when 0
	std::string editorTime(int s)
	{
		if (s <= 0) return "NA";
		const int m = (s / 60) % 60;
		if (s / 3600 != 0) return fmt::format("{}h {}m {}s", s / 3600, m, s % 60);
		if (m != 0) return fmt::format("{}m {}s", m, s % 60);
		return fmt::format("{}s", s % 60);
	}

	// FUN_1400744c0
	std::string dateString(long long t)
	{
		if (t < 1) return "NA";
		std::time_t tt = (std::time_t)t;
		std::tm* tm = std::localtime(&tt);
		if (!tm) return "NA";
		char buf[32];
		std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tm);
		return buf;
	}

	// FUN_1400745b0
	std::string versionString(int v)
	{
		if (v < 1) return "NA";
		if (v == 10) return "1.7";
		if (v < 18) return std::to_string(v);
		return fmt::format("{}.{}", (v - 10) / 10 + 1, (v - 10) % 10);
	}

	// the first text of LevelStatsInfoPopup: FUN_140426da0
	std::string statsText(GJGameLevel* l)
	{
		const int practiceAttempts = l->coderInt("k154");
		const int normal = (int)l->_normalPercent;
		std::string s = fmt::format("<cy>{}</c>\n<cg>Total Attempts</c>: {}", l->_levelName, l->_attempts);
		if (practiceAttempts > 0) s += fmt::format("\n<co>Practice Attempts</c>: {}", practiceAttempts);
		if (l->_length == 5)
		{
			s += fmt::format("\n<cl>Total Jumps</c>: {}", l->_jumps);
			if (normal >= 1 && normal <= 99) s += fmt::format("\n<cp>Best</c>: {}%", normal);
			if (l->_bestTime > 0) s += fmt::format("\n<cb>Best Time</c>: {}", msToTimeString(l->_bestTime, false));
			if (l->_bestPoints != 0) s += fmt::format("\n<co>Best Points</c>: {}", LevelInfoLayer::pointsToString(l->_bestPoints));
			return s;
		}
		s += fmt::format("\n<cl>Total Jumps</c>: {}\n<cp>Normal</c>: {}%\n<co>Practice</c>: {}%", l->_jumps, normal, (int)l->_practicePercent);
		if (normal != l->_newNormalPercent2) s += fmt::format("\n<cj>Leaderboard</c>: {}%", l->_newNormalPercent2);
		if (const int clicks = l->coderInt("k85"); clicks > 0) s += fmt::format("\n<cb>Clicks</c> (best att.): {}", clicks);
		if (const int time = l->coderInt("k86"); time > 0) s += fmt::format("\n<cr>Time</c> (best att.): {}s", time);
		return s;
	}

	// CCString::boolValue of a header value
	bool headerBool(const std::string& v) { return !v.empty() && v != "0" && v != "false"; }

	// the second text: FUN_140427250
	std::string infoText(GJGameLevel* l)
	{
		int objects = l->_objects;
		bool noEditorTime = true, noEditorTimeC = true;   // bVar29, bVar30: kA57 / kA58 of the level's start object
		const std::string str = l->getUnpackedLevelString();
		if (!str.empty())
		{
			const int count = (int)std::count(str.begin(), str.end(), ';');
			if (count >= 1) objects = count - 1;
			const std::string header = str.substr(0, str.find(';'));
			std::vector<std::string> parts;
			size_t p = 0;
			while (p <= header.size())
			{
				const size_t c = std::min(header.find(',', p), header.size());
				parts.push_back(header.substr(p, c - p));
				p = c + 1;
			}
			for (size_t i = 0; i + 1 < parts.size(); i += 2)
			{
				if (parts[i] == "kA57") noEditorTime = !headerBool(parts[i + 1]);
				else if (parts[i] == "kA58") noEditorTimeC = !headerBool(parts[i + 1]);
			}
		}
		std::string s;
		if (l->_levelType == 2)
			s = fmt::format("<cl>Objects</c>: {}", LevelInfoLayer::pointsToString(objects));
		else
		{
			auto when = [](int t, const std::string& ago) {
				if (t >= 1) return dateString(t);
				return ago.empty() ? std::string("NA") : ago + " ago";
			};
			s = fmt::format("<cg>Game Version</c>: {}\n<cl>Objects</c>: {}\n<cy>Uploaded</c>: {}\n<cy>Updated</c>: {}", versionString(l->_gameVersion),
				LevelInfoLayer::pointsToString(objects), when(l->coderInt("k98"), l->_uploadDate), when(l->coderInt("k99"), l->_updateDate));
		}
		const std::string inEditor = editorTime(l->_editorTime);
		if (!noEditorTime && inEditor != "NA") s += fmt::format("\n<cp>In Editor</c>: {}", inEditor);
		if (l->_editorTimeTotal > 0 && !noEditorTimeC) s += fmt::format("\n<cp>Editor (C)</c>: {}", editorTime(l->_editorTimeTotal));
		if (l->_length != 5)
		{
			// k88 "a,b,c": the personal bests, as running totals (FUN_140427c70)
			const std::string bests = l->coderStr("k88");
			std::string progress, cur;
			int total = 0;
			for (size_t i = 0; i <= bests.size(); i++)
			{
				if (i == bests.size() || bests[i] == ',')
				{
					if (!cur.empty())
					{
						total += std::atoi(cur.c_str());
						if (!progress.empty()) progress += " ";
						progress += fmt::format("{}%", total);
						cur.clear();
					}
				}
				else
					cur += bests[i];
			}
			if (!progress.empty()) s += "\n<co>Progress</c>: " + progress;
		}
		return s;
	}

	// LevelStatsInfoPopup: init 0x426920, the layout FUN_140427e30
	class LevelStatsInfoPopup : public PopupLayer
	{
	public:
		static LevelStatsInfoPopup* create(GJGameLevel* level)
		{
			auto* r = new LevelStatsInfoPopup();
			r->autorelease();
			r->initLayer(level);
			return r;
		}

	private:
		void initLayer(GJGameLevel* level)
		{
			PopupLayer::init();
			setOpacity(150);
			_panel = ui::Scale9Sprite::create(font("square01_001.png"), ax::Rect(0.f, 0.f, 94.f, 94.f));
			const Size win = Director::getInstance()->getVisibleSize();
			_panel->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
			_mainLayer->addChild(_panel);
			_title = Label::createWithBMFont(font("goldFont.fnt"), "Level Stats");
			_title->setScale(0.9f);
			_title->setAnchorPoint(Vec2(0.5f, 1.f));
			_mainLayer->addChild(_title, 3);
			const float width = kWidth - 60.f;
			auto text = [&](const std::string& s) {
				auto* a = TextArea::create(s, "chatFont.fnt", 1.f, width, {0.5f, 0.5f}, 20.f);
				a->setAnchorPoint(Vec2(0.5f, 0.5f));
				_mainLayer->addChild(a, 3);
				return a;
			};
			_stats = text(statsText(level));
			_info = text(infoText(level));
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu);
			auto ok = ButtonSprite::create("OK", 90, 0, 1.f, false, font("goldFont.fnt"), font("GJ_button_01.png"), 0.f);
			_ok = MenuItemSpriteExtra::create(ok, [this](Node*) { close(); });
			menu->addChild(_ok);
			auto arrow = [&](bool flipped, int page) {
				auto s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
				s->setFlippedX(flipped);
				s->setScale(0.9f);
				auto item = MenuItemSpriteExtra::create(s, [this, page](Node*) { _page = page; layout(); });
				fitItemToScaledSprite(item);
				menu->addChild(item);
				return item;
			};
			_prev = arrow(false, 0);
			_next = arrow(true, 1);
			layout();
		}

		void layout()
		{
			_stats->setVisible(_page == 0);
			_info->setVisible(_page != 0);
			TextArea* area = _page != 0 ? _info : _stats;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			const float h = area->getContentSize().height;
			float scale = 1.f;
			if (win.height - 30.f < h + 120.f) scale = ((win.height - 30.f) - 120.f) / h;
			area->setScale(scale);
			const float height = std::max(140.f, scale * h + 120.f);
			_panel->setContentSize({kWidth, height});
			_panel->setPosition(Vec2(cx, cy));
			_title->setString(_page != 0 ? "Level Info" : "Level Stats");
			_title->setPosition(Vec2(cx, (height * 0.5f + cy) - 15.f));
			area->setPosition(Vec2(cx, cy + 5.f));
			_ok->setPosition(_buttonMenu->convertToNodeSpace(Vec2(cx, (cy - height * 0.5f) + 30.f)));
			_prev->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx - kWidth * 0.5f) - 17.f, cy)));
			_next->setPosition(_buttonMenu->convertToNodeSpace(Vec2(kWidth * 0.5f + cx + 17.f, cy)));
			_prev->setVisible(_page != 0);
			_next->setVisible(_page == 0);
		}

		static constexpr float kWidth = 380.f;   // +0x2d8
		ui::Scale9Sprite* _panel = nullptr;      // +0x2d0
		Label* _title = nullptr;                 // +0x2b0
		TextArea* _stats = nullptr;              // +0x2a0
		TextArea* _info = nullptr;               // +0x2a8
		MenuItemSpriteExtra* _prev = nullptr;    // +0x2b8
		MenuItemSpriteExtra* _next = nullptr;    // +0x2c0
		MenuItemSpriteExtra* _ok = nullptr;      // +0x2c8
		int _page = 0;                           // +0x2dc
	};
}

std::string msToTimeString(int ms, bool alwaysMinutes)
{
	const int s = ms / 1000, sec = s % 60, min = (s / 60) % 60;
	if (s / 3600 != 0) return fmt::sprintf("%i:%02d:%02d.%03d", s / 3600, min, sec, ms % 1000);
	if (min == 0 && !alwaysMinutes) return fmt::sprintf("%i.%03d", sec, ms % 1000);
	return fmt::sprintf("%i:%02d.%03d", min, sec, ms % 1000);
}

void showSetTextPopup(const std::string& value, const std::string& placeholder, int limit, const std::string& title,
	const std::string& button, bool resetCorner, float yOffset, bool resetLong, int lines, int emotes,
	std::function<void(GDTextInput*)> configure, std::function<void(const std::string&)> closed)
{
	SetTextPopup::create(value, placeholder, limit, title, button, resetCorner, yOffset, resetLong, lines, emotes,
		std::move(configure), std::move(closed))->show();
}

void showSetFolderPopup(int folder, bool created, const std::string& title, std::function<void(int)> closed)
{
	auto* popup = SetIDPopup::create(folder, 0, 999, title, "OK", true, 0, 60.f, std::move(closed));
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	auto* name = Label::createWithBMFont(font("bigFont.fnt"), " ");
	name->setScale(0.4f);
	popup->_mainLayer->addChild(name, 1);
	name->setPosition(Vec2(cx, cy + 35.f + 60.f));
	// valueChanged 0x3a6a40
	auto update = [name, created](int value) {
		const std::string text = GameLevelManager::getInstance()->getFolderName(value, created);
		name->setString(text.empty() ? " " : text);
	};
	popup->onValueChanged = update;
	update(popup->getValue());

	auto sprite = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
	sprite->setScale(0.5f);
	// onSetFolderName 0x3a6ba0: folder 0 has no name
	auto item = MenuItemSpriteExtra::create(sprite, [popup, created, update](Node*) {
		const int value = popup->getValue();
		if (value <= 0) return;
		popup->retain();
		showSetTextPopup(GameLevelManager::getInstance()->getFolderName(value, created), "Folder Name", 20, "Set Folder Name", "OK", true, 60.f,
			false, 1, 0, nullptr, [value, created, update, popup](const std::string& text) {
				// setTextPopupClosed 0x3a6dc0
				GameLevelManager::getInstance()->setFolderName(value, created, text);
				update(popup->getValue());
			});
	});
	fitItemToScaledSprite(item);
	item->setSizeMult(1.1f);
	popup->getMenu()->addChild(item);
	item->setPosition(popup->getMenu()->convertToNodeSpace(Vec2(cx + 90.f, cy + 20.f + 60.f)));
	popup->show();
}

void showCreatorSettings(GJGameLevel* level, std::function<void(const std::string&)> descriptionChanged)
{
	CreatorSettingsPopup::create(level, std::move(descriptionChanged))->show();
}

void showLevelStats(GJGameLevel* level) { LevelStatsInfoPopup::create(level)->show(); }
