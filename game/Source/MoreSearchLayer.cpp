#include "MoreSearchLayer.h"

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "LevelSearchLayer.h"
#include "LevelTools.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

MoreSearchLayer* MoreSearchLayer::create()
{
	auto ret = new (std::nothrow) MoreSearchLayer();
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// MoreSearchLayer::init (2.2081 0x312bd0): FLAlertLayer's init, then the popup's children (initLayer)
bool MoreSearchLayer::init()
{
	if (!PopupLayer::init())
		return false;
	return initLayer();
}

bool MoreSearchLayer::initLayer()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width / 2, cy = win.height / 2;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setOpacity(255);
	bg->setContentSize({440.f, 290.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition({cx, cy});

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.6f);
	_menu = GDMenu::create();
	_menu->addChild(closeBtn);
	closeBtn->setPosition(Vec2::zero);
	_menu->setPosition({cx - 220.f + 10.f, cy + 145.f - 10.f});
	_mainLayer->addChild(_menu, 10);

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Advanced Options");
	title->setScale(0.7f);
	_mainLayer->addChild(title, 20);
	title->setPosition({cx, cy + 145.f - 18.f});

	const float colL = cx - 170.f, colM = cx - 40.f, colR = cx + 90.f;
	const float r1 = cy + 90.f, r2 = cy + 50.f, r3 = cy + 10.f, r4 = cy - 30.f;
	addToggle("Uncompleted", "uncompleted_filter", {colL, r1});
	addToggle("Completed", "completed_filter", {colM, r1});
	addToggle("Original", "original_filter", {colR, r1});
	addToggle("Coins", "coin_filter", {colL, r2});
	addToggle("2-Player", "twoP_filter", {colM, r2});
	addToggle("Song", "enable_songFilter", {colR, r2});
	addToggle("No Star", "nostar_filter", {colL, r3});
	addToggle("Featured", "featured_filter", {colM, r3});
	addToggle("Epic", "epic_filter", {colR, r3});
	addToggle("Legendary", "legendary_filter", {colL, r4});
	addToggle("Mythic", "mythic_filter", {colM, r4});

	// song filter (:244641-244792)
	auto selectLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Select Song:");
	_mainLayer->addChild(selectLabel);
	selectLabel->setScale(0.5f);
	selectLabel->setPosition({cx, cy - 95.f});
	_selectNodes.push_back(selectLabel);

	auto normalSpr = ButtonSprite::create("Normal", 40, 0, 0.4f, false, GameToolbox::getTextureString("bigFont.fnt"),
										  GameToolbox::getTextureString("GJ_button_01.png"), 20.f);
	_normalBtn = OnlineUI::item(normalSpr, [this](Node*) { onSongMode(1); });
	_normalBtn->setSizeMult(1.1f);
	_menu->addChild(_normalBtn);
	_normalBtn->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace({cx - 30.f, cy - 70.f})));
	_normalBtn->setTag(1);
	_selectNodes.push_back(_normalBtn);

	auto customSpr = ButtonSprite::create("Custom", 40, 0, 0.4f, false, GameToolbox::getTextureString("bigFont.fnt"),
										  GameToolbox::getTextureString("GJ_button_01.png"), 20.f);
	_customBtn = OnlineUI::item(customSpr, [this](Node*) { onSongMode(2); });
	_customBtn->setSizeMult(1.1f);
	_menu->addChild(_customBtn);
	_customBtn->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace({cx + 30.f, cy - 70.f})));
	_customBtn->setTag(2);
	_selectNodes.push_back(_customBtn);

	_songLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), " ");
	_mainLayer->addChild(_songLabel);
	_songLabel->setPosition({cx, cy - 120.f});
	_songLabel->setScale(0.6f);
	_officialNodes.push_back(_songLabel);

	auto leftSpr = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
	leftSpr->setScale(1.2f);
	auto left = OnlineUI::item(leftSpr, [this](Node*) {
		const int s = OnlineUI::getIntForKey("song_filter");
		if (s != 1) selectSong(s - 1);
	});
	_menu->addChild(left);
	left->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace({cx - 120.f, cy - 120.f})));
	left->setSizeMult(2.f);
	_officialNodes.push_back(left);

	auto rightSpr = Sprite::createWithSpriteFrameName("edit_rightBtn_001.png");
	rightSpr->setScale(1.2f);
	auto right = OnlineUI::item(rightSpr, [this](Node*) {
		const int s = OnlineUI::getIntForKey("song_filter");
		if (s != 22) selectSong(s + 1);
	});
	_menu->addChild(right);
	right->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace({cx + 120.f, cy - 120.f})));
	right->setSizeMult(2.f);
	_officialNodes.push_back(right);

	auto fieldBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0, 0, 40, 40));
	fieldBg->setOpacity(100);
	fieldBg->setContentSize({180.f, 30.f});
	_mainLayer->addChild(fieldBg, -1);
	fieldBg->setPosition({cx, cy - 120.f});
	_customNodes.push_back(fieldBg);

	_songInput = GDTextInput::create(100.f, 50.f, "Enter song ID", "bigFont.fnt");
	_mainLayer->addChild(_songInput, 20);
	_songInput->setPosition({cx, cy - 120.f});
	_songInput->setMaxLabelScale(0.7f);
	_songInput->setMaxLabelWidth(160.f);
	_songInput->setCharLimit(15);
	_songInput->setAllowedChars("0123456789");
	_songInput->setLabelPlaceholderColor({120, 170, 240, 255});
	_songInput->setLabelPlaceholderScale(0.5f);
	_customNodes.push_back(_songInput);

	auto info = OnlineUI::item("GJ_infoIcon_001.png", [](Node*) {
		AlertLayer::create("Search Info", "Custom Songs: To only show levels using custom songs. Select Song and Custom but leave the textfield blank.",
						   "OK", 300.f, nullptr)->show();
	});
	info->setSizeMult(2.f);
	_menu->addChild(info);
	info->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace({cx + 220.f - 17.f, cy + 145.f - 17.f})));

	// :244793-244813
	onSongFilter(false);
	const bool custom = OnlineUI::getBoolForKey("customsong_filter");
	const bool enabled = OnlineUI::getBoolForKey("enable_songFilter");
	const int song = OnlineUI::getIntForKey("song_filter");
	onSongMode(custom ? 2 : 1);
	if (enabled && custom && song != 0)
		_songInput->setString(fmt::format("{}", song));
	return true;
}

