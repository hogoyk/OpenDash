#pragma once
#include "PopupLayer.h"

class MenuItemSpriteExtra;

// GD FLAlertLayer (init gd-ida-decomp.cpp:41500): a square01_001 panel whose height follows the chatFont TextArea (min
// 140; 280 scrolling), goldFont title, one or two GJ_button_01 buttons 30 above the bottom; Escape presses button 1.
class AlertLayer : public PopupLayer {
public:
	bool init(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, float width,
			  std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback, bool scroll, float height);

private:
	static AlertLayer* build(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, float width,
							 std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback, bool scroll, float height);
	MenuItemSpriteExtra* _btn1 = nullptr;
	MenuItemSpriteExtra* _btn2 = nullptr;

public:
	MenuItemSpriteExtra* button1() const { return _btn1; }   // (FLAlertLayer m_button1's item)
	MenuItemSpriteExtra* button2() const { return _btn2; }   // (FLAlertLayer m_button2)
	static AlertLayer* create(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, float width, std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback);
	static AlertLayer* create(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2, std::function<void(Node*)> btn1Callback, std::function<void(Node*)> btn2Callback);
	static AlertLayer* create(std::string_view title, std::string_view desc, std::string_view btn1, float width, std::function<void(Node*)> btn1Callback);
	static AlertLayer* create(std::string_view title, std::string_view desc, std::string_view btn1, std::function<void(Node*)> btn1Callback);
	static AlertLayer* create(std::string_view title, std::string_view desc, float width);
	static AlertLayer* create(std::string_view title, std::string_view desc);
	// the scrolling variant (FLAlertLayer::create(..., scroll = true, height)): a 370 x 180 drag view
	static AlertLayer* createScrolling(std::string_view title, std::string_view desc, std::string_view btn1, std::string_view btn2,
									   float width, float height, std::function<void(Node*)> btn1Callback,
									   std::function<void(Node*)> btn2Callback);

	// FLAlertLayer::keyBackClicked (:40970): onBtn1 (onBtn2 only with m_reverseKeyBack, not ported)
	void onKeyBack() override;
	void setBtn1Callback(std::function<void(Node*)> btn1Callback);
	void setBtn2Callback(std::function<void(Node*)> btn2Callback);

};
