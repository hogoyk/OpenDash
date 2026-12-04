#include "GJMapPack.h"

#include <cstdlib>

namespace
{
	std::vector<std::string> splitOn(const std::string& s, char sep)
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			const size_t at = s.find(sep, start);
			out.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
			if (at == std::string::npos)
				break;
			start = at + 1;
		}
		return out;
	}

	// GJMapPack::parsePackColors (:170ce0): "r,g,b" (CCArray split on ','); needs 3 entries, else the default stays
	void parseColor(const std::string& s, unsigned char out[3])
	{
		if (s.empty())
			return;
		const auto parts = splitOn(s, ',');
		if (parts.size() > 2)
		{
			out[0] = (unsigned char)std::atoi(parts[0].c_str());
			out[1] = (unsigned char)std::atoi(parts[1].c_str());
			out[2] = (unsigned char)std::atoi(parts[2].c_str());
		}
	}

	std::string valueOf(const std::map<std::string, std::string>& dict, const char* key)
	{
		auto it = dict.find(key);
		return it == dict.end() ? std::string() : it->second;
	}
}

// GJMapPack::create (:170120): keys 1..8 (CCDictionary valueForKey + intValue / string / split)
std::shared_ptr<GJMapPack> GJMapPack::create(const std::map<std::string, std::string>& dict)
{
	auto pack = std::make_shared<GJMapPack>();
	pack->packID = std::atoi(valueOf(dict, "1").c_str());
	pack->name = valueOf(dict, "2");
	pack->levelsStr = valueOf(dict, "3");
	for (const auto& id : splitOn(pack->levelsStr, ','))
		if (!id.empty())
			pack->levels.push_back(std::atoi(id.c_str()));
	pack->stars = std::atoi(valueOf(dict, "4").c_str());
	pack->coins = std::atoi(valueOf(dict, "5").c_str());
	pack->difficulty = std::atoi(valueOf(dict, "6").c_str());
	parseColor(valueOf(dict, "7"), pack->barColor);
	parseColor(valueOf(dict, "8"), pack->nameColor);
	return pack;
}
