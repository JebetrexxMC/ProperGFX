# TyFMCGFX 1.6.31 (AML mod for GTA San Andreas Android)

| Build | Game | ABI | File | Source tree | Shaders |
|---|---|---|---|---|---|
| 32-bit | GTA SA **2.00** | armeabi-v7a | `libTyFMCGFX32.so` | `src32/` | C++/H only (AML + SAUtils), built into the `.so` |
| 64-bit | GTA SA **2.10** | arm64-v8a | `libTyFMCGFX64.so` | `src64/` + `shaders/{fragment,vertex}` | C++/H + **GLSL**, compiled into the `.so` |

For **AML 1.4.0** with **FLA 7.6** (no address patches, everything is hooked by exported symbol name). Uses [SAUtils](https://github.com/ThirtyFoxMCx00E1/SAUtils) when installed (optional).
Formerly *Proper GFX Mobile* (`libProperGFX32/64.so`, 1.4-1.5) and *Proper Shader Mobile* (`libProperShader32/64.so`, 1.3 and older).

## Features
* Flexible graphics configuration for any device;
* Even the lower presets maintain good visual quality;
* Modular structure—can be combined with other mods (textures, UI, vehicles).

## Compatibility
* It works best with clean game files;
* It is recommended to use only one main graphics mod at a time;
* Adjust the in-game settings to match the selected preset.

## Install
1. Copy `libTyFMCGFX32.so` (GTA SA 2.00) **or** `libTyFMCGFX64.so` (GTA SA 2.10) into the AML `mods` folder. **Delete the old `libProperGFX32.so` / `libProperGFX64.so`** so the mod is not loaded twice.
2. Optional: copy the `files/TyFMCGFX` folder from the zip into `Android/data/com.rockstargames.gtasa/files/` (example LUTs only - the shaders are inside the `.so`).
3. Start the game. Everything lives in `files/TyFMCGFX/`; settings are `files/TyFMCGFX/TyFMCGFX.ini`, the log is `files/TyFMCGFX/tyfmcgfx_log.txt` (send it when something does not work - it says which step failed).

Upgrading: `files/ProperGFX/` (1.4-1.5) and `files/ProperShader/` (1.3) are moved to `files/TyFMCGFX/`, and `TYFMC.ProperGFX.ini` / `settings.ini` are renamed to `TyFMCGFX.ini` on the first launch (your settings are kept; nothing that already exists in the new folder is overwritten).

## 1.6.32

- Rain mirror anchored on the ground (screenshots `Research/Screenshot_20261226-134035.png` on / `-134103.png` off). The reflection floated beside the objects and slid with the camera / crosshair:
  - 64-bit: the screen effects used the game's `CameraPosition` uniform as the eye, but the 3rd person / aim camera can put that point metres away from the real eye of the view matrix. The view ray of every pixel was then wrong, so the mirror ray bent the wrong way. The eye now comes from the view matrix itself (-R^T t), and the look direction comes from the matrices (screen centre, near plane to far plane), not from a -Z convention.
  - 32-bit: the camera matrices are taken only from a world draw whose eye sits at `CameraPosition` (a translation-free sky / environment view drawn first put the scene depth in the wrong place), and the world position used by the ground mask uses the same eye as the depth.
  - 32-bit: cars (and other draws that never cast a sun shadow) are now drawn into the camera depth. Before, the mirror rays went through the cars, hit the wall behind them and copied the car's screen colour onto the ground in the wrong place. Sun shadows are unchanged (cars still use Rockstar's own shadow). Skinned peds are still not in the 32-bit depth.
- 64-bit log: about every 30 s `other render camera: eye-uniform gap ... m` shows how far the old camera point was from the real eye.
- Zonka OOS Shaders V2 was used as a visual reference only. Its licence forbids decompiling or disassembling it, so no code was taken from it.

## 1.6.31

- Rain mirror fixes, from the 1.6.30 screenshot (`Screenshot_20261226-131800.png`):
  - The dotted "static" on the sidewalk and the far reflection breaking into small points / triangles: the rays used a random start per pixel, so neighbouring pixels found different things. The rays are now the same for every pixel, and the hit test accepts the full step length, so long steps far away no longer jump over walls, cars and palms.
  - The milky reflection on only half of the road (64-bit): the old WorldRain puddles and SSR of the deferred renderer were still drawing under the new mirror. While RainReflection is active they now stand down (no puddle fields, mud blobs or second reflection on wet ground). They come back when the mirror has faded out after the rain.
- New StormLight (on by default, Lighting / Water & Rain, ini `[StormLight]` in `otherrender.ini`), based on the stormy reference image (`1002532735.jpg`). In rain, storms, clouds and fog the sun no longer lights the world:
  - Sun shadows fade out (`SunCut`, 0.85) on both builds. 64-bit also loses the deferred sun light and contact shadows, and the sky light turns grey.
  - Buildings, houses, trees, grass and objects are prelit by the game, so they kept their sunny colours. Their sun-lit highlights are now pulled down (`Highlights`), the world gets darker (`Darken`), greyer (`Desaturate`) and slightly cool (`CoolTint`), and the sky turns grey (`SkyGrey`). The rain mirror reflects the same dark storm picture.
  - Bloom, sun rays and lens flare drop in storms (`BloomCut`, 0.75), both in the mod's own bloom and in BloomDOF.
  - Lightning (CWeather::LightningFlash) lights everything for a moment (`Lightning`). On 64-bit with Weather > Lightning on, that one is used instead, so it is not doubled.
  - Wind blows harder in storms (`WindBoost`), and the wind strength now changes smoothly instead of snapping when the weather changes.
  - Where it comes from: the game's weather (CWeather Old/NewWeatherType + InterpolationValue). Rainy SF / countryside are full storms, cloudy weathers use `Cloudy` (0.45), fog and sandstorm use `Foggy` (0.6). Falling rain (CWeather::Rain x `RainGain`) always counts, so storms from weather mods work too.
  - Smooth: everything fades over `FadeTime` (25 s) of real time, not game minutes. It works the same with the game's 8-slot time cycle and with 24-hour time cycle mods, at any clock speed and at any hour.
- WaterFX was removed from the menus (it was listed with the lighting / rain effects) and is switched off, even if an old ini says `Enabled = 1`. The game's water and the deferred renderer's water are unchanged.
- Status page: `Storm light: ..% (sun light / shadows -..%, bloom -..%)`. Log, about every 30 s: `storm light: storm=.. sunCut=.. bloomCut=.. weather a->b (t) rain=..`.
- Host test `tools/host_rainrefl_test.cpp`: clear weather leaves the picture untouched; a rain storm fades in over time, makes a sun-lit wall darker and greyer, and fades back out; WaterFX draws nothing; all effects build together.
- Not tested on a device.

## 1.6.30

- Rain ground mirror (Other effects > RainReflection), rebuilt from the reference screenshot: sharp mirror reflections of cars, palms, lights and CJ on wet ground at night.
  - Ground mask from the game: the mod asks the game where the ground is (`CWorld::FindGroundZFor3DCoord`) on a 64x64 grid of 2.5 m cells around the camera (160 m), at most 72 cells per frame, nearest first. The mirror is drawn only on pixels at that ground height, so car roofs, walls and the tops of objects are not mirrors. Pixels outside the grid, or in cells not sampled yet, fall back to clearly level surfaces only.
  - Weather: it follows `CWeather::Rain`. It fades in when rain starts (`FadeIn`, 15 s) and fades out after the rain stops (`FadeOut`, 40 s). It is off under water. `KeepWet` keeps a minimum wetness.
  - Mirror rays: a flat mirror normal plus the splash ripples, `Rays` ray-march steps (4-64) and a binary refine (`Refine`) so the reflection ends exactly at the object. A flat mirror never reflects its own plane, so hits at ground height are rejected. This removes the noisy false hits far away and the gap under objects.
  - Sharp or soft: more rays with `Blur=0` gives the sharp mirror. Fewer rays with some blur is softer and cheaper. Presets: "Sharp mirror" (48 rays, refine 6, no blur) and "Soft & cheap" (12 rays, refine 2, blur 0.6).
  - A little sky reflection where the rays find nothing (`SkyAmount`, 0.25). No SSAO/MXAO on the mirror, so the edges come from the rays.
  - The grid math is camera-relative, so mediump GPUs (Mali) keep precision far from the map centre.
  - Removed from the old version: the fbm puddles, the "sheen" and the coarse 12-step SSR on the ground. Those caused blobs of reflection everywhere, including on objects. WaterFX keeps its own SSR.
- JPatch 1.11.1 (`JPatch-v1.11.1.zip`), together with TyFMCGFX on 32-bit and 64-bit. The JPatch source is not public, so the analysis is binary-based (see `docs/RESEARCH_JPatch.md`).
  - The mod detects JPatch (`net.rusjj.jpatch`), reads its ini (read-only) and logs the overlapping options.
  - If JPatch `Re3_WetRoadsReflections` is on, the menu warns that the two wet-road effects stack.
  - 64-bit depth: JPatch `OptimizeRenderTargetMemory` / `IncreasedRenderBuffer` can change how render targets are made. The depth copy now falls back to the GLES2 OES formats (DEPTH_STENCIL_OES / UNSIGNED_INT_24_8_OES, then DEPTH_COMPONENT with UINT, then USHORT). Depth and stencil are attached separately (some Mali / PowerVR drivers reject DEPTH_STENCIL_ATTACHMENT). A separate stencil renderbuffer is restored. Deleted framebuffers are dropped from the cache, and textures are checked before reuse.
- GPU classes: low (Mali-G31/G51/G52/G57/G71, Mali-T, Adreno 612 and older, most PowerVR), mid (Mali-G68/G72/G76/G77, Adreno 615-639 and 710), high (Mali-G78, G610 and newer, Immortalis, Xclipse, Adreno 640+ and 720+). On a first run without `otherrender.ini`, RainReflection starts with low: 16 rays, refine 3, blur 0.35; mid: 28/4/0.1; high: 48/6/0. The class is shown on the status page.
- New `otherrender.ini` keys in `[RainReflection]`: `Rays`, `Blur`, `Refine`, `Thickness`, `FadeIn`, `FadeOut`, `GroundMask`, `GroundTol`, `ShowMask`, `KeepWet`, `SkyAmount`, `Mirror`, `MaxDistance`, `RayLength`.
- Log: `jpatch: ...` and `rain reflection: ground mask ...` at start-up. About every 30 s: `rain reflection: fade=.. rain=.. wetRoads=.. ground cells=.. queries=..`.
- Host test: `tools/host_rainrefl_test.cpp` (Mesa) checks that dry ground has no reflection, the mirror fades in and out with the rain, an object is mirrored and the ground mask excludes the object.
- Not tested on a device.

