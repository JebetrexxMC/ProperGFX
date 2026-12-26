// TyFMCGFX (v1.6.32, 64-bit source tree: C++/H + GLSL) - AML mod for GTA San Andreas Android 2.10 (arm64-v8a)
// Every shader is a .glsl file of the source tree (shaders/{vertex,fragment}, SAShaderL-style layout and uniforms) compiled INTO the .so, see ps_glsl.h.
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <dlfcn.h>
#include <stdarg.h>
#include "ps_timecyc_live.h"
#include "ps_timecyc.h"
#include "ps_touchhook.h"
#include "ps_clothesguard.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <math.h>
#include <string.h>
#include <chrono>
#include <time.h>
#include <stdio.h>
#include "ps_settings.h"
#include "ps_glstate.h"
#include "ps_fx.h"
#include "ps_ui.h"
#include "ps_world.h"
#include "ps_replay_guard.h"
#include "ps_otherfx.h"
#include "ps_otherfx_impl.h"   // 1.6.20 Other Render (one translation unit)
#include "ps_shadow.h"
#include "ps_scene.h"
#include "ps_log.h"
#include "ps_lut.h"
#include "ps_wind.h"
#include "ps_pedcast.h"
#include "ps_sound.h"
#include "ps_lightdir.h"
#include "ps_runlog.h"
#include "ps_glsl.h"
#include "ps_deferred.h"
#include "ps_lights.h"
#include "ps_api.h"
#include "sautils/isautils.h"
#include <dirent.h>
#include <strings.h>
#include <link.h>
#include <pthread.h>
#include <atomic>
#include <mutex>
#include <vector>
#include <GLES3/gl3.h>

#if defined(__LP64__)
  #define PS_BITS 64
  #define PS_GAME_INFO "GTA SA 2.10 (arm64-v8a)"
#else
  #define PS_BITS 32
  #define PS_GAME_INFO "GTA SA 2.00 (armeabi-v7a)"
#endif

MYMOD(net.tyfmcgfx.mobile, TyFMCGFX, 1.6.32, TyFMC)
NEEDGAME(com.rockstargames.gtasa)

// ---------------------------------------------------------------- game data (all optional, null-checked)
static float* g_pWetRoads = nullptr;
static float* g_pUnderWater = nullptr;
static float* g_pVectorToSun = nullptr;    // CVector[16]
static int*   g_pSunIndex = nullptr;       // CTimeCycle::m_CurrentStoredValue
static void*  g_pCamera = nullptr;         // &TheCamera
static float* g_pFov = nullptr;            // CDraw::ms_fFOV
static float* g_pAspect = nullptr;         // CDraw::ms_fAspectRatio
static unsigned char* g_pClockH = nullptr; // CClock::ms_nGameClockHours
static unsigned char* g_pClockM = nullptr; // CClock::ms_nGameClockMinutes
static unsigned char* g_pAmbR = nullptr; static unsigned char* g_pAmbG = nullptr; static unsigned char* g_pAmbB = nullptr;   // 1.6.25 CTimeCycle::m_nAmbientRed/Green/Blue
static char g_filesDir[512] = "";   // 1.6.25 Android/data/<pkg>/files (timecyc.dat)
static unsigned char* g_pShdwTable = nullptr;  // CTimeCycle::m_nShadowStrength[8 hours][23 weathers] = the 'Shdw' column of timecyc.dat
static void UpdateTimecycStrength();
static void TimecycLiveTick();   // 1.6.26
static void FlushPendingBufferWrites();
static unsigned* g_pTimeMs = nullptr;        // CTimer::m_snTimeInMilliseconds  -> Time
static float g_farClip = 800.f;              // last RwCameraSetFarClipPlane    -> FarClipDist
static volatile int g_entityModel = -1;      // CEntity::m_nModelIndex of the last CEntity::Render -> EntityModel
static void** g_pModelInfo = nullptr;        // CModelInfo::ms_modelInfoPtrs[20000]
static bool*  g_pUserPause = nullptr;        // CTimer::m_UserPause (the pause menu is open)
static bool*  g_pCodePause = nullptr;        // 1.5.0: CTimer::m_CodePause (menus / the game paused by code - libZyZGFX64 checks both)
static float* g_pRain = nullptr;             // 1.5.0: CWeather::Rain (falling rain amount)
static void* (*g_findPlayerVehicle)(int, bool) = nullptr;   // 1.5.0: FindPlayerVehicle - volumetric headlights
// 1.5.0 menu fix: the post effects run INSIDE the frame (render-queue event before CPostEffects::MobileRender / after RenderScene) on the
// game's scene target - the HUD, radar, main menu, pause menu and our floating button are drawn after that and never get tonemap / contrast.
static bool g_postHooked = false;            // CPostEffects::MobileRender found
static bool g_sceneThisFrame = false;        // the after-scene event ran since the last swap (render thread)
static bool g_fxThisFrame = false;           // FX ran inside the frame since the last swap
static int  g_eventFxMiss = 0;               // gameplay frames in a row without in-frame FX (-> swap-time fallback)
static int  g_sw = 0, g_sh = 0;              // EGL surface size
// 1.4.6 gameplay detection: the 3D world is rendered (RenderScene) only in gameplay - never in the main menu, the pause menu or a loading screen
static std::atomic<unsigned> g_sceneCalls{0};
static unsigned g_sceneSeen = 0; static int g_noSceneFrames = 1000;
static bool g_inGame = false, g_sceneHooked = false;
static pthread_t g_renderThread; static bool g_haveRenderThread = false;
// 1.6.0 (ZyZGfx 2.0 port): dynamic lights, beams, lightning, streaming memory, menu pause, frame capture
static unsigned char* g_pLightning = nullptr;   // CWeather::LightningFlash
static unsigned* g_pStreamMem = nullptr;         // CStreaming::ms_memoryAvailable (bytes)
static bool g_menuPaused = false;                // we set CTimer::m_CodePause while the menu is open
static float g_wetEff = 0.f, g_flash = 0.f;
static short* g_pWeatherOld = nullptr; static short* g_pWeatherNew = nullptr; static float* g_pWeatherInterp = nullptr;

static PSSettings g_cfg;
static char g_dir[512] = "";
static char g_orIniPath[640] = "";   // 1.6.20 files/TyFMCGFX/otherrender.ini
static char g_iniPath[600] = "";
static bool g_initDone = false;
static EGLContext g_ctx = EGL_NO_CONTEXT;
static int  g_sunBad = 0;
static bool g_sunTracked = false;
static char g_guardPath[640] = "";
static bool g_guardActive = false, g_guardTripped = false;
static int  g_guardFrames = 0, g_guardTotal = 0;
static void LogGpuCaps(); static void PeriodicLog();

static bool Readable(const void* p, size_t n)
{
    if (!p) return false;
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)4095, e = ((uintptr_t)p + n + 4095) & ~(uintptr_t)4095;
    unsigned char vec[8];
    for (uintptr_t pg = a; pg < e; pg += 4096) if (mincore((void*)pg, 4096, vec) != 0) return false;
    return true;
}

