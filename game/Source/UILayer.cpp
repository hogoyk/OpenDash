#include "axmol/base/LatencyProbe.h"
#include "UILayer.h"
#include "TextAlertPopup.h"
#include "PlayLayer.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "LevelControlConfig.h"
#include "GJKeybindManager.h"
#include "GJGameLevel.h"

#include "axmol/base/PointerEventListener.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/Director.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// on a phone / tablet (primary pointer coarse, the shell's odTouchDevice) the web build plays like GD mobile
EM_JS(int, od_ui_touch_device_js, (), {
	return (window.matchMedia && window.matchMedia('(pointer: coarse)').matches) ? 1 : 0;
});
#endif

static UIButtonConfig dpadSetting(int i, bool dual);

// UILayer::create (GD's takes the game layer; ours finds it through PlayLayer::getInstance)
UILayer* UILayer::create()
{
	auto* layer = new (std::nothrow) UILayer();
	if (!layer || !layer->init())
	{
		delete layer;
		return nullptr;
	}
	layer->autorelease();
	return layer;
}

// UILayer::init (2.2091 0x66ff70)
bool UILayer::init()
{
	if (!ax::Layer::init()) return false;   // GD: a transparent CCLayerColor
	auto* dir = ax::Director::getInstance();

	// setTouchEnabled(true): every pointer on the screen is this layer's (axmol hit-tests a listener against its node, so
	// the test claims them all); a cancelled touch ends like a lifted one (ccTouchCancelled -> ccTouchEnded)
	_listener = ax::PointerEventListener::create();
	_listener->onPointerHitTest = [](ax::PointerEvent*, const ax::Camera*, ax::Vec3*) { return true; };
	_listener->onPointerDown = [this](ax::PointerEvent* e) { return onPointerDown(e); };
	_listener->onPointerMove = [this](ax::PointerEvent* e) { onPointerMove(e); };
	_listener->onPointerUp = [this](ax::PointerEvent* e) { onPointerUp(e); };
	_listener->onPointerCancel = _listener->onPointerUp;
	_eventDispatcher->addEventListenerWithSceneGraphPriority(_listener, this);

	// the pause button
	auto pauseSpr = ax::Sprite::createWithSpriteFrameName("GJ_pauseBtn_clean_001.png");
	pauseSpr->setOpacity(75);
	_pauseBtn = MenuItemSpriteExtra::create(pauseSpr, [this](ax::Node*) { onPause(); });
	_pauseBtn->setSizeMult(4.f);
	_pauseMenu = GDMenu::create();
	_pauseMenu->addChild(_pauseBtn);
	addChild(_pauseMenu, 16);
#ifdef AX_PLATFORM_PC
	// PC (2.2081 UILayer::init 0x4cce26): the button only exists with gv 0024 "Show Cursor In-Game"; mobile always
	bool touchOnly = false;
#ifdef __EMSCRIPTEN__
	touchOnly = od_ui_touch_device_js() != 0;   // (GD mobile: the button is always there)
#endif
	_pauseBtn->setVisible(touchOnly || GameManager::getInstance()->getGameVariable("0024"));
#endif
	// UILayer::init (:86249-86267): four hidden GJUINodes at z 100 (dpad / jump for players 1 and 2)
#if AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID
	_touchUI = true;
#elif defined(__EMSCRIPTEN__)
	_touchUI = od_ui_touch_device_js() != 0;
#endif
	for (int i = 0; i < 4; i++)
	{
		auto node = GJUINode::create(dpadSetting(i <= 1 ? 0 : 3, false));
		addChild(node, 100);
		node->setVisible(false);
		_uiNodes.push_back(node);
		if ((i & ~2) == 1) node->m_player2 = true;
	}
	const auto win = dir->getVisibleSize();
	// the practice checkpoint buttons (2.2081 UILayer::init :556211-556344)
	{
		_checkpointMenu = GDMenu::create();
		addChild(_checkpointMenu, 16);
		auto checkSpr = ax::Sprite::createWithSpriteFrameName("GJ_checkpointBtn_001.png");
		auto deleteSpr = ax::Sprite::createWithSpriteFrameName("GJ_removeCheckBtn_001.png");
		_checkpointSprites = {checkSpr, deleteSpr};
		auto check = MenuItemSpriteExtra::create(checkSpr, [this](ax::Node*) { onCheck(); });
		auto del = MenuItemSpriteExtra::create(deleteSpr, [this](ax::Node*) { onDeleteCheck(); });
		for (auto* it : {check, del})
		{
			it->setScaleMultiplier(1.1f);   // +0x190
			it->setSizeMult(1.5f);          // +0x174
			_checkpointMenu->addChild(it);
		}
		OnlineUI::alignItemsHorisontally({check, del}, 10.f, ax::Vec2(0.f, 0.f));
		// (touch enabled unless hidden - on PC only with the cursor shown in game, gv 0024: a click is a jump otherwise)
		bool touch = _touchUI;
#ifndef AX_PLATFORM_PC
		touch = true;
#endif
		_checkpointMenu->setEnabled(!GameManager::getInstance()->getGameVariable("0071") &&
									(touch || GameManager::getInstance()->getGameVariable("0024")));
		_checkpointMenu->setVisible(false);
		updateCheckState();
	}
	// UILayer::init (2.209 0x66c4db-0x66c57f): gv 0015 "Flip Pause Button" puts it at the left
	const bool flipPause = GameManager::getInstance()->getGameVariable("0015");
	_pauseMenu->setPosition(flipPause ? 15.f : win.width - 15.f, win.height - 15.f);

	return true;
}

