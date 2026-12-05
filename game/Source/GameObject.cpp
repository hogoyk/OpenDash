#include "GameObject.h"
#include "OdPose.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "OdNotifyDefer.h"
#include "OdPool.h"
#include "ODPrefetch.h"
#include <mutex>
#include <map>
#include <unordered_map>
#ifdef _MSC_VER
#include <intrin.h>
#endif
#include "ODEnv.h"
#include "axmol/base/RefPtr.h"
#include "GDParentModes.h"
#include "GDParticleSystem.h"
#include "GameManager.h"
#include "GJRobotSprite.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/SpriteBatchNode.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/rhi/Program.h"   // (fast colour: a sprite's program type)
#include "BaseGameLayer.h"
#include "CircleWave.h"
#include "EffectGameObject.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/log.h"
#include "GameToolbox/rand.h"
#include "PlayLayer.h"
#include "PlayerObject.h"
#include "axmol/platform/FileUtils.h"
#include <fmt/format.h>
#include <fstream>
#include <set>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_set>
#include <cstdlib>

USING_NS_AX;

int GameObject::s_physTick = 0;

// Mark a batched sprite and its sub-sprites dirty (a flattened child has no parent to propagate it).
static void markSpriteBatchDirty(ax::Sprite* s)
{
	s->setDirty(true);
	for (ax::Node* child : s->getChildren())
		if (auto* sp = dynamic_cast<ax::Sprite*>(child))
			markSpriteBatchDirty(sp);
}

// EnhancedGameObject::customSetup -> createRotateAction(speed deg/s, dir; 0 = random +-1) (2.2081 0x1a4f70).
// Key 97 replaces the speed with dir +1; key 98 disables. Orbs 1022/1330 spin as RingObjects.
static const std::unordered_map<int, std::pair<float, int>> kGDRotateActions = {
	{85, {90.f, 0}}, {86, {90.f, 0}}, {87, {90.f, 0}}, {88, {300.f, 0}}, {89, {360.f, 0}}, {97, {90.f, 0}},
	{98, {360.f, 0}}, {137, {90.f, 0}}, {138, {90.f, 0}}, {139, {90.f, 0}}, {154, {135.f, 0}},
	{155, {135.f, 0}}, {156, {135.f, 0}}, {180, {90.f, 0}}, {181, {90.f, 0}}, {182, {90.f, 0}},
	{183, {360.f, 0}}, {184, {360.f, 0}}, {185, {360.f, 0}}, {186, {300.f, 0}}, {187, {360.f, 0}},
	{188, {360.f, 0}}, {222, {90.f, 0}}, {223, {90.f, 0}}, {224, {90.f, 0}}, {375, {-126.f, 0}},
	{376, {-108.f, 0}}, {377, {-90.f, 0}}, {378, {-72.f, 0}}, {394, {90.f, 0}}, {395, {90.f, 0}},
	{396, {90.f, 0}}, {397, {300.f, 0}}, {398, {360.f, 0}}, {399, {360.f, 0}}, {675, {240.f, 0}},
	{676, {300.f, 0}}, {677, {360.f, 0}}, {678, {360.f, 0}}, {679, {360.f, 0}}, {680, {360.f, 0}},
	{740, {300.f, 0}}, {741, {360.f, 0}}, {742, {360.f, 0}}, {997, {90.f, 0}}, {998, {90.f, 0}},
	{999, {90.f, 0}}, {1000, {90.f, 0}}, {1019, {45.f, 0}}, {1020, {45.f, 0}}, {1021, {45.f, 0}},
	{1055, {270.f, 0}}, {1056, {270.f, 0}}, {1057, {270.f, 0}}, {1058, {270.f, 0}}, {1059, {270.f, 0}},
	{1060, {270.f, 0}}, {1061, {270.f, 0}}, {1521, {-126.f, 0}}, {1522, {-108.f, 0}}, {1523, {-90.f, 0}},
	{1524, {-72.f, 0}}, {1525, {-126.f, 0}}, {1526, {-108.f, 0}}, {1527, {-90.f, 0}}, {1528, {-72.f, 0}},
	{1582, {216.f, 1}}, {1619, {720.f, -1}}, {1620, {1080.f, -1}}, {1705, {300.f, 0}}, {1706, {360.f, 0}},
	{1707, {360.f, 0}}, {1708, {300.f, 0}}, {1709, {360.f, 0}}, {1710, {360.f, 0}}, {1734, {240.f, 0}},
	{1735, {300.f, 0}}, {1736, {360.f, 0}}, {1752, {270.f, 1}}, {1831, {270.f, 0}}, {1832, {270.f, 0}},
	{1833, {270.f, 0}}, {1834, {270.f, 0}}};
static bool isRotatingObjectID(int id) { return kGDRotateActions.count(id) || id == 1022 || id == 1330; }

// GameObject::addGlow (IDA :165809): only this hard-coded id set gets a glow, not every id with a "_glow_" frame.
static bool gdHasGlow(int id)
{
	static const int kRanges[][2] = {
		{1, 4}, {6, 8}, {35, 36}, {39, 40}, {44, 44}, {62, 62}, {65, 72}, {74, 78}, {81, 84}, {90, 92}, {95, 96},
		{103, 103}, {116, 119}, {121, 122}, {140, 141}, {143, 147}, {160, 163}, {165, 179}, {183, 188},
		{192, 192}, {194, 197}, {200, 210}, {212, 213}, {215, 220}, {247, 250}, {252, 258}, {260, 261},
		{263, 265}, {267, 272}, {274, 275}, {289, 289}, {291, 291}, {294, 297}, {299, 299}, {301, 301},
		{305, 305}, {307, 307}, {309, 309}, {311, 311}, {315, 315}, {317, 317}, {321, 321}, {323, 323},
		{326, 329}, {331, 331}, {333, 333}, {337, 337}, {339, 339}, {343, 343}, {345, 345}, {349, 349},
		{351, 351}, {353, 353}, {355, 355}, {369, 370}, {373, 374}, {392, 392}, {397, 399}, {458, 459},
		{467, 475}, {483, 484}, {492, 493}, {651, 652}, {661, 666}, {673, 680}, {709, 712}, {726, 729},
		{740, 742}, {1022, 1022}, {1154, 1158}, {1202, 1210}, {1220, 1226}, {1260, 1265}, {1330, 1330},
		{1332, 1334}, {1338, 1345}, {1594, 1594}, {1619, 1620}, {1701, 1704}, {1708, 1710}, {1734, 1736},
		{1751, 1751}, {1903, 1905}, {1908, 1911}, {3004, 3005}, {3027, 3027}};
	for (auto& r : kRanges)
		if (id >= r[0] && id <= r[1]) return true;
	return false;
}

// Glow colour class: LOCKED (byte 931) = fixed colour set once (orbs/pads); CUSTOM (byte 929) = light BG, or channel
// 1007 with LBG (byte 930); otherwise the live main colour (setObjectColor -> setGlowColor, :165363).
static bool gdLockedGlowColor(int id, ax::Color32& out)
{
	switch (id)
	{
	case 35: case 36: out = {255, 175, 0}; return true;
	case 140: case 141: out = {255, 0, 255}; return true;
	case 67: case 84: out = {0, 255, 255}; return true;
	case 1332: case 1333: out = {255, 100, 100}; return true;
	case 1022: case 1704: out = {25, 255, 25}; return true;
	case 1751: out = {200, 0, 255}; return true;
	case 3004: case 3005: out = {100, 0, 255}; return true;
	default: return false;
	}
}
static int gdCustomGlowMode(int id)   // 0 = main colour, 1 = light BG, 2 = channel 1007 (LBG)
{
	switch (id)
	{
	case 1330: case 1594: case 177: case 178: case 179: case 1701: case 1702: case 1703: case 1619: case 1620:
	case 183: case 184: case 185: case 186: case 187: case 188:   // saws: customSetup LABEL_233 sets byte 929 (:182025-182037)
	case 143:   // breakable: updateVisibility setGlowColor(+11040 light BG) each frame (:95996-95997)
		return 1;
	case 397: case 398: case 399: case 675: case 676: case 677: case 1708: case 1709: case 1710:
	case 1734: case 1735: case 1736:
		return 2;
	default:
		return 0;
	}
}


// GameObject::createWithFrame (2.2091 0x28ada0): CCSprite::initWithSpriteFrameName, then commonSetup (initTail); the
// frame name comes without its ".png"
bool GameObject::init(std::string_view frame, std::string_view glowFrame)
{
	auto* frames = SpriteFrameCache::getInstance();
	if (frame.empty() || !Sprite::initWithSpriteFrameName(fmt::format("{}.png", frame))) return false;
	return initTail(glowFrame.empty() ? nullptr : frames->getSpriteFrameByName(fmt::format("{}.png", glowFrame)));
}

GameObject* GameObject::createFast(ax::SpriteFrame* frame, ax::SpriteFrame* glowFrame)
{
	auto pRet = new (std::nothrow) GameObject();
	if (pRet && pRet->Sprite::initWithSpriteFrame(frame) && pRet->initTail(glowFrame))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// GameObject::createGlow (2.2091 0x28b8f0): a previous glow is dropped; the new one is retained, at the object's position,
// opacity 255. Its blend is the glow batch's {GL_SRC_ALPHA, GL_ONE} (setupLayers :434939), additive on premultiplied frames.
void GameObject::createGlow(ax::SpriteFrame* frame)
{
	if (_glowSprite)
	{
		_glowSprite->removeFromParentAndCleanup(true);
		_glowSprite->release();
		_glowSprite = nullptr;
	}
	if (!frame || !(_glowSprite = Sprite::createWithSpriteFrame(frame))) return;
	_glowSprite->retain();
	_glowSprite->setStretchEnabled(false);
	_glowSprite->setBlendFunc(ax::BlendFunc::ADDITIVE);
	_glowSprite->setPosition(getPosition());
	_glowSprite->setOpacity(255);
}

// level objects build their glow at stream-in
void GameObject::materializeGlow()
{
	if (_glowSprite || !_glowFrame) return;
	const bool share = ax::Sprite::s_odShareScope;
	ax::Sprite::s_odShareScope = true;   // (as the level load built them)
	createGlow(_glowFrame);
	ax::Sprite::s_odShareScope = share;
	if (!_glowSprite) return;
	_glowSprite->setScaleX(getScaleX());
	_glowSprite->setScaleY(getScaleY());
	_glowSprite->setRotationSkewX(getRotationSkewX());
	_glowSprite->setRotationSkewY(getRotationSkewY());
	_glowSprite->setOpacity(_glowOpacity);
}

void GameObject::evictGlow()
{
	if (!_glowSprite || !_glowFrame) return;
	_glowOpacity = _glowSprite->getOpacity();
	_glowSprite->release();
	_glowSprite = nullptr;
}

bool GameObject::initTail(ax::SpriteFrame* glowFrame)
{
	_editorEnabled = GameManager::getInstance()->m_editorEnabled;   // (commonSetup 0x18dcf0)

	// GameObject::addGlow (2.2081 0x18dee0): returns at once for an editor object (+0x28d)
	if (glowFrame && !_editorEnabled)
	{
		_glowFrame = glowFrame;
		_hasGlow = true;
		static const bool eager = odGetenv("OPENDASH_K1EXPORT") != nullptr;
		if (eager) { materializeGlow(); _glowFrame = nullptr; }
	}

	// explicit premultiplied blend: the alpha-0 additive trick in update() depends on it
	this->setBlendFunc(ax::BlendFunc::ALPHA_PREMULTIPLIED);
	// (a node's colour / opacity cascade is off by default: GD's children are coloured one by one)
	return true;
}

// GD's CCSprite vertex mods (m_fTlVertexMod...): a corner moves toward its vertical partner by m * height, cropping the
// tile (setupCustomSprites IDA :609620, rock slopes 1794-1810). object.json child key "vmod": [tl,tr,bl,br].
namespace {
class VertexModSprite : public ax::Sprite
{
  public:
	float vm[4] = {0.f, 0.f, 0.f, 0.f};
	static VertexModSprite* create(const std::string& frame)
	{
		auto* s = new VertexModSprite();
		if (s->initWithSpriteFrameName(frame)) { s->autorelease(); return s; }
		delete s;
		return nullptr;
	}
	// every quad rebuild goes through these two virtuals, so the mods survive any rebuild
	void setTextureCoords(const ax::Rect& rect, ax::V3F_T2F_C4B_Quad* outQuad) override
	{
		ax::Sprite::setTextureCoords(rect, outQuad);
		if (outQuad) applyMods(*outQuad, false, true);
	}
	void setVertexCoords(const ax::Rect& rect, ax::V3F_T2F_C4B_Quad* outQuad) override
	{
		ax::Sprite::setVertexCoords(rect, outQuad);
		if (outQuad) applyMods(*outQuad, true, false);
	}
	// a batched sprite's corners are recomputed in world space by updateTransform
	void updateTransform() override
	{
		const bool dirty = isDirty();
		ax::Sprite::updateTransform();
		if (dirty && _batchNode)
		{
			applyMods(_quad, true, false);
			if (_textureAtlas) _textureAtlas->updateQuad(_quad, _atlasIndex);
		}
	}

  private:
	void applyMods(ax::V3F_T2F_C4B_Quad& quad, bool positions, bool uvs)
	{
		const auto q = quad;   // always from the freshly built (unmodified) corners
		auto mv = [&](ax::V3F_T2F_C4B& c, const ax::V3F_T2F_C4B& o, float m) {
			if (m == 0.f) return;
			if (positions) c.position += (o.position - c.position) * m;
			if (uvs)
			{
				c.texCoord.u += (o.texCoord.u - c.texCoord.u) * m;
				c.texCoord.v += (o.texCoord.v - c.texCoord.v) * m;
			}
		};
		mv(quad.tl, q.bl, vm[0]);
		mv(quad.tr, q.br, vm[1]);
		mv(quad.bl, q.tl, vm[2]);
		mv(quad.br, q.tr, vm[3]);
	}
};
}   // namespace

// an object.json entry's "color_channel": 0 base, 1 detail, 2 black; 404 when it has none, -1 for a name it does not know
static int jsonColorKind(const nlohmann::json& j)
{
	static const std::pair<const char*, int> kKinds[] = {{"base", 0}, {"detail", 1}, {"black", 2}};
	const auto it = j.find("color_channel");
	if (it == j.end()) return 404;
	for (const auto& [name, kind] : kKinds)
		if (*it == name) return kind;
	return -1;
}

// (a plain quad with the mods baked in: the object layer's retained runs may batch it)
const std::type_info& GameObject::vertexModSpriteType() { return typeid(VertexModSprite); }

void GameObject::addCustomSprites(const nlohmann::json& j, ax::Sprite* parent, int parentZAccum)
{
	for (const nlohmann::json& jsonObj : j)
	{
		ax::Sprite* s = nullptr;
		if (jsonObj.contains("vmod"))
		{
			if (auto* v = VertexModSprite::create(jsonObj.at("texture_name").get<std::string>()))
			{
				for (int k = 0; k < 4; ++k) v->vm[k] = static_cast<float>(jsonObj.at("vmod")[k]);
				v->setTextureRect(v->getTextureRect(), v->isTextureRectRotated(), v->getContentSize());
				s = v;
			}
		}
		else
			s = ax::Sprite::createWithSpriteFrameName(jsonObj.at("texture_name").get<std::string>());
		if (!s)
			continue;
		parent->addChild(s);
		// A child of a plain Node: it carries its own premultiplied blend (the alpha-0 additive trick).
		s->setBlendFunc(ax::BlendFunc::ALPHA_PREMULTIPLIED);
		s->setStretchEnabled(false);
		s->setAnchorPoint({static_cast<float>(jsonObj.at("anchor_x")), static_cast<float>(jsonObj.at("anchor_y"))});
		// negative scale, not setFlippedX/Y: those skip the trim offset negation in the QUAD_BATCHNODE path
		float flipX = static_cast<bool>(jsonObj.at("flip_x")) ? -1.f : 1.f;
		float flipY = static_cast<bool>(jsonObj.at("flip_y")) ? -1.f : 1.f;
		// GD places a child at the parent's real content centre + offset ("dx"/"dy"); legacy absolute x/y are wrong for trimmed frames
		const bool centreRel = jsonObj.contains("dx");
		if (centreRel)
			s->setPosition(parent->getContentSize() / 2 + ax::Vec2(static_cast<float>(jsonObj.at("dx")), static_cast<float>(jsonObj.at("dy"))));
		else
			s->setPosition({static_cast<float>(jsonObj.at("x")), static_cast<float>(jsonObj.at("y"))});
		s->setLocalZOrder(static_cast<int>(jsonObj.at("z")));
		s->setRotation(static_cast<float>(jsonObj.at("rot")));
		s->setScaleX(static_cast<float>(jsonObj.at("scale_x")) * flipX);
		s->setScaleY(static_cast<float>(jsonObj.at("scale_y")) * flipY);
		if (!centreRel && jsonObj.contains("content_x"))   // centre-relative children keep their real size
			s->setContentSize({static_cast<float>(jsonObj.at("content_x")), static_cast<float>(jsonObj.at("content_y"))});
		// a negative scale mirrors about the anchor, cocos2d's setFlip about the centre: move an off-centre-anchored quad back
		// into its box (scale-fade rings 1839-1842, 2.2091 setupCustomSprites 0x2ba966)
		if (flipX < 0.f || flipY < 0.f)
		{
			const ax::Vec2 ap = s->getAnchorPointInPoints(), sz = s->getContentSize();
			const ax::Vec3 u{flipX < 0.f ? 2.f * ap.x - sz.width : 0.f, flipY < 0.f ? 2.f * ap.y - sz.height : 0.f, 0.f};
			if (u.x != 0.f || u.y != 0.f)
			{
				ax::Vec3 d;
				s->getNodeToParentTransform().transformVector(u, &d);
				s->setPosition(s->getPosition() + ax::Vec2(d.x, d.y));
			}
		}
		// GD m_bDontDraw (+471) on a child = zero-size quad keeping its content size. The platformer checkpoint's lit piece is
		// only setVisible(false) in GD (0x4ba1d0).
		const bool ckptLit = getID() == 2063 && jsonObj.at("texture_name").get<std::string>().rfind("checkpoint_01", 0) == 0;
		if (jsonObj.value("dont_draw", false) && !ckptLit)
		{
			s->setName("od_dontdraw");   // finishAnimationSetup never drives it (a frame swap would restore the quad)
			ax::Rect zr = s->getTextureRect();
			zr.size = ax::Size(0.f, 0.f);
			s->setTextureRect(zr, s->isTextureRectRotated(), s->getContentSize());
		}
		if (const int kind = jsonColorKind(jsonObj); kind >= 0)
			_childSpritesChannel.push_back(static_cast<int16_t>(kind));
		_spriteOpacity.push_back(jsonObj.contains("opacity") ? static_cast<float>(jsonObj.at("opacity")) : 1.f);

		_childSprites.push_back(s);
		_childFrameNames.push_back(jsonObj.at("texture_name").get<std::string>());
		// accumulated authored z = ancestors' z + this sprite's z (gdclone transform.z accumulation)
		int zAcc = parentZAccum + static_cast<int>(jsonObj.at("z"));
		_childSpritesZAccum.push_back(zAcc);

		if (jsonObj.contains("children"))
			addCustomSprites(jsonObj.at("children"), s, zAcc);
	}
}


// ---- frame animations -------------------------------------------------------------------------
namespace {
struct GameAnim { int frames; float delay; const char* base; const char* colorBase; };
// GameManager::setupGameAnimations (gd-ida-decomp.cpp:622973-624634), single-frame entries dropped.
const std::unordered_map<int, GameAnim> kGameAnims = {
	{142, {4, 0.115f, "secretCoin_01", ""}},     // secret coin (:624501-624520); collected -> secretCoin_b_01
	{1329, {4, 0.115f, "secretCoin_2_01", ""}},  // user coin; collected -> secretCoin_2_b_01
	{920, {9, 0.080f, "Fire_03_looped", "Fire_03_2_looped"}},
	{921, {11, 0.080f, "Fire_04_looped", "Fire_04_2_looped"}},
	{923, {9, 0.080f, "Fire_01_looped", "Fire_01_2_looped"}},
	{924, {9, 0.080f, "Fire_02_looped", "Fire_02_2_looped"}},
	{1050, {10, 0.050f, "d_animWave_01", ""}},
	{1051, {10, 0.050f, "d_animWave_02", ""}},
	{1052, {10, 0.050f, "d_animWave_03", ""}},
	{1053, {6, 0.045f, "d_animLoading_01", "d_animLoading_01_color"}},
	{1054, {7, 0.060f, "d_animLoading_02", "d_animLoading_02_color"}},
	{1516, {10, 0.050f, "waterfallAnim", "waterfallAnim_color"}},
	{1518, {6, 0.050f, "waterSplash", ""}},
	{1519, {11, 0.060f, "starAnim", ""}},
	{1583, {4, 0.080f, "fireball_02", "fireball_02_color"}},
	{1592, {8, 0.045f, "d_animSquare_01", "d_animSquare_01"}},
	{1614, {4, 0.120f, "smallCoin_01", "smallCoin_01_color"}},
	{1618, {7, 0.050f, "explosion_01", ""}},
	{1697, {3, 0.060f, "d_zag_01", "d_zag_01_color"}},
	{1698, {2, 0.060f, "d_zag_02", "d_zag_02_color"}},
	{1699, {2, 0.060f, "d_zag_03", "d_zag_03_color"}},
	{1849, {6, 0.070f, "gj_smoke01", "gj_smoke01_color"}},
	{1850, {5, 0.100f, "gj_smoke02", "gj_smoke02_color"}},
	{1851, {8, 0.070f, "gj_drops01", "gj_drops01_color"}},
	{1852, {8, 0.070f, "gj_drops02", "gj_drops02_color"}},
	{1853, {8, 0.080f, "gj_drops03", "gj_drops03_color"}},
	{1854, {14, 0.070f, "gj_drops04", "gj_drops04_color"}},
	{1855, {16, 0.060f, "gj_drops05", "gj_drops05_color"}},
	{1856, {14, 0.070f, "gj_bubble01", "gj_bubble01_color"}},
	{1857, {3, 0.060f, "gj_lightning01", "gj_lightning01_color"}},
	{1858, {8, 0.080f, "gj_drops06", ""}},
	{1860, {11, 0.050f, "gj_lightning02", "gj_lightning02_color"}},
	{1936, {13, 0.070f, "fire_b_01", "fire_b_01_2"}},
	{1937, {8, 0.070f, "fire_b_02", "fire_b_02_2"}},
	{1938, {8, 0.070f, "fire_b_03", "fire_b_03_2"}},
	{1939, {8, 0.070f, "fire_b_04", "fire_b_04_2"}},
	{2020, {6, 0.050f, "gj22_anim_01", "gj22_anim_01_color"}},
	{2021, {6, 0.050f, "gj22_anim_02", "gj22_anim_02_color"}},
	{2022, {6, 0.050f, "gj22_anim_03", "gj22_anim_03_color"}},
	{2023, {3, 0.060f, "gj22_anim_04", "gj22_anim_04_color"}},
	{2024, {5, 0.050f, "gj22_anim_05", "gj22_anim_05_color"}},
	{2025, {12, 0.050f, "gj22_anim_06", "gj22_anim_06_color"}},
	{2026, {6, 0.050f, "gj22_anim_07", "gj22_anim_07_color"}},
	{2027, {9, 0.050f, "gj22_anim_08", "gj22_anim_08_color"}},
	{2028, {5, 0.050f, "gj22_anim_09", "gj22_anim_09_color"}},
	{2029, {11, 0.050f, "gj22_anim_10", "gj22_anim_10_color"}},
	{2030, {7, 0.050f, "gj22_anim_11", "gj22_anim_11_color"}},
	{2031, {6, 0.050f, "gj22_anim_12", "gj22_anim_12_color"}},
	{2032, {8, 0.050f, "gj22_anim_13", "gj22_anim_13_color"}},
	{2033, {8, 0.050f, "gj22_anim_14", "gj22_anim_14_color"}},
	{2034, {5, 0.080f, "gj22_anim_15", "gj22_anim_15_color"}},
	{2035, {6, 0.050f, "gj22_anim_16", "gj22_anim_16_color"}},
	{2036, {5, 0.050f, "gj22_anim_17", "gj22_anim_17_color"}},
	{2037, {9, 0.050f, "gj22_anim_18", "gj22_anim_18_color"}},
	{2038, {4, 0.050f, "gj22_anim_19", "gj22_anim_19_color"}},
	{2039, {8, 0.050f, "gj22_anim_20", "gj22_anim_20_color"}},
	{2040, {6, 0.050f, "gj22_anim_21", "gj22_anim_21_color"}},
	{2041, {12, 0.050f, "gj22_anim_22", ""}},
	{2042, {7, 0.050f, "gj22_anim_23", ""}},
	{2043, {9, 0.050f, "gj22_anim_24", "gj22_anim_24_color"}},
	{2044, {5, 0.050f, "gj22_anim_25", "gj22_anim_25_color"}},
	{2045, {12, 0.050f, "gj22_anim_26", "gj22_anim_26_color"}},
	{2046, {9, 0.050f, "gj22_anim_27", "gj22_anim_27_color"}},
	{2047, {11, 0.040f, "gj22_anim_28", "gj22_anim_28_color"}},
	{2048, {3, 0.050f, "gj22_anim_29", "gj22_anim_29_color"}},
	{2049, {3, 0.050f, "gj22_anim_30", "gj22_anim_30_color"}},
	{2050, {4, 0.050f, "gj22_anim_31", "gj22_anim_31_color"}},
	{2051, {9, 0.050f, "gj22_anim_32", "gj22_anim_32_color"}},
	{2052, {7, 0.050f, "gj22_anim_33", "gj22_anim_33_color"}},
	{2053, {7, 0.050f, "gj22_anim_34", "gj22_anim_34_color"}},
	{2054, {8, 0.050f, "gj22_anim_35", "gj22_anim_35_color"}},
	{2055, {9, 0.050f, "gj22_anim_36", "gj22_anim_36_color"}},
	{2058, {8, 0.130f, "lava_top", "lava_top_color"}},
	{2059, {8, 0.120f, "lava_top_bubble", "lava_top_bubble_color"}},
	{2060, {6, 0.120f, "lava_top_bubble02", "lava_top_bubble02_color"}},
	{2223, {4, 0.100f, "pixelart_123", "pixelart_123_color"}},
	{2246, {8, 0.100f, "pixelart_146", "pixelart_146_color"}},
	{2605, {8, 0.100f, "pixelart_505", "pixelart_505_color"}},
	{2629, {8, 0.100f, "pixelart_529", "pixelart_529_color"}},
	{2630, {4, 0.100f, "pixelart_530", "pixelart_530_color"}},
	{2694, {5, 0.160f, "pixelart_594", "pixelart_594_color"}},
	{2864, {8, 0.060f, "gj22_anim_37", "gj22_anim_37_color"}},
	{2865, {8, 0.060f, "gj22_anim_38", "gj22_anim_38_color"}},
	{2867, {12, 0.060f, "gj22_anim_39", "gj22_anim_39_color"}},
	{2868, {3, 0.060f, "gj22_anim_39b", ""}},
	{2869, {13, 0.050f, "gj22_anim_40", "gj22_anim_40_color"}},
	{2870, {12, 0.050f, "gj22_anim_40b", "gj22_anim_40b_color"}},
	{2871, {8, 0.050f, "gj22_anim_41", "gj22_anim_41_color"}},
	{2872, {12, 0.050f, "gj22_anim_42", "gj22_anim_42_color"}},
	{2873, {5, 0.050f, "gj22_anim_43", "gj22_anim_43_color"}},
	{2874, {4, 0.050f, "gj22_anim_44", "gj22_anim_44_color"}},
	{2875, {7, 0.050f, "gj22_anim_45", "gj22_anim_45_color"}},
	{2876, {8, 0.050f, "gj22_anim_46", "gj22_anim_46_color"}},
	{2877, {10, 0.060f, "gj22_anim_47", "gj22_anim_47_color"}},
	{2878, {12, 0.060f, "gj22_anim_48", "gj22_anim_48_color"}},
	{2879, {4, 0.060f, "gj22_anim_49", "gj22_anim_49_color"}},
	{2880, {12, 0.050f, "gj22_anim_50", "gj22_anim_50_color"}},
	{2881, {9, 0.050f, "gj22_anim_51", "gj22_anim_51_color"}},
	{2882, {7, 0.050f, "gj22_anim_52", "gj22_anim_52_color"}},
	{2883, {7, 0.050f, "gj22_anim_53", "gj22_anim_53_color"}},
	{2884, {6, 0.050f, "gj22_anim_54", "gj22_anim_54_color"}},
	{2885, {8, 0.050f, "gj22_anim_55", "gj22_anim_55_color"}},
	{2886, {5, 0.050f, "gj22_anim_56", "gj22_anim_56_color"}},
	{2887, {5, 0.060f, "gj22_anim_57", "gj22_anim_57_color"}},
	{2888, {6, 0.060f, "gj22_anim_58", "gj22_anim_58_color"}},
	{2889, {4, 0.060f, "gj22_anim_59", "gj22_anim_59_color"}},
	{2890, {8, 0.050f, "gj22_anim_60", "gj22_anim_60_color"}},
	{2891, {4, 0.050f, "gj22_anim_61", "gj22_anim_61_color"}},
	{2892, {2, 0.050f, "gj22_anim_62", "gj22_anim_62_color"}},
	{2893, {4, 0.050f, "gj22_anim_63", "gj22_anim_63_color"}},
	{2894, {8, 0.050f, "gj22_anim_64", "gj22_anim_64_color"}},
	{3000, {10, 0.050f, "d_animWave_01b", "d_animWave_01b_color"}},
	{3001, {10, 0.050f, "d_animWave_02b", "d_animWave_02b_color"}},
	{3002, {10, 0.050f, "d_animWave_03b", "d_animWave_03b_color"}},
	{3119, {5, 0.160f, "pixelart_619", "pixelart_619_color"}},
	{3120, {12, 0.160f, "pixelart_620", "pixelart_620_color"}},
	{3121, {10, 0.160f, "pixelart_621", "pixelart_621_color"}},
	{3219, {8, 0.160f, "pixelart_719", "pixelart_719_color"}},
	{3303, {4, 0.120f, "pixelart_803", "pixelart_803_color"}},
	{3304, {5, 0.120f, "pixelart_804", "pixelart_804_color"}},
	{3482, {6, 0.120f, "pixelart_982", "pixelart_982_color"}},
	{3483, {6, 0.120f, "pixelart_983", "pixelart_983_color"}},
	{3484, {6, 0.120f, "pixelart_984", "pixelart_984_color"}},
	{3492, {4, 0.120f, "pixelart_992", "pixelart_992_color"}},
	{3493, {4, 0.120f, "pixelart_993", "pixelart_993_color"}},
	{4211, {4, 0.120f, "pixelart_1411", "pixelart_1411_color"}},
	{4300, {4, 0.080f, "pixelart_1500", "pixelart_1500_color"}}
};

float animRand01() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; }

// GameObject::usesFreezeAnimation: one cycle, then hidden for 0.2-0.7 s, then again.
bool usesFreezeAnimation(int id)
{
	switch (id)
	{
	case 921: case 1519: case 1618: case 1851: case 1852: case 1854: case 1855: case 1856: case 1860:
	case 2033: case 2880: case 2882: case 2883: case 2885: case 2886: case 2887:
		return true;
	default:
		return (id >= 2020 && id <= 2022) || (id >= 2024 && id <= 2031) || (id >= 2035 && id <= 2040) ||
			   (id >= 2043 && id <= 2055) || (id >= 2867 && id <= 2872) || (id >= 2875 && id <= 2878);
	}
}

std::string animFrameName(const char* base, int frame)
{
	return fmt::format("{}_{:03d}.png", base, frame);
}

// does `name` read "<base>_NNN.png"?
bool isAnimFrameOf(std::string_view name, const char* base)
{
	if (!base || !*base) return false;
	const size_t n = std::strlen(base);
	return name.size() == n + 8 && name.compare(0, n, base) == 0 && name[n] == '_' &&
		   std::isdigit((unsigned char)name[n + 1]) && std::isdigit((unsigned char)name[n + 2]) &&
		   std::isdigit((unsigned char)name[n + 3]) && name.compare(n + 4, 4, ".png") == 0;
}
}

