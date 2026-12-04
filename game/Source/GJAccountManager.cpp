#include "GJAccountManager.h"

#include "GameToolbox/network.h"

GJAccountManager* GJAccountManager::sharedState()
{
	static GJAccountManager* s_manager = [] {
		auto manager = new GJAccountManager();
		manager->init();
		return manager;
	}();
	return s_manager;
}

int GJAccountManager::getAccountID() const { return GameToolbox::accountID(); }
int GJAccountManager::getUserID() const { return GameToolbox::accountUserID(); }
std::string GJAccountManager::getUsername() const { return GameToolbox::accountName(); }
std::string GJAccountManager::getGJP2() const { return GameToolbox::accountGJP2(); }

std::string GJAccountManager::getShaPassword(const std::string& password) const
{
	return GameToolbox::makeGJP2(password);
}

void GJAccountManager::linkToAccount(const std::string& username, const std::string& gjp2, int accountID, int userID)
{
	GameToolbox::setAccount(accountID, userID, username, gjp2);
}

void GJAccountManager::unlinkFromAccount()
{
	GameToolbox::setAccount(0, 0, "", "");
}
