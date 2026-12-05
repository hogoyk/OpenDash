#pragma once

// GD 2.2091 SecretLayer2: "Vault of Secrets", the Keymaster's room behind the lock in CreatorLayer. The codes are
// checked in the client.

#include <string>
#include <vector>

#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"

#include "DialogLayer.h"

namespace ax
{
	class Label;
	class Scene;
}
class GDTextInput;
class MenuItemSpriteExtra;

class SecretLayer2 : public ax::Layer, public DialogDelegate
{
public:
	CREATE_FUNC(SecretLayer2);
	static ax::Scene* scene();   // 0x577ca0
	bool init() override;        // 0x577e20
	void onExit() override;      // 0x57f4f0

	void dialogClosed(DialogLayer*) override;   // 0x57a090

private:
	void showSecretLevel();                           // 0x579360
	void showCompletedLevel();                        // 0x5794d0
	void onSecretLevel();                             // 0x57a130
	void onDoor();                                    // 0x57a3e0
	void onSubmit();                                  // 0x57ad00
	void textInputOpened();                           // 0x57ca50
	void textInputClosed();                           // 0x57cbb0
	void updateSearchLabel(const std::string& text);  // 0x57cc90
	void updateMessageLabel(const std::string& text); // 0x57cfb0
	std::string getMessage();                         // 0x57d040
	std::string getThreadMessage();                   // 0x57d1b0
	std::string getBasicMessage();                    // 0x57d8b0
	std::string getErrorMessage();                    // 0x57e3b0
	void playCoinEffect();                            // 0x57ef90
	void onBack();                                    // 0x57f430
	void keyBackClicked() override;                   // 0x57f4e0

	int _threadTag = -1;                              // +0x1b0 m_threadTag
	int _basicMessageIndex = -1;                      // +0x1b4 m_basicMessageIndex
	int _selectedThread = 0;                          // +0x1b8 m_selectedThread
	int _threadMessageIndex = 0;                      // +0x1bc m_threadMessageIndex
	int _basicMessageCount = 0;                       // +0x1c0 m_basicMessageCount
	int _errorMessageIndex = -1;                      // +0x1c4 m_errorMessageIndex
	GDTextInput* _searchInput = nullptr;              // +0x1c8 m_searchInput
	ax::Label* _messageLabel = nullptr;               // +0x1d0 m_messageLabel
	MenuItemSpriteExtra* _submitButton = nullptr;     // +0x1d8 m_submitButton
	std::vector<int> _messageThreads;                 // +0x1e0 m_messageThreads (CCDictionary of tagged nodes; its keys in order)
	bool _exiting = false;                            // +0x1e8 m_exiting
	int _doorDialogIndex = -1;                        // +0x1ec m_doorDialogIndex
	MenuItemSpriteExtra* _secretLevelButton = nullptr;   // +0x1f0 m_secretLevelButton
	ax::Vector<ax::Node*> _secretLevelLabels;         // +0x1f8 m_secretLevelLabels
	MenuItemSpriteExtra* _secretDoorButton = nullptr; // +0x200 m_secretDoorButton
	bool _keypadEnabled = false;                      // setKeypadEnabled
};
