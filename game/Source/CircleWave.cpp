#include "CircleWave.h"
#include "GameToolbox/rand.h"
#include "GameToolbox/conv.h"
#include "axmol/base/Director.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionManager.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include <cmath>
#include <algorithm>
#include <cstdlib>

USING_NS_AX;

// kDrawNodeAdditive: GD draws straight colour with glBlendFunc(GL_SRC_ALPHA, GL_ONE) = rgb*a + dst. axmol's DrawNode
// premultiplies (rgb*a) in its vertex shader, so the same light is {ONE, ONE}.

CircleWave* CircleWave::create(float duration, Color32 color, float startRadius, float endRadius, bool fadeIn, bool filled,
							   float lineWidth, bool easeOut)
{
	auto* wave = new (std::nothrow) CircleWave();
	if (!wave || !wave->init(startRadius, endRadius, duration, fadeIn, easeOut))
	{
		delete wave;
		return nullptr;
	}
	wave->autorelease();
	wave->_color = Color32(color.r, color.g, color.b, 255);
	wave->_opacityMod = color.a / 255.f;
	wave->_filled = filled;
	wave->_lineWidth = lineWidth;
	return wave;
}

// CCCircleWave::init (0x46580): white, opacity 255 (0 with fadeIn), additive. fadeIn: the radius tweens linearly over
// the whole duration while the opacity rises to 255 in the first half and falls to 0 in the second; otherwise radius and
// opacity (255 -> 0) tween together, both in EaseOut(2) when easeOut. Either way a CallFunc removes the wave at the end.
bool CircleWave::init(float startRadius, float endRadius, float duration, bool fadeIn, bool easeOut)
{
	if (!DrawNode::init()) return false;
	setBlendFunc(GameToolbox::getBlending());   // m_blendAdditive: kDrawNodeAdditive (top of the file)
	_radius = startRadius;
	_opacity = 255.f;
	_opacityMod = 1.f;

	FiniteTimeAction* tweens;
	if (fadeIn)
	{
		_opacity = 0.f;
		auto* opacity = Sequence::create(ActionTween::create(duration * 0.5f, "opacity", _opacity, 255.f),
										 ActionTween::create(duration * 0.5f, "opacity", 255.f, 0.f),
										 CallFunc::create([this]() { removeFromParent(); }), nullptr);
		tweens = Spawn::create(ActionTween::create(duration, "radius", startRadius, endRadius), opacity, nullptr);
	}
	else
	{
		ActionInterval* radius = ActionTween::create(duration, "radius", startRadius, endRadius);
		ActionInterval* opacity = ActionTween::create(duration, "opacity", _opacity, 0.f);
		if (easeOut)
		{
			radius = EaseOut::create(radius, 2.f);
			opacity = EaseOut::create(opacity, 2.f);
		}
		tweens = Sequence::create(Spawn::create(radius, opacity, nullptr),
								  CallFunc::create([this]() { removeFromParent(); }), nullptr);
	}
	Director::getInstance()->getActionManager()->addAction(static_cast<Action*>(tweens), this, false);
	scheduleUpdate();
	return true;
}

// 0x46840: "opacity" sets m_opacity, "radius" m_radius; then the wave moves onto its target
void CircleWave::updateTweenAction(float value, std::string_view key)
{
	if (key == "opacity") _opacity = value;
	else if (key == "radius") _radius = value;
	syncFollow();
}

// updatePosition, then what CCCircleWave::draw (0x46ae0) draws: the circle at the node's origin, 10 / 15 / 20 / 30 / 50
// segments below radius 10 / 20 / 40 / 200 / above, alpha (int)clamp(m_opacityMod * m_opacity, 0, 255); an outline is
// m_lineWidth framebuffer pixels wide (glLineWidth), hence the division by the view scale
void CircleWave::update(float)
{
	syncFollow();
	clear();
	unsigned int segments = 10;
	if (_radius >= 10.f) segments = _radius >= 20.f ? (_radius >= 40.f ? (_radius < 200.f ? 30 : 50) : 20) : 15;
	const int alpha = static_cast<int>(std::fmin(255.f, std::fmax(0.f, _opacityMod * _opacity)));
	const ax::Color c{_color.r / 255.f, _color.g / 255.f, _color.b / 255.f, alpha / 255.f};
	if (_filled)
	{
		drawSolidCircle(Vec2(0.f, 0.f), _radius, 0.f, segments, c);
		return;
	}
	float viewScale = 1.f;
	if (auto* view = Director::getInstance()->getRenderView()) viewScale = std::max(view->getScaleY(), 0.001f);
	drawCircle(Vec2(0.f, 0.f), _radius, 0.f, segments, false, c, _lineWidth / viewScale);
}

