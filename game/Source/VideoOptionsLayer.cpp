namespace ax { extern bool g_axSmoothFix; extern bool g_axFastMenu; extern bool g_axDrawDivide; extern unsigned g_axLoopsSinceDraw; extern float g_axLoopDtSinceDraw; }   // axmol Director (OpenDash patch): GD Smooth Fix
#include "VideoOptionsLayer.h"
#include "ODEnv.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "AlertLayer.h"
#include "AppDelegate.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameManager.h"
#include "LoadingLayer.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "MenuLayer.h"
#include "PopupLayer.h"
#include "GDTextInput.h"
#include "GameToolbox/getTextureString.h"

#include <cmath>
#include <fmt/format.h>
#include <fmt/printf.h>

#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/Application.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/base/Scheduler.h"
#include "axmol/platform/RenderView.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"
#include "axmol/rhi/DriverContext.h"
#include "axmol/rhi/DriverBase.h"
#include "PlayLayer.h"

USING_NS_AX;

static const Color32 kWhite(255, 255, 255, 255);
static const Color32 kGrey(166, 166, 166, 255);   // GeometryDash.exe .rdata 0x529b90

void gdLimitLabelWidth(Label* label, float width, float defaultScale, float minScale)
{
	label->setScale(1.f);
	const float cw = label->getContentSize().width;
	float scale = label->getScale();
	if (cw > width && width > 0.f) scale = width / cw;
	if (defaultScale != 0.f && defaultScale <= scale) scale = defaultScale;
	if (minScale != 0.f && minScale >= scale) scale = minScale;
	label->setScale(scale);
}

// FLAlertLayer::init: the black layer swallows every touch and key while it is up
static void blockInput(LayerColor* layer, std::function<void()> onEscape)
{
	auto block = PointerEventListener::create();
	block->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	block->onPointerDown = [](PointerEvent*) { return true; };
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(block, layer);
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [onEscape](KeyboardEvent* e) {
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_F11)
			return;   // the global fullscreen key still works
		e->stopPropagation();
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE)
			onEscape();
	};
	layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, layer);
}

static Vec2 toMenuSpace(Node* menu, Node* layer, Vec2 p)
{
	return menu->convertToNodeSpace(layer->convertToWorldSpace(p));
}

// =============================== VideoOptionsLayer ===============================

VideoOptionsLayer* VideoOptionsLayer::create()
{
	auto ret = new (std::nothrow) VideoOptionsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// OpenDash (not in GD): the Graphics info panel behind the info button of Video Options - what the renderer is actually
// doing (API, GPU, shader language, resolution, pixel ratio, texture quality, frame rate), read when the button is pressed.
static std::string graphicsInfoText()
{
	using namespace ax::rhi;
	auto dir = Director::getInstance();
	auto view = dir->getRenderView();
	auto drv = DriverContext::currentDriver();
	std::string api;
	switch (DriverContext::currentDriverType())
	{
	case DriverType::WebGPU: api = "WebGPU"; break;
	case DriverType::Vulkan: api = "Vulkan"; break;
	case DriverType::D3D12: api = "Direct3D 12"; break;
	case DriverType::D3D11: api = "Direct3D 11"; break;
	case DriverType::Metal: api = "Metal"; break;
#ifdef __EMSCRIPTEN__
	case DriverType::OpenGL: api = "WebGL 2"; break;
#else
	case DriverType::OpenGL: api = "OpenGL"; break;
#endif
	default: api = "?"; break;
	}
	std::string gpu = drv ? drv->getRenderer() : std::string();
	std::string extra;
#ifdef __EMSCRIPTEN__
	// the browser knows the GPU's name better than the API strings ("WebGPU" / "WebKit WebGL")
	char buf[512] = {0};
	EM_ASM({
		var g = Module.odGpuAdapter || '';
		if (!g || $2) {
			try {
				var c = document.createElement('canvas').getContext('webgl2');
				var d = c && c.getExtension('WEBGL_debug_renderer_info');
				if (d) g = c.getParameter(d.UNMASKED_RENDERER_WEBGL);
			} catch (e) {}
		}
		var ua = navigator.userAgent.match(new RegExp('(Firefox|Edg|OPR|Chrome|Safari)/([0-9]+)'));   // (no backslashes in EM_ASM)
		var s = g + '|' + (ua ? ua[1].replace('Edg', 'Edge').replace('OPR', 'Opera') + ' ' + ua[2] : '') + '|' +
			(Module.odWebGPUWhy || '') + '|' + (window.devicePixelRatio || 1) + '|' + (navigator.hardwareConcurrency || 0);
		stringToUTF8(s, $0, $1);
	}, buf, (int)sizeof(buf), DriverContext::isOpenGL() ? 1 : 0);
	std::vector<std::string> f;
	for (std::string_view v = buf;;)
	{
		const auto bar = v.find('|');
		f.emplace_back(v.substr(0, bar));
		if (bar == std::string_view::npos) break;
		v.remove_prefix(bar + 1);
	}
	f.resize(5);
	if (!f[0].empty()) gpu = f[0];
	if (DriverContext::isOpenGL())
		extra += fmt::format("WebGPU: <cr>{}</c>\n", f[2].empty() ? "not used" : f[2]);
	extra += fmt::format("Browser: <cy>{}</c>   CPU threads: <cy>{}</c>\n", f[1].empty() ? "?" : f[1], f[4]);
	const std::string dpr = f[3];
#else
	const std::string dpr = fmt::format("{:g}", view ? view->getRenderScale() : 1.f);
#endif
	std::string shader = drv ? drv->getShaderVersion() : std::string();
	if (shader.empty() && DriverContext::isOpenGL()) shader = "GLSL";
	const Vec2 rs = view ? view->getRenderSize() : Vec2();
	const Vec2 ws = view ? view->getWindowSize() : Vec2();
	const Vec2 ds = view ? view->getDesignResolutionSize() : Vec2();
	static const char* kQ[] = {"Auto", "Low", "Medium", "High"};
	const int q = GameManager::getInstance()->_texQuality;
	const float interval = dir->getAnimationInterval();
	const std::string target = interval > 0.f && 1.f / interval < 10000.f ? fmt::format("{:.0f}", 1.f / interval) : "unlimited";
	return fmt::format(
		"API: <cg>{}</c>   Shaders: <cg>{}</c>\n"
		"GPU: <cl>{}</c>\n"
		"{}"
		"Render: <cy>{}x{}</c> px   Window: <cy>{}x{}</c> (CSS px)   Pixel ratio: <cy>{}</c>\n"
		"Design: <cy>{:.0f}x{:.0f}</c>   Content scale: <cy>{:g}</c>\n"
		"Textures: <cy>{}</c> ({})   Max texture: <cy>{}</c>\n"
		"FPS: <cy>{:.0f}</c>   Target: <cy>{}</c>   VSync: <cy>{}</c>",
		api, shader.empty() ? "?" : shader, gpu.empty() ? "?" : gpu, extra, (int)rs.x, (int)rs.y, (int)ws.x, (int)ws.y, dpr,
		ds.x, ds.y, dir->getContentScaleFactor(), kQ[q >= 0 && q <= 3 ? q : 0],
		dir->getContentScaleFactor() >= 4.f ? "uhd" : dir->getContentScaleFactor() >= 2.f ? "hd" : "sd",
		drv ? drv->getMaxTextureSize() : 0, dir->getFrameRate(), target,
		GameManager::getInstance()->getGameVariable("0030") ? "on" : "off");
}

bool VideoOptionsLayer::init()
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 75)))
		return false;
	blockInput(this, [this]() { onClose(); });   // keyBackClicked -> onClose
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	auto gm = GameManager::getInstance();
	_fullscreen = !gm->getGameVariable("0025");
