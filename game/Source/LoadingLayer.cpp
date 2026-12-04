#include "VideoOptionsLayer.h"
#include "ODEnv.h"
#include <fmt/printf.h>
#include <cstdlib>
#include <algorithm>
#include "LoadingLayer.h"
#include "LevelEditorLayer.h"
#include "CreatorLayer.h"
#include "CreatorDestinations.h"
#include "GauntletLayer.h"
#include "GameToolbox/scenetime.h"
#include "VisualCapture.h"
#include "OptionsLayer.h"
#include "GameSettingsLayer.h"
#include "KeybindingsLayer.h"
#include "ParentalOptionsLayer.h"
#include "DailyLevelPage.h"
#include "ChallengesPage.h"
#include "K1Export.h"
#include "AL/al.h"
#include "AL/alc.h"
#include <chrono>
#include "GameToolbox/cloudsave.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/network/HttpClient.h"
#include "GameToolbox/savefile.h"

#include "MenuLayer.h"
#include "GameManager.h"
#include "GDTextInput.h"

// uncomment the #define (a main-level ID) to boot straight into PlayLayer
#include "axmol/platform/PlatformConfig.h"
// #define OPENDASH_AUTOLOAD_LEVEL 21   (or use OPENDASH_LEVEL=<id>)
#include "PlayLayer.h"
#include "GJGameLevel.h"
#include "GJSearchObject.h"
#include "GameLevelManager.h"
#include "LevelBrowserLayer.h"
#include "LevelInfoLayer.h"
#include "LevelSearchLayer.h"
#include "LevelSelectLayer.h"
#include "LevelPage.h"
#include "GarageLayer.h"
#include "axmol/base/Scheduler.h"
#include <fstream>

#include "external/constants.h"
#include <array>
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/2d/Label.h"
#include "TextArea.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/ActionInstant.h"
#include "GameToolbox/log.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/rand.h"

#include "fmt/format.h"
#include "SmokeRegistry.h"

USING_NS_AX;


LoadingLayer* LoadingLayer::create() {
	auto layer = new LoadingLayer();
	if (!layer->init()) {
		delete layer;
		return nullptr;
	}
	layer->autorelease();
	return layer;
}


// The boot textures and sheets in the order of LoadingLayer::loadAssets (2.2091 0x469940, steps 0-8), then the ones only
// OpenDash needs. A sheet's png is loaded ahead of its plist so the plist finds it cached.
constexpr static auto pngs = std::to_array<const char*>({
	// steps 0-4: the object sheets and the glow sheet
	"GJ_GameSheet.png",
	"GJ_GameSheet02.png",
	"GJ_GameSheet03.png",
	"GJ_GameSheetEditor.png",
	"GJ_GameSheet04.png",
	"GJ_GameSheetGlow.png",
	// step 5: fire, shop, particles, pixel art
	"FireSheet_01.png",
	"GJ_ShopSheet.png",
	"smallDot.png",
	"square02_001.png",
	"GJ_ParticleSheet.png",
	"PixelSheet_01.png",
	// step 6: colour picker, backgrounds, small slider
	"CCControlColourPickerSpriteSheet.png",
	"GJ_gradientBG.png",
	"edit_barBG_001.png",
	"GJ_button_01.png",
	"slidergroove2.png",
	"sliderBar2.png",
	// step 7: squares and the gravity line
	"GJ_square01.png",
	"GJ_square02.png",
	"GJ_square03.png",
	"GJ_square04.png",
	"GJ_square05.png",
	"gravityLine_001.png",
	// step 8: font pages
	"goldFont.png",
	"bigFont.png",
	// OpenDash only
	"chatFont.png",
	"gravityOverlay.png",
	"SecretSheet.png"
});

constexpr static auto fonts = std::to_array<const char*>({
	"chatFont.fnt", "goldFont.fnt", "bigFont.fnt"
});

constexpr static auto plists = std::to_array<const char*>({
	"GJ_GameSheet.plist",
	"GJ_GameSheet02.plist",
	"GJ_GameSheet03.plist",
	"GJ_GameSheetEditor.plist",
	"GJ_GameSheet04.plist",
	"GJ_GameSheetGlow.plist",
	"FireSheet_01.plist",
	"GJ_ShopSheet.plist",
	"GJ_ParticleSheet.plist",
	"PixelSheet_01.plist",
	"CCControlColourPickerSpriteSheet.plist",
	// OpenDash only: the secret sheet, and Jukebox's frames ("fleym.nongd/...", tools/make_jukebox_sheet.py)
	"SecretSheet.plist",
	"Custom/JukeboxSheet.plist",
});

