// TyFMCGFX 1.6.20 - [OtherRender] implementation. Include once, in main.cpp of each build (after the GLES2 headers).
#pragma once
#include "ps_otherfx.h"
#include "ps_ground.h"   // 1.6.30 RainReflection ground mask (game collision)
#include "ps_compat.h"   // 1.6.30 GPU class + JPatch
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
    // 1 RainSplash (P7, P8)
    { "Intensity",    "Splash brightness",               0.f,   3.f,   1.0f,  S(7,0), PT_FLOAT },
    { "Density",      "Splash density (at full rain)",   0.f,   1.f,   0.35f, S(7,1), PT_FLOAT },
    { "Spacing",      "Spot spacing (m)",                0.6f,  4.f,   1.4f,  S(7,2), PT_FLOAT },
    { "Life",         "Splash life (s)",                 0.15f, 1.5f,  0.6f,  S(7,3), PT_FLOAT },
    { "Ripple",       "Ripple radius (m)",               0.1f,  1.f,   0.4f,  S(8,0), PT_FLOAT },
    { "Distance",     "Draw distance (m)",               5.f,   60.f,  25.f,  S(8,1), PT_FLOAT },
    { "ManualRain",   "Manual rain (0 = the game's rain)", 0.f, 1.f,   0.0f,  S(8,2), PT_FLOAT },
    // 2 RainReflection (P9..P12, P26) - 1.6.30: ground mirror from the game's ground data, weather fade, rays / blur
    { "Strength",     "Reflection strength",             0.f,   2.f,   1.0f,  S(9,0), PT_FLOAT },
    { "Fresnel",      "Fresnel sharpness",               1.f,   8.f,   4.0f,  S(9,1), PT_FLOAT },
    { "SkyAmount",    "Sky reflection (where rays miss)", 0.f,  1.f,   0.25f, S(9,2), PT_FLOAT },
    { "Darken",       "Wet ground darkening",            0.f,   0.8f,  0.35f, S(9,3), PT_FLOAT },
    { "MaxDistance",  "Reflections fade out (m)",        20.f,  400.f, 160.f, S(10,0), PT_FLOAT },
    { "RayLength",    "Ray length (m)",                  5.f,   200.f, 80.f,  S(10,1), PT_FLOAT },
    { "Rays",         "Rays (more = sharper, fewer = cheaper)", 4.f, 64.f, 40.f, S(10,2), PT_INT },
    { "KeepWet",      "Kept wetness when it is dry",     0.f,   1.f,   0.0f,  S(10,3), PT_FLOAT },
    { "Mirror",       "Mirror (base reflectance)",       0.f,   1.f,   0.35f, S(11,0), PT_FLOAT },
    { "Blur",         "Blur (0 = sharp mirror)",         0.f,   1.f,   0.0f,  S(11,2), PT_FLOAT },
    { "Refine",       "Hit refine steps (sharp edges)",  0.f,   8.f,   5.f,   S(11,3), PT_INT },
    { "Thickness",    "Object thickness (m)",            0.1f,  4.f,   1.2f,  S(12,0), PT_FLOAT },
    { "FadeIn",       "Fade in when rain starts (s)",    0.5f,  120.f, 15.f,  S(12,1), PT_FLOAT },
    { "FadeOut",      "Fade out when rain stops (s)",    0.5f,  300.f, 40.f,  S(12,2), PT_FLOAT },
    { "GroundMask",   "Only on the game's ground",       0.f,   1.f,   1.f,   S(12,3), PT_BOOL },
    { "GroundTol",    "Ground height tolerance (m)",     0.05f, 1.5f,  0.35f, S(26,0), PT_FLOAT },
    { "ShowMask",     "Show the ground mask (debug)",    0.f,   1.f,   0.f,   S(26,1), PT_BOOL },
    // 3 WaterFX (P13, P14)
    { "WaterLevel",   "Water level (m, sea = 0)",       -5.f,   50.f,  0.0f,  S(13,0), PT_FLOAT },
    { "Waves",        "Wave strength",                   0.f,   2.f,   1.0f,  S(13,1), PT_FLOAT },
    { "WaveSpeed",    "Wave speed",                      0.f,   3.f,   1.0f,  S(13,2), PT_FLOAT },
    { "Reflection",   "Reflection",                      0.f,   2.f,   1.0f,  S(13,3), PT_FLOAT },
    { "Glitter",      "Sun / moon glitter",              0.f,   3.f,   1.0f,  S(14,0), PT_FLOAT },
    { "Foam",         "Shore foam",                      0.f,   2.f,   1.0f,  S(14,1), PT_FLOAT },
    { "DeepTint",     "Deep water tint",                 0.f,   1.f,   0.5f,  S(14,2), PT_FLOAT },
    { "Tolerance",    "Surface height tolerance (m)",    0.05f, 3.f,   0.6f,  S(14,3), PT_FLOAT },
    // 4 VehicleLights (P15, P16)
    { "Strength",     "Light on wet road",               0.f,   4.f,   1.4f,  S(15,0), PT_FLOAT },
    { "StreakLength", "Road splash length",              0.f,   0.3f,  0.12f, S(15,1), PT_FLOAT },
    { "Threshold",    "Light brightness threshold",      0.5f,  1.f,   0.8f,  S(15,2), PT_FLOAT },
    { "Daytime",      "Also in daytime",                 0.f,   1.f,   0.0f,  S(15,3), PT_FLOAT },
    { "Spray",        "Rain spray glow",                 0.f,   3.f,   1.0f,  S(16,0), PT_FLOAT },
    { "SprayStart",   "Spray starts at rain amount",     0.f,   1.f,   0.1f,  S(16,1), PT_FLOAT },
    // 5 MXAO (P17)
    { "Amount",       "Ambient occlusion amount",        0.f,   3.f,   1.13f, S(17,0), PT_FLOAT },
    { "Radius",       "Sample radius (m)",               0.2f,  8.f,   1.0f,  S(17,1), PT_FLOAT },
    { "Samples",      "Samples",                         4.f,   16.f,  8.f,   S(17,2), PT_INT },
    { "FadeEnd",      "Fade out at (m)",                 10.f,  400.f, 150.f, S(17,3), PT_FLOAT },
    // 6 SSGI (P18)
    { "Intensity",    "GI intensity",                    0.f,   4.f,   1.0f,  S(18,0), PT_FLOAT },
    { "Radius",       "Search radius (screen width)",    0.01f, 0.3f,  0.08f, S(18,1), PT_FLOAT },
    { "Saturation",   "Bounce colour boost",             0.f,   6.f,   2.0f,  S(18,2), PT_FLOAT },
    { "MaxDist",      "Max light distance (m)",          1.f,   60.f,  16.f,  S(18,3), PT_FLOAT },
    // 7 BloomDOF (P19..P21)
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
    // 8 MotionBlur (P22)
    { "Strength",     "Blur strength",                   0.f,   3.f,   1.0f,  S(22,0), PT_FLOAT },
    { "Samples",      "Samples",                         4.f,   16.f,  8.f,   S(22,1), PT_INT },
    { "MaxBlur",      "Maximum blur length",             0.005f,0.25f, 0.06f, S(22,2), PT_FLOAT },
    { "Protect",      "Keep sharp: closer than (m)",     0.f,   20.f,  4.f,   S(22,3), PT_FLOAT },
    // 10 Finish (P24, P25)
    { "CA",           "Chromatic aberration",            0.f,   0.2f,  0.0f,  S(24,0), PT_FLOAT },
    { "Sharpen",      "Sharpen",                         0.f,   1.5f,  0.3f,  S(24,1), PT_FLOAT },
    { "Contrast",     "Contrast (adaptive)",             0.5f,  1.8f,  1.0f,  S(24,2), PT_FLOAT },
    { "Saturation",   "Saturation",                      0.f,   2.f,   1.0f,  S(24,3), PT_FLOAT },
    { "Gamma",        "Gamma",                           0.5f,  1.8f,  1.0f,  S(25,0), PT_FLOAT },
    { "Red",          "Colour gradient: red",            0.5f,  1.5f,  1.0f,  S(25,1), PT_FLOAT },
    { "Green",        "Colour gradient: green",          0.5f,  1.5f,  1.0f,  S(25,2), PT_FLOAT },
    { "Blue",         "Colour gradient: blue",           0.5f,  1.5f,  1.0f,  S(25,3), PT_FLOAT },
    // 11 Vignette (P27)
    { "Amount",       "Amount",                          0.f,   1.f,   0.35f, S(27,0), PT_FLOAT },
    { "Radius",       "Radius",                          0.f,   2.f,   1.0f,  S(27,1), PT_FLOAT },
    { "Softness",     "Softness",                        0.01f, 2.f,   0.5f,  S(27,2), PT_FLOAT },
    { "Roundness",    "Roundness",                       0.f,   1.f,   0.1f,  S(27,3), PT_FLOAT },
    // 12 StormLight (P28..P31) - 1.6.31: rainy / stormy weather takes the sun away (light, shadows, bloom), cool grey look
    { "Strength",     "Storm look strength",             0.f,   1.5f,  1.0f,  S(28,0), PT_FLOAT },
    { "SunCut",       "Sun light & shadows removed",     0.f,   1.f,   0.85f, S(28,1), PT_FLOAT },
    { "Darken",       "Darker world",                    0.f,   0.7f,  0.28f, S(28,2), PT_FLOAT },
    { "Desaturate",   "Less colour",                     0.f,   1.f,   0.4f,  S(28,3), PT_FLOAT },
    { "CoolTint",     "Cool grey-blue tint",             0.f,   1.f,   0.5f,  S(29,0), PT_FLOAT },
    { "Highlights",   "Tame sun-lit highlights",         0.f,   1.f,   0.65f, S(29,1), PT_FLOAT },
    { "BloomCut",     "Bloom / sun rays / flare removed", 0.f,  1.f,   0.75f, S(29,2), PT_FLOAT },
    { "FadeTime",     "Fade time (s, real time)",        1.f,   120.f, 25.f,  S(29,3), PT_FLOAT },
    { "Cloudy",       "Amount in cloudy weather",        0.f,   1.f,   0.45f, S(30,0), PT_FLOAT },
    { "Foggy",        "Amount in fog / sandstorm",       0.f,   1.f,   0.6f,  S(30,1), PT_FLOAT },
    { "RainGain",     "Falling rain -> storm",           0.f,   6.f,   2.5f,  S(30,2), PT_FLOAT },
    { "Lightning",    "Lightning flash light",           0.f,   2.f,   1.0f,  S(30,3), PT_FLOAT },
    { "SkyGrey",      "Grey sky",                        0.f,   1.f,   0.5f,  S(31,0), PT_FLOAT },
    { "WindBoost",    "Stronger wind in storms",         0.f,   1.5f,  0.6f,  S(31,1), PT_FLOAT },
};
#undef S
const int kParamCount = (int)(sizeof(kParams) / sizeof(kParams[0]));

