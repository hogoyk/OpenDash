#pragma once

#include "editor/SetupTriggerPopup.h"
#include "GameLevelManager.h"

// GD 2.2091 CommentOptionsPopup (vtable 0x723790, a SetupTriggerPopup; opened by CommentCell 0x154d10). init 0xc1fc0
// (popup, comment, showReport): the user name as title, the comment's date / age, copy, close, the text, and Report.
class CommentOptionsPopup : public SetupTriggerPopup
{
public:
	// `showReport` = the third argument of init 0xc1fc0 (CommentCell::onOptions decides it).
	static CommentOptionsPopup* create(const GJComment& comment, bool showReport);
	bool init(const GJComment& comment, bool showReport);

	// 0xbfaf0: the ReportPopup for a comment (nullptr for types 4 / 5 or a comment that fits no report type)
	static class ReportPopup* createReportPopup(const GJComment& comment);

	GJComment comment;   // a copy (+0x3e8 holds the retained GJComment)

private:
	void onCopy();     // 0xc28d0
	void onReport();   // 0xc2890
};