#ifdef __EMSCRIPTEN__
	_fullscreen = EM_ASM_INT({ return (Module.odIsFullscreen && Module.odIsFullscreen()) ? 1 : 0; }) != 0;   // the browser's
#endif
	_borderless = gm->getGameVariable("0170");
	_borderlessFix = gm->getGameVariable("0175");

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({360.f, 260.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(cx, cy);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Video Options");
	title->setPosition(cx, (cy + 130.f) - 14.f);
	_mainLayer->addChild(title);
	title->setScale(0.7f);

	// windowed resolutions that fit the display (keys 1-27); the saved one becomes the current index
	const Size display = gm->resolutionForKey(-1);
	for (int key = 1; key <= 27; key++)
	{
		const Size r = gm->resolutionForKey(key);
		if (r.width <= display.width && r.height <= display.height)
		{
			_resolutions.push_back(key);
			if (key == gm->_resolutionKey)
				_currentResolution = (int)_resolutions.size() - 1;
		}
	}
#if defined(__EMSCRIPTEN__) || defined(AX_PLATFORM_MOBILE)
	// the web build always renders at the page's full size in real pixels (CSS size x devicePixelRatio), a phone /
	// tablet at its whole screen: one entry, the display size (resolutionForKey -> the canvas in pixels), not pickable
	_resolutions.clear();
	_currentResolution = -1;
#endif
	if (_resolutions.empty())
		_resolutions.push_back(99);   // the display size
	if (_currentResolution == -1)
		_currentResolution = (int)_resolutions.size() - 1;

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	// toggles: check 0.7, label width 100 then scale 0.5 (bigFont), 8 right of the box
	auto toggle = [this](const char* text, bool on, Vec2 pos, std::function<void()> cb, Label** outLabel) {
		Label* label = nullptr;
		auto t = createToggleButton(text, [cb](MenuItemToggler*) { cb(); }, on, _buttonMenu, pos, _mainLayer, 0.7f, 0.f,
									100.f, {8.f, 0.f}, "bigFont.fnt", false, &label);
		gdLimitLabelWidth(label, 100.f, 0.f, 0.f);
		label->setScale(0.5f);
		if (outLabel) *outLabel = label;
		return t;
	};
	const Vec2 fsPos(cx - 65.f, cy + 85.f);
	Label* fsLabel = nullptr;
#ifdef __EMSCRIPTEN__
	// the web build: the browser's fullscreen, switched right away (it must happen inside the tap / click); the page
	// then resizes and the game re-lays itself out (AppDelegate opendash_web_resize)
	auto fsToggle = toggle("Fullscreen", _fullscreen, fsPos, [this]() {
		_fullscreen = !_fullscreen;
		EM_ASM({ if (Module.odToggleFullscreen) Module.odToggleFullscreen(); });
	}, &fsLabel);
#else
	auto fsToggle = toggle("Fullscreen", _fullscreen, fsPos, [this]() { _fullscreen = !_fullscreen; toggleResolution(); }, &fsLabel);
#endif
	(void)fsToggle;
	_borderlessToggle = toggle("Borderless", _borderless, fsPos + Vec2(-24.f, -37.f),
							   [this]() { _borderless = !_borderless; toggleResolution(); }, &_borderlessLabel);
	_borderlessFixToggle = toggle("Fix", _borderlessFix, fsPos + Vec2(116.f, -37.f),
								  [this]() { _borderlessFix = !_borderlessFix; }, &_borderlessFixLabel);

	_resLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "9999x9999");
	_mainLayer->addChild(_resLabel);
	_resLabel->setPosition(cx, cy - 8.f);
	_qualityLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Quality");
	_mainLayer->addChild(_qualityLabel);
	_qualityLabel->setPosition(cx, cy - 66.f);
	auto texTitle = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Texture Quality");
	_mainLayer->addChild(texTitle);
	texTitle->setPosition(_qualityLabel->getPosition() + Vec2(0.f, 25.f));
	_windowedLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Windowed Resolution");
	_mainLayer->addChild(_windowedLabel);
	_windowedLabel->setPosition(_resLabel->getPosition() + Vec2(0.f, 25.f));
	texTitle->setScale(0.8f);
	_windowedLabel->setScale(0.8f);

	auto arrow = [this](const char* frame, Vec2 at, std::function<void()> cb) {
		auto b = MenuItemSpriteExtra::create(frame, [cb](Node*) { cb(); });
		_buttonMenu->addChild(b);
		b->setPosition(toMenuSpace(_buttonMenu, _mainLayer, at));
		b->setSizeMult(2.f);
		return b;
	};
	_resPrev = arrow("edit_leftBtn_001.png", _resLabel->getPosition() + Vec2(-70.f, 0.f),
					 [this]() { updateResolution(_currentResolution - 1); });
	_resNext = arrow("edit_rightBtn_001.png", _resLabel->getPosition() + Vec2(70.f, 0.f),
					 [this]() { updateResolution(_currentResolution + 1); });
	arrow("edit_leftBtn_001.png", _qualityLabel->getPosition() + Vec2(-70.f, 0.f),
		  [this]() { updateTextureQuality(_textureQuality - 1); });
	arrow("edit_rightBtn_001.png", _qualityLabel->getPosition() + Vec2(70.f, 0.f),
		  [this]() { updateTextureQuality(_textureQuality + 1); });

	// Back / Apply: ButtonSprite(width 80, scale 1, absolute, goldFont, GJ_button_01) 55 either side
	const Vec2 bottom(cx, (cy - 130.f) + 23.f);
	auto btn = [this](const char* text, Vec2 at, std::function<void()> cb) {
		auto spr = ButtonSprite::create(text, 80, 0, 1.f, true, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 0.f);
		auto b = MenuItemSpriteExtra::create(spr, [cb](Node*) { cb(); });
		_buttonMenu->addChild(b);
		b->setPosition(toMenuSpace(_buttonMenu, _mainLayer, at));
	};
	btn("Back", bottom + Vec2(-55.f, 0.f), [this]() { onClose(); });
	btn("Apply", bottom + Vec2(55.f, 0.f), [this]() { onApply(); });

	auto close = MenuItemSpriteExtra::create("GJ_closeBtn_001.png", [this](Node*) { onClose(); });
	close->setSizeMult(1.5f);
	_buttonMenu->addChild(close);
	close->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx - 180.f) + 5.f, (cy + 130.f) - 5.f}));

	updateTextureQuality(gm->_texQuality);
	updateResolution(_currentResolution);

	// "Advanced": ButtonSprite(width 60, scale 0.6, goldFont, GJ_button_04, height 25) in the top-right
	auto advSpr = ButtonSprite::create("Advanced", 60, 0, 0.6f, false, GameToolbox::getTextureString("goldFont.fnt"),
									   GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
	auto adv = MenuItemSpriteExtra::create(advSpr, [](Node*) { MoreVideoOptionsLayer::create()->show(); });
	_buttonMenu->addChild(adv);
	adv->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx + 180.f) - 48.f, (cy + 130.f) - 20.f}));

	// OpenDash: Graphics info (bottom-right corner, GD's info icon) - see graphicsInfoText
	auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoSpr->setScale(0.8f);
	auto info = MenuItemSpriteExtra::create(infoSpr, [](Node*) {
		AlertLayer::create("Graphics", graphicsInfoText(), "OK", 430.f, nullptr)->show();
	});
	_buttonMenu->addChild(info);
	info->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx + 180.f) - 22.f, (cy - 130.f) + 22.f}));
	return true;
}

void VideoOptionsLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

void VideoOptionsLayer::onClose()
{
	removeFromParentAndCleanup(true);
}

// VideoOptionsLayer::updateTextureQuality: 0 Auto, 1 Low, 2 Medium, 3 High (wrapping)
void VideoOptionsLayer::updateTextureQuality(int quality)
{
	if (quality > 3) quality = 0;
	else if (quality < 0) quality = 3;
	_textureQuality = quality;
	static const char* kNames[] = {"Auto", "Low", "Medium", "High"};
	_qualityLabel->setString(kNames[quality]);
	gdLimitLabelWidth(_qualityLabel, 100.f, 0.75f, 0.f);
}

// VideoOptionsLayer::updateResolution: "%ix%i" of the picked key (wrapping)
void VideoOptionsLayer::updateResolution(int index)
{
	const int n = (int)_resolutions.size();
	if (index >= n) index = 0;
	else if (index < 0) index = n - 1;
	_currentResolution = index;
	const Size r = GameManager::getInstance()->resolutionForKey(_resolutions[index]);
	_resLabel->setString(fmt::sprintf("%ix%i", (int)r.width, (int)r.height));
	gdLimitLabelWidth(_resLabel, 100.f, 0.75f, 0.f);
	toggleResolution();
}

// VideoOptionsLayer::toggleResolution (PC 0x378230): fullscreen greys out and disables the windowed
// resolution picker; Borderless works only in fullscreen, Borderless Fix only with both.
void VideoOptionsLayer::toggleResolution()
{
	const Color32 res = _fullscreen ? kGrey : kWhite;
	_resLabel->setColor(res);
	_windowedLabel->setColor(res);
	for (auto b : {_resPrev, _resNext})
	{
		b->setEnabled(!_fullscreen);
		b->getSprite()->setColor(res);
	}
#ifdef __EMSCRIPTEN__
	// the web build: the render resolution is the page's (read-only)
	_windowedLabel->setString("Render Resolution");
	for (auto b : {_resPrev, _resNext})
	{
		b->setEnabled(false);
		b->getSprite()->setColor(kGrey);
	}
#endif
#ifdef __EMSCRIPTEN__
	const bool desktopFs = false;   // (no borderless / fix on the web)
#else
	const bool desktopFs = _fullscreen;
#endif
	const Color32 bl = desktopFs ? kWhite : kGrey;
	_borderlessToggle->setEnabled(desktopFs);
	_borderlessToggle->_offButton->getSprite()->setColor(bl);
	_borderlessToggle->_onButton->getSprite()->setColor(bl);
	_borderlessLabel->setColor(bl);
	const bool fixOn = desktopFs && _borderless;
	const Color32 fx = fixOn ? kWhite : kGrey;
	_borderlessFixToggle->setEnabled(fixOn);
	_borderlessFixToggle->_offButton->getSprite()->setColor(fx);
	_borderlessFixToggle->_onButton->getSprite()->setColor(fx);
	_borderlessFixLabel->setColor(fx);
}

// VideoOptionsLayer::onApply (PC 0x378490)
void VideoOptionsLayer::onApply()
{
	auto gm = GameManager::getInstance();
	const int key = _resolutions[_currentResolution];
	const bool same = gm->getGameVariable("0025") != _fullscreen && gm->getGameVariable("0170") == _borderless &&
					  gm->getGameVariable("0175") == _borderlessFix && gm->_resolutionKey == key &&
					  gm->_texQuality == _textureQuality;
	if (same)
	{
		AlertLayer::create("Graphics", "No changes have been made.", "OK", 250.f, nullptr)->show();
		return;
	}
	const bool qualityChanged = gm->contentScaleForQuality() != [&]() {
		const int keep = gm->_texQuality;
		gm->_texQuality = _textureQuality;
		const float s = gm->contentScaleForQuality();
		gm->_texQuality = keep;
		return s;
	}();
	gm->_resolutionKey = key;
	gm->_texQuality = _textureQuality;
	gm->_mediumQuality = gm->isMedium();
	gm->setGameVariable("0025", !_fullscreen);
	gm->setGameVariable("0170", _borderless);
	gm->setGameVariable("0175", _borderlessFix);
	gm->save();
#ifdef __EMSCRIPTEN__
	// the web build downloads only the chosen quality's texture pack: remember the choice and reload the page once
	// the save is in IndexedDB (auto = medium)
	const int q = gm->_texQuality == 1 ? 1 : gm->_texQuality == 3 ? 3 : 2;
	const int loaded = gm->isLow() ? 1 : gm->isHigh() ? 3 : 2;   // (on the web: the pack this page loaded)
	if (q != loaded)
	{
		EM_ASM({
			try { localStorage.setItem('opendash_quality', String($0)); } catch (e) {}
			var go = function() { location.reload(); };
			if (Module.odSyncfs) Module.odSyncfs(go); else FS.syncfs(false, go);
		}, q);
		return;
	}
#endif

	// an empty scene, then 0.1 s later the window changes and the game reloads: everything if the
	// texture scale changed (LoadingLayer purges and reloads the sheets), else back to the menu
	auto scene = Scene::create();
	auto runner = Node::create();
	scene->addChild(runner);
	runner->runAction(Sequence::create(DelayTime::create(0.1f), CallFunc::create([qualityChanged]() {
		AppDelegate::applyWindowSettings();
		Director::getInstance()->replaceScene(qualityChanged ? LoadingLayer::scene() : MenuLayer::scene());
	}), nullptr));
	Director::getInstance()->replaceScene(scene);
}

// =============================== MoreVideoOptionsLayer ===============================

