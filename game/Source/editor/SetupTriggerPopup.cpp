// GD 2.2091's SetupTriggerPopup: see SetupTriggerPopup.h
#include "SetupTriggerPopup.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "Slider.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "GameManager.h"
#include "GDObjectCode.h"
#include "InfoAlertButton.h"
#include "EditorUI.h"
#include "LevelEditorLayer.h"
#include "editor/ConfigureValuePopup.h"
#include "axmol/2d/SpriteFrameCache.h"

using namespace ax;

namespace
{
#include "SetupTriggerValues.gen.inc"
	constexpr float kNoValue = -99999.f;      // DAT_1408360cc
	constexpr float kMixedValue = -99998.f;   // DAT_1408360c8

	// GameToolbox::easeToText (0x72c70)
	std::string easeToText(int e)
	{
		switch (e)
		{
		case 0: return "None";
		case 1: return "Ease In Out";
		case 2: return "Ease In";
		case 3: return "Ease Out";
		case 4: return "Elastic In Out";
		case 5: return "Elastic In";
		case 6: return "Elastic Out";
		case 7: return "Bounce In Out";
		case 8: return "Bounce In";
		case 9: return "Bounce Out";
		case 10: return "Exponential In Out";
		case 11: return "Exponential In";
		case 12: return "Exponential Out";
		case 13: return "Sine In Out";
		case 14: return "Sine In";
		case 15: return "Sine Out";
		case 16: return "Back In Out";
		case 17: return "Back In";
		case 18: return "Back Out";
		}
		return "None";
	}
}

std::vector<EditorObjectEntry*> SetupTriggerPopup::targets() const
{
	if (_gameObject) return {_gameObject};
	return _gameObjects;
}

bool SetupTriggerPopup::initTrigger(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, float width, float height, int background, float yOffset)
{
	if (obj) _gameObject = obj;
	else _gameObjects = objs;
	return initPopup(width, height, background, yOffset);
}

// 0x60c860
void SetupTriggerPopup::determineStartValues()
{
	const auto list = targets();
	if (list.empty()) return;
	_touchTriggered = true;
	_spawnTriggered = true;
	_multiTrigger = true;
	_allTriggers = true;
	for (EditorObjectEntry* o : list)
	{
		const gdobj::GDObj& g = *o->gd;
		if (g.f<int>(0x4e8) != 1)
		{
			_allTriggers = false;
			return;
		}
		if (!g.f<bool>(0x5d0)) _touchTriggered = false;
		if (!g.f<bool>(0x5d1)) _spawnTriggered = false;
		if (!g.f<bool>(0x690)) _multiTrigger = false;
	}
}

// 0x60c960
void SetupTriggerPopup::updateEditorLabel()
{
	auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
	if (!ed) return;
	for (EditorObjectEntry* o : targets()) ed->updateObjectLabel(*o);
}

void SetupTriggerPopup::nudgeIDTitle(int tag, Vec2 by)
{
	if (auto it = _idTitles.find(tag); it != _idTitles.end()) it->second->setPosition(it->second->getPosition() + by);
}

void SetupTriggerPopup::nudgeIDArrows(int tag, float dx)
{
	auto it = _idArrows.find(tag);
	if (it == _idArrows.end()) return;
	it->second.first->setPosition(it->second.first->getPosition() + Vec2(dx, 0.f));
	it->second.second->setPosition(it->second.second->getPosition() + Vec2(-dx, 0.f));
}

// IDNameInput::setType 0x3c8900 -> 0x3c7350: usable with a type, (165, 165, 165) without
void SetupTriggerPopup::setIDInputType(int tag, int type)
{
	_idTypes[tag] = type;
	auto it = _idButtons.find(tag);
	if (it == _idButtons.end()) return;
	for (MenuItemSpriteExtra* b : {it->second.first, it->second.second})
	{
		b->setEnabled(type != 0);
		b->m_pSprite->setColor(type != 0 ? Color32(255, 255, 255, 255) : Color32(0xa5, 0xa5, 0xa5, 255));
	}
}

// 0x3f7d10 .. 0x3f96c0, the rules of IDNameInput::onNext. What a type reserves through the level's ID names
// (FUN_14040dba0(settings, type)) is not here: OpenDash does not keep the names yet.
int SetupTriggerPopup::nextFreeID(int type) const
{
	auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
	if (!ed) return 0;
	if (type == 1) return ed->_editorUI->nextFreeGroupID({});
	std::set<int> taken;
	for (EditorObjectEntry* e : ed->objects())
	{
		const gdobj::GDObj& o = *e->gd;
		const int id = o.id();
		const bool trigger = o.f<int>(0x4e8) == 1;
		switch (type)
		{
		case 2:
			if (trigger && ((e->objectType() == 0x1e && o.f<uint8_t>(0x6a8)) || id == 0x719)) taken.insert(o.f<int>(0x6a0));
			break;
		case 3:
			if (trigger && id == 0x718) taken.insert(o.f<int>(0x6a0));
			break;
		case 4:
			if (trigger && (id == 0xe1e || id == 0xe1f || id == 0xe21)) taken.insert(o.f<int>(0x6a0));
			break;
		case 5:
			if (o.f<int>(0x3a8) == 0x2d) taken.insert(o.f<int>(0x7d8));
			break;
		case 6:
			if (trigger && 0 < o.f<int>(0x698)) taken.insert(o.f<int>(0x698));
			break;
		case 7:
			if (id == 0xb57) taken.insert(o.f<int>(0x748));
			break;
		case 8:
			taken.insert((int)o.f<short>(0x3fc));
			if (o.f<int>(0x3a8) == 0x2d) taken.insert(o.f<int>(0x800));
			break;
		}
	}
	const int limit = type == 8 ? 100 : 1000;
	int id = 1;
	while (taken.count(id) && id + 1 <= limit) id++;
	return id;
}

