// GD 2.2091's SetupTriggerPopup (init 0x60ae90): the base of the editor's popups, with the value-control framework and
// pages. The trigger half (m_gameObject / m_gameObjects, easing controls, multi-trigger) comes with the object editors.
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "PopupLayer.h"

class GDTextInput;
class GDMenu;
class MenuItemToggler;
class MenuItemSpriteExtra;
class Slider;
namespace ax { class Label; }

struct EditorObjectEntry;

class EasingSelectPopup;

class SetupTriggerPopup : public PopupLayer
{
	friend class EasingSelectPopup;
public:
	// the argument struct of createValueControlAdvanced; the defaults are its constructor 0x9be60
	struct ValueControl
	{
		int tag = 0;                       // [0x00]
		std::string label;                 // [0x02]
		ax::Vec2 position{0.f, 0.f};       // [0x0a]
		float scale = 1.f;                 // [0x0c]
		bool noSlider = false;             // [0x0d]
		int type = 2;                      // [0x0e]: 1 float, 2 signed, 3 unsigned, 4 text
		int maxChars = 6;                  // [0x0f]
		bool arrows = true;                // [0x10]
		float minValue = 0.f;              // [0x11]
		float maxValue = 0.f;              // [0x12]
		int page = 0;                      // [0x13]
		int group = 0;                     // [0x14]
		int mode = 0;                      // [0x15]: 1 = the wide row (chatFont label, slider beside it)
		int decimals = 2;                  // [0x16]
		bool reset = false;                // [0x17]
		bool labelAbove = false;           // +0x5d
		float width = 70.f;                // [0x18]
		std::string font = "goldFont.fnt"; // [0x1a]
		float labelScale = 0.f;            // [0x22]: 0 = scale
		std::string placeholder = "Num";   // [0x24]
	};

