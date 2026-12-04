#pragma once
#include <memory>
#include <string>
#include <vector>

#include "GJUserMessage.h"
#include "PopupLayer.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
}

class TextArea;
class LoadingCircle;

// GD GJMessagePopup (2.209 init 0x3a09d0): one legacy message with Reply / Remove / Block (Reply and Block for
// received ones); the body is downloaded (InboxNet::downloadUserMessage) unless already known.
class GJMessagePopup : public PopupLayer
{
public:
	static GJMessagePopup* create(const GJUserMessage& msg, bool sent);
	bool init(const GJUserMessage& msg, bool sent);
	~GJMessagePopup() override;

	void onClosePopup(ax::Node*);
	void onReply(ax::Node*);
	void onRemove(ax::Node*);
	void onBlock(ax::Node*);

	// loadFromGJMessage (2.209 0x3a1400): the body text and the Reply / Remove / Block row
	void loadFromGJMessage();

private:
	GJUserMessage _message;
	bool _sent = false;
	ax::Label* _title = nullptr;     // subject (bigFont, scale 0.6)
	ax::Label* _from = nullptr;      // "From: name" / "To: name" (goldFont, scale 0.6)
	ax::Label* _error = nullptr;     // "Something went wrong..." (hidden until a download fails)
	LoadingCircle* _loading = nullptr;
	TextArea* _body = nullptr;
	ax::Menu* _menu = nullptr;
	std::vector<ax::Node*> _buttons; // Reply / Remove / Block of the current loadFromGJMessage
	std::shared_ptr<bool> _alive;
};
