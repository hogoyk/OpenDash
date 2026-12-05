#include "MenuGameLayer.h"

#include <algorithm>
#include <cmath>

#include "AppDelegate.h"
#include "CircleWave.h"
#include "GameManager.h"
#include "GroundLayer.h"
#include "PlayerObject.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/rand.h"

USING_NS_AX;

// rand() * 4.6566e-10 on Android, rand() / 32767 in the PC build (resetPlayer 0x332999: divss by 32767)
static float rand01()
{
	return GameToolbox::randomInt(0, 32767) / 32767.f;
}

// the icon rolls of resetPlayer (PC 0x332a00..: lroundf(rand01 * countForType), never below 1)
static int randomIcon(int iconType)
{
	return std::max(1, (int)std::floor(rand01() * (float)GameManager::countForType(iconType) + 0.5f));
}

void MenuGameLayer::Tint::start(const unsigned char* target)
{
	for (int i = 0; i < 3; i++) { from[i] = cur[i]; to[i] = target[i]; }
	elapsed = 0.f;
}

// CCTintTo::update: from + (to - from) * t, written as bytes
void MenuGameLayer::Tint::step(float dt)
{
	elapsed += dt;
	const float t = duration > 0.f ? std::min(1.f, elapsed / duration) : 1.f;
	for (int i = 0; i < 3; i++)
		cur[i] = (unsigned char)(from[i] + (to[i] - from[i]) * t);
}

// MenuGameLayer::getBGColor (:237020): 0 = (0,102,255), 1..5 = colorForIdx(7..11), 6 = (1), 7 = (3);
// anything higher wraps modulo 8
void MenuGameLayer::bgColorFor(int idx, unsigned char* out)
{
	static const int kIdx[8] = {-1, 7, 8, 9, 10, 11, 1, 3};
	idx %= 8;
	const Color32 c = kIdx[idx] < 0 ? Color32(0, 102, 255, 255) : GameToolbox::colorForIdx(kIdx[idx]);
	out[0] = c.r; out[1] = c.g; out[2] = c.b;
}

bool MenuGameLayer::init()
{
	if (!ax::Node::init()) return false;

	auto dir = Director::getInstance();
	const Size winSize = dir->getVisibleSize();

	// :237738-237780: the BG texture (REPEAT both ways), z -100, scale max(W/480, H/320), colour getBGColor(0);
	// the rect is doubled so the wrap never shows a seam
	bgSprite = Sprite::create(GameToolbox::getTextureString("game_bg_01_001.png"));
	bgSprite->setStretchEnabled(false);
	const Texture2D::TexParams texParams = {
		.minFilter = ax::rhi::SamplerFilter::LINEAR,
		.magFilter = ax::rhi::SamplerFilter::LINEAR,
		.sAddressMode = ax::rhi::SamplerAddressMode::REPEAT,
		.tAddressMode = ax::rhi::SamplerAddressMode::REPEAT
	};
	bgSprite->getTexture()->setTexParameters(texParams);
	addChild(bgSprite, -100);
	bgSprite->setAnchorPoint({0.f, 0.f});
	const float bgScale = std::max(winSize.width / 480.f, winSize.height / 320.f);
	bgSprite->setScale(bgScale);
	unsigned char c0[3];
	bgColorFor(0, c0);
	_colorIdx++;   // :237757 ++this+82: the first updateColor tints to index 1
	bgSprite->setColor(Color32(c0[0], c0[1], c0[2], 255));
	bgSprite->setOpacity(255);
	Rect rect = bgSprite->getTextureRect();
	_bgW = rect.size.width * bgSprite->getScaleX();
	rect.size.width += rect.size.width;
	bgSprite->setTextureRect(rect);
	for (Tint* t : {&_bgTint, &_bodyTint, &_grassTint})
		for (int i = 0; i < 3; i++) t->cur[i] = t->from[i] = t->to[i] = c0[i];

	// :237785: GJGroundLayer::create(ground id, 1) z 100 at (0, 90) - GroundLayer's origin is the surface
	groundLayer = GroundLayer::create(1, 1);
	groundLayer->setPosition({0.f, 90.f});
	addChild(groundLayer, 100);

	// :237797-237831: PlayerObject::create(1,1,...) z 60, random colours, glow colour, at (0, 105)
	player = PlayerObject::create(1, this);
	addChild(player, 60);
	player->setPosition({0.f, 105.f});
	player->setMainColor(GameToolbox::colorForIdx((int)(rand01() * 108.f)));
	player->setSecondaryColor(GameToolbox::colorForIdx((int)(rand01() * 108.f)));
	player->updateGlowColor();
	player->setHasGlow(false);   // GameManager +656 (playerGlow) is zeroed while the bot is built

	scheduleUpdate();
	schedule(AX_SCHEDULE_SELECTOR(MenuGameLayer::tryJump), 0.25f);     // :237875 (1048576000 = 0.25)
	schedule(AX_SCHEDULE_SELECTOR(MenuGameLayer::updateColor), 5.f);   // :237881 (1084227584 = 5.0)
	updateColor(0.f);
	resetPlayer();

	auto listener = PointerEventListener::create();
	listener->onPointerHitTest = [](ax::PointerEvent*, const ax::Camera*, ax::Vec3*) -> bool { return true; };
	listener->onPointerDown = [this](ax::PointerEvent* e) -> bool { return this->onPointerDown(e); };
	dir->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, this);

	return true;
}