	// the value of `tag` (vtable +0x490); the base keeps negative tags in m_triggerValues
	virtual float getValue(int tag);
	// after a value changed (vtable +0x488)
	virtual void onValueChanged(int tag, float value) {}
	virtual void onPlusButton(int tag) {}             // the plus buttons (vtable +0x4a8)
	virtual void onCustomButton(int tag) {}           // the buttons of createCustomButton (vtable +0x468)
	virtual void onPageChanged() {}                   // vtable +0x438
	virtual void onCustomToggleTriggerValue(int tag) {}   // the togglers of createCustomToggleValueControl
	// the popups that override textChanged (TextInputDelegate +0): true = handled, the value table is not touched
	virtual bool onOwnText(int tag, GDTextInput* input) { return false; }
	// what the inputs and sliders show against what the object holds (vtable +0x458, +0x478, +0x498, +0x4a0)
	virtual float inputToValue(int tag, float value) { return value; }     // updateInputValue
	virtual float valueToInput(int tag, float value) { return value; }     // updateInputNode
	virtual float sliderToValue(int tag, float value);                     // triggerValueFromSliderValue 0x613a00
	virtual float valueToSlider(int tag, float value);                     // triggerSliderValueFromValue 0x613a90
	// onClose (vtable +0x450)
	virtual void onClose();
	void onKeyBack() override { onClose(); }

protected:
	// init 0x60ae90 with the object(s): m_gameObject (+0x2a8), else m_gameObjects (+0x2b0)
	bool initTrigger(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, float width, float height, int background = 1, float yOffset = 0.f);
	std::vector<EditorObjectEntry*> targets() const;   // the two lists GD walks: the one object, else the array
	void determineStartValues();                       // 0x60c860 (vtable)
	void updateEditorLabel();                          // 0x60c960
	void addCloseButton(const std::string& text);      // 0x60bd40
	// IDNameInput (create 0x3c78c0, init 0x3c7ab0): the ID field of nearly every trigger. type: 1 group, 2 colour?, ... (the
	// rules of the next-free button below); 0 = no next / search buttons. numberChars = the input's +0x2b0.
	GDTextInput* createIDNameInput(int type, int tag, const std::string& label, ax::Vec2 pos, float scale, int numberChars, int group = 0, int page = 0, bool wide = false);
	int nextFreeID(int type) const;                    // onNext 0x3c8dd0 -> the level's getNextFree* for the type
	void setIDInputType(int tag, int type);             // IDNameInput::setType 0x3c8900
	// IDNameInput +0x1a8 / +0x1b0: the arrows
	void nudgeIDArrows(int tag, float dx);
	void nudgeIDTitle(int tag, ax::Vec2 by);           // IDNameInput +0x1f0
	void addHelpButton(const std::string& title, const std::string& text, float textScale = 1.f);   // 0x60be50
	ax::Label* addInfoLabel(const std::string& text, float scale, ax::Vec2 pos, int group = 0);   // 0x60ea40
	MenuItemSpriteExtra* createPlusButton(int tag, ax::Vec2 pos, float scale, std::string frame, int page, int group);   // 0x60eb30
	// 0x60ec90: always page 0, no group (the page / group arguments are unused)
	MenuItemSpriteExtra* createCustomButton(int tag, const std::string& text, std::string frame, ax::Vec2 pos, float buttonScale, float labelScale);
	void createPageButtons(float offset);              // 0x60b3b0
	void goToPage(int page, bool hideAll);             // 0x60b770
	std::vector<ax::Node*>& groupItems(int group);     // getGroupContainer 0x60b970
	void toggleGroup(int group, bool visible);         // 0x60b9f0
	void toggleDisableButtons(bool visible);           // 0x60e340
	void createMultiTriggerItems(ax::Vec2 touch, ax::Vec2 spawn, ax::Vec2 multi);   // 0x60c530
	void createMultiTriggerItemsDefault();             // 0x60c110
	void createMultiTriggerItemsCorner();              // 0x60c220
	void createMultiTriggerItemsDefaultVertical();     // 0x60c320
	void createMultiTriggerItemsDefaultHorizontal();   // 0x60c420
	void onTouchTriggered();                           // 0x60c9e0
	void onSpawnedByTrigger();                         // 0x60cad0
	void onMultiTrigger();                             // 0x60cc50
	void updateTouchTriggered();                       // 0x60ca30
	void updateSpawnedByTrigger();                     // 0x60cb20
	void updateMultiTriggerBtn();                      // 0x60cbc0
	void createEasingControls(ax::Vec2 pos, float scale, int page, int group, bool optionsButton = true);   // 0x613b40
	void updateEaseLabel();                            // 0x6143c0
	void updateEaseRateLabel();                        // 0x6145a0
	void toggleEaseRateVisibility();                   // 0x6147a0
	void onEase(int delta);                            // 0x6148b0
	void onEaseRate();                                 // 0x614920
	void valuePopupClosed(int tag, float value);       // 0x614d30
	// the second easing a few popups have (0x614df0): its values live in tags instead of +0x330 / +0x334
	void createCustomEasingControls(const std::string& text, ax::Vec2 pos, float scale, int typeTag, int rateTag, int page, int group);
	void updateCustomEaseLabel(int typeTag, int easing);               // 0x615780
	void updateCustomEaseRateLabel(int rateTag, float rate);           // 0x615980
	void toggleCustomEaseRateVisibility(int typeTag, int rateTag);     // 0x615aa0
	void onCustomEaseArrow(int typeTag, bool up);                      // 0x6156e0
	void addEaseOptionsButton(ax::Label* title, float scale, int typeTag, int rateTag, int page, int group);   // FUN_140614a00
	std::map<int, int> _customEaseTags;               // +0x310-ish: rate <-> type
	std::map<int, float> _customEaseScales;
	std::map<int, ax::Label*> _customEaseLabels;
	std::map<int, MenuItemSpriteExtra*> _customEaseButtons;
	EditorObjectEntry* _gameObject = nullptr;          // +0x2a8
	std::vector<EditorObjectEntry*> _gameObjects;      // +0x2b0
	bool _touchTriggered = false;                      // +0x2b8
	bool _spawnTriggered = false;                      // +0x2b9
	MenuItemToggler* _touchToggle = nullptr;           // +0x2c0
	MenuItemToggler* _spawnToggle = nullptr;           // +0x2c8
	std::vector<ax::Node*> _multiItems;                // +0x2d0
	bool _multiTrigger = false;                        // +0x2d8
	bool _allTriggers = false;                         // +0x379
	ax::Label* _easeLabel = nullptr;                   // +0x318
	ax::Label* _easeRateLabel = nullptr;               // +0x320
	MenuItemSpriteExtra* _easeRateBtn = nullptr;       // +0x328
	void onEaseSelect(int easeTag, int rateTag);       // FUN_140614ba0: the easing grid
	int _durationTag = 10;                             // +0x3e0
	int _easing = -99999;                              // +0x330
	float _easingRate = -99999.f;                      // +0x334
	float _easeScale = 1.f;                            // +0x38c
	MenuItemSpriteExtra* _pageLeft = nullptr;          // +0x3c0
	MenuItemSpriteExtra* _pageRight = nullptr;         // +0x3c8
	bool initPopup(float width, float height, int background, float yOffset = 0.f);   // init 0x60ae90
	ax::Label* addTitle(const std::string& title);                                         // 0x60bc30
	std::vector<ax::Node*> createValueControl(ValueControl c);                        // 0x60d7d0
	void createToggleValueControl(int tag, const std::string& label, ax::Vec2 pos, bool vertical, int page = 0, int group = 0,
								  float scale = 1.f);                                 // 0x60e420
	// 0x60e7e0: a toggler the callback decides (+0x189 set: a press does not flip it), kept by tag in m_customValueToggles (+0x308)
	std::vector<ax::Node*> createCustomToggleValueControl(int tag, bool toggled, bool, const std::string& label, ax::Vec2 pos, bool vertical, int page = 0, int group = 0);
	MenuItemToggler* customToggle(int tag) const { auto it = _customToggles.find(tag); return it == _customToggles.end() ? nullptr : it->second; }
	void updateDefaultTriggerValues();                                                // 0x60eef0
	void updateValue(int tag, float value);                                           // 0x6138f0
	void updateValueControls(int tag, float value);                                   // 0x60f340
	virtual void updateToggleItem(int tag, bool on);                                  // 0x60f7f0 (vtable +0x480)
	void clearValue(int tag) { if (_toggles.count(tag)) updateToggleItem(tag, false); else updateValueControls(tag, 0.f); valueChanged(tag, 0.f); }   // the pair several popups repeat
	void valueChanged(int tag, float value);                                          // 0x60f990, no trigger fields
	float storedValue(int tag) const;
	void keepInput(int tag, GDTextInput* input) { _inputs[tag] = input; }   // an input a popup built by hand (let go in onClose)
	GDTextInput* inputNode(int tag) const { auto it = _inputs.find(tag); return it == _inputs.end() ? nullptr : it->second; }
	std::vector<int> inputTags() const { std::vector<int> r; for (auto& [t, i] : _inputs) r.push_back(t); return r; }   // CCDictionary::allKeys(m_inputNodes)
	bool hasStoredValue(int tag) const { return _values.count(tag) != 0; }   // objectForKey(m_triggerValues)
	bool hasToggle(int tag) const { return _toggles.count(tag) != 0; }
	ax::Label* valueLabel(int tag) const { auto it = _valueLabels.find(tag); return it == _valueLabels.end() ? nullptr : it->second; }
	// the idiom: a toggler goes through updateToggleItem, anything else through updateValueControls, then valueChanged
	void forceValue(int tag, float value) { if (_toggles.count(tag)) updateToggleItem(tag, value != 0.f); else updateValueControls(tag, value); valueChanged(tag, value); }
	ax::Vec2 inputPosition(int tag) const;
	void setValueSnap(int tag, float step);           // the slider thumb's +0x1a0
	void setStoredValue(int tag, float value) { _values[tag] = value; }
	void setValueLimits(int tag, float mn, float mx) { _minValues[tag] = mn; _maxValues[tag] = mx; }   // m_minSliderValues / m_maxSliderValues
	std::vector<ax::Node*>& pageItems(int page);                                      // getPageContainer 0x60b6f0
	void showPage(int page);                                                          // goToPage 0x60b770

