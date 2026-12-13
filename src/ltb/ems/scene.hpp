// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/band.hpp"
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

    /// \brief The temperature it glows at (thermal emission), K; 0 for none. By Kirchhoff's
    ///        law a surface emits a blackbody's radiance times its emissivity, 1 minus its
    ///        reflectance: 1 - albedo for diffuse surfaces, 1 - Fresnel reflectance for
    ///        conductors. A dielectric's inside emits 1 - exp(-absorption * distance) of a
    ///        blackbody's radiance along each ray through it.
    float32 temperature_k = 0.0F;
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

    float32 temperature_k = 0.0F;

    /// \brief For emitters, the probability per square meter of `PackedScene::emitters`
    ///        picking a point on one of its triangles (picks are proportional to area times
    ///        signal, so it is the same everywhere on the material); 0 for other materials.
    float32 emitter_density_per_m2 = 0.0F;
    uint32  padding1               = 0U;
    uint32  padding2               = 0U;
};

static_assert( sizeof( MaterialRecord ) == 48U, "Must match MaterialRecord in scene.glsl" );

/// \brief `LightingRecord::grid_flags`: the band's wavelengths are spaced logarithmically.
inline constexpr auto logarithmic_grid_flag = 1U;

/// \brief `LightingRecord::grid_flags`: the sensor channels are CIE XYZ (shown through the
///        XYZ to sRGB matrix), not false color.
inline constexpr auto cie_xyz_flag = 2U;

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

    /// \brief The band's wavelengths (`Sensor::grid`): the first, and the step (nm, or the
    ///        log2 of the ratio for logarithmic grids).
    float32 grid_first_nm = 0.0F;
    float32 grid_step     = 0.0F;
    uint32  grid_flags    = 0U;

    /// \brief `Sensor::display_scale`.
    float32 display_scale = 1.0F;
};

static_assert( sizeof( LightingRecord ) == 48U, "Must match LightingRecord in scene.glsl" );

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

/// \brief The order of the tables every packed scene starts with. Must match `spectra.glsl`.
enum PackedSpectrum : uint32
{
    /// \brief The sensor's response curves (`Sensor::channels`).
    Channel0Spectrum,
    Channel1Spectrum,
    Channel2Spectrum,
    SkySpectrum,
    SunSpectrum,
    /// \brief Not a spectrum: the cumulative probability of picking each grid interval for
    ///        hero wavelengths (0 at the first wavelength, 1 at the last).
    WavelengthCdfTable,
    /// \brief Not a spectrum: `airy_radius_table`, for sampling diffraction.
    AiryRadiusTable,
    FirstMaterialSpectrum,
};

/// \brief Every mesh's vertices and indices in one array each (indices stay relative to
///        their mesh), a record for each instance and material, the lighting, and every
///        spectrum sampled on the sensor's grid one after another.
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

    /// \brief `band_sample_count` values per spectrum, in `PackedSpectrum` order, then each
    ///        material's spectra.
    std::vector< float32 > spectra = { };
};

/// \brief Packs a scene that `validate_scene` accepted for `sensor`, which turns its light
///        into the channels the display shows. Hero wavelengths are picked in proportion to a
///        mix of the sensor's response, the spectra of the lights (emitters, sun and sky)
///        and an even spread, so narrow lines (a transmitter) are found as often as broad
///        ones.
[[nodiscard( "Const computation" )]]
auto pack_scene( Scene const& scene, Sensor const& sensor ) -> PackedScene;

/// \brief The total area of every triangle of every instance with `material`, in world
///        space, m^2.
[[nodiscard( "Const computation" )]]
auto surface_area_m2( Scene const& scene, uint32 material ) -> float32;

} // namespace ltb::ems
