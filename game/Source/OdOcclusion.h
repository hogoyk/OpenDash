#pragma once
// OdOcclusion: sprite-sheet data for the occlusion pre-pass (GDRangeNode), which writes depth for fragments that fully replace the pixel. Kept: a
// one-bit "alpha == 255" mask per big RGBA8 texture, and per frame the largest opaque texel rectangles, shrunk by one texel for bilinear sampling.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>
#include "OdPool.h"
#include "axmol/platform/Image.h"
#include "axmol/renderer/Texture2D.h"

namespace odocc
{
struct Mask
{
	int w = 0, h = 0, wpr = 0;   // (words per row)
	std::vector<uint64_t> bits;   // alpha == 255
	std::vector<uint64_t> any;    // any channel != 0 (a texel that can change a pixel)
	bool at(int x, int y) const { return (bits[(size_t)y * wpr + (x >> 6)] >> (x & 63)) & 1; }
	bool anyAt(int x, int y) const { return (any[(size_t)y * wpr + (x >> 6)] >> (x & 63)) & 1; }
};
struct Rect
{
	float u0 = 0, v0 = 0, u1 = 0, v1 = 0;   // normalized texture coordinates
	bool ok = false;
};
// a frame's occluder: up to kMaxRects disjoint fully opaque rectangles, largest first
constexpr int kMaxRects = 4;
struct Rects
{
	Rect r[kMaxRects];
	int n = 0;
};
struct Key
{
	const void* tex;
	int x0, y0, x1, y1;
	bool operator==(const Key& o) const { return tex == o.tex && x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1; }
};
struct KeyHash
{
	size_t operator()(const Key& k) const
	{
		uint64_t h = reinterpret_cast<uintptr_t>(k.tex) * 0x9E3779B97F4A7C15ull;
		for (int v : {k.x0, k.y0, k.x1, k.y1}) h = (h ^ (uint32_t)v) * 0x100000001B3ull;
		return (size_t)(h ^ (h >> 29));
	}
};
struct State
{
	std::shared_mutex m;
	std::unordered_map<const void*, std::shared_ptr<const Mask>> masks;
	std::unordered_map<Key, Rects, KeyHash> rects;
};
inline State& state()
{
	static State s;
	return s;
}

// (the tight sprite meshes - OdSpriteMesh.h - read the "any" masks too)
// (a texture's mask replaced or dropped: whatever was derived from it - the sprite meshes - goes too)
inline void (*g_onMaskGone)(const void*) = nullptr;

inline void onImage(ax::Texture2D* t, ax::Image* img)
{
	if (!img || img->isCompressed() || img->getNumberOfMipmaps() > 1) return;
	if (img->getPixelFormat() != ax::rhi::PixelFormat::RGBA8) return;
	const int w = img->getWidth(), h = img->getHeight();
	if (w < 256 || h < 256 || img->getDataSize() < (ssize_t)w * h * 4) return;   // (sheets only)
	auto m = std::make_shared<Mask>();
	m->w = w;
	m->h = h;
	m->wpr = (w + 63) / 64;
	m->bits.assign((size_t)m->wpr * h, 0);   // (the alpha == 255 bits: the occlusion pre-pass only)
	m->any.assign((size_t)m->wpr * h, 0);
	const uint8_t* px = img->getData();
	OdPool::get().run((size_t)h, 64, [&](size_t b, size_t e) {
		for (size_t y = b; y < e; y++)
		{
			const uint8_t* row = px + y * (size_t)w * 4;
			uint64_t* out = m->bits.data() + y * m->wpr;
			uint64_t* nz = m->any.data() + y * m->wpr;
			for (int x = 0; x < w; x++)
			{
				if (row[x * 4 + 3] == 255) out[x >> 6] |= 1ull << (x & 63);
				if (row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2] | row[x * 4 + 3]) nz[x >> 6] |= 1ull << (x & 63);
			}
		}
	});
	if (g_onMaskGone) g_onMaskGone(t);
	State& s = state();
	std::unique_lock l(s.m);
	s.masks[t] = std::move(m);
	for (auto it = s.rects.begin(); it != s.rects.end();)
		if (it->first.tex == t) it = s.rects.erase(it);
		else ++it;
}
inline void onFree(ax::Texture2D* t)
{
	if (g_onMaskGone) g_onMaskGone(t);
	State& s = state();
	std::unique_lock l(s.m);
	if (s.masks.erase(t) == 0) return;
	for (auto it = s.rects.begin(); it != s.rects.end();)
		if (it->first.tex == t) it = s.rects.erase(it);
		else ++it;
}
inline void install()
{
	ax::Texture2D::s_odImageHook = &onImage;
	ax::Texture2D::s_odFreeHook = &onFree;
}