## 1.6.29

- CJ and car shadow now follow the same sun as the world shadows, which is how Real Shadow Sun 2.7 (`docs/libRealShadowSun.so`) works. Its hooks were studied: CTimeCycle::Update, CShadows::StoreRealTimeShadow, CShadows::StoreShadowForPedObject and CRealTimeShadow::SetLightProperties. It does not draw its own CJ shadow. It re-aims Rockstar's real-time shadow at its clamped sun or moon. TyFMCGFX now does the same with new code. It uses the light the world shadow map already uses (`pslight::FromSun`: MinElevation..MaxElevation, moon at night), and puts it into:
  - the light CJ or the car is rendered from into Rockstar's shadow texture (`CRealTimeShadow::SetLightProperties`);
  - the six front, side and displacement values that place that texture on the ground (`StoreRealTimeShadow`), and the round ped shadow (`StoreShadowForPedObject`).
- This targets the blocky CJ silhouette that pointed somewhere else and the shadow stretched across the whole map at sunrise and sunset. Rockstar aimed it at the raw game sun: almost flat at dawn and dusk, below the ground at night, and not the same direction as the mod's shadows.
- The mobile build's argument order and units are not assumed. The mod compares the original values with what the raw game sun gives, and applies only the difference. Calls that do not match (scripts, cutscenes) are left alone.
- Setting: Settings > "Aim Rockstar shadow at the sun / moon", ini `[Shadow] RockstarSunAlign=1` (default, needs `RockstarRealTimeShadow=1`).
- Log: `rockstar sun align: SetLightProperties hook=1` at start-up, and about every 30 s `rockstar sun align: args replaced=.. kept=.. light replaced=.. kept=.. (deg=.. rad=..) az a->b el c->d sun=(..) used=(..)`.

## 1.6.28

- Player shadow: Rockstar's real-time shadow is kept again. With Settings > Display > Shadows on Advanced, that is the full-shape CJ shadow, which follows every pose. 1.6.27 had turned it off. The mod now makes sure each ped and each car has only one shadow.
- No second shadow: if a ped or car already has a real-time shadow this frame, its old round blob or car blob is skipped. JPatch `FixVehicleShadows` gives every vehicle a blob, so with Advanced shadows cars had two.
- Peds inside a car (driver and passengers) get no shadow of their own. The car shadow covers them, as on PC. Bikes, BMX and quads keep the rider's shadow. The check uses the game's own ped data (CPed::bInVehicle, m_pVehicle, CVehicle::m_nVehicleClass), with offsets taken from the AndroidModLoader aml-psdk headers.
- The pixelated CJ silhouette comes from the Classic setting: on mobile 2.x, CJ still gets a low-resolution real-time shadow on Classic. JPatch `FixClassicCJShadow` (on by default) replaces it with the round shadow. For the sharp shape, use Advanced.
- Whole screen turning dark, then going back to normal when the camera turns (64-bit Shadow): the mod rebuilds the shadow from the camera of the first 3D draw each frame. It only checked that this camera was within 5 m of the game camera, so a water-reflection or mirror camera, or Rockstar's mid-scene shadow pass, could pass. Now the view must also look the same way as the game camera and must not be mirrored.
- 32-bit: the entity type was read from the wrong byte (0x36; aml-psdk puts it at 0x3A).
- Setting: Settings > "Rockstar real-time shadow", ini `[Shadow] RockstarRealTimeShadow=1` (default). `0` restores 1.6.27, with only the round shadow and the car shadow. The old `RockstarSunShadows` key is no longer read, so a 0 saved by 1.6.27 does not keep the shadow off.
- Log: `rockstar sun shadow: hooks ... StoreShadowForPedObject=.. StoreShadowForVehicle=..` at start-up, and about every 30 s `rockstar shadow: filter=1 rtInCar=.. pedBlobSkipped=.. carBlobSkipped=..`.

## 1.6.27

- Shadows: the game's real-time sun shadow is now off by default. This is the projected silhouette of CJ and peds that Rockstar's CRealTimeShadowManager throws toward the sun. It showed as a second dark CJ shape next to the player, a doubled shadow on cars, and drivers' shadows showing through the car body. 1.6.25 had removed the hooks that controlled it, so it came back with the game's own shadow setting. Now only Rockstar's round shadow under a ped's feet and the normal car shadow remain. Peds inside a car get no shadow of their own, as in the stock game.
- To get the silhouette back: Settings > "Rockstar sun shadow on peds", ini `[Shadow] RockstarSunShadows=1`. The log shows a `rockstar sun shadow: hooks ...` line.

## 1.6.26

- Live timecyc.dat / colorcycle.dat: the mod now watches `files/data/timecyc.dat` and `files/data/colorcycle.dat` (or `colorcyc.dat`) while the game runs. When you save an edited copy, the changed values are applied within about a second, without restarting. You can keep working on the original file and customise it as you go.
- timecyc.dat edits are written into the game's own time-cycle tables (ambient, sky, sun, clouds, water, fog, far clip, post FX, shadows, directional multiplier and so on). At start-up the mod checks each column of your file against what the game loaded and works out how the game stores it. Only columns that match exactly are written, so a column the mod cannot identify is never touched. The `Dir` RGB columns are not used by the mobile game and are skipped.
- colorcycle.dat edits are written into the game's colour-grade tables (CTimeCycle::m_vRedGrade / m_vGreenGrade / m_vBlueGrade). If those tables cannot be matched, the change is applied as a colour correction in the mod's final post-process pass instead.
- Shadow strength and night adaptation follow the edited timecyc.dat straight away.
- GTASA Timecyc24 (24-hour time cycle) is supported. When that mod is loaded, `timecyc_24h.dat` and `colorcycle_24h.dat` are watched and written into its tables.
- Clock jumps (for example the SET_TIME_OF_DAY opcode or the time-lapse when you set day/night) snap the shadow sun direction instead of sweeping it.
- Option: Settings > "Live timecyc.dat / colorcycle.dat", ini `[Timecyc] LiveReload=1`. The log (`files/TyFMCGFX/tyfmcgfx_log.txt`) shows `timecyc live:` and `colorcycle live:` lines with how many columns were matched and how many values each reload wrote.

## 1.6.25

- 64-bit: the mod could fail to load at all (no menu, no lighting, no post process). The library imported the GLES 3.0 functions glBindSampler, glBlitFramebuffer, glGenSamplers, glSamplerParameteri and glDeleteSamplers directly, but it only depends on libGLESv2.so. On devices where libGLESv2.so does not export them, the library could not be loaded. They are now looked up at run time with eglGetProcAddress. If one is missing, that call is skipped.
- Crash fix (32-bit, SIGBUS in AND_TouchEvent with CLEO Library): CLEO also hooks AND_TouchEvent, and the two hooks on the same small function broke each other. The mod now redirects the calls to AND_TouchEvent inside libGTASA.so (AML HookBL) and does not patch the function itself. It falls back to the old hook only if no call is found. Both builds.
- CJ / player shadow flicker with Advanced shadows: the mod no longer touches Rockstar's ped and vehicle shadows. The ped-shadow hooks from 1.6.19 (DoShadowThisFrame / StoreRealTimeShadow / StoreShadowForPedObject) and the forced FX quality were removed. Peds, the player and vehicles never cast into the mod's shadow map, so there is no second shadow. The options "Peds / player cast their real shape", "Game FX quality Very High" and "Vehicles also cast" were removed. The mod's shadows are for the world only: buildings, houses, trees, grass, fences and props.
- Time-lapse fix: when the clock jumps (time set from a menu, cheat, script or wait), the sun now snaps to its new position. Before, the shadows swept across the ground over several seconds. Normal per-minute clock steps are still smoothed.
- Night shadows: the shadow strength now follows your own `Android/data/com.rockstargames.gtasa/files/data/timecyc.dat` (Shdw column, 23 weathers x 8 hours). If that file is missing, the game's tables are used. The strength is no longer kept at least 64%. It is also scaled by the ambient brightness of the hour, so night and dusk shadows match the dark scene. The default NightStrength is 0.35 (was 0.6). `data/colorcycle.dat` is applied by the game itself; the log says when it is found.
- Clothes guard (both builds): a clothing model from player.img without the "normal" / "fat" / "ripped" parts (or with different vertex counts) crashed in CClothesBuilder::BlendGeometry (crash 2). Such a model is now built from its first valid part. The real fix is to replace the broken clothing mod.
- libJPatch.so (docs/) is a 32-bit ARM library. It cannot affect the 64-bit build, and it was not in either crash log.
- Not tested on a device.

## 1.6.24

- Fixed the white dots on far or streaming objects. The 2x detail-texture relief kept brightening distant textures (house windows, LOD buildings) until fog hid it. It flickered as small white specks. The relief now fades out between 12 and 35 m, and its brightening is capped at 1.25x (was 1.45x). Both builds.
- More shadow casters (Shadows > "More casters", ini `CastMore`, on by default). The entity type is read from CEntity in game memory (building / object). With it:
  - shiny world models drawn with the reflection shader (metal bins, glass towers, poles, signs) now cast. Before, they were rejected as if they were cars;
  - blended world models and props without an alpha test (fences, signs, bins, see-through parts) now cast through a 0.5 alpha cut, so clear glass still does not cast.
  - 32-bit: CEntity::Render now also tags buildings and objects (2.00 armv7, +0x36 type) when this option is on.
- Removed the LUT effect from the chain ported from the OOS reference ("LUT strength (late in the chain)"). The mod's own LUT under Post Process is unchanged. Chain left: RainSplash, RainReflection, WaterFX, VehicleLights, MXAO, SSGI, BloomDOF, MotionBlur, Finish, Vignette (111 shader variants validated).
- Not tested on a device.

## 1.6.23 - Fog and Tonemap removed from the chain

- Removed the added Fog and Tonemap effects. The mod already has its own fog (HorizonFog, and VolumetricFog on 64-bit) and its own tone mapping (SimulateHDR), so these were duplicates. Those original effects are unchanged.
- The fixed-order chain is now 11 effects: RainSplash, RainReflection (BETA), WaterFX (BETA), VehicleLights, MXAO, SSGI, BloomDOF, MotionBlur, LUT strength, Finish, Vignette. They stay in the Water & Rain / Lighting / Post Process tabs.
- Existing otherrender.ini files keep working. The [Fog] and [Tonemap] sections are ignored and dropped on the next save.
- Not tested on a device yet. All 114 shader variants compile with the Khronos GLSL ES 1.00 validator.

