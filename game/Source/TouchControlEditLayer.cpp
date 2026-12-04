#include "TouchControlEditLayer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "ButtonSprite.h"
#include "ControlSlotsPopup.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "GameToolbox/getTextureString.h"
#include "LevelControlConfig.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "Slider.h"
#include "TextAlertPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/platform/Device.h"
#include "axmol/platform/RenderViewCore.h"
#include "GameToolbox/keyboard.h"

USING_NS_AX;

// PopupLayer.cpp: the running scene's popup host and its z (the highest child z + 1, at least 105)
ax::Node* popupHost(int* zOut);

namespace
{
	// GameToolbox::touchUnitsForMM (Android 0x69b810): a length in millimetres as touch units. The dpi and the view scale
	// convert it; with neither known the fallback is 4.9 units per millimetre (the decompile's DAT_0069b880)
	float touchUnitsForMM(float mm)
	{
		const int dpi = Device::getDPI();
		const float scaleY = Director::getInstance()->getRenderView()->getScaleY();
		if (dpi > 0 && scaleY > 0.f)
			return ((float)dpi * mm / 25.4f) / scaleY;   // DAT_0069b884 = 25.4 (mm per inch)
		return mm * 4.9f;
	}

	// a value on its HUD label (two decimals)
	std::string formatValue(float v)
	{
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.2f", (double)v);
		return buf;
	}

	// the copied layout: GD's clipboard string (the static at 0x165f688), shared by every editor
	std::string s_clipboard;

	// a node's first arrow, scaled, half its width: the arrow's half extent along x (the radius ring is measured from it)
	float halfArrowWidth(const GJUINode* n)
	{
		if (!n->m_firstSprite) return 0.f;
		return n->m_firstSprite->getContentSize().width * n->m_firstSprite->getScale() * 0.5f;
	}
}

TouchControlEditLayer* TouchControlEditLayer::create(bool fromEditor, LevelControlConfig* config)
{
	auto ret = new TouchControlEditLayer();
	if (ret && ret->init(fromEditor, config))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

TouchControlEditLayer::~TouchControlEditLayer() = default;

// TouchControlEditLayer::init (Android 0xd068c4): the dim (black, opacity 50), the nodes, the HUD, the handles, the jump guide.
// The popup's own input swallow is replaced by this layer's listener: the editor takes the drags.
bool TouchControlEditLayer::init(bool fromEditor, LevelControlConfig* config)
{
	const auto visible = Director::getInstance()->getVisibleSize();
	if (!initWithColor(Color32(0, 0, 0, 50)))
		return false;
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	_dual = fromEditor;
	_config = config;

	auto listener = PointerEventListener::create();
	listener->setEnabled(true);
	listener->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) -> bool { return true; };
	listener->onPointerDown = AX_CALLBACK_1(TouchControlEditLayer::onPointerDown, this);
	listener->onPointerMove = AX_CALLBACK_1(TouchControlEditLayer::onPointerMove, this);
	listener->onPointerUp = AX_CALLBACK_1(TouchControlEditLayer::onPointerUp, this);
	listener->onPointerCancel = AX_CALLBACK_1(TouchControlEditLayer::onPointerUp, this);
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);

	buildNodes();
	buildHud();
	updateHandles();
	updateJumpGuide();
	refreshHud();
	updateHudVisibility();
	(void)visible;
	return true;
}

// PopupLayer::show is the scale-in; the editor covers the screen and appears at once, on the popup host
void TouchControlEditLayer::show(Transitions transitions)
{
	(void)transitions;
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setOpacity(50);
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode code, Event*) {
		if (code == EventKeyboard::KeyCode::KEY_BACK) onKeyBack();
	});
}

// the siblings on the host (except the first one) are hidden while the editor is open (GD hideSiblings 0xd0525c)
void TouchControlEditLayer::onEnter()
{
	PopupLayer::onEnter();
	hideSiblings();
}

void TouchControlEditLayer::onExit()
{
	restoreSiblings();
	PopupLayer::onExit();
}

