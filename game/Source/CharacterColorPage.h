#pragma once

#include <functional>
#include <map>
#include <vector>

#include "PopupLayer.h"

class SimplePlayer;
class ButtonSprite;
class GDMenu;
class MenuItemSpriteExtra;
class MenuItemToggler;
namespace ax
{
	class Label;
	class Sprite;
}

// CharacterColorPage (2.2081 init 0x87f80): the icon-kit colour popup. Col1 / Col2 / Glow mode tabs, the 8 icon
// previews (the ship one toggles to the jetpack), the 144-cell colour grid and the Glow check box (Glow mode only).
class CharacterColorPage : public PopupLayer
{
public:
	static CharacterColorPage* create();
	// CharacterColorPage::init (2.2081 0x87f80)
	bool init();

	// CharacterColorDelegate::playerColorChanged (GJGarageLayer +336), called from onClose
	std::function<void()> _onColorChanged;

	void show(Transitions = kScaleUp) override;
	void close() override;

private:
	void onClose();
	void onMode(int mode);
	void onPlayerColor(MenuItemSpriteExtra* item);
	void toggleShip(MenuItemSpriteExtra* item);
	void toggleGlow();
	void toggleGlowItems(bool visible);
	void updateColorMode(int mode);
	void updateIconColors();
	void createColorMenu();
	int activeColorForMode(int mode);
	bool checkColor(int id, int unlockType);
	static int colorForIndex(int index);
	static ax::Vec2 offsetForIndex(int index);

	int _colorMode = 0;                          // m_colorMode
	float _height = 300.f;                       // m_height (+125)
	float _width = 450.f;                        // m_width (+126)
	GDMenu* _buttonMenu = nullptr;               // FLAlertLayer m_buttonMenu (+110)
	std::vector<SimplePlayer*> _playerObjects;   // m_playerObjects
	std::vector<ButtonSprite*> _modeButtons;     // m_modeButtons
	std::map<int, MenuItemSpriteExtra*> _colorButtons;   // m_colorButtons (colour id -> item)
	std::vector<ax::Sprite*> _cursors;           // m_cursors (Col1, Col2, Glow)
	MenuItemToggler* _glowToggler = nullptr;     // m_glowToggler
	ax::Label* _glowLabel = nullptr;             // m_glowLabel
	bool _closing = false;
};
