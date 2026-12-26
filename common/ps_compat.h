// TyFMCGFX 1.6.30 - running together with JPatch (1.11.1, 32 + 64 bit) and on every GPU class (both builds).
//
// JPatch (net.rusjj.jpatch) was studied as a shipped binary (libJPatch.so / libJPatch64.so 1.11.1, static strings + the
// AArch64 code that builds its option names character by character). Options that touch the same things as TyFMCGFX:
//   Re3_WetRoadsReflections      its own wet-road reflection   -> a second mirror on top of RainReflection
//   OptimizeRenderTargetMemory / FixRenderTargetDeleteCulling / CompletelyClearCameraBuffer / IncreasedRenderBuffer
//                                render targets deleted / re-created / cleared -> our depth-texture swap must follow them
//   FixVehicleShadows / FixClassicCJShadow / FixRealTimeShadows / RealTimeShadowsOnObjects / MoveShadowsToTheGround /
//   DrawShadowsOnAllSurfaces / BuffStaticShadowsCount   shadows (TyFMCGFX keeps one shadow per ped / car, see ps_rsshadow.h)
//   OptimizeShaderLookup / FixPedSpecInShaders / NoShaderTextureBias / DirectionalSunLight / FixBuildingLighting
//                                game shader changes (TyFMCGFX patches the game shaders at build time)
//   ForceLoadDXT / ForceLoadETC / ForceLoadPVR, GPU paths for Mali, PowerVR, MediaTek (libGLESv2_mtk.so), Huawei, Xclipse
// We only READ JPatch's ini (never write it) and log what is on, so a problem log shows both mods' settings.
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

