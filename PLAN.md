# Plan

How we get from `VISION.md` to a working prototype: a small scene (hospital room with an X-ray
machine, break room with a broken microwave, a window onto a radio tower and the sun) rendered
by a physically based spectral path tracer, viewable through different bands of the EM
spectrum.

## Decisions

| Topic | Decision |
|---|---|
| Language / graphics | C++23 on `ltb-vlk` (Vulkan), with its ray tracing library (`LtbVlk::RayTracing`, `LTB_VLK_BUILD_RAY_TRACING=ON`). A game engine is reconsidered once the physics is proven. |
| Rendering | Progressive spectral path tracing (accumulate samples, image converges over time). Real time is not a goal for the prototype. |
| Geometry | Authored in Blender, exported as glTF. glTF material names map to entries in the spectral material library. |
| Long wavelengths | Physically honest: microwave and radio views are as blurry as a visor-sized aperture allows. |
| Material data tooling | Python, offline. Produces resampled data files the renderer loads. |
| Project layout | Follows `../flew-id` (CMake + CPM, `ltb-vlk` submodule, GoogleTest, headless check app, `--screenshot`), with app code modeled on ltb-vlk's `ray-tracing-app`. |

## Rendering model

- **Spectral, not RGB.** Each path carries a few wavelengths (hero wavelength sampling: one
  random wavelength plus evenly rotated companions in the active band). All material and light
  properties are functions of wavelength.
- **Visible display:** accumulate spectral radiance into CIE XYZ with the 1931 color matching
  functions, then convert to linear sRGB and tone map.
- **Visor display (other bands):** a sensor response curve per band, split into three
  sub-bands shown as false-color R, G, B (as satellite imagery does). Optional single-channel
  colormap view.
- **Path tracing** is done iteratively in the ray generation shader (ltb-vlk's example already
  does this so it works with a recursion depth of 1). Accumulate into an `rgba32f` storage
  image; reset when the camera, band or scene changes.

### Material model

One material record per glTF material, each holding wavelength-dependent tables:

- complex refractive index `n(λ) + i k(λ)` for interface Fresnel terms (dielectrics and metals),
- volume absorption coefficient `α(λ)` for transmission (Beer–Lambert), which handles glass
  going opaque in thermal IR and walls going translucent to X-rays and radio,
- diffuse albedo `ρ(λ)` for materials only known by measured reflectance,
- surface roughness (a physical RMS height, in meters). The effective roughness is
  `σ/λ`, so surfaces get more mirror-like as wavelength grows (Rayleigh roughness criterion),
- emission: a temperature (Planck blackbody times emissivity `ε(λ) = 1 − reflectance`) and/or
  a tabulated emission spectrum for sources.

### Per-band physics

