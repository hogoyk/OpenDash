#include "AccountLoginLayer.h"
#include "GameToolbox/cloudsave.h"
#include <chrono>

#include <fmt/format.h>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GDTextInput.h"
#include "GameManager.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/platform/Application.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"

USING_NS_AX;

AccountLoginLayer* AccountLoginLayer::create(const std::string& username, std::function<void()> onLoggedIn)
{
	auto ret = new (std::nothrow) AccountLoginLayer();
	if (ret && ret->init() && ret->initLayer(username))
	{
		ret->_onLoggedIn = onLoggedIn;
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

AccountLoginLayer::~AccountLoginLayer()
{
	if (_alive) *_alive = false;
}

bool AccountLoginLayer::initLayer(const std::string& username)
{
	_alive = std::make_shared<bool>(true);
	const Size win = Director::getInstance()->getCanvasSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setOpacity(255);
	panel->setContentSize({400.f, 300.f});
	_mainLayer->addChild(panel, -1);
	panel->setPosition({cx, cy});

	auto title = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "Login");
	title->setPosition({cx, cy + 150.f - 16.f});
	_mainLayer->addChild(title);
	title->setScale(0.6f);

	_menu = GDMenu::create();
	_menu->setPosition(Vec2::zero);
	_mainLayer->addChild(_menu, 10);
	auto cancel = OnlineUI::item(ButtonSprite::create("Cancel"), [this](Node*) { close(); });
	_menu->addChild(cancel);
	auto login = OnlineUI::item(ButtonSprite::create("Login"), [this](Node*) { onSubmit(); });
	_menu->addChild(login);
	OnlineUI::alignItemsHorisontally({cancel, login}, 15.f, {cx, cy - 128.f});

	// createTextBackground / createTextLabel / createTextInput (:412563-412657)
	auto field = [&](Vec2 pos, const char* labelText, const char* placeholder, Label** outLabel) {
		auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"), Rect(0, 0, 40, 40));
		bg->setContentSize({300.f, 30.f});
		_mainLayer->addChild(bg, 1);
		bg->setOpacity(100);
		bg->setPosition(pos);
		auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), labelText);
		label->setAnchorPoint({0.f, 0.f});
		label->setPosition(pos + Vec2(-150.f, 15.f + 1.f));
		label->setScale(0.4f);
		_mainLayer->addChild(label);
		*outLabel = label;
		auto input = GDTextInput::create(300.f, 40.f, placeholder, "bigFont.fnt");
		_mainLayer->addChild(input, 20);
		input->setMaxLabelScale(0.8f);
		input->setPosition(pos);
		input->setLabelPlaceholderColor({120, 170, 240, 255});
		input->setLabelPlaceholderScale(0.5f);
		return input;
	};
	_user = field({cx, cy + 80.f}, "Username:", "Username", &_userLabel);
	_user->setAllowedChars(" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
	_user->setCharLimit(16);
	if (!username.empty()) _user->setString(username);
	_pass = field({cx, cy + 30.f}, "Password:", "Password", &_passLabel);
	// 2.209 init (0x90990): the password filter is cleared (any character) and the limit is 64; onSubmit rejects
	// anything outside printable ASCII instead
	_pass->setAllowedChars("");
	_pass->setCharLimit(64);
	_pass->setPasswordMode(true);
	_pass->setMaxLabelScale(1.f);
	// textInputClosed (2.209 0x91fc0): reset only that field's label (resetLabel by tag), then the length check
	auto checkLen = [this](GDTextInput* in) {
		Label* label = in == _user ? _userLabel : _passLabel;
		label->setString(in == _user ? "Username:" : "Password:");
		label->setColor({255, 255, 255});
		if (in == _user && in->getString().size() <= 2) updateLabel(-9);
		if (in == _pass && in->getString().size() <= 5) updateLabel(-8);
	};
	_user->onClosed = checkLen;
	_pass->onClosed = checkLen;

	// ButtonSprite::init(text, 120, 0, 0.8, absolute = true, goldFont, GJ_button_05, 25) (2.209 0x91098 / 0x9113b)
	auto forgot = [&](const char* text, const char* url) {
		auto spr = ButtonSprite::create(text, 120, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"),
										GameToolbox::getTextureString("GJ_button_05.png"), 25.f);
		std::string u = url;
		auto item = OnlineUI::item(spr, [u](Node*) { Application::getInstance()->openURL(u); });
		_menu->addChild(item);
		return item;
	};
	auto fu = forgot("Forgot Username", "https://www.boomlings.com/database/accounts/lostusername.php");
	auto fp = forgot("Forgot Password", "https://www.boomlings.com/database/accounts/lostpassword.php");
	// alignItemsVertically (:412878-412884): spacing 15 around (cx, cy - 45), first on top
	const float h1 = fp->getContentSize().height, h2 = fu->getContentSize().height;
	const float total = h1 + h2 + 15.f;
	// the array is [Forgot Password, Forgot Username] and GameToolbox::alignItemsVertically stacks from the bottom
	// up (2.206 :42155), so Forgot Password is the lower one
	fp->setPosition({cx, cy - 45.f - total * 0.5f + h1 * 0.5f});
	fu->setPosition({cx, cy - 45.f + total * 0.5f - h2 * 0.5f});

	_loading = LoadingCircle::create();
	_mainLayer->addChild(_loading, 100);
	_loading->setVisible(false);
	return true;
}

