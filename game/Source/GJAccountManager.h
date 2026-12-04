#pragma once

#include <string>

#include "axmol/scene/Node.h"

// GD GJAccountManager (2.2081 sharedState 0x1fffd0): the logged-in GD account, a view over the GameManager save
// (GameToolbox/network.cpp). The login / register / backup / sync requests live in AccountLoginLayer.
class GJAccountManager : public ax::Node
{
public:
	static GJAccountManager* sharedState();

	int getAccountID() const;
	int getUserID() const;
	std::string getUsername() const;
	std::string getGJP2() const;

	// GJAccountManager::getShaPassword (0x204060): sha1(password + "mI29fmAnxgTs") = GJP2
	std::string getShaPassword(const std::string& password) const;
	// GJAccountManager::linkToAccount (0x2038a0): the account becomes the logged-in one (and GameManager's player name)
	void linkToAccount(const std::string& username, const std::string& gjp2, int accountID, int userID);
	// GJAccountManager::unlinkFromAccount: logged out
	void unlinkFromAccount();

};