// MenuGameLayer::updateColor (:237087): every 5 s the BG tints to the next getBGColor over 4 s; the ground
// body to 0.8 x that (0.6 x when the ground has a grass layer), the grass to the colour itself
void MenuGameLayer::updateColor(float)
{
	unsigned char c[3];
	bgColorFor(_colorIdx, c);
	_colorIdx++;
	_bgTint.start(c);
	const float k = groundLayer->_grassNode ? 0.6f : 0.8f;
	const unsigned char body[3] = {(unsigned char)(float)(c[0] * k), (unsigned char)(float)(c[1] * k), (unsigned char)(float)(c[2] * k)};
	_bodyTint.start(body);
	_grassTint.start(c);
}

// MenuGameLayer::updateColors (:236985): the tinted nodes' colours pushed into the ground tiles; the BG
// sprite is itself the tinted node. setColor(Color32) clobbers the opacity, so it is restored.
void MenuGameLayer::updateColors()
{
	bgSprite->setColor(Color32(_bgTint.cur[0], _bgTint.cur[1], _bgTint.cur[2], 255));
	bgSprite->setOpacity(255);
	groundLayer->updateGroundColors(Color32(_bodyTint.cur[0], _bodyTint.cur[1], _bodyTint.cur[2], 255),
									Color32(_grassTint.cur[0], _grassTint.cur[1], _grassTint.cur[2], 255));
}

bool MenuGameLayer::playerIsFlying() const
{
	return player->_currentGamemode == PlayerGamemodeShip || player->_currentGamemode == PlayerGamemodeUFO ||
		   player->_currentGamemode == PlayerGamemodeWave;
}

// PlayerObject::pushButton / releaseButton return outside a PlayLayer, so the bot's press state is written
// here; the cube's immediate updateJump(0) is the next update() instead.
void MenuGameLayer::menuPush()
{
	if (!player->_jumpBuffered) player->placeStreakPoint();   // a fresh press = a wave-trail corner
	player->m_bIsHolding = true;
	player->_hasJustHeld = true;
	player->_jumpBuffered = true;
	player->_stateRingJump = true;
	player->_padRingRelated = false;
}

void MenuGameLayer::menuRelease()
{
	if (player->_jumpBuffered) player->placeStreakPoint();
	player->_hasJustHeld = false;
	player->m_bIsHolding = false;
	player->_jumpBuffered = false;
	player->_stateRingJump = false;
	player->_robotBoostKilled = true;
}

