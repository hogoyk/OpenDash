#include "SecretLayer3.h"
#include "GameToolbox/rand.h"

#include <cstdlib>
#include <string>

#include "CircleWave.h"
#include "DialogLayer.h"
#include "GDMenu.h"
#include "GJChestSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "GetGJRewards.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "RewardUnlockLayer.h"
#include "SecretLayer2.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/platform/RenderView.h"
#include "axmol/renderer/CallbackCommand.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/scene/Scene.h"

#include <fmt/format.h>

USING_NS_AX;

namespace
{
	// MSVC RAND_MAX
	float rand01() { return (float)(GameToolbox::crand() % 32768) / 32767.f; }

	// CCMenuItemSpriteExtra::create (0x48940): GD scales the item, not the sprite
	MenuItemSpriteExtra* makeItem(Node* sprite, std::function<void(Node*)> cb)
	{
		auto item = MenuItemSpriteExtra::create(sprite, std::move(cb));
		item->useGDItemScale();
		return item;
	}

	// the demon's lines: character "...", white name
	DialogObject* line(const std::string& text, int frame, float scale = 1.f)
	{
		return DialogObject::create("...", text, frame, scale, false, Color32(255, 255, 255));
	}

	DialogObject* keymasterLine(const std::string& text, int frame)
	{
		return DialogObject::create("The Keymaster", text, frame, 1.f, false, Color32(255, 255, 255));
	}

	Size winSize() { return Director::getInstance()->getVisibleSize(); }
}

// ---- DungeonBarsSprite ---------------------------------------------------------------------------------------------

DungeonBarsSprite* DungeonBarsSprite::create()
{
	auto* node = new (std::nothrow) DungeonBarsSprite();
	if (node && node->init())
	{
		node->autorelease();
		return node;
	}
	AX_SAFE_DELETE(node);
	return nullptr;
}

// 0x585010
bool DungeonBarsSprite::init()
{
	if (!Node::init())
		return false;
	_barsSprite = Sprite::createWithSpriteFrameName("dungeon_bars_001.png");
	addChild(_barsSprite);
	_barsSprite->setPosition(Vec2(0.f, -2.f));
	return true;
}

// 0x585090: scissor at parent->convertToWorldSpace(position + (-70, -62.5)), size (140 x scaleX, 125 x scaleY); GD
// switches the scissor test off afterwards (it does not restore it)
void DungeonBarsSprite::visit(Renderer* renderer, const Mat4& parentTransform, uint32_t parentFlags)
{
	const Size size(140.f, 125.f);
	const Rect box(-size.width * 0.5f, -size.height * 0.5f, size.width, size.height);
	const float h = getScaleY() * box.size.height;
	const float w = getScaleX() * box.size.width;
	Vec2 origin = getPosition() + box.origin;
	if (Node* parent = getParent())
		origin = parent->convertToWorldSpace(origin);
	_scissor = Rect(origin.x, origin.y, w, h);

	auto before = renderer->nextCallbackCommand();
	before->init(_globalZOrder);
	before->func = [this] {
		auto r = Director::getInstance()->getRenderer();
		r->setScissorTest(true);
		Director::getInstance()->getRenderView()->setScissorInPoints(_scissor.origin.x, _scissor.origin.y, _scissor.size.width,
																	 _scissor.size.height);
	};
	renderer->addCommand(before);

	Node::visit(renderer, parentTransform, parentFlags);

	auto after = renderer->nextCallbackCommand();
	after->init(_globalZOrder);
	after->func = [] { Director::getInstance()->getRenderer()->setScissorTest(false); };
	renderer->addCommand(after);
}

// ---- SecretLayer3 --------------------------------------------------------------------------------------------------

SecretLayer3* SecretLayer3::create()
{
	auto* layer = new (std::nothrow) SecretLayer3();
	if (layer && layer->init())
	{
		layer->autorelease();
		return layer;
	}
	AX_SAFE_DELETE(layer);
	return nullptr;
}