namespace pscompat {

struct JPatchInfo
{
    bool present = false, iniFound = false;
    char iniPath[600] = "";
    int wetRoads = -1, rtMemory = -1, rtDeleteCulling = -1, clearCamBuffer = -1, renderBuffer = -1, shaderLookup = -1,
        vehShadows = -1, classicCJ = -1, rtShadows = -1, rtShadowsObjects = -1, shadowsGround = -1, shadowsAllSurf = -1,
        staticShadows = -1, dirSun = -1, buildingLighting = -1, pedSpec = -1, texBias = -1;
};
static JPatchInfo& JP() { static JPatchInfo j; return j; }

static void ReadJPatchIni(const char* cfgDir)
{
    JPatchInfo& j = JP();
    if (!cfgDir || !cfgDir[0]) return;
    const char* names[] = { "net.rusjj.jpatch.ini", "JPatch.ini" };
    FILE* f = nullptr;
    for (const char* n : names)
    {
        size_t l = strlen(cfgDir);
        snprintf(j.iniPath, sizeof(j.iniPath), "%s%s%s", cfgDir, (l && cfgDir[l - 1] == '/') ? "" : "/", n);
        if ((f = fopen(j.iniPath, "r"))) break;
    }
    if (!f) { j.iniPath[0] = 0; return; }
    j.iniFound = true;
    struct K { const char* key; int* dst; } keys[] = {
        { "Re3_WetRoadsReflections", &j.wetRoads }, { "OptimizeRenderTargetMemory", &j.rtMemory }, { "FixRenderTargetDeleteCulling", &j.rtDeleteCulling },
        { "CompletelyClearCameraBuffer", &j.clearCamBuffer }, { "IncreasedRenderBuffer", &j.renderBuffer }, { "OptimizeShaderLookup", &j.shaderLookup },
        { "FixVehicleShadows", &j.vehShadows }, { "FixClassicCJShadow", &j.classicCJ }, { "FixRealTimeShadows", &j.rtShadows },
        { "RealTimeShadowsOnObjects", &j.rtShadowsObjects }, { "MoveShadowsToTheGround", &j.shadowsGround }, { "DrawShadowsOnAllSurfaces", &j.shadowsAllSurf },
        { "BuffStaticShadowsCount", &j.staticShadows }, { "DirectionalSunLight", &j.dirSun }, { "FixBuildingLighting", &j.buildingLighting },
        { "FixPedSpecInShaders", &j.pedSpec }, { "NoShaderTextureBias", &j.texBias } };
    char line[256];
    while (fgets(line, sizeof(line), f))
    {
        char* p = line; while (*p == ' ' || *p == '\t') ++p;
        char* eq = strchr(p, '='); if (!eq || *p == ';' || *p == '#' || *p == '[') continue;
        char* e = eq; while (e > p && (e[-1] == ' ' || e[-1] == '\t')) --e; const size_t kl = (size_t)(e - p);
        char* v = eq + 1; while (*v == ' ' || *v == '\t') ++v;
        for (K& k : keys) if (strlen(k.key) == kl && !strncmp(p, k.key, kl)) { *k.dst = atoi(v); break; }
    }
    fclose(f);
}

template <class LogFn>
static void LogJPatch(LogFn log)
{
    const JPatchInfo& j = JP();
    if (!j.present) { log("compat: JPatch not loaded"); return; }
    if (!j.iniFound) { log("compat: JPatch loaded, its ini was not found (defaults)"); return; }
    log("compat: JPatch ini %s", j.iniPath);
    char b[512];
    snprintf(b, sizeof(b), "compat: JPatch WetRoadsRefl=%d RTMemory=%d RTDeleteCulling=%d ClearCamBuf=%d RenderBuffer=%d ShaderLookup=%d",
             j.wetRoads, j.rtMemory, j.rtDeleteCulling, j.clearCamBuffer, j.renderBuffer, j.shaderLookup);
    log("%s", b);
    snprintf(b, sizeof(b), "compat: JPatch VehShadows=%d ClassicCJ=%d RTShadows=%d RTOnObjects=%d ShadowsToGround=%d AllSurfaces=%d StaticCount=%d DirSun=%d BuildingLight=%d PedSpec=%d TexBias=%d",
             j.vehShadows, j.classicCJ, j.rtShadows, j.rtShadowsObjects, j.shadowsGround, j.shadowsAllSurf, j.staticShadows, j.dirSun, j.buildingLighting, j.pedSpec, j.texBias);
    log("%s", b);
    if (j.wetRoads > 0) log("compat: JPatch Re3_WetRoadsReflections=1 and TyFMCGFX RainReflection both mirror wet roads - set one of them off (JPatch.ini or Water & Rain)");
}

static inline bool JPatchWetRoads() { return JP().present && JP().wetRoads > 0; }

// ---------------------------------------------------------------- GPU class from GL_RENDERER
// 0 low (Mali-G57 / G52 / G51 / T-series / 400, Adreno <= 612, PowerVR GE / Rogue), 1 mid, 2 high
static int GpuTier(const char* r)
{
    if (!r || !r[0]) return 1;
    char s[128]; size_t n = 0; for (; r[n] && n < sizeof(s) - 1; ++n) s[n] = (char)tolower((unsigned char)r[n]); s[n] = 0;
    if (strstr(s, "immortalis") || strstr(s, "xclipse")) return 2;
    if (const char* m = strstr(s, "mali-g"))
    {
        const int v = atoi(m + 6);
        if (v >= 610 || v == 78) return 2;               // G610 / G615 / G710 / G715 / G720 / G925, G78
        if (v == 68 || v == 76 || v == 77 || v == 72) return 1;
        return 0;                                         // G31 / G51 / G52 / G57 / G71
    }
    if (strstr(s, "mali")) return 0;                      // T7xx / T8xx / 4xx
    if (const char* a = strstr(s, "adreno"))
    {
        const char* d = a; while (*d && !isdigit((unsigned char)*d)) ++d;
        const int v = atoi(d);
        if (v >= 700) return v >= 720 ? 2 : 1;            // 7xx: 710 mid, 720+ high
        if (v >= 640) return 2;
        if (v >= 615) return 1;
        return 0;
    }
    if (strstr(s, "powervr")) return strstr(s, "bxm") || strstr(s, "dxt") ? 1 : 0;
    return 1;
}
static inline const char* TierName(int t) { return t == 0 ? "low" : (t == 2 ? "high" : "mid"); }

} // namespace pscompat