void CircleWave::followNode(Node* node)
{
	// retained, as GD's m_target: the wave can outlive the object it follows
	AX_SAFE_RETAIN(node);
	AX_SAFE_RELEASE(_followedNode);
	_followedNode = node;
	syncFollow();
}
// getNextRandom (:34068): 64-bit LCG, returns bits 16..30
static unsigned int lightningNextRandom(unsigned long long& seed)
{
	seed = 1103515245ull * seed + 12345ull;
	return (unsigned int)((seed >> 16) & 0x7FFF);
}

// drawLightning (:34095): the seed is passed BY VALUE, so both halves continue from the same state.
static Vec2 drawLightning(Vec2 p1, Vec2 p2, int displace, int minDisplace, unsigned long long seed, std::vector<Vec2>& out)
{
	Vec2 mid = (p1 + p2) * 0.5f;
	if (displace >= minDisplace)
	{
		mid.x = (float)(mid.x + ((double)((int)lightningNextRandom(seed) % 101) / 100.0 - 0.5) * (double)displace);
		mid.y = (float)(mid.y + ((double)((int)lightningNextRandom(seed) % 101) / 100.0 - 0.5) * (double)displace);
		drawLightning(p1, mid, displace / 2, minDisplace, seed, out);
		drawLightning(p2, mid, displace / 2, minDisplace, seed, out);
	}
	else
	{
		out.push_back(p1);
		out.push_back(p2);
	}
	return mid;
}

Lightning* Lightning::create(Vec2 strike, Color32 color, float width, float duration, int displacement)
{
	auto p = new (std::nothrow) Lightning();
	if (p && p->init(strike, color, width, duration, displacement))
	{
		p->autorelease();
		return p;
	}
	AX_SAFE_DELETE(p);
	return nullptr;
}

bool Lightning::init(Vec2 strike, Color32 color, float width, float duration, int displacement)
{
	if (!DrawNode::init()) return false;
	setBlendFunc(GameToolbox::getBlending());   // ccGLBlendFunc(770, 1) in draw (premultiplied DrawNode: ONE, ONE)
	_color = color;
	_width = width;
	_duration = duration;
	unsigned long long seed = (unsigned long long)GameToolbox::crand();   // initWithStrikePoint: seed = rand()
	drawLightning(Vec2(0.f, 0.f), strike, displacement, 8, seed, _verts);
	// CCLightning::strike (:34269): runAction(Sequence(Show, FadeOut(duration), CallFunc(strikeFinished))) - the
	// node opacity fades (cocos2d 2.x FadeOut, first step 0 s), the DrawNode shader multiplies it in (u_alpha)
	runAction(Sequence::create(Show::create(), FadeOut::create(duration), RemoveSelf::create(), nullptr));
	update(0.f);
	return true;
}

void Lightning::update(float dt)
{
	clear();
	Color c{_color.r / 255.f, _color.g / 255.f, _color.b / 255.f, _opacity};   // the fade is the node opacity
	float viewScale = 1.f;
	if (auto view = Director::getInstance()->getRenderView())
		viewScale = std::max(view->getScaleY(), 0.001f);
	for (size_t i = 0; i + 1 < _verts.size(); i += 2)
		drawLine(_verts[i], _verts[i + 1], c, _width / viewScale);
}

ExplodeItemNode* ExplodeItemNode::create(Texture2D* tex, bool texFlippedY)
{
	auto p = new (std::nothrow) ExplodeItemNode();
	if (p && p->init())
	{
		p->_tex = tex;
		p->_texFlippedY = texFlippedY;
		AX_SAFE_RETAIN(tex);
		p->autorelease();
		return p;
	}
	AX_SAFE_DELETE(p);
	return nullptr;
}

static float explodeRand() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }   // MSVC rand()/32767
static float explodeRand2() { return (float)GameToolbox::crand() / 32767.f; }           // PC: rand()/32767 (Android's rand()*4.6566e-10 is ~0 on MSVC)

