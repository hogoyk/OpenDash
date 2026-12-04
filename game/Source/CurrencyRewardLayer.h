#pragma once

#include <functional>
#include <string>

#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Vector.h"

namespace ax
{
	class Label;
	class ParticleSystemQuad;
}

// GD CurrencySprite (gd-ida-decomp.cpp:537465-538600; PC init 0xa33e0). CurrencySpriteType: 1 orb (default), 2 star, 3 diamond,
// 9 demon key, 15 moon. Shard types 4-8 / 10-14 are NOT ported (create returns nullptr).
class CurrencySprite : public ax::Sprite
{
public:
	static CurrencySprite* create(int type, bool noGlow);
	bool init(int type, bool noGlow);
	~CurrencySprite() override;

	// CCSpritePlus followers (:61236 setPosition, :61271 setRotation): the glow follows position / rotation;
	// scale does not follow (+517 is cleared by createObjectsFull)
	void setPositionWithFollower(const ax::Vec2& p);
	void setRotationWithFollower(float r);
	ax::Node* _follower = nullptr;

	float _xVel = 0.f;      // +520
	float _yVel = 0.f;      // +524
	float _speed = 0.f;     // +528 homing speed (starts 0: no move on the first homing frame)
	float _timer = 0.f;     // +532 m_remaining: free flight while > 0
	int _count = 1;         // +536 currency units this sprite carries
	ax::ParticleSystemQuad* _particle = nullptr;   // +540 fireball trail
	int _type = 1;          // +544
	ax::Vec2 _target;       // +548
	ax::Sprite* _glow = nullptr;   // +556 m_burstSprite (retained)
};

// GD CurrencyRewardLayer (PC init 0x9fe60): the reward icons burst out of `start`, bounce, then home in on the counters
// at the top right. Display only: the stats were already awarded (the counters start at stat - amount).
class CurrencyRewardLayer : public ax::Layer
{
public:
	static CurrencyRewardLayer* create(int orbs, int stars, int moons, int diamonds, int special1Type, int special1Count,
									   int special2Type, int special2Count, ax::Vec2 start, int rewardType, float yOffset, float time);
	// OpenDash's old entry point (RewardUnlockLayer): orbs / stars / diamonds from the screen centre, time 1.0
	static CurrencyRewardLayer* create(int orbs, int stars, int diamonds);

	bool init(int orbs, int stars, int moons, int diamonds, int special1Type, int special1Count, int special2Type,
			  int special2Count, ax::Vec2 start, int rewardType, float yOffset, float time);
	~CurrencyRewardLayer() override;
	void update(float dt) override;

	// CurrencyRewardDelegate::currencyWillExit (+316 m_delegate)
	std::function<void(CurrencyRewardLayer*)> _delegate;

	// CurrencySprite::spriteTypeToStat (:537694): the GameStatsManager stat of a special currency type
	static std::string spriteTypeToStat(int type);

private:
	void createObjects(int type, int count, ax::Vec2 start, float delay);   // createObjectsFull without a sprite
	void pulseSprite(ax::Node* sprite);
	void incrementCount(ax::Label* label, ax::Node* icon, int& shown, int count);

	ax::Vector<CurrencySprite*> _objects;          // +320
	ax::Label* _orbsLabel = nullptr;              // +324
	ax::Label* _starsLabel = nullptr;             // +328
	ax::Label* _moonsLabel = nullptr;             // +332
	ax::Label* _diamondsLabel = nullptr;          // +336
	ax::Label* _special1Label = nullptr;          // +340
	ax::Label* _special2Label = nullptr;          // +344
	ax::Node* _orbsSprite = nullptr;              // +348
	ax::Node* _starsSprite = nullptr;             // +352
	ax::Node* _moonsSprite = nullptr;             // +356
	ax::Node* _diamondsSprite = nullptr;          // +360
	ax::Node* _special1Sprite = nullptr;          // +364
	ax::Node* _special2Sprite = nullptr;          // +368
	ax::Node* _normalBatch = nullptr;             // +372 (z 2)
	ax::Node* _additiveBatch = nullptr;           // +376 (z 1, GL_SRC_ALPHA / GL_ONE)
	int _orbs = 0, _stars = 0, _moons = 0, _diamonds = 0, _special1 = 0, _special2 = 0;   // +380..+400 shown
	float _elapsed = 0.f;                         // +404
	float _time = 1.f;                            // +412
	ax::Vec2 _orbsTarget, _starsTarget, _moonsTarget, _diamondsTarget, _special1Target, _special2Target;   // +416..+456
	bool _explosionPlayed = false;                // +464
	bool _initDone = false;                       // +465
	ax::Node* _counterNode = nullptr;             // +468
	int _counterCount = 0;                        // +472
	int _rewardType = 0;                          // +476
	int _special1Type = 0, _special2Type = 0;     // the special labels' tags
};
