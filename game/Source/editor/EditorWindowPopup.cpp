// GD 2.2091's EditorWindowPopup (ctor 0x123530, init 0x17dde0): the editor's non-modal windows, and the four kinds EditorUI
// opens (onPause(int) 0x1ac780): 1 EditorCommandsPopup, 3 FindObjectPopup, 4 GridSettingsLayer, 5 MoveStepPopup.
#include "EditorWindowPopup.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "axmol/2d/ClippingRectangleNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"
#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "GameToolbox/getTextureString.h"

using namespace ax;

namespace
{
	float sL() { return Director::getInstance()->getVisibleOrigin().x; }
	float sB() { return Director::getInstance()->getVisibleOrigin().y; }
	float sT() { return sB() + Director::getInstance()->getVisibleSize().height; }
	float sR() { return sL() + Director::getInstance()->getVisibleSize().width; }
	std::string tex(const char* n) { return GameToolbox::getTextureString(n); }

	struct SavedWindow { Vec2 pos; float w = 0.f, h = 0.f, scale = 0.f; bool valid = false; };
	// GameManager +0x478 (map id -> position, size, scale): the windows reopen where they were left
	std::map<int, SavedWindow> s_saved;

	class EditorWindow : public SetupTriggerPopup
	{
	public:
		int _id = 0;                     // +0x424's window id (+0x460 in the object)

		void closeWindow() { onClose(); }
		virtual void refreshValues() {}

		// FUN_14017fd00: out of the UI's list, position and size kept
		void onClose() override
		{
			_ui->_windows.erase(_id);
			s_saved[_id] = {_pos, _w, _h, _scale, true};
			removeFromParentAndCleanup(true);
		}

	protected:
		virtual void setupContent() = 0;   // vtable +0x4b0
		virtual void relayout() {}         // vtable +0x4b8
		int _resizeMode = 1;               // +0x44c: 1 free, 2 keeps the aspect
		float _minW = 100.f, _minH = 60.f, _maxW = 100000.f, _maxH = 100000.f;   // +0x458..
		float _minScale = 0.5f, _maxScale = 2.f;
		bool _centered = false;            // +0x42a

		// init 0x17dde0
		bool initWindow(EditorUI* ui, float w, float h, int id)
		{
			if (!initPopup(w, h, 5)) return false;
			_noElasticity = true;
			_ui = ui;
			_id = id;
			_w = w;
			_scale = 1.f;
			setOpacity(0);
			const Vec2 win = Director::getInstance()->getVisibleSize();
			const float bar = ui->toolbarHeight();
			h = std::min(h, ((win.y - 50.f) - bar) - 10.f) + 11.f;
			_h = h;
			_height = h;
			_maxH = std::min(_maxH, (win.y - bar) - 10.f);
			_aspect = h > 0.f ? _w / h : 1.f;
			_pos = Vec2((sR() - 10.f) - _w * 0.5f, (sT() - 50.f) - h * 0.5f);
			if (_centered) _pos = win * 0.5f;
			_frame = dynamic_cast<ui::Scale9Sprite*>(_mainLayer->getChildByTag(1));
			_frame->setContentSize({_w, _h});
			_frame->setColor(Color32(150, 150, 150, 255));
			_frame->setOpacity(200);
			_delete = Sprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
			_delete->setScale(0.35f);
			_mainLayer->addChild(_delete, 10);
			_clip = ClippingRectangleNode::create(ax::Rect(0.f, 0.f, _w, _h - 4.f));
			_mainLayer->addChild(_clip);
			_content = Node::create();
			_clip->addChild(_content);
			_listMenu = GDMenu::create();
			_listMenu->setPosition(Vec2(0.f, 0.f));
			_content->addChild(_listMenu);
			if (auto it = s_saved.find(id); it != s_saved.end() && it->second.valid)
			{
				const SavedWindow& s = it->second;
				if (_resizeMode == 1)
				{
					if (s.w > 0.f) _w = std::clamp(s.w, _minW, _maxW);
					if (s.h > 0.f) _h = std::clamp(s.h, _minH, _maxH);
				}
				else if (_resizeMode == 2 && s.scale > 0.f)
					_scale = std::clamp(s.scale, _minScale, _maxScale);
				_pos = clampPos(s.pos);
			}
			applyLayout();
			_mainLayer->setPosition(Vec2(0.f, 0.f));
			_disableTextDelegate = true;
			setupContent();
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			layoutChrome();
			_blockListener->setEnabled(false);
			auto listener = PointerEventListener::create();
			listener->onPointerHitTest = [this](PointerEvent* e, const Camera*, Vec3*) { return inside(GDMenu::pointerToWorld(e), 6.f); };
			listener->onPointerDown = [this](PointerEvent* e) { return began(GDMenu::pointerToWorld(e)); };
			listener->onPointerMove = [this](PointerEvent* e) { moved(GDMenu::pointerToWorld(e)); };
			listener->onPointerUp = [this](PointerEvent* e) { ended(GDMenu::pointerToWorld(e)); };
			_eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
			return true;
		}

