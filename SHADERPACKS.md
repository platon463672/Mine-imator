# Shader pack support (OptiFine / Iris packs)

Render settings -> "Load shader pack (.zip)..." loads a Minecraft shader pack. Only the high-quality renderer
(render view / exported renders) uses it.

## What runs
`deferred*.fsh`, `composite*.fsh` and `final.fsh` (with their `.vsh` and `#include`s) run as post-processing passes
on Mine-imator's lit scene. Mine-imator provides: colortex0 (scene, gamma space), depthtex0/1/2, noisetex, the usual
OptiFine uniforms (gbuffer matrices in Minecraft coordinates, sunPosition, cameraPosition, time, ...).
`gbuffers_*` and `shadow*` programs do NOT run yet: no pack-specific terrain/water/wind shading, no shadow maps
(shadow samplers read "unshadowed"), colortex1-7 start empty (packs that rely on gbuffer-written normals/masks
look wrong for those effects).

## Code map
- `CppProject/Asset/ShaderPackTranslate.hpp`  GLSL translator (std-only, unit-testable)
- `CppProject/Asset/ShaderPack.cpp`           GML bindings, compile programs
- `CppProject/Asset/Shader.*`                 runtime shader creation from code
- `GmProject/scripts/shaderpack_*`            loading, pass runner, uniforms
- hooks: `render_high` (replaces tonemap when a pack is active), `render_start`, `app_startup`, `tab_properties_render`

Not compiled/tested inside the full Mine-imator build here (needs the Qt toolchain, see BUILD.md); the translator was
compiled and tested standalone. Dynamic shaders go through the same GLES->GLSL/HLSL loader as built-in ones, so both OpenGL and D3D11 builds use them; D3D11 is the less certain one (pack code using features the HLSL converter lacks will fail to compile and be skipped with an error).
