/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

 https://axmolengine.github.io/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include "main.h"
#include "AppDelegate.h"
#include "axmol.h"

USING_NS_AX;
#define USE_WIN32_CONSOLE

// hybrid-graphics laptops: ask the NVIDIA Optimus / AMD PowerXpress drivers to run this exe on the discrete GPU (the Vulkan
// adapter choice is AppDelegate::initContextAttrs' HighPerformance; these steer the driver's own profile as well)
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

int WINAPI _tWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPTSTR lpCmdLine, int nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // create the application instance
#ifdef USE_WIN32_CONSOLE
    AllocConsole();
    freopen("CONIN$", "r", stdin);
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
    // QuickEdit OFF: a click in the console window enters "Select" mode, and Windows then BLOCKS every write to the
    // console - the next GameToolbox::log (fmt::print -> WriteConsole) froze the whole game until the selection was
    // cleared ("it froze" / "not responding"; caught with cdb: main thread in write_console from
    // AppDelegate::applicationDidFinishLaunching).
    {
        HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_EXISTING, 0, nullptr);
        DWORD mode = 0;
        if (in != INVALID_HANDLE_VALUE && GetConsoleMode(in, &mode))
            SetConsoleMode(in, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    }
#endif

    // The save folder is named after the executable: carry over the one made under the earlier name.
    {
        WCHAR base[MAX_PATH];
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (n > 0 && n < MAX_PATH - 16)
        {
            WCHAR oldDir[MAX_PATH], newDir[MAX_PATH];
            wcscpy(oldDir, base);
            wcscat(oldDir, L"\\OpenGD");
            wcscpy(newDir, base);
            wcscat(newDir, L"\\OpenDash");
            if (GetFileAttributesW(oldDir) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(newDir) == INVALID_FILE_ATTRIBUTES)
                MoveFileW(oldDir, newDir);
        }
    }

    // create the application instance
    AppDelegate app;
    int ret = Application::getInstance()->run();

#ifdef USE_WIN32_CONSOLE
    FreeConsole();
#endif
}
