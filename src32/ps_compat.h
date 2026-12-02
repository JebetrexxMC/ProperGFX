// TyFMCGFX 1.6.13 - modular / compatibility check (32-bit).
// TyFMCGFX is modular: texture, UI and vehicle mods work next to it. A SECOND main graphics mod (another shadow / post-processing
// renderer) hooks the same GL calls and shaders, so only one is recommended. This scans the libraries loaded into the game once
// (/proc/self/maps, ~15 s after start so every AML mod is loaded), logs what it found and lets the menu show a warning.
#pragma once
#include "ps_log.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

struct PSCompat { bool scanned = false; int count = 0; bool realShadowSun = false; char names[160] = ""; };

inline const PSCompat& Compat_Get()
{
    static PSCompat c; static double t0 = -1.0;
    if (c.scanned) return c;
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); const double now = ts.tv_sec + ts.tv_nsec * 1e-9;
    if (t0 < 0.0) t0 = now;
    if (now - t0 < 15.0) return c;
    c.scanned = true;
    // other graphics mods known on GTA SA Android (shadow renderers, ENB-style post processing, SkyGFX ports)
    static const char* const kKnown[] = { "RealShadowSun", "SkyGFX", "skygfx", "ZyZGfx", "ProperGraphics", "ProperGFX", "ENB", "Reshade", "ReShade",
                                          "GTASAEnhanced", "RealSkybox", "MobileGFX", "PostFX", "shadowsun", "RealShadow", "TrueShadow" };
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return c;
    char line[512]; char seen[16][48]; int nSeen = 0;
    while (fgets(line, sizeof(line), fp))
    {
        const char* slash = strrchr(line, '/'); if (!slash) continue;
        const char* lib = slash + 1;
        if (strncmp(lib, "lib", 3) != 0 || !strstr(lib, ".so")) continue;
        if (strcasestr(lib, "TyFMCGFX")) continue;
        for (const char* k : kKnown)
        {
            if (!strcasestr(lib, k)) continue;
            char nm[48]; snprintf(nm, sizeof(nm), "%.*s", (int)strcspn(lib, "\n "), lib);
            bool dup = false; for (int i = 0; i < nSeen; ++i) if (!strcmp(seen[i], nm)) dup = true;
            if (dup || nSeen >= 16) break;
            snprintf(seen[nSeen++], sizeof(seen[0]), "%s", nm);
            if (strcasestr(nm, "RealShadowSun") || strcasestr(nm, "shadowsun")) c.realShadowSun = true;
            const size_t L = strlen(c.names);
            snprintf(c.names + L, sizeof(c.names) - L, "%s%s", L ? ", " : "", nm);
            ++c.count; break;
        }
    }
    fclose(fp);
    if (c.count) PS_FileLog("compat: other graphics mod(s) loaded: %s - use only one main graphics mod at a time%s", c.names,
                            c.realShadowSun ? " (Real Shadow Sun also draws shadows: double shadows / lower FPS)" : "");
    else PS_FileLog("compat: no other main graphics mod found - texture / UI / vehicle mods are fine next to TyFMCGFX");
    return c;
}