// 1.6.0 Capture Frame: the default framebuffer (3D world + HUD, without our menu) -> files/TyFMCGFX/captures/capture_<time>.bmp
static void CaptureFrame(int w, int h)
{
    char dir[700]; snprintf(dir, sizeof(dir), "%s/captures", g_dir); mkdir(dir, 0777);
    std::vector<unsigned char> px((size_t)w * h * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt);
    char path[800]; snprintf(path, sizeof(path), "%s/capture_%04d%02d%02d_%02d%02d%02d.bmp", dir, lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
    FILE* f = fopen(path, "wb");
    if (!f) { PS_FileLog("capture: can not write %s", path); return; }
    const int row = w * 3, pad = (4 - row % 4) % 4; const unsigned size = 54 + (unsigned)(row + pad) * h;
    unsigned char hd[54] = { 'B', 'M' };
    auto P32 = [&](int o, unsigned v) { hd[o] = v & 255; hd[o + 1] = (v >> 8) & 255; hd[o + 2] = (v >> 16) & 255; hd[o + 3] = v >> 24; };
    P32(2, size); P32(10, 54); P32(14, 40); P32(18, (unsigned)w); P32(22, (unsigned)h); hd[26] = 1; hd[28] = 24; P32(34, size - 54);
    fwrite(hd, 1, 54, f);
    std::vector<unsigned char> line(row + pad, 0);
    for (int y = 0; y < h; ++y)                 // GL rows are bottom-up, like BMP
    {
        const unsigned char* s = &px[(size_t)y * w * 4];
        for (int x = 0; x < w; ++x) { line[x * 3] = s[x * 4 + 2]; line[x * 3 + 1] = s[x * 4 + 1]; line[x * 3 + 2] = s[x * 4]; }
        fwrite(line.data(), 1, line.size(), f);
    }
    fclose(f);
    PS_FileLog("capture: %s (%dx%d)", path, w, h);
}

// Sun direction -> screen UV, using the camera matrix. Returns visibility 0..1.
static float ComputeSun(float& su, float& sv)
{
    g_sunTracked = false;
    if (g_sunBad > 30 || !g_pVectorToSun || !g_pSunIndex || !g_pCamera) return 0.f;
    int idx = *g_pSunIndex; if (idx < 0 || idx > 15) return 0.f;
    const float* sun = g_pVectorToSun + idx * 3;
    // CPlaceable: vtable, CSimpleTransform(pos[3], heading), CMatrix* m_matrix
    const size_t off = sizeof(void*) + 16;
    void* mp = *(void**)((char*)g_pCamera + off);
    if (!Readable(mp, 0x40)) { ++g_sunBad; return 0.f; }
    const float* m = (const float*)mp;       // 1.6.8 fix: CMatrix rows are right@0, forward@4, up@8 (16-byte rows) - forward / up were swapped
    const float* F = m + 4; const float* U = m + 8;
    const float R[3] = { F[1] * U[2] - F[2] * U[1], F[2] * U[0] - F[0] * U[2], F[0] * U[1] - F[1] * U[0] };   // screen right = forward x up
    auto dot = [](const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
    auto len = [&](const float* a) { return sqrtf(dot(a, a)); };
    float lr = len(R), lu = len(U), lf = len(F);
    if (!(lr > 0.9f && lr < 1.1f && lu > 0.9f && lu < 1.1f && lf > 0.9f && lf < 1.1f) || fabsf(dot(R, F)) > 0.2f)
    { ++g_sunBad; return 0.f; }
    g_sunBad = 0;
    float x = dot(sun, R), y = dot(sun, U), z = dot(sun, F);
    float fov = (g_pFov && *g_pFov > 10.f && *g_pFov < 170.f) ? *g_pFov : 70.f;
    float asp = (g_pAspect && *g_pAspect > 0.5f && *g_pAspect < 4.f) ? *g_pAspect : 16.f / 9.f;
    g_sunTracked = true;
    if (z < 0.05f) return 0.f;
    float halfX = tanf(fov * 0.5f * 3.14159265f / 180.f), halfY = halfX / asp;
    su = (x / z) / halfX * 0.5f + 0.5f; sv = (y / z) / halfY * 0.5f + 0.5f;
    float horizon = sun[2] < -0.05f ? 0.f : (sun[2] > 0.15f ? 1.f : (sun[2] + 0.05f) / 0.2f);
    float edge = fmaxf(fabsf(su - 0.5f), fabsf(sv - 0.5f));
    float onscreen = edge < 0.7f ? 1.f : fmaxf(0.f, 1.f - (edge - 0.7f) / 0.8f);
    return horizon * onscreen;
}


// ---------------------------------------------------------------- 1.6.5 run log (tyfmcgfx_log.txt)
static void LogGpuCaps() { PS_LogGpuCaps(); }
static void LogConfig()
{
    const PSSettings& c = g_cfg;
    PS_FileLog("config: Enabled=%d PostProcessing=%d WorldShaderPatches=%d Quality=%d Look=%d Deferred=%d", (int)c.enabled, (int)c.postFx, (int)c.worldPatch, c.quality, c.look, (int)c.deferredOn);
    PS_FileLog("config: Shadow Enabled=%d Strength=%.2f Resolution=%d Distance=%.0f Cascades=%d CrashGuard=%d",
               (int)c.shadows, c.shadowStrength, c.shadowRes, c.shadowDist, c.shadowCascades, (int)c.shadowGuard);
    PS_FileLog("config: DepthOfField Enabled=%d Mode=%d Strength=%.2f Aperture=%.2f Radius=%.2f FocusDistance=%.1f", (int)c.tiltShift, c.dofMode, c.tiltStrength, c.dofAperture, c.dofRadius, c.dofFocusDist);
    PS_FileLog("config: Wind Enabled=%d Intensity=%.2f Speed=%.2f RainBoost=%.2f Trees=%d Plants=%d Flags=%d",
               (int)c.windOn, c.windIntensity, c.windSpeed, c.windRainBoost, (int)c.windTrees, (int)c.windPlants, (int)c.windFlex);
}
static void LogHooks(void* hGame)
{
    static const char* kSyms[] = { "_Z20OS_ScreenSwapBuffersv", "_ZN9ES2Shader5BuildEPKcS1_", "_ZN8RQShader11BuildSourceEjPPKcS2_", "_Z25RQ_Command_rqSelectShaderRPc",
                                   "_Z24RQ_Command_rqDrawIndexedRPc", "_Z11RenderSceneb", "_ZN12CPostEffects12MobileRenderEv", "_ZN7CEntity6RenderEv", "_ZN10CTimeCycle6UpdateEv", "TheCamera", "_ZN10CTimeCycle13m_VectorToSunE", nullptr };
    for (int i = 0; kSyms[i]; ++i) PS_FileLog("hook/symbol: %-48s %p", kSyms[i], (void*)aml->GetSym(hGame, kSyms[i]));
}
static void PeriodicLog()
{
    static int frames = 0, n = 0;
    if (!g_inGame) return;
    if (++frames < (n == 0 ? 600 : 300)) return;
    frames = 0; if (++n > 400 && !g_cfg.logVerbose) return;
    const PSShadowStats& sh = Shadow_Stats();
    PS_FileLog("shadows: on=%d guard=%s ready=%d deferred=%d captured=%d replayed=%d rejected=%d (blend %d, no depth write %d, untagged %d, lod %d, distance %d) res=%d fade=%.2f cpu=%.2fms note='%s'",
               (int)g_cfg.shadows, g_guardTripped ? "SAFE MODE" : (g_guardActive ? "armed" : "ok"), (int)sh.ready, (int)sh.deferred, sh.captured, sh.replayed, sh.rejected,
               sh.rejBlend, sh.rejNoDepthWrite, sh.rejUntagged, sh.rejLod, sh.rejDistance, sh.resolution, sh.fade, sh.cpuMs, sh.note);
    const float el = sh.sunElevation, az = atan2f(sh.sunDir[1], sh.sunDir[0]) * 57.29578f;
    PS_FileLog("sun: %02d:%02d dir=(%.3f %.3f %.3f) elevation=%.1f deg azimuth=%.1f deg source=%s timecyc Shdw=%d/%d x%.2f | game shadows: Rockstar original (untouched)",
               g_pClockH ? *g_pClockH : 0, g_pClockM ? *g_pClockM : 0, sh.sunDir[0], sh.sunDir[1], sh.sunDir[2], asinf(fminf(fmaxf(el, -1.f), 1.f)) * 57.29578f, az,
               sh.sunSource == 1 ? "timecycle" : (sh.sunSource == 2 ? "light uniform" : "none"), sh.timecycRaw, sh.timecycMax, sh.timecycMul);
    const PSDeferredStats& ds = Deferred_Stats();
    PS_FileLog("deferred: ready=%d passes=%d ao=%d vol=%d composite=%d dof-coc=%d taa=%d note='%s' | dof enabled=%d mode=%d", (int)ds.ready, ds.passes, (int)ds.ao, (int)ds.vol, (int)ds.composite, (int)ds.coc, (int)ds.taa, ds.note, (int)g_cfg.tiltShift, g_cfg.dofMode);
    pswind::Stats& w = pswind::S();
    PS_FileLog("wind: hooked=%d wind=%.2f rain=%.2f amplitude=%.3f m dir=(%.2f %.2f) models tree=%d plant=%d flex=%d none=%d | draws/5s tree=%d plant=%d flex=%d | shaders patched=%d (rigid trunk %d) programs=%d failed=%d | names: IDE %d, by name %d, by key %d",
               (int)w.hooked, w.wind, w.rain, w.amp, w.dirX, w.dirY, w.models[1], w.models[2], w.models[3], w.models[0], w.draws[1], w.draws[2], w.draws[3], w.patched, w.trunkVariants, w.programs, w.failed, w.idsNamed, w.byName, w.byKey);
    w.draws[0] = w.draws[1] = w.draws[2] = w.draws[3] = 0;
}

// ---------------------------------------------------------------- per-frame work (render thread, before the buffer swap)
// 1.6.20 Other Render: the 13-effect chain (RainSplash .. Vignette, fixed order) on the scene target, before the Post Process chain
// 1.6.32: P * V * translate(eye) and its inverse, in double (world coordinates reach 3000 m): (world - eye) <-> clip
static bool EyeMatrices(const PSFrameCam& c, float ivp[16], float vp[16])
{
    double P[16], V[16], A[16], M[16];
    for (int i = 0; i < 16; ++i) { P[i] = c.proj[i]; V[i] = c.view[i]; }
    for (int col = 0; col < 4; ++col) for (int r = 0; r < 4; ++r) { double s = 0; for (int k = 0; k < 4; ++k) s += P[k * 4 + r] * V[col * 4 + k]; A[col * 4 + r] = s; }
    for (int i = 0; i < 12; ++i) M[i] = A[i];
    for (int r = 0; r < 4; ++r) M[12 + r] = A[r] * c.cam[0] + A[4 + r] * c.cam[1] + A[8 + r] * c.cam[2] + A[12 + r];
    double inv[16];
    inv[0] = M[5]*M[10]*M[15]-M[5]*M[11]*M[14]-M[9]*M[6]*M[15]+M[9]*M[7]*M[14]+M[13]*M[6]*M[11]-M[13]*M[7]*M[10];
    inv[4] = -M[4]*M[10]*M[15]+M[4]*M[11]*M[14]+M[8]*M[6]*M[15]-M[8]*M[7]*M[14]-M[12]*M[6]*M[11]+M[12]*M[7]*M[10];
    inv[8] = M[4]*M[9]*M[15]-M[4]*M[11]*M[13]-M[8]*M[5]*M[15]+M[8]*M[7]*M[13]+M[12]*M[5]*M[11]-M[12]*M[7]*M[9];
    inv[12] = -M[4]*M[9]*M[14]+M[4]*M[10]*M[13]+M[8]*M[5]*M[14]-M[8]*M[6]*M[13]-M[12]*M[5]*M[10]+M[12]*M[6]*M[9];
    inv[1] = -M[1]*M[10]*M[15]+M[1]*M[11]*M[14]+M[9]*M[2]*M[15]-M[9]*M[3]*M[14]-M[13]*M[2]*M[11]+M[13]*M[3]*M[10];
    inv[5] = M[0]*M[10]*M[15]-M[0]*M[11]*M[14]-M[8]*M[2]*M[15]+M[8]*M[3]*M[14]+M[12]*M[2]*M[11]-M[12]*M[3]*M[10];
    inv[9] = -M[0]*M[9]*M[15]+M[0]*M[11]*M[13]+M[8]*M[1]*M[15]-M[8]*M[3]*M[13]-M[12]*M[1]*M[11]+M[12]*M[3]*M[9];
    inv[13] = M[0]*M[9]*M[14]-M[0]*M[10]*M[13]-M[8]*M[1]*M[14]+M[8]*M[2]*M[13]+M[12]*M[1]*M[10]-M[12]*M[2]*M[9];
    inv[2] = M[1]*M[6]*M[15]-M[1]*M[7]*M[14]-M[5]*M[2]*M[15]+M[5]*M[3]*M[14]+M[13]*M[2]*M[7]-M[13]*M[3]*M[6];
    inv[6] = -M[0]*M[6]*M[15]+M[0]*M[7]*M[14]+M[4]*M[2]*M[15]-M[4]*M[3]*M[14]-M[12]*M[2]*M[7]+M[12]*M[3]*M[6];
    inv[10] = M[0]*M[5]*M[15]-M[0]*M[7]*M[13]-M[4]*M[1]*M[15]+M[4]*M[3]*M[13]+M[12]*M[1]*M[7]-M[12]*M[3]*M[5];
    inv[14] = -M[0]*M[5]*M[14]+M[0]*M[6]*M[13]+M[4]*M[1]*M[14]-M[4]*M[2]*M[13]-M[12]*M[1]*M[6]+M[12]*M[2]*M[5];
    inv[3] = -M[1]*M[6]*M[11]+M[1]*M[7]*M[10]+M[5]*M[2]*M[11]-M[5]*M[3]*M[10]-M[9]*M[2]*M[7]+M[9]*M[3]*M[6];
    inv[7] = M[0]*M[6]*M[11]-M[0]*M[7]*M[10]-M[4]*M[2]*M[11]+M[4]*M[3]*M[10]+M[8]*M[2]*M[7]-M[8]*M[3]*M[6];
    inv[11] = -M[0]*M[5]*M[11]+M[0]*M[7]*M[9]+M[4]*M[1]*M[11]-M[4]*M[3]*M[9]-M[8]*M[1]*M[7]+M[8]*M[3]*M[5];
    inv[15] = M[0]*M[5]*M[10]-M[0]*M[6]*M[9]-M[4]*M[1]*M[10]+M[4]*M[2]*M[9]+M[8]*M[1]*M[6]-M[8]*M[2]*M[5];
    double det = M[0] * inv[0] + M[1] * inv[4] + M[2] * inv[8] + M[3] * inv[12];
    if (!isfinite(det) || fabs(det) < 1e-18) return false;
    det = 1.0 / det;
    for (int i = 0; i < 16; ++i) { ivp[i] = (float)(inv[i] * det); vp[i] = (float)M[i]; if (!isfinite(ivp[i])) return false; }
    return true;
}
static bool OtherRender(GLint fb, int w, int h, const PSFrameInfo& fi)
{
    if (!g_inGame || !g_cfg.enabled || !psor::Active()) return false;
    psor::Frame f; f.w = w; f.h = h; f.targetFbo = (unsigned)fb;
    GLuint dt = 0; int dw = 0, dh = 0;
    if (Scene_DepthOf(fb, dt, dw, dh) && dt) { f.depthTex = dt; f.depthKind = 1; }
    PSFrameCam fc;
    if (Shadow_GetFrameCamera(fc) && fc.ok)
    {
        // 1.6.32: the screen effects work relative to the EYE of the view matrix (-R^T t), not the CameraPosition uniform. That
        //   uniform can sit metres away from the real eye (3rd person / aim camera); the view vector p/|p| then was not the eye ray,
        //   the mirror ray bent the wrong way and the reflection floated beside the objects and slid with the crosshair.
        PSFrameCam e = fc; for (int i = 0; i < 3; ++i) e.cam[i] = -(fc.view[i * 4 + 0] * fc.view[12] + fc.view[i * 4 + 1] * fc.view[13] + fc.view[i * 4 + 2] * fc.view[14]);
        if (isfinite(e.cam[0]) && isfinite(e.cam[1]) && isfinite(e.cam[2]) && EyeMatrices(e, f.ivp, f.vp))
        {
            f.haveCam = true; memcpy(f.cam, e.cam, sizeof(f.cam));
            if (!psor::FwdFromIVP(f.ivp, f.fwd)) {
                float fx = -fc.view[2], fy = -fc.view[6], fz = -fc.view[10], l = sqrtf(fx * fx + fy * fy + fz * fz);
                if (l > 1e-4f && isfinite(l)) { f.fwd[0] = fx / l; f.fwd[1] = fy / l; f.fwd[2] = fz / l; } }
            static int tick = 0;
            if (++tick >= 1800) { tick = 0; const float dx = e.cam[0] - fc.cam[0], dy = e.cam[1] - fc.cam[1], dz = e.cam[2] - fc.cam[2];
                PS_FileLog("other render camera: eye-uniform gap %.2f m, fwd (%.2f %.2f %.2f)", sqrtf(dx * dx + dy * dy + dz * dz), f.fwd[0], f.fwd[1], f.fwd[2]); }
        }
    }
    if (g_pVectorToSun && g_pSunIndex) { int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) { const float* p = g_pVectorToSun + idx * 3; if (isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) { f.sun[0] = p[0]; f.sun[1] = p[1]; f.sun[2] = p[2]; } } }
    f.sunX = fi.sunX; f.sunY = fi.sunY; f.sunVis = fi.sunVis; f.time = fi.time; f.dt = fi.dt;
    f.hours = (g_pClockH && g_pClockM && *g_pClockH < 24 && *g_pClockM < 60) ? (float)*g_pClockH + (float)*g_pClockM / 60.f : 12.f;
    f.rain = g_pRain ? *g_pRain : 0.f; if (!isfinite(f.rain)) f.rain = 0.f;
    f.wet = g_pWetRoads ? *g_pWetRoads : 0.f; if (!isfinite(f.wet)) f.wet = 0.f;
    f.underwater = fi.underwater;
    bool ok = psor::Render(f);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb); glViewport(0, 0, w, h);
    {   // 1.6.30: about every 30 s
        static int tick = 0;
        if (++tick >= 1800) { tick = 0; PS_FileLog("rain reflection: fade=%.2f rain=%.2f wetRoads=%.2f ground cells=%d queries=%d", psor::RainReflectionFade(), f.rain, f.wet, psground::ValidCells(), psground::TakeQueries()); }
    }
    return ok;
}

// 1.6.31 StormLight: one smoothed "how stormy" value per frame from the game's weather (CWeather Old/NewWeatherType +
// InterpolationValue, CWeather::Rain, LightningFlash). Real seconds (dt), so it works with any clock speed / 24h timecyc.
static void StormUpdate(float dt, bool lightningElsewhere)
{
    psor::Frame sf; sf.dt = dt;
    sf.rain = g_pRain ? *g_pRain : 0.f; if (!isfinite(sf.rain)) sf.rain = 0.f;
    float uw = g_pUnderWater ? *g_pUnderWater : 0.f; sf.underwater = (isfinite(uw) && uw > 0.5f) ? 1.f : 0.f;
    if (g_pWeatherOld && g_pWeatherNew && g_pWeatherInterp)
    {
        const int a = *g_pWeatherOld, b = *g_pWeatherNew; const float t = *g_pWeatherInterp;
        if (a >= 0 && a < 64 && b >= 0 && b < 64 && isfinite(t)) { sf.weatherOld = a; sf.weatherNew = b; sf.weatherInterp = t; }
    }
    sf.lightning = (!lightningElsewhere && g_pLightning && *g_pLightning) ? 1.f : 0.f;
    if (g_pVectorToSun && g_pSunIndex) { int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) { const float* p = g_pVectorToSun + idx * 3; if (isfinite(p[2])) { sf.sun[0] = p[0]; sf.sun[1] = p[1]; sf.sun[2] = p[2]; } } }
    psor::StormTick(sf);
    pswind::SetStorm(psor::StormFactor(), psor::Cfg().v[31 * 4 + 1]);
    static int tick = 0;
    if (++tick >= 1800) { tick = 0; PS_FileLog("storm light: storm=%.2f sunCut=%.2f bloomCut=%.2f weather %d->%d (%.2f) rain=%.2f", psor::StormFactor(), psor::StormSunCut(), psor::StormBloomCut(), sf.weatherOld, sf.weatherNew, sf.weatherInterp, sf.rain); }
}

