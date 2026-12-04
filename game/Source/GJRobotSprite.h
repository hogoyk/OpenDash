#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "axmol/scene/Node.h"
#include "axmol/2d/Sprite.h"

// GD's GJRobotSprite (robot + spider icons, GJRobotSprite::init :511216): a CCPartAnimSprite posed per frame from Robot_/Spider_AnimDesc.plist,
// timings in objectDefinitions.plist ("Robot"/"Spider" -> animations). The node's origin is the robot's centre.
class GJRobotSprite : public ax::Node
{
  public:
	enum class Kind { Robot, Spider };

	static GJRobotSprite* create(Kind kind, int iconID);

	// GJRobotSprite::updateColors: every part = main, every secondary = secondary; the back parts
	// (customID back01/02/03) are dimmed to 0.7 (robot) / 0.5 (spider), truncated per channel.
	void setColors(ax::Color32 main, ax::Color32 secondary);

	// SpriteAnimationManager::runAnimation: no-op if `name` is already current.
	void runAnimation(const std::string& name);
	// CCAnimatedSprite::tweenToAnimation: every part Move/Scale/RotateTo's the target's first
	// frame over `duration`, then the animation runs. A repeat tween to the same name is ignored.
	void tweenToAnimation(const std::string& name, float duration);
	void stopTween() { _tweening = false; }
	void stopAnimations() { _tweening = false; _playing = false; }
	// SpriteAnimationManager::offsetCurrentAnimation: step the current animation forward.
	void offsetCurrentAnimation(float seconds) { _elapsed += seconds; }
	const std::string& currentAnimation() const { return _current; }
	// updateAnimationSpeed: multiplies the step of LOOPED animations only (CCRepeatForever::step
	// forwards the scaled dt; a non-looped Sequence calls update directly).
	void setAnimationSpeed(float speed) { _speed = speed; }

	// Glow outline (GJRobotSprite::init :511296-511347): one `*_glow_001` CCSpritePlus follower per part in a container at z -1, normal
	// alpha blend. showGlow/hideGlow only toggle the container (:510794 / :510813).
	void showGlow() { if (_glowLayer) _glowLayer->setVisible(true); }
	void hideGlow() { if (_glowLayer) _glowLayer->setVisible(false); }
	void setGlowColor(ax::Color32 c);   // updateGlowColor :510830
	// hideSecondary :510666: every secondary-colour layer and the head extra (+141) hidden
	void hideSecondary()
	{
		for (ax::Sprite* s : _secondaries)
			if (s) s->setVisible(false);
		if (_extra) _extra->setVisible(false);
	}

	ax::Sprite* part(int tag) { return tag >= 0 && tag < (int)_parts.size() ? _parts[tag] : nullptr; }
	int headTag() const { return _headTag; }

	// PlayerObject::animationFinished — fired when a non-looped animation ends.
	std::function<void(GJRobotSprite*, const std::string&)> onAnimationFinished;

	void update(float dt) override;

  private:
	struct PartPose
	{
		int tag = 0;
		ax::Vec2 pos;
		ax::Vec2 scale{1.f, 1.f};   // flip already folded in as a negative scale
		float rotation = 0.f;
		int z = 0;
	};
	struct AnimDef
	{
		int frames = 1;
		float delay = 0.f;
		bool looped = false;
		std::string singleFrame;    // "Robot_idle_001.png" for the single-frame entries
	};
	struct Shared
	{
		bool loaded = false;
		std::string animPrefix;                       // "Robot" / "Spider"
		std::vector<std::string> partTexture;         // by tag: "robot_01_03_001.png"
		std::vector<std::string> customID;            // by tag: "back01".. or ""
		std::map<std::string, std::vector<PartPose>> frames;   // "Robot_run_001.png" -> poses
		std::map<std::string, AnimDef> anims;         // "run" -> timing
	};
	static Shared& shared(Kind kind);

	bool init(Kind kind, int iconID);
	void setDisplayFrame(const std::string& frameName);
	std::string frameName(const std::string& anim, int index) const;
	void startAnimation(const std::string& name);