## 1.6.22 - effects moved into the tabs they belong to

- The separate "Other Render" menu page is gone. Each effect now sits in the tab where it fits:
  - 64-bit (2.10): RainSplash, RainReflection (BETA), WaterFX (BETA) and VehicleLights are in Water & Rain. Fog and Tonemap are in HDR & Fog. MXAO and SSGI are in Lighting (they work without the deferred renderer). BloomDOF, MotionBlur, LUT strength, Finish and Vignette are in Post Process.
  - 32-bit (2.00): Fog, Tonemap, the rain / water effects, MXAO and SSGI are in Lighting, in their own sections. BloomDOF, MotionBlur, LUT strength, Finish and Vignette are in Post Process.
- The render order is unchanged and still fixed in code: RainSplash, RainReflection, Fog, WaterFX, VehicleLights, MXAO, SSGI, BloomDOF, MotionBlur, LUT, Finish, Tonemap, Vignette. Moving a row in the menu does not change when it is drawn, so water and the reflection still never conflict.
- Titles now say what each effect does (for example "RainSplash - ripples (automatic in rain)"), so they don't clash with the older effects of the same tab. Search finds them too.
- The chain status (passes, shader variants, cost) moved to the Status page. There is no master switch any more; each effect has its own on/off box.
- Settings stay in files/TyFMCGFX/otherrender.ini, unchanged.
- Not tested on a device yet.

## 1.6.21 - Other Render trimmed to 13 effects, one vignette

- Removed from Other Render: Stars, SkyDome (clouds) and GodRays. The cloud layer looked like a flat, fake skybox in front of the game's own clouds.
- Removed the 64-bit Sky > NightSky stars, Milky Way and shooting stars as well, so no star layer is drawn anywhere. City glow stays.
- Removed the old Post Process > Vignette. The Other Render Vignette (number 13, on by default) is now the only vignette, so the screen edges are never darkened twice.
- New order, top to bottom: RainSplash, RainReflection (BETA), Fog, WaterFX (BETA), VehicleLights, MXAO, SSGI, BloomDOF, MotionBlur, LUT, Finish, Tonemap, Vignette. It is still fixed in code.
- Existing otherrender.ini files keep working. The removed sections are ignored and dropped on the next save.
- Not tested on a device yet. All 120 shader variants compile with the Khronos GLSL ES 1.00 validator.

## 1.6.20 - Other Render: 16 effects in a fixed order

- New menu page "Other Render" (both builds, before Interface). It has 16 effects that always run in this order, top to bottom: Stars, SkyDome (clouds), GodRays, RainSplash (ripples), RainReflection (fake SSR, BETA), Fog, WaterFX (BETA), VehicleLights (road splash), MXAO, SSGI, BloomDOF, MotionBlur, LUT, Finish (CA, sharpen, colour gradient, contrast adaptive), Tonemap, Vignette.
- The order is fixed in code and cannot be changed, so water and the rain reflection never fight over the same pixels. The chain runs on the 3D scene before the existing Post Process chain and under the HUD.
- Tap an effect to open its settings below it (scroll down for more). Each effect has its own on/off box, sliders and a Reset button. Stars has brightness, size, how many, twinkle, grid and dark-sky limit. SkyDome has opacity, coverage, edge contrast, size, high clouds, wind speed, horizon fade, brightness, dark underside, silver lining and rain cover / darkness.
- RainSplash and RainReflection turn on by themselves when it rains (CWeather::Rain and the wet-road amount) and fade out when the roads dry. Nothing is drawn in dry weather.
- GodRays start from the real sun position, come only from open sky (buildings and trees block them) and fade out when the sun is low or below the horizon.
- On by default: Stars, SkyDome, GodRays, RainSplash, RainReflection, Fog, VehicleLights, Finish, Vignette. Off by default (heavier or a matter of taste): WaterFX, MXAO, SSGI, BloomDOF, MotionBlur, LUT, Tonemap.
- Settings are saved to files/TyFMCGFX/otherrender.ini ([OtherRender] Enabled, then one section per effect).
- 64-bit (2.10) reads the real scene depth. 32-bit (2.00) uses the mod's half-res camera depth pass, which now also runs when an Other Render effect needs it.
- Reference: the OOS Zonka Shaders V2 Update package was studied for the effect list, order, settings and the game data each effect reacts to. Its EULA forbids redistribution and reverse engineering, so no Zonka shader code, textures or binaries are included. Every effect is our own GLSL ES 1.00 written from scratch. See docs/RESEARCH_ZonkaV2.md.
- Not tested on a device yet. All 159 shader variants were compiled with the Khronos GLSL ES 1.00 validator.

## 1.6.19

- Peds and the player now cast their real animated body into the mod's shadow map (skinned caster from the game's own bone matrices). This fixes the thin, pixelated figure shadow.
- Rockstar's own player and ped shadow (the flickering real-time texture and the blob fallback) is turned off while the mod's ped shadow is working. The same three functions libRealShadowSun hooks are used: StoreRealTimeShadow, StoreShadowForPedObject and CRealTimeShadowManager::DoShadowThisFrame. If the skinned caster fails on a GPU, the game keeps its own shadow so nothing goes missing.
- New option Shadow > PedShadows (menu: "Peds / player cast their real shape"). Turn it off to go back to Rockstar's ped shadow.
- New option Shadow > FxQualityVeryHigh (menu: "Game FX quality Very High"). It sets the game's FX quality to Very High like Simple Shadows by Dzeko, so every pedestrian gets Rockstar's real-time shadow. The previous value is restored when you turn it off.
- Rockstar's shadow pass is now detected up to 2048 px, so shadow mods with Low / Medium / High resolution (Shadow AML) no longer get mod effects drawn into that pass. That could cause flicker.
- Floating menu button: icon only. The clock, the fps / ms number and the white outline are gone, and it stays black when pressed (no green).

## 1.6.18 - shadows follow the real shape and movement of trees, plants and flags

- Tree, palm, grass, bush, flag and cable shadows now sway with the wind. The game's tree and plant shader moves the leaves with the wind, but the shadow pass drew them standing still, so the shadow no longer matched the leaves. The shadow pass now applies the same wind sway (same time, strength, gusts and direction), so leaves, trunks, grass and flags cast a shadow that matches their shape and moves with them. Both 32-bit (2.00) and 64-bit (2.10).
- 32-bit: leaf and fence cut-outs in the shadow map use a sharper texture level, so far trees keep their leaf shape instead of turning into blobs.
- Buildings, houses, posts and props still cast from their real meshes (unchanged). Players and vehicles keep Rockstar's original shadows.
- Reference: Simple Shadows by Dzeko (PC). Its d3d9.dll sets the game's FX quality to Very High (real-time shadows for all peds) and darkens the stencil shadows. Its shapes come from the game's own geometry, which this mod's shadow map already uses.

## 1.6.17 - player / vehicle shadows no longer flicker
* **Flickering CJ, ped and car shadows fixed (32-bit)**: Dynamic Shadow draws its shadow maps with the depth test set to "strictly less" (`GL_LESS`). After the pass, it put most of the game's GL state back, but not the depth test, the depth clear value or the face culling. Rockstar's real-time player / car shadows and the ground shadow decals are flat polygons on the ground, drawn at the same depth as the ground with the game's "less or equal" test. The game's render state cache thought "less or equal" was still set and did not set it again, so these shadows failed the depth test on some frames and blinked on and off. The far map is drawn every second frame, which made it worse. The depth function, depth clear value, cull face and front face are now saved and restored like everything else, as the 64-bit build already did.
* Found by following Rockstar's real-time shadow path in gta-reversed (`CRealTimeShadowManager::Update`, `CShadows::StoreRealTimeShadow` / `RenderStoredShadows`). The game's own fade rules are unchanged: a shadow fades over about 30 frames when its owner stops asking for it (for example while getting into a car).

## 1.6.16 - no doubled player / car shadow: Rockstar's own shadow for CJ and vehicles, Dynamic Shadow for the world
* **Doubled shadow under CJ and the cars fixed (both builds)**: Dynamic Shadow skipped only the vehicle paint shader and skinned meshes. Wheels, windows, other vehicle parts and the weapons / hats peds hold still went into the shadow map, so a second, fake shadow was drawn next to Rockstar's own one. Every draw of a vehicle or a ped is now tagged when the game renders it (`CEntity::Render`) and skipped. Vehicles and the player use only the game's original shadow. The map casts buildings, houses, trees, grass, posts and props. `CastVehicles = 1` still lets cars cast into the map if you want that.
* **Player shadow back (both builds)**: the game draws the player / car real-time shadow into a small square texture with the same shaders TyFMCGFX patches. Our fog, wet-road, detail and shadow uniforms are now switched off in that pass, so Rockstar's player shadow is drawn exactly as it is without the mod.
* **Far shadow map timing in the log and menu (32-bit)**: the `dynamic shadow:` log line and the Dynamic Shadow panel now show the far map size, distance, casters and its CPU time (`far=220m/1024 px casters=... x.x ms`). That is the number to check on the Medium preset.