MoreVideoOptionsLayer* MoreVideoOptionsLayer::create()
{
	auto ret = new (std::nothrow) MoreVideoOptionsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool MoreVideoOptionsLayer::init()
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 75)))
		return false;
	blockInput(this, [this]() { onClose(); });
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({360.f, 260.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(cx, cy);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Advanced Video Options");
	title->setPosition(cx, (cy + 130.f) - 16.f);
	_mainLayer->addChild(title);
	title->setScale(0.6f);

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	addToggle("Vertical Sync", "0030", "Fixes screen tearing in fullscreen mode. Can cause issues in windowed mode.");
	addToggle("Smooth Fix", "0023",
			  "Makes some optimizations that can reduce lag. Disable if game speed becomes inconsistent.");
	addToggle("Show FPS", "0115", "Shows frames per second while playing.");
	addToggle("Unlock FPS", "0116",
			  "Lets you set a custom target frames per second. Automatically disabled when vertical sync is enabled.");

	// the target FPS: "FPS" (bigFont 0.4) over a 100x30 square02_small (opacity 100), the input on it
	// and an Apply button 90 to the right - shown only with Unlock FPS
	const Vec2 base((cx - 180.f) + 75.f, (cy - 130.f) + 35.f);
	auto fpsLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "FPS");
	fpsLabel->setScale(0.4f);
	fpsLabel->setPosition(base + Vec2(0.f, 25.f));
	_mainLayer->addChild(fpsLabel);
	_fpsNodes.push_back(fpsLabel);
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	box->setOpacity(100);
	box->setContentSize({100.f, 30.f});
	_mainLayer->addChild(box, -1);
	box->setPosition(base);
	_fpsNodes.push_back(box);
	// CCTextInputNode(100, 50, "FPS", bigFont): z 20, max label scale 0.7 within 200, 8 characters of
	// "0123456789.", placeholder (120,170,240) at 0.5 (PC MoreVideoOptionsLayer::init 0x379105-0x379256)
	_fpsInput = GDTextInput::create(100.f, 50.f, "FPS", "bigFont.fnt");
	_mainLayer->addChild(_fpsInput, 20);
	_fpsInput->setPosition(base);
	_fpsInput->setMaxLabelScale(0.7f);
	_fpsInput->setMaxLabelWidth(200.f);
	_fpsInput->setCharLimit(8);
	_fpsInput->setAllowedChars("0123456789.");
	_fpsInput->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
	_fpsInput->setLabelPlaceholderScale(0.5f);
	_fpsNodes.push_back(_fpsInput);
	const float fps = std::max(60.f, GameManager::getInstance()->_customFPS);
	_fpsInput->setString(std::floor(fps) == fps ? fmt::format("{}", (int)fps) : fmt::sprintf("%.03f", fps));
	auto applySpr = ButtonSprite::create("Apply", 40, 0, 0.5f, false, GameToolbox::getTextureString("bigFont.fnt"),
										 GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
	auto apply = MenuItemSpriteExtra::create(applySpr, [this](Node*) { onApplyFPS(); });
	_buttonMenu->addChild(apply);
	_fpsNodes.push_back(apply);
	apply->setPosition(toMenuSpace(_buttonMenu, _mainLayer, base + Vec2(90.f, 0.f)));
	updateFPSButtons();

	auto close = MenuItemSpriteExtra::create("GJ_closeBtn_001.png", [this](Node*) { onClose(); });
	close->setSizeMult(1.5f);
	_buttonMenu->addChild(close);
	close->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx - 180.f) + 5.f, (cy + 130.f) - 5.f}));

	_prevButton = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { goToPage(_page - 1); });
	_buttonMenu->addChild(_prevButton);
	_prevButton->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {0.f + 24.f, cy}));
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setFlippedX(true);
	_nextButton = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { goToPage(_page + 1); });
	_buttonMenu->addChild(_nextButton);
	_nextButton->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {win.x - 24.f, cy}));
	goToPage(0);
	return true;
}

void MoreVideoOptionsLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

void MoreVideoOptionsLayer::onClose()
{
	GameManager::getInstance()->save();
	removeFromParentAndCleanup(true);
}

MoreVideoOptionsLayer::Page& MoreVideoOptionsLayer::pageData(int page)
{
	Page& p = _pages[page];
	if (!p.layer)
	{
		p.layer = Layer::create();
		_mainLayer->addChild(p.layer);
	}
	return p;
}

// MoreVideoOptionsLayer::addToggle (PC 0x379720; nextPosition: left W/2 - 135, right W/2 + 35, first
// row H/2 + 60, 48 per row; check 0.8, label 0.5 within 110)
void MoreVideoOptionsLayer::addToggle(const char* label, const char* key, const char* info)
{
	const int idx = _toggleCount++;
	const float f = std::floor((float)(idx / 10));
	const int page = f > 0.f ? (int)f : 0;
	_pageCount = std::max(_pageCount, page);
	const int tag = std::atoi(key);
	_variables[tag] = key;

	const Vec2 win = Director::getInstance()->getVisibleSize();
	Page& p = pageData(page);
	const int count = p.count;
	Vec2 pos(((count + 1) & 1) ? win.x * 0.5f - 135.f : win.x * 0.5f + 35.f, win.y * 0.5f + 60.f);
	if (count + 1 > 2)
		pos.y -= (float)(48 * (int)std::floor((float)count * 0.5f));

	auto toggler = createToggleButton(label, [this](MenuItemToggler* t) { onToggle(t); },
									  GameManager::getInstance()->getGameVariable(key), _buttonMenu, pos, p.layer, 0.8f,
									  0.5f, 110.f, {8.f, 0.f}, "bigFont.fnt", false);
	toggler->setTag(tag);
	toggler->setSizeMult(1.f);
	p.count++;
	p.objects.push_back(toggler);
	toggler->setVisible(false);
	p.layer->setVisible(false);

	if (info)
	{
		_info[tag] = info;
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.5f);
		auto infoBtn = MenuItemSpriteExtra::create(icon, [this, tag](Node*) {
			AlertLayer::create("Info", _info[tag], "OK", 300.f, nullptr)->show();
		});
		fitItemToScaledSprite(infoBtn);
		infoBtn->setSizeMult(2.f);
		infoBtn->setTag(tag);
		_buttonMenu->addChild(infoBtn);
		infoBtn->setPosition(toggler->getPosition() + Vec2(-18.f, 16.f));
		p.objects.push_back(infoBtn);
		infoBtn->setVisible(false);
	}
}

void MoreVideoOptionsLayer::goToPage(int page)
{
	int pg = page > _pageCount ? 0 : (page < 0 ? _pageCount : page);
	if (pg == _page)
		return;
	if (_pages.count(_page))
	{
		for (Node* n : _pages[_page].objects) n->setVisible(false);
		_pages[_page].layer->setVisible(false);
	}
	if (_pages.count(pg))
	{
		for (Node* n : _pages[pg].objects) n->setVisible(true);
		_pages[pg].layer->setVisible(true);
	}
	_page = pg;
	_prevButton->setVisible(pg > 0);
	_nextButton->setVisible(_page < _pageCount);
}

// MoreVideoOptionsLayer::onToggle (PC 0x37a5b0): flip the variable, then apply it
void MoreVideoOptionsLayer::onToggle(MenuItemToggler* sender)
{
	auto it = _variables.find(sender->getTag());
	if (it == _variables.end())
		return;
	auto gm = GameManager::getInstance();
	const char* key = it->second.c_str();
	gm->toggleGameVariable(key);
	const std::string k = key;
	if (k == "0030")
		applyGameVariableSideEffects(k);
	else if (k == "0023")
	{
		// PlatformToolbox::toggleSmoothFix: the frame delta snaps to the animation interval within 10%
		ax::g_axSmoothFix = gm->getGameVariable("0023");
	}
	else if (k == "0115")
	{
		FPSDisplay::apply();
	}
	else if (k == "0116")
	{
		gm->updateCustomFPS();
		updateFPSButtons();
	}
}

// MoreVideoOptionsLayer::updateFPSButtons: the FPS box only with Unlock FPS
void MoreVideoOptionsLayer::updateFPSButtons()
{
	const bool on = GameManager::getInstance()->getGameVariable("0116");
	for (Node* n : _fpsNodes)
		n->setVisible(on);
	_fpsInput->setVisible(on);
	if (!on) _fpsInput->detach();
}