// EnhancedGameObject::customSetup (:181863): which ids animate, and their speed (+1184) / start offset (+1164) defaults
void GameObject::triggerAnimation()
{
	BaseGameLayer::wakeObject(this);
	// EnhancedGameObject::triggerAnimation (:620430) sets +1237 for every object: a particle object fires on it
	if (_particle && getID() == 2065) { _animTriggered = true; _animHidden = false; return; }
	if (_animFrames <= 1) return;
	_animTriggered = true;
	_animHidden = false;
	_animLastFrame = -1;
	_animTimeOffset = 0.f;
}

void GameObject::setupAnimationDefaults()
{
	const int id = getID();
	if (id == 1591 || id == 1593)
	{
		// lava tops (customSetup LABEL_127 :182699); updateLavaAnimation plays their tracks 2058-2060
		_lavaTrack = 1;
		_animTimeOffset = animRand01() * 0.5f;
		_animRandomStart = true;
		_animSpeed = animRand01() * 0.4f + 0.8f;
		_animFrames = 8;   // (finishAnimationSetup collects the lava_top / lava_top_color sprites)
		_animDelay = 0.13f;
		_animBase = "lava_top";
		_animColorBase = "lava_top_color";
		return;
	}
	auto it = kGameAnims.find(id);
	if (it == kGameAnims.end()) return;
	_animFrames = (short)it->second.frames;
	_animDelay = it->second.delay;
	_animBase = it->second.base;
	_animKey = id;
	_animColorBase = it->second.colorBase;

	auto jitterGroup = [&]() {   // LABEL_137 / LABEL_145 / 1583 / 1849-1860: speed, random start, 70/30 offset
		_animSpeed = animRand01() * 0.4f + 0.8f;
		_animRandomStart = true;
		if (animRand01() > 0.7f) _animNoRandom = true;
		else _animTimeOffset = animRand01() * 0.5f;
	};
	if (id == 920 || id == 921 || id == 923 || id == 924 || id == 1518 || id == 1519 || (id >= 1936 && id <= 1939) ||
		id == 1583 || (id >= 1849 && id <= 1858) || id == 1860 || id == 2864 || id == 2865 ||
		(id >= 2867 && id <= 2894) || (id >= 2020 && id <= 2055))
		jitterGroup();
	else if (id >= 1697 && id <= 1699)
	{
		_animTimeOffset = animRand01() * 0.5f;
		_animRandomStart = true;
		_animSpeed = animRand01() * 0.5f + 0.8f;
	}
	else if (id == 1618)
	{
		_animTimeOffset = animRand01() * 0.5f;
		_animRandomStart = true;
		_animSpeed = animRand01() * 0.4f + 0.8f;
	}
	else if (id == 2223 || id == 2246 || id == 2629 || id == 2630 || (id >= 3119 && id <= 3121) || id == 3219 ||
			 id == 3303 || id == 3304 || (id >= 3482 && id <= 3484) || id == 3492 || id == 3493 || id == 4211 || id == 4300)
		_animSpeed = animRand01() * 0.4f + 0.8f;   // LABEL_118 (2605/2694 keep 1)
}

// setupAnimationVariables (:624745) + saveActiveColors' random start (:173339): collects the "<base>_NNN.png" sprites
// (main and colour), plus 1855's "gj_drops05_2" child.
void GameObject::finishAnimationSetup()
{
	if (isScaleFadeRing(getID()))
	{
		// setupAnimationVariables / saveActiveColors' random start (the same rand() draw as any animation)
		if (_animRandomStart && _animTimeOffset <= 0.f && !_animNoRandom)
			_animTimeOffset = animRand01();
		return;
	}
	if (_animFrames <= 1) return;
	float speed = _animSpeed;
	if (_animUseSpeed && _animUserSpeed != 0.f) speed = std::fabs(_animUserSpeed);
	_animFrameTime = speed != 0.f ? _animDelay / speed : _animDelay;
	_animFreeze = usesFreezeAnimation(getID()) && !_animNoDelayedLoop;
	_animNoHideFreeze = getID() == 1855;
	if (_animRandomStart && _animTimeOffset <= 0.f && !_animNoRandom)
		_animTimeOffset = animRand01();   // vcvts_n_f32_s32(rand(), 31)

	if (_cold) _cold->_animSprites.clear();
	auto classify = [&](ax::Sprite* s, std::string_view name) {
		// a never-drawn container (GD m_bDontDraw: the animated colour sprite whose scale-2 child plays the colour frames)
		if (s && s->getName() == "od_dontdraw") return;
		if (isAnimFrameOf(name, _animBase)) cold()._animSprites.push_back({s, 0});
		else if (isAnimFrameOf(name, _animColorBase)) cold()._animSprites.push_back({s, 1});
		else if (getID() == 1855 && isAnimFrameOf(name, "gj_drops05_2")) cold()._animSprites.push_back({s, 2});
		else if (getID() == 1614 && name == "smallCoin_01_highlight_001.png") cold()._animSprites.push_back({s, 3});
	};
	if (getID() != 1614) classify(this, _rootFrameName);   // the coin's root keeps its frame
	for (size_t i = 0; i < _childSprites.size() && i < _childFrameNames.size(); i++)
		classify(_childSprites[i], _childFrameNames[i]);
	if (coldc()._animSprites.empty()) _animFrames = 0;
}

// EnhancedGameObject::updateSyncedAnimation (:620492) on the layer's animation clock (GJBaseGameLayer +792); a freeze
// object has an extra hidden slot N+1. One-shot particle systems: ParticleGameObject::updateSyncedAnimation (:301779).
void GameObject::updateParticleSync(double t)
{
	auto* ps = _particle;
	if (!ps || ps->getDuration() < 0.f) return;
	if (_animOnTrigger)
	{
		if (_animTriggered)
		{
			ps->resetSystem();
			_animTriggered = false;
		}
		return;
	}
	if (_pNext < 0.f)
	{
		const float r = GameToolbox::randomInt(0, 0x7fff) / 32767.f;
		const float d = std::max(0.f, _pDelay + (r + r - 1.f) * _pDelayVar);
		_pNext = _pFirst ? static_cast<float>(t) + d : static_cast<float>(t) + (ps->getLife() + ps->getLifeVar() + ps->getDuration()) + d;
		_pFirst = false;
	}
	if (_pNext < t)
	{
		ps->resetSystem();
		_pNext = -1.f;
	}
}

// EnhancedGameObject::updateSyncedAnimation (2.2081 0x1a7db0) for the scale-fade rings 1839-1842
void GameObject::updateScaleFadeRing(double t)
{
	float speed = _animSpeed > 0.f ? _animSpeed : 1.f;
	if (_animUserSpeed != 0.f) speed = std::fabs(_animUserSpeed);
	const float step = 0.02f / speed;
	const int n = (int)(40.f / speed);
	if (n <= 0) return;
	int frame = (int)std::floor((float)(t + _animTimeOffset) / step) % n + 1;
	if (_animUseSpeed && _animUserSpeed < 0.f) frame = n - frame + 1;
	float scale = 1.f;
	int op = 0;
	if (_animOnTrigger && !_animTriggered) frame = n;
	if (frame == _animLastFrame) return;
	_animLastFrame = frame;
	if (frame != n)
	{
		const float p = ((float)frame * step) / ((float)n * step * 0.5f);
		scale = p < 1.f ? p * 0.7f * p + 0.1f : 0.1f - ((p - 1.f - 2.f) * (p - 1.f) - 1.f) * 0.7f;
		const int n3 = n / 3;
		op = frame < n3 ? 255 : 255 + (255 / (n - n3)) * (n3 - frame);
	}
	if (_spriteOpacity.size() < _childSprites.size() + 1) _spriteOpacity.resize(_childSprites.size() + 1, 1.f);
	for (size_t i = 0; i < _childSprites.size(); i++) _spriteOpacity[i + 1] = std::clamp(op, 0, 255) / 255.f;
	// the flattened quarters scale about their anchor (a flipped quarter: the anchor mirrored across its box)
	if (coldc()._ringBaseLocal.size() != _flatChildLocal.size()) cold()._ringBaseLocal = _flatChildLocal;
	for (size_t i = 0; i < _flatChildLocal.size() && i < _flatChildren.size(); i++)
	{
		ax::Vec2 ap = _flatChildren[i]->getAnchorPointInPoints();
		const ax::Vec2 sz = _flatChildren[i]->getContentSize();
		if (_flatChildren[i]->getScaleX() < 0.f) ap.x = sz.width - ap.x;
		if (_flatChildren[i]->getScaleY() < 0.f) ap.y = sz.height - ap.y;
		ax::Mat4 m = coldc()._ringBaseLocal[i];
		m.translate(ap.x, ap.y, 0.f);
		m.scale(scale, scale, 1.f);
		m.translate(-ap.x, -ap.y, 0.f);
		_flatChildLocal[i] = m;
	}
	// flushXform skips the parts while the object's own matrix is unchanged
	if (_streamInit) syncFlatChildren();
	markOrFlushXform();
}

// EffectGameObject::updateInteractiveHover (2.2081 0x4a8630): the art and its colour sprite moved by y in the object frame
void GameObject::updateInteractiveHover(float y)
{
	if (_destroyed || coldc()._hoverOff || getID() == 1614 || _flatChildLocal.empty()) return;
	if (coldc()._hoverBaseLocal.size() != _flatChildLocal.size())
	{
		cold()._hoverBaseLocal = _flatChildLocal;
		cold()._hoverY = 0.f;
	}
	if (y == coldc()._hoverY) return;
	cold()._hoverY = y;
	ax::Mat4 t;
	ax::Mat4::createTranslation(0.f, y, 0.f, &t);
	for (size_t i = 0; i < _flatChildLocal.size(); i++) _flatChildLocal[i] = t * coldc()._hoverBaseLocal[i];
	// flushXform skips the parts while the object's own matrix is unchanged
	if (_streamInit) syncFlatChildren();
	markOrFlushXform();
}

// CheckpointGameObject: which piece a flattened part is (its frame name; the _color twins count as their piece)
static int8_t checkpointPartOf(const std::string& frame)
{
	static const char* kNames[4] = {"checkpoint_d_01", "checkpoint_d_02", "checkpoint_d_03", "checkpoint_01"};
	for (int8_t k = 0; k < 4; k++)
		if (frame.rfind(kNames[k], 0) == 0) return k;
	return -1;
}

// CheckpointGameObject::resetCheckpoint (2.2081 0x4bb040) / triggerActivated (0x4b9e30): "off" pieces (tags 1125-1127)
// vs the "on" piece (1128); activated pieces stay white (setObjectColor leaves untagged children alone after +0x284)
void GameObject::setCheckpointActivated(bool on)
{
	cold()._ckActivated = on;
	if (!on) cold()._ckPopStart = -1.0;
	if (coldc()._ckPart.size() != _flatChildren.size())
	{
		cold()._ckPart.assign(_flatChildren.size(), -1);
		for (size_t i = 0; i < _flatChildren.size(); i++)
		{
			const auto it = std::find(_childSprites.begin(), _childSprites.end(), _flatChildren[i]);
			if (it != _childSprites.end()) cold()._ckPart[i] = checkpointPartOf(_childFrameNames[it - _childSprites.begin()]);
		}
	}
	if (_spriteOpacity.size() < _childSprites.size() + 1) _spriteOpacity.resize(_childSprites.size() + 1, 1.f);
	for (size_t i = 0; i < _childSprites.size(); i++)
	{
		const int8_t k = checkpointPartOf(_childFrameNames[i]);
		if (k < 0 || (_childSprites[i]->getName() == "od_dontdraw" && _childFrameNames[i] == "checkpoint_d_01_001.png")) continue;
		_spriteOpacity[i + 1] = (k == 3) == on ? 1.f : 0.f;
	}
	markOrFlushXform();
}

// getHoverValue (Android 2.2091 0x87f054): a triangle wave of the period, eased in-out (GameToolbox::getEasedValue type 1)
static float checkpointHover(float t, float period, float amp, float rate)
{
	float x = t - period * std::floor(t / period);
	const float half = period * 0.5f;
	if (x > half) x = period - x;
	return PlayLayer::gdEasedValue(x / half, 1, rate) * amp;
}

