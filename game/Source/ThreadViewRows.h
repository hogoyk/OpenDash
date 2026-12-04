#pragma once

#include <string>

#include "GJMessageThread.h"

// Pure helpers for the thread chat view: system-message text (FUN_1400df170) and date rows (FUN_1400dfc30).
struct ThreadSystemText
{
	std::string text;   // the sentence, already formatted ("%s added %s", ...)
	unsigned char r = 180, g = 180, b = 180;   // GD colour (default 0xb4 grey)
};

// GD FUN_1400df170: `raw` = "type,arg,nameA,,nameB"; false when it has fewer than 3 fields.
bool threadSystemMessage(const std::string& raw, ThreadSystemText& out);

// GD FUN_1400dfc30 date rows: strftime "%b %d, %Y" of the local time (GD: localtime64 of the message date).
std::string threadDateText(unsigned long long unixSeconds);

// True when two unix times fall on the same local calendar day (GD compares tm_year and tm_yday).
bool threadSameDay(unsigned long long a, unsigned long long b);
