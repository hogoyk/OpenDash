#include "GJSearchObject.h"
#include "GameLevelManager.h"
#include <fmt/format.h>

GJSearchObject* GJSearchObject::create(SearchType type)
{
	auto ret = new GJSearchObject();
	ret->_screenID = type;
	ret->autorelease();
	return ret;
}

GJSearchObject* GJSearchObject::create(SearchType type, std::string_view query)
{
	auto ret = create(type);
	ret->_searchQuery = query;
	return ret;
}

GJSearchObject* GJSearchObject::clone() const
{
	auto ret = new GJSearchObject(*this);
	ret->autorelease();
	return ret;
}

// GJSearchObject::getKey 0x270180 -> getSearchKey 0x270440. Type 14: "%i_%s_%i" (type, query, page); else 22 fields "%i_%s_%s_%s_%i_..." in getSearchKey's
// order; safe types 32-34: folder slot = active daily / weekly / event id (GLM +0x3c0 / +0x3cc / +0x3d8), then "_%i" newest (+0x3bc / +0x3c8 / +0x3d4)
std::string GJSearchObject::getKey() const
{
	const int type = (int)_screenID;
	if (type == kGJSearchTypeUsers)
		return fmt::format("{}_{}_{}", type, _searchQuery, _page);
	int slot21 = _folder;
	int safe = -1;
	if (type >= kGJSearchTypeType32 && type <= kGJSearchTypeType34)
	{
		safe = type - kGJSearchTypeType32;
		slot21 = GameLevelManager::getInstance()->_daily[safe].active;
	}
	std::string key = fmt::format("{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}_{}", type, _searchQuery, _difficulty,
		_length, _page, (int)_starFilter, (int)_uncompletedFilter, (int)_featuredFilter, _songID, (int)_originalFilter,
		(int)_twoPlayerFilter, (int)_customSongFilter, (int)_songFilter, (int)_noStarFilter, (int)_coinsFilter, (int)_epicFilter,
		(int)_legendaryFilter, (int)_mythicFilter, (int)_completedFilter, _demonFilter, slot21, _searchMode);
	if (safe >= 0)
		key += fmt::format("_{}", GameLevelManager::getInstance()->_daily[safe].id);
	return key;
}

// GameLevelManager::getDifficultyStr: N/A, demon and auto are exclusive specials ("-1"/"-2"/"-3");
// otherwise the selected 1..5 comma-joined, "-" for none
std::string GJSearchObject::getDifficultyStr(bool na, bool easy, bool normal, bool hard, bool harder, bool insane, bool demon, bool autoLvl)
{
	if (na) return "-1";
	if (demon) return "-2";
	if (autoLvl) return "-3";
	const bool v[5] = {easy, normal, hard, harder, insane};
	std::string out;
	for (int i = 0; i < 5; i++)
		if (v[i]) out += (out.empty() ? "" : ",") + std::to_string(i + 1);
	return out.empty() ? "-" : out;
}

std::string GJSearchObject::getLengthStr(bool tiny, bool shrt, bool medium, bool lng, bool xl, bool plat)
{
	const bool v[6] = {tiny, shrt, medium, lng, xl, plat};
	std::string out;
	for (int i = 0; i < 6; i++)
		if (v[i]) out += (out.empty() ? "" : ",") + std::to_string(i);
	return out.empty() ? "-" : out;
}
