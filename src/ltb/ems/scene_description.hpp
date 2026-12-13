// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/band.hpp"
#include "ltb/ems/camera.hpp"
#include "ltb/ems/material_data.hpp"
#include "ltb/ems/scene.hpp"
#include "ltb/ems/spectral_data.hpp"

// standard
#include <optional>
#include <string>
#include <vector>

namespace ltb::ems
{

/// \brief 20 degrees Celsius, the temperature of anything that doesn't say otherwise.
inline constexpr auto room_temperature_k = 293.15F;

/// \brief Light a material emits (besides glowing at its temperature).
struct EmitterDescription
{
    /// \brief fl2, fl11, d65 or a (CIE illuminants, visible light only, with
    ///        `luminance_cd_m2`); xray_tube (`tube_kv`); magnetron or fm (`frequency_mhz` and
    ///        `bandwidth_mhz`). The last three radiate `power_w` from their surface.
    std::string spectrum        = { };
    float32     luminance_cd_m2 = 0.0F;
    float32     power_w         = 0.0F;
    float32     tube_kv         = 80.0F;
    float32     frequency_mhz   = 0.0F;
    float32     bandwidth_mhz   = 0.0F;
};

/// \brief A perforated metal screen (a microwave oven's door): its holes pass wavelengths
///        shorter than their cutoff, twice their width (a waveguide's cutoff), letting
///        `open_fraction` through; longer ones see solid metal.
struct MetalMesh
{
    float32 opening_m     = 0.0F;
    float32 open_fraction = 0.0F;
    float32 thickness_m   = 0.0F;
};

/// \brief A material as the scene file describes it, for every band.
struct MaterialDescription
{
    std::string name = { };

    /// \brief The library material it is made of; empty for a black surface (one that
    ///        absorbs everything, as an emitter's).
    std::string library_id = { };

    /// \brief GGX alpha in visible light (see `band_roughness`).
    float32 roughness = 0.0F;

    float32 temperature_k = room_temperature_k;

    std::optional< EmitterDescription > emitter = std::nullopt;

    /// \brief If the material is a screen of `library_id` with holes.
    std::optional< MetalMesh > mesh = std::nullopt;
};

/// \brief A camera from the scene file.
struct NamedView
{
    std::string name = { };
    CameraView  view = { };

    /// \brief The exposure that suits the view in visible light (the camera's
    ///        `ems_exposure_ev100` extra), if it has one.
    std::optional< float32 > exposure_ev100 = std::nullopt;
};

/// \brief A scene independent of the band it is seen in.
struct SceneDescription
{
    std::vector< TriangleMesh >        meshes           = { };
    std::vector< Instance >            instances        = { };
    std::vector< MaterialDescription > materials        = { };
    std::optional< glm::vec3 >         direction_to_sun = std::nullopt;
    std::vector< NamedView >           views            = { };
};

/// \brief The scene as it looks in `band`: materials from the library (`band_material`),
///        emitters' spectra (zero outside the bands they emit in), and daylight
///        (`band_daylight`, or only the sky if there is no sun).
auto band_scene(
    SceneDescription const&            description,
    Band const&                        band,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< Scene >;

} // namespace ltb::ems