// createToggleButton (:244227-244291): a 0.6 check at `world`, its bigFont label (scale min(80/w, 0.35))
// anchored left at world + (checkWidth * 0.4 + 8, 0)
void MoreSearchLayer::addToggle(const char* text, const char* key, Vec2 world)
{
	auto onSpr = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
	onSpr->setScale(0.6f);
	auto offSpr = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
	offSpr->setScale(0.6f);
	const std::string k = key;
	auto tog = MenuItemToggler::create(offSpr, onSpr, [this, k](MenuItemToggler*) {
		if (k == "enable_songFilter")
			onSongFilter(true);
		else
			OnlineUI::setBoolForKey(!OnlineUI::getBoolForKey(k), k);
	});
	tog->toggle(OnlineUI::getBoolForKey(k));
	_menu->addChild(tog);
	tog->setPosition(OnlineUI::toMenu(_menu, _mainLayer->convertToWorldSpace(world)));
	tog->setSizeMult(1.5f);

	auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
	_mainLayer->addChild(label);
	label->setAnchorPoint({0.f, 0.5f});
	label->setPosition(world + Vec2(onSpr->getContentSize().width * 0.5f * 0.8f + 8.f, 0.f));
	if (label->getContentSize().width > 80.f)
		label->setScale(80.f / label->getContentSize().width);
	label->setScale(std::min(label->getScale(), 0.35f));
}

// onSongFilter (:244105-244140)
void MoreSearchLayer::onSongFilter(bool fromButton)
{
	if (fromButton)
		OnlineUI::setBoolForKey(!OnlineUI::getBoolForKey("enable_songFilter"), "enable_songFilter");
	if (OnlineUI::getBoolForKey("enable_songFilter"))
		toggleSongNodes(OnlineUI::getBoolForKey("customsong_filter"), false);
	else
	{
		OnlineUI::setIntForKey(0, "song_filter");
		toggleSongNodes(false, true);
		selectSong(0);
	}
}

// toggleSongNodes (:244046-244089)
void MoreSearchLayer::toggleSongNodes(bool custom, bool hidden)
{
	const bool enabled = !hidden;
	for (auto n : _officialNodes) n->setVisible(!custom && enabled);
	for (auto n : _customNodes) n->setVisible(custom && enabled);
	for (auto n : _selectNodes) n->setVisible(enabled);
	_normalBtn->setEnabled(enabled);
	_customBtn->setEnabled(enabled);
}

