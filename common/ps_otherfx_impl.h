// TyFMCGFX 1.6.20 - [OtherRender] implementation. Include once, in main.cpp of each build (after the GLES2 headers).
#pragma once
#include "ps_otherfx.h"
#include <GLES2/gl2.h>
#include <string>
#include <map>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <chrono>

namespace psor {

// slot = vec4 index * 4 + component of uP[] in the shader
#define S(i, c) ((i) * 4 + (c))
const Param kParams[] = {
    // 1 Stars (P0, P1)
    { "Amount",       "Star brightness",                 0.f,   3.f,   1.0f,  S(0,0), PT_FLOAT },
    { "Size",         "Star size (pixels)",              0.6f,  4.f,   1.4f,  S(0,1), PT_FLOAT },
    { "Fraction",     "How many stars",                  0.f,   0.4f,  0.09f, S(0,2), PT_FLOAT },
    { "Twinkle",      "Twinkle",                         0.f,   1.f,   0.3f,  S(0,3), PT_FLOAT },
    { "Grid",         "Star grid (finer = more, smaller)", 10.f, 80.f, 28.f,  S(1,0), PT_INT },
    { "DarkLimit",    "Only where the sky is darker than", 0.05f, 0.8f, 0.3f, S(1,1), PT_FLOAT },
    // 2 SkyDome (P2..P4)
    { "Opacity",      "Cloud opacity",                   0.f,   1.5f,  1.0f,  S(2,0), PT_FLOAT },
    { "Coverage",     "Cloud coverage",                 -0.5f,  0.5f,  0.0f,  S(2,1), PT_FLOAT },
    { "Contrast",     "Cloud edge contrast",             0.5f,  3.f,   1.3f,  S(2,2), PT_FLOAT },
    { "Size",         "Cloud size",                      0.3f,  1.5f,  0.8f,  S(2,3), PT_FLOAT },
    { "HighClouds",   "High wispy clouds",               0.f,   1.5f,  0.7f,  S(3,0), PT_FLOAT },
    { "WindSpeed",    "Wind speed",                      0.f,   3.f,   0.4f,  S(3,1), PT_FLOAT },
    { "HorizonFade",  "Fade out near the horizon",       0.f,   0.6f,  0.12f, S(3,2), PT_FLOAT },
    { "Brightness",   "Cloud brightness",                0.3f,  2.5f,  1.2f,  S(3,3), PT_FLOAT },
    { "Shadow",       "Dark underside of thick clouds",  0.f,   1.f,   0.5f,  S(4,0), PT_FLOAT },
    { "SilverLining", "Bright rim near the sun",         0.f,   3.f,   1.2f,  S(4,1), PT_FLOAT },
    { "RainClouds",   "More cloud cover when it rains",  0.f,   1.f,   0.4f,  S(4,2), PT_FLOAT },
    { "RainDark",     "Darker clouds when it rains",     0.f,   1.f,   0.5f,  S(4,3), PT_FLOAT },
    // 3 GodRays (P5, P6)
    { "Intensity",    "Ray intensity",                   0.f,   3.f,   1.26f, S(5,0), PT_FLOAT },
    { "Length",       "Ray length",                      0.2f,  1.f,   0.49f, S(5,1), PT_FLOAT },
    { "Decay",        "Ray decay",                       0.85f, 1.f,   0.96f, S(5,2), PT_FLOAT },
    { "BrightWeight", "Bright-sky weight",               0.f,   1.f,   0.6f,  S(5,3), PT_FLOAT },
    { "LowSunFade",   "Low-sun fade (degrees)",          0.f,   30.f,  8.f,   S(6,0), PT_FLOAT },
    // 4 RainSplash (P7, P8)
    { "Intensity",    "Splash brightness",               0.f,   3.f,   1.0f,  S(7,0), PT_FLOAT },
    { "Density",      "Splash density (at full rain)",   0.f,   1.f,   0.35f, S(7,1), PT_FLOAT },
    { "Spacing",      "Spot spacing (m)",                0.6f,  4.f,   1.4f,  S(7,2), PT_FLOAT },
    { "Life",         "Splash life (s)",                 0.15f, 1.5f,  0.6f,  S(7,3), PT_FLOAT },
    { "Ripple",       "Ripple radius (m)",               0.1f,  1.f,   0.4f,  S(8,0), PT_FLOAT },
    { "Distance",     "Draw distance (m)",               5.f,   60.f,  25.f,  S(8,1), PT_FLOAT },
    { "ManualRain",   "Manual rain (0 = the game's rain)", 0.f, 1.f,   0.0f,  S(8,2), PT_FLOAT },
    // 5 RainReflection (P9, P10)
    { "Strength",     "Reflection strength",             0.f,   2.f,   1.0f,  S(9,0), PT_FLOAT },
    { "Fresnel",      "Fresnel sharpness",               1.f,   8.f,   3.0f,  S(9,1), PT_FLOAT },
    { "Sheen",        "Wet sheen (everywhere)",          0.f,   1.f,   0.7f,  S(9,2), PT_FLOAT },
    { "Darken",       "Wet ground darkening",            0.f,   0.8f,  0.25f, S(9,3), PT_FLOAT },
    { "MaxDistance",  "Reflections fade out (m)",        20.f,  400.f, 150.f, S(10,0), PT_FLOAT },
    { "RayLength",    "Ray length (m)",                  5.f,   200.f, 60.f,  S(10,1), PT_FLOAT },
    { "Steps",        "Ray steps",                       6.f,   20.f,  12.f,  S(10,2), PT_INT },
    { "KeepWet",      "Kept wetness when it is dry",     0.f,   1.f,   0.0f,  S(10,3), PT_FLOAT },
    // 6 Fog (P11, P12)
    { "Density",      "Fog density (per 1000 m)",        0.f,   20.f,  4.0f,  S(11,0), PT_FLOAT },
    { "Start",        "Fog start (m)",                   0.f,   300.f, 20.f,  S(11,1), PT_FLOAT },
    { "MaxFog",       "Maximum fog",                     0.f,   1.f,   0.85f, S(11,2), PT_FLOAT },
    { "HeightAmount", "Height fog amount",               0.f,   1.f,   0.5f,  S(11,3), PT_FLOAT },
    { "HeightFalloff","Height falloff (per 100 m)",      0.f,   10.f,  2.0f,  S(12,0), PT_FLOAT },
    { "AutoColor",    "Match sky colour",                0.f,   1.f,   0.8f,  S(12,1), PT_FLOAT },
    { "RainDensity",  "Rain: extra density (x)",         0.f,   10.f,  3.0f,  S(12,2), PT_FLOAT },
    { "RainMaxFog",   "Rain: maximum fog",               0.f,   1.f,   0.96f, S(12,3), PT_FLOAT },
    // 7 WaterFX (P13, P14)
    { "WaterLevel",   "Water level (m, sea = 0)",       -5.f,   50.f,  0.0f,  S(13,0), PT_FLOAT },
    { "Waves",        "Wave strength",                   0.f,   2.f,   1.0f,  S(13,1), PT_FLOAT },
    { "WaveSpeed",    "Wave speed",                      0.f,   3.f,   1.0f,  S(13,2), PT_FLOAT },
    { "Reflection",   "Reflection",                      0.f,   2.f,   1.0f,  S(13,3), PT_FLOAT },
    { "Glitter",      "Sun / moon glitter",              0.f,   3.f,   1.0f,  S(14,0), PT_FLOAT },
    { "Foam",         "Shore foam",                      0.f,   2.f,   1.0f,  S(14,1), PT_FLOAT },
    { "DeepTint",     "Deep water tint",                 0.f,   1.f,   0.5f,  S(14,2), PT_FLOAT },
    { "Tolerance",    "Surface height tolerance (m)",    0.05f, 3.f,   0.6f,  S(14,3), PT_FLOAT },
    // 8 VehicleLights (P15, P16)
    { "Strength",     "Light on wet road",               0.f,   4.f,   1.4f,  S(15,0), PT_FLOAT },
    { "StreakLength", "Road splash length",              0.f,   0.3f,  0.12f, S(15,1), PT_FLOAT },
    { "Threshold",    "Light brightness threshold",      0.5f,  1.f,   0.8f,  S(15,2), PT_FLOAT },
    { "Daytime",      "Also in daytime",                 0.f,   1.f,   0.0f,  S(15,3), PT_FLOAT },
    { "Spray",        "Rain spray glow",                 0.f,   3.f,   1.0f,  S(16,0), PT_FLOAT },
    { "SprayStart",   "Spray starts at rain amount",     0.f,   1.f,   0.1f,  S(16,1), PT_FLOAT },
    // 9 MXAO (P17)
    { "Amount",       "Ambient occlusion amount",        0.f,   3.f,   1.13f, S(17,0), PT_FLOAT },
    { "Radius",       "Sample radius (m)",               0.2f,  8.f,   1.0f,  S(17,1), PT_FLOAT },
    { "Samples",      "Samples",                         4.f,   16.f,  8.f,   S(17,2), PT_INT },
    { "FadeEnd",      "Fade out at (m)",                 10.f,  400.f, 150.f, S(17,3), PT_FLOAT },
    // 10 SSGI (P18)
    { "Intensity",    "GI intensity",                    0.f,   4.f,   1.0f,  S(18,0), PT_FLOAT },
    { "Radius",       "Search radius (screen width)",    0.01f, 0.3f,  0.08f, S(18,1), PT_FLOAT },
    { "Saturation",   "Bounce colour boost",             0.f,   6.f,   2.0f,  S(18,2), PT_FLOAT },
    { "MaxDist",      "Max light distance (m)",          1.f,   60.f,  16.f,  S(18,3), PT_FLOAT },
    // 11 BloomDOF (P19..P21)
    { "Bloom",        "Bloom",                           0.f,   1.f,   1.f,   S(19,0), PT_BOOL },
    { "Intensity",    "Bloom intensity",                 0.f,   3.f,   0.8f,  S(19,1), PT_FLOAT },
    { "Threshold",    "Bloom threshold",                 0.f,   1.f,   0.6f,  S(19,2), PT_FLOAT },
    { "Radius",       "Bloom radius",                    0.5f,  3.f,   1.0f,  S(19,3), PT_FLOAT },
    { "Saturation",   "Bloom saturation",                0.f,   2.f,   1.0f,  S(20,0), PT_FLOAT },
    { "SkyBoost",     "Sky bloom boost",                 0.f,   3.f,   1.0f,  S(20,1), PT_FLOAT },
    { "DOF",          "Depth of field",                  0.f,   1.f,   0.f,   S(20,2), PT_BOOL },
    { "Strength",     "DOF strength",                    0.f,   1.f,   0.6f,  S(20,3), PT_FLOAT },
    { "FarStart",     "DOF far start (m)",               0.f,   500.f, 38.f,  S(21,0), PT_FLOAT },
    { "FarRange",     "DOF far range (m)",               1.f,   1000.f,374.f, S(21,1), PT_FLOAT },
    { "AutoFocus",    "Auto focus (screen centre)",      0.f,   1.f,   0.f,   S(21,2), PT_BOOL },
    { "SkyBlur",      "Blur the sky",                    0.f,   1.f,   1.f,   S(21,3), PT_FLOAT },
    // 12 MotionBlur (P22)
    { "Strength",     "Blur strength",                   0.f,   3.f,   1.0f,  S(22,0), PT_FLOAT },
    { "Samples",      "Samples",                         4.f,   16.f,  8.f,   S(22,1), PT_INT },
    { "MaxBlur",      "Maximum blur length",             0.005f,0.25f, 0.06f, S(22,2), PT_FLOAT },
    { "Protect",      "Keep sharp: closer than (m)",     0.f,   20.f,  4.f,   S(22,3), PT_FLOAT },
    // 13 LUT (P23)
    { "Intensity",    "LUT intensity (the LUT picked under Post Process > LUT)", 0.f, 1.f, 1.0f, S(23,0), PT_FLOAT },
    // 14 Finish (P24, P25)
    { "CA",           "Chromatic aberration",            0.f,   0.2f,  0.0f,  S(24,0), PT_FLOAT },
    { "Sharpen",      "Sharpen",                         0.f,   1.5f,  0.3f,  S(24,1), PT_FLOAT },
    { "Contrast",     "Contrast (adaptive)",             0.5f,  1.8f,  1.0f,  S(24,2), PT_FLOAT },
    { "Saturation",   "Saturation",                      0.f,   2.f,   1.0f,  S(24,3), PT_FLOAT },
    { "Gamma",        "Gamma",                           0.5f,  1.8f,  1.0f,  S(25,0), PT_FLOAT },
    { "Red",          "Colour gradient: red",            0.5f,  1.5f,  1.0f,  S(25,1), PT_FLOAT },
    { "Green",        "Colour gradient: green",          0.5f,  1.5f,  1.0f,  S(25,2), PT_FLOAT },
    { "Blue",         "Colour gradient: blue",           0.5f,  1.5f,  1.0f,  S(25,3), PT_FLOAT },
    // 15 Tonemap (P26)
    { "Mode",         "Curve (0 ACES, 1 Filmic, 2 Reinhard, 3 Neutral)", 0.f, 3.f, 0.f, S(26,0), PT_INT },
    { "Exposure",     "Exposure (EV)",                  -2.f,   2.f,   0.0f,  S(26,1), PT_FLOAT },
    { "WhitePoint",   "White point",                     1.f,   8.f,   2.0f,  S(26,2), PT_FLOAT },
    { "Strength",     "Strength",                        0.f,   1.f,   1.0f,  S(26,3), PT_FLOAT },
    // 16 Vignette (P27)
    { "Amount",       "Amount",                          0.f,   1.f,   0.35f, S(27,0), PT_FLOAT },
    { "Radius",       "Radius",                          0.f,   2.f,   1.0f,  S(27,1), PT_FLOAT },
    { "Softness",     "Softness",                        0.01f, 2.f,   0.5f,  S(27,2), PT_FLOAT },
    { "Roundness",    "Roundness",                       0.f,   1.f,   0.1f,  S(27,3), PT_FLOAT },
};
#undef S
const int kParamCount = (int)(sizeof(kParams) / sizeof(kParams[0]));

const EffectInfo kEffects[E_COUNT] = {
    { "Stars",          "1  Stars",                          "Stars in the night sky (hidden by clouds, rain and daylight).", true, 0, 6 },
    { "SkyDome",        "2  SkyDome (clouds)",               "Moving clouds over the game's sky, lit by the sun / moon. Rain adds cover and darkens them.", true, 6, 12 },
    { "GodRays",        "3  GodRays (sun rays)",             "Rays from the sun through gaps in buildings, trees and clouds. Only while the sun is up and on screen.", true, 18, 5 },
    { "RainSplash",     "4  RainSplash (ripples)",           "Automatic when it rains: drops hitting the ground with rings and splashes.", true, 23, 7 },
    { "RainReflection", "5  RainReflection (fake SSR) BETA", "Automatic when it rains / roads are wet: puddles and wet roads mirror what is on screen and the sky.", true, 30, 8 },
    { "Fog",            "6  Fog",                            "Distance and height haze in the sky colour. Thicker and greyer in the rain.", true, 38, 8 },
    { "WaterFX",        "7  WaterFX BETA",                   "Waves, sky / object reflection, sun glitter and shore foam on the sea (at the water level).", false, 46, 8 },
    { "VehicleLights",  "8  VehicleLights (road splash)",    "Car lights and lamps streak on the wet road and glow in the rain spray.", true, 54, 6 },
    { "MXAO",           "9  MXAO",                           "Ambient occlusion: contact shade in corners and under objects.", false, 60, 4 },
    { "SSGI",           "10 SSGI",                           "Bounce light: bright coloured surfaces tint the surfaces next to them.", false, 64, 4 },
    { "BloomDOF",       "11 BloomDOF (bloom + DOF)",         "Glow around bright light, and an optional far blur.", false, 68, 12 },
    { "MotionBlur",     "12 MotionBlur",                     "Blur when the camera turns or moves fast. Near things (your player / car) stay sharp.", false, 80, 4 },
    { "LUT",            "13 LUT",                            "Applies the LUT file picked in Post Process > LUT at this point of the chain.", false, 84, 1 },
    { "Finish",         "14 Finish (CA, sharpen, colour, contrast)", "Chromatic aberration, sharpen, colour gradient and contrast-adaptive contrast.", true, 85, 8 },
    { "Tonemap",        "15 Tonemap",                        "Filmic curve. Leave it off when HDR is on in the main chain (it would be applied twice).", false, 93, 4 },
    { "Vignette",       "16 Vignette",                       "Darker screen edges.", true, 97, 4 },
};

namespace {
Settings g_s; bool g_init = false; unsigned g_savedGen = 0; Stats g_st;
void EnsureDefaults() { if (!g_init) { Defaults(g_s); g_init = true; } }
}

Settings& Cfg() { EnsureDefaults(); return g_s; }
void Defaults(Settings& s)
{
    s.master = true;
    for (int e = 0; e < E_COUNT; ++e) s.on[e] = kEffects[e].defOn;
    for (int i = 0; i < kSlots; ++i) s.v[i] = 0.f;
    for (int i = 0; i < kParamCount; ++i) s.v[kParams[i].slot] = kParams[i].def;
    ++s.gen;
}

void Load(const char* path)
{
    EnsureDefaults();
    FILE* f = fopen(path, "r");
    if (!f) { Save(path); return; }
    char line[256], sec[64] = "";
    while (fgets(line, sizeof(line), f))
    {
        char* p = line; while (*p == ' ' || *p == '\t') ++p;
        if (*p == ';' || *p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
        if (*p == '[') { char* e = strchr(p, ']'); if (e) { *e = 0; snprintf(sec, sizeof(sec), "%s", p + 1); } continue; }
        char* eq = strchr(p, '='); if (!eq) continue;
        *eq = 0; char* k = p; char* v = eq + 1;
        for (char* t = eq - 1; t >= k && (*t == ' ' || *t == '\t'); --t) *t = 0;
        while (*v == ' ' || *v == '\t') ++v;
        const float fv = (float)atof(v);
        if (!strcmp(sec, "OtherRender")) { if (!strcmp(k, "Enabled")) g_s.master = fv != 0.f; continue; }
        for (int e = 0; e < E_COUNT; ++e)
        {
            if (strcmp(sec, kEffects[e].key)) continue;
            if (!strcmp(k, "Enabled")) { g_s.on[e] = fv != 0.f; break; }
            for (int i = kEffects[e].first; i < kEffects[e].first + kEffects[e].count; ++i)
                if (!strcmp(k, kParams[i].key)) { float x = fv; if (x < kParams[i].mn) x = kParams[i].mn; if (x > kParams[i].mx) x = kParams[i].mx; g_s.v[kParams[i].slot] = x; }
            break;
        }
    }
    fclose(f);
    ++g_s.gen; g_savedGen = g_s.gen;
}

void Save(const char* path)
{
    EnsureDefaults();
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "; TyFMCGFX [OtherRender] - 16 effects, always run in this order (top to bottom). 1 = on, 0 = off.\n");
    fprintf(f, "[OtherRender]\nEnabled = %d\n", g_s.master ? 1 : 0);
    for (int e = 0; e < E_COUNT; ++e)
    {
        fprintf(f, "\n[%s]\nEnabled = %d\n", kEffects[e].key, g_s.on[e] ? 1 : 0);
        for (int i = kEffects[e].first; i < kEffects[e].first + kEffects[e].count; ++i)
        {
            if (kParams[i].type == PT_FLOAT) fprintf(f, "%s = %.4g\n", kParams[i].key, g_s.v[kParams[i].slot]);
            else fprintf(f, "%s = %d\n", kParams[i].key, (int)lrintf(g_s.v[kParams[i].slot]));
        }
    }
    fclose(f);
    g_savedGen = g_s.gen;
}

void SaveIfChanged(const char* path)
{
    EnsureDefaults();
    static auto last = std::chrono::steady_clock::now();
    if (g_s.gen == g_savedGen) return;
    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<float>(now - last).count() < 1.5f) return;   // a slider being dragged: write once it rests
    last = now; Save(path);
}

