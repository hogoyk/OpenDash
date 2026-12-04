// K1 export (OPENDASH_K1EXPORT=<dir>): dumps a level's drawable geometry as built (sprite quads, object transforms, flat-sort keys, colour
// sources, colour channels and triggers) for the standalone K1 Max printer game (tools/k1). Written once per PlayLayer::init.
#include "K1Export.h"
#include "ODEnv.h"

#include "EffectGameObject.h"
#include "GameObject.h"
#include "PlayLayer.h"
#include "PlayerObject.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/MenuItem.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

#include <fmt/format.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <typeinfo>

using namespace ax;

namespace
{
	// 2D affine part of a cocos 4x4 (column-major): x' = m0 x + m4 y + m12, y' = m1 x + m5 y + m13
	std::string aff(const Mat4& m)
	{
		return fmt::format("[{:.6f},{:.6f},{:.6f},{:.6f},{:.4f},{:.4f}]", m.m[0], m.m[1], m.m[4], m.m[5], m.m[12], m.m[13]);
	}

	std::string texName(Sprite* s)
	{
		auto* t = s ? s->getTexture() : nullptr;
		if (!t) return "";
		std::string p = t->getPath();
		const auto slash = p.find_last_of("/\\");
		return slash == std::string::npos ? p : p.substr(slash + 1);
	}

	// one drawable quad: object-space transform (sprite node space -> object node space), quad vertices
	// (sprite node space) + UVs, colour kind, authored opacity, blend, sort key
	std::string quadJson(Sprite* s, const Mat4& toObj, int kind, float op, int key, int sub, bool additive)
	{
		const auto& q = s->getQuad();
		auto v = [](const V3F_T2F_C4B& p) { return fmt::format("[{:.4f},{:.4f},{:.6f},{:.6f}]", p.position.x, p.position.y, p.texCoord.u, p.texCoord.v); };
		return fmt::format("{{\"tex\":\"{}\",\"m\":{},\"q\":[{},{},{},{}],\"kind\":{},\"op\":{:.4f},\"key\":{},\"sub\":{},\"add\":{},\"vis\":{}}}",
						   texName(s), aff(toObj), v(q.bl), v(q.br), v(q.tl), v(q.tr), kind, op, key, sub, additive ? 1 : 0,
						   s->isVisible() ? 1 : 0);
	}

	// a sprite and its nested children in visit order (negative local z first, then itself, then the rest)
	void walk(Sprite* s, const Mat4& toObj, int kind, float op, int key, int& sub, bool additive, std::string& out)
	{
		auto kids = s->getChildren();
		std::stable_sort(kids.begin(), kids.end(), [](Node* a, Node* b) { return a->getLocalZOrder() < b->getLocalZOrder(); });
		for (Node* c : kids)
			if (c->getLocalZOrder() < 0)
				if (auto* cs = dynamic_cast<Sprite*>(c))
					walk(cs, toObj * cs->getNodeToParentTransform(), kind, op, key, sub, additive, out);
		if (!out.empty() && out.back() != '[') out += ",";
		out += quadJson(s, toObj, kind, op, key, sub++, additive);
		for (Node* c : kids)
			if (c->getLocalZOrder() >= 0)
				if (auto* cs = dynamic_cast<Sprite*>(c))
					walk(cs, toObj * cs->getNodeToParentTransform(), kind, op, key, sub, additive, out);
	}