// UILayer::toggleCheckpointsMenu (2.2081 0x4cded0): shown in practice mode unless gv 0071 "Hide Practice Buttons"
void UILayer::toggleCheckpointsMenu(bool on)
{
	if (_checkpointMenu) _checkpointMenu->setVisible(on && !GameManager::getInstance()->getGameVariable("0071"));
}

// UILayer::updateCheckState (2.2081 0x4cd420): GameManager's practice position (+0x658, (0, 0) = (W/2, bottom + 40))
// and opacity (+0x660)
void UILayer::updateCheckState()
{
	if (!_checkpointMenu) return;
	auto gm = GameManager::getInstance();
	ax::Vec2 pos(gm->_practicePosX, gm->_practicePosY);
	if (pos.x == 0.f && pos.y == 0.f) pos = ax::Vec2(ax::Director::getInstance()->getVisibleSize().width * 0.5f, 40.f);
	_checkpointMenu->setPosition(pos);
	for (ax::Sprite* s : _checkpointSprites)
		if (s) s->setOpacity((uint8_t)(int)(gm->_practiceOpacity * 255.f));
}

// UILayer::onCheck (2.2081 0x4ce060): a checkpoint at the end of the next update (+0x3a64)
void UILayer::onCheck(ax::Object*)
{
	auto pl = PlayLayer::getInstance();
	if (!pl || !pl->_isPracticeMode) return;
	pl->_tryPlaceCheckpoint = true;
	pl->removePendingCheckpoint();
}

// UILayer::onDeleteCheck (2.2081 0x4ce0e0): the newest checkpoint goes
void UILayer::onDeleteCheck(ax::Object*)
{
	auto pl = PlayLayer::getInstance();
	if (pl && pl->_isPracticeMode) pl->removeCheckpoint(false);
}

// UILayer::onPause (:84865-84877): at most 3 pauses in quick succession (PlayLayer +1524, leaks one every 121 ticks)
void UILayer::onPause(ax::Object*)
{
	auto pl = PlayLayer::getInstance();
	if (!pl || pl->_pauseCount <= 2)
		doPause();
}

void UILayer::doPause()
{
	resetUINodeState();   // :84839
	if (auto pl = PlayLayer::getInstance())
	{
		pl->pauseGame(false);
		++pl->_pauseCount;
	}
}

// the pause button fades out while paused
void UILayer::toggleMenuVisibility(bool visible)
{
	resetUINodeState();   // :85336
	_pauseBtn->getSprite()->setOpacity(visible ? 75 : 0);
}

void UILayer::enableMenu() { _pauseBtn->setEnabled(true); }
void UILayer::disableMenu() { _pauseBtn->setEnabled(false); }

bool UILayer::onPointerDown(ax::PointerEvent* event)
{
	auto pl = PlayLayer::getInstance();
	// UILayer::ccTouchBegan (:85666), platformer on a touch device: dpad nodes first, else the jump half (left with gv 0113)
	if (_platformerMode && _touchUI && pl)
	{
		const ax::Vec2 loc = convertToNodeSpace(event->getLocation());
		const bool leftHalf = loc.x <= ax::Director::getInstance()->getVisibleSize().width * 0.5f;
		if (_dualUI)
		{
			if (_uiEnabled) processUINodesTouch(0, event);
			return true;
		}
		if (_uiEnabled && processUINodesTouch(0, event)) return true;
		if (_uiEnabled && (_jumpTouch[0] != -1 || _flipControls != leftHalf)) return true;
		_jumpTouch[0] = event->getPointerId();
		queueButton(1, true, false);
		return true;
	}
	if (pl) pl->_jumpPointersHeld.insert(event->getPointerId());   // (+0x248: the touch holding the jump)
	if (ax::latprobe::on())
		ax::latprobe::record('C', ax::latprobe::g_frame.load(), ax::latprobe::now());
	if (pl->queueButton(true, true, 0))
		return true;
	pl->_latPending = ax::latprobe::on();
	pl->_taps++;
	pl->_player1->pushButton();
	if (pl->_isDualMode) pl->_player2->pushButton();
	pl->buttonEdge(true);
	return true;
}

