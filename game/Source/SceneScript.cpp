// OpenDash side of tools/scene_compare.py (GD side: tools/gdcapture job "scene"): a script of real touches on a frame clock; "snap" dumps the visible sprites / labels as JSON like GD's.
// Env: OPENDASH_SMOKE=ui:scene OPENDASH_SCENE_SCRIPT=<file> OPENDASH_SCENE_OUT=<dir> [OPENDASH_SCENE_SHOTS=1]. Commands: editor <level file> | wait <frames> | tap <x> <y> (design units, bottom-left) | drag x0 y0 x1 y1 (8 frames) | tapf <frame.png> | taptext <label> | snap <name>. A miss goes to <out>/errors.txt; exits at the end, never saves.
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <typeinfo>
#include <vector>
#include <fmt/format.h>
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/base/Director.h"
#include "axmol/base/InputSystem.h"
#include "axmol/base/Scheduler.h"
#include "axmol/platform/RenderView.h"
#include "axmol/scene/Scene.h"
#include "GameManager.h"
#include "GJGameLevel.h"
#include "LevelEditorLayer.h"
#include "ODEnv.h"
#include "SmokeRegistry.h"
#include "VisualCapture.h"

using namespace ax;
namespace fs = std::filesystem;

namespace
{
	struct Run
	{
		std::vector<std::vector<std::string>> steps;
		fs::path script, out;
		size_t pc = 0;
		int wait = 0, dragLeft = 0;
		bool upNext = false, shots = false;
		Vec2 dragFrom, dragTo, at;
		std::thread grab;
		std::atomic<bool> grabbing{false};
	};
	Run& run()
	{
		static Run r;
		return r;
	}

	// 0 down, 1 move, 2 up: through the InputSystem, as a real mouse
	void touch(int phase, Vec2 p)
	{
		auto* view = Director::getInstance()->getRenderView();
		const Size frame = view->getFrameSize();
		const float unit = frame.height / 320.f;
		const Vec2 win{p.x * unit, frame.height - p.y * unit};
		PointerInputState st{.id = 0, .button = 0, .pressedButtons = phase == 2 ? 0u : 1u, .type = PointerType::Mouse};
		auto* in = InputSystem::getInstance();
		in->handlePointerMove(win, st);
		if (phase == 0) in->handlePointerDown(win, st);
		else if (phase == 2) in->handlePointerUp(win, st);
		run().at = p;
	}

	std::string jsonStr(const std::string& v)
	{
		std::string o = "\"";
		for (char c : v)
		{
			if (c == '"' || c == '\\') { o += '\\'; o += c; }
			else if (c == '\n') o += "\\n";
			else if ((unsigned char)c >= 0x20) o += c;
		}
		return o + "\"";
	}