// MenuGameLayer::tryJump (:236798): the chance of pressing this tick depends on the mode and height.
void MenuGameLayer::tryJump(float)
{
	const auto dir = Director::getInstance();
	const float winH = dir->getVisibleSize().height;
	const float bottom = dir->getVisibleOrigin().y;
	const float y = player->getPositionY();
	float p = _destroyed ? 0.4f : 0.2f;
	switch (player->_currentGamemode)
	{
	case PlayerGamemodeShip:
		p = y < bottom + 90.f + 15.f + 100.f ? 0.3f : 0.f;
		break;
	case PlayerGamemodeBall:
	case PlayerGamemodeSpider:
		p = -1.f;
		break;
	case PlayerGamemodeUFO:
		p = y < bottom + 90.f + 15.f + 200.f ? 0.4f : 0.f;
		break;
	case PlayerGamemodeWave:
		if (y < bottom + 90.f + 75.f) p = 1.f;
		else p = y > winH - 75.f ? 0.f : 0.5f;
		break;
	default:
		break;
	}
	if (rand01() <= p && (player->_isOnGround2 || playerIsFlying()))
		menuPush();
	else
		menuRelease();
}

// MenuGameLayer::update (:237427). dt * 60 is the 60-scaled step PlayerObject::update expects.
void MenuGameLayer::update(float dt)
{
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32 || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
	// at most two updates per monitor refresh (the ship tilt and trails break at very high fps)
	if (_minDt == 0.f)
		_minDt = 0.5f / (float)std::max(60, AppDelegate::applicationGetRefreshRate());
	_pendingDt += dt;
	if (_pendingDt < _minDt) return;
	dt = _pendingDt;
	_pendingDt = 0.f;
#endif
	const auto dir = Director::getInstance();
	const float W = dir->getVisibleSize().width;
	const float bottom = dir->getVisibleOrigin().y;
	const float step = dt * 60.f;
	_time += dt;
	_bgTint.step(dt);
	_bodyTint.step(dt);
	_grassTint.step(dt);
	updateColors();

	// PlayerObject::update re-asserts "holding" for a bot past x = 500; undo it so tryJump alone decides the
	// press, keeping a ball's own flip release
	player->_shipRotRef = player->getPosition();
	const bool preBuf = player->_jumpBuffered, preHold = player->m_bIsHolding, preFlip = player->isGravityFlipped();
	player->update(step);
	if (player->getPositionX() >= 500.f)
	{
		player->_jumpBuffered = preBuf && player->isGravityFlipped() == preFlip;
		player->m_bIsHolding = preHold;
	}
	player->_totalTime = _time;   // +2144

	// the floor: bottom + 90 + half the ground box, less the mini adjustment (:237455-237470)
	const float floorY = bottom + 90.f + player->groundBoxHalf() - player->groundMiniAdj();
	if (player->getPositionY() < floorY)
	{
		player->setPosition(player->getPositionX(), floorY);
		player->hitGround(nullptr, false);
	}
	player->updateGroundRotation(step);   // PlayerObject::updateRotation (ship / UFO / wave tilt included)
	if (player->getPositionX() > W + 100.f)
		resetPlayer();

	// the world scroll: 5.77 * 0.9 per 60 Hz frame; BG at a tenth of it, wrapped into (-bgW, 0]
	const float dx = step * 5.77f * 0.9f;
	_scrollX += dx;
	float bx = -(_scrollX * 0.1f);
	while (bx < -_bgW) bx += _bgW;
	bgSprite->setPosition({bx, 0.f});
	groundLayer->scrollGround(-dx, 0.f);   // updateGroundPos(-scroll), wrapped by the tile width
}

