// GD's EditLevelLayer, ported from the 2.2091 PC binary.
#include "EditLevelLayer.h"
#include "WindowLayout.h"
#include <algorithm>
#include <cctype>
#include <fmt/format.h>
#include <axmol/audio/AudioEngine.h>
#include "AlertLayer.h"
#include "DeathTrackerPopup.h"
#include "EmoteSprite.h"
#include "EmoteText.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GJGameLevel.h"
#include "GJSearchObject.h"
#include "GameLevelManager.h"
#include "GameManager.h"
#include "GameOptionsLayer.h"
#include "LevelBrowserLayer.h"
#include "LevelEditorLayer.h"
#include "LevelLeaderboard.h"
#include "LevelTools.h"
#include "LocalLevelManager.h"
#include "MenuItemSpriteExtra.h"
#include "MusicDownloadManager.h"
#include "OnlineUI.h"
#include "PlayLayer.h"
#include "SetIDPopup.h"
#include "TextAlertPopup.h"
#include "TextArea.h"
#include "editor/LevelPagePopups.h"
#include "editor/LocalLevelExport.h"
#include "CreatorDestinations.h"
#include "external/base64.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
	std::string decodeDescription(const std::string& b64) { return GameLevelManager::decodeDescription(b64); }
	std::string encodeDescription(const std::string& raw) { return GameLevelManager::encodeDescription(raw); }

	// GameToolbox::alignItemsHorisontally (IDA 2.206 :42056): the items' scaled widths plus `gap` between them,
	// centred on 0, each at (x, 0) + offset
	void alignItemsHorisontally(const std::vector<Node*>& items, float gap, Vec2 offset)
	{
		float total = -gap;
		for (Node* n : items) total += gap + n->getContentSize().width * n->getScale();
		float x = -(total * 0.5f);
		for (Node* n : items)
		{
			const float w = n->getContentSize().width * n->getScale();
			n->setPosition(Vec2(x + w * 0.5f, 0.f) + offset);
			x += gap + w;
		}
	}

	// GJGameLevel::getSongName: the custom song's name ("Unknown" without its info) or the official track's title
	std::string songName(GJGameLevel* level)
	{
		if (level->_songID != 0)
		{
			auto info = MusicDownloadManager::getInstance()->getSongInfoObject(level->_songID);
			return info ? info->songName : "Unknown";
		}
		return LevelTools::getAudioTitle(level->_officialSongID);
	}

	int coderInt(GJGameLevel* level, const char* key)
	{
		const GameToolbox::GDNode* n = level->_coderKeys ? level->_coderKeys->get(key) : nullptr;
		return n ? n->asInt() : 0;
	}
	bool coderBool(GJGameLevel* level, const char* key)
	{
		const GameToolbox::GDNode* n = level->_coderKeys ? level->_coderKeys->get(key) : nullptr;
		return n && n->asBool();
	}
	void setCoderInt(GJGameLevel* level, const char* key, int v)
	{
		if (!level->_coderKeys)
		{
			level->_coderKeys = std::make_shared<GameToolbox::GDNode>();
			level->_coderKeys->kind = GameToolbox::GDNode::Kind::Dict;
		}
		auto& n = level->_coderKeys->dict[key];
		n.kind = GameToolbox::GDNode::Kind::Int;
		n.text = std::to_string(v);
	}

	// GameLevelManager::getNextLevelName (2.2081 0x144b30): a name ending in digits counts them up (zero padded to
	// their width) to the first name no created level has (999 tries); otherwise " 2" is appended (names under 19)
	std::string nextLevelName(const std::string& name)
	{
		size_t digits = 0;
		while (digits < name.size() && std::isdigit((unsigned char)name[name.size() - 1 - digits])) digits++;
		if (digits > 0)
		{
			const std::string prefix = name.substr(0, name.size() - digits);
			int n = std::atoi(name.substr(name.size() - digits).c_str());
			auto llm = LocalLevelManager::sharedState();
			for (int tries = 0; tries <= 999; tries++)
			{
				std::string num = std::to_string(++n);
				if (num.size() < digits) num = std::string(digits - num.size(), '0') + num;
				const std::string candidate = prefix + num;
				if (!llm->levelNamed(candidate)) return candidate;
			}
			return name;
		}
		return name.size() < 19 ? name + " 2" : name;
	}

	void noUpload(const char* what)
	{
		AlertLayer::create("Under Construction",
			fmt::format("<cy>{}</c> is not available in OpenDash yet.", what), "OK", 300.f, nullptr)->show();
	}
}