// CheckpointGameObject::updateSyncedAnimation (2.2081 0x4ba870): the pieces' hover bob, every visible frame
void GameObject::updateCheckpointAnimation(double t)
{
	if (_flatChildLocal.empty()) return;
	if (coldc()._ckPart.size() != _flatChildren.size()) setCheckpointActivated(coldc()._ckActivated);
	if (coldc()._ckBaseLocal.size() != _flatChildLocal.size()) cold()._ckBaseLocal = _flatChildLocal;
	const float ft = (float)t;
	ax::Vec2 off[4] = {};
	if (!coldc()._ckActivated)
	{
		off[0] = {-1.f, checkpointHover(ft, 4.5f, 4.5f, 1.8f)};
		off[1] = {0.5f, checkpointHover(ft, 3.3f, 3.3f, 1.8f)};
		off[2] = {0.5f, checkpointHover(ft, 3.f, 3.f, 1.8f) - 1.f};
	}
	else
		off[3] = {0.f, checkpointHover(ft, 3.f, 5.f, 2.f)};
	// the activation pop (triggerActivated): setScaleX(1.4) / setScaleY(1.1), then ScaleTo(0.5, 1) in EaseElasticOut(0.3)
	float popX = 1.f, popY = 1.f;
	if (coldc()._ckActivated && coldc()._ckPopStart >= 0.0)
	{
		const float p = std::clamp((float)(t - coldc()._ckPopStart) / 0.5f, 0.f, 1.f);
		float e = p;
		if (p != 0.f && p != 1.f)
		{
			const float period = 0.3f;
			e = std::pow(2.f, -10.f * p) * std::sin((p - period / 4.f) * 3.14159265f * 2.f / period) + 1.f;
		}
		popX = 1.4f + (1.f - 1.4f) * e;
		popY = 1.1f + (1.f - 1.1f) * e;
		if (p >= 1.f) cold()._ckPopStart = -1.0;
	}
	for (size_t i = 0; i < _flatChildLocal.size(); i++)
	{
		const int8_t k = coldc()._ckPart[i];
		if (k < 0) continue;
		ax::Mat4 m;
		ax::Mat4::createTranslation(off[k].x, off[k].y, 0.f, &m);
		m = m * coldc()._ckBaseLocal[i];
		if (k == 3 && (popX != 1.f || popY != 1.f))
		{
			const ax::Vec2 ap = _flatChildren[i]->getAnchorPointInPoints();
			m.translate(ap.x, ap.y, 0.f);
			m.scale(popX, popY, 1.f);
			m.translate(-ap.x, -ap.y, 0.f);
		}
		_flatChildLocal[i] = m;
	}
	if (_streamInit) syncFlatChildren();
	markOrFlushXform();
}

// EnhancedGameObject::updateSyncedAnimation's lava branch (IDA :621283): one track per cycle (2058-2060); at the wrap
// 1591 picks the next track at random while 1593 keeps looping track 1.
void GameObject::updateLavaAnimation(double t)
{
	static const struct { float delay; int frames; const char* base; const char* color; } kTracks[3] = {
		{0.13f, 8, "lava_top", "lava_top_color"},
		{0.12f, 8, "lava_top_bubble", "lava_top_bubble_color"},
		{0.12f, 6, "lava_top_bubble02", "lava_top_bubble02_color"}};
	float v9 = static_cast<float>(t) + _animTimeOffset;
	if (getID() == 1593) _lavaTrack = 1;
	if (_lavaTrack <= 0)
	{
		int track = 1;
		if (getID() != 1593)
		{
			if (animRand01() > 0.7f) track = 2;
			else if (animRand01() > 0.7f) track = 3;
		}
		_lavaTrack = track;
		v9 = 0.f;
		_animTimeOffset = -static_cast<float>(t);
		_animLastFrame = -1;
	}
	const auto& k = kTracks[std::clamp(_lavaTrack, 1, 3) - 1];
	const int frame = static_cast<int>(std::floor(v9 / k.delay)) % k.frames + 1;
	if (frame == _animLastFrame) return;
	if (_animLastFrame >= k.frames && getID() != 1593)
	{
		_lavaTrack = 0;   // the cycle ended: the next frame starts a new track
		return;
	}
	_animLastFrame = frame;
	auto cache = ax::SpriteFrameCache::getInstance();
	ax::Vec2 oldAnchor[4];   // (a lava top has 2 animated sprites)
	const size_t nAnim = std::min<size_t>(coldc()._animSprites.size(), 4);
	for (size_t j = 0; j < nAnim; j++) oldAnchor[j] = coldc()._animSprites[j].spr->getAnchorPointInPoints();
	for (auto& a : coldc()._animSprites)
		if (auto f = cache->getSpriteFrameByName(animFrameName(a.kind == 0 ? k.base : k.color, frame)))
			setAnimSpriteFrame(a.spr, f);
	// 2.2091 0x2a5cef: re-centre the colour sprite after the swap (the tracks' frames differ in height)
	const ax::Vec2 centre = getContentSize() * 0.5f;
	for (size_t j = 0; j < nAnim; j++)
	{
		ax::Sprite* s = coldc()._animSprites[j].spr;
		if (coldc()._animSprites[j].kind != 1 || s == this) continue;
		const ax::Vec2 oldPos = s->getPosition();
		s->setPosition(centre);
		for (size_t i = 0; i < _flatChildren.size(); i++)
			if (_flatChildren[i] == s)
			{
				const ax::Vec2 dp = centre - oldPos, da = oldAnchor[j] - s->getAnchorPointInPoints();
				ax::Mat4 pre, post;
				ax::Mat4::createTranslation(dp.x, dp.y, 0.f, &pre);
				ax::Mat4::createTranslation(da.x, da.y, 0.f, &post);
				_flatChildLocal[i] = pre * _flatChildLocal[i] * post;
			}
	}
	if (_streamInit) syncFlatChildren();
	markOrFlushXform();
}

// an animated sprite's frame swap; a dont-draw root (GD m_bDontDraw) is zeroed again at the new frame's size
void GameObject::setAnimSpriteFrame(ax::Sprite* s, ax::SpriteFrame* f)
{
	s->setSpriteFrame(f);
	if (s == this && _suppressBaseDraw)
	{
		ax::Rect zr = getTextureRect();
		_rootTexSize = zr.size;
		zr.size = ax::Size(0.f, 0.f);
		Sprite::setTextureRect(zr, isTextureRectRotated(), getContentSize());
	}
}

void GameObject::updateSyncedAnimation(double t)
{
	if (_lavaTrack >= 0)
	{
		// the function's head (:620688-620696) runs before the lava branch: animate-on-trigger waits for its trigger
		if (_animOnTrigger)
		{
			if (!_animTriggered) { _animHidden = true; return; }
			if (_animTimeOffset == 0.f) _animTimeOffset = -static_cast<float>(t);
		}
		if (!coldc()._animSprites.empty()) updateLavaAnimation(t);
		return;
	}
	if (_animFrames <= 1 || _animFrameTime <= 0.f) return;
	if (_animOnTrigger)
	{
		// waitForAnimationTrigger (:620462): invisible until an Animate trigger fires
		if (!_animTriggered) { _animHidden = true; return; }
		if (_animTimeOffset == 0.f) _animTimeOffset = -(float)t;
	}
	const bool reverse = _animUseSpeed && _animUserSpeed < 0.f;
	int n = _animFrames;
	float v9 = (float)t + _animTimeOffset;
	bool hold = false;
	if (_animFreeze)
	{
		v9 += _animFreezeAcc;
		if (_animFreezeDelay > 0.f)
		{
			if (v9 - (_animFreezeDelay + _animFreezeStart) < 0.f) hold = true;
			else
			{
				v9 -= _animFreezeDelay;
				_animFreezeAcc -= _animFreezeDelay;
				_animFreezeDelay = 0.f;
			}
		}
		++n;
	}
	float kf = std::floor(v9 / _animFrameTime);
	int k = kf <= 0.f ? 0 : (int)kf;
	if (_animStartFrame > 0)
	{
		if (_animOffsetStart) k += _animStartFrame;
		else k = _animStartFrame - 1;
	}
	int frame = k % n + 1;
	if (reverse) frame = n - k % n;
	if (frame == _animLastFrame || hold) return;
	bool past = false;
	int disp = frame;
	if (_animFreeze)
	{
		past = frame == _animFrames + 1;
		if (past) disp = _animFrames;
	}
	auto cache = ax::SpriteFrameCache::getInstance();
	if (getID() == 1614)
	{
		updateSmallCoinFrame(disp);
		_animLastFrame = frame;
		return;
	}
	for (auto& a : coldc()._animSprites)
	{
		std::string name;
		if (a.kind == 2)
			name = animFrameName("gj_drops05_2", (disp >= 8 && disp <= 16) ? disp : 1);
		else if (getID() == 1583 && disp == 4)
			name = a.kind == 0 ? "fireball_02_002.png" : "fireball_02_color_002.png";   // addCustomAnimationFrame
		else
			name = animFrameName(a.kind == 0 ? animBase() : _animColorBase, disp);
		if (auto f = cache->getSpriteFrameByName(name)) setAnimSpriteFrame(a.spr, f);
	}
	_animLastFrame = frame;
	if (_animOnTrigger && _animTriggered && frame == n)
	{
		// one cycle played: waitForAnimationTrigger again (hidden, offset/freeze cleared)
		_animTriggered = false;
		_animTimeOffset = 0.f;
		_animFreezeDelay = _animFreezeStart = _animFreezeAcc = 0.f;
		_animHidden = true;
		return;
	}
	if (_animFreeze)
	{
		if (past)
		{
			_animFreezeDelay = animRand01() * 0.5f + 0.2f;
			_animFreezeStart = v9;
			if (!_animNoHideFreeze) _animHidden = true;
		}
		else if (!_animNoHideFreeze)
			_animHidden = false;
	}
}

// EnhancedGameObject::updateSyncedAnimation's 1614 branch (0x2a50b0): frame N shows smallCoin_0N (coin, colour,
// highlight); the colour goes to the coin sprite's centre and the highlight to the object's, so all stay centred
void GameObject::updateSmallCoinFrame(int frame)
{
	static constexpr const char* kKinds[] = {"", "color_", "", "highlight_"};
	auto cache = ax::SpriteFrameCache::getInstance();
	for (auto& a : coldc()._animSprites)
	{
		auto f = cache->getSpriteFrameByName(fmt::format("smallCoin_{:02d}_{}001.png", frame, kKinds[a.kind & 3]));
		if (!f) continue;
		const ax::Vec2 oldAnchor = a.spr->getAnchorPointInPoints();
		setAnimSpriteFrame(a.spr, f);
		const ax::Vec2 da = oldAnchor - a.spr->getAnchorPointInPoints();
		for (size_t i = 0; i < _flatChildren.size(); i++)
			if (_flatChildren[i] == a.spr)
			{
				ax::Mat4 post;
				ax::Mat4::createTranslation(da.x, da.y, 0.f, &post);
				_flatChildLocal[i] = _flatChildLocal[i] * post;
			}
	}
	// the colour sprite still nested in the coin sprite goes to that sprite's new centre
	for (auto& a : coldc()._animSprites)
		if ((a.kind & 3) == 1 && a.spr->getParent() && std::find(_flatChildren.begin(), _flatChildren.end(), a.spr) == _flatChildren.end())
		{
			const ax::Size ps = a.spr->getParent()->getContentSize();
			a.spr->setPosition(ps.width * 0.5f, ps.height * 0.5f);
		}
	if (_streamInit) syncFlatChildren();
	markOrFlushXform();
}

// customSetup's reads of an id's object.json entry, cached once per id
namespace {
struct ObjIdSetup
{
	const nlohmann::json* json = nullptr;
	bool hasZOrder = false, hasZLayer = false, hasMain = false, hasSec = false, hasType = false;
	int zOrder = 0, zLayer = 0, mainCh = 0, secCh = 0, type = 0;
	int channelKind = 404;   // (-1: an unknown name, nothing pushed)
	float opacity = 1.f;
	const nlohmann::json* children = nullptr;
	bool hasRootFrame = false;
	std::string rootFrame;
	bool isObject = false, dontDrawRoot = false, noBaseSprite = false, colorTop = false, glowChildren = false;
};
const ObjIdSetup& objIdSetup(int id)
{
	static std::unordered_map<int, ObjIdSetup> s_all;
	static std::vector<const ObjIdSetup*> s_low(8192, nullptr);
	if (id >= 0 && id < (int)s_low.size() && s_low[id]) return *s_low[id];
	static const nlohmann::json kNoEntry;
	ObjIdSetup& s = s_all[id];
	const auto& all = GameObject::objectJson();
	const auto found = all.find(std::to_string(id));
	const nlohmann::json& j = found != all.end() ? *found : kNoEntry;
	s.json = &j;
	s.isObject = j.is_object();
	if ((s.hasZOrder = j.contains("default_z_order"))) s.zOrder = (int)j["default_z_order"];
	if ((s.hasZLayer = j.contains("default_z_layer"))) s.zLayer = (int)j["default_z_layer"];
	if ((s.hasMain = j.contains("default_primary_channel"))) s.mainCh = (int)j["default_primary_channel"];
	if ((s.hasSec = j.contains("default_secondary_channel"))) s.secCh = (int)j["default_secondary_channel"];
	s.channelKind = jsonColorKind(j);
	if (j.contains("opacity")) s.opacity = static_cast<float>(j["opacity"]);
	if ((s.hasType = j.contains("object_type"))) s.type = (int)j["object_type"];
	if (j.contains("children")) s.children = &j["children"];
	if (j.contains("texture_name"))
	{
		s.hasRootFrame = true;
		s.rootFrame = j["texture_name"].get<std::string>();
	}
	else if (const char* f = GameObject::gdFrameForKey(id))
	{
		s.hasRootFrame = true;
		s.rootFrame = f;
	}
	if (s.isObject)
	{
		s.dontDrawRoot = j.value("dont_draw_root", false);
		s.noBaseSprite = j.value("no_base_sprite", false);
		s.colorTop = j.value("color_top", 0) != 0;
		if (s.children && s.children->is_array())
			for (auto& c : *s.children) s.glowChildren = s.glowChildren || (c.is_object() && c.value("glow", false));
	}
	if (id >= 0 && id < (int)s_low.size()) s_low[id] = &s;
	return s;
}
}   // namespace