static void OnFrame()
{
    EGLContext ctx = eglGetCurrentContext();
    if (ctx == EGL_NO_CONTEXT) return;
    if (ctx != g_ctx)
    {
        if (g_ctx != EGL_NO_CONTEXT) { FX_ContextLost(); psor::ContextLost(); UI_ContextLost(); LUT_ContextLost(); World_ClearProgramCache(); Scene_ContextLost(); Shadow_ContextLost(); Deferred_ContextLost(); pswind::ClearPrograms(); }
        g_ctx = ctx;
        PSGLState::InitCaps();
        g_initDone = false;
        LogGpuCaps();
    }
    EGLDisplay dpy = eglGetCurrentDisplay(); EGLSurface surf = eglGetCurrentSurface(EGL_DRAW);
    EGLint w = 0, h = 0;
    if (!eglQuerySurface(dpy, surf, EGL_WIDTH, &w) || !eglQuerySurface(dpy, surf, EGL_HEIGHT, &h) || w < 16 || h < 16) return;

    static auto last = std::chrono::steady_clock::now();
    static double t0 = 0.0, accum = 0.0;
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last).count(); last = now;
    if (dt > 0.25f) dt = 0.25f; if (dt < 0.0005f) dt = 0.0005f;
    accum += dt; (void)t0;
    g_renderThread = pthread_self(); g_haveRenderThread = true;
    FlushPendingBufferWrites();
    {   // gameplay = the game rendered its 3D world in the last few frames and the pause menu is not open.
        // Post effects, the floating button / menu and the shadows only run in gameplay (1.4.6: they were also drawn over the main menu)
        const unsigned sc = g_sceneCalls.load(std::memory_order_relaxed);
        if (sc != g_sceneSeen) { g_sceneSeen = sc; g_noSceneFrames = 0; } else if (g_noSceneFrames < 1000) ++g_noSceneFrames;
        const bool paused = (g_pUserPause && *g_pUserPause) || (g_pCodePause && *g_pCodePause && !g_menuPaused);
        static int s_frames = 0; static bool s_detectOff = false;
        if (s_frames < 100000) ++s_frames;
        if (!s_detectOff && g_sceneHooked && sc == 0 && s_frames > 600)
        {   // 1.6.11: the hooks never fired in 600 frames - gameplay detection does not work on this game build. Before this the
            //   floating button, the menu and every effect stayed hidden forever (64-bit "no menu, nothing rendered").
            s_detectOff = true; PS_FileLog("gameplay detection: RenderScene / MobileRender never called - button, menu and effects always on (pause menu still hides them)");
        }
        g_inGame = (!g_sceneHooked || s_detectOff || g_noSceneFrames < 30) && !paused;   // 1.6.11: 8 -> 30 frames (loading hitches hid the button)
        {   static int s_last = -1, s_n = 0;
            if ((int)g_inGame != s_last && s_n < 40) { s_last = (int)g_inGame; ++s_n;
                PS_FileLog("gameplay: %s (scene calls %u, user pause %d, code pause %d, menu pause %d)", g_inGame ? "yes - button / menu / effects on" : "no - hidden",
                           sc, g_pUserPause ? (int)*g_pUserPause : -1, g_pCodePause ? (int)*g_pCodePause : -1, (int)g_menuPaused); } }
    }

    // time of day -> live Day/Night values
    float nf = (g_pClockH && g_pClockM && *g_pClockH < 24 && *g_pClockM < 60) ? PS_NightFactor(*g_pClockH, *g_pClockM) : 0.f;
    PS_UpdateLive(g_cfg, nf);
    TimecycLiveTick();   // 1.6.26
    float wet = g_pWetRoads ? *g_pWetRoads : 0.f;
    if (!isfinite(wet)) wet = 0.f;
    {   // 1.6.0 [Weather] Drying: the roads lose their wetness over DryingTime seconds instead of at once
        if (g_cfg.dryingOn && g_wetEff > wet) g_wetEff = fmaxf(wet, g_wetEff - dt / fmaxf(g_cfg.dryingTime, 1.f));
        else g_wetEff = wet;
        wet = g_wetEff;
    }
    {   // 1.6.0 [Menu] PauseGame: the game stands still while the menu is open
        const bool want = g_cfg.pauseInMenu && g_inGame && UI_MenuOpen() && g_pCodePause;
        if (want && !g_menuPaused) { if (!*g_pCodePause) { *g_pCodePause = true; g_menuPaused = true; } }
        else if (!want && g_menuPaused) { if (g_pCodePause) *g_pCodePause = false; g_menuPaused = false; }
    }
    if (g_pStreamMem && g_cfg.streamingMB > 0)
    {   // 1.6.0 [Performance] StreamingMemory (the game resets it on some loads: kept every frame)
        const unsigned want = (unsigned)g_cfg.streamingMB * 1024u * 1024u;
        if (*g_pStreamMem < want) *g_pStreamMem = want;
    }
    {   // lightning: the game's flag is on for single frames - hold + decay it
        const bool on = g_pLightning && *g_pLightning;
        g_flash = on ? 1.f : fmaxf(0.f, g_flash - dt * 4.f);
    }
    World_SetEnabled(g_cfg.enabled);
    g_cfg.shadowMethod = 0;                 // 1.4.6: always Deferred (like libZyZGFX64)
    g_sw = w; g_sh = h;
    // 1.5.0: the deferred lighting and the in-frame post effects need the render-queue events + the frame's camera even with shadows off
    Shadow_SetCameraService(g_cfg.enabled && (Deferred_Wanted(g_cfg) || g_cfg.postFx || psor::Active()));   // 1.6.20 + Other Render
    Shadow_Configure(g_cfg, FX_Stats().adaptiveLevel);
    Scene_SetPostWanted((g_cfg.enabled && g_cfg.postFx));
    {   // 1.6.5 [Wind] + [Clouds]: menu changes apply live
        pswind::Cfg wc; wc.on = g_cfg.enabled && g_cfg.windOn; wc.intensity = g_cfg.windIntensity; wc.speed = g_cfg.windSpeed; wc.rainBoost = g_cfg.windRainBoost;
        wc.trees = g_cfg.windTrees; wc.plants = g_cfg.windPlants; wc.flex = g_cfg.windFlex; wc.debug = g_cfg.windDebug || g_cfg.logVerbose;
        pswind::SetCfg(wc);
        const bool paused = (g_pUserPause && *g_pUserPause) || (g_pCodePause && *g_pCodePause);
        StormUpdate(dt, g_cfg.deferredOn && g_cfg.lightningOn);   // 1.6.31 before the wind / shadows / post chain
        pswind::Update(dt, paused || !g_inGame);
    }    // 1.6.2: in-frame effects (under the HUD) even with shadows off
    {   // deferred lighting inputs for the next frame (time, weather, sun, the player's headlights)
        PSDeferredFrame df;
        df.time = (float)fmod(accum, 3600.0); df.dt = dt; df.night = nf;
        df.wet = wet < 0.f ? 0.f : (wet > 1.f ? 1.f : wet);
        df.rain = g_pRain ? *g_pRain : 0.f; if (!isfinite(df.rain)) df.rain = 0.f;
        df.underwater = g_pUnderWater ? *g_pUnderWater : 0.f;
        if (g_pVectorToSun && g_pSunIndex) { int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) { const float* p = g_pVectorToSun + idx * 3; if (isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) { df.sun[0] = p[0]; df.sun[1] = p[1]; df.sun[2] = p[2]; } } }
        if (g_cfg.headlightsOn && g_findPlayerVehicle && nf > 0.2f)
        {   // CVehicle: CPlaceable::m_matrix at +0x18 (right @0, forward @0x10, up @0x20, pos @0x30)
            const char* v = (const char*)g_findPlayerVehicle(-1, false);
            const char* m = (v && Readable(v + 0x18, 8)) ? *(const char* const*)(v + 0x18) : nullptr;
            if (m && Readable(m, 0x40))
            {
                const float* R = (const float*)m; const float* F = (const float*)(m + 0x10); const float* U = (const float*)(m + 0x20); const float* P = (const float*)(m + 0x30);
                if (isfinite(P[0]) && isfinite(F[0]) && fabsf(F[0] * F[0] + F[1] * F[1] + F[2] * F[2] - 1.f) < 0.1f)
                {
                    for (int i = 0; i < 3; ++i)
                    {
                        df.hl0[i] = P[i] + F[i] * 2.3f - R[i] * 0.65f + U[i] * 0.05f;
                        df.hl1[i] = P[i] + F[i] * 2.3f + R[i] * 0.65f + U[i] * 0.05f;
                        df.hlDir[i] = F[i] - U[i] * 0.08f;
                    }
                    df.headlights = true;
                }
            }
        }
        {   // 1.6.0 moon = opposite of the sun (the game moves both on the same arc), the lights of this frame
            float l = sqrtf(df.sun[0] * df.sun[0] + df.sun[1] * df.sun[1] + df.sun[2] * df.sun[2]);
            if (l > 0.1f) for (int i = 0; i < 3; ++i) df.moon[i] = -df.sun[i] / l;
            df.lightning = g_flash;
            float cam[3] = {0.f, 0.f, 0.f};
            const char* cm = g_pCamera ? *(const char* const*)((const char*)g_pCamera + 0x18) : nullptr;   // TheCamera.m_matrix
            if (cm && Readable(cm + 0x30, 12)) { const float* P = (const float*)(cm + 0x30); if (isfinite(P[0]) && isfinite(P[1]) && isfinite(P[2])) memcpy(cam, P, 12); }
            const bool frozen = (g_pUserPause && *g_pUserPause) || (g_pCodePause && *g_pCodePause);
            df.nLights = Lights_Snapshot(cam, frozen, df.lights, 32, df.beams, 8, &df.nBeams);
        }
        Deferred_SetFrame(df);
    }
    Scene_SetScreenSize(w, h);
    {   // the game's own sun vector (points TOWARD the sun, world space, z up) - the same vector the sun disc / coronas use
        float sv[3] = { 0.f, 0.f, 1.f }; bool ok = false;
        if (g_pVectorToSun && g_pSunIndex) { int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) { const float* p = g_pVectorToSun + idx * 3; sv[0] = p[0]; sv[1] = p[1]; sv[2] = p[2]; ok = isfinite(sv[0]) && isfinite(sv[1]) && isfinite(sv[2]); } }
        float sl = 1.f;
        if (ok && sv[2] < -0.05f && g_cfg.moonShadows && g_cfg.moonLightOn)
        {   // 1.6.0 [Moon] Shadows: at night the dynamic shadows are cast by the moon (opposite of the sun), weaker
            sv[0] = -sv[0]; sv[1] = -sv[1]; sv[2] = -sv[2];
            sl = g_cfg.moonShadowStrength * fminf(1.f, nf * 1.5f);
        }
        Shadow_SetLightScale(sl);
        Shadow_SetSunHint(sv, ok);
        float uw0 = g_pUnderWater ? *g_pUnderWater : 0.f; uw0 = uw0 < 0.f ? 0.f : (uw0 > 1.f ? 1.f : uw0);
        Shadow_SetFrameGlobals(uw0, sv);
        UpdateTimecycStrength();
    }
    if (g_cfg.shadowRetry)
    {   // menu button "Retry shadows": clear the crash guard (takes effect after a game restart, the receivers are compiled into shaders at load)
        g_cfg.shadowRetry = false;
        if (g_guardPath[0]) remove(g_guardPath);
        g_guardTripped = false; g_guardActive = false; g_guardFrames = g_guardTotal = 0;
        Shadow_SetGuardFailed(false);
    }

    if (!g_initDone)
    {
        { char ld[700]; PS_LutDir(g_cfg, g_dir, ld, sizeof(ld)); LUT_Load(ld, g_cfg.lutFile); }
        g_initDone = true;
    }
    { char ld[700]; PS_LutDir(g_cfg, g_dir, ld, sizeof(ld)); LUT_Poll(ld, g_cfg.lutFile, dt); }     // 1.4: a LUT that is replaced / renamed / dropped in (or picked in the menu) is reloaded live


    PSGLState gs; gs.Save();
    PSFrameInfo fi; fi.w = w; fi.h = h; fi.time = (float)fmod(accum, 3600.0); fi.dt = dt;
    float uw = g_pUnderWater ? *g_pUnderWater : 0.f; fi.underwater = uw < 0.f ? 0.f : (uw > 1.f ? 1.f : uw);
    fi.sunVis = ComputeSun(fi.sunX, fi.sunY);
    {   // SAShaderL-compatible uniforms for every .glsl (and for game shaders that declare them)
        PSShaderGlobals g;
        if (g_pVectorToSun && g_pSunIndex) { int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) { const float* p = g_pVectorToSun + idx * 3; if (isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) { g.sunVector[0] = p[0]; g.sunVector[1] = p[1]; g.sunVector[2] = p[2]; } } }
        g.timeMs = g_pTimeMs ? (int)*g_pTimeMs : (int)(accum * 1000.0);
        g.gameTimeSeconds = (g_pClockH && g_pClockM && *g_pClockH < 24 && *g_pClockM < 60) ? (int)*g_pClockH * 60 + (int)*g_pClockM : 720;
        g.underWaterness = fi.underwater;
        g.roadsWetness = wet < 0.f ? 0.f : (wet > 1.f ? 1.f : wet);
        g.farClipDist = g_farClip;
        g.entityModel = g_entityModel;
        g.timeSec = fi.time;
        memcpy(g.user, g_cfg.glslParam, sizeof(g.user));
        FX_SetGlobals(g);
    }
    {   // 1.5.0: normally FX already ran inside the frame (OnSceneEvent). Only when the render-queue events do not work on this game build
        // (or never reach the post point) the old swap-time path runs - gameplay only, as before.
        if (g_inGame && g_fxThisFrame) g_eventFxMiss = 0; else if (g_inGame && g_eventFxMiss < 1000) ++g_eventFxMiss;
        const bool fallback = !Scene_EventsReady() || g_eventFxMiss > 30;
        const bool fxOn = g_cfg.postFx && !FX_Failed();
        if (fallback && g_inGame && g_cfg.enabled && (fxOn || psor::Active())) { fi.targetFbo = 0; OtherRender(0, w, h, fi); if (fxOn) { FX_Render(g_cfg, fi); if (Deferred_PostWanted(g_cfg)) Deferred_PostAA(g_cfg, 0, w, h); } }
        g_fxThisFrame = false; g_sceneThisFrame = false;
        PSApi_Tick();
        { static int orTick = 0; if (++orTick >= 60) { orTick = 0; psor::SaveIfChanged(g_orIniPath); } }
    }

    PSUIStatus st; st.deferred = &Deferred_Stats(); st.dir = g_dir; st.fxStatus = FX_Status(); st.gameInfo = PS_GAME_INFO; st.patchedShaders = World_PatchedCount();
    st.sunTracked = g_sunTracked; st.lutLoaded = FX_LutLoaded(); st.fx = &FX_Stats();
    st.scene = &Scene_Stats();
    st.shadow = &Shadow_Stats(); st.shadowTex = Shadow_Texture(); st.shadowReceivers = World_ShadowReceiverCount(); st.build = &World_BuildStats();
    if (g_cfg.captureNow) { g_cfg.captureNow = false; CaptureFrame(w, h); }   // 1.6.0 Capture Frame (before the menu is drawn)
    UI_Render(g_cfg, w, h, dt, st, g_inGame);   // hidden (and touch-transparent) outside gameplay
    Shadow_EndFrame();                  // ends this frame's capture (the cascades / mask already ran at the after-scene event)
    gs.Restore();
    World_BeginFrame(g_cfg, wet);       // after the replay: the new light matrix and the new map become active together
    World_OnShaderSelected();           // push the new uniforms into the shader the game keeps bound (it may not re-select it this frame)

    // crash guard: the guard file exists from launch until shadows have run for 120 captured frames (or the game has rendered ~1 minute).
    // v1.2 only counted frames with a successful replay (900 of them), so a quit before that - or a setup where nothing was replayed - left the file behind
    // and silently switched shadows off for every later launch.
    // 1.4.5 Deferred: nothing is compiled into the game at load, so the guard only covers the first seconds of the shadow pass itself:
    // armed when the first shadows are drawn, removed after 300 frames with shadows (~10 s). Closing the game normally later never trips it.
    static bool s_defGuardDone = false;
    if (g_cfg.shadowGuard && !g_guardActive && !s_defGuardDone && !g_guardTripped && g_guardPath[0] && Shadow_Stats().ready && Shadow_Stats().replayed > 0)
    { FILE* gf = fopen(g_guardPath, "w"); if (gf) { fputs("deferred shadow pass: first seconds\n", gf); fclose(gf); g_guardActive = true; } s_defGuardDone = true; }
    if (g_guardActive)
    {
        ++g_guardTotal;
        if (Shadow_Stats().replayed > 0) ++g_guardFrames;
        const bool done = g_guardFrames >= 120 || g_guardTotal >= 600;     // 1.6.5: 300 -> 120 replays
        if (done) { remove(g_guardPath); g_guardActive = false; PS_FileLog("shadows: crash guard cleared (%d replays in %d frames survived)", g_guardFrames, g_guardTotal); }
    }
    PeriodicLog();
}