// GJGameLevel::copyLevelInfo (2.2091 0x267010): what a clone takes over (the k-keys of those fields); the name is
// getNextLevelName of the old one, coins are unverified, k81 = old k80 + k81, k80 = 0
void GJGameLevel::copyLevelInfo(GJGameLevel* from)
{
	GJGameLevel* to = this;
	to->_levelName = nextLevelName(from->_levelName);
	to->_levelString = from->_levelString;
	to->_officialSongID = from->_officialSongID;
	to->_songID = from->_songID;
	to->_2P = from->_2P;
	to->_length = from->_length;
	to->_timestamp = from->_timestamp;
	to->_coins = from->_coins;
	to->_coinVerified[0] = to->_coinVerified[1] = to->_coinVerified[2] = false;   // unverifyCoins
	to->_editorTimeTotal = from->_editorTime + from->_editorTimeTotal;
	to->_editorTime = 0;
	to->_songIDs = from->_songIDs;
	to->_capacityString = from->_capacityString;   // the 2.2091 level copy copies m_capacityString too
	to->_sfxIDs = from->_sfxIDs;
	to->_songSize = from->_songSize;
	to->_creatorControls = from->_creatorControls;
	to->_controlsB64 = from->_controlsB64;
	to->_controlsSource = from->_controlsSource;
	to->_controlsFromCreator = from->_controlsFromCreator;
	if (from->_coderKeys)
	{
		// kI5 tab, kI4 page, kI3 zoom, kI1/kI2 camera, kI7 group, k101 camera positions, k102/k103, k91 locked
		// layers, k148, k156
		for (const char* k : {"kI5", "kI4", "kI3", "kI1", "kI2", "kI7", "k101", "k102", "k103", "k91", "k148", "k156"})
			if (const GameToolbox::GDNode* n = from->_coderKeys->get(k))
			{
				if (!to->_coderKeys)
				{
					to->_coderKeys = std::make_shared<GameToolbox::GDNode>();
					to->_coderKeys->kind = GameToolbox::GDNode::Kind::Dict;
				}
				to->_coderKeys->dict[k] = *n;
			}
	}
}

Scene* EditLevelLayer::scene(GJGameLevel* level)
{
	auto scene = Scene::create();
	scene->addChild(EditLevelLayer::create(level));
	return WindowLayout::rebuildable(scene, [level] { return EditLevelLayer::scene(level); });
}