## 1.6.15 - shadows on walls and far away, shadows sit on their caster, no cloud lines with 2x detail, overlay removed
* **Shadows on the side of buildings and hills (32-bit)**: the receiver faded the shadow to zero on any surface that faced away from the sun, and the game's prelit buildings, roads and terrain have no vertex normal. Walls, the shaded side of houses and slopes therefore never got a shadow, only flat ground did. The receiver now rebuilds the face normal from screen derivatives (the way Real Shadow Sun 2.7 does it), and a surface that faces away from the sun is in shadow. The strength is `[DynamicShadow] BackfaceShadow` (default 0.85). It is eased at a very low sun so gentle slopes do not turn black at sunrise and sunset. Alpha-tested foliage is not affected.
* **Shadow position fixed (32-bit)**: the constant depth bias was large, so shadows started a few decimetres away from the foot of poles, walls, cars and people. The receiver now uses the receiver-plane depth gradient for each filter tap plus a slope term, and the constant bias is about 2.5x smaller. Shadows now touch their caster, without acne on walls or slopes.
* **Shadows stay visible far away (32-bit)**: a second, far shadow map (cascade 2) covers `[DynamicShadow] FarDistance` metres around the camera (Low 160, Medium 220, High 300; Teni HD's stencil shadows reach 300 m). The near map blends into it over its outer 15 %. The far map is redrawn every second shadow frame, or right away when the sun moves. Its size and caster budget are `FarResolution` and `FarMaxCasters`; `FarDistance = 0` turns it off. Fog now only fades shadows where it is thick, instead of from the fog start. Casters up to 120 m outside a map square (was 80 m) still cast into it.
* **64-bit deferred shadows**: back faces are now shadowed with any sun above about 6 degrees. Before, this needed more than 20 degrees and the result was halved. The fog fade is weaker in the same way as on 32-bit.
* **Circle / arc lines in the clouds with 2x detail textures (both builds)**: DetailTextures tiled the cloud and sky textures 2x. Their soft, clamped edges then showed as thin arc and circle lines across the sky, and the tonemap made them stronger. Detail is no longer applied to blended or no-depth-write draws (clouds, sky, glass, particles), or to textures with soft alpha.
* **PerformanceOverlay removed (both builds)**: the menu entry, the `[PerformanceOverlay]` ini keys and the code are gone. Old keys are ignored.
* Research notes on Teni HD 2018, Real Shadow Sun and ZyZGfx64 are in `docs/RESEARCH_TeniHD_ZyZ.md`.

## 1.6.14 - the game's own player / vehicle shadows are back to normal, Dynamic Shadow can be turned off
* **Broken / flickering CJ and car shadows fixed (both builds)**: the SunShadows module rewrote the game's own shadow vectors (length, width, offset) every frame to follow our clamped sun / moon. That changed the shape of the vehicle and player shadows and made them flicker. SunShadows is removed completely, together with the hook on the game's real-time shadow manager. The game's own shadows are now exactly the same as without the mod. Old `[SunShadows]` ini keys are ignored.
* **Dynamic Shadow no longer darkens blended draws (32-bit)**: the game's shadow decals, glass and particles are drawn with blending. They no longer get the Dynamic Shadow darkening on top, so the game's shadows keep their normal look.
* **Dynamic Shadow can be switched off again (both builds)**: the menu toggle, `[DynamicShadow] Enabled = 0` (32-bit) / `[Shadow] Enabled = 0` (64-bit) and the presets work again. Picking a preset no longer turns it back on. When it is off, nothing is captured or drawn, and the game looks as it does without Dynamic Shadow.

## 1.6.13 - Dynamic Shadow (32-bit), flexible presets, GTA V style look, compatibility check
* **Shadow module replaced by Dynamic Shadow (32-bit only)**: the old Shadow module, its caster cache and its receiver filter are removed. The new module is `ps_dynshadow.cpp`, and the name is back to "Dynamic Shadow" in the menu, the log and the ini (`[DynamicShadow]`; an old `[Shadow]` or `[DynamicShadows]` section is read automatically). It stays always on: sun by day, moon at night.
* **Smooth and light for low-end phones**: only the casters the game draws this frame are used, so you no longer get stale, ghost or popping shadows from remembered objects. Casters are drawn nearest first with a budget per preset (`MaxCasters`: Low 900, Medium 1500, High 2500), and casters outside the shadow-map square are skipped. The receiver now uses a smooth bilinear-weighted 4-tap filter for soft, stable edges, at the same cost as the old 4-tap box. The map stays 2048 px.
* **Flexible graphics configuration for any device**: the Low / Medium / High presets now differ only in the costly passes. Low still keeps the tonemap, colour grading, FXAA, a light bloom, the vignette and Dynamic Shadow (45 m, 900 casters), so it keeps good visual quality.
* **Modular / compatibility check**: about 15 s after start, the mod lists other main graphics mods loaded into the game (Real Shadow Sun, SkyGFX, ZyZGfx, ProperGraphics, ENB / ReShade ports and similar). It writes them to the log (`compat: ...`) and shows a warning in the menu. Texture, UI and vehicle mods work fine next to TyFMCGFX.
* **New Look "GTA V style" (32-bit)**: GTA V's shaders are Rockstar's compiled DX11 bytecode inside the game files. They are not in the linked repositories: gta5-shadermanager is a tool that unpacks shaders from your own PC copy, and gta-v-data-dumps only has name lists. So this look is our own GLSL, modelled on how GTA V renders Los Santos: a neutral filmic curve, warm sun, light smog haze, moderate wide bloom, glossy wet roads, sun shafts and flare, light sharpening, and no gameplay depth of field.
* 64-bit is unchanged.

## 1.6.12 - ring arcs in the night sky fixed (lens flare), Shadow can no longer be switched off
* **The curved ring / circle marks in the sky were the lens flare, not clouds**: the flare had a "halo" pass that sampled the glow at a fixed radius around the screen centre and wrapped around the screen edges. At night the bright moon and street lights turned that into thin curved rings across the sky (your screenshot, and the "lens flare at night"). The halo and the wrap-around are removed. The flare now only runs while the sun is actually on screen, and it fades with the sun. It never runs at night.
* **Every cloud remnant removed**: the code was compared against 1.6.4 (before the 1.6.5 wind + cloud update). The last cloud enums, settings fields and the live-log slot are gone from both builds. Together with 1.6.11 (64-bit sky shader clouds removed), nothing cloud-related is left. The 1.6.5 wind code that bent the power cables was fixed in 1.6.11.
* **Why Shadow did not cast in your 1.6.11 log**: the log shows `config: Shadow Enabled=0` and `shadows: on=0`, so Shadow was switched off in the ini (the Low preset and the menu toggle could do that). Shadow is now always on. `[Shadow] Enabled = 0` is ignored, the Low preset keeps it, and the menu row cannot turn it off.
* **Fewer "all rejected" lines**: loading and menu frames only have a handful of HUD / sky draws, none of which writes depth. They are no longer logged as "no world draws captured ... all rejected", and the last shadow map stays in place, so it does not flicker.
* Target FPS stays at 30 by default (the 33.3 ms budget in the log).

## 1.6.11 - no more bent cables in the sky, Shadow always on (moon at night), 64-bit menu fix
* **Bent bright arcs in the sky (your screenshot)**: they were the overhead power / phone cables. The wind "flex" shader moved and lit them, so they bent into bright curves. This was the wind code, not leftover cloud code. Cables (`wire`, `rope`, `cable`, `telpole`, `telwire`, `telewire` models) are now drawn exactly as the game draws them. Flags, banners and wash lines still sway.
* **Last cloud code removed**: the 64-bit deferred sky shader still had the old volumetric cloud ray-march. It is gone, together with its uniforms. Nothing cloud-related is left in either build.
* **Shadow was off all night (found in your 1.6.10 log)**: from 03:57 to 06:15 the log showed "sun below the horizon - shadows off" with `ready=0`. The Real Shadow Sun log shows how it handles this: it clamps the sun between 12 and 78 degrees and uses the moon at night ("BULAN", elevation 29.8). TyFMCGFX now does the same in its own code. The sun is clamped to `MinElevation` - `MaxElevation`, the moon (the opposite of the sun) lights the night shadow at `NightStrength`, and the game's own shadows (SunShadows) follow the same sun / moon.
* **Shadow is strictly on**: when the game gives no sun vector, a fixed sun is used instead of switching off. GL errors are logged and no longer disable Shadow. If a 2048 map is not supported, it falls back to 1024 / 512 instead of turning off. At the sun / moon swap the strength dips but never reaches zero.
* **Sharper shadow**: 2048 is the new default resolution (all presets). The 32-bit map covers 60 m like RSS's first cascade. Old ini files are migrated once.
* **CJ / modpack flicker guard**: skinned models (bone uniforms or bone-weight attributes) never cast into the map, so CJ, peds and custom skinned modpack models keep their own shadow. Draws with an identity or broken object matrix (HUD, effects, some custom models) are rejected as well, the same "ident" skip RSS does.
* **64-bit: no floating button / menu / effects**: the button, the menu and the effects only show while the mod sees gameplay (RenderScene calls). If those hooks never fired, everything stayed hidden. CPostEffects::MobileRender now counts as gameplay too. If neither fires within 600 frames, detection switches off and the button, menu and effects always show (the pause menu still hides them). The log now writes a `gameplay: yes / no (...)` line on each change.
* **Menu**: Shadow has new rows: "Shadows at night (from the moon)", "Night shadow strength", "Lowest / Highest sun angle". The config log line shows the new keys.

## 1.6.10 - hotfix: 1.6.9 did not load
* **1.6.9 never started (both builds)**: the new menu-sound code called the log function under a name that does not exist in the library, so Android refused to load `libTyFMCGFX32.so` / `libTyFMCGFX64.so`. No floating menu button, no shaders and no log file were the result. The sound code no longer logs by itself (main logs the `sounds: ...` line), and the build now stops if a library has any unresolved symbol the phone cannot provide, so this cannot ship again.
* Everything from 1.6.9 is included (Shadow drawn every frame and never paused by adaptive quality, cloud module removed, trainer menu, click sounds).

## 1.6.9 - Shadow drawn every frame, cloud module removed, trainer menu, click sounds
* **Shadow froze on 32-bit (found in the 1.6.8 log)**: the adaptive quality reached level 3 (frames around 64 ms on the Mali-G57) and level 3 switched the sun shadow off. From then on the shadow draw count stayed at 2745 and the sun angle stayed stuck at -6 degrees ("sun below the horizon"), so no shadow showed. Shadow no longer depends on the adaptive level at all.
* **Shadow map drawn every frame (both builds)**: the "update every N frames" option and the motion check are gone. The map is redrawn every frame, so CJ never gets a delayed copy of his own shadow (the flicker). `[Shadow] UpdateEvery` is ignored.
* **What casts**: buildings, houses, palm trees and all trees, poles and every other world model cast into the sun shadow map. Vehicles are left out by default because Rockstar's own car shadow already exists (SunShadows turns it toward the sun); `[Shadow] CastVehicles = 1` adds them. CJ and peds keep the game's own shadow: `ReplaceGameShadows` is off and removed from the menu (on 2.00 the game's real-time shadow function is not exported anyway).
* **Cloud module removed (both builds)**: the cloud layer, its hooks, the `[Clouds]` / `[VolumetricClouds]` ini sections and the menu items are gone. The 64-bit menu page is now called Sky.
* **Menu restyled like a trainer menu**: a left panel with a dark translucent background, the title banner, small grey section labels, full-width rows (label left, value right, ON / OFF instead of check boxes), a white highlighted row, `<` Back, and a footer with hints and a page counter. Long labels shrink and clip so they never cover the value.
* **Menu sounds**: click, select, back, open (a short console-style intro swell) and close. The mod plays `files/TyFMCGFX/sounds/click.ogg`, `select.ogg`, `back.ogg`, `open.ogg`, `close.ogg` (included, replaceable with your own .ogg) and falls back to a built-in PS2-style synth if a file is missing. Audio goes through AAudio (Android 8+), no extra libraries. Settings: `[Menu] ClickSounds`, `SoundVolume`, also on the Interface page.
* **Live log**: the panel and the in-game log lines are now "wind and shadows" (the cloud line is replaced by a shadow / sun line).

## 1.6.8 - Shadow (real sun shadows), wind names, flat clouds, Feature Guide removed
* **Renamed: DynamicShadows is now Shadow (both builds)**. It is the real sun shadow (game clock + timecyc.dat). The ini section is `[Shadow]`, and an old `[DynamicShadows]` section is read and saved as `[Shadow]` automatically. New option `[Shadow] ReplaceGameShadows = 1`: while Shadow is drawing (daytime, shadow map ready), the game's old real-time ped and car shadow is skipped, so CJ gets one shadow from the sun instead of two that fight each other. At night, indoors or with Shadow off, the game's own shadow is used. The log line `sun: ...` shows `game rt shadows replaced / kept`.
* **Shadows cast again on 32-bit**: the 1.6.7 log showed capture working (about 2300 draws) but `receivers=0`. The world receivers were only built at launch when Shadow was already on. They are now always built (inactive while Shadow is off), so switching Shadow on mid-game works without a restart.
* **CJ self-shadow flicker fixed (both builds)**: the shadow map was redrawn only every N frames, so a moving CJ was shadowed by his own copy from a few frames earlier. While the camera moves (more than 4 cm per frame) the map is now redrawn every frame (every 2nd frame at adaptive level 2+).
* **Wind works on trees and plants again (both builds)**: the log showed `tree=0 plant=0 flex=0 none=1120`, because the mobile model info has no name, only a hash key. Models are now classified from the IDE loader (`CFileLoader::LoadObject` / `LoadTimeObject` give id + name) and, as a fallback, by the model key (CRC32 of the upper-case name, the same way WindShader does it), with 292 known tree, plant, flag and cable names. Cacti, dead trees and rocks stay rigid, trunks stay rigid. The wind log line adds `names: IDE / by name / by key`.
* **Clouds are a flat layer now, not a bent circle (both builds)**: the camera axes were read in the wrong order (forward and up swapped), which curved the cloud layer around the screen. They now use the game matrix rows (right, forward, up), the layer sits at 650 m with 420 m thickness and perspective, and clouds are composited at the far plane with a depth test, so they only draw on the sky. The sun-ray direction uses the same fix.
* **Clouds on 32-bit (2.00)**: `CClouds::RenderBackground` does not exist there. The mod now hooks `CClouds::Render` (the one RealClouds uses) when RenderBackground is missing. The log says `clouds: ... hooked via ...`.
* **Feature Guide removed (both builds)**: the Feature Guide page, its side button, the "?" button and the "not available on mobile" list are removed from the mod menu, and the feature list / guide tables are removed from the docs.

## 1.6.7 - no safe mode, better shadow capture
* Shadows are never switched off by a safe mode any more (a left-over guard file is only logged).
* 32-bit: world draws are captured from the game's `glDrawElements` import (like Real Shadow Sun), fixing "no world draws captured". The log shows the capture source, call count and every rejection reason.
* Adaptive quality ignores loading / rejoin hitches and only pauses effects after ~3 s of real overload.

## 1.6.6 - live wind / clouds log on the phone
* **Live log in the mod menu (both builds)**: Status > "Live log - wind, clouds, shadows" shows whether wind and clouds are active right now (green = working, yellow = waiting / off, red = not active, with the reason), live counters (wind strength, rain, sway, trees / plants / flags classified, wind shaders patched, rigid-trunk variants, clouds drawn / posted / skipped), and the last 120 lines of `tyfmcgfx_log.txt`. Filter: all lines, wind and clouds only, or just the newest status lines (wind, clouds, shadows, sun, DoF). Works even when the log file cannot be written.
* **On-screen status (both builds)**: "Show wind / clouds status on screen" (ini `[Log] ShowStatusOnScreen`, default 0) draws the two status lines in the top-left corner while playing.
* **Release zip**: only the two libraries and the `files/TyFMCGFX` assets (example LUTs; the third-party license notices are in `files/TyFMCGFX/THIRD_PARTY_NOTICES.md`).

## 1.6.5 - wind, clouds, DoF fix, real run log
* **[Wind] (both builds, new)**: trees, grass, bushes, plants, flags, banners, washing lines and cables sway in the game's wind, like the PC version. Strength and direction follow `CWeather::Wind` / `WindDir`, stronger in rain and storms, paused with the game. **Tree trunks stay rigid**: only the leaves / needles / fronds flutter, the trunk only bends a few centimetres at the top. **Cacti never move** (also Joshua trees, agave, rocks, logs, dead trees, stumps, LOD models). Settings: Enabled, Intensity, Speed, RainBoost, Trees, Plants, FlagsAndCables, LogModels. Built after studying WindShader 3.0 in Ghidra ([docs/RESEARCH_WindShader.md](docs/RESEARCH_WindShader.md)): its single global height mask is why its trunks sway like leaves. WindShader is 64-bit only; TyFMCGFX wind runs on 32-bit (2.00) and 64-bit (2.10).
* **[Clouds] (both builds, new)**: a ray-marched cloud layer drawn right after the game's sky (so buildings and trees cover it), half resolution, colours from the sun and sky (day, sunset, night), rain closes and darkens the sky, wind moves it. Settings: Enabled, Opacity, Coverage, Speed, Quality (Low / Medium / High). Built after studying the "Cloud Shader and Color correction" mod in Ghidra ([docs/RESEARCH_RealClouds.md](docs/RESEARCH_RealClouds.md)).
* **Depth of field fix (both builds)**: after a restart, rejoin or respawn, the DoF could cover the whole screen with blur instead of only far / near objects. The autofocus read the empty depth (no scene drawn yet) as "focus at the sky", and the 32-bit depth pass could be empty while real DoF was already on. Now: pixels without geometry are never blurred and never used for focus, real DoF waits until the depth pass has at least 40 world draws, focus resets after any pause longer than 0.5 s, and the blur fades in over 1.5 s. **Less blur by default**: Strength 0.5 (was 0.8), Aperture 0.6 (was 1.0), Radius 0.7 (was 1.0), smaller maximum blur radius. Old ini files that still have the old defaults get the new ones once.
* **Run log like Real Shadow Sun (both builds)**: Real Shadow Sun works and logs while the game runs, which is how we could see what it does ([docs/RESEARCH_RealShadowSun.md](docs/RESEARCH_RealShadowSun.md)). `tyfmcgfx_log.txt` now has time stamps, opens before any hook, is mirrored to logcat, keeps the previous run as `tyfmcgfx_log_prev.txt`, and logs the GPU, every setting, every hooked symbol (or MISSING), and every ~5 s of gameplay a status line for shadows, sun, DoF, wind and clouds. `[Log] Verbose = 1` logs more.
* **Shadow crash guard**: one crash during the first shadow replays no longer keeps shadows off forever. Safe mode now lasts for that one launch only, and the guard clears itself after 120 survived replays.
* **Name**: everything the player sees says TyFMCGFX. The 64-bit API header is now `src64/tyfmcgfx_api.h` (`ITyFMCGFX`, `TyFMCGFX_*` exports; the old `IProperGFX` / `ProperGFX_*` names still work as aliases). The old ProperGFX 1.4.5 / 1.5.0 zips moved to `dist/legacy/`.
* Tests: `glsl_validate` 640 variants, 0 failed. New `tools/host_wind_test.cpp`: model classification (18 cases incl. cacti, dead trees, stumps, LOD), patch / strip round trip, rigid-trunk variant; all wind and cloud shaders compile as GLSL ES 1.00 (glslang 16.7). Settings test passes, ini migration checked on both builds.
* Not tested on a phone yet: please send `files/TyFMCGFX/tyfmcgfx_log.txt` after a few minutes of play.

## 1.6.4 - bloom that shows, 32-bit SunShadows fix, shadow diagnostics, sun ray settings
* **Bloom rewritten (both builds)**: bloom was effectively invisible. On a test frame, bloom on vs off changed the picture by 0.11/255 on average. It was one small 1/8-res blur, added after a gamma-to-linear step that crushed the glow to a few percent. The adaptive quality governor also switched it off entirely once a phone fell below the frame budget. Bloom is now a wide multi-level chain: the bright pass, then a 13-tap down chain to 1/128 res (the published Call of Duty: Advanced Warfare 2014 filter with a Karis average against fireflies), then tent-filtered up steps blended back by Scatter. On the same test frame it now changes the picture by 2.0/255 on average, and by 4.3/255 on a synthetic dark test frame with lamps, a sky band and a white bar (visible glow around all three). New settings are Levels (2-6, default 5) and Softness (the threshold knee, default 0.45). Radius now sets how far the glow spreads. The governor keeps bloom on and only drops it to 3 levels.
* **SunShadows on 32-bit (fix)**: the log said "shadow vector symbols not in this game build - off". The fallback symbol names for the game's shadow vectors (`CTimeCycle::m_fShadowFrontX/Y`, `m_fShadowSideX/Y`, `m_fShadowDisplacementX/Y`, plain `float[16]` arrays in the 2.00 game) were mis-mangled (14/13/21 instead of 15/14/22 characters), so they could never be found. They are fixed, and every other symbol name in the source is now checked with `c++filt`. The log line also says which form was found (ValueProxy or arrays).
* **Shadow flicker (both builds)**: in Auto sun source, a frame where the time-cycle sun vector dropped out switched to the light-uniform direction and back. The two directions differ, so each switch turned the light matrix and made the shadows jump or flicker. The last time-cycle sun is now held for up to 90 frames (a light below the horizon still wins, so sunsets still end the shadows).
* **Shadow diagnostics in `tyfmcgfx_log.txt` (both builds)**: every change of the shadow state is written to the log (for example "no world draws captured", "camera uniform not found", "sun below the horizon", "ok"), plus a "drawing" line with casters, rejections, resolution and sun direction. On 32-bit, a status line after about 15 s of gameplay shows shadows on/off, safe mode, how many shader variants received the shadow lookup and the self-test results. Adaptive quality level changes are logged too, with what they pause. If shadows still do not show, this log will say why.
* **SunRays settings (both builds)**: new Samples (4-32, default 12), Density (how far the rays reach toward the sun, default 0.9) and Weight (ray brightness, default 1.0), next to Intensity and Decay. The defaults give the 1.6.3 look. These are the controls SA_DOX 2.0 exposes for its god rays. The values and code are our own (radial light scattering, GPU Gems 3 ch. 13).
* **Feature audit** (host test, every post-effect section on vs off): HDR, auto exposure, bloom, lens flare, grading, vignette, grain, chromatic aberration, ColorBalance, Technicolor, cel shading, outlines and VHS all change the picture as expected. FXAA, sharpen, dithering and VisualEnhance change only edges and noise, which is correct. DepthOfField in the default real-depth mode needs scene depth, so on the host test (no depth) it correctly does nothing.
* **SA_DOX 2.0** (`sabox-2-0-in-directx-3-0-graphics-style`, the release asset) was studied in Ghidra. `libSDX.so` is a 20 KB ARM32 loader ("SDX2", 2019, by Aditya Wildan) that runs a script VM (`data/script/*.x`) and swaps the game's GLSL shaders (`glShader/*.shader`). It has no license, so none of its code, shaders or textures were copied. We compared feature lists only. This version adds the features it has that we lacked and that fit (wide multi-level bloom, god ray controls). It also has SSR, SSAO, DoF, FXAA, volumetric clouds, cascaded shadows and rain on cars, which TyFMCGFX already has. Its Config.ini game tweaks (draw distance, streaming memory, FPS limit) are not graphics and are left to other mods. Motion blur is not in this version.
* Repos checked: island (MIT, a Vulkan desktop renderer, nothing fits GLES2/3 on Android), gdx-gltf (Apache-2.0) and Nadrin/PBR (MIT), both PBR references with nothing new over our GGX lighting, and 3d-game-shaders-for-beginners (BSD-3 code), a reference only. No code from them is in this version.
* Tests: `glsl_validate` also compiles the new bloom passes and the 32-bit bright/down/up strings: 0 failed. The settings, rq32, sunshadow and deferred host tests pass.

## 1.6.3 - SunShadows low-sun tuning, MudPuddles fixes
* **SunShadows low-sun tuning (both builds)**: the stretch now follows the real sun angle (cot of the elevation, relative to about 35 degrees) and eases into a softer, lower maximum (new LowSunMaxLength, default 2.0, was a hard 2.4). Long shadows get a little narrower (new LowSunWidth, default 0.85), so they read as long instead of as big blobs. The offset from the caster grows at most 1.25x, so long shadows stay at the feet and wheels. Between 7 and 2 degrees of sun height the shadow turns and fades smoothly back to the game's own shadow, instead of jumping at sunset. Both new settings are in the mod menu under SunShadows.
* **MudPuddles fixes (64-bit)**, found by rendering the deferred composite with mud off and on in the host test (software GPU, mock street scene, rain 0 / 0.8 / 1.0):
  * Wall drips also landed on curved surfaces (tree trunks, and in the game peds and cars). They now only run down flat walls.
  * Splash rings and drip streaks were thinner than a pixel at mid distance and would shimmer. They now fade out before they get that thin, and rings are no longer cut at their cell edge.
  * The muddy water barely read as brown because the sky reflection washed it out. The mud tint is stronger and mud dulls the mirror more. Mud never makes a dark road brighter.
* Tests: `host_deferred_test` has a MudPuddles section (no NaN / blown-out pixels, no frame flicker, no extra aliasing). `host_sunshadow_test` covers the low-sun curve, the cap, the displacement limit and the horizon blend.

Not touched: the loading screens, the neon join and < Spawn >.

## 1.6.2 - HUD fix, mud puddles, sun shadows, tone mapping
* **HUD / UI no longer graded (both builds)**: the post effects (grading, bloom, contrast and so on) could land on the HUD, radar, menus and text. 32-bit: the effects ran at buffer swap, after the HUD was drawn. They now run inside the frame from a render-queue command placed after `CPostEffects::MobileRender` and before the 2D pass (new `src32/ps_rq.cpp`, with a swap-time fallback if the queue layout is not recognised). 64-bit: the in-frame scene events were only sent while dynamic shadows or deferred lighting were on, so presets with shadows off (e.g. Low) fell back to swap time. They are now sent whenever the post effects are on.
* **Shadow flicker fix (both builds)**: the smoothed sun direction turned the shadow light matrix a little every frame, which defeated the texel snapping and made the edges shimmer. The light now turns in small steps (about 0.4 degrees). A frame without a sun vector no longer switches the shadows off: the last sun is held for up to 90 frames.
* **[SunShadows] (both builds)**: the game's own shadows (peds, vehicles, poles, trees) now point away from the real sun, are longer at low sun and fade out at night. Length and Width are adjustable. The idea came from studying Real Shadow Sun (`docs/libRealShadowSun.zip`) in Ghidra. That mod is closed-source with no license, so none of its code was copied. This is new code that hooks `CTimeCycle::Update`.
* **32-bit receivers**: vertex shaders that compute WorldPos in another way (e.g. compressed positions) now get the shadow receiver at the end of `main()` instead of being skipped. As a result more surfaces receive the shadow map.
* **[MudPuddles] (64-bit)**: puddles grow and dry with the rain wetness, vary in size and shape, and have muddy brown water with a dark soaked rim on roads, sidewalks and roofs. Splash rings from raindrops and drips running down walls make the environment feel alive. Settings: Enabled, Mud, Variety, Splashes, Drips. This needs the deferred composite. The 32-bit build keeps the wet darkening.
* **[ColorBalance] and [Technicolor] (both builds)**: ported from prod80's ReShade shaders (MIT), with shadows/midtones/highlights colour balance and Technicolor 3-strip. Credits are in `THIRD_PARTY_NOTICES.md`.
* **Tone mapping settings (both builds)**: the mod menu's SimulateHDR section now has Strength, White point, Contrast and Saturation for the selected tone mapper (ini: ToneStrength, WhitePoint, ToneContrast, ToneSaturation).
* Not used: Reshade-Unlocked (Windows injector, BSD-3), URTI (DirectX 12 ray tracing, PC only), ScarlettPort (Xbox port layer, no license), glsl-shaders (emulator filters, mixed licenses), GLSL (the Khronos specification) and NoodlesPlate (GPL-3 desktop editor).
* Tests: new `tools/host_rq32_test.cpp` and `tools/host_sunshadow_test.cpp`. `host_patch_test` also covers a compressed-position vertex shader. `glsl_validate`: 640 variants, 0 failed.

Not touched: the loading screens, the neon join and < Spawn >.

## 1.6.1 - crash fix, real depth of field, GTA VI style, VisualEnhance
* **Crash fix (both builds)**: 1.6.0 could crash on some Mali GPUs (SIGSEGV in `libGLES_mali` `memcpy` under `glDrawElements` while the shadow cascades replayed the frame). The replay re-issued draws whose index or vertex range no longer fit the buffers the game had since re-uploaded, and left extra vertex attributes enabled. New `common/ps_replay_guard.h` keeps a CPU copy of the 16-bit index buffers, checks every remembered draw's highest index against its vertex buffer before replaying it, skips draws it cannot prove safe, and turns off attributes 1-7 during the replay.
* **Real depth of field (both builds)**: [DepthOfField] Mode 2 (new default) uses the scene depth instead of a screen blur. It computes a thin-lens circle of confusion (near and far), auto-focuses on the centre of the screen or a fixed FocusDistance, and has Aperture control. 64-bit: a 16-tap golden-angle bokeh gather from the full-res frame with near-field spreading. 32-bit: a new half-res camera depth pass replays this frame's world draws with the main camera, then a 12-tap bokeh blur. The 32-bit depth pass does not include peds. Old ini files are moved to Mode 2.
* **GTA VI style look (both builds)**: a new Look preset built from what the public trailers show: soft ACES highlight roll-off, warm sun and teal shade, wide soft bloom, wet glossy roads, hazy sun shafts, crisp detail, gentle real DoF, 2x detail textures and VisualEnhance. These are not Rockstar's shaders, which have not been released.
* **[DetailTextures] (both builds)**: realistic 2x texture mapping. Each world texture is sampled again at 2x tiling as luminance micro-detail, plus relief shading derived from the texture. It fades out with distance. Strength and Relief are adjustable.
* **[VisualEnhance] (both builds)**: an edge-aware denoise followed by midtone luminance clarity, for a "DLSS 5-style" clean and crisp look on any phone GPU. It is an independent algorithm, not NVIDIA DLSS: DLSS 5, Streamline and the DLSS5 tools need an RTX GPU on Windows. Settings: Clarity, Denoise, Radius.
* **New tonemappers (both builds)**: AgX and PBR Neutral, ported from Google Filament (Apache-2.0). Credits are in `THIRD_PARTY_NOTICES.md`.
* **TAA (64-bit)**: the history is now read with a 9-tap Catmull-Rom filter, so still surfaces no longer soften over time. The technique comes from dlss5-video-player (MIT).
* Not added: kernel / CPU governor tweaks (android-kernel-tweaker, RvKernel-Manager, arter97 kernels). They need root and a custom kernel, which a game mod cannot change. LibertyRecomp (GTA IV, GPL-3.0) code was not copied.
* Tests: `tools/glsl_validate.py` now also compiles the 32-bit final composite (640 variants including the new tonemappers / enhance). `host_variant_test` covers the new features.

## 1.6.0 - TyFMCGFX: ZyZGfx 2.0.7 night lighting, Firestorm green menu
The new `libZyZGFX64.so` from **ZyZGfx 2.0.7** was compared against the old ZyZGFX64 build in Ghidra 12 (symbol / string diff + decompiled hooks). Its new modules were rebuilt here in our own code (64-bit only, GTA SA 2.10):
* **[DynamicLights]** - hooks on `CShadows::StoreStaticShadow`, `CShadows::StoreCarLightShadow` and `CPointLights::AddLight` collect every lamp, neon sign, building light, car lamp and point light into a 128-light pool; the 32 nearest light the world per pixel (depth-reconstructed), the 4 nearest with screen-space shadows. `ReplaceGameShadows` hides the game's flat light pools.
* **[VolumetricLights]** - `CVehicle::DoHeadLightBeam` is hooked for every car; the 8 nearest headlight cones are ray-marched through the fog. `ReplaceGameBeams` hides the game's flat beams.
* **[Moon]** - moon light, dynamic shadows that follow the moon at night, moon rays through the volumetric fog, moon glitter on the sea.
* **[NightLook] / [NightSky]** - night grade, lamp / neon halos, light in fog, extra night bloom, city glow, stars, Milky Way, shooting stars.
* **[LensGlare]**, **[WetLightStreaks]** (long reflections of lights on wet roads).
* **[Weather]** lightning lights the scene (`CWeather::LightningFlash`) and roads dry slowly after rain; **[RainOnCars]** rain beads + wet paint on vehicles.
* **[AmbientOcclusion] MultiBounce / GIQuality**, **[Performance] DrawDistance / StreamingMemory**, **[Menu] PauseGame**, **[Button] Lock** (both builds).
* Not ported: ZyZ 2.0's lit / living windows, PBR material highlights and render scale (they need ZyZ's own per-model texture tables or a lower-resolution scene target).

**New menu (both builds)** in the Firestorm *Preferences* look of `Research/images (15).jpeg`: title row with `? _ x`, *Search Settings* box (with an on-screen keyboard) that filters every page, green selected category on the left, green tabs (General / Hardware Settings / Rendering / Post Process / Depth of Field on 64-bit), green check boxes, thin green slider tracks with the value on the right, green drop-downs, Performance-Quality slider with the reset glyph, *Reset to defaults* / *OK* / *Cancel*. The 64-bit build gets a new **Night Lighting** page.
**Floating button** is now the Firestorm status-bar pill: device clock, the TyFMCGFX icon, FPS and a red end cap; it shrinks to the icon when idle.

**Renamed to TyFMCGFX**: library files, data folder, ini, log, in-game name and SAUtils entries. The public API keeps its `ProperGFX_*` functions; the AML interface is registered as `TyFMCGFX` and still as `ProperGFX`.

## 1.5.0 - deferred screen-space lighting, menu fix, new menu
* **No more effects in the main menu / pause menu / over the floating menu.** Before 1.5.0 every effect ran at buffer swap on the final image, on top of the HUD and the menus. Now the 64-bit build runs them inside the frame (after the 3D scene, before `CPostEffects::MobileRender`, the libZyZGFX64 way), so the HUD and menus stay untouched. Both builds stop the effects while `CTimer::m_UserPause` or `m_CodePause` is set.
* **New menu** in the Firestorm "Preferences" layout with plain white accents: categories on the left, tabs (General / Rendering / Post Process / Depth of Field), label / slider / value rows, presets 1-8, Reset / OK / Cancel (Cancel restores the values from when the menu opened).
* **Floating button** is a box with a vector Proper GFX symbol (gear + half-lit disc). No texture, no text. It shrinks a little when idle.
* **64-bit deferred screen-space lighting** from the scene depth (`src64/ps_deferred.cpp`, `shaders/fragment/def_*.glsl`): SSAO / HBAO / SSGI, skylight, tricoloured ambient, contact shadows, volumetric height fog with godrays through the shadow map, experimental volumetric headlights, volumetric clouds, PBR sky, aurora, SSR (wet floors + puddles), world rain puddles / ripples, falling rain, sea-floor caustics, TAA, FSR 1 style sharpening, depth-based adaptive DoF, 4 shadow cascades + PCSS + blurred soft mask.
* **Public API for other mods** (64-bit): `src64/tyfmcgfx_api.h`, see [API.md](API.md).
* Ini sections: [docs/INI.md](docs/INI.md).

![menu](docs/preview_menu_v15.png)
![button](docs/preview_button_v15.png)

## 1.4.8 - no shadows from nothing
* Only real objects cast (no clouds / water / effects / LOD models), and slopes turned away from a low sun are no longer darkened as a whole.

## 1.4.7 - shadows visible again
* 1.4.6 showed no shadows on 64-bit: the sky's camera was used for the shadow mask. The camera is now checked against the game's TheCamera like ZyZGFX64.

## 1.4.6 - deferred-only shadows, no ghosts / flicker
* 64-bit shadows are always Deferred like ZyZGFX64 (Method option removed). Trees cast their leaf shape, LOD boxes and moved / re-used meshes leave no ghost shadow, and shadows no longer pop on and off.
* Effects and the floating menu appear only in gameplay, not in the main menu or pause menu.

## 1.4.5 - shadows stuck in safe mode
* The 1.4.3 crash left the old crash-guard file behind, so shadows started in safe mode every time and "Retry" asked for a restart. The file is removed. With Method = Deferred, Retry / Medium / High switch shadows on immediately. Adaptive quality no longer turns shadows off, and the status line tells you why shadows are off.

## 1.4.4 hotfix
* Fixes the crash at game start in 1.4.3 (64-bit): the new render-queue code looked up game symbols with `dlsym` on AML's library handle, which the Android linker rejects. It now uses AML's `GetSym`.

## What's new in 1.4.3 - deferred shadows (64-bit), the libZyZyGFX64 way
1.4.2 fixed the shader compile error, but shadows still did not cast in game: the receiver code depended on being patched into every one of the game's world shaders, and on 2.10 too many of them never got it. 1.4.3 switches the 64-bit build to the technique used by **libZyZyGFX64** ([GLSL-Samples-source-mod](https://github.com/ThirtyFoxMCx00E1/GLSL-Samples-source-mod)). The game's shaders are no longer touched:
* **Readable scene depth** (`src64/ps_scene.cpp`): after every `rqTargetSelect`, if the bound target is the size of the screen (at least half of it), its depth renderbuffer is replaced by our depth texture of the same size. It is 24-bit, plus 8-bit stencil if the game had stencil. If the driver says the target is incomplete, the game's renderbuffer is put back.
* **Render-queue events**: a hook on `RenderScene` (game thread) writes one of our commands into the game's `RenderQueue` before and after it. It uses the `rqDebugMarker` command slot (the game's own markers are passed on), so our code runs on the render thread exactly when the 3D world is finished and before post effects / HUD.
* **Casters -> 2 cascades** (`shaders/vertex|fragment/shadow_depth.glsl`, GLSL ES 3.00): near 14-40 m every capture, far = Distance every 2nd capture. They use D16 depth textures with hardware compare (PCF).
* **Mask** (`shaders/fragment/shadow_mask.glsl`): each pixel's world position is rebuilt from the scene depth and its normal from the neighbouring depths. It then gets a normal-offset + slope bias, a 3x3 PCF, a back-face ramp, fog / water / underwater handling, and Tint. `shadow_apply.glsl` multiplies the mask into the scene. Everything visible receives shadows, peds included.
* New `[Shadow] Method = Deferred | InShader` (1.4.6: 64-bit is always Deferred, the setting is ignored) and `HalfResMask` (Medium preset = on). The menu shows the render-queue slot, delivered events, the scene target and its depth texture.
* Needs OpenGL ES 3.0 (every GTA SA 2.10 phone has it). The render-queue offsets are those of GTA SA 2.10 arm64 (taken from libZyZyGFX64). If the layout does not match, deferred shadows switch themselves off and say so in the menu / `propergfx_log.txt`.
* Do not run libZyZyGFX64's shadows at the same time (both replace the same depth buffer). If its depth texture is already there, Proper GFX reads it instead of replacing it.
* Repo: `Shaders/` renamed to lowercase **`shaders/`**.
* 32-bit: version bump only (C++/H, unchanged shadow method).

