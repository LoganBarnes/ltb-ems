// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/band_material.hpp"

// external
#include <glm/gtc/constants.hpp>
#include <spdlog/spdlog.h>

// standard
#include <algorithm>
#include <cmath>

namespace ltb::ems
{
namespace
{

/// \brief Visible reflectance must be known from here to here; outside it, the nearest
///        value is used.
constexpr auto visible_required_first_nm = 400.0F;
constexpr auto visible_required_last_nm  = 700.0F;

/// \brief Above this extinction coefficient throughout the band, a material is metallic.
constexpr auto metallic_k = 1.0F;

/// \brief Above this absorption coefficient throughout the band, a material is opaque.
constexpr auto opaque_absorption_per_m = 1000.0F;

/// \brief The roughness given to materials that are diffuse in visible light where they
///        turn specular.
constexpr auto diffuse_material_roughness = 0.5F;

/// \brief Dielectrics whose index is this close to 1 throughout the band (all of them for
///        X-rays, where n = 1 - delta with delta ~ 1e-7) are smooth.
constexpr auto index_matched_tolerance = 1e-3F;

/// \brief The wavelengths over which surfaces go from as rough as in visible light to smooth.
constexpr auto rough_until_nm = 2.0e4F;
constexpr auto smooth_from_nm = 1.0e6F;

/// \brief The measured reflectance on the band's grid, if it is known across the band.
auto band_reflectance( MaterialData const& data, Band const& band, SpectralGrid const& grid )
    -> std::optional< Spectrum >
{
    if ( !data.reflectance )
    {
        return std::nullopt;
    }
    auto const visible  = band.id == BandId::Visible;
    auto       spectrum = Spectrum{ };
    for ( auto index = 0U; index < grid.count; ++index )
    {
        auto const wavelength = grid.wavelength_nm( index );
        auto const value      = reflectance_at( data, wavelength );
        if ( value && ( value->kind != DataKind::Interpolated ) )
        {
            spectrum.wavelengths_nm.push_back( wavelength );
            spectrum.values.push_back( value->value );
        }
        else if ( !visible
                  || ( ( wavelength >= visible_required_first_nm )
                       && ( wavelength <= visible_required_last_nm ) ) )
        {
            return std::nullopt;
        }
    }
    return spectrum;
}

/// \brief `table` on the grid, if no value there is interpolated.
auto band_values( SourcedTable const& table, SpectralGrid const& grid ) -> std::optional< Spectrum >
{
    auto spectrum = Spectrum{ };
    for ( auto index = 0U; index < grid.count; ++index )
    {
        auto const wavelength = grid.wavelength_nm( index );
        auto const value      = evaluate( table, wavelength );
        if ( !value || ( value->kind == DataKind::Interpolated ) )
        {
            return std::nullopt;
        }
        spectrum.wavelengths_nm.push_back( wavelength );
        spectrum.values.push_back( value->value );
    }
    return spectrum;
}

/// \brief Whether `data` has a measured reflectance in visible light (it is a diffuse
///        material there).
auto diffuse_in_visible( MaterialData const& data ) -> bool
{
    auto const value = reflectance_at( data, 550.0F );
    return value && ( value->kind != DataKind::Interpolated );
}

} // namespace

auto band_roughness( float32 const roughness, Band const& band ) -> float32
{
    auto const wavelength = center_wavelength_nm( band );
    auto const smoothness = std::clamp(
        std::log( wavelength / rough_until_nm ) / std::log( smooth_from_nm / rough_until_nm ),
        0.0F,
        1.0F
    );
    return roughness * ( 1.0F - smoothness );
}

auto band_material( MaterialData const& data, Band const& band, float32 const roughness )
    -> utils::Result< Material >
{
    auto const grid = band_grid( band );

    if ( auto reflectance = band_reflectance( data, band, grid ) )
    {
        return Material{ .name = data.id, .albedo = std::move( *reflectance ) };
    }

    auto n = band_values( data.n, grid );
    auto k = band_values( data.k, grid );
    if ( n && k )
    {
        // Intensity falls as exp(-4 pi k z / lambda).
        auto absorption = *k;
        for ( auto index = 0UZ; index < absorption.values.size( ); ++index )
        {
            absorption.values[ index ]
                *= 4.0F * glm::pi< float32 >( ) / ( absorption.wavelengths_nm[ index ] * 1e-9F );
        }
        auto const surface_roughness = band_roughness(
            diffuse_in_visible( data ) ? std::max( roughness, diffuse_material_roughness )
                                       : roughness,
            band
        );

        auto const metallic = std::ranges::min( k->values ) > metallic_k;
        auto const opaque   = std::ranges::min( absorption.values ) > opaque_absorption_per_m;
        if ( metallic || opaque )
        {
            return Material{
                .name      = data.id,
                .surface   = Surface::Conductor,
                .ior_n     = std::move( *n ),
                .ior_k     = std::move( *k ),
                .roughness = surface_roughness,
            };
        }
        // An interface without index contrast neither reflects nor bends light, however
        // rough it is. (GGX transmission is singular as the index ratio goes to 1.)
        auto const index_matched = std::ranges::all_of( n->values, []( float32 const value ) {
            return std::abs( value - 1.0F ) < index_matched_tolerance;
        } );
        return Material{
            .name             = data.id,
            .surface          = Surface::Dielectric,
            .ior_n            = std::move( *n ),
            .absorption_per_m = std::move( absorption ),
            .roughness        = index_matched ? 0.0F : surface_roughness,
        };
    }

    if ( auto const reason = data.unknown_bands.find( std::string{ band.library_band } );
         reason != data.unknown_bands.end( ) )
    {
        spdlog::info(
            "Material '{}' has no {} data ({}), so it shows grey",
            data.id,
            band.library_band,
            reason->second
        );
        return Material{ .name = data.id, .albedo = constant_spectrum( 0.5F ) };
    }
    return LTB_MAKE_UNEXPECTED_ERROR(
        "Material '{}' has neither a measured reflectance nor a refractive index across the {} "
        "band",
        data.id,
        band.library_band
    );
}

} // namespace ltb::ems