// Shadow strength from timecyc.dat: CTimeCycle::m_nShadowStrength is the "Shdw" column of timecyc.dat, one value per (time slot, weather).
// The game blends those slots by the clock (0:00 5:00 6:00 7:00 12:00 19:00 20:00 22:00) and the two weathers by CWeather::InterpolationValue; this does the same
// and turns it into a gentle multiplier (relative to the strongest value in the file) so a modded timecyc.dat / storms / fog change how dark the shadows are.
// (The sun DIRECTION is not stored in timecyc.dat: the time-cycle code computes it from the clock - that is CTimeCycle::m_VectorToSun, used above.)
static pstc::Table g_tc; static bool g_tcReady = false;
static pstcl::Live g_tcl; static void* g_hGameTcl = nullptr; static const float* g_ccRows = nullptr;   // 1.6.26 live timecyc / colorcycle
static void* g_hTc24 = nullptr;   // 1.6.26: GTASA Timecyc24 (24-hour time cycle) loaded - its tables / *_24h.dat are live
static uintptr_t TclSym(const char* s) { if (g_hTc24) return (uintptr_t)dlsym(g_hTc24, s); return g_hGameTcl ? (uintptr_t)aml->GetSym(g_hGameTcl, s) : 0; }
const float* PS_ColorcycleRows() { return g_ccRows; }
static void TimecycLiveTick()
{
    if (!g_cfg.timecycLive || !g_pClockH || !g_pClockM || !g_pWeatherOld || !g_pWeatherNew || !g_pWeatherInterp) { g_ccRows = nullptr; return; }
    if (!g_tcl.started)
    {   // the game has loaded its time cycle once the shadow table is filled
        bool loaded = pstcl::GameLoaded(g_tcl);
        if (!loaded) return;
        pstcl::Start(g_tcl, &PS_FileLog);
    }
    else if (pstcl::Poll(g_tcl, &PS_FileLog) & 1) g_tcReady = false;   // re-read the shadow strength / ambient from the edited file
    const int t = (int)*g_pClockH * 60 + (int)*g_pClockM;
    g_ccRows = pstcl::ColorCorrection(g_tcl, t, *g_pWeatherOld, *g_pWeatherNew, *g_pWeatherInterp);
}
static void UpdateTimecycStrength()
{
    if (!g_pClockH || !g_pClockM || !g_pWeatherOld || !g_pWeatherNew || !g_pWeatherInterp) { Shadow_SetTimecyc(1.f, -1, 0, false); return; }
    if (!g_tcReady)
    {   // 1.6.25: the user's files/data/timecyc.dat first (custom time cycles), else the game's tables in memory
        g_tcReady = true;
        if (!g_filesDir[0] || !pstc::LoadFile(g_tc, g_filesDir, g_tcl.nH))
        {
            if (!g_pShdwTable || g_tcl.tc24) { g_tcReady = false; Shadow_SetTimecyc(1.f, -1, 0, false); return; }
            pstc::FromMemory(g_tc, g_pShdwTable, g_pAmbR, g_pAmbG, g_pAmbB);
            logger->Info("timecyc: %s not found / not complete (%d rows) - using the game's time cycle", g_tc.path, g_tc.rows);
        }
        else logger->Info("timecyc: read %s (%d rows)", g_tc.path, g_tc.rows);
        if (g_tc.colorcycle) logger->Info("timecyc: data/colorcycle.dat present (applied by the game)");
    }
    const int t = (int)*g_pClockH * 60 + (int)*g_pClockM;
    const pstc::Result r = pstc::Evaluate(g_tc, t, *g_pWeatherOld, *g_pWeatherNew, *g_pWeatherInterp);
    if (!r.valid) { Shadow_SetTimecyc(1.f, -1, 0, false); return; }
    Shadow_SetTimecyc(r.mul, (int)(r.shdw + 0.5f), (int)(r.shdwMax + 0.5f), true);
}

// ---------------------------------------------------------------- hooks
// NOTE: every hook forwards the original's return value. RQShader::BuildSource returns 1 (success) and the
// caller checks it; for functions that really return void the extra register value is simply ignored.
DECL_HOOKi(OS_ScreenSwapBuffers)
{
    OnFrame();
    return OS_ScreenSwapBuffers();
}

// The game compiles every shader in ES2Shader::Build (render thread, GL context current) and aborts the process when it fails. Patched pairs are test-built first.
DECL_HOOKi(ES2Shader_Build, void* self, const char* pxl, const char* vtx)
{
    std::string p, v, wv;
    const char* P = pxl; const char* V = vtx;
    if (World_OnShaderBuild(pxl, vtx, p, v)) { P = p.c_str(); V = v.c_str(); }
    if (pswind::CheckBuild(P, V, wv)) V = wv.c_str();        // 1.6.5: wind code that does not compile here is removed again
    return ES2Shader_Build(self, P, V);
}

DECL_HOOKi(RQ_Command_rqSelectShader, char** ptr)
{
    int r = RQ_Command_rqSelectShader(ptr);
    World_OnShaderSelected();           // game has just called glUseProgram
    pswind::OnProgram();                // 1.6.5: wind time / strength / direction (only programs with PS_WindA)
    return r;
}

DECL_HOOKi(RQ_Command_rqDeleteShader, char** ptr)
{
    World_ClearProgramCache();          // GL program ids may be recycled
    pswind::ClearPrograms();
    return RQ_Command_rqDeleteShader(ptr);
}

DECL_HOOKi(RQShader_BuildSource, unsigned flags, const char** pxl, const char** vtx)
{
    int r = RQShader_BuildSource(flags, pxl, vtx);
    if (r && vtx && *vtx)
    {   // 1.6.5 [Wind]: variants with the wind flag bits get the sway code first
        static thread_local std::string s_wind;
        if (pswind::PatchVertex(flags, pxl ? *pxl : nullptr, *vtx, s_wind)) *vtx = s_wind.c_str();
    }
    if (r) World_OnBuildSource(flags, pxl, vtx);   // swaps *pxl / *vtx for patched copies (the caller hashes + strdup()s them right after)
    return r;
}

// 1.5.0: TyFMCGFX's post effects on the scene target, inside the frame (render thread, GL state saved by the caller)
static void RunFrameFx()
{
    GLint fb = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
    GLuint dt = 0; int w = 0, h = 0;
    if (!Scene_DepthOf(fb, dt, w, h) || w <= 0 || h <= 0)
    {
        if (fb == 0) { w = g_sw; h = g_sh; }
        else { GLint vp[4] = {0, 0, 0, 0}; glGetIntegerv(GL_VIEWPORT, vp); w = vp[2]; h = vp[3]; }
    }
    if (w < 16 || h < 16) return;
    static auto last = std::chrono::steady_clock::now();
    static double accum = 0.0;
    auto now = std::chrono::steady_clock::now();
    float d = std::chrono::duration<float>(now - last).count(); last = now;
    if (d > 0.25f) d = 0.25f; if (d < 0.0005f) d = 0.0005f; accum += d;
    PSFrameInfo fi; fi.w = w; fi.h = h; fi.time = (float)fmod(accum, 3600.0); fi.dt = d;
    float uw = g_pUnderWater ? *g_pUnderWater : 0.f; fi.underwater = uw < 0.f ? 0.f : (uw > 1.f ? 1.f : uw);
    fi.sunVis = ComputeSun(fi.sunX, fi.sunY);
    fi.targetFbo = (unsigned)fb; fi.cocTex = Deferred_CocTexture();
    if (OtherRender(fb, w, h, fi)) g_fxThisFrame = true;
    if (g_cfg.postFx && !FX_Failed())
    {
        if (FX_Render(g_cfg, fi)) g_fxThisFrame = true;
        if (Deferred_PostWanted(g_cfg)) Deferred_PostAA(g_cfg, (GLuint)fb, w, h);
    }
}

// ---------------------------------------------------------------- 1.4.3 deferred shadows (the libZyZyGFX64 way, see ps_scene.h)
// RenderScene() runs on the GAME thread and only records commands; Scene_PostEvent puts our own command before/after it into the render queue,
// so OnSceneEvent runs on the render thread exactly when the 3D world is finished and nothing 2D is drawn yet.
static void OnSceneEvent(int ev, int arg)
{
    if (ev == PS_EV_TAG) { Shadow_SetDrawKind(arg); return; }        // render thread: the kind of the entity whose draws follow
    if (g_ctx == EGL_NO_CONTEXT || eglGetCurrentContext() != g_ctx) return;
    if (ev == PS_EV_BEFORE_SCENE) { Scene_OnTargetSelected(); Shadow_BeginScene(); return; }
    if (ev == PS_EV_AFTER_SCENE)
    {
        Shadow_SetDrawKind(PS_KIND_NONE);
        if (g_sceneThisFrame) return;                                   // the world is rendered once per frame; extra RenderScene calls (mirrors) are ignored
        g_sceneThisFrame = true;
        const bool def = g_cfg.enabled && Deferred_Wanted(g_cfg);
        const bool fxHere = !g_postHooked && g_cfg.enabled && ((g_cfg.postFx && !FX_Failed()) || psor::Active());
        if (!Shadow_AfterSceneNeeded() && !def && !fxHere) return;
        PSGLState gs; gs.Save();
        if (Shadow_AfterSceneNeeded()) Shadow_AfterScene();
        if (def) Deferred_AfterScene(g_cfg, FX_Stats().adaptiveLevel);
        if (fxHere) RunFrameFx();                                      // no CPostEffects::MobileRender symbol: right after the world
        gs.Restore();
        World_OnShaderSelected();
        return;
    }
    if (ev == PS_EV_POST)
    {   // the 3D world + its effects are done, nothing 2D is drawn yet
        if (!g_sceneThisFrame || g_fxThisFrame) return;                // menus / loading screens: no world was rendered this frame
        if (!(g_cfg.enabled && ((g_cfg.postFx && !FX_Failed()) || psor::Active()))) return;
        PSGLState gs; gs.Save();
        RunFrameFx();
        gs.Restore();
        World_OnShaderSelected();
    }
}

// 1.6.5 [Wind]: render callbacks mark the atomic being drawn; EmuShader::EvaluateRenderFlags adds the wind flag bits (common/ps_wind.h)

// 1.6.8 [Wind]: the game keeps no model names at run time, so they are taken while the IDE files load ("id, name, txd, ...")
DECL_HOOKi(CFileLoader_LoadObject, const char* line) { const int r = CFileLoader_LoadObject(line); pswind::OnIdeLine(line); return r; }
DECL_HOOKi(CFileLoader_LoadTimeObject, const char* line) { const int r = CFileLoader_LoadTimeObject(line); pswind::OnIdeLine(line); return r; }
DECL_HOOKv(EmuShader_EvaluateRenderFlags) { EmuShader_EvaluateRenderFlags(); pswind::AdjustFlags(); }
DECL_HOOKv(CustomBuildingRenderCB, void* re, void* obj, unsigned char type, unsigned fl) { const int p = pswind::BeginAtomic(obj, type); CustomBuildingRenderCB(re, obj, type, fl); pswind::EndAtomic(p); }
DECL_HOOKv(CustomBuildingDNRenderCB, void* re, void* obj, unsigned char type, unsigned fl) { const int p = pswind::BeginAtomic(obj, type); CustomBuildingDNRenderCB(re, obj, type, fl); pswind::EndAtomic(p); }
DECL_HOOKv(DefaultAllInOneRenderCB, void* re, void* obj, unsigned char type, unsigned fl) { const int p = pswind::BeginAtomic(obj, type); DefaultAllInOneRenderCB(re, obj, type, fl); pswind::EndAtomic(p); }
DECL_HOOKv(MatFXAllInOneRenderCB, void* re, void* obj, unsigned char type, unsigned fl) { const int p = pswind::BeginAtomic(obj, type); MatFXAllInOneRenderCB(re, obj, type, fl); pswind::EndAtomic(p); }

