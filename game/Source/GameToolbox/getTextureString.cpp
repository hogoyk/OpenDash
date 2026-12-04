#include "getTextureString.h"
#include "GameManager.h"

// "a.png" -> "a-hd.png" / "a-uhd.png" by the texture quality; Low uses the plain files
std::string GameToolbox::getTextureString(std::string texture)
{
	GameManager* gm = GameManager::getInstance();
	if (gm->isLow()) return texture;
	if (const size_t dot = texture.find('.'); dot != std::string::npos)
		texture.insert(dot, gm->isHigh() ? "-uhd" : "-hd");
	return texture;
}