void GameObject::customSetup()
{
	const ObjIdSetup& ids = objIdSetup(getID());
	const nlohmann::json& objJson = *ids.json;

	if (ids.hasZOrder)
		_zOrder = ids.zOrder;  // feeds the packed-key z_order field (set on stream-in)
	if (ids.hasZLayer)
		_zLayer = ids.zLayer;
	if (ids.hasMain)
		_mainColorChannel = ids.mainCh;
	if (ids.hasSec)
		_secColorChannel = ids.secCh;

	if (ids.channelKind >= 0)
		_childSpritesChannel.push_back((short)ids.channelKind);
	_spriteOpacity.push_back(ids.opacity);

	if (ids.hasType)
		setGameObjectType((GameObjectType)ids.type);

	// object.json lacks the orb (ring) types: set them by id
	switch (getID())
	{
	case 36:   setGameObjectType(kGameObjectTypeYellowJumpRing);  break; // ring_01 (yellow)
	case 141:  setGameObjectType(kGameObjectTypePinkJumpRing);    break; // ring_03 (pink)
	case 1333: setGameObjectType(kGameObjectTypeRedJumpRing);     break; // ring_02 (red)
	case 84:   setGameObjectType(kGameObjectTypeGravityRing);     break; // gravring_01 (blue)
	case 1022: setGameObjectType(kGameObjectTypeGreenRing);       break; // gravJumpRing_01 (green)
	case 1330: setGameObjectType(kGameObjectTypeDropRing);        break; // dropRing_01 (black)
	case 1704: setGameObjectType(kGameObjectTypeDashRing);        break; // dashRing_01 (green dash)
	case 1751: setGameObjectType(kGameObjectTypeGravityDashRing); break; // dashRing_02 (gravity dash)
	case 1594: setGameObjectType(kGameObjectTypeCustomRing);      break; // ring_custom_01
	default: break;
	}

	// GameObject::customSetup (2.2081 0x1923a1): the ground pits pick a random frame. GD's lroundf macro evaluates rand()
	// twice (sign test + value): keep both calls.
	{
		auto pick = [](float k) {
			const float sign = static_cast<float>(GameToolbox::crand()) / 32767.f * k;
			const float v = static_cast<float>(GameToolbox::crand()) / 32767.f * k;
			return static_cast<int>(sign >= 0.f ? std::floor(v + 0.5f) : std::ceil(v - 0.5f));
		};
		std::string frame;
		if (getID() == 9 || getID() == 1715)
			frame = fmt::format("pit_{:02}_001.png", pick(2.f) + 1);
		else if (getID() == 135)
		{
			static int lastPitB = 1;   // dword_A8F010
			int n = pick(3.f) + 1;
			if (n == lastPitB) n++;
			if (n >= 5) n = 1;
			lastPitB = n;
			frame = fmt::format("pit_b_{:02}_001.png", n);
		}
		if (!frame.empty())
			if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(frame))
				setSpriteFrame(f);
	}

	// orbs are absent from object.json: default z layer 3 / z order 12 (a level key 24/25 still wins)
	switch (getGameObjectType())
	{
	case kGameObjectTypeYellowJumpRing:
	case kGameObjectTypePinkJumpRing:
	case kGameObjectTypeGravityRing:
	case kGameObjectTypeGreenRing:
	case kGameObjectTypeDropRing:
	case kGameObjectTypeRedJumpRing:
	case kGameObjectTypeCustomRing:
	case kGameObjectTypeDashRing:
	case kGameObjectTypeGravityDashRing:
		_zLayer = 3;
		_zOrder = 12;
		break;
	default:
		break;
	}

	// a slope is exactly object_type 25 (decorations 762/763 are not)
	if (getGameObjectType() == kGameObjectTypeSlope)
		_isSlope = true;

	{
		float radius = 0.f;
		_hasGdHitbox = gdHitbox(getID(), _gdHitbox, radius);
		if (radius > 0.f) _radius = radius;
	}

	if (ids.children)
		addCustomSprites(*ids.children, this);
	if (ids.hasRootFrame)
		_rootFrameName = ids.rootFrame;
	setupAnimationDefaults();
	if (getID() == 2063) setCheckpointActivated(false);

	// "no_base_sprite": the object is all children; collapse the root's quad to zero area but keep _contentSize (the children
	// turn about anchorPoint * _contentSize). gdDontDraw = CCSprite::m_bDontDraw (IDA +471): never drawn, keeps the glow.
	const bool gdDontDraw = getID() == 914 || getID() == 1615 || ids.dontDrawRoot;
	if (ids.isObject) _colorTop = ids.colorTop;
	if (gdDontDraw || ids.noBaseSprite)
	{
		_suppressBaseDraw = true;
		ax::Rect zr = getTextureRect();
		_rootTexSize = zr.size;
		zr.size = ax::Size(0.f, 0.f);
		Sprite::setTextureRect(zr, isTextureRectRotated(), getContentSize());
	}

	// the 2.1 slopes 1743-1750 are not in addGlow's list, yet setupCustomSprites (IDA :609063) gives them addEmptyGlow +
	// addNewSlope01Glow (odd ids) / 02Glow (even)
	const int emptyGlowSlope = getID() >= 1743 && getID() <= 1750 ? (getID() % 2 ? 1 : 2) : 0;
	if (emptyGlowSlope && !_hasGlow && !_editorEnabled)
	{
		// GameObject::addEmptyGlow (2.2091 0x28b880): createGlow("emptyGlow.png"); its dont-draw comes with the slope glow below
		createGlow(SpriteFrameCache::getInstance()->getSpriteFrameByName("emptyGlow.png"));
		_hasGlow = _glowSprite != nullptr;
	}
	if (_hasGlow)
	{
		bool dropGlow = getID() == 914 || getID() == 1615;
		// GameObject::addGlow (:165822): no glow in effective low detail unless the object is an invisible block
		if (GameManager::getInstance()->_lowDetailEffective && !isInvisibleBlockId(getID()) && !emptyGlowSlope)
			dropGlow = true;
		const bool glowPieces = !dropGlow && (getID() == 1338 || getID() == 1339 || emptyGlowSlope || ids.glowChildren);
		if (glowPieces)
		{
			materializeGlow();
			_glowFrame = nullptr;
		}
		auto hideRootGlow = [this]() {   // CCSprite::setDontDraw on the root glow: its children still draw
			const ax::Size cs = _glowSprite->getContentSize();
			ax::Rect zr = _glowSprite->getTextureRect();
			zr.size = ax::Size(0.f, 0.f);
			_glowSprite->setTextureRect(zr, _glowSprite->isTextureRectRotated(), cs);
		};
		// addNewSlope01Glow/02Glow (2.2091 0x29fbc0 / 0x29fe90): a dont-draw glow with a child glow of the "new" outline frame
		if (!dropGlow && (getID() == 1338 || getID() == 1339 || emptyGlowSlope))
		{
			const bool s1 = getID() == 1338 || emptyGlowSlope == 1;
			hideRootGlow();
			if (auto* g = Sprite::createWithSpriteFrameName(s1 ? "blockOutline_14new_glow_001.png"
															   : "blockOutline_15new_glow_001.png"))
			{
				g->setBlendFunc(ax::BlendFunc::ADDITIVE);
				g->setStretchEnabled(false);
				g->setRotation(s1 ? -45.f : -26.5f);
				g->setPosition(_glowSprite->getContentSize() * 0.5f);
				_glowSprite->addChild(g);
				_glowSprite->setCascadeColorEnabled(true);
				_glowSprite->setCascadeOpacityEnabled(true);
			}
		}
		else if (!dropGlow && hasClassicFrame(getID()))
		{
			const std::string_view bn = gdFrameForKey(getID());
			// invis_* outlines - except GD's invisible blocks, whose glow is whitelisted
			dropGlow = !isInvisibleBlockId(getID()) && bn.rfind("invis", 0) == 0;
		}
		// GameObject::addInternalGlowChild (IDA :167031): a multi-piece object's glow is built piece by piece (object.json
		// "glow" / "hide_root_glow")
		if (!dropGlow && !emptyGlowSlope && getID() != 1338 && getID() != 1339 && ids.glowChildren)
		{
			const ax::Size cs = _glowSprite->getContentSize();
			const ax::Size ocs = getContentSize();
			bool added = false;
			if (objJson.contains("children") && objJson["children"].is_array())
				for (auto& c : objJson["children"])
				{
					if (!c.is_object() || !c.value("glow", false))
						continue;
					// GameObject::getGlowFrame (:166288): "<frame>_001.png" -> "<frame>_glow_001.png"
					const std::string tex = c.value("texture_name", std::string());
					const size_t p = tex.rfind("_001.png");
					if (p == std::string::npos)
						continue;
					auto* g = Sprite::createWithSpriteFrameName(tex.substr(0, p) + "_glow_001.png");
					if (!g)
						continue;
					// the piece's offset from the object's centre, applied about the glow frame's centre
					const ax::Vec2 off = c.contains("dx") && c["dx"].is_number()
											 ? ax::Vec2(c.value("dx", 0.f), c.value("dy", 0.f))
											 : ax::Vec2(c.value("x", ocs.width * 0.5f) - ocs.width * 0.5f,
														c.value("y", ocs.height * 0.5f) - ocs.height * 0.5f);
					g->setBlendFunc(ax::BlendFunc::ADDITIVE);
					g->setStretchEnabled(false);
					g->setPosition(ax::Vec2(cs.width * 0.5f + off.x, cs.height * 0.5f + off.y));
					g->setRotation(c.value("rot", 0.f));
					// flips as negative scale, like addCustomSprites' pieces
					g->setScaleX(c.value("scale_x", 1.f) * (c.value("flip_x", false) ? -1.f : 1.f));
					g->setScaleY(c.value("scale_y", 1.f) * (c.value("flip_y", false) ? -1.f : 1.f));
					_glowSprite->addChild(g);
					added = true;
				}
			if (added && objJson.value("hide_root_glow", false))
				hideRootGlow();
			if (added)
			{
				_glowSprite->setCascadeColorEnabled(true);
				_glowSprite->setCascadeOpacityEnabled(true);
			}
		}
		if (dropGlow)
		{
			if (_glowSprite) _glowSprite->release();
			_glowSprite = nullptr;
			_glowFrame = nullptr;
			_hasGlow = false;
		}
	}

	// children are scene-graph children: don't push _parentMatrix here

	// (no sprite on the base channel: updateColors treats the object as detail-only)
	_isOnlyDetail = std::find(_childSpritesChannel.begin(), _childSpritesChannel.end(), int16_t(0)) == _childSpritesChannel.end();

	switch (getID())
	{
	// Portal idle particles (GameObject::customSetup :177390): plist, colours and m_particleOffset (+672), applied through
	// the portal's rotation/flip in setPosition.
	case 10:   // blue gravity
	case 46:   // blue mirror
		createAndAddParticle("portalEffect01.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		break;
	case 11:   // yellow gravity
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		break;
	case 12:   // cube
		createAndAddParticle("portalEffect03.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		break;
	case 13:   // ship
		createAndAddParticle("portalEffect04.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		break;
	case 45:   // orange mirror (:180308)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({1.f, 150 / 255.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 150 / 255.f, 0.f, 1.f});
		break;
	case 47:   // ball (:180090)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({1.f, 100 / 255.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 100 / 255.f, 0.f, 1.f});
		break;
	case 99:   // regular size (:180448)
		createAndAddParticle("portalEffect08.plist", 4);
		cold()._particleOffset = {-3.f, 0.f};
		break;
	case 101:  // mini (:180421)
		createAndAddParticle("portalEffect09.plist", 4);
		cold()._particleOffset = {-3.f, 0.f};
		break;
	case 111:  // UFO (:179859)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({1.f, 200 / 255.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 100 / 255.f, 0.f, 1.f});
		break;
	case 286:  // dual (:179577)
		createAndAddParticle("portalEffect09.plist", 4);
		cold()._particleOffset = {-7.f, 0.f};
		if (_particle) _particle->setStartColor({1.f, 200 / 255.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 100 / 255.f, 0.f, 1.f});
		break;
	case 287:  // solo (:179543)
		createAndAddParticle("portalEffect09.plist", 4);
		cold()._particleOffset = {-7.f, 0.f};
		if (_particle) _particle->setStartColor({0.f, 200 / 255.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 100 / 255.f, 1.f, 1.f});
		break;
	case 660:  // wave (:178832)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({0.f, 200 / 255.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 100 / 255.f, 1.f, 1.f});
		break;
	case 745:  // robot (:178981)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({150 / 255.f, 150 / 255.f, 150 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({50 / 255.f, 50 / 255.f, 75 / 255.f, 1.f});
		break;
	case 1331: // spider (:177390)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({200 / 255.f, 0.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({200 / 255.f, 0.f, 1.f, 1.f});
		break;
	case 1933: // swing (:178307)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({1.f, 1.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 200 / 255.f, 0.f, 1.f});
		break;
	case 2926: // gravity toggle (:178150)
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle) _particle->setStartColor({0.f, 1.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 1.f, 0.f, 1.f});
		break;
	// Teleport portals (IDA :179031): portalEffect02, z 4, GROUPED, offset (-5, 0)
	case 747:
	case 2902:
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle)
		{
			_particle->setStartColor({0.f, 1.f, 1.f, 1.f});
			_particle->setEndColor({0.f, 100 / 255.f, 150 / 255.f, 1.f});
		}
		break;
	case 749:
	case 2064:
		createAndAddParticle("portalEffect02.plist", 4);
		cold()._particleOffset = {-5.f, 0.f};
		if (_particle)
		{
			_particle->setStartColor({1.f, 200 / 255.f, 0.f, 1.f});
			_particle->setEndColor({1.f, 100 / 255.f, 0.f, 1.f});
		}
		break;
	// Speed portals (2.2091 0x2909df): boost_0N_effect.plist (1334 reuses boost_04 in pure red, posVar * 1.1), z -2, GROUPED
	case 200:
	case 201:
	case 202:
	case 203:
	case 1334:
	{
		static const char* kBoost[] = {"boost_01_effect.plist", "boost_02_effect.plist", "boost_03_effect.plist", "boost_04_effect.plist"};
		createAndAddParticle(kBoost[getID() == 1334 ? 3 : getID() - 200], -2);
		cold()._particleOffset = {0.f, 0.f};
		if (_particle && getID() == 1334)
		{
			_particle->setStartColor({1.f, 0.f, 0.f, _particle->getStartColor().a});
			_particle->setEndColor({1.f, 0.f, 0.f, _particle->getEndColor().a});
			_particle->setPosVar(_particle->getPosVar() * 1.1f);
		}
		break;
	}
	// Pad idle particles (bumpEffect.plist, z 0, GROUPED, :164602), colours per customSetup
	case 35: // yellow pad
		createAndAddParticle("bumpEffect.plist", 0);
		break;
	case 67: // blue pad
		createAndAddParticle("bumpEffect.plist", 0);
		if (_particle) _particle->setStartColor({0.f, 1.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 1.f, 1.f, 1.f});
		break;
	case 140: // pink pad
		createAndAddParticle("bumpEffect.plist", 0);
		if (_particle) _particle->setStartColor({1.f, 0.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 0.f, 1.f, 1.f});
		break;
	case 1332: // red pad
		createAndAddParticle("bumpEffect.plist", 0);
		if (_particle) _particle->setStartColor({1.f, 50 / 255.f, 50 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 0.f, 0.f, 1.f});
		break;
	case 142:  // secret coin
	case 1329: // user coin
	{
		// idle coinEffect.plist (z 0) at (0, -19) (:181641)
		createAndAddParticle("coinEffect.plist", 0);
		cold()._particleOffset = {0.f, -19.f};
		if (getID() == 1329 && _particle)
		{
			const float sa = _particle->getStartColor().a, ea = _particle->getEndColor().a;
			_particle->setStartColor({1.f, 1.f, 1.f, sa});
			_particle->setEndColor({0.5f, 0.5f, 0.5f, ea});
		}
		// the idle spin is a synced animation, not a cocos action (resetLevel's removeAllActions would wipe it)
		break;
	}
	case 1583: // fireball (EnhancedGameObject::customSetup :182752-182792): RELATIVE, object-layer z -2
		cold()._particleNoRotate = true;
		// customSetup's tail (:181388) sets +680 for music-pulse objects: claimParticle then uses particle scale 1
		cold()._particleUnitScale = true;
		createAndAddParticle("fireballEffect.plist", -2, 1);
		cold()._particleOffset = {0.f, 0.f};
		break;
	case 1586: // fireball emitter (GameObject::customSetup :177534-177550)
		cold()._particleNoRotate = true;
		cold()._particleUnitScale = true;
		createAndAddParticle("fireballEffect.plist", -2, 1);
		cold()._particleOffset = {0.f, 0.f};
		break;
	case 1700: // bubble emitter (:177683-177695): GROUPED, z 0, turns with the object
		createAndAddParticle("bubbleEffect.plist", 0, 2);
		cold()._particleOffset = {0.f, 0.f};
		break;
	case 3005: // spider pad (:178028-178048)
		createAndAddParticle("bumpEffect.plist", 0);
		if (_particle) _particle->setStartColor({1.f, 0.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({100 / 255.f, 25 / 255.f, 1.f, 1.f});
		break;
	// Orb idle swirls: start and end colour per orb (customObjectSetup, exact N/255 floats from :180246 etc.)
	case 36: // yellow orb — golden, not pure yellow
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({255 / 255.f, 200 / 255.f, 50 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({255 / 255.f, 100 / 255.f, 25 / 255.f, 1.f});
		break;
	case 84: // blue orb
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({0.f, 1.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 125 / 255.f, 1.f, 1.f});
		break;
	case 141: // pink orb
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 100 / 255.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 0.f, 175 / 255.f, 1.f});
		break;
	case 1022: // green orb
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({75 / 255.f, 1.f, 75 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 1.f, 0.f, 1.f});
		break;
	case 1333: // red orb
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 100 / 255.f, 25 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 0.f, 0.f, 1.f});
		break;
	case 1330: // black drop orb — white fading to black
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 1.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 0.f, 0.f, 1.f});
		break;
	case 1594: // custom orb (GD default golden; re-tint from the object colour is a separate TODO)
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 200 / 255.f, 50 / 255.f, 1.f});
		if (_particle) _particle->setEndColor({1.f, 100 / 255.f, 25 / 255.f, 1.f});
		break;
	case 1704: // green dash orb
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({0.f, 1.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 0.f, 0.f, 1.f});
		break;
	case 3004: // spider orb (:177994-178020): magenta -> violet
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 0.f, 1.f, 1.f});
		if (_particle) _particle->setEndColor({100 / 255.f, 25 / 255.f, 1.f, 1.f});
		break;
	case 3027: // teleport orb (IDA :178081-178101; 2.2091 0x28f369-0x28f3ff, vtable 0x460/0x470/0x4d0/0x4e0): the swirl
			   // (radial accel / rotate all 0, (255,150,0) -> (255,0,0); claimParticle re-tints it from the colour sprite)
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle)
		{
			_particle->setRadialAccel(0.f);
			_particle->setRadialAccelVar(0.f);
			_particle->setRotatePerSecond(0.f);
			_particle->setRotatePerSecondVar(0.f);
			_particle->setStartColor({1.f, 150 / 255.f, 0.f, 1.f});
			_particle->setEndColor({1.f, 0.f, 0.f, 1.f});
		}
		break;
	case 1751: // gravity-dash orb — GD's swirl is RED (255,0,0), not the orb's magenta
		createAndAddParticle("ringEffect.plist", 4);
		if (_particle) _particle->setStartColor({1.f, 0.f, 0.f, 1.f});
		if (_particle) _particle->setEndColor({0.f, 0.f, 0.f, 1.f});
		break;
	}

	// ParticleGameObject::customSetup (IDA :298431): ignoreEnter + ignoreFade (+890/+891), also for rainbows 925/926
	if (getID() == 2065 || getID() == 925 || getID() == 926)
	{
		_ignoreEnter = true;
		_ignoreFade = true;
	}

	// auto-rotation default (gdclone animation.rs:34): random [90,180] deg/s and direction; level keys 97 / 98 override it
	if (isRotatingObjectID(getID()))
	{
		_hasRotateAnim = true;
		float magnitude = 270.f;   // 1022 / 1330 (RingObject, :182312)
		int dir = 0;
		if (auto it = kGDRotateActions.find(getID()); it != kGDRotateActions.end())
		{
			magnitude = it->second.first;
			dir = it->second.second;
		}
		const float direction = dir != 0 ? static_cast<float>(dir) : (GameToolbox::randomInt(0, 1) ? 1.f : -1.f);
		_rotationSpeed = magnitude * direction;
	}
	// a trigger's sprite is its editor icon, hidden in a level. setupCustomSprites case 0x419 (2.2081 :274254): the editor
	// toggle trigger's edit_eToggleBtn2 child (tag 0x3e6), coloured by EffectGameObject::updateSpecialColor
	if (getID() == 1049 && _editorEnabled)
		if (auto* c = ax::Sprite::createWithSpriteFrameName("edit_eToggleBtn2_001.png"))
		{
			c->setPosition(getContentSize() / 2.f);
			c->setTag(0x3e6);
			c->setColor(ax::Color32(255, 63, 63, 255));
			addChild(c);
		}
	if (_isTrigger) setVisible(_editorEnabled);
}

// GameObject::createAndAddParticle (2.2091 0x295be0): only with a game layer; GJBaseGameLayer::createParticle (0x34a200)
// hands out none in Low Detail (GameManager +669). customSetup asks once per object, so no earlier system is replaced.
void GameObject::createAndAddParticle(const char* path, int zOrder, int posType)
{
	auto* gm = GameManager::getInstance();
	if (!gm->m_playLayer || gm->_performanceMode) return;

	// GJBaseGameLayer::getParticleKey (0x349fd0): objects with one key share one pool (PlayLayer::claimParticleSlot)
	const int id = getID();
	const bool keyById = (id >= 200 && id <= 203) || id == 1334 || id == 3004 || id == 3005;
	cold()._particleKey = fmt::format("{}#{}#{}#{}", path, keyById ? id : static_cast<int>(getGameObjectType()), zOrder, posType);
	cold()._particleGDZ = zOrder;   // GD createParticle setTag(z); claimParticle adds it to the object layer at that z

	// CCParticleSystemQuad::create (initWithFile), running from its first frame; GD parents it in the object's z-layer
	// bucket below the sprite (createParticle :458922), so no global z
	auto* ps = GDParticleSystem::create(path);
	ps->setPositionType(posType == 0 ? ParticleSystem::PositionType::FREE
						: posType == 1 ? ParticleSystem::PositionType::RELATIVE
									   : ParticleSystem::PositionType::GROUPED);
	ps->setRotation(coldc()._particleNoRotate ? 0.f : getRotation());
	ps->resetSystem();
	_particle = ps;
	_particle->retain();
	_hasParticle = true;   // m_hasParticles
}

// EnhancedGameObject::updateUserCoin (PC 0x1a68f0): only a coin not collected before keeps the idle coinEffect; a
// collected one animates the "secretCoin_b_01" / "secretCoin_2_b_01" frames (key -id)
void GameObject::updateUserCoin(bool hasUniqueCoin)
{
	cold()._hasUniqueCoin = hasUniqueCoin;
	if (!hasUniqueCoin)
		return;   // keeps customSetup's particle and gold / silver animation
	if (_particle && !_particle->getParent())
	{
		_particle->cleanup();
		AX_SAFE_RELEASE_NULL(_particle);
	}
	_hasParticle = false;
	// the synced animation (kGameAnims) plays the collected "_b" frames
	_animKey = -getID();
	if (auto f = SpriteFrameCache::getInstance()->getSpriteFrameByName(animFrameName(animBase(), 1)))
		setSpriteFrame(f);
}

// GameManager::setupGameAnimations (:622973): kGameAnims' frame bases by id, collected coins under -id
const std::string* GameManager::mainFramesForAnimation(int key)
{
	if (_mainFramesForAnimation.empty())
	{
		for (const auto& [id, a] : kGameAnims) _mainFramesForAnimation.emplace(id, a.base);
		_mainFramesForAnimation.emplace(-142, "secretCoin_b_01");
		_mainFramesForAnimation.emplace(-1329, "secretCoin_2_b_01");
	}
	auto it = _mainFramesForAnimation.find(key);
	return it != _mainFramesForAnimation.end() ? &it->second : nullptr;
}

// the synced animation's frame base, read live like updateSyncedAnimation does
const char* GameObject::animBase() const
{
	if (_animKey)
		if (const std::string* b = GameManager::getInstance()->mainFramesForAnimation(_animKey)) return b->c_str();
	return _animBase;
}

// GameToolbox::particleStringToStruct (:44862) + particleFromStruct (:43927): the 'a'-separated string (>= 63 tokens) -> CCParticleSystemQuad.
// Token -> setter map: GDParticleSystem::particleStringToStruct / particleFromStruct; token 57 = texture particle_%02d_001.png.
void GameObject::setupCustomParticle()
{
	// tokens 61/62 (+448/+452) are the respawn time read by ParticleGameObject::updateSyncedAnimation (_pDelay/_pDelayVar)
	if (coldc()._particleString.empty()) return;
	if (GameManager::getInstance()->_performanceMode) return;   // createParticle (:458886): none in Low Detail
	GDParticleStruct d;
	GDParticleSystem::particleStringToStruct(coldc()._particleString, d);
	if (d.totalParticles <= 0) return;
	auto ps = GDParticleSystem::particleFromStruct(d, nullptr);
	if (!ps) return;
	if (_particle)
	{
		_particle->cleanup();
		AX_SAFE_RELEASE(_particle);
	}
	_particle = ps;
	_particle->retain();
	_hasParticle = true;
	_pDelay = ps->getRespawn();
	_pDelayVar = ps->getRespawnVar();
	_pNext = -1.f;
	_pFirst = true;
	ps->setAutoRemoveOnFinish(false);
	cold()._particleGDZ = 1;   // in the object's own z bucket (GameManager pool with its zLayer/zOrder, :306317)
	cold()._particleOffset = {0.f, 0.f};
	if (ps->getDuration() >= 0.f) ps->stopSystem();
	else ps->start();
}

ax::Color32 GameObject::finalMainColor()
{
	SpriteColor* m = _mainColor;
	auto bgl = BaseGameLayer::getInstance();
	if (!m && bgl && bgl->_colorChannels.contains(_mainColorChannel)) m = &bgl->_colorChannels[_mainColorChannel];
	ax::Color32 c = m ? getChannelColor(m) : ax::Color32::white;
	if (_mainHSVEnabled) GameToolbox::applyHSV(_mainHSV, &c);
	return c;
}

// GameObject::claimParticle (:169146), objects with +669: fireball 1583/1586 colour sprite -> own colour, bubble 1700
// the reverse; set once per claim (stream-in)
void GameObject::applyClaimParticleColors()
{
	if (!_particle) return;
	const int id = getID();
	if (!particleUsesObjectColor(id) && !(id == 2065 && (coldc()._particleUniformColor || coldc()._particleUniformObjColor))) return;
	auto bgl = BaseGameLayer::getInstance();
	auto chan = [&](int c) -> ax::Color32 {
		if (bgl && c > 0 && bgl->_colorChannels.contains(c)) return bgl->_colorChannels[c].shown();
		return ax::Color32::white;   // 1011 / default
	};
	const ax::Color32 own = chan(_mainColorChannel > 0 ? _mainColorChannel : (id == 1583 ? 1 : 1011));
	ax::Color32 col = own;   // the colour sprite (+748): 1583's detail child
	for (size_t i = 0; i < _childSprites.size() && i < _childSpritesChannel.size(); i++)
		if (_childSpritesChannel[i] == 1) { col = chan(_secColorChannel > 0 ? _secColorChannel : 1); break; }
	auto f = [](ax::Color32 c, float a) { return ax::Color(c.r / 255.f, c.g / 255.f, c.b / 255.f, a); };
	if (id == 2065)
	{
		// applyParticleSettings (:306162) with +669: final main colour at the start alpha -> final secondary at the end alpha
		ax::Color32 m = own, d = _secColorChannel > 0 ? chan(_secColorChannel) : own;
		if (_mainHSVEnabled) GameToolbox::applyHSV(_mainHSV, &m);
		if (_secondaryHSVEnabled) GameToolbox::applyHSV(_secondaryHSV, &d);
		// applyParticleSettings 0x4a0230: additive = the object's channel blending, not the string's additive token
		{
			const int mc = _mainColorChannel > 0 ? _mainColorChannel : 1011;
			auto it = bgl ? bgl->_colorChannels.find(mc) : decltype(bgl->_colorChannels.end()){};
			const bool add = (mc >= 1005 && mc <= 1007) || (bgl && it != bgl->_colorChannels.end() && it->second._blending);
			if (_particle->isBlendAdditive() != add) _particle->setBlendAdditive(add);
		}
		if (!coldc()._particleUniformColor)
		{
			// only +0x708: uniform colours, alpha 1 (main sprite -> colour sprite, else main)
			_particle->setUniformColorStart(m.r / 255.f, m.g / 255.f, m.b / 255.f);
			_particle->setUniformColorEnd(d.r / 255.f, d.g / 255.f, d.b / 255.f);
			return;
		}
		_particle->setStartColor(f(m, _particle->getStartColor().a));
		_particle->setEndColor(f(d, _particle->getEndColor().a));
		return;
	}
	// setObjectColor pushes the main colour into the system only when it changes (:165316): remember the one the claim saw
	cold()._particleTint = finalMainColor();
	if (id == 1700)
	{
		_particle->setStartColor(f(own, _particle->getStartColor().a));
		_particle->setEndColor(f(col, 0.f));
		return;
	}
	if (id == 1594 || id == 3027)
	{
		// the last claimParticle branch (:169215): updateParticleColor with the colour sprite's colour, else its own
		_particle->setStartColor(f(col, 1.f));
		_particle->setEndColor(f(col, 0.f));
		return;
	}
	_particle->setStartColor(f(col, 1.f));
	_particle->setEndColor(f(own, 0.f));
	if (id == 1586)
	{
		const float s = std::fabs(_startScale.x);
		if (s != 1.f && s > 0.f)
		{
			_particle->setStartSize(_particle->getStartSize() * s);
			_particle->setStartSizeVar(_particle->getStartSizeVar() * s);
			_particle->setEndSize(_particle->getEndSize() * s);
			_particle->setPosVar(_particle->getPosVar() * s);
			if (_particle->getEmitterMode() == ParticleSystem::Mode::GRAVITY)
			{
				_particle->setSpeed(_particle->getSpeed() * s);
				_particle->setSpeedVar(_particle->getSpeedVar() * s);
			}
		}
	}
}

