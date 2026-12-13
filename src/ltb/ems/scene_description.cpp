// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene_description.hpp"

// project
#include "ltb/ems/band_material.hpp"
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/sources.hpp"

// external
#include <glm/gtc/constants.hpp>

// standard
#include <cmath>

namespace ltb::ems
{
namespace
{

/// \brief The filtration in an X-ray tube's beam: 2.5 mm of aluminum (IEC 60601-1-3's
///        minimum above 70 kV).
constexpr auto tube_filter_thickness_m = 2.5e-3F;

auto cie_illuminant( StandardSpectra const& spectra, std::string_view const name )
    -> std::optional< Spectrum >
{
    if ( name == "fl2" )
    {
        return spectra.illuminant_fl2;
    }
    if ( name == "fl11" )
    {
        return spectra.illuminant_fl11;
    }
    if ( name == "d65" )
    {
        return spectra.illuminant_d65;
    }
    if ( name == "a" )
    {
        return spectra.illuminant_a;
    }
    return std::nullopt;
}

/// \brief The absorption coefficient (4 pi k / lambda, m^-1) over a library material's table.
auto absorption_per_m( MaterialData const& data ) -> Spectrum
{
    auto spectrum = Spectrum{ .wavelengths_nm = data.k.wavelengths_nm, .values = data.k.values };
    for ( auto index = 0UZ; index < spectrum.values.size( ); ++index )
    {
        spectrum.values[ index ]
            *= 4.0F * glm::pi< float32 >( ) / ( spectrum.wavelengths_nm[ index ] * 1e-9F );
    }
    return spectrum;
}

/// \brief The spectral radiance an emitter's surface sends out, W m^-2 sr^-1 nm^-1.
/// `area_m2` is the total area of the surfaces with its material.
auto emitter_radiance(
    EmitterDescription const&          emitter,
    std::string_view const             material_name,
    float32 const                      area_m2,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< Spectrum >
{
    if ( auto const illuminant = cie_illuminant( spectra, emitter.spectrum ) )
    {
        return zero_outside(
            radiance_with_luminance( *illuminant, spectra.cie_1931, emitter.luminance_cd_m2 )
        );
    }

    auto shape = Spectrum{ };
    if ( emitter.spectrum == "xray_tube" )
    {
        LTB_CHECK( auto const aluminum, find_material( library, "aluminum" ) );
        shape = xray_tube_spectrum(
            emitter.tube_kv,
            absorption_per_m( aluminum ),
            tube_filter_thickness_m
        );
    }
    else if ( ( emitter.spectrum == "magnetron" ) || ( emitter.spectrum == "fm" ) )
    {
        shape = line_spectrum(
            static_cast< float64 >( emitter.frequency_mhz ) * 1e6,
            static_cast< float64 >( emitter.bandwidth_mhz ) * 1e6
        );
    }
    else
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Emitter '{}' has unknown spectrum '{}' (use fl2, fl11, d65, a, xray_tube, magnetron "
            "or fm)",
            material_name,
            emitter.spectrum
        );
    }
    if ( area_m2 <= 0.0F )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Emitter '{}' has no surface to emit from",
            material_name
        );
    }
    // A Lambertian surface radiating power P from area A has radiance P / (pi A).
    return scaled( std::move( shape ), emitter.power_w / ( glm::pi< float32 >( ) * area_m2 ) );
}

/// \brief What a material's surface is in `band` (before its emission and temperature).
auto band_surface(
    MaterialDescription const&         description,
    Band const&                        band,
    std::vector< MaterialData > const& library
) -> utils::Result< Material >
{
    if ( description.library_id.empty( ) )
    {
        return Material{ .albedo = constant_spectrum( 0.0F ) };
    }
    if ( description.mesh
         && ( center_wavelength_nm( band ) * 1e-9F < 2.0F * description.mesh->opening_m ) )
    {
        // Through the holes: no refraction, and the wires block the rest.
        return Material{
            .surface          = Surface::Dielectric,
            .ior_n            = constant_spectrum( 1.0F ),
            .absorption_per_m = constant_spectrum(
                -std::log( description.mesh->open_fraction ) / description.mesh->thickness_m
            ),
        };
    }
    LTB_CHECK( auto const data, find_material( library, description.library_id ) );
    return band_material( data, band, description.roughness );
}

} // namespace

auto band_scene(
    SceneDescription const&            description,
    Band const&                        band,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< Scene >
{
    auto scene = Scene{ .meshes = description.meshes, .instances = description.instances };

    for ( auto index = 0UZ; index < description.materials.size( ); ++index )
    {
        auto const& material = description.materials[ index ];
        LTB_CHECK( auto surface, band_surface( material, band, library ) );
        surface.name          = material.name;
        surface.temperature_k = material.temperature_k;
        if ( material.emitter )
        {
            LTB_CHECK(
                surface.emission_w_m2_sr_nm,
                emitter_radiance(
                    *material.emitter,
                    material.name,
                    surface_area_m2( scene, static_cast< uint32 >( index ) ),
                    spectra,
                    library
                )
            );
        }
        scene.materials.push_back( std::move( surface ) );
    }

    scene.lighting = band_daylight(
        spectra,
        band,
        description.direction_to_sun.value_or( glm::vec3( 0.0F, 0.0F, 1.0F ) )
    );
    if ( !description.direction_to_sun )
    {
        scene.lighting.sun.reset( );
    }
    LTB_CHECK( validate_scene( scene ) );
    return scene;
}

} // namespace ltb::ems