// MoreVideoOptionsLayer::onApplyFPS (Android :1593, PC 0x37b020): at least 60, written back as an
// integer when whole, else with 3 decimals
void MoreVideoOptionsLayer::onApplyFPS()
{
	float v = std::stof(fmt::sprintf("%.03f", std::atof(_fpsInput->getString().c_str())));
	if (v < 60.f) v = 60.f;
	_fpsInput->setString(std::floor(v) == v ? fmt::format("{}", (int)std::floor(v)) : fmt::sprintf("%.03f", v));
	auto gm = GameManager::getInstance();
	gm->_customFPS = v;
	gm->updateCustomFPS();
}

// =============================== MoreOptionsLayer ===============================

MoreOptionsLayer* MoreOptionsLayer::create()
{
	auto ret = new (std::nothrow) MoreOptionsLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool MoreOptionsLayer::init()
{
	if (!LayerColor::initWithColor(Color32(0, 0, 0, 75)))
		return false;
	blockInput(this, [this]() { onClose(); });   // keyBackClicked -> onClose
	_mainLayer = Layer::create();
	addChild(_mainLayer);

	const Vec2 win = Director::getInstance()->getVisibleSize();
	const float cx = win.x * 0.5f, cy = win.y * 0.5f;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	bg->setContentSize({400.f, 280.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(cx, cy);

	_title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Options");
	_title->setPosition(cx, (cy + 140.f) - 16.f);
	_mainLayer->addChild(_title);
	_title->setScale(0.7f);

	_buttonMenu = GDMenu::create();
	_mainLayer->addChild(_buttonMenu, 10);

	// Gameplay (PC 2.2081 list, init 0x373740; strings read from GeometryDash.exe)
	addToggle("Auto-Retry", "0026", "Restarts level upon death automatically.");
	addToggle("Enable Faster Reset", "0052", "Restarts in 0.5s instead of 1.0s upon death.");
	addToggle("Click Between Steps", "0177",
			  "Toggles substeps on, allowing you to click in-between the default normal steps. This may affect performance.");
	addToggle("Click On Steps", "0176",
			  "Allows you to click on every step, regardless of your refresh rate. This is beneficial for users below 240 Hz.");
	addToggle("Lock Cursor In-Game", "0128", "Locks and hides cursor during gameplay.");
	addToggle("Flip 2-Player\nControls", "0010", "Flips which side controls which player during 2-player mode.");
	addToggle("Always Limit\nControls", "0011", "Limits player 1 controls to one side even when dual mode is inactive.");
	addToggle("Disable Thumbstick", "0028", "Disables mouse movement when using a controller thumbstick.");
	addToggle("Enable\nQuick Keys", "0163",
			  "Enables some quick temporary bindings until full customization later. Use 'R' for reset, 'CTRL + R' for full "
			  "reset, and 'P' to toggle hitboxes in Practice mode.");
	offsetToNextPage();
	// Visual
	addToggle("Show Cursor In-Game", "0024", "Shows cursor and pause button during gameplay.");
	addToggle("Hide Attempts", "0135", "Hides the attempt counter when playing levels.");
	addToggle("Flip Pause Button", "0015", "Flips the location of the pause button.");
	addToggle("Disable Portal Guide", "0129", "Disables extra indicators on portals.");
	addToggle("Enable Orb Guide", "0130", "Enables extra indicators on orbs.");
	addToggle("Disable Orb Scale", "0140", "Disables the scaling effect on all orbs.");
	addToggle("Disable Trigger\nOrb Scale", "0141", "Disables the scaling effect on only trigger orbs.");
	addToggle("Disable Shake", "0172", "Disables shake effects.");
	addToggle("Disable Explosion\nShake", "0014", "Disables the shake effect that happens upon death.");
	addToggle("Disable Gravity\nEffect", "0072", "Disables the effect that happens upon changing gravity.");
	addToggle("Default Mini Icon", "0060", "Sets player icon in mini mode to default.");
	addToggle("Switch Spider\nTeleport Color", "0061",
			  "Toggles between main and secondary color for the teleport effect in spider mode.");
	addToggle("Switch Dash\nFire Color", "0062",
			  "Toggles between main and secondary color for the fire effect from dash orbs.");
	addToggle("Switch Wave\nTrail Color", "0096", "Toggles between main and secondary color for the trail in wave mode.");
	addToggle("Hide Playtest Text", "0174", "Hides text in the top left when using start positions or ignore damage.");
	addToggle("Hitbox On Death", "0179", "Shows hitboxes upon death in both normal and practice mode.");
	offsetToNextPage();
	// Practice
	addToggle("Hide Practice Buttons", "0071", "Hides the checkpoint buttons shown in practice mode.");
	addToggle("Hide Attempts", "0134", "Hides the attempt counter when playing levels in practice mode.");
	addToggle("Enable Auto-Checkpoints", "0027", "Places checkpoints automatically in practice mode.");
	addToggle("Enable Quick\nCheckpoints", "0068", "Tries to place checkpoints more often in practice mode.");
	addToggle("Enable Death Effect", "0100", "Shows death effects in practice mode.");
	addToggle("Enable Normal Music\nIn Editor", "0125", "Plays normal music in sync to editor levels in practice mode.");
	addToggle("Show Hitboxes", "0166", "Shows hitboxes while in practice mode.");
	addToggle("Disable Player Hitbox", "0171",
			  "Disables the player's hitbox in practice mode\n(if hitboxes are shown).");
	offsetToNextPage();
	// Performance
	addToggle("Increase Draw Capacity", "0066",
			  "Increases draw capacity for batch nodes at level start. Can improve performance on some levels, but may cause "
			  "issues on low-end devices.");
	addToggle("Enable Low Detail", "0108", "Enables low detail mode on levels that support it automatically.");
	addToggle("Disable High Object\nAlert", "0082", "Removes the alert shown when starting levels with a high object count.");
	addToggle("Enable Extra LDM", "0136",
			  "Removes glow and enter effects while in low detail mode. Levels without LDM show LDM Lite.");
	addToggle("Increase Maximum\nLevels", "0042",
			  "Increases maximum locally saved levels from 10 to 100. This refers to level data, not statistics. Enabling this "
			  "can make your save file considerably larger, so keeping the option off is recommended for quicker saving.");
	addToggle("Disable Level Saving", "0119",
			  "Saves level statistics as usual, but levels need to be redownloaded every time you restart the game. Makes "
			  "saving and loading faster.");
	addToggle("Save Gauntlets", "0127",
			  "Saves gauntlet levels locally so they do not have to be redownloaded. Increases save time but helpful if you "
			  "have poor connection.");
	addToggle("Disable Shader\nAnti-Aliasing", "0155", "Disables anti-aliasing on shader effects.");
	offsetToNextPage();
	// Audio
	addToggle("Change Custom Songs\nLocation", "0033",
			  "Saves custom songs in a different directory. May fix custom songs not working.");
	addToggle("Disable Song Alert", "0083", "Removes the alert shown when starting levels without the song downloaded.");
	addToggle("No Song Limit", "0018", "Stops automatic deletion of custom songs. This is done by default to save space.");
	addToggle("Reduce Quality\n(Read Info)", "0142",
			  "Lowers audio sampling rate from 44100 Hz to 24000 Hz. Requires restarting to take effect.");
	addToggle("Audio Fix 01", "0159",
			  "Increases the audio buffer size, which may fix certain issues. Do not enable if audio is working fine. Causes "
			  "a slight more audio delay. Requires restarting to take effect.");
	offsetToNextPage();
	// Other
	addToggle("More Comments", "0094", "Shows more comments per page. Why not?");
	addToggle("Load Comments", "0090", "Loads comments automatically.");
	addToggle("New Completed Filter", "0073",
			  "Makes completed levels filter based only on percentage from update 2.1. Useful to rebeat levels for Mana Orbs.");
	addToggle("Increase Local Levels\nPer Page", "0093", "Increases created and saved levels per page from 10 to 20.");
	addToggle("Manual Level Order", "0084",
			  "Places new levels last in the saved levels list. Useful if you want to manually move levels to the top.");
	addToggle("Percentage Decimals", "0126", "Shows decimals in level progress.");
	addToggle("Show Leaderboard\nPercentage", "0099",
			  "Toggles viewing the leaderboard percentage you have on levels. To upload your level progress to the level "
			  "leaderboard, you need to replay levels completed before 2.11.");
	addToggle("Do Not...", "0095", "Does not do anything... Well, nothing useful.");
	addToggle("Confirm Exit", "0167", "Adds an extra confirmation window when exiting levels.");
	addToggle("Fast\nMenu", "0168", "Makes transitions between menu pages faster.");
	// OpenDash's own options (a page after Other; game variable ids from 9001, clear of GD's)
	addToggle("Unlock Demon\nLevels", "9001",
			  "Unlocks demon levels without the required Secret Coins.");
	addToggle("Unlock All\nIcons", "9002",
			  "Unlocks all icons and effects in the icon kit.");
	addToggle("Unlock All\nColors", "9003", "Unlocks all colors in the icon kit.");

	// Audio page (5): the song browser (GJSongBrowser is not ported), DEBUG (FMOD status - no FMOD here) and
	// the Music Offset field. Positions: PC init 0x374150-0x374900.
	Page& audio = pageData(5);
	auto songSpr = Sprite::createWithSpriteFrameName("GJ_savedSongsBtn_001.png");
	auto songBtn = MenuItemSpriteExtra::create(songSpr, [](Node*) { /* onSongBrowser: GJSongBrowser not ported */ });
	songBtn->setSizeMult(1.2f);
	_buttonMenu->addChild(songBtn);
	songBtn->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx + 200.f) - 36.f, ((cy - 140.f) + 36.f) + 2.f}));
	audio.objects.push_back(songBtn);
	songBtn->setVisible(false);

	auto debugSpr = ButtonSprite::create("DEBUG", 70, 0, 0.6f, false, GameToolbox::getTextureString("goldFont.fnt"),
										 GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
	auto debugBtn = MenuItemSpriteExtra::create(debugSpr, [](Node*) { /* onFMODDebug: no FMOD engine here */ });
	_buttonMenu->addChild(debugBtn);
	debugBtn->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {cx + 40.f, (cy - 140.f) + 30.f}));
	audio.objects.push_back(debugBtn);
	debugBtn->setVisible(false);

	// Parental controls (Other page, 6): ParentalOptionsLayer is not ported
	Page& other = pageData(6);
	auto parentSpr = Sprite::createWithSpriteFrameName("GJ_profileButton_001.png");
	parentSpr->setScale(0.8f);
	auto parentBtn = MenuItemSpriteExtra::create(parentSpr, [](Node*) { /* onParental: ParentalOptionsLayer not ported */ });
	parentBtn->setSizeMult(1.2f);
	_buttonMenu->addChild(parentBtn);
	parentBtn->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx + 200.f) - 36.f, (cy - 140.f) + 36.f}));
	other.objects.push_back(parentBtn);
	parentBtn->setVisible(false);

	// "Music Offset (MS)": bigFont 0.4 over a 100x30 square02_small (opacity 100) with the input on it
	const Vec2 base((cx - 200.f) + 75.f, (cy - 140.f) + 35.f);
	auto offLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Music Offset (MS)");
	offLabel->setScale(0.4f);
	offLabel->setPosition(base + Vec2(0.f, 25.f));
	_mainLayer->addChild(offLabel);
	audio.objects.push_back(offLabel);
	offLabel->setVisible(false);
	auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0.f, 0.f, 40.f, 40.f));
	box->setOpacity(100);
	box->setContentSize({100.f, 30.f});
	_mainLayer->addChild(box, -1);
	box->setPosition(base);
	audio.objects.push_back(box);
	box->setVisible(false);
	// CCTextInputNode(100, 50, "Offset", ..., bigFont) z 20: max label scale 0.7 within 200, 4 characters of
	// "0123456789-", placeholder (120,170,240) at 0.5
	_offsetInput = GDTextInput::create(100.f, 50.f, "Offset", "bigFont.fnt");
	_mainLayer->addChild(_offsetInput, 20);
	_offsetInput->setPosition(base);
	_offsetInput->setMaxLabelScale(0.7f);
	_offsetInput->setMaxLabelWidth(200.f);
	_offsetInput->setCharLimit(4);
	_offsetInput->setAllowedChars("0123456789-");
	_offsetInput->setLabelPlaceholderColor(Color32(120, 170, 240, 255));
	_offsetInput->setLabelPlaceholderScale(0.5f);
	audio.objects.push_back(_offsetInput);
	_offsetInput->setVisible(false);
	if (int offset = GameManager::getInstance()->_musicOffset)
		_offsetInput->setString(fmt::format("{}", offset));

	auto close = MenuItemSpriteExtra::create("GJ_closeBtn_001.png", [this](Node*) { onClose(); });
	close->setSizeMult(1.5f);
	_buttonMenu->addChild(close);
	close->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx - 200.f) + 5.f, (cy + 140.f) - 5.f}));

	_prevButton = MenuItemSpriteExtra::create("GJ_arrow_01_001.png", [this](Node*) { goToPage(_page - 1); });
	_buttonMenu->addChild(_prevButton);
	_prevButton->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {0.f + 20.f, cy}));
	_prevButton->setSizeMult(1.5f);
	auto nextSpr = Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
	nextSpr->setFlippedX(true);
	_nextButton = MenuItemSpriteExtra::create(nextSpr, [this](Node*) { goToPage(_page + 1); });
	_buttonMenu->addChild(_nextButton);
	_nextButton->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {win.x - 20.f, cy}));
	_nextButton->setSizeMult(1.5f);

	// PC only: "Keys" (GJ_button_04, goldFont 0.6, width 70, height 25) in the top-right corner, always shown
	auto keysSpr = ButtonSprite::create("Keys", 70, 0, 0.6f, false, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_04.png"), 25.f);
	auto keysBtn = MenuItemSpriteExtra::create(keysSpr, [](Node*) { /* onKeybindings: KeybindingsLayer not ported */ });
	_buttonMenu->addChild(keysBtn);
	keysBtn->setPosition(toMenuSpace(_buttonMenu, _mainLayer, {(cx + 200.f) - 35.f, (cy + 140.f) - 20.f}));

	goToPage(0);
	return true;
}

