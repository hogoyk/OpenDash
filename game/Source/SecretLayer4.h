#pragma once

// GD 2.2091 SecretLayer4: the Chamber of Time, the Gatekeeper's room behind the secret door of the main levels' last
// page (LevelPage::onSecretDoor). The riddles' answers are checked in the client.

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

class SecretLayer4 : public ax::Layer
{
public:
	// inlined in LevelPage::onSecretDoor (0x446250)
	static SecretLayer4* create();
	static ax::Scene* scene();
	bool init() override;   // 0x585340

private:
	void onChest01(ax::Node* sender);                 // 0x5864b0
	void onSubmit();                                  // 0x586620
	void textInputOpened();                           // SecretLayer2::textInputOpened (shared code)
	void textInputClosed();                           // SecretLayer2::textInputClosed
	void updateSearchLabel(const std::string& text);  // SecretLayer2::updateSearchLabel
	void updateMessageLabel(const std::string& text); // SecretLayer2::updateMessageLabel (0x57cfb0)
	std::string getMessage();                         // 0x587ae0
	std::string getThreadMessage();                   // 0x587c50
	std::string getBasicMessage();                    // 0x588530
	std::string getErrorMessage();                    // SecretLayer2::getErrorMessage (0x57e3b0)
	void showFirstDialog();                           // 0x588070
	void onBack();                                    // 0x588d00
	void keyBackClicked();                            // 0x588dc0

	int _threadTag = -1;                       // +0x1b0 m_threadTag
	int _basicMessageIndex = -1;               // +0x1b4 m_basicMessageIndex
	int _selectedThread = 0;                   // +0x1b8 m_selectedThread
	int _threadMessageIndex = 0;               // +0x1bc m_threadMessageIndex
	int _basicMessageCount = 0;                // +0x1c0 m_basicMessageCount
	int _errorMessageIndex = -1;               // +0x1c4 m_errorMessageIndex
	GDTextInput* _searchInput = nullptr;       // +0x1c8 m_searchInput
	ax::Label* _messageLabel = nullptr;        // +0x1d0 m_messageLabel
	MenuItemSpriteExtra* _submitButton = nullptr;   // +0x1d8 m_submitButton
	std::vector<int> _messageThreads;          // +0x1e0 m_messageThreads (CCDictionary of tagged nodes; its keys in order)
	bool _exiting = false;                     // +0x1e8 m_exiting
	bool _keypadEnabled = false;               // setKeypadEnabled
};