GDTextInput* SetupTriggerPopup::createIDNameInput(int type, int tag, const std::string& label, Vec2 pos, float S, int numberChars, int group, int page, bool wide)
{
	(void)numberChars;   // (+0x2b0: only the name autocomplete reads it)
	if (wide && !label.empty()) pos.x -= S * 25.f;
	_idTypes[tag] = type;
	std::vector<Node*> made;
	const float boxW = 70.f;
	Label* title = nullptr;
	if (!label.empty())
	{
		title = Label::createWithBMFont(GameToolbox::getTextureString(wide ? "chatFont.fnt" : "goldFont.fnt"), label);
		title->setScale(wide ? S : S * 0.7f);
		title->setAnchorPoint(wide ? Vec2(0.f, 0.5f) : Vec2(0.5f, 0.f));
		title->setPosition(pos + (wide ? Vec2(S * 90.f, 0.f) : Vec2(0.f, S * 25.f)));
		_mainLayer->addChild(title);
		_idTitles[tag] = title;
	}
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
	box->setOpacity(100);
	box->setContentSize({boxW, 30.f});
	box->setScale(S);
	box->setPosition(pos);
	_mainLayer->addChild(box, -1);
	auto input = GDTextInput::create((boxW - 10.f) * S, S * 40.f, "Num", "bigFont.fnt");
	input->setPosition(pos);
	input->setMaxLabelScale(S * 0.6f);
	input->setMaxLabelWidth((boxW - 20.f) * S);
	input->setCharLimit(0x18);
	input->setClearZeroOnFocus(true);   // IDNameInput::init: input +0x1a8 = 1
	input->setAllowedChars("0123456789 abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.");
	input->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
	input->setLabelPlaceholderScale(0.4f);
	input->setTag(tag);
	input->onClosed = [this, tag](GDTextInput*) { onText(tag); };
	input->onTextChanged = [this, tag](GDTextInput*) { onText(tag); };
	_mainLayer->addChild(input, 0x14);
	_inputs[tag] = input;

	const float arrowOff = wide ? 70.f : 74.f, sideOff = wide ? 40.f : 42.f;
	const Vec2 pad = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(pos));
	auto button = [&](const char* frame, float scale, float dx, float mult, std::function<void(Node*)> cb) {
		auto* s = Sprite::createWithSpriteFrameName(frame);
		s->setScale(scale);
		auto* b = MenuItemSpriteExtra::create(s, std::move(cb));
		fitItemToScaledSprite(b);
		b->setTag(tag);
		b->setSizeMult(mult);
		_buttonMenu->addChild(b);
		b->setPosition(pad + Vec2(dx * S, 0.f));
		return b;
	};
	// 0x3c8980: the number + the step, not below 0 (a name counts as 0)
	auto step = [this, tag, input](int d) {
		const std::string t = input->getString();
		int v = 0;
		bool number = !t.empty();
		for (size_t i = 0; i < t.size(); i++)
			if (!((i == 0 && t[i] == '-') || (t[i] >= '0' && t[i] <= '9'))) number = false;
		if (number) v = std::atoi(t.c_str());
		char b[16];
		std::snprintf(b, sizeof b, "%i", d + v < 0 ? 0 : d + v);
		input->setString(b);
		onText(tag);
	};
	auto* left = button("edit_leftBtn_001.png", S, -arrowOff, 1.6f, [step](Node*) { step(-1); });
	auto* right = button("edit_rightBtn_001.png", S, arrowOff, 1.6f, [step](Node*) { step(1); });
	_idArrows[tag] = {left, right};
	auto* next = button("GJ_idNextBtn_001.png", S * 1.2f, -sideOff, 1.4f, [this, tag, input](Node*) {
		const int id = nextFreeID(_idTypes[tag]);
		if (0 < id)
		{
			char b[16];
			std::snprintf(b, sizeof b, "%i", id);
			input->setString(b);
			onText(tag);
		}
	});
	// (the search button's IDNameBrowserPopup 0x3c1650 and the name labels are not ported: OpenDash keeps no ID names yet)
	auto* search = button("GJ_idSearchBtn_001.png", S * 1.2f, sideOff, 1.4f, [](Node*) {});
	_idButtons[tag] = {next, search};
	setIDInputType(tag, type);
	// the ID's name under the box: +0x190 its shadow (black, opacity 0x59, z 0x15), +0x188 (120, 255, 120, z 0x16); both empty
	// while the ID has no name (0x3c9770), which is always here
	const Vec2 nameAt = pos + Vec2(0.f, S * -17.f);
	auto nameLabel = [&](Color32 color, Vec2 at, int z) {
		auto* l = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
		l->setScale(S * 0.8f);
		l->setAnchorPoint(Vec2(0.5f, 1.f));
		l->setColor(color);
		l->setPosition(at);
		_mainLayer->addChild(l, z);
		return l;
	};
	auto* nameShadow = nameLabel(Color32(0, 0, 0, 255), nameAt + Vec2(0.6f, -0.6f), 0x15);
	nameShadow->setOpacity(0x59);
	auto* name = nameLabel(Color32(0x78, 0xff, 0x78, 255), nameAt, 0x16);
	made = {box, input, left, right, next, search, name, nameShadow};
	if (title) made.push_back(title);
	if (0 < group)
		for (Node* n : made) groupItems(group).push_back(n);
	for (Node* n : made) pageItems(page).push_back(n);
	return input;
}

// 0x60bd40: ButtonSprite(text, 0x28, 0, goldFont, GJ_button_01, 30, 0.8) -> onClose, in the button menu
void SetupTriggerPopup::addCloseButton(const std::string& text)
{
	auto* sprite = ButtonSprite::create(text, 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto* item = MenuItemSpriteExtra::create(sprite, [this](Node*) { onClose(); });
	_buttonMenu->addChild(item);
}

// 0x60be50: InfoAlertButton at (w / 2 - width / 2 + 18, h / 2 + height / 2 - 18)
void SetupTriggerPopup::addHelpButton(const std::string& title, const std::string& text, float textScale)
{
	auto* b = InfoAlertButton::create(title, text, 1.f, false, 0.f, textScale);
	_buttonMenu->addChild(b);
	const Size win = Director::getInstance()->getVisibleSize();
	b->setPosition(_buttonMenu->convertToNodeSpace(Vec2((win.width * 0.5f - _width * 0.5f) + 18.f, ((win.height * 0.5f + _height * 0.5f) - 18.f) + _yOffset)));
}

// 0x60ea40
Label* SetupTriggerPopup::addInfoLabel(const std::string& text, float scale, Vec2 pos, int group)
{
	auto* label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
	label->setScale(scale);
	_mainLayer->addChild(label, 1);
	label->setPosition(pos);
	pageItems(0).push_back(label);
	if (0 < group) groupItems(group).push_back(label);
	return label;
}

// 0x60eb30 (the callback is the subclass's vtable +0x4a8, onPlus: here onValueChanged's tag)
MenuItemSpriteExtra* SetupTriggerPopup::createPlusButton(int tag, Vec2 pos, float scale, std::string frame, int page, int group)
{
	if (frame.empty()) frame = "GJ_plus2Btn_001.png";
	auto* s = Sprite::createWithSpriteFrameName(frame);
	s->setScale(scale);
	auto* b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onPlusButton(tag); });
	fitItemToScaledSprite(b);
	b->setTag(tag);
	_buttonMenu->addChild(b);
	b->setPosition(_buttonMenu->convertToNodeSpace(pos));
	pageItems(page).push_back(b);
	if (0 < group) groupItems(group).push_back(b);
	return b;
}

// 0x60ec90: the sprite (GJ_plus2Btn by default) at buttonScale, a goldFont label (anchor 0.5, 0) above it, both on page 0
MenuItemSpriteExtra* SetupTriggerPopup::createCustomButton(int tag, const std::string& text, std::string frame, Vec2 pos, float buttonScale, float labelScale)
{
	std::vector<Node*>& page = pageItems(0);
	if (frame.empty()) frame = "GJ_plus2Btn_001.png";
	auto* s = Sprite::createWithSpriteFrameName(frame);
	s->setScale(buttonScale);
	auto* b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { onCustomButton(tag); });
	fitItemToScaledSprite(b);
	b->setTag(tag);
	_buttonMenu->addChild(b);
	b->setPosition(_buttonMenu->convertToNodeSpace(pos));
	page.push_back(b);
	auto* l = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
	_mainLayer->addChild(l);
	page.push_back(l);
	l->setAnchorPoint(Vec2(0.5f, 0.f));
	l->setPosition(pos + Vec2(0.f, s->getContentSize().height * 0.5f * buttonScale + 4.f));
	l->setScale(labelScale);
	return b;
}

