#include "RatePopups.h"

#include <fmt/format.h>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GameLevelManager.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

static ui::Scale9Sprite* addPanel(Node* parent, float w, float h)
{
	const Size win = Director::getInstance()->getCanvasSize();
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	bg->setContentSize({w, h});
	parent->addChild(bg, -1);
	bg->setPosition({win.width * 0.5f, win.height * 0.5f});
	return bg;
}

// -------------------------------------------------------------------------------------------------

LikeItemLayer* LikeItemLayer::create(int type, int itemID, int special, std::function<void(bool)> onLiked)
{
	auto ret = new (std::nothrow) LikeItemLayer();
	if (ret && ret->init() && ret->initLayer(type, itemID, special))
	{
		ret->_onLiked = onLiked;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool LikeItemLayer::initLayer(int type, int itemID, int special)
{
	_type = type;
	_itemID = itemID;
	_special = special;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	addPanel(_mainLayer, 200.f, 115.f);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);

	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	closeSpr->setScale(0.8f);
	auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
	closeBtn->setSizeMult(1.5f);
	menu->addChild(closeBtn);
	closeBtn->setPosition({hw - 100.f + 5.f, hh + 57.5f - 5.f});

	auto likeSpr = Sprite::createWithSpriteFrameName("GJ_likeBtn_001.png");
	likeSpr->setScale(0.9f);
	auto like = OnlineUI::item(likeSpr, [this](Node*) { triggerLike(true); });
	menu->addChild(like);
	like->setPosition({hw - 43.f, hh - 15.f});
	auto dislikeSpr = Sprite::createWithSpriteFrameName("GJ_dislikeBtn_001.png");
	dislikeSpr->setScale(0.9f);
	auto dislike = OnlineUI::item(dislikeSpr, [this](Node*) { triggerLike(false); });
	menu->addChild(dislike);
	dislike->setPosition({hw + 43.f, hh - 15.f});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Vote");
	title->setPosition({hw, hh + 57.5f - 20.f});
	_mainLayer->addChild(title);
	return true;
}

// triggerLike (:380622-380638): send, tell the owner, close
void LikeItemLayer::triggerLike(bool like)
{
	GameLevelManager::getInstance()->likeItem(_type, _itemID, like, _special);
	if (_onLiked) _onLiked(like);
	close();
}

// -------------------------------------------------------------------------------------------------

RateStarsLayer* RateStarsLayer::create(int levelID, bool platformer)
{
	auto ret = new (std::nothrow) RateStarsLayer();
	if (ret && ret->init() && ret->initLayer(levelID, platformer))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool RateStarsLayer::initLayer(int levelID, bool platformer)
{
	_levelID = levelID;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	addPanel(_mainLayer, 380.f, 180.f);
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), platformer ? "Rate Moons" : "Rate Stars");
	title->setPosition({hw, hh + 90.f - 20.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	std::vector<Node*> rowA, rowB;
	for (int r = 1; r <= 10; r++)
	{
		// getStarsButton (:388497-388523): bigFont "%i" on GJ_button_01, width 20, height 30, scale 0.5
		auto spr = ButtonSprite::create(fmt::format("{}", r), 20, 0, 0.5f, false, GameToolbox::getTextureString("bigFont.fnt"),
										GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
		auto item = OnlineUI::item(spr, [this, r](Node*) { selectRating(r); });
		menu->addChild(item);
		item->setTag(r);
		_stars.push_back(item);
		(r <= 5 ? rowA : rowB).push_back(item);
	}
	OnlineUI::alignItemsHorisontally(rowA, 18.f, {hw - 30.f, hh + 23.f + 3.f});
	OnlineUI::alignItemsHorisontally(rowB, 18.f, {hw - 30.f, hh - 23.f + 3.f});

	_face = Sprite::createWithSpriteFrameName("difficulty_00_btn_001.png");
	_face->setScale(0.9f);
	_mainLayer->addChild(_face, 11);
	_face->setPosition({hw - 30.f + 172.f, hh + 2.f});

	auto cancel = OnlineUI::item(ButtonSprite::create("Cancel"), [this](Node*) { close(); });
	menu->addChild(cancel);
	_submit = OnlineUI::item(ButtonSprite::create("Submit"), [this](Node*) {
		if (_selected == -1)
			return;
		// onRate (:388234-388276): close first, then send
		const int id = _levelID, stars = _selected;
		close();
		GameLevelManager::getInstance()->rateStars(id, stars);
	});
	menu->addChild(_submit);
	OnlineUI::alignItemsHorisontally({cancel, _submit}, 15.f, {hw, hh - 90.f + 25.f});
	selectRating(-1);
	return true;
}

// selectRating (:388134-388218)
void RateStarsLayer::selectRating(int rating)
{
	_selected = rating;
	for (auto s : _stars)
		static_cast<ButtonSprite*>(s->getSprite())->updateBGImage(GameToolbox::getTextureString(s->getTag() == rating ? "GJ_button_01.png" : "GJ_button_04.png"));
	_submit->getSprite()->setColor(rating == -1 ? Color32(166, 166, 166) : Color32(255, 255, 255));
	int face = 0;
	if (rating == 1) face = -1;
	else if (rating == 2) face = 1;
	else if (rating == 3) face = 2;
	else if (rating == 4 || rating == 5) face = 3;
	else if (rating == 6 || rating == 7) face = 4;
	else if (rating == 8 || rating == 9) face = 5;
	else if (rating == 10) face = 6;
	_face->setSpriteFrame(face == -1 ? std::string("difficulty_auto_btn_001.png") : fmt::format("difficulty_{:02}_btn_001.png", face));
}

// -------------------------------------------------------------------------------------------------

RateDemonLayer* RateDemonLayer::create(int levelID)
{
	auto ret = new (std::nothrow) RateDemonLayer();
	if (ret && ret->init() && ret->initLayer(levelID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool RateDemonLayer::initLayer(int levelID)
{
	_levelID = levelID;
	const Size win = Director::getInstance()->getCanvasSize();
	const float hw = win.width * 0.5f, hh = win.height * 0.5f;
	addPanel(_mainLayer, 380.f, 180.f);
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Rate Demon");
	title->setPosition({hw, hh + 90.f - 20.f});
	_mainLayer->addChild(title);

	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	// byte_983924: easy, medium, hard, insane, extreme demon faces
	static const int kFaces[5] = {7, 8, 6, 9, 10};
	std::vector<Node*> row;
	for (int i = 1; i <= 5; i++)
	{
		auto spr = Sprite::createWithSpriteFrameName(fmt::format("difficulty_{:02}_btn2_001.png", kFaces[i - 1]));
		spr->setScale(1.1f);
		auto item = OnlineUI::item(spr, [this, i](Node*) { selectRating(i); });
		menu->addChild(item);
		item->setTag(i);
		_faces.push_back(item);
		row.push_back(item);
	}
	OnlineUI::alignItemsHorisontally(row, 18.f, {hw, hh + 3.f});

	auto cancel = OnlineUI::item(ButtonSprite::create("Cancel"), [this](Node*) { close(); });
	menu->addChild(cancel);
	_submit = OnlineUI::item(ButtonSprite::create("Submit"), [this](Node*) {
		if (_selected == -1)
			return;
		GameLevelManager::getInstance()->rateDemon(_levelID, _selected, false);
		close();
	});
	menu->addChild(_submit);
	OnlineUI::alignItemsHorisontally({cancel, _submit}, 15.f, {hw, hh - 90.f + 25.f});
	selectRating(-1);
	return true;
}

// selectRating (:559177-559223): the picked face white, the rest grey
void RateDemonLayer::selectRating(int rating)
{
	_selected = rating;
	for (auto f : _faces)
		f->getSprite()->setColor(f->getTag() == rating ? Color32(255, 255, 255) : Color32(125, 125, 125));
	_submit->getSprite()->setColor(rating == -1 ? Color32(166, 166, 166) : Color32(255, 255, 255));
}
