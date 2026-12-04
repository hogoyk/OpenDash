#pragma once

// OpenDash-only school-safe filter for the (unmoderated) Recent tab: lower-cased, leetspeak-normalised tokens; 2..8 consecutive
// tokens or single-letter runs are joined so spaced / split / glued evasions match; kAllow words are cut out first.

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace LevelNameFilter
{
	inline constexpr std::string_view kSubstring[] = {
		"daboom", "mimi", "naked", "kids", "jerk", "cute", "cutie", "hottie", "hotgirl", "hotmom", "hotwom",
		// sexual
		"nakey", "nekkid", "nude", "desnud", "sex", "seggs", "segs", "secks", "seks", "porn", "hentai", "nsfw", "ecchi",
		"lewd", "rule34", "r34", "r63", "18plus", "xvideos", "brazzers", "onlyfans", "femgram", "femboy", "egirl",
		"fingerbang", "horny", "horni", "hrny", "boob", "bobies", "bewb", "tiddy", "tiddie", "titty", "titties", "milker",
		"milf", "dilf", "thicc", "gyat", "bussy", "butthol", "asshole", "twerk", "goon", "edging", "jizz", "cumming",
		"cummies", "cumshot", "semen", "sperm", "orgasm", "dildo", "boner", "condom", "erotic", "seduc", "kinky",
		"fetish", "bdsm", "breast", "nipple", "panties", "panty", "lingerie", "thong", "stripper", "striptease",
		"feetpic", "footpic", "feetlover", "yiff", "mommy", "miakhalifa", "johnnysins", "hawktua", "babyoil",
		"pussy", "penis", "vagina", "dickhead", "jerkoff",
		// profanity / slurs (English, Russian, Polish, Spanish)
		"fuck", "fuk", "fck", "shit", "bitch", "btch", "whore", "slut", "wank", "nigga", "nigger", "faggot", "retard",
		"tranny", "blyat", "pizd", "kurwa", "pierdol", "jebac", "chuj", "puta", "verga", "polla",
		"mierda",
	};
	inline constexpr std::string_view kWord[] = {
		"hot", "hotter", "hottest", "hotty", "kid", "kiddo", "kiddie", "xxx", "sexy", "tit", "ass", "booty", "butt",
		"cum", "dick", "cock", "hoe", "rape", "raped", "rapist", "pedo", "diddy", "epstein", "feet", "69", "culo",
		"pene", "tetas", "suka", "hui", "huy", "ebal", "ebalo", "ebat",
	};
	inline constexpr std::string_view kAllow[] = {
		"boobawamba", "wambabooba", "execut", "acute", "prosecut", "persecut", "electrocut", "mimic", "mimikyu", "jerkrat", "jerky", "shitake",
		"essex", "sussex", "sextet", "sextant", "sextuple", "lagoon", "dragoon", "goonie", "basemen", "casemen", "thorn",
		"hedging", "wedging", "ledging", "computa", "reputa", "amputa", "imputa", "deputa", "disputa", "fukushima", "skids",
	};

	struct Run { char c; int n; };
	using Runs = std::vector<Run>;

	inline char leet(char c)
	{
		switch (c)
		{
		case '0': return 'o';
		case '1': case 'l': return 'i';
		case '3': return 'e';
		case '4': return 'a';
		case '5': return 's';
		case '6': case '9': return 'g';
		case '7': return 't';
		case '8': return 'b';
		default: return c;
		}
	}
	inline std::string leetStr(std::string_view s)
	{
		std::string out(s);
		for (char& c : out) c = leet(c);
		return out;
	}
	inline Runs runs(std::string_view s)
	{
		Runs r;
		for (char c : s)
		{
			if (!r.empty() && r.back().c == c) r.back().n++;
			else r.push_back({c, 1});
		}
		return r;
	}
	inline bool hasDigit(std::string_view s)
	{
		for (char c : s)
			if (c >= '0' && c <= '9') return true;
		return false;
	}

	struct Term { bool raw; Runs runs; };
	struct Terms { std::vector<Term> sub, word; std::vector<std::string> allow; };
	inline const Terms& terms()
	{
		static const Terms t = [] {
			Terms t;
			auto make = [](std::string_view s) { const bool raw = hasDigit(s); return Term{raw, runs(raw ? std::string(s) : leetStr(s))}; };
			for (auto s : kSubstring) t.sub.push_back(make(s));
			for (auto s : kWord) t.word.push_back(make(s));
			for (auto s : kAllow) t.allow.push_back(leetStr(s));
			return t;
		}();
		return t;
	}

	inline bool runsEqual(const Run& term, const Run& text) { return term.c == text.c && text.n >= term.n; }

	// term anywhere in the text
	inline bool matchSub(const Runs& t, const Runs& x)
	{
		for (size_t i = 0; i + t.size() <= x.size(); i++)
		{
			size_t k = 0;
			while (k < t.size() && runsEqual(t[k], x[i + k])) k++;
			if (k == t.size()) return true;
		}
		return false;
	}
	// term is the whole text, optionally followed by a plural s/z
	inline bool matchExact(const Runs& t, const Runs& x)
	{
		size_t n = x.size();
		if (n == t.size() + 1 && (x.back().c == 's' || x.back().c == 'z')) n--;
		if (n != t.size()) return false;
		for (size_t k = 0; k < n; k++)
			if (!runsEqual(t[k], x[k])) return false;
		return true;
	}
	// term starts at the text start and ends past lastStart (inside the window's last token)
	inline bool matchPrefix(const Runs& t, const Runs& x, size_t lastStart)
	{
		if (x.size() < t.size()) return false;
		size_t end = 0;
		for (size_t k = 0; k < t.size(); k++)
		{
			if (!runsEqual(t[k], x[k])) return false;
			end += x[k].n;
		}
		return end > lastStart;
	}

	// mode 0 = single token (substring + word), 1 = joined window (exact, or prefix past lastStart)
	inline bool hit(const std::string& raw, int mode, size_t lastStart = 0)
	{
		const Terms& T = terms();
		std::string lt = leetStr(raw);
		bool cut = false;
		for (const auto& a : T.allow)
			for (size_t p; (p = lt.find(a)) != std::string::npos; cut = true)
				lt.replace(p, a.size(), " ");

		const Runs rawRuns = runs(raw);
		if (mode == 0)
		{
			std::vector<Runs> parts;
			size_t s = 0;
			for (size_t i = 0; i <= lt.size(); i++)
				if (i == lt.size() || lt[i] == ' ')
				{
					if (i > s) parts.push_back(runs(std::string_view(lt).substr(s, i - s)));
					s = i + 1;
				}
			for (const auto& t : T.sub)
			{
				if (t.raw) { if (matchSub(t.runs, rawRuns)) return true; continue; }
				for (const auto& p : parts)
					if (matchSub(t.runs, p)) return true;
			}
		}
		const Runs leetRuns = runs(lt);
		if (mode == 1)
			for (const auto& t : T.sub)
				if ((t.raw || !cut) && matchPrefix(t.runs, t.raw ? rawRuns : leetRuns, lastStart)) return true;
		for (const auto* list : {&T.word, &T.sub})
			for (const auto& t : *list)
			{
				if (!t.raw && cut) continue;
				if (matchExact(t.runs, t.raw ? rawRuns : leetRuns)) return true;
			}
		return false;
	}

	inline bool isBlocked(std::string_view text)
	{
		std::vector<std::string> tok;
		std::string cur;
		for (unsigned char c : text)
		{
			if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
			if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) cur += (char)c;
			else if (!cur.empty()) { tok.push_back(cur); cur.clear(); }
		}
		if (!cur.empty()) tok.push_back(cur);

		// an allowed word split over tokens ("booba wamba") becomes one token, so its pieces aren't matched alone
		for (size_t i = 0; i < tok.size(); i++)
		{
			std::string joined = leetStr(tok[i]);
			for (size_t j = i + 1; j < tok.size() && j < i + 12; j++)
			{
				joined += leetStr(tok[j]);
				if (std::find(terms().allow.begin(), terms().allow.end(), joined) == terms().allow.end()) continue;
				for (size_t k = i + 1; k <= j; k++) tok[i] += tok[k];
				tok.erase(tok.begin() + i + 1, tok.begin() + j + 1);
				break;
			}
		}

		for (const auto& t : tok)
			if (hit(t, 0)) return true;
		for (size_t i = 0; i < tok.size(); i++)
		{
			std::string joined = tok[i];
			for (size_t j = i + 1; j < tok.size() && j < i + 8; j++)
			{
				const size_t lastStart = joined.size();
				joined += tok[j];
				if (hit(joined, 1, lastStart)) return true;
			}
		}
		for (size_t i = 0; i < tok.size();)
		{
			size_t j = i;
			std::string letters;
			while (j < tok.size() && tok[j].size() == 1) letters += tok[j++];
			if (j - i >= 2 && hit(letters, 0)) return true;
			i = std::max(j, i + 1);
		}
		return false;
	}
}
