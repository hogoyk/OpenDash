// The popups of GD 2.2091's EditorPauseLayer right column and its time node
#include "EditorPausePopups.h"

#include <cmath>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/ui/Scale9Sprite.h"
#include "ButtonSprite.h"
#include "CustomSongWidget.h"
#include "EditorUI.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJGameLevel.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "InfoAlertButton.h"
#include "LevelEditorLayer.h"
#include "AlertLayer.h"
#include "AutoBackup.h"
#include "LocalLevelExport.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "SetupTriggerPopup.h"
#include "Slider.h"
#include "TextAlertPopup.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "fmt/format.h"

#include "GameToolbox/filepicker.h"

using namespace ax;

namespace
{
	[[maybe_unused]] bool isFolder(const std::string& path)
	{
#ifdef _WIN32
		const DWORD a = GetFileAttributesA(path.c_str());
		return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
		return FileUtils::getInstance()->isDirectoryExist(path);
#endif
	}

	// the playback time node (0x66d790): a GJ_square01 panel, "Time", the vertical slider, the value, the music toggle
	class EditorTimeNode : public Node
	{
	public:
		static EditorTimeNode* create(LevelEditorLayer* editor)
		{
			auto* r = new EditorTimeNode();
			if (r->init(editor))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		bool init(LevelEditorLayer* editor)
		{
			if (!Node::init()) return false;
			_editor = editor;
			auto square = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), ax::Rect(0.f, 0.f, 80.f, 80.f));
			square->setContentSize({36.f, 148.f});
			addChild(square);
			square->setPosition(Vec2(0.f, -14.f));
			auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Time");
			title->setScale(0.35f);
			addChild(title, 1);
			title->setPosition(Vec2(0.f, 47.f));
			_slider = Slider::create([this](SliderThumb* t) { onSlider(t); }, 0.5f);
			_slider->setRotated(true);
			_slider->setBarVisibility(true);
			auto* thumb = _slider->getThumb();
			thumb->_stickyValue = 0.473684f;    // +0x198 = 0x3ef286bc: (1 - 0.1) / 1.9
			thumb->_stickyRange = 0.03f;        // +0x19c
			_slider->setMaxOffset(140.f);
			_slider->_groove->setScaleX(_slider->_groove->getScaleX() * 0.7f);
			addChild(_slider, 1);
			_slider->setValue(std::clamp((editor->_timeSpeed - 0.1f) / 1.9f, 0.f, 1.f));
			_value = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "1.0x");
			_value->setScale(0.3f);
			addChild(_value, 1);
			_value->setPosition(Vec2(0.f, -48.f));
			_value->setString(fmt::format("{:.1f}x", editor->_timeSpeed));
			auto menu = GDMenu::create();
			menu->setPosition(Vec2(0.f, 0.f));
			addChild(menu, 1);
			auto* gm = GameManager::getInstance();
			const bool on = gm->getGameVariable("0183");
			auto onSpr = Sprite::createWithSpriteFrameName("GJ_musicOnBtn_001.png");
			auto offSpr = Sprite::createWithSpriteFrameName("GJ_musicOffBtn_001.png");
			onSpr->setScale(0.45f);
			offSpr->setScale(0.45f);
			auto toggle = MenuItemToggler::create(offSpr, onSpr, [this](MenuItemToggler*) { onMusic(); });
			toggle->toggle(!on);
			menu->addChild(toggle);
			toggle->setPosition(Vec2(0.f, _value->getPosition().y - 20.f));
			return true;
		}

		// 0x66dc50: the value in 0.1 steps; with gv 0183 the music stays at 1
		void onSlider(SliderThumb* t)
		{
			const float v = std::round((t->getValue() * 1.9f + 0.1f) * 10.f) / 10.f;
			_editor->_timeSpeed = v;
			_editor->_musicSpeed = GameManager::getInstance()->getGameVariable("0183") ? 1.f : v;
			_value->setString(fmt::format("{:.1f}x", v));
		}

		// 0x66ddd0
		void onMusic()
		{
			auto* gm = GameManager::getInstance();
			gm->toggleGameVariable("0183");
			_editor->_musicSpeed = gm->getGameVariable("0183") ? 1.f : _editor->_timeSpeed;
		}

		LevelEditorLayer* _editor = nullptr;   // +0x140
		Slider* _slider = nullptr;             // +0x148
		Label* _value = nullptr;               // +0x150
	};

	const float kBarOpacity = 50.f;

	// AutoSaveSettingsLayer 0x9afa0 (SetupTriggerPopup 400 x 280, GJ_square01): tags -1 / -2 Auto-Save, -3 / -4 Auto-Backup
	class AutoSaveSettingsLayer : public SetupTriggerPopup
	{
	public:
		static AutoSaveSettingsLayer* create()
		{
			auto* r = new AutoSaveSettingsLayer();
			if (r->init())
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		// 0x9bfa0: the toggles' game variables; the intervals in minutes from the seconds in gv 0187 / 0185 (0 = 3600 / 300)
		float getValue(int tag) override
		{
			auto* gm = GameManager::getInstance();
			switch (tag)
			{
			case -1: return gm->getGameVariable("0184") ? 1.f : 0.f;
			case -3: return gm->getGameVariable("0186") ? 1.f : 0.f;
			case -2:
			{
				const int s = gm->getIntGameVariable("0185");
				return (float)((unsigned)(s > 0 ? s : 300) / 60u);
			}
			case -4:
			{
				const int s = gm->getIntGameVariable("0187");
				return (float)((unsigned)(s > 0 ? s : 3600) / 60u);
			}
			default: return SetupTriggerPopup::getValue(tag);
			}
		}

		// 0x9c2b0: seconds clamped to 60..3600 / 600..18000
		void onValueChanged(int tag, float value) override
		{
			auto* gm = GameManager::getInstance();
			switch (tag)
			{
			case -1: gm->setGameVariable("0184", value != 0.f); break;
			case -3: gm->setGameVariable("0186", value != 0.f); break;
			case -2: gm->setIntGameVariable("0185", std::clamp((int)value * 60, 60, 3600)); break;
			case -4: gm->setIntGameVariable("0187", std::clamp((int)value * 60, 600, 18000)); break;
			default: break;
			}
		}

	private:
		bool init()
		{
			if (!initPopup(400.f, 280.f, 1)) return false;
			const Size win = Director::getInstance()->getVisibleSize();
			auto menu = GDMenu::create();
			_buttonMenu = menu;
			_mainLayer->addChild(menu, 10);
			menu->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
			auto inMenu = [&](Vec2 world) { return menu->convertToNodeSpace(_mainLayer->convertToWorldSpace(world)); };
			auto info = InfoAlertButton::create("Auto-Save Settings",
				"<cg>Auto-Save:</c> saves your level at a set interval while editing.\n<cy>Auto-Backup:</c> keeps timestamped copies of your level "
				"based on active editing time, so you can go back to an older version. The options button sets how many are kept per level.", 0.9f);
			menu->addChild(info);
			info->setPosition(inMenu(Vec2((_width * 0.5f + win.width * 0.5f) - 2.f, (_height * 0.5f + win.height * 0.5f) - 2.f)));
			auto okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { onClose(); });
			menu->addChild(ok);
			ok->setPosition(inMenu(Vec2(win.width * 0.5f, (win.height * 0.5f - _height * 0.5f) + 25.f)));

			const float cx = win.width * 0.5f;
			const float top = (win.height * 0.5f + _height * 0.5f) - 12.f;
			const float y1 = top - 50.f, y2 = top - 133.f;
			const float barW = _width - 30.f;
			auto section = [&](const char* title, float y) {
				auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
				label->setScale(0.6f);
				label->setPosition(Vec2(cx, y + 47.f));
				_mainLayer->addChild(label);
				auto bar = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				bar->setContentSize({barW, 50.f});
				bar->setPosition(Vec2(cx, y + 6.f));
				bar->setColor(Color32(0, 0, 0, 255));
				bar->setOpacity((uint8_t)kBarOpacity);
				_mainLayer->addChild(bar, -1);
			};
			auto interval = [&](int tag, float y, float mn, float mx) {
				ValueControl c;
				c.tag = tag;
				c.label = "Interval (min):";
				c.position = Vec2(cx + 60.f, y);
				c.scale = 0.6f;
				c.noSlider = true;
				c.arrows = true;
				c.labelAbove = true;
				c.labelScale = 0.55f;
				c.type = 3;
				c.maxChars = 4;
				c.minValue = mn;
				c.maxValue = mx;
				createValueControl(c);
				_limitAlways[tag] = true;
				_limitValues[tag] = true;
			};
			section("Auto-Save", y1);
			createToggleValueControl(-1, "Enabled", Vec2(cx - 100.f, y1), true);
			interval(-2, y1, 1.f, 60.f);
			section("Auto-Backup", y2);
			createToggleValueControl(-3, "Enabled", Vec2(cx - 100.f, y2), true);
			interval(-4, y2, 10.f, 300.f);

			auto gear = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
			gear->setScale(0.6f);
			auto options = MenuItemSpriteExtra::create(gear, [](Node*) { showAutoBackupOptions(); });
			fitItemToScaledSprite(options);
			menu->addChild(options);
			options->setPosition(inMenu(Vec2(cx + 150.f, y2 + 6.f)));
			auto textButton = [&](const char* text, float dx, std::function<void(Node*)> cb) {
				auto s = ButtonSprite::create(text, 90, 0, 0.45f, true, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_04.png"), 20.f);
				auto b = MenuItemSpriteExtra::create(s, std::move(cb));
				menu->addChild(b);
				b->setPosition(inMenu(Vec2(win.width * 0.5f + dx, y2 - 45.f)));
			};
			textButton("Select Folder", -62.f, [this](Node*) { selectFolder(); });
			textButton("Open Folder", 62.f, [this](Node*) { openFolder(); });
			const float dirY = win.height * 0.5f - 80.f;
			_heading = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Backup Directory:");
			_heading->setScale(0.45f);
			_heading->setPosition(Vec2(cx, dirY + 8.f));
			_mainLayer->addChild(_heading);
			_path = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
			_path->setScale(0.45f);
			_path->setAnchorPoint(Vec2(0.5f, 0.5f));
			_path->setPosition(Vec2(cx, dirY - 8.f));
			_mainLayer->addChild(_path);
			_dir = GameManager::getInstance()->get<std::string>("autoBackupDir");
			updateDirectory();
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}

		// 0x9c9d0
		void updateDirectory()
		{
			std::string heading = "Backup Directory:";
			Color32 color(255, 255, 255, 255);
			std::string shown = _dir;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
			// the backups stay in the game's storage; a linked folder gets a copy of each
			const std::string linked = filepicker::linkedFolderName();
			if (!linked.empty())
			{
				heading = "Backups are also copied to:";
				shown = linked;
			}
			else
			{
				heading = "Backup Directory (default):";
#ifdef __EMSCRIPTEN__
				shown = "browser storage";
#else
				shown = "app storage";
#endif
			}
#else
			if (_dir.empty())
			{
				heading = "Backup Directory (default):";
				shown = FileUtils::getInstance()->getWritablePath() + "auto_backups";
			}
			else if (!isFolder(_dir))
			{
				heading = "Backup Directory (missing, using default):";
				color = Color32(255, 90, 90, 255);
			}
#endif
			if (shown.size() > 0x37) shown = "..." + shown.substr(shown.size() - 0x34);
			_heading->setString(heading);
			_heading->setColor(color);
			// limitLabelWidth(heading, w - 40, 0.45, 0.3)
			const float w = _heading->getContentSize().width;
			_heading->setScale(w > 0.f ? std::clamp((_width - 40.f) / w, 0.3f, 0.45f) : 0.45f);
			_path->setString(shown);
		}

		// 0x9c610
		void selectFolder()
		{
			retain();
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
			if (!filepicker::linkedFolderSupported())
			{
				AlertLayer::create("Not Supported", "This browser cannot save to a folder on your device, so backups stay in <cy>browser storage</c>. "
								   "<cg>Chrome</c> and <cg>Edge</c> can also copy them to a folder.", "OK", 320.f, nullptr)->show();
				release();
				return;
			}
			filepicker::linkFolder([this](std::string name) {
				if (!name.empty())
				{
					// the backups made so far are copied too
					const std::string dir = backupDirectorySlash();
					for (const BackupFile& b : listBackups(dir))
						filepicker::linkedFolderWrite(b.file, FileUtils::getInstance()->getStringFromFile(dir + b.file));
					updateDirectory();
				}
				release();
			});
#else
			filepicker::pickFolder("Select Backup Directory", [this](std::string dir, filepicker::Status status) {
				if (status == filepicker::Status::Unavailable) showNoFileDialog();
				else if (status == filepicker::Status::Picked)
				{
					_dir = dir;
					GameManager::getInstance()->set<std::string>("autoBackupDir", _dir);
					updateDirectory();
				}
				release();
			});
#endif
		}

		// 0x9c830
		void openFolder()
		{
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
			const std::string linked = filepicker::linkedFolderName();
			if (linked.empty())
				AlertLayer::create("Backups", "Backups are kept in the game's storage. Use <cy>Select Folder</c> to also copy them to a folder on your device.",
								   "OK", 320.f, nullptr)->show();
			else if (!filepicker::openLinkedFolder())
				AlertLayer::create("Backups", fmt::format("Backups are copied to the folder <cy>{}</c> on your device.", linked), "OK", 320.f, nullptr)->show();
#else
			if (!_dir.empty() && !isFolder(_dir))
			{
				addChild(TextAlertPopup::create("Directory not found", 0.5f, 0.6f, 0x96), 100);
				return;
			}
			const std::string path = backupDirectory();
			if (isFolder(path)) filepicker::openFolder(path);
#endif
		}

		ax::Label* _heading = nullptr;   // +0x3e8
		ax::Label* _path = nullptr;      // +0x3f0
		std::string _dir;                // +0x3f8
	};
}

