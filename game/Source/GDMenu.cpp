#include "GDMenu.h"
#include "editor/EditorUI.h"
#include "MenuItemSpriteExtra.h"

#include "axmol/2d/MenuItem.h"
#include "axmol/base/Director.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/platform/RenderViewCore.h"
#include "axmol/scene/Camera.h"
#include "widgets/ScrollLayer.h"

USING_NS_AX;

GDMenu* GDMenu::create()
{
	auto ret = new (std::nothrow) GDMenu();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

GDMenu* GDMenu::createWithItems(std::initializer_list<MenuItem*> items)
{
	auto ret = create();
	if (!ret) return nullptr;
	int z = 0;
	for (auto item : items)
		ret->addChild(item, z++);
	return ret;
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "PlayLayer.h"
#include "GameManager.h"
#include "UILayer.h"
#include "PopupLayer.h"
#include "DropDownLayer.h"
#include "GDTextInput.h"
#include "axmol/2d/ClippingRectangleNode.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/Scheduler.h"

EM_JS(void, od_set_cursor_js, (int kind), {
	var c = Module.canvas || document.getElementById('canvas');
	if (!c) return;
	if (Module.odHideCursor) { c.style.cursor = 'none'; return; }   // gameplay hides it (PlayLayer::setGameplayCursor)
	c.style.cursor = kind == 1 ? 'pointer' : (kind == 2 ? 'text' : 'default');
});

namespace
{
	enum WebCursor { kCursorArrow, kCursorPointer, kCursorText };
	int s_webCursor = -1;
	bool s_haveMouse = false;
	Vec2 s_mouseWorld;

	void setWebCursor(int kind)
	{
		if (kind == s_webCursor)
			return;
		s_webCursor = kind;
		od_set_cursor_js(kind);
	}

	// draw order (children below z 0, the node, the rest): the last match wins, and a popup / drop-down drawn later
	// covers everything under it
	void walk(Node* n, const Vec2& world, int& kind)
	{
		if (!n->isVisible())
			return;
		if (dynamic_cast<PopupLayer*>(n) || dynamic_cast<DropDownLayer*>(n))
			kind = kCursorArrow;
		if (auto clip = dynamic_cast<ClippingRectangleNode*>(n))
			if (clip->isClippingEnabled() && !clip->getClippingRegion().containsPoint(clip->convertToNodeSpace(world)))
				return;
		if (auto item = dynamic_cast<MenuItem*>(n))
		{
			auto menu = dynamic_cast<Menu*>(item->getParent());
			if (item->isEnabled() && (!menu || menu->isEnabled()) && item->getDisplayedOpacity() > 0)
			{
				// exactly the area a click takes (GDMenu::hitTestItem: the item's own rect, grown by its size multiplier)
				Rect r(0.f, 0.f, item->getContentSize().width, item->getContentSize().height);
				const float m = GDMenu::sizeMultOf(item);
				if (m > 1.f)
				{
					r.origin.x -= r.size.width * (m - 1.f) * 0.5f;
					r.origin.y -= r.size.height * (m - 1.f) * 0.5f;
					r.size.width *= m;
					r.size.height *= m;
				}
				if (r.containsPoint(item->convertToNodeSpace(world)))
					kind = kCursorPointer;
			}
		}
		else if (auto input = dynamic_cast<GDTextInput*>(n))
		{
			if (input->hitTest(world))
				kind = kCursorText;
		}
		// a level: only its HUD (the pause button, the pause menu) - never the thousands of level objects
		if (auto pl = dynamic_cast<PlayLayer*>(n))
		{
			if (pl->m_pHudLayer)
				walk(pl->m_pHudLayer, world, kind);
			// the editor: its EditorUI (a child of the layer) instead of the hidden HUD
			if (pl->isEditor())
				for (auto child : pl->getChildren())
					if (dynamic_cast<EditorUI*>(child))
						walk(child, world, kind);
			return;
		}
		if (dynamic_cast<BaseGameLayer*>(n))
			return;
		for (auto child : n->getChildren())
			walk(child, world, kind);
	}

	void updateWebCursor()
	{
		auto scene = Director::getInstance()->getRunningScene();
		if (!scene || !s_haveMouse)
			return;
		int kind = kCursorArrow;
		// OpenDash option 9004 "Clicky Cursor" (Settings > Other): off = always the arrow, as in GD
		if (GameManager::getInstance()->getGameVariable("9004"))
			walk(scene, s_mouseWorld, kind);
		setWebCursor(kind);
	}
}
#endif

void GDMenu::installWebCursor()
{
#ifdef __EMSCRIPTEN__
	auto dir = Director::getInstance();
	auto hover = PointerEventListener::create();
	hover->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	hover->onPointerDown = [](PointerEvent* e) {
		s_mouseWorld = pointerToWorld(e);
		s_haveMouse = true;
		return false;   // only watching
	};
	hover->onPointerMove = [](PointerEvent* e) {
		s_mouseWorld = pointerToWorld(e);
		s_haveMouse = true;
		updateWebCursor();
	};
	dir->getEventDispatcher()->addEventListenerWithFixedPriority(hover, -100000);
	// scenes, popups and enabled states change under a still mouse too
	static int s_key = 0;
	dir->getScheduler()->schedule([](float) { updateWebCursor(); }, &s_key, 0.1f, false, "od_web_cursor");
#endif
}

Vec2 GDMenu::pointerToWorld(PointerEvent* event)
{
	auto dir = Director::getInstance();
	auto rv = dir->getRenderView();
	const Vec2 sp = event->getScreenLocation();   // window pixels, y down
	const Vec2& scale = rv->getScale();
	const Rect& vp = rv->getViewportRect();
	const Vec2& design = rv->getDesignResolutionSize();
	Vec2 ui((sp.x - vp.origin.x) / scale.x, design.y - (sp.y - vp.origin.y) / scale.y);
	// the default 2D camera rests at the screen centre; whatever it has moved by, so has the world
	if (auto cam = Camera::getDefaultCamera())
	{
		const Vec2 win = dir->getVisibleSize();
		ui += Vec2(cam->getPositionX(), cam->getPositionY()) - win * 0.5f;
	}
	return ui;
}

float GDMenu::sizeMultOf(MenuItem* item)
{
	if (auto extra = dynamic_cast<MenuItemSpriteExtra*>(item))
		return extra->_sizeMult;
	return 0.f;
}

MenuItem* GDMenu::hitTestItem(PointerEvent* event, const Camera* /*camera*/, Vec3* outHitPoint)
{
	const Vec2 world = pointerToWorld(event);
	for (int pass = 0; pass < 2; pass++)
	{
		for (const auto& node : _children)
		{
			auto item = dynamic_cast<MenuItem*>(node);
			if (!item || !item->isVisible() || !item->isEnabled())
				continue;
			// CCMenuItem::rect with its origin zeroed: the item's own bounds in its node space
			const Vec2 local = item->convertToNodeSpace(world);
			Rect r(0.f, 0.f, item->getContentSize().width, item->getContentSize().height);
			if (pass == 1)
			{
				const float m = sizeMultOf(item);
				if (m > 1.f)   // 2.2081 CCMenu::itemForTouch (libcocos2d 0x59779)
				{
					const float grow = m - 1.f;
					r.origin.x -= r.size.width * grow * 0.5f;
					r.size.width *= m;
					r.origin.y -= r.size.height * grow * 0.5f;
					r.size.height *= m;
				}
			}
			if (r.containsPoint(local))
			{
				if (outHitPoint) *outHitPoint = Vec3(world.x, world.y, 0.f);
				return item;
			}
		}
	}
	return nullptr;
}

static widgets::ScrollLayer* enclosingScrollLayer(Node* n)
{
	for (Node* p = n->getParent(); p; p = p->getParent())
		if (auto s = dynamic_cast<widgets::ScrollLayer*>(p))
			return s;
	return nullptr;
}

bool GDMenu::onPointerDown(PointerEvent* event)
{
	const bool claimed = Menu::onPointerDown(event);
	if (claimed)
		if (auto list = enclosingScrollLayer(this))
			list->touchBegan(event);
	return claimed;
}

void GDMenu::onPointerMove(PointerEvent* event)
{
	Menu::onPointerMove(event);
	if (auto list = enclosingScrollLayer(this))
		list->touchMoved(event);
}

void GDMenu::onPointerUp(PointerEvent* event)
{
	RefPtr<GDMenu> guard(this);
	auto list = enclosingScrollLayer(this);
	RefPtr<Node> listGuard(list);
	Menu::onPointerUp(event);
	if (list)
		list->touchEnded(event);
}

void GDMenu::onPointerCancel(PointerEvent* event)
{
	Menu::onPointerCancel(event);
	if (auto list = enclosingScrollLayer(this))
		list->touchCancelled(event);
}
