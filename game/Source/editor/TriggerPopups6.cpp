// GD 2.2091's trigger popups, sixth batch: move, rotate, spawn, follow player, platformer end. As TriggerPopups2.cpp.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "SetupTriggerPopup.h"
#include "TriggerPopupBase.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using namespace trigpopup;

namespace
{
	// 0x38e4f0
	class SetupMoveCommandPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Move Command");
			addCloseButton("OK");
			createMultiTriggerItemsCorner();
			addHelpButton("Help", "<cg>Moves</c> a group of objects to another position.\n<cy>Easing</c> changes the method used.\n<cl>Target Mode</c> moves the group to the position of another group.\n<cp>Direction Mode</c> moves the group in the direction of another group. Use <cr>Dynamic Mode</c> to update locations in real-time for the 2 previous options.\n<co>Small Step</c> changes steps to their actual number, so 1 grid space is 30 instead of 10.", 1.0f);
			auto normal = [this](const std::vector<Node*>& items) {
				auto& g = groupItems(0x2329);
				g.insert(g.end(), items.begin(), items.end());
			};
			normal(vc(0x1c, "Move X:", c + Vec2(-100.0f, 100.0f), 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0x1c, 1, 0, false));
			normal(vc(0x1d, "Move Y:", c + Vec2(105.0f, 100.0f), 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0x1d, 1, 0, false));
			normal(vc(0x8f, "Mod X:", c + Vec2(-100.0f, 100.0f), 0.8f, false, 1, 0xa, false, -1.0f, 1.0f, 0, 0x8f, 1, 3, false));
			normal(vc(0x90, "Mod Y:", c + Vec2(105.0f, 100.0f), 0.8f, false, 1, 0xa, false, -1.0f, 1.0f, 0, 0x90, 1, 3, false));
			addInfoLabel("Lock X:", 0.55f, c + Vec2(-120.0f, 71.0f), 0x2329);
			createToggleValueControl(0x3a, "Player", c + Vec2(-180.0f, 45.0f), false, 0, 0x2329, 1.0f);
			createToggleValueControl(0x8d, "Camera", c + Vec2(-90.0f, 45.0f), false, 0, 0x2329, 1.0f);
			addInfoLabel("Lock Y:", 0.55f, c + Vec2(105.0f, 71.0f), 0x2329);
			createToggleValueControl(0x3b, "Player", c + Vec2(35.0f, 45.0f), false, 0, 0x2329, 1.0f);
			createToggleValueControl(0x8e, "Camera", c + Vec2(125.0f, 45.0f), false, 0, 0x2329, 1.0f);
			createIDNameInput(1, 0x18b, "Center Group ID:", c + Vec2(-100.0f, 90.0f), 0.8f, 0xa, 0x232c, 0, false);
			createIDNameInput(1, 0x47, "TargetPos Group ID:", c + Vec2(60.0f, 90.0f), 0.8f, 0xa, 0x232c, 0, false);
			createToggleValueControl(0x8a, "P1", c + Vec2(168.0f, 105.0f), false, 0, 0x232c, 1.0f);
			createToggleValueControl(0xc8, "P2", c + Vec2(168.0f, 75.0f), false, 0, 0x232c, 1.0f);
			createCustomToggleValueControl(1, false, false, "X Only", c + Vec2(-70.0f, 50.0f), false, 0, 0x232a);
			createCustomToggleValueControl(2, false, false, "Y Only", c + Vec2(30.0f, 50.0f), false, 0, 0x232a);
			const int only = (int)getValue(0x65);
			if (auto* t = customToggle(1)) t->toggle(only == 1);
			if (auto* t = customToggle(2)) t->toggle(only == 2);
			vc(0x18c, "Distance:", c + Vec2(0.0f, 50.0f), 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0x232b, 1, 0, false);
			createToggleValueControl(0x64, "Target\nMode", c + Vec2(-180.0f, 5.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x18a, "Direction\nMode", c + Vec2(-90.0f, 5.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x189, "Small\nStep", c + Vec2(35.0f, 5.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x18d, "Dynamic\nMode", c + Vec2(125.0f, 5.0f), false, 0, 0, 1.0f);
			vc(0xa, "Move Time:", c + Vec2(-100.0f, -35.0f), 0.8f, false, 1, 0xa, false, 0.0f, 10.0f, 0, 0, 0, 2, false);
			createEasingControls(c + Vec2(105.0f, -30.0f), 0.8f, 0, 0);
			createIDNameInput(1, 0x33, "Target Group ID:", c + Vec2(125.0f, -120.0f), 0.8f, 0xa, 0, 0, false);
			createToggleValueControl(0x220, "Silent", Vec2(((c.x - _width * 0.5f) + 20.0f) + 90.0f, ((c.y - _height * 0.5f) + 20.0f) + 30.0f), false, 0, 0, 1.0f);
			_smallStep = getValue(0x189) != 0.f;
			updateControlVisibility();
			end();
			return true;
		}
		static bool thirds(int tag) { return (unsigned)(tag - 0x1c) < 2u || tag == 0x18c; }
		float inputToValue(int tag, float v) override { return (!_smallStep && thirds(tag)) ? v * 3.f : v; }    // 0x38fa30
		float valueToInput(int tag, float v) override { return (!_smallStep && thirds(tag)) ? v / 3.f : v; }    // 0x38fa00
		float sliderToValue(int tag, float v) override                                                          // 0x38f950
		{
			if (!_smallStep && thirds(tag)) return std::floor((v - 0.5f) * 200.f) * 3.f;
			return Popup::sliderToValue(tag, v);
		}
		float valueToSlider(int tag, float v) override                                                          // 0x38f9a0
		{
			if (!_smallStep && thirds(tag)) return std::clamp(std::floor(v / 3.f) / 200.f + 0.5f, 0.f, 1.f);
			return Popup::valueToSlider(tag, v);
		}
		// 0x38fa60
		void onValueChanged(int tag, float value) override
		{
			switch (tag)
			{
			case 0x3a: if (value != 0.f) clearValue(0x8d); break;
			case 0x8d: if (value != 0.f) clearValue(0x3a); break;
			case 0x3b: if (value != 0.f) clearValue(0x8e); break;
			case 0x8e: if (value != 0.f) clearValue(0x3b); break;
			case 100: if (value != 0.f) clearValue(0x18a); break;
			case 0x18a: if (value != 0.f) clearValue(100); break;
			case 0x8a:
				if (value != 0.f)
				{
					clearValue(200);
					clearValue(0x47);
				}
				return;
			case 200:
				if (value != 0.f)
				{
					clearValue(0x8a);
					clearValue(0x47);
				}
				return;
			case 0x189:
				_smallStep = value != 0.f;
				clearValue(0x1c);
				clearValue(0x1d);
				clearValue(0x18c);
				return;
			case 0x220:
				if (value != 0.f) clearValue(10);
				return;
			default: return;
			}
			updateControlVisibility();
		}
		// 0x3900d0
		void onCustomToggleTriggerValue(int tag) override
		{
			if ((unsigned)(tag - 1) >= 2u) return;
			const int v = (int)getValue(0x65) == tag ? 0 : tag;
			updateValue(0x65, (float)v);
			if (auto* t = customToggle(1)) t->toggle(v == 1);
			if (auto* t = customToggle(2)) t->toggle(v == 2);
		}

	private:
		// 0x38ff10
		void updateControlVisibility()
		{
			const bool target = getValue(100) != 0.f, direction = getValue(0x18a) != 0.f;
			const bool normal = !target && !direction;
			toggleGroup(0x232a, target);
			toggleGroup(0x232b, direction);
			toggleGroup(0x232c, target || direction);
			toggleGroup(0x2329, normal);
			if (normal)
			{
				const bool lockX = getValue(0x3a) != 0.f || getValue(0x8d) != 0.f;
				toggleGroup(0x1c, !lockX);
				toggleGroup(0x8f, lockX);
				const bool lockY = getValue(0x3b) != 0.f || getValue(0x8e) != 0.f;
				toggleGroup(0x1d, !lockY);
				toggleGroup(0x90, lockY);
			}
		}
		bool _smallStep = false;   // +0x3e8
	};

	// 0x3adee0
	class SetupRotateCommandPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 440.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Rotate Command");
			addCloseButton("OK");
			addHelpButton("Help", "<cg>Rotates</c> a group of objects a given amount of degrees.\n<cy>Target Group ID</c> is the group of objects being rotated.\n<cl>Center Group ID</c> defines the center to rotate around.\n<cp>Aim Mode</c> rotates the objects to face a given target object.\n<cr>Follow Mode</c> follows the rotation of a given target object. Use <co>Dynamic Mode</c> to update locations in real-time for the previous 2 options.\nUse <ca>Move Time</c> -1 for an infinite action.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			vc(0x44, "Degrees:", c + Vec2(-100.0f, 100.0f), 0.8f, false, 1, 0xa, false, -360.0f, 360.0f, 0, 0x2329, 1, 2, false);
			vc(0x45, "x360:", c + Vec2(105.0f, 100.0f), 0.8f, false, 2, 0xa, false, -20.0f, 20.0f, 0, 0x2329, 1, 0, false);
			createIDNameInput(1, 0x191, "Rot Target ID:", c + Vec2(-80.0f, 90.0f), 0.8f, 6, 0x232a, 0, false);
			vc(0x192, "Rot Offset:", c + Vec2(80.0f, 90.0f), 0.8f, true, 1, 0xa, true, -360.0f, 360.0f, 0, 0x232a, 0, 2, false);
			createToggleValueControl(0x8a, "P1", c + Vec2(170.0f, 120.0f), false, 0, 0x232a, 1.0f);
			createToggleValueControl(0xc8, "P2", c + Vec2(170.0f, 90.0f), false, 0, 0x232a, 1.0f);
			createToggleValueControl(0x64, "Aim\nMode", c + Vec2(-180.0f, 48.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x18a, "Follow\nMode", c + Vec2(-80.0f, 48.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x18d, "Dynamic\nMode", c + Vec2(20.0f, 48.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x46, "Lock Obj\nRotation", c + Vec2(120.0f, 48.0f), false, 0, 0, 1.0f);
			vc(0xa, "Move Time:", c + Vec2(-100.0f, 0.0f), 0.8f, false, 1, 0xa, false, 0.0f, 10.0f, 0, 0, 0, 2, false);
			createEasingControls(c + Vec2(105.0f, 5.0f), 0.8f, 0, 0x232b);
			vc(0x193, "Easing:", c + Vec2(105.0f, 0.0f), 0.8f, false, 2, 0xa, false, 0.0f, 100.0f, 0, 0x232c, 0, 2, false);
			auto* sprite = ButtonSprite::create("Inf", 0x28, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_04.png"), 30.f);
			sprite->setScale(0.5f);
			auto* inf = MenuItemSpriteExtra::create(sprite, [this](Node*) { onInfiniteDuration(); });
			_buttonMenu->addChild(inf);
			inf->setPosition(_buttonMenu->convertToNodeSpace(c + Vec2(-10.0f, 0.0f)));
			groupItems(0x232c).push_back(inf);
			pageItems(0).push_back(inf);
			createIDNameInput(1, 0x33, "Target Group ID:", c + Vec2(-80.0f, -85.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "Center Group ID:", c + Vec2(80.0f, -85.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x204, "MinX ID:", c + Vec2(-80.0f, 40.0f), 0.8f, 6, 0, 1, false);
			createIDNameInput(1, 0x206, "MaxX ID:", c + Vec2(80.0f, 40.0f), 0.8f, 6, 0, 1, false);
			createIDNameInput(1, 0x205, "MinY ID:", c + Vec2(-80.0f, -40.0f), 0.8f, 6, 0, 1, false);
			createIDNameInput(1, 0x207, "MaxY ID:", c + Vec2(80.0f, -40.0f), 0.8f, 6, 0, 1, false);
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			updateControlVisibility();
			end();
			return true;
		}
		float sliderToValue(int tag, float v) override   // 0x3af190
		{
			const float r = Popup::sliderToValue(tag, v);
			return tag == 0x44 ? std::round(r) : r;
		}
		// 0x3af1e0
		void onValueChanged(int tag, float value) override
		{
			switch (tag)
			{
			case 100:
				if (value != 0.f) clearValue(0x18a);
				updateControlVisibility();
				if (_pageLeft)
				{
					const bool on = value != 0.f;
					_pageLeft->setVisible(on);
					_pageLeft->setEnabled(on);
					_pageRight->setVisible(on);
					_pageRight->setEnabled(on);
				}
				break;
			case 0x8a:
				if (value != 0.f) clearValue(200);
				break;
			case 200:
				if (value != 0.f) clearValue(0x8a);
				break;
			case 0x18a:
				if (value != 0.f) clearValue(100);
				updateControlVisibility();
				break;
			case 0x18d:
				updateControlVisibility();
				break;
			}
		}

	private:
		// 0x3af460
		void updateControlVisibility()
		{
			const bool aim = getValue(100) != 0.f || getValue(0x18a) != 0.f;
			toggleGroup(0x232a, aim);
			toggleGroup(0x2329, !aim);
			const bool dynamic = getValue(0x18d) != 0.f && aim;
			toggleGroup(0x232b, !dynamic);
			toggleGroup(0x232c, dynamic);
		}
		// 0x3af530 (+0x?): the Inf button
		void onInfiniteDuration() { forceValue(10, -1.f); }
	};

	// 0x5f3eb0
	class SetupSpawnPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 380.0f, 280.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Spawn Group");
			addCloseButton("OK");
			addHelpButton("Help", "Activates other triggers simultaneously regardless of X position. These triggers need to use <cg>Group ID</c> and have <cy>Spawn Trigger</c> enabled.\n<cl>Preview Disable</c> disables activation while not playtesting in editor.\n<cp>Spawn Ordered</c> spawns the triggers in order from left to right.\nUse remapping (page 2) to copy a Spawn setup to another group.", 1.0f);
			createIDNameInput(1, 0x33, "Group ID", c + Vec2(-50.0f, 50.0f), 0.9f, 6, 0, 0, false);
			vc(0x3f, "Delay:", c + Vec2(-85.0f, -35.0f), 0.7f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 1, 5, false);
			vc(0x22c, "+-", c + Vec2(80.0f, -35.0f), 0.7f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 1, 5, false);
			createToggleValueControl(0x66, "Preview\nDisable", c + Vec2(50.0f, 85.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1b9, "Spawn\nOrdered", c + Vec2(50.0f, 50.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x245, "Reset\nRemap", c + Vec2(50.0f, 15.0f), false, 0, 0, 1.0f);
			createIDNameInput(1, -1, "OriginalID:", c + Vec2(-100.0f, 65.0f), 0.7f, 6, 0, 1, false);
			createIDNameInput(1, -2, "NewID:", c + Vec2(20.0f, 65.0f), 0.7f, 6, 0, 1, false);
			auto square = [&](const char* icon, const char* bg, Vec2 pos, std::function<void(Node*)> cb) {
				auto* sprite = ButtonSprite::create(Sprite::createWithSpriteFrameName(icon), 0x20, 0, 32.f, 1.f, true, GameToolbox::getTextureString(bg), true);
				auto* item = MenuItemSpriteExtra::create(sprite, std::move(cb));
				item->useGDItemScale();
				item->m_fUnselectedScale = 0.6f;
				item->m_fSelectedScale = 0.6f * item->m_fScaleMult;
				item->setScale(0.6f);
				_buttonMenu->addChild(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(pos));
				pageItems(1).push_back(item);
			};
			square("edit_addCBtn_001.png", "GJ_button_01.png", c + Vec2(120.0f, 65.0f), [this](Node*) { onAddRemap(); });
			square("edit_delCBtn_001.png", "GJ_button_06.png", c + Vec2(150.0f, 65.0f), [this](Node*) { onDeleteRemap(); });
			// (the Paste button needs LevelEditorLayer +0x3cf8, a list no 2.2091 code reachable here fills: the button never shows)
			auto* panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			panel->setOpacity(0x32);
			panel->setContentSize({360.f, 90.f});
			_mainLayer->addChild(panel, -1);
			panel->setPosition(c);
			pageItems(1).push_back(panel);
			updateRemapButtons();
			createMultiTriggerItemsDefault();
			createPageButtons(_width * 0.5f + 15.f);
			goToPage(0, false);
			end();
			return true;
		}
		// 0x5b9920
		void onClose() override
		{
			if (auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance())) ed->_updateTriggersFlag = true;   // +0x39d9
			Popup::onClose();
		}

	private:
		// 0x5f4ce0
		void onAddRemap()
		{
			if (_queued) return;
			addRemap((int)getValue(-1), (int)getValue(-2));
		}
		// 0x5f4d40
		void addRemap(int from, int to)
		{
			if (_queued) return;
			for (EdObj* o : targets())
			{
				if (from == to) continue;
				gdobj::GDObj& g = *o->gd;
				bool have = false;
				for (size_t i = 0; i + 3 < g.intList.size(); i += 4)
					if (g.intList[i] == from && g.intList[i + 2] == to) have = true;
				if (have) continue;
				g.intList.insert(g.intList.end(), {from, from, to, 0});
				gdobj::pairListSync(g);
			}
			queueUpdateButtons();
		}
		// 0x5f4e50
		void onDeleteRemap()
		{
			if (_queued || (_selFrom == 0 && _selTo == 0)) return;
			for (EdObj* o : targets())
			{
				gdobj::GDObj& g = *o->gd;
				for (size_t i = 0; i + 3 < g.intList.size(); i += 4)
					if (g.intList[i] == _selFrom && g.intList[i + 2] == _selTo)
					{
						g.intList.erase(g.intList.begin() + i, g.intList.begin() + i + 4);
						gdobj::pairListSync(g);
						break;
					}
			}
			_selFrom = _selTo = 0;
			queueUpdateButtons();
		}
		// 0x5f5990: on the next frame (scheduleSelector, priority -2)
		void queueUpdateButtons()
		{
			if (_queued) return;
			_queued = true;
			scheduleOnce([this](float) { updateRemapButtons(); }, 0.f, "updateRemapButtons");
		}
		// 0x5f5090
		void updateRemapButtons()
		{
			_queued = false;
			auto& page = pageItems(1);
			for (Node* n : _buttons)
			{
				page.erase(std::remove(page.begin(), page.end(), n), page.end());
				n->removeFromParent();
			}
			_buttons.clear();
			_pairs.clear();
			const auto list = targets();
			std::map<std::pair<int, int>, int> counts;
			for (EdObj* o : list)
			{
				const gdobj::GDObj& g = *o->gd;
				for (size_t i = 0; i + 3 < g.intList.size(); i += 4) counts[{g.intList[i], g.intList[i + 2]}]++;
			}
			const bool many = 10 < counts.size();
			const int columns = many ? 10 : 5;
			const float half = many ? 4.5f : 2.f;
			const int step = many ? 0x23 : 0x42;
			const int width = many ? 0xf : 0x28;
			const Vec2 c = centre();
			const Vec2 start = _buttonMenu->convertToNodeSpace(Vec2(c.x - (float)step * half, (c.y + 45.f) - 25.f));
			int i = 0;
			for (auto& [pair, count] : counts)
			{
				const char* bg = (pair.first == _selFrom && pair.second == _selTo) ? "GJ_button_03.png" : (int)list.size() == count ? "GJ_button_04.png" : "GJ_button_05.png";
				auto* sprite = ButtonSprite::create(std::to_string(pair.first) + "\n" + std::to_string(pair.second), width, 0, 0.35f, true, GameToolbox::getTextureString("bigFont.fnt"),
													GameToolbox::getTextureString(bg), 30.f);
				auto* item = MenuItemSpriteExtra::create(sprite, [this](Node* n) { onSelectRemap(n->getTag()); });
				item->setTag(i);
				_buttonMenu->addChild(item);
				page.push_back(item);
				item->setPosition(start + Vec2((float)(i % columns) * (float)step, std::floor((float)(i / columns)) * -38.f));
				_buttons.push_back(item);
				_pairs.push_back(pair);
				if (0x13 < ++i) break;
			}
		}
		// 0x5f58c0
		void onSelectRemap(int tag)
		{
			if (_queued || (size_t)tag >= _pairs.size()) return;
			const auto [from, to] = _pairs[tag];
			if (_selFrom == from && _selTo == to)
			{
				_selFrom = 0;
				queueUpdateButtons();
				return;
			}
			_selFrom = from;
			_selTo = to;
			updateValue(-1, (float)from);
			updateValue(-2, (float)to);
			queueUpdateButtons();
		}
		bool _queued = false;                     // +0x3e8
		std::vector<Node*> _buttons;              // +0x3f0
		std::vector<std::pair<int, int>> _pairs;  // +0x3f8
		int _selFrom = 0, _selTo = 0;             // +0x410, +0x414
	};

	// 0x398540
	class GJPFollowCommandLayer : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 430.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Follow Player Command");
			addCloseButton("OK");
			addHelpButton("Help", "Make a group of objects <cg>follow</c> the player's Y position.\n<cy>Speed</c> is how fast it snaps to the position. Leaving this at 1.0 makes it instantaneous.\n<cl>Max Speed</c> limits how fast the movement can be.", 1.0f);
			createMultiTriggerItemsCorner();
			vc(0x5a, "Speed:", c + Vec2(-110.0f, 105.0f), 0.8f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 0, 3, false);
			vc(0x5b, "Delay:", c + Vec2(100.0f, 105.0f), 0.8f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 0, 2, false);
			vc(0x5c, "Offset:", c + Vec2(-110.0f, 35.0f), 0.8f, false, 2, 0xa, false, -100.0f, 100.0f, 0, 0, 0, 0, false);
			vc(0x69, "Max Speed:", c + Vec2(100.0f, 35.0f), 0.8f, false, 1, 0xa, false, 0.0f, 100.0f, 0, 0, 0, 1, false);
			vc(0xa, "Move Time:", c + Vec2(-110.0f, -35.0f), 0.8f, false, 1, 0xa, false, 0.0f, 10.0f, 0, 0, 0, 2, false);
			createIDNameInput(1, 0x33, "Target Group ID", c + Vec2(100.0f, -50.0f), 0.8f, 6, 0, 0, false);
			end();
			return true;
		}
	};

	// 0x5b2cd0
	class SetupPlatformerEndPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 300.0f, 240.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup End");
			addCloseButton("OK");
			addHelpButton("Help", "Sets a specific object given by <cg>TargetPos</c> to be the <cy>end</c> of the level. The player is pulled into the end instantly.\n<cl>SpawnID</c> lets you spawn a group at the end.\n<cp>Instant</c> teleports the player to the end instantly instead of the default gradual pull.\n<cr>No Effects</c> disables visual end effects.\n<co>No SFX</c> disables end sound effects.", 1.0f);
			createMultiTriggerItemsDefault();
			createIDNameInput(1, 0x33, "SpawnID:", c + Vec2(-75.0f, 50.0f), 0.8f, 6, 0, 0, false);
			createIDNameInput(1, 0x47, "TargetPos:", c + Vec2(75.0f, 50.0f), 0.8f, 6, 0, 0, false);
			createToggleValueControl(0x1cc, "No Effects", c + Vec2(-90.0f, 0.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1cd, "No SFX", c + Vec2(-90.0f, -30.0f), false, 0, 0, 1.0f);
			createToggleValueControl(0x1e7, "Instant", c + Vec2(40.0f, 0.0f), false, 0, 0, 1.0f);
			end();
			return true;
		}
	};
}

bool showTriggerPopup6(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0x385: return run(new SetupMoveCommandPopup(), obj, objs);
	case 0x542: return run(new SetupRotateCommandPopup(), obj, objs);
	case 0x4f4: return run(new SetupSpawnPopup(), obj, objs);
	case 0x716: return run(new GJPFollowCommandLayer(), obj, objs);
	case 0xe10: return run(new SetupPlatformerEndPopup(), obj, objs);
	}
	return false;
}