ax::Node* createEditorTimeNode(LevelEditorLayer* editor) { return EditorTimeNode::create(editor); }
void showAutoSaveSettings() { AutoSaveSettingsLayer::create()->show(); }

namespace
{
	// DeathStatsPopup (init 0x11e430): the level's death data, the local one and the one fetched from the server
	class DeathStatsPopup : public SetupTriggerPopup
	{
	public:
		static DeathStatsPopup* create(LevelEditorLayer* editor)
		{
			auto* r = new DeathStatsPopup();
			if (r->initLayer(editor))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		bool initLayer(LevelEditorLayer* editor)
		{
			if (!initPopup(340.f, 210.f, 1)) return false;
			_editor = editor;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f;
			const float top = win.height * 0.5f + 0.f + 105.f;
			addTitle("Death Stats");
			auto font = [](const char* n) { return GameToolbox::getTextureString(n); };

			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.8f);
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { close(); });
			fitItemToScaledSprite(closeItem);
			closeItem->setSizeMult(1.5f);
			_buttonMenu->addChild(closeItem);
			closeItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx - 170.f) + 8.f, top - 12.f)));

			auto field = [&](const char* title, float y, float boxWidth, float boxX, float inputWidth, const char* placeholder, float maxWidth, int limit) {
				auto label = Label::createWithBMFont(font("goldFont.fnt"), title);
				label->setScale(0.6f);
				label->setAnchorPoint(Vec2(1.f, 0.5f));
				label->setPosition(Vec2(cx - 78.f, y));
				_mainLayer->addChild(label, 1);
				auto box = ui::Scale9Sprite::create(font("square02b_small.png"), ax::Rect(0.f, 0.f, 40.f, 40.f));
				box->setContentSize({boxWidth, 28.f});
				box->setColor(Color32(0, 0, 0, 255));
				box->setOpacity(90);
				box->setPosition(Vec2(boxX, y));
				_mainLayer->addChild(box, 0);
				auto input = GDTextInput::create(inputWidth, 28.f, placeholder, "bigFont.fnt");
				input->setPosition(Vec2(boxX, y));
				input->setMaxLabelScale(0.7f);
				input->setMaxLabelWidth(maxWidth);
				input->setCharLimit(limit);
				input->setAllowedChars("0123456789");
				_mainLayer->addChild(input, 5);
				return input;
			};
			_idInput = field("Level ID:", top - 56.f, 110.f, cx - 8.f, 98.f, "Level ID", 94.f, 12);
			GJGameLevel* level = editor->getLevel();
			if (level && level->_levelID > 0) _idInput->setString(std::to_string(level->_levelID));
			_versionInput = field("Version:", top - 92.f, 60.f, cx - 33.f, 48.f, "Latest", 44.f, 4);

			auto button = [&](const char* text, int width, float scale, Vec2 at, std::function<void()> fn) {
				auto s = ButtonSprite::create(text, width, 0, 1.f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 0.f);
				s->setScale(scale);
				auto item = MenuItemSpriteExtra::create(s, [fn](Node*) { fn(); });
				fitItemToScaledSprite(item);
				_buttonMenu->addChild(item);
				item->setPosition(_buttonMenu->convertToNodeSpace(at));
			};
			button("Fetch", 60, 0.7f, Vec2(cx + 95.f, top - 74.f), [this] { onFetch(); });
			_status = Label::createWithBMFont(font("bigFont.fnt"), "Enter a level ID, then Fetch.");
			_status->setScale(0.45f);
			_status->setPosition(Vec2(cx, top - 128.f));
			GameToolbox::limitLabelWidth(_status, 310.f, 0.45f, 0.f);
			_mainLayer->addChild(_status);
			button("Clear Local", 110, 0.65f, Vec2(cx - 70.f, top - 168.f), [this] { onClearLocal(); });
			button("Clear Fetched", 110, 0.65f, Vec2(cx + 70.f, top - 168.f), [this] { onClearFetched(); });
			return true;
		}

		// FUN_14011ef00
		void onFetch()
		{
			const int id = std::atoi(_idInput->getString().c_str());
			if (id < 1)
			{
				_status->setString("Enter a valid level ID.");
				return;
			}
			const int version = std::atoi(_versionInput->getString().c_str());
			auto* glm = GameLevelManager::getInstance();
			glm->evictDeathDataCache(id);
			glm->getDeathData(id, version, true);
			_fetchID = id;
			_fetchVersion = version;
			_fetchTime = 0.f;
			_status->setString("Fetching...");
			unschedule("fetch");
			schedule([this](float dt) { poll(dt); }, 0.15f, "fetch");
		}

		// FUN_14011f210
		void poll(float dt)
		{
			_fetchTime += dt;
			if (GameLevelManager::getInstance()->isDeathDataFetched(_fetchID))
			{
				unschedule("fetch");
				showResult();
				return;
			}
			if (_fetchTime > 6.f)
			{
				unschedule("fetch");
				_status->setString("Fetch failed.");
			}
		}

		// FUN_14011f2f0
		void showResult()
		{
			auto* glm = GameLevelManager::getInstance();
			const std::string data = glm->getDeathDisplayData(_fetchID);
			const int version = glm->getDeathDataVersion(_fetchID);
			glm->evictDeathDataCache(_fetchID);
			if (data.empty())
			{
				_status->setString(_fetchVersion < 1 ? fmt::format("No death data for level {}.", _fetchID)
													 : fmt::format("No death data for level {} (v{}).", _fetchID, _fetchVersion));
				return;
			}
			const size_t bar = data.find('|');
			const std::string spots = bar == std::string::npos ? data : data.substr(0, bar);
			const std::string rest = bar == std::string::npos ? std::string() : data.substr(bar + 1);
			const int spotCount = 1 + (int)std::count(spots.begin(), spots.end(), ';');
			// the 102nd comma field of the part after the bar
			int players = 0, field = 0;
			size_t start = 0;
			for (size_t i = 0; i <= rest.size(); i++)
			{
				if (i != rest.size() && rest[i] != ',') continue;
				if (field == 101)
				{
					players = std::atoi(rest.substr(start, i - start).c_str());
					break;
				}
				field++;
				start = i + 1;
			}
			if (GJGameLevel* level = _editor->getLevel())
			{
				level->_deathData.globalVersion = _fetchID;   // +0x7c0
				level->_deathData.globalCount = version;      // +0x7c4
				level->_deathData.globalBlob = data;          // +0x7c8
			}
			_status->setString(fmt::format("v{}   {} players   {} spots", version, players, spotCount));
		}

		// FUN_14011fa10 (FUN_140266480, GJGameLevel's tracker strings and counters; the marker cells; not the version)
		void onClearLocal()
		{
			GJGameLevel* level = _editor->getLevel();
			if (!level) return;
			auto& d = level->_deathData;
			d.buckets.clear();
			d.runs.clear();
			d.sessionOrder.clear();
			d.sessionRuns.clear();
			d.sessionLog.clear();
			d.sessionLogZ.clear();
			d.sessionLogDirty = false;
			d.sessionStart = d.sessionLast = d.sessionPlaytime = d.totalPlaytime = d.k145 = 0;
			d.markerCells.clear();
			d.dirty = false;
			_status->setString("Local death data cleared.");
		}

		// FUN_14011faa0
		void onClearFetched()
		{
			GJGameLevel* level = _editor->getLevel();
			if (!level) return;
			level->_deathData.globalVersion = 0;
			level->_deathData.globalCount = 0;
			level->_deathData.globalBlob.clear();
			_status->setString("Fetched death data cleared.");
		}

		LevelEditorLayer* _editor = nullptr;   // +0x3e8
		GDTextInput* _idInput = nullptr;       // +0x3f0
		GDTextInput* _versionInput = nullptr;  // +0x3f8
		Label* _status = nullptr;              // +0x400
		int _fetchID = 0, _fetchVersion = 0;   // +0x408, +0x40c
		float _fetchTime = 0.f;                // +0x410
	};

	// AudioAssetsPopup (init 0xbde40, EditorPauseLayer's FUN_140183210)
	class AudioAssetsPopup : public SetupTriggerPopup
	{
	public:
		static AudioAssetsPopup* create(LevelEditorLayer* editor)
		{
			auto* r = new AudioAssetsPopup();
			if (r->initLayer(editor))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		bool initLayer(LevelEditorLayer* editor)
		{
			if (!initPopup(340.f, 170.f, 2)) return false;
			GJGameLevel* level = editor->getLevel();
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f;
			const float top = win.height * 0.5f + 85.f;
			addTitle("Level Audio");
			auto closeSprite = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSprite->setScale(0.8f);
			auto closeItem = MenuItemSpriteExtra::create(closeSprite, [this](Node*) { close(); });
			fitItemToScaledSprite(closeItem);
			closeItem->setSizeMult(1.5f);
			_buttonMenu->addChild(closeItem);
			closeItem->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx - 170.f) + 8.f, top - 12.f)));
			auto help = InfoAlertButton::create("Level Audio",
				"Downloads all songs and SFX used in this level.\n<cy>Size</c> is total audio vs the <cy>upload limit</c>. <cr>Red</c> means the level cannot be uploaded.",
				0.9f);
			_buttonMenu->addChild(help);
			help->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx + 170.f) - 16.f, top - 16.f)));

			auto widget = CustomSongWidget::create(level->_songID, level->_officialSongID);
			_mainLayer->addChild(widget, 2);
			widget->setPosition(Vec2(cx, win.height * 0.5f - 6.f));
			widget->updateWithMultiAssets(editor->songIDString(), editor->sfxIDString(), 0);
			return true;
		}
	};
}

