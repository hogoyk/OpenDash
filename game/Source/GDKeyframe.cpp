#include "GDKeyframe.h"
#include "PlayLayer.h"   // gdEasedValue (GameToolbox::getEasedValue)


#include <algorithm>
#include <cmath>

namespace gdkf {
static inline float easeValue(int easing, float rate, float t) { return PlayLayer::gdEasedValue(t, easing, rate); }

// ---------------------------------------------------------------- tk::spline
namespace {

// internal::band_matrix (IDA :727607 lu_decompose, :727770 l_solve, :727822 r_solve).
struct BandMatrix {
    std::vector<std::vector<double>> upper, lower;   // upper[k][i] = A(i, i+k), lower[k][i] = A(i, i-k)
    int n = 0;
    BandMatrix(int dim, int nUpper, int nLower) : n(dim) {
        upper.assign(static_cast<size_t>(nUpper) + 1, std::vector<double>(static_cast<size_t>(dim), 0.0));
        lower.assign(static_cast<size_t>(nLower) + 1, std::vector<double>(static_cast<size_t>(dim), 0.0));
    }
    int numUpper() const { return static_cast<int>(upper.size()) - 1; }
    int numLower() const { return static_cast<int>(lower.size()) - 1; }
    double& at(int i, int j) {
        int const k = j - i;
        return k >= 0 ? upper[static_cast<size_t>(k)][static_cast<size_t>(i)] : lower[static_cast<size_t>(-k)][static_cast<size_t>(i)];
    }
    double& savedDiag(int i) { return lower[0][static_cast<size_t>(i)]; }
    void luDecompose() {
        for (int i = 0; i < n; ++i) {
            savedDiag(i) = 1.0 / at(i, i);
            int const jMin = std::max(0, i - numLower());
            int const jMax = std::min(n - 1, i + numUpper());
            for (int j = jMin; j <= jMax; ++j) at(i, j) *= savedDiag(i);
            at(i, i) = 1.0;
        }
        for (int k = 0; k < n; ++k) {
            int const iMax = std::min(n - 1, k + numLower());
            for (int i = k + 1; i <= iMax; ++i) {
                double const x = -at(i, k) / at(k, k);
                at(i, k) = -x;
                int const jMax = std::min(n - 1, k + numUpper());
                for (int j = k + 1; j <= jMax; ++j) at(i, j) = at(i, j) + x * at(k, j);
            }
        }
    }
    std::vector<double> luSolve(std::vector<double> const& b) {
        luDecompose();
        std::vector<double> y(static_cast<size_t>(n)), x(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            double sum = 0.0;
            for (int j = std::max(0, i - numLower()); j < i; ++j) sum = sum + at(i, j) * y[static_cast<size_t>(j)];
            y[static_cast<size_t>(i)] = b[static_cast<size_t>(i)] * savedDiag(i) - sum;
        }
        for (int i = n - 1; i >= 0; --i) {
            double sum = 0.0;
            int const jStop = std::min(n - 1, i + numUpper());
            for (int j = i + 1; j <= jStop; ++j) sum = sum + at(i, j) * x[static_cast<size_t>(j)];
            x[static_cast<size_t>(i)] = (y[static_cast<size_t>(i)] - sum) / at(i, i);
        }
        return x;
    }
};

}  // namespace

// set_points for type cspline (30) with both boundaries "second derivative = 0" (2).
void TkSpline::setPoints(std::vector<double> const& xs, std::vector<double> const& ys) {
    x = xs; y = ys;
    int const n = static_cast<int>(xs.size());
    valid = n >= 3;
    if (!valid) return;
    int const last = n - 1;
    double const third = 1.0 / 3.0, twoThirds = 2.0 / 3.0;
    BandMatrix A(n, 1, 1);
    std::vector<double> rhs(static_cast<size_t>(n), 0.0);
    for (int j = 1; j < last; ++j) {
        size_t const u = static_cast<size_t>(j);
        A.at(j, j - 1) = (xs[u] - xs[u - 1]) * third;
        A.at(j, j) = (xs[u + 1] - xs[u - 1]) * twoThirds;
        A.at(j, j + 1) = (xs[u + 1] - xs[u]) * third;
        rhs[u] = (ys[u + 1] - ys[u]) / (xs[u + 1] - xs[u]) - (ys[u] - ys[u - 1]) / (xs[u] - xs[u - 1]);
    }
    A.at(0, 0) = 2.0;
    A.at(0, 1) = 0.0;
    rhs[0] = 0.0;
    A.at(last, last) = 2.0;
    A.at(last, n - 2) = 0.0;
    rhs[static_cast<size_t>(last)] = 0.0;
    c = A.luSolve(rhs);
    d.assign(static_cast<size_t>(n), 0.0);
    b.assign(static_cast<size_t>(n), 0.0);
    for (int k = 0; k < last; ++k) {
        size_t const u = static_cast<size_t>(k);
        double const h = xs[u + 1] - xs[u];
        d[u] = (c[u + 1] - c[u]) * third / h;
        b[u] = (ys[u + 1] - ys[u]) / h - (c[u] + c[u] + c[u + 1]) * third * h;
    }
    size_t const L = static_cast<size_t>(last);
    double const h = xs[L] - xs[L - 1];
    d[L] = 0.0;
    // exactly the compiled expression order: (2c)h + (3d)h h + b
    b[L] = (c[L - 1] + c[L - 1]) * h + d[L - 1] * 3.0 * h * h + b[L - 1];
    c0 = c[0];   // left boundary is not "first derivative"
}

double TkSpline::operator()(double t) const {
    if (!valid) return 0.0;
    size_t const n = x.size();
    // find_closest: the last knot not greater than t (0 below the first)
    size_t idx = static_cast<size_t>(std::upper_bound(x.begin(), x.end(), t) - x.begin());
    idx = idx > 0 ? idx - 1 : 0;
    double const h = t - x[idx];
    double v, y0;
    if (t < x[0]) {
        v = b[0] + h * c0;
        y0 = y[0];
    } else if (t > x[n - 1]) {
        v = b[n - 1] + h * c[n - 1];
        y0 = y[n - 1];
    } else {
        v = b[idx] + (c[idx] + h * d[idx]) * h;
        y0 = y[idx];
    }
    return y0 + v * h;
}

// ---------------------------------------------------------------- createKeyframeCommand
namespace {

// normalizeKeyframeValues (IDA :474067): a keyframe stored as a flip (rotations X and Y 180
// apart, or both scales negative) becomes one rotation with the sign on a scale.
void normalizeKeyframeValues(double& sx, double& sy, double& rx, double& ry) {
    double const v4 = rx, v5 = ry;
    double const v6 = std::fabs(rx - ry);
    if (v6 <= 179.999 || v6 >= 180.001) {
        if (sx < 0.0 && sy < 0.0) {
            if (v4 <= 0.0) { rx = v4 + 180.0; ry = ry + 180.0; }
            else { rx = v4 - 180.0; ry = ry - 180.0; }
            sx = -sx;
            sy = -sy;
        }
    } else if (std::fabs(v4) > std::fabs(v5)) {
        rx = v4 <= 0.0 ? v4 + 180.0 : v4 - 180.0;
        sy = -sy;
    } else {
        ry = v5 <= 0.0 ? v5 + 180.0 : v5 - 180.0;
        sx = -sx;
    }
}

// KeyframeObject::setupSpline (IDA :712205) over a run of keyframes (pointers into the list).
void setupSpline(std::vector<KfObj*> const& run) {
    size_t const n = run.size();
    if (n <= 2) return;
    std::vector<double> xs(n), ys(n), ts(n);
    for (size_t k = 0; k < n; ++k) {
        if (k == 0) { xs[0] = 0.0; ys[0] = 0.0; ts[0] = 0.0; continue; }
        KfObj const* cur = run[k];
        KfObj const* prev = run[k - 1];
        xs[k] = xs[k - 1] + static_cast<double>(cur->dx);
        ys[k] = ys[k - 1] + static_cast<double>(cur->dy);
        double const dt = prev->duration <= 0.00001 ? 0.00001 : prev->duration;
        ts[k] = ts[k - 1] + dt;
    }
    KfObj* first = run[0];
    first->splX.setPoints(ts, xs);
    first->splY.setPoints(ts, ys);
    first->splineTotal = ts[n - 1];
}

}  // namespace

KfCommand buildKfCommand(KfAnim const& anim, float posXMod, float posYMod, float rotMod,
                         float scaleXMod, float scaleYMod, float timeMod) {
    KfCommand cmd;
    auto const& src = anim.keys;
    if (src.empty()) return cmd;
    float const tm = timeMod < 0.0001f ? 0.0001f : timeMod;
    std::vector<KfObj>& ks = cmd.keys;
    ks.reserve(src.size() + 1);
    // the running values of the loop (IDA names in brackets)
    float firstX = 0.f, firstY = 0.f;        // v107/v108: the first keyframe's position
    float prevX = 0.f, prevY = 0.f;          // v109: the previous keyframe's (modded) position
    double firstSX = 1.0, firstSY = 1.0;     // v17/v18: the first keyframe's scale (float in the game)
    float firstRot = 0.f;                    // v102
    double prevSX = 1.0, prevSY = 1.0, prevRot = 0.0;   // v15/v16/v19
    KfKey const* prevKey = nullptr;          // v38
    size_t prevIdx = 0;                      // v14
    bool closing = false;                    // v100
    size_t i = 0;
    for (;;) {
        if (i >= src.size()) break;
        KfKey const& k = src[i];
        ks.emplace_back();
        KfObj& o = ks.back();
        float px = k.x, py = k.y;
        double sx = k.scaleX, sy = k.scaleY, rx = k.rotX, ry = k.rotY;
        normalizeKeyframeValues(sx, sy, rx, ry);
        double rot = rx;
        // the first-keyframe branch is taken for SOURCE index 0 - which includes the copy of
        // key 0 a closed loop appends at the end (IDA: `if (v37)`)
        bool const firstEntry = i == 0;
        if (!firstEntry) {
            if (posXMod != 1.f) px = firstX + (px - firstX) * posXMod;
            if (posYMod != 1.f) py = firstY + (py - firstY) * posYMod;
            if (scaleXMod != 1.f) sx = firstSX + (sx - firstSX) * scaleXMod;
            if (scaleYMod != 1.f) sy = firstSY + (sy - firstSY) * scaleYMod;
            if (rotMod != 1.f) rot = static_cast<double>(firstRot) + (rx - static_cast<double>(firstRot)) * rotMod;
            sx = sx / firstSX;
            sy = sy / firstSY;
        } else {
            firstX = px; firstY = py;
            firstRot = static_cast<float>(rot);
            firstSX = static_cast<double>(static_cast<float>(sx));
            firstSY = static_cast<double>(static_cast<float>(sy));
            sx = 1.0; sy = 1.0;
        }
        o.dx = px; o.dy = py;
        o.ax = px; o.ay = py;
        o.scaleX = sx; o.scaleY = sy;
        double const revs = static_cast<double>(360 * k.revolutions);
        o.rot = rot + revs;
        o.duration = static_cast<double>(tm * k.duration);
        o.easing = k.easing;
        o.easingRate = k.easingRate;
        o.curve = k.curve;
        o.timeMode = k.timeMode;
        o.lineOpacity = k.lineOpacity;
        bool const closeHere = k.closeLoop;
        KfObj* prevObj = prevKey ? &ks[prevIdx] : nullptr;
        if (prevKey && prevKey->x == k.x && prevKey->y == k.y) prevObj->curve = false;
        bool ref = false;
        if (i != 0) ref = closeHere || i + 1 < src.size();
        o.refOnly = k.referenceOnly && ref;
        if (prevObj) {
            o.dx = px - prevX;
            o.dy = py - prevY;
            o.scaleX = o.scaleX - prevSX;
            o.scaleY = o.scaleY - prevSY;
            double const v61 = o.rot - prevRot;
            double const v62 = v61 - revs;
            o.rot = v61;
            if (v62 > 180.0 || (v62 > 0.0 && k.direction == 2)) o.rot = v61 - 360.0;
            else if (v62 < -180.0 || (v62 < 0.0 && k.direction == 1)) o.rot = v61 + 360.0;
            prevObj->spawnGroup = k.spawnGroup;
            prevObj->proximity = k.proximity;
            prevObj->spawnDelay = k.spawnDelay;
        }
        prevX = px; prevY = py;
        prevSX = sx; prevRot = rot; prevSY = sy;
        if (closing) break;
        size_t next = i + 1;
        if (i + 1 == src.size()) {
            if (closeHere) { closing = true; next = 0; }
        }
        prevIdx = ks.size() - 1;
        prevKey = &k;
        i = next;
    }
    // Runs of reference-only keyframes: their time spread evenly (time mode 1) or by the
    // distance covered (2), and a run eased as one (segTotal) when its anchor has an easing.
    {
        double sum = 0.0;
        KfObj* anchor = nullptr;
        std::vector<KfObj*> run;
        for (auto& o : ks) {
            if (!o.refOnly) {
                if (!run.empty() && anchor) {
                    run.push_back(&o);
                    double const total = anchor->duration;
                    if (anchor->timeMode == 1) {
                        size_t const m = run.size() - 1;
                        for (size_t j = 0; j < m; ++j) run[j]->duration = total / static_cast<double>(m);
                        sum = 0.0;
                    } else if (anchor->timeMode == 2) {
                        size_t const m = run.size() - 1;
                        double const even = total / static_cast<double>(static_cast<unsigned>(m));
                        double dist = 0.0;
                        for (size_t j = 0; j < m; ++j) {
                            float const ddx = run[j + 1]->ax - run[j]->ax, ddy = run[j + 1]->ay - run[j]->ay;
                            float const dd = std::sqrt(ddx * ddx + ddy * ddy);
                            dist = dist + dd;
                            run[j]->duration = dd;
                        }
                        for (size_t j = 0; j < m; ++j)
                            run[j]->duration = dist == 0.0 ? even : run[j]->duration / dist * total;
                        sum = 0.0;
                    }
                    if (anchor->easing > 0) anchor->segTotal = total + sum;
                }
                sum = 0.0;
                anchor = &o;
                run.clear();
                continue;
            }
            if (run.empty()) run.push_back(anchor);
            run.push_back(&o);
            sum = sum + o.duration;
        }
    }
    for (size_t k = 0; k + 1 < ks.size(); ++k) cmd.total = cmd.total + ks[k].duration;
    // Spline runs: consecutive curved keyframes (not the last) plus the one that ends them.
    {
        std::vector<KfObj*> run;
        size_t const n = ks.size();
        for (size_t k = 0; k < n; ++k) {
            if (ks[k].curve && k < n - 1) { run.push_back(&ks[k]); continue; }
            if (!run.empty()) {
                if (run.size() <= 1) {
                    for (KfObj* o : run) o->curve = false;
                } else {
                    run.push_back(&ks[k]);
                    setupSpline(run);
                }
                run.clear();
            }
        }
    }
    cmd.valid = ks.size() >= 2;
    for (size_t k = 1; k < ks.size(); ++k) {
        if (ks[k].rot != 0.0) cmd.anyRot = true;
        if (ks[k].scaleX != 0.0 || ks[k].scaleY != 0.0) cmd.anyScale = true;
        if (ks[k].dx != 0.f || ks[k].dy != 0.f) cmd.anyMove = true;
    }
    KfPose const end = evalKfCommand(cmd, cmd.total + 1.0);
    cmd.endDx = end.dx; cmd.endDy = end.dy;
    cmd.endRot = end.rot; cmd.endScaleX = end.scaleX; cmd.endScaleY = end.scaleY;
    return cmd;
}

// ---------------------------------------------------------------- the step
double kfTimelinePos(KfCommand const& cmd, double elapsed) {
    auto const& ks = cmd.keys;
    int const n = static_cast<int>(ks.size());
    if (n < 2) return elapsed;
    int const last = n - 1, penult = n - 2;
    int seg = 0;
    double rest = elapsed, t = 0.0;
    while (seg < last) {
        KfObj const* at = &ks[static_cast<size_t>(seg)];
        double const st = at->segTotal;
        if (st > 0.0 && rest < st) {
            double const r = rest / st;
            rest = static_cast<double>(easeValue(at->easing, at->easingRate, static_cast<float>(r))) * st;
        }
        double const du = at->duration;
        if (rest < du || seg == penult) { t = t + rest; break; }
        rest = rest - du;
        ++seg;
        t = t + du;
    }
    return t;
}

// The `case 5` of GJEffectManager::updateEffects (IDA :486386) at a given elapsed time.
KfPose evalKfCommand(KfCommand const& cmd, double elapsed) {
    KfPose out;
    auto const& ks = cmd.keys;
    int const n = static_cast<int>(ks.size());
    if (n < 2) return out;
    int const last = n - 1;          // v121
    int const penult = n - 2;        // v53
    // 1: which segment, with a reference-only run eased as a whole (segTotal)
    int seg = 0;                     // v48
    KfObj const* at = nullptr;       // v49
    double rest = elapsed;           // v52
    double t = 0.0;                  // v50
    while (seg < last) {
        at = &ks[static_cast<size_t>(seg)];
        double const st = at->segTotal;
        if (st > 0.0 && rest < st) {
            double const r = rest / st;
            rest = static_cast<double>(easeValue(at->easing, at->easingRate, static_cast<float>(r))) * st;
        }
        double const du = at->duration;
        if (rest < du || seg == penult) { t = t + rest; break; }
        rest = rest - du;
        ++seg;
        t = t + du;
    }
    // 2: accumulate the passed segments and the fraction of the current one
    float px = 0.f, py = 0.f;        // v131/v132
    double sx = 1.0, sy = 1.0, rot = 0.0;   // v63/v58/v62
    bool splined = false;            // v124
    for (int j = 0; j < last; ++j) {
        KfObj const& cur = ks[static_cast<size_t>(j)];
        KfObj const& nxt = ks[static_cast<size_t>(j) + 1];
        bool v67 = false;
        double const stot = cur.splineTotal;
        if (stot > 0.0 && t < stot) {
            double v69 = t;
            if (at) {
                if (rest >= at->duration || at->easing <= 0 || at->refOnly) {
                    v69 = t;
                    v67 = false;
                } else if (at->segTotal > 0.0) {
                    v69 = t;
                } else {
                    double const r = rest / at->duration;
                    float const e = easeValue(at->easing, at->easingRate, static_cast<float>(r));
                    v67 = at->proximity;
                    v69 = t - rest + static_cast<double>(e) * at->duration;
                    if (at->proximity) v67 = e > 0.95f;
                }
            }
            px = static_cast<float>(static_cast<double>(px) + cur.splX(v69));
            py = static_cast<float>(static_cast<double>(py) + cur.splY(v69));
            splined = true;
        }
        bool const running = j == last - 1 && elapsed < cmd.total;
        // 2.2081 prepareMoveActions case 5 (0x25f3f0): keep this exact double / float mix (float sums drift by an ulp)
        double frac;
        if (t >= cur.duration && !running) {
            frac = 1.0;
        } else {
            frac = t / cur.duration;
            if (cur.easing > 0 && !cur.refOnly && cur.segTotal <= 0.0)
                frac = static_cast<double>(easeValue(cur.easing, cur.easingRate, static_cast<float>(frac)));
            (void)v67;
        }
        if (!splined) {
            px = static_cast<float>(static_cast<double>(nxt.dx) * frac + static_cast<double>(px));
            py = static_cast<float>(static_cast<double>(nxt.dy) * frac + static_cast<double>(py));
        }
        sx = sx + frac * nxt.scaleX;
        sy = sy + frac * nxt.scaleY;
        rot = rot + frac * nxt.rot;
        if (t < cur.duration) break;
        t = t - cur.duration;
    }
    out.dx = px; out.dy = py;
    out.rot = rot; out.scaleX = sx; out.scaleY = sy;
    return out;
}

}  // namespace gdkf
