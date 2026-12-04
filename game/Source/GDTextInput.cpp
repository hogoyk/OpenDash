#include "GDTextInput.h"
#include <cstring>
#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/keyboard.h"
#include "axmol/platform/Device.h"

#include "axmol/2d/Label.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/base/Director.h"
#include "axmol/platform/RenderView.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/FontAtlas.h"
#include <algorithm>
#include <chrono>
#include <cmath>

#include "EmoteText.h"

USING_NS_AX;

namespace
{
	// FUN_140053d50 (2.2091 0x53d50): true = the code point mode drops it (controls, soft hyphen, zero-width /
	// direction marks, BOM, invisible fillers, variation selectors); '\n' passes only when allowed
	bool gdBlockedCodepoint(uint32_t c, bool allowNewline)
	{
		if (c == 10)
			return !allowNewline;
		if (c > 0x1f && c != 0x7f && c - 0x80 > 0x1f && c != 0xad && c - 0x200b > 4 && c - 0x202a > 4 && c - 0x2060 > 4 &&
			c - 0x2066 > 3 && c != 0xfeff && c != 0x34f && c != 0x61c && c - 0x115f > 1 && c != 0x180e &&
			c - 0x2028 > 1 && c != 0x2800 && c != 0x3164 && c != 0xffa0 && c - 0xfe00 > 0xf)
			return false;
		return true;
	}

	// whether chatFont.fnt has the code point (FUN_140053e20 looks it up in the font configuration's glyph table)
	bool chatFontHas(uint32_t cp)
	{
		static Label* font = nullptr;
		if (!font)
		{
			font = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), " ");
			if (!font)
				return false;
			font->retain();
		}
		FontAtlas* atlas = font->getFontAtlas();
		FontLetterDefinition def{};
		return atlas && atlas->getLetterDefinitionForChar((char32_t)cp, def) && def.validDefinition;
	}

	// FUN_140053e20 (0x53e20), code point mode: UTF-8 decoded; a malformed byte drops that byte; a blocked code point,
	// or one above 0x7f the chat font lacks, drops its whole sequence
	std::string gdUnicodeFilter(std::string_view in, bool allowNewline)
	{
		std::string out;
		size_t i = 0;
		const size_t n = in.size();
		while (i < n)
		{
			const unsigned char b = (unsigned char)in[i];
			size_t len;
			if (b < 0x80)
				len = 1;
			else if ((b & 0xe0) == 0xc0)
				len = 2;
			else if ((b & 0xf0) == 0xe0)
				len = 3;
			else if ((b & 0xf8) == 0xf0)
				len = 4;
			else
			{
				i++;
				continue;
			}
			if (i + len > n)
			{
				i++;
				continue;
			}
			uint32_t cp = b;
			if (len == 2)
				cp = b & 0x1f;
			else if (len == 3)
				cp = b & 0xf;
			else if (len == 4)
				cp = b & 7;
			bool bad = false;
			for (size_t k = 1; k < len; k++)
			{
				const unsigned char cb = (unsigned char)in[i + k];
				if ((cb & 0xc0) != 0x80)
				{
					bad = true;
					break;
				}
				cp = (cb & 0x3f) | (cp << 6);
			}
			if (bad)
			{
				i++;
				continue;
			}
			if (!gdBlockedCodepoint(cp, allowNewline) && (cp <= 0x7f || chatFontHas(cp)))
				out.append(in.substr(i, len));
			i += len;
		}
		return out;
	}

	// FUN_140053ce0 (0x53ce0): UTF-8 code points (stops at a bad lead byte or a sequence past the end)
	int utf8Count(std::string_view s)
	{
		int count = 0;
		size_t i = 0;
		while (i < s.size())
		{
			const unsigned char b = (unsigned char)s[i];
			size_t len;
			if (b < 0x80)
				len = 1;
			else if ((b & 0xe0) == 0xc0)
				len = 2;
			else if ((b & 0xf0) == 0xe0)
				len = 3;
			else if ((b & 0xf8) == 0xf0)
				len = 4;
			else
				return count;
			i += len;
			if (i > s.size())
				break;
			count++;
		}
		return count;
	}

	// FUN_140054f50's limit: the first `limit` code points (a bad lead byte counts as one)
	std::string utf8Truncate(const std::string& s, int limit)
	{
		size_t bytes = 0;
		int count = 0;
		while (bytes < s.size() && count < limit)
		{
			const unsigned char b = (unsigned char)s[bytes];
			size_t len = 1;
			if ((b & 0xe0) == 0xc0)
				len = 2;
			else if ((b & 0xf0) == 0xe0)
				len = 3;
			else if ((b & 0xf8) == 0xf0)
				len = 4;
			bytes += len;
			count++;
		}
		return s.substr(0, std::min(bytes, s.size()));
	}
}