static inline bool On(int e) { return g_s.master && g_s.on[e]; }
static inline float V(int slot) { return g_s.v[slot]; }

bool Active() { EnsureDefaults(); if (!g_s.master) return false; for (int e = 0; e < E_COUNT; ++e) if (g_s.on[e]) return true; return false; }
bool WantsDepth()
{
    EnsureDefaults();
    if (!g_s.master) return false;
    for (int e = 0; e <= E_MOTION; ++e) if (g_s.on[e]) return true;   // 1..12 use the depth / camera (LUT .. Vignette don't)
    return false;
}
const Stats& GetStats() { return g_st; }

// ======================================================================================================== GLSL
namespace {

const char* kVS =
"attribute vec2 aPos; varying vec2 vUV;\n"
"void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";

// Shared header. DK = depth kind. P_SKY / P_RAYMASK / P_RAYBLUR / P_AO / P_AOBLUR / P_SURF / P_BRIGHT / P_BLUR / P_FINAL select the pass.
const char* kHead =
"#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
"varying vec2 vUV;\n"
"uniform sampler2D uTex;\n"       // unit 0: the picture so far
"uniform sampler2D uDepth;\n"     // unit 1
"uniform sampler2D uAux;\n"       // unit 2: god rays / AO+GI / bloom
"uniform sampler2D uAux2;\n"      // unit 3: DOF blur
"uniform sampler2D uLut;\n"       // unit 4
"uniform vec4 uRes;\n"            // w, h, 1/w, 1/h of the target
"uniform mat4 uIVP; uniform mat4 uVP; uniform mat4 uPVP;\n"
"uniform vec4 uCam;\n"            // camera world xyz, w time (s)
"uniform vec4 uFwd;\n"            // camera forward, w 1 = camera known
"uniform vec4 uSun;\n"            // toward the sun, w night 0..1
"uniform vec4 uSunS;\n"           // sun screen uv, z visible, w hours
"uniform vec4 uEnv;\n"            // rain, wetness, underwater, dt
"uniform vec4 uSkyH; uniform vec4 uSkyZ;\n"   // horizon / zenith sky colour (CPU estimate), w = fog colour mix
"uniform vec4 uDC;\n"             // camera moved since last frame (xyz), w motion valid
"uniform vec4 uLutP;\n"
"uniform vec4 uDir;\n"            // blur direction / misc per pass
"uniform vec4 uP[28];\n"
"float hash12(vec2 p){ vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }\n"
"vec2 hash22(vec2 p){ vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }\n"
"float vnoise(vec2 p){ vec2 i = floor(p); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
"  return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x), mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y); }\n"
"float fbm(vec2 p){ float a = 0.5, s = 0.0; for (int i = 0; i < 5; ++i) { s += a * vnoise(p); p = p * 2.03 + vec2(17.1, 9.3); a *= 0.5; } return s; }\n"
"float luma(vec3 c){ return dot(c, vec3(0.2126, 0.7152, 0.0722)); }\n"
"vec3 viewDir(vec2 uv){\n"
"  if (uFwd.w < 0.5) { float y = (uv.y - 0.45) * 1.6; return normalize(vec3((uv.x - 0.5) * 1.6, 1.0, y)); }\n"
"  vec4 q = uIVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0); return normalize(q.xyz / q.w); }\n"
"bool geo(vec2 uv, out vec3 p){\n"
"  p = vec3(0.0);\n"
"#if DK == 1\n"
"  float d = texture2D(uDepth, uv).r; if (d >= 0.99999 || uFwd.w < 0.5) return false;\n"
"  vec4 q = uIVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); p = q.xyz / q.w; return true;\n"
"#elif DK == 2\n"
"  vec4 e = texture2D(uDepth, uv); if (e.b < 0.5 || uFwd.w < 0.5) return false;\n"
"  float v = (e.r * 65280.0 + e.g * 255.0) / 65535.0; float z = exp2(v * 11.0) - 1.0;\n"
"  vec4 q = uIVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0); vec3 r = q.xyz / q.w; p = r * (z / max(dot(r, uFwd.xyz), 1e-3)); return true;\n"
"#else\n"
"  return false;\n"
"#endif\n"
"}\n"
"vec3 normalAt(vec2 uv, vec3 p){\n"
"  vec3 a, b; vec2 o = uRes.zw * 2.0;\n"
"  bool ga = geo(uv + vec2(o.x, 0.0), a); bool gb = geo(uv + vec2(0.0, o.y), b);\n"
"  if (!ga || abs(length(a) - length(p)) > 0.05 * length(p) + 0.3) { geo(uv - vec2(o.x, 0.0), a); a = p + (p - a); }\n"
"  if (!gb || abs(length(b) - length(p)) > 0.05 * length(p) + 0.3) { geo(uv - vec2(0.0, o.y), b); b = p + (p - b); }\n"
"  vec3 n = normalize(cross(a - p, b - p)); if (dot(n, p) > 0.0) n = -n; return n; }\n"
"vec2 toScreen(vec3 rel, out float w){ vec4 c = uVP * vec4(rel, 1.0); w = c.w; return c.xy / max(c.w, 1e-4) * 0.5 + 0.5; }\n"
"vec3 skyCol(vec3 d){ float t = clamp(d.z * 1.6, 0.0, 1.0); return mix(uSkyH.rgb, uSkyZ.rgb, t); }\n";

const char* kBody =
// ---------------------------------------------------------------- 1 Stars + 2 SkyDome (sky pixels only)
"#ifdef P_SKY\n"
"void main(){\n"
"  vec3 c = texture2D(uTex, vUV).rgb; vec3 p;\n"
"  if (geo(vUV, p)) { gl_FragColor = vec4(c, 1.0); return; }\n"
"  vec3 d = viewDir(vUV); float rain = uEnv.x; float night = uSun.w; float t = uCam.w;\n"
"#ifdef F_STARS\n"
"  if (d.z > 0.0) {\n"
"    float g = uP[1].x; vec2 sc = vec2(atan(d.y, d.x) * 0.159155 + 0.5, asin(clamp(d.z, -1.0, 1.0)) * 0.31831 + 0.5);\n"
"    float rot = uSunS.w / 24.0 * 0.04; sc.x = fract(sc.x + rot);\n"
"    vec2 gp = sc * vec2(g * 4.0, g * 2.0); vec2 cell = floor(gp); vec2 f = fract(gp);\n"
"    float h = hash12(cell);\n"
"    if (h < uP[0].z) {\n"
"      vec2 sp = 0.2 + 0.6 * hash22(cell + 7.0); float px = uP[0].y / (uRes.y * 0.6) * g * 2.0;\n"
"      float r = length((f - sp) * vec2(1.0, 0.5)); float b = smoothstep(px, 0.0, r);\n"
"      float tw = 1.0 - uP[0].w * (0.5 + 0.5 * sin(t * (2.0 + 6.0 * h) + h * 120.0));\n"
"      vec3 sc3 = mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.9, 0.75), hash12(cell + 3.1));\n"
"      float dark = clamp(1.0 - luma(c) / uP[1].y, 0.0, 1.0);\n"
"      c += sc3 * b * tw * uP[0].x * night * dark * (1.0 - rain) * smoothstep(0.0, 0.12, d.z);\n"
"    }\n"
"  }\n"
"#endif\n"
"#ifdef F_SKYDOME\n"
"  if (d.z > 0.0) {\n"
"    vec3 sun = uSun.xyz; vec3 L = sun.z > -0.1 ? sun : -sun;\n"   // the moon is opposite the sun
"    float hgt = 1.0 / max(d.z + 0.06, 0.06);\n"
"    vec2 wind = vec2(1.0, 0.35) * t * uP[3].y * 0.02;\n"
"    vec2 uv = d.xy * hgt * (0.55 / uP[2].w) + wind;\n"
"    float cov = uP[2].y + rain * uP[4].z * 0.5;\n"
"    float n = fbm(uv);\n"
"    float dens = clamp((n - 0.5 + cov) * uP[2].z * 2.0 + 0.5, 0.0, 1.0); dens = smoothstep(0.35, 0.85, dens);\n"
"    float n2 = fbm(uv * 0.5 * vec2(3.0, 0.7) - wind * 1.6 + 31.0); float hi = smoothstep(0.55, 0.85, n2) * uP[3].x * 0.5;\n"
"    float self = fbm(uv + L.xy * 0.12) ; float shade = clamp(1.0 - (self - n) * 4.0 - dens * uP[4].x * 0.6, 0.25, 1.2);\n"
"    float mu = max(dot(d, L), 0.0); float silver = pow(mu, 12.0) * uP[4].y * (1.0 - dens) * 2.0 + pow(mu, 4.0) * 0.3;\n"
"    float lowSun = 1.0 - smoothstep(0.0, 0.35, sun.z);\n"
"    vec3 day = mix(vec3(1.0), vec3(1.0, 0.72, 0.5), lowSun * (1.0 - night));\n"
"    vec3 base = mix(day, vec3(0.10, 0.12, 0.18), night);\n"
"    vec3 sky = c;\n"
"    vec3 cc = base * (shade + silver) * uP[3].w * mix(vec3(1.0), sky / max(luma(sky), 0.05), 0.3);\n"
"    cc = mix(cc, cc * vec3(0.55, 0.57, 0.6), rain * uP[4].w);\n"
"    float a = (dens + hi * (1.0 - dens)) * uP[2].x * smoothstep(0.0, max(uP[3].z, 0.001), d.z);\n"
"    c = mix(c, cc, clamp(a, 0.0, 1.0));\n"
"  }\n"
"#endif\n"
"  gl_FragColor = vec4(c, 1.0);\n"
"}\n"
"#endif\n"
// ---------------------------------------------------------------- 3 GodRays: sky mask (1/4) and radial blur (1/4)
"#ifdef P_RAYMASK\n"
"void main(){ vec3 p; vec3 c = texture2D(uTex, vUV).rgb;\n"
"  if (geo(vUV, p)) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
"  vec2 s = (vUV - uSunS.xy) * vec2(uRes.x / uRes.y, 1.0); float facing = exp(-dot(s, s) * 7.7);\n"
"  float b = mix(1.0, smoothstep(0.35, 1.0, luma(c)), uP[5].w);\n"
"  gl_FragColor = vec4(c * b * (0.25 + facing), 1.0); }\n"
"#endif\n"
"#ifdef P_RAYBLUR\n"
"void main(){ vec2 dlt = (vUV - uSunS.xy) * uP[5].y / 32.0; vec2 uv = vUV; vec3 acc = vec3(0.0); float w = 1.0, ws = 0.0;\n"
"  for (int i = 0; i < 32; ++i) { acc += texture2D(uTex, uv).rgb * w; ws += w; w *= uP[5].z; uv -= dlt; }\n"
"  gl_FragColor = vec4(acc / max(ws, 1e-3), 1.0); }\n"
"#endif\n"
// ---------------------------------------------------------------- 9 MXAO + 10 SSGI (half res, from depth + the picture)
"#ifdef P_AO\n"
"void main(){ vec3 p; if (!geo(vUV, p)) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
"  vec3 n = normalAt(vUV, p); float dist = length(p);\n"
"  float ao = 0.0, aw = 0.0; vec3 gi = vec3(0.0); float gw = 0.0;\n"
"  float rnd = hash12(gl_FragCoord.xy) * 6.2831; float focal = uRes.y * 0.6;\n"
"#ifdef F_MXAO\n"
"  float rAO = clamp(uP[17].y * focal / max(dist, 0.5) * uRes.w, 0.002, 0.15); int nAO = int(uP[17].z);\n"
"  for (int i = 0; i < 16; ++i) { if (i >= nAO) break; float fi = (float(i) + 0.5) / float(nAO);\n"
"    float a = rnd + float(i) * 2.39996; vec2 o = vec2(cos(a), sin(a)) * rAO * sqrt(fi) * vec2(uRes.y / uRes.x, 1.0);\n"
"    vec3 q; if (!geo(vUV + o, q)) continue; vec3 v = q - p; float l = length(v);\n"
"    float fall = clamp(1.0 - l / (uP[17].y * 2.0), 0.0, 1.0);\n"
"    ao += max(dot(n, v / max(l, 1e-3)) - 0.25, 0.0) * fall; aw += 1.0; }\n"
"  ao = aw > 0.0 ? clamp(ao / aw * 2.0, 0.0, 1.0) : 0.0; ao *= 1.0 - smoothstep(uP[17].w * 0.6, uP[17].w, dist);\n"
"#endif\n"
"#ifdef F_SSGI\n"
"  for (int i = 0; i < 8; ++i) { float fi = (float(i) + 0.5) / 8.0; float a = rnd * 1.7 + float(i) * 2.39996;\n"
"    vec2 o = vec2(cos(a), sin(a)) * uP[18].y * fi * vec2(1.0, uRes.x / uRes.y);\n"
"    vec3 q; if (!geo(vUV + o, q)) continue; vec3 v = q - p; float l = length(v); if (l > uP[18].w) continue;\n"
"    float nd = max(dot(n, v / max(l, 1e-3)), 0.0); vec3 col = texture2D(uTex, vUV + o).rgb;\n"
"    float lc = luma(col); col = mix(vec3(lc), col, uP[18].z * 0.5); gi += col * nd * (1.0 - l / uP[18].w); gw += 1.0; }\n"
"  gi = gw > 0.0 ? gi / gw : vec3(0.0); gi *= 1.0 - smoothstep(60.0, 160.0, dist);\n"
"#endif\n"
"  gl_FragColor = vec4(gi, ao); }\n"
"#endif\n"
"#ifdef P_AOBLUR\n"
"void main(){ vec4 s = vec4(0.0); float ws = 0.0; vec3 p0; bool g0 = geo(vUV, p0); float d0 = length(p0);\n"
"  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) { vec2 uv = vUV + vec2(float(x), float(y)) * uRes.zw * 1.5;\n"
"    vec3 q; float w = 1.0; if (g0 && geo(uv, q)) w = 1.0 / (1.0 + abs(length(q) - d0) * 4.0 / max(d0 * 0.05, 0.05));\n"
"    s += texture2D(uAux, uv) * w; ws += w; }\n"
"  gl_FragColor = s / max(ws, 1e-3); }\n"
"#endif\n"
// ---------------------------------------------------------------- 3 .. 10 on the world (full res)
"#ifdef P_SURF\n"
"vec3 ssr(vec3 p, vec3 r, float len, float steps, out float hit){\n"
"  hit = 0.0;\n"
"  for (int i = 0; i < 20; ++i) { if (float(i) >= steps) break; float f = (float(i) + 1.0) / steps; float t = len * f * f;\n"
"    vec3 q = p + r * t; float w; vec2 s = toScreen(q, w); if (w <= 0.1 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) break;\n"
"    vec3 sp; if (geo(s, sp)) { float dq = length(q), ds = length(sp); if (ds < dq && dq - ds < 1.5 + t * 0.08) {\n"
"      vec2 e = min(s, 1.0 - s); hit = clamp(min(e.x, e.y) * 10.0, 0.0, 1.0) * (1.0 - f * 0.5); return texture2D(uTex, s).rgb; } }\n"
"  }\n"
"  return vec3(0.0); }\n"
"void main(){\n"
"  vec3 c = texture2D(uTex, vUV).rgb; vec3 p; bool g = geo(vUV, p);\n"
"  float rain = uEnv.x, wetG = uEnv.y, night = uSun.w, t = uCam.w;\n"
"#ifdef F_GODRAYS\n"
"  { float el = asin(clamp(uSun.z, -1.0, 1.0)) * 57.2958; float fade = uP[6].x > 0.0 ? clamp(el / uP[6].x, 0.0, 1.0) : 1.0;\n"
"    c += texture2D(uAux, vUV).rgb * vec3(1.0, 0.88, 0.65) * uP[5].x * uSunS.z * fade * (1.0 - rain * 0.8) * 0.6; }\n"
"#endif\n"
"  if (g) {\n"
"    vec3 n = normalAt(vUV, p); float dist = length(p); vec3 wp = p + uCam.xyz; vec3 v = p / max(dist, 1e-3);\n"
"    bool water = false;\n"
"#ifdef F_WATER\n"
"    water = n.z > 0.85 && abs(wp.z - uP[13].x) < uP[14].w + dist * 0.004;\n"
"#endif\n"
"    vec3 nr = n;\n"
"#ifdef F_SPLASH\n"
"    { float r = max(rain, uP[8].z); if (r > 0.02 && n.z > 0.8 && !water && dist < uP[8].y) {\n"
"      float cs = uP[7].z; vec2 gp = wp.xy / cs; vec2 cell = floor(gp); vec2 f = fract(gp); float acc = 0.0, flash = 0.0;\n"
"      for (int k = 0; k < 3; ++k) { vec2 ck = cell + vec2(float(k) * 37.0, 0.0); float h = hash12(ck + floor(t / uP[7].w + hash12(cell) * 7.0) * 1.37);\n"
"        if (h > uP[7].y * r) continue; vec2 cp = hash22(ck + 11.0); float ph = fract(t / uP[7].w + hash12(cell + float(k)));\n"
"        float rr = length((f - cp) * cs); float ring = smoothstep(0.03, 0.0, abs(rr - ph * uP[8].x)) * (1.0 - ph);\n"
"        acc += ring; flash += smoothstep(0.08, 0.0, rr) * (1.0 - smoothstep(0.0, 0.25, ph)); }\n"
"      float fade = 1.0 - smoothstep(uP[8].y * 0.6, uP[8].y, dist);\n"
"      c += vec3(0.85, 0.92, 1.0) * (acc * 0.35 + flash * 0.5) * uP[7].x * r * fade * mix(1.0, 0.35, night);\n"
"      nr = normalize(n + vec3(hash22(cell) - 0.5, 0.0) * acc * 0.3); } }\n"
"#endif\n"
"#ifdef F_RREFL\n"
"    { float wet = clamp(max(max(wetG, rain), uP[10].w), 0.0, 1.0); if (wet > 0.02 && nr.z > 0.85 && !water && dist < uP[10].x) {\n"
"      float puddle = smoothstep(0.45, 0.7, fbm(wp.xy * 0.25)) ; float amt = wet * mix(uP[9].z, 1.0, puddle);\n"
"      c *= 1.0 - uP[9].w * wet;\n"
"      vec3 r = reflect(v, nr); float hit; vec3 rc = ssr(p, r, uP[10].y, uP[10].z, hit);\n"
"      vec3 env = skyCol(r) * mix(1.0, 0.3, night); rc = mix(env, rc, hit);\n"
"      float fr = 0.04 + 0.96 * pow(1.0 - max(dot(-v, nr), 0.0), uP[9].y);\n"
"      float fade = 1.0 - smoothstep(uP[10].x * 0.6, uP[10].x, dist);\n"
"      c = mix(c, rc, clamp(fr * amt * uP[9].x * fade, 0.0, 0.9)); } }\n"
"#endif\n"
"#ifdef F_FOG\n"
"    { float dens = uP[11].x * 0.001 * (1.0 + rain * uP[12].z); float start = uP[11].y * mix(1.0, 0.3, rain);\n"
"      float f = 1.0 - exp(-max(dist - start, 0.0) * dens);\n"
"      float hf = exp(-max(wp.z, 0.0) * uP[12].x * 0.01); f *= mix(1.0, hf * 1.5, uP[11].w * (1.0 - rain * 0.6));\n"
"      f = min(f, mix(uP[11].z, uP[12].w, rain));\n"
"      vec3 fc = mix(vec3(0.62, 0.70, 0.80) * mix(1.0, 0.15, night), skyCol(normalize(vec3(v.xy, 0.05))), uP[12].y);\n"
"      fc += vec3(1.0, 0.8, 0.55) * pow(max(dot(v, uSun.xyz), 0.0), 8.0) * 0.35 * (1.0 - night);\n"
"      fc = mix(fc, vec3(luma(fc)) * 0.85, rain * 0.5);\n"
"      c = mix(c, fc, clamp(f, 0.0, 1.0)); }\n"
"#endif\n"
"#ifdef F_WATER\n"
"    if (water) {\n"
"      float sp = uP[13].z * t; vec2 q = wp.xy;\n"
"      vec2 gr = vec2(0.0);\n"
"      gr += vec2(0.8, 0.6) * cos(dot(q, vec2(0.8, 0.6)) * 0.35 + sp * 1.1) * 0.35;\n"
"      gr += vec2(-0.5, 0.86) * cos(dot(q, vec2(-0.5, 0.86)) * 0.55 + sp * 1.4) * 0.25;\n"
"      gr += vec2(0.97, -0.24) * cos(dot(q, vec2(0.97, -0.24)) * 1.1 + sp * 2.1) * 0.15;\n"
"      gr += (vec2(vnoise(q * 2.0 + sp), vnoise(q * 2.0 - sp + 5.0)) - 0.5) * 0.3;\n"
"      gr *= uP[13].y * (1.0 - smoothstep(40.0, 250.0, dist));\n"
"      vec3 wn = normalize(vec3(-gr * 0.35, 1.0));\n"
"      vec3 r = reflect(v, wn); r.z = abs(r.z); float hit; vec3 rc = ssr(p, r, 80.0, 12.0, hit);\n"
"      vec3 env = skyCol(r) * mix(1.0, 0.25, night); rc = mix(env, rc, hit);\n"
"      float fr = 0.02 + 0.98 * pow(1.0 - max(dot(-v, wn), 0.0), 5.0);\n"
"      vec3 deep = mix(c, c * vec3(0.35, 0.6, 0.7), uP[14].z);\n"
"      c = mix(deep, rc, clamp(fr * uP[13].w, 0.0, 0.95));\n"
"      vec3 L = uSun.z > -0.05 ? uSun.xyz : -uSun.xyz; float spec = pow(max(dot(r, L), 0.0), 220.0);\n"
"      c += mix(vec3(1.0, 0.92, 0.8), vec3(0.6, 0.7, 0.9), night) * spec * uP[14].x * 3.0 * mix(1.0, 0.3, night) * (1.0 - rain);\n"
"      float foam = 0.0; for (int k = 0; k < 4; ++k) { vec2 o = vec2(k == 0 ? 6.0 : (k == 1 ? -6.0 : 0.0), k == 2 ? 6.0 : (k == 3 ? -6.0 : 0.0)) * uRes.zw;\n"
"        vec3 qq; if (geo(vUV + o, qq) && (qq + uCam.xyz).z > uP[13].x + 0.25) foam += 0.25; }\n"
"      foam = max(foam, smoothstep(0.75, 0.95, length(gr) / max(uP[13].y, 0.01)) * 0.3);\n"
"      c = mix(c, vec3(0.9, 0.95, 1.0) * mix(1.0, 0.3, night), foam * uP[14].y * (0.6 + 0.4 * vnoise(q * 3.0 + sp)));\n"
"    }\n"
"#endif\n"
"#ifdef F_VLIGHTS\n"
"    { float wet = max(wetG, rain); float k = max(night, uP[15].w);\n"
"      if (n.z > 0.7 && wet > 0.02 && k > 0.01) { vec3 acc = vec3(0.0); float len = uP[15].y;\n"
"        for (int i = 1; i <= 8; ++i) { vec2 uv = vUV + vec2(sin(float(i) * 1.7 + t * 3.0) * 0.0015, len * float(i) / 8.0);\n"
"          vec3 s = texture2D(uTex, uv).rgb; float l = luma(s); acc += s * smoothstep(uP[15].z, 1.0, l) * (1.0 - float(i) / 9.0); }\n"
"        c += acc * 0.35 * uP[15].x * wet * k; }\n"
"      if (rain > uP[16].y && k > 0.01) { vec3 g2 = vec3(0.0);\n"
"        for (int i = 0; i < 6; ++i) { float a = float(i) * 1.0472; vec2 uv = vUV + vec2(cos(a), sin(a)) * 0.02 * vec2(uRes.y / uRes.x, 1.0);\n"
"          vec3 s = texture2D(uTex, uv).rgb; g2 += s * smoothstep(uP[15].z, 1.0, luma(s)); }\n"
"        c += g2 / 6.0 * uP[16].x * (rain - uP[16].y) * k * (1.0 - smoothstep(10.0, 60.0, dist)); } }\n"
"#endif\n"
"#if defined(F_MXAO) || defined(F_SSGI)\n"
"    { vec4 a = texture2D(uAux2, vUV);\n"
"#ifdef F_MXAO\n"
"      c *= 1.0 - clamp(a.a * uP[17].x * 0.6, 0.0, 0.9);\n"
"#endif\n"
"#ifdef F_SSGI\n"
"      c += a.rgb * mix(vec3(1.0), c / max(luma(c), 0.05), 0.5) * uP[18].x * 0.35;\n"
"#endif\n"
"    }\n"
"#endif\n"
"  }\n"
"  gl_FragColor = vec4(c, 1.0);\n"
"}\n"
"#endif\n"
// ---------------------------------------------------------------- 11 bloom: bright pass, blur (1/4, 1/8)
"#ifdef P_BRIGHT\n"
"void main(){ vec3 c = texture2D(uTex, vUV).rgb; vec3 p; float sky = geo(vUV, p) ? 1.0 : uP[20].y;\n"
"  float l = luma(c); float k = max(l - uP[19].z, 0.0) / max(1.0 - uP[19].z, 0.05); c *= k * k * sky;\n"
"  c = mix(vec3(luma(c)), c, uP[20].x); gl_FragColor = vec4(c, 1.0); }\n"
"#endif\n"
"#ifdef P_BLUR\n"
"void main(){ vec2 o = uDir.xy; vec3 s = texture2D(uTex, vUV).rgb * 0.227;\n"
"  s += (texture2D(uTex, vUV + o * 1.385).rgb + texture2D(uTex, vUV - o * 1.385).rgb) * 0.316;\n"
"  s += (texture2D(uTex, vUV + o * 3.231).rgb + texture2D(uTex, vUV - o * 3.231).rgb) * 0.070;\n"
"  gl_FragColor = vec4(s, 1.0); }\n"
"#endif\n"
// ---------------------------------------------------------------- 11 .. 16 on the whole picture (full res)
"#ifdef P_FINAL\n"
"vec3 tmCurve(vec3 x){\n"
"  int m = int(uP[26].x + 0.5);\n"
"  if (m == 0) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }\n"
"  if (m == 1) { vec3 a = ((x * (0.15 * x + 0.05) + 0.004) / (x * (0.15 * x + 0.5) + 0.06)) - 0.0667; return a; }\n"
"  if (m == 2) { float w2 = uP[26].z * uP[26].z; return x * (1.0 + x / w2) / (1.0 + x); }\n"
"  float pk = max(max(x.r, x.g), x.b); float s = pk > 0.8 ? (1.0 - (0.04 / (pk - 0.8 + 0.2)) * 0.2 / pk) : 1.0; return x * min(s, 1.0); }\n"
"vec3 tmNorm(vec3 x){ vec3 w = tmCurve(vec3(uP[26].z)); return clamp(tmCurve(x) / max(w, vec3(0.05)), 0.0, 1.0); }\n"
"#ifdef F_LUT\n"
"vec3 applyLut(vec3 c){ vec3 cc = clamp(c, 0.0, 1.0); float n = uLutP.x; float tpr = uLutP.y;\n"
"  float b = cc.b * (n - 1.0); float s0 = floor(b); float s1 = min(s0 + 1.0, n - 1.0); float f = b - s0;\n"
"  vec2 inT = vec2(cc.r * (n - 1.0) + 0.5, cc.g * (n - 1.0) + 0.5);\n"
"  float r0 = floor((s0 + 0.5) / tpr); float r1 = floor((s1 + 0.5) / tpr);\n"
"  vec2 t0 = vec2(s0 - r0 * tpr, r0) * n; vec2 t1 = vec2(s1 - r1 * tpr, r1) * n;\n"
"  return mix(texture2D(uLut, (t0 + inT) * uLutP.zw).rgb, texture2D(uLut, (t1 + inT) * uLutP.zw).rgb, f); }\n"
"#endif\n"
"void main(){\n"
"  vec2 uv = vUV; vec3 c = texture2D(uTex, uv).rgb; vec3 p; bool g = geo(uv, p); float dist = g ? length(p) : 5000.0;\n"
"#ifdef F_DOF\n"
"  { float fd = uP[21].x; float rng = uP[21].y;\n"
"    if (uP[21].z > 0.5) { vec3 fp; float fdist = geo(vec2(0.5), fp) ? length(fp) : 1000.0; fd = fdist + uP[21].x * 0.25; }\n"
"    float coc = smoothstep(fd, fd + rng, dist); if (!g) coc *= uP[21].w;\n"
"    c = mix(c, texture2D(uAux2, uv).rgb, clamp(coc * uP[20].w, 0.0, 1.0)); }\n"
"#endif\n"
"#ifdef F_MOTION\n"
"  if (uDC.w > 0.5) { vec3 rel = g ? p : viewDir(uv) * 2000.0;\n"
"    vec4 pc = uPVP * vec4(rel + uDC.xyz, 1.0); vec2 puv = pc.xy / max(pc.w, 1e-3) * 0.5 + 0.5;\n"
"    vec2 vel = (uv - puv) * uP[22].x; float l = length(vel); if (l > uP[22].z) vel *= uP[22].z / l;\n"
"    vel *= smoothstep(uP[22].w, uP[22].w * 2.0 + 0.5, dist);\n"
"    if (pc.w > 0.0 && dot(vel, vel) > 1e-7) { vec3 acc = c; float ns = uP[22].y;\n"
"      for (int i = 1; i < 16; ++i) { if (float(i) >= ns) break; acc += texture2D(uTex, uv - vel * (float(i) / ns - 0.5)).rgb; }\n"
"      c = acc / ns; } }\n"
"#endif\n"
"#ifdef F_BLOOM\n"
"  c += texture2D(uAux, uv).rgb * uP[19].y;\n"   // bloom after the blurs (it is the glow on the light)
"#endif\n"
"#ifdef F_LUT\n"
"  c = mix(c, applyLut(c), uP[23].x);\n"
"#endif\n"
"#ifdef F_FINISH\n"
"  { if (uP[24].x > 0.0) { vec2 dc = (uv - 0.5) * uP[24].x * 0.06; vec3 b0 = texture2D(uTex, uv).rgb; c.r += texture2D(uTex, uv + dc).r - b0.r; c.b += texture2D(uTex, uv - dc).b - b0.b; }\n"
"    if (uP[24].y > 0.0) { vec2 o = uRes.zw; vec3 bl = (texture2D(uTex, uv + vec2(o.x, 0.0)).rgb + texture2D(uTex, uv - vec2(o.x, 0.0)).rgb +\n"
"        texture2D(uTex, uv + vec2(0.0, o.y)).rgb + texture2D(uTex, uv - vec2(0.0, o.y)).rgb) * 0.25;\n"
"      vec3 base = texture2D(uTex, uv).rgb; float d = luma(base - bl); c += clamp(d, -0.08, 0.08) * uP[24].y * 1.5; }\n"
"    c *= vec3(uP[25].y, uP[25].z, uP[25].w);\n"
"    float l = luma(c); float k = uP[24].z; float adapt = 1.0 - abs(l - 0.5) * 1.2;\n"   // adaptive: mid-tones get the most, deep shadows / highlights the least
"    c = mix(c, (c - 0.5) * k + 0.5, clamp(adapt, 0.2, 1.0));\n"
"    c = mix(vec3(luma(c)), c, uP[24].w);\n"
"    c = pow(max(c, 0.0), vec3(1.0 / uP[25].x)); }\n"
"#endif\n"
"#ifdef F_TONEMAP\n"
"  { vec3 x = c * exp2(uP[26].y) * 1.6; c = mix(c, tmNorm(x), uP[26].w); }\n"
"#endif\n"
"#ifdef F_VIGNETTE\n"
"  { vec2 d = (uv - 0.5) * mix(vec2(uRes.x / uRes.y, 1.0), vec2(1.0), uP[27].w) * 2.0; float r = length(d) / max(uP[27].y, 0.01);\n"
"    float v = smoothstep(1.0 - uP[27].z, 1.0 + uP[27].z * 0.5, r); c *= 1.0 - v * uP[27].x; }\n"
"#endif\n"
"  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
"}\n"
"#endif\n";

struct RT { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
struct Prog { GLuint id = 0; std::map<std::string, GLint> loc; GLint u(const char* n) { auto it = loc.find(n); if (it != loc.end()) return it->second; GLint l = glGetUniformLocation(id, n); loc[n] = l; return l; } };

struct State
{
    bool failed = false; int fails = 0;
    GLuint scene = 0; int sw = 0, sh = 0; GLenum sfmt = GL_RGB;
    RT a, b, q1, q2, h1, h2, bl1, bl2, bl3, dof1, dof2;
    std::map<std::string, Prog> progs;
    float prevVP[16]; float prevCam[3] = {0, 0, 0}; bool havePrev = false;
    GLuint dummy = 0;
} S;

const float kTri[6] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };

void Del(RT& r) { if (r.fbo) glDeleteFramebuffers(1, &r.fbo); if (r.tex) glDeleteTextures(1, &r.tex); r = RT(); }
bool Make(RT& r, int w, int h)
{
    if (w < 1) w = 1; if (h < 1) h = 1;
    if (r.tex && r.w == w && r.h == h) return true;
    Del(r);
    glGenTextures(1, &r.tex); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, r.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &r.fbo); glBindFramebuffer(GL_FRAMEBUFFER, r.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r.tex, 0);
    r.w = w; r.h = h;
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

GLuint Compile(GLenum type, const std::string& src, const char* tag)
{
    GLuint s = glCreateShader(type); const char* p = src.c_str(); glShaderSource(s, 1, &p, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024] = ""; glGetShaderInfoLog(s, sizeof(log), nullptr, log); snprintf(g_st.status, sizeof(g_st.status), "%s: %.100s", tag, log); glDeleteShader(s); return 0; }
    return s;
}