// LoadingLayer::getLoadingString (2.2091 0x46a480): rand() % 100 picks the line, 0 falls to the default
const char* LoadingLayer::getSplash() {
	static constexpr const char* kLines[100] = {
		"Unlock new icons and colors by completing achievements!",
		"Listen to the music to help time your jumps",
		"Back for more are ya?",
		"Use practice mode to learn the layout of a level",
		"If at first you don't succeed, try, try again...",
		"Customize your character's icon and color!",
		"You can download all songs from the level select page!",
		"Spikes are not your friends, don't forget to jump",
		"Build your own levels using the level editor",
		"Go online to play other players levels!",
		"Can you beat them all?",
		"Here be dragons...",
		"Pro tip: Don't crash",
		"Hold down to keep jumping",
		"The spikes whisper to me...",
		"Looking for pixels",
		"Loading awesome soundtracks...",
		"What if the spikes are the good guys?",
		"Pro tip: Jump",
		"Does anyone even read this?",
		"Collecting scrap metal",
		"Waiting for planets to align",
		"Starting the flux capacitor",
		"Wandering around aimlessly",
		"Where did I put that coin...",
		"Loading the progressbar",
		"Calculating chance of success",
		"Hiding secrets",
		"Drawing pretty pictures",
		"Programmer is sleeping, please wait",
		"RobTop is Love, RobTop is Life",
		"Play, Crash, Rage, Quit, Repeat",
		"Only one button required to crash",
		"Such wow, very amaze.",
		"Fus Ro DASH!",
		"Loading Rage Cannon",
		"Counting to 1337",
		"It's all in the timing",
		"Fake spikes are fake",
		"Spikes... OF DOOM!",
		"Why don't you go outside?",
		"Loading will be finished... soon",
		"This seems like a good\nplace to hide a secret...",
		"The Vault Keeper's name is 'Spooky'...",
		"Hope the big guy doesn't wake up...",
		"Shhhh! You're gonna wake the big one!",
		"I have been expecting you.",
		"A wild RubRub appeared!",
		"So many secrets...",
		"Hiding rocket launcher",
		"It's Over 9000!",
		"Programming amazing AI",
		"Hiding secret vault",
		"Spooky doesn't get out much",
		"RubRub was here",
		"Warp Speed",
		"So, what's up?",
		"Hold on, reading the manual",
		"I don't know how this works...",
		"Why u have to be mad?",
		"It is only game...",
		"What's a Ninja Muffin?",
		"Update 2.3 coming soon",
		"Why are you back? Just to suffer?",
		"I am porfesional progarmer",
		"Welcome to Robert Games",
		"Winner of the Fastest Update award",
		"You got something to eat?",
		"Time to crash at 96%",
		"Most relaxing game ever made",
		"Now with more colors!",
		"Troll Headquarters",
		"Welcome to the friendliest place on earth",
		"Loading Shape Jumper",
		"Made by RobTroll",
		"Why can't you just be nice",
		"Loading the loading screen",
		"Get ready for big fail",
		"RTX OFF",
		"It's Rob Toppin Time!",
		"It's you again. I can smell it.",
		"Eat. Sleep. Dash. Repeat.",
		"Impossible geometry!",
		"Breaking physics...",
		"Trying to find more FPS",
		"Stay calm, or panic. Whatever you prefer.",
		"It's about time...",
		"Loading done. Just waiting.",
		"Gathering pixels...",
		"At the end of the day, it is night.",
		"You waited how many years!?",
		"50% of the time, you crash, everytime.",
		"Dont Dash. Open Inside.",
		"Fixing bugs, hold on.",
		"Adding bugs, hold on.",
		"What are these physics...",
		"Loading what, exactly?",
		"Dashing to victory!",
		"I'm something of a programmer myself.",
		"You know what? I don't know...",
	};
	return kLines[GameToolbox::randomInt(0, 99)];
}

// LoadingLayer::scene (2.2091 0x468f70)
Scene* LoadingLayer::scene() {
	auto root = Scene::create();
	root->addChild(LoadingLayer::create());
	return root;
}