// ---- Web text box (OpenDash, not GD; see GDTextInput.h webInput) ----
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <chrono>
namespace { GDTextInput* s_webActive = nullptr; }
extern "C" EMSCRIPTEN_KEEPALIVE void od_web_text_input(const char* text, int len, int selStart, int selEnd)
{
	if (s_webActive)
		s_webActive->webInput(std::string(text, len), selStart, selEnd);
}
extern "C" EMSCRIPTEN_KEEPALIVE void od_web_text_key(int key)
{
	if (s_webActive)
		s_webActive->webKey(key);
}
// One hidden <input> for all fields; shell_opendash.html keeps GLFW from eating its keys and forwards keydowns
// to Module.odText.key. (EM_JS: the bodies have commas, which split an EM_ASM macro argument.)
EM_JS(void, od_text_init_js, (), {
	if (Module.odText) return;
	var el = document.createElement('input');
	el.type = 'text';
	el.id = 'od_text_proxy';
	el.autocomplete = 'off';
	el.spellcheck = false;
	el.setAttribute('autocapitalize', 'off');
	el.setAttribute('autocorrect', 'off');
	var st = el.style;
	st.position = 'fixed'; st.left = '0px'; st.bottom = '0px'; st.width = '1px'; st.height = '1px';
	st.opacity = '0'; st.border = '0'; st.padding = '0'; st.margin = '0'; st.fontSize = '16px';
	st.zIndex = '-1'; st.pointerEvents = 'none'; st.background = 'transparent'; st.color = 'transparent';
	st.caretColor = 'transparent';
	document.body.appendChild(el);
	var send = function() {
		var v = el.value;
		var n = lengthBytesUTF8(v);
		var p = _malloc(n + 1);
		stringToUTF8(v, p, n + 1);
		Module._od_web_text_input(p, n, el.selectionStart | 0, el.selectionEnd | 0);
		_free(p);
	};
	el.addEventListener('input', send);
	Module.odText = {
		el: el,
		active: false,
		open: function(v, maxLen, pw) {
			el.type = pw ? 'password' : 'text';
			el.value = v;
			if (maxLen > 0) el.maxLength = maxLen; else el.removeAttribute('maxLength');
			this.active = true;
			el.focus({preventScroll: true});
			el.setSelectionRange(v.length, v.length);
		},
		close: function() {
			this.active = false;
			if (document.activeElement === el) el.blur();
		},
		set: function(v, a, b) { el.value = v; el.setSelectionRange(a, b); },
		sel: function(a, b, back) {
			if (this.active && document.activeElement !== el) el.focus({preventScroll: true});
			el.setSelectionRange(a, b, back ? 'backward' : 'forward');
		},
		key: function(e) {
			if (e.type !== 'keydown') return;
			if (e.key === 'Enter') { e.preventDefault(); Module._od_web_text_key(1); }
			else if (e.key === 'Escape') { e.preventDefault(); Module._od_web_text_key(2); }
			else if (e.key === 'Tab') e.preventDefault();
		}
	};
});
EM_JS(void, od_text_open_js, (const char* value, int maxLen, int password), {
	if (Module.odText) Module.odText.open(UTF8ToString(value), maxLen, password);
});
EM_JS(void, od_text_close_js, (), {
	if (Module.odText) Module.odText.close();
});
EM_JS(void, od_text_set_js, (const char* value, int a, int b), {
	if (Module.odText) Module.odText.set(UTF8ToString(value), a, b);
});
EM_JS(void, od_text_sel_js, (int a, int b, int backward), {
	if (Module.odText) Module.odText.sel(a, b, backward);
});
// keep the focus on the hidden <input> while a field is attached (the canvas would take it back on click)
EM_JS(void, od_text_keep_focus_js, (), {
	var t = Module.odText;
	if (t && t.active && document.activeElement !== t.el) t.el.focus({preventScroll: true});
});
EM_JS(int, od_text_sel_start_js, (), {
	return Module.odText ? (Module.odText.el.selectionStart | 0) : 0;
});
EM_JS(int, od_text_sel_end_js, (), {
	return Module.odText ? (Module.odText.el.selectionEnd | 0) : 0;
});
static void webTextInit()
{
	static bool done = false;
	if (!done)
	{
		done = true;
		od_text_init_js();
	}
}
static constexpr bool kWebText = true;
#else
static constexpr bool kWebText = false;
#endif

