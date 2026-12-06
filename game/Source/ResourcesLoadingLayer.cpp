#include "ResourcesLoadingLayer.h"
#include "GameManager.h"
#include "LoadingLayer.h"
#include "GameToolbox/log.h"

#include <axmol/scene/Scene.h>
#include <axmol/2d/Label.h>
#include <axmol/2d/Sprite.h>
#include <axmol/platform/FileUtils.h>
#include <axmol/base/Director.h>

#include <axmol/base/EventDispatcher.h>
#include <axmol/base/PointerEvent.h>
#include <axmol/base/PointerEventListener.h>

#include <thread>

#include "GDInstall.h"

#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
#include <windows.h>
#include <tlhelp32.h>
#endif

USING_NS_AX;

namespace
{
// a few of the files every shipped Content folder has: when all are found the resources are already on the search path
bool resourcesAreOnSearchPath(FileUtils* fu)
{
#ifdef __EMSCRIPTEN__
	return true;   // the web build always carries its resources (core + the chosen quality's pack)
#else
	for (const char* name : { "game_bg_01_001-hd.png", "GJ_LaunchSheet-hd.png", "GJ_GameSheet03-hd.png", "player_01-hd.png" })
		if (!fu->isFileExist(name)) return false;
	return true;
#endif
}
}

Scene* ResourcesLoadingLayer::scene()
{
	Scene* scene = Scene::create();
	scene->addChild(create());
	return scene;
}

void ResourcesLoadingLayer::continueToLoading()
{
#ifndef __EMSCRIPTEN__
	GameManager::setUhdAvailable(FileUtils::getInstance()->isFileExist("GJ_GameSheet03-uhd.png"));
#endif
#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID)
	// Geometry Dash for Android lacks some of the desktop version's art
	Sprite::setEmptyWhenMissing(true);
#endif
	scheduleOnce([](float) { Director::getInstance()->replaceScene(LoadingLayer::scene()); }, 0.0f, "od_resources_ready");
}

void ResourcesLoadingLayer::showStatus(const std::string& text)
{
	if (!_status)
	{
		_status = Label::create();
		_status->setSystemFontSize(20);
		const Size visible = Director::getInstance()->getVisibleSize();
		_status->setPosition(visible.width * 0.5f, visible.height * 0.5f);
		addChild(_status);
	}
	_status->setString(text);
}

void ResourcesLoadingLayer::useInstall(const std::string& gdFolder)
{
	const std::string resources = gdFolder + "/Resources";
	FileUtils* fu = FileUtils::getInstance();
	fu->addSearchPath(resources, true);
	fu->addSearchPath(resources + "/icons", true);
	GameManager* gm = GameManager::getInstance();
	if (gm->get<std::string>("resources_path") != resources)
	{
		gm->set<std::string>("resources_path", resources);
		gm->save();
	}
	unschedule("od_wait_for_gd");
	unschedule("od_pick_poll");
	continueToLoading();
}