DECL_HOOKv(CPostEffects_MobileRender)
{
    g_sceneCalls.fetch_add(1, std::memory_order_relaxed);   // 1.6.11: also gameplay detection (RenderScene may never be called on some builds)
    Scene_PostEvent(PS_EV_POST);
    CPostEffects_MobileRender();
}


template <typename F> static bool HookGot(const char* sym, F hook, F* orig);
// ---------------------------------------------------------------- 1.6.19 [Shadow] PedShadows + FxQualityVeryHigh
// PedShadows = 1: Rockstar's own ped / player shadow (CRealTimeShadow texture projection + the blob fallback) is skipped while the ped
//   casters reach our shadow map (common/ps_pedcast.h) - the ped's real animated mesh casts instead of the thin, pixelated, flickering
//   texture. If the skinned casters do not work on a GPU, Working() stays false and the game keeps its own ped shadow.
// FxQualityVeryHigh (Simple Shadows by Dzeko writes Fx_c::m_FxQuality = FX_QUALITY_VERY_HIGH on PC): Rockstar's real-time shadow for every
//   ped, not only the player (CRealTimeShadowManager::DoShadowThisFrame) - for PedShadows = 0.
static bool IsPedEntity(const void* e) { return e && (((unsigned)*(const unsigned char*)((const char*)e + 0x5a)) & 7u) == 3u; }
// 1.6.28: Rockstar's own shadows, one per object - see common/ps_rsshadow.h. [Shadow] RockstarRealTimeShadow.
#include "../common/ps_rsshadow.h"
#include "../common/ps_rtsun.h"   // 1.6.29: Rockstar shadow aimed like the world shadows (Real Shadow Sun approach)
static bool RockstarAlign() { return g_cfg.enabled && g_cfg.rockstarSunShadows && g_cfg.rockstarSunAlign; }
static bool RockstarRTOff() { return g_cfg.enabled && !g_cfg.rockstarSunShadows; }
static bool RockstarFilter() { return g_cfg.enabled && g_cfg.rockstarSunShadows; }
static unsigned g_rtBlocked = 0, g_rtInCar = 0, g_blobSkipped = 0, g_vehBlobSkipped = 0;
DECL_HOOKv(CRealTimeShadowManager_DoShadowThisFrame, void* self, void* phys)
{
    if (phys && RockstarRTOff()) { ++g_rtBlocked; return; }          // no keep-alive -> the game falls back to the round shadow
    if (phys && RockstarFilter())
    {
        if (PSRS_PedInClosedVehicle(phys)) { ++g_rtInCar; return; }  // driver / passenger: the car shadow covers them
        PSRS_MarkRealTime(phys);
    }
    CRealTimeShadowManager_DoShadowThisFrame(self, phys);
}
DECL_HOOKi(CShadows_StoreRealTimeShadow, void* phys, float a, float b, float c, float d, float e, float f)
{
    if (phys && RockstarRTOff()) return 0;                           // one already alive fades out and is released by the game
    if (phys && RockstarFilter())
    {
        if (PSRS_PedInClosedVehicle(phys)) return 0;
        PSRS_MarkRealTime(phys);
        if (RockstarAlign()) psrt::Args(a, b, c, d, e, f);       // 1.6.29: same light as the world shadows
    }
    return CShadows_StoreRealTimeShadow(phys, a, b, c, d, e, f);
}
DECL_HOOKp(CRealTimeShadow_Update, void* self)
{   // 1.6.27: with RockstarRealTimeShadow = 0 the projected shadow is not even rendered (it draws CJ into its own texture mid-scene)
    if (self && RockstarRTOff()) return nullptr;
    return CRealTimeShadow_Update(self);
}
DECL_HOOKv(CShadows_StoreShadowForPedObject, void* ent, float a, float b, float c, float d, float e, float f)
{
    if (ent && RockstarFilter())
    {
        if (PSRS_PedInClosedVehicle(ent)) { ++g_blobSkipped; return; }
        if (PSRS_HasRealTime(ent)) { ++g_blobSkipped; return; }      // the real-time silhouette is already there: no second shadow    if (RockstarAlign()) psrt::Args(a, b, c, d, e, f);       // 1.6.29: the round shadow leans the same way too
    }
    CShadows_StoreShadowForPedObject(ent, a, b, c, d, e, f);
}
DECL_HOOKv(CShadows_StoreShadowForVehicle, void* veh, int type)
{
    if (veh && RockstarFilter() && PSRS_HasRealTime(veh)) { ++g_vehBlobSkipped; return; }   // e.g. JPatch FixVehicleShadows + Advanced
    CShadows_StoreShadowForVehicle(veh, type);
}
DECL_HOOKp(CRealTimeShadow_SetLightProperties, void* self, float az, float el, bool upd)
{   // 1.6.29: the light CJ / the car is rendered from into the shadow texture = the clamped sun / moon (no flat or upside-down light)
    if (self && RockstarAlign()) psrt::Light(az, el);
    return CRealTimeShadow_SetLightProperties(self, az, el, upd);
}
static void RockstarShadowFrame()   // game thread, once per RenderScene
{
    PSRS_NextFrame();
    {
        const float* sun = nullptr;
        if (g_pVectorToSun && g_pSunIndex) { const int idx = *g_pSunIndex; if (idx >= 0 && idx < 16) sun = g_pVectorToSun + idx * 3; }
        pslight::Params lp; lp.minElevDeg = g_cfg.shadowMinElev; lp.maxElevDeg = g_cfg.shadowMaxElev; lp.moonMaxElevDeg = g_cfg.shadowMoonMaxElev;
        lp.night = g_cfg.shadowNight; lp.nightStrength = g_cfg.shadowNightStrength;
        psrt::Update(sun, lp, RockstarAlign());
    }
    static unsigned n = 0;
    if ((++n % 1800u) == 0u)
        PS_FileLog("rockstar shadow: filter=%d rtBlocked=%u rtInCar=%u pedBlobSkipped=%u carBlobSkipped=%u", (int)RockstarFilter(), g_rtBlocked, g_rtInCar, g_blobSkipped, g_vehBlobSkipped);
    if ((n % 1800u) == 0u && RockstarAlign())
        PS_FileLog("rockstar sun align: args replaced=%u kept=%u light replaced=%u kept=%u (deg=%u rad=%u) az %.3f->%.3f el %.3f->%.3f sun=(%.2f %.2f %.2f) used=(%.2f %.2f %.2f)",
                   psrt::S.argsReplaced, psrt::S.argsKept, psrt::S.lightReplaced, psrt::S.lightKept, psrt::S.deg, psrt::S.rad,
                   psrt::S.lastAzIn, psrt::S.lastAzOut, psrt::S.lastElIn, psrt::S.lastElOut,
                   psrt::S.game[0], psrt::S.game[1], psrt::S.game[2], psrt::S.ours[0], psrt::S.ours[1], psrt::S.ours[2]);
}
static void SetupRockstarShadowHooks(void* hGame)
{
    const char* kDo = "_ZN22CRealTimeShadowManager17DoShadowThisFrameEP9CPhysical";
    const char* kRt = "_ZN8CShadows19StoreRealTimeShadowEP9CPhysicalffffff";
    const char* kUp = "_ZN15CRealTimeShadow6UpdateEv";
    const char* kPo = "_ZN8CShadows23StoreShadowForPedObjectEP7CEntityffffff";
    const char* kVe = "_ZN8CShadows21StoreShadowForVehicleEP8CVehicle12VEH_SHD_TYPE";
    const bool a = aml->GetSym(hGame, kDo) != 0, b = aml->GetSym(hGame, kRt) != 0, u = aml->GetSym(hGame, kUp) != 0;
    const bool po = aml->GetSym(hGame, kPo) != 0, ve = aml->GetSym(hGame, kVe) != 0;
    if (u) HOOKSYM(CRealTimeShadow_Update, hGame, kUp);
    if (a) HOOKSYM(CRealTimeShadowManager_DoShadowThisFrame, hGame, kDo);
    if (b) HOOKSYM(CShadows_StoreRealTimeShadow, hGame, kRt);
    if (po) HOOKSYM(CShadows_StoreShadowForPedObject, hGame, kPo);
    if (ve) HOOKSYM(CShadows_StoreShadowForVehicle, hGame, kVe);
    const char* kLp = "_ZN15CRealTimeShadow18SetLightPropertiesEffb";
    const bool lpOk = aml->GetSym(hGame, kLp) != 0;
    if (lpOk) HOOKSYM(CRealTimeShadow_SetLightProperties, hGame, kLp);
    PS_FileLog("rockstar sun align: SetLightProperties hook=%d (RockstarSunAlign=%d)", (int)lpOk, (int)g_cfg.rockstarSunAlign);
    PS_FileLog("rockstar sun shadow: hooks DoShadowThisFrame=%d StoreRealTimeShadow=%d CRealTimeShadow::Update=%d StoreShadowForPedObject=%d StoreShadowForVehicle=%d (RockstarRealTimeShadow=%d)",
               (int)a, (int)b, (int)u, (int)po, (int)ve, (int)g_cfg.rockstarSunShadows);
}
static void* g_fxObj = nullptr; static void (*g_fxSet)(void*, int) = nullptr; static int (*g_fxGet)(void*) = nullptr;
static int g_fxPrev = -1; static unsigned g_fxTick = 0;
static void FxQualityTick()      // game thread (RenderScene); every ~60 frames
{
    if (!g_fxObj || !g_fxSet || (++g_fxTick % 60u) != 1u) return;
    const int cur = g_fxGet ? g_fxGet(g_fxObj) : -1;
    if (g_cfg.enabled && g_cfg.fxVeryHigh)
    {
        if (cur != 3) { if (g_fxPrev < 0) g_fxPrev = cur; g_fxSet(g_fxObj, 3); }
    }
    else if (g_fxPrev >= 0) { if (g_fxPrev <= 3) g_fxSet(g_fxObj, g_fxPrev); g_fxPrev = -1; }
}
static void (*o_glUseProgram)(GLuint) = nullptr;
static void h_glUseProgram(GLuint p) { o_glUseProgram(p); pspc::OnUseProgram(p); }
static void (*o_glUniform4fv)(GLint, GLsizei, const GLfloat*) = nullptr;
static void h_glUniform4fv(GLint l, GLsizei c, const GLfloat* v) { o_glUniform4fv(l, c, v); pspc::OnUniform4fv(l, c, v); }

DECL_HOOKv(RenderScene, bool b)
{
    // 1.6.25: the game FX quality is never forced
    g_sceneCalls.fetch_add(1, std::memory_order_relaxed);   // gameplay detection (see OnFrame)
    RockstarShadowFrame();   // 1.6.28
    psground::GameTick();    // 1.6.30: game-thread ground samples for the rain mirror (before the scene is drawn)
    Scene_PostEvent(PS_EV_BEFORE_SCENE);
    RenderScene(b);
    Scene_PostEvent(PS_EV_AFTER_SCENE);
}

// the game just bound a render target: a big one gets our readable depth texture (same size, same bits) instead of its depth renderbuffer
DECL_HOOKi(RQ_Command_rqTargetSelect, char** ptr)
{
    int r = RQ_Command_rqTargetSelect(ptr);
    if (Scene_Wanted()) Scene_OnTargetSelected();
    return r;
}

// Shadow capture: the stream layout {int mode, int count, uintptr_t offset} was read from the disassembly of rqDrawIndexed (2.00 and 2.10).
// Recording happens AFTER the original ran, so the GL state (program, buffers, attribute pointers, uniforms) is exactly what the draw used.
DECL_HOOKi(RQ_Command_rqDrawIndexed, char** ptr)
{
    if (!Shadow_WantCapture())
    {
        if (!Shadow_WantCamera()) return RQ_Command_rqDrawIndexed(ptr);
        int r = RQ_Command_rqDrawIndexed(ptr);
        Shadow_RecordCamera();          // deferred: this frame's camera (the mask is rebuilt every frame)
        return r;
    }
    const char* p = *ptr;
    const int mode = *(const int*)p, count = *(const int*)(p + 4);
    const uintptr_t off = *(const uintptr_t*)(p + 8);
    int r = RQ_Command_rqDrawIndexed(ptr);
    Shadow_RecordDraw(mode, count, off);
    return r;
}

DECL_HOOKv(AND_TouchEvent, int type, int finger, int x, int y)
{
    if (UI_OnTouch(type, finger, x, y)) return;
    AND_TouchEvent(type, finger, x, y);
}

DECL_HOOKp(RwCameraSetFarClipPlane, void* cam, float farPlane)
{
    // 1.6.0 [Performance] DrawDistance (ZyZ TuFarClip): only the main camera's far clip (50 .. 5000 m), never reflections / UI cameras
    if (farPlane > 50.f && farPlane < 5000.f && g_cfg.enabled && fabsf(g_cfg.drawDistance - 1.f) > 0.01f) farPlane *= g_cfg.drawDistance;
    if (farPlane > 50.f && farPlane < 100000.f) g_farClip = farPlane;   // FarClipDist (the main camera; tiny clips are reflections / UI)
    return RwCameraSetFarClipPlane(cam, farPlane);
}