GDTextInput* GDTextInput::create(float width, float height, std::string_view placeholder, std::string_view font)
{
	auto ret = new (std::nothrow) GDTextInput();
	if (ret && ret->init(width, height, placeholder, font))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

bool GDTextInput::init(float width, float height, std::string_view placeholder, std::string_view font)
{
	if (!Node::init())
		return false;
	_width = width;
	_height = height;
	_maxLabelWidth = width;
	_placeholder = placeholder;

	// callers pass the plain font name; an already resolved one ("bigFont-uhd.fnt") is reduced back to it
	std::string fontName(font);
	for (const char* suffix : {"-uhd.fnt", "-hd.fnt"})
	{
		const size_t at = fontName.rfind(suffix);
		if (at != std::string::npos && at + std::strlen(suffix) == fontName.size())
			fontName = fontName.substr(0, at) + ".fnt";
	}
	_label = Label::createWithBMFont(GameToolbox::getTextureString(fontName), _placeholder);
	if (!_label)
		_label = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), _placeholder);
	addChild(_label);
	_cursor = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "|");
	addChild(_cursor, 10);
	_cursor->setOpacity(150);
	_cursor->setVisible(false);
	_selection = DrawNode::create();
	addChild(_selection, -1);

	// CCTextInputNode::ccTouchBegan: inside the w x h box around the node attaches; any click elsewhere
	// detaches (and is not swallowed)
	auto touch = PointerEventListener::create();
	touch->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	touch->onPointerDown = [this](PointerEvent* e) { return touchDown(e); };
	touch->onPointerMove = [this](PointerEvent* e) { touchMove(e); };
	touch->onPointerUp = [this](PointerEvent*) { touchUp(); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);
	_touchListener = touch;

	// Characters arrive through the IME (insertText), so case and symbols come out as typed; this listener only
	// closes the field and swallows keys while attached so scene shortcuts (Escape = back) don't fire.
	auto keys = EventListenerKeyboard::create();
	keys->onKeyPressed = [this](KeyboardEvent* e) {
		if (!_attached)
			return;
		using K = KeyboardEvent::KeyCode;
		const K k = e->getKeyCode();
		e->stopPropagation();
		if (kWebText)
		{
			// the hidden <input> edits (keys aimed at it never reach here); a key that does = it lost focus
			if (k == K::KEY_ESCAPE || k == K::KEY_ENTER || k == K::KEY_KP_ENTER)
				detach();
			return;
		}
		if (k == K::KEY_ESCAPE)
			detach();
		// Backspace / Enter are handled here: popups' input blockers stop the keys before axmol's IME sees them.
		else if (k == K::KEY_BACKSPACE)
			deleteBackward(1);
		else if (k == K::KEY_ENTER || k == K::KEY_KP_ENTER)
			insertText("\n");
		// CCEGLView::pollEvents (2.2091 0x7b271) + performSafeClipboardPaste (0x7aa20): Ctrl+V pastes the clipboard as
		// UTF-8 (capped at 0x100000 bytes) into the attached field's insertText
		else if (k == K::KEY_V)
		{
			bool ctrl = false, alt = false, shift = false;
			GameToolbox::modifiersDown(ctrl, alt, shift);
			if (ctrl)
				Device::getClipboardText([this](std::string_view text) {
					insertText(text.substr(0, 0x100000));
				});
		}
	};
	keys->onKeyReleased = [this](KeyboardEvent* e) {
		if (_attached) e->stopPropagation();
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(keys, this);

#ifdef __EMSCRIPTEN__
	// the browser moves the caret / selection (arrows, Home/End, Shift, Ctrl+A): follow it, and blink the caret
	schedule([this](float dt) {
		if (!_attached || s_webActive != this)
			return;
		od_text_keep_focus_js();
		const int a = od_text_sel_start_js();
		const int b = od_text_sel_end_js();
		if (a != _selA || b != _selB)
		{
			_selA = a;
			_selB = b;
			_blinkTime = 0.f;
			updateCursor();
		}
		_blinkTime += dt;
		_cursor->setVisible(_selA == _selB && std::fmod(_blinkTime, 1.06f) < 0.53f);
	}, "od_web_text");
#endif

	updateLabel();
	return true;
}

