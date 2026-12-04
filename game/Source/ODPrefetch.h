#pragma once
// Portable cache prefetch hint (no effect on results): x86 _mm_prefetch, else the GCC/Clang builtin.
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <xmmintrin.h>
#define OD_PREFETCH(p) _mm_prefetch(reinterpret_cast<const char*>(p), _MM_HINT_T0)
#elif defined(__GNUC__) || defined(__clang__)
#define OD_PREFETCH(p) __builtin_prefetch(reinterpret_cast<const void*>(p))
#else
#define OD_PREFETCH(p) ((void)0)
#endif
