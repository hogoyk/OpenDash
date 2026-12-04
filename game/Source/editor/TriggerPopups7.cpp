// GD 2.2091's trigger popups, seventh batch: item edit, item compare, static camera.
#include "ObjectEditPopups.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "ButtonSprite.h"
#include "EditorUI.h"
#include "GDObjectCode.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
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
	// 0x602330
	std::string opString(int op)
	{
		switch (op)
		{
		case 0: return "=";
		case 1: return "+";
		case 2: return "-";
		case 3: return "\xe2\x80\xa2";
		case 4: return "/";
		}
		return "NA";
	}
	// 0x6023f0
	std::string compareString(int op)
	{
		switch (op)
		{
		case 0: return "==";
		case 1: return ">";
		case 2: return ">=";
		case 3: return "<";
		case 4: return "<=";
		case 5: return "!=";
		}
		return "?";
	}
	// 0x602550
	std::string itemName(int type, int id)
	{
		switch (type)
		{
		case 1: return "I" + std::to_string(id);
		case 2: return "T" + std::to_string(id);
		case 3: return "Points";
		case 4: return "MainTime";
		case 5: return "Attempts";
		}
		return "NA";
	}
	std::string roundName(int v)
	{
		switch (v)
		{
		case 0: return "na";
		case 1: return "rnd";
		case 2: return "flr";
		case 3: return "cei";
		}
		return "?";
	}
	std::string signName(int v)
	{
		switch (v)
		{
		case 0: return "na";
		case 1: return "abs";
		case 2: return "neg";
		}
		return "?";
	}
	std::string fixed3(float v)
	{
		char b[64];
		std::snprintf(b, sizeof b, "%.03f", (double)v);
		return b;
	}

	// what the two popups share
	class ItemPopup : public Popup
	{
	protected:
		MenuItemSpriteExtra* opButton(int tag, int width, float scale, Vec2 pos)
		{
			auto* sprite = ButtonSprite::create("+", width, 0xf, scale, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
			sprite->setScale(0.8f);
			Label* l = sprite->getLabel();
			l->setScale(1.1f);
			l->setPosition(l->getPosition() + Vec2(2.f, 2.f));
			auto* item = MenuItemSpriteExtra::create(sprite, [this, sprite](Node* n) { onOpButton(n->getTag(), sprite); });
			item->setTag(tag);
			_buttonMenu->addChild(item);
			item->setPosition(_buttonMenu->convertToNodeSpace(pos));
			updateOpButton(sprite, (int)getValue(tag), tag);
			return item;
		}
		virtual void onOpButton(int tag, ButtonSprite* sprite) = 0;
		virtual bool limitOps() const { return true; }
		// 0x6026a0 / 0x604e30
		virtual std::string opText(int value, int tag)
		{
			if ((unsigned)(tag - 0x1e5) < 2u)
			{
				switch (value)
				{
				case 0: return "na";
				case 1: return "rn";
				case 2: return "fl";
				case 3: return "ce";
				}
				return "?";
			}
			if ((unsigned)(tag - 0x242) < 2u)
			{
				switch (value)
				{
				case 0: return " ";
				case 1: return "a";
				case 2: return "n";
				}
				return "?";
			}
			return opString(value);
		}
		void updateOpButton(ButtonSprite* sprite, int value, int tag)
		{
			Label* l = sprite->getLabel();
			l->setString(opText(value, tag));
			if (limitOps() && ((unsigned)(tag - 0x1e5) < 2u || (unsigned)(tag - 0x242) < 2u)) GameToolbox::limitLabelWidth(l, 50.f, 0.8f, 0.f);
		}
		void addFormula(Vec2 pos, float width, float height, const char* text)
		{
			auto* bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			bg->setColor(Color32(0, 0, 0, 255));
			bg->setOpacity(0x32);
			bg->setContentSize({width, height});
			_mainLayer->addChild(bg, 1);
			bg->setPosition(pos);
			bg->setScale(0.25f);
			_formula = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
			_mainLayer->addChild(_formula, 2);
			_formula->setPosition(pos + Vec2(0.f, 1.f));
		}
		static int itemInputType(int v) { return v == 1 ? 2 : v == 2 ? 4 : 0; }
		// the two rows of five togglers: tag 1..5 (+ base) = values 1..5 of `key`
		void radioRow(int base, int key, int value, Vec2 pos, float y)
		{
			static const char* const kNames[5] = {"Item", "Timer", "Points", "Time", "Att"};
			static const float kX[5] = {20.f, 62.f, 104.f, 146.f, 188.f};
			for (int i = 0; i < 5; i++) createCustomToggleValueControl(base + i + 1, value == i + 1, false, kNames[i], Vec2(pos.x + kX[i], y), true, 0, 0);
			(void)key;
		}
		// the shared part of onCustomToggleTriggerValue: 1..n of a row, GD's type of the matching input
		void rowToggle(int base, int key, int v, int count, int input)
		{
			updateValue(key, (float)v);
			for (int i = 1; i <= count; i++)
				if (auto* t = customToggle(base + i)) t->toggle(v == i);
			setIDInputType(input, itemInputType(v));
		}
		Label* _formula = nullptr;   // +0x3e8
	};

	// 0x600fc0
	class SetupItemEditTriggerPopup : public ItemPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 300.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			{
				Label* title = addTitle("Item Edit Trigger");
				title->setPosition(title->getPosition() + Vec2(-85.f, 0.f));
			}
			addCloseButton("OK");
			addHelpButton("Help", "Edits <cg>Target ItemID</c> using operations on <cy>ItemID1 and ItemID2</c>.\nUse <cl>Item, Timer, Points, Time, or Att</c> to specify type.\nThe first operator button sets the interaction with target.\nThe second sets interaction between the two initial IDs.\nThe third sets how <cp>Mod</c> interacts with the equation.\nButton 4/5 are used to force the values positive or negative.\nClick the <cr>NA</c> button to switch to different rounding functions.", 0.8f);
			createMultiTriggerItemsDefaultHorizontal();
			const Vec2 b(c.x, c.y + 58.f);
			createIDNameInput(itemInputType((int)getValue(0x1dc)), 0x50, "ItemID1", Vec2(c.x - 105.0f, b.y + 45.0f), 0.8f, 6, 0, 0, true);
			radioRow(0, 0x1dc, (int)getValue(0x1dc), c, b.y + 45.f);
			createIDNameInput(itemInputType((int)getValue(0x1dd)), 0x5f, "ItemID2", Vec2(c.x - 105.0f, b.y), 0.8f, 6, 0, 0, true);
			radioRow(100, 0x1dd, (int)getValue(0x1dd), c, b.y);
			vc(0x1df, "Mod:", Vec2(c.x - 105.0f, b.y - 45.0f), 0.8f, false, 1, 0xa, false, -2.0f, 2.0f, 0, 0, 1, 3, false);
			const int target = (int)getValue(0x1de);
			createIDNameInput(itemInputType(target), 0x33, "Target\nItemID", Vec2(c.x - 105.0f, b.y - 90.0f), 0.8f, 6, 0, 0, true);
			createCustomToggleValueControl(0x3e9, target == 1, false, "Item", Vec2(c.x + 20.0f, b.y - 90.0f), true, 0, 0);
			createCustomToggleValueControl(0x3ea, target == 2, false, "Timer", Vec2(c.x + 62.0f, b.y - 90.0f), true, 0, 0);
			createCustomToggleValueControl(0x3eb, target == 3, false, "Points", Vec2(c.x + 104.0f, b.y - 90.0f), true, 0, 0);
			static const int kTags[7] = {0x1e0, 0x1e1, 0x1e2, 0x242, 0x243, 0x1e5, 0x1e6};
			for (int i = 0; i < 7; i++)
			{
				const Vec2 pos = i < 5 ? b + Vec2((float)i * 42.f + 20.f, -45.f) : b + Vec2((float)(i - 2) * 42.f + 20.f, -90.f);
				opButton(kTags[i], 0xf, 1.f, pos);
			}
			addFormula(Vec2(c.x, c.y - 82.f), 1520.f, 140.f, "T = (A + B) x M");
			updateFormulaLabel();
			end();
			return true;
		}
		// 0x603540
		void onCustomToggleTriggerValue(int tag) override
		{
			if (tag < 0x65)
			{
				const int v = (int)getValue(0x1dc) != tag ? tag : 0;
				rowToggle(0, 0x1dc, v, 5, 0x50);
			}
			else if (tag < 0x3e9)
			{
				const int n = tag - 100;
				const int v = (int)getValue(0x1dd) != n ? n : 0;
				rowToggle(100, 0x1dd, v, 5, 0x5f);
			}
			else rowToggle(1000, 0x1de, tag - 1000, 3, 0x33);
			updateFormulaLabel();
		}
		// 0x603840
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x33 || tag == 0x50 || tag == 0x5f || tag == 0x1df) updateFormulaLabel();
		}

	protected:
		// 0x602250
		void onOpButton(int tag, ButtonSprite* sprite) override
		{
			int v = (int)getValue(tag) + 1;
			if ((unsigned)(tag - 0x1e5) < 2u) { if (3 < v) v = 0; }
			else if ((unsigned)(tag - 0x242) < 2u) { if (2 < v) v = 0; }
			else if (4 < v) v = 0;
			if (tag == 0x1e1) v = std::max(v, 1);
			else if (tag == 0x1e2 && v < 3) v = 3;
			updateValue(tag, (float)v);
			updateOpButton(sprite, v, tag);
			updateFormulaLabel();
		}

	private:
		// 0x602920
		void updateFormulaLabel()
		{
			const int id1 = (int)getValue(0x50), id2 = (int)getValue(0x5f), idT = (int)getValue(0x33);
			const int type1 = (int)getValue(0x1dc), type2 = (int)getValue(0x1dd);
			const int typeT = std::max((int)getValue(0x1de), 1);
			const int op = (int)getValue(0x1e0), add = std::max((int)getValue(0x1e1), 1), mul = std::max((int)getValue(0x1e2), 3);
			const int round2 = (int)getValue(0x1e5), round1 = (int)getValue(0x1e6);
			const int sign2 = (int)getValue(0x242), sign1 = (int)getValue(0x243);
			std::string s;
			if (idT < 1 && typeT != 3) s = "Select a target";
			else
			{
				std::string a = itemName(type1, id1), bName = itemName(type2, id2);
				const std::string t = itemName(typeT, idT);
				bool useA = !(type1 == 0 || (id1 < 1 && 2u < (unsigned)(type1 - 3)));
				bool useB = !(type2 == 0 || (id2 < 1 && 2u < (unsigned)(type2 - 3)));
				if (!useA && useB)
				{
					a = bName;
					useA = true;
					useB = false;
				}
				s = t + " = ";
				const bool closeSign = 0 < sign1 && op != 0;
				if (closeSign) s += signName(sign1) + "(";
				bool closeRound = false;
				if (0 < round1 && op != 0)
				{
					s += roundName(round1) + "(";
					closeRound = true;
				}
				if (op != 0) s += t + " " + opString(op) + " ";
				if (0 < sign2) s += signName(sign2) + "(";
				if (0 < round2) s += roundName(round2) + "(";
				const float mod = getValue(0x1df);
				const bool useMod = !((mod == 1.f && (unsigned)(mul - 3) < 2u) || (mod == 0.f && (unsigned)(mul - 1) < 2u));
				if (useB && useMod) s += "(";
				if (useA) s += a;
				if (useB)
				{
					s += " " + opString(add) + " " + bName;
					if (useMod) s += ")";
				}
				if (useA || useB)
				{
					if (useMod) s += " " + opString(mul) + " " + fixed3(mod);
				}
				else s += fixed3(mod);
				if (0 < round2) s += ")";
				if (0 < sign2) s += ")";
				if (closeRound) s += ")";
				if (closeSign) s += ")";
			}
			_formula->setString(s);
			GameToolbox::limitLabelWidth(_formula, 400.f, 0.8f, 0.f);
		}
	};

	// 0x6039a0
	class SetupItemCompareTriggerPopup : public ItemPopup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 430.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			{
				Label* title = addTitle("Item Compare");
				title->setPosition(title->getPosition() + Vec2(-85.f, 0.f));
			}
			addCloseButton("OK");
			addHelpButton("Help", "Activates <cg>TrueID or FalseID</c> based on comparison of <cy>ItemID1 and ItemID2</c>.\nUse <cl>Item, Timer, Points, Time, or Att</c> to specify type.\n<cp>Mod1 and Mod2</c> are modifiers for the two Item IDs.\nThe first operator button sets interaction between ItemID1 and Mod 1 and similar for the second.\nThe third sets how the two values are compared.\nButton 4/5 can be used to force values positive or negative.\n<cr>Tol</c> allows the result to be off a certain amount.\nClick <co>NA</c> to switch to different rounding functions.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			const Vec2 b(c.x, c.y + 66.f);
			createIDNameInput(itemInputType((int)getValue(0x1dc)), 0x50, "ItemID1", Vec2(c.x - 105.0f, b.y + 42.0f), 0.8f, 6, 0, 0, true);
			radioRow(0, 0x1dc, (int)getValue(0x1dc), c, b.y + 43.f);
			createIDNameInput(itemInputType((int)getValue(0x1dd)), 0x5f, "ItemID2", Vec2(c.x - 105.0f, b.y), 0.8f, 6, 0, 0, true);
			radioRow(100, 0x1dd, (int)getValue(0x1dd), c, b.y - 1.f);
			vc(0x1df, "Mod1:", Vec2(c.x - 105.0f, b.y - 42.0f), 0.8f, false, 1, 0xa, false, -2.0f, 2.0f, 0, 0, 1, 3, false);
			vc(0x1e3, "Mod2:", Vec2(c.x + 105.0f, b.y - 42.0f), 0.8f, false, 1, 0xa, false, -2.0f, 2.0f, 0, 0, 1, 3, false);
			createIDNameInput(1, 0x33, "TrueID", Vec2(c.x - 105.0f, b.y - 84.0f), 0.8f, 6, 0, 0, true);
			createIDNameInput(1, 0x47, "FalseID", Vec2(c.x + 105.0f, b.y - 84.0f), 0.8f, 6, 0, 0, true);
			vc(0x1e4, "Tol+-:", Vec2(c.x - 105.0f, b.y - 126.0f), 0.8f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0, 1, 3, false);
			static const int kTags[7] = {0x1e0, 0x1e1, 0x1e2, 0x242, 0x243, 0x1e5, 0x1e6};
			for (int i = 0; i < 7; i++)
			{
				const Vec2 pos = i < 5 ? b + Vec2((float)i * 42.f + 20.f, -125.f) : Vec2((float)((i % 5) * 0x32) + (c.x + 75.f) + (i == 5 ? 15.f : 36.f), (c.y - 60.f) - 35.f);
				opButton(kTags[i], i < 5 ? 0xf : 0x32, 0.4f, pos);
			}
			addFormula(Vec2(c.x - 80.f, c.y - 95.f), 960.f, 88.f, " ");
			updateFormulaLabel();
			end();
			return true;
		}
		// 0x605160
		void onCustomToggleTriggerValue(int tag) override
		{
			if (tag < 0x65)
			{
				const int v = (int)getValue(0x1dc) != tag ? tag : 0;
				rowToggle(0, 0x1dc, v, 5, 0x50);
			}
			else
			{
				const int n = tag - 100;
				const int v = (int)getValue(0x1dd) != n ? n : 0;
				rowToggle(100, 0x1dd, v, 5, 0x5f);
			}
			updateFormulaLabel();
		}
		// 0x605dc0
		void onValueChanged(int tag, float) override
		{
			if (tag == 0x50 || tag == 0x5f || tag == 0x1df || tag == 0x1e3) updateFormulaLabel();
		}

	protected:
		bool limitOps() const override { return false; }
		std::string opText(int value, int tag) override { return tag == 0x1e2 ? compareString(value) : ItemPopup::opText(value, tag); }
		// 0x604d50
		void onOpButton(int tag, ButtonSprite* sprite) override
		{
			int v = (int)getValue(tag) + 1;
			if (tag == 0x1e2) { if (5 < v) v = 0; }
			else
			{
				if ((unsigned)(tag - 0x1e5) < 2u) { if (3 < v) v = 0; }
				else if ((unsigned)(tag - 0x242) < 2u) { if (2 < v) v = 0; }
				else if (4 < v) v = 0;
				if ((unsigned)(tag - 0x1e0) < 2u && v < 1) v = 1;
			}
			updateValue(tag, (float)v);
			updateOpButton(sprite, v, tag);
			updateFormulaLabel();
		}

	private:
		// 0x6053a0
		void updateFormulaLabel()
		{
			const int id1 = (int)getValue(0x50), id2 = (int)getValue(0x5f);
			const int type1 = std::max((int)getValue(0x1dc), 1), type2 = (int)getValue(0x1dd);
			const int op1 = (int)getValue(0x1e0) < 1 ? 3 : (int)getValue(0x1e0), op2 = (int)getValue(0x1e1) < 1 ? 3 : (int)getValue(0x1e1);
			const int compare = (int)getValue(0x1e2);
			const int round1 = (int)getValue(0x1e5), round2 = (int)getValue(0x1e6), sign1 = (int)getValue(0x242), sign2 = (int)getValue(0x243);
			const bool useB = !(type2 == 0 || (id2 < 1 && 2u < (unsigned)(type2 - 3)));
			const float m1 = getValue(0x1df), m2 = getValue(0x1e3);
			std::string s;
			if (0 < sign1) s += signName(sign1) + "(";
			if (0 < round1) s += roundName(round1) + "(";
			s += itemName(type1, id1);
			if ((m1 != 1.f || 1u < (unsigned)(op1 - 3)) && (m1 != 0.f || 1u < (unsigned)(op1 - 1))) s += " " + opString(op1) + " " + fixed3(m1);
			if (0 < round1) s += ")";
			if (0 < sign1) s += ")";
			s += " " + compareString(compare) + " ";
			if (0 < sign2) s += signName(sign2) + "(";
			if (0 < round2) s += roundName(round2) + "(";
			if (useB)
			{
				s += itemName(type2, id2);
				if (!((m2 == 1.f && (unsigned)(op2 - 3) < 2u) || (m2 == 0.f && (unsigned)(op2 - 1) < 2u))) s += " " + opString(op2) + " " + fixed3(m2);
			}
			else s += fixed3(m2);
			if (0 < round2) s += ")";
			if (0 < sign2) s += ")";
			_formula->setString(s);
			GameToolbox::limitLabelWidth(_formula, 230.f, 0.7f, 0.f);
		}
	};

	// 0x5f5b10
	class SetupStaticCameraPopup : public Popup
	{
	public:
		bool init(EdObj* obj, const std::vector<EdObj*>& objs)
		{
			if (!initTrigger(obj, objs, 420.0f, 310.0f, 1, 0.f)) return false;
			const Vec2 c = centre();
			begin();
			addTitle("Setup Static Camera");
			addCloseButton("OK");
			addHelpButton("Help", "Makes the camera <cg>static</c> around a target object.\n<cy>Follow</c> makes the camera change according to the object's movement.\n<cl>Smooth Velocity</c> makes the transition to the target adapt to current camera velocity. Recommended no easing.\n<cp>Duration</c> is how long the camera takes to change to the target object.\nUse another trigger with <cr>Exit Static</c> to stop.", 1.0f);
			createMultiTriggerItemsDefaultHorizontal();
			createToggleValueControl(0x6e, "Exit\nStatic", Vec2(c.x + (_width * 0.5f - 80.0f), c.y + (_height * 0.5f - 20.0f)), false, 0, 0, 1.0f);
			createToggleValueControl(0x1d1, "Exit\nInstant", Vec2(c.x + (_width * 0.5f - 80.0f), c.y + (_height * 0.5f - 50.0f)), false, 0, 0, 1.0f);
			createIDNameInput(1, 0x47, "Target Group ID:", c + Vec2(-100.0f, 80.0f), 0.75f, 6, 0, 0, false);
			const int only = (int)getValue(0x65);
			createCustomToggleValueControl(1, only == 1, false, "X\nOnly", c + Vec2(40.0f, 80.0f), false, 0, 0);
			createCustomToggleValueControl(2, only == 2, false, "Y\nOnly", c + Vec2(130.0f, 80.0f), false, 0, 0);
			createToggleValueControl(0xd4, "Follow", c + Vec2(-130.0f, 30.0f), false, 0, 0, 1.0f);
			vc(0xd5, "Easing:", c + Vec2(95.0f, 30.0f), 0.75f, false, 1, 0xa, false, 0.0f, 50.0f, 0, 0xd4, 1, 1, false);
			createToggleValueControl(0x1c5, "Smooth\nVelocity", c + Vec2(-130.0f, -10.0f), false, 0, 0, 1.0f);
			vc(0x1c6, "Modifier:", c + Vec2(95.0f, -10.0f), 0.75f, false, 1, 0xa, false, 0.0f, 1.0f, 0, 0x1c5, 1, 2, false);
			vc(0xa, "Duration:", c + Vec2(-100.0f, -60.0f), 0.75f, false, 1, 0xa, false, 0.0f, 10.0f, 0, 0, 0, 2, false);
			createEasingControls(c + Vec2(105.0f, -60.0f), 0.8f, 0, 0);
			updateState();
			end();
			return true;
		}
		void onValueChanged(int tag, float) override { if (tag == 0xd4 || tag == 0x1c5) updateState(); }   // 0x5f6550
		// 0x5d7960
		void onCustomToggleTriggerValue(int tag) override
		{
			const int v = (int)getValue(0x65) != tag ? tag : 0;
			if (auto* t = customToggle(1)) t->toggle(v == 1);
			if (auto* t = customToggle(2)) t->toggle(v == 2);
			updateValue(0x65, (float)v);
		}

	private:
		// 0x5f6570
		void updateState()
		{
			toggleGroup(0xd4, getValue(0xd4) != 0.f);
			toggleGroup(0x1c5, getValue(0x1c5) != 0.f);
		}
	};
}

bool showTriggerPopup7(EdObj* obj, const std::vector<EdObj*>& objs, int id)
{
	switch (id)
	{
	case 0xe23: return run(new SetupItemEditTriggerPopup(), obj, objs);
	case 0xe24: return run(new SetupItemCompareTriggerPopup(), obj, objs);
	case 0x77a: return run(new SetupStaticCameraPopup(), obj, objs);
	}
	return false;
}
