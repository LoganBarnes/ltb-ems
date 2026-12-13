// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/visible_material.hpp"

// external
#include <glm/gtc/constants.hpp>
#include <spdlog/spdlog.h>

namespace ltb::ems
{
namespace
{

/// \brief Reflectance must be known from here to here; outside it, the nearest value is used.
constexpr auto required_first_nm = 400.0F;
constexpr auto required_last_nm  = 700.0F;

/// \brief Above this extinction coefficient at 550 nm, a material reflects like a metal.
constexpr auto metallic_k = 1.0F;

auto wavelength_at( uint32 const index ) -> float32
{
    return visible_grid.first_nm + ( static_cast< float32 >( index ) * visible_grid.step_nm );
}

/// \brief The measured reflectance on the visible grid, where known, if it covers 400-700 nm.
auto visible_reflectance( MaterialData const& data ) -> std::optional< Spectrum >
{
    auto spectrum = Spectrum{ };
    for ( auto index = 0U; index < visible_grid.count; ++index )
    {
        auto const wavelength = wavelength_at( index );
        auto const value      = reflectance_at( data, wavelength );
        if ( value && ( value->kind != DataKind::Interpolated ) )
        {
            spectrum.wavelengths_nm.push_back( wavelength );
            spectrum.values.push_back( value->value );
        }
        else if ( ( wavelength >= required_first_nm ) && ( wavelength <= required_last_nm ) )
        {
            return std::nullopt;
        }
    }
    return spectrum;
}

/// \brief `table` on the visible grid, if no value there is interpolated.
auto visible_values( SourcedTable const& table ) -> std::optional< Spectrum >
{
    auto spectrum = Spectrum{ };
    for ( auto index = 0U; index < visible_grid.count; ++index )
    {
        auto const wavelength = wavelength_at( index );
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

} // namespace

auto visible_material( MaterialData const& data, float32 const roughness )
    -> utils::Result< Material >
{
    if ( auto reflectance = visible_reflectance( data ) )
    {
        return Material{ .name = data.id, .albedo = std::move( *reflectance ) };
    }

    auto n = visible_values( data.n );
    auto k = visible_values( data.k );
    if ( n && k )
    {
        if ( evaluate( *k, 550.0F ) > metallic_k )
        {
            return Material{
                .name      = data.id,
                .surface   = Surface::Conductor,
                .ior_n     = std::move( *n ),
                .ior_k     = std::move( *k ),
                .roughness = roughness,
            };
        }
        // Intensity falls as exp(-4 pi k z / lambda).
        auto absorption = std::move( *k );
        for ( auto index = 0UZ; index < absorption.values.size( ); ++index )
        {
            absorption.values[ index ]
                *= 4.0F * glm::pi< float32 >( ) / ( absorption.wavelengths_nm[ index ] * 1e-9F );
        }
        return Material{
            .name             = data.id,
            .surface          = Surface::Dielectric,
            .ior_n            = std::move( *n ),
            .absorption_per_m = std::move( absorption ),
            .roughness        = roughness,
        };
    }

    if ( auto const reason = data.unknown_bands.find( "visible" );
         reason != data.unknown_bands.end( ) )
    {
        spdlog::info(
            "Material '{}' has no visible data ({}), so it shows grey",
            data.id,
            reason->second
        );
        return Material{ .name = data.id, .albedo = constant_spectrum( 0.5F ) };
    }
    return LTB_MAKE_UNEXPECTED_ERROR(
        "Material '{}' has neither a measured reflectance nor a refractive index across the "
        "visible range",
        data.id
    );
}

} // namespace ltb::ems