		Vec2 mainPos(Vec2 layerPos) const { return layerPos; }

		// FUN_14017e6d0
		void applyLayout()
		{
			_frame->setContentSize({_w, _h});
			_width = _w;
			_height = _h;
			_clip->setClippingRegion(ax::Rect(0.f, 0.f, _w, _h - 4.f));
			layoutChrome();
			if (_resizeMode == 1) relayout();
		}

		// FUN_14017e520: the main layer at pos - centre, scaled; the frame, the list and the delete icon about the screen centre
		void layoutChrome()
		{
			const Vec2 c = Vec2(Director::getInstance()->getVisibleSize()) * 0.5f;
			_mainLayer->setPosition(_pos - c);
			_mainLayer->setScale(_scale);
			_frame->setPosition(c);
			_clip->setPosition(Vec2(c.x - _w * 0.5f, (c.y - _h * 0.5f) + 2.f));
			_delete->setPosition(Vec2((c.x - _w * 0.5f) + 4.f, (_h * 0.5f + c.y) - 4.f));
		}

		// FUN_14017e930
		Vec2 clampPos(Vec2 p) const
		{
			const float sw = _scale * _w, halfH = _scale * _h * 0.5f;
			const float minY = ((sB() + _ui->toolbarHeight() + 10.f) - halfH) + 6.f;
			const float maxY = sT() - halfH;
			const float k = sw * 0.3f, half = sw * 0.5f;
			const float minX = (sL() - half) + k, maxX = (sR() + half) - k;
			p.x = p.x < minX ? minX : (maxX < p.x ? maxX : p.x);
			p.y = p.y < minY ? minY : (maxY < p.y ? maxY : p.y);
			return p;
		}

		bool inside(Vec2 p, float pad) const
		{
			const float w = _scale * _w, h = _scale * _h;
			return ax::Rect((_pos.x - w * 0.5f) - pad, (_pos.y - h * 0.5f) - pad, w + pad * 2.f, h + pad * 2.f).containsPoint(p);
		}

		bool overDelete(Vec2 p) const
		{
			const Size s = _delete->getContentSize();
			const float w = _delete->getScale() * s.width * _scale, h = _delete->getScale() * s.height * _scale;
			const Vec2 c = _mainLayer->convertToWorldSpace(_delete->getPosition());
			return ax::Rect((c.x - w * 0.5f) - 6.f, (c.y - h * 0.5f) - 6.f, w + 12.f, h + 12.f).containsPoint(p);
		}

		// FUN_14017edd0: the delete icon, the resize corners, the top bar, the rest scrolls / drags
		bool began(Vec2 p)
		{
			_scroll = false;
			if (!inside(p, 6.f)) return false;
			if (overDelete(p))
			{
				_deleting = true;
				_delete->setOpacity(0x96);
				return true;
			}
			if (_resizeMode != 0)
			{
				const float hw = _scale * _w * 0.5f, hh = _scale * _h * 0.5f;
				auto corner = [&](float x) { return ax::Rect(x - 6.f, (_pos.y - hh) - 6.f, 12.f, 12.f).containsPoint(p); };
				int side = corner(_pos.x - hw) ? 1 : corner(_pos.x + hw) ? 2 : 0;
				if (side)
				{
					_resize = side;
					const float sign = side == 1 ? -1.f : 1.f;
					const float dx = sign * _scale * _w * 0.5f, dy = _scale * _h * 0.5f;
					_anchor = Vec2(_pos.x - dx, dy + _pos.y);
					_grabOffset = p - Vec2(dx + _pos.x, _pos.y - dy);
					return true;
				}
			}
			const float w = _scale * _w;
			if (ax::Rect((_pos.x - w * 0.5f) - 6.f, (_scale * _h * 0.5f + _pos.y) - 6.f, w + 12.f, 12.f).containsPoint(p))
			{
				_dragging = true;
				_grabOffset = p - _pos;
				return true;
			}
			_scrollStart = p.y;
			_scrollFrom = _scrollY;
			_scroll = contentHeight() > _h - 4.f;
			if (!_scroll)
			{
				_dragging = true;
				_grabOffset = p - _pos;
			}
			return true;
		}