Prog* Get(const std::string& defs)
{
    auto it = S.progs.find(defs);
    if (it != S.progs.end()) return it->second.id ? &it->second : nullptr;
    Prog& P = S.progs[defs];
    std::string fs = std::string(defs) + kHead + kBody;
    GLuint vs = Compile(GL_VERTEX_SHADER, kVS, "OtherRender vs"), f = Compile(GL_FRAGMENT_SHADER, fs, "OtherRender fs");
    if (vs && f)
    {
        GLuint p = glCreateProgram(); glAttachShader(p, vs); glAttachShader(p, f); glBindAttribLocation(p, 0, "aPos"); glLinkProgram(p);
        GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (ok) P.id = p; else { glDeleteProgram(p); snprintf(g_st.status, sizeof(g_st.status), "OtherRender: link failed"); }
    }
    if (vs) glDeleteShader(vs); if (f) glDeleteShader(f);
    if (!P.id && ++S.fails > 6) S.failed = true;
    g_st.variants = (int)S.progs.size();
    return P.id ? &P : nullptr;
}

void Draw() { glBindBuffer(GL_ARRAY_BUFFER, 0); for (int i = 1; i < 8; ++i) glDisableVertexAttribArray(i); glEnableVertexAttribArray(0);
              glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, kTri); glDrawArrays(GL_TRIANGLES, 0, 3); ++g_st.passes; }
