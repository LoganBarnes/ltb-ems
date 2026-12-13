# LTB EMS

A physically based spectral path tracer (C++23, Vulkan ray tracing) that shows how a scene looks
through different bands of the electromagnetic spectrum. Goals are in `VISION.md`; the phased
plan, decisions and data sources are in `PLAN.md`. Coding priorities and rules are in
`CODE_GOALS.md`; follow them. Phases 0 (skeleton) and 1 (ray tracing foundation) are done: a
progressive RGB path tracer renders a placeholder box scene, with normals and depth views.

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

- `ems-check` options: `--width`, `--height`, `--samples`, `--view shaded|normals|depth`,
  `--yaw` (camera angle around the scene, degrees), `--screenshot <png>`. Open the PNG to look
  at the result. A few hundred samples give a clean 640x480 image in well under a second.
- `ems`: drag with the left mouse button to turn the camera, scroll to zoom. The panel picks the
  view and caps the samples per pixel.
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
  - `renderer.*` the ray tracing pipeline, the accumulation (`rgba32f`) and display (`rgba8`)
    images, and the sample count. Both apps use it so they render the same thing.
  - `camera.*` orbit camera, `RenderSettings` (any change restarts accumulation) and
    `TraceConstants` (the ray generation push constants).
  - `test_scene.*` placeholder scene (200 m floor and boxes, one a mirror).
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
- `tools/materials/` (planned, Phase 3) Python material data pipeline.

## Things that are easy to get wrong

- Structs shared with GLSL must match byte for byte: `TraceConstants` (`camera.hpp`) with the
  push constant block in `scene.rgen`; `InstanceRecord` and `MaterialRecord` (`scene.hpp`) with
  `scene.glsl`. Descriptor binding numbers are in `renderer.cpp` (`Binding`) and the shaders.
- The renderer's images stay in `VK_IMAGE_LAYOUT_GENERAL` for their whole life. Anything that
  reads the display image must go through `Renderer::record_trace_finished` first;
  `record_trace` waits on earlier traces and on fragment-shader and transfer reads.
- `Renderer::sample_count` counts recorded traces, which may not have run yet.
- `sample_index == 0` in the shader overwrites the accumulation image instead of adding to it,
  and its sample goes through pixel centers (so one-sample images are deterministic).
- The shaded view's light values have no units yet (placeholder sun and sky until Phase 2).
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