		void moved(Vec2 p)
		{
			if (_deleting)
				_delete->setOpacity(overDelete(p) ? 0x96 : 0xff);
			else if (_resize)
			{
				const Vec2 now = p - _grabOffset;
				const float sign = _resize == 1 ? -1.f : 1.f;
				float dw = (now.x - _anchor.x) * sign;
				float dh = _anchor.y - now.y;
				if (_resizeMode == 2)
				{
					const float k = std::clamp(std::max(dw / _w, dh / _h), _minScale, _maxScale);
					_scale = k;
					_pos = Vec2(_w * k * sign * 0.5f + _anchor.x, _anchor.y - _h * k * 0.5f);
				}
				else
				{
					dw = std::clamp(dw, _minW, _maxW);
					dh = std::clamp(dh, _minH, _maxH);
					_w = dw;
					_h = dh;
					_pos = Vec2(sign * dw * 0.5f + _anchor.x, _anchor.y - dh * 0.5f);
				}
				applyLayout();
			}
			else if (_dragging)
			{
				_pos = clampPos(p - _grabOffset);
				layoutChrome();
			}
			else if (_scroll)
				setScroll(_scrollFrom + (p.y - _scrollStart) / _scale);
		}

		void ended(Vec2 p)
		{
			if (_deleting)
			{
				_deleting = false;
				_delete->setOpacity(0xff);
				if (overDelete(p)) onClose();
				return;
			}
			if (_resize)
			{
				_resize = 0;
				_pos = clampPos(_pos);
				layoutChrome();
				return;
			}
			_dragging = false;
			_scroll = false;
		}

		virtual float contentHeight() const { return _contentH; }
		void setContentHeight(float h)
		{
			_contentH = h;
			setScroll(_scrollY);
		}
		void setScroll(float y)
		{
			_scrollY = std::clamp(y, 0.f, std::max(0.f, _contentH - (_h - 4.f)));
			_content->setPosition(Vec2(0.f, (_h - 4.f) + _scrollY));
		}

		EditorUI* _ui = nullptr;            // +0x3e8
		ui::Scale9Sprite* _frame = nullptr; // +0x3f0
		Sprite* _delete = nullptr;          // +0x3f8
		ClippingRectangleNode* _clip = nullptr;   // +0x400 (the scrolling layer)
		Node* _content = nullptr;
		GDMenu* _listMenu = nullptr;        // +0x408
		float _w = 0.f, _h = 0.f;           // +0x410 / +0x414
		float _scale = 1.f;                 // +0x418
		Vec2 _pos;                          // +0x41c
		float _aspect = 1.f;                // +0x454
		float _contentH = 0.f;
		float _scrollY = 0.f, _scrollStart = 0.f, _scrollFrom = 0.f;
		bool _dragging = false, _deleting = false, _scroll = false;
		int _resize = 0;                    // +0x438
		Vec2 _anchor, _grabOffset;          // +0x43c, +0x444
	};

	// EditorCommandsPopup 0x17d5f0
	class CommandsWindow : public EditorWindow
	{
	public:
		static CommandsWindow* create(EditorUI* ui)
		{
			auto* r = new CommandsWindow();
			r->autorelease();
			r->_minW = 100.f;
			r->_minH = 60.f;
			r->_maxW = 160.f;
			r->_maxH = 405.f;
			r->initWindow(ui, 160.f, 270.f, 1);
			return r;
		}

