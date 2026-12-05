// GD 2.2091's CreateParticlePopup (create 0x5c11f0, init 0x5c1420) and ParticlePreviewLayer (visit 0x5cb130, draw 0x5cb210):
// the particle editor that Edit Special opens on object 2065
#include "ObjectEditPopups.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDObjectCode.h"
#include "GDParticleSystem.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "Slider.h"
#include "axmol/2d/ClippingRectangleNode.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;
using gdobj::GDObj;

namespace
{
	std::string res(const char* n) { return GameToolbox::getTextureString(n); }

	// GameToolbox::saveParticleToString 0x70ad0: 72 'a'-separated tokens; ints truncated, floats through fmt's double
	// writer (%g)
	std::string saveParticleToString(GDParticleSystem* p)
	{
		std::string out;
		char buf[64];
		bool first = true;
		auto sep = [&] {
			if (!first) out += 'a';
			first = false;
		};
		auto i = [&](int v) {
			sep();
			std::snprintf(buf, sizeof buf, "%d", v);
			out += buf;
		};
		auto f = [&](float v) {
			sep();
			std::snprintf(buf, sizeof buf, "%g", (double)v);
			out += buf;
		};
		const Color sc = p->getStartColor(), scv = p->getStartColorVar(), ec = p->getEndColor(), ecv = p->getEndColorVar();
		i(p->getTotalParticles());
		f(p->getDuration());
		f(p->getLife());
		f(p->getLifeVar());
		i((int)p->getEmissionRate());
		i((int)p->getAngle());
		i((int)p->getAngleVar());
		i((int)p->getSpeed());
		i((int)p->getSpeedVar());
		i((int)p->getPosVar().x);
		i((int)p->getPosVar().y);
		i((int)p->getGravity().x);
		i((int)p->getGravity().y);
		i((int)p->getRadialAccel());
		i((int)p->getRadialAccelVar());
		i((int)p->getTangentialAccel());
		i((int)p->getTangentialAccelVar());
		i((int)p->getStartSize());
		i((int)p->getStartSizeVar());
		i((int)p->getStartSpin());
		i((int)p->getStartSpinVar());
		f(sc.r), f(scv.r), f(sc.g), f(scv.g), f(sc.b), f(scv.b), f(sc.a), f(scv.a);
		i((int)p->getEndSize());
		i((int)p->getEndSizeVar());
		i((int)p->getEndSpin());
		i((int)p->getEndSpinVar());
		f(ec.r), f(ecv.r), f(ec.g), f(ecv.g), f(ec.b), f(ecv.b), f(ec.a), f(ecv.a);
		f(p->getSpawnFadeIn());
		f(p->getSpawnFadeInVar());
		f(p->getGDFadeOut());
		f(p->getGDFadeOutVar());
		i((int)p->getStartRadius());
		i((int)p->getStartRadiusVar());
		i((int)p->getEndRadius());
		i((int)p->getEndRadiusVar());
		i((int)p->getRotatePerSecond());
		i((int)p->getRotatePerSecondVar());
		i(p->getEmitterModeInt());
		i(p->getPositionTypeInt());
		i(p->isBlendAdditive() ? 1 : 0);
		i(p->getEndSpinRelative() ? 1 : 0);
		i(p->getRotationIsDir() ? 1 : 0);
		i(p->getDynamicRotation() ? 1 : 0);
		i((int)p->getTextureIndex());
		i(p->getUniformObjColor() ? 1 : 0);
		f(p->getFrictionP());
		f(p->getFrictionPVar());
		f(p->getRespawn());
		f(p->getRespawnVar());
		f(p->getOrderSensitive() ? 1.f : 0.f);
		f(p->getEndSizeRelative() ? 1.f : 0.f);
		f(p->getEndRadiusRelative() ? 1.f : 0.f);
		f(p->getStartColorVarUniform() ? 1.f : 0.f);
		f(p->getEndColorVarUniform() ? 1.f : 0.f);
		f(p->getFrictionS());
		f(p->getFrictionSVar());
		f(p->getFrictionR());
		f(p->getFrictionRVar());
		return out;
	}

	GDParticleSystem* particleFromString(const std::string& s)
	{
		if (s.empty()) return nullptr;
		GDParticleStruct d;
		GDParticleSystem::particleStringToStruct(s, d);
		return GDParticleSystem::particleFromStruct(d, nullptr, false);
	}

	// LevelEditorLayer +0x39c0: the ParticleGameObject onCopySettings fills (its string, +0x708, +0x599)
	struct ParticleClipboard
	{
		LevelEditorLayer* editor = nullptr;
		std::string str;
		bool uniform = false;
		bool animateOnTrigger = false;
	};
	ParticleClipboard s_clipboard;

	// DAT_14090c080: the exe's LCG state update reads (zero-initialised)
	uint32_t s_respawnSeed = 0;
	float respawnRand()
	{
		s_respawnSeed = s_respawnSeed * 0x343fd + 0x269ec3;
		return (float)((s_respawnSeed >> 16) & 0x7fff) / 32767.f;
	}

	// ParticlePreviewLayer: a black 120x180 CCLayerColor holding the particle (z 100), clipped to its rect (visit 0x5cb130),
	// draw 0x5cb210 draws the guides of the selected mode
	class ParticlePreviewLayer : public LayerColor
	{
	public:
		static ParticlePreviewLayer* create(GDParticleSystem* particle)
		{
			auto* l = new ParticlePreviewLayer();
			if (l->initWithColor(Color32(0, 0, 0, 255), 120.f, 180.f))
			{
				l->_particle = particle;
				l->_clip = ClippingRectangleNode::create(ax::Rect(0.f, 0.f, 120.f, 180.f));
				l->addChild(l->_clip);
				l->_draw = DrawNode::create();
				l->_clip->addChild(l->_draw, 0);
				l->_clip->addChild(particle, 100);
				l->autorelease();
				return l;
			}
			delete l;
			return nullptr;
		}

		void visit(Renderer* renderer, const Mat4& transform, uint32_t flags) override
		{
			redraw();
			LayerColor::visit(renderer, transform, flags);
		}

		GDParticleSystem* _particle = nullptr;   // +0x228
		int _particleMode = 0;                   // +0x220 (onMode)
		int _drawMode = 0;                       // +0x224 (sliderBegan / sliderEnded)
		bool _gravityMode = false;               // +0x230

	private:
		// cocos2d::ccDrawCircleSegment: segments + 1 points from `angle` over `arc`, no line to the centre, scale 1
		void segment(Vec2 c, float r, float angle, float arc, int segments, const Color& col)
		{
			std::vector<Vec2> pts((size_t)segments + 1);
			const float coef = arc / (float)segments;
			for (int i = 0; i <= segments; i++)
			{
				const float a = (float)i * coef + angle;
				pts[(size_t)i] = Vec2(std::cos(a) * r + c.x, std::sin(a) * r + c.y);
			}
			_draw->drawPoly(pts.data(), (unsigned)pts.size(), false, col);
		}

		void redraw()
		{
			_draw->clear();
			if (!_particle) return;
			const bool a = _particleMode == 1 || _drawMode == 1;
			const bool b = _particleMode == 2 || _drawMode == 2;
			const bool c = _particleMode == 3 || _drawMode == 3;
			const Vec2 pos = _particle->getPosition();
			if (_gravityMode)
			{
				if (a)
				{
					const Vec2 var = _particle->getPosVar();
					_draw->drawRect(pos + (-var), pos + var, Color(Color32(0, 255, 0, 255)));
				}
				if (b) _draw->drawLine(pos, pos + _particle->getGravity() * 0.1f, Color(Color32(0, 255, 255, 255)));
				if (c)
				{
					const Color yellow(Color32(255, 255, 0, 255));
					const float len = _particle->getSpeed() * 0.25f;
					const float ang = _particle->getAngle() * 0.017453292f;
					_draw->drawLine(pos, pos + Vec2(std::cos(ang) * len, std::sin(ang) * len), yellow);
					float var = 180.f;
					if (std::fabs(_particle->getAngleVar()) <= 180.f) var = std::fabs(_particle->getAngleVar());
					const float arc = var * 0.017453292f + var * 0.017453292f;
					segment(pos, 20.f, ang - arc * 0.5f, arc, 20, yellow);
				}
			}
			else if (a || b || c)
			{
				const float ang = -_particle->getAngle() * 0.017453292f;
				float var = 180.f;
				if (std::fabs(_particle->getAngleVar()) <= 180.f) var = std::fabs(_particle->getAngleVar());
				const float arc = var * 0.017453292f + var * 0.017453292f;
				const float start = (float)((double)(-ang - arc * 0.5f) + 3.141592653589793);
				const float r0 = _particle->getStartRadius();
				if (r0 > 0.f) segment(pos, r0, start, arc, 36, Color(Color32(0, 255, 0, 255)));
				const float r1 = _particle->getEndRadius();
				if (r1 > 0.f) segment(pos, r1, start, arc, 36, Color(Color32(255, 150, 0, 255)));
			}
		}

