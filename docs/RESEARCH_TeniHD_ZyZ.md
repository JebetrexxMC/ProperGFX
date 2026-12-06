# Shadow research for 1.6.15: Teni HD 2018, Real Shadow Sun, ZyZGfx64

This note covers what was read from the reference files in `docs/` and the repo root, and what TyFMCGFX took from them. No code was copied. Only the behaviour, the ini values and the shader ideas were used.

## Files compared

| File | What it is | How it was read |
|---|---|---|
| `docs/213395-teni-hd-2018-gtasa_manual.zip` | DK22Pac "Shadows" v2.0.0 plugin (PC) with Teni HD settings: `shadows.asi`, `shadows.ini`, `shadows_pixel.fx`, `shadows_pixel_stencil.fx` | ini and .fx read directly. The .asi is packed with ASPack, so only its strings were read. |
| `docs/libRealShadowSun.zip` | Real Shadow Sun 2.7, `libRealShadowSun.so` (armv7) | static strings and the GLSL it injects into the game shaders |
| `zyzzgfx v2.0.7z` | ZyZGfx 2.0, `libZyZGfx64.so` (arm64) | static strings, symbol names, GLSL fragments |
| `libSDX.so` | - | not in the repo or the uploads, so not compared |

## Teni HD 2018 (shadows.ini / .fx)

* Stencil shadows: `MaxShadows = 500`, `MaxDistance = 300`, colour alpha `150` (about 0.59 darkening).
* Real-time shadows: `MaxDistance = 100`, `ShadowIntensityNightFactor = 0.2`, `ShadowIntensityCloudsFactor = 0.4`, `CombineRealTimeShadowsWithStencil = 1`.
* Pixel shader: `(1 - color.rgb) * color.a * tex.r`. This is a plain multiply darkening with the shadow colour, so there is no hard black.

Used in 1.6.15: the far shadow distance on High is 300 m (the Teni stencil reach), with about 100 m of sharp real-time shadow near the camera, and the darkening stays a multiply, not a black fill.

## Real Shadow Sun 2.7 (receiver GLSL strings)

* When the game shader has no vertex normal, the receiver builds a face normal from `dFdx` / `dFdy` of the world position (`RSS_FaceN`) and flips it toward the camera.
* It uses a receiver-plane depth gradient (`RSS_Grad`, clamped to +-8) that is applied to each tap of a 3x3 PCF.
* Bias: `max(k * (1 - ndl), min)`. The light term is `amt *= clamp(ndl * 4)`, so surfaces facing away from the sun are shadowed.
* Two cascades (`LightVP2`, `ShadowMap2`) blend over a 12 % edge. Depth is packed into RGBA. Alpha-tested casters use `discard`.

Used in 1.6.15 (32-bit receiver): the derivative face normal, the per-tap receiver-plane gradient, the slope bias, back-face shadowing, and a second (far) map that blends over the outer 15 % of the near map.

## ZyZGfx64 2.0

* It has a deferred shadow module with cascades and a mask pass (TyFMCGFX 64-bit already works this way since 1.5.0), plus contact shadows.
* CloudWorks draws its own clouds and hides the game's `CClouds::Render` through a GOT hook.
* It skips the game's shadow sprites inside the near map.

Used in 1.6.15 (64-bit mask): back faces are shadowed at a lower sun height and no longer halved. The fog fade is weaker. The game's own clouds are kept, and the detail-texture lines on them are fixed at the source (see below).

## Bugs confirmed in 1.6.14

1. 32-bit: `ps_amt *= smoothstep(0, 0.35, N.L)` set the shadow to 0 on surfaces facing away from the sun. Prelit world shaders have no normal, so walls and sides never showed a shadow.
2. 32-bit: the constant bias (0.12 m + 1.3 texels + cot term) pushed the shadow start away from the caster.
3. 32-bit: one 45-80 m map plus a linear fog fade from the fog start, so there were no shadows further away.
4. Both builds: DetailTextures sampled cloud and sky textures at 2x UV. Their soft, clamped edges wrapped into arc and circle lines across the sky (see `Screenshot_20261202-205014.png`), and the tonemap boosted them.
5. 64-bit: the mask only shadowed back faces with the sun above about 20 degrees, then halved the result.
