#pragma once

#include <memory>

namespace ax
{
	class Scene;
}
struct GJLevelList;

// GD LevelListLayer (init gd-ida-decomp.cpp:723688-724427): a LevelBrowserLayer of the list's levels
// (search type 25, str = list id) under the list's header; see LevelBrowserLayer::createForList.
namespace LevelListLayer
{
	ax::Scene* scene(const std::shared_ptr<GJLevelList>& list);
}
