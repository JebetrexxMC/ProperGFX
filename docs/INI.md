# TyFMCGFX.ini: sections added in 1.5.0, 1.6.0 (64-bit) and 1.6.5

The settings file is `files/TyFMCGFX/TyFMCGFX.ini` (1.4-1.5: `files/ProperGFX/TYFMC.ProperGFX.ini`, moved and renamed automatically on the first 1.6.0 launch). The mod writes every key with its default the first time it runs. All of these can also be changed in the menu and through the [API](../API.md).

| Section | Key | Default | Meaning |
|---|---|---|---|
| Deferred | Enabled | 1 | Master switch of all screen-space lighting below |
| Deferred | HalfRes | 1 | AO / GI / volumetrics at half resolution (bilateral upsample) |
| AmbientOcclusion | Enabled / Mode | 1 / HBAO | `SSAO`, `HBAO` or `SSGI` (HBAO + one indirect colour bounce) |
| AmbientOcclusion | Radius / Intensity / GlobalIllumination | 1.2 / 0.85 / 0.6 | Radius in metres, strength, SSGI bounce strength |
| Skylight | Enabled / Strength | 1 / 0.55 | Sky occlusion (large-scale AO on the sky ambient only) |
| AmbientLighting | Enabled / Strength | 1 / 0.30 | Tricoloured ambient: sky / horizon / ground by the surface normal |
| ContactShadows | Enabled / Length / Strength | 1 / 0.8 / 0.6 | Short screen-space shadow rays toward the sun |
| VolumetricFog | Enabled / Density(.Day/.Night) / HeightFalloff / Godrays | 1 / 0.30, 0.45 / 0.35 / 0.8 | Height fog + god rays through the shadow map |
| VolumetricHeadlights | Enabled / Strength | 0 / 0.6 | Experimental: light cones of the player's vehicle at night |
| PBRSky | Enabled / Blend | 0 / 0.45 | Rayleigh / Mie sky from the sun vector, blended over the game's sky |
| Aurora | Enabled / Strength | 0 / 0.6 | Borealis on the night sky |
| SSR | Enabled / Strength / DrySurfaces | 1 / 0.55 / 0.12 | Screen-space reflections (wet floors, puddles, flat shiny surfaces) |
| WorldRain | Enabled / Puddles / Ripples | 1 / 0.6 / 0.6 | Puddles and ripples on upward surfaces while it rains |
| RainFall | Enabled / Intensity | 1 / 0.5 | Falling rain streaks |
| WaterCaustics | Enabled / Strength | 1 / 0.6 | Caustics projected onto the sea floor |
| TAA | Enabled / Blend | 0 / 0.86 | Temporal anti-aliasing (history weight) |
| FSR | Enabled / Sharpness | 0 / 0.35 | FSR 1 style edge reconstruction + RCAS sharpening |
| Shadow | Cascades | 2 | 2 or 4 shadow cascades |
| Shadow | PCSS | 1 | Contact-hardening soft shadows (blocker search) |
| Shadow | SoftMaskBlur | 1 | Gaussian blur of the shadow mask |


## Added in 1.6.0 (ported from ZyZGfx 2.0.7)

| Section | Key | Default | Meaning |
|---|---|---|---|
| DynamicLights | Enabled / Strength / Range | 1 / 1.0 / 1.0 | Street lamps, neon, building lights, car lamps and point lights (`CShadows::StoreStaticShadow`, `StoreCarLightShadow`, `CPointLights::AddLight`) light the world per pixel, the 32 nearest each frame |
| DynamicLights | Shadows / ShadowDebug | 1 / 0 | Screen-space shadows of the 4 nearest lights / tint lit areas |
| DynamicLights | ReplaceGameShadows | 0 | Skip the game's flat additive light pools (type-2 static shadows) |
| VolumetricLights | Enabled / BeamStrength / ReplaceGameBeams | 1 / 0.8 / 0 | Headlight cones of every car (`CVehicle::DoHeadLightBeam`), ray-marched through the fog (8 nearest) |
| LensGlare | Enabled / Strength | 1 / 0.6 | Star streaks on bright lights |
| WetLightStreaks | Enabled / Strength | 1 / 0.8 | Long vertical reflections of lights on wet roads |
| Moon | Light / LightStrength | 1 / 0.5 | Directional moon light at night |
| Moon | Shadows / ShadowStrength | 1 / 0.55 | Dynamic shadows follow the moon at night |
| Moon | Rays / RaysStrength, Glitter / GlitterStrength | 1 / 0.5, 1 / 0.6 | Moon god rays through the fog, moon glitter on the sea |
| NightLook | Enabled / Contrast / Exposure / ColourShift | 1 / 1.08 / 0.15 / 0.35 | Night grade (blue shift, contrast, exposure) |
| NightLook | Bloom / LampGlow / NeonGlow / FogGlow | 0.3 / 0.5 / 0.45 / 0.5 | Extra night bloom, halos around lamps / neon, light in-scatter in fog |
| NightSky | CityGlow / CityGlowStrength | 1 / 0.5 | Orange city light on the night sky and clouds |
| NightSky | Stars / StarsStrength / MilkyWay / ShootingStars | 1 / 0.7 / 0.5 / 0.5 | Procedural night sky |
| AmbientOcclusion | MultiBounce / GIQuality | 1 / 1 | GTAO multi-bounce; GI sample count 0 low / 1 medium / 2 high |
| Weather | Lightning / LightningStrength | 1 / 0.8 | Lightning flashes light up the world (`CWeather::LightningFlash`) |
| Weather | Drying / DryingTime | 1 / 90 | Roads dry slowly after rain (seconds) |
| RainOnCars | Enabled / Quality | 1 / 1 | Rain beads and wet paint on vehicles (0 medium / 1 high / 2 ultra) |
| Performance | DrawDistance | 1.0 | Far-clip multiplier (clamped 50-5000 m, like ZyZ) |
| Performance | StreamingMemory | 0 | Streaming memory in MB (0 = game default), applied at load |
| Menu | PauseGame | 0 | Pause the game while the menu is open |
| Button | Lock | 0 | The floating button can not be dragged (both builds) |

