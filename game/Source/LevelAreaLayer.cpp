#include "LevelAreaLayer.h"
#include "WindowLayout.h"

#include <cmath>
#include <new>
#include <string>

#include <fmt/format.h>

#include "DialogLayer.h"
#include "GDMenu.h"
#include "GDParticleSystem.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "LevelAreaInnerLayer.h"
#include "LevelSelectLayer.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "GameToolbox/rand.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"

USING_NS_AX;

// GD 2.2091 LevelAreaLayer: the Tower's outside.

namespace
{
	const char* kTowerSheetPlist = "TowerSheet.plist";
	const char* kTowerSheetPng = "TowerSheet.png";

	// GD's CCSprite vertex mods (+0x234..+0x240, setTextureRect 0x90050)
	class VertexModSprite : public Sprite
	{
	public:
		float tl = 0.f, tr = 0.f, bl = 0.f, br = 0.f;

		static VertexModSprite* createWithSpriteFrameName(std::string_view frame)
		{
			auto* s = new (std::nothrow) VertexModSprite();
			if (s && s->initWithSpriteFrameName(frame))
			{
				s->autorelease();
				return s;
			}
			AX_SAFE_DELETE(s);
			return nullptr;
		}
		// refreshTextureRect 0x8f150
		void refreshTextureRect() { setTextureRect(getTextureRect(), isTextureRectRotated(), getContentSize()); }

	protected:
		void setTextureCoords(const Rect& rect, V3F_T2F_C4B_Quad* outQuad) override
		{
			Sprite::setTextureCoords(rect, outQuad);
			if (outQuad) applyMods(*outQuad, false, true);
		}
		void setVertexCoords(const Rect& rect, V3F_T2F_C4B_Quad* outQuad) override
		{
			Sprite::setVertexCoords(rect, outQuad);
			if (outQuad) applyMods(*outQuad, true, false);
		}

	private:
		void applyMods(V3F_T2F_C4B_Quad& quad, bool positions, bool uvs)
		{
			const auto q = quad;
			auto mv = [&](V3F_T2F_C4B& c, const V3F_T2F_C4B& o, float m) {
				if (m == 0.f) return;
				if (positions) c.position.y = o.position.y + (c.position.y - o.position.y) * (1.f - m);
				if (uvs) c.texCoord.v = o.texCoord.v + (c.texCoord.v - o.texCoord.v) * (1.f - m);
			};
			mv(quad.tl, q.bl, tl);
			mv(quad.tr, q.br, tr);
			mv(quad.bl, q.tl, bl);
			mv(quad.br, q.tr, br);
		}
	};

	// CCLayerGradient as GD's libcocos2d has it (updateColor 0x53180, premultiply)
	class GDLayerGradient : public LayerGradient
	{
	public:
		Color32 _gdEnd{0, 0, 0, 255};
		uint8_t _gdStartOpacity = 255, _gdEndOpacity = 255;
		Vec2 _gdVector{0.f, -1.f};   // initWithColor 0x52050
		bool _shouldPremultiply = false;

		static GDLayerGradient* create(const Color32& start, const Color32& end)
		{
			auto* g = new (std::nothrow) GDLayerGradient();
			if (g && g->initWithColor(Color32(start.r, start.g, start.b, 255), Color32(end.r, end.g, end.b, 255)))
			{
				g->autorelease();
				g->_gdEnd = end;
				g->_gdStartOpacity = start.a;
				g->_gdEndOpacity = end.a;
				g->updateColor();
				return g;
			}
			AX_SAFE_DELETE(g);
			return nullptr;
		}
		void updateColor() override
		{
			if (_gdVector.getLength() == 0.f) return;
			const float c = std::sqrt(2.f);
			Vec2 u = _gdVector.getNormalized();
			if (isCompressedInterpolation())
				u = u * ((1.f / (std::fabs(u.x) + std::fabs(u.y))) * c);
			const float op = getDisplayedOpacity() / 255.f;
			const Color32 dc = getDisplayedColor();
			float sr = dc.r / 255.f, sg = dc.g / 255.f, sb = dc.b / 255.f;
			const float sa = (_gdStartOpacity * op) / 255.f;
			float er = _gdEnd.r / 255.f, eg = _gdEnd.g / 255.f, eb = _gdEnd.b / 255.f;
			const float ea = (_gdEndOpacity * op) / 255.f;
			if (_shouldPremultiply)
			{
				sr *= sa; sg *= sa; sb *= sa;
				er *= ea; eg *= ea; eb *= ea;
			}
			auto col = [&](float k) {
				auto b = [](float v) { return (uint8_t)(std::fmin(1.f, std::fmax(0.f, v)) * 255.f); };
				return Color32(b(er + (sr - er) * k), b(eg + (sg - eg) * k), b(eb + (sb - eb) * k), b(ea + (sa - ea) * k));
			};
			_quad.bl.color = col(((u.x + c) + u.y) / (c + c));
			_quad.br.color = col(((c - u.x) + u.y) / (c + c));
			_quad.tl.color = col(((u.x + c) - u.y) / (c + c));
			_quad.tr.color = col(((c - u.x) - u.y) / (c + c));
		}
		// visit 0x53790: drawn only while an end opacity is above 1
		void visit(Renderer* renderer, const Mat4& parentTransform, uint32_t parentFlags) override
		{
			if (_gdStartOpacity > 1 || _gdEndOpacity > 1) LayerGradient::visit(renderer, parentTransform, parentFlags);
		}
	};