const EffectInfo kEffects[E_COUNT] = {
    { "RainSplash",     "RainSplash - ripples (automatic in rain)",           "Automatic when it rains: drops hitting the ground with rings and splashes.", true, 0, 7 },
    { "RainReflection", "RainReflection - ground mirror SSR (automatic in rain)", "Automatic in rain: the ground the game reports (roads, pavements, floors - not cars, peds or car roofs) turns into a mirror of what is on screen, with a little sky. Fades in when the rain starts and out when it stops. Sharp: more rays, no blur. Cheaper: fewer rays, some blur.", true, 7, 17 },
    { "WaterFX",        "WaterFX - waves, glitter & foam (BETA)",                   "Waves, sky / object reflection, sun glitter and shore foam on the sea (at the water level).", false, 24, 8 },
    { "VehicleLights",  "VehicleLights - road splash",    "Car lights and lamps streak on the wet road and glow in the rain spray.", true, 32, 6 },
    { "MXAO",           "MXAO - contact ambient occlusion",                           "Ambient occlusion: contact shade in corners and under objects.", false, 38, 4 },
    { "SSGI",           "SSGI - bounce light",                           "Bounce light: bright coloured surfaces tint the surfaces next to them.", false, 42, 4 },
    { "BloomDOF",       "BloomDOF - bloom & far blur",         "Glow around bright light, and an optional far blur.", false, 46, 12 },
    { "MotionBlur",     "MotionBlur",                     "Blur when the camera turns or moves fast. Near things (your player / car) stay sharp.", false, 58, 4 },
    { "Finish",         "Finish - CA, sharpen, colour, contrast", "Chromatic aberration, sharpen, colour gradient and contrast-adaptive contrast.", true, 62, 8 },
    { "Vignette",       "Vignette",                       "Darker screen edges. The only vignette in the mod.", true, 70, 4 },
    { "StormLight",     "StormLight - dark rainy / stormy light (automatic)", "Automatic with the weather: in rain, storms, clouds and fog the sun no longer lights the world. Sun shadows fade out, buildings, houses, trees, grass and objects lose the sun-lit look, colours go grey-blue, bloom / sun rays / lens flare drop, and lightning lights everything for a moment. Fades in and out smoothly in real time, at any clock speed (8-slot or 24-hour time cycle).", true, 74, 14 },
};