void MoreOptionsLayer::show()
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);
	setVisible(true);
}

// MoreOptionsLayer::onClose (:361480): the music offset field is read back, then the layer goes
void MoreOptionsLayer::onClose()
{
	auto gm = GameManager::getInstance();
	if (_offsetInput)
	{
		_offsetInput->detach();
		gm->_musicOffset = std::atoi(_offsetInput->getString().c_str());
	}
	gm->save();
	removeFromParentAndCleanup(true);
}

MoreOptionsLayer::Page& MoreOptionsLayer::pageData(int page)
{
	Page& p = _pages[page];
	if (!p.layer)
	{
		p.layer = Layer::create();
		_mainLayer->addChild(p.layer);
		p.layer->setVisible(false);
	}
	return p;
}

// MoreOptionsLayer::offsetToNextPage (:362621): pad the toggle counter up to a multiple of 10
void MoreOptionsLayer::offsetToNextPage()
{
	if (_toggleCount % 10)
		_toggleCount = 10 - _toggleCount % 10 + _toggleCount;
}

// MoreOptionsLayer::addToggle (PC 0x374b80; nextPosition: left W/2 - 160, right W/2 + 32, first row
// H/2 + 80, 48 per row; check 0.8, label 0.4 within 130, 8 right of the box; info icon 0.5 at -18,+16)
void MoreOptionsLayer::addToggle(const char* label, const char* key, const char* info)
{
	const int idx = _toggleCount++;
	const float f = std::floor((float)(idx / 10));
	const int page = f > 0.f ? (int)f : 0;
	_pageCount = std::max(_pageCount, page);
	const int tag = std::atoi(key);
	_variables[tag] = key;

	const Vec2 win = Director::getInstance()->getVisibleSize();
	Page& p = pageData(page);
	const int count = p.count;
	Vec2 pos(((count + 1) & 1) ? win.x * 0.5f - 160.f : win.x * 0.5f + 32.f, win.y * 0.5f + 80.f);
	if (count + 1 > 2)
		pos.y -= (float)(48 * (int)std::floor((float)count * 0.5f));

	auto toggler = createToggleButton(label, [this](MenuItemToggler* t) { onToggle(t); },
									  GameManager::getInstance()->getGameVariable(key), _buttonMenu, pos, p.layer, 0.8f,
									  0.4f, 130.f, {8.f, 0.f}, "bigFont.fnt", false);
	toggler->setTag(tag);
	toggler->setSizeMult(1.f);
	p.count++;
	p.objects.push_back(toggler);
	toggler->setVisible(false);

	if (info)
	{
		_info[tag] = info;
		auto icon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		icon->setScale(0.5f);
		auto infoBtn = MenuItemSpriteExtra::create(icon, [this, tag](Node*) {
			AlertLayer::create("Info", _info[tag], "OK", 380.f, nullptr)->show();   // onInfo (:363089)
		});
		fitItemToScaledSprite(infoBtn);
		infoBtn->setSizeMult(2.f);
		infoBtn->setTag(tag);
		_buttonMenu->addChild(infoBtn);
		infoBtn->setPosition(toggler->getPosition() + Vec2(-18.f, 16.f));
		p.objects.push_back(infoBtn);
		infoBtn->setVisible(false);
	}
}

