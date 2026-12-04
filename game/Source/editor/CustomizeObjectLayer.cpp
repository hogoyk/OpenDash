// GD 2.2091's CustomizeObjectLayer (init 0x13f420): the colour channel of an object's base / detail, its HSV, the text of a text object.
// FLAlertLayer in GD; PopupLayer here, the main layer sits at (0, -15).
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ButtonSprite.h"
#include "ColorSetupPopups.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "LevelSettingsLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "SetupTriggerPopup.h"
#include "Slider.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using gdobj::GDObj;

namespace
{
	int s_customColor = 10;   // GameManager +0x3ec
	std::string res(const char* n) { return GameToolbox::getTextureString(n); }

	// GameObject +0x418 (m_customColorType) over +0x514, the colour sprite, the base channel: the object has one colour, in its base slot
	bool baseIsDetail(const GDObj& o)
	{
		const short t = o.f<short>(0x418);
		const bool single = t == 0 ? o.f<bool>(0x514) : t == 1;
		if (single || o.hasDetail()) return false;
		const int c = reinterpret_cast<const int*>(o.color[0])[1];
		return c != 0x3ec && c != 0;
	}

	// GameObject::getRelativeSpriteColor 0x29e9c0
	int* relativeColor(GDObj& o, int type)
	{
		const bool both = baseIsDetail(o);
		if (type == 2)
		{
			if (!both)
				return o.hasDetail() ? reinterpret_cast<int*>(o.color[1]) : nullptr;
		}
		else if (both)
			return nullptr;
		return reinterpret_cast<int*>(o.color[0]);
	}

	struct Hsv
	{
		float h = 0.f, s = 1.f, v = 1.f;
		bool absS = false, absV = false;
		bool operator==(const Hsv& b) const { return h == b.h && s == b.s && v == b.v && absS == b.absS && absV == b.absV; }
	};
	Hsv readHsv(const int* c)
	{
		const unsigned char* p = reinterpret_cast<const unsigned char*>(c);
		Hsv r;
		std::memcpy(&r.h, p + 0x10, 4);
		std::memcpy(&r.s, p + 0x14, 4);
		std::memcpy(&r.v, p + 0x18, 4);
		r.absS = p[0x1c] != 0;
		r.absV = p[0x1d] != 0;
		return r;
	}

	// ConfigureHSVWidget::getHSV 0x1313d0: h == -0.001 = the objects differ
	Hsv getHSV(EdObj* obj, const std::vector<EdObj*>& objs, int mode)
	{
		std::vector<EdObj*> all = obj ? std::vector<EdObj*>{obj} : objs;
		Hsv r;
		bool first = true;
		for (EdObj* e : all)
		{
			GDObj& o = *e->gd;
			Hsv v;
			if (o.id() == 0x3ee || o.id() == 899)
			{
				if (mode != 1) continue;
				v = readHsv(reinterpret_cast<const int*>(o.m + 0x65c - 0x10));   // (the copy colour's HSV)
			}
			else
			{
				const int* c = relativeColor(o, mode);
				if (!c) continue;
				v = readHsv(c);
			}
			if (v.h == -0.001f) continue;
			if (first)
			{
				r = v;
				first = false;
			}
			else if (!(r == v))
			{
				Hsv mixed;
				mixed.h = -0.001f;
				mixed.s = 0.f;
				mixed.v = 0.f;
				return mixed;
			}
		}
		return r;
	}