void showDeathStats(LevelEditorLayer* editor) { DeathStatsPopup::create(editor)->show(); }
void showAudioAssets(LevelEditorLayer* editor) { AudioAssetsPopup::create(editor)->show(); }

namespace
{
	// AutoBackupOptionsPopup (init 0xcda10): Max per level, Prune Now, Delete All
	class AutoBackupOptionsPopup : public SetupTriggerPopup
	{
	public:
		static AutoBackupOptionsPopup* create()
		{
			auto* r = new AutoBackupOptionsPopup();
			if (r->initLayer())
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

		// 0xce270
		float getValue(int tag) override { return tag == -1 ? (float)maxBackupsPerLevel() : SetupTriggerPopup::getValue(tag); }
		// 0xce2a0: stored + 1, 0 means unset
		void onValueChanged(int tag, float value) override
		{
			if (tag == -1) GameManager::getInstance()->setIntGameVariable("0236", std::clamp((int)value, 0, 1000) + 1);
		}

	private:
		bool initLayer()
		{
			if (!initPopup(340.f, 220.f, 1)) return false;
			const Size win = Director::getInstance()->getVisibleSize();
			const float cx = win.width * 0.5f, cy = win.height * 0.5f;
			addTitle("Auto-Backup Options");
			auto font = [](const char* n) { return GameToolbox::getTextureString(n); };
			auto info = InfoAlertButton::create("Auto-Backup Options",
				"<cy>Max per level:</c> number of backups kept for each level. When the limit is reached, the oldest is deleted when a new backup "
				"is created. 0 = unlimited.\n\n<cg>Prune Now:</c> applies the current limit immediately.\n<cr>Delete All:</c> deletes all backups.", 0.9f);
			_buttonMenu->addChild(info);
			info->setPosition(_buttonMenu->convertToNodeSpace(Vec2((cx + 170.f) - 18.f, (cy + 110.f) - 19.f)));

			ValueControl c;
			c.tag = -1;
			c.label = "Max per level (0 = unlimited):";
			c.position = Vec2(cx, cy + 40.f);
			c.scale = 0.6f;
			c.noSlider = true;
			c.arrows = true;
			c.labelAbove = true;
			c.labelScale = 0.55f;
			c.type = 3;
			c.maxChars = 4;
			c.minValue = 0.f;
			c.maxValue = 1000.f;
			createValueControl(c);
			_limitAlways[-1] = true;
			_limitValues[-1] = true;

			_status = Label::createWithBMFont(font("chatFont.fnt"), "");
			_status->setScale(0.55f);
			_status->setPosition(Vec2(cx, cy - 2.f));
			_mainLayer->addChild(_status);
			updateStatus();

			auto button = [&](const char* text, const char* frame, float x, std::function<void()> cb) {
				auto s = ButtonSprite::create(text, 64, 0, 0.45f, true, font("bigFont.fnt"), font(frame), 24.f);
				auto b = MenuItemSpriteExtra::create(s, [cb = std::move(cb)](Node*) { cb(); });
				_buttonMenu->addChild(b);
				b->setPosition(_buttonMenu->convertToNodeSpace(Vec2(x, cy - 40.f)));
			};
			button("Prune Now", "GJ_button_05.png", cx - 45.f, [this] { onPrune(); });
			button("Delete All", "GJ_button_06.png", cx + 45.f, [this] { onDeleteAll(); });
			auto okSprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, font("goldFont.fnt"), font("GJ_button_01.png"), 30.f);
			auto ok = MenuItemSpriteExtra::create(okSprite, [this](Node*) { close(); });
			_buttonMenu->addChild(ok);
			ok->setPosition(_buttonMenu->convertToNodeSpace(Vec2(cx, (cy - 110.f) + 25.f)));
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}