void TouchControlEditLayer::hideSiblings()
{
	Node* parent = getParent();
	if (!parent) return;
	_hidden.clear();
	int index = 0;
	for (auto child : parent->getChildren())
	{
		if (child != this && index != 0 && child->isVisible())
		{
			child->setVisible(false);
			_hidden.push_back(child);
		}
		index++;
	}
}

void TouchControlEditLayer::restoreSiblings()
{
	for (auto child : _hidden)
		if (child->getParent())
			child->setVisible(true);
	_hidden.clear();
}

// the HUD (GD TouchControlEditLayer::buildHud 0xd05438, decompiled in controls.ann.c): positions are screen points
void TouchControlEditLayer::buildHud()
{
	const auto visible = Director::getInstance()->getVisibleSize();
	const float W = visible.width, H = visible.height;

	_hudMenu = GDMenu::create();
	_hudMenu->setPosition(Vec2::zero);
	_mainLayer->addChild(_hudMenu, 10);

	// OK (ButtonSprite "OK", 40 x 30, scale 0.8, GJ_button_01, goldFont) at (W/2 - 40, H - 30); Reset 80 to its right
	auto okSpr = ButtonSprite::create("OK", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
		GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	auto okBtn = MenuItemSpriteExtra::create(okSpr, [this](Node* s) { onOK(s); });
	_hudMenu->addChild(okBtn);
	okBtn->setPosition({W * 0.5f - 40.f, H - 30.f});

	auto resetSpr = ButtonSprite::create("Reset", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
		GameToolbox::getTextureString("GJ_button_05.png"), 30.f);
	auto resetBtn = MenuItemSpriteExtra::create(resetSpr, [this](Node* s) { onReset(s); });
	_hudMenu->addChild(resetBtn);
	resetBtn->setPosition(okBtn->getPosition() + Vec2(80.f, 0.f));

	// the toggles along the top edge (SetupTriggerPopup::createToggleValueControl, scale 1.0): ModeB, Snap, Split, JumpL and,
	// in the global layout only, Dual. Each label sits above its toggle (the GD label placement is not decompiled here)
	auto makeToggle = [this, H](const char* label, float x, int tag) -> MenuItemToggler* {
		auto offSpr = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
		auto onSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
		auto toggler = MenuItemToggler::create(offSpr, onSpr, [this, tag](MenuItemToggler* item) {
			valueDidChange(tag, item->isToggled() ? 0.f : 1.f);   // the callback sees the old state
		});
		_hudMenu->addChild(toggler);
		toggler->setPosition({x, H - 30.f});
		auto text = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), label);
		text->setScale(0.4f);
		text->setPosition({x, H - 30.f + 20.f});
		_mainLayer->addChild(text);
		return toggler;
	};
	_modeBToggle = makeToggle("ModeB", 88.f, 3);
	_snapToggle = makeToggle("Snap", 132.f, 4);
	_splitToggle = makeToggle("Split", W - 132.f, 5);
	_jumpToggle = makeToggle("JumpL", W - 88.f, 6);
	_jumpToggle->toggle(flipValue());
	if (!_config)
	{
		_dualToggle = makeToggle("Dual", W - 40.f, 7);
		_dualToggle->toggle(_dual);
	}

	// Value sliders (SetupTriggerPopup::createValueControlAdvanced, scale 0.6): Opacity 0..1 at (W/2, H - 70), Scale 0.2..2.0 at
	// (W/2, H - 95); the slider sits 32 * 0.6 under its label. The value shows on a plain label (GD's text input is not built)
	auto makeValue = [this, W](const char* label, float y, int tag, float lo, float hi) -> Slider* {
		const float S = 0.6f;
		auto text = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), label);
		text->setAnchorPoint({1.f, 0.5f});
		text->setScale(0.7f * S);
		text->setPosition({W * 0.5f, y});
		_mainLayer->addChild(text);
		auto value = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "");
		value->setScale(0.6f * S);
		value->setPosition({W * 0.5f + (35.f + 10.f) * S, y});
		_mainLayer->addChild(value);
		auto slider = Slider::create([this, tag, lo, hi](SliderThumb*) {
			Slider* s = tag == 1 ? _opacitySlider : _scaleSlider;
			if (!s) return;
			valueDidChange(tag, lo + (hi - lo) * s->getValue());
		}, 0.8f * S);
		slider->setPosition({W * 0.5f, y - 32.f * S});
		_mainLayer->addChild(slider);
		if (tag == 1)
		{
			_opacityLabel = text;
			_opacityValue = value;
		}
		else
		{
			_scaleLabel = text;
			_scaleValue = value;
		}
		return slider;
	};
	_opacitySlider = makeValue("Opacity:", H - 70.f, 1, 0.f, 1.f);
	_scaleSlider = makeValue("Scale:", H - 95.f, 2, 0.2f, 2.f);

	// Slots (draft) or Global (global layout), then Copy and Paste on the left edge
	auto slotsSpr = ButtonSprite::create(_config ? "Global" : "Slots", 50, 0, 0.7f, true,
		GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString(_config ? "GJ_button_04.png" : "GJ_button_01.png"), 26.f);
	slotsSpr->setScale(0.8f);
	_slotsBtn = MenuItemSpriteExtra::create(slotsSpr, [this](Node* s) {
		if (_config) onApplyGlobal(s);
		else onSlots(s);
	});
	_hudMenu->addChild(_slotsBtn);
	_slotsBtn->setPosition({40.f, H - 30.f});

	auto copySpr = ButtonSprite::create("Copy", 50, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_04.png"), 26.f);
	copySpr->setScale(0.8f);
	auto copyBtn = MenuItemSpriteExtra::create(copySpr, [this](Node* s) { onCopy(s); });
	_hudMenu->addChild(copyBtn);
	copyBtn->setPosition({40.f, H - 54.f});

	auto pasteSpr = ButtonSprite::create("Paste", 50, 0, 0.5f, true, GameToolbox::getTextureString("bigFont.fnt"),
		GameToolbox::getTextureString("GJ_button_04.png"), 26.f);
	pasteSpr->setScale(0.8f);
	auto pasteBtn = MenuItemSpriteExtra::create(pasteSpr, [this](Node* s) { onPaste(s); });
	_hudMenu->addChild(pasteBtn);
	pasteBtn->setPosition({40.f, H - 78.f});
}

