#pragma once
#include "axmol/2d/DrawNode.h"
#include "axmol/base/Types.h"
#include "enums.h"
#include <string>
#include <string_view>
#include <vector>
#include "GDHSV.h"

namespace GameToolbox
{
// GameManager::colorForIdx (2.2091 0x27c5b0): the 107 palette colours, white outside 0..106 (and for 12)
ax::Color32 colorForIdx(int col);
// the sprite-frame prefix of an icon type, as in SimplePlayer::updatePlayerFrame (2.2091 0x382a80); "player" for the cube
const char* getNameGamemode(IconType mode);
// Leading number of a string, 0 when it has none (no whitespace skipping, no '+'); an int out of range gives 0.
float stof(const std::string_view str);
int stoi(const std::string_view str);
// Splits on one character. Empty tokens are kept, but a separator at the very end adds none and "" gives no tokens.
std::vector<std::string> splitByDelim(const std::string& s, char delim);
std::vector<std::string_view> splitByDelimStringView(std::string_view str, char delim);
void splitByDelimStringView(std::string_view str, char delim, std::vector<std::string_view>& tokens);   // (reusing the vector)
ax::BlendFunc getBlending();
// message XOR key repeated (the level password in a server response)
std::string xorCipher(const std::string& message, const std::string& key);
void applyHSV(GDHSV const& hsv, ax::Color32* color);
ax::Color32 transformColor(ax::Color32 c, float h, float s, float v, bool absS, bool absV);
} // namespace GameToolbox

// unordered_map key hash for the small integer ids (groups, colour channels): the id itself
struct my_string_hash
{
	size_t operator()(int id) const noexcept { return static_cast<size_t>(id); }
};