## What's new in 1.4.2 - shadows fixed on Mali (thanks for the log)
* **Why shadows were off:** the game writes its object shaders on ONE line (`...fcolor *= Out_Color;fcolor.xyz = mix(...)`). The shadow receiver was pasted right after a `;`, so its `#ifdef GL_FRAGMENT_PRECISION_HIGH` was not at the start of a line. Mali (and the GLSL ES spec) rejects that - `P0001: #endif directive found outside if-section` - so the self-test refused every receiver and switched shadows off for the session. Mesa accepted it, which is why the earlier PC tests passed. The block now starts on its own line (both builds; 1.3.x had the same bug).
* New regression test `tools/patch_check.sh`: patches the exact one-line shaders from the Mali log with the real patcher (32 and 64) and validates them with Khronos glslang (strict, fails the old code).
* Shader folder in the repo renamed `glsl64/` -> **`shaders/`** (`shaders/fragment`, `shaders/vertex`), still compiled into `libProperGFX64.so`.
* 64-bit menu FEATURE GUIDE rewritten with the Proper Shaders descriptions (FSR, Bloom, TAA & FXAA, Auto Exposure, AO, Shadows, SSR, Volumetric Headlights, Contact Shadows, LUT, Surface Based Reflections, HDR, Foliage Backlights, PBR Reflections) + what this build does for each.
* 64-bit: `[LUT] Folders =` (directory of the LUT; empty = files/ProperGFX + luts, relative to files/ProperGFX or a full path) next to `File =` (name with extension).