// UILayer::ccTouchMoved (:85763)
void UILayer::onPointerMove(ax::PointerEvent* event)
{
	if (_platformerMode && _touchUI) processUINodesTouch(1, event);
}

void UILayer::onPointerUp(ax::PointerEvent* event)
{
	auto pl = PlayLayer::getInstance();
	// UILayer::ccTouchEnded (:85803), platformer on a touch device
	if (_platformerMode && _touchUI && pl)
	{
		if (!_dualUI && _jumpTouch[0] == event->getPointerId())
		{
			_jumpTouch[0] = -1;
			queueButton(1, false, false);
			return;
		}
		processUINodesTouch(2, event);
		return;
	}
	if (pl) pl->_jumpPointersHeld.erase(event->getPointerId());
	if (pl->queueButton(false, true, 0))
		return;
	pl->_player1->releaseButton();
	if (pl->_isDualMode) pl->_player2->releaseButton();
	pl->buttonEdge(false);
}

// ---------------------------------------------------------------- platformer touch controls (GD mobile)

GJUINode* GJUINode::create(const UIButtonConfig& config)
{
	auto n = new (std::nothrow) GJUINode();
	if (n && n->init(config))
	{
		n->autorelease();
		return n;
	}
	delete n;
	return nullptr;
}

// GJUINode::init (:85982)
bool GJUINode::init(const UIButtonConfig& config)
{
	if (!ax::Node::init()) return false;
	const char* first = config.m_oneButton ? "PBtn_Jump_001.png" : config.m_split ? "PBtn_Jump_001.png" : "PBtn_Move_001.png";
	m_firstSprite = ax::Sprite::createWithSpriteFrameName(first);
	addChild(m_firstSprite, 1);
	if (!config.m_oneButton)
	{
		m_secondSprite = ax::Sprite::createWithSpriteFrameName(config.m_split ? "PBtn_Jump_001.png" : "PBtn_Move_001.png");
		m_secondSprite->setFlippedX(true);
		addChild(m_secondSprite, 1);
	}
	m_split = config.m_split;
	m_oneButton = config.m_oneButton;
	m_player2 = config.m_player2;
	updateSize((float)config.m_width, (float)config.m_height);
	updateButtonPositions();
	updateDragRadius(config.m_radius);
	updateDeadzone((int)config.m_deadzone);
	toggleModeB(config.m_modeB);
	updateButtonScale(config.m_scale);
	setButtonOpacity((uint8_t)config.m_opacity);
	setPosition(config.m_position);
	m_snap = config.m_snap;
	m_swiping = false;
	return true;
}

// GJUINode::loadFromConfig (:86110): player 2's controls are mirrored about the screen's centre line
void GJUINode::loadFromConfig(const UIButtonConfig& config)
{
	updateSize((float)config.m_width, (float)config.m_height);
	updateDragRadius(config.m_radius);
	updateDeadzone((int)config.m_deadzone);
	toggleModeB(config.m_modeB);
	m_snap = config.m_snap;
	updateButtonScale(config.m_scale);
	setButtonOpacity((uint8_t)config.m_opacity);
	m_oneButton = config.m_oneButton;
	m_split = config.m_split;
	m_player2 = config.m_player2;
	updateButtonFrames();
	if (!config.m_player2)
		setPosition(config.m_position);
	else
		setPosition(ax::Vec2(ax::Director::getInstance()->getVisibleSize().width - config.m_position.x, config.m_position.y));
}

// GJUINode::saveToConfig (inverse of loadFromConfig): a player 2 node's position is stored unmirrored
void GJUINode::saveToConfig(UIButtonConfig& config) const
{
	config.m_width = (int)m_rect.size.width;
	config.m_height = (int)m_rect.size.height;
	config.m_deadzone = m_deadzone;
	config.m_scale = getButtonScale();
	config.m_opacity = (int)getOpacity();
	config.m_radius = m_radius;
	config.m_modeB = m_modeB;
	config.m_snap = m_snap;
	config.m_oneButton = m_oneButton;
	config.m_split = m_split;
	config.m_player2 = m_player2;
	ax::Vec2 p = getPosition();
	if (m_player2) p.x = ax::Director::getInstance()->getVisibleSize().width - p.x;
	config.m_position = p;
}