EditLevelLayer* EditLevelLayer::create(GJGameLevel* level)
{
	auto ret = new EditLevelLayer();
	if (ret->init(level))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

// EditLevelLayer::init (2.2091 0x1784a0)
bool EditLevelLayer::init(GJGameLevel* level)
{
	if (!Layer::init()) return false;
	_level = level;
	_originalName = level->_levelName;

	const Size win = Director::getInstance()->getCanvasSize();
	const float sL = OnlineUI::screenLeft(), sR = OnlineUI::screenRight();
	const float sT = OnlineUI::screenTop(), sB = OnlineUI::screenBottom();
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");

	// background: GJ_gradientBG at (-5, -5), window + 10, tinted (0, 102, 255); the plain name (there is no -uhd file)
	if (auto bg = Sprite::create("GJ_gradientBG.png"))
	{
		bg->setAnchorPoint({0.f, 0.f});
		addChild(bg, -2);
		bg->setScaleX((win.width + 10.f) / bg->getContentSize().width);
		bg->setScaleY((win.height + 10.f) / bg->getContentSize().height);
		bg->setPosition({-5.f, -5.f});
		bg->setColor({0, 102, 255});
	}

	auto artL = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	artL->setAnchorPoint({0.f, 0.f});
	artL->setPosition({sL - 1.f, sB - 1.f});
	addChild(artL, 1);
	auto artR = Sprite::createWithSpriteFrameName("GJ_sideArt_001.png");
	artR->setAnchorPoint({1.f, 0.f});
	artR->setPosition({sR + 1.f, sB - 1.f});
	artR->setFlippedX(true);
	addChild(artR, 1);

	// name box: square02b_001 (rect 80) 365 x 40, opacity 255, (0, 56, 141), z -1, at (w/2, top - 30)
	const Vec2 namePos{win.width * 0.5f, sT - 30.f};
	auto nameBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	nameBg->setOpacity(255);
	nameBg->setContentSize({365.f, 40.f});
	addChild(nameBg, -1);
	nameBg->setPosition(namePos);
	nameBg->setColor({0, 56, 141});

	// the name input (300 x 50, "Level Name", 20 characters, placeholder (120, 170, 240), placeholder scale 0.7) while
	// m_levelVersion < 2 and not uploaded; else the name as a goldFont label
	if (level->_version < 2 && !coderBool(level, "k15"))
	{
		_nameInput = GDTextInput::create(300.f, 50.f, "Level Name", "bigFont.fnt");
		addChild(_nameInput, 18);
		_nameInput->setTag(1);
		_nameInput->setPosition(namePos);
		_nameInput->setCharLimit(20);
		if (!level->_levelName.empty()) _nameInput->setString(level->_levelName);
		_nameInput->setLabelPlaceholderColor({120, 170, 240, 255});
		_nameInput->setLabelPlaceholderScale(0.7f);   // (+0x238)
		_nameInput->onClosed = [this](GDTextInput* in) { textInputClosed(in); };
	}
	else
	{
		auto name = Label::createWithBMFont(goldFont, level->_levelName);
		addChild(name, 20);
		name->setPosition(namePos);
	}

	// description box: 365 x 60 at (w/2, h/2 + 65); the input (365 x 50, "Description [Optional]", no label font)
	// shows its text through a chatFont TextArea 346.5 wide fitted to 54 high
	const Vec2 descPos{win.width * 0.5f, win.height * 0.5f + 65.f};
	auto descBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0, 0, 80, 80));
	descBg->setOpacity(255);
	descBg->setContentSize({365.f, 60.f});
	addChild(descBg, -1);
	descBg->setPosition(descPos);
	descBg->setColor({0, 56, 141});

	// CCTextInputNode::create(365, 50, "Description [Optional]", 24, null): the null label font makes no label
	_descInput = GDTextInput::create(365.f, 50.f, "Description [Optional]", "chatFont.fnt");
	addChild(_descInput, 20);   // (0x178d1a: z 0x14)
	_descInput->setTag(2);
	_descInput->setPosition(descPos);
	// setAllowedChars (0x178dbb), then the allowed characters cleared again (+0x281 = 1, +0x1e0 = "")
	_descInput->setAllowedChars("");
	_descInput->setUnicodeFilter(true);
	_descInput->setCharLimit(EmoteConfig::limits().maxComment * 17 + 180);   // (+0x260)
	_descInput->setEmoteLimit(EmoteConfig::limits().maxComment);              // (FUN_1400553e0)
	// TextArea::create("", "chatFont.fnt", 1, 346.5, (0.5, 0.5), 20, disableColor true, 0) -> addTextArea; +0x29c = 54
	if (auto area = EmoteText::create("", "chatFont.fnt", 1.f, 346.5f, {0.5f, 0.5f}, 20.f))
	{
		area->setDisableColor(true);
		area->setGDTextAreaLayout(true);
		_descInput->addTextArea(area);
	}
	_descInput->setTextAreaMaxHeight(54.f);
	_descInput->setLabelPlaceholderColor({120, 170, 240, 255});   // (+0x23c, then refreshLabel)
	_descInput->onClosed = [this](GDTextInput* in) { textInputClosed(in); };

	// the emote button: "easy" fitted to 18 (EmoteSprite::fitTo), size mult 1.5, z 25, at (desc.x + 182.5 + 17, desc.y)
	if (auto easy = EmoteSprite::createByName("easy"))
	{
		easy->fitTo(18.f, 0.f);   // (0x7f200: 18 high x the emote's own scale and offset)
		_emoteItem = MenuItemSpriteExtra::create(easy, [this](Node*) { onEmote(); });
		_emoteItem->setSizeMult(1.5f);
		auto emoteMenu = GDMenu::create();
		emoteMenu->addChild(_emoteItem);
		emoteMenu->setPosition({descPos.x + 182.5f + 17.f, descPos.y});
		addChild(emoteMenu, 25);
	}

	// the level's description, decoded (0x179070..0x179111)
	if (!level->_description.empty())
	{
		const std::string desc = decodeDescription(level->_description);
		if (!desc.empty()) _descInput->setString(desc);
	}

	// Edit / Play / Share, 20 apart, at (w/2, h/2 - 25)
	{
		auto menu = GDMenu::create();
		addChild(menu);
		auto edit = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_editBtn_001.png"), [this](Node*) { onEdit(); });
		auto play = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_playBtn2_001.png"), [this](Node*) { onPlay(); });
		auto share = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_shareBtn_001.png"), [this](Node*) { onShare(); });
		menu->addChild(edit);
		menu->addChild(play);
		menu->addChild(share);
		menu->alignItemsHorizontallyWithPadding(20.f);
		menu->setPosition({win.width * 0.5f, win.height * 0.5f - 25.f});
	}

	setupLevelInfo();

	// right: delete (top-right), move to top / bottom (edit_leftBtn 0.9, rotated 90 / -90, size mult 1.1), folder
	{
		auto menu = GDMenu::create();
		addChild(menu);
		auto del = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_deleteBtn_001.png"), [this](Node*) { confirmDelete(); });
		menu->addChild(del);
		del->setPosition(menu->convertToNodeSpace({sR - 30.f, sT - 30.f}));

		auto upSpr = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
		upSpr->setScale(0.9f);
		upSpr->setRotation(90.f);
		auto up = MenuItemSpriteExtra::create(upSpr, [this](Node*) { confirmMoveToTop(); });
		up->setSizeMult(1.1f);
		menu->addChild(up);
		up->setPosition(menu->convertToNodeSpace({sR - 30.f, win.height * 0.5f + 2.5f}));

		auto downSpr = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
		downSpr->setScale(0.9f);
		downSpr->setFlippedY(true);
		downSpr->setRotation(-90.f);
		auto down = MenuItemSpriteExtra::create(downSpr, [this](Node*) { confirmMoveToBottom(); });
		down->setSizeMult(1.1f);
		menu->addChild(down);
		down->setPosition(up->getPosition() + Vec2(0.f, -30.f));

		auto folderSpr = Sprite::createWithSpriteFrameName("gj_folderBtn_001.png");
		_folderLabel = Label::createWithBMFont(bigFont, fmt::format("{}", level->_folder));
		folderSpr->addChild(_folderLabel, 1);
		_folderLabel->setPosition({folderSpr->getContentSize().width * 0.5f, folderSpr->getContentSize().height * 0.5f + 1.f});
		GameToolbox::limitLabelWidth(_folderLabel, 24.f, 0.55f, 0.f);
		folderSpr->setScale(0.8f);
		auto folder = MenuItemSpriteExtra::create(folderSpr, [this](Node*) { onSetFolder(); });
		menu->addChild(folder);
		folder->setPosition(up->getPosition() + Vec2(0.f, 25.f));
	}

	// left column, 34 apart, centred on h/2: creator settings, clone (scaled to the settings button's width),
	// [platformer: leaderboard], export, [classic: death tracker], level options
	{
		auto menu = GDMenu::create();
		addChild(menu);
		std::vector<MenuItemSpriteExtra*> items;
		auto config = Sprite::createWithSpriteFrameName("sideBtn_config_001.png");
		items.push_back(MenuItemSpriteExtra::create(config, [this](Node*) {
			// 0x17b600. The delegate 0x17b640 puts the new text in the description field
			showCreatorSettings(_level, [this](const std::string& text) { if (_descInput) _descInput->setString(text); });
		}));
		auto fitTo = [config](Sprite* s) { s->setScale(config->getContentSize().width / s->getContentSize().width); return s; };
		items.push_back(MenuItemSpriteExtra::create(fitTo(Sprite::createWithSpriteFrameName("GJ_duplicateBtn_001.png")),
			[this](Node*) { confirmClone(); }));
		const bool platformer = level->_length == 5;
		if (platformer)
			items.push_back(MenuItemSpriteExtra::create(fitTo(Sprite::createWithSpriteFrameName("GJ_levelLeaderboardBtn_001.png")),
				[this](Node*) {
					// onGuidelines (0x179b40): the level's leaderboard, type 3
					LevelLeaderboard::create(_level, 3, GameManager::getInstance()->get<int>("gv_0164"))->show();
				}));
		items.push_back(MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_exportBtn_001.png"),
			[this](Node*) { onExport(); }));
		if (!platformer)
			items.push_back(MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("sideBtn_death_001.png"),
				[this](Node*) { DeathTrackerPopup::create(_level)->show(); }));
		items.push_back(MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("sideBtn_options_001.png"),
			[this](Node*) { GameOptionsLayer::createForLevel(_level)->show(); }));   // onLevelOptions
		const float span = (float)(items.size() - 1) * 34.f;
		for (size_t i = 0; i < items.size(); i++)
		{
			menu->addChild(items[i]);
			items[i]->setPosition(menu->convertToNodeSpace(
				{sL + 30.f, (win.height * 0.5f + span * 0.5f) - (float)(int)i * 34.f}));
		}
	}

	// back: GJ_arrow_01 size mult 1.6, z 1, at (left + 24, top - 23)
	{
		auto back = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png"), [this](Node*) { onBack(); });
		back->setSizeMult(1.6f);
		auto menu = GDMenu::create();
		menu->addChild(back);
		addChild(menu, 1);
		menu->setPosition({sL + 24.f, sT - 23.f});
	}
	// info (0x179cd0: the "Level Stats" popup): GJ_infoIcon size mult 2, z 2, at (left + 30, bottom + 30)
	{
		auto info = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png"),
			[this](Node*) { showLevelStats(_level); });
		info->setSizeMult(2.f);
		auto menu = GDMenu::create();
		menu->addChild(info);
		addChild(menu, 2);
		menu->setPosition({sL + 30.f, sB + 30.f});
	}

	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (OnlineUI::isPopupOpen()) return;
		if (e->getKeyCode() == KeyboardEvent::KeyCode::KEY_ESCAPE) onBack();   // keyBackClicked
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);
	return true;
}