// TouchControlEditLayer::buildNodes (Android 0xd064dc): one GJUINode per dpad node (1 single player, 4 two-player). Global
// two-player nodes 2 and 4 are drawn mirrored (GD computes W - x). Four corner handles (warpBtn_02_001, 0.7) sit at z 110.
void TouchControlEditLayer::buildNodes()
{
	const auto visible = Director::getInstance()->getVisibleSize();
	const int count = _dual ? 4 : 1;
	for (int i = 0; i < count; i++)
	{
		const int gm = gmIndex(i);
		UIButtonConfig cfg;
		bool fromGlobal = true;
		if (_config && i < (int)_config->slots.size())
		{
			cfg = buttonConfigFromSlot(_config->resolveSlot(_config->slots[i], visible.width, visible.height));
			fromGlobal = false;
		}
		else
		{
			cfg = gameDpadIndexSetting(gm);
		}
		GJUINode* node = GJUINode::create(cfg);
		node->setTag(i + 1);
		if (fromGlobal && _dual && (gm == 2 || gm == 4))
			node->setPosition({visible.width - node->getPositionX(), node->getPositionY()});
		addChild(node, 100);
		_nodes.push_back(node);
	}
	for (int i = 0; i < 4; i++)
	{
		auto warp = Sprite::createWithSpriteFrameName("warpBtn_02_001.png");
		warp->setScale(0.7f);
		addChild(warp, 110);
		_warps.push_back(warp);
	}
	_active = _nodes.empty() ? nullptr : _nodes[0];
}

void TouchControlEditLayer::clearNodes()
{
	for (auto node : _nodes)
		node->removeFromParent();
	_nodes.clear();
	for (auto warp : _warps)
		warp->removeFromParent();
	_warps.clear();
	_active = nullptr;
	_dragNode = nullptr;
	_dragMode = 0;
}

// TouchControlEditLayer::reloadNodes (0xd06e08)
void TouchControlEditLayer::reloadNodes()
{
	clearNodes();
	buildNodes();
	updateHandles();
	updateJumpGuide();
	refreshHud();
	updateHudVisibility();
}

