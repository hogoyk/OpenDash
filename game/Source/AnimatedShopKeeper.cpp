#include "AnimatedShopKeeper.h"

#include <cstdio>
#include <new>

#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/platform/FileUtils.h"
#include "fmt/format.h"

#include "GameToolbox/audio.h"
#include "GameToolbox/rand.h"

USING_NS_AX;

namespace
{
	// MSVC rand() / 32767
	float rand01() { return (float)GameToolbox::randomInt(0, 32767) / 32767.f; }

	// AnimDesc / objectDefinitions values are strings: "{0, -20.5}", "0.08", "17"
	Vec2 parsePoint(const Value& v)
	{
		float x = 0.f, y = 0.f;
		std::sscanf(v.asString().c_str(), " {%f , %f}", &x, &y);
		return {x, y};
	}

	// the GD plists start with a CRLF before "<?xml"
	ValueMap loadPlist(std::string_view file)
	{
		auto fu = FileUtils::getInstance();
		std::string data = fu->getStringFromFile(fu->fullPathForFilename(file));
		size_t start = data.find('<');
		if (start == std::string::npos)
			return {};
		return fu->getValueMapFromData(data.data() + start, (int)(data.size() - start));
	}

	const Value* find(const ValueMap& m, const char* key)
	{
		auto it = m.find(key);
		return it == m.end() ? nullptr : &it->second;
	}
}

// CCAnimatedSprite::loadType -> CCPartAnimSprite::initWithAnimDesc + SpriteAnimationManager::loadAnimations
AnimatedShopKeeper::Shared& AnimatedShopKeeper::shared(const std::string& prefix)
{
	static std::map<std::string, Shared> s_all;
	Shared& s = s_all[prefix];
	if (s.loaded)
		return s;
	s.loaded = true;
	s.prefix = prefix;
	ValueMap desc = loadPlist(prefix + "_AnimDesc.plist");
	if (auto used = find(desc, "usedTextures"); used && used->getType() == Value::Type::MAP)
	{
		const ValueMap& tex = used->asValueMap();
		s.partTexture.assign(tex.size(), "0");
		for (size_t i = 0; i < tex.size(); i++)
		{
			auto tv = find(tex, fmt::format("texture_{}", i).c_str());
			if (!tv)
				continue;
			const ValueMap& t = tv->asValueMap();
			int tag = find(t, "tag") ? find(t, "tag")->asInt() : (int)i;
			if (tag < 0)
				continue;
			if (tag >= (int)s.partTexture.size())
				s.partTexture.resize(tag + 1, "0");
			if (auto tx = find(t, "texture"))
				s.partTexture[tag] = tx->asString();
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
				if (!sv)
					continue;
				const ValueMap& d = sv->asValueMap();
				Pose p;
				p.tag = find(d, "tag") ? find(d, "tag")->asInt() : (int)i;
				p.pos = find(d, "position") ? parsePoint(*find(d, "position")) : Vec2(0.f, 0.f);
				const Vec2 sc = find(d, "scale") ? parsePoint(*find(d, "scale")) : Vec2(1.f, 1.f);
				const Vec2 fl = find(d, "flipped") ? parsePoint(*find(d, "flipped")) : Vec2(0.f, 0.f);
				p.scale = {fl.x != 0.f ? -sc.x : sc.x, fl.y != 0.f ? -sc.y : sc.y};
				p.rotation = find(d, "rotation") ? find(d, "rotation")->asFloat() : 0.f;
				p.z = find(d, "zValue") ? find(d, "zValue")->asInt() : 0;
				if (auto tx = find(d, "texture"))
					p.texture = tx->asString();
				poses.push_back(std::move(p));
			}
			s.frames[std::string(frameName)] = std::move(poses);
		}
	}
	ValueMap defs = loadPlist("objectDefinitions.plist");
	if (auto def = find(defs, prefix.c_str()); def && def->getType() == Value::Type::MAP)
		if (auto anims = find(def->asValueMap(), "animations"); anims && anims->getType() == Value::Type::MAP)
			for (auto& [name, v] : anims->asValueMap())
			{
				const ValueMap& a = v.asValueMap();
				if (!find(a, "frames"))
					continue;   // "static" (singleFrame)
				Anim d;
				d.frames = find(a, "frames")->asInt();
				if (auto dl = find(a, "delay"))
					d.delay = dl->asFloat();
				s.anims[std::string(name)] = d;
			}
	return s;
}