	GDParticleSystem* particleFromString(const std::string& s)
	{
		if (s.empty()) return nullptr;
		GDParticleStruct d;
		GDParticleSystem::particleStringToStruct(s, d);
		return GDParticleSystem::particleFromStruct(d, nullptr, false);
	}
}

// 0x3dd570
Scene* LevelAreaLayer::scene()
{
	auto scene = Scene::create();
	scene->addChild(LevelAreaLayer::create());
	return WindowLayout::rebuildable(scene, [] { return LevelAreaLayer::scene(); });
}

LevelAreaLayer* LevelAreaLayer::create()
{
	auto ret = new (std::nothrow) LevelAreaLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// 0x3dd680
bool LevelAreaLayer::init()
{
	if (!Layer::init()) return false;

	GameManager::getInstance()->fadeInMusic("tower01.mp3");

	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString(kTowerSheetPlist));
	_keypadEnabled = true;

	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const Vec2 origin = Director::getInstance()->getVisibleOrigin();
	const float screenTop = origin.y + Director::getInstance()->getVisibleSize().height;
	const float screenLeft = origin.x;

	auto back = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png"),
											[this](Node*) { onBack(); });
	back->useGDItemScale();
	back->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(back);
	addChild(backMenu, 1);
	backMenu->setPosition(Vec2(screenLeft + 24.f, screenTop - 23.f));
	// controller back button not ported

	// background 23
	if (auto bg = Sprite::create(GameToolbox::getTextureString("game_bg_23_001.png")))
	{
		bg->getTexture()->setTexParameters({.minFilter = rhi::SamplerFilter::LINEAR,
											.magFilter = rhi::SamplerFilter::LINEAR,
											.sAddressMode = rhi::SamplerAddressMode::REPEAT,
											.tAddressMode = rhi::SamplerAddressMode::REPEAT});
		addChild(bg, -3);
		bg->setAnchorPoint(Vec2(0.f, 0.f));
		bg->setScale(W / bg->getTextureRect().size.width);
		bg->setPosition(Vec2(0.f, -50.f));
		bg->setColor(Color32(0, 60, 180));
		bg->setOpacity(255);
	}

	// cyan glow
	if (auto grad = GDLayerGradient::create(Color32(0, 255, 255, 150), Color32(0, 255, 255, 0)))
	{
		grad->setAnchorPoint(Vec2(0.f, 1.f));
		grad->setBlendFunc(BlendFunc::ADDITIVE);
		grad->_shouldPremultiply = true;
		grad->setScaleY(0.7f);
		grad->updateColor();
		addChild(grad, 2);
		grad->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(3.f, 255), 2.f),
																EaseInOut::create(FadeTo::create(3.f, 150), 2.f), nullptr)));
	}

	_towerSprite = Sprite::createWithSpriteFrameName("theTower_01_001.png");
	addChild(_towerSprite, 1);
	_towerSprite->setScale(1.f);
	_towerSprite->setPosition(Vec2(W * 0.5f, H * 0.5f));

	// the door: an invisible button
	auto doorSprite = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
	doorSprite->setScaleX(2.f);
	doorSprite->setScaleY(2.2f);
	auto door = MenuItemSpriteExtra::create(doorSprite, [this](Node*) { onClickDoor(); });
	door->useGDItemScale();
	door->_activateSound = "door02.ogg";
	auto doorMenu = GDMenu::create();
	doorMenu->addChild(door);
	addChild(doorMenu, 10);
	door->setPosition(doorMenu->convertToNodeSpace(_towerSprite->getPosition() + Vec2(0.f, -75.f)));
	doorSprite->setOpacity(0);

	// side rays
	for (int i = 0; i < 2; ++i)
	{
		auto ray = Sprite::createWithSpriteFrameName("godray01_001.png");
		ray->setColor(Color32(0, 0, 0));
		addChild(ray, -1);
		ray->setScaleX(H / ray->getTextureRect().size.width);
		ray->setScaleY(3.f);
		ray->setRotation(90.f);
		ray->setPosition(Vec2(i ? W : 0.f, H * 0.5f));
		ray->setColor(Color32(0, 0, 50));
		ray->setOpacity(125);
	}
	// bottom ray
	{
		auto ray = Sprite::createWithSpriteFrameName("godray01_001.png");
		ray->setColor(Color32(0, 0, 0));
		addChild(ray, -1);
		ray->setScaleX(W / ray->getTextureRect().size.width);
		ray->setScaleY(1.f);
		ray->setPosition(Vec2(W * 0.5f, 0.f));
		ray->setColor(Color32(0, 0, 50));
		ray->setOpacity(125);
	}

	_towerSprite->setPosition(_towerSprite->getPosition() + Vec2(0.f, -2.f));
	_towerSprite->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(MoveBy::create(2.f, Vec2(0.f, 4.f)), 2.f),
																   EaseInOut::create(MoveBy::create(2.f, Vec2(0.f, -4.f)), 2.f),
																   nullptr)));

	const Vec2 rayCenter(W * 0.5f, H * 0.5f + 13.f);
	addGodRay(50.f, 0.f, 125.f, 5.f, 4.f, rayCenter + Vec2(0.f, 0.f));
	addGodRay(25.f, 125.f, 0.f, 3.f, 2.5f, rayCenter + Vec2(0.f, 10.f));
	addGodRay(125.f, 25.f, 125.f, 4.f, 3.f, rayCenter + Vec2(0.f, 20.f));
	addGodRay(75.f, 0.f, 100.f, 6.f, 2.5f, rayCenter + Vec2(0.f, -20.f));
	addGodRay(0.f, 100.f, 25.f, 5.f, 3.5f, rayCenter + Vec2(0.f, -10.f));
	addGodRay(0.f, 75.f, 25.f, 4.5f, 2.5f, rayCenter + Vec2(0.f, 10.f));

	// dust
	if (auto dust = particleFromString(
			"60a-1a8a2a6a90a90a0a2a45a70a0a0a0a0a0a0a1a0a0a0a1a0a0.886275a0a0a0a0a0.7a1a0a0a0a1a0a0.552941a0a0a0a0a0.7a2a0a2a0a"
			"0a0a0a0a0a0a0a2a1a0a0a0a0a0a0a0a0a0a0a0a0a0a0"))
	{
		addChild(dust, 0);
		dust->setRotation(30.f);
		dust->setPosVar(Vec2(100.f, 40.f));
		dust->setPosition(rayCenter + Vec2(-100.f, 60.f));
		for (int i = 0; i < 20; ++i) dust->update(0.2f);
	}

	// the tower's torch
	const Size towerSize = _towerSprite->getContentSize();
	addTorch(_towerSprite, Vec2(towerSize.width * 0.5f + 35.f, towerSize.height * 0.5f - 69.5f), 1, 0.4f, 6, false, 0,
			 nullptr);

	// first visit (UGV 29): blocked until Scratch's dialog closes
	if (!GameStatsManager::getUGV("29"))
	{
		_enteringTower = true;
		runAction(Sequence::create(DelayTime::create(1.2f), CallFunc::create([this]() { showDialog(); }), nullptr));
	}

	// keyBackClicked 0x3df6f0, while no dialog is on top
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (!_keypadEnabled) return;
		if (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK) keyBackClicked();
	});
	return true;
}

