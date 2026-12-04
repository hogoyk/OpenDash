#pragma once

#include <functional>

#include "PopupLayer.h"
#include "GJMessageThread.h"

// GD ThreadRequestPopup (2.209 init RVA 0xfd8a0): "Message Request" / "Group Invite". Not ported: group icon sprite (FUN_14007ee30),
// the "Sent:" label's condition, the report flow (FUN_1400bf740), the Accept / Ignore requests (via setCallbacks).
class ThreadRequestPopup : public PopupLayer
{
public:
	// Message Request (groupInvite == false) or Group Invite, with no thread data (placeholder texts).
	static ThreadRequestPopup* create(bool groupInvite);
	// The thread record the request belongs to (DM request when thread.isDM, group invite otherwise).
	static ThreadRequestPopup* create(const GJMessageThread& thread);

	// onAccept / onIgnore run after the popup closes (GD FUN_1400f82b0 / FUN_1400f8490 are the server calls).
	void setCallbacks(std::function<void()> onAccept, std::function<void()> onIgnore);
	void close() override;

private:
	bool initLayer(const GJMessageThread& thread);
	bool _closed = false;
	GJMessageThread _thread;
	std::function<void()> _onAccept;
	std::function<void()> _onIgnore;
};
