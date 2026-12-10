#pragma once
// 1.6.25: guard for CClothesBuilder::BlendGeometry (crash 64-bit: SIGSEGV fault addr 0x30 in BlendGeometry+220 during
// CClothes::RebuildPlayer). The game blends the "normal" / "fat" / "ripped" atomics of a clothing DFF from player.img;
// a modded clothing model that lacks one of them (or has them with different vertex counts) makes GetAtomicWithName
// return NULL and the game reads RpAtomic::geometry (+0x30 on arm64, +0x18 on armv7) from address 0 - or overruns the heap.
// The guard only steps in for such a broken model: it blends the first valid atomic with itself (= no fat / muscle morph)
// instead of crashing. Correct clothing models go straight to the game's function.
#include <stdint.h>
#include <string.h>
#include <strings.h>

namespace psclothes
{
typedef void* (*PFN_ForAllAtomics)(void* clump, void* (*cb)(void* atomic, void* data), void* data);
typedef const char* (*PFN_FrameName)(void* frame);
typedef void* (*PFN_Blend3)(void* clump, const char*, const char*, const char*, float, float, float);
typedef void* (*PFN_Blend2)(void* clump, const char*, const char*, float, float);

static PFN_ForAllAtomics s_forAll = nullptr; static PFN_FrameName s_name = nullptr;
static PFN_Blend3 s_orig3 = nullptr; static PFN_Blend2 s_orig2 = nullptr;
static int s_fixed = 0;

static const size_t kAtomicGeo = sizeof(void*) == 8 ? 0x30 : 0x18;   // RpAtomic::geometry
static const size_t kGeoVerts  = sizeof(void*) == 8 ? 0x1C : 0x14;   // RpGeometry::numVertices
static const size_t kObjParent = sizeof(void*) == 8 ? 0x08 : 0x04;   // RwObject::parent (frame)

struct Find { const char* name; void* atomic; };
static void* Cb(void* a, void* d)
{
    Find& f = *(Find*)d;
    if (!a) return a;
    void* frame = *(void**)((char*)a + kObjParent);
    const char* n = frame ? s_name(frame) : nullptr;
    if (n && f.name && strcasecmp(n, f.name) == 0) { f.atomic = a; return nullptr; }   // stop
    return a;
}
static int Verts(void* clump, const char* name)          // -1 = missing / no geometry
{
    if (!clump || !name || !s_forAll || !s_name) return -2;
    Find f{ name, nullptr };
    s_forAll(clump, Cb, &f);
    if (!f.atomic) return -1;
    void* g = *(void**)((char*)f.atomic + kAtomicGeo);
    if (!g) return -1;
    return *(int*)((char*)g + kGeoVerts);
}
// returns the index of the name to use for all (or -1 = everything fine / cannot tell)
static int Check(void* clump, const char* const* names, int n)
{
    int v[3], good = -1;
    for (int i = 0; i < n; ++i) { v[i] = Verts(clump, names[i]); if (v[i] == -2) return -1; if (v[i] > 0 && good < 0) good = i; }
    if (good < 0) return -1;                                  // nothing usable: leave it to the game
    for (int i = 0; i < n; ++i) if (v[i] != v[good]) return good;
    return -1;
}
static void* Blend3(void* clump, const char* a, const char* b, const char* c, float r0, float r1, float r2)
{
    const char* nm[3] = { a, b, c };
    const int g = Check(clump, nm, 3);
    if (g >= 0) { ++s_fixed; return s_orig3(clump, nm[g], nm[g], nm[g], 1.f, 0.f, 0.f); }
    return s_orig3(clump, a, b, c, r0, r1, r2);
}
static void* Blend2(void* clump, const char* a, const char* b, float r0, float r1)
{
    const char* nm[2] = { a, b };
    const int g = Check(clump, nm, 2);
    if (g >= 0) { ++s_fixed; return s_orig2(clump, nm[g], nm[g], 1.f, 0.f); }
    return s_orig2(clump, a, b, r0, r1);
}
}
