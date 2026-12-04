#pragma once
// GD 2.2091 CCSpriteGrayscale (createWithSpriteFrameName 0x4d150): a sprite drawn with shaders/gd_grayscale.frag, which
// greys the tinted texel with per-sprite luminance weights (default 0.21, 0.72, 0.07); setLuminance writes them.
#include "axmol/2d/Sprite.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/renderer/ProgramManager.h"
#include "axmol/rhi/ProgramState.h"

namespace CCSpriteGrayscale
{
	inline void setLuminance(ax::Sprite* s, float r, float g, float b)
	{
		auto* ps = s ? s->getProgramState() : nullptr;
		if (!ps) return;
		const auto loc = ps->getUniformLocation("u_lum");
		if (!loc) return;
		const float lum[4] = {r, g, b, 0.f};
		ps->setUniform(loc, lum, sizeof(lum));
	}

	inline ax::Sprite* createWithSpriteFrameName(std::string_view frame)
	{
		auto s = ax::Sprite::createWithSpriteFrameName(frame);
		if (!s) return nullptr;
		// (a build configured before gd_grayscale.frag existed has no compiled shader: the sprite stays in colour)
		static const bool have = ax::FileUtils::getInstance()->isFileExist(
			ax::FileUtils::getInstance()->fullPathForFilename("custom/gd_grayscale_fs"));
		auto* prog = have ? axpm->loadProgram("positionTextureColor_vs", "custom/gd_grayscale_fs", ax::rhi::VertexLayoutKind::Sprite) : nullptr;
		if (!prog) return s;
		s->setProgramState(new ax::rhi::ProgramState(prog), true);
		setLuminance(s, 0.21f, 0.72f, 0.07f);
		return s;
	}
}