	// which PlayerObject sprite this is (the K1 game swaps in other icons per role)
	PlayerObject* g_rolePlayer = nullptr;
	// every visible plain sprite under a node (any node type) in visit order, transform relative to the
	// walk's root, with its displayed colour (the player icon colours are fixed)
	void walkNode(Node* n, const Mat4& toRoot, int& sub, std::string& out, bool self)
	{
		if (!n->isVisible()) return;
		auto kids = n->getChildren();
		std::stable_sort(kids.begin(), kids.end(), [](Node* a, Node* b) { return a->getLocalZOrder() < b->getLocalZOrder(); });
		auto emit = [&](Node* c) { walkNode(c, toRoot * c->getNodeToParentTransform(), sub, out, true); };
		for (Node* c : kids)
			if (c->getLocalZOrder() < 0) emit(c);
		auto* s = dynamic_cast<Sprite*>(n);
		if (self && s && s->getTexture() && typeid(*n) == typeid(Sprite))
		{
			const Color32 c = s->getDisplayedColor();
			const bool add = s->getBlendFunc().dst == rhi::BlendFactor::ONE;
			if (!out.empty() && out.back() != '[') out += ",";
			std::string q = quadJson(s, toRoot, 404, s->getDisplayedOpacity() / 255.f, 0, sub++, add);
			q.pop_back();
			out += q + fmt::format(",\"col\":[{},{},{}],\"role\":\"{}\",\"cw\":{:.4f},\"ch\":{:.4f}}}", c.r, c.g, c.b, K1Export::roleOf(s),
								   s->getContentSize().width, s->getContentSize().height);
		}
		for (Node* c : kids)
			if (c->getLocalZOrder() >= 0) emit(c);
	}
}

std::string K1Export::roleOf(ax::Sprite* s)
{
	{
		PlayerObject* p = g_rolePlayer;
		if (!p || !s) return "";
		const std::pair<Sprite*, const char*> roles[] = {
			{p->m_pMainSprite, "cube"}, {p->m_pSecondarySprite, "cube_2"}, {p->m_pShipSprite, "ship"},
			{p->m_pShipSecondarySprite, "ship_2"}, {p->_ballSprite, "ball"}, {p->_ballSecondarySprite, "ball_2"},
			{p->_ufoSprite, "ufo"}, {p->_ufoSecondarySprite, "ufo_2"}, {p->_ufoTertiarySprite, "ufo_3"},
			{p->_waveSprite, "wave"}, {p->_waveSecondarySprite, "wave_2"}, {p->_iconGlow, "iconGlow"}, {p->_vehicleGlow, "vehicleGlow"}};
		for (auto& [spr, name] : roles)
			if (spr == s) return name;
		if (auto* par = dynamic_cast<Sprite*>(s->getParent()); par && s->getTag() == 0x4578)
		{
			const std::string base = roleOf(par);
			return base.empty() ? "" : base + "_extra";
		}
		return "other";
	}
}