// 0x3de580
void LevelAreaLayer::showDialog()
{
	GameStatsManager::setUGV("29", true);
	const Color32 white(255, 255, 255, 255);
	Vector<DialogObject*> lines;
	lines.pushBack(DialogObject::create("Scratch", "Who left the <cy>lights</c> on?", 13, 1.f, false, white));
	lines.pushBack(DialogObject::create("Scratch", "<co>I got a bad feeling about this<d010>.<d010>.<d010>.</c>", 11, 1.f,
										false, white));
	auto dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	if (!dialog) return;
	dialog->_delegate = this;
	if (auto running = Director::getInstance()->getRunningScene()) running->addChild(dialog, 1000);
	dialog->_delegate = this;
	const Size win = Director::getInstance()->getCanvasSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// 0x3de8b0
void LevelAreaLayer::dialogClosed(DialogLayer*)
{
	_enteringTower = false;
}

// 0x3de8c0: zoom into the door
void LevelAreaLayer::onClickDoor()
{
	if (_enteringTower) return;
	_enteringTower = true;
	_keypadEnabled = false;
	if (!_towerSprite) return;
	_towerSprite->runAction(EaseExponentialIn::create(ScaleTo::create(1.4f, 20.f)));
	_towerSprite->runAction(EaseExponentialIn::create(MoveBy::create(1.4f, Vec2(0.f, 1550.f))));
	for (Node* glow : _godRays)
	{
		glow->stopAllActions();
		glow->runAction(FadeTo::create(1.f, 0));
	}
	runAction(Sequence::create(DelayTime::create(1.1f), CallFunc::create([this]() { fadeInsideTower(); }), nullptr));
}

// 0x3dea30
void LevelAreaLayer::fadeInsideTower()
{
	auto black = LayerColor::create(Color32(0, 0, 0, 0));
	addChild(black, 90);
	black->runAction(FadeIn::create(0.3f));
	runAction(Sequence::create(DelayTime::create(0.3f), CallFunc::create([this]() { onEnterTower(); }), nullptr));
}

// 0x3dead0
void LevelAreaLayer::onEnterTower()
{
	GameToolbox::playEffect("door01.ogg");
	Director::getInstance()->replaceScene(LevelAreaInnerLayer::scene(false));
}

// 0x3deb90
void LevelAreaLayer::addTorch(Node* parent, Vec2 position, int fireType, float scale, int zOrder, bool noTorch,
							  int colorType, Vector<Node*>* nodes)
{
	const std::string frame = fireType == 2 ? "Fire_02_looped_001.png" : "Fire_01_looped_001.png";

	auto fire = Sprite::createWithSpriteFrameName(frame);
	parent->addChild(fire, zOrder - 2);
	fire->setPosition(position);
	fire->setScale(scale);
	auto back = Sprite::createWithSpriteFrameName(frame);
	parent->addChild(back, zOrder - 3);
	back->setScale(fire->getScale() + fire->getScale());
	back->setPosition(fire->getPosition());
	fire->setColor(Color32(255, 50, 0));
	back->setColor(Color32(255, 255, 0));

	const int type = fireType == 2 ? 2 : 1;
	Vector<SpriteFrame*> fireFrames, backFrames;
	auto cache = SpriteFrameCache::getInstance();
	for (int i = 1; i <= 9; ++i)
	{
		if (auto f = cache->getSpriteFrameByName(fmt::format("Fire_0{}_looped_{:03d}.png", type, i))) fireFrames.pushBack(f);
		if (auto f = cache->getSpriteFrameByName(fmt::format("Fire_0{}_2_looped_{:03d}.png", type, i))) backFrames.pushBack(f);
	}
	fire->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(fireFrames, 0.08f))));
	back->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(backFrames, 0.08f))));

	// shine
	const float s2 = scale + scale;
	const float s2big = s2 * 1.2f;
	auto shine = Sprite::createWithSpriteFrameName("towerShine.png");
	shine->setPosition(fire->getPosition() + Vec2(0.f, -10.f));
	parent->addChild(shine, zOrder - 1);
	shine->setScale(s2big);
	shine->setBlendFunc(BlendFunc::ADDITIVE);
	shine->setColor(Color32(255, 200, 0));
	shine->setOpacity(140);
	shine->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(1.6f, 112), 1.3f),
															EaseInOut::create(FadeTo::create(1.6f, 157), 1.3f), nullptr)));
	shine->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(ScaleTo::create(1.f, s2), 1.5f),
															EaseInOut::create(ScaleTo::create(1.f, s2big), 1.5f), nullptr)));

	// holder
	if (!noTorch)
	{
		auto torch = Sprite::createWithSpriteFrameName("towerTorch_001.png");
		parent->addChild(torch, zOrder);
		torch->setPosition(fire->getPosition() + Vec2(0.5f, -18.f));
	}

	// front shine
	auto front = Sprite::createWithSpriteFrameName("towerShine.png");
	front->setPosition(fire->getPosition() + Vec2(0.f, -14.f));
	parent->addChild(front, zOrder + 1);
	front->setScale(s2 * 0.6f);
	front->setBlendFunc(BlendFunc::ADDITIVE);
	front->setColor(Color32(255, 150, 0));
	front->setOpacity(122);

	// colour type 1: purple
	if (colorType == 1)
	{
		fire->setColor(Color32(50, 0, 127));
		back->setColor(Color32(85, 42, 216));
		shine->setColor(Color32(150, 50, 255));
		shine->setOpacity(140);   // after setColor
		front->setColor(Color32(130, 0, 255));
		front->setOpacity(122);
	}

	if (nodes)
	{
		nodes->pushBack(fire);
		nodes->pushBack(back);
		nodes->pushBack(shine);
		nodes->pushBack(front);
	}
}

