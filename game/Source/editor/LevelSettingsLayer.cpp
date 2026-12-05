// GD 2.2091's LevelSettingsLayer and its submenus - see LevelSettingsLayer.h
#include "LevelSettingsLayer.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "ColorSetupPopups.h"
#include "CustomSongWidget.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GJGameLevel.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "GameToolbox/getTextureString.h"
#include "fmt/format.h"

using namespace ax;
using gdobj::GDColorAction;
using gdobj::GDLevelSettings;

namespace
{
	const std::string font(const char* name) { return GameToolbox::getTextureString(name); }

	ButtonSprite* textButton(const char* text, int width, float scale, bool absolute, const char* fnt, const char* bg, float height)
	{
		return ButtonSprite::create(text, width, 0, scale, absolute, font(fnt), font(bg), height);
	}

	Label* addLabel(Node* parent, const char* text, const char* fnt, float scale, Vec2 pos, int z = 0)
	{
		auto l = Label::createWithBMFont(font(fnt), text);
		l->setScale(scale);
		l->setPosition(pos);
		parent->addChild(l, z);
		return l;
	}

	// SelectSettingLayer::frameForItem 0x45cb30: 0 / 1 the game modes, 2 the speeds
	std::string frameForItem(int type, int item)
	{
		if (type < 2)
		{
			static const char* const kModes[8] = {"gj_iconBtn_off_001.png", "gj_shipBtn_off_001.png", "gj_ballBtn_off_001.png", "gj_birdBtn_off_001.png",
												  "gj_dartBtn_off_001.png", "gj_robotBtn_off_001.png", "gj_spiderBtn_off_001.png", "gj_swingBtn_off_001.png"};
			return kModes[std::clamp(item, 0, 7)];
		}
		static const char* const kSpeeds[5] = {"boost_01_001.png", "boost_02_001.png", "boost_03_001.png", "boost_04_001.png", "boost_05_001.png"};
		return kSpeeds[item >= 0 && item <= 4 ? item : 1];
	}

	void setFrame(Sprite* s, const std::string& frame)
	{
		if (auto* f = SpriteFrameCache::getInstance()->findFrame(frame)) s->setSpriteFrame(f);
	}

	// the speed the settings keep (kA4: 0 normal, 1 slow, 2.. ) as the picker's item (0 slow, 1 normal, 2.. ) and back: both swap 0 and 1
	int swapSpeed(int v) { return v == 0 ? 1 : v == 1 ? 0 : (v == 2 || v == 3 || v == 4) ? v : 1; }
	int itemToSpeed(int item) { return item == 0 ? 1 : item == 1 ? 0 : (item == 2 || item == 3 || item == 4) ? item : 0; }

	// the picker layers: a CCLayerColor(0, 0, 0, 150) that takes the touches, GJ_square01 at the centre, OK at the bottom
	class PickerLayer : public PopupLayer
	{
	public:
		bool initPicker(float height, const char* title, float titleScale)
		{
			if (!PopupLayer::init()) return false;
			setOpacity(150);
			_noElasticity = true;   // (+0x254 in the picker's init)
			const Size win = Director::getInstance()->getVisibleSize();
			_win = win;
			_menu = GDMenu::create();
			_buttonMenu = _menu;
			_mainLayer->addChild(_menu, 10);
			auto square = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({360.f, height});
			_mainLayer->addChild(square, -1);
			square->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
			addLabel(_mainLayer, title, "bigFont.fnt", titleScale, Vec2(win.width * 0.5f, (win.height * 0.5f + height * 0.5f) - 20.f));
			auto okSprite = textButton("OK", 40, 0.8f, true, "goldFont.fnt", "GJ_button_01.png", 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { closePicker(); });
			_menu->addChild(ok);
			ok->setPosition(_menu->convertToNodeSpace(Vec2(win.width * 0.5f, (win.height * 0.5f - height * 0.5f) + 25.f)));
			return true;
		}
		void onKeyBack() override { closePicker(); }
		std::function<void()> onClosed;

	protected:
		virtual void closePicker()
		{
			if (onClosed) onClosed();
			close();
		}
		Size _win;
		GDMenu* _menu = nullptr;
	};

	// SelectSettingLayer 0x45c400 (type 0 / 1 mode, 2 speed)
	class SelectSettingLayer : public PickerLayer
	{
	public:
		static SelectSettingLayer* create(int type, int value)
		{
			auto* r = new SelectSettingLayer();
			r->autorelease();
			r->init(type, value);
			return r;
		}
		int _selected = 0;   // +0x2a0
		int _type = 0;       // +0x2a4

	private:
		void init(int type, int value)
		{
			_type = type;
			_selected = type == 2 ? swapSpeed(value) : value;
			const bool mode = type < 2;
			initPicker(160.f, mode ? "Select Mode" : "Select Speed", 0.9f);
			const int count = mode ? 8 : 5;
			const float step = mode ? 42.f : 60.f;
			const float iconScale = mode ? 0.8f : 0.9f;
			const Vec2 origin = _menu->convertToNodeSpace(Vec2(_win.width * 0.5f, _win.height * 0.5f + 5.f));
			for (int i = 0; i < count; i++)
			{
				auto icon = Sprite::createWithSpriteFrameName(frameForItem(type, i));
				_icons.push_back(icon);
				icon->setScale(iconScale);
				auto item = MenuItemSpriteExtra::create(icon, [this, i](Node*) { _selected = i; refresh(); });
				fitItemToScaledSprite(item);
				// the platformer modes without a gamemode portal
				if (type == 1 && (i == 4 || i == 7))
				{
					item->setEnabled(false);
					icon->setOpacity(0x7d);
				}
				item->setTag(i);
				_menu->addChild(item);
				const float row = std::floor((float)(i / count));
				item->setPosition(origin + Vec2(((float)(i % count) * step - (float)count * 0.5f * step) + step * 0.5f, row * -35.f));
			}
			refresh();
		}
		void refresh()
		{
			for (int i = 0; i < (int)_icons.size(); i++)
				_icons[i]->setColor(i == _selected ? Color32(255, 255, 255, 255) : Color32(125, 125, 125, 255));
		}
		std::vector<Sprite*> _icons;   // +0x298
	};

