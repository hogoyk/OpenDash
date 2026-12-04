#pragma once
// GD 2.2 gradient trigger (2903): GJGradientLayer (CCLayerGradient with free vertices) driven by triggerGradientCommand (:436326) / updateGradientLayers (:423485).
// Colour math = CCLayerGradient::updateColor (:820617, incl. the +457 premultiply for multiply / invert blends); setVertices (:822714) moves vertices 1-3.
#include <cmath>

#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/Renderer.h"

class EffectGameObject;

class GDGradientLayer : public ax::Sprite
{
public:
	static constexpr int kTag = 0x67726164;   // 'grad': identifies gradient nodes in the object layer

	static GDGradientLayer* create()
	{
		auto* g = new GDGradientLayer();
		if (!g->initGD())
		{
			delete g;
			return nullptr;
		}
		g->autorelease();
		return g;
	}

	// GJGradientLayer fields (+460 .. +492)
	int m_mainChannel = 0, m_secChannel = 0;   // +460 / +464 getMain/SecondaryColorMode of the trigger
	ax::Vec2 m_vector{1.f, 0.f};               // +468 (cos, sin) of -trigger rotation
	EffectGameObject* m_trigger = nullptr;     // +476
	bool m_objectSpace = false;                // +480 layers 3-12: object-layer coordinates
	int m_blendMode = 0;                       // +484 key 174
	int m_layer = 0;                           // +488 key 202
	int m_gradientID = 0;                      // +492 key 209
	bool m_premultiply = false;                // CCLayerGradient +457: blend 2/3
	bool m_compressedInterpolation = true;     // CCLayerGradient +456 (cocos default)
	int m_gdZ = 0;                             // the GD z order it was added with (shader z-range split)

	ax::Vec2 m_verts[4];   // squareVertices: BL, BR, TL, TR
	struct C4 { float r, g, b, a; } m_colors[4];

	// CCLayerColor::setContentSize: the vertices back to the rectangle
	void setContentSize(const ax::Size& s) override
	{
		Sprite::setContentSize(s);
		m_verts[0] = ax::Vec2(0.f, 0.f);
		m_verts[1] = ax::Vec2(s.width, 0.f);
		m_verts[2] = ax::Vec2(0.f, s.height);
		m_verts[3] = ax::Vec2(s.width, s.height);
	}
	// CCLayerColor::setVertices (:822714)
	void setVertices(ax::Vec2 p1, ax::Vec2 p2, ax::Vec2 p3)
	{
		m_verts[1] = p1;
		m_verts[2] = p2;
		m_verts[3] = p3;
	}
	// CCLayerGradient::setValues (:823013) + updateColor (:820617)
	void setValues(ax::Color32 start, uint8_t startOp, ax::Color32 end, uint8_t endOp, ax::Vec2 vec)
	{
		m_start = start;
		m_startOp = startOp;
		m_end = end;
		m_endOp = endOp;
		m_vector = vec;
		updateColorGD();
	}
	void setBlend(int src, int dst)   // CCLayerColor::setBlendFunc (GL enums)
	{
		auto f = [](int e) {
			switch (e)
			{
			case 1: return ax::rhi::BlendFactor::ONE;
			case 768: return ax::rhi::BlendFactor::SRC_COLOR;
			case 769: return ax::rhi::BlendFactor::ONE_MINUS_SRC_COLOR;
			case 770: return ax::rhi::BlendFactor::SRC_ALPHA;
			case 771: return ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA;
			case 772: return ax::rhi::BlendFactor::DST_ALPHA;
			case 773: return ax::rhi::BlendFactor::ONE_MINUS_DST_ALPHA;
			case 774: return ax::rhi::BlendFactor::DST_COLOR;
			case 775: return ax::rhi::BlendFactor::ONE_MINUS_DST_COLOR;
			default: return ax::rhi::BlendFactor::ZERO;
			}
		};
		setBlendFunc(ax::BlendFunc{f(src), f(dst)});
	}

	void draw(ax::Renderer* renderer, const ax::Mat4& transform, uint32_t flags) override
	{
		if (_texture == nullptr) return;
		// the quad = GD's square vertices / colours (axmol quad corners: bl, br, tl, tr)
		ax::V3F_T2F_C4B* q[4] = {&_quad.bl, &_quad.br, &_quad.tl, &_quad.tr};
		for (int i = 0; i < 4; i++)
		{
			q[i]->position = ax::Vec3(m_verts[i].x, m_verts[i].y, 0.f);
			const C4& c = m_colors[i];
			auto b = [](float v) { return (uint8_t)std::lround(std::fmin(1.f, std::fmax(0.f, v)) * 255.f); };
			q[i]->color = ax::Color32(b(c.r), b(c.g), b(c.b), b(c.a));
		}
		setMVPMatrixUniform();
		// (no culling: free vertices leave the content rect; updateGradientLayers culls like GD)
		odTrianglesCommand().init(_globalZOrder, _texture, _blendFunc, _polyInfo.triangles, transform, flags);
		renderer->addCommand(&odTrianglesCommand());
	}

private:
	ax::Color32 m_start{255, 255, 255, 255}, m_end{255, 255, 255, 255};
	uint8_t m_startOp = 255, m_endOp = 255;

	bool initGD()
	{
		if (!Sprite::init()) return false;
		_ignoreAnchorPointForPosition = true;   // (a layer: position = its origin)
		const ax::Rect r{0.f, 0.f, 2.f, 2.f};
		setTextureRect(r, false, r.size);
		setContentSize(_director->getVisibleSize());
		setAnchorPoint(ax::Vec2(0.f, 0.f));   // GJGradientLayer::init (:416212): scales from its origin, not the centre
		setTag(kTag);
		return true;
	}
	// CCLayerGradient::updateColor (:820617): displayed opacity * start/end opacity; +457 premultiplies
	void updateColorGD()
	{
		const float h = m_vector.getLength();
		if (h == 0.f) return;
		ax::Vec2 u(m_vector.x / h, m_vector.y / h);
		if (m_compressedInterpolation) u = u * ((1.f / (std::fabs(u.x) + std::fabs(u.y))) * 1.4142f);
		const float op = getDisplayedOpacity() / 255.f;
		float sr = m_start.r / 255.f, sg = m_start.g / 255.f, sb = m_start.b / 255.f;
		const float sa = (m_startOp * op) / 255.f;
		float er = m_end.r / 255.f, eg = m_end.g / 255.f, eb = m_end.b / 255.f;
		const float ea = (m_endOp * op) / 255.f;
		if (m_premultiply)
		{
			sr *= sa; sg *= sa; sb *= sa;
			er *= ea; eg *= ea; eb *= ea;
		}
		auto mix = [&](float k) { return C4{er + (sr - er) * k, eg + (sg - eg) * k, eb + (sb - eb) * k, ea + (sa - ea) * k}; };
		m_colors[0] = mix(((u.x + 1.4142f) + u.y) / 2.8284f);
		m_colors[1] = mix(((1.4142f - u.x) + u.y) / 2.8284f);
		m_colors[2] = mix(((u.x + 1.4142f) - u.y) / 2.8284f);
		m_colors[3] = mix(((1.4142f - u.x) - u.y) / 2.8284f);
	}
};
