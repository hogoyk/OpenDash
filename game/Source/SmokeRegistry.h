#pragma once

#include <functional>
#include <map>
#include <string>

// OPENDASH_SMOKE=ui:<name>[:<arg>] screens registered from their own .cpp (LoadingLayer runs them half a second after a plain scene is up), e.g.
// OD_SMOKE_UI(profile) { ProfilePage::create(std::atoi(arg.c_str()), false)->show(); }; `arg` = everything after "ui:<name>:".
namespace SmokeRegistry
{
	using Fn = std::function<void(const std::string& arg)>;
	inline std::map<std::string, Fn>& table()
	{
		static std::map<std::string, Fn> t;
		return t;
	}
	struct Reg
	{
		Reg(const char* name, Fn fn) { table()[name] = std::move(fn); }
	};
}

#define OD_SMOKE_UI(name)                                                                \
	static void od_smoke_fn_##name(const std::string& arg);                              \
	static SmokeRegistry::Reg od_smoke_reg_##name(#name, od_smoke_fn_##name);            \
	static void od_smoke_fn_##name([[maybe_unused]] const std::string& arg)
