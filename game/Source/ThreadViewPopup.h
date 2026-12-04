#pragma once
#include <map>
#include "GJUserScore.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "GJMessageThread.h"
#include "GJThreadManager.h"
#include "PopupLayer.h"

namespace ax
{
	class Label;
	class Menu;
	class Node;
	namespace ui
	{
		class ScrollView;
	}
}
class GDTextInput;
class ButtonSprite;
namespace ax
{
	class MenuItem;
}

// GD ThreadViewPopup (2.209 RVA 0xd83f0-0xe4550): the chat view of one thread (DM or group chat). GD field offsets are
// noted on the members below.
class ThreadViewPopup : public PopupLayer
{
public:
	void openShare();   // the + button (LevelPickerPopup)
	// GD FUN_1400d82f0 (RVA 0xd82f0): create + autorelease. Returns nullptr on init failure.
	static ThreadViewPopup* create(GJMessageThread* thread);
	// GD FUN_1400d8360 (RVA 0xd8360): the moderator view (`token` = GD +0x310).
	static ThreadViewPopup* createModerator(GJMessageThread* thread, int64_t token);

	void close() override;
	~ThreadViewPopup() override;

	// GD ThreadViewPopup::send (FUN_1400dcaa0): trims the input, validates, sends (threadSend) and appends the
	// optimistic message. Also exposed for the smoke tests.
	void sendFromInput();

	// Shared-link text (GD FUN_1400e32d0 / FUN_1400e4250): "l_<id>" / "li_<id>" tokens in a message.
	struct SharedLink
	{
		bool isList = false;
		int64_t id = 0;
	};
	static bool parseSharedLink(const std::string& text, SharedLink& out);

	// Delegate subobject (GD +0x2a0): forwards GJThreadManager responses to the popup.
	class Delegate;

	// Internal helpers (ThreadViewPopup.cpp / ThreadViewRows.cpp).
	void onMessagesFinished(int threadID, const std::vector<GJThreadMessage>& msgs, bool hasMore, const std::string& error);
	void onSendFinished(int threadID, const std::string& error);
	void onSearchFinished(int threadID, const std::vector<GJThreadMessage>& msgs, bool hasMore, const std::string& error);
	void onUpdateFinished(int threadID, int mode, const std::string& error);
	void onMembersFinished(int threadID, const std::vector<int>& accountIDs, const std::string& error);
	void onThreadsChanged();

	// Message list (GD FUN_1400dfc30 row builder + FUN_1400e0730 cell builder), ThreadViewRows.cpp.
	void rebuildRows();
	void clearRows();

	const GJMessageThread& thread() const { return _thread; }
	bool isModeratorView() const { return _moderator; }
	int64_t moderatorToken() const { return _modToken; }

private:
	bool initLayer(GJMessageThread* thread, bool moderator, int64_t token);
	void buildFrame();
	void buildHeader();
	void buildInput();
	void buildStateLabels();
	void updateInputState();    // GD FUN_1400d9d80
	void updateRequestLabel();  // GD FUN_1400d9ce0
	void requestLoad(int64_t beforeID, int64_t afterID, int64_t aroundID);  // GD FUN_1400d9710
	void pollUpdate();          // GD FUN_1400da570 (threadViewUpdate, 5 s cooldown)
	void searchMessages();      // GD FUN_1400da740
	void openOptions();         // GD FUN_1400db690 -> FUN_1400f31e0 (ThreadOptionsPopup)
	void openSearch();          // GD FUN_1400db8d0 -> ThreadSearchPopup
	void openDescription();     // GD FUN_1400dbfc0 -> ThreadDescPopup
	void openMembers();         // GD FUN_1400e2480 member header -> MemberListPopup
	void insertShareToken(const std::string& token);   // FUN_1400dbc10
	void toggleMute();          // GD FUN_1400dc220
	void applyThreadOption(int action);
	void showFailure(const std::string& error);  // GD FUN_1400df040
	void scrollToBottom();
	void refreshEmpty();        // GD FUN_1400e1c30
	std::string ownName() const;