bool GDTextInput::hitTest(const Vec2& world) const
{
	return touchBox().containsPoint(convertToNodeSpace(world));
}

Rect GDTextInput::touchBox() const
{
	if (kWebText && _hasWebHitRect)
		return _webHitRect;
	return Rect(-_width * _boxAnchorX, -_height * 0.5f, _width, _height);   // CCTextInputNode::ccTouchBegan
}

// x of every character boundary of the shown label (label space, unscaled): the BMFont advances, stretched to the
// label's laid-out width
std::vector<float> GDTextInput::glyphEdges()
{
	std::vector<float> edges{0.f};
	if (_string.empty() || !_label)
		return edges;
	const float width = _label->getContentSize().width;
	FontAtlas* atlas = _label->getFontAtlas();
	float total = 0.f;
	for (unsigned char c : _string)
	{
		FontLetterDefinition def{};
		float adv = 0.f;
		// password mode draws one U+2022 per character (passwordMask)
		const char32_t glyph = _password ? char32_t(0x2022) : char32_t(c);
		if (atlas && atlas->getLetterDefinitionForChar(glyph, def) && def.validDefinition)
			adv = (float)def.xAdvance;
		total += adv > 0.f ? adv : 1.f;
		edges.push_back(total);
	}
	if (total > 0.f)
		for (auto& e : edges)
			e *= width / total;
	return edges;
}

float GDTextInput::xAtIndex(int index)
{
	const float s = _label->getScaleX();
	const float w = _label->getContentSize().width;
	const float left = _label->getPositionX() - w * s * _label->getAnchorPoint().x;
	if (_string.empty())
		return left + 2.f;
	const auto edges = glyphEdges();
	index = std::clamp(index, 0, (int)edges.size() - 1);
	// at the end GD's cursor sits 2 x scale right of the text (updateBlinkLabelToChar)
	return left + edges[index] * s + (index == (int)edges.size() - 1 ? 2.f * s : 0.f);
}

int GDTextInput::indexAtX(float x)
{
	if (_string.empty())
		return 0;
	const float s = _label->getScaleX();
	const float w = _label->getContentSize().width;
	const float left = _label->getPositionX() - w * s * _label->getAnchorPoint().x;
	const auto edges = glyphEdges();
	int best = 0;
	float bestD = 1e9f;
	for (int i = 0; i < (int)edges.size(); i++)
	{
		const float d = std::fabs(left + edges[i] * s - x);
		if (d < bestD) { bestD = d; best = i; }
	}
	return best;
}