	float _width = 0.f, _height = 0.f, _yOffset = 0.f;   // +0x2dc, +0x2e0, +0x2e4
	bool _disableTextDelegate = false;                   // +0x2f0
	std::map<int, bool> _limitAlways;                    // m_disableSliderDelegate: arrows honour the limits
	std::map<int, bool> _limitValues;                    // m_shouldLimitValues

private:
	void stepValue(int tag, int delta);       // 0x60d490
	void onSlider(int tag);                   // triggerSliderChanged 0x60d340
	void onText(int tag);                     // textChanged 0x60cce0
	void writeInput(int tag, float value);    // updateInputNode 0x60f3f0
	float truncated(int tag, float value) const;   // getTruncatedValue 0x60f2d0
	std::map<int, GDTextInput*> _inputs;
	std::map<int, ax::Label*> _valueLabels;              // +0x338
	std::map<int, int> _idTypes;                         // each IDNameInput's type
	std::map<int, std::pair<MenuItemSpriteExtra*, MenuItemSpriteExtra*>> _idButtons;   // its next + search buttons
	std::map<int, std::pair<MenuItemSpriteExtra*, MenuItemSpriteExtra*>> _idArrows;
	std::map<int, ax::Label*> _idTitles;
	std::map<int, MenuItemSpriteExtra*> _disableButtons;   // m_disableButtons: ValueControl::reset
	std::map<int, Slider*> _sliders;
	std::map<int, MenuItemToggler*> _toggles;
	std::map<int, MenuItemToggler*> _customToggles;      // +0x308
	std::map<int, float> _values, _minValues, _maxValues;
	std::map<int, int> _decimals;
	std::vector<std::vector<ax::Node*>> _pages;
	std::vector<std::vector<ax::Node*>> _groups;
	std::vector<char> _groupOff;      // the group array's tag (+0x390)
	std::set<ax::Node*> _keepHidden;  // +0x3b8
	bool _hideAll = false;            // +0x3d0
	int _page = 0;
};