void AccountLoginLayer::smokeSetPassword(const std::string& p)
{
	_pass->setString(p);
}

void AccountLoginLayer::resetLabels()
{
	_userLabel->setString("Username:");
	_passLabel->setString("Password:");
	_userLabel->setColor({255, 255, 255});
	_passLabel->setColor({255, 255, 255});
}

// updateLabel (2.209 0x91890): the message goes on the username or password label, which turns red (255,0,0)
void AccountLoginLayer::updateLabel(int code)
{
	const Color32 red(255, 0, 0, 255);
	switch (code)
	{
	case -14:
		_passLabel->setString("Password contains invalid characters");
		_passLabel->setColor(red);
		return;
	case -12:
		_userLabel->setString("Account has been disabled");
		_userLabel->setColor(red);
		_passLabel->setString("Contact RobTop Support for more info");
		_passLabel->setColor(red);
		return;
	case -8:
		_passLabel->setString("Too short. Minimum 6 characters");
		_passLabel->setColor(red);
		return;
	case -13: _userLabel->setString("Already linked to different Steam account"); break;
	case -10: _userLabel->setString("Already linked to different account"); break;
	case -9: _userLabel->setString("Too short. Minimum 3 characters"); break;
	default: _userLabel->setString("Login failed"); break;
	}
	_userLabel->setColor(red);
}

void AccountLoginLayer::toggleUI(bool on)
{
	_menu->setEnabled(on);
	_loading->setVisible(!on);
}

// onSubmit (:413352-413406) + loginAccountFinished / Failed (:413442-413511)
void AccountLoginLayer::onSubmit()
{
	resetLabels();
	_user->detach();
	_pass->detach();
	const std::string user = _user->getString(), pass = _pass->getString();
	if (user.size() < 3) { updateLabel(-9); return; }
	if (pass.size() < 6) { updateLabel(-8); return; }
	// 2.209 onSubmit: every password byte must be printable ASCII (0x20..0x7e)
	for (unsigned char ch : pass)
		if (ch < 0x20 || ch > 0x7e) { updateLabel(-14); return; }
	const std::string gjp2 = GameToolbox::makeGJP2(pass);
	GameToolbox::getBasePostString();   // makes sure the udid exists
	const std::string udid = GameManager::getInstance()->get<std::string>("udid");
	const std::string post = fmt::format("udid={}&userName={}&gjp2={}&secret=Wmfv3899gc9", udid, ax::utils::urlEncode(user), gjp2);
	toggleUI(false);
	auto alive = _alive;
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/accounts/loginGJAccount.php", post, ax::network::HttpRequest::Type::POST,
		[this, alive, user, gjp2](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!*alive)
				return;
			toggleUI(true);
			std::string body;
			if (response)
			{
				auto buf = response->getResponseData();
				body.assign(buf->begin(), buf->end());
			}
			const size_t comma = body.find(',');
			if (comma == std::string::npos)
			{
				updateLabel(GameToolbox::stoi(body));
				return;
			}
			const int accountID = GameToolbox::stoi(body.substr(0, comma));
			const int userID = GameToolbox::stoi(body.substr(comma + 1));
			GameToolbox::setAccount(accountID, userID, user, gjp2);
			auto alert = AlertLayer::create("Login Success",
				fmt::format("Thank you for logging in.\nYou have now linked your account:\n<cg>{}</c>", user), "OK", 320.f, nullptr);
			alert->setBtn1Callback([this, alert](Node*) {
				alert->close();
				close();
			});
			alert->show();
			if (_onLoggedIn) _onLoggedIn();
		});
}

