#include "keyboard.h"
#include "log.h"
#include "nodes.h"
#include <vector>
#include <functional>
#include <algorithm>
#include <axmol/base/Director.h>
#include <axmol/scene/Scene.h>
#include <axmol/base/EventDispatcher.h>
#include <axmol/base/EventType.h>
#include <axmol/base/KeyboardEventListener.h>
#include <axmol/platform/RenderView.h>

USING_NS_AX;


// A key listener tied to `node`'s lifetime. With `equalZOrder` it only hears keys while `node` is the topmost child of
// the running scene (a popup on top of others).
void GameToolbox::onKeyDown(bool equalZOrder, ax::Node* node, const std::function<void(ax::EventKeyboard::KeyCode, ax::Event*)>& callback)
{
	if (!node)
		return;

	// a scene listening for itself: its own children are all there now, so anything later above them (a popup) takes the keys
	const int ownTop = dynamic_cast<Scene*>(node) ? getHighestChildZ(node) : 0;
	auto* listener = EventListenerKeyboard::create();
	listener->onKeyPressed = [equalZOrder, node, ownTop, callback](KeyboardEvent* event) {
		if (equalZOrder)
		{
			Scene* running = Director::getInstance()->getRunningScene();
			if (node == running ? getHighestChildZ(running) > ownTop : getHighestChildZ(running) != node->getLocalZOrder())
				return;
		}
		callback(event->getKeyCode(), event);
	};
	Director::getInstance()->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, node);
}
// ---- input timestamps (see keyboard.h) ----
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>
#include <random>
#include <cstdlib>
#include <axmol/base/LatencyProbe.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace
{
	struct RawInputEvent { double t; bool mouse; int code; bool down; };
	std::mutex s_rawMutex;
	std::deque<RawInputEvent> s_rawEvents;
	std::atomic<bool> s_rawStarted{false};
	constexpr double kRawMaxAge = 0.25;   // a window event never arrives later than this after its raw input

#ifdef _WIN32
	void pushRaw(const RawInputEvent& e)
	{
		std::lock_guard<std::mutex> lock(s_rawMutex);
		s_rawEvents.push_back(e);
		while (s_rawEvents.size() > 256) s_rawEvents.pop_front();
	}

	LRESULT CALLBACK rawInputWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
	{
		if (msg == WM_INPUT)
		{
			const double t = GameToolbox::inputClockNow();
			alignas(8) BYTE buf[sizeof(RAWINPUT) + 64];
			UINT size = sizeof(buf);
			if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1)
			{
				const RAWINPUT* ri = reinterpret_cast<const RAWINPUT*>(buf);
				if (ri->header.dwType == RIM_TYPEKEYBOARD)
					pushRaw({t, false, (int)ri->data.keyboard.VKey, !(ri->data.keyboard.Flags & RI_KEY_BREAK)});
				else if (ri->header.dwType == RIM_TYPEMOUSE)
				{
					const USHORT f = ri->data.mouse.usButtonFlags;
					if (f & (RI_MOUSE_BUTTON_1_DOWN | RI_MOUSE_BUTTON_2_DOWN | RI_MOUSE_BUTTON_3_DOWN | RI_MOUSE_BUTTON_4_DOWN | RI_MOUSE_BUTTON_5_DOWN))
						pushRaw({t, true, 0, true});
					if (f & (RI_MOUSE_BUTTON_1_UP | RI_MOUSE_BUTTON_2_UP | RI_MOUSE_BUTTON_3_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP))
						pushRaw({t, true, 0, false});
				}
			}
		}
		return DefWindowProcW(hwnd, msg, wp, lp);
	}

	void rawInputThread()
	{
		WNDCLASSW wc{};
		wc.lpfnWndProc = rawInputWndProc;
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.lpszClassName = L"OpenDashRawInput";
		RegisterClassW(&wc);
		HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
		if (!hwnd)
			return;
		// INPUTSINK: delivered to this message-only window whatever has focus; only events the game window also
		// receives are ever matched (takeInputTimestamp), the rest age out
		RAWINPUTDEVICE rid[2] = {{0x01, 0x06, RIDEV_INPUTSINK, hwnd}, {0x01, 0x02, RIDEV_INPUTSINK, hwnd}};
		RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE));
		MSG m;
		while (GetMessageW(&m, nullptr, 0, 0) > 0)
			DispatchMessageW(&m);
	}
