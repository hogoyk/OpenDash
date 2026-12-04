// GD 2.2091's Edit Group -> Extra (SetupObjectOptionsPopup, FUN_1405948e0 / init 0x594a20) and Extra2 (SetupObjectOptions2Popup, 0x597810)
#include <algorithm>
#include <vector>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "ObjectEditPopups.h"
#include "SetupTriggerPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"

using namespace ax;

namespace
{
	// SetupObjectOptionsPopup: FLAlertLayer in GD, the square / menu of initPopup (GJ_square02, 390 x 310) are the same
	class SetupObjectOptionsPopup : public SetupTriggerPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			_obj = obj;
			if (!obj) _objs = objs;
			if (!initPopup(390.f, 310.f, 2, 0.f)) return false;
			_ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			determineStartValues();
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			auto* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Object Options");
			addChild(title);
			title->setScale(0.5f);
			title->setPosition(Vec2(cx, (cy + 155.f) - 15.f));
			auto* okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
			okSprite->setScale(0.8f);
			auto* ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			fitItemToScaledSprite(ok);
			_buttonMenu->addChild(ok);
			auto* help = InfoAlertButton::create("Help",
				"<cg>NoTouch</c> disables player collision for solid objects.\n<cy>No Effects</c> disables effects for portals.\n<cl>Passable</c> lets you jump through solid blocks.\n<cp>Hide</c> makes the opacity 0.\n<cr>Dont BoostY and BoostX</c> let you disable player being bounced from interaction with moving objects on each axis.\n<co>IceBlock, GripSlope, NonStickX, NonStickY, ExtraSticky, and ScaleStick</c> are meant for Platformer game type.",
				1.f);
			help->Node::setScale(0.8f);
			_buttonMenu->addChild(help);
			help->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx - 195.f) + 16.f, (cy + 155.f) - 14.f)));

			Vec2 col((cx - 60.f) - 90.f, cy + 112.f);
			auto toggle = [&](const char* text, float dy, bool on, std::function<void()> cb) {
				createToggleButton(text, [cb](MenuItemToggler*) { cb(); }, on, _buttonMenu, col + Vec2(0.f, dy), this, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false);
			};
			// the plain flags: the state byte and the object byte onX flips
			auto flag = [&](const char* text, float dy, bool& state, int off) {
				bool* s = &state;
				toggle(text, dy, state, [this, s, off] {
					*s = !*s;
					for (EdObj* e : list())
					{
						e->gd->f<bool>(off) = *s;
						if (_ed) _ed->refreshObjectNodes(e);
					}
				});
			};
			flag("Dont\nFade", -0.f, _dontFade, 0x41b);
			flag("Dont\nEnter", -30.f, _dontEnter, 0x41a);
			flag("No\nEffects", -60.f, _noEffects, 0x41c);
			flag("Group\nParent", -90.f, _groupParent, 0x486);
			flag("Area\nParent", -120.f, _areaParent, 0x487);
			flag("Dont\nBoostY", -150.f, _dontBoost, 0x51d);
			flag("Dont\nBoostX", -180.f, _dontBoostX, 0x51e);
			if (_hasTrigger) toggle("Single\nPTouch", -210.f, _singlePTouch, [this] { triggerFlag(_singlePTouch, 0x6dc); });
			col.x += 120.f;
			flag("High\nDetail", -0.f, _highDetail, 0x4f3);
			toggle("NoTouch", -30.f, _noTouch, [this] { onDisableObject(); });
			flag("Passable", -60.f, _passable, 0x515);
			flag("Hide", -90.f, _hide, 0x516);
			flag("NonStickX", -120.f, _nonStickX, 0x517);
			flag("ExtraSticky", -150.f, _extraSticky, 0x51c);
			toggle("Extended\nCollision", -180.f, _extended, [this] { onExtendedCollision(); });
			if (_hasTrigger) toggle("Center\nEffect", -210.f, _centerEffect, [this] { triggerFlag(_centerEffect, 0x5d2); });
			col.x += 120.f;
			flag("IceBlock", -0.f, _iceBlock, 0x519);
			flag("GripSlope", -30.f, _gripSlope, 0x51a);
			flag("NoGlow", -60.f, _noGlow, 0x404);
			flag("NoParticle", -90.f, _noParticle, 0x41d);
			flag("NonStickY", -120.f, _nonStickY, 0x518);
			flag("ScaleStick", -150.f, _scaleStick, 0x51b);
			flag("No Audio\nScale", -180.f, _noAudioScale, 0x3d1);
			if (_obj && _obj->gd->f<int>(0x4e8) == 1 && gdobj::isOrderObject(_obj->id()))
				toggle("Reverse", -210.f, _reverse, [this] { onReverse(); });
			return true;
		}

		// 0x5976e0
		void onClose() override
		{
			if (_ed)
			{
				if (_reverseChanged && _obj)
				{
					gdobj::GDObj& o = *_obj->gd;
					auto& list = _ed->_gridEffects;
					auto it = std::find(list.begin(), list.end(), _obj);
					if (!o.f<bool>(0x704))
					{
						if (it != list.end())
						{
							list.erase(it);
							_ed->_sortEffects = true;
						}
					}
					else if (it == list.end())
					{
						list.push_back(_obj);
						_ed->_sortEffects = true;
						gdobj::updateSpeedModType(o);
					}
					_ed->_sortTriggersDirty = true;
				}
				_ed->_ldmDirty = true;
			}
			close();
		}

	private:
		std::vector<EdObj*> list() const { return _obj ? std::vector<EdObj*>{_obj} : _objs; }

		// 0x5964b0
		void determineStartValues()
		{
			const auto all = list();
			if (all.empty()) return;
			for (bool* b : {&_iceBlock, &_dontFade, &_dontEnter, &_noEffects, &_noParticle, &_noTouch, &_passable, &_hide, &_nonStickX, &_nonStickY,
				 &_extraSticky, &_dontBoost, &_dontBoostX, &_noAudioScale, &_scaleStick, &_highDetail, &_groupParent, &_areaParent, &_gripSlope,
				 &_noGlow, &_reverse, &_extended, &_singlePTouch, &_centerEffect})
				*b = true;
			_hasTrigger = false;
			for (EdObj* e : all)
			{
				const gdobj::GDObj& o = *e->gd;
				if (!o.f<bool>(0x519)) _iceBlock = false;
				if (!o.f<bool>(0x41b)) _dontFade = false;
				if (!o.f<bool>(0x41a)) _dontEnter = false;
				if (!o.f<bool>(0x486)) _groupParent = false;
				if (!o.f<bool>(0x487)) _areaParent = false;
				if (!o.f<bool>(0x4f3)) _highDetail = false;
				if (!o.f<bool>(0x41c)) _noEffects = false;
				if (!o.f<bool>(0x41d)) _noParticle = false;
				if (!o.f<bool>(0x4c6)) _noTouch = false;
				if (!o.f<bool>(0x515)) _passable = false;
				if (!o.f<bool>(0x516)) _hide = false;
				if (!o.f<bool>(0x280)) _extended = false;
				if (!o.f<bool>(0x3d1)) _noAudioScale = false;
				if (!o.f<bool>(0x517)) _nonStickX = false;
				if (!o.f<bool>(0x518)) _nonStickY = false;
				if (!o.f<bool>(0x51c)) _extraSticky = false;
				if (!o.f<bool>(0x51d)) _dontBoost = false;
				if (!o.f<bool>(0x51e)) _dontBoostX = false;
				if (!o.f<bool>(0x51b)) _scaleStick = false;
				if (!o.f<bool>(0x51a)) _gripSlope = false;
				if (!o.f<bool>(0x404)) _noGlow = false;
				if (o.f<int>(0x4e8) == 1)
				{
					_hasTrigger = true;
					if (!o.f<bool>(0x704)) _reverse = false;
					if (!o.f<bool>(0x6dc)) _singlePTouch = false;
					if (!o.f<bool>(0x5d2)) _centerEffect = false;
				}
			}
		}
		// 0x597510, 0x5975c0
		void triggerFlag(bool& state, int off)
		{
			state = !state;
			for (EdObj* e : list())
				if (e->gd->f<int>(0x4e8) == 1) e->gd->f<bool>(off) = state;
		}
		// 0x597460
		void onReverse()
		{
			_reverseChanged = true;
			triggerFlag(_reverse, 0x704);
		}
		// 0x596a10: out of the section, the type back (+0x3a4) then saveActiveColors (vtable +0x5b8), filed again
		void onDisableObject()
		{
			_noTouch = !_noTouch;
			for (EdObj* e : list())
			{
				if (_ed) _ed->removeObjectFromSection(e);
				e->gd->f<bool>(0x4c6) = _noTouch;
				e->gd->f<int>(0x3a0) = e->gd->f<int>(0x3a4);
				gdobj::saveActiveColors(*e->gd);
				if (_ed)
				{
					_ed->addToSection(e);
					_ed->refreshObjectNodes(e);
				}
			}
		}
		// 0x597320
		void onExtendedCollision()
		{
			if (!_ed) return;
			_extended = !_extended;
			for (EdObj* e : list())
				if (e->gd->f<bool>(0x280) != _extended)
				{
					_ed->removeObjectFromSection(e);
					e->gd->f<bool>(0x280) = _extended;
					_ed->addToSection(e);
				}
		}

		LevelEditorLayer* _ed = nullptr;
		EdObj* _obj = nullptr;              // +0x298
		std::vector<EdObj*> _objs;          // +0x2a0
		bool _iceBlock = false;             // +0x2a8
		bool _dontFade = false;             // +0x2a9
		bool _dontEnter = false;            // +0x2aa
		bool _noEffects = false;            // +0x2ab
		bool _noParticle = false;           // +0x2ac
		bool _noTouch = false;              // +0x2ad
		bool _passable = false;             // +0x2ae
		bool _hide = false;                 // +0x2af
		bool _nonStickX = false;            // +0x2b0
		bool _nonStickY = false;            // +0x2b1
		bool _extraSticky = false;          // +0x2b2
		bool _dontBoost = false;            // +0x2b3
		bool _dontBoostX = false;           // +0x2b4
		bool _noAudioScale = false;         // +0x2b5
		bool _scaleStick = false;           // +0x2b6
		bool _highDetail = false;           // +0x2b7
		bool _groupParent = false;          // +0x2b8
		bool _areaParent = false;           // +0x2b9
		bool _gripSlope = false;            // +0x2ba
		bool _noGlow = false;               // +0x2bb
		bool _reverse = false;              // +0x2bc
		bool _extended = false;             // +0x2bd
		bool _reverseChanged = false;       // +0x2bf
		bool _hasTrigger = false;           // +0x2c0
		bool _singlePTouch = false;         // +0x2c1
		bool _centerEffect = false;         // +0x2c2
	};

	// 0x597810
	class SetupObjectOptions2Popup : public SetupTriggerPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 320.f, 200.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Config 2");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Enter Channel</c> is used to set a specific enter effect.\n<cy>Material</c> is used to link with specific events.\n<cl>ControlID</c> allows you to reference specific objects when using remapping.", 1.f);
			const Size w = Director::getInstance()->getVisibleSize();
			const Vec2 c(w.width * 0.5f, w.height * 0.5f + 30.f);
			createIDNameInput(8, 0x157, "Enter Channel:", c + Vec2(-80.f, 0.f), 0.7f, 6);
			ValueControl v;
			v.tag = 0x1be;
			v.label = "Material:";
			v.position = c + Vec2(80.f, 0.f);
			v.scale = 0.7f;
			v.noSlider = true;
			v.type = 3;
			v.maxChars = 6;
			v.arrows = true;
			createValueControl(v);
			if (_allTriggers) createIDNameInput(6, 0x216, "ControlID:", c + Vec2(80.f, -55.f), 0.7f, 6);
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}
	};
}

void showObjectOptionsPopup(EdObj* obj, const std::vector<EdObj*>& objs)
{
	auto* p = new SetupObjectOptionsPopup();
	if (!p->init(obj, objs))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}

void showObjectOptions2Popup(EdObj* obj, const std::vector<EdObj*>& objs)
{
	auto* p = new SetupObjectOptions2Popup();
	if (!p->init(obj, objs))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}