void AccountLoginLayer::close()
{
	if (_alive) *_alive = false;
	_user->detach();
	_pass->detach();
	PopupLayer::close();
}

// -------------------------------------------------------------------------------------------------

AccountLayer* AccountLayer::create()
{
	auto ret = new (std::nothrow) AccountLayer();
	if (ret && ret->init(nullptr, "Account"))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// customSetup (:409331-409551)
void AccountLayer::customSetup()
{
	const Size win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;

	_status = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "");
	_status->setScale(0.8f);
	_dropLayer->addChild(_status, 5);
	_status->setPosition({cx, cy + 87.f});
	_detail = TextArea::create(" ", "bigFont.fnt", 1.f, 1000.f, {0.5f, 1.f}, 36.f);
	_detail->setScale(0.4f);
	_dropLayer->addChild(_detail, 5);
	_detail->setPosition(_status->getPosition() + Vec2(0.f, -17.f));

	_alive = std::make_shared<bool>(true);
	auto menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	_dropLayer->addChild(menu, 5);
	_menu = menu;
	// LoadingCircle::create + show, hidden until a sync runs (customSetup :409536-409546)
	_loadingCircle = LoadingCircle::create();
	_dropLayer->addChild(_loadingCircle, 100);
	_loadingCircle->setPosition({cx, cy});
	_loadingCircle->setVisible(false);
	auto button = [&](const char* text, Vec2 pos, std::function<void(Node*)> cb) {
		auto item = OnlineUI::item(ButtonSprite::create(text, 160, 0, 1.f), cb);
		menu->addChild(item);
		item->setPosition(pos);
		return item;
	};
	const Vec2 base{cx, cy + 30.f};
	_login = button("Log in", base, [this](Node*) {
		AccountLoginLayer::create(GameToolbox::accountName(), [this]() { updatePage(); })->show();
	});
	_register = button("Register", base + Vec2(0.f, -90.f), [](Node*) {
		Application::getInstance()->openURL("https://www.boomlings.com/database/accounts/accountManagement.php");
	});
	// "Save" = GD onBackup (:408872), deliberately NOT ported: OpenDash never uploads anything to the account.
	_save = button("Save", base, [](Node*) {});
	_load = button("Load", base + Vec2(0.f, -45.f), [this](Node*) { onSync(); });
	_help = button("Help", base + Vec2(0.f, -45.f), [](Node*) {
		auto alert = AlertLayer::create("Help", "Open the account help page?", "Cancel", "Yes", 300.f, nullptr, nullptr);
		alert->setBtn2Callback([alert](Node*) {
			alert->close();
			Application::getInstance()->openURL("https://www.boomlings.com/database/accounts/accountManagement.php");
		});
		alert->show();
	});
	_more = button("More", base + Vec2(0.f, -90.f), [this](Node*) {
		// AccountHelpLayer's "Refresh Login" / unlink, in short: log out
		auto alert = AlertLayer::create("Account", "Do you want to <cr>log out</c> of this account?", "Cancel", "Log out", 300.f, nullptr, nullptr);
		alert->setBtn2Callback([this, alert](Node*) {
			alert->close();
			GameToolbox::setAccount(0, 0, "", "");
			updatePage();
		});
		alert->show();
	});
	updatePage();
}