void Tex(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); }
void To(const RT& r) { glBindFramebuffer(GL_FRAMEBUFFER, r.fbo); glViewport(0, 0, r.w, r.h); }

// sky colours estimated from the sun height (the game's timecycle sky colours are not exported on both builds)
void SkyColours(const Frame& f, float night, float h[3], float z[3])
{
    const float e = f.sun[2];
    const float day = e > 0.25f ? 1.f : (e < -0.1f ? 0.f : (e + 0.1f) / 0.35f);
    const float set = (e > -0.1f && e < 0.3f) ? 1.f - fabsf(e - 0.08f) / 0.22f : 0.f;
    const float hd[3] = { 0.70f, 0.78f, 0.88f }, zd[3] = { 0.30f, 0.48f, 0.78f };
    const float hs[3] = { 0.95f, 0.62f, 0.40f }, zs[3] = { 0.35f, 0.38f, 0.55f };
    const float hn[3] = { 0.06f, 0.07f, 0.11f }, zn[3] = { 0.02f, 0.03f, 0.06f };
    const float s = set < 0.f ? 0.f : (set > 1.f ? 1.f : set);
    for (int i = 0; i < 3; ++i)
    {
        float hh = hn[i] + (hd[i] - hn[i]) * day, zz = zn[i] + (zd[i] - zn[i]) * day;
        hh += (hs[i] - hh) * s * 0.7f; zz += (zs[i] - zz) * s * 0.4f;
        const float g = 0.55f * (0.3f + 0.7f * day);   // rain: grey
        hh += (g - hh) * f.rain * 0.7f; zz += (g * 0.9f - zz) * f.rain * 0.7f;
        h[i] = hh; z[i] = zz;
    }
    (void)night;
}