GJUINode* TouchControlEditLayer::activeNode() const
{
	if (!_active && !_nodes.empty())
		return _nodes[0];
	return _active;
}

// the selection changed: the HUD and the handles follow (the decompile's order in ccTouchBegan)
void TouchControlEditLayer::setActive(GJUINode* node)
{
	if (_active == node) return;
	_active = node;
	refreshHud();
	updateHandles();
	updateHudVisibility();
}

bool TouchControlEditLayer::flipValue() const
{
	if (_config) return _config->jumpFlip != 0;
	return GameManager::getInstance()->getGameVariable("0113");
}

// TouchControlEditLayer::updateHandles (0xd04694): the four corner handles at the active node's corners
void TouchControlEditLayer::updateHandles()
{
	GJUINode* n = activeNode();
	if (!n) return;
	const Vec2 c = n->getPosition();
	const float hw = n->getContentWidth() * 0.5f, hh = n->getContentHeight() * 0.5f;
	const Vec2 corners[4] = {c + Vec2(-hw, hh), c + Vec2(hw, hh), c + Vec2(-hw, -hh), c + Vec2(hw, -hh)};
	for (size_t i = 0; i < 4 && i < _warps.size(); i++)
		_warps[i]->setPosition(corners[i]);
}

// TouchControlEditLayer::updateJumpGuide (0xd04bd0): "JUMP" at 0.75 W (0.25 W when flipped), 0.4 H, single player only
void TouchControlEditLayer::updateJumpGuide()
{
	const auto visible = Director::getInstance()->getVisibleSize();
	if (!_jumpLabel)
	{
		_jumpLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "JUMP");
		_jumpLabel->setScale(0.7f);
		addChild(_jumpLabel, 50);
	}
	_jumpLabel->setVisible(!_dual);
	const float x = flipValue() ? visible.width * 0.25f : visible.width * 0.75f;
	_jumpLabel->setPosition({x, visible.height * 0.4f});
}

// TouchControlEditLayer::refreshHud (0xd04570): the active node's values, with the value callbacks off
void TouchControlEditLayer::refreshHud()
{
	GJUINode* n = activeNode();
	_hudSync = true;
	if (n)
	{
		if (_opacitySlider) _opacitySlider->setValue(n->getOpacity() / 255.f);
		if (_scaleSlider) _scaleSlider->setValue((n->getButtonScale() - 0.2f) / 1.8f);
		if (_modeBToggle) _modeBToggle->toggle(n->m_modeB);
		if (_snapToggle) _snapToggle->toggle(n->m_snap);
		if (_splitToggle) _splitToggle->toggle(n->m_split);
	}
	if (_jumpToggle) _jumpToggle->toggle(flipValue());
	if (_dualToggle) _dualToggle->toggle(_dual);
	if (_opacityValue) _opacityValue->setString(n ? formatValue(n->getOpacity() / 255.f) : "");
	if (_scaleValue) _scaleValue->setString(n ? formatValue(n->getButtonScale()) : "");
	_hudSync = false;
}

// TouchControlEditLayer::updateHudVisibility (0xd04630): the opacity slider hides for a mode B node (its arrow is the range
// marker), the scale slider hides in the two-player layout
void TouchControlEditLayer::updateHudVisibility()
{
	GJUINode* n = activeNode();
	const bool opacityVisible = !n || !n->m_modeB;
	if (_opacitySlider) _opacitySlider->setVisible(opacityVisible);
	if (_opacityLabel) _opacityLabel->setVisible(opacityVisible);
	if (_opacityValue) _opacityValue->setVisible(opacityVisible);
	if (_scaleSlider) _scaleSlider->setVisible(!_dual);
	if (_scaleLabel) _scaleLabel->setVisible(!_dual);
	if (_scaleValue) _scaleValue->setVisible(!_dual);
}