// ---------------------------------------------------------------- 1.6.0 light sources (game thread) - port of ZyZGfx 2.0 dynlights / beams
struct PSVec3 { float x, y, z; };
static void AddPool(const PSVec3* pos, float fx, float fy, float sx, float sy, unsigned char r, unsigned char g, unsigned char b, int kind, float lift)
{
    if (!pos) return;
    const float R = fmaxf(sqrtf(fx * fx + fy * fy), sqrtf(sx * sx + sy * sy)) * 1.6f;
    if (!(R > 0.3f) || R > 60.f) return;
    float mx = (float)(r > g ? (r > b ? r : b) : (g > b ? g : b));
    if (mx < 4.f) return;
    float p[3] = { pos->x, pos->y, pos->z + fmaxf(lift, R * 0.4f) };
    Lights_Add(p, R, r / mx, g / mx, b / mx, fminf(fmaxf(mx / 128.f, 0.2f), 1.5f), kind);
}
DECL_HOOKb(StoreStaticShadow, unsigned long long id, unsigned char type, void* tex, PSVec3* pos, float fx, float fy, float sx, float sy, short intensity,
           unsigned char r, unsigned char g, unsigned char b, float zDist, float scale, float drawDist, bool temp, float upDist)
{
    if (type == 2 && g_cfg.enabled && g_cfg.deferredOn && g_cfg.dynLightsOn)   // 2 = additive light pool (street lamps, neon, building lights)
    {
        AddPool(pos, fx, fy, sx, sy, r, g, b, 0, 1.5f);
        if (g_cfg.replaceGameShadows) return false;
    }
    return StoreStaticShadow(id, type, tex, pos, fx, fy, sx, sy, intensity, r, g, b, zDist, scale, drawDist, temp, upDist);
}
DECL_HOOKv(StoreCarLightShadow, void* veh, int id, void* tex, PSVec3* pos, float fx, float fy, float sx, float sy, unsigned char r, unsigned char g, unsigned char b, float maxAngle)
{
    if (g_cfg.enabled && g_cfg.deferredOn && g_cfg.dynLightsOn) AddPool(pos, fx, fy, sx, sy, r, g, b, 1, 0.8f);
    StoreCarLightShadow(veh, id, tex, pos, fx, fy, sx, sy, r, g, b, maxAngle);
}
DECL_HOOKv(CPointLights_AddLight, unsigned char type, PSVec3 pos, PSVec3 dir, float radius, float r, float g, float b, unsigned char fog, bool extraShadows, void* ent)
{
    if (type <= 1 && g_cfg.enabled && g_cfg.deferredOn && g_cfg.dynLightsOn && radius > 0.3f && radius < 60.f)   // 0 = point light, 1 = point light, no fog
    {
        float mx = fmaxf(r, fmaxf(g, b));
        if (mx > 0.02f) { float p[3] = { pos.x, pos.y, pos.z }; Lights_Add(p, radius, r / mx, g / mx, b / mx, fminf(mx * 1.2f, 1.5f), 2); }
    }
    CPointLights_AddLight(type, pos, dir, radius, r, g, b, fog, extraShadows, ent);
}
DECL_HOOKv(DoHeadLightBeam, void* veh, int type, float* mat, unsigned char right)
{   // CMatrix: right @0, forward @0x10, up @0x20, pos @0x30
    if (mat && g_cfg.enabled && g_cfg.deferredOn && g_cfg.beamsOn)
    {
        const float* R = mat; const float* F = mat + 4; const float* U = mat + 8; const float* P = mat + 12;
        if (isfinite(P[0]) && isfinite(F[0]) && fabsf(F[0] * F[0] + F[1] * F[1] + F[2] * F[2] - 1.f) < 0.2f)
        {
            const float side = right ? 0.7f : -0.7f;
            float p[3], d[3];
            for (int i = 0; i < 3; ++i) { p[i] = P[i] + F[i] * 2.2f + R[i] * side + U[i] * 0.05f; d[i] = F[i] - U[i] * 0.08f; }
            Lights_AddBeam(p, d, 1.f);
            if (g_cfg.replaceGameBeams) return;
        }
    }
    DoHeadLightBeam(veh, type, mat, right);
}

// EntityModel: same as SAShaderL - remember the model of the entity being rendered (CEntity::m_nModelIndex, int16 at 0x32 on arm64)
// 1.4.6 shadow tags (the libZyZGFX64 way, GTA SA 2.10 arm64 layout): CEntity +0x20 m_pRwObject, +0x32 m_nModelIndex, +0x58 m_nNumLodChildren
// (non-zero = a LOD stand-in), +0x5a type in bits 0..2 (1 building, 2 vehicle, 3 ped, 4 object); CBaseModelInfo +0x2c flags & 0x7800 = 0x800 / 0x1000: tree / palm.
// The kind is put into the render queue before the entity's draws and cleared after them, so the shadow capture on the render thread knows
// what it records: static buildings / trees may be remembered, LOD stand-ins never cast near the camera, everything else casts only while drawn.
static int g_entityDepth = 0;                   // game thread: only the outermost CEntity::Render posts (CObject::Render -> CEntity::Render ...)
static int EntityKind(const char* e)
{
    if (!*(void* const*)(e + 0x20)) return PS_KIND_NONE;
    const unsigned type = (unsigned)(*(const unsigned char*)(e + 0x5a)) & 7u;
    const bool lod = *(const unsigned char*)(e + 0x58) != 0;
    if (type == 1)
    {
        const unsigned short mi = *(const unsigned short*)(e + 0x32);
        bool tree = false;
        if (g_pModelInfo && mi < 20000) { const char* info = (const char*)g_pModelInfo[mi]; if (info) { const unsigned f = *(const unsigned short*)(info + 0x2c) & 0x7800u; tree = f == 0x800u || f == 0x1000u; } }
        if (lod) return tree ? PS_KIND_LODTREE : PS_KIND_LOD;
        return tree ? PS_KIND_TREE : PS_KIND_BUILDING;
    }
    if (type == 2) return PS_KIND_VEHICLE;      // 1.6.15: Rockstar's own car shadow is used, no second (fake) one from the map
    if (type == 3) return PS_KIND_PED;          // 1.6.15: CJ / peds: Rockstar's own player shadow, plus weapons / hats they hold
    return PS_KIND_DYNAMIC;                     // objects (doors, barriers, breakables ... can move or vanish)
}
DECL_HOOKv(CEntity_Render, void* self)
{
    g_entityModel = self ? (int)*(short*)((char*)self + 0x32) : -1;
    const bool tag = self && g_entityDepth == 0 && Scene_Wanted() && Scene_EventsReady() && Scene_PostEvent(PS_EV_TAG, EntityKind((const char*)self));
    ++g_entityDepth;
    CEntity_Render(self);
    --g_entityDepth;
    if (tag) Scene_PostEvent(PS_EV_TAG, PS_KIND_NONE);
    g_entityModel = -1;         // same as SAShaderL
}

// ---------------------------------------------------------------- 1.4.6 GOT hooks on libGTASA's GL buffer imports
// A remembered shadow caster is only valid while its buffers hold the same mesh. The game streams models in / out, re-uses buffer
// names and refills dynamic buffers; every write by the GAME bumps the buffer's generation (ps_shadow.cpp), a cached caster whose
// generation changed is dropped instead of drawing whatever the buffer holds now (= the "ghost shadows"). Only libGTASA's import
// slots are patched, so our own GL calls and other mods are not affected.
static void (*o_glBufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
static void (*o_glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void*) = nullptr;
static void (*o_glDeleteBuffers)(GLsizei, const GLuint*) = nullptr;
static void* (*o_glMapBufferRange)(GLenum, GLintptr, GLsizeiptr, GLbitfield) = nullptr;
static std::mutex g_bufMx; static std::vector<GLuint> g_bufPending;      // writes from another thread (shared context): applied on the render thread
static bool OnRenderThread() { return !g_haveRenderThread || pthread_equal(pthread_self(), g_renderThread); }
static void BufWrite(GLenum target)
{
    if (OnRenderThread()) { Shadow_OnBufferWrite(target); return; }
    GLint id = 0; glGetIntegerv(target == GL_ARRAY_BUFFER ? GL_ARRAY_BUFFER_BINDING : GL_ELEMENT_ARRAY_BUFFER_BINDING, &id);
    if (id > 0) { std::lock_guard<std::mutex> l(g_bufMx); if (g_bufPending.size() < 65536) g_bufPending.push_back((GLuint)id); }
}
static GLuint BoundIbo() { GLint id = 0; glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &id); return id > 0 ? (GLuint)id : 0u; }
// 1.6.1: a CPU copy of the 16-bit index uploads -> the replays know the largest index of every draw (common/ps_replay_guard.h)
static void h_glBufferData(GLenum t, GLsizeiptr n, const void* d, GLenum u)
{
    o_glBufferData(t, n, d, u);
    if (t == GL_ELEMENT_ARRAY_BUFFER) psrg::OnIndexData(BoundIbo(), 0, (intptr_t)n, d, false);
    if (t == GL_ARRAY_BUFFER || t == GL_ELEMENT_ARRAY_BUFFER) BufWrite(t);
}
static void h_glBufferSubData(GLenum t, GLintptr o, GLsizeiptr n, const void* d)
{
    o_glBufferSubData(t, o, n, d);
    if (t == GL_ELEMENT_ARRAY_BUFFER) psrg::OnIndexData(BoundIbo(), (intptr_t)o, (intptr_t)n, d, true);
    if (t == GL_ARRAY_BUFFER || t == GL_ELEMENT_ARRAY_BUFFER) BufWrite(t);
}
static void* h_glMapBufferRange(GLenum t, GLintptr o, GLsizeiptr n, GLbitfield a)
{
    void* r = o_glMapBufferRange(t, o, n, a);
    if ((a & GL_MAP_WRITE_BIT) && (t == GL_ARRAY_BUFFER || t == GL_ELEMENT_ARRAY_BUFFER)) { if (t == GL_ELEMENT_ARRAY_BUFFER) psrg::OnIndexMapped(BoundIbo()); BufWrite(t); }
    return r;
}
static void h_glDeleteBuffers(GLsizei n, const GLuint* ids)
{
    psrg::OnDelete(n, ids);
    if (OnRenderThread()) Shadow_OnBufferDelete(n, ids);
    else if (ids && n > 0) { std::lock_guard<std::mutex> l(g_bufMx); for (GLsizei i = 0; i < n && g_bufPending.size() < 65536; ++i) g_bufPending.push_back(ids[i]); }
    o_glDeleteBuffers(n, ids);
}
static void FlushPendingBufferWrites()
{
    std::vector<GLuint> v;
    { std::lock_guard<std::mutex> l(g_bufMx); if (g_bufPending.empty()) return; v.swap(g_bufPending); }
    Shadow_OnBufferDelete((GLsizei)v.size(), v.data());
}

// libGTASA's import slot (GOT entry) of `sym`: walks its dynamic relocations (JMPREL + RELA/REL)
struct GotQuery { const char* lib; const char* sym; void** slot; };
static int GotCb(struct dl_phdr_info* info, size_t, void* data)
{
    GotQuery* q = (GotQuery*)data;
    if (!info->dlpi_name || !strstr(info->dlpi_name, q->lib)) return 0;
    const ElfW(Addr) base = info->dlpi_addr;
    const ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; ++i) if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) dyn = (const ElfW(Dyn)*)(base + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 0;
    ElfW(Addr) symtab = 0, strtab = 0, jmprel = 0, rel = 0; size_t jmpsz = 0, relsz = 0; ElfW(Sxword) pltrel = 0; bool rela = false;
    for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; ++d)
    {
        switch (d->d_tag)
        {
        case DT_SYMTAB: symtab = d->d_un.d_ptr; break;
        case DT_STRTAB: strtab = d->d_un.d_ptr; break;
        case DT_JMPREL: jmprel = d->d_un.d_ptr; break;
        case DT_PLTRELSZ: jmpsz = d->d_un.d_val; break;
        case DT_PLTREL: pltrel = d->d_un.d_val; break;
#if defined(__LP64__)
        case DT_RELA: rel = d->d_un.d_ptr; rela = true; break;
        case DT_RELASZ: relsz = d->d_un.d_val; break;
#else
        case DT_REL: rel = d->d_un.d_ptr; break;
        case DT_RELSZ: relsz = d->d_un.d_val; break;
#endif
        }
    }
    auto fix = [&](ElfW(Addr) a) { return a && a < base ? a + base : a; };      // bionic leaves d_ptr unrelocated
    symtab = fix(symtab); strtab = fix(strtab); jmprel = fix(jmprel); rel = fix(rel);
    if (!symtab || !strtab) return 1;
    const ElfW(Sym)* syms = (const ElfW(Sym)*)symtab; const char* strs = (const char*)strtab;
    auto scan = [&](ElfW(Addr) tab, size_t sz, bool isRela) -> bool {
        if (!tab || !sz) return false;
        const size_t ent = isRela ? sizeof(ElfW(Rela)) : sizeof(ElfW(Rel));
        for (size_t off = 0; off + ent <= sz; off += ent)
        {
            const ElfW(Rel)* r = (const ElfW(Rel)*)(tab + off);       // r_offset / r_info are the first two fields of both
#if defined(__LP64__)
            const size_t si = ELF64_R_SYM(r->r_info);
#else
            const size_t si = ELF32_R_SYM(r->r_info);
#endif
            if (!si) continue;
            if (!strcmp(strs + syms[si].st_name, q->sym)) { q->slot = (void**)(base + r->r_offset); return true; }
        }
        return false;
    };
#if defined(__LP64__)
    const bool jmpRela = pltrel == 0 || pltrel == DT_RELA;
#else
    const bool jmpRela = pltrel == DT_RELA;
#endif
    if (!scan(jmprel, jmpsz, jmpRela)) scan(rel, relsz, rela);
    return 1;
}
static void** FindGot(const char* lib, const char* sym)
{
    GotQuery q{ lib, sym, nullptr };
    dl_iterate_phdr(GotCb, &q);
    return q.slot;
}
template <typename F> static bool HookGot(const char* sym, F hook, F* orig)
{
    void** slot = FindGot("libGTASA.so", sym);
    if (!slot || !*slot) return false;
    return aml->HookPLT((void*)slot, (void*)hook, (void**)orig) && *orig;
}
static void SetupBufferHooks()
{
    const bool d = HookGot("glBufferData", &h_glBufferData, &o_glBufferData);
    const bool x = HookGot("glDeleteBuffers", &h_glDeleteBuffers, &o_glDeleteBuffers);
    const bool s = HookGot("glBufferSubData", &h_glBufferSubData, &o_glBufferSubData);
    const bool m = HookGot("glMapBufferRange", &h_glMapBufferRange, &o_glMapBufferRange);
    Shadow_SetBufferTracking(d && x);
    PS_FileLog("shadows: buffer tracking %s (glBufferData %d, glDeleteBuffers %d, glBufferSubData %d, glMapBufferRange %d)%s", d && x ? "on" : "OFF", d, x, s, m,
               d && x ? "" : " - remembered casters only rely on buffer sizes");
}