// GJUINode::updateButtonFrames (:84216)
void GJUINode::updateButtonFrames()
{
	auto cache = ax::SpriteFrameCache::getInstance();
	const char* first = m_modeB ? "PBtn_Arrow_001.png" : m_oneButton ? "PBtn_Jump_001.png" : m_split ? "PBtn_Jump_001.png" : "PBtn_Move_001.png";
	if (auto f = cache->getSpriteFrameByName(first)) m_firstSprite->setSpriteFrame(f);
	if (m_secondSprite)
		if (auto f = cache->getSpriteFrameByName(m_split ? "PBtn_Jump_001.png" : "PBtn_Move_001.png")) m_secondSprite->setSpriteFrame(f);
}

// GJUINode::updateSize (:84280): at least 10 x 10, centred on the node
void GJUINode::updateSize(float w, float h)
{
	if (w <= 10.f) w = 10.f;
	if (h <= 10.f) h = 10.f;
	m_rect = ax::Rect(-(w * 0.5f), -(h * 0.5f), w, h);
}

// GJUINode::updateButtonPositions (:84387): the two arrows either side of the centre, `radius` apart
void GJUINode::updateButtonPositions()
{
	if (!m_secondSprite) return;
	if (m_modeB)
	{
		m_firstSprite->setPosition(ax::Vec2(0.f, 0.f));
		return;
	}
	const float w = m_firstSprite->getScale() * m_firstSprite->getContentSize().width;
	m_firstSprite->setPosition(ax::Vec2(-(w * 0.5f) - m_radius, 0.f));
	m_secondSprite->setPosition(ax::Vec2(m_radius + w * 0.5f, 0.f));
}

void GJUINode::updateDragRadius(float r)   // :84442
{
	m_radius = r <= 0.f ? 0.f : r;
	updateButtonPositions();
}

void GJUINode::updateButtonScale(float s)   // :84467
{
	if (s <= 0.1f) s = 0.1f;
	m_firstSprite->setScale(s);
	if (m_secondSprite) m_secondSprite->setScale(s);
	updateButtonPositions();
}

// GJUINode::toggleModeB (:85870): mode B hides both arrows until a touch places the range arrow
void GJUINode::toggleModeB(bool modeB)
{
	if (!m_secondSprite) return;
	m_modeB = modeB;
	m_firstSprite->setVisible(!modeB);
	m_secondSprite->setVisible(!m_modeB);
	updateButtonFrames();
}

void GJUINode::setButtonOpacity(uint8_t o)   // :85957
{
	m_firstSprite->setOpacity(o);
	if (m_secondSprite) m_secondSprite->setOpacity(o);
}

// GJUINode::activeRangeTouchTest (:84498): mode B - the range arrow follows the finger past `radius`
int GJUINode::activeRangeTouchTest(ax::Vec2 p)
{
	float x = m_firstSprite->getPositionX(), y = p.y + 40.f;
	const float d = p.x - m_firstSprite->getPositionX();
	int r;
	if (std::fabs(d) >= m_deadzone)
	{
		if (std::fabs(d) > m_radius) x = d > 0.f ? p.x - m_radius : p.x + m_radius;
		r = d <= 0.f ? 2 : 3;
	}
	else
		r = 0;
	const float hw = m_rect.size.width * 0.5f, hh = m_rect.size.height * 0.5f;
	x = std::max(-hw, std::min(hw, x));
	y = std::max(40.f - hh, std::min(hh + 40.f, y));
	m_firstSprite->setVisible(true);
	m_firstSprite->setPosition(ax::Vec2(x, y));
	return r;
}

// GJUINode::activeTouchTest (:84596)
int GJUINode::activeTouchTest(ax::Vec2 p)
{
	if (m_modeB) return activeRangeTouchTest(p);
	if (std::fabs(p.x) < m_deadzone) return 5;
	return p.x < 0.f ? 2 : 3;
}

void GJUINode::updateRangePos(ax::Vec2 p)   // :84636
{
	m_firstSprite->setPosition(p + ax::Vec2(0.f, 40.f));
	m_firstSprite->setVisible(true);
	m_swiping = true;
}

// GJUINode::touchTest (:84668), the point in node space
int GJUINode::touchTest(ax::Vec2 p)
{
	if (!m_rect.containsPoint(p)) return 0;
	if (m_oneButton) return 1;
	if (m_modeB && (m_snap || !m_swiping))
	{
		updateRangePos(p);
		return 5;
	}
	return activeTouchTest(p);
}

