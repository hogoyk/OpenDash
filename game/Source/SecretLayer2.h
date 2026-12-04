#pragma once
#include "axmol/2d/Layer.h"

namespace ax
{
class Scene;
}

// The Vault of Secrets (2.2091 SecretLayer2). Ported: the scene, background, title, back button and the music. Not ported: the
// Keymaster's message threads, the code input with its submit / door / challenge buttons and the achievement checks.
class SecretLayer2 : public ax::Layer {
public:
	CREATE_FUNC(SecretLayer2);
	static ax::Scene* scene();
	bool init() override;
	void onBack();

private:
	bool _exiting = false;   // m_exiting
};