DECL_HOOKp(RwCameraSetNearClipPlane, void* cam, float nearPlane)
{
    if (g_cfg.enabled && g_cfg.zfix) nearPlane = g_cfg.nearClip;
    return RwCameraSetNearClipPlane(cam, nearPlane);
}

// ---------------------------------------------------------------- 1.6: rename to TyFMCGFX
// files/ProperShader (<=1.3) and files/ProperGFX (1.4-1.5) -> files/TyFMCGFX, settings.ini / TYFMC.ProperGFX.ini -> TyFMCGFX.ini
static bool Exists(const char* p) { return access(p, F_OK) == 0; }
static bool IsOldIni(const char* n) { return !strcasecmp(n, "settings.ini") || !strcasecmp(n, "TYFMC.ProperGFX.ini"); }
static bool IsOldJunk(const char* n) { return !strncasecmp(n, "shadow_guard", 12) || !strcasecmp(n, "propergfx_log.txt"); }
static void MigrateOneFolder(const char* files, const char* oldName, const char* newDir)
{
    char oldDir[600]; snprintf(oldDir, sizeof(oldDir), "%s/%s", files, oldName);
    if (!Exists(oldDir)) return;
    if (!Exists(newDir) && rename(oldDir, newDir) == 0) { logger->Info("moved files/%s to files/" PS_DIR_NAME, oldName); return; }
    // both exist: move what is ours file by file (never overwrite), drop old guard / log files, remove the old folder when empty
    mkdir(newDir, 0777);
    if (DIR* d = opendir(oldDir))
    {
        while (dirent* e = readdir(d))
        {
            const char* n = e->d_name;
            if (n[0] == '.') continue;
            char from[900], to[900]; snprintf(from, sizeof(from), "%s/%s", oldDir, n);
            if (IsOldJunk(n)) { remove(from); continue; }
            snprintf(to, sizeof(to), "%s/%s", newDir, IsOldIni(n) ? PS_INI_NAME : n);
            if (!Exists(to)) rename(from, to);
        }
        closedir(d);
    }
    rmdir(oldDir);
}
static void MigrateOldFolder(const char* files, const char* newDir)
{
    MigrateOneFolder(files, "ProperGFX", newDir);
    MigrateOneFolder(files, "ProperShader", newDir);
    const char* oldInis[] = { "TYFMC.ProperGFX.ini", "settings.ini" };
    char newIni[700]; snprintf(newIni, sizeof(newIni), "%s/" PS_INI_NAME, newDir);
    for (const char* oi : oldInis)
    {
        char oldIni[700]; snprintf(oldIni, sizeof(oldIni), "%s/%s", newDir, oi);
        if (Exists(oldIni) && !Exists(newIni) && rename(oldIni, newIni) == 0) logger->Info("%s renamed to " PS_INI_NAME, oi);
        char junk[700]; snprintf(junk, sizeof(junk), "%s/propergfx_log.txt", newDir); remove(junk);
    }
}

// ---------------------------------------------------------------- SAUtils (optional): "TyFMCGFX" entries in the game's Settings > Mods tab
// Useful when the floating button is hidden or fully transparent.
static ISAUtils* sautils = nullptr;
static int g_sauButtonItem = -1;
static void OnSAUOpenMenu(uintptr_t) { UI_RequestOpen(); }
static void OnSAUButtonChanged(int, int nv, void*) { g_cfg.showButton = nv != 0; PS_SaveSettings(g_cfg, g_iniPath); }
static void SetupSAUtils()
{
    sautils = (ISAUtils*)GetInterface("SAUtils");
    if (!sautils) return;
    static const char* kOnOff[] = { "Off", "On", nullptr };
    sautils->AddButton(SetType_Mods, "TyFMCGFX - open menu", OnSAUOpenMenu);
    g_sauButtonItem = sautils->AddClickableItem(SetType_Mods, "TyFMCGFX - floating button", g_cfg.showButton ? 1 : 0, 0, 1, kOnOff, OnSAUButtonChanged);
    logger->Info("SAUtils found: TyFMCGFX entries added to Settings > Mods");
}