		ClippingRectangleNode* _clip = nullptr;
		DrawNode* _draw = nullptr;
	};

	class CreateParticlePopup : public PopupLayer
	{
	public:
		~CreateParticlePopup() override
		{
			for (GDParticleSystem* p : _particles)
				if (p) p->release();
		}

		// init 0x5c1420
		bool initPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, std::string str)
		{
			if (!PopupLayer::init()) return false;
			_shade = 150;
			_updating = true;
			_noElasticity = true;   // +0x254
			_ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance());
			if (obj)
			{
				_obj = obj;
				const GDObj& o = *obj->gd;
				auto it = o.strings.find(0x5b8);
				str = it != o.strings.end() ? it->second : std::string();
				_useObjectColor = o.f<bool>(0x331);
				_animateOnTrigger = o.f<bool>(0x599);
				_onlyAnimateActive = o.f<bool>(0x5b0);
				_quickStart = o.f<bool>(0x710);
			}
			else if (!objs.empty())
			{
				_objs = objs;
				for (size_t i = 0; i < objs.size(); i++)
				{
					const GDObj& o = *objs[i]->gd;
					auto it = o.strings.find(0x5b8);
					const std::string s = it != o.strings.end() ? it->second : std::string();
					GDParticleSystem* p = particleFromString(s);
					if (p) p->retain();
					_particles.push_back(p);   // GD adds a null here for an empty string
					if (i == 0)
					{
						str = s;
						_useObjectColor = o.f<bool>(0x331);
						_animateOnTrigger = o.f<bool>(0x599);
						_onlyAnimateActive = o.f<bool>(0x5b0);
						_quickStart = o.f<bool>(0x710);
					}
				}
			}
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;