// 0x57fa80
bool SecretLayer3::init()
{
	if (!Layer::init())
		return false;

	// GD loads the sheet as RGBA8888
	Director::getInstance()->getTextureCache()->addImage(GameToolbox::getTextureString("DungeonSheet.png"));
	SpriteFrameCache::getInstance()->addSpriteFramesWithFile(GameToolbox::getTextureString("DungeonSheet.plist"));

	GameManager::getInstance()->fadeInMusic("secretLoop02.mp3");

	_keypadEnabled = true;
	GameToolbox::onKeyDown(true, this, [this](EventKeyboard::KeyCode key, Event*) {
		if (_keypadEnabled && (key == EventKeyboard::KeyCode::KEY_ESCAPE || key == EventKeyboard::KeyCode::KEY_BACK))
			keyBackClicked();
	});

	const Size win = winSize();

	Sprite* bg = Sprite::create("GJ_gradientBG.png");
	bg->setAnchorPoint(Vec2(0.f, 0.f));
	addChild(bg, -3);
	bg->setScaleX((win.width + 10.f) / bg->getTextureRect().size.width);
	bg->setScaleY((win.height + 10.f) / bg->getTextureRect().size.height);
	bg->setPosition(Vec2(-5.f, -5.f));
	bg->setColor(Color32(0, 5, 30));

	Sprite* gate = Sprite::createWithSpriteFrameName("dungeon_gate_001.png");
	addChild(gate, 2);
	gate->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f - 5.f));

	Sprite* foreground = Sprite::createWithSpriteFrameName("dungeon_foreground_001.png");
	addChild(foreground, 3);
	foreground->setPosition(Vec2(win.width * 0.5f, 15.f));

	// the torch fire: a red flame over a yellow one twice its size
	Sprite* fire = Sprite::createWithSpriteFrameName("Fire_02_looped_001.png");
	addChild(fire, 4);
	fire->setPosition(Vec2(win.width * 0.5f - 160.f, win.height * 0.5f + 50.f));
	Sprite* fire2 = Sprite::createWithSpriteFrameName("Fire_02_looped_001.png");
	addChild(fire2, 3);
	fire2->setScale(fire->getScale() + fire->getScale());
	fire2->setPosition(fire->getPosition());
	fire->setColor(Color32(255, 0, 0));
	fire2->setColor(Color32(255, 255, 0));
	{
		Vector<SpriteFrame*> frames, frames2;
		auto cache = SpriteFrameCache::getInstance();
		for (int i = 1; i <= 9; i++)
		{
			if (auto f = cache->getSpriteFrameByName(fmt::format("Fire_02_looped_{:03d}.png", i)))
				frames.pushBack(f);
			if (auto f = cache->getSpriteFrameByName(fmt::format("Fire_02_2_looped_{:03d}.png", i)))
				frames2.pushBack(f);
		}
		fire->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.08f))));
		fire2->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames2, 0.08f))));
	}

	Sprite* shine = Sprite::createWithSpriteFrameName("dungeonShine_001.png");
	shine->setPosition(fire->getPosition() + Vec2(0.f, -10.f));
	addChild(shine, 5);
	shine->setScale(1.2f);
	shine->setBlendFunc(BlendFunc::ADDITIVE);
	shine->setColor(Color32(255, 200, 0));
	shine->setOpacity(200);
	shine->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(1.6f, 160), 1.3f),
															EaseInOut::create(FadeTo::create(1.6f, 225), 1.3f), nullptr)));
	shine->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(ScaleTo::create(1.f, 1.f), 1.5f),
															EaseInOut::create(ScaleTo::create(1.f, 1.2f), 1.5f), nullptr)));

	Sprite* torch = Sprite::createWithSpriteFrameName("dungeonTorch_001.png");
	addChild(torch, 6);
	torch->setPosition(fire->getPosition() + Vec2(-1.f, -10.f));

	Sprite* shine2 = Sprite::createWithSpriteFrameName("dungeonShine_001.png");
	shine2->setPosition(fire->getPosition() + Vec2(0.f, -14.f));
	addChild(shine2, 7);
	shine2->setScale(0.6f);
	shine2->setBlendFunc(BlendFunc::ADDITIVE);
	shine2->setColor(Color32(255, 150, 0));
	shine2->setOpacity(175);

	Sprite* barsBottom = Sprite::createWithSpriteFrameName("dungeon_bars_bottom_001.png");
	addChild(barsBottom, 12);
	barsBottom->setPosition(gate->getPosition() + Vec2(0.f, -52.f));

	_dungeonBars = DungeonBarsSprite::create();
	addChild(_dungeonBars, 9);
	_dungeonBars->setPosition(gate->getPosition() + Vec2(-2.f, 10.f));
	if (GameStatsManager::getUGV("13"))
		_dungeonBars->setVisible(false);

	_demonEyes = Sprite::createWithSpriteFrameName("secretEyes_01_001.png");
	_demonEyes->setPosition(gate->getPosition() + Vec2(13.5f, 6.f));
	addChild(_demonEyes, 10);
	// met him and not freed him yet: he blinks
	if (GameStatsManager::getUGV("12") && !GameStatsManager::getUGV("13"))
		animateEyes();
	else
		_demonEyes->setVisible(false);

	_demonBody = Sprite::createWithSpriteFrameName("secretBody_01_001.png");
	addChild(_demonBody, 9);
	_demonBody->setPosition(_demonEyes->getPosition() + Vec2(0.f, -2.f));
	_demonBody->setVisible(false);

	GDMenu* menu = GDMenu::create();
	addChild(menu, 12);

	// the three locks, around gate + (160, 20)
	const Vec2 lockCenter = menu->convertToNodeSpace(gate->getPosition() + Vec2(160.f, 20.f));
	struct LockDef { const char* ugv; const char* frame; Vec2 offset; int tag; };
	const LockDef lockDefs[3] = {
		{"14", "secretLock01_001.png", Vec2(-30.f, -25.f), 1},
		{"15", "secretLock02_001.png", Vec2(0.f, 25.f), 2},
		{"16", "secretLock03_001.png", Vec2(30.f, -25.f), 3},
	};
	for (const LockDef& def : lockDefs)
	{
		if (GameStatsManager::getUGV(def.ugv))
			continue;
		auto lock = makeItem(Sprite::createWithSpriteFrameName(def.frame), [this](Node* s) { onClick(s); });
		menu->addChild(lock);
		lock->setPosition(lockCenter + def.offset);
		lock->setTag(def.tag);
		_locks.pushBack(lock);
	}
	// before the first talk the locks are hidden
	if (!GameStatsManager::getUGV("12"))
		for (auto lock : _locks)
		{
			lock->setEnabled(false);
			lock->setVisible(false);
		}

	// special chest 0001, bottom right
	if (!GameStatsManager::isSpecialChestUnlocked("0001"))
	{
		GJRewardItem* reward = GameStatsManager::specialChestForKey("0001");
		auto chest = GJChestSprite::create(reward ? reward->_rewardType : 0);
		chest->switchToState(2, false);
		chest->setScale(0.6f);
		if (!chest->getChildren().empty())
			chest->getChildren().at(0)->setColor(Color32(200, 200, 255));
		auto item = makeItem(chest, [this](Node* s) { onChest01(s); });
		item->_selectSound = "chestClick.ogg";
		item->setContentSize(Size(60.000004f, 48.f));
		chest->setPosition(Vec2(item->getContentSize().width * 0.5f, item->getContentSize().height * 0.5f));
		menu->addChild(item);
		item->setPosition(menu->convertToNodeSpace(Vec2(win.width - 80.f, 60.f)));
	}

	// special chest 0002, in the cage: shown once he is gone
	if (!GameStatsManager::isSpecialChestUnlocked("0002"))
	{
		GDMenu* chestMenu = GDMenu::create();
		addChild(chestMenu, 10);
		GJRewardItem* reward = GameStatsManager::specialChestForKey("0002");
		auto chest = GJChestSprite::create(reward ? reward->_rewardType : 0);
		chest->switchToState(2, false);
		chest->setScale(0.6f);
		_secretChest = makeItem(chest, [this](Node* s) { onChest02(s); });
		_secretChest->_selectSound = "chestClick.ogg";
		_secretChest->setContentSize(Size(60.000004f, 48.f));
		chest->setPosition(Vec2(_secretChest->getContentSize().width * 0.5f, _secretChest->getContentSize().height * 0.5f));
		chestMenu->addChild(_secretChest);
		_secretChest->setPosition(chestMenu->convertToNodeSpace(gate->getPosition() + Vec2(0.f, -24.f)));
		_secretChest->_animationEnabled = false;
		_secretChest->_colorEnabled = true;
		if (!GameStatsManager::getUGV("13"))
		{
			_secretChest->setEnabled(false);
			_secretChest->setVisible(false);
		}
	}

	auto back = MenuItemSpriteExtra::create("GJ_arrow_03_001.png", [this](Node*) { onBack(); });
	back->useGDItemScale();
	back->setSizeMult(1.5f);
	GDMenu* backMenu = GDMenu::createWithItems({back});
	addChild(backMenu, 1);
	backMenu->setPosition(Vec2(OnlineUI::screenLeft() + 24.f, OnlineUI::screenTop() - 23.f));
	// controller back hint (GameToolbox::addBackButton) not ported
	return true;
}