// the largest rectangle of [x0, x1) x [y0, y1) whose texels all pass ok(x, y) (largest rectangle in a histogram, row by row)
template <class Ok>
inline bool maxRect(Ok&& ok, int x0, int y0, int x1, int y1, int out[4])
{
	const int w = x1 - x0;
	if (w <= 0 || y1 <= y0) return false;
	std::vector<int> hgt(w + 1, 0), st;
	st.reserve(w + 1);
	long long best = 0;
	for (int y = y0; y < y1; y++)
	{
		for (int i = 0; i < w; i++) hgt[i] = ok(x0 + i, y) ? hgt[i] + 1 : 0;
		hgt[w] = 0;
		st.clear();
		for (int i = 0; i <= w; i++)
		{
			while (!st.empty() && hgt[st.back()] >= hgt[i])
			{
				const int hh = hgt[st.back()];
				st.pop_back();
				const int left = st.empty() ? 0 : st.back() + 1;
				const long long a = (long long)hh * (i - left);
				if (a > best)
				{
					best = a;
					out[0] = x0 + left;
					out[1] = y - hh + 1;
					out[2] = x0 + i;
					out[3] = y + 1;
				}
			}
			st.push_back(i);
		}
	}
	return best > 0;
}
inline bool maxOpaqueRect(const Mask& m, int x0, int y0, int x1, int y1, int out[4])
{
	return maxRect([&](int x, int y) { return m.at(x, y); }, x0, y0, x1, y1, out);
}

// the opaque inner rectangles (normalized) of the region [u0, u1] x [v0, v1], largest first, disjoint, each shrunk by
// one texel
inline Rects lookup(const ax::Texture2D* t, float u0, float v0, float u1, float v1)
{
	State& s = state();
	std::shared_ptr<const Mask> mask;
	Key k{t, 0, 0, 0, 0};
	{
		std::shared_lock l(s.m);
		auto mi = s.masks.find(t);
		if (mi == s.masks.end()) return {};
		mask = mi->second;
		k.x0 = std::clamp((int)std::lround(std::min(u0, u1) * mask->w), 0, mask->w);
		k.x1 = std::clamp((int)std::lround(std::max(u0, u1) * mask->w), 0, mask->w);
		k.y0 = std::clamp((int)std::lround(std::min(v0, v1) * mask->h), 0, mask->h);
		k.y1 = std::clamp((int)std::lround(std::max(v0, v1) * mask->h), 0, mask->h);
		auto ri = s.rects.find(k);
		if (ri != s.rects.end()) return ri->second;
	}
	Rects out;
	const int W = k.x1 - k.x0, H = k.y1 - k.y0;
	std::vector<uint8_t> taken;   // (texels of the rectangles found so far)
	long long firstArea = 0;
	for (int i = 0; i < kMaxRects && W > 0 && H > 0; i++)
	{
		int q[4];
		const bool found = i == 0 ? maxOpaqueRect(*mask, k.x0, k.y0, k.x1, k.y1, q)
								  : maxRect([&](int x, int y) { return mask->at(x, y) && !taken[(size_t)(y - k.y0) * W + (x - k.x0)]; },
											k.x0, k.y0, k.x1, k.y1, q);
		// (one texel in from each side: a bilinear sample at u reads the texels around u - 0.5 and u + 0.5)
		if (!found || q[2] - q[0] < 4 || q[3] - q[1] < 4) break;
		const long long area = (long long)(q[2] - q[0] - 2) * (q[3] - q[1] - 2);
		if (i == 0) firstArea = area;
		else if (area * 16 < firstArea || area < 16) break;   // (a sliver: not worth its vertices)
		Rect& r = out.r[out.n++];
		r.ok = true;
		r.u0 = (float)(q[0] + 1) / (float)mask->w;
		r.u1 = (float)(q[2] - 1) / (float)mask->w;
		r.v0 = (float)(q[1] + 1) / (float)mask->h;
		r.v1 = (float)(q[3] - 1) / (float)mask->h;
		if (i + 1 < kMaxRects)
		{
			if (taken.empty()) taken.assign((size_t)W * H, 0);
			for (int y = q[1]; y < q[3]; y++) std::memset(&taken[(size_t)(y - k.y0) * W + (q[0] - k.x0)], 1, (size_t)(q[2] - q[0]));
		}
	}
	std::unique_lock l(s.m);
	if (s.masks.count(t)) s.rects[k] = out;
	return out;
}
}  // namespace odocc