// TouchControlEditLayer::valueDidChange (0xd07380): the HUD tags. 1 opacity (0..1 -> 0..255), 2 scale, 3 mode B, 4 snap,
// 5 split, 6 the jump flip, 7 the two-player layout (the layout is saved and rebuilt)
void TouchControlEditLayer::valueDidChange(int tag, float value)
{
	if (_hudSync) return;
	GJUINode* n = activeNode();
	_changed = true;
	switch (tag)
	{
	case 1:
		if (n) n->setButtonOpacity((uint8_t)(int)(value * 255.f));
		if (_opacityValue) _opacityValue->setString(formatValue(value));
		break;
	case 2:
		if (n) n->updateButtonScale(value);
		if (_scaleValue) _scaleValue->setString(formatValue(value));
		updateHandles();
		break;
	case 3:
		if (n) n->toggleModeB(value != 0.f);
		updateHudVisibility();
		break;
	case 4:
		if (n) n->m_snap = value != 0.f;
		break;
	case 5:
		if (n)
		{
			n->m_split = value != 0.f;
			n->updateButtonFrames();
		}
		break;
	case 6:
		if (_config)
			_config->jumpFlip = _config->jumpFlip ? 0 : 1;
		else
			GameManager::getInstance()->toggleGameVariable("0113");
		updateJumpGuide();
		break;
	case 7:
		saveTarget();
		_dual = value != 0.f;
		clearNodes();
		buildNodes();
		updateHandles();
		updateJumpGuide();
		refreshHud();
		updateHudVisibility();
		break;
	}
}

// TouchControlEditLayer::saveTarget (0xd06fbc; commitToTarget 0xd07548 is the same body). Global layout: node configs (entry 0
// single player, 1..4 two-player). A draft: the window size and one slot per node.
void TouchControlEditLayer::saveTarget()
{
	if (_nodes.empty()) return;
	const auto visible = Director::getInstance()->getVisibleSize();
	if (!_config)
	{
		if (!_dual)
		{
			UIButtonConfig cfg;
			_nodes[0]->saveToConfig(cfg);
			setGameDpadIndexSetting(0, cfg);
		}
		else if (_nodes.size() >= 4)
		{
			for (int i = 0; i < 4; i++)
			{
				UIButtonConfig cfg;
				_nodes[i]->saveToConfig(cfg);
				setGameDpadIndexSetting(i + 1, cfg);
			}
		}
		return;
	}
	_config->designWidth = visible.width;
	_config->designHeight = visible.height;
	_config->slots.clear();
	for (auto node : _nodes)
	{
		UIButtonConfig cfg;
		node->saveToConfig(cfg);
		_config->slots.push_back(LevelControlConfig::slotFromConfig(cfg, visible.width, visible.height, 0, 0, false, true));
	}
}

void TouchControlEditLayer::commitToTarget()
{
	saveTarget();
}

// TouchControlEditLayer::copyTouchFrom (0xd07950): the draft takes the slots and the design size and the flip
void TouchControlEditLayer::copyTouchFrom(const LevelControlConfig& from)
{
	if (!_config) return;
	_config->slots = from.slots;
	_config->designWidth = from.designWidth;
	_config->designHeight = from.designHeight;
	_config->jumpFlip = from.jumpFlip;
}

// TouchControlEditLayer::onOK (0xd07504): the nodes are saved when the layout changed; the editor closes
void TouchControlEditLayer::onOK(Node* sender)
{
	(void)sender;
	if (_changed)
		saveTarget();
	close();
}

// TouchControlEditLayer::onSlots (0xd063c0): the save / load slots popup
void TouchControlEditLayer::onSlots(Node* sender)
{
	(void)sender;
	ControlSlotsPopup::create(this, _dual)->show();
}

// TouchControlEditLayer::onApplyGlobal (0xd08548): the draft becomes the global layout (createFromGlobal), then the nodes rebuild
void TouchControlEditLayer::onApplyGlobal(Node* sender)
{
	(void)sender;
	if (!_config) return;
	LevelControlConfig* global = LevelControlConfig::createFromGlobal(_dual);
	copyTouchFrom(*global);
	delete global;
	_changed = true;
	reloadNodes();
	showToast("Global controls applied");
}

// TouchControlEditLayer::onCopy (0xd086a4): the layout (the draft, or the global one) is encoded to the clipboard
void TouchControlEditLayer::onCopy(Node* sender)
{
	(void)sender;
	if (_changed)
		saveTarget();
	LevelControlConfig* global = nullptr;
	const LevelControlConfig* source = _config;
	if (!source)
	{
		global = LevelControlConfig::createFromGlobal(_dual);
		source = global;
	}
	s_clipboard = source->encodeB64();
	delete global;
	showToast("Copied");
}

