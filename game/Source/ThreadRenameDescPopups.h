#pragma once

#include <functional>
#include <string>

#include "PopupLayer.h"

class GDTextInput;
class GDMenu;

// GD RenameThreadPopup (2.209 RVA 0xf8cc0): Save (FUN_1400f9280) with a blank value shows "Enter a name" and sends
// nothing; otherwise `onSave` receives the text (the request belongs to the thread manager).
class RenameThreadPopup : public PopupLayer
{
public:
	static RenameThreadPopup* create(const std::string& currentName, std::function<void(RenameThreadPopup*, const std::string&)> onSave);
	void close() override;

	// the popup is closed by the owner once the server accepted the rename (GD FUN_1400f9650)
	void finishRename();

private:
	bool initLayer(const std::string& currentName);
	void save();

	GDTextInput* _input = nullptr;
	std::function<void(RenameThreadPopup*, const std::string&)> _onSave;
	bool _closed = false;
};

// GD ThreadDescPopup (2.209 RVA 0xfb830). Not ported yet (TODO(decomp)): the multi-line wrapped display, the "Icon:"
// picker row and the Save button placement; the box is the single-line GDTextInput.
class ThreadDescPopup : public PopupLayer
{
public:
	static ThreadDescPopup* create(const std::string& currentDescription,
								   std::function<void(ThreadDescPopup*, const std::string&)> onSave);
	void close() override;

private:
	bool initLayer(const std::string& currentDescription);
	void save();

	GDTextInput* _input = nullptr;
	std::function<void(ThreadDescPopup*, const std::string&)> _onSave;
	bool _closed = false;
};
