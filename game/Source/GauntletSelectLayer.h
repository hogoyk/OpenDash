#pragma once

#include <memory>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

#include "GauntletNode.h"

class BoomScrollLayer;
class LoadingCircle;
class MenuItemSpriteExtra;
class TextArea;

namespace ax
{
	class Scene;
}

// GD GauntletSelectLayer (2.209 init 0x2fb0f0): "The Lost Gauntlets" carousel, three per page in a BoomScrollLayer.
// Not ported: the unlock animation chain, the completed-gauntlet chest claim and the gauntlet 8 dialog chain.
class GauntletSelectLayer : public ax::Layer
{
public:
	static ax::Scene* scene();
	static GauntletSelectLayer* create();

	// GameManager +0x45c (last opened gauntlet) / GameLevelManager +0xc5 / +0x3ec (an unlock's page), session-only
	static void setLastGauntlet(int gauntletID);
	static void requestUnlockPage(int gauntletID);

	bool init();
	~GauntletSelectLayer() override;
	void onExit() override;

	// get_gauntlets results (LevelManagerDelegate of GD's getGauntlets)
	void loadLevelsFinished(const std::vector<GauntletPack>& packs);
	void loadLevelsFailed();

private:
	void requestGauntlets();
	void setupGauntlets();
	void goToPage(int page, bool instant);
	void onPlay(int gauntletID);
	void onPrev();
	void onNext();
	void onRefresh();
	void onInfo();
	void onBack();

	int _page = 0;
	int _pageCount = 0;
	bool _blockPlay = false;   // +0x1f8: a page move is running, play is blocked for 0.3 s
	bool _busy = false;        // +0x1d9: a gauntlet is being opened
	bool _exiting = false;     // m_exiting: set by onBack, the sheet is removed on the way out
	LoadingCircle* _loading = nullptr;
	TextArea* _error = nullptr;
	MenuItemSpriteExtra* _refreshBtn = nullptr;
	MenuItemSpriteExtra* _prevBtn = nullptr;
	MenuItemSpriteExtra* _nextBtn = nullptr;
	BoomScrollLayer* _scroll = nullptr;
	std::shared_ptr<bool> _alive = std::make_shared<bool>(true);
};