// 0x60b3b0: GJ_arrow_01 (flipped on the right) 0.7, tags -1 / 1, size mult 2, at the popup's centre +- offset
void SetupTriggerPopup::createPageButtons(float offset)
{
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 c = _buttonMenu->convertToNodeSpace(Vec2(win.width * 0.5f, win.height * 0.5f + _yOffset));
	auto make = [&](int tag, bool flip) {
		auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
		s->setFlippedX(flip);
		s->setScale(0.7f);
		auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) {
			const int count = (int)_pages.size();
			int p = _page + n->getTag();
			if (p < 0) p += count;
			else if (count - 1 < p) p -= count;
			goToPage(p, false);
		});
		fitItemToScaledSprite(b);
		_buttonMenu->addChild(b);
		b->setTag(tag);
		b->setSizeMult(2.f);
		return b;
	};
	_pageLeft = make(-1, false);
	_pageLeft->setPosition(c + Vec2(-offset, 0.f));
	_pageRight = make(1, true);
	_pageRight->setPosition(c + Vec2(offset, 0.f));
}

// 0x60b770
void SetupTriggerPopup::goToPage(int page, bool hideAll)
{
	if (_pages.empty()) return;
	const int last = (int)_pages.size() - 1;
	if (last <= page) page = last;
	if (page < 0) page = 0;   // (0x60b7c5: the page of a negative argument is 0)
	_page = page;
	_hideAll = hideAll;
	for (int i = 0; i < (int)_pages.size(); i++)
		for (Node* n : _pages[i])
			if (!_keepHidden.count(n)) n->setVisible(i == page && !hideAll);
	if (_pageLeft) _pageLeft->setVisible(!hideAll);
	if (_pageRight) _pageRight->setVisible(!hideAll);
	// 0x60bae0: a page does not show what a hidden group holds
	for (int g = 0; g < (int)_groups.size(); g++)
		if (g < (int)_groupOff.size() && _groupOff[g])
			for (Node* n : _groups[g])
				if (n->isVisible()) n->setVisible(false);
	onPageChanged();
}

void SetupTriggerPopup::showPage(int page) { goToPage(page, false); }

std::vector<Node*>& SetupTriggerPopup::groupItems(int group)
{
	if ((int)_groups.size() <= group)
	{
		_groups.resize(group + 1);
		_groupOff.resize(group + 1, false);
	}
	return _groups[group];
}

// 0x60b9f0: the array's tag keeps the state (read by 0x60bae0)
void SetupTriggerPopup::toggleGroup(int group, bool visible)
{
	auto& items = groupItems(group);
	_groupOff[group] = !visible;
	for (Node* n : items)
		if (!_keepHidden.count(n)) n->setVisible(visible);
}

// 0x60c530: Touch Trigger, Spawn Trigger (bigFont 0.7 / 0.35 / 110), Multi Trigger when the spawn toggle is on
void SetupTriggerPopup::createMultiTriggerItems(Vec2 touch, Vec2 spawn, Vec2 multi)
{
	Label* l = nullptr;
	_touchToggle = createToggleButton("Touch\nTrigger", [this](MenuItemToggler*) { onTouchTriggered(); }, _touchTriggered, _buttonMenu, touch, _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &l);
	_spawnToggle = createToggleButton("Spawn\nTrigger", [this](MenuItemToggler*) { onSpawnedByTrigger(); }, _spawnTriggered, _buttonMenu, spawn, _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &l);
	Label* ml = nullptr;
	auto* mt = createToggleButton("Multi\nTrigger", [this](MenuItemToggler*) { onMultiTrigger(); }, _multiTrigger, _buttonMenu, multi, _mainLayer, 0.7f, 0.35f, 110.f, Vec2(8.f, 0.f), "bigFont.fnt", false, &ml);
	_multiItems.push_back(mt);
	if (ml) _multiItems.push_back(ml);
	updateMultiTriggerBtn();
}

void SetupTriggerPopup::createMultiTriggerItemsDefault()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const float x = (win.width * 0.5f - _width * 0.5f) + 20.f, y = (win.height * 0.5f - _height * 0.5f) + 20.f + _yOffset;
	const Vec2 a(x, y);
	createMultiTriggerItems(a + Vec2(0.f, 30.f), a, Vec2((win.width * 0.5f + _width * 0.5f) - 72.f, y));
}
void SetupTriggerPopup::createMultiTriggerItemsCorner()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 a((win.width * 0.5f - _width * 0.5f) + 20.f, (win.height * 0.5f - _height * 0.5f) + 20.f + _yOffset);
	createMultiTriggerItems(a + Vec2(0.f, 30.f), a, a + Vec2(90.f, 0.f));
}
void SetupTriggerPopup::createMultiTriggerItemsDefaultVertical()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 a((win.width * 0.5f - _width * 0.5f) + 20.f, (win.height * 0.5f - _height * 0.5f) + 20.f + _yOffset);
	createMultiTriggerItems(a + Vec2(0.f, 30.f), a, a + Vec2(0.f, 60.f));
}
void SetupTriggerPopup::createMultiTriggerItemsDefaultHorizontal()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const float x = (win.width * 0.5f - _width * 0.5f) + 20.f, y = (win.height * 0.5f - _height * 0.5f) + 20.f + _yOffset;
	const Vec2 a(x, y);
	createMultiTriggerItems(a + Vec2(90.f, 0.f), a, Vec2((win.width * 0.5f + _width * 0.5f) - 72.f, y));
}

void SetupTriggerPopup::onTouchTriggered()
{
	const bool was = _touchTriggered;
	_touchTriggered = !was;
	if (!was)
	{
		_spawnTriggered = false;
		updateSpawnedByTrigger();
		_spawnToggle->toggle(_spawnTriggered);
	}
	updateTouchTriggered();
}
void SetupTriggerPopup::updateTouchTriggered()
{
	for (EditorObjectEntry* o : targets()) o->gd->f<bool>(0x5d0) = _touchTriggered;
	updateMultiTriggerBtn();
}
void SetupTriggerPopup::onSpawnedByTrigger()
{
	const bool was = _spawnTriggered;
	_spawnTriggered = !was;
	if (!was)
	{
		_touchTriggered = false;
		updateTouchTriggered();
		_touchToggle->toggle(_touchTriggered);
	}
	updateSpawnedByTrigger();
}
void SetupTriggerPopup::updateSpawnedByTrigger()
{
	for (EditorObjectEntry* o : targets()) o->gd->f<bool>(0x5d1) = _spawnTriggered;
	updateMultiTriggerBtn();
}
void SetupTriggerPopup::updateMultiTriggerBtn()
{
	for (Node* n : _multiItems) n->setVisible(_spawnTriggered || _touchTriggered);
}
void SetupTriggerPopup::onMultiTrigger()
{
	_multiTrigger = !_multiTrigger;
	for (EditorObjectEntry* o : targets()) o->gd->f<bool>(0x690) = _multiTrigger;
}

