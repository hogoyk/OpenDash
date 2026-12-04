#pragma once

#include <functional>
#include <string>

#include "PopupLayer.h"

class GDTextInput;

// GD ThreadSearchPopup (2.209 RVA 0xf9f00): `onSearch` receives the term (the search itself, FUN_1400faea0, belongs to
// the thread manager). The Year / Month / Day row (FUN_1400fb4f0) is not ported yet (TODO(decomp)).
class ThreadSearchPopup : public PopupLayer
{
public:
	static ThreadSearchPopup* create(std::function<void(ThreadSearchPopup*, const std::string&)> onSearch);
	void close() override;

private:
	bool initLayer();
	void search();

	GDTextInput* _input = nullptr;
	std::function<void(ThreadSearchPopup*, const std::string&)> _onSearch;
	bool _closed = false;
};