namespace {
Settings g_s; bool g_init = false; unsigned g_savedGen = 0; Stats g_st;
bool g_freshIni = false; int g_tier = -1;   // 1.6.30: first run -> RainReflection quality from the GPU class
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
    if (!f) { g_freshIni = true; Save(path); return; }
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
        if (!strcmp(sec, "OtherRender")) continue;   // 1.6.22: no master switch any more (each effect has its own)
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
    g_s.on[E_WATER] = false;   // 1.6.31: WaterFX removed (an old ini with Enabled = 1 does not bring it back)
    ++g_s.gen; g_savedGen = g_s.gen;
}

void Save(const char* path)
{
    EnsureDefaults();
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "; TyFMCGFX [OtherRender] - 11 effects, always run in this order (top to bottom). 1 = on, 0 = off.\n");
    fprintf(f, "; Each effect is shown in the menu tab it belongs to (Lighting, Water & Rain, Post Process).\n");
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
    for (int e = 0; e <= E_MOTION; ++e) if (g_s.on[e]) return true;   // 1..9 use the depth / camera (Finish / Vignette don't)
    return false;
}
const Stats& GetStats() { return g_st; }

// ======================================================================================================== GLSL
namespace {

const char* kVS =
"attribute vec2 aPos; varying vec2 vUV;\n"
"void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";

// Shared header. DK = depth kind. P_AO / P_AOBLUR / P_SURF / P_BRIGHT / P_BLUR / P_FINAL select the pass.
const char* kHead =
"#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
"varying vec2 vUV;\n"
"uniform sampler2D uTex;\n"       // unit 0: the picture so far
"uniform sampler2D uDepth;\n"     // unit 1
"uniform sampler2D uAux;\n"       // unit 2: AO+GI / bloom
"uniform sampler2D uAux2;\n"      // unit 3: DOF blur
"uniform vec4 uRes;\n"            // w, h, 1/w, 1/h of the target
"uniform mat4 uIVP; uniform mat4 uVP; uniform mat4 uPVP;\n"
"uniform vec4 uCam;\n"            // camera world xyz, w time (s)
"uniform vec4 uFwd;\n"            // camera forward, w 1 = camera known
"uniform vec4 uSun;\n"            // toward the sun, w night 0..1
"uniform vec4 uSunS;\n"           // sun screen uv, z visible, w hours
"uniform vec4 uEnv;\n"            // rain, wetness, underwater, dt
"uniform vec4 uSkyH; uniform vec4 uSkyZ;\n"   // horizon / zenith sky colour (CPU estimate), w = fog colour mix
"uniform vec4 uDC;\n"             // camera moved since last frame (xyz), w motion valid
"uniform vec4 uDir;\n"            // blur direction / misc per pass
"uniform vec4 uP[32];\n"
"uniform vec4 uStorm;\n"   // 1.6.31 x storm 0..1 (strength applied), y lightning flash, z day 0..1, w 1 = StormLight on

"uniform sampler2D uGround;\n"   // unit 4: 1.6.30 ground height grid from the game (RG height, B valid)
"uniform vec4 uGrid;\n"          // centre cell x, y (mod cells), height base - camera z, 1 = grid usable
"uniform vec4 uGrid2;\n"         // camera xy - centre cell origin (m): everything camera relative = safe on mediump GPUs
"uniform vec4 uWet;\n"           // x rain-reflection fade (weather), y cell size (m), z cells per side, w 1 = use the ground grid
"float hash12(vec2 p){ vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }\n"
"vec2 hash22(vec2 p){ vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }\n"
"float vnoise(vec2 p){ vec2 i = floor(p); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
"  return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x), mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y); }\n"
"float fbm(vec2 p){ float a = 0.5, s = 0.0; for (int i = 0; i < 5; ++i) { s += a * vnoise(p); p = p * 2.03 + vec2(17.1, 9.3); a *= 0.5; } return s; }\n"
"float luma(vec3 c){ return dot(c, vec3(0.2126, 0.7152, 0.0722)); }\n"
// 1.6.31 StormLight: in rain / storms the sun is behind the clouds. The game's prelit buildings, trees and grass keep their
// sunny daytime colours, so the sun-lit highlights are pulled down toward an overcast level, the world gets darker, greyer
// and a little cool, and the sky turns grey. Lightning (CWeather::LightningFlash) lights everything for a moment.
"#ifdef F_STORM\n"
"vec3 stormGrade(vec3 c, bool world){\n"
"  float k = clamp(uStorm.x, 0.0, 1.5); float fl = uStorm.y * uP[30].w;\n"
"  if (k > 0.001) { float l = luma(c);\n"
"    if (world) { float knee = mix(0.55, 0.30, uStorm.z); float hl = clamp(uP[29].y * k, 0.0, 1.0);\n"
"      float lc = l > knee ? knee + (l - knee) * (1.0 - 0.75 * hl) : l; c *= lc / max(l, 1e-4);\n"
"      c *= 1.0 - clamp(uP[28].z * k, 0.0, 0.9) * (0.45 + 0.55 * uStorm.z); }\n"
"    else c = mix(c, vec3(l) * vec3(0.92, 0.96, 1.02) * (1.0 - 0.15 * k), clamp(uP[31].x * k, 0.0, 1.0));\n"
"    c = mix(c, vec3(luma(c)), clamp(uP[28].w * k, 0.0, 1.0));\n"
"    c *= mix(vec3(1.0), vec3(0.90, 0.97, 1.08), clamp(uP[29].x * k, 0.0, 1.0)); }\n"
"  if (fl > 0.001) c += (c * 0.9 + vec3(0.04)) * vec3(0.82, 0.88, 1.0) * fl * 0.6;\n"
"  return c; }\n"
"#endif\n"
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
// ---------------------------------------------------------------- 6 MXAO + 7 SSGI (half res, from depth + the picture)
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
// ---------------------------------------------------------------- 1 .. 7 on the world (full res)
"#ifdef P_SURF\n"
"vec3 ssr(vec3 p, vec3 r, float len, float steps, out float hit){\n"
"  hit = 0.0;\n"
"  for (int i = 0; i < 20; ++i) { if (float(i) >= steps) break; float f = (float(i) + 1.0) / steps; float t = len * f * f;\n"
"    vec3 q = p + r * t; float w; vec2 s = toScreen(q, w); if (w <= 0.1 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) break;\n"
"    vec3 sp; if (geo(s, sp)) { float dq = length(q), ds = length(sp); if (ds < dq && dq - ds < 1.5 + t * 0.08) {\n"
"      vec2 e = min(s, 1.0 - s); hit = clamp(min(e.x, e.y) * 10.0, 0.0, 1.0) * (1.0 - f * 0.5); return texture2D(uTex, s).rgb; } }\n"
"  }\n"
"  return vec3(0.0); }\n"
// 1.6.30 RainReflection ray: many short steps (Rays), then a binary refine on the step that crossed the scene, so the
// mirrored silhouette ends exactly at the object (no SSAO / no blur needed for the edge). Depth is compared along the
// camera forward (view z), with a thickness so rays pass behind thin things instead of smearing them.
// A flat mirror never reflects its own plane: hits at the ground height are rejected (stops grazing self-hits far away).
"#ifdef F_RREFL\n"
"float vz(vec3 q){ return dot(q, uFwd.xyz); }\n"
"vec3 mirrorRay(vec3 p, vec3 r, out float hit, out float tHit){\n"
"  hit = 0.0; tHit = 0.0;\n"
"  float len = uP[10].y, steps = uP[10].z, thick = uP[12].x;\n"
"  float tPrev = 0.0; float tCur = 0.0; bool found = false; vec2 sHit = vec2(0.0); float rz = abs(dot(r, uFwd.xyz));\n"
"  for (int i = 0; i < 64; ++i) { if (float(i) >= steps) break;\n"
"    float f = (float(i) + 0.5) / steps; tCur = len * f * f + 0.05;\n"   // 1.6.31: no per-pixel jitter (it was the static / dots)
"    vec3 q = p + r * tCur; float w; vec2 s = toScreen(q, w);\n"
"    if (w <= 0.05 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0) break;\n"
"    vec3 sp; if (geo(s, sp)) { float d = vz(q) - vz(sp);\n"
"      float tk = thick + (tCur - tPrev) * rz + tCur * 0.02;\n"   // the step length counts too: long steps do not jump over things
"      if (d > 0.02 && d < tk && sp.z > p.z + 0.04 + tCur * 0.012) { found = true; sHit = s; break; } }\n"
"    tPrev = tCur; }\n"
"  if (!found) return vec3(0.0);\n"
"  float lo = tPrev, hi = tCur;\n"
"  for (int k = 0; k < 8; ++k) { if (float(k) >= uP[11].w) break; float m = 0.5 * (lo + hi);\n"
"    vec3 q = p + r * m; float w; vec2 s = toScreen(q, w); vec3 sp;\n"
"    if (geo(s, sp) && vz(q) > vz(sp)) { hi = m; sHit = s; } else lo = m; }\n"
"  tHit = hi; vec2 e = min(sHit, 1.0 - sHit);\n"
"  hit = clamp(min(e.x, e.y) * 12.0, 0.0, 1.0) * (1.0 - smoothstep(len * 0.7, len, tHit));\n"
"  vec3 col = texture2D(uTex, sHit).rgb;\n"
"  if (uP[11].z > 0.001) {\n"   // Blur: grows with the distance to the reflected thing (contact stays sharp)
"    float rad = uP[11].z * 0.025 * clamp(tHit / (tHit + 6.0), 0.0, 1.0); float a = 0.7854;\n"
"    vec2 o1 = vec2(cos(a), sin(a)) * rad * vec2(uRes.y / uRes.x, 1.0); vec2 o2 = vec2(-o1.y, o1.x);\n"
"    col = col * 0.2 + (texture2D(uTex, sHit + o1).rgb + texture2D(uTex, sHit - o1).rgb + texture2D(uTex, sHit + o2).rgb + texture2D(uTex, sHit - o2).rgb) * 0.2; }\n"
"  return col; }\n"
// ground mask: compare the pixel height with the game's ground at the 4 nearest cells (min distance = curbs / steps keep their edge)
"float gCell(vec2 rel, float z, out float ok){\n"   // rel = cell offset from the centre cell, z = height above the camera
"  ok = 0.0; if (abs(rel.x) > uWet.z * 0.5 - 1.0 || abs(rel.y) > uWet.z * 0.5 - 1.0) return 1e4;\n"
"  vec4 t = texture2D(uGround, (mod(rel + uGrid.xy, uWet.z) + 0.5) / uWet.z); if (t.b < 0.5) return 1e4;\n"
"  float h = (t.r * 65280.0 + t.g * 255.0 - 32768.0) / 32768.0 * 256.0 + uGrid.z; ok = 1.0; return abs(z - h); }\n"
"float groundMask(vec3 p, float dist, out float known){\n"
"  vec2 g = (p.xy + uGrid2.xy) / uWet.y - 0.5; vec2 i = floor(g); float o0, o1, o2, o3;\n"
"  float d = min(min(gCell(i, p.z, o0), gCell(i + vec2(1.0, 0.0), p.z, o1)), min(gCell(i + vec2(0.0, 1.0), p.z, o2), gCell(i + vec2(1.0, 1.0), p.z, o3)));\n"
"  known = max(max(o0, o1), max(o2, o3)); float tol = uP[26].x + dist * 0.006;\n"
"  return 1.0 - smoothstep(tol, tol * 2.0, d); }\n"
"#endif\n"
"void main(){\n"
"  vec3 c = texture2D(uTex, vUV).rgb; vec3 p; bool g = geo(vUV, p);\n"
"#ifdef F_STORM\n"
"  { bool wld = g;\n"
"#if DK == 0\n"
"    wld = true;\n"
"#endif\n"
"    c = stormGrade(c, wld); }\n"
"#endif\n"
"  float rain = uEnv.x, wetG = uEnv.y, night = uSun.w, t = uCam.w;\n"
"  if (g) {\n"
"    vec3 n = normalAt(vUV, p); float dist = length(p); vec3 wp = p + uCam.xyz; vec3 v = p / max(dist, 1e-3);\n"
"    bool water = false;\n"
"#ifdef F_WATER\n"
"    water = n.z > 0.85 && abs(wp.z - uP[13].x) < uP[14].w + dist * 0.004;\n"
"#endif\n"
"    vec3 nr = n; float reflMask = 0.0;\n"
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
// 1.6.30: the mirror is drawn only where the GAME says the ground is (uGround), flat (0,0,1) normal + the splash ripples,
// strength from the weather fade (uWet.x: up when it rains, down when it stops), a little sky where the rays find nothing.
"    { float wet = uWet.x; if (wet > 0.005 && !water && dist < uP[10].x) {\n"
"      float known = 0.0, gm = 1.0;\n"
"      if (uWet.w > 0.5 && uGrid.w > 0.5) gm = groundMask(p, dist, known);\n"
"      float fb = smoothstep(0.88, 0.97, n.z);\n"   // outside the 160 m grid / not sampled yet: only clearly level surfaces
"      gm = mix(fb, gm * step(0.55, n.z), known);\n"
"      if (uP[26].y > 0.5) { c = mix(c, vec3(1.0, 0.1, 0.1), gm * 0.6); }\n"
"      else if (gm > 0.01) {\n"
"        vec3 nm = normalize(vec3(0.0, 0.0, 1.0) + (nr - n));\n"
"        float amt = wet * gm * (1.0 - smoothstep(uP[10].x * 0.6, uP[10].x, dist));\n"
"        c *= 1.0 - uP[9].w * amt;\n"
"        vec3 r = reflect(v, nm); float hit, th; vec3 rc = mirrorRay(p, r, hit, th);\n"
"#ifdef F_STORM\n"
"        rc = stormGrade(rc, true);\n"
"#endif\n"
"        float fr = uP[11].x + (1.0 - uP[11].x) * pow(1.0 - max(dot(-v, nm), 0.0), uP[9].y);\n"
"        float w = clamp(fr * amt * uP[9].x, 0.0, 0.95);\n"
"        c = mix(c, rc, w * hit);\n"
"        c += skyCol(r) * mix(1.0, 0.3, night) * uP[9].z * w * (1.0 - hit);\n"
"        reflMask = w; } } }\n"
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
"      c *= 1.0 - clamp(a.a * uP[17].x * 0.6, 0.0, 0.9) * (1.0 - reflMask);\n"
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
"  c += texture2D(uAux, uv).rgb * uP[19].y * (1.0 - clamp(uStorm.x * uP[29].z, 0.0, 1.0));\n"   // bloom after the blurs (it is the glow on the light)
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
    float wetFade = 0.f;            // 1.6.30 RainReflection weather fade 0..1
    float grid[4] = {0, 0, 0, 0};   // psground::Upload result for this frame
} S;