#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
namespace
{
// the folder of a running GeometryDash.exe
std::string runningGDFolder()
{
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return {};
	std::string folder;
	PROCESSENTRY32W entry = {};
	entry.dwSize = sizeof(entry);
	for (BOOL more = Process32FirstW(snapshot, &entry); more && folder.empty(); more = Process32NextW(snapshot, &entry))
	{
		if (_wcsicmp(entry.szExeFile, L"GeometryDash.exe") != 0) continue;
		HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
		if (!process) continue;
		wchar_t path[MAX_PATH * 2];
		DWORD length = MAX_PATH * 2;
		if (QueryFullProcessImageNameW(process, 0, path, &length))
		{
			const int bytes = WideCharToMultiByte(CP_UTF8, 0, path, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
			std::string exe(bytes, '\0');
			WideCharToMultiByte(CP_UTF8, 0, path, static_cast<int>(length), exe.data(), bytes, nullptr, nullptr);
			folder = exe.substr(0, exe.find_last_of('\\'));
		}
		CloseHandle(process);
	}
	CloseHandle(snapshot);
	return folder;
}
}
#endif

// the dialog blocks, so it runs on its own thread; the scene picks the answer up on the next poll
void ResourcesLoadingLayer::startPick()
{
	if (_pick) return;
	_pick = std::make_shared<Pick>();
	std::thread([pick = _pick] {
		pick->folder = GDInstall::pickFolder();
		pick->done = true;
	}).detach();
	schedule([this](float) {
		if (!_pick || !_pick->done) return;
		const std::string picked = _pick->folder;
		_pick.reset();
		unschedule("od_pick_poll");
		if (picked.empty()) return;
		const std::string folder = GDInstall::normalize(picked);
		if (folder.empty())
			showStatus("That folder has no GeometryDash.exe and Resources.\nClick to choose another one.");
		else
			useInstall(folder);
	}, 0.1f, "od_pick_poll");
}

void ResourcesLoadingLayer::askForInstall()
{
	showStatus("Geometry Dash was not found.\nClick to choose the folder that contains GeometryDash.exe.");
	auto click = PointerEventListener::create();
	click->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	click->onPointerDown = [this](PointerEvent*) {
		startPick();
		return true;
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(click, this);

#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32) || (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX)
	// a Geometry Dash that is running gives its folder away too
	schedule([this](float) {
#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
		const std::string folder = GDInstall::normalize(runningGDFolder());
#else
		const std::string folder = GDInstall::normalize(GDInstall::runningFolder());
#endif
		if (!folder.empty()) useInstall(folder);
	}, 0.6f, "od_wait_for_gd");
#endif
}

#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID)
bool ResourcesLoadingLayer::useCopiedAssets()
{
	const std::string assets = GDInstall::copiedAssets();
	if (assets.empty()) return false;
	FileUtils* fu = FileUtils::getInstance();
	fu->addSearchPath(assets, true);
	fu->addSearchPath(assets + "/icons", true);
	if (!resourcesAreOnSearchPath(fu)) return false;
	unschedule("od_copy_poll");
	continueToLoading();
	return true;
}

void ResourcesLoadingLayer::askForApk()
{
	showStatus("Geometry Dash is not installed on this device.\nTap to choose a Geometry Dash APK file.");
	auto tap = PointerEventListener::create();
	tap->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	tap->onPointerDown = [](PointerEvent*) {
		GDInstall::pickApk();
		return true;
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(tap, this);

	schedule([this](float) {
		const GDInstall::Copy state = GDInstall::copyState();
		if (state == GDInstall::Copy::Working)
		{
			_copying = true;
			showStatus("Copying Geometry Dash's files...\n" + std::to_string(GDInstall::copiedFiles()));
		}
		else if (_copying)
		{
			_copying = false;
			if (state != GDInstall::Copy::Done || !useCopiedAssets())
				showStatus("That file is not a Geometry Dash APK.\nTap to choose another one.");
		}
	}, 0.2f, "od_copy_poll");
}
#endif

bool ResourcesLoadingLayer::init()
{
	FileUtils* fu = FileUtils::getInstance();

	// GD 2.2 keeps the player icons in an "icons" subfolder
	fu->addSearchPath("icons");
	for (const std::string& path : fu->getSearchPaths()) GameToolbox::log("search path: {}", path);

	if (resourcesAreOnSearchPath(fu))
	{
		continueToLoading();
		return true;
	}

#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID)
	// the installed Geometry Dash, then an APK copied earlier, then the player's choice
	if (GDInstall::attachInstalledApp() && resourcesAreOnSearchPath(fu))
		continueToLoading();
	else if (!useCopiedAssets())
		askForApk();
#else
	// the folder used last time, then the install Steam knows, then the player's choice
	const std::string saved = GameManager::getInstance()->get<std::string>("resources_path");
	std::string folder = saved.empty() ? std::string() : GDInstall::normalize(saved);
	if (folder.empty()) folder = GDInstall::find();
	if (!folder.empty())
		useInstall(folder);
	else
		askForInstall();
#endif
	return true;
}