bool LoadingLayer::init() {
	if (!ax::Node::init()) return false;

	auto dir = Director::getInstance();
	_sprFrameCache = SpriteFrameCache::getInstance();
	_textureCache = dir->getTextureCache();

	dir->setContentScaleFactor(GameManager::getInstance()->contentScaleForQuality());
	
	FPSDisplay::detach();   // its chatFont atlas is about to be purged
	dir->purgeCachedData();
	_sprFrameCache->removeSpriteFrames();
	_textureCache->removeAllTextures();

	size_t totalAssets = fonts.size() + plists.size() + pngs.size() + kBootIconSheets;
	this->m_nTotalAssets = static_cast<int>(totalAssets);
	
	_textureCache->addImage(GameToolbox::getTextureString("GJ_LaunchSheet.png"));
	_sprFrameCache->addSpriteFramesWithFile(GameToolbox::getTextureString("GJ_LaunchSheet.plist"));

	auto winSize = dir->getVisibleSize();

	auto bgSpr = Sprite::create(GameToolbox::getTextureString("game_bg_01_001.png"));
	bgSpr->setStretchEnabled(false);
	bgSpr->setPosition(winSize.width * 0.5f, winSize.height * 0.5f);
	bgSpr->setScale(std::max(winSize.width / 480.f, winSize.height / 320.f));   // getScreenScaleFactorMax
	bgSpr->setColor({ 0, 102, 255 });
	this->addChild(bgSpr);

	auto logoSpr = Sprite::createWithSpriteFrameName("GJ_logo_001.png");
	logoSpr->setStretchEnabled(false);
	logoSpr->setPosition(winSize.width * 0.5f, winSize.height * 0.5f);
	this->addChild(logoSpr);

	auto robLogoSpr = Sprite::createWithSpriteFrameName("RobTopLogoBig_001.png");
	robLogoSpr->setStretchEnabled(false);
	robLogoSpr->setPosition(logoSpr->getPositionX(), logoSpr->getPositionY() + 80.f);
	this->addChild(robLogoSpr);

	// the line of text: a TextArea 440 wide, centred, goldFont at scale 0.7 (m_textArea)
	auto textArea = TextArea::create(this->getSplash(), "goldFont.fnt", 1.f, 440.f, {0.5f, 0.5f}, 28.f);
	textArea->setPosition(winSize.width * 0.5f, winSize.height * 0.5f - 100.f);
	textArea->setScale(0.7f);
	this->addChild(textArea);

	// the progress slider (2.2091 LoadingLayer::init): groove at z 3 above the text, the bar a child at (2, 4)
	auto groove = Sprite::create(GameToolbox::getTextureString("slidergroove.png"));
	groove->setStretchEnabled(false);
	this->addChild(groove, 3);
	_sliderBar = Sprite::create(GameToolbox::getTextureString("sliderBar.png"));
	_sliderBar->setStretchEnabled(false);
	_sliderGrooveXPos = groove->getTextureRect().size.width - 4.f;
	_sliderGrooveHeight = 8.f;
	_sliderBar->getTexture()->setTexParameters({ .minFilter = ax::rhi::SamplerFilter::LINEAR, .magFilter = ax::rhi::SamplerFilter::LINEAR,
												 .sAddressMode = ax::rhi::SamplerAddressMode::REPEAT, .tAddressMode = ax::rhi::SamplerAddressMode::REPEAT });
	groove->addChild(_sliderBar, -1);
	_sliderBar->setAnchorPoint({0.f, 0.f});
	_sliderBar->setPosition(2.f, 4.f);
	groove->setPosition(winSize.width * 0.5f, textArea->getPositionY() + 40.f);
	this->updateProgress(0);

	this->runAction(Sequence::create(DelayTime::create(0), CallFunc::create([this]() { this->loadAssets(); }), nullptr));

	GameToolbox::log("quality medium: {}, scale factor {}", GameManager::getInstance()->isMedium(), dir->getContentScaleFactor());

	return true;
}

// LoadingLayer::updateProgress (2.2091 0x4698d0): the bar's texture rect grows with the percentage
void LoadingLayer::updateProgress(int progress) {
	_sliderBar->setTextureRect(Rect(0.f, 0.f, std::min(_sliderGrooveXPos, (float)progress / 100.f * _sliderGrooveXPos), _sliderGrooveHeight));
}



void LoadingLayer::loadAssets() {
	
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
	// web build without threads: addImageAsync's loader never returns on the main thread, so the textures load
	// synchronously, a couple per frame so the progress bar still moves
	{
		auto next = std::make_shared<size_t>(0);
		auto images = std::vector<std::string>(std::begin(pngs), std::end(pngs));
		schedule([this, next, images](float) {
			for (int k = 0; k < 2 && *next < images.size(); k++, (*next)++)
			{
				_textureCache->addImage(GameToolbox::getTextureString(images[*next]));
				this->assetLoaded(nullptr);
			}
			if (*next < images.size()) return;
			unschedule("opendash_web_load");
			for (const char* sheet : plists)
			{
				_sprFrameCache->addSpriteFramesWithFile(GameToolbox::getTextureString(sheet));
				this->assetLoaded(nullptr);
			}
			for (const char* font : fonts)
			{
				Label::createWithBMFont(GameToolbox::getTextureString(font), " ");
				this->assetLoaded(nullptr);
			}
			loadIcons();
		}, "opendash_web_load");
		return;
	}
#endif
	// the textures decode on the loader thread; each completion counts as one asset
	for (const char* image : pngs)
		_textureCache->addImageAsync(GameToolbox::getTextureString(image), AX_CALLBACK_1(LoadingLayer::assetLoaded, this));

	for (const char* sheet : plists) {
		_sprFrameCache->addSpriteFramesWithFile(GameToolbox::getTextureString(sheet));
		this->assetLoaded(nullptr);
	}

	// creating a label of a font page loads its atlas
	for (const char* font : fonts) {
		Label::createWithBMFont(GameToolbox::getTextureString(font), " ");
		this->assetLoaded(nullptr);
	}

	loadIcons();
}