void GDTextInput::updateSelectionDraw()
{
	if (!_selection)
		return;
	_selection->clear();
	if (!kWebText || !_attached || _selA == _selB || _string.empty())
		return;
	const Rect bb = _label->getBoundingBox();
	const float x0 = xAtIndex(std::min(_selA, _selB)) - (std::min(_selA, _selB) == (int)_string.size() ? 2.f * _label->getScaleX() : 0.f);
	const float x1 = xAtIndex(std::max(_selA, _selB)) - (std::max(_selA, _selB) == (int)_string.size() ? 2.f * _label->getScaleX() : 0.f);
	_selection->drawSolidRect(Vec2(x0, bb.getMinY()), Vec2(x1, bb.getMaxY()), Color(0.2f, 0.45f, 1.f, 0.45f));
}

void GDTextInput::webSetSelection(int a, int b)
{
#ifdef __EMSCRIPTEN__
	const int lo = std::min(a, b), hi = std::max(a, b);
	od_text_sel_js(lo, hi, b < a ? 1 : 0);
	_selA = lo;
	_selB = hi;
	_blinkTime = 0.f;
	updateCursor();
#else
	(void)a;
	(void)b;
#endif
}

// the hidden <input> changed: keep only the allowed characters (and the limit), write any correction back
void GDTextInput::webInput(const std::string& raw, int selStart, int selEnd)
{
#ifdef __EMSCRIPTEN__
	if (!_attached)
		return;
	std::string kept;
	int a = 0, b = 0;
	if (_unicodeFilter)
	{
		kept = gdUnicodeFilter(raw, _allowNewline);
		if (_charLimit > 0 && utf8Count(kept) > _charLimit)
			kept = utf8Truncate(kept, _charLimit);
		a = kept == raw ? selStart : (int)kept.size();
		b = kept == raw ? selEnd : (int)kept.size();
	}
	else
	for (size_t i = 0; i < raw.size(); i++)
	{
		const char c = raw[i];
		const bool ok = (_allowedChars.empty() || _allowedChars.find(c) != std::string::npos) && (_charLimit <= 0 || (int)kept.size() < _charLimit);
		if (ok)
			kept += c;
		if ((int)i < selStart && ok) a++;
		if ((int)i < selEnd && ok) b++;
	}
	if (kept != raw)
		od_text_set_js(kept.c_str(), a, b);
	const bool changed = kept != _string;
	_string = kept;
	_selA = a;
	_selB = b;
	_blinkTime = 0.f;
	updateLabel();
	if (changed && onTextChanged)
		onTextChanged(this);
#else
	(void)raw;
	(void)selStart;
	(void)selEnd;
#endif
}

void GDTextInput::webKey(int key)
{
	if (key == 1 || key == 2)
		detach();
}

void GDTextInput::setLabelAnchor(Vec2 anchor)
{
	_boxAnchorX = anchor.x;
	_label->setAnchorPoint(anchor);
	updateCursor();
}

// CCTextInputNode::onTextFieldInsertText: only allowed characters, no more than the limit
void GDTextInput::insertChar(char c)
{
	// an empty filter (GD clears +0x1e8 for "any character" fields) accepts everything but control characters
	if (_allowedChars.empty() ? (unsigned char)c < 0x20 : _allowedChars.find(c) == std::string::npos)
		return;
	if (_charLimit > 0 && (int)_string.size() >= _charLimit)
		return;
	setString(_string + c);
}

void GDTextInput::setString(std::string_view str)
{
	_string = str;
	updateLabel();
}

void GDTextInput::setDisplayText(std::string_view text)
{
	_label->setString(std::string(text));
	refreshLabel();
	updateCursor();
}

// CCTextInputNode FUN_140054f60 (2.209): insert through the filter and limit even while detached (emote picker)
void GDTextInput::appendText(std::string_view text)
{
	const std::string before = _string;
	if (_unicodeFilter)
		insertUnicode(text);
	else
		for (char c : text)
			insertChar(c);
	if (_string != before && onTextChanged)
		onTextChanged(this);
}