	// SelectArtLayer 0x45b500 (0 background, 1 ground + line, 2 middleground)
	class SelectArtLayer : public PickerLayer
	{
	public:
		static SelectArtLayer* create(int type, int value)
		{
			auto* r = new SelectArtLayer();
			r->autorelease();
			r->init(type, value);
			return r;
		}
		int _selected = 0;    // +0x2a8
		int _line = 1;        // +0x2ac
		int _type = 0;        // +0x2b0

		// onSelectCustom 0x45c180: the line 1..3, its button GJ_button_02
		void selectLine(int line)
		{
			_line = std::clamp(line, 1, 3);
			for (int i = 0; i < (int)_lines.size(); i++)
				_lines[i]->updateBGImage(font(_line == i + 1 ? "GJ_button_02.png" : "GJ_button_04.png"));
		}
		bool hasLines() const { return !_lines.empty(); }

	private:
		void init(int type, int value)
		{
			_type = type;
			if (value != -1) _selected = value;
			const char* title = "Select Middleground";
			int last = 3, first = 0;
			if (type == 0)
			{
				title = "Select Background";
				last = 0x3b;
				first = 1;
				if (_selected < 1) _selected = 1;
			}
			else if (type == 1)
			{
				title = "Select Ground";
				last = 0x16;
				first = 1;
				if (_selected < 1) _selected = 1;
			}
			const float height = type == 0 ? 300.f : type == 1 ? 260.f : 240.f;
			initPicker(height, title, 0.8f);
			const int perRow = type == 0 ? 10 : type == 1 ? 8 : 7;
			const float step = type == 0 ? 35.f : type == 1 ? 40.f : 45.f;
			const float up = type == 0 ? 75.f : type == 1 ? 40.f : 25.f;
			const float iconScale = type == 0 ? 0.6f : type == 1 ? 0.7f : 0.8f;
			const Vec2 origin = _menu->convertToNodeSpace(Vec2(_win.width * 0.5f, _win.height * 0.5f + step * 0.5f + up));
			for (int id = first; id <= last; id++)
			{
				const std::string frame = fmt::format(fmt::runtime(type == 0 ? "bgIcon_{:02}_001.png" : type == 1 ? "gIcon_{:02}_001.png" : "mgIcon_{:02}_001.png"), id);
				auto icon = Sprite::createWithSpriteFrameName(frame);
				_icons.push_back(icon);
				icon->setScale(iconScale);
				auto item = MenuItemSpriteExtra::create(icon, [this, id](Node*) { _selected = id; refresh(); });
				fitItemToScaledSprite(item);
				item->setTag(id);
				_menu->addChild(item);
				const int n = id - first;
				const float row = std::floor((float)(n / perRow));
				item->setPosition(origin + Vec2(((float)(n % perRow) * step - (float)perRow * 0.5f * step) + step * 0.5f, row * -step));
			}
			refresh();
			if (type == 1)
			{
				auto line = addLabel(_mainLayer, "Line", "goldFont.fnt", 0.7f, Vec2(_win.width * 0.5f + 130.f, _win.height * 0.5f - 45.f));
				auto add = [&](const char* text, int tag, Vec2 off) {
					auto s = textButton(text, 20, 0.4f, true, "bigFont.fnt", "GJ_button_04.png", 20.f);
					auto b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { selectLine(tag); });
					b->setTag(tag);
					_menu->addChild(b);
					_lines.push_back(s);
					b->setPosition(_menu->convertToNodeSpace(line->getPosition() + off));
				};
				add("1", 1, Vec2(-23.f, -25.f));
				add("2", 2, Vec2(23.f, -25.f));
				add("3", 3, Vec2(-23.f, -50.f));
			}
		}
		// selectArt 0x45c0b0
		void refresh()
		{
			const int first = _type < 2 ? 1 : 0;
			for (int i = 0; i < (int)_icons.size(); i++)
				_icons[i]->setColor(_selected == i + first ? Color32(255, 255, 255, 255) : Color32(125, 125, 125, 255));
		}
		std::vector<Sprite*> _icons;           // +0x298
		std::vector<ButtonSprite*> _lines;     // +0x2a0
	};

	// GJOptionsLayer 0x39ac30 (SetupTriggerPopup 400 x 280): toggles two per row, 10 a page, arrows at the screen edges
	class LevelOptionsLayer : public SetupTriggerPopup
	{
	public:
		static LevelOptionsLayer* create(GDLevelSettings* settings, bool legacy)
		{
			auto* r = new LevelOptionsLayer();
			r->autorelease();
			r->init(settings, legacy);
			return r;
		}

		float getValue(int tag) override { return tag == 0xd ? (float)_s->f<int>(0x1c4) : SetupTriggerPopup::getValue(tag); }
		void onValueChanged(int tag, float value) override
		{
			if (tag == 0xd) _s->f<int>(0x1c4) = (int)value;
		}

	private:
		struct Page
		{
			Layer* layer = nullptr;
			std::vector<Node*> objects;
			int count = 0;
		};

		void init(GDLevelSettings* s, bool legacy)
		{
			_s = s;
			_legacy = legacy;
			initPopup(400.f, 280.f, 1);
			const Size win = Director::getInstance()->getVisibleSize();
			_win = win;
			auto menu = GDMenu::create();
			_menu = menu;
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
			if (legacy) setupLegacy();
			else setupOptionsPage();
			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.8f);
			auto closeBtn = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { onClose(); });
			fitItemToScaledSprite(closeBtn);
			closeBtn->setSizeMult(1.5f);
			menu->addChild(closeBtn);
			closeBtn->setPosition(menu->convertToNodeSpace(Vec2((win.width * 0.5f - _width * 0.5f) + 3.f, (_height * 0.5f + win.height * 0.5f) - 3.f)));
			_prev = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { goToPage(_current - 1); });
			menu->addChild(_prev);
			_prev->setPosition(menu->convertToNodeSpace(Vec2(Director::getInstance()->getVisibleOrigin().x + 20.f, win.height * 0.5f)));
			_prev->setSizeMult(1.5f);
			auto nextSprite = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
			nextSprite->setFlippedX(true);
			_next = MenuItemSpriteExtra::create(nextSprite, [this](Node*) { goToPage(_current + 1); });
			menu->addChild(_next);
			_next->setPosition(menu->convertToNodeSpace(Vec2(Director::getInstance()->getVisibleOrigin().x + win.width - 20.f, win.height * 0.5f)));
			_next->setSizeMult(1.5f);
			goToPage(0);
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
		}

		Page& pageData(int page)
		{
			Page& p = _pages[page];
			if (!p.layer)
			{
				p.layer = Layer::create();
				_mainLayer->addChild(p.layer, 5);
			}
			return p;
		}

		// GJOptionsLayer::addToggleInternal 0x39b1a0 (LevelOptionsLayer: row 40, label 0.4)
		void addToggle(const char* label, int tag, int offset, const char* info, bool invertible = false)
		{
			const int idx = _count++;
			const int page = idx / 10;
			_maxPage = std::max(_maxPage, page);
			Page& p = pageData(page);
			Vec2 pos(((p.count + 1) & 1) ? _win.width * 0.5f - 160.f : _win.width * 0.5f + 32.f, (140.f + _win.height * 0.5f) - 60.f);
			if (p.count + 1 > 2) pos.y -= (float)(p.count / 2) * 40.f;
			const bool on = offset >= 0 && _s->f<bool>(offset);
			auto toggler = createToggleButton(label, [this, offset, invertible](MenuItemToggler*) {
				if (offset >= 0) _s->f<bool>(offset) = !_s->f<bool>(offset);
				(void)invertible;
			}, on, _menu, pos, p.layer, 0.8f, 0.4f, 200.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			toggler->setTag(tag);
			toggler->setSizeMult(1.f);
			p.count++;
			p.objects.push_back(toggler);
			if (info && *info)
			{
				const std::string title = label;
				const std::string text = info;
				auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
				icon->setScale(0.5f);
				auto infoBtn = MenuItemSpriteExtra::create(icon, [title, text](Node*) { AlertLayer::create(title, text, "OK", 300.f, nullptr)->show(); });
				fitItemToScaledSprite(infoBtn);
				infoBtn->setSizeMult(2.f);
				_menu->addChild(infoBtn);
				infoBtn->setPosition(toggler->getPosition() + Vec2(-18.f, 16.f));
				p.objects.push_back(infoBtn);
			}
		}

		// LevelOptionsLayer::setupOptions 0x45d210
		void setupOptionsPage()
		{
			const bool startPos = _s->f<bool>(0x170);
			addToggle("Mini Mode", 0, 0x150, "");
			addToggle("Dual Mode", 1, 0x151, "");
			if (!startPos)
				addToggle("2-Player Mode", 2, 0x154,
						  "Players are controlled separately.\n<cl>Player 1:</c> Left side\n<cg>Player 2:</c> Right side\n<cy>(You can change the controls in the options menu)</c>");
			addToggle("Mirror Mode", 4, 0x152, "");
			addToggle("Flip\nGravity", 5, 0x171, "");
			addToggle("Rotate\nGameplay", 6, 0x153, "");
			addToggle("Reverse\nGameplay", 7, 0x172, "");
			if (startPos) return;
			addToggle("No Time\nPenalty", 0x14, 0x1b6, "In platformer mode you automatically lose 1000 points per second. Toggle to disable this penalty.");
			ValueControl c;
			c.tag = 0xd;
			c.label = "Spawn Group:";
			c.position = Vec2(_win.width * 0.5f + 50.f, _win.height * 0.5f - 100.f);
			c.scale = 0.7f;
			c.noSlider = true;
			c.type = 3;
			c.maxChars = 6;
			c.arrows = true;
			c.maxValue = 9999.f;
			c.mode = 2;
			c.decimals = 0;
			createValueControl(c);
			auto info = InfoAlertButton::create("Spawn Group",
				"Lets you set a target position for the player spawn. The player will spawn at the position of the first object in the group, if the object exists.", 0.5f);
			_menu->addChild(info);
			info->setPosition(_menu->convertToNodeSpace(Vec2((_win.width * 0.5f + 50.f) - 55.f, (_win.height * 0.5f - 100.f) + 24.f)));
			auto gear = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
			gear->setScale(0.6f);
			auto options = MenuItemSpriteExtra::create(gear, [this](Node*) {
				auto* legacy = LevelOptionsLayer::create(_s, true);
				addLabel(legacy->_mainLayer, "Legacy Options", "goldFont.fnt", 0.7f,
						 Vec2(_win.width * 0.5f, (legacy->_height * 0.5f + _win.height * 0.5f) - 20.f), 1);
				legacy->show();
				onClose();
			});
			fitItemToScaledSprite(options);
			_menu->addChild(options);
			options->setPosition(_menu->convertToNodeSpace(Vec2((_width * 0.5f + _win.width * 0.5f) - 25.f, (_height * 0.5f + _win.height * 0.5f) - 25.f)));
		}

		// LevelOptionsLayer2::setupOptions 0x45db80
		void setupLegacy()
		{
			addToggle("Allow Multi-Rotation", 8, 0x1c8, "Allows multiple rotation actions to run on the same target group. This was not possible before 2.2.");
			addToggle("Enable 2.2 Changes", 0x11, 0x1d0, "Legacy compatibility pre 2.2. Should be enabled on new levels.");
			addToggle("Allow Static-Rotate", 0x12, 0x1d3,
					  "Allow rotating static objects in actions and animations. There is currently no support for rotating static objects other than 90 degree steps, but use this option to allow it anyway. Hitboxes will not match the art. Can be useful in some cases.");
			addToggle("Enable Player Squeeze", 9, 0x1c9,
					  "Destroys player when squeezed between two objects. This is on by default but only for levels after update 2.2 for legacy reasons. Cannot be disabled for platformer levels.");
			addToggle("Fix Gravity Bug", 10, 0x1ca, "Fixes an old bug that makes flipped gravity act differently than normal gravity. Old levels can break with this enabled.");
			addToggle("Fix Negative Scale", 0xb, 0x1cb, "Makes negative scaled objects collide correctly. Disabled on old levels for compatibility.");
			addToggle("Fix Robot Jump", 0xc, 0x1cc, "Fixes robot jumps being bugged on slopes and/or pads.");
			addToggle("Dynamic Level Height", 0xe, 0x1cd, "Increases max level height dynamically (the same way as max length). This option is always enabled in platformer mode.");
			addToggle("Sort Groups", 0xf, 0x1ce, "Makes sure that spawn groups are triggered in the correct order (left to right).");
			addToggle("Fix Radius Collision", 0x10, 0x1cf,
					  "Replaces the player hitbox with a circle (instead of a square) for interactions with circular hitboxes. This fixes some issues where collisions would not register.");
			addToggle("Reverse Sync", 0x13, 0x1d4, "Slows down or speeds up the player when reversing direction using orb or pads to keep music in sync.");
			addToggle("Decrease Boost Slide", 0x16, 0x1d5, "Slide less after dashing or being launched by moving blocks in platformer mode.");
			if (!_s->f<bool>(0x1d6)) addToggle("Enable Impulse Fix", 0x17, 0x1d6, "Fix moving platform impulse bugs in platformer mode.");
		}

		void goToPage(int page)
		{
			const int p = page > _maxPage ? 0 : (page < 0 ? _maxPage : page);
			for (auto& [i, pg] : _pages)
			{
				pg.layer->setVisible(i == p);
				for (Node* n : pg.objects) n->setVisible(i == p);
			}
			_current = p;
			_prev->setVisible(p > 0);
			_next->setVisible(p < _maxPage);
		}

		GDLevelSettings* _s = nullptr;   // +0x470
		bool _legacy = false;
		Size _win;
		GDMenu* _menu = nullptr;
		MenuItemSpriteExtra* _prev = nullptr;
		MenuItemSpriteExtra* _next = nullptr;
		std::map<int, Page> _pages;
		int _count = 0, _maxPage = 0, _current = -1;
	};

	void underConstruction(const char* what)
	{
		AlertLayer::create("Under Construction", fmt::format("<cy>{}</c> is not available in OpenDash yet.", what), "OK", 300.f, nullptr)->show();
	}

	// CustomSongLayer 0x163ca0. (The song browsers, Create Lines and the options popup behind its buttons are not ported.)
	class CustomSongLayer : public PopupLayer
	{
	public:
		static CustomSongLayer* create(int songID, std::function<void(int)> changed, std::function<void()> closed)
		{
			auto* r = new CustomSongLayer();
			r->autorelease();
			r->init(songID, std::move(changed), std::move(closed));
			return r;
		}
		void onKeyBack() override { onClose(); }

	private:
		void init(int songID, std::function<void(int)> changed, std::function<void()> closed)
		{
			PopupLayer::init();
			setOpacity(150);
			_noElasticity = true;
			_changed = std::move(changed);
			_closed = std::move(closed);
			_songID = songID;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			_cx = cx;
			_widgetY = (cy - 145.f) + 50.f;
			auto square = ui::Scale9Sprite::create(font("GJ_button_05.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			square->setContentSize({440.f, 290.f});
			_mainLayer->addChild(square, -1);
			square->setPosition(Vec2(cx, cy));
			addLabel(_mainLayer, "Custom Song Selection", "goldFont.fnt", 1.f, Vec2(cx, (cy + 145.f) - 22.f));

			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { onClose(); });
			closeItem->setSizeMult(1.6f);
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			menu->addChild(closeItem);
			closeItem->setPosition(Vec2::zero);
			menu->setPosition(Vec2((cx - 220.f) + 10.f, (cy + 145.f) - 10.f));
			_mainLayer->addChild(menu, 10);
			auto toMenu = [menu](Vec2 p) { return menu->convertToNodeSpace(p); };
			auto icon = [&](const char* frame, float scale, float mult, Vec2 at, const char* what) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				if (scale != 1.f) s->setScale(scale);
				auto item = MenuItemSpriteExtra::create(s, [what](Node*) { underConstruction(what); });
				if (scale != 1.f) fitItemToScaledSprite(item);
				item->setSizeMult(mult);
				menu->addChild(item);
				item->setPosition(toMenu(at));
			};
			icon("GJ_savedSongsBtn_001.png", 1.f, 1.2f, Vec2((cx + 220.f) - 24.f, (cy - 145.f) + 24.f + 2.f), "Saved Songs");
			icon("GJ_ncsLibraryBtn_001.png", 1.2f, 1.2f, Vec2(cx + 105.f, cy + 55.f), "The NCS library");
			icon("GJ_musicLibraryBtn_001.png", 1.2f, 1.2f, Vec2(cx, cy + 55.f), "The music library");
			icon("GJ_ngBtn_001.png", 1.2f, 1.2f, Vec2(cx - 105.f, cy + 55.f), "The Newgrounds browser");
			icon("GJ_createLinesBtn_001.png", 1.f, 1.f, Vec2((cx - 220.f) + 24.f, (cy - 145.f) + 24.f + 2.f), "Create Lines");
			icon("GJ_optionsBtn02_001.png", 0.8f, 2.f, Vec2((cx + 220.f) - 27.f, (cy + 145.f) - 27.f), "Song options");

			const Vec2 at(cx - 42.f, cy - 20.f);
			auto box = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({210.f, 35.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(at);
			auto inner = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			inner->setOpacity(0x28);
			inner->setContentSize({203.f, 29.f});
			_mainLayer->addChild(inner, 0);
			inner->setPosition(at);
			_input = GDTextInput::create(210.f, 50.f, "Enter song ID", "bigFont.fnt");
			_mainLayer->addChild(_input, 20);
			_input->setPosition(at + Vec2(-95.f, 0.f));
			_input->getTextLabel()->setAnchorPoint(Vec2(0.f, 0.5f));
			_input->setMaxLabelScale(0.7f);
			_input->setMaxLabelWidth(210.f);
			_input->setCharLimit(15);
			_input->setAllowedChars("0123456789-");
			_input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
			_input->setLabelPlaceholderScale(0.5f);
			auto search = textButton("Search", 50, 0.8f, true, "goldFont.fnt", "GJ_button_04.png", 35.f);
			auto searchItem = MenuItemSpriteExtra::create(search, [this](Node*) { onSearch(); });
			menu->addChild(searchItem);
			searchItem->setPosition(toMenu(at + Vec2(155.f, 0.f)));
			makeWidget(songID);
		}

		void makeWidget(int songID)
		{
			if (_widget) _widget->removeFromParent();
			_widget = CustomSongWidget::create(songID, 0);
			_mainLayer->addChild(_widget, 2);
			_widget->setPosition(Vec2(_cx, _widgetY));
		}

		// onSearch 0x164a50
		void onSearch()
		{
			auto* gm = GameManager::getInstance();
			if (!gm->getGameVariable("0051"))
			{
				gm->setGameVariable("0051", true);
				AlertLayer::create("Newgrounds Info",
					"There are thousands of great custom songs for you to choose from Newgrounds. Please do not upload music you did not "
					"create. You are only allowed to use songs from artists that have been scouted on Newgrounds. For more information, "
					"please check the <cy>Audio Guidelines</c>.",
					"OK", 380.f, nullptr)->show();
				return;
			}
			_songID = std::atoi(_input->getString().c_str());
			if (_changed) _changed(_songID);
			makeWidget(_songID);
		}

		// onClose 0x1654b0
		void onClose()
		{
			auto closed = _closed;
			close();
			if (closed) closed();
		}

		std::function<void(int)> _changed;
		std::function<void()> _closed;
		GDTextInput* _input = nullptr;
		CustomSongWidget* _widget = nullptr;
		int _songID = 0;
		float _cx = 0.f, _widgetY = 0.f;
	};

	// SongSelectNode 0x167d80: official track browser / the custom song
	class SongSelectNode : public Node
	{
	public:
		static SongSelectNode* create(int songID, bool custom, Vec2 pos, Node* layer, GDMenu* menu)
		{
			auto* r = new SongSelectNode();
			r->autorelease();
			r->init(songID, custom, pos, layer, menu);
			return r;
		}
		int _songID = 0;           // +0x158
		bool _custom = false;      // +0x15c
		bool _changed = false;     // +0x15d

	private:
		void init(int songID, bool custom, Vec2 pos, Node* layer, GDMenu* menu)
		{
			Node::init();
			_songID = songID;
			_custom = custom;
			addLabel(layer, "Select Song:", "goldFont.fnt", 0.8f, pos + Vec2(-65.f, 60.f));
			const float y = pos.y + 60.f;
			auto box = ui::Scale9Sprite::create(font("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			box->setOpacity(0x4b);
			box->setContentSize({300.f, 90.f});
			layer->addChild(box, -1);
			box->setPosition(Vec2(pos.x, y - 58.f));
			_label = Label::createWithBMFont(font("bigFont.fnt"), " ");
			layer->addChild(_label);
			_label->setPosition(box->getPosition());
			_official.push_back(_label);
			if (!_custom) updateAudioLabel();
			const float fy = _label->getPosition().y;
			auto arrow = [&](const char* frame, float dx, int delta) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.2f);
				auto b = MenuItemSpriteExtra::create(s, [this, delta](Node*) { step(delta); });
				fitItemToScaledSprite(b);
				menu->addChild(b);
				_official.push_back(b);
				b->setPosition(menu->convertToNodeSpace(Vec2(pos.x + dx, fy)));
				b->setSizeMult(2.f);
			};
			arrow("edit_leftBtn_001.png", -120.f, -1);
			arrow("edit_rightBtn_001.png", 120.f, 1);
			auto modeButton = [&](const char* text, int tag) {
				auto s = textButton(text, 40, 0.4f, false, "bigFont.fnt", "GJ_button_01.png", 20.f);
				auto b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onSongMode(tag); });
				b->setSizeMult(1.1f);
				menu->addChild(b);
				b->setTag(tag);
				return std::pair{b, s};
			};
			auto [normal, normalS] = modeButton("Normal", 1);
			auto [customB, customS] = modeButton("Custom", 2);
			_normal = normalS;
			_customS = customS;
			normal->setPosition(menu->convertToNodeSpace(Vec2(pos.x + 40.f, y - 1.f)));
			customB->setPosition(normal->getPosition() + Vec2(62.f, 0.f));
			auto select = textButton("Select Custom song", 140, 0.8f, true, "bigFont.fnt", "GJ_button_04.png", 30.f);
			_selectItem = MenuItemSpriteExtra::create(select, [this](Node*) { onOpenCustomSong(); });
			menu->addChild(_selectItem);
			_selectItem->setPosition(menu->convertToNodeSpace(box->getPosition()));
			_changeItem = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_changeSongBtn_001.png"), [this](Node*) { onOpenCustomSong(); });
			menu->addChild(_changeItem);
			_changeItem->setPosition(menu->convertToNodeSpace(box->getPosition() + Vec2(127.f, -20.f)));
			_widgetLayer = layer;
			_box = box;
			_pos = pos;
			onSongMode(_custom ? 2 : 1);
		}
		// onOpenCustomSong 0x168b30: the Terms of Use once (gv 0016), then showCustomSongSelect 0x168c00
		void onOpenCustomSong()
		{
			if (!GameManager::getInstance()->getGameVariable("0016"))
			{
				CustomSongWidget::showTOS([this] { showCustomSongSelect(); });
				return;
			}
			showCustomSongSelect();
		}
		void showCustomSongSelect()
		{
			CustomSongLayer::create(_songID, [this](int id) {   // songIDChanged 0x168e20
				_changed = true;
				_songID = id;
			}, [this] { onSongMode(_custom ? 2 : 1); })->show();   // customSongLayerClosed 0x168df0
		}
		// updateWidgetVisibility 0x168aa0, the widget made for the current song
		void updateWidgetVisibility()
		{
			if (_widget) _widget->removeFromParent();
			_widget = nullptr;
			const int song = _custom ? _songID : 0;
			if (song != 0)
			{
				_widget = CustomSongWidget::create(song, 0);
				_widgetLayer->addChild(_widget, 2);
				_widget->setPosition(_box->getPosition());
			}
			_selectItem->setVisible(_custom && song == 0);
			_changeItem->setVisible(_custom && song != 0);
		}
		// updateAudioLabel 0x1686f0: "%02d: %s", width 200 at 0.8
		void updateAudioLabel()
		{
			_label->setString(fmt::format("{:02}: {}", _songID + 1, LevelTools::getAudioTitle(_songID)));
			const float w = _label->getContentSize().width;
			_label->setScale(200.f / w <= 0.8f ? 200.f / w : 0.8f);
		}
		// audioNext / audioPrevious (0x1687e0 / 0x168820)
		void step(int delta)
		{
			_songID = std::max(0, _songID + delta);
			_changed = true;
			updateAudioLabel();
		}
		// onSongMode 0x168880
		void onSongMode(int mode)
		{
			const bool custom = mode == 2;
			if (_custom != custom)
			{
				_custom = custom;
				_songID = 0;
				_changed = true;
				if (mode != 2) updateAudioLabel();
			}
			_normal->updateBGImage(font(custom ? "GJ_button_04.png" : "GJ_button_01.png"));
			_customS->updateBGImage(font(custom ? "GJ_button_01.png" : "GJ_button_04.png"));
			for (Node* n : _official) n->setVisible(!custom);
			updateWidgetVisibility();
		}
		MenuItemSpriteExtra* _selectItem = nullptr;   // +0x190
		MenuItemSpriteExtra* _changeItem = nullptr;   // +0x198
		CustomSongWidget* _widget = nullptr;          // +0x1a0
		Node* _widgetLayer = nullptr;
		Label* _label = nullptr;                // +0x160
		std::vector<Node*> _official;           // +0x170
		ButtonSprite* _normal = nullptr;        // +0x180's sprite
		ButtonSprite* _customS = nullptr;       // +0x188's sprite
		Node* _box = nullptr;
		Vec2 _pos;
	};

	// LevelSettingsLayer 0x457b10
	class LevelSettingsLayer : public PopupLayer
	{
	public:
		static LevelSettingsLayer* create(LevelEditorLayer* editor, GDLevelSettings* settings)
		{
			auto* r = new LevelSettingsLayer();
			r->autorelease();
			r->init(editor, settings);
			return r;
		}
		void onKeyBack() override { onClose(); }

	private:
		void init(LevelEditorLayer* editor, GDLevelSettings* s)
		{
			PopupLayer::init();
			setOpacity(150);
			_noElasticity = true;   // (+0x254)
			_editor = editor;
			_s = s;
			_startSpeed = s->f<int>(0x14c);
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			const bool startPos = s->f<bool>(0x170);
			auto square = ui::Scale9Sprite::create(font("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({455.f, 305.f});
			_mainLayer->addChild(square, -2);
			square->setPosition(Vec2(cx, cy));
			auto menu = GDMenu::create();
			_menu = menu;
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2(cx, cy));
			auto toMenu = [&](Vec2 p) { return menu->convertToNodeSpace(p); };

			if (!startPos)
			{
				auto title = addLabel(_mainLayer, "Select Color:", "goldFont.fnt", 0.8f, Vec2(cx, cy + 135.f));
				const float y = title->getPosition().y - 20.f;
				struct Column { const char* label; float x; int channel; float plusX; };
				static const Column kColumns[6] = {{"BG:", -138.f, 1000, 0.f}, {"G:", -92.f, 1001, -4.f}, {"G2:", -46.f, 1009, 0.f},
												   {"Line:", 0.f, 1002, 3.f}, {"MG:", 46.f, 1013, 0.f}, {"MG2:", 92.f, 1014, 3.f}};
				for (int i = 0; i < 6; i++)
				{
					const Column& c = kColumns[i];
					const Vec2 at(cx + c.x, y);
					addLabel(_mainLayer, c.label, "bigFont.fnt", 0.35f, at);
					auto sprite = createColorChannelSprite();
					_channelSprites[c.channel] = sprite;
					auto* sp = sprite;
					sp->setScale(0.8f);
					const int channel = c.channel;
					auto item = MenuItemSpriteExtra::create(sp, [this, channel](Node*) { onShowPicker(channel); });
					fitItemToScaledSprite(item);
					item->setTag(channel);
					menu->addChild(item);
					const Vec2 itemPos = toMenu(at + Vec2(0.f, -22.f));
					item->setPosition(itemPos);
					// the small "+" of each colour: GJ_colorBtn black at opacity 100, scale 0.3, a "+" 1.4 inside: onLiveEdit
					auto plus = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
					plus->setColor(Color32(0, 0, 0, 255));
					plus->setOpacity(100);
					auto mark = Label::createWithBMFont(font("bigFont.fnt"), "+");
					plus->addChild(mark);
					mark->setScale(1.4f);
					mark->setOpacity(100);
					mark->setPosition(Vec2(plus->getContentSize().width * 0.5f + 2.f, plus->getContentSize().height * 0.5f + 2.5f));
					plus->setScale(0.3f);
					auto live = MenuItemSpriteExtra::create(plus, [this, channel](Node*) { onLiveEdit(channel); });
					fitItemToScaledSprite(live);
					live->setTag(channel);
					menu->addChild(live);
					live->setPosition(itemPos + Vec2(c.plusX * 0.8f + 18.f, 22.f));
					live->setSizeMult(2.f);
				}
				addLabel(_mainLayer, "More:", "bigFont.fnt", 0.35f, Vec2(cx + 138.f, y));
				auto more = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
				more->setScale(0.8f);
				more->setColor(Color32(166, 166, 166, 255));
				auto mark = Label::createWithBMFont(font("bigFont.fnt"), "+");
				more->addChild(mark, 1);
				mark->setPosition(Vec2(more->getContentSize().width * 0.5f + 1.f, more->getContentSize().height * 0.5f + 2.f));
				auto moreItem = MenuItemSpriteExtra::create(more, [this](Node*) { showColorSetupLayer(_s, [this] { updateColorSprites(); }); });
				fitItemToScaledSprite(moreItem);
				menu->addChild(moreItem);
				moreItem->setPosition(toMenu(Vec2(cx + 138.f, y - 22.f)));
				updateColorSprites();

				const Vec2 type(cx, cy + 31.f);
				addLabel(_mainLayer, "Game Type:", "goldFont.fnt", 0.7f, type + Vec2(0.f, 28.f), 10);
				auto gameButton = [&](const char* text, int tag, float dx, ButtonSprite** spriteOut, MenuItemSpriteExtra** itemOut) {
					auto b = textButton(text, 100, 0.55f, true, "bigFont.fnt", "GJ_button_04.png", 24.f);
					auto item = MenuItemSpriteExtra::create(b, [this, tag](Node*) {
						_s->f<bool>(0x155) = tag == 4;
						updateGameplayModeButtons();
					});
					item->setTag(tag);
					menu->addChild(item);
					item->setPosition(toMenu(type + Vec2(dx, 0.f)));
					*spriteOut = b;
					*itemOut = item;
				};
				gameButton("Classic", 3, -65.f, &_classicS, &_classic);
				gameButton("Platformer", 4, 65.f, &_platformerS, &_platformer);
				updateGameplayModeButtons();

				const float rx = cx + 185.f;
				const auto art = [&](const char* label, float y2, const std::string& frame, Sprite** out, std::function<void(Node*)> cb) {
					auto l = addLabel(_mainLayer, label, "goldFont.fnt", 0.6f, Vec2(rx, y2));
					auto icon = Sprite::createWithSpriteFrameName(frame);
					*out = icon;
					auto item = MenuItemSpriteExtra::create(icon, std::move(cb));
					menu->addChild(item);
					item->setPosition(toMenu(l->getPosition() + Vec2(0.f, -32.f)));
				};
				art("BG:", cy + 135.f, fmt::format("bgIcon_{:02}_001.png", std::clamp(s->f<int>(0x160), 1, 0x3b)), &_bgIcon, [this](Node*) { onArt(0); });
				art("G:", cy + 70.f, fmt::format("gIcon_{:02}_001.png", std::clamp(s->f<int>(0x164), 1, 0x16)), &_gIcon, [this](Node*) { onArt(1); });
				art("MG:", cy + 5.f, fmt::format("mgIcon_{:02}_001.png", std::clamp(s->f<int>(0x16c), 0, 3)), &_mgIcon, [this](Node*) { onArt(2); });
				auto fontSprite = textButton("Font", 30, 0.8f, true, "goldFont.fnt", "GJ_button_04.png", 28.f);
				auto fontItem = MenuItemSpriteExtra::create(fontSprite, [this](Node*) { showSelectFontLayer(_editor); });
				menu->addChild(fontItem);
				fontItem->setPosition(toMenu(Vec2(rx, cy - 70.f)));
			}
			auto okSprite = textButton("OK", 40, 0.8f, true, "goldFont.fnt", "GJ_button_01.png", 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			menu->addChild(ok);
			ok->setPosition(toMenu(Vec2(cx, cy - 130.f)));
			if (!startPos)
			{
				GJGameLevel* level = editor->getLevel();
				const bool custom = level->_songID != 0;
				_song = SongSelectNode::create(custom ? level->_songID : level->_officialSongID, custom, Vec2(cx, cy - 67.f), _mainLayer, menu);
				_mainLayer->addChild(_song, 5);
			}
			const float lx = cx - 185.f, ty = cy + 135.f;
			auto speedLabel = addLabel(_mainLayer, "Speed:", "goldFont.fnt", 0.6f, Vec2(lx, ty));
			_speedIcon = Sprite::createWithSpriteFrameName(frameForItem(2, swapSpeed(s->f<int>(0x14c))));
			_speedIcon->setScale(0.6f);
			auto speedItem = MenuItemSpriteExtra::create(_speedIcon, [this](Node*) { onSpeed(); });
			fitItemToScaledSprite(speedItem);
			menu->addChild(speedItem);
			speedItem->setPosition(toMenu(speedLabel->getPosition() + Vec2(0.f, -34.f)));
			auto modeLabel = addLabel(_mainLayer, "Mode:", "goldFont.fnt", 0.6f, Vec2(lx, ty - 80.f));
			_modeIcon = Sprite::createWithSpriteFrameName(frameForItem(s->f<bool>(0x155) ? 1 : 0, s->f<int>(0x148)));
			auto modeItem = MenuItemSpriteExtra::create(_modeIcon, [this](Node*) { onMode(); });
			menu->addChild(modeItem);
			modeItem->setPosition(toMenu(modeLabel->getPosition() + Vec2(0.f, -32.f)));
			auto optionsLabel = addLabel(_mainLayer, "Options:", "goldFont.fnt", 0.6f, Vec2(lx, ty - 160.f));
			auto gear = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
			gear->setScale(0.6f);
			auto optionsItem = MenuItemSpriteExtra::create(gear, [this](Node*) { LevelOptionsLayer::create(_s, false)->show(); });
			fitItemToScaledSprite(optionsItem);
			menu->addChild(optionsItem);
			optionsItem->setPosition(toMenu(optionsLabel->getPosition() + Vec2(0.f, -32.f)));
		}

		void updateGameplayModeButtons()
		{
			const bool platformer = _s->f<bool>(0x155);
			_classic->setEnabled(platformer);
			_classicS->updateBGImage(font(platformer ? "GJ_button_04.png" : "GJ_button_01.png"));
			_platformer->setEnabled(!platformer);
			_platformerS->updateBGImage(font(platformer ? "GJ_button_01.png" : "GJ_button_04.png"));
		}

		void updateColorSprites()
		{
			for (auto& [channel, sprite] : _channelSprites)
			{
				// updateColorSprite 0x45acd0: an empty channel slot keeps its labels, tinted DAT_1407044bc
				const bool used = std::any_of(_s->colors.begin(), _s->colors.end(), [c = channel](const auto& a) { return a->channel() == c; });
				if (used) updateColorChannelSprite(sprite, *_s, channel);
				else sprite->setColor(Color32(255, 255, 255, 255));
			}
		}

		void onShowPicker(int channel)
		{
			showColorSelectPopup(_s, channel, [this] { updateColorSprites(); });
		}

		// onLiveEdit 0x45ab60: the layer closes, EditorUI::showLiveColorSelectForMode
		void onLiveEdit(int channel)
		{
			onClose();
			_editor->_editorUI->showLiveColorSelectForMode(channel);
		}

		// onSpeed 0x45a2a0 / onMode 0x45a2f0 -> selectSettingClosed 0x45a350
		void onSpeed()
		{
			auto* l = SelectSettingLayer::create(2, _s->f<int>(0x14c));
			l->onClosed = [this, l] {
				_speedIcon->setSpriteFrame(frameForItem(2, l->_selected));
				_s->f<int>(0x14c) = itemToSpeed(l->_selected);
			};
			l->show();
		}
		void onMode()
		{
			const int type = _s->f<bool>(0x155) ? 1 : 0;
			auto* l = SelectSettingLayer::create(type, _s->f<int>(0x148));
			l->onClosed = [this, l] {
				_modeIcon->setSpriteFrame(frameForItem(l->_type, l->_selected));
				_s->f<int>(0x148) = l->_selected;
			};
			l->show();
		}

		// onBGArt / onGArt / onFGArt -> selectArtClosed 0x45b070: the setting, the icon, the art rebuilt
		void onArt(int type)
		{
			const int off = type == 0 ? 0x160 : type == 1 ? 0x164 : 0x16c;
			auto* l = SelectArtLayer::create(type, _s->f<int>(off));
			if (type == 1 && l->hasLines()) l->selectLine(_s->f<int>(0x1b0));
			l->onClosed = [this, l, type, off] {
				const int id = l->_selected;
				_s->f<int>(off) = id;
				if (type == 0)
				{
					_bgIcon->setSpriteFrame(fmt::format("bgIcon_{:02}_001.png", id));
					_editor->swapBackground(id);
				}
				else if (type == 1)
				{
					_s->f<int>(0x1b0) = l->_line;
					_gIcon->setSpriteFrame(fmt::format("gIcon_{:02}_001.png", id));
					_editor->setGroundArt(id, l->_line);
				}
				else
				{
					_mgIcon->setSpriteFrame(fmt::format("mgIcon_{:02}_001.png", id));
					_editor->createMiddleground(id);
				}
			};
			l->show();
		}

		// onClose 0x45aa20: the song chosen goes to the level; EditorUI's level-settings delegate (+0x350 -> +0x3938)
		void onClose()
		{
			if (!_s->f<bool>(0x170))
			{
				if (_song && _song->_changed)
				{
					GJGameLevel* level = _editor->getLevel();
					if (_song->_custom) level->_songID = _song->_songID;
					else
					{
						level->_songID = 0;
						level->_officialSongID = _song->_songID;
					}
				}
				_editor->levelSettingsUpdated();
			}
			close();
		}

		LevelEditorLayer* _editor = nullptr;   // +0x358
		GDLevelSettings* _s = nullptr;         // +0x330
		int _startSpeed = 0;                   // +0x2c8
		GDMenu* _menu = nullptr;
		std::map<int, ColorChannelSprite*> _channelSprites;
		MenuItemSpriteExtra* _classic = nullptr;     // +0x370
		MenuItemSpriteExtra* _platformer = nullptr;  // +0x378
		ButtonSprite* _classicS = nullptr;
		ButtonSprite* _platformerS = nullptr;
		Sprite* _bgIcon = nullptr;       // +0x308
		Sprite* _gIcon = nullptr;        // +0x310
		Sprite* _mgIcon = nullptr;       // +0x318
		Sprite* _speedIcon = nullptr;    // +0x320
		Sprite* _modeIcon = nullptr;     // +0x328
		SongSelectNode* _song = nullptr; // +0x2c0
	};
}

// ColorChannelSprite 0x362e40
ColorChannelSprite* createColorChannelSprite()
{
	auto* r = new ColorChannelSprite();
	r->autorelease();
	r->initWithSpriteFrameName("GJ_colorBtn_001.png");
	return r;
}

// 0x45acd0 + updateCopyLabel 0x362e60 / updateOpacity 0x363020 / updateBlending 0x363180
void updateColorChannelSprite(ColorChannelSprite* s, GDLevelSettings& settings, int channel)
{
	const Size size = s->getContentSize();
	GDColorAction* action = nullptr;
	for (auto& a : settings.colors)
		if (a->channel() == channel) action = a.get();
	if (!action)
	{
		// GJColorSetupLayer::updateSpriteColor 0x35f500: no action = plain, its labels hidden
		s->setColor(Color32(255, 255, 255, 255));
		if (s->_copy) s->_copy->setVisible(false);
		if (s->_opacity) s->_opacity->setVisible(false);
		if (s->_blending) s->_blending->setVisible(false);
		return;
	}
	const int copy = action->f<int>(0x78);
	const bool copyOpacity = action->f<bool>(0x7e);
	if (copy == 0)
	{
		if (s->_copy) s->_copy->setVisible(false);
	}
	else
	{
		if (!s->_copy)
		{
			s->_copy = Label::createWithBMFont(font("bigFont.fnt"), " ");
			s->addChild(s->_copy, 1);
			s->_copy->setPosition(Vec2(size.width * 0.5f, size.height * 0.5f + 3.f));
			s->_copy->setScale(0.5f);
		}
		s->_copy->setString(copy < 1000 ? std::to_string(copy) : specialColorName(copy));
		const float w = s->_copy->getContentSize().width;
		s->_copy->setScale(w > 0.f ? std::min(28.f / w, 0.5f) : 0.5f);
		s->_copy->setVisible(true);
		s->_copy->setColor(copyOpacity ? Color32(255, 0, 0, 255) : Color32(255, 255, 255, 255));   // 0x703458 / 0x703460
	}
	const float opacity = action->f<float>(0x60);
	if (opacity != 1.f && !s->_opacity)
	{
		s->_opacity = Label::createWithBMFont(font("bigFont.fnt"), " ");
		s->addChild(s->_opacity);
		s->_opacity->setPosition(Vec2(size.width * 0.5f, size.height * 0.5f - 9.5f));
		s->_opacity->setScale(0.3f);
	}
	if (s->_opacity)
	{
		if (opacity != 1.f) s->_opacity->setString(fmt::format("{:.2f}", opacity));
		s->_opacity->setVisible(opacity != 1.f);
	}
	const bool blending = action->f<bool>(0x54);
	if (blending && !s->_blending)
	{
		s->_blending = Label::createWithBMFont(font("bigFont.fnt"), "â¢");   // 0x70d0c8
		s->addChild(s->_blending);
		s->_blending->setPosition(Vec2(size.width * 0.5f - 10.f, size.height * 0.5f + 12.f));
		s->_blending->setScale(0.5f);
	}
	if (s->_blending) s->_blending->setVisible(blending);
	const unsigned char* rgb = reinterpret_cast<const unsigned char*>(&action->f<char>(0x48));
	Color32 color(rgb[0], rgb[1], rgb[2], 255);
	if (copy != 0 && !copyOpacity) color = Color32(166, 166, 166, 255);   // 0x70345c
	s->setColor(color);
}

void showLevelSettings(LevelEditorLayer* editor) { LevelSettingsLayer::create(editor, editor->_gdSettings.get())->show(); }
std::string selectSettingFrame(int type, int item) { return frameForItem(type, item); }

void showStartPosSettings(LevelEditorLayer* editor, GDLevelSettings* settings) { LevelSettingsLayer::create(editor, settings)->show(); }

void showSelectSetting(int type, int value, std::function<void(int)> closed)
{
	auto* l = SelectSettingLayer::create(type, value);
	l->onClosed = [l, closed] { closed(l->_selected); };
	l->show();
}

void showSelectArt(int type, int value, std::function<void(int)> closed)
{
	auto* l = SelectArtLayer::create(type, value);
	l->onClosed = [l, closed] { closed(l->_selected); };
	l->show();
}
