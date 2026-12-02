// 1.6.2 [SunShadows] the game's OWN shadows (peds, cars, objects, real-time ped shadows) follow the real sun.
//
// Idea taken from studying "Real Shadow Sun" (net.ytmodol.realshadowsun, closed source, no licence - nothing of it is copied here):
// GTA SA draws its classic projected shadows with three 2D vectors from the time cycle - ShadowFront (the length direction),
// ShadowSide (the width direction) and ShadowDisplacement (offset from the caster). On mobile they are reached through
// CTimeCycle::ValueProxy_m_fShadow*::m_Pointer and are indexed by CTimeCycle::m_CurrentStoredValue, like m_VectorToSun.
// Right after the game's CTimeCycle::Update we rotate them so the shadow points away from the sun in CTimeCycle::m_VectorToSun,
// keep the game's own lengths (scaled by Length / Width), and let low sun make long shadows. Our own code; GPU independent,
// so it works on every 32-bit and 64-bit device, also where the shadow-map receivers cannot be compiled.
#pragma once
#include <math.h>
#include <string.h>

namespace pssun {

struct State {
    float** proxy[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };   // front x/y, side x/y, displacement x/y
    float*  direct[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };   // fallback: plain arrays (other builds)
    bool    ok = false;
    int     mode = 0, foundProxy = 0, foundDirect = 0;               // 1.6.4: 1 = ValueProxy pointers, 2 = plain float[16] arrays (log)
    int     applied = 0, skipped = 0, bad = 0;
    float   lastFront[2] = { 0, 0 };
    float   written[6] = { 0, 0, 0, 0, 0, 0 }; float orig[6] = { 0, 0, 0, 0, 0, 0 }; bool haveWritten = false;
    float   lastK = 1.f, lastFade = 1.f;
};
inline State& S() { static State s; return s; }

template <class GetSym> inline bool Init(GetSym get)
{
    static const char* const kProxy[6] = {
        "_ZN10CTimeCycle26ValueProxy_m_fShadowFrontX9m_PointerE", "_ZN10CTimeCycle26ValueProxy_m_fShadowFrontY9m_PointerE",
        "_ZN10CTimeCycle25ValueProxy_m_fShadowSideX9m_PointerE",  "_ZN10CTimeCycle25ValueProxy_m_fShadowSideY9m_PointerE",
        "_ZN10CTimeCycle33ValueProxy_m_fShadowDisplacementX9m_PointerE", "_ZN10CTimeCycle33ValueProxy_m_fShadowDisplacementY9m_PointerE" };
    // 1.6.4 fix: these were mis-mangled in 1.6.2/1.6.3 (14/13/21 instead of 15/14/22 characters), so builds without the
    //   ValueProxy symbols (the 32-bit game) always logged "shadow vector symbols not in this game build". Plain float[16] statics.
    static const char* const kDirect[6] = {
        "_ZN10CTimeCycle15m_fShadowFrontXE", "_ZN10CTimeCycle15m_fShadowFrontYE", "_ZN10CTimeCycle14m_fShadowSideXE",
        "_ZN10CTimeCycle14m_fShadowSideYE", "_ZN10CTimeCycle22m_fShadowDisplacementXE", "_ZN10CTimeCycle22m_fShadowDisplacementYE" };
    State& s = S();
    int np = 0, nd = 0;
    for (int i = 0; i < 6; ++i) { s.proxy[i] = (float**)get(kProxy[i]); s.direct[i] = (float*)get(kDirect[i]); np += s.proxy[i] != nullptr; nd += s.direct[i] != nullptr; }
    s.ok = np == 6 || nd == 6;
    s.mode = np == 6 ? 1 : (nd == 6 ? 2 : 0); s.foundProxy = np; s.foundDirect = nd;
    if (np != 6) for (int i = 0; i < 6; ++i) s.proxy[i] = nullptr;
    return s.ok;
}

inline float* Slot(int k, int idx)
{
    State& s = S();
    float* base = s.proxy[k] ? *s.proxy[k] : s.direct[k];
    return base ? base + idx : nullptr;
}

// vecToSun = CTimeCycle::m_VectorToSun (CVector[16]), idx = m_CurrentStoredValue. length / width: 1 = the game's own size.
// 1.6.3 low-sun tuning:
//  * the stretch is the real cot(elevation) relative to ~35 degrees, with a soft knee up to lowMax (default 2.0, was a hard 2.4 cap)
//  * width eases to lowWidth (default 0.85) of its size when the stretch is at its maximum, so long shadows read as long, not as big blobs
//  * the displacement (offset from the caster) grows at most 1.25x, so long shadows stay attached to the feet / wheels
//  * between 7 and 2 degrees of elevation everything blends back to the game's own vectors: no jump when the sun sets
inline float Smooth01(float x) { x = x < 0.f ? 0.f : (x > 1.f ? 1.f : x); return x * x * (3.f - 2.f * x); }
// blend two 2D vectors by angle (shortest way) and length, so the shadow turns and shrinks smoothly instead of collapsing
inline void BlendVec(const float* a, const float* b, float t, float* ox, float* oy)
{
    if (t >= 1.f) { *ox = b[0]; *oy = b[1]; return; }
    if (t <= 0.f) { *ox = a[0]; *oy = a[1]; return; }
    const float la = sqrtf(a[0] * a[0] + a[1] * a[1]), lb = sqrtf(b[0] * b[0] + b[1] * b[1]);
    if (la < 1e-5f || lb < 1e-5f) { *ox = a[0] + (b[0] - a[0]) * t; *oy = a[1] + (b[1] - a[1]) * t; return; }
    const float aa = atan2f(a[1], a[0]); float d = atan2f(b[1], b[0]) - aa;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    const float ang = aa + d * t, len = la + (lb - la) * t;
    *ox = cosf(ang) * len; *oy = sinf(ang) * len;
}

// 1.6.11: lightDir (optional) = the clamped sun / moon direction from ps_lightdir.h - then the game's shadows also turn to the moon at night
inline void Apply(const float* vecToSun, const int* pIdx, float length, float width, bool lowSunLong, float lowMax = 2.f, float lowWidth = 0.85f, const float* lightDir = nullptr)
{
    State& s = S();
    if (!s.ok || !vecToSun || !pIdx) { ++s.skipped; return; }
    const int idx = *pIdx;
    if (idx < 0 || idx >= 16) { ++s.skipped; return; }
    const float* sun = lightDir ? lightDir : vecToSun + idx * 3;
    if (!isfinite(sun[0]) || !isfinite(sun[1]) || !isfinite(sun[2])) { ++s.skipped; return; }
    float hx = sun[0], hy = sun[1]; const float hl = sqrtf(hx * hx + hy * hy);
    if (hl < 1e-4f) { ++s.skipped; return; }                                        // sun straight overhead: no direction to follow
    const float elDeg = atan2f(sun[2], hl) * 57.29578f;                               // works for unnormalised vectors too
    if (elDeg < 2.f) { ++s.skipped; s.haveWritten = false; return; }                 // night / below the horizon: the game's own (moon / lamps)
    if (elDeg > 88.f) { ++s.skipped; return; }
    hx /= hl; hy /= hl;
    float* p[6];
    for (int k = 0; k < 6; ++k) { p[k] = Slot(k, idx); if (!p[k]) { ++s.skipped; return; } }
    float v[6];
    for (int k = 0; k < 6; ++k) { v[k] = *p[k]; if (!isfinite(v[k]) || fabsf(v[k]) > 50.f) { if (++s.bad > 30) s.ok = false; return; } }
    // the game normally writes fresh values in every Update; if it did not (still our numbers), reuse the game's last own values,
    // otherwise the scaling would compound frame after frame
    if (!(s.haveWritten && memcmp(v, s.written, sizeof(v)) == 0)) memcpy(s.orig, v, sizeof(v));
    const float* o = s.orig;
    float fl = sqrtf(o[0] * o[0] + o[1] * o[1]), sl = sqrtf(o[2] * o[2] + o[3] * o[3]); const float dl = sqrtf(o[4] * o[4] + o[5] * o[5]);
    if (fl < 0.05f) fl = 1.f;
    if (sl < 0.05f) sl = 1.f;
    float k = 1.f, lowT = 0.f;
    if (lowSunLong)
    {
        if (lowMax < 1.f) lowMax = 1.f;
        const float r = 0.7002f / tanf(elDeg * 0.0174533f);                              // cot(el) / cot(35 deg)
        if (r > 1.f) { k = lowMax > 1.001f ? 1.f + (lowMax - 1.f) * tanhf((r - 1.f) / (lowMax - 1.f)) : 1.f; lowT = lowMax > 1.001f ? (k - 1.f) / (lowMax - 1.f) : 0.f; }
        else k = r < 0.75f ? 0.75f : r;                                               // high sun: a bit shorter, never a dot
    }
    const float fade = Smooth01((elDeg - 2.f) / 5.f);                                // 0 at 2 deg, 1 from 7 deg
    const float F = fl * length * k, W = sl * width * (1.f + (lowWidth - 1.f) * lowT), Dd = dl * (k < 1.25f ? k : 1.25f);
    const float ours[6] = { -hx * F, -hy * F, -hy * W, hx * W, -hx * Dd, -hy * Dd };   // away from the sun; side perpendicular
    for (int j = 0; j < 6; j += 2) BlendVec(o + j, ours + j, fade, p[j], p[j + 1]);
    for (int j = 0; j < 6; ++j) s.written[j] = *p[j];
    s.haveWritten = true;
    s.lastFront[0] = *p[0]; s.lastFront[1] = *p[1]; s.lastK = k; s.lastFade = fade;
    ++s.applied;
}

} // namespace pssun