// 0x613b40
void SetupTriggerPopup::createEasingControls(Vec2 pos, float scale, int page, int group, bool optionsButton)
{
	auto& pg = pageItems(0);
	(void)page;
	auto keep = [&](Node* n) {
		if (0 < group) groupItems(group).push_back(n);
		pg.push_back(n);
	};
	_easeScale = scale;
	const float sprScale = scale * 0.7f;
	auto* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Easing");
	title->setPosition(pos);
	_mainLayer->addChild(title);
	const float big = scale * 0.8f;
	title->setScale(big);
	keep(title);
	if (optionsButton) addEaseOptionsButton(title, scale, 0x1e, 0x55, 0, group);
	_easeLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_mainLayer->addChild(_easeLabel);
	_easeLabel->setPosition(title->getPosition() + Vec2(0.f, scale * -30.f));
	_easeLabel->setScale(sprScale);
	keep(_easeLabel);
	const float arrowOff = scale * 100.f;
	auto* rateBg = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
	rateBg->setColor(Color32(0, 0, 0, 255));   // (DAT_1407046a4)
	rateBg->setOpacity(100);
	const float rateY = scale * 0.4f, labelScale = scale * 0.3f;
	_easeRateLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "0");
	rateBg->addChild(_easeRateLabel);
	_easeRateLabel->setScaleX(labelScale / big);
	_easeRateLabel->setScaleY(labelScale / rateY);
	_easeRateLabel->setPosition(rateBg->convertToNodeSpace(Vec2(0.f, 0.f)) + Vec2(1.f, 1.5f));
	rateBg->setScaleX(big);
	rateBg->setScaleY(rateY);
	_easeRateBtn = MenuItemSpriteExtra::create(rateBg, [this](Node*) { onEaseRate(); });
	fitItemToScaledSprite(_easeRateBtn);
	_buttonMenu->addChild(_easeRateBtn);
	_easeRateBtn->setPosition(_buttonMenu->convertToNodeSpace(title->getPosition() + Vec2(scale * 55.f, scale * -2.f)));
	_easeRateBtn->setSizeMult(1.2f);
	keep(_easeRateBtn);
	auto arrow = [&](bool flip, float dx, int tag) {
		auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
		s->setFlippedX(flip);
		s->setScale(sprScale);
		auto* b = MenuItemSpriteExtra::create(s, [this](Node* n) { onEase(n->getTag() == 1 ? 1 : -1); });
		fitItemToScaledSprite(b);
		_buttonMenu->addChild(b);
		b->setPosition(_buttonMenu->convertToNodeSpace(_easeLabel->getPosition() + Vec2(dx, 0.f)));
		b->setSizeMult(1.4f);
		b->setTag(tag);
		keep(b);
	};
	arrow(true, arrowOff, 1);
	arrow(false, -arrowOff, 0);
	_easing = -99999;
	_easingRate = kNoValue;
	bool first = true;
	for (EditorObjectEntry* o : targets())
	{
		const int e = o->gd->f<int>(0x5e8);
		const float r = o->gd->f<float>(0x5ec);
		if (first)
		{
			_easing = e;
			_easingRate = r;
			first = false;
			continue;
		}
		if (_easing != e) _easing = -99998;
		if (_easingRate != r) _easingRate = kMixedValue;
	}
	updateEaseLabel();
	updateEaseRateLabel();
	toggleEaseRateVisibility();
}

// FUN_140614a00: the options button left of an easing's title
void SetupTriggerPopup::addEaseOptionsButton(Label* title, float scale, int typeTag, int rateTag, int page, int group)
{
	auto* s = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
	s->setScale(scale * 0.45f);
	auto* b = MenuItemSpriteExtra::create(s, [this, typeTag, rateTag](Node*) { onEaseSelect(typeTag, rateTag); });
	fitItemToScaledSprite(b);
	_buttonMenu->addChild(b);
	b->setPosition(_buttonMenu->convertToNodeSpace(title->getPosition() + Vec2(-(title->getContentSize().width * 0.5f + 8.f) * scale, scale * -2.f)));
	b->setSizeMult(1.2f);
	b->setTag(typeTag);
	pageItems(page).push_back(b);
	if (0 < group) groupItems(group).push_back(b);
}

// 0x614df0
void SetupTriggerPopup::createCustomEasingControls(const std::string& text, Vec2 pos, float scale, int typeTag, int rateTag, int page, int group)
{
	(void)page;
	auto keep = [&](Node* n) {
		pageItems(0).push_back(n);
		if (0 < group) groupItems(group).push_back(n);
	};
	_customEaseTags[typeTag] = rateTag;
	_customEaseTags[rateTag] = typeTag;
	_customEaseScales[typeTag] = scale;
	const float sprScale = scale * 0.7f;
	auto* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), text);
	title->setPosition(pos);
	_mainLayer->addChild(title);
	keep(title);
	const float big = scale * 0.8f;
	title->setScale(big);
	auto* label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_mainLayer->addChild(label);
	keep(label);
	label->setPosition(title->getPosition() + Vec2(0.f, scale * -30.f));
	label->setScale(sprScale);
	_customEaseLabels[typeTag] = label;
	auto* rateBg = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
	rateBg->setColor(Color32(0, 0, 0, 255));
	rateBg->setOpacity(100);
	keep(rateBg);
	const float rateY = scale * 0.4f;
	auto* rateLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "0");
	rateBg->addChild(rateLabel);
	rateLabel->setScaleX((scale * 0.3f) / big);
	rateLabel->setScaleY((scale * 0.3f) / rateY);
	keep(rateLabel);
	rateLabel->setPosition(rateBg->convertToNodeSpace(Vec2(0.f, 0.f)) + Vec2(1.f, 1.5f));
	_customEaseLabels[rateTag] = rateLabel;
	rateBg->setScaleX(big);
	rateBg->setScaleY(rateY);
	auto* rateBtn = MenuItemSpriteExtra::create(rateBg, [this, rateTag](Node*) {
		showConfigureValuePopup("Easing Rate", getValue(rateTag), 0.1f, 4.f, 0, "", rateTag, [this](int tag, float v) { valuePopupClosed(tag, v); });
	});
	fitItemToScaledSprite(rateBtn);
	_buttonMenu->addChild(rateBtn);
	rateBtn->setPosition(_buttonMenu->convertToNodeSpace(title->getPosition() + Vec2((title->getContentSize().width * 0.5f + 10.f) * scale, scale * -2.f)));
	rateBtn->setSizeMult(1.2f);
	rateBtn->setTag(rateTag);
	_customEaseButtons[rateTag] = rateBtn;
	keep(rateBtn);
	auto arrow = [&](bool up) {
		auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
		if (up) s->setFlippedX(true);
		s->setScale(sprScale);
		auto* b = MenuItemSpriteExtra::create(s, [this, typeTag, up](Node*) { onCustomEaseArrow(typeTag, up); });
		fitItemToScaledSprite(b);
		_buttonMenu->addChild(b);
		b->setPosition(_buttonMenu->convertToNodeSpace(label->getPosition() + Vec2(up ? scale * 100.f : -(scale * 100.f), 0.f)));
		b->setSizeMult(1.4f);
		b->setTag(typeTag);
		keep(b);
	};
	arrow(true);
	arrow(false);
	addEaseOptionsButton(title, scale, typeTag, rateTag, 0, group);
	updateCustomEaseLabel(typeTag, (int)getValue(typeTag));
	updateCustomEaseRateLabel(rateTag, getValue(rateTag));
	toggleCustomEaseRateVisibility(typeTag, rateTag);
}

void SetupTriggerPopup::updateCustomEaseLabel(int typeTag, int easing)
{
	auto it = _customEaseLabels.find(typeTag);
	if (it == _customEaseLabels.end()) return;
	it->second->setString(easing == -99999 ? "Mixed" : easeToText(easing));
	const float s = _customEaseScales.count(typeTag) ? _customEaseScales[typeTag] : 1.f;
	GameToolbox::limitLabelWidth(it->second, s * 150.f, s * 0.7f, 0.f);
}

void SetupTriggerPopup::updateCustomEaseRateLabel(int rateTag, float rate)
{
	auto it = _customEaseLabels.find(rateTag);
	if (it == _customEaseLabels.end()) return;
	char b[32];
	std::snprintf(b, sizeof b, "%.02f", (double)rate);
	it->second->setString(b);
}

