// GD 2.2091's SetupSmartBlockLayer (create 0x5ec1e0, init 0x5ec330): Edit Special on smart blocks (2895-2897).
// GameLevelManager's smart template (+m_smartTemplate) is not ported: it stays null, which is GD's state before a template
// is picked in the browser, so the template-backed toggles only flip this layer's own flags.
#include "ObjectEditPopups.h"

#include <string>
#include <vector>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GameManager.h"
#include "GameObject.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
	std::string tex(const char* name) { return GameToolbox::getTextureString(name); }

	// SmartGameObject::updateSmartFrame 0x6414b0: the b frame while Reference Only (+0x550)
	void updateSmartFrame(EditorObjectEntry* e)
	{
		const char* frame = nullptr;
		const bool ref = e->gd->f<uint8_t>(0x550) != 0;
		switch (e->id())
		{
		case 2895: frame = ref ? "smartBlock01b_001.png" : "smartBlock01_001.png"; break;
		case 2896: frame = ref ? "smartBlock02b_001.png" : "smartBlock02_001.png"; break;
		case 2897: frame = ref ? "smartBlock03b_001.png" : "smartBlock03_001.png"; break;
		default: return;
		}
		GameObject* node = e->main();
		if (!node) return;
		if (SpriteFrame* f = SpriteFrameCache::getInstance()->getSpriteFrameByName(frame)) node->setSpriteFrame(f);
	}

	class SetupSmartBlockLayer : public PopupLayer
	{
	public:
		bool init(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs)
		{
			if (!PopupLayer::init()) return false;
			setOpacity(150);
			_gameObject = obj;   // +0x2b0
			if (!obj) _gameObjects = objs;   // +0x2b8
			// (+0x2a1 rotation, +0x2a2 flip X, +0x2a3 flip Y, +0x2a6 ignore corners come from the smart template: none, so false)
			GameManager* gm = GameManager::getInstance();
			_useNearby = gm->getGameVariable("0131");    // +0x2a4
			_dontDelete = gm->getGameVariable("0132");   // +0x2a5
			if (_gameObject) _referenceOnly = _gameObject->gd->f<uint8_t>(0x550) != 0;
			else
			{
				_referenceOnly = true;
				for (EditorObjectEntry* e : _gameObjects)
					if (!e->gd->f<uint8_t>(0x550)) _referenceOnly = false;
			}
			_noElasticity = true;   // +0x254
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;

			auto* panel = ui::Scale9Sprite::create(tex("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setContentSize({300.f, 240.f});
			_mainLayer->addChild(panel, -2);
			panel->setPosition(Vec2(cx, cy));

			auto* title = Label::createWithBMFont(tex("goldFont.fnt"), "Create blocks");
			addChild(title);
			title->setScale(0.7f);
			title->setPosition(Vec2(cx, (cy + 120.f) - 18.f));

			auto button = [](const char* text, const char* bg) { return ButtonSprite::create(text, 25, 0, 0.5f, true, tex("goldFont.fnt"), tex(bg), 30.f); };
			auto* back = MenuItemSpriteExtra::create(button("Back", "GJ_button_05.png"), [this](Node*) { onClose(); });
			// onCreate 0x5ede20: EditorUI::createSmartObjectsFromType / createSmartObjectsFromTemplate are not ported
			auto* create = MenuItemSpriteExtra::create(button("Create", "GJ_button_01.png"), [](Node*) {});
			// onCreateTemplate 0x5ee250: addObjectsToSmartTemplate does nothing without a template, then onClose
			auto* templ = MenuItemSpriteExtra::create(button("Template", "GJ_button_02.png"), [this](Node*) { onClose(); });
			// onSelectPremade 0x5ee350: SelectArtLayer type 3 not ported
			auto* special = MenuItemSpriteExtra::create(button("Special", "GJ_button_02.png"), [](Node*) {});
			// onSelectTemplate 0x5ee3d0: LevelBrowserLayer of search type 101 (smart templates) not ported
			auto* browser = MenuItemSpriteExtra::create(button("Browser", "GJ_button_01.png"), [](Node*) {});
			// onPasteTemplate 0x5ed6a0: pasting the built-in template string not ported
			auto* paste = MenuItemSpriteExtra::create(button("Paste\nTemplate", "GJ_button_01.png"), [](Node*) {});
			// onCreateAll 0x5edab0: does nothing without a template
			auto* createAll = MenuItemSpriteExtra::create(button("Create\nAll", "GJ_button_01.png"), [](Node*) {});
			auto* menu = GDMenu::createWithItems({back, create, templ, special, browser, createAll, paste});
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->alignItemsHorizontally();
			menu->setPosition(Vec2(cx, (cy - 120.f) + 24.f));

			auto* help = InfoAlertButton::create("Help", "<cg>Auto-builds</c> structures with given templates.\nUse <cy>Browser</c> to start and select templates.\nClick <cl>Template</c> with a template made to save it.\nCreate structures with these blocks and click <cp>Create</c> to paste the selected template.\n<cr>Reference Only</c> blocks are used as reference positions.\n<co>Allow Rotation, Flip X, and Flip Y</c> allow rotating the design.\n<ca>Dont Delete</c> keeps these blocks when template is pasted.\n<cy>The tool is in beta and will be enhanced in future updates.</c>", 1.f);
			menu->addChild(help);
			help->setPosition(menu->convertToNodeSpace(Vec2((cx - 150.f) + 18.f, (cy + 120.f) - 18.f)));

			const Vec2 col(cx - 60.f, cy + 70.f);
			auto toggle = [&](const char* text, float dy, bool on, std::function<void(MenuItemToggler*)> cb) {
				return createToggleButton(text, std::move(cb), on, menu, col + Vec2(0.f, dy), _mainLayer, 0.6f, 0.35f, 0.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			};
			toggle("Reference Only", -0.f, _referenceOnly, [this](MenuItemToggler*) { onReferenceOnly(); });
			toggle("Allow Rotation", -22.f, _allowRotation, [this](MenuItemToggler*) { _allowRotation = !_allowRotation; });   // onAllowRotation 0x5ed3f0
			toggle("Allow Flip X", -44.f, _allowFlipX, [this](MenuItemToggler*) { _allowFlipX = !_allowFlipX; })->setTag(3);   // onAllowFlipping 0x5ed470
			toggle("Allow Flip Y", -66.f, _allowFlipY, [this](MenuItemToggler*) { _allowFlipY = !_allowFlipY; })->setTag(4);
			toggle("Ignore Corners", -88.f, _ignoreCorners, [this](MenuItemToggler*) { _ignoreCorners = !_ignoreCorners; });   // onIgnoreCorners 0x5ed620
			toggle("Use nearby as reference", -110.f, _useNearby, [this](MenuItemToggler*) {   // onNearbyReference 0x5ed540
				_useNearby = !_useNearby;
				GameManager::getInstance()->setGameVariable("0131", _useNearby);
			});
			toggle("Dont delete", -132.f, _dontDelete, [this](MenuItemToggler*) {   // onDontDelete 0x5ed5b0
				_dontDelete = !_dontDelete;
				GameManager::getInstance()->setGameVariable("0132", _dontDelete);
			});
			return true;
		}
		void onKeyBack() override { onClose(); }   // keyBackClicked 0x5ee400

	private:
		// 0x5ed360
		void onReferenceOnly()
		{
			_referenceOnly = !_referenceOnly;
			if (_gameObject) _gameObject->gd->f<uint8_t>(0x550) = _referenceOnly;
			else
				for (EditorObjectEntry* e : _gameObjects) e->gd->f<uint8_t>(0x550) = _referenceOnly;
		}
		// 0x5edd60
		void onClose()
		{
			if (_gameObject) updateSmartFrame(_gameObject);
			else
				for (EditorObjectEntry* e : _gameObjects) updateSmartFrame(e);
			close();
		}

		EditorObjectEntry* _gameObject = nullptr;          // +0x2b0
		std::vector<EditorObjectEntry*> _gameObjects;      // +0x2b8
		bool _referenceOnly = false;                       // +0x2a0
		bool _allowRotation = false;                       // +0x2a1
		bool _allowFlipX = false;                          // +0x2a2
		bool _allowFlipY = false;                          // +0x2a3
		bool _useNearby = false;                           // +0x2a4
		bool _dontDelete = false;                          // +0x2a5
		bool _ignoreCorners = false;                       // +0x2a6
	};
}

bool showSmartBlockPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs)
{
	auto* p = new SetupSmartBlockLayer();
	if (!p->init(obj, objs))
	{
		delete p;
		return false;
	}
	p->autorelease();
	p->show();
	return true;
}
