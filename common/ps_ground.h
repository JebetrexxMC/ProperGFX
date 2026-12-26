// TyFMCGFX 1.6.30 - ground height grid from the game's own collision (both builds).
//
// RainReflection uses it as its mask: a pixel only becomes a wet mirror when its world height matches the ground the GAME
// reports at that spot (CWorld::FindGroundZFor3DCoord, buildings + objects only - never cars or peds). Before 1.6.30 the
// mask was "screen normal points up" plus fbm noise puddles, so car roofs, heads, roofs and stairs reflected too.
//
// Threads: GameTick() runs on the game thread (RenderScene hook, before the scene is drawn), Upload() on the GL thread
// (psor::Render). They share one small texel array under a mutex. The grid is world aligned and toroidal (cell -> slot =
// cell mod N), so walking / driving only re-queries the new edge cells, nearest cells first.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <atomic>
#include <mutex>
#include <GLES2/gl2.h>

namespace psground {

enum { N = 64 };                                   // 64 x 64 cells
static const float kCell = 2.5f;                   // m per cell -> 160 m square around the camera
static const int   kBudget = 72;                   // collision queries per game frame (nearest first)

typedef float (*FindGroundZFor3DCoord_t)(float x, float y, float z, bool* found, void** ent);

struct Slot { int cx = 0x7fffffff, cy = 0x7fffffff; float z = 0.f; uint8_t state = 0; uint32_t stamp = 0; };   // state 0 empty, 1 ground, 2 nothing

struct Grid
{
    FindGroundZFor3DCoord_t fn = nullptr;
    std::atomic<float> camX{0.f}, camY{0.f}, camZ{0.f};
    std::atomic<bool>  haveCam{false}, wanted{false};
    std::mutex m;
    Slot slots[N * N];
    uint8_t texels[N * N * 4];
    bool dirty = true;
    float baseZ = 0.f;                              // height encoded relative to this (set by the game thread)
    int centerX = 0, centerY = 0;
    uint32_t frame = 0;
    int order[N * N][2]; bool orderBuilt = false;   // spiral: offsets sorted by distance
    // stats
    std::atomic<int> queries{0}, valid{0};
    // GL side
    GLuint tex = 0; bool texFresh = false;
    float upBaseZ = 0.f; int upCX = 0, upCY = 0; bool upAny = false;
};
static Grid& G() { static Grid g; return g; }

static inline bool Available() { return G().fn != nullptr; }
static inline void Init(void* fn) { G().fn = (FindGroundZFor3DCoord_t)fn; }

// GL thread, every psor frame: where the camera is and whether anybody needs the grid this frame
static inline void SetCamera(const float cam[3], bool want)
{
    Grid& g = G();
    g.camX.store(cam[0], std::memory_order_relaxed); g.camY.store(cam[1], std::memory_order_relaxed); g.camZ.store(cam[2], std::memory_order_relaxed);
    g.haveCam.store(true, std::memory_order_relaxed); g.wanted.store(want, std::memory_order_relaxed);
}

static void BuildOrder(Grid& g)
{
    int k = 0;
    for (int y = -N / 2; y < N / 2; ++y) for (int x = -N / 2; x < N / 2; ++x) { g.order[k][0] = x; g.order[k][1] = y; ++k; }
    // insertion-free sort by squared distance (one time, 4096 entries)
    struct E { int x, y, d; };
    static E tmp[N * N];
    for (int i = 0; i < N * N; ++i) { tmp[i].x = g.order[i][0]; tmp[i].y = g.order[i][1]; tmp[i].d = tmp[i].x * tmp[i].x + tmp[i].y * tmp[i].y; }
    // simple shell sort
    for (int gap = N * N / 2; gap > 0; gap /= 2)
        for (int i = gap; i < N * N; ++i) { E t = tmp[i]; int j = i; for (; j >= gap && tmp[j - gap].d > t.d; j -= gap) tmp[j] = tmp[j - gap]; tmp[j] = t; }
    for (int i = 0; i < N * N; ++i) { g.order[i][0] = tmp[i].x; g.order[i][1] = tmp[i].y; }
    g.orderBuilt = true;
}

static inline int Wrap(int v) { int r = v % N; return r < 0 ? r + N : r; }

static void Encode(Grid& g, int slot)
{
    const Slot& s = g.slots[slot]; uint8_t* t = &g.texels[slot * 4];
    if (s.state != 1) { t[0] = t[1] = t[2] = t[3] = 0; return; }
    float h = (s.z - g.baseZ) / 256.f * 32768.f + 32768.f; if (h < 0.f) h = 0.f; if (h > 65535.f) h = 65535.f;
    const unsigned v = (unsigned)(h + 0.5f);
    t[0] = (uint8_t)(v >> 8); t[1] = (uint8_t)(v & 255); t[2] = 255; t[3] = 255;
}

// game thread (RenderScene hook, before RenderScene): a few collision queries, nearest cells first
static void GameTick()
{
    Grid& g = G();
    if (!g.fn || !g.haveCam.load(std::memory_order_relaxed) || !g.wanted.load(std::memory_order_relaxed)) return;
    if (!g.orderBuilt) BuildOrder(g);
    const float cx = g.camX.load(std::memory_order_relaxed), cy = g.camY.load(std::memory_order_relaxed), cz = g.camZ.load(std::memory_order_relaxed);
    if (!isfinite(cx) || !isfinite(cy) || !isfinite(cz) || fabsf(cx) > 1e5f || fabsf(cy) > 1e5f) return;
    std::lock_guard<std::mutex> lk(g.m);
    ++g.frame;
    g.centerX = (int)floorf(cx / kCell); g.centerY = (int)floorf(cy / kCell);
    // re-base the encoding when the camera height moved far (e.g. a plane) - every texel is re-encoded
    if (fabsf(cz - g.baseZ) > 96.f) { g.baseZ = floorf(cz); for (int i = 0; i < N * N; ++i) Encode(g, i); g.dirty = true; }
    int budget = kBudget, nValid = 0;
    const float startZ = cz + 4.f;                  // highest ground just above the camera: under a bridge the road, on it the deck
    for (int i = 0; i < N * N; ++i)
    {
        const int wx = g.centerX + g.order[i][0], wy = g.centerY + g.order[i][1];
        const int slot = Wrap(wy) * N + Wrap(wx);
        Slot& s = g.slots[slot];
        const uint32_t age = g.frame - s.stamp;
        const bool stale = s.cx != wx || s.cy != wy || s.state == 0;
        const bool retry = (s.state == 2 && age > 45) || age > 900;   // collision may stream in late / objects move
        if (!stale && s.state == 1) ++nValid;
        if ((stale || retry) && budget > 0)
        {
            --budget;
            // three probes in the cell, the LOWEST found wins: a lamp post or bench in the cell must not lift its ground
            const float px = (wx + 0.5f) * kCell, py = (wy + 0.5f) * kCell, o = kCell * 0.3f;
            const float P[3][2] = { { px, py }, { px - o, py + o }, { px + o, py - o } };
            float best = 1e9f; bool any = false;
            for (int k = 0; k < 3; ++k)
            {
                bool found = false; void* ent = nullptr;
                const float z = g.fn(P[k][0], P[k][1], startZ, &found, &ent);
                if (found && isfinite(z) && z < startZ + 0.5f && z > -200.f && z < best) { best = z; any = true; }
            }
            s.cx = wx; s.cy = wy; s.stamp = g.frame; s.state = any ? 1 : 2; s.z = any ? best : 0.f;
            Encode(g, slot); g.dirty = true;
            g.queries.fetch_add(3, std::memory_order_relaxed);
        }
        else if (stale && (s.cx != wx || s.cy != wy))
        {   // the slot now belongs to a new cell: blank it until it is queried
            s.cx = wx; s.cy = wy; s.state = 0; s.stamp = g.frame; Encode(g, slot); g.dirty = true;
        }
    }
    g.valid.store(nValid, std::memory_order_relaxed);
}

// GL thread: (re)upload the texels when they changed. out = (center cell x, center cell y, baseZ, 1 = usable)
static bool Upload(float out[4])
{
    Grid& g = G();
    out[0] = out[1] = out[2] = out[3] = 0.f;
    if (!g.fn) return false;
    if (!g.tex)
    {
        glGenTextures(1, &g.tex); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        g.texFresh = true;
    }
    {
        std::lock_guard<std::mutex> lk(g.m);
        if (g.dirty || g.texFresh)
        {
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, g.texels);
            g.dirty = false; g.texFresh = false;
        }
        g.upBaseZ = g.baseZ; g.upCX = g.centerX; g.upCY = g.centerY; g.upAny = g.frame > 0;
    }
    out[0] = (float)g.upCX; out[1] = (float)g.upCY; out[2] = g.upBaseZ; out[3] = g.upAny ? 1.f : 0.f;
    return g.upAny;
}

static inline GLuint Texture() { return G().tex; }
static inline void ContextLost() { G().tex = 0; G().texFresh = true; }
static inline int ValidCells() { return G().valid.load(std::memory_order_relaxed); }
static inline int TakeQueries() { return G().queries.exchange(0, std::memory_order_relaxed); }

} // namespace psground
