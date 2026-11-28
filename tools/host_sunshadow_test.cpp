// host test for common/ps_sunshadow.h: g++ -std=c++17 -I../common host_sunshadow_test.cpp
#include <stdio.h>
#include <string>
#include "ps_sunshadow.h"
static float arr[6][16]; static float* ptr[6];
static void* Get(const char* n) {
    static const char* k[6] = { "FrontX9", "FrontY9", "SideX9", "SideY9", "DisplacementX9", "DisplacementY9" };
    for (int i = 0; i < 6; ++i) if (strstr(n, k[i]) && strstr(n, "ValueProxy")) return &ptr[i];
    return nullptr;
}
static int fails = 0;
static void Check(bool c, const char* t) { printf("%s  %s\n", c ? "PASS" : "FAIL", t); if (!c) ++fails; }
int main() {
    for (int i = 0; i < 6; ++i) ptr[i] = arr[i];
    Check(pssun::Init(Get), "proxies resolved");
    float sun[48] = {}; int idx = 3; sun[9] = 0.6f; sun[10] = 0.f; sun[11] = 0.8f;       // sun in +X, high
    arr[0][3] = 0.f; arr[1][3] = 1.2f; arr[2][3] = 0.9f; arr[3][3] = 0.f; arr[4][3] = 0.f; arr[5][3] = 0.3f;
    pssun::Apply(sun, &idx, 1.f, 1.f, false);
    Check(fabsf(arr[0][3] + 1.2f) < 1e-4f && fabsf(arr[1][3]) < 1e-4f, "front points away from the sun, game length kept");
    Check(fabsf(arr[2][3]) < 1e-4f && fabsf(arr[3][3] - 0.9f) < 1e-4f, "side perpendicular, game width kept");
    for (int i = 0; i < 20; ++i) pssun::Apply(sun, &idx, 1.5f, 1.f, false);       // the game did not rewrite: no compounding
    Check(fabsf(arr[0][3] + 1.8f) < 1e-4f, "no compounding when the game keeps our values");
    sun[11] = 0.2f; arr[0][3] = 0.f; arr[1][3] = 1.f; pssun::Apply(sun, &idx, 1.f, 1.f, true);
    Check(arr[0][3] < -1.5f, "low sun -> longer shadow");
    // 1.6.3 low-sun tuning
    auto setEl = [&](float deg) { const float r = deg * 0.0174533f; sun[9] = cosf(r); sun[10] = 0.f; sun[11] = sinf(r); };
    auto game = [&]() { arr[0][3] = 0.f; arr[1][3] = 1.f; arr[2][3] = 1.f; arr[3][3] = 0.f; arr[4][3] = 0.f; arr[5][3] = 0.3f; };
    float prev = 0.f; bool mono = true, capped = true, attached = true;
    printf("  elev  length  width  displ  fade\n");
    for (float d = 60.f; d >= 2.5f; d -= 2.5f)
    {
        setEl(d); game(); pssun::Apply(sun, &idx, 1.f, 1.f, true);
        const float L = sqrtf(arr[0][3] * arr[0][3] + arr[1][3] * arr[1][3]), W = sqrtf(arr[2][3] * arr[2][3] + arr[3][3] * arr[3][3]), D = sqrtf(arr[4][3] * arr[4][3] + arr[5][3] * arr[5][3]);
        if (d >= 7.f) { if (L < prev - 1e-4f) mono = false; prev = L; if (L > 2.0001f) capped = false; if (D > 0.3f * 1.2501f) attached = false; }
        if (fmodf(d, 10.f) < 0.1f || d < 8.f) printf("  %4.1f  %5.2f   %5.2f  %5.2f  %4.2f\n", d, L, W, D, pssun::S().lastFade);
    }
    Check(mono, "shadow length grows smoothly as the sun gets lower");
    Check(capped, "low-sun stretch stays within LowSunMaxLength (2.0)");
    Check(attached, "displacement grows at most 1.25x (shadow stays at the feet)");
    setEl(3.f); game(); pssun::Apply(sun, &idx, 1.f, 1.f, true);
    { const float L = sqrtf(arr[0][3] * arr[0][3] + arr[1][3] * arr[1][3]);
      Check(pssun::S().lastFade < 0.2f && L > 0.9f && L < 1.3f && arr[1][3] > 0.5f, "near the horizon it turns back to the game's own shadow (no pop, no collapse)"); }
    setEl(10.f); game(); pssun::Apply(sun, &idx, 1.f, 1.f, true);
    Check(arr[3][3] < 0.95f && arr[3][3] > 0.8f, "long low-sun shadows get a little narrower");
    sun[9] = 0.6f; sun[10] = 0.f; sun[11] = -0.3f; arr[0][3] = 5.f; pssun::Apply(sun, &idx, 1.f, 1.f, true);
    Check(arr[0][3] == 5.f, "night: game values untouched");
    idx = 40; arr[0][3] = 5.f; pssun::Apply(sun, &idx, 1.f, 1.f, true);
    Check(arr[0][3] == 5.f, "bad slot index ignored");
    printf("RESULT: %s\n", fails ? "FAILED" : "all sunshadow tests passed");
    return fails;
}
