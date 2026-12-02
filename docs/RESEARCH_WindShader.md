# Research: WindShader 3.0 (`Research/libWindShader.zip`)

`libWindShader.so` 3.0 is an AML mod for GTA SA 2.10 (arm64-v8a only, there is no 32-bit build in the zip). It was studied with Ghidra 12.2 (full decompiler export) and string dumps. No license, so **no code or GLSL was copied**. TyFMCGFX's wind (`common/ps_wind.h`) is new code and works on **both** 2.00 (32-bit) and 2.10 (64-bit).

| File | ABI | SHA-256 |
|---|---|---|
| `libWindShader.so` 3.0 | arm64-v8a | `f5156aa33ff84dec132f29eb8561ef496ae1c343e693ea6af8306c62103688cc` |

## How it works
1. **Tags vegetation draws.** It hooks the model render callbacks and `EmuShader::EvaluateRenderFlags`: while a tree / plant atomic is drawn it sets an extra bit in the shader flags, so the game builds (and caches) a separate shader variant for vegetation.
2. **Patches that variant's vertex shader** at `RQShader::BuildSource`: after the world position is computed it adds a sway offset.
3. **The sway**: noise from its `WindParams` uniform (time, strength) plus the object's world position (`ObjMatrix[3].xy`) and the vertex position, multiplied by a height mask `clamp((Position.z - WindZ.x) * WindZ.y, 0, 1)`.
4. Log file `WindShader.log`.

**Why tree trunks swayed like leaves:** the height mask uses one global `WindZ` for every model, and it applies the same flutter to all vertices above it. A trunk vertex 6 m up moves exactly like a leaf at 6 m. Grass and flags are not separated from trees, and cacti are tagged like any other plant.

## TyFMCGFX [Wind] (1.6.5, both builds)
* **Classification per model** (`pswind::KindFromName`, from `CModelInfo` name + special type, cached per model id):
  * Tree: palms, pines, firs, redwoods, cedars, birches, willows, `sm_veg`, any `tree` model.
  * Plant: grass, bushes, ferns, flowers, weeds, reeds, shrubs, hedges, ivy, scrub, seaweed, crops, hay.
  * Flex: flags, banners, wires, ropes, cables, washing lines, cloth, bunting.
  * **Never**: cacti (`cact`, `pckly`, `prickly`), Joshua trees, agave, rocks, logs, dead trees, stumps, tumbleweed, LOD models.
* **Variant tagging**: shader flag bits `0x20000000` (tree), `0x10000000` (plant), both (flex). Skinned (bones), water and sphere-map shaders are never tagged. If a game build already uses these bits, wind switches itself off and logs it.
* **Rigid trunks**: a tree's alpha-tested material (leaves, needles, palm fronds - the pixel shader has `discard`) gets a small bend of the crown plus a flutter that grows away from the trunk axis. The bark material (no `discard`) only gets the slow bend, a few centimetres at the top, and **no flutter**: wood is rigid.
* Plants bend from the ground up and flutter; flags, cables and washing lines swing and ripple along their length, like the PC game's wind.
* Strength follows the game: `CWeather::Wind` and `WindDir`, more during rain / storms (RainBoost), paused while the game is paused.
* Every patched pair is test-compiled at `ES2Shader::Build`; a pair that fails to compile gets the wind code removed again, so it can never break a shader.
* Settings `[Wind]`: Enabled, Intensity, Speed, RainBoost, Trees, Plants, FlagsAndCables, LogModels. Status in `tyfmcgfx_log.txt` ("wind: models tree / plant / flex, draws, patched").
* Not covered: the procedural grass from `CPlantMgr` (drawn without model info).