// EditLevelLayer::setupLevelInfo (2.2091 0x179dc0)
void EditLevelLayer::setupLevelInfo()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float sB = OnlineUI::screenBottom();
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");
	const std::string goldFont = GameToolbox::getTextureString("goldFont.fnt");

	auto lenNode = Node::create();
	auto songNode = Node::create();
	auto infoNode = Node::create();
	addChild(lenNode);
	addChild(songNode);
	addChild(infoNode);
	auto timeIcon = Sprite::createWithSpriteFrameName("GJ_timeIcon_001.png");
	lenNode->addChild(timeIcon);
	auto noteIcon = Sprite::createWithSpriteFrameName("GJ_noteIcon_001.png");
	songNode->addChild(noteIcon);
	auto infoIcon = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
	infoNode->addChild(infoIcon);

	// labels: scale min(100 / width, 0.5)
	static const char* kLen[6] = {"Tiny", "Short", "Medium", "Long", "XL", "Plat."};
	auto lenLabel = Label::createWithBMFont(bigFont, (_level->_length >= 0 && _level->_length <= 5) ? kLen[_level->_length] : "Tiny");
	lenNode->addChild(lenLabel);
	lenLabel->setScale(std::min(100.f / lenLabel->getContentSize().width, 0.5f));
	auto songLabel = Label::createWithBMFont(bigFont, songName(_level));
	songNode->addChild(songLabel);
	songLabel->setScale(std::min(100.f / songLabel->getContentSize().width, 0.5f));

	// "Uploaded" / "Verified" / "Unverified", or "Unverified\nReq. Coins: 1, 2, 3" listing the unverified user coins
	std::string status;
	if (coderBool(_level, "k15"))
		status = "Uploaded";
	else if (_level->_isVerified)
		status = "Verified";
	else
	{
		status = "Unverified";
		if (_level->_coins > 0)
		{
			status = "Unverified\nReq. Coins: ";
			bool none = _level->_coinVerified[0];
			if (!none) status += "1";
			if (_level->_coins > 1 && !_level->_coinVerified[1])
			{
				if (!none) status += ", ";
				none = false;
				status += "2";
			}
			if (_level->_coins > 2 && !_level->_coinVerified[2])
			{
				if (!none) status += ", ";
				status += "3";
			}
		}
	}
	auto statusLabel = Label::createWithBMFont(bigFont, status);
	infoNode->addChild(statusLabel);
	GameToolbox::limitLabelWidth(statusLabel, 100.f, 0.5f, 0.f);
	infoIcon->setPosition(infoIcon->getPosition() + Vec2(0.f, 2.f));

	alignItemsHorisontally({timeIcon, lenLabel}, 4.f, Vec2::zero);
	alignItemsHorisontally({noteIcon, songLabel}, 4.f, Vec2::zero);
	alignItemsHorisontally({infoIcon, statusLabel}, 4.f, Vec2::zero);
	alignItemsHorisontally({lenNode, songNode, infoNode}, 140.f, {win.width * 0.5f, sB + 55.f});

	// "Version: %i" (m_levelVersion) at (w/2 - 75, bottom + 14), 0.6; "ID: %i" / "ID: na" (+ " (%i)" the original
	// level) at (w/2 + 75, bottom + 14), at most 150 wide and 0.6
	auto version = Label::createWithBMFont(goldFont, fmt::format("Version: {}", _level->_version));
	addChild(version);
	std::string idText = _level->_levelID != 0 ? fmt::format("ID: {}", _level->_levelID) : std::string("ID: na");
	if (_level->_copiedID != 0) idText = fmt::format("{} ({})", idText, _level->_copiedID);
	auto id = Label::createWithBMFont(goldFont, idText);
	addChild(id);
	const Vec2 base{win.width * 0.5f, sB + 14.f};
	version->setPosition(base + Vec2(-75.f, 0.f));
	id->setPosition(base + Vec2(75.f, 0.f));
	version->setScale(0.6f);
	if (id->getContentSize().width > 150.f) id->setScale(150.f / id->getContentSize().width);
	id->setScale(std::min(id->getScale(), 0.6f));
}

