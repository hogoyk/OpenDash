// GD 2.2091's StartPosLayer (init 0x45de00): a start position's settings
#include <algorithm>
#include <map>
#include <set>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GameLevelManager.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "LevelSettingsLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using gdobj::GDLevelSettings;

namespace
{
	std::string font(const char* n) { return GameToolbox::getTextureString(n); }

	class StartPosLayer : public SetupTriggerPopup
	{
	public:
		static StartPosLayer* create(EditorUI* ui, std::shared_ptr<GDLevelSettings> settings)
		{
			auto* r = new StartPosLayer();
			if (r->initLayer(ui, std::move(settings)))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		// 0x45f210
		float getValue(int tag) override
		{
			GDLevelSettings& s = *_s;
			switch (tag)
			{
			case -0xf: return (float)s.f<int>(0x1dc);
			case -0xe: return (float)s.f<int>(0x1e0);
			case -0xd: return s.f<float>(0x1e4);
			case -0xc: return (float)s.f<int>(0x178);
			case -0xb: return (float)s.f<int>(0x174);
			case -10: return s.f<bool>(0x1d9) ? 1.f : 0.f;
			case -9: return s.f<bool>(0x1d8) ? 1.f : 0.f;
			case -8: return s.f<bool>(0x1c0) ? 1.f : 0.f;
			case -7: return s.f<bool>(0x172) ? 1.f : 0.f;
			case -6: return s.f<bool>(0x153) ? 1.f : 0.f;
			case -5: return s.f<bool>(0x1d7) ? 1.f : 0.f;
			case -4: return s.f<bool>(0x152) ? 1.f : 0.f;
			case -3: return s.f<bool>(0x151) ? 1.f : 0.f;
			case -2: return s.f<bool>(0x150) ? 1.f : 0.f;
			case -1: return s.f<bool>(0x171) ? 1.f : 0.f;
			default: return SetupTriggerPopup::getValue(tag);
			}
		}

		// 0x45f420
		void onValueChanged(int tag, float value) override
		{
			GDLevelSettings& s = *_s;
			switch (tag)
			{
			case -0xf: s.f<int>(0x1dc) = (int)value; break;
			case -0xe: s.f<int>(0x1e0) = (int)value; break;
			case -0xd: s.f<float>(0x1e4) = std::clamp(value, -100.f, 100.f); break;
			case -0xc: s.f<int>(0x178) = (int)value; break;
			case -0xb: s.f<int>(0x174) = (int)value; break;
			case -10: s.f<bool>(0x1d9) = value != 0.f; break;
			case -9: s.f<bool>(0x1d8) = value != 0.f; break;
			case -8: s.f<bool>(0x1c0) = value != 0.f; break;
			case -7: s.f<bool>(0x172) = value != 0.f; break;
			case -6: s.f<bool>(0x153) = value != 0.f; break;
			case -5: s.f<bool>(0x1d7) = value != 0.f; break;
			case -4: s.f<bool>(0x152) = value != 0.f; break;
			case -3: s.f<bool>(0x151) = value != 0.f; break;
			case -2: s.f<bool>(0x150) = value != 0.f; break;
			case -1: s.f<bool>(0x171) = value != 0.f; break;
			default: break;
			}
		}

		// 0x45ec30: the name, at most 20 characters, base64URL in kA53
		void onClose() override
		{
			if (GDTextInput* in = inputNode(-0x10))
			{
				std::string text = in->getString();
				if (text.size() > 0x14) text.resize(0x14);
				_s->kA53 = text.empty() ? std::string() : GameLevelManager::encodeDescription(text);
			}
			SetupTriggerPopup::onClose();
		}

	private:
		bool initLayer(EditorUI* ui, std::shared_ptr<GDLevelSettings> settings)
		{
			if (!initPopup(400.f, 280.f, 1)) return false;
			_ui = ui;
			_s = std::move(settings);
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2(cx, cy));
			auto info = InfoAlertButton::create("Start Pos",
				"<cg>Y Velocity:</c> Adds speed up or down.\n<cy>Spawn Group ID:</c> Spawns a specific Group ID.\n<cl>P2 Group ID:</c> If not '0', "
				"spawns player 2 at this Group ID.\n<cp>SP Name:</c> Gives the start position a name in menus.\n<cr>Free:</c> Removes borders for "
				"certain game modes.\n<co>Reset:</c> Resets the camera.\n<ca>Inactive:</c> Disables the start position for immediate spawning. Can "
				"still switch to it using start position switcher.\n<cb>Online:</c> Shows the start position in the Practice mode switcher when "
				"the level is played online.", 0.9f);
			menu->addChild(info);
			info->setPosition(menu->convertToNodeSpace(Vec2((cx + _width * 0.5f) - 2.f, (_height * 0.5f + cy) - 2.f)));
			auto okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			menu->addChild(ok);
			ok->setPosition(menu->convertToNodeSpace(Vec2(cx, (cy - _height * 0.5f) + 25.f)));

			buildRow(0, (_height * 0.5f + cy) - 30.f);
			buildRow(1, (_height * 0.5f + cy) - 85.f);

			const float left = (cx - _width * 0.5f) + 35.f, right = (cx + _width * 0.5f) - 35.f;
			const float top = (_height * 0.5f + cy) - 40.f;
			createToggleValueControl(-1, "Flip", Vec2(left, top), true);
			createToggleValueControl(-2, "Mini", Vec2(left, top - 50.f), true);
			createToggleValueControl(-3, "Dual", Vec2(left, top - 100.f), true);
			createToggleValueControl(-4, "Mirror", Vec2(left, top - 150.f), true);
			createToggleValueControl(-5, "Free", Vec2(left, top - 200.f), true);
			createToggleValueControl(-6, "Rotate", Vec2(right, top), true);
			createToggleValueControl(-7, "Reverse", Vec2(right, top - 50.f), true);
			createToggleValueControl(-8, "Reset", Vec2(right, top - 100.f), true);
			createToggleValueControl(-9, "Inactive", Vec2(right, top - 150.f), true);
			createToggleValueControl(-10, "Online", Vec2(right, top - 200.f), true);

			const Vec2 mid(cx, cy - 15.f);
			ValueControl c;
			c.tag = -0xd;
			c.label = "Y Velocity:";
			c.position = mid + Vec2(-70.f, 0.f);
			c.scale = 0.6f;
			c.noSlider = true;
			c.arrows = false;
			c.labelAbove = true;
			c.labelScale = 0.7f;
			c.type = 1;
			createValueControl(c);
			idNameInput(-0xe, "Spawn Group ID:", mid + Vec2(70.f, 0.f), 0.6f);
			idNameInput(-0xf, "P2 Group ID:", mid + Vec2(-70.f, -55.f), 0.6f);
			c.tag = -0x10;
			c.label = "SP Name:";
			c.position = mid + Vec2(70.f, -55.f);
			c.type = 4;
			c.maxChars = 0x14;
			c.width = 140.f;
			c.placeholder = "Name";
			createValueControl(c);
			const Vec2 low(cx, (cy - _height * 0.5f) + 20.f);
			c.width = 70.f;
			c.maxChars = 6;
			c.tag = -0xb;
			c.label = "Order:";
			c.position = low + Vec2(-90.f, 0.f);
			c.arrows = true;
			c.type = 3;
			c.placeholder = "Num";
			createValueControl(c);
			c.tag = -0xc;
			c.label = "Channel:";
			c.position = low + Vec2(90.f, 0.f);
			createValueControl(c);
			updateDefaultTriggerValues();
			// (0x45f000: the name decoded instead of the number)
			if (GDTextInput* in = inputNode(-0x10)) in->setString(GameLevelManager::decodeDescription(_s->kA53));
			_disableTextDelegate = false;
			return true;
		}