// GJUINode::toggleHighlight (:84711): a pressed arrow is tinted (150, 150, 150)
void GJUINode::toggleHighlight(int button, bool on)
{
	ax::Sprite* s;
	if (m_modeB)
	{
		on = false;
		s = m_firstSprite;
	}
	else
		s = button == 3 ? m_secondSprite : m_firstSprite;
	if (s) s->setColor(on ? ax::Color32(150, 150, 150) : ax::Color32(255, 255, 255));
}

void GJUINode::highlightButton(int button)   // :85463
{
	if (m_modeB) return;
	toggleHighlight(button, true);
	toggleHighlight(button == 2 ? 3 : 2, false);
}

void GJUINode::touchEnded()   // :85430
{
	m_touchID = -1;
	toggleHighlight(2, false);
	if (m_modeB)
	{
		if (m_snap) m_firstSprite->setVisible(false);
	}
	else
		toggleHighlight(3, false);
	m_currentButton = 0;
}

void GJUINode::resetState()   // :84764
{
	m_moving = false;
	m_touchID = -1;
	m_swiping = false;
	toggleHighlight(2, false);
	toggleHighlight(3, false);
}

// getDpadSetting (:84047) + GameManager::prepareDPadSettings (:112988): the reset value of a global dpad index
// (960 single dpad, 1000 / 1040 two-player dpads, 1080 / 1120 two-player jump buttons)
static UIButtonConfig dpadDefault(int i)
{
	UIButtonConfig c;
	switch (i)
	{
	case 3: c.resetOneBtn(); break;                           // +1080: +1116 oneButton (resetOneBtn sets it)
	case 4: c.resetOneBtn(); c.m_player2 = true; break;       // +1120: +1156 oneButton, +1157 player2
	case 2: c.m_player2 = true; break;                        // +1040: +1077 player2
	default: break;                                           // +960 / +1000
	}
	return c;
}

// the global dpad table (GameManager +0x524..+0x5c4): an entry the editor set replaces the default one
static UIButtonConfig s_dpadOverride[5];
static bool s_dpadHasOverride[5] = {false, false, false, false, false};
// the saved slots 1..3 (GameManager::saveDPadLayout): [dual][slot - 1][index], with a flag per slot
static UIButtonConfig s_dpadSlot[2][3][5];
static bool s_dpadSlotSaved[2][3] = {};
static bool s_dpadSlotFlip[3] = {};   // a single-player slot's gv 0113 (the flipped jump half)

// GameManager::dpadConfigToString (Android 2.2091 0x729b28): ','-separated, floats as %g
static std::string dpadConfigToString(const UIButtonConfig& c)
{
	std::string s = fmt::format("{},{},{},{},{},{}", c.m_width, c.m_height, fmt::format("{:g}", c.m_scale), c.m_opacity,
								fmt::format("{:g}", c.m_position.x), fmt::format("{:g}", c.m_position.y));
	if (!c.m_oneButton)
		s += fmt::format(",{},{},{},{},{}", (int)c.m_modeB, fmt::format("{:g}", c.m_deadzone), fmt::format("{:g}", c.m_radius),
						 (int)c.m_snap, (int)c.m_split);
	return s;
}

static std::vector<std::string> dpadSplit(const std::string& s, char sep)
{
	std::vector<std::string> out;
	size_t a = 0;
	for (size_t b; (b = s.find(sep, a)) != std::string::npos; a = b + 1) out.push_back(s.substr(a, b - a));
	out.push_back(s.substr(a));
	return out;
}

// GameManager::loadDpadFromString (Android 0x71ac0c): fewer than 6 fields leave the config as it is
static bool loadDpadFromString(UIButtonConfig& c, const std::string& str)
{
	const auto f = dpadSplit(str, ',');
	if (str.empty() || f.size() < 6) return false;
	c.m_width = std::atoi(f[0].c_str());
	c.m_height = std::atoi(f[1].c_str());
	c.m_scale = (float)std::atof(f[2].c_str());
	c.m_opacity = (int)std::atof(f[3].c_str());
	c.m_position.x = (float)std::atoi(f[4].c_str());
	c.m_position.y = (float)std::atoi(f[5].c_str());
	if (f.size() > 10)
	{
		c.m_modeB = std::atoi(f[6].c_str()) != 0;
		c.m_deadzone = (float)std::atof(f[7].c_str());
		c.m_radius = (float)std::atof(f[8].c_str());
		c.m_snap = std::atoi(f[9].c_str()) != 0;
		c.m_split = std::atoi(f[10].c_str()) != 0;
	}
	return true;
}