// 0x581150
void SecretLayer3::onChest01(Node* sender)
{
	if (_lockInput)
		return;
	openSpecialChest(sender, "0001");
}

// 0x5812d0
void SecretLayer3::onChest02(Node* sender)
{
	if (_lockInput)
		return;
	openSpecialChest(sender, "0002");
}

void SecretLayer3::openSpecialChest(Node* sender, const char* key)
{
	auto item = static_cast<MenuItemSpriteExtra*>(sender);
	item->setEnabled(false);
	item->setVisible(false);
	GJRewardItem* reward = GameStatsManager::unlockSpecialChest(key);
	if (!reward)
		return;
	GameStatsManager::save();
	auto layer = RewardUnlockLayer::create(reward->_rewardType, nullptr);
	if (!layer)
		return;
	addChild(layer, 100);
	layer->showCollectReward(reward);
}

// 0x581450: blinks every 2-6 s
void SecretLayer3::animateEyes()
{
	_demonEyes->runAction(Sequence::create(DelayTime::create(rand01() * 4.f + 2.f), ScaleTo::create(0.03f, 1.f, 0.1f),
										   Hide::create(), DelayTime::create(0.1f), Show::create(), ScaleTo::create(0.02f, 1.f, 1.f),
										   CallFunc::create([this] { animateEyes(); }), nullptr));
}