GameObject* GameObject::create(std::string_view frame, std::string_view glowFrame)
{
	auto pRet = new (std::nothrow) GameObject();

	if (pRet && pRet->init(frame, glowFrame))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

static const SpriteColor* frameChannel(BaseGameLayer* bgl, int id);

namespace { std::vector<GameObject*> s_xformDirty; }

void GameObject::markXformDirty()
{
	if (_xformDirty) return;
	_xformDirty = true;
	(s_xformSink ? *s_xformSink : s_xformDirty).push_back(this);
}

void GameObject::flushXform()
{
	if (!_xformDirty) return;
	_xformDirty = false;
	// the object and every part out of any layer (group-toggled off / deactivated): nothing is drawn, so the parts are re-glued on re-attach
	// (reattachFlatChildren) instead of re-posed on every move while hidden (a toggled-off sleeper in view follows its group: PlayLayer::updateVisibility).
	if (!getParent())
	{
		bool attached = false;
		for (size_t i = 0; !attached && i < _flatChildren.size(); i++) attached = _flatChildren[i]->getParent() != nullptr;
		if (!attached)
		{
			_partsStale = true;
			return;
		}
	}
	// a no-op when the pose matches the matrix the parts were glued with and no part moved on its own
	const ax::Mat4& m = getNodeToParentTransform();
	if (std::memcmp(m.m, _parentMatrix.m, sizeof(_parentMatrix.m)) == 0)
	{
		bool partMoved = false;
		for (size_t i = 0; !partMoved && i < _flatChildren.size(); i++) partMoved = _flatChildren[i]->odTransformDirty();
		if (!partMoved) return;
	}
	_parentMatrix = m;
	syncFlatChildren();
}

void GameObject::prewarmFrameChannels(BaseGameLayer* bgl)
{
	frameChannel(bgl, 1010);
}

void GameObject::takeXformSink(std::vector<GameObject*>& v)
{
	s_xformDirty.insert(s_xformDirty.end(), v.begin(), v.end());
	v.clear();
}

void GameObject::flushAllXform()
{
	const size_t n = s_xformDirty.size();
	if (n >= 256 && OdPool::get().threads() > 1)
	{
		// objects re-pose only their own children: independent; change notices are deferred per thread (OdNotifyDefer)
		static std::mutex m;
		static std::vector<std::vector<std::pair<ax::Node*, int>>*> bufs;
		OdPool::get().run(n, 32, [](size_t b, size_t e) {
			thread_local std::vector<std::pair<ax::Node*, int>>* buf = nullptr;
			if (!buf)
			{
				buf = new std::vector<std::pair<ax::Node*, int>>();
				std::lock_guard<std::mutex> l(m);
				bufs.push_back(buf);
			}
			OdNotifyDefer::tl = buf;
			for (size_t i = b; i < e; i++)
			{
				if (i + 4 < e) OD_PREFETCH(s_xformDirty[i + 4]);
				s_xformDirty[i]->flushXform();
			}
			OdNotifyDefer::tl = nullptr;
		});
		std::lock_guard<std::mutex> l(m);
		for (auto* bf : bufs)
		{
			if (OdNotifyDefer::replay) OdNotifyDefer::replay(*bf);
			else
			{
				for (auto& [node, kind] : *bf) node->odNotify(kind);
				bf->clear();
			}
		}
	}
	else
		for (size_t i = 0; i < n; i++) s_xformDirty[i]->flushXform();   // (flushXform never appends)
	s_xformDirty.clear();
}

GameObject::~GameObject()
{
	if (_xformDirty) std::erase(s_xformDirty, this);
}

// object sleeping: a record is re-read once anything changed the object outside its own per-frame processing
void BaseGameLayer::wakeObject(GameObject* o)
{
	BaseGameLayer* b = _instance;
	if (!b || !o || o->_hotIdx >= b->_hot.size()) return;
	HotObj& h = b->_hot[o->_hotIdx];
	if (h.o == o)
	{
		// (an already woken record: nothing new for the visibility walk's fast path)
		// (a skipped cluster member: its cluster is unsettled below - the lazy gather changes, a full walk)
		if (!(h.flags & HOT_DIRTY) && o != odwake::t_self)
		{
			if (o->_lazySkip) odwake::touch(1);
			else odwake::touchObj(o->_hotIdx, 1);
		}
		// (HOT_POSEONLY: set by the wake that dirties a clean record inside a pose scope, cleared by any other wake)
		if (!(h.flags & HOT_DIRTY)) h.flags = odwake::t_pose ? h.flags | HOT_DIRTY | HOT_POSEONLY : (h.flags | HOT_DIRTY) & ~HOT_POSEONLY;
		else if (!odwake::t_pose) h.flags &= ~HOT_POSEONLY;
		if (o->_lazySkip) b->_lazyClusters[o->_lazyCl].settled = false;
	}
}

void BaseGameLayer::wakeMoved(GameObject* o)
{
	BaseGameLayer* b = _instance;
	if (!b || !o || o->_hotIdx >= b->_hot.size()) return;
	HotObj& h = b->_hot[o->_hotIdx];
	if (h.o == o)
	{
		if (!(h.flags & HOT_MOVED) && o != odwake::t_self)
		{
			if (o->_lazySkip) odwake::touch(2);
			else odwake::touchObj(o->_hotIdx, 2);
		}
		h.flags |= HOT_MOVED;
		if (o->_lazySkip) b->_lazyClusters[o->_lazyCl].settled = false;
	}
}

uint32_t BaseGameLayer::ensureHot(GameObject* o)
{
	if (o->_hotIdx < _hot.size() && _hot[o->_hotIdx].o == o) return o->_hotIdx;
	const uint32_t i = (uint32_t)_hot.size();
	_hot.emplace_back();
	_hot[i].o = o;
	o->_hotIdx = i;
	odwake::touch(3);
	return i;
}

void GameObject::setPosition(const ax::Vec2& pos)
{
	// (a GPU-posed object whose turn is still in the mirror: the node takes the turn too, before it takes the position)
	if (_gpuDetached && _rotPending)
	{
		syncRotFields();
		onRotationChanged();
	}
	// (GPU pose: the node is where it is drawn again)
	if (_gpuDetached) odpose::touch();
	_odDelta = ax::Vec2(0.f, 0.f);
	_odAff[0] = 1.f; _odAff[1] = 0.f; _odAff[2] = 0.f; _odAff[3] = 1.f;
	_gpuDetached = false;
	if (pos != getPosition()) BaseGameLayer::wakeObject(this);
	Sprite::setPosition(pos);
	markXformDirty();
	if (_glowSprite)
		_glowSprite->setPosition(pos);
	if (_hasParticle)
	{
		// GameObject::setPosition (:164602): a particle offset turns/scales/flips with the object
		if (coldc()._particleOffset.x != 0.f || coldc()._particleOffset.y != 0.f)
		{
			ax::Vec3 o(coldc()._particleOffset.x, coldc()._particleOffset.y, 0.f);
			getNodeToParentTransform().transformVector(&o);   // (the node's own cached transform; _parentMatrix is lazy)
			_particle->setPosition(pos + ax::Vec2(o.x, o.y));
		}
		else
			_particle->setPosition(pos);
	}
}
void GameObject::setRotation(float rotation)
{
	syncRotFields();
	if (rotation != getRotationSkewX() || rotation != getRotationSkewY()) BaseGameLayer::wakeObject(this);
	Sprite::setRotation(rotation);
	onRotationChanged();
}

void GameObject::setRotationSkewX(float rotationX)
{
	syncRotFields();
	if (rotationX != getRotationSkewX()) BaseGameLayer::wakeObject(this);
	Sprite::setRotationSkewX(rotationX);
	onRotationChanged();
}

void GameObject::setRotationSkewY(float rotationY)
{
	syncRotFields();
	if (rotationY != getRotationSkewY()) BaseGameLayer::wakeObject(this);
	Sprite::setRotationSkewY(rotationY);
	onRotationChanged();
}

// GameObject::addRotation (2.206 IDA): keeps a skewed piece skewed
void GameObject::addRotation(float a)
{
	syncRotFields();
	if (a != 0.f) BaseGameLayer::wakeObject(this);
	const float rx = getRotationSkewX(), ry = getRotationSkewY();
	if (rx == ry)
		setRotation(rx + a);
	else
	{
		Sprite::setRotationSkewX(rx + a);
		Sprite::setRotationSkewY(ry + a);
		onRotationChanged();
	}
}

void GameObject::addRotationRaw(float a)
{
	// addRotation's float expressions on the mirror (setRotation(rx + a) when X == Y, else each axis + a)
	const float rx = _rotPending ? _mirX : _rotationZ_X, ry = _rotPending ? _mirY : _rotationZ_Y;
	if (rx == ry) _mirX = _mirY = rx + a;
	else
	{
		_mirX = rx + a;
		_mirY = ry + a;
	}
	_rotPending = true;
}

void GameObject::syncRotFields()
{
	if (!_rotPending) return;
	_rotPending = false;
	// Node::setRotation / setRotationSkewX / Y's writes (a field set only when it changes) + Sprite's SET_DIRTY_RECURSIVELY
	bool ch = false;
	if (_rotationZ_X != _mirX) { _rotationZ_X = _mirX; ch = true; }
	if (_rotationZ_Y != _mirY) { _rotationZ_Y = _mirY; ch = true; }
	if (ch)
	{
		_transformUpdated = _transformDirty = _inverseDirty = true;
		_rotationQuatDirty = true;   // (Node::updateRotationQuat)
		odNotify(0);
	}
	if (!_recursiveDirty)
	{
		_recursiveDirty = true;
		setDirty(true);
		if (!_children.empty()) setDirtyRecursively(true);
	}
}

// the node's rotation changed: re-pose the flattened children, glow and particle from the new transform
void GameObject::onRotationChanged()
{
	const float rotX = getRotationSkewX(), rotY = getRotationSkewY();
	markXformDirty();
	if (_hasGlow && _glowSprite)
	{
		_glowSprite->setRotationSkewX(rotX);
		_glowSprite->setRotationSkewY(rotY);
	}
	if (_hasParticle && !_inSpinUpdate && getID() == 2065)
		updateParticleObjectTransform();
	else if (_hasParticle && !_inSpinUpdate && _particle)   // updateRotateAction never rotates the particle (:182804)
		_particle->setRotation(coldc()._particleNoRotate ? 0.f : rotX);
}

// ParticleGameObject::applyParticleSettings (:306162): a FREE / RELATIVE system node never turns or scales; the
// rotation goes into the emission angle and |scaleX| into sizes / speeds / posVar. Only GROUPED is a child transform.
void GameObject::updateParticleObjectTransform()
{
	if (!_particle) return;
	auto* ps = _particle;
	if (ps->getPositionTypeInt() != 2)
	{
		ps->setScale(1.f);
		ps->setRotation(0.f);
		const float sx = _startScale.x * _trScale.x, sy = _startScale.y * _trScale.y;
		if (sx < 0.f || sy < 0.f)
		{
			const float a = ps->getDefAngle() * 0.017453f;
			ax::Vec3 d(std::cos(a), std::sin(a), 0.f);
			getNodeToParentTransform().transformVector(&d);
			ps->setAngle(std::atan2(d.y, d.x) * 57.296f);
		}
		else
			ps->setAngle(ps->getDefAngle() - getRotation());
		ps->loadScaledDefaults(std::fabs(sx));
	}
	else
	{
		ps->setScaleX(_startScale.x * _trScale.x);
		ps->setScaleY(_startScale.y * _trScale.y);
		ps->setRotation(getRotation());
	}
}
// Action tag for the orb scale-pop, so update() can detect when it has ended (see playRingScaleEffect).
static constexpr int kRingScaleTag = 0x52'53'43'4C;  // 'RSCL'

// Rings breathe with the music: RingObject::setRScale (:298067) = min(audioScale + 0.3, 1.2) * startScale, applied only
// in update()'s per-frame re-assert, gated by _ringTriggerScaling during the tap pop. No PlayLayer: no boost.
static inline bool isRingType(int type)
{
	switch (type)
	{
	case kGameObjectTypeYellowJumpRing: case kGameObjectTypePinkJumpRing:
	case kGameObjectTypeGravityRing:    case kGameObjectTypeGreenRing:
	case kGameObjectTypeDropRing:       case kGameObjectTypeRedJumpRing:
	case kGameObjectTypeCustomRing:     case kGameObjectTypeDashRing:
	case kGameObjectTypeGravityDashRing: case kGameObjectTypeSpiderOrb:
	case kGameObjectTypeTeleportOrb:
		return true;
	default:
		return false;
	}
}

bool GameObject::isRingObject() { return isRingType(getGameObjectType()); }

// GD byte824 (music pulse) && !byte825 (key 372 No Audio Scale): the music drives the scale (applyEnterEffect leaves it)
bool GameObject::hasAudioScale()
{
	if (_noAudioScale) return false;
	if (isRingObject()) return true;
	switch (getID())
	{
	case 132: case 133: case 136: case 150: case 236: case 460: case 494: case 495: case 496: case 497:
	case 1055: case 1056: case 1057: case 1582: case 1583:
	case 37: case 50: case 51: case 52: case 53: case 54: case 60: case 148: case 149: case 405:
		return true;
	default:
		return false;
	}
}

// the music breathe factor update() applies to _startScale (1 when there is none)
static inline float ringMusicFactor(GameObject* self)
{
	// LevelEditorLayer::updateVisibility (2.2091 0x3f63b0) never calls setRScale: editor objects keep their scale
	if (self->_editorEnabled) return 1.f;
	// PlayLayer::updateVisibility (:95998): music-pulse objects (+824) setRScale every frame, with the range byte (+910)
	// min + (audio - 0.1) * (max - min), else the raw audio value
	{
		float lo = 0.f, hi = 0.f;
		bool raw = false;
		switch (self->getID())
		{
		case 132: case 133: case 136: case 150: case 236: case 460: case 494: case 495: case 496: case 497:
		case 1055: case 1056: case 1057:
			lo = 0.8f; hi = 1.2f; break;
		case 1582: lo = 0.9f; hi = 1.2f; break;
		case 1583: lo = 0.9f; hi = 1.1f; break;
		case 37: case 50: case 51: case 52: case 53: case 54: case 60: case 148: case 149: case 405:
			raw = true; break;
		default: break;
		}
		if (raw || hi != 0.f)
		{
			if (self->_noAudioScale) return 1.f;   // +825
			auto pl = PlayLayer::getInstance();
			if (!pl) return 1.f;
			const float a = pl->getAudioScale();
			return raw ? a : lo + (a - 0.1f) * (hi - lo);
		}
	}
	if (!isRingType(self->getGameObjectType())) return 1.f;
	if (self->_noAudioScale) return 1.f;  // GD byte825 / key 372: skip the breathe entirely
	auto pl = PlayLayer::getInstance();
	if (!pl) return 1.f;
	float rel = pl->getAudioScale() + 0.3f;
	if (rel > 1.2f) rel = 1.2f;
	return rel;
}
void GameObject::setScaleX(float scalex)
{
	if (scalex != getScaleX()) BaseGameLayer::wakeObject(this);
	Sprite::setScaleX(scalex);
	markXformDirty();
	if (_glowSprite)
		_glowSprite->setScaleX(scalex);
	// the particle's scale is set once at claim (GameObject::claimParticle :169121); breathe and pop don't touch it
}
void GameObject::setScaleY(float scaley)
{
	if (scaley != getScaleY()) BaseGameLayer::wakeObject(this);
	Sprite::setScaleY(scaley);
	markXformDirty();
	if (_glowSprite)
		_glowSprite->setScaleY(scaley);
	// particle: not forwarded — see setScaleX.
}
void GameObject::setOpacity(uint8_t opacity)
{
	if (opacity != getOpacity()) BaseGameLayer::wakeObject(this);
	// GD setOpacity (:167640) re-sets the glow only when the opacity CHANGES: a glow zeroed on black stays 0 afterwards
	const bool changed = getOpacity() != opacity;
	Sprite::setOpacity(opacity);
	if (_hasGlow && changed)
	{
		const uint8_t gop = (_blackState[0] == 2 && !glowIgnoresBlack(getID())) ? 0 : opacity;
		// Speed portals 200-203/1334 run their glow at 0.8 opacity (setGlowOpacity mod, :180076).
		const int id = getID();
		const bool speedPortal = (id >= 200 && id <= 203) || id == 1334;
		const uint8_t glowOp = speedPortal ? static_cast<uint8_t>(gop * 0.8f) : gop;
		if (_glowSprite) _glowSprite->setOpacity(glowOp);
		else _glowOpacity = glowOp;
	}
	// ParticleGameObject's updateParticleOpacity is empty (:297208): 2065's opacity reaches its system through +726
	if (_hasParticle && _particle && getID() != 2065)
		updateParticleOpacity(opacity);
}

// GD GameObject::updateParticleOpacity (:165124): a particle never fades with its object; <= 50 stops the emitter,
// above 50 (and visible) resumes it
void GameObject::updateParticleOpacity(uint8_t opacity)
{
	if (opacity > 50)
	{
		if (isVisible() && !_particle->isActive())
			_particle->resumeSystem();   // CCParticleSystem::resumeSystem: active flag only (:165137)
	}
	else if (_particle->isActive())
		_particle->stopSystem();
}

Color32 GameObject::getChannelColor(SpriteColor *colorChannel, int depth)
{
	// the frame's resolved colour (BaseGameLayer::processColors, as GD's GJEffectManager)
	if (colorChannel->_activeValid)
		return colorChannel->_active;

	auto bgl = BaseGameLayer::getInstance();

	Color32 returnCol;

	// Follow the copy chain; a malformed self/loop copy (or absent target) falls back to this channel's own colour.
	if (colorChannel->_copyingColorID != -1)
	{
		SpriteColor* target = bgl->_colorChannels.contains(colorChannel->_copyingColorID)
								   ? &bgl->_colorChannels[colorChannel->_copyingColorID]
								   : nullptr;
		if (target && target != colorChannel && depth < 8)
			returnCol = getChannelColor(target, depth + 1);   // follow the copy chain
		else if (target == colorChannel)
			returnCol = colorChannel->_color;                  // self-copy: terminal, HSV applied once below
		else
			returnCol = ax::Color32::white;                    // missing/too-deep target -> white (oracle channel-0)
	}
	else
		returnCol = colorChannel->_color;

	if (colorChannel->_applyHsv)   // an HSV left over from a previous copy does not apply
		GameToolbox::applyHSV(colorChannel->_hsvModifier, &returnCol);

	return returnCol;
}



// PlayLayer's edge-band light path: only the edge fade changed, so only the sprites' opacity is re-applied
bool GameObject::applyFadeOnly(float effectOpacity)
{
	if (_fadeBase.size() != 1 + _childSprites.size()) return false;
	_effectOpacityMultipler = effectOpacity;
	auto one = [&](ax::Sprite* spr, float base) {
		float opf = base * _effectOpacityMultipler * _areaFade;
		if (opf < 0.f) opf = 0.f;
		else if (opf > 255.f) opf = 255.f;
		const uint8_t op = static_cast<uint8_t>(opf);
		if (spr->getOpacity() != op) spr->setOpacity(op);
	};
	one(this, _fadeBase[0]);
	for (size_t i = 0; i < _childSprites.size(); i++) one(_childSprites[i], _fadeBase[i + 1]);
	return true;
}

// (blendCol: the channel whose blending flag picks the blend - the black sprite's is its base channel's)
ax::Color32 GameObject::applyColorChannel(ax::Sprite* sprite, float opacityMultiplier, SpriteColor* col, const SpriteColor* blendCol)
{
	if (!sprite || !col) return ax::Color32::white;

	float opf = col->shownOpacity() * opacityMultiplier * _effectOpacityMultipler * _areaFade;
	if (opf < 0.f) opf = 0.f;
	else if (opf > 255.f) opf = 255.f;
	uint8_t op = static_cast<uint8_t>(opf);
	if (sprite->getOpacity() != op)
		sprite->setOpacity(op);

	// GD "blending" = additive {SRC_ALPHA, ONE} (setupLayers :434866); never BlendFunc::DISABLE
	sprite->setBlendFunc(channelBlends(blendCol ? blendCol : col) ? BlendFunc::ADDITIVE : BlendFunc::ALPHA_PREMULTIPLIED);

	return getChannelColor(col);
}

void GameObject::update()
{

	if (getEnterEffectID() == 0 && !_ringTriggerScaling)
	{
		// GD setRScaleX (:163468): the ring music breathe is applied here only
		float mf = ringMusicFactor(this);
		setScaleX(_startScale.x * _trScale.x * mf);
		setScaleY(_startScale.y * _trScale.y * mf);
	}

	auto bgl = PlayLayer::getInstance();
	if (!bgl)
		return;

	// (a particle object 2065 is a hidden "trigger" here but GD moves it - its particle follows: setPosition)
	if ((!_isTrigger || _particle) && !_odColorOnly)
		this->setPosition((_isUIObject ? this->_uiPinPos : this->_startPosition) + this->_startPosOffset);

	// PlayLayer::screenFlipObject (:90529) during a mirror flip: slide to the mirrored x and flip past the midpoint
	// (idempotent: the signs derive from the authored scale every frame)
	if (!_isTrigger && (_screenFlipActive || _screenFlipWasActive))
	{
		_screenFlipWasActive = _screenFlipActive;
		const float rot = std::fabs(std::fmod(_startRotation, 360.f));
		const bool sideways = rot == 90.f || rot == 270.f;
		const bool flipSpr = _screenFlipActive && _screenFlipSprite;
		const float baseX = getScaleX() == 0.f ? 0.f : std::fabs(getScaleX()) * (_startScale.x < 0.f ? -1.f : 1.f);
		const float baseY = getScaleY() == 0.f ? 0.f : std::fabs(getScaleY()) * (_startScale.y < 0.f ? -1.f : 1.f);
		const float wantX = (flipSpr && !sideways) ? -baseX : baseX;
		const float wantY = (flipSpr && sideways) ? -baseY : baseY;
		if (getScaleX() != wantX) setScaleX(wantX);
		if (getScaleY() != wantY) setScaleY(wantY);
		if (std::fmod(rot, 90.f) != 0.f && !_hasRotateAnim)
		{
			const float wantR = flipSpr ? -_startRotation : _startRotation;
			if (getRotation() != wantR) setRotation(wantR);
		}
		if (_screenFlipActive && _screenFlipShiftX != 0.f)
			this->setPosition(getPosition() + ax::Vec2(_screenFlipShiftX, 0.f));
	}

	updateColors();

	// the frame's single transform rebuild, forced (setters the lazy transform misses must re-glue the parts too);
	// flushAllXform re-glues the queued objects before drawing
	markXformDirty();
}

// a sum of the versions of everything the colour pass reads except the group alpha: main / detail channels, global channels (1005-1007,
// 1010, the light BG), its groups' pulses. Versions only grow, so any change changes the sum.
uint32_t GameObject::gcolInputSig() const
{
	auto bgl = PlayLayer::getInstance();
	uint32_t s = (_mainColor ? _mainColor->_odVer : 0u) + (_secColor ? _secColor->_odVer * 7u : 0u) + (bgl ? bgl->_globalChanVer * 13u : 0u);
	uint32_t k = 31;
	for (const GroupProperties* g : _groupProps)
	{
		s += g->_odPulseVer * k;
		k += 2;
	}
	return s;
}

// update()'s colour pass: every sprite's colour / opacity / blend from its channels, group alphas / pulses and HSV, the glow and
// particle colours (split out of update() as is)
void GameObject::updateColors()
{
	auto bgl = PlayLayer::getInstance();
	if (!bgl)
		return;

	float opacityMultiplier = 1.f;
	bool gcolGpuAlpha = false;   // (the group alpha is the GPU owner's)

	if (!groupPropsValid())
	{
		_effectGroups = _groups;
		std::sort(_effectGroups.begin(), _effectGroups.end());
		_effectGroups.erase(std::unique(_effectGroups.begin(), _effectGroups.end()), _effectGroups.end());
		_groupProps.clear();
		for (int i : _effectGroups) _groupProps.push_back(&bgl->_groups[i]);
		_groupPropsFor = _groups.size();
	}
	for (auto it = _groupProps.rbegin(); it != _groupProps.rend(); ++it)
		opacityMultiplier *= (*it)->_alpha;
	// GPU group alpha: an object the GPU poses gets its group alpha in the vertex shader (_odAlpha), so an alpha step
	// re-patches no quad.
	{
		const bool gpuAlpha = _gpuMoveOk && _odOwner == static_cast<ax::Sprite*>(this) && getParent();
		const float ga = gpuAlpha ? std::clamp(opacityMultiplier, 0.f, 1.f) : 1.f;
		if (ga != _odAlpha)
		{
			_odAlpha = ga;
			odpose::touch();
		}
		if (gpuAlpha) opacityMultiplier = 1.f;
		gcolGpuAlpha = gpuAlpha;
	}

	// group pulses of every group, in group order (GJEffectManager::colorForGroupID :477436), BEFORE the object's own HSV
	const std::vector<BaseGameLayer::GroupPulse>* pulseLists[16];
	int nPulse = 0;
	bool pulseOverflow = false;
	if (!bgl->_groupPulses.empty())
		for (int g : _effectGroups)
			if (auto it = bgl->_groupPulses.find(std::clamp(g, 0, 9999)); it != bgl->_groupPulses.end() && !it->second.empty())
			{
				if (nPulse < 16) pulseLists[nPulse++] = &it->second;
				else pulseOverflow = true;
			}
	const bool groupPulsing = nPulse > 0 || pulseOverflow;   // (= anyGroupPulse(_effectGroups))
	auto applyGroupPulse = [&](ax::Color32 col, bool isMain) -> ax::Color32
	{
		if (pulseOverflow) return bgl->colorForGroups(col, _effectGroups, isMain);
		return bgl->colorForPulseLists(col, pulseLists, nPulse, isMain);
	};

	if(!_mainColor) _mainColor = bgl->_colorChannels.contains(_mainColorChannel) ? &bgl->_colorChannels[_mainColorChannel] : nullptr;
	if(!_secColor) _secColor = bgl->_colorChannels.contains(_secColorChannel) ? &bgl->_colorChannels[_secColorChannel] : nullptr;

	// ParticleGameObject::updateMainParticleOpacity (:297309): the object's opacity is the system's (+726)
	if (_isTrigger && _particle && getID() == 2065)
	{
		const float opf = std::clamp((_mainColor ? _mainColor->shownOpacity() : 255.f) * opacityMultiplier * _effectOpacityMultipler * _areaFade, 0.f, 255.f);
		_particle->setGDOpacity(static_cast<uint8_t>(opf));
		if (coldc()._particleUniformColor)
		{
			ax::Color c = _particle->getStartColor();
			c.a = opf / 255.f;
			_particle->setStartColor(c);
		}
	}

	// one sprite's colour by channel kind (0 base, 1 detail, 2 black; anything else falls back to base)
	bool blackDone[2] = {false, false};
	_fadeBase.resize(1 + _childSprites.size());
	auto colorSprite = [&](ax::Sprite* spr, int kind, float objOp, size_t si)
	{
		const float opMul = opacityMultiplier * objOp;
		float& fadeBase = _fadeBase[si];
		SpriteColor* chan = nullptr;
		bool useGroup = false, groupMain = true;
		bool isBlack = false;
		GDHSV* objHsv = nullptr;
		bool lighter = false;
		SpriteColor lighterChan;
		bool deferOpacity = false;

		switch (kind)
		{
		case 1: // detail — fall back to the main channel if no detail channel is set
			if (_secColorChannel == 1012)
			{
				// 1012 "lighter" (getActiveColorForMode :172971): transformColor(main colour, 0, 0.65, 0.15, 0, 1), never
				// group-coloured, blends with the main channel at full opacity
				lighter = true;
				lighterChan = SpriteColor(ax::Color32::white, 255.f, _mainColor && channelBlends(_mainColor));
				chan = &lighterChan;
				if (_secondaryHSVEnabled) objHsv = &_secondaryHSV;
				break;
			}
			chan = _secColor ? _secColor : _mainColor;
			useGroup = true;
			groupMain = false;
			if (_secondaryHSVEnabled) objHsv = &_secondaryHSV;
			else if (_isOnlyDetail && _mainHSVEnabled) objHsv = &_mainHSV;
			break;
		case 2: // black
			chan = const_cast<SpriteColor*>(frameChannel(bgl, 1010));   // (looked up once a frame)
			isBlack = true;
			break;
		case 0:
		default: // base, and objects with no color_channel -> their primary channel
			chan = _mainColor;
			useGroup = true;
			groupMain = !_isOnlyDetail;
			if (_mainHSVEnabled) objHsv = &_mainHSV;
			break;
		}

		ax::Color32 col;
		if (chan)
		{
			if (isBlack)
			{
				// 3D dark depth fill: black at channel 1010's own opacity; the blend flag comes from the base channel first
				// (addCustomBlackChild parents it to the base, IDA :166931)
				SpriteColor* blendSrc = _mainColor ? _mainColor : _secColor;
				applyColorChannel(spr, opMul, chan, blendSrc);
				fadeBase = chan->shownOpacity() * opMul;
				col = getChannelColor(chan);
			}
			else
			{
				// Base or detail channel: resolve the RGB; opacity + blend are applied below, once the black state is known
				deferOpacity = true;
				col = getChannelColor(chan);
				if (lighter)
				{
					const ax::Color32 m = getColor();
					col = GameToolbox::transformColor(ax::Color32(m.r, m.g, m.b, 255), 0.f, 0.65f, 0.15f, false, true);
				}
			}
		}
		else
		{
			// None / unresolved channel: white RGB, group opacity still applies, no blend.
			col = ax::Color32::white;
			fadeBase = 255.f * opMul;
			float opf = 255.f * opMul * _effectOpacityMultipler * _areaFade;
			if (opf < 0.f) opf = 0.f;
			else if (opf > 255.f) opf = 255.f;
			uint8_t op = static_cast<uint8_t>(opf);
			if (spr->getOpacity() != op) spr->setOpacity(op);
			spr->setBlendFunc(BlendFunc::ALPHA_PREMULTIPLIED);
		}

		if (useGroup && groupPulsing)        // group pulses (opacity kept above)
			col = applyGroupPulse(col, groupMain);
		if (objHsv && !isBlack)              // object HSV (never applied to the black channel)
			GameToolbox::applyHSV(*objHsv, &col);
		// the editor's selection: setObjectColor(select colour) on the object, the colour (detail) sprite at 0.8 of it
		if (_edSelected && !(isBlack && !_childSpritesChannel.empty() && _childSpritesChannel[0] == 2))   // (setObjectColor 0x29d9e0: a black child is skipped only on a black object, +m_isColorSpriteBlack)
		{
			const float k = kind == 1 ? 0.8f : 1.f;
			col = ax::Color32((uint8_t)(int)(_edSelectColor.r * k), (uint8_t)(int)(_edSelectColor.g * k),
							  (uint8_t)(int)(_edSelectColor.b * k), 255);
		}

		// Black state (setObjectColor :165316, per main / detail sprite): unchanged while 1 -> 2; black -> 1 (2 when it was 1),
		// other colours -> 0. setOpacity (:167626): state 2 on a blending channel = opacity 0.
		if (!isBlack && (kind == 0 || kind == 1))
		{
			const int k = kind;
			if (!blackDone[k])
			{
				blackDone[k] = true;
				const ax::Color32 cur = spr->getColor();
				uint16_t& st = _blackState[k];
				if (cur.r == col.r && cur.g == col.g && cur.b == col.b)
				{
					if (st == 1) st = 2;
				}
				else if (col.r == 0 && col.g == 0 && col.b == 0)
					st = st == 1 ? 2 : 1;
				else
					st = 0;
			}
		}
		if (deferOpacity)
		{
			const bool hide = (kind == 0 || kind == 1) && _blackState[kind] == 2 && channelBlends(chan);
			applyColorChannel(spr, hide ? 0.f : opMul, chan);
			fadeBase = chan->shownOpacity() * (hide ? 0.f : opMul);
		}

		if (!spr->isOpacityModifyRGB()) spr->setOpacityModifyRGB(true);
		// setColor(Color32) sets opacity from alpha: carry the computed one
		col.a = spr->getOpacity();
		// +541 (setObjectColor :165316): the main sprite keeps its locked colour
		if (coldc()._lockMainColor && spr == this) { const uint8_t a = col.a; col = coldc()._lockedMainColor; col.a = a; }
		// an activated platformer checkpoint (2063): its main-sprite children stay setObjectColor(white) (+0x284 set)
		if (coldc()._ckActivated && kind == 0 && spr != this) { const uint8_t a = col.a; col = ax::Color32::white; col.a = a; }
		if (spr->getColor() != col)
			spr->setColor(col);
	};

	colorSprite(this, _childSpritesChannel.empty() ? 0 : _childSpritesChannel[0], _spriteOpacity.empty() ? 1.f : _spriteOpacity[0], 0);

	for (size_t i = 0; i < _childSprites.size(); i++)
		colorSprite(_childSprites[i], _childSpritesChannel[i + 1], i + 1 < _spriteOpacity.size() ? _spriteOpacity[i + 1] : 1.f, i + 1);

	// tint the additive glow from the base channel; its opacity comes from setOpacity()
	if (_hasGlow && _glowSprite)
	{
		ax::Color32 glowCol = ax::Color32::white;
		const int customMode = gdCustomGlowMode(getID());
		auto bglGlow = BaseGameLayer::getInstance();
		if (gdLockedGlowColor(getID(), glowCol))
			;   // fixed colour, never changes (byte 931)
		else if (customMode == 1 && bglGlow)
			glowCol = bglGlow->_glowLightBG;
		else if (customMode == 2 && bglGlow && bglGlow->_colorChannels.contains(1007))
			glowCol = bglGlow->_colorChannels[1007].shown();
		else if (_mainColor)
		{
			glowCol = getChannelColor(_mainColor);
			if (groupPulsing)
				glowCol = applyGroupPulse(glowCol, !_isOnlyDetail);
			if (_mainHSVEnabled)
				GameToolbox::applyHSV(_mainHSV, &glowCol);
		}
		if (_invisActive)
		{
			glowCol = _invisColor;   // setObjectColor -> setGlowColor
			_glowSprite->setOpacity(static_cast<uint8_t>(_invisGlowOpacity * 255.f));   // setGlowOpacity (:91423)
		}
		// No extra alpha fold: ADDITIVE {SRC_ALPHA, ONE} + opacity-modified RGB already give GD's op^2.
		glowCol.a = _glowSprite->getOpacity();
		if (_glowSprite->getColor() != glowCol)
			_glowSprite->setColor(glowCol);
	}

	// ParticleGameObject::setObjectColor / setChildColor (2.2081 0x4a1160 / 0x4a1290): with key 146 the final main /
	// secondary colours become the system's start / end colours, alphas kept
	if (_particle && getID() == 2065 && coldc()._particleUniformColor)
	{
		auto finalCol = [&](SpriteColor* c, bool main) {
			ax::Color32 k = c ? getChannelColor(c) : ax::Color32::white;
			if (groupPulsing) k = applyGroupPulse(k, main);
			if (main ? _mainHSVEnabled : _secondaryHSVEnabled) GameToolbox::applyHSV(main ? _mainHSV : _secondaryHSV, &k);
			return k;
		};
		const ax::Color32 m = finalCol(_mainColor, true);
		const ax::Color32 d = finalCol(_secColor ? _secColor : _mainColor, false);
		ax::Color sc = _particle->getStartColor(), ec = _particle->getEndColor();
		const ax::Color nsc{m.r / 255.f, m.g / 255.f, m.b / 255.f, sc.a}, nec{d.r / 255.f, d.g / 255.f, d.b / 255.f, ec.a};
		if (sc != nsc) _particle->setStartColor(nsc);
		if (ec != nec) _particle->setEndColor(nec);
	}
	// ... and with only "Uniform Obj Color" (key 147) the same two colours go to the uniform start / end (rgb only)
	else if (_particle && getID() == 2065 && coldc()._particleUniformObjColor)
	{
		auto finalCol = [&](SpriteColor* c, bool main) {
			ax::Color32 k = c ? getChannelColor(c) : ax::Color32::white;
			if (groupPulsing) k = applyGroupPulse(k, main);
			if (main ? _mainHSVEnabled : _secondaryHSVEnabled) GameToolbox::applyHSV(main ? _mainHSV : _secondaryHSV, &k);
			return k;
		};
		const ax::Color32 m = finalCol(_mainColor, true);
		const ax::Color32 d = finalCol(_secColor ? _secColor : _mainColor, false);
		_particle->setUniformColorStart(m.r / 255.f, m.g / 255.f, m.b / 255.f);
		_particle->setUniformColorEnd(d.r / 255.f, d.g / 255.f, d.b / 255.f);
	}
	// ParticleGameObject::blendModeChanged 0x49ff00: with 146 / 147 the system follows the object's channel blending
	if (_particle && getID() == 2065 && (coldc()._particleUniformColor || coldc()._particleUniformObjColor))
	{
		const bool add = channelBlends(_mainColor) || (_mainColorChannel >= 1005 && _mainColorChannel <= 1007);
		if (_particle->isBlendAdditive() != add) _particle->setBlendAdditive(add);
	}

	// +669 objects: setObjectColor (:165363) calls updateParticleColor whenever the main colour CHANGES; until then the
	// system keeps its claim colours
	if (_particle && _mainColor && particleUsesObjectColor(getID()))
	{
		ax::Color32 pc = getChannelColor(_mainColor);
		if (groupPulsing) pc = applyGroupPulse(pc, true);
		if (_mainHSVEnabled) GameToolbox::applyHSV(_mainHSV, &pc);
		if (pc.r != coldc()._particleTint.r || pc.g != coldc()._particleTint.g || pc.b != coldc()._particleTint.b)
		{
			cold()._particleTint = pc;
			_particle->setStartColor({pc.r / 255.f, pc.g / 255.f, pc.b / 255.f, 1.f});
			_particle->setEndColor({pc.r / 255.f, pc.g / 255.f, pc.b / 255.f, 0.f});
		}
	}

	_gcolInSig = gcolInputSig();
	_gcolEff = _effectOpacityMultipler;
	_gcolArea = _areaFade;
	_gcolGpuA = gcolGpuAlpha;

}

// glue the flattened children to this object's transform (_parentMatrix * childLocal); no-op before stream-in
void GameObject::syncFlatChildren()
{
	for (size_t i = 0; i < _flatChildren.size(); i++)
	{
		_flatChildren[i]->setNodeToParentTransform(_parentMatrix * _flatChildLocal[i]);
		// setNodeToParentTransform doesn't set the _dirty flag the batch node checks
		markSpriteBatchDirty(_flatChildren[i]);
	}
}

void GameObject::prepareForBatch()
{
	if (_streamInit)
		return;
	_streamInit = true;
	_parentMatrix = getNodeToParentTransform();   // (lazy transform: make sure it is current before re-posing)

	// triggers are invisible in play: their editor glyphs stay nested so they inherit _visible
	if (_isTrigger)
		return;

	// Detach top-level children into _objectLayer sprites (localZOrder assigned in reattachFlatChildren). Nested
	// grandchildren are flattened too when the flat order reproduces the tree order.
	auto zAccOf = [&](size_t i) { return i < _childSpritesZAccum.size() ? _childSpritesZAccum[i] : (int)_childSprites[i]->getLocalZOrder(); };
	auto kindOf = [&](size_t i) -> int16_t { return (i + 1) < _childSpritesChannel.size() ? _childSpritesChannel[i + 1] : 404; };
	std::vector<int> topOf(_childSprites.size(), -1);   // (the top-level part index each nested part sits under)
	bool nestOk = true;
	bool anyNested = false;
	for (size_t i = 0; i < _childSprites.size() && nestOk; i++)
	{
		ax::Node* p = _childSprites[i]->getParent();
		if (p == this) continue;
		anyNested = true;
		// a plain sprite chain up to a top-level part
		while (p && p->getParent() != this) p = p->getParent();
		const auto it = p ? std::find(_childSprites.begin(), _childSprites.end(), p) : _childSprites.end();
		if (it == _childSprites.end()) { nestOk = false; break; }
		topOf[i] = (int)(it - _childSprites.begin());
	}
	if (anyNested && nestOk)
		for (size_t i = 0; i < _childSprites.size() && nestOk; i++)
		{
			if (topOf[i] < 0) continue;
			const size_t t = (size_t)topOf[i];
			const int a = std::min(zAccOf(i), zAccOf(t)), b = std::max(zAccOf(i), zAccOf(t));
			// (the object's own sprite is a part at accumulated z 0)
			if (a <= 0 && 0 <= b) nestOk = false;
			for (size_t j = 0; j < _childSprites.size() && nestOk; j++)
			{
				if (j == i || j == t || (topOf[j] >= 0 && (size_t)topOf[j] == t)) continue;
				if (zAccOf(j) >= a && zAccOf(j) <= b) nestOk = false;
			}
			// (the subtree must be direct children of the top part for z order to equal tree order)
			if (_childSprites[i]->getParent() != _childSprites[t]) nestOk = false;
		}
	const bool flattenNested = anyNested && nestOk;
	for (size_t i = 0; i < _childSprites.size(); i++)
	{
		ax::Sprite* c = _childSprites[i];
		const bool top = c->getParent() == this;
		if (!top && !(flattenNested && topOf[i] >= 0))  // only split off top-level children (and, see above, nested ones)
			continue;
		// kind of this child (0 base / 1 detail / 2 black / 404 none) — index i+1 because [0] is the object
		int16_t kind = top ? kindOf(i) : kindOf((size_t)topOf[i]);
		int zAcc = zAccOf(i);
		// child-local -> object-local (its own pos/scale/rot/anchor; a nested part: through its parent's)
		ax::Mat4 childLocal = top ? c->getNodeToParentTransform() : _childSprites[(size_t)topOf[i]]->getNodeToParentTransform() * c->getNodeToParentTransform();
		if (!top)
		{
			// (its parent's object-local transform as it was before that parent left the subtree)
			for (size_t k = 0; k < _flatChildren.size(); k++)
				if (_flatChildren[k] == _childSprites[(size_t)topOf[i]]) childLocal = _flatChildLocal[k] * c->getNodeToParentTransform();
		}
		AX_SAFE_RETAIN(c);                             // standalone baseline retain (mirrors the object's own creation retain)
		c->removeFromParentAndCleanup(true);           // leave the object's subtree
		c->setNodeToParentTransform(_parentMatrix * childLocal);  // rebuild full transform in scene-graph order (parent * child)
		_flatChildren.push_back(c);
		_flatChildLocal.push_back(childLocal);
		_flatChildKind.push_back(kind);
		_flatChildZAccum.push_back(zAcc);
	}
}

// effective "blending" of a sub-sprite from its own channel (gdclone object.rs:380)
int GameObject::glowColorMode(ax::Color32& locked)
{
	if (gdLockedGlowColor(getID(), locked)) return 3;
	return gdCustomGlowMode(getID());
}

int GameObject::gdParentModeForId(int id)
{
	// GameObject::getParentMode (:168337) as GD returns it after customSetup (+908 / +656 overrides): GDParentModes.h is
	// dumped from the game for every id up to 4539
	if (id >= 1 && id <= 4539)
	{
		const uint16_t* end = kGDParentModeIds + kGDParentModeCount;
		const uint16_t* it = std::lower_bound(kGDParentModeIds, end, (uint16_t)id);
		return (it != end && *it == id) ? kGDParentModes[it - kGDParentModeIds] : 0;
	}
	// the decompiled id table (newer ids only)
	if (id <= 2770)
	{
		if (id >= 2708) return 1;
		if (id <= 1858)
		{
			if (id >= 1844) return 3;
			if (id <= 1328)
			{
				if (id >= 1327) return 3;
				if (id <= 921)
				{
					if (id < 920)
					{
						if (id == 914) return 2;
						if (id == 918) return 3;
						return id == 142 ? 1 : 0;
					}
					return 3;
				}
				return (unsigned)(id - 923) <= 1 ? 3 : 0;
			}
			if (id == 1614) return 3;
			if (id < 1614) return id == 1329 ? 1 : (id == 1584 ? 3 : 0);
			if (id == 1618 || id == 1816) return 3;
			return id == 1615 ? 4 : 0;
		}
		if (id == 2012) return 3;
		if (id < 2012)
		{
			if (id <= 1928) return id < 1919 ? (id == 1860 ? 3 : 0) : 1;
			if (id < 1936) return 0;
			if (id <= 1939) return 3;
			return id == 1964 ? 1 : 0;
		}
		if (id <= 2700)
		{
			if (id < 2070)
			{
				if (id < 2020) return 0;
				if (id <= 2055) return 3;
				return id == 2063 ? 1 : 0;
			}
			return 6;
		}
		return (unsigned)(id - 2703) > 1 ? 0 : 1;
	}
	if (id > 3097)
	{
		if (id > 3799)
		{
			if (id > 4399) return (unsigned)(id - 4401) > 0x8A ? 0 : 6;
			if (id >= 4000) return 6;
			return id < 3801 ? 0 : 8;
		}
		if (id >= 3700) return 6;
		if (id > 3654) return (unsigned)(id - 3656) > 3 ? 0 : 8;
		if (id < 3646)
		{
			if (id < 3101) return 0;
			if (id >= 3600) return id == 3601 ? 1 : 0;
			return 6;
		}
		return 8;
	}
	if (id >= 3092) return 6;
	if (id > 2897)
	{
		if (id <= 3002)
		{
			if (id >= 3000) return 3;
			return (unsigned)(id - 2927) > 0x47 ? 0 : 1;
		}
		return id < 3034 ? 0 : 1;
	}
	if (id >= 2895) return 1;
	if (id > 2865) return id >= 2867 ? 3 : 0;
	if (id >= 2864) return 3;
	if (id == 2773) return 1;
	if (id < 2773) return 0;
	return id < 2776 ? 0 : 1;
}

int GameObject::gdSpriteZLayer(int kind)
{
	const bool hasColor = std::find(_flatChildKind.begin(), _flatChildKind.end(), 1) != _flatChildKind.end();
	if (!hasColor) return _zLayer;
	const bool mb = kindBlending(0), db = kindBlending(1);
	if (mb == db) return _zLayer;   // addColorSpriteToSelf: the colour sprite rides in the main sprite's batch
	if (kind == 1) return (db && _colorTop) ? _zLayer + 1 : _zLayer;
	return (mb && !db && !_colorTop) ? _zLayer + 1 : _zLayer;
}

bool GameObject::kindBlending(int kind)
{
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl) return false;
	int chId;
	switch (kind)
	{
	case 1: chId = (_secColorChannel != -1) ? _secColorChannel : _mainColorChannel; break;          // detail
	case 2: chId = (_mainColorChannel != -1) ? _mainColorChannel : _secColorChannel; break;          // black: base else detail
	default: chId = _mainColorChannel; break;                                                        // base / none(404)
	}
	if (chId >= 1005 && chId <= 1007) return true;   // GameObject::shouldBlendColor: P1 / P2 / LBG always blend
	auto it = bgl->_colorChannels.find(chId);
	return it != bgl->_colorChannels.end() && it->second._blending;
}