// GameManager::encodeDataTo / dataLoaded (Android 2.2091) save keys: "dpad01".."dpad05" = the table entries,
// "dpadLayout01..03" / "dpadLayoutDual01..03" = the slots; an entry never set is not written
static const char* const kDpadSlotKeys[2][3] = {{"dpadLayout01", "dpadLayout02", "dpadLayout03"},
												  {"dpadLayoutDual01", "dpadLayoutDual02", "dpadLayoutDual03"}};
static void dpadEnsureLoaded()
{
	static bool loaded = false;
	if (loaded) return;
	loaded = true;
	auto* gm = GameManager::getInstance();
	for (int i = 0; i < 5; i++)
	{
		UIButtonConfig c = dpadDefault(i);
		if (loadDpadFromString(c, gm->get<std::string>(fmt::format("dpad0{}", i + 1))))
		{
			s_dpadOverride[i] = c;
			s_dpadHasOverride[i] = true;
		}
	}
	for (int d = 0; d < 2; d++)
		for (int slot = 0; slot < 3; slot++)
		{
			const std::string str = gm->get<std::string>(kDpadSlotKeys[d][slot]);
			if (str.empty()) continue;
			const auto parts = dpadSplit(str, ';');
			if (d == 0 && parts.size() > 1)
			{
				s_dpadSlot[0][slot][0] = dpadDefault(0);
				loadDpadFromString(s_dpadSlot[0][slot][0], parts[0]);
				s_dpadSlotFlip[slot] = std::atoi(parts[1].c_str()) != 0;
				s_dpadSlotSaved[0][slot] = true;
			}
			else if (d == 1 && parts.size() > 3)
			{
				for (int i = 1; i <= 4; i++)
				{
					s_dpadSlot[1][slot][i] = dpadDefault(i);
					loadDpadFromString(s_dpadSlot[1][slot][i], parts[i - 1]);
				}
				s_dpadSlotSaved[1][slot] = true;
			}
		}
}

static void dpadPersist()
{
	auto* gm = GameManager::getInstance();
	for (int i = 0; i < 5; i++)
		gm->set<std::string>(fmt::format("dpad0{}", i + 1), s_dpadHasOverride[i] ? dpadConfigToString(s_dpadOverride[i]) : std::string());
	for (int slot = 0; slot < 3; slot++)
	{
		gm->set<std::string>(kDpadSlotKeys[0][slot], s_dpadSlotSaved[0][slot]
			? dpadConfigToString(s_dpadSlot[0][slot][0]) + ";" + std::to_string((int)s_dpadSlotFlip[slot]) : std::string());
		std::string dual;
		if (s_dpadSlotSaved[1][slot])
			for (int i = 1; i <= 4; i++) dual += (i > 1 ? ";" : "") + dpadConfigToString(s_dpadSlot[1][slot][i]);
		gm->set<std::string>(kDpadSlotKeys[1][slot], dual);
	}
	gm->save();
}

UIButtonConfig gameDpadIndexSetting(int index)
{
	dpadEnsureLoaded();
	if (index < 0 || index > 4) return UIButtonConfig();
	return s_dpadHasOverride[index] ? s_dpadOverride[index] : dpadDefault(index);
}

void setGameDpadIndexSetting(int index, const UIButtonConfig& config)
{
	dpadEnsureLoaded();
	if (index < 0 || index > 4) return;
	s_dpadOverride[index] = config;
	s_dpadHasOverride[index] = true;
	dpadPersist();
}

// GameManager::resetDPadSettings (the single set is index 0, the two-player set 1..4)
void resetGameDpadSettings(bool dual)
{
	dpadEnsureLoaded();
	for (int i = dual ? 1 : 0; i <= (dual ? 4 : 0); i++) s_dpadHasOverride[i] = false;
	dpadPersist();
}

// GameManager::saveDPadLayout: the set's current entries go to the slot (a single-player slot with gv 0113)
void saveDPadLayoutSlot(int slot, bool dual)
{
	dpadEnsureLoaded();
	if (slot < 1 || slot > 3) return;
	const int d = dual ? 1 : 0;
	for (int i = dual ? 1 : 0; i <= (dual ? 4 : 0); i++) s_dpadSlot[d][slot - 1][i] = gameDpadIndexSetting(i);
	if (!dual) s_dpadSlotFlip[slot - 1] = GameManager::getInstance()->getGameVariable("0113");
	s_dpadSlotSaved[d][slot - 1] = true;
	dpadPersist();
}