	protected:
		void setupContent() override
		{
			static const struct { const char* text; int tag; } kItems[19] = {
				{"Regroup", 1}, {"Build Helper", 2}, {"Create Loop", 3}, {"Create Gradient", 0x13}, {"Align X", 4}, {"Align Y", 5},
				{"Distribute X", 6}, {"Distribute Y", 7}, {"Select All", 8}, {"Select All Left", 9}, {"Select All Right", 10},
				{"New Group X", 0xb}, {"New Group Y", 0xc}, {"Copy + Color", 0xd}, {"Paste + Color", 0xe}, {"Create Extras", 0xf},
				{"Unlock Layers", 0x10}, {"Reset Unused", 0x11}, {"Uncheck Portals", 0x12}};
			for (auto& i : kItems)
			{
				auto sprite = ButtonSprite::create(i.text, 0x104, 0, 0.8f, true, tex("bigFont.fnt"), tex("GJ_button_04.png"), 32.f);
				sprite->setScale(0.5f);
				const int tag = i.tag;
				auto item = MenuItemSpriteExtra::create(sprite, [this, tag](Node*) { _ui->runEditorCommand(tag); });
				fitItemToScaledSprite(item);
				item->setTag(tag);
				_listMenu->addChild(item);
				_items.push_back(item);
			}
			relayout();
		}

		// FUN_14017d8b0: the buttons scale with the width, not under 0.6
		void relayout() override
		{
			if (_items.empty()) return;
			const float s = std::max(0.6f, _w / 160.f);
			const float h = s * 16.f, pad = s * 8.f;
			for (int i = 0; i < (int)_items.size(); i++)
			{
				_items[i]->Node::setScale(s);
				_items[i]->setPosition(Vec2(_w * 0.5f, (-pad - h * 0.5f) - (s * 5.f + h) * (float)i));
			}
			const int n = (int)_items.size();
			setContentHeight((float)n * h + pad + pad + (float)(n - 1) * s * 5.f);
		}

	private:
		std::vector<MenuItemSpriteExtra*> _items;
	};

	// GridSettingsLayer 0x2c8d40
	class GridWindow : public EditorWindow
	{
	public:
		static GridWindow* create(EditorUI* ui)
		{
			auto* r = new GridWindow();
			r->autorelease();
			r->_resizeMode = 2;
			r->_minScale = 0.6f;
			r->_maxScale = 1.f;
			r->_centered = true;
			r->initWindow(ui, 300.f, 101.f, 4);
			return r;
		}

		float getValue(int tag) override
		{
			if (tag == -2) return _ui->customGrid() > 0.f ? _ui->customGrid() : 30.f;
			if (tag == -1) return _ui->customGridOn() ? 1.f : 0.f;
			return EditorWindow::getValue(tag);
		}
		void onValueChanged(int tag, float value) override
		{
			if (tag == -2) _ui->setCustomGrid(std::clamp(value, 5.f, 120.f));
			else if (tag == -1) _ui->setCustomGridEnabled(value != 0.f);
		}
		// EditorUI 0x1c2a42: SetupTriggerPopup::updateValueControls(-2, +0x2bc), the toggle (vtable +0x480)(-1, +0x2c0)
		void refreshValues() override
		{
			updateValueControls(-2, _ui->customGrid());
			updateToggleItem(-1, _ui->customGridOn());
		}