// MoreOptionsLayer::goToPage (PC 0x375600): wraps both ways, swaps the page's objects and layer, and
// retitles: Gameplay / Visual / Visual / Practice / Performance / Audio / Other
void MoreOptionsLayer::goToPage(int page)
{
	int pg = page > _pageCount ? 0 : (page < 0 ? _pageCount : page);
	if (pg == _page)
		return;
	if (auto it = _pages.find(_page); it != _pages.end())
	{
		for (Node* n : it->second.objects) n->setVisible(false);
		it->second.layer->setVisible(false);
	}
	if (auto it = _pages.find(pg); it != _pages.end())
	{
		for (Node* n : it->second.objects) n->setVisible(true);
		it->second.layer->setVisible(true);
	}
	if (_offsetInput && pg != 5)
		_offsetInput->detach();
	_page = pg;
	static const char* kTitles[] = {"Gameplay", "Visual", "Visual", "Practice", "Performance", "Audio", "Other", "OpenDash"};
	_title->setString(pg >= 0 && pg <= 7 ? kTitles[pg] : "Options");
}

// MoreOptionsLayer::onToggle (PC 0x375ba0): flip the variable, then apply the few that act at once
// (0028 mouse control, 0023 Smooth Fix, 0032 force timer, 0115 FPS label; the rest are read by gameplay)
void MoreOptionsLayer::onToggle(MenuItemToggler* sender)
{
	auto it = _variables.find(sender->getTag());
	if (it == _variables.end())
		return;
	auto gm = GameManager::getInstance();
	gm->toggleGameVariable(it->second.c_str());
	applyGameVariableSideEffects(it->second);
}

// Acts at once on the few settings that the running game does not read every frame. Shared by MoreOptionsLayer and
// GameSettingsLayer so the same key does the same thing wherever it is toggled. Everything else is read by gameplay.
void applyGameVariableSideEffects(const std::string& key)
{
	auto gm = GameManager::getInstance();
	if (key == "0023")
		ax::g_axSmoothFix = gm->getGameVariable("0023");
	else if (key == "0030")
	{
		// CCApplication::toggleVerticalSync (PC libcocos2d 0x76af0): live - the platform loop switches its pacing and
		// the Vulkan context recreates the swapchain with the new present mode on the next frame
		auto attrs  = ax::Application::getContextAttrs();
		attrs.vsync = gm->getGameVariable("0030");
		ax::Application::setContextAttrs(attrs);
	}
	else if (key == "0115")
		FPSDisplay::apply();
	else if (key == "9005")
		ax::g_axDrawDivide = gm->getGameVariable("9005");   // OpenDash Draw Divide (axmol Director / Win32 loop)
	else if (key == "0168")
		ax::g_axFastMenu = gm->getGameVariable("0168");   // MoreOptionsLayer::onToggle -> CCDirector +0x18d (:377851)
	// MoreOptionsLayer toggle (2.2091 0x2c766d-0x2c7771): the hitbox options go to the running level at once (PlayLayer
	// 0x505c40 re-reads 0166 / 0171 / 0179 / 0213 / 0214 / 0217, then toggleDebugDraw)
	else if (key == "0166" || key == "0171" || key == "0179" || key == "0213" || key == "0214" || key == "0217")
	{
		if (auto pl = PlayLayer::getInstance()) pl->toggleDebugDraw();
	}
}

// =============================== SupportLayer ===============================