void Common(Prog& P, const Frame& f, const RT* tgt, float night, const float skyH[3], const float skyZ[3], bool motion)
{
    glUseProgram(P.id);
    glUniform1i(P.u("uTex"), 0); glUniform1i(P.u("uDepth"), 1); glUniform1i(P.u("uAux"), 2); glUniform1i(P.u("uAux2"), 3); glUniform1i(P.u("uLut"), 4);
    const float w = tgt ? (float)tgt->w : (float)f.w, h = tgt ? (float)tgt->h : (float)f.h;
    glUniform4f(P.u("uRes"), w, h, 1.f / w, 1.f / h);
    glUniformMatrix4fv(P.u("uIVP"), 1, GL_FALSE, f.ivp);
    glUniformMatrix4fv(P.u("uVP"), 1, GL_FALSE, f.vp);
    glUniformMatrix4fv(P.u("uPVP"), 1, GL_FALSE, S.havePrev ? S.prevVP : f.vp);
    glUniform4f(P.u("uCam"), f.cam[0], f.cam[1], f.cam[2], f.time);
    glUniform4f(P.u("uFwd"), f.fwd[0], f.fwd[1], f.fwd[2], f.haveCam ? 1.f : 0.f);
    glUniform4f(P.u("uSun"), f.sun[0], f.sun[1], f.sun[2], night);
    glUniform4f(P.u("uSunS"), f.sunX, f.sunY, f.sunVis, f.hours);
    glUniform4f(P.u("uEnv"), f.rain, f.wet, f.underwater, f.dt);
    glUniform4f(P.u("uSkyH"), skyH[0], skyH[1], skyH[2], 0.f);
    glUniform4f(P.u("uSkyZ"), skyZ[0], skyZ[1], skyZ[2], 0.f);
    glUniform4f(P.u("uDC"), f.cam[0] - S.prevCam[0], f.cam[1] - S.prevCam[1], f.cam[2] - S.prevCam[2], motion ? 1.f : 0.f);
    glUniform4f(P.u("uLutP"), (float)(f.lutN > 1 ? f.lutN : 16), (float)(f.lutTiles > 0 ? f.lutTiles : 16), f.lutW > 0 ? 1.f / f.lutW : 1.f / 256.f, f.lutH > 0 ? 1.f / f.lutH : 1.f / 16.f);
    glUniform4fv(P.u("uP"), 28, g_s.v);
}

} // namespace