// updatePage (:409192-409315): "linked" = an account id AND a stored password/gjp2 (GJAccountManager +284). An
// account whose credential was dropped (sync answered -2) shows "Login required" and offers Log in again.
void AccountLayer::updatePage()
{
	const bool hasAccount = GameToolbox::accountID() > 0;
	const bool linked = hasAccount && !GameToolbox::accountGJP2().empty();
	_detail->setString(" ");
	if (linked)
		_status->setString(fmt::format("Linked to account: {}", GameToolbox::accountName()));
	else if (!hasAccount)
	{
		_status->setString("Not logged in");
		_detail->setString("Create an account to back up\nand load your data from the cloud");
	}
	else
	{
		_status->setString(fmt::format("Linked to account: {}", GameToolbox::accountName()));
		_detail->setString("Login required");
	}
	_detail->colorAllCharactersTo({255, 255, 255, 255});
	_login->setVisible(!linked);
	_register->setVisible(!hasAccount);
	_save->setVisible(linked);
	_load->setVisible(linked);
	_help->setVisible(!linked);
	_more->setVisible(hasAccount);
}

// ---- Load (GD "sync"): AccountLayer::onSync / doSync, GJAccountManager::getAccountSyncURL / syncAccount /
// onSyncAccountCompleted (gd-ida-decomp.cpp:406945-408106). Download only - nothing is ever uploaded.

namespace
{
	// GameLevelManager::makeTimeStamp / getTimeLeft("sync_account", 30): one sync per 30 s
	std::chrono::steady_clock::time_point s_syncStamp{};
	bool s_syncStamped = false;
	bool s_syncActive = false;   // isDLActive("surl_account" / "sync_account")

	int syncTimeLeft()
	{
		if (!s_syncStamped) return 0;
		const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_syncStamp).count();
		return el >= 30.0 ? 0 : static_cast<int>(30.0 - el);
	}

	std::string responseBody(ax::network::HttpResponse* r)
	{
		std::string b;
		if (r && r->getResponseData())
			b.assign(r->getResponseData()->begin(), r->getResponseData()->end());
		return b;
	}
}

// onSync (:408816-408870)
void AccountLayer::onSync()
{
	const int left = syncTimeLeft();
	if (left >= 1 && left <= 30)
	{
		AlertLayer::create("Too fast",
			fmt::format("Please wait {} seconds before attempting to sync your account again.", left), "OK", 300.f, nullptr)->show();
		return;
	}
	auto alert = AlertLayer::create("Load Data",
		"Do you want to <cg>download</c> your account data from the <cl>cloud</c>?\n"
		"<cy>This will merge current data with the saved data.</c>",
		"Cancel", "Load", 300.f, nullptr, nullptr);
	auto alive = _alive;
	alert->setBtn2Callback([this, alive, alert](Node*) {
		alert->close();
		if (*alive) doSync();
	});
	alert->show();
}

void AccountLayer::showLoadingUI()
{
	_menu->setEnabled(false);
	_loadingCircle->setVisible(true);
}

void AccountLayer::hideLoadingUI()
{
	_menu->setEnabled(true);
	_loadingCircle->setVisible(false);
}

