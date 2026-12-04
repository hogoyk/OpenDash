#pragma once

enum IconType : int {
	kIconTypeCube		= 0,
	kIconTypeShip		= 1,
	kIconTypeBall		= 2,
	kIconTypeUfo		 = 3,
	kIconTypeWave		= 4,
	kIconTypeRobot	   = 5,
	kIconTypeSpider	  = 6,
	kIconTypeSwing	   = 7,
	kIconTypeJetpack	 = 8,
	kIconTypeDeathEffect = 98,
	kIconTypeSpecial	 = 99,
};

enum GameObjectType : int
{
	kGameObjectTypeSolid = 0,
	kGameObjectTypeHazard = 2,
	kGameObjectTypeInverseGravityPortal = 3,
	kGameObjectTypeNormalGravityPortal = 4,
	kGameObjectTypeShipPortal = 5,
	kGameObjectTypeCubePortal = 6,
	kGameObjectTypeDecoration = 7,
	kGameObjectTypeYellowJumpPad = 8,
	kGameObjectTypePinkJumpPad = 9,
	kGameObjectTypeGravityPad = 10,
	kGameObjectTypeYellowJumpRing = 11,
	kGameObjectTypePinkJumpRing = 12,
	kGameObjectTypeGravityRing = 13,
	kGameObjectTypeInverseMirrorPortal = 14,
	kGameObjectTypeNormalMirrorPortal = 15,
	kGameObjectTypeBallPortal = 16,
	kGameObjectTypeRegularSizePortal = 17,
	kGameObjectTypeMiniSizePortal = 18,
	kGameObjectTypeUfoPortal = 19,
	kGameObjectTypeModifier = 20,
	kGameObjectTypeBreakable = 21,     // 143
	kGameObjectTypeSecretCoin = 22,
	kGameObjectTypeDualPortal = 23,
	kGameObjectTypeSoloPortal = 24,
	kGameObjectTypeSlope = 25,
	kGameObjectTypeWavePortal = 26,
	kGameObjectTypeRobotPortal = 27,
	kGameObjectTypeTeleportPortal = 28,
	kGameObjectTypeGreenRing = 29,
	kGameObjectTypeCollectible = 30,
	kGameObjectTypeUserCoin = 31,
	kGameObjectTypeDropRing = 32,
	kGameObjectTypeSpiderPortal = 33,
	kGameObjectTypeRedJumpPad = 34,
	kGameObjectTypeRedJumpRing = 35,
	kGameObjectTypeCustomRing = 36,
	kGameObjectTypeDashRing = 37,
	kGameObjectTypeGravityDashRing = 38,
	kGameObjectTypeCollisionObject = 39,
	kGameObjectTypeSpecial = 40,
	// 2.2 additions
	kGameObjectTypeSwingPortal = 41,
	kGameObjectTypeGravityTogglePortal = 42,
	kGameObjectTypeSpiderOrb = 43,
	kGameObjectTypeSpiderPad = 44,
	kGameObjectTypeTeleportOrb = 46,   // 3027 (ringJump :160071)
};

// GD's scoped enums, so functions can take GD's parameter types
enum class PlayerButton {
	Jump = 1,
	Left = 2,
	Right = 3,
};
enum class GhostType {
	Disabled = 0,
	Enabled = 1,
};

// CCDirector::popSceneWithTransition's PopTransition (libcocos2d 0xc2440: 1 = CCTransitionMoveInT, else CCTransitionFade)
enum PopTransition : int {
	kPopTransitionFade = 0,
	kPopTransitionShop = 1,
};
