#include "GJRobotSprite.h"

#include <cmath>
#include <cstdio>
#include <fmt/format.h>

#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/platform/FileUtils.h"
#include "GameToolbox/log.h"
#include "GameToolbox/rand.h"
#include "GameManager.h"

USING_NS_AX;

namespace
{
// AnimDesc/objectDefinitions values are strings: "{-7.5, -5.175}", "100.26", "1".
Vec2 parsePoint(const Value& v)
{
	float x = 0.f, y = 0.f;
	std::sscanf(v.asString().c_str(), " {%f , %f}", &x, &y);
	return {x, y};
}

// The GD plists start with a CRLF before "<?xml"; strip it so the XML parser sees the
// declaration at offset 0.
ValueMap loadPlist(std::string_view file)
{
	auto fu = FileUtils::getInstance();
	std::string data = fu->getStringFromFile(fu->fullPathForFilename(file));
	size_t start = data.find('<');
	if (start == std::string::npos) return {};
	return fu->getValueMapFromData(data.data() + start, (int)(data.size() - start));
}

const Value* find(const ValueMap& m, const char* key)
{
	auto it = m.find(key);
	return it == m.end() ? nullptr : &it->second;
}
}  // namespace

GJRobotSprite::Shared& GJRobotSprite::shared(Kind kind)
{
	static Shared s_robot, s_spider;
	Shared& s = kind == Kind::Robot ? s_robot : s_spider;
	if (s.loaded) return s;
	s.loaded = true;
	s.animPrefix = kind == Kind::Robot ? "Robot" : "Spider";

	// --- parts + per-frame poses (CCAnimateFrameCache::addDict :31622 / SpriteDescription :31497)
	ValueMap desc = loadPlist(s.animPrefix + "_AnimDesc.plist");
	if (auto used = find(desc, "usedTextures"); used && used->getType() == Value::Type::MAP)
	{
		const ValueMap& tex = used->asValueMap();
		s.partTexture.resize(tex.size());
		s.customID.resize(tex.size());
		for (auto& [key, val] : tex)
		{
			const ValueMap& t = val.asValueMap();
			int tag = find(t, "tag") ? find(t, "tag")->asInt() : 0;
			if (tag < 0) continue;
			if (tag >= (int)s.partTexture.size())
			{
				s.partTexture.resize(tag + 1);
				s.customID.resize(tag + 1);
			}
			if (auto tx = find(t, "texture")) s.partTexture[tag] = tx->asString();
			if (auto cid = find(t, "customID")) s.customID[tag] = cid->asString();
		}
	}
	if (auto cont = find(desc, "animationContainer"); cont && cont->getType() == Value::Type::MAP)
	{
		for (auto& [frameName, frameVal] : cont->asValueMap())
		{
			const ValueMap& sprites = frameVal.asValueMap();
			std::vector<PartPose> poses(sprites.size());
			// sprite_0..N order (a ValueMap is unordered)
			for (size_t i = 0; i < sprites.size(); i++)
			{
				auto sv = find(sprites, fmt::format("sprite_{}", i).c_str());
				if (!sv) continue;
				const ValueMap& d = sv->asValueMap();
				PartPose& p = poses[i];
				p.tag = find(d, "tag") ? find(d, "tag")->asInt() : (int)i;
				p.pos = find(d, "position") ? parsePoint(*find(d, "position")) : Vec2(0.f, 0.f);
				Vec2 sc = find(d, "scale") ? parsePoint(*find(d, "scale")) : Vec2(1.f, 1.f);
				Vec2 fl = find(d, "flipped") ? parsePoint(*find(d, "flipped")) : Vec2(0.f, 0.f);
				// transformSprite: flip is applied ONLY as a negated scale
				p.scale = {fl.x != 0.f ? -sc.x : sc.x, fl.y != 0.f ? -sc.y : sc.y};
				p.rotation = find(d, "rotation") ? find(d, "rotation")->asFloat() : 0.f;
				p.z = find(d, "zValue") ? find(d, "zValue")->asInt() : 0;
			}
			s.frames[std::string(frameName)] = std::move(poses);
		}
	}

	// --- animation timings (objectDefinitions.plist, read via ObjectManager::getDefinition)
	ValueMap defs = loadPlist("objectDefinitions.plist");
	if (auto def = find(defs, s.animPrefix.c_str()); def && def->getType() == Value::Type::MAP)
	{
		if (auto anims = find(def->asValueMap(), "animations"); anims && anims->getType() == Value::Type::MAP)
		{
			for (auto& [name, v] : anims->asValueMap())
			{
				const ValueMap& a = v.asValueMap();
				AnimDef d;
				if (auto sf = find(a, "singleFrame")) d.singleFrame = sf->asString();
				if (auto fr = find(a, "frames")) d.frames = fr->asInt();
				if (auto dl = find(a, "delay")) d.delay = dl->asFloat();
				if (auto lp = find(a, "looped")) d.looped = lp->asInt() != 0;
				s.anims[std::string(name)] = d;
			}
		}
	}
	GameToolbox::log("GJRobotSprite: {} parts={} frames={} anims={}", s.animPrefix, s.partTexture.size(), s.frames.size(),
					 s.anims.size());
	return s;
}

