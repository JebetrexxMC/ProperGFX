#include "ps_settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

uint32_t g_worldGen = 1;

const char* const PS_QualityNames[] = { "Low", "Medium", "High", "Custom" };   const int PS_QualityCount = 4;
const char* const PS_LookNames[]    = { "Default", "Cinematic", "Vivid", "Soft dream", "Anime", "Noir", "Retro VHS", "GTA VI style", "GTA V style" }; const int PS_LookCount = 9;
const char* const PS_GradeNames[]   = { "Neutral", "Cinematic (teal/orange)", "Warm sunset", "Cold", "Noir", "Vintage", "Vivid" }; const int PS_GradeCount = 7;
const char* const PS_DofModeNames[] = { "TiltShift", "CenterFocus", "Adaptive" }; const int PS_DofModeCount = 3;
const char* const PS_DofModeUiNames[] = { "Tilt-shift (screen band)", "Center circle (screen)", "Real depth (auto focus)" };
const char* const PS_TonemapNames[] = { "Off", "ACES", "Timothy", "Reinhard", "AgX (Filament)", "PBR Neutral (Filament)" }; const int PS_TonemapCount = 6;
const char* const PS_TimeNames[]    = { "Auto", "Day", "Night" }; const int PS_TimeCount = 3;
const char* const PS_SunSourceNames[] = { "Auto", "TimeCycle", "Light" }; const int PS_SunSourceCount = 3;

// ------------------------------------------------------------------ field table
enum FT { FT_BOOL, FT_INT, FT_FLOAT, FT_DN, FT_ENUM, FT_STR, FT_FLOAT_LEGACY };   // LEGACY = read for old ini files, never written
struct Field { const char* sec; const char* key; FT t; size_t off; const char* const* names; int n; };

#define O(m) offsetof(PSSettings, m)
#define B(s, k, m)        { s, k, FT_BOOL,  O(m), nullptr, 0 },
#define I(s, k, m)        { s, k, FT_INT,   O(m), nullptr, 0 },
#define F(s, k, m)        { s, k, FT_FLOAT, O(m), nullptr, 0 },
#define D(s, k, m)        { s, k, FT_DN,    O(m), nullptr, 0 },
#define E(s, k, m, nm, c) { s, k, FT_ENUM,  O(m), nm, c },
#define S(s, k, m)        { s, k, FT_STR,   O(m), nullptr, (int)sizeof(((PSSettings*)0)->m) },
#define L(s, k, m)        { s, k, FT_FLOAT_LEGACY, O(m), nullptr, 0 },

