#pragma once
#include "base/Director.h"

// Reaches the engine director's protected scene stack and cleanup flag (GD's CCDirector keeps both public).
class AltDirector : public ax::Director
{
public:
	static AltDirector* getInstance() { return static_cast<AltDirector*>(ax::Director::getInstance()); }

	const ax::Vector<ax::Scene*>& getScenesStack() const { return _scenesStack; }
	void setSendCleanupToScene(bool cleanup) { _sendCleanupToScene = cleanup; }
};