void ExplodeItemNode::createSprites(int countX, int countY, float xVel, float xVar, float yVel, float yVar, float life,
									float lifeVar, Color startColor, Color endColor, bool noParticles)
{
	if (!_tex) return;
	const float size = _tex->getContentSize().width;
	std::vector<float> w(countX), h(countY), x0(countX, 0.f), y0(countY, 0.f);
	const float baseX = size / (float)countX, baseY = size / (float)countY;
	float accX = 0.f, accY = 0.f;
	for (int i = 0; i < countX - 1; i++)
	{
		w[i] = std::round((explodeRand() * 0.45f * 2.f + 0.55f) * baseX);
		accX += w[i];
		x0[i + 1] = accX;
	}
	for (int i = 0; i < countY - 1; i++)
	{
		h[i] = std::round((explodeRand() * 0.45f * 2.f + 0.55f) * baseY);
		accY += h[i];
		y0[i + 1] = accY;
	}
	w[countX - 1] = size - accX;
	h[countY - 1] = size - accY;
	int n = 0;
	for (int i = 0; i < countX; i++)
		for (int j = 0; j < countY; j++)
		{
			++n;
			auto spr = Sprite::createWithTexture(_tex, Rect(x0[i], y0[j], w[i], h[j]));
			if (!spr) continue;
			spr->setPosition(x0[i] + w[i] * 0.5f - size * 0.5f, y0[j] + h[j] * 0.5f - size * 0.5f);
			spr->setFlippedY(_texFlippedY);
			addChild(spr);
			Piece pc{};
			pc.spr = spr;
			pc.vy = yVel + (explodeRand2() + explodeRand2() - 1.f) * yVar;
			pc.vx = xVel + (explodeRand2() + explodeRand2() - 1.f) * xVar;
			pc.life = life + (explodeRand2() + explodeRand2() - 1.f) * lifeVar;
			pc.fade = std::min(pc.life, 0.5f);
			pc.spin = (explodeRand2() + explodeRand2() - 1.f) * 360.f / 60.f;
			pc.trail = nullptr;
			if ((n & 1) == 0 && !noParticles)
			{
				if (auto ps = ParticleSystemQuad::create("fireballEffect.plist"))
				{
					ps->setTotalParticles(10);
					ps->setEmissionRate(ps->getEmissionRate() * 0.4f);
					ps->setStartSize(ps->getStartSize() * 0.8f);
					ps->setStartSizeVar(0.f);
					ps->setEndSize(ps->getEndSize() * 0.2f);
					ps->setEndSizeVar(0.f);
					ps->setStartColor(startColor);
					ps->setEndColor(endColor);
					ps->setStartColorVar(Color(0.f, 0.f, 0.f, 0.f));
					ps->setEndColorVar(Color(0.f, 0.f, 0.f, 0.f));
					ps->setLife(explodeRand2() * 0.2f + 0.2f);
					ps->setLifeVar(0.f);
					ps->setPositionType(ParticleSystem::PositionType::RELATIVE);
					ps->setAutoRemoveOnFinish(false);
					addChild(ps, -1);
					ps->setPosition(spr->getPosition());
					pc.trail = ps;
				}
			}
			_pieces.push_back(pc);
		}
	scheduleUpdate();
}

void ExplodeItemNode::update(float dt)
{
	const float t = dt * 54.f;
	const float g = _noGravity ? 0.f : t * 0.5f;
	const float floorY = _floorHeight - getPositionY();
	for (size_t i = 0; i < _pieces.size();)
	{
		Piece& p = _pieces[i];
		p.life -= dt;
		if (p.life <= 0.f)
		{
			if (p.trail) { p.trail->stopSystem(); p.trail->removeFromParent(); }
			p.spr->removeFromParent();
			_pieces.erase(_pieces.begin() + i);
			continue;
		}
		p.vy -= g;
		p.vx *= (1.f - t) * 0.02f + 0.98f;
		Vec2 pos = p.spr->getPosition() + Vec2(p.vx * t, p.vy * t);
		const Size cs = p.spr->getContentSize();
		const float half = std::min(cs.width, cs.height) * 0.5f;
		if (pos.y < floorY + half && p.vy < 0.f)
		{
			pos.y = floorY + half;
			p.vy = std::max(p.vy * -0.8f, 1.5f);
		}
		p.spr->setPosition(pos);
		p.spr->setRotation(p.spr->getRotation() + t * p.spin);
		if (p.life < p.fade)
			p.spr->setOpacity((uint8_t)(p.life / p.fade * 255.f));
		if (p.trail) p.trail->setPosition(pos);
		i++;
	}
	if (_pieces.empty())
	{
		unscheduleUpdate();
		AX_SAFE_RELEASE_NULL(_tex);
		removeFromParent();
	}
}