// 1.6.31 StormLight state: kept across a GL context loss (no GL objects)
struct StormState { float storm = 0.f, target = 0.f, flash = 0.f, day = 1.f; bool init = false; } ST;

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
    glUniform1i(P.u("uTex"), 0); glUniform1i(P.u("uDepth"), 1); glUniform1i(P.u("uAux"), 2); glUniform1i(P.u("uAux2"), 3);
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
    glUniform4fv(P.u("uP"), kSlots / 4, g_s.v);
    glUniform4f(P.u("uStorm"), ST.storm * V(28 * 4 + 0), ST.flash, ST.day, On(E_STORM) ? 1.f : 0.f);
    glUniform1i(P.u("uGround"), 4);
    {   // 1.6.30: camera-relative grid numbers (no world-size floats in the shader)
        const int N = psground::N; const int cx = (int)S.grid[0], cy = (int)S.grid[1];
        const int mx = ((cx % N) + N) % N, my = ((cy % N) + N) % N;
        glUniform4f(P.u("uGrid"), (float)mx, (float)my, S.grid[2] - f.cam[2], S.grid[3]);
        glUniform4f(P.u("uGrid2"), (float)((double)f.cam[0] - (double)cx * psground::kCell), (float)((double)f.cam[1] - (double)cy * psground::kCell), 0.f, 0.f);
    }
    glUniform4f(P.u("uWet"), S.wetFade, psground::kCell, (float)psground::N, V(12 * 4 + 3) > 0.5f && psground::Available() ? 1.f : 0.f);
}

} // namespace

