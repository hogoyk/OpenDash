#pragma once

// Screens the CreatorLayer buttons open, implemented next to the layer that owns each screen
// (so CreatorLayer.cpp does not need to know how each one is built).
namespace ax { class Scene; }
class GJGameLevel;

namespace CreatorDestinations
{
	ax::Scene* leaderboards();   // onLeaderboards  -> LeaderboardsLayer   (LeaderboardsLayer.cpp)
	ax::Scene* gauntlets();      // onGauntlets     -> GauntletSelectLayer (GauntletSelectLayer.cpp)
	ax::Scene* mapPacks();       // onMapPacks      -> LevelBrowserLayer map packs (LevelBrowserLayer.cpp)
	ax::Scene* topLists();       // onTopLists      -> LevelBrowserLayer lists (LevelBrowserLayer.cpp)
	ax::Scene* myLevels();       // onMyLevels      -> LevelBrowserLayer my levels (LevelBrowserLayer.cpp)
	void showPaths();            // onPaths         -> GJPathsLayer popup (GJPathsLayer.cpp)
	void editLevel(GJGameLevel* level);   // LevelCell::onClick (a created level) -> EditLevelLayer (EditLevelLayer.cpp)
}