// GameObject::shouldBlendColor (updateBlendMode :168560): channels 1005-1007 ALWAYS blend, whatever their own flag.
// The channel's address is looked up once a frame (unordered_map nodes never move).
static const SpriteColor* frameChannel(BaseGameLayer* bgl, int id)
{
	struct Slot { int id; const SpriteColor* p; };
	static Slot s_slots[4] = {{1005, nullptr}, {1006, nullptr}, {1007, nullptr}, {1010, nullptr}};
	static BaseGameLayer* s_bgl = nullptr;
	static unsigned int s_frame = ~0u;
	static size_t s_size = 0;
	const unsigned int frame = ax::Director::getInstance()->getTotalFrames();
	if (s_bgl != bgl || s_frame != frame || s_size != bgl->_colorChannels.size())
	{
		s_bgl = bgl;
		s_frame = frame;
		s_size = bgl->_colorChannels.size();
		for (Slot& sl : s_slots)
		{
			auto it = bgl->_colorChannels.find(sl.id);
			sl.p = it != bgl->_colorChannels.end() ? &it->second : nullptr;
		}
	}
	for (const Slot& sl : s_slots)
		if (sl.id == id) return sl.p;
	return nullptr;
}

bool GameObject::channelBlends(const SpriteColor* col)
{
	if (!col) return false;
	if (col->_blending) return true;
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl) return false;
	return col == frameChannel(bgl, 1005) || col == frameChannel(bgl, 1006) || col == frameChannel(bgl, 1007);
}