// MenuGameLayer::resetPlayer (:237155; PC 0x332710): off-screen left at a random distance, new colours,
// glow 20 %, a random mode / icon / mini, a random speed.
void MenuGameLayer::resetPlayer()
{
	player->deactivateStreak(true);
	player->setPosition(-100.f - rand01() * 5.f * 100.f, player->getPositionY());
	player->toggleMini(false, true);   // togglePlayerScale(0, 0)
	player->setHasGlow(rand01() > 0.8f);
	player->setMainColor(GameToolbox::colorForIdx((int)(rand01() * 108.f)));
	player->setSecondaryColor(GameToolbox::colorForIdx((int)(rand01() * 108.f)));
	player->flipGravity(false, true);
	player->update(0.f);

	// the mode ladder (PC 0x3329b3..): a rung whose mode is already active falls to the next; the last is the
	// cube. Swing is not ported (rolls a cube); only cube / ball icons are re-rolled, the others keep the selection.
	const float r = rand01();
	const PlayerGamemode cur = player->_currentGamemode;
	if (r < 0.12f && cur != PlayerGamemodeShip)
	{
		player->setGamemode(PlayerGamemodeShip);
		player->setCubeFrame(randomIcon(kIconTypeCube));
	}
	else if (r < 0.24f && cur != PlayerGamemodeBall)
	{
		menuRelease();
		player->setGamemode(PlayerGamemodeBall);
		player->setBallFrame(randomIcon(kIconTypeBall));
	}
	else if (r < 0.36f && cur != PlayerGamemodeUFO)
	{
		player->setGamemode(PlayerGamemodeUFO);
		player->setCubeFrame(randomIcon(kIconTypeCube));
	}
	else if (r < 0.48f && cur != PlayerGamemodeWave)
		player->setGamemode(PlayerGamemodeWave);
	else if (r < 0.6f && cur != PlayerGamemodeRobot)
		player->setGamemode(PlayerGamemodeRobot);
	else if (r < 0.7f && cur != PlayerGamemodeSpider)
	{
		menuRelease();
		player->setGamemode(PlayerGamemodeSpider);
	}
	else
	{
		player->setGamemode(PlayerGamemodeCube);   // every toggle*Mode(false), then a random cube
		player->setCubeFrame(randomIcon(kIconTypeCube));
	}
	player->toggleMini(rand01() <= 0.1f, true);   // togglePlayerScale(rand <= 0.1, 0)
	player->updateGlowColor();

	// speed: <0.2 1.3x, <0.4 1.1x, <0.6 0.7x, <0.65 1.6x, else 0.9x (PC 0x33326f). The per-speed
	// x velocity / gravity / jump rows are PlayLayer::changePlayerSpeed's (GD updateTimeMod).
	struct SpeedRow { float speed; double xVel, yStart, gravity; };
	static const SpeedRow kRows[] = {
		{0.9f, 5.7700018882751465, 11.180031776428223, 0.9581990242004395},
		{0.7f, 5.980002, 10.620032, 0.940199},
		{1.1f, 5.870002, 11.420032, 0.957199},
		{1.3f, 6.000002, 11.230032, 0.961199},
		{1.6f, 6.000002, 11.230032, 0.961199},
	};
	const float s = rand01();
	const SpeedRow& row = s < 0.2f ? kRows[3] : s < 0.4f ? kRows[2] : s < 0.6f ? kRows[1] : s < 0.65f ? kRows[4] : kRows[0];
	player->m_dXVel = row.xVel;
	player->setPlayerSpeed(row.speed);
	player->setSpeedPhysics(row.gravity, row.yStart);
	player->updateRobotAnimationSpeed();

	if (player->_currentGamemode == PlayerGamemodeWave)
	{
		player->resetStreak();
		player->placeStreakPoint();
	}
}

// MenuGameLayer::destroyPlayer (:237527): the tapped bot explodes - explode_11 at volume 0.5, the
// explodeEffect particles and a 10 -> 90 circle wave in its fire colour - then is re-rolled.
void MenuGameLayer::destroyPlayer()
{
	_destroyed = true;
	GameToolbox::playEffect("explode_11.ogg", 0.5f);
	const Color32 c1 = player->fireColor1();
	if (auto ps = ParticleSystemQuad::create("explodeEffect.plist"))
	{
		ps->setPositionType(ParticleSystem::PositionType::GROUPED);   // setPositionType(2)
		addChild(ps, 1);
		ps->setAutoRemoveOnFinish(true);
		ps->setPosition(player->getPosition());
		ps->setStartColor({c1.r / 255.f, c1.g / 255.f, c1.b / 255.f, 1.f});
		ps->resetSystem();
	}
	if (auto cw = CircleWave::create(0.5f, c1, 10.f, 90.f, false, true))
	{
		cw->setPosition(player->getPosition());
		addChild(cw, 0);
	}
	resetPlayer();
}

// MenuGameLayer::ccTouchBegan (:237610): a touch right of x = 50 within 30 of the bot destroys it
// (the icon-specific achievements are not ported). The touch is always claimed.
bool MenuGameLayer::onPointerDown(ax::PointerEvent* event)
{
	const Vec2 p = convertToNodeSpace(event->getLocation());
	if (p.x > 50.f && p.distance(player->getPosition()) <= 30.f)
		destroyPlayer();
	return true;
}