// 0x581570
void SecretLayer3::firstInteractionStep2()
{
	Vector<DialogObject*> lines;
	lines.pushBack(line("<cr>Well,<d010> well,<d010> well.</c><d050>\nWhat do we have here?", 15));
	lines.pushBack(line("You look like someone who is interested in a <cl>deal</c><d010>.<d010>.<d010>.", 15));
	lines.pushBack(line("<cy>Help</c> me get out of here, and I will make it worth your while.", 15));
	lines.pushBack(line("See those locks over there?<d040>\n<cl>You need to unlock them.</c>", 15));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	dialog->_delegate = this;
	dialog->setTag(1);
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height - 50.f - 20.f));
	dialog->animateIn(1);
	animateEyes();
}

// 0x581a40
void SecretLayer3::firstInteractionStep4()
{
	Vector<DialogObject*> lines;
	lines.pushBack(line("<cl>RubRub</c> locked me in here, for no reason.", 15));
	lines.pushBack(line("He said there would be chicken.", 15));
	lines.pushBack(line("<cr>There was no chicken...</c>", 15));
	lines.pushBack(line("I cannot stay here any longer.<d050>\n<cr>You must find a way to release me.</c>", 15, 0.9f));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	dialog->_delegate = this;
	dialog->setTag(2);
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height - 50.f - 20.f));
	dialog->animateIn(1);
}

