#pragma once

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/Layer.h"
#include "DropDownLayer.h"
#include "MoreOptionsLayer.h"

class GDMenu;
class MenuItemSpriteExtra;
class MenuItemToggler;
class GDTextInput;
namespace ax
{
	class Label;
}

// The "Graphics" popup of the PC game, VideoOptionsLayer (2.2081 init 0x376b60): a 360x260 GJ_square01 box over black 75, with
// Fullscreen / Borderless / Borderless Fix toggles, resolution and texture quality pickers, Back / Apply, "Advanced" (MoreVideoOptionsLayer).
class VideoOptionsLayer : public ax::LayerColor
{
public:
	static VideoOptionsLayer* create();
	void show();
	void onClose();

private:
	bool init() override;
	void toggleResolution();
	void updateResolution(int index);
	void updateTextureQuality(int quality);
	void onApply();

	ax::Layer* _mainLayer = nullptr;            // +0x240
	GDMenu* _buttonMenu = nullptr;              // +0x220
	MenuItemSpriteExtra* _resPrev = nullptr;    // +0x278
	MenuItemSpriteExtra* _resNext = nullptr;    // +0x280
	ax::Label* _windowedLabel = nullptr;        // +0x288 "Windowed Resolution"
	ax::Label* _resLabel = nullptr;             // +0x290
	ax::Label* _qualityLabel = nullptr;         // +0x298
	int _textureQuality = 0;                    // +0x2a0
	std::vector<int> _resolutions;              // +0x2a8 resolution keys that fit the display
	MenuItemToggler* _borderlessToggle = nullptr;     // +0x2b0
	ax::Label* _borderlessLabel = nullptr;            // +0x2b8
	MenuItemToggler* _borderlessFixToggle = nullptr;  // +0x2c0
	ax::Label* _borderlessFixLabel = nullptr;         // +0x2c8
	bool _fullscreen = false;                   // +0x2d0
	bool _borderless = false;                   // +0x2d1
	bool _borderlessFix = false;                // +0x2d2
	int _currentResolution = -1;                // +0x2d4 index into _resolutions
};

// "Advanced Video Options" (PC MoreVideoOptionsLayer::init 0x378c20): Vertical Sync, Smooth Fix,
// Show FPS and Unlock FPS toggles (two per row, 48 apart) plus the target-FPS box shown with Unlock FPS.
class MoreVideoOptionsLayer : public ax::LayerColor
{
public:
	static MoreVideoOptionsLayer* create();
	void show();
	void onClose();

private:
	struct Page
	{
		ax::Layer* layer = nullptr;
		std::vector<ax::Node*> objects;
		int count = 0;
	};

	bool init() override;
	void addToggle(const char* label, const char* key, const char* info);
	Page& pageData(int page);
	void goToPage(int page);
	void onToggle(MenuItemToggler* sender);
	void updateFPSButtons();
	void onApplyFPS();

	ax::Layer* _mainLayer = nullptr;
	GDMenu* _buttonMenu = nullptr;
	int _page = -1;               // m_page
	int _toggleCount = 0;         // m_toggleCount
	int _pageCount = 0;           // m_pageCount
	std::map<int, Page> _pages;
	std::map<int, std::string> _variables;   // tag -> game variable
	std::map<int, std::string> _info;
	MenuItemSpriteExtra* _prevButton = nullptr;
	MenuItemSpriteExtra* _nextButton = nullptr;
	GDTextInput* _fpsInput = nullptr;
	std::vector<ax::Node*> _fpsNodes;
};

// The "Support" drop-down (OptionsLayer "Help" button -> layerHidden -> SupportLayer::create(); PC customSetup 0x4c8560): Links / Contact / SFX
// over Privacy / ToS, "Low Detail Mode" checkbox (GameManager +669), credit logos, faint "blockbite" hint.
class SupportLayer : public DropDownLayer
{
public:
	static SupportLayer* create();
	void onLowDetail();
	void onEmail();

private:
	bool init(ax::Node* scrollLayer, const char* label, float height = 220.f) override;
};

// CCDirector::toggleShowFPS(show, "chatFont.fnt", (0,0)) (libcocos2d.dll 0xbff40, update 0xbfd90):
// "FPS: %i" in chatFont at 0.5, anchored top-left at (1, H), recounted every 0.1 s as frames / time.
namespace FPSDisplay
{
	void apply();    // show or hide per gv 0115
	void detach();   // drop the label (before a texture reload purges its font)
}

// Side effects of toggling a game variable that act at once (Smooth Fix 0023, FPS label 0115, Fast Menu 0168). Call
// after the variable is written; MoreOptionsLayer and GameSettingsLayer both use it.
void applyGameVariableSideEffects(const std::string& key);

// cocos2d::CCLabelBMFont::limitLabelWidth as RobTop wrote it (gd-ida-decomp limitLabelWidth)
void gdLimitLabelWidth(ax::Label* label, float width, float defaultScale, float minScale);
