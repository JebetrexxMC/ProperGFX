# JPatch 1.11.1 and TyFMCGFX (binary-based research)

The JPatch source is not public. These notes come from static inspection of `JPatch-v1.11.1.zip` (`mods/libJPatch.so` armeabi-v7a and `mods/libJPatch64.so` arm64-v8a, guid `net.rusjj.jpatch`) with the NDK llvm tools: symbols, strings, and the AArch64 code that builds the option names one character at a time. No JPatch code is copied. The zip binary differs from the older `docs/libJPatch.so`.

## Options that touch the same things as TyFMCGFX

| Area | JPatch options | TyFMCGFX handling (1.6.30) |
|---|---|---|
| Wet roads | `Re3_WetRoadsReflections` (64-bit) | Detected; the menu warns that it stacks with RainReflection. |
| Render targets | `OptimizeRenderTargetMemory`, `FixRenderTargetDeleteCulling`, `CompletelyClearCameraBuffer`, `IncreasedRenderBuffer` | Depth copy falls back to OES formats, depth/stencil are attached separately, deleted FBOs are pruned, and textures are checked before reuse. |
| Shaders | `OptimizeShaderLookup`, `FixPedSpecInShaders`, `NoShaderTextureBias` | Logged. Both mods use `RenderQueue::Process` and `EmuShader::ShaderCloset`. |
| Shadows | `FixVehicleShadows`, `FixClassicCJShadow`, `FixRealTimeShadows`, `RealTimeShadowsOnObjects`, `MoveShadowsToTheGround`, `DrawShadowsOnAllSurfaces`, `BuffStaticShadowsCount` | Logged. Both hook `CShadows::StoreStaticShadow`; the one-shadow-per-entity filter from 1.6.28 still applies. |
| Lighting | `DirectionalSunLight`, `FixBuildingLighting` | Logged. |
| GPU paths | `libGLES_mali.so`, PowerVR, `libGLESv2_mtk.so`, `FixHuaweiCrash`, Xclipse, `ForceLoadDXT/ETC/PVR` | TyFMCGFX has its own GPU classes (low / mid / high) for first-run defaults. |

The 32-bit library also contains `OptimizeRenderTargetMemory`, `CompletelyClearCameraBuffer`, `libGLES_mali.so` and PowerVR.

TyFMCGFX reads `net.rusjj.jpatch.ini` (or `JPatch.ini`) in the AML config folder. It only reads it and never writes it.

No crash log was available, so the 1.6.30 changes are defensive. If a crash happens with both mods, send `files/TyFMCGFX/tyfmcgfx_log.txt` (it has the `jpatch:` lines) and the logcat.