static const Field kFields[] = {
    B("General", "Enabled", enabled) B("General", "PostProcessing", postFx) B("General", "WorldShaderPatches", worldPatch)
    E("General", "Quality", quality, PS_QualityNames, 4) E("General", "Look", look, PS_LookNames, 9)
    B("General", "AdaptiveQuality", adaptive) I("General", "TargetFPS", targetFps) E("General", "TimeOfDay", timeOfDay, PS_TimeNames, 3)
    B("SimulateHDR", "Enabled", hdr) E("SimulateHDR", "Tonemapper", tonemap, PS_TonemapNames, 6)
    F("SimulateHDR", "ToneStrength", tmStrength) F("SimulateHDR", "WhitePoint", tmWhite) F("SimulateHDR", "ToneContrast", tmContrast) F("SimulateHDR", "ToneSaturation", tmSaturation)
    D("SimulateHDR", "Amount", hdrAmount) D("SimulateHDR", "Exposure", exposure)
    B("AutoExposure", "Enabled", autoExp) F("AutoExposure", "Bias", autoBias) F("AutoExposure", "Range", autoRange) F("AutoExposure", "Speed", autoSpeed)
    B("Bloom", "Enabled", bloom) D("Bloom", "Intensity", bloomIntensity) F("Bloom", "Threshold", bloomThreshold) F("Bloom", "Radius", bloomRadius) I("Bloom", "Levels", bloomLevels) F("Bloom", "Softness", bloomSoftness)
    B("SunRays", "Enabled", sunRays) F("SunRays", "Intensity", sunRaysIntensity) F("SunRays", "Decay", sunRaysDecay) I("SunRays", "Samples", sunRaysSamples) F("SunRays", "Density", sunRaysDensity) F("SunRays", "Weight", sunRaysWeight)
    B("LensFlare", "Enabled", lensFlare) F("LensFlare", "Intensity", lensFlareIntensity)
    B("AntiAliasing", "Enabled", fxaa) F("AntiAliasing", "Strength", fxaaStrength)
    B("Sharpen", "Enabled", cas) F("Sharpen", "Strength", casStrength)
    B("ColorGrading", "Enabled", grading) E("ColorGrading", "Grade", gradePreset, PS_GradeNames, 7) F("ColorGrading", "Amount", gradeAmount)
    D("ColorGrading", "Contrast", contrast) D("ColorGrading", "Saturation", saturation) F("ColorGrading", "Vibrance", vibrance)
    F("ColorGrading", "Temperature", temperature) F("ColorGrading", "Tint", tint) F("ColorGrading", "Gamma", gamma)
    F("ColorGrading", "Lift", lift) F("ColorGrading", "Gain", gain) L("ColorGrading", "LUT", lutAmount)
    B("LUT", "Enabled", lutOn) F("LUT", "Amount", lutAmount) S("LUT", "File", lutFile)
    B("Dithering", "Enabled", dither)
    B("Vignette", "Enabled", vignette) D("Vignette", "Strength", vignetteStrength) F("Vignette", "Size", vignetteSize)
    B("FilmGrain", "Enabled", grain) F("FilmGrain", "Strength", grainStrength)
    B("ChromaticAberration", "Enabled", chromatic) F("ChromaticAberration", "Strength", chromaticStrength)
    B("DepthOfField", "Enabled", tiltShift) F("DepthOfField", "Focus", tiltFocus) F("DepthOfField", "Width", tiltWidth) F("DepthOfField", "Strength", tiltStrength)
    E("DepthOfField", "Mode", dofMode, PS_DofModeNames, 3) F("DepthOfField", "Bokeh", dofBokeh) F("DepthOfField", "Radius", dofRadius)
    F("DepthOfField", "FocusDistance", dofFocusDist) F("DepthOfField", "Aperture", dofAperture)
    B("Underwater", "Enabled", underwater) F("Underwater", "Strength", underwaterStrength)
    B("HorizonFog", "Enabled", fogOn) D("HorizonFog", "Density", fogDensity) F("HorizonFog", "Softness", fogSoftness)
    B("SurfaceShading", "Enabled", surfaceOn) F("SurfaceShading", "Specular", specularMul) F("SurfaceShading", "Reflections", reflectionMul)
    B("WorldRainfall", "Enabled", wetWorld) F("WorldRainfall", "Strength", wetStrength)
    B("WaterSurface", "Enabled", waterOn) F("WaterSurface", "Detail", waterDetail)
    B("DetailTextures", "Enabled", detailOn) F("DetailTextures", "Strength", detailStrength) F("DetailTextures", "Relief", detailRelief)
    B("VisualEnhance", "Enabled", enhance) F("VisualEnhance", "Clarity", enhanceClarity) F("VisualEnhance", "Denoise", enhanceDenoise) F("VisualEnhance", "Radius", enhanceRadius)
    B("ColorBalance", "Enabled", cbOn) F("ColorBalance", "ShadowsR", cbS[0]) F("ColorBalance", "ShadowsG", cbS[1]) F("ColorBalance", "ShadowsB", cbS[2])
    F("ColorBalance", "MidtonesR", cbM[0]) F("ColorBalance", "MidtonesG", cbM[1]) F("ColorBalance", "MidtonesB", cbM[2])
    F("ColorBalance", "HighlightsR", cbH[0]) F("ColorBalance", "HighlightsG", cbH[1]) F("ColorBalance", "HighlightsB", cbH[2])
    B("Technicolor", "Enabled", techOn) F("Technicolor", "Strength", techStrength) F("Technicolor", "ColorStrength", techColor)
    F("Technicolor", "Brightness", techBright) F("Technicolor", "Saturation", techSat)
    B("ImprovedZFighting", "Enabled", zfix) F("ImprovedZFighting", "NearClip", nearClip)
    B("DynamicShadow", "Enabled", shadows) F("DynamicShadow", "Strength", shadowStrength) I("DynamicShadow", "Resolution", shadowRes)
    F("DynamicShadow", "Distance", shadowDist) I("DynamicShadow", "UpdateEvery", shadowEvery) F("DynamicShadow", "Softness", shadowSoft)
    F("DynamicShadow", "Bias", shadowBias) F("DynamicShadow", "MinSunElevation", shadowMinSun) F("DynamicShadow", "MinElevation", shadowMinElev) F("DynamicShadow", "MaxElevation", shadowMaxElev) F("DynamicShadow", "MoonMaxElevation", shadowMoonMaxElev) B("DynamicShadow", "ShadowsAtNight", shadowNight) F("DynamicShadow", "NightStrength", shadowNightStrength) F("DynamicShadow", "SunSmoothing", sunSmoothing)
    B("DynamicShadow", "ShowDebug", shadowDebug) I("DynamicShadow", "MaxCasters", shadowCasters)
    F("DynamicShadow", "FarDistance", shadowFarDist) I("DynamicShadow", "FarResolution", shadowFarRes) I("DynamicShadow", "FarMaxCasters", shadowFarCasters) F("DynamicShadow", "BackfaceShadow", shadowBackface)
    E("DynamicShadow", "SunSource", sunSource, PS_SunSourceNames, 3) B("DynamicShadow", "TimecycStrength", shadowTimecyc) B("Timecyc", "LiveReload", timecycLive) B("Shadow", "RockstarRealTimeShadow", rockstarSunShadows) B("Shadow", "RockstarSunAlign", rockstarSunAlign) B("DynamicShadow", "CrashGuard", shadowGuard) B("DynamicShadow", "CastVehicles", shadowCastVehicles) B("DynamicShadow", "CastMore", shadowCastMore) I("DynamicShadow", "PedShadows", pedShadows) B("DynamicShadow", "FxQualityVeryHigh", fxVeryHigh)
    B("CelShading", "Enabled", cel) F("CelShading", "Levels", celLevels) F("CelShading", "Amount", celAmount)
    B("CelShading", "World", celWorld) F("CelShading", "WorldLevels", celWorldLevels)
    B("Outlines", "Enabled", outline) F("Outlines", "Strength", outlineStrength) F("Outlines", "Threshold", outlineThreshold)
    B("VHS", "Enabled", vhs) F("VHS", "Strength", vhsStrength)
    B("Button", "Show", showButton) F("Button", "X", buttonX) F("Button", "Y", buttonY) F("Button", "Size", buttonScale) F("Button", "Opacity", buttonOpacity) B("Button", "AutoCollapse", buttonCollapse) B("Button", "Lock", buttonLock)
    B("Wind", "Enabled", windOn) F("Wind", "Intensity", windIntensity) F("Wind", "Speed", windSpeed) F("Wind", "RainBoost", windRainBoost)
    B("Wind", "Trees", windTrees) B("Wind", "Plants", windPlants) B("Wind", "FlagsAndCables", windFlex) B("Wind", "LogModels", windDebug)
    B("Log", "Verbose", logVerbose) B("Log", "ShowStatusOnScreen", logOverlay)
    F("Menu", "Scale", uiScale) B("Menu", "ClickSounds", uiSounds) F("Menu", "SoundVolume", uiSoundVol)
};
static const int kFieldCount = (int)(sizeof(kFields) / sizeof(kFields[0]));

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline void clampDN(DN& d, float a, float b) { d.day = clampf(d.day, a, b); d.night = clampf(d.night, a, b); d.v = d.day; }