AnimatedShopKeeper* AnimatedShopKeeper::create(int shopType)
{
	auto ret = new (std::nothrow) AnimatedShopKeeper();
	if (ret && ret->init(shopType))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// AnimatedShopKeeper::init (inline in GJShopLayer::init 0x3af9b0): the type's definition, m_idleInt2 = rand * 5 + 10,
// m_idleInt1 = 2 * rand + 1 (one rand() used twice); the manager's actions are stopped until startAnimating
bool AnimatedShopKeeper::init(int shopType)
{
	if (!Node::init())
		return false;
	_type = shopType;
	const char* prefix = shopType == 1 ? "GJShopKeeper2" : shopType == 2 ? "GJShopKeeper3" : shopType == 3 ? "GJShopKeeper4"
					   : shopType == 4 ? "GJShopKeeper5" : "GJShopKeeper";
	_s = &shared(prefix);
	if (_s->partTexture.empty() || _s->anims.empty())
		return false;
	_idleInt2 = (int)(rand01() * 5.f + 10.f);
	const float r = rand01();
	_idleInt1 = (int)(r + r + 1.f);

	setCascadeOpacityEnabled(true);
	setCascadeColorEnabled(true);
	auto cache = SpriteFrameCache::getInstance();
	auto hold = [&](const std::string& name) {
		if (name.empty() || name == "0" || _frames.count(name))
			return;
		if (auto f = cache->getSpriteFrameByName(name))
			_frames[name] = f;
	};
	for (const auto& t : _s->partTexture)
		hold(t);
	for (const auto& [name, poses] : _s->frames)
		for (const Pose& p : poses)
			hold(p.texture);
	const size_t n = _s->partTexture.size();
	_parts.assign(n, nullptr);
	_partFrame.assign(n, "");
	for (size_t i = 0; i < n; i++)
	{
		const std::string& tex = _s->partTexture[i];
		Sprite* part = nullptr;
		if (tex != "0")
			if (auto f = frame(tex))
			{
				part = Sprite::createWithSpriteFrame(f);
				_partFrame[i] = tex;
			}
		if (!part)
			part = Sprite::create();
		part->setStretchEnabled(false);
		part->setCascadeOpacityEnabled(true);
		part->setVisible(false);
		addChild(part, 0);
		_parts[i] = part;
	}
	// the default animation (idle00) is loaded and its actions stopped: its first pose shows until startAnimating
	showFrame(fmt::format("{}_idle00_001.png", _s->prefix));
	scheduleUpdate();
	return true;
}

SpriteFrame* AnimatedShopKeeper::frame(const std::string& name)
{
	auto it = _frames.find(name);
	return it == _frames.end() ? nullptr : it->second.get();
}

void AnimatedShopKeeper::runAnimation(const std::string& name)
{
	auto it = _s->anims.find(name);
	if (it == _s->anims.end())
		return;
	_current = name;
	_anim = &it->second;
	_elapsed = 0.f;
	_playing = true;
	showFrame(fmt::format("{}_{}_{:03d}.png", _s->prefix, name, 1));
	_shown = 0;
}

// CCPartAnimSprite::setDisplayFrame (0x49e50): every part of the frame placed, re-skinned and shown, the rest hidden
void AnimatedShopKeeper::showFrame(const std::string& frameName)
{
	auto it = _s->frames.find(frameName);
	if (it == _s->frames.end())
		return;
	std::vector<bool> used(_parts.size(), false);
	for (const Pose& p : it->second)
	{
		if (p.tag < 0 || p.tag >= (int)_parts.size() || !_parts[p.tag])
			continue;
		Sprite* part = _parts[p.tag];
		if (!p.texture.empty() && p.texture != "0" && p.texture != _partFrame[p.tag])
			if (auto f = frame(p.texture))
			{
				part->setSpriteFrame(f);
				_partFrame[p.tag] = p.texture;
			}
		part->setPosition(p.pos);
		part->setScaleX(p.scale.x);
		part->setScaleY(p.scale.y);
		part->setRotation(p.rotation);
		if (part->getLocalZOrder() != p.z)
			reorderChild(part, p.z);
		part->setVisible(true);
		used[p.tag] = true;
	}
	for (size_t i = 0; i < _parts.size(); i++)
		if (_parts[i] && !used[i])
			_parts[i]->setVisible(false);
}

// the non-looped CCAnimate + animationFinished callback of SpriteAnimationManager::executeAnimation
void AnimatedShopKeeper::update(float dt)
{
	if (!_playing || !_anim || _anim->frames <= 0 || _anim->delay <= 0.f)
		return;
	_elapsed += dt;
	if (_elapsed >= _anim->delay * (float)_anim->frames)
	{
		_playing = false;
		animationFinished(_current);
		return;
	}
	const int frame = std::min(_anim->frames - 1, (int)(_elapsed / _anim->delay));
	if (frame != _shown)
	{
		_shown = frame;
		showFrame(fmt::format("{}_{}_{:03d}.png", _s->prefix, _current, frame + 1));
	}
}

// 0x3b6240
void AnimatedShopKeeper::startAnimating()
{
	runAnimation("idle00");
}

// 0x3b5fa0: grunt01..03 in turn (volume 0.65), react01
void AnimatedShopKeeper::playReactAnimation()
{
	if (_reacting)
		return;
	if (++_gruntIndex > 3)
		_gruntIndex = 1;
	GameToolbox::playEffect(fmt::format("grunt0{}.ogg", _gruntIndex), 0.65f);
	runAnimation("react01");
	_reacting = true;
	++_reactCount;
}

// 0x3b62d0
void AnimatedShopKeeper::animationFinished(const std::string& key)
{
	--_idleInt1;
	--_idleInt2;
	if (key == "react01")
		_reacting = false;
	if (key != "idle03" && _idleInt2 <= 0 && _type != 4)
	{
		_looking = false;
		_idleInt2 = (int)(rand01() * 5.f + 10.f);
		runAnimation("idle03");
		return;
	}
	if (key != "idle00" || _idleInt1 > 0)
	{
		if (key == "idle03" && !_looking && rand01() > 0.6f)
		{
			runAnimation("idle03");
			_looking = true;
			return;
		}
		runAnimation("idle00");
		return;
	}
	runAnimation(rand01() <= 0.9f || _type == 4 ? "idle02" : "idle01");
	_idleInt1 = (int)(rand01() * 3.f + 2.f);
}
