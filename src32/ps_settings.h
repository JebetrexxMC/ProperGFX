// TyFMCGFX (formerly Proper GFX Mobile / Proper Shader Mobile) - settings (files/TyFMCGFX/TyFMCGFX.ini).
// Modelled on how the PC mod is configured: one section per feature, each with an Enabled switch,
// separate Day / Night values for the parameters that matter, and Low / Medium / High presets.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define PS_VERSION     "1.6.29"
#define PS_DIR_NAME    "TyFMCGFX"               // files/TyFMCGFX (1.4-1.5: files/TyFMCGFX, 1.3 and older: files/ProperShader - moved automatically)
#define PS_INI_NAME    "TyFMCGFX.ini"           // 1.4-1.5: TyFMCGFX.ini, 1.3 and older: settings.ini (renamed automatically)
#ifndef PS_BUTTON_MIN_OPACITY
#define PS_BUTTON_MIN_OPACITY 0.05f             // 32-bit build keeps the 1.3 range; the 64-bit build allows a fully transparent button (0.0)
#endif

enum PSTonemap { TM_OFF = 0, TM_ACES = 1, TM_TIMOTHY = 2, TM_REINHARD = 3, TM_AGX = 4, TM_NEUTRAL = 5 };
enum PSQuality { Q_LOW = 0, Q_MEDIUM = 1, Q_HIGH = 2, Q_CUSTOM = 3 };

// A value with a Day and a Night setting; `v` is the live (time-of-day blended) value used by the renderer.
struct DN
{
    float day, night, v;
    DN(float d = 0.f, float n = 0.f) : day(d), night(n), v(d) {}
};

struct PSSettings
{
    // ---- [General] ----
    bool  enabled      = true;
    bool  postFx       = true;
    bool  worldPatch   = true;       // object-shader patches (needs a game restart to (un)install)
    int   quality      = Q_MEDIUM;   // Low / Medium / High / Custom
    int   look         = 0;          // see PS_LookNames
    bool  adaptive     = true;       // adaptive quality governor
    int   targetFps    = 0;          // 0 = 30, 1 = 60
    int   timeOfDay    = 0;          // 0 auto (game clock), 1 force day, 2 force night

