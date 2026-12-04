#include "LevelListLayer.h"

#include "LevelBrowserLayer.h"
#include "axmol/scene/Scene.h"

ax::Scene* LevelListLayer::scene(const std::shared_ptr<GJLevelList>& list)
{
	auto scene = ax::Scene::create();
	scene->addChild(LevelBrowserLayer::createForList(list));
	return scene;
}