void GameObject::reattachFlatChildren()
{
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl)
		return;
	// (re-glued now if they were left behind while out of the layer - flushXform)
	if (_partsStale)
	{
		_partsStale = false;
		const bool was = _xformDirty;
		_xformDirty = true;
		flushXform();
		_xformDirty = was;
	}
	// each flattened child gets its packed localZOrder and joins _objectLayer, recomputed every stream-in so a blend flip
	// is picked up (one object's sub-sprites may land on different layers)
	for (size_t j = 0; j < _flatChildren.size(); j++)
	{
		ax::Sprite* c = _flatChildren[j];
		if (c->getParent())  // defensive: only (re)add a fully detached child, never reparent
			continue;
		const int key = BaseGameLayer::packLocalZ(gdSpriteZLayer(_flatChildKind[j]), kindBlending(_flatChildKind[j]), _zOrder, 0, gdParentMode());
		bgl->layerFor(this)->addChild(c, key);
		applyFlatKey(c, key, _flatChildZAccum[j]);
		AX_SAFE_RELEASE(c);  // node now owns it; drop the cull/baseline retain
	}
}

// PlayLayer::updateVisibility (2.2091 0x50e588-0x50e7fc): an object whose main (+0x294) / detail (+0x298) channel flipped blending runs
// addMainSpriteToParent(0) (0x298e20) + addColorSpriteToParent(0) (0x299030): a sprite not in its new batch (parentForZLayer) moves there, last among its z; black parts follow.
bool GameObject::reparentForBlend(uint32_t seq)
{
	if (!getParent()) return false;
	// (gdSpriteZLayer / kindBlending with the channel lookups done once for the object)
	const bool hasColor = std::find(_flatChildKind.begin(), _flatChildKind.end(), 1) != _flatChildKind.end();
	const bool mb = kindBlending(0), db = kindBlending(1), bb = kindBlending(2);
	const int mode = gdParentMode();
	auto keyFor = [&](int kind) {
		const bool b = kind == 1 ? db : kind == 2 ? bb : mb;
		int zl = _zLayer;
		if (hasColor && mb != db)
			zl = kind == 1 ? ((db && _colorTop) ? _zLayer + 1 : _zLayer) : ((mb && !db && !_colorTop) ? _zLayer + 1 : _zLayer);
		return BaseGameLayer::packLocalZ(zl, b, _zOrder, 0, mode);
	};
	const int mainKey = keyFor(_childSpritesChannel.empty() ? 0 : _childSpritesChannel[0]);
	const bool mainMoves = mainKey != getLocalZOrder();
	bool any = false;
	if (mainMoves)
	{
		_flatSeq = seq & 0x7fffff;
		applyFlatKey(this, mainKey, 0);
		any = true;
	}
	for (size_t j = 0; j < _flatChildren.size(); j++)
	{
		ax::Sprite* c = _flatChildren[j];
		if (!c->getParent()) continue;
		const int key = keyFor(_flatChildKind[j]);
		if (key == c->getLocalZOrder() && !(mainMoves && key == mainKey)) continue;
		const uint32_t keep = _flatSeq;
		_flatSeq = seq & 0x7fffff;
		applyFlatKey(c, key, _flatChildZAccum[j]);
		if (!mainMoves) _flatSeq = keep;
		any = true;
	}
	return any;
}

bool GameObject::planBlendReparent(BlendPlan& p)
{
	p.any = false;
	p.mainMoves = false;
	p.n = 0;
	if (!getParent()) return true;
	if (_flatChildren.size() > (size_t)BlendPlan::kMax) return false;
	// (reparentForBlend's expressions)
	const bool hasColor = std::find(_flatChildKind.begin(), _flatChildKind.end(), 1) != _flatChildKind.end();
	const bool mb = kindBlending(0), db = kindBlending(1), bb = kindBlending(2);
	const int mode = gdParentMode();
	auto keyFor = [&](int kind) {
		const bool b = kind == 1 ? db : kind == 2 ? bb : mb;
		int zl = _zLayer;
		if (hasColor && mb != db)
			zl = kind == 1 ? ((db && _colorTop) ? _zLayer + 1 : _zLayer) : ((mb && !db && !_colorTop) ? _zLayer + 1 : _zLayer);
		return BaseGameLayer::packLocalZ(zl, b, _zOrder, 0, mode);
	};
	p.mainKey = keyFor(_childSpritesChannel.empty() ? 0 : _childSpritesChannel[0]);
	// (fast flips: the z the layer draws a pinned sprite at - s_logicalZ - else the node's)
	auto zNow = [](const ax::Sprite* n) { return s_logicalZ ? s_logicalZ(n) : n->getLocalZOrder(); };
	p.mainMoves = p.mainKey != zNow(this);
	p.any = p.mainMoves;
	p.n = (uint8_t)_flatChildren.size();
	for (size_t j = 0; j < _flatChildren.size(); j++)
	{
		ax::Sprite* c = _flatChildren[j];
		p.moves[j] = false;
		if (!c->getParent()) continue;
		const int key = keyFor(_flatChildKind[j]);
		p.key[j] = key;
		if (key == zNow(c) && !(p.mainMoves && key == p.mainKey)) continue;
		p.moves[j] = true;
		p.any = true;
	}
	return true;
}

void GameObject::applyBlendReparent(const BlendPlan& p, uint32_t seq)
{
	if (p.mainMoves)
	{
		_flatSeq = seq & 0x7fffff;
		applyFlatKey(this, p.mainKey, 0);
	}
	for (size_t j = 0; j < p.n; j++)
	{
		if (!p.moves[j]) continue;
		const uint32_t keep = _flatSeq;
		_flatSeq = seq & 0x7fffff;
		applyFlatKey(_flatChildren[j], p.key[j], _flatChildZAccum[j]);
		if (!p.mainMoves) _flatSeq = keep;
	}
}

// child z goes into the order of arrival, not the local z (GD: the child is inside its parent's batch slot)
void GameObject::applyFlatKey(ax::Node* n, int localZ, int childZAccum)
{
	const int c = std::clamp(childZAccum + 256, 0, 511);
	n->setLocalZOrderAndArrival(localZ, (_flatSeq << 9) | (uint32_t)c);
}

void GameObject::detachFlatChildrenFromNode()
{
	for (ax::Sprite* c : _flatChildren)
	{
		if (c->getParent() != nullptr)
		{
			AX_SAFE_RETAIN(c);                      // keep alive while culled (mirrors the object's retain on removal)
			c->getParent()->removeChild(c, true);   // remove via getParent(), never a re-derived node
		}
	}
}

GameObject* GameObject::createEditorIcon(int id)
{
	// AnimatedGameObject init (2.2091 0x6447d9): draws nothing itself, content size per id; the monster's parts are the
	// GDBeastSprite
	if (GDBeastSprite::isBeastID(id))
	{
		GameObject* obj = GameObject::create("square_01_001", "");
		if (!obj) return nullptr;
		obj->setStretchEnabled(false);
		obj->setActive(true);
		obj->setID(id);
		const ax::Size cs = id == 918 ? ax::Size(48.f, 48.f) : id == 919 ? ax::Size(25.f, 6.f) : id == 1328 ? ax::Size(8.f, 15.f)
						  : (id == 1327 || id == 1584 || id == 2012) ? ax::Size(8.f, 8.f) : ax::Size(10.f, 10.f);
		ax::Rect zr = obj->getTextureRect();
		zr.size = ax::Size(0.f, 0.f);
		obj->Sprite::setTextureRect(zr, obj->isTextureRectRotated(), cs);
		obj->setContentSize(cs);
		obj->setColor(ax::Color32(255, 255, 255, 255));
		if (auto* b = GDBeastSprite::create(id))
		{
			b->showStatic();
			b->setPosition(ax::Vec2(cs.width * 0.5f, cs.height * 0.5f));
			obj->addChild(b);
			obj->_beast = b;
		}
		return obj;
	}
	const bool trigger = isTriggerObject(id);
	const char* gdFrame = gdFrameForKey(id);   // the editor's frame is ObjectToolbox's
	if (!gdFrame && !trigger) return nullptr;
	std::string frame = gdFrame ? std::string(gdFrame, std::strlen(gdFrame) - 4) : "edit_eTintCol01Btn_001";
	const bool editorFrame = frame.rfind("edit_", 0) == 0;
	if (!ax::SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}.png", frame)))
	{
		if (!(trigger || editorFrame)) return nullptr;
		frame = "edit_eTintCol01Btn_001";
	}
	GameObject* obj = (trigger || editorFrame) ? static_cast<GameObject*>(EffectGameObject::create(frame)) : GameObject::create(frame, "");
	if (!obj) return nullptr;
	obj->setStretchEnabled(false);
	obj->setActive(true);
	obj->setID(id);
	obj->customSetup();
	// the particle emitters' glyph: zeroed for play, but GD draws it in the editor
	if ((id == 1586 || id == 1700 || id == 2065) && obj->_suppressBaseDraw)
	{
		obj->_suppressBaseDraw = false;
		ax::Rect r = obj->getTextureRect();
		r.size = obj->_rootTexSize;
		obj->Sprite::setTextureRect(r, obj->isTextureRectRotated(), obj->getContentSize());
	}
	obj->setColor(ax::Color32(255, 255, 255, 255));
	for (size_t i = 0; i < obj->_childSprites.size(); i++)
	{
		ax::Sprite* c = obj->_childSprites[i];
		if (!c) continue;
		// (_childSpritesChannel[0] is the root: child i's kind is at i + 1 - 0 base / 1 detail / 2 black)
		const int kind = i + 1 < obj->_childSpritesChannel.size() ? obj->_childSpritesChannel[i + 1] : 0;
		c->setColor(kind == 1 ? ax::Color32(200, 200, 255, 255) : kind == 2 ? ax::Color32(0, 0, 0, 255) : ax::Color32(255, 255, 255, 255));
	}
	return obj;
}

void GameObject::removeFromGameLayer()
{
	BaseGameLayer::wakeObject(this);
	setActive(false);

	if (_streamInit)
	{
		// the flattened children are detached reversibly (removeFromGameLayer is only for group toggle-off / editor section cull)
		detachFlatChildrenFromNode();
	}
	else
	{
		for (auto sprite : _childSprites)
		{
			if (sprite->getBlendFunc() != getBlendFunc())
			{
				AX_SAFE_RETAIN(sprite);
				sprite->removeFromParentAndCleanup(true);
				/*addChild(sprite);
				AX_SAFE_RELEASE(sprite);*/
			}
		}
	}

	AX_SAFE_RETAIN(this);
	if (_particle)
	{
		AX_SAFE_RETAIN(_particle);
		_particle->removeFromParentAndCleanup(false);   // cleanup would unschedule its update for good (frozen on re-add)
	}
	if (_glowSprite)
	{
		AX_SAFE_RETAIN(_glowSprite);
		_glowSprite->removeFromParentAndCleanup(true);
	}

	removeFromParentAndCleanup(true);
}

// EnhancedGameObject::activatedByPlayer (2.2081 0x1a4a90): the per-player flag only when !canMultiActivate (key 99)
void GameObject::gdActivatedByPlayer(PlayerObject* player)
{
	auto bgl = PlayLayer::getInstance();
	if (!bgl) return;
	if (!canMultiActivate(bgl->_platformerLevel))
		player == bgl->_player1 ? _hasBeenActivatedP1 = true : _hasBeenActivatedP2 = true;
}

void GameObject::triggerActivated(PlayerObject* player)
{
    auto bgl = PlayLayer::getInstance();
	gdActivatedByPlayer(player);

	// Event Link (3604): an orb raises OrbActivated (8) then its own event, a pad its own then PadActivated (9)
	if (!_isTrigger)
	{
		const int t = (int)getGameObjectType();
		const int ev = BaseGameLayer::objectTypeToGameEvent(t);
		if (isRingObject()) bgl->gameEvent(8);
		if (ev) bgl->gameEvent(ev);
		if (t == 8 || t == 9 || t == 10 || t == 34 || t == 44) bgl->gameEvent(9);
	}

	// An activated orb's visuals: (1) the sprite's scale pop (playTriggerEffect); (2) RingObject::powerOnObject's outline ring;
	// (3) the player-side burst (PlayerObject::ringJump :160027), coloured per orb type.
	ax::Color32 burst;
	switch (getGameObjectType())
	{
	case kGameObjectTypeYellowJumpRing:  burst = {255, 200, 0}; break;
	case kGameObjectTypePinkJumpRing:    burst = {255, 0, 255}; break;
	case kGameObjectTypeGravityRing:     burst = {0, 255, 255}; break;  // blue (84): cyan
	case kGameObjectTypeGreenRing:
	case kGameObjectTypeDashRing:        burst = {0, 255, 0};   break;  // green + green dash
	case kGameObjectTypeGravityDashRing: burst = {255, 0, 255}; break;  // magenta
	case kGameObjectTypeRedJumpRing:     burst = {255, 100, 0}; break;  // orange-red
	case kGameObjectTypeSpiderOrb:       burst = {255, 50, 255}; break; // magenta (:159995)
	case kGameObjectTypeTeleportOrb:     burst = {255, 200, 0}; break;  // type 46 -> LABEL_175 default
	case kGameObjectTypeDropRing:                                       // black orb: channel 1007
		burst = bgl->_colorChannels.contains(1007) ? bgl->_colorChannels[1007].shown()
												   : ax::Color32{255, 255, 255};
		break;
	case kGameObjectTypeCustomRing:      burst = getColor();    break;  // the object's own colour
	default:
		return;  // not an orb — no activation visuals
	}

	playRingScaleEffect();   // (1) the orb-sprite scale pop

	// (2) the outline ring comes from the touch path (ringPowerOn), not here
	_ringPoweredOn = false;

	// key 116 (Hide Effects, byte900) also suppresses the burst (ringJump gate `|| v7` :159948).
	if (_noEffects) return;

	// (3) the burst: 35/42 -> 5 over 0.35s, fadeInOut (ringJump :160032); followObject a3=1 = position snapshot only
	burst.a = 255;
	float from = (getGameObjectType() == kGameObjectTypeRedJumpRing) ? 42.f : 35.f;
	if (auto bw = CircleWave::create(0.35f, burst, from, 5.f, true, true))
	{
		bw->setPosition(getPosition());
		bgl->objectLayer()->addChild(bw, BaseGameLayer::kTrailLocalZ);
	}
}

// EffectGameObject::playTriggerEffect (:308579): up ScaleTo(0.15, min(|scale|/start + 0.7, 1.7) x start) ExpOut (1594:
// +1.1, cap 2.1), down ScaleTo(0.25, 0.4 x start) EaseInOut 2 (1.0 with key 372); the end clears _ringTriggerScaling.
void GameObject::playRingScaleEffect()
{
	// playTriggerEffect (2.209 0x6439c0) gates: 3643 never; 1594 unless gv 0141; other orbs unless gv 0140
	if (getID() == 3643) return;
	if (GameManager::getInstance()->getGameVariable(getID() == 1594 ? "0141" : "0140")) return;
	_ringTriggerScaling = true;
	stopActionByTag(kRingScaleTag);

	float absStartX = std::fabs(_startScale.x); if (absStartX < 1e-6f) absStartX = 1.f;
	float absStartY = std::fabs(_startScale.y); if (absStartY < 1e-6f) absStartY = 1.f;
	float sgnX = (_startScale.x < 0.f) ? -1.f : 1.f;
	float sgnY = (_startScale.y < 0.f) ? -1.f : 1.f;

	bool custom = getGameObjectType() == kGameObjectTypeCustomRing;
	float up = std::fabs(getScaleX()) / absStartX + (custom ? 1.1f : 0.7f);
	float cap = custom ? 2.1f : 1.7f;
	if (up > cap) up = cap;
	// byte825 (key 372, No Audio Scale): pop-down target is 1.0 × startScale, not 0.4.
	float down = _noAudioScale ? 1.0f : 0.4f;

	// GD pops the sprite, colour sprite and glow, never the particle (our setScaleX forwards to the glow)
	auto popUp   = EaseExponentialOut::create(
		ScaleTo::create(0.15f, absStartX * up * sgnX, absStartY * up * sgnY));
	auto popDown = EaseInOut::create(
		ScaleTo::create(0.25f, absStartX * down * sgnX, absStartY * down * sgnY), 2.0f);
	auto finished = CallFunc::create([this] { _ringTriggerScaling = false; });  // GD triggerEffectFinished
	auto seq = Sequence::create(popUp, popDown, finished, nullptr);
	seq->setTag(kRingScaleTag);
	runAction(seq);

}

bool GameObject::hasBeenActivatedByPlayer(PlayerObject* player)
{
	auto bgl = PlayLayer::getInstance();
	return player == bgl->_player1 ? _hasBeenActivatedP1 : _hasBeenActivatedP2;
}

// GameObject::playShineEffect (:167877): the portal flash - front + back "portalshine_NN" (speed portals: one
// "boost_NN_shine" + a CCCircleWave), ADDITIVE, FadeIn(0.05) -> FadeOut(0.4) -> remove. Skipped with key 116.
void GameObject::playShineEffect()
{
	// (:167959 isVisible: a key-135 "Hide" object is drawn at opacity 0 here, so test the flag)
	if (_noEffects || !isVisible() || _isHide || !getParent()) return;
	// 2.2081 playShineEffect (0x1993b0): a portal at opacity 0 never flashes
	if (getOpacity() == 0) return;
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl || !bgl->objectLayer()) return;

	const char* front = nullptr;
	const char* back = nullptr;
	int boost = 0;   // speed portal 1..5
	switch (getID())
	{
	case 10: case 11: case 2926:
		front = "portalshine_01_front_001.png"; back = "portalshine_01_back_001.png"; break;
	case 12: case 13: case 47: case 111: case 660: case 745: case 1331: case 1933:
		front = "portalshine_02_front_001.png"; back = "portalshine_02_back_001.png"; break;
	case 45: case 46:
		front = "portalshine_03_front_001.png"; back = "portalshine_03_back_001.png"; break;
	case 99: case 101:
		front = "portalshine_04_front_001.png"; back = "portalshine_04_back_001.png"; break;
	case 286: case 287:
		front = "portalshine_05_front_001.png"; back = "portalshine_05_back_001.png"; break;
	case 747: case 749: case 2064: case 2902:
		front = "portalshine_06_front_001.png"; back = "portalshine_06_back_001.png"; break;
	case 200: boost = 1; front = "boost_01_shine_001.png"; break;
	case 201: boost = 2; front = "boost_02_shine_001.png"; break;
	case 202: boost = 3; front = "boost_03_shine_001.png"; break;
	case 203: boost = 4; front = "boost_04_shine_001.png"; break;
	case 1334: boost = 5; front = "boost_05_shine_001.png"; break;
	default: return;
	}

	// the portal's own bucket in the flat packed sort (its GD batch layer)
	const int objKind = _childSpritesChannel.empty() ? 0 : _childSpritesChannel[0];
	const int batchZ = BaseGameLayer::gdBatchZ(_zLayer, kindBlending(objKind), gdParentMode());
	const int frontZ = BaseGameLayer::packGdZ(batchZ + 1, -262144, 0);   // GD layer z + 1
	const int belowZ = BaseGameLayer::packGdZ(batchZ - 1, 262143, 0);    // GD layer z - 1

	auto cache = ax::SpriteFrameCache::getInstance();
	auto spawn = [&](const char* frame, int z) {
		if (!frame || !cache->getSpriteFrameByName(frame)) return;
		auto spr = ax::Sprite::createWithSpriteFrameName(frame);
		if (!spr) return;
		spr->setStretchEnabled(false);
		bgl->objectLayer()->addChild(spr, z);
		spr->setPosition(getPosition());
		spr->setRotation(getRotation());
		spr->setScaleX(getScaleX());   // flips are folded into the sign of the scale here
		spr->setScaleY(getScaleY());
		spr->setOpacity(0);
		spr->setBlendFunc(ax::BlendFunc::ADDITIVE);
		GameObject* self = this;
		spr->schedule([spr, keep = ax::RefPtr<GameObject>(self)](float) { spr->setPosition(keep->getPosition()); }, "shineFollow");   // followSprite (the object retained while followed)
		spr->runAction(ax::Sequence::create(ax::FadeIn::create(0.05f), ax::FadeOut::create(0.4f),
			ax::CallFunc::create([spr]() { spr->unschedule("shineFollow"); }), ax::RemoveSelf::create(), nullptr));
	};
	spawn(front, frontZ);
	spawn(back, BaseGameLayer::kShineBackLocalZ);
	// :168092: the guide disc (child tag 91) gets "portal_extra_shine_001.png" as a child (z 1) at its centre, no follow
	{
		ax::Node* disc = nullptr;
		for (ax::Sprite* c : _flatChildren) if (c && c->getTag() == 91) { disc = c; break; }
		if (!disc) disc = getChildByTag(91);
		if (disc && cache->getSpriteFrameByName("portal_extra_shine_001.png"))
			if (auto spr = ax::Sprite::createWithSpriteFrameName("portal_extra_shine_001.png"))
			{
				spr->setStretchEnabled(false);
				spr->setPosition(disc->getContentSize() * 0.5f);
				disc->addChild(spr, 1);
				spr->setOpacity(0);
				spr->setBlendFunc(ax::BlendFunc::ADDITIVE);
				spr->runAction(ax::Sequence::create(ax::FadeIn::create(0.05f), ax::FadeOut::create(0.4f), ax::RemoveSelf::create(), nullptr));
			}
	}

	if (boost)
	{
		// speed portals (:168200): CCCircleWave 5 -> R over 0.3s, eased out, outline width 6, following, one z below its layer
		float r1 = 70.f;
		ax::Color32 c{0, 150, 255, 255};                              // 201 (default)
		switch (boost)
		{
		case 1: r1 = 60.f; c = {255, 255, 0, 255}; break;             // 200
		case 2: r1 = 65.f; c = {0, 150, 255, 255}; break;             // 201
		case 3: r1 = 70.f; c = {0, 255, 150, 255}; break;             // 202
		case 4: r1 = 80.f; c = {255, 0, 255, 255}; break;             // 203
		case 5: r1 = 90.f; c = {255, 50, 50, 255}; break;             // 1334
		}
		// the 4-argument CCCircleWave::create (:60074) = easeOut true: CCEaseOut(rate 2) = sqrt(t)
		if (auto cw = CircleWave::create(0.3f, c, 5.f, r1, false, false, 6.f, true))
		{
			cw->setPosition(getPosition());
			cw->followNode(this);
			bgl->objectLayer()->addChild(cw, belowZ);
		}
	}
}