LUT (unchanged since 1.4.2): `[LUT] Folders =` is the folder (empty = `files/TyFMCGFX` and `files/TyFMCGFX/luts`), and `File =` is the file name with its extension, for example `File = warm.png`.

Quality presets (Low / Medium / High / Ultra) set these too: Ultra turns on 4 cascades, PCSS, full-resolution SSGI, volumetric clouds, the PBR sky and TAA.

## Added in 1.6.5 (both builds)

| Section | Key | Default | Meaning |
|---|---|---|---|
| Wind | Enabled | 1 | Wind on vegetation, flags and cables (needs WorldShaderPatches = 1) |
| Wind | Intensity / Speed / RainBoost | 1.0 / 1.0 / 1.0 | Sway size, sway speed, extra strength in rain / storms |
| Wind | Trees / Plants / FlagsAndCables | 1 / 1 / 1 | Per kind; tree trunks are always rigid, cacti never move |
| Wind | LogModels | 0 | Write every classified model name to the log |
| Log | Verbose | 0 | 1 = more detail in `tyfmcgfx_log.txt` |
| Log | ShowStatusOnScreen | 0 | 1.6.6: wind / clouds status lines drawn top-left while playing (also in the menu: Status > Live log) |
| DepthOfField | Strength / Aperture / Radius | 0.5 / 0.6 / 0.7 | New, softer defaults (were 0.8 / 1.0 / 1.0; old defaults are replaced once) |

Log: `files/TyFMCGFX/tyfmcgfx_log.txt` (previous run: `tyfmcgfx_log_prev.txt`).

## Changed in 1.6.9

The `[Clouds]` and `[VolumetricClouds]` sections were removed together with the cloud module (old keys in an existing ini are ignored). `[Shadow] UpdateEvery` and `[Shadow] ReplaceGameShadows` are no longer used: the shadow map is drawn every frame, and the game's own car / ped shadows are always kept.

| Section | Key | Default | Meaning |
|---|---|---|---|
| Shadow | CastVehicles | 0 | 0 = cars are left to Rockstar's own car shadow (turned to the sun by SunShadows); 1 = cars also cast into the sun shadow map |
| Menu | ClickSounds | 1 | Menu click / open / close sounds (`sounds/*.ogg`, or the built-in PS2-style synth when a file is missing) |
| Menu | SoundVolume | 0.8 | Volume of the menu sounds (0 - 1) |

## Changed in 1.6.11

The light direction now works like Real Shadow Sun: the sun is clamped between `MinElevation` and `MaxElevation`, and at night the shadow comes from the moon, so Shadow is never switched off by the clock. An ini from 1.6.10 or older is migrated once: `Resolution` becomes 2 (2048) and the new keys get their defaults. `MinSunElevation` is no longer used. `[Wind] FlagsAndCables` now only moves flags, banners and wash lines: power and phone cables are drawn exactly as the game draws them.

| Section | Key | Default | Meaning |
|---|---|---|---|
| Shadow | Resolution | 2 | 0 = 512, 1 = 1024, 2 = 2048 (new default) |
| Shadow | MinElevation | 12 | Lowest sun angle in degrees used for the shadow (no endless shadows at sunrise / sunset) |
| Shadow | MaxElevation | 78 | Highest sun angle in degrees (no tiny shadows at noon) |
| Shadow | MoonMaxElevation | 60 | Highest moon angle in degrees at night |
| Shadow | ShadowsAtNight | 1 | 1 = moon shadows at night, 0 = no Shadow at night |
| Shadow | NightStrength | 0.6 | Darkness of the moon shadow (0 - 1) |