	void dumpNode(Node* n, std::ofstream& out)
	{
		if (!n || !n->isVisible()) return;
		std::string cls = typeid(*n).name();
		for (auto& c : cls) c = (char)std::tolower((unsigned char)c);
		auto* spr = dynamic_cast<Sprite*>(n);
		auto* lab = dynamic_cast<Label*>(n);
		const bool s9 = cls.find("scale9") != std::string::npos;
		// (an object's root collapsed to zero area draws nothing: GD's m_bDontDraw)
		if (spr && !s9 && (spr->getTextureRect().size.width <= 0.f || spr->getTextureRect().size.height <= 0.f)) spr = nullptr;
		if (spr || lab || s9)
		{
			const Size cs = n->getContentSize();
			float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
			for (const Vec2& c : {Vec2(0, 0), Vec2(cs.width, 0), Vec2(cs.width, cs.height), Vec2(0, cs.height)})
			{
				const Vec2 w = n->convertToWorldSpace(c);
				x0 = std::min(x0, w.x); y0 = std::min(y0, w.y);
				x1 = std::max(x1, w.x); y1 = std::max(y1, w.y);
			}
			std::string key;
			if (lab) key = "text:" + std::string(lab->getString());
			else if (s9) key = "scale9";
			else if (spr->getTexture())
			{
				// (tools/scene_compare.py names it from the sheet's plist: axmol keeps frames by hash)
				const Rect r = spr->getTextureRect();
				const float k = Director::getInstance()->getContentScaleFactor();
				key = fmt::format("sheet:{}:{}:{}", spr->getTexture()->getPath(), (int)std::lround(r.origin.x * k), (int)std::lround(r.origin.y * k));
			}
			const Color32 col = n->getDisplayedColor();
			out << fmt::format("{{\"k\":{},\"c\":{},\"x\":{:.2f},\"y\":{:.2f},\"w\":{:.2f},\"h\":{:.2f},\"col\":[{},{},{}],\"op\":{}}}\n", jsonStr(key),
							   jsonStr(typeid(*n).name()), (x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0, (int)col.r, (int)col.g, (int)col.b,
							   (int)n->getDisplayedOpacity());
		}
		if (lab || s9) return;
		n->sortAllChildren();
		for (Node* c : n->getChildren()) dumpNode(c, out);
	}

	// the top-most match: children last to first, then the node
	template <class F>
	bool findTop(Node* n, const F& hit, Vec2& at)
	{
		if (!n || !n->isVisible()) return false;
		n->sortAllChildren();
		const auto& kids = n->getChildren();
		for (int i = (int)kids.size() - 1; i >= 0; i--)
			if (findTop(kids.at(i), hit, at)) return true;
		if (!hit(n)) return false;
		const Size cs = n->getContentSize();
		at = n->convertToWorldSpace(Vec2(cs.width / 2.f, cs.height / 2.f));
		return true;
	}

	void openEditor(const fs::path& file)
	{
		std::ifstream in(file, std::ios::binary);
		std::stringstream ss;
		ss << in.rdbuf();
		auto* level = GJGameLevel::createWithMinimumData("Scene", "You", 0);
		level->_levelType = 2;
		level->_version = 1;   // (GJGameLevel::create in the capture mod)
		level->_levelString = ss.str();
		GameManager::getInstance()->_sceneEnum = 3;
		Director::getInstance()->replaceScene(LevelEditorLayer::scene(level));
	}

	void step(float)
	{
		Run& r = run();
		if (r.grabbing) return;
		if (r.grab.joinable()) r.grab.join();
		if (r.upNext)
		{
			r.upNext = false;
			touch(2, r.at);
			return;
		}
		if (r.dragLeft > 0)
		{
			const float t = 1.f - (float)--r.dragLeft / 8.f;
			touch(1, r.dragFrom + (r.dragTo - r.dragFrom) * t);
			if (r.dragLeft == 0) r.upNext = true;
			return;
		}
		if (r.wait > 0) { r.wait--; return; }
		while (r.pc < r.steps.size())
		{
			const auto& a = r.steps[r.pc++];
			auto num = [&](size_t i) { return (float)std::atof(a[i].c_str()); };
			if (a[0] == "editor") { openEditor(r.script.parent_path() / a[1]); return; }
			if (a[0] == "wait") { r.wait = std::atoi(a[1].c_str()); return; }
			if (a[0] == "tap") { touch(0, Vec2(num(1), num(2))); r.upNext = true; return; }
			if (a[0] == "tapf" || a[0] == "taptext")
			{
				std::string want = a[1];
				for (size_t i = 2; i < a.size(); i++) want += " " + a[i];
				Vec2 at;
				bool found = false;
				Node* root = Director::getInstance()->getRunningScene();
				if (a[0] == "tapf")
				{
					SpriteFrame* f = SpriteFrameCache::getInstance()->getSpriteFrameByName(want);
					found = f && findTop(root, [f](Node* n) {
						auto* s = dynamic_cast<Sprite*>(n);
						return s && s->getTexture() == f->getTexture() && s->getTextureRect().origin.equals(f->getRect().origin);
					}, at);
				}
				else
					found = findTop(root, [&want](Node* n) {
						auto* l = dynamic_cast<Label*>(n);
						return l && std::string(l->getString()) == want;
					}, at);
				if (found) { touch(0, at); r.upNext = true; return; }
				std::ofstream(r.out / "errors.txt", std::ios::app) << "not found: " << a[0] << " " << want << "\n";
				continue;
			}
			// wheel up|down [x y]: what RenderView::onGLFWMouseScrollCallback hands the InputSystem (GLFW y, negated)
			if (a[0] == "wheel")
			{
				auto* view = Director::getInstance()->getRenderView();
				const Size frame = view->getFrameSize();
				const float unit = frame.height / 320.f;
				const Vec2 p = a.size() > 3 ? Vec2(num(2), num(3)) : Vec2(240.f, 160.f);
				PointerInputState st{.id = 0, .button = 0, .pressedButtons = 0u, .type = PointerType::Mouse};
				InputSystem::getInstance()->handlePointerScroll(Vec2(p.x * unit, frame.height - p.y * unit), Vec2(0.f, a[1] == "up" ? -1.f : 1.f), st);
				continue;
			}
			// key ctrl down|up: through the InputSystem, as a real keyboard
			if (a[0] == "key")
			{
				InputSystem::getInstance()->handleKeyEvent(KeyboardEvent::KeyCode::KEY_LEFT_CTRL, a[2] == "down" ? InputPhase::KeyDown : InputPhase::KeyUp);
				continue;
			}
			// type <text>: what the GLFW char callback does for a real key press, one character at a time
			if (a[0] == "type")
			{
				for (char c : a[1]) InputSystem::getInstance()->dispatchInsertText(std::string_view(&c, 1));
				continue;
			}
			// state <name>: the editor's camera and the settings behind what a frame shows
			if (a[0] == "state")
			{
				std::ofstream out(r.out / (a[1] + ".state.txt"), std::ios::trunc);
				auto* gm = GameManager::getInstance();
				if (auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance()))
					out << fmt::format("layer {:.2f} {:.2f} zoom {:.2f}\n", ed->gameLayerPosition().x, ed->gameLayerPosition().y, ed->gameLayerScale());
				for (const char* k : {"0036", "0037", "0121", "0158", "0117", "0118", "0013", "0184", "0007"})
					out << fmt::format("gv {} {}\n", k, (int)gm->getGameVariable(k));
				for (const char* k : {"0049", "0050"}) out << fmt::format("gv {} {}\n", k, gm->getIntGameVariable(k));
				continue;
			}
			if (a[0] == "drag")
			{
				r.dragFrom = Vec2(num(1), num(2));
				r.dragTo = Vec2(num(3), num(4));
				r.dragLeft = 8;
				touch(0, r.dragFrom);
				return;
			}
			if (a[0] == "snap")
			{
				std::ofstream out(r.out / (a[1] + ".nodes.jsonl"), std::ios::trunc);
				dumpNode(Director::getInstance()->getRunningScene(), out);
				if (r.shots)
				{
					// (a worker thread: the main thread keeps pumping the window while PrintWindow serves it)
					r.grabbing = true;
					r.grab = std::thread([path = (r.out / (a[1] + ".bmp"))]() {
						VisualCapture::grabWindowTo(path.string());
						run().grabbing = false;
					});
				}
				return;
			}
		}
		std::_Exit(0);
	}
}