#endif
}

double GameToolbox::inputClockNow()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void GameToolbox::startInputTimestamps()
{
#ifdef _WIN32
	bool expected = false;
	if (s_rawStarted.compare_exchange_strong(expected, true))
		std::thread(rawInputThread).detach();
#endif
}

namespace ax { extern double g_axPointerEventTime; }   // (Director.cpp: the platform's own pointer-event time)

double GameToolbox::takeInputTimestamp(bool mouse, int vk, bool down)
{
	const double now = inputClockNow();
	// a pointer event the platform timestamped itself (Android touches: they reach the game only at the next frame
	// boundary - "now" would place every press at the frame's end)
	if (mouse && ax::g_axPointerEventTime > 0.0 && ax::g_axPointerEventTime <= now && now - ax::g_axPointerEventTime < kRawMaxAge)
		return ax::g_axPointerEventTime;
	if (!s_rawStarted)
		return now;
	std::lock_guard<std::mutex> lock(s_rawMutex);
	while (!s_rawEvents.empty() && now - s_rawEvents.front().t > kRawMaxAge)
		s_rawEvents.pop_front();
	const auto same = [&](const RawInputEvent& e) { return e.mouse == mouse && (mouse || e.code == vk); };
	for (auto it = s_rawEvents.begin(); it != s_rawEvents.end(); ++it)
	{
		if (!same(*it) || it->down != down || it->t > now)
			continue;
		const double t = it->t;
		// consume it and everything older for this key/button (key-repeat makes, a missed edge)
		for (auto jt = s_rawEvents.begin(); jt != s_rawEvents.end();)
			jt = (same(*jt) && jt->t <= t) ? s_rawEvents.erase(jt) : std::next(jt);
		return t;
	}
	return now;
}

void GameToolbox::startLatencyTest(void* hwnd)
{
#ifdef _WIN32
	static std::atomic<bool> started{false};
	bool expected = false;
	if (!started.compare_exchange_strong(expected, true))
		return;
	std::thread([hwnd] {
		const char* s = std::getenv("OPENDASH_LATTEST_SECS");
		const double secs = s ? std::atof(s) : 4.0;
		std::this_thread::sleep_for(std::chrono::milliseconds(1500));   // (the level's entry fade + start delay)
		SetForegroundWindow(static_cast<HWND>(hwnd));
		std::mt19937 rng(12345);
		std::uniform_real_distribution<double> gap(0.13, 0.23), hold(0.03, 0.06);
		const auto key = [](bool down) {
			INPUT in{};
			in.type       = INPUT_KEYBOARD;
			in.ki.wVk     = VK_SPACE;
			in.ki.wScan   = (WORD)MapVirtualKeyW(VK_SPACE, MAPVK_VK_TO_VSC);
			in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
			return SendInput(1, &in, sizeof(in));
		};
		const double t0 = inputClockNow();
		uint64_t seq = 0;
		while (inputClockNow() - t0 < secs)
		{
			std::this_thread::sleep_for(std::chrono::duration<double>(gap(rng)));
			const double t = inputClockNow();
			const UINT ok = key(true);
			ax::latprobe::record('I', ++seq, t, (double)ok);
			std::this_thread::sleep_for(std::chrono::duration<double>(hold(rng)));
			key(false);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(400));
		ax::latprobe::dump();
		TerminateProcess(GetCurrentProcess(), 0);
	}).detach();
#else
	(void)hwnd;
#endif
}

// ---- keybinds (see keyboard.h) ----
using ax::EventKeyboard;