void LoadingLayer::assetLoaded(ax::Object*)
{
	m_nAssetsLoaded++;
	this->updateProgress((int)(m_nAssetsLoaded / m_nTotalAssets * 100.f));

	if(m_nAssetsLoaded == m_nTotalAssets) {
		FPSDisplay::apply();
		// Debug aid: OPENDASH_LEVEL=<id> boots straight into that main level (skips menus).
		if (int first = PlayLayer::replayQueueFirst()) {
			auto level = GJGameLevel::createWithMinimumData("Replay", "RobTop", first);
			Director::getInstance()->replaceScene(PlayLayer::scene(level));
			return;
		}
		// Debug aid: OPENDASH_ONLINE=search[:1] | browse:<type>[:<query>] | level:<id> boots into the online
		// screens (level:<id> searches the id and opens the first result's page).
		if (const char* online = odGetenv("OPENDASH_ONLINE")) {
			std::string o = online;
			if (o.rfind("search", 0) == 0) {
				Director::getInstance()->replaceScene(LevelSearchLayer::scene(o == "search:1" ? 1 : 0));
				return;
			}
			if (o.rfind("lists:", 0) == 0) {
				auto search = GJSearchObject::create((SearchType)atoi(o.substr(6).c_str()), "");
				search->_searchMode = 1;
				Director::getInstance()->replaceScene(LevelBrowserLayer::scene(search));
				return;
			}
			if (o.rfind("browse:", 0) == 0) {
				std::string rest = o.substr(7);
				const size_t colon = rest.find(':');
				const int type = atoi(rest.substr(0, colon).c_str());
				auto search = GJSearchObject::create((SearchType)type, colon == std::string::npos ? "" : rest.substr(colon + 1));
				Director::getInstance()->replaceScene(LevelBrowserLayer::scene(search));
				return;
			}
			if (o.rfind("level:", 0) == 0) {
				struct Opener : GameLevelManager::LevelManagerDelegate {
					void loadLevelsFinished(const GameLevelManager::StoredResult& r, const std::string&) override {
						GameLevelManager::getInstance()->_levelManagerDelegate = nullptr;
						if (!r.levels.empty())
							Director::getInstance()->replaceScene(LevelInfoLayer::scene(r.levels.front()));
					}
					void loadLevelsFailed(const std::string&) override {}
				};
				static Opener opener;
				GameLevelManager::getInstance()->_levelManagerDelegate = &opener;
				GameLevelManager::getInstance()->getOnlineLevels(GJSearchObject::create(kGJSearchTypeSearch, o.substr(6)));
				return;
			}
		}
		// Smoke: OPENDASH_SMOKE=k1ui dumps the main menu and the level-select pages 0..OPENDASH_K1UI_PAGES-1 for the K1 printer game
		// (tools/k1, K1Export::dumpUI) into OPENDASH_K1EXPORT, silent (OpenAL listener at 0), then exits.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "k1ui") {
			if (alcGetCurrentContext()) alListenerf(AL_GAIN, 0.f);
			static int step = 0;
			Director::getInstance()->replaceScene(MenuLayer::scene());
			Director::getInstance()->getScheduler()->schedule([](float) {
				if (alcGetCurrentContext()) alListenerf(AL_GAIN, 0.f);
				const char* dir = odGetenv("OPENDASH_K1EXPORT");
				const std::string out = dir ? dir : ".";
				auto scene = Director::getInstance()->getRunningScene();
				step++;
				const char* np = odGetenv("OPENDASH_K1UI_PAGES");
				const int last = (np ? std::max(1, std::atoi(np)) : 10) - 1;   // pages 0..last (10 = levels up to 1.3)
				if (step == 3 && scene)
				{
					for (Node* c : scene->getChildren())
						if (auto* ml = dynamic_cast<MenuLayer*>(c))
							K1Export::dumpUI(ml, std::set<Node*>{(Node*)ml->_mgl}, out + "/menu.json");
					Director::getInstance()->replaceScene(LevelSelectLayer::scene(0));
				}
				else if (step >= 6 && step % 3 == 0 && step / 3 - 2 <= last && scene)
				{
					const int page = step / 3 - 2;
					for (Node* c : scene->getChildren())
						if (auto* ls = dynamic_cast<LevelSelectLayer*>(c))
							K1Export::dumpUI(ls, std::set<Node*>{(Node*)ls->_backgroundSprite, (Node*)ls->_groundLayer}, out + fmt::format("/levelselect_{}.json", page));
					if (page < last) Director::getInstance()->replaceScene(LevelSelectLayer::scene(page + 1));
				}
				else if (step > 3 * (last + 2) + 3) std::_Exit(0);
			}, &step, 0.4f, false, "opendash_k1ui");
			return;
		}
		// Smoke test (works with the display off): OPENDASH_SMOKE=levelselect pages through the main-level select (forward past the end,
		// back twice), opens the info popup, plays the current page and exits; progress goes to OPENDASH_SMOKE_OUT.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "levelselect") {
			auto scene = Scene::create();
			auto ls = LevelSelectLayer::create(0);
			scene->addChild(ls);
			Director::getInstance()->replaceScene(scene);
			static int step = 0;
			auto log = [](const std::string& m) {
				if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << m << '\n'; }
			};
			log("levelselect created");
			Director::getInstance()->getScheduler()->schedule([ls, log](float) {
				step++;
				if (step <= 26) { ls->onNext(); log(fmt::format("next {}", step)); }
				else if (step <= 28) { ls->onPrev(); log(fmt::format("prev {}", step)); }
				else if (step == 29) { ls->onInfo(); log("info"); }
				else if (step == 31) { ls->onPlay(); log("play"); }
				else if (step == 40) { log("SMOKE OK"); std::_Exit(0); }
			}, &step, 0.5f, false, "opendash_smoke");   // not ls: it dies with the play transition
			return;
		}
		// Smoke: OPENDASH_SMOKE=text dumps every letter's centre and the content size of test strings to OPENDASH_SMOKE_OUT
		// (tools/text_check.py compares with CCLabelBMFont::createFontChars, gd-ida-decomp.cpp:816122), then exits.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "text") {
			auto scene = Scene::create();
			Director::getInstance()->replaceScene(scene);
			const char* out = odGetenv("OPENDASH_SMOKE_OUT");
			std::ofstream o(out ? out : "text_smoke.txt");
			o << "csf " << Director::getInstance()->getContentScaleFactor() << '\n';
			const char* fonts[] = {"bigFont.fnt", "goldFont.fnt", "chatFont.fnt"};
			const char* strings[] = {"bat", "ba", "Stereo Madness", "Back On Track", "AVAWAY", "Theory of Everything 2",
									 "Fingerdash", "Level Complete!", "Hello, World", "Two\nLines", "lowercase test", "1/2 x 34%"};
			for (const char* f : fonts)
				for (const char* s : strings)
				{
					auto esc = [](std::string t) { for (auto& c : t) if (c == 10) c = 126; return t; };
					auto l = Label::createWithBMFont(f, s);
					if (!l) { o << "FAIL " << f << '\n'; continue; }
					scene->addChild(l);
					const auto cs = l->getContentSize();
					o << "label " << f << " |" << esc(s) << "| path " << l->getBMFontFilePath()
					  << " size " << cs.width << ' ' << cs.height << '\n';
					for (int i = 0; i < l->getStringLength(); i++)
						if (auto spr = l->getLetter(i))
						{
							const auto r = spr->getBoundingBox();
							o << "  " << i << ' ' << r.getMidX() << ' ' << r.getMidY() << ' ' << r.size.width << ' ' << r.size.height << '\n';
						}
				}
			o.close();
			std::_Exit(0);
		}
		// Smoke: OPENDASH_SMOKE=tls - plain GETs (no account data) to a good host and to badssl.com's broken
		// certificates; logs each result to OPENDASH_SMOKE_OUT. Good must connect, the rest must be refused.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "tls") {
			static const char* urls[] = {"https://www.boomlings.com/", "https://wrong.host.badssl.com/",
										 "https://self-signed.badssl.com/", "https://expired.badssl.com/",
										 "https://untrusted-root.badssl.com/"};
			static int done = 0;
			for (const char* u : urls)
			{
				auto req = new ax::network::HttpRequest();
				req->setUrl(u);
				req->setRequestType(ax::network::HttpRequest::Type::GET);
				std::string url = u;
				req->setCompleteCallback([url](ax::network::HttpClient*, ax::network::HttpResponse* r) {
					if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) {
						std::ofstream o(f, std::ios::app);
						o << url << " -> code " << (r ? r->getResponseCode() : -999) << " ok " << (r && r->isSucceed()) << '\n';
					}
					if (++done == (int)(sizeof(urls) / sizeof(urls[0]))) std::_Exit(0);
				});
				ax::network::HttpClient::getInstance()->send(req);
				req->release();
			}
			return;
		}
		// Smoke: OPENDASH_SMOKE=cloudtest:<file> feeds a COPY of a CCGameManager.dat (XOR 11 = the account sync's part 0) through the account
		// Load and dumps the result to OPENDASH_SMOKE_OUT. Run with OPENDASH_WRITABLE pointing at a scratch copy of the save folder.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("cloudtest:", 0) == 0) {
			const std::string file = std::string(smoke).substr(10);
			std::ofstream o(odGetenv("OPENDASH_SMOKE_OUT") ? odGetenv("OPENDASH_SMOKE_OUT") : "cloudtest.txt");
			auto dump = [&](const char* tag) {
				auto gm = GameManager::getInstance();
				o << tag << " icons cube " << gm->_selectedCube << " ship " << gm->_selectedShip << " col " << gm->_playerColor << "/"
				  << gm->_playerColor2 << "/" << gm->_playerGlowColor << " glow " << gm->_playerGlow << " name " << gm->get<std::string>("playerName") << '\n';
				o << tag << " stats";
				for (const char* k : {"1", "2", "3", "4", "5", "6", "8", "12", "15", "22", "28"})
					o << ' ' << k << '=' << GameStatsManager::getStat(k);
				o << '\n';
				auto glm = GameLevelManager::getInstance();
				o << tag << " main";
				for (int id = 1; id <= 22; id++)
					if (auto l = glm->getMainLevel(id, true)) o << ' ' << id << ':' << l->_normalPercent << '/' << l->_attempts;
				o << "\n" << tag << " saved " << glm->getSavedLevels(false, 0).size() << '\n';
			};
			dump("before");
			std::string raw = ax::FileUtils::getInstance()->getStringFromFile(file);
			for (char& c : raw) c ^= 11;
			while (!raw.empty() && raw.back() == '\0') raw.pop_back();
			const auto t0 = std::chrono::steady_clock::now();
			const bool ok = GameToolbox::loadCloudGameManager({raw, "", "0", "0", "", ""});
			o << "load ok " << ok << " in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s\n";
			dump("after");
			o.close();
			std::_Exit(0);
		}
		// Smoke: OPENDASH_SMOKE=savetest:<dir> exercises the crash-safe save helpers in <dir> (never the real saves)
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("savetest:", 0) == 0) {
			const std::string dir = std::string(smoke).substr(9);
			const std::string p = dir + "/test.opendash";
			std::ofstream o(dir + "/savetest.txt");
			auto valid = [](const std::string& s) { return s.rfind("GOOD", 0) == 0; };
			o << "write1 " << GameToolbox::writeSaveFile(p, "GOOD-1") << '\n';
			o << "write2 " << GameToolbox::writeSaveFile(p, "GOOD-2") << '\n';
			o << "read " << GameToolbox::readSaveFile(p, valid) << " (want GOOD-2)\n";
			{ std::ofstream c(p, std::ios::binary | std::ios::trunc); c << "GARB"; }   // simulate a damaged main file
			o << "read-after-damage " << GameToolbox::readSaveFile(p, valid) << " (want GOOD-1 from .bak)\n";
			o << "main-restored " << GameToolbox::readSaveFile(p, valid) << " (want GOOD-1)\n";
			o << "corrupt-kept " << ax::FileUtils::getInstance()->getStringFromFile(p + ".corrupt") << " (want GARB)\n";
			o << "tmp-left " << ax::FileUtils::getInstance()->isFileExist(p + ".tmp") << " (want 0)\n";
			o.close();
			std::_Exit(0);
		}
		// Smoke: OPENDASH_SMOKE=enter:<page> opens the level select on <page>, presses Enter, logs the level the PlayLayer loaded.
		// Smoke: OPENDASH_SMOKE=quitloop:<page> enters that level, plays 2.5 s, quits (PauseLayer Quit path), 8 rounds, logged.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("quitloop:", 0) == 0) {
			static int page = 0, tick = 0, round = 0;
			page = atoi(smoke + 9);
			auto enter = [] {
				auto scene = Scene::create();
				auto ls = LevelSelectLayer::create((page + round) % 10);
				scene->addChild(ls);
				Director::getInstance()->replaceScene(scene);
				Director::getInstance()->getScheduler()->schedule([ls](float) { ls->keyDown(ax::KeyboardEvent::KeyCode::KEY_ENTER); },
																   ls, 0.f, 0, 0.6f, false, "opendash_smoke_qenter");
			};
			enter();
			Director::getInstance()->getScheduler()->schedule([enter](float) {
				auto log = [](const std::string& m) {
					if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << m << std::endl; }
				};
				tick++;
				if (tick % 10 == 6)
				{
					if (auto pl = PlayLayer::getInstance()) { log(fmt::format("round {} quit", round)); pl->onQuit(); }
					else log(fmt::format("round {} no playlayer", round));
				}
				else if (tick % 10 == 0)
				{
					round++;
					if (round >= 8) { log("done"); std::_Exit(0); }
					enter();
				}
			}, &tick, 0.5f, false, "opendash_smoke_quitloop");
			return;
		}
		// Smoke: OPENDASH_SMOKE=scene:creator | scene:editor | scene:saved opens that screen directly; exits
		// after 4 s and logs "alive" to OPENDASH_SMOKE_OUT
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("scene:", 0) == 0) {
			const std::string which = smoke + 6;
			Scene* sc = nullptr;
			if (which == "creator") sc = CreatorLayer::scene();
			else if (which == "editor") sc = LevelEditorLayer::scene(GJGameLevel::createWithMinimumData("Unnamed 0", "You", 33));
			else if (which == "saved") sc = LevelBrowserLayer::scene(GJSearchObject::create(kGJSearchTypeSavedLevels));
			else if (which.rfind("info:", 0) == 0)
				if (GJGameLevel* l = GameLevelManager::getInstance()->getSavedLevel(atoi(which.c_str() + 5))) sc = LevelInfoLayer::scene(l);
			if (sc) Director::getInstance()->replaceScene(sc);
			static int st = 0;
			Director::getInstance()->getScheduler()->schedule([](float) {
				static const int halfSecs = 8;
				if (++st < halfSecs) return;
				if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << "alive" << '\n'; }
				std::_Exit(0);
			}, &st, 0.5f, false, "opendash_smoke_scene");
			return;
		}
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("enter:", 0) == 0) {
			const int page = atoi(smoke + 6);
			auto scene = Scene::create();
			auto ls = LevelSelectLayer::create(page);
			scene->addChild(ls);
			Director::getInstance()->replaceScene(scene);
			static int step = 0;
			Director::getInstance()->getScheduler()->schedule([ls](float) {
				auto log = [](const std::string& m) {
					if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << m << '\n'; }
				};
				step++;
				if (step == 1)
					if (auto lp = dynamic_cast<LevelPage*>(ls->_scrollLayer->getPage(ls->_scrollLayer->_page)))
						log(fmt::format("visible page {} shows id {} '{}'", ls->_scrollLayer->_page, lp->_level ? lp->_level->_levelID : 0, lp->_level ? lp->_level->_levelName : std::string("-")));
				if (step == 2) { log(fmt::format("enter on page {}", ls->_scrollLayer->_page)); ls->keyDown(ax::KeyboardEvent::KeyCode::KEY_ENTER); }
				else if (step == 8)
				{
					auto pl = PlayLayer::getInstance();
					log(pl && pl->getLevel() ? fmt::format("loaded id {} name '{}'", pl->getLevel()->_levelID, pl->getLevel()->_levelName) : std::string("no playlayer"));
					std::_Exit(0);
				}
			}, &step, 0.5f, false, "opendash_smoke_enter");
			return;
		}
		// Smoke: OPENDASH_SMOKE=videoopts opens Advanced Video Options with Unlock FPS on (never saved) and logs the FPS field's text,
		// the target and the real frame rate to OPENDASH_SMOKE_OUT every second; drive it with real window input.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "videoopts") {
			auto scene = Scene::create();
			scene->addChild(LayerColor::create(Color32(40, 60, 120, 255)));
			Director::getInstance()->replaceScene(scene);
			GameManager::getInstance()->setGameVariable("0116", true);
			GameManager::getInstance()->updateCustomFPS();
			static int step = 0;
			static unsigned lastFrames = 0;
			Director::getInstance()->getScheduler()->schedule([](float) {
				auto log = [](const std::string& m) {
					if (const char* f = odGetenv("OPENDASH_SMOKE_OUT")) { std::ofstream o(f, std::ios::app); o << m << '\n'; }
				};
				auto dir = Director::getInstance();
				if (step++ == 0) { MoreVideoOptionsLayer::create()->show(); return; }
				std::string text = "-";
				std::function<void(Node*)> find = [&](Node* n) {
					if (auto t = dynamic_cast<GDTextInput*>(n)) text = t->getString();
					for (auto c : n->getChildren()) find(c);
				};
				find(dir->getRunningScene());
				const unsigned frames = dir->getTotalFrames();
				log(fmt::format("t {} field '{}' target {:.3f} interval {:.6f} fps {}", step, text, GameManager::getInstance()->_customFPS,
								dir->getAnimationInterval(), frames - lastFrames));
				lastFrames = frames;
			}, &step, 1.0f, false, "opendash_smoke_videoopts");
			return;
		}
		// Smoke: OPENDASH_SMOKE=moreoptions / support opens the Options popup / the Support drop-down (screenshot
		// checks; drive the pages with real window clicks).
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && (std::string(smoke) == "moreoptions" || std::string(smoke) == "support")) {
			auto scene = Scene::create();
			scene->addChild(LayerColor::create(Color32(40, 60, 120, 255)));
			Director::getInstance()->replaceScene(scene);
			static bool isSupport = std::string(smoke) == "support";
			static int step = 0;
			Director::getInstance()->getScheduler()->schedule([](float) {
				if (step++ != 0) return;
				if (isSupport) SupportLayer::create()->showLayer();
				else MoreOptionsLayer::create()->show();
			}, &step, 1.0f, false, "opendash_smoke_moreoptions");
			return;
		}
		// Smoke: OPENDASH_SMOKE=cycle:<level select page>:<rounds> enters that level, pauses and quits through the pause menu 3 s later,
		// and repeats (the player's enter / exit path, with its saves). Exits the process after the last round.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("cycle:", 0) == 0) {
			static int page = 0, rounds = 1;
			std::sscanf(smoke + 6, "%d:%d", &page, &rounds);
			scenetime::installFrameHook();
			auto scene = Scene::create();
			scene->addChild(LevelSelectLayer::create(page));
			Director::getInstance()->replaceScene(scene);
			static int step = 0, round = 0;
			Director::getInstance()->getScheduler()->schedule([](float) {
				step++;
				auto running = Director::getInstance()->getRunningScene();
				if (step % 12 == 2)   // at the level select: enter
				{
					LevelSelectLayer* ls = nullptr;
					for (auto c : running->getChildren()) if ((ls = dynamic_cast<LevelSelectLayer*>(c))) break;
					if (ls) { VisualCapture::profilerStart(); scenetime::mark(fmt::format("=== round {} ENTER", round)); ls->keyDown(ax::KeyboardEvent::KeyCode::KEY_ENTER); }
				}
				else if (step % 12 == 8)   // in the level: pause, then quit
				{
					if (auto pl = PlayLayer::getInstance())
					{
						scenetime::mark(fmt::format("=== round {} PAUSE+QUIT", round));
						pl->pauseGame(false);
						pl->onQuit();
					}
				}
				else if (step % 12 == 0 && ++round >= rounds)
				{
					scenetime::mark("=== done");
					VisualCapture::profilerDump("cycle");
					std::_Exit(0);
				}
			}, &step, 0.5f, false, "opendash_smoke_cycle");
			return;
		}
		// Smoke: OPENDASH_SMOKE=ui:<name> opens a 2.209 UI screen over a plain scene (options settings keybinds parental daily weekly event
		// quests paths leaderboards gauntlets mappacks lists mylevels creator) and stays open.
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke).rfind("ui:", 0) == 0) {
			static std::string which = smoke + 3;
			Scene* sc = nullptr;
			if (which == "creator") sc = CreatorLayer::scene();
			else if (which == "leaderboards") sc = CreatorDestinations::leaderboards();
			else if (which == "gauntlets") sc = CreatorDestinations::gauntlets();
			else if (which == "mappacks") sc = CreatorDestinations::mapPacks();
			else if (which == "lists") sc = CreatorDestinations::topLists();
			else if (which == "mylevels") sc = CreatorDestinations::myLevels();
			else if (which.rfind("gauntlet:", 0) == 0) sc = GauntletLayer::scene(std::atoi(which.c_str() + 9));   // a gauntlet's level path (ui:gauntlet:<id>)
			else if (which.rfind("browser:", 0) == 0)   // the level browser (ui:browser:<search type>[:<query>])
			{
				const char* t = which.c_str() + 8;
				const char* q = std::strchr(t, ':');
				sc = LevelBrowserLayer::scene(GJSearchObject::create(static_cast<SearchType>(std::atoi(t)), q ? q + 1 : ""));
			}
			if (!sc)
			{
				sc = Scene::create();
				sc->addChild(LayerColor::create(Color32(40, 60, 120, 255)));
			}
			Director::getInstance()->replaceScene(sc);
			static int step = 0;
			Director::getInstance()->getScheduler()->schedule([](float) {
				if (step++ != 1) return;
				if (which == "options") OptionsLayer::create();
				else if (which == "settings") GameSettingsLayer::create()->show();
				else if (which == "keybinds") KeybindingsLayer::create()->show();
				else if (which == "parental") ParentalOptionsLayer::create()->show();
				else if (which == "daily") DailyLevelPage::create(0)->show();
				else if (which == "weekly") DailyLevelPage::create(1)->show();
				else if (which == "event") DailyLevelPage::create(2)->show();
				else if (which == "quests") ChallengesPage::create()->show();
				else if (which == "paths") CreatorDestinations::showPaths();
				else
				{
					// screens registered with OD_SMOKE_UI (SmokeRegistry.h): ui:<name>[:<arg>]
					const size_t colon = which.find(':');
					auto& table = SmokeRegistry::table();
					if (auto it = table.find(which.substr(0, colon)); it != table.end())
						it->second(colon == std::string::npos ? std::string() : which.substr(colon + 1));
				}
			}, &step, 0.5f, false, "opendash_smoke_ui");
			return;
		}
		// Debug aid: OPENDASH_SMOKE=garage boots straight into the icon kit (screenshot checks).
		if (const char* smoke = odGetenv("OPENDASH_SMOKE"); smoke && std::string(smoke) == "garage") {
			Director::getInstance()->replaceScene(GarageLayer::scene());
			return;
		}
		if (const char* lvl = odGetenv("OPENDASH_LEVEL")) {
			auto level = GJGameLevel::createWithMinimumData("View", "RobTop", atoi(lvl));
			Director::getInstance()->replaceScene(PlayLayer::scene(level));
			return;
		}
