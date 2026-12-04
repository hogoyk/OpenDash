#pragma once
#include <string>
#include <vector>

#include "PopupLayer.h"
#include "GJSocialManager.h"
#include "MenuItemToggler.h"

class GJUserScore;
class GDTextInput;
class GJAccountSettingsLayer;
class SocialLinksPopup;
class TextArea;
class LoadingCircle;

// The values GJAccountManager::updateAccountSettings posts (acc_sett: mS, frS, cS, gF, gO + the social links in GD
// key order 0..6: yt, twitter, twitch, instagram, tiktok, discord, custom)
struct AccountSettingsData
{
	int accountID = 0;  // GD GJAccountSettingsLayer +0x298 (the GJUserScore the values are written to)
	int mS = 0;         // direct messages: 0 All, 1 Friends, 2 Off   (GJUserScore _messageState, key 18)
	int frS = 0;        // friend requests: 0 On, 1 Off, 2 Messages   (GJUserScore _friendsState, key 19)
	int cS = 0;         // show comment history: 0 All, 1 Friends, 2 Me (GJUserScore _commentHistoryState, key 50)
	int gF = 0;         // group invites: 1 Friends, 2 Off           (GJUserScore _unk62, key 62)
	int gO = 0;         // group invites "All" flag: 1 = All         (GJUserScore _unk63, key 63)
	std::string yt, twitter, twitch, instagram, tiktok, discord, custom;
};

// GD 2.209 GJAccountSettingsLayer (init 0x399f10; menu at +0x228, main layer +0x248)
class GJAccountSettingsLayer : public PopupLayer
{
public:
	static GJAccountSettingsLayer* create(int accountID);
	bool init(int accountID);

	// GD onMessageSetting 0x39bee0 / onFriendRequests 0x39bf80 / onCommentSetting 0x39c020 / FUN_14039c0c0 (group)
	void onMessageSetting(MenuItemToggler* sender);
	void onFriendRequests(MenuItemToggler* sender);
	void onCommentSetting(MenuItemToggler* sender);
	void onGroupInvites(MenuItemToggler* sender);   // FUN_14039c0c0
	void onUpdate(ax::Node* sender);                // 0x39c340
	void onClose(ax::Node* sender);                 // 0x39c300
	void closeAccInputNodes();                      // 0x39c190: copies the link editor inputs into the values
	void onSocialLinks(ax::Node* sender);           // FUN_14039bbb0 -> the links editor (0x39c870)

	void onKeyBack() override { onClose(nullptr); }

	// GD updateScoreValues 0x39c530: writes the current values (and links) into the stored GJUserScore
	static void writeToUserInfo(const AccountSettingsData& data);
	const AccountSettingsData& settings() const { return _settings; }
	AccountSettingsData& settings() { return _settings; }

private:
	void buildSection(float labelY, const char* label, const char* helpTitle, const char* helpText, bool hasHelp);
	void applyGroupToggles();                        // FUN_14039c0c0 selection pass
	void setTogglesTo(std::vector<MenuItemToggler*>& toggles, int state);

	int _accountID = -1;
	AccountSettingsData _settings;
	bool _helpLayout = false;     // GD bVar11: help icons and the All toggles
	bool _locked = false;         // GD bVar6 (gvs 0218 / 0219 / 0243: settings locked, grey toggles)
	ax::Menu* _buttonMenu = nullptr;
	std::vector<MenuItemToggler*> _messageToggles;   // +0x2c8
	std::vector<MenuItemToggler*> _friendToggles;    // +0x2d0
	std::vector<MenuItemToggler*> _groupToggles;     // +0x2e0
	std::vector<MenuItemToggler*> _commentToggles;   // +0x2d8
	SocialLinksPopup* _linksPopup = nullptr;         // +0x2b0
	std::vector<GDTextInput*> _linkInputs;           // the editor rows (tag = link key 0..6)
};

// GD 2.209 UpdateAccountSettingsPopup (0x39d920 init): "Updating..." popup that posts the settings
class UpdateAccountSettingsPopup : public PopupLayer, public GJSocialManager::UpdateAccountSettingsDelegate
{
public:
	static UpdateAccountSettingsPopup* create(const AccountSettingsData& data);
	bool init(const AccountSettingsData& data);
	~UpdateAccountSettingsPopup() override;   // clears the GJSocialManager delegate if it is still this popup
	void setParentLayer(GJAccountSettingsLayer* parent) { _parent = parent; }

	void updateSettingsFinished() override;   // 0x39dfe0
	void updateSettingsFailed() override;     // 0x39e0d0
	void onClose(ax::Node* sender);           // 0x39e190

private:
	AccountSettingsData _data;
	GJAccountSettingsLayer* _parent = nullptr;
	bool _finished = false;
	LoadingCircle* _circle = nullptr;        // the LoadingCircle (+0x2b8)
	TextArea* _text = nullptr;               // TextArea (+0x2b0)
	ax::Menu* _menu = nullptr;               // +0x228
};

// GD 2.209 "Social Links" editor (FUN_14039c870, +0x298 parent layer, +0x2a0 input array)
class SocialLinksPopup : public PopupLayer
{
public:
	static SocialLinksPopup* create(GJAccountSettingsLayer* parent);
	bool init(GJAccountSettingsLayer* parent);
	void onClose(ax::Node* sender);           // FUN_14039d560 (0x39d560): discard
	void onOK(ax::Node* sender);              // FUN_14039d3b0 (0x39d3b0): write the inputs back, then close
	std::vector<GDTextInput*>& inputs() { return _inputs; }

private:
	GJAccountSettingsLayer* _parent = nullptr;
	std::vector<GDTextInput*> _inputs;
};
