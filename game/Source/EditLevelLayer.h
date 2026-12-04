#pragma once
// GD's EditLevelLayer (2.2091 init 0x1784a0): a created level's page - name / description, Edit / Play / Share, the
// side columns, length / song / status and version / ID along the bottom.
#include <string>
#include "axmol/2d/Layer.h"
#include "EmotePickerPopup.h"

class GJGameLevel;
class GDTextInput;
class MenuItemSpriteExtra;
namespace ax { class Label; class Scene; }

class EditLevelLayer : public ax::Layer, public EmotePickerDelegate
{
public:
	static ax::Scene* scene(GJGameLevel* level);
	static EditLevelLayer* create(GJGameLevel* level);
	bool init(GJGameLevel* level);

	// EditLevelLayer::setupLevelInfo (0x179dc0): length / song / status row, "Version: %i", "ID: %i"
	void setupLevelInfo();
	// EditLevelLayer::verifyLevelName (0x17cfa0): an empty name -> the temp name / "Unknown"; a changed name resets
	// m_levelRev (k46), then a level sharing it gets the highest Rev + 1
	void verifyLevelName();
	// EditLevelLayer::closeTextInputs (0x17a630)
	void closeTextInputs();
	// EditLevelLayer::textInputClosed (0x17a690): tag 1 the name, tag 2 the description (base64URLEncode -> k3)
	void textInputClosed(GDTextInput* input);

	void onEdit();      // 0x17b800
	void onPlay();      // 0x17b0f0 -> playStep2 0x17b440 -> onUpdateDescription 0x17b520
	void onShare();                 // 0x17b9b0 (no upload in OpenDash: the empty / unnamed checks, then a notice)
	void confirmDelete();           // 0x17c070 (alert 4)
	void confirmClone();            // 0x17c780 (alert 7)
	void confirmMoveToTop();        // 0x17c8a0 (alert 8)
	void confirmMoveToBottom();     // 0x17c9d0 (alert 12)
	void onSetFolder();             // 0x17cb00 -> setIDPopupClosed 0x17cb90
	void onExport();                // 0x17cc10
	void onBack();      // 0x17cdf0
	void onEmote();                 // 0x17b6c0: the description's emote picker

	void emotePicked(EmotePickerPopup* picker, const EmoteInfo* info) override {}
	void emotePickerClosed(EmotePickerPopup* picker) override;

	GJGameLevel* _level = nullptr;   // +0x1d8
	std::string _originalName;       // +0x1f8 (the name on entry: verifyLevelName's "changed")
	GDTextInput* _nameInput = nullptr;
	GDTextInput* _descInput = nullptr;
	ax::Label* _folderLabel = nullptr;   // +0x1e8
	MenuItemSpriteExtra* _emoteItem = nullptr;   // +0x228
	EmotePickerPopup* _picker = nullptr;
	bool _leaving = false;           // +0x1f0 (onPlay / onEdit / clone ran: no second one)

};
