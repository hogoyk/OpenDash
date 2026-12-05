#include "URLViewLayer.h"

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "MenuItemSpriteExtra.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/platform/Application.h"

USING_NS_AX;

// 0x3aaa10
URLViewLayer* URLViewLayer::create(const std::string& title, const std::vector<CCURLObject>& objects)
{
	auto* layer = new (std::nothrow) URLViewLayer();
	if (!layer) return nullptr;
	layer->_objects = objects;
	if (layer->init(layer->_listView, title.c_str(), 220.f))
	{
		layer->autorelease();
		return layer;
	}
	delete layer;
	return nullptr;
}

void URLViewLayer::customSetup()
{
	_listView->setAnchorPoint(Vec2(0.5f, 0.5f));
	_listView->setBounceEnabled(true);
	_listView->setScrollBarEnabled(false);
	_listView->setTag(9);
	for (size_t i = 0; i < _objects.size(); i++)
	{
		URLCell* cell = URLCell::create(_objects[i]);
		cell->updateBGColor((int)i);
		_listView->pushBackCustomItem(cell);
	}
}

URLCell* URLCell::create(const CCURLObject& object)
{
	auto* cell = new (std::nothrow) URLCell();
	if (cell && cell->init(object))
	{
		cell->autorelease();
		return cell;
	}
	AX_SAFE_DELETE(cell);
	return nullptr;
}

// TableViewCell (0x89ab0)
bool URLCell::init(const CCURLObject& object)
{
	if (!Widget::init()) return false;
	setContentSize(Size(356.f, 24.f));
	_bgColor = LayerColor::create(Color32(0, 0, 0, 0), getContentSize().width, getContentSize().height);
	addChild(_bgColor, -1);
	_layer = Layer::create();
	addChild(_layer);
	loadFromObject(object);
	return true;
}

void URLCell::updateBGColor(int index)
{
	_bgColor->setColor((index & 1) ? Color32(194, 114, 62, 255) : Color32(161, 88, 44, 255));
	_bgColor->setOpacity(255);
}

// 0x15fab0
void URLCell::loadFromObject(const CCURLObject& object)
{
	_layer->removeAllChildrenWithCleanup(true);
	_url = object.url;
	const float width = getContentSize().width;
	const float height = getContentSize().height;

	Label* name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), object.name);
	GameToolbox::limitLabelWidth(name, 250.f, 0.5f, 0.f);
	_layer->addChild(name);
	name->setAnchorPoint(Vec2(0.f, 0.5f));
	name->setPosition(Vec2(15.f, height * 0.5f));

	GDMenu* menu = GDMenu::create();
	_layer->addChild(menu, 3);
	ButtonSprite* open = ButtonSprite::create("Open", 100, 0, 0.7f, false, GameToolbox::getTextureString("bigFont.fnt"),
											  GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
	open->setScale(0.6f);
	MenuItemSpriteExtra* item = MenuItemSpriteExtra::create(open, [this](Node*) { onURL(); });
	item->setSizeMult(1.2f);
	menu->addChild(item);
	item->setPosition(menu->convertToNodeSpace(Vec2(width - 30.f, height * 0.5f)));
}

// 0x15fcf0
void URLCell::onURL()
{
	Application::getInstance()->openURL(_url);
}
