#pragma once
// OdSpriteMesh: a tight convex mesh for a sprite quad so the GPU skips the fully transparent parts. Same pixels: same affine texture map,
// and every point a bilinear sample can read a non-zero texel is inside; edge vertices come from the quad's corners. Data: odocc's "any" masks.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>
#include "OdOcclusion.h"
#include "axmol/renderer/Texture2D.h"

namespace odmesh
{
constexpr int kMaxVerts = 12;
constexpr int kMaxQuads = (kMaxVerts - 1) / 2;   // a fan of n - 2 triangles, two per quad
// the polygon's vertex budget (8: more costs GPU time on an iGPU)
constexpr int kVerts = 8;
struct Mesh
{
	uint8_t nq = 1;       // quads in the stream
	bool empty = false;   // no texel that can change a pixel: one quad collapsed to a point
	// per quad, its 4 vertices in stream order (tl bl tr br) as (s, t): s along bl -> br, t along bl -> tl
	float st[kMaxQuads][4][2] = {};
};

struct Key
{
	const void* tex;
	float uv[8];
	bool operator==(const Key& o) const { return tex == o.tex && std::memcmp(uv, o.uv, sizeof(uv)) == 0; }
};
struct KeyHash
{
	size_t operator()(const Key& k) const
	{
		uint64_t h = reinterpret_cast<uintptr_t>(k.tex) * 0x9E3779B97F4A7C15ull;
		uint32_t w[8];
		std::memcpy(w, k.uv, sizeof(w));
		for (uint32_t v : w) h = (h ^ v) * 0x100000001B3ull;
		return (size_t)(h ^ (h >> 29));
	}
};
struct Cache
{
	std::shared_mutex m;
	std::unordered_map<Key, std::unique_ptr<Mesh>, KeyHash> meshes;   // (null: the frame keeps its quad)
	std::vector<std::unique_ptr<Mesh>> retired;   // (a freed texture's meshes: slots may still point at them)
	std::atomic<uint32_t> epoch{1};               // (+1 per texture freed / re-imaged: slots look their mesh up again)
};
inline Cache& cache()
{
	static Cache c;
	return c;
}

struct P2
{
	double x, y;
};
inline double cross(const P2& o, const P2& a, const P2& b)
{
	return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}
// counter-clockwise convex hull (monotone chain), no collinear points
inline std::vector<P2> hull(std::vector<P2> p)
{
	std::sort(p.begin(), p.end(), [](const P2& a, const P2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
	p.erase(std::unique(p.begin(), p.end(), [](const P2& a, const P2& b) { return a.x == b.x && a.y == b.y; }), p.end());
	if (p.size() < 3) return p;
	std::vector<P2> h(2 * p.size());
	size_t k = 0;
	for (size_t i = 0; i < p.size(); i++)
	{
		while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0) k--;
		h[k++] = p[i];
	}
	for (size_t i = p.size() - 1, t = k + 1; i-- > 0;)
	{
		while (k >= t && cross(h[k - 2], h[k - 1], p[i]) <= 0) k--;
		h[k++] = p[i];
	}
	h.resize(k - 1);
	return h;
}
// the polygon clipped to the unit square (Sutherland-Hodgman); a vertex on a square edge gets its exact coordinate
inline std::vector<P2> clipUnit(const std::vector<P2>& poly)
{
	std::vector<P2> cur = poly;
	for (int side = 0; side < 4 && !cur.empty(); side++)
	{
		auto inside = [side](const P2& p) {
			switch (side)
			{
			case 0: return p.x >= 0.0;
			case 1: return p.x <= 1.0;
			case 2: return p.y >= 0.0;
			default: return p.y <= 1.0;
			}
		};
		auto cut = [side](const P2& a, const P2& b) {
			const double v = side == 0 ? 0.0 : side == 1 ? 1.0 : side == 2 ? 0.0 : 1.0;
			if (side < 2)
			{
				const double t = (v - a.x) / (b.x - a.x);
				return P2{v, a.y + (b.y - a.y) * t};
			}
			const double t = (v - a.y) / (b.y - a.y);
			return P2{a.x + (b.x - a.x) * t, v};
		};
		std::vector<P2> out;
		for (size_t i = 0; i < cur.size(); i++)
		{
			const P2& a = cur[i];
			const P2& b = cur[(i + 1) % cur.size()];
			const bool ia = inside(a), ib = inside(b);
			if (ia) out.push_back(a);
			if (ia != ib) out.push_back(cut(a, b));
		}
		cur.swap(out);
	}
	// (clamp the last rounding and drop repeated points)
	std::vector<P2> res;
	for (P2 p : cur)
	{
		p.x = std::clamp(p.x, 0.0, 1.0);
		p.y = std::clamp(p.y, 0.0, 1.0);
		if (res.empty() || std::fabs(res.back().x - p.x) > 1e-9 || std::fabs(res.back().y - p.y) > 1e-9) res.push_back(p);
	}
	while (res.size() > 1 && std::fabs(res.front().x - res.back().x) <= 1e-9 && std::fabs(res.front().y - res.back().y) <= 1e-9) res.pop_back();
	return res;
}
inline double area(const std::vector<P2>& p)
{
	double a = 0;
	for (size_t i = 0; i < p.size(); i++)
	{
		const P2& u = p[i];
		const P2& v = p[(i + 1) % p.size()];
		a += u.x * v.y - v.x * u.y;
	}
	return a * 0.5;
}
// fewer vertices, still containing the polygon: replace the edge whose neighbours' meeting point adds the least area
inline bool reduce(std::vector<P2>& p, size_t target)
{
	while (p.size() > target)
	{
		const size_t n = p.size();
		double best = 1e30;
		size_t bi = n;
		P2 bx{};
		for (size_t i = 0; i < n; i++)
		{
			const P2& a0 = p[(i + n - 1) % n];
			const P2& a1 = p[i];
			const P2& b0 = p[(i + 1) % n];
			const P2& b1 = p[(i + 2) % n];
			const double dax = a1.x - a0.x, day = a1.y - a0.y, dbx = b0.x - b1.x, dby = b0.y - b1.y;
			const double den = dax * dby - day * dbx;
			if (std::fabs(den) < 1e-12) continue;
			// a1 + s * da == b0 + u * db, both s, u >= 0 (the lines meet beyond the removed edge)
			const double s = ((b0.x - a1.x) * dby - (b0.y - a1.y) * dbx) / den;
			const double u = ((b0.x - a1.x) * day - (b0.y - a1.y) * dax) / den;
			if (s < 0 || u < 0) continue;
			const P2 x{a1.x + dax * s, a1.y + day * s};
			if (x.x < -1e-9 || x.x > 1 + 1e-9 || x.y < -1e-9 || x.y > 1 + 1e-9) continue;
			const double add = std::fabs(cross(a1, x, b0)) * 0.5;
			if (add < best) { best = add; bi = i; bx = x; }
		}
		if (bi == n) return false;
		bx.x = std::clamp(bx.x, 0.0, 1.0);
		bx.y = std::clamp(bx.y, 0.0, 1.0);
		p[bi] = bx;
		p.erase(p.begin() + (long)((bi + 1) % n));
	}
	return true;
}

inline std::unique_ptr<Mesh> build(const ax::Texture2D* t, const float uv[8])
{
	if (!t || t->hasMipmaps()) return nullptr;
	std::shared_ptr<const odocc::Mask> mask;
	{
		odocc::State& s = odocc::state();
		std::shared_lock l(s.m);
		auto it = s.masks.find(t);
		if (it == s.masks.end()) return nullptr;
		mask = it->second;
	}
	if (mask->any.empty()) return nullptr;
	// texture corners tl bl tr br; the quad must be a parallelogram in texture space too
	const double tlu = uv[0], tlv = uv[1], blu = uv[2], blv = uv[3], tru = uv[4], trv = uv[5], bru = uv[6], brv = uv[7];
	const double e1u = bru - blu, e1v = brv - blv, e2u = tlu - blu, e2v = tlv - blv;
	if (std::fabs(tlu + e1u - tru) > 1e-6 || std::fabs(tlv + e1v - trv) > 1e-6) return nullptr;
	const double det = e1u * e2v - e2u * e1v;
	if (std::fabs(det) < 1e-14) return nullptr;
	const int W = mask->w, H = mask->h;
	const double umin = std::min({tlu, blu, tru, bru}), umax = std::max({tlu, blu, tru, bru});
	const double vmin = std::min({tlv, blv, trv, brv}), vmax = std::max({tlv, blv, trv, brv});
	// (the texels a bilinear sample inside the rectangle can read: its own and the ring right outside it)
	const int x0 = std::max(0, (int)std::floor(umin * W) - 1), x1 = std::min(W, (int)std::ceil(umax * W) + 1);
	const int y0 = std::max(0, (int)std::floor(vmin * H) - 1), y1 = std::min(H, (int)std::ceil(vmax * H) + 1);
	if (x1 <= x0 || y1 <= y0) return nullptr;
	constexpr double m = 0.25;   // margin (texels) beyond the bilinear footprint
	std::vector<P2> pts;
	for (int y = y0; y < y1; y++)
	{
		int xa = -1, xb = -1;
		for (int x = x0; x < x1; x++)
			if (mask->anyAt(x, y)) { xa = x; break; }
		if (xa < 0) continue;
		for (int x = x1 - 1; x >= xa; x--)
			if (mask->anyAt(x, y)) { xb = x; break; }
		// texel x covers [x, x + 1]: a sample at u reads it while |u - (x + 0.5)| < 1; only the footprint inside the quad counts
		const double X0 = xa - 0.5 - m, X1 = xb + 1.5 + m, Y0 = y - 0.5 - m, Y1 = y + 1.5 + m;
		double s0 = 1e30, s1 = -1e30, t0 = 1e30, t1 = -1e30;
		for (const double X : {X0, X1})
			for (const double Y : {Y0, Y1})
			{
				const double du = X / W - blu, dv = Y / H - blv;
				const double sv = (du * e2v - dv * e2u) / det, tv = (e1u * dv - e1v * du) / det;
				s0 = std::min(s0, sv); s1 = std::max(s1, sv);
				t0 = std::min(t0, tv); t1 = std::max(t1, tv);
			}
		s0 = std::max(s0, 0.0); s1 = std::min(s1, 1.0);
		t0 = std::max(t0, 0.0); t1 = std::min(t1, 1.0);
		if (s0 >= s1 || t0 >= t1) continue;
		for (const double S : {s0, s1})
			for (const double T : {t0, t1}) pts.push_back({S, T});
	}
	auto out = std::make_unique<Mesh>();
	if (pts.empty())
	{
		out->empty = true;
		return out;
	}
	std::vector<P2> poly = clipUnit(hull(std::move(pts)));
	if (poly.size() < 3)
	{
		out->empty = true;
		return out;
	}
	if (poly.size() > (size_t)kVerts && !reduce(poly, (size_t)kVerts)) return nullptr;
	if (poly.size() < 3) return nullptr;
	if (area(poly) > 0.9) return nullptr;   // (under a tenth saved: not worth the extra vertices)
	// counter-clockwise from reduce / hull; a fan from vertex 0, two triangles per quad
	const int n = (int)poly.size();
	const int tris = n - 2;
	out->nq = (uint8_t)((tris + 1) / 2);
	for (int k = 0; k < out->nq; k++)
	{
		const int a = 2 * k + 1, b = 2 * k + 2, c = std::min(2 * k + 3, n - 1);
		const P2 v[4] = {poly[a], poly[0], poly[b], (2 * k + 3 <= n - 1) ? poly[c] : poly[b]};
		for (int j = 0; j < 4; j++)
		{
			out->st[k][j][0] = (float)v[j].x;
			out->st[k][j][1] = (float)v[j].y;
		}
	}
	return out;
}

inline void onFreeTex(const void* t);
// the mesh of a frame (texture + its four texture corners tl bl tr br), nullptr = keep the quad; thread-safe, cached
inline const Mesh* get(const ax::Texture2D* t, const float uv[8])
{
	Key k{t, {}};
	std::memcpy(k.uv, uv, sizeof(k.uv));
	Cache& c = cache();
	if (!odocc::g_onMaskGone) odocc::g_onMaskGone = &onFreeTex;
	{
		std::shared_lock l(c.m);
		auto it = c.meshes.find(k);
		if (it != c.meshes.end()) return it->second.get();
	}
	std::unique_ptr<Mesh> m = build(t, uv);
	std::unique_lock l(c.m);
	auto [it, added] = c.meshes.try_emplace(k, std::move(m));
	return it->second.get();
}
// (a texture freed / re-imaged: its meshes go - a new texture may get the same address)
inline void onFreeTex(const void* t)
{
	Cache& c = cache();
	std::unique_lock l(c.m);
	bool any = false;
	for (auto it = c.meshes.begin(); it != c.meshes.end();)
		if (it->first.tex == t)
		{
			if (it->second) c.retired.push_back(std::move(it->second));
			it = c.meshes.erase(it);
			any = true;
		}
		else ++it;
	if (any) c.epoch.fetch_add(1, std::memory_order_relaxed);
}
inline uint32_t epoch()
{
	return cache().epoch.load(std::memory_order_relaxed);
}

// one mesh vertex on the slot's quad q at (s, t) (all four corner colours are equal); on an edge it is computed from that
// edge's two corners only
inline void vertexAt(ax::V3F_T2F_C4B& o, const ax::V3F_T2F_C4B* q, float s, float t)
{
	const ax::V3F_T2F_C4B &tl = q[0], &bl = q[1], &tr = q[2], &br = q[3];
	auto lerp2 = [](const ax::V3F_T2F_C4B& a, const ax::V3F_T2F_C4B& b, float f, ax::V3F_T2F_C4B& r) {
		if (f == 0.f) { r.position = a.position; r.texCoord = a.texCoord; return; }
		if (f == 1.f) { r.position = b.position; r.texCoord = b.texCoord; return; }
		r.position.x = a.position.x + (b.position.x - a.position.x) * f;
		r.position.y = a.position.y + (b.position.y - a.position.y) * f;
		r.position.z = a.position.z;
		r.texCoord.u = a.texCoord.u + (b.texCoord.u - a.texCoord.u) * f;
		r.texCoord.v = a.texCoord.v + (b.texCoord.v - a.texCoord.v) * f;
	};
	if (s == 0.f) lerp2(bl, tl, t, o);
	else if (s == 1.f) lerp2(br, tr, t, o);
	else if (t == 0.f) lerp2(bl, br, s, o);
	else if (t == 1.f) lerp2(tl, tr, s, o);
	else
	{
		o.position.x = bl.position.x + (br.position.x - bl.position.x) * s + (tl.position.x - bl.position.x) * t;
		o.position.y = bl.position.y + (br.position.y - bl.position.y) * s + (tl.position.y - bl.position.y) * t;
		o.position.z = bl.position.z;
		o.texCoord.u = bl.texCoord.u + (br.texCoord.u - bl.texCoord.u) * s + (tl.texCoord.u - bl.texCoord.u) * t;
		o.texCoord.v = bl.texCoord.v + (br.texCoord.v - bl.texCoord.v) * s + (tl.texCoord.v - bl.texCoord.v) * t;
	}
	o.color = bl.color;
}
}  // namespace odmesh
