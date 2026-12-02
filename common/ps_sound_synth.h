// TyFMCGFX 1.6.9 - the menu sound synthesizer (see ps_sound.h). Pure C++, no platform code: the mod uses it when a
// sounds/*.ogg file is missing, tools/gen_sounds.cpp uses it to write the shipped .ogg files.
#pragma once
#include "ps_sound.h"
#include <math.h>
#include <stdint.h>
#include <vector>

namespace pssnd {

namespace syn {
constexpr float kPI = 3.14159265358979f;
struct Rng { uint32_t s = 0x1234567u; float operator()() { s = s * 1664525u + 1013904223u; return ((s >> 9) * (1.f / 4194304.f)) * 2.f - 1.f; } };
inline float SmoothStep(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t); return t * t * (3.f - 2.f * t); }

// small Schroeder reverb (4 combs + 2 allpasses) - the "big room" of the console intros
inline void Reverb(std::vector<float>& x, float wet, float fb)
{
    const int cd[4] = { 1557, 1617, 1491, 1422 }, ad[2] = { 225, 556 };
    std::vector<float> out(x.size(), 0.f);
    for (int c = 0; c < 4; ++c)
    {
        std::vector<float> buf(cd[c] * 2, 0.f); const int d = cd[c] * 2; int i = 0; float lp = 0.f;
        for (size_t n = 0; n < x.size(); ++n) { float y = buf[i]; lp = y * 0.7f + lp * 0.3f; buf[i] = x[n] + lp * fb; i = (i + 1) % d; out[n] += y * 0.25f; }
    }
    for (int a = 0; a < 2; ++a)
    {
        std::vector<float> buf(ad[a] * 2, 0.f); const int d = ad[a] * 2; int i = 0;
        for (size_t n = 0; n < out.size(); ++n) { float b = buf[i]; float y = -out[n] + b; buf[i] = out[n] + b * 0.5f; i = (i + 1) % d; out[n] = y; }
    }
    for (size_t n = 0; n < x.size(); ++n) x[n] = x[n] * (1.f - wet * 0.5f) + out[n] * wet;
}
inline void Normalize(std::vector<float>& x, float peak)
{
    float m = 1e-6f; for (float v : x) m = fmaxf(m, fabsf(v));
    const float g = peak / m; for (float& v : x) v *= g;
    const int fade = kRate / 200; for (int i = 0; i < fade && i < (int)x.size(); ++i) x[x.size() - 1 - i] *= (float)i / fade;   // no click at the end
}
// one decaying blip with a pitch glide f0 -> f1 (PS2 cursor style: sine + a little 2nd harmonic)
inline void Blip(std::vector<float>& x, int start, float f0, float f1, float len, float tau, float amp)
{
    const int n = (int)(len * kRate); float ph = 0.f;
    for (int i = 0; i < n && start + i < (int)x.size(); ++i)
    {
        const float t = (float)i / kRate;
        const float f = f1 + (f0 - f1) * expf(-t / 0.012f);
        ph += 2.f * kPI * f / kRate;
        const float env = SmoothStep(0.f, 0.0015f, t) * expf(-t / tau);
        x[start + i] += amp * env * (sinf(ph) + 0.22f * sinf(ph * 2.f) + 0.06f * sinf(ph * 3.f));
    }
}
} // namespace syn

inline std::vector<float> Synth(int id)
{
    using namespace syn;
    std::vector<float> x;
    Rng rng;
    switch (id)
    {
    case PSSND_CLICK:
    {   // short bright tick: 1 ms noise transient + 1.9 kHz blip falling to 1.3 kHz
        x.assign(kRate * 70 / 1000, 0.f);
        for (int i = 0; i < kRate / 1000; ++i) x[i] += rng() * 0.35f * (1.f - (float)i / (kRate / 1000));
        Blip(x, 0, 1900.f, 1300.f, 0.07f, 0.014f, 0.9f);
        Normalize(x, 0.55f);
        break;
    }
    case PSSND_SELECT:
    case PSSND_BACK:
    {   // two-note blip, rising (select) or falling (back)
        x.assign(kRate * 150 / 1000, 0.f);
        const bool up = id == PSSND_SELECT;
        Blip(x, 0, up ? 990.f : 1480.f, up ? 880.f : 1320.f, 0.07f, 0.025f, 0.8f);
        Blip(x, kRate * 55 / 1000, up ? 1480.f : 990.f, up ? 1320.f : 880.f, 0.095f, 0.035f, 0.8f);
        Reverb(x, 0.12f, 0.55f);
        Normalize(x, 0.5f);
        break;
    }
    case PSSND_OPEN:
    {   // nostalgic console intro: soft Cmaj9 pad swelling in, detuned pairs (chorus), a shimmer an octave up, air noise rising
        const float len = 1.9f; x.assign((size_t)(kRate * len), 0.f);
        const float notes[6] = { 130.81f, 196.00f, 261.63f, 329.63f, 392.00f, 587.33f };   // C3 G3 C4 E4 G4 D5
        float lp = 0.f;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const float t = (float)i / kRate;
            const float env = SmoothStep(0.f, 0.45f, t) * expf(-fmaxf(0.f, t - 0.45f) / 0.75f);
            float v = 0.f;
            for (int k = 0; k < 6; ++k)
            {
                const float f = notes[k], g = 1.f / (1.f + k * 0.35f);
                v += g * (sinf(2.f * kPI * f * t) + sinf(2.f * kPI * f * 1.0035f * t + 0.7f)) * 0.5f;
            }
            const float shimmerEnv = SmoothStep(0.15f, 0.7f, t) * expf(-fmaxf(0.f, t - 0.7f) / 0.5f);
            v += 0.18f * shimmerEnv * sinf(2.f * kPI * 1174.66f * t) * (0.6f + 0.4f * sinf(2.f * kPI * 6.f * t));   // D6 with a gentle tremolo
            v += 0.10f * shimmerEnv * sinf(2.f * kPI * 1567.98f * t + 1.3f);                                         // G6
            const float k = 0.02f + 0.25f * SmoothStep(0.f, 0.9f, t);                                                 // air: low-passed noise opening up
            lp += (rng() - lp) * k;
            v += lp * 0.35f * SmoothStep(0.f, 0.6f, t) * expf(-fmaxf(0.f, t - 0.6f) / 0.35f);
            x[i] = v * env;
        }
        Reverb(x, 0.45f, 0.78f);
        Normalize(x, 0.6f);
        break;
    }
    case PSSND_CLOSE:
    default:
    {   // short soft falling chord
        const float len = 0.45f; x.assign((size_t)(kRate * len), 0.f);
        const float notes[3] = { 523.25f, 392.00f, 261.63f };
        for (size_t i = 0; i < x.size(); ++i)
        {
            const float t = (float)i / kRate; float v = 0.f;
            for (int k = 0; k < 3; ++k)
            {
                const float tk = t - k * 0.045f; if (tk < 0.f) continue;
                v += sinf(2.f * kPI * notes[k] * tk) * SmoothStep(0.f, 0.004f, tk) * expf(-tk / 0.12f);
            }
            x[i] = v;
        }
        Reverb(x, 0.25f, 0.6f);
        Normalize(x, 0.45f);
        break;
    }
    }
    return x;
}

} // namespace pssnd
