// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/scene_description.hpp"

// standard
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ltb::ems
{

/// \brief Loads a glTF scene (`.glb` or `.gltf`) authored as `tools/scene/build_scene.py`
///        describes:
///
/// - Each material's `extras` name a library material (`ems_material`, or `emitter` for a
///   black surface), and optionally its GGX roughness in visible light (`ems_roughness`),
///   its temperature (`ems_temperature_k`, default 20 C), light it emits
///   (`ems_emitter_spectrum` with `ems_luminance_cd_m2` for CIE lamps, or `ems_power_w`
///   with `ems_tube_kv`, or `ems_frequency_mhz` and `ems_bandwidth_mhz`), and holes that
///   make it a screen (`ems_mesh_opening_m`, `ems_mesh_open_fraction`,
///   `ems_mesh_thickness_m`). See `SceneDescription`.
/// - Every triangle primitive of every node becomes an instance (glTF's Y up becomes Z up).
/// - A directional light is the sun.
/// - Perspective cameras become views, with the exposure in their `ems_exposure_ev100`
///   extra.
auto load_gltf_scene( std::filesystem::path const& file ) -> utils::Result< SceneDescription >;

/// \brief This project's first scene, `res/scenes/first_scene.glb`.
auto first_scene_path( ) -> std::filesystem::path;

} // namespace ltb::ems