| Band | Range (approx.) | Dominant physics | Notes |
|---|---|---|---|
| X-ray | 10 pm – 10 nm | Attenuation through matter (radiography); reflection negligible | Source: X-ray tube (Kramers' law bremsstrahlung + tungsten K lines) |
| UV | 10 – 380 nm | Surface BSDF + transmission | Sunlight UV; fluorescence out of scope for now |
| Visible | 380 – 780 nm | Surface BSDF + transmission | Validation band |
| Near / short-wave IR | 0.78 – 3 µm | Surface BSDF + transmission | Vegetation is bright, water dark |
| Thermal IR | 8 – 14 µm | Thermal emission (Planck × emissivity) dominates | Glass is opaque, people and warm appliances glow |
| Microwave | ~12 cm (2.45 GHz) | Specular reflection off most surfaces, penetration through drywall/wood | Magnetron leak source in the broken microwave |
| Radio | ~3 m (FM, 100 MHz) | Passes through most building materials, metal reflects | Radio tower source |

**Honest long wavelengths.** The helmet has a face-sized sensor that absorbs the band and
projects a human-friendly image to the explorer. A sensor of width `D` resolves about
`1.22 λ / D` radians, so the aperture is a per-band parameter (default `D = 0.3 m`):

| Band | λ | Resolution at D = 0.3 m |
|---|---|---|
| Thermal IR | 10 µm | ~0.002° (sharp) |
| Microwave | 12 cm | ~28° (about 3 blobs across a 90° view) |
| Radio (FM) | 3 m | none: the sensor is electrically small, so it is a signal-strength meter |

Implementation: trace geometrically, then convolve the band image with the Airy point spread
function for its wavelength and aperture. Bands with no resolvable image (radio) show a
signal-strength reading rather than an image. Ray optics itself is only approximate when the
wavelength is close to object size (diffraction around edges is ignored), which is documented
rather than fixed for now.

**Presentation.** The helmet shows the band as false color, optionally blended over a sharp
visible or thermal view for context. A single bright source can be located far more precisely
than the blur width (centroid of the blob), so the helmet may mark "source here ± x°" over
the blurry image without breaking the physics.

## Material data sources

| Data | Source | Range |
|---|---|---|
| Complex refractive index of metals, glasses, plastics, water | refractiveindex.info database | UV to far IR |
| Measured reflectance (building materials, minerals, plants, fabrics) | USGS Spectral Library v7, ECOSTRESS Spectral Library | 0.35 – 15 µm |
| Permittivity / conductivity of building materials | ITU-R P.2040 | 1 – 100 GHz (extrapolated to FM band with care) |
| Human tissue dielectric properties | Gabriel et al. 1996 / IT'IS Foundation database | 10 Hz – 100 GHz |
| X-ray mass attenuation | NIST XCOM | 1 keV – 100 GeV |
| X-ray optical constants | CXRO (Henke tables) | 10 eV – 30 keV |
| Solar spectrum | ASTM G-173 | 280 nm – 4 µm (Planck 5778 K beyond) |
| Lamp spectra | CIE standard illuminants (A, D65, F-series) | Visible |

Gaps are filled with standard models and marked as modeled rather than measured: Sellmeier
(glasses), Drude / Drude–Lorentz (metals), Debye (water, tissue), Planck (thermal emission).

The Python tool (`tools/materials/`) downloads or reads each source, converts units
(wavelength, `n,k`, permittivity, attenuation), resamples onto per-band grids (log-spaced
where the band is wide), and writes one file per material with provenance for each range.
Raw downloads are cached, not committed, unless the license allows it.

## Phases

### 0. Skeleton (done)
- Git repo, `ltb-vlk` submodule (main), CMake + CPM copied from flew-id
  and renamed (`LtbEms`, `LTB_EMS_*` options), strict flags, GoogleTest.
- Apps: `ems` (window + ImGui) and `ems-check` (headless, renders N samples, writes PNG,
  reports validation errors).
- `CLAUDE.md` with build and verify steps.
- **Done when:** both apps build with strict flags and `ems-check` writes an image of
  ltb-vlk's box scene with no validation errors.

### 1. Ray tracing foundation (done)
- Port the example's pipeline into an `ltb/ems` library: scene buffers with device addresses,
  one bottom-level structure per mesh, one top-level for the scene, per-instance material
  indices via `custom_index`.
- Accumulation image, camera controls, frame/sample counters, reset on change.
- Extend ltb-vlk (on a branch) where it is missing something, e.g. any-hit or multiple hit
  groups.
- **Done when:** a test scene renders with normals and depth views, and accumulation converges.

### 2. Visible spectral path tracer (done)
- Hero wavelength sampling, CIE XYZ accumulation, sRGB output.
- Lambertian, rough dielectric and rough conductor BSDFs driven by spectral tables;
  transmission with Beer–Lambert absorption; Sellmeier dispersion.
- Spectral lights: sun (ASTM G-173) through the window, sky, CIE F-series hospital fluorescents.
- **Done when:** a rendered Macbeth ColorChecker matches its reference sRGB values within
  tolerance, a white furnace test returns the input, and a glass prism shows dispersion.
  Unit tests cover spectrum math, color conversion and sampling.
- Result: the GPU tests check all 24 ColorChecker patches under D65 against colour-science
  (within 3%), white and glass furnaces, gold's Fresnel reflectance, Beer–Lambert absorption,
  emitter luminance, and the sun seen through an SF11 prism spreading into a spectrum (blue
  on top). Metals use measured n, k (Johnson & Christy, Rakić); glass uses SCHOTT Sellmeier
  coefficients. Known limitations, to pick up where the scene needs them:
  - **Sun caustics** (sunlight focused onto diffuse surfaces by mirrors and glass, e.g. a
    prism's rainbow on the floor) are left out: a path tracer finds them only by hitting the
    0.53° sun at random. Needs light tracing or photon mapping (Phase 6, or sooner if the
    scene wants them).
  - ~~Shadow rays treat glass as opaque~~ and ~~no direct sampling of emitters~~: both
    fixed in Phase 4.
  - **Single-scattering microfacets** lose energy at high roughness (rough glass box in a
    furnace: 2% at α = 0.1, 14% at 0.3, 32% at 0.5). Energy compensation (Kulla–Conty) later.

### 3. Material data pipeline (done)
- Python tool as above, with a small set of first materials: drywall/gypsum, concrete,
  window glass (soda-lime), aluminum, steel, copper, lead (X-ray shielding), wood, water,
  human tissue (skin, muscle, bone), plastic, ceramic tile, fabric.
- C++ loader with unit tests (interpolation, band coverage).
- **Done when:** each scene material has data or a documented model across every band.
- Result: `tools/materials` writes 15 materials to `res/materials` (vinyl floor tile instead
  of ceramic tile, which the USGS library and P.2040 cover). Each has n + ik from 10 pm to
  10 m on a log grid (100 per decade, plus X-ray absorption edges), measured diffuse
  reflectance where it exists, and per-sample provenance (measured, proxy, model,
  interpolated); `res/materials/README.md` is the generated per-band summary. X-rays come
  from composition (NIST attenuation by the mixture rule, Henke scattering factors), so every
  material is covered there. Unit tests check every material at X-ray, visible, thermal,
  2.45 GHz and FM wavelengths, and spot-check values against NIST, Hale & Querry, Gabriel and
  P.2040. Known gaps:
  - **Far infrared / THz** (roughly 15 µm to 1 mm) is interpolated for most materials.
  - **Thermal infrared for diffuse materials** (drywall, concrete, wood, cotton) is an
    assumed graybody, emissivity 0.9. ECOSTRESS has measured spectra but downloads go
    through a form; drop them into the tool when available.
  - **Proxies:** iron for steel, PVC for vinyl tile, cellulose for wood and cotton in the
    optical bands, water for skin and muscle in the optical and infrared, ICRU soft tissue
    for skin's composition, the ColorChecker "light skin" patch for skin's reflectance.
  - Optical n, k of diffuse materials is interpolated (their measured reflectance is what
    the renderer should use there).

### 4. The scene (done)
- Blender model: hospital room (bed, X-ray machine, lead-lined wall section), break room
  (counter, broken microwave, mug of water), window with a view of a radio tower and sun.
- glTF loader (e.g. cgltf or fastgltf via CPM) mapping material names to the library.
- **Done when:** the scene renders believably in visible light.
- Result: `tools/scene/build_scene.py` builds the scene with Blender as a Python module
  (`bpy`) and saves `res/scenes/first_scene.blend` and `.glb`. Each Blender material names
  its library material (`ems_material`) and GGX roughness in custom properties, which glTF
  exports as `extras`; lamps are emitters with a CIE spectrum and a luminance, the sun is a
  directional light, and the cameras carry a suggested exposure. `gltf_scene.*` loads it
  with cgltf (Y up becomes Z up), and `visible_material.*` turns each library material into
  what the renderer draws in visible light: measured reflectance for diffuse materials, n + k
  for metals (conductors) and clear materials (dielectrics, absorbing 4πk/λ per meter). The
  path tracer now samples emitting triangles directly (by area times luminance) and lets
  shadow rays through dielectrics with their Fresnel transmission and absorption, so the sun
  comes through the window and the fluorescent panels light the rooms. GPU tests check a
  lamp-lit floor against the analytic view factor and a sunlit floor under a pane against
  (1 − R)² e^(−αd). `ems-check --scene first --camera <name>` renders a view; the `ems` app
  opens the scene, with its cameras in the panel. Known limitations:
  - **Shadow rays ignore refraction**: exact for flat panes, approximate for curved glass
    (the glass of water casts a plain absorbing shadow, no focusing). Caustics are still
    missing.
  - **Emitters are sampled by area**, which converges slowly for very large lamps.
  - **No tone mapping or auto exposure**: each camera has a fixed EV, and the sunlit views
    clip where the sun lands (the floor patch, the bright outdoors through the window).
  - **Simple geometry**: boxes, cylinders and spheres. The microwave has no inside or
    magnetron yet (Phase 5's 2.45 GHz view wants the leaking cavity), the X-ray machine is a
    stand, arm, tube housing and detector, and the patient is a few primitives with skin,
    muscle and bone nested. Bone has no visible data (it is never seen), so it shows grey.
  - Indirectly lit corners are still grainy at 1000 samples per pixel; a denoiser or
    better sampling (multiple importance sampling of the BSDF and lights) would help.

### 5. Visor bands
- Band selector in the GUI and on the command line, sensor response curves, false color.
- Sources per band: X-ray tube, thermal emission from everything at its temperature,
  magnetron leak, FM tower, sun (where it emits in that band).
- Per-band aperture parameter (default 0.3 m) and Airy blur; signal-strength readout for
  bands that cannot form an image (radio).
- Overlay mode: band image blended over the visible or thermal view, with source markers
  from centroid localization.
- **Done when:** glass is opaque in thermal IR, walls are translucent in X-ray and radio,
  the microwave leak is visible, and each band's look is explained by the material data.

### 6. Later
- Participating media and Rayleigh scattering (`λ⁻⁴`) for haze and the sky.
- Better long-wavelength physics (wave solver or edge diffraction for radio).
- Fluorescence, polarization.
- Honest sharpening mechanics for long wavelengths:
  - synthetic aperture: record phase while the explorer sweeps or walks a distance `L`,
    giving roughly `λ / 2L` resolution (3 m of walking takes microwave to ~1°),
  - near-field scanning: hold the helmet within about a wavelength of a surface to trace
    wiring or a leaky microwave door seal,
  - active millimeter-wave mode (e.g. 94 GHz, λ = 3 mm, ~0.7° at 0.3 m) that sees only what
    it illuminates and passes through clothing and thin drywall.
- Gameplay prototype and the engine decision.

## Risks

- **Material data gaps,** especially between ~15 µm and 1 GHz and for tissue at X-ray
  energies. Mitigation: documented models, and a visible "modeled" flag in a debug view.
- **Noise.** Small bright sources (X-ray tube, magnetron) converge slowly. Mitigation: next
  event estimation (direct light sampling): the sun has it since phase 2, emitters need it in
  phase 4.
- **ltb-vlk's ray tracing library is new.** It only specializes a Vulkan-Hpp trait for
  headers 1.4.335–1.4.337, but builds and runs with SDK 1.4.357. Fixes go into the submodule
  on a branch.