// doSync (:409674) -> getAccountSyncURL (:407934) -> onGetAccountSyncURLCompleted (:408051) -> syncAccount (:407995)
// -> onSyncAccountCompleted (:406945)
void AccountLayer::doSync()
{
	updatePage();
	if (s_syncActive)
	{
		syncAccountFailed(-1, 0);
		return;
	}
	s_syncActive = true;
	showLoadingUI();
	auto alive = _alive;
	const std::string post = fmt::format("accountID={}&type=2&secret=Wmfd2893gb7", GameToolbox::accountID());
	GameToolbox::executeHttpRequest("https://www.boomlings.com/database/getAccountURL.php", post, ax::network::HttpRequest::Type::POST,
		[this, alive](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			std::string server = responseBody(response);
			if (!response || response->getResponseCode() != 200 || server.empty() || server == "-1")
			{
				s_syncActive = false;
				if (*alive) syncAccountFailed(-1, 0);
				return;
			}
			// OpenDash: the account credential below must never travel unencrypted - an http:// server answer is
			// upgraded to https, anything else is refused (GD would use the answer as-is)
			if (server.rfind("http://", 0) == 0) server = "https://" + server.substr(7);
			if (server.rfind("https://", 0) != 0)
			{
				s_syncActive = false;
				if (*alive) syncAccountFailed(-1, 0);
				return;
			}
			const std::string url = server + "/database/accounts/syncGJAccountNew.php";
			const std::string post2 = GameToolbox::getBasePostString() + "&secret=Wmfv3899gc9";
			GameToolbox::executeHttpRequest(url, post2, ax::network::HttpRequest::Type::POST,
				[this, alive](ax::network::HttpClient*, ax::network::HttpResponse* r) {
					s_syncActive = false;
					const std::string body = responseBody(r);
					if (!r || r->getResponseCode() != 200 || body.empty() || body == "-1")
					{
						if (*alive) syncAccountFailed(-1, 0);
						return;
					}
					if (body == "-2")
					{
						// the server rejected the credential: GD forgets it (+284 / +320) -> "Login required"
						GameToolbox::setAccount(GameToolbox::accountID(), GameToolbox::accountUserID(), GameToolbox::accountName(), "");
						if (*alive) { updatePage(); syncAccountFailed(-2, 0); }
						return;
					}
					if (body.size() <= 9 && GameToolbox::stoi(body) < 0)
					{
						if (*alive) syncAccountFailed(-3, GameToolbox::stoi(body));
						return;
					}
					std::vector<std::string> parts;
					for (size_t start = 0;;)
					{
						const size_t semi = body.find(';', start);
						parts.push_back(body.substr(start, semi == std::string::npos ? std::string::npos : semi - start));
						if (semi == std::string::npos) break;
						start = semi + 1;
					}
					if (parts.size() <= 5)
					{
						if (*alive) syncAccountFailed(-1, 0);
						return;
					}
					s_syncStamp = std::chrono::steady_clock::now();   // makeTimeStamp("sync_account")
					s_syncStamped = true;
					const bool ok = GameToolbox::loadCloudGameManager(parts);
					if (!*alive) return;
					if (ok) syncAccountFinished();
					else syncAccountFailed(-1, 0);
				});
		});
}

// syncAccountFinished (:409952)
void AccountLayer::syncAccountFinished()
{
	hideLoadingUI();
	_detail->setString("Sync successful");
	_detail->colorAllCharactersTo({0, 255, 0, 255});
	AlertLayer::create("Load Data", "<cg>Saved data</c> has been <cy>downloaded</c>.", "OK", 300.f, nullptr)->show();
}

// syncAccountFailed (:410004): -3 = server error code, -2 = login failed, else generic; text orange-red
void AccountLayer::syncAccountFailed(int error, int code)
{
	hideLoadingUI();
	if (error == -3)
		_detail->setString(fmt::format("Sync failed. Error code: {}", code));
	else if (error == -2)
		_detail->setString("Login failed. Please login to verify your account.");
	else
		_detail->setString("Sync failed. Please try again later.");
	_detail->colorAllCharactersTo({255, 75, 0, 255});
}

#include "SmokeRegistry.h"
OD_SMOKE_UI(acc_login) { AccountLoginLayer::create(arg, nullptr)->show(); }
// password mask check: the password field with a typed value (in memory only)
OD_SMOKE_UI(acc_login_pw)
{
	auto layer = AccountLoginLayer::create("RobTop", nullptr);
	layer->show();
	layer->smokeSetPassword("hunter2!");
}