// 0x581ee0: tags 1-3 = the locks; a lock opens when its key item (12, tag) is unlocked, else he tells where the key is
void SecretLayer3::onClick(Node* sender)
{
	if (_lockInput)
		return;
	const int tag = sender->getTag();
	Vector<DialogObject*> lines;
	bool unlocked = false;
	Color32 color(255, 255, 255);
	switch (tag)
	{
	case 1:
		GameStatsManager::setUGV("19", true);
		if (GameStatsManager::isItemUnlocked(12, 1))
		{
			GameStatsManager::setUGV("14", true);
			unlocked = true;
		}
		else
		{
			lines.pushBack(line("The first <cl>key</c> is hidden in a <co>secret gauntlet</c>...", 15));
			lines.pushBack(line("Only a chosen <cl>few</c> can find it, but I will grant you this <cg>gift</c>...", 15));
			lines.pushBack(line("Complete the <cr>Chaos Gauntlet</c>, and the <cl>key</c> will be yours<d010>.<d010>.<d010>.", 15));
		}
		color = Color32(0, 100, 255);
		break;
	case 2:
		if (GameStatsManager::isItemUnlocked(12, 2))
		{
			GameStatsManager::setUGV("15", true);
			unlocked = true;
		}
		else
		{
			lines.pushBack(line("They tried to <cl>hide</c> it from me,\nbut I have my <cr>spies</c>.", 15));
			lines.pushBack(line("The <cg>second key</c> is locked away in a <cl>secret chest</c>.", 15));
			lines.pushBack(line("Unlock <cy>50</c> secret chests to claim the <cg>key</c>.", 15));
		}
		color = Color32(50, 255, 50);
		break;
	case 3:
		if (GameStatsManager::isItemUnlocked(12, 3))
		{
			GameStatsManager::setUGV("16", true);
			unlocked = true;
		}
		else
		{
			lines.pushBack(line("The <co>third key</c> is hidden well.\n<d030>Even I have not been able to find it.", 15, 0.9f));
			lines.pushBack(line(
				"I suspect it is guarded by <cr>The Gatekeeper</c>.\n<d030><cl>RubRub</c>'s trusted pet.<d010>.<d010>.<d010>.", 15, 0.8f));
			lines.pushBack(line("To claim the <co>key</c> you must fool him.\n<d040>I do not know how.", 15, 0.9f));
			lines.pushBack(line("<cg>You will find The Gatekeeper at the end of the world.</c>", 15));
			lines.pushBack(line("<cg>Touch the ground beneath the promise, and the door will be revealed.</c>", 15, 0.8f));
			GameStatsManager::setUGV("6", true);
		}
		color = Color32(255, 200, 0);
		break;
	default:
		// GD falls through to the dialog with no lines (unreachable: the locks are tagged 1-3)
		return;
	}

	if (!unlocked)
	{
		DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
		addChild(dialog, 100);
		const Size win = winSize();
		dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
		dialog->animateIn(1);
		return;
	}

	auto lock = static_cast<MenuItemSpriteExtra*>(sender);
	lock->setEnabled(false);
	lock->setVisible(false);
	GameToolbox::playEffect("chestClick.ogg");
	GameToolbox::playEffect("chestOpen01.ogg");
	const Vec2 pos = sender->getParent()->convertToWorldSpace(sender->getPosition());

	if (auto ps = ParticleSystemQuad::create("coinPickupEffect.plist"))
	{
		ps->setAutoRemoveOnFinish(true);
		ps->setStartColor(Color(color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f));
		addChild(ps, 1);
		ps->setPosition(pos);
	}
	// CCCircleWave::create(25, 5, 0.3, false, false) and (5, 60, 0.3, false, true) as an outline 4 wide
	if (auto wave = CircleWave::create(0.3f, Color32(color.r, color.g, color.b, 255), 25.f, 5.f, false, true, 2.f, false))
	{
		wave->setPosition(pos);
		addChild(wave, 0);
	}
	if (auto wave = CircleWave::create(0.3f, Color32(color.r, color.g, color.b, 255), 5.f, 60.f, false, false, 4.f, true))
	{
		wave->setPosition(pos);
		addChild(wave, 0);
	}

	const int keys = (int)GameStatsManager::getUGV("14") + (int)GameStatsManager::getUGV("16") + (int)GameStatsManager::getUGV("15");
	if (keys == 3)
	{
		runAction(Sequence::create(DelayTime::create(1.f), CallFunc::create([this] { revealStep1(); }), nullptr));
	}
	else
	{
		_lockInput = true;
		runAction(Sequence::create(DelayTime::create(0.5f), CallFunc::create([this] { showUnlockDialog(); }), nullptr));
	}
}

