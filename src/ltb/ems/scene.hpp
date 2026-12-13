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

/// \brief How a surface interacts with light. Must match `scene.glsl`.
enum class Surface : uint32
{
    /// \brief Scatters the light it doesn't absorb equally in every direction (Lambertian).
    Diffuse,
    /// \brief A metal: reflects (Fresnel, complex refractive index), transmits nothing.
    Conductor,
    /// \brief Glass, water, plastic: reflects and refracts (Fresnel), and absorbs inside.
    Dielectric,
};

/// \brief What a surface is made of. Which spectra matter depends on the surface type.
struct Material
{
    std::string name    = { };
    Surface     surface = Surface::Diffuse;

    /// \brief Diffuse: the fraction of light reflected at each wavelength (0 to 1).
    Spectrum albedo = constant_spectrum( 0.8F );

    /// \brief Conductor and dielectric: the real part of the refractive index.
    Spectrum ior_n = constant_spectrum( 1.5F );

    /// \brief Conductor: the imaginary part of the refractive index (extinction coefficient).
    Spectrum ior_k = constant_spectrum( 0.0F );

    /// \brief Dielectric: how quickly light is absorbed inside (Beer-Lambert), m^-1.
    Spectrum absorption_per_m = constant_spectrum( 0.0F );

    /// \brief Light the surface emits in every direction, W m^-2 sr^-1 nm^-1.
    Spectrum emission_w_m2_sr_nm = constant_spectrum( 0.0F );

    /// \brief Conductor and dielectric: GGX microfacet roughness alpha (0 is smooth, 1 is
    ///        very rough).
    float32 roughness = 0.0F;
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

/// \brief `MaterialRecord::flags`: the refractive index changes with wavelength, so light
///        of different wavelengths refracts in different directions.
inline constexpr auto dispersive_flag = 1U;

/// \brief A material as the shaders read it. Matches `MaterialRecord` in `scene.glsl`.
struct MaterialRecord
{
    uint32 surface = 0U;

    /// \brief Indices in the packed spectra.
    uint32 albedo_spectrum     = 0U;
    uint32 ior_n_spectrum      = 0U;
    uint32 ior_k_spectrum      = 0U;
    uint32 absorption_spectrum = 0U;
    uint32 emission_spectrum   = 0U;

    float32 roughness = 0.0F;
    uint32  flags     = 0U;
};

static_assert( sizeof( MaterialRecord ) == 32U, "Must match MaterialRecord in scene.glsl" );

/// \brief The lighting as the shaders read it. Matches `LightingRecord` in `scene.glsl`.
struct LightingRecord
{
    /// \brief The normalized direction towards the sun, and 1 in w if there is a sun (0 if
    ///        not).
    glm::vec4 direction_to_sun = { };

    /// \brief Indices in the packed spectra.
    uint32 sun_spectrum = 0U;
    uint32 sky_spectrum = 0U;

    /// \brief How many emitting triangles there are to sample (`PackedScene::emitters`).
    uint32 emitter_count = 0U;
    uint32 padding       = 0U;
};

static_assert( sizeof( LightingRecord ) == 32U, "Must match LightingRecord in scene.glsl" );

/// \brief An emitting triangle in world space, for sampling lights directly. Matches
///        `EmitterRecord` in `scene.glsl`. Triangles are picked with probability proportional
///        to area times luminance.
struct EmitterRecord
{
    /// \brief The corners, counterclockwise seen from the side that emits.
    glm::vec4 p0_cdf         = { }; // w: the cumulative probability up to and including this one.
    glm::vec4 p1_probability = { }; // w: the probability of picking this one.
    glm::vec4 p2_material    = { }; // w: the material index (exactly representable).
};

static_assert( sizeof( EmitterRecord ) == 48U, "Must match EmitterRecord in scene.glsl" );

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

    /// \brief Every emitting triangle (at least one record, so the buffer isn't empty).
    std::vector< EmitterRecord > emitters = { };

    /// \brief `visible_grid.count` values per spectrum, in `PackedSpectrum` order, then each
    ///        material's spectra.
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