void EditLevelLayer::closeTextInputs()
{
	if (_nameInput) _nameInput->detach();
	if (_descInput) _descInput->detach();
}

// EditLevelLayer::textInputClosed (0x17a690)
void EditLevelLayer::textInputClosed(GDTextInput* input)
{
	if (input->getTag() == 1)
		_level->_levelName = input->getString();
	else if (input->getTag() == 2)
		_level->_description = encodeDescription(input->getString());
}

// EditLevelLayer::verifyLevelName (0x17cfa0)
void EditLevelLayer::verifyLevelName()
{
	if (_level->_levelName.empty()) _level->_levelName = "Unknown";
	if (_level->_levelName == _originalName) return;
	setCoderInt(_level, "k46", 0);
	int highest = 0, same = 0;
	for (GJGameLevel* l : LocalLevelManager::sharedState()->localLevels())
		if (l->_levelName == _level->_levelName)
		{
			same++;
			highest = std::max(highest, coderInt(l, "k46"));
		}
	if (same > 1) setCoderInt(_level, "k46", highest + 1);
}

// EditLevelLayer::onEdit (0x17b800): the editor, sceneEnum 3
void EditLevelLayer::onEdit()
{
	if (_leaving) return;
	closeTextInputs();
	_leaving = true;
	GameManager::getInstance()->_sceneEnum = 3;
	verifyLevelName();
	LocalLevelManager::sharedState()->save();
	AudioEngine::stopAll();
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, LevelEditorLayer::scene(_level)));
}

