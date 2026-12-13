# LTB EMS

A physically based spectral path tracer (C++23, Vulkan ray tracing) that shows how a scene looks
through different bands of the electromagnetic spectrum. Goals are in `VISION.md`; the phased
plan, decisions and data sources are in `PLAN.md`. Coding priorities and rules are in
`CODE_GOALS.md`; follow them. Phases 0-5 are done: a spectral path tracer (hero
wavelengths) with Lambertian, conductor and dielectric surfaces (GGX roughness,
Beer-Lambert absorption, Sellmeier dispersion), emitters and thermal emission; a material
library with n + ik from X-rays to radio; the first scene (hospital room, break room,
window), authored in Blender and loaded from glTF; and the visor bands (X-ray, near UV,
visible, near IR, thermal IR, microwave, FM radio) with false color, sources, diffraction
blur, signal readout and an overlay. Phase 6 ("Later") is open-ended; PLAN.md lists each
phase's known limitations.

## Build

Needs a C++23 compiler, CMake 3.23+, Ninja, the Vulkan SDK (`VULKAN_SDK` set, `glslc`
available), X11 dev libraries, and a GPU with `VK_KHR_ray_tracing_pipeline` and
`VK_KHR_acceleration_structure`. Other dependencies come from CPM.

```bash
git submodule update --init
cmake -S . -B cmake-build-default -G "Ninja Multi-Config" \
    -DLTB_EMS_USE_STRICT_FLAGS=ON -DLTB_VLK_USE_STRICT_FLAGS=ON -DLTB_EMS_BUILD_TESTS=ON \
    -DCPM_SOURCE_CACHE=$HOME/.cache/CPM
cmake --build cmake-build-default --config Debug --target ems ems-check ems-unit-tests ems-gpu-tests
```

- Use `cmake-build-default/` (the CLion profile directory) instead of creating a second one.
- Format with `/usr/bin/clang-format-21` (the `clang-format` on `PATH` is v14 and rejects `.clang-format`).
- `cmake` and `ctest` are not on `PATH`. CLion's bundled ones work:
  `~/.local/share/JetBrains/Toolbox/apps/clion/plugins/cmake/bin/cmake/linux/x64/bin/`.
