#pragma once
// Change notices (Node::odNotify -> GDRangeNode::onChanged) raised on an OdPool thread wait in its buffer; the main thread hands them
// to the batch layers afterwards (order never matters: kind 0 queues a slot once, kind 1 bumps an epoch).
#include <utility>
#include <vector>
namespace ax { class Node; }
struct OdNotifyDefer
{
	static inline thread_local std::vector<std::pair<ax::Node*, int>>* tl = nullptr;
	// (GDRangeNode) hands a buffer's notices to the batch layers on the main thread; set by the first GDRangeNode
	static inline void (*replay)(std::vector<std::pair<ax::Node*, int>>& v) = nullptr;
};

// A relaxed atomic exchange / store on a plain bool (std::atomic_ref is missing from older libc++ - the NDK's)
#if defined(_MSC_VER) && !defined(__clang__)
#include <atomic>
inline bool odAtomicExchange(bool& b, bool v) { return std::atomic_ref<bool>(b).exchange(v, std::memory_order_relaxed); }
inline void odAtomicStore(bool& b, bool v) { std::atomic_ref<bool>(b).store(v, std::memory_order_relaxed); }
#else
inline bool odAtomicExchange(bool& b, bool v) { return __atomic_exchange_n(&b, v, __ATOMIC_RELAXED); }
inline void odAtomicStore(bool& b, bool v) { __atomic_store_n(&b, v, __ATOMIC_RELAXED); }
#endif