// 0x583170
void SecretLayer3::showUnlockDialog()
{
	const int keys = (int)GameStatsManager::getUGV("16") + (int)GameStatsManager::getUGV("15") + (int)GameStatsManager::getUGV("14");
	Vector<DialogObject*> lines;
	if (keys == 2)
	{
		lines.pushBack(line("You found a second <cg>key</c>, impressive<d010>.<d010>.<d010>.", 15));
		lines.pushBack(line("Only <cy>one</c> lock left.", 15));
	}
	else
	{
		lines.pushBack(line("The <cg>key</c>, you found it?", 15));
		lines.pushBack(line("Excellent, only <cl>two</c> locks left.", 15));
	}
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	dialog->setTag(6);
	dialog->_delegate = this;
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateInRandomSide();
}

// 0x583680: the bars rattle, then drop
void SecretLayer3::revealStep1()
{
	_lockInput = true;
	_dungeonBars->_barsSprite->runAction(Sequence::create(
		MoveBy::create(0.08f, Vec2(-1.5f, 0.f)), MoveBy::create(0.08f, Vec2(1.5f, 0.f)), MoveBy::create(0.08f, Vec2(-1.5f, 0.f)),
		MoveBy::create(0.08f, Vec2(1.5f, 0.f)), MoveBy::create(0.08f, Vec2(-1.5f, 0.f)), MoveBy::create(0.08f, Vec2(1.5f, 0.f)),
		EaseElasticIn::create(MoveBy::create(2.5f, Vec2(0.f, -130.f)), 1.6f), nullptr));
	runAction(Sequence::create(DelayTime::create(4.f), CallFunc::create([this] { revealStep2(); }), nullptr));
}

// 0x583870
void SecretLayer3::revealStep2()
{
	Vector<DialogObject*> lines;
	lines.pushBack(line("I<d030>.<d030>.<d050>.<d030> I am <cg>free</c>...<d02>?", 15));
	lines.pushBack(line("So many years lost.<d050> <cl>Locked</c> away in that filthy cage...", 15));
	lines.pushBack(line("Now that I have my <cg>freedom</c>,<d020>\nI must continue where I left off.", 15));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	dialog->_delegate = this;
	dialog->setTag(3);
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height - 50.f - 20.f));
	dialog->animateIn(1);
}

// 0x583c40
void SecretLayer3::revealStep4()
{
	// GameManager m_playerName (+0x290); GD starts it as "Player", OpenDash leaves the key unset
	std::string playerName = GameManager::getInstance()->get<std::string>("playerName");
	if (playerName.empty())
		playerName = "Player";

	Vector<DialogObject*> lines;
	lines.pushBack(line("<cy>RubRub</c> told me he was cooking some chicken.<d080> Then he locked me in.", 16, 0.8f));
	lines.pushBack(line("Now that you have freed me, I can continue my master plan.", 16));
	lines.pushBack(line(fmt::format("<cr>DESTROY</c> the world of <cg>Geometry Dash</c>!<d060> And I couldn't have done it "
									"without you <cl>{}</c>.",
									playerName),
						16, 0.8f));
	lines.pushBack(line("But I almost forgot, I left you a small <cg>gift</c>. <d050>As a token of my appreciation.", 16, 0.8f));
	lines.pushBack(line("You should <cy>prepare</c> yourself for when I return.", 16));
	lines.pushBack(line("<cr>You will need it</c><d030>.<d035>.<d040>.", 16));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 4);
	addChild(dialog, 100);
	dialog->_delegate = this;
	dialog->setTag(4);
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height - 50.f - 20.f));
	dialog->animateIn(1);
}

// 0x5843e0
void SecretLayer3::revealStep5()
{
	Vector<DialogObject*> lines;
	lines.pushBack(keymasterLine("Hey I heard some noi...", 2));
	lines.pushBack(keymasterLine("Wait.<d010>.<d010>.<d020> Is the gate<d010>.<d010>.<d010>.", 4));
	lines.pushBack(keymasterLine("<d010>.<d010>.<d010>. You opened the gate<d010>.<d010>.<d010>.", 17));
	lines.pushBack(keymasterLine("YOU OPENED THE GATE!\n<d030>GAH THIS IS BAD.", 18));
	lines.pushBack(keymasterLine("<cr>BAD BAD BAD BAD BAD BAD BAD BAD BAD BAD BAD BAD</c><d010>.<d010>.<d010>.", 18));
	DialogLayer* dialog = DialogLayer::createDialogLayer(nullptr, lines, 2);
	addChild(dialog, 100);
	dialog->_delegate = this;
	dialog->setTag(5);
	const Size win = winSize();
	dialog->getMainLayer()->setPosition(Vec2(win.width * 0.5f, win.height * 0.5f));
	dialog->animateIn(2);
}

