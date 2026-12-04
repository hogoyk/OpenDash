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

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include <android/log.h>
#include <jni.h>

#include "AppDelegate.h"

#define LOG_TAG "main"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)

namespace
{
std::unique_ptr<AppDelegate> appDelegate;
}

// The desktop harness switches (OPENDASH_* env) on a phone: `adb push od_env.txt` (KEY=VALUE lines) into the app's
// external files dir before launching. Read once and renamed to od_env.used.txt, so only the next launch runs it.
static void loadAdbEnvFile()
{
    const char* dir = "/sdcard/Android/data/com.opengdteam.opengd/files";
    const std::string path = std::string(dir) + "/od_env.txt";
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    char line[4096];
    while (std::fgets(line, sizeof(line), f))
    {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        const size_t eq = s.find('=');
        if (s.empty() || s[0] == '#' || eq == std::string::npos) continue;
        setenv(s.substr(0, eq).c_str(), s.substr(eq + 1).c_str(), 1);
        LOGD("od_env: %s", s.c_str());
    }
    std::fclose(f);
    std::rename(path.c_str(), (std::string(dir) + "/od_env.used.txt").c_str());
}

void axmol_android_app_init(JNIEnv* env)
{
    LOGD("axmol_android_app_init");
    loadAdbEnvFile();
    appDelegate.reset(new AppDelegate());
}