// EditLevelLayer::onPlay (0x17b0f0): playSound_01 (0.3), the name verified, two frames later the PlayLayer (fade 0.5).
// The "Load Save" branch is not ported: GD asks "There is a <cg>saved</c> <cy>checkpoint</c> for this level..." when the level
// holds a saved platformer checkpoint (+0x660, save key k128: PlayLayer's whole CheckpointObject serialized and
// compressed on quit, 0x517f10 / 0x5302f0), which OpenDash's in-memory checkpoints cannot write or load.
void EditLevelLayer::onPlay()
{
	if (_leaving) return;
	closeTextInputs();
	_leaving = true;
	AudioEngine::stopAll();
	GameToolbox::playEffect("playSound_01.ogg", 0.3f);
	verifyLevelName();
	LocalLevelManager::sharedState()->save();
	GJGameLevel* level = _level;
	runAction(Sequence::create(DelayTime::create(0.f), DelayTime::create(0.f), CallFunc::create([level]() {
		GameManager::getInstance()->_sceneEnum = 3;
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, PlayLayer::scene(level)));
	}), nullptr));
}

// EditLevelLayer::onShare (0x17b9b0): OpenDash does not upload; GD's own refusals first
void EditLevelLayer::onShare()
{
	closeTextInputs();
	if (_level->_levelString.empty())
	{
		AlertLayer::create("Empty", "You cannot share an empty level.", "OK", 380.f, nullptr)->show();
		return;
	}
	noUpload("Uploading levels");
}

