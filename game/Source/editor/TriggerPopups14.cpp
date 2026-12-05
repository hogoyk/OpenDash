// GD 2.2091's trigger popups, fourteenth batch: Advanced Follow (SetupAdvFollowPopup) and its SelectPremadeLayer.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <functional>
#include <string>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PlayLayer.h"
#include "PopupLayer.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "GDMenu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// SelectPremadeLayer, init 0x59e0f0: Homing Missile / Homing Ball
	class SelectPremadeLayer : public PopupLayer
	{
	public:
		std::function<void(int)> _picked;   // m_delegate->selectPremadeClosed

		bool init()
		{
			if (!PopupLayer::init()) return false;
			_shade = 150;
			const Vec2 c = centre();
			auto* box = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			box->setContentSize({360.f, 260.f});
			_mainLayer->addChild(box, -1);
			box->setPosition(c);
			auto* title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Select Premade");
			title->setPosition(Vec2(c.x, (c.y + 130.f) - 20.f));
			_mainLayer->addChild(title);
			title->setScale(0.9f);
			_buttonMenu = GDMenu::create();
			_mainLayer->addChild(_buttonMenu, 10);
			const Vec2 origin = _buttonMenu->convertToNodeSpace(Vec2(c.x, (c.y + 22.5f) + 50.f));
			for (int i = 0; i < 2; i++)
			{
				auto* s = ButtonSprite::create(i == 0 ? "Homing\nMissile" : "Homing\nBall", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 30.f);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onSelectPremade(n->getTag()); });
				_buttonMenu->addChild(b);
				b->setTag(i);
				b->setPosition(origin + Vec2((((float)(i % 3) * 110.f) - 110.f) + 55.f, std::floor((float)(i / 3)) * -45.f));
			}
			auto* cancel = ButtonSprite::create("Cancel", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
			auto* cb = MenuItemSpriteExtra::create(cancel, [this](Node*) { close(); });
			_buttonMenu->addChild(cb);
			cb->setPosition(_buttonMenu->convertToNodeSpace(Vec2(c.x, (c.y - 130.f) + 25.f)));
			return true;
		}

	private:
		// 0x59e710
		void onSelectPremade(int tag)
		{
			if (_picked) _picked(tag);
			close();
		}
	};

	// init 0x599500: object 3016
	class SetupAdvFollowPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 310.0f, 1, 0.f)) return false;
			_obj = obj;
			_objs = objs;
			begin();
			addCloseButton("OK");
			createMultiTriggerItemsDefaultHorizontal();
			addTitle("Setup Advanced Follow");
			addHelpButton("Help", "Makes a group of objects <cg>follow</c> an object.\nYou can also follow the player using <cy>P1 and P2</c> or the center of the screen using <cl>C</c>.\nCheck the other pages for more settings.\nYou can also use presets under <cr>Pre</c>.\nThis is an advanced trigger.\nView the editor guide for more details.", 1.0f);
			const Vec2 c = centre();
			Vec2 top(c.x, c.y + 110.f);
			// page 0
			const Vec2 a = top + Vec2(0.f, -30.f);
			createIDNameInput(1, 0x33, "Target GID:", a + Vec2(-124.f, -0.f), 0.7f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "Follow GID:", a + Vec2(0.f, -0.f), 0.7f, 6, 0, 0, false);
			vc(0x16d, "Priority:", a + Vec2(124.f, -0.f), 0.7f, true, 2, 6, true, 0.f, 1.f, 0, 0, 0, 2, false);
			createToggleValueControl(0x132, "X\nOnly", a + Vec2(-164.f, -42.f), false, 0, 0, 1.f);
			createToggleValueControl(0x133, "Y\nOnly", a + Vec2(-84.f, -42.f), false, 0, 0, 1.f);
			createToggleValueControl(0x8a, "P1", a + Vec2(-4.f, -42.f), false, 0, 0, 1.f);
			createToggleValueControl(0xc8, "P2", a + Vec2(76.f, -42.f), false, 0, 0, 1.f);
			createToggleValueControl(0xc9, "C", a + Vec2(156.f, -42.f), false, 0, 0, 1.f);
			vc(0x154, "Rotation\nOffset:", a + Vec2(-84.f, -84.f), 0.6f, false, 2, 6, false, 0.f, 360.f, 0, 0, 1, 2, false);
			createToggleValueControl(0x150, "Ignore\nDisabled", a + Vec2(34.f, -84.f), false, 0, 0, 1.f);
			createToggleValueControl(0x153, "Rotate\nDir", a + Vec2(134.f, -84.f), false, 0, 0, 1.f);
			vc(0x16b, "Rotate\nEasing:", a + Vec2(-84.f, -126.f), 0.6f, false, 3, 6, false, 0.f, 100.f, 0, 0, 1, 2, false);
			vc(0x16c, "Rotate\nDeadZ:", a + Vec2(84.f, -126.f), 0.6f, false, 3, 6, false, 0.f, 100.f, 0, 0, 1, 2, false);
			const int rotMode = (int)getValue(0x23c);
			createCustomToggleValueControl(0, rotMode == 0, false, "Init", a + Vec2(-164.f, -168.f), false, 0, 0);
			createCustomToggleValueControl(1, rotMode == 1, false, "Set", a + Vec2(-84.f, -168.f), false, 0, 0);
			createCustomToggleValueControl(2, rotMode == 2, false, "Add", a + Vec2(-4.f, -168.f), false, 0, 0);
			createToggleValueControl(0x23b, "Exclusive", a + Vec2(76.f, -168.f), false, 0, 0, 1.f);
			// the mode buttons 1-3 (page 1)
			const int mode = (int)getValue(0x16f);
			for (int i = 0; i < 3; i++)
			{
				auto* s = ButtonSprite::create(std::to_string(i + 1), 20, 0, 0.8f, true, GameToolbox::getTextureString("bigFont.fnt"),
											   GameToolbox::getTextureString(i == mode ? "GJ_button_02.png" : "GJ_button_04.png"), 30.f);
				s->setScale(0.6f);
				auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { updateMode(n->getTag()); });   // onMode 0x59cfe0
				b->setTag(i);
				_buttonMenu->addChild(b);
				b->setPosition(_buttonMenu->convertToNodeSpace(Vec2(((c.x + _width * 0.5f) - 80.f) + (float)(i * 30), (_height * 0.5f + c.y) - 18.f)));
				pageItems(1).push_back(b);
			}
			// page 1 (and 2): the rows 23.4 apart from top - (44, 0)
			top.x += -44.f;
			auto row = [&](int tag, const char* label, float x, float y, int type, float mn, float mx, int page) {
				vc(tag, label, top + Vec2(x, y), 0.6f, false, type, 6, false, mn, mx, page, 0, 1, 2, false);
			};
			row(0x124, "Delay:", -72.f, 0.f, 1, 0.f, 2.f, 1);
			row(0x125, "+-", 72.f, 0.f, 1, 0.f, 2.f, 1);
			row(0x12a, "MaxSpeed:", -72.f, -23.400002f, 1, 0.f, 5.f, 1);
			row(0x12b, "+-", 72.f, -23.400002f, 1, 0.f, 5.f, 1);
			row(0x134, "MaxRange:", -72.f, -46.800003f, 2, 0.f, 200.f, 1);
			row(0x135, "+-", 72.f, -46.800003f, 2, 0.f, 200.f, 1);
			createIDNameInput(1, 0x16e, "", top + Vec2(211.f, -46.800003f), 0.6f, 6, 0, 1, true);
			if (mode != 0)
			{
				row(0x12c, "StartSpeed:", -72.f, -70.200005f, 1, 0.f, 5.f, 1);
				row(0x12d, "+-", 72.f, -70.200005f, 1, 0.f, 5.f, 1);
				createIDNameInput(1, 0x230, "", top + Vec2(211.f, -70.200005f), 0.6f, 6, 0, 1, true);
				row(0x233, "StartDir:", -72.f, -93.600006f, 2, -180.f, 180.f, 1);
				row(0x234, "+-", 72.f, -93.600006f, 2, 0.f, 360.f, 1);
				createIDNameInput(1, 0x235, "", top + Vec2(211.f, -93.600006f), 0.6f, 6, 0, 1, true);
				row(0x14e, "Acceleration:", -72.f, -117.00001f, 1, 0.f, 5.f, 1);
				row(0x14f, "+-", 72.f, -117.00001f, 1, 0.f, 5.f, 1);
			}
			if (mode == 2)
			{
				row(0x13c, "SteerForce:", -72.f, -140.40001f, 1, 0.f, 5.f, 1);
				row(0x13d, "+-", 72.f, -140.40001f, 1, 0.f, 5.f, 1);
				row(0x13e, "SteerForceLow:", -72.f, -0.f, 1, 0.f, 5.f, 2);
				row(0x13f, "+-", 72.f, -0.f, 1, 0.f, 5.f, 2);
				createToggleValueControl(0x151, "", top + Vec2(178.f, 0.f), false, 2, 0, 1.f);
				row(0x142, "SpeedRangeLow:", -72.f, -23.400002f, 1, 0.f, 5.f, 2);
				row(0x143, "+-", 72.f, -23.400002f, 1, 0.f, 5.f, 2);
				row(0x140, "SteerForceHigh:", -72.f, -46.800003f, 1, 0.f, 5.f, 2);
				row(0x141, "+-", 72.f, -46.800003f, 1, 0.f, 5.f, 2);
				createToggleValueControl(0x152, "", top + Vec2(178.f, -46.800003f), false, 2, 0, 1.f);
				row(0x144, "SpeedRangeHigh:", -72.f, -70.200005f, 1, 0.f, 5.f, 2);
				row(0x145, "+-", 72.f, -70.200005f, 1, 0.f, 5.f, 2);
				row(0x165, "SlowAccel:", -72.f, -93.600006f, 1, 0.f, 5.f, 2);
				row(0x166, "+-", 72.f, -93.600006f, 1, 0.f, 5.f, 2);
				row(0x167, "SlowDist:", -72.f, -117.00001f, 3, 0.f, 100.f, 2);
				row(0x168, "+-", 72.f, -117.00001f, 3, 0.f, 100.f, 2);
				row(0x146, "BreakForce:", -72.f, -140.40001f, 1, 0.f, 1.f, 2);
				row(0x147, "+-", 72.f, -140.40001f, 1, 0.f, 1.f, 2);
				row(0x148, "BreakAngle:", -72.f, -163.80002f, 2, 0.f, 180.f, 2);
				row(0x149, "+-", 72.f, -163.80002f, 2, 0.f, 180.f, 2);
				row(0x14a, "BreakSteerForce:", -72.f, -187.20001f, 1, 0.f, 5.f, 2);
				row(0x14b, "+-", 72.f, -187.20001f, 1, 0.f, 5.f, 2);
				row(0x14c, "BreakSteer\nSpeedLimit:", -72.f, -210.60001f, 1, 0.f, 5.f, 2);
				row(0x14d, "+-", 72.f, -210.60001f, 1, 0.f, 5.f, 2);
				createToggleValueControl(0x131, "Target\nDir", Vec2((top.x + 84.f) - 10.f, (c.y - _height * 0.5f) + 20.f), false, 2, 0, 1.f);
			}
			else if (mode == 1)
			{
				row(0x22e, "Friction:", -72.f, -140.40001f, 1, 0.f, 5.f, 1);
				row(0x22f, "+-", 72.f, -140.40001f, 1, 0.f, 5.f, 1);
				row(0x167, "NearDist:", -72.f, -163.80002f, 1, 0.f, 1.f, 1);
				row(0x168, "+-", 72.f, -163.80002f, 1, 0.f, 1.f, 1);
				row(0x231, "NearFriction:", -72.f, -187.20001f, 1, 0.f, 5.f, 1);
				row(0x232, "+-", 72.f, -187.20001f, 1, 0.f, 5.f, 1);
				row(0x165, "NearAccel:", -72.f, -210.60001f, 1, 0.f, 5.f, 1);
				row(0x166, "+-", 72.f, -210.60001f, 1, 0.f, 5.f, 1);
			}
			else if (mode == 0)
			{
				row(0x169, "Easing:", -72.f, -70.200005f, 1, 0.f, 100.f, 1);
				row(0x16a, "+-", 72.f, -70.200005f, 1, 0.f, 100.f, 1);
			}
			auto* pre = ButtonSprite::create("Pre", 40, 0, 0.8f, true, GameToolbox::getTextureString("bigFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 30.f);
			pre->setScale(0.6f);
			auto* preItem = MenuItemSpriteExtra::create(pre, [this](Node*) { onPremade(); });
			_buttonMenu->addChild(preItem);
			preItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2((_width * 0.5f + c.x) - 28.f, (_height * 0.5f + c.y) - 18.f)));
			pageItems(0).push_back(preItem);
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			end();
			return true;
		}

	protected:
		// updateDefaultTriggerValues 0x59cb00: the Follow GID input shows P1 / P2 / C
		void afterDefaultValues() override
		{
			if (!inputNode(0x47)) return;
			if (getValue(0x8a) != 0.f) setInputText(0x47, "P1");
			else if (getValue(200) != 0.f) setInputText(0x47, "P2");
			else if (getValue(0xc9) != 0.f) setInputText(0x47, "C");
		}
		// valueDidChange 0x59cbf0
		void onValueChanged(int tag, float value) override
		{
			if (tag != 0x8a && tag != 200 && tag != 0xc9)
			{
				if (tag == 0x132 && value != 0.f) clearValue(0x133);
				else if (tag == 0x133 && value != 0.f) clearValue(0x132);
				return;
			}
			valueChanged(0x47, 0.f);
			const char* text = "0";
			if (value != 0.f)
			{
				if (tag != 0x8a) clearValue(0x8a);
				if (tag != 200) clearValue(200);
				if (tag != 0xc9) clearValue(0xc9);
				text = tag == 0x8a ? "P1" : tag == 200 ? "P2" : "C";
			}
			if (inputNode(0x47)) setInputText(0x47, text);
		}
		// 0x59cf30: Init / Set / Add
		void onCustomToggleTriggerValue(int tag) override
		{
			updateValue(0x23c, (float)tag);
			for (int i = 0; i < 3; i++)
				if (auto* t = customToggle(i)) t->toggle(tag == i);
		}

	private:
		// 0x59d010: the popup is made again for the mode, on page 1
		void updateMode(int mode)
		{
			updateValue(0x16f, (float)mode);
			onClose();
			auto* p = new SetupAdvFollowPopup();
			if (!p->init(_obj, _objs))
			{
				delete p;
				return;
			}
			p->autorelease();
			p->_noElasticity = true;   // (GD adds it to the old one's parent: no scale-in)
			p->show(kNone);
			p->goToPage(1, false);
		}
		// 0x59d0b0
		void onPremade()
		{
			auto* p = new SelectPremadeLayer();
			if (!p->init())
			{
				delete p;
				return;
			}
			p->autorelease();
			p->_picked = [this](int premade) { selectPremadeClosed(premade); };
			p->show();
		}
		// 0x59d1f0
		void selectPremadeClosed(int premade)
		{
			struct V { int tag; float value; };
			static const V kMissile[] = {{339, 1.f}, {292, 0.f}, {293, 0.f}, {298, 5.f}, {299, 0.f}, {334, 0.5f}, {335, 0.f}, {316, 1.4f}, {317, 0.f}, {337, 1.f},
										 {318, 5.f}, {319, 0.f}, {322, 0.f}, {323, 0.f}, {338, 1.f}, {320, 0.25f}, {321, 0.f}, {324, 2.f}, {325, 0.f}, {326, 0.25f},
										 {327, 0.f}, {328, 70.f}, {329, 0.f}, {330, 0.2f}, {331, 0.f}, {332, 2.f}, {333, 0.f}};
			static const V kBall[] = {{292, 0.f}, {293, 0.f}, {298, 0.6f}, {299, 0.f}, {334, 0.2f}, {335, 0.f}, {316, 5.f}, {317, 0.f}, {337, 0.f}, {318, 0.f},
									  {319, 0.f}, {322, 0.f}, {323, 0.f}, {338, 0.f}, {320, 0.f}, {321, 0.f}, {324, 0.f}, {325, 0.f}, {326, 0.f}, {327, 0.f},
									  {328, 0.f}, {329, 0.f}, {330, 0.f}, {331, 0.f}, {332, 0.f}, {333, 0.f}};
			if (premade == 0)
				for (const V& v : kMissile) forceValue(v.tag, v.value);
			else if (premade == 1)
				for (const V& v : kBall) forceValue(v.tag, v.value);
			else return;
			updateMode(2);
		}

		EdObj* _obj = nullptr;
		std::vector<EdObj*> _objs;
	};

	// init 0x5ba870: object 3032
	class SetupKeyframePopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 280.0f, 1, 0.f)) return false;
			begin();
			_editorLayer = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			const bool first = obj && obj->gd->f<int>(0x754) == 0;
			std::string title = "Setup Keyframe";
			if (obj)
			{
				char b[64];
				std::snprintf(b, sizeof b, "Setup Keyframe %i", obj->gd->f<int>(0x754));
				title = b;
			}
			addTitle(title);
			addCloseButton("OK");
			addHelpButton("Help", "<cg>GroupID</c> needs to contain a group parent.\n<cy>Duration</c> is time before next keyframe.\n<cl>x360</c> lets you do full rotations before next keyframe.\n<ca>CCW/CW</c> to force rotation in a direction.\n<cp>SpawnGID</c> lets you spawn a group at the keyframe.\n<cg>Prox</c> will spawn the group when close to the keyframe.\n<cr>Curve</c> uses cubic interpolation to the next keyframe.\n<co>Close Loop</c> returns to the first keyframe after the last.\n<ca>Preview Art</c> lets you preview the Group ID instead of an icon.\n<cl>Ref Only</c> will only be used as an inbetween frame.\n<co>Even</c> = time between each keyframe is duration / keyframes.\n<cr>Dist</c> = time between each keyframe is distance / keyframes.", 0.8f);
			const Vec2 c = centre();
			const Vec2 a(c.x, c.y + 10.f);
			createToggleValueControl(0x17a, "Curve", Vec2((_width * 0.5f + c.x) - 80.f, (_height * 0.5f + c.y) - 20.f), false, 0, 0, 1.f);
			if (first) createIDNameInput(1, 0x33, "GroupID", Vec2(c.x - 135.f, c.y + 105.f), 0.6f, 6, 0, 1, false);
			vc(0xa, "Duration", a + Vec2(-85.f, 65.f), 0.7f, false, 1, 6, false, 0.f, 2.f, 0, 0, 0, 2, false);
			createEasingControls(a + Vec2(90.f, 70.f), 0.65f, 0, 0);
			vc(0x219, "x360", a + Vec2(-85.f, 10.f), 0.7f, false, 2, 6, false, -10.f, 10.f, 0, 0, 0, 2, false);
			const int dir = (int)getValue(0x218);
			createCustomToggleValueControl(2, dir == 2, false, "CCW", a + Vec2(40.f, 5.f), false, 0, 0);
			createCustomToggleValueControl(1, dir == 1, false, "CW", a + Vec2(130.f, 5.f), false, 0, 0);
			createIDNameInput(1, 0x47, "SpawnGID", a + Vec2(-110.f, -60.f), 0.7f, 6, 0, 1, false);
			vc(0x22d, "SpawnDelay", a + Vec2(30.f, -50.f), 0.7f, false, 1, 6, false, 0.f, 2.f, 0, 0, 0, 2, false);
			createToggleValueControl(0x179, "Prox", a + Vec2(130.f, -60.f), true, 0, 0, 1.f);
			const float bottom = (c.y - _height * 0.5f) + 20.f;
			createToggleValueControl(0x178, "Close\nLoop", Vec2(c.x - 200.f, bottom), false, 0, 0, 1.f);
			createToggleValueControl(0x17c, "Preview\nArt", Vec2(c.x - 120.f, bottom), false, 0, 0, 1.f);
			createToggleValueControl(0x177, "Ref\nOnly", Vec2(c.x + 60.f, bottom), false, 0, 0, 1.f);
			createToggleValueControl(0x1cb, "Auto\nLayer", Vec2(c.x + 140.f, bottom), false, 0, 0, 1.f);
			const Vec2 b(c.x - 190.f, c.y + 60.f);
			createCustomButton(1, "Select\nAll", "", b, 0.7f, 0.4f);
			createCustomButton(2, "Update\nArt", "", Vec2(b.x, b.y - 46.f), 0.7f, 0.4f);
			createCustomButton(3, "Dup\nAnim", "", Vec2(b.x, b.y - 92.f), 0.7f, 0.4f);
			createCustomButton(4, "Reverse\nOrder", "", Vec2(b.x, b.y - 138.f), 0.7f, 0.4f);
			vc(0x20c, "LineOpacity", Vec2((_width * 0.5f + c.x) - 90.f, (c.y - _height * 0.5f) + 50.f), 0.6f, false, 1, 1, false, 0.f, 1.f, 0, 0, 1, 2, false);
			// Time / Even / Dist
			const Vec2 t((c.x + 85.f) + 110.f, c.y + 50.f);
			static const char* kModes[] = {"Time", "Even", "Dist"};
			for (int i = 0; i < 3; i++)
			{
				MenuItemToggler* m = createToggleButton(kModes[i], [this, i](MenuItemToggler*) { onTimeMode(i); }, false, _buttonMenu, t + Vec2(0.f, (float)(-50 * i)),
														_mainLayer, 0.7f, 0.35f, 110.f, Vec2(0.f, 4.f), "bigFont.fnt", true);
				m->_dontToggle = true;
				m->setTag(i);
				_timeModes.push_back(m);
			}
			updateTimeModeButtons();
			end();
			return true;
		}

	protected:
		// 0x5bbb00
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x17c) refreshPreviewArt();
			else if (tag == 0x33) _groupIDChanged = true;
		}
		// 0x5bbb20: CCW / CW, the pressed one again = neither
		void onCustomToggleTriggerValue(int tag) override
		{
			const int v = tag == (int)getValue(0x218) ? 0 : tag;
			updateValue(0x218, (float)v);
			if (auto* t = customToggle(1)) t->toggle(v == 1);
			if (auto* t = customToggle(2)) t->toggle(v == 2);
		}
		// 0x5bbbe0
		void onCustomButton(int tag) override
		{
			std::vector<int> groups;   // (an unordered_set: walked in insertion order)
			for (EdObj* o : targets())
			{
				const int g = o->gd->f<int>(0x750);
				if (std::find(groups.begin(), groups.end(), g) == groups.end()) groups.push_back(g);
			}
			if (tag == 2)
			{
				refreshPreviewArt();
				return;
			}
			if (tag == 4)
			{
				if (_editorLayer)
					for (int g : groups)
					{
						auto it = _editorLayer->_keyframeGroups.find(g);
						if (it == _editorLayer->_keyframeGroups.end()) continue;
						std::reverse(it->second.begin(), it->second.end());
						_editorLayer->updateKeyframeOrder(g);
					}
				onClose();
				return;
			}
			if (tag == 3)
			{
				if (!_editorLayer) return;
				EditorUI* ui = _editorLayer->_editorUI;
				ui->deselectAll();
				for (int g : groups)
				{
					LevelEditorLayer& L = *_editorLayer;
					const int made = L._nextKeyframeGroup++;
					L._keyframeGroups[made];
					L._currentKeyframeGroup = made;
					auto it = L._keyframeGroups.find(g);
					if (it != L._keyframeGroups.end() && !it->second.empty())
					{
						// copyObjects 0x1c5700 (no colours, unsorted)
						std::string str;
						for (EdObj* o : std::vector<EdObj*>(it->second))
						{
							if (o->id() == 0x2ed) continue;
							if (o->id() == 0xbd8) o->gd->f<int>(0x754)++;
							str += L.objectSaveString(o);
							str += ';';
							if (o->id() == 0xbd8) o->gd->f<int>(0x754)--;
						}
						ui->setKeepPasteLayer(true);
						ui->assignNewStickyGroups(ui->createObjectsFromString(str, true));
						ui->setKeepPasteLayer(false);
					}
					L._currentKeyframeGroup = 0;
					ui->selectObjects(L._keyframeGroups[made], false);
				}
				onClose();
				return;
			}
			if (tag == 1 && _editorLayer)
			{
				std::set<int> sorted(groups.begin(), groups.end());
				_editorLayer->_editorUI->deselectAll();
				for (int g : sorted)
				{
					auto it = _editorLayer->_keyframeGroups.find(g);
					if (it != _editorLayer->_keyframeGroups.end()) _editorLayer->_editorUI->selectObjects(it->second, false);
				}
				onClose();
			}
		}

	public:
		// 0x5bc500: a new GroupID goes to every key of the animation
		void onClose() override
		{
			if (_groupIDChanged && _editorLayer && _gameObject)
			{
				const int target = _gameObject->gd->f<int>(0x5c8);
				auto it = _editorLayer->_keyframeGroups.find(_gameObject->gd->f<int>(0x750));
				if (it != _editorLayer->_keyframeGroups.end())
					for (EdObj* k : it->second)
					{
						k->gd->f<int>(0x5c8) = target;
						k->gd->f<bool>(0x769) = true;
					}
			}
			Popup::onClose();
		}

	private:
		// 0x5bc150: every key of the selected animations redraws its art
		void refreshPreviewArt()
		{
			if (!_editorLayer) return;
			std::set<int> groups;
			for (EdObj* o : targets()) groups.insert(o->gd->f<int>(0x750));
			for (int g : groups)
			{
				auto it = _editorLayer->_keyframeGroups.find(g);
				if (it == _editorLayer->_keyframeGroups.end()) continue;
				for (EdObj* k : it->second) k->gd->f<bool>(0x769) = true;
			}
		}
		// 0x5bc400
		void onTimeMode(int mode)
		{
			setStoredValue(0x17b, (float)mode);
			valueChanged(0x17b, (float)mode);
			updateTimeModeButtons();
		}
		// 0x5bc470
		void updateTimeModeButtons()
		{
			const int mode = (int)getValue(0x17b);
			for (MenuItemToggler* m : _timeModes) m->toggle(m->getTag() == mode);
		}

		LevelEditorLayer* _editorLayer = nullptr;   // +0x3f0
		bool _groupIDChanged = false;               // +0x3f8
		std::vector<MenuItemToggler*> _timeModes;   // +0x3e8
	};
}

bool showTriggerPopup14(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0xbc8: return run(new SetupAdvFollowPopup(), obj, objs);
	case 0xbd8: return run(new SetupKeyframePopup(), obj, objs);
	}
	return false;
}