void GDTextInput::insertText(std::string_view text)
{
	if (!_attached)
		return;
	if (_unicodeFilter)
	{
		const size_t end = text.find_first_of("\r\n");
		if (insertUnicode(text.substr(0, end)) && onTextChanged)
			onTextChanged(this);
		if (end != std::string_view::npos)
			detach();
		return;
	}
	for (char c : text)
	{
		if (c == '\n' || c == '\r')
		{
			detach();
			return;
		}
		const size_t before = _string.size();
		insertChar(c);
		if (_string.size() != before && onTextChanged)
			onTextChanged(this);
	}
}

void GDTextInput::deleteBackward(unsigned int numChars)
{
	if (!_attached || _string.empty())
		return;
	setString(_string.substr(0, _string.size() - std::min<size_t>(numChars, _string.size())));
	if (onTextChanged)
		onTextChanged(this);
}

void GDTextInput::didDetachWithIME()
{
	// another delegate took the IME
	if (_attached)
	{
		_attached = false;
		_cursor->setVisible(false);
		updateLabel();
		if (onClosed)
			onClosed(this);
	}
}

#ifndef __EMSCRIPTEN__
namespace { GDTextInput* s_nativeActive = nullptr; }
#endif

void GDTextInput::onExit()
{
#ifndef __EMSCRIPTEN__
	if (s_nativeActive == this)
		detach();
#endif
	if (_attached)
	{
		_attached = false;
#ifdef __EMSCRIPTEN__
		if (s_webActive == this)
		{
			s_webActive = nullptr;
			od_text_close_js();
		}
#else
		detachWithIME();
#endif
	}
	Node::onExit();
}

// CCTextInputNode::onTextFieldAttachWithIME: the cursor shows; an empty field drops its placeholder
void GDTextInput::attach()
{
	if (_attached)
		return;
	_attached = true;
	if (_clearZeroOnFocus && std::atof(_string.c_str()) == 0.0) setString("");
#ifdef __EMSCRIPTEN__
	// web: the hidden <input> takes the keyboard (axmol's IME proxy is not used, it would steal the focus)
	if (s_webActive && s_webActive != this)
		s_webActive->detach();
	webTextInit();
	s_webActive = this;
	_selA = _selB = (int)_string.size();
	_blinkTime = 0.f;
	od_text_open_js(_string.c_str(), _charLimit, _password ? 1 : 0);
#else
	// CCIMEDispatcher: one delegate has the keyboard, attaching lets the old one go
	if (s_nativeActive && s_nativeActive != this)
		s_nativeActive->detach();
	s_nativeActive = this;
	attachWithIME();
	if (auto view = Director::getInstance()->getRenderView())
		view->setIMEKeyboardState(true);
#endif
	_cursor->setVisible(true);
	updateLabel();
	if (onOpened)
		onOpened(this);
}

void GDTextInput::detach()
{
	if (!_attached)
		return;
	_attached = false;
#ifdef __EMSCRIPTEN__
	_dragging = false;
	if (s_webActive == this)
	{
		s_webActive = nullptr;
		od_text_close_js();
	}
#else
	if (s_nativeActive == this)
		s_nativeActive = nullptr;
	detachWithIME();
	if (auto view = Director::getInstance()->getRenderView())
		view->setIMEKeyboardState(false);
#endif
	_cursor->setVisible(false);
	updateLabel();
	if (onClosed)
		onClosed(this);
}

// CCTextInputNode password mode (+0x279, 2.209 0x55d30): one U+2022 bullet per UTF-8 code point
std::string GDTextInput::passwordMask() const
{
	std::string out;
	for (unsigned char c : _string)
		if ((c & 0xc0) != 0x80)
			out += "\xE2\x80\xA2";
	return out;
}

