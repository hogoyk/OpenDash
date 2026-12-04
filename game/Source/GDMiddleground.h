#pragma once
// GD 2.2 middleground (GJMGLayer, IDA :381386-383330; PC 2.2081 init 0x27f000): fg_XX_001 (batch z 2, channel 1013) and fg_XX_2_001 (z 3, channel 1014,
// top-aligned to the first) in m_objectParent at z -39 (BG -60, objects 0). Per frame: updateCameraBGArt (:431113-431160).
#include <cmath>
#include <string>
#include <vector>

#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include <fmt/format.h>
#include "GameToolbox/getTextureString.h"

class GDMGLayer : public ax::Node
{
public:
	static GDMGLayer* create(int id)
	{
		auto* m = new GDMGLayer();
		if (!m->initMG(id))
		{
			delete m;
			return nullptr;
		}
		m->autorelease();
		return m;
	}

	int m_id = 0;
	float m_textureWidth = 0.f;     // +324
	float m_groundWidth = 0.f;      // +336
	float m_scale = 0.f;            // +360 (scaleGround)
	float m_yOffset = 0.f;          // +364 defaultYOffsetForBG2: MG 1 -> 25, 2 / 3 -> 30 (PC init 0x27f06a)
	bool m_cameraRotated = false;   // +348
	ax::Node* m_ground1 = nullptr;  // +316 / +320: the containers the tiles hang from
	ax::Node* m_ground2 = nullptr;

	// GJMGLayer::scaleGround (:383203): x and |y| scale, the tiles re-counted; returns the width gained
	float scaleGround(float s)
	{
		m_scale = s;
		setScaleX(s);
		setScaleY(getScaleY() >= 0.f ? s : -s);
		const float old = m_groundWidth;
		updateGroundWidth();
		return m_groundWidth - old;
	}
	// GJMGLayer::updateGroundWidth (:383145)
	void updateGroundWidth()
	{
		const float W = ax::Director::getInstance()->getVisibleSize().width;
		m_groundWidth = W / getScaleX() + 10.f;
		int n = (int)(std::ceil(m_groundWidth / m_textureWidth) + 1.f);
		if (m_cameraRotated) ++n;
		loadGroundSprites(n, true);
		loadGroundSprites(n, false);
	}
	// GJMGLayer::updateGroundPos (:382844)
	void updateGroundPos(ax::Vec2 p)
	{
		m_ground1->setPosition(p);
		if (m_ground2) m_ground2->setPosition(p);
	}
	// updateGroundColor / updateGroundOpacity (:382869 / :383105): the tiles, not the containers
	void updateGroundColor(ax::Color32 c, bool first)
	{
		for (auto* t : (first ? m_ground1 : m_ground2)->getChildren()) t->setColor(ax::Color32(c.r, c.g, c.b, t->getOpacity()));
	}
	void updateGroundOpacity(uint8_t o, bool first)
	{
		for (auto* t : (first ? m_ground1 : m_ground2)->getChildren()) t->setOpacity(o);
	}
	// updateMG01Blend / updateMG02Blend (:383263): the batch's blend, additive while the channel blends
	void updateBlend(bool blend, bool first)
	{
		bool& cur = first ? m_blend1 : m_blend2;
		if (cur == blend) return;
		cur = blend;
		const ax::BlendFunc f = blend ? ax::BlendFunc{ax::rhi::BlendFactor::SRC_ALPHA, ax::rhi::BlendFactor::ONE}
									  : ax::BlendFunc::ALPHA_PREMULTIPLIED;
		for (auto* t : (first ? m_ground1 : m_ground2)->getChildren()) static_cast<ax::Sprite*>(t)->setBlendFunc(f);
	}

private:
	std::string m_tex1, m_tex2;
	float m_tex2Width = 0.f;
	bool m_blend1 = false, m_blend2 = false;

	bool initMG(int id)
	{
		if (!Node::init()) return false;
		if (id < 1) id = 1;
		if (id > 3) id = 3;
		m_id = id;
		m_yOffset = id == 1 ? 25.f : 30.f;
		m_tex1 = GameToolbox::getTextureString(fmt::format("fg_{:02}_001.png", id));
		m_tex2 = GameToolbox::getTextureString(fmt::format("fg_{:02}_2_001.png", id));
		auto* probe1 = ax::Sprite::create(m_tex1);
		auto* probe2 = ax::Sprite::create(m_tex2);
		if (!probe1) return false;
		m_textureWidth = probe1->getContentSize().width;
		const float W = ax::Director::getInstance()->getVisibleSize().width;
		const int n = (int)(std::ceil(W / m_textureWidth) + 1.f);
		auto* batch1 = ax::Node::create();
		addChild(batch1, 2);
		m_ground1 = ax::Node::create();
		batch1->addChild(m_ground1);
		loadGroundSprites(n, true);
		updateGroundColor(ax::Color32(0, 102, 255, 255), true);
		if (probe2)
		{
			m_tex2Width = probe2->getContentSize().width;
			auto* batch2 = ax::Node::create();
			addChild(batch2, 3);
			// the second strip's batch at y = h1 - h2 (top-aligned with the first)
			batch2->setPosition(ax::Vec2(0.f, probe1->getContentSize().height - probe2->getContentSize().height));
			m_ground2 = ax::Node::create();
			batch2->addChild(m_ground2);
			loadGroundSprites(n, false);
			updateGroundColor(ax::Color32(0, 102, 255, 255), false);
		}
		return true;
	}
	// GJMGLayer::loadGroundSprites (:382760): add or drop tiles at i * width, anchor (0, 0)
	void loadGroundSprites(int count, bool first)
	{
		ax::Node* g = first ? m_ground1 : m_ground2;
		if (!g) return;
		const std::string& tex = first ? m_tex1 : m_tex2;
		auto& ch = g->getChildren();
		while ((int)ch.size() > count) g->removeChild(ch.back(), true);
		for (int i = (int)ch.size(); i < count; i++)
		{
			auto* s = ax::Sprite::create(tex);
			if (!s) break;
			s->setAnchorPoint(ax::Vec2(0.f, 0.f));
			s->setPosition(ax::Vec2((float)i * s->getContentSize().width, 0.f));
			if (!ch.empty()) s->setColor(static_cast<ax::Sprite*>(ch.front())->getColor());
			const bool blend = first ? m_blend1 : m_blend2;
			if (blend) s->setBlendFunc(ax::BlendFunc{ax::rhi::BlendFactor::SRC_ALPHA, ax::rhi::BlendFactor::ONE});
			g->addChild(s);
		}
	}
};