// onSongMode (:244156-244211)
void MoreSearchLayer::onSongMode(int tag)
{
	const bool custom = tag == 2;
	const bool was = OnlineUI::getBoolForKey("customsong_filter");
	OnlineUI::setBoolForKey(custom, "customsong_filter");
	if (was != custom)
	{
		OnlineUI::setIntForKey(custom ? 0 : 1, "song_filter");
		_songInput->setString("");
	}
	static_cast<ButtonSprite*>(_normalBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(custom ? "GJ_button_04.png" : "GJ_button_01.png"));
	static_cast<ButtonSprite*>(_customBtn->getSprite())->updateBGImage(GameToolbox::getTextureString(custom ? "GJ_button_01.png" : "GJ_button_04.png"));
	toggleSongNodes(custom, !OnlineUI::getBoolForKey("enable_songFilter"));
	updateAudioLabel();
}

// updateAudioLabel (:243912-243947): "%02d: %s" of the 1-based track
void MoreSearchLayer::updateAudioLabel()
{
	const int v = OnlineUI::getIntForKey("song_filter");
	const int index = v <= 1 ? 1 : v;
	_songLabel->setString(fmt::format("{:02}: {}", index, LevelTools::getAudioTitle(index - 1)));
	_songLabel->setScale(std::min(0.8f, 200.f / _songLabel->getContentSize().width));
}

// selectSong (:243963-243978): clamped to 1..22
void MoreSearchLayer::selectSong(int song)
{
	song = std::max(1, std::min(22, song));
	OnlineUI::setIntForKey(song, "song_filter");
	updateAudioLabel();
}

// onClose (:240905-240935): a custom song id typed in the field becomes the filter
void MoreSearchLayer::close()
{
	_songInput->detach();
	const int id = GameToolbox::stoi(_songInput->getString());
	if (OnlineUI::getBoolForKey("enable_songFilter") && OnlineUI::getBoolForKey("customsong_filter"))
		OnlineUI::setIntForKey(id, "song_filter");
	PopupLayer::close();
}

// ---------------------------------------------------------------------------------------------------

DemonFilterSelectLayer* DemonFilterSelectLayer::create(LevelSearchLayer* delegate)
{
	auto ret = new (std::nothrow) DemonFilterSelectLayer();
	if (ret)
		ret->_delegate = delegate;   // GD's init takes no arguments: the delegate is in place before it runs
	if (ret && ret->init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// DemonFilterSelectLayer::init (2.2081 0x317950): FLAlertLayer's init, then the popup's children (initLayer)
bool DemonFilterSelectLayer::init()
{
	if (!PopupLayer::init())
		return false;
	return initLayer();
}

bool DemonFilterSelectLayer::initLayer()
{
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width / 2, cy = win.height / 2;

	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({380.f, 180.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition({cx, cy});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Demon Filter");
	title->setPosition({cx, cy + 90.f - 20.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	_mainLayer->addChild(menu, 10);
	const int stored = OnlineUI::getIntForKey("demon_filter");
	// byte_9819B0: any, easy, medium, hard, insane, extreme (the demon face numbers)
	static const int kTags[6] = {0, 7, 8, 6, 9, 10};
	std::vector<Node*> row;
	MenuItemSpriteExtra* selected = nullptr;
	for (int i = 0; i < 6; i++)
	{
		auto spr = Sprite::createWithSpriteFrameName(i == 0 ? std::string("difficulty_06_btn_001.png") : fmt::format("difficulty_{:02}_btn2_001.png", kTags[i]));
		spr->setScale(1.1f);
		const int tag = kTags[i];
		auto item = OnlineUI::item(spr, [this, tag](Node*) { selectRating(tag); });
		menu->addChild(item);
		_items.push_back(item);
		item->setTag(tag);
		row.push_back(item);
		if (tag == stored) selected = item;
	}
	OnlineUI::alignItemsHorisontally(row, 18.f, OnlineUI::toMenu(menu, {cx, cy + 3.f}));

	auto ok = OnlineUI::item(ButtonSprite::create("OK"), [this](Node*) { close(); });
	menu->addChild(ok);
	ok->setPosition(OnlineUI::toMenu(menu, {cx, cy - 90.f + 25.f}));

	if (selected)
		selectRating(selected->getTag());
	else
		selectRating(0);
	return true;
}

// selectRating (:240759-240789): the picked face white, the others grey
void DemonFilterSelectLayer::selectRating(int tag)
{
	_selected = tag;
	for (auto item : _items)
		if (auto spr = dynamic_cast<Sprite*>(item->getSprite()))
			spr->setColor(item->getTag() == tag ? Color32(255, 255, 255) : Color32(125, 125, 125));
}

// onClose (:239894-239906): the delegate gets the picked tier
void DemonFilterSelectLayer::close()
{
	if (_delegate)
		_delegate->demonFilterSelectClosed(_selected);
	_delegate = nullptr;
	PopupLayer::close();
}
