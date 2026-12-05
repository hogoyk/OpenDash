#pragma once

// GD 2.2091 SecretLayer5: the Wraith's vault; codes are checked by the server.

#include <string>
#include <string_view>
#include <vector>

#include "axmol/2d/ActionTween.h"
#include "axmol/2d/Layer.h"
#include "axmol/base/Vector.h"

#include "GameLevelManager.h"

namespace ax
{
	class Label;
	class Sprite;
	class Node;
	namespace ui
	{
		class Scale9Sprite;
	}
}
class GDTextInput;
class MenuItemSpriteExtra;
class TextArea;

class SecretLayer5 : public ax::Layer, public GameLevelManager::GJOnlineRewardDelegate, public ax::ActionTweenDelegate
{
public:
	// inlined in LevelAreaInnerLayer::onOnlineVault (0x3e1800)
	static SecretLayer5* create();
	~SecretLayer5() override;   // 0x588de0
	bool init() override;       // 0x5896a0

	void onlineRewardStatusFinished(std::string key) override;   // 0x58c2a0
	void onlineRewardStatusFailed() override;                    // 0x58c420
	// key "1" = GD's tween tag 1
	void updateTweenAction(float value, std::string_view key) override;

private:
	void fadeInSubmitMessage();     // 0x58a880
	void fadeOutMessage();          // 0x58aa50
	void animateHead();             // 0x58aa80
	void updateTweenActionInt(float value, int tag);   // 0x58ae40
	void submitDelayFinished();     // 0x58ae90 (unnamed)
	void handleSecretResponse();    // 0x58aeb0
	void showFailAnimation();       // 0x58af10
	void showSuccessAnimation();    // 0x58b540
	void playWinSFX();              // 0x58bfa0
	void claimOnlineReward();       // 0x58c070
	void rewardLayerShown();        // 0x58c290 (unnamed)
	void showTextInput();           // 0x58c470
	void onSubmit();                // 0x58c4e0
	void textInputOpened();         // 0x58cc70
	void textInputClosed();         // 0x58cdd0
	void updateSearchLabel(const std::string& text);   // 0x58ceb0
	void showFirstDialog();         // 0x58d1d0
	void onBack();                  // 0x58d820
	void keyBackClicked() override; // 0x58d8a0

	GDTextInput* _textInput = nullptr;             // +0x1d0 m_textInput
	ax::Label* _messageLabel = nullptr;            // +0x1d8 m_messageLabel
	MenuItemSpriteExtra* _wraithButton = nullptr;  // +0x1e0 m_wraithButton
	ax::ui::Scale9Sprite* _inputBackground = nullptr;   // m_inputBackground
	ax::Vector<ax::Node*> _torchFires;             // +0x1f8 m_torchFires
	bool _loading = false;                         // +0x200 m_loading
	int _rewardStatus = 0;                         // +0x204 m_rewardStatus (1 reward, 2 failed)
	std::string _chestID;                          // +0x208 m_chestID
	bool _uiLocked = false;                        // +0x228 m_uiLocked
	ax::Sprite* _wraithSprite = nullptr;           // +0x230 m_wraithSprite (CCSpriteWithHue in GD)
	ax::Sprite* _wraithGraySprite = nullptr;       // +0x238 m_wraithGraySprite (CCSpriteGrayscale)
	ax::Sprite* _eyesSprite = nullptr;             // +0x240 m_eyesSprite
	ax::Sprite* _background = nullptr;             // m_background
	ax::Sprite* _lockSprite = nullptr;             // +0x250 m_lockSprite
	std::vector<int> _soundEffects;                // +0x258 m_soundEffects
	int _chatIndex = -1;                           // +0x270 m_chatIndex
	ax::Sprite* _circleSprite = nullptr;           // +0x280 m_circleSprite (LoadingCircleSprite)
	TextArea* _messageArea = nullptr;              // +0x288 m_messageArea
	bool _exiting = false;                         // m_exiting
	bool _keypadEnabled = false;                   // setKeypadEnabled
	float _hue = 0.f;                              // CCSpriteWithHue m_hue (radians)
};