## What's new in 1.4.1
* **64-bit: all `.glsl` shaders are inside `libProperGFX64.so`.** They live in the source tree (`shaders/fragment`, `shaders/vertex`, like SAShaderL's `GTASA/files/shaders` layout) and `build.sh` compiles them into the binary. Nothing is read from or written to the phone's files folder any more; the `files/ProperGFX/shaders` folder 1.4.0 created is removed automatically. (1.4.0 loaded the copies from that folder.)
* **Floating button (64-bit):** Opacity below 0.06 is treated as 0 and nothing is drawn - an old `Opacity = 0.05` from the 32-bit range (which still drew a faint label) now becomes 0, and the slider snaps to "0 (hidden)".
* **Log fix (both):** shader / driver errors from every part of the mod now reach `files/ProperGFX/propergfx_log.txt` (before, only messages from main.cpp did).
* Verified on a PC GLES2 driver (Mesa): the full 64-bit post-process chain with every effect on, and the shadow tests (casting, receiving, unlit buildings/roads, time of day) with the built-in `shadows.glsl`.

## What's new in 1.4.0
* **Two separate source trees.** `src32/` (32-bit, C++/H only) and `src64/` (64-bit, C++/H + GLSL). Changes for one build no longer touch the other.
* **64-bit: GLSL shaders** (same idea and layout as [SAShaderL](https://github.com/ThirtyFoxMCx00E1/SAShaderL)): every post-process pass, the shadow caster and the shadow receiver code are `.glsl` files (1.4.1: compiled into the `.so`).
* **SAShaderL-compatible uniforms** in every `.glsl` (and in game shaders that declare them): `ShaderFlags`, `SunVector`, `Time`, `GameTimeSeconds`, `UnderWaterness`, `RoadsWetness`, `FarClipDist`, `EntityModel`, plus `PGFX_TimeSec`, `PGFX_Sun`, `PGFX_User0/1` (8 menu sliders).
* **New 64-bit GLSL effects**, each with menu + ini settings: `shadows.glsl` (receiver, new shadow **Tint**), `sunvector.glsl` (**sun glow** + **golden hour** from the sun vector, plus the sun rays / lens flare), `dof.glsl` (**Depth of Field** modes TiltShift / CenterFocus, **bokeh**, **underwater blur**), `custom.glsl` (last pass "rain & night mood" with 4 sliders), `tonemap.glsl`, `lut.glsl`, `fxaa.glsl`, `bloom_bright.glsl`, `blur_gauss.glsl`, `autoexposure.glsl`, `final.glsl`.
* **Floating button opacity 0 = fully invisible (64-bit only).** Label, fill and outline all follow the opacity; at 0 nothing is drawn (it still works where it is, and the SAUtils Mods menu entry opens the menu too). The 32-bit build keeps the old minimum of 0.05.
* **Folder / ini renamed:** `files/ProperShader` -> `files/ProperGFX`, `settings.ini` -> `TYFMC.ProperGFX.ini` (both builds, automatic migration).
* **LUT fixed** (both builds). Why it did nothing before: the file name was case-sensitive (`Lut.bmp` was not found), only plain 24-bit BMP and uncompressed TGA loaded (BMP with BITFIELDS / 32-bit / top-down and RLE TGA failed silently), the LUT amount defaulted to 0 and a changed file was never re-read. Now: PNG / BMP / TGA / JPG (stb_image), any size 16^3 / 32^3 / 64^3 as strip or square atlas, upside-down LUTs auto-detected, case-insensitive lookup in `files/ProperGFX/` and `files/ProperGFX/luts/`, `[LUT] Enabled / Amount (1.0) / File (auto = lut.*)`, live reload when the file changes, a LUT picker and status line in the menu. Example LUTs: `luts/warm_sunset.bmp`, `luts/sepia.png`, `luts/cinematic.tga`.
* **SAUtils** (both builds): *Mods > Proper GFX - open menu* and *Proper GFX - floating button On/Off*.

## The 64-bit shaders (shaders/)
* Edit `shaders/fragment/*.glsl` / `shaders/vertex/*.glsl` in the source, then run `./build.sh` - `tools/glsl2h.py` embeds them into `src64/ps_glsl_embedded.h` and they are compiled into `libProperGFX64.so`.
* `fragment/common.glsl` is included by every post-process pass (`#pragma include "common.glsl"`, each file at most once).
* `fragment/final.glsl` is compiled once per set of enabled features (`#define FX_BLOOM 1`, ..., `#define TM_MODE n` in front), so a disabled effect costs nothing.
* `fragment/shadows.glsl` / `vertex/shadows.glsl` are injected into the game's own object shaders (sections `//@@decl`, `//@@apply`, `//@@assign`, `//@@nl`) and test-compiled on the driver first.
* `tools/glsl_validate.py <glslangValidator>` checks every pass and 160 `final.glsl` variants as GLSL ES 1.00.

## Build
`./build.sh /path/to/android-ndk` (r24+) -> `dist/libProperGFX32.so` + `dist/libProperGFX64.so`. It regenerates `src64/ps_glsl_embedded.h` from `shaders/` first.

## Quality tiers (menu > PRESET)
| Tier | For | Shadows | Bloom | Sun rays | Other |
|---|---|---|---|---|---|
| **Low** | low-end phones - fast and smooth | **off** | off | off | FXAA light, no Auto Exposure / CAS / vignette |
| **Medium** | mid-range phones | **on** (1024 px, 80 m, every 4th frame) | on | on | Auto Exposure, CAS, vignette |
| **High** | flagship phones (Galaxy S Ultra class) | **on** (2048 px, 100 m, every 2nd frame) | on | on | + lens flare, bigger bloom |

Picking Medium or High turns shadows on and clears shadow safe mode; Low turns them off. Shadow receivers are compiled into the game's shaders when the game starts, so if you launch on Low and then pick Medium/High, restart the game once (the menu tells you).

## What's new in 1.3.2 - the crash is fixed (thanks for the crash log)
The AML crash log from a realme / Mali phone showed `SIGILL` in `RQ_Command_rqBuildShader`: the game builds every shader on the render thread and executes a trap instruction when a shader fails to compile or link (it retries once with a precision tweak). A patched shader pair was rejected by the Mali driver, the game died, and the crash guard then (correctly) put shadows in SAFE MODE.
* **Driver self-test.** Every patched shader pair is now compiled and linked once on the real driver *before* the game builds it (hook on `ES2Shader::Build`). If the driver rejects it, the mod steps down: simpler shadow patch (no N.L) -> cel/wet patch without shadows -> the game's own shader. A rejected shader can no longer crash the game. If another shader mod rewrote the strings after ours, our shadow text is recognised and stripped.
* **Log file.** The first failures are written with the driver's error message and the full patched source to `files/ProperGFX/propergfx_log.txt` (also logcat `ProperShader`). The menu shows `Shader self-test: N tested, N ok, N simplified, ...`. If shadows still do not show, **send me that file**: it contains exactly what the driver complained about.
* Old guard files (1.3.0 / 1.3.1) are deleted at start - they were tripped by this crash - and the guard is now `shadow_guard_v132.txt`.

## What's new in 1.3.1 (shadow fix build)
* **Shadow casters are remembered across frames.** The game only draws what is in view, so v1.3.0 lost the shadow of a building the moment you turned away from it (sun behind you = almost no shadows in front of you). A mesh seen at the same place in two capture frames is treated as static and keeps casting for up to 3 minutes while it is out of view. If it should be in view but the game stopped drawing it (moved away, removed) it is forgotten after 3 captures, so there are no ghost shadows; buffers that changed size are dropped.
* **Only the main scene counts.** The game also renders its own passes (ped shadow, reflections) with the same shaders; draws are now grouped by render target and only the one with the most world draws casts. The menu shows how many were ignored.
* Menu / logcat show remembered casters, kept-out-of-view casters and ignored draws.

## What's new in 1.3 - dynamic shadows fixed

**Why 1.2 shadows did not show.** The shadow *map* was fine, but the *receiver* (the code that darkens a pixel that is in shadow) was only added to shaders that have
normals **and** the directional light. Most of GTA SA's map - buildings, roads, terrain - uses **unlit prelit shaders** (vertex colours, no normals, no light), so
those shaders were skipped and nearly nothing could receive a shadow. Only a few lit objects (some props, vehicles) did.

**Fixes in 1.3**
* Shadow receivers now work on **unlit prelit shaders** (they only need the world position), and still use N.L on lit shaders. Water, the vehicle reflection pass and skinned peds are skipped as before.
* **Shadow strength follows `timecyc.dat`** (`TimecycStrength = 1`): the game's own `CTimeCycle::m_nShadowStrength` table (the `Shdw` column) is blended by hour and weather exactly like the game does, bounded to 0.64-1.0x so it can only soften, never remove, shadows. The menu shows the raw value.
* Sun direction now comes from the game's **time-cycle sun vector** (`CTimeCycle::m_VectorToSun`, what the sun disc uses) with the light uniform as fallback (`SunSource = Auto | TimeCycle | Light`). It still follows the game clock / TimeSync.
* **Slope-aware bias** that follows the sun height (flat ground at a low sun no longer stripes) - needed because unlit shaders have no normal to fade by.
* **Safe mode no longer carries over from 1.2.** 1.2 left `shadow_guard.txt` behind on almost every launch and 1.3 initially read the same file, so it could start in SAFE MODE (Casters 0, 'shadows are off'). 1.3 deletes the old file and uses `shadow_guard_v13.txt`.
* **Crash guard fixed.** 1.2 only cleared its guard file after 900 *successful* replays; quitting early, or any setup where nothing was replayed, left the file behind and silently switched shadows off for every later launch. Now it clears after 600 replayed frames (or ~1 minute of rendering), can be disabled (`CrashGuard = 0`), and the menu shows a **Retry shadows** button when safe mode is active.
* New uniforms are pushed into the shader that is already bound at the end of each frame (1.2 could leave the most-used shader on stale values until the game happened to re-select it).
* **Diagnostics:** the menu (Shadow) and `adb logcat -s ProperShader` now show captured / rendered / skipped casters *with the reason*, how many shader variants carry the receiver, the sun vector and where it came from. If shadows ever look wrong, a screenshot of that block tells what is happening.

## Troubleshooting shadows
1. Menu > Shadow: *Receivers* must be > 0 after you have driven around a bit, *Casters* must show a few hundred captured / rendered. Status line says what is wrong.
2. "SAFE MODE" in the status: a previous launch did not finish. Pick **Medium** or **High** (or tap **Retry shadows**), then restart the game once. (`CrashGuard = 0` in settings.ini turns the guard off.)
3. Casters captured = 0: the draw hook did not run. Casters skipped lists the reasons (blend / no depth write / client-side indices / vertex format ...).
4. `adb logcat -s ProperShader` prints a `shadows:` line every ~2 s with the same numbers.
5. Slow phone: Quality Low (512 px, 55 m, every 6th frame) or `ShadowEvery` higher; the adaptive governor halves the shadow update rate at level 2 and stops shadow rendering at level 3.

## Install
1. Copy the `.so` that matches your game to your AML mods folder (e.g. `/sdcard/Android/data/com.rockstargames.gtasa/mods/`).
2. Start the game. The mod creates / updates `files/ProperShader/settings.ini`.
3. Optional LUT: `files/ProperShader/lut.bmp|tga` (256x16 strip).
4. `files/ProperShader/disable.txt` (empty file) -> mod does nothing.

## Verified here / not verified (1.3)
Verified: both libraries build (NDK r30, `build.sh`); on a software GLES2 driver (Mesa) the **real game shader lines** - lit *and* unlit variants - take the patch, compile and link; the shadow lands behind a house and a tree at 45 / 30 / 15 degrees sun height,
open ground and the sun-facing wall stay lit (no acne), alpha-cut foliage corners cast nothing, the shadow swings with the clock and fades at night; world / settings / UI host tests pass. From the disassembly of **both** `libGTASA.so` files: the draw stream layout
`{mode, count, offset}` (0x10 bytes on 64-bit, 0xC on 32-bit), that `glDrawElements` is only ever called from `rqDrawIndexed`, that the game does not use VAOs, and that `RQShader::BuildSource`'s output pointers are hashed and `strdup`'d by the caller (so swapping them is safe).
**Not verified (no device):** that capture/replay behaves identically inside the running game on your GPU, real-GPU cost, and the look/bias on real map geometry - expect a tuning round on `Bias`/`Strength`. Use the menu numbers + logcat line above to report what you see.

## Build
`./build.sh /path/to/android-ndk-r30` -> `dist/libProperGFX32.so`, `dist/libProperGFX64.so` (or `ndk-build` with `jni/`). Host tests in `tools/`.

## Credits
Dear ImGui (MIT) - AndroidModLoader headers (MIT, RusJJ) - FXAA 1.0 (T. Lottes, public domain) - FidelityFX CAS idea (AMD, MIT) - ACES fit (K. Narkowicz) - Lottes tone-mapper.
Proper Shaders is by Junior_Djjr / Jessica Natalia; this mod is unaffiliated.