			for (int i = 0; i < 4; i++)
			{
				_pageNodes[i] = Node::create();
				_mainLayer->addChild(_pageNodes[i]);
				// each page node also gets an empty CCMenu (not ported: nothing is added to it)
			}
			auto square = ui::Scale9Sprite::create(res("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({460.f, 300.f});
			_mainLayer->addChild(square, -2);
			square->setPosition(Vec2(cx, cy));
			auto* title = Label::createWithBMFont(res("goldFont.fnt"), "Create Particle Effect");
			addChild(title);
			title->setScale(0.6f);
			title->setPosition(Vec2(cx, (cy + 150.f) - 13.f));

			if (str.empty())
				str = "30a-1a1a0.3a30a90a90a29a0a11a0a0a0a0a0a0a0a2a1a0a0a1a0a1a0a1a0a1a0a1a1a0a0a1a0a1a0a1a0a1a0a0a0a0a0a0a0a0a0"
					  "a0a0a0a2a1a0a0a0a0a0a0a0a0a0a0";
			_particle = particleFromString(str);
			if (!_particle) return false;
			// m_standaloneParticle (a third copy for a multi selection) not ported: nothing reads it
			_particle->setPosition(Vec2(60.f, 90.f));
			_particleIndex = _particle->getTextureIndex();
			_preview = ParticlePreviewLayer::create(_particle);
			_mainLayer->addChild(_preview);
			_preview->setPosition(Vec2((cx - 230.f) + 10.f, (cy - 150.f) + 10.f));
			_preview->setAnchorPoint(Vec2(0.f, 0.f));

			_perfLogEnabled = GameManager::getInstance()->getGameVariable("0178");
			_perfLogElapsed = 1.f;
			_perfLogLabel = Label::createWithBMFont(res("chatFont.fnt"), "");
			_perfLogLabel->setAlignment(TextHAlignment::RIGHT);
			_perfLogLabel->setAnchorPoint(Vec2(1.f, 0.f));
			_perfLogLabel->setPosition(_preview->getPosition() + Vec2(116.f, 2.f));
			_perfLogLabel->setScale(0.6f);
			_mainLayer->addChild(_perfLogLabel, 11);
			_perfLogLabel->setVisible(_perfLogEnabled);

			auto* menu = GDMenu::create();
			_buttonMenu = menu;
			auto* okSprite = ButtonSprite::create("OK", 40, 0, 0.6f, false, res("goldFont.fnt"), res("GJ_button_01.png"), 25.f);
			auto* ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			auto* copySprite = ButtonSprite::create("C", 40, 0, 0.6f, false, res("goldFont.fnt"),
													res(_obj ? "GJ_button_04.png" : "GJ_button_05.png"), 25.f);
			auto* copy = MenuItemSpriteExtra::create(copySprite, [this](Node*) { onCopySettings(); });
			auto* pasteSprite = ButtonSprite::create("P", 40, 0, 0.6f, false, res("goldFont.fnt"), res("GJ_button_04.png"), 25.f);
			auto* paste = MenuItemSpriteExtra::create(pasteSprite, [this](Node*) { onPasteSettings(); });
			menu->addChild(ok);
			menu->addChild(copy);
			menu->addChild(paste);
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2((cx + 230.f) - 30.f, (cy + 150.f) - 24.f));
			paste->setPosition(Vec2(-45.f, 0.f));
			copy->setPosition(Vec2(-80.f, 0.f));
			if (!_obj) copy->setEnabled(false);

			const Vec2 modeBase((cx - 230.f) + 23.f, cy + 55.f);
			for (int j = 1; j <= 3; j++)
			{
				char t[8];
				std::snprintf(t, sizeof t, "%i", j);
				auto* s = ButtonSprite::create(t, 20, 0, 0.8f, true, res("goldFont.fnt"), res("GJ_button_04.png"), 25.f);
				s->setScale(0.6f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onMode(n->getTag()); });
				fitItemToScaledSprite(item);
				item->setTag(j);
				menu->addChild(item);
				item->setPosition(menu->convertToNodeSpace(modeBase + Vec2((float)(j - 1) * 24.f, 0.f)));
				_modeSprites[j - 1] = s;
			}
			{
				auto* s = ButtonSprite::create("C", 20, 0, 0.8f, true, res("goldFont.fnt"), res("GJ_button_05.png"), 25.f);
				s->setScale(0.6f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node*) { centerAlignParticle(); });
				fitItemToScaledSprite(item);
				menu->addChild(item);
				item->setPosition(menu->convertToNodeSpace(modeBase + Vec2(72.f, 0.f)));
			}
			{
				_previewColorSprite = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
				_previewColorSprite->setScale(0.5f);
				auto* item = MenuItemSpriteExtra::create(_previewColorSprite, [this](Node* n) { onSelectColor(n->getTag()); });
				fitItemToScaledSprite(item);
				menu->addChild(item);
				item->setPosition(menu->convertToNodeSpace(modeBase + Vec2(96.f, 0.f)));
				item->setTag(0);
				_previewColorSprite->setColor(_preview->getColor());
			}

			const Vec2 pageBase(cx - 75.f, (cy + 150.f) - 35.f);
			static const char* kPageNames[4] = {"Motion", "Visual", "Extra", "Texture"};
			for (int i = 1; i <= 4; i++)
			{
				auto* s = ButtonSprite::create(kPageNames[i - 1], 40, 0, 0.8f, true, res("goldFont.fnt"),
											   res(i == 1 ? "GJ_button_01.png" : "GJ_button_04.png"), 25.f);
				s->setScale(0.7f);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onPage(n->getTag()); });
				fitItemToScaledSprite(item);
				item->setTag(i);
				menu->addChild(item);
				item->setPosition(menu->convertToNodeSpace(pageBase + Vec2((float)(i - 1) * 50.f, 0.f)));
				_pageSprites[i - 1] = s;
			}

			// the toggles: createToggleButton(text, cb, on, m_buttonMenu, pos, this, page node, 0.6, label scale, 0,
			// (8, 0), bigFont, false, 0, the page's object array)
			const Vec2 toggleBase((cx - 230.f) + 20.f, (cy + 150.f) - 20.f);
			auto toggle = [&](const char* text, std::function<void(MenuItemToggler*)> cb, bool on, int page, Vec2 pos, float labelScale) {
				Label* label = nullptr;
				MenuItemToggler* t = createToggleButton(text, std::move(cb), on, menu, pos, _pageNodes[page], 0.6f, labelScale, 0.f,
														Vec2(8.f, 0.f), "bigFont.fnt", false, &label);
				_pageObjects[page].push_back(t);
				if (label) _pageObjects[page].push_back(label);
				return t;
			};
			const int posType = _particle->getPositionTypeInt();
			_freeToggler = toggle("Free", [this](MenuItemToggler* t) { onPosType(t->getTag()); }, posType == 0, 2, toggleBase + Vec2(0.f, -0.f), 0.35f);
			_freeToggler->setTag(0);
			_relativeToggler = toggle("Relative", [this](MenuItemToggler* t) { onPosType(t->getTag()); }, posType == 1, 2,
									  toggleBase + Vec2(0.f, -24.f), 0.35f);
			_relativeToggler->setTag(1);
			_groupedToggler = toggle("Grouped", [this](MenuItemToggler* t) { onPosType(t->getTag()); }, posType == 2, 2,
									 toggleBase + Vec2(0.f, -48.f), 0.35f);
			_groupedToggler->setTag(2);
			const int emitter = _particle->getEmitterModeInt();
			_gravityToggler = toggle("Gravity", [this](MenuItemToggler* t) { onEmitterMode(t->getTag()); }, emitter == 0, 0,
									 toggleBase + Vec2(0.f, -0.f), 0.35f);
			_gravityToggler->setTag(0);
			_gravityToggler->_dontToggle = true;
			_radiusToggler = toggle("Radius", [this](MenuItemToggler* t) { onEmitterMode(t->getTag()); }, emitter == 1, 0,
									toggleBase + Vec2(0.f, -24.f), 0.35f);
			_radiusToggler->setTag(1);
			_radiusToggler->_dontToggle = true;
			MenuItemToggler* perf = toggle("Perf\nLog", [this](MenuItemToggler*) { onTogglePerfLog(); },
										   GameManager::getInstance()->getGameVariable("0178"), 3, toggleBase + Vec2(0.f, -0.f), 0.35f);
			{
				auto* info = InfoAlertButton::create("Performance Log",
					"<cg>1: Active / Max Particles</c>\n<cy>2: Draw cost.</c>\n<cl>Try to keep the draw cost low.</c>", 0.6f);
				_pageObjects[3].push_back(info);
				menu->addChild(info);
				info->setPosition(perf->getPosition() + Vec2(60.f, 0.f));
			}

			// page 2: the start / end colour buttons and the duplicate button
			{
				_startColorSprite = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
				_startColorSprite->setScale(0.7f);
				auto* item = MenuItemSpriteExtra::create(_startColorSprite, [this](Node* n) { onSelectColor(n->getTag()); });
				fitItemToScaledSprite(item);
				menu->addChild(item);
				_pageObjects[1].push_back(item);
				item->setPosition(menu->convertToNodeSpace(toggleBase));
				item->setTag(1);
				_startColorSprite->setColor(toColor3(_particle->getStartColor()));

				_endColorSprite = Sprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
				_endColorSprite->setScale(0.7f);
				auto* end = MenuItemSpriteExtra::create(_endColorSprite, [this](Node* n) { onSelectColor(n->getTag()); });
				fitItemToScaledSprite(end);
				menu->addChild(end);
				_pageObjects[1].push_back(end);
				end->setPosition(menu->convertToNodeSpace(toggleBase + Vec2(32.f, 0.f)));
				end->setTag(2);
				_endColorSprite->setColor(toColor3(_particle->getEndColor()));

				auto* dupSprite = ButtonSprite::create("<>", 18, 0, 0.8f, true, res("goldFont.fnt"), res("GJ_button_05.png"), 32.f);
				dupSprite->setScale(0.7f);
				auto* dup = MenuItemSpriteExtra::create(dupSprite, [this](Node*) { onDuplicateColor(); });
				fitItemToScaledSprite(dup);
				menu->addChild(dup);
				_pageObjects[1].push_back(dup);
				dup->setPosition(menu->convertToNodeSpace(toggleBase + Vec2(64.f, 0.f)));
			}

			// the sliders: createParticleSlider(type, page, right column, base + offset, group)
			const Vec2 P(cx - 110.f, (cy + 150.f) - 40.f);
			auto sl = [&](int type, int page, bool right, float x, float y, std::vector<Node*>* group = nullptr) {
				createParticleSlider(type, page, right, P + Vec2(x, y), group);
			};
			sl(1, 1, false, 0.f, -24.f);
			sl(2, 1, false, 0.f, -48.f);
			sl(3, 1, false, 0.f, -72.f);
			sl(4, 1, true, 145.f, -72.f);
			sl(5, 1, false, 0.f, -96.f);
			sl(6, 1, false, 0.f, -120.f);
			sl(7, 1, true, 145.f, -120.f);
			for (int k = 0; k < 5; k++)
			{
				sl(8 + k * 2, 1, false, 0.f, -144.f - 24.f * (float)k, &_gravityObjects);
				sl(9 + k * 2, 1, true, 145.f, -144.f - 24.f * (float)k, &_gravityObjects);
			}
			for (int k = 0; k < 3; k++)
			{
				sl(50 + k * 2, 1, false, 0.f, -144.f - 24.f * (float)k, &_radiusObjects);
				sl(51 + k * 2, 1, true, 145.f, -144.f - 24.f * (float)k, &_radiusObjects);
			}
			for (int k = 0; k < 12; k++)
			{
				sl(18 + k * 2, 2, false, 0.f, -20.f - 20.f * (float)k);
				sl(19 + k * 2, 2, true, 145.f, -20.f - 20.f * (float)k);
			}
			static const int kPage3[6] = {42, 44, 46, 69, 71, 48};
			for (int k = 0; k < 6; k++)
			{
				sl(kPage3[k], 3, false, 0.f, -20.f - 20.f * (float)k);
				sl(kPage3[k] + 1, 3, true, 145.f, -20.f - 20.f * (float)k);
			}

			// page 3's toggles
			const Vec2 Q(cx - 70.f, cy - 10.f);
			auto tgl = [&](const char* text, std::function<void(MenuItemToggler*)> cb, bool on, float x, float y) {
				return toggle(text, std::move(cb), on, 2, Q + Vec2(x, y), 0.28f);
			};
			tgl("Additive", [this](MenuItemToggler*) { onToggleBlending(); }, _particle->isBlendAdditive(), 0.f, -24.f);
			tgl("Start Size\n= End", [this](MenuItemToggler*) {   // 0x5c6940
				updateParticleValueForType(_particle->getEndSizeRelative() ? 0.f : 1.f, 0x41);
			}, _particle->getEndSizeRelative(), 0.f, -48.f);
			tgl("Start Spin\n= End", [this](MenuItemToggler*) {   // 0x5c69a0
				updateParticleValueForType(_particle->getEndSpinRelative() ? 0.f : 1.f, 0x3b);
			}, _particle->getEndSpinRelative(), 0.f, -72.f);
			tgl("Start Rad\n= End", [this](MenuItemToggler*) {   // 0x5c6970
				updateParticleValueForType(_particle->getEndRadiusRelative() ? 0.f : 1.f, 0x42);
			}, _particle->getEndRadiusRelative(), 0.f, -96.f);
			tgl("Start rot\nis dir", [this](MenuItemToggler*) { onToggleStartRotationIsDir(); }, _particle->getRotationIsDir(), 0.f, -120.f);
			tgl("Dynamic\nrotation", [this](MenuItemToggler*) {   // 0x5c6a10
				updateParticleValueForType(_particle->getDynamicRotation() ? 0.f : 1.f, 0x3d);
			}, _particle->getDynamicRotation(), 110.f, -72.f);
			tgl("Animate\non Trigger", [this](MenuItemToggler*) { onAnimateOnTrigger(); }, _animateOnTrigger, 110.f, -96.f);
			tgl("Animate\nActive Only", [this](MenuItemToggler*) { onAnimateActiveOnly(); }, _onlyAnimateActive, 110.f, -120.f);
			tgl("Quick\nStart", [this](MenuItemToggler*) { onQuickStart(); }, _quickStart, 220.f, -96.f);
			_objColorToggler = tgl("Use\nobj color", [this](MenuItemToggler*) { onDynamicColor(); }, _useObjectColor, 110.f, -24.f);
			_objColorToggler->_dontToggle = true;
			_uniformColorToggler = tgl("Uniform\nobj color", [this](MenuItemToggler*) { onUniformColor(); },
									   _particle->getUniformObjColor(), 110.f, -48.f);
			_uniformColorToggler->_dontToggle = true;
			tgl("Order\nSensitive", [this](MenuItemToggler*) {   // 0x5c6a40
				updateParticleValueForType(_particle->getOrderSensitive() ? 0.f : 1.f, 0x40);
			}, _particle->getOrderSensitive(), 220.f, -24.f);
			tgl("StartRGB\nVar Sync", [this](MenuItemToggler*) {   // 0x5c6a70
				updateParticleValueForType(_particle->getStartColorVarUniform() ? 0.f : 1.f, 0x43);
			}, _particle->getStartColorVarUniform(), 220.f, -48.f);
			tgl("EndRGB\nVar Sync", [this](MenuItemToggler*) {   // 0x5c6aa0
				updateParticleValueForType(_particle->getEndColorVarUniform() ? 0.f : 1.f, 0x44);
			}, _particle->getEndColorVarUniform(), 220.f, -72.f);

			// page 4: the 362 textures, 88 a page
			_selectSprite = Sprite::createWithSpriteFrameName("GJ_select_001.png");
			_selectSprite->setScale(0.9f);
			_pageNodes[3]->addChild(_selectSprite, 100);
			const Size selectSize(_selectSprite->getScale() * _selectSprite->getTextureRect().size.width,
								  _selectSprite->getScale() * _selectSprite->getTextureRect().size.height);
			const Vec2 texBase(cx - 56.f, cy + 75.f);
			for (int i = 0; i <= 361; i++)
			{
				char frame[32];
				std::snprintf(frame, sizeof frame, "particle_%02d_001.png", i);
				auto* s = Sprite::createWithSpriteFrameName(frame);
				if (!s) continue;
				s->setScale(19.f / s->getTextureRect().size.height);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onSelectParticleTexture(n); });
				item->setContentSize(selectSize);
				s->setPosition(Vec2(selectSize.width * 0.5f, selectSize.height * 0.5f));
				item->setTag(i);
				menu->addChild(item);
				_pageObjects[3].push_back(item);
				_textureButtons.push_back(item);
				const int k = i % 88;
				item->setPosition(menu->convertToNodeSpace(texBase + Vec2((float)(k % 11) * 24.f, (float)(k / 11) * -24.f)));
			}
			_texturePage = _particleIndex / 88;
			const float arrowY = texBase.y - 84.f;
			for (int dir = -1; dir <= 1; dir += 2)
			{
				auto* s = Sprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
				s->setScale(0.7f);
				if (dir == 1) s->setFlippedX(true);
				auto* item = MenuItemSpriteExtra::create(s, [this](Node* n) { onTexturePage(n->getTag()); });   // 0x5c7e50
				fitItemToScaledSprite(item);
				item->setTag(dir);
				menu->addChild(item);
				_pageObjects[3].push_back(item);
				item->setPosition(menu->convertToNodeSpace(Vec2(dir < 0 ? texBase.x - 26.f : (texBase.x + 240.f) + 26.f, arrowY)));
			}
			_texturePageLabel = Label::createWithBMFont(res("goldFont.fnt"), "1/1");
			_texturePageLabel->setScale(0.5f);
			_texturePageLabel->setPosition(Vec2(texBase.x + 120.f, (texBase.y - 168.f) - 37.f));
			_pageNodes[3]->addChild(_texturePageLabel);

			// dragging in the preview (ccTouchBegan 0x5cabe0 / ccTouchMoved 0x5cace0 / ccTouchEnded 0x5cb110)
			auto* touch = PointerEventListener::create();
			touch->onPointerHitTest = [this](PointerEvent* e, const Camera*, Vec3*) { return inPreview(e); };
			touch->onPointerDown = [this](PointerEvent* e) {
				if (!inPreview(e)) return false;
				_touching = true;
				_touchOffset = Vec2(0.f, 0.f);   // GD stores particle - touch, then CCPointZero over it
				touchMoved(e);
				return true;
			};
			touch->onPointerMove = [this](PointerEvent* e) {
				if (_touching) touchMoved(e);
			};
			touch->onPointerUp = [this](PointerEvent*) { _touching = false; };
			touch->onPointerCancel = [this](PointerEvent*) { _touching = false; };
			_eventDispatcher->addEventListenerWithSceneGraphPriority(touch, _preview);

			_page = _obj ? _obj->gd->f<int>(0x70c) : _page;
			if (_page < 1) _page = 1;
			onPage(_page);
			toggleGravityMode(_particle->getEmitterModeInt() == 0);
			scheduleUpdate();
			_updating = false;
			return true;
		}

		void onKeyBack() override { onClose(); }   // keyBackClicked 0x5cabd0

	private:
		static Color32 toColor3(const Color& c)
		{
			return Color32((uint8_t)(int)(c.r * 255.f), (uint8_t)(int)(c.g * 255.f), (uint8_t)(int)(c.b * 255.f), 255);
		}

		// createParticleSlider 0x5c5f70
		void createParticleSlider(int type, int page, bool right, Vec2 pos, std::vector<Node*>* group)
		{
			Node* parent = _pageNodes[page - 1];
			auto* label = Label::createWithBMFont(res("chatFont.fnt"), titleForParticleValue(type));
			label->setPosition(pos + Vec2((float)(2 * (right ? 0 : 1) + 48), 0.f));
			if (group) group->push_back(label);
			label->setAnchorPoint(Vec2(right ? 0.5f : 1.f, 0.5f));
			parent->addChild(label);
			GameToolbox::limitLabelWidth(label, 40.f, 0.5f, 0.f);

			auto* box = ui::Scale9Sprite::create(res("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
			box->setOpacity(100);
			box->setContentSize({112.5f, 40.f});
			parent->addChild(box, -1);
			box->setPosition(pos + Vec2(80.2f, 0.f));
			box->setScale(0.4f);
			if (group) group->push_back(box);

			auto* input = GDTextInput::create(40.f, 30.f, "0", "bigFont.fnt");
			parent->addChild(input, 20);
			input->setPosition(box->getPosition());
			input->setMaxLabelScale(0.4f);
			input->setMaxLabelWidth(200.f);
			input->setCharLimit(5);
			input->setAllowedChars("0123456789.-");
			input->setLabelPlaceholderColor(Color32(0x78, 0xaa, 0xf0, 255));
			input->setLabelPlaceholderScale(0.4f);
			input->onTextChanged = [this, type](GDTextInput* i) { textChanged(type, i); };
			input->setTag(type);
			input->setClearZeroOnFocus(true);   // +0x1a8
			_inputs[page][type] = input;
			_inputs[0][type] = input;
			updateInputNodeStringForType(type);

			auto* slider = Slider::create([this, type](SliderThumb* t) { sliderChanged(type, t); }, 0.6f);
			slider->setBarVisibility(false);
			parent->addChild(slider);
			slider->setPosition(box->getPosition() + Vec2(70.f, 0.f));
			slider->setValue(0.f);
			slider->getThumb()->setTag(type);
			slider->setTag(type);
			slider->setMaxOffset(100.f);
			slider->_groove->setScaleX(0.3f);
			_sliders[page][type] = slider;
			_sliders[0][type] = slider;
			updateSliderForType(type);

			auto button = [&](const char* text, float x, std::function<void()> cb) {
				auto* s = ButtonSprite::create(text, 40, 0, 0.8f, true, res("bigFont.fnt"), res("GJ_button_04.png"), 30.f);
				s->setScale(0.5f);
				if (Label* l = s->getLabel()) l->setPosition(l->getPosition() + Vec2(0.5f, 0.5f));
				auto* item = MenuItemSpriteExtra::create(s, [cb](Node*) { cb(); });
				fitItemToScaledSprite(item);
				_buttonMenu->addChild(item);
				_pageObjects[0].push_back(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(pos + Vec2(x, 0.f)));
			};
			if (type == 2) button("Inf.", 220.f, [this] { onDurationForever(); });
			else if (type == 5)
			{
				button("Max", 220.f, [this] { onMaxEmission(); });
				button("Calc", 255.f, [this] { onCalcEmission(); });
			}
		}

		// titleForParticleValue 0x5c8490
		static const char* titleForParticleValue(int type)
		{
			switch (type)
			{
			case 1: return "Max\nParticles";
			case 2: return "Duration";
			case 3: return "Lifetime";
			case 4: case 7: case 9: case 15: case 17: case 19: case 21: case 23: case 25: case 27: case 29: case 31: case 33:
			case 35: case 37: case 39: case 41: case 43: case 45: case 47: case 49: case 51: case 53: case 55: case 70: case 72:
				return "+-";
			case 5: return "Emission";
			case 6: return "Angle";
			case 8: return "Speed";
			case 10: return "PosVar X";
			case 11: case 13: return "Y";
			case 12: return "Gravity X";
			case 14: return "AccelRad";
			case 16: return "AccelTan";
			case 18: return "StartSize";
			case 20: return "EndSize";
			case 22: return "StartSpin";
			case 24: return "EndSpin";
			case 26: return "Start_R";
			case 28: return "Start_G";
			case 30: return "Start_B";
			case 32: return "Start_A";
			case 34: return "End_R";
			case 36: return "End_G";
			case 38: return "End_B";
			case 40: return "End_A";
			case 42: return "Fade in";
			case 44: return "Fade out";
			case 46: return "FrictionP";
			case 48: return "Respawn";
			case 50: return "StartRad";
			case 52: return "EndRad";
			case 54: return "RotSec";
			case 69: return "FrictionS";
			case 71: return "FrictionR";
			default: return "None";
			}
		}

		// valueForParticleValue 0x5c8d60
		float valueForParticleValue(int type) const
		{
			GDParticleSystem* p = _particle;
			switch (type)
			{
			case 1: return (float)(unsigned)p->getTotalParticles();
			case 2: return p->getDuration();
			case 3: return p->getLife();
			case 4: return p->getLifeVar();
			case 5: return p->getEmissionRate();
			case 6: return -p->getAngle();
			case 7: return p->getAngleVar();
			case 8: return p->getSpeed();
			case 9: return p->getSpeedVar();
			case 10: return p->getPosVar().x;
			case 11: return p->getPosVar().y;
			case 12: return p->getGravity().x;
			case 13: return p->getGravity().y;
			case 14: return p->getRadialAccel();
			case 15: return p->getRadialAccelVar();
			case 16: return p->getTangentialAccel();
			case 17: return p->getTangentialAccelVar();
			case 18: return p->getStartSize();
			case 19: return p->getStartSizeVar();
			case 20: return p->getEndSize();
			case 21: return p->getEndSizeVar();
			case 22: return p->getStartSpin();
			case 23: return p->getStartSpinVar();
			case 24: return p->getEndSpin();
			case 25: return p->getEndSpinVar();
			case 26: return p->getStartColor().r;
			case 27: return p->getStartColorVar().r;
			case 28: return p->getStartColor().g;
			case 29: return p->getStartColorVar().g;
			case 30: return p->getStartColor().b;
			case 31: return p->getStartColorVar().b;
			case 32: return p->getStartColor().a;
			case 33: return p->getStartColorVar().a;
			case 34: return p->getEndColor().r;
			case 35: return p->getEndColorVar().r;
			case 36: return p->getEndColor().g;
			case 37: return p->getEndColorVar().g;
			case 38: return p->getEndColor().b;
			case 39: return p->getEndColorVar().b;
			case 40: return p->getEndColor().a;
			case 41: return p->getEndColorVar().a;
			case 42: return p->getSpawnFadeIn();
			case 43: return p->getSpawnFadeInVar();
			case 44: return p->getGDFadeOut();
			case 45: return p->getGDFadeOutVar();
			case 46: return p->getFrictionP();
			case 47: return p->getFrictionPVar();
			case 48: return p->getRespawn();
			case 49: return p->getRespawnVar();
			case 50: return p->getStartRadius();
			case 51: return p->getStartRadiusVar();
			case 52: return p->getEndRadius();
			case 53: return p->getEndRadiusVar();
			case 54: return -p->getRotatePerSecond();
			case 55: return p->getRotatePerSecondVar();
			case 69: return p->getFrictionS();
			case 70: return p->getFrictionSVar();
			case 71: return p->getFrictionR();
			case 72: return p->getFrictionRVar();
			default: return 0.f;
			}
		}

		// maxSliderValueForType 0x5c93f0: the value at the slider's left end
		static float maxSliderValueForType(int type)
		{
			switch (type)
			{
			case 1: case 5: return 1.f;
			case 3: return 0.01f;
			case 6: return -180.f;
			case 12: case 13: return -1000.f;
			case 14: case 16: return -800.f;
			case 54: return -360.f;
			default: return 0.f;
			}
		}

		// minSliderValueForType 0x5c94c0: the value at the slider's right end
		static float minSliderValueForType(int type)
		{
			switch (type)
			{
			case 1: case 5: return 200.f;
			case 2: return 4.f;
			case 3: case 4: return 2.f;
			case 6: case 7: return 180.f;
			case 8: case 9: return 500.f;
			case 10: case 11: case 50: case 52: return 100.f;
			case 12: case 13: return 1200.f;
			case 14: case 16: return 800.f;
			case 15: case 17: return 600.f;
			case 18: case 19: case 20: case 21: case 51: case 53: return 50.f;
			case 22: case 23: case 24: case 25: case 54: case 55: return 360.f;
			case 46: case 47: case 69: case 70: case 71: case 72: return 10.f;
			default: return 1.f;
			}
		}

		// particleValueIsInt 0x5ca470
		static bool particleValueIsInt(int type)
		{
			return type == 1 || (type >= 5 && type <= 25) || (type >= 50 && type <= 55);
		}

		// updateParticleValueForType 0x5c95e0: `p` null = the preview particle, then every object's
		void updateParticleValueForType(float v, int type, GDParticleSystem* p = nullptr)
		{
			const bool top = p == nullptr;
			if (top) p = _particle;
			auto withComponent = [v](Color c, int k) {
				(k == 0 ? c.r : k == 1 ? c.g : k == 2 ? c.b : c.a) = v;
				return c;
			};
			switch (type)
			{
			case 1: p->setTotalParticles((int)(long long)v); break;
			case 2: p->setDuration(v); break;
			case 3: p->setLife(v); break;
			case 4: p->setLifeVar(v); break;
			case 5: p->setEmissionRate(v); break;
			case 6: p->setAngle(-v); break;
			case 7: p->setAngleVar(v); break;
			case 8: p->setSpeed(v); break;
			case 9: p->setSpeedVar(v); break;
			case 10: p->setPosVar(Vec2(v, p->getPosVar().y)); break;
			case 11: p->setPosVar(Vec2(p->getPosVar().x, v)); break;
			case 12: p->setGravity(Vec2(v, p->getGravity().y)); break;
			case 13: p->setGravity(Vec2(p->getGravity().x, v)); break;
			case 14: p->setRadialAccel(v); break;
			case 15: p->setRadialAccelVar(v); break;
			case 16: p->setTangentialAccel(v); break;
			case 17: p->setTangentialAccelVar(v); break;
			case 18: p->setStartSize(v); break;
			case 19: p->setStartSizeVar(v); break;
			case 20: p->setEndSize(v); break;
			case 21: p->setEndSizeVar(v); break;
			case 22: p->setStartSpin(v); break;
			case 23: p->setStartSpinVar(v); break;
			case 24: p->setEndSpin(v); break;
			case 25: p->setEndSpinVar(v); break;
			case 26: case 28: case 30: case 32: p->setStartColor(withComponent(p->getStartColor(), (type - 26) / 2)); break;
			case 27: case 29: case 31: case 33: p->setStartColorVar(withComponent(p->getStartColorVar(), (type - 27) / 2)); break;
			case 34: case 36: case 38: case 40: p->setEndColor(withComponent(p->getEndColor(), (type - 34) / 2)); break;
			case 35: case 37: case 39: case 41: p->setEndColorVar(withComponent(p->getEndColorVar(), (type - 35) / 2)); break;
			case 42: p->setSpawnFadeIn(v); break;
			case 43: p->setSpawnFadeInVar(v); break;
			case 44: p->setGDFadeOut(v, p->getGDFadeOutVar()); break;
			case 45: p->setGDFadeOut(p->getGDFadeOut(), v); break;
			case 46: p->setFrictionP(v); break;
			case 47: p->setFrictionPVar(v); break;
			case 48: p->setRespawn(v); break;
			case 49: p->setRespawnVar(v); break;
			case 50: p->setStartRadius(v); break;
			case 51: p->setStartRadiusVar(v); break;
			case 52: p->setEndRadius(v); break;
			case 53: p->setEndRadiusVar(v); break;
			case 54: p->setRotatePerSecond(-v); break;
			case 55: p->setRotatePerSecondVar(v); break;
			case 0x38: p->setUniformObjColor(v != 0.f); break;
			case 0x39: p->setPositionTypeInt((int)v); break;
			case 0x3a:
				p->setBlendAdditive(v != 0.f);
				p->setOpacityModifyRGB(true);
				break;
			case 0x3b: p->setEndSpinRelative(v != 0.f); break;      // +0x228
			case 0x3c: p->setRotationIsDir(v != 0.f); break;
			case 0x3d: p->setDynamicRotation(v != 0.f); break;      // +0x22b
			case 0x3e: p->setEmitterModeInt((int)v); break;
			case 0x3f: p->setTextureIndex((int16_t)(int)v); break;
			case 0x40: p->setOrderSensitive(v != 0.f); break;       // +0x22c
			case 0x41: p->setEndSizeRelative(v != 0.f); break;      // +0x229
			case 0x42: p->setEndRadiusRelative(v != 0.f); break;    // +0x22a
			case 0x43: p->setStartColorVarUniform(v != 0.f); break; // +0x22d
			case 0x44: p->setEndColorVarUniform(v != 0.f); break;   // +0x22e
			// the four friction S / R values write the preview particle only and return (other objects keep theirs)
			case 69: _particle->setFrictionS(v); return;
			case 70: _particle->setFrictionSVar(v); return;
			case 71: _particle->setFrictionR(v); return;
			case 72: _particle->setFrictionRVar(v); return;
			default: break;
			}
			if (p->getUniformObjColor())
			{
				if (((type - 0x1a) & ~6) == 0)
				{
					const Color c = p->getStartColor();
					p->setUniformColorStart(c.r, c.g, c.b);
					p->setUniformColorAlpha(c.a);
				}
				if (((type - 0x22) & ~6) == 0)
				{
					const Color c = p->getEndColor();
					p->setUniformColorEnd(c.r, c.g, c.b);   // (end alpha +0x2e8 not kept by GDParticleSystem)
				}
			}
			if (top)
				for (GDParticleSystem* o : _particles)
					if (o) updateParticleValueForType(v, type, o);
		}

		// updateSliderForType 0x5ca250
		void updateSliderForType(int type)
		{
			auto it = _sliders[0].find(type);
			if (it == _sliders[0].end()) return;
			const float lo = maxSliderValueForType(type);
			float s = (valueForParticleValue(type) - lo) / (minSliderValueForType(type) - lo);
			s = s <= 1.f ? s : 1.f;
			s = 0.f <= s ? s : 0.f;
			it->second->setValue(s);
		}

		// updateInputNodeStringForType 0x5ca4e0
		void updateInputNodeStringForType(int type)
		{
			auto it = _inputs[0].find(type);
			if (it == _inputs[0].end()) return;
			const float v = valueForParticleValue(type);
			char buf[64];
			if (particleValueIsInt(type)) std::snprintf(buf, sizeof buf, "%i", (int)v);
			else std::snprintf(buf, sizeof buf, "%.02f", (double)v);
			_updating = true;
			it->second->setString(buf);
			_updating = false;
		}

		// sliderChanged 0x5ca3c0
		void sliderChanged(int type, SliderThumb* thumb)
		{
			const float lo = maxSliderValueForType(type);
			float v = (minSliderValueForType(type) - lo) * thumb->getValue() + lo;
			if (particleValueIsInt(type)) v = std::round(v);
			else v = std::round(v * 100.f) / 100.f;
			updateParticleValueForType(v, type);
			updateSliderForType(type);
			updateInputNodeStringForType(type);
		}

		// sliderBegan 0x5ca2f0 / sliderEnded 0x5ca3b0: the preview's draw mode while a thumb is held
		static int sliderDrawMode(int type)
		{
			switch (type)
			{
			case 6: case 7: case 8: case 9: return 3;
			case 10: case 11: case 50: case 52: return 1;
			case 12: case 13: return 2;
			default: return 0;
			}
		}

		// textChanged 0x5c81d0
		void textChanged(int type, GDTextInput* input)
		{
			if (_updating) return;
			const float typed = (float)std::atof(input->getString().c_str());
			float v = typed;
			if (type == 5)
			{
				v = 1.f;
				if (1.f <= typed) v = typed;
			}
			updateParticleValueForType(v, type);
			updateSliderForType(type);
		}

		void onToggleBlending() { updateParticleValueForType(_particle->isBlendAdditive() ? 0.f : 1.f, 0x3a); }              // 0x5c6900
		void onToggleStartRotationIsDir() { updateParticleValueForType(_particle->getRotationIsDir() ? 0.f : 1.f, 0x3c); }   // 0x5c69d0

		// onAnimateOnTrigger 0x5c6ad0, onAnimateActiveOnly 0x5c6b60, onQuickStart 0x5c6bf0: the flag on the object(s)
		void setObjectFlag(int offset, bool v)
		{
			if (_obj) _obj->gd->f<bool>(offset) = v;
			else
				for (EditorObjectEntry* e : _objs) e->gd->f<bool>(offset) = v;
		}
		void onAnimateOnTrigger()
		{
			_animateOnTrigger = !_animateOnTrigger;
			setObjectFlag(0x599, _animateOnTrigger);
		}
		void onAnimateActiveOnly()
		{
			_onlyAnimateActive = !_onlyAnimateActive;
			setObjectFlag(0x5b0, _onlyAnimateActive);
		}
		void onQuickStart()
		{
			_quickStart = !_quickStart;
			setObjectFlag(0x710, _quickStart);
		}

		// onDynamicColor 0x5c6c80
		void onDynamicColor()
		{
			const bool was = _useObjectColor;
			_useObjectColor = !was;
			if (!was && _particle->getUniformObjColor()) _particle->setUniformObjColor(false);
			if (_obj) _obj->gd->f<bool>(0x331) = _useObjectColor;
			else
				for (size_t i = 0; i < _objs.size(); i++)
				{
					_objs[i]->gd->f<bool>(0x331) = _useObjectColor;
					GDParticleSystem* p = i < _particles.size() ? _particles[i] : nullptr;
					if (_useObjectColor && p && p->getUniformObjColor()) p->setUniformObjColor(false);
				}
			_uniformColorToggler->toggle(_particle->getUniformObjColor());
			_objColorToggler->toggle(_useObjectColor);
		}

		// onUniformColor 0x5c6da0
		void onUniformColor()
		{
			updateParticleValueForType(_particle->getUniformObjColor() ? 0.f : 1.f, 0x38);
			if (_particle->getUniformObjColor())
			{
				if (_obj) _obj->gd->f<bool>(0x331) = false;
				else
					for (EditorObjectEntry* e : _objs) e->gd->f<bool>(0x331) = false;
				_useObjectColor = false;
			}
			_uniformColorToggler->toggle(_particle->getUniformObjColor());
			_objColorToggler->toggle(_useObjectColor);
		}

		// onSelectColor 0x5c6e80: ColorSelectPopup::create(ColorAction from the colour, colour id 0), tagged with the
		// sender's tag, closing into colorSelectClosed. ColorSelectPopup with a bare colour not ported.
		void onSelectColor(int) {}

		// colorSelectClosed 0x5c7500 (for the ColorSelectPopup above)
		void colorSelectClosed(int tag, Color32 c)
		{
			if (tag == 0)
			{
				_preview->setColor(Color32(c.r, c.g, c.b, 255));
				_previewColorSprite->setColor(Color32(c.r, c.g, c.b, 255));
				_perfLogLabel->setColor(Color32((uint8_t)(255 - c.r), (uint8_t)(255 - c.g), (uint8_t)(255 - c.b), 255));
				return;
			}
			const int base = tag == 1 ? 0x1a : tag == 2 ? 0x22 : 0;
			if (!base) return;
			updateParticleValueForType((float)c.r / 255.f, base);
			updateParticleValueForType((float)c.g / 255.f, base + 2);
			updateParticleValueForType((float)c.b / 255.f, base + 4);
			for (int k = 0; k < 3; k++) updateInputNodeStringForType(base + k * 2);
			for (int k = 0; k < 3; k++) updateSliderForType(base + k * 2);
			if (tag == 1)
			{
				_startColorSprite->setColor(Color32(c.r, c.g, c.b, 255));
				const Color s = _particle->getStartColor(), e = _particle->getEndColor();
				_particle->setUniformColorStart(s.r, s.g, s.b);
				_particle->setUniformColorAlpha(s.a);
				_particle->setUniformColorEnd(e.r, e.g, e.b);
			}
			else
				_endColorSprite->setColor(Color32(c.r, c.g, c.b, 255));
		}

		// onDuplicateColor 0x5c6fb0: the start colour's rgb into the end colour
		void onDuplicateColor()
		{
			updateParticleValueForType(_particle->getStartColor().r, 0x22);
			updateParticleValueForType(_particle->getStartColor().g, 0x24);
			updateParticleValueForType(_particle->getStartColor().b, 0x26);
			updateInputNodeStringForType(0x22);
			updateInputNodeStringForType(0x24);
			updateInputNodeStringForType(0x26);
			updateSliderForType(0x22);
			updateSliderForType(0x24);
			updateSliderForType(0x26);
			_endColorSprite->setColor(toColor3(_particle->getStartColor()));
		}

		// ParticleGameObject::setParticleString 0x6424c0 on the editor object
		static void setParticleString(EditorObjectEntry* e, const std::string& s)
		{
			GDObj& o = *e->gd;
			o.strings[0x5b8] = s;
			o.f<uint64_t>(0x5c8) = s.size();
		}
		// ParticleGameObject::updateParticle 0x642550: the editor rebuilds the object
		void updateParticle(EditorObjectEntry* e)
		{
			if (!_ed) return;
			_ed->refreshObjectNodes(e);
			_ed->updatePreviewParticle(e);
		}

		// onCopySettings 0x5c7120
		void onCopySettings()
		{
			if (!_obj) return;
			setParticleString(_obj, saveParticleToString(_particle));
			_obj->gd->f<bool>(0x708) = _particle->getUniformObjColor();
			if (!_ed) return;
			s_clipboard.editor = _ed;
			s_clipboard.str = _obj->gd->strings[0x5b8];
			s_clipboard.uniform = _obj->gd->f<bool>(0x708);
			s_clipboard.animateOnTrigger = _obj->gd->f<bool>(0x599);
		}

		// onPasteSettings 0x5c7370: the copied particle onto the object(s), then closes without saving the popup's
		void onPasteSettings()
		{
			if (!_ed) return;
			if (s_clipboard.editor == _ed)
			{
				auto paste = [&](EditorObjectEntry* e) {
					setParticleString(e, s_clipboard.str);
					e->gd->f<bool>(0x708) = s_clipboard.uniform;
					e->gd->f<bool>(0x599) = s_clipboard.animateOnTrigger;
					updateParticle(e);
				};
				if (_obj) paste(_obj);
				else
					for (EditorObjectEntry* e : _objs) paste(e);
			}
			willClose();
			close();
		}

		// onMode 0x5c77e0
		void onMode(int tag)
		{
			if (tag == _selectedMode) tag = 0;
			_selectedMode = tag;
			_preview->_particleMode = tag;
			for (int i = 0; i < 3; i++) _modeSprites[i]->updateBGImage(res(_selectedMode == i + 1 ? "GJ_button_01.png" : "GJ_button_04.png"));
		}

		// onSelectParticleTexture 0x5c78c0
		void onSelectParticleTexture(Node* sender)
		{
			int index = sender->getTag();
			if (index < 0) index = 0;
			else if (index > 360) index = 361;
			_particleIndex = index;
			char frame[32];
			std::snprintf(frame, sizeof frame, "particle_%02d_001.png", index);
			_particle->setDisplayFrame(SpriteFrameCache::getInstance()->getSpriteFrameByName(frame));
			updateParticleValueForType((float)_particleIndex, 0x3f);
			refreshTexturePage();
			_selectSprite->setPosition(_selectSprite->getParent()->convertToNodeSpace(
				sender->getParent()->convertToWorldSpace(sender->getPosition())));
		}

		// 0x5c7c90: the texture page's buttons, the select frame and "page/5"
		void refreshTexturePage()
		{
			if ((unsigned)_texturePage > 4) _texturePage = 0;
			for (size_t i = 0; i < _textureButtons.size(); i++)
				_textureButtons[i]->setVisible((int)i / 88 == _texturePage);
			const Size win = Director::getInstance()->getVisibleSize();
			const Vec2 base(win.width * 0.5f - 56.f, win.height * 0.5f + 75.f);
			const int local = _particleIndex % 88;
			_selectSprite->setVisible(_particleIndex / 88 == _texturePage);
			_selectSprite->setPosition(base + Vec2((float)(local % 11) * 24.f, (float)(local / 11) * -24.f));
			if (_texturePageLabel)
			{
				char t[16];
				std::snprintf(t, sizeof t, "%i/%i", _texturePage + 1, 5);
				_texturePageLabel->setString(t);
			}
		}

		// 0x5c7e50: the arrows (tags -1 / 1)
		void onTexturePage(int tag)
		{
			_texturePage = (_texturePage + 5 + tag) % 5;
			refreshTexturePage();
		}

		// centerAlignParticle 0x5c7a00
		void centerAlignParticle() { _particle->setPosition(Vec2(60.f, 90.f)); }

		// onPage 0x5c7a50
		void onPage(int tag)
		{
			_page = tag;
			for (int i = 1; i <= 4; i++)
			{
				const bool on = _page == i;
				_pageNodes[i - 1]->setVisible(on);
				_pageSprites[i - 1]->updateBGImage(res(on ? "GJ_button_01.png" : "GJ_button_04.png"));
				for (auto& [type, input] : _inputs[i])
				{
					input->setTouchEnabled(on);
					if (!on) input->detach();
				}
				for (auto& [type, slider] : _sliders[i]) slider->_touchLogic->setEnabled(on);
				for (Node* n : _pageObjects[i - 1]) n->setVisible(on);
			}
			if (_page == 1) toggleGravityMode(_particle->getEmitterModeInt() == 0);
			if (_page == 4) refreshTexturePage();
		}

		// update 0x5c7ea0: the performance log every 0.1 s, and the preview restarted after duration + life + respawn
		void update(float dt) override
		{
			if (_perfLogEnabled)
			{
				_perfLogElapsed += dt;
				if (0.1 <= (double)_perfLogElapsed)
				{
					_perfLogElapsed = 0.f;
					// CCParticleSystem::getParticleDrawCost: the last update's sum of size^2 over live particles x 0.0785398
					float sum = 0.f;
					const auto& ps = _particle->getParticles();
					const int count = _particle->getParticleCount();
					for (int i = 0; i < count && i < (int)ps.size(); i++) sum += ps[(size_t)i].size * ps[(size_t)i].size;
					const float cost = (sum * 0.07853982f) / 10.f;
					char t[64];
					std::snprintf(t, sizeof t, "%i/%i\n%.0f", count, _particle->getTotalParticles(), (double)cost);
					_perfLogLabel->setString(t);
				}
			}
			const float duration = _particle->getDuration();
			if (0.f <= duration)
			{
				_elapsed += dt;
				float r = _respawnResult;
				if (r < 0.f)
				{
					const float respawn = _particle->getRespawn(), var = _particle->getRespawnVar();
					float x = respawnRand();
					if (0.f <= ((x + x) - 1.f) * var + respawn)
					{
						x = respawnRand();
						r = ((x + x) - 1.f) * var + respawn;
					}
					else
						r = 0.f;
					_respawnResult = r;
				}
				if (_particle->getLife() + _particle->getLifeVar() + r + duration < _elapsed)
				{
					_elapsed = 0.f;
					_respawnResult = -1.f;
					_particle->resetSystem();
				}
			}
			// sliderBegan / sliderEnded
			int drawMode = 0;
			for (auto& [type, slider] : _sliders[0])
				if (slider->getThumb()->isSelected()) drawMode = sliderDrawMode(type);
			_preview->_drawMode = drawMode;
		}

		// onTogglePerfLog 0x5c8110
		void onTogglePerfLog()
		{
			GameManager::getInstance()->toggleGameVariable("0178");
			_perfLogEnabled = GameManager::getInstance()->getGameVariable("0178");
			_perfLogElapsed = 1.f;
			_perfLogLabel->setVisible(_perfLogEnabled);
		}

		// onDurationForever 0x5c8330, onMaxEmission 0x5c8380, onCalcEmission 0x5c83d0
		void setAndReset(float v, int type)
		{
			updateParticleValueForType(v, type);
			updateSliderForType(type);
			updateInputNodeStringForType(type);
			_particle->resetSystem();
		}
		void onDurationForever() { setAndReset(-1.f, 2); }
		void onMaxEmission() { setAndReset(-1.f, 5); }
		void onCalcEmission()
		{
			const float lifeVar = _particle->getLifeVar(), life = _particle->getLife();
			float v = -1.f;
			if (0.f < life + lifeVar) v = (float)(unsigned)_particle->getTotalParticles() / (life + lifeVar);
			setAndReset(v, 5);
		}

		// onPosType 0x5ca690: the other two position togglers off
		void onPosType(int tag)
		{
			updateParticleValueForType((float)tag, 0x39);
			if (tag != 0) _freeToggler->toggle(false);
			if (tag != 1) _relativeToggler->toggle(false);
			if (tag != 2) _groupedToggler->toggle(false);
		}

		// onEmitterMode 0x5ca710
		void onEmitterMode(int tag)
		{
			updateParticleValueForType((float)tag, 0x3e);
			_gravityToggler->toggle(tag == 0);
			_radiusToggler->toggle(tag == 1);
			toggleGravityMode(_particle->getEmitterModeInt() == 0);
		}

		// toggleGravityMode 0x5ca790: types 8-17 for gravity, 50-55 for radius
		void toggleGravityMode(bool gravity)
		{
			auto show = [&](int type, bool on) {
				if (auto it = _inputs[0].find(type); it != _inputs[0].end())
				{
					it->second->setVisible(on);
					it->second->setTouchEnabled(on);
				}
				if (auto it = _sliders[0].find(type); it != _sliders[0].end())
				{
					it->second->setVisible(on);
					it->second->_touchLogic->setEnabled(on);
				}
			};
			for (int t = 8; t < 18; t++) show(t, gravity);
			for (int t = 50; t < 56; t++) show(t, !gravity);
			for (Node* n : _gravityObjects) n->setVisible(gravity);
			for (Node* n : _radiusObjects) n->setVisible(!gravity);
			_preview->_gravityMode = _particle->getEmitterModeInt() == 0;
		}

		// willClose 0x5caa00: every input closed and let go
		void willClose()
		{
			for (auto& [type, input] : _inputs[0])
			{
				input->onTextChanged = nullptr;
				input->detach();
			}
		}

		// onClose 0x5caa90: the particle string(s) back to the object(s), +0x70c = the page, +0x708 = uniform colour
		void onClose()
		{
			if (_closing) return;
			_closing = true;
			willClose();
			if (_obj)
			{
				setParticleString(_obj, saveParticleToString(_particle));
				_obj->gd->f<int>(0x70c) = _page;
				_obj->gd->f<bool>(0x708) = _particle->getUniformObjColor();
				updateParticle(_obj);
			}
			else
				for (size_t i = 0; i < _objs.size(); i++)
				{
					GDParticleSystem* p = i < _particles.size() ? _particles[i] : nullptr;
					if (!p) continue;   // GD would crash on the null it stored
					setParticleString(_objs[i], saveParticleToString(p));
					_objs[i]->gd->f<bool>(0x708) = p->getUniformObjColor();
					updateParticle(_objs[i]);
				}
			close();
		}

		bool inPreview(PointerEvent* e) const
		{
			if (!isVisible() || !_preview) return false;
			const Vec2 p = _preview->convertToNodeSpace(GDMenu::pointerToWorld(e));
			return ax::Rect(0.f, 0.f, 120.f, 180.f).containsPoint(p);
		}

		// ccTouchMoved 0x5cace0: mode 0 moves the particle; 1 = pos var / start radius, 2 = gravity / end radius,
		// 3 = speed and angle (gravity) or angle (radius)
		void touchMoved(PointerEvent* e)
		{
			const Vec2 p = _preview->convertToNodeSpace(GDMenu::pointerToWorld(e));
			const int emitter = _particle->getEmitterModeInt();
			if (!ax::Rect(0.f, 0.f, 120.f, 180.f).containsPoint(p)) return;
			const int mode = _selectedMode;
			if (mode == 0)
			{
				_particle->setPosition(p + _touchOffset);
				return;
			}
			const Vec2 d = _particle->getPosition() - p;
			int last;
			if ((mode == 1 || mode == 2) && emitter != 0)
			{
				last = mode == 1 ? 0x32 : 0x34;
				updateParticleValueForType(d.length(), last);
				updateInputNodeStringForType(last);
			}
			else if (mode == 1)
			{
				updateParticleValueForType(std::fabs(d.x), 10);
				updateParticleValueForType(std::fabs(d.y), 11);
				updateInputNodeStringForType(10);
				updateSliderForType(10);
				updateInputNodeStringForType(11);
				last = 11;
			}
			else if (mode == 2)
			{
				const Vec2 g = d * -10.f;
				updateParticleValueForType(g.x, 12);
				updateParticleValueForType(g.y, 13);
				updateInputNodeStringForType(12);
				updateSliderForType(12);
				updateInputNodeStringForType(13);
				last = 13;
			}
			else if (mode == 3)
			{
				float angle;
				if (emitter == 0)
				{
					updateParticleValueForType(d.length() * 4.f, 8);
					angle = std::atan2(d.y, d.x) * 57.29578f + 180.f;
				}
				else
					angle = std::atan2(d.y, d.x) * 57.29578f;
				if (angle > 180.f) angle += -360.f;
				else if (angle < -180.f) angle += 360.f;
				updateParticleValueForType(-angle, 6);
				if (emitter == 0)
				{
					updateInputNodeStringForType(8);
					updateSliderForType(8);
				}
				updateInputNodeStringForType(6);
				last = 6;
			}
			else
				return;
			updateSliderForType(last);
		}

		LevelEditorLayer* _ed = nullptr;
		EditorObjectEntry* _obj = nullptr;              // +0x2a8 m_targetObject
		std::vector<EditorObjectEntry*> _objs;          // +0x2b0 m_targetObjects
		std::vector<GDParticleSystem*> _particles;      // +0x2b8 one per object (retained)
		GDParticleSystem* _particle = nullptr;          // +0x2c8
		bool _updating = false;                         // +0x2c0
		ParticlePreviewLayer* _preview = nullptr;       // +0x318
		Node* _pageNodes[4] = {};                       // +0x2f8
		ButtonSprite* _pageSprites[4] = {};             // +0x300 (their items)
		std::vector<Node*> _pageObjects[4];             // +0x310
		std::map<int, GDTextInput*> _inputs[5];         // +0x2e8: [0] every type, [1..4] by page
		std::map<int, Slider*> _sliders[5];             // +0x2f0
		std::vector<Node*> _gravityObjects;             // +0x3c0
		std::vector<Node*> _radiusObjects;              // +0x3c8
		ButtonSprite* _modeSprites[3] = {};             // m_mode1Button.. (their sprites)
		MenuItemToggler* _freeToggler = nullptr;        // +0x340
		MenuItemToggler* _relativeToggler = nullptr;    // +0x348
		MenuItemToggler* _groupedToggler = nullptr;     // +0x350
		MenuItemToggler* _objColorToggler = nullptr;    // +0x358
		MenuItemToggler* _uniformColorToggler = nullptr;// +0x360
		MenuItemToggler* _gravityToggler = nullptr;     // +0x368
		MenuItemToggler* _radiusToggler = nullptr;      // +0x370
		Sprite* _selectSprite = nullptr;                // +0x378
		std::vector<MenuItemSpriteExtra*> _textureButtons;   // +0x380
		Label* _texturePageLabel = nullptr;             // +0x398
		int _texturePage = 0;                           // +0x3a0
		Sprite* _previewColorSprite = nullptr;          // +0x3a8
		Sprite* _startColorSprite = nullptr;            // +0x3b0
		Sprite* _endColorSprite = nullptr;              // +0x3b8
		bool _perfLogEnabled = false;                   // +0x3d0
		float _perfLogElapsed = 0.f;                    // +0x3d4
		Label* _perfLogLabel = nullptr;                 // +0x3d8
		int _particleIndex = 0;                         // +0x3e0
		int _page = 0;                                  // +0x3e4
		bool _useObjectColor = false;                   // +0x3e8
		bool _animateOnTrigger = false;                 // +0x3e9
		bool _onlyAnimateActive = false;                // +0x3ea
		bool _quickStart = false;                       // +0x3eb
		float _respawnResult = -1.f;                    // +0x3ec
		float _elapsed = 0.f;                           // +0x338
		int _selectedMode = 0;                          // +0x33c
		bool _touching = false;                         // +0x2d8 (the tracked touch)
		Vec2 _touchOffset;                              // +0x2dc
		bool _closing = false;
	};
}

// CreateParticlePopup::create 0x5c11f0 with an empty string
bool showCreateParticlePopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs)
{
	auto* popup = new CreateParticlePopup();
	if (!popup->initPopup(obj, obj ? std::vector<EditorObjectEntry*>() : objs, std::string()))
	{
		delete popup;
		return false;
	}
	popup->autorelease();
	popup->show();
	return true;
}