void SetupTriggerPopup::toggleCustomEaseRateVisibility(int typeTag, int rateTag)
{
	auto rated = [](int e) { return 1 <= e && e <= 6; };
	bool on = rated((int)getValue(typeTag));
	if (!on && !_gameObjects.empty())
	{
		on = true;
		for (EditorObjectEntry* o : _gameObjects)
			if (!rated((int)getTriggerValueTable(*o->gd, typeTag))) { on = false; break; }
	}
	auto it = _customEaseButtons.find(rateTag);
	if (it == _customEaseButtons.end()) return;
	it->second->setVisible(on);
	if (on) _keepHidden.erase(it->second);
	else _keepHidden.insert(it->second);
}

void SetupTriggerPopup::onCustomEaseArrow(int typeTag, bool up)
{
	int e = (up ? 1 : -1) + (int)getValue(typeTag);
	if (e < 0) e = 0;
	if (0x12 < e) e = 0x12;
	valueChanged(typeTag, (float)e);
	updateCustomEaseLabel(typeTag, e);
	if (auto it = _customEaseTags.find(typeTag); it != _customEaseTags.end()) toggleCustomEaseRateVisibility(typeTag, it->second);
}

// EasingSelectPopup FUN_140175e10 (400 x 310): the 19 easings with a square running each, Duration (or Preview: the owner has no such
// input) and Ease Rate. Grid at (cx - 138, cy + 155 - 42), 92 x 45.
class EasingSelectPopup : public SetupTriggerPopup
{
public:
	bool init(SetupTriggerPopup* owner, int durationTag, int easeTag, int rateTag)
	{
		if (!initTrigger(owner->_gameObject, owner->_gameObjects, 400.f, 310.f, 1, 0.f)) return false;
		_owner = owner;
		_durationTag2 = durationTag;
		_easeTag = easeTag;
		_rateTag = rateTag;
		_previewOnly = owner->inputNode(durationTag) == nullptr;
		_disableTextDelegate = true;
		determineStartValues();
		const Size win = Director::getInstance()->getVisibleSize();
		const float cx = win.width * 0.5f, cy = win.height * 0.5f;
		const Vec2 base(cx - 138.f, (cy + 155.f) - 42.f);
		for (int i = 0; i < 0x13; i++)
		{
			const Vec2 at(base.x + (float)((i & 3) * 0x5c), base.y - (float)((i >> 2) * 0x2d));
			auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square04_001.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			bg->setColor(Color32(0, 0, 0, 255));
			bg->setContentSize({328.f, 112.f});
			bg->setScale(0.25f);
			auto* item = MenuItemSpriteExtra::create(bg, [this](Node* n) { onEaseButton(n->getTag()); });
			fitItemToScaledSprite(item);
			item->setTag(i);
			item->setPosition(_buttonMenu->convertToNodeSpace(at));
			_buttonMenu->addChild(item);
			auto* label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), easeToText(i));
			label->setScale(0.32f);
			GameToolbox::limitLabelWidth(label, 78.f, 0.32f, 0.1f);
			label->setPosition(Vec2(at.x, at.y + 14.f + 8.f));
			_mainLayer->addChild(label);
			auto* square = Sprite::createWithSpriteFrameName("square_01_001.png");
			square->setScale(0.35f);
			square->setPosition(Vec2(11.f, 14.f));
			item->addChild(square, 2);
			_backs.push_back(bg);
			_labels.push_back(label);
			_squares.push_back(square);
		}
		auto* updateSprite = Sprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
		updateSprite->setScale(0.65f);
		auto* update = MenuItemSpriteExtra::create(updateSprite, [this](Node*) { _time = 0.f; });
		fitItemToScaledSprite(update);
		update->setSizeMult(1.3f);
		_buttonMenu->addChild(update);
		update->setPosition(_buttonMenu->convertToNodeSpace(Vec2(base.x + 276.f, base.y - 180.f)));
		addCloseButton("OK");
		updateSelection();
		const float y = (cy - 155.f) + 45.f;
		ValueControl d;
		d.tag = durationTag;
		d.label = _previewOnly ? "Preview:" : "Duration:";
		d.position = Vec2(cx - 110.f, y);
		d.scale = 0.7f;
		d.type = 1;
		d.maxChars = 6;
		d.arrows = false;
		d.minValue = 0.f;
		d.maxValue = 10.f;
		d.decimals = 2;
		createValueControl(d);
		ValueControl r;
		r.tag = rateTag;
		r.label = "Ease Rate:";
		r.position = Vec2(cx + 110.f, y);
		r.scale = 0.7f;
		r.type = 1;
		r.maxChars = 4;
		r.arrows = false;
		r.minValue = 0.1f;
		r.maxValue = 4.f;
		r.decimals = 2;
		createValueControl(r);
		updateDefaultTriggerValues();
		_disableTextDelegate = false;
		if (_previewOnly) updateValue(durationTag, 1.f);
		updateRateColor();
		scheduleUpdate();
		return true;
	}

	void update(float dt) override
	{
		float dur = getValue(_durationTag2);
		if (dur < 0.1f) dur = 0.1f;
		float rate = getValue(_rateTag);
		if (rate < 0.1f) rate = 2.f;
		const float moveEnd = dur + 0.5f;
		float t = _time + dt;
		_time = t;
		if (moveEnd + 0.45000002f <= t)
		{
			t -= moveEnd + 0.45000002f;
			_time = t;
		}
		if (t < 0.f)
		{
			_time = 0.f;
			t = 0.f;
		}
		for (int i = 0; i < (int)_squares.size(); i++)
		{
			Sprite* s = _squares[i];
			const float r = (unsigned)(i - 1) <= 5u ? rate : 2.f;
			const float x0 = _backs[i]->getScaleY() * _backs[i]->getContentSize().width * 0.5f - 30.f;
			float x = x0;
			int opacity = 0xff;
			if (t < 0.3f) opacity = (int)((t / 0.3f) * 255.f);
			else if (t < 0.5f) x = x0;
			else if (t < moveEnd)
				x = (PlayLayer::gdEasedValue(std::clamp((t - 0.5f) / dur, 0.f, 1.f), i, r) * 2.f) * 30.f + x0;
			else
			{
				x = (PlayLayer::gdEasedValue(1.f, i, r) * 2.f) * 30.f + x0;
				if (moveEnd + 0.05f <= t) opacity = (int)((1.f - std::min(((t - 0.5f) - dur - 0.05f) / 0.4f, 1.f)) * 255.f);
			}
			s->setPositionX(x);
			s->setOpacity((uint8_t)opacity);
		}
	}

	void onClose() override
	{
		unscheduleUpdate();
		SetupTriggerPopup::onClose();
	}

protected:
	// FUN_1401769a0
	void onValueChanged(int tag, float value) override
	{
		if (tag == _durationTag2)
		{
			_time = 0.f;
			if (!_previewOnly)
			{
				_owner->updateValueControls(tag, value);
				_owner->valueChanged(tag, value);
			}
		}
		else if (tag == _rateTag)
		{
			_owner->valueChanged(tag, value);
			if (tag == 0x55)
			{
				_owner->_easingRate = value;
				_owner->updateEaseRateLabel();
			}
			else _owner->updateCustomEaseRateLabel(tag, value);
		}
	}