		// 0xce400
		void updateStatus() { _status->setString(backupSummary(listBackups(backupDirectorySlash()))); }

		// 0xce640 + FLAlert_Clicked 0xcf000, tag 1
		void onPrune()
		{
			const int limit = maxBackupsPerLevel();
			const std::string dir = backupDirectorySlash();
			const int count = pruneBackups(dir, limit, "", true);
			if (count == 0)
			{
				addChild(TextAlertPopup::create("Nothing to prune", 0.5f, 0.6f, 0x96), 100);
				return;
			}
			auto alert = AlertLayer::create("Prune Backups",
				fmt::format("Delete <cy>{}</c> old backup{}?\n<cy>Keeps the newest {} for each level.</c>", count, count == 1 ? "" : "s", limit),
				"Back", "Prune", 380.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert, dir, limit](Node*) {
				alert->close();
				const int removed = pruneBackups(dir, limit);
				addChild(TextAlertPopup::create(fmt::format("Removed {} backup{}", removed, removed == 1 ? "" : "s"), 0.5f, 0.6f, 0x96), 100);
				updateStatus();
			});
			alert->show();
		}

		// 0xcea60 + FLAlert_Clicked 0xcf000, tag 2: the files with a level key
		void onDeleteAll()
		{
			const std::string dir = backupDirectorySlash();
			int count = 0, size = 0;
			for (const BackupFile& b : listBackups(dir))
				if (!b.key.empty())
				{
					count++;
					size += b.size;
				}
			if (count == 0)
			{
				addChild(TextAlertPopup::create("No backups", 0.5f, 0.6f, 0x96), 100);
				return;
			}
			auto alert = AlertLayer::create("Delete All",
				fmt::format("Delete all <cy>{}</c> backup{} ({})?\n<cy>This cannot be undone.</c>", count, count == 1 ? "" : "s", fileSizeString(size)),
				"Back", "Delete", 380.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert, dir](Node*) {
				alert->close();
				for (const BackupFile& b : listBackups(dir))
					if (!b.key.empty()) std::remove((dir + b.file).c_str());
				updateStatus();
			});
			alert->show();
		}

		Label* _status = nullptr;   // +0x3f8
	};
}

void showAutoBackupOptions() { AutoBackupOptionsPopup::create()->show(); }
