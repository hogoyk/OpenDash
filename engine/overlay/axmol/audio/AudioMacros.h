/****************************************************************************
 Copyright (c) 2016-2017 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).

 https://axmol.dev/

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

#pragma once

#include "axmol/base/Logging.h"

#include <functional>

#if defined(__EMSCRIPTEN__)
// OpenDash (web): a song longer than the whole-decode limit still streams - with 2 s queued instead of 0.15 s, so a
// main-thread hitch (OpenAL calls are relayed there) does not run it dry
#    define QUEUEBUFFER_NUM       (8)
#    define QUEUEBUFFER_TIME_STEP (0.25f)
#elif defined(__linux__) && !defined(__ANDROID__)
// OpenDash (desktop Linux): 0.4 s queued instead of 0.15 s - the stream thread (25 ms naps) runs a 0.15 s queue dry if it is
// held up, and every underrun leaves the song later than the level for good (the position counts played buffers)
#    define QUEUEBUFFER_NUM       (8)
#    define QUEUEBUFFER_TIME_STEP (0.05f)
#else
#    define QUEUEBUFFER_NUM       (3)
#    define QUEUEBUFFER_TIME_STEP (0.05f)
#endif

#define QUOTEME_(x)           #x
#define QUOTEME(x)            QUOTEME_(x)

#if defined(_AX_DEBUG) && _AX_DEBUG > 0
#    define CHECK_AL_ERROR_DEBUG()                                                                        \
        do                                                                                                \
        {                                                                                                 \
            ALenum __error = alGetError();                                                                \
            if (__error)                                                                                  \
            {                                                                                             \
                AXLOGE("OpenAL error 0x{:04X} in {} {} {}\n", __error, __FILE__, __FUNCTION__, __LINE__); \
            }                                                                                             \
        } while (false)
#else
#    define CHECK_AL_ERROR_DEBUG()
#endif

#define BREAK_IF(condition) \
    if (!!(condition))      \
    {                       \
        break;              \
    }

#define BREAK_IF_ERR_LOG(condition, fmt, ...)                                    \
    if (!!(condition))                                                           \
    {                                                                            \
        AXLOGE("(" QUOTEME(condition) ") failed, message: " fmt, ##__VA_ARGS__); \
        break;                                                                   \
    }

#define AUDIO_ID int
