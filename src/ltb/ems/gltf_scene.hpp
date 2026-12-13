// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/camera.hpp"
#include "ltb/ems/material_data.hpp"
#include "ltb/ems/scene.hpp"
#include "ltb/ems/spectral_data.hpp"

// standard
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ltb::ems
{

/// \brief A camera from the scene file.
struct NamedView
{
    std::string name = { };
    CameraView  view = { };

    /// \brief The exposure that suits the view (the camera's `ems_exposure_ev100` extra), if
    ///        it has one.
    std::optional< float32 > exposure_ev100 = std::nullopt;
};

/// \brief A scene loaded from a file, with its cameras.
struct LoadedScene
{
    Scene                    scene = { };
    std::vector< NamedView > views = { };
};

/// \brief Loads a glTF scene (`.glb` or `.gltf`) authored as `tools/scene/build_scene.py`
///        describes:
///
/// - Each material's `extras` name a library material (`ems_material`) and optionally its
///   GGX roughness (`ems_roughness`), or make it an emitter (`ems_material: emitter`, with
///   `ems_emitter_spectrum` one of fl2, fl11, d65, a, and `ems_luminance_cd_m2`).
/// - Every triangle primitive of every node becomes an instance (glTF's Y up becomes Z up).
/// - A directional light is the sun, in ASTM G173 daylight; with none, there is only sky.
/// - Perspective cameras become views, with the exposure in their `ems_exposure_ev100`
///   extra.
auto load_gltf_scene(
    std::filesystem::path const&       file,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< LoadedScene >;

/// \brief This project's first scene, `res/scenes/first_scene.glb`.
auto first_scene_path( ) -> std::filesystem::path;

} // namespace ltb::ems