	Kind _kind = Kind::Robot;
	std::vector<ax::Sprite*> _parts;        // by tag
	std::vector<ax::Sprite*> _secondaries;  // by tag (child of the part, z -1)
	ax::Sprite* _extra = nullptr;           // head-only uncoloured overlay (spider_XX_01_extra)
	ax::Node* _glowLayer = nullptr;
	std::vector<ax::Sprite*> _glows;        // by tag, follows _parts[tag]
	void syncGlow();
	int _headTag = -1;

	std::string _current;
	const AnimDef* _def = nullptr;
	bool _playing = false;
	float _elapsed = 0.f;
	int _shownFrame = -1;
	float _speed = 1.f;

	bool _tweening = false;
	std::string _tweenTarget;
	float _tweenTime = 0.f, _tweenDuration = 0.f;
	std::vector<PartPose> _tweenFrom, _tweenTo;

};


// GD AnimatedGameObject (gd-ida-decomp.cpp :297856-307682): multi-part monsters 918, 1327, 1328, 1584, 2012 and the 919 BlackSludge hazard.
// Parts from <prefix>_AnimDesc.plist ("0" = blank part re-skinned every frame), timings from objectDefinitions.plist; secondary-colour sprite +187.
class GDBeastSprite : public ax::Node
{
  public:
	static bool isBeastID(int id) { return id == 918 || id == 919 || id == 1327 || id == 1328 || id == 1584 || id == 2012; }
	static GDBeastSprite* create(int objectID);

	void resetAnimation();                   // resetObject -> updateObjectAnimation (default + random offset)
	// the editor create button (EditorUI::getCreateBtn 0x1f1390 -> AnimatedGameObject::init 0x6449d8-0x644a3b): the
	// default animation's first pose, its actions stopped (no offset, no update)
	void showStatic();
	void playAnimationIndex(int index);      // AnimatedGameObject::playAnimation (Animate trigger 1585)
	void setColors(ax::Color32 main, ax::Color32 secondary, ax::Color32 glow);
	// AnimatedGameObject::setupChildSprites (2.2081 0x4a2fd0) parents the glow parts to the object's glow sprite (+0x5d0),
	// which key 96 (disable glow) never shows
	void setGlowEnabled(bool on) { if (_glowLayer && _glowLayer->isVisible() != on) _glowLayer->setVisible(on); }
	void update(float dt) override;
	// practice checkpoints (GD SavedSpecialObjectState: the animation an AnimatedGameObject plays)
	struct AnimState { std::string current; float elapsed = 0.f; bool playing = false; };
	AnimState animState() const { return {_current, _elapsed, _playing}; }
	void setAnimState(const AnimState& s);

  private:
	struct Pose
	{
		int tag = 0;
		ax::Vec2 pos;
		ax::Vec2 scale{1.f, 1.f};
		float rotation = 0.f;
		int z = 0;
		std::string texture;
	};
	struct Anim
	{
		int frames = 1;
		float delay = 0.f;
		bool looped = false;
	};
	struct Shared
	{
		bool loaded = false;
		std::string prefix, defaultAnim;
		std::vector<std::string> partTexture;   // by tag ("0" = blank)
		std::map<std::string, std::vector<Pose>> frames;
		std::map<std::string, Anim> anims;
	};
	static Shared& shared(const std::string& prefix);
	bool init(int objectID);
	void run(const std::string& name);
	void showFrame(const std::string& frameName);
	void finished(const std::string& name);
	void syncGlows();

	int _id = 0;
	Shared* _s = nullptr;
	std::vector<ax::Sprite*> _parts, _glows;
	std::vector<std::string> _partFrame;
	ax::Node* _glowLayer = nullptr;
	std::vector<ax::Sprite*> _colorTargets;   // +187 (and 2012's +319): the secondary colour
	std::string _current;
	const Anim* _anim = nullptr;
	float _elapsed = 0.f;
	int _shown = -1;
	bool _playing = false;
};