void EditLevelLayer::confirmDelete()
{
	closeTextInputs();
	auto alert = AlertLayer::create("Delete Level",
		"Are you sure you want to <cr>delete</c> this level?\n<cy>This action cannot be undone.</c>", "NO", "YES", 340.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		// FLAlert_Clicked 4: GameLevelManager::deleteLevel, onBack
		GameLevelManager::getInstance()->deleteLevel(_level);
		LocalLevelManager::sharedState()->save();
		_originalName = _level->_levelName;   // (no verify: the level is gone)
		_leaving = false;
		onBack();
	});
	alert->show();
}

void EditLevelLayer::confirmClone()
{
	closeTextInputs();
	auto alert = AlertLayer::create("Clone Level", "Create a <cl>copy</c> of this <cg>level</c>?", "NO", "YES", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		// FLAlert_Clicked 7: createNewLevel + copyLevelInfo, the copy's m_originalLevel = this one's, then the copy's page
		if (_leaving) return;
		_leaving = true;
		GameManager::getInstance()->_sceneEnum = 2;
		GJGameLevel* copy = GameLevelManager::getInstance()->createNewLevel();
		copy->copyLevelInfo(_level);
		verifyLevelName();
		copy->_copiedID = _level->_copiedID;
		LocalLevelManager::sharedState()->save();
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, EditLevelLayer::scene(copy)));
	});
	alert->show();
}