GJRobotSprite* GJRobotSprite::create(Kind kind, int iconID)
{
	auto ret = new (std::nothrow) GJRobotSprite();
	if (ret && ret->init(kind, iconID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GJRobotSprite::init(Kind kind, int iconID)
{
	if (!Node::init()) return false;
	_kind = kind;
	Shared& s = shared(kind);
	if (s.partTexture.empty()) return false;

	setCascadeOpacityEnabled(true);
	setCascadeColorEnabled(false);

	// updateFrame :511030 clamps the icon id (robot 1..68, spider 1..69).
	const bool robot = kind == Kind::Robot;
	iconID = std::max(1, std::min(iconID, robot ? 68 : 69));
	const char* prefix = robot ? "robot" : "spider";
	const size_t idOffset = robot ? 9 : 10;   // "robot_01_" / "spider_01_" -> the part number
	// updateFrame :511030 -> GameManager::loadIcon(id, 5|6): the sheet is loaded on demand
	GameManager::getInstance()->loadIcon(iconID, robot ? 5 : 6);
	auto cache = SpriteFrameCache::getInstance();

	_parts.assign(s.partTexture.size(), nullptr);
	_secondaries.assign(s.partTexture.size(), nullptr);
	_glows.assign(s.partTexture.size(), nullptr);
	_glowLayer = Node::create();
	_glowLayer->setCascadeOpacityEnabled(true);
	_glowLayer->setVisible(false);
	addChild(_glowLayer, -1);
	for (size_t tag = 0; tag < s.partTexture.size(); tag++)
	{
		const std::string& tex = s.partTexture[tag];
		int partID = 1;
		if (tex.size() >= idOffset + 2) partID = std::atoi(tex.substr(idOffset, 2).c_str());
		const std::string base = fmt::format("{}_{:02d}_{:02d}", prefix, iconID, partID);

		auto primary = cache->getSpriteFrameByName(base + "_001.png");
		if (!primary) return false;
		auto part = Sprite::createWithSpriteFrame(primary);
		part->setStretchEnabled(false);
		part->setCascadeOpacityEnabled(true);
		part->setVisible(false);
		addChild(part, 0);
		_parts[tag] = part;

		// secondary colour layer: child of the part at z -1 (under the primary), centred
		if (auto sf = cache->getSpriteFrameByName(base + "_2_001.png"))
		{
			auto sec = Sprite::createWithSpriteFrame(sf);
			sec->setStretchEnabled(false);
			sec->setPosition(part->getContentSize() * 0.5f);
			part->addChild(sec, -1);
			_secondaries[tag] = sec;
		}

		if (auto gf = cache->getSpriteFrameByName(base + "_glow_001.png"))
		{
			auto glow = Sprite::createWithSpriteFrame(gf);
			glow->setStretchEnabled(false);
			glow->setVisible(false);
			_glowLayer->addChild(glow, -1);
			_glows[tag] = glow;
		}

		// head extra (part 01): uncoloured overlay at z +2, only if the frame exists
		if (partID == 1 && _headTag < 0)
		{
			_headTag = (int)tag;
			if (auto ef = cache->getSpriteFrameByName(base + "_extra_001.png"))
			{
				_extra = Sprite::createWithSpriteFrame(ef);
				_extra->setStretchEnabled(false);
				_extra->setPosition(part->getContentSize() * 0.5f);
				part->addChild(_extra, 2);
			}
		}
	}

	runAnimation("run");   // defaultAnimation
	scheduleUpdate();
	return true;
}

void GJRobotSprite::setColors(Color32 main, Color32 secondary)
{
	const Shared& s = shared(_kind);
	const float k = _kind == Kind::Spider ? 0.5f : 0.7f;
	const Color32 dimMain{(uint8_t)(main.r * k), (uint8_t)(main.g * k), (uint8_t)(main.b * k)};
	const Color32 dimSec{(uint8_t)(secondary.r * k), (uint8_t)(secondary.g * k), (uint8_t)(secondary.b * k)};
	for (size_t tag = 0; tag < _parts.size(); tag++)
	{
		const bool back = tag < s.customID.size() && s.customID[tag].rfind("back", 0) == 0;
		if (_parts[tag]) _parts[tag]->setColor(back ? dimMain : main);
		if (_secondaries[tag]) _secondaries[tag]->setColor(back ? dimSec : secondary);
	}
}

std::string GJRobotSprite::frameName(const std::string& anim, int index) const
{
	const Shared& s = shared(_kind);
	auto it = s.anims.find(anim);
	if (it != s.anims.end() && !it->second.singleFrame.empty()) return it->second.singleFrame;
	return fmt::format("{}_{}_{:03d}.png", s.animPrefix, anim, index + 1);
}

void GJRobotSprite::setDisplayFrame(const std::string& name)
{
	const Shared& s = shared(_kind);
	auto it = s.frames.find(name);
	if (it == s.frames.end()) return;
	std::vector<bool> used(_parts.size(), false);
	for (const PartPose& p : it->second)
	{
		if (p.tag < 0 || p.tag >= (int)_parts.size() || !_parts[p.tag]) continue;
		Sprite* part = _parts[p.tag];
		part->setPosition(p.pos);
		part->setScaleX(p.scale.x);
		part->setScaleY(p.scale.y);
		part->setRotation(p.rotation);
		if (part->getLocalZOrder() != p.z) reorderChild(part, p.z);
		part->setVisible(true);
		used[p.tag] = true;
	}
	for (size_t i = 0; i < _parts.size(); i++)   // hideInactive
		if (_parts[i] && !used[i]) _parts[i]->setVisible(false);
	syncGlow();
}

void GJRobotSprite::syncGlow()
{
	for (size_t i = 0; i < _glows.size(); i++)
	{
		Sprite* g = _glows[i];
		Sprite* p = _parts[i];
		if (!g || !p) continue;
		g->setPosition(p->getPosition());
		g->setScaleX(p->getScaleX());
		g->setScaleY(p->getScaleY());
		g->setRotation(p->getRotation());
		g->setVisible(p->isVisible());
	}
}

void GJRobotSprite::setGlowColor(Color32 c)
{
	for (Sprite* g : _glows)
		if (g) g->setColor(c);
}

void GJRobotSprite::startAnimation(const std::string& name)
{
	const Shared& s = shared(_kind);
	auto it = s.anims.find(name);
	if (it == s.anims.end()) return;
	_current = name;
	_def = &it->second;
	_playing = true;
	_elapsed = 0.f;
	_shownFrame = 0;
	setDisplayFrame(frameName(name, 0));
}

void GJRobotSprite::runAnimation(const std::string& name)
{
	// A pending tween is cancelled by any direct run (landing mid-tween must not let the stale
	// fall_loop tween finish over the run cycle).
	if (name == _current && _playing && !_tweening) return;
	_tweening = false;
	startAnimation(name);
}

void GJRobotSprite::tweenToAnimation(const std::string& name, float duration)
{
	if (_tweening && _tweenTarget == name) return;
	if (!_tweening && name == _current && _playing) return;
	const Shared& s = shared(_kind);
	auto fit = s.frames.find(frameName(name, 0));
	if (fit == s.frames.end() || s.anims.find(name) == s.anims.end()) return;

	_tweenFrom.assign(_parts.size(), PartPose{});
	_tweenTo.assign(_parts.size(), PartPose{});
	for (size_t i = 0; i < _parts.size(); i++)
	{
		if (!_parts[i]) continue;
		_tweenFrom[i] = {(int)i, _parts[i]->getPosition(), {_parts[i]->getScaleX(), _parts[i]->getScaleY()},
						 _parts[i]->getRotation(), _parts[i]->getLocalZOrder()};
		_tweenTo[i] = _tweenFrom[i];
	}
	for (const PartPose& p : fit->second)
	{
		if (p.tag < 0 || p.tag >= (int)_parts.size()) continue;
		_tweenTo[p.tag] = p;
		// CCRotateTo takes the SHORTEST path (the frames carry angles like -335.98)
		float from = std::fmod(_tweenFrom[p.tag].rotation, 360.f);
		float diff = p.rotation - from;
		diff = std::fmod(diff, 360.f);
		if (diff > 180.f) diff -= 360.f;
		if (diff < -180.f) diff += 360.f;
		_tweenFrom[p.tag].rotation = from;
		_tweenTo[p.tag].rotation = from + diff;
	}
	_playing = false;
	_tweening = true;
	_tweenTarget = name;
	_tweenTime = 0.f;
	_tweenDuration = duration;
	if (duration <= 0.f)
	{
		_tweening = false;
		startAnimation(name);
	}
}

void GJRobotSprite::update(float dt)
{
	if (_tweening)
	{
		_tweenTime += dt;
		float t = _tweenDuration > 0.f ? std::min(1.f, _tweenTime / _tweenDuration) : 1.f;
		for (size_t i = 0; i < _parts.size(); i++)
		{
			if (!_parts[i]) continue;
			const PartPose& a = _tweenFrom[i];
			const PartPose& b = _tweenTo[i];
			_parts[i]->setPosition(a.pos + (b.pos - a.pos) * t);
			_parts[i]->setScaleX(a.scale.x + (b.scale.x - a.scale.x) * t);
			_parts[i]->setScaleY(a.scale.y + (b.scale.y - a.scale.y) * t);
			_parts[i]->setRotation(a.rotation + (b.rotation - a.rotation) * t);
		}
		syncGlow();
		if (t >= 1.f)
		{
			_tweening = false;
			startAnimation(_tweenTarget);
		}
		return;
	}
	if (!_playing || !_def || !_def->singleFrame.empty() || _def->frames <= 0 || _def->delay <= 0.f) return;

	// CCAnimate: frame i shows during [i*delay, (i+1)*delay). Only looped (RepeatForever) actions
	// see the speed multiplier.
	_elapsed += dt * (_def->looped ? _speed : 1.f);
	const float total = _def->delay * _def->frames;
	int frame;
	if (_def->looped)
	{
		if (_elapsed >= total) _elapsed = std::fmod(_elapsed, total);
		frame = std::min(_def->frames - 1, (int)(_elapsed / _def->delay));
	}
	else if (_elapsed >= total)
	{
		frame = _def->frames - 1;
		if (frame != _shownFrame) setDisplayFrame(frameName(_current, frame));
		_shownFrame = frame;
		_playing = false;
		if (onAnimationFinished) onAnimationFinished(this, _current);
		return;
	}
	else
		frame = std::min(_def->frames - 1, (int)(_elapsed / _def->delay));

	if (frame != _shownFrame)
	{
		_shownFrame = frame;
		setDisplayFrame(frameName(_current, frame));
	}
}


// ===================================================================================== GDBeastSprite
GDBeastSprite::Shared& GDBeastSprite::shared(const std::string& prefix)
{
	static std::map<std::string, Shared> s_all;
	Shared& s = s_all[prefix];
	if (s.loaded) return s;
	s.loaded = true;
	s.prefix = prefix;
	ValueMap desc = loadPlist(prefix + "_AnimDesc.plist");
	if (auto used = find(desc, "usedTextures"); used && used->getType() == Value::Type::MAP)
	{
		const ValueMap& tex = used->asValueMap();
		s.partTexture.assign(tex.size(), "0");
		for (size_t i = 0; i < tex.size(); i++)   // texture_0..N order = part index
		{
			auto tv = find(tex, fmt::format("texture_{}", i).c_str());
			if (!tv) continue;
			const ValueMap& t = tv->asValueMap();
			int tag = find(t, "tag") ? find(t, "tag")->asInt() : (int)i;
			if (tag < 0) continue;
			if (tag >= (int)s.partTexture.size()) s.partTexture.resize(tag + 1, "0");
			if (auto tx = find(t, "texture")) s.partTexture[tag] = tx->asString();
		}
	}
	if (auto cont = find(desc, "animationContainer"); cont && cont->getType() == Value::Type::MAP)
	{
		for (auto& [frameName, frameVal] : cont->asValueMap())
		{
			const ValueMap& sprites = frameVal.asValueMap();
			std::vector<Pose> poses;
			for (size_t i = 0; i < sprites.size(); i++)
			{
				auto sv = find(sprites, fmt::format("sprite_{}", i).c_str());
				if (!sv) continue;
				const ValueMap& d = sv->asValueMap();
				Pose p;
				p.tag = find(d, "tag") ? find(d, "tag")->asInt() : (int)i;
				p.pos = find(d, "position") ? parsePoint(*find(d, "position")) : Vec2(0.f, 0.f);
				Vec2 sc = find(d, "scale") ? parsePoint(*find(d, "scale")) : Vec2(1.f, 1.f);
				Vec2 fl = find(d, "flipped") ? parsePoint(*find(d, "flipped")) : Vec2(0.f, 0.f);
				p.scale = {fl.x != 0.f ? -sc.x : sc.x, fl.y != 0.f ? -sc.y : sc.y};
				p.rotation = find(d, "rotation") ? find(d, "rotation")->asFloat() : 0.f;
				p.z = find(d, "zValue") ? find(d, "zValue")->asInt() : 0;
				if (auto tx = find(d, "texture")) p.texture = tx->asString();
				poses.push_back(std::move(p));
			}
			s.frames[std::string(frameName)] = std::move(poses);
		}
	}
	ValueMap defs = loadPlist("objectDefinitions.plist");
	if (auto def = find(defs, prefix.c_str()); def && def->getType() == Value::Type::MAP)
	{
		const ValueMap& dm = def->asValueMap();
		if (auto da = find(dm, "defaultAnimation")) s.defaultAnim = da->asString();
		if (auto anims = find(dm, "animations"); anims && anims->getType() == Value::Type::MAP)
			for (auto& [name, v] : anims->asValueMap())
			{
				const ValueMap& a = v.asValueMap();
				Anim d;
				if (auto fr = find(a, "frames")) d.frames = fr->asInt();
				if (auto dl = find(a, "delay")) d.delay = dl->asFloat();
				if (auto lp = find(a, "looped")) d.looped = lp->asInt() != 0;
				s.anims[std::string(name)] = d;
			}
	}
	return s;
}

GDBeastSprite* GDBeastSprite::create(int objectID)
{
	auto ret = new (std::nothrow) GDBeastSprite();
	if (ret && ret->init(objectID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GDBeastSprite::init(int objectID)
{
	if (!Node::init()) return false;
	_id = objectID;
	const char* prefix = objectID == 918 ? "GJBeast01" : objectID == 919 ? "BlackSludge" : objectID == 1327 ? "GJBeast02"
					   : objectID == 1328 ? "GJBeast03" : objectID == 1584 ? "GJBeast04" : "GJBeast05";
	_s = &shared(prefix);
	if (_s->partTexture.empty() || _s->anims.empty()) return false;
	setCascadeOpacityEnabled(true);
	auto cache = SpriteFrameCache::getInstance();
	_glowLayer = Node::create();   // the base sprite (+318) at z -1 holds the glow followers
	_glowLayer->setCascadeOpacityEnabled(true);
	addChild(_glowLayer, -1);
	const size_t n = _s->partTexture.size();
	_parts.assign(n, nullptr);
	_glows.assign(n, nullptr);
	_partFrame.assign(n, "");
	for (size_t i = 0; i < n; i++)
	{
		const std::string& tex = _s->partTexture[i];
		Sprite* part = nullptr;
		if (tex != "0")
			if (auto f = cache->getSpriteFrameByName(tex)) { part = Sprite::createWithSpriteFrame(f); _partFrame[i] = tex; }
		if (!part) part = Sprite::create();   // blank part, skinned by the frames
		part->setStretchEnabled(false);
		part->setCascadeOpacityEnabled(true);
		part->setVisible(false);
		addChild(part, 0);
		_parts[i] = part;
	}
	// glow followers per id (setupChildSprites :306803-307089)
	auto addGlow = [&](size_t i, const char* frame) {
		if (i >= n) return;
		if (auto f = cache->getSpriteFrameByName(frame))
		{
			auto g = Sprite::createWithSpriteFrame(f);
			g->setStretchEnabled(false);
			g->setBlendFunc(BlendFunc::ADDITIVE);
			_glowLayer->addChild(g, -1);
			_glows[i] = g;
		}
	};
	switch (_id)
	{
	case 918:
		for (size_t i = 0; i < n; i++) addGlow(i, i == 1 ? "GJBeast01_01_glow_001.png" : "GJBeast01_02_glow_001.png");
		if (n > 1)
			if (auto f = cache->getSpriteFrameByName("GJBeast01_03_001.png"))
			{
				auto c = Sprite::createWithSpriteFrame(f);   // colour child on part 1, z 1, centred (:307075-307085)
				c->setStretchEnabled(false);
				c->setPosition(_parts[1]->getContentSize() * 0.5f);
				_parts[1]->addChild(c, 1);
				_colorTargets.push_back(c);
			}
		break;
	case 1327: addGlow(1, "GJBeast02_01_glow_001.png"); if (n > 0) _colorTargets.push_back(_parts[0]); break;
	case 1328: addGlow(1, "GJBeast03_01_glow_001.png"); if (n > 0) _colorTargets.push_back(_parts[0]); break;
	case 1584:
		addGlow(1, "GJBeast04_04_glow_001.png");
		addGlow(2, "GJBeast04_02_glow_001.png");
		addGlow(3, "GJBeast04_01_glow_001.png");
		if (n > 0) _colorTargets.push_back(_parts[0]);
		break;
	case 2012:
		addGlow(0, "GJBeast05_02_glow_001.png");
		if (n > 1) _colorTargets.push_back(_parts[1]);
		if (n > 2) _colorTargets.push_back(_parts[2]);
		break;
	default: break;
	}
	scheduleUpdate();
	resetAnimation();
	return true;
}

void GDBeastSprite::setColors(Color32 main, Color32 secondary, Color32 glow)
{
	for (auto p : _parts)
		if (p) p->setColor(main);
	for (auto c : _colorTargets)
		if (c) c->setColor(secondary);
	for (auto g : _glows)   // updateChildSpriteColor (:307106)
		if (g) g->setColor(glow);
}

void GDBeastSprite::resetAnimation()
{
	run(_s->defaultAnim.empty() ? "idle01" : _s->defaultAnim);
	// updateObjectAnimation :307180-307186: offsetCurrentAnimation(rand() / 2^31)
	_elapsed += (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f;
}

void GDBeastSprite::showStatic()
{
	run(_s->defaultAnim.empty() ? "idle01" : _s->defaultAnim);
	_playing = false;
	unscheduleUpdate();
}

void GDBeastSprite::playAnimationIndex(int index)
{
	// animationForID (:307523-307630); 1327/1328 have no table (the trigger is a no-op for them)
	static const char* k918[] = {"bite", "attack01", "attack01_end", "idle01"};
	static const char* k1584[] = {"idle01", "idle02", "idle03", "attack01", "attack02", "attack02_end",
								  "sleep", "sleep_loop", "sleep_end", "attack02_loop"};
	static const char* k2012[] = {"idle01", "idle02", "toAttack01", "attack01", "attack02", "toAttack03",
								  "attack03", "idle03", "fromAttack03"};
	const char* name = nullptr;
	if (_id == 918 && index >= 0 && index < 4) name = k918[index];
	else if (_id == 1584 && index >= 0 && index < 10) name = k1584[index];
	else if (_id == 2012 && index >= 0 && index < 9) name = k2012[index];
	if (name) run(name);   // GD tweens 0.05 s (getTweenTime) into the new animation's first pose
}

void GDBeastSprite::setAnimState(const AnimState& st)
{
	if (st.current.empty()) return;
	run(st.current);
	_playing = st.playing;
	if (!_anim || _anim->frames <= 0 || _anim->delay <= 0.f) return;
	_elapsed = st.elapsed;
	const int frame = std::min(_anim->frames - 1, std::max(0, (int)(_elapsed / _anim->delay)));
	if (frame != _shown)
	{
		_shown = frame;
		showFrame(fmt::format("{}_{}_{:03d}.png", _s->prefix, _current, frame + 1));
	}
}

void GDBeastSprite::run(const std::string& name)
{
	auto it = _s->anims.find(name);
	if (it == _s->anims.end()) return;
	_current = name;
	_anim = &it->second;
	_elapsed = 0.f;
	_shown = -1;
	_playing = true;
	showFrame(fmt::format("{}_{}_{:03d}.png", _s->prefix, name, 1));
	_shown = 0;
}

void GDBeastSprite::showFrame(const std::string& frameName)
{
	auto it = _s->frames.find(frameName);
	if (it == _s->frames.end()) return;
	auto cache = SpriteFrameCache::getInstance();
	std::vector<bool> used(_parts.size(), false);
	for (const Pose& p : it->second)
	{
		if (p.tag < 0 || p.tag >= (int)_parts.size() || !_parts[p.tag]) continue;
		Sprite* part = _parts[p.tag];
		if (!p.texture.empty() && p.texture != "0" && p.texture != _partFrame[p.tag])
			if (auto f = cache->getSpriteFrameByName(p.texture))
			{
				part->setSpriteFrame(f);
				_partFrame[p.tag] = p.texture;
				// displayFrameChanged: the glow follower takes the "_glow_001.png" twin, if any
				if (_glows[p.tag])
				{
					std::string g = p.texture;
					size_t k = g.rfind("_001.png");
					if (k != std::string::npos) g.replace(k, 8, "_glow_001.png");
					if (auto gf = cache->getSpriteFrameByName(g)) _glows[p.tag]->setSpriteFrame(gf);
				}
			}
		part->setPosition(p.pos);
		part->setScaleX(p.scale.x);
		part->setScaleY(p.scale.y);
		part->setRotation(p.rotation);
		if (part->getLocalZOrder() != p.z) reorderChild(part, p.z);
		part->setVisible(true);
		used[p.tag] = true;
	}
	for (size_t i = 0; i < _parts.size(); i++)
		if (_parts[i] && !used[i]) _parts[i]->setVisible(false);
	syncGlows();
}

void GDBeastSprite::syncGlows()
{
	for (size_t i = 0; i < _glows.size(); i++)
	{
		Sprite* g = _glows[i];
		Sprite* p = _parts[i];
		if (!g || !p) continue;
		g->setPosition(p->getPosition());
		g->setScaleX(p->getScaleX());
		g->setScaleY(p->getScaleY());
		g->setRotation(p->getRotation());
		g->setVisible(p->isVisible());
	}
}

// AnimatedGameObject::animationFinished (:302049-302281)
void GDBeastSprite::finished(const std::string& name)
{
	auto rnd = []() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; };
	switch (_id)
	{
	case 918: run(name == "attack01" ? "attack01_loop" : "bite"); break;
	case 1327: run(name == "idle01" && rnd() > 0.75f ? "idle02" : "idle01"); break;
	case 1328: run(name == "idle01" && rnd() > 0.9f ? "idle02" : "idle01"); break;
	case 1584:
		if (name == "attack02") run("attack02_loop");
		else if (name == "sleep") run("sleep_loop");
		else run(name == "idle01" && rnd() > 0.8f ? "idle02" : "idle01");
		break;
	case 2012:
		if (name == "toAttack03") run("attack03");
		else if (name == "fromAttack03" || name == "attack02" || name == "toAttack01") run("attack01");
		else run(name == "idle01" && rnd() > 0.75f ? "idle02" : "idle01");
		break;
	default: break;
	}
}

void GDBeastSprite::update(float dt)
{
	if (!_playing || !_anim || _anim->frames <= 0 || _anim->delay <= 0.f) return;
	_elapsed += dt;
	const float total = _anim->delay * _anim->frames;
	int frame;
	if (_anim->looped)
	{
		if (_elapsed >= total) _elapsed = std::fmod(_elapsed, total);
		frame = std::min(_anim->frames - 1, (int)(_elapsed / _anim->delay));
	}
	else if (_elapsed >= total)
	{
		_playing = false;
		finished(_current);
		return;
	}
	else
		frame = std::min(_anim->frames - 1, (int)(_elapsed / _anim->delay));
	if (frame != _shown)
	{
		_shown = frame;
		showFrame(fmt::format("{}_{}_{:03d}.png", _s->prefix, _current, frame + 1));
	}
}
