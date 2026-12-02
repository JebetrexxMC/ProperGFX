#pragma once
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <mutex>
#ifdef __ANDROID__
#include <android/log.h>
#endif
// TyFMCGFX run log: <files>/TyFMCGFX/tyfmcgfx_log.txt (set once by main.cpp through PS_LogOpen).
// 1.6.5: every line carries the wall clock "[HH:MM:SS]" (like the Real Shadow Sun log does), so the order of events while the game
// runs can be followed: configuration, hook installation (with addresses), every shader the mod changed, the GPU limits, the shadow
// map statistics every few seconds, the sun direction, depth of field focus, wind and clouds. Every line is also sent to logcat.
// The file is never deleted silently any more: when it grows past PS_LOG_MAX_BYTES it is moved to tyfmcgfx_log_prev.txt.
#define PS_LOG_MAX_BYTES (512 * 1024)
inline char* PS_LogFilePath() { static char p[640] = ""; return p; }   // one buffer for the whole .so
inline int&  PS_LogLines()    { static int n = 0; return n; }
// 1.6.6: the last lines are also kept in memory, so the mod menu (Status > Live log) and the on-screen status can show them on the
// phone without opening the file. The newest periodic wind / clouds / shadows / sun / DoF status lines are kept in their own slots.
enum { PS_LOGSLOT_WIND, PS_LOGSLOT_CLOUDS, PS_LOGSLOT_SHADOWS, PS_LOGSLOT_SUN, PS_LOGSLOT_DOF, PS_LOGSLOT_COUNT };
#define PS_LOGMEM_LINES 120
struct PSLogMem
{
    std::mutex mx;
    char ring[PS_LOGMEM_LINES][256];
    int  head = 0, count = 0;
    char slot[PS_LOGSLOT_COUNT][512];
    unsigned gen = 0;
    PSLogMem() { memset(ring, 0, sizeof(ring)); memset(slot, 0, sizeof(slot)); }
};
inline PSLogMem& PS_LogMem() { static PSLogMem m; return m; }
static inline int PS_LogSlotOf(const char* line)
{
    if (!strncmp(line, "wind: hooked=", 13))   return PS_LOGSLOT_WIND;
    if (!strncmp(line, "clouds: hooked=", 15)) return PS_LOGSLOT_CLOUDS;
    if (!strncmp(line, "shadows: on=", 12))    return PS_LOGSLOT_SHADOWS;
    if (!strncmp(line, "sun: ", 5))            return PS_LOGSLOT_SUN;
    if (!strncmp(line, "dof: enabled=", 13))   return PS_LOGSLOT_DOF;
    return -1;
}
static inline void PS_LogWriteRaw(const char* line)
{
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "TyFMCGFX", "%s", line);
#endif
    time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt);
    char stamp[16]; snprintf(stamp, sizeof(stamp), "[%02d:%02d:%02d]", lt.tm_hour, lt.tm_min, lt.tm_sec);
    {   // in-memory copy first: works even when no folder is writable
        PSLogMem& m = PS_LogMem(); std::lock_guard<std::mutex> l(m.mx);
        snprintf(m.ring[m.head], sizeof(m.ring[0]), "%s %s", stamp, line);
        m.head = (m.head + 1) % PS_LOGMEM_LINES; if (m.count < PS_LOGMEM_LINES) ++m.count;
        int sl = PS_LogSlotOf(line); if (sl >= 0) snprintf(m.slot[sl], sizeof(m.slot[0]), "%s %s", stamp, line);
        ++m.gen;
    }
    char* path = PS_LogFilePath(); if (!path[0]) return;
    FILE* f = fopen(path, "ab"); if (!f) return;
    fprintf(f, "%s %s\n", stamp, line);
    fclose(f);
    ++PS_LogLines();
}
static inline void PS_FileLog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static inline void PS_FileLog(const char* fmt, ...)
{
    char buf[2048];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    PS_LogWriteRaw(buf);
}
// Opens (creates) the log in `dir`. If that folder can not be written (scoped storage, FLA "Android_unprotected" layouts), the
// fallbacks are tried in order; the chosen path is printed to logcat. Returns the path that works ("" = none).
static inline const char* PS_LogOpen(const char* dir, const char* const* fallbacks, int nFallbacks)
{
    char* path = PS_LogFilePath();
    auto tryDir = [&](const char* d) -> bool {
        if (!d || !d[0]) return false;
        mkdir(d, 0777);
        char p[640]; snprintf(p, sizeof(p), "%s/tyfmcgfx_log.txt", d);
        struct stat st; if (stat(p, &st) == 0 && st.st_size > PS_LOG_MAX_BYTES)
        { char prev[660]; snprintf(prev, sizeof(prev), "%s/tyfmcgfx_log_prev.txt", d); remove(prev); rename(p, prev); }
        FILE* f = fopen(p, "ab"); if (!f) return false;
        fclose(f); snprintf(path, 640, "%s", p); return true;
    };
    bool ok = tryDir(dir);
    for (int i = 0; !ok && i < nFallbacks; ++i) ok = tryDir(fallbacks[i]);
    if (!ok) path[0] = 0;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "TyFMCGFX", "log file: %s", ok ? path : "(none - no writable folder)");
#endif
    return path;
}
static inline void PS_Log(const char* fmt, ...)
{
    char buf[512];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "TyFMCGFX", "%s", buf);
#else
    fprintf(stderr, "[TyFMCGFX] %s\n", buf);
#endif
}