// GameManager::loadDPadLayout: an empty slot loads nothing; a single-player slot also sets gv 0113
bool loadDPadLayoutSlot(int slot, bool dual)
{
	dpadEnsureLoaded();
	if (slot < 1 || slot > 3) return false;
	const int d = dual ? 1 : 0;
	if (!s_dpadSlotSaved[d][slot - 1]) return false;
	for (int i = dual ? 1 : 0; i <= (dual ? 4 : 0); i++)
	{
		s_dpadOverride[i] = s_dpadSlot[d][slot - 1][i];
		s_dpadHasOverride[i] = true;
	}
	if (!dual) GameManager::getInstance()->setGameVariable("0113", s_dpadSlotFlip[slot - 1]);
	dpadPersist();
	return true;
}

// the dpad node i of a set: the single player's (dual false, index i) or the two-player set (index i + 1)
static UIButtonConfig dpadSetting(int i, bool dual)
{
	return gameDpadIndexSetting(dual ? i + 1 : i);
}

// a level's touch slot as the UIButtonConfig GJUINode loads (the slot starts with the same fields, GD passes it as is)
UIButtonConfig buttonConfigFromSlot(const LevelTouchSlot& s)
{
	UIButtonConfig c;
	c.m_width = s.width;
	c.m_height = s.height;
	c.m_deadzone = s.deadzone;
	c.m_scale = s.scale;
	c.m_opacity = s.opacity;
	c.m_radius = s.radius;
	c.m_modeB = s.modeB;
	c.m_snap = s.snap;
	c.m_position = s.position;
	c.m_oneButton = s.oneButton;
	c.m_player2 = s.player2;
	c.m_split = s.split;
	return c;
}

UIButtonConfig gameDpadSetting(int i, bool dual)
{
	return dpadSetting(i, dual);
}

// UILayer::refreshDpad (:86152); with a level's custom layout the flip is the level's own
void UILayer::refreshDpad()
{
	if (!_platformerMode) return;
	const bool customFlip = _levelControls && !_levelControls->slots.empty();
	if (!customFlip) _flipControls = GameManager::getInstance()->getGameVariable("0113");
	const int n = _dualUI ? 4 : 1;
	for (int i = 0; i < n && i < (int)_uiNodes.size(); i++) _uiNodes[i]->loadFromConfig(dpadSetting(i, _dualUI));
}

// UILayer::~UILayer: the level's binds must not outlive the level (the global table is the one that is saved)
UILayer::~UILayer()
{
	GJKeybindManager::setLevelOverride(nullptr);
	delete _levelControls;
}

// UILayer::resolveLevelControls (Android 0x6f0138): with custom controls (GJGameLevel +0x730 == 1) and a shipped
// config (+0x718) its touch slots replace the dpad layouts node by node, then the binds apply
void UILayer::resolveLevelControls()
{
	delete _levelControls;
	_levelControls = nullptr;
	if (auto pl = PlayLayer::getInstance())
	{
		if (GJGameLevel* level = pl->getLevel(); level && level->_controlsSource == 1 && !level->_controlsB64.empty())
			_levelControls = LevelControlConfig::createFromB64(level->_controlsB64);
	}

	const bool custom = _levelControls && !_levelControls->slots.empty();
	if (custom)
		_flipControls = _levelControls->jumpFlip != 0;
	else
		_flipControls = GameManager::getInstance()->getGameVariable("0113");

	placeUINodes();
	refreshDpad();
	applyLevelBindings(_levelControls);
	_jumpTouch[0] = -1;   // the jump touches (+0x248 / +0x24c = -1) and the node states reset
	_jumpTouch[1] = -1;
	resetUINodeState();
}

// the platformer nodes at the level's custom slots (resolved for the screen size) or the dpad layouts
void UILayer::placeUINodes()
{
	const bool custom = _levelControls && !_levelControls->slots.empty();
	if (_platformerMode)
	{
		const auto visible = ax::Director::getInstance()->getVisibleSize();
		const int n = _dualUI ? 4 : 1;
		for (int i = 0; i < n && i < (int)_uiNodes.size(); i++)
		{
			if (custom && i < (int)_levelControls->slots.size())
			{
				auto resolved = _levelControls->resolveSlot(_levelControls->slots[i], visible.width, visible.height);
				_uiNodes[i]->loadFromConfig(buttonConfigFromSlot(resolved));
			}
			else
			{
				_uiNodes[i]->loadFromConfig(dpadSetting(i, _dualUI));
			}
		}
	}
}

// the window was resized: the pause button, the practice buttons and the platformer controls follow the new screen
void UILayer::relayoutForWindow()
{
	const auto win = ax::Director::getInstance()->getVisibleSize();
	const bool flipPause = GameManager::getInstance()->getGameVariable("0015");
	_pauseMenu->setPosition(flipPause ? 15.f : win.width - 15.f, win.height - 15.f);
	updateCheckState();
	placeUINodes();
	refreshDpad();
}

