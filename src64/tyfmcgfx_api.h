// TyFMCGFX 1.6.5 - public API for other AML mods (1.6.5: renamed from propergfx_api.h; the old ProperGFX_* names still work)
//
// Two ways to use it (both are the same functions):
//   1) AML interface:   ITyFMCGFX* gfx = (ITyFMCGFX*)GetInterface("TyFMCGFX");    (#include <mod/interface.h>)
//   2) dlsym:           dlsym(dlopen("libTyFMCGFX64.so", RTLD_NOLOAD), "TyFMCGFX_SetValue") ...
//
// All setters are thread safe: changes are queued and applied on the render thread at the start of the next frame.
// Section / key names are exactly the ones in TyFMCGFX.ini (case-insensitive), e.g. ("Bloom", "Intensity", "0.6"),
// ("VolumetricFog", "Density.Night", "0.02"), ("General", "Quality", "Ultra"). Changes made through the API are NOT
// written to the ini unless you call Save().
#pragma once

#define TYFMCGFX_API_VERSION 1
#define PROPERGFX_API_VERSION TYFMCGFX_API_VERSION   // old name

struct ITyFMCGFX
{
    int         apiVersion;                                                         // TYFMCGFX_API_VERSION
    const char* (*GetVersion)();                                                    // "1.6.5"
    bool        (*SetValue)(const char* section, const char* key, const char* value);   // false = unknown section/key
    bool        (*GetValue)(const char* section, const char* key, char* out, int outLen);
    bool        (*SetFloat)(const char* section, const char* key, float value);
    bool        (*SetBool)(const char* section, const char* key, bool value);
    void        (*SetEnabled)(bool enabled);                                        // master switch ([General] Enabled)
    bool        (*IsEnabled)();
    void        (*Reload)();                                                        // re-read the ini
    void        (*Save)();                                                          // write the current settings to the ini
    void        (*OpenMenu)();                                                      // open the in-game GUI editor
    void        (*SetLutFile)(const char* folder, const char* file);                // [LUT] Folder / File (file with .png)
};

#ifdef __cplusplus
extern "C" {
#endif
const char* TyFMCGFX_GetVersion();
bool TyFMCGFX_SetValue(const char* section, const char* key, const char* value);
bool TyFMCGFX_GetValue(const char* section, const char* key, char* out, int outLen);
bool TyFMCGFX_SetFloat(const char* section, const char* key, float value);
bool TyFMCGFX_SetBool(const char* section, const char* key, bool value);
void TyFMCGFX_SetEnabled(bool enabled);
bool TyFMCGFX_IsEnabled();
void TyFMCGFX_Reload();
void TyFMCGFX_Save();
void TyFMCGFX_OpenMenu();
void TyFMCGFX_SetLutFile(const char* folder, const char* file);
#ifdef __cplusplus
}
#endif

// ---- 1.5 / 1.6.0-1.6.4 names (same functions, kept so existing mods keep working) ----
typedef ITyFMCGFX IProperGFX;
#ifdef __cplusplus
extern "C" {
#endif
const char* ProperGFX_GetVersion();
bool ProperGFX_SetValue(const char* section, const char* key, const char* value);
bool ProperGFX_GetValue(const char* section, const char* key, char* out, int outLen);
bool ProperGFX_SetFloat(const char* section, const char* key, float value);
bool ProperGFX_SetBool(const char* section, const char* key, bool value);
void ProperGFX_SetEnabled(bool enabled);
bool ProperGFX_IsEnabled();
void ProperGFX_Reload();
void ProperGFX_Save();
void ProperGFX_OpenMenu();
void ProperGFX_SetLutFile(const char* folder, const char* file);
#ifdef __cplusplus
}
#endif
