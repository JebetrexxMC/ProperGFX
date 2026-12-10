#pragma once
// 1.6.25: shadow strength + night adaptation from the user's own timecyc.dat
//   (SD card: Android/data/com.rockstargames.gtasa/files/data/timecyc.dat).
// The file is the PC-format time cycle: 23 weathers x 8 time slots (0:00 5:00 6:00 7:00 12:00 19:00 20:00 22:00), lines starting
// with '/' are comments. Columns used here: 0-2 Amb RGB, 3-5 AmbObj RGB and 24 'Shdw' (shadow strength 0..255).
// When the file is missing / unreadable the game's own tables in memory are used (CTimeCycle::m_nShadowStrength / m_nAmbient*).
// colorcycle.dat (the mobile colour-grading table) is applied by the game itself; it is only detected and logged here.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <sys/stat.h>

namespace pstc
{
static const int kW = 23, kH = 8;
struct Table
{
    bool  fileOk = false, colorcycle = false;
    int   rows = 0;
    float shdw[kH][kW];       // 0..255
    float amb[kH][kW];        // ambient luminance 0..255 (max of Amb and AmbObj)
    char  path[600] = "";
};

inline bool LoadFile(Table& t, const char* filesDir)
{
    t.fileOk = false; t.rows = 0;
    char cc[600]; snprintf(cc, sizeof(cc), "%s/data/colorcycle.dat", filesDir);
    struct stat st; t.colorcycle = stat(cc, &st) == 0;
    snprintf(t.path, sizeof(t.path), "%s/data/timecyc.dat", filesDir);
    FILE* f = fopen(t.path, "rb");
    if (!f) return false;
    char line[2048]; int n = 0;
    while (n < kW * kH && fgets(line, sizeof(line), f))
    {
        char* p = line; while (*p && isspace((unsigned char)*p)) ++p;
        if (!*p || *p == '/' || *p == ';' || *p == '#') continue;
        float v[40]; int c = 0; char* e = p;
        while (c < 40)
        {
            while (*e && (isspace((unsigned char)*e) || *e == ',')) ++e;
            if (!*e) break;
            char* q = nullptr; float x = strtof(e, &q);
            if (q == e) break;
            v[c++] = x; e = q;
        }
        if (c < 25) continue;                       // not a data row
        const int w = n / kH, h = n % kH;           // file order: weather block, then the 8 hours
        t.shdw[h][w] = v[24];
        const float a = 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
        const float ao = 0.2126f * v[3] + 0.7152f * v[4] + 0.0722f * v[5];
        t.amb[h][w] = a > ao ? a : ao;
        ++n;
    }
    fclose(f);
    t.rows = n;
    t.fileOk = n == kW * kH;
    return t.fileOk;
}

// game tables in memory ([hour][weather], unsigned char)
inline void FromMemory(Table& t, const unsigned char* shdw, const unsigned char* ar, const unsigned char* ag, const unsigned char* ab)
{
    for (int h = 0; h < kH; ++h) for (int w = 0; w < kW; ++w)
    {
        const int i = h * kW + w;
        t.shdw[h][w] = shdw ? (float)shdw[i] : 255.f;
        t.amb[h][w] = (ar && ag && ab) ? 0.2126f * ar[i] + 0.7152f * ag[i] + 0.0722f * ab[i] : -1.f;
    }
}

struct Result { bool valid = false; float mul = 1.f; float shdw = 0.f; float shdwMax = 0.f; float ambRel = 1.f; };

// minutes 0..1439, weathers 0..22, ip 0..1
inline Result Evaluate(const Table& t, int minutes, int wo, int wn, float ip)
{
    Result r;
    if (minutes < 0 || minutes >= 1440 || wo < 0 || wo >= kW || wn < 0 || wn >= kW || !std::isfinite(ip)) return r;
    if (ip < 0.f) ip = 0.f; if (ip > 1.f) ip = 1.f;
    static const int kSlot[9] = { 0, 300, 360, 420, 720, 1140, 1200, 1320, 1440 };
    int i = 0; while (i < 7 && minutes >= kSlot[i + 1]) ++i;
    const float f = (float)(minutes - kSlot[i]) / (float)(kSlot[i + 1] - kSlot[i]); const int i2 = (i + 1) & 7;
    auto lerp2 = [&](const float (&a)[kH][kW], int w) { return a[i][w] + (a[i2][w] - a[i][w]) * f; };
    const float so = lerp2(t.shdw, wo), sn = lerp2(t.shdw, wn), cur = so + (sn - so) * ip;
    float mx = 0.f; for (int h = 0; h < kH; ++h) for (int w = 0; w < kW; ++w) if (t.shdw[h][w] > mx) mx = t.shdw[h][w];
    if (mx <= 0.f) return r;
    float rel = cur / mx; if (rel > 1.f) rel = 1.f; if (rel < 0.08f) rel = 0.08f;   // follows the file: dark hours / storms give faint shadows
    // night / dusk adaptation: the shadow is scaled by how bright the ambient light is compared to the brightest hour of that weather,
    //   so the night shadow matches the dark scene instead of looking like the day shadow
    float ambRel = 1.f;
    if (t.amb[0][0] >= 0.f)
    {
        const float ao = lerp2(t.amb, wo), an = lerp2(t.amb, wn), ac = ao + (an - ao) * ip;
        float am = 1.f; for (int h = 0; h < kH; ++h) { if (t.amb[h][wo] > am) am = t.amb[h][wo]; if (t.amb[h][wn] > am) am = t.amb[h][wn]; }
        ambRel = ac / am; if (ambRel > 1.f) ambRel = 1.f; if (ambRel < 0.f) ambRel = 0.f;
    }
    r.valid = true; r.shdw = cur; r.shdwMax = mx; r.ambRel = ambRel;
    r.mul = rel * (0.45f + 0.55f * ambRel);
    return r;
}
} // namespace pstc