// TouchControlEditLayer::onPaste (0xd07eec): an empty clipboard or a config without version or slots is refused with a toast.
// A draft takes the slots; the global layout keeps its own nodes (GD only takes the flip there)
void TouchControlEditLayer::onPaste(Node* sender)
{
	(void)sender;
	if (s_clipboard.empty())
	{
		showToast("Nothing copied");
		return;
	}
	LevelControlConfig* pasted = LevelControlConfig::createFromB64(s_clipboard);
	if (!pasted || pasted->version < 1 || pasted->slots.empty())
	{
		delete pasted;
		showToast("Invalid config");
		return;
	}
	if (_config)
		copyTouchFrom(*pasted);
	else
		GameManager::getInstance()->setGameVariable("0113", pasted->jumpFlip != 0);
	delete pasted;
	_changed = true;
	reloadNodes();
	showToast("Pasted");
}

// TouchControlEditLayer::onReset (0xd079b4): the global dpad goes back to its defaults (the flip too, on the single player's
// layout); a draft takes the default layout again, the flip variable kept as it was
void TouchControlEditLayer::onReset(Node* sender)
{
	(void)sender;
	GameManager* gm = GameManager::getInstance();
	const bool flip = gm->getGameVariable("0113");
	resetGameDpadSettings(_dual);
	if (!_dual)
		gm->setGameVariable("0113", false);
	if (_config)
	{
		LevelControlConfig* global = LevelControlConfig::createFromGlobal(_dual);
		copyTouchFrom(*global);
		delete global;
		gm->setGameVariable("0113", flip);
	}
	_changed = true;
	reloadNodes();
}

void TouchControlEditLayer::showToast(const std::string& text)
{
	addChild(TextAlertPopup::create(text, 0.5f, 0.6f, 150), 100);
}

// ----- touch -----

// ccTouchBegan (0xd04e78): the active node's corner handles first (mode 2..5, within 4.5 mm), then the nodes in order: a ring
// (the deadzone within 3 mm of its edge, the radius within 4.5 mm and 6 mm across) starts mode 6 / 7, anywhere else a move
bool TouchControlEditLayer::onPointerDown(PointerEvent* event)
{
	const Vec2 touch = convertToNodeSpace(event->getLocation());
	_dragMode = 0;
	_dragNode = nullptr;
	if (_nodes.empty()) return true;

	const float r45 = touchUnitsForMM(4.5f), r3 = touchUnitsForMM(3.f), r6 = touchUnitsForMM(6.f);
	if (GJUINode* a = activeNode())
	{
		const Vec2 c = a->getPosition();
		const float hw = a->getContentWidth() * 0.5f, hh = a->getContentHeight() * 0.5f;
		const Vec2 corners[4] = {c + Vec2(-hw, hh), c + Vec2(hw, hh), c + Vec2(-hw, -hh), c + Vec2(hw, -hh)};
		const int modes[4] = {2, 3, 4, 5};
		for (int k = 0; k < 4; k++)
		{
			if (touch.distance(corners[k]) < r45)
			{
				_dragNode = a;
				_dragMode = modes[k];
				_dragOffset = corners[k] - touch;
				return true;
			}
		}
	}

	for (GJUINode* n : _nodes)
	{
		const Vec2 rel = touch - n->getPosition();
		const float hw = n->getContentWidth() * 0.5f, hh = n->getContentHeight() * 0.5f;
		if (std::fabs(rel.x) > hw || std::fabs(rel.y) > hh) continue;
		setActive(n);
		if (!n->m_modeB)
		{
			const float ax_abs = std::fabs(rel.x);
			if (std::fabs(ax_abs - n->m_deadzone) < r3)
			{
				beginDeadzoneDrag(n, rel);
				return true;
			}
			const float armX = n->m_firstSprite ? std::fabs(n->m_firstSprite->getPositionX()) : n->m_radius;
			if (std::fabs(ax_abs - armX) < r45 && std::fabs(rel.y) < r6)
			{
				_dragNode = n;
				_dragMode = 7;
				_radiusOffset = n->m_radius - (ax_abs - halfArrowWidth(n));
				return true;
			}
		}
		else
		{
			const float len = rel.length();
			if (std::fabs(len - n->m_radius) < r45)
			{
				_dragNode = n;
				_dragMode = 7;
				_radiusOffset = n->m_radius - len;
				return true;
			}
			if (len < n->m_radius)
			{
				beginDeadzoneDrag(n, rel);
				return true;
			}
		}
		_dragNode = n;
		_dragMode = 1;
		_dragOffset = touch - n->getPosition();
		return true;
	}
	return true;
}

