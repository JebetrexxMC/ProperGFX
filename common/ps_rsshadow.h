// 1.6.28: Rockstar's own shadows, one per object.
// Advanced (real-time) shadows on GTA SA mobile 2.x: CJ / peds / bikes / cars get CRealTimeShadow (the full-shape silhouette thrown away
// from the sun). The game - and JPatch FixVehicleShadows ("all vehicles should have a shadow") - can also store the old round / car
// blob for the same object, and peds sitting inside a car still ask for their own silhouette, which lands on top of the car shadow.
// RockstarRealTimeShadow = 1 (default): the real-time shadow stays (the perfect CJ shape), and
//   - a ped inside a car (not bike / BMX / quad, those are open) gets no shadow at all - the car shadow covers it (stock PC behaviour);
//   - the round ped blob / car blob is skipped for any object that already has a real-time shadow this frame (no doubled shadow).
// RockstarRealTimeShadow = 0: no real-time shadow at all, only the round ped shadow and the car shadow (1.6.27 behaviour).
// Layout from AndroidModLoader/aml-psdk (CHECKSIZE-verified CPed 0x7A4 / 0x988, CVehicle 0x5B4 / 0x758).
#pragma once
#include <cstdint>
#include <cstring>

#if defined(__aarch64__)
#define PSRS_TYPE   0x5A    // CEntity::m_nType (3 bits)
#define PSRS_INVEH  0x585   // CPed::bInVehicle (bit 0 of this byte)
#define PSRS_PVEH   0x708   // CPed::m_pVehicle
#define PSRS_VCLASS 0x734   // CVehicle::m_nVehicleClass
#else
#define PSRS_TYPE   0x3A
#define PSRS_INVEH  0x485
#define PSRS_PVEH   0x590
#define PSRS_VCLASS 0x5A0
#endif

static inline int PSRS_Type(const void* e) { return e ? (int)(*(const unsigned char*)((const char*)e + PSRS_TYPE) & 7u) : 0; }
static inline bool PSRS_IsPed(const void* e) { return PSRS_Type(e) == 3; }
static inline bool PSRS_IsVehicle(const void* e) { return PSRS_Type(e) == 2; }
// Inside a closed vehicle: in-vehicle flag + a vehicle pointer that really is a vehicle + not an open two/four-wheeler.
static inline bool PSRS_PedInClosedVehicle(const void* ped)
{
    if (!PSRS_IsPed(ped)) return false;
    if (!(*(const unsigned char*)((const char*)ped + PSRS_INVEH) & 1u)) return false;
    const void* veh = *(void* const*)((const char*)ped + PSRS_PVEH);
    if (!veh || !PSRS_IsVehicle(veh)) return false;
    const int cls = *(const int*)((const char*)veh + PSRS_VCLASS);
    return !(cls == 2 /*QUAD*/ || cls == 9 /*BIKE*/ || cls == 10 /*BMX*/);
}

// Objects that asked for a real-time shadow, with the frame they asked in (game thread only).
struct PSRS_Seen { const void* p; unsigned frame; };
static PSRS_Seen s_psrsSeen[256];
static unsigned s_psrsFrame = 1;
static inline unsigned PSRS_Slot(const void* p) { uintptr_t v = (uintptr_t)p; v ^= v >> 9; v ^= v >> 17; return (unsigned)(v & 255u); }
static inline void PSRS_MarkRealTime(const void* p)
{
    unsigned i = PSRS_Slot(p);
    for (int n = 0; n < 8; ++n, i = (i + 1) & 255u)
        if (s_psrsSeen[i].p == p || s_psrsFrame - s_psrsSeen[i].frame > 4u) { s_psrsSeen[i].p = p; s_psrsSeen[i].frame = s_psrsFrame; return; }
    s_psrsSeen[PSRS_Slot(p)] = { p, s_psrsFrame };
}
static inline bool PSRS_HasRealTime(const void* p)
{
    unsigned i = PSRS_Slot(p);
    for (int n = 0; n < 8; ++n, i = (i + 1) & 255u)
        if (s_psrsSeen[i].p == p) return s_psrsFrame - s_psrsSeen[i].frame <= 3u;
    return false;
}
static inline void PSRS_NextFrame() { ++s_psrsFrame; }