void ContextLost() { S = State(); psground::ContextLost(); }
float RainReflectionFade() { return S.wetFade; }
int   GpuTier() { return g_tier; }
bool  JPatchLoaded() { return pscompat::JP().present; }
bool  JPatchWetRoads() { return pscompat::JPatchWetRoads(); }

// 1.6.31 StormLight -------------------------------------------------------------------------------------------------
// How much each of the game's weathers hides the sun (weather.dat / timecyc order): cloudy LA/SF/Vegas/countryside, rainy
// SF / countryside (the storm weathers), foggy SF, sandstorm. Unknown ids (timecyc mods with more weathers) count as clear;
// falling rain (CWeather::Rain) always counts, so modded storms are covered too.
static float WeatherStorm(int w)
{
    switch (w)
    {
        case 4: case 7: case 12: case 15: return V(30 * 4 + 0);   // CLOUDY_*
        case 8: case 16:                  return 1.f;               // RAINY_SF, RAINY_COUNTRYSIDE (thunder storms)
        case 9:                           return V(30 * 4 + 1);   // FOGGY_SF
        case 19:                          return V(30 * 4 + 1);   // SANDSTORM_DESERT
        default:                          return 0.f;
    }
}
void StormTick(const Frame& f)
{
    EnsureDefaults();
    float dt = f.dt; if (!(dt > 0.f)) dt = 0.f; if (dt > 0.25f) dt = 0.25f;   // real seconds, never game minutes
    float t = 0.f;
    if (On(E_STORM) && f.underwater < 0.5f)
    {
        float wi = f.weatherInterp; if (!(wi >= 0.f)) wi = 0.f; if (wi > 1.f) wi = 1.f;
        if (f.weatherOld >= 0 && f.weatherNew >= 0) t = WeatherStorm(f.weatherOld) * (1.f - wi) + WeatherStorm(f.weatherNew) * wi;
        float r = f.rain; if (!(r > 0.f)) r = 0.f;
        const float fromRain = fminf(r * V(30 * 4 + 2), 1.f);
        if (fromRain > t) t = fromRain;
    }
    ST.target = t;
    const float tau = fmaxf(V(29 * 4 + 3), 1.f);
    if (!ST.init) { ST.storm = t; ST.init = true; }               // loading a save in a storm: no 25 s fade at start-up
    else ST.storm += (t - ST.storm) * (1.f - expf(-dt / tau));
    if (ST.storm < 0.002f && t <= 0.f) ST.storm = 0.f;
    // lightning: quick rise, ~0.35 s decay
    const float fl = (On(E_STORM) && f.lightning > 0.f) ? 1.f : 0.f;
    ST.flash = fl > ST.flash ? fl : ST.flash * expf(-dt / 0.35f);
    if (ST.flash < 0.01f) ST.flash = 0.f;
    const float e = f.sun[2];
    ST.day = e > 0.2f ? 1.f : (e < -0.1f ? 0.f : (e + 0.1f) / 0.3f);
}
float StormFactor()   { EnsureDefaults(); if (!On(E_STORM)) return 0.f; return fminf(ST.storm * V(28 * 4 + 0), 1.f); }
float StormSunCut()   { return fminf(StormFactor() * V(28 * 4 + 1), 1.f); }
float StormBloomCut() { return fminf(StormFactor() * V(29 * 4 + 2), 1.f); }
bool  FwdFromIVP(const float m[16], float fwd[3])
{   // 1.6.32: screen centre at the near and the far plane through the inverse view-projection -> the real look direction
    float a[4], b[4];
    for (int i = 0; i < 4; ++i) { a[i] = m[8 + i] * -1.f + m[12 + i]; b[i] = m[8 + i] + m[12 + i]; }
    if (fabsf(a[3]) < 1e-9f || fabsf(b[3]) < 1e-9f) return false;
    float d[3], l = 0.f;
    for (int i = 0; i < 3; ++i) { d[i] = b[i] / b[3] - a[i] / a[3]; l += d[i] * d[i]; }
    l = sqrtf(l); if (!(l > 1e-6f) || !isfinite(l)) return false;
    for (int i = 0; i < 3; ++i) fwd[i] = d[i] / l;
    return true;
}
bool  MirrorOwnsGround() { EnsureDefaults(); return On(E_RAINREFL) && S.wetFade > 0.01f; }

