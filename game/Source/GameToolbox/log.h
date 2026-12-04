#pragma once
#include <fmt/format.h>

namespace GameToolbox
{
	// one formatted line on stdout
	template <typename... Args>
	void log(fmt::format_string<Args...> format, Args&&... args)
	{
		fmt::println(format, std::forward<Args>(args)...);
	}
}