- `CPM_SOURCE_CACHE` must be an absolute path when set in an IDE (CLion doesn't expand `$HOME`).
- ltb-vlk is built from the local `ltb-vlk/` submodule automatically, with
  `LTB_VLK_BUILD_RAY_TRACING=ON` (`cmake/ThirdParty.cmake`).
- Strict flags are warnings-as-errors; keep them on.
- Shaders (`res/shaders/*.{rgen,rmiss,rchit,vert,frag,comp}`) compile to
  `<build dir>/spirv/` as part of the build, all targeting Vulkan 1.2 (ray tracing needs
  SPIR-V 1.4). `*.glsl` files are includes.
- Builds with Vulkan SDK 1.4.357, even though ltb-vlk's ray tracing header only specializes a
  dispatch-loader trait for Vulkan-Hpp 1.4.335–1.4.337.

## Verify changes

```bash
# All tests (GoogleTest, needs -DLTB_EMS_BUILD_TESTS=ON). `-L unit` for CPU only,
# `-L gpu` for the GPU tests (skipped without a ray tracing device unless LTB_EMS_REQUIRE_GPU=1).
ctest --test-dir cmake-build-default -C Debug

# Headless check: renders without a window, fails on validation errors or a blank image.
./cmake-build-default/src/ltb/apps/Debug/ems-check --screenshot /tmp/out.png

# Interactive app.
./cmake-build-default/src/ltb/apps/Debug/ems
```

- `ems-check` options: `--width`, `--height`, `--samples`, `--view shaded|normals|depth`, `--ev`,
  `--scene test|first|<glb>` (default `test`, the built-in test scene), `--camera <name>` (a
  scene file's camera: "Break room", "Hospital room", "Window view", "Counter", "Detector
  view", "Through the wall", "Microwave"), `--band xray|uv|visible|nir|thermal|microwave|radio`
  (scene files only; default visible), `--aperture` (sensor width in meters, default 0.3; 0
  for no diffraction), `--yaw`, `--pitch` (degrees) and `--distance` (meters) for the orbit
  camera of the test scene, `--screenshot <png>`. `--ev` defaults to the scene camera's
  exposure in visible light; other bands choose a display range from the image (black level
  and exposure) and print the received power in microwave and radio. Open the PNG to look
  at the result. The test scene is clean at a few hundred samples; the first scene's rooms
  want ~1000. In X-rays most views are rightly black (no scatter): ems-check warns instead
  of failing there.
- `ems`: shows the first scene. The panel picks the camera (and its exposure), the band
  (rebuilds the renderer), the sensor width, overlay mode (the band over visible or thermal,
  with a source marker), the view, automatic exposure and the sample cap; drag with the
  left mouse button to look around, scroll to zoom.
- Debug builds load the validation layer. `ValidationErrorSink` collects error-level
  `Validation Layer: ...` messages: `ems-check` fails on any, and the GPU tests fail the test
  that logged them. Debug-level validation messages are informational.
- The device picked on this machine is the RTX 4050 (the Radeon 890M also supports ray
  tracing; llvmpipe does not).

## Layout

- `src/ltb/ems/` library:
  - `scene.*` meshes, materials and instances; `validate_scene` and `pack_scene` (the flat arrays
    and records the shaders read).
  - `gpu_scene.*` the packed scene in one buffer, a bottom-level acceleration structure per mesh
    and the top-level one. Each instance's custom index is its index in the scene.
  - `renderer.*` the ray tracing pipeline, the accumulation and surroundings (`rgba32f`;
    the latter the average over all directions in microwave and radio, for the received
    power) and display (`rgba8`) images, and the sample count. Both apps use it so they render the same thing.
  - `camera.*` orbit camera, `RenderSettings` (any change but the exposure and black level
    restarts accumulation, `same_samples`) and `TraceConstants` (the ray generation push
    constants).
  - `spectrum.*` tabulated spectra, `SpectralGrid` (linear or logarithmic), `visible_grid`
    (380-780 nm every nm), sampling, integration.
  - `band.*` the bands (`BandId`, `band_grid`: 401 wavelengths each) and `Sensor` (CIE XYZ
    for visible light, else three false-color sub-bands).
  - `scene_description.*` the scene as the file describes it, for every band
    (`SceneDescription`, materials with temperatures, emitters and metal meshes), and
    `band_scene`, which builds the renderer's `Scene` for one band.
  - `band_material.*` a library material as the renderer's `Material` in a band.
  - `sources.*` X-ray tube and narrow line spectra.
  - `readout.*` automatic exposure and display range, source finding (centroid), received
    power.
  - `spectral_data.*` CSV spectra parsing and `load_standard_spectra` (including metal n, k).
  - `optics.*` Sellmeier glasses, CPU Fresnel equations (the shaders' `optics.glsl`
    mirrors them; the GPU tests use them for expected values) and the Airy pattern table.
  - `lighting.*` daylight from ASTM G173 (sun + isotropic sky), `band_daylight` for every
    band, Planck's law, uniform skies, luminance.
  - `test_scene.*` placeholder scene: 200 m floor, ColorChecker-colored boxes, polished
    aluminum, rough gold, green glass and an SF11 prism.
  - `material_data.*` the material library (`res/materials`): n + ik and reflectance tables
    with per-sample provenance (`DataKind`), log-wavelength interpolation.
  - `gltf_scene.*` loads glTF scenes (cgltf) into a `SceneDescription`: materials from
    `extras`, Y up to Z up, the sun from a directional light, cameras.
  - `validation_errors.*` spdlog sink that collects validation errors.
  - `gpu_commands.*` one-shot command submission and host-mapped buffers.
  - `image_io.*` PNG writing (stb).
- `src/ltb/apps/ems/` windowed app (display pass + ImGui).
- `src/ltb/apps/ems_check/` headless check.
- `res/shaders/` ray tracing and display shaders.
- `tests/unit/` CPU tests, one file per library source file. `tests/gpu/` tests that need a
  ray tracing device (`RayTracingGpuTest` fixture; `validation_environment.cpp` fails tests on
  validation errors).
- `ltb-vlk/` git submodule (tracks `main`): the Vulkan/GLFW/ImGui library this is built on.
- `res/spectra/` CSV spectra (CIE observer and illuminants, ASTM G173 solar, ColorChecker,
  metal optical constants from refractiveindex.info),
  generated by `tools/spectra/generate_spectra.py` (`uv run python generate_spectra.py` in that
  directory; its docstring lists the sources). `tests/data/` holds expected values it computes
  independently with colour-science. Regenerate both together.
- `res/materials/` the material library, generated by `tools/materials/generate_materials.py`
  (`uv run python generate_materials.py`; downloads into `tools/materials/cache/`, which is
  not committed). Material definitions and their sources are in
  `tools/materials/materials_pipeline/materials.py`; `res/materials/README.md` is the
  generated per-band summary. Don't edit the generated files.
- `res/scenes/` the scenes, `first_scene.blend` and `.glb`, built by
  `tools/scene/build_scene.py` (`uv run python build_scene.py` in that directory; Blender as
  the `bpy` module, which needs Python 3.11). It documents the custom properties the loader
  reads (`ems_material`, `ems_roughness`, `ems_temperature_k`, `ems_emitter_spectrum` with
  `ems_luminance_cd_m2` or `ems_power_w`, `ems_tube_kv`, `ems_frequency_mhz`,
  `ems_bandwidth_mhz`, the `ems_mesh_*` perforated metal properties, and
  `ems_exposure_ev100` on cameras). After editing the .blend in Blender, `--export-only`
  re-exports it; running without it rebuilds the .blend from the script.

## Things that are easy to get wrong

- Structs shared with GLSL must match byte for byte: `TraceConstants` (`camera.hpp`, 96 B)
  with the push constant block in `scene.rgen`; `InstanceRecord`, `MaterialRecord` (48 B)
  and `LightingRecord` (48 B, which also carries the band's grid and display scale) in
  `scene.hpp` with `scene.glsl`; `DisplayConstants` (`app.cpp`) with `display.frag`.
  Descriptor binding numbers are in `renderer.cpp` (`Binding`) and the shaders.
- The renderer's images stay in `VK_IMAGE_LAYOUT_GENERAL` for their whole life. Anything that
  reads the display image must go through `Renderer::record_trace_finished` first;
  `record_trace` waits on earlier traces and on fragment-shader and transfer reads.
- `Renderer::sample_count` counts recorded traces, which may not have run yet.
- `sample_index == 0` in the shader overwrites the accumulation image instead of adding to it,
  and its sample goes through pixel centers (so one-sample images are deterministic).
- Units: spectral radiance W m^-2 sr^-1 nm^-1, irradiance W m^-2 nm^-1, accumulated XYZ in
  cd m^-2 (683 lm/W) for visible light, the other bands' channels in W m^-2 sr^-1.
  `exposure_ev100` maps them to display values (ISO 12232 saturation), after subtracting
  `black_level`. There is no white balance: sRGB's D65 white is used as is, so sunlight
  looks slightly warm. Wavelengths are always nm, even for radio (3e9 nm).
- Every packed scene starts with the spectra in `PackedSpectrum` order (the sensor's three
  channels, sky, sun, the wavelength sampling CDF, the Airy radius table), each
  `band_sample_count` (401) floats on the band's grid; `spectra.glsl` reads the grid from
  the lighting record and hard-codes the count and order.
- Meshes must wind triangles counterclockwise seen from outside: the hit shader uses it to
  tell a ray entering a surface from one leaving (refraction, absorption, emission).
- After a ray refracts through a dispersive material only the hero wavelength goes on (its
  throughput times 4, the others zero).
- Lights (the sun's 0.53° disk and emitters) only count when hit on paths that have been
  perfectly specular since the camera; everywhere else they are sampled directly
  (`direct_light` in `scene.rgen`: the sun, plus one point on an emitting triangle from
  `PackedScene::emitters`). So caustics are missing. Shadow rays pass through dielectrics
  (Fresnel transmission and absorption, no bending; both surfaces use the outside angle's
  outside-to-inside transmission, which is right for flat slabs). With a wide diffraction
  pattern (microwave, radio) emitters are also sampled from the camera and weighted by
  the pattern, combined with diffracted camera rays that hit them straight on by the
  balance heuristic (`MaterialRecord::emitter_density_per_m2` gives those hits' density).
- glTF is Y up and the renderer Z up: the loader maps (x, y, z) to (x, -z, y), which keeps
  the winding. In `build_scene.py` set a camera's `sensor_fit` before its `angle`, or the
  exported field of view is wrong.
- Material files cover 10 pm to 10 m (wavelengths in nm, so 0.01 to 1e10). Never render
  with `DataKind::Interpolated` values; for diffuse materials in the optical bands use the
  measured reflectance, not n + ik. The required-wavelength lists in
  `generate_materials.py` (`BANDS`) and `material_data_tests.cpp` must match.
- Each path carries four hero wavelengths, importance sampled from the packed CDF table
  (part even, part sensor, part light spectra); the channel estimates divide by each
  wavelength's density. Color noise from wavelength sampling needs ~1000 samples to fall
  below 1% per channel (the furnace test uses 1024), more for false color.
- In X-rays n = 1 - 1e-7: `band_material` makes such index-matched dielectrics smooth (GGX
  transmission is singular as the index ratio goes to 1), and `pack_scene` only flags
  dielectrics as dispersive when n changes by more than 1e-4.
- Thermal emission is added at every surface hit (`temperature_k`, 0 for none); the
  Kirchhoff GPU test (everything at 300 K looks the same) checks each surface type.
- All rays are traced from the ray generation shader (recursion depth 1), so hit shaders must
  not call `traceRayEXT`.
- The swapchain is UNORM: the ray generation shader writes sRGB-encoded values, and the display
  pass copies them as they are.

## ltb-vlk

`ltb-vlk` is the owner's own library and is meant to be edited here: fix bugs and improve it
directly in the submodule. The most up-to-date checkout is `~/Documents/projects/cpp/ltb-vlk`.

- Commit submodule changes on a branch (e.g. `ltb-ems`) and push that branch before pushing an
  ltb-ems commit that moves the submodule pointer.
- Don't push to ltb-vlk `main` without being asked. Other projects (`flew-id`, `cfd`) use
  ltb-vlk, so call out API-breaking changes.

## Conventions

Follow the existing style (`.clang-format`, `.clang-tidy`): trailing return types,
`utils::Result` with `LTB_CHECK` / `LTB_CHECK_VALID` / `VK_CHECK`, `*Settings` aggregates with
designated initializers, static `create` functions returning `utils::Result`, fixed-width
aliases (`float32`, `uint32`), and the file header banner.