// beginDeadzoneDrag (0xd04d4c): the drag starts at rel; its direction is the one the deadzone moves along (x for a dpad,
// the touch's own direction for mode B; (1, 0) when the deadzone is under 1.6 mm or the touch is at the centre)
void TouchControlEditLayer::beginDeadzoneDrag(GJUINode* node, Vec2 rel)
{
	_dragNode = node;
	_dragMode = 6;
	_dragStart = rel;
	_dragDeadzone = node->m_deadzone;
	const float minDeadzone = touchUnitsForMM(1.6f);
	if (_dragDeadzone < minDeadzone || rel.length() < 1.f)
		_dragDir = Vec2(1.f, 0.f);
	else if (!node->m_modeB)
		_dragDir = Vec2(rel.x < 0.f ? -1.f : 1.f, 0.f);
	else
		_dragDir = rel.getNormalized();
}

// ccTouchMoved (0xd047d4)
void TouchControlEditLayer::onPointerMove(PointerEvent* event)
{
	if (_dragMode == 0 || !_dragNode) return;
	GJUINode* n = _dragNode;
	const Vec2 touch = convertToNodeSpace(event->getLocation());
	const Vec2 rel = touch - n->getPosition();
	switch (_dragMode)
	{
	case 1:
		n->setPosition(touch - _dragOffset);
		break;
	case 2:
	case 3:
	case 4:
	case 5:
	{
		// the dragged corner follows the finger; the opposite corner stays, the node spans both
		const Vec2 c = n->getPosition();
		const float hw = n->getContentWidth() * 0.5f, hh = n->getContentHeight() * 0.5f;
		Vec2 fixed;
		switch (_dragMode)
		{
		case 2: fixed = Vec2(c.x + hw, c.y - hh); break;   // dragging top-left: bottom-right stays
		case 3: fixed = Vec2(c.x - hw, c.y - hh); break;   // top-right: bottom-left stays
		case 4: fixed = Vec2(c.x + hw, c.y + hh); break;   // bottom-left: top-right stays
		default: fixed = Vec2(c.x - hw, c.y + hh); break;  // bottom-right: top-left stays
		}
		const Vec2 corner = touch + _dragOffset;
		n->setPosition((corner + fixed) * 0.5f);
		n->updateSize(std::fabs(corner.x - fixed.x), std::fabs(corner.y - fixed.y));
		break;
	}
	case 6:
	{
		// the deadzone moves with the finger along the drag direction, kept within [0, the limit]
		const Vec2 delta = rel - _dragStart;
		const float v = _dragDeadzone + delta.dot(_dragDir);
		const float limit = n->m_modeB ? n->m_radius : n->getContentWidth() * 0.5f;
		const float top = limit > 0.f ? limit : 0.f;
		float clamped = v <= 0.f ? 0.f : (v > top ? top : v);
		n->updateDeadzone((int)clamped);
		break;
	}
	case 7:
	{
		// the radius follows the finger: from the node's centre for mode B, from the arrow's inner edge for a dpad
		float r = n->m_modeB ? rel.length() : std::fabs(rel.x) - halfArrowWidth(n);
		r += _radiusOffset;
		if (r <= 0.f) r = 0.f;
		n->updateDragRadius(r);
		break;
	}
	default:
		break;
	}
	_changed = true;
	updateHandles();
}

// ccTouchEnded (0xd03f68) and ccTouchCancelled
void TouchControlEditLayer::onPointerUp(PointerEvent* event)
{
	(void)event;
	_dragMode = 0;
	_dragNode = nullptr;
}