## Changed in 1.6.13 (32-bit)

The shadow section is now `[DynamicShadow]`. An existing `[Shadow]` or `[DynamicShadows]` section is read and saved as `[DynamicShadow]` automatically. All keys are the same as before, plus:

| Section | Key | Default | Meaning |
|---|---|---|---|
| DynamicShadow | MaxCasters | 1500 | Most casters drawn into the map, nearest first (200-5000). The presets set it to Low 900, Medium 1500 and High 2500. Lower is faster on low-end GPUs. |
| General | Look | 0 | New value `GTA V style` (index 8). |

`Enabled = 0` is still ignored, because Dynamic Shadow is always on. The 64-bit build keeps `[Shadow]`.

## Changed in 1.6.14

* `[SunShadows]` is removed. The game's own CJ / car / object shadows are not changed any more, and the old keys are ignored.
* `[DynamicShadow] Enabled` (32-bit) and `[Shadow] Enabled` (64-bit) work again: `0` turns the shadow off. The presets do not change it.

## Changed in 1.6.15

| Section | Key | Default | Meaning |
|---|---|---|---|
| DynamicShadow | FarDistance | 220 | Metres covered by the far shadow map around the camera (0 = off, otherwise from 1.5x `Distance` up to 400). Presets: Low 160, Medium 220, High 300. |
| DynamicShadow | FarResolution | 1 | Far map size: 0 = 512, 1 = 1024, 2 = 2048. |
| DynamicShadow | FarMaxCasters | 1800 | Most casters drawn into the far map (200-5000). Presets: Low 900, Medium 1800, High 3000. |
| DynamicShadow | BackfaceShadow | 0.85 | How dark surfaces facing away from the sun get (walls, the far side of buildings and hills), 0-1. |

* `[PerformanceOverlay]` is removed. Old keys are ignored.
* DetailTextures is no longer applied to clouds, sky, glass or particles.

## Changed in 1.6.30 (`files/TyFMCGFX/otherrender.ini`, `[RainReflection]`)

| Key | Default | Meaning |
|---|---|---|
| Strength | 1 | Reflection strength (0-2). |
| Fresnel | 4 | Fresnel sharpness (1-8). |
| SkyAmount | 0.25 | Sky reflection where the rays find nothing. |
| Darken | 0.35 | Wet ground darkening. |
| MaxDistance | 160 | Metres where the mirror fades out. |
| RayLength | 80 | Ray length in metres. |
| Rays | 40 | Ray steps 4-64. More is sharper, fewer is cheaper. First run: low GPU 16, mid 28, high 48. |
| KeepWet | 0 | Wetness kept when it is dry. |
| Mirror | 0.35 | Base reflectance (F0). |
| Blur | 0 | 0 = sharp mirror, up to 1 = soft. |
| Refine | 5 | Binary refine steps on a hit (0-8), for sharp edges. |
| Thickness | 1.2 | Object thickness (m); rays pass behind thinner things. |
| FadeIn | 15 | Seconds to fade in when rain starts. |
| FadeOut | 40 | Seconds to fade out after the rain stops. |
| GroundMask | 1 | Only on the game's ground (from `CWorld::FindGroundZFor3DCoord`). |
| GroundTol | 0.35 | Ground height tolerance (m). |
| ShowMask | 0 | Debug: paint the ground mask red. |

## Changed in 1.6.31 (`files/TyFMCGFX/otherrender.ini`)

`[WaterFX]` is removed (ignored, always off). New `[StormLight]`:

| Key | Default | Meaning |
|---|---|---|
| Enabled | 1 | Storm light on / off. |
| Strength | 1 | Overall strength (0-1.5). |
| SunCut | 0.85 | How much of the sun light and the sun shadows a full storm removes. |
| Darken | 0.28 | Darker world in a storm. |
| Desaturate | 0.4 | Less colour. |
| CoolTint | 0.5 | Cool grey-blue tint. |
| Highlights | 0.65 | Pull the sun-lit highlights of the prelit buildings / trees / grass down. |
| BloomCut | 0.75 | Bloom, sun rays and lens flare removed in a storm. |
| FadeTime | 25 | Seconds (real time) to fade in / out. |
| Cloudy | 0.45 | Storm amount in the cloudy weathers. |
| Foggy | 0.6 | Storm amount in fog and sandstorm. |
| RainGain | 2.5 | Falling rain x this = storm amount (weather mods). |
| Lightning | 1 | Lightning flash light. |
| SkyGrey | 0.5 | Grey sky in a storm. |
| WindBoost | 0.6 | Stronger wind in storms. |