int GameToolbox::vkForKeyCode(EventKeyboard::KeyCode code)
{
	using K = EventKeyboard::KeyCode;
	const int c = static_cast<int>(code);
	if (c >= static_cast<int>(K::KEY_A) && c <= static_cast<int>(K::KEY_Z))
		return 'A' + (c - static_cast<int>(K::KEY_A));
	if (c >= static_cast<int>(K::KEY_CAPITAL_A) && c <= static_cast<int>(K::KEY_CAPITAL_Z))
		return 'A' + (c - static_cast<int>(K::KEY_CAPITAL_A));
	if (c >= static_cast<int>(K::KEY_0) && c <= static_cast<int>(K::KEY_9))
		return '0' + (c - static_cast<int>(K::KEY_0));
	if (c >= static_cast<int>(K::KEY_F1) && c <= static_cast<int>(K::KEY_F12))
		return 0x70 + (c - static_cast<int>(K::KEY_F1));
	switch (code)
	{
	case K::KEY_SPACE: return 0x20;
	case K::KEY_ESCAPE: return 0x1b;
	case K::KEY_RETURN: return 0x0d;
	case K::KEY_TAB: return 0x09;
	case K::KEY_BACKSPACE: return 0x08;
	case K::KEY_DELETE: return 0x2e;
	case K::KEY_INSERT: return 0x2d;
	case K::KEY_HOME: return 0x24;
	case K::KEY_END: return 0x23;
	case K::KEY_PG_UP: return 0x21;
	case K::KEY_PG_DOWN: return 0x22;
	case K::KEY_LEFT_ARROW: return 0x25;
	case K::KEY_UP_ARROW: return 0x26;
	case K::KEY_RIGHT_ARROW: return 0x27;
	case K::KEY_DOWN_ARROW: return 0x28;
	case K::KEY_LEFT_SHIFT: return 0x10;
	case K::KEY_LEFT_CTRL: return 0x11;
	case K::KEY_LEFT_ALT: return 0x12;
	case K::KEY_SEMICOLON: return 0xba;
	case K::KEY_EQUAL: return 0xbb;
	case K::KEY_COMMA: return 0xbc;
	case K::KEY_MINUS: return 0xbd;
	case K::KEY_PERIOD: return 0xbe;
	case K::KEY_SLASH: return 0xbf;
	case K::KEY_GRAVE: return 0xc0;
	case K::KEY_LEFT_BRACKET: return 0xdb;
	case K::KEY_BACK_SLASH: return 0xdc;
	case K::KEY_RIGHT_BRACKET: return 0xdd;
	case K::KEY_APOSTROPHE: return 0xde;
	default: return 0;
	}
}

#ifndef _WIN32
namespace
{
	// held modifier keys, one bit per left / right key
	enum : unsigned { kLCtrl = 1, kRCtrl = 2, kLAlt = 4, kRAlt = 8, kLShift = 16, kRShift = 32 };
	unsigned s_modifiers = 0;

	unsigned modifierBit(EventKeyboard::KeyCode code)
	{
		using K = EventKeyboard::KeyCode;
		switch (code)
		{
		case K::KEY_LEFT_CTRL: return kLCtrl;
		case K::KEY_RIGHT_CTRL: return kRCtrl;
		case K::KEY_LEFT_ALT: return kLAlt;
		case K::KEY_RIGHT_ALT: return kRAlt;
		case K::KEY_LEFT_SHIFT: return kLShift;
		case K::KEY_RIGHT_SHIFT: return kRShift;
		default: return 0;
		}
	}
}
#endif

void GameToolbox::startModifierTracking()
{
#ifndef _WIN32
	static bool started = false;
	if (started) return;
	started = true;
	auto* dispatcher = Director::getInstance()->getEventDispatcher();
	// ahead of every other key listener, never consuming the key
	auto* listener = EventListenerKeyboard::create();
	listener->onKeyPressed = [](KeyboardEvent* e) { s_modifiers |= modifierBit(e->getKeyCode()); };
	listener->onKeyReleased = [](KeyboardEvent* e) { s_modifiers &= ~modifierBit(e->getKeyCode()); };
	dispatcher->addEventListenerWithFixedPriority(listener, -0x7fffffff);
	// a key released while the window was in the background never reports it
	dispatcher->addCustomEventListener(ax::RenderView::EVENT_WINDOW_UNFOCUSED, [](ax::CustomEvent*) { s_modifiers = 0; });
	dispatcher->addCustomEventListener(EVENT_COME_TO_BACKGROUND, [](ax::CustomEvent*) { s_modifiers = 0; });
#endif
}

void GameToolbox::modifiersDown(bool& ctrl, bool& alt, bool& shift)
{
#ifdef _WIN32
	auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
	ctrl = down(VK_CONTROL);
	alt = down(VK_MENU);
	shift = down(VK_SHIFT);
#else
	ctrl = (s_modifiers & (kLCtrl | kRCtrl)) != 0;
	alt = (s_modifiers & (kLAlt | kRAlt)) != 0;
	shift = (s_modifiers & (kLShift | kRShift)) != 0;
#endif
}