void ContextLost() { S = State(); }

bool Render(const Frame& f)
{
    EnsureDefaults();
    g_st.passes = 0; g_st.ok = false;
    if (!Active() || S.failed || f.w < 16 || f.h < 16) { if (S.failed) snprintf(g_st.status, sizeof(g_st.status), "off - shader failed (see the line above)"); return false; }
    const auto t0 = std::chrono::steady_clock::now();
    const bool depth = f.depthTex && f.depthKind && f.haveCam;
    const float night = f.sun[2] > 0.05f ? 0.f : (f.sun[2] < -0.15f ? 1.f : (0.05f - f.sun[2]) / 0.2f);
    float skyH[3], skyZ[3]; SkyColours(f, night, skyH, skyZ);
    const float rainEff = f.rain;

    // which passes this frame
    const bool sky    = depth && ((On(E_STARS) && night > 0.01f && rainEff < 0.98f) || On(E_SKYDOME));
    const bool rays   = depth && On(E_GODRAYS) && f.sunVis > 0.01f && f.sun[2] > 0.f;
    const bool splash = depth && On(E_RAINSPLASH) && (rainEff > 0.02f || V(8 * 4 + 2) > 0.02f);
    const bool refl   = depth && On(E_RAINREFL) && (rainEff > 0.02f || f.wet > 0.02f || V(10 * 4 + 3) > 0.02f);
    const bool fog    = depth && On(E_FOG);
    const bool water  = depth && On(E_WATER);
    const bool vl     = depth && On(E_VLIGHTS) && (f.wet > 0.02f || rainEff > 0.02f) && (night > 0.01f || V(15 * 4 + 3) > 0.01f);
    const bool mxao   = depth && On(E_MXAO);
    const bool ssgi   = depth && On(E_SSGI);
    const bool surf   = rays || splash || refl || fog || water || vl || mxao || ssgi;
    const bool bloom  = On(E_BLOOMDOF) && V(19 * 4 + 0) > 0.5f && V(19 * 4 + 1) > 0.01f;
    const bool dof    = depth && On(E_BLOOMDOF) && V(20 * 4 + 2) > 0.5f && V(20 * 4 + 3) > 0.01f;
    const bool motion = depth && On(E_MOTION) && S.havePrev && V(22 * 4 + 0) > 0.01f;
    const bool lut    = On(E_LUT) && f.lutTex && V(23 * 4) > 0.01f;
    const bool fin    = On(E_FINISH), tm = On(E_TONEMAP), vig = On(E_VIGNETTE) && V(27 * 4) > 0.01f;
    const bool final_ = bloom || dof || motion || lut || fin || tm || vig;
    if (!sky && !surf && !final_)
    {
        snprintf(g_st.status, sizeof(g_st.status), depth ? "on - nothing to draw this frame (night / rain / sun dependent effects)" : "on - waiting for the scene depth / camera");
        if (f.haveCam) { memcpy(S.prevVP, f.vp, sizeof(S.prevVP)); memcpy(S.prevCam, f.cam, sizeof(S.prevCam)); S.havePrev = true; }
        return false;
    }

    glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DITHER); glDisable(GL_POLYGON_OFFSET_FILL); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_FALSE);

    const int w = f.w, h = f.h;
    // grab the scene
    if (!S.scene || S.sw != w || S.sh != h)
    {
        if (S.scene) glDeleteTextures(1, &S.scene);
        GLint ab = 0; glBindFramebuffer(GL_FRAMEBUFFER, f.targetFbo); glGetIntegerv(GL_ALPHA_BITS, &ab); S.sfmt = ab > 0 ? GL_RGBA : GL_RGB;
        glGenTextures(1, &S.scene); Tex(0, S.scene);
        glTexImage2D(GL_TEXTURE_2D, 0, S.sfmt, w, h, 0, S.sfmt, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        S.sw = w; S.sh = h;
        Del(S.a); Del(S.b);
    }
    if (!S.dummy) { glGenTextures(1, &S.dummy); Tex(0, S.dummy); const unsigned char z[4] = {0, 0, 0, 0}; glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, z); }
    glBindFramebuffer(GL_FRAMEBUFFER, f.targetFbo);
    Tex(0, S.scene); glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    Tex(1, depth ? f.depthTex : S.dummy); Tex(2, S.dummy); Tex(3, S.dummy); Tex(4, f.lutTex ? f.lutTex : S.dummy);

    char dk[48]; snprintf(dk, sizeof(dk), "#define DK %d\n", depth ? f.depthKind : 0);
    // count the full-res passes so the last one writes straight into the game's target
    const int nFull = (sky ? 1 : 0) + (surf ? 1 : 0) + (final_ ? 1 : 0);
    int doneFull = 0;
    GLuint cur = S.scene; bool useA = true;
    auto fullTarget = [&](void) -> const RT* {
        ++doneFull;
        if (doneFull == nFull) { glBindFramebuffer(GL_FRAMEBUFFER, f.targetFbo); glViewport(0, 0, w, h); return nullptr; }
        RT& r = useA ? S.a : S.b; useA = !useA;
        if (!Make(r, w, h)) return (const RT*)-1;
        To(r); return &r;
    };
    auto fail = [&](const char* why) { snprintf(g_st.status, sizeof(g_st.status), "%s", why); return false; };

    // ---- 1 Stars, 2 SkyDome
    if (sky)
    {
        std::string d = std::string(dk) + "#define P_SKY\n"; if (On(E_STARS)) d += "#define F_STARS\n"; if (On(E_SKYDOME)) d += "#define F_SKYDOME\n";
        Prog* P = Get(d); if (!P) return fail("sky shader failed");
        const RT* t = fullTarget(); if (t == (const RT*)-1) return fail("render target failed");
        Common(*P, f, t, night, skyH, skyZ, false); Tex(0, cur); Draw();
        if (t) cur = t->tex;
    }
    // ---- 3 GodRays (mask + blur at 1/4)
    GLuint raysTex = S.dummy;
    if (rays)
    {
        const int qw = (w + 3) / 4, qh = (h + 3) / 4;
        if (!Make(S.q1, qw, qh) || !Make(S.q2, qw, qh)) return fail("render target failed");
        Prog* M = Get(std::string(dk) + "#define P_RAYMASK\n"); Prog* B = Get(std::string(dk) + "#define P_RAYBLUR\n");
        if (!M || !B) return fail("god ray shader failed");
        To(S.q1); Common(*M, f, &S.q1, night, skyH, skyZ, false); Tex(0, cur); Draw();
        To(S.q2); Common(*B, f, &S.q2, night, skyH, skyZ, false); Tex(0, S.q1.tex); Draw();
        raysTex = S.q2.tex;
    }
    // ---- 9 MXAO / 10 SSGI (half res)
    GLuint aoTex = S.dummy;
    if (mxao || ssgi)
    {
        const int hw = (w + 1) / 2, hh = (h + 1) / 2;
        if (!Make(S.h1, hw, hh) || !Make(S.h2, hw, hh)) return fail("render target failed");
        std::string d = std::string(dk) + "#define P_AO\n"; if (mxao) d += "#define F_MXAO\n"; if (ssgi) d += "#define F_SSGI\n";
        Prog* A = Get(d); Prog* B = Get(std::string(dk) + "#define P_AOBLUR\n");
        if (!A || !B) return fail("AO shader failed");
        To(S.h1); Common(*A, f, &S.h1, night, skyH, skyZ, false); Tex(0, cur); Draw();
        To(S.h2); Common(*B, f, &S.h2, night, skyH, skyZ, false); Tex(2, S.h1.tex); Draw();
        aoTex = S.h2.tex;
    }
    // ---- 3..10 on the world
    if (surf)
    {
        std::string d = std::string(dk) + "#define P_SURF\n";
        if (rays) d += "#define F_GODRAYS\n"; if (splash) d += "#define F_SPLASH\n"; if (refl) d += "#define F_RREFL\n"; if (fog) d += "#define F_FOG\n";
        if (water) d += "#define F_WATER\n"; if (vl) d += "#define F_VLIGHTS\n"; if (mxao) d += "#define F_MXAO\n"; if (ssgi) d += "#define F_SSGI\n";
        Prog* P = Get(d); if (!P) return fail("surface shader failed");
        const RT* t = fullTarget(); if (t == (const RT*)-1) return fail("render target failed");
        Common(*P, f, t, night, skyH, skyZ, false); Tex(0, cur); Tex(2, raysTex); Tex(3, aoTex); Draw();
        if (t) cur = t->tex;
    }
    // ---- 11 bloom chain (1/4 bright, 1/8 blur x2) + DOF blur (1/4)
    GLuint bloomTex = S.dummy, dofTex = S.dummy;
    if (bloom || dof)
    {
        const int qw = (w + 3) / 4, qh = (h + 3) / 4, ew = (w + 7) / 8, eh = (h + 7) / 8;
        Prog* BL = Get(std::string(dk) + "#define P_BLUR\n"); if (!BL) return fail("blur shader failed");
        if (bloom)
        {
            Prog* BR = Get(std::string(dk) + "#define P_BRIGHT\n"); if (!BR) return fail("bloom shader failed");
            if (!Make(S.bl1, qw, qh) || !Make(S.bl2, ew, eh) || !Make(S.bl3, ew, eh)) return fail("render target failed");
            To(S.bl1); Common(*BR, f, &S.bl1, night, skyH, skyZ, false); Tex(0, cur); Draw();
            const float r = V(19 * 4 + 3);
            Common(*BL, f, &S.bl2, night, skyH, skyZ, false);
            for (int it = 0; it < 2; ++it)
            {
                To(S.bl2); Tex(0, it == 0 ? S.bl1.tex : S.bl3.tex); glUniform4f(BL->u("uDir"), r * (1.f + it) / ew, 0.f, 0.f, 0.f); Draw();
                To(S.bl3); Tex(0, S.bl2.tex); glUniform4f(BL->u("uDir"), 0.f, r * (1.f + it) / eh, 0.f, 0.f); Draw();
            }
            bloomTex = S.bl3.tex;
        }
        if (dof)
        {
            if (!Make(S.dof1, qw, qh) || !Make(S.dof2, qw, qh)) return fail("render target failed");
            Common(*BL, f, &S.dof1, night, skyH, skyZ, false);
            To(S.dof1); Tex(0, cur); glUniform4f(BL->u("uDir"), 2.f / qw, 0.f, 0.f, 0.f); Draw();
            To(S.dof2); Tex(0, S.dof1.tex); glUniform4f(BL->u("uDir"), 0.f, 2.f / qh, 0.f, 0.f); Draw();
            dofTex = S.dof2.tex;
        }
    }
    // ---- 11..16 on the whole picture
    if (final_)
    {
        std::string d = std::string(dk) + "#define P_FINAL\n";
        if (bloom) d += "#define F_BLOOM\n"; if (dof) d += "#define F_DOF\n"; if (motion) d += "#define F_MOTION\n"; if (lut) d += "#define F_LUT\n";
        if (fin) d += "#define F_FINISH\n"; if (tm) d += "#define F_TONEMAP\n"; if (vig) d += "#define F_VIGNETTE\n";
        Prog* P = Get(d); if (!P) return fail("final shader failed");
        const RT* t = fullTarget(); if (t == (const RT*)-1) return fail("render target failed");
        Common(*P, f, t, night, skyH, skyZ, motion); Tex(0, cur); Tex(2, bloomTex); Tex(3, dofTex); Tex(4, f.lutTex ? f.lutTex : S.dummy); Draw();
    }
    if (f.haveCam) { memcpy(S.prevVP, f.vp, sizeof(S.prevVP)); memcpy(S.prevCam, f.cam, sizeof(S.prevCam)); S.havePrev = true; }
    glActiveTexture(GL_TEXTURE0);
    g_st.ok = true;
    g_st.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    snprintf(g_st.status, sizeof(g_st.status), "on - %d passes%s%s", g_st.passes, depth ? "" : " (no scene depth: sky / world effects wait)", f.depthKind == 2 ? ", depth 1/2 res" : "");
    return true;
}

} // namespace psor
