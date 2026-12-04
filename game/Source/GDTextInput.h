#pragma once

#include <string>
#include <string_view>

#include "axmol/scene/Node.h"
#include "axmol/base/Types.h"
#include "axmol/base/InputDelegate.h"
#include <functional>
#include <vector>

namespace ax
{
	class Label;
	class DrawNode;
	class EventListener;
	class PointerEvent;
	class Event;
}
class EmoteText;

// GD's CCTextInputNode (gd-ida-decomp.cpp :57536) with a BMFont: a node centred on a w x h touch box, holding a
// label (placeholder while empty, scale min(maxLabelScale, maxLabelWidth / width)) and a "|" cursor while attached.
class GDTextInput : public ax::Node, public ax::InputDelegate
{
public:
	static GDTextInput* create(float width, float height, std::string_view placeholder, std::string_view font);

	void setString(std::string_view str);
	// CCTextInputNode::updateLabel(text) (the label alone, the string stays)
	void setDisplayText(std::string_view text);
	void appendText(std::string_view text);   // FUN_140054f60: filtered insert, attached or not
	const std::string& getString() const { return _string; }
	void setAllowedChars(std::string_view chars) { _allowedChars = chars; }
	void setTouchEnabled(bool on) { if (_touchListener) _touchListener->setEnabled(on); }   // CCLayer vtable +0x398
	void setCharLimit(int limit) { _charLimit = limit; }
	void setClearZeroOnFocus(bool on) { _clearZeroOnFocus = on; }
	void setMaxLabelScale(float s) { _maxLabelScale = s; refreshLabel(); }
	void setMaxLabelWidth(float w) { _maxLabelWidth = w; refreshLabel(); }
	void setLabelPlaceholderScale(float s) { _placeholderScale = s; refreshLabel(); }
	void setLabelPlaceholderColor(ax::Color32 c) { _placeholderColor = c; refreshLabel(); }
	void setLabelNormalColor(ax::Color32 c) { _normalColor = c; refreshLabel(); }
	bool isAttached() const { return _attached; }
	// CCTextInputNode::getTextLabel (m_textLabel +392): the label showing the text / placeholder
	ax::Label* getTextLabel() const { return _label; }
	float getInputWidth() const { return _width; }
	float getInputHeight() const { return _height; }
	// CCTextInputNode +397: the label shows "*" per character
	void setPasswordMode(bool on) { _password = on; updateLabel(); }
	std::string passwordMask() const;
	// CCTextInputNode::addTextArea (2.2091 0x54770): the text shows in a TextArea child at (0, 0) (EditLevelLayer's
	// description field has no label), its width (+0x2a0) kept and emote limit (+0x208) set from the field's
	void addTextArea(EmoteText* area);
	EmoteText* getTextArea() const { return _textArea; }
	// +0x29c: > 0 = updateLabel fits the text area to this height (TextArea 0x8a4f0, min scale 0.5)
	void setTextAreaMaxHeight(float h) { _textAreaMaxHeight = h; updateLabel(); }
	// +0x281: the filter is FUN_140053e20's code point mode (any printable code point the chat font has) instead of
	// the allowed-character list; +0x280: a newline passes it
	void setUnicodeFilter(bool on) { _unicodeFilter = on; }
	// FUN_1400553e0 (+0x208, also the text area's +0x25c): the most ":name:" emotes shown
	void setEmoteLimit(int limit);

	// LevelSearchLayer::init anchors the label at (0, 0.5): the text starts at the node, the touch box spans [0, w].
	void setLabelAnchor(ax::Vec2 anchor);
	void attach();
	void detach();
	// the w x h touch box contains this world point (also the web build's text-cursor hover test)
	bool hitTest(const ax::Vec2& world) const;
	// Web build only: hover + clicks use this rect (node space) instead of GD's w x h box - e.g. the drawn bar
	void setWebHitRect(const ax::Rect& r) { _webHitRect = r; _hasWebHitRect = true; }
	// CCTextInputNode delegate hooks (TextInputDelegate::textChanged / textInputClosed)
	std::function<void(GDTextInput*)> onTextChanged;
	std::function<void(GDTextInput*)> onClosed;
	std::function<void(GDTextInput*)> onOpened;   // (TextInputDelegate::textInputOpened)


	// CCTextInputNode::updateLabel / refreshLabel
	void updateLabel();
	void refreshLabel();

	// ax::InputDelegate (typed characters come from the platform char callback / soft keyboard)
	bool canAttachWithIME() const override { return true; }
	bool canDetachWithIME() const override { return true; }
	void didDetachWithIME() override;
	void insertText(std::string_view text) override;
	void deleteBackward(unsigned int numChars) override;

	// Web build only (not GD): a hidden HTML <input> owns the text + selection (caret, Ctrl+A/C/X/V, undo, phone
	// keyboard); the field draws the caret / selection from it. Called from the page's JS.
	void webInput(const std::string& raw, int selStart, int selEnd);
	void webKey(int key);   // 1 Enter, 2 Escape

private:
	void onExit() override;
	bool init(float width, float height, std::string_view placeholder, std::string_view font);
	bool touchDown(ax::PointerEvent* e);
	void touchMove(ax::PointerEvent* e);
	void touchUp();
	void updateCursor();
	void insertChar(char c);
	bool insertUnicode(std::string_view text);   // FUN_140054f50 with +0x281 set: filtered, limited in code points
	void fitTextArea(const std::string& text);   // TextArea 0x8a4f0
	std::vector<float> glyphEdges();   // x of each character boundary, label space (unscaled), size = chars + 1
	float xAtIndex(int index);         // node space
	int indexAtX(float x);             // node space x -> nearest boundary
	void updateSelectionDraw();
	void webSetSelection(int a, int b);

	ax::EventListener* _touchListener = nullptr;
	ax::Label* _label = nullptr;    // +392
	ax::Label* _cursor = nullptr;   // +376
	std::string _placeholder;       // +328
	std::string _string;
	std::string _allowedChars = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";   // init default
	float _width = 0.f, _height = 0.f;
	float _boxAnchorX = 0.5f;
	float _maxLabelWidth = 0.f;     // +356 (init: the width)
	float _maxLabelScale = 1.f;     // +360
	float _placeholderScale = 0.f;  // +364
	ax::Color32 _placeholderColor{255, 255, 255, 255};   // +368
	ax::Color32 _normalColor{255, 255, 255, 255};        // +371
	int _charLimit = 0;             // +388 (0 = none)
	bool _attached = false;
	bool _clearZeroOnFocus = false;   // +0x1a8: IDNameInput sets it: a value of 0 empties on focus (onTextFieldAttachWithIME 0x57ba0)
	bool _password = false;
	EmoteText* _textArea = nullptr;   // +0x278
	float _textAreaWidth = 0.f;       // +0x2a0
	float _textAreaMaxHeight = 0.f;   // +0x29c
	bool _allowNewline = false;       // +0x280
	bool _unicodeFilter = false;      // +0x281
	int _emoteLimit = 0;              // +0x208
	// web text box state (see webInput)
	ax::DrawNode* _selection = nullptr;
	int _selA = 0, _selB = 0;          // selection [a, b) = caret when equal
	bool _dragging = false;
	int _dragAnchor = 0;
	double _lastDownTime = -1.0;
	float _blinkTime = 0.f;
	ax::Rect _webHitRect;
	bool _hasWebHitRect = false;
	ax::Rect touchBox() const;   // node space: GD's w x h box, or the web hit rect

};