// 0x3df240: a looping beam and its glow
void LevelAreaLayer::addGodRay(float startOpacity, float midOpacity, float endOpacity, float fadeDuration, float scaleY,
							   Vec2 position)
{
	const Size win = Director::getInstance()->getCanvasSize();
	auto ray = VertexModSprite::createWithSpriteFrameName("godray01_001.png");
	ray->setPosition(position);
	ray->setAnchorPoint(Vec2(1.f, 0.5f));
	ray->setScaleY(scaleY);
	ray->setScaleX(win.width * 0.5f * 1.5f / ray->getTextureRect().size.width);
	ray->setColor(Color32(255, 200, 0));
	ray->setBlendFunc(BlendFunc::ADDITIVE);
	ray->tl = 0.3f;
	ray->bl = 0.3f;
	ray->refreshTextureRect();
	ray->setRotation(30.f);
	ray->setOpacity((uint8_t)(int)startOpacity);
	addChild(ray);
	// MSVC rand(): 0..32767
	const float wait = (float)GameToolbox::randomInt(0, 32767) / 32767.f;
	ray->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(fadeDuration, (uint8_t)(int)midOpacity), 2.f),
														  EaseInOut::create(FadeTo::create(fadeDuration, (uint8_t)(int)endOpacity), 2.f),
														  DelayTime::create(wait), nullptr)));

	auto glow = Sprite::createWithSpriteFrameName("towerShine.png");
	glow->setPosition(position);
	addChild(glow, 4);
	glow->setScaleX(1.2f);
	glow->setScaleY(1.44f);
	glow->setColor(ray->getColor());
	glow->setBlendFunc(ray->getBlendFunc());
	glow->setOpacity((uint8_t)(int)(startOpacity * 0.9f));
	_godRays.pushBack(glow);
	glow->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(fadeDuration, (uint8_t)(int)(midOpacity * 0.9f)), 2.f),
														   EaseInOut::create(FadeTo::create(fadeDuration, (uint8_t)(int)(endOpacity * 0.9f)), 2.f),
														   nullptr)));
}

// 0x3df5f0
void LevelAreaLayer::onBack()
{
	if (_enteringTower) return;
	_keypadEnabled = false;
	GameManager::getInstance()->playMenuMusic();
	_exiting = true;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelSelectLayer::scene(22)));
}

// 0x3df6f0
void LevelAreaLayer::keyBackClicked()
{
	onBack();
}

// 0x3df6a0: TowerSheet is unloaded only after onBack
void LevelAreaLayer::onExit()
{
	Layer::onExit();
	if (_exiting)
	{
		SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString(kTowerSheetPlist));
		Director::getInstance()->getTextureCache()->removeTextureForKey(GameToolbox::getTextureString(kTowerSheetPng));
	}
}
