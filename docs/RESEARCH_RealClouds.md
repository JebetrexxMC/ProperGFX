# Research: Cloud Shader and Color Correction (`Research/Cloud Shader and Color corection.zip`)

The package contains `arm64-v8a` and `armeabi-v7a` builds of a cloud mod (credits inside: GoodDoni / Afrnsyaw), a "MY configs" zip and a SkyGFX recommendation. It was studied with Ghidra 12.2 (decompiler export of both builds) and string dumps. It has no license, so **no code or GLSL was copied**; TyFMCGFX's clouds are new code (`common/ps_clouds.h`).

| File | ABI | SHA-256 |
|---|---|---|
| cloud mod, arm64-v8a | GTA SA 2.10 | `36441deae293a530455e199353ac246fe83d108df3a24d3367f6c1a419b5d33b` |
| cloud mod, armeabi-v7a | GTA SA 2.00 | `6f365b6f24576271bf7db108575074987334e9eae2deb7b9e2d500e8a6f653a8` |

## How it works
* It draws **one full-screen cloud program** right after the game's sky background, so buildings and trees drawn later cover the clouds without any depth read.
* Uniforms: an inverse view-projection (`uBinv`) to turn each pixel into a view ray, camera position (`uCam`), sun direction and colour (`uSunDir`, `uSunCol`), sky top / bottom colours (`uSkyTop`, `uSkyBot`), cloud layer heights (`uCloudLow`), fog (`uFog`) and three option vectors (`uOptA/B/C`: coverage, density, speed, ...).
* Three quality levels (0/1/2) change the number of ray-march steps.
* It renders at a **lower resolution** and composites the result over the sky, which is why it is cheap enough for phones.
* Colours come from the game's own sky / sun state every frame, so it follows the time of day and the weather.

## TyFMCGFX [Clouds] (1.6.5, both builds)
* `CClouds::RenderBackground` is hooked (`_ZN7CClouds16RenderBackgroundEssssssss`). On the game thread it takes a snapshot: camera matrix (`TheCamera`), FOV / aspect, `CTimeCycle` sun vector, wind, rain and the sky colours passed to `RenderBackground`. The draw is posted to the render queue (32-bit `PSRQ_CLOUDS`, 64-bit `PS_EV_CLOUDS`) so it runs on the render thread at the right point in the frame.
* Render thread: a half-resolution RGBA8 target, a GLES2 ray-march over a cloud slab (Quality 0 = flat layer, 1 = 5 steps, 2 = 8 steps) with value-noise fbm, sun-lit edges, sunset tint, rain closes and darkens the sky, wind drifts the layer. Composited with premultiplied alpha. Everything is re-created after a GL context loss.
* Settings `[Clouds]`: Enabled, Opacity (0.6), Coverage (0.5), Speed (1.0), Quality (1). Status in `tyfmcgfx_log.txt` ("clouds: hooked / posted / drawn").
* On 64-bit the older `[VolumetricClouds]` deferred pass still exists (off by default); use one or the other.
