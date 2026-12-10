#pragma once
// 1.6.25: live timecyc.dat / colorcycle.dat.
// The game reads files/data/timecyc.dat and data/colorcycle.dat once, at start-up. While you tune your own (customised) copies
// the mod watches both files and applies every change without a restart:
//  * timecyc.dat: the changed values are written into the game's own CTimeCycle tables (m_nAmbientRed ... m_nDirectionalMult),
//    so the sky, ambient, fog, far clip, water, clouds, post-fx colours and shadow strength follow the edit live. Each column is
//    first checked against the game's memory: the mod compares the file as it was at start-up with the table in memory and works
//    out the layout (hour/weather order), the element type and the scale (x1, x2, x10, x100). A column that does not match
//    (other game build, a timecyc editor already changed it, a different file was loaded) is never written.
//  * colorcycle.dat (or colorcyc.dat): the game's colour grading table (3 x 4 matrix per hour and weather, the format SkyGfx
//    documents). The game keeps its start-up copy, so the mod applies the difference "edited file vs. start-up file" as a colour
//    correction in its final post-process pass (identity = nothing is done until you change the file).
// After a game restart the game loads the edited files itself and the correction returns to identity.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <sys/stat.h>
#include <stdint.h>

namespace pstcl
{
static const int kW = 23, kMaxH = 24, kMaxCells = kW * kMaxH, kCols = 52, kCcCols = 12;
// time slots: stock 8 (0 5 6 7 12 19 20 22) or 24 with GTASA Timecyc24 (net.rusjj.timecyc24: timecyc_24h.dat / colorcycle_24h.dat)
inline const int* Slots(int nH) { static const int s8[9] = { 0, 300, 360, 420, 720, 1140, 1200, 1320, 1440 }; static int s24[25]; if (!s24[24]) for (int i = 0; i <= 24; ++i) s24[i] = i * 60; return nH == 24 ? s24 : s8; }
inline void SlotOf(int nH, int minutes, int& i, int& i2, float& f)
{
    const int* k = Slots(nH);
    if (minutes < 0) minutes = 0; if (minutes > 1439) minutes = 1439;
    i = 0; while (i < nH - 1 && minutes >= k[i + 1]) ++i;
    f = (float)(minutes - k[i]) / (float)(k[i + 1] - k[i]); i2 = (i + 1) % nH;
}

// ---------------------------------------------------------------- generic loader (CFileLoader::LoadLine-like)
// every non-empty line that does not start with '/' is one row (weather-major, 8 hours each), like the game: a short or
// broken row still uses up its slot. NAN = value missing in that row.
inline int LoadRows(const char* path, float* out, int cols, int maxRows)
{
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    for (int i = 0; i < cols * maxRows; ++i) out[i] = NAN;
    char line[4096]; int n = 0;
    while (n < maxRows && fgets(line, sizeof(line), f))
    {
        for (char* q = line; *q; ++q) if (*q == ',' || *q == '\t' || *q == '\r' || *q == '\n') *q = ' ';
        char* p = line; while (*p == ' ') ++p;
        if (!*p || *p == '/' || *p == ';' || *p == '#') continue;
        if (!(isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.')) continue;   // section titles (e.g. EXTRACOLOURS text)
        float* row = out + n * cols; int c = 0; char* e = p;
        while (c < cols)
        {
            while (*e == ' ') ++e;
            if (!*e) break;
            char* q = nullptr; float x = strtof(e, &q);
            if (q == e) break;
            row[c++] = x; e = q;
        }
        ++n;
    }
    fclose(f);
    return n;
}

struct FileStamp { long long mtime = 0; long long size = -1; bool exists = false; };
inline FileStamp Stamp(const char* path)
{
    FileStamp s; struct stat st;
    if (stat(path, &st) == 0) { s.exists = true; s.size = (long long)st.st_size; s.mtime = (long long)st.st_mtime * 1000000000LL + (long long)st.st_mtim.tv_nsec; }
    return s;
}
inline bool Same(const FileStamp& a, const FileStamp& b) { return a.exists == b.exists && a.size == b.size && a.mtime == b.mtime; }

// ---------------------------------------------------------------- timecyc columns -> game tables
struct Col { const char* sym; int col; };
static const Col kTcCols[] = {
    { "m_nAmbientRed", 0 }, { "m_nAmbientGreen", 1 }, { "m_nAmbientBlue", 2 },
    { "m_nAmbientRed_Obj", 3 }, { "m_nAmbientGreen_Obj", 4 }, { "m_nAmbientBlue_Obj", 5 },
    { "m_nSkyTopRed", 9 }, { "m_nSkyTopGreen", 10 }, { "m_nSkyTopBlue", 11 },
    { "m_nSkyBottomRed", 12 }, { "m_nSkyBottomGreen", 13 }, { "m_nSkyBottomBlue", 14 },
    { "m_nSunCoreRed", 15 }, { "m_nSunCoreGreen", 16 }, { "m_nSunCoreBlue", 17 },
    { "m_nSunCoronaRed", 18 }, { "m_nSunCoronaGreen", 19 }, { "m_nSunCoronaBlue", 20 },
    { "m_fSunSize", 21 }, { "m_fSpriteSize", 22 }, { "m_fSpriteBrightness", 23 },
    { "m_nShadowStrength", 24 }, { "m_nLightShadowStrength", 25 }, { "m_nPoleShadowStrength", 26 },
    { "m_fFarClip", 27 }, { "m_fFogStart", 28 }, { "m_fLightsOnGroundBrightness", 29 },
    { "m_nLowCloudsRed", 30 }, { "m_nLowCloudsGreen", 31 }, { "m_nLowCloudsBlue", 32 },
    { "m_nFluffyCloudsBottomRed", 33 }, { "m_nFluffyCloudsBottomGreen", 34 }, { "m_nFluffyCloudsBottomBlue", 35 },
    { "m_fWaterRed", 36 }, { "m_fWaterGreen", 37 }, { "m_fWaterBlue", 38 }, { "m_fWaterAlpha", 39 },
    { "m_fPostFx1Alpha", 40 }, { "m_fPostFx1Red", 41 }, { "m_fPostFx1Green", 42 }, { "m_fPostFx1Blue", 43 },
    { "m_fPostFx2Alpha", 44 }, { "m_fPostFx2Red", 45 }, { "m_fPostFx2Green", 46 }, { "m_fPostFx2Blue", 47 },
    { "m_fCloudAlpha", 48 }, { "m_nHighLightMinIntensity", 49 }, { "m_nWaterFogAlpha", 50 }, { "m_nDirectionalMult", 51 },
};
static const int kNumTc = (int)(sizeof(kTcCols) / sizeof(kTcCols[0]));

enum EType { T_U8 = 0, T_I8, T_I16, T_U16, T_F32, T_NUM };
static const int kTypeSize[T_NUM] = { 1, 1, 2, 2, 4 };
struct Bind { uint8_t* base = nullptr; size_t gap = 0; int type = -1; float scale = 1.f; bool hourMajor = true; bool ok = false; };

inline double ReadAs(const uint8_t* b, int t, int i)
{
    switch (t)
    {
    case T_U8: return b[i];
    case T_I8: return (int8_t)b[i];
    case T_I16: { int16_t v; memcpy(&v, b + i * 2, 2); return v; }
    case T_U16: { uint16_t v; memcpy(&v, b + i * 2, 2); return v; }
    default: { float v; memcpy(&v, b + i * 4, 4); return v; }
    }
}
inline double Conv(double x, int t, float scale)
{
    double v = x * scale;
    if (t == T_F32) return v;
    v = (scale == 1.f) ? (double)(long long)v : floor(v + 0.5);   // the game: plain (int) cast, scaled values +0.5
    double lo = 0, hi = 255;
    if (t == T_I8) { lo = -128; hi = 127; } else if (t == T_I16) { lo = -32768; hi = 32767; } else if (t == T_U16) { lo = 0; hi = 65535; }
    if (t == T_U8 && v < 0) v = (double)(uint8_t)(int)v;          // wraps like the game's uint8 cast
    return v < lo ? lo : (v > hi ? hi : v);
}
inline void WriteAs(uint8_t* b, int t, int i, double v)
{
    switch (t)
    {
    case T_U8: b[i] = (uint8_t)(int)v; break;
    case T_I8: b[i] = (uint8_t)(int8_t)(int)v; break;
    case T_I16: { int16_t x = (int16_t)(int)v; memcpy(b + i * 2, &x, 2); } break;
    case T_U16: { uint16_t x = (uint16_t)(int)v; memcpy(b + i * 2, &x, 2); } break;
    default: { float x = (float)v; memcpy(b + i * 4, &x, 4); } break;
    }
}
inline int Cell(bool hourMajor, int nH, int h, int w) { return hourMajor ? h * kW + w : w * nH + h; }

// works out type / scale / layout from the start-up file and the game's table. true = this column can be written safely.
inline bool Calibrate(Bind& b, const float* rows, int col, int nH)
{
    static const float kScales[] = { 1.f, 2.f, 10.f, 100.f, 0.5f };
    int bestHits = -1; Bind best = b;
    for (int t = 0; t < T_NUM; ++t)
    {
        const int cells = kW * nH;
        if (b.gap && (size_t)(cells * kTypeSize[t]) > b.gap) continue;     // the table would overlap the next one
        if (!b.gap && kTypeSize[t] > 1) continue;                            // unknown size: only byte tables
        for (float sc : kScales) for (int hm = 0; hm < 2; ++hm)
        {
            int hits = 0, valid = 0, nonzero = 0;
            for (int w = 0; w < kW; ++w) for (int h = 0; h < nH; ++h)
            {
                const float x = rows[(w * nH + h) * kCols + col];
                if (std::isnan(x)) continue;
                ++valid;
                const double e = Conv(x, t, sc), m = ReadAs(b.base, t, Cell(hm != 0, nH, h, w));
                if (e != 0.0) ++nonzero;
                if (fabs(e - m) <= (t == T_F32 ? 0.01 * (fabs(e) + 1.0) : 1.0)) ++hits;
            }
            if (valid < cells * 9 / 10) return false;                       // file too short / broken: never write
            if (hits >= valid * 97 / 100 && hits > bestHits && (nonzero > 0 || bestHits < 0))
            { bestHits = hits; best = b; best.type = t; best.scale = sc; best.hourMajor = hm != 0; best.ok = true; }
        }
        if (bestHits >= 0) break;                                            // smallest matching type wins
    }
    b = best;
    return b.ok;
}

// ---------------------------------------------------------------- colorcycle: affine colour matrix helpers
struct Aff { float m[12]; };   // rows r,g,b: (x, y, z, add)
inline Aff Identity() { Aff a; const float id[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 }; memcpy(a.m, id, sizeof(id)); return a; }
inline bool Invert(const Aff& a, Aff& o)
{
    const float* m = a.m;
    const float A = m[0], B = m[1], C = m[2], D = m[4], E = m[5], F = m[6], G = m[8], H = m[9], I = m[10];
    const float det = A * (E * I - F * H) - B * (D * I - F * G) + C * (D * H - E * G);
    if (!std::isfinite(det) || fabsf(det) < 1e-4f) return false;
    const float k = 1.f / det;
    float r[9] = { (E * I - F * H) * k, (C * H - B * I) * k, (B * F - C * E) * k,
                   (F * G - D * I) * k, (A * I - C * G) * k, (C * D - A * F) * k,
                   (D * H - E * G) * k, (B * G - A * H) * k, (A * E - B * D) * k };
    const float t[3] = { m[3], m[7], m[11] };
    for (int i = 0; i < 3; ++i)
    {
        o.m[i * 4 + 0] = r[i * 3 + 0]; o.m[i * 4 + 1] = r[i * 3 + 1]; o.m[i * 4 + 2] = r[i * 3 + 2];
        o.m[i * 4 + 3] = -(r[i * 3 + 0] * t[0] + r[i * 3 + 1] * t[1] + r[i * 3 + 2] * t[2]);
    }
    return true;
}
inline Aff Mul(const Aff& a, const Aff& b)   // a(b(x))
{
    Aff o;
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j) o.m[i * 4 + j] = a.m[i * 4 + 0] * b.m[0 * 4 + j] + a.m[i * 4 + 1] * b.m[1 * 4 + j] + a.m[i * 4 + 2] * b.m[2 * 4 + j];
        o.m[i * 4 + 3] = a.m[i * 4 + 0] * b.m[3] + a.m[i * 4 + 1] * b.m[7] + a.m[i * 4 + 2] * b.m[11] + a.m[i * 4 + 3];
    }
    return o;
}
inline bool NearIdentity(const Aff& a) { const Aff id = Identity(); for (int i = 0; i < 12; ++i) if (fabsf(a.m[i] - id.m[i]) > 0.002f) return false; return true; }

// time-cycle interpolation (hours 0 5 6 7 12 19 20 22, two weathers) of a 12-float row table
inline Aff EvalCc(const float* rows, int nH, int minutes, int wo, int wn, float ip)
{
    if (wo < 0 || wo >= kW) wo = 0; if (wn < 0 || wn >= kW) wn = wo;
    if (!(ip >= 0.f)) ip = 0.f; if (ip > 1.f) ip = 1.f;
    int i, i2; float f; SlotOf(nH, minutes, i, i2, f);
    Aff o; const Aff id = Identity();
    for (int k = 0; k < 12; ++k)
    {
        auto v = [&](int h, int w) { const float x = rows[(w * nH + h) * kCcCols + k]; return std::isnan(x) ? id.m[k] : x; };
        const float a = v(i, wo) + (v(i2, wo) - v(i, wo)) * f, b = v(i, wn) + (v(i2, wn) - v(i, wn)) * f;
        o.m[k] = a + (b - a) * ip;
    }
    return o;
}

// ---------------------------------------------------------------- colorcycle -> the game's grade tables (mobile: CTimeCycle::m_vRed/Green/BlueGrade, RQVector = 4 floats)
struct GradeBind { float* base[3] = { nullptr, nullptr, nullptr }; bool ok[12] = {}; float scale[12]; bool adj[12]; bool hourMajor = true; int bound = 0; };
inline float CcExpected(const float* row, int k, float sc, bool adj)
{
    float x = row[k];
    if (adj && (k & 3) == 3) { const int g = k & ~3; const float sum = row[g] + row[g + 1] + row[g + 2]; if (sum > 1.7f) x -= (sum - 1.7f) * 0.13f; }   // SkyGfx / mobile loader rule
    return x * sc;
}
inline void CalibrateGrade(GradeBind& gb, const float* rows, int nH)
{
    static const float kSc[] = { 1.f, 1.f / 1.5f, 1.5f };
    gb.bound = 0;
    if (!gb.base[0] || !gb.base[1] || !gb.base[2]) return;
    int bestHm = -1, bestTotal = -1;
    for (int hm = 0; hm < 2; ++hm)
    {   // pick the layout with the most matching components
        int total = 0;
        for (int k = 0; k < 12; ++k) for (float sc : kSc) for (int ad = 0; ad < 2; ++ad)
        {
            int hits = 0, valid = 0;
            for (int w = 0; w < kW; ++w) for (int h = 0; h < nH; ++h)
            {
                const float* row = rows + (w * nH + h) * kCcCols; if (std::isnan(row[k])) continue; ++valid;
                const float m = gb.base[k >> 2][Cell(hm != 0, nH, h, w) * 4 + (k & 3)];
                if (fabsf(m - CcExpected(row, k, sc, ad != 0)) <= 0.003f + 0.002f * fabsf(m)) ++hits;
            }
            if (valid && hits >= valid * 97 / 100) { ++total; goto nextk; }
        }
        nextk:;
        if (total > bestTotal) { bestTotal = total; bestHm = hm; }
    }
    gb.hourMajor = bestHm != 0;
    for (int k = 0; k < 12; ++k)
    {
        gb.ok[k] = false;
        for (float sc : kSc) { for (int ad = 0; ad < 2 && !gb.ok[k]; ++ad)
        {
            int hits = 0, valid = 0;
            for (int w = 0; w < kW; ++w) for (int h = 0; h < nH; ++h)
            {
                const float* row = rows + (w * nH + h) * kCcCols; if (std::isnan(row[k])) continue; ++valid;
                const float m = gb.base[k >> 2][Cell(gb.hourMajor, nH, h, w) * 4 + (k & 3)];
                if (fabsf(m - CcExpected(row, k, sc, ad != 0)) <= 0.003f + 0.002f * fabsf(m)) ++hits;
            }
            if (valid >= kW * nH * 9 / 10 && hits >= valid * 97 / 100) { gb.ok[k] = true; gb.scale[k] = sc; gb.adj[k] = ad != 0; }
        } if (gb.ok[k]) break; }
        if (gb.ok[k]) ++gb.bound;
    }
}

// ---------------------------------------------------------------- state
struct Live
{
    int   nH = 8; bool tc24 = false;
    char tcPath[600] = "", ccPath[600] = "";
    FileStamp tcStamp, ccStamp;
    bool started = false;
    float tcRows[kMaxCells * kCols];       // file as last applied (start-up copy first)
    bool  tcHave = false;
    Bind  bind[kNumTc];
    int   bound = 0, writesTotal = 0, reloads = 0;
    GradeBind grade;
    float ccStart[kMaxCells * kCcCols], ccCur[kMaxCells * kCcCols];
    bool  ccHaveStart = false, ccChanged = false;
    float ccOut[12]; bool ccActive = false;
    int   pollCountdown = 0;
};

typedef uintptr_t (*SymFn)(const char* sym);

// tc24: GTASA Timecyc24 is installed - its own tables (exported as CTimeCycle__<name>) and the *_24h.dat files are used
inline void Init(Live& L, const char* filesDir, SymFn sym, bool tc24)
{
    L.tc24 = tc24; L.nH = tc24 ? 24 : 8;
    snprintf(L.tcPath, sizeof(L.tcPath), "%s/data/%s", filesDir, tc24 ? "timecyc_24h.dat" : "timecyc.dat");
    snprintf(L.ccPath, sizeof(L.ccPath), "%s/data/%s", filesDir, tc24 ? "colorcycle_24h.dat" : "colorcycle.dat");
    if (!tc24) { struct stat st; if (stat(L.ccPath, &st) != 0) { char alt[600]; snprintf(alt, sizeof(alt), "%s/data/colorcyc.dat", filesDir); if (stat(alt, &st) == 0) snprintf(L.ccPath, sizeof(L.ccPath), "%s", alt); } }
    auto name = [&](char* m, size_t n, const char* field) { if (tc24) snprintf(m, n, "CTimeCycle__%s", field); else snprintf(m, n, "_ZN10CTimeCycle%d%sE", (int)strlen(field), field); };
    uintptr_t addr[kNumTc];
    for (int i = 0; i < kNumTc; ++i)
    {
        char m[96]; name(m, sizeof(m), kTcCols[i].sym);
        addr[i] = sym ? sym(m) : 0; L.bind[i] = Bind(); L.bind[i].base = (uint8_t*)addr[i];
    }
    const char* g[3] = { "m_vRedGrade", "m_vGreenGrade", "m_vBlueGrade" };
    for (int k = 0; k < 3; ++k) { char m[96]; name(m, sizeof(m), g[k]); L.grade.base[k] = sym ? (float*)sym(m) : nullptr; }
    for (int i = 0; i < kNumTc; ++i)
    {   // distance to the next known table above this one = the most this table can span
        if (!addr[i]) continue;
        uintptr_t next = 0;
        for (int j = 0; j < kNumTc; ++j) if (addr[j] > addr[i] && (!next || addr[j] < next)) next = addr[j];
        for (int k = 0; k < 3; ++k) { const uintptr_t a = (uintptr_t)L.grade.base[k]; if (a > addr[i] && (!next || a < next)) next = a; }
        L.bind[i].gap = next ? (size_t)(next - addr[i]) : 0;
    }
}

// true once the game has filled its time cycle (shadow strength table not all zero)
inline bool GameLoaded(const Live& L)
{
    for (int i = 0; i < kNumTc; ++i) if (kTcCols[i].col == 24 && L.bind[i].base) { for (int k = 0; k < kW * L.nH; ++k) if (L.bind[i].base[k]) return true; return false; }
    return false;
}
inline const uint8_t* ShadowTable(const Live& L, const char* field) { for (int i = 0; i < kNumTc; ++i) if (!strcmp(kTcCols[i].sym, field)) return L.bind[i].base; return nullptr; }

inline void Start(Live& L, void (*lg)(const char*, ...))
{
    L.started = true;
    const int cells = kW * L.nH;
    L.tcStamp = Stamp(L.tcPath); L.ccStamp = Stamp(L.ccPath);
    L.tcHave = LoadRows(L.tcPath, L.tcRows, kCols, cells) >= cells * 9 / 10;
    L.bound = 0;
    if (L.tcHave)
        for (int i = 0; i < kNumTc; ++i) if (L.bind[i].base && Calibrate(L.bind[i], L.tcRows, kTcCols[i].col, L.nH)) ++L.bound;
    if (lg) lg("timecyc live: %s %s (%d hours%s), %d/%d columns matched the game's tables (only those are written)", L.tcPath, L.tcHave ? "read" : "not found", L.nH, L.tc24 ? ", Timecyc24" : "", L.bound, kNumTc);
    L.ccHaveStart = LoadRows(L.ccPath, L.ccStart, kCcCols, cells) > 0;
    if (L.ccHaveStart) { memcpy(L.ccCur, L.ccStart, sizeof(L.ccStart)); CalibrateGrade(L.grade, L.ccStart, L.nH); }
    if (lg) lg("colorcycle live: %s %s, %d/12 grade components matched the game's tables%s", L.ccPath, L.ccHaveStart ? "read" : "not found", L.grade.bound,
               L.grade.bound == 12 ? " (edits are written to the game)" : (L.ccHaveStart ? " (edits are applied as a post-process correction)" : ""));
}

// returns a bitmask: 1 = timecyc changed (re-read your own tables), 2 = colorcycle changed
inline int Poll(Live& L, void (*lg)(const char*, ...))
{
    if (!L.started) return 0;
    if (--L.pollCountdown > 0) return 0;
    L.pollCountdown = 45;                                           // ~0.75 s at 60 fps: a stat() of two files
    const int nH = L.nH, cells = kW * nH;
    int changed = 0;
    const FileStamp ts = Stamp(L.tcPath);
    if (!Same(ts, L.tcStamp))
    {
        L.tcStamp = ts;
        static float rows[kMaxCells * kCols];
        if (LoadRows(L.tcPath, rows, kCols, cells) >= cells * 9 / 10)
        {
            int writes = 0;
            if (L.tcHave)
                for (int i = 0; i < kNumTc; ++i)
                {
                    const Bind& b = L.bind[i]; if (!b.ok) continue;
                    const int col = kTcCols[i].col;
                    for (int w = 0; w < kW; ++w) for (int h = 0; h < nH; ++h)
                    {
                        const float x = rows[(w * nH + h) * kCols + col], o = L.tcRows[(w * nH + h) * kCols + col];
                        if (std::isnan(x) || (!std::isnan(o) && x == o)) continue;
                        WriteAs(b.base, b.type, Cell(b.hourMajor, nH, h, w), Conv(x, b.type, b.scale)); ++writes;
                    }
                }
            memcpy(L.tcRows, rows, sizeof(float) * cells * kCols); L.tcHave = true;
            L.writesTotal += writes; ++L.reloads; changed |= 1;
            if (lg) lg("timecyc live: %s changed - %d value(s) written to the game (%d columns)", L.tcPath, writes, L.bound);
        }
        else if (lg) lg("timecyc live: %s changed but could not be read (still saving?) - kept the last values", L.tcPath);
    }
    const FileStamp cs = Stamp(L.ccPath);
    if (!Same(cs, L.ccStamp))
    {
        L.ccStamp = cs;
        static float rows[kMaxCells * kCcCols];
        const int n = LoadRows(L.ccPath, rows, kCcCols, cells);
        if (n > 0)
        {
            if (!L.ccHaveStart) { memcpy(L.ccStart, rows, sizeof(rows)); L.ccHaveStart = true; }   // appeared later: the game does not have it - start from it
            int writes = 0;
            if (L.grade.bound == 12)
            {   // straight into the game's grade tables
                for (int w = 0; w < kW; ++w) for (int h = 0; h < nH; ++h)
                {
                    const float* row = rows + (w * nH + h) * kCcCols; const float* old = L.ccCur + (w * nH + h) * kCcCols;
                    for (int k = 0; k < 12; ++k)
                    {
                        if (std::isnan(row[k])) continue;
                        bool same = true; for (int j = k & ~3; j < (k & ~3) + 4; ++j) if (!(row[j] == old[j])) same = false;   // alpha depends on the whole row
                        if (same) continue;
                        L.grade.base[k >> 2][Cell(L.grade.hourMajor, nH, h, w) * 4 + (k & 3)] = CcExpected(row, k, L.grade.scale[k], L.grade.adj[k]); ++writes;
                    }
                }
                memcpy(L.ccStart, rows, sizeof(float) * cells * kCcCols);   // the game now has the edit: no correction
            }
            memcpy(L.ccCur, rows, sizeof(float) * cells * kCcCols);
            L.ccChanged = memcmp(L.ccCur, L.ccStart, sizeof(float) * cells * kCcCols) != 0; changed |= 2;
            if (lg) lg("colorcycle live: %s changed (%d rows) - %s", L.ccPath, n, L.grade.bound == 12 ? "written to the game" : (L.ccChanged ? "post-process correction on" : "same as at start-up, correction off"));
            (void)writes;
        }
    }
    return changed;
}

// per frame: the colour correction for the current hour / weather (nullptr = off)
inline const float* ColorCorrection(Live& L, int minutes, int wo, int wn, float ip)
{
    L.ccActive = false;
    if (!L.ccHaveStart || !L.ccChanged) return nullptr;
    const Aff a = EvalCc(L.ccStart, L.nH, minutes, wo, wn, ip), b = EvalCc(L.ccCur, L.nH, minutes, wo, wn, ip);
    Aff inv; if (!Invert(a, inv)) return nullptr;
    const Aff c = Mul(b, inv);
    if (NearIdentity(c)) return nullptr;
    for (int i = 0; i < 12; ++i) { float v = c.m[i]; if (!std::isfinite(v)) return nullptr; L.ccOut[i] = v < -4.f ? -4.f : (v > 4.f ? 4.f : v); }
    L.ccActive = true;
    return L.ccOut;
}
} // namespace pstcl
