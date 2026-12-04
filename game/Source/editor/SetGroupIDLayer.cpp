// GD 2.2091's SetGroupIDLayer (Edit Group; init 0x58e630). GD's class is an FLAlertLayer; it sits on SetupTriggerPopup
// for the IDNameInput (FUN_1403c78c0) only and keeps its own object pointers (+0x2a0 / +0x2a8).
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include "ButtonSprite.h"
#include "ConfigureValuePopup.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "ScrollableContentLayer.h"
#include "SetupTriggerPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
	int s_lastGroupID = 0;   // GameManager +0x3f0: the popup opens on the last group

	std::string font(const char* n) { return GameToolbox::getTextureString(n); }

	// EffectGameObject's vtable +0x5f8 (0x64dd20) + +0x608 (0x64de90): what has an order and a channel
	bool hasOrder(const EdObj* e)
	{
		const gdobj::GDObj& o = *e->gd;
		if (o.f<int>(0x4e8) != 1) return false;   // (GameObject's slot returns 0)
		if (o.f<bool>(0x4ec)) return true;
		switch (e->id())
		{
		case 0xc8: case 0xc9: case 0xca: case 0xcb: case 0x536: case 0xb56:
			return true;
		}
		return gdobj::isOrderObject(e->id());
	}

	class SetGroupIDLayer : public SetupTriggerPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			_obj = obj;
			if (!obj) _objs = objs;
			if (!initPopup(390.f, 310.f, 1, 0.f)) return false;
			_shade = 200;   // (the layer's colour: setOpacity(200) in init)
			_disableText = true;
			_ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			_groupID = s_lastGroupID;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			auto box = ui::Scale9Sprite::create(font("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			box->setOpacity(50);
			box->setContentSize({360.f, 68.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(Vec2(cx, cy - 17.f));

			auto title = [&](const char* text, Vec2 at) {
				auto* l = Label::createWithBMFont(font("goldFont.fnt"), text);
				l->setPosition(at);
				_mainLayer->addChild(l);
				l->setScale(0.65f);
				return l;
			};
			Label* layer1 = title("Editor L", Vec2(cx - 125.f, (cy + 155.f) - 16.f));
			Label* layer2 = title("Editor L2", Vec2(cx, (cy + 155.f) - 16.f));
			Label* addTitle = title("Add Group ID", Vec2(cx, cy + 80.f));
			Label* zOrder = title("Z Order", layer1->getPosition() + Vec2(250.f, 0.f));
			Label* zLayer = title("Z Layer", Vec2(cx, cy - 64.f));

			// (initPopup's menu: at z 10, GD's goes to the bottom row)
			_buttonMenu->setPosition(Vec2(cx, (cy - 155.f) + 23.f));
			auto* okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto* ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			_buttonMenu->addChild(ok);

			auto scaled = [&](const char* frame, float scale, std::function<void(Node*)> cb, Vec2 at) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(scale);
				auto* b = MenuItemSpriteExtra::create(s, std::move(cb));
				fitItemToScaledSprite(b);
				_buttonMenu->addChild(b);
				b->setPosition(at);
				return b;
			};
			scaled("GJ_plus2Btn_001.png", 0.8f, [this](Node*) { onNextFreeLayer(false); }, _buttonMenu->convertToNodeSpace(layer1->getPosition()) + Vec2(50.f, 0.f));
			scaled("GJ_plus2Btn_001.png", 0.8f, [this](Node*) { onNextFreeLayer(true); }, _buttonMenu->convertToNodeSpace(layer2->getPosition()) + Vec2(54.f, 0.f));
			scaled("GJ_optionsBtn_001.png", 0.35f, [this](Node*) { onGroupIDOptions(); }, _buttonMenu->convertToNodeSpace(addTitle->getPosition()) + Vec2(73.f, 0.f));

			auto* help = InfoAlertButton::create("Help",
				"<cg>Add</c> assigns up to 10 groups to the selected object(s).\n <cy>P</c> sets a single object as group parent.\n<cl>Editor L1 and L2</c> places the object(s) on an editor layer.\n<cp>Z layer</c> sets the draw layer of the object(s). T layers are above, while B layers are below the player.\n<cr>Z order</c> sets the draw order of the object(s) within the Z layer.\n<ca>CH</c> sets the channel of the object(s).\n<co>ORD</c> sets the order of the object(s).\n<cj>Extra</c> has more advanced options.\n<cg>Preview</c> makes touch toggled triggers preview in editor.\n<cy>Playback</c> starts playback from this object.",
				0.8f, false, 0.f, 0.9f);
			_buttonMenu->addChild(help);
			help->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx + 195.f) - 17.f, (cy + 155.f) - 17.f)));

			_l1Input = createTextInput(layer1->getPosition() + Vec2(0.f, -30.f), 5, "L1", 50.f, 2);
			_l2Input = createTextInput(layer2->getPosition() + Vec2(0.f, -30.f), 6, "L2", 50.f, 3);
			const Vec2 idAt = addTitle->getPosition() + Vec2(-80.f, -31.f);
			_groupInput = createIDNameInput(1, 1, "", idAt, 1.f, 6);

			auto* addSprite = ButtonSprite::create("Add", 50, 0, 0.7f, true, font("goldFont.fnt"), font("GJ_button_04.png"), 25.f);
			auto* add = MenuItemSpriteExtra::create(addSprite, [this](Node*) { onAddGroup(); });
			_buttonMenu->addChild(add);
			add->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx + 85.f) + (obj ? -20.f : 0.f), idAt.y)));
			if (obj)
			{
				auto* pSprite = ButtonSprite::create("P", 50, 0, 0.7f, false, font("goldFont.fnt"), font("GJ_button_04.png"), 25.f);
				auto* p = MenuItemSpriteExtra::create(pSprite, [this](Node*) { onAddGroupParent(); });
				_buttonMenu->addChild(p);
				p->setPosition(add->getPosition() + Vec2(60.f, 0.f));
			}
			_zInput = createTextInput(zOrder->getPosition() + Vec2(0.f, -30.f), 7, "Z", 50.f, 2);

			// the group buttons: FUN_140080ef0 (360 x 68), a menu on its content
			_scroll = ScrollableContentLayer::create(Size(360.f, 68.f));
			_scroll->setAnchorPoint(Vec2(0.f, 0.f));
			_scroll->setPosition(box->getPosition() - Vec2(180.f, 34.f));
			_mainLayer->addChild(_scroll, 0);
			_groupMenu = GDMenu::create();
			_groupMenu->setAnchorPoint(Vec2(0.f, 0.f));
			_groupMenu->setContentSize(Size(0.f, 0.f));
			_groupMenu->setPosition(Vec2(0.f, 0.f));
			_scroll->ensureOwnedContentNode()->addChild(_groupMenu);
			auto* touch = PointerEventListener::create();
			touch->onPointerDown = [this](PointerEvent* e) { _scroll->feedTouchBegan(e->getLocation()); return true; };
			touch->onPointerMove = [this](PointerEvent* e) { _scroll->feedTouchMoved(e->getLocation()); };
			touch->onPointerUp = [this](PointerEvent* e) { _scroll->feedTouchEnded(e->getLocation()); };
			_eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);

			static const struct { const char* name; int tag; } kLayers[10] = {{"B5", -5}, {"B4", -3}, {"B3", -1}, {"B2", 1}, {"B1", 3},
				{"T1", 5}, {"T2", 7}, {"T3", 9}, {"T4", 11}, {"Default", 0}};
			Vector<Node*> row;
			for (const auto& z : kLayers)
			{
				auto* s = ButtonSprite::create(z.name, 220, 0, 0.3f, false, font("bigFont.fnt"), font("GJ_button_04.png"), 25.f);
				_zButtons.push_back(s);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onZLayer(n->getTag()); });
				b->setTag(z.tag);
				s->setTag(z.tag);
				_buttonMenu->addChild(b);
				row.pushBack(b);
			}
			GameToolbox::alignItemsHorizontally(row, 5.f, _buttonMenu->convertToNodeSpace(zLayer->getPosition() + Vec2(0.f, -28.f)));
			determineStartValues();

			float modeX = 40.f;
			if (_zLayer == -100 && !_objs.empty())
			{
				modeX = 55.f;
				for (int i = 0; i < 2; i++)
				{
					auto* s = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
					s->setColor(i == 0 ? Color32(255, 0, 0, 255) : Color32(0, 255, 0, 255));
					s->setOpacity(100);
					auto* l = Label::createWithBMFont(font("bigFont.fnt"), i == 0 ? "-" : "+");
					s->addChild(l);
					l->setScale(1.4f);
					l->setPosition(s->convertToNodeSpace(Vec2(0.f, 0.f)) + Vec2(2.f, 2.5f));
					s->setScale(0.3f);
					auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onZLayerShift(n->getTag()); });
					fitItemToScaledSprite(b);
					_buttonMenu->addChild(b);
					b->setTag(i);
					b->setPosition(_buttonMenu->convertToNodeSpace(zLayer->getPosition() + Vec2(i == 0 ? -40.f : 40.f, -2.f)));
					b->setSizeMult(2.f);
				}
			}

			// the parent mode (getParentMode): "(n)" of the object, of all the objects when equal, else "(-)"
			int mode = -1;
			bool mixed = false;
			if (_obj) mode = gdobj::getParentMode(*_obj->gd);
			else
				for (EdObj* o : _objs)
				{
					const int m = gdobj::getParentMode(*o->gd);
					if (mode != -1 && mode != m)
					{
						mixed = true;
						break;
					}
					mode = m;
				}
			char text[32];
			if (mode == -1 || mixed) std::snprintf(text, sizeof text, "(-)");
			else std::snprintf(text, sizeof text, "(%i)", mode);
			auto* modeLabel = Label::createWithBMFont(font("chatFont.fnt"), text);
			modeLabel->setPosition(zLayer->getPosition() + Vec2(modeX, -2.f));
			_mainLayer->addChild(modeLabel);
			modeLabel->setScale(0.6f);
			modeLabel->setColor(Color32(0, 0, 0, 255));

			if (_hasOrder)
			{
				const float rowY = (cy - 155.f) + 25.f;
				const Vec2 ordAt(cx - 125.f, rowY), chAt(cx + 125.f, rowY);
				_ordInput = createTextInput(ordAt, 3, "ORD", 50.f, 2);
				updateEditorOrderLabel();
				_chInput = createTextInput(chAt, 4, "CH", 50.f, 2);
				updateOrderChannelLabel();
				scaled("GJ_plus2Btn_001.png", 0.8f, [this](Node*) { onNextFreeOrderChannel(); }, _buttonMenu->convertToNodeSpace(chAt) + Vec2(-75.f, 0.f));
			}
			updateGroupIDLabel();
			updateEditorLabel();
			updateEditorLabel2();
			updateZOrderLabel();
			updateZLayerButtons();
			updateGroupIDButtons();

			const Vec2 side = _buttonMenu->convertToNodeSpace(Vec2(cx + 217.f, cy + 142.f));
			auto small = [&](const char* text, std::function<void(Node*)> cb) {
				auto* s = ButtonSprite::create(text, 20, 0, 0.5f, true, font("goldFont.fnt"), font("GJ_button_04.png"), 25.f);
				return MenuItemSpriteExtra::create(s, std::move(cb));
			};
			auto* copy = small("Copy", [this](Node*) { onCopy(); });
			auto* paste = small("Paste", [this](Node*) { onPaste(); });
			auto* extra = small("Extra", [this](Node*) { onExtra(); });
			auto* extra2 = small("Extra2", [this](Node*) { onExtra2(); });
			auto* anim = small("Anim", [this](Node*) { onAnim(); });
			if (obj)
			{
				_buttonMenu->addChild(copy);
				copy->setPosition(side);
			}
			if (obj || (_ed && _ed->_copiedState))
			{
				_buttonMenu->addChild(paste);
				paste->setPosition(obj ? side + Vec2(0.f, -31.f) : side);
			}
			_buttonMenu->addChild(extra);
			extra->setPosition(side + Vec2(0.f, -62.f));
			_buttonMenu->addChild(extra2);
			extra2->setPosition(side + Vec2(0.f, -93.f));
			_buttonMenu->addChild(anim);
			anim->setPosition(side + Vec2(0.f, -124.f));

			const Vec2 toggles(cx + 217.f, (cy + 142.f) - 164.f);
			auto toggle = [&](const char* text, std::function<void(MenuItemToggler*)> cb, bool on, float dy) {
				createToggleButton(text, std::move(cb), on, _buttonMenu, toggles + Vec2(0.f, dy), this, 0.7f, 0.3f, 80.f, Vec2(0.f, 2.f), "goldFont.fnt", true);
			};
			if (_ed)
			{
				if (obj && obj->gd->f<int>(0x4e8) == 1)
				{
					toggle("Preview", [this](MenuItemToggler*) { onToggleGuide(); }, obj->gd->f<bool>(0x6f8), -0.f);
					toggle("Playback", [this](MenuItemToggler*) { _ed->_playbackObject = _ed->_playbackObject == _obj ? nullptr : _obj; }, _ed->_playbackObject == obj, -38.f);
					toggle("Trace Out", [this](MenuItemToggler*) { _ed->_traceOut = _ed->_traceOut == _obj ? nullptr : _obj; }, _ed->_traceOut == obj, -76.f);
				}
				if (obj) toggle("Trace In", [this](MenuItemToggler*) { _ed->_traceIn = _ed->_traceIn == _obj ? nullptr : _obj; }, _ed->_traceIn == obj, -114.f);
			}
			_disableText = false;
			_disableTextDelegate = false;   // (initPopup set it: the ID field reaches this layer through the framework's onText)
			return true;
		}

		void onClose() override
		{
			s_lastGroupID = _groupID;
			for (GDTextInput* i : {_groupInput, _l1Input, _l2Input, _zInput, _ordInput, _chInput})
				if (i)
				{
					i->detach();
					i->onTextChanged = nullptr;
					i->onClosed = nullptr;
				}
			for (EdObj* o : list()) o->gd->f<bool>(0x484) = true;
			if (_ed)
			{
				_ed->_editorUI->updateObjectInfoLabel();
				if (_addedGroup) _ed->resetToggledGroupsAndObjects();
				if (_obj && (_orderDirty || _channelDirty)) _ed->_sortTriggersDirty = true;   // +0x39f8
				_ed->_ldmDirty = true;
				for (EdObj* o : list()) _ed->refreshObjectNodes(o);
			}
			close();
		}

	protected:
		void onValueChanged(int tag, float) override
		{
			// IDNameInput's field: textChanged, tag 1
			if (tag == 1 && !_disableText) setGroup(std::atoi(_groupInput->getString().c_str()));
		}

	private:
		std::vector<EdObj*> list() const { return _obj ? std::vector<EdObj*>{_obj} : _objs; }
		void setGroup(int v) { _groupID = std::min(v, 9999); }

		// 0x590d90
		GDTextInput* createTextInput(Vec2 at, int tag, const char* placeholder, float width, int arrow)
		{
			auto box = ui::Scale9Sprite::create(font("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({width, 30.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(at);
			auto* input = GDTextInput::create(width, 40.f, placeholder, "bigFont.fnt");
			_mainLayer->addChild(input, 0x14);
			input->setPosition(at);
			input->setMaxLabelScale(0.6f);
			input->setMaxLabelWidth(40.f);
			input->setCharLimit(6);
			input->setAllowedChars(tag == 7 ? "0123456789-" : "0123456789");
			input->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
			input->setLabelPlaceholderScale(0.5f);
			input->setTag(tag);
			input->onTextChanged = [this, tag](GDTextInput* t) { textChanged(tag, t); };
			char frame[32];
			std::snprintf(frame, sizeof frame, "GJ_arrow_0%i_001.png", arrow);
			auto make = [&](bool right) {
				auto* s = Sprite::createWithSpriteFrameName(frame);
				if (right) s->setFlippedX(true);
				s->setScale(0.7f);
				auto* b = MenuItemSpriteExtra::create(s, [this, right](Node* n) { onArrow(n->getTag(), right ? 1 : -1); });
				fitItemToScaledSprite(b);
				_buttonMenu->addChild(b);
				b->setPosition(_buttonMenu->convertToNodeSpace(at + Vec2(right ? 45.f : -45.f, 0.f)));
				b->setSizeMult(1.4f);
				b->setTag(tag);
			};
			make(false);
			make(true);
			return input;
		}

		// 0x591d10
		void textChanged(int tag, GDTextInput* t)
		{
			if (_disableText) return;
			const int v = std::atoi(t->getString().c_str());
			switch (tag)
			{
			case 5: _layer1 = v; updateEditorLayerID(); break;
			case 6: _layer2 = v; updateEditorLayerID2(); break;
			case 7: _zOrder = v; updateZOrder(); break;
			case 3: _order = v; updateEditorOrder(); break;
			case 4: _channel = v; updateOrderChannel(); break;
			}
		}

		void setInput(GDTextInput* i, const std::string& text)
		{
			const bool old = _disableText;
			_disableText = true;
			if (i) i->setString(text);
			_disableText = old;
		}

		// 0x591290
		void onArrow(int tag, int d)
		{
			switch (tag)
			{
			case 3: _order = std::max(_order + d, 0); updateEditorOrder(); updateEditorOrderLabel(); break;
			case 4: _channel = std::max(_channel + d, 0); updateOrderChannel(); updateOrderChannelLabel(); break;
			case 5: _layer1 = std::max(_layer1 + d, 0); updateEditorLabel(); updateEditorLayerID(); break;
			case 6: _layer2 = std::max(_layer2 + d, 0); updateEditorLabel2(); updateEditorLayerID2(); break;
			case 7: onZOrderArrow(d); break;
			}
		}

		// the Z Order arrows: mixed = each object moves by the step (a delta shown as "+n"), never to 0
		void onZOrderArrow(int d)
		{
			if (_zOrder == -1000)
			{
				_zOrderDelta += d == 1 ? 1 : -1;
				updateZOrderLabel();
				const int step = d == 1 ? 1 : -1;
				for (EdObj* e : _objs)
				{
					gdobj::GDObj& o = *e->gd;
					if (_zFirst)
					{
						int v = o.f<int>(0x470);
						if (v == 0) v = o.f<int>(0x420);
						o.f<int>(0x470) = v;
					}
					o.f<bool>(0x484) = true;
					int v = o.f<int>(0x470) + step;
					if (v == 0) v = step;
					o.f<int>(0x470) = v;
					if (_ed) _ed->refreshObjectNodes(e);
				}
				_zFirst = false;
				return;
			}
			int v = _zOrder;
			if (d == 1)
			{
				v++;
				if (v == 0) v = 1;
			}
			else
			{
				v--;
				if (v == 0) v = -1;
			}
			if (v < -100) v = -100;
			else if (100 < v) v = 100;
			_zOrder = v;
			char b[16];
			std::snprintf(b, sizeof b, "%i", v);
			setInput(_zInput, b);
			updateZOrder();
		}

		// 0x5915c0
		void determineStartValues()
		{
			_order = 0;
			_channel = 0;
			const std::vector<EdObj*> all = list();
			int layerV = -100, order = -100, channel = -100;
			bool mixed = false, allDefault = false;
			if (!all.empty())
			{
				allDefault = true;
				for (EdObj* e : all)
				{
					const gdobj::GDObj& o = *e->gd;
					if (!mixed)
					{
						int v = o.f<int>(0x46c);
						if (layerV == -100) layerV = v == 0 ? o.f<int>(0x464) : v;
						else
						{
							if (v == 0) v = o.f<int>(0x464);
							if (layerV != v)
							{
								layerV = -100;
								mixed = true;
							}
						}
					}
					if (allDefault) allDefault = o.f<int>(0x46c) == 0;
					if (o.f<int>(0x4e8) == 1)
					{
						_hasOrder = true;
						const int a = o.f<int>(0x6fc);
						order = (order != -100 && order != a) ? 0 : a;
						const int b = o.f<int>(0x700);
						channel = (channel != -100 && channel != b) ? 0 : b;
					}
				}
				if (order != -100) _order = order;
				if (channel != -100) _channel = channel;
			}
			_zLayer = layerV;
			if (allDefault && _zLayer == -100) _zLayer = 0;
			auto common = [&](int off) {
				if (_obj) return (int)_obj->gd->f<short>(off);
				int v = -1;
				for (EdObj* e : _objs)
				{
					const int s = e->gd->f<short>(off);
					if (v != -1 && v != s) return -1;
					v = s;
				}
				return v;
			};
			_layer1 = common(0x4ba);
			_layer2 = common(0x4bc);
			if (_obj)
			{
				const int v = _obj->gd->f<int>(0x470);
				_zOrder = v == 0 ? _obj->gd->f<int>(0x420) : v;
				return;
			}
			int z = -1000;
			for (EdObj* e : _objs)
			{
				int v = e->gd->f<int>(0x470);
				if (z == -1000) z = v == 0 ? e->gd->f<int>(0x420) : v;
				else
				{
					if (v == 0) v = e->gd->f<int>(0x420);
					if (z != v)
					{
						z = -1000;
						break;
					}
				}
			}
			_zOrder = z;
		}

		// 0x592230
		void updateGroupIDButtons()
		{
			for (Node* b : _groupButtons) b->removeFromParent();
			_groupButtons.clear();
			std::map<int, int> counts;   // qsort over the dictionary's keys: ascending
			std::set<int> mainParent, otherParent;
			auto read = [&](EdObj* e) {
				const gdobj::GDObj& o = *e->gd;
				for (int i = 0; i < o.f<short>(0x498); i++)
				{
					const int g = (i < 10 && !o.groups.empty()) ? o.groups[i] : 0;
					counts[g]++;
					if (!o.f<bool>(0x49a) || !_ed) continue;
					auto it = _ed->_groupParents.find(g);
					if (it == _ed->_groupParents.end() || it->second.empty()) continue;
					if (it->second[0] == e) mainParent.insert(g);
					else if (std::find(it->second.begin(), it->second.end(), e) != it->second.end()) otherParent.insert(g);
				}
			};
			for (EdObj* e : list()) read(e);
			const int count = (int)counts.size();
			if (count == 0)
			{
				_scroll->setContentHeight(0.f);
				return;
			}
			const int perRow = count < 11 ? 5 : 10;
			const int spacing = 10 < count ? 0x23 : 0x3a;
			const int width = 10 < count ? 0xf : 0x1e;
			const float mid = count < 11 ? 2.f : 4.5f;
			const float x0 = 180.f - (float)spacing * mid;
			const float rows = std::ceil((float)count / (float)perRow);
			int i = 0;
			for (auto& [g, n] : counts)
			{
				const bool everyone = _obj != nullptr || (int)_objs.size() <= n;
				const char* tex = mainParent.count(g) ? "GJ_button_03.png" : otherParent.count(g) ? "GJ_button_02.png" : everyone ? "GJ_button_04.png" : "GJ_button_05.png";
				char text[16];
				std::snprintf(text, sizeof text, "%i", g);
				auto* s = ButtonSprite::create(text, width, 0, 0.5f, true, font("goldFont.fnt"), font(tex), 20.f);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onRemoveFromGroup(n->getTag()); });
				b->setTag(g);
				_groupMenu->addChild(b);
				b->setPosition(Vec2((float)(i % perRow) * (float)spacing + x0, -18.f - (float)(i / perRow) * 30.f));
				_groupButtons.push_back(b);
				i++;
			}
			_scroll->setContentHeight((float)(int)rows * 30.f + 3.f + 5.f);
		}

		// 0x5930b0 -> the frame after, 0x592d90
		void onRemoveFromGroup(int group)
		{
			if (_removeLock) return;
			for (Node* b : _groupButtons) static_cast<MenuItemSpriteExtra*>(b)->setEnabled(false);
			_removeLock = true;
			_groupToRemove = group;
			scheduleOnce([this](float) { removeGroupNow(); }, 0.f, "removeGroup");
		}
		void removeGroupNow()
		{
			_removeLock = false;
			const int g = _groupToRemove;
			if (_ed && (hasParentState(g)))
			{
				if (_obj) _ed->removeGroupParent(_obj, g);
				else
					for (EdObj* e : _objs)
					{
						auto it = _ed->_groupParents.find(g);
						if (it != _ed->_groupParents.end() && std::find(it->second.begin(), it->second.end(), e) != it->second.end())
							_ed->removeGroupParent(e, g);
					}
			}
			else
			{
				_addedGroup = true;
				for (EdObj* e : list())
				{
					gdobj::removeObjectFromGroup(*e->gd, g);
					if (_ed) _ed->editorRemoveFromGroup(e, g);
				}
			}
			updateGroupIDButtons();
			_groupToRemove = 0;
		}
		// m_parentGroups / +0x338 (updateGroupIDButtons' two dictionaries): the shown group has parent objects among the selection
		bool hasParentState(int g) const
		{
			if (!_ed) return false;
			auto it = _ed->_groupParents.find(g);
			if (it == _ed->_groupParents.end()) return false;
			for (EdObj* e : list())
				if (e->gd->f<bool>(0x49a) && std::find(it->second.begin(), it->second.end(), e) != it->second.end()) return true;
			return false;
		}

		// 0x593190
		void onAddGroup()
		{
			_addedGroup = true;
			for (EdObj* e : list())
				if (gdobj::addObjectToGroupChecked(*e->gd, _groupID) == 1 && _ed) _ed->_ldmDirty = true;
			updateGroupIDButtons();
		}
		// 0x593310
		void onAddGroupParent()
		{
			if (!_obj) return;
			gdobj::GDObj& o = *_obj->gd;
			bool held = false;
			for (int i = 0; i < o.f<short>(0x498); i++)
				if (o.groups[i] == _groupID) held = true;
			if (!held)
			{
				const int r = gdobj::addObjectToGroupChecked(o, _groupID);
				if (r == 0)
				{
					updateGroupIDButtons();
					return;
				}
				if (r == 1 && _ed) _ed->_ldmDirty = true;
			}
			if (_ed) _ed->setGroupParent(_obj, _groupID);
			updateGroupIDButtons();
		}

		// 0x593480
		void onZLayer(int tag)
		{
			_zLayer = tag;
			for (EdObj* e : list())
			{
				gdobj::GDObj& o = *e->gd;
				if (!o.f<bool>(0x468)) o.f<int>(0x46c) = tag;
				o.f<bool>(0x484) = true;
				if (_ed) _ed->refreshObjectNodes(e);
			}
			updateZLayerButtons();
		}
		// 0x593540
		void onZLayerShift(int tag)
		{
			const int step = tag == 1 ? 2 : -2;
			for (EdObj* e : _objs)
			{
				gdobj::GDObj& o = *e->gd;
				int v = o.f<int>(0x46c);
				if (v == 0) v = o.f<int>(0x464);
				v = std::clamp(v + step, -5, 11);
				if (!o.f<bool>(0x468)) o.f<int>(0x46c) = v;
				o.f<bool>(0x484) = true;
				if (_ed) _ed->refreshObjectNodes(e);
			}
		}
		void updateEditorLayerID() { for (EdObj* e : list()) e->gd->f<short>(0x4ba) = (short)_layer1; }    // 0x593620
		void updateEditorLayerID2() { for (EdObj* e : list()) e->gd->f<short>(0x4bc) = (short)_layer2; }   // 0x5936a0
		// 0x593720 / 0x5938a0: getNextFreeEditorLayer 0x3f8ac0
		void onNextFreeLayer(bool second)
		{
			if (!_ed) return;
			const int v = _ed->nextFreeEditorLayer();
			if (second)
			{
				_layer2 = v;
				updateEditorLayerID2();
				updateEditorLabel2();
			}
			else
			{
				_layer1 = v;
				updateEditorLayerID();
				updateEditorLabel();
			}
		}
		// 0x594230: FUN_1403f8850
		void onNextFreeOrderChannel()
		{
			if (!_ed) return;
			_channel = _ed->nextFreeOrderChannel();
			updateOrderChannel();
			updateOrderChannelLabel();
		}
		// 0x593a20
		void onGroupIDOptions()
		{
			if (!_ed) return;
			showConfigureValuePopup("GroupID Offset", (float)_ed->_gdSettings->f<int>(0x1bc), 0.f, 9999.f, 1,
				"This lets you set a Group ID offset that Next Free will take into account and start from. Useful for collaborations.",
				0x1a, [this](int tag, float value) {
					const float r = std::round(value);
					if (tag == 0x1a) _ed->_gdSettings->f<int>(0x1bc) = (int)std::max(r, 0.f);
				});
		}
		// 0x593db0
		void updateZOrder()
		{
			_zOrderDelta = 0;
			for (EdObj* e : list())
			{
				e->gd->f<int>(0x470) = _zOrder;
				e->gd->f<bool>(0x484) = true;
				if (_ed) _ed->refreshObjectNodes(e);
			}
		}
		std::string number(int v, const char* none = "")
		{
			if (v < 0) return none;
			char b[16];
			std::snprintf(b, sizeof b, "%i", v);
			return b;
		}
		void updateEditorLabel() { setInput(_l1Input, number(_layer1)); }    // 0x593e50
		void updateEditorLabel2() { setInput(_l2Input, number(_layer2)); }   // 0x593ee0
		// 0x593f70
		void updateZOrderLabel()
		{
			std::string text = "Mixed";
			if (_zOrder == -1000)
			{
				if (_zOrderDelta != 0)
				{
					char b[16];
					std::snprintf(b, sizeof b, "%s%i", 0 < _zOrderDelta ? "+" : "", _zOrderDelta);
					text = b;
				}
			}
			else
			{
				char b[16];
				std::snprintf(b, sizeof b, "%i", _zOrder);
				text = b;
			}
			setInput(_zInput, text);
		}
		void updateGroupIDLabel() { setInput(_groupInput, number(_groupID)); }   // 0x594030
		void updateEditorOrderLabel() { setInput(_ordInput, _order == 0 ? "" : number(_order)); }       // 0x5940d0
		void updateOrderChannelLabel() { setInput(_chInput, _channel == 0 ? "" : number(_channel)); }   // 0x594180
		// 0x5943b0
		void updateZLayerButtons()
		{
			for (ButtonSprite* s : _zButtons) s->updateBGImage(font(_zLayer == s->getTag() ? "GJ_button_02.png" : "GJ_button_04.png"));
		}
		// 0x594440
		void updateOrderChannel()
		{
			_channelDirty = true;
			for (EdObj* e : list())
				if (hasOrder(e)) e->gd->f<int>(0x700) = _channel;
		}
		// 0x594510
		void updateEditorOrder()
		{
			_orderDirty = true;
			for (EdObj* e : list())
				if (hasOrder(e)) e->gd->f<int>(0x6fc) = _order;
		}
		// 0x591920
		void onCopy()
		{
			if (_ed) _ed->_editorUI->copyObjectState(_obj);
		}
		// 0x591980
		void onPaste()
		{
			if (!_ed) return;
			if (_ed->_copiedState)
			{
				const auto all = list();
				for (EdObj* e : all)
				{
					gdobj::duplicateAttributes(*e->gd, *_ed->_copiedState);
					e->gd->f<bool>(0x484) = true;
				}
				if (!GameManager::getInstance()->getGameVariable("0156"))
					for (EdObj* e : all) gdobj::applyGroupState(*e->gd, *_ed->_copiedState);
				for (EdObj* e : all) _ed->refreshObjectNodes(e);
			}
			_disableText = true;
			determineStartValues();
			updateGroupIDLabel();
			updateEditorLabel();
			updateEditorLabel2();
			updateZOrderLabel();
			updateZLayerButtons();
			updateGroupIDButtons();
			_disableText = false;
		}
		void onExtra() { showObjectOptionsPopup(_obj, _objs); }     // 0x591b30: FUN_1405948e0
		void onExtra2() { showObjectOptions2Popup(_obj, _objs); }   // 0x591b60
		// 0x591ca0
		void onAnim()
		{
			if (_ed) _ed->_editorUI->createNewKeyframeAnim();
			onClose();
		}
		// 0x590b20
		void onToggleGuide()
		{
			gdobj::GDObj& o = *_obj->gd;
			o.f<bool>(0x6f8) = !o.f<bool>(0x6f8);
			if (_ed && _ed->tryUpdateSpeedObject(_obj, false)) _ed->_speedObjectsDirty = true;   // (DrawGridLayer +0x395)
		}

		LevelEditorLayer* _ed = nullptr;
		EdObj* _obj = nullptr;                      // +0x2a0
		std::vector<EdObj*> _objs;                  // +0x2a8
		std::vector<ButtonSprite*> _zButtons;       // +0x2b0
		std::vector<Node*> _groupButtons;           // +0x2b8
		GDTextInput* _l1Input = nullptr;            // +0x2c0
		GDTextInput* _l2Input = nullptr;            // +0x2c8
		GDTextInput* _zInput = nullptr;             // +0x2d0
		GDTextInput* _groupInput = nullptr;         // +0x2d8
		GDTextInput* _ordInput = nullptr;           // +0x2e0
		GDTextInput* _chInput = nullptr;            // +0x2e8
		bool _hasOrder = false;                     // +0x2f0
		int _channel = 0;                           // +0x2f4
		bool _channelDirty = false;                 // +0x2f8
		int _groupID = 0;                           // +0x2fc
		int _layer1 = 0;                            // +0x300
		int _layer2 = 0;                            // +0x304
		int _zOrder = -1000;                        // +0x308
		int _zOrderDelta = 0;                       // +0x30c
		bool _zFirst = true;                        // +0x310
		int _zLayer = 0;                            // +0x314
		int _order = 0;                             // +0x318
		bool _orderDirty = false;                   // +0x31c
		bool _disableText = false;                  // +0x31d
		bool _removeLock = false;                   // +0x31e
		int _groupToRemove = 0;                     // +0x320
		bool _addedGroup = false;                   // +0x324
		ScrollableContentLayer* _scroll = nullptr;  // +0x340
		GDMenu* _groupMenu = nullptr;               // +0x348
	};
}

void showSetGroupIDLayer(EdObj* obj, const std::vector<EdObj*>& objs)
{
	auto* p = new SetGroupIDLayer();
	if (!p->init(obj, objs))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}