OD_SMOKE_UI(scene)
{
	Run& r = run();
	const char* script = odGetenv("OPENDASH_SCENE_SCRIPT");
	const char* out = odGetenv("OPENDASH_SCENE_OUT");
	if (!script || !out) std::_Exit(2);
	r.script = script;
	r.out = out;
	r.shots = odGetenv("OPENDASH_SCENE_SHOTS") != nullptr;
	std::error_code ec;
	fs::create_directories(r.out, ec);
	std::ifstream in(r.script);
	for (std::string line; std::getline(in, line);)
	{
		std::istringstream ss(line);
		std::vector<std::string> a;
		for (std::string w; ss >> w;) a.push_back(w);
		if (!a.empty() && a[0][0] != '#') r.steps.push_back(a);
	}
	// the game variables of the GD capture (tools/scene_compare.py, from a copy of its save)
	if (const char* gv = odGetenv("OPENDASH_SCENE_GV"))
	{
		std::ifstream vars(gv);
		std::string k;
		int v = 0;
		auto* gm = GameManager::getInstance();
		while (vars >> k >> v)
		{
			gm->setGameVariable(k.c_str(), v != 0);
			gm->setIntGameVariable(k.c_str(), v);
		}
	}
	Director::getInstance()->getScheduler()->schedule(step, &r, 0.f, false, "od_scene_script");
}