// UILayer::applyLevelBindings: the config's Jump / Move binds (0x2711-0x2716) override actionsForKey; null removes it
void UILayer::applyLevelBindings(const LevelControlConfig* config)
{
	if (!config)
	{
		GJKeybindManager::setLevelOverride(nullptr);
		return;
	}
	std::map<int, std::vector<int>> binds;
	for (const LevelKeybindSet* set : {&config->keyboard, &config->controller})
		for (const auto& [chord, actions] : set->actionsByChord)
			for (int action : actions)
				if (action >= 0x2711 && action <= 0x2716)
					binds[chord].push_back(action);
	GJKeybindManager::setLevelOverride(&binds);
}

// UILayer::togglePlatformerMode (:86202): Android shows the dpads; PC 2.2081 (0x4cd610) hides every node
void UILayer::togglePlatformerMode(bool on)
{
	_platformerMode = on;
	if (on)
		resolveLevelControls();   // the level's custom layout and binds (none on a level without them)
	else
		applyLevelBindings(nullptr);
	refreshDpad();
	updateUINodeVisibility(on && _touchUI);
}

// UILayer::updateUINodeVisibility (:84088)
void UILayer::updateUINodeVisibility(bool on)
{
	for (size_t i = 0; i < _uiNodes.size(); i++) _uiNodes[i]->setVisible(on ? (i == 0 ? true : _dualUI) : false);
}

void UILayer::updateDualMode(bool dual)   // :86495
{
	if (_dualUI == dual) return;
	_dualUI = dual;
	togglePlatformerMode(_platformerMode);
}

void UILayer::resetUINodeState()   // :84787
{
	for (GJUINode* n : _uiNodes) n->resetState();
}

void UILayer::queueButton(int button, bool down, bool player2)
{
	if (auto pl = PlayLayer::getInstance()) pl->uiButton(button, down, !player2);
}

// UILayer::processUINodeTouch (:85497): phase 0 began, 1 moved, 2 ended
bool UILayer::processUINodeTouch(int phase, intptr_t touchID, ax::Vec2 location, GJUINode* node)
{
	if (phase == 0)
	{
		const int r = node->touchTest(node->convertToNodeSpace(location));
		if (!r) return false;
		node->m_touchID = touchID;
		if (r == 1)
		{
			node->toggleHighlight(1, true);
			queueButton(1, true, node->m_player2);
			return true;
		}
		if (r != 2 && r != 3)
		{
			node->m_currentButton = 0;
			node->m_moving = true;
			return true;
		}
		node->toggleHighlight(r, true);
		queueButton(r, true, node->m_player2);
		queueButton(5, true, node->m_player2);
		node->m_currentButton = r;
		return true;
	}
	if (node->m_touchID != touchID) return false;
	if (phase == 2)
	{
		if (node->m_oneButton)
			queueButton(1, false, node->m_player2);
		else
		{
			queueButton(node->m_currentButton, false, node->m_player2);
			queueButton(5, false, node->m_player2);
		}
		node->touchEnded();
		return true;
	}
	if (node->m_oneButton || node->m_split) return true;
	const int active = node->activeTouchTest(node->convertToNodeSpace(location));
	if (active != 2 && active != 3)
	{
		if (!node->m_moving)
		{
			node->m_moving = true;
			queueButton(node->m_currentButton, false, node->m_player2);
			if (!node->m_modeB) node->touchEnded();
			node->m_currentButton = 0;
		}
		return true;
	}
	if (node->m_currentButton != active)
	{
		node->m_moving = false;
		node->highlightButton(active);
		queueButton(active, true, node->m_player2);
		queueButton(node->m_currentButton, false, node->m_player2);
		node->m_currentButton = active;
	}
	return true;
}

bool UILayer::processUINodesTouch(int phase, ax::PointerEvent* event)   // :85622
{
	const int n = _dualUI ? 4 : 1;
	for (int i = 0; i < n && i < (int)_uiNodes.size(); i++)
		if (processUINodeTouch(phase, event->getPointerId(), event->getLocation(), _uiNodes[i])) return true;
	return false;
}

void UILayer::showTextAlert(std::string text, bool on, bool noSuffix)
{
	if (!noSuffix) text += on ? "On" : "Off";
	auto* popup = TextAlertPopup::create(text, 0.6f, 0.6f, 100, "chatFont.fnt");
	popup->setLabelColor(ax::Color32(0, 255, 0, 255));
	popup->setAlertPosition({0.f, 1.f}, {20.f, -20.f});
	addChild(popup, 100);
}