#ifdef OPENDASH_AUTOLOAD_LEVEL
		auto level = GJGameLevel::createWithMinimumData("AutoLoad", "RobTop", OPENDASH_AUTOLOAD_LEVEL);
		Director::getInstance()->replaceScene(PlayLayer::scene(level));
#else
		Director::getInstance()->replaceScene(MenuLayer::scene());
#endif
	}
}

void LoadingLayer::loadIcons()
{
#ifdef __EMSCRIPTEN__
	// the web build: decode the common effects and the menu song now, so their first play does not wait for the browser
	for (const char* f : {"playSound_01.ogg", "quitSound_01.ogg", "explode_11.ogg", "endStart_02.ogg", "magicExplosion.ogg",
						  "gold02.ogg", "highscoreGet02.ogg", "secretKey.ogg", "menuLoop.mp3"})
		ax::AudioEngine::preload(f);
#endif
	// GD loads icon sheets on demand through GameManager::loadIcon (:119365). Boot only warms the selected icon of each type;
	// the menu's random icons, garage pages and online icons load later.
	auto gm = GameManager::getInstance();
	for (int type = 0; type < kBootIconSheets; type++)
	{
		gm->loadIcon(std::max(1, gm->getSelectedIcon(static_cast<IconType>(type))), type);
		this->assetLoaded(nullptr);
	}
}
