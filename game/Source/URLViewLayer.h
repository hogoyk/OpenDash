#pragma once
#include <string>
#include <vector>

#include "DropDownLayer.h"
#include "axmol/ui/ListView.h"

namespace ax
{
	class Layer;
	class LayerColor;
}

// GD CCURLObject (0x2760e0)
struct CCURLObject
{
	std::string name;   // m_name
	std::string url;    // m_url
};

// GD URLCell: list type 32, 356 x 24
class URLCell : public ax::ui::Widget
{
public:
	static URLCell* create(const CCURLObject& object);
	// CustomListView::loadCell (0x145a40) case 32
	void updateBGColor(int index);

private:
	bool init(const CCURLObject& object);
	void loadFromObject(const CCURLObject& object);   // 0x15fab0
	void onURL();                                     // 0x15fcf0

	ax::LayerColor* _bgColor = nullptr;   // TableViewCell m_backgroundLayer
	ax::Layer* _layer = nullptr;          // TableViewCell m_mainLayer
	std::string _url;                     // m_urlObject->m_url
};

// GD URLViewLayer (0x3aaa10)
class URLViewLayer : public DropDownLayer
{
public:
	static URLViewLayer* create(const std::string& title, const std::vector<CCURLObject>& objects);
	void customSetup() override;

private:
	ax::ui::ListView* _listView = ax::ui::ListView::create();
	std::vector<CCURLObject> _objects;
};