	class CustomizeObjectLayer : public PopupLayer
	{
	public:
		bool initLayer(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!PopupLayer::init()) return false;
			_shade = 200;
			_noElasticity = true;
			_ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			if (obj) _obj = obj;
			else
				for (EdObj* e : objs)
				{
					const GDObj& o = *e->gd;
					if (reinterpret_cast<const int*>(o.color[0])[1] != 0 || (o.hasDetail() && reinterpret_cast<const int*>(o.color[1])[1] != 0))
						_objs.push_back(e);
				}
			_updating = true;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			auto square = ui::Scale9Sprite::create(res("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({360.f, 240.f});
			_mainLayer->addChild(square, -1);
			square->setPosition(Vec2(cx, cy));
			_title = Label::createWithBMFont(res("goldFont.fnt"), " ");
			_title->setPosition(Vec2(cx, (cy + 120.f) - 25.f));
			_mainLayer->addChild(_title);
			auto* menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			_mainLayer->setPosition(Vec2(0.f, -15.f));
			auto* ok = MenuItemSpriteExtra::create(ButtonSprite::create("OK", 0, 0, 1.f), [this](Node*) { onClose(); });
			menu->addChild(ok);
			menu->setPosition(Vec2(cx, (cy - 120.f) + 25.f));
			auto* help = InfoAlertButton::create("Help",
				"Select <cg>color channel</c> to apply to the selected object(s). Edit the properties of the selected channel in the bottom right.\n<cy>Next Free</c> uses the next unused color channel ID,\nwhich goes up to 999 maximum.\n<cl>HSV</c> lets you change the hue, saturation, and brightness of the selected object(s) (and not the channel as a whole).\nThe <cp>Copy and Paste</c> buttons allow you to quickly apply to other objects.",
				1.f);
			menu->addChild(help);
			help->setPosition(menu->convertToNodeSpace(_mainLayer->convertToWorldSpace(Vec2((cx + 180.f) - 18.f, (cy + 120.f) - 18.f))));
			const Vec2 centre = menu->convertToNodeSpace(Vec2(cx, cy));
			determineStartValues();

			auto modeBtn = [&](const char* text, ButtonSprite*& sprite) {
				sprite = ButtonSprite::create(text, 0x46, 0, 0.6f, true, res("bigFont.fnt"), res("GJ_button_04.png"), 30.f);
				auto* item = MenuItemSpriteExtra::create(sprite, [this](Node* n) { onSelectMode(n->getTag()); });
				menu->addChild(item);
				return item;
			};
			_baseBtn = modeBtn("Base", _baseSprite);
			_baseBtn->setPosition(menu->convertToNodeSpace(Vec2((cx - 180.f) + 35.f + 8.f, ((cy + 120.f) + 19.f) - 15.f)));
			_baseBtn->setTag(1);
			_detailBtn = modeBtn("Detail", _detailSprite);
			_detailBtn->setPosition(_baseBtn->getPosition() + Vec2(95.f, 0.f));
			_detailBtn->setTag(2);
			if (!_hasDetail)
			{
				_detailBtn->setEnabled(false);
				_detailBtn->setVisible(false);
			}
			else if (!_hasBase)
			{
				_detailBtn->setPosition(_baseBtn->getPosition());
				_baseBtn->setEnabled(false);
				_baseBtn->setVisible(false);
			}
			auto* optionsSprite = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
			optionsSprite->setScale(0.6f);
			auto* options = MenuItemSpriteExtra::create(optionsSprite, [this](Node*) { onSettings(); });
			fitItemToScaledSprite(options);
			menu->addChild(options);
			options->setPosition((_detailBtn->isVisible() ? _detailBtn : _baseBtn)->getPosition() + Vec2(70.f, 0.f));

			_channelLabel = Label::createWithBMFont(res("goldFont.fnt"), "1");
			_channelLabel->setScale(0.75f);
			_channelLabel->setAnchorPoint(Vec2(1.f, 0.5f));
			_mainLayer->addChild(_channelLabel, 10);
			_channelLabel->setPosition(Vec2(cx + 130.f, cy - 91.f));
			_colorItems.push_back(_channelLabel);

			auto hsvBtn = [&](int tag) {
				auto* s = Sprite::createWithSpriteFrameName("GJ_hsvBtn_001.png");
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onHSV(n->getTag()); });
				b->setTag(tag);
				menu->addChild(b);
				return b;
			};
			_hsvBase = hsvBtn(1);
			_hsvDetail = hsvBtn(2);
			_hsvBase->setPosition(menu->convertToNodeSpace(Vec2((cx - 180.f) + 25.f, (cy + 120.f) - 40.f)));
			_hsvDetail->setPosition(_hsvBase->getPosition());
			_hsvBase->setVisible(false);
			_hsvDetail->setVisible(false);
			updateHSVButtons();

			auto colorBtn = [&](const std::string& text, int width, float scale, bool absolute, int tag) {
				auto* s = ButtonSprite::create(text, width, 0, scale, absolute, res("bigFont.fnt"), res("GJ_button_04.png"), 25.f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onSelectColor(n); });
				item->setTag(tag);
				s->setTag(tag);
				menu->addChild(item);
				_colorButtons.push_back(s);
				_colorItems.push_back(item);
				return item;
			};
			colorBtn("P-Col 1", 0xdc, 0.4f, false, 0x3ed)->setPosition(centre + Vec2(-135.f, 25.f));
			colorBtn("P-Col 2", 0xdc, 0.4f, false, 0x3ee)->setPosition(centre + Vec2(-45.f, 25.f));
			colorBtn("Light BG", 0xdc, 0.4f, false, 0x3ef)->setPosition(centre + Vec2(45.f, 25.f));
			colorBtn("Default", 0xdc, 0.4f, false, 0)->setPosition(centre + Vec2(135.f, 25.f));
			for (int i = 1; i < 11; i++)
			{
				char t[8];
				std::snprintf(t, sizeof t, "%i", i);
				auto* item = colorBtn(t, 0x1e, 0.4f, true, i);
				const float row = std::floor((float)((i - 1) / 5));
				item->setPosition(centre + Vec2((float)((i - 1) % 5) * 65.f - 130.f, 25.f - (float)((int)row + 1) * 40.f));
				if (i == 10)
				{
					_customSprite = _colorButtons.back();
					_customItem = item;
					_customSprite->setTag(0x3f0);
					item->setTag(0x3f0);
					_customSprite->setString("+");
				}
			}