void EditLevelLayer::confirmMoveToTop()
{
	closeTextInputs();
	auto alert = AlertLayer::create("Move to Top", "Move this level to the top of the created levels list?", "NO", "YES", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		// FLAlert_Clicked 8: to index 0 of the local levels, updateLevelOrder
		auto llm = LocalLevelManager::sharedState();
		auto& v = llm->localLevels();
		auto it = std::find(v.begin(), v.end(), _level);
		if (it == v.end()) return;
		v.erase(it);
		v.insert(v.begin(), _level);
		llm->updateLevelOrder();
		llm->save();
	});
	alert->show();
}

void EditLevelLayer::confirmMoveToBottom()
{
	closeTextInputs();
	auto alert = AlertLayer::create("Move to Bottom", "Move this level to the bottom of the created levels list?", "NO", "YES", 300.f, nullptr, nullptr);
	alert->setBtn2Callback([this, alert](Node*) {
		alert->close();
		// FLAlert_Clicked 12: to the end of the local levels, updateLevelOrder
		auto llm = LocalLevelManager::sharedState();
		auto& v = llm->localLevels();
		auto it = std::find(v.begin(), v.end(), _level);
		if (it == v.end()) return;
		v.erase(it);
		v.push_back(_level);
		llm->updateLevelOrder();
		llm->save();
	});
	alert->show();
}

// EditLevelLayer::onSetFolder (0x17cb00) / setIDPopupClosed (0x17cb90): folder 0..999 (k84)
void EditLevelLayer::onSetFolder()
{
	closeTextInputs();
	showSetFolderPopup(_level->_folder, true, "Set Folder", [this](int value) {
		_level->_folder = std::clamp(value, 0, 999);
		_folderLabel->setString(fmt::format("{}", _level->_folder));
		GameToolbox::limitLabelWidth(_folderLabel, 24.f, 0.55f, 0.f);
		LocalLevelManager::sharedState()->save();
	});
}

// 0x17cc10: LocalLevelManager's export of this level
void EditLevelLayer::onExport()
{
	retain();
	exportLevels({_level}, [this](int result) {
		if (result >= 1) addChild(TextAlertPopup::create("Level exported!", 0.5f, 0.6f, 150), 100);
		else if (result == 0) AlertLayer::create("Error", "Failed to export level.", "OK", 250.f, nullptr)->show();
		release();
	});
}

// EditLevelLayer::onBack (0x17cdf0): the last browser search; My Levels after New (+0x540) or without one
void EditLevelLayer::onBack()
{
	if (_leaving) return;
	closeTextInputs();
	verifyLevelName();
	_leaving = true;
	LocalLevelManager::sharedState()->save();
	auto glm = GameLevelManager::getInstance();
	Scene* next = nullptr;
	if (glm->_lastBrowserSearch && !glm->_newLevelBack) next = LevelBrowserLayer::scene(glm->_lastBrowserSearch->clone());
	glm->_newLevelBack = false;
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, next ? next : CreatorDestinations::myLevels()));
}

// 0x17b6c0: the description's emote picker, toggled
void EditLevelLayer::onEmote()
{
	if (_picker)
	{
		_picker->close();
		_picker = nullptr;
		return;
	}
	if (!_emoteItem || !_descInput) return;
	const Vec2 anchor = _emoteItem->getParent()->convertToWorldSpace(_emoteItem->getPosition());
	_picker = EmotePickerPopup::createForInput(_descInput, &anchor, EmoteConfig::limits().maxComment, 180, this);
	if (_picker) _picker->show();
}

void EditLevelLayer::emotePickerClosed(EmotePickerPopup* picker)
{
	if (_picker == picker) _picker = nullptr;
}

// LevelCell::onClick for a created level
void CreatorDestinations::editLevel(GJGameLevel* level)
{
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, EditLevelLayer::scene(level)));
}