	GJMessageThread _thread;                 // GD +0x2e8 (copied)
	std::vector<GJThreadMessage> _messages;  // GD +0x2f0 (sorted by id)
public:
	// GD FUN_1400e41a0: the member (GJUserScore: name + icon) of an accountID, from getThreadMembers
	std::map<int, GJUserScore> _memberInfo;
private:
	std::vector<GJThreadMessage> _pendingLocal; // optimistic messages still in flight (GD +0x410)
	bool _moderator = false;                 // GD +0x30f
	int64_t _modToken = 0;                   // GD +0x310
	bool _hasOlder = false;                  // GD +0x1b8-ish: "Load earlier" shown
	bool _hasNewer = false;                  // "Load newer" shown
	bool _searchMode = false;                // GD +0x1b8 (More results)
	bool _loading = false;                   // GD +0x4a0 request in flight
	bool _sending = false;                   // GD +0x410-state (send in flight)
	bool _muted = false;                     // GD +0xf4 (the "mute" bit)
	int64_t _sendToken = 0;                  // GD +0x3c0
	std::string _lastSentText;               // GD +0x3c8
	double _lastPoll = -1.0e9;               // poll cooldown timestamp (seconds)

	std::shared_ptr<bool> _alive;
	Delegate* _delegate = nullptr;

	ax::Node* _layer = nullptr;              // GD +0x248 content layer
	ax::Menu* _menu = nullptr;               // GD +0x228
	ax::ui::ScrollView* _list = nullptr;
	ax::Node* _listContent = nullptr;
	ax::Label* _title = nullptr;             // GD +0x370
	ax::Label* _requestLabel = nullptr;      // GD +0x358
	ax::Label* _statusLabel = nullptr;       // GD +0x318
	ax::Label* _emptyLabel = nullptr;        // GD +0x350
	ax::Label* _memberCount = nullptr;       // GD +0x360
	ax::Node* _memberHeader = nullptr;       // GD member header button
	ax::Node* _alertButton = nullptr;        // GD +0x320 InfoAlertButton (status)
	GDTextInput* _input = nullptr;           // GD +0x398
	ButtonSprite* _sendSprite = nullptr;     // GD +0x388 (ButtonSprite behind the send item)
	ax::MenuItem* _sendItem = nullptr;       // GD +0x388 menu item
	float _width = 0.f;                      // message area width (GD +0x340)
	float _height = 0.f;                     // message area height (GD +0x344)
};

// Message options popup (GD ThreadMessageOptionsPopup, RVA 0xe4550-0xe5130): Copy / Report / Delete.
// Delete confirms with "Delete Message" (GD FUN_1400e4bc0). Callbacks run after the user picks an action.
enum class ThreadMessageAction
{
	Copy,
	Report,
	Delete,
};

class ThreadMessageOptionsPopup : public PopupLayer
{
public:
	static ThreadMessageOptionsPopup* create(const GJThreadMessage& message, bool isMine, bool moderator,
											 std::function<void(ThreadMessageAction)> onAction);
	void close() override;

private:
	bool initLayer(const GJThreadMessage& message, bool isMine, bool moderator,
				   std::function<void(ThreadMessageAction)> onAction);
	std::shared_ptr<bool> _alive;
};

// Level / list picker for sharing into a thread (GD LevelPickerPopup, RVA 0xe7da0-0xeab00).
// `onPick` gets the chosen level/list id and whether it is a list ("Use ID" for a typed id).
class LevelPickerPopup : public PopupLayer
{
public:
	enum class Mode
	{
		Level,
		List,
	};
	using PickFn = std::function<void(LevelPickerPopup*, Mode mode, int64_t id)>;

	static LevelPickerPopup* create(Mode mode, PickFn onPick);
	void close() override;

private:
	friend struct LevelPickerState;
	bool initLayer(Mode mode, PickFn onPick);
	std::shared_ptr<bool> _alive;
	std::shared_ptr<struct LevelPickerState> _state;   // the popup's GD fields (+0x298.. +0x440), defined in LevelPickerPopup.cpp
};