private:
	// FUN_140176650
	void updateSelection()
	{
		const int cur = _easeTag == 0x1e ? _owner->_easing : (int)_owner->getValue(_easeTag);
		for (int i = 0; i < (int)_backs.size(); i++)
		{
			_backs[i]->setOpacity(i == cur ? 0x7d : 0x41);
			_labels[i]->setColor(i == cur ? Color32(0x60, 0xff, 0x60, 255) : Color32(255, 255, 255, 255));
		}
	}
	// FUN_140176840: the rate's controls are dim for the easings without one
	void updateRateColor()
	{
		const int cur = _easeTag == 0x1e ? _owner->_easing : (int)_owner->getValue(_easeTag);
		const Color32 c = (1 <= cur && cur <= 6) ? Color32(255, 255, 255, 255) : Color32(0xaf, 0xaf, 0xaf, 255);
		if (auto it = _valueLabels.find(_rateTag); it != _valueLabels.end()) it->second->setColor(c);
		if (GDTextInput* i = inputNode(_rateTag)) i->setLabelNormalColor(c);
		if (auto it = _sliders.find(_rateTag); it != _sliders.end())
		{
			if (it->second->_groove) it->second->_groove->setColor(c);
			if (SliderThumb* t = it->second->getThumb())
			{
				t->getNormalImage()->setColor(c);
				if (t->getSelectedImage()) t->getSelectedImage()->setColor(c);
			}
		}
	}
	// FUN_140176790
	void onEaseButton(int e)
	{
		_owner->valueChanged(_easeTag, (float)e);
		if (_easeTag == 0x1e)
		{
			_owner->_easing = e;
			_owner->updateEaseLabel();
			_owner->toggleEaseRateVisibility();
		}
		else
		{
			_owner->updateCustomEaseLabel(_easeTag, e);
			_owner->toggleCustomEaseRateVisibility(_easeTag, _rateTag);
		}
		updateSelection();
		updateRateColor();
	}

	SetupTriggerPopup* _owner = nullptr;   // +1000
	int _durationTag2 = 0;                 // +0x3f0
	int _easeTag = 0;                      // +0x3f4
	int _rateTag = 0;                      // +0x3f8
	bool _previewOnly = false;             // +0x3fc
	float _time = 0.f;                     // +0x400
	std::vector<ui::Scale9Sprite*> _backs; // +0x408
	std::vector<Label*> _labels;           // +0x418
	std::vector<Sprite*> _squares;         // +0x420
};

// FUN_140614ba0
void SetupTriggerPopup::onEaseSelect(int easeTag, int rateTag)
{
	auto* p = new EasingSelectPopup();
	if (!p->init(this, _durationTag, easeTag, rateTag))
	{
		delete p;
		return;
	}
	p->autorelease();
	p->show();
}

// 0x6143c0
void SetupTriggerPopup::updateEaseLabel()
{
	_easeLabel->setString(_easing == -99999 ? "Mixed" : easeToText(_easing));
	GameToolbox::limitLabelWidth(_easeLabel, _easeScale * 150.f, _easeScale * 0.7f, 0.f);
}

// 0x6145a0
void SetupTriggerPopup::updateEaseRateLabel()
{
	if (_easingRate == kNoValue)
	{
		_easeRateLabel->setString("-");
		return;
	}
	char b[32];
	std::snprintf(b, sizeof b, "%.02f", (double)_easingRate);
	_easeRateLabel->setString(b);
}

// 0x6147a0: the rate shows for easings 1..6, on all the objects
void SetupTriggerPopup::toggleEaseRateVisibility()
{
	auto rated = [](int e) { return 1 <= e && e <= 6; };
	bool on = rated(_easing);
	if (!on && !_gameObjects.empty())
	{
		on = true;
		for (EditorObjectEntry* o : _gameObjects)
			if (!rated(o->gd->f<int>(0x5e8))) { on = false; break; }
	}
	_easeRateBtn->setVisible(on);
}

// 0x6148b0
void SetupTriggerPopup::onEase(int delta)
{
	int v = delta + _easing;
	if (v < 0) v = 0;
	else if (0x12 < v) v = 0x12;
	_easing = v;
	valueChanged(0x1e, (float)v);
	updateEaseLabel();
	toggleEaseRateVisibility();
}

// 0x614920: ConfigureValuePopup("Easing Rate", 0.1 .. 4)
void SetupTriggerPopup::onEaseRate()
{
	showConfigureValuePopup("Easing Rate", _easingRate, 0.1f, 4.f, 0, "", 0x55, [this](int tag, float v) { valuePopupClosed(tag, v); });
}

// 0x614d30: "%.02f", 0.1 .. 20
void SetupTriggerPopup::valuePopupClosed(int tag, float value)
{
	char b[32];
	std::snprintf(b, sizeof b, "%.02f", (double)value);
	float v = (float)std::atof(b);
	if (20.f < v) v = 20.f;
	if (v < 0.1f) v = 0.1f;
	if (tag != 0x55)
	{
		valueChanged(tag, v);
		updateCustomEaseRateLabel(tag, v);
		return;
	}
	_easingRate = v;
	valueChanged(0x55, v);
	updateEaseRateLabel();
}

bool SetupTriggerPopup::initPopup(float width, float height, int background, float yOffset)
{
	if (!PopupLayer::init()) return false;
	setOpacity(150);   // FLAlertLayer::init(0x96)
	_noElasticity = true;   // (+0x24c)
	_height = height;
	_yOffset = yOffset;
	_width = width;
	_disableTextDelegate = true;
	const Size win = Director::getInstance()->getVisibleSize();
	char frame[32];
	std::snprintf(frame, sizeof(frame), "GJ_square0%i.png", background);
	const Vec2 at(win.width * 0.5f, win.height * 0.5f + _yOffset);
	auto square = ui::Scale9Sprite::create(GameToolbox::getTextureString(frame), ax::Rect(0.f, 0.f, 80.f, 80.f));
	square->setContentSize({width, height});
	_mainLayer->addChild(square, -2);
	square->setPosition(at);
	square->setTag(1);
	if (background == 7)
	{
		auto frameSq = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square06.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
		frameSq->setContentSize({width, height});
		_mainLayer->addChild(frameSq, -2);
		frameSq->setPosition(at);
		frameSq->setTag(3);
	}
	auto menu = GDMenu::create();
	_buttonMenu = menu;
	_mainLayer->addChild(menu, 10);
	menu->setPosition(Vec2(win.width * 0.5f, (win.height * 0.5f - height * 0.5f) + 24.f + _yOffset));
	return true;
}

Label* SetupTriggerPopup::addTitle(const std::string& title)
{
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), title);
	_mainLayer->addChild(label);
	label->setScale(0.5f);
	const Size win = Director::getInstance()->getVisibleSize();
	label->setPosition(Vec2(win.width * 0.5f, ((_height * 0.5f + win.height * 0.5f) - 14.f) + _yOffset));
	return label;
}

std::vector<Node*>& SetupTriggerPopup::pageItems(int page)
{
	if ((int)_pages.size() <= page) _pages.resize(page + 1);
	return _pages[page];
}

