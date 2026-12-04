#pragma once
// std::getenv scans the whole environment block under the CRT lock on every call and the OPENDASH_* switches are read on per-frame paths;
// the environment never changes at runtime, so each name is read once and remembered (per thread; the pointer is the CRT's own).
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>

struct ODEnvHash
{
	using is_transparent = void;
	size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
};

inline const char* odGetenv(const char* name)
{
	if (!name) return nullptr;
	static thread_local std::unordered_map<std::string, const char*, ODEnvHash, std::equal_to<>> cache;
	const std::string_view key(name);
	if (auto it = cache.find(key); it != cache.end()) return it->second;
#ifdef _MSC_VER
#pragma warning(suppress : 4996)
#endif
	const char* v = std::getenv(name);
	cache.emplace(std::string(key), v);
	return v;
}