	protected:
		void setupContent() override
		{
			const Vec2 c = Vec2(Director::getInstance()->getVisibleSize()) * 0.5f;
			addTitle("Grid Size");
			auto info = InfoAlertButton::create("Grid Size",
				"<cg>Enable</c> to override the editor grid with a custom size.\n<cl>Shift+G</c> toggles it. <cl>Ctrl+G</c> cycles the preset sizes (7.5, 15, 30, 60, 120).", 0.6f);
			_buttonMenu->addChild(info);
			info->setPosition(_buttonMenu->convertToNodeSpace(Vec2((_w * 0.5f + c.x) - 13.f, (_h * 0.5f + c.y) - 13.f)));
			auto bar = ui::Scale9Sprite::create(tex("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			bar->setContentSize({_w - 30.f, 64.f});
			const float y = (c.y - 15.f) + 5.f;
			bar->setPosition(Vec2(c.x, y));
			bar->setColor(Color32(0, 0, 0, 255));
			bar->setOpacity(0x32);
			_mainLayer->addChild(bar, -1);
			createToggleValueControl(-1, "Enabled", Vec2(c.x - 100.f, c.y - 15.f), true);
			ValueControl v;
			v.tag = -2;
			v.label = "Size:";
			v.position = Vec2(c.x + 15.f, y);
			v.scale = 0.6f;
			v.noSlider = false;
			v.arrows = true;
			v.labelAbove = true;
			v.labelScale = 0.55f;
			v.type = 1;
			v.decimals = 1;
			v.maxChars = 5;
			v.minValue = 5.f;
			v.maxValue = 120.f;
			createValueControl(v);
			_limitAlways[-2] = true;
			setValueSnap(-2, 0.00434783f);   // the thumb's +0x1a0 = 0x3b8e7835
			const Vec2 at = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(inputPosition(-2)));
			auto button = [&](const char* frame, float scale, float dx, std::function<void(Node*)> cb, bool wide) {
				auto s = Sprite::createWithSpriteFrameName(frame);
				s->setScale(scale);
				auto b = MenuItemSpriteExtra::create(s, std::move(cb));
				fitItemToScaledSprite(b);
				_buttonMenu->addChild(b);
				b->setPosition(at + Vec2(dx, 0.f));
				if (wide) b->setSizeMult(2.f);
			};
			auto refresh = [this] {
				updateValueControls(-2, _ui->customGrid());
				updateToggleItem(-1, _ui->customGridOn());
			};
			button("edit_leftBtn2_001.png", 0.72f, -64.80001f, [this, refresh](Node*) { _ui->cycleCustomGrid(false); refresh(); }, true);
			button("edit_rightBtn2_001.png", 0.72f, 64.80001f, [this, refresh](Node*) { _ui->cycleCustomGrid(true); refresh(); }, true);
			button("GJ_trashBtn_001.png", 0.5f, 96.80001f, [this](Node*) { _ui->setCustomGrid(30.f); updateValueControls(-2, 30.f); }, false);
		}
	};

	// MoveStepPopup 0x2c9680
	class MoveStepWindow : public EditorWindow
	{
	public:
		static MoveStepWindow* create(EditorUI* ui)
		{
			auto* r = new MoveStepWindow();
			r->autorelease();
			r->_resizeMode = 2;
			r->_minScale = 0.6f;
			r->_maxScale = 1.f;
			r->_centered = true;
			r->initWindow(ui, 150.f, 34.f, 5);
			return r;
		}
		float getValue(int tag) override { return tag == -1 ? _ui->customMoveStep() : EditorWindow::getValue(tag); }
		void onValueChanged(int tag, float value) override
		{
			if (tag == -1) _ui->setCustomMoveStep(std::clamp(value, 0.01f, 300.f));
		}

	protected:
		void setupContent() override
		{
			const Vec2 c = Vec2(Director::getInstance()->getVisibleSize()) * 0.5f;
			ValueControl v;
			v.tag = -1;
			v.position = Vec2(c.x - 16.f, c.y);
			v.scale = 0.6f;
			v.noSlider = true;
			v.arrows = true;
			v.type = 1;
			v.decimals = 2;
			v.maxChars = 3;
			v.minValue = 0.01f;
			v.maxValue = 300.f;
			v.placeholder = "10";
			createValueControl(v);
			_limitAlways[-1] = true;
			const Vec2 at = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(inputPosition(-1)));
			auto s = Sprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
			s->setScale(0.5f);
			auto b = MenuItemSpriteExtra::create(s, [this](Node*) {
				_ui->setCustomMoveStep(10.f);
				updateValueControls(-1, 10.f);
			});
			fitItemToScaledSprite(b);
			_buttonMenu->addChild(b);
			b->setPosition(at + Vec2(66.f, 0.f));
		}
	};
}

ax::Node* createEditorWindow(EditorUI* ui, int id)
{
	EditorWindow* w = nullptr;
	switch (id)
	{
	case 1: w = CommandsWindow::create(ui); break;
	case 4: w = GridWindow::create(ui); break;
	case 5: w = MoveStepWindow::create(ui); break;
	default: return nullptr;
	}
	w->show();
	return w;
}

void refreshEditorWindow(ax::Node* window)
{
	if (auto* w = dynamic_cast<EditorWindow*>(window)) w->refreshValues();
}

void closeEditorWindow(ax::Node* window)
{
	if (auto* w = dynamic_cast<EditorWindow*>(window)) w->closeWindow();
}