// ---------------------------------------------------------------- entry
extern "C" __attribute__((visibility("default"))) void OnModLoad()
{
    logger->SetTag("TyFMCGFX");
    void* hGame = aml->GetLibHandle("libGTASA.so");
    if (!hGame) { logger->Error("libGTASA.so not found"); return; }
    if (aml->HasMod("net.propergfx.mobile")) { logger->Error("the old libProperGFX32/64.so is also installed - delete it, TyFMCGFX replaces it"); return; }
    if (aml->HasMod("net.propershader.mobile")) { logger->Error("Proper Shader Mobile 1.2 (libProperShader32/64.so) is also installed - delete it, both cannot run together"); return; }

    const char* base = aml->GetAndroidDataPath();
    char files[512];
    snprintf(files, sizeof(files), "%s", base && base[0] ? base : "/sdcard/Android/data/com.rockstargames.gtasa/files");
    { size_t l = strlen(files); if (l > 1 && files[l - 1] == '/') files[l - 1] = 0; }
    snprintf(g_dir, sizeof(g_dir), "%s/" PS_DIR_NAME, files);
    snprintf(g_filesDir, sizeof(g_filesDir), "%s", files);   // 1.6.25 files/data/timecyc.dat
    g_hGameTcl = hGame;
    g_hTc24 = dlopen("libTimecyc24_64.so", RTLD_NOW | RTLD_NOLOAD);   // only if that mod is already loaded
    if (g_hTc24 && !dlsym(g_hTc24, "CTimeCycle__m_nShadowStrength")) g_hTc24 = nullptr;
    pstcl::Init(g_tcl, g_filesDir, &TclSym, g_hTc24 != nullptr);
    MigrateOldFolder(files, g_dir);         // 1.3 and older: files/ProperShader/settings.ini -> files/TyFMCGFX/TyFMCGFX.ini
    mkdir(g_dir, 0777);
    {   // kill-switch: create TyFMCGFX/disable.txt to make the mod do nothing at all
        char kill[640]; snprintf(kill, sizeof(kill), "%s/disable.txt", g_dir);
        if (access(kill, F_OK) == 0) { logger->Info("disable.txt found - TyFMCGFX stays inactive"); return; }
    }
    {   // 1.6.5: the run log is opened first, so every step below is in it (like Real Shadow Sun's log)
        static const char* kFallback[] = { "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/files/" PS_DIR_NAME,
                                           "/sdcard/Android/data/com.rockstargames.gtasa/files/" PS_DIR_NAME };
        PS_LogOpen(g_dir, kFallback, 2);
        PS_FileLog("==== TyFMCGFX " PS_VERSION " (%d-bit, " PS_GAME_INFO ") launch ====", PS_BITS);
        PS_FileLog("folder: %s  log: %s", g_dir, PS_LogFilePath());
        PS_FileLog("AML: libGTASA.so handle %p", hGame);
    }
    snprintf(g_iniPath, sizeof(g_iniPath), "%s/" PS_INI_NAME, g_dir);
    if (!PS_LoadSettings(g_cfg, g_iniPath)) { PS_SaveSettings(g_cfg, g_iniPath); PS_FileLog("config: %s not found - created with the defaults", g_iniPath); }
    else PS_SaveSettings(g_cfg, g_iniPath);   // 1.6.5: writes the new [Wind] / [Clouds] / [Log] sections into an older ini
    LogConfig();
    UI_SetIniPath(g_iniPath);
    pssnd::Init(g_dir);                     // 1.6.9 menu sounds: sounds/*.ogg or the built-in synth
    { const pssnd::Stats& ss = pssnd::S(); PS_FileLog("sounds: %d from sounds/*.ogg, %d synthesized by the mod, playback %s", ss.fromFile, ss.synthesized, ss.aaudio ? "AAudio (opens on the first click)" : ss.note); }
    // 64-bit: every shader is a .glsl built into libTyFMCGFX64.so (nothing is read from files/); also removes the shaders folder 1.4.0 wrote
    GLSL_Init(g_dir);
    World_LoadSnippets();
    World_SetEnabled(g_cfg.enabled && g_cfg.worldPatch);
    World_SetCompileCel(g_cfg.celWorld);
    {   // shadow crash guard: the guard file exists from launch until shadows ran fine for a while; if it is still there next launch, shadows stay off (safe mode)
        {   // v1.2 used shadow_guard.txt with the broken 900-replay rule and left it behind on almost every launch: it must not put 1.3 into safe mode
            char legacy[640]; snprintf(legacy, sizeof(legacy), "%s/shadow_guard.txt", g_dir);
            if (access(legacy, F_OK) == 0) { remove(legacy); logger->Info("removed the leftover Proper Shader 1.2 shadow_guard.txt"); }
        }
        {   // v1.3.0 / 1.3.1 guard files: written by builds whose patched shaders could abort the game; that cause is fixed (self-test), so they must not keep shadows off
            char old13[640]; snprintf(old13, sizeof(old13), "%s/shadow_guard_v13.txt", g_dir);
            if (access(old13, F_OK) == 0) { remove(old13); logger->Info("removed the 1.3.0/1.3.1 shadow guard file"); }
        }
        {   // 1.3.2 - 1.4.4 guard file: 1.4.3 crashed at load (dlsym) AFTER writing it, so every later launch started in safe mode - drop it
            char old132[640]; snprintf(old132, sizeof(old132), "%s/shadow_guard_v132.txt", g_dir);
            if (access(old132, F_OK) == 0) { remove(old132); logger->Info("removed the old shadow_guard_v132.txt (left by the 1.4.3 start-up crash)"); }
        }
        snprintf(g_guardPath, sizeof(g_guardPath), "%s/shadow_guard_v145.txt", g_dir);
        if (access(g_guardPath, F_OK) == 0)
        {   // 1.6.7: NO safe mode any more - a left-over guard file is only logged, shadows stay ON
            remove(g_guardPath);
            PS_FileLog("shadows: the previous launch ended during its first shadow frames (closed or crashed) - shadows stay ON (1.6.7: no safe mode)");
        }
        if (g_guardTripped) Shadow_SetGuardFailed(true);
        // 1.4.6: always Deferred - the game's shaders never get the 1.4.2 shadow receivers (like libZyZGFX64)
        g_cfg.shadowMethod = 0;
        World_SetCompileShadows(false);
    }

    SET_TO(g_pWetRoads,    aml->GetSym(hGame, "_ZN8CWeather8WetRoadsE"));
    SET_TO(g_pUnderWater,  aml->GetSym(hGame, "_ZN8CWeather14UnderWaternessE"));
    SET_TO(g_pVectorToSun, aml->GetSym(hGame, "_ZN10CTimeCycle13m_VectorToSunE"));
    SET_TO(g_pSunIndex,    aml->GetSym(hGame, "_ZN10CTimeCycle20m_CurrentStoredValueE"));
    SET_TO(g_pCamera,      aml->GetSym(hGame, "TheCamera"));
    SET_TO(g_pFov,         aml->GetSym(hGame, "_ZN5CDraw7ms_fFOVE"));
    SET_TO(g_pAspect,      aml->GetSym(hGame, "_ZN5CDraw15ms_fAspectRatioE"));
    SET_TO(g_pClockH,      aml->GetSym(hGame, "_ZN6CClock18ms_nGameClockHoursE"));
    SET_TO(g_pClockM,      aml->GetSym(hGame, "_ZN6CClock20ms_nGameClockMinutesE"));
    SET_TO(g_pShdwTable,   aml->GetSym(hGame, "_ZN10CTimeCycle17m_nShadowStrengthE"));
    SET_TO(g_pAmbR, aml->GetSym(hGame, "_ZN10CTimeCycle13m_nAmbientRedE")); SET_TO(g_pAmbG, aml->GetSym(hGame, "_ZN10CTimeCycle15m_nAmbientGreenE")); SET_TO(g_pAmbB, aml->GetSym(hGame, "_ZN10CTimeCycle14m_nAmbientBlueE"));
    SET_TO(g_pWeatherOld,  aml->GetSym(hGame, "_ZN8CWeather14OldWeatherTypeE"));
    SET_TO(g_pWeatherNew,  aml->GetSym(hGame, "_ZN8CWeather14NewWeatherTypeE"));
    SET_TO(g_pWeatherInterp, aml->GetSym(hGame, "_ZN8CWeather18InterpolationValueE"));
    SET_TO(g_pTimeMs,      aml->GetSym(hGame, "_ZN6CTimer22m_snTimeInMillisecondsE"));
    SET_TO(g_pModelInfo,   aml->GetSym(hGame, "_ZN10CModelInfo16ms_modelInfoPtrsE"));
    SET_TO(g_pUserPause,   aml->GetSym(hGame, "_ZN6CTimer11m_UserPauseE"));
    SET_TO(g_pCodePause,   aml->GetSym(hGame, "_ZN6CTimer11m_CodePauseE"));
    SET_TO(g_pRain,        aml->GetSym(hGame, "_ZN8CWeather4RainE"));
    {   // 1.6.30 running next to JPatch: read (never write) its ini and log the options that touch the same things
        pscompat::JP().present = aml->HasMod("net.rusjj.jpatch");
        if (pscompat::JP().present) pscompat::ReadJPatchIni(aml->GetConfigPath());
        pscompat::LogJPatch([](const char* fmt, ...) { char b[600]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a); PS_FileLog("%s", b); });
    }
    {   // 1.6.30 RainReflection ground mask: the game's own ground height (CWorld::FindGroundZFor3DCoord, buildings + objects)
        void* fg = (void*)aml->GetSym(hGame, "_ZN6CWorld21FindGroundZFor3DCoordEfffPbPP7CEntity");
        psground::Init(fg);
        PS_FileLog("rain reflection: ground mask %s (CWorld::FindGroundZFor3DCoord %p, %dx%d cells of %.1f m)", fg ? "from the game" : "MISSING - level-surface fallback", fg, (int)psground::N, (int)psground::N, psground::kCell);
    }
    SET_TO(g_findPlayerVehicle, aml->GetSym(hGame, "_Z17FindPlayerVehicleib"));
    SET_TO(g_pLightning,   aml->GetSym(hGame, "_ZN8CWeather14LightningFlashE"));
    SET_TO(g_pStreamMem,   aml->GetSym(hGame, "_ZN10CStreaming18ms_memoryAvailableE"));
    if (g_pStreamMem && g_cfg.streamingMB > 0) *g_pStreamMem = (unsigned)g_cfg.streamingMB * 1024u * 1024u;
    // 1.6.0 light sources (ZyZGfx 2.0: HookOf_DlStoreStatic / HookOf_DlCarLightShadow / point lights / HookOf_BmHeadLightBeam)
    if (aml->GetSym(hGame, "_ZN8CShadows17StoreStaticShadowEyhP9RwTextureP7CVectorffffshhhfffbf")) HOOKSYM(StoreStaticShadow, hGame, "_ZN8CShadows17StoreStaticShadowEyhP9RwTextureP7CVectorffffshhhfffbf");
    SetupRockstarShadowHooks(hGame);   // 1.6.26
    if (aml->GetSym(hGame, "_ZN8CShadows19StoreCarLightShadowEP8CVehicleiP9RwTextureP7CVectorffffhhhf")) HOOKSYM(StoreCarLightShadow, hGame, "_ZN8CShadows19StoreCarLightShadowEP8CVehicleiP9RwTextureP7CVectorffffhhhf");
    if (aml->GetSym(hGame, "_ZN12CPointLights8AddLightEh7CVectorS0_ffffhbP7CEntity")) HOOKSYM(CPointLights_AddLight, hGame, "_ZN12CPointLights8AddLightEh7CVectorS0_ffffhbP7CEntity");
    if (aml->GetSym(hGame, "_ZN8CVehicle15DoHeadLightBeamEiR7CMatrixh")) HOOKSYM(DoHeadLightBeam, hGame, "_ZN8CVehicle15DoHeadLightBeamEiR7CMatrixh");
    PS_FileLog("lights: static %s, car %s, point %s, beams %s, lightning %s, streaming %s",
               aml->GetSym(hGame, "_ZN8CShadows17StoreStaticShadowEyhP9RwTextureP7CVectorffffshhhfffbf") ? "ok" : "MISSING",
               aml->GetSym(hGame, "_ZN8CShadows19StoreCarLightShadowEP8CVehicleiP9RwTextureP7CVectorffffhhhf") ? "ok" : "MISSING",
               aml->GetSym(hGame, "_ZN12CPointLights8AddLightEh7CVectorS0_ffffhbP7CEntity") ? "ok" : "MISSING",
               aml->GetSym(hGame, "_ZN8CVehicle15DoHeadLightBeamEiR7CMatrixh") ? "ok" : "MISSING", g_pLightning ? "ok" : "MISSING", g_pStreamMem ? "ok" : "MISSING");
    Shadow_SetGameCamera((const void*)aml->GetSym(hGame, "TheCamera"));
    Shadow_SetAlphaTestState((const int*)aml->GetSym(hGame, "_ZZ25RQ_Command_rqSetAlphaTestRPcE7curFunc"),
                             (const float*)aml->GetSym(hGame, "_ZZ25RQ_Command_rqSetAlphaTestRPcE6curVal"));
    PS_FileLog("shadows: alpha-test state %s, model info %s, user pause %s", aml->GetSym(hGame, "_ZZ25RQ_Command_rqSetAlphaTestRPcE7curFunc") ? "found" : "MISSING",
               g_pModelInfo ? "found" : "MISSING", g_pUserPause ? "found" : "MISSING");

    HOOKSYM(OS_ScreenSwapBuffers,     hGame, "_Z20OS_ScreenSwapBuffersv");
    {   // 1.6.25: clothes guard (broken player.img clothing DFF without normal / fat / ripped atomics -> crash in BlendGeometry)
        *(void**)&psclothes::s_forAll = (void*)aml->GetSym(hGame, "_Z20RpClumpForAllAtomicsP7RpClumpPFP8RpAtomicS2_PvES3_");
        *(void**)&psclothes::s_name   = (void*)aml->GetSym(hGame, "_Z16GetFrameNodeNameP7RwFrame");
        const uintptr_t b3 = aml->GetSym(hGame, "_ZN15CClothesBuilder13BlendGeometryEP7RpClumpPKcS3_S3_fff");
        const uintptr_t b2 = aml->GetSym(hGame, "_ZN15CClothesBuilder13BlendGeometryEP7RpClumpPKcS3_ff");
        const bool can = psclothes::s_forAll && psclothes::s_name;
        if (can && b3) aml->Hook((void*)b3, (void*)&psclothes::Blend3, (void**)&psclothes::s_orig3);
        if (can && b2) aml->Hook((void*)b2, (void*)&psclothes::Blend2, (void**)&psclothes::s_orig2);
        PS_FileLog("clothes guard: %s", can && (b3 || b2) ? "on" : "not available");
    }
    {   // 1.6.25: hook the BL call sites of AND_TouchEvent (CLEO inline-hooks the function itself; two inline hooks crashed with SIGBUS)
        const uintptr_t fn = aml->GetSym(hGame, "_Z14AND_TouchEventiiii");
        uintptr_t sites[16]; const int ns = pstouch::FindCallSites(fn, sites, 16);
        int ok = 0;
        for (int i = 0; i < ns; ++i)
        {
            void* org = nullptr;
            if (aml->HookBL((void*)(sites[i] ), (void*)&HookOf_AND_TouchEvent, &org) && org) { if (!AND_TouchEvent) *(void**)&AND_TouchEvent = org; ++ok; }
        }
        if (!ok && fn) { HOOKSYM(AND_TouchEvent, hGame, "_Z14AND_TouchEventiiii"); }
        PS_FileLog("touch: AND_TouchEvent %s (%d call site(s) hooked of %d)", ok ? "call sites" : (fn ? "inline hook (no call site found)" : "MISSING"), ok, ns);
        logger->Info("touch: %d/%d AND_TouchEvent call site(s) hooked%s", ok, ns, ok ? "" : " - using the inline hook");
    }
    HOOKSYM(RwCameraSetNearClipPlane, hGame, "_Z24RwCameraSetNearClipPlaneP8RwCameraf");
    if (aml->GetSym(hGame, "_Z23RwCameraSetFarClipPlaneP8RwCameraf")) HOOKSYM(RwCameraSetFarClipPlane, hGame, "_Z23RwCameraSetFarClipPlaneP8RwCameraf");
    if (aml->GetSym(hGame, "_ZN7CEntity6RenderEv")) HOOKSYM(CEntity_Render, hGame, "_ZN7CEntity6RenderEv");
    Scene_SetHandler(OnSceneEvent);
    if (aml->GetSym(hGame, "_ZN12CPostEffects12MobileRenderEv")) { HOOKSYM(CPostEffects_MobileRender, hGame, "_ZN12CPostEffects12MobileRenderEv"); g_postHooked = true; }
    PS_FileLog("post effects: %s", g_postHooked ? "in-frame before CPostEffects::MobileRender (menus / HUD untouched)" : "in-frame after RenderScene (CPostEffects::MobileRender not found)");
    snprintf(g_orIniPath, sizeof(g_orIniPath), "%s/otherrender.ini", g_dir);   // 1.6.20 Other Render settings
    psor::Load(g_orIniPath); psor::SaveIfChanged(g_orIniPath);
    PSApi_Init(&g_cfg, g_dir, g_iniPath);
    RegisterInterface("TyFMCGFX", PSApi_Get());
    RegisterInterface("ProperGFX", PSApi_Get());   // 1.5 name, kept only as an alias for mods that already use it (the mod itself is TyFMCGFX)
    static void* s_hGame; s_hGame = hGame;
    if (aml->GetSym(hGame, "_Z11RenderSceneb")) { HOOKSYM(RenderScene, hGame, "_Z11RenderSceneb"); }   // always: also the gameplay detection
    else PS_FileLog("RenderScene not found - effects / menu button are shown everywhere (no gameplay detection)");
    g_sceneHooked = aml->GetSym(hGame, "_Z11RenderSceneb") != 0;
    SetupBufferHooks();
    // 1.6.25: no ped-shadow hooks: CJ / peds keep Rockstar's own shadow untouched (the hooks made it flicker in Advanced mode)
    if (Scene_Init([](const char* n) -> void* { return (void*)aml->GetSym(s_hGame, n); }))
    {
        if (aml->GetSym(hGame, "_Z25RQ_Command_rqTargetSelectRPc")) HOOKSYM(RQ_Command_rqTargetSelect, hGame, "_Z25RQ_Command_rqTargetSelectRPc");
        PS_FileLog("scene: render-queue symbols found, RenderScene %s, rqTargetSelect %s", aml->GetSym(hGame, "_Z11RenderSceneb") ? "hooked" : "MISSING",
                   aml->GetSym(hGame, "_Z25RQ_Command_rqTargetSelectRPc") ? "hooked" : "MISSING");
    }
    else PS_FileLog("%s", Scene_Stats().note);
    HOOKSYM(RQ_Command_rqDrawIndexed, hGame, "_Z24RQ_Command_rqDrawIndexedRPc");   // always (1.4.5): free while not capturing, lets Medium/High switch shadows on live even after a launch on Low
    if (g_cfg.worldPatch)
    {
        HOOKSYM(ES2Shader_Build,          hGame, "_ZN9ES2Shader5BuildEPKcS1_");        // installed before the source hook: nothing patched may reach the game untested
        HOOKSYM(RQShader_BuildSource,     hGame, "_ZN8RQShader11BuildSourceEjPPKcS2_");
        HOOKSYM(RQ_Command_rqSelectShader, hGame, "_Z25RQ_Command_rqSelectShaderRPc");
        HOOKSYM(RQ_Command_rqDeleteShader, hGame, "_Z25RQ_Command_rqDeleteShaderRPc");
    }
    {   // 1.6.5 [Wind]
        static void* s_hW; s_hW = hGame;
        pswind::Cfg wc; wc.on = g_cfg.windOn; wc.intensity = g_cfg.windIntensity; wc.speed = g_cfg.windSpeed; wc.rainBoost = g_cfg.windRainBoost;
        wc.trees = g_cfg.windTrees; wc.plants = g_cfg.windPlants; wc.flex = g_cfg.windFlex; wc.debug = g_cfg.windDebug || g_cfg.logVerbose;
        const bool sym = pswind::Init([](const char* n) -> void* { return (void*)aml->GetSym(s_hW, n); }, wc);
        PS_FileLog("wind: symbols %s (%s)", sym ? "ok" : "MISSING", pswind::S().note);
        {   // 1.6.8: model names from the IDE loader (must be hooked before the game loads its data - OnModLoad is early enough)
            const char* kLo = "_ZN11CFileLoader10LoadObjectEPKc"; const char* kLt = "_ZN11CFileLoader14LoadTimeObjectEPKc";
            int ide = 0;
            if (aml->GetSym(hGame, kLo)) { HOOKSYM(CFileLoader_LoadObject, hGame, kLo); ++ide; }
            if (aml->GetSym(hGame, kLt)) { HOOKSYM(CFileLoader_LoadTimeObject, hGame, kLt); ++ide; }
            PS_FileLog("wind: model names from the IDE loader %s (%d/2 hooked), key fallback %d keys", ide ? "ON" : "MISSING", ide, (int)pswind::G().keyKind.size());
        }
        const char* kEval = "_ZN9EmuShader19EvaluateRenderFlagsEv";
        const char* kCB[4] = { "_ZN23CCustomBuildingPipeline18CustomPipeRenderCBEP10RwResEntryPvhj", "_ZN25CCustomBuildingDNPipeline18CustomPipeRenderCBEP10RwResEntryPvhj",
                               "_Z32_rxOpenGLDefaultAllInOneRenderCBP10RwResEntryPvhj", "_Z30_rpMatFXOpenGLAllInOneRenderCBP10RwResEntryPvhj" };
        int cbs = 0;
        if (sym && g_cfg.worldPatch && aml->GetSym(hGame, kEval))
        {
            if (aml->HasMod("net.windshader.mobile") || aml->HasMod("WindShader")) PS_FileLog("wind: another wind mod is loaded - both change the same shader flags, remove one of them");
            HOOKSYM(EmuShader_EvaluateRenderFlags, hGame, kEval);
            if (aml->GetSym(hGame, kCB[0])) { HOOKSYM(CustomBuildingRenderCB, hGame, kCB[0]); ++cbs; }
            if (aml->GetSym(hGame, kCB[1])) { HOOKSYM(CustomBuildingDNRenderCB, hGame, kCB[1]); ++cbs; }
            if (aml->GetSym(hGame, kCB[2])) { HOOKSYM(DefaultAllInOneRenderCB, hGame, kCB[2]); ++cbs; }
            if (aml->GetSym(hGame, kCB[3])) { HOOKSYM(MatFXAllInOneRenderCB, hGame, kCB[3]); ++cbs; }
            pswind::S().hooked = cbs > 0;
        }
        PS_FileLog("wind: %s - EvaluateRenderFlags %p, %d/4 render callbacks hooked (%p %p %p %p)",
                   pswind::S().hooked ? (g_cfg.windOn ? "ON" : "hooked, Enabled = 0") : "OFF (symbols missing or WorldShaderPatches = 0)",
                   (void*)aml->GetSym(hGame, kEval), cbs, (void*)aml->GetSym(hGame, kCB[0]), (void*)aml->GetSym(hGame, kCB[1]), (void*)aml->GetSym(hGame, kCB[2]), (void*)aml->GetSym(hGame, kCB[3]));
    }
    LogHooks(hGame);
    SetupSAUtils();
    logger->Info("TyFMCGFX " PS_VERSION " loaded (%d-bit). Config: %s", PS_BITS, g_iniPath);
}