// 0x5849a0: the dialog's tag says which step ended
void SecretLayer3::dialogClosed(DialogLayer* dialog)
{
	const int tag = dialog->getTag();
	if (tag == 4)
	{
		// he leaves in a flash: two additive white layers (alpha 255, then 80) fade out over 2 s
		for (int i = 0; i < 2; i++)
		{
			auto flash = LayerColor::create(Color32(255, 255, 255, i == 0 ? 255 : 80));
			addChild(flash, 100);
			flash->setBlendFunc(BlendFunc::ADDITIVE);
			flash->runAction(Sequence::create(FadeTo::create(2.f, 0), CallFunc::create([flash] { flash->removeFromParent(); }), nullptr));
		}
		_demonEyes->stopAllActions();
		_demonEyes->setVisible(false);
		_demonBody->setVisible(false);
		if (_secretChest)
		{
			_secretChest->setVisible(true);
			_secretChest->setEnabled(true);
		}
		runAction(Sequence::create(DelayTime::create(3.f), CallFunc::create([this] { revealStep5(); }), nullptr));
		return;
	}
	if (tag == 5)
	{
		GameStatsManager::setUGV("13", true);
	}
	else if (tag == 3)
	{
		// his body fades in
		_demonBody->setOpacity(0);
		_demonBody->setVisible(true);
		_demonBody->runAction(EaseInOut::create(FadeIn::create(3.f), 1.5f));
		runAction(Sequence::create(DelayTime::create(4.f), CallFunc::create([this] { revealStep4(); }), nullptr));
		return;
	}
	else if (tag == 1)
	{
		// the locks drop in one by one
		for (ssize_t i = 0; i < _locks.size(); i++)
		{
			MenuItemSpriteExtra* lock = _locks.at(i);
			lock->setEnabled(true);
			lock->setVisible(true);
			Node* sprite = lock->getNormalImage();
			auto delay = DelayTime::create((float)(int)(i + 1) * 0.1f);
			auto spawn = Spawn::createWithTwoActions(EaseBounceOut::create(ScaleTo::create(0.5f, 1.f)), FadeIn::create(0.15f));
			sprite->setScale(2.f);
			sprite->setOpacity(0);
			sprite->runAction(Sequence::create(delay, spawn, nullptr));
		}
		runAction(Sequence::create(DelayTime::create(2.f), CallFunc::create([this] { firstInteractionStep4(); }), nullptr));
		return;
	}
	else if (tag == 2)
	{
		GameStatsManager::setUGV("12", true);
	}
	else if (tag != 6)
	{
		return;
	}
	_lockInput = false;
}

// 0x584e50: the first time he speaks instead
void SecretLayer3::onBack()
{
	if (_lockInput)
		return;
	if (GameStatsManager::getUGV("12"))
	{
		_keypadEnabled = false;
		Director::getInstance()->replaceScene(TransitionFade::create(0.5f, SecretLayer2::scene()));
		return;
	}
	_lockInput = true;
	_demonEyes->stopAllActions();
	_demonEyes->setScale(1.f);
	_demonEyes->setOpacity(0);
	_demonEyes->setVisible(true);
	_demonEyes->runAction(FadeIn::create(1.f));
	runAction(Sequence::create(DelayTime::create(2.f), CallFunc::create([this] { firstInteractionStep2(); }), nullptr));
}

// 0x584fc0
void SecretLayer3::keyBackClicked()
{
	onBack();
}

// 0x584fd0
void SecretLayer3::onExit()
{
	Layer::onExit();
	SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(GameToolbox::getTextureString("DungeonSheet.plist"));
	Director::getInstance()->getTextureCache()->removeTextureForKey(GameToolbox::getTextureString("DungeonSheet.png"));
}