void K1Export::dumpLevel(PlayLayer* pl, int levelID)
{
	const char* dir = odGetenv("OPENDASH_K1EXPORT");
	if (!dir || !pl) return;
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	std::ofstream f(std::filesystem::path(dir) / fmt::format("{}.json", levelID), std::ios::binary | std::ios::trunc);

	// (the level's art: PlayLayer::_bgID / _groundID / _lineType from the level string's kA6 / kA7 / kA17 - the
	// _levelSettings copies stay at 1)
	f << "{\"level\":" << levelID << ",\"bg\":" << pl->_bgID << ",\"ground\":" << pl->_groundID << ",\"line\":" << pl->_lineType
	  << ",\"speed\":" << pl->_levelSettings.speed << ",\"mode\":" << (int)pl->_levelSettings.gamemode
	  << ",\"lastObjX\":" << pl->m_lastObjXPos << ",\n\"channels\":{";
	bool first = true;
	for (auto& [id, ch] : pl->_colorChannels)
	{
		// (copy link + its opacity flag and HSV: BaseGameLayer::processColors' inherited colours)
		const GDHSV& h = ch._hsvModifier;
		f << (first ? "" : ",") << fmt::format("\"{}\":{{\"col\":[{},{},{}],\"op\":{:.3f},\"blend\":{},\"copy\":{},\"pcol\":{},\"cop\":{},\"ahsv\":{},"
											   "\"hsv\":[{:.4f},{:.4f},{:.4f},{},{}]}}", id, (int)ch._color.r,
											   (int)ch._color.g, (int)ch._color.b, ch._opacity, ch._blending ? 1 : 0, ch._copyingColorID, ch._playerColor,
											   ch._copyOpacity ? 1 : 0, ch._applyHsv ? 1 : 0, h.h, h.s, h.v, h.sChecked ? 1 : 0, h.vChecked ? 1 : 0);
		first = false;
	}
	// GJBaseGameLayer's parent-group dict (object key 274): group -> its parent object's uniqueID
	f << "},\n\"parents\":{";
	first = true;
	for (auto& [g, o] : pl->_groupParents)
	{
		if (!o) continue;
		f << (first ? "" : ",") << fmt::format("\"{}\":{}", g, o->_uniqueID);
		first = false;
	}
	const Color32 p1 = pl->_player1->getMainColor(), p2 = pl->_player1->getSecondaryColor();
	f << fmt::format("}},\n\"p1\":[{},{},{}],\"p2\":[{},{},{}],\n\"triggers\":[", p1.r, p1.g, p1.b, p2.r, p2.g, p2.b);
	first = true;
	for (GameObject* o : pl->_pObjects)
	{
		auto* e = o && o->_isTrigger ? dynamic_cast<EffectGameObject*>(o) : nullptr;
		if (!e) continue;
		f << (first ? "" : ",\n")
		  << fmt::format("{{\"id\":{},\"x\":{:.3f},\"y\":{:.3f},\"target\":{},\"col\":[{},{},{}],\"dur\":{:.4f},\"op\":{:.4f},\"blend\":{},\"touch\":{},"
						 "\"copy\":{},\"pcol\":{},\"tintGround\":{},\"spawn\":{}",
						 o->getID(), o->getPositionX(), o->getPositionY(), e->_targetColorId, (int)e->_color.r, (int)e->_color.g, (int)e->_color.b,
						 e->_duration, e->_opacity, e->_blending ? 1 : 0, e->_touchTriggered ? 1 : 0, e->_copiedColorId, e->_usePlayerCol,
						 e->_tintGround ? 1 : 0, e->_spawnTriggered ? 1 : 0);
		// the group triggers (EffectGameObject::triggerActivated: move / rotate / alpha / pulse / toggle / spawn / stop /
		// shake / animate / counts) - every field their OpenDash handlers read
		std::string groups;
		for (int g : o->_groups) groups += (groups.empty() ? "" : ",") + std::to_string(g);
		const GDHSV& h = e->_hsv;
		f << fmt::format(",\"uid\":{},\"groups\":[{}],\"multi\":{},\"group\":{},\"hsv\":[{:.4f},{:.4f},{:.4f},{},{}],\"pulse\":[{:.4f},{:.4f},{:.4f},{},{},{},{},{},{}],"
						 "\"activate\":{},\"delay\":{:.4f},\"move\":[{:.4f},{:.4f},{},{:.4f},{},{},{},{},{:.4f},{:.4f},{}],"
						 "\"aim\":[{},{},{},{},{},{},{},{:.4f}],\"rotate\":[{:.4f},{},{},{}],\"shake\":[{:.4f},{:.4f}],\"anim\":{},\"stop\":{},"
						 "\"item\":[{},{},{},{}],\"ordered\":{},\"delayVar\":{:.4f}}}",
						 o->_uniqueID, groups, e->_multiTriggered ? 1 : 0, e->_targetGroupId, h.h, h.s, h.v, h.sChecked ? 1 : 0, h.vChecked ? 1 : 0,
						 e->_fadeIn, e->_hold, e->_fadeOut, e->_pulseMode, e->_pulseType, e->_mainOnly ? 1 : 0, e->_detailOnly ? 1 : 0,
						 e->_pulseExclusive ? 1 : 0, e->_pulseMultHsv ? 1 : 0, e->_activateGroup ? 1 : 0, e->_spawnDelay, e->_offset.x, e->_offset.y,
						 e->_easing, e->_easeRate, e->_lockToPlayerX ? 1 : 0, e->_lockToPlayerY ? 1 : 0, e->_lockToCameraX ? 1 : 0,
						 e->_lockToCameraY ? 1 : 0, e->_lockModX, e->_lockModY, e->_silent ? 1 : 0, e->_useMoveTarget ? 1 : 0, e->_directionMode ? 1 : 0,
						 e->_dynamicMove ? 1 : 0, e->_moveTargetMode, e->_targetModCenterID, e->_moveTargetP1 ? 1 : (e->_moveTargetP2 ? 2 : 0),
						 e->_centerGroupID, e->_moveDistance, e->_rotateDegrees, e->_rotateTimes360, e->_lockObjectRotation ? 1 : 0,
						 e->_centerGroupID, e->_shakeStrength, e->_shakeInterval, e->_animationID, e->_stopMode, e->_itemID, e->_itemTarget,
						 e->_compareOp, e->_multiActivate ? 1 : 0, e->pB(441) ? 1 : 0, e->pF(556));
		first = false;
	}
	f << "],\n\"player\":{";
	{
		PlayerObject* p = pl->_player1;
		const PlayerGamemode was = p->_currentGamemode;
		const std::pair<const char*, PlayerGamemode> modes[] = {{"cube", PlayerGamemodeCube}, {"ship", PlayerGamemodeShip},
			{"ball", PlayerGamemodeBall}, {"ufo", PlayerGamemodeUFO}, {"wave", PlayerGamemodeWave}};
		g_rolePlayer = p;
		bool firstMode = true;
		for (auto& [name, mode] : modes)
		{
			p->setGamemode(mode);
			std::string spr = "[";
			int sub = 0;
			walkNode(p, Mat4(), sub, spr, false);
			// the same with the glow on (the menu's random players have it 20% of the time)
			const bool hadGlow = p->_hasGlow;
			p->setHasGlow(true);
			p->updatePlayerGlow();
			std::string glow = "[";
			int gsub = 0;
			walkNode(p, Mat4(), gsub, glow, false);
			p->setHasGlow(hadGlow);
			p->updatePlayerGlow();
			f << (firstMode ? "" : ",") << "\"" << name << "\":" << spr << "],\"" << name << "_glow\":" << glow << "]";
			firstMode = false;
		}
		p->setGamemode(was);
		g_rolePlayer = nullptr;
	}
	f << "},\n\"objects\":[\n";
	first = true;
	int index = 0;
	for (GameObject* o : pl->_pObjects)
	{
		if (!o || o->_isTrigger) { index++; continue; }
		// sprites in draw order within the object: glow (one step behind, its own key), root, flat children
		std::string spr = "[";
		int sub = 0;
		const int rootKind = o->_childSpritesChannel.empty() ? 0 : o->_childSpritesChannel[0];
		const float rootOp = o->_spriteOpacity.empty() ? 1.f : o->_spriteOpacity[0];
		Color32 locked;
		const int glowMode = o->glowColorMode(locked);
		if (o->_glowSprite && o->_hasGlow && !o->_hasNoGlow)
		{
			// the glow is its own _objectLayer node, posed with the object: transform relative to the object
			Mat4 objInv = o->getNodeToParentTransform().getInversed();
			int gsub = -1000;
			walk(o->_glowSprite, objInv * o->_glowSprite->getNodeToParentTransform(), 100 + glowMode,
				 o->_glowSprite->getOpacity() / 255.f, BaseGameLayer::packLocalZ(o->_zLayer, true, -1024, 0), gsub, true, spr);
		}
		// root alone (its children are listed separately with their own keys)
		{
			if (spr.size() > 1) spr += ",";
			spr += quadJson(o, Mat4(), rootKind, rootOp,
							BaseGameLayer::packLocalZ(o->_zLayer, o->kindBlending(rootKind), o->_zOrder, 0), sub++,
							o->kindBlending(rootKind));
		}
		for (size_t i = 0; i < o->_childSprites.size(); i++)
		{
			Sprite* c = o->_childSprites[i];
			if (c->getParent() != o) continue;   // nested children are walked with their top-level parent
			const int kind = (i + 1) < o->_childSpritesChannel.size() ? o->_childSpritesChannel[i + 1] : 404;
			const float op = (i + 1) < o->_spriteOpacity.size() ? o->_spriteOpacity[i + 1] : 1.f;
			const int zAcc = i < o->_childSpritesZAccum.size() ? o->_childSpritesZAccum[i] : (int)c->getLocalZOrder();
			const bool add = o->kindBlending(kind);
			walk(c, c->getNodeToParentTransform(), kind, op, BaseGameLayer::packLocalZ(o->_zLayer, add, o->_zOrder, zAcc), sub, add, spr);
		}
		spr += "]";
		const Vec2 ap = o->getAnchorPointInPoints();
		const ax::Size rs = pl->gdObjectRectSize(o);   // GD getObjectTextureRect size (edge-fade margin, culling)
		f << (first ? "" : ",\n")
		  << fmt::format("{{\"i\":{},\"uid\":{},\"id\":{},\"x\":{:.4f},\"y\":{:.4f},\"rot\":{:.4f},\"sx\":{:.5f},\"sy\":{:.5f},\"ax\":{:.4f},\"ay\":{:.4f},"
						 "\"m\":{},\"mc\":{},\"sc\":{},\"zl\":{},\"zo\":{},\"spin\":{:.4f},\"glowMode\":{},\"locked\":[{},{},{}],\"onlyDetail\":{},"
						 "\"vis\":{},\"rw\":{:.3f},\"rh\":{:.3f},\"ignoreFade\":{},\"ignoreEnter\":{},\"dontFade\":{},\"solidBlock\":{},"
						 "\"invisBlock\":{},\"audioScale\":{},\"hsv1\":[{},{:.4f},{:.4f},{:.4f},{},{}],\"hsv2\":[{},{:.4f},{:.4f},{:.4f},{},{}],"
						 "\"g\":[{}],\"item\":[{},{},{}],\"spr\":{}}}",
						 index, o->_uniqueID, o->getID(), o->getPositionX(), o->getPositionY(), o->getRotation(), o->getScaleX(), o->getScaleY(),
						 ap.x, ap.y, aff(o->getNodeToParentTransform()), o->_mainColorChannel, o->_secColorChannel, o->_zLayer, o->_zOrder,
						 o->_hasRotateAnim ? o->_rotationSpeed : 0.f, glowMode, locked.r, locked.g, locked.b, o->_isOnlyDetail ? 1 : 0,
						 o->isVisible() ? 1 : 0, rs.width, rs.height, o->_ignoreFade ? 1 : 0, o->_ignoreEnter ? 1 : 0,
						 PlayLayer::isIntrinsicDontFade(o->getID()) ? 1 : 0, PlayLayer::isSolidColorBlock(o->getID()) ? 1 : 0,
						 o->_invisibleBlock ? 1 : 0, o->hasAudioScale() ? 1 : 0,
						 // the object's own HSV for its main / detail colour (2.0; GameObject::updateMainColor's objHsv)
						 o->_mainHSVEnabled ? 1 : 0, o->_mainHSV.h, o->_mainHSV.s, o->_mainHSV.v, o->_mainHSV.sChecked ? 1 : 0,
						 o->_mainHSV.vChecked ? 1 : 0, o->_secondaryHSVEnabled ? 1 : 0, o->_secondaryHSV.h, o->_secondaryHSV.s,
						 o->_secondaryHSV.v, o->_secondaryHSV.sChecked ? 1 : 0, o->_secondaryHSV.vChecked ? 1 : 0,
						 // its groups (move / alpha / pulse / toggle targets) and, for a pickup, the item it counts
						 [&] { std::string g; for (int v : o->_groups) g += (g.empty() ? "" : ",") + std::to_string(v); return g; }(),
						 o->_pickupItem ? 1 : 0, o->_itemID, o->_subtractCount ? 1 : 0, spr);
		first = false;
		index++;
	}
	f << "\n]}\n";
}