static float lightRand() { return (float)GameToolbox::crand() / 32767.f; }            // PC CCLightFlash::playEffect 0x43546: rand()/32767
static float lightRand2() { const float r = lightRand(); return r + r - 1.f; }

LightStrip* LightStrip::create(float startW, float endW, float height, float duration, float delay)
{
	auto p = new (std::nothrow) LightStrip();
	if (!p || !p->DrawNode::init()) { AX_SAFE_DELETE(p); return nullptr; }
	p->autorelease();
	p->setBlendFunc(GameToolbox::getBlending());   // (770, 1) with straight colour; DrawNode premultiplies
	p->_startW = startW;
	p->_endW = endW;
	p->_w = startW;
	p->_h = 1.f;
	p->setVisible(false);
	auto grow = Spawn::create(EaseOut::create(ActionTween::create(duration, "height", 1.f, height), 2.f),
							  EaseOut::create(ActionTween::create(duration, "width", startW, endW), 2.f), nullptr);
	p->runAction(Sequence::create(DelayTime::create(delay), Show::create(), grow, nullptr));
	p->scheduleUpdate();
	return p;
}

void LightStrip::updateTweenAction(float value, std::string_view key)
{
	if (key == "height") _h = value;
	else if (key == "width") _w = value;
	else if (key == "opacity") _opacity = value;
}

void LightStrip::update(float)
{
	clear();
	if (!isVisible()) return;
	const float bw = _startW + (_w - _startW) * 0.25f;
	Vec2 pts[4] = {Vec2(-bw * 0.5f, 0.f), Vec2(bw * 0.5f, 0.f), Vec2(_w * 0.5f, _h), Vec2(-_w * 0.5f, _h)};
	drawSolidPoly(pts, 4, Color(_color.r / 255.f, _color.g / 255.f, _color.b / 255.f, std::clamp(_opacity, 0.f, 255.f) / 255.f));
}

LightFlash* LightFlash::create()
{
	auto p = new (std::nothrow) LightFlash();
	if (p && p->init()) { p->autorelease(); return p; }
	AX_SAFE_DELETE(p);
	return nullptr;
}

void LightFlash::playEffect(Vec2 pos, Color32 color, float startW, float startWVar, float endW, float endWVar,
							float height, float dur, float durVar, float delayStep, float delayBase, float delayVar,
							float rot, float rotVar, float op, float opVar, int count, float fadeDelay)
{
	// evenly spread slots ("%0.1f" strings in GD)
	std::vector<float> slots;
	const float step = ((rot + rotVar) - (rot - rotVar)) / (float)count;
	for (int i = 0; i < count; i++)
		slots.push_back(std::round(((rot - rotVar) + i * step) * 10.f) / 10.f);
	float maxDelay = 0.f;
	for (int i = 0; i < count; i++)
	{
		const float delay = (delayBase + i * delayStep) + delayVar * lightRand2();
		const float w0 = startW + startWVar * lightRand2();
		const float w1 = endW + endWVar * lightRand2();
		const float d = dur + durVar * lightRand2();
		auto strip = LightStrip::create(w0, w1, height, d, delay);
		if (!strip) continue;
		addChild(strip, 1);
		strip->setPosition(pos);
		if (!slots.empty())
		{
			float r = lightRand();
			if (r == 1.f) r = 0.f;
			const size_t idx = (size_t)std::floor((float)slots.size() * r);
			const float a = slots[std::min(idx, slots.size() - 1)];
			slots.erase(slots.begin() + std::min(idx, slots.size() - 1));
			strip->setRotation(a + step * lightRand());
		}
		strip->_color = color;
		strip->_opacity = op + opVar * lightRand2();
		_strips.push_back(strip);
		maxDelay = std::max(maxDelay, delay);
	}
	// showFlash with no screen flash = fadeAndRemove (:60664-60725)
	runAction(Sequence::create(DelayTime::create(maxDelay + fadeDelay), CallFunc::create([this]() {
		float longest = 0.f;
		for (LightStrip* s : _strips)
		{
			const float d = lightRand() * 0.2f;
			const float f = lightRand2() * 0.1f + 0.5f;
			s->runAction(Sequence::create(DelayTime::create(d), ActionTween::create(f, "opacity", s->_opacity, 0.f),
										  RemoveSelf::create(), nullptr));
			longest = std::max(longest, d + f);
		}
		runAction(Sequence::create(DelayTime::create(longest), RemoveSelf::create(), nullptr));
	}), nullptr));
}
