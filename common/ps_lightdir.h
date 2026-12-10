// TyFMCGFX 1.6.11 - the direction shadows are cast from (sun by day, moon by night), like Real Shadow Sun behaves.
//
// Evidence: Real Shadow Sun's own log (same phone, Mali-G57, 2.00 32-bit) never turns its shadows off. At 03:24 it logs
// "BULAN" (moon) with elevation 29.8 deg, during the day "MATAHARI" (sun), and its config has MinElev=12 MaxElev=78 NightShadows=1.
// TyFMCGFX switched its shadow off below the horizon ("sun below the horizon - shadows off" for the whole night test).
// Own code: only the behaviour (clamped elevation, moon at night, never off) was taken from that log and its ini keys.
#pragma once
#include <math.h>

namespace pslight {

struct Params { float minElevDeg = 12.f, maxElevDeg = 78.f, moonMaxElevDeg = 60.f; bool night = true; float nightStrength = 0.35f; };
struct Result { float dir[3] = { 0.f, 0.f, 1.f }; float strength = 0.f; bool moon = false; float elevDeg = 0.f; };

inline float Smooth01(float x) { x = x < 0.f ? 0.f : (x > 1.f ? 1.f : x); return x * x * (3.f - 2.f * x); }

// sun = direction TOWARD the sun (any length). Returns the clamped light direction (toward the light) and a strength 0..1.
inline Result FromSun(const float* sun, const Params& p)
{
    Result r;
    if (!sun || !isfinite(sun[0]) || !isfinite(sun[1]) || !isfinite(sun[2])) return r;
    float x = sun[0], y = sun[1], z = sun[2];
    const float h = sqrtf(x * x + y * y);
    const float elSun = atan2f(z, h) * 57.29578f;
    r.moon = elSun < 0.f;
    if (r.moon) { x = -x; y = -y; z = -z; }                       // the moon sits roughly opposite the sun
    if (h > 1e-5f) { x /= h; y /= h; } else { x = 1.f; y = 0.f; }
    const float lo = p.minElevDeg < 1.f ? 1.f : p.minElevDeg;
    float hi = r.moon ? p.moonMaxElevDeg : p.maxElevDeg; if (hi < lo) hi = lo;
    float el = fabsf(elSun); el = el < lo ? lo : (el > hi ? hi : el);
    const float e = el * 0.0174533f;
    r.dir[0] = x * cosf(e); r.dir[1] = y * cosf(e); r.dir[2] = sinf(e);
    r.elevDeg = el;
    // a short fade through the horizon (sun -> moon swap), otherwise always on
    const float k = 0.45f + 0.55f * Smooth01(fabsf(elSun) / 3.f);   // 1.6.11: dips at the sun / moon swap but never reaches 0
    r.strength = r.moon ? (p.night ? p.nightStrength * k : 0.f) : k;
    return r;
}

} // namespace pslight
