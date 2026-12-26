// TyFMCGFX 1.6.20 - [OtherRender]: the 11-effect chain modelled on OOS Zonka Shaders V2 (both builds).
//
// The effects run in this fixed order, top to bottom. Each one reads the picture the one above it left, so water and
// the rain reflection can never fight over the same pixels (the reason for the order - see docs/RESEARCH_ZonkaV2.md):
//    1 RainSplash (ripples, automatic in rain)   2 RainReflection (ground mirror SSR, 1.6.30)   3 WaterFX (beta)
//    4 VehicleLights (road light + splash)       5 MXAO   6 SSGI   7 BloomDOF   8 MotionBlur
//    9 Finish (CA, sharpen, colour, adaptive contrast)   10 Vignette (the only vignette)
// 1.6.23: Fog and Tonemap were removed (the mod's own HorizonFog / SimulateHDR tone mapping already do that).
// 1.6.21: Stars, SkyDome and GodRays were removed (they looked like a flat fake sky in front of the game's own clouds).
//
// Our own GLSL ES 1.00 (no Zonka / ooshadefx code or textures: its EULA forbids reuploading any part). The Zonka effect
// list, their settings and their order were used as the reference. Runs before TyFMCGFX's own post effects, inside the
// frame (before the HUD). 1.6.22: no own menu page - every effect sits in the tab it belongs to (Lighting, Water & Rain, Post Process).
#pragma once
#include <stdint.h>

namespace psor {

enum Effect { E_RAINSPLASH, E_RAINREFL, E_WATER, E_VLIGHTS,
              E_MXAO, E_SSGI, E_BLOOMDOF, E_MOTION, E_FINISH, E_VIGNETTE, E_STORM, E_COUNT };   // 1.6.31 E_STORM: storm light (runs first, in the world pass)

enum ParamType { PT_FLOAT, PT_INT, PT_BOOL };
struct Param  { const char* key; const char* label; float mn, mx, def; int slot; int type; };
struct EffectInfo { const char* key; const char* title; const char* note; bool defOn; int first, count; };

enum { kSlots = 32 * 4 };   // 1.6.31: P28..P31 StormLight

struct Settings
{
    bool  master = true;
    bool  on[E_COUNT];
    float v[kSlots];
    unsigned gen = 0;          // ++ on every change (the renderer and the ini writer look at it)
};

// Everything the chain needs from the game for one frame (filled by each build's main.cpp)
struct Frame
{
    int      w = 0, h = 0;
    unsigned targetFbo = 0;            // the scene target (read + written)
    unsigned depthTex = 0;             // 0 = none
    int      depthKind = 0;            // 0 none, 1 hardware depth (0..1 window z), 2 TyFMCGFX32 encoded view z (RG log, B geometry)
    bool     haveCam = false;
    float    ivp[16];                  // ndc -> (world - camera), column-major
    float    vp[16];                   // (world - camera) -> clip, column-major
    float    cam[3] = {0, 0, 0};       // camera world position
    float    fwd[3] = {0, 1, 0};       // camera forward (world)
    float    sun[3] = {0, 0, 1};       // toward the sun (CTimeCycle::m_VectorToSun)
    float    sunX = 0.5f, sunY = 0.5f, sunVis = 0.f;
    float    time = 0.f, dt = 0.016f, hours = 12.f;
    float    rain = 0.f, wet = 0.f, underwater = 0.f;
    int      weatherOld = -1, weatherNew = -1;   // 1.6.31 CWeather::OldWeatherType / NewWeatherType (-1 = not known)
    float    weatherInterp = 0.f;               // CWeather::InterpolationValue
    float    lightning = 0.f;                   // CWeather::LightningFlash (0 / 1)
};

struct Stats { int passes = 0; bool ok = false; int variants = 0; char status[192] = ""; float ms = 0.f; };

extern const Param      kParams[];
extern const int        kParamCount;
extern const EffectInfo kEffects[E_COUNT];

Settings&    Cfg();
void         Defaults(Settings& s);
void         Load(const char* path);          // ini (missing keys keep their defaults)
void         Save(const char* path);
void         SaveIfChanged(const char* path); // cheap, call every frame or so
bool         WantsDepth();                     // any enabled effect needs the scene depth / camera
bool         Active();                         // master on and at least one effect on
bool         Render(const Frame& f);           // GL thread, caller saved the GL state
void         ContextLost();
const Stats& GetStats();
int          GpuTier();                        // 1.6.30: -1 not known yet, 0 low, 1 mid, 2 high
bool         JPatchLoaded();                   // 1.6.30 (set by main.cpp from AML)
bool         JPatchWetRoads();                 // JPatch Re3_WetRoadsReflections=1
float        RainReflectionFade();            // 1.6.30: 0..1 weather fade of the ground mirror
// 1.6.31 StormLight: how stormy it is right now (0 clear .. 1 storm), already smoothed over FadeTime seconds of real time
// (not game minutes: the 8-slot timecyc and 24-hour timecyc mods run the clock at different speeds). 0 when StormLight is off.
float        StormFactor();
float        StormSunCut();                   // 0..1: how much of the sun light / sun shadows the storm removes (factor * SunCut)
float        StormBloomCut();                 // 0..1: how much bloom / sun rays / lens flare the storm removes
bool         FwdFromIVP(const float ivp[16], float fwd[3]);   // 1.6.32 camera forward from the matrices (no -Z convention)
bool         MirrorOwnsGround();              // RainReflection is drawing the wet ground (other wet-road reflections stand down)
// GL-free storm update (call once per frame from the game / render thread, before the shadows and the post chain)
void         StormTick(const Frame& f);

} // namespace psor