// ------------------------------------------------------------------------------------------------ UI dump
namespace
{
	struct UIDump
	{
		const std::set<Node*>* skip = nullptr;
		std::string out;
		int nextItem = 0;
		void walk(Node* n, int item)
		{
			if (!n->isVisible() || skip->count(n)) return;
			if (auto* mi = dynamic_cast<MenuItem*>(n))
			{
				item = nextItem++;
				const Rect box = RectApplyTransform(Rect(Vec2(0.f, 0.f), mi->getContentSize()), mi->getNodeToWorldTransform());
				const Vec2 c = mi->convertToWorldSpace(mi->getContentSize() / 2.f);
				out += fmt::format("{{\"type\":\"item\",\"id\":{},\"box\":[{:.3f},{:.3f},{:.3f},{:.3f}],\"centre\":[{:.3f},{:.3f}],\"scale\":{:.4f}}},\n",
								   item, box.origin.x, box.origin.y, box.size.width, box.size.height, c.x, c.y, mi->getScale());
			}
			auto kids = n->getChildren();
			std::stable_sort(kids.begin(), kids.end(), [](Node* a, Node* b) { return a->getLocalZOrder() < b->getLocalZOrder(); });
			for (Node* c : kids)
				if (c->getLocalZOrder() < 0) walk(c, item);
			if (auto* lab = dynamic_cast<Label*>(n))
			{
				const Mat4 m = lab->getNodeToWorldTransform();
				const Color32 col = lab->getDisplayedColor();
				std::string font{lab->getBMFontFilePath()};
				const auto slash = font.find_last_of("/\\");
				if (slash != std::string::npos) font = font.substr(slash + 1);
				std::string text{lab->getString()};
				std::string esc;
				for (char ch : text) { if (ch == '"' || ch == '\\') esc += '\\'; if ((unsigned char)ch >= 32) esc += ch; }
				const Size cs = lab->getContentSize();
				out += fmt::format("{{\"type\":\"label\",\"item\":{},\"font\":\"{}\",\"text\":\"{}\",\"m\":{},\"w\":{:.3f},\"h\":{:.3f},\"col\":[{},{},{}],\"op\":{:.4f}}},\n",
								   item, font, esc, aff(m), cs.width, cs.height, col.r, col.g, col.b, lab->getDisplayedOpacity() / 255.f);
				return;   // the label's letters are its own business
			}
			if (auto* s = dynamic_cast<Sprite*>(n); s && s->getTexture())
			{
				const Color32 col = s->getDisplayedColor();
				const bool add = s->getBlendFunc().dst == rhi::BlendFactor::ONE;
				std::string q = quadJson(s, s->getNodeToWorldTransform(), 404, s->getDisplayedOpacity() / 255.f, 0, item, add);
				q.pop_back();
				std::string s9;
				if (auto* nine = dynamic_cast<ui::Scale9Sprite*>(s))
				{
					// a 9-slice: the quad is the ORIGINAL frame; the node is content-size big, cut at the insets
					const Rect ins = nine->getCapInsets();
					const Vec2 orig = nine->getOriginalSize();
					s9 = fmt::format(",\"s9\":[{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f}]", nine->getContentSize().width,
									 nine->getContentSize().height, ins.origin.x, ins.origin.y, ins.size.width, ins.size.height, orig.x, orig.y);
				}
				out += "{\"type\":\"sprite\"," + q.substr(1) + fmt::format(",\"col\":[{},{},{}]", col.r, col.g, col.b) + s9 + "},\n";
			}
			for (Node* c : kids)
				if (c->getLocalZOrder() >= 0) walk(c, item);
		}
	};
}

void K1Export::dumpUI(Node* root, const std::set<Node*>& skip, const std::string& file)
{
	UIDump d;
	d.skip = &skip;
	d.walk(root, -1);
	if (d.out.size() >= 2) d.out.erase(d.out.size() - 2);
	const auto win = Director::getInstance()->getVisibleSize();
	std::ofstream f(file, std::ios::binary | std::ios::trunc);
	f << fmt::format("{{\"win\":[{:.3f},{:.3f}],\"nodes\":[\n", win.width, win.height) << d.out << "\n]}\n";
}
