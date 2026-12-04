#pragma once

// jukebox/ui/index_choose_popup.hpp/.cpp: pick the index to publish a song to (Popup 280 x 80, arrows + name, OK).

#include <functional>
#include <string>
#include <vector>

#include "widgets/Widgets.h"

namespace jukebox
{

class IndexChoosePopup : public widgets::Popup
{
public:
	static IndexChoosePopup* create(std::vector<std::string> indexIDs, std::function<void(const std::string&)> chooseIndex);

protected:
	bool init(std::vector<std::string> indexIDs, std::function<void(const std::string&)> chooseIndex);
	void updateLabel();
	void onRight();
	void onLeft();
	void onOK();

	std::vector<std::string> m_indexIDs;
	std::function<void(const std::string&)> m_chooseIndex;
	widgets::GLabel* m_label = nullptr;
	int m_currentIndex = 0;
};

}  // namespace jukebox