// CCTextInputNode::updateLabel: the placeholder while empty (a space while attached)
void GDTextInput::updateLabel()
{
	if (_string.empty())
		_label->setString(_attached ? " " : _placeholder);
	else
		_label->setString(_password ? passwordMask() : _string);
	// 2.2091 updateLabel (0x56380): the text area takes the text (fitted to +0x29c when that is > 0)
	if (_textArea)
	{
		const std::string shown = _string.empty() ? (_attached ? std::string(" ") : _placeholder) : _string;
		if (_textAreaMaxHeight <= 0.f)
			_textArea->setString(shown);
		else
			fitTextArea(shown);
	}
	refreshLabel();
	updateCursor();
}

// TextArea 0x8a4f0 fit (width +0x2a0, height +0x29c, min scale 0.5): shrink to floor(sqrt(fit) * scale * 20) / 20
// (at least 0.05 less, never below the minimum) while it overflows, then grow back by 0.05 while it fits
void GDTextInput::fitTextArea(const std::string& text)
{
	EmoteText* ta = _textArea;
	const float width = _textAreaWidth, maxH = _textAreaMaxHeight, minScale = 0.5f, extra = 0.f;
	auto apply = [&](float s) {
		ta->setScale(s);
		ta->setWidth(width / s);   // (+0x270 then setString; setWidth rewraps)
		ta->setString(text);
	};
	auto height = [&](float s) { return ((float)ta->gdHeight() + ta->getLineHeight() + extra) * s; };
	ta->setScale(1.f);
	ta->setWidth(width);
	ta->setString(text);
	float s = 1.f;
	if (!(minScale < 1.f))
		return;
	for (;;)
	{
		const float h = height(s);
		if (h <= maxH)
			break;
		float t = std::floor(std::sqrt(maxH / h) * s * 20.f) / 20.f;
		if (s <= t)
			t = s - 0.05f;
		s = t <= minScale ? minScale : t;
		apply(s);
		if (!(minScale < s))
			break;
	}
	float prev;
	for (;;)
	{
		prev = s;
		if (1.f <= prev)
			return;
		s = prev + 0.05f;
		if (s > 1.f)
			s = 1.f;
		apply(s);
		if (!(height(s) <= maxH))
			break;
	}
	apply(prev);
}

void GDTextInput::addTextArea(EmoteText* area)
{
	if (_textArea || !area)
		return;
	_textArea = area;
	_textAreaWidth = area->getWidth();
	area->setEmoteLimit(_emoteLimit);
	addChild(area);
	area->setPosition(Vec2(0.f, 0.f));
	// (GD's field has no label; this one keeps its label, hidden, for the web caret helpers)
	_label->setVisible(false);
	updateLabel();
}

// FUN_1400553e0 (0x553e0): +0x208 and the text area's +0x25c, then updateLabel
void GDTextInput::setEmoteLimit(int limit)
{
	_emoteLimit = limit;
	if (_textArea)
		_textArea->setEmoteLimit(limit);
	updateLabel();
}

// FUN_140054f50 (0x54f50), code point mode: filtered through FUN_140053e20, added, cut to +0x260 code points
// (the emoji -> ":name:" step FUN_14007f330 is not ported)
bool GDTextInput::insertUnicode(std::string_view text)
{
	const std::string filtered = gdUnicodeFilter(text, _allowNewline);
	if (filtered.empty())
		return false;
	std::string s = _string + filtered;
	if (_charLimit > 0 && utf8Count(s) > _charLimit)
		s = utf8Truncate(s, _charLimit);
	if (s == _string)
		return false;
	setString(s);
	return true;
}

// CCTextInputNode::refreshLabel (2.2091 0x565a0)
void GDTextInput::refreshLabel()
{
	// no label (GD's text-area field): every line of the text area to the placeholder colour while the field is
	// empty, else the text colour
	if (_textArea)
	{
		const Color32 c = _string.empty() ? _placeholderColor : _normalColor;
		for (Label* line : _textArea->getLines())
			line->setColor(c);
		return;
	}
	if (!_label)
		return;
	const bool empty = _string.empty();
	if (empty && _placeholderScale > 0.f)
	{
		_label->setScale(_placeholderScale);
	}
	else
	{
		float s = _maxLabelScale;
		const float w = _label->getContentSize().width;
		if (w > 0.f && _maxLabelWidth / w <= s)
			s = _maxLabelWidth / w;
		_label->setScale(s);
	}
	_label->setColor(empty ? _placeholderColor : _normalColor);
}

