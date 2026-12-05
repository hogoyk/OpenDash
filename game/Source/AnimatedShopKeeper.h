#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/base/RefPtr.h"
#include "axmol/scene/Node.h"

namespace ax
{
	class Sprite;
	class SpriteFrame;
}

// GD 2.2091 AnimatedShopKeeper (a CCAnimatedSprite, 0x300 bytes; init inline in GJShopLayer::init 0x3af9b0): a part
// animation (CCPartAnimSprite) from GJShopKeeper[2-5]_AnimDesc.plist, timings in objectDefinitions.plist. Every
// animation is non-looped; animationFinished picks the next idle. The node's origin is the part sprite's origin.
class AnimatedShopKeeper : public ax::Node
{
public:
	// AnimatedShopKeeper::create(ShopType): 0 GJShopKeeper, 1 GJShopKeeper2, 2 GJShopKeeper3, 3 GJShopKeeper4,
	// 4 GJShopKeeper5
	static AnimatedShopKeeper* create(int shopType);

	void startAnimating();        // 0x3b6240
	void playReactAnimation();    // 0x3b5fa0
	void update(float dt) override;

	int _type = 0;                // +0x2e8 m_type
	int _idleInt1 = 0;            // +0x2ec m_idleInt1
	int _idleInt2 = 0;            // +0x2f0 m_idleInt2
	bool _looking = false;        // +0x2f4 m_looking
	bool _reacting = false;       // +0x2f5 m_reacting
	int _reactCount = 0;          // +0x2f8 m_reactCount
	int _gruntIndex = 0;          // +0x2fc m_gruntIndex

private:
	struct Pose
	{
		int tag = 0;
		ax::Vec2 pos;
		ax::Vec2 scale{1.f, 1.f};   // flip folded in as a negative scale
		float rotation = 0.f;
		int z = 0;
		std::string texture;
	};
	struct Anim
	{
		int frames = 1;
		float delay = 0.f;
	};
	struct Shared
	{
		bool loaded = false;
		std::string prefix;
		std::vector<std::string> partTexture;   // by tag ("0" = blank, skinned by the frames)
		std::map<std::string, std::vector<Pose>> frames;
		std::map<std::string, Anim> anims;
	};
	static Shared& shared(const std::string& prefix);

	bool init(int shopType);
	// SpriteAnimationManager::overridePrio + runAnimation
	void runAnimation(const std::string& name);
	void showFrame(const std::string& frameName);
	void animationFinished(const std::string& key);   // 0x3b62d0

	ax::SpriteFrame* frame(const std::string& name);

	Shared* _s = nullptr;
	// the part frames, held from init like GD's loaded animations (the shop's sheet is unloaded in its onExit)
	std::map<std::string, ax::RefPtr<ax::SpriteFrame>> _frames;
	std::vector<ax::Sprite*> _parts;
	std::vector<std::string> _partFrame;
	std::string _current;
	const Anim* _anim = nullptr;
	float _elapsed = 0.f;
	int _shown = -1;
	bool _playing = false;
};
