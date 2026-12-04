#pragma once

#include <string>

#include "PopupLayer.h"
#include "GameLevelManager.h"

class GJGameLevel;
class LoadingCircle;
class MenuItemSpriteExtra;

namespace ax
{
	class Label;
	class LayerColor;
}

// GD InfoLayer (init gd-ida-decomp.cpp:376703): the level's "i" popup - description, version / id,
// and the comments browser (getGJComments21.php) with recent/liked sorting, extended and compact modes.
class InfoLayer : public PopupLayer, public GameLevelManager::CommentDelegate, public GameLevelManager::CommentUploadDelegate
{
public:
	static InfoLayer* create(GJGameLevel* level);
	~InfoLayer() override;
	void close() override;

	void loadCommentsFinished(const GameLevelManager::CommentResult& result, const std::string& key) override;
	void loadCommentsFailed(const std::string& key) override;

	// InfoLayer::onLevelInfo (:375284): the "Level Info" alert (uploaded / updated / stars requested / original)
	static void showLevelInfo(GJGameLevel* level);

private:
	bool init(GJGameLevel* level);
	void setupCommentsBrowser(const std::vector<GJComment>* comments);
	void loadPage(int page, bool force);
	void setupPageInfo(const GameLevelManager::PageInfo& info);
	void updateCommentModeButtons();
	void reloadWindow();
	bool isExtended() const;
	bool commentsDisabled() const;   // 2.209 FUN_1403cd370 (parental gv 0218 / 0219 / 0075)
	bool isSmall() const;

	GJGameLevel* _level = nullptr;
	void onComment();   // 2.209 0x3cdcc0
	// CommentUploadDelegate (2.209 commentUploadFinished 0x3cf880 / commentUploadFailed 0x3cf940)
	void commentUploadFinished(int id) override;
	void commentUploadFailed(int id, GameLevelManager::CommentError error) override;
	void commentDeleteFailed(int id, int page) override {}
	ax::LayerColor* _list = nullptr;
	LoadingCircle* _loading = nullptr;
	MenuItemSpriteExtra* _prevBtn = nullptr;
	MenuItemSpriteExtra* _nextBtn = nullptr;
	MenuItemSpriteExtra* _loadBtn = nullptr;
	MenuItemSpriteExtra* _likesBtn = nullptr;
	MenuItemSpriteExtra* _timeBtn = nullptr;
	ax::Label* _pageLabel = nullptr;
	ax::Label* _noComments = nullptr;
	std::string _key;
	int _page = 0;
	int _total = 0, _offset = 0, _count = 0;
};