SupportLayer* SupportLayer::create()
{
	auto ret = new (std::nothrow) SupportLayer();
	if (!ret)
		return nullptr;
	const Vec2 win = Director::getInstance()->getVisibleSize();
	// SupportLayer::customSetup (PC 0x4c8560, Android :372958). GD adds to the drop-down's own layer, whose
	// origin is (0, 0); OpenDash's list hands us a layer whose origin is that layer's (W/2, H/2 - 5).
	auto scroll = Layer::create();
	auto font = [](const char* f) { return GameToolbox::getTextureString(f); };
	auto bsBtn = [&](const char* text, std::function<void()> cb) {
		auto spr = ButtonSprite::create(text, 70, 0, 0.5f, true, font("bigFont.fnt"), font("GJ_button_01.png"), 30.f);
		return MenuItemSpriteExtra::create(spr, [cb](Node*) { cb(); });
	};
	auto openURL = [](const char* url) { return [url]() { Application::getInstance()->openURL(url); }; };
	auto links = bsBtn("Links", []() { /* onLinks: URLViewLayer ("Support Links") not ported */ });
	auto contact = bsBtn("Contact", [ret]() { ret->onEmail(); });
	auto privacy = bsBtn("Privacy", openURL("https://www.robtopgames.com/privacy"));
	auto tos = bsBtn("ToS", openURL("https://www.robtopgames.com/tos"));
	auto sfx = bsBtn("SFX", []() { /* onSFX: URLViewLayer ("SFX Library Credits") not ported */ });

	// menu at (W/2, H/2 + 60) -> (0, 65) here
	auto menu = GDMenu::createWithItems({links, contact, privacy, tos, sfx});
	scroll->addChild(menu, 1);
	menu->setPosition({0.f, 65.f});
	links->setPosition({-100.f, 20.f});
	contact->setPosition({0.f, 20.f});
	sfx->setPosition({100.f, 20.f});
	privacy->setPosition({-50.f, -20.f});
	tos->setPosition({50.f, -20.f});

	// "Low Detail Mode": createToggleButton at (W/2 - 160, H/2 - 90) with the check shown when low detail is on
	createToggleButton("Low Detail Mode", [ret](MenuItemToggler*) { ret->onLowDetail(); },
					   GameManager::getInstance()->_performanceMode, menu, {-160.f, -85.f}, scroll, 0.8f, 0.35f, 120.f,
					   {8.f, 0.f}, "bigFont.fnt", false);

	// credits menu (z 2): "developed by" RobTop logo over "powered by" cocos2d-x logo, then the FMOD line
	auto credits = GDMenu::create();
	credits->setPosition({0.f, 0.f});
	scroll->addChild(credits, 2);
	auto developed = Sprite::createWithSpriteFrameName("developedBy_001.png");
	scroll->addChild(developed);
	developed->setPosition(-55.f, 5.f);
	auto robtop = MenuItemSpriteExtra::create("robtoplogo_small.png", [](Node*) { Application::getInstance()->openURL("https://www.robtopgames.com"); });
	credits->addChild(robtop);
	robtop->setPosition(45.f, developed->getPositionY());
	auto powered = Sprite::createWithSpriteFrameName("poweredBy_001.png");
	scroll->addChild(powered);
	powered->setPosition(-55.f, developed->getPositionY() - 35.f);
	auto cocos = MenuItemSpriteExtra::create("cocos2DxLogo.png", [](Node*) { Application::getInstance()->openURL("https://www.cocos2d-x.org"); });
	credits->addChild(cocos);
	cocos->setPosition(45.f, powered->getPositionY());
	auto fmod = Label::createWithBMFont(font("goldFont.fnt"), "FMOD Studio by Firelight Technologies Pty Ltd.");
	fmod->setScale(0.35f);
	scroll->addChild(fmod);
	fmod->setPosition(0.f, powered->getPositionY() - 26.f);

	if (!ret->init(scroll, "Support"))
	{
		AX_SAFE_DELETE(ret);
		return nullptr;
	}
	ret->autorelease();

	// the "blockbite" hint (secret08 not earned): chatFont 0.5, white, fades 0 -> 100 over 10 s at (W - 32, 8)
	auto hint = Label::createWithBMFont(font("chatFont.fnt"), "\"blockbite\"");
	ret->addChild(hint, 3);
	hint->setScale(0.5f);
	hint->setColor(Color32(255, 255, 255, 255));
	hint->setOpacity(0);
	hint->setPosition(win.x - 32.f, 8.f);
	hint->runAction(FadeTo::create(10.f, 100));
	return ret;
}

bool SupportLayer::init(Node* scrollLayer, const char* label, float height)
{
	return DropDownLayer::init(scrollLayer, label, height);
}

// SupportLayer::onLowDetail (Android :372726): flip GameManager +669, then once only the explanation
// (GameManager::unloadBackground - the background is rebuilt per level here - is not needed)
void SupportLayer::onLowDetail()
{
	auto gm = GameManager::getInstance();
	gm->_performanceMode = !gm->_performanceMode;
	if (!gm->_showedLowDetailDialog)
	{
		gm->_showedLowDetailDialog = true;
		AlertLayer::create("Low Detail Mode", "Low detail mode disables a lot of visual effects to increase performance.",
						   "OK", 300.f, nullptr)->show();
	}
	gm->save();
}

// SupportLayer::onEmail (:372770): ask, then open the mail client on support@robtopgames.com
void SupportLayer::onEmail()
{
	auto alert = AlertLayer::create("Send Email", "Do you want to send an <cg>email</c> to <cy>RobTop Games</c> support?",
									"Cancel", "Email", nullptr, nullptr);
	alert->setBtn2Callback([alert](Node*) {
		alert->close();
		Application::getInstance()->openURL("mailto:support@robtopgames.com?subject=Geometry%20Dash%20Support");
	});
	alert->show();
}

// =============================== FPSDisplay ===============================

namespace FPSDisplay
{
	static Label* s_label = nullptr;
	static CustomEventListener* s_draw = nullptr;
	static int s_frames = 0;
	static float s_accum = 0.f;

	// The label is drawn over the scene on the director's after-visit event, like GD's CCDirector draws its FPS label
	// itself - not as the director's notification node
	void detach()
	{
		auto dir = Director::getInstance();
		if (s_label)
		{
			dir->getEventDispatcher()->removeEventListener(s_draw);
			s_draw = nullptr;
			s_label->onExit();
			s_label->release();
			s_label = nullptr;
		}
	}

	void apply()
	{
		detach();
		// (no FPS label in tools/visual_compare.py captures - the GD side hides its own too)
		if ((!GameManager::getInstance()->getGameVariable("0115") && !odGetenv("OPENDASH_SHOWFPS")) || odGetenv("OPENDASH_CAPTURE_DIR"))
			return;
		auto dir = Director::getInstance();
		s_label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "FPS: 0");
		s_label->setScale(0.5f);
		s_label->setAnchorPoint({0.f, 1.f});
		s_label->setPosition(0.f + 1.f, dir->getVisibleSize().height + 0.f);
		s_label->retain();
		s_label->onEnter();
		// CCDirector::showFPSLabel (2.2091 libcocos2d 0xc35d0, after the scene's visit): frames++, accum += unscaled delta; past 0.1 s the label is
		// "FPS: %i" of roundf(frames / accum), then restarts. Here the loops since the last drawn frame (g_axLoopsSinceDraw) count: Draw Divide shows the loop rate.
		s_frames = 0;
		s_accum = 0.f;
		s_draw = dir->getEventDispatcher()->addCustomEventListener(Director::EVENT_AFTER_VISIT, [](CustomEvent*) {
			if (!s_label) return;
			auto d = Director::getInstance();
			if (ax::g_axLoopsSinceDraw > 0)
			{
				s_frames += (int)ax::g_axLoopsSinceDraw;
				s_accum += ax::g_axLoopDtSinceDraw;
			}
			else
			{
				s_frames++;
				s_accum += d->getDeltaTime();
			}
			if (s_accum > 0.1f)
			{
				const float fps = (float)s_frames / s_accum;
				s_frames = 0;
				s_accum = 0.f;
				s_label->setString(fmt::format("FPS: {}", (int)std::roundf(fps)));
			}
			s_label->visit(d->getRenderer(), Mat4::identity, 0);
		});
	}
}
