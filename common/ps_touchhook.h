#pragma once
// 1.6.25: touch input hook that does not patch the first bytes of AND_TouchEvent.
// CLEO Library (libcleo.mod.so) also inline-hooks AND_TouchEvent. Two inline hooks on the same tiny Thumb function meant one
// trampoline re-executed relocated bytes of the other -> SIGBUS BUS_ADRALN inside AND_TouchEvent (crash with LR in libcleo).
// Instead, every "BL AND_TouchEvent" call site in libGTASA.so is redirected (AML HookBL); the original call target stays
// untouched, so CLEO (or any other mod) can keep its own inline hook. Falls back to the inline hook when no site is found.
#include <link.h>
#include <elf.h>
#include <string.h>
#include <stdint.h>

namespace pstouch
{
struct Scan { uintptr_t target; uintptr_t* out; int max; int n; };

inline bool IsGameLib(const char* name) { if (!name) return false; const char* s = strrchr(name, '/'); s = s ? s + 1 : name; return strcmp(s, "libGTASA.so") == 0; }

inline void ScanRange(Scan& sc, uintptr_t lo, uintptr_t hi)
{
#if defined(__aarch64__)
    lo = (lo + 3) & ~(uintptr_t)3;
    for (uintptr_t a = lo; a + 4 <= hi && sc.n < sc.max; a += 4)
    {
        const uint32_t ins = *(const uint32_t*)a;
        if ((ins & 0xFC000000u) != 0x94000000u) continue;                 // BL imm26
        int32_t imm = (int32_t)(ins << 6) >> 6;
        if (a + (intptr_t)imm * 4 == sc.target) sc.out[sc.n++] = a;
    }
#else
    const uintptr_t tgt = sc.target & ~(uintptr_t)1;
    lo = (lo + 1) & ~(uintptr_t)1;
    for (uintptr_t a = lo; a + 4 <= hi && sc.n < sc.max; a += 2)
    {
        const uint16_t h1 = *(const uint16_t*)a, h2 = *(const uint16_t*)(a + 2);
        if ((h1 & 0xF800) != 0xF000 || (h2 & 0xD000) != 0xD000) continue;  // Thumb-2 BL (not BLX)
        const uint32_t S = (h1 >> 10) & 1, J1 = (h2 >> 13) & 1, J2 = (h2 >> 11) & 1;
        const uint32_t I1 = !(J1 ^ S), I2 = !(J2 ^ S);
        uint32_t off = (S << 24) | (I1 << 23) | (I2 << 22) | ((uint32_t)(h1 & 0x3FF) << 12) | ((uint32_t)(h2 & 0x7FF) << 1);
        int32_t soff = (int32_t)(off << 7) >> 7;
        if (a + 4 + soff == tgt) { sc.out[sc.n++] = a; a += 2; }
    }
#endif
}

inline int Cb(struct dl_phdr_info* info, size_t, void* data)
{
    Scan& sc = *(Scan*)data;
    if (!IsGameLib(info->dlpi_name)) return 0;
    for (int i = 0; i < info->dlpi_phnum; ++i)
    {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_LOAD || !(ph.p_flags & PF_X)) continue;
        const uintptr_t lo = info->dlpi_addr + ph.p_vaddr, hi = lo + ph.p_filesz;
        if ((sc.target & ~(uintptr_t)1) < lo || (sc.target & ~(uintptr_t)1) >= lo + ph.p_memsz) { /* the call sites are in the same segment as the target in practice */ }
        ScanRange(sc, lo, hi);
    }
    return 1;
}

// returns the number of call sites (addresses of the BL instruction, Thumb bit NOT set)
inline int FindCallSites(uintptr_t target, uintptr_t* out, int max)
{
    Scan sc{ target, out, max, 0 };
    if (!target) return 0;
    dl_iterate_phdr(Cb, &sc);
    return sc.n;
}
}