static void Sanitize(PSSettings& s)
{
    s.tonemap = s.tonemap < 0 ? 0 : (s.tonemap > 5 ? 5 : s.tonemap);
    s.quality = s.quality < 0 ? 0 : (s.quality > 3 ? 3 : s.quality);
    s.dofMode = (s.dofMode < 0 || s.dofMode > 2) ? 2 : s.dofMode; s.dofFocusDist = clampf(s.dofFocusDist, 0.f, 500.f); s.dofAperture = clampf(s.dofAperture, 0.2f, 3.f);
    s.dofBokeh = clampf(s.dofBokeh, 0.f, 2.f); s.dofRadius = clampf(s.dofRadius, 0.3f, 3.f);
    s.detailStrength = clampf(s.detailStrength, 0.f, 1.5f); s.detailRelief = clampf(s.detailRelief, 0.f, 1.5f);
    s.enhanceClarity = clampf(s.enhanceClarity, 0.f, 1.5f); s.enhanceDenoise = clampf(s.enhanceDenoise, 0.f, 1.f); s.enhanceRadius = clampf(s.enhanceRadius, 1.f, 5.f);
    s.tmStrength = clampf(s.tmStrength, 0.f, 1.f); s.tmWhite = clampf(s.tmWhite, 0.5f, 8.f); s.tmContrast = clampf(s.tmContrast, 0.6f, 1.6f); s.tmSaturation = clampf(s.tmSaturation, 0.f, 2.f);
    for (int i = 0; i < 3; ++i) { s.cbS[i] = clampf(s.cbS[i], -1.f, 1.f); s.cbM[i] = clampf(s.cbM[i], -1.f, 1.f); s.cbH[i] = clampf(s.cbH[i], -1.f, 1.f); }
    s.techStrength = clampf(s.techStrength, 0.f, 1.f); s.techColor = clampf(s.techColor, 0.f, 1.f); s.techBright = clampf(s.techBright, 0.5f, 1.5f); s.techSat = clampf(s.techSat, 0.f, 1.5f);
    s.look = s.look < 0 ? 0 : (s.look >= PS_LookCount ? 0 : s.look);
    s.gradePreset = s.gradePreset < 0 ? 0 : (s.gradePreset >= PS_GradeCount ? 0 : s.gradePreset);
    s.targetFps = s.targetFps ? 1 : 0;
    s.timeOfDay = s.timeOfDay < 0 || s.timeOfDay > 2 ? 0 : s.timeOfDay;
    clampDN(s.hdrAmount, 0.f, 1.f); clampDN(s.exposure, -3.f, 3.f); clampDN(s.bloomIntensity, 0.f, 1.5f);
    clampDN(s.contrast, 0.5f, 1.6f); clampDN(s.saturation, 0.f, 2.f); clampDN(s.vignetteStrength, 0.f, 1.f);
    clampDN(s.fogDensity, 0.f, 3.f);
    s.autoRange = clampf(s.autoRange, 0.f, 3.f); s.autoSpeed = clampf(s.autoSpeed, 0.1f, 5.f);
    s.gamma = clampf(s.gamma, 0.5f, 2.f); s.sunRaysDecay = clampf(s.sunRaysDecay, 0.80f, 0.99f); s.sunRaysSamples = s.sunRaysSamples < 4 ? 4 : (s.sunRaysSamples > 32 ? 32 : s.sunRaysSamples); s.sunRaysDensity = clampf(s.sunRaysDensity, 0.3f, 1.f); s.sunRaysWeight = clampf(s.sunRaysWeight, 0.f, 3.f);
    s.bloomRadius = clampf(s.bloomRadius, 0.3f, 3.f); s.bloomLevels = s.bloomLevels < 2 ? 2 : (s.bloomLevels > 6 ? 6 : s.bloomLevels); s.bloomSoftness = clampf(s.bloomSoftness, 0.f, 1.f); s.celLevels = clampf(s.celLevels, 2.f, 12.f);
    s.celWorldLevels = clampf(s.celWorldLevels, 2.f, 12.f); s.fogSoftness = clampf(s.fogSoftness, -0.5f, 1.f);
    s.nearClip = clampf(s.nearClip, 0.05f, 2.f);
    s.shadowStrength = clampf(s.shadowStrength, 0.f, 1.f); s.shadowRes = s.shadowRes < 0 ? 0 : (s.shadowRes > 2 ? 2 : s.shadowRes);
    s.shadowDist = clampf(s.shadowDist, 25.f, 160.f); s.shadowFarDist = s.shadowFarDist < 1.f ? 0.f : clampf(s.shadowFarDist, s.shadowDist * 1.5f, 400.f);
    s.shadowFarRes = s.shadowFarRes < 0 ? 0 : (s.shadowFarRes > 2 ? 2 : s.shadowFarRes); s.shadowFarCasters = s.shadowFarCasters < 200 ? 200 : (s.shadowFarCasters > 5000 ? 5000 : s.shadowFarCasters); s.shadowBackface = clampf(s.shadowBackface, 0.f, 1.f); s.shadowEvery = s.shadowEvery < 1 ? 1 : (s.shadowEvery > 10 ? 10 : s.shadowEvery); if (s.shadowCasters >= 0) s.shadowCasters = s.shadowCasters < 200 ? 200 : (s.shadowCasters > 5000 ? 5000 : s.shadowCasters);
    s.pedShadows = 0; s.fxVeryHigh = false; s.shadowCastVehicles = false;   // 1.6.25: CJ / peds / vehicles: only Rockstar's own shadow, the game FX quality is never changed
    s.shadowSoft = clampf(s.shadowSoft, 0.3f, 3.f); s.shadowBias = clampf(s.shadowBias, 0.3f, 3.f);
    s.sunSource = (s.sunSource < 0 || s.sunSource > 2) ? 0 : s.sunSource;
    s.shadowMinSun = clampf(s.shadowMinSun, 0.f, 0.4f); s.shadowMinElev = clampf(s.shadowMinElev, 1.f, 45.f); s.shadowMaxElev = clampf(s.shadowMaxElev, s.shadowMinElev, 89.f); s.shadowMoonMaxElev = clampf(s.shadowMoonMaxElev, s.shadowMinElev, 89.f); s.shadowNightStrength = clampf(s.shadowNightStrength, 0.f, 1.f); s.sunSmoothing = clampf(s.sunSmoothing, 0.005f, 1.f);
    s.buttonX = clampf(s.buttonX, 0.f, 1.f); s.buttonY = clampf(s.buttonY, 0.f, 1.f);
    s.buttonScale = clampf(s.buttonScale, 0.5f, 2.5f); s.buttonOpacity = clampf(s.buttonOpacity, PS_BUTTON_MIN_OPACITY, 1.f);
    s.lutAmount = clampf(s.lutAmount, 0.f, 1.f);
    s.uiScale = clampf(s.uiScale, 0.6f, 2.f); s.uiSoundVol = clampf(s.uiSoundVol, 0.f, 1.f);
    s.windIntensity = clampf(s.windIntensity, 0.f, 3.f); s.windSpeed = clampf(s.windSpeed, 0.1f, 3.f); s.windRainBoost = clampf(s.windRainBoost, 0.f, 3.f);
}