// createValueControlAdvanced 0x60d7d0
std::vector<Node*> SetupTriggerPopup::createValueControl(ValueControl c)
{
	const float S = c.scale;
	c.decimals = (c.type == 2 || c.type == 3) ? 0 : std::min(c.decimals, 4);
	_decimals[c.tag] = c.decimals;
	std::vector<Node*> made;
	auto& page = pageItems(c.page);
	auto keep = [&](Node* n) {
		page.push_back(n);
		if (0 < c.group) groupItems(c.group).push_back(n);
		made.push_back(n);
	};
	if (c.mode == 1) c.position.x -= S * 70.f;
	Vec2 boxAt = c.position + Vec2((c.width * 0.5f + 10.f) * S, 0.f);
	Vec2 labelAt = c.position;
	Vec2 anchor(1.f, 0.5f);
	if (c.arrows || c.labelAbove)
	{
		if (c.mode == 1 && !c.labelAbove)
		{
			labelAt = c.position + Vec2(S * 128.f, 0.f);
			anchor = Vec2(0.f, 0.5f);
		}
		else
		{
			boxAt = c.position;
			labelAt = c.position + Vec2(0.f, S * 25.f);
			anchor = Vec2(0.5f, 0.f);
		}
	}
	float labelScale = c.labelScale;
	if (labelScale <= 0.f) labelScale = S;
	const std::string font = c.mode == 1 ? "chatFont.fnt" : c.font;
	auto label = Label::createWithBMFont(GameToolbox::getTextureString(font), c.label);
	label->setScale((c.mode == 1 ? 1.f : 0.7f) * labelScale);
	label->setPosition(labelAt);
	label->setAnchorPoint(anchor);
	_mainLayer->addChild(label);
	keep(label);
	_valueLabels[c.tag] = label;

	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
	box->setOpacity(100);
	box->setContentSize({c.width, 30.f});
	_mainLayer->addChild(box, -1);
	keep(box);
	box->setPosition(boxAt);
	box->setScale(S);

	const int extra = (c.type == 2 || c.type == 3) ? 0 : c.decimals + 1;
	auto input = GDTextInput::create((c.width - 10.f) * S, S * 40.f, c.placeholder, "bigFont.fnt");
	_mainLayer->addChild(input, 20);
	keep(input);
	input->setPosition(boxAt);
	input->setMaxLabelScale(S * 0.6f);
	input->setMaxLabelWidth((c.width - 20.f) * S);
	input->setCharLimit(extra + c.maxChars);
	input->setAllowedChars(c.type == 2 ? "0123456789-" : c.type == 3 ? "0123456789" : c.type == 4
		? " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-!?:;)(/\\\"'`*=+-_%[]<>|@&^#{}%$~"
		: "0123456789-.");
	input->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
	input->setLabelPlaceholderScale(0.4f);
	const int tag = c.tag;
	input->onClosed = [this, tag](GDTextInput*) { onText(tag); };
	input->onTextChanged = [this, tag](GDTextInput*) { onText(tag); };
	input->setTag(tag);
	input->setClearZeroOnFocus(c.type != 4);   // +0x1a8 = (type != 4)
	_inputs[tag] = input;

	if (!c.noSlider)
	{
		auto slider = Slider::create([this, tag](SliderThumb*) { onSlider(tag); }, S * 0.8f);
		slider->setBarVisibility(false);
		_mainLayer->addChild(slider);
		keep(slider);
		if (c.mode == 1)
		{
			slider->setPosition(c.position + Vec2(S * 145.f, 0.f));
			slider->setMaxOffset(100.f);
			slider->_groove->setScaleX(0.3f);
		}
		else
			slider->setPosition(c.position + Vec2(0.f, S * -32.f));
		slider->setTag(tag);
		_sliders[tag] = slider;
	}
	_minValues[tag] = c.minValue;
	if (c.maxValue != 0.f) _maxValues[tag] = c.maxValue;

	if (c.arrows)
	{
		const Vec2 at = _buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(input->getPosition()));
		const float spriteScale = S * 1.2f;
		const float off = S * 50.f * 1.2f;
		auto arrow = [&](const char* frame, float dx, int delta) {
			auto s = Sprite::createWithSpriteFrameName(frame);
			s->setScale(spriteScale);
			auto b = MenuItemSpriteExtra::create(s, [this, tag, delta](Node*) { stepValue(tag, delta); });
			fitItemToScaledSprite(b);
			_buttonMenu->addChild(b);
			keep(b);
			b->setTag(tag);
			b->setPosition(at + Vec2(dx, 0.f));
			b->setSizeMult(2.f);
		};
		arrow("edit_leftBtn_001.png", -off, -1);
		arrow("edit_rightBtn_001.png", off, 1);
	}
	if (c.reset)   // GJ_resetBtn + onDisableValue 0x60e310: the value becomes -909190 ("NA")
	{
		auto s = Sprite::createWithSpriteFrameName("GJ_resetBtn_001.png");
		s->setScale(S);
		auto b = MenuItemSpriteExtra::create(s, [this, tag](Node*) { updateValue(tag, -909190.f); });
		fitItemToScaledSprite(b);
		b->setTag(tag);
		_disableButtons[tag] = b;
		_buttonMenu->addChild(b);
		b->setPosition(_buttonMenu->convertToNodeSpace(_mainLayer->convertToWorldSpace(c.position + Vec2(S * 230.f, 0.f))));
		page.push_back(b);
		if (0 < c.group) groupItems(c.group).push_back(b);
	}
	return made;
}

// 0x60e340: a button shows while its input does
void SetupTriggerPopup::toggleDisableButtons(bool visible)
{
	for (auto& [tag, b] : _disableButtons)
	{
		bool on = visible;
		if (visible)
			if (auto it = _inputs.find(tag); it != _inputs.end() && !it->second->isVisible()) on = false;
		b->setVisible(on);
		b->setEnabled(on);
	}
}

// createToggleValueControl 0x60e420 -> FUN_14060e5b0 -> GameToolbox::createToggleButton(onToggleTriggerValue)
void SetupTriggerPopup::createToggleValueControl(int tag, const std::string& label, Vec2 pos, bool vertical, int page, int group,
												 float scale)
{
	const Vec2 offset = (vertical ? Vec2(0.f, 4.f) : Vec2(8.f, 0.f)) * scale;
	Label* outLabel = nullptr;
	auto toggle = createToggleButton(label, [this, tag](MenuItemToggler* t) {
		const bool on = !t->isToggled();
		const bool old = _disableTextDelegate;
		_disableTextDelegate = true;
		updateToggleItem(tag, on);
		valueChanged(tag, on ? 1.f : 0.f);
		_disableTextDelegate = old;
	}, false, _buttonMenu, pos, _mainLayer, scale * 0.7f, scale * 0.35f, scale * 110.f, offset, "bigFont.fnt", vertical, &outLabel);
	toggle->setTag(tag);
	toggle->_dontToggle = true;   // (+0x189: only updateToggleItem flips it, onToggleTriggerValue 0x60f240)
	_toggles[tag] = toggle;
	auto& p = pageItems(page);
	p.push_back(toggle);
	if (outLabel) p.push_back(outLabel);
	if (0 < group)
	{
		groupItems(group).push_back(toggle);
		if (outLabel) groupItems(group).push_back(outLabel);
	}
}

// 0x60e7e0
std::vector<Node*> SetupTriggerPopup::createCustomToggleValueControl(int tag, bool toggled, bool, const std::string& label, Vec2 pos, bool vertical, int page, int group)
{
	const Vec2 offset = vertical ? Vec2(0.f, 4.f) : Vec2(8.f, 0.f);
	Label* outLabel = nullptr;
	auto toggle = createToggleButton(label, [this, tag](MenuItemToggler*) { onCustomToggleTriggerValue(tag); }, toggled, _buttonMenu, pos, _mainLayer, 0.7f, 0.35f, 110.f, offset, "bigFont.fnt", vertical, &outLabel);
	toggle->setTag(tag);
	toggle->_dontToggle = true;
	_customToggles[tag] = toggle;
	std::vector<Node*> made{toggle};
	if (outLabel) made.push_back(outLabel);
	for (Node* n : made)
	{
		pageItems(page).push_back(n);
		if (0 < group) groupItems(group).push_back(n);
	}
	return made;
}

float SetupTriggerPopup::storedValue(int tag) const
{
	auto it = _values.find(tag);
	return it == _values.end() ? 0.f : it->second;
}

