# Research: Real Shadow Sun v2.7 (`docs/libRealShadowSun.zip`)

Why this file exists: Real Shadow Sun works on the same phone where TyFMCGFX shadows did not show, and it writes a log while the game runs. That log plus a Ghidra 12.2 analysis of the binary showed how it really draws its shadows. Up to 1.6.4 TyFMCGFX guessed parts of that pipeline. 1.6.5 adds the same kind of live evidence to `tyfmcgfx_log.txt`, so a non-working feature says why.

The mod is closed-source with no license. **None of its code, shaders or strings were copied.** Only the approach (what it hooks, in what order, what it filters) was studied, and TyFMCGFX code was written new.

| File | ABI | SHA-256 |
|---|---|---|
| `libRealShadowSun.so` (v2.7) | armeabi-v7a only (GTA SA 2.00) | `3dd0a0a7f51f8e063ea03f0635fb3f803f335cd12d71d9e7ace9838c13684eb2` |

Tools: Ghidra 12.2 headless (auto-analysis + decompiler export), `readelf`, string dumps.

## What it does
1. **Draw interception through the GOT, not inline hooks.** It uses AML `HookPLT` on three libGTASA GOT slots (`base + 0x674b80`, `0x66ea00`, `0x6716f8`), which are the imports of `glDrawElements`, `glDrawArrays` and `glClear`. Every world draw goes through its function, which records the draw for the shadow pass.
2. **Lazy uniform lookup per program.** The first time a program draws, it asks for its own uniforms (`LightVP`, `ShadowMap` on unit 7, `LightVP2` / `ShadowMap2` on unit 6, `RSS_L`, `RSS_Cam`, `RSS_Str`, `RSS_SpecI`, `RSS_DT`) and caches the locations. Programs without them are skipped at no cost.
3. **Draw filtering.** Only opaque world draws are captured: depth test on, depth write on, no blending, full-screen viewport, an `ObjMatrix` within the shadow distance, and a bound VBO + IBO. HUD, sky, particles and transparent glass are rejected.
4. **Shader injection in `ES2Shader::Build`.** The vertex shader gets two extra varyings (world position and normal); the fragment shader gets `fcolor.xyz *= <shadow term>` and an added sun specular term just before the end of `main()`.
5. **Two cascades** with a blended edge (about 12% of the cascade), a 3x3 PCF with a receiver-plane depth gradient, and a normal-offset bias.
6. **A run log**: `files/RealShadowSun.log`, every line `[hh:mm:ss] message`, written while the game runs (hook results, uniform locations, draw counts, cascade sizes).

## What TyFMCGFX changed because of it (1.6.5)
* **Run log rewritten** (`src32/ps_log.h`, `src64/ps_log.h`): every line has a `[hh:mm:ss]` time stamp, is mirrored to logcat, the log opens at the very start of the mod load (before any hook), and is moved to `tyfmcgfx_log_prev.txt` at 512 KB instead of being lost.
* **What gets logged** (`common/ps_runlog.h`, `main.cpp`): GPU vendor / renderer / GLES version / highp support / texture units / varyings / extensions; every ini value that matters; every hooked symbol with its address (or "MISSING"); and every ~5 s of gameplay one line each for shadows (captured / replayed / rejected and why), sun (time, direction, elevation, source), DoF (depth pass draws), wind and clouds.
* **Crash guard reworked**: a tripped guard now only puts shadows in safe mode for **this** launch (the file is removed), and it clears itself after 120 survived replays. Before, one crash kept shadows off on every later launch, which looked like "shadows never work".
* The shadow pipeline itself (capture + replay of world draws, shader-patched receivers) already followed the same idea as Real Shadow Sun; the log now shows which step fails on a given phone.

## 1.6.29: how its CJ and vehicle shadow works

Exported hooks: `HookOf_CTimeCycle__Update`, `HookOf_CShadows__StoreShadowForPedObject`, `HookOf_CShadows__StoreRealTimeShadow` and `HookOf_CRealTimeShadow__SetLightProperties`.
- Update: reads `CTimeCycle::m_VectorToSun[m_CurrentStoredValue]` (UseGameSun) or a clock-based sun path (SunPathTilt). Elevation is `asin(z)`, in degrees, clamped to MinElev..MaxElev; azimuth is `atan2`. The front, side and displacement values are written into all 16 `CTimeCycle::m_fShadowFront/Side/DisplacementX/Y` slots.
- StoreRealTimeShadow and StoreShadowForPedObject: the six floats are replaced by those values, then the original is called.
- SetLightProperties: azimuth = sun azimuth + offset and elevation = sun elevation + offset, times 0.0174533 (degrees to radians) unless a flag is set.
- Conclusion: the car and CJ shadows in its preview are Rockstar's own real-time shadow, re-aimed. They are not a custom shadow.

TyFMCGFX 1.6.29 (`common/ps_rtsun.h`) applies the same idea with its own code. It applies only a delta, so it does not depend on mobile argument units. None of its code or strings are used.
