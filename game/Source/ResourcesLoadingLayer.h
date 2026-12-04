#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "axmol/2d/Layer.h"

namespace ax
{
class Label;
class Scene;
}

// The first scene: makes sure Geometry Dash's resources are on the search path, then hands over to LoadingLayer.
// A build that ships them passes straight through; otherwise the player's own install is found (GDInstall) or asked for.
// On Android that is the installed Geometry Dash app, or an APK file the player picks.
class ResourcesLoadingLayer : public ax::Layer
{
public:
	CREATE_FUNC(ResourcesLoadingLayer);
	static ax::Scene* scene();
	bool init() override;

private:
	// a folder dialog running on its own thread; the scene polls it
	struct Pick
	{
		std::atomic<bool> done{false};
		std::string folder;
	};

	ax::Label* _status = nullptr;
	std::shared_ptr<Pick> _pick;

	void showStatus(const std::string& text);
	void continueToLoading();
	// puts the install's Resources (and its icons subfolder) on the search path, remembers it and goes on
	void useInstall(const std::string& gdFolder);
	void askForInstall();
	void startPick();

	// Android: the assets of an APK the player picked, copied into OpenDash's folder
	bool _copying = false;
	bool useCopiedAssets();
	void askForApk();
};
