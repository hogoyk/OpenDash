#pragma once

// GD 2.2091 SecretLayer: "The Vault", behind the lock in the Settings drop-down (OptionsLayer::onSecretVault). The
// codes are checked in the client.

#include <string>
#include <vector>

#include "axmol/2d/Layer.h"

namespace ax
{
	class Label;
	class Scene;
}
class GDTextInput;
class MenuItemSpriteExtra;

class SecretLayer : public ax::Layer
{
public:
	// inlined in OptionsLayer::onSecretVault (0x4cbd30)
	static SecretLayer* create();
	static ax::Scene* scene();
	bool init() override;   // 0x572490

	// GameManager::reportAchievementWithID(id, 100, false) (0x2790e0): below 100% -> completedAchievement (0x278140: the
	// achievement's unlock goes into the unlock dict) and AchievementManager::reportAchievementWithID (0x3cff0: the
	// achievement at 100% + notifyAchievementWithID's bar). Shared by the secret rooms.
	static void reportAchievement(const std::string& id);

private:
	void onSubmit();                                  // 0x5738b0
	void textInputOpened();                           // 0x575410
	void textInputClosed();                           // 0x575570
	void updateSearchLabel(const std::string& text);  // 0x575650
	void updateMessageLabel(const std::string& text); // 0x575970
	std::string getMessage();                         // 0x575a00
	std::string getThreadMessage();                   // 0x575b80
	std::string getBasicMessage();                    // 0x576910
	void playCoinEffect();                            // 0x577520
	void onBack();                                    // 0x5779c0
	void keyBackClicked();                            // 0x577a60

	int _basicMessageIndex = -1;               // +0x1a8 m_basicMessageIndex
	int _selectedThread = 0;                   // +0x1ac m_selectedThread
	int _threadMessageIndex = 0;               // +0x1b0 m_threadMessageIndex
	int _basicMessageCount = 0;                // +0x1b4 m_basicMessageCount
	int _doomedIndex = 0;                      // +0x1b8 m_doomedIndex
	GDTextInput* _searchInput = nullptr;       // +0x1c0 m_searchInput
	ax::Label* _messageLabel = nullptr;        // +0x1c8 m_messageLabel
	MenuItemSpriteExtra* _submitButton = nullptr;   // +0x1d0 m_submitButton
	std::vector<int> _messageThreads;          // +0x1d8 m_messageThreads (CCDictionary of tagged nodes; its keys in order)
	int _threadTag = -1;                       // +0x1e0 m_threadTag
	bool _keypadEnabled = false;               // setKeypadEnabled
};
