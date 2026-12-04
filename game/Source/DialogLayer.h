#pragma once

#include <string>
#include <string_view>

#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"
#include "TextArea.h"

namespace ax
{
	class Label;
	class Sprite;
	class PointerEventListener;
	class KeyboardEventListener;
}

// GD 2.2091 DialogObject (DialogObject::create 0x174920, 0x88 bytes): one line of a DialogLayer.
class DialogObject : public ax::Object
{
public:
	// DialogObject::create(character, text, characterFrame, textScale, unskippable, nameColor)
	static DialogObject* create(std::string_view character, std::string_view text, int characterFrame = 0,
								float textScale = 1.f, bool unskippable = false,
								ax::Color32 nameColor = ax::Color32(255, 255, 255, 255));

	std::string _text;          // +0x38
	std::string _character;     // +0x58
	int _characterFrame = 0;    // +0x78 (dialogIcon_%03d.png, at most 56; 0 = no portrait)
	ax::Color32 _nameColor;     // +0x7c (ccColor3B)
	float _textScale = 1.f;     // +0x80
	bool _unskippable = false;  // +0x84 (a tap cannot cut its typewriter short)
};

class DialogLayer;

// GD DialogDelegate: DialogLayer::onClose calls m_delegate->dialogClosed(this)
class DialogDelegate
{
public:
	virtual ~DialogDelegate() = default;
	virtual void dialogClosed(DialogLayer*) {}
};

// GD 2.2091 DialogLayer (0x174ae0): the character dialog box over a 150-alpha black layer (touch priority -501,
// swallowed). A tap skips the typewriter, then shows the next object, then closes.
class DialogLayer : public ax::LayerColor, public TextAreaDelegate
{
public:
	// DialogLayer::createDialogLayer(object, objects, background): `objects` (when not empty) is shown one by one
	// instead of `object`
	static DialogLayer* createDialogLayer(DialogObject* object, const ax::Vector<DialogObject*>& objects, int background);
	static DialogLayer* create(DialogObject* object, int background)
	{
		return createDialogLayer(object, {}, background);
	}

	void displayNextObject();
	void displayDialogObject(DialogObject* object);
	void updateNavButtonFrame();
	void handleDialogTap();
	// DialogLayer::addToMainScene: the running scene, z max(1000, highest + 1)
	void addToMainScene();
	void onClose();
	void keyBackClicked() override { onClose(); }
	void fadeInTextFinished(TextArea*) override;
	// DialogLayer::animateInRandomSide (0x175830)
	void animateInRandomSide();
	// GD's unnamed 0x175a20: 1 scale in, 2 from the left, 3 from the right, 4 from the top, 5 in place
	void animateIn(int type);

	ax::Layer* getMainLayer() const { return _mainLayer; }

	DialogDelegate* _delegate = nullptr;   // +0x270
	bool _handleTap = false;               // +0x278 (taps go through during the 0.2 s after animating in)
	bool _noRemove = false;                // onClose keeps the layer

private:
	bool init(DialogObject* object, const ax::Vector<DialogObject*>& objects, int background);

	double _animateTime = 0.0;             // +0x228 (_ftime64 seconds, millisecond resolution)
	ax::Layer* _mainLayer = nullptr;       // +0x230
	ax::Label* _characterLabel = nullptr;  // +0x238
	TextArea* _textArea = nullptr;         // +0x240
	ax::Sprite* _characterSprite = nullptr;// +0x248
	ax::Vector<DialogObject*> _objects;    // +0x250
	bool _hasObjects = false;              // (+0x250 != null)
	ax::Sprite* _navSprite = nullptr;      // +0x260
	bool _animating = false;               // +0x268
	bool _unskippable = false;             // +0x269
	intptr_t _touchID = -1;                // CCTouchDelegate +0x118
	ax::PointerEventListener* _touchListener = nullptr;
	ax::KeyboardEventListener* _keyListener = nullptr;
};
