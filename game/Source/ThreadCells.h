#pragma once
#include <functional>
#include <string>

#include "GJMessageThread.h"
#include "axmol/ui/Widget.h"

class CCMenuItemTogglerShim;
class MenuItemToggler;

// GD GJThreadCell: one row of the MessageThreadsPage list (CustomListView type 36 = 40 px rows, 340 wide).
// Layout = CustomListView::loadCell case 0x24 -> FUN_1401582a0 (2.209); each node's values are in the .cpp.
class GJThreadCell : public ax::ui::Widget
{
public:
	GJMessageThread thread;
	std::function<void(const GJMessageThread&)> onOpen;      // tap on the row (ThreadViewPopup)
	std::function<void(const GJMessageThread&)> onOptions;   // "..." (ThreadOptionsPopup)
	std::function<void(const GJMessageThread&)> onMembers;   // "%i members" (MemberListPopup)
	std::function<void(const GJMessageThread&, bool)> onSelect;   // selection checkbox

	static GJThreadCell* create(const GJMessageThread& t, float width = 340.f, float height = 40.f, int row = 0);
	bool init(const GJMessageThread& t, float width, float height, int row);
	void setSelected(bool on);

private:
	MenuItemToggler* _toggler = nullptr;
};
