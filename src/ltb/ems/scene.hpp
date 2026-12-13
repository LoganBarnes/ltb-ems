// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/spectrum.hpp"
#include "ltb/utils/result.hpp"
#include "ltb/utils/types.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <optional>
#include <string>
#include <vector>

namespace ltb::ems
{

/// \brief An indexed triangle mesh (three indices per triangle, counter-clockwise when
///        seen from outside).
struct TriangleMesh
{
    std::vector< glm::vec3 > positions = { };
    std::vector< uint32 >    indices   = { };
};

/// \brief How a surface reflects light.
struct Material
{
    std::string name = { };

    /// \brief The fraction of light reflected at each wavelength (0 to 1).
    Spectrum albedo = constant_spectrum( 0.8F );

    /// \brief The fraction of reflections that are mirror-like (0 matte, 1 mirror).
    float32 reflectivity = 0.0F;
};

/// \brief A light source so far away that its rays are parallel.
struct Sun
{
    /// \brief The direction towards the sun (doesn't have to be normalized).
    glm::vec3 direction_to_sun = { 0.5F, -0.3F, 1.0F };

    /// \brief The irradiance on a surface facing the sun, W m^-2 nm^-1.
    Spectrum irradiance_w_m2_nm = constant_spectrum( 0.0F );
};

/// \brief The light arriving from outside the scene.
struct Lighting
{
    std::optional< Sun > sun = std::nullopt;

    /// \brief The radiance of the sky, the same in every direction, W m^-2 sr^-1 nm^-1.
    Spectrum sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F );
};

/// \brief A mesh placed in the world with a material.
struct Instance
{
    uint32    mesh              = 0U;
    uint32    material          = 0U;
    glm::mat4 world_from_object = glm::mat4( 1.0F );
};

struct Scene
{
    std::vector< TriangleMesh > meshes    = { };
    std::vector< Material >     materials = { };
    std::vector< Instance >     instances = { };
    Lighting                    lighting  = { };
};

/// \brief Checks that `scene` can be rendered: it has instances, every index (mesh,
///        material, vertex) refers to something that exists, and every spectrum is valid.
auto validate_scene( Scene const& scene ) -> utils::Result< void >;

/// \brief Where one mesh's data starts in the packed arrays.
struct MeshRange
{
    uint32 base_vertex    = 0U;
    uint32 vertex_count   = 0U;
    uint32 first_index    = 0U;
    uint32 triangle_count = 0U;
};

/// \brief What the hit shader needs to know about an instance. Matches `InstanceRecord`
///        in `scene.glsl` byte for byte.
struct InstanceRecord
{
    uint32 base_vertex = 0U;
    uint32 first_index = 0U;
    uint32 material    = 0U;
    uint32 padding     = 0U;
};

static_assert( sizeof( InstanceRecord ) == 16U, "Must match InstanceRecord in scene.glsl" );

/// \brief A material as the shaders read it. Matches `MaterialRecord` in `scene.glsl`.
struct MaterialRecord
{
    /// \brief The index of the albedo in the packed spectra.
    uint32  albedo_spectrum = 0U;
    float32 reflectivity    = 0.0F;
    uint32  padding0        = 0U;
    uint32  padding1        = 0U;
};

static_assert( sizeof( MaterialRecord ) == 16U, "Must match MaterialRecord in scene.glsl" );

/// \brief The lighting as the shaders read it. Matches `LightingRecord` in `scene.glsl`.
struct LightingRecord
{
    /// \brief The normalized direction towards the sun, and 1 in w if there is a sun (0 if
    ///        not).
    glm::vec4 direction_to_sun = { };

    /// \brief Indices in the packed spectra.
    uint32 sun_spectrum = 0U;
    uint32 sky_spectrum = 0U;
    uint32 padding0     = 0U;
    uint32 padding1     = 0U;
};

static_assert( sizeof( LightingRecord ) == 32U, "Must match LightingRecord in scene.glsl" );

/// \brief The order of the spectra every packed scene starts with. Must match `spectra.glsl`.
enum PackedSpectrum : uint32
{
    XBarSpectrum,
    YBarSpectrum,
    ZBarSpectrum,
    SkySpectrum,
    SunSpectrum,
    FirstMaterialSpectrum,
};

/// \brief Every mesh's vertices and indices in one array each (indices stay relative to
///        their mesh), a record for each instance and material, the lighting, and every
///        spectrum sampled on `visible_grid` one after another.
struct PackedScene
{
    std::vector< glm::vec3 >      positions = { };
    std::vector< uint32 >         indices   = { };
    std::vector< MeshRange >      meshes    = { };
    std::vector< InstanceRecord > instances = { };
    std::vector< MaterialRecord > materials = { };
    LightingRecord                lighting  = { };

    /// \brief `visible_grid.count` values per spectrum, in `PackedSpectrum` order, then each
    ///        material's albedo.
    std::vector< float32 > spectra = { };
};

/// \brief Packs a scene that `validate_scene` accepted, with the color matching functions
///        `x_bar`, `y_bar` and `z_bar` that turn its light into color.
[[nodiscard( "Const computation" )]]
auto pack_scene(
    Scene const&    scene,
    Spectrum const& x_bar,
    Spectrum const& y_bar,
    Spectrum const& z_bar
) -> PackedScene;

} // namespace ltb::ems