// RingObject::powerOnObject (:306767), from playerTouchedRing on every tick of overlap: the white outline (spawnCircle
// :306710) only on the unpowered -> powered transition; powerOffUntouchedRings powers it off again.
void GameObject::ringPowerOn(int tick)
{
	const bool wasOn = _ringPoweredOn;
	_ringPoweredOn = true;
	_ringPowerStamp = tick;
	// powerOnObject :306779 (2.2081 0x4a1d10 also: GameManager +0x2ba, the editor)
	if (wasOn || _noEffects || GameManager::getInstance()->_performanceMode || GameManager::getInstance()->m_editorEnabled) return;
	auto bgl = BaseGameLayer::getInstance();
	if (!bgl || !bgl->objectLayer()) return;
	if (auto cw = CircleWave::create(0.25f, ax::Color32{255, 255, 255, 255}, 5.f, 55.f, false, false, 2.f))
	{
		cw->setPosition(getPosition());
		cw->followNode(this);
		bgl->objectLayer()->addChild(cw, BaseGameLayer::kTrailLocalZ);
	}
}

void GameObject::slopeTriangle(ax::Vec2& a, ax::Vec2& b, ax::Vec2& c)
{
	// gdclone's canonical slope through this object's transform, each corner snapped to the world bounding box's
	// (a/b = surface ends, c = solid corner)
	ax::Rect r = getOuterBounds();
	float mnX = r.origin.x, mxX = r.origin.x + r.size.width;
	float mnY = r.origin.y, mxY = r.origin.y + r.size.height;
	float sx = getScaleX(), sy = getScaleY();
	int r90 = ((int)lroundf(getRotation() / 90.f)) % 4;
	if (r90 < 0) r90 += 4;
	auto corner = [&](float ux, float uy) -> ax::Vec2 {
		if (sx < 0.f) ux = -ux;
		if (sy < 0.f) uy = -uy;
		for (int i = 0; i < r90; i++) { float nx = uy, ny = -ux; ux = nx; uy = ny; }  // 90° clockwise (cocos +rot)
		return ax::Vec2(ux < 0.f ? mnX : mxX, uy < 0.f ? mnY : mxY);
	};
	ax::Vec2 p = corner(-1.f, -1.f);  // canonical surface end 1
	ax::Vec2 q = corner( 1.f,  1.f);  // canonical surface end 2
	c = corner(1.f, -1.f);            // canonical solid right-angle corner
	if (p.x <= q.x) { a = p; b = q; } else { a = q; b = p; }  // a = left end, b = right end
}

float GameObject::getSlopeAngle()
{
	ax::Vec2 a, b, c;
	slopeTriangle(a, b, c);
	return atan2f(b.y - a.y, b.x - a.x);  // signed; a is the left end
}

// GameObject::determineSlopeDirection (IDA :168707) / slopeYPos (IDA :170539): the ramp line through the rect's
// corners, extended past it; a spike slope's surface is 4 units inside its rect.
float GameObject::gdSlopeYPos(float x)
{
	const ax::Rect r = gdObjectRect();
	const float ratio = r.size.height / r.size.width;
	float y;
	if (x <= r.getMinX())
	{
		const float d = (r.getMinX() - x) * ratio;
		y = _slopeUphill ? (r.getMinY() - d) : (r.getMaxY() + d);
	}
	else
	{
		const float d = (x - r.getMaxX()) * ratio;
		y = _slopeUphill ? (r.getMaxY() + d) : (r.getMinY() - d);
	}
	if (_slopeIsHazard) y += gdSlopeFloorTop() ? -4.f : 4.f;
	return y;
}

// GameObject::slopeYPos(CCRect) (IDA :170601): the ramp height at the rect's edge nearest the slope.
float GameObject::gdSlopeYPos(const ax::Rect& r)
{
	const bool top = gdSlopeFloorTop();
	float x;
	if (_slopeUphill) x = top ? r.getMaxX() : r.getMinX();
	else x = top ? r.getMinX() : r.getMaxX();
	return gdSlopeYPos(x);
}

// GameObject::getSlopeAngle (IDA :168841)
float GameObject::gdSlopeAngle()
{
	const ax::Rect r = gdObjectRect();
	return std::atan(r.size.height / r.size.width);
}

// GameObject::getObjectRect(w, h) (IDA :170812): the factors scale the unrotated size, rotated after about the centre
bool GameObject::s_objectRectHooked = false;

namespace
{
#include "GDPixelScale.inc"
}

// GameObject::customSetup (0x190e20) / EnhancedGameObject::customSetup (0x1a4f70) call setupPixelScale for these ids
static bool gdHasPixelScale(int id)
{
	return (id >= 2070 && id <= 2700) || (id >= 3092 && id <= 3097) || (id >= 3101 && id <= 3599) || (id >= 3700 && id <= 3799) ||
		   (id >= 4000 && id <= 4399);
}

ax::Vec2 GameObject::gdPixelScale() const
{
	float sx = 1.f, sy = 1.f;
	int zDelta = 0;
	const int id = const_cast<GameObject*>(this)->getID();
	if (gdHasPixelScale(id)) gdSetupPixelScale(id, sx, sy, zDelta);
	return {sx, sy};
}

ax::Rect GameObject::getObjectRect(float w, float h)
{
	if (auto player = dynamic_cast<PlayerObject*>(this)) return player->gdRect(w, h);
	return gdObjectRectScaled(w, h);
}

ax::Rect GameObject::gdObjectRectScaled(float wScale, float hScale)
{
	const ax::Rect r = gdObjectRect();
	const float cx = r.origin.x + r.size.width * 0.5f, cy = r.origin.y + r.size.height * 0.5f;
	float w, h;
	if (_gdW > 0.f && _gdH > 0.f)
	{
		const float bw = _gdW * std::fabs(gdScaleX()) * wScale;
		const float bh = _gdH * std::fabs(gdScaleY()) * hScale;
		const double a = static_cast<double>(_rotOv.on ? _rotOv.rotation : getRotation()) * 3.14159265358979323846 / 180.0;
		const double c = std::fabs(std::cos(a)), sn = std::fabs(std::sin(a));
		w = static_cast<float>(bw * c + bh * sn);
		h = static_cast<float>(bw * sn + bh * c);
	}
	else
	{
		w = r.size.width * wScale;
		h = r.size.height * hScale;
	}
	return ax::Rect(cx - w * 0.5f, cy - h * 0.5f, w, h);
}

void GameObject::determineSlopeDirection() { determineSlopeDirection(getRotation()); }

void GameObject::determineSlopeDirection(float rotation)
{
	const bool flipX = gdScaleX() < 0.f, flipY = gdScaleY() < 0.f;
	const int rot = (int)rotation % 360;
	const bool r180 = std::abs(rot) == 180;
	const bool r90 = rot == 90 || rot == -270;
	const bool r270 = rot == 270 || rot == -90;
	const bool r0 = rot == 0;
	_slopeUphill = false;
	auto set = [&](bool up, int dir) { _slopeUphill = up; _slopeDirection = dir; };
	if (flipX)
	{
		if (flipY)
		{
			if (r180) set(true, 0);
			else if (r0) set(true, 3);
			else if (r270) set(false, 4);
			else if (r90) set(false, 5);
		}
		else
		{
			if (r180) set(false, 1);
			else if (r0) set(false, 2);
			else if (r90) set(true, 6);
			else if (r270) set(true, 7);
		}
	}
	else if (!flipY)
	{
		if (r0) set(true, 0);
		else if (r180) set(true, 3);
		else if (r90) set(false, 4);
		else if (r270) set(false, 5);
	}
	else
	{
		if (r0) set(false, 1);
		else if (r180) set(false, 2);
		else if (r270) set(true, 6);
		else if (r90) set(true, 7);
	}
	const int id = getID();
	_slopeIsHazard = id == 363 || id == 364 || id == 366 || id == 367 || id == 1717 || id == 1718 || id == 1723 || id == 1724;
}

bool GameObject::slopeSolidBelow()
{
	// is the solid corner below the surface line (a floor slope vs a ceiling slope)?
	ax::Vec2 a, b, c;
	slopeTriangle(a, b, c);
	if (b.x <= a.x) return c.y < (a.y + b.y) * 0.5f;
	float lineY = a.y + (c.x - a.x) / (b.x - a.x) * (b.y - a.y);
	return c.y < lineY;
}

const nlohmann::json& GameObject::objectJson()
{
	static nlohmann::json j = [] {
		auto* fu = FileUtils::getInstance();
		const std::string s = fu->getStringFromFile("Custom/object.json");
		try
		{
			return nlohmann::json::parse(s);
		}
		catch (const std::exception& e)
		{
			// (a parse failure says which file it read: written next to the save, then rethrown)
			std::ofstream f(fu->getWritablePath() + "objectjson_error.txt", std::ios::trunc);
			f << e.what() << "\npath " << fu->fullPathForFilename("Custom/object.json") << "\nsize " << s.size() << "\nhead "
			  << s.substr(0, 200) << std::endl;
			throw;
		}
	}();
	return j;
}

// GameObject::isTrigger (:173416), branch for branch: don't "tidy" the ranges into a list
bool GameObject::isTrigger(int id)
{
	if (id >= 1936)
	{
		if (id > 3024)
		{
			if (id >= 3616)
			{
				if (id <= 3641) return id >= 3640 || (unsigned)(id - 3617) <= 3;   // 3617-3620, 3640, 3641
				if (id == 3655) return true;
				if (id < 3655) return false;                                       // 3642-3654
				return (unsigned)(id - 3660) <= 3;                                 // 3660-3663 (2.2091 Android 0x7720c0: 3663 Progress added)
			}
			if (id >= 3612 || id == 3033) return true;                             // 3612-3615, 3033
			if (id > 3033)
			{
				if (id == 3600) return true;
				if (id < 3600) return false;                                       // 3034-3599
				return (unsigned)(id - 3602) <= 7;                                 // 3602-3609
			}
			return (unsigned)(id - 3029) <= 2;                                     // 3029-3031
		}
		if (id >= 3006) return true;                                               // 3006-3024
		if (id > 2905)
		{
			if (id > 2917)
			{
				if (id < 2919) return false;                                       // 2918
				if (id <= 2925) return true;                                       // 2919-2925
				return id == 2999;
			}
			if (id >= 2909) return true;                                           // 2909-2917
			return id == 2907;
		}
		if (id >= 2903) return true;                                               // 2903-2905
		if (id <= 2068) return id >= 2066 || id == 2015 || id == 2062;             // 2066-2068, 2062, 2015
		return (unsigned)(id - 2899) <= 2;                                         // 2899-2901
	}
	if (id >= 1934 || id == 1520) return true;                                     // 1934-1935, 1520
	if (id > 1520)
	{
		if (id < 1816)
		{
			if (id >= 1814) return true;                                           // 1814, 1815
			if (id <= 1613) return id >= 1611 || id == 1585 || id == 1595;         // 1611-1613, 1585, 1595
			if (id == 1616) return true;
			if (id < 1616) return false;                                           // 1614, 1615
			return (unsigned)(id - 1811) <= 1;                                     // 1811, 1812
		}
		if (id > 1917) return (unsigned)(id - 1931) <= 1;                          // 1931, 1932
		if (id >= 1912) return true;                                               // 1912-1917
		return (unsigned)(id - 1817) <= 2;                                         // 1817-1819
	}
	if (id > 901)
	{
		if (id == 1049) return true;
		if (id > 1049)
		{
			if (id == 1268) return true;
			if (id < 1268) return false;                                           // 1050-1267
			return (unsigned)(id - 1346) <= 1;                                     // 1346, 1347
		}
		if (id == 915) return true;
		if (id < 915) return false;                                                // 902-914
		return (unsigned)(id - 1006) <= 1;                                         // 1006, 1007
	}
	if (id >= 899) return true;                                                    // 899-901
	if (id > 59) return id == 105 || id == 744;                                    // 60-898 -> 105, 744
	if (id < 55) return (unsigned)(id - 22) <= 0xB;                                // 22-33
	return true;                                                                   // 55-59
}

bool GameObject::isTriggerObject(int id)
{
	if (isTrigger(id)) return true;
	switch (id)
	{
	// customSetup sets m_isInvisible (+0x3ef) = !m_editorEnabled (2.2091 GameObject::customSetup, e.g. 1816 :8014):
	// the 2.1 state blocks and the collision block (types 40 / 39), the camera guide, the keyframe
	case 1755: case 1813: case 1816: case 1829: case 1859: case 2016: case 3032:
	// not m_isInvisible in GD; created as invisible triggers here (2065, the particle object: BaseGameLayer::spawnOne)
	case 34: case 2065:
		return true;
	}
	return false;
}

namespace
{
struct GDObjectFrame
{
	int id;
	const char* frame;
};
struct GDObjectHitbox
{
	int id;
	uint8_t size;   // m_width / m_height: 0 w, h; 1 frame's texture rect; 2 both 2 x its height; 3 2 x its original size; 4 w, rect height
	const char* frame;
	float w, h, sw, sh, boxX, boxY, radius, radiusPerWidth;
};
#include "GDObjectHitboxes.gen.inc"

template <class Row, size_t N>
const Row* gdRow(const Row (&rows)[N], int id)
{
	const Row* r = std::lower_bound(rows, rows + N, id, [](const Row& a, int b) { return a.id < b; });
	return r != rows + N && r->id == id ? r : nullptr;
}
}

const char* GameObject::gdFrameForKey(int id)
{
	const GDObjectFrame* r = gdRow(kGDObjectFrames, id);
	return r ? r->frame : nullptr;
}

bool GameObject::gdHitbox(int id, Hitbox& box, float& radius)
{
	const GDObjectHitbox* r = gdRow(kGDObjectHitboxes, id);
	if (!r) return false;
	float w = r->w, h = r->h, texW = 0.f;
	if (r->size != 0 || r->radiusPerWidth != 0.f)
	{
		// commonSetup: m_width / m_height = the sprite's texture rect size (points, the loaded quality's frame)
		const ax::SpriteFrame* f = r->frame ? ax::SpriteFrameCache::getInstance()->getSpriteFrameByName(r->frame) : nullptr;
		const ax::Size rect = f ? f->getRect().size : ax::Size();
		texW = rect.width;
		switch (r->size)
		{
		case 1: w = rect.width; h = rect.height; break;
		case 2: w = h = rect.height + rect.height; break;   // the flash rings (EnhancedGameObject::customSetup)
		case 3:                                             // setupCustomSprites 0x2b820a: 2 x its child's content size
		{
			const ax::Size o = f ? f->getOriginalSize() : ax::Size();
			w = o.width + o.width;
			h = o.height + o.height;
			break;
		}
		case 4: h = rect.height; break;
		default: break;
		}
	}
	// getObjectRect() = getObjectRect(m_spriteWidthScale, m_spriteHeightScale), centred on getBoxOffset()
	const float bw = w * r->sw, bh = h * r->sh;
	box = {bh, bw, r->boxX - bw * 0.5f, r->boxY - bh * 0.5f};
	radius = r->radius + texW * r->radiusPerWidth;   // the blades: m_width * k while m_width is the frame's
	return true;
}

std::string GameObject::frameForId(int objectID)
{
	if (hasClassicFrame(objectID))
	{
		const std::string_view f = gdFrameForKey(objectID);
		return std::string(f.substr(0, f.size() - 4));
	}
	const auto& j = objectJson();
	const auto it = j.find(std::to_string(objectID));
	if (it == j.end() || !it->is_object() || !it->contains("texture_name"))
		return "";
	std::string f = (*it)["texture_name"].get<std::string>();
	if (f.size() > 4 && f.compare(f.size() - 4, 4, ".png") == 0)
		f.resize(f.size() - 4);
	return f;
}

std::string GameObject::getGlowFrame(int objectID)
{
	// ids from the real-GD object dump carry GD's own addGlow result (its glow whitelist applied)
	if (!hasClassicFrame(objectID))
	{
		const auto& j = objectJson();
		const auto it = j.find(std::to_string(objectID));
		if (it == j.end() || !it->is_object() || !it->contains("glow_frame"))
			return "";
		std::string g = (*it)["glow_frame"].get<std::string>();
		if (g.size() > 4 && g.compare(g.size() - 4, 4, ".png") == 0)
			g.resize(g.size() - 4);
		return SpriteFrameCache::getInstance()->getSpriteFrameByName(g + ".png") ? g : "";
	}
	// GD's glow frame is "<name>_glow_<NNN>" in GJ_GameSheetGlow, used only if it exists
	if (!gdHasGlow(objectID))
		return "";
	const std::string base = frameForId(objectID);       // e.g. "colorSpike_01_001"
	size_t us = base.rfind('_');
	if (us == std::string::npos)
		return "";
	std::string glow = base.substr(0, us) + "_glow_" + base.substr(us + 1);  // "colorSpike_01_glow_001"
	if (SpriteFrameCache::getInstance()->getSpriteFrameByName(glow + ".png"))
		return glow;
	return "";
}
bool GameObject::physOriented() const
{
	if (_gdW <= 0.f || _gdH <= 0.f || _radius > 0.f || !_canRotateFree) return false;
	if (const_cast<GameObject*>(this)->getGameObjectType() == kGameObjectTypeDecoration) return false;
	const float m = std::fmod(std::fabs(physRotation()), 90.f);
	return m > 0.001f && m < 89.999f;
}

ax::Rect GameObject::physRect(ax::Rect r) const
{
	r = trScaledRect(r);
	if (_trRot == 0.f || _gdW <= 0.f || _gdH <= 0.f || _radius > 0.f || !_canRotateFree) return r;
	if (const_cast<GameObject*>(this)->getGameObjectType() == kGameObjectTypeDecoration) return r;
	// the box at the physics angle (load angle + trigger turns), about its own centre: its bounding box
	const float w = _gdW * std::fabs(gdScaleX()), h = _gdH * std::fabs(gdScaleY());
	const double a = static_cast<double>(physRotation()) * 3.14159265358979323846 / 180.0;
	const float c = static_cast<float>(std::fabs(std::cos(a))), s = static_cast<float>(std::fabs(std::sin(a)));
	const float W = w * c + h * s, H = w * s + h * c;
	const ax::Vec2 ctr(r.origin.x + r.size.width * 0.5f, r.origin.y + r.size.height * 0.5f);
	return ax::Rect(ctr.x - W * 0.5f, ctr.y - H * 0.5f, W, H);
}

int GameObject::gdSectionY() const
{
	if (_frozenSecY >= 0) return _frozenSecY;
	GameObject* self = const_cast<GameObject*>(this);
	const ax::Rect r = self->gdObjectRect();
	const float cy = r.size.height > 0.f ? r.origin.y + r.size.height * 0.5f : self->getRealPosition().y;
	if (!(cy > 0.f)) return 0;
	const double s = static_cast<double>(cy) * static_cast<double>(0.01f);
	return s >= 1.0e9 ? 1000000000 : static_cast<int>(s);
}

const std::string* GameObject::gdRawKey(int key) const
{
	if (_isTrigger)
		if (auto e = dynamic_cast<const EffectGameObject*>(this))
			return e->pS(key);
	if (!_cold) return nullptr;
	auto it = _cold->_gdKeys.find(key);
	return it != _cold->_gdKeys.end() ? &it->second : nullptr;
}

// customObjectSetup's conversions: atoi / (float)atof of the key's string, 0 when the key is absent
int GameObject::gdKeyInt(int key) const
{
	const std::string* s = gdRawKey(key);
	return s ? std::atoi(s->c_str()) : 0;
}

float GameObject::gdKeyFloat(int key) const
{
	const std::string* s = gdRawKey(key);
	return s ? static_cast<float>(std::atof(s->c_str())) : 0.f;
}

bool GameObject::gdHasCustomRotation(int id) { return isRotatingObjectID(id); }
