#pragma once

#include <string>
#include "axmol/ui/Widget.h"
#include "GameLevelManager.h"

class GJGameLevel;
namespace ax
{
	class Label;
	class LayerColor;
	class Sprite;
}

// CommentCell (2.209 0x150890-0x1539e0): one comment row of a comments list. Cell types: 7 = 80 px, 8 / 9 = 36 px
// (small); the owner passes `small`. Account posts (profile wall) hide the user name and delete with cType 1.
class CommentCell : public ax::ui::Widget
{
public:
	// GD: the comment's list (level comments / account posts). `isAccountPost` = the cell sits on a profile wall
	// (GD param_1+0x20: deletes with cType 1 and the profile's accountID).
	struct Options
	{
		GJGameLevel* level = nullptr;   // the level the comments belong to (null on profiles)
		bool small = false;             // 36 px cell (GD +0x25a)
		bool isAccountPost = false;     // profile wall post (GD +0x20 / name hidden)
		int ownerAccountID = 0;         // the profile's accountID for account posts
		int row = 0;                    // zebra row (GD background colour)
	};

	static float cellHeight(bool small) { return small ? 36.f : 80.f; }
	// GJCommentListLayer::create(list, title, colour, w, h): the framed list area of comment / post lists
	static ax::LayerColor* createListLayer(ax::Node* list, ax::Color32 color, float w, float h);
	static ax::LayerColor* createListLayer(ax::Node* list, ax::Color32 color, float w, float h, bool blue);
	static CommentCell* create(const GJComment& comment, const Options& options, float width = 352.f);
	bool init(const GJComment& comment, const Options& options, float width);

	// GD CommentCell::loadFromComment (2.2081 0xb5c00): the row is built from the comment (init calls it once; a
	// mod hooks it); the comment is copied into the cell and the row's children are rebuilt
	void loadFromComment(GJComment* comment);

	// GD CommentCell::updateLabelValues (0x1535a0): the likes text and the likes / dislikes icon by the sign
	void updateLabelValues();
	// GD CommentCell::likedItem (0x153560): after a like POST, the stored count is updated and the labels redrawn
	void likedItem(bool like);
	// GD CommentCell::onViewProfile (0x1537a0): ProfilePage::create(accountID, false)->show()
	void onViewProfile();
	// GD CommentCell::onConfirmDelete (0x153660): the "Delete Comment" alert; "Delete" calls deleteComment
	void onConfirmDelete();
	// the options button: CommentOptionsPopup (share / report agent)
	void onOptions();
	void onUnhide(ax::Object* sender = nullptr);   // CommentCell::onUnhide (2.2081 0xb8310)
	void buildText(float w, float h); // loadFromComment's text block (2.209 0x1516d5..0x15216a)

	const GJComment& comment() const { return _comment; }
	bool isDeleted() const { return _deleted; }

private:
	void buildLayout(float width);
	void setLikeCount(int likes);

	GJComment _comment;
	Options _options;
	bool _deleted = false;
	ax::Node* _layer = nullptr;
	ax::Label* _likeLabel = nullptr;
	ax::Sprite* _likeIcon = nullptr;
	ax::Label* _ageLabel = nullptr;
	float _width = 352.f;
	float _height = 80.f;

};