bool Render(const Frame& f)
{
    EnsureDefaults();
    g_st.passes = 0; g_st.ok = false;
    if (!Active() || S.failed || f.w < 16 || f.h < 16) { if (S.failed) snprintf(g_st.status, sizeof(g_st.status), "off - shader failed (see the line above)"); return false; }
    const auto t0 = std::chrono::steady_clock::now();
    if (g_tier < 0)
    {   // 1.6.30: every GPU class gets a working mirror - low (Mali-G57 ..) cheaper rays + a little blur, high the sharp mirror
        g_tier = pscompat::GpuTier((const char*)glGetString(GL_RENDERER));
        if (g_freshIni)
        {
            const float rays[3] = { 16.f, 28.f, 48.f }, ref[3] = { 3.f, 4.f, 6.f }, blur[3] = { 0.35f, 0.1f, 0.f };
            g_s.v[10 * 4 + 2] = rays[g_tier]; g_s.v[11 * 4 + 3] = ref[g_tier]; g_s.v[11 * 4 + 2] = blur[g_tier]; ++g_s.gen;
        }
    }
    const bool depth = f.depthTex && f.depthKind && f.haveCam;
    const float night = f.sun[2] > 0.05f ? 0.f : (f.sun[2] < -0.15f ? 1.f : (0.05f - f.sun[2]) / 0.2f);
    float skyH[3], skyZ[3]; SkyColours(f, night, skyH, skyZ);
    const float rainEff = f.rain;

    // which passes this frame
    const bool splash = depth && On(E_RAINSPLASH) && (rainEff > 0.02f || V(8 * 4 + 2) > 0.02f);
    // 1.6.30 RainReflection follows the weather: CWeather::Rain (falling rain) drives it up over FadeIn seconds, and once the
    // rain stops it fades out over FadeOut seconds. KeepWet holds a minimum; under water it is off.
    {
        float dt = f.dt; if (!(dt > 0.f)) dt = 0.f; if (dt > 0.25f) dt = 0.25f;
        float target = rainEff * 2.5f; if (target > 1.f) target = 1.f;
        if (V(10 * 4 + 3) > target) target = V(10 * 4 + 3);
        if (f.underwater > 0.5f || !On(E_RAINREFL)) target = 0.f;
        const float tau = target > S.wetFade ? V(12 * 4 + 1) : V(12 * 4 + 2);
        S.wetFade += (target - S.wetFade) * (1.f - expf(-dt / (tau > 0.05f ? tau : 0.05f)));
        if (S.wetFade < 0.001f && target <= 0.f) S.wetFade = 0.f;
    }
    const bool showMask = On(E_RAINREFL) && V(26 * 4 + 1) > 0.5f;
    const bool refl   = depth && On(E_RAINREFL) && (S.wetFade > 0.005f || showMask);
    if (showMask && S.wetFade < 0.006f) S.wetFade = 0.006f;   // the debug view also works when it is dry
    // the game thread samples the ground only while the mirror is visible (or fading in)
    psground::SetCamera(f.cam, f.haveCam && On(E_RAINREFL) && V(12 * 4 + 3) > 0.5f && (S.wetFade > 0.f || rainEff > 0.f || showMask));
    const bool water  = false;   // 1.6.31: WaterFX removed from the menus and switched off (the game's / the deferred water stays)
    const bool vl     = depth && On(E_VLIGHTS) && (f.wet > 0.02f || rainEff > 0.02f) && (night > 0.01f || V(15 * 4 + 3) > 0.01f);
    const bool mxao   = depth && On(E_MXAO);
    const bool ssgi   = depth && On(E_SSGI);
    const bool storm  = On(E_STORM) && (ST.storm * V(28 * 4 + 0) > 0.004f || ST.flash > 0.01f);   // 1.6.31
    const bool surf   = splash || refl || water || vl || mxao || ssgi || storm;
    const bool bloom  = On(E_BLOOMDOF) && V(19 * 4 + 0) > 0.5f && V(19 * 4 + 1) > 0.01f;
    const bool dof    = depth && On(E_BLOOMDOF) && V(20 * 4 + 2) > 0.5f && V(20 * 4 + 3) > 0.01f;
    const bool motion = depth && On(E_MOTION) && S.havePrev && V(22 * 4 + 0) > 0.01f;
    const bool fin    = On(E_FINISH), vig = On(E_VIGNETTE) && V(27 * 4) > 0.01f;
    const bool final_ = bloom || dof || motion || fin || vig;
    if (!surf && !final_)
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
    Tex(1, depth ? f.depthTex : S.dummy); Tex(2, S.dummy); Tex(3, S.dummy);

    char dk[48]; snprintf(dk, sizeof(dk), "#define DK %d\n", depth ? f.depthKind : 0);
    // count the full-res passes so the last one writes straight into the game's target
    const int nFull = (surf ? 1 : 0) + (final_ ? 1 : 0);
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

    // ---- 6 MXAO / 7 SSGI (half res)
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
    // ---- 1..7 on the world
    if (surf)
    {
        if (refl && V(12 * 4 + 3) > 0.5f && psground::Available()) { psground::Upload(S.grid); Tex(4, psground::Texture() ? psground::Texture() : S.dummy); }
        else { S.grid[3] = 0.f; Tex(4, S.dummy); }
        std::string d = std::string(dk) + "#define P_SURF\n";
        if (storm) d += "#define F_STORM\n";
        if (splash) d += "#define F_SPLASH\n"; if (refl) d += "#define F_RREFL\n";
        if (water) d += "#define F_WATER\n"; if (vl) d += "#define F_VLIGHTS\n"; if (mxao) d += "#define F_MXAO\n"; if (ssgi) d += "#define F_SSGI\n";
        Prog* P = Get(d); if (!P) return fail("surface shader failed");
        const RT* t = fullTarget(); if (t == (const RT*)-1) return fail("render target failed");
        Common(*P, f, t, night, skyH, skyZ, false); Tex(0, cur); Tex(3, aoTex); Draw();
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
        if (bloom) d += "#define F_BLOOM\n"; if (dof) d += "#define F_DOF\n"; if (motion) d += "#define F_MOTION\n";
        if (fin) d += "#define F_FINISH\n"; if (vig) d += "#define F_VIGNETTE\n";
        Prog* P = Get(d); if (!P) return fail("final shader failed");
        const RT* t = fullTarget(); if (t == (const RT*)-1) return fail("render target failed");
        Common(*P, f, t, night, skyH, skyZ, motion); Tex(0, cur); Tex(2, bloomTex); Tex(3, dofTex); Draw();
    }
    if (f.haveCam) { memcpy(S.prevVP, f.vp, sizeof(S.prevVP)); memcpy(S.prevCam, f.cam, sizeof(S.prevCam)); S.havePrev = true; }
    Tex(4, 0);   // 1.6.30: do not leave the ground grid bound for the game
    glActiveTexture(GL_TEXTURE0);
    g_st.ok = true;
    g_st.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    snprintf(g_st.status, sizeof(g_st.status), "on - %d passes%s%s, rain mirror %.0f%% (ground %s, %d cells)", g_st.passes, depth ? "" : " (no scene depth: sky / world effects wait)", f.depthKind == 2 ? ", depth 1/2 res" : "",
             S.wetFade * 100.f, psground::Available() ? (S.grid[3] > 0.5f ? "game" : "idle") : "n/a", psground::ValidCells());
    return true;
}

} // namespace psor