// CCTextInputNode::updateBlinkLabelToChar (2.2091 0x568b0), cursor at the end: 2 x scale right of the label
void GDTextInput::updateCursor()
{
	if (!_cursor || !_label)
		return;
	if (_textArea)
	{
		// no label: the text area's last line; y = (the line's world y - the text area's world y) - the line's y,
		// plus the line's y; x scaled by the text area and moved by its position
		const auto& lines = _textArea->getLines();
		if (lines.empty())
			return;
		Label* line = lines.back();
		const Vec2 lineWorld = line->getParent()->convertToWorldSpace(line->getPosition());
		const Vec2 areaWorld = _textArea->getParent()->convertToWorldSpace(_textArea->getPosition());
		const float dy = (lineWorld.y - areaWorld.y) - line->getPositionY();
		const float cw = line->getContentSize().width;
		float off = line->getScale() * cw + line->getScaleX() * 2.f;
		if (_string.empty())
			off = 2.f;
		const float k = _textArea->getScale();
		const float ls = line->getScale();
		const float x = ((ls * (1.f - line->getAnchorPoint().x) * cw + line->getPositionX()) - ls * cw + off) * k +
						_textArea->getPositionX();
		_cursor->setPosition(x, dy + line->getPositionY());
		_cursor->setScale(ls * k);
		_cursor->setAnchorPoint({0.5f, line->getAnchorPoint().y});
		updateSelectionDraw();
		return;
	}
	const float s = _label->getScaleX();
	const float w = _label->getContentSize().width;
	const float ax = _label->getAnchorPoint().x;
	const float end = _string.empty() ? 2.f : w * s + 2.f * s;
	float x = _label->getPositionX() - w * s * ax + end;
	if (kWebText && _attached)
		x = xAtIndex(std::clamp(_selB, 0, (int)_string.size()));   // the web text box's caret
	_cursor->setPosition(x, _label->getPositionY());
	_cursor->setAnchorPoint({0.5f, _label->getAnchorPoint().y});
	updateSelectionDraw();
}

// CCTextInputNode::ccTouchBegan: inside the w x h box around the node attaches; a click elsewhere detaches
bool GDTextInput::touchDown(PointerEvent* e)
{
	if (!isVisible())
		return false;
	const Vec2 p = convertToNodeSpace(GDMenu::pointerToWorld(e));
	if (touchBox().containsPoint(p))
	{
		attach();
		if (kWebText)
		{
			// web text box: click places the caret, a double click selects the word, a drag selects
			const int idx = indexAtX(p.x);
			const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
			if (now - _lastDownTime < 0.35)
			{
				int a = idx, b = idx;
				while (a > 0 && _string[a - 1] != ' ') a--;
				while (b < (int)_string.size() && _string[b] != ' ') b++;
				webSetSelection(a, b);
				_lastDownTime = -1.0;
				_dragging = false;
			}
			else
			{
				_lastDownTime = now;
				_dragAnchor = idx;
				_dragging = true;
				webSetSelection(idx, idx);
			}
		}
		return true;
	}
	// CCTextInputNode::ccTouchBegan 0x58bd0: a touch outside does nothing, the field stays attached (the page keeps its own rule on web)
	if (kWebText) detach();
	return false;
}

void GDTextInput::touchMove(PointerEvent* e)
{
	if (!kWebText || !_dragging || !_attached)
		return;
	const int idx = indexAtX(convertToNodeSpace(GDMenu::pointerToWorld(e)).x);
	webSetSelection(_dragAnchor, idx);
}

void GDTextInput::touchUp()
{
	_dragging = false;
}