static int EnumFind(const Field& f, const char* v)
{
    for (int i = 0; i < f.n; ++i) if (!strcasecmp(f.names[i], v)) return i;
    int n = atoi(v); return (n >= 0 && n < f.n) ? n : 0;
}

bool PS_LoadSettings(PSSettings& s, const char* path)
{
    FILE* fp = fopen(path, "r");
    if (!fp) return false;
    char line[256], sec[64] = "";
    bool any = false;
    s.windIntensity = -1.f;             // 1.6.5: an ini without [Wind] is older (migrated below)
    s.shadowCasters = -1;               // 1.6.13: an ini without MaxCasters is older (migrated below)
    s.shadowMinElev = -100.f;           // 1.6.11: an ini without MinElevation is older (migrated below)
    s.dofFocusDist = -1.f;              // 1.6.1: an ini without FocusDistance is older: its DoF switches to the real (depth) mode
    while (fgets(line, sizeof(line), fp))
    {
        char* nl = strpbrk(line, "\r\n"); if (nl) *nl = 0;
        char* p = line; while (*p == ' ' || *p == '\t') ++p;
        if (!*p || *p == '#' || *p == ';') continue;
        if (*p == '[') { char* e = strchr(p, ']'); if (e) { *e = 0; snprintf(sec, sizeof(sec), "%s", p + 1); if (!strcasecmp(sec, "DynamicShadows") || !strcasecmp(sec, "Shadow")) snprintf(sec, sizeof(sec), "DynamicShadow"); } continue; }   // 1.6.13: old [Shadow] / [DynamicShadows] -> [DynamicShadow]
        char* eq = strchr(p, '='); if (!eq) continue;
        *eq = 0; char* key = p; char* val = eq + 1;
        for (char* t = eq - 1; t >= key && (*t == ' ' || *t == '\t'); --t) *t = 0;
        while (*val == ' ' || *val == '\t') ++val;
        bool isDay = false, isNight = false; size_t kl = strlen(key);
        if (kl > 4 && !strcasecmp(key + kl - 4, ".Day")) { isDay = true; key[kl - 4] = 0; }
        else if (kl > 6 && !strcasecmp(key + kl - 6, ".Night")) { isNight = true; key[kl - 6] = 0; }
        for (int i = 0; i < kFieldCount; ++i)
        {
            const Field& f = kFields[i];
            if (strcasecmp(f.sec, sec) || strcasecmp(f.key, key)) continue;
            char* base = (char*)&s + f.off; any = true;
            switch (f.t)
            {
                case FT_BOOL:  *(bool*)base = atoi(val) != 0; break;
                case FT_INT:   *(int*)base = atoi(val); break;
                case FT_FLOAT: case FT_FLOAT_LEGACY: *(float*)base = (float)atof(val); break;
                case FT_STR:   { char* e = val + strlen(val); while (e > val && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0; snprintf(base, (size_t)f.n, "%s", val[0] ? val : "auto"); break; }
                case FT_ENUM:  *(int*)base = EnumFind(f, val); break;
                case FT_DN:    { DN* d = (DN*)base; float v = (float)atof(val); if (isNight) d->night = v; else if (isDay) d->day = v; else { d->day = d->night = v; } break; }
            }
            break;
        }
    }
    fclose(fp);
    if (s.shadowMinElev < -50.f)
    {   // 1.6.11 migration: 2048 map (sharper, like Real Shadow Sun), clamped sun 12..78 deg and moon shadows at night - the old ini
        //   kept the 1.6.10 Resolution=1 and switched Shadow off every night
        s.shadowMinElev = 12.f; s.shadowMaxElev = 78.f; s.shadowMoonMaxElev = 60.f; s.shadowNight = true; s.shadowNightStrength = 0.6f;
        if (s.shadowRes < 2) s.shadowRes = 2;
    }
    if (s.shadowCasters < 0)
    {   // 1.6.13 migration: Dynamic Shadow caster budget for the selected preset (low-end friendly)
        s.shadowCasters = s.quality == Q_LOW ? 900 : (s.quality == Q_HIGH ? 2500 : 1500);
        if (s.quality == Q_LOW) { s.shadowDist = 45.f; s.shadowEvery = 3; }
    }
    if (s.windIntensity < -0.5f)
    {   // 1.6.5: ini from 1.6.4 or older. Its depth of field still has the old (too blurry) defaults -> the new, normal ones.
        s.windIntensity = 1.f;
        if (fabsf(s.dofAperture - 1.f) < 1e-3f && fabsf(s.dofRadius - 1.f) < 1e-3f) { s.dofAperture = 0.6f; s.dofRadius = 0.7f; }
        if (fabsf(s.tiltStrength - 0.8f) < 1e-3f) s.tiltStrength = 0.5f;
    }
    if (s.dofFocusDist < -0.5f) { s.dofFocusDist = 0.f; s.dofMode = 2; }
    Sanitize(s);
    return any;
}

bool PS_SaveSettings(const PSSettings& s, const char* path)
{
    FILE* fp = fopen(path, "w");
    if (!fp) return false;
    fprintf(fp, "# TyFMCGFX " PS_VERSION " - TyFMCGFX.ini (also edited by the in-game menu)\n"
                "# One section per feature, like the PC mod. 'Enabled = 0' disables a feature.\n"
                "# Values with .Day / .Night are blended by the game clock.\n");
    char cur[64] = "";
    for (int i = 0; i < kFieldCount; ++i)
    {
        const Field& f = kFields[i];
        if (f.t == FT_FLOAT_LEGACY) continue;
        if (strcmp(cur, f.sec)) { fprintf(fp, "\n[%s]\n", f.sec); snprintf(cur, sizeof(cur), "%s", f.sec); }
        const char* base = (const char*)&s + f.off;
        switch (f.t)
        {
            case FT_BOOL:  fprintf(fp, "%s = %d\n", f.key, *(const bool*)base ? 1 : 0); break;
            case FT_INT:   fprintf(fp, "%s = %d\n", f.key, *(const int*)base); break;
            case FT_FLOAT: fprintf(fp, "%s = %.4f\n", f.key, *(const float*)base); break;
            case FT_STR:   fprintf(fp, "%s = %s\n", f.key, base); break;
            case FT_FLOAT_LEGACY: break;
            case FT_ENUM:  { int v = *(const int*)base; fprintf(fp, "%s = %s\n", f.key, (v >= 0 && v < f.n) ? f.names[v] : "0"); break; }
            case FT_DN:    { const DN* d = (const DN*)base; fprintf(fp, "%s.Day = %.4f\n%s.Night = %.4f\n", f.key, d->day, f.key, d->night); break; }
        }
    }
    fclose(fp);
    return true;
}

void PS_ResetSettings(PSSettings& s)
{
    PSSettings d;   // keep the button / menu placement
    d.showButton = s.showButton; d.buttonLock = s.buttonLock; d.buttonX = s.buttonX; d.buttonY = s.buttonY; d.buttonScale = s.buttonScale;
    d.buttonOpacity = s.buttonOpacity; d.uiScale = s.uiScale; d.uiSounds = s.uiSounds; d.uiSoundVol = s.uiSoundVol; memcpy(d.lutFile, s.lutFile, sizeof(d.lutFile)); d.worldPatch = s.worldPatch; d.celWorld = s.celWorld;
    s = d; ++g_worldGen;
}

// Low / Medium / High: performance tiers (the PC mod ships the same three presets)
void PS_ApplyQuality(PSSettings& s, int q)
{
    if (q < 0 || q > 2) { s.quality = Q_CUSTOM; return; }
    s.quality = q;
    s.hdr = true; s.dither = true; s.fxaa = true; s.grading = true;
    switch (q)
    {
        case Q_LOW:
            // 1.6.13: Low still looks good - tonemap, colour grading, FXAA, a light bloom, vignette and Dynamic Shadow stay on; only the
            //   costly passes (auto exposure, sun rays, lens flare, sharpening) are off
            s.autoExp = false; s.bloom = true; s.sunRays = false; s.lensFlare = false; s.cas = false; s.vignette = true;
             s.bloomIntensity = DN(0.30f, 0.40f); s.bloomRadius = 0.9f;
            s.fxaaStrength = 0.75f; s.shadowRes = 2; s.shadowEvery = 3; s.shadowDist = 45.f; s.shadowCasters = 900; s.shadowFarDist = 160.f; s.shadowFarRes = 0; s.shadowFarCasters = 900; break;
        case Q_MEDIUM:
            s.autoExp = true; s.bloom = true; s.sunRays = true; s.lensFlare = false; s.cas = true; s.vignette = true;
            s.casStrength = 0.40f; s.fxaaStrength = 0.85f; s.shadowRes = 2; s.shadowEvery = 2; s.shadowDist = 60.f; s.shadowCasters = 1500; s.shadowFarDist = 220.f; s.shadowFarRes = 1; s.shadowFarCasters = 1800; break;
        case Q_HIGH:
            s.autoExp = true; s.bloom = true; s.sunRays = true; s.lensFlare = true; s.cas = true; s.vignette = true;
            s.casStrength = 0.50f; s.fxaaStrength = 0.90f; s.bloomRadius = 1.2f; s.shadowRes = 2; s.shadowEvery = 1; s.shadowDist = 80.f; s.shadowCasters = 2500; s.shadowFarDist = 300.f; s.shadowFarRes = 1; s.shadowFarCasters = 3000; break;
    }
    ++g_worldGen;
}

void PS_ApplyLook(PSSettings& s, int p)
{
    s.look = p;
    // reset the look-related values first (not the quality tier / feature switches)
    PSSettings d;
    s.tonemap = d.tonemap; s.hdrAmount = d.hdrAmount; s.exposure = d.exposure; s.bloomIntensity = d.bloomIntensity; s.bloomThreshold = d.bloomThreshold;
    s.bloomRadius = d.bloomRadius; s.contrast = d.contrast; s.saturation = d.saturation; s.vibrance = d.vibrance; s.gradePreset = 0; s.gradeAmount = 1.f;
    s.vignetteStrength = d.vignetteStrength; s.grain = false; s.chromatic = false; s.vhs = false; s.cel = false; s.outline = false;
    s.celWorld = s.celWorld; s.fogDensity = d.fogDensity; s.fogSoftness = d.fogSoftness; s.wetStrength = 1.f; s.lensFlare = (s.quality == Q_HIGH);
    switch (p)
    {
        default: case 0: break;
        case 1: s.hdrAmount = DN(0.7f, 0.6f); s.gradePreset = 1; s.contrast = DN(1.12f, 1.12f); s.saturation = DN(0.98f, 0.92f);
                s.bloomIntensity = DN(0.42f, 0.55f); s.vignetteStrength = DN(0.42f, 0.5f); s.grain = true; s.grainStrength = 0.2f; s.fogSoftness = 0.5f; break;
        case 2: s.tonemap = TM_TIMOTHY; s.gradePreset = 6; s.saturation = DN(1.25f, 1.15f); s.vibrance = 0.4f; s.contrast = DN(1.10f, 1.10f);
                s.bloomIntensity = DN(0.40f, 0.5f); s.wetStrength = 1.2f; break;
        case 3: s.hdrAmount = DN(0.85f, 0.75f); s.bloomIntensity = DN(0.7f, 0.8f); s.bloomThreshold = 0.45f; s.bloomRadius = 1.6f; s.lensFlare = true;
                s.gradePreset = 2; s.gradeAmount = 0.6f; s.fogDensity = DN(1.2f, 1.2f); s.fogSoftness = 0.7f; break;
        case 4: s.cel = true; s.celLevels = 5.f; s.outline = true; s.saturation = DN(1.25f, 1.15f); s.vibrance = 0.3f; s.bloomIntensity = DN(0.28f, 0.35f);
                s.tonemap = TM_REINHARD; s.hdrAmount = DN(0.3f, 0.3f); break;
        case 5: s.gradePreset = 4; s.contrast = DN(1.25f, 1.25f); s.vignetteStrength = DN(0.55f, 0.6f); s.grain = true; s.grainStrength = 0.4f;
                s.bloomIntensity = DN(0.3f, 0.35f); break;
        case 6: s.vhs = true; s.vhsStrength = 0.7f; s.chromatic = true; s.grain = true; s.saturation = DN(0.9f, 0.85f); s.gradePreset = 5;
                s.gradeAmount = 0.8f; s.vignetteStrength = DN(0.45f, 0.5f); break;
        // 1.6.1 "GTA VI style": Rockstar's GTA VI shaders are not public, so this is a look built from what the trailers show - a filmic
        // ACES curve with soft highlight roll-off, warm sun / teal shade, wide soft bloom, wet glossy streets, hazy sun shafts, crisp detail,
        // gentle real-depth DoF and micro-detail on the world textures
        case 7: s.tonemap = TM_ACES; s.hdrAmount = DN(0.8f, 0.7f); s.exposure = DN(0.1f, 0.2f);
                s.gradePreset = 1; s.gradeAmount = 0.45f; s.contrast = DN(1.08f, 1.12f); s.saturation = DN(1.12f, 1.05f); s.vibrance = 0.35f;
                s.bloomIntensity = DN(0.5f, 0.7f); s.bloomThreshold = 0.6f; s.bloomRadius = 1.5f; s.lensFlare = true; s.sunRays = true;
                s.vignetteStrength = DN(0.25f, 0.35f); s.fogDensity = DN(1.15f, 1.1f); s.fogSoftness = 0.6f; s.wetStrength = 1.35f;
                s.cas = true; s.casStrength = 0.45f; s.detailOn = true; s.detailStrength = 0.6f; s.detailRelief = 0.5f; s.enhance = true; s.enhanceClarity = 0.5f; s.enhanceDenoise = 0.2f;
                s.tiltShift = true; s.dofMode = 2; s.tiltStrength = 0.45f; s.tiltWidth = 0.35f; s.dofAperture = 0.8f; s.dofFocusDist = 0.f; break;
        // 1.6.13 "GTA V style": Rockstar's GTA V shaders are compiled DX11 bytecode from the game files (not public source), so this is our own
        //   GLSL look modelled on how GTA V renders Los Santos - neutral filmic curve, warm sun with a slight Los Santos smog haze,
        //   moderate wide bloom, glossy wet roads, sun shafts + flare, light sharpening, no gameplay depth of field
        case 8: s.tonemap = TM_NEUTRAL; s.hdrAmount = DN(0.75f, 0.65f); s.exposure = DN(0.05f, 0.15f);
                s.gradePreset = 2; s.gradeAmount = 0.30f; s.contrast = DN(1.06f, 1.10f); s.saturation = DN(1.08f, 1.0f); s.vibrance = 0.25f;
                s.bloomIntensity = DN(0.45f, 0.65f); s.bloomThreshold = 0.7f; s.bloomRadius = 1.3f; s.lensFlare = true; s.sunRays = true;
                s.vignetteStrength = DN(0.20f, 0.30f); s.fogDensity = DN(1.2f, 1.1f); s.fogSoftness = 0.65f; s.wetStrength = 1.25f;
                s.cas = true; s.casStrength = 0.35f; s.tiltShift = false; break;
    }
    ++g_worldGen;
}

float PS_NightFactor(int h, int m)
{
    float t = (float)h + (float)m / 60.f;
    auto sm = [](float a, float b, float x) { float k = x < a ? 0.f : (x > b ? 1.f : (x - a) / (b - a)); return k * k * (3.f - 2.f * k); };
    if (t >= 12.f) return sm(18.f, 21.f, t);          // dusk 18:00 -> 21:00
    return 1.f - sm(4.f, 7.f, t);                     // dawn 04:00 -> 07:00
}

void PS_UpdateLive(PSSettings& s, float nf)
{
    if (s.timeOfDay == 1) nf = 0.f; else if (s.timeOfDay == 2) nf = 1.f;
    DN* all[] = { &s.hdrAmount, &s.exposure, &s.bloomIntensity, &s.contrast, &s.saturation, &s.vignetteStrength, &s.fogDensity };
    for (DN* d : all) d->v = d->day + (d->night - d->day) * nf;
}
