#pragma once
#include "axmol/2d/Layer.h"
#include "axmol/platform/PlatformMacros.h"

namespace ax
{
	class Sprite;
}

// GD LoadingCircle (2.2091 0x78790): the spinning "loadingCircle.png" that marks a request in flight. Added to a node
// it starts spinning and fading in as soon as it enters the scene; fadeAndRemove ends it.
class LoadingCircle : public ax::Layer {
public:
	AX_SYNTHESIZE(ax::Sprite*, m_pCircle, Circle);

	static LoadingCircle* create();
	bool init();
	// LoadingCircle::show: onto m_parentLayer, else the running scene, at z 105
	void show();
	void onEnter() override;
	void fadeAndRemove();
	void removeMeAndCleanup();

	ax::Node* m_parentLayer = nullptr;   // GD m_parentLayer: where show() adds it
};
