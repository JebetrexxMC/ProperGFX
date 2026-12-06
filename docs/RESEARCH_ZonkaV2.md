# OOS Zonka Shaders V2 Update - study notes (TyFMCGFX 1.6.20 "Other Render")

The package uploaded to docs/ ("OOS Zonka Shaders V2 Update.7z") was opened to learn what the effects do. It contains
ooshadefx .fx shaders, textures, a preset ini and libOOS_ZonkaFX(64).so.

## Licence

The ooshadefx EULA forbids re-uploading the shaders "in whole or in part" and forbids reverse engineering them. For that reason:

- no .fx code, texture, preset or binary from the package is copied into TyFMCGFX;
- only the public behaviour was used as a reference: the effect names, their order, which settings each effect has, and which game
  data (sun, rain, wet roads, water, vehicle lights) the effect reacts to;
- every effect is written from scratch in GLSL ES 1.00 (common/ps_otherfx_impl.h), like the earlier SA_DOX-inspired work.

## Order

Stars, SkyDome, GodRays, RainSplash, RainReflection, Fog, WaterFX, VehicleLights, MXAO, SSGI, BloomDOF, MotionBlur, LUT, Finish,
Tonemap, Vignette. The order is fixed:

- sky effects (stars, clouds) only touch sky pixels and must come before anything that reads the sky colour (god rays, reflections, fog);
- the rain reflection reads the scene that already has the sky and the rain ripples, then fog is applied over it, then water;
  putting water before the reflection made the reflection reflect the water effect itself (the conflict the user reported);
- AO / GI darken the lit scene before bloom, so bloom does not glow from occluded corners;
- DOF and motion blur work on the HDR-ish scene, LUT / Finish / Tonemap grade the final colour, the vignette is last.

## Passes (GL)

P_SKY (stars + clouds) -> P_RAYMASK + P_RAYBLUR at 1/4 res -> P_AO + P_AOBLUR at 1/2 res -> P_SURF (god rays, splash, rain
reflection, fog, water, vehicle lights, AO/GI apply) -> P_BRIGHT + P_BLUR (bloom, DOF) -> P_FINAL (DOF, motion blur, bloom, LUT,
Finish, Tonemap, Vignette). Only the passes of enabled effects run; each pass is one shader variant chosen by #define.

## 1.6.21 change

Stars, SkyDome and GodRays were removed on request (the sky layer read as a flat fake skybox). P_SKY, P_RAYMASK and P_RAYBLUR
are gone; the chain is now 13 effects: RainSplash .. Vignette. The old Post Process vignette was removed so only the Other Render
one remains.