		// 0x45f710 (row 0, the modes) / 0x45f9f0 (row 1, the speeds, gamemode order 1 0 2 3 4)
		void buildRow(int row, float y)
		{
			const bool platformer = _s->f<bool>(0x155);
			const int count = row == 0 ? 8 : 5;
			const float scale = row == 0 ? 0.9f : 0.8f, gap = row == 0 ? 5.f : 10.f;
			std::vector<Sprite*>& sprites = _rows[row];
			std::vector<MenuItemSpriteExtra*> items;
			for (int i = 0; i < count; i++)
			{
				auto sprite = Sprite::createWithSpriteFrameName(selectSettingFrame(row == 0 ? (platformer ? 1 : 0) : 2, i));
				sprite->setScale(scale);
				sprites.push_back(sprite);
				const int tag = row == 0 ? i : (i == 0 ? 1 : i == 1 ? 0 : i);
				auto item = MenuItemSpriteExtra::create(sprite, [this, row, tag](Node*) {
					if (row == 0) _s->f<int>(0x148) = tag;   // 0x45f990
					else _s->f<int>(0x14c) = tag;            // 0x45fc90
					updateRow(row);
				});
				fitItemToScaledSprite(item);
				if (row == 0 && platformer && (i == 4 || i == 7))
				{
					item->setEnabled(false);
					sprite->setOpacity(0x7d);
				}
				_buttonMenu->addChild(item);
				items.push_back(item);
			}
			// GameToolbox::alignItemsHorisontally
			const float cx = Director::getInstance()->getVisibleSize().width * 0.5f;
			float total = -gap;
			for (auto* n : items) total += gap + n->getContentSize().width * n->getScale();
			float x = -total * 0.5f;
			const Vec2 at = _buttonMenu->convertToNodeSpace(Vec2(cx, y));
			for (auto* n : items)
			{
				const float w = n->getContentSize().width * n->getScale();
				n->setPosition(at + Vec2(x + w * 0.5f, 0.f));
				x += w + gap;
			}
			updateRow(row);
		}