			const Vec2 inputAt(Director::getInstance()->getVisibleOrigin().x + win.width - 30.f, cy);
			_customBox = ui::Scale9Sprite::create(res("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			_customBox->setContentSize({50.f, 30.f});
			_mainLayer->addChild(_customBox, -1);
			_customBox->setPosition(inputAt);
			_customInput = GDTextInput::create(100.f, 40.f, "Num", "bigFont.fnt");
			_mainLayer->addChild(_customInput, 0x14);
			_customInput->setPosition(inputAt);
			_customInput->setMaxLabelScale(0.6f);
			_customInput->setMaxLabelWidth(200.f);
			_customInput->setCharLimit(4);
			_customInput->setAllowedChars("0123456789");
			_customInput->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
			_customInput->setLabelPlaceholderScale(0.5f);
			_customInput->setTag(0);
			_customInput->onTextChanged = [this](GDTextInput* t) { textChanged(0, t); };
			_customSprite->setString("++");

			const Vec2 arrowAt = menu->convertToNodeSpace(inputAt + Vec2(0.f, -15.f));
			auto arrow = [&](const char* frame, int tag, float dy) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(1.4f);
				s->setRotation(90.f);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onUpdateCustomColor(n->getTag()); });
				fitItemToScaledSprite(b);
				menu->addChild(b);
				b->setTag(tag);
				b->setPosition(arrowAt + Vec2(0.f, dy));
				b->setSizeMult(2.f);
				return b;
			};
			_arrowUp = arrow("edit_leftBtn_001.png", 1, 40.f);
			_arrowDown = arrow("edit_rightBtn_001.png", 2, -40.f);
			_customColor = s_customColor;
			updateCustomColorLabels();

			_colorSprite = createColorChannelSprite();
			_colorItem = MenuItemSpriteExtra::create(_colorSprite, [this](Node*) { onEditColor(); });
			menu->addChild(_colorItem);
			_colorItem->setPosition(menu->convertToNodeSpace(Vec2((cx + 180.f) - 25.f, (cy - 120.f) + 12.f)));
			_colorItems.push_back(_colorItem);

			auto* liveSprite = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
			liveSprite->setColor(Color32(0, 0, 0, 255));
			liveSprite->setOpacity(100);
			auto* plus = Label::createWithBMFont(res("bigFont.fnt"), "+");
			liveSprite->addChild(plus);
			plus->setScale(1.4f);
			plus->setOpacity(100);
			plus->setPosition(liveSprite->convertToNodeSpace(Vec2(0.f, 0.f)) + Vec2(2.f, 2.5f));
			liveSprite->setScale(0.3f);
			_liveBtn = MenuItemSpriteExtra::create(liveSprite, [this](Node*) { onLiveEdit(); });
			fitItemToScaledSprite(_liveBtn);
			menu->addChild(_liveBtn);
			_liveBtn->setPosition(_colorItem->getPosition() + Vec2(18.f, 22.f));
			_liveBtn->setSizeMult(2.f);

			if (_obj && (_obj->id() == 0x392 || _obj->id() == 0x64f))
			{
				_textMode = true;
				auto* textSprite = ButtonSprite::create("Text", 0x46, 0, 0.6f, true, res("bigFont.fnt"), res("GJ_button_04.png"), 30.f);
				_textBtn = MenuItemSpriteExtra::create(textSprite, [this](Node* n) { onSelectMode(n->getTag()); });
				_textSprite = textSprite;
				menu->addChild(_textBtn);
				_textBtn->setPosition(menu->convertToNodeSpace(Vec2(((cx + 180.f) - 35.f) - 8.f, ((cy + 120.f) + 19.f) - 15.f)));
				_textBtn->setTag(3);
				int fontID = std::min(_obj->gd->f<int>(0x400), 0x3b);
				char fontName[32];
				if (fontID < 1) std::snprintf(fontName, sizeof fontName, "bigFont.fnt");
				else std::snprintf(fontName, sizeof fontName, "gjFont%02d.fnt", fontID);
				_kerningLabel = Label::createWithBMFont(res(fontName), " ");
				_mainLayer->addChild(_kerningLabel);
				_kerningLabel->setScale(0.6f);
				_kerningLabel->setPosition(Vec2(cx, cy - 15.f));
				_textItems.push_back(_kerningLabel);
				_kerningSlider = Slider::create([this](SliderThumb* t) { sliderChanged(t->getValue()); }, "slidergroove.png", "sliderthumb.png", "sliderthumbsel.png", 0.8f);
				_kerningSlider->setBarVisibility(false);
				_mainLayer->addChild(_kerningSlider);
				_kerningSlider->setPosition(_kerningLabel->getPosition() + Vec2(0.f, -28.f));
				_textItems.push_back(_kerningSlider);
				_kerning = _obj->gd->f<int>(0x570);
				updateKerningLabel();
				_kerningSlider->setValue(std::clamp(((float)_kerning + 10.f) / 30.f, 0.f, 1.f));
				if (_obj->id() == 0x392)
				{
					const Vec2 at(cx, cy + 50.f);
					auto box = ui::Scale9Sprite::create(res("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
					box->setOpacity(100);
					box->setContentSize({240.f, 30.f});
					_mainLayer->addChild(box, -1);
					box->setPosition(at);
					_textItems.push_back(box);
					box->setVisible(false);
					_textInput = GDTextInput::create(240.f, 40.f, "Text", fontName);
					_mainLayer->addChild(_textInput, 0x14);
					_textInput->setPosition(at);
					_textInput->setMaxLabelScale(0.6f);
					_textInput->setMaxLabelWidth(240.f);
					_textInput->setCharLimit(0x14);
					_textInput->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~");
					_textInput->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
					_textInput->setLabelPlaceholderScale(0.5f);
					_textInput->setTag(1);
					_textInput->onTextChanged = [this](GDTextInput* t) { textChanged(1, t); };
					_textInput->onOpened = [this](GDTextInput* t) { textInputOpened(t); };
					_textInput->setVisible(false);
					_textInput->setString(_obj->gd->text);
					auto* split = ButtonSprite::create("Split", 0x28, 0, 0.6f, true, res("bigFont.fnt"), res("GJ_button_04.png"), 30.f);
					auto* splitItem = MenuItemSpriteExtra::create(split, [this](Node*) { onBreakApart(); });
					menu->addChild(splitItem);
					_textItems.push_back(splitItem);
					splitItem->setPosition(menu->convertToNodeSpace(Vec2((cx + 180.f) - 36.f, (cy - 120.f) + 10.f)));
					auto* clear = Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png");
					auto* clearItem = MenuItemSpriteExtra::create(clear, [this](Node*) { onClear(); });
					menu->addChild(clearItem);
					_textItems.push_back(clearItem);
					clearItem->setPosition(menu->convertToNodeSpace(Vec2(cx + 120.f + 24.f, cy + 35.f)));
				}
			}

			auto* nextSprite = ButtonSprite::create("Next Free", 0x32, 0, 0.7f, true, res("goldFont.fnt"), res("GJ_button_04.png"), 25.f);
			auto* next = MenuItemSpriteExtra::create(nextSprite, [this](Node*) { onNextColorChannel(); });
			menu->addChild(next);
			next->setPosition(menu->convertToNodeSpace(Vec2((cx - 180.f) + 42.f, (cy - 120.f) + 8.f)));
			_colorItems.push_back(next);

			const Vec2 side = menu->convertToNodeSpace(Vec2(cx + 210.f, cy + 142.f));
			auto small = [&](const char* text, std::function<void(Node*)> cb) {
				auto* s = ButtonSprite::create(text, 0x23, 0, 0.5f, true, res("goldFont.fnt"), res("GJ_button_04.png"), 25.f);
				return MenuItemSpriteExtra::create(s, std::move(cb));
			};
			auto* copy = small("Copy", [this](Node*) { onCopy(); });
			auto* paste = small("Paste", [this](Node*) { onPaste(); });
			if (_obj)
			{
				menu->addChild(copy);
				copy->setPosition(side);
			}
			if (_obj || (_ed && _ed->_copiedState))
			{
				menu->addChild(paste);
				paste->setPosition(_obj ? side + Vec2(0.f, -31.f) : side);
			}
			auto* browse = small("Browse", [this](Node*) { onBrowse(); });
			menu->addChild(browse);
			browse->setPosition(menu->convertToNodeSpace(Vec2(cx + 210.f, cy - 140.f)));

			onSelectMode(_hasBase ? 1 : 2);
			_updating = false;
			return true;
		}

		void onKeyBack() override { onClose(); }

	private:
		std::vector<EdObj*> list() const { return _obj ? std::vector<EdObj*>{_obj} : _objs; }

		// 0x142800
		void determineStartValues()
		{
			if (_obj)
			{
				GDObj& o = *_obj->gd;
				_hasBase = !baseIsDetail(o);
				_hasDetail = baseIsDetail(o) || o.hasDetail();
				_noGlow = o.f<bool>(0x404);
				return;
			}
			_noGlow = true;
			for (EdObj* e : _objs)
			{
				GDObj& o = *e->gd;
				const bool both = baseIsDetail(o);
				if (!both) _hasBase = true;
				if (both || o.hasDetail()) _hasDetail = true;
				if (!o.f<bool>(0x404)) _noGlow = false;
			}
		}

		// 0x1434e0
		int getActiveMode(bool fallback)
		{
			if (_obj)
			{
				if (const int* c = relativeColor(*_obj->gd, _mode))
				{
					const int def = c[1];
					int cus = c[0];
					if (def == cus || cus == 0) cus = def;
					if (fallback) return cus;
					if (def != cus) return cus;
				}
				return 0;
			}
			bool unset = !fallback;
			int v = -1;
			for (EdObj* e : _objs)
			{
				const int* c = relativeColor(*e->gd, _mode);
				if (!c) continue;
				const int def = c[1];
				int cus = c[0];
				if (def == cus || cus == 0) cus = def;
				if (unset) unset = cus == def;
				if (v != -1 && v != cus)
				{
					v = -1;
					break;
				}
				v = cus;
			}
			if (unset) v = 0;
			return v;
		}

		void setChannelLabel(int c)
		{
			if (c < 1000)
			{
				char b[16];
				if (c < 1) std::snprintf(b, sizeof b, " ");
				else std::snprintf(b, sizeof b, "%i", c);
				_channelLabel->setString(b);
			}
			else _channelLabel->setString(specialColorName(c));
		}

		ButtonSprite* getButtonByTag(int tag)
		{
			for (ButtonSprite* s : _colorButtons)
				if (s->getTag() == tag) return s;
			return nullptr;
		}

		// 0x144070
		void highlightSelected(ButtonSprite* sprite)
		{
			for (ButtonSprite* s : _colorButtons) s->updateBGImage(res(s->getTag() == 0x3f0 ? "GJ_button_05.png" : "GJ_button_04.png"));
			bool custom = false;
			if (sprite)
			{
				sprite->updateBGImage(res("GJ_button_02.png"));
				custom = sprite->getTag() == 0x3f0;
			}
			_arrowUp->setVisible(custom);
			_arrowDown->setVisible(custom);
			_customInput->setVisible(custom);
			_customBox->setVisible(custom);
		}

		// 0x143f00
		void updateSelected(int channel)
		{
			for (EdObj* e : list())
			{
				int* c = relativeColor(*e->gd, _mode);
				if (!c) continue;
				if (channel == 0)
				{
					c[1] = std::clamp(c[1], 0, 0x44d);
					c[0] = 0;
				}
				else c[0] = std::clamp(channel, 0, 0x44d);
				e->gd->f<bool>(0x484) = true;
				if (_ed) _ed->refreshObjectNodes(e);
			}
		}

		// 0x1425e0
		void updateColorSprite()
		{
			int c = 0;
			if (_mode != 3)
			{
				c = getActiveMode(true);
				if (0 < c && _ed) updateColorChannelSprite(_colorSprite, *_ed->_gdSettings, c);
				else
				{
					_colorSprite->setColor(Color32(255, 255, 255, 255));
					if (_colorSprite->_copy) _colorSprite->_copy->setVisible(false);
					if (_colorSprite->_opacity) _colorSprite->_opacity->setVisible(false);
					if (_colorSprite->_blending) _colorSprite->_blending->setVisible(false);
				}
			}
			bool hide = c < 1;
			switch (c)
			{
			case 0x3ed: case 0x3ee: case 0x3ef: case 0x3f2: case 0x3f3: case 0x3f4:
				hide = true;
				break;
			}
			_colorItem->setVisible(!hide);
		}

		// 0x142a30
		void updateHSVButtons()
		{
			const int old = _mode;
			const Hsv base = getHSV(_obj, _objs, 1), detail = getHSV(_obj, _objs, 2), plain;
			_mode = old;
			auto* cache = SpriteFrameCache::getInstance();
			static_cast<Sprite*>(_hsvBase->getSprite())->setSpriteFrame(cache->findFrame(base == plain ? "GJ_hsvBtn_001.png" : "GJ_hsv2Btn_001.png"));
			static_cast<Sprite*>(_hsvDetail->getSprite())->setSpriteFrame(cache->findFrame(detail == plain ? "GJ_hsvBtn_001.png" : "GJ_hsv2Btn_001.png"));
		}

		// 0x143320
		void toggleVisible()
		{
			const bool text = _mode == 3;
			for (Node* n : _colorItems) n->setVisible(!text);
			if (_textMode)
			{
				for (Node* n : _textItems) n->setVisible(text);
				if (_textInput) _textInput->setVisible(text);
			}
			updateCurrentSelection();
		}

		// 0x143680
		void updateCurrentSelection()
		{
			int m = getActiveMode(false);
			if ((unsigned)(m - 10) < 0x3de)
			{
				_updating = true;
				_customColor = m;
				updateCustomColorLabels();
				m = 0x3f0;
				_updating = false;
			}
			highlightSelected(getButtonByTag(m));
		}

		// 0x143110
		void onSelectMode(int tag)
		{
			_mode = tag;
			_title->setString(tag == 1 ? "Base Color" : tag == 2 ? "Detail Color" : "Insert Text");
			_baseSprite->updateBGImage(res(_mode == 1 ? "GJ_button_03.png" : "GJ_button_04.png"));
			_detailSprite->updateBGImage(res(_mode == 2 ? "GJ_button_03.png" : "GJ_button_04.png"));
			if (_textSprite) _textSprite->updateBGImage(res(_mode == 3 ? "GJ_button_03.png" : "GJ_button_04.png"));
			toggleVisible();
			_hsvBase->setVisible(_mode == 1);
			_hsvBase->setEnabled(_mode == 1);
			_hsvDetail->setVisible(_mode == 2);
			_hsvDetail->setEnabled(_mode == 2);
			_liveBtn->setVisible(_mode != 3);
			_liveBtn->setEnabled(_mode != 3);
			updateHSVButtons();
			updateColorSprite();
			setChannelLabel(getActiveMode(true));
		}

		// 0x143e40
		void onSelectColor(Node* item)
		{
			int tag = item->getTag();
			if (tag == 0x3f0) tag = _customColor;
			updateSelected(tag);
			highlightSelected(static_cast<ButtonSprite*>(static_cast<MenuItemSpriteExtra*>(item)->getSprite()));
			updateColorSprite();
			setChannelLabel(getActiveMode(true));
		}

		// 0x1436e0
		void onUpdateCustomColor(int tag)
		{
			_updating = true;
			_customColor = std::clamp(_customColor + (tag == 1 ? 1 : -1), 10, 999);
			updateCustomColorLabels();
			updateSelected(_customColor);
			_updating = false;
			updateColorSprite();
			setChannelLabel(_customColor);
		}

		// 0x143d20
		void updateCustomColorLabels()
		{
			char b[16];
			std::snprintf(b, sizeof b, "%i", _customColor);
			_customSprite->setString(b);
			_customInput->setString(b);
		}

		// 0x143960
		void textChanged(int tag, GDTextInput* t)
		{
			if (_updating) return;
			if (tag == 0)
			{
				_customColor = std::atoi(t->getString().c_str());
				char b[16];
				std::snprintf(b, sizeof b, "%i", _customColor);
				_customSprite->setString(b);
				updateSelected(_customColor);
				updateColorSprite();
				setChannelLabel(_customColor);
			}
			else if (tag == 1)
			{
				_obj->gd->text = t->getString();
				if (_ed) _ed->refreshObjectNodes(_obj);
			}
		}

		// 0x1437b0: a text of one space clears at once
		void textInputOpened(GDTextInput* t)
		{
			if (t->getTag() == 1 && t->getString() == " ")
			{
				onClear();
				t->setDisplayText(" ");
			}
		}

		// 0x143c10
		void onClear()
		{
			if (!_obj) return;
			_updating = true;
			_obj->gd->text = "";
			if (_ed) _ed->refreshObjectNodes(_obj);
			if (_textInput) _textInput->setString("");
			_updating = false;
		}

		// 0x143ca0
		void onBreakApart()
		{
			if (!_obj) return;
			EdObj* o = _obj;
			LevelEditorLayer* ed = _ed;
			onClose();
			if (ed) ed->breakApartTextObject(o);
		}

		// 0x141d80
		void updateKerningLabel()
		{
			if (!_kerningLabel) return;
			_kerningLabel->setAdditionalKerning((float)_kerning);
			_kerningLabel->setString("Kerning: " + std::to_string(_kerning));
			if (_textInput) _textInput->setString(_textInput->getString());
		}

		// 0x141f50
		void sliderChanged(float v)
		{
			_kerning = (int)std::round(v * 30.f - 10.f);
			if (_obj)
			{
				_obj->gd->f<int>(0x570) = _kerning;
				if (_ed) _ed->refreshObjectNodes(_obj);
			}
			updateKerningLabel();
		}

		// 0x142ff0
		void onNextColorChannel()
		{
			if (!_ed) return;
			const int c = _ed->getNextColorChannel();
			int tag = c;
			if ((unsigned)(c - 10) < 0x3de)
			{
				tag = 0x3f0;
				_updating = true;
				_customColor = c;
				updateCustomColorLabels();
				_updating = false;
			}
			updateSelected(c);
			highlightSelected(getButtonByTag(tag));
			updateColorSprite();
			setChannelLabel(c);
		}

		// 0x142c20
		void onHSV(int tag)
		{
			const Hsv v = getHSV(_obj, _objs, _mode);
			std::string title = tag == 1 ? (_hasBase ? "Base HSV" : "Detail HSV") : "Detail HSV";
			Color32 c = _colorSprite->getColor();
			showHSVWidgetPopup(v.h, v.s, v.v, v.absS, v.absV, c, title, [this, tag](float h, float s, float val, bool absS, bool absV) { hsvPopupClosed(tag, h, s, val, absS, absV); });
		}

		// 0x142eb0
		void hsvPopupClosed(int tag, float h, float s, float v, bool absS, bool absV)
		{
			for (EdObj* e : list())
			{
				int* c = relativeColor(*e->gd, tag == 1 ? 1 : 2);
				if (!c) continue;
				unsigned char* p = reinterpret_cast<unsigned char*>(c);
				std::memcpy(p + 0x10, &h, 4);
				std::memcpy(p + 0x14, &s, 4);
				std::memcpy(p + 0x18, &v, 4);
				p[0x1c] = absS;
				p[0x1d] = absV;
				if (_ed) _ed->refreshObjectNodes(e);
			}
			updateHSVButtons();
		}

		// 0x142530
		void onEditColor()
		{
			if (!_ed) return;
			showColorSelectPopup(_ed->_gdSettings.get(), getActiveMode(true), [this] { updateColorSprite(); });
		}

		// 0x1423c0
		void onBrowse()
		{
			if (!_ed) return;
			showColorSetupPicker(_ed->_gdSettings.get(), [this](int c) { colorSetupClosed(c); });
		}

		// 0x142450
		void colorSetupClosed(int channel)
		{
			updateSelected(channel);
			int tag = channel;
			if ((unsigned)(channel - 10) < 0x3de)
			{
				_customColor = channel;
				tag = 0x3f0;
				_updating = true;
				updateCustomColorLabels();
				_updating = false;
			}
			highlightSelected(getButtonByTag(tag));
			updateColorSprite();
			setChannelLabel(channel);
		}

		void onCopy()   // 0x1420b0
		{
			if (_ed) _ed->_editorUI->copyObjectState(_obj);
		}

		// 0x142110
		void onPaste()
		{
			if (_ed && _ed->_copiedState)
				for (EdObj* e : list())
				{
					_ed->_editorUI->pasteColorInto(e);
					e->gd->f<bool>(0x484) = true;
					_ed->refreshObjectNodes(e);
				}
			updateCurrentSelection();
			updateColorSprite();
			setChannelLabel(getActiveMode(true));
			updateHSVButtons();
		}

		// 0x142270
		void onSettings()
		{
			showCustomizeObjectSettingsPopup(_obj, _objs, [this] {
				// (+0x3f0: the setting changed: the layer reopens on the new slots)
				EdObj* o = _obj;
				auto objs = _objs;
				onClose();
				showCustomizeObjectLayer(o, objs);
			});
		}

		// 0x141fa0
		void onLiveEdit()
		{
			const int c = getActiveMode(true);
			LevelEditorLayer* ed = _ed;
			onClose();
			if (!ed) return;
			EditorUI* ui = ed->_editorUI;
			for (EdObj* e : ui->getSelectedObjects())
			{
				e->gd->f<bool>(0x475) = false;
				ed->updateObjectEditorColor(e);
			}
			ui->showLiveColorSelectForMode(c);
		}

		// 0x1441a0
		void onClose()
		{
			_customInput->detach();
			_customInput->onTextChanged = nullptr;
			if (_textInput)
			{
				_textInput->detach();
				_textInput->onTextChanged = nullptr;
				_textInput->onOpened = nullptr;
			}
			s_customColor = _customColor;
			if (_ed) _ed->_editorUI->updateObjectInfoLabel();
			close();
		}

		LevelEditorLayer* _ed = nullptr;
		EdObj* _obj = nullptr;                // +0x2b0
		std::vector<EdObj*> _objs;            // +0x2b8
		std::vector<ButtonSprite*> _colorButtons;   // +0x2c0
		std::vector<Node*> _colorItems;       // +0x2c8
		std::vector<Node*> _textItems;        // +0x2d0
		int _mode = 1;                        // +0x2e8
		int _customColor = 0;                 // +0x2ec
		bool _hasBase = false;                // +0x2f0
		bool _hasDetail = false;              // +0x2f1
		bool _noGlow = false;                 // +0x2f2
		MenuItemSpriteExtra* _baseBtn = nullptr;     // +0x2f8
		MenuItemSpriteExtra* _detailBtn = nullptr;   // +0x300
		MenuItemSpriteExtra* _textBtn = nullptr;     // +0x308
		ButtonSprite* _baseSprite = nullptr;
		ButtonSprite* _detailSprite = nullptr;
		ButtonSprite* _textSprite = nullptr;
		MenuItemSpriteExtra* _hsvBase = nullptr;     // +0x310
		MenuItemSpriteExtra* _hsvDetail = nullptr;   // +0x318
		Label* _title = nullptr;              // +0x320
		Label* _channelLabel = nullptr;       // +0x328
		GDTextInput* _customInput = nullptr;  // +0x330
		GDTextInput* _textInput = nullptr;    // +0x338
		int _kerning = 0;                     // +0x340
		Label* _kerningLabel = nullptr;       // +0x348
		Slider* _kerningSlider = nullptr;     // +0x350
		ButtonSprite* _customSprite = nullptr;       // +0x358
		MenuItemSpriteExtra* _customItem = nullptr;  // +0x360
		MenuItemSpriteExtra* _arrowUp = nullptr;     // +0x368
		MenuItemSpriteExtra* _arrowDown = nullptr;   // +0x370
		ui::Scale9Sprite* _customBox = nullptr;      // +0x378
		ColorChannelSprite* _colorSprite = nullptr;  // +0x380
		MenuItemSpriteExtra* _colorItem = nullptr;   // +0x388
		MenuItemSpriteExtra* _liveBtn = nullptr;     // +0x390
		bool _textMode = false;               // +0x399
		bool _updating = false;               // +0x39a
	};

	// 0x144290
	class CustomizeObjectSettingsPopup : public SetupTriggerPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs, std::function<void()> changed)
		{
			if (!initTrigger(obj, objs, 320.f, 200.f, 1, 0.f)) return false;
			_changedCb = std::move(changed);
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Settings");
			addCloseButton("OK");
			addHelpButton("Help", "Change if a single color object is treated as base or detail color.", 1.f);
			const Size w = Director::getInstance()->getVisibleSize();
			const Vec2 c(w.width * 0.5f, w.height * 0.5f + 10.f);
			const int v = (int)getValue(0x1f1);
			createCustomToggleValueControl(0, v == 0, true, "Default", c + Vec2(-100.f, 0.f), true);
			createCustomToggleValueControl(1, v == 1, true, "Base", c, true);
			createCustomToggleValueControl(2, v == 2, true, "Detail", c + Vec2(100.f, 0.f), true);
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}

		void onCustomToggleTriggerValue(int tag) override
		{
			_changed = true;
			updateValue(0x1f1, (float)tag);
			for (int i = 0; i < 3; i++)
				if (auto* t = customToggle(i)) t->toggle(tag == i);
		}

		void onClose() override
		{
			const bool reopen = _changed && _changedCb;
			auto cb = _changedCb;
			SetupTriggerPopup::onClose();
			if (reopen) cb();
		}

	private:
		std::function<void()> _changedCb;   // +1000
		bool _changed = false;              // +0x3f0
	};
}

void showCustomizeObjectLayer(EdObj* obj, const std::vector<EdObj*>& objs)
{
	auto* p = new CustomizeObjectLayer();
	if (!p->initLayer(obj, objs))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}

void showCustomizeObjectSettingsPopup(EdObj* obj, const std::vector<EdObj*>& objs, std::function<void()> changed)
{
	auto* p = new CustomizeObjectSettingsPopup();
	if (!p->init(obj, objs, std::move(changed)))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}