Vec2 SetupTriggerPopup::inputPosition(int tag) const
{
	auto it = _inputs.find(tag);
	return it == _inputs.end() ? Vec2(0.f, 0.f) : it->second->getPosition();
}

void SetupTriggerPopup::setValueSnap(int tag, float step)
{
	if (auto it = _sliders.find(tag); it != _sliders.end()) it->second->setSnapStep(step);
}

// getValue 0x60f870: negative tags and popups without objects keep their own value; one object: its field; several: equal or 0
float SetupTriggerPopup::getValue(int tag)
{
	if (tag < 0) return storedValue(tag);
	if (_gameObject) return getTriggerValueTable(*_gameObject->gd, tag);
	if (_gameObjects.empty()) return 0.f;
	float last = kNoValue;
	for (EditorObjectEntry* o : _gameObjects)
	{
		const float v = getTriggerValueTable(*o->gd, tag);
		if (last != kNoValue && v != last) return 0.f;
		last = v;
	}
	return last;
}

// 0x60eef0
void SetupTriggerPopup::updateDefaultTriggerValues()
{
	const auto list = targets();
	if (list.empty())
	{
		for (auto& [tag, input] : _inputs) updateValueControls(tag, getValue(tag));
		for (auto& [tag, toggle] : _toggles)
		{
			if (getValue(tag) == 0.f) _values[tag] = 0.f;
			else updateToggleItem(tag, true);
		}
		return;
	}
	for (auto& [tag, input] : _inputs)
	{
		float v = kNoValue, last = kNoValue;
		bool mixed = false;
		for (EditorObjectEntry* o : list)
		{
			v = getTriggerValueTable(*o->gd, tag);
			if (last != kNoValue && last != v) { mixed = true; break; }
			last = v;
		}
		if (!mixed && v != kMixedValue) updateValueControls(tag, v);
	}
	for (auto& [tag, toggle] : _toggles)
	{
		bool on = true;
		for (EditorObjectEntry* o : list)
			if (getTriggerValueTable(*o->gd, tag) == 0.f)
			{
				_values[tag] = 0.f;
				on = false;
				break;
			}
		if (on) updateToggleItem(tag, true);
	}
}

void SetupTriggerPopup::updateToggleItem(int tag, bool on)
{
	_values[tag] = on ? 1.f : 0.f;
	if (auto it = _toggles.find(tag); it != _toggles.end()) it->second->toggle(on);
}

float SetupTriggerPopup::truncated(int tag, float value) const
{
	auto it = _decimals.find(tag);
	const int decimals = it == _decimals.end() ? 0 : it->second;
	if (decimals < 1) return (float)(int)value;
	const float scale = std::pow(10.f, (float)decimals);
	return std::round(value * scale) / scale;
}

// updateInputNode 0x60f3f0
void SetupTriggerPopup::writeInput(int tag, float value)
{
	auto it = _inputs.find(tag);
	if (it == _inputs.end()) return;
	if (value == -909190.f)
	{
		it->second->setString("NA");
		return;
	}
	char buf[32];
	const int decimals = _decimals[tag];
	value = valueToInput(tag, value);
	if (decimals == 0) std::snprintf(buf, sizeof(buf), "%i", (int)value);
	else std::snprintf(buf, sizeof(buf), decimals == 1 ? "%.01f" : decimals == 3 ? "%.03f" : decimals == 4 ? "%.04f" : "%.02f", (double)value);
	it->second->setString(buf);
}

// updateValueControls 0x60f340: the stored value, the input, the slider
void SetupTriggerPopup::updateValueControls(int tag, float value)
{
	_values[tag] = value;
	const bool old = _disableTextDelegate;
	_disableTextDelegate = true;
	writeInput(tag, value);
	_disableTextDelegate = old;
	if (auto it = _sliders.find(tag); it != _sliders.end()) it->second->setValue(valueToSlider(tag, value));
}

float SetupTriggerPopup::sliderToValue(int tag, float value)
{
	const float mn = _minValues.count(tag) ? _minValues[tag] : 0.f;
	const float mx = _maxValues.count(tag) ? _maxValues[tag] : 1.f;
	return (mx - mn) * value + mn;
}

float SetupTriggerPopup::valueToSlider(int tag, float value)
{
	const float mn = _minValues.count(tag) ? _minValues[tag] : 0.f;
	const float mx = _maxValues.count(tag) ? _maxValues[tag] : 1.f;
	return std::clamp((value - mn) / (mx - mn), 0.f, 1.f);
}

void SetupTriggerPopup::updateValue(int tag, float value)
{
	if (_toggles.count(tag)) updateToggleItem(tag, value != 0.f);
	else updateValueControls(tag, value);
	valueChanged(tag, value);
}

// the end of valueChanged 0x60f990: m_shouldLimitValues clamps through updateValue, then vtable +0x488
void SetupTriggerPopup::valueChanged(int tag, float value)
{
	for (EditorObjectEntry* o : targets()) setTriggerValueTable(*o->gd, tag, value);
	if (auto it = _limitValues.find(tag); it != _limitValues.end() && it->second)
	{
		if (auto mn = _minValues.find(tag); mn != _minValues.end() && value < mn->second) { updateValue(tag, mn->second); return; }
		if (auto mx = _maxValues.find(tag); mx != _maxValues.end() && mx->second < value) { updateValue(tag, mx->second); return; }
	}
	onValueChanged(tag, value);
}

void SetupTriggerPopup::stepValue(int tag, int delta)
{
	const int cur = (int)storedValue(tag);
	const bool old = _disableTextDelegate;
	_disableTextDelegate = true;
	const bool limit = _limitAlways.count(tag) && _limitAlways[tag];
	if (limit) _limitValues[tag] = true;
	const float value = (float)(cur + delta);
	updateValueControls(tag, value);
	valueChanged(tag, value);
	if (limit) _limitValues[tag] = false;
	_disableTextDelegate = old;
}

void SetupTriggerPopup::onSlider(int tag)
{
	const float value = truncated(tag, sliderToValue(tag, _sliders[tag]->getValue()));
	_values[tag] = value;
	const bool old = _disableTextDelegate;
	_disableTextDelegate = true;
	writeInput(tag, value);
	_disableTextDelegate = old;
	valueChanged(tag, value);
}

void SetupTriggerPopup::onText(int tag)
{
	if (_disableTextDelegate) return;
	auto it = _inputs.find(tag);
	if (it == _inputs.end()) return;
	if (onOwnText(tag, it->second)) return;
	const float value = truncated(tag, inputToValue(tag, (float)std::atof(std::string(it->second->getString()).c_str())));
	_values[tag] = value;
	if (auto s = _sliders.find(tag); s != _sliders.end()) s->second->setValue(valueToSlider(tag, value));
	valueChanged(tag, value);
}

// 0x60cea0: +0x718 cleared for +0x4ef objects (DAT_14090af10 = CCPointZero, in .bss), inputs let go (0x60d050), labels, +0x3d32
void SetupTriggerPopup::onClose()
{
	auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
	if (ed)
		for (EditorObjectEntry* o : targets())
			if (o->gd->f<bool>(0x4ef)) o->gd->f<ax::Vec2>(0x718) = ax::Vec2(0.f, 0.f);
	for (auto& [tag, input] : _inputs) input->detach();
	updateEditorLabel();
	if (ed && !targets().empty())
	{
		ed->_ldmDirty = true;
		// (GD's objects read their fields live; OpenDash's nodes are built from them)
		for (EditorObjectEntry* o : targets()) ed->refreshObjectNodes(o);
	}
	close();
}