		// FUN_14045f690: the chosen one white, the others (125, 125, 125)
		void updateRow(int row)
		{
			int chosen = row == 0 ? _s->f<int>(0x148) : _s->f<int>(0x14c);
			if (row == 1) chosen = chosen == 0 ? 1 : chosen == 1 ? 0 : chosen;
			for (int i = 0; i < (int)_rows[row].size(); i++)
				_rows[row][i]->setColor(i == chosen ? Color32(255, 255, 255, 255) : Color32(125, 125, 125, 255));
		}

		// IDNameInput (0x3c7ab0), type 1 = groups. The name labels show the IDs' names, which OpenDash does not keep yet, and the
		// search button's IDNameBrowserPopup (0x3c1650) is not ported.
		void idNameInput(int tag, const char* label, Vec2 pos, float s)
		{
			auto title = Label::createWithBMFont(font("goldFont.fnt"), label);
			title->setScale(s * 0.7f);
			title->setAnchorPoint(Vec2(0.5f, 0.f));
			title->setPosition(pos + Vec2(0.f, s * 25.f));
			_mainLayer->addChild(title);
			auto box = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setContentSize({70.f, 30.f});
			box->setOpacity(100);
			box->setScale(s);
			box->setPosition(pos);
			_mainLayer->addChild(box, -1);
			auto input = GDTextInput::create(60.f * s, s * 40.f, "Num", "bigFont.fnt");
			input->setPosition(pos);
			input->setMaxLabelScale(s * 0.6f);
			input->setMaxLabelWidth(50.f * s);
			input->setCharLimit(0x18);
			input->setAllowedChars("0123456789 abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.");
			input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
			input->setLabelPlaceholderScale(0.4f);
			_mainLayer->addChild(input, 20);
			input->onTextChanged = [this, tag](GDTextInput* in) {
				if (_disableTextDelegate) return;
				onValueChanged(tag, (float)idValue(in));
			};
			_idInputs[tag] = input;
			input->setString(std::to_string((int)getValue(tag)));
			auto step = [this, input, tag](int by) {
				const int v = std::max(0, idValue(input) + by);
				input->setString(std::to_string(v));
				onValueChanged(tag, (float)v);
			};
			auto toMenu = [this](Vec2 p) { return _buttonMenu->convertToNodeSpace(p); };
			auto arrow = [&](const char* frame, int by, float dx) {
				auto spr = Sprite::createWithSpriteFrameName(frame);
				spr->setScale(s);
				auto item = MenuItemSpriteExtra::create(spr, [step, by](Node*) { step(by); });
				fitItemToScaledSprite(item);
				item->setSizeMult(1.6f);
				_buttonMenu->addChild(item);
				item->setPosition(toMenu(pos + Vec2(dx, 0.f)));
			};
			arrow("edit_leftBtn_001.png", -1, -74.f * s);
			arrow("edit_rightBtn_001.png", 1, 74.f * s);
			// 0x3c8dd0: the next free group
			auto next = Sprite::createWithSpriteFrameName("GJ_idNextBtn_001.png");
			next->setScale(s * 1.2f);
			auto nextItem = MenuItemSpriteExtra::create(next, [this, input, tag](Node*) {
				const int id = _ui->nextFreeGroupID({});
				if (id > 0)
				{
					input->setString(std::to_string(id));
					onValueChanged(tag, (float)id);
				}
			});
			fitItemToScaledSprite(nextItem);
			nextItem->setSizeMult(1.4f);
			_buttonMenu->addChild(nextItem);
			nextItem->setPosition(toMenu(pos + Vec2(-42.f * s, 0.f)));
			auto search = Sprite::createWithSpriteFrameName("GJ_idSearchBtn_001.png");
			search->setScale(s * 1.2f);
			auto searchItem = MenuItemSpriteExtra::create(search, [](Node*) {});
			fitItemToScaledSprite(searchItem);
			searchItem->setSizeMult(1.4f);
			_buttonMenu->addChild(searchItem);
			searchItem->setPosition(toMenu(pos + Vec2(42.f * s, 0.f)));
		}

		// (0x3c8980: a text that is not a number counts as 0)
		static int idValue(GDTextInput* in)
		{
			const std::string& t = in->getString();
			for (size_t i = 0; i < t.size(); i++)
				if (!(i == 0 && t[i] == '-') && (t[i] < '0' || t[i] > '9')) return 0;
			return std::atoi(t.c_str());
		}

		EditorUI* _ui = nullptr;
		std::shared_ptr<GDLevelSettings> _s;           // +0x3e8 + 0x740
		std::vector<Sprite*> _rows[2];                 // +0x3f8, +0x400
		std::map<int, GDTextInput*> _idInputs;
	};
}

void showStartPosLayer(EditorUI* ui, std::shared_ptr<GDLevelSettings> settings) { StartPosLayer::create(ui, std::move(settings))->show(); }
