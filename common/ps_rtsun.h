// 1.6.29: Rockstar's real-time CJ / car shadow aimed along the SAME light as the TyFMCGFX world shadows (the Real Shadow Sun approach).
//
// What libRealShadowSun.so 2.7 does (studied from its exported hook names, log strings and disassembly - none of its code is used):
//   - CTimeCycle::Update: takes the game sun (CTimeCycle::m_VectorToSun), clamps its elevation to MinElev..MaxElev, swaps to the moon
//     at night, and turns that into the ped shadow front / side / displacement values;
//   - CShadows::StoreRealTimeShadow + StoreShadowForPedObject: the six front / side / displacement floats are replaced by those values;
//   - CRealTimeShadow::SetLightProperties: the light azimuth / elevation (from which Rockstar renders CJ / the car into the shadow
//     texture) are replaced by the clamped sun / moon angles.
// Why it matters here: Rockstar aims the silhouette at the raw game sun. At sunrise / sunset that sun is almost flat (the shadow is
// stretched across the whole map), at night it is below the ground (inverted, blocky pixel shadow), and in between it does not point
// the same way as the TyFMCGFX world shadows (two shadows that disagree). Now both use pslight::FromSun with the same settings.
//
// Written new: the six values follow CShadows::CalcPedShadowValues (gta-reversed), the angles follow CShadows::StoreRealTimeShadow
// (atan2(-x,-y), -atan2(x,-z)). Units / argument order of the mobile build are not assumed: the original arguments are compared with
// what the RAW game sun gives, and only the difference (our light - game sun) is applied, so a different convention is left untouched.
#pragma once
#include <math.h>
#include "ps_lightdir.h"

namespace psrt {

struct Six { float dx, dy, fx, fy, sx, sy; };

// gta-reversed CShadows::CalcPedShadowValues - toSun = vector TOWARD the light
inline bool PedValues(const float* toSun, Six& o)
{
    const float d = sqrtf(toSun[0] * toSun[0] + toSun[1] * toSun[1]);
    if (!(d > 1e-4f)) return false;
    const float r = 1.f / d, m = (d + 1.f) * r;
    o.fx = -toSun[0] * m * 0.5f; o.fy = -toSun[1] * m * 0.5f;
    o.sx = -toSun[1] * r * 0.5f; o.sy = toSun[0] * r * 0.5f;
    o.dx = -toSun[0] * 0.5f;     o.dy = -toSun[1] * 0.5f;
    return true;
}
inline float Az(const float* s) { return atan2f(-s[0], -s[1]); }      // radians
inline float El(const float* s) { return -atan2f(s[0], -s[2]); }
inline float WrapPi(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }

struct State {
    float game[3] = { 0.f, 0.f, 1.f };   // raw CTimeCycle::m_VectorToSun
    float ours[3] = { 0.f, 0.f, 1.f };   // clamped sun / moon (same as the world shadow map)
    bool  valid = false;
    unsigned argsReplaced = 0, argsKept = 0, lightReplaced = 0, lightKept = 0, deg = 0, rad = 0;
    float lastAzIn = 0.f, lastElIn = 0.f, lastAzOut = 0.f, lastElOut = 0.f;
};
static State S;

// once per frame (game thread)
inline void Update(const float* vecToSun, const pslight::Params& p, bool enabled)
{
    S.valid = false;
    if (!enabled || !vecToSun || !isfinite(vecToSun[0]) || !isfinite(vecToSun[1]) || !isfinite(vecToSun[2])) return;
    const float l = sqrtf(vecToSun[0] * vecToSun[0] + vecToSun[1] * vecToSun[1] + vecToSun[2] * vecToSun[2]);
    if (!(l > 1e-4f)) return;
    for (int i = 0; i < 3; ++i) S.game[i] = vecToSun[i] / l;
    const pslight::Result r = pslight::FromSun(S.game, p);
    for (int i = 0; i < 3; ++i) S.ours[i] = r.dir[i];
    S.valid = true;
}

inline bool Near(float a, float b, float tol) { return fabsf(a - b) <= tol + 0.02f * fabsf(b); }

// The six shadow floats of StoreRealTimeShadow / StoreShadowForPedObject (in place). Replaced only when they really are the
// sun-derived values in (disp, front, side) order; otherwise (a script / cutscene passing its own) they stay.
inline void Args(float& a, float& b, float& c, float& d, float& e, float& f)
{
    if (!S.valid) return;
    Six g, o;
    if (!PedValues(S.game, g) || !PedValues(S.ours, o)) return;
    const float t = 0.05f;
    if (Near(a, g.dx, t) && Near(b, g.dy, t) && Near(c, g.fx, t) && Near(d, g.fy, t) && Near(e, g.sx, t) && Near(f, g.sy, t))
    { a = o.dx; b = o.dy; c = o.fx; d = o.fy; e = o.sx; f = o.sy; ++S.argsReplaced; }
    else ++S.argsKept;
}

// CRealTimeShadow::SetLightProperties(az, el, update): apply (ours - game) in whatever unit the build uses.
inline void Light(float& az, float& el)
{
    if (!S.valid || !isfinite(az) || !isfinite(el)) return;
    S.lastAzIn = az; S.lastElIn = el;
    const float gA = Az(S.game), gE = El(S.game), oA = Az(S.ours), oE = El(S.ours);
    const float errRad = fabsf(WrapPi(az - gA));
    const float errDeg = fabsf(WrapPi((az - gA * 57.29578f) * 0.0174533f));
    const float tol = 0.06f;   // ~3.4 degrees
    float k;
    if (errDeg <= tol && errDeg <= errRad) { k = 57.29578f; ++S.deg; }
    else if (errRad <= tol) { k = 1.f; ++S.rad; }
    else { ++S.lightKept; return; }   // not the sun-based call (or another convention): leave it
    az += WrapPi(oA - gA) * k;
    el += WrapPi(oE - gE) * k;
    S.lastAzOut = az; S.lastElOut = el;
    ++S.lightReplaced;
}

} // namespace psrt