    // ---- [SimulateHDR] ----
    bool  hdr          = true;
    int   tonemap      = TM_ACES;
    DN    hdrAmount      { 0.55f, 0.45f };
    DN    exposure       { 0.00f, 0.20f };
    // ---- [AutoExposure] ----
    bool  autoExp      = true;
    float autoBias     = 0.f, autoRange = 1.f, autoSpeed = 1.2f;
    // ---- [Bloom] ----
    bool  bloom        = true;
    DN    bloomIntensity { 0.35f, 0.50f };
    float bloomThreshold = 0.62f, bloomRadius = 1.0f;
    int   bloomLevels = 5;            // 1.6.4 wide bloom chain depth (2..6), fewer = smaller glow, cheaper
    float bloomSoftness = 0.45f;      // 1.6.4 bright-pass soft knee (0 = hard threshold)
    // ---- [SunRays] / [LensFlare] ----
    bool  sunRays      = false;
    float sunRaysIntensity = 0.45f, sunRaysDecay = 0.93f;
    int   sunRaysSamples = 12;        // 1.6.4 [SunRays] Samples (4..32)
    float sunRaysDensity = 0.90f, sunRaysWeight = 1.0f;   // 1.6.4 ray length (fraction of the way to the sun), ray brightness
    bool  lensFlare    = false;
    float lensFlareIntensity = 0.35f;
    // ---- [AntiAliasing] / [Sharpen] ----
    bool  fxaa         = true;
    float fxaaStrength = 0.85f;
    bool  cas          = true;
    float casStrength  = 0.45f;
    // ---- [ColorGrading] ----
    bool  grading      = true;
    int   gradePreset  = 0;
    float gradeAmount  = 1.0f;
    DN    contrast       { 1.05f, 1.05f };
    DN    saturation     { 1.08f, 1.00f };
    float vibrance = 0.20f, temperature = 0.f, tint = 0.f, gamma = 1.f, lift = 0.f, gain = 1.f;
    // ---- [LUT] colour lookup texture: files/TyFMCGFX/<LUTFile> (png / bmp / tga / jpg; 256x16, 1024x32, 4096x64, 64x64, 512x512) ----
    bool  lutOn        = true;
    float lutAmount    = 1.0f;       // 1.4: default 1 (was 0, so a dropped-in LUT seemed to do nothing)
    char  lutFile[64]  = "auto";     // "auto" = the first lut.png / lut.bmp / lut.tga / lut.jpg (any case) in files/TyFMCGFX or files/TyFMCGFX/luts
    // ---- [Dithering] / [Vignette] / [FilmGrain] / [ChromaticAberration] ----
    bool  dither       = true;
    bool  vignette     = true;
    DN    vignetteStrength { 0.30f, 0.40f };
    float vignetteSize = 0.55f;
    bool  grain        = false;
    float grainStrength = 0.25f;
    bool  chromatic    = false;
    float chromaticStrength = 0.35f;
    // ---- [DepthOfField] (tilt-shift, no depth buffer on mobile) ----
    bool  tiltShift    = false;
    float tiltFocus = 0.5f, tiltWidth = 0.22f, tiltStrength = 0.5f;   // 1.6.5: 0.8 -> 0.5 (less blur)
    int   dofMode      = 2;          // 1.6.1: 0 = tilt-shift band, 1 = center focus (circle), 2 = real depth (camera depth pass, ps_shadow.cpp)
    float dofFocusDist = 0.f;        // manual focus distance in metres, 0 = auto focus
    float dofAperture  = 0.6f;       // 1.6.5: 1.0 -> 0.6 (normal, not too much blur) - more = shallower depth of field
    float dofBokeh     = 0.6f;
    float dofRadius    = 0.7f;      // 1.6.5: 1.0 -> 0.7
    // ---- [Underwater] ----
    bool  underwater   = true;
    float underwaterStrength = 1.0f;
    // ---- [HorizonFog] / [SurfaceShading] / [WorldRainfall] / [WaterSurface] ----
    bool  fogOn        = true;
    DN    fogDensity     { 1.0f, 1.0f };
    float fogSoftness  = 0.35f;      // -0.5 harder .. +1 softer (no pow() in the shader)
    bool  surfaceOn    = true;
    float specularMul  = 1.0f, reflectionMul = 1.0f;
    bool  wetWorld     = true;
    float wetStrength  = 1.0f;
    bool  detailOn     = true;       // 1.6.1 [DetailTextures]: the diffuse texture again at 2x tiling as micro detail + relief shading
    float detailStrength = 0.5f;
    float detailRelief = 0.4f;
    bool  enhance      = false;      // 1.6.1 [VisualEnhance]: edge-aware denoise + clarity (own algorithm, runs on any GPU)
    float enhanceClarity = 0.45f;
    float enhanceDenoise = 0.25f;
    float enhanceRadius = 2.5f;
    float tmStrength = 1.f, tmWhite = 1.f, tmContrast = 1.f, tmSaturation = 1.f;   // 1.6.2 [SimulateHDR] tone-mapping controls
    // 1.6.2 prod80 ports (MIT): [ColorBalance] shadows / midtones / highlights RGB shift, [Technicolor] 3-strip film look
    bool  cbOn = false; float cbS[3] = { -0.10f, 0.0f, 0.12f }, cbM[3] = { 0.f, 0.f, 0.f }, cbH[3] = { 0.10f, 0.03f, -0.08f };
    bool  techOn = false; float techStrength = 0.5f, techColor = 0.2f, techBright = 1.0f, techSat = 1.0f;
    bool  waterOn      = true;
    float waterDetail  = 1.0f;
    // ---- [ImprovedZFighting] ----
    bool  zfix         = false;
    float nearClip     = 0.30f;
    // ---- [Shadow] (was [DynamicShadows]) real sun shadow map (buildings, trees, vehicles cast onto the world) ----
    bool  shadows      = true;
    float shadowStrength = 0.55f;
    int   shadowRes    = 2;          // 0 = 512, 1 = 1024, 2 = 2048 (1.6.11 default 2048, like Real Shadow Sun)
    float shadowDist   = 60.f;       // metres around the camera covered by the map (1.6.11: 60 like RSS Radius, sharper)
    float shadowFarDist = 220.f;     // 1.6.15 far map (cascade 2): metres covered around the camera, 0 = off (shadows stay visible far away)
    int   shadowFarRes  = 1;         // 1.6.15 far map size: 0 = 512, 1 = 1024, 2 = 2048
    int   shadowFarCasters = 1800;   // 1.6.15 far map caster budget (redrawn every 2nd frame)
    float shadowBackface = 0.85f;    // 1.6.15 surfaces facing away from the sun are in shadow (walls, the far side of buildings / terrain)
    int   shadowCasters = 1500;      // 1.6.13 Dynamic Shadow: max casters per map (nearest first; Low 900 / Medium 1500 / High 2500)
    int   shadowEvery  = 3;          // re-render the map every N frames (world is static, sun moves slowly)
    float shadowSoft   = 1.0f;       // PCF radius multiplier
    float shadowBias   = 1.0f;       // bias multiplier
    float shadowMinElev = 12.f, shadowMaxElev = 78.f, shadowMoonMaxElev = 60.f;   // 1.6.11 [Shadow] like Real Shadow Sun: never flat / never straight down
    bool  shadowNight = true; float shadowNightStrength = 0.35f;                 // 1.6.11 [Shadow] ShadowsAtNight: the moon casts at night (never 'off')
    float shadowMinSun = 0.05f;      // sun elevation (sin) below which shadows fade out (dusk/night)
    float sunSmoothing = 0.06f;      // low-pass on the sun direction (clock-mod steps)
    bool  shadowDebug  = false;      // overlay the shadow map in a corner
    int   sunSource    = 0;          // 0 = Auto (game's time-cycle sun vector, falls back to the light uniform), 1 = time-cycle sun only, 2 = light uniform only
    bool  shadowTimecyc = true;      // shadow strength follows timecyc.dat (the 'Shdw' column) by hour and weather
    bool  rockstarSunShadows = true;  // 1.6.28 [Shadow] RockstarRealTimeShadow: keep Rockstar's real-time (Advanced) shadow, one per object, none for peds inside cars; 0 = round + car shadow only
    bool  rockstarSunAlign = true;    // 1.6.29 [Shadow] RockstarSunAlign: aim that shadow with the same clamped sun / moon as the world shadows (Real Shadow Sun approach)
    bool  timecycLive = true;        // 1.6.26 [Timecyc] LiveReload: edits to files/data/timecyc.dat and colorcycle.dat apply while the game runs
    int   pedShadows = 0;             // 1.6.19 [Shadow] PedShadows: 1 = peds / player cast into the shadow map with their real animated mesh and
                                      //   Rockstar's own (thin, pixelated, flickering) ped shadow is switched off; 0 = Rockstar's ped shadow
    bool  fxVeryHigh = false;         // 1.6.19 [Shadow] FxQualityVeryHigh: the game's FX quality is held at Very High (like Simple Shadows by
                                      //   Dzeko): Rockstar's real-time shadow for every ped, not only the player (used with PedShadows = 0)
    bool  shadowCastMore = true;      // 1.6.24 [Shadow] CastMore: shiny (reflection-shader) and blended world models / props cast too - kind read from the entity in game memory
    bool  shadowCastVehicles = false; // 1.6.9 [Shadow] CastVehicles: vehicles also cast into the shadow map (off: the game's own car shadow is used)
    bool  shadowGuard  = true;       // crash guard: shadows switch themselves off after a launch that did not survive
    bool  shadowRetry  = false;      // runtime only (menu button): clear the crash guard
    // ---- artistic ----
    bool  cel          = false;
    float celLevels = 5.f, celAmount = 0.85f;
    bool  celWorld     = false;      // read when a shader is compiled (restart to change)
    float celWorldLevels = 4.f;
    bool  outline      = false;
    float outlineStrength = 0.8f, outlineThreshold = 0.22f;
    bool  vhs          = false;
    float vhsStrength  = 0.6f;
    // ---- [Button] / [Menu] ----
    bool  showButton   = true;
    float buttonX = 0.38f, buttonY = 0.95f, buttonScale = 1.0f, buttonOpacity = 0.55f;
    bool  buttonLock   = false;      // [Button] Lock: the floating button can not be dragged (1.6.0)
    bool  buttonCollapse = true;     // shrink to a small dot when idle so it never covers other mods' buttons
    float uiScale      = 1.0f;
    bool  uiSounds     = true;       // 1.6.9 [Menu] ClickSounds: PS2-style click / console intro sounds (sounds/*.ogg or built-in synth)
    float uiSoundVol   = 0.8f;       // 1.6.9 [Menu] SoundVolume 0..1
    // ---- 1.6.5 [Wind] trees (leaves only, rigid trunks), grass / plants (not cacti), flags and cables sway (common/ps_wind.h) ----
    bool  windOn = true; float windIntensity = 1.0f, windSpeed = 1.0f, windRainBoost = 1.0f;
    bool  windTrees = true, windPlants = true, windFlex = true, windDebug = false;
    // ---- 1.6.5 [Clouds] own ray-marched cloud layer drawn right after the game's sky (common/ps_clouds.h) ----
    // ---- 1.6.5 [Log] ----
    bool  logOverlay = false;      // 1.6.6: wind / clouds status drawn on screen while playing
    bool  logVerbose = false;      // more lines in tyfmcgfx_log.txt (every patched shader, every wind model)
};

extern uint32_t g_worldGen;                 // bumped whenever an object-shader uniform may have changed
extern const char* const PS_QualityNames[]; extern const int PS_QualityCount;
extern const char* const PS_LookNames[];    extern const int PS_LookCount;
extern const char* const PS_GradeNames[];   extern const int PS_GradeCount;
extern const char* const PS_DofModeNames[];   extern const int PS_DofModeCount;
extern const char* const PS_DofModeUiNames[];
extern const char* const PS_TonemapNames[]; extern const int PS_TonemapCount;
extern const char* const PS_TimeNames[];    extern const int PS_TimeCount;
extern const char* const PS_SunSourceNames[]; extern const int PS_SunSourceCount;

bool  PS_LoadSettings(PSSettings& s, const char* path);
bool  PS_SaveSettings(const PSSettings& s, const char* path);
void  PS_ResetSettings(PSSettings& s);
void  PS_ApplyQuality(PSSettings& s, int quality);   // Low / Medium / High
void  PS_ApplyLook(PSSettings& s, int look);         // colour/mood looks on top of a quality tier
float PS_NightFactor(int hours, int minutes);        // 0 = full day .. 1 = full night
void  PS_UpdateLive(PSSettings& s, float nightFactor);